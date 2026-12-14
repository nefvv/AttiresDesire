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

/** A look variant: shading + outline + anti-aliasing (spec §6.1). Struct defaults are the neutral reference (lit, no outline); Default() is the shipped look. */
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

	/** The shipped look (D16, spec §6.1): toon shading A + inverted-hull outline + TSR. */
	static FLookVariant Default()
	{
		FLookVariant V;
		V.Shading = ECharacterShading::ToonMaterial;
		V.Outline = ECharacterOutline::InvertedHull;
		V.AntiAliasing = ELookAntiAliasing::TSR;
		return V;
	}
};

/** What the toon materials tint as the hover highlight (spec §8.2a): up to ToonMaterials::HighlightSegments capsules in world space. */
struct FCreatorHighlight
{
	/** xyz = start point, w = radius (cm). */
	FVector4 A[ToonMaterials::HighlightSegments];
	/** xyz = end point. */
	FVector4 B[ToonMaterials::HighlightSegments];
	int32 NumSegments = 0;
	/** Only materials with this ColorGroup are tinted; -1 = all. */
	int32 ColorGroup = -1;

	bool operator==(const FCreatorHighlight& Other) const
	{
		if (NumSegments != Other.NumSegments || ColorGroup != Other.ColorGroup)
		{
			return false;
		}
		for (int32 I = 0; I < NumSegments; ++I)
		{
			if (!A[I].Equals(Other.A[I], 0.01f) || !B[I].Equals(Other.B[I], 0.01f))
			{
				return false;
			}
		}
		return true;
	}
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
 * Applies the creator's look (D16: toon A + inverted hull + TSR, FLookVariant::Default(), spec §6.1) and
 * switches variants at runtime. The other variants (lit, B post-process cel shading, post-process outline,
 * TAA / FXAA / MSAA) are DEVELOPMENT tools behind the `ad.Look.*` console commands for comparisons and
 * regression checks. They are not player options and there is no UI for them.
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

	/**
	 * Hover highlight of a body region (FR-010): writes the capsules into MPC_Toon; the toon materials tint the
	 * surface inside them. No pass, no extra draw, costs a few ALU per character pixel only while it is on.
	 */
	void SetHighlight(const FCreatorHighlight& Highlight);
	void ClearHighlight();
	bool IsHighlightActive() const { return bHighlightActive; }

	/** After a variant switch put other materials on the registered components (characters re-write their region colors). */
	FSimpleMulticastDelegate OnMaterialsChanged;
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

	FLookVariant Variant = FLookVariant::Default();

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
	bool bHighlightActive = false;
	FCreatorHighlight CurrentHighlight;
};
