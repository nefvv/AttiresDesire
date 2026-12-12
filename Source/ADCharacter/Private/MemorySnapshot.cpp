#include "MemorySnapshot.h"

#include "ADCharacterLog.h"
#include "Animation/MorphTarget.h"
#include "Containers/Ticker.h"
#include "RenderingThread.h"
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
	for (TObjectIterator<USkeletalMesh> It; It; ++It) { ++Snapshot.SkeletalMeshes; Snapshot.ObjectNames.Add(It->GetFullName()); }
	for (TObjectIterator<UTexture> It; It; ++It) { ++Snapshot.Textures; Snapshot.ObjectNames.Add(It->GetFullName()); }
	for (TObjectIterator<UMorphTarget> It; It; ++It) { ++Snapshot.MorphTargets; Snapshot.ObjectNames.Add(It->GetFullName()); }
	for (TObjectIterator<UMaterialInstance> It; It; ++It) { ++Snapshot.MaterialInstances; Snapshot.ObjectNames.Add(It->GetFullName()); }
	Snapshot.ProcessMB = FPlatformMemory::GetStats().UsedPhysical / (1024.0 * 1024.0);
	Snapshot.Allocator = GMalloc ? GMalloc->GetDescriptiveName() : TEXT("unknown");
	Snapshot.bAllocatorReturnsMemory = !Snapshot.Allocator.Contains(TEXT("mimalloc"), ESearchCase::IgnoreCase);
	return Snapshot;
}

void FMemorySnapshot::CaptureSettled(TFunction<void(const FMemorySnapshot&)> OnDone, int32 StableTicks, int32 MaxTicks)
{
	struct FState
	{
		FMemorySnapshot Last;
		int32 Ticks = 0;
		int32 StableSince = 0;
	};
	TSharedRef<FState> State = MakeShared<FState>();
	State->Last = Capture(true);
	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([State, OnDone = MoveTemp(OnDone), StableTicks, MaxTicks](float)
	{
		++State->Ticks;
		if (State->Ticks % 10 != 0)
		{
			return true;
		}
		FlushRenderingCommands();
		const FMemorySnapshot Now = Capture(true);
		if (Now.SkeletalMeshes != State->Last.SkeletalMeshes || Now.Textures != State->Last.Textures
			|| Now.MorphTargets != State->Last.MorphTargets || Now.MaterialInstances != State->Last.MaterialInstances)
		{
			State->StableSince = State->Ticks;
		}
		State->Last = Now;
		if (State->Ticks - State->StableSince >= StableTicks || State->Ticks >= MaxTicks)
		{
			UE_LOG(LogADCharacter, Log, TEXT("MemorySnapshot settled after %d ticks (stable for %d): %s"), State->Ticks, State->Ticks - State->StableSince, *Now.ToString());
			OnDone(Now);
			return false;
		}
		return true;
	}));
}

int32 FMemorySnapshot::MaxObjectGrowth(const FMemorySnapshot& Before) const
{
	return FMath::Max(FMath::Max(SkeletalMeshes - Before.SkeletalMeshes, Textures - Before.Textures),
		FMath::Max(MorphTargets - Before.MorphTargets, MaterialInstances - Before.MaterialInstances));
}

FString FMemorySnapshot::DescribeGrowth(const FMemorySnapshot& Before, int32 MaxNames) const
{
	TArray<FString> Added = ObjectNames.Difference(Before.ObjectNames).Array();
	Added.Sort();
	FString Result = FString::Printf(TEXT("%d new objects"), Added.Num());
	for (int32 I = 0; I < Added.Num() && I < MaxNames; ++I)
	{
		Result += TEXT("\n  + ") + Added[I];
	}
	return Result;
}

FString FMemorySnapshot::ToString() const
{
	return FString::Printf(TEXT("%d skeletal meshes, %d textures, %d morph targets, %d material instances, %.1f MB (%s)"),
		SkeletalMeshes, Textures, MorphTargets, MaterialInstances, ProcessMB, *Allocator);
}
