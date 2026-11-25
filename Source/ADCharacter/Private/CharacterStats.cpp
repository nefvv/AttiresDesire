#include "CharacterStats.h"

#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInterface.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "StaticMeshResources.h"

namespace
{
	void CollectTextures(const UMeshComponent* Component, TSet<const UTexture*>& OutTextures)
	{
		TArray<UTexture*> Used;
		for (int32 Index = 0; Index < Component->GetNumMaterials(); ++Index)
		{
			if (const UMaterialInterface* Material = Component->GetMaterial(Index))
			{
				Used.Reset();
				Material->GetUsedTextures(Used);
				for (const UTexture* Texture : Used)
				{
					if (Texture)
					{
						OutTextures.Add(Texture);
					}
				}
			}
		}
	}
}

FCharacterStats FCharacterStats::FromActor(const AActor* Actor)
{
	FCharacterStats Stats;
	if (!Actor)
	{
		return Stats;
	}

	TSet<const UTexture*> Textures;
	TInlineComponentArray<const UMeshComponent*> Components(Actor);
	for (const UMeshComponent* Component : Components)
	{
		if (!Component || !Component->IsVisible())
		{
			continue;
		}

		if (const UStaticMeshComponent* StaticComp = Cast<UStaticMeshComponent>(Component))
		{
			const UStaticMesh* Mesh = StaticComp->GetStaticMesh();
			const FStaticMeshRenderData* RenderData = Mesh ? Mesh->GetRenderData() : nullptr;
			if (!RenderData || RenderData->LODResources.IsEmpty())
			{
				continue;
			}
			const FStaticMeshLODResources& LOD0 = RenderData->LODResources[0];
			Stats.Triangles += LOD0.GetNumTriangles();
			Stats.RenderedTriangles += LOD0.GetNumTriangles();
			Stats.Sections += LOD0.Sections.Num();
		}
		else if (const USkinnedMeshComponent* SkinnedComp = Cast<USkinnedMeshComponent>(Component))
		{
			const USkinnedAsset* Asset = SkinnedComp->GetSkinnedAsset();
			const FSkeletalMeshRenderData* RenderData = Asset ? Asset->GetResourceForRendering() : nullptr;
			if (!RenderData || RenderData->LODRenderData.IsEmpty())
			{
				continue;
			}
			const FSkeletalMeshLODRenderData& LOD0 = RenderData->LODRenderData[0];
			Stats.Triangles += static_cast<int32>(LOD0.GetTotalFaces());
			const int32 Rendered = FMath::Clamp(SkinnedComp->GetPredictedLODLevel(), 0, RenderData->LODRenderData.Num() - 1);
			Stats.RenderedLOD = FMath::Max(Stats.RenderedLOD, Rendered);
			Stats.RenderedTriangles += static_cast<int32>(RenderData->LODRenderData[Rendered].GetTotalFaces());
			Stats.LODCount = Stats.LODCount == 0 ? RenderData->LODRenderData.Num() : FMath::Min(Stats.LODCount, RenderData->LODRenderData.Num());
			Stats.Sections += LOD0.RenderSections.Num();
			Stats.Bones = FMath::Max(Stats.Bones, Asset->GetRefSkeleton().GetNum());
		}
		else
		{
			continue;
		}

		++Stats.MeshComponents;
		CollectTextures(Component, Textures);
	}

	for (const UTexture* Texture : Textures)
	{
		Stats.TextureMemoryBytes += Texture->CalcTextureMemorySizeEnum(TMC_ResidentMips);
	}
	return Stats;
}
