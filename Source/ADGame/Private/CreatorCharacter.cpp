#include "CreatorCharacter.h"

#include "ADGameLog.h"
#include "BodyAnimInstance.h"
#include "BodySliders.h"
#include "Components/SkeletalMeshComponent.h"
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

ACreatorCharacter::ACreatorCharacter()
{
	PrimaryActorTick.bCanEverTick = false;
	Tags.Add(ACreatorCameraRig::DefaultSubjectTag);

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Body = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Body"));
	Body->SetupAttachment(RootComponent);
	// Imported meshes face +Y (Blender -Y forward); the stage convention is +X (camera rig yaw 0).
	Body->SetRelativeRotation(FRotator(0.f, -90.f, 0.f));
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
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
	if (GetWorld() && GetWorld()->IsGameWorld())
	{
		CreateAssembler({});
		RefreshLook();
	}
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
	if (UCreatorLookSubsystem* Look = GetWorld() ? GetWorld()->GetSubsystem<UCreatorLookSubsystem>() : nullptr)
	{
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
	OnBodyChanged.Broadcast(this);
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
	// New meshes come with new materials and components (leader pose): re-apply the look variant.
	Assembler->OnMeshChanged.AddUObject(this, &ACreatorCharacter::RefreshLook);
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
	Assembler->SetItem(Slot, ItemId, MoveTemp(Done));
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
