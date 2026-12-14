#include "ItemRules.h"

#include "CharacterDataJson.h"
#include "ItemBudget.h"
#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Policies/PrettyJsonPrintPolicy.h"

namespace
{
	FString Cap(const FString& S)
	{
		FString Out = S;
		if (!Out.IsEmpty())
		{
			Out[0] = FChar::ToUpper(Out[0]);
		}
		return Out;
	}

	bool IsTwoDigits(const FString& S)
	{
		return S.Len() == 2 && FChar::IsDigit(S[0]) && FChar::IsDigit(S[1]);
	}
}

namespace ItemRules
{
	TArray<FString> CheckIdNaming(FName Id, EItemSlot Slot)
	{
		TArray<FString> Problems;
		const FString Text = Id.ToString();
		if (!FCharacterDataJson::IsValidId(Text))
		{
			Problems.Add(FString::Printf(TEXT("ItemId '%s' is not a valid id (lower case letters, digits, '_', starts with a letter, max 64)"), *Text));
			return Problems;
		}
		TArray<FString> Parts;
		Text.ParseIntoArray(Parts, TEXT("_"), false);
		if (Parts.Num() < 2 || Parts.Contains(TEXT("")) || !IsTwoDigits(Parts.Last()))
		{
			Problems.Add(FString::Printf(TEXT("ItemId '%s' must be <name>_<nn> (parts separated by single '_', ending in a two-digit number)"), *Text));
		}
		const FString Prefix = ItemSlots::IdPrefix(Slot);
		if (!Prefix.IsEmpty() && !Text.StartsWith(Prefix))
		{
			Problems.Add(FString::Printf(TEXT("ItemId '%s' of slot %s must start with '%s'"), *Text, *ItemSlots::FolderName(Slot), *Prefix));
		}
		return Problems;
	}

	FString ExpectedMeshName(FName Id)
	{
		TArray<FString> Parts;
		Id.ToString().ParseIntoArray(Parts, TEXT("_"), true);
		if (Parts.Num() < 2)
		{
			return TEXT("SK_") + Cap(Id.ToString());
		}
		const FString Number = Parts.Pop();
		FString Name = TEXT("SK_") + Cap(Parts[0]);
		if (Parts.Num() == 1)
		{
			return Name + Number;
		}
		Name += TEXT("_");
		for (int32 i = 1; i < Parts.Num(); ++i)
		{
			Name += Cap(Parts[i]);
		}
		return Name + Number;
	}

	TArray<FString> CheckAssetNaming(const FCatalogItem& Item, const FString& PackagePath, const TArray<FNamedAsset>& AssetsInFolder)
	{
		TArray<FString> Problems;
		const FString ExpectedFolder = FString::Printf(TEXT("/Game/AttiresDesire/Items/%s/%s"), *ItemSlots::FolderName(Item.Slot), *Item.Id.ToString());
		if (PackagePath != ExpectedFolder)
		{
			Problems.Add(FString::Printf(TEXT("item definition is in '%s', expected folder '%s'"), *PackagePath, *ExpectedFolder));
		}
		const FString Stem = ExpectedMeshName(Item.Id).RightChop(3); // without SK_
		for (const FNamedAsset& Asset : AssetsInFolder)
		{
			if (Asset.ClassName == TEXT("ItemDefinition"))
			{
				if (Asset.Name != TEXT("DA_") + Item.Id.ToString())
				{
					Problems.Add(FString::Printf(TEXT("item definition '%s' must be named DA_%s"), *Asset.Name, *Item.Id.ToString()));
				}
			}
			else if (Asset.ClassName == TEXT("SkeletalMesh"))
			{
				if (Asset.Name != TEXT("SK_") + Stem)
				{
					Problems.Add(FString::Printf(TEXT("skeletal mesh '%s' must be named SK_%s"), *Asset.Name, *Stem));
				}
			}
			else if (Asset.ClassName.StartsWith(TEXT("MaterialInstance")))
			{
				if (Asset.Name != TEXT("MI_") + Stem && !Asset.Name.StartsWith(TEXT("MI_") + Stem + TEXT("_")))
				{
					Problems.Add(FString::Printf(TEXT("material instance '%s' must be named MI_%s[_<part>]"), *Asset.Name, *Stem));
				}
			}
			else if (Asset.ClassName == TEXT("Texture2D"))
			{
				const FString Base = TEXT("T_") + Stem + TEXT("_");
				const bool bOk = Asset.Name.StartsWith(Base) && (Asset.Name.EndsWith(TEXT("_BC")) || Asset.Name.EndsWith(TEXT("_M")) || Asset.Name.EndsWith(TEXT("_N")));
				if (!bOk)
				{
					Problems.Add(FString::Printf(TEXT("texture '%s' must be named T_%s_<BC|M|N>"), *Asset.Name, *Stem));
				}
			}
		}
		return Problems;
	}

	TArray<FString> CheckFields(const FCatalogItem& Item)
	{
		TArray<FString> Problems;
		Problems.Append(CheckIdNaming(Item.Id, Item.Slot));

		if (Item.Slot == EItemSlot::Accessory && Item.AccessorySlot == EAccessorySlot::None)
		{
			Problems.Add(TEXT("accessory needs an AccessorySlot"));
		}
		if (Item.Slot != EItemSlot::Accessory && Item.AccessorySlot != EAccessorySlot::None)
		{
			Problems.Add(TEXT("AccessorySlot is only for accessories"));
		}
		if (Item.Bases.IsEmpty())
		{
			Problems.Add(TEXT("CompatibleBases is empty: the item fits no base body"));
		}
		for (const FName Base : Item.Bases)
		{
			if (!FCharacterDataJson::IsValidId(Base.ToString()))
			{
				Problems.Add(FString::Printf(TEXT("CompatibleBases entry '%s' is not a valid id"), *Base.ToString()));
			}
		}
		if (Item.ColorRegions.Num() > 3)
		{
			Problems.Add(FString::Printf(TEXT("%d color regions, at most 3 (FR-026)"), Item.ColorRegions.Num()));
		}
		const bool bTinted = Item.Slot == EItemSlot::Top || Item.Slot == EItemSlot::Bottom || Item.Slot == EItemSlot::FullBody || Item.Slot == EItemSlot::Outerwear
			|| Item.Slot == EItemSlot::Legwear || Item.Slot == EItemSlot::Shoes || Item.Slot == EItemSlot::Accessory;
		if (bTinted && Item.ColorRegions.IsEmpty())
		{
			Problems.Add(TEXT("outfit items and accessories need 1-3 color regions (FR-026)"));
		}
		TSet<FName> Names;
		for (const FColorRegion& Region : Item.ColorRegions)
		{
			bool bAlready = false;
			Names.Add(Region.Name, &bAlready);
			if (Region.Name.IsNone() || bAlready)
			{
				Problems.Add(TEXT("color region names must be set and unique"));
				break;
			}
		}
		if (!Item.bRetired && !Item.ReplacedBy.IsNone())
		{
			Problems.Add(TEXT("ReplacedBy is set but the item is not retired"));
		}
		if (Item.bRetired && Item.bSlotFallback)
		{
			Problems.Add(TEXT("a retired item cannot be the slot fallback"));
		}
		return Problems;
	}

	TArray<FString> CheckBudget(EItemSlot Slot, bool bHasMesh, const FItemStats& M)
	{
		TArray<FString> Problems;
		const FItemBudget Budget = ItemBudgets::ForSlot(Slot);
		if (!bHasMesh)
		{
			if (Budget.bHasMesh)
			{
				Problems.Add(FString::Printf(TEXT("slot %s needs a skeletal mesh"), *ItemSlots::FolderName(Slot)));
			}
			return Problems;
		}
		if (!Budget.bHasMesh)
		{
			Problems.Add(FString::Printf(TEXT("slot %s has no mesh budget in spec §7.4; give it one before adding meshes"), *ItemSlots::FolderName(Slot)));
			return Problems;
		}
		if (M.Triangles > Budget.MaxTriangles)
		{
			Problems.Add(FString::Printf(TEXT("%d triangles exceed the %s budget of %d (spec §7.4)"), M.Triangles, *ItemSlots::FolderName(Slot), Budget.MaxTriangles));
		}
		if (M.Sections > Budget.MaxSections)
		{
			Problems.Add(FString::Printf(TEXT("%d mesh sections exceed the budget of %d"), M.Sections, Budget.MaxSections));
		}
		if (M.Bones > Budget.MaxBones)
		{
			Problems.Add(FString::Printf(TEXT("%d bones exceed the budget of %d"), M.Bones, Budget.MaxBones));
		}
		if (M.TextureKB > Budget.MaxTextureKB)
		{
			Problems.Add(FString::Printf(TEXT("%d KB of textures exceed the budget of %d KB"), M.TextureKB, Budget.MaxTextureKB));
		}
		if (M.LodCount < ItemBudgets::RequiredLods)
		{
			Problems.Add(FString::Printf(TEXT("%d LOD(s), LOD0 and LOD1 are required (spec §7.3)"), M.LodCount));
		}
		return Problems;
	}

	TArray<FItemProblem> CheckCatalog(const TArray<FCatalogItem>& Items, const TSet<FName>& Ledger)
	{
		TArray<FItemProblem> Out;
		auto Error = [&](FName Id, const FString& Text) { Out.Add({ Id, Text, false }); };

		TMap<FName, const FCatalogItem*> ById;
		for (const FCatalogItem& Item : Items)
		{
			if (ById.Contains(Item.Id))
			{
				Error(Item.Id, FString::Printf(TEXT("ItemId '%s' is defined more than once (ids are never reused, NFR-031)"), *Item.Id.ToString()));
			}
			else
			{
				ById.Add(Item.Id, &Item);
			}
		}

		// Ledger: never delete an id.
		TArray<FName> Missing;
		for (const FName Id : Ledger)
		{
			if (!ById.Contains(Id))
			{
				Missing.Add(Id);
			}
		}
		Missing.Sort([](const FName& A, const FName& B) { return A.LexicalLess(B); });
		for (const FName Id : Missing)
		{
			Error(NAME_None, FString::Printf(TEXT("ItemId '%s' was released (Schema/item-ids.json) but is gone from the catalog: restore it and set bRetired + ReplacedBy instead of deleting (NFR-031)"), *Id.ToString()));
		}

		for (const FCatalogItem& Item : Items)
		{
			if (!Ledger.Contains(Item.Id))
			{
				Out.Add({ Item.Id, FString::Printf(TEXT("ItemId '%s' is not in Schema/item-ids.json yet (the import script adds it; commit the file)"), *Item.Id.ToString()), true });
			}
			if (!Item.bRetired)
			{
				continue;
			}
			if (Item.ReplacedBy.IsNone())
			{
				continue; // retired without replacement: loads as the slot fallback (spec §4.1a)
			}
			TSet<FName> Seen;
			const FCatalogItem* Step = &Item;
			bool bLoop = false;
			while (Step && Step->bRetired && !Step->ReplacedBy.IsNone())
			{
				if (Seen.Contains(Step->Id)) { bLoop = true; break; }
				Seen.Add(Step->Id);
				const FCatalogItem* const* Next = ById.Find(Step->ReplacedBy);
				if (!Next)
				{
					Error(Item.Id, FString::Printf(TEXT("ReplacedBy '%s' (of '%s') is not in the catalog"), *Step->ReplacedBy.ToString(), *Step->Id.ToString()));
					break;
				}
				if ((*Next)->Slot != Step->Slot)
				{
					Error(Item.Id, FString::Printf(TEXT("ReplacedBy '%s' is in another slot"), *Step->ReplacedBy.ToString()));
					break;
				}
				Step = *Next;
			}
			if (bLoop)
			{
				Error(Item.Id, TEXT("ReplacedBy chain loops"));
			}
		}

		// Fallbacks per slot.
		for (int32 SlotValue = 0; SlotValue < StaticEnum<EItemSlot>()->NumEnums() - 1; ++SlotValue)
		{
			const EItemSlot Slot = static_cast<EItemSlot>(StaticEnum<EItemSlot>()->GetValueByIndex(SlotValue));
			TArray<const FCatalogItem*> Fallbacks;
			int32 Active = 0;
			for (const FCatalogItem& Item : Items)
			{
				if (Item.Slot != Slot) { continue; }
				Active += Item.bRetired ? 0 : 1;
				if (Item.bSlotFallback && !Item.bRetired) { Fallbacks.Add(&Item); }
			}
			if (Fallbacks.Num() > 1)
			{
				for (const FCatalogItem* Item : Fallbacks)
				{
					Error(Item->Id, FString::Printf(TEXT("slot %s has %d fallback items, exactly one is allowed"), *ItemSlots::FolderName(Slot), Fallbacks.Num()));
				}
			}
			if (Fallbacks.IsEmpty() && Active > 0 && ItemSlots::RequiresItem(Slot))
			{
				for (const FCatalogItem& Item : Items)
				{
					if (Item.Slot == Slot && !Item.bRetired)
					{
						Error(Item.Id, FString::Printf(TEXT("required slot %s has no fallback item (bSlotFallback)"), *ItemSlots::FolderName(Slot)));
						break; // one report per slot, on its first item
					}
				}
			}
		}
		return Out;
	}

	FString LedgerPath()
	{
		return FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Schema") / TEXT("item-ids.json"));
	}

	TSet<FName> LoadLedger()
	{
		TSet<FName> Ids;
		FString Text;
		TSharedPtr<FJsonObject> Json;
		if (FFileHelper::LoadFileToString(Text, *LedgerPath()) && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Json) && Json.IsValid())
		{
			const TArray<TSharedPtr<FJsonValue>>* Array = nullptr;
			if (Json->TryGetArrayField(TEXT("ids"), Array))
			{
				for (const TSharedPtr<FJsonValue>& Value : *Array)
				{
					Ids.Add(FName(*Value->AsString()));
				}
			}
		}
		return Ids;
	}

	bool AddToLedger(FName Id)
	{
		TSet<FName> Ids = LoadLedger();
		Ids.Add(Id);
		TArray<FName> Sorted = Ids.Array();
		Sorted.Sort([](const FName& A, const FName& B) { return A.LexicalLess(B); });
		FString Text = TEXT("{\n  \"ids\": [\n");
		for (int32 i = 0; i < Sorted.Num(); ++i)
		{
			Text += FString::Printf(TEXT("    \"%s\"%s\n"), *Sorted[i].ToString(), i + 1 < Sorted.Num() ? TEXT(",") : TEXT(""));
		}
		Text += TEXT("  ]\n}\n");
		return FFileHelper::SaveStringToFile(Text, *LedgerPath(), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	}

	TArray<FName> MissingBodyMorphs(const TMap<FName, TArray<FVector3f>>& BodyMovedPoints, const TArray<FVector3f>& ItemPoints, const TSet<FName>& ItemMorphs, float ReachCm)
	{
		TArray<FName> Missing;
		if (ItemPoints.IsEmpty() || ReachCm <= 0.f)
		{
			return Missing;
		}
		// Spatial hash of the item's vertices (cell = reach), so a morph is checked against the 27 cells around each moved body vertex.
		auto Cell = [ReachCm](const FVector3f& P) { return FIntVector(FMath::FloorToInt(P.X / ReachCm), FMath::FloorToInt(P.Y / ReachCm), FMath::FloorToInt(P.Z / ReachCm)); };
		TMap<FIntVector, TArray<int32>> Grid;
		for (int32 Index = 0; Index < ItemPoints.Num(); ++Index)
		{
			Grid.FindOrAdd(Cell(ItemPoints[Index])).Add(Index);
		}
		for (const TPair<FName, TArray<FVector3f>>& Morph : BodyMovedPoints)
		{
			if (ItemMorphs.Contains(Morph.Key))
			{
				continue;
			}
			bool bReaches = false;
			for (const FVector3f& Moved : Morph.Value)
			{
				const FIntVector Center = Cell(Moved);
				for (int32 X = -1; X <= 1 && !bReaches; ++X)
				{
					for (int32 Y = -1; Y <= 1 && !bReaches; ++Y)
					{
						for (int32 Z = -1; Z <= 1 && !bReaches; ++Z)
						{
							const TArray<int32>* Items = Grid.Find(Center + FIntVector(X, Y, Z));
							for (int32 I = 0; Items && I < Items->Num() && !bReaches; ++I)
							{
								bReaches = FVector3f::Dist(ItemPoints[(*Items)[I]], Moved) <= ReachCm;
							}
						}
					}
				}
				if (bReaches)
				{
					break;
				}
			}
			if (bReaches)
			{
				Missing.Add(Morph.Key);
			}
		}
		Missing.Sort([](const FName& A, const FName& B) { return A.LexicalLess(B); });
		return Missing;
	}

	FString BaseStem(FName Base)
	{
		TArray<FString> Parts;
		Base.ToString().ParseIntoArray(Parts, TEXT("_"), true);
		FString Out;
		for (const FString& Part : Parts)
		{
			Out += Cap(Part);
		}
		return Out;
	}
}
