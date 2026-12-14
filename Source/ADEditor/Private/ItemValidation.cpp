#include "ItemValidation.h"

#include "ADEditorLog.h"
#include "Animation/MorphTarget.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/Texture2D.h"
#include "ItemBudget.h"
#include "ItemCatalog.h"
#include "ItemDefinition.h"
#include "Materials/MaterialInterface.h"
#include "Rendering/SkeletalMeshModel.h"
#include "Misc/Paths.h"
#include "ReferenceSkeleton.h"

namespace
{
	const TCHAR* ItemsRoot = TEXT("/Game/AttiresDesire/Items");

	FString BaseObjectPath(FName Base, const FString& Name)
	{
		const FString Stem = ItemRules::BaseStem(Base);
		return FString::Printf(TEXT("/Game/AttiresDesire/Characters/Base/%s/%s.%s"), *Stem, *Name, *Name);
	}
}

namespace
{
	/** Neutral (bind pose) vertex positions of LOD0. */
	TArray<FVector3f> Lod0Positions(const USkeletalMesh& Mesh)
	{
		TArray<FSoftSkinVertex> Vertices;
		TArray<FVector3f> Out;
		if (const FSkeletalMeshModel* Model = Mesh.GetImportedModel(); Model && Model->LODModels.Num() > 0)
		{
			Model->LODModels[0].GetVertices(Vertices);
			Out.Reserve(Vertices.Num());
			for (const FSoftSkinVertex& Vertex : Vertices)
			{
				Out.Add(Vertex.Position);
			}
		}
		return Out;
	}

	/** Per body morph: neutral positions of the vertices it moves by >= ItemRules::BodyMorphMovesCm. */
	TMap<FName, TArray<FVector3f>> MovedBodyPoints(const USkeletalMesh& Body)
	{
		const TArray<FVector3f> Positions = Lod0Positions(Body);
		TMap<FName, TArray<FVector3f>> Out;
		for (const UMorphTarget* Morph : Body.GetMorphTargets())
		{
			TArray<FVector3f>& Points = Out.Add(Morph->GetFName());
			for (const FMorphTargetDelta& Delta : Morph->GetMorphTargetDeltas(0))
			{
				if (Positions.IsValidIndex(Delta.SourceIdx) && Delta.PositionDelta.Size() >= ItemRules::BodyMorphMovesCm)
				{
					Points.Add(Positions[Delta.SourceIdx]);
				}
			}
		}
		return Out;
	}
}

namespace ItemValidation
{
	TArray<UItemDefinition*> LoadAllDefinitions()
	{
		IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get();
		Registry.ScanPathsSynchronous({ ItemsRoot }, true);
		TArray<FAssetData> Found;
		Registry.GetAssetsByPath(ItemsRoot, Found, true);
		TArray<UItemDefinition*> Out;
		for (const FAssetData& Data : Found)
		{
			if (Data.GetClass() == UItemDefinition::StaticClass())
			{
				if (UItemDefinition* Item = Cast<UItemDefinition>(Data.GetAsset()))
				{
					Out.Add(Item);
				}
			}
		}
		Out.Sort([](const UItemDefinition& A, const UItemDefinition& B) { return A.GetPathName() < B.GetPathName(); });
		return Out;
	}

	FItemStats MeasureMesh(const USkeletalMesh& Mesh)
	{
		FItemStats Stats;
		Stats.Bones = Mesh.GetRefSkeleton().GetNum();
		if (const FSkeletalMeshModel* Model = Mesh.GetImportedModel())
		{
			Stats.LodCount = Model->LODModels.Num();
			if (Model->LODModels.Num() > 0)
			{
				const FSkeletalMeshLODModel& Lod0 = Model->LODModels[0];
				Stats.Sections = Lod0.Sections.Num();
				for (const FSkelMeshSection& Section : Lod0.Sections)
				{
					Stats.Triangles += Section.NumTriangles;
				}
			}
		}
		TSet<const UTexture2D*> Textures;
		for (const FSkeletalMaterial& Material : Mesh.GetMaterials())
		{
			if (!Material.MaterialInterface)
			{
				continue;
			}
			TArray<UTexture*> Used;
			Material.MaterialInterface->GetUsedTextures(Used, EMaterialQualityLevel::Num, true, ERHIFeatureLevel::Num, true);
			for (UTexture* Texture : Used)
			{
				if (const UTexture2D* Texture2D = Cast<UTexture2D>(Texture))
				{
					Textures.Add(Texture2D);
				}
			}
		}
		int64 Bytes = 0;
		for (const UTexture2D* Texture : Textures)
		{
			Bytes += Texture->CalcTextureMemorySizeEnum(TMC_AllMips);
		}
		Stats.TextureKB = static_cast<int32>(Bytes / 1024);
		return Stats;
	}

	TArray<FItemProblem> ValidateCatalog(const TArray<UItemDefinition*>& All)
	{
		TArray<FCatalogItem> Items;
		for (const UItemDefinition* Definition : All)
		{
			Items.Add(FCatalogItem::FromDefinition(*Definition));
		}
		return ItemRules::CheckCatalog(Items, ItemRules::LoadLedger());
	}

	TArray<FItemProblem> ValidateDefinition(UItemDefinition& Item, const TArray<UItemDefinition*>& All)
	{
		TArray<FItemProblem> Out;
		auto Error = [&](const FString& Text) { Out.Add({ Item.ItemId, Text, false }); };
		const FCatalogItem Catalog = FCatalogItem::FromDefinition(Item);

		for (const FString& Problem : ItemRules::CheckFields(Catalog))
		{
			Error(Problem);
		}

		if (!Item.License.TermsRef.IsEmpty() && !FPaths::FileExists(FPaths::ProjectDir() / Item.License.TermsRef))
		{
			Error(FString::Printf(TEXT("license TermsRef '%s' does not exist"), *Item.License.TermsRef));
		}

		// Naming of the item folder and its assets.
		IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get();
		const FString Folder = FPackageName::GetLongPackagePath(Item.GetPackage()->GetName());
		Registry.ScanPathsSynchronous({ Folder }, true);
		TArray<FAssetData> InFolder;
		Registry.GetAssetsByPath(*Folder, InFolder, false);
		TArray<FNamedAsset> Named;
		for (const FAssetData& Data : InFolder)
		{
			Named.Add({ Data.AssetName.ToString(), Data.AssetClassPath.GetAssetName().ToString() });
		}
		for (const FString& Problem : ItemRules::CheckAssetNaming(Catalog, Folder, Named))
		{
			Error(Problem);
		}

		// Mesh: budgets, LODs, skeleton, bones, morphs, hidden regions.
		const FItemBudget Budget = ItemBudgets::ForSlot(Item.Slot);
		USkeletalMesh* Mesh = Item.Mesh.IsNull() ? nullptr : Item.Mesh.LoadSynchronous();
		if (!Item.Mesh.IsNull() && !Mesh)
		{
			Error(FString::Printf(TEXT("mesh %s cannot be loaded"), *Item.Mesh.ToString()));
		}
		for (const FString& Problem : ItemRules::CheckBudget(Item.Slot, Item.Mesh.IsNull() ? false : Mesh != nullptr, Mesh ? MeasureMesh(*Mesh) : FItemStats()))
		{
			Error(Problem);
		}
		if (Mesh && Budget.bHasMesh)
		{
			const FItemStats Measured = MeasureMesh(*Mesh);
			if (Item.Stats.Triangles != Measured.Triangles || Item.Stats.Sections != Measured.Sections || Item.Stats.Bones != Measured.Bones || Item.Stats.LodCount != Measured.LodCount)
			{
				Error(FString::Printf(TEXT("recorded Stats (%d tris, %d sections, %d bones, %d LODs) differ from the mesh (%d, %d, %d, %d): rerun the import script (RefreshStats)"),
					Item.Stats.Triangles, Item.Stats.Sections, Item.Stats.Bones, Item.Stats.LodCount, Measured.Triangles, Measured.Sections, Measured.Bones, Measured.LodCount));
			}
			for (const FName Base : Item.CompatibleBases)
			{
				const USkeletalMesh* Body = Cast<USkeletalMesh>(FSoftObjectPath(BaseObjectPath(Base, TEXT("SK_") + ItemRules::BaseStem(Base))).TryLoad());
				const USkeleton* BaseSkeleton = Cast<USkeleton>(FSoftObjectPath(BaseObjectPath(Base, TEXT("SK_") + ItemRules::BaseStem(Base) + TEXT("_Skeleton"))).TryLoad());
				if (!Body || !BaseSkeleton)
				{
					Error(FString::Printf(TEXT("base '%s' has no body mesh / skeleton at Characters/Base/%s"), *Base.ToString(), *ItemRules::BaseStem(Base)));
					continue;
				}
				if (Mesh->GetSkeleton() != BaseSkeleton)
				{
					Error(FString::Printf(TEXT("mesh uses skeleton %s, not the base skeleton of '%s'"), Mesh->GetSkeleton() ? *Mesh->GetSkeleton()->GetPathName() : TEXT("(none)"), *Base.ToString()));
				}
				const FReferenceSkeleton& BaseBones = BaseSkeleton->GetReferenceSkeleton();
				for (int32 BoneIndex = 0; BoneIndex < Mesh->GetRefSkeleton().GetNum(); ++BoneIndex)
				{
					const FName BoneName = Mesh->GetRefSkeleton().GetBoneName(BoneIndex);
					if (BaseBones.FindBoneIndex(BoneName) == INDEX_NONE)
					{
						Error(FString::Printf(TEXT("bone '%s' is not in the base skeleton of '%s' (art style guide §3)"), *BoneName.ToString(), *Base.ToString()));
					}
				}
				TSet<FName> BodyMorphs;
				for (const UMorphTarget* Morph : Body->GetMorphTargets())
				{
					BodyMorphs.Add(Morph->GetFName());
				}
				for (const UMorphTarget* Morph : Mesh->GetMorphTargets())
				{
					if (!BodyMorphs.Contains(Morph->GetFName()))
					{
						Error(FString::Printf(TEXT("morph target '%s' does not exist on the body '%s' (items carry the body slider morphs under the same names, spec §5.2)"), *Morph->GetName(), *Base.ToString()));
					}
				}
				// Every body slider morph that moves the body next to the item must exist on the item (D17, D36).
				TSet<FName> ItemMorphs;
				for (const UMorphTarget* Morph : Mesh->GetMorphTargets())
				{
					ItemMorphs.Add(Morph->GetFName());
				}
				for (const FName Missing : ItemRules::MissingBodyMorphs(MovedBodyPoints(*Body), Lod0Positions(*Mesh), ItemMorphs))
				{
					Error(FString::Printf(TEXT("morph target '%s' of the body '%s' moves the body next to the item but the item lacks it: run the morph transfer step (Scripts/Blender/transfer_body_morphs.py, \"morphSource\" in item.json, spec §5.2)"), *Missing.ToString(), *Base.ToString()));
				}
				for (const FName Region : Item.HidesBodyRegions)
				{
					const FString RegionName = FString::Printf(TEXT("SK_%s_Hide_%s"), *ItemRules::BaseStem(Base), *Region.ToString());
					const FString Path = FString::Printf(TEXT("/Game/AttiresDesire/Characters/Base/%s/Regions/%s.%s"), *ItemRules::BaseStem(Base), *RegionName, *RegionName);
					if (!Registry.GetAssetByObjectPath(FSoftObjectPath(Path)).IsValid())
					{
						Error(FString::Printf(TEXT("HidesBodyRegions '%s': %s does not exist"), *Region.ToString(), *Path));
					}
				}
			}
		}

		// Catalog-wide rules, reported on the item they concern (ids missing from the catalog on the first item).
		const UItemDefinition* First = All.Num() > 0 ? All[0] : nullptr;
		for (const UItemDefinition* Other : All)
		{
			if (!First || Other->ItemId.LexicalLess(First->ItemId))
			{
				First = Other;
			}
		}
		for (const FItemProblem& Problem : ValidateCatalog(All))
		{
			if (Problem.ItemId == Item.ItemId || (Problem.ItemId.IsNone() && First == &Item))
			{
				Out.Add({ Item.ItemId, Problem.Text, Problem.bWarning });
			}
		}
		return Out;
	}
}
