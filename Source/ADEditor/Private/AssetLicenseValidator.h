#pragma once

#include "CoreMinimal.h"
#include "EditorValidatorBase.h"
#include "AssetLicenseValidator.generated.h"

/**
 * Fails meshes, textures and item definitions under /Game/AttiresDesire/ whose license record is
 * missing or incomplete (FR-133, spec §10.4). Meshes and textures carry it as package metadata
 * AD.License.*, items (UItemDefinition) in their License field. Runs on save and in
 * Scripts/validate.ps1.
 */
UCLASS()
class UAssetLicenseValidator : public UEditorValidatorBase
{
	GENERATED_BODY()

public:
	/** Reads the license record of Asset: an item's License field, otherwise the AD.License.* tags of its package. */
	static TMap<FString, FString> ReadRecord(const UObject* Asset);

protected:
	virtual bool CanValidateAsset_Implementation(const FAssetData& InAssetData, UObject* InObject, FDataValidationContext& InContext) const override;
	virtual EDataValidationResult ValidateLoadedAsset_Implementation(const FAssetData& InAssetData, UObject* InAsset, FDataValidationContext& Context) override;
};
