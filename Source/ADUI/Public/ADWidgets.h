#pragma once

#include "CoreMinimal.h"
#include "CommonButtonBase.h"
#include "CommonUserWidget.h"
#include "CreatorViewModel.h"
#include "ADWidgets.generated.h"

class UBorder;
class UHorizontalBox;
class USlider;
class UTextBlock;
class UVerticalBox;
class UWrapBox;

/**
 * Creator button: CommonUI button (focus, gamepad / keyboard activation, selection) with a text label. It draws its own
 * rounded background from the ADUIPalette in every state, so the look needs no Blueprint style asset (D38); the CommonUI
 * style class it uses only carries transparent brushes. Selectable when used as a tab.
 */
UCLASS()
class ADUI_API UADButton : public UCommonButtonBase
{
	GENERATED_BODY()

public:
	UADButton(const FObjectInitializer& ObjectInitializer);

	void SetLabel(const FText& InLabel);
	FText GetLabel() const;
	/** Darker translucent base with an outline for buttons over the 3D view. */
	void SetOverViewport(bool bOverViewport);

	virtual void SetIsEnabled(bool bInIsEnabled) override;

protected:
	virtual bool Initialize() override;
	virtual void NativeOnSelected(bool bBroadcast) override;
	virtual void NativeOnDeselected(bool bBroadcast) override;
	virtual void NativeOnHovered() override;
	virtual void NativeOnUnhovered() override;
	virtual void NativeOnPressed() override;
	virtual void NativeOnReleased() override;

private:
	void BuildTree();
	void UpdateVisual();

	UPROPERTY(Transient)
	TObjectPtr<UBorder> Frame;
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> Label;
	bool bOverViewport = false;
	bool bHoveredState = false;
	bool bPressedState = false;
};

/**
 * Frame of the side panel: a CommonUI user widget that swallows every mouse event reaching it, so clicks, drags and the
 * wheel over the panel never fall through to the game viewport (camera orbit / pan / zoom, region picking).
 */
UCLASS()
class ADUI_API UADPanelFrame : public UCommonUserWidget
{
	GENERATED_BODY()

public:
	/** The container to put content into. */
	UVerticalBox* GetContentBox() const { return Content; }

protected:
	virtual bool Initialize() override;
	void BuildTree();
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override { return FReply::Handled(); }
	virtual FReply NativeOnMouseButtonUp(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override { return FReply::Handled(); }
	virtual FReply NativeOnMouseButtonDoubleClick(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override { return FReply::Handled(); }
	virtual FReply NativeOnMouseMove(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override { return FReply::Handled(); }
	virtual FReply NativeOnMouseWheel(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override { return FReply::Handled(); }

private:
	UPROPERTY(Transient)
	TObjectPtr<UVerticalBox> Content;
};

/**
 * One body slider row: label, slider, value and a reset button (FR-021). Live while dragging: every value change goes to
 * the view model (same frame, morph weights / bone scale, no Mutable rebuild); the drag is one edit step (BeginEdit on
 * mouse capture, EndEdit on release). Keyboard / gamepad changes without capture are single steps.
 */
UCLASS()
class ADUI_API UADSlider : public UCommonUserWidget
{
	GENERATED_BODY()

public:
	/** Binds the row to Slider (id in DT_BodySliders); the label comes from the table. */
	void Setup(UCreatorViewModel* InViewModel, FName InSliderId);

	FName GetSliderId() const { return SliderId; }
	USlider* GetSlider() const { return Slider; }
	UADButton* GetResetButton() const { return ResetButton; }
	float GetShownValue() const;

	/** What the slider widget does on a value change (also used by tests): applies Value through the view model. */
	void HandleValueChanged(float Value);
	void HandleCaptureBegin();
	void HandleCaptureEnd();
	void HandleResetClicked();

protected:
	virtual bool Initialize() override;
	void BuildTree();

private:
	UFUNCTION()
	void OnSliderValueChanged(float Value);
	UFUNCTION()
	void OnSliderCaptureBegin();
	UFUNCTION()
	void OnSliderCaptureEnd();
	void OnDataChanged(const FCharacterData& Data);
	void Refresh();

	UPROPERTY(Transient)
	TObjectPtr<UCreatorViewModel> ViewModel;
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> LabelText;
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> ValueText;
	UPROPERTY(Transient)
	TObjectPtr<USlider> Slider;
	UPROPERTY(Transient)
	TObjectPtr<UADButton> ResetButton;

	FName SliderId;
	FDelegateHandle DataChangedHandle;
	bool bCaptured = false;
};

/** The category tabs (spec §8.2). Disabled categories are shown dimmed and cannot be opened. Selection follows the view model. */
UCLASS()
class ADUI_API UADCategoryTabs : public UCommonUserWidget
{
	GENERATED_BODY()

public:
	void Setup(UCreatorViewModel* InViewModel);

	/** Tab buttons in category order. */
	const TArray<TObjectPtr<UADButton>>& GetTabs() const { return Tabs; }
	UADButton* FindTab(FName CategoryId) const;

protected:
	virtual bool Initialize() override;
	void BuildTree();

private:
	void Rebuild();
	void RefreshSelection(FName Category, FName SubSection);

	UPROPERTY(Transient)
	TObjectPtr<UCreatorViewModel> ViewModel;
	UPROPERTY(Transient)
	TObjectPtr<UWrapBox> Wrap;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UADButton>> Tabs;
	TArray<FName> TabIds;
	FDelegateHandle CategoryHandle;
};
