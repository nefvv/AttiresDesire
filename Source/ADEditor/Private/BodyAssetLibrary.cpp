#include "BodyAssetLibrary.h"

#include "ADEditorLog.h"
#include "Animation/Skeleton.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/SkinnedAssetCommon.h"
#include "SkeletalMeshReductionSettings.h"
#include "Interfaces/ITargetPlatform.h"
#include "Interfaces/ITargetPlatformManagerModule.h"
#include "LODUtilities.h"
#include "PhysicsAssetUtils.h"
#include "PhysicsEngine/PhysicsAsset.h"

bool UBodyAssetLibrary::GenerateReducedLOD(USkeletalMesh* Mesh, int32 LodIndex, float TrianglePercentage, float ScreenSize)
{
	if (!Mesh || LodIndex < 1 || TrianglePercentage <= 0.f || TrianglePercentage > 1.f || ScreenSize <= 0.f)
	{
		UE_LOG(LogADEditor, Error, TEXT("GenerateReducedLOD: invalid arguments (LOD %d, %.2f)."), LodIndex, TrianglePercentage);
		return false;
	}

	Mesh->Modify();
	while (Mesh->GetLODNum() <= LodIndex)
	{
		Mesh->AddLODInfo();
	}

	FSkeletalMeshLODInfo* Info = Mesh->GetLODInfo(LodIndex);
	check(Info);
	FSkeletalMeshOptimizationSettings& Reduction = Info->ReductionSettings;
	Reduction.TerminationCriterion = SkeletalMeshTerminationCriterion::SMTC_NumOfTriangles;
	Reduction.NumOfTrianglesPercentage = TrianglePercentage;
	Reduction.BaseLOD = 0;
	Reduction.bRemapMorphTargets = true; // off by default: without it the reduced LOD has no morphs
	Info->ScreenSize = FPerPlatformFloat(ScreenSize);

	const ITargetPlatform* Platform = GetTargetPlatformManagerRef().GetRunningTargetPlatform();
	// LOD count unchanged + bRegenerateEvenIfImported: re-simplifies every LOD > 0 with its settings.
	if (!FLODUtilities::RegenerateLOD(Mesh, Platform, LodIndex + 1, /*bRegenerateEvenIfImported*/ true, /*bGenerateBaseLOD*/ false))
	{
		UE_LOG(LogADEditor, Error, TEXT("GenerateReducedLOD: RegenerateLOD failed for %s."), *Mesh->GetName());
		return false;
	}
	Mesh->MarkPackageDirty();
	return true;
}

bool UBodyAssetLibrary::RegeneratePhysicsAsset(USkeletalMesh* Mesh)
{
	UPhysicsAsset* Physics = Mesh ? Mesh->GetPhysicsAsset() : nullptr;
	if (!Physics)
	{
		UE_LOG(LogADEditor, Error, TEXT("RegeneratePhysicsAsset: no physics asset."));
		return false;
	}
	Physics->Modify();
	FText Error;
	const FPhysAssetCreateParams Params; // engine defaults, same as the import
	if (!FPhysicsAssetUtils::CreateFromSkeletalMesh(Physics, Mesh, Params, Error, /*bSetToMesh*/ true, /*bShowProgress*/ false))
	{
		UE_LOG(LogADEditor, Error, TEXT("RegeneratePhysicsAsset: %s"), *Error.ToString());
		return false;
	}
	Physics->MarkPackageDirty();
	return true;
}

bool UBodyAssetLibrary::AssignSkeleton(USkeletalMesh* Mesh, USkeleton* Skeleton)
{
	if (!Mesh || !Skeleton)
	{
		UE_LOG(LogADEditor, Error, TEXT("AssignSkeleton: no mesh or skeleton."));
		return false;
	}
	const FReferenceSkeleton& MeshBones = Mesh->GetRefSkeleton();
	const FReferenceSkeleton& SkeletonBones = Skeleton->GetReferenceSkeleton();
	for (int32 Index = 0; Index < MeshBones.GetRawBoneNum(); ++Index)
	{
		const FName Bone = MeshBones.GetBoneName(Index);
		const int32 SkeletonIndex = SkeletonBones.FindBoneIndex(Bone);
		const int32 Parent = MeshBones.GetParentIndex(Index);
		const FName MeshParent = Parent == INDEX_NONE ? NAME_None : MeshBones.GetBoneName(Parent);
		const int32 SkeletonParent = SkeletonIndex == INDEX_NONE ? INDEX_NONE : SkeletonBones.GetParentIndex(SkeletonIndex);
		const FName ExpectedParent = SkeletonParent == INDEX_NONE ? NAME_None : SkeletonBones.GetBoneName(SkeletonParent);
		if (SkeletonIndex == INDEX_NONE || MeshParent != ExpectedParent)
		{
			UE_LOG(LogADEditor, Error, TEXT("AssignSkeleton: %s bone %s (parent %s) does not match %s."),
				*Mesh->GetName(), *Bone.ToString(), *MeshParent.ToString(), *Skeleton->GetName());
			return false;
		}
	}
	if (Mesh->GetSkeleton() == Skeleton)
	{
		return true;
	}
	Mesh->Modify();
	Mesh->SetSkeleton(Skeleton);
	Mesh->MarkPackageDirty();
	return true;
}

bool UBodyAssetLibrary::SyncSkeletonReferencePose(USkeletalMesh* Mesh)
{
	USkeleton* Skeleton = Mesh ? Mesh->GetSkeleton() : nullptr;
	if (!Skeleton)
	{
		UE_LOG(LogADEditor, Error, TEXT("SyncSkeletonReferencePose: no skeleton."));
		return false;
	}
	Skeleton->Modify();
	Skeleton->UpdateReferencePoseFromMesh(Mesh);
	Skeleton->MarkPackageDirty();
	return true;
}
