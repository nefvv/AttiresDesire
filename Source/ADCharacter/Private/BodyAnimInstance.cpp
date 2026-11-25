#include "BodyAnimInstance.h"

#include "Animation/AnimNodeBase.h"
#include "BonePose.h"

void FBodyAnimInstanceProxy::PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds)
{
	FAnimInstanceProxy::PreUpdate(InAnimInstance, DeltaSeconds);

	BoneScales.Reset();
	if (const UBodyAnimInstance* Body = Cast<UBodyAnimInstance>(InAnimInstance))
	{
		for (const TPair<FName, float>& Entry : Body->GetBoneScales())
		{
			BoneScales.Emplace(Entry.Key, Entry.Value);
		}
	}
}

bool FBodyAnimInstanceProxy::Evaluate_WithRoot(FPoseContext& Output, FAnimNode_Base* InRootNode)
{
	// Graph output first (Anim Blueprint child classes), reference pose otherwise.
	if (InRootNode)
	{
		InRootNode->Evaluate_AnyThread(Output);
	}
	else
	{
		Output.ResetToRefPose();
	}

	const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
	for (const TPair<FName, float>& Entry : BoneScales)
	{
		const int32 MeshIndex = Bones.GetPoseBoneIndexForBoneName(Entry.Key);
		if (MeshIndex == INDEX_NONE)
		{
			continue;
		}
		const FCompactPoseBoneIndex Index = Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(MeshIndex));
		if (Index != INDEX_NONE)
		{
			FTransform& Bone = Output.Pose[Index];
			Bone.SetScale3D(Bone.GetScale3D() * Entry.Value);
		}
	}
	return true;
}

void UBodyAnimInstance::SetBoneScale(FName Bone, float Scale)
{
	if (FMath::IsNearlyEqual(Scale, 1.f))
	{
		BoneScales.Remove(Bone);
	}
	else
	{
		BoneScales.Add(Bone, Scale);
	}
}

float UBodyAnimInstance::GetBoneScale(FName Bone) const
{
	const float* Scale = BoneScales.Find(Bone);
	return Scale ? *Scale : 1.f;
}

FAnimInstanceProxy* UBodyAnimInstance::CreateAnimInstanceProxy()
{
	// Engine pattern for custom proxies: the anim instance owns the proxy (not a UObject).
	return new FBodyAnimInstanceProxy(this);
}

void UBodyAnimInstance::DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy)
{
	delete static_cast<FBodyAnimInstanceProxy*>(InProxy);
}
