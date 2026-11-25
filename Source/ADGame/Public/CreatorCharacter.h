#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CreatorCharacter.generated.h"

class UDataTable;
class USkeletalMeshComponent;

/**
 * The character shown on the creator stage (M0: base body only). Body sliders come from
 * DT_BodySliders and only change morph weights (spec §5.2/§5.3). Tagged as the camera rig's
 * subject. The Mutable assembler replaces the plain mesh component later (D18).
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

	/** Sets every slider to its row default. */
	UFUNCTION(BlueprintCallable, Category = "Creator|Body")
	void ResetBodySliders();

	/** Slider ids in table order. */
	TArray<FName> GetBodySliderIds() const;

	USkeletalMeshComponent* GetBodyMesh() const { return Body; }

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
