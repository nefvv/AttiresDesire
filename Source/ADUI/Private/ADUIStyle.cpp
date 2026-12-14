#include "ADUIStyle.h"

#include "Brushes/SlateRoundedBoxBrush.h"
#include "InputCoreTypes.h"

#define LOCTEXT_NAMESPACE "ADUIStyle"

namespace
{
	/** The creator buttons draw their own background (UADButton::UpdateVisual); the CommonUI style only carries empty brushes. */
	void FillStyle(UCommonButtonStyle& Style)
	{
		const FSlateBrush None = FSlateNoResource();
		Style.bSingleMaterial = false;
		Style.NormalBase = None;
		Style.NormalHovered = None;
		Style.NormalPressed = None;
		Style.SelectedBase = None;
		Style.SelectedHovered = None;
		Style.SelectedPressed = None;
		Style.Disabled = None;
		Style.ButtonPadding = FMargin(0.f);
		Style.CustomPadding = FMargin(0.f);
		Style.MinWidth = 0;
		Style.MinHeight = 0;
	}
}

UADButtonStyle::UADButtonStyle()
{
	FillStyle(*this);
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
