#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "BodyAnimInstance.generated.h"

/**
 * Proxy of UBodyAnimInstance: takes the pose (the anim graph's output if this class is used as an
 * Anim Blueprint parent, otherwise the reference pose) and multiplies bone scales on top.
 * Runs on the animation worker thread; bone scales are copied in PreUpdate on the game thread.
 */
USTRUCT()
struct ADCHARACTER_API FBodyAnimInstanceProxy : public FAnimInstanceProxy
{
	GENERATED_BODY()

	FBodyAnimInstanceProxy() = default;
	explicit FBodyAnimInstanceProxy(UAnimInstance* InAnimInstance) : FAnimInstanceProxy(InAnimInstance) {}

	virtual void PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds) override;
	virtual bool Evaluate_WithRoot(FPoseContext& Output, FAnimNode_Base* InRootNode) override;

private:
	/** Copy of the instance's bone scales; Reset() keeps the allocation (no per-frame allocations). */
	TArray<TPair<FName, float>> BoneScales;
};

/**
 * Anim instance of the creator body (spec §5.2, D31): applies bone-scale body sliders (e.g. height:
 * Root scaled by s, head by 1/s) on top of the pose, so animation and skinned clothing that follows
 * the body's bones (Leader Pose, Mutable) get the same proportions.
 *
 * Use it directly as the skeletal mesh component's anim class (M0, reference pose) or as the parent
 * class of the body's Anim Blueprint once animations exist (M1); the scales are applied after the
 * graph either way.
 */
UCLASS(Transient)
class ADCHARACTER_API UBodyAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	/** Sets the scale multiplier of a bone (1 = unchanged). */
	void SetBoneScale(FName Bone, float Scale);

	/** Scale multiplier of a bone, 1 if none is set. */
	float GetBoneScale(FName Bone) const;

	const TMap<FName, float>& GetBoneScales() const { return BoneScales; }

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
	virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy) override;

private:
	UPROPERTY(Transient)
	TMap<FName, float> BoneScales;
};
