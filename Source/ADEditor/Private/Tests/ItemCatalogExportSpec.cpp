#include "Dom/JsonObject.h"
#include "ItemCatalogExport.h"
#include "Misc/AutomationTest.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

#if WITH_DEV_AUTOMATION_TESTS

BEGIN_DEFINE_SPEC(FItemCatalogExportSpec, "AttiresDesire.Editor.ItemCatalogExport",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

	static FCatalogItem Make(const TCHAR* Id, EItemSlot Slot, int32 Regions, bool bFallback = false)
	{
		FCatalogItem Item;
		Item.Id = FName(Id);
		Item.Slot = Slot;
		Item.Bases = { FName(TEXT("body_a")) };
		for (int32 i = 0; i < Regions; ++i)
		{
			FColorRegion Region;
			Region.Name = FName(*FString::Printf(TEXT("r%d"), i));
			Region.DefaultColor = FColor(0x4D, 0x73, 0xB3);
			Item.ColorRegions.Add(Region);
		}
		Item.bSlotFallback = bFallback;
		Item.Stats.Triangles = 1234;
		Item.License.Source = EAssetSource::Own;
		Item.License.Author = TEXT("Studio");
		return Item;
	}

	static FItemCatalog MakeCatalog()
	{
		FItemCatalog C;
		C.Version = TEXT("2026.12.14-1");
		C.Add(Make(TEXT("top_tank_01"), EItemSlot::Top, 1));
		C.Add(Make(TEXT("hair_short_01"), EItemSlot::Hair, 2, true));
		FCatalogItem Old = Make(TEXT("hair_old_01"), EItemSlot::Hair, 2);
		Old.bRetired = true;
		Old.ReplacedBy = TEXT("hair_short_01");
		C.Add(Old);
		FCatalogItem Glasses = Make(TEXT("glasses_round_01"), EItemSlot::Accessory, 1);
		Glasses.AccessorySlot = EAccessorySlot::Face;
		Glasses.License.Source = EAssetSource::OpenSource;
		Glasses.License.Spdx = TEXT("CC-BY-4.0");
		Glasses.License.Attribution = TEXT("\"Round glasses\" by Someone, CC BY 4.0");
		C.Add(Glasses);
		return C;
	}

	static TSharedPtr<FJsonObject> Parse(const FString& Text)
	{
		TSharedPtr<FJsonObject> Json;
		FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Json);
		return Json;
	}
END_DEFINE_SPEC(FItemCatalogExportSpec)

void FItemCatalogExportSpec::Define()
{
	It("writes the documented ItemCatalog.json format", [this]()
	{
		const TSharedPtr<FJsonObject> Json = Parse(ItemCatalogExport::CatalogJson(MakeCatalog()));
		if (!TestTrue(TEXT("parses"), Json.IsValid())) { return; }
		TestEqual(TEXT("format"), static_cast<int32>(Json->GetNumberField(TEXT("format"))), 1);
		TestEqual(TEXT("catalogVersion"), Json->GetStringField(TEXT("catalogVersion")), FString(TEXT("2026.12.14-1")));

		const TSharedPtr<FJsonObject> Slots = Json->GetObjectField(TEXT("slots"));
		TestEqual(TEXT("slot count"), Slots->Values.Num(), StaticEnum<EItemSlot>()->NumEnums() - 1);
		TestEqual(TEXT("hair fallback"), Slots->GetObjectField(TEXT("hair"))->GetStringField(TEXT("fallback")), FString(TEXT("hair_short_01")));
		TestTrue(TEXT("hair required"), Slots->GetObjectField(TEXT("hair"))->GetBoolField(TEXT("required")));
		TestTrue(TEXT("top has no fallback"), Slots->GetObjectField(TEXT("top"))->GetField<EJson::None>(TEXT("fallback"))->IsNull());
		TestTrue(TEXT("fullBody slot is written in camel case"), Slots->HasField(TEXT("fullBody")));

		const TArray<TSharedPtr<FJsonValue>>& Items = Json->GetArrayField(TEXT("items"));
		TestEqual(TEXT("items"), Items.Num(), 4);
		// Sorted by slot (enum order: Top, ..., Hair, Accessory), then id.
		TestEqual(TEXT("first"), Items[0]->AsObject()->GetStringField(TEXT("id")), FString(TEXT("top_tank_01")));
		TestEqual(TEXT("second"), Items[1]->AsObject()->GetStringField(TEXT("id")), FString(TEXT("hair_old_01")));
		TestEqual(TEXT("third"), Items[2]->AsObject()->GetStringField(TEXT("id")), FString(TEXT("hair_short_01")));
		const TSharedPtr<FJsonObject> Hair = Items[2]->AsObject();
		TestEqual(TEXT("slot name"), Hair->GetStringField(TEXT("slot")), FString(TEXT("hair")));
		TestEqual(TEXT("region count"), static_cast<int32>(Hair->GetNumberField(TEXT("colorRegionCount"))), 2);
		TestEqual(TEXT("region default"), Hair->GetArrayField(TEXT("colorRegions"))[0]->AsObject()->GetStringField(TEXT("default")), FString(TEXT("#4D73B3")));
		TestEqual(TEXT("bases"), Hair->GetArrayField(TEXT("bases"))[0]->AsString(), FString(TEXT("body_a")));
		TestTrue(TEXT("fallback flag"), Hair->GetBoolField(TEXT("fallback")));
		TestTrue(TEXT("top accessorySlot null"), Items[0]->AsObject()->GetField<EJson::None>(TEXT("accessorySlot"))->IsNull());
		TestEqual(TEXT("accessory slot"), Items[3]->AsObject()->GetStringField(TEXT("accessorySlot")), FString(TEXT("face")));

		const TSharedPtr<FJsonObject> Retired = Json->GetObjectField(TEXT("retired"));
		TestEqual(TEXT("retired map"), Retired->GetStringField(TEXT("hair_old_01")), FString(TEXT("hair_short_01")));
		TestEqual(TEXT("only retired items"), Retired->Values.Num(), 1);
	});

	It("is deterministic and independent of insertion order", [this]()
	{
		FItemCatalog Reversed;
		Reversed.Version = TEXT("2026.12.14-1");
		const FItemCatalog Forward = MakeCatalog();
		for (int32 i = Forward.GetItems().Num() - 1; i >= 0; --i) { Reversed.Add(Forward.GetItems()[i]); }
		TestEqual(TEXT("catalog"), ItemCatalogExport::CatalogJson(Reversed), ItemCatalogExport::CatalogJson(Forward));
		TestEqual(TEXT("credits"), ItemCatalogExport::CreditsJson(Reversed), ItemCatalogExport::CreditsJson(Forward));
	});

	It("writes credits with attribution flags", [this]()
	{
		const TSharedPtr<FJsonObject> Json = Parse(ItemCatalogExport::CreditsJson(MakeCatalog()));
		if (!TestTrue(TEXT("parses"), Json.IsValid())) { return; }
		TestEqual(TEXT("catalogVersion"), Json->GetStringField(TEXT("catalogVersion")), FString(TEXT("2026.12.14-1")));
		const TArray<TSharedPtr<FJsonValue>>& Entries = Json->GetArrayField(TEXT("entries"));
		TestEqual(TEXT("entries"), Entries.Num(), 4);
		const TSharedPtr<FJsonObject> Glasses = Entries[3]->AsObject();
		TestEqual(TEXT("itemId"), Glasses->GetStringField(TEXT("itemId")), FString(TEXT("glasses_round_01")));
		TestEqual(TEXT("source"), Glasses->GetStringField(TEXT("source")), FString(TEXT("OpenSource")));
		TestEqual(TEXT("license"), Glasses->GetStringField(TEXT("license")), FString(TEXT("CC-BY-4.0")));
		TestTrue(TEXT("attribution required"), Glasses->GetBoolField(TEXT("attributionRequired")));
		TestTrue(TEXT("attribution text"), Glasses->GetStringField(TEXT("attribution")).Contains(TEXT("Someone")));
		TestFalse(TEXT("own work needs none"), Entries[0]->AsObject()->GetBoolField(TEXT("attributionRequired")));
	});

	It("decides attribution from SPDX and attribution text", [this]()
	{
		FAssetLicense L;
		TestFalse(TEXT("empty"), ItemCatalogExport::IsAttributionRequired(L));
		L.Spdx = TEXT("CC0-1.0");
		TestFalse(TEXT("CC0"), ItemCatalogExport::IsAttributionRequired(L));
		L.Spdx = TEXT("cc-by-4.0");
		TestTrue(TEXT("CC-BY"), ItemCatalogExport::IsAttributionRequired(L));
		L.Spdx = TEXT("");
		L.Attribution = TEXT("by x");
		TestTrue(TEXT("text"), ItemCatalogExport::IsAttributionRequired(L));
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
