#pragma once

#include "CoreMinimal.h"
#include "CommonActivatableWidget.h"
#include "CreatorOrbit.h"
#include "Input/UIActionBindingHandle.h"
#include "CreatorScreen.generated.h"

class ACreatorCharacter;
class ACreatorPlayerController;
class UADButton;
class UADCategoryTabs;
class UADPanelFrame;
class UADSlider;
class UCreatorViewModel;
class UHorizontalBox;
class UTextBlock;
class UVerticalBox;

/**
 * The creator screen (spec §8.1, §8.2): the 3D view stays visible on the left (~65 %), the category tabs and the open
 * panel are on the right (~35 %). Camera preset buttons sit over the view; the undo / redo bar is an empty slot for
 * task 6. A CommonUI activatable widget that builds its widget tree in C++ (D38). Logic lives in UCreatorViewModel.
 *
 * Mouse input over the panel or the buttons never reaches the camera (UADPanelFrame swallows it, and the screen
 * registers a camera input blocker with ADGame, see CreatorUiHooks). Tab switching: PageUp / PageDown, gamepad X / Y.
 */
UCLASS()
class ADUI_API UCreatorScreen : public UCommonActivatableWidget
{
	GENERATED_BODY()

public:
	/** Creates the screen for the player, adds it to the viewport and activates it. Null without a player controller or character. */
	static UCreatorScreen* Open(APlayerController* Owner, ACreatorCharacter* Character);

	/** Removes the screen from the viewport and releases the view model. */
	void Close();

	UCreatorViewModel* GetViewModel() const { return ViewModel; }
	UADCategoryTabs* GetTabs() const { return Tabs; }
	UVerticalBox* GetBodyPanel() const { return BodyPanel; }
	UADPanelFrame* GetSidePanel() const { return SidePanel; }
	UHorizontalBox* GetUndoRedoBar() const { return UndoRedoBar; }
	const TArray<TObjectPtr<UADSlider>>& GetBodySliders() const { return BodySliders; }
	UADButton* GetPresetButton(ECreatorCameraPreset Preset) const;

	/** Binds the screen to the view model and fills the panels from the character's data. */
	void Setup(UCreatorViewModel* InViewModel);

	/** True while the pointer is over the panel or a preset button, or a slider is dragged: the camera ignores the mouse. */
	bool IsPointerOverUi() const;

	/** Preset buttons (also used by tests). */
	void ApplyCameraPreset(ECreatorCameraPreset Preset);

	/** The panel the open category shows: sliders for body, a placeholder otherwise (items and colors follow in task 5b). */
	void RefreshPanel();

protected:
	virtual bool Initialize() override;
	virtual void NativeOnActivated() override;
	virtual void NativeOnDeactivated() override;
	/** Gamepad: focus the open tab so D-pad / stick navigation works. Mouse and keyboard: no UI focus, the keys stay with the camera. */
	virtual UWidget* NativeGetDesiredFocusTarget() const override;

private:
	void BuildLayout();
	void RebuildBodySliders();
	void OnCategoryChanged(FName Category, FName SubSection);
	void OnTabPrevious();
	void OnTabNext();
	UADButton* MakePresetButton(const FText& Label, ECreatorCameraPreset Preset);

	UPROPERTY(Transient)
	TObjectPtr<UCreatorViewModel> ViewModel;
	UPROPERTY(Transient)
	TObjectPtr<UADPanelFrame> SidePanel;
	UPROPERTY(Transient)
	TObjectPtr<UADCategoryTabs> Tabs;
	UPROPERTY(Transient)
	TObjectPtr<UVerticalBox> BodyPanel;
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> PlaceholderText;
	UPROPERTY(Transient)
	TObjectPtr<UHorizontalBox> PresetBar;
	UPROPERTY(Transient)
	TObjectPtr<UHorizontalBox> UndoRedoBar;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UADSlider>> BodySliders;
	UPROPERTY(Transient)
	TMap<ECreatorCameraPreset, TObjectPtr<UADButton>> PresetButtons;

	FUIActionBindingHandle TabPreviousHandle;
	FUIActionBindingHandle TabNextHandle;
	FDelegateHandle CategoryHandle;
	FDelegateHandle BlockerHandle;
};
