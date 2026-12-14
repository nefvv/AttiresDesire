#include "BodyAnimInstance.h"
#include "BodySliders.h"
#include "CharacterAssembler.h"
#include "Components/SkeletalMeshComponent.h"
#include "Containers/Ticker.h"
#include "CreatorCharacter.h"
#include "CreatorDevPanel.h"
#include "Engine/DataTable.h"
#include "Engine/Engine.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "ItemDefinition.h"
#include "LatencyStats.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING

namespace DevPanelTest
{
	const TCHAR* BodyPath = TEXT("/Game/AttiresDesire/Characters/Base/BodyA/SK_BodyA.SK_BodyA");
	const TCHAR* SlidersPath = TEXT("/Game/AttiresDesire/Characters/Base/BodyA/DT_BodySliders.DT_BodySliders");
	const TCHAR* ObjectPath = TEXT("/Game/AttiresDesire/Characters/Base/CO_Character.CO_Character");
	const TCHAR* ItemPaths[] = {
		TEXT("/Game/AttiresDesire/Items/Hair/hair_short_01/DA_hair_short_01.DA_hair_short_01"),
		TEXT("/Game/AttiresDesire/Items/Hair/hair_ponytail_01/DA_hair_ponytail_01.DA_hair_ponytail_01"),
		TEXT("/Game/AttiresDesire/Items/Top/top_tank_01/DA_top_tank_01.DA_top_tank_01"),
	};

	/** Everything a slider changes on the body: stored value, morph weights, bone scales (compared exactly). */
	struct FBodyState
	{
		TMap<FName, float> Values;
		TMap<FName, float> Morphs;
		TMap<FName, float> BoneScales;
		bool operator==(const FBodyState& Other) const { return Values.OrderIndependentCompareEqual(Other.Values) && Morphs.OrderIndependentCompareEqual(Other.Morphs) && BoneScales.OrderIndependentCompareEqual(Other.BoneScales); }
	};

	/** LatencyStats::ToString rounds to 0.1 ms, too coarse for a slider change: three decimals here. */
	FString Describe(const FLatencyStats& Stats)
	{
		return FString::Printf(TEXT("n=%d min %.4f avg %.4f p95 %.4f max %.4f ms"), Stats.Count, Stats.MinMs, Stats.AvgMs, Stats.P95Ms, Stats.MaxMs);
	}

	FBodyState Capture(ACreatorCharacter* Character, const UDataTable* Sliders)
	{
		FBodyState State;
		USkeletalMeshComponent* Body = Character->GetBodyMesh();
		const UBodyAnimInstance* Anim = Cast<UBodyAnimInstance>(Body->GetAnimInstance());
		for (const FName& Id : Character->GetBodySliderIds())
		{
			State.Values.Add(Id, Character->GetBodySlider(Id));
			const FBodySliderRow* Row = Sliders->FindRow<FBodySliderRow>(Id, TEXT("Capture"));
			if (Row->Driver == EBodySliderDriver::MorphTargets)
			{
				State.Morphs.Add(Row->MinMorph, Body->GetMorphTarget(Row->MinMorph));
				State.Morphs.Add(Row->MaxMorph, Body->GetMorphTarget(Row->MaxMorph));
				for (const FName& Half : { Row->MinHalfMorph, Row->MaxHalfMorph })
				{
					if (!Half.IsNone())
					{
						State.Morphs.Add(Half, Body->GetMorphTarget(Half));
					}
				}
			}
			else if (Anim)
			{
				State.BoneScales.Add(Row->ScaleBone, Anim->GetBoneScale(Row->ScaleBone));
				for (const FName& Keep : Row->KeepSizeBones)
				{
					State.BoneScales.Add(Keep, Anim->GetBoneScale(Keep));
				}
			}
		}
		return State;
	}
}

BEGIN_DEFINE_SPEC(FCreatorDevPanelSpec, "AttiresDesire.Game.DevPanel",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
	UWorld* World = nullptr;
	ACreatorCharacter* Character = nullptr;
	UDataTable* Sliders = nullptr;

	bool Setup();
	void TearDown();
	void WhenIdle(const FDoneDelegate& Done);
END_DEFINE_SPEC(FCreatorDevPanelSpec)

bool FCreatorDevPanelSpec::Setup()
{
	USkeletalMesh* Body = LoadObject<USkeletalMesh>(nullptr, DevPanelTest::BodyPath);
	Sliders = LoadObject<UDataTable>(nullptr, DevPanelTest::SlidersPath);
	UObject* CharacterObject = LoadObject<UObject>(nullptr, DevPanelTest::ObjectPath);
	TArray<UItemDefinition*> Items;
	for (const TCHAR* Path : DevPanelTest::ItemPaths)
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
	World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("ADDevPanelTestWorld"));
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	World->InitializeActorsForPlay(FURL());
	Character = World->SpawnActor<ACreatorCharacter>(FVector::ZeroVector, FRotator::ZeroRotator);
	Character->SetBody(Body, Sliders);
	Character->SetItemSetup(CharacterObject, Items);
	Character->DispatchBeginPlay(); // creates the Mutable assembler and registers the tick functions
	return true;
}

void FCreatorDevPanelSpec::TearDown()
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

void FCreatorDevPanelSpec::WhenIdle(const FDoneDelegate& Done)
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

void FCreatorDevPanelSpec::Define()
{
	BeforeEach([this]() { Setup(); });
	AfterEach([this]() { TearDown(); });

	It("lists its item buttons from the character's item list", [this]()
	{
		if (!Character) { return; }
		const TArray<CreatorDevPanel::FItemChoice> Choices = CreatorDevPanel::GetItemChoices(Character);
		TestEqual(TEXT("one button per item"), Choices.Num(), Character->GetItems().Num());
		TArray<FName> Hair;
		TArray<FName> Tops;
		for (const CreatorDevPanel::FItemChoice& Choice : Choices)
		{
			(Choice.Slot == EItemSlot::Hair ? Hair : Tops).Add(Choice.ItemId);
		}
		TestEqual(TEXT("hair items"), Hair.Num(), 2);
		TestEqual(TEXT("top items"), Tops.Num(), 1);
		TestTrue(TEXT("sorted by slot"), Choices.Num() < 2 || Choices[0].Slot <= Choices.Last().Slot);
	});

	LatentIt("sets sliders through the same code path as ad.Body", FTimespan::FromSeconds(60), [this](const FDoneDelegate& Done)
	{
		if (!Character) { Done.Execute(); return; }
		WhenIdle(FDoneDelegate::CreateLambda([this, Done]()
		{
			IConsoleManager& Console = IConsoleManager::Get();
			Console.ProcessUserConsoleInput(TEXT("ad.Body weight 0.8"), *GLog, World);
			Console.ProcessUserConsoleInput(TEXT("ad.Body chest 0.15"), *GLog, World);
			Console.ProcessUserConsoleInput(TEXT("ad.Body height 0.9"), *GLog, World);
			Console.ProcessUserConsoleInput(TEXT("ad.Body muscle 0.9"), *GLog, World);
			Console.ProcessUserConsoleInput(TEXT("ad.Body hips 0.3"), *GLog, World);
			const DevPanelTest::FBodyState ViaConsole = DevPanelTest::Capture(Character, Sliders);

			Console.ProcessUserConsoleInput(TEXT("ad.Body reset"), *GLog, World);
			const DevPanelTest::FBodyState Neutral = DevPanelTest::Capture(Character, Sliders);
			TestFalse(TEXT("reset differs from the console state (test is meaningful)"), Neutral == ViaConsole);

			TestTrue(TEXT("panel weight"), CreatorDevPanel::SetBodySlider(Character, TEXT("weight"), 0.8f));
			TestTrue(TEXT("panel chest"), CreatorDevPanel::SetBodySlider(Character, TEXT("chest"), 0.15f));
			TestTrue(TEXT("panel height"), CreatorDevPanel::SetBodySlider(Character, TEXT("height"), 0.9f));
			TestTrue(TEXT("panel muscle"), CreatorDevPanel::SetBodySlider(Character, TEXT("muscle"), 0.9f));
			TestTrue(TEXT("panel hips"), CreatorDevPanel::SetBodySlider(Character, TEXT("hips"), 0.3f));
			TestEqual(TEXT("the five M1 sliders come from DT_BodySliders (data-driven)"), Character->GetBodySliderIds().Num(), 5);
			TestFalse(TEXT("unknown slider rejected"), CreatorDevPanel::SetBodySlider(Character, TEXT("nope"), 0.5f));
			const DevPanelTest::FBodyState ViaPanel = DevPanelTest::Capture(Character, Sliders);
			TestTrue(TEXT("panel and ad.Body give the same body state (values, morph weights, bone scales)"), ViaPanel == ViaConsole);
			TestEqual(TEXT("weight_max morph = 2*0.8-1"), ViaPanel.Morphs.FindRef(TEXT("weight_max")), 0.6f, 1e-4f);
			TestEqual(TEXT("muscle_max morph = 2*0.9-1"), ViaPanel.Morphs.FindRef(TEXT("muscle_max")), 0.8f, 1e-4f);
			TestEqual(TEXT("hips_min morph = 1-2*0.3"), ViaPanel.Morphs.FindRef(TEXT("hips_min")), 0.4f, 1e-4f);

			CreatorDevPanel::ResetBody(Character);
			TestTrue(TEXT("panel reset equals ad.Body reset"), DevPanelTest::Capture(Character, Sliders) == Neutral);
			Done.Execute();
		}));
	});

	LatentIt("changes a slider in well under a frame, with the top on and without a Mutable rebuild", FTimespan::FromSeconds(120), [this](const FDoneDelegate& Done)
	{
		if (!Character) { Done.Execute(); return; }
		WhenIdle(FDoneDelegate::CreateLambda([this, Done]()
		{
			CreatorDevPanel::WearItem(Character, EItemSlot::Top, TEXT("top_tank_01"));
			WhenIdle(FDoneDelegate::CreateLambda([this, Done]()
			{
				TestEqual(TEXT("top worn"), Character->GetAssembler()->GetItem(EItemSlot::Top), FName(TEXT("top_tank_01")));
				const USkeletalMesh* MeshBefore = Character->GetBodyMesh()->GetSkeletalMeshAsset();
				const TArray<FName> Ids = Character->GetBodySliderIds();
				constexpr int32 Changes = 200;
				constexpr float Dt = 1.f / 60.f;

				for (int32 Warmup = 0; Warmup < 10; ++Warmup)
				{
					World->Tick(LEVELTICK_All, Dt);
				}

				// Baseline: a frame of the world (anim + morph update) without a slider change.
				TArray<double> IdleTickMs;
				for (int32 Index = 0; Index < Changes; ++Index)
				{
					const double T0 = FPlatformTime::Seconds();
					World->Tick(LEVELTICK_All, Dt);
					IdleTickMs.Add((FPlatformTime::Seconds() - T0) * 1000.0);
				}

				// A drag: every change moves one slider a little (sweeping 0..1 back and forth), then the frame ticks.
				TArray<double> ChangeMs;
				TArray<double> ChangeTickMs;
				for (int32 Index = 0; Index < Changes; ++Index)
				{
					const FName Id = Ids[Index % Ids.Num()];
					const float Phase = FMath::Frac(Index / 50.f);
					const float V = Phase < 0.5f ? Phase * 2.f : 2.f - Phase * 2.f;
					const double T0 = FPlatformTime::Seconds();
					CreatorDevPanel::SetBodySlider(Character, Id, V);
					const double T1 = FPlatformTime::Seconds();
					World->Tick(LEVELTICK_All, Dt);
					const double T2 = FPlatformTime::Seconds();
					ChangeMs.Add((T1 - T0) * 1000.0);
					ChangeTickMs.Add((T2 - T0) * 1000.0);
				}

				const FLatencyStats Call = FLatencyStats::FromSamples(ChangeMs);
				const FLatencyStats WithTick = FLatencyStats::FromSamples(ChangeTickMs);
				const FLatencyStats Idle = FLatencyStats::FromSamples(IdleTickMs);
				AddInfo(FString::Printf(TEXT("DEVPANEL slider change call (game thread, top on): %s"), *DevPanelTest::Describe(Call)));
				AddInfo(FString::Printf(TEXT("DEVPANEL slider change + world tick: %s"), *DevPanelTest::Describe(WithTick)));
				AddInfo(FString::Printf(TEXT("DEVPANEL world tick without change: %s"), *DevPanelTest::Describe(Idle)));

				TestTrue(TEXT("no Mutable rebuild: assembler idle"), !Character->GetAssembler()->IsBusy());
				TestTrue(TEXT("no Mutable rebuild: same generated mesh"), Character->GetBodyMesh()->GetSkeletalMeshAsset() == MeshBefore);
				// Budget: a drag step must fit well inside a 16.7 ms frame (spec §5.3: same frame, no rebuild).
				TestTrue(FString::Printf(TEXT("slider change p95 %.3f ms < 1 ms"), Call.P95Ms), Call.P95Ms < 1.0);
				TestTrue(FString::Printf(TEXT("slider change + frame p95 %.3f ms < 8 ms"), WithTick.P95Ms), WithTick.P95Ms < 8.0);
				Done.Execute();
			}));
		}));
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING
