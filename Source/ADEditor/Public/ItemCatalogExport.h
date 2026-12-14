#pragma once

#include "CoreMinimal.h"
#include "ItemCatalog.h"

/**
 * ItemCatalog.json and Credits.json (spec §5.4, FR-134, FR-135). Deterministic (fixed key order, items sorted by
 * slot then id, no timestamps) so files can be diffed and hashed.
 *
 * ItemCatalog.json (format 1):
 *   { "format": 1, "catalogVersion": "2026.12.14-1",
 *     "slots": { "hair": { "required": true, "fallback": "hair_short_01" }, ... },   // every slot, fallback null when none
 *     "items": [ { "id", "slot", "accessorySlot" (null unless accessory), "bases": [...], "colorRegionCount", "colorRegions": [{ "name", "default": "#RRGGBB" }],
 *                  "retired", "replacedBy" (null), "fallback", "tags": [...], "triangles" } ],
 *     "retired": { "<retired id>": "<replacedBy or null>" } }
 * Slot names are the CharacterData / Mutable names (ItemSlots::ParameterName). The backend validates CharacterData with the same rules as FItemCatalog::Validate.
 *
 * Credits.json (format 1):
 *   { "format": 1, "catalogVersion", "entries": [ { "itemId", "slot", "source", "author", "license" (SPDX), "attribution", "originUrl", "attributionRequired" } ] }
 */
namespace ItemCatalogExport
{
	constexpr int32 FormatVersion = 1;

	ADEDITOR_API FString CatalogJson(const FItemCatalog& Catalog);
	ADEDITOR_API FString CreditsJson(const FItemCatalog& Catalog);

	/** CC-BY family licenses and anything with an attribution text must be credited (FR-134). */
	ADEDITOR_API bool IsAttributionRequired(const FAssetLicense& License);

	/** Default output folder: <Project>/Build/Catalog. */
	ADEDITOR_API FString DefaultOutputDir();
}
