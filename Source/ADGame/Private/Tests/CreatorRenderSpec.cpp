#include "BodySliders.h"
#include "CharacterAssembler.h"
#include "CharacterStats.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/SkeletalMeshComponent.h"
#include "Containers/Ticker.h"
#include "CreatorCharacter.h"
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
			{ TEXT("chest_1"), { { "chest", 1.f } } },
			{ TEXT("height_0"), { { "height", 0.f } } },
			{ TEXT("height_1"), { { "height", 1.f } } },
			{ TEXT("weight_1_chest_1"), { { "weight", 1.f }, { "chest", 1.f } } },
			{ TEXT("weight_0_chest_1"), { { "weight", 0.f }, { "chest", 1.f } } },
			{ TEXT("all_max"), { { "weight", 1.f }, { "chest", 1.f }, { "height", 1.f } } },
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
	};
}

BEGIN_DEFINE_SPEC(FCreatorRenderSpec, "AttiresDesire.Render.Creator",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
	UWorld* World = nullptr;
	ACreatorCharacter* Character = nullptr;
	AActor* CameraActor = nullptr;
	USceneCaptureComponent2D* Capture = nullptr;
	UTextureRenderTarget2D* Target = nullptr;
	FString OutDir;

	void Setup();
	void TearDown();
	void WhenIdle(const FDoneDelegate& Done);
	void TickWorld(int32 Frames);
	bool Shoot(const FString& Name, const CreatorRenderTest::FView& View);
	/** Renders every pose from every view as <Prefix>_<pose>_<view>.png over several frames; OnDone gets the number saved. */
	void RenderPoses(const FString& Prefix, TFunction<void(int32)> OnDone);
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
	Key->GetComponent()->SetIntensity(4.f);
	ADirectionalLight* Fill = World->SpawnActor<ADirectionalLight>(FVector::ZeroVector, FRotator(-15.f, 120.f, 0.f));
	Fill->GetComponent()->SetIntensity(2.5f);
	Fill->GetComponent()->SetCastShadows(false);

	Character = World->SpawnActor<ACreatorCharacter>(FVector::ZeroVector, FRotator::ZeroRotator);
	Character->SetBody(Body, Sliders);
	Character->SetItemSetup(CharacterObject, Items);

	CameraActor = World->SpawnActor<AActor>();
	Capture = NewObject<USceneCaptureComponent2D>(CameraActor, TEXT("Capture"));
	Target = NewObject<UTextureRenderTarget2D>(CameraActor);
	Target->RenderTargetFormat = RTF_RGBA8_SRGB;
	Target->ClearColor = FLinearColor(0.18f, 0.18f, 0.2f, 1.f);
	Target->InitAutoFormat(600, 800);
	Target->UpdateResourceImmediate(true);
	Capture->TextureTarget = Target;
	Capture->CaptureSource = ESceneCaptureSource::SCS_FinalColorLDR;
	Capture->bCaptureEveryFrame = false;
	Capture->bCaptureOnMovement = false;
	Capture->FOVAngle = 30.f;
	// Stable brightness, as on the stage: manual exposure, no motion blur.
	FPostProcessSettings& PP = Capture->PostProcessSettings;
	PP.bOverride_AutoExposureMethod = true;
	PP.AutoExposureMethod = AEM_Manual;
	PP.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
	PP.AutoExposureApplyPhysicalCameraExposure = false;
	PP.bOverride_AutoExposureBias = true;
	PP.AutoExposureBias = 0.f;
	PP.bOverride_MotionBlurAmount = true;
	PP.MotionBlurAmount = 0.f;
	CameraActor->SetRootComponent(Capture);
	Capture->RegisterComponent();

	// BeginPlay creates the assembler (Mutable) and registers the tick functions (pose, morphs).
	for (AActor* Actor : { static_cast<AActor*>(Key), static_cast<AActor*>(Fill), static_cast<AActor*>(Character), CameraActor })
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
	CameraActor = nullptr;
	Capture = nullptr;
	Target = nullptr;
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
	const FBox Bounds = Character->GetBodyBounds();
	const float Height = Bounds.GetSize().Z;
	const FVector Focus(0.f, 0.f, Bounds.Min.Z + View.FocusFraction * Height);
	// FOVAngle is horizontal; the image is portrait (600 x 800), so the vertical half-angle is wider.
	const float TanHalfVertical = FMath::Tan(FMath::DegreesToRadians(0.5f * Capture->FOVAngle)) * (800.f / 600.f);
	const float Distance = 0.5f * View.FramedFraction * Height / TanHalfVertical;
	const FVector Dir = FRotator(0.f, View.Yaw, 0.f).Vector(); // subject faces +X
	const FVector Eye = Focus + Dir * Distance + FVector(0.f, 0.f, 0.05f * Height);
	CameraActor->SetActorLocationAndRotation(Eye, (Focus - Eye).Rotation());
	Capture->CaptureScene();

	TArray<FColor> Pixels;
	FTextureRenderTargetResource* Resource = Target->GameThread_GetRenderTargetResource();
	if (!Resource || !Resource->ReadPixels(Pixels) || Pixels.Num() != Target->SizeX * Target->SizeY)
	{
		AddError(FString::Printf(TEXT("could not read back %s"), *Name));
		return false;
	}
	for (FColor& Pixel : Pixels)
	{
		Pixel.A = 255;
	}
	const FString File = FPaths::Combine(OutDir, Name + TEXT(".png"));
	const FImageView Image(Pixels.GetData(), Target->SizeX, Target->SizeY);
	return FImageUtils::SaveImageByExtension(*File, Image);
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

void FCreatorRenderSpec::Define()
{
	BeforeEach([this]() { Setup(); });
	AfterEach([this]() { TearDown(); });

	LatentIt("renders the outfit at the slider extremes (clipping check, FR-030)", FTimespan::FromSeconds(180), [this](const FDoneDelegate& Done)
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
					// Same outfit with the leader-pose fallback (D18 comparison: no body hiding).
					Character->SetAssemblyBackend(ECharacterAssemblyBackend::LeaderPose);
					WhenIdle(FDoneDelegate::CreateLambda([this, Done, PerBackend]()
					{
						RenderPoses(TEXT("leaderpose"), [this, Done, PerBackend](int32 FallbackSaved)
						{
							TestEqual(TEXT("Leader-pose images saved"), FallbackSaved, PerBackend);
							AddInfo(FString::Printf(TEXT("clipping check images in %s"), *FPaths::ConvertRelativePathToFull(OutDir)));
							Done.Execute();
						});
					}));
				});
			}));
		}));
	});

	LatentIt("measures item swap latency with Mutable and the leader-pose fallback (spec §5.3, D18)", FTimespan::FromSeconds(180), [this](const FDoneDelegate& Done)
	{
		if (!Character) { Done.Execute(); return; }
		WhenIdle(FDoneDelegate::CreateLambda([this, Done]()
		{
			Character->RunItemBench(40, [this, Done](const TArray<FString>& MutableLines)
			{
				for (const FString& Line : MutableLines) { AddInfo(Line); }
				TestTrue(TEXT("Mutable bench ran"), MutableLines.Num() > 1);
				Character->SetAssemblyBackend(ECharacterAssemblyBackend::LeaderPose);
				WhenIdle(FDoneDelegate::CreateLambda([this, Done]()
				{
					Character->RunItemBench(40, [this, Done](const TArray<FString>& FallbackLines)
					{
						for (const FString& Line : FallbackLines) { AddInfo(Line); }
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
