#pragma once

#include "CoreMinimal.h"
#include "CharacterApply.h"
#include "CharacterAssembler.h"
#include "BodyRegions.h"
#include "CharacterData.h"
#include "ItemCatalog.h"
#include "GameFramework/Actor.h"
#include "CreatorCharacter.generated.h"

class ACreatorCharacter;
class UDataTable;
class UItemDefinition;
class UToonLookSettings;
struct FBodySliderRow;
struct FItemBenchState;

/** Result of ACreatorCharacter::RunItemBench. */
struct FItemBenchResult
{
	/** Summary lines (also logged). */
	TArray<FString> Lines;
	/** Latencies in ms per key ("hair", "hair (cold)", "top", "top off", ...). */
	TMap<FString, TArray<double>> Samples;
	int32 Failures = 0;
};
class USkeletalMesh;
class USkeletalMeshComponent;

DECLARE_MULTICAST_DELEGATE_OneParam(FOnCreatorBodyChanged, ACreatorCharacter* /*Character*/);

/** Result of ACreatorCharacter::PickRegion. */
struct FCreatorPickResult
{
	/** The region under the ray; NAME_None if the ray hit nothing or a body part without region. */
	FName Region;
	/** Physics body (bone) that was hit. */
	FName Body;
	FVector Location = FVector::ZeroVector;
};

/**
 * The character shown on the creator stage. Body sliders come from DT_BodySliders and only change
 * morph weights or bone scales (spec §5.2/§5.3, D31); the body mesh runs UBodyAnimInstance for the
 * bone scales. Tagged as the camera rig's subject, which refits on OnBodyChanged.
 *
 * Items (M0, D17/D18): in play, a UCharacterAssembler puts items on the body, with the Mutable
 * CO_Character (default) or the leader-pose fallback. In the editor viewport only the base body shows.
 *
 * Debug control until the creator UI exists (M0), console:
 *   `ad.Body`, `ad.Body <slider> <0..1>`, `ad.Body reset`
 *   `ad.Item`, `ad.Item <slot> <itemId|none>`            list / swap items (logs the swap latency)
 *   `ad.Assembler [mutable|leaderpose]`                  show / switch the backend
 *   `ad.ItemBench [swaps]`                               swap latency statistics (spec §5.3)
 */
UCLASS()
class ADGAME_API ACreatorCharacter : public AActor
{
	GENERATED_BODY()

public:
	ACreatorCharacter();

	/** Sets a body slider (row name in BodySliders) to V in [0, 1]. Returns false for unknown sliders/morphs. */
	UFUNCTION(BlueprintCallable, Category = "Creator|Body")
	bool SetBodySlider(FName SliderId, float V);

	UFUNCTION(BlueprintPure, Category = "Creator|Body")
	float GetBodySlider(FName SliderId) const;

	/** Sets the body mesh and its slider table, then applies the current slider values. */
	void SetBody(USkeletalMesh* Mesh, UDataTable* Sliders);

	/** Sets every slider to its row default. */
	UFUNCTION(BlueprintCallable, Category = "Creator|Body")
	void ResetBodySliders();

	/** Slider ids in table order. */
	TArray<FName> GetBodySliderIds() const;

	/** The row of a body slider in DT_BodySliders (label, default value, driver); null if the table has no such row. */
	const FBodySliderRow* FindBodySliderRow(FName SliderId) const;

	USkeletalMeshComponent* GetBodyMesh() const { return Body; }

	/**
	 * World-space box of the body as currently shaped: the mesh's reference-pose bounds scaled by
	 * the skeleton root's slider scale (feet stay at the actor origin). Not inflated like the
	 * render bounds. Morph targets (weight, chest) are not included; they change the width by a
	 * few cm at most.
	 */
	FBox GetBodyBounds() const;

	/** Broadcast after any body slider changed the body's shape. */
	FOnCreatorBodyChanged OnBodyChanged;

	// --- click-to-edit regions (FR-010, FR-011, spec §8.2a) ---

	/** DT_BodyRegions: the table set on the actor, else the default table, loaded asynchronously at BeginPlay. Null until loaded. */
	const UDataTable* GetBodyRegions() const { return BodyRegions; }

	/** Uses Table (row struct FBodyRegionRow) as the region table (tests, before or after play start). */
	void SetBodyRegions(UDataTable* Table);

	/** Region ids in table order (the gamepad cycling order). */
	TArray<FName> GetRegionIds() const;

	const FBodyRegionRow* FindRegion(FName RegionId) const;

	/** Region that owns an item slot (hair -> "hair" ...), NAME_None if none. */
	FName GetRegionForSlot(EItemSlot Slot) const;

	/**
	 * Line trace on the CreatorPick channel against the body's physics asset: the region under the ray. False if nothing
	 * was hit; true with Region = NAME_None if a body without a region was hit. The trace only blocks on this character.
	 */
	bool PickRegion(const FVector& RayStart, const FVector& RayDirection, FCreatorPickResult& Out) const;

	/** Tints the region's highlight capsules (MPC_Toon) or switches the highlight off (NAME_None / unknown region). Follows the body when sliders change. */
	void SetHighlightedRegion(FName RegionId);

	FName GetHighlightedRegion() const { return HighlightedRegion; }

	/** Worn item in Slot, as far as the 3D view knows (assembler, else the stored data). */
	bool HasItemInSlot(EItemSlot Slot) const;

	/**
	 * Builds the character from Data (spec §5.1, §5.3): the catalog substitutes unknown / retired / misfit ids
	 * (§4.1a), the result is diffed against ReadCharacterData(), and only what changed is done: body sliders
	 * (morph weights / bone scales) and colors (material parameters) take effect in this call; item changes
	 * go to the assembler (the only Mutable rebuilds). Done fires when all item swaps are visible (at once
	 * without any). OnSwap, if bound, gets the result of the (last) requested swap.
	 */
	void ApplyCharacterData(const FCharacterData& Data, FOnCharacterApplied Done = FOnCharacterApplied(), FOnItemSwapped OnSwap = FOnItemSwapped());

	/** The current character as CharacterData: live sliders and worn items, the stored colors and everything the 3D view doesn't show yet. ApplyCharacterData(ReadCharacterData()) changes nothing. */
	FCharacterData ReadCharacterData() const;

	/** Loads / saves a CharacterData JSON file (dev tool, `ad.Char.Load` / `ad.Char.Save`; spec §4.3 paths). Load applies; errors come back in OutError. */
	bool LoadCharacterFile(const FString& Path, FString& OutError, FOnCharacterApplied Done = FOnCharacterApplied());
	bool SaveCharacterFile(const FString& Path, FString& OutError) const;

	/** The item catalog the apply path resolves against (built from the item list). */
	const FItemCatalog& GetCatalog() const;

	/** Writes the stored colors into the current materials (after any mesh or material change). Material parameters only; returns the number of materials written. */
	int32 ReapplyColors();

	/** Puts ItemId on Slot (NAME_None empties it) through ApplyCharacterData; Done gets the measured latency. */
	void SetItem(EItemSlot Slot, FName ItemId, FOnItemSwapped Done = FOnItemSwapped());

	/** Re-creates the assembler with another backend and puts the current items on again. */
	void SetAssemblyBackend(ECharacterAssemblyBackend NewBackend);

	ECharacterAssemblyBackend GetAssemblyBackend() const { return AssemblyBackend; }

	/** Toon look assets (set before BeginPlay; the stage map sets them on the placed actor). */
	void SetLookSettings(UToonLookSettings* Settings) { LookSettings = Settings; }

	/** Null outside play. */
	UCharacterAssembler* GetAssembler() const { return Assembler; }

	const TArray<TObjectPtr<UItemDefinition>>& GetItems() const { return Items; }

	/** Sets the Customizable Object and item list (before play; the stage map sets them on the placed actor). */
	void SetItemSetup(UObject* InCharacterObject, const TArray<UItemDefinition*>& InItems);

	/**
	 * Swaps items Swaps times, one after the other (each waits for the previous): alternates the hair
	 * styles, and puts the top on / off. Logs latency statistics per slot; Done gets the log lines.
	 */
	void RunItemBench(int32 Swaps, TFunction<void(const FItemBenchResult&)> Done = nullptr);

	virtual void OnConstruction(const FTransform& Transform) override;
#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;
#endif

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(VisibleAnywhere, Category = "Creator|Body")
	TObjectPtr<USkeletalMeshComponent> Body;

	/** DT_BodySliders (row struct FBodySliderRow). Set on the placed actor, loaded with the level. */
	UPROPERTY(EditAnywhere, Category = "Creator|Body", meta = (RequiredAssetDataTags = "RowStructure=/Script/ADCharacter.BodySliderRow"))
	TObjectPtr<UDataTable> BodySliders;

	/**
	 * Current slider values by slider id; sliders not listed use their row default. Editable on a
	 * placed actor to preview body shapes in the editor (applied in OnConstruction).
	 */
	UPROPERTY(EditInstanceOnly, Category = "Creator|Body")
	TMap<FName, float> BodySliderValues;

	/** CO_Character (Mutable Customizable Object). Loaded with the level. */
	UPROPERTY(EditAnywhere, Category = "Creator|Items", meta = (AllowedClasses = "/Script/CustomizableObject.CustomizableObject"))
	TObjectPtr<UObject> CharacterObject;

	/** Items the character can wear (M0 stand-in for the item catalog, M1). Loaded with the level; their meshes load on demand. */
	UPROPERTY(EditAnywhere, Category = "Creator|Items")
	TArray<TObjectPtr<UItemDefinition>> Items;

	UPROPERTY(EditAnywhere, Category = "Creator|Items")
	ECharacterAssemblyBackend AssemblyBackend = ECharacterAssemblyBackend::Mutable;

	/** Toon look variants (DA_ToonLook, spec §6.1). Loaded with the level; applied by UCreatorLookSubsystem in play. */
	UPROPERTY(EditAnywhere, Category = "Creator|Look")
	TObjectPtr<UToonLookSettings> LookSettings;

#if WITH_EDITORONLY_DATA
	/**
	 * Editor-only verification hook (M0): setting this on the PIE instance (Details panel or the
	 * Unreal MCP set_properties tool, which can't type into the console) runs it as a console command
	 * in this actor's world, e.g. "ad.Item hair hair_ponytail_01". Cleared after running.
	 */
	UPROPERTY(EditInstanceOnly, Transient, Category = "Creator|Debug")
	FString DebugConsoleCommand;
#endif

	/** Region table the character uses when none is set on the actor. */
	static const FSoftObjectPath DefaultBodyRegionsPath;

	/** DT_BodyRegions (row struct FBodyRegionRow). Optional on the actor; the default table is loaded at BeginPlay otherwise. */
	UPROPERTY(EditAnywhere, Category = "Creator|Regions", meta = (RequiredAssetDataTags = "RowStructure=/Script/ADGame.BodyRegionRow"))
	TObjectPtr<UDataTable> BodyRegions;

private:
	void ApplyBodySliders();
	/** Puts the base body's pick physics asset on the body component again (Mutable's generated meshes bring their own). */
	void ApplyPickPhysics();
	void UpdateHighlight();
	void OnRegionsLoaded();
	bool SetBodySliderInternal(FName SliderId, float V, bool bBroadcast);
	void SetStoredData(const FCharacterData& Data);
	void OnLookMaterialsChanged();
	/** Applies one slider to the body and, for morph sliders, to the item components. False if the body lacks it. */
	bool ApplyBodySlider(const FBodySliderRow& Row, float V);
	void CreateAssembler(const TMap<EItemSlot, FName>& InitialItems);
	/** Registers the current mesh components with the look subsystem (after play start and every mesh change). */
	void RefreshLook();
	void RunBenchStep(TSharedRef<FItemBenchState> State);

	UPROPERTY(Transient)
	TObjectPtr<UCharacterAssembler> Assembler;

	/** What the data says that isn't read back from the live character: colors, face, make-up, pose, accessories (resolved through the catalog). */
	FCharacterData StoredData;

	FName HighlightedRegion;
	FDelegateHandle HighlightBoneHandle;
	TSharedPtr<struct FStreamableHandle> RegionsHandle;

	/** Built lazily from Items; invalidated by SetItemSetup. */
	mutable FItemCatalog Catalog;
	mutable bool bCatalogBuilt = false;

	/** The body mesh set on the actor (the assembler may replace the component's mesh). */
	UPROPERTY(Transient)
	TObjectPtr<USkeletalMesh> BaseBodyMesh;
};
