#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "CreatorPlayerController.generated.h"

class ACreatorCameraRig;
class UInputAction;
class UInputMappingContext;
struct FInputActionValue;

/**
 * Creator stage controller: mouse cursor stays visible (UI comes later), camera input goes to the
 * possessed ACreatorCameraRig. Bindings are built in code (M0 has no input assets yet).
 *
 * Mouse: LMB/MMB drag orbit, RMB drag pan, wheel zoom.
 * Keyboard: A/D + W/S orbit, arrows pan, Q/E zoom, 1/2/3 presets full/upper/face, F3 stats overlay,
 * F6 developer slider panel (non-Shipping). Mouse input over that panel (or while dragging one of its
 * sliders) never moves the camera.
 * Gamepad: right stick orbit, left stick pan, triggers zoom, D-pad down/left/up presets.
 */
UCLASS()
class ADGAME_API ACreatorPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	ACreatorPlayerController();

protected:
	virtual void BeginPlay() override;
	virtual void SetupInputComponent() override;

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
};
