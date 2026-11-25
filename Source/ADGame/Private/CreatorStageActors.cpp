#include "CreatorStageActors.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "CreatorCameraRig.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	// Engine basic shapes: 100 cm, pivot at the center. BasicShapeMaterial has a "Color" parameter.
	const TCHAR* CubePath = TEXT("/Engine/BasicShapes/Cube.Cube");
	const TCHAR* SpherePath = TEXT("/Engine/BasicShapes/Sphere.Sphere");
	const TCHAR* CylinderPath = TEXT("/Engine/BasicShapes/Cylinder.Cylinder");
	const TCHAR* ConePath = TEXT("/Engine/BasicShapes/Cone.Cone");
	const TCHAR* PlanePath = TEXT("/Engine/BasicShapes/Plane.Plane");
	const TCHAR* MaterialPath = TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial");
	const FName ColorParam(TEXT("Color"));

	UStaticMeshComponent* MakeMeshComponent(AActor* Owner, const TCHAR* Name, UStaticMesh* Mesh)
	{
		UStaticMeshComponent* Comp = Owner->CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Comp->SetStaticMesh(Mesh);
		Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Comp->SetGenerateOverlapEvents(false);
		Comp->SetCanEverAffectNavigation(false);
		Comp->SetMobility(EComponentMobility::Movable);
		return Comp;
	}

	void Tint(UStaticMeshComponent* Comp, UMaterialInterface* Base, const FLinearColor& Color)
	{
		if (Comp && Base)
		{
			if (UMaterialInstanceDynamic* MID = Comp->CreateDynamicMaterialInstance(0, Base))
			{
				MID->SetVectorParameterValue(ColorParam, Color);
			}
		}
	}
}

// --- ACreatorPlaceholderMannequin ---------------------------------------------------------------

ACreatorPlaceholderMannequin::ACreatorPlaceholderMannequin()
{
	PrimaryActorTick.bCanEverTick = false;
	Tags.Add(ACreatorCameraRig::DefaultSubjectTag);

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	// Constructor-time finders run while building the class default object, not at runtime.
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(CubePath);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(SpherePath);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(CylinderPath);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cone(ConePath);
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Material(MaterialPath);
	BaseMaterial = Material.Object;

	// Facing +X, feet at Z = 0, top of head at BuiltHeight.
	for (const float Side : { -1.f, 1.f })
	{
		const TCHAR* Suffix = Side < 0.f ? TEXT("R") : TEXT("L");
		AddPart(*FString::Printf(TEXT("Leg_%s"), Suffix), Cylinder.Object, FVector(0.f, 9.f * Side, 44.f), FVector(0.13f, 0.13f, 0.84f));
		AddPart(*FString::Printf(TEXT("Foot_%s"), Suffix), Cube.Object, FVector(5.f, 9.f * Side, 3.f), FVector(0.24f, 0.10f, 0.06f));
		AddPart(*FString::Printf(TEXT("Arm_%s"), Suffix), Cylinder.Object, FVector(0.f, 23.f * Side, 114.f), FVector(0.09f, 0.09f, 0.60f), FRotator(0.f, 0.f, -6.f * Side));
	}
	AddPart(TEXT("Pelvis"), Cube.Object, FVector(0.f, 0.f, 90.f), FVector(0.20f, 0.32f, 0.14f));
	AddPart(TEXT("Torso"), Cylinder.Object, FVector(0.f, 0.f, 121.f), FVector(0.22f, 0.34f, 0.50f));
	AddPart(TEXT("Neck"), Cylinder.Object, FVector(0.f, 0.f, 150.f), FVector(0.09f, 0.09f, 0.10f));
	AddPart(TEXT("Head"), Sphere.Object, FVector(0.f, 0.f, BuiltHeight - 12.f), FVector(0.20f, 0.18f, 0.24f));
	// Nose cone marks the front for camera checks.
	AddPart(TEXT("Nose"), Cone.Object, FVector(10.f, 0.f, BuiltHeight - 13.f), FVector(0.04f, 0.04f, 0.05f), FRotator(-90.f, 0.f, 0.f));
}

UStaticMeshComponent* ACreatorPlaceholderMannequin::AddPart(const TCHAR* Name, UStaticMesh* Mesh, const FVector& Location, const FVector& Scale, const FRotator& Rotation)
{
	UStaticMeshComponent* Comp = MakeMeshComponent(this, Name, Mesh);
	Comp->SetupAttachment(RootComponent);
	Comp->SetRelativeLocationAndRotation(Location, Rotation);
	Comp->SetRelativeScale3D(Scale);
	Parts.Add(Comp);
	return Comp;
}

void ACreatorPlaceholderMannequin::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	for (UStaticMeshComponent* Part : Parts)
	{
		const FString Name = Part ? Part->GetName() : FString();
		const bool bHead = Name == TEXT("Head") || Name == TEXT("Nose") || Name == TEXT("Neck");
		Tint(Part, BaseMaterial, bHead ? HeadColor : Color);
	}
}

// --- ACreatorBackdrop ---------------------------------------------------------------------------

namespace
{
	constexpr float StageRadius = 700.f;  // cm around the subject
	constexpr float WallHeight = 600.f;   // cm
	constexpr int32 WallSegments = 24;    // planes in the wall ring
}

ACreatorBackdrop::ACreatorBackdrop()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(CylinderPath);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Plane(PlanePath);
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Material(MaterialPath);
	BaseMaterial = Material.Object;

	// Floor: a 2 cm thick disc whose top is at Z = 0.
	Floor = MakeMeshComponent(this, TEXT("Floor"), Cylinder.Object);
	Floor->SetupAttachment(RootComponent);
	Floor->SetRelativeLocation(FVector(0.f, 0.f, -1.f));
	Floor->SetRelativeScale3D(FVector(StageRadius / 50.f, StageRadius / 50.f, 0.02f));
	Floor->SetCastShadow(false);

	// Wall: single-sided planes facing the center, so the camera sees a backdrop from every orbit
	// angle. Instances are (re)built in OnConstruction.
	Wall = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Wall"));
	Wall->SetupAttachment(RootComponent);
	Wall->SetStaticMesh(Plane.Object);
	Wall->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Wall->SetGenerateOverlapEvents(false);
	Wall->SetCanEverAffectNavigation(false);
	Wall->SetCastShadow(false);
}

void ACreatorBackdrop::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	// Plane: 100 x 100 cm in XY, normal +Z. Pitch -90 turns the normal to +X (local X becomes
	// vertical), yaw then points it at the center.
	const float SegmentWidth = 2.f * StageRadius * FMath::Tan(PI / WallSegments) * 1.02f; // slight overlap
	Wall->ClearInstances();
	for (int32 Index = 0; Index < WallSegments; ++Index)
	{
		const float AngleDeg = 360.f * Index / WallSegments;
		const FVector Dir = FRotator(0.f, AngleDeg, 0.f).Vector();
		const FTransform Instance(
			FRotator(-90.f, AngleDeg + 180.f, 0.f),
			Dir * StageRadius + FVector(0.f, 0.f, WallHeight * 0.5f - 2.f),
			FVector(WallHeight / 100.f, SegmentWidth / 100.f, 1.f));
		Wall->AddInstance(Instance);
	}

	Tint(Floor, BaseMaterial, FloorColor);
	Tint(Wall, BaseMaterial, WallColor);
}
