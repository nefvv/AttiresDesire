#include "AssetRegistry/AssetRegistryModule.h"
#include "CharacterMaterials.h"
#include "Engine/SkeletalMesh.h"
#include "ItemDefinition.h"
#include "Materials/Material.h"
#include "ToonLook.h"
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

		// Toon surface materials are applied to the same meshes (spec §6.1).
		if (const UToonLookSettings* Look = LoadObject<UToonLookSettings>(nullptr, TEXT("/Game/AttiresDesire/Materials/Toon/DA_ToonLook.DA_ToonLook")))
		{
			for (const UMaterialInterface* Material : { Look->ToonMaterial.Get(), Look->ToonMaterialMasked.Get(), Look->HullOutlineMaterial.Get() })
			{
				const UMaterial* Base = Material ? Material->GetMaterial_Concurrent() : nullptr;
				if (!TestNotNull(TEXT("Toon material"), Base)) { continue; }
				for (const EMaterialUsage Usage : CharacterMaterials::RequiredUsages())
				{
					TestTrue(*FString::Printf(TEXT("%s has usage %d"), *Base->GetName(), static_cast<int32>(Usage)), Base->GetUsageByFlag(Usage));
				}
			}
		}
		else
		{
			AddError(TEXT("DA_ToonLook missing (Scripts/Editor/create_toon_materials.py)"));
		}
	});
}

#endif
