#include "AssetLicenseRules.h"

namespace AssetLicense
{
	TArray<const TCHAR*> AllKeys()
	{
		return { SourceKey, AuthorKey, SpdxKey, AttributionKey, OriginUrlKey, GeneratorKey, TermsRefKey, ApprovedShareAlikeKey };
	}

	TMap<FString, FString> ToRecord(const FAssetLicense& License)
	{
		TMap<FString, FString> Record;
		Record.Add(SourceKey, StaticEnum<EAssetSource>()->GetNameStringByValue(static_cast<int64>(License.Source)));
		Record.Add(AuthorKey, License.Author);
		Record.Add(SpdxKey, License.Spdx);
		Record.Add(AttributionKey, License.Attribution);
		Record.Add(OriginUrlKey, License.OriginUrl);
		Record.Add(GeneratorKey, License.Generator);
		Record.Add(TermsRefKey, License.TermsRef);
		Record.Add(ApprovedShareAlikeKey, License.bApprovedShareAlike ? TEXT("true") : TEXT("false"));
		return Record;
	}

	static FString Get(const TMap<FString, FString>& Record, const TCHAR* Key)
	{
		const FString* Value = Record.Find(Key);
		return Value ? Value->TrimStartAndEnd() : FString();
	}

	TArray<FString> Check(const TMap<FString, FString>& Record)
	{
		TArray<FString> Problems;
		const FString Source = Get(Record, SourceKey);
		const FString Spdx = Get(Record, SpdxKey).ToUpper();

		static const TArray<FString> Sources = { TEXT("Own"), TEXT("MakeHuman"), TEXT("OpenSource"), TEXT("AIGenerated"), TEXT("Commissioned"), TEXT("Bought") };
		if (Source.IsEmpty())
		{
			Problems.Add(TEXT("license source missing"));
			return Problems;
		}
		if (!Sources.Contains(Source))
		{
			Problems.Add(FString::Printf(TEXT("unknown license source '%s'"), *Source));
			return Problems;
		}
		if (Get(Record, AuthorKey).IsEmpty())
		{
			Problems.Add(TEXT("author missing"));
		}

		// NC / ND are never allowed, whatever the source (CLAUDE.md §11).
		if (Spdx.Contains(TEXT("-NC")) || Spdx.Contains(TEXT("-ND")))
		{
			Problems.Add(FString::Printf(TEXT("license %s is not allowed (NC/ND)"), *Spdx));
		}

		if (Source == TEXT("MakeHuman") || Source == TEXT("OpenSource"))
		{
			if (Spdx.IsEmpty())
			{
				Problems.Add(TEXT("SPDX id missing"));
			}
			if (Spdx.StartsWith(TEXT("CC-BY")) && Get(Record, AttributionKey).IsEmpty())
			{
				Problems.Add(TEXT("CC-BY needs an attribution"));
			}
			if (Spdx.StartsWith(TEXT("CC-BY-SA")) && !Get(Record, ApprovedShareAlikeKey).Equals(TEXT("true"), ESearchCase::IgnoreCase))
			{
				Problems.Add(TEXT("CC-BY-SA needs explicit approval"));
			}
		}
		else if (Source == TEXT("AIGenerated"))
		{
			if (Get(Record, GeneratorKey).IsEmpty())
			{
				Problems.Add(TEXT("AI-generated asset needs a generator"));
			}
			if (Get(Record, TermsRefKey).IsEmpty())
			{
				Problems.Add(TEXT("AI-generated asset needs a terms reference"));
			}
		}
		else if (Source == TEXT("Commissioned") || Source == TEXT("Bought"))
		{
			if (Get(Record, TermsRefKey).IsEmpty())
			{
				Problems.Add(TEXT("commissioned/bought asset needs a terms reference"));
			}
		}
		return Problems;
	}
}
