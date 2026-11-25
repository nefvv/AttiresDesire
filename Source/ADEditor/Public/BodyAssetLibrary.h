#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "BodyAssetLibrary.generated.h"

class USkeletalMesh;

/**
 * Editor-only asset helpers for the body import scripts (Scripts/Editor/*.py), for settings the
 * engine's Python API does not expose.
 */
UCLASS()
class ADEDITOR_API UBodyAssetLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * (Re)generates LodIndex of Mesh from LOD0 with TrianglePercentage of LOD0's triangles and
	 * remaps the morph targets onto it (spec §7.3: LOD1 50 % with morphs for detail view and
	 * gallery preview). ScreenSize is the screen size below which the LOD is used. Adds LOD
	 * infos as needed and drops LODs above LodIndex.
	 */
	UFUNCTION(BlueprintCallable, Category = "AttiresDesire|Editor")
	static bool GenerateReducedLOD(USkeletalMesh* Mesh, int32 LodIndex, float TrianglePercentage, float ScreenSize);

	/**
	 * Copies Mesh's reference pose into its Skeleton asset. Reimports merge into the existing
	 * skeleton and keep its old pose, so a changed bind pose (e.g. unit fix) needs this.
	 */
	UFUNCTION(BlueprintCallable, Category = "AttiresDesire|Editor")
	static bool SyncSkeletonReferencePose(USkeletalMesh* Mesh);

	/**
	 * Rebuilds Mesh's physics asset bodies from the current mesh with default settings, keeping
	 * the asset and its references. The bodies define the render bounds, so a stale asset (old
	 * bind pose / units) culls the body. Only for generated assets; a hand-tuned one (D28 region
	 * picking) must not be regenerated.
	 */
	UFUNCTION(BlueprintCallable, Category = "AttiresDesire|Editor")
	static bool RegeneratePhysicsAsset(USkeletalMesh* Mesh);

	/**
	 * Makes Mesh use Skeleton (e.g. the base body skeleton for items). Fails unless every bone of
	 * Mesh exists in Skeleton with the same parent. Interchange's "Skeleton" import option is not
	 * applied by scripted imports (UE 5.8), so item imports create their own skeleton and call this.
	 */
	UFUNCTION(BlueprintCallable, Category = "AttiresDesire|Editor")
	static bool AssignSkeleton(USkeletalMesh* Mesh, USkeleton* Skeleton);
};
