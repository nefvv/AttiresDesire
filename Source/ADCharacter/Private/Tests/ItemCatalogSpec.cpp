#include "CharacterDataJson.h"
#include "Engine/AssetManager.h"
#include "ItemCatalog.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace ItemCatalogTest
{
	FCatalogItem Make(const TCHAR* Id, EItemSlot Slot, int32 Regions = 1, bool bFallback = false, EAccessorySlot Accessory = EAccessorySlot::None)
	{
		FCatalogItem Item;
		Item.Id = FName(Id);
		Item.Slot = Slot;
		Item.AccessorySlot = Accessory;
		Item.Bases = { FName(TEXT("body_a")) };
		for (int32 i = 0; i < Regions; ++i)
		{
			FColorRegion Region;
			Region.Name = FName(*FString::Printf(TEXT("r%d"), i));
			Region.DefaultColor = FColor(0x11 * (i + 1), 0x22, 0x33);
			Item.ColorRegions.Add(Region);
		}
		Item.bSlotFallback = bFallback;
		return Item;
	}

	FCatalogItem Retired(FCatalogItem Item, const TCHAR* ReplacedBy)
	{
		Item.bRetired = true;
		Item.ReplacedBy = FName(ReplacedBy);
		return Item;
	}

	FItemCatalog MakeCatalog()
	{
		FItemCatalog C;
		C.Version = TEXT("2026.12.14-1");
		C.Add(Make(TEXT("hair_short_01"), EItemSlot::Hair, 2, true));
		C.Add(Make(TEXT("hair_long_01"), EItemSlot::Hair, 2));
		C.Add(Retired(Make(TEXT("hair_old_01"), EItemSlot::Hair, 2), TEXT("hair_long_01")));
		C.Add(Retired(Make(TEXT("hair_gone_01"), EItemSlot::Hair, 2), TEXT("")));
		C.Add(Make(TEXT("eyes_01"), EItemSlot::Eyes, 0, true));
		C.Add(Make(TEXT("brows_01"), EItemSlot::Brows, 0, true));
		C.Add(Make(TEXT("mouth_01"), EItemSlot::Mouth, 0, true));
		C.Add(Make(TEXT("idle_01"), EItemSlot::Pose, 0, true));
		C.Add(Make(TEXT("top_tank_01"), EItemSlot::Top, 1));
		C.Add(Make(TEXT("top_shirt_01"), EItemSlot::Top, 2));
		C.Add(Make(TEXT("fullbody_dress_01"), EItemSlot::FullBody, 2));
		C.Add(Make(TEXT("glasses_round_01"), EItemSlot::Accessory, 1, false, EAccessorySlot::Face));
		C.Add(Make(TEXT("glasses_square_01"), EItemSlot::Accessory, 1, false, EAccessorySlot::Face));
		C.Add(Make(TEXT("necklace_01"), EItemSlot::Accessory, 1, false, EAccessorySlot::Neck));
		C.Add(Make(TEXT("freckles_01"), EItemSlot::FaceDetail, 0));
		C.Add(Make(TEXT("lip_01"), EItemSlot::Lipstick, 0));
		return C;
	}

	FCharacterData MakeData()
	{
		FCharacterData D;
		D.CatalogVersion = TEXT("2026.12.14-1");
		D.Face.Eyes.Shape = TEXT("eyes_01");
		D.Face.Brows.Style = TEXT("brows_01");
		D.Face.Mouth.Style = TEXT("mouth_01");
		D.Hair.Style = TEXT("hair_short_01");
		D.Outfit.Top = { TEXT("top_shirt_01"), { TEXT("#222222"), TEXT("#FFFFFF") } };
		D.Pose = TEXT("idle_01");
		return D;
	}

	bool Has(const TArray<FCharacterDataError>& Errors, const TCHAR* Code, const TCHAR* Path)
	{
		return Errors.ContainsByPredicate([&](const FCharacterDataError& E) { return E.Code == FName(Code) && E.Path.StartsWith(Path); });
	}
}

BEGIN_DEFINE_SPEC(FItemCatalogSpec, "AttiresDesire.Character.ItemCatalog",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
	TStrongObjectPtr<UItemCatalog> Loaded;
	bool bLoadDone = false;
END_DEFINE_SPEC(FItemCatalogSpec)

void FItemCatalogSpec::Define()
{
	using namespace ItemCatalogTest;

	Describe("Lookup", [this]()
	{
		It("finds items by id and lists a slot sorted without retired items", [this]()
		{
			const FItemCatalog C = MakeCatalog();
			TestNotNull(TEXT("find"), C.Find(TEXT("top_tank_01")));
			TestNull(TEXT("unknown"), C.Find(TEXT("top_nope_01")));
			const TArray<const FCatalogItem*> Hair = C.ItemsInSlot(EItemSlot::Hair);
			TestEqual(TEXT("active hair"), Hair.Num(), 2);
			TestEqual(TEXT("sorted"), Hair[0]->Id, FName(TEXT("hair_long_01")));
			TestEqual(TEXT("with retired"), C.ItemsInSlot(EItemSlot::Hair, true).Num(), 4);
		});

		It("refuses to add an id twice (ids are never reused)", [this]()
		{
			FItemCatalog C = MakeCatalog();
			TestFalse(TEXT("duplicate"), C.Add(Make(TEXT("top_tank_01"), EItemSlot::Top)));
			TestFalse(TEXT("retired duplicate"), C.Add(Make(TEXT("hair_old_01"), EItemSlot::Hair)));
		});

		It("finds the slot fallback", [this]()
		{
			const FItemCatalog C = MakeCatalog();
			const FCatalogItem* Fallback = C.GetFallback(EItemSlot::Hair, TEXT("body_a"));
			TestNotNull(TEXT("hair fallback"), Fallback);
			TestEqual(TEXT("id"), Fallback ? Fallback->Id : NAME_None, FName(TEXT("hair_short_01")));
			TestNull(TEXT("top has none"), C.GetFallback(EItemSlot::Top));
			TestNull(TEXT("wrong base"), C.GetFallback(EItemSlot::Hair, TEXT("body_b")));
		});
	});

	Describe("Resolve", [this]()
	{
		It("keeps a known item", [this]()
		{
			const FResolvedItem R = MakeCatalog().Resolve(EItemSlot::Hair, TEXT("hair_long_01"), TEXT("body_a"));
			TestEqual(TEXT("resolution"), R.Resolution, EItemResolution::Found);
			TestEqual(TEXT("id"), R.Item->Id, FName(TEXT("hair_long_01")));
		});

		It("replaces a retired item by its ReplacedBy", [this]()
		{
			const FResolvedItem R = MakeCatalog().Resolve(EItemSlot::Hair, TEXT("hair_old_01"), TEXT("body_a"));
			TestEqual(TEXT("resolution"), R.Resolution, EItemResolution::Replaced);
			TestEqual(TEXT("id"), R.Item->Id, FName(TEXT("hair_long_01")));
		});

		It("follows a chain of retired items and survives a loop", [this]()
		{
			FItemCatalog C = MakeCatalog();
			C.Add(Retired(Make(TEXT("hair_older_01"), EItemSlot::Hair, 2), TEXT("hair_old_01")));
			C.Add(Retired(Make(TEXT("hair_loop_a_01"), EItemSlot::Hair, 2), TEXT("hair_loop_b_01")));
			C.Add(Retired(Make(TEXT("hair_loop_b_01"), EItemSlot::Hair, 2), TEXT("hair_loop_a_01")));
			TestEqual(TEXT("chain"), C.Resolve(EItemSlot::Hair, TEXT("hair_older_01"), TEXT("body_a")).Item->Id, FName(TEXT("hair_long_01")));
			const FResolvedItem Loop = C.Resolve(EItemSlot::Hair, TEXT("hair_loop_a_01"), TEXT("body_a"));
			TestEqual(TEXT("loop ends at the fallback"), Loop.Resolution, EItemResolution::Fallback);
			TestEqual(TEXT("loop id"), Loop.Item->Id, FName(TEXT("hair_short_01")));
		});

		It("uses the slot fallback for retired-without-replacement, unknown ids and wrong slots", [this]()
		{
			const FItemCatalog C = MakeCatalog();
			for (const TCHAR* Id : { TEXT("hair_gone_01"), TEXT("hair_from_the_future_01"), TEXT("top_tank_01") })
			{
				const FResolvedItem R = C.Resolve(EItemSlot::Hair, FName(Id), TEXT("body_a"));
				TestEqual(Id, R.Resolution, EItemResolution::Fallback);
				TestEqual(TEXT("fallback id"), R.Item->Id, FName(TEXT("hair_short_01")));
			}
		});

		It("falls back to empty in slots without a fallback", [this]()
		{
			const FResolvedItem R = MakeCatalog().Resolve(EItemSlot::Top, TEXT("top_unknown_01"), TEXT("body_a"));
			TestEqual(TEXT("resolution"), R.Resolution, EItemResolution::Empty);
			TestNull(TEXT("item"), R.Item);
		});

		It("treats an item that does not fit the base as unknown", [this]()
		{
			TestEqual(TEXT("resolution"), MakeCatalog().Resolve(EItemSlot::Top, TEXT("top_tank_01"), TEXT("body_b")).Resolution, EItemResolution::Empty);
		});
	});

	Describe("Validate CharacterData", [this]()
	{
		It("accepts a character that fits the catalog, with retired items", [this]()
		{
			const FItemCatalog C = MakeCatalog();
			FCharacterData D = MakeData();
			D.Accessories = { { TEXT("glasses_round_01"), { TEXT("#C9A227") } }, { TEXT("necklace_01"), { TEXT("#FFFFFF") } } };
			D.Face.Details = { { TEXT("freckles_01"), 0.5f } };
			D.Makeup.Lipstick = { TEXT("lip_01"), TEXT("#B0444F"), 0.7f };
			TArray<FCharacterDataError> Errors;
			TestTrue(TEXT("valid"), C.Validate(D, Errors));
			TestEqual(TEXT("no errors"), Errors.Num(), 0);
			D.Hair.Style = TEXT("hair_old_01");
			TestTrue(TEXT("retired is valid"), C.Validate(D, Errors));
		});

		It("rejects unknown ids in every kind of slot", [this]()
		{
			const FItemCatalog C = MakeCatalog();
			FCharacterData D = MakeData();
			D.Hair.Style = TEXT("hair_zzz_01");
			D.Outfit.Shoes = { TEXT("shoes_zzz_01"), { TEXT("#FFFFFF") } };
			D.Accessories = { { TEXT("acc_zzz_01"), {} } };
			D.Face.Details = { { TEXT("det_zzz_01"), 1.f } };
			TArray<FCharacterDataError> Errors;
			TestFalse(TEXT("valid"), C.Validate(D, Errors));
			TestTrue(TEXT("hair"), Has(Errors, TEXT("unknown_item"), TEXT("hair.style")));
			TestTrue(TEXT("shoes"), Has(Errors, TEXT("unknown_item"), TEXT("outfit.shoes")));
			TestTrue(TEXT("accessory"), Has(Errors, TEXT("unknown_item"), TEXT("accessories[0].id")));
			TestTrue(TEXT("detail"), Has(Errors, TEXT("unknown_item"), TEXT("face.details[0].id")));
		});

		It("rejects an item in the wrong slot", [this]()
		{
			const FItemCatalog C = MakeCatalog();
			FCharacterData D = MakeData();
			D.Outfit.Top = { TEXT("hair_short_01"), { TEXT("#222222") } };
			D.Accessories = { { TEXT("top_tank_01"), { TEXT("#222222") } } };
			TArray<FCharacterDataError> Errors;
			C.Validate(D, Errors);
			TestTrue(TEXT("top"), Has(Errors, TEXT("wrong_slot"), TEXT("outfit.top")));
			TestTrue(TEXT("accessory"), Has(Errors, TEXT("wrong_slot"), TEXT("accessories[0]")));
		});

		It("rejects an item that does not fit the base", [this]()
		{
			const FItemCatalog C = MakeCatalog();
			FCharacterData D = MakeData();
			D.Base = TEXT("body_b");
			TArray<FCharacterDataError> Errors;
			C.Validate(D, Errors);
			TestTrue(TEXT("hair"), Has(Errors, TEXT("incompatible_base"), TEXT("hair.style")));
		});

		It("checks the color count against the item's color regions", [this]()
		{
			const FItemCatalog C = MakeCatalog();
			FCharacterData D = MakeData();
			D.Outfit.Top.Colors = { TEXT("#222222") }; // shirt has 2 regions
			D.Accessories = { { TEXT("glasses_round_01"), { TEXT("#222222"), TEXT("#FFFFFF") } } }; // 1 region
			TArray<FCharacterDataError> Errors;
			C.Validate(D, Errors);
			TestTrue(TEXT("top"), Has(Errors, TEXT("wrong_color_count"), TEXT("outfit.top.colors")));
			TestTrue(TEXT("accessory"), Has(Errors, TEXT("wrong_color_count"), TEXT("accessories[0].colors")));
		});

		It("allows at most one accessory per accessory slot", [this]()
		{
			const FItemCatalog C = MakeCatalog();
			FCharacterData D = MakeData();
			D.Accessories = { { TEXT("glasses_round_01"), { TEXT("#222222") } }, { TEXT("glasses_square_01"), { TEXT("#222222") } } };
			TArray<FCharacterDataError> Errors;
			TestFalse(TEXT("valid"), C.Validate(D, Errors));
			TestTrue(TEXT("second"), Has(Errors, TEXT("too_many"), TEXT("accessories[1]")));
		});
	});

	Describe("ApplyFallbacks", [this]()
	{
		It("changes nothing for a valid character", [this]()
		{
			const FItemCatalog C = MakeCatalog();
			FCharacterData D = MakeData();
			const FString Before = FCharacterDataJson::ToJsonString(D);
			TestEqual(TEXT("changes"), C.ApplyFallbacks(D), 0);
			TestEqual(TEXT("data"), FCharacterDataJson::ToJsonString(D), Before);
		});

		It("substitutes unknown and retired ids and keeps the result valid", [this]()
		{
			const FItemCatalog C = MakeCatalog();
			FCharacterData D = MakeData();
			D.Hair.Style = TEXT("hair_old_01");                                       // retired -> hair_long_01
			D.Face.Eyes.Shape = TEXT("eyes_from_the_future_01");                      // unknown -> eyes_01 (fallback)
			D.Outfit.Top = { TEXT("top_future_01"), { TEXT("#222222") } };            // unknown, no fallback -> empty
			D.Outfit.Shoes = { TEXT("shoes_future_01"), { TEXT("#222222") } };
			D.Accessories = { { TEXT("acc_future_01"), { TEXT("#222222") } }, { TEXT("necklace_01"), { TEXT("#FFFFFF") } } };
			TArray<FString> Notes;
			TestEqual(TEXT("changes"), C.ApplyFallbacks(D, &Notes), 5);
			TestEqual(TEXT("hair"), D.Hair.Style, FString(TEXT("hair_long_01")));
			TestEqual(TEXT("eyes"), D.Face.Eyes.Shape, FString(TEXT("eyes_01")));
			TestFalse(TEXT("top empty"), D.Outfit.Top.IsSet());
			TestEqual(TEXT("top colors cleared"), D.Outfit.Top.Colors.Num(), 0);
			TestEqual(TEXT("accessories"), D.Accessories.Num(), 1);
			TestEqual(TEXT("notes"), Notes.Num(), 5);
			TArray<FCharacterDataError> Errors;
			TestTrue(TEXT("valid now"), C.Validate(D, Errors));
		});

		It("fits colors to the replacement's regions and removes accessory slot duplicates", [this]()
		{
			FItemCatalog C = MakeCatalog();
			C.Add(Retired(Make(TEXT("top_old_01"), EItemSlot::Top, 1), TEXT("top_shirt_01"))); // 1 -> 2 regions
			FCharacterData D = MakeData();
			D.Outfit.Top = { TEXT("top_old_01"), { TEXT("#AA0000") } };
			D.Accessories = { { TEXT("glasses_round_01"), { TEXT("#222222") } }, { TEXT("glasses_square_01"), { TEXT("#222222") } } };
			C.ApplyFallbacks(D);
			TestEqual(TEXT("top"), D.Outfit.Top.Id, FString(TEXT("top_shirt_01")));
			TestEqual(TEXT("colors"), D.Outfit.Top.Colors.Num(), 2);
			TestEqual(TEXT("kept"), D.Outfit.Top.Colors[0], FString(TEXT("#AA0000")));
			TestEqual(TEXT("padded with the region default"), D.Outfit.Top.Colors[1], FString(TEXT("#222233")));
			TestEqual(TEXT("one glasses"), D.Accessories.Num(), 1);
		});

		It("drops top and bottom when a substitution produces a full-body item", [this]()
		{
			FItemCatalog C = MakeCatalog();
			C.Add(Retired(Make(TEXT("fullbody_old_01"), EItemSlot::FullBody, 2), TEXT("fullbody_dress_01")));
			FCharacterData D = MakeData();
			D.Outfit.FullBody = { TEXT("fullbody_old_01"), { TEXT("#111111"), TEXT("#222222") } };
			C.ApplyFallbacks(D);
			TestEqual(TEXT("full body"), D.Outfit.FullBody.Id, FString(TEXT("fullbody_dress_01")));
			TestFalse(TEXT("top removed"), D.Outfit.Top.IsSet());
		});
	});

	Describe("Item catalog from assets (Asset Manager)", [this]()
	{
		LatentIt("loads the M0 placeholder items async by primary asset type", [this](const FDoneDelegate& Done)
		{
			Loaded.Reset(NewObject<UItemCatalog>());
			bLoadDone = false;
			Loaded->LoadAsync(FOnItemCatalogLoaded::CreateLambda([this, Done](bool bSuccess)
			{
				bLoadDone = true;
				TestTrue(TEXT("success"), bSuccess);
				TestTrue(TEXT("loaded"), Loaded->IsLoaded());
				const FItemCatalog& C = Loaded->GetData();
				TestNotNull(TEXT("hair_short_01"), C.Find(TEXT("hair_short_01")));
				TestNotNull(TEXT("hair_ponytail_01"), C.Find(TEXT("hair_ponytail_01")));
				const FCatalogItem* Top = C.Find(TEXT("top_tank_01"));
				if (TestNotNull(TEXT("top_tank_01"), Top))
				{
					TestEqual(TEXT("slot"), Top->Slot, EItemSlot::Top);
					TestEqual(TEXT("regions (main, trim: M1 region masks)"), Top->ColorRegions.Num(), 2);
					TestTrue(TEXT("fits body_a"), Top->FitsBase(TEXT("body_a")));
				}
				const FCatalogItem* HairFallback = C.GetFallback(EItemSlot::Hair, TEXT("body_a"));
				TestEqual(TEXT("hair fallback"), HairFallback ? HairFallback->Id : NAME_None, FName(TEXT("hair_short_01")));
				TestFalse(TEXT("catalog version"), C.Version.IsEmpty());
				TestNotNull(TEXT("definition"), Loaded->FindDefinition(TEXT("top_tank_01")));
				Done.Execute();
			}));
		});
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
