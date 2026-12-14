#pragma once

#include "CoreMinimal.h"
#include "ItemCatalog.h"
#include "ItemDefinition.h"

/** One finding of the item validators. Errors fail validation, warnings are reported only. */
struct ADEDITOR_API FItemProblem
{
	FName ItemId;
	FString Text;
	bool bWarning = false;
};

/** An asset that lives in an item's folder: its name and its class name ("SkeletalMesh", "MaterialInstanceConstant", "Texture2D", "ItemDefinition", ...). */
struct ADEDITOR_API FNamedAsset
{
	FString Name;
	FString ClassName;
};

/**
 * Pure item rules of spec §10.4 / art style guide §4 on plain data, so each rule is unit tested without assets.
 * The asset side (loading the mesh, measuring it) is ItemValidation.
 */
namespace ItemRules
{
	/** `<name>_<nn>`: lower case parts joined by '_', ending in a two-digit number; slots with a prefix (top_, hair_, ...) must use it. */
	ADEDITOR_API TArray<FString> CheckIdNaming(FName Id, EItemSlot Slot);

	/** Expected skeletal mesh name of an item: top_tank_01 -> SK_Top_Tank01 (art style guide §4). */
	ADEDITOR_API FString ExpectedMeshName(FName Id);

	/** Folder `/Game/AttiresDesire/Items/<Slot>/<ItemId>`, DA_<ItemId>, SK_/MI_/T_ names of the assets in the folder. */
	ADEDITOR_API TArray<FString> CheckAssetNaming(const FCatalogItem& Item, const FString& PackagePath, const TArray<FNamedAsset>& AssetsInFolder);

	/** Slot / accessory slot consistency, bases, 1-3 color regions with unique names, retired / replacement fields, id naming. */
	ADEDITOR_API TArray<FString> CheckFields(const FCatalogItem& Item);

	/** Triangles, sections, bones, textures, LOD count of a measured mesh against the slot budget (spec §7.4). Pass bHasMesh = false when the item has no mesh. */
	ADEDITOR_API TArray<FString> CheckBudget(EItemSlot Slot, bool bHasMesh, const FItemStats& Measured);

	/**
	 * Catalog-wide rules: ids defined twice, ledger ids missing (deleted ids, NFR-031; reported with ItemId NAME_None),
	 * ids not yet in the ledger (warning), ReplacedBy targets (exist, same slot, no loop, only on retired items),
	 * at most one fallback per slot, a fallback is not retired, required slots that have items have a fallback.
	 */
	ADEDITOR_API TArray<FItemProblem> CheckCatalog(const TArray<FCatalogItem>& Items, const TSet<FName>& Ledger);

	/** Schema/item-ids.json: every ItemId ever released, append-only ({"ids": [...]}). */
	ADEDITOR_API FString LedgerPath();
	ADEDITOR_API TSet<FName> LoadLedger();
	/** Adds the id to the ledger file (sorted, idempotent). Returns false when the file could not be written. */
	ADEDITOR_API bool AddToLedger(FName Id);

	/** body_a -> BodyA: folder / asset stem of a base body (Content/AttiresDesire/Characters/Base/<BodyA>/SK_<BodyA>). */
	ADEDITOR_API FString BaseStem(FName Base);
}
