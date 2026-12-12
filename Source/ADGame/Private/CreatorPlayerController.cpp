#include "CreatorPlayerController.h"

#include "ADGameLog.h"
#include "CreatorCameraRig.h"
#include "CreatorDevPanel.h"
#include "CreatorHUD.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"

namespace
{
	UInputAction* MakeAction(UObject* Outer, const TCHAR* Name, EInputActionValueType Type)
	{
		UInputAction* Action = NewObject<UInputAction>(Outer, Name);
		Action->ValueType = Type;
		return Action;
	}

	/** Maps a key and optionally negates it and/or swizzles X into Y (for 2D actions built from single keys). */
	void MapKey(UInputMappingContext* Context, UInputAction* Action, const FKey& Key, bool bNegate = false, bool bToY = false)
	{
		FEnhancedActionKeyMapping& Mapping = Context->MapKey(Action, Key);
		if (bToY)
		{
			UInputModifierSwizzleAxis* Swizzle = NewObject<UInputModifierSwizzleAxis>(Context);
			Swizzle->Order = EInputAxisSwizzle::YXZ;
			Mapping.Modifiers.Add(Swizzle);
		}
		if (bNegate)
		{
			Mapping.Modifiers.Add(NewObject<UInputModifierNegate>(Context));
		}
	}
}

ACreatorPlayerController::ACreatorPlayerController()
{
	bShowMouseCursor = true;
	bEnableClickEvents = false;
	bEnableMouseOverEvents = false;
}

void ACreatorPlayerController::BeginPlay()
{
	Super::BeginPlay();

	FInputModeGameAndUI InputMode;
	InputMode.SetHideCursorDuringCapture(false);
	InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	SetInputMode(InputMode);
}

void ACreatorPlayerController::BuildInputMappings()
{
	if (MappingContext)
	{
		return;
	}

	MouseLookAction = MakeAction(this, TEXT("IA_CreatorMouseLook"), EInputActionValueType::Axis2D);
	OrbitRateAction = MakeAction(this, TEXT("IA_CreatorOrbitRate"), EInputActionValueType::Axis2D);
	PanRateAction = MakeAction(this, TEXT("IA_CreatorPanRate"), EInputActionValueType::Axis2D);
	ZoomStepsAction = MakeAction(this, TEXT("IA_CreatorZoomSteps"), EInputActionValueType::Axis1D);
	ZoomRateAction = MakeAction(this, TEXT("IA_CreatorZoomRate"), EInputActionValueType::Axis1D);
	PresetFullAction = MakeAction(this, TEXT("IA_CreatorPresetFull"), EInputActionValueType::Boolean);
	PresetUpperAction = MakeAction(this, TEXT("IA_CreatorPresetUpper"), EInputActionValueType::Boolean);
	PresetFaceAction = MakeAction(this, TEXT("IA_CreatorPresetFace"), EInputActionValueType::Boolean);
	ToggleStatsAction = MakeAction(this, TEXT("IA_CreatorToggleStats"), EInputActionValueType::Boolean);
	ToggleDevPanelAction = MakeAction(this, TEXT("IA_CreatorToggleDevPanel"), EInputActionValueType::Boolean);

	MappingContext = NewObject<UInputMappingContext>(this, TEXT("IMC_CreatorStage"));
	UInputMappingContext* C = MappingContext;

	MapKey(C, MouseLookAction, EKeys::Mouse2D);

	MapKey(C, OrbitRateAction, EKeys::Gamepad_Right2D);
	MapKey(C, OrbitRateAction, EKeys::D);
	MapKey(C, OrbitRateAction, EKeys::A, /*bNegate*/ true);
	MapKey(C, OrbitRateAction, EKeys::W, false, /*bToY*/ true);
	MapKey(C, OrbitRateAction, EKeys::S, true, true);

	MapKey(C, PanRateAction, EKeys::Gamepad_Left2D);
	MapKey(C, PanRateAction, EKeys::Right);
	MapKey(C, PanRateAction, EKeys::Left, true);
	MapKey(C, PanRateAction, EKeys::Up, false, true);
	MapKey(C, PanRateAction, EKeys::Down, true, true);

	MapKey(C, ZoomStepsAction, EKeys::MouseWheelAxis);

	MapKey(C, ZoomRateAction, EKeys::E);
	MapKey(C, ZoomRateAction, EKeys::Q, true);
	MapKey(C, ZoomRateAction, EKeys::Gamepad_RightTriggerAxis);
	MapKey(C, ZoomRateAction, EKeys::Gamepad_LeftTriggerAxis, true);

	MapKey(C, PresetFullAction, EKeys::One);
	MapKey(C, PresetFullAction, EKeys::Gamepad_DPad_Down);
	MapKey(C, PresetUpperAction, EKeys::Two);
	MapKey(C, PresetUpperAction, EKeys::Gamepad_DPad_Left);
	MapKey(C, PresetFaceAction, EKeys::Three);
	MapKey(C, PresetFaceAction, EKeys::Gamepad_DPad_Up);

	MapKey(C, ToggleStatsAction, EKeys::F3);
	MapKey(C, ToggleDevPanelAction, EKeys::F6); // not F1: engine debug binding "viewmode wireframe" (BaseInput.ini)
}

void ACreatorPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
	BuildInputMappings();

	UEnhancedInputComponent* Input = Cast<UEnhancedInputComponent>(InputComponent);
	if (!Input)
	{
		UE_LOG(LogADGame, Error, TEXT("CreatorPlayerController: Enhanced Input is not the default input component class."));
		return;
	}

	Input->BindAction(MouseLookAction, ETriggerEvent::Triggered, this, &ACreatorPlayerController::OnMouseLook);
	Input->BindAction(OrbitRateAction, ETriggerEvent::Triggered, this, &ACreatorPlayerController::OnOrbitRate);
	Input->BindAction(PanRateAction, ETriggerEvent::Triggered, this, &ACreatorPlayerController::OnPanRate);
	Input->BindAction(ZoomStepsAction, ETriggerEvent::Triggered, this, &ACreatorPlayerController::OnZoomSteps);
	Input->BindAction(ZoomRateAction, ETriggerEvent::Triggered, this, &ACreatorPlayerController::OnZoomRate);
	Input->BindAction(PresetFullAction, ETriggerEvent::Started, this, &ACreatorPlayerController::OnPresetFull);
	Input->BindAction(PresetUpperAction, ETriggerEvent::Started, this, &ACreatorPlayerController::OnPresetUpper);
	Input->BindAction(PresetFaceAction, ETriggerEvent::Started, this, &ACreatorPlayerController::OnPresetFace);
	Input->BindAction(ToggleStatsAction, ETriggerEvent::Started, this, &ACreatorPlayerController::OnToggleStats);
	Input->BindAction(ToggleDevPanelAction, ETriggerEvent::Started, this, &ACreatorPlayerController::OnToggleDevPanel);

	if (ULocalPlayer* LP = GetLocalPlayer())
	{
		if (UEnhancedInputLocalPlayerSubsystem* Subsystem = LP->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>())
		{
			Subsystem->AddMappingContext(MappingContext, 0);
		}
	}
}

ACreatorCameraRig* ACreatorPlayerController::GetRig() const
{
	return Cast<ACreatorCameraRig>(GetPawn());
}

float ACreatorPlayerController::GetInputDeltaSeconds() const
{
	const UWorld* World = GetWorld();
	return World ? World->GetDeltaSeconds() : 0.f;
}

void ACreatorPlayerController::OnMouseLook(const FInputActionValue& Value)
{
	ACreatorCameraRig* Rig = GetRig();
	if (!Rig)
	{
		return;
	}
#if !UE_BUILD_SHIPPING
	if (CreatorDevPanel::BlocksCameraInput())
	{
		// Pointer over the developer panel or dragging its slider: no orbit/pan, and no jump afterwards.
		bWasDragging = false;
		return;
	}
#endif
	// Mouse2D only signals that the mouse moved. Its raw delta is in device counts, not screen pixels,
	// so the drag distance is measured from the cursor position instead (resolution-independent feel).
	const bool bOrbitDrag = IsInputKeyDown(EKeys::LeftMouseButton) || IsInputKeyDown(EKeys::MiddleMouseButton);
	const bool bPanDrag = !bOrbitDrag && IsInputKeyDown(EKeys::RightMouseButton);
	const bool bDragging = bOrbitDrag || bPanDrag;

	float CursorX = 0.f, CursorY = 0.f;
	const bool bHasCursor = GetMousePosition(CursorX, CursorY);
	const FVector2D Cursor(CursorX, CursorY);
	// With a visible cursor, Unreal sends no mouse-move events while no button is held, so a release is
	// never observed here. A drag only continues if the previous event was in the previous frame;
	// otherwise this event starts a new drag (no jump from where the last drag ended).
	const bool bContiguous = LastDragFrame != 0 && GFrameCounter - LastDragFrame <= 1;
	const bool bContinuesDrag = bDragging && bWasDragging && bHasCursor && bContiguous;
	const FVector2D ScreenDelta = bContinuesDrag ? Cursor - LastDragCursor : FVector2D::ZeroVector; // pixels, +Y = down
	LastDragCursor = Cursor;
	LastDragFrame = GFrameCounter;
	bWasDragging = bDragging && bHasCursor;
	if (!bContinuesDrag || ScreenDelta.IsNearlyZero())
	{
		return;
	}

	if (bOrbitDrag)
	{
		// Turntable feel: drag right spins the subject right, drag down looks from above.
		Rig->AddOrbitInput(-ScreenDelta.X * MouseOrbitDegreesPerPixel, ScreenDelta.Y * MouseOrbitDegreesPerPixel);
	}
	else
	{
		int32 SizeX = 0, SizeY = 0;
		GetViewportSize(SizeX, SizeY);
		if (SizeY > 0)
		{
			// Grab-and-drag: the subject follows the cursor (1:1 at MousePanScale = 1).
			Rig->AddPanInput(FVector2D(-ScreenDelta.X, ScreenDelta.Y) * MousePanScale / static_cast<double>(SizeY));
		}
	}
}

void ACreatorPlayerController::OnOrbitRate(const FInputActionValue& Value)
{
	if (ACreatorCameraRig* Rig = GetRig())
	{
		const FVector2D Axis = Value.Get<FVector2D>() * (OrbitRateDegrees * GetInputDeltaSeconds());
		Rig->AddOrbitInput(-Axis.X, Axis.Y);
	}
}

void ACreatorPlayerController::OnPanRate(const FInputActionValue& Value)
{
	if (ACreatorCameraRig* Rig = GetRig())
	{
		Rig->AddPanInput(Value.Get<FVector2D>() * (PanRateViewFractions * GetInputDeltaSeconds()));
	}
}

void ACreatorPlayerController::OnZoomSteps(const FInputActionValue& Value)
{
#if !UE_BUILD_SHIPPING
	if (CreatorDevPanel::BlocksCameraInput())
	{
		return;
	}
#endif
	if (ACreatorCameraRig* Rig = GetRig())
	{
		Rig->AddZoomSteps(Value.Get<float>());
	}
}

void ACreatorPlayerController::OnZoomRate(const FInputActionValue& Value)
{
	if (ACreatorCameraRig* Rig = GetRig())
	{
		Rig->AddZoomSteps(Value.Get<float>() * ZoomRateSteps * GetInputDeltaSeconds());
	}
}

void ACreatorPlayerController::OnPresetFull()
{
	if (ACreatorCameraRig* Rig = GetRig()) { Rig->ApplyPreset(ECreatorCameraPreset::Full); }
}

void ACreatorPlayerController::OnPresetUpper()
{
	if (ACreatorCameraRig* Rig = GetRig()) { Rig->ApplyPreset(ECreatorCameraPreset::Upper); }
}

void ACreatorPlayerController::OnPresetFace()
{
	if (ACreatorCameraRig* Rig = GetRig()) { Rig->ApplyPreset(ECreatorCameraPreset::Face); }
}

void ACreatorPlayerController::OnToggleStats()
{
	ACreatorHUD::ToggleStatsOverlay();
}

void ACreatorPlayerController::OnToggleDevPanel()
{
#if !UE_BUILD_SHIPPING
	CreatorDevPanel::Toggle(GetWorld());
#endif
}
