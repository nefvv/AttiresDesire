#include "CreatorCharacter.h"

#include "ADGameLog.h"
#include "BodyAnimInstance.h"
#include "BodySliders.h"
#include "Components/SkeletalMeshComponent.h"
#include "CreatorCameraRig.h"
#include "Engine/DataTable.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"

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

void ACreatorCharacter::BeginPlay()
{
	Super::BeginPlay();
	ApplyBodySliders();
}

TArray<FName> ACreatorCharacter::GetBodySliderIds() const
{
	return BodySliders ? BodySliders->GetRowNames() : TArray<FName>();
}

bool ACreatorCharacter::SetBodySlider(FName SliderId, float V)
{
	const FBodySliderRow* Row = BodySliders ? BodySliders->FindRow<FBodySliderRow>(SliderId, TEXT("SetBodySlider"), /*bWarnIfRowMissing*/ false) : nullptr;
	if (!Row)
	{
		return false;
	}
	const float Clamped = FMath::Clamp(V, 0.f, 1.f);
	if (!BodySliders::Apply(Body, *Row, Clamped))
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
			BodySliders::Apply(Body, *Row, Stored ? *Stored : Row->DefaultValue);
		}
	}
	OnBodyChanged.Broadcast(this);
}

FBox ACreatorCharacter::GetBodyBounds() const
{
	const USkeletalMesh* Mesh = Body ? Body->GetSkeletalMeshAsset() : nullptr;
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

// --- ad.Body console command (M0 debug control) ------------------------------------------------

namespace
{
	void BodyCommand(const TArray<FString>& Args, UWorld* World)
	{
		ACreatorCharacter* Character = nullptr;
		for (TActorIterator<ACreatorCharacter> It(World); It; ++It)
		{
			Character = *It;
			break;
		}
		if (!Character)
		{
			UE_LOG(LogADGame, Warning, TEXT("ad.Body: no CreatorCharacter in this world."));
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

	FAutoConsoleCommandWithWorldAndArgs GBodyCommand(
		TEXT("ad.Body"),
		TEXT("Body sliders of the creator character (M0 debug). 'ad.Body' lists, 'ad.Body <slider> <0..1>' sets, 'ad.Body reset' resets."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&BodyCommand));
}
