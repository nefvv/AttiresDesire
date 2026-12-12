#pragma once

#include "CoreMinimal.h"
#include "CharacterData.h"

class FJsonObject;

/** One problem found while loading or validating CharacterData. Code is a stable machine-readable token (also used by the server and the fixtures). */
struct ADCORE_API FCharacterDataError
{
	/**
	 * malformed_json, too_large, missing_field, unknown_field, wrong_type, out_of_range, invalid_format,
	 * too_many, duplicate, conflict, unsupported_version (newer than this build, never down-migrated),
	 * no_migration (version older than any step covers), migration_failed
	 */
	FName Code;
	/** JSON path, e.g. "outfit.top.colors[1]". Empty for the document. */
	FString Path;
	FString Message;

	FString ToString() const;
};

/** Versioned step migrations vN -> vN+1 applied on the raw JSON, chained up to a target version (spec §4.2, NFR-030). */
class ADCORE_API FCharacterMigrations
{
public:
	/** A step edits the JSON of version N in place so that it is valid for N+1. It must not set schemaVersion; the framework does. */
	using FStep = TFunction<bool(FJsonObject& Json, FString& OutError)>;

	explicit FCharacterMigrations(int32 InTargetVersion = ADCharacterData::CurrentSchemaVersion) : TargetVersion(InTargetVersion) {}

	/** Registers the step FromVersion -> FromVersion + 1. Replaces an existing step. */
	void AddStep(int32 FromVersion, FStep Step);
	int32 GetTargetVersion() const { return TargetVersion; }
	bool HasStep(int32 FromVersion) const { return Steps.Contains(FromVersion); }

	/** Runs the chain from the document's schemaVersion to the target. Fails for versions above the target (unsupported_version) and for gaps in the chain (no_migration). */
	bool Migrate(FJsonObject& Json, TArray<FCharacterDataError>& OutErrors) const;

	/** The steps shipped with the game (Private/Migrations/), target = ADCharacterData::CurrentSchemaVersion. */
	static const FCharacterMigrations& Default();

private:
	int32 TargetVersion;
	TMap<int32, FStep> Steps;
};

/**
 * JSON <-> FCharacterData. Load = size check -> parse -> migrate -> strict deserialize -> validate (spec §4.2).
 * The same rules run server-side in M2 (the client is untrusted, spec §9.8); keep both in sync via Schema/fixtures/.
 */
class ADCORE_API FCharacterDataJson
{
public:
	/** Full load path for files, drafts, imports and downloaded data. On failure Out is unspecified and Errors is not empty. */
	static bool Load(const FString& JsonText, FCharacterData& Out, TArray<FCharacterDataError>& OutErrors,
		const FCharacterMigrations& Migrations = FCharacterMigrations::Default());

	/** Strict structural deserialize of a document that is already at the current schema version (unknown fields, wrong types and missing fields are errors). Does not validate ranges or formats. */
	static bool FromJsonObject(const FJsonObject& Json, FCharacterData& Out, TArray<FCharacterDataError>& OutErrors);

	/** Canonical form: fixed key order, sorted slider keys, condensed. This is what is stored, hashed and size-limited. */
	static FString ToJsonString(const FCharacterData& Data, bool bPretty = false);

	/** Ranges, formats, counts, cross-field rules and size (spec §4.1). Everything that needs the catalog is out of scope here. */
	static bool Validate(const FCharacterData& Data, TArray<FCharacterDataError>& OutErrors);

	static bool IsValidColor(const FString& Color);
	static bool IsValidId(const FString& Id);
};
