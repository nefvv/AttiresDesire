#include "ItemDefinitionValidator.h"

#include "ItemDefinition.h"
#include "ItemValidation.h"
#include "Misc/DataValidation.h"

#define LOCTEXT_NAMESPACE "ItemDefinitionValidator"

bool UItemDefinitionValidator::CanValidateAsset_Implementation(const FAssetData& InAssetData, UObject* InObject, FDataValidationContext& InContext) const
{
	return InObject && InObject->IsA<UItemDefinition>() && InAssetData.PackageName.ToString().StartsWith(TEXT("/Game/AttiresDesire/"));
}

EDataValidationResult UItemDefinitionValidator::ValidateLoadedAsset_Implementation(const FAssetData& InAssetData, UObject* InAsset, FDataValidationContext& Context)
{
	UItemDefinition* Item = CastChecked<UItemDefinition>(InAsset);
	bool bFailed = false;
	for (const FItemProblem& Problem : ItemValidation::ValidateDefinition(*Item, ItemValidation::LoadAllDefinitions()))
	{
		if (Problem.bWarning)
		{
			AssetWarning(InAsset, FText::Format(LOCTEXT("ItemWarning", "Item rule: {0}"), FText::FromString(Problem.Text)));
		}
		else
		{
			bFailed = true;
			AssetFails(InAsset, FText::Format(LOCTEXT("ItemProblem", "Item rule (spec §10.4): {0}"), FText::FromString(Problem.Text)));
		}
	}
	if (bFailed)
	{
		return EDataValidationResult::Invalid;
	}
	AssetPasses(InAsset);
	return EDataValidationResult::Valid;
}

#undef LOCTEXT_NAMESPACE
