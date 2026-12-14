#include "ItemCatalog.h"

#include "ADCharacterLog.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Misc/ConfigCacheIni.h"

FCatalogItem FCatalogItem::FromDefinition(const UItemDefinition& Definition)
{
	FCatalogItem Item;
	Item.Id = Definition.ItemId;
	Item.Slot = Definition.Slot;
	Item.AccessorySlot = Definition.AccessorySlot;
	Item.Bases = Definition.CompatibleBases;
	Item.ColorRegions = Definition.ColorRegions;
	Item.Tags = Definition.Tags;
	Item.bRetired = Definition.bRetired;
	Item.ReplacedBy = Definition.ReplacedBy;
	Item.bSlotFallback = Definition.bSlotFallback;
	Item.License = Definition.License;
	Item.Stats = Definition.Stats;
	return Item;
}

bool FItemCatalog::Add(const FCatalogItem& Item)
{
	if (Item.Id.IsNone() || Index.Contains(Item.Id))
	{
		return false;
	}
	Index.Add(Item.Id, Items.Num());
	Items.Add(Item);
	return true;
}

const FCatalogItem* FItemCatalog::Find(FName Id) const
{
	const int32* At = Index.Find(Id);
	return At ? &Items[*At] : nullptr;
}

TArray<const FCatalogItem*> FItemCatalog::ItemsInSlot(EItemSlot Slot, bool bIncludeRetired) const
{
	TArray<const FCatalogItem*> Out;
	for (const FCatalogItem& Item : Items)
	{
		if (Item.Slot == Slot && (bIncludeRetired || !Item.bRetired))
		{
			Out.Add(&Item);
		}
	}
	Out.Sort([](const FCatalogItem& A, const FCatalogItem& B) { return A.Id.LexicalLess(B.Id); });
	return Out;
}

const FCatalogItem* FItemCatalog::GetFallback(EItemSlot Slot, FName Base) const
{
	for (const FCatalogItem* Item : ItemsInSlot(Slot))
	{
		if (Item->bSlotFallback && (Base.IsNone() || Item->FitsBase(Base)))
		{
			return Item;
		}
	}
	return nullptr;
}

FResolvedItem FItemCatalog::Resolve(EItemSlot Slot, FName Id, FName Base) const
{
	const FCatalogItem* Item = Find(Id);
	bool bReplaced = false;
	TSet<FName> Seen;
	while (Item && Item->Slot == Slot && Item->FitsBase(Base) && Item->bRetired)
	{
		if (Seen.Contains(Item->Id))
		{
			Item = nullptr; // replacement loop
			break;
		}
		Seen.Add(Item->Id);
		Item = Find(Item->ReplacedBy);
		bReplaced = true;
	}
	if (Item && Item->Slot == Slot && Item->FitsBase(Base) && !Item->bRetired)
	{
		return { Item, bReplaced ? EItemResolution::Replaced : EItemResolution::Found };
	}
	if (const FCatalogItem* Fallback = GetFallback(Slot, Base))
	{
		return { Fallback, EItemResolution::Fallback };
	}
	return { nullptr, EItemResolution::Empty };
}

namespace
{
	/** A place in CharacterData that holds an item id of a fixed slot. */
	struct FFixedRef
	{
		EItemSlot Slot;
		FString Path;
		FString* Id;
		TArray<FString>* Colors; // null when the slot has no per-region colors
		bool bRequired;
	};

	void CollectFixedRefs(FCharacterData& D, TArray<FFixedRef>& Out)
	{
		Out.Add({ EItemSlot::Hair, TEXT("hair.style"), &D.Hair.Style, nullptr, true });
		Out.Add({ EItemSlot::Eyes, TEXT("face.eyes.shape"), &D.Face.Eyes.Shape, nullptr, true });
		Out.Add({ EItemSlot::Brows, TEXT("face.brows.style"), &D.Face.Brows.Style, nullptr, true });
		Out.Add({ EItemSlot::Mouth, TEXT("face.mouth.style"), &D.Face.Mouth.Style, nullptr, true });
		Out.Add({ EItemSlot::Pose, TEXT("pose"), &D.Pose, nullptr, true });
		Out.Add({ EItemSlot::Top, TEXT("outfit.top"), &D.Outfit.Top.Id, &D.Outfit.Top.Colors, false });
		Out.Add({ EItemSlot::Bottom, TEXT("outfit.bottom"), &D.Outfit.Bottom.Id, &D.Outfit.Bottom.Colors, false });
		Out.Add({ EItemSlot::FullBody, TEXT("outfit.fullBody"), &D.Outfit.FullBody.Id, &D.Outfit.FullBody.Colors, false });
		Out.Add({ EItemSlot::Outerwear, TEXT("outfit.outerwear"), &D.Outfit.Outerwear.Id, &D.Outfit.Outerwear.Colors, false });
		Out.Add({ EItemSlot::Legwear, TEXT("outfit.legwear"), &D.Outfit.Legwear.Id, &D.Outfit.Legwear.Colors, false });
		Out.Add({ EItemSlot::Shoes, TEXT("outfit.shoes"), &D.Outfit.Shoes.Id, &D.Outfit.Shoes.Colors, false });
		Out.Add({ EItemSlot::Lipstick, TEXT("makeup.lipstick.style"), &D.Makeup.Lipstick.Style, nullptr, false });
		Out.Add({ EItemSlot::Blush, TEXT("makeup.blush.style"), &D.Makeup.Blush.Style, nullptr, false });
		Out.Add({ EItemSlot::Eyeshadow, TEXT("makeup.eyeshadow.style"), &D.Makeup.Eyeshadow.Style, nullptr, false });
		Out.Add({ EItemSlot::Eyeliner, TEXT("makeup.eyeliner.style"), &D.Makeup.Eyeliner.Style, nullptr, false });
	}

	FString ColorHex(const FColor& C) { return FString::Printf(TEXT("#%02X%02X%02X"), C.R, C.G, C.B); }

	/** Keeps existing colors, pads missing regions with the region default, cuts extras. */
	void FitColors(TArray<FString>& Colors, const FCatalogItem& Item)
	{
		const int32 Count = Item.ColorRegions.Num();
		if (Colors.Num() > Count)
		{
			Colors.SetNum(Count);
		}
		while (Colors.Num() < Count)
		{
			Colors.Add(ColorHex(Item.ColorRegions[Colors.Num()].DefaultColor));
		}
	}

	FCharacterDataError CatalogError(const TCHAR* Code, const FString& Path, const FString& Message)
	{
		return { FName(Code), Path, Message };
	}

	/** Checks one id against the catalog; returns the item when it is usable for the checks that follow. */
	const FCatalogItem* CheckRef(const FItemCatalog& Catalog, EItemSlot Slot, const FString& Path, const FString& Id, FName Base, TArray<FCharacterDataError>& Errors)
	{
		const FCatalogItem* Item = Catalog.Find(FName(*Id));
		if (!Item)
		{
			Errors.Add(CatalogError(TEXT("unknown_item"), Path, FString::Printf(TEXT("Item '%s' is not in the catalog."), *Id)));
			return nullptr;
		}
		if (Item->Slot != Slot)
		{
			Errors.Add(CatalogError(TEXT("wrong_slot"), Path, FString::Printf(TEXT("Item '%s' belongs to slot %s, not %s."), *Id, *ItemSlots::ParameterName(Item->Slot), *ItemSlots::ParameterName(Slot))));
			return nullptr;
		}
		if (!Item->FitsBase(Base))
		{
			Errors.Add(CatalogError(TEXT("incompatible_base"), Path, FString::Printf(TEXT("Item '%s' does not fit base '%s'."), *Id, *Base.ToString())));
		}
		return Item;
	}
}

bool FItemCatalog::Validate(const FCharacterData& Data, TArray<FCharacterDataError>& OutErrors) const
{
	const int32 Before = OutErrors.Num();
	FCharacterData Copy = Data; // the collector hands out mutable pointers; nothing is changed
	const FName Base(*Copy.Base);

	TArray<FFixedRef> Refs;
	CollectFixedRefs(Copy, Refs);
	for (const FFixedRef& Ref : Refs)
	{
		if (Ref.Id->IsEmpty())
		{
			continue; // required-ness and formats are FCharacterDataJson::Validate's job
		}
		const FCatalogItem* Item = CheckRef(*this, Ref.Slot, Ref.Path, *Ref.Id, Base, OutErrors);
		if (Item && Ref.Colors && Ref.Colors->Num() != Item->ColorRegions.Num())
		{
			OutErrors.Add(CatalogError(TEXT("wrong_color_count"), Ref.Path + TEXT(".colors"),
				FString::Printf(TEXT("Item '%s' has %d color regions, got %d colors."), *Item->Id.ToString(), Item->ColorRegions.Num(), Ref.Colors->Num())));
		}
	}

	for (int32 i = 0; i < Copy.Face.Details.Num(); ++i)
	{
		CheckRef(*this, EItemSlot::FaceDetail, FString::Printf(TEXT("face.details[%d].id"), i), Copy.Face.Details[i].Id, Base, OutErrors);
	}

	TMap<EAccessorySlot, int32> UsedSlots;
	for (int32 i = 0; i < Copy.Accessories.Num(); ++i)
	{
		const FString Path = FString::Printf(TEXT("accessories[%d]"), i);
		const FCatalogItem* Item = CheckRef(*this, EItemSlot::Accessory, Path + TEXT(".id"), Copy.Accessories[i].Id, Base, OutErrors);
		if (!Item)
		{
			continue;
		}
		if (Copy.Accessories[i].Colors.Num() != Item->ColorRegions.Num())
		{
			OutErrors.Add(CatalogError(TEXT("wrong_color_count"), Path + TEXT(".colors"),
				FString::Printf(TEXT("Item '%s' has %d color regions, got %d colors."), *Item->Id.ToString(), Item->ColorRegions.Num(), Copy.Accessories[i].Colors.Num())));
		}
		if (const int32* First = UsedSlots.Find(Item->AccessorySlot))
		{
			OutErrors.Add(CatalogError(TEXT("too_many"), Path, FString::Printf(TEXT("Accessory slot '%s' is already used by accessories[%d]."), *ItemSlots::AccessorySlotName(Item->AccessorySlot), *First)));
		}
		else
		{
			UsedSlots.Add(Item->AccessorySlot, i);
		}
	}
	return OutErrors.Num() == Before;
}

int32 FItemCatalog::ApplyFallbacks(FCharacterData& Data, TArray<FString>* OutNotes) const
{
	int32 Changed = 0;
	const FName Base(*Data.Base);
	auto Note = [&](const FString& Path, const FString& From, const FString& To)
	{
		++Changed;
		if (OutNotes)
		{
			OutNotes->Add(FString::Printf(TEXT("%s: '%s' -> '%s'"), *Path, *From, To.IsEmpty() ? TEXT("(empty)") : *To));
		}
	};

	/** Returns the item that ends up in the slot (null = empty or unresolved required slot). */
	auto Substitute = [&](EItemSlot Slot, const FString& Path, FString& Id) -> const FCatalogItem*
	{
		const FResolvedItem Resolved = Resolve(Slot, FName(*Id), Base);
		if (Resolved.Resolution == EItemResolution::Found)
		{
			return Resolved.Item;
		}
		const FString Old = Id;
		if (Resolved.Item)
		{
			Id = Resolved.Item->Id.ToString();
			Note(Path, Old, Id);
			return Resolved.Item;
		}
		if (ItemSlots::RequiresItem(Slot))
		{
			if (!Id.IsEmpty()) // an empty required slot is just "not chosen yet" (no items for eyes, brows, mouth, pose before their M1 tasks)
			{
				UE_LOG(LogADCharacter, Warning, TEXT("%s: item '%s' is unknown and slot %s has no fallback item; keeping the id."), *Path, *Id, *ItemSlots::ParameterName(Slot));
			}
			return nullptr;
		}
		Id.Reset();
		Note(Path, Old, FString());
		return nullptr;
	};

	TArray<FFixedRef> Refs;
	CollectFixedRefs(Data, Refs);
	for (FFixedRef& Ref : Refs)
	{
		if (Ref.Id->IsEmpty() && !Ref.bRequired)
		{
			if (Ref.Colors)
			{
				Ref.Colors->Reset();
			}
			continue;
		}
		const FCatalogItem* Item = Substitute(Ref.Slot, Ref.Path, *Ref.Id);
		if (Ref.Colors)
		{
			if (Item)
			{
				FitColors(*Ref.Colors, *Item);
			}
			else
			{
				Ref.Colors->Reset();
			}
		}
	}

	// fullBody excludes top and bottom; a substitution must not break that.
	if (Data.Outfit.FullBody.IsSet() && (Data.Outfit.Top.IsSet() || Data.Outfit.Bottom.IsSet()))
	{
		Note(TEXT("outfit.top/bottom"), Data.Outfit.Top.Id + TEXT("/") + Data.Outfit.Bottom.Id, FString());
		Data.Outfit.Top = FCharacterItem();
		Data.Outfit.Bottom = FCharacterItem();
	}

	TSet<FString> SeenDetails;
	TArray<FCharacterFaceDetail> Details;
	for (int32 i = 0; i < Data.Face.Details.Num(); ++i)
	{
		FCharacterFaceDetail Detail = Data.Face.Details[i];
		const FString Path = FString::Printf(TEXT("face.details[%d].id"), i);
		Substitute(EItemSlot::FaceDetail, Path, Detail.Id);
		bool bAlready = false;
		if (!Detail.Id.IsEmpty())
		{
			SeenDetails.Add(Detail.Id, &bAlready);
		}
		if (Detail.Id.IsEmpty() || bAlready)
		{
			if (bAlready)
			{
				Note(Path, Detail.Id, FString());
			}
			continue;
		}
		Details.Add(Detail);
	}
	Data.Face.Details = MoveTemp(Details);

	TSet<EAccessorySlot> UsedSlots;
	TArray<FCharacterItem> Accessories;
	for (int32 i = 0; i < Data.Accessories.Num(); ++i)
	{
		FCharacterItem Accessory = Data.Accessories[i];
		const FString Path = FString::Printf(TEXT("accessories[%d]"), i);
		const FCatalogItem* Item = Substitute(EItemSlot::Accessory, Path + TEXT(".id"), Accessory.Id);
		if (!Item)
		{
			continue;
		}
		bool bAlready = false;
		UsedSlots.Add(Item->AccessorySlot, &bAlready);
		if (bAlready)
		{
			Note(Path, Accessory.Id, FString()); // accessory slot already taken
			continue;
		}
		FitColors(Accessory.Colors, *Item);
		Accessories.Add(Accessory);
	}
	Data.Accessories = MoveTemp(Accessories);
	return Changed;
}

FString FItemCatalog::ConfiguredVersion()
{
	FString Version;
	GConfig->GetString(TEXT("AttiresDesire.Catalog"), TEXT("Version"), Version, GGameIni);
	return Version;
}

void UItemCatalog::LoadAsync(FOnItemCatalogLoaded Done)
{
	if (bLoaded)
	{
		Done.ExecuteIfBound(true);
		return;
	}
	Waiting.Add(Done);
	if (bLoading)
	{
		return;
	}
	bLoading = true;

	UAssetManager& Manager = UAssetManager::Get();
	TArray<FPrimaryAssetId> Ids;
	Manager.GetPrimaryAssetIdList(UItemDefinition::PrimaryAssetType, Ids);
	if (Ids.IsEmpty())
	{
		UE_LOG(LogADCharacter, Warning, TEXT("Item catalog: the Asset Manager knows no `Item` assets (check [/Script/Engine.AssetManagerSettings] in DefaultGame.ini)."));
		OnLoaded();
		return;
	}
	Handle = Manager.LoadPrimaryAssets(Ids, TArray<FName>(), FStreamableDelegate::CreateUObject(this, &UItemCatalog::OnLoaded));
	if (!Handle.IsValid())
	{
		OnLoaded();
	}
}

void UItemCatalog::OnLoaded()
{
	if (!bLoading)
	{
		return;
	}
	TArray<UObject*> Objects;
	UAssetManager::Get().GetPrimaryAssetObjectList(UItemDefinition::PrimaryAssetType, Objects);
	TArray<UItemDefinition*> Loaded;
	for (UObject* Object : Objects)
	{
		if (UItemDefinition* Definition = Cast<UItemDefinition>(Object))
		{
			Loaded.Add(Definition);
		}
	}
	SetDefinitions(Loaded);
	bLoading = false;

	TArray<FOnItemCatalogLoaded> Callbacks = MoveTemp(Waiting);
	for (const FOnItemCatalogLoaded& Callback : Callbacks)
	{
		Callback.ExecuteIfBound(true);
	}
}

void UItemCatalog::SetDefinitions(const TArray<UItemDefinition*>& InDefinitions)
{
	Definitions.Reset();
	for (UItemDefinition* Definition : InDefinitions)
	{
		if (Definition)
		{
			Definitions.Add(Definition);
		}
	}
	Rebuild();
}

void UItemCatalog::Rebuild()
{
	Data = FItemCatalog();
	Data.Version = FItemCatalog::ConfiguredVersion();
	for (const TObjectPtr<UItemDefinition>& Definition : Definitions)
	{
		if (!Data.Add(FCatalogItem::FromDefinition(*Definition)))
		{
			UE_LOG(LogADCharacter, Error, TEXT("Item catalog: duplicate or empty ItemId '%s' in %s ignored."), *Definition->ItemId.ToString(), *Definition->GetPathName());
		}
	}
	bLoaded = true;
}

const UItemDefinition* UItemCatalog::FindDefinition(FName ItemId) const
{
	for (const TObjectPtr<UItemDefinition>& Definition : Definitions)
	{
		if (Definition->ItemId == ItemId)
		{
			return Definition;
		}
	}
	return nullptr;
}
