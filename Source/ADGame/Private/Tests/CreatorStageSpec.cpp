#include "CreatorCameraRig.h"
#include "CreatorCharacter.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "CreatorGameMode.h"
#include "CreatorStageActors.h"
#include "Engine/DataTable.h"
#include "Engine/DirectionalLight.h"
#include "Engine/Level.h"
#include "Engine/Light.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/WorldSettings.h"
#include "Misc/AutomationTest.h"
#include "UObject/Package.h"

#if WITH_DEV_AUTOMATION_TESTS

BEGIN_DEFINE_SPEC(FCreatorStageSpec, "AttiresDesire.Game.CreatorStage",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
	UWorld* World = nullptr;
	ACreatorPlaceholderMannequin* Mannequin = nullptr;
	ACreatorCameraRig* Rig = nullptr;
END_DEFINE_SPEC(FCreatorStageSpec)

void FCreatorStageSpec::Define()
{
	Describe("Rig with placeholder", [this]()
	{
		BeforeEach([this]()
		{
			World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("ADCreatorStageTestWorld"));
			Mannequin = World->SpawnActor<ACreatorPlaceholderMannequin>(FVector::ZeroVector, FRotator::ZeroRotator);
			Rig = World->SpawnActor<ACreatorCameraRig>(FVector(500, 0, 100), FRotator::ZeroRotator);
		});

		AfterEach([this]()
		{
			if (World)
			{
				World->DestroyWorld(false);
			}
			World = nullptr;
			Mannequin = nullptr;
			Rig = nullptr;
		});

		It("builds a 175 cm subject tagged for the rig", [this]()
		{
			if (!TestNotNull(TEXT("Mannequin"), Mannequin)) { return; }
			TestTrue(TEXT("Has subject tag"), Mannequin->ActorHasTag(ACreatorCameraRig::DefaultSubjectTag));
			FVector Origin, Extent;
			Mannequin->GetActorBounds(false, Origin, Extent);
			TestEqual(TEXT("Height"), 2.0 * Extent.Z, static_cast<double>(ACreatorPlaceholderMannequin::BuiltHeight), 1.0);
			TestEqual(TEXT("Feet on the floor"), Origin.Z - Extent.Z, 0.0, 1.0);
		});

		It("frames the subject and blends presets within 400 ms", [this]()
		{
			if (!TestNotNull(TEXT("Rig"), Rig) || !TestNotNull(TEXT("Mannequin"), Mannequin)) { return; }
			Rig->SetSubject(Mannequin);

			const FCreatorSubjectFrame& Frame = Rig->GetSubjectFrame();
			TestEqual(TEXT("Subject height"), Frame.Height, ACreatorPlaceholderMannequin::BuiltHeight, 1.f);
			TestTrue(TEXT("Full preset: camera in front (+X)"), Rig->GetActorLocation().X > 100.0);

			const float FullDistance = Rig->GetOrbitState().Distance;
			Rig->ApplyPreset(ECreatorCameraPreset::Face);
			TestTrue(TEXT("Blending"), Rig->IsBlending());
			Rig->Tick(0.2f);
			TestTrue(TEXT("Still blending halfway"), Rig->IsBlending());
			Rig->Tick(0.2f);
			TestFalse(TEXT("Done after 0.4 s"), Rig->IsBlending());

			const FCreatorOrbitState& Face = Rig->GetOrbitState();
			TestTrue(TEXT("Face preset is closer"), Face.Distance < FullDistance * 0.5f);
			TestTrue(TEXT("Face focus at head height"), Face.Focus.Z > 145.0 && Face.Focus.Z < 175.0);
		});

		It("cancels a blend on user input", [this]()
		{
			if (!TestNotNull(TEXT("Rig"), Rig)) { return; }
			Rig->SetSubject(Mannequin);
			Rig->ApplyPreset(ECreatorCameraPreset::Upper);
			Rig->AddOrbitInput(10.f, 0.f);
			TestFalse(TEXT("Blend cancelled"), Rig->IsBlending());
			TestEqual(TEXT("Yaw applied"), Rig->GetOrbitState().Yaw, 10.f, 0.01f);
		});
	});

	Describe("Rig with the base body", [this]()
	{
		It("refits the camera when the height slider changes", [this]()
		{
			USkeletalMesh* Mesh = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/AttiresDesire/Characters/Base/BodyA/SK_BodyA.SK_BodyA"));
			UDataTable* Sliders = LoadObject<UDataTable>(nullptr, TEXT("/Game/AttiresDesire/Characters/Base/BodyA/DT_BodySliders.DT_BodySliders"));
			if (!TestNotNull(TEXT("SK_BodyA"), Mesh) || !TestNotNull(TEXT("DT_BodySliders"), Sliders))
			{
				return;
			}
			UWorld* TestWorld = UWorld::CreateWorld(EWorldType::Game, false, TEXT("ADCreatorBodyTestWorld"));
			ACreatorCharacter* Character = TestWorld->SpawnActor<ACreatorCharacter>(FVector::ZeroVector, FRotator::ZeroRotator);
			ACreatorCameraRig* BodyRig = TestWorld->SpawnActor<ACreatorCameraRig>(FVector(500, 0, 100), FRotator::ZeroRotator);
			Character->SetBody(Mesh, Sliders);
			BodyRig->SetSubject(Character);

			const FCreatorSubjectFrame Neutral = BodyRig->GetSubjectFrame();
			TestEqual(TEXT("neutral body height (not the inflated render bounds)"), Neutral.Height, 159.1f, 0.5f);
			TestEqual(TEXT("feet on the floor"), Neutral.Base.Z, 0.0, 0.5);

			BodyRig->ApplyPreset(ECreatorCameraPreset::Face, /*bInstant*/ true);
			const FCreatorOrbitState FaceBefore = BodyRig->GetOrbitState();

			TestTrue(TEXT("height slider"), Character->SetBodySlider(TEXT("height"), 1.f));
			const FCreatorSubjectFrame Tall = BodyRig->GetSubjectFrame();
			TestEqual(TEXT("frame follows the bone scale"), Tall.Height, 179.1f, 0.6f);
			TestEqual(TEXT("feet still on the floor"), Tall.Base.Z, 0.0, 0.5);

			const float Ratio = Tall.Height / Neutral.Height;
			const FCreatorOrbitState FaceAfter = BodyRig->GetOrbitState();
			TestEqual(TEXT("face focus moves up with the body"), FaceAfter.Focus.Z, FaceBefore.Focus.Z * Ratio, 0.5);
			TestEqual(TEXT("distance scales with the body"), FaceAfter.Distance, FaceBefore.Distance * Ratio, 0.5f);

			TestWorld->DestroyWorld(false);
		});
	});

	Describe("L_CreatorStage map", [this]()
	{
		It("has the stage setup", [this]()
		{
			const TCHAR* MapPackage = TEXT("/Game/AttiresDesire/Maps/L_CreatorStage");
			UPackage* Package = LoadPackage(nullptr, MapPackage, LOAD_None);
			UWorld* Map = Package ? UWorld::FindWorldInPackage(Package) : nullptr;
			if (!TestNotNull(TEXT("Map loads"), Map) || !TestNotNull(TEXT("Persistent level"), Map->PersistentLevel.Get()))
			{
				return;
			}

			int32 DirectionalLights = 0, OtherLights = 0, Backdrops = 0, Subjects = 0, UnboundPostProcess = 0, Placeholders = 0;
			bool bHasCharacter = false;
			const USkeletalMesh* BodyMesh = nullptr;
			for (const AActor* Actor : Map->PersistentLevel->Actors)
			{
				if (!Actor) { continue; }
				if (Actor->IsA<ADirectionalLight>()) { ++DirectionalLights; }
				else if (Actor->IsA<ALight>()) { ++OtherLights; }
				if (Actor->IsA<ACreatorBackdrop>()) { ++Backdrops; }
				if (Actor->ActorHasTag(ACreatorCameraRig::DefaultSubjectTag)) { ++Subjects; }
				if (const ACreatorCharacter* Character = Cast<ACreatorCharacter>(Actor))
				{
					BodyMesh = Character->GetBodyMesh() ? Character->GetBodyMesh()->GetSkeletalMeshAsset() : nullptr;
					bHasCharacter = true;
				}
				if (Actor->IsA<ACreatorPlaceholderMannequin>()) { ++Placeholders; }
				if (const APostProcessVolume* PPV = Cast<APostProcessVolume>(Actor)) { UnboundPostProcess += PPV->bUnbound ? 1 : 0; }
			}
			TestEqual(TEXT("Key light (directional)"), DirectionalLights, 1);
			TestTrue(TEXT("Fill and rim lights"), OtherLights >= 2);
			TestEqual(TEXT("Backdrop"), Backdrops, 1);
			TestEqual(TEXT("One subject"), Subjects, 1);
			TestTrue(TEXT("Subject is the creator character"), bHasCharacter);
			TestEqual(TEXT("Placeholder mannequin replaced"), Placeholders, 0);
			TestTrue(TEXT("Character shows SK_BodyA"), BodyMesh && BodyMesh->GetName() == TEXT("SK_BodyA"));
			TestEqual(TEXT("Unbound post process volume"), UnboundPostProcess, 1);

			const AWorldSettings* Settings = Map->GetWorldSettings();
			TestTrue(TEXT("Game mode override"), Settings && Settings->DefaultGameMode == ACreatorGameMode::StaticClass());
		});
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
