#include "AssetRegistry/AssetRegistryModule.h"
#include "CharacterMaterials.h"
#include "Engine/SkeletalMesh.h"
#include "ItemDefinition.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

BEGIN_DEFINE_SPEC(FCharacterMaterialsSpec, "AttiresDesire.Editor.CharacterMaterials",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
END_DEFINE_SPEC(FCharacterMaterialsSpec)

void FCharacterMaterialsSpec::Define()
{
	It("gives every body and item material the usage flags Mutable meshes need", [this]()
	{
		TArray<USkeletalMesh*> Meshes;
		if (USkeletalMesh* Body = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/AttiresDesire/Characters/Base/BodyA/SK_BodyA.SK_BodyA")))
		{
			Meshes.Add(Body);
		}
		TArray<FAssetData> ItemAssets;
		IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get();
		Registry.GetAssetsByClass(UItemDefinition::StaticClass()->GetClassPathName(), ItemAssets, /*bSearchSubClasses*/ true);
		for (const FAssetData& Data : ItemAssets)
		{
			if (const UItemDefinition* Item = Cast<UItemDefinition>(Data.GetAsset()))
			{
				if (USkeletalMesh* Mesh = Item->Mesh.LoadSynchronous())
				{
					Meshes.Add(Mesh);
				}
			}
		}
		TestTrue(TEXT("Body and at least 3 item meshes found"), Meshes.Num() >= 4);

		for (const USkeletalMesh* Mesh : Meshes)
		{
			for (const FString& Problem : CharacterMaterials::FindProblems(Mesh))
			{
				AddError(Problem + TEXT(" (parent it to M_Placeholder: Scripts/Editor/placeholder_material.py)"));
			}
		}
	});
}

#endif
