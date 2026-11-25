#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CreatorStageActors.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UStaticMesh;
class UStaticMeshComponent;

/**
 * Placeholder subject until the MakeHuman base body exists (M0): a 175 cm figure built from
 * engine basic shapes, facing +X, tagged as the camera rig's subject. No art, no skeleton.
 */
UCLASS()
class ADGAME_API ACreatorPlaceholderMannequin : public AActor
{
	GENERATED_BODY()

public:
	ACreatorPlaceholderMannequin();

	virtual void OnConstruction(const FTransform& Transform) override;

	/** Total height in cm the parts are built for. */
	static constexpr float BuiltHeight = 175.f;

protected:
	UPROPERTY(EditAnywhere, Category = "Placeholder")
	FLinearColor Color = FLinearColor(0.62f, 0.60f, 0.58f);

	UPROPERTY(EditAnywhere, Category = "Placeholder")
	FLinearColor HeadColor = FLinearColor(0.72f, 0.66f, 0.62f);

	UPROPERTY(VisibleAnywhere, Category = "Placeholder")
	TArray<TObjectPtr<UStaticMeshComponent>> Parts;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> BaseMaterial;

private:
	UStaticMeshComponent* AddPart(const TCHAR* Name, UStaticMesh* Mesh, const FVector& Location, const FVector& Scale, const FRotator& Rotation = FRotator::ZeroRotator);
};

/**
 * Simple stage backdrop (spec §6.2): a floor disc and a 360° wall ring of inward-facing planes
 * (one instanced component, one draw call) from engine basic shapes, tinted via dynamic material
 * instances. Lighting/background presets (FR-008, M4) replace this.
 */
UCLASS()
class ADGAME_API ACreatorBackdrop : public AActor
{
	GENERATED_BODY()

public:
	ACreatorBackdrop();

	virtual void OnConstruction(const FTransform& Transform) override;

protected:
	UPROPERTY(EditAnywhere, Category = "Backdrop")
	FLinearColor FloorColor = FLinearColor(0.20f, 0.21f, 0.25f);

	UPROPERTY(EditAnywhere, Category = "Backdrop")
	FLinearColor WallColor = FLinearColor(0.32f, 0.34f, 0.40f);

	UPROPERTY(VisibleAnywhere, Category = "Backdrop")
	TObjectPtr<UStaticMeshComponent> Floor;

	UPROPERTY(VisibleAnywhere, Category = "Backdrop")
	TObjectPtr<UInstancedStaticMeshComponent> Wall;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> BaseMaterial;
};
