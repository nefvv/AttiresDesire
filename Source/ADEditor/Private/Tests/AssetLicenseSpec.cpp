#include "AssetLicenseRules.h"
#include "AssetLicenseValidator.h"
#include "Engine/SkeletalMesh.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

BEGIN_DEFINE_SPEC(FAssetLicenseSpec, "AttiresDesire.Editor.AssetLicense",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

	TMap<FString, FString> Record(std::initializer_list<TPair<FString, FString>> Pairs) const
	{
		TMap<FString, FString> Out;
		for (const TPair<FString, FString>& Pair : Pairs)
		{
			Out.Add(Pair.Key, Pair.Value);
		}
		return Out;
	}
END_DEFINE_SPEC(FAssetLicenseSpec)

void FAssetLicenseSpec::Define()
{
	using namespace AssetLicense;

	It("accepts a complete MakeHuman CC0 record", [this]()
	{
		TestTrue(TEXT("valid"), Check(Record({ { SourceKey, TEXT("MakeHuman") }, { AuthorKey, TEXT("MakeHuman team") }, { SpdxKey, TEXT("CC0-1.0") } })).IsEmpty());
	});

	It("rejects missing source and unknown sources", [this]()
	{
		TestEqual(TEXT("empty"), Check({}).Num(), 1);
		TestEqual(TEXT("unknown"), Check(Record({ { SourceKey, TEXT("Ripped") }, { AuthorKey, TEXT("x") } })).Num(), 1);
	});

	It("rejects NC and ND licenses", [this]()
	{
		TestFalse(TEXT("NC"), Check(Record({ { SourceKey, TEXT("OpenSource") }, { AuthorKey, TEXT("x") }, { SpdxKey, TEXT("CC-BY-NC-4.0") }, { AttributionKey, TEXT("x") } })).IsEmpty());
		TestFalse(TEXT("ND"), Check(Record({ { SourceKey, TEXT("OpenSource") }, { AuthorKey, TEXT("x") }, { SpdxKey, TEXT("CC-BY-ND-4.0") }, { AttributionKey, TEXT("x") } })).IsEmpty());
	});

	It("requires attribution for CC-BY and approval for CC-BY-SA", [this]()
	{
		TestFalse(TEXT("CC-BY without attribution"), Check(Record({ { SourceKey, TEXT("OpenSource") }, { AuthorKey, TEXT("x") }, { SpdxKey, TEXT("CC-BY-4.0") } })).IsEmpty());
		TestTrue(TEXT("CC-BY with attribution"), Check(Record({ { SourceKey, TEXT("OpenSource") }, { AuthorKey, TEXT("x") }, { SpdxKey, TEXT("CC-BY-4.0") }, { AttributionKey, TEXT("by x") } })).IsEmpty());
		TestFalse(TEXT("CC-BY-SA unapproved"), Check(Record({ { SourceKey, TEXT("OpenSource") }, { AuthorKey, TEXT("x") }, { SpdxKey, TEXT("CC-BY-SA-4.0") }, { AttributionKey, TEXT("by x") } })).IsEmpty());
		TestTrue(TEXT("CC-BY-SA approved"), Check(Record({ { SourceKey, TEXT("OpenSource") }, { AuthorKey, TEXT("x") }, { SpdxKey, TEXT("CC-BY-SA-4.0") }, { AttributionKey, TEXT("by x") }, { ApprovedShareAlikeKey, TEXT("true") } })).IsEmpty());
	});

	It("requires generator and terms for AI-generated, terms for commissioned", [this]()
	{
		TestEqual(TEXT("AI without generator/terms"), Check(Record({ { SourceKey, TEXT("AIGenerated") }, { AuthorKey, TEXT("x") } })).Num(), 2);
		TestTrue(TEXT("AI complete"), Check(Record({ { SourceKey, TEXT("AIGenerated") }, { AuthorKey, TEXT("x") }, { GeneratorKey, TEXT("Meshy 6") }, { TermsRefKey, TEXT("ArtSource/licenses/meshy.md") } })).IsEmpty());
		TestEqual(TEXT("Commissioned without terms"), Check(Record({ { SourceKey, TEXT("Commissioned") }, { AuthorKey, TEXT("x") } })).Num(), 1);
	});

	It("finds a complete record on SK_BodyA", [this]()
	{
		const USkeletalMesh* Body = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/AttiresDesire/Characters/Base/BodyA/SK_BodyA.SK_BodyA"));
		if (!TestNotNull(TEXT("SK_BodyA"), Body))
		{
			return;
		}
		const TMap<FString, FString> Found = UAssetLicenseValidator::ReadRecord(Body);
		TestEqual(TEXT("Source"), Found.FindRef(SourceKey), FString(TEXT("MakeHuman")));
		TestEqual(TEXT("SPDX"), Found.FindRef(SpdxKey), FString(TEXT("CC0-1.0")));
		const TArray<FString> Problems = Check(Found);
		TestTrue(FString::Printf(TEXT("complete (%s)"), *FString::Join(Problems, TEXT("; "))), Problems.IsEmpty());
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
