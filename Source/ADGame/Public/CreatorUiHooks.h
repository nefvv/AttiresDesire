#pragma once

#include "CoreMinimal.h"

class ACreatorHUD;

/**
 * Seam between ADGame (stage, controller, camera) and ADUI (creator screen). ADGame must not depend on ADUI
 * (CLAUDE.md §7), so the UI module registers itself here: it is told when the stage HUD starts and ends (to
 * show and remove the creator screen) and tells the controller when the pointer is over the UI so the camera
 * ignores mouse input there (FR-001, spec §8.2).
 */
namespace CreatorUiHooks
{
	DECLARE_MULTICAST_DELEGATE_OneParam(FHudEvent, ACreatorHUD*);

	/** Broadcast from ACreatorHUD::BeginPlay (before the first frame) / EndPlay. Not during the scripted perf run. */
	ADGAME_API FHudEvent& OnHudBeginPlay();
	ADGAME_API FHudEvent& OnHudEndPlay();

	/** The handle identifies the registrant. */
	ADGAME_API FDelegateHandle AddInputBlocker(TFunction<bool()> IsBlocking);
	ADGAME_API void RemoveInputBlocker(FDelegateHandle Handle);

	/** True while any registered blocker says the pointer is over the UI or a UI control is being dragged: orbit / pan / zoom / click-select ignore the mouse. */
	ADGAME_API bool IsCameraInputBlocked();
}
