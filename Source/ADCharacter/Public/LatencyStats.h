#pragma once

#include "CoreMinimal.h"

/** Summary of measured latencies (item swaps, spec §5.3). */
struct ADCHARACTER_API FLatencyStats
{
	int32 Count = 0;
	double MinMs = 0.0;
	double AvgMs = 0.0;
	/** Nearest-rank 95th percentile. */
	double P95Ms = 0.0;
	double MaxMs = 0.0;

	static FLatencyStats FromSamples(TArray<double> SamplesMs);

	/** "n=20 min 1.0 avg 2.0 p95 3.0 max 4.0 ms" */
	FString ToString() const;
};
