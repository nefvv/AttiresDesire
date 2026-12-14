#include "CreatorLookSubsystem.h"

#include "ADGameLog.h"
#include "Camera/CameraComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Containers/Ticker.h"
#include "CreatorCameraRig.h"
#include "CreatorCharacter.h"
#include "Engine/DirectionalLight.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "ImageCore.h"
#include "ImageUtils.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "RHIStats.h"
#include "ShaderCompiler.h"
#include "RenderCore.h"
#include "UnrealClient.h"

namespace
{
	TAutoConsoleVariable<float> CVarOutlineScale(
		TEXT("ad.Look.OutlineScale"), 1.f,
		TEXT("Outline width multiplier of the quality preset (Config/DefaultScalability.ini, spec §6.3)."),
		ECVF_Scalability);

	const FName LookTestTag(TEXT("ADLookTest"));

	FString ShadingName(ECharacterShading Shading)
	{
		switch (Shading)
		{
		case ECharacterShading::ToonMaterial: return TEXT("toonA");
		case ECharacterShading::ToonPostProcess: return TEXT("toonB");
		default: return TEXT("lit");
		}
	}

	FString OutlineName(ECharacterOutline Outline)
	{
		switch (Outline)
		{
		case ECharacterOutline::InvertedHull: return TEXT("hull");
		case ECharacterOutline::PostProcess: return TEXT("post");
		default: return TEXT("none");
		}
	}

	FString AAName(ELookAntiAliasing AA)
	{
		return StaticEnum<ELookAntiAliasing>()->GetNameStringByValue(static_cast<int64>(AA)).ToLower();
	}
}

FString FLookVariant::ToString() const
{
	return FString::Printf(TEXT("%s_%s_%s"), *ShadingName(Shading), *OutlineName(Outline), *AAName(AntiAliasing));
}

bool UCreatorLookSubsystem::IsForwardShading()
{
	static const IConsoleVariable* Forward = IConsoleManager::Get().FindConsoleVariable(TEXT("r.ForwardShading"));
	return Forward && Forward->GetInt() != 0;
}

void UCreatorLookSubsystem::Deinitialize()
{
	Targets.Reset();
	Super::Deinitialize();
}

// --- targets ------------------------------------------------------------------------------------

UMaterialInterface* UCreatorLookSubsystem::SourceOf(UMaterialInterface* Material) const
{
	if (UMaterialInstanceDynamic* Dynamic = Cast<UMaterialInstanceDynamic>(Material))
	{
		if (const TWeakObjectPtr<UMaterialInterface>* Source = ToonSources.Find(Dynamic))
		{
			return Source->Get();
		}
	}
	return Material;
}

FLookTarget* UCreatorLookSubsystem::FindTarget(const USkeletalMeshComponent* Component)
{
	return Targets.FindByPredicate([Component](const FLookTarget& Target) { return Target.Component.Get() == Component; });
}

void UCreatorLookSubsystem::SetActorTargets(AActor* Owner, const TArray<USkeletalMeshComponent*>& Components, UToonLookSettings* InSettings)
{
	if (InSettings && Settings != InSettings)
	{
		Settings = InSettings;
		SyncLight();
		ApplyAntiAliasing(); // the default look's AA (D16) is set once settings arrive
	}
	RemoveActor(Owner);
	for (USkeletalMeshComponent* Component : Components)
	{
		if (!Component)
		{
			continue;
		}
		FLookTarget& Target = Targets.AddDefaulted_GetRef();
		Target.Owner = Owner;
		Target.Component = Component;
		// Current materials are the originals, unless they are toon instances of ours (re-registration).
		for (int32 Index = 0; Index < Component->GetNumMaterials(); ++Index)
		{
			Target.Originals.Add(SourceOf(Component->GetMaterial(Index)));
		}
		ApplyTo(Target);
	}
	ApplyPostProcess();
}

void UCreatorLookSubsystem::RemoveActor(AActor* Owner)
{
	Targets.RemoveAll([Owner](const FLookTarget& Target) { return !Target.Owner.IsValid() || Target.Owner.Get() == Owner || !Target.Component.IsValid(); });
}

void UCreatorLookSubsystem::ApplyTo(FLookTarget& Target)
{
	USkeletalMeshComponent* Component = Target.Component.Get();
	if (!Component)
	{
		return;
	}
	const bool bToonA = Variant.Shading == ECharacterShading::ToonMaterial && Settings && Settings->ToonMaterial;
	for (int32 Index = 0; Index < Target.Originals.Num(); ++Index)
	{
		UMaterialInterface* Material = Target.Originals[Index];
		if (bToonA)
		{
			if (!Target.Toon.IsValidIndex(Index) || !Target.Toon[Index])
			{
				Target.Toon.SetNum(Target.Originals.Num());
				Target.Toon[Index] = ToonMaterials::MakeToonInstance(*Settings, Target.Originals[Index], Component);
				ToonSources.Add(Target.Toon[Index], Target.Originals[Index]);
			}
			Material = Target.Toon[Index] ? Target.Toon[Index].Get() : Material;
		}
		Component->SetMaterial(Index, Material);
	}

	// Post-process variants read the character's pixels from the custom depth / stencil buffer.
	const bool bNeedsStencil = Variant.Shading == ECharacterShading::ToonPostProcess || Variant.Outline == ECharacterOutline::PostProcess;
	Component->SetRenderCustomDepth(bNeedsStencil);
	Component->SetCustomDepthStencilValue(Settings ? Settings->CharacterStencil : 1);

	UMaterialInterface* Overlay = nullptr;
	if (Variant.Outline == ECharacterOutline::InvertedHull && Settings && Settings->HullOutlineMaterial)
	{
		if (!HullMaterial)
		{
			HullMaterial = UMaterialInstanceDynamic::Create(Settings->HullOutlineMaterial, this);
		}
		Overlay = HullMaterial;
	}
	Component->SetOverlayMaterial(Overlay);
}

// --- post process, AA, light --------------------------------------------------------------------

void UCreatorLookSubsystem::EnsureVolume()
{
	UWorld* World = GetWorld();
	if (Volume || !World || !Settings)
	{
		return;
	}
	FActorSpawnParameters Params;
	Params.ObjectFlags = RF_Transient;
	Volume = World->SpawnActor<APostProcessVolume>(Params);
	Volume->bUnbound = true;
	Volume->Priority = 100.f; // above the stage's volume; only blendables are set, the rest stays the stage's
	if (Settings->CelPostProcessMaterial)
	{
		CelMaterial = UMaterialInstanceDynamic::Create(Settings->CelPostProcessMaterial, this);
		Volume->Settings.WeightedBlendables.Array.Add(FWeightedBlendable(0.f, CelMaterial));
	}
	if (Settings->OutlinePostProcessMaterial)
	{
		OutlineMaterial = UMaterialInstanceDynamic::Create(Settings->OutlinePostProcessMaterial, this);
		Volume->Settings.WeightedBlendables.Array.Add(FWeightedBlendable(0.f, OutlineMaterial));
	}
}

void UCreatorLookSubsystem::ApplyPostProcess()
{
	EnsureVolume();
	if (!Volume)
	{
		return;
	}
	for (FWeightedBlendable& Blendable : Volume->Settings.WeightedBlendables.Array)
	{
		if (Blendable.Object == CelMaterial)
		{
			Blendable.Weight = Variant.Shading == ECharacterShading::ToonPostProcess ? 1.f : 0.f;
		}
		else if (Blendable.Object == OutlineMaterial)
		{
			Blendable.Weight = Variant.Outline == ECharacterOutline::PostProcess ? 1.f : 0.f;
		}
	}
}

void UCreatorLookSubsystem::ApplyAntiAliasing()
{
	if (Variant.AntiAliasing == ELookAntiAliasing::MSAA && !IsForwardShading())
	{
		UE_LOG(LogADGame, Warning, TEXT("ad.Look: MSAA needs forward shading, which is read-only at runtime. Start with Scripts/play.ps1 -Forward (spec §6.1). Using TSR."));
		Variant.AntiAliasing = ELookAntiAliasing::TSR;
	}
	if (IConsoleVariable* Method = IConsoleManager::Get().FindConsoleVariable(TEXT("r.AntiAliasingMethod")))
	{
		Method->Set(static_cast<int32>(Variant.AntiAliasing), ECVF_SetByConsole);
	}
	if (Variant.AntiAliasing == ELookAntiAliasing::MSAA)
	{
		if (IConsoleVariable* Count = IConsoleManager::Get().FindConsoleVariable(TEXT("r.MSAACount")))
		{
			Count->Set(4, ECVF_SetByConsole);
		}
	}
}

void UCreatorLookSubsystem::SetVariant(const FLookVariant& NewVariant)
{
	Variant = NewVariant;
	if (IsForwardShading())
	{
		// B and the post outline's creases read the GBuffer (diffuse color, world normal), which forward shading doesn't write.
		if (Variant.Shading == ECharacterShading::ToonPostProcess)
		{
			UE_LOG(LogADGame, Warning, TEXT("ad.Look: cel post-process (B) needs deferred shading (GBuffer). Using toon material (A)."));
			Variant.Shading = ECharacterShading::ToonMaterial;
		}
		if (Variant.Outline == ECharacterOutline::PostProcess)
		{
			UE_LOG(LogADGame, Warning, TEXT("ad.Look: the post-process outline needs deferred shading (GBuffer). Using the inverted hull."));
			Variant.Outline = ECharacterOutline::InvertedHull;
		}
	}
	ApplyAntiAliasing();
	for (FLookTarget& Target : Targets)
	{
		ApplyTo(Target);
	}
	ApplyPostProcess();
	OnMaterialsChanged.Broadcast();
	UE_LOG(LogADGame, Display, TEXT("ad.Look = %s (shading %s, outline %s, AA %s)"), *Variant.ToString(), *ShadingName(Variant.Shading),
		*OutlineName(Variant.Outline), *AAName(Variant.AntiAliasing));
}

namespace
{
	/** Strength (alpha of HighlightColor) while a region is highlighted; the tint color is the MPC default. */
	constexpr float HighlightStrength = 1.f;
}

void UCreatorLookSubsystem::SetHighlight(const FCreatorHighlight& Highlight)
{
	UWorld* World = GetWorld();
	UMaterialParameterCollectionInstance* Params = (World && Settings && Settings->ToonParameters) ? World->GetParameterCollectionInstance(Settings->ToonParameters) : nullptr;
	if (!Params || (bHighlightActive && Highlight == CurrentHighlight))
	{
		return; // same capsules (the character re-sends them every bone update)
	}
	CurrentHighlight = Highlight;
	for (int32 I = 0; I < ToonMaterials::HighlightSegments; ++I)
	{
		const bool bUsed = I < Highlight.NumSegments;
		const FVector4 A = bUsed ? Highlight.A[I] : FVector4(0, 0, 0, 0); // radius 0 = slot unused
		const FVector4 B = bUsed ? Highlight.B[I] : FVector4(0, 0, 0, 0);
		Params->SetVectorParameterValue(*FString::Printf(TEXT("HighlightA%d"), I), FLinearColor(A.X, A.Y, A.Z, A.W));
		Params->SetVectorParameterValue(*FString::Printf(TEXT("HighlightB%d"), I), FLinearColor(B.X, B.Y, B.Z, 0.f));
	}
	Params->SetScalarParameterValue(ToonMaterials::HighlightGroup, static_cast<float>(Highlight.ColorGroup));
	FLinearColor Color;
	Params->GetVectorParameterValue(ToonMaterials::HighlightColor, Color);
	Color.A = HighlightStrength;
	Params->SetVectorParameterValue(ToonMaterials::HighlightColor, Color);
	bHighlightActive = Highlight.NumSegments > 0;
}

void UCreatorLookSubsystem::ClearHighlight()
{
	UWorld* World = GetWorld();
	UMaterialParameterCollectionInstance* Params = (World && Settings && Settings->ToonParameters) ? World->GetParameterCollectionInstance(Settings->ToonParameters) : nullptr;
	if (Params && bHighlightActive)
	{
		FLinearColor Color;
		Params->GetVectorParameterValue(ToonMaterials::HighlightColor, Color);
		Color.A = 0.f;
		Params->SetVectorParameterValue(ToonMaterials::HighlightColor, Color);
	}
	bHighlightActive = false;
}

void UCreatorLookSubsystem::SetOutlineWidth(float Pixels)
{
	if (Settings && Settings->ToonParameters && GetWorld())
	{
		UKismetMaterialLibrary::SetScalarParameterValue(GetWorld(), Settings->ToonParameters, ToonMaterials::OutlineWidth, Pixels * CVarOutlineScale.GetValueOnGameThread());
	}
}

void UCreatorLookSubsystem::SyncLight()
{
	UWorld* World = GetWorld();
	if (!World || !Settings || !Settings->ToonParameters)
	{
		return;
	}
	const UDirectionalLightComponent* Key = nullptr;
	for (TActorIterator<ADirectionalLight> It(World); It; ++It)
	{
		const UDirectionalLightComponent* Light = Cast<UDirectionalLightComponent>(It->GetLightComponent());
		if (Light && Light->IsVisible() && (!Key || Light->Intensity > Key->Intensity))
		{
			Key = Light;
		}
	}
	if (!Key)
	{
		UE_LOG(LogADGame, Warning, TEXT("ad.Look: no directional light; MPC_Toon keeps its default light direction."));
		return;
	}
	// Direction towards the light (the light shines along its forward vector).
	const FVector ToLight = -Key->GetForwardVector();
	UKismetMaterialLibrary::SetVectorParameterValue(World, Settings->ToonParameters, ToonMaterials::LightDirection, FLinearColor(ToLight.X, ToLight.Y, ToLight.Z, 0.f));
	UKismetMaterialLibrary::SetVectorParameterValue(World, Settings->ToonParameters, ToonMaterials::LightColor, Key->GetLightColor());
	SetOutlineWidth(UKismetMaterialLibrary::GetScalarParameterValue(World, Settings->ToonParameters, ToonMaterials::OutlineWidth) / FMath::Max(CVarOutlineScale.GetValueOnGameThread(), 0.01f));
}

// --- bench --------------------------------------------------------------------------------------

struct FLookBenchView
{
	FString Name;
	float Yaw;
	float Focus;
	float Framed;
	bool bLookTest;
};

struct FLookBenchGroup
{
	FString Name;
	TArray<FLookVariant> Variants;
};

struct FLookBenchSample
{
	FLookVariant Variant;
	double FrameMs = 0, GameMs = 0, GpuMs = 0, GpuP95Ms = 0;
	double DrawCalls = 0, Primitives = 0;
};

struct FLookBenchState
{
	TArray<FLookBenchGroup> Groups;
	TArray<FLookVariant> Unique;
	TArray<FLookBenchView> Views;
	TArray<FLookBenchSample> Samples;
	FLookVariant Restore;
	int32 MeasureFrames = 120;
	int32 VariantIndex = 0;
	int32 ViewIndex = 0;
	int32 Phase = 0; // 0 apply, 1 settle, 2 measure, 3 move camera, 4 converge, 5 shot written
	int32 Wait = 0;
	TArray<double> Frame, Game, Gpu, Draws, Prims;
	FString Dir;
	TFunction<void(const TArray<FString>&)> Done;
};

namespace
{
	ACreatorCameraRig* FindRig(UWorld* World)
	{
		for (TActorIterator<ACreatorCameraRig> It(World); It; ++It)
		{
			return *It;
		}
		return nullptr;
	}

	FBox SubjectBox(UWorld* World, bool bLookTest)
	{
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			if (bLookTest && It->ActorHasTag(LookTestTag))
			{
				return It->GetComponentsBoundingBox(true);
			}
			if (!bLookTest)
			{
				if (const ACreatorCharacter* Character = Cast<ACreatorCharacter>(*It))
				{
					return Character->GetBodyBounds();
				}
			}
		}
		return FBox(ForceInit);
	}

	/** World position of the look-test model's head bone (wide arms make its bounds useless for framing). */
	bool LookTestHead(UWorld* World, FVector& OutHead)
	{
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			const USkeletalMeshComponent* Mesh = It->ActorHasTag(LookTestTag) ? It->FindComponentByClass<USkeletalMeshComponent>() : nullptr;
			const USkeletalMesh* Asset = Mesh ? Mesh->GetSkeletalMeshAsset() : nullptr;
			if (!Asset)
			{
				continue;
			}
			const FReferenceSkeleton& Bones = Asset->GetRefSkeleton();
			for (int32 Index = 0; Index < Bones.GetNum(); ++Index)
			{
				const FString Name = Bones.GetBoneName(Index).ToString();
				// VRoid: J_Bip_C_Head; Seed-san: "head", which the FBX import renames to "head-1".
				if (Name.EndsWith(TEXT("_Head")) || Name.Equals(TEXT("head"), ESearchCase::IgnoreCase) || Name.StartsWith(TEXT("head-"), ESearchCase::IgnoreCase))
				{
					OutHead = Mesh->GetBoneLocation(Bones.GetBoneName(Index));
					return true;
				}
			}
		}
		return false;
	}

	/** Places the rig's camera like CreatorShots does: subject faces +X, yaw 90 = its right side. */
	bool PlaceCamera(UWorld* World, const FLookBenchView& View)
	{
		ACreatorCameraRig* Rig = FindRig(World);
		FBox Box = SubjectBox(World, View.bLookTest);
		FVector Head;
		if (View.bLookTest && LookTestHead(World, Head))
		{
			// Box of a 160 cm figure around the head bone, so Focus / Framed mean the same as for the character.
			const float Height = 160.f;
			Box = FBox(FVector(Head.X - 20.f, Head.Y - 20.f, Head.Z + 8.f - 0.92f * Height), FVector(Head.X + 20.f, Head.Y + 20.f, Head.Z + 8.f + 0.08f * Height));
		}
		const UCameraComponent* Camera = Rig ? Rig->FindComponentByClass<UCameraComponent>() : nullptr;
		if (!Rig || !Camera || !Box.IsValid)
		{
			return false;
		}
		FVector2D ViewSize(1920, 1080);
		if (World->GetGameViewport())
		{
			World->GetGameViewport()->GetViewportSize(ViewSize);
		}
		const float Aspect = ViewSize.Y > 0 ? static_cast<float>(ViewSize.X / ViewSize.Y) : 16.f / 9.f;
		const float Height = Box.GetSize().Z;
		const float TanHalfVertical = FMath::Tan(FMath::DegreesToRadians(0.5f * Camera->FieldOfView)) / Aspect;
		const FVector Focus(Box.GetCenter().X, Box.GetCenter().Y, Box.Min.Z + View.Focus * Height);
		const float Distance = 0.5f * View.Framed * Height / TanHalfVertical;
		const FVector Eye = Focus + FRotator(0.f, View.Yaw, 0.f).Vector() * Distance + FVector(0.f, 0.f, 0.03f * Height);
		Rig->SetActorLocationAndRotation(Eye, (Focus - Eye).Rotation());
		return true;
	}

	double Average(const TArray<double>& Values)
	{
		double Sum = 0;
		for (double V : Values) { Sum += V; }
		return Values.IsEmpty() ? 0 : Sum / Values.Num();
	}

	double Percentile95(TArray<double> Values)
	{
		if (Values.IsEmpty()) { return 0; }
		Values.Sort();
		return Values[FMath::Clamp(FMath::CeilToInt(0.95 * Values.Num()) - 1, 0, Values.Num() - 1)];
	}

	FString ShotPath(const FString& Dir, const FLookVariant& Variant, const FString& View)
	{
		return FPaths::Combine(Dir, TEXT("shots"), FString::Printf(TEXT("%s_%s.png"), *Variant.ToString(), *View));
	}

	/** Portrait crop around the image centre (the camera looks at the subject), then all side by side. */
	bool WriteSheet(const TArray<FString>& Files, const FString& Out)
	{
		TArray<FImage> Crops;
		int32 Height = 0;
		for (const FString& File : Files)
		{
			FImage Image;
			if (!FImageUtils::LoadImage(*File, Image))
			{
				continue;
			}
			Image.ChangeFormat(ERawImageFormat::BGRA8, EGammaSpace::sRGB);
			const int32 W = FMath::Min(Image.SizeX, FMath::RoundToInt(Image.SizeY * 0.62f));
			const int32 X0 = (Image.SizeX - W) / 2;
			FImage Crop(W, Image.SizeY, ERawImageFormat::BGRA8, EGammaSpace::sRGB);
			TArrayView64<FColor> Src = Image.AsBGRA8();
			TArrayView64<FColor> Dst = Crop.AsBGRA8();
			for (int32 Y = 0; Y < Image.SizeY; ++Y)
			{
				FMemory::Memcpy(&Dst[int64(Y) * W], &Src[int64(Y) * Image.SizeX + X0], W * sizeof(FColor));
			}
			Height = FMath::Max(Height, Crop.SizeY);
			Crops.Add(MoveTemp(Crop));
		}
		if (Crops.IsEmpty())
		{
			return false;
		}
		int32 Width = 0;
		for (const FImage& Crop : Crops) { Width += Crop.SizeX + 8; }
		FImage Sheet(Width, Height, ERawImageFormat::BGRA8, EGammaSpace::sRGB);
		TArrayView64<FColor> Pixels = Sheet.AsBGRA8();
		for (FColor& Pixel : Pixels) { Pixel = FColor(24, 24, 28, 255); }
		int32 X = 0;
		for (const FImage& Crop : Crops)
		{
			TConstArrayView64<FColor> Src = const_cast<FImage&>(Crop).AsBGRA8();
			for (int32 Y = 0; Y < Crop.SizeY; ++Y)
			{
				FMemory::Memcpy(&Pixels[int64(Y) * Width + X], &Src[int64(Y) * Crop.SizeX], Crop.SizeX * sizeof(FColor));
			}
			X += Crop.SizeX + 8;
		}
		if (Height > 900)
		{
			const float Scale = 900.f / Height;
			FImage Small(FMath::RoundToInt(Width * Scale), 900, ERawImageFormat::BGRA8, EGammaSpace::sRGB);
			FImageCore::ResizeImage(Sheet, Small);
			return FImageUtils::SaveImageByExtension(*Out, Small);
		}
		return FImageUtils::SaveImageByExtension(*Out, Sheet);
	}
}

void UCreatorLookSubsystem::RunBench(int32 MeasureFrames, TFunction<void(const TArray<FString>&)> Done)
{
	UWorld* World = GetWorld();
	if (bBenchRunning || !World || !FindRig(World))
	{
		UE_LOG(LogADGame, Warning, TEXT("ad.Look.Bench: needs play on the creator stage (camera rig) and no running bench."));
		if (Done) { Done({}); }
		return;
	}
	TSharedRef<FLookBenchState> State = MakeShared<FLookBenchState>();
	State->Done = MoveTemp(Done);
	State->Restore = Variant;
	State->MeasureFrames = FMath::Max(30, MeasureFrames);
	State->Dir = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Look")));
	IFileManager::Get().MakeDirectory(*FPaths::Combine(State->Dir, TEXT("shots")), true);

	using S = ECharacterShading;
	using O = ECharacterOutline;
	using A = ELookAntiAliasing;
	const bool bForward = IsForwardShading();
	const A Ref = bForward ? A::MSAA : A::TSR;
	// Forward shading has no GBuffer: B and the post outline are deferred-only (SetVariant falls back).
	TArray<FLookVariant> Shading = { { S::Lit, O::None, Ref }, { S::ToonMaterial, O::None, Ref } };
	TArray<FLookVariant> Outline = { { S::ToonMaterial, O::None, Ref }, { S::ToonMaterial, O::InvertedHull, Ref } };
	if (!bForward)
	{
		Shading.Add({ S::ToonPostProcess, O::None, Ref });
		Outline.Add({ S::ToonMaterial, O::PostProcess, Ref });
	}
	State->Groups.Add({ TEXT("shading"), Shading });
	State->Groups.Add({ TEXT("outline"), Outline });
	TArray<FLookVariant> AA = { { S::ToonMaterial, O::InvertedHull, A::TSR }, { S::ToonMaterial, O::InvertedHull, A::TAA }, { S::ToonMaterial, O::InvertedHull, A::FXAA } };
	if (IsForwardShading())
	{
		AA.Insert({ S::ToonMaterial, O::InvertedHull, A::MSAA }, 0);
	}
	State->Groups.Add({ TEXT("aa"), AA });
	for (const FLookBenchGroup& Group : State->Groups)
	{
		for (const FLookVariant& V : Group.Variants)
		{
			State->Unique.AddUnique(V);
		}
	}

	State->Views = { { TEXT("front"), 0.f, 0.52f, 1.12f, false }, { TEXT("side"), 90.f, 0.52f, 1.12f, false }, { TEXT("face"), 15.f, 0.91f, 0.24f, false } };
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		if (It->ActorHasTag(LookTestTag))
		{
			State->Views.Add({ TEXT("looktest_face"), 15.f, 0.90f, 0.26f, true });
			break;
		}
	}

	bBenchRunning = true;
	UE_LOG(LogADGame, Display, TEXT("ad.Look.Bench: %d variants x %d views, %d frames each (%s)..."), State->Unique.Num(), State->Views.Num(), State->MeasureFrames,
		IsForwardShading() ? TEXT("forward shading") : TEXT("deferred shading"));
	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(this, [this, State](float)
	{
		BenchStep(State);
		return bBenchRunning;
	}));
}

void UCreatorLookSubsystem::BenchStep(TSharedRef<FLookBenchState> State)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		bBenchRunning = false;
		return;
	}
	if (State->Wait > 0)
	{
		--State->Wait;
		return;
	}
	if (State->VariantIndex >= State->Unique.Num())
	{
		FinishBench(State);
		return;
	}
	const FLookVariant& Current = State->Unique[State->VariantIndex];
	switch (State->Phase)
	{
	case 0: // apply, back to the standard full view for timing
		SetVariant(Current);
		PlaceCamera(World, State->Views[0]);
		State->Frame.Reset(); State->Game.Reset(); State->Gpu.Reset(); State->Draws.Reset(); State->Prims.Reset();
		State->Wait = 45; // shader warm-up, TSR history
		State->Phase = 1;
		break;
	case 1: // measure, once the variant's shaders are compiled (uncooked runs compile on first use;
		// meanwhile the default material is drawn and the timing is wrong)
		if (GShaderCompilingManager && GShaderCompilingManager->GetNumRemainingJobs() > 0)
		{
			State->Wait = 10;
			break;
		}
		State->Frame.Add(FApp::GetDeltaTime() * 1000.0);
		State->Game.Add(FPlatformTime::ToMilliseconds(GGameThreadTime));
		State->Gpu.Add(FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles(0)));
		State->Draws.Add(GNumDrawCallsRHI[0]);
		State->Prims.Add(GNumPrimitivesDrawnRHI[0]);
		if (State->Gpu.Num() >= State->MeasureFrames)
		{
			FLookBenchSample& Sample = State->Samples.AddDefaulted_GetRef();
			Sample.Variant = Current;
			Sample.FrameMs = Average(State->Frame);
			Sample.GameMs = Average(State->Game);
			Sample.GpuMs = Average(State->Gpu);
			Sample.GpuP95Ms = Percentile95(State->Gpu);
			Sample.DrawCalls = Average(State->Draws);
			Sample.Primitives = Average(State->Prims);
			State->ViewIndex = 0;
			State->Phase = 2;
		}
		break;
	case 2: // camera to the next view, let TSR/TAA converge
		PlaceCamera(World, State->Views[State->ViewIndex]);
		State->Wait = 30;
		State->Phase = 3;
		break;
	case 3: // screenshot of the game viewport (the real view: AA, post process)
		if (GShaderCompilingManager && GShaderCompilingManager->GetNumRemainingJobs() > 0)
		{
			State->Wait = 10;
			break;
		}
		FScreenshotRequest::RequestScreenshot(ShotPath(State->Dir, Current, State->Views[State->ViewIndex].Name), /*bShowUI*/ false, /*bAddFilenameSuffix*/ false);
		State->Wait = 3;
		if (++State->ViewIndex >= State->Views.Num())
		{
			++State->VariantIndex;
			State->Phase = 0;
		}
		else
		{
			State->Phase = 2;
		}
		break;
	default:
		break;
	}
}

void UCreatorLookSubsystem::FinishBench(TSharedRef<FLookBenchState> State)
{
	bBenchRunning = false;
	SetVariant(State->Restore);
	if (ACreatorCameraRig* Rig = FindRig(GetWorld()))
	{
		Rig->ApplyPreset(ECreatorCameraPreset::Full, true);
	}

	TArray<FString> Lines;
	FVector2D ViewSize(0, 0);
	if (GetWorld()->GetGameViewport())
	{
		GetWorld()->GetGameViewport()->GetViewportSize(ViewSize);
	}
	Lines.Add(FString::Printf(TEXT("Look bench (spec §6.1, D16): %s shading, viewport %.0fx%.0f, %d frames per variant, %s."),
		IsForwardShading() ? TEXT("forward") : TEXT("deferred"), ViewSize.X, ViewSize.Y, State->MeasureFrames, *FDateTime::Now().ToString()));
	Lines.Add(TEXT(""));
	Lines.Add(TEXT("| Variant | Frame ms | Game ms | GPU ms (avg) | GPU ms (p95) | Draw calls | Primitives |"));
	Lines.Add(TEXT("|---|---|---|---|---|---|---|"));
	for (const FLookBenchSample& Sample : State->Samples)
	{
		Lines.Add(FString::Printf(TEXT("| %s | %.2f | %.2f | %.2f | %.2f | %.0f | %.0f |"), *Sample.Variant.ToString(), Sample.FrameMs, Sample.GameMs,
			Sample.GpuMs, Sample.GpuP95Ms, Sample.DrawCalls, Sample.Primitives));
	}
	Lines.Add(TEXT(""));
	for (const FLookBenchGroup& Group : State->Groups)
	{
		TArray<FString> Names;
		for (const FLookVariant& V : Group.Variants) { Names.Add(V.ToString()); }
		for (const FLookBenchView& View : State->Views)
		{
			TArray<FString> Files;
			for (const FLookVariant& V : Group.Variants) { Files.Add(ShotPath(State->Dir, V, View.Name)); }
			const FString Sheet = FPaths::Combine(State->Dir, FString::Printf(TEXT("sheet_%s_%s.png"), *Group.Name, *View.Name));
			const bool bSaved = WriteSheet(Files, Sheet);
			Lines.Add(FString::Printf(TEXT("Sheet %s (left to right: %s): %s"), *FPaths::GetCleanFilename(Sheet), *FString::Join(Names, TEXT(", ")), bSaved ? TEXT("saved") : TEXT("FAILED")));
		}
	}
	const FString Table = FPaths::Combine(State->Dir, IsForwardShading() ? TEXT("bench_forward.md") : TEXT("bench.md"));
	FFileHelper::SaveStringToFile(FString::Join(Lines, TEXT("\n")) + TEXT("\n"), *Table, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	for (const FString& Line : Lines)
	{
		UE_LOG(LogADGame, Display, TEXT("%s"), *Line);
	}
	UE_LOG(LogADGame, Display, TEXT("ad.Look.Bench: done, %s"), *Table);
	if (State->Done) { State->Done(Lines); }
}

// --- console --------------------------------------------------------------------------------------

namespace
{
	UCreatorLookSubsystem* LookOf(UWorld* World)
	{
		UCreatorLookSubsystem* Look = World ? World->GetSubsystem<UCreatorLookSubsystem>() : nullptr;
		if (!Look)
		{
			UE_LOG(LogADGame, Warning, TEXT("ad.Look: no world."));
		}
		return Look;
	}

	void LookCommand(const TArray<FString>& Args, UWorld* World)
	{
		if (UCreatorLookSubsystem* Look = LookOf(World))
		{
			Look->SetVariant(Look->GetVariant()); // re-apply and print
			UE_LOG(LogADGame, Display, TEXT("ad.Look: forward shading %s; commands ad.Look.Shading lit|a|b, ad.Look.Outline none|hull|post, ad.Look.AA none|fxaa|taa|tsr|msaa, ad.Look.OutlineWidth <px>, ad.Look.Light, ad.Look.Bench [frames]"),
				UCreatorLookSubsystem::IsForwardShading() ? TEXT("on") : TEXT("off"));
		}
	}

	void ShadingCommand(const TArray<FString>& Args, UWorld* World)
	{
		UCreatorLookSubsystem* Look = LookOf(World);
		if (!Look || Args.Num() != 1)
		{
			UE_LOG(LogADGame, Display, TEXT("Usage: ad.Look.Shading lit|a|b"));
			return;
		}
		FLookVariant V = Look->GetVariant();
		const FString A = Args[0].ToLower();
		V.Shading = A == TEXT("a") || A == TEXT("toona") ? ECharacterShading::ToonMaterial : A == TEXT("b") || A == TEXT("toonb") ? ECharacterShading::ToonPostProcess : ECharacterShading::Lit;
		Look->SetVariant(V);
	}

	void OutlineCommand(const TArray<FString>& Args, UWorld* World)
	{
		UCreatorLookSubsystem* Look = LookOf(World);
		if (!Look || Args.Num() != 1)
		{
			UE_LOG(LogADGame, Display, TEXT("Usage: ad.Look.Outline none|hull|post"));
			return;
		}
		FLookVariant V = Look->GetVariant();
		const FString A = Args[0].ToLower();
		V.Outline = A == TEXT("hull") ? ECharacterOutline::InvertedHull : A == TEXT("post") ? ECharacterOutline::PostProcess : ECharacterOutline::None;
		Look->SetVariant(V);
	}

	void AACommand(const TArray<FString>& Args, UWorld* World)
	{
		UCreatorLookSubsystem* Look = LookOf(World);
		const int64 Value = Args.Num() == 1 ? StaticEnum<ELookAntiAliasing>()->GetValueByNameString(Args[0]) : INDEX_NONE;
		if (!Look || Value == INDEX_NONE)
		{
			UE_LOG(LogADGame, Display, TEXT("Usage: ad.Look.AA none|fxaa|taa|tsr|msaa (msaa needs forward shading)"));
			return;
		}
		FLookVariant V = Look->GetVariant();
		V.AntiAliasing = static_cast<ELookAntiAliasing>(Value);
		Look->SetVariant(V);
	}

	void OutlineWidthCommand(const TArray<FString>& Args, UWorld* World)
	{
		if (UCreatorLookSubsystem* Look = LookOf(World))
		{
			const float Pixels = Args.Num() == 1 ? FCString::Atof(*Args[0]) : 1.5f;
			Look->SetOutlineWidth(Pixels);
			UE_LOG(LogADGame, Display, TEXT("ad.Look.OutlineWidth = %.2f px (x ad.Look.OutlineScale %.2f)"), Pixels, CVarOutlineScale.GetValueOnGameThread());
		}
	}

	void LightCommand(const TArray<FString>& Args, UWorld* World)
	{
		if (UCreatorLookSubsystem* Look = LookOf(World))
		{
			Look->SyncLight();
		}
	}

	void BenchCommand(const TArray<FString>& Args, UWorld* World)
	{
		if (UCreatorLookSubsystem* Look = LookOf(World))
		{
			Look->RunBench(Args.Num() > 0 ? FCString::Atoi(*Args[0]) : 120);
		}
	}

	FAutoConsoleCommandWithWorldAndArgs GLook(TEXT("ad.Look"), TEXT("Shows the current look variant (spec §6.1, D16)."), FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&LookCommand));
	FAutoConsoleCommandWithWorldAndArgs GLookShading(TEXT("ad.Look.Shading"), TEXT("Character shading: lit (placeholder), a (toon materials), b (post-process cel shading)."), FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&ShadingCommand));
	FAutoConsoleCommandWithWorldAndArgs GLookOutline(TEXT("ad.Look.Outline"), TEXT("Character outline: none, hull (inverted hull overlay), post (post-process edges)."), FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&OutlineCommand));
	FAutoConsoleCommandWithWorldAndArgs GLookAA(TEXT("ad.Look.AA"), TEXT("Anti-aliasing: none, fxaa, taa, tsr, msaa (msaa only with forward shading: Scripts/play.ps1 -Forward)."), FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&AACommand));
	FAutoConsoleCommandWithWorldAndArgs GLookWidth(TEXT("ad.Look.OutlineWidth"), TEXT("Outline width in pixels at 1080p (default 1.5)."), FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&OutlineWidthCommand));
	FAutoConsoleCommandWithWorldAndArgs GLookLight(TEXT("ad.Look.Light"), TEXT("Copies the key light's direction and color into MPC_Toon."), FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&LightCommand));
	FAutoConsoleCommandWithWorldAndArgs GLookBench(TEXT("ad.Look.Bench"), TEXT("Cycles the look variants, measures GPU ms and saves side-by-side sheets to Saved/Look/ ('ad.Look.Bench [frames]')."), FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&BenchCommand));
}
