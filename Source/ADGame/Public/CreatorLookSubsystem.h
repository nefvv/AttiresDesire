#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "ToonLook.h"
#include "CreatorLookSubsystem.generated.h"

class APostProcessVolume;
class USkeletalMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UToonLookSettings;
struct FLookBenchState;

/** Anti-aliasing method (r.AntiAliasingMethod values). MSAA needs forward shading (restart, see spec §6.1). */
UENUM(BlueprintType)
enum class ELookAntiAliasing : uint8
{
	None = 0,
	FXAA = 1,
	TAA = 2,
	MSAA = 3,
	TSR = 4
};

/** A look variant: shading + outline + anti-aliasing (spec §6.1, D16 candidates). */
USTRUCT(BlueprintType)
struct ADGAME_API FLookVariant
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, Category = "Look")
	ECharacterShading Shading = ECharacterShading::Lit;

	UPROPERTY(BlueprintReadWrite, Category = "Look")
	ECharacterOutline Outline = ECharacterOutline::None;

	UPROPERTY(BlueprintReadWrite, Category = "Look")
	ELookAntiAliasing AntiAliasing = ELookAntiAliasing::TSR;

	bool operator==(const FLookVariant& Other) const
	{
		return Shading == Other.Shading && Outline == Other.Outline && AntiAliasing == Other.AntiAliasing;
	}

	/** e.g. "toonA_hull_tsr" */
	FString ToString() const;
};

/** Per mesh component state: its own materials (to restore "Lit") and the toon instances made for it. */
USTRUCT()
struct FLookTarget
{
	GENERATED_BODY()

	TWeakObjectPtr<AActor> Owner;

	TWeakObjectPtr<USkeletalMeshComponent> Component;

	UPROPERTY()
	TArray<TObjectPtr<UMaterialInterface>> Originals;

	UPROPERTY()
	TArray<TObjectPtr<UMaterialInstanceDynamic>> Toon;
};

/**
 * Switches the creator's look variants at runtime for the M0 comparison (spec §6.1, D16 open):
 * shading Lit / A (toon materials) / B (post-process cel shading), outlines none / inverted hull /
 * post-process, anti-aliasing TSR / TAA / FXAA / MSAA (MSAA only with forward shading).
 *
 * Characters register their mesh components per actor (again after every mesh change, since Mutable
 * swaps meshes and materials). The key light's direction and color are copied into MPC_Toon when
 * settings arrive and on `ad.Look.Light`; nothing ticks.
 *
 * Console (play): ad.Look, ad.Look.Shading lit|a|b, ad.Look.Outline none|hull|post,
 * ad.Look.AA none|fxaa|taa|tsr|msaa, ad.Look.OutlineWidth <px>, ad.Look.Light, ad.Look.Bench.
 */
UCLASS()
class ADGAME_API UCreatorLookSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	/** Replaces the registered components of Owner and applies the current variant to them. */
	void SetActorTargets(AActor* Owner, const TArray<USkeletalMeshComponent*>& Components, UToonLookSettings* Settings);

	void RemoveActor(AActor* Owner);

	void SetVariant(const FLookVariant& NewVariant);
	const FLookVariant& GetVariant() const { return Variant; }

	/** Outline width in pixels at 1080p (MPC_Toon OutlineWidth; scaled by ad.Look.OutlineScale from the quality preset). */
	void SetOutlineWidth(float Pixels);

	/** Copies the brightest directional light's direction and color into MPC_Toon. */
	void SyncLight();

	/** True if the renderer runs forward shading (needed for MSAA; read-only at runtime). */
	static bool IsForwardShading();

	/**
	 * Cycles the comparison variants: per variant waits, measures frame / game / GPU ms and draw calls
	 * over MeasureFrames, takes viewport screenshots (front, side, face; look-test face if spawned) and
	 * writes side-by-side sheets plus a table to Saved/Look/. Done gets the table lines.
	 */
	void RunBench(int32 MeasureFrames = 120, TFunction<void(const TArray<FString>&)> Done = nullptr);

	bool IsBenchRunning() const { return bBenchRunning; }

	virtual void Deinitialize() override;

private:
	void ApplyTo(FLookTarget& Target);
	void ApplyPostProcess();
	void ApplyAntiAliasing();
	void EnsureVolume();
	FLookTarget* FindTarget(const USkeletalMeshComponent* Component);
	UMaterialInterface* SourceOf(UMaterialInterface* Material) const;
	void BenchStep(TSharedRef<FLookBenchState> State);
	void FinishBench(TSharedRef<FLookBenchState> State);

	FLookVariant Variant;

	UPROPERTY()
	TObjectPtr<UToonLookSettings> Settings;

	/** Registered mesh components of all actors. */
	UPROPERTY()
	TArray<FLookTarget> Targets;

	/** Toon instance -> its source material (so a re-registration while toon is applied finds the originals). */
	TMap<TWeakObjectPtr<UMaterialInstanceDynamic>, TWeakObjectPtr<UMaterialInterface>> ToonSources;

	UPROPERTY()
	TObjectPtr<APostProcessVolume> Volume;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> CelMaterial;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> OutlineMaterial;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> HullMaterial;

	bool bBenchRunning = false;
};
