#include "BodySliders.h"

#include "ADCharacterLog.h"
#include "BodyAnimInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"

namespace BodySliders
{
	FVector2f MorphWeights(float V)
	{
		const float C = FMath::Clamp(V, 0.f, 1.f);
		return FVector2f(FMath::Max(0.f, 1.f - 2.f * C), FMath::Max(0.f, 2.f * C - 1.f));
	}

	float BoneScale(const FBodySliderRow& Row, float V)
	{
		const float C = FMath::Clamp(V, 0.f, 1.f);
		return C < 0.5f ? FMath::Lerp(Row.MinScale, 1.f, 2.f * C) : FMath::Lerp(1.f, Row.MaxScale, 2.f * C - 1.f);
	}

	static bool ApplyMorphs(USkeletalMeshComponent* Mesh, const USkeletalMesh* Asset, const FBodySliderRow& Row, float V)
	{
		if (!Asset->FindMorphTarget(Row.MinMorph) || !Asset->FindMorphTarget(Row.MaxMorph))
		{
			UE_LOG(LogADCharacter, Warning, TEXT("Body slider morphs %s/%s missing on %s."),
				*Row.MinMorph.ToString(), *Row.MaxMorph.ToString(), *Asset->GetName());
			return false;
		}
		const FVector2f Weights = MorphWeights(V);
		Mesh->SetMorphTarget(Row.MinMorph, Weights.X);
		Mesh->SetMorphTarget(Row.MaxMorph, Weights.Y);
		return true;
	}

	static bool ApplyBoneScale(USkeletalMeshComponent* Mesh, const USkeletalMesh* Asset, const FBodySliderRow& Row, float V)
	{
		UBodyAnimInstance* Anim = Cast<UBodyAnimInstance>(Mesh->GetAnimInstance());
		if (!Anim)
		{
			UE_LOG(LogADCharacter, Warning, TEXT("Body slider bone scale needs a UBodyAnimInstance on %s."), *Mesh->GetName());
			return false;
		}
		const FReferenceSkeleton& Skeleton = Asset->GetRefSkeleton();
		if (Skeleton.FindBoneIndex(Row.ScaleBone) == INDEX_NONE)
		{
			UE_LOG(LogADCharacter, Warning, TEXT("Body slider bone %s missing on %s."), *Row.ScaleBone.ToString(), *Asset->GetName());
			return false;
		}
		for (const FName& Keep : Row.KeepSizeBones)
		{
			if (Skeleton.FindBoneIndex(Keep) == INDEX_NONE)
			{
				UE_LOG(LogADCharacter, Warning, TEXT("Body slider keep-size bone %s missing on %s."), *Keep.ToString(), *Asset->GetName());
				return false;
			}
		}
		const float Scale = BoneScale(Row, V);
		Anim->SetBoneScale(Row.ScaleBone, Scale);
		for (const FName& Keep : Row.KeepSizeBones)
		{
			Anim->SetBoneScale(Keep, 1.f / Scale);
		}
		return true;
	}

	int32 ApplyItemMorphs(USkeletalMeshComponent* Mesh, const FBodySliderRow& Row, float V)
	{
		const USkeletalMesh* Asset = Mesh ? Mesh->GetSkeletalMeshAsset() : nullptr;
		if (!Asset || Row.Driver != EBodySliderDriver::MorphTargets)
		{
			return 0;
		}
		const FVector2f Weights = MorphWeights(V);
		int32 Set = 0;
		if (Asset->FindMorphTarget(Row.MinMorph))
		{
			Mesh->SetMorphTarget(Row.MinMorph, Weights.X);
			++Set;
		}
		if (Asset->FindMorphTarget(Row.MaxMorph))
		{
			Mesh->SetMorphTarget(Row.MaxMorph, Weights.Y);
			++Set;
		}
		return Set;
	}

	bool Apply(USkeletalMeshComponent* Mesh, const FBodySliderRow& Row, float V)
	{
		const USkeletalMesh* Asset = Mesh ? Mesh->GetSkeletalMeshAsset() : nullptr;
		if (!Asset)
		{
			return false;
		}
		switch (Row.Driver)
		{
		case EBodySliderDriver::BoneScale:
			return ApplyBoneScale(Mesh, Asset, Row, V);
		case EBodySliderDriver::MorphTargets:
		default:
			return ApplyMorphs(Mesh, Asset, Row, V);
		}
	}
}
