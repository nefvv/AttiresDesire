#pragma once

#include "CoreMinimal.h"
#include "CharacterData.h"
#include "ItemDefinition.h"

class FItemCatalog;
struct FCatalogItem;
class USkeletalMeshComponent;

/**
 * Pieces of the "CharacterData -> character" apply path (spec §5.1, §5.3, FR-020-FR-023, FR-025, FR-030):
 * the diff that decides what to do, the color table (sRGB -> linear, regions per material group) and
 * writing it into the material parameters. ACreatorCharacter (ADGame) drives them.
 */

/** Material parameters and group ids of the color regions (spec §5, art style guide §2). */
namespace CharacterColors
{
	/** Scalar on every character material instance: which part of CharacterData colors this material (0 = none). */
	inline const TCHAR* GroupParameter = TEXT("ColorGroup");
	/** Scalar 0/1: 1 when RegionMask is a real mask. Without a mask the whole surface is region 0. */
	inline const TCHAR* HasMaskParameter = TEXT("HasRegionMask");
	/** Texture, linear: R = region 0, G = region 1, B = region 2 (art style guide §2). */
	inline const TCHAR* MaskParameter = TEXT("RegionMask");
	/** Vector parameters Region0Color..Region2Color: linear rgb, alpha 1 = set (alpha 0 = the material's own Color). */
	inline const TCHAR* RegionColorParameters[] = { TEXT("Region0Color"), TEXT("Region1Color"), TEXT("Region2Color") };
	constexpr int32 MaxRegions = 3;

	/** Group ids. Skin: tone. Eyes: iris left (region 0), iris right (region 1). Brows: color. Hair: color, highlight. */
	constexpr int32 Skin = 1;
	constexpr int32 Eyes = 2;
	constexpr int32 Brows = 3;
	constexpr int32 Hair = 4;
	constexpr int32 ItemBase = 16;       // + EItemSlot of an outfit slot
	constexpr int32 AccessoryBase = 64;  // + EAccessorySlot

	/** Group of the items of a slot (hair -> Hair, eyes -> Eyes, brows -> Brows, accessories by accessory slot). Mirrored by Scripts/Editor/setup_region_materials.py; a test checks every item material. */
	ADCHARACTER_API int32 GroupForSlot(EItemSlot Slot, EAccessorySlot AccessorySlot = EAccessorySlot::None);

	/** "#RRGGBB" (sRGB) -> linear. False (Out untouched) for anything else. */
	ADCHARACTER_API bool ParseSrgb(const FString& Hex, FLinearColor& Out);

	/** Region colors of one group (linear). */
	struct FRegionColors
	{
		FLinearColor Colors[MaxRegions] = { FLinearColor::White, FLinearColor::White, FLinearColor::White };
		int32 Num = 0;
		bool operator==(const FRegionColors& Other) const;
	};

	using FColorTable = TMap<int32, FRegionColors>;

	/** All colors of Data per group. Accessory groups need the catalog (accessory slot of an item); without it accessories are left out. */
	ADCHARACTER_API FColorTable BuildTable(const FCharacterData& Data, const FItemCatalog* Catalog);

	/**
	 * Sets the region colors on the materials of Components whose ColorGroup is in Table. Materials that
	 * aren't dynamic instances become one (only the case without toon look / Mutable). Returns the number
	 * of materials written. Only material parameters change: no mesh, no rebuild.
	 */
	ADCHARACTER_API int32 Apply(const TArray<USkeletalMeshComponent*>& Components, const FColorTable& Table);
}

/** What differs between two characters, and so what the apply path has to do (spec §5.3). */
struct ADCHARACTER_API FCharacterDiff
{
	/** Body sliders whose value changed (missing = 0.5): morph weights / bone scales only. */
	TArray<FString> Sliders;
	/** Item slots whose id changed (new id, empty = off): the only changes that rebuild Mutable. Accessories are not included. */
	TArray<TPair<EItemSlot, FString>> Items;
	/** Any color changed (skin, iris, brows, hair, item regions): material parameters only. */
	bool bColors = false;
	/** Anything else (base, catalog version, face sliders, face details, make-up, accessories): kept in the data, not rendered yet. */
	bool bOther = false;

	bool IsEmpty() const { return Sliders.IsEmpty() && Items.IsEmpty() && !bColors && !bOther; }
	bool NeedsRebuild() const { return !Items.IsEmpty(); }
};

/** Outcome of ACreatorCharacter::ApplyCharacterData. */
struct ADCHARACTER_API FCharacterApplyResult
{
	FCharacterDiff Diff;
	/** Item swaps handed to the assembler (each may rebuild Mutable; they merge into one update when requested together). */
	int32 ItemSwaps = 0;
	/** Item changes the assembler can't show (slot without items yet): stored, not rendered. */
	int32 ItemsNotRendered = 0;
	/** Materials whose color parameters were written. */
	int32 MaterialsColored = 0;
	/** One line per id the catalog substituted (spec §4.1a). */
	TArray<FString> FallbackNotes;
	/** Game thread time of sliders + colors (the same-frame part), ms. */
	double ImmediateMs = 0.0;
	/** Request until the last item swap was visible, ms (0 without swaps). */
	double TotalMs = 0.0;
	bool bSuccess = true;
};

DECLARE_DELEGATE_OneParam(FOnCharacterApplied, const FCharacterApplyResult& /*Result*/);

namespace CharacterApply
{
	/** (slot, id) of every single-item slot of the data: hair, eyes, brows, mouth, pose and the outfit slots. */
	ADCHARACTER_API TArray<TPair<EItemSlot, FString>> ItemsOf(const FCharacterData& Data);

	/** Sets the id of a single-item slot (clears the colors of an outfit slot). False for slots that aren't single-item slots of CharacterData. */
	ADCHARACTER_API bool SetItemId(FCharacterData& Data, EItemSlot Slot, const FString& Id);

	/** Id of a single-item slot (empty when not set or no such slot). */
	ADCHARACTER_API FString GetItemId(const FCharacterData& Data, EItemSlot Slot);

	/** Colors of an outfit slot's item, or null for slots without per-region colors. */
	ADCHARACTER_API TArray<FString>* ItemColors(FCharacterData& Data, EItemSlot Slot);

	/** Region default colors of an item as "#RRGGBB". */
	ADCHARACTER_API TArray<FString> DefaultColors(const FCatalogItem& Item);

	/** From -> To. Body sliders compare with 0.5 for missing keys (CharacterData semantics). Both sides should already be resolved through FItemCatalog::ApplyFallbacks. */
	ADCHARACTER_API FCharacterDiff Diff(const FCharacterData& From, const FCharacterData& To);
}
