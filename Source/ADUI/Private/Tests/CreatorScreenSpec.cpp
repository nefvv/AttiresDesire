#include "CreatorUiTestWorld.h"

#include "ADWidgets.h"
#include "BodySliders.h"
#include "Blueprint/UserWidget.h"
#include "Components/SizeBox.h"
#include "Components/Slider.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "CreatorScreen.h"
#include "CreatorUiHooks.h"
#include "CreatorViewModel.h"
#include "Framework/Application/SlateApplication.h"
#include "Input/Events.h"

#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING

/** The creator screen (FR-001, FR-010, FR-011, FR-021, spec §8.2): body sliders, region <-> tab, tab -> camera, UI vs camera input. */
BEGIN_DEFINE_SPEC(FCreatorScreenSpec, "AttiresDesire.UI.CreatorScreen",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
	FCreatorUiTestWorld Stage;
	UCreatorScreen* Screen = nullptr;

	/** Runs Body with the screen over the stage once the character is idle, then cleans up. */
	void WithScreen(const TCHAR* WorldName, const FDoneDelegate& Done, TFunction<void(UCreatorViewModel&)> Body);
END_DEFINE_SPEC(FCreatorScreenSpec)

void FCreatorScreenSpec::WithScreen(const TCHAR* WorldName, const FDoneDelegate& Done, TFunction<void(UCreatorViewModel&)> Body)
{
	if (!Stage.Setup(*this, WorldName)) { Stage.TearDown(); Done.Execute(); return; }
	Stage.WhenIdle(FDoneDelegate::CreateLambda([this, Done, Body]()
	{
		Screen = CreateWidget<UCreatorScreen>(Stage.World, UCreatorScreen::StaticClass());
		if (!TestNotNull(TEXT("screen"), Screen)) { Stage.TearDown(); Done.Execute(); return; }
		Screen->AddToRoot();
		UCreatorViewModel* Model = NewObject<UCreatorViewModel>(Screen);
		Model->Initialize(Stage.Character, Stage.Controller);
		Screen->Setup(Model);
		Body(*Model);
		Screen->Close();
		Screen->RemoveFromRoot();
		Screen = nullptr;
		Stage.TearDown();
		Done.Execute();
	}));
}

void FCreatorScreenSpec::Define()
{
	LatentIt("the body panel has one slider per DT_BodySliders row; dragging one drives the character live", FTimespan::FromSeconds(120), [this](const FDoneDelegate& Done)
	{
		WithScreen(TEXT("ADUiScreenSliderWorld"), Done, [this](UCreatorViewModel& Model)
		{
			const TArray<FName> Ids = Stage.Character->GetBodySliderIds();
			TestTrue(TEXT("the table has rows"), Ids.Num() > 0);
			const TArray<TObjectPtr<UADSlider>>& Sliders = Screen->GetBodySliders();
			if (!TestEqual(TEXT("one slider widget per row"), Sliders.Num(), Ids.Num())) { return; }
			for (int32 I = 0; I < Ids.Num(); ++I)
			{
				TestEqual(TEXT("table order"), Sliders[I]->GetSliderId(), Ids[I]);
				TestEqual(TEXT("neutral on the widget"), Sliders[I]->GetShownValue(), 0.5f);
				const FBodySliderRow* Row = Stage.Character->FindBodySliderRow(Ids[I]);
				TestFalse(*FString::Printf(TEXT("%s has a label in the table"), *Ids[I].ToString()), Row->DisplayName.IsEmpty());
			}
			UADSlider* Weight = nullptr;
			for (UADSlider* S : Sliders) { if (S->GetSliderId() == TEXT("weight")) { Weight = S; } }
			if (!TestNotNull(TEXT("weight slider"), Weight)) { return; }

			TArray<FCreatorEditStep> Steps;
			Model.OnEditCommitted.AddLambda([&Steps](const FCreatorEditStep& Step) { Steps.Add(Step); });
			const int32 Updates = Stage.Character->GetAssembler()->GetUpdateCount();

			// What the Slate slider reports during a drag: capture begin, value changes, capture end.
			Weight->HandleCaptureBegin();
			TestTrue(TEXT("a drag over the panel blocks the camera"), CreatorUiHooks::IsCameraInputBlocked());
			for (int32 I = 1; I <= 20; ++I)
			{
				Weight->HandleValueChanged(0.5f + 0.015f * I);
				TestEqual(TEXT("character follows in the same call"), Stage.Character->GetBodySlider(TEXT("weight")), 0.5f + 0.015f * I, 1e-5f);
			}
			TestEqual(TEXT("one step for the whole drag, none before the end"), Steps.Num(), 0);
			Weight->HandleCaptureEnd();
			TestFalse(TEXT("no longer blocking"), CreatorUiHooks::IsCameraInputBlocked());
			TestEqual(TEXT("one step for the drag"), Steps.Num(), 1);
			TestEqual(TEXT("morph weight_max = 2*0.8-1"), Stage.Character->GetBodyMesh()->GetMorphTarget(TEXT("weight_max")), 0.6f, 1e-4f);
			TestEqual(TEXT("no Mutable rebuild"), Stage.Character->GetAssembler()->GetUpdateCount(), Updates);
			TestTrue(TEXT("dirty"), Model.IsDirty());

			// Keyboard / gamepad: a change without capture is one step.
			Weight->HandleValueChanged(0.3f);
			TestEqual(TEXT("single change is a step"), Steps.Num(), 2);

			Weight->HandleResetClicked();
			TestEqual(TEXT("reset to 0.5"), Stage.Character->GetBodySlider(TEXT("weight")), 0.5f);
			TestEqual(TEXT("widget follows the model"), Weight->GetShownValue(), 0.5f);
			TestEqual(TEXT("reset is a step"), Steps.Num(), 3);
			TestEqual(TEXT("no Mutable rebuild at all"), Stage.Character->GetAssembler()->GetUpdateCount(), Updates);
		});
	});

	LatentIt("selecting a body region opens its tab; selecting a tab frames the matching region; back keeps the tab", FTimespan::FromSeconds(120), [this](const FDoneDelegate& Done)
	{
		WithScreen(TEXT("ADUiScreenTabsWorld"), Done, [this](UCreatorViewModel& Model)
		{
			FCharacterData Data = Model.GetData();
			Data.Hair.Style = TEXT("hair_short_01");
			Model.ApplyEdit(TEXT("hair"), Data);
			UADCategoryTabs* Tabs = Screen->GetTabs();
			if (!TestNotNull(TEXT("tabs"), Tabs)) { return; }
			TestEqual(TEXT("nine tabs"), Tabs->GetTabs().Num(), 9);
			TestTrue(TEXT("body tab is selected"), Tabs->FindTab(TEXT("body"))->GetSelected());
			TestTrue(TEXT("hair tab is enabled"), Tabs->FindTab(TEXT("hair"))->GetIsEnabled());
			TestFalse(TEXT("pose tab is disabled"), Tabs->FindTab(TEXT("pose"))->GetIsEnabled());

			// Region -> tab (FR-010): the region table's category and sub-section.
			TestTrue(TEXT("select hair"), Stage.Controller->SelectRegion(TEXT("hair")));
			TestEqual(TEXT("hair tab open"), Model.GetSelectedCategory(), FName("hair"));
			TestTrue(TEXT("hair tab shows selected"), Tabs->FindTab(TEXT("hair"))->GetSelected());
			TestFalse(TEXT("body tab no longer"), Tabs->FindTab(TEXT("body"))->GetSelected());
			TestEqual(TEXT("region mirrored"), Model.GetSelectedRegion(), FName("hair"));
			TestEqual(TEXT("body panel hidden for hair"), Screen->GetBodyPanel()->GetVisibility(), ESlateVisibility::Collapsed);

			Stage.Controller->SelectRegion(TEXT("legs"));
			TestEqual(TEXT("legs opens the body tab"), Model.GetSelectedCategory(), FName("body"));
			TestEqual(TEXT("with the legs sub-section"), Model.GetSelectedSubSection(), FName("legs"));
			TestNotEqual(TEXT("body panel visible again"), Screen->GetBodyPanel()->GetVisibility(), ESlateVisibility::Collapsed);

			Stage.Controller->SelectRegion(TEXT("feet"));
			TestEqual(TEXT("feet opens outfit (shoes)"), Model.GetSelectedCategory(), FName("outfit"));
			TestEqual(TEXT("sub-section shoes"), Model.GetSelectedSubSection(), FName("shoes"));

			// Tab -> camera (data-driven: DT_BodyRegions' category).
			Stage.Controller->ClearSelection();
			Stage.Rig->Tick(1.f);
			TestFalse(TEXT("full view after clearing"), Stage.Rig->IsRegionFocus());
			TestEqual(TEXT("clearing keeps the open tab"), Model.GetSelectedCategory(), FName("outfit"));
			TestEqual(TEXT("region cleared in the model"), Model.GetSelectedRegion(), NAME_None);

			TestEqual(TEXT("hair tab frames the hair region"), Model.GetRegionForCategory(TEXT("hair")), FName("hair"));
			TestEqual(TEXT("face tab frames the face region"), Model.GetRegionForCategory(TEXT("face")), FName("face"));
			TestEqual(TEXT("body is the whole body (three regions)"), Model.GetRegionForCategory(TEXT("body")), NAME_None);
			TestEqual(TEXT("outfit has only the shoes sub-section region: whole body"), Model.GetRegionForCategory(TEXT("outfit")), NAME_None);
			Tabs->FindTab(TEXT("hair"))->OnClicked().Broadcast();
			TestEqual(TEXT("clicking the hair tab selects the hair region"), Stage.Controller->GetSelectedRegion(), FName("hair"));
			Stage.Rig->Tick(1.f);
			TestTrue(TEXT("camera is on the hair framing"), Stage.Rig->IsRegionFocus());
			TestEqual(TEXT("tab still hair"), Model.GetSelectedCategory(), FName("hair"));

			Tabs->FindTab(TEXT("skin"))->OnClicked().Broadcast();
			TestEqual(TEXT("a tab without region returns to the full view"), Stage.Controller->GetSelectedRegion(), NAME_None);
			Stage.Rig->Tick(1.f);
			TestFalse(TEXT("camera left the region focus"), Stage.Rig->IsRegionFocus());
			TestEqual(TEXT("skin tab open"), Model.GetSelectedCategory(), FName("skin"));

			// Back (Escape / Backspace / B) after a region click: selection clears, camera returns, the tab stays.
			Stage.Controller->SelectRegion(TEXT("hair"));
			Stage.Controller->ClearSelection();
			TestEqual(TEXT("selection cleared"), Model.GetSelectedRegion(), NAME_None);
			TestEqual(TEXT("tab stays on hair"), Model.GetSelectedCategory(), FName("hair"));
			TestTrue(TEXT("and still shows as selected"), Tabs->FindTab(TEXT("hair"))->GetSelected());
		});
	});

	LatentIt("the UI keeps the pointer: the panel swallows mouse events and the camera is blocked over it", FTimespan::FromSeconds(120), [this](const FDoneDelegate& Done)
	{
		WithScreen(TEXT("ADUiScreenInputWorld"), Done, [this](UCreatorViewModel& Model)
		{
			TestFalse(TEXT("pointer not over the UI at rest"), CreatorUiHooks::IsCameraInputBlocked());
			Model.BeginEdit(TEXT("drag"));
			TestTrue(TEXT("dragging a UI control blocks"), CreatorUiHooks::IsCameraInputBlocked());
			Model.EndEdit();
			TestFalse(TEXT("released"), CreatorUiHooks::IsCameraInputBlocked());

			// Mouse events on the panel never fall through to the viewport.
			if (FSlateApplication::IsInitialized())
			{
				TSharedRef<SWidget> Panel = Screen->GetSidePanel()->TakeWidget();
				const FGeometry Geometry;
				const FPointerEvent Down(0, FVector2f(10.f, 10.f), FVector2f(10.f, 10.f), TSet<FKey>({ EKeys::LeftMouseButton }), EKeys::LeftMouseButton, 0.f, FModifierKeysState());
				const FPointerEvent Move(0, FVector2f(12.f, 12.f), FVector2f(10.f, 10.f), TSet<FKey>(), EKeys::Invalid, 0.f, FModifierKeysState());
				const FPointerEvent Wheel(0, FVector2f(12.f, 12.f), FVector2f(12.f, 12.f), TSet<FKey>(), EKeys::Invalid, 1.f, FModifierKeysState());
				TestTrue(TEXT("button down handled"), Panel->OnMouseButtonDown(Geometry, Down).IsEventHandled());
				TestTrue(TEXT("button up handled"), Panel->OnMouseButtonUp(Geometry, Down).IsEventHandled());
				TestTrue(TEXT("move handled"), Panel->OnMouseMove(Geometry, Move).IsEventHandled());
				TestTrue(TEXT("wheel handled"), Panel->OnMouseWheel(Geometry, Wheel).IsEventHandled());
				TestNotNull(TEXT("the slider widgets build their Slate tree"), Screen->GetBodySliders()[0]->GetSlider()->TakeWidget().ToSharedPtr().Get());
			}
			else
			{
				AddInfo(TEXT("Slate is not initialized in this run: the panel event swallowing is checked in the render run."));
			}
		});
	});
}

#endif
