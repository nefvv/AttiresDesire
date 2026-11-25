#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "BodySliders.generated.h"

class USkeletalMeshComponent;

/**
 * One body slider in DT_BodySliders (spec §5.2, FR-021). The row name is the slider id
 * (e.g. "weight"), which is also the key used in CharacterData.
 */
USTRUCT(BlueprintType)
struct ADCHARACTER_API FBodySliderRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Body")
	FText DisplayName;

	/** Morph target driven towards slider value 0. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Body")
	FName MinMorph;

	/** Morph target driven towards slider value 1. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Body")
	FName MaxMorph;

	/** Neutral value (0.5 = base body). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Body", meta = (ClampMin = "0", ClampMax = "1"))
	float DefaultValue = 0.5f;
};

namespace BodySliders
{
	/** Morph weights for slider value V (clamped to [0, 1]): X = min morph max(0, 1 - 2V), Y = max morph max(0, 2V - 1). */
	ADCHARACTER_API FVector2f MorphWeights(float V);

	/**
	 * Sets the two morph targets of Row on Mesh. Only morph weights change; no mesh rebuild
	 * (spec §5.3 fast path). Returns false if the mesh lacks one of the morph targets.
	 */
	ADCHARACTER_API bool Apply(USkeletalMeshComponent* Mesh, const FBodySliderRow& Row, float V);
}
