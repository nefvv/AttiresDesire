#pragma once

#include "CoreMinimal.h"
#include "ItemDefinition.h"

// Developer-only slider / item panel (M0 task 8). NOT the M1 creator UI (CommonUI + view models, D21).
// Compiled out of Shipping builds: the whole API below exists only when UE_BUILD_SHIPPING is 0
// (callers wrap their use in the same #if), and ADGame.Build.cs only links Slate then.
#if !UE_BUILD_SHIPPING

class ACreatorCharacter;
class UWorld;

namespace CreatorDevPanel
{
	/** One item button of the panel. */
	struct FItemChoice
	{
		EItemSlot Slot = EItemSlot::Top;
		FName ItemId;
	};

	/**
	 * Slider change from the panel. The same path as the `ad.Body <slider> <value>` command:
	 * ACreatorCharacter::SetBodySlider (morph weights / bone scale, no Mutable rebuild). Called once per
	 * Slate value change, which is at most once per mouse-move event while dragging.
	 */
	ADGAME_API bool SetBodySlider(ACreatorCharacter* Character, FName SliderId, float Value);

	/** Reset button: same as `ad.Body reset`. */
	ADGAME_API void ResetBody(ACreatorCharacter* Character);

	/** Item button: same as `ad.Item <slot> <itemId|none>` (NAME_None takes the item off). */
	ADGAME_API void WearItem(ACreatorCharacter* Character, EItemSlot Slot, FName ItemId);

	/** Non-retired items the character can wear (its item list, no hard-coded ids), sorted by slot. The panel shows one button each. */
	ADGAME_API TArray<FItemChoice> GetItemChoices(const ACreatorCharacter* Character);

	/** Adds the panel to the game viewport (first CreatorCharacter in World). False if there is no viewport or character. */
	ADGAME_API bool Show(UWorld* World);
	ADGAME_API void Hide();
	/** Console `ad.DevPanel` and F6. */
	ADGAME_API void Toggle(UWorld* World);
	ADGAME_API bool IsVisible();

	/** True while the pointer is over the panel or a panel slider is being dragged: the camera must ignore mouse input then. */
	ADGAME_API bool BlocksCameraInput();
}

#endif // !UE_BUILD_SHIPPING
