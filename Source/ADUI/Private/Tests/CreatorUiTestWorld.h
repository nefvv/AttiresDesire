#pragma once

#include "BodyRegions.h"
#include "CharacterAssembler.h"
#include "Containers/Ticker.h"
#include "CreatorCameraRig.h"
#include "CreatorCharacter.h"
#include "CreatorPlayerController.h"
#include "Engine/DataTable.h"
#include "Engine/Engine.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "ItemDefinition.h"
#include "Misc/AutomationTest.h"
#include "ToonLook.h"

#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING

/** A test world with the creator stage's actors (character with the real assets, camera rig, controller), as the ADGame specs build it. */
struct FCreatorUiTestWorld
{
	UWorld* World = nullptr;
	ACreatorCharacter* Character = nullptr;
	ACreatorCameraRig* Rig = nullptr;
	ACreatorPlayerController* Controller = nullptr;
	UDataTable* Sliders = nullptr;

	bool Setup(FAutomationTestBase& Test, const TCHAR* WorldName)
	{
		USkeletalMesh* Body = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/AttiresDesire/Characters/Base/BodyA/SK_BodyA.SK_BodyA"));
		Sliders = LoadObject<UDataTable>(nullptr, TEXT("/Game/AttiresDesire/Characters/Base/BodyA/DT_BodySliders.DT_BodySliders"));
		UDataTable* Regions = LoadObject<UDataTable>(nullptr, TEXT("/Game/AttiresDesire/Characters/Base/BodyA/DT_BodyRegions.DT_BodyRegions"));
		UObject* CharacterObject = LoadObject<UObject>(nullptr, TEXT("/Game/AttiresDesire/Characters/Base/CO_Character.CO_Character"));
		UToonLookSettings* Look = LoadObject<UToonLookSettings>(nullptr, TEXT("/Game/AttiresDesire/Materials/Toon/DA_ToonLook.DA_ToonLook"));
		TArray<UItemDefinition*> Items;
		for (const TCHAR* Path : {
			TEXT("/Game/AttiresDesire/Items/Hair/hair_short_01/DA_hair_short_01.DA_hair_short_01"),
			TEXT("/Game/AttiresDesire/Items/Hair/hair_ponytail_01/DA_hair_ponytail_01.DA_hair_ponytail_01"),
			TEXT("/Game/AttiresDesire/Items/Top/top_tank_01/DA_top_tank_01.DA_top_tank_01") })
		{
			if (UItemDefinition* Item = LoadObject<UItemDefinition>(nullptr, Path))
			{
				Items.Add(Item);
			}
		}
		if (!Test.TestNotNull(TEXT("SK_BodyA"), Body) || !Test.TestNotNull(TEXT("DT_BodySliders"), Sliders) || !Test.TestNotNull(TEXT("DT_BodyRegions"), Regions)
			|| !Test.TestNotNull(TEXT("CO_Character"), CharacterObject) || !Test.TestNotNull(TEXT("DA_ToonLook"), Look) || !Test.TestEqual(TEXT("Items"), Items.Num(), 3))
		{
			return false;
		}
		World = UWorld::CreateWorld(EWorldType::Game, false, WorldName);
		GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
		World->InitializeActorsForPlay(FURL());
		Character = World->SpawnActor<ACreatorCharacter>(FVector::ZeroVector, FRotator::ZeroRotator);
		Character->SetBody(Body, Sliders);
		Character->SetBodyRegions(Regions);
		Character->SetItemSetup(CharacterObject, Items);
		Character->SetLookSettings(Look);
		Character->DispatchBeginPlay();
		Rig = World->SpawnActor<ACreatorCameraRig>(FVector(500, 0, 100), FRotator::ZeroRotator);
		Rig->SetSubject(Character);
		Controller = World->SpawnActor<ACreatorPlayerController>();
		Controller->Possess(Rig);
		return true;
	}

	void TearDown()
	{
		if (World)
		{
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}
		World = nullptr;
		Character = nullptr;
		Rig = nullptr;
		Controller = nullptr;
	}

	/** Calls Done once the assembler has no swap pending. */
	void WhenIdle(const FDoneDelegate& Done)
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
};

#endif
