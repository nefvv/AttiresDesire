#include "CharacterApply.h"
#include "CharacterDataJson.h"
#include "HAL/FileManager.h"
#include "ItemCatalog.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace ApplyTest
{
	FCatalogItem Make(const TCHAR* Id, EItemSlot Slot, int32 Regions, EAccessorySlot Accessory = EAccessorySlot::None)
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
			Region.DefaultColor = FColor(10 + i, 20 + i, 30 + i);
			Item.ColorRegions.Add(Region);
		}
		return Item;
	}

	FCharacterData Base()
	{
		FCharacterData D;
		D.Body.Add(TEXT("height"), 0.5f);
		D.Hair.Style = TEXT("hair_short_01");
		D.Outfit.Top = { TEXT("top_tank_01"), { TEXT("#102030"), TEXT("#405060") } };
		return D;
	}

	TArray<FString> FixtureFiles()
	{
		TArray<FString> Files;
		IFileManager::Get().FindFiles(Files, *(FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Schema") / TEXT("fixtures") / TEXT("valid")) / TEXT("*.json")), true, false);
		return Files;
	}
}

BEGIN_DEFINE_SPEC(FCharacterApplySpec, "AttiresDesire.Character.CharacterApply",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
END_DEFINE_SPEC(FCharacterApplySpec)

void FCharacterApplySpec::Define()
{
	Describe("sRGB colors", [this]()
	{
		It("converts #RRGGBB from sRGB to linear", [this]()
		{
			FLinearColor C;
			TestTrue(TEXT("white parses"), CharacterColors::ParseSrgb(TEXT("#FFFFFF"), C));
			TestTrue(TEXT("white is 1"), C.Equals(FLinearColor(1.f, 1.f, 1.f, 1.f), 1e-5f));
			TestTrue(TEXT("black parses"), CharacterColors::ParseSrgb(TEXT("#000000"), C));
			TestTrue(TEXT("black is 0"), C.Equals(FLinearColor(0.f, 0.f, 0.f, 1.f), 1e-5f));
			// sRGB 128 = 0.2158605 linear (exact transfer curve), 0x33 = 51 -> 0.0331048.
			TestTrue(TEXT("#808080 parses"), CharacterColors::ParseSrgb(TEXT("#808080"), C));
			TestEqual(TEXT("#80 -> linear"), C.R, 0.2158605f, 1e-4f);
			TestTrue(TEXT("#336699 parses"), CharacterColors::ParseSrgb(TEXT("#336699"), C));
			TestEqual(TEXT("#33 -> linear"), C.R, 0.0331048f, 1e-4f);
			TestEqual(TEXT("#66 -> linear"), C.G, 0.1328683f, 1e-4f);
			TestEqual(TEXT("#99 -> linear"), C.B, 0.3185468f, 1e-4f);
			TestEqual(TEXT("alpha 1 = region set"), C.A, 1.f);
		});

		It("rejects anything but upper-case #RRGGBB", [this]()
		{
			FLinearColor C(0.25f, 0.5f, 0.75f, 1.f);
			for (const TCHAR* Bad : { TEXT(""), TEXT("FF0000"), TEXT("#ff0000"), TEXT("#FF00"), TEXT("#FF000000"), TEXT("#GG0000"), TEXT("red") })
			{
				TestFalse(Bad, CharacterColors::ParseSrgb(Bad, C));
			}
			TestEqual(TEXT("untouched on failure"), C.G, 0.5f);
		});
	});

	Describe("color table", [this]()
	{
		It("maps skin, eyes, brows, hair and item regions to material groups", [this]()
		{
			FCharacterData D = ApplyTest::Base();
			D.Skin.Tone = TEXT("#FF0000");
			D.Face.Eyes.IrisLeft = TEXT("#00FF00");
			D.Face.Eyes.IrisRight = TEXT("#0000FF");
			D.Hair.Color = TEXT("#FFFFFF");
			D.Hair.Highlight = TEXT("#000000");
			const CharacterColors::FColorTable T = CharacterColors::BuildTable(D, nullptr);

			const CharacterColors::FRegionColors* Skin = T.Find(CharacterColors::Skin);
			if (TestNotNull(TEXT("skin"), Skin)) { TestEqual(TEXT("skin regions"), Skin->Num, 1); TestTrue(TEXT("skin red"), Skin->Colors[0].Equals(FLinearColor(1, 0, 0, 1))); }
			const CharacterColors::FRegionColors* Eyes = T.Find(CharacterColors::Eyes);
			if (TestNotNull(TEXT("eyes"), Eyes)) { TestEqual(TEXT("iris left, right"), Eyes->Num, 2); TestTrue(TEXT("left green"), Eyes->Colors[0].Equals(FLinearColor(0, 1, 0, 1))); TestTrue(TEXT("right blue"), Eyes->Colors[1].Equals(FLinearColor(0, 0, 1, 1))); }
			const CharacterColors::FRegionColors* Hair = T.Find(CharacterColors::Hair);
			if (TestNotNull(TEXT("hair"), Hair)) { TestEqual(TEXT("color, highlight"), Hair->Num, 2); TestTrue(TEXT("highlight black"), Hair->Colors[1].Equals(FLinearColor(0, 0, 0, 1))); }
			TestNotNull(TEXT("brows"), T.Find(CharacterColors::Brows));
			const CharacterColors::FRegionColors* Top = T.Find(CharacterColors::GroupForSlot(EItemSlot::Top));
			if (TestNotNull(TEXT("top"), Top)) { TestEqual(TEXT("top regions"), Top->Num, 2); }
			TestNull(TEXT("no bottom worn"), T.Find(CharacterColors::GroupForSlot(EItemSlot::Bottom)));
		});

		It("gives every slot its own group and keeps hair, eyes and brows apart from items", [this]()
		{
			TSet<int32> Groups;
			for (int32 Slot = 0; Slot <= static_cast<int32>(EItemSlot::Pose); ++Slot)
			{
				if (static_cast<EItemSlot>(Slot) != EItemSlot::Accessory)
				{
					bool bAlready = false;
					Groups.Add(CharacterColors::GroupForSlot(static_cast<EItemSlot>(Slot)), &bAlready);
					TestFalse(*FString::Printf(TEXT("slot %d has its own group"), Slot), bAlready);
				}
			}
			TestEqual(TEXT("hair"), CharacterColors::GroupForSlot(EItemSlot::Hair), CharacterColors::Hair);
			TestEqual(TEXT("eyes"), CharacterColors::GroupForSlot(EItemSlot::Eyes), CharacterColors::Eyes);
			TestNotEqual(TEXT("accessory slots differ"), CharacterColors::GroupForSlot(EItemSlot::Accessory, EAccessorySlot::Head), CharacterColors::GroupForSlot(EItemSlot::Accessory, EAccessorySlot::Neck));
			TestTrue(TEXT("0 stays free (untinted materials)"), !Groups.Contains(0));
		});

		It("puts accessory colors in the group of their accessory slot", [this]()
		{
			FItemCatalog Catalog;
			Catalog.Add(ApplyTest::Make(TEXT("glasses_round_01"), EItemSlot::Accessory, 1, EAccessorySlot::Face));
			FCharacterData D = ApplyTest::Base();
			D.Accessories.Add({ TEXT("glasses_round_01"), { TEXT("#C9A227") } });
			const CharacterColors::FColorTable T = CharacterColors::BuildTable(D, &Catalog);
			TestNotNull(TEXT("face accessory group"), T.Find(CharacterColors::GroupForSlot(EItemSlot::Accessory, EAccessorySlot::Face)));
			TestNull(TEXT("left out without a catalog"), CharacterColors::BuildTable(D, nullptr).Find(CharacterColors::GroupForSlot(EItemSlot::Accessory, EAccessorySlot::Face)));
		});
	});

	Describe("diff", [this]()
	{
		It("is empty for equal data, and missing sliders count as 0.5", [this]()
		{
			FCharacterData A = ApplyTest::Base();
			FCharacterData B = A;
			B.Body.Reset();
			TestTrue(TEXT("same"), CharacterApply::Diff(A, A).IsEmpty());
			TestTrue(TEXT("height 0.5 vs missing"), CharacterApply::Diff(A, B).IsEmpty());
		});

		It("treats a color change as material parameters only", [this]()
		{
			FCharacterData A = ApplyTest::Base();
			for (int32 Case = 0; Case < 6; ++Case)
			{
				FCharacterData B = A;
				switch (Case)
				{
				case 0: B.Skin.Tone = TEXT("#112233"); break;
				case 1: B.Face.Eyes.IrisRight = TEXT("#112233"); break;
				case 2: B.Hair.Highlight = TEXT("#112233"); break;
				case 3: B.Outfit.Top.Colors[1] = TEXT("#112233"); break;
				case 4: B.Face.Brows.Color = TEXT("#112233"); break;
				default: B.Hair.Color = TEXT("#112233"); break;
				}
				const FCharacterDiff Diff = CharacterApply::Diff(A, B);
				TestTrue(*FString::Printf(TEXT("case %d: colors"), Case), Diff.bColors);
				TestTrue(*FString::Printf(TEXT("case %d: nothing else"), Case), Diff.Sliders.IsEmpty() && Diff.Items.IsEmpty() && !Diff.bOther);
				TestFalse(*FString::Printf(TEXT("case %d: no rebuild"), Case), Diff.NeedsRebuild());
			}
		});

		It("treats a slider change as morph weights only", [this]()
		{
			FCharacterData A = ApplyTest::Base();
			FCharacterData B = A;
			B.Body[TEXT("height")] = 0.9f;
			B.Body.Add(TEXT("weight"), 0.1f);
			const FCharacterDiff Diff = CharacterApply::Diff(A, B);
			TestEqual(TEXT("two sliders"), Diff.Sliders.Num(), 2);
			TestTrue(TEXT("nothing else"), !Diff.bColors && Diff.Items.IsEmpty() && !Diff.bOther);
			TestFalse(TEXT("no rebuild"), Diff.NeedsRebuild());
			B = A;
			B.Body[TEXT("height")] = 0.50001f;
			TestTrue(TEXT("below the tolerance is no change"), CharacterApply::Diff(A, B).IsEmpty());
		});

		It("treats only item ids as rebuilds", [this]()
		{
			FCharacterData A = ApplyTest::Base();
			FCharacterData B = A;
			B.Hair.Style = TEXT("hair_ponytail_01");
			B.Outfit.Shoes.Id = TEXT("shoes_boot_01");
			const FCharacterDiff Diff = CharacterApply::Diff(A, B);
			TestEqual(TEXT("two slots"), Diff.Items.Num(), 2);
			TestTrue(TEXT("rebuild"), Diff.NeedsRebuild());
			TestTrue(TEXT("hair listed"), Diff.Items.ContainsByPredicate([](const TPair<EItemSlot, FString>& E) { return E.Key == EItemSlot::Hair && E.Value == TEXT("hair_ponytail_01"); }));
			B = A;
			B.Outfit.Top.Id.Reset();
			B.Outfit.Top.Colors.Reset();
			const FCharacterDiff Off = CharacterApply::Diff(A, B);
			TestEqual(TEXT("top off"), Off.Items.Num(), 1);
			TestTrue(TEXT("and its colors"), Off.bColors);
		});

		It("keeps what is not rendered yet out of the rebuild and the color path", [this]()
		{
			FCharacterData A = ApplyTest::Base();
			FCharacterData B = A;
			B.Face.Sliders.Add(TEXT("jaw"), 0.9f);
			B.Makeup.Lipstick = { TEXT("lip_01"), TEXT("#B0444F"), 0.7f };
			B.Accessories.Add({ TEXT("glasses_round_01"), { TEXT("#C9A227") } });
			const FCharacterDiff Diff = CharacterApply::Diff(A, B);
			TestTrue(TEXT("other"), Diff.bOther);
			TestFalse(TEXT("no rebuild"), Diff.NeedsRebuild());
			TestTrue(TEXT("no sliders / colors"), Diff.Sliders.IsEmpty() && !Diff.bColors);
		});

		It("finds nothing to do between a valid fixture and itself", [this]()
		{
			const TArray<FString> Files = ApplyTest::FixtureFiles();
			TestTrue(TEXT("fixtures found"), Files.Num() >= 4);
			for (const FString& File : Files)
			{
				FString Text;
				FCharacterData D;
				TArray<FCharacterDataError> Errors;
				const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Schema") / TEXT("fixtures") / TEXT("valid") / File);
				if (TestTrue(*FString::Printf(TEXT("%s loads"), *File), FFileHelper::LoadFileToString(Text, *Path) && FCharacterDataJson::Load(Text, D, Errors)))
				{
					TestTrue(*FString::Printf(TEXT("%s: diff against itself is empty"), *File), CharacterApply::Diff(D, D).IsEmpty());
				}
			}
		});
	});
}

#endif
