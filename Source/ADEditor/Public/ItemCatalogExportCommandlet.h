#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "ItemCatalogExportCommandlet.generated.h"

/**
 * UnrealEditor-Cmd.exe <uproject> -run=ItemCatalogExport [-Out=<dir>]
 * Writes ItemCatalog.json and Credits.json (default <Project>/Build/Catalog). Fails (exit 1) when the catalog
 * violates a catalog-wide rule (duplicate / deleted ids, bad replacements, missing fallbacks) or when no catalog version is configured.
 */
UCLASS()
class ADEDITOR_API UItemCatalogExportCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UItemCatalogExportCommandlet();
	virtual int32 Main(const FString& Params) override;
};
