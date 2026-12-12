#pragma once

#include "CoreMinimal.h"
#include "CharacterStats.h"
#include "GameFramework/HUD.h"
#include "CreatorHUD.generated.h"

/**
 * Stats overlay for the creator stage (spec §7.6): fps, `stat unit` values (frame, game, draw,
 * RHI, GPU in ms), resolution, quality level and the subject's per-character stats vs. §7.3 budgets.
 *
 * Toggle with F3, the console variable `ad.StatsOverlay 0|1`, or start with `-debugstats`.
 * Timings are sampled every frame without allocating; the text is rebuilt 4x per second and
 * character stats once per second.
 */
UCLASS()
class ADGAME_API ACreatorHUD : public AHUD
{
	GENERATED_BODY()

public:
	ACreatorHUD();

	static bool IsStatsOverlayVisible();
	static void SetStatsOverlayVisible(bool bVisible);
	static void ToggleStatsOverlay();

	virtual void DrawHUD() override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	struct FTimings
	{
		float FrameMs = 0.f;
		float GameMs = 0.f;
		float DrawMs = 0.f;
		float RhiMs = 0.f;
		float GpuMs = 0.f;
	};

	void SampleTimings();
	void RebuildLines();
	AActor* FindSubject() const;

	FTimings Timings;
	FCharacterStats CharacterStats;
	bool bHasCharacterStats = false;
	double LastSampleTime = 0.0;
	double LastTextTime = -1.0;
	double LastCharacterStatsTime = -1.0;

	struct FLine
	{
		FText Text;
		bool bOverBudget = false;
	};
	TArray<FLine> Lines;
};
