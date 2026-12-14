#pragma once

#include "CoreMinimal.h"
#include "CreatorCharacter.h"
#include "CreatorClick.h"
#include "GameFramework/PlayerController.h"
#include "CreatorPlayerController.generated.h"

class ACreatorCameraRig;
class UInputAction;
class UInputMappingContext;
struct FInputActionValue;

/** A body region was selected by click, keyboard or gamepad (FR-010, FR-011): the creator UI opens Category (and SubSection) for it. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnCreatorRegionSelected, FName, RegionId, FName, Category, FName, SubSection);
/** Selection cleared (Escape / back / click on the background); the camera goes back to the full view. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnCreatorSelectionCleared);
/** The region under the cursor (or the cycled one) changed; NAME_None = none. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnCreatorRegionHovered, FName, RegionId);

/**
 * Creator stage controller: mouse cursor stays visible (UI comes later), camera input goes to the
 * possessed ACreatorCameraRig. Bindings are built in code (M0 has no input assets yet).
 *
 * Mouse: LMB/MMB drag orbit, RMB drag pan, wheel zoom.
 * Keyboard: A/D + W/S orbit, arrows pan, Q/E zoom, 1/2/3 presets full/upper/face, F3 stats overlay,
 * F6 developer slider panel (non-Shipping). Mouse input over that panel (or while dragging one of its
 * sliders) never moves the camera.
 * Gamepad: right stick orbit, left stick pan, triggers zoom, D-pad down/left/up presets.
 *
 * Click-to-edit (FR-010, FR-011, spec §8.2a): hovering the character highlights the region under the cursor; a click
 * (LMB press + release with the cursor moving at most ClickThresholdPixels) selects it, which moves the camera to the
 * region's framing and broadcasts OnRegionSelected. A drag orbits as before and never selects. Escape / Backspace /
 * gamepad B / a click on the background clear the selection and return to the full view. Cycling without the mouse:
 * `]` or Tab / gamepad right shoulder = next region, `[` / left shoulder = previous, Enter / gamepad A = select the
 * cycled region.
 */
UCLASS()
class ADGAME_API ACreatorPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	ACreatorPlayerController();

	/** Selects a region of the possessed rig's subject: camera focus + OnRegionSelected. False if the region doesn't exist or isn't available (hair without hair). */
	UFUNCTION(BlueprintCallable, Category = "Creator|Regions")
	bool SelectRegion(FName RegionId);

	/** Clears the selection and animates back to the full-body view. No effect without a selection. */
	UFUNCTION(BlueprintCallable, Category = "Creator|Regions")
	void ClearSelection();

	/** Moves the hover highlight to the next (+1) or previous (-1) available region, starting from the selected one; wraps around. Returns the region. */
	UFUNCTION(BlueprintCallable, Category = "Creator|Regions")
	FName CycleRegion(int32 Direction);

	/** Selects the region the highlight is on (the cycled one). */
	UFUNCTION(BlueprintCallable, Category = "Creator|Regions")
	bool ConfirmCycledRegion();

	/** Sets the highlighted region (mouse hover, cycling). NAME_None clears it. */
	UFUNCTION(BlueprintCallable, Category = "Creator|Regions")
	void SetHoveredRegion(FName RegionId);

	UFUNCTION(BlueprintPure, Category = "Creator|Regions")
	FName GetSelectedRegion() const { return SelectedRegion; }

	UFUNCTION(BlueprintPure, Category = "Creator|Regions")
	FName GetHoveredRegion() const { return HoveredRegion; }

	/** The left mouse button went down at Cursor with Region under it (NAME_None if none); bOnCharacter: the ray hit the body. Tests call this directly. */
	void BeginSelectClick(const FVector2D& Cursor, FName Region, bool bOnCharacter);

	/** The cursor moved with the button held. */
	void MoveSelectClick(const FVector2D& Cursor);

	/** The button went up. A click selects the pressed region (or clears the selection when it was the background); a drag does nothing. Returns true for a click. */
	bool EndSelectClick(const FVector2D& Cursor);

	/** Picks under Cursor (viewport pixels) with the possessed rig's camera; false if the ray hit no character body. */
	bool PickAtCursor(const FVector2D& Cursor, FCreatorPickResult& Out) const;

	UPROPERTY(BlueprintAssignable, Category = "Creator|Regions")
	FOnCreatorRegionSelected OnRegionSelected;

	UPROPERTY(BlueprintAssignable, Category = "Creator|Regions")
	FOnCreatorSelectionCleared OnSelectionCleared;

	UPROPERTY(BlueprintAssignable, Category = "Creator|Regions")
	FOnCreatorRegionHovered OnRegionHovered;

protected:
	virtual void BeginPlay() override;
	virtual void SetupInputComponent() override;
	virtual void PlayerTick(float DeltaTime) override;

	/** A press whose cursor moves at most this many pixels is a click (selects a region); beyond it, it is a drag (orbit). */
	UPROPERTY(EditAnywhere, Category = "Creator|Input", meta = (ClampMin = "0"))
	float ClickThresholdPixels = CreatorClick::DefaultThresholdPixels;

	/** Degrees of orbit per pixel of cursor movement (LMB/MMB drag). */
	UPROPERTY(EditAnywhere, Category = "Creator|Input")
	float MouseOrbitDegreesPerPixel = 0.35f;

	/** RMB drag pan speed; 1 = the subject stays under the cursor. */
	UPROPERTY(EditAnywhere, Category = "Creator|Input")
	float MousePanScale = 1.f;

	/** Orbit speed for keys and sticks, degrees per second. */
	UPROPERTY(EditAnywhere, Category = "Creator|Input")
	float OrbitRateDegrees = 120.f;

	/** Pan speed for keys and sticks, view heights per second. */
	UPROPERTY(EditAnywhere, Category = "Creator|Input")
	float PanRateViewFractions = 0.6f;

	/** Zoom speed for keys and triggers, wheel notches per second. */
	UPROPERTY(EditAnywhere, Category = "Creator|Input")
	float ZoomRateSteps = 8.f;

private:
	void BuildInputMappings();
	ACreatorCameraRig* GetRig() const;
	float GetInputDeltaSeconds() const;

	void OnMouseLook(const FInputActionValue& Value);
	void OnOrbitRate(const FInputActionValue& Value);
	void OnPanRate(const FInputActionValue& Value);
	void OnZoomSteps(const FInputActionValue& Value);
	void OnZoomRate(const FInputActionValue& Value);
	void OnPresetFull();
	void OnPresetUpper();
	void OnPresetFace();
	void OnToggleStats();
	void OnToggleDevPanel();
	void OnSelectPressed();
	void OnSelectReleased();
	void OnBack();
	void OnCycleNext();
	void OnCyclePrevious();
	void OnConfirm();

	ACreatorCharacter* GetSubjectCharacter() const;
	/** Hover polling: the cursor moved (or the camera did) -> pick again; no highlight while a button is held. */
	void UpdateHover();
	bool IsRegionAvailable(const ACreatorCharacter& Character, FName RegionId) const;

	CreatorClick::FTracker Click;
	FName PressedRegion;
	bool bPressedOnCharacter = false;
	FName SelectedRegion;
	FName HoveredRegion;
	FVector2D LastHoverCursor = FVector2D(-1.0, -1.0);
	/** Hover set by cycling (keyboard / gamepad) stays until the mouse moves. */
	bool bHoverPinned = false;

	/** Cursor position at the previous mouse event while dragging (screen pixels). */
	FVector2D LastDragCursor = FVector2D::ZeroVector;
	uint64 LastDragFrame = 0;
	bool bWasDragging = false;

	UPROPERTY(Transient)
	TObjectPtr<UInputMappingContext> MappingContext;

	UPROPERTY(Transient) TObjectPtr<UInputAction> MouseLookAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> OrbitRateAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> PanRateAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> ZoomStepsAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> ZoomRateAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> PresetFullAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> PresetUpperAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> PresetFaceAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> ToggleStatsAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> ToggleDevPanelAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> SelectAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> BackAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> CycleNextAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> CyclePreviousAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> ConfirmAction;
};
