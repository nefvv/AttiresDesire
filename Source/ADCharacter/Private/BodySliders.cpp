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

	/** One side: u in [0,1] -> (full morph weight, half morph weight). */
	static FVector2f SideWeights(float U, bool bHalf)
	{
		if (!bHalf)
		{
			return FVector2f(U, 0.f);
		}
		return U <= 0.5f ? FVector2f(0.f, 2.f * U) : FVector2f(2.f * U - 1.f, 2.f - 2.f * U);
	}

	FStagedMorphWeights StagedWeights(float V, bool bMinHalf, bool bMaxHalf)
	{
		const float C = FMath::Clamp(V, 0.f, 1.f);
		const FVector2f Min = SideWeights(FMath::Max(0.f, 1.f - 2.f * C), bMinHalf);
		const FVector2f Max = SideWeights(FMath::Max(0.f, 2.f * C - 1.f), bMaxHalf);
		FStagedMorphWeights Out;
		Out.Min = Min.X;
		Out.MinHalf = Min.Y;
		Out.Max = Max.X;
		Out.MaxHalf = Max.Y;
		return Out;
	}

	FStagedMorphWeights StagedWeights(const FBodySliderRow& Row, float V)
	{
		return StagedWeights(V, !Row.MinHalfMorph.IsNone(), !Row.MaxHalfMorph.IsNone());
	}

	float BoneScale(const FBodySliderRow& Row, float V)
	{
		const float C = FMath::Clamp(V, 0.f, 1.f);
		return C < 0.5f ? FMath::Lerp(Row.MinScale, 1.f, 2.f * C) : FMath::Lerp(1.f, Row.MaxScale, 2.f * C - 1.f);
	}

	static bool ApplyMorphs(USkeletalMeshComponent* Mesh, const USkeletalMesh* Asset, const FBodySliderRow& Row, float V)
	{
		if (!Asset->FindMorphTarget(Row.MinMorph) || !Asset->FindMorphTarget(Row.MaxMorph)
			|| (!Row.MinHalfMorph.IsNone() && !Asset->FindMorphTarget(Row.MinHalfMorph))
			|| (!Row.MaxHalfMorph.IsNone() && !Asset->FindMorphTarget(Row.MaxHalfMorph)))
		{
			UE_LOG(LogADCharacter, Warning, TEXT("Body slider morphs %s/%s (half-way %s/%s) missing on %s."),
				*Row.MinMorph.ToString(), *Row.MaxMorph.ToString(), *Row.MinHalfMorph.ToString(), *Row.MaxHalfMorph.ToString(), *Asset->GetName());
			return false;
		}
		const FStagedMorphWeights Weights = StagedWeights(Row, V);
		Mesh->SetMorphTarget(Row.MinMorph, Weights.Min);
		Mesh->SetMorphTarget(Row.MaxMorph, Weights.Max);
		if (!Row.MinHalfMorph.IsNone())
		{
			Mesh->SetMorphTarget(Row.MinHalfMorph, Weights.MinHalf);
		}
		if (!Row.MaxHalfMorph.IsNone())
		{
			Mesh->SetMorphTarget(Row.MaxHalfMorph, Weights.MaxHalf);
		}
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
		const FStagedMorphWeights Weights = StagedWeights(Row, V);
		int32 Set = 0;
		const TPair<FName, float> Morphs[] = {
			{ Row.MinMorph, Weights.Min }, { Row.MaxMorph, Weights.Max },
			{ Row.MinHalfMorph, Weights.MinHalf }, { Row.MaxHalfMorph, Weights.MaxHalf } };
		for (const TPair<FName, float>& Morph : Morphs)
		{
			if (!Morph.Key.IsNone() && Asset->FindMorphTarget(Morph.Key))
			{
				Mesh->SetMorphTarget(Morph.Key, Morph.Value);
				++Set;
			}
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
