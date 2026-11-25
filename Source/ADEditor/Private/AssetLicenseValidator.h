#pragma once

#include "CoreMinimal.h"
#include "EditorValidatorBase.h"
#include "AssetLicenseValidator.generated.h"

/**
 * Fails meshes and textures under /Game/AttiresDesire/ whose license record (package metadata
 * AD.License.*) is missing or incomplete (FR-133, spec §10.4). Runs on save and in
 * Scripts/validate.ps1.
 */
UCLASS()
class UAssetLicenseValidator : public UEditorValidatorBase
{
	GENERATED_BODY()

public:
	/** Reads the AD.License.* tags of Asset's package. */
	static TMap<FString, FString> ReadRecord(const UObject* Asset);

protected:
	virtual bool CanValidateAsset_Implementation(const FAssetData& InAssetData, UObject* InObject, FDataValidationContext& InContext) const override;
	virtual EDataValidationResult ValidateLoadedAsset_Implementation(const FAssetData& InAssetData, UObject* InAsset, FDataValidationContext& Context) override;
};
