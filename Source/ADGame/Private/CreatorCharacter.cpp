#include "CreatorCharacter.h"

#include "ADGameLog.h"
#include "CharacterApply.h"
#include "CharacterDataJson.h"
#include "BodyAnimInstance.h"
#include "BodySliders.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "ReferenceSkeleton.h"
#include "CreatorCameraRig.h"
#include "CreatorLookSubsystem.h"
#include "CreatorShots.h"
#include "Engine/DataTable.h"
#include "Engine/Engine.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "ItemDefinition.h"
#include "LatencyStats.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Containers/Ticker.h"

/** Progress of RunItemBench. */
struct FItemBenchState
{
	TArray<TPair<EItemSlot, FName>> Steps;
	int32 Index = 0;
	/** "hair" / "hair (cold)" -> latencies. Cold = first time an item is put on in this bench. */
	TMap<FString, TArray<double>> Samples;
	TSet<FName> Seen;
	int32 Failures = 0;
	TFunction<void(const FItemBenchResult&)> Done;
};

const FSoftObjectPath ACreatorCharacter::DefaultBodyRegionsPath(TEXT("/Game/AttiresDesire/Characters/Base/BodyA/DT_BodyRegions.DT_BodyRegions"));

ACreatorCharacter::ACreatorCharacter()
{
	PrimaryActorTick.bCanEverTick = false;
	Tags.Add(ACreatorCameraRig::DefaultSubjectTag);

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Body = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Body"));
	Body->SetupAttachment(RootComponent);
	// Imported meshes face +Y (Blender -Y forward); the stage convention is +X (camera rig yaw 0).
	Body->SetRelativeRotation(FRotator(0.f, -90.f, 0.f));
	// Only region picking (spec §8.2a) uses the body's physics asset: queries on the CreatorPick channel, nothing else collides.
	Body->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Body->SetCollisionObjectType(ECC_Pawn);
	Body->SetCollisionResponseToAllChannels(ECR_Ignore);
	Body->SetCollisionResponseToChannel(CREATOR_PICK_CHANNEL, ECR_Block);
	Body->SetGenerateOverlapEvents(false);
	Body->SetCanEverAffectNavigation(false);
	// Bone-scale sliders (height) run in this anim instance; animation and leader-pose clothing follow.
	Body->SetAnimationMode(EAnimationMode::AnimationBlueprint);
	Body->AnimClass = UBodyAnimInstance::StaticClass();
#if WITH_EDITORONLY_DATA
	Body->SetUpdateAnimationInEditor(true); // show slider bone scales in the editor viewport too
#endif
	// Weight/chest morphs move vertices a few cm beyond the reference-pose bounds.
	Body->SetBoundsScale(1.1f);
}

void ACreatorCharacter::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	ApplyBodySliders();
}

#if WITH_EDITOR
void ACreatorCharacter::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
	Super::PostEditChangeProperty(PropertyChangedEvent);
	if (PropertyChangedEvent.GetMemberPropertyName() == GET_MEMBER_NAME_CHECKED(ACreatorCharacter, DebugConsoleCommand) && !DebugConsoleCommand.IsEmpty())
	{
		const FString Command = MoveTemp(DebugConsoleCommand);
		DebugConsoleCommand.Reset();
		UE_LOG(LogADGame, Display, TEXT("DebugConsoleCommand: %s"), *Command);
		if (GEngine && GetWorld())
		{
			GEngine->Exec(GetWorld(), *Command);
		}
	}
}
#endif

void ACreatorCharacter::BeginPlay()
{
	Super::BeginPlay();
	BaseBodyMesh = Body->GetSkeletalMeshAsset();
	ApplyBodySliders();
	if (!BodyRegions)
	{
		// Async, like every load (CLAUDE.md §7): regions are available a few frames after the stage starts.
		RegionsHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(DefaultBodyRegionsPath, FStreamableDelegate::CreateUObject(this, &ACreatorCharacter::OnRegionsLoaded));
	}
	if (GetWorld() && GetWorld()->IsGameWorld())
	{
		CreateAssembler({});
		RefreshLook();
		if (UCreatorLookSubsystem* Look = GetWorld()->GetSubsystem<UCreatorLookSubsystem>())
		{
			Look->OnMaterialsChanged.AddUObject(this, &ACreatorCharacter::OnLookMaterialsChanged);
		}
		ReapplyColors();
	}
}

void ACreatorCharacter::OnLookMaterialsChanged()
{
	ReapplyColors();
}

void ACreatorCharacter::RefreshLook()
{
	UCreatorLookSubsystem* Look = GetWorld() ? GetWorld()->GetSubsystem<UCreatorLookSubsystem>() : nullptr;
	if (!Look)
	{
		return;
	}
	TArray<USkeletalMeshComponent*> Components;
	if (Assembler)
	{
		Components = Assembler->GetMeshComponents();
	}
	else
	{
		Components.Add(Body);
	}
	Look->SetActorTargets(this, Components, LookSettings);
}

void ACreatorCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (HighlightedRegion != NAME_None)
	{
		SetHighlightedRegion(NAME_None);
	}
	if (UCreatorLookSubsystem* Look = GetWorld() ? GetWorld()->GetSubsystem<UCreatorLookSubsystem>() : nullptr)
	{
		Look->OnMaterialsChanged.RemoveAll(this);
		Look->RemoveActor(this);
	}
	if (Assembler)
	{
		Assembler->OnMeshChanged.RemoveAll(this);
		Assembler->Shutdown();
		Assembler = nullptr;
	}
	Super::EndPlay(EndPlayReason);
}

TArray<FName> ACreatorCharacter::GetBodySliderIds() const
{
	return BodySliders ? BodySliders->GetRowNames() : TArray<FName>();
}

const FBodySliderRow* ACreatorCharacter::FindBodySliderRow(FName SliderId) const
{
	return BodySliders ? BodySliders->FindRow<FBodySliderRow>(SliderId, TEXT("FindBodySliderRow"), /*bWarnIfRowMissing*/ false) : nullptr;
}

bool ACreatorCharacter::ApplyBodySlider(const FBodySliderRow& Row, float V)
{
	const bool bApplied = BodySliders::Apply(Body, Row, V);
	// Leader-pose followers also get the body's SetMorphTarget curves (UpdateFollowerComponent); setting
	// them on the items too keeps the weights right in the frame a follower was added. Mutable items are
	// part of the body mesh.
	if (Assembler && Row.Driver == EBodySliderDriver::MorphTargets)
	{
		for (USkeletalMeshComponent* Component : Assembler->GetMeshComponents())
		{
			if (Component != Body)
			{
				BodySliders::ApplyItemMorphs(Component, Row, V);
			}
		}
	}
	return bApplied;
}

bool ACreatorCharacter::SetBodySlider(FName SliderId, float V)
{
	return SetBodySliderInternal(SliderId, V, true);
}

bool ACreatorCharacter::SetBodySliderInternal(FName SliderId, float V, bool bBroadcast)
{
	const FBodySliderRow* Row = BodySliders ? BodySliders->FindRow<FBodySliderRow>(SliderId, TEXT("SetBodySlider"), /*bWarnIfRowMissing*/ false) : nullptr;
	if (!Row)
	{
		return false;
	}
	const float Clamped = FMath::Clamp(V, 0.f, 1.f);
	if (!ApplyBodySlider(*Row, Clamped))
	{
		return false;
	}
	BodySliderValues.Add(SliderId, Clamped);
	if (bBroadcast)
	{
		OnBodyChanged.Broadcast(this);
	}
	return true;
}

float ACreatorCharacter::GetBodySlider(FName SliderId) const
{
	if (const float* Value = BodySliderValues.Find(SliderId))
	{
		return *Value;
	}
	const FBodySliderRow* Row = BodySliders ? BodySliders->FindRow<FBodySliderRow>(SliderId, TEXT("GetBodySlider"), false) : nullptr;
	return Row ? Row->DefaultValue : 0.5f;
}

void ACreatorCharacter::SetBody(USkeletalMesh* Mesh, UDataTable* Sliders)
{
	BodySliders = Sliders;
	Body->SetSkeletalMeshAsset(Mesh);
	BaseBodyMesh = Mesh;
	ApplyBodySliders();
	UpdateHighlight();
}

void ACreatorCharacter::ResetBodySliders()
{
	BodySliderValues.Reset();
	ApplyBodySliders();
}

void ACreatorCharacter::ApplyBodySliders()
{
	if (!BodySliders)
	{
		return;
	}
	for (const FName& Id : BodySliders->GetRowNames())
	{
		const FBodySliderRow* Row = BodySliders->FindRow<FBodySliderRow>(Id, TEXT("ApplyBodySliders"));
		if (Row)
		{
			const float* Stored = BodySliderValues.Find(Id);
			ApplyBodySlider(*Row, Stored ? *Stored : Row->DefaultValue);
		}
	}
	OnBodyChanged.Broadcast(this);
}

FBox ACreatorCharacter::GetBodyBounds() const
{
	const USkeletalMesh* Mesh = BaseBodyMesh ? BaseBodyMesh.Get() : (Body ? Body->GetSkeletalMeshAsset() : nullptr);
	if (!Mesh)
	{
		FVector Origin, Extent;
		GetActorBounds(false, Origin, Extent);
		return FBox(Origin - Extent, Origin + Extent);
	}

	float RootScale = 1.f;
	if (const UBodyAnimInstance* Anim = Cast<UBodyAnimInstance>(Body->GetAnimInstance()))
	{
		RootScale = Anim->GetBoneScale(Mesh->GetRefSkeleton().GetBoneName(0));
	}
	const FBox Local = Mesh->GetImportedBounds().GetBox();
	return FBox(Local.Min * RootScale, Local.Max * RootScale).TransformBy(Body->GetComponentTransform());
}

// --- items -------------------------------------------------------------------------------------

void ACreatorCharacter::CreateAssembler(const TMap<EItemSlot, FName>& InitialItems)
{
	Assembler = NewObject<UCharacterAssembler>(this);
	// A new mesh clears morph weights (and Mutable meshes carry the item morphs): re-apply the sliders.
	Assembler->OnMeshChanged.AddUObject(this, &ACreatorCharacter::ApplyBodySliders);
	// Mutable's generated mesh has no picking bodies: the base body's physics asset goes on the component again.
	Assembler->OnMeshChanged.AddUObject(this, &ACreatorCharacter::ApplyPickPhysics);
	// New meshes come with new materials and components (leader pose): re-apply the look variant.
	Assembler->OnMeshChanged.AddUObject(this, &ACreatorCharacter::RefreshLook);
	// ... and new material instances: write the region colors again (after the look has wrapped them).
	Assembler->OnMeshChanged.AddUObject(this, &ACreatorCharacter::OnLookMaterialsChanged);
	TArray<UItemDefinition*> ItemList;
	for (const TObjectPtr<UItemDefinition>& Item : Items)
	{
		ItemList.Add(Item);
	}
	Assembler->Initialize(Body, AssemblyBackend, CharacterObject, ItemList);
	for (const TPair<EItemSlot, FName>& Entry : InitialItems)
	{
		Assembler->SetItem(Entry.Key, Entry.Value);
	}
}

void ACreatorCharacter::SetItemSetup(UObject* InCharacterObject, const TArray<UItemDefinition*>& InItems)
{
	CharacterObject = InCharacterObject;
	bCatalogBuilt = false;
	Items.Reset();
	for (UItemDefinition* Item : InItems)
	{
		Items.Add(Item);
	}
}

void ACreatorCharacter::SetItem(EItemSlot Slot, FName ItemId, FOnItemSwapped Done)
{
	if (!Assembler)
	{
		UE_LOG(LogADGame, Warning, TEXT("SetItem: items can only be changed in play."));
		Done.ExecuteIfBound(FItemSwapResult());
		return;
	}
	// Same path as a loaded character: change the slot in the current data, resolve, diff, apply.
	FCharacterData Next = ReadCharacterData();
	if (!CharacterApply::SetItemId(Next, Slot, ItemId.IsNone() ? FString() : ItemId.ToString()))
	{
		UE_LOG(LogADGame, Warning, TEXT("SetItem: slot %s is not a single-item slot of CharacterData."), *ItemSlots::ParameterName(Slot));
		FItemSwapResult Failed;
		Failed.Slot = Slot;
		Failed.ItemId = ItemId;
		Failed.Outcome = TEXT("NotSupported");
		Done.ExecuteIfBound(Failed);
		return;
	}
	TSharedRef<bool> bSwapped = MakeShared<bool>(false);
	ApplyCharacterData(Next,
		FOnCharacterApplied::CreateWeakLambda(this, [Slot, ItemId, Done, bSwapped](const FCharacterApplyResult& Result)
		{
			if (!*bSwapped)
			{
				FItemSwapResult NoSwap; // nothing to rebuild: already worn, or the slot has no items to show
				NoSwap.Slot = Slot;
				NoSwap.ItemId = ItemId;
				NoSwap.bSuccess = Result.ItemsNotRendered == 0;
				NoSwap.Outcome = Result.ItemsNotRendered == 0 ? TEXT("NoChange") : TEXT("NotSupported");
				Done.ExecuteIfBound(NoSwap);
			}
		}),
		FOnItemSwapped::CreateWeakLambda(this, [Done, bSwapped](const FItemSwapResult& Result)
		{
			*bSwapped = true;
			Done.ExecuteIfBound(Result);
		}));
}

// --- CharacterData -----------------------------------------------------------------------------

const FItemCatalog& ACreatorCharacter::GetCatalog() const
{
	if (!bCatalogBuilt)
	{
		Catalog = FItemCatalog();
		Catalog.Version = FItemCatalog::ConfiguredVersion();
		for (const TObjectPtr<UItemDefinition>& Item : Items)
		{
			if (Item)
			{
				Catalog.Add(FCatalogItem::FromDefinition(*Item));
			}
		}
		bCatalogBuilt = true;
	}
	return Catalog;
}

int32 ACreatorCharacter::ReapplyColors()
{
	TArray<USkeletalMeshComponent*> Components;
	if (Assembler)
	{
		Components = Assembler->GetMeshComponents();
	}
	else if (Body)
	{
		Components.Add(Body);
	}
	return CharacterColors::Apply(Components, CharacterColors::BuildTable(StoredData, &GetCatalog()));
}

FCharacterData ACreatorCharacter::ReadCharacterData() const
{
	const FItemCatalog& Cat = GetCatalog();
	FCharacterData Out = StoredData;
	if (Out.CatalogVersion.IsEmpty())
	{
		Out.CatalogVersion = Cat.Version;
	}
	for (const FName& Id : GetBodySliderIds())
	{
		// Neutral sliders the data doesn't mention stay out (missing = 0.5, and the 32 slider limit is the data's).
		const float Value = GetBodySlider(Id);
		if (Out.Body.Contains(Id.ToString()) || !FMath::IsNearlyEqual(Value, 0.5f, 1e-4f))
		{
			Out.Body.Add(Id.ToString(), Value);
		}
	}
	if (Assembler)
	{
		for (const TPair<EItemSlot, FString>& Entry : CharacterApply::ItemsOf(Out))
		{
			if (!Assembler->SupportsSlot(Entry.Key))
			{
				continue;
			}
			const FName Live = Assembler->GetItem(Entry.Key);
			const FString LiveId = Live.IsNone() ? FString() : Live.ToString();
			if (LiveId == Entry.Value)
			{
				continue;
			}
			// Worn item differs from the stored data (default items at start, swaps that were not requested through the data).
			CharacterApply::SetItemId(Out, Entry.Key, LiveId);
			if (TArray<FString>* Colors = CharacterApply::ItemColors(Out, Entry.Key))
			{
				const FCatalogItem* Item = Live.IsNone() ? nullptr : Cat.Find(Live);
				*Colors = Item ? CharacterApply::DefaultColors(*Item) : TArray<FString>();
			}
		}
	}
	return Out;
}

void ACreatorCharacter::ApplyCharacterData(const FCharacterData& Data, FOnCharacterApplied Done, FOnItemSwapped OnSwap)
{
	const double Start = FPlatformTime::Seconds();
	struct FApplyState
	{
		int32 Remaining = 0;
		FCharacterApplyResult Result;
		double Start = 0.0;
		FOnCharacterApplied Done;
	};
	TSharedRef<FApplyState> State = MakeShared<FApplyState>();
	State->Start = Start;
	State->Done = MoveTemp(Done);
	FCharacterApplyResult& Result = State->Result;

	// 1. Unknown / retired / misfit ids degrade to the replacement or the slot fallback (spec §4.1a).
	FCharacterData Next = Data;
	GetCatalog().ApplyFallbacks(Next, &Result.FallbackNotes);
	for (const FString& Note : Result.FallbackNotes)
	{
		UE_LOG(LogADGame, Display, TEXT("ApplyCharacterData: catalog fallback %s"), *Note);
	}

	// 2. What differs from the live character decides what happens (spec §5.3).
	Result.Diff = CharacterApply::Diff(ReadCharacterData(), Next);

	// 3. Sliders: morph weights and bone scales, this frame.
	bool bBodyChanged = false;
	for (const FString& Name : Result.Diff.Sliders)
	{
		const float* Value = Next.Body.Find(Name);
		bBodyChanged |= SetBodySliderInternal(FName(*Name), Value ? *Value : 0.5f, false);
	}
	if (bBodyChanged)
	{
		OnBodyChanged.Broadcast(this);
	}

	// 4. Colors: material parameters, this frame. The stored data is set first: mesh changes re-apply from it.
	StoredData = Next;
	if (Result.Diff.bColors)
	{
		Result.MaterialsColored = ReapplyColors();
	}
	Result.ImmediateMs = (FPlatformTime::Seconds() - Start) * 1000.0;

	// 5. Items: the only change that rebuilds the character mesh.
	TArray<TPair<EItemSlot, FName>> Swaps;
	for (const TPair<EItemSlot, FString>& Change : Result.Diff.Items)
	{
		if (Assembler && Assembler->SupportsSlot(Change.Key))
		{
			Swaps.Emplace(Change.Key, Change.Value.IsEmpty() ? NAME_None : FName(*Change.Value));
		}
		else
		{
			++Result.ItemsNotRendered;
		}
	}
	Result.ItemSwaps = Swaps.Num();
	State->Remaining = Swaps.Num();
	if (Swaps.IsEmpty())
	{
		Result.TotalMs = Result.ImmediateMs;
		State->Done.ExecuteIfBound(Result);
		return;
	}
	for (const TPair<EItemSlot, FName>& Swap : Swaps)
	{
		Assembler->SetItem(Swap.Key, Swap.Value, FOnItemSwapped::CreateWeakLambda(this, [State, OnSwap](const FItemSwapResult& Swapped)
		{
			if (!Swapped.bSuccess && !Swapped.bSuperseded)
			{
				State->Result.bSuccess = false;
			}
			OnSwap.ExecuteIfBound(Swapped);
			if (--State->Remaining == 0)
			{
				State->Result.TotalMs = (FPlatformTime::Seconds() - State->Start) * 1000.0;
				State->Done.ExecuteIfBound(State->Result);
			}
		}));
	}
}

namespace
{
	/** Relative paths are drafts under Saved/Characters (spec §4.3); ".json" is added when the name has no extension. */
	FString ResolveCharacterPath(const FString& Path)
	{
		FString Full = Path;
		if (FPaths::GetExtension(Full).IsEmpty())
		{
			Full += TEXT(".json");
		}
		return FPaths::IsRelative(Full) ? FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Characters"), Full) : Full;
	}
}

bool ACreatorCharacter::LoadCharacterFile(const FString& Path, FString& OutError, FOnCharacterApplied Done)
{
	const FString File = ResolveCharacterPath(Path);
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *File))
	{
		OutError = FString::Printf(TEXT("cannot read %s"), *File);
		return false;
	}
	FCharacterData Data;
	TArray<FCharacterDataError> Errors;
	if (!FCharacterDataJson::Load(Text, Data, Errors))
	{
		OutError = Errors.IsEmpty() ? FString(TEXT("invalid character data")) : Errors[0].ToString();
		return false;
	}
	// Catalog rules are not fatal when loading: unknown ids degrade to fallbacks in ApplyCharacterData (spec §4.1a).
	TArray<FCharacterDataError> CatalogErrors;
	GetCatalog().Validate(Data, CatalogErrors);
	for (const FCharacterDataError& Error : CatalogErrors)
	{
		UE_LOG(LogADGame, Display, TEXT("LoadCharacterFile: %s"), *Error.ToString());
	}
	ApplyCharacterData(Data, MoveTemp(Done));
	return true;
}

bool ACreatorCharacter::SaveCharacterFile(const FString& Path, FString& OutError) const
{
	const FString File = ResolveCharacterPath(Path);
	FCharacterData Data = ReadCharacterData();
	// CharacterData always names eyes, brows, mouth and pose (spec §4.1). Until the catalog has items for them (later M1 tasks)
	// the file gets placeholder ids so it is valid; they are unknown to the catalog and load as the (empty) slot fallback.
	struct FPlaceholder { EItemSlot Slot; const TCHAR* Id; };
	for (const FPlaceholder& Placeholder : { FPlaceholder{ EItemSlot::Eyes, TEXT("eyes_01") }, FPlaceholder{ EItemSlot::Brows, TEXT("brows_01") },
		FPlaceholder{ EItemSlot::Mouth, TEXT("mouth_01") }, FPlaceholder{ EItemSlot::Pose, TEXT("idle_01") } })
	{
		if (CharacterApply::GetItemId(Data, Placeholder.Slot).IsEmpty())
		{
			CharacterApply::SetItemId(Data, Placeholder.Slot, Placeholder.Id);
		}
	}
	TArray<FCharacterDataError> Errors;
	if (!FCharacterDataJson::Validate(Data, Errors))
	{
		OutError = Errors[0].ToString();
		return false;
	}
	if (!FFileHelper::SaveStringToFile(FCharacterDataJson::ToJsonString(Data, /*bPretty*/ true), *File, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
	{
		OutError = FString::Printf(TEXT("cannot write %s"), *File);
		return false;
	}
	return true;
}

void ACreatorCharacter::SetAssemblyBackend(ECharacterAssemblyBackend NewBackend)
{
	TMap<EItemSlot, FName> Current;
	if (Assembler)
	{
		for (const TObjectPtr<UItemDefinition>& Item : Items)
		{
			if (Item)
			{
				Current.Add(Item->Slot, Assembler->GetItem(Item->Slot));
			}
		}
		Assembler->OnMeshChanged.RemoveAll(this);
		Assembler->Shutdown();
		Assembler = nullptr;
	}
	AssemblyBackend = NewBackend;
	if (GetWorld() && GetWorld()->IsGameWorld())
	{
		CreateAssembler(Current);
	}
}

void ACreatorCharacter::RunItemBench(int32 Swaps, TFunction<void(const FItemBenchResult&)> Done)
{
	TArray<FName> Hair;
	TArray<FName> Tops;
	for (const TObjectPtr<UItemDefinition>& Item : Items)
	{
		if (Item && !Item->bRetired)
		{
			(Item->Slot == EItemSlot::Hair ? Hair : Tops).AddUnique(Item->ItemId);
		}
	}
	TSharedRef<FItemBenchState> State = MakeShared<FItemBenchState>();
	State->Done = MoveTemp(Done);
	if (!Assembler || Hair.Num() < 2)
	{
		UE_LOG(LogADGame, Warning, TEXT("ad.ItemBench: needs play and at least 2 hair items."));
		if (State->Done) { State->Done(FItemBenchResult()); }
		return;
	}
	Hair.Sort(FNameLexicalLess());
	// Alternate: next hair style, then top on/off (first top item, or none), ...
	FName Top = Tops.IsEmpty() ? NAME_None : Tops[0];
	const EItemSlot TopSlot = Top.IsNone() ? EItemSlot::Top : Items.FindByPredicate([&](const TObjectPtr<UItemDefinition>& I) { return I && I->ItemId == Top; })->Get()->Slot;
	bool bTopOn = !Assembler->GetItem(TopSlot).IsNone();
	int32 HairIndex = Hair.IndexOfByKey(Assembler->GetItem(EItemSlot::Hair));
	for (int32 Step = 0; Step < Swaps; ++Step)
	{
		if (Step % 2 == 0 || Top.IsNone())
		{
			HairIndex = (HairIndex + 1) % Hair.Num();
			State->Steps.Emplace(EItemSlot::Hair, Hair[HairIndex]);
		}
		else
		{
			bTopOn = !bTopOn;
			State->Steps.Emplace(TopSlot, bTopOn ? Top : NAME_None);
		}
	}
	UE_LOG(LogADGame, Display, TEXT("ad.ItemBench: %d swaps with the %s backend..."), Swaps, *StaticEnum<ECharacterAssemblyBackend>()->GetNameStringByValue(static_cast<int64>(AssemblyBackend)));
	RunBenchStep(State);
}

void ACreatorCharacter::RunBenchStep(TSharedRef<FItemBenchState> State)
{
	if (State->Index >= State->Steps.Num() || !Assembler)
	{
		TArray<FString> Lines;
		const FString Backend = StaticEnum<ECharacterAssemblyBackend>()->GetNameStringByValue(static_cast<int64>(AssemblyBackend));
		State->Samples.KeySort(TLess<FString>());
		for (const TPair<FString, TArray<double>>& Entry : State->Samples)
		{
			Lines.Add(FString::Printf(TEXT("ad.ItemBench %s %s: %s"), *Backend, *Entry.Key, *FLatencyStats::FromSamples(Entry.Value).ToString()));
		}
		Lines.Add(FString::Printf(TEXT("ad.ItemBench %s: %d failed swaps"), *Backend, State->Failures));
		for (const FString& Line : Lines)
		{
			UE_LOG(LogADGame, Display, TEXT("%s"), *Line);
		}
		if (State->Done)
		{
			FItemBenchResult Result;
			Result.Lines = Lines;
			Result.Samples = State->Samples;
			Result.Failures = State->Failures;
			State->Done(Result);
		}
		return;
	}
	const TPair<EItemSlot, FName> Step = State->Steps[State->Index++];
	Assembler->SetItem(Step.Key, Step.Value, FOnItemSwapped::CreateWeakLambda(this, [this, State](const FItemSwapResult& Result)
	{
		if (Result.bSuccess)
		{
			FString Key = ItemSlots::ParameterName(Result.Slot) + (Result.ItemId.IsNone() ? TEXT(" off") : TEXT(""));
			if (!Result.ItemId.IsNone() && !State->Seen.Contains(Result.ItemId))
			{
				State->Seen.Add(Result.ItemId);
				Key += TEXT(" (cold)");
			}
			State->Samples.FindOrAdd(Key).Add(Result.LatencyMs);
		}
		else
		{
			++State->Failures;
		}
		// Next swap on the next core tick (not the world timer, so it also runs in non-ticking test worlds);
		// synchronous results don't recurse.
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(this, [this, State](float)
		{
			RunBenchStep(State);
			return false;
		}));
	}));
}

// --- console commands (M0 debug control) -------------------------------------------------------

namespace
{
	ACreatorCharacter* FindCharacter(UWorld* World, const TCHAR* Command)
	{
		for (TActorIterator<ACreatorCharacter> It(World); It; ++It)
		{
			return *It;
		}
		UE_LOG(LogADGame, Warning, TEXT("%s: no CreatorCharacter in this world."), Command);
		return nullptr;
	}

	void BodyCommand(const TArray<FString>& Args, UWorld* World)
	{
		ACreatorCharacter* Character = FindCharacter(World, TEXT("ad.Body"));
		if (!Character)
		{
			return;
		}

		if (Args.Num() == 1 && Args[0].Equals(TEXT("reset"), ESearchCase::IgnoreCase))
		{
			Character->ResetBodySliders();
		}
		else if (Args.Num() == 2)
		{
			const float V = FCString::Atof(*Args[1]);
			if (!Character->SetBodySlider(FName(*Args[0]), V))
			{
				UE_LOG(LogADGame, Warning, TEXT("ad.Body: unknown slider '%s'."), *Args[0]);
			}
		}
		else if (Args.Num() != 0)
		{
			UE_LOG(LogADGame, Display, TEXT("Usage: ad.Body | ad.Body <slider> <0..1> | ad.Body reset"));
			return;
		}

		for (const FName& Id : Character->GetBodySliderIds())
		{
			UE_LOG(LogADGame, Display, TEXT("ad.Body %s = %.2f"), *Id.ToString(), Character->GetBodySlider(Id));
		}
	}

	void ItemCommand(const TArray<FString>& Args, UWorld* World)
	{
		ACreatorCharacter* Character = FindCharacter(World, TEXT("ad.Item"));
		if (!Character)
		{
			return;
		}
		if (Args.Num() == 2)
		{
			EItemSlot Slot;
			if (!ItemSlots::FromParameterName(Args[0], Slot))
			{
				UE_LOG(LogADGame, Warning, TEXT("ad.Item: unknown slot '%s'."), *Args[0]);
				return;
			}
			const FName ItemId = Args[1].Equals(TEXT("none"), ESearchCase::IgnoreCase) ? NAME_None : FName(*Args[1]);
			Character->SetItem(Slot, ItemId, FOnItemSwapped::CreateLambda([](const FItemSwapResult& Result)
			{
				UE_LOG(LogADGame, Display, TEXT("ad.Item %s = %s: %s (%s) in %.1f ms (%d frames)"), *ItemSlots::ParameterName(Result.Slot),
					Result.ItemId.IsNone() ? TEXT("none") : *Result.ItemId.ToString(),
					Result.bSuccess ? TEXT("done") : (Result.bSuperseded ? TEXT("superseded") : TEXT("FAILED")), *Result.Outcome, Result.LatencyMs, Result.Frames);
			}));
			return;
		}
		if (Args.Num() != 0)
		{
			UE_LOG(LogADGame, Display, TEXT("Usage: ad.Item | ad.Item <slot> <itemId|none>"));
			return;
		}
		const UCharacterAssembler* Assembler = Character->GetAssembler();
		for (const TObjectPtr<UItemDefinition>& Item : Character->GetItems())
		{
			if (Item)
			{
				const bool bWorn = Assembler && Assembler->GetItem(Item->Slot) == Item->ItemId;
				UE_LOG(LogADGame, Display, TEXT("ad.Item %s %s%s"), *ItemSlots::ParameterName(Item->Slot), *Item->ItemId.ToString(), bWorn ? TEXT(" (worn)") : TEXT(""));
			}
		}
	}

	void AssemblerCommand(const TArray<FString>& Args, UWorld* World)
	{
		ACreatorCharacter* Character = FindCharacter(World, TEXT("ad.Assembler"));
		if (!Character)
		{
			return;
		}
		if (Args.Num() == 1)
		{
			const int64 Value = StaticEnum<ECharacterAssemblyBackend>()->GetValueByNameString(Args[0]);
			if (Value == INDEX_NONE)
			{
				UE_LOG(LogADGame, Display, TEXT("Usage: ad.Assembler [mutable|leaderpose]"));
				return;
			}
			Character->SetAssemblyBackend(static_cast<ECharacterAssemblyBackend>(Value));
		}
		UE_LOG(LogADGame, Display, TEXT("ad.Assembler = %s"), *StaticEnum<ECharacterAssemblyBackend>()->GetNameStringByValue(static_cast<int64>(Character->GetAssemblyBackend())));
	}

	void ItemBenchCommand(const TArray<FString>& Args, UWorld* World)
	{
		if (ACreatorCharacter* Character = FindCharacter(World, TEXT("ad.ItemBench")))
		{
			Character->RunItemBench(Args.Num() > 0 ? FMath::Max(2, FCString::Atoi(*Args[0])) : 20);
		}
	}

	void CharLoadCommand(const TArray<FString>& Args, UWorld* World)
	{
		ACreatorCharacter* Character = FindCharacter(World, TEXT("ad.Char.Load"));
		if (!Character)
		{
			return;
		}
		if (Args.Num() != 1)
		{
			UE_LOG(LogADGame, Display, TEXT("Usage: ad.Char.Load <file>  (relative: Saved/Characters/<file>.json)"));
			return;
		}
		FString Error;
		const bool bOk = Character->LoadCharacterFile(Args[0], Error, FOnCharacterApplied::CreateLambda([](const FCharacterApplyResult& Result)
		{
			UE_LOG(LogADGame, Display, TEXT("ad.Char.Load applied: %d slider(s), colors %s, %d item swap(s), %d not rendered, %d fallback(s); sliders+colors %.3f ms, total %.1f ms"),
				Result.Diff.Sliders.Num(), Result.Diff.bColors ? TEXT("changed") : TEXT("same"), Result.ItemSwaps, Result.ItemsNotRendered, Result.FallbackNotes.Num(), Result.ImmediateMs, Result.TotalMs);
		}));
		if (!bOk)
		{
			UE_LOG(LogADGame, Warning, TEXT("ad.Char.Load: %s"), *Error);
		}
	}

	void CharSaveCommand(const TArray<FString>& Args, UWorld* World)
	{
		ACreatorCharacter* Character = FindCharacter(World, TEXT("ad.Char.Save"));
		if (!Character)
		{
			return;
		}
		if (Args.Num() != 1)
		{
			UE_LOG(LogADGame, Display, TEXT("Usage: ad.Char.Save <file>  (relative: Saved/Characters/<file>.json)"));
			return;
		}
		FString Error;
		if (Character->SaveCharacterFile(Args[0], Error))
		{
			UE_LOG(LogADGame, Display, TEXT("ad.Char.Save: saved %s"), *Args[0]);
		}
		else
		{
			UE_LOG(LogADGame, Warning, TEXT("ad.Char.Save: %s"), *Error);
		}
	}

	FAutoConsoleCommandWithWorldAndArgs GCharLoadCommand(
		TEXT("ad.Char.Load"),
		TEXT("Loads a CharacterData JSON file and applies it to the creator character (dev tool): 'ad.Char.Load <file>' (relative names live in Saved/Characters)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&CharLoadCommand));

	FAutoConsoleCommandWithWorldAndArgs GCharSaveCommand(
		TEXT("ad.Char.Save"),
		TEXT("Saves the creator character as a CharacterData JSON file (dev tool): 'ad.Char.Save <file>' (relative names live in Saved/Characters)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&CharSaveCommand));

	void ShotCommand(const TArray<FString>& Args, UWorld* World)
	{
		ACreatorCharacter* Character = FindCharacter(World, TEXT("ad.Shot"));
		if (!Character || Args.IsEmpty())
		{
			UE_LOG(LogADGame, Display, TEXT("Usage: ad.Shot <name> [yaw=0 focus=0.5 framed=1.1 elevation=0.05 [normal]]"));
			return;
		}
		CreatorShots::FView View;
		if (Args.Num() > 1) { View.Yaw = FCString::Atof(*Args[1]); }
		if (Args.Num() > 2) { View.FocusFraction = FCString::Atof(*Args[2]); }
		if (Args.Num() > 3) { View.FramedFraction = FCString::Atof(*Args[3]); }
		if (Args.Num() > 4) { View.ElevationFraction = FCString::Atof(*Args[4]); }
		if (Args.Num() > 5) { View.bWorldNormal = Args[5].Equals(TEXT("normal"), ESearchCase::IgnoreCase); }
		const FString File = CreatorShots::DefaultPath(Args[0]);
		const bool bSaved = CreatorShots::Capture(World, Character->GetBodyBounds(), View, File);
		UE_LOG(LogADGame, Display, TEXT("ad.Shot %s: %s"), bSaved ? TEXT("saved") : TEXT("FAILED"), *File);
	}

	FAutoConsoleCommandWithWorldAndArgs GShotCommand(
		TEXT("ad.Shot"),
		TEXT("Saves a review screenshot of the creator character (M0): 'ad.Shot <name> [yaw focus framed elevation]' -> Saved/Screenshots/Creator/<name>.png. Yaw 90 = right side; focus/framed/elevation are fractions of the body height."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&ShotCommand));

	FAutoConsoleCommandWithWorldAndArgs GBodyCommand(
		TEXT("ad.Body"),
		TEXT("Body sliders of the creator character (M0 debug). 'ad.Body' lists, 'ad.Body <slider> <0..1>' sets, 'ad.Body reset' resets."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&BodyCommand));

	FAutoConsoleCommandWithWorldAndArgs GItemCommand(
		TEXT("ad.Item"),
		TEXT("Items of the creator character (M0 debug, play only). 'ad.Item' lists, 'ad.Item <slot> <itemId|none>' swaps and logs the latency."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&ItemCommand));

	FAutoConsoleCommandWithWorldAndArgs GAssemblerCommand(
		TEXT("ad.Assembler"),
		TEXT("Item assembly backend of the creator character (M0, D18): 'ad.Assembler mutable' or 'ad.Assembler leaderpose'."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&AssemblerCommand));

	FAutoConsoleCommandWithWorldAndArgs GItemBenchCommand(
		TEXT("ad.ItemBench"),
		TEXT("Measures item swap latency (spec §5.3): 'ad.ItemBench [swaps]' alternates hair styles and the top, logs statistics."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&ItemBenchCommand));
}

// --- click-to-edit regions (FR-010, FR-011, spec §8.2a) ---

void ACreatorCharacter::OnRegionsLoaded()
{
	if (!BodyRegions && RegionsHandle.IsValid())
	{
		BodyRegions = Cast<UDataTable>(RegionsHandle->GetLoadedAsset());
		if (!BodyRegions)
		{
			UE_LOG(LogADGame, Warning, TEXT("CreatorCharacter: %s did not load; clicking regions is off."), *DefaultBodyRegionsPath.ToString());
		}
	}
}

void ACreatorCharacter::SetBodyRegions(UDataTable* Table)
{
	BodyRegions = Table;
}

void ACreatorCharacter::ApplyPickPhysics()
{
	UPhysicsAsset* Base = BaseBodyMesh ? BaseBodyMesh->GetPhysicsAsset() : nullptr;
	if (Base && Body && Body->GetPhysicsAsset() != Base)
	{
		Body->SetPhysicsAsset(Base, /*bForceReInit*/ true);
	}
}

TArray<FName> ACreatorCharacter::GetRegionIds() const
{
	return BodyRegions ? BodyRegions::GetRegionIds(*BodyRegions) : TArray<FName>();
}

const FBodyRegionRow* ACreatorCharacter::FindRegion(FName RegionId) const
{
	return BodyRegions ? BodyRegions->FindRow<FBodyRegionRow>(RegionId, TEXT("FindRegion"), false) : nullptr;
}

FName ACreatorCharacter::GetRegionForSlot(EItemSlot Slot) const
{
	return BodyRegions ? BodyRegions::FindRegionForSlot(*BodyRegions, Slot) : NAME_None;
}

bool ACreatorCharacter::HasItemInSlot(EItemSlot Slot) const
{
	if (Assembler && Assembler->SupportsSlot(Slot))
	{
		return !Assembler->GetItem(Slot).IsNone();
	}
	for (const TPair<EItemSlot, FString>& Entry : CharacterApply::ItemsOf(StoredData))
	{
		if (Entry.Key == Slot)
		{
			return !Entry.Value.IsEmpty();
		}
	}
	return false;
}

namespace
{
	/** Component-space transform of a bone in the reference pose. */
	FTransform RestBoneTransform(const FReferenceSkeleton& Ref, int32 BoneIndex)
	{
		FTransform T = FTransform::Identity;
		for (int32 I = BoneIndex; I != INDEX_NONE; I = Ref.GetParentIndex(I))
		{
			T = T * Ref.GetRefBonePose()[I];
		}
		return T;
	}
}

bool ACreatorCharacter::PickRegion(const FVector& RayStart, const FVector& RayDirection, FCreatorPickResult& Out) const
{
	Out = FCreatorPickResult();
	UWorld* World = GetWorld();
	if (!World || !Body || !BodyRegions || !BaseBodyMesh)
	{
		return false;
	}
	FCollisionQueryParams Params(SCENE_QUERY_STAT(CreatorPick), /*bTraceComplex*/ false);
	Params.bReturnPhysicalMaterial = false;
	FHitResult Hit;
	if (!World->LineTraceSingleByChannel(Hit, RayStart, RayStart + RayDirection.GetSafeNormal() * 5000.0, CREATOR_PICK_CHANNEL, Params)
		|| Hit.GetComponent() != Body)
	{
		return false;
	}
	Out.Body = Hit.BoneName;
	Out.Location = Hit.ImpactPoint;

	// Hit point in the reference pose's component space (so zones in the table are in a fixed space whatever the sliders did).
	const FReferenceSkeleton& Ref = BaseBodyMesh->GetRefSkeleton();
	const int32 BoneIndex = Ref.FindBoneIndex(Hit.BoneName);
	FVector RestPoint = Body->GetComponentTransform().InverseTransformPosition(Hit.ImpactPoint);
	if (BoneIndex != INDEX_NONE)
	{
		const FTransform Current = Body->GetSocketTransform(Hit.BoneName, RTS_Component);
		RestPoint = RestBoneTransform(Ref, BoneIndex).TransformPosition(Current.InverseTransformPosition(RestPoint));
	}
	Out.Region = BodyRegions::Resolve(*BodyRegions, Hit.BoneName, RestPoint, [this](EItemSlot Slot) { return HasItemInSlot(Slot); });
	return true;
}

void ACreatorCharacter::SetHighlightedRegion(FName RegionId)
{
	if (!FindRegion(RegionId))
	{
		RegionId = NAME_None;
	}
	if (RegionId == HighlightedRegion)
	{
		return;
	}
	HighlightedRegion = RegionId;
	// The capsules follow the bones: slider changes show in the bones one update later, so re-send them after each bone update
	// while a region is highlighted (SetHighlight ignores identical capsules). Nothing runs while no region is highlighted.
	if (Body && RegionId.IsNone() && HighlightBoneHandle.IsValid())
	{
		Body->UnregisterOnBoneTransformsFinalizedDelegate(HighlightBoneHandle);
		HighlightBoneHandle.Reset();
	}
	else if (Body && !RegionId.IsNone() && !HighlightBoneHandle.IsValid())
	{
		HighlightBoneHandle = Body->RegisterOnBoneTransformsFinalizedDelegate(FOnBoneTransformsFinalizedMultiCast::FDelegate::CreateWeakLambda(this, [this]() { UpdateHighlight(); }));
	}
	UpdateHighlight();
}

void ACreatorCharacter::UpdateHighlight()
{
	UCreatorLookSubsystem* Look = GetWorld() ? GetWorld()->GetSubsystem<UCreatorLookSubsystem>() : nullptr;
	if (!Look)
	{
		return;
	}
	const FBodyRegionRow* Row = FindRegion(HighlightedRegion);
	if (!Row || Row->Highlight.IsEmpty() || !Body || !BaseBodyMesh)
	{
		Look->ClearHighlight();
		return;
	}
	// Radii and offsets are cm at the reference height; the root bone's slider scale carries them to the current body.
	float Scale = 1.f;
	if (const UBodyAnimInstance* Anim = Cast<UBodyAnimInstance>(Body->GetAnimInstance()))
	{
		Scale = Anim->GetBoneScale(BaseBodyMesh->GetRefSkeleton().GetBoneName(0));
	}
	FCreatorHighlight Highlight;
	Highlight.ColorGroup = Row->HighlightColorGroup;
	const FTransform ToWorld = Body->GetComponentTransform();
	for (const FBodyRegionSegment& Segment : Row->Highlight)
	{
		if (Highlight.NumSegments >= BodyRegions::MaxSegments)
		{
			break;
		}
		const FVector A = ToWorld.TransformPosition(Body->GetSocketTransform(Segment.BoneA, RTS_Component).GetLocation() + Segment.OffsetA * Scale);
		const FVector B = ToWorld.TransformPosition(Body->GetSocketTransform(Segment.BoneB, RTS_Component).GetLocation() + Segment.OffsetB * Scale);
		Highlight.A[Highlight.NumSegments] = FVector4(A, Segment.Radius * Scale);
		Highlight.B[Highlight.NumSegments] = FVector4(B, 0.0);
		++Highlight.NumSegments;
	}
	Look->SetHighlight(Highlight);
}
