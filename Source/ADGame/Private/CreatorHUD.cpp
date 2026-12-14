#include "CreatorHUD.h"

#include "CanvasItem.h"
#include "CreatorCameraRig.h"
#include "CreatorDevPanel.h"
#include "CreatorUiHooks.h"
#include "DynamicRHI.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RenderTimer.h"
#include "Scalability.h"

#define LOCTEXT_NAMESPACE "CreatorHUD"

namespace
{
	TAutoConsoleVariable<int32> CVarStatsOverlay(
		TEXT("ad.StatsOverlay"),
		0,
		TEXT("Shows the creator stats overlay (fps, stat unit timings, character budgets). 0 = off, 1 = on."),
		ECVF_Default);

	constexpr double TextRefreshSeconds = 0.25;
	constexpr double CharacterStatsRefreshSeconds = 1.0;
	constexpr float Smoothing = 0.1f; // same running average as `stat unit`

	float Smooth(float Current, float Raw)
	{
		return Current <= 0.f ? Raw : (1.f - Smoothing) * Current + Smoothing * Raw;
	}

	FText Ms(float Value)
	{
		FNumberFormattingOptions Options;
		Options.MinimumFractionalDigits = 2;
		Options.MaximumFractionalDigits = 2;
		return FText::AsNumber(Value, &Options);
	}

	FText QualityName(int32 Level)
	{
		switch (Level)
		{
		case 0: return LOCTEXT("QualityLow", "Low");
		case 1: return LOCTEXT("QualityMedium", "Medium");
		case 2: return LOCTEXT("QualityHigh", "High");
		case 3: return LOCTEXT("QualityEpic", "Epic");
		case 4: return LOCTEXT("QualityCinematic", "Cinematic");
		default: return LOCTEXT("QualityCustom", "Custom");
		}
	}
}

ACreatorHUD::ACreatorHUD()
{
	Lines.Reserve(8);
}

bool ACreatorHUD::IsStatsOverlayVisible()
{
	return CVarStatsOverlay.GetValueOnGameThread() != 0;
}

void ACreatorHUD::SetStatsOverlayVisible(bool bVisible)
{
	CVarStatsOverlay->Set(bVisible ? 1 : 0, ECVF_SetByCode);
}

void ACreatorHUD::ToggleStatsOverlay()
{
	SetStatsOverlayVisible(!IsStatsOverlayVisible());
}

void ACreatorHUD::BeginPlay()
{
	Super::BeginPlay();
	if (FParse::Param(FCommandLine::Get(), TEXT("debugstats")))
	{
		SetStatsOverlayVisible(true);
	}
	LastSampleTime = FPlatformTime::Seconds();

	// The creator screen (ADUI) shows itself on this event (spec §8.3). `-nocreatorui` skips it (perf comparisons without UI).
	if (!FParse::Param(FCommandLine::Get(), TEXT("nocreatorui")))
	{
		CreatorUiHooks::OnHudBeginPlay().Broadcast(this);
	}
}

void ACreatorHUD::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	CreatorUiHooks::OnHudEndPlay().Broadcast(this);
#if !UE_BUILD_SHIPPING
	CreatorDevPanel::Hide();
#endif
	Super::EndPlay(EndPlayReason);
}

void ACreatorHUD::SampleTimings()
{
	const double Now = FPlatformTime::Seconds();
	const float RawFrameMs = static_cast<float>((Now - LastSampleTime) * 1000.0);
	LastSampleTime = Now;

	Timings.FrameMs = Smooth(Timings.FrameMs, RawFrameMs);
	Timings.GameMs = Smooth(Timings.GameMs, FPlatformTime::ToMilliseconds(GGameThreadTime));
	Timings.DrawMs = Smooth(Timings.DrawMs, FPlatformTime::ToMilliseconds(GRenderThreadTime));
	Timings.RhiMs = Smooth(Timings.RhiMs, FPlatformTime::ToMilliseconds(GRHIThreadTime));
	Timings.GpuMs = Smooth(Timings.GpuMs, FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles(0)));
}

AActor* ACreatorHUD::FindSubject() const
{
	const APlayerController* PC = GetOwningPlayerController();
	const ACreatorCameraRig* Rig = PC ? Cast<ACreatorCameraRig>(PC->GetPawn()) : nullptr;
	return Rig ? Rig->GetSubject() : nullptr;
}

void ACreatorHUD::RebuildLines()
{
	Lines.Reset();

	const float Fps = Timings.FrameMs > 0.f ? 1000.f / Timings.FrameMs : 0.f;
	FNumberFormattingOptions NoDecimals;
	NoDecimals.MaximumFractionalDigits = 0;

	Lines.Add({ FText::Format(LOCTEXT("FpsLine", "{0} fps   Frame {1} ms"), FText::AsNumber(Fps, &NoDecimals), Ms(Timings.FrameMs)) });
	Lines.Add({ FText::Format(LOCTEXT("UnitLine", "Game {0}   Draw {1}   RHI {2}   GPU {3} ms"),
		Ms(Timings.GameMs), Ms(Timings.DrawMs), Ms(Timings.RhiMs), Ms(Timings.GpuMs)) });

	int32 SizeX = 0, SizeY = 0;
	if (const APlayerController* PC = GetOwningPlayerController())
	{
		PC->GetViewportSize(SizeX, SizeY);
	}
	Lines.Add({ FText::Format(LOCTEXT("ViewLine", "{0} x {1}   Quality {2}"),
		FText::AsNumber(SizeX, &FNumberFormattingOptions::DefaultNoGrouping()),
		FText::AsNumber(SizeY, &FNumberFormattingOptions::DefaultNoGrouping()),
		QualityName(Scalability::GetQualityLevels().GetSingleQualityLevel())) });

	if (!bHasCharacterStats)
	{
		Lines.Add({ LOCTEXT("NoSubject", "Character: none") });
		return;
	}

	const FCharacterStats& S = CharacterStats;
	Lines.Add({ FText::Format(LOCTEXT("TrisLine", "Character tris {0} / {1}   meshes {2}"),
		FText::AsNumber(S.Triangles), FText::AsNumber(CharacterBudget::MaxTriangles), FText::AsNumber(S.MeshComponents)),
		S.Triangles > CharacterBudget::MaxTriangles });
	Lines.Add({ FText::Format(LOCTEXT("LodLine", "Rendering LOD {0} of {1} ({2} tris)"),
		FText::AsNumber(S.RenderedLOD), FText::AsNumber(S.LODCount), FText::AsNumber(S.RenderedTriangles)),
		S.LODCount > 0 && S.LODCount < 2 });
	Lines.Add({ FText::Format(LOCTEXT("SectionsLine", "Sections {0} / {1}   Bones {2} / {3}"),
		FText::AsNumber(S.Sections), FText::AsNumber(CharacterBudget::MaxSections),
		FText::AsNumber(S.Bones), FText::AsNumber(CharacterBudget::MaxBones)),
		S.Sections > CharacterBudget::MaxSections || S.Bones > CharacterBudget::MaxBones });

	FNumberFormattingOptions OneDecimal;
	OneDecimal.MinimumFractionalDigits = 1;
	OneDecimal.MaximumFractionalDigits = 1;
	const double TexMB = static_cast<double>(S.TextureMemoryBytes) / (1024.0 * 1024.0);
	const double TexBudgetMB = static_cast<double>(CharacterBudget::MaxTextureMemoryHighBytes) / (1024.0 * 1024.0);
	Lines.Add({ FText::Format(LOCTEXT("TexLine", "Textures {0} MB / {1} MB (High)"),
		FText::AsNumber(TexMB, &OneDecimal), FText::AsNumber(TexBudgetMB, &NoDecimals)),
		S.TextureMemoryBytes > CharacterBudget::MaxTextureMemoryHighBytes });
}

void ACreatorHUD::DrawHUD()
{
	Super::DrawHUD();

	SampleTimings();
	if (!IsStatsOverlayVisible() || !Canvas)
	{
		return;
	}

	const double Now = FPlatformTime::Seconds();
	if (LastCharacterStatsTime < 0.0 || Now - LastCharacterStatsTime >= CharacterStatsRefreshSeconds)
	{
		LastCharacterStatsTime = Now;
		const AActor* Subject = FindSubject();
		bHasCharacterStats = Subject != nullptr;
		CharacterStats = FCharacterStats::FromActor(Subject);
	}
	if (LastTextTime < 0.0 || Now - LastTextTime >= TextRefreshSeconds)
	{
		LastTextTime = Now;
		RebuildLines();
	}

	const UFont* Font = GEngine ? GEngine->GetSmallFont() : nullptr;
	if (!Font)
	{
		return;
	}

	const float Scale = FMath::Max(1.f, Canvas->ClipY / 1080.f) * 1.25f;
	const float LineHeight = Font->GetMaxCharHeight() * Scale + 2.f;
	const float Padding = 8.f;
	const FVector2D Origin(16.f, 16.f);

	FCanvasTileItem Background(Origin, FVector2D(430.f * Scale, Lines.Num() * LineHeight + 2.f * Padding),
		FLinearColor(0.f, 0.f, 0.f, 0.55f));
	Background.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Background);

	float Y = Origin.Y + Padding;
	for (const FLine& Line : Lines)
	{
		FCanvasTextItem Item(FVector2D(Origin.X + Padding, Y), Line.Text, Font,
			Line.bOverBudget ? FLinearColor(1.f, 0.3f, 0.25f) : FLinearColor(0.9f, 0.95f, 1.f));
		Item.Scale = FVector2D(Scale, Scale);
		Item.EnableShadow(FLinearColor::Black);
		Canvas->DrawItem(Item);
		Y += LineHeight;
	}
}

#undef LOCTEXT_NAMESPACE
