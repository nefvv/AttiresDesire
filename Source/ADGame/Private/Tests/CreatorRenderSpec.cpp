#include "BodySliders.h"
#include "CharacterAssembler.h"
#include "CharacterStats.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/SkeletalMeshComponent.h"
#include "Containers/Ticker.h"
#include "CreatorCharacter.h"
#include "CreatorShots.h"
#include "Engine/DataTable.h"
#include "Engine/DirectionalLight.h"
#include "Engine/Engine.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "ImageCore.h"
#include "ImageUtils.h"
#include "ItemDefinition.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "ShaderCompiler.h"
#include "TextureResource.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace CreatorRenderTest
{
	const TCHAR* BodyPath = TEXT("/Game/AttiresDesire/Characters/Base/BodyA/SK_BodyA.SK_BodyA");
	const TCHAR* SlidersPath = TEXT("/Game/AttiresDesire/Characters/Base/BodyA/DT_BodySliders.DT_BodySliders");
	const TCHAR* ObjectPath = TEXT("/Game/AttiresDesire/Characters/Base/CO_Character.CO_Character");
	const TCHAR* ItemPaths[] = {
		TEXT("/Game/AttiresDesire/Items/Hair/hair_short_01/DA_hair_short_01.DA_hair_short_01"),
		TEXT("/Game/AttiresDesire/Items/Hair/hair_ponytail_01/DA_hair_ponytail_01.DA_hair_ponytail_01"),
		TEXT("/Game/AttiresDesire/Items/Top/top_tank_01/DA_top_tank_01.DA_top_tank_01"),
	};

	/** Slider extremes to check (FR-030); unspecified sliders stay at 0.5. */
	struct FPose
	{
		const TCHAR* Name;
		TArray<TPair<FName, float>> Values;
	};

	TArray<FPose> Poses()
	{
		return {
			{ TEXT("neutral"), {} },
			{ TEXT("weight_0"), { { "weight", 0.f } } },
			{ TEXT("weight_1"), { { "weight", 1.f } } },
			{ TEXT("chest_0"), { { "chest", 0.f } } },
			{ TEXT("chest_0.3"), { { "chest", 0.3f } } },
			{ TEXT("chest_1"), { { "chest", 1.f } } },
			{ TEXT("height_0"), { { "height", 0.f } } },
			{ TEXT("height_1"), { { "height", 1.f } } },
			{ TEXT("weight_1_chest_1"), { { "weight", 1.f }, { "chest", 1.f } } },
			{ TEXT("weight_0_chest_1"), { { "weight", 0.f }, { "chest", 1.f } } },
			{ TEXT("chest_0.75"), { { "chest", 0.75f } } },
			{ TEXT("muscle_0"), { { "muscle", 0.f } } },
			{ TEXT("muscle_1"), { { "muscle", 1.f } } },
			{ TEXT("hips_0"), { { "hips", 0.f } } },
			{ TEXT("hips_1"), { { "hips", 1.f } } },
			// Worst combinations of the Blender clearance check (transfer_body_morphs.py): the most clipping of the top came from these.
			{ TEXT("chest_1_muscle_1_weight_0"), { { "chest", 1.f }, { "muscle", 1.f }, { "weight", 0.f } } },
			{ TEXT("chest_1_hips_1_weight_1"), { { "chest", 1.f }, { "hips", 1.f }, { "weight", 1.f } } },
			{ TEXT("chest_0.75_muscle_1_hips_1"), { { "chest", 0.75f }, { "muscle", 1.f }, { "hips", 1.f } } },
			{ TEXT("all_min"), { { "weight", 0.f }, { "chest", 0.f }, { "height", 0.f }, { "muscle", 0.f }, { "hips", 0.f } } },
			{ TEXT("all_max"), { { "weight", 1.f }, { "chest", 1.f }, { "height", 1.f }, { "muscle", 1.f }, { "hips", 1.f } } },
		};
	}

	/** Camera views relative to the subject (faces +X): name, yaw around the subject, focus height and framed height as fractions of the body height. */
	struct FView
	{
		const TCHAR* Name;
		float Yaw;
		float FocusFraction;
		float FramedFraction;
	};

	const FView Views[] = {
		{ TEXT("front"), 0.f, 0.52f, 1.2f },
		{ TEXT("side"), 90.f, 0.52f, 1.2f },
		{ TEXT("torso34"), 35.f, 0.70f, 0.42f },
		{ TEXT("head_back"), 150.f, 0.93f, 0.25f },
		{ TEXT("torso_back"), 180.f, 0.70f, 0.42f },
		{ TEXT("armpit_side"), 75.f, 0.74f, 0.22f },
	};
}

namespace CreatorRenderTest
{
	enum class EPixel : uint8 { Other, Skin, Top };

	/** Skin is rendered magenta (R and B over G), the top green (G over R and B); toon shading changes brightness, not hue. */
	EPixel Classify(const FColor& C)
	{
		if (C.R > 60 && C.B > 60 && C.R > C.G * 2 && C.B > C.G * 2) { return EPixel::Skin; }
		if (C.G > 60 && C.G > C.R * 2 && C.G > C.B * 2) { return EPixel::Top; }
		return EPixel::Other;
	}

	/**
	 * Skin pixels with top pixels on all four sides within Reach pixels (dark outline pixels in between are skipped):
	 * skin showing through the top (a clipping hole). Skin at the neckline, armholes or waist has no top on at least one side.
	 */
	int32 CountSkinThroughTop(const FString& File, int32 Reach, FIntPoint* FirstHole = nullptr)
	{
		FImage Image;
		if (!FImageUtils::LoadImage(*File, Image))
		{
			return -1;
		}
		FImage Bgra;
		Image.CopyTo(Bgra, ERawImageFormat::BGRA8, EGammaSpace::sRGB);
		const int32 W = Bgra.SizeX, H = Bgra.SizeY;
		const FColor* Pixels = reinterpret_cast<const FColor*>(Bgra.RawData.GetData());
		TArray<EPixel> Classes;
		Classes.SetNumUninitialized(W * H);
		for (int32 I = 0; I < W * H; ++I)
		{
			Classes[I] = Classify(Pixels[I]);
		}
		auto Hits = [&](int32 X, int32 Y, int32 Dx, int32 Dy)
		{
			for (int32 Step = 1; Step <= Reach; ++Step)
			{
				const int32 Px = X + Dx * Step, Py = Y + Dy * Step;
				if (Px < 0 || Py < 0 || Px >= W || Py >= H) { return false; }
				const EPixel Class = Classes[Py * W + Px];
				if (Class == EPixel::Top) { return true; }
				if (Class == EPixel::Skin) { return false; } // the skin patch goes on; its edge is checked from its other pixels
			}
			return false;
		};
		int32 Count = 0;
		for (int32 Y = 0; Y < H; ++Y)
		{
			for (int32 X = 0; X < W; ++X)
			{
				if (Classes[Y * W + X] == EPixel::Skin && Hits(X, Y, -1, 0) && Hits(X, Y, 1, 0) && Hits(X, Y, 0, -1) && Hits(X, Y, 0, 1))
				{
					if (Count++ == 0 && FirstHole) { *FirstHole = FIntPoint(X, Y); }
				}
			}
		}
		return Count;
	}
}

BEGIN_DEFINE_SPEC(FCreatorRenderSpec, "AttiresDesire.Render.Creator",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
	UWorld* World = nullptr;
	ACreatorCharacter* Character = nullptr;
	FPostProcessSettings PostProcess;
	FString OutDir;

	void Setup();
	void TearDown();
	void WhenIdle(const FDoneDelegate& Done);
	void TickWorld(int32 Frames);
	bool Shoot(const FString& Name, const CreatorRenderTest::FView& View);
	/** Renders every pose from every view as <Prefix>_<pose>_<view>.png over several frames; OnDone gets the number saved. */
	void RenderPoses(const FString& Prefix, TFunction<void(int32)> OnDone);
	/** Colored holes check: every pose from the front / 3-4 / side / back views, skin counted through the top. OnDone gets the total and the worst pose. */
	void CheckSkinThroughTop(TFunction<void(int32 Total, const FString& Worst)> OnDone);
END_DEFINE_SPEC(FCreatorRenderSpec)

void FCreatorRenderSpec::Setup()
{
	USkeletalMesh* Body = LoadObject<USkeletalMesh>(nullptr, CreatorRenderTest::BodyPath);
	UDataTable* Sliders = LoadObject<UDataTable>(nullptr, CreatorRenderTest::SlidersPath);
	UObject* CharacterObject = LoadObject<UObject>(nullptr, CreatorRenderTest::ObjectPath);
	TArray<UItemDefinition*> Items;
	for (const TCHAR* Path : CreatorRenderTest::ItemPaths)
	{
		if (UItemDefinition* Item = LoadObject<UItemDefinition>(nullptr, Path))
		{
			Items.Add(Item);
		}
	}
	if (!TestNotNull(TEXT("SK_BodyA"), Body) || !TestNotNull(TEXT("DT_BodySliders"), Sliders) || !TestNotNull(TEXT("CO_Character"), CharacterObject)
		|| !TestEqual(TEXT("Items"), Items.Num(), 3))
	{
		return;
	}

	// A world context, so the world can be ticked (pose, morph weights) like a game world.
	World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("ADCreatorRenderTestWorld"));
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	World->InitializeActorsForPlay(FURL());

	// Key from front-right above, soft fill from the other side (like the stage, without the sky light).
	ADirectionalLight* Key = World->SpawnActor<ADirectionalLight>(FVector::ZeroVector, FRotator(-40.f, -135.f, 0.f));
	CastChecked<UDirectionalLightComponent>(Key->GetLightComponent())->SetIntensity(4.f);
	ADirectionalLight* Fill = World->SpawnActor<ADirectionalLight>(FVector::ZeroVector, FRotator(-15.f, 120.f, 0.f));
	CastChecked<UDirectionalLightComponent>(Fill->GetLightComponent())->SetIntensity(2.5f);
	CastChecked<UDirectionalLightComponent>(Fill->GetLightComponent())->SetCastShadows(false);

	Character = World->SpawnActor<ACreatorCharacter>(FVector::ZeroVector, FRotator::ZeroRotator);
	Character->SetBody(Body, Sliders);
	Character->SetItemSetup(CharacterObject, Items);

	// Stable brightness, as on the stage: manual exposure, no motion blur (the test world has no post process volume).
	PostProcess.bOverride_AutoExposureMethod = true;
	PostProcess.AutoExposureMethod = AEM_Manual;
	PostProcess.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
	PostProcess.AutoExposureApplyPhysicalCameraExposure = false;
	PostProcess.bOverride_AutoExposureBias = true;
	PostProcess.AutoExposureBias = 0.f;
	PostProcess.bOverride_MotionBlurAmount = true;
	PostProcess.MotionBlurAmount = 0.f;

	// BeginPlay creates the assembler (Mutable) and registers the tick functions (pose, morphs).
	for (AActor* Actor : { static_cast<AActor*>(Key), static_cast<AActor*>(Fill), static_cast<AActor*>(Character) })
	{
		Actor->DispatchBeginPlay();
	}

	OutDir = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Screenshots"), TEXT("ClippingCheck"));
	IFileManager::Get().MakeDirectory(*OutDir, true);
}

void FCreatorRenderSpec::TearDown()
{
	if (World)
	{
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
	}
	World = nullptr;
	Character = nullptr;
}

void FCreatorRenderSpec::WhenIdle(const FDoneDelegate& Done)
{
	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([this, Done](float)
	{
		if (Character && Character->GetAssembler() && Character->GetAssembler()->IsBusy())
		{
			return true;
		}
		Done.Execute();
		return false;
	}));
}

void FCreatorRenderSpec::TickWorld(int32 Frames)
{
	for (int32 Frame = 0; Frame < Frames; ++Frame)
	{
		World->Tick(LEVELTICK_All, 1.f / 60.f);
	}
}

bool FCreatorRenderSpec::Shoot(const FString& Name, const CreatorRenderTest::FView& View)
{
	CreatorShots::FView ShotView;
	ShotView.Yaw = View.Yaw;
	ShotView.FocusFraction = View.FocusFraction;
	ShotView.FramedFraction = View.FramedFraction;
	const bool bSaved = CreatorShots::Capture(World, Character->GetBodyBounds(), ShotView, FPaths::Combine(OutDir, Name + TEXT(".png")), FIntPoint(600, 800), &PostProcess);
	if (!bSaved)
	{
		AddError(FString::Printf(TEXT("could not save %s"), *Name));
	}
	return bSaved;
}

void FCreatorRenderSpec::RenderPoses(const FString& Prefix, TFunction<void(int32)> OnDone)
{
	// One pose per engine frame: GPU morph buffers are updated once per frame number, so poses
	// rendered within one frame would all show the first pose's morphs.
	struct FState
	{
		int32 Pose = 0;
		int32 Step = 0;
		int32 Saved = 0;
	};
	TSharedRef<FState> State = MakeShared<FState>();
	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([this, Prefix, OnDone, State](float)
	{
		const TArray<CreatorRenderTest::FPose> Poses = CreatorRenderTest::Poses();
		if (!Character || State->Pose >= Poses.Num())
		{
			OnDone(State->Saved);
			return false;
		}
		const CreatorRenderTest::FPose& Pose = Poses[State->Pose];
		if (State->Step == 0)
		{
			Character->ResetBodySliders();
			for (const TPair<FName, float>& Value : Pose.Values)
			{
				TestTrue(*FString::Printf(TEXT("Slider %s"), *Value.Key.ToString()), Character->SetBodySlider(Value.Key, Value.Value));
			}
			// A capture-only world has no player view to predict LODs from; check clipping on LOD0.
			TArray<USkeletalMeshComponent*> Meshes;
			Character->GetComponents(Meshes);
			for (USkeletalMeshComponent* Mesh : Meshes)
			{
				Mesh->SetForcedLOD(1); // 1 = LOD0
			}
		}
		TickWorld(1); // pose (bone scale) and morph weights reach the render thread
		if (++State->Step < 3)
		{
			return true; // next engine frame
		}
		for (const CreatorRenderTest::FView& View : CreatorRenderTest::Views)
		{
			State->Saved += Shoot(FString::Printf(TEXT("%s_%s_%s"), *Prefix, Pose.Name, View.Name), View) ? 1 : 0;
		}
		State->Step = 0;
		++State->Pose;
		return true;
	}));
}

void FCreatorRenderSpec::CheckSkinThroughTop(TFunction<void(int32, const FString&)> OnDone)
{
	struct FState
	{
		int32 Pose = 0;
		int32 Step = 0;
		int32 Total = 0;
		int32 WorstCount = 0;
		FString Worst;
	};
	TSharedRef<FState> State = MakeShared<FState>();
	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([this, OnDone, State](float)
	{
		const TArray<CreatorRenderTest::FPose> Poses = CreatorRenderTest::Poses();
		if (!Character || State->Pose >= Poses.Num())
		{
			OnDone(State->Total, State->Worst);
			return false;
		}
		const CreatorRenderTest::FPose& Pose = Poses[State->Pose];
		if (State->Step == 0)
		{
			Character->ResetBodySliders();
			for (const TPair<FName, float>& Value : Pose.Values)
			{
				Character->SetBodySlider(Value.Key, Value.Value);
			}
			TArray<USkeletalMeshComponent*> Meshes;
			Character->GetComponents(Meshes);
			for (USkeletalMeshComponent* Mesh : Meshes)
			{
				Mesh->SetForcedLOD(1); // LOD0
			}
		}
		TickWorld(1);
		if (++State->Step < 3)
		{
			return true;
		}
		const TCHAR* ViewNames[] = { TEXT("front"), TEXT("torso34"), TEXT("side"), TEXT("torso_back") };
		for (const CreatorRenderTest::FView& View : CreatorRenderTest::Views)
		{
			bool bChecked = false;
			for (const TCHAR* Name : ViewNames) { bChecked |= FCString::Strcmp(Name, View.Name) == 0; }
			if (!bChecked) { continue; }
			const FString Name = FString::Printf(TEXT("holes_%s_%s"), Pose.Name, View.Name);
			if (Shoot(Name, View))
			{
				FIntPoint First(-1, -1);
				const int32 Count = CreatorRenderTest::CountSkinThroughTop(FPaths::Combine(OutDir, Name + TEXT(".png")), 8, &First);
				if (Count < 0) { AddError(FString::Printf(TEXT("could not read %s"), *Name)); }
				else if (Count > 0)
				{
					AddInfo(FString::Printf(TEXT("%s: %d skin pixels through the top (first at %d,%d)"), *Name, Count, First.X, First.Y));
					State->Total += Count;
					if (Count > State->WorstCount) { State->WorstCount = Count; State->Worst = Name; }
				}
			}
		}
		State->Step = 0;
		++State->Pose;
		return true;
	}));
}

void FCreatorRenderSpec::Define()
{
	BeforeEach([this]() { Setup(); });
	AfterEach([this]() { TearDown(); });

	LatentIt("renders the outfit at the slider extremes (clipping check, FR-030)", FTimespan::FromSeconds(900), [this](const FDoneDelegate& Done)
	{
		if (!Character) { Done.Execute(); return; }
		WhenIdle(FDoneDelegate::CreateLambda([this, Done]()
		{
			Character->SetItem(EItemSlot::Top, TEXT("top_tank_01"), FOnItemSwapped::CreateLambda([this, Done](const FItemSwapResult& Result)
			{
				TestTrue(TEXT("Top on"), Result.bSuccess);
				const FCharacterStats Stats = FCharacterStats::FromActor(Character);
				AddInfo(FString::Printf(TEXT("Character with hair_short_01 + top_tank_01: LOD0 %d triangles, %d sections, %d bones, %d LODs, %d components"),
					Stats.Triangles, Stats.Sections, Stats.Bones, Stats.LODCount, Stats.MeshComponents));
				TestTrue(TEXT("Triangles within budget (spec §7.3)"), Stats.Triangles <= CharacterBudget::MaxTriangles);
				TestTrue(TEXT("Sections within budget (spec §7.3)"), Stats.Sections <= CharacterBudget::MaxSections);

				const int32 PerBackend = CreatorRenderTest::Poses().Num() * static_cast<int32>(UE_ARRAY_COUNT(CreatorRenderTest::Views));
				RenderPoses(TEXT("mutable"), [this, Done, PerBackend](int32 MutableSaved)
				{
					TestEqual(TEXT("Mutable images saved"), MutableSaved, PerBackend);
					// Second hairstyle with Mutable (M1: both hairstyles at every slider extreme and combination).
					Character->SetItem(EItemSlot::Hair, TEXT("hair_ponytail_01"), FOnItemSwapped::CreateLambda([this, Done, PerBackend](const FItemSwapResult& HairResult)
					{
						TestTrue(TEXT("Ponytail on"), HairResult.bSuccess);
						RenderPoses(TEXT("mutable_ponytail"), [this, Done, PerBackend](int32 PonytailSaved)
						{
							TestEqual(TEXT("Ponytail images saved"), PonytailSaved, PerBackend);
							// Same outfit with the leader-pose fallback (D18 comparison: no body hiding).
							Character->SetAssemblyBackend(ECharacterAssemblyBackend::LeaderPose);
							WhenIdle(FDoneDelegate::CreateLambda([this, Done, PerBackend]()
							{
								RenderPoses(TEXT("leaderpose_ponytail"), [this, Done, PerBackend](int32 FallbackSaved)
								{
									TestEqual(TEXT("Leader-pose images saved"), FallbackSaved, PerBackend);
									AddInfo(FString::Printf(TEXT("clipping check images in %s"), *FPaths::ConvertRelativePathToFull(OutDir)));
									Done.Execute();
								});
							}));
						});
					}));
				});
			}));
		}));
	});

	LatentIt("shows no skin through the top at the slider extremes and worst combinations (colored hole check, FR-030)", FTimespan::FromSeconds(600), [this](const FDoneDelegate& Done)
	{
		if (!Character) { Done.Execute(); return; }
		WhenIdle(FDoneDelegate::CreateLambda([this, Done]()
		{
			FCharacterData Data = Character->ReadCharacterData();
			Data.Hair.Style = TEXT("hair_short_01");
			Data.Outfit.Top.Id = TEXT("top_tank_01");
			Data.Skin.Tone = TEXT("#FF00FF");
			Data.Outfit.Top.Colors = { TEXT("#00FF00"), TEXT("#00FF00") };
			Character->ApplyCharacterData(Data, FOnCharacterApplied::CreateLambda([this, Done](const FCharacterApplyResult&)
			{
				// Material parameters reach the render thread over a few frames; new shader permutations must be compiled first.
				TickWorld(5);
				if (GShaderCompilingManager) { GShaderCompilingManager->FinishAllCompilation(); }
				TickWorld(2);
				CheckSkinThroughTop([this, Done](int32 Total, const FString& Worst)
				{
					AddInfo(FString::Printf(TEXT("skin pixels through the top over all poses and views: %d (worst: %s); images in %s"), Total, *Worst, *FPaths::ConvertRelativePathToFull(OutDir)));
					TestEqual(*FString::Printf(TEXT("skin pixels through the top (worst image %s)"), *Worst), Total, 0);
					Done.Execute();
				});
			}));
		}));
	});

	LatentIt("renders chest slider 0.75 with a single stage and with two stages (before / after images, spec §5.2)", FTimespan::FromSeconds(300), [this](const FDoneDelegate& Done)
	{
		if (!Character) { Done.Execute(); return; }
		WhenIdle(FDoneDelegate::CreateLambda([this, Done]()
		{
			FCharacterData Data = Character->ReadCharacterData();
			Data.Hair.Style = TEXT("hair_short_01");
			Data.Outfit.Top.Id = TEXT("top_tank_01");
			Character->ApplyCharacterData(Data, FOnCharacterApplied::CreateLambda([this, Done](const FCharacterApplyResult&)
			{
				struct FState { int32 Variant = 0; int32 Step = 0; int32 Saved = 0; };
				TSharedRef<FState> State = MakeShared<FState>();
				FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([this, Done, State](float)
				{
					if (State->Variant >= 2)
					{
						TestEqual(TEXT("images saved"), State->Saved, 2 * 3);
						Done.Execute();
						return false;
					}
					USkeletalMeshComponent* Body = Character->GetBodyMesh();
					if (State->Step == 0)
					{
						Character->ResetBodySliders();
						TArray<USkeletalMeshComponent*> Meshes;
						Character->GetComponents(Meshes);
						for (USkeletalMeshComponent* Mesh : Meshes) { Mesh->SetForcedLOD(1); }
						if (State->Variant == 0)
						{
							// Before (M0 mapping): the single max morph at weight 2 * 0.75 - 1 = 0.5.
							Body->SetMorphTarget(TEXT("chest_max"), 0.5f);
						}
						else
						{
							Character->SetBodySlider(TEXT("chest"), 0.75f); // after: the half-way morph at 1
						}
					}
					TickWorld(1);
					if (++State->Step < 3) { return true; }
					const TCHAR* Names[] = { TEXT("front"), TEXT("torso34"), TEXT("side") };
					for (const CreatorRenderTest::FView& View : CreatorRenderTest::Views)
					{
						for (const TCHAR* Name : Names)
						{
							if (FCString::Strcmp(Name, View.Name) == 0)
							{
								State->Saved += Shoot(FString::Printf(TEXT("chest075_%s_%s"), State->Variant == 0 ? TEXT("single_stage") : TEXT("two_stage"), View.Name), View) ? 1 : 0;
							}
						}
					}
					State->Step = 0;
					++State->Variant;
					return true;
				}));
			}));
		}));
	});

	LatentIt("measures item swap latency with Mutable and the leader-pose fallback (spec §5.3, D18)", FTimespan::FromSeconds(180), [this](const FDoneDelegate& Done)
	{
		if (!Character) { Done.Execute(); return; }
		WhenIdle(FDoneDelegate::CreateLambda([this, Done]()
		{
			Character->RunItemBench(40, [this, Done](const FItemBenchResult& MutableResult)
			{
				for (const FString& Line : MutableResult.Lines) { AddInfo(Line); }
				TestTrue(TEXT("Mutable bench ran"), MutableResult.Lines.Num() > 1);
				Character->SetAssemblyBackend(ECharacterAssemblyBackend::LeaderPose);
				WhenIdle(FDoneDelegate::CreateLambda([this, Done]()
				{
					Character->RunItemBench(40, [this, Done](const FItemBenchResult& FallbackResult)
					{
						for (const FString& Line : FallbackResult.Lines) { AddInfo(Line); }
						const FCharacterStats Stats = FCharacterStats::FromActor(Character);
						AddInfo(FString::Printf(TEXT("Leader pose with the same items: LOD0 %d triangles, %d sections, %d components"), Stats.Triangles, Stats.Sections, Stats.MeshComponents));
						Done.Execute();
					});
				}));
			});
		}));
	});
}

#endif
