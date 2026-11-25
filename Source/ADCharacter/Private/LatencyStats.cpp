#include "LatencyStats.h"

FLatencyStats FLatencyStats::FromSamples(TArray<double> SamplesMs)
{
	FLatencyStats Stats;
	Stats.Count = SamplesMs.Num();
	if (SamplesMs.IsEmpty())
	{
		return Stats;
	}
	SamplesMs.Sort();
	double Sum = 0.0;
	for (const double Sample : SamplesMs)
	{
		Sum += Sample;
	}
	Stats.MinMs = SamplesMs[0];
	Stats.MaxMs = SamplesMs.Last();
	Stats.AvgMs = Sum / SamplesMs.Num();
	const int32 Rank = FMath::CeilToInt(0.95 * SamplesMs.Num()); // nearest rank, 1-based
	Stats.P95Ms = SamplesMs[FMath::Clamp(Rank - 1, 0, SamplesMs.Num() - 1)];
	return Stats;
}

FString FLatencyStats::ToString() const
{
	return FString::Printf(TEXT("n=%d min %.1f avg %.1f p95 %.1f max %.1f ms"), Count, MinMs, AvgMs, P95Ms, MaxMs);
}
