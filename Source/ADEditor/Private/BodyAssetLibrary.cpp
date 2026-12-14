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
#include "PhysicsEngine/SkeletalBodySetup.h"
#include "PhysicsEngine/BodySetup.h"
#include "ReferenceSkeleton.h"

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

TArray<FString> UBodyAssetLibrary::DescribePhysicsAsset(USkeletalMesh* Mesh)
{
	TArray<FString> Lines;
	const FReferenceSkeleton& Ref = Mesh->GetRefSkeleton();
	TArray<FTransform> Comp;
	Comp.SetNum(Ref.GetNum());
	for (int32 I = 0; I < Ref.GetNum(); ++I)
	{
		const int32 P = Ref.GetParentIndex(I);
		Comp[I] = P == INDEX_NONE ? Ref.GetRefBonePose()[I] : Ref.GetRefBonePose()[I] * Comp[P];
		Lines.Add(FString::Printf(TEXT("bone %d %s parent %s pos %s"), I, *Ref.GetBoneName(I).ToString(), P == INDEX_NONE ? TEXT("-") : *Ref.GetBoneName(P).ToString(), *Comp[I].GetLocation().ToString()));
	}
	if (UPhysicsAsset* Physics = Mesh->GetPhysicsAsset())
	{
		for (const USkeletalBodySetup* Body : Physics->SkeletalBodySetups)
		{
			const FKAggregateGeom& G = Body->AggGeom;
			FString Shapes;
			for (const FKSphereElem& E : G.SphereElems) { Shapes += FString::Printf(TEXT(" sphere c=%s r=%.1f"), *E.Center.ToString(), E.Radius); }
			for (const FKSphylElem& E : G.SphylElems) { Shapes += FString::Printf(TEXT(" sphyl c=%s rot=%s r=%.1f len=%.1f"), *E.Center.ToString(), *E.Rotation.ToString(), E.Radius, E.Length); }
			for (const FKBoxElem& E : G.BoxElems) { Shapes += FString::Printf(TEXT(" box c=%s x=%.1f y=%.1f z=%.1f"), *E.Center.ToString(), E.X, E.Y, E.Z); }
			Lines.Add(FString::Printf(TEXT("body %s %s collision=%d"), *Body->BoneName.ToString(), *Shapes, static_cast<int32>(Body->CollisionReponse)));
		}
	}
	return Lines;
}

bool UBodyAssetLibrary::BuildPickPhysicsAsset(USkeletalMesh* Mesh, const TArray<FPickBodySpec>& Specs)
{
	UPhysicsAsset* Physics = Mesh ? Mesh->GetPhysicsAsset() : nullptr;
	if (!Physics || Specs.IsEmpty())
	{
		UE_LOG(LogADEditor, Error, TEXT("BuildPickPhysicsAsset: no physics asset or no bodies."));
		return false;
	}
	const FReferenceSkeleton& Ref = Mesh->GetRefSkeleton();
	auto RestTransform = [&Ref](int32 BoneIndex)
	{
		FTransform T = FTransform::Identity;
		for (int32 I = BoneIndex; I != INDEX_NONE; I = Ref.GetParentIndex(I))
		{
			T = T * Ref.GetRefBonePose()[I];
		}
		return T;
	};

	Physics->Modify();
	while (Physics->SkeletalBodySetups.Num() > 0)
	{
		FPhysicsAssetUtils::DestroyBody(Physics, 0);
	}
	const FPhysAssetCreateParams Params;
	for (const FPickBodySpec& Spec : Specs)
	{
		const int32 BoneIndex = Ref.FindBoneIndex(Spec.Bone);
		if (BoneIndex == INDEX_NONE)
		{
			UE_LOG(LogADEditor, Error, TEXT("BuildPickPhysicsAsset: bone %s not in %s."), *Spec.Bone.ToString(), *Mesh->GetName());
			return false;
		}
		const int32 Body = FPhysicsAssetUtils::CreateNewBody(Physics, Spec.Bone, Params);
		if (Body == INDEX_NONE)
		{
			UE_LOG(LogADEditor, Error, TEXT("BuildPickPhysicsAsset: could not create the body for %s."), *Spec.Bone.ToString());
			return false;
		}
		USkeletalBodySetup* Setup = Physics->SkeletalBodySetups[Body];
		Setup->Modify();
		Setup->AggGeom.EmptyElements();
		Setup->CollisionReponse = EBodyCollisionResponse::BodyCollision_Enabled;
		Setup->CollisionTraceFlag = CTF_UseSimpleAsComplex;
		Setup->PhysicsType = PhysType_Kinematic;

		const FTransform Rest = RestTransform(BoneIndex);
		const FVector Mid = (Spec.A + Spec.B) * 0.5;
		const double Length = (Spec.B - Spec.A).Size();
		if (Length < 0.1)
		{
			FKSphereElem Sphere;
			Sphere.Center = Rest.InverseTransformPosition(Mid);
			Sphere.Radius = Spec.Radius;
			Setup->AggGeom.SphereElems.Add(Sphere);
		}
		else
		{
			const FVector LocalAxis = Rest.InverseTransformVectorNoScale((Spec.B - Spec.A) / Length);
			FKSphylElem Capsule;
			Capsule.Center = Rest.InverseTransformPosition(Mid);
			Capsule.Rotation = FQuat::FindBetweenNormals(FVector::UpVector, LocalAxis).Rotator();
			Capsule.Radius = Spec.Radius;
			Capsule.Length = Length; // cylinder part; the caps extend Radius beyond A and B
			Setup->AggGeom.SphylElems.Add(Capsule);
		}
		Setup->InvalidatePhysicsData();
		Setup->CreatePhysicsMeshes();
	}
	Physics->UpdateBodySetupIndexMap();
	Physics->UpdateBoundsBodiesArray();
	Physics->RefreshPhysicsAssetChange();
	Physics->MarkPackageDirty();
	return true;
}
