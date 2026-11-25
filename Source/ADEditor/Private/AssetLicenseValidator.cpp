#include "AssetLicenseValidator.h"

#include "AssetLicenseRules.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture.h"
#include "ItemDefinition.h"
#include "Misc/DataValidation.h"
#include "UObject/MetaData.h"
#include "UObject/Package.h"

#define LOCTEXT_NAMESPACE "AssetLicenseValidator"

TMap<FString, FString> UAssetLicenseValidator::ReadRecord(const UObject* Asset)
{
	TMap<FString, FString> Record;
	if (const UItemDefinition* Item = Cast<UItemDefinition>(Asset))
	{
		const FAssetLicense& License = Item->License;
		Record.Add(AssetLicense::SourceKey, StaticEnum<EAssetSource>()->GetNameStringByValue(static_cast<int64>(License.Source)));
		Record.Add(AssetLicense::AuthorKey, License.Author);
		Record.Add(AssetLicense::SpdxKey, License.Spdx);
		Record.Add(AssetLicense::AttributionKey, License.Attribution);
		Record.Add(AssetLicense::OriginUrlKey, License.OriginUrl);
		Record.Add(AssetLicense::GeneratorKey, License.Generator);
		Record.Add(AssetLicense::TermsRefKey, License.TermsRef);
		Record.Add(AssetLicense::ApprovedShareAlikeKey, License.bApprovedShareAlike ? TEXT("true") : TEXT("false"));
		return Record;
	}
	UPackage* Package = Asset ? Asset->GetPackage() : nullptr;
	if (!Package)
	{
		return Record;
	}
	FMetaData& MetaData = Package->GetMetaData();
	for (const TCHAR* Key : AssetLicense::AllKeys())
	{
		if (MetaData.HasValue(Asset, Key))
		{
			Record.Add(Key, MetaData.GetValue(Asset, Key));
		}
	}
	return Record;
}

bool UAssetLicenseValidator::CanValidateAsset_Implementation(const FAssetData& InAssetData, UObject* InObject, FDataValidationContext& InContext) const
{
	if (!InObject || !InAssetData.PackageName.ToString().StartsWith(TEXT("/Game/AttiresDesire/")))
	{
		return false;
	}
	return InObject->IsA<USkeletalMesh>() || InObject->IsA<UStaticMesh>() || InObject->IsA<UTexture>() || InObject->IsA<UItemDefinition>();
}

EDataValidationResult UAssetLicenseValidator::ValidateLoadedAsset_Implementation(const FAssetData& InAssetData, UObject* InAsset, FDataValidationContext& Context)
{
	const TArray<FString> Problems = AssetLicense::Check(ReadRecord(InAsset));
	if (Problems.IsEmpty())
	{
		AssetPasses(InAsset);
		return EDataValidationResult::Valid;
	}
	for (const FString& Problem : Problems)
	{
		AssetFails(InAsset, FText::Format(LOCTEXT("LicenseProblem", "License record (FR-133): {0}"), FText::FromString(Problem)));
	}
	return EDataValidationResult::Invalid;
}

#undef LOCTEXT_NAMESPACE
