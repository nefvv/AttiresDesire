#include "CharacterDataJson.h"
#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	FString FixtureDir() { return FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Schema") / TEXT("fixtures")); }

	TArray<FString> FixtureFiles(const TCHAR* SubDir)
	{
		TArray<FString> Files;
		IFileManager::Get().FindFiles(Files, *(FixtureDir() / SubDir / TEXT("*.json")), true, false);
		Files.Sort();
		return Files;
	}

	FString ReadFixture(const FString& Relative)
	{
		FString Text;
		FFileHelper::LoadFileToString(Text, *(FixtureDir() / Relative));
		return Text;
	}

	bool HasCode(const TArray<FCharacterDataError>& Errors, const FString& Code)
	{
		return Errors.ContainsByPredicate([&](const FCharacterDataError& E) { return E.Code.ToString() == Code; });
	}

	FString ErrorText(const TArray<FCharacterDataError>& Errors)
	{
		FString S;
		for (const FCharacterDataError& E : Errors) { S += E.ToString() + TEXT("; "); }
		return S;
	}

	FCharacterData MakeValid()
	{
		FCharacterData D;
		D.CatalogVersion = TEXT("2026.12.01-1");
		D.Body.Add(TEXT("height"), 0.25f);
		D.Face.Eyes.Shape = TEXT("eyes_02");
		D.Face.Brows.Style = TEXT("brows_01");
		D.Face.Mouth.Style = TEXT("mouth_01");
		D.Hair.Style = TEXT("hair_03");
		D.Outfit.Top = { TEXT("top_hoodie_01"), { TEXT("#222222"), TEXT("#FFFFFF") } };
		D.Pose = TEXT("idle_01");
		return D;
	}

	/** Test-only migration chain 0 -> 1: version 0 never shipped; it had skin.color and "animation". */
	void AddTestV0Step(FCharacterMigrations& M)
	{
		M.AddStep(0, [](FJsonObject& Json, FString& Err)
		{
			const TSharedPtr<FJsonObject>* Skin = nullptr;
			FString Color, Animation;
			if (!Json.TryGetObjectField(TEXT("skin"), Skin) || !(*Skin)->TryGetStringField(TEXT("color"), Color)) { Err = TEXT("skin.color missing"); return false; }
			if (!Json.TryGetStringField(TEXT("animation"), Animation)) { Err = TEXT("animation missing"); return false; }
			(*Skin)->RemoveField(TEXT("color"));
			(*Skin)->SetStringField(TEXT("tone"), Color);
			Json.RemoveField(TEXT("animation"));
			Json.SetStringField(TEXT("pose"), Animation);
			return true;
		});
	}
}

BEGIN_DEFINE_SPEC(FADCharacterDataSpec, "AttiresDesire.Core.CharacterData",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
END_DEFINE_SPEC(FADCharacterDataSpec)

void FADCharacterDataSpec::Define()
{
	Describe("Round trip", [this]()
	{
		It("keeps every field through serialize and load", [this]()
		{
			FCharacterData A = MakeValid();
			A.Face.Sliders.Add(TEXT("jaw"), 0.6f);
			A.Face.Details.Add({ TEXT("freckles_01"), 0.6f });
			A.Outfit.Shoes = { TEXT("shoes_sneaker_01"), { TEXT("#FFFFFF") } };
			A.Accessories.Add({ TEXT("glasses_round_01"), { TEXT("#C9A227") } });
			A.Makeup.Lipstick = { TEXT("lip_01"), TEXT("#B0444F"), 0.7f };

			for (bool bPretty : { false, true })
			{
				FCharacterData B;
				TArray<FCharacterDataError> Errors;
				TestTrue(*FString::Printf(TEXT("loads (pretty %d): %s"), bPretty, *ErrorText(Errors)), FCharacterDataJson::Load(FCharacterDataJson::ToJsonString(A, bPretty), B, Errors));
				TestEqual(TEXT("canonical string is stable"), FCharacterDataJson::ToJsonString(B), FCharacterDataJson::ToJsonString(A));
				TestEqual(TEXT("body.height"), B.Body.FindRef(TEXT("height")), 0.25f);
				TestEqual(TEXT("face detail opacity"), B.Face.Details[0].Opacity, 0.6f);
				TestEqual(TEXT("top colors"), B.Outfit.Top.Colors.Num(), 2);
				TestFalse(TEXT("empty slot stays empty"), B.Outfit.Bottom.IsSet());
				TestTrue(TEXT("lipstick"), B.Makeup.Lipstick.IsSet() && B.Makeup.Lipstick.Opacity == 0.7f);
				TestFalse(TEXT("blush off"), B.Makeup.Blush.IsSet());
				TestEqual(TEXT("pose"), B.Pose, FString(TEXT("idle_01")));
			}
		});

		It("round-trips the five M1 body sliders (height, weight, chest, muscle, hips) with exact values", [this]()
		{
			FCharacterData A = MakeValid();
			const TMap<FString, float> Values = { { TEXT("height"), 0.f }, { TEXT("weight"), 0.25f }, { TEXT("chest"), 0.75f }, { TEXT("muscle"), 1.f }, { TEXT("hips"), 0.125f } };
			A.Body.Empty();
			for (const TPair<FString, float>& Pair : Values)
			{
				A.Body.Add(Pair.Key, Pair.Value);
			}
			FCharacterData B;
			TArray<FCharacterDataError> Errors;
			TestTrue(*ErrorText(Errors), FCharacterDataJson::Load(FCharacterDataJson::ToJsonString(A), B, Errors));
			TestEqual(TEXT("five sliders"), B.Body.Num(), 5);
			for (const TPair<FString, float>& Pair : Values)
			{
				TestEqual(*FString::Printf(TEXT("body.%s"), *Pair.Key), B.Body.FindRef(Pair.Key), Pair.Value);
			}
			TestEqual(TEXT("canonical string is stable"), FCharacterDataJson::ToJsonString(B), FCharacterDataJson::ToJsonString(A));
		});

		It("writes null for empty slots and sorts slider keys", [this]()
		{
			FCharacterData A = MakeValid();
			A.Body.Add(TEXT("weight"), 1.f);
			const FString Json = FCharacterDataJson::ToJsonString(A);
			TestTrue(TEXT("null bottom"), Json.Contains(TEXT("\"bottom\":null")));
			TestTrue(TEXT("sorted"), Json.Find(TEXT("\"height\"")) < Json.Find(TEXT("\"weight\"")));
			TestTrue(TEXT("version first"), Json.StartsWith(TEXT("{\"schemaVersion\":1,")));
		});
	});

	Describe("Validation", [this]()
	{
		It("accepts a valid character", [this]()
		{
			TArray<FCharacterDataError> Errors;
			TestTrue(*ErrorText(Errors), FCharacterDataJson::Validate(MakeValid(), Errors));
		});

		It("rejects values outside the rules, with the right code and path", [this]()
		{
			auto Expect = [this](const TCHAR* What, TFunction<void(FCharacterData&)> Break, const TCHAR* Code, const TCHAR* Path)
			{
				FCharacterData D = MakeValid();
				Break(D);
				TArray<FCharacterDataError> Errors;
				TestFalse(What, FCharacterDataJson::Validate(D, Errors));
				const bool bFound = Errors.ContainsByPredicate([&](const FCharacterDataError& E) { return E.Code == FName(Code) && E.Path == Path; });
				TestTrue(*FString::Printf(TEXT("%s -> %s at %s (got %s)"), What, Code, Path, *ErrorText(Errors)), bFound);
			};
			Expect(TEXT("slider > 1"), [](FCharacterData& D) { D.Body[TEXT("height")] = 1.5f; }, TEXT("out_of_range"), TEXT("body.height"));
			Expect(TEXT("slider NaN"), [](FCharacterData& D) { D.Body[TEXT("height")] = NAN; }, TEXT("out_of_range"), TEXT("body.height"));
			Expect(TEXT("color"), [](FCharacterData& D) { D.Skin.Tone = TEXT("red"); }, TEXT("invalid_format"), TEXT("skin.tone"));
			Expect(TEXT("item color"), [](FCharacterData& D) { D.Outfit.Top.Colors[1] = TEXT("#12345"); }, TEXT("invalid_format"), TEXT("outfit.top.colors[1]"));
			Expect(TEXT("empty id"), [](FCharacterData& D) { D.Hair.Style.Empty(); }, TEXT("invalid_format"), TEXT("hair.style"));
			Expect(TEXT("fullBody + top"), [](FCharacterData& D) { D.Outfit.FullBody = { TEXT("dress_01"), {} }; }, TEXT("conflict"), TEXT("outfit.fullBody"));
			Expect(TEXT("9 accessories"), [](FCharacterData& D) { for (int32 i = 0; i < 9; ++i) { D.Accessories.Add({ FString::Printf(TEXT("acc_%d"), i), {} }); } }, TEXT("too_many"), TEXT("accessories"));
			Expect(TEXT("duplicate accessory"), [](FCharacterData& D) { D.Accessories = { { TEXT("hat_01"), {} }, { TEXT("hat_01"), {} } }; }, TEXT("duplicate"), TEXT("accessories[1].id"));
			Expect(TEXT("newer version"), [](FCharacterData& D) { D.SchemaVersion = 99; }, TEXT("unsupported_version"), TEXT("schemaVersion"));
			Expect(TEXT("opacity"), [](FCharacterData& D) { D.Makeup.Lipstick = { TEXT("lip_01"), TEXT("#000000"), -1.f }; }, TEXT("out_of_range"), TEXT("makeup.lipstick.opacity"));
		});
	});

	Describe("Loading malformed input", [this]()
	{
		It("reports clear errors and never crashes", [this]()
		{
			const TCHAR* Bad[] = { TEXT(""), TEXT("{"), TEXT("null"), TEXT("42"), TEXT("\"x\""), TEXT("{}"), TEXT("[]"), TEXT("{\"schemaVersion\":\"1\"}"), TEXT("{\"schemaVersion\":1}") };
			for (const TCHAR* Text : Bad)
			{
				FCharacterData D;
				TArray<FCharacterDataError> Errors;
				TestFalse(Text, FCharacterDataJson::Load(Text, D, Errors));
				TestTrue(*FString::Printf(TEXT("has error for '%s'"), Text), Errors.Num() > 0 && !Errors[0].Message.IsEmpty());
			}
		});

		It("rejects oversized input before parsing", [this]()
		{
			FCharacterData D;
			TArray<FCharacterDataError> Errors;
			TestFalse(TEXT("loads"), FCharacterDataJson::Load(FString::ChrN(ADCharacterData::MaxInputBytes + 1, ' '), D, Errors));
			TestTrue(TEXT("too_large"), HasCode(Errors, TEXT("too_large")));
		});
	});

	Describe("Fixtures", [this]()
	{
		It("has fixtures", [this]()
		{
			TestTrue(TEXT("valid fixtures found"), FixtureFiles(TEXT("valid")).Num() >= 4);
			TestTrue(TEXT("invalid fixtures found"), FixtureFiles(TEXT("invalid")).Num() >= 20);
		});

		It("loads every valid fixture and round trips it", [this]()
		{
			for (const FString& File : FixtureFiles(TEXT("valid")))
			{
				FCharacterData A, B;
				TArray<FCharacterDataError> Errors;
				const bool bOk = FCharacterDataJson::Load(ReadFixture(TEXT("valid") / File), A, Errors);
				TestTrue(*FString::Printf(TEXT("valid/%s loads: %s"), *File, *ErrorText(Errors)), bOk);
				if (!bOk) { continue; }
				Errors.Reset();
				TestTrue(*FString::Printf(TEXT("valid/%s round trips"), *File), FCharacterDataJson::Load(FCharacterDataJson::ToJsonString(A), B, Errors));
				TestEqual(*FString::Printf(TEXT("valid/%s canonical stable"), *File), FCharacterDataJson::ToJsonString(B), FCharacterDataJson::ToJsonString(A));
			}
		});

		It("rejects every invalid fixture with the error code named in its file name", [this]()
		{
			for (const FString& File : FixtureFiles(TEXT("invalid")))
			{
				FString Code, Reason;
				if (!FPaths::GetBaseFilename(File).Split(TEXT("--"), &Code, &Reason)) { AddError(FString::Printf(TEXT("invalid/%s: file name must be <code>--<reason>.json"), *File)); continue; }
				FCharacterData D;
				TArray<FCharacterDataError> Errors;
				TestFalse(*FString::Printf(TEXT("invalid/%s is rejected"), *File), FCharacterDataJson::Load(ReadFixture(TEXT("invalid") / File), D, Errors));
				TestTrue(*FString::Printf(TEXT("invalid/%s reports '%s' (got %s)"), *File, *Code, *ErrorText(Errors)), HasCode(Errors, Code));
			}
		});

		It("matches character.schema.json (version, required keys)", [this]()
		{
			TSharedPtr<FJsonObject> Schema;
			TestTrue(TEXT("schema parses"), FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(ReadFixture(TEXT("../character.schema.json"))), Schema) && Schema.IsValid());
			if (!Schema.IsValid()) { return; }
			double Const = 0;
			TestTrue(TEXT("schemaVersion const"), Schema->GetObjectField(TEXT("properties"))->GetObjectField(TEXT("schemaVersion"))->TryGetNumberField(TEXT("const"), Const) && static_cast<int32>(Const) == ADCharacterData::CurrentSchemaVersion);

			TSet<FString> Required;
			for (const TSharedPtr<FJsonValue>& V : Schema->GetArrayField(TEXT("required"))) { Required.Add(V->AsString()); }
			TSharedPtr<FJsonObject> Example;
			FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(ReadFixture(TEXT("valid/spec-example.json"))), Example);
			TSet<FString> Actual;
			for (const auto& Pair : Example->Values) { Actual.Add(FString(Pair.Key)); }
			TestTrue(TEXT("required keys == keys of the spec example"), Required.Num() == Actual.Num() && Required.Includes(Actual));
		});
	});

	Describe("Migrations", [this]()
	{
		It("has no shipped steps yet and the default chain reaches the current version", [this]()
		{
			TestEqual(TEXT("default target"), FCharacterMigrations::Default().GetTargetVersion(), ADCharacterData::CurrentSchemaVersion);
		});

		It("migrates the old-version fixture through a test-only 0 -> 1 step", [this]()
		{
			FCharacterMigrations M(1);
			AddTestV0Step(M);
			FCharacterData Migrated, Expected;
			TArray<FCharacterDataError> Errors;
			TestTrue(*ErrorText(Errors), FCharacterDataJson::Load(ReadFixture(TEXT("migration/test-v0-input.json")), Migrated, Errors, M));
			TestTrue(*ErrorText(Errors), FCharacterDataJson::Load(ReadFixture(TEXT("migration/test-v0-expected-v1.json")), Expected, Errors));
			TestEqual(TEXT("migrated == expected"), FCharacterDataJson::ToJsonString(Migrated), FCharacterDataJson::ToJsonString(Expected));
			TestEqual(TEXT("version"), Migrated.SchemaVersion, 1);
		});

		It("chains steps in order up to the target", [this]()
		{
			FCharacterMigrations M(3);
			for (int32 From = 0; From < 3; ++From)
			{
				M.AddStep(From, [From](FJsonObject& Json, FString&)
				{
					FString Trail;
					Json.TryGetStringField(TEXT("trail"), Trail);
					Json.SetStringField(TEXT("trail"), Trail + FString::FromInt(From));
					return true;
				});
			}
			for (int32 Start = 0; Start <= 3; ++Start)
			{
				FJsonObject Json;
				Json.SetNumberField(TEXT("schemaVersion"), Start);
				TArray<FCharacterDataError> Errors;
				TestTrue(TEXT("migrates"), M.Migrate(Json, Errors));
				TestEqual(TEXT("reaches target"), static_cast<int32>(Json.GetNumberField(TEXT("schemaVersion"))), 3);
				FString Trail;
				Json.TryGetStringField(TEXT("trail"), Trail);
				const TCHAR* Expected[] = { TEXT("012"), TEXT("12"), TEXT("2"), TEXT("") };
				TestEqual(*FString::Printf(TEXT("steps run from v%d"), Start), Trail, FString(Expected[Start]));
			}
		});

		It("fails on gaps, failing steps and newer versions", [this]()
		{
			FCharacterMigrations M(3);
			M.AddStep(0, [](FJsonObject&, FString&) { return true; });
			M.AddStep(2, [](FJsonObject&, FString& Err) { Err = TEXT("boom"); return false; });

			auto Run = [&](int32 Version, const TCHAR* ExpectedCode)
			{
				FJsonObject Json;
				Json.SetNumberField(TEXT("schemaVersion"), Version);
				TArray<FCharacterDataError> Errors;
				TestFalse(*FString::Printf(TEXT("v%d fails"), Version), M.Migrate(Json, Errors));
				TestTrue(*FString::Printf(TEXT("v%d -> %s (got %s)"), Version, ExpectedCode, *ErrorText(Errors)), HasCode(Errors, ExpectedCode));
			};
			Run(0, TEXT("no_migration"));       // 0 -> 1 ok, then no step for 1
			Run(1, TEXT("no_migration"));
			Run(2, TEXT("migration_failed"));
			Run(4, TEXT("unsupported_version")); // never down-migrate
		});
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
