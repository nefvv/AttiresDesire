#pragma once

#include "CoreMinimal.h"
#include "CharacterData.h"
#include "UObject/Object.h"
#include "CreatorViewModel.generated.h"

class ACreatorCharacter;
class ACreatorPlayerController;
enum class EItemSlot : uint8;

/** Creator categories (spec §8.2). Ids are lower case and equal the category names of DT_BodyRegions rows. */
namespace CreatorCategories
{
	const FName Body(TEXT("body"));
	const FName Skin(TEXT("skin"));
	const FName Face(TEXT("face"));
	const FName Eyes(TEXT("eyes"));
	const FName Hair(TEXT("hair"));
	const FName Outfit(TEXT("outfit"));
	const FName Accessories(TEXT("accessories"));
	const FName Makeup(TEXT("makeup"));
	const FName Pose(TEXT("pose"));
}

/** One tab of the creator panel. A category without content in the current catalog is disabled. */
struct ADUI_API FCreatorCategory
{
	FName Id;
	FText Label;
	bool bEnabled = false;
};

/**
 * One finished edit for the undo history (task 6): the data before and after, and what was edited. A slider drag
 * is one step however many value changes it had (BeginEdit ... EndEdit).
 */
struct ADUI_API FCreatorEditStep
{
	/** Increases with every committed step. */
	int32 TransactionId = 0;
	/** What was edited, e.g. "body.height". Edits with the same Kind that follow each other may be merged by the history. */
	FName Kind;
	FCharacterData Before;
	FCharacterData After;
};

DECLARE_MULTICAST_DELEGATE_OneParam(FOnCreatorDataChanged, const FCharacterData& /*Data*/);
DECLARE_MULTICAST_DELEGATE_OneParam(FOnCreatorDirtyChanged, bool /*bDirty*/);
DECLARE_MULTICAST_DELEGATE_OneParam(FOnCreatorEditCommitted, const FCreatorEditStep&);
/** The open category (tab) or its sub-section changed. */
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnCreatorCategoryChanged, FName /*Category*/, FName /*SubSection*/);
/** Which region is selected on the character changed (NAME_None = none); the camera follows the controller. */
DECLARE_MULTICAST_DELEGATE_OneParam(FOnCreatorRegionChanged, FName /*RegionId*/);

/**
 * View model of the creator screen (spec §8.3, D21 = plain delegates). Owns the current FCharacterData and the dirty
 * flag, applies every change through ACreatorCharacter::ApplyCharacterData (sliders and colors take effect this frame,
 * only item swaps rebuild) and notifies widgets and the history through native multicast delegates.
 *
 * Edits: a change is a step on the undo stack (task 6). SetBodySlider outside BeginEdit/EndEdit is a step of its own;
 * a slider drag wraps its changes in BeginEdit / EndEdit and is one step. Selecting a category or region is not a step.
 * Undo / redo applies stored data with RestoreData (no step).
 */
UCLASS()
class ADUI_API UCreatorViewModel : public UObject
{
	GENERATED_BODY()

public:
	/** Character is the stage subject; Controller may be null (no camera / region coupling). Reads the character's current data as the saved baseline. */
	void Initialize(ACreatorCharacter* InCharacter, ACreatorPlayerController* InController);
	void Shutdown();

	ACreatorCharacter* GetCharacter() const { return Character.Get(); }
	ACreatorPlayerController* GetController() const { return Controller.Get(); }

	// --- data ---
	const FCharacterData& GetData() const { return Data; }

	/** True while the data differs from the last saved (or loaded) state. */
	bool IsDirty() const { return bDirty; }

	/** The current data is the saved state (after save / load / new). */
	void MarkSaved();

	// --- edits ---

	/** Starts an edit (a drag): changes until EndEdit become one step. Nested calls are counted; the outermost decides the Kind. */
	void BeginEdit(FName Kind);

	/** Ends the edit. When the data differs from the start, OnEditCommitted fires once. */
	void EndEdit();

	bool IsEditing() const { return EditDepth > 0; }

	/** Body slider id (DT_BodySliders row name) -> value in [0, 1]. Applied this frame (morph weights / bone scale). False for unknown sliders. */
	bool SetBodySlider(FName SliderId, float Value);
	float GetBodySlider(FName SliderId) const;
	float GetBodySliderDefault(FName SliderId) const;
	void ResetBodySlider(FName SliderId);

	/** Replaces the data as one step (randomize, reset all, item choices). */
	void ApplyEdit(FName Kind, const FCharacterData& NewData);

	/** Replaces the data without a step (undo / redo, load). */
	void RestoreData(const FCharacterData& NewData);

	// --- body panel content (data-driven from DT_BodySliders) ---
	TArray<FName> GetBodySliderIds() const;
	FText GetBodySliderLabel(FName SliderId) const;

	// --- categories ---
	/** All categories in tab order; bEnabled is true when the catalog / data has content for them (spec §8.2). */
	TArray<FCreatorCategory> GetCategories() const;

	FName GetSelectedCategory() const { return SelectedCategory; }
	FName GetSelectedSubSection() const { return SelectedSubSection; }
	FName GetSelectedRegion() const { return SelectedRegion; }

	/** Opens a category tab (ignored if it is disabled or unknown). With bMoveCamera the camera frames the matching region, or returns to the full view if a region was focused (data-driven from DT_BodyRegions). */
	bool SelectCategory(FName Category, FName SubSection = NAME_None, bool bMoveCamera = true);

	/** Region (row of DT_BodyRegions) a category tab focuses: the only row with that category and no sub-section; NAME_None otherwise (the whole body is the subject, e.g. body). */
	FName GetRegionForCategory(FName Category) const;

	/** Steps to the next / previous enabled category (keyboard / gamepad tab switching). Wraps around. */
	void StepCategory(int32 Direction);

	FOnCreatorDataChanged OnDataChanged;
	FOnCreatorDirtyChanged OnDirtyChanged;
	FOnCreatorEditCommitted OnEditCommitted;
	FOnCreatorCategoryChanged OnCategoryChanged;
	FOnCreatorRegionChanged OnRegionChanged;

private:
	UFUNCTION()
	void HandleRegionSelected(FName RegionId, FName Category, FName SubSection);
	UFUNCTION()
	void HandleSelectionCleared();

	void SetData(const FCharacterData& NewData);
	void ApplyToCharacter();
	void UpdateDirty();
	void CommitIfChanged(FName Kind, const FCharacterData& Before);

	TWeakObjectPtr<ACreatorCharacter> Character;
	TWeakObjectPtr<ACreatorPlayerController> Controller;

	FCharacterData Data;
	FString SavedJson;
	bool bDirty = false;

	int32 EditDepth = 0;
	FName EditKind;
	FCharacterData EditBefore;
	int32 NextTransactionId = 1;

	FName SelectedCategory;
	FName SelectedSubSection;
	FName SelectedRegion;
};
