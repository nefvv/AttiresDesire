#pragma once

#include "CoreMinimal.h"
#include "CreatorOrbit.generated.h"

/** Camera presets of the creator viewport (FR-002). */
UENUM(BlueprintType)
enum class ECreatorCameraPreset : uint8
{
	Full,
	Upper,
	Face
};

/** How a preset frames the subject, relative to its height so it adapts to the height slider. */
USTRUCT(BlueprintType)
struct ADGAME_API FCreatorCameraPresetSpec
{
	GENERATED_BODY()

	/** Height of the orbit focus above the subject's feet, as a fraction of its height. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera", meta = (ClampMin = "0", ClampMax = "1"))
	float FocusHeightRatio = 0.5f;

	/** Vertical extent that fills the view, as a fraction of the subject's height. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera", meta = (ClampMin = "0.05"))
	float FramedHeightRatio = 1.15f;

	/** Camera elevation in degrees (positive = above, looking down). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera")
	float Elevation = 5.f;
};

/** Limits for user camera input. */
USTRUCT(BlueprintType)
struct ADGAME_API FCreatorOrbitLimits
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera")
	float MinElevation = -30.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera")
	float MaxElevation = 70.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera", meta = (ClampMin = "1"))
	float MinDistance = 35.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera", meta = (ClampMin = "1"))
	float MaxDistance = 800.f;

	/** The camera never goes lower than this above the subject's feet (cm), so it can't look from under the floor. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera", meta = (ClampMin = "0"))
	float MinCameraHeight = 15.f;
};

/** World-space description of the subject the camera orbits. */
struct ADGAME_API FCreatorSubjectFrame
{
	/** Bottom center of the subject's bounds (feet). */
	FVector Base = FVector::ZeroVector;
	/** Height of the bounds in cm. */
	float Height = 175.f;
	/** Horizontal half extent in cm, used to keep panning on the subject. */
	float Radius = 30.f;
	/** Yaw the subject faces; orbit yaw 0 looks at its front. */
	float FacingYaw = 0.f;

	static FCreatorSubjectFrame FromBounds(const FVector& Origin, const FVector& Extent, float FacingYaw);
};

/** Orbit camera state. Yaw is relative to the subject's front, in (-180, 180]. */
USTRUCT(BlueprintType)
struct ADGAME_API FCreatorOrbitState
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Camera")
	FVector Focus = FVector(0.f, 0.f, 90.f);

	UPROPERTY(BlueprintReadOnly, Category = "Camera")
	float Yaw = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Camera")
	float Elevation = 5.f;

	UPROPERTY(BlueprintReadOnly, Category = "Camera")
	float Distance = 300.f;
};

/** Pure camera math for ACreatorCameraRig, kept separate so it can be unit tested. */
namespace CreatorOrbit
{
	/** Rotates around the focus. Elevation is clamped, yaw wraps. */
	ADGAME_API void Orbit(FCreatorOrbitState& State, float DeltaYaw, float DeltaElevation, const FCreatorOrbitLimits& Limits);

	/** Multiplies the distance by Factor (< 1 zooms in) and clamps it. */
	ADGAME_API void Zoom(FCreatorOrbitState& State, float Factor, const FCreatorOrbitLimits& Limits);

	/** Moves the focus in the camera plane by Right/Up cm, then keeps it on the subject. */
	ADGAME_API void Pan(FCreatorOrbitState& State, float Right, float Up, const FCreatorSubjectFrame& Subject);

	/** Raises the elevation just enough that the camera stays MinCameraHeight above the subject's feet. */
	ADGAME_API void KeepAboveFloor(FCreatorOrbitState& State, const FCreatorOrbitLimits& Limits, const FCreatorSubjectFrame& Subject);

	/**
	 * Keeps the view relative to a subject whose size changed (body sliders): focus offset from the
	 * feet and distance scale with the height ratio New/Old, then all limits apply for New.
	 */
	ADGAME_API void Rescale(FCreatorOrbitState& State, const FCreatorSubjectFrame& Old, const FCreatorSubjectFrame& New, const FCreatorOrbitLimits& Limits);

	/** Applies all limits: elevation, distance, focus inside the subject's bounds, camera above the floor. */
	ADGAME_API void Clamp(FCreatorOrbitState& State, const FCreatorOrbitLimits& Limits, const FCreatorSubjectFrame& Subject);

	ADGAME_API FRotator GetRotation(const FCreatorOrbitState& State, const FCreatorSubjectFrame& Subject);
	ADGAME_API FVector GetLocation(const FCreatorOrbitState& State, const FCreatorSubjectFrame& Subject);

	/** Vertical field of view (degrees) for a horizontal FOV and aspect ratio (width / height). */
	ADGAME_API float VerticalFov(float HorizontalFovDeg, float AspectRatio);

	/** Visible world height in cm at the focus distance. */
	ADGAME_API float VisibleHeightAtFocus(const FCreatorOrbitState& State, float HorizontalFovDeg, float AspectRatio);

	/** Target state for a preset. Keeps the current yaw so the user keeps looking at the same side. */
	ADGAME_API FCreatorOrbitState MakePresetState(const FCreatorCameraPresetSpec& Spec, const FCreatorSubjectFrame& Subject,
		float CurrentYaw, float HorizontalFovDeg, float AspectRatio, const FCreatorOrbitLimits& Limits);

	/** Interpolates two states (Alpha already eased). Yaw takes the short way, distance blends logarithmically. */
	ADGAME_API FCreatorOrbitState Blend(const FCreatorOrbitState& From, const FCreatorOrbitState& To, float Alpha);

	/** Smoothstep-like ease in/out for T in [0, 1]. */
	ADGAME_API float EaseInOut(float T);
}
