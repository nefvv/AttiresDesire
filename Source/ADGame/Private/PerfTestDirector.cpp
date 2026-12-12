#include "PerfTestDirector.h"

#include "ADGameLog.h"
#include "CharacterAssembler.h"
#include "CharacterStats.h"
#include "Containers/Ticker.h"
#include "CreatorCharacter.h"
#include "CreatorLookSubsystem.h"
#include "DynamicRHI.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/FileManager.h"
#include "HAL/MemoryBase.h"
#include "HAL/PlatformMemory.h"
#include "LatencyStats.h"
#include "MemorySnapshot.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "RHIStats.h"
#include "ShaderCompiler.h"
#include "RenderCore.h"
#include "UObject/UObjectGlobals.h"

/** One measured section of the run. */
struct FPerfPhase
{
	FString Name;
	TArray<double> Frame, Game, Gpu;
};

struct FPerfRunState
{
	TWeakObjectPtr<ACreatorCharacter> Character;
	int32 Phase = 0;
	int32 Wait = 0;
	int32 SliderIndex = 0;
	int32 SweepFrame = 0;
	TArray<FName> Sliders;
	TArray<FPerfPhase> Phases;
	FItemBenchResult Swaps;
	bool bSwapsDone = false;
	bool bLookBench = false;
	bool bLookDone = false;
	TArray<FString> LookLines;
	double MemoryBeforeMB = 0, MemoryAfterMB = 0;
	FMemorySnapshot SnapshotBefore, SnapshotAfter;
	bool bSettled = false; // set by FMemorySnapshot::CaptureSettled
};

namespace
{
	/** Generated meshes/textures/morph targets/material instances allowed to remain after the swaps (NFR-006). */
	constexpr int32 MaxObjectGrowth = 4;

	void Exec(UWorld* World, const TCHAR* Command)
	{
		if (GEngine)
		{
			GEngine->Exec(World, Command);
		}
	}

	void Sample(FPerfPhase& Phase)
	{
		Phase.Frame.Add(FApp::GetDeltaTime() * 1000.0);
		Phase.Game.Add(FPlatformTime::ToMilliseconds(GGameThreadTime));
		Phase.Gpu.Add(FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles(0)));
	}

	FString PhaseLine(const FPerfPhase& Phase)
	{
		const FLatencyStats Frame = FLatencyStats::FromSamples(Phase.Frame);
		const FLatencyStats Game = FLatencyStats::FromSamples(Phase.Game);
		const FLatencyStats Gpu = FLatencyStats::FromSamples(Phase.Gpu);
		return FString::Printf(TEXT("| %s | %d | %.2f | %.2f | %.2f | %.2f | %.2f |"), *Phase.Name, Frame.Count, Frame.AvgMs, Frame.P95Ms, Game.AvgMs, Gpu.AvgMs, Gpu.P95Ms);
	}
}

APerfTestDirector::APerfTestDirector()
{
	PrimaryActorTick.bCanEverTick = false;
}

void APerfTestDirector::BeginPlay()
{
	Super::BeginPlay();
	if (!FParse::Param(FCommandLine::Get(), TEXT("perftest")))
	{
		UE_LOG(LogADGame, Display, TEXT("PerfTestDirector: inactive (start the game with -perftest, see Scripts/perf.ps1)."));
		return;
	}
	TSharedRef<FPerfRunState> State = MakeShared<FPerfRunState>();
	State->bLookBench = FParse::Param(FCommandLine::Get(), TEXT("lookbench"));
	for (TActorIterator<ACreatorCharacter> It(GetWorld()); It; ++It)
	{
		State->Character = *It;
		break;
	}
	if (!State->Character.IsValid())
	{
		UE_LOG(LogADGame, Error, TEXT("PerfTestDirector: no CreatorCharacter in the map."));
		FPlatformMisc::RequestExitWithStatus(false, 2);
		return;
	}
	State->Sliders = State->Character->GetBodySliderIds();
	FString Backend;
	if (FParse::Value(FCommandLine::Get(), TEXT("perfbackend="), Backend) && Backend.Equals(TEXT("leaderpose"), ESearchCase::IgnoreCase))
	{
		State->Character->SetAssemblyBackend(ECharacterAssemblyBackend::LeaderPose); // comparison runs (D18)
	}
	// Unlocked frame rate, no vsync, High preset, full resolution: measure the cost, not the cap.
	Exec(GetWorld(), TEXT("r.VSync 0"));
	Exec(GetWorld(), TEXT("t.MaxFPS 0"));
	Exec(GetWorld(), *FString::Printf(TEXT("scalability %d"), ScalabilityLevel));
	Exec(GetWorld(), TEXT("r.ScreenPercentage 100"));
	UE_LOG(LogADGame, Display, TEXT("PerfTestDirector: started (%d sliders, %d swaps, look bench %s)."), State->Sliders.Num(), Swaps, State->bLookBench ? TEXT("on") : TEXT("off"));
	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(this, [this, State](float)
	{
		Step(State);
		return State->Phase < 100;
	}));
}

void APerfTestDirector::Step(TSharedRef<FPerfRunState> State)
{
	ACreatorCharacter* Character = State->Character.Get();
	if (!Character)
	{
		State->Phase = 100;
		FPlatformMisc::RequestExitWithStatus(false, 2);
		return;
	}
	if (State->Wait > 0)
	{
		--State->Wait;
		return;
	}
	switch (State->Phase)
	{
	case 0: // character assembled (Mutable compile + first build), then warm-up
		if (Character->GetAssembler() && !Character->GetAssembler()->IsBusy())
		{
			State->Wait = WarmupFrames;
			State->Phase = 1;
		}
		break;
	case 1:
		if (GShaderCompilingManager && GShaderCompilingManager->GetNumRemainingJobs() > 0)
		{
			State->Wait = 30; // uncooked run: measure only once all shaders are compiled
			break;
		}
		Exec(GetWorld(), TEXT("csvprofile start"));
		State->Phases.Add({ TEXT("baseline") });
		State->Phase = 2;
		break;
	case 2: // baseline
		Sample(State->Phases.Last());
		if (State->Phases.Last().Frame.Num() >= BaselineFrames)
		{
			// Measure from a settled state, not right after GC: deferred releases of generated meshes need ticks (NFR-006).
			State->bSettled = false;
			FMemorySnapshot::CaptureSettled([State](const FMemorySnapshot& Snapshot)
			{
				State->SnapshotBefore = Snapshot;
				State->MemoryBeforeMB = Snapshot.ProcessMB;
				State->bSettled = true;
			});
			State->Phase = 20;
		}
		break;
	case 20: // waiting for the settled "before" snapshot
		if (State->bSettled)
		{
			State->Phases.Add({ TEXT("item swaps") });
			Character->RunItemBench(Swaps, [State](const FItemBenchResult& Result)
			{
				State->Swaps = Result;
				State->bSwapsDone = true;
			});
			State->Phase = 3;
		}
		break;
	case 3: // swaps running
		Sample(State->Phases.Last());
		if (State->bSwapsDone)
		{
			State->bSettled = false;
			FMemorySnapshot::CaptureSettled([State](const FMemorySnapshot& Snapshot)
			{
				State->SnapshotAfter = Snapshot;
				State->MemoryAfterMB = Snapshot.ProcessMB;
				State->bSettled = true;
			});
			State->Phase = 4;
		}
		break;
	case 4: // waiting for the settled "after" snapshot
		if (State->bSettled)
		{
			State->Phases.Add({ TEXT("slider sweeps") });
			State->SliderIndex = 0;
			State->SweepFrame = 0;
			State->Phase = 5;
		}
		break;
	case 5: // sweep each slider 0 -> 1 -> 0, one value per frame (same-frame slider path, spec §5.3)
		if (State->SliderIndex < State->Sliders.Num())
		{
			const float T = static_cast<float>(State->SweepFrame) / FMath::Max(1, SweepFramesPerSlider);
			Character->SetBodySlider(State->Sliders[State->SliderIndex], 1.f - FMath::Abs(2.f * T - 1.f));
			Sample(State->Phases.Last());
			if (++State->SweepFrame > SweepFramesPerSlider)
			{
				Character->ResetBodySliders();
				State->SweepFrame = 0;
				++State->SliderIndex;
			}
		}
		else
		{
			State->Phase = 6;
		}
		break;
	case 6:
		if (State->bLookBench)
		{
			Exec(GetWorld(), TEXT("ad.LookTest on")); // anime-face reference for the look sheets
			State->Wait = 120;
			State->Phase = 60;
		}
		else
		{
			State->Phase = 8;
		}
		break;
	case 60:
		{
			if (UCreatorLookSubsystem* Look = GetWorld()->GetSubsystem<UCreatorLookSubsystem>())
			{
				Look->RunBench(120, [State](const TArray<FString>& Lines)
				{
					State->LookLines = Lines;
					State->bLookDone = true;
				});
			}
			else
			{
				State->bLookDone = true;
			}
			State->Phase = 7;
		}
		break;
	case 7:
		if (State->bLookDone)
		{
			State->Phase = 8;
		}
		break;
	case 8:
		Exec(GetWorld(), TEXT("csvprofile stop"));
		State->Wait = 10; // CSV file written on stop
		State->Phase = 9;
		break;
	case 9:
		Finish(State);
		State->Phase = 100;
		break;
	default:
		break;
	}
}

void APerfTestDirector::Finish(TSharedRef<FPerfRunState> State)
{
	const FCharacterStats Stats = FCharacterStats::FromActor(State->Character.Get());
	TArray<FString> Failures;
	auto Check = [&Failures](bool bOk, const FString& What) { if (!bOk) { Failures.Add(What); } };

	// Spec §7.3 per-character budget.
	Check(Stats.Triangles <= CharacterBudget::MaxTriangles, FString::Printf(TEXT("triangles %d > %d"), Stats.Triangles, CharacterBudget::MaxTriangles));
	Check(Stats.Sections <= CharacterBudget::MaxSections, FString::Printf(TEXT("sections %d > %d"), Stats.Sections, CharacterBudget::MaxSections));
	Check(Stats.Bones <= CharacterBudget::MaxBones, FString::Printf(TEXT("bones %d > %d"), Stats.Bones, CharacterBudget::MaxBones));
	Check(Stats.TextureMemoryBytes <= CharacterBudget::MaxTextureMemoryHighBytes, FString::Printf(TEXT("texture memory %.1f MB > 400 MB"), Stats.TextureMemoryBytes / (1024.0 * 1024.0)));
	Check(Stats.LODCount >= 2, FString::Printf(TEXT("LODs %d < 2"), Stats.LODCount));

	// Frame budget (D25 reference machine) per phase.
	for (const FPerfPhase& Phase : State->Phases)
	{
		const FLatencyStats Frame = FLatencyStats::FromSamples(Phase.Frame);
		Check(Frame.AvgMs <= MaxAverageFrameMs, FString::Printf(TEXT("%s: average frame %.2f ms > %.2f ms"), *Phase.Name, Frame.AvgMs, MaxAverageFrameMs));
	}

	// Swaps: latency (spec §5.3) and memory (NFR-006).
	TArray<double> Loaded;
	for (const TPair<FString, TArray<double>>& Entry : State->Swaps.Samples)
	{
		if (!Entry.Key.Contains(TEXT("cold")))
		{
			Loaded.Append(Entry.Value);
		}
	}
	const FLatencyStats Swap = FLatencyStats::FromSamples(Loaded);
	Check(Swap.Count > 0, TEXT("no item swaps measured"));
	Check(Swap.P95Ms <= MaxSwapP95Ms, FString::Printf(TEXT("loaded swap p95 %.1f ms > %.0f ms"), Swap.P95Ms, MaxSwapP95Ms));
	Check(State->Swaps.Failures == 0, FString::Printf(TEXT("%d item swaps failed"), State->Swaps.Failures));
	const double Growth = State->MemoryAfterMB - State->MemoryBeforeMB;
	Check(Growth <= MaxMemoryGrowthMB, FString::Printf(TEXT("memory grew %.1f MB over %d swaps > %.0f MB"), Growth, Swaps, MaxMemoryGrowthMB));
	const int32 ObjectGrowth = State->SnapshotAfter.MaxObjectGrowth(State->SnapshotBefore);
	Check(ObjectGrowth <= MaxObjectGrowth, FString::Printf(TEXT("generated objects grew by %d over %d swaps > %d"), ObjectGrowth, Swaps, MaxObjectGrowth));

	FVector2D ViewSize(0, 0);
	if (GetWorld()->GetGameViewport())
	{
		GetWorld()->GetGameViewport()->GetViewportSize(ViewSize);
	}
	TArray<FString> Lines;
	Lines.Add(FString::Printf(TEXT("# Perf run %s: %s"), *FDateTime::Now().ToString(), Failures.IsEmpty() ? TEXT("PASS") : TEXT("FAIL")));
	Lines.Add(FString::Printf(TEXT("Viewport %.0fx%.0f, scalability %d, %s backend, %s shading, look variant %s, RHI %s."), ViewSize.X, ViewSize.Y, ScalabilityLevel,
		*StaticEnum<ECharacterAssemblyBackend>()->GetNameStringByValue(static_cast<int64>(State->Character->GetAssemblyBackend())),
		UCreatorLookSubsystem::IsForwardShading() ? TEXT("forward") : TEXT("deferred"),
		GetWorld()->GetSubsystem<UCreatorLookSubsystem>() ? *GetWorld()->GetSubsystem<UCreatorLookSubsystem>()->GetVariant().ToString() : TEXT("-"), GDynamicRHI ? GDynamicRHI->GetName() : TEXT("?")));
	Lines.Add(TEXT(""));
	Lines.Add(TEXT("| Phase | Frames | Frame ms avg | Frame ms p95 | Game ms avg | GPU ms avg | GPU ms p95 |"));
	Lines.Add(TEXT("|---|---|---|---|---|---|---|"));
	for (const FPerfPhase& Phase : State->Phases)
	{
		Lines.Add(PhaseLine(Phase));
	}
	Lines.Add(TEXT(""));
	Lines.Add(FString::Printf(TEXT("Character (spec §7.3): %d LOD0 triangles, %d sections, %d bones, %d LODs, %.1f MB textures, %d components."),
		Stats.Triangles, Stats.Sections, Stats.Bones, Stats.LODCount, Stats.TextureMemoryBytes / (1024.0 * 1024.0), Stats.MeshComponents));
	Lines.Add(FString::Printf(TEXT("Item swaps (loaded): %s; failures %d. Memory after GC + allocator trim %.1f -> %.1f MB (%+.1f MB)."), *Swap.ToString(), State->Swaps.Failures,
		State->MemoryBeforeMB, State->MemoryAfterMB, Growth));
	Lines.Add(FString::Printf(TEXT("Memory per swap %+.2f MB (allocator %s). Objects before: %s; after: %s."), Growth / FMath::Max(1, Swaps), *State->SnapshotAfter.Allocator,
		*State->SnapshotBefore.ToString(), *State->SnapshotAfter.ToString()));
	Lines.Append(State->Swaps.Lines);
	if (!State->LookLines.IsEmpty())
	{
		Lines.Add(TEXT(""));
		Lines.Append(State->LookLines);
	}
	Lines.Add(TEXT(""));
	for (const FString& Failure : Failures)
	{
		Lines.Add(TEXT("FAIL: ") + Failure);
	}

	const FString Dir = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Perf")));
	IFileManager::Get().MakeDirectory(*Dir, true);
	FFileHelper::SaveStringToFile(FString::Join(Lines, TEXT("\n")) + TEXT("\n"), *FPaths::Combine(Dir, TEXT("perf_result.md")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	const FLatencyStats Baseline = FLatencyStats::FromSamples(State->Phases.IsEmpty() ? TArray<double>() : State->Phases[0].Frame);
	const FString Json = FString::Printf(TEXT("{\"pass\": %s, \"failures\": %d, \"baselineFrameMs\": %.3f, \"swapP95Ms\": %.2f, \"memoryGrowthMB\": %.1f, \"triangles\": %d, \"sections\": %d}\n"),
		Failures.IsEmpty() ? TEXT("true") : TEXT("false"), Failures.Num(), Baseline.AvgMs, Swap.P95Ms, Growth, Stats.Triangles, Stats.Sections);
	FFileHelper::SaveStringToFile(Json, *FPaths::Combine(Dir, TEXT("perf_result.json")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	for (const FString& Line : Lines)
	{
		UE_LOG(LogADGame, Display, TEXT("%s"), *Line);
	}
	FPlatformMisc::RequestExitWithStatus(false, Failures.IsEmpty() ? 0 : 1);
}
