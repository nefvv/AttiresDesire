#pragma once

#include "CoreMinimal.h"
#include "CharacterAssembler.h"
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

	/** Puts ItemId on Slot (NAME_None empties it) through the assembler; Done gets the measured latency. */
	void SetItem(EItemSlot Slot, FName ItemId, FOnItemSwapped Done = FOnItemSwapped());

	/** Re-creates the assembler with another backend and puts the current items on again. */
	void SetAssemblyBackend(ECharacterAssemblyBackend NewBackend);

	ECharacterAssemblyBackend GetAssemblyBackend() const { return AssemblyBackend; }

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

private:
	void ApplyBodySliders();
	/** Applies one slider to the body and, for morph sliders, to the item components. False if the body lacks it. */
	bool ApplyBodySlider(const FBodySliderRow& Row, float V);
	void CreateAssembler(const TMap<EItemSlot, FName>& InitialItems);
	/** Registers the current mesh components with the look subsystem (after play start and every mesh change). */
	void RefreshLook();
	void RunBenchStep(TSharedRef<FItemBenchState> State);

	UPROPERTY(Transient)
	TObjectPtr<UCharacterAssembler> Assembler;

	/** The body mesh set on the actor (the assembler may replace the component's mesh). */
	UPROPERTY(Transient)
	TObjectPtr<USkeletalMesh> BaseBodyMesh;
};
