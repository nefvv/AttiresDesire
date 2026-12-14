#pragma once

#include "CoreMinimal.h"
#include "ItemDefinition.h"

/**
 * License rules of spec §10.1/§10.3 (FR-133) on a flat key/value record. Until UItemDefinition
 * exists, assets without an item (e.g. the base body) carry the record as package metadata tags
 * with these keys (written by the Scripts/Editor import scripts).
 */
namespace AssetLicense
{
	inline const TCHAR* SourceKey = TEXT("AD.License.Source");          // Own, MakeHuman, OpenSource, AIGenerated, Commissioned, Bought
	inline const TCHAR* AuthorKey = TEXT("AD.License.Author");
	inline const TCHAR* SpdxKey = TEXT("AD.License.Spdx");
	inline const TCHAR* AttributionKey = TEXT("AD.License.Attribution");
	inline const TCHAR* OriginUrlKey = TEXT("AD.License.OriginUrl");
	inline const TCHAR* GeneratorKey = TEXT("AD.License.Generator");
	inline const TCHAR* TermsRefKey = TEXT("AD.License.TermsRef");
	inline const TCHAR* ApprovedShareAlikeKey = TEXT("AD.License.ApprovedShareAlike");

	/** All keys, in the order of FAssetLicense. */
	ADEDITOR_API TArray<const TCHAR*> AllKeys();

	/** The record of an item's FAssetLicense in the flat key/value form Check() reads. */
	ADEDITOR_API TMap<FString, FString> ToRecord(const FAssetLicense& License);

	/** Returns human-readable problems; empty means the record is complete. */
	ADEDITOR_API TArray<FString> Check(const TMap<FString, FString>& Record);
}
