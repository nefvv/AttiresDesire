#include "CharacterApply.h"
#include "CharacterAssembler.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Containers/Ticker.h"
#include "CreatorCharacter.h"
#include "CreatorShots.h"
#include "Engine/DataTable.h"
#include "Engine/DirectionalLight.h"
#include "Engine/Engine.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "ImageCore.h"
#include "ImageUtils.h"
#include "ItemDefinition.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "ShaderCompiler.h"
#include "ToonLook.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace ColorsRenderTest
{
	const TCHAR* BodyPath = TEXT("/Game/AttiresDesire/Characters/Base/BodyA/SK_BodyA.SK_BodyA");
	const TCHAR* SlidersPath = TEXT("/Game/AttiresDesire/Characters/Base/BodyA/DT_BodySliders.DT_BodySliders");
	const TCHAR* ObjectPath = TEXT("/Game/AttiresDesire/Characters/Base/CO_Character.CO_Character");
	const TCHAR* LookPath = TEXT("/Game/AttiresDesire/Materials/Toon/DA_ToonLook.DA_ToonLook");
	const TCHAR* ItemPaths[] = {
		TEXT("/Game/AttiresDesire/Items/Hair/hair_short_01/DA_hair_short_01.DA_hair_short_01"),
		TEXT("/Game/AttiresDesire/Items/Hair/hair_ponytail_01/DA_hair_ponytail_01.DA_hair_ponytail_01"),
		TEXT("/Game/AttiresDesire/Items/Top/top_tank_01/DA_top_tank_01.DA_top_tank_01"),
	};

	enum class EHue : uint8 { Red, Green, Blue, Yellow, Magenta, Cyan, Orange, Count };

	/** Which saturated hue a rendered pixel shows, if any (8 bit sRGB after the toon ramp and tone mapping). */
	bool Classify(const FColor& C, EHue& Out)
	{
		const float R = C.R, G = C.G, B = C.B;
		const float Max = FMath::Max3(R, G, B);
		if (Max < 70.f)
		{
			return false;
		}
		if (R > 2.5f * G && R > 2.5f * B) { Out = EHue::Red; return true; }
		if (G > 1.8f * R && G > 1.8f * B) { Out = EHue::Green; return true; }
		if (B > 1.8f * R && B > 1.8f * G) { Out = EHue::Blue; return true; }
		if (R > 1.8f * B && G > 1.8f * B && FMath::Abs(R - G) < 0.3f * Max) { Out = EHue::Yellow; return true; }
		if (R > 1.8f * G && B > 1.8f * G && FMath::Abs(R - B) < 0.35f * Max) { Out = EHue::Magenta; return true; }
		if (G > 1.8f * R && B > 1.8f * R && FMath::Abs(G - B) < 0.35f * Max) { Out = EHue::Cyan; return true; }
		if (R > 1.3f * G && G > 1.5f * B && G > 0.3f * R) { Out = EHue::Orange; return true; }
		return false;
	}

	struct FHueCounts
	{
		int32 Count[static_cast<int32>(EHue::Count)] = {};
		/** Sum of x of the pixels per hue (to tell left from right). */
		double SumX[static_cast<int32>(EHue::Count)] = {};
		int32 Of(EHue Hue) const { return Count[static_cast<int32>(Hue)]; }
		double MeanX(EHue Hue) const { return Count[static_cast<int32>(Hue)] ? SumX[static_cast<int32>(Hue)] / Count[static_cast<int32>(Hue)] : 0.0; }
	};

	bool CountHues(const FString& File, FHueCounts& Out)
	{
		FImage Loaded;
		if (!FImageUtils::LoadImage(*File, Loaded))
		{
			return false;
		}
		FImage Bgra;
		Loaded.CopyTo(Bgra, ERawImageFormat::BGRA8, EGammaSpace::sRGB);
		const FColor* Pixels = reinterpret_cast<const FColor*>(Bgra.RawData.GetData());
		for (int32 Y = 0; Y < Bgra.SizeY; ++Y)
		{
			for (int32 X = 0; X < Bgra.SizeX; ++X)
			{
				EHue Hue;
				if (Classify(Pixels[Y * Bgra.SizeX + X], Hue))
				{
					++Out.Count[static_cast<int32>(Hue)];
					Out.SumX[static_cast<int32>(Hue)] += X;
				}
			}
		}
		return true;
	}

	FString Describe(const FHueCounts& C)
	{
		return FString::Printf(TEXT("red %d green %d blue %d yellow %d magenta %d cyan %d orange %d"), C.Of(EHue::Red), C.Of(EHue::Green), C.Of(EHue::Blue),
			C.Of(EHue::Yellow), C.Of(EHue::Magenta), C.Of(EHue::Cyan), C.Of(EHue::Orange));
	}
}

/**
 * Visual verification of the color regions (FR-022, FR-023, FR-025): a character with distinct, saturated colors per
 * region is rendered with the default toon look and the pixels are classified by hue.
 */
BEGIN_DEFINE_SPEC(FCreatorColorsRenderSpec, "AttiresDesire.Render.CharacterColors",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
	UWorld* World = nullptr;
	ACreatorCharacter* Character = nullptr;
	FPostProcessSettings PostProcess;
	FString OutDir;

	void Setup();
	void TearDown();
	void WhenIdle(const FDoneDelegate& Done);
	void Settle(int32 Frames, TFunction<void()> Then);
	bool Shoot(const TCHAR* Name, float Yaw, float Focus, float Framed, ColorsRenderTest::FHueCounts& Counts);
END_DEFINE_SPEC(FCreatorColorsRenderSpec)

void FCreatorColorsRenderSpec::Setup()
{
	USkeletalMesh* Body = LoadObject<USkeletalMesh>(nullptr, ColorsRenderTest::BodyPath);
	UDataTable* Sliders = LoadObject<UDataTable>(nullptr, ColorsRenderTest::SlidersPath);
	UObject* CharacterObject = LoadObject<UObject>(nullptr, ColorsRenderTest::ObjectPath);
	UToonLookSettings* Look = LoadObject<UToonLookSettings>(nullptr, ColorsRenderTest::LookPath);
	TArray<UItemDefinition*> Items;
	for (const TCHAR* Path : ColorsRenderTest::ItemPaths)
	{
		if (UItemDefinition* Item = LoadObject<UItemDefinition>(nullptr, Path))
		{
			Items.Add(Item);
		}
	}
	if (!TestNotNull(TEXT("SK_BodyA"), Body) || !TestNotNull(TEXT("DT_BodySliders"), Sliders) || !TestNotNull(TEXT("CO_Character"), CharacterObject)
		|| !TestNotNull(TEXT("DA_ToonLook"), Look) || !TestEqual(TEXT("Items"), Items.Num(), 3))
	{
		return;
	}
	World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("ADCharacterColorsRenderTestWorld"));
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	World->InitializeActorsForPlay(FURL());

	ADirectionalLight* Key = World->SpawnActor<ADirectionalLight>(FVector::ZeroVector, FRotator(-40.f, -135.f, 0.f));
	CastChecked<UDirectionalLightComponent>(Key->GetLightComponent())->SetIntensity(4.f);
	ADirectionalLight* Fill = World->SpawnActor<ADirectionalLight>(FVector::ZeroVector, FRotator(-15.f, 120.f, 0.f));
	CastChecked<UDirectionalLightComponent>(Fill->GetLightComponent())->SetIntensity(2.5f);
	CastChecked<UDirectionalLightComponent>(Fill->GetLightComponent())->SetCastShadows(false);

	Character = World->SpawnActor<ACreatorCharacter>(FVector::ZeroVector, FRotator::ZeroRotator);
	Character->SetBody(Body, Sliders);
	Character->SetItemSetup(CharacterObject, Items);
	Character->SetLookSettings(Look); // the default look (D16): toon A + hull

	PostProcess.bOverride_AutoExposureMethod = true;
	PostProcess.AutoExposureMethod = AEM_Manual;
	PostProcess.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
	PostProcess.AutoExposureApplyPhysicalCameraExposure = false;
	PostProcess.bOverride_AutoExposureBias = true;
	PostProcess.AutoExposureBias = 0.f;
	PostProcess.bOverride_MotionBlurAmount = true;
	PostProcess.MotionBlurAmount = 0.f;

	for (AActor* Actor : { static_cast<AActor*>(Key), static_cast<AActor*>(Fill), static_cast<AActor*>(Character) })
	{
		Actor->DispatchBeginPlay();
	}
	OutDir = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Screenshots"), TEXT("CharacterColors"));
	IFileManager::Get().MakeDirectory(*OutDir, true);
}

void FCreatorColorsRenderSpec::TearDown()
{
	if (World)
	{
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
	}
	World = nullptr;
	Character = nullptr;
}

void FCreatorColorsRenderSpec::WhenIdle(const FDoneDelegate& Done)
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

void FCreatorColorsRenderSpec::Settle(int32 Frames, TFunction<void()> Then)
{
	// Material parameters and morph weights reach the render thread over a few engine frames.
	TSharedRef<int32> Left = MakeShared<int32>(Frames);
	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([this, Left, Then](float)
	{
		if (World)
		{
			World->Tick(LEVELTICK_All, 1.f / 60.f);
		}
		if (--*Left > 0)
		{
			return true;
		}
		// The first frames with new material permutations render without them until the shaders are compiled.
		if (GShaderCompilingManager)
		{
			GShaderCompilingManager->FinishAllCompilation();
		}
		if (World)
		{
			World->Tick(LEVELTICK_All, 1.f / 60.f);
		}
		Then();
		return false;
	}));
}

bool FCreatorColorsRenderSpec::Shoot(const TCHAR* Name, float Yaw, float Focus, float Framed, ColorsRenderTest::FHueCounts& Counts)
{
	CreatorShots::FView View;
	View.Yaw = Yaw;
	View.FocusFraction = Focus;
	View.FramedFraction = Framed;
	const FString File = FPaths::Combine(OutDir, FString(Name) + TEXT(".png"));
	if (!CreatorShots::Capture(World, Character->GetBodyBounds(), View, File, FIntPoint(600, 800), &PostProcess))
	{
		AddError(FString::Printf(TEXT("could not capture %s"), Name));
		return false;
	}
	if (!ColorsRenderTest::CountHues(File, Counts))
	{
		AddError(FString::Printf(TEXT("could not read %s"), *File));
		return false;
	}
	AddInfo(FString::Printf(TEXT("%s: %s (%s)"), Name, *ColorsRenderTest::Describe(Counts), *FPaths::ConvertRelativePathToFull(File)));
	return true;
}

void FCreatorColorsRenderSpec::Define()
{
	BeforeEach([this]() { Setup(); });
	AfterEach([this]() { TearDown(); });

	LatentIt("renders the region colors of skin, hair, eyes and outfit, and recolors without a rebuild", FTimespan::FromSeconds(180), [this](const FDoneDelegate& Done)
	{
		if (!Character) { Done.Execute(); return; }
		WhenIdle(FDoneDelegate::CreateLambda([this, Done]()
		{
			FCharacterData A = Character->ReadCharacterData();
			A.Hair.Style = TEXT("hair_short_01");
			A.Outfit.Top.Id = TEXT("top_tank_01");
			A.Skin.Tone = TEXT("#FF0000");
			A.Hair.Color = TEXT("#00FF00");
			A.Hair.Highlight = TEXT("#FFFF00");
			A.Outfit.Top.Colors = { TEXT("#0000FF"), TEXT("#FF00FF") };
			A.Face.Eyes.IrisLeft = TEXT("#00FFFF");
			A.Face.Eyes.IrisRight = TEXT("#FF8000");
			Character->ApplyCharacterData(A, FOnCharacterApplied::CreateLambda([this, Done](const FCharacterApplyResult&)
			{
				WhenIdle(FDoneDelegate::CreateLambda([this, Done]()
				{
					Settle(6, [this, Done]()
					{
						using namespace ColorsRenderTest;
						FHueCounts Front, Face, Eyes;
						if (!Shoot(TEXT("colors_A_front"), 0.f, 0.52f, 1.2f, Front) || !Shoot(TEXT("colors_A_face"), 0.f, 0.93f, 0.25f, Face)
							|| !Shoot(TEXT("colors_A_eyes"), 0.f, 0.935f, 0.08f, Eyes))
						{
							Done.Execute();
							return;
						}
						TestTrue(FString::Printf(TEXT("skin renders red (%d px)"), Front.Of(EHue::Red)), Front.Of(EHue::Red) > 2000);
						TestTrue(FString::Printf(TEXT("hair color renders green (%d px)"), Front.Of(EHue::Green)), Front.Of(EHue::Green) > 150);
						TestTrue(FString::Printf(TEXT("hair highlight renders yellow (%d px)"), Face.Of(EHue::Yellow)), Face.Of(EHue::Yellow) + Front.Of(EHue::Yellow) > 40);
						TestTrue(FString::Printf(TEXT("top main renders blue (%d px)"), Front.Of(EHue::Blue)), Front.Of(EHue::Blue) > 1000);
						TestTrue(FString::Printf(TEXT("top trim renders magenta (%d px)"), Front.Of(EHue::Magenta)), Front.Of(EHue::Magenta) > 100);
						TestTrue(FString::Printf(TEXT("left iris renders cyan (%d px)"), Eyes.Of(EHue::Cyan)), Eyes.Of(EHue::Cyan) > 30);
						TestTrue(FString::Printf(TEXT("right iris renders orange (%d px)"), Eyes.Of(EHue::Orange)), Eyes.Of(EHue::Orange) > 30);
						if (Eyes.Of(EHue::Cyan) > 0 && Eyes.Of(EHue::Orange) > 0)
						{
							// Viewed from the front the character's left (iris left) is on the right of the image.
							TestTrue(TEXT("the left iris is on the character's left side"), Eyes.MeanX(EHue::Cyan) > Eyes.MeanX(EHue::Orange) + 5.0);
						}

						// Recolor the skin only: material parameters, no rebuild.
						const int32 Updates = Character->GetAssembler()->GetUpdateCount();
						FCharacterData B = Character->ReadCharacterData();
						B.Skin.Tone = TEXT("#00FF00");
						Character->ApplyCharacterData(B);
						TestEqual(TEXT("recolor does not rebuild"), Character->GetAssembler()->GetUpdateCount(), Updates);
						Settle(6, [this, Done, Front]()
						{
							FHueCounts After;
							if (Shoot(TEXT("colors_B_front"), 0.f, 0.52f, 1.2f, After))
							{
								TestTrue(FString::Printf(TEXT("skin is green now (green %d px, was %d)"), After.Of(EHue::Green), Front.Of(EHue::Green)), After.Of(EHue::Green) > Front.Of(EHue::Green) + 2000);
								TestTrue(FString::Printf(TEXT("skin is no longer red (%d px, was %d)"), After.Of(EHue::Red), Front.Of(EHue::Red)), After.Of(EHue::Red) < Front.Of(EHue::Red) / 3);
								TestTrue(FString::Printf(TEXT("the top keeps its colors (blue %d px, was %d)"), After.Of(EHue::Blue), Front.Of(EHue::Blue)), After.Of(EHue::Blue) > Front.Of(EHue::Blue) / 2);
							}
							Done.Execute();
						});
					});
				}));
			}));
		}));
	});
}

#endif
