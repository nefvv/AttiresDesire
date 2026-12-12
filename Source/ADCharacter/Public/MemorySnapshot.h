#pragma once

#include "CoreMinimal.h"
#include "Templates/Function.h"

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
	/** Full names of the counted objects (skeletal meshes, textures, morph targets, material instances), for DescribeGrowth. */
	TSet<FString> ObjectNames;

	/** Takes a snapshot. bCollect: full garbage collection and allocator trim first (call from the game thread). */
	static FMemorySnapshot Capture(bool bCollect);

	/**
	 * Takes a snapshot once the process has settled, then calls OnDone on the game thread. Every few ticks it runs
	 * a full GC, flushes rendering commands and trims the allocator; it is settled when the object counts stayed
	 * unchanged for StableTicks ticks (deferred releases of old generated meshes need ticks to happen, a single
	 * GC right after the last update catches a varying number of them). Gives up after MaxTicks and returns the
	 * last snapshot. Compare two settled snapshots.
	 */
	static void CaptureSettled(TFunction<void(const FMemorySnapshot&)> OnDone, int32 StableTicks = 60, int32 MaxTicks = 3000);

	/** Largest growth of the object counts between two snapshots. */
	int32 MaxObjectGrowth(const FMemorySnapshot& Before) const;

	/** Names of the counted objects that exist here but not in Before (diagnostics for a failed leak check). */
	FString DescribeGrowth(const FMemorySnapshot& Before, int32 MaxNames = 12) const;

	FString ToString() const;
};
