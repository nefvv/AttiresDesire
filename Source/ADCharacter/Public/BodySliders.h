#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "BodySliders.generated.h"

class USkeletalMeshComponent;

/** How a body slider changes the body (spec §5.2: chosen per slider). */
UENUM(BlueprintType)
enum class EBodySliderDriver : uint8
{
	/** Weights of MinMorph / MaxMorph. */
	MorphTargets,
	/** Scale of ScaleBone (and 1/scale on KeepSizeBones) via UBodyAnimInstance. Animation and skinned clothing follow. */
	BoneScale
};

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

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Body")
	EBodySliderDriver Driver = EBodySliderDriver::MorphTargets;

	/** MorphTargets: morph driven towards slider value 0. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Body", meta = (EditCondition = "Driver == EBodySliderDriver::MorphTargets"))
	FName MinMorph;

	/** MorphTargets: morph driven towards slider value 1. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Body", meta = (EditCondition = "Driver == EBodySliderDriver::MorphTargets"))
	FName MaxMorph;

	/** BoneScale: bone scaled uniformly (the skeleton root scales the whole body around the feet). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Body", meta = (EditCondition = "Driver == EBodySliderDriver::BoneScale"))
	FName ScaleBone;

	/** BoneScale: bones scaled by 1/scale so they keep their size (e.g. the head for height). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Body", meta = (EditCondition = "Driver == EBodySliderDriver::BoneScale"))
	TArray<FName> KeepSizeBones;

	/** BoneScale: scale at slider value 0 (1 at 0.5). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Body", meta = (EditCondition = "Driver == EBodySliderDriver::BoneScale", ClampMin = "0.1"))
	float MinScale = 1.f;

	/** BoneScale: scale at slider value 1. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Body", meta = (EditCondition = "Driver == EBodySliderDriver::BoneScale", ClampMin = "0.1"))
	float MaxScale = 1.f;

	/**
	 * MorphTargets, optional (two-stage morph, spec §5.2): morph with the shape at slider value 0.25 (min side) /
	 * 0.75 (max side), as a delta from the neutral body like MinMorph / MaxMorph. NAME_None = single stage.
	 * Where a morph rotates the surface strongly (the breast underside) the GPU's linear normal blend is far
	 * off half way; the half-way stage halves the rotation each blend has to cover.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Body", meta = (EditCondition = "Driver == EBodySliderDriver::MorphTargets"))
	FName MinHalfMorph;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Body", meta = (EditCondition = "Driver == EBodySliderDriver::MorphTargets"))
	FName MaxHalfMorph;

	/** Neutral value (0.5 = base body). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Body", meta = (ClampMin = "0", ClampMax = "1"))
	float DefaultValue = 0.5f;
};

/** Weights of all morphs of one MorphTargets slider (BodySliders::StagedWeights). A morph the row doesn't have gets 0. */
struct FStagedMorphWeights
{
	float Min = 0.f;
	float MinHalf = 0.f;
	float Max = 0.f;
	float MaxHalf = 0.f;
};

namespace BodySliders
{
	/**
	 * Weights for slider value V (clamped) of a row with optional half-way morphs. Without a half-way morph on a side
	 * this equals MorphWeights. With one (u = distance from neutral in [0,1] on that side): the half morph rises to 1
	 * at u = 0.5 (weight 2u) and falls to 0 at u = 1 (2 - 2u) while the full morph rises from 0 at u = 0.5 to 1 at
	 * u = 1 (2u - 1), so the shape is the piecewise-linear interpolation neutral -> half -> full.
	 */
	ADCHARACTER_API FStagedMorphWeights StagedWeights(float V, bool bMinHalf, bool bMaxHalf);

	/** StagedWeights for the morphs the row names (MinHalfMorph / MaxHalfMorph set). */
	ADCHARACTER_API FStagedMorphWeights StagedWeights(const FBodySliderRow& Row, float V);

	/** Morph weights for slider value V (clamped to [0, 1]): X = min morph max(0, 1 - 2V), Y = max morph max(0, 2V - 1). */
	ADCHARACTER_API FVector2f MorphWeights(float V);

	/** Bone scale for slider value V (clamped): MinScale at 0, 1 at 0.5, MaxScale at 1, linear in between. */
	ADCHARACTER_API float BoneScale(const FBodySliderRow& Row, float V);

	/**
	 * Applies Row at value V to Mesh: morph weights (MorphTargets) or bone scales on the mesh's
	 * UBodyAnimInstance (BoneScale). No mesh rebuild (spec §5.3 fast path). Returns false if the
	 * mesh lacks the morphs/bones, or a BoneScale row has no UBodyAnimInstance to write to.
	 */
	ADCHARACTER_API bool Apply(USkeletalMeshComponent* Mesh, const FBodySliderRow& Row, float V);

	/**
	 * For item meshes (leader-pose fallback): sets the morph weights of a MorphTargets row for the
	 * morphs Mesh has. Items only carry the body morphs that move them (e.g. hair has no chest
	 * morph), so missing morphs are no error here. Returns the number of morphs set.
	 */
	ADCHARACTER_API int32 ApplyItemMorphs(USkeletalMeshComponent* Mesh, const FBodySliderRow& Row, float V);
}
