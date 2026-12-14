#include "CreatorScreen.h"

#include "ADUILog.h"
#include "ADUIStyle.h"
#include "ADWidgets.h"
#include "Blueprint/WidgetTree.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "CommonInputSubsystem.h"
#include "CreatorCameraRig.h"
#include "CreatorCharacter.h"
#include "CreatorPlayerController.h"
#include "CreatorUiHooks.h"
#include "CreatorViewModel.h"
#include "Input/CommonUIInputTypes.h"
#include "Styling/CoreStyle.h"

#define LOCTEXT_NAMESPACE "CreatorScreen"

UCreatorScreen* UCreatorScreen::Open(APlayerController* Owner, ACreatorCharacter* Character)
{
	ACreatorPlayerController* Controller = Cast<ACreatorPlayerController>(Owner);
	if (!Owner || !Character)
	{
		return nullptr;
	}
	UCreatorScreen* Screen = CreateWidget<UCreatorScreen>(Owner, UCreatorScreen::StaticClass());
	UCreatorViewModel* Model = NewObject<UCreatorViewModel>(Screen);
	Model->Initialize(Character, Controller);
	Screen->Setup(Model);
	Screen->AddToViewport(10);
	Screen->ActivateWidget();
	return Screen;
}

void UCreatorScreen::Close()
{
	if (BlockerHandle.IsValid())
	{
		CreatorUiHooks::RemoveInputBlocker(BlockerHandle);
		BlockerHandle.Reset();
	}
	if (ViewModel)
	{
		ViewModel->OnCategoryChanged.Remove(CategoryHandle);
		ViewModel->Shutdown();
	}
	DeactivateWidget();
	RemoveFromParent();
}

bool UCreatorScreen::Initialize()
{
	const bool bResult = Super::Initialize();
	if (!WidgetTree)
	{
		WidgetTree = NewObject<UWidgetTree>(this, TEXT("WidgetTree"), RF_Transient);
	}
	BuildLayout();
	return bResult;
}

UADButton* UCreatorScreen::MakePresetButton(const FText& Label, ECreatorCameraPreset Preset)
{
	UADButton* Button = CreateWidget<UADButton>(this);
	Button->SetLabel(Label);
	Button->SetOverViewport(true);
	Button->OnClicked().AddUObject(this, &UCreatorScreen::ApplyCameraPreset, Preset);
	UHorizontalBoxSlot* ButtonSlot = PresetBar->AddChildToHorizontalBox(Button);
	ButtonSlot->SetPadding(FMargin(0.f, 0.f, 6.f, 0.f));
	PresetButtons.Add(Preset, Button);
	return Button;
}

void UCreatorScreen::BuildLayout()
{
	if (!WidgetTree || WidgetTree->RootWidget)
	{
		return;
	}
	UHorizontalBox* Root = WidgetTree->ConstructWidget<UHorizontalBox>();
	Root->SetVisibility(ESlateVisibility::SelfHitTestInvisible);

	// Left ~65 %: the 3D view stays untouched (not hit-testable), with the overlay controls.
	UOverlay* ViewArea = WidgetTree->ConstructWidget<UOverlay>();
	ViewArea->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	UHorizontalBoxSlot* ViewSlot = Root->AddChildToHorizontalBox(ViewArea);

	PresetBar = WidgetTree->ConstructWidget<UHorizontalBox>();
	MakePresetButton(LOCTEXT("PresetFull", "Full"), ECreatorCameraPreset::Full);
	MakePresetButton(LOCTEXT("PresetUpper", "Upper"), ECreatorCameraPreset::Upper);
	MakePresetButton(LOCTEXT("PresetFace", "Face"), ECreatorCameraPreset::Face);
	UOverlaySlot* PresetSlot = ViewArea->AddChildToOverlay(PresetBar);
	PresetSlot->SetHorizontalAlignment(HAlign_Left);
	PresetSlot->SetVerticalAlignment(VAlign_Bottom);
	PresetSlot->SetPadding(FMargin(20.f, 0.f, 0.f, 20.f));

	// Slot for the undo / redo buttons (task 6).
	UndoRedoBar = WidgetTree->ConstructWidget<UHorizontalBox>();
	UOverlaySlot* UndoSlot = ViewArea->AddChildToOverlay(UndoRedoBar);
	UndoSlot->SetHorizontalAlignment(HAlign_Right);
	UndoSlot->SetVerticalAlignment(VAlign_Top);
	UndoSlot->SetPadding(FMargin(0.f, 20.f, 20.f, 0.f));

	// Right ~35 %: tabs and the open panel.
	SidePanel = CreateWidget<UADPanelFrame>(this);
	UHorizontalBoxSlot* PanelSlot = Root->AddChildToHorizontalBox(SidePanel);
	PanelSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	PanelSlot->SetPadding(FMargin(0.f, 14.f, 14.f, 14.f));

	// Fill weights 0.65 : 0.35 (spec §8.2).
	FSlateChildSize Left(ESlateSizeRule::Fill);
	Left.Value = 0.65f;
	ViewSlot->SetSize(Left);
	FSlateChildSize Right(ESlateSizeRule::Fill);
	Right.Value = 0.35f;
	PanelSlot->SetSize(Right);
	WidgetTree->RootWidget = Root;
}

void UCreatorScreen::Setup(UCreatorViewModel* InViewModel)
{
	ViewModel = InViewModel;
	if (!ViewModel || !SidePanel)
	{
		UE_LOG(LogADUI, Error, TEXT("CreatorScreen::Setup: no view model (%d) or side panel (%d); tree built: %d"), ViewModel != nullptr, SidePanel != nullptr, WidgetTree && WidgetTree->RootWidget);
		return;
	}
	UVerticalBox* Content = SidePanel->GetContentBox();
	if (!Content || Tabs)
	{
		UE_LOG(LogADUI, Error, TEXT("CreatorScreen::Setup: the side panel has no content box (%d)"), Content != nullptr);
		return;
	}
	Tabs = CreateWidget<UADCategoryTabs>(this);
	Tabs->Setup(ViewModel);
	Content->AddChildToVerticalBox(Tabs)->SetPadding(FMargin(0.f, 0.f, 0.f, 14.f));

	BodyPanel = WidgetTree->ConstructWidget<UVerticalBox>();
	Content->AddChildToVerticalBox(BodyPanel);
	RebuildBodySliders();

	PlaceholderText = WidgetTree->ConstructWidget<UTextBlock>();
	PlaceholderText->SetFont(FCoreStyle::GetDefaultFontStyle("Regular", 14));
	PlaceholderText->SetColorAndOpacity(FSlateColor(ADUIPalette::TextDim));
	PlaceholderText->SetAutoWrapText(true);
	Content->AddChildToVerticalBox(PlaceholderText);

	CategoryHandle = ViewModel->OnCategoryChanged.AddUObject(this, &UCreatorScreen::OnCategoryChanged);
	RefreshPanel();

	BlockerHandle = CreatorUiHooks::AddInputBlocker([Weak = TWeakObjectPtr<UCreatorScreen>(this)]()
	{
		const UCreatorScreen* Screen = Weak.Get();
		return Screen && Screen->IsPointerOverUi();
	});
}

void UCreatorScreen::RebuildBodySliders()
{
	BodyPanel->ClearChildren();
	BodySliders.Reset();
	for (const FName& Id : ViewModel->GetBodySliderIds())
	{
		UADSlider* Row = CreateWidget<UADSlider>(this);
		Row->Setup(ViewModel, Id);
		BodyPanel->AddChildToVerticalBox(Row)->SetPadding(FMargin(0.f, 0.f, 0.f, 8.f));
		BodySliders.Add(Row);
	}
}

void UCreatorScreen::OnCategoryChanged(FName, FName)
{
	RefreshPanel();
}

void UCreatorScreen::RefreshPanel()
{
	if (!ViewModel || !BodyPanel || !PlaceholderText)
	{
		return;
	}
	const FName Category = ViewModel->GetSelectedCategory();
	const bool bBody = Category == CreatorCategories::Body;
	BodyPanel->SetVisibility(bBody ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
	PlaceholderText->SetVisibility(bBody ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);
	if (!bBody)
	{
		FText Label = FText::FromName(Category);
		for (const FCreatorCategory& C : ViewModel->GetCategories())
		{
			if (C.Id == Category)
			{
				Label = C.Label;
			}
		}
		PlaceholderText->SetText(FText::Format(LOCTEXT("PanelSoon", "{0}: the options for this category follow in the next update."), Label));
	}
}

UADButton* UCreatorScreen::GetPresetButton(ECreatorCameraPreset Preset) const
{
	const TObjectPtr<UADButton>* Found = PresetButtons.Find(Preset);
	return Found ? Found->Get() : nullptr;
}

bool UCreatorScreen::IsPointerOverUi() const
{
	if (ViewModel && ViewModel->IsEditing())
	{
		return true; // a slider is being dragged
	}
	if (SidePanel && SidePanel->IsHovered())
	{
		return true;
	}
	for (const TPair<ECreatorCameraPreset, TObjectPtr<UADButton>>& Pair : PresetButtons)
	{
		if (Pair.Value && Pair.Value->IsHovered())
		{
			return true;
		}
	}
	return false;
}

void UCreatorScreen::ApplyCameraPreset(ECreatorCameraPreset Preset)
{
	const ACreatorPlayerController* Controller = ViewModel ? ViewModel->GetController() : nullptr;
	if (ACreatorCameraRig* Rig = Controller ? Cast<ACreatorCameraRig>(Controller->GetPawn()) : nullptr)
	{
		Rig->ApplyPreset(Preset);
	}
}

void UCreatorScreen::NativeOnActivated()
{
	Super::NativeOnActivated();
	TabPreviousHandle = RegisterUIActionBinding(FBindUIActionArgs(ADUIActions::TabPrevious(), false, FSimpleDelegate::CreateUObject(this, &UCreatorScreen::OnTabPrevious)));
	TabNextHandle = RegisterUIActionBinding(FBindUIActionArgs(ADUIActions::TabNext(), false, FSimpleDelegate::CreateUObject(this, &UCreatorScreen::OnTabNext)));
}

void UCreatorScreen::NativeOnDeactivated()
{
	TabPreviousHandle.Unregister();
	TabNextHandle.Unregister();
	Super::NativeOnDeactivated();
}

UWidget* UCreatorScreen::NativeGetDesiredFocusTarget() const
{
	const UCommonInputSubsystem* Input = UCommonInputSubsystem::Get(GetOwningLocalPlayer());
	if (!Input || Input->GetCurrentInputType() != ECommonInputType::Gamepad || !Tabs || !ViewModel)
	{
		return nullptr;
	}
	return Tabs->FindTab(ViewModel->GetSelectedCategory());
}

void UCreatorScreen::OnTabPrevious()
{
	if (ViewModel)
	{
		ViewModel->StepCategory(-1);
	}
}

void UCreatorScreen::OnTabNext()
{
	if (ViewModel)
	{
		ViewModel->StepCategory(+1);
	}
}

#undef LOCTEXT_NAMESPACE
