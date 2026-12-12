#include "BodyAnimInstance.h"
#include "CharacterAssembler.h"
#include "CharacterMaterials.h"
#include "Components/SkeletalMeshComponent.h"
#include "Containers/Ticker.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "ItemDefinition.h"
#include "LatencyStats.h"
#include "MemorySnapshot.h"
#include "Materials/MaterialInstance.h"
#include "Misc/AutomationTest.h"
#include "MuCO/CustomizableObject.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace AssemblerTest
{
	const TCHAR* BodyPath = TEXT("/Game/AttiresDesire/Characters/Base/BodyA/SK_BodyA.SK_BodyA");
	const TCHAR* ObjectPath = TEXT("/Game/AttiresDesire/Characters/Base/CO_Character.CO_Character");
	const TCHAR* SkinPath = TEXT("/Game/AttiresDesire/Characters/Base/BodyA/Materials/MI_BodyA_Skin.MI_BodyA_Skin");
	const TCHAR* UnderwearPath = TEXT("/Game/AttiresDesire/Characters/Base/BodyA/Materials/MI_BodyA_Underwear.MI_BodyA_Underwear");
	const TCHAR* TopMaterialPath = TEXT("/Game/AttiresDesire/Items/Top/top_tank_01/MI_Top_Tank01.MI_Top_Tank01");
	const TCHAR* ItemPaths[] = {
		TEXT("/Game/AttiresDesire/Items/Hair/hair_short_01/DA_hair_short_01.DA_hair_short_01"),
		TEXT("/Game/AttiresDesire/Items/Hair/hair_ponytail_01/DA_hair_ponytail_01.DA_hair_ponytail_01"),
		TEXT("/Game/AttiresDesire/Items/Top/top_tank_01/DA_top_tank_01.DA_top_tank_01"),
	};
	const FName ShortHair(TEXT("hair_short_01"));
	const FName Ponytail(TEXT("hair_ponytail_01"));
	const FName Top(TEXT("top_tank_01"));

	/** Spec §5.3 swap latency targets. */
	constexpr double LoadedSwapMs = 250.0;
	constexpr double ColdSwapMs = 500.0;

	bool DerivesFrom(const UMaterialInterface* Material, const UMaterialInterface* Target)
	{
		for (const UMaterialInterface* M = Material; M; )
		{
			if (M == Target)
			{
				return true;
			}
			const UMaterialInstance* Instance = Cast<UMaterialInstance>(M);
			M = Instance ? Instance->Parent.Get() : nullptr;
		}
		return false;
	}

	/** LOD0 triangles of the sections whose material derives from Target. */
	int32 TrianglesWithMaterial(const USkeletalMesh* Mesh, const UMaterialInterface* Target)
	{
		const FSkeletalMeshRenderData* RenderData = Mesh ? Mesh->GetResourceForRendering() : nullptr;
		if (!RenderData || RenderData->LODRenderData.IsEmpty())
		{
			return -1;
		}
		int32 Triangles = 0;
		const TArray<FSkeletalMaterial>& Materials = Mesh->GetMaterials();
		for (const FSkelMeshRenderSection& Section : RenderData->LODRenderData[0].RenderSections)
		{
			if (Materials.IsValidIndex(Section.MaterialIndex) && DerivesFrom(Materials[Section.MaterialIndex].MaterialInterface, Target))
			{
				Triangles += Section.NumTriangles;
			}
		}
		return Triangles;
	}
}

BEGIN_DEFINE_SPEC(FCharacterAssemblerSpec, "AttiresDesire.Character.Assembler",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
	UWorld* World = nullptr;
	USkeletalMeshComponent* Body = nullptr;
	USkeletalMesh* BodyMesh = nullptr;
	TStrongObjectPtr<UCharacterAssembler> Assembler;
	TArray<UItemDefinition*> Items;
	FItemSwapResult LastSwap;

	void Setup(ECharacterAssemblyBackend Backend);
	void TearDown();
	/** Calls Done once the assembler is idle (Mutable updates run on Mutable's own ticker). */
	void WhenIdle(const FDoneDelegate& Done);
	/** Swaps and records LastSwap, then calls Done. */
	void Swap(EItemSlot Slot, FName ItemId, const FDoneDelegate& Done);
	/** Runs Count more swaps (hair, top on, hair, top off, ...), stops at the first failed one, then calls Done. */
	void SwapSeries(int32 Index, int32 Count, const FDoneDelegate& Done);
	FMemorySnapshot MemoryBefore;
END_DEFINE_SPEC(FCharacterAssemblerSpec)

void FCharacterAssemblerSpec::Setup(ECharacterAssemblyBackend Backend)
{
	BodyMesh = LoadObject<USkeletalMesh>(nullptr, AssemblerTest::BodyPath);
	UObject* CharacterObject = LoadObject<UCustomizableObject>(nullptr, AssemblerTest::ObjectPath);
	Items.Reset();
	for (const TCHAR* Path : AssemblerTest::ItemPaths)
	{
		if (UItemDefinition* Item = LoadObject<UItemDefinition>(nullptr, Path))
		{
			Items.Add(Item);
		}
	}
	if (!TestNotNull(TEXT("SK_BodyA"), BodyMesh) || !TestNotNull(TEXT("CO_Character (Scripts/Editor/build_character_object.py)"), CharacterObject)
		|| !TestEqual(TEXT("Placeholder items (Scripts/Editor/import_placeholder_items.py)"), Items.Num(), 3))
	{
		return;
	}

	World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("ADAssemblerTestWorld"));
	AActor* Actor = World->SpawnActor<AActor>();
	Body = NewObject<USkeletalMeshComponent>(Actor, TEXT("Body"));
	Body->SetAnimationMode(EAnimationMode::AnimationBlueprint);
	Body->AnimClass = UBodyAnimInstance::StaticClass();
	Body->SetSkeletalMeshAsset(BodyMesh);
	Actor->SetRootComponent(Body);
	Body->RegisterComponent();

	Assembler.Reset(NewObject<UCharacterAssembler>());
	Assembler->Initialize(Body, Backend, CharacterObject, Items);
}

void FCharacterAssemblerSpec::TearDown()
{
	if (Assembler)
	{
		Assembler->Shutdown();
	}
	Assembler.Reset();
	if (World)
	{
		World->DestroyWorld(false);
	}
	World = nullptr;
	Body = nullptr;
}

void FCharacterAssemblerSpec::WhenIdle(const FDoneDelegate& Done)
{
	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([this, Done](float)
	{
		if (Assembler && Assembler->IsBusy())
		{
			return true; // keep polling
		}
		Done.Execute();
		return false;
	}));
}

void FCharacterAssemblerSpec::Swap(EItemSlot Slot, FName ItemId, const FDoneDelegate& Done)
{
	LastSwap = FItemSwapResult();
	if (!Assembler)
	{
		Done.Execute();
		return;
	}
	Assembler->SetItem(Slot, ItemId, FOnItemSwapped::CreateLambda([this, Done](const FItemSwapResult& Result)
	{
		LastSwap = Result;
		AddInfo(FString::Printf(TEXT("%s = %s: %.1f ms, %d frames"), *ItemSlots::ParameterName(Result.Slot),
			Result.ItemId.IsNone() ? TEXT("none") : *Result.ItemId.ToString(), Result.LatencyMs, Result.Frames));
		Done.Execute();
	}));
}

void FCharacterAssemblerSpec::SwapSeries(int32 Index, int32 Count, const FDoneDelegate& Done)
{
	if (Index >= Count)
	{
		Done.Execute();
		return;
	}
	const FDoneDelegate Next = FDoneDelegate::CreateLambda([this, Index, Count, Done]()
	{
		if (!LastSwap.bSuccess)
		{
			AddError(FString::Printf(TEXT("Swap %d failed (%s)"), Index, *LastSwap.Outcome));
			Done.Execute();
			return;
		}
		SwapSeries(Index + 1, Count, Done);
	});
	switch (Index % 4)
	{
	case 0: Swap(EItemSlot::Hair, AssemblerTest::Ponytail, Next); break;
	case 1: Swap(EItemSlot::Top, AssemblerTest::Top, Next); break;
	case 2: Swap(EItemSlot::Hair, AssemblerTest::ShortHair, Next); break;
	default: Swap(EItemSlot::Top, NAME_None, Next); break;
	}
}

void FCharacterAssemblerSpec::Define()
{
	Describe("Latency stats", [this]()
	{
		It("summarizes samples with a nearest-rank p95", [this]()
		{
			TArray<double> Samples;
			for (int32 I = 1; I <= 20; ++I)
			{
				Samples.Add(static_cast<double>(21 - I)); // 20 .. 1, unsorted on purpose
			}
			const FLatencyStats Stats = FLatencyStats::FromSamples(Samples);
			TestEqual(TEXT("Count"), Stats.Count, 20);
			TestEqual(TEXT("Min"), Stats.MinMs, 1.0);
			TestEqual(TEXT("Max"), Stats.MaxMs, 20.0);
			TestEqual(TEXT("Avg"), Stats.AvgMs, 10.5);
			TestEqual(TEXT("P95 (rank 19)"), Stats.P95Ms, 19.0);
			TestEqual(TEXT("Empty"), FLatencyStats::FromSamples({}).Count, 0);
		});
	});

	Describe("Item slots", [this]()
	{
		It("maps slots to CharacterData / Mutable parameter names and back", [this]()
		{
			TestEqual(TEXT("hair"), ItemSlots::ParameterName(EItemSlot::Hair), FString(TEXT("hair")));
			TestEqual(TEXT("fullBody"), ItemSlots::ParameterName(EItemSlot::FullBody), FString(TEXT("fullBody")));
			EItemSlot Slot = EItemSlot::Top;
			TestTrue(TEXT("Parse fullBody"), ItemSlots::FromParameterName(TEXT("fullbody"), Slot));
			TestEqual(TEXT("FullBody"), Slot, EItemSlot::FullBody);
			TestFalse(TEXT("Unknown"), ItemSlots::FromParameterName(TEXT("cape"), Slot));
		});
	});

	Describe("Mutable", [this]()
	{
		LatentBeforeEach(EAsyncExecution::TaskGraphMainThread, FTimespan::FromSeconds(120), [this](const FDoneDelegate& Done)
		{
			Setup(ECharacterAssemblyBackend::Mutable);
			WhenIdle(Done);
		});
		AfterEach([this]() { TearDown(); });

		It("builds the body with the default hair and the slider morphs as real-time morphs", [this]()
		{
			if (!TestNotNull(TEXT("Assembler"), Assembler.Get())) { return; }
			const USkeletalMesh* Generated = Body->GetSkeletalMeshAsset();
			TestTrue(TEXT("Generated mesh replaced SK_BodyA"), Generated && Generated != BodyMesh);
			TestEqual(TEXT("Default hair"), Assembler->GetItem(EItemSlot::Hair), AssemblerTest::ShortHair);
			TestTrue(TEXT("No top by default"), Assembler->GetItem(EItemSlot::Top).IsNone());
			for (const TCHAR* Morph : { TEXT("weight_min"), TEXT("weight_max"), TEXT("chest_min"), TEXT("chest_max") })
			{
				TestNotNull(*FString::Printf(TEXT("Morph %s on the generated mesh"), Morph), Generated ? Generated->FindMorphTarget(Morph) : nullptr);
			}
			TestTrue(TEXT("UBodyAnimInstance kept (height bone scale)"), Cast<UBodyAnimInstance>(Body->GetAnimInstance()) != nullptr);
			// Without the usage flags the transient generated mesh renders with the default material.
			for (const FString& Problem : CharacterMaterials::FindProblems(Generated))
			{
				AddError(TEXT("Generated mesh material: ") + Problem);
			}
		});

		LatentIt("puts the top on, hides the torso skin under it and keeps the underwear (FR-030, FR-125)", FTimespan::FromSeconds(30), [this](const FDoneDelegate& Done)
		{
			const UMaterialInterface* Skin = LoadObject<UMaterialInterface>(nullptr, AssemblerTest::SkinPath);
			const UMaterialInterface* Underwear = LoadObject<UMaterialInterface>(nullptr, AssemblerTest::UnderwearPath);
			const UMaterialInterface* TopMaterial = LoadObject<UMaterialInterface>(nullptr, AssemblerTest::TopMaterialPath);
			const int32 SkinBefore = AssemblerTest::TrianglesWithMaterial(Body->GetSkeletalMeshAsset(), Skin);
			const int32 UnderwearBefore = AssemblerTest::TrianglesWithMaterial(Body->GetSkeletalMeshAsset(), Underwear);
			Swap(EItemSlot::Top, AssemblerTest::Top, FDoneDelegate::CreateLambda([this, Done, Skin, Underwear, TopMaterial, SkinBefore, UnderwearBefore]()
			{
				TestTrue(TEXT("Swap succeeded"), LastSwap.bSuccess);
				TestTrue(FString::Printf(TEXT("Not-loaded swap %.1f ms <= %.0f ms (spec §5.3)"), LastSwap.LatencyMs, AssemblerTest::ColdSwapMs), LastSwap.LatencyMs <= AssemblerTest::ColdSwapMs);
				const USkeletalMesh* Generated = Body->GetSkeletalMeshAsset();
				const int32 SkinAfter = AssemblerTest::TrianglesWithMaterial(Generated, Skin);
				AddInfo(FString::Printf(TEXT("skin triangles %d -> %d, top %d"), SkinBefore, SkinAfter, AssemblerTest::TrianglesWithMaterial(Generated, TopMaterial)));
				TestTrue(TEXT("Top section present"), AssemblerTest::TrianglesWithMaterial(Generated, TopMaterial) > 0);
				TestTrue(TEXT("Torso skin removed under the top"), SkinAfter > 0 && SkinAfter < SkinBefore - 500);
				TestEqual(TEXT("Underwear untouched (FR-125)"), AssemblerTest::TrianglesWithMaterial(Generated, Underwear), UnderwearBefore);

				// Off and on again: the item is loaded now.
				Swap(EItemSlot::Top, NAME_None, FDoneDelegate::CreateLambda([this, Done, Skin, SkinBefore]()
				{
					TestTrue(TEXT("Top off"), LastSwap.bSuccess && Assembler->GetItem(EItemSlot::Top).IsNone());
					TestEqual(TEXT("Skin restored"), AssemblerTest::TrianglesWithMaterial(Body->GetSkeletalMeshAsset(), Skin), SkinBefore);
					Swap(EItemSlot::Top, AssemblerTest::Top, FDoneDelegate::CreateLambda([this, Done]()
					{
						TestTrue(FString::Printf(TEXT("Loaded swap %.1f ms <= %.0f ms (spec §5.3)"), LastSwap.LatencyMs, AssemblerTest::LoadedSwapMs),
							LastSwap.bSuccess && LastSwap.LatencyMs <= AssemblerTest::LoadedSwapMs);
						Done.Execute();
					}));
				}));
			}));
		});

		// NFR-006 / D18: 100 swaps must not leak. Object counts catch leaked generated meshes, textures and
		// morph targets everywhere; the process memory is only asserted with an allocator that gives freed
		// memory back (the shipped game's Binned; test.ps1 starts the editor with -binnedmalloc3). The
		// editor's default allocator, mimalloc, keeps ~40 MB per Mutable update (see FMemorySnapshot).
		LatentIt("does not leak over 100 item swaps (NFR-006)", FTimespan::FromSeconds(180), [this](const FDoneDelegate& Done)
		{
			constexpr int32 Warmup = 8;
			constexpr int32 Swaps = 100;
			constexpr double MaxGrowthMB = 64.0; // same limit as perf.ps1 (spec §7.6)
			SwapSeries(0, Warmup, FDoneDelegate::CreateLambda([this, Done]()
			{
				FMemorySnapshot::CaptureSettled([this, Done](const FMemorySnapshot& Before)
				{
					MemoryBefore = Before;
					SwapSeries(0, Swaps, FDoneDelegate::CreateLambda([this, Done]()
					{
						FMemorySnapshot::CaptureSettled([this, Done](const FMemorySnapshot& After)
						{
							AddInfo(FString::Printf(TEXT("before: %s"), *MemoryBefore.ToString()));
							AddInfo(FString::Printf(TEXT("after %d swaps: %s"), Swaps, *After.ToString()));
							TestTrue(FString::Printf(TEXT("Generated objects grew by %d over %d swaps (allowed 4)"), After.MaxObjectGrowth(MemoryBefore), Swaps),
								After.MaxObjectGrowth(MemoryBefore) <= 4);
							if (After.MaxObjectGrowth(MemoryBefore) > 4)
							{
								AddError(After.DescribeGrowth(MemoryBefore));
							}
							if (After.bAllocatorReturnsMemory)
							{
								TestTrue(FString::Printf(TEXT("Process memory grew %.1f MB over %d swaps (limit %.0f MB)"), After.ProcessMB - MemoryBefore.ProcessMB, Swaps, MaxGrowthMB),
									After.ProcessMB - MemoryBefore.ProcessMB <= MaxGrowthMB);
							}
							else
							{
								AddInfo(FString::Printf(TEXT("Process memory not asserted: %s keeps freed memory (run with -binnedmalloc3)."), *After.Allocator));
							}
							Done.Execute();
						});
					}));
				});
			}));
		});

		LatentIt("swaps hair styles and rejects unknown items", FTimespan::FromSeconds(30), [this](const FDoneDelegate& Done)
		{
			Swap(EItemSlot::Hair, AssemblerTest::Ponytail, FDoneDelegate::CreateLambda([this, Done]()
			{
				TestTrue(TEXT("Ponytail on"), LastSwap.bSuccess && Assembler->GetItem(EItemSlot::Hair) == AssemblerTest::Ponytail);
				TestEqual(TEXT("Rebuilt (not optimized away)"), LastSwap.Outcome, FString(TEXT("Success")));
				TestTrue(TEXT("Took at least one frame"), LastSwap.Frames >= 1);
				Swap(EItemSlot::Hair, AssemblerTest::Ponytail, FDoneDelegate::CreateLambda([this, Done]()
				{
				TestEqual(TEXT("Same item again is reported as already worn"), LastSwap.Outcome, FString(TEXT("AlreadyWorn")));
				Swap(EItemSlot::Hair, TEXT("hair_missing_99"), FDoneDelegate::CreateLambda([this, Done]()
				{
					TestFalse(TEXT("Unknown item fails"), LastSwap.bSuccess);
					TestEqual(TEXT("Hair unchanged"), Assembler->GetItem(EItemSlot::Hair), AssemblerTest::Ponytail);
					Done.Execute();
				}));
				}));
			}));
		});
	});

	Describe("Leader pose fallback", [this]()
	{
		BeforeEach([this]() { Setup(ECharacterAssemblyBackend::LeaderPose); });
		AfterEach([this]() { TearDown(); });

		LatentIt("adds an item component that follows the body and removes it again", FTimespan::FromSeconds(30), [this](const FDoneDelegate& Done)
		{
			Swap(EItemSlot::Top, AssemblerTest::Top, FDoneDelegate::CreateLambda([this, Done]()
			{
				TestTrue(TEXT("Swap succeeded"), LastSwap.bSuccess);
				TestEqual(TEXT("Body keeps SK_BodyA"), Body->GetSkeletalMeshAsset(), BodyMesh);
				TArray<USkeletalMeshComponent*> Components = Assembler->GetMeshComponents();
				if (TestEqual(TEXT("Body + top component"), Components.Num(), 2))
				{
					TestEqual(TEXT("Follows the body (leader pose)"), Components[1]->LeaderPoseComponent.Get(), static_cast<USkinnedMeshComponent*>(Body));
					TestNotNull(TEXT("Top carries chest_max"), Components[1]->GetSkeletalMeshAsset()->FindMorphTarget(TEXT("chest_max")));
				}
				Swap(EItemSlot::Top, NAME_None, FDoneDelegate::CreateLambda([this, Done]()
				{
					TestEqual(TEXT("Component removed"), Assembler->GetMeshComponents().Num(), 1);
					Done.Execute();
				}));
			}));
		});
	});
}

#endif
