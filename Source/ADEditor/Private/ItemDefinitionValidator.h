#pragma once

#include "CoreMinimal.h"
#include "EditorValidatorBase.h"
#include "ItemDefinitionValidator.generated.h"

/**
 * Item rules of spec §10.4 on every UItemDefinition under /Game/AttiresDesire/: naming, fields, budgets
 * (triangles, sections, bones, textures, LODs), skeleton / morphs, hidden regions, duplicate or deleted ids,
 * fallbacks and replacements. License records are UAssetLicenseValidator's job. Runs on save and in Scripts/validate.ps1.
 */
UCLASS()
class UItemDefinitionValidator : public UEditorValidatorBase
{
	GENERATED_BODY()

protected:
	virtual bool CanValidateAsset_Implementation(const FAssetData& InAssetData, UObject* InObject, FDataValidationContext& InContext) const override;
	virtual EDataValidationResult ValidateLoadedAsset_Implementation(const FAssetData& InAssetData, UObject* InAsset, FDataValidationContext& Context) override;
};
