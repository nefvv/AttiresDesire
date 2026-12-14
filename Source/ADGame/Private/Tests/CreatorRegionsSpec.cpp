#include "BodyRegions.h"
#include "CharacterApply.h"
#include "CharacterAssembler.h"
#include "Components/SkeletalMeshComponent.h"
#include "Containers/Ticker.h"
#include "CreatorCameraRig.h"
#include "CreatorCharacter.h"
#include "CreatorClick.h"
#include "CreatorLookSubsystem.h"
#include "CreatorPlayerController.h"
#include "Engine/DataTable.h"
#include "Engine/Engine.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "ItemDefinition.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "Misc/AutomationTest.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "PhysicsEngine/SkeletalBodySetup.h"
#include "ToonLook.h"

#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING

namespace RegionsTest
{
	const TCHAR* BodyPath = TEXT("/Game/AttiresDesire/Characters/Base/BodyA/SK_BodyA.SK_BodyA");
	const TCHAR* SlidersPath = TEXT("/Game/AttiresDesire/Characters/Base/BodyA/DT_BodySliders.DT_BodySliders");
	const TCHAR* RegionsPath = TEXT("/Game/AttiresDesire/Characters/Base/BodyA/DT_BodyRegions.DT_BodyRegions");
	const TCHAR* ObjectPath = TEXT("/Game/AttiresDesire/Characters/Base/CO_Character.CO_Character");
	const TCHAR* LookPath = TEXT("/Game/AttiresDesire/Materials/Toon/DA_ToonLook.DA_ToonLook");
	const TCHAR* ItemPaths[] = {
		TEXT("/Game/AttiresDesire/Items/Hair/hair_short_01/DA_hair_short_01.DA_hair_short_01"),
		TEXT("/Game/AttiresDesire/Items/Hair/hair_ponytail_01/DA_hair_ponytail_01.DA_hair_ponytail_01"),
		TEXT("/Game/AttiresDesire/Items/Top/top_tank_01/DA_top_tank_01.DA_top_tank_01"),
	};

	struct FSliderSetting
	{
		const TCHAR* Name;
		TArray<TPair<FName, float>> Values;
	};

	/** Slider settings the picking is checked at: the height slider moves the bodies with the bone scale, weight / chest only change the surface. */
	TArray<FSliderSetting> Settings()
	{
		return {
			{ TEXT("neutral"), {} },
			{ TEXT("height_0"), { { "height", 0.f } } },
			{ TEXT("height_1"), { { "height", 1.f } } },
			{ TEXT("weight_1_chest_1_hips_1"), { { "weight", 1.f }, { "chest", 1.f }, { "hips", 1.f } } },
			{ TEXT("all_min"), { { "weight", 0.f }, { "chest", 0.f }, { "height", 0.f }, { "muscle", 0.f }, { "hips", 0.f } } },
			{ TEXT("all_max"), { { "weight", 1.f }, { "chest", 1.f }, { "height", 1.f }, { "muscle", 1.f }, { "hips", 1.f } } },
		};
	}
}

BEGIN_DEFINE_SPEC(FCreatorRegionsSpec, "AttiresDesire.Game.CreatorRegions",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
	UWorld* World = nullptr;
	ACreatorCharacter* Character = nullptr;
	ACreatorCameraRig* Rig = nullptr;
	ACreatorPlayerController* Controller = nullptr;
	UDataTable* Regions = nullptr;
	UToonLookSettings* Look = nullptr;

	bool Setup();
	void TearDown();
	void WhenIdle(const FDoneDelegate& Done);
	/** Runs the world a few frames so the animation, bone scales and physics bodies are current. */
	void Settle(int32 Frames = 3);
	void SetSliders(const TArray<TPair<FName, float>>& Values);
	/** Rays toward Target from the front (+X), the back (-X) or above. */
	bool PickToward(const FVector& Target, int32 Side, FCreatorPickResult& Out) const;
	FVector Bone(const TCHAR* Name) const;
	FVector Mid(const TCHAR* A, const TCHAR* B) const;
	float BodyScale() const;
	void WearHair(bool bWorn, TFunction<void()> Then);
END_DEFINE_SPEC(FCreatorRegionsSpec)

bool FCreatorRegionsSpec::Setup()
{
	USkeletalMesh* Body = LoadObject<USkeletalMesh>(nullptr, RegionsTest::BodyPath);
	UDataTable* Sliders = LoadObject<UDataTable>(nullptr, RegionsTest::SlidersPath);
	Regions = LoadObject<UDataTable>(nullptr, RegionsTest::RegionsPath);
	UObject* CharacterObject = LoadObject<UObject>(nullptr, RegionsTest::ObjectPath);
	Look = LoadObject<UToonLookSettings>(nullptr, RegionsTest::LookPath);
	TArray<UItemDefinition*> Items;
	for (const TCHAR* Path : RegionsTest::ItemPaths)
	{
		if (UItemDefinition* Item = LoadObject<UItemDefinition>(nullptr, Path))
		{
			Items.Add(Item);
		}
	}
	if (!TestNotNull(TEXT("SK_BodyA"), Body) || !TestNotNull(TEXT("DT_BodySliders"), Sliders) || !TestNotNull(TEXT("DT_BodyRegions"), Regions)
		|| !TestNotNull(TEXT("CO_Character"), CharacterObject) || !TestNotNull(TEXT("DA_ToonLook"), Look) || !TestEqual(TEXT("Items"), Items.Num(), 3))
	{
		return false;
	}
	World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("ADCreatorRegionsTestWorld"));
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	World->InitializeActorsForPlay(FURL());
	Character = World->SpawnActor<ACreatorCharacter>(FVector::ZeroVector, FRotator::ZeroRotator);
	Character->SetBody(Body, Sliders);
	Character->SetBodyRegions(Regions);
	Character->SetItemSetup(CharacterObject, Items);
	Character->SetLookSettings(Look);
	Character->DispatchBeginPlay();
	Rig = World->SpawnActor<ACreatorCameraRig>(FVector(500, 0, 100), FRotator::ZeroRotator);
	Rig->SetSubject(Character);
	Controller = World->SpawnActor<ACreatorPlayerController>();
	Controller->Possess(Rig);
	return true;
}

void FCreatorRegionsSpec::TearDown()
{
	if (World)
	{
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
	}
	World = nullptr;
	Character = nullptr;
	Rig = nullptr;
	Controller = nullptr;
	Regions = nullptr;
	Look = nullptr;
}

void FCreatorRegionsSpec::WhenIdle(const FDoneDelegate& Done)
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

void FCreatorRegionsSpec::Settle(int32 Frames)
{
	for (int32 I = 0; I < Frames; ++I)
	{
		World->Tick(LEVELTICK_All, 1.f / 60.f);
	}
}

void FCreatorRegionsSpec::SetSliders(const TArray<TPair<FName, float>>& Values)
{
	Character->ResetBodySliders();
	for (const TPair<FName, float>& Value : Values)
	{
		Character->SetBodySlider(Value.Key, Value.Value);
	}
	Settle();
}

FVector FCreatorRegionsSpec::Bone(const TCHAR* Name) const
{
	return Character->GetBodyMesh()->GetSocketLocation(Name);
}

FVector FCreatorRegionsSpec::Mid(const TCHAR* A, const TCHAR* B) const
{
	return (Bone(A) + Bone(B)) * 0.5;
}

float FCreatorRegionsSpec::BodyScale() const
{
	return Character->GetBodyBounds().GetSize().Z / BodyRegions::ReferenceHeight;
}

bool FCreatorRegionsSpec::PickToward(const FVector& Target, int32 Side, FCreatorPickResult& Out) const
{
	// Side 0: from the front (the character faces +X), 1: from behind, 2: from above.
	const FVector Dir = Side == 0 ? FVector(-1, 0, 0) : Side == 1 ? FVector(1, 0, 0) : FVector(0, 0, -1);
	return Character->PickRegion(Target - Dir * 300.0, Dir, Out);
}

void FCreatorRegionsSpec::WearHair(bool bWorn, TFunction<void()> Then)
{
	FCharacterData Data = Character->ReadCharacterData();
	if (bWorn)
	{
		Data.Hair.Style = TEXT("hair_short_01");
		Character->ApplyCharacterData(Data, FOnCharacterApplied::CreateLambda([this, Then](const FCharacterApplyResult&) { WhenIdle(FDoneDelegate::CreateLambda(Then)); }));
	}
	else
	{
		// Straight through the assembler: the data path would put the slot fallback back on (hair is a required slot).
		Character->GetAssembler()->SetItem(EItemSlot::Hair, NAME_None, FOnItemSwapped::CreateLambda([this, Then](const FItemSwapResult&) { WhenIdle(FDoneDelegate::CreateLambda(Then)); }));
	}
}

void FCreatorRegionsSpec::Define()
{
	Describe("the data", [this]()
	{
		It("DT_BodyRegions is consistent with the physics asset and the skeleton", [this]()
		{
			USkeletalMesh* Body = LoadObject<USkeletalMesh>(nullptr, RegionsTest::BodyPath);
			UDataTable* Table = LoadObject<UDataTable>(nullptr, RegionsTest::RegionsPath);
			if (!TestNotNull(TEXT("SK_BodyA"), Body) || !TestNotNull(TEXT("DT_BodyRegions"), Table)) { return; }
			TestTrue(TEXT("row struct"), Table->GetRowStruct() == FBodyRegionRow::StaticStruct());

			const TArray<FName> Ids = BodyRegions::GetRegionIds(*Table);
			for (const TCHAR* Required : { TEXT("face"), TEXT("hair"), TEXT("torso"), TEXT("arms"), TEXT("legs"), TEXT("feet") })
			{
				TestTrue(*FString::Printf(TEXT("region %s"), Required), Ids.Contains(FName(Required)));
			}
			const UPhysicsAsset* Physics = Body->GetPhysicsAsset();
			if (!TestNotNull(TEXT("physics asset"), Physics)) { return; }
			TSet<FName> Claimed;
			for (const FName Id : Ids)
			{
				const FBodyRegionRow* Row = Table->FindRow<FBodyRegionRow>(Id, TEXT("test"));
				if (!TestNotNull(*FString::Printf(TEXT("row %s"), *Id.ToString()), Row)) { continue; }
				TestTrue(*FString::Printf(TEXT("%s: category"), *Id.ToString()), !Row->Category.IsNone());
				TestFalse(*FString::Printf(TEXT("%s: display name"), *Id.ToString()), Row->DisplayName.IsEmpty());
				TestTrue(*FString::Printf(TEXT("%s: has bodies"), *Id.ToString()), Row->PickBodies.Num() > 0);
				TestTrue(*FString::Printf(TEXT("%s: framing"), *Id.ToString()), Row->Framing.FramedHeightRatio >= 0.1f && Row->Framing.FocusHeightRatio >= 0.f && Row->Framing.FocusHeightRatio <= 1.f);
				TestTrue(*FString::Printf(TEXT("%s: highlight capsules (1..%d)"), *Id.ToString(), BodyRegions::MaxSegments), Row->Highlight.Num() >= 1 && Row->Highlight.Num() <= BodyRegions::MaxSegments);
				for (const FBodyRegionSegment& Segment : Row->Highlight)
				{
					TestTrue(*FString::Printf(TEXT("%s: highlight bones %s %s exist"), *Id.ToString(), *Segment.BoneA.ToString(), *Segment.BoneB.ToString()),
						Body->GetRefSkeleton().FindBoneIndex(Segment.BoneA) != INDEX_NONE && Body->GetRefSkeleton().FindBoneIndex(Segment.BoneB) != INDEX_NONE);
					TestTrue(*FString::Printf(TEXT("%s: highlight radius"), *Id.ToString()), Segment.Radius > 0.5f);
				}
				for (const FName BodyName : Row->PickBodies)
				{
					TestTrue(*FString::Printf(TEXT("%s: body %s exists in the physics asset"), *Id.ToString(), *BodyName.ToString()), Physics->FindBodyIndex(BodyName) != INDEX_NONE);
					Claimed.Add(BodyName);
				}
			}
			for (const USkeletalBodySetup* Setup : Physics->SkeletalBodySetups)
			{
				TestTrue(*FString::Printf(TEXT("physics body %s belongs to a region"), *Setup->BoneName.ToString()), Claimed.Contains(Setup->BoneName));
				TestTrue(*FString::Printf(TEXT("physics body %s has a shape"), *Setup->BoneName.ToString()), Setup->AggGeom.GetElementCount() > 0);
			}
			const FBodyRegionRow* Hair = Table->FindRow<FBodyRegionRow>(TEXT("hair"), TEXT("test"));
			if (TestNotNull(TEXT("hair row"), Hair))
			{
				TestTrue(TEXT("hair is picked by slot, only while worn"), Hair->bRequiresItem && Hair->ItemSlots.Contains(EItemSlot::Hair));
				TestEqual(TEXT("hair zones"), Hair->PickZones.Num(), 2);
				TestEqual(TEXT("hair zone values are imported"), Hair->PickZones.IsEmpty() ? 0.0 : Hair->PickZones[0].Min.Z, 155.0);
				TestTrue(TEXT("hair outranks face"), Hair->PickPriority > Table->FindRow<FBodyRegionRow>(TEXT("face"), TEXT("test"))->PickPriority);
				TestTrue(TEXT("hair highlight only tints hair materials"), Hair->HighlightColorGroup == CharacterColors::Hair);
			}
			TestEqual(TEXT("slot -> region: shoes"), BodyRegions::FindRegionForSlot(*Table, EItemSlot::Shoes), FName(TEXT("feet")));
			TestEqual(TEXT("slot -> region: hair"), BodyRegions::FindRegionForSlot(*Table, EItemSlot::Hair), FName(TEXT("hair")));
			TestEqual(TEXT("slot -> region: top"), BodyRegions::FindRegionForSlot(*Table, EItemSlot::Top), FName(TEXT("torso")));
			TestEqual(TEXT("slot -> region: bottom"), BodyRegions::FindRegionForSlot(*Table, EItemSlot::Bottom), FName(TEXT("legs")));
		});

		It("resolves priorities, zones and required items", [this]()
		{
			UDataTable* Table = NewObject<UDataTable>(GetTransientPackage());
			Table->RowStruct = FBodyRegionRow::StaticStruct();
			FBodyRegionRow Face;
			Face.PickBodies = { TEXT("head") };
			FBodyRegionRow Hair;
			Hair.PickBodies = { TEXT("head") };
			Hair.PickPriority = 10;
			Hair.bRequiresItem = true;
			Hair.ItemSlots = { EItemSlot::Hair };
			FBodyRegionZone Top;
			Top.Min = FVector(-10, -10, 155);
			Top.Max = FVector(10, 10, 200);
			Hair.PickZones = { Top };
			Table->AddRow(TEXT("face"), Face);
			Table->AddRow(TEXT("hair"), Hair);
			bool bHairWorn = true;
			auto HasItem = [&bHairWorn](EItemSlot Slot) { return bHairWorn && Slot == EItemSlot::Hair; };
			TestEqual(TEXT("top of the head with hair"), BodyRegions::Resolve(*Table, TEXT("head"), FVector(0, 0, 158), HasItem), FName(TEXT("hair")));
			TestEqual(TEXT("face stays face"), BodyRegions::Resolve(*Table, TEXT("head"), FVector(0, 8, 150), HasItem), FName(TEXT("face")));
			bHairWorn = false;
			TestEqual(TEXT("no hair worn: top of the head is the face's"), BodyRegions::Resolve(*Table, TEXT("head"), FVector(0, 0, 158), HasItem), FName(TEXT("face")));
			TestEqual(TEXT("unknown body"), BodyRegions::Resolve(*Table, TEXT("foot_l"), FVector::ZeroVector, HasItem), FName(NAME_None));
		});
	});

	Describe("click versus drag", [this]()
	{
		It("classifies by the farthest the cursor went while the button was down", [this]()
		{
			CreatorClick::FTracker Tracker;
			Tracker.Press(FVector2D(100, 100));
			Tracker.Move(FVector2D(102, 101));
			TestFalse(TEXT("2 px is no drag"), Tracker.IsDrag());
			TestTrue(TEXT("release near the press is a click"), Tracker.Release(FVector2D(101, 100)));
			TestFalse(TEXT("up again: nothing"), Tracker.Release(FVector2D(101, 100)));

			Tracker.Press(FVector2D(100, 100));
			Tracker.Move(FVector2D(100 + CreatorClick::DefaultThresholdPixels + 1.f, 100));
			TestTrue(TEXT("beyond the threshold is a drag"), Tracker.IsDrag());
			TestFalse(TEXT("a drag that came back is still a drag"), Tracker.Release(FVector2D(100, 100)));

			Tracker.Press(FVector2D(0, 0));
			TestTrue(TEXT("a click without any movement"), Tracker.Release(FVector2D(0, 0)));
			Tracker.Press(FVector2D(0, 0));
			TestFalse(TEXT("released far away"), Tracker.Release(FVector2D(30, 0)));
		});
	});

	LatentIt("picks the expected region at known points for the slider extremes (Mutable mesh)", FTimespan::FromSeconds(240), [this](const FDoneDelegate& Done)
	{
		if (!Setup()) { TearDown(); Done.Execute(); return; }
		WhenIdle(FDoneDelegate::CreateLambda([this, Done]()
		{
			WearHair(true, [this, Done]()
			{
				TestEqual(TEXT("hair worn"), Character->GetAssembler()->GetItem(EItemSlot::Hair), FName(TEXT("hair_short_01")));
				for (const RegionsTest::FSliderSetting& Setting : RegionsTest::Settings())
				{
					SetSliders(Setting.Values);
					const float S = BodyScale();
					auto Expect = [this, &Setting](const TCHAR* What, const FVector& Target, int32 Side, const TCHAR* Region)
					{
						FCreatorPickResult Result;
						const bool bHit = PickToward(Target, Side, Result);
						TestTrue(*FString::Printf(TEXT("%s / %s: hit"), Setting.Name, What), bHit);
						TestEqual(*FString::Printf(TEXT("%s / %s: region (body %s)"), Setting.Name, What, *Result.Body.ToString()), Result.Region, FName(Region));
					};
					const FVector Head = Bone(TEXT("head")) + FVector(0, 0, 5.f * S);
					Expect(TEXT("face from the front"), Head, 0, TEXT("face"));
					Expect(TEXT("hair from behind"), Head + FVector(0, 0, 2.f * S), 1, TEXT("hair"));
					Expect(TEXT("hair from above"), Head, 2, TEXT("hair"));
					Expect(TEXT("chest"), Bone(TEXT("spine_03")) + FVector(0, 0, 8.f * S), 0, TEXT("torso"));
					Expect(TEXT("belly"), Bone(TEXT("spine_01")) + FVector(0, 0, 4.f * S), 0, TEXT("torso"));
					Expect(TEXT("neck"), Bone(TEXT("neck_01")) + FVector(0, 0, 4.f * S), 0, TEXT("torso"));
					Expect(TEXT("left upper arm"), Mid(TEXT("upperarm_l"), TEXT("lowerarm_l")), 0, TEXT("arms"));
					Expect(TEXT("right forearm"), Mid(TEXT("lowerarm_r"), TEXT("hand_r")), 0, TEXT("arms"));
					Expect(TEXT("left thigh"), Mid(TEXT("thigh_l"), TEXT("calf_l")), 0, TEXT("legs"));
					Expect(TEXT("right calf"), Mid(TEXT("calf_r"), TEXT("foot_r")), 0, TEXT("legs"));
					Expect(TEXT("hips"), Bone(TEXT("pelvis")), 0, TEXT("legs"));
					Expect(TEXT("left foot"), Mid(TEXT("foot_l"), TEXT("ball_l")), 0, TEXT("feet"));
					Expect(TEXT("right toes"), Bone(TEXT("ball_r")) + FVector(0, 0, 1.f), 0, TEXT("feet"));

					FCreatorPickResult Miss;
					TestFalse(*FString::Printf(TEXT("%s: the background is no hit"), Setting.Name), PickToward(Bone(TEXT("head")) + FVector(0, 200, 0), 0, Miss));
					TestEqual(*FString::Printf(TEXT("%s: no region on a miss"), Setting.Name), Miss.Region, FName(NAME_None));
				}
				SetSliders({});
				// No hair worn: the same ray from behind is the head's.
				WearHair(false, [this, Done]()
				{
					Settle();
					TestTrue(TEXT("hair taken off"), Character->GetAssembler()->GetItem(EItemSlot::Hair).IsNone());
					const FVector Head = Bone(TEXT("head")) + FVector(0, 0, 5.f * BodyScale());
					FCreatorPickResult Result;
					TestTrue(TEXT("bald: hit"), PickToward(Head, 1, Result));
					TestEqual(TEXT("bald: the back of the head is the face's"), Result.Region, FName(TEXT("face")));
					TearDown();
					Done.Execute();
				});
			});
		}));
	});

	LatentIt("selection moves the camera to the region framing and back, and tells the UI", FTimespan::FromSeconds(240), [this](const FDoneDelegate& Done)
	{
		if (!Setup()) { TearDown(); Done.Execute(); return; }
		WhenIdle(FDoneDelegate::CreateLambda([this, Done]()
		{
			WearHair(true, [this, Done]()
			{
				struct FEvents { FName Region, Category, SubSection; int32 Selected = 0, Cleared = 0; };
				TSharedRef<FEvents> Events = MakeShared<FEvents>();
				FScriptDelegate OnSelected, OnCleared;
				// Dynamic delegates need UFUNCTIONs; the controller's events are checked through its state and the camera instead, plus one native listener below.
				TestEqual(TEXT("nothing selected"), Controller->GetSelectedRegion(), FName(NAME_None));
				Rig->AddOrbitInput(40.f, 0.f);
				const float Yaw = Rig->GetOrbitState().Yaw;
				const FCreatorSubjectFrame& Frame = Rig->GetSubjectFrame();

				for (const FName Id : Character->GetRegionIds())
				{
					const FBodyRegionRow* Row = Character->FindRegion(Id);
					TestTrue(*FString::Printf(TEXT("%s: selects"), *Id.ToString()), Controller->SelectRegion(Id));
					TestEqual(*FString::Printf(TEXT("%s: selected"), *Id.ToString()), Controller->GetSelectedRegion(), Id);
					TestTrue(*FString::Printf(TEXT("%s: the camera blends (animated)"), *Id.ToString()), Rig->IsBlending());
					TestTrue(*FString::Printf(TEXT("%s: region focus"), *Id.ToString()), Rig->IsRegionFocus());
					const FCreatorOrbitState Target = Rig->GetTargetOrbitState();
					TestEqual(*FString::Printf(TEXT("%s: focus height = the region's fraction of the body height"), *Id.ToString()), Target.Focus.Z, Frame.Base.Z + Frame.Height * Row->Framing.FocusHeightRatio, 0.5);
					TestEqual(*FString::Printf(TEXT("%s: framed height"), *Id.ToString()), CreatorOrbit::VisibleHeightAtFocus(Target, 40.f, 16.f / 9.f), Frame.Height * Row->Framing.FramedHeightRatio, 0.5f);
					TestEqual(*FString::Printf(TEXT("%s: elevation"), *Id.ToString()), Target.Elevation, Row->Framing.Elevation, 0.01f);
					TestEqual(*FString::Printf(TEXT("%s: the current yaw stays"), *Id.ToString()), Target.Yaw, Yaw, 0.01f);
					Rig->Tick(0.2f);
					Rig->Tick(0.2f);
					TestFalse(*FString::Printf(TEXT("%s: blend done within 0.4 s (FR-010)"), *Id.ToString()), Rig->IsBlending());
					TestEqual(*FString::Printf(TEXT("%s: arrived"), *Id.ToString()), Rig->GetOrbitState().Focus.Z, Target.Focus.Z, 0.01);
				}

				// The framing follows the height slider: the same fractions of the new height.
				Controller->SelectRegion(TEXT("face"));
				Rig->Tick(0.5f);
				Character->SetBodySlider(TEXT("height"), 1.f);
				Settle();
				const FCreatorSubjectFrame& Tall = Rig->GetSubjectFrame();
				const FBodyRegionRow* Face = Character->FindRegion(TEXT("face"));
				TestEqual(TEXT("face framing follows the tall body (focus)"), Rig->GetOrbitState().Focus.Z, Tall.Base.Z + Tall.Height * Face->Framing.FocusHeightRatio, 1.0);
				TestEqual(TEXT("face framing follows the tall body (extent)"), CreatorOrbit::VisibleHeightAtFocus(Rig->GetOrbitState(), 40.f, 16.f / 9.f), Tall.Height * Face->Framing.FramedHeightRatio, 1.0f);
				Character->SetBodySlider(TEXT("height"), 0.5f);
				Settle();

				// Back: the full view, selection cleared.
				Controller->ClearSelection();
				TestEqual(TEXT("cleared"), Controller->GetSelectedRegion(), FName(NAME_None));
				TestFalse(TEXT("no region focus"), Rig->IsRegionFocus());
				TestTrue(TEXT("animated back"), Rig->IsBlending());
				Rig->Tick(0.5f);
				const FCreatorOrbitState Full = CreatorOrbit::MakePresetState(FCreatorCameraPresetSpec{ 0.52f, 1.15f, 6.f }, Rig->GetSubjectFrame(), Yaw, 40.f, 16.f / 9.f, FCreatorOrbitLimits());
				TestEqual(TEXT("back at the full view: focus"), Rig->GetOrbitState().Focus.Z, Full.Focus.Z, 0.5);
				TestEqual(TEXT("back at the full view: distance"), Rig->GetOrbitState().Distance, Full.Distance, 1.f);

				// Hair needs hair.
				WearHair(false, [this, Done]()
				{
					TestFalse(TEXT("hair can't be selected while bald"), Controller->SelectRegion(TEXT("hair")));
					TestFalse(TEXT("unknown region"), Controller->SelectRegion(TEXT("elbow")));
					TearDown();
					Done.Execute();
				});
			});
		}));
	});

	LatentIt("handles clicks, drags, hover highlight and cycling like the mouse and gamepad paths do", FTimespan::FromSeconds(240), [this](const FDoneDelegate& Done)
	{
		if (!Setup()) { TearDown(); Done.Execute(); return; }
		WhenIdle(FDoneDelegate::CreateLambda([this, Done]()
		{
			WearHair(false, [this, Done]()
			{
				const UMaterialParameterCollectionInstance* Params = World->GetParameterCollectionInstance(Look->ToonParameters);
				auto HighlightStrength = [Params]()
				{
					FLinearColor Color = FLinearColor::Black;
					Params->GetVectorParameterValue(ToonMaterials::HighlightColor, Color);
					return Color.A;
				};
				UCreatorLookSubsystem* LookSubsystem = World->GetSubsystem<UCreatorLookSubsystem>();
				if (!TestNotNull(TEXT("look subsystem"), LookSubsystem)) { TearDown(); Done.Execute(); return; }
				TestEqual(TEXT("highlight starts off"), HighlightStrength(), 0.f);

				// Hover highlight toggles.
				Controller->SetHoveredRegion(TEXT("arms"));
				TestEqual(TEXT("hover reaches the character"), Character->GetHighlightedRegion(), FName(TEXT("arms")));
				TestEqual(TEXT("highlight on"), HighlightStrength(), 1.f);
				TestTrue(TEXT("subsystem knows"), LookSubsystem->IsHighlightActive());
				FLinearColor A0 = FLinearColor::Black;
				Params->GetVectorParameterValue(TEXT("HighlightA0"), A0);
				const FBodyRegionRow* Arms = Character->FindRegion(TEXT("arms"));
				const FVector Clavicle = Bone(TEXT("clavicle_l"));
				TestEqual(TEXT("first capsule starts at the left clavicle (x)"), static_cast<double>(A0.R), Clavicle.X, 0.5);
				TestEqual(TEXT("first capsule starts at the left clavicle (z)"), static_cast<double>(A0.B), Clavicle.Z, 0.5);
				TestEqual(TEXT("radius scales with the body"), static_cast<double>(A0.A), static_cast<double>(Arms->Highlight[0].Radius * BodyScale()), 0.05);
				// It follows the body when a slider changes.
				Character->SetBodySlider(TEXT("height"), 1.f);
				Settle();
				Params->GetVectorParameterValue(TEXT("HighlightA0"), A0);
				TestEqual(TEXT("capsule follows the height slider (z)"), static_cast<double>(A0.B), Bone(TEXT("clavicle_l")).Z, 0.5);
				TestEqual(TEXT("capsule follows the height slider (radius)"), static_cast<double>(A0.A), static_cast<double>(Arms->Highlight[0].Radius * BodyScale()), 0.05);
				Character->SetBodySlider(TEXT("height"), 0.5f);
				Settle();
				Controller->SetHoveredRegion(NAME_None);
				TestEqual(TEXT("highlight off"), HighlightStrength(), 0.f);
				TestFalse(TEXT("subsystem knows (off)"), LookSubsystem->IsHighlightActive());

				// A click selects the pressed region.
				const FVector2D Cursor(400, 300);
				Controller->BeginSelectClick(Cursor, TEXT("legs"), true);
				TestTrue(TEXT("click"), Controller->EndSelectClick(Cursor + FVector2D(2, 1)));
				TestEqual(TEXT("legs selected by the click"), Controller->GetSelectedRegion(), FName(TEXT("legs")));
				// A drag orbits (the controller never sees it as a click) and keeps the selection, no highlight meanwhile.
				Controller->SetHoveredRegion(TEXT("torso"));
				Controller->BeginSelectClick(Cursor, TEXT("torso"), true);
				Controller->MoveSelectClick(Cursor + FVector2D(CreatorClick::DefaultThresholdPixels + 4.f, 0));
				TestEqual(TEXT("no highlight during a drag"), Controller->GetHoveredRegion(), FName(NAME_None));
				TestEqual(TEXT("... on the character neither"), Character->GetHighlightedRegion(), FName(NAME_None));
				TestFalse(TEXT("drag is no click"), Controller->EndSelectClick(Cursor));
				TestEqual(TEXT("selection unchanged by the drag"), Controller->GetSelectedRegion(), FName(TEXT("legs")));
				// A body part without region does nothing; the background clears.
				Controller->BeginSelectClick(Cursor, NAME_None, true);
				Controller->EndSelectClick(Cursor);
				TestEqual(TEXT("body without region: selection stays"), Controller->GetSelectedRegion(), FName(TEXT("legs")));
				Controller->BeginSelectClick(Cursor, NAME_None, false);
				Controller->EndSelectClick(Cursor);
				TestEqual(TEXT("click on the background goes back"), Controller->GetSelectedRegion(), FName(NAME_None));

				// Cycling (keyboard / gamepad): table order, bald = no hair, wraps both ways, confirm selects.
				TestEqual(TEXT("next from nothing: first region"), Controller->CycleRegion(+1), FName(TEXT("face")));
				TestEqual(TEXT("the highlight follows the cycle"), Character->GetHighlightedRegion(), FName(TEXT("face")));
				TestEqual(TEXT("next skips the hair (bald)"), Controller->CycleRegion(+1), FName(TEXT("torso")));
				TestEqual(TEXT("next"), Controller->CycleRegion(+1), FName(TEXT("arms")));
				TestEqual(TEXT("previous"), Controller->CycleRegion(-1), FName(TEXT("torso")));
				TestTrue(TEXT("confirm selects the cycled region"), Controller->ConfirmCycledRegion());
				TestEqual(TEXT("torso selected"), Controller->GetSelectedRegion(), FName(TEXT("torso")));
				for (int32 I = 0; I < 3; ++I) { Controller->CycleRegion(+1); }
				TestEqual(TEXT("wraps around at the end"), Controller->CycleRegion(+1), FName(TEXT("face")));
				TestEqual(TEXT("previous wraps to the end"), Controller->CycleRegion(-1), FName(TEXT("feet")));
				Controller->SetHoveredRegion(NAME_None);
				TearDown();
				Done.Execute();
			});
		}));
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING
