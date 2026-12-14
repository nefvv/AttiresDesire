#pragma once

#include "CoreMinimal.h"
#include "Engine/StreamableManager.h"
#include "ItemDefinition.h"
#include "UObject/Object.h"
#include "CharacterAssembler.generated.h"

class UCustomizableObject;
class UCustomizableObjectInstance;
class UCustomizableSkeletalComponent;
class USkeletalMesh;
class USkeletalMeshComponent;
struct FUpdateContext;

namespace CharacterObjectNames
{
	/** Mutable mesh component of CO_Character that replaces the body mesh (ADEditor UCharacterObjectBuilder builds it). */
	inline const TCHAR* BodyComponent = TEXT("Body");
}

/** How items are put on the body (spec §2, D18). */
UENUM(BlueprintType)
enum class ECharacterAssemblyBackend : uint8
{
	/** Mutable CO_Character: one generated mesh, body regions under items removed. */
	Mutable,
	/** Fallback: one skeletal mesh component per item following the body (leader pose). No body hiding. */
	LeaderPose
};

/** Result of one item swap, with the measured latency (spec §5.3: ≤ 250 ms loaded, ≤ 500 ms not loaded). */
USTRUCT(BlueprintType)
struct ADCHARACTER_API FItemSwapResult
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Character")
	EItemSlot Slot = EItemSlot::Top;

	/** NAME_None = slot emptied. */
	UPROPERTY(BlueprintReadOnly, Category = "Character")
	FName ItemId;

	UPROPERTY(BlueprintReadOnly, Category = "Character")
	bool bSuccess = false;

	/** A newer swap replaced this one before it finished (not an error; the newer one reports). */
	UPROPERTY(BlueprintReadOnly, Category = "Character")
	bool bSuperseded = false;

	/** Request to new mesh set on the components (game thread wall time). */
	UPROPERTY(BlueprintReadOnly, Category = "Character")
	double LatencyMs = 0.0;

	/** Engine frames between request and result. */
	UPROPERTY(BlueprintReadOnly, Category = "Character")
	int32 Frames = 0;

	/** What happened: Mutable's update result (Success, ErrorOptimized = nothing rebuilt, ...), AlreadyWorn (no update requested), or Applied / Failed for the fallback. */
	UPROPERTY(BlueprintReadOnly, Category = "Character")
	FString Outcome;
};

DECLARE_DELEGATE_OneParam(FOnItemSwapped, const FItemSwapResult& /*Result*/);
DECLARE_MULTICAST_DELEGATE(FOnCharacterMeshChanged);

/**
 * Puts items on the body (spec §5.1; M0 subset, D17/D18 spike). The body component keeps
 * UBodyAnimInstance (height bone scale); body slider morphs are set by the caller on
 * GetMeshComponents() and must be re-applied on OnMeshChanged, because a new mesh clears morph weights.
 *
 * Mutable: the generated mesh (body + items, body regions under items removed) replaces the body
 * component's mesh; items follow the body morphs as real-time morph targets of the same names.
 * LeaderPose: the body keeps its mesh, each item is a follower component.
 *
 * Load(FCharacterData) / Apply(diff) / Preload / SetPose / GetStats from spec §5.1 come with
 * FCharacterData in M1.
 */
UCLASS(Transient)
class ADCHARACTER_API UCharacterAssembler : public UObject
{
	GENERATED_BODY()

public:
	/**
	 * Body: base body component (its current mesh is the base body). CharacterObject: compiled
	 * CO_Character (Mutable only). Items: the known items (M0 stand-in for the item catalog).
	 * Puts on the default items of the CO (Mutable) or nothing (LeaderPose).
	 */
	void Initialize(USkeletalMeshComponent* Body, ECharacterAssemblyBackend Backend, UObject* CharacterObject, const TArray<UItemDefinition*>& Items);

	/** Removes everything this assembler added and restores the base body mesh. */
	void Shutdown();

	/** Puts ItemId on Slot (NAME_None empties it). Async; Done runs on the game thread when visible or failed. */
	void SetItem(EItemSlot Slot, FName ItemId, FOnItemSwapped Done = FOnItemSwapped());

	/** Current item of a slot (NAME_None if empty or unknown). */
	FName GetItem(EItemSlot Slot) const;

	const UItemDefinition* FindItem(FName ItemId) const;

	/** Body plus item components (LeaderPose); only the body for Mutable. */
	TArray<USkeletalMeshComponent*> GetMeshComponents() const;

	ECharacterAssemblyBackend GetBackend() const { return Backend; }

	/** True while a swap or the initial build runs. */
	bool IsBusy() const { return PendingSwaps > 0; }

	/** True if items of Slot can be put on: the item list has items for the slot (the Mutable CO is generated from the same definitions). */
	bool SupportsSlot(EItemSlot Slot) const;

	/** Number of mesh builds requested so far (Mutable updates, leader-pose component changes). Color and slider changes never raise it (spec §5.3). */
	int32 GetUpdateCount() const { return UpdateCount; }

	/** After any new mesh was set on a component (re-apply morph weights here). */
	FOnCharacterMeshChanged OnMeshChanged;

private:
	void InitializeMutable(UObject* CharacterObject);
	/** Creates the instance once the CO is compiled (editor: compiled on demand) and runs deferred swaps. */
	void StartMutable();
	void SetItemMutable(EItemSlot Slot, FName ItemId, FOnItemSwapped Done);
	void OnMutableInstanceUpdated(UCustomizableObjectInstance* Instance);

	void SetItemLeaderPose(EItemSlot Slot, FName ItemId, FOnItemSwapped Done);
	void ApplyLeaderPoseItem(EItemSlot Slot, FName ItemId, int32 Request, double Start, uint64 StartFrame, FOnItemSwapped Done);

	static void Finish(const FOnItemSwapped& Done, EItemSlot Slot, FName ItemId, bool bSuccess, bool bSuperseded, double Start, uint64 StartFrame, const FString& Outcome = FString());

	UPROPERTY()
	TObjectPtr<USkeletalMeshComponent> Body;

	UPROPERTY()
	TObjectPtr<USkeletalMesh> BaseBodyMesh;

	UPROPERTY()
	TArray<TObjectPtr<UItemDefinition>> Items;

	ECharacterAssemblyBackend Backend = ECharacterAssemblyBackend::Mutable;

	// Mutable
	UPROPERTY()
	TObjectPtr<UCustomizableObject> CharacterObject;

	UPROPERTY()
	TObjectPtr<UCustomizableObjectInstance> Instance;

	UPROPERTY()
	TObjectPtr<UCustomizableSkeletalComponent> Customizable;

	/** Swaps requested while the CO is still compiling (editor), applied by StartMutable. */
	TArray<TTuple<EItemSlot, FName, FOnItemSwapped>> DeferredSwaps;

	// LeaderPose
	UPROPERTY()
	TMap<EItemSlot, TObjectPtr<USkeletalMeshComponent>> ItemComponents;

	TMap<EItemSlot, FName> CurrentItems;

	/** Latest request id per slot; older async loads that finish later are dropped. */
	TMap<EItemSlot, int32> LatestRequest;
	int32 NextRequest = 0;
	TArray<TSharedPtr<FStreamableHandle>> LoadHandles;

	int32 PendingSwaps = 0;
	int32 UpdateCount = 0;
};
