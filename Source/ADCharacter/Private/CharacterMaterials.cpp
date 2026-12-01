#include "CharacterMaterials.h"

#include "Engine/SkeletalMesh.h"
#include "Engine/SkinnedAssetCommon.h"
#include "Materials/Material.h"
#include "Materials/MaterialInterface.h"

namespace CharacterMaterials
{
	TArray<EMaterialUsage> RequiredUsages()
	{
		return { MATUSAGE_SkeletalMesh, MATUSAGE_MorphTargets };
	}

	TArray<FString> FindProblems(const USkeletalMesh* Mesh)
	{
		TArray<FString> Problems;
		if (!Mesh)
		{
			Problems.Add(TEXT("no mesh"));
			return Problems;
		}
		const TArray<FSkeletalMaterial>& Materials = Mesh->GetMaterials();
		for (int32 Index = 0; Index < Materials.Num(); ++Index)
		{
			const UMaterialInterface* Interface = Materials[Index].MaterialInterface;
			const UMaterial* Base = Interface ? Interface->GetMaterial_Concurrent() : nullptr;
			const FString Slot = FString::Printf(TEXT("%s slot %d (%s)"), *Mesh->GetName(), Index, *Materials[Index].MaterialSlotName.ToString());
			if (!Interface || !Base)
			{
				Problems.Add(Slot + TEXT(": no material"));
				continue;
			}
			for (const EMaterialUsage Usage : RequiredUsages())
			{
				if (!Base->GetUsageByFlag(Usage))
				{
					Problems.Add(FString::Printf(TEXT("%s: %s (base %s) lacks usage %s"), *Slot, *Interface->GetName(), *Base->GetName(),
						*StaticEnum<EMaterialUsage>()->GetNameStringByValue(static_cast<int64>(Usage))));
				}
			}
		}
		return Problems;
	}
}
