#include "CharacterAssembler.h"

#include "ADCharacterLog.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StreamableManager.h"
#include "GameFramework/Actor.h"
#include "HAL/PlatformTime.h"
#include "MuCO/CustomizableObject.h"
#include "MuCO/CustomizableObjectInstance.h"
#include "MuCO/CustomizableSkeletalComponent.h"

void UCharacterAssembler::Initialize(USkeletalMeshComponent* InBody, ECharacterAssemblyBackend InBackend, UObject* InCharacterObject, const TArray<UItemDefinition*>& InItems)
{
	Shutdown();
	Body = InBody;
	Backend = InBackend;
	BaseBodyMesh = Body ? Body->GetSkeletalMeshAsset() : nullptr;
	Items.Reset();
	for (UItemDefinition* Item : InItems)
	{
		if (Item && !Item->bRetired)
		{
			Items.Add(Item);
		}
	}
	if (!Body || !BaseBodyMesh)
	{
		UE_LOG(LogADCharacter, Warning, TEXT("CharacterAssembler: no body component or body mesh."));
		return;
	}
	if (Backend == ECharacterAssemblyBackend::Mutable)
	{
		InitializeMutable(InCharacterObject);
	}
}

void UCharacterAssembler::Shutdown()
{
	if (Instance)
	{
		Instance->UpdatedNativeDelegate.RemoveAll(this);
	}
	if (Customizable)
	{
		Customizable->DestroyComponent();
	}
	for (const TPair<EItemSlot, TObjectPtr<USkeletalMeshComponent>>& Entry : ItemComponents)
	{
		if (Entry.Value)
		{
			Entry.Value->DestroyComponent();
		}
	}
	for (const TSharedPtr<FStreamableHandle>& Handle : LoadHandles)
	{
		if (Handle)
		{
			Handle->CancelHandle();
		}
	}
	const bool bHadItems = Customizable != nullptr || !ItemComponents.IsEmpty();
	if (Body && BaseBodyMesh && Body->GetSkeletalMeshAsset() != BaseBodyMesh)
	{
		Body->SetSkeletalMesh(BaseBodyMesh);
	}
	for (TTuple<EItemSlot, FName, FOnItemSwapped>& Deferred : DeferredSwaps)
	{
		Finish(Deferred.Get<2>(), Deferred.Get<0>(), Deferred.Get<1>(), false, true, FPlatformTime::Seconds(), GFrameCounter);
	}
	DeferredSwaps.Reset();
	LoadHandles.Reset();
	ItemComponents.Reset();
	CurrentItems.Reset();
	LatestRequest.Reset();
	Customizable = nullptr;
	Instance = nullptr;
	CharacterObject = nullptr;
	PendingSwaps = 0;
	if (bHadItems)
	{
		OnMeshChanged.Broadcast();
	}
}

FName UCharacterAssembler::GetItem(EItemSlot Slot) const
{
	const FName* Item = CurrentItems.Find(Slot);
	return Item ? *Item : NAME_None;
}

bool UCharacterAssembler::SupportsSlot(EItemSlot Slot) const
{
	for (const UItemDefinition* Item : Items)
	{
		if (Item->Slot == Slot)
		{
			return true;
		}
	}
	return false;
}

const UItemDefinition* UCharacterAssembler::FindItem(FName ItemId) const
{
	for (const UItemDefinition* Item : Items)
	{
		if (Item->ItemId == ItemId)
		{
			return Item;
		}
	}
	return nullptr;
}

TArray<USkeletalMeshComponent*> UCharacterAssembler::GetMeshComponents() const
{
	TArray<USkeletalMeshComponent*> Result;
	if (Body)
	{
		Result.Add(Body);
	}
	for (const TPair<EItemSlot, TObjectPtr<USkeletalMeshComponent>>& Entry : ItemComponents)
	{
		if (Entry.Value)
		{
			Result.Add(Entry.Value);
		}
	}
	return Result;
}

void UCharacterAssembler::SetItem(EItemSlot Slot, FName ItemId, FOnItemSwapped Done)
{
	if (!Body)
	{
		Finish(Done, Slot, ItemId, false, false, FPlatformTime::Seconds(), GFrameCounter);
		return;
	}
	const UItemDefinition* Item = ItemId.IsNone() ? nullptr : FindItem(ItemId);
	if (!ItemId.IsNone() && (!Item || Item->Slot != Slot))
	{
		UE_LOG(LogADCharacter, Warning, TEXT("CharacterAssembler: unknown item %s for slot %s."), *ItemId.ToString(), *ItemSlots::ParameterName(Slot));
		Finish(Done, Slot, ItemId, false, false, FPlatformTime::Seconds(), GFrameCounter);
		return;
	}
	if (Backend == ECharacterAssemblyBackend::Mutable)
	{
		SetItemMutable(Slot, ItemId, MoveTemp(Done));
	}
	else
	{
		SetItemLeaderPose(Slot, ItemId, MoveTemp(Done));
	}
}

void UCharacterAssembler::Finish(const FOnItemSwapped& Done, EItemSlot Slot, FName ItemId, bool bSuccess, bool bSuperseded, double Start, uint64 StartFrame, const FString& Outcome)
{
	FItemSwapResult Result;
	Result.Slot = Slot;
	Result.ItemId = ItemId;
	Result.bSuccess = bSuccess;
	Result.bSuperseded = bSuperseded;
	Result.LatencyMs = (FPlatformTime::Seconds() - Start) * 1000.0;
	Result.Frames = static_cast<int32>(GFrameCounter - StartFrame);
	Result.Outcome = Outcome.IsEmpty() ? FString(bSuccess ? TEXT("Applied") : TEXT("Failed")) : Outcome;
	Done.ExecuteIfBound(Result);
}

// --- Mutable ----------------------------------------------------------------------------------

void UCharacterAssembler::InitializeMutable(UObject* InCharacterObject)
{
	CharacterObject = Cast<UCustomizableObject>(InCharacterObject);
	if (!CharacterObject)
	{
		UE_LOG(LogADCharacter, Warning, TEXT("CharacterAssembler: no Customizable Object set; Mutable backend inactive."));
		return;
	}
#if WITH_EDITOR
	// The editor keeps compiled Mutable data per session: the first use after an editor start compiles
	// (< 1 s for CO_Character). Cooked builds ship it compiled.
	if (!CharacterObject->IsCompiled())
	{
		++PendingSwaps;
		const double Start = FPlatformTime::Seconds();
		FCompileParams Params;
		Params.bAsync = true;
		Params.CallbackNative.BindWeakLambda(this, [this, Start](const FCompileCallbackParams& Result)
		{
			--PendingSwaps;
			UE_LOG(LogADCharacter, Log, TEXT("CharacterAssembler: compiled %s in %.0f ms."), *GetNameSafe(CharacterObject), (FPlatformTime::Seconds() - Start) * 1000.0);
			if (CharacterObject && CharacterObject->IsCompiled())
			{
				StartMutable();
			}
			else
			{
				UE_LOG(LogADCharacter, Error, TEXT("CharacterAssembler: %s does not compile (run Scripts/Editor/build_character_object.py)."), *GetNameSafe(CharacterObject));
				for (TTuple<EItemSlot, FName, FOnItemSwapped>& Deferred : DeferredSwaps)
				{
					Finish(Deferred.Get<2>(), Deferred.Get<0>(), Deferred.Get<1>(), false, false, FPlatformTime::Seconds(), GFrameCounter);
				}
				DeferredSwaps.Reset();
			}
		});
		CharacterObject->Compile(Params);
		return;
	}
#endif
	StartMutable();
}

void UCharacterAssembler::StartMutable()
{
	if (!Body || !CharacterObject)
	{
		return;
	}
	Instance = CharacterObject->CreateInstance();
	for (int32 Index = 0; Index < CharacterObject->GetParameterCount(); ++Index)
	{
		const FString& Name = CharacterObject->GetParameterName(Index);
		EItemSlot Slot;
		if (CharacterObject->GetParameterTypeByName(Name) == EMutableParameterType::Int && ItemSlots::FromParameterName(Name, Slot))
		{
			const FString& Option = Instance->GetEnumParameterSelectedOption(Name);
			CurrentItems.Add(Slot, Option == ItemSlots::EmptyOption ? NAME_None : FName(*Option));
		}
	}
	Instance->UpdatedNativeDelegate.AddUObject(this, &UCharacterAssembler::OnMutableInstanceUpdated);

	UObject* Outer = Body->GetOwner() ? static_cast<UObject*>(Body->GetOwner()) : Body.Get();
	Customizable = NewObject<UCustomizableSkeletalComponent>(Outer, TEXT("CharacterCustomizable"));
	Customizable->SetComponentName(FName(CharacterObjectNames::BodyComponent));
	Customizable->SetCustomizableObjectInstance(Instance);
	Customizable->SetupAttachment(Body);
	Customizable->RegisterComponent();

	++PendingSwaps;
	const double Start = FPlatformTime::Seconds();
	FInstanceUpdateNativeDelegate Callback;
	Callback.AddWeakLambda(this, [this, Start](const FUpdateContext& Context)
	{
		--PendingSwaps;
		UE_LOG(LogADCharacter, Log, TEXT("CharacterAssembler: initial Mutable build %s in %.1f ms."),
			*StaticEnum<EUpdateResult>()->GetNameStringByValue(static_cast<int64>(Context.UpdateResult)), (FPlatformTime::Seconds() - Start) * 1000.0);
		if (Context.UpdateResult == EUpdateResult::ErrorUncompiled)
		{
			UE_LOG(LogADCharacter, Error, TEXT("CharacterAssembler: %s is not compiled (run Scripts/Editor/build_character_object.py)."), *CharacterObject->GetName());
		}
	});
	++UpdateCount;
	Instance->UpdateSkeletalMeshAsyncResult(Callback, /*bIgnoreCloseDist*/ true, /*bForceHighPriority*/ true);

	TArray<TTuple<EItemSlot, FName, FOnItemSwapped>> Deferred = MoveTemp(DeferredSwaps);
	for (TTuple<EItemSlot, FName, FOnItemSwapped>& Swap : Deferred)
	{
		SetItemMutable(Swap.Get<0>(), Swap.Get<1>(), MoveTemp(Swap.Get<2>()));
	}
}

void UCharacterAssembler::SetItemMutable(EItemSlot Slot, FName ItemId, FOnItemSwapped Done)
{
	const double Start = FPlatformTime::Seconds();
	const uint64 StartFrame = GFrameCounter;
	if (!Instance && CharacterObject && PendingSwaps > 0)
	{
		DeferredSwaps.Emplace(Slot, ItemId, MoveTemp(Done)); // CO still compiling
		return;
	}
	if (!Instance)
	{
		Finish(Done, Slot, ItemId, false, false, Start, StartFrame);
		return;
	}
	const FString Parameter = ItemSlots::ParameterName(Slot);
	const FString Option = ItemId.IsNone() ? FString(ItemSlots::EmptyOption) : ItemId.ToString();
	// ContainsEnumParameterValue doesn't report the "None" option of one-or-none groups.
	const bool bKnown = ItemId.IsNone() ? CharacterObject->ContainsParameter(Parameter) : CharacterObject->ContainsEnumParameterValue(Parameter, Option);
	if (!bKnown)
	{
		UE_LOG(LogADCharacter, Warning, TEXT("CharacterAssembler: %s has no option %s.%s (rebuild CO_Character after adding items)."),
			*CharacterObject->GetName(), *Parameter, *Option);
		Finish(Done, Slot, ItemId, false, false, Start, StartFrame);
		return;
	}

	// Already worn and nothing pending: Mutable would answer ErrorOptimized in 0 frames, which read like a
	// suspiciously fast swap (M0 bug report). Say what happened instead.
	if (PendingSwaps == 0 && Instance->GetEnumParameterSelectedOption(Parameter) == Option && Body->GetSkeletalMeshAsset() != BaseBodyMesh)
	{
		Finish(Done, Slot, ItemId, true, false, Start, StartFrame, TEXT("AlreadyWorn"));
		return;
	}

	CurrentItems.Add(Slot, ItemId);
	Instance->SetEnumParameterSelectedOption(Parameter, Option);
	if (Instance->GetEnumParameterSelectedOption(Parameter) != Option)
	{
		UE_LOG(LogADCharacter, Warning, TEXT("CharacterAssembler: %s did not take %s.%s (selected %s)."), *Instance->GetName(), *Parameter, *Option,
			*Instance->GetEnumParameterSelectedOption(Parameter));
	}
	++PendingSwaps;
	FInstanceUpdateNativeDelegate Callback;
	Callback.AddWeakLambda(this, [this, Done = MoveTemp(Done), Slot, ItemId, Start, StartFrame](const FUpdateContext& Context)
	{
		--PendingSwaps;
		const FString Outcome = StaticEnum<EUpdateResult>()->GetNameStringByValue(static_cast<int64>(Context.UpdateResult));
		// ErrorOptimized: Mutable found the requested parameters equal to the committed (or running) update
		// and rebuilt nothing. Correct only if the instance already shows this option.
		const bool bOptimized = Context.UpdateResult == EUpdateResult::ErrorOptimized;
		const bool bSuccess = Context.UpdateResult == EUpdateResult::Success || Context.UpdateResult == EUpdateResult::Warning || bOptimized;
		const bool bSuperseded = Context.UpdateResult == EUpdateResult::ErrorReplaced;
		if (bOptimized)
		{
			UE_LOG(LogADCharacter, Log, TEXT("CharacterAssembler: %s.%s needed no rebuild (ErrorOptimized)."), *ItemSlots::ParameterName(Slot), *ItemId.ToString());
		}
		else if (!bSuccess && !bSuperseded)
		{
			UE_LOG(LogADCharacter, Warning, TEXT("CharacterAssembler: Mutable update for %s failed (%s)."), *ItemId.ToString(), *Outcome);
		}
		Finish(Done, Slot, ItemId, bSuccess, bSuperseded, Start, StartFrame, Outcome);
	});
	++UpdateCount;
	Instance->UpdateSkeletalMeshAsyncResult(Callback, /*bIgnoreCloseDist*/ true, /*bForceHighPriority*/ true);
}

void UCharacterAssembler::OnMutableInstanceUpdated(UCustomizableObjectInstance* UpdatedInstance)
{
	// Same game-thread step as the SetSkeletalMesh that cleared the morph weights: no visible pop.
	OnMeshChanged.Broadcast();
}

// --- Leader pose (fallback) -------------------------------------------------------------------

void UCharacterAssembler::SetItemLeaderPose(EItemSlot Slot, FName ItemId, FOnItemSwapped Done)
{
	const double Start = FPlatformTime::Seconds();
	const uint64 StartFrame = GFrameCounter;
	const int32 Request = ++NextRequest;
	LatestRequest.Add(Slot, Request);

	const UItemDefinition* Item = ItemId.IsNone() ? nullptr : FindItem(ItemId);
	if (!Item)
	{
		ApplyLeaderPoseItem(Slot, NAME_None, Request, Start, StartFrame, MoveTemp(Done));
		return;
	}
	if (!Item->HidesBodyRegions.IsEmpty())
	{
		UE_LOG(LogADCharacter, Verbose, TEXT("CharacterAssembler (leader pose): body regions under %s are not hidden."), *ItemId.ToString());
	}
	if (Item->Mesh.IsValid())
	{
		ApplyLeaderPoseItem(Slot, ItemId, Request, Start, StartFrame, MoveTemp(Done));
		return;
	}
	++PendingSwaps;
	TSharedPtr<FStreamableHandle> Handle = UAssetManager::GetStreamableManager().RequestAsyncLoad(Item->Mesh.ToSoftObjectPath(),
		FStreamableDelegate::CreateWeakLambda(this, [this, Slot, ItemId, Request, Start, StartFrame, Done = MoveTemp(Done)]()
		{
			--PendingSwaps;
			ApplyLeaderPoseItem(Slot, ItemId, Request, Start, StartFrame, Done);
		}));
	if (Handle)
	{
		LoadHandles.Add(Handle);
	}
}

void UCharacterAssembler::ApplyLeaderPoseItem(EItemSlot Slot, FName ItemId, int32 Request, double Start, uint64 StartFrame, FOnItemSwapped Done)
{
	LoadHandles.RemoveAll([](const TSharedPtr<FStreamableHandle>& Handle) { return !Handle || !Handle->IsLoadingInProgress(); });
	const int32* Latest = LatestRequest.Find(Slot);
	if (!Body || !Latest || *Latest != Request)
	{
		Finish(Done, Slot, ItemId, false, true, Start, StartFrame);
		return;
	}

	USkeletalMesh* Mesh = nullptr;
	if (const UItemDefinition* Item = ItemId.IsNone() ? nullptr : FindItem(ItemId))
	{
		Mesh = Item->Mesh.Get();
		if (!Mesh)
		{
			UE_LOG(LogADCharacter, Warning, TEXT("CharacterAssembler: mesh of %s could not be loaded."), *ItemId.ToString());
			Finish(Done, Slot, ItemId, false, false, Start, StartFrame);
			return;
		}
	}

	TObjectPtr<USkeletalMeshComponent>& Component = ItemComponents.FindOrAdd(Slot);
	if (!Mesh)
	{
		if (Component)
		{
			Component->DestroyComponent();
		}
		ItemComponents.Remove(Slot);
	}
	else
	{
		if (!Component)
		{
			UObject* Outer = Body->GetOwner() ? static_cast<UObject*>(Body->GetOwner()) : Body.Get();
			Component = NewObject<USkeletalMeshComponent>(Outer, *FString::Printf(TEXT("Item_%s"), *ItemSlots::ParameterName(Slot)));
			Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Component->SetGenerateOverlapEvents(false);
			Component->SetCanEverAffectNavigation(false);
			Component->SetupAttachment(Body);
			Component->SetLeaderPoseComponent(Body);
			Component->SetBoundsScale(Body->BoundsScale);
			Component->RegisterComponent();
		}
		Component->SetSkeletalMesh(Mesh);
	}
	CurrentItems.Add(Slot, ItemId);
	++UpdateCount;
	OnMeshChanged.Broadcast();
	Finish(Done, Slot, ItemId, true, false, Start, StartFrame);
}
