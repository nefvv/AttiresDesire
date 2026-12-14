#include "ADWidgets.h"

#include "ADUILog.h"
#include "ADUIStyle.h"
#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Components/Border.h"
#include "Components/BorderSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/Slider.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/WrapBox.h"
#include "Styling/CoreStyle.h"

#define LOCTEXT_NAMESPACE "ADWidgets"

namespace
{
	FSlateFontInfo UIFont(int32 Size, const TCHAR* Weight = TEXT("Regular"))
	{
		return FCoreStyle::GetDefaultFontStyle(Weight, Size);
	}

	UTextBlock* MakeText(UWidgetTree& Tree, const FText& Text, int32 Size = 14, const FLinearColor& Color = ADUIPalette::Text)
	{
		UTextBlock* Block = Tree.ConstructWidget<UTextBlock>();
		Block->SetText(Text);
		Block->SetFont(UIFont(Size));
		Block->SetColorAndOpacity(FSlateColor(Color));
		return Block;
	}
}

// --- UADButton ---

UADButton::UADButton(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	Style = UADButtonStyle::StaticClass();
}

bool UADButton::Initialize()
{
	const bool bResult = Super::Initialize();
	if (!WidgetTree)
	{
		WidgetTree = NewObject<UWidgetTree>(this, TEXT("WidgetTree"), RF_Transient);
	}
	BuildTree();
	return bResult;
}

void UADButton::BuildTree()
{
	if (!WidgetTree || WidgetTree->RootWidget)
	{
		return;
	}
	Label = MakeText(*WidgetTree, FText::GetEmpty());
	Frame = WidgetTree->ConstructWidget<UBorder>();
	Frame->SetPadding(FMargin(12.f, 6.f));
	Frame->SetContent(Label);
	WidgetTree->RootWidget = Frame;
	UpdateVisual();
}

void UADButton::SetLabel(const FText& InLabel)
{
	if (Label)
	{
		Label->SetText(InLabel);
	}
}

FText UADButton::GetLabel() const
{
	return Label ? Label->GetText() : FText::GetEmpty();
}

void UADButton::SetOverViewport(bool bInOverViewport)
{
	bOverViewport = bInOverViewport;
	UpdateVisual();
}

void UADButton::SetIsEnabled(bool bInIsEnabled)
{
	Super::SetIsEnabled(bInIsEnabled);
	UpdateVisual();
}

void UADButton::NativeOnSelected(bool bBroadcast) { Super::NativeOnSelected(bBroadcast); UpdateVisual(); }
void UADButton::NativeOnDeselected(bool bBroadcast) { Super::NativeOnDeselected(bBroadcast); UpdateVisual(); }
void UADButton::NativeOnHovered() { Super::NativeOnHovered(); bHoveredState = true; UpdateVisual(); }
void UADButton::NativeOnUnhovered() { Super::NativeOnUnhovered(); bHoveredState = false; bPressedState = false; UpdateVisual(); }
void UADButton::NativeOnPressed() { Super::NativeOnPressed(); bPressedState = true; UpdateVisual(); }
void UADButton::NativeOnReleased() { Super::NativeOnReleased(); bPressedState = false; UpdateVisual(); }

void UADButton::UpdateVisual()
{
	if (!Frame || !Label)
	{
		return;
	}
	const bool bEnabled = GetIsEnabled();
	const bool bSelectedNow = GetSelected();
	FLinearColor Fill = bOverViewport ? ADUIPalette::ViewportButton : ADUIPalette::Button;
	FLinearColor Outline = bOverViewport ? ADUIPalette::PanelEdge : FLinearColor::Transparent;
	float OutlineWidth = bOverViewport ? 1.f : 0.f;
	if (!bEnabled)
	{
		Fill = ADUIPalette::ButtonDisabled;
		Outline = FLinearColor::Transparent;
		OutlineWidth = 0.f;
	}
	else if (bPressedState)
	{
		Fill = ADUIPalette::ButtonPressed;
		Outline = ADUIPalette::Accent;
		OutlineWidth = 1.f;
	}
	else if (bSelectedNow)
	{
		Fill = bHoveredState ? ADUIPalette::ButtonSelectedHover : ADUIPalette::ButtonSelected;
		Outline = ADUIPalette::Accent;
		OutlineWidth = 1.5f;
	}
	else if (bHoveredState)
	{
		Fill = ADUIPalette::ButtonHover;
		Outline = ADUIPalette::Accent;
		OutlineWidth = 1.f;
	}
	Frame->SetBrush(FSlateRoundedBoxBrush(Fill, 6.f, Outline, OutlineWidth));
	Label->SetColorAndOpacity(FSlateColor(bEnabled ? ADUIPalette::Text : ADUIPalette::TextDim));
}

// --- UADPanelFrame ---

bool UADPanelFrame::Initialize()
{
	const bool bResult = Super::Initialize();
	if (!WidgetTree)
	{
		WidgetTree = NewObject<UWidgetTree>(this, TEXT("WidgetTree"), RF_Transient);
	}
	BuildTree();
	return bResult;
}

void UADPanelFrame::BuildTree()
{
	if (!WidgetTree || WidgetTree->RootWidget)
	{
		return;
	}
	UBorder* Frame = WidgetTree->ConstructWidget<UBorder>();
	Frame->SetBrush(FSlateRoundedBoxBrush(ADUIPalette::Panel, 12.f, ADUIPalette::PanelEdge, 1.f));
	Frame->SetPadding(FMargin(18.f, 16.f));
	Content = WidgetTree->ConstructWidget<UVerticalBox>();
	Frame->SetContent(Content);
	WidgetTree->RootWidget = Frame;
}

// --- UADSlider ---

bool UADSlider::Initialize()
{
	const bool bResult = Super::Initialize();
	if (!WidgetTree)
	{
		WidgetTree = NewObject<UWidgetTree>(this, TEXT("WidgetTree"), RF_Transient);
	}
	BuildTree();
	return bResult;
}

void UADSlider::BuildTree()
{
	if (!WidgetTree || WidgetTree->RootWidget)
	{
		return;
	}
	UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>();

	LabelText = MakeText(*WidgetTree, FText::GetEmpty());
	USizeBox* LabelBox = WidgetTree->ConstructWidget<USizeBox>();
	LabelBox->SetWidthOverride(120.f);
	LabelBox->AddChild(LabelText);
	UHorizontalBoxSlot* LabelSlot = Row->AddChildToHorizontalBox(LabelBox);
	LabelSlot->SetVerticalAlignment(VAlign_Center);

	Slider = WidgetTree->ConstructWidget<USlider>();
	Slider->SetMinValue(0.f);
	Slider->SetMaxValue(1.f);
	Slider->SetStepSize(0.005f);
	Slider->SetSliderBarColor(FLinearColor(0.35f, 0.37f, 0.46f, 1.f));
	Slider->SetSliderHandleColor(ADUIPalette::Accent);
	Slider->OnValueChanged.AddDynamic(this, &UADSlider::OnSliderValueChanged);
	Slider->OnMouseCaptureBegin.AddDynamic(this, &UADSlider::OnSliderCaptureBegin);
	Slider->OnMouseCaptureEnd.AddDynamic(this, &UADSlider::OnSliderCaptureEnd);
	Slider->OnControllerCaptureBegin.AddDynamic(this, &UADSlider::OnSliderCaptureBegin);
	Slider->OnControllerCaptureEnd.AddDynamic(this, &UADSlider::OnSliderCaptureEnd);
	UHorizontalBoxSlot* SliderSlot = Row->AddChildToHorizontalBox(Slider);
	SliderSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	SliderSlot->SetVerticalAlignment(VAlign_Center);

	ValueText = MakeText(*WidgetTree, FText::GetEmpty());
	ValueText->SetJustification(ETextJustify::Right);
	USizeBox* ValueBox = WidgetTree->ConstructWidget<USizeBox>();
	ValueBox->SetWidthOverride(44.f);
	ValueBox->AddChild(ValueText);
	UHorizontalBoxSlot* ValueSlot = Row->AddChildToHorizontalBox(ValueBox);
	ValueSlot->SetPadding(FMargin(8.f, 0.f, 8.f, 0.f));
	ValueSlot->SetVerticalAlignment(VAlign_Center);

	ResetButton = CreateWidget<UADButton>(this);
	ResetButton->SetLabel(LOCTEXT("Reset", "Reset"));
	ResetButton->OnClicked().AddUObject(this, &UADSlider::HandleResetClicked);
	Row->AddChildToHorizontalBox(ResetButton)->SetVerticalAlignment(VAlign_Center);

	WidgetTree->RootWidget = Row;
}

void UADSlider::Setup(UCreatorViewModel* InViewModel, FName InSliderId)
{
	if (ViewModel && DataChangedHandle.IsValid())
	{
		ViewModel->OnDataChanged.Remove(DataChangedHandle);
	}
	ViewModel = InViewModel;
	SliderId = InSliderId;
	if (ViewModel)
	{
		DataChangedHandle = ViewModel->OnDataChanged.AddUObject(this, &UADSlider::OnDataChanged);
	}
	if (LabelText && ViewModel)
	{
		LabelText->SetText(ViewModel->GetBodySliderLabel(SliderId));
	}
	Refresh();
}

float UADSlider::GetShownValue() const
{
	return Slider ? Slider->GetValue() : 0.f;
}

void UADSlider::Refresh()
{
	if (!ViewModel || !Slider)
	{
		return;
	}
	const float Value = ViewModel->GetBodySlider(SliderId);
	if (!FMath::IsNearlyEqual(Slider->GetValue(), Value, 1e-5f))
	{
		Slider->SetValue(Value); // no OnValueChanged for code changes
	}
	FNumberFormattingOptions NoDecimals;
	NoDecimals.MaximumFractionalDigits = 0;
	ValueText->SetText(FText::AsNumber(Value * 100.f, &NoDecimals));
}

void UADSlider::OnDataChanged(const FCharacterData&)
{
	Refresh();
}

void UADSlider::HandleValueChanged(float Value)
{
	if (!ViewModel)
	{
		return;
	}
	if (bCaptured)
	{
		ViewModel->SetBodySlider(SliderId, Value); // inside the drag's edit
	}
	else
	{
		// Keyboard / gamepad step or a click on the bar: one step each.
		ViewModel->BeginEdit(FName(*FString::Printf(TEXT("body.%s"), *SliderId.ToString())));
		ViewModel->SetBodySlider(SliderId, Value);
		ViewModel->EndEdit();
	}
}

void UADSlider::HandleCaptureBegin()
{
	if (ViewModel && !bCaptured)
	{
		bCaptured = true;
		ViewModel->BeginEdit(FName(*FString::Printf(TEXT("body.%s"), *SliderId.ToString())));
	}
}

void UADSlider::HandleCaptureEnd()
{
	if (ViewModel && bCaptured)
	{
		bCaptured = false;
		ViewModel->EndEdit();
	}
}

void UADSlider::HandleResetClicked()
{
	if (ViewModel)
	{
		ViewModel->ResetBodySlider(SliderId);
	}
}

void UADSlider::OnSliderValueChanged(float Value) { HandleValueChanged(Value); }
void UADSlider::OnSliderCaptureBegin() { HandleCaptureBegin(); }
void UADSlider::OnSliderCaptureEnd() { HandleCaptureEnd(); }

// --- UADCategoryTabs ---

bool UADCategoryTabs::Initialize()
{
	const bool bResult = Super::Initialize();
	if (!WidgetTree)
	{
		WidgetTree = NewObject<UWidgetTree>(this, TEXT("WidgetTree"), RF_Transient);
	}
	BuildTree();
	return bResult;
}

void UADCategoryTabs::BuildTree()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		Wrap = WidgetTree->ConstructWidget<UWrapBox>();
		Wrap->SetInnerSlotPadding(FVector2D(6.f, 6.f));
		WidgetTree->RootWidget = Wrap;
	}
}

void UADCategoryTabs::Setup(UCreatorViewModel* InViewModel)
{
	if (ViewModel && CategoryHandle.IsValid())
	{
		ViewModel->OnCategoryChanged.Remove(CategoryHandle);
	}
	ViewModel = InViewModel;
	Rebuild();
	if (ViewModel)
	{
		CategoryHandle = ViewModel->OnCategoryChanged.AddUObject(this, &UADCategoryTabs::RefreshSelection);
	}
}

UADButton* UADCategoryTabs::FindTab(FName CategoryId) const
{
	const int32 Index = TabIds.IndexOfByKey(CategoryId);
	return Tabs.IsValidIndex(Index) ? Tabs[Index].Get() : nullptr;
}

void UADCategoryTabs::Rebuild()
{
	if (!Wrap || !WidgetTree)
	{
		return;
	}
	Wrap->ClearChildren();
	Tabs.Reset();
	TabIds.Reset();
	if (!ViewModel)
	{
		return;
	}
	for (const FCreatorCategory& Category : ViewModel->GetCategories())
	{
		UADButton* Tab = CreateWidget<UADButton>(this);
		Tab->SetLabel(Category.Label);
		Tab->SetIsSelectable(true);
		Tab->SetIsInteractableWhenSelected(true);
		Tab->SetIsEnabled(Category.bEnabled);
		const FName Id = Category.Id;
		TWeakObjectPtr<UCreatorViewModel> WeakModel = ViewModel;
		Tab->OnClicked().AddWeakLambda(this, [WeakModel, Id]()
		{
			if (UCreatorViewModel* Model = WeakModel.Get())
			{
				Model->SelectCategory(Id);
			}
		});
		Wrap->AddChildToWrapBox(Tab);
		Tabs.Add(Tab);
		TabIds.Add(Id);
	}
	RefreshSelection(ViewModel->GetSelectedCategory(), ViewModel->GetSelectedSubSection());
}

void UADCategoryTabs::RefreshSelection(FName Category, FName)
{
	for (int32 I = 0; I < Tabs.Num(); ++I)
	{
		if (Tabs[I])
		{
			if (TabIds[I] == Category)
			{
				Tabs[I]->SetIsSelected(true, /*bGiveClickFeedback*/ false);
			}
			else if (Tabs[I]->GetSelected())
			{
				Tabs[I]->ClearSelection();
			}
		}
	}
}

#undef LOCTEXT_NAMESPACE
