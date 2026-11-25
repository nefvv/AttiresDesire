#include "BodySliders.h"

#include "ADCharacterLog.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"

namespace BodySliders
{
	FVector2f MorphWeights(float V)
	{
		const float C = FMath::Clamp(V, 0.f, 1.f);
		return FVector2f(FMath::Max(0.f, 1.f - 2.f * C), FMath::Max(0.f, 2.f * C - 1.f));
	}

	bool Apply(USkeletalMeshComponent* Mesh, const FBodySliderRow& Row, float V)
	{
		const USkeletalMesh* Asset = Mesh ? Mesh->GetSkeletalMeshAsset() : nullptr;
		if (!Asset)
		{
			return false;
		}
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
}
