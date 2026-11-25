#include "CreatorOrbit.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

BEGIN_DEFINE_SPEC(FCreatorOrbitSpec, "AttiresDesire.Game.CreatorOrbit",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
	FCreatorOrbitLimits Limits;
	FCreatorSubjectFrame Subject;

	FCreatorCameraPresetSpec Preset(float Focus, float Framed, float Elevation) const
	{
		FCreatorCameraPresetSpec Spec;
		Spec.FocusHeightRatio = Focus;
		Spec.FramedHeightRatio = Framed;
		Spec.Elevation = Elevation;
		return Spec;
	}
END_DEFINE_SPEC(FCreatorOrbitSpec)

void FCreatorOrbitSpec::Define()
{
	BeforeEach([this]()
	{
		Limits = FCreatorOrbitLimits();
		Subject = FCreatorSubjectFrame::FromBounds(FVector(0, 0, 87.5), FVector(27, 27, 87.5), 0.f);
	});

	Describe("SubjectFrame", [this]()
	{
		It("puts the base at the bottom of the bounds", [this]()
		{
			TestEqual(TEXT("Base"), Subject.Base, FVector::ZeroVector);
			TestEqual(TEXT("Height"), Subject.Height, 175.f);
			TestEqual(TEXT("Radius"), Subject.Radius, 27.f);
		});
	});

	Describe("Transform", [this]()
	{
		It("places yaw 0 in front of the subject, looking at the focus", [this]()
		{
			FCreatorOrbitState State;
			State.Focus = FVector(0, 0, 100);
			State.Yaw = 0.f;
			State.Elevation = 0.f;
			State.Distance = 200.f;

			const FVector Location = CreatorOrbit::GetLocation(State, Subject);
			TestTrue(TEXT("Camera on the subject's +X (front) side"), Location.Equals(FVector(200, 0, 100), 0.01));
			const FVector Forward = CreatorOrbit::GetRotation(State, Subject).Vector();
			TestTrue(TEXT("Camera looks at focus"), Forward.Equals((State.Focus - Location).GetSafeNormal(), 1e-4));
		});

		It("follows the subject's facing", [this]()
		{
			Subject.FacingYaw = 90.f;
			FCreatorOrbitState State;
			State.Focus = FVector(0, 0, 100);
			State.Elevation = 0.f;
			State.Distance = 100.f;
			TestTrue(TEXT("Camera on +Y"), CreatorOrbit::GetLocation(State, Subject).Equals(FVector(0, 100, 100), 0.01));
		});

		It("raises the camera for positive elevation", [this]()
		{
			FCreatorOrbitState State;
			State.Focus = FVector(0, 0, 100);
			State.Elevation = 30.f;
			State.Distance = 100.f;
			TestTrue(TEXT("Above focus"), CreatorOrbit::GetLocation(State, Subject).Z > State.Focus.Z + 49.f);
		});
	});

	Describe("Orbit", [this]()
	{
		It("wraps yaw and clamps elevation", [this]()
		{
			FCreatorOrbitState State;
			State.Yaw = 170.f;
			State.Elevation = 60.f;
			CreatorOrbit::Orbit(State, 30.f, 50.f, Limits);
			TestEqual(TEXT("Yaw wrapped"), State.Yaw, -160.f, 1e-3f);
			TestEqual(TEXT("Elevation clamped"), State.Elevation, Limits.MaxElevation);
			CreatorOrbit::Orbit(State, 0.f, -500.f, Limits);
			TestEqual(TEXT("Elevation clamped low"), State.Elevation, Limits.MinElevation);
		});
	});

	Describe("Zoom", [this]()
	{
		It("scales distance within limits", [this]()
		{
			FCreatorOrbitState State;
			State.Distance = 100.f;
			CreatorOrbit::Zoom(State, 0.5f, Limits);
			TestEqual(TEXT("Zoomed in"), State.Distance, 50.f);
			CreatorOrbit::Zoom(State, 0.01f, Limits);
			TestEqual(TEXT("Min distance"), State.Distance, Limits.MinDistance);
			CreatorOrbit::Zoom(State, 1000.f, Limits);
			TestEqual(TEXT("Max distance"), State.Distance, Limits.MaxDistance);
			CreatorOrbit::Zoom(State, -1.f, Limits);
			TestEqual(TEXT("Ignores non-positive factors"), State.Distance, Limits.MaxDistance);
		});
	});

	Describe("Pan", [this]()
	{
		It("moves the focus in the camera plane", [this]()
		{
			FCreatorOrbitState State;
			State.Focus = FVector(0, 0, 100);
			State.Elevation = 0.f;
			CreatorOrbit::Pan(State, 10.f, 20.f, Subject);
			// Camera at +X looking -X: its right axis is -Y.
			TestTrue(TEXT("Focus moved right and up"), State.Focus.Equals(FVector(0, -10, 120), 0.01));
		});

		It("keeps the focus on the subject", [this]()
		{
			FCreatorOrbitState State;
			State.Focus = FVector(0, 0, 100);
			State.Elevation = 0.f;
			CreatorOrbit::Pan(State, 1000.f, 1000.f, Subject);
			TestEqual(TEXT("Focus Z clamped to top"), State.Focus.Z, 175.0, 0.01);
			TestTrue(TEXT("Focus XY within radius"), FVector2D(State.Focus.X, State.Focus.Y).Size() <= Subject.Radius + 0.01);
			CreatorOrbit::Pan(State, 0.f, -1000.f, Subject);
			TestEqual(TEXT("Focus Z clamped to feet"), State.Focus.Z, 0.0, 0.01);
		});
	});

	Describe("Presets", [this]()
	{
		It("frames the requested height", [this]()
		{
			const float Fov = 40.f;
			const float Aspect = 16.f / 9.f;
			const FCreatorOrbitState State = CreatorOrbit::MakePresetState(Preset(0.5f, 1.2f, 5.f), Subject, 33.f, Fov, Aspect, Limits);
			TestEqual(TEXT("Visible height"), CreatorOrbit::VisibleHeightAtFocus(State, Fov, Aspect), 175.f * 1.2f, 0.5f);
			TestEqual(TEXT("Focus height"), State.Focus.Z, 87.5, 0.01);
			TestEqual(TEXT("Keeps yaw"), State.Yaw, 33.f);
			TestEqual(TEXT("Elevation"), State.Elevation, 5.f);
		});

		It("scales with the subject's height", [this]()
		{
			const FCreatorCameraPresetSpec Spec = Preset(0.9f, 0.2f, 0.f);
			const FCreatorOrbitState Normal = CreatorOrbit::MakePresetState(Spec, Subject, 0.f, 40.f, 16.f / 9.f, Limits);
			FCreatorSubjectFrame Tall = Subject;
			Tall.Height = 200.f;
			const FCreatorOrbitState TallState = CreatorOrbit::MakePresetState(Spec, Tall, 0.f, 40.f, 16.f / 9.f, Limits);
			TestTrue(TEXT("Face focus higher on a taller subject"), TallState.Focus.Z > Normal.Focus.Z);
			TestTrue(TEXT("Distance grows with height"), TallState.Distance > Normal.Distance);
		});

		It("respects distance limits", [this]()
		{
			const FCreatorOrbitState State = CreatorOrbit::MakePresetState(Preset(0.9f, 0.01f, 0.f), Subject, 0.f, 40.f, 16.f / 9.f, Limits);
			TestEqual(TEXT("Clamped to min distance"), State.Distance, Limits.MinDistance);
		});
	});

	Describe("Blend", [this]()
	{
		It("hits both endpoints", [this]()
		{
			FCreatorOrbitState A;
			A.Focus = FVector(0, 0, 90);
			A.Distance = 500.f;
			FCreatorOrbitState B;
			B.Focus = FVector(0, 0, 160);
			B.Distance = 80.f;
			B.Elevation = 0.f;
			const FCreatorOrbitState Start = CreatorOrbit::Blend(A, B, 0.f);
			const FCreatorOrbitState End = CreatorOrbit::Blend(A, B, 1.f);
			TestEqual(TEXT("Start distance"), Start.Distance, 500.f, 0.01f);
			TestEqual(TEXT("End distance"), End.Distance, 80.f, 0.01f);
			TestTrue(TEXT("End focus"), End.Focus.Equals(B.Focus, 0.01));
			const float Mid = CreatorOrbit::Blend(A, B, 0.5f).Distance;
			TestEqual(TEXT("Log midpoint"), Mid, FMath::Sqrt(500.f * 80.f), 0.1f);
		});

		It("takes the short way around for yaw", [this]()
		{
			FCreatorOrbitState A;
			A.Yaw = 170.f;
			FCreatorOrbitState B;
			B.Yaw = -170.f;
			TestEqual(TEXT("Mid yaw crosses 180"), FMath::Abs(CreatorOrbit::Blend(A, B, 0.5f).Yaw), 180.f, 0.01f);
		});

		It("eases in and out", [this]()
		{
			TestEqual(TEXT("0"), CreatorOrbit::EaseInOut(0.f), 0.f);
			TestEqual(TEXT("0.5"), CreatorOrbit::EaseInOut(0.5f), 0.5f);
			TestEqual(TEXT("1"), CreatorOrbit::EaseInOut(1.f), 1.f);
			TestEqual(TEXT("clamped"), CreatorOrbit::EaseInOut(2.f), 1.f);
			TestTrue(TEXT("slow start"), CreatorOrbit::EaseInOut(0.1f) < 0.1f);
		});
	});

	Describe("Rescale", [this]()
	{
		It("keeps the view relative to a taller subject", [this]()
		{
			FCreatorOrbitState State;
			State.Focus = FVector(0, 0, 160);   // face height on a 175 cm subject
			State.Distance = 90.f;
			State.Elevation = 2.f;
			State.Yaw = 30.f;
			FCreatorSubjectFrame Tall = Subject;
			Tall.Height = 200.f;
			Tall.Radius = Subject.Radius * 200.f / 175.f;

			CreatorOrbit::Rescale(State, Subject, Tall, Limits);
			TestEqual(TEXT("focus follows the face"), State.Focus.Z, 160.0 * 200.0 / 175.0, 0.01);
			TestEqual(TEXT("distance scales"), State.Distance, 90.f * 200.f / 175.f, 0.01f);
			TestEqual(TEXT("yaw kept"), State.Yaw, 30.f);
			TestEqual(TEXT("elevation kept"), State.Elevation, 2.f);
		});

		It("follows a subject that moved and clamps to the new limits", [this]()
		{
			FCreatorOrbitState State;
			State.Focus = FVector(10, 0, 100);
			State.Distance = Limits.MinDistance;
			FCreatorSubjectFrame Small = Subject;
			Small.Base = FVector(50, 0, 0);
			Small.Height = 87.5f;

			CreatorOrbit::Rescale(State, Subject, Small, Limits);
			TestEqual(TEXT("focus relative to the new base"), State.Focus.Z, 50.0, 0.01);
			TestEqual(TEXT("focus x moved with the base"), State.Focus.X, 55.0, 0.01);
			TestEqual(TEXT("distance clamped to MinDistance"), State.Distance, Limits.MinDistance);
		});

		It("is a no-op for an unchanged subject", [this]()
		{
			FCreatorOrbitState State;
			State.Focus = FVector(0, 0, 120);
			State.Distance = 250.f;
			const FCreatorOrbitState Before = State;
			CreatorOrbit::Rescale(State, Subject, Subject, Limits);
			TestTrue(TEXT("focus"), State.Focus.Equals(Before.Focus, 1e-3));
			TestEqual(TEXT("distance"), State.Distance, Before.Distance, 1e-3f);
		});
	});

	Describe("Floor", [this]()
	{
		It("lifts a camera that would be under the floor to the minimum height", [this]()
		{
			FCreatorOrbitState State;
			State.Focus = FVector(0, 0, 90);
			State.Elevation = -30.f; // 300 cm away this would put the camera 60 cm below the floor
			State.Distance = 300.f;
			CreatorOrbit::KeepAboveFloor(State, Limits, Subject);
			const float CameraZ = static_cast<float>(CreatorOrbit::GetLocation(State, Subject).Z);
			TestNearlyEqual(TEXT("Camera sits at MinCameraHeight"), CameraZ, Limits.MinCameraHeight, 0.01f);
			TestTrue(TEXT("Still looking up"), State.Elevation < 0.f);
		});

		It("keeps a low camera that is already above the floor", [this]()
		{
			FCreatorOrbitState State;
			State.Focus = FVector(0, 0, 160);
			State.Elevation = -30.f; // close to the face: camera at 160 - 50 = 110 cm
			State.Distance = 100.f;
			CreatorOrbit::KeepAboveFloor(State, Limits, Subject);
			TestEqual(TEXT("Elevation unchanged"), State.Elevation, -30.f);
		});

		It("is applied by Clamp", [this]()
		{
			FCreatorOrbitState State;
			State.Focus = FVector(0, 0, 20);
			State.Elevation = -30.f;
			State.Distance = 400.f;
			CreatorOrbit::Clamp(State, Limits, Subject);
			TestTrue(TEXT("Camera above the floor"),
				CreatorOrbit::GetLocation(State, Subject).Z >= Limits.MinCameraHeight - 0.01);
		});
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
