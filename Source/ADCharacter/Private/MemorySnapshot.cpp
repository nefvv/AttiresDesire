#include "MemorySnapshot.h"

#include "Animation/MorphTarget.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/Texture.h"
#include "HAL/MemoryBase.h"
#include "HAL/PlatformMemory.h"
#include "Materials/MaterialInstance.h"
#include "UObject/UObjectGlobals.h"
#include "UObject/UObjectIterator.h"

FMemorySnapshot FMemorySnapshot::Capture(bool bCollect)
{
	if (bCollect)
	{
		CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS, true);
		if (GMalloc)
		{
			GMalloc->Trim(true);
		}
	}
	FMemorySnapshot Snapshot;
	for (TObjectIterator<USkeletalMesh> It; It; ++It) { ++Snapshot.SkeletalMeshes; }
	for (TObjectIterator<UTexture> It; It; ++It) { ++Snapshot.Textures; }
	for (TObjectIterator<UMorphTarget> It; It; ++It) { ++Snapshot.MorphTargets; }
	for (TObjectIterator<UMaterialInstance> It; It; ++It) { ++Snapshot.MaterialInstances; }
	Snapshot.ProcessMB = FPlatformMemory::GetStats().UsedPhysical / (1024.0 * 1024.0);
	Snapshot.Allocator = GMalloc ? GMalloc->GetDescriptiveName() : TEXT("unknown");
	Snapshot.bAllocatorReturnsMemory = !Snapshot.Allocator.Contains(TEXT("mimalloc"), ESearchCase::IgnoreCase);
	return Snapshot;
}

int32 FMemorySnapshot::MaxObjectGrowth(const FMemorySnapshot& Before) const
{
	return FMath::Max(FMath::Max(SkeletalMeshes - Before.SkeletalMeshes, Textures - Before.Textures),
		FMath::Max(MorphTargets - Before.MorphTargets, MaterialInstances - Before.MaterialInstances));
}

FString FMemorySnapshot::ToString() const
{
	return FString::Printf(TEXT("%d skeletal meshes, %d textures, %d morph targets, %d material instances, %.1f MB (%s)"),
		SkeletalMeshes, Textures, MorphTargets, MaterialInstances, ProcessMB, *Allocator);
}
