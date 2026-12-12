#pragma once

#include "CoreMinimal.h"

/**
 * Memory state of the process for leak checks (NFR-006): counts of the UObject kinds a Mutable update creates,
 * and the process memory. Compare two snapshots taken with the same settings.
 *
 * Why both: the object counts find leaked generated resources (meshes, textures, morph targets) in any
 * environment. The process memory (working set) also finds native leaks, but the allocator the editor binary
 * uses (mimalloc) keeps ~40 MB per Mutable update without a live allocation behind it (M0 finding, D18), so
 * the number is only meaningful with the allocator of the shipped game (Binned): bAllocatorReturnsMemory.
 */
struct ADCHARACTER_API FMemorySnapshot
{
	int32 SkeletalMeshes = 0;
	int32 Textures = 0;
	int32 MorphTargets = 0;
	int32 MaterialInstances = 0;
	/** Process working set in MB, after GC and an allocator trim when taken with bCollect. */
	double ProcessMB = 0.0;
	/** Name of the active allocator (FMalloc::GetDescriptiveName). */
	FString Allocator;
	/** False for allocators that keep freed memory per thread (mimalloc): ProcessMB can't prove a leak. */
	bool bAllocatorReturnsMemory = true;

	/** Takes a snapshot. bCollect: full garbage collection and allocator trim first (call from the game thread). */
	static FMemorySnapshot Capture(bool bCollect);

	/** Largest growth of the object counts between two snapshots. */
	int32 MaxObjectGrowth(const FMemorySnapshot& Before) const;

	FString ToString() const;
};
