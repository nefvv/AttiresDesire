#include "CreatorCameraRig.h"

#include "ADGameLog.h"
#include "Camera/CameraComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"

const FName ACreatorCameraRig::DefaultSubjectTag(TEXT("CreatorSubject"));

ACreatorCameraRig::ACreatorCameraRig()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false; // only ticks during preset blends

	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = false;
	bUseControllerRotationRoll = false;
	SetCanBeDamaged(false);

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	RootComponent = Camera;
	Camera->bUsePawnControlRotation = false;
	Camera->bConstrainAspectRatio = false;
	Camera->SetFieldOfView(FieldOfView);

	// Fractions of the subject's height; tuned on the 175 cm placeholder.
	Presets.Add(ECreatorCameraPreset::Full, FCreatorCameraPresetSpec{ 0.52f, 1.15f, 6.f });
	Presets.Add(ECreatorCameraPreset::Upper, FCreatorCameraPresetSpec{ 0.72f, 0.62f, 4.f });
	Presets.Add(ECreatorCameraPreset::Face, FCreatorCameraPresetSpec{ 0.90f, 0.24f, 2.f });
}

void ACreatorCameraRig::BeginPlay()
{
	Super::BeginPlay();
	Camera->SetFieldOfView(FieldOfView);
	LastPreset = InitialPreset;

	AActor* Found = nullptr;
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		if (It->ActorHasTag(SubjectTag))
		{
			Found = *It;
			break;
		}
	}
	if (!Found)
	{
		UE_LOG(LogADGame, Warning, TEXT("CreatorCameraRig: no actor tagged '%s' found, orbiting the world origin."), *SubjectTag.ToString());
	}
	SetSubject(Found);
}

void ACreatorCameraRig::SetSubject(AActor* InSubject)
{
	Subject = InSubject;
	RefreshSubjectFrame();
	ApplyPreset(LastPreset, /*bInstant*/ true);
}

void ACreatorCameraRig::RefreshSubjectFrame()
{
	if (Subject)
	{
		FVector Origin, Extent;
		Subject->GetActorBounds(/*bOnlyCollidingComponents*/ false, Origin, Extent, /*bIncludeFromChildActors*/ true);
		SubjectFrame = FCreatorSubjectFrame::FromBounds(Origin, Extent, Subject->GetActorRotation().Yaw);
	}
	else
	{
		SubjectFrame = FCreatorSubjectFrame();
	}
	CreatorOrbit::Clamp(State, Limits, SubjectFrame);
	ApplyStateToCamera();
}

void ACreatorCameraRig::ApplyPreset(ECreatorCameraPreset Preset, bool bInstant)
{
	const FCreatorCameraPresetSpec* Spec = Presets.Find(Preset);
	if (!Spec)
	{
		UE_LOG(LogADGame, Warning, TEXT("CreatorCameraRig: preset %d has no spec."), static_cast<int32>(Preset));
		return;
	}
	LastPreset = Preset;
	const FCreatorOrbitState Target = CreatorOrbit::MakePresetState(*Spec, SubjectFrame, State.Yaw, FieldOfView, GetViewAspectRatio(), Limits);

	if (bInstant || PresetBlendSeconds <= 0.f)
	{
		CancelBlend();
		State = Target;
		ApplyStateToCamera();
		return;
	}

	BlendFrom = State;
	BlendTo = Target;
	BlendElapsed = 0.f;
	bBlending = true;
	SetActorTickEnabled(true);
}

void ACreatorCameraRig::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!bBlending)
	{
		SetActorTickEnabled(false);
		return;
	}

	BlendElapsed += DeltaSeconds;
	const float T = BlendElapsed / PresetBlendSeconds;
	State = CreatorOrbit::Blend(BlendFrom, BlendTo, CreatorOrbit::EaseInOut(T));
	if (T >= 1.f)
	{
		State = BlendTo;
		CancelBlend();
	}
	ApplyStateToCamera();
}

void ACreatorCameraRig::AddOrbitInput(float DeltaYaw, float DeltaElevation)
{
	CancelBlend();
	CreatorOrbit::Orbit(State, DeltaYaw, DeltaElevation, Limits);
	CreatorOrbit::KeepAboveFloor(State, Limits, SubjectFrame);
	ApplyStateToCamera();
}

void ACreatorCameraRig::AddZoomSteps(float Steps)
{
	CancelBlend();
	CreatorOrbit::Zoom(State, FMath::Pow(ZoomStepFactor, Steps), Limits);
	CreatorOrbit::KeepAboveFloor(State, Limits, SubjectFrame); // zooming out while looking up would sink the camera
	ApplyStateToCamera();
}

void ACreatorCameraRig::AddPanInput(FVector2D ViewFraction)
{
	CancelBlend();
	const float ViewHeight = CreatorOrbit::VisibleHeightAtFocus(State, FieldOfView, GetViewAspectRatio());
	CreatorOrbit::Pan(State, ViewFraction.X * ViewHeight, ViewFraction.Y * ViewHeight, SubjectFrame);
	CreatorOrbit::KeepAboveFloor(State, Limits, SubjectFrame);
	ApplyStateToCamera();
}

void ACreatorCameraRig::CancelBlend()
{
	bBlending = false;
	SetActorTickEnabled(false);
}

void ACreatorCameraRig::ApplyStateToCamera()
{
	SetActorLocationAndRotation(CreatorOrbit::GetLocation(State, SubjectFrame), CreatorOrbit::GetRotation(State, SubjectFrame));
}

float ACreatorCameraRig::GetViewAspectRatio() const
{
	if (const UWorld* World = GetWorld())
	{
		if (const UGameViewportClient* Viewport = World->GetGameViewport())
		{
			FVector2D Size;
			Viewport->GetViewportSize(Size);
			if (Size.X > 0.0 && Size.Y > 0.0)
			{
				return static_cast<float>(Size.X / Size.Y);
			}
		}
	}
	return 16.f / 9.f;
}
