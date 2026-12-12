#include "CreatorDevPanel.h"

#if !UE_BUILD_SHIPPING

#include "ADGameLog.h"
#include "CreatorCharacter.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "ItemDefinition.h"
#include "Framework/Application/SlateApplication.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "CreatorDevPanel"

namespace
{
	/** Number of panel sliders being dragged (mouse captured). */
	int32 GDraggingSliders = 0;

	class SCreatorDevPanel : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SCreatorDevPanel) {}
			SLATE_ARGUMENT(TWeakObjectPtr<ACreatorCharacter>, Character)
		SLATE_END_ARGS()

		void Construct(const FArguments& InArgs);

		// The panel swallows every mouse event that reaches it, so nothing falls through to the game viewport (camera).
		virtual FReply OnMouseButtonDown(const FGeometry&, const FPointerEvent&) override { return FReply::Handled(); }
		virtual FReply OnMouseButtonUp(const FGeometry&, const FPointerEvent&) override { return FReply::Handled(); }
		virtual FReply OnMouseButtonDoubleClick(const FGeometry&, const FPointerEvent&) override { return FReply::Handled(); }
		virtual FReply OnMouseMove(const FGeometry&, const FPointerEvent&) override { return FReply::Handled(); }
		virtual FReply OnMouseWheel(const FGeometry&, const FPointerEvent&) override { return FReply::Handled(); }

	private:
		TSharedRef<SWidget> MakeSlider(FName SliderId);
		TSharedRef<SWidget> MakeItemRow(EItemSlot Slot, const TArray<FName>& ItemIds);

		TWeakObjectPtr<ACreatorCharacter> Character;
	};

	TSharedRef<SWidget> SCreatorDevPanel::MakeSlider(FName SliderId)
	{
		const TWeakObjectPtr<ACreatorCharacter> Weak = Character;
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 8, 0)
			[
				SNew(SBox).WidthOverride(70.f)
				[
					SNew(STextBlock).Text(FText::FromName(SliderId)) // slider ids come from DT_BodySliders
				]
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				SNew(SBox).HeightOverride(22.f)
				[
					SNew(SSlider)
					.Value_Lambda([Weak, SliderId]() { return Weak.IsValid() ? Weak->GetBodySlider(SliderId) : 0.5f; })
					.OnValueChanged_Lambda([Weak, SliderId](float V) { CreatorDevPanel::SetBodySlider(Weak.Get(), SliderId, V); })
					.OnMouseCaptureBegin_Lambda([]() { ++GDraggingSliders; })
					.OnMouseCaptureEnd_Lambda([]() { GDraggingSliders = FMath::Max(0, GDraggingSliders - 1); })
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0, 0, 0)
			[
				SNew(SBox).WidthOverride(40.f)
				[
					SNew(STextBlock).Text_Lambda([Weak, SliderId]()
					{
						return FText::FromString(FString::Printf(TEXT("%.2f"), Weak.IsValid() ? Weak->GetBodySlider(SliderId) : 0.f));
					})
				]
			];
	}

	TSharedRef<SWidget> SCreatorDevPanel::MakeItemRow(EItemSlot Slot, const TArray<FName>& ItemIds)
	{
		const TWeakObjectPtr<ACreatorCharacter> Weak = Character;
		TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 8, 0)
			[
				SNew(SBox).WidthOverride(70.f)
				[
					SNew(STextBlock).Text(FText::FromString(ItemSlots::ParameterName(Slot)))
				]
			];
		// "none" plus one button per catalog item; the worn one is marked with '>' (same state `ad.Item` prints).
		TArray<FName> Choices = { NAME_None };
		Choices.Append(ItemIds);
		for (const FName& ItemId : Choices)
		{
			Row->AddSlot().AutoWidth().Padding(0, 0, 4, 0)
			[
				SNew(SButton)
				.OnClicked_Lambda([Weak, Slot, ItemId]()
				{
					CreatorDevPanel::WearItem(Weak.Get(), Slot, ItemId);
					return FReply::Handled();
				})
				[
					SNew(STextBlock).Text_Lambda([Weak, Slot, ItemId]()
					{
						const UCharacterAssembler* Assembler = Weak.IsValid() ? Weak->GetAssembler() : nullptr;
						const bool bWorn = Assembler && Assembler->GetItem(Slot) == ItemId;
						const FString Name = ItemId.IsNone() ? TEXT("none") : ItemId.ToString();
						return FText::FromString(bWorn ? FString(TEXT("> ")) + Name : Name);
					})
				]
			];
		}
		return Row;
	}

	void SCreatorDevPanel::Construct(const FArguments& InArgs)
	{
		Character = InArgs._Character;
		const TWeakObjectPtr<ACreatorCharacter> Weak = Character;

		TSharedRef<SVerticalBox> Content = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)
			[
				SNew(STextBlock).Text(LOCTEXT("Title", "Developer panel (not in Shipping)  F6 / ad.DevPanel"))
			];

		if (Character.IsValid())
		{
			for (const FName& SliderId : Character->GetBodySliderIds())
			{
				Content->AddSlot().AutoHeight().Padding(0, 2)[MakeSlider(SliderId)];
			}
			Content->AddSlot().AutoHeight().Padding(0, 6, 0, 2)
			[
				SNew(SButton)
				.OnClicked_Lambda([Weak]()
				{
					CreatorDevPanel::ResetBody(Weak.Get());
					return FReply::Handled();
				})
				[
					SNew(STextBlock).Text(LOCTEXT("Reset", "Reset sliders"))
				]
			];

			TMap<EItemSlot, TArray<FName>> BySlot;
			TArray<EItemSlot> SlotOrder;
			for (const CreatorDevPanel::FItemChoice& Choice : CreatorDevPanel::GetItemChoices(Character.Get()))
			{
				if (!BySlot.Contains(Choice.Slot))
				{
					SlotOrder.Add(Choice.Slot);
				}
				BySlot.FindOrAdd(Choice.Slot).Add(Choice.ItemId);
			}
			for (const EItemSlot Slot : SlotOrder)
			{
				Content->AddSlot().AutoHeight().Padding(0, 4, 0, 0)[MakeItemRow(Slot, BySlot[Slot])];
			}
		}

		ChildSlot
		[
			SNew(SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush("GenericWhiteBox"))
			.BorderBackgroundColor(FLinearColor(0.02f, 0.02f, 0.03f, 0.78f))
			.Padding(10.f)
			[
				SNew(SBox).WidthOverride(420.f)[Content]
			]
		];
	}

	TSharedPtr<SCreatorDevPanel> GPanel;
	TSharedPtr<SWidget> GViewportContent;

	ACreatorCharacter* FindCharacter(UWorld* World)
	{
		for (TActorIterator<ACreatorCharacter> It(World); It; ++It)
		{
			return *It;
		}
		return nullptr;
	}

	void ToggleCommand(const TArray<FString>& Args, UWorld* World)
	{
		if (Args.Num() == 1)
		{
			const bool bWant = FCString::Atoi(*Args[0]) != 0;
			if (bWant != CreatorDevPanel::IsVisible())
			{
				CreatorDevPanel::Toggle(World);
			}
		}
		else
		{
			CreatorDevPanel::Toggle(World);
		}
		UE_LOG(LogADGame, Display, TEXT("ad.DevPanel = %d"), CreatorDevPanel::IsVisible() ? 1 : 0);
	}

	FAutoConsoleCommandWithWorldAndArgs GDevPanelCommand(
		TEXT("ad.DevPanel"),
		TEXT("Developer slider panel on the creator stage (M0, not in Shipping): 'ad.DevPanel' toggles, 'ad.DevPanel 0|1' hides / shows. F6 also toggles."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&ToggleCommand));
}

namespace CreatorDevPanel
{
	bool SetBodySlider(ACreatorCharacter* Character, FName SliderId, float Value)
	{
		return Character && Character->SetBodySlider(SliderId, Value);
	}

	void ResetBody(ACreatorCharacter* Character)
	{
		if (Character)
		{
			Character->ResetBodySliders();
		}
	}

	void WearItem(ACreatorCharacter* Character, EItemSlot Slot, FName ItemId)
	{
		if (Character)
		{
			Character->SetItem(Slot, ItemId);
		}
	}

	TArray<FItemChoice> GetItemChoices(const ACreatorCharacter* Character)
	{
		TArray<FItemChoice> Choices;
		if (!Character)
		{
			return Choices;
		}
		for (const TObjectPtr<UItemDefinition>& Item : Character->GetItems())
		{
			if (Item && !Item->bRetired)
			{
				Choices.Add({ Item->Slot, Item->ItemId });
			}
		}
		Choices.StableSort([](const FItemChoice& A, const FItemChoice& B) { return A.Slot < B.Slot; });
		return Choices;
	}

	bool Show(UWorld* World)
	{
		if (GPanel.IsValid())
		{
			return true;
		}
		if (!World || !GEngine || !GEngine->GameViewport || !FSlateApplication::IsInitialized())
		{
			return false;
		}
		ACreatorCharacter* Character = FindCharacter(World);
		if (!Character)
		{
			UE_LOG(LogADGame, Display, TEXT("DevPanel: no CreatorCharacter in this world."));
			return false;
		}
		GPanel = SNew(SCreatorDevPanel).Character(Character);
		// The wrapper only covers the panel's own area for hit testing; the rest of the viewport stays the camera's.
		GViewportContent = SNew(SBox)
			.Visibility(EVisibility::SelfHitTestInvisible)
			.HAlign(HAlign_Left)
			.VAlign(VAlign_Top)
			.Padding(FMargin(16.f, 16.f))
			[
				GPanel.ToSharedRef()
			];
		GEngine->GameViewport->AddViewportWidgetContent(GViewportContent.ToSharedRef(), 100);
		return true;
	}

	void Hide()
	{
		if (GViewportContent.IsValid() && GEngine && GEngine->GameViewport)
		{
			GEngine->GameViewport->RemoveViewportWidgetContent(GViewportContent.ToSharedRef());
		}
		GViewportContent.Reset();
		GPanel.Reset();
		GDraggingSliders = 0;
	}

	void Toggle(UWorld* World)
	{
		if (IsVisible())
		{
			Hide();
		}
		else
		{
			Show(World);
		}
	}

	bool IsVisible()
	{
		return GPanel.IsValid();
	}

	bool BlocksCameraInput()
	{
		return GPanel.IsValid() && (GDraggingSliders > 0 || GPanel->IsHovered());
	}
}

#undef LOCTEXT_NAMESPACE

#endif // !UE_BUILD_SHIPPING
