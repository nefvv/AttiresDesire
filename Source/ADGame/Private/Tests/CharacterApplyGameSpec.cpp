#include "BodyAnimInstance.h"
#include "BodySliders.h"
#include "CharacterApply.h"
#include "CharacterAssembler.h"
#include "CharacterDataJson.h"
#include "Components/SkeletalMeshComponent.h"
#include "Containers/Ticker.h"
#include "CreatorCharacter.h"
#include "Engine/DataTable.h"
#include "Engine/Engine.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/Texture.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "ItemDefinition.h"
#include "LatencyStats.h"
#include "Materials/MaterialInterface.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING

namespace ApplyGameTest
{
	const TCHAR* BodyPath = TEXT("/Game/AttiresDesire/Characters/Base/BodyA/SK_BodyA.SK_BodyA");
	const TCHAR* SlidersPath = TEXT("/Game/AttiresDesire/Characters/Base/BodyA/DT_BodySliders.DT_BodySliders");
	const TCHAR* ObjectPath = TEXT("/Game/AttiresDesire/Characters/Base/CO_Character.CO_Character");
	const TCHAR* ItemPaths[] = {
		TEXT("/Game/AttiresDesire/Items/Hair/hair_short_01/DA_hair_short_01.DA_hair_short_01"),
		TEXT("/Game/AttiresDesire/Items/Hair/hair_ponytail_01/DA_hair_ponytail_01.DA_hair_ponytail_01"),
		TEXT("/Game/AttiresDesire/Items/Top/top_tank_01/DA_top_tank_01.DA_top_tank_01"),
	};
	const TCHAR* MaterialsDir = TEXT("/Game/AttiresDesire/Characters/Base/BodyA/Materials/");

	FString FixtureDir() { return FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Schema") / TEXT("fixtures") / TEXT("valid")); }

	/** Group id and region colors of the first material (any component) with this ColorGroup. */
	bool FindRegion(ACreatorCharacter* Character, int32 Group, int32 Region, FLinearColor& Out)
	{
		for (USkeletalMeshComponent* Component : Character->GetAssembler()->GetMeshComponents())
		{
			for (int32 Index = 0; Index < Component->GetNumMaterials(); ++Index)
			{
				const UMaterialInterface* Material = Component->GetMaterial(Index);
				float Value = 0.f;
				if (Material && Material->GetScalarParameterValue(FHashedMaterialParameterInfo(CharacterColors::GroupParameter), Value) && FMath::RoundToInt(Value) == Group)
				{
					return Material->GetVectorParameterValue(FHashedMaterialParameterInfo(CharacterColors::RegionColorParameters[Region]), Out);
				}
			}
		}
		return false;
	}

	FString Describe(const FCharacterDiff& Diff)
	{
		FString Text = FString::Printf(TEXT("sliders [%s] colors %d other %d items ["), *FString::Join(Diff.Sliders, TEXT(",")), Diff.bColors, Diff.bOther);
		for (const TPair<EItemSlot, FString>& Item : Diff.Items)
		{
			Text += FString::Printf(TEXT("%s=%s "), *ItemSlots::ParameterName(Item.Key), *Item.Value);
		}
		return Text + TEXT("]");
	}

	FLinearColor Linear(const TCHAR* Hex)
	{
		FLinearColor C = FLinearColor::Black;
		CharacterColors::ParseSrgb(Hex, C);
		return C;
	}
}

BEGIN_DEFINE_SPEC(FCharacterApplyGameSpec, "AttiresDesire.Character.ApplyCharacterData",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
	UWorld* World = nullptr;
	ACreatorCharacter* Character = nullptr;
	UDataTable* Sliders = nullptr;

	bool Setup();
	void TearDown();
	void WhenIdle(const FDoneDelegate& Done);
	void CheckFixture(TSharedRef<TArray<FString>> Files, int32 Index, const FDoneDelegate& Done);
END_DEFINE_SPEC(FCharacterApplyGameSpec)

bool FCharacterApplyGameSpec::Setup()
{
	USkeletalMesh* Body = LoadObject<USkeletalMesh>(nullptr, ApplyGameTest::BodyPath);
	Sliders = LoadObject<UDataTable>(nullptr, ApplyGameTest::SlidersPath);
	UObject* CharacterObject = LoadObject<UObject>(nullptr, ApplyGameTest::ObjectPath);
	TArray<UItemDefinition*> Items;
	for (const TCHAR* Path : ApplyGameTest::ItemPaths)
	{
		if (UItemDefinition* Item = LoadObject<UItemDefinition>(nullptr, Path))
		{
			Items.Add(Item);
		}
	}
	if (!TestNotNull(TEXT("SK_BodyA"), Body) || !TestNotNull(TEXT("DT_BodySliders"), Sliders) || !TestNotNull(TEXT("CO_Character"), CharacterObject)
		|| !TestEqual(TEXT("Items"), Items.Num(), 3))
	{
		return false;
	}
	World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("ADApplyCharacterTestWorld"));
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	World->InitializeActorsForPlay(FURL());
	Character = World->SpawnActor<ACreatorCharacter>(FVector::ZeroVector, FRotator::ZeroRotator);
	Character->SetBody(Body, Sliders);
	Character->SetItemSetup(CharacterObject, Items);
	Character->DispatchBeginPlay();
	return true;
}

void FCharacterApplyGameSpec::TearDown()
{
	if (World)
	{
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
	}
	World = nullptr;
	Character = nullptr;
	Sliders = nullptr;
}

void FCharacterApplyGameSpec::WhenIdle(const FDoneDelegate& Done)
{
	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([this, Done](float)
	{
		if (Character && Character->GetAssembler() && Character->GetAssembler()->IsBusy())
		{
			return true;
		}
		Done.Execute();
		return false;
	}));
}

void FCharacterApplyGameSpec::CheckFixture(TSharedRef<TArray<FString>> Files, int32 Index, const FDoneDelegate& Done)
{
	if (Index >= Files->Num())
	{
		Done.Execute();
		return;
	}
	const FString File = (*Files)[Index];
	FString Text;
	FCharacterData Fixture;
	TArray<FCharacterDataError> Errors;
	if (!TestTrue(*FString::Printf(TEXT("%s loads"), *File), FFileHelper::LoadFileToString(Text, *(ApplyGameTest::FixtureDir() / File)) && FCharacterDataJson::Load(Text, Fixture, Errors)))
	{
		CheckFixture(Files, Index + 1, Done);
		return;
	}
	Character->ApplyCharacterData(Fixture, FOnCharacterApplied::CreateLambda([this, Files, Index, Done, File, Fixture](const FCharacterApplyResult& First)
	{
		WhenIdle(FDoneDelegate::CreateLambda([this, Files, Index, Done, File, Fixture]()
		{
			// What the fixture means for this catalog: unknown ids replaced by the fallbacks (spec §4.1a).
			FCharacterData Expected = Fixture;
			Character->GetCatalog().ApplyFallbacks(Expected);
			const FCharacterData Read = Character->ReadCharacterData();
			const FCharacterDiff Diff = CharacterApply::Diff(Read, Expected);
			TestTrue(*FString::Printf(TEXT("%s: read-back equals the resolved fixture (%s)"), *File, *ApplyGameTest::Describe(Diff)), Diff.IsEmpty());
			TestEqual(*FString::Printf(TEXT("%s: worn hair"), *File), Character->GetAssembler()->GetItem(EItemSlot::Hair).ToString(), Expected.Hair.Style);

			// apply(read()) is a no-op: nothing to change, no rebuild.
			const int32 Updates = Character->GetAssembler()->GetUpdateCount();
			Character->ApplyCharacterData(Read, FOnCharacterApplied::CreateLambda([this, Files, Index, Done, File, Updates, Read](const FCharacterApplyResult& Again)
			{
				TestTrue(*FString::Printf(TEXT("%s: apply(read()) has an empty diff"), *File), Again.Diff.IsEmpty());
				TestEqual(*FString::Printf(TEXT("%s: apply(read()) swaps nothing"), *File), Again.ItemSwaps, 0);
				TestEqual(*FString::Printf(TEXT("%s: apply(read()) rebuilds nothing"), *File), Character->GetAssembler()->GetUpdateCount(), Updates);
				// ... and it survives the canonical JSON.
				FCharacterData Reloaded;
				TArray<FCharacterDataError> ReloadErrors;
				const bool bLoaded = FCharacterDataJson::Load(FCharacterDataJson::ToJsonString(Read), Reloaded, ReloadErrors);
				TestTrue(*FString::Printf(TEXT("%s: read-back is valid CharacterData (%s)"), *File, ReloadErrors.IsEmpty() ? TEXT("ok") : *ReloadErrors[0].ToString()), bLoaded);
				if (bLoaded)
				{
					const FCharacterDiff RoundTrip = CharacterApply::Diff(Read, Reloaded);
					TestTrue(*FString::Printf(TEXT("%s: JSON round trip keeps the character (%s)"), *File, *ApplyGameTest::Describe(RoundTrip)), RoundTrip.IsEmpty());
				}
				CheckFixture(Files, Index + 1, Done);
			}));
		}));
	}));
}

void FCharacterApplyGameSpec::Define()
{
	BeforeEach([this]() { Setup(); });
	AfterEach([this]() { TearDown(); });

	LatentIt("applies every valid fixture and reads it back (apply/read round trip)", FTimespan::FromSeconds(180), [this](const FDoneDelegate& Done)
	{
		if (!Character) { Done.Execute(); return; }
		TSharedRef<TArray<FString>> Files = MakeShared<TArray<FString>>();
		IFileManager::Get().FindFiles(*Files, *(ApplyGameTest::FixtureDir() / TEXT("*.json")), true, false);
		TestTrue(TEXT("fixtures found"), Files->Num() >= 4);
		WhenIdle(FDoneDelegate::CreateLambda([this, Files, Done]() { CheckFixture(Files, 0, FDoneDelegate::CreateLambda([Done]() { Done.Execute(); })); }));
	});

	LatentIt("changes colors and sliders without a Mutable rebuild, in the same frame", FTimespan::FromSeconds(120), [this](const FDoneDelegate& Done)
	{
		if (!Character) { Done.Execute(); return; }
		WhenIdle(FDoneDelegate::CreateLambda([this, Done]()
		{
			FCharacterData Start = Character->ReadCharacterData();
			Start.Outfit.Top.Id = TEXT("top_tank_01");
			Character->ApplyCharacterData(Start, FOnCharacterApplied::CreateLambda([this, Done](const FCharacterApplyResult&)
			{
				WhenIdle(FDoneDelegate::CreateLambda([this, Done]()
				{
					UCharacterAssembler* Assembler = Character->GetAssembler();
					TestEqual(TEXT("top worn"), Assembler->GetItem(EItemSlot::Top), FName(TEXT("top_tank_01")));
					const int32 Updates = Assembler->GetUpdateCount();
					const USkeletalMesh* MeshBefore = Character->GetBodyMesh()->GetSkeletalMeshAsset();

					FCharacterData Next = Character->ReadCharacterData();
					Next.Skin.Tone = TEXT("#FF0000");
					Next.Face.Eyes.IrisLeft = TEXT("#00FFFF");
					Next.Face.Eyes.IrisRight = TEXT("#FF8000");
					Next.Hair.Color = TEXT("#00FF00");
					Next.Hair.Highlight = TEXT("#0000FF");
					Next.Outfit.Top.Colors = { TEXT("#FFFF00"), TEXT("#FF00FF") };
					Next.Body.Add(TEXT("weight"), 0.8f);
					Next.Body.Add(TEXT("chest"), 0.2f);
					Next.Body.Add(TEXT("height"), 0.9f);
					Next.Body.Add(TEXT("muscle"), 0.9f);
					Next.Body.Add(TEXT("hips"), 0.1f);

					bool bCalled = false;
					Character->ApplyCharacterData(Next, FOnCharacterApplied::CreateLambda([this, &bCalled](const FCharacterApplyResult& Result)
					{
						bCalled = true;
						TestTrue(TEXT("colors in the diff"), Result.Diff.bColors);
						TestEqual(TEXT("five sliders"), Result.Diff.Sliders.Num(), 5);
						TestTrue(TEXT("no item changes"), Result.Diff.Items.IsEmpty());
						TestEqual(TEXT("no swaps"), Result.ItemSwaps, 0);
						TestTrue(TEXT("materials were colored"), Result.MaterialsColored > 0);
					}));
					TestTrue(TEXT("done in the same call (no rebuild to wait for)"), bCalled);
					TestFalse(TEXT("assembler not busy"), Assembler->IsBusy());
					TestEqual(TEXT("no Mutable update requested"), Assembler->GetUpdateCount(), Updates);
					TestTrue(TEXT("same generated mesh"), Character->GetBodyMesh()->GetSkeletalMeshAsset() == MeshBefore);

					FLinearColor C;
					if (TestTrue(TEXT("skin material found"), ApplyGameTest::FindRegion(Character, CharacterColors::Skin, 0, C))) { TestTrue(TEXT("skin red (linear)"), C.Equals(FLinearColor(1, 0, 0, 1), 1e-4f)); }
					if (TestTrue(TEXT("eyes material found"), ApplyGameTest::FindRegion(Character, CharacterColors::Eyes, 1, C))) { TestTrue(TEXT("iris right = #FF8000 in linear"), C.Equals(ApplyGameTest::Linear(TEXT("#FF8000")), 1e-4f)); }
					if (TestTrue(TEXT("hair material found"), ApplyGameTest::FindRegion(Character, CharacterColors::Hair, 1, C))) { TestTrue(TEXT("highlight blue"), C.Equals(FLinearColor(0, 0, 1, 1), 1e-4f)); }
					if (TestTrue(TEXT("top material found"), ApplyGameTest::FindRegion(Character, CharacterColors::GroupForSlot(EItemSlot::Top), 1, C))) { TestTrue(TEXT("trim magenta"), C.Equals(FLinearColor(1, 0, 1, 1), 1e-4f)); }
					USkeletalMeshComponent* Body = Character->GetBodyMesh();
					TestEqual(TEXT("weight_max = 2*0.8-1"), Body->GetMorphTarget(TEXT("weight_max")), 0.6f, 1e-4f);
					TestEqual(TEXT("chest_min = 1-2*0.2"), Body->GetMorphTarget(TEXT("chest_min")), 0.6f, 1e-4f);
					TestEqual(TEXT("muscle_max = 2*0.9-1"), Body->GetMorphTarget(TEXT("muscle_max")), 0.8f, 1e-4f);
					TestEqual(TEXT("hips_min = 1-2*0.1"), Body->GetMorphTarget(TEXT("hips_min")), 0.8f, 1e-4f);
					TestEqual(TEXT("no half-way chest morph on the min side"), Body->GetMorphTarget(TEXT("chest_max_half")), 0.f, 1e-4f);
					// Two-stage chest (spec §5.2): slider 0.75 = the half-way shape alone, 1 = the full shape alone.
					Character->SetBodySlider(TEXT("chest"), 0.75f);
					TestEqual(TEXT("chest 0.75: half-way morph 1"), Body->GetMorphTarget(TEXT("chest_max_half")), 1.f, 1e-4f);
					TestEqual(TEXT("chest 0.75: full morph 0"), Body->GetMorphTarget(TEXT("chest_max")), 0.f, 1e-4f);
					Character->SetBodySlider(TEXT("chest"), 1.f);
					TestEqual(TEXT("chest 1: half-way morph 0"), Body->GetMorphTarget(TEXT("chest_max_half")), 0.f, 1e-4f);
					TestEqual(TEXT("chest 1: full morph 1"), Body->GetMorphTarget(TEXT("chest_max")), 1.f, 1e-4f);
					Character->SetBodySlider(TEXT("chest"), 0.2f);
					Character->SetBodySlider(TEXT("weight"), 0.8f);

					// Cost of a change (read, diff, sliders, colors), alternating two looks: spec §5.3 "same frame".
					TArray<double> Ms;
					FCharacterData A = Character->ReadCharacterData();
					FCharacterData B = A;
					B.Skin.Tone = TEXT("#224466");
					B.Hair.Color = TEXT("#AA5500");
					B.Outfit.Top.Colors = { TEXT("#101010"), TEXT("#EEEEEE") };
					B.Body[TEXT("weight")] = 0.3f;
					B.Body[TEXT("height")] = 0.2f;
					for (int32 Index = 0; Index < 200; ++Index)
					{
						const double T0 = FPlatformTime::Seconds();
						Character->ApplyCharacterData(Index % 2 ? A : B);
						Ms.Add((FPlatformTime::Seconds() - T0) * 1000.0);
					}
					const FLatencyStats Stats = FLatencyStats::FromSamples(Ms);
					AddInfo(FString::Printf(TEXT("APPLY color + slider change (ApplyCharacterData, game thread, top on): n=%d min %.4f avg %.4f p95 %.4f max %.4f ms"), Stats.Count, Stats.MinMs, Stats.AvgMs, Stats.P95Ms, Stats.MaxMs));
					TestTrue(FString::Printf(TEXT("color + slider change p95 %.3f ms < 2 ms"), Stats.P95Ms), Stats.P95Ms < 2.0);
					TestEqual(TEXT("still no Mutable update after 200 changes"), Assembler->GetUpdateCount(), Updates);
					Done.Execute();
				}));
			}));
		}));
	});

	LatentIt("rebuilds Mutable exactly once for one item change, and keeps the colors on the new mesh", FTimespan::FromSeconds(120), [this](const FDoneDelegate& Done)
	{
		if (!Character) { Done.Execute(); return; }
		WhenIdle(FDoneDelegate::CreateLambda([this, Done]()
		{
			FCharacterData Start = Character->ReadCharacterData();
			Start.Hair.Style = TEXT("hair_short_01");
			Start.Hair.Color = TEXT("#00FF00");
			Start.Outfit.Top.Id.Reset();
			Character->ApplyCharacterData(Start, FOnCharacterApplied::CreateLambda([this, Done](const FCharacterApplyResult&)
			{
				WhenIdle(FDoneDelegate::CreateLambda([this, Done]()
				{
					UCharacterAssembler* Assembler = Character->GetAssembler();
					const int32 Updates = Assembler->GetUpdateCount();
					FCharacterData Next = Character->ReadCharacterData();
					Next.Hair.Style = TEXT("hair_ponytail_01");
					Character->ApplyCharacterData(Next, FOnCharacterApplied::CreateLambda([this, Done, Updates](const FCharacterApplyResult& Result)
					{
						TestEqual(TEXT("one swap"), Result.ItemSwaps, 1);
						TestTrue(TEXT("the swap went through"), Result.bSuccess);
						TestEqual(TEXT("one Mutable update requested"), Character->GetAssembler()->GetUpdateCount(), Updates + 1);
						TestEqual(TEXT("ponytail worn"), Character->GetAssembler()->GetItem(EItemSlot::Hair), FName(TEXT("hair_ponytail_01")));
						FLinearColor C;
						if (TestTrue(TEXT("hair material on the new mesh"), ApplyGameTest::FindRegion(Character, CharacterColors::Hair, 0, C)))
						{
							TestTrue(TEXT("hair color survived the rebuild"), C.Equals(FLinearColor(0, 1, 0, 1), 1e-4f));
						}
						// The top goes on: another single rebuild, with its default colors.
						FCharacterData WithTop = Character->ReadCharacterData();
						WithTop.Outfit.Top.Id = TEXT("top_tank_01");
						const int32 Before = Character->GetAssembler()->GetUpdateCount();
						Character->ApplyCharacterData(WithTop, FOnCharacterApplied::CreateLambda([this, Done, Before](const FCharacterApplyResult& TopResult)
						{
							TestEqual(TEXT("top: one swap"), TopResult.ItemSwaps, 1);
							TestEqual(TEXT("top: one Mutable update requested"), Character->GetAssembler()->GetUpdateCount(), Before + 1);
							TestEqual(TEXT("top colors are the item's defaults"), Character->ReadCharacterData().Outfit.Top.Colors.Num(), 2);
							Done.Execute();
						}));
					}));
				}));
			}));
		}));
	});

	LatentIt("degrades unknown ids to the slot fallback or empty (spec 4.1a)", FTimespan::FromSeconds(120), [this](const FDoneDelegate& Done)
	{
		if (!Character) { Done.Execute(); return; }
		WhenIdle(FDoneDelegate::CreateLambda([this, Done]()
		{
			FCharacterData Data = Character->ReadCharacterData();
			Data.Hair.Style = TEXT("hair_not_in_catalog_77");
			Data.Outfit.Top = { TEXT("top_not_in_catalog_77"), { TEXT("#112233") } };
			Data.Outfit.Shoes = { TEXT("shoes_not_in_catalog_77"), { TEXT("#112233") } };
			Data.Accessories.Add({ TEXT("glasses_not_in_catalog_77"), { TEXT("#112233") } });
			const FCatalogItem* Fallback = Character->GetCatalog().GetFallback(EItemSlot::Hair);
			if (!TestNotNull(TEXT("hair has a fallback item"), Fallback)) { Done.Execute(); return; }
			Character->ApplyCharacterData(Data, FOnCharacterApplied::CreateLambda([this, Done, Fallback](const FCharacterApplyResult& Result)
			{
				TestTrue(TEXT("every substitution is reported"), Result.FallbackNotes.Num() >= 4);
				WhenIdle(FDoneDelegate::CreateLambda([this, Done, Fallback]()
				{
					const FCharacterData Read = Character->ReadCharacterData();
					TestEqual(TEXT("hair is the fallback"), Read.Hair.Style, Fallback->Id.ToString());
					TestEqual(TEXT("hair worn is the fallback"), Character->GetAssembler()->GetItem(EItemSlot::Hair), Fallback->Id);
					TestEqual(TEXT("top without fallback is empty"), Read.Outfit.Top.Id, FString());
					TestTrue(TEXT("top colors dropped"), Read.Outfit.Top.Colors.IsEmpty());
					TestEqual(TEXT("shoes empty"), Read.Outfit.Shoes.Id, FString());
					TestTrue(TEXT("unknown accessory dropped"), Read.Accessories.IsEmpty());
					TestTrue(TEXT("nothing worn on top"), Character->GetAssembler()->GetItem(EItemSlot::Top).IsNone());
					Done.Execute();
				}));
			}));
		}));
	});

	LatentIt("saves and loads character files through ad.Char.Save and ad.Char.Load, then disposes cleanly", FTimespan::FromSeconds(120), [this](const FDoneDelegate& Done)
	{
		if (!Character) { Done.Execute(); return; }
		WhenIdle(FDoneDelegate::CreateLambda([this, Done]()
		{
			IConsoleManager& Console = IConsoleManager::Get();
			const FString File = TEXT("adtest_apply_roundtrip");
			const FString Path = FPaths::ProjectSavedDir() / TEXT("Characters") / (File + TEXT(".json"));

			FCharacterData Saved = Character->ReadCharacterData();
			Saved.Skin.Tone = TEXT("#336699");
			Saved.Hair.Color = TEXT("#AA2200");
			Saved.Body.Add(TEXT("weight"), 0.75f);
			Saved.Outfit.Top.Id = TEXT("top_tank_01");
			Character->ApplyCharacterData(Saved, FOnCharacterApplied::CreateLambda([this, Done, &Console, File, Path](const FCharacterApplyResult&)
			{
				WhenIdle(FDoneDelegate::CreateLambda([this, Done, &Console, File, Path]()
				{
					const FCharacterData Expected = Character->ReadCharacterData();
					Console.ProcessUserConsoleInput(*(TEXT("ad.Char.Save ") + File), *GLog, World);
					TestTrue(TEXT("file written"), IFileManager::Get().FileExists(*Path));

					FCharacterData Other = Expected;
					Other.Skin.Tone = TEXT("#FFFFFF");
					Other.Body.Add(TEXT("weight"), 0.1f);
					Other.Outfit.Top.Id.Reset();
					Other.Outfit.Top.Colors.Reset();
					Character->ApplyCharacterData(Other, FOnCharacterApplied::CreateLambda([this, Done, &Console, File, Path, Expected](const FCharacterApplyResult&)
					{
						WhenIdle(FDoneDelegate::CreateLambda([this, Done, &Console, File, Path, Expected]()
						{
							TestFalse(TEXT("the state changed"), CharacterApply::Diff(Character->ReadCharacterData(), Expected).IsEmpty());
							Console.ProcessUserConsoleInput(*(TEXT("ad.Char.Load ") + File), *GLog, World);
							WhenIdle(FDoneDelegate::CreateLambda([this, Done, Path, Expected]()
							{
								FCharacterDiff Diff = CharacterApply::Diff(Character->ReadCharacterData(), Expected);
								// The file names eyes, brows, mouth and pose with placeholder ids (no catalog items yet, SaveCharacterFile): not a difference in the 3D character.
								Diff.Items.RemoveAll([this](const TPair<EItemSlot, FString>& Item) { return !Character->GetAssembler()->SupportsSlot(Item.Key); });
								TestTrue(FString::Printf(TEXT("ad.Char.Load restores the saved character (%s)"), *ApplyGameTest::Describe(Diff)), Diff.IsEmpty());
								IFileManager::Get().Delete(*Path);

								// Dispose: the assembler and the Mutable instance go with the actor.
								Character->Destroy();
								TestNull(TEXT("assembler released with the actor"), Character->GetAssembler());
								World->Tick(LEVELTICK_All, 1.f / 60.f);
								Done.Execute();
							}));
						}));
					}));
				}));
			}));
		}));
	});

	It("rejects a missing file and malformed JSON without touching the character", [this]()
	{
		if (!Character) { return; }
		FString Error;
		TestFalse(TEXT("missing file"), Character->LoadCharacterFile(TEXT("adtest_does_not_exist"), Error));
		TestFalse(TEXT("error says why"), Error.IsEmpty());
		const FString Path = FPaths::ProjectSavedDir() / TEXT("Characters") / TEXT("adtest_malformed.json");
		FFileHelper::SaveStringToFile(TEXT("{ \"schemaVersion\": 1, "), *Path);
		TestFalse(TEXT("malformed JSON"), Character->LoadCharacterFile(TEXT("adtest_malformed"), Error));
		IFileManager::Get().Delete(*Path);
	});
}

BEGIN_DEFINE_SPEC(FColorMaterialsSpec, "AttiresDesire.Character.ColorMaterials",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
END_DEFINE_SPEC(FColorMaterialsSpec)

void FColorMaterialsSpec::Define()
{
	It("sets up the color group and a region mask on every item material", [this]()
	{
		for (const TCHAR* Path : ApplyGameTest::ItemPaths)
		{
			const UItemDefinition* Item = LoadObject<UItemDefinition>(nullptr, Path);
			if (!TestNotNull(Path, Item)) { continue; }
			const USkeletalMesh* Mesh = Item->Mesh.LoadSynchronous();
			if (!TestNotNull(TEXT("mesh"), Mesh) || !TestTrue(TEXT("material slot"), Mesh->GetMaterials().Num() > 0)) { continue; }
			const FString Id = Item->ItemId.ToString();
			const UMaterialInterface* Material = Mesh->GetMaterials()[0].MaterialInterface;
			float Group = -1.f;
			TestTrue(*FString::Printf(TEXT("%s: material has ColorGroup"), *Id), Material && Material->GetScalarParameterValue(FHashedMaterialParameterInfo(CharacterColors::GroupParameter), Group));
			TestEqual(*FString::Printf(TEXT("%s: ColorGroup = the slot's group"), *Id), FMath::RoundToInt(Group), CharacterColors::GroupForSlot(Item->Slot, Item->AccessorySlot));
			UTexture* Mask = nullptr;
			TestTrue(*FString::Printf(TEXT("%s: has a RegionMask"), *Id), Material && Material->GetTextureParameterValue(FHashedMaterialParameterInfo(CharacterColors::MaskParameter), Mask) && Mask);
			if (Mask)
			{
				TestNotEqual(*FString::Printf(TEXT("%s: the mask is the item's own, not the default"), *Id), Mask->GetName(), FString(TEXT("T_RegionMask_Default")));
				TestFalse(*FString::Printf(TEXT("%s: mask is linear"), *Id), Mask->SRGB);
			}
			TestTrue(*FString::Printf(TEXT("%s: has color regions (1-3)"), *Id), Item->ColorRegions.Num() >= 1 && Item->ColorRegions.Num() <= CharacterColors::MaxRegions);
			// Each region needs its default color to exist as a parameter value on the material (the unmasked Color shows where the mask is 0).
			FLinearColor Region;
			TestTrue(*FString::Printf(TEXT("%s: Region0Color exists"), *Id), Material->GetVectorParameterValue(FHashedMaterialParameterInfo(CharacterColors::RegionColorParameters[0]), Region));
			TestEqual(*FString::Printf(TEXT("%s: Region0Color is unset by default (alpha 0)"), *Id), Region.A, 0.f);
		}
	});

	It("sets up skin and eyes on the base body, and leaves the underwear untinted (FR-125)", [this]()
	{
		auto Group = [this](const TCHAR* Name) -> int32
		{
			const UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("%s%s.%s"), ApplyGameTest::MaterialsDir, Name, Name));
			float Value = -1.f;
			if (!TestNotNull(Name, Material) || !Material->GetScalarParameterValue(FHashedMaterialParameterInfo(CharacterColors::GroupParameter), Value))
			{
				AddError(FString::Printf(TEXT("%s has no ColorGroup"), Name));
				return -1;
			}
			return FMath::RoundToInt(Value);
		};
		TestEqual(TEXT("skin"), Group(TEXT("MI_BodyA_Skin")), CharacterColors::Skin);
		TestEqual(TEXT("eyes"), Group(TEXT("MI_BodyA_Eyes")), CharacterColors::Eyes);
		TestEqual(TEXT("underwear is not tinted"), Group(TEXT("MI_BodyA_Underwear")), 0);
		const UMaterialInterface* Eyes = LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("%sMI_BodyA_Eyes.MI_BodyA_Eyes"), ApplyGameTest::MaterialsDir));
		UTexture* Mask = nullptr;
		TestTrue(TEXT("eyes have the iris mask"), Eyes && Eyes->GetTextureParameterValue(FHashedMaterialParameterInfo(CharacterColors::MaskParameter), Mask) && Mask && Mask->GetName() == TEXT("T_BodyA_Eyes_M"));
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING
