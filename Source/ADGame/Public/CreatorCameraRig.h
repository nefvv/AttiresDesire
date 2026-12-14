#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "BodyRegions.h"
#include "CreatorOrbit.h"
#include "CreatorCameraRig.generated.h"

class ACreatorCharacter;
class UCameraComponent;

/**
 * Creator viewport camera (FR-001, FR-002, spec §5.1): orbits, zooms and pans around the subject
 * (the actor tagged SubjectTag) and blends to the presets full / upper / face.
 *
 * Updates are event-driven: input calls move the camera directly. The actor only ticks while a
 * preset blend runs (≤ PresetBlendSeconds), then disables its tick again.
 */
UCLASS()
class ADGAME_API ACreatorCameraRig : public APawn
{
	GENERATED_BODY()

public:
	ACreatorCameraRig();

	/** Sets the actor to orbit around and re-frames the current preset instantly. */
	UFUNCTION(BlueprintCallable, Category = "Creator|Camera")
	void SetSubject(AActor* InSubject);

	UFUNCTION(BlueprintPure, Category = "Creator|Camera")
	AActor* GetSubject() const { return Subject; }

	/**
	 * Re-reads the subject's size and keeps the current view relative to it (CreatorOrbit::Rescale).
	 * Called automatically when an ACreatorCharacter subject broadcasts OnBodyChanged.
	 */
	UFUNCTION(BlueprintCallable, Category = "Creator|Camera")
	void RefreshSubjectFrame();

	/** Switches to a preset, animated unless bInstant (FR-002: ≤ 400 ms). */
	UFUNCTION(BlueprintCallable, Category = "Creator|Camera")
	void ApplyPreset(ECreatorCameraPreset Preset, bool bInstant = false);

	/**
	 * Animated move to a body region's framing (FR-010): the row's Framing (fractions of the body height, like a preset)
	 * and, if the row sets one, its yaw; otherwise the current yaw stays. Same blend and orbit limits as the presets.
	 */
	void FocusRegion(const FBodyRegionRow& Region, bool bInstant = false);

	/** The state the camera is at or moving to (the blend target while blending). */
	const FCreatorOrbitState& GetTargetOrbitState() const { return bBlending ? BlendTo : State; }

	/** True after FocusRegion until a preset is applied (free orbit / pan / zoom keep it). */
	bool IsRegionFocus() const { return bRegionFocus; }

	/** Orbit by degrees around the subject's vertical axis (yaw) and up/down (positive elevation = camera higher). */
	UFUNCTION(BlueprintCallable, Category = "Creator|Camera")
	void AddOrbitInput(float DeltaYaw, float DeltaElevation);

	/** Zoom in notches (mouse wheel). Positive zooms in. */
	UFUNCTION(BlueprintCallable, Category = "Creator|Camera")
	void AddZoomSteps(float Steps);

	/** Pans the focus by a fraction of the visible view height (x right, y up). */
	UFUNCTION(BlueprintCallable, Category = "Creator|Camera")
	void AddPanInput(FVector2D ViewFraction);

	UFUNCTION(BlueprintPure, Category = "Creator|Camera")
	const FCreatorOrbitState& GetOrbitState() const { return State; }

	UFUNCTION(BlueprintPure, Category = "Creator|Camera")
	bool IsBlending() const { return bBlending; }

	UFUNCTION(BlueprintPure, Category = "Creator|Camera")
	ECreatorCameraPreset GetLastPreset() const { return LastPreset; }

	float GetHorizontalFov() const { return FieldOfView; }

	const FCreatorSubjectFrame& GetSubjectFrame() const { return SubjectFrame; }

	/** Tag that marks the subject actor in the stage map. */
	static const FName DefaultSubjectTag;

	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(VisibleAnywhere, Category = "Creator|Camera")
	TObjectPtr<UCameraComponent> Camera;

	UPROPERTY(EditAnywhere, Category = "Creator|Camera")
	FName SubjectTag = DefaultSubjectTag;

	UPROPERTY(EditAnywhere, Category = "Creator|Camera")
	TMap<ECreatorCameraPreset, FCreatorCameraPresetSpec> Presets;

	UPROPERTY(EditAnywhere, Category = "Creator|Camera")
	ECreatorCameraPreset InitialPreset = ECreatorCameraPreset::Full;

	UPROPERTY(EditAnywhere, Category = "Creator|Camera")
	FCreatorOrbitLimits Limits;

	/** Horizontal field of view in degrees. A narrow lens flattens the face less. */
	UPROPERTY(EditAnywhere, Category = "Creator|Camera", meta = (ClampMin = "10", ClampMax = "90"))
	float FieldOfView = 40.f;

	/** Preset switch duration (FR-002 requires ≤ 0.4 s). */
	UPROPERTY(EditAnywhere, Category = "Creator|Camera", meta = (ClampMin = "0", ClampMax = "0.4"))
	float PresetBlendSeconds = 0.35f;

	/** Distance factor per zoom notch (< 1). */
	UPROPERTY(EditAnywhere, Category = "Creator|Camera", meta = (ClampMin = "0.5", ClampMax = "0.99"))
	float ZoomStepFactor = 0.88f;

private:
	void MoveTo(const FCreatorOrbitState& Target, bool bInstant);
	void ApplyStateToCamera();
	FCreatorSubjectFrame ComputeSubjectFrame() const;
	void HandleSubjectBodyChanged(ACreatorCharacter* Character);
	void UnbindSubject();
	void CancelBlend();
	float GetViewAspectRatio() const;

	UPROPERTY(Transient)
	TObjectPtr<AActor> Subject;

	FCreatorSubjectFrame SubjectFrame;
	bool bHasSubjectFrame = false;
	FDelegateHandle BodyChangedHandle;
	FCreatorOrbitState State;
	FCreatorOrbitState BlendFrom;
	FCreatorOrbitState BlendTo;
	float BlendElapsed = 0.f;
	bool bBlending = false;
	ECreatorCameraPreset LastPreset = ECreatorCameraPreset::Full;
	bool bRegionFocus = false;
};
