#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PerfTestDirector.generated.h"

struct FPerfRunState;

/**
 * Scripted performance run of L_PerfTest (spec §7.6, NFR-001/005/006; driven by Scripts/perf.ps1).
 * Inactive unless the game is started with -perftest. Sequence, with the CSV profiler recording:
 *   warm-up -> baseline frames -> item swaps (memory before/after) -> a sweep of every body slider
 *   -> optional look bench (-lookbench, ad.Look.Bench).
 * Then checks the spec §7 budgets, writes Saved/Perf/perf_result.json and perf_result.md, and exits
 * with code 0 (pass) or 1 (a budget exceeded).
 */
UCLASS()
class ADGAME_API APerfTestDirector : public AActor
{
	GENERATED_BODY()

public:
	APerfTestDirector();

	/** Frames to wait after the character is assembled. */
	UPROPERTY(EditAnywhere, Category = "Perf")
	int32 WarmupFrames = 180;

	/** Frames measured with the default character, nothing changing. */
	UPROPERTY(EditAnywhere, Category = "Perf")
	int32 BaselineFrames = 600;

	/** Item swaps (spec §7.5: memory stable after 100 swaps, NFR-006). */
	UPROPERTY(EditAnywhere, Category = "Perf")
	int32 Swaps = 100;

	/** Frames per body slider sweep (0 -> 1 -> 0). */
	UPROPERTY(EditAnywhere, Category = "Perf")
	int32 SweepFramesPerSlider = 120;

	/** Frame budget on the reference machine (D25: 60 fps at 1080p High on the dev machine). */
	UPROPERTY(EditAnywhere, Category = "Perf")
	float MaxAverageFrameMs = 16.667f;

	/** Loaded item swap latency (spec §5.3). */
	UPROPERTY(EditAnywhere, Category = "Perf")
	float MaxSwapP95Ms = 250.f;

	/** Memory growth allowed over the swaps, after garbage collection (NFR-006). */
	UPROPERTY(EditAnywhere, Category = "Perf")
	float MaxMemoryGrowthMB = 64.f;

	/** Engine scalability level used for "High" (spec §6.3). */
	UPROPERTY(EditAnywhere, Category = "Perf")
	int32 ScalabilityLevel = 3;

protected:
	virtual void BeginPlay() override;

private:
	void Step(TSharedRef<FPerfRunState> State);
	void Finish(TSharedRef<FPerfRunState> State);
};
