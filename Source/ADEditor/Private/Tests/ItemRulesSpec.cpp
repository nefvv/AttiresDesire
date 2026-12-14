#include "ItemBudget.h"
#include "ItemRules.h"
#include "ItemValidation.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace ItemRulesTest
{
	FCatalogItem Make(const TCHAR* Id, EItemSlot Slot, bool bFallback = false)
	{
		FCatalogItem Item;
		Item.Id = FName(Id);
		Item.Slot = Slot;
		Item.Bases = { FName(TEXT("body_a")) };
		FColorRegion Region;
		Region.Name = TEXT("main");
		Item.ColorRegions = { Region };
		Item.bSlotFallback = bFallback;
		return Item;
	}

	bool Mentions(const TArray<FString>& Problems, const TCHAR* Text)
	{
		return Problems.ContainsByPredicate([&](const FString& P) { return P.Contains(Text); });
	}

	bool Mentions(const TArray<FItemProblem>& Problems, const TCHAR* Text, bool bWarning = false)
	{
		return Problems.ContainsByPredicate([&](const FItemProblem& P) { return P.Text.Contains(Text) && P.bWarning == bWarning; });
	}

	TSet<FName> Ledger(std::initializer_list<const TCHAR*> Ids)
	{
		TSet<FName> Out;
		for (const TCHAR* Id : Ids) { Out.Add(FName(Id)); }
		return Out;
	}
}

BEGIN_DEFINE_SPEC(FItemRulesSpec, "AttiresDesire.Editor.ItemRules",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
END_DEFINE_SPEC(FItemRulesSpec)

void FItemRulesSpec::Define()
{
	using namespace ItemRulesTest;

	Describe("Naming", [this]()
	{
		It("accepts <slot>_<name>_<nn> ids and free names for non-outfit slots", [this]()
		{
			TestEqual(TEXT("top"), ItemRules::CheckIdNaming(TEXT("top_tank_01"), EItemSlot::Top).Num(), 0);
			TestEqual(TEXT("hair"), ItemRules::CheckIdNaming(TEXT("hair_short_01"), EItemSlot::Hair).Num(), 0);
			TestEqual(TEXT("accessory"), ItemRules::CheckIdNaming(TEXT("glasses_round_01"), EItemSlot::Accessory).Num(), 0);
			TestEqual(TEXT("eyes"), ItemRules::CheckIdNaming(TEXT("eyes_02"), EItemSlot::Eyes).Num(), 0);
		});

		It("rejects bad formats and wrong slot prefixes", [this]()
		{
			TestTrue(TEXT("upper case"), Mentions(ItemRules::CheckIdNaming(TEXT("Top_Tank_01"), EItemSlot::Top), TEXT("not a valid id")));
			TestTrue(TEXT("no number"), Mentions(ItemRules::CheckIdNaming(TEXT("top_tank"), EItemSlot::Top), TEXT("two-digit")));
			TestTrue(TEXT("one digit"), Mentions(ItemRules::CheckIdNaming(TEXT("top_tank_1"), EItemSlot::Top), TEXT("two-digit")));
			TestTrue(TEXT("double underscore"), Mentions(ItemRules::CheckIdNaming(TEXT("top__tank_01"), EItemSlot::Top), TEXT("single")));
			TestTrue(TEXT("prefix"), Mentions(ItemRules::CheckIdNaming(TEXT("hair_short_01"), EItemSlot::Top), TEXT("must start with 'top_'")));
		});

		It("derives the mesh name from the id", [this]()
		{
			TestEqual(TEXT("simple"), ItemRules::ExpectedMeshName(TEXT("top_tank_01")), FString(TEXT("SK_Top_Tank01")));
			TestEqual(TEXT("multi word"), ItemRules::ExpectedMeshName(TEXT("top_hoodie_big_02")), FString(TEXT("SK_Top_HoodieBig02")));
			TestEqual(TEXT("two parts"), ItemRules::ExpectedMeshName(TEXT("eyes_02")), FString(TEXT("SK_Eyes02")));
		});

		It("checks the folder and asset names", [this]()
		{
			const FCatalogItem Item = Make(TEXT("top_tank_01"), EItemSlot::Top);
			const FString Folder = TEXT("/Game/AttiresDesire/Items/Top/top_tank_01");
			const TArray<FNamedAsset> Good = { { TEXT("DA_top_tank_01"), TEXT("ItemDefinition") }, { TEXT("SK_Top_Tank01"), TEXT("SkeletalMesh") },
				{ TEXT("MI_Top_Tank01"), TEXT("MaterialInstanceConstant") }, { TEXT("MI_Top_Tank01_Trim"), TEXT("MaterialInstanceConstant") }, { TEXT("T_Top_Tank01_M"), TEXT("Texture2D") } };
			TestEqual(TEXT("good"), ItemRules::CheckAssetNaming(Item, Folder, Good).Num(), 0);

			TestTrue(TEXT("folder"), Mentions(ItemRules::CheckAssetNaming(Item, TEXT("/Game/AttiresDesire/Items/Tops/top_tank_01"), Good), TEXT("expected folder")));
			TestTrue(TEXT("DA"), Mentions(ItemRules::CheckAssetNaming(Item, Folder, { { TEXT("DA_tank"), TEXT("ItemDefinition") } }), TEXT("DA_top_tank_01")));
			TestTrue(TEXT("SK"), Mentions(ItemRules::CheckAssetNaming(Item, Folder, { { TEXT("SK_Tank"), TEXT("SkeletalMesh") } }), TEXT("SK_Top_Tank01")));
			TestTrue(TEXT("MI"), Mentions(ItemRules::CheckAssetNaming(Item, Folder, { { TEXT("Tank_Mat"), TEXT("MaterialInstanceConstant") } }), TEXT("MI_Top_Tank01")));
			TestTrue(TEXT("T"), Mentions(ItemRules::CheckAssetNaming(Item, Folder, { { TEXT("T_Top_Tank01_Color"), TEXT("Texture2D") } }), TEXT("<BC|M|N>")));
		});
	});

	Describe("Fields", [this]()
	{
		It("accepts a complete item", [this]()
		{
			TestEqual(TEXT("problems"), ItemRules::CheckFields(Make(TEXT("top_tank_01"), EItemSlot::Top)).Num(), 0);
		});

		It("rejects broken slot, base and color region data", [this]()
		{
			FCatalogItem Acc = Make(TEXT("glasses_round_01"), EItemSlot::Accessory);
			TestTrue(TEXT("accessory slot missing"), Mentions(ItemRules::CheckFields(Acc), TEXT("needs an AccessorySlot")));
			FCatalogItem Top = Make(TEXT("top_tank_01"), EItemSlot::Top);
			Top.AccessorySlot = EAccessorySlot::Face;
			TestTrue(TEXT("accessory slot on a top"), Mentions(ItemRules::CheckFields(Top), TEXT("only for accessories")));
			Top = Make(TEXT("top_tank_01"), EItemSlot::Top);
			Top.Bases.Reset();
			TestTrue(TEXT("no bases"), Mentions(ItemRules::CheckFields(Top), TEXT("CompatibleBases is empty")));
			Top = Make(TEXT("top_tank_01"), EItemSlot::Top);
			Top.ColorRegions.Reset();
			TestTrue(TEXT("no regions"), Mentions(ItemRules::CheckFields(Top), TEXT("1-3 color regions")));
			Top = Make(TEXT("top_tank_01"), EItemSlot::Top);
			const FColorRegion Region = Top.ColorRegions[0]; Top.ColorRegions.Add(Region); Top.ColorRegions.Add(Region);
			TestTrue(TEXT("duplicate region names"), Mentions(ItemRules::CheckFields(Top), TEXT("unique")));
			Top.ColorRegions.Add(Region);
			TestTrue(TEXT("4 regions"), Mentions(ItemRules::CheckFields(Top), TEXT("at most 3")));
		});

		It("rejects inconsistent retired fields", [this]()
		{
			FCatalogItem Item = Make(TEXT("top_tank_01"), EItemSlot::Top);
			Item.ReplacedBy = TEXT("top_shirt_01");
			TestTrue(TEXT("ReplacedBy on active item"), Mentions(ItemRules::CheckFields(Item), TEXT("not retired")));
			Item = Make(TEXT("top_tank_01"), EItemSlot::Top, true);
			Item.bRetired = true;
			TestTrue(TEXT("retired fallback"), Mentions(ItemRules::CheckFields(Item), TEXT("retired item cannot be the slot fallback")));
		});
	});

	Describe("Budgets (spec §7.4)", [this]()
	{
		FItemStats Ok;
		Ok.Triangles = 4680; Ok.Sections = 1; Ok.Bones = 53; Ok.LodCount = 2; Ok.TextureKB = 100;

		It("accepts items within budget, also exactly at the limit", [this, Ok]()
		{
			TestEqual(TEXT("top"), ItemRules::CheckBudget(EItemSlot::Top, true, Ok).Num(), 0);
			FItemStats AtLimit = Ok;
			AtLimit.Triangles = ItemBudgets::ForSlot(EItemSlot::Top).MaxTriangles;
			TestEqual(TEXT("limit"), ItemRules::CheckBudget(EItemSlot::Top, true, AtLimit).Num(), 0);
		});

		It("fails triangle overruns per slot", [this, Ok]()
		{
			struct FCase { EItemSlot Slot; int32 Limit; };
			for (const FCase& Case : { FCase{ EItemSlot::Hair, 20000 }, FCase{ EItemSlot::Top, 15000 }, FCase{ EItemSlot::Outerwear, 15000 }, FCase{ EItemSlot::FullBody, 15000 },
				FCase{ EItemSlot::Bottom, 10000 }, FCase{ EItemSlot::Shoes, 6000 }, FCase{ EItemSlot::Legwear, 4000 }, FCase{ EItemSlot::Accessory, 4000 } })
			{
				FItemStats Over = Ok;
				Over.Triangles = Case.Limit + 1;
				TestTrue(*ItemSlots::FolderName(Case.Slot), Mentions(ItemRules::CheckBudget(Case.Slot, true, Over), TEXT("triangles exceed")));
			}
		});

		It("fails section, bone and texture overruns and missing LOD1", [this, Ok]()
		{
			FItemStats S = Ok; S.Sections = 3;
			TestTrue(TEXT("sections"), Mentions(ItemRules::CheckBudget(EItemSlot::Top, true, S), TEXT("mesh sections")));
			S = Ok; S.Bones = 161;
			TestTrue(TEXT("bones"), Mentions(ItemRules::CheckBudget(EItemSlot::Top, true, S), TEXT("bones exceed")));
			S = Ok; S.TextureKB = 33 * 1024;
			TestTrue(TEXT("textures"), Mentions(ItemRules::CheckBudget(EItemSlot::Top, true, S), TEXT("KB of textures")));
			S = Ok; S.LodCount = 1;
			TestTrue(TEXT("LOD1"), Mentions(ItemRules::CheckBudget(EItemSlot::Top, true, S), TEXT("LOD0 and LOD1")));
		});

		It("needs a mesh for mesh slots and rejects meshes in parameter slots", [this, Ok]()
		{
			TestTrue(TEXT("no mesh"), Mentions(ItemRules::CheckBudget(EItemSlot::Top, false, FItemStats()), TEXT("needs a skeletal mesh")));
			TestEqual(TEXT("eyes without mesh"), ItemRules::CheckBudget(EItemSlot::Eyes, false, FItemStats()).Num(), 0);
			TestTrue(TEXT("eyes with mesh"), Mentions(ItemRules::CheckBudget(EItemSlot::Eyes, true, Ok), TEXT("no mesh budget")));
		});
	});

	Describe("Catalog rules", [this]()
	{
		It("accepts a consistent catalog", [this]()
		{
			TArray<FCatalogItem> Items = { Make(TEXT("hair_a_01"), EItemSlot::Hair, true), Make(TEXT("hair_b_01"), EItemSlot::Hair), Make(TEXT("top_a_01"), EItemSlot::Top) };
			TestEqual(TEXT("problems"), ItemRules::CheckCatalog(Items, Ledger({ TEXT("hair_a_01"), TEXT("hair_b_01"), TEXT("top_a_01") })).Num(), 0);
		});

		It("fails a duplicated ItemId", [this]()
		{
			TArray<FCatalogItem> Items = { Make(TEXT("hair_a_01"), EItemSlot::Hair, true), Make(TEXT("hair_a_01"), EItemSlot::Hair) };
			TestTrue(TEXT("dup"), Mentions(ItemRules::CheckCatalog(Items, Ledger({ TEXT("hair_a_01") })), TEXT("defined more than once")));
		});

		It("fails an id that was released but deleted, and reuse of a retired id by another item", [this]()
		{
			TArray<FCatalogItem> Items = { Make(TEXT("hair_a_01"), EItemSlot::Hair, true) };
			const TArray<FItemProblem> Problems = ItemRules::CheckCatalog(Items, Ledger({ TEXT("hair_a_01"), TEXT("hair_deleted_01") }));
			TestTrue(TEXT("deleted"), Mentions(Problems, TEXT("hair_deleted_01")));
			FCatalogItem Retired = Make(TEXT("hair_old_01"), EItemSlot::Hair);
			Retired.bRetired = true;
			Items = { Make(TEXT("hair_a_01"), EItemSlot::Hair, true), Retired, Make(TEXT("hair_old_01"), EItemSlot::Hair) };
			TestTrue(TEXT("reuse"), Mentions(ItemRules::CheckCatalog(Items, Ledger({ TEXT("hair_a_01"), TEXT("hair_old_01") })), TEXT("defined more than once")));
		});

		It("warns about ids missing from the ledger", [this]()
		{
			TArray<FCatalogItem> Items = { Make(TEXT("hair_a_01"), EItemSlot::Hair, true) };
			TestTrue(TEXT("warning"), Mentions(ItemRules::CheckCatalog(Items, Ledger({})), TEXT("not in Schema/item-ids.json"), true));
		});

		It("checks ReplacedBy: must exist, same slot, no loop", [this]()
		{
			auto Retired = [](const TCHAR* Id, EItemSlot Slot, const TCHAR* By) { FCatalogItem I = Make(Id, Slot); I.bRetired = true; I.ReplacedBy = FName(By); return I; };
			const TSet<FName> L = Ledger({ TEXT("hair_a_01"), TEXT("hair_old_01"), TEXT("top_a_01") });
			TestTrue(TEXT("missing target"), Mentions(ItemRules::CheckCatalog({ Make(TEXT("hair_a_01"), EItemSlot::Hair, true), Retired(TEXT("hair_old_01"), EItemSlot::Hair, TEXT("hair_nope_01")) }, L), TEXT("is not in the catalog")));
			TestTrue(TEXT("other slot"), Mentions(ItemRules::CheckCatalog({ Make(TEXT("hair_a_01"), EItemSlot::Hair, true), Make(TEXT("top_a_01"), EItemSlot::Top), Retired(TEXT("hair_old_01"), EItemSlot::Hair, TEXT("top_a_01")) }, L), TEXT("another slot")));
			TestTrue(TEXT("loop"), Mentions(ItemRules::CheckCatalog({ Make(TEXT("hair_a_01"), EItemSlot::Hair, true), Retired(TEXT("hair_old_01"), EItemSlot::Hair, TEXT("hair_older_01")), Retired(TEXT("hair_older_01"), EItemSlot::Hair, TEXT("hair_old_01")) }, L), TEXT("loops")));
			const TArray<FItemProblem> NoReplacement = ItemRules::CheckCatalog({ Make(TEXT("hair_a_01"), EItemSlot::Hair, true), Retired(TEXT("hair_old_01"), EItemSlot::Hair, TEXT("")) }, Ledger({ TEXT("hair_a_01"), TEXT("hair_old_01") }));
			TestEqual(TEXT("retired without replacement is allowed"), NoReplacement.Num(), 0);
		});

		It("checks fallbacks: at most one per slot, required slots need one", [this]()
		{
			const TSet<FName> L = Ledger({ TEXT("hair_a_01"), TEXT("hair_b_01") });
			TestTrue(TEXT("two fallbacks"), Mentions(ItemRules::CheckCatalog({ Make(TEXT("hair_a_01"), EItemSlot::Hair, true), Make(TEXT("hair_b_01"), EItemSlot::Hair, true) }, L), TEXT("exactly one is allowed")));
			TestTrue(TEXT("required slot without"), Mentions(ItemRules::CheckCatalog({ Make(TEXT("hair_a_01"), EItemSlot::Hair), Make(TEXT("hair_b_01"), EItemSlot::Hair) }, L), TEXT("has no fallback item")));
			TestEqual(TEXT("optional slot without"), ItemRules::CheckCatalog({ Make(TEXT("top_a_01"), EItemSlot::Top) }, Ledger({ TEXT("top_a_01") })).Num(), 0);
		});
	});

	Describe("Item assets", [this]()
	{
		It("passes every validator rule for the placeholder items", [this]()
		{
			const TArray<UItemDefinition*> All = ItemValidation::LoadAllDefinitions();
			TestTrue(TEXT("items found"), All.Num() >= 3);
			for (UItemDefinition* Item : All)
			{
				for (const FItemProblem& Problem : ItemValidation::ValidateDefinition(*Item, All))
				{
					if (Problem.bWarning) { AddWarning(FString::Printf(TEXT("%s: %s"), *Item->ItemId.ToString(), *Problem.Text)); }
					else { AddError(FString::Printf(TEXT("%s: %s"), *Item->ItemId.ToString(), *Problem.Text)); }
				}
			}
		});

		It("records stats that match the measured mesh", [this]()
		{
			for (UItemDefinition* Item : ItemValidation::LoadAllDefinitions())
			{
				USkeletalMesh* Mesh = Item->Mesh.LoadSynchronous();
				if (!TestNotNull(*Item->ItemId.ToString(), Mesh)) { continue; }
				const FItemStats Measured = ItemValidation::MeasureMesh(*Mesh);
				TestTrue(TEXT("has triangles"), Measured.Triangles > 0);
				TestEqual(*FString::Printf(TEXT("%s triangles"), *Item->ItemId.ToString()), Item->Stats.Triangles, Measured.Triangles);
				TestEqual(*FString::Printf(TEXT("%s LODs"), *Item->ItemId.ToString()), Measured.LodCount, 2);
			}
		});
	});

	Describe("MissingBodyMorphs (D17, D36: items carry the body slider morphs)", [this]()
	{
		const FName Chest(TEXT("chest_max")), Hips(TEXT("hips_max")), Weight(TEXT("weight_max"));
		TMap<FName, TArray<FVector3f>> Body;
		Body.Add(Chest, { FVector3f(0, 0, 120), FVector3f(5, 0, 121) });
		Body.Add(Hips, { FVector3f(0, 0, 85) });
		Body.Add(Weight, { FVector3f(0, 0, 120), FVector3f(0, 0, 85), FVector3f(0, 0, 150) });
		const TArray<FVector3f> Top = { FVector3f(0, 0, 119.5f), FVector3f(0, 0, 100) };
		const TArray<FVector3f> Hair = { FVector3f(0, 0, 150.8f) };

		It("requires every morph that moves the body next to the item", [this, Body, Top]()
		{
			TestEqual(TEXT("a top with no morphs lacks chest and weight (hips are 15 cm below its lowest vertex)"),
				ItemRules::MissingBodyMorphs(Body, Top, {}), TArray<FName>({ FName(TEXT("chest_max")), FName(TEXT("weight_max")) }));
		});
		It("is satisfied by an item that carries them", [this, Body, Top]()
		{
			TestEqual(TEXT("nothing missing"), ItemRules::MissingBodyMorphs(Body, Top, { FName(TEXT("chest_max")), FName(TEXT("weight_max")) }).Num(), 0);
		});
		It("exempts the morphs that don't reach the item (computed, not listed): no chest or hips on hair", [this, Body, Hair]()
		{
			TestEqual(TEXT("hair needs only the weight morph (it moves the head)"), ItemRules::MissingBodyMorphs(Body, Hair, {}), TArray<FName>({ FName(TEXT("weight_max")) }));
		});
		It("uses the reach distance", [this, Body]()
		{
			const TArray<FVector3f> Near = { FVector3f(0, 0, 121.4f) };
			const TArray<FVector3f> Far = { FVector3f(0, 0, 122.0f) };
			TestEqual(TEXT("1.4 cm from a moved vertex is reached"), ItemRules::MissingBodyMorphs(Body, Near, { FName(TEXT("weight_max")) }), TArray<FName>({ FName(TEXT("chest_max")) }));
			TestEqual(TEXT("2 cm from a moved vertex is not"), ItemRules::MissingBodyMorphs(Body, Far, { FName(TEXT("weight_max")) }).Num(), 0);
		});
		It("an item without vertices requires nothing", [this, Body]()
		{
			TestEqual(TEXT("empty"), ItemRules::MissingBodyMorphs(Body, {}, {}).Num(), 0);
		});
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
