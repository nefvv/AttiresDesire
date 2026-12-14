#pragma once

#include "CoreMinimal.h"
#include "CommonButtonBase.h"
#include "CommonUITypes.h"
#include "Engine/DataTable.h"
#include "ADUIStyle.generated.h"

/**
 * Look of the creator UI, defined in C++ (D38: no Blueprint style assets in M1). Colors are the placeholder palette
 * until the art style guide's UI section exists; text/background contrast is >= 4.5:1 (NFR-051).
 */
namespace ADUIPalette
{
	inline const FLinearColor Panel(0.055f, 0.058f, 0.075f, 0.94f);
	inline const FLinearColor PanelEdge(0.30f, 0.32f, 0.42f, 1.f);
	inline const FLinearColor Text(0.93f, 0.94f, 0.97f, 1.f);
	inline const FLinearColor TextDim(0.62f, 0.64f, 0.70f, 1.f);
	inline const FLinearColor Accent(0.95f, 0.55f, 0.72f, 1.f);
	inline const FLinearColor Button(0.14f, 0.15f, 0.20f, 0.95f);
	inline const FLinearColor ButtonHover(0.22f, 0.23f, 0.31f, 0.98f);
	inline const FLinearColor ButtonPressed(0.30f, 0.20f, 0.30f, 1.f);
	inline const FLinearColor ButtonSelected(0.52f, 0.22f, 0.40f, 1.f);
	inline const FLinearColor ButtonSelectedHover(0.62f, 0.28f, 0.48f, 1.f);
	inline const FLinearColor ButtonDisabled(0.09f, 0.095f, 0.12f, 0.80f);
	inline const FLinearColor ViewportButton(0.04f, 0.045f, 0.06f, 0.72f);
}

/** Button style of all creator buttons: rounded boxes in the palette, no assets. */
UCLASS()
class ADUI_API UADButtonStyle : public UCommonButtonStyle
{
	GENERATED_BODY()

public:
	UADButtonStyle();
};

/** Same, but a darker translucent base for buttons laid over the 3D view. */
UCLASS()
class ADUI_API UADViewportButtonStyle : public UCommonButtonStyle
{
	GENERATED_BODY()

public:
	UADViewportButtonStyle();
};

/** A key binding of the creator screen's UI actions (CommonUI legacy input action row). */
USTRUCT()
struct ADUI_API FADInputActionRow : public FCommonInputActionDataBase
{
	GENERATED_BODY()

	FADInputActionRow() {}
	FADInputActionRow(const FText& InDisplayName, const FKey& Keyboard, const FKey& Gamepad);
};

/**
 * UI actions of the creator screen. They are CommonUI input actions (routed by the CommonUI viewport client, they consume
 * their keys, so the camera never sees them) held in a table built in code. Keys avoid every key of
 * ACreatorPlayerController (A/D/W/S/Q/E/1/2/3, arrows, [ ] Tab, Enter, Esc, Backspace, F3, F6, mouse; gamepad sticks,
 * triggers, D-pad, shoulders, A, B) and the engine debug bindings of BaseInput.ini.
 */
namespace ADUIActions
{
	/** Previous / next category tab: PageUp / PageDown, gamepad X / Y. */
	ADUI_API FDataTableRowHandle TabPrevious();
	ADUI_API FDataTableRowHandle TabNext();
}
