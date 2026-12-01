#pragma once

#include "CoreMinimal.h"
#include "Materials/MaterialInterface.h"

class USkeletalMesh;

/**
 * Material rules for character meshes (body, items, Mutable's generated mesh). Their base materials
 * need these usage flags set in the asset: the editor only adds missing flags on the fly for saved
 * meshes, so Mutable's transient meshes otherwise render with the default material. Placeholder
 * materials get them from M_Placeholder (Scripts/Editor/placeholder_material.py, USAGE_FLAGS).
 */
namespace CharacterMaterials
{
	ADCHARACTER_API TArray<EMaterialUsage> RequiredUsages();

	/** "<slot>: <material> lacks <usage>" for every material slot of Mesh missing a required usage (or without a material). */
	ADCHARACTER_API TArray<FString> FindProblems(const USkeletalMesh* Mesh);
}
