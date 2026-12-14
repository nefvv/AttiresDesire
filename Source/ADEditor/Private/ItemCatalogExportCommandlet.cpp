#include "ItemCatalogExportCommandlet.h"

#include "ADEditorLog.h"
#include "HAL/FileManager.h"
#include "ItemCatalog.h"
#include "ItemCatalogExport.h"
#include "ItemValidation.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"

UItemCatalogExportCommandlet::UItemCatalogExportCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UItemCatalogExportCommandlet::Main(const FString& Params)
{
	FString OutDir = ItemCatalogExport::DefaultOutputDir();
	FParse::Value(*Params, TEXT("Out="), OutDir);

	const TArray<UItemDefinition*> Definitions = ItemValidation::LoadAllDefinitions();
	bool bFailed = false;
	for (const FItemProblem& Problem : ItemValidation::ValidateCatalog(Definitions))
	{
		if (Problem.bWarning)
		{
			UE_LOG(LogADEditor, Warning, TEXT("ItemCatalogExport: %s: %s"), *Problem.ItemId.ToString(), *Problem.Text);
		}
		else
		{
			UE_LOG(LogADEditor, Error, TEXT("ItemCatalogExport: %s: %s"), *Problem.ItemId.ToString(), *Problem.Text);
			bFailed = true;
		}
	}

	FItemCatalog Catalog;
	Catalog.Version = FItemCatalog::ConfiguredVersion();
	if (Catalog.Version.IsEmpty())
	{
		UE_LOG(LogADEditor, Error, TEXT("ItemCatalogExport: no [AttiresDesire.Catalog] Version in DefaultGame.ini."));
		bFailed = true;
	}
	for (const UItemDefinition* Definition : Definitions)
	{
		Catalog.Add(FCatalogItem::FromDefinition(*Definition));
	}
	if (bFailed)
	{
		return 1;
	}

	IFileManager::Get().MakeDirectory(*OutDir, true);
	const FString CatalogPath = OutDir / TEXT("ItemCatalog.json");
	const FString CreditsPath = OutDir / TEXT("Credits.json");
	if (!FFileHelper::SaveStringToFile(ItemCatalogExport::CatalogJson(Catalog), *CatalogPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)
		|| !FFileHelper::SaveStringToFile(ItemCatalogExport::CreditsJson(Catalog), *CreditsPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
	{
		UE_LOG(LogADEditor, Error, TEXT("ItemCatalogExport: could not write to %s"), *OutDir);
		return 1;
	}
	UE_LOG(LogADEditor, Display, TEXT("ItemCatalogExport: %d items, version %s -> %s, %s"), Catalog.GetItems().Num(), *Catalog.Version, *CatalogPath, *CreditsPath);
	return 0;
}
