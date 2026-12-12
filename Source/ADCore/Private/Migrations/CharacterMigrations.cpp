#include "CharacterDataJson.h"
#include "Dom/JsonObject.h"

// Migrations vN -> vN+1 (spec §4.2, NFR-030). Add a step here whenever CurrentSchemaVersion is bumped, mirror it in the edge
// function, and add old/new fixtures in Schema/fixtures/migration/. Never edit or remove a shipped step: published characters
// of every version must stay loadable.
//
// Schema version 1 is the first version, so there are no shipped steps yet. The chain itself is covered by tests with test-only steps.
static void RegisterBuiltInMigrations(FCharacterMigrations& Migrations)
{
	// Migrations.AddStep(1, [](FJsonObject& Json, FString& OutError) { ...; return true; });
}

const FCharacterMigrations& FCharacterMigrations::Default()
{
	static const FCharacterMigrations Instance = []()
	{
		FCharacterMigrations M(ADCharacterData::CurrentSchemaVersion);
		RegisterBuiltInMigrations(M);
		return M;
	}();
	return Instance;
}

void FCharacterMigrations::AddStep(int32 FromVersion, FStep Step)
{
	check(FromVersion >= 0 && FromVersion < TargetVersion);
	Steps.Add(FromVersion, MoveTemp(Step));
}

bool FCharacterMigrations::Migrate(FJsonObject& Json, TArray<FCharacterDataError>& OutErrors) const
{
	double VersionNumber = 0;
	if (!Json.HasField(TEXT("schemaVersion")))
	{
		OutErrors.Add({ FName("missing_field"), TEXT("schemaVersion"), TEXT("schemaVersion is required.") });
		return false;
	}
	if (!Json.TryGetNumberField(TEXT("schemaVersion"), VersionNumber) || VersionNumber != FMath::FloorToDouble(VersionNumber))
	{
		OutErrors.Add({ FName("wrong_type"), TEXT("schemaVersion"), TEXT("schemaVersion must be an integer.") });
		return false;
	}
	int32 Version = static_cast<int32>(VersionNumber);
	if (Version > TargetVersion)
	{
		OutErrors.Add({ FName("unsupported_version"), TEXT("schemaVersion"),
			FString::Printf(TEXT("Character data version %d is newer than the supported version %d. Update the game."), Version, TargetVersion) });
		return false;
	}
	while (Version < TargetVersion)
	{
		const FStep* Step = Steps.Find(Version);
		if (!Step)
		{
			OutErrors.Add({ FName("no_migration"), TEXT("schemaVersion"),
				FString::Printf(TEXT("No migration from schema version %d."), Version) });
			return false;
		}
		FString StepError;
		if (!(*Step)(Json, StepError))
		{
			OutErrors.Add({ FName("migration_failed"), TEXT("schemaVersion"),
				FString::Printf(TEXT("Migration %d -> %d failed: %s"), Version, Version + 1, *StepError) });
			return false;
		}
		++Version;
		Json.SetNumberField(TEXT("schemaVersion"), Version);
	}
	return true;
}
