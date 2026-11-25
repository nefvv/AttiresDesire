#include "CharacterStats.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "StaticMeshResources.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

BEGIN_DEFINE_SPEC(FCharacterStatsSpec, "AttiresDesire.Character.Stats",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
	UWorld* World = nullptr;
	AActor* Actor = nullptr;

	UStaticMeshComponent* AddCube(const TCHAR* Name)
	{
		UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
		UStaticMeshComponent* Comp = NewObject<UStaticMeshComponent>(Actor, Name);
		Comp->SetStaticMesh(Cube);
		if (!Actor->GetRootComponent())
		{
			Actor->SetRootComponent(Comp);
		}
		else
		{
			Comp->SetupAttachment(Actor->GetRootComponent());
		}
		Comp->RegisterComponent();
		Actor->AddInstanceComponent(Comp);
		return Comp;
	}
END_DEFINE_SPEC(FCharacterStatsSpec)

void FCharacterStatsSpec::Define()
{
	BeforeEach([this]()
	{
		World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("ADCharacterStatsTestWorld"));
		Actor = World->SpawnActor<AActor>();
	});

	AfterEach([this]()
	{
		if (World)
		{
			World->DestroyWorld(false);
		}
		World = nullptr;
		Actor = nullptr;
	});

	It("returns zeros for no actor", [this]()
	{
		const FCharacterStats Stats = FCharacterStats::FromActor(nullptr);
		TestEqual(TEXT("Triangles"), Stats.Triangles, 0);
		TestEqual(TEXT("Components"), Stats.MeshComponents, 0);
	});

	It("counts LOD0 triangles and sections of visible meshes", [this]()
	{
		AddCube(TEXT("CubeA"));
		UStaticMeshComponent* Hidden = AddCube(TEXT("CubeB"));
		AddCube(TEXT("CubeC"));
		Hidden->SetVisibility(false);

		const UStaticMesh* Cube = Hidden->GetStaticMesh();
		if (!TestTrue(TEXT("Cube has render data"), Cube && Cube->GetRenderData() && !Cube->GetRenderData()->LODResources.IsEmpty()))
		{
			return;
		}
		const int32 CubeTriangles = Cube->GetRenderData()->LODResources[0].GetNumTriangles();
		TestTrue(TEXT("Cube has triangles"), CubeTriangles > 0);

		const FCharacterStats Stats = FCharacterStats::FromActor(Actor);
		TestEqual(TEXT("Visible components"), Stats.MeshComponents, 2);
		TestEqual(TEXT("Triangles (2 visible cubes)"), Stats.Triangles, 2 * CubeTriangles);
		TestEqual(TEXT("Sections"), Stats.Sections, 2);
		TestEqual(TEXT("No skeleton"), Stats.Bones, 0);
		TestTrue(TEXT("Texture memory not negative"), Stats.TextureMemoryBytes >= 0);
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
