#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CreatorCharacter.generated.h"

class ACreatorCharacter;
class UDataTable;
class USkeletalMesh;
class USkeletalMeshComponent;

DECLARE_MULTICAST_DELEGATE_OneParam(FOnCreatorBodyChanged, ACreatorCharacter* /*Character*/);

/**
 * The character shown on the creator stage (M0: base body only). Body sliders come from
 * DT_BodySliders and only change morph weights or bone scales (spec §5.2/§5.3, D31); the body
 * mesh runs UBodyAnimInstance for the bone scales. Tagged as the camera rig's subject, which
 * refits on OnBodyChanged. The Mutable assembler replaces the plain mesh component later (D18).
 *
 * Debug control until the creator UI exists (M0): console `ad.Body`, `ad.Body <slider> <0..1>`,
 * `ad.Body reset`.
 */
UCLASS()
class ADGAME_API ACreatorCharacter : public AActor
{
	GENERATED_BODY()

public:
	ACreatorCharacter();

	/** Sets a body slider (row name in BodySliders) to V in [0, 1]. Returns false for unknown sliders/morphs. */
	UFUNCTION(BlueprintCallable, Category = "Creator|Body")
	bool SetBodySlider(FName SliderId, float V);

	UFUNCTION(BlueprintPure, Category = "Creator|Body")
	float GetBodySlider(FName SliderId) const;

	/** Sets the body mesh and its slider table, then applies the current slider values. */
	void SetBody(USkeletalMesh* Mesh, UDataTable* Sliders);

	/** Sets every slider to its row default. */
	UFUNCTION(BlueprintCallable, Category = "Creator|Body")
	void ResetBodySliders();

	/** Slider ids in table order. */
	TArray<FName> GetBodySliderIds() const;

	USkeletalMeshComponent* GetBodyMesh() const { return Body; }

	/**
	 * World-space box of the body as currently shaped: the mesh's reference-pose bounds scaled by
	 * the skeleton root's slider scale (feet stay at the actor origin). Not inflated like the
	 * render bounds. Morph targets (weight, chest) are not included; they change the width by a
	 * few cm at most.
	 */
	FBox GetBodyBounds() const;

	/** Broadcast after any body slider changed the body's shape. */
	FOnCreatorBodyChanged OnBodyChanged;

	virtual void OnConstruction(const FTransform& Transform) override;

protected:
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, Category = "Creator|Body")
	TObjectPtr<USkeletalMeshComponent> Body;

	/** DT_BodySliders (row struct FBodySliderRow). Set on the placed actor, loaded with the level. */
	UPROPERTY(EditAnywhere, Category = "Creator|Body", meta = (RequiredAssetDataTags = "RowStructure=/Script/ADCharacter.BodySliderRow"))
	TObjectPtr<UDataTable> BodySliders;

	/**
	 * Current slider values by slider id; sliders not listed use their row default. Editable on a
	 * placed actor to preview body shapes in the editor (applied in OnConstruction).
	 */
	UPROPERTY(EditInstanceOnly, Category = "Creator|Body")
	TMap<FName, float> BodySliderValues;

private:
	void ApplyBodySliders();
};
