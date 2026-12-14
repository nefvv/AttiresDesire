#include "ItemImportLibrary.h"

#include "CharacterApply.h"

#include "AssetLicenseRules.h"
#include "Engine/SkeletalMesh.h"
#include "ItemValidation.h"
#include "Misc/Paths.h"

TArray<FString> UItemImportLibrary::CheckLicense(const FAssetLicense& License)
{
	TArray<FString> Problems = AssetLicense::Check(AssetLicense::ToRecord(License));
	if (!License.TermsRef.IsEmpty() && !FPaths::FileExists(FPaths::ProjectDir() / License.TermsRef))
	{
		Problems.Add(FString::Printf(TEXT("TermsRef '%s' does not exist (expected a file in ArtSource/licenses/)"), *License.TermsRef));
	}
	return Problems;
}

bool UItemImportLibrary::RefreshStats(UItemDefinition* Item)
{
	USkeletalMesh* Mesh = Item && !Item->Mesh.IsNull() ? Item->Mesh.LoadSynchronous() : nullptr;
	if (!Mesh)
	{
		return false;
	}
	Item->Stats = ItemValidation::MeasureMesh(*Mesh);
	Item->MarkPackageDirty();
	return true;
}

TArray<FString> UItemImportLibrary::CheckItem(UItemDefinition* Item)
{
	TArray<FString> Out;
	if (!Item)
	{
		return Out;
	}
	for (const FItemProblem& Problem : ItemValidation::ValidateDefinition(*Item, ItemValidation::LoadAllDefinitions()))
	{
		Out.Add(Problem.bWarning ? TEXT("warning: ") + Problem.Text : Problem.Text);
	}
	return Out;
}

bool UItemImportLibrary::AddToLedger(FName ItemId)
{
	return ItemRules::AddToLedger(ItemId);
}

int32 UItemImportLibrary::ColorGroupForItem(EItemSlot Slot, EAccessorySlot AccessorySlot)
{
	return CharacterColors::GroupForSlot(Slot, AccessorySlot);
}

int32 UItemImportLibrary::ColorGroupForBodyPart(const FString& Part)
{
	if (Part == TEXT("skin")) { return CharacterColors::Skin; }
	if (Part == TEXT("eyes")) { return CharacterColors::Eyes; }
	if (Part == TEXT("brows")) { return CharacterColors::Brows; }
	return -1;
}
