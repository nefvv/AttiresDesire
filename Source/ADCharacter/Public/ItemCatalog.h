#pragma once

#include "CoreMinimal.h"
#include "CharacterData.h"
#include "CharacterDataJson.h"
#include "ItemDefinition.h"
#include "UObject/Object.h"
#include "ItemCatalog.generated.h"

struct FStreamableHandle;

/** Plain-data view of a UItemDefinition: what the catalog, the export and server-side validation need. No UObjects, so logic and tests don't need assets. */
struct ADCHARACTER_API FCatalogItem
{
	FName Id;
	EItemSlot Slot = EItemSlot::Top;
	EAccessorySlot AccessorySlot = EAccessorySlot::None;
	TArray<FName> Bases;
	TArray<FColorRegion> ColorRegions;
	TArray<FName> Tags;
	bool bRetired = false;
	FName ReplacedBy;
	bool bSlotFallback = false;
	FAssetLicense License;
	FItemStats Stats;

	static FCatalogItem FromDefinition(const UItemDefinition& Definition);

	bool FitsBase(FName Base) const { return Bases.Contains(Base); }
};

enum class EItemResolution : uint8
{
	/** The id exists, fits slot and base and is not retired. */
	Found,
	/** The id was retired; its (chain of) ReplacedBy item is used. */
	Replaced,
	/** Unknown, wrong slot / base, or retired without a usable replacement: the slot's fallback item is used. */
	Fallback,
	/** As Fallback, but the slot has no fallback item: the slot stays empty. */
	Empty
};

struct ADCHARACTER_API FResolvedItem
{
	const FCatalogItem* Item = nullptr;
	EItemResolution Resolution = EItemResolution::Empty;
};

/**
 * The item catalog as data (spec §5.4, §4.1, §4.1a, NFR-031, NFR-061): lookup by id and slot, retired and
 * fallback resolution, and validation of CharacterData against it (the rules JSON schema and
 * FCharacterDataJson::Validate can't express). Built from UItemDefinitions (UItemCatalog) or from plain
 * FCatalogItems (tests, tools). The server implements the same rules from the exported ItemCatalog.json.
 */
class ADCHARACTER_API FItemCatalog
{
public:
	/** `catalogVersion` of this catalog (CharacterData.catalogVersion of characters made with it). */
	FString Version;

	/** Adds the item. Returns false (and adds nothing) when the id is already in the catalog: ids are never reused (NFR-031). */
	bool Add(const FCatalogItem& Item);

	/** Pointers stay valid until the next Add. */
	const FCatalogItem* Find(FName Id) const;
	const TArray<FCatalogItem>& GetItems() const { return Items; }

	/** Items of a slot (accessory slot None = all accessory slots), sorted by id. Retired items only on request. */
	TArray<const FCatalogItem*> ItemsInSlot(EItemSlot Slot, bool bIncludeRetired = false) const;

	/** The slot's fallback item for a base (NAME_None = any base), or null when the slot has none (it then falls back to empty). */
	const FCatalogItem* GetFallback(EItemSlot Slot, FName Base = NAME_None) const;

	/** Follows retired -> ReplacedBy (loop safe), then the slot fallback (spec §4.1a). Id may be unknown. */
	FResolvedItem Resolve(EItemSlot Slot, FName Id, FName Base) const;

	/**
	 * Server-side rules of spec §4.1 that need the catalog: every id exists (unknown_item), belongs to its slot
	 * (wrong_slot) and fits `base` (incompatible_base); `colors` has one entry per color region (wrong_color_count);
	 * at most one accessory per accessory slot (too_many). Retired items are valid (they load as their replacement).
	 * Run FCharacterDataJson::Validate first for formats and ranges.
	 */
	bool Validate(const FCharacterData& Data, TArray<FCharacterDataError>& OutErrors) const;

	/**
	 * Loading rule of spec §4.1a: replaces ids that are unknown, retired or don't fit with the replacement / slot
	 * fallback (or empties the slot), fits `colors` to the item's color regions (missing ones get the region default),
	 * and drops duplicates this creates. Returns the number of changed ids. Notes gets one line per change.
	 */
	int32 ApplyFallbacks(FCharacterData& Data, TArray<FString>* OutNotes = nullptr) const;

	/** [AttiresDesire.Catalog] Version in DefaultGame.ini (bumped by hand when the catalog changes, format of CharacterData.catalogVersion). */
	static FString ConfiguredVersion();

private:
	TArray<FCatalogItem> Items;
	TMap<FName, int32> Index;
};

DECLARE_DELEGATE_OneParam(FOnItemCatalogLoaded, bool /*bSuccess*/);

/**
 * Loads all item definitions through the Asset Manager (primary asset type `Item`, async, no sync loads at
 * runtime) and builds the FItemCatalog. Item meshes stay soft references, they load on demand.
 */
UCLASS()
class ADCHARACTER_API UItemCatalog : public UObject
{
	GENERATED_BODY()

public:
	/** Asset Manager loads every `Item` primary asset (including retired ones). Done fires on the game thread; if the catalog is already loaded or loading it re-fires once the load finished. */
	void LoadAsync(FOnItemCatalogLoaded Done);

	/** Builds the catalog from definitions that are already loaded (editor tools, tests). */
	void SetDefinitions(const TArray<UItemDefinition*>& InDefinitions);

	bool IsLoaded() const { return bLoaded; }
	const FItemCatalog& GetData() const { return Data; }
	const UItemDefinition* FindDefinition(FName ItemId) const;

private:
	void OnLoaded();
	void Rebuild();

	UPROPERTY()
	TArray<TObjectPtr<UItemDefinition>> Definitions;

	FItemCatalog Data;
	TSharedPtr<FStreamableHandle> Handle;
	TArray<FOnItemCatalogLoaded> Waiting;
	bool bLoaded = false;
	bool bLoading = false;
};
