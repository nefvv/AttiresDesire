#include "ItemCatalogExport.h"

#include "Misc/Paths.h"
#include "Policies/PrettyJsonPrintPolicy.h"
#include "Serialization/JsonWriter.h"

namespace
{
	using FWriter = TJsonWriter<TCHAR, TPrettyJsonPrintPolicy<TCHAR>>;

	FString ColorHex(const FColor& C) { return FString::Printf(TEXT("#%02X%02X%02X"), C.R, C.G, C.B); }

	void WriteNullable(FWriter& W, const TCHAR* Key, FName Value)
	{
		if (Value.IsNone()) { W.WriteNull(Key); } else { W.WriteValue(Key, Value.ToString()); }
	}

	TArray<const FCatalogItem*> Sorted(const FItemCatalog& Catalog)
	{
		TArray<const FCatalogItem*> Items;
		for (const FCatalogItem& Item : Catalog.GetItems()) { Items.Add(&Item); }
		Items.Sort([](const FCatalogItem& A, const FCatalogItem& B)
		{
			return A.Slot != B.Slot ? A.Slot < B.Slot : A.Id.LexicalLess(B.Id);
		});
		return Items;
	}

	TArray<EItemSlot> AllSlots()
	{
		TArray<EItemSlot> Slots;
		const UEnum* Enum = StaticEnum<EItemSlot>();
		for (int32 i = 0; i < Enum->NumEnums() - 1; ++i) { Slots.Add(static_cast<EItemSlot>(Enum->GetValueByIndex(i))); }
		return Slots;
	}
}

namespace ItemCatalogExport
{
	bool IsAttributionRequired(const FAssetLicense& License)
	{
		return License.Spdx.ToUpper().StartsWith(TEXT("CC-BY")) || !License.Attribution.TrimStartAndEnd().IsEmpty();
	}

	FString DefaultOutputDir()
	{
		return FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Build") / TEXT("Catalog"));
	}

	FString CatalogJson(const FItemCatalog& Catalog)
	{
		FString Out;
		TSharedRef<FWriter> W = TJsonWriterFactory<TCHAR, TPrettyJsonPrintPolicy<TCHAR>>::Create(&Out);
		W->WriteObjectStart();
		W->WriteValue(TEXT("format"), FormatVersion);
		W->WriteValue(TEXT("catalogVersion"), Catalog.Version);

		W->WriteObjectStart(TEXT("slots"));
		for (const EItemSlot Slot : AllSlots())
		{
			W->WriteObjectStart(ItemSlots::ParameterName(Slot));
			W->WriteValue(TEXT("required"), ItemSlots::RequiresItem(Slot));
			const FCatalogItem* Fallback = Catalog.GetFallback(Slot);
			WriteNullable(*W, TEXT("fallback"), Fallback ? Fallback->Id : NAME_None);
			W->WriteObjectEnd();
		}
		W->WriteObjectEnd();

		W->WriteArrayStart(TEXT("items"));
		for (const FCatalogItem* Item : Sorted(Catalog))
		{
			W->WriteObjectStart();
			W->WriteValue(TEXT("id"), Item->Id.ToString());
			W->WriteValue(TEXT("slot"), ItemSlots::ParameterName(Item->Slot));
			if (Item->AccessorySlot == EAccessorySlot::None) { W->WriteNull(TEXT("accessorySlot")); } else { W->WriteValue(TEXT("accessorySlot"), ItemSlots::AccessorySlotName(Item->AccessorySlot)); }
			W->WriteArrayStart(TEXT("bases"));
			for (const FName Base : Item->Bases) { W->WriteValue(Base.ToString()); }
			W->WriteArrayEnd();
			W->WriteValue(TEXT("colorRegionCount"), Item->ColorRegions.Num());
			W->WriteArrayStart(TEXT("colorRegions"));
			for (const FColorRegion& Region : Item->ColorRegions)
			{
				W->WriteObjectStart();
				W->WriteValue(TEXT("name"), Region.Name.ToString());
				W->WriteValue(TEXT("default"), ColorHex(Region.DefaultColor));
				W->WriteObjectEnd();
			}
			W->WriteArrayEnd();
			W->WriteValue(TEXT("retired"), Item->bRetired);
			WriteNullable(*W, TEXT("replacedBy"), Item->ReplacedBy);
			W->WriteValue(TEXT("fallback"), Item->bSlotFallback);
			W->WriteArrayStart(TEXT("tags"));
			for (const FName Tag : Item->Tags) { W->WriteValue(Tag.ToString()); }
			W->WriteArrayEnd();
			W->WriteValue(TEXT("triangles"), Item->Stats.Triangles);
			W->WriteObjectEnd();
		}
		W->WriteArrayEnd();

		W->WriteObjectStart(TEXT("retired"));
		for (const FCatalogItem* Item : Sorted(Catalog))
		{
			if (Item->bRetired)
			{
				WriteNullable(*W, *Item->Id.ToString(), Item->ReplacedBy);
			}
		}
		W->WriteObjectEnd();
		W->WriteObjectEnd();
		W->Close();
		return Out + TEXT("\n");
	}

	FString CreditsJson(const FItemCatalog& Catalog)
	{
		FString Out;
		TSharedRef<FWriter> W = TJsonWriterFactory<TCHAR, TPrettyJsonPrintPolicy<TCHAR>>::Create(&Out);
		W->WriteObjectStart();
		W->WriteValue(TEXT("format"), FormatVersion);
		W->WriteValue(TEXT("catalogVersion"), Catalog.Version);
		W->WriteArrayStart(TEXT("entries"));
		for (const FCatalogItem* Item : Sorted(Catalog))
		{
			const FAssetLicense& L = Item->License;
			W->WriteObjectStart();
			W->WriteValue(TEXT("itemId"), Item->Id.ToString());
			W->WriteValue(TEXT("slot"), ItemSlots::ParameterName(Item->Slot));
			W->WriteValue(TEXT("source"), StaticEnum<EAssetSource>()->GetNameStringByValue(static_cast<int64>(L.Source)));
			W->WriteValue(TEXT("author"), L.Author);
			W->WriteValue(TEXT("license"), L.Spdx);
			W->WriteValue(TEXT("attribution"), L.Attribution);
			W->WriteValue(TEXT("originUrl"), L.OriginUrl);
			W->WriteValue(TEXT("attributionRequired"), IsAttributionRequired(L));
			W->WriteObjectEnd();
		}
		W->WriteArrayEnd();
		W->WriteObjectEnd();
		W->Close();
		return Out + TEXT("\n");
	}
}
