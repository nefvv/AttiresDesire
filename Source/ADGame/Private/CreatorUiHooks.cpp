#include "CreatorUiHooks.h"

namespace CreatorUiHooks
{
	namespace
	{
		struct FBlocker
		{
			FDelegateHandle Handle;
			TFunction<bool()> IsBlocking;
		};

		TArray<FBlocker>& Blockers()
		{
			static TArray<FBlocker> Instance;
			return Instance;
		}
	}

	FHudEvent& OnHudBeginPlay()
	{
		static FHudEvent Instance;
		return Instance;
	}

	FHudEvent& OnHudEndPlay()
	{
		static FHudEvent Instance;
		return Instance;
	}

	FDelegateHandle AddInputBlocker(TFunction<bool()> IsBlocking)
	{
		FBlocker& Entry = Blockers().AddDefaulted_GetRef();
		Entry.Handle = FDelegateHandle(FDelegateHandle::GenerateNewHandle);
		Entry.IsBlocking = MoveTemp(IsBlocking);
		return Entry.Handle;
	}

	void RemoveInputBlocker(FDelegateHandle Handle)
	{
		Blockers().RemoveAll([Handle](const FBlocker& B) { return B.Handle == Handle; });
	}

	bool IsCameraInputBlocked()
	{
		for (const FBlocker& B : Blockers())
		{
			if (B.IsBlocking && B.IsBlocking())
			{
				return true;
			}
		}
		return false;
	}
}
