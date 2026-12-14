#pragma once

#include "CoreMinimal.h"

/** Click versus drag classification of a mouse button press (FR-010). Pure logic, unit tested. */
namespace CreatorClick
{
	/** A press whose cursor never moved farther than this from where it started (screen pixels) is a click; anything else is a drag (orbit / pan). */
	constexpr float DefaultThresholdPixels = 5.f;

	struct FTracker
	{
		/** The button went down at Cursor. */
		void Press(const FVector2D& Cursor)
		{
			Origin = Cursor;
			MaxDistanceSq = 0.0;
			bDown = true;
		}

		/** The cursor moved while the button is down. */
		void Move(const FVector2D& Cursor)
		{
			if (bDown)
			{
				MaxDistanceSq = FMath::Max(MaxDistanceSq, FVector2D::DistSquared(Origin, Cursor));
			}
		}

		/** True while a drag has gone beyond the threshold (the hover highlight and the click are off then). */
		bool IsDrag(float ThresholdPixels = DefaultThresholdPixels) const
		{
			return bDown && MaxDistanceSq > static_cast<double>(ThresholdPixels) * ThresholdPixels;
		}

		/** The button went up at Cursor. True if the whole press was a click. */
		bool Release(const FVector2D& Cursor, float ThresholdPixels = DefaultThresholdPixels)
		{
			if (!bDown)
			{
				return false;
			}
			Move(Cursor);
			const bool bClick = !IsDrag(ThresholdPixels);
			bDown = false;
			return bClick;
		}

		bool IsDown() const { return bDown; }

	private:
		FVector2D Origin = FVector2D::ZeroVector;
		double MaxDistanceSq = 0.0;
		bool bDown = false;
	};
}
