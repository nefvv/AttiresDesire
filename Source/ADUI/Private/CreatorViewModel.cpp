#include "CreatorViewModel.h"

#include "ADUILog.h"
#include "BodySliders.h"
#include "CharacterDataJson.h"
#include "CreatorCharacter.h"
#include "CreatorPlayerController.h"
#include "ItemDefinition.h"

#define LOCTEXT_NAMESPACE "CreatorViewModel"

namespace
{
	/**
	 * What a category shows. Enabled when the character has content for it: body sliders, a worn-item slot with at least
	 * one non-retired item in the catalog, or an intrinsic CharacterData field that is edited by color (skin tone, iris).
	 */
	struct FCategoryDef
	{
		FName Id;
		FText Label;
		TArray<EItemSlot> Slots;
		bool bBodySliders = false;
		/** Skin tone and iris color exist in CharacterData whatever the catalog holds (FR-022, FR-023). */
		bool bIntrinsic = false;
	};

	const TArray<FCategoryDef>& Definitions()
	{
		static const TArray<FCategoryDef> Defs = {
			{ CreatorCategories::Body, LOCTEXT("CatBody", "Body"), {}, true, false },
			{ CreatorCategories::Skin, LOCTEXT("CatSkin", "Skin"), {}, false, true },
			{ CreatorCategories::Face, LOCTEXT("CatFace", "Face"), { EItemSlot::Brows, EItemSlot::Mouth, EItemSlot::FaceDetail }, false, false },
			{ CreatorCategories::Eyes, LOCTEXT("CatEyes", "Eyes"), { EItemSlot::Eyes }, false, true },
			{ CreatorCategories::Hair, LOCTEXT("CatHair", "Hair"), { EItemSlot::Hair }, false, false },
			{ CreatorCategories::Outfit, LOCTEXT("CatOutfit", "Outfit"),
				{ EItemSlot::Top, EItemSlot::Bottom, EItemSlot::FullBody, EItemSlot::Outerwear, EItemSlot::Legwear, EItemSlot::Shoes }, false, false },
			{ CreatorCategories::Accessories, LOCTEXT("CatAccessories", "Accessories"), { EItemSlot::Accessory }, false, false },
			{ CreatorCategories::Makeup, LOCTEXT("CatMakeup", "Make-up"),
				{ EItemSlot::Lipstick, EItemSlot::Blush, EItemSlot::Eyeshadow, EItemSlot::Eyeliner }, false, false },
			{ CreatorCategories::Pose, LOCTEXT("CatPose", "Pose"), { EItemSlot::Pose }, false, false },
		};
		return Defs;
	}

	FString Key(FName SliderId)
	{
		return SliderId.ToString();
	}
}

void UCreatorViewModel::Initialize(ACreatorCharacter* InCharacter, ACreatorPlayerController* InController)
{
	Shutdown();
	Character = InCharacter;
	Controller = InController;
	Data = InCharacter ? InCharacter->ReadCharacterData() : FCharacterData();
	SavedJson = FCharacterDataJson::ToJsonString(Data);
	bDirty = false;
	SelectedCategory = CreatorCategories::Body;
	SelectedSubSection = NAME_None;
	SelectedRegion = NAME_None;
	if (InController)
	{
		InController->OnRegionSelected.AddDynamic(this, &UCreatorViewModel::HandleRegionSelected);
		InController->OnSelectionCleared.AddDynamic(this, &UCreatorViewModel::HandleSelectionCleared);
	}
}

void UCreatorViewModel::Shutdown()
{
	if (ACreatorPlayerController* PC = Controller.Get())
	{
		PC->OnRegionSelected.RemoveDynamic(this, &UCreatorViewModel::HandleRegionSelected);
		PC->OnSelectionCleared.RemoveDynamic(this, &UCreatorViewModel::HandleSelectionCleared);
	}
	Controller.Reset();
	Character.Reset();
	EditDepth = 0;
}

void UCreatorViewModel::MarkSaved()
{
	SavedJson = FCharacterDataJson::ToJsonString(Data);
	UpdateDirty();
}

void UCreatorViewModel::UpdateDirty()
{
	const bool bNow = FCharacterDataJson::ToJsonString(Data) != SavedJson;
	if (bNow != bDirty)
	{
		bDirty = bNow;
		OnDirtyChanged.Broadcast(bDirty);
	}
}

void UCreatorViewModel::ApplyToCharacter()
{
	if (ACreatorCharacter* C = Character.Get())
	{
		// Sliders and colors: this frame. Items: the assembler rebuilds asynchronously (spec §5.3).
		C->ApplyCharacterData(Data);
	}
}

void UCreatorViewModel::SetData(const FCharacterData& NewData)
{
	Data = NewData;
	ApplyToCharacter();
	UpdateDirty();
	OnDataChanged.Broadcast(Data);
}

void UCreatorViewModel::BeginEdit(FName Kind)
{
	if (EditDepth++ == 0)
	{
		EditKind = Kind;
		EditBefore = Data;
	}
}

void UCreatorViewModel::EndEdit()
{
	if (EditDepth <= 0)
	{
		return;
	}
	if (--EditDepth == 0)
	{
		CommitIfChanged(EditKind, EditBefore);
		EditBefore = FCharacterData();
	}
}

void UCreatorViewModel::CommitIfChanged(FName Kind, const FCharacterData& Before)
{
	if (FCharacterDataJson::ToJsonString(Before) == FCharacterDataJson::ToJsonString(Data))
	{
		return;
	}
	FCreatorEditStep Step;
	Step.TransactionId = NextTransactionId++;
	Step.Kind = Kind;
	Step.Before = Before;
	Step.After = Data;
	OnEditCommitted.Broadcast(Step);
}

float UCreatorViewModel::GetBodySliderDefault(FName SliderId) const
{
	const ACreatorCharacter* C = Character.Get();
	const FBodySliderRow* Row = C ? C->FindBodySliderRow(SliderId) : nullptr;
	return Row ? Row->DefaultValue : 0.5f;
}

float UCreatorViewModel::GetBodySlider(FName SliderId) const
{
	const float* Value = Data.Body.Find(Key(SliderId));
	return Value ? *Value : GetBodySliderDefault(SliderId);
}

bool UCreatorViewModel::SetBodySlider(FName SliderId, float Value)
{
	const ACreatorCharacter* C = Character.Get();
	if (!C || !C->FindBodySliderRow(SliderId))
	{
		return false;
	}
	const float Clamped = FMath::Clamp(Value, 0.f, 1.f);
	if (FMath::IsNearlyEqual(Clamped, GetBodySlider(SliderId), 1e-6f))
	{
		return true;
	}
	const bool bOwnStep = !IsEditing();
	if (bOwnStep)
	{
		BeginEdit(FName(*FString::Printf(TEXT("body.%s"), *SliderId.ToString())));
	}
	FCharacterData Next = Data;
	if (FMath::IsNearlyEqual(Clamped, GetBodySliderDefault(SliderId), 1e-4f))
	{
		Next.Body.Remove(Key(SliderId)); // neutral is stored as "missing" so a reset equals the untouched data
	}
	else
	{
		Next.Body.Add(Key(SliderId), Clamped);
	}
	SetData(Next);
	if (bOwnStep)
	{
		EndEdit();
	}
	return true;
}

void UCreatorViewModel::ResetBodySlider(FName SliderId)
{
	SetBodySlider(SliderId, GetBodySliderDefault(SliderId));
}

void UCreatorViewModel::ApplyEdit(FName Kind, const FCharacterData& NewData)
{
	BeginEdit(Kind);
	SetData(NewData);
	EndEdit();
}

void UCreatorViewModel::RestoreData(const FCharacterData& NewData)
{
	SetData(NewData);
}

TArray<FName> UCreatorViewModel::GetBodySliderIds() const
{
	const ACreatorCharacter* C = Character.Get();
	return C ? C->GetBodySliderIds() : TArray<FName>();
}

FText UCreatorViewModel::GetBodySliderLabel(FName SliderId) const
{
	const ACreatorCharacter* C = Character.Get();
	const FBodySliderRow* Row = C ? C->FindBodySliderRow(SliderId) : nullptr;
	return Row && !Row->DisplayName.IsEmpty() ? Row->DisplayName : FText::FromName(SliderId);
}

TArray<FCreatorCategory> UCreatorViewModel::GetCategories() const
{
	const ACreatorCharacter* C = Character.Get();
	TArray<FCreatorCategory> Out;
	for (const FCategoryDef& Def : Definitions())
	{
		FCreatorCategory Category;
		Category.Id = Def.Id;
		Category.Label = Def.Label;
		bool bContent = Def.bIntrinsic || (Def.bBodySliders && C && C->GetBodySliderIds().Num() > 0);
		if (C && !Def.Slots.IsEmpty())
		{
			for (const TObjectPtr<UItemDefinition>& Item : C->GetItems())
			{
				if (Item && !Item->bRetired && Def.Slots.Contains(Item->Slot))
				{
					bContent = true;
					break;
				}
			}
		}
		Category.bEnabled = bContent;
		Out.Add(MoveTemp(Category));
	}
	return Out;
}

FName UCreatorViewModel::GetRegionForCategory(FName Category) const
{
	const ACreatorCharacter* C = Character.Get();
	if (!C)
	{
		return NAME_None;
	}
	FName Found;
	for (const FName& RegionId : C->GetRegionIds())
	{
		const FBodyRegionRow* Row = C->FindRegion(RegionId);
		if (Row && Row->Category == Category)
		{
			if (!Found.IsNone() || !Row->SubSection.IsNone())
			{
				return NAME_None; // several regions share the category (or it is a sub-section): the category frames the whole body
			}
			Found = RegionId;
		}
	}
	return Found;
}

bool UCreatorViewModel::SelectCategory(FName Category, FName SubSection, bool bMoveCamera)
{
	const FCreatorCategory* Match = nullptr;
	const TArray<FCreatorCategory> All = GetCategories();
	for (const FCreatorCategory& Candidate : All)
	{
		if (Candidate.Id == Category)
		{
			Match = &Candidate;
		}
	}
	if (!Match || !Match->bEnabled)
	{
		return false;
	}
	const bool bChanged = SelectedCategory != Category || SelectedSubSection != SubSection;
	SelectedCategory = Category;
	SelectedSubSection = SubSection;
	if (bMoveCamera)
	{
		if (ACreatorPlayerController* PC = Controller.Get())
		{
			const FName Region = GetRegionForCategory(Category);
			if (!Region.IsNone() && PC->SelectRegion(Region))
			{
				// the region broadcast re-enters HandleRegionSelected with the same state
			}
			else if (!PC->GetSelectedRegion().IsNone())
			{
				PC->ClearSelection(); // back to the full view, HandleSelectionCleared follows
			}
		}
	}
	if (bChanged)
	{
		OnCategoryChanged.Broadcast(SelectedCategory, SelectedSubSection);
	}
	return true;
}

void UCreatorViewModel::StepCategory(int32 Direction)
{
	const TArray<FCreatorCategory> All = GetCategories();
	const int32 Count = All.Num();
	int32 Index = All.IndexOfByPredicate([this](const FCreatorCategory& C) { return C.Id == SelectedCategory; });
	const int32 Step = Direction >= 0 ? 1 : -1;
	for (int32 Tries = 0; Tries < Count; ++Tries)
	{
		Index = (Index + Step + Count) % Count;
		if (All[Index].bEnabled)
		{
			SelectCategory(All[Index].Id);
			return;
		}
	}
}

void UCreatorViewModel::HandleRegionSelected(FName RegionId, FName Category, FName SubSection)
{
	SelectedRegion = RegionId;
	if (!SelectCategory(Category, SubSection, /*bMoveCamera*/ false))
	{
		UE_LOG(LogADUI, Verbose, TEXT("Region %s opens category %s, which has no content yet."), *RegionId.ToString(), *Category.ToString());
	}
	OnRegionChanged.Broadcast(SelectedRegion);
}

void UCreatorViewModel::HandleSelectionCleared()
{
	// The open tab stays (the player may still be editing); only the region selection and the camera go back.
	SelectedRegion = NAME_None;
	OnRegionChanged.Broadcast(SelectedRegion);
}

#undef LOCTEXT_NAMESPACE
