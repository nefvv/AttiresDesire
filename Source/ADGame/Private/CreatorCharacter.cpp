#include "CreatorCharacter.h"

#include "ADGameLog.h"
#include "BodySliders.h"
#include "Components/SkeletalMeshComponent.h"
#include "CreatorCameraRig.h"
#include "Engine/DataTable.h"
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
	// Morph targets move vertices beyond the reference-pose bounds (height slider).
	Body->SetBoundsScale(1.25f);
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
