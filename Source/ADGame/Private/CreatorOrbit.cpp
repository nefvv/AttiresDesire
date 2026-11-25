#include "CreatorOrbit.h"

FCreatorSubjectFrame FCreatorSubjectFrame::FromBounds(const FVector& Origin, const FVector& Extent, float InFacingYaw)
{
	FCreatorSubjectFrame Frame;
	Frame.Base = FVector(Origin.X, Origin.Y, Origin.Z - Extent.Z);
	Frame.Height = FMath::Max(2.f * static_cast<float>(Extent.Z), 1.f);
	Frame.Radius = FMath::Max(static_cast<float>(FMath::Max(Extent.X, Extent.Y)), 1.f);
	Frame.FacingYaw = InFacingYaw;
	return Frame;
}

namespace CreatorOrbit
{
	void Orbit(FCreatorOrbitState& State, float DeltaYaw, float DeltaElevation, const FCreatorOrbitLimits& Limits)
	{
		State.Yaw = FRotator::NormalizeAxis(State.Yaw + DeltaYaw);
		State.Elevation = FMath::Clamp(State.Elevation + DeltaElevation, Limits.MinElevation, Limits.MaxElevation);
	}

	void Zoom(FCreatorOrbitState& State, float Factor, const FCreatorOrbitLimits& Limits)
	{
		if (Factor > 0.f)
		{
			State.Distance = FMath::Clamp(State.Distance * Factor, Limits.MinDistance, Limits.MaxDistance);
		}
	}

	static void ClampFocus(FCreatorOrbitState& State, const FCreatorSubjectFrame& Subject)
	{
		FVector2D Offset(State.Focus.X - Subject.Base.X, State.Focus.Y - Subject.Base.Y);
		if (Offset.SizeSquared() > FMath::Square(Subject.Radius))
		{
			Offset = Offset.GetSafeNormal() * Subject.Radius;
		}
		State.Focus.X = Subject.Base.X + Offset.X;
		State.Focus.Y = Subject.Base.Y + Offset.Y;
		State.Focus.Z = FMath::Clamp(State.Focus.Z, Subject.Base.Z, Subject.Base.Z + Subject.Height);
	}

	void Pan(FCreatorOrbitState& State, float Right, float Up, const FCreatorSubjectFrame& Subject)
	{
		const FRotationMatrix Axes(GetRotation(State, Subject));
		State.Focus += Axes.GetUnitAxis(EAxis::Y) * Right + Axes.GetUnitAxis(EAxis::Z) * Up;
		ClampFocus(State, Subject);
	}

	void KeepAboveFloor(FCreatorOrbitState& State, const FCreatorOrbitLimits& Limits, const FCreatorSubjectFrame& Subject)
	{
		// Camera height = Focus.Z + Distance * sin(Elevation) (see GetLocation).
		const float MinZ = static_cast<float>(Subject.Base.Z) + Limits.MinCameraHeight;
		const float Distance = FMath::Max(State.Distance, 1.f);
		const float SinNeeded = (MinZ - static_cast<float>(State.Focus.Z)) / Distance;
		if (SinNeeded <= -1.f)
		{
			return; // any elevation keeps the camera above the floor
		}
		const float MinElevationForFloor = FMath::RadiansToDegrees(FMath::Asin(FMath::Min(SinNeeded, 1.f)));
		State.Elevation = FMath::Min(FMath::Max(State.Elevation, MinElevationForFloor), Limits.MaxElevation);
	}

	void Clamp(FCreatorOrbitState& State, const FCreatorOrbitLimits& Limits, const FCreatorSubjectFrame& Subject)
	{
		State.Yaw = FRotator::NormalizeAxis(State.Yaw);
		State.Elevation = FMath::Clamp(State.Elevation, Limits.MinElevation, Limits.MaxElevation);
		State.Distance = FMath::Clamp(State.Distance, Limits.MinDistance, Limits.MaxDistance);
		ClampFocus(State, Subject);
		KeepAboveFloor(State, Limits, Subject);
	}

	void Rescale(FCreatorOrbitState& State, const FCreatorSubjectFrame& Old, const FCreatorSubjectFrame& New, const FCreatorOrbitLimits& Limits)
	{
		const float Ratio = New.Height / FMath::Max(Old.Height, 1.f);
		State.Focus = New.Base + (State.Focus - Old.Base) * Ratio;
		State.Distance *= Ratio;
		Clamp(State, Limits, New);
	}

	FRotator GetRotation(const FCreatorOrbitState& State, const FCreatorSubjectFrame& Subject)
	{
		// Yaw 0: the camera stands in front of the subject and looks back at it.
		return FRotator(-State.Elevation, FRotator::NormalizeAxis(Subject.FacingYaw + 180.f + State.Yaw), 0.f);
	}

	FVector GetLocation(const FCreatorOrbitState& State, const FCreatorSubjectFrame& Subject)
	{
		return State.Focus - GetRotation(State, Subject).Vector() * State.Distance;
	}

	float VerticalFov(float HorizontalFovDeg, float AspectRatio)
	{
		const float SafeAspect = FMath::Max(AspectRatio, 0.1f);
		const float HalfH = FMath::DegreesToRadians(FMath::Clamp(HorizontalFovDeg, 1.f, 170.f) * 0.5f);
		return FMath::RadiansToDegrees(2.f * FMath::Atan(FMath::Tan(HalfH) / SafeAspect));
	}

	float VisibleHeightAtFocus(const FCreatorOrbitState& State, float HorizontalFovDeg, float AspectRatio)
	{
		const float HalfV = FMath::DegreesToRadians(VerticalFov(HorizontalFovDeg, AspectRatio) * 0.5f);
		return 2.f * State.Distance * FMath::Tan(HalfV);
	}

	FCreatorOrbitState MakePresetState(const FCreatorCameraPresetSpec& Spec, const FCreatorSubjectFrame& Subject,
		float CurrentYaw, float HorizontalFovDeg, float AspectRatio, const FCreatorOrbitLimits& Limits)
	{
		FCreatorOrbitState State;
		State.Focus = Subject.Base + FVector(0.f, 0.f, Subject.Height * Spec.FocusHeightRatio);
		State.Yaw = CurrentYaw;
		State.Elevation = Spec.Elevation;

		const float HalfV = FMath::DegreesToRadians(VerticalFov(HorizontalFovDeg, AspectRatio) * 0.5f);
		const float FramedHeight = Subject.Height * Spec.FramedHeightRatio;
		State.Distance = (FramedHeight * 0.5f) / FMath::Max(FMath::Tan(HalfV), KINDA_SMALL_NUMBER);

		Clamp(State, Limits, Subject);
		return State;
	}

	FCreatorOrbitState Blend(const FCreatorOrbitState& From, const FCreatorOrbitState& To, float Alpha)
	{
		const float A = FMath::Clamp(Alpha, 0.f, 1.f);
		FCreatorOrbitState Out;
		Out.Focus = FMath::Lerp(From.Focus, To.Focus, A);
		Out.Yaw = FRotator::NormalizeAxis(From.Yaw + FMath::FindDeltaAngleDegrees(From.Yaw, To.Yaw) * A);
		Out.Elevation = FMath::Lerp(From.Elevation, To.Elevation, A);
		// Log blend: zoom speed feels even between far and near presets.
		const float LogFrom = FMath::Loge(FMath::Max(From.Distance, 1.f));
		const float LogTo = FMath::Loge(FMath::Max(To.Distance, 1.f));
		Out.Distance = FMath::Exp(FMath::Lerp(LogFrom, LogTo, A));
		return Out;
	}

	float EaseInOut(float T)
	{
		const float X = FMath::Clamp(T, 0.f, 1.f);
		return X * X * (3.f - 2.f * X);
	}
}
