#include "ADUIStyle.h"

#include "Brushes/SlateRoundedBoxBrush.h"
#include "InputCoreTypes.h"

#define LOCTEXT_NAMESPACE "ADUIStyle"

namespace
{
	FSlateBrush Box(const FLinearColor& Fill, const FLinearColor& Outline = FLinearColor::Transparent, float Width = 0.f)
	{
		return FSlateRoundedBoxBrush(Fill, 6.f, Outline, Width);
	}

	void FillStyle(UCommonButtonStyle& Style, const FLinearColor& Base)
	{
		Style.bSingleMaterial = false;
		Style.NormalBase = Box(Base);
		Style.NormalHovered = Box(ADUIPalette::ButtonHover, ADUIPalette::Accent, 1.f);
		Style.NormalPressed = Box(ADUIPalette::ButtonPressed, ADUIPalette::Accent, 1.f);
		Style.SelectedBase = Box(ADUIPalette::ButtonSelected, ADUIPalette::Accent, 1.5f);
		Style.SelectedHovered = Box(ADUIPalette::ButtonSelectedHover, ADUIPalette::Accent, 1.5f);
		Style.SelectedPressed = Box(ADUIPalette::ButtonPressed, ADUIPalette::Accent, 1.5f);
		Style.Disabled = Box(ADUIPalette::ButtonDisabled);
		Style.ButtonPadding = FMargin(10.f, 5.f);
		Style.CustomPadding = FMargin(0.f);
		Style.MinHeight = 30;
	}
}

UADButtonStyle::UADButtonStyle()
{
	FillStyle(*this, ADUIPalette::Button);
}

UADViewportButtonStyle::UADViewportButtonStyle()
{
	FillStyle(*this, ADUIPalette::ViewportButton);
}

FADInputActionRow::FADInputActionRow(const FText& InDisplayName, const FKey& Keyboard, const FKey& Gamepad)
{
	DisplayName = InDisplayName;
	KeyboardInputTypeInfo.SetKey(Keyboard);
	DefaultGamepadInputTypeInfo.SetKey(Gamepad);
}

namespace
{
	const FName PreviousRow(TEXT("TabPrevious"));
	const FName NextRow(TEXT("TabNext"));

	UDataTable* GetActionTable()
	{
		static TWeakObjectPtr<UDataTable> Table;
		if (!Table.IsValid())
		{
			UDataTable* Created = NewObject<UDataTable>(GetTransientPackage(), TEXT("DT_ADUIActions"));
			Created->RowStruct = FADInputActionRow::StaticStruct();
			Created->AddToRoot();
			Created->AddRow(PreviousRow, FADInputActionRow(LOCTEXT("TabPrevious", "Previous tab"), EKeys::PageUp, EKeys::Gamepad_FaceButton_Left));
			Created->AddRow(NextRow, FADInputActionRow(LOCTEXT("TabNext", "Next tab"), EKeys::PageDown, EKeys::Gamepad_FaceButton_Top));
			Table = Created;
		}
		return Table.Get();
	}
}

namespace ADUIActions
{
	FDataTableRowHandle TabPrevious()
	{
		FDataTableRowHandle Handle;
		Handle.DataTable = GetActionTable();
		Handle.RowName = PreviousRow;
		return Handle;
	}

	FDataTableRowHandle TabNext()
	{
		FDataTableRowHandle Handle;
		Handle.DataTable = GetActionTable();
		Handle.RowName = NextRow;
		return Handle;
	}
}

#undef LOCTEXT_NAMESPACE
