#pragma once

#include "CoreMinimal.h"

class UWorld;
struct FPostProcessSettings;

/**
 * Review screenshots of the creator character (M0 clipping checks): a scene capture placed relative
 * to the subject's body box, rendered in the given world (PIE: with the stage lights and post process)
 * and saved as PNG. Used by the console command `ad.Shot` and the render test AttiresDesire.Render.Creator.
 */
namespace CreatorShots
{
	struct FView
	{
		/** Camera direction around the subject (subject faces +X; 90 = its right side). */
		float Yaw = 0.f;
		/** Focus height as a fraction of the body height (0 = feet, 1 = top of the head). */
		float FocusFraction = 0.5f;
		/** Framed height as a fraction of the body height. */
		float FramedFraction = 1.1f;
		/** Camera height above the focus, as a fraction of the body height. */
		float ElevationFraction = 0.05f;
		/** Capture the world-normal buffer instead of the final image (shading diagnostics). */
		bool bWorldNormal = false;
	};

	/**
	 * Captures World from View around Body (world-space box of the body) into File (PNG).
	 * PostProcess overrides the world's post process when set (tests); null uses the world's volumes.
	 */
	ADGAME_API bool Capture(UWorld* World, const FBox& Body, const FView& View, const FString& File, FIntPoint Size = FIntPoint(900, 1200),
		const FPostProcessSettings* PostProcess = nullptr);

	/** Captures World from a camera pose (e.g. the creator rig's) with a horizontal FOV in degrees into File (PNG). */
	ADGAME_API bool CaptureFrom(UWorld* World, const FVector& Eye, const FRotator& Rotation, float HorizontalFov, const FString& File, FIntPoint Size = FIntPoint(1280, 720),
		const FPostProcessSettings* PostProcess = nullptr);

	/** Saved/Screenshots/Creator/<Name>.png */
	ADGAME_API FString DefaultPath(const FString& Name);
}
