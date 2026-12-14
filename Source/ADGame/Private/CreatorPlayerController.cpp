#include "CreatorPlayerController.h"

#include "ADGameLog.h"
#include "BodyRegions.h"
#include "CreatorCameraRig.h"
#include "CreatorCharacter.h"
#include "CreatorDevPanel.h"
#include "CreatorHUD.h"
#include "CreatorUiHooks.h"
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

namespace
{
	/** The pointer is over the creator UI, the developer panel, or one of their sliders is being dragged. */
	bool IsPointerOverUi()
	{
#if !UE_BUILD_SHIPPING
		if (CreatorDevPanel::BlocksCameraInput())
		{
			return true;
		}
#endif
		return CreatorUiHooks::IsCameraInputBlocked();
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
	SelectAction = MakeAction(this, TEXT("IA_CreatorSelect"), EInputActionValueType::Boolean);
	BackAction = MakeAction(this, TEXT("IA_CreatorBack"), EInputActionValueType::Boolean);
	CycleNextAction = MakeAction(this, TEXT("IA_CreatorCycleNext"), EInputActionValueType::Boolean);
	CyclePreviousAction = MakeAction(this, TEXT("IA_CreatorCyclePrevious"), EInputActionValueType::Boolean);
	ConfirmAction = MakeAction(this, TEXT("IA_CreatorConfirm"), EInputActionValueType::Boolean);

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

	// Click-to-edit (FR-010, FR-011). Gamepad: shoulders cycle, A selects, B goes back (the D-pad keeps the camera presets).
	MapKey(C, SelectAction, EKeys::LeftMouseButton);
	MapKey(C, BackAction, EKeys::Escape);
	MapKey(C, BackAction, EKeys::BackSpace);
	MapKey(C, BackAction, EKeys::Gamepad_FaceButton_Right);
	MapKey(C, CycleNextAction, EKeys::RightBracket);
	MapKey(C, CycleNextAction, EKeys::Tab);
	MapKey(C, CycleNextAction, EKeys::Gamepad_RightShoulder);
	MapKey(C, CyclePreviousAction, EKeys::LeftBracket);
	MapKey(C, CyclePreviousAction, EKeys::Gamepad_LeftShoulder);
	MapKey(C, ConfirmAction, EKeys::Enter);
	MapKey(C, ConfirmAction, EKeys::Gamepad_FaceButton_Bottom);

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
	Input->BindAction(SelectAction, ETriggerEvent::Started, this, &ACreatorPlayerController::OnSelectPressed);
	Input->BindAction(SelectAction, ETriggerEvent::Completed, this, &ACreatorPlayerController::OnSelectReleased);
	Input->BindAction(BackAction, ETriggerEvent::Started, this, &ACreatorPlayerController::OnBack);
	Input->BindAction(CycleNextAction, ETriggerEvent::Started, this, &ACreatorPlayerController::OnCycleNext);
	Input->BindAction(CyclePreviousAction, ETriggerEvent::Started, this, &ACreatorPlayerController::OnCyclePrevious);
	Input->BindAction(ConfirmAction, ETriggerEvent::Started, this, &ACreatorPlayerController::OnConfirm);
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
	if (IsPointerOverUi())
	{
		// Pointer over the developer panel or dragging its slider: no orbit/pan, and no jump afterwards.
		bWasDragging = false;
		return;
	}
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
	if (IsPointerOverUi())
	{
		return;
	}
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

// --- click-to-edit regions (FR-010, FR-011, spec §8.2a) ---

ACreatorCharacter* ACreatorPlayerController::GetSubjectCharacter() const
{
	const ACreatorCameraRig* Rig = GetRig();
	return Rig ? Cast<ACreatorCharacter>(Rig->GetSubject()) : nullptr;
}

bool ACreatorPlayerController::IsRegionAvailable(const ACreatorCharacter& Subject, FName RegionId) const
{
	const FBodyRegionRow* Row = Subject.FindRegion(RegionId);
	if (!Row)
	{
		return false;
	}
	return !Row->bRequiresItem || Row->ItemSlots.ContainsByPredicate([&Subject](EItemSlot Slot) { return Subject.HasItemInSlot(Slot); });
}

bool ACreatorPlayerController::SelectRegion(FName RegionId)
{
	ACreatorCharacter* Subject = GetSubjectCharacter();
	ACreatorCameraRig* Rig = GetRig();
	if (!Subject || !Rig || !IsRegionAvailable(*Subject, RegionId))
	{
		return false;
	}
	const FBodyRegionRow* Row = Subject->FindRegion(RegionId);
	SelectedRegion = RegionId;
	Rig->FocusRegion(*Row);
	OnRegionSelected.Broadcast(RegionId, Row->Category, Row->SubSection);
	return true;
}

void ACreatorPlayerController::ClearSelection()
{
	if (SelectedRegion.IsNone())
	{
		return;
	}
	SelectedRegion = NAME_None;
	if (ACreatorCameraRig* Rig = GetRig())
	{
		Rig->ApplyPreset(ECreatorCameraPreset::Full);
	}
	OnSelectionCleared.Broadcast();
}

void ACreatorPlayerController::SetHoveredRegion(FName RegionId)
{
	if (RegionId == HoveredRegion)
	{
		return;
	}
	HoveredRegion = RegionId;
	if (ACreatorCharacter* Subject = GetSubjectCharacter())
	{
		Subject->SetHighlightedRegion(RegionId);
	}
	OnRegionHovered.Broadcast(RegionId);
}

FName ACreatorPlayerController::CycleRegion(int32 Direction)
{
	const ACreatorCharacter* Subject = GetSubjectCharacter();
	if (!Subject || Direction == 0)
	{
		return NAME_None;
	}
	const TArray<FName> Ids = Subject->GetRegionIds();
	if (Ids.IsEmpty())
	{
		return NAME_None;
	}
	// Start from what is highlighted, else from the selection; with neither, "next" starts at the first and "previous" at the last.
	const FName From = !HoveredRegion.IsNone() ? HoveredRegion : SelectedRegion;
	int32 Index = Ids.IndexOfByKey(From);
	const int32 Step = Direction > 0 ? 1 : -1;
	if (Index == INDEX_NONE)
	{
		Index = Step > 0 ? -1 : 0;
	}
	for (int32 Tries = 0; Tries < Ids.Num(); ++Tries)
	{
		Index = (Index + Step + Ids.Num()) % Ids.Num();
		if (IsRegionAvailable(*Subject, Ids[Index]))
		{
			bHoverPinned = true;
			SetHoveredRegion(Ids[Index]);
			return Ids[Index];
		}
	}
	return NAME_None;
}

bool ACreatorPlayerController::ConfirmCycledRegion()
{
	return !HoveredRegion.IsNone() && SelectRegion(HoveredRegion);
}

void ACreatorPlayerController::BeginSelectClick(const FVector2D& Cursor, FName Region, bool bOnCharacter)
{
	Click.Press(Cursor);
	PressedRegion = Region;
	bPressedOnCharacter = bOnCharacter;
}

void ACreatorPlayerController::MoveSelectClick(const FVector2D& Cursor)
{
	Click.Move(Cursor);
	if (Click.IsDrag(ClickThresholdPixels))
	{
		SetHoveredRegion(NAME_None); // no highlight during drags
	}
}

bool ACreatorPlayerController::EndSelectClick(const FVector2D& Cursor)
{
	const bool bClick = Click.Release(Cursor, ClickThresholdPixels);
	if (bClick)
	{
		if (!PressedRegion.IsNone())
		{
			SelectRegion(PressedRegion);
		}
		else if (!bPressedOnCharacter)
		{
			ClearSelection(); // click on the background: back to the full view (FR-010)
		}
	}
	PressedRegion = NAME_None;
	bPressedOnCharacter = false;
	return bClick;
}

bool ACreatorPlayerController::PickAtCursor(const FVector2D& Cursor, FCreatorPickResult& Out) const
{
	const ACreatorCharacter* Subject = GetSubjectCharacter();
	FVector Origin, Direction;
	if (!Subject || !DeprojectScreenPositionToWorld(Cursor.X, Cursor.Y, Origin, Direction))
	{
		return false;
	}
	return Subject->PickRegion(Origin, Direction, Out);
}

void ACreatorPlayerController::OnSelectPressed()
{
	if (IsPointerOverUi())
	{
		return;
	}
	float X = 0.f, Y = 0.f;
	if (!GetMousePosition(X, Y))
	{
		return;
	}
	const FVector2D Cursor(X, Y);
	FCreatorPickResult Pick;
	const bool bHit = PickAtCursor(Cursor, Pick);
	BeginSelectClick(Cursor, bHit ? Pick.Region : FName(NAME_None), bHit);
}

void ACreatorPlayerController::OnSelectReleased()
{
	float X = 0.f, Y = 0.f;
	GetMousePosition(X, Y);
	EndSelectClick(FVector2D(X, Y));
}

void ACreatorPlayerController::OnBack()
{
	ClearSelection();
}

void ACreatorPlayerController::OnCycleNext()
{
	CycleRegion(+1);
}

void ACreatorPlayerController::OnCyclePrevious()
{
	CycleRegion(-1);
}

void ACreatorPlayerController::OnConfirm()
{
	ConfirmCycledRegion();
}

void ACreatorPlayerController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);
	UpdateHover(); // polling the cursor is input handling, not character logic; it returns at once while the cursor rests
}

void ACreatorPlayerController::UpdateHover()
{
	const ACreatorCharacter* Subject = GetSubjectCharacter();
	if (!Subject || !Subject->GetBodyRegions())
	{
		return;
	}
	float X = 0.f, Y = 0.f;
	if (!GetMousePosition(X, Y))
	{
		return; // cursor outside the window: keep the state
	}
	const FVector2D Cursor(X, Y);
	const bool bButtonDown = IsInputKeyDown(EKeys::LeftMouseButton) || IsInputKeyDown(EKeys::MiddleMouseButton) || IsInputKeyDown(EKeys::RightMouseButton);
	if (bButtonDown)
	{
		MoveSelectClick(Cursor);
		SetHoveredRegion(NAME_None);
		LastHoverCursor = FVector2D(-1.0, -1.0); // pick again as soon as the button is up
		bHoverPinned = false;
		return;
	}
	const ACreatorCameraRig* Rig = GetRig();
	const bool bCursorMoved = !Cursor.Equals(LastHoverCursor, 0.5);
	if (bHoverPinned && !bCursorMoved)
	{
		return;
	}
	if (!bCursorMoved && !(Rig && Rig->IsBlending()))
	{
		return; // nothing changed since the last trace
	}
	LastHoverCursor = Cursor;
	bHoverPinned = false;
	if (IsPointerOverUi())
	{
		SetHoveredRegion(NAME_None);
		return;
	}
	FCreatorPickResult Pick;
	SetHoveredRegion(PickAtCursor(Cursor, Pick) ? Pick.Region : FName(NAME_None));
}
