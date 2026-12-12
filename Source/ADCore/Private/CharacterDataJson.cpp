#include "CharacterDataJson.h"
#include "ADCoreLog.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Policies/CondensedJsonPrintPolicy.h"
#include "Policies/PrettyJsonPrintPolicy.h"

using namespace ADCharacterData;

FString FCharacterDataError::ToString() const
{
	return Path.IsEmpty() ? FString::Printf(TEXT("[%s] %s"), *Code.ToString(), *Message)
		: FString::Printf(TEXT("[%s] %s: %s"), *Code.ToString(), *Path, *Message);
}

// ---------------------------------------------------------------------------------------------------------------------
// Format checks
// ---------------------------------------------------------------------------------------------------------------------

namespace
{
	bool IsLower(TCHAR C) { return C >= 'a' && C <= 'z'; }
	bool IsUpper(TCHAR C) { return C >= 'A' && C <= 'Z'; }
	bool IsDigit(TCHAR C) { return C >= '0' && C <= '9'; }

	/** ^[a-z][a-z0-9_]{0,63}$ */
	bool IdOk(const FString& S)
	{
		if (S.Len() < 1 || S.Len() > MaxIdLength || !IsLower(S[0])) { return false; }
		for (TCHAR C : S) { if (!(IsLower(C) || IsDigit(C) || C == '_')) { return false; } }
		return true;
	}

	/** ^[a-z][A-Za-z0-9]{0,31}$ (camelCase slider names) */
	bool SliderNameOk(const FString& S)
	{
		if (S.Len() < 1 || S.Len() > MaxSliderNameLength || !IsLower(S[0])) { return false; }
		for (TCHAR C : S) { if (!(IsLower(C) || IsUpper(C) || IsDigit(C))) { return false; } }
		return true;
	}

	/** ^[0-9A-Za-z._-]{1,32}$ */
	bool CatalogVersionOk(const FString& S)
	{
		if (S.Len() < 1 || S.Len() > MaxCatalogVersionLength) { return false; }
		for (TCHAR C : S) { if (!(IsLower(C) || IsUpper(C) || IsDigit(C) || C == '.' || C == '_' || C == '-')) { return false; } }
		return true;
	}

	TArray<FString> SortedKeys(const TMap<FString, float>& Map)
	{
		TArray<FString> Keys;
		Map.GetKeys(Keys);
		Keys.Sort();
		return Keys;
	}
}

bool FCharacterDataJson::IsValidColor(const FString& Color)
{
	if (Color.Len() != 7 || Color[0] != '#') { return false; }
	for (int32 i = 1; i < 7; ++i)
	{
		const TCHAR C = Color[i];
		if (!(IsDigit(C) || (C >= 'A' && C <= 'F'))) { return false; }
	}
	return true;
}

bool FCharacterDataJson::IsValidId(const FString& Id) { return IdOk(Id); }

// ---------------------------------------------------------------------------------------------------------------------
// Serialization (canonical: fixed key order, sorted slider keys)
// ---------------------------------------------------------------------------------------------------------------------

namespace
{
	template <class PrintPolicy>
	struct TCharacterWriter
	{
		TSharedRef<TJsonWriter<TCHAR, PrintPolicy>> W;

		explicit TCharacterWriter(FString& Out) : W(TJsonWriterFactory<TCHAR, PrintPolicy>::Create(&Out)) {}

		void Number(const TCHAR* Key, float V) { W->WriteRawJSONValue(Key, FString::SanitizeFloat(V)); }

		void Map(const TCHAR* Key, const TMap<FString, float>& M)
		{
			W->WriteObjectStart(Key);
			for (const FString& K : SortedKeys(M)) { Number(*K, M[K]); }
			W->WriteObjectEnd();
		}

		void Strings(const TCHAR* Key, const TArray<FString>& A)
		{
			W->WriteArrayStart(Key);
			for (const FString& S : A) { W->WriteValue(S); }
			W->WriteArrayEnd();
		}

		void Item(const TCHAR* Key, const FCharacterItem& I)
		{
			if (!I.IsSet()) { W->WriteNull(Key); return; }
			W->WriteObjectStart(Key);
			W->WriteValue(TEXT("id"), I.Id);
			Strings(TEXT("colors"), I.Colors);
			W->WriteObjectEnd();
		}

		void Layer(const TCHAR* Key, const FCharacterMakeupLayer& L)
		{
			if (!L.IsSet()) { W->WriteNull(Key); return; }
			W->WriteObjectStart(Key);
			W->WriteValue(TEXT("style"), L.Style);
			W->WriteValue(TEXT("color"), L.Color);
			Number(TEXT("opacity"), L.Opacity);
			W->WriteObjectEnd();
		}

		void Write(const FCharacterData& D)
		{
			W->WriteObjectStart();
			W->WriteValue(TEXT("schemaVersion"), D.SchemaVersion);
			W->WriteValue(TEXT("catalogVersion"), D.CatalogVersion);
			W->WriteValue(TEXT("base"), D.Base);
			Map(TEXT("body"), D.Body);

			W->WriteObjectStart(TEXT("skin"));
			W->WriteValue(TEXT("tone"), D.Skin.Tone);
			W->WriteObjectEnd();

			W->WriteObjectStart(TEXT("face"));
			W->WriteObjectStart(TEXT("eyes"));
			W->WriteValue(TEXT("shape"), D.Face.Eyes.Shape);
			W->WriteValue(TEXT("irisLeft"), D.Face.Eyes.IrisLeft);
			W->WriteValue(TEXT("irisRight"), D.Face.Eyes.IrisRight);
			W->WriteObjectEnd();
			W->WriteObjectStart(TEXT("brows"));
			W->WriteValue(TEXT("style"), D.Face.Brows.Style);
			W->WriteValue(TEXT("color"), D.Face.Brows.Color);
			W->WriteObjectEnd();
			W->WriteObjectStart(TEXT("mouth"));
			W->WriteValue(TEXT("style"), D.Face.Mouth.Style);
			W->WriteObjectEnd();
			Map(TEXT("sliders"), D.Face.Sliders);
			W->WriteArrayStart(TEXT("details"));
			for (const FCharacterFaceDetail& Detail : D.Face.Details)
			{
				W->WriteObjectStart();
				W->WriteValue(TEXT("id"), Detail.Id);
				Number(TEXT("opacity"), Detail.Opacity);
				W->WriteObjectEnd();
			}
			W->WriteArrayEnd();
			W->WriteObjectEnd();

			W->WriteObjectStart(TEXT("hair"));
			W->WriteValue(TEXT("style"), D.Hair.Style);
			W->WriteValue(TEXT("color"), D.Hair.Color);
			W->WriteValue(TEXT("highlight"), D.Hair.Highlight);
			W->WriteObjectEnd();

			W->WriteObjectStart(TEXT("outfit"));
			Item(TEXT("top"), D.Outfit.Top);
			Item(TEXT("bottom"), D.Outfit.Bottom);
			Item(TEXT("fullBody"), D.Outfit.FullBody);
			Item(TEXT("outerwear"), D.Outfit.Outerwear);
			Item(TEXT("legwear"), D.Outfit.Legwear);
			Item(TEXT("shoes"), D.Outfit.Shoes);
			W->WriteObjectEnd();

			W->WriteArrayStart(TEXT("accessories"));
			for (const FCharacterItem& A : D.Accessories)
			{
				W->WriteObjectStart();
				W->WriteValue(TEXT("id"), A.Id);
				Strings(TEXT("colors"), A.Colors);
				W->WriteObjectEnd();
			}
			W->WriteArrayEnd();

			W->WriteObjectStart(TEXT("makeup"));
			Layer(TEXT("lipstick"), D.Makeup.Lipstick);
			Layer(TEXT("blush"), D.Makeup.Blush);
			Layer(TEXT("eyeshadow"), D.Makeup.Eyeshadow);
			Layer(TEXT("eyeliner"), D.Makeup.Eyeliner);
			W->WriteObjectEnd();

			W->WriteValue(TEXT("pose"), D.Pose);
			W->WriteObjectEnd();
			W->Close();
		}
	};
}

FString FCharacterDataJson::ToJsonString(const FCharacterData& Data, bool bPretty)
{
	FString Out;
	if (bPretty)
	{
		TCharacterWriter<TPrettyJsonPrintPolicy<TCHAR>> Writer(Out);
		Writer.Write(Data);
	}
	else
	{
		TCharacterWriter<TCondensedJsonPrintPolicy<TCHAR>> Writer(Out);
		Writer.Write(Data);
	}
	return Out;
}

// ---------------------------------------------------------------------------------------------------------------------
// Deserialization (strict)
// ---------------------------------------------------------------------------------------------------------------------

namespace
{
	FString Join(const FString& Parent, const TCHAR* Key) { return Parent.IsEmpty() ? FString(Key) : FString::Printf(TEXT("%s.%s"), *Parent, Key); }
	FString JoinKey(const FString& Parent, const FString& Key) { return Join(Parent, *Key); }
	FString JoinIndex(const FString& Parent, int32 Index) { return FString::Printf(TEXT("%s[%d]"), *Parent, Index); }

	struct FReader
	{
		TArray<FCharacterDataError>& Errors;

		void Err(const TCHAR* Code, const FString& Path, const FString& Message) { Errors.Add({ FName(Code), Path, Message }); }

		void NoUnknown(const FJsonObject& Obj, const FString& Path, std::initializer_list<const TCHAR*> Allowed)
		{
			for (const auto& Pair : Obj.Values)
			{
				bool bKnown = false;
				for (const TCHAR* A : Allowed) { if (Pair.Key == A) { bKnown = true; break; } }
				if (!bKnown) { Err(TEXT("unknown_field"), JoinKey(Path, FString(Pair.Key)), TEXT("Unknown field.")); }
			}
		}

		/** Required field value (any type), or null with a missing_field error. */
		const TSharedPtr<FJsonValue>* Field(const FJsonObject& Obj, const FString& Path, const TCHAR* Key)
		{
			const TSharedPtr<FJsonValue>* V = Obj.Values.Find(Key);
			if (!V || !V->IsValid()) { Err(TEXT("missing_field"), Join(Path, Key), TEXT("Required field is missing.")); return nullptr; }
			return V;
		}

		bool Str(const FJsonObject& Obj, const FString& Path, const TCHAR* Key, FString& Out)
		{
			const TSharedPtr<FJsonValue>* V = Field(Obj, Path, Key);
			if (!V) { return false; }
			if ((*V)->Type != EJson::String) { Err(TEXT("wrong_type"), Join(Path, Key), TEXT("Expected a string.")); return false; }
			Out = (*V)->AsString();
			return true;
		}

		bool Num(const FJsonObject& Obj, const FString& Path, const TCHAR* Key, float& Out)
		{
			const TSharedPtr<FJsonValue>* V = Field(Obj, Path, Key);
			if (!V) { return false; }
			if ((*V)->Type != EJson::Number) { Err(TEXT("wrong_type"), Join(Path, Key), TEXT("Expected a number.")); return false; }
			Out = static_cast<float>((*V)->AsNumber());
			return true;
		}

		const FJsonObject* Obj(const FJsonObject& Parent, const FString& Path, const TCHAR* Key)
		{
			const TSharedPtr<FJsonValue>* V = Field(Parent, Path, Key);
			if (!V) { return nullptr; }
			if ((*V)->Type != EJson::Object) { Err(TEXT("wrong_type"), Join(Path, Key), TEXT("Expected an object.")); return nullptr; }
			return (*V)->AsObject().Get();
		}

		/** Object or null. Returns false on error; bOutNull tells null from object. */
		bool ObjOrNull(const FJsonObject& Parent, const FString& Path, const TCHAR* Key, const FJsonObject*& OutObj)
		{
			OutObj = nullptr;
			const TSharedPtr<FJsonValue>* V = Field(Parent, Path, Key);
			if (!V) { return false; }
			if ((*V)->Type == EJson::Null) { return true; }
			if ((*V)->Type != EJson::Object) { Err(TEXT("wrong_type"), Join(Path, Key), TEXT("Expected an object or null.")); return false; }
			OutObj = (*V)->AsObject().Get();
			return true;
		}

		const TArray<TSharedPtr<FJsonValue>>* Arr(const FJsonObject& Parent, const FString& Path, const TCHAR* Key)
		{
			const TSharedPtr<FJsonValue>* V = Field(Parent, Path, Key);
			if (!V) { return nullptr; }
			if ((*V)->Type != EJson::Array) { Err(TEXT("wrong_type"), Join(Path, Key), TEXT("Expected an array.")); return nullptr; }
			return &(*V)->AsArray();
		}

		void StrArray(const FJsonObject& Parent, const FString& Path, const TCHAR* Key, TArray<FString>& Out)
		{
			const TArray<TSharedPtr<FJsonValue>>* A = Arr(Parent, Path, Key);
			if (!A) { return; }
			for (int32 i = 0; i < A->Num(); ++i)
			{
				if (!(*A)[i].IsValid() || (*A)[i]->Type != EJson::String)
				{
					Err(TEXT("wrong_type"), JoinIndex(Join(Path, Key), i), TEXT("Expected a string."));
					continue;
				}
				Out.Add((*A)[i]->AsString());
			}
		}

		void NumMap(const FJsonObject& Parent, const FString& Path, const TCHAR* Key, TMap<FString, float>& Out)
		{
			const FJsonObject* O = Obj(Parent, Path, Key);
			if (!O) { return; }
			const FString MapPath = Join(Path, Key);
			for (const auto& Pair : O->Values)
			{
				if (!Pair.Value.IsValid() || Pair.Value->Type != EJson::Number)
				{
					Err(TEXT("wrong_type"), JoinKey(MapPath, FString(Pair.Key)), TEXT("Expected a number."));
					continue;
				}
				Out.Add(FString(Pair.Key), static_cast<float>(Pair.Value->AsNumber()));
			}
		}

		void ReadItem(const FJsonObject& Item, const FString& Path, FCharacterItem& Out)
		{
			NoUnknown(Item, Path, { TEXT("id"), TEXT("colors") });
			Str(Item, Path, TEXT("id"), Out.Id);
			StrArray(Item, Path, TEXT("colors"), Out.Colors);
		}

		void NullableItem(const FJsonObject& Parent, const FString& Path, const TCHAR* Key, FCharacterItem& Out)
		{
			const FJsonObject* O = nullptr;
			if (ObjOrNull(Parent, Path, Key, O) && O) { ReadItem(*O, Join(Path, Key), Out); }
		}

		void NullableLayer(const FJsonObject& Parent, const FString& Path, const TCHAR* Key, FCharacterMakeupLayer& Out)
		{
			const FJsonObject* O = nullptr;
			if (!ObjOrNull(Parent, Path, Key, O) || !O) { return; }
			const FString P = Join(Path, Key);
			NoUnknown(*O, P, { TEXT("style"), TEXT("color"), TEXT("opacity") });
			Str(*O, P, TEXT("style"), Out.Style);
			Str(*O, P, TEXT("color"), Out.Color);
			Num(*O, P, TEXT("opacity"), Out.Opacity);
		}
	};
}

bool FCharacterDataJson::FromJsonObject(const FJsonObject& Json, FCharacterData& Out, TArray<FCharacterDataError>& OutErrors)
{
	const int32 ErrorsBefore = OutErrors.Num();
	FReader R{ OutErrors };
	Out = FCharacterData();
	Out.Skin = FCharacterSkin();

	const FString Root;
	R.NoUnknown(Json, Root, { TEXT("schemaVersion"), TEXT("catalogVersion"), TEXT("base"), TEXT("body"), TEXT("skin"), TEXT("face"),
		TEXT("hair"), TEXT("outfit"), TEXT("accessories"), TEXT("makeup"), TEXT("pose") });

	float Version = 0;
	if (R.Num(Json, Root, TEXT("schemaVersion"), Version))
	{
		if (Version != FMath::FloorToFloat(Version)) { R.Err(TEXT("wrong_type"), TEXT("schemaVersion"), TEXT("Expected an integer.")); }
		Out.SchemaVersion = static_cast<int32>(Version);
	}
	R.Str(Json, Root, TEXT("catalogVersion"), Out.CatalogVersion);
	R.Str(Json, Root, TEXT("base"), Out.Base);
	R.NumMap(Json, Root, TEXT("body"), Out.Body);

	if (const FJsonObject* Skin = R.Obj(Json, Root, TEXT("skin")))
	{
		R.NoUnknown(*Skin, TEXT("skin"), { TEXT("tone") });
		R.Str(*Skin, TEXT("skin"), TEXT("tone"), Out.Skin.Tone);
	}

	if (const FJsonObject* Face = R.Obj(Json, Root, TEXT("face")))
	{
		const FString F = TEXT("face");
		R.NoUnknown(*Face, F, { TEXT("eyes"), TEXT("brows"), TEXT("mouth"), TEXT("sliders"), TEXT("details") });
		if (const FJsonObject* Eyes = R.Obj(*Face, F, TEXT("eyes")))
		{
			R.NoUnknown(*Eyes, TEXT("face.eyes"), { TEXT("shape"), TEXT("irisLeft"), TEXT("irisRight") });
			R.Str(*Eyes, TEXT("face.eyes"), TEXT("shape"), Out.Face.Eyes.Shape);
			R.Str(*Eyes, TEXT("face.eyes"), TEXT("irisLeft"), Out.Face.Eyes.IrisLeft);
			R.Str(*Eyes, TEXT("face.eyes"), TEXT("irisRight"), Out.Face.Eyes.IrisRight);
		}
		if (const FJsonObject* Brows = R.Obj(*Face, F, TEXT("brows")))
		{
			R.NoUnknown(*Brows, TEXT("face.brows"), { TEXT("style"), TEXT("color") });
			R.Str(*Brows, TEXT("face.brows"), TEXT("style"), Out.Face.Brows.Style);
			R.Str(*Brows, TEXT("face.brows"), TEXT("color"), Out.Face.Brows.Color);
		}
		if (const FJsonObject* Mouth = R.Obj(*Face, F, TEXT("mouth")))
		{
			R.NoUnknown(*Mouth, TEXT("face.mouth"), { TEXT("style") });
			R.Str(*Mouth, TEXT("face.mouth"), TEXT("style"), Out.Face.Mouth.Style);
		}
		R.NumMap(*Face, F, TEXT("sliders"), Out.Face.Sliders);
		if (const TArray<TSharedPtr<FJsonValue>>* Details = R.Arr(*Face, F, TEXT("details")))
		{
			for (int32 i = 0; i < Details->Num(); ++i)
			{
				const FString P = JoinIndex(TEXT("face.details"), i);
				if (!(*Details)[i].IsValid() || (*Details)[i]->Type != EJson::Object) { R.Err(TEXT("wrong_type"), P, TEXT("Expected an object.")); continue; }
				const FJsonObject& D = *(*Details)[i]->AsObject();
				R.NoUnknown(D, P, { TEXT("id"), TEXT("opacity") });
				FCharacterFaceDetail& Detail = Out.Face.Details.AddDefaulted_GetRef();
				R.Str(D, P, TEXT("id"), Detail.Id);
				R.Num(D, P, TEXT("opacity"), Detail.Opacity);
			}
		}
	}

	if (const FJsonObject* Hair = R.Obj(Json, Root, TEXT("hair")))
	{
		R.NoUnknown(*Hair, TEXT("hair"), { TEXT("style"), TEXT("color"), TEXT("highlight") });
		R.Str(*Hair, TEXT("hair"), TEXT("style"), Out.Hair.Style);
		R.Str(*Hair, TEXT("hair"), TEXT("color"), Out.Hair.Color);
		R.Str(*Hair, TEXT("hair"), TEXT("highlight"), Out.Hair.Highlight);
	}

	if (const FJsonObject* Outfit = R.Obj(Json, Root, TEXT("outfit")))
	{
		const FString O = TEXT("outfit");
		R.NoUnknown(*Outfit, O, { TEXT("top"), TEXT("bottom"), TEXT("fullBody"), TEXT("outerwear"), TEXT("legwear"), TEXT("shoes") });
		R.NullableItem(*Outfit, O, TEXT("top"), Out.Outfit.Top);
		R.NullableItem(*Outfit, O, TEXT("bottom"), Out.Outfit.Bottom);
		R.NullableItem(*Outfit, O, TEXT("fullBody"), Out.Outfit.FullBody);
		R.NullableItem(*Outfit, O, TEXT("outerwear"), Out.Outfit.Outerwear);
		R.NullableItem(*Outfit, O, TEXT("legwear"), Out.Outfit.Legwear);
		R.NullableItem(*Outfit, O, TEXT("shoes"), Out.Outfit.Shoes);
	}

	if (const TArray<TSharedPtr<FJsonValue>>* Accessories = R.Arr(Json, Root, TEXT("accessories")))
	{
		for (int32 i = 0; i < Accessories->Num(); ++i)
		{
			const FString P = JoinIndex(TEXT("accessories"), i);
			if (!(*Accessories)[i].IsValid() || (*Accessories)[i]->Type != EJson::Object) { R.Err(TEXT("wrong_type"), P, TEXT("Expected an object.")); continue; }
			R.ReadItem(*(*Accessories)[i]->AsObject(), P, Out.Accessories.AddDefaulted_GetRef());
		}
	}

	if (const FJsonObject* Makeup = R.Obj(Json, Root, TEXT("makeup")))
	{
		R.NoUnknown(*Makeup, TEXT("makeup"), { TEXT("lipstick"), TEXT("blush"), TEXT("eyeshadow"), TEXT("eyeliner") });
		R.NullableLayer(*Makeup, TEXT("makeup"), TEXT("lipstick"), Out.Makeup.Lipstick);
		R.NullableLayer(*Makeup, TEXT("makeup"), TEXT("blush"), Out.Makeup.Blush);
		R.NullableLayer(*Makeup, TEXT("makeup"), TEXT("eyeshadow"), Out.Makeup.Eyeshadow);
		R.NullableLayer(*Makeup, TEXT("makeup"), TEXT("eyeliner"), Out.Makeup.Eyeliner);
	}

	R.Str(Json, Root, TEXT("pose"), Out.Pose);
	return OutErrors.Num() == ErrorsBefore;
}

// ---------------------------------------------------------------------------------------------------------------------
// Validation (spec §4.1, catalog-independent part)
// ---------------------------------------------------------------------------------------------------------------------

namespace
{
	struct FValidator
	{
		TArray<FCharacterDataError>& Errors;

		void Err(const TCHAR* Code, const FString& Path, const FString& Message) { Errors.Add({ FName(Code), Path, Message }); }

		void Id(const FString& Path, const FString& V)
		{
			if (!IdOk(V)) { Err(TEXT("invalid_format"), Path, FString::Printf(TEXT("Expected an id (lower case letters, digits, '_', starts with a letter, max %d chars)."), MaxIdLength)); }
		}

		void Color(const FString& Path, const FString& V)
		{
			if (!FCharacterDataJson::IsValidColor(V)) { Err(TEXT("invalid_format"), Path, TEXT("Expected a color like #RRGGBB (upper case hex).")); }
		}

		void Unit(const FString& Path, float V)
		{
			if (!(V >= 0.f && V <= 1.f)) { Err(TEXT("out_of_range"), Path, FString::Printf(TEXT("%s is outside 0..1."), *FString::SanitizeFloat(V))); }
		}

		void Sliders(const FString& Path, const TMap<FString, float>& M, int32 Max)
		{
			if (M.Num() > Max) { Err(TEXT("too_many"), Path, FString::Printf(TEXT("At most %d sliders."), Max)); }
			for (const FString& K : SortedKeys(M))
			{
				if (!SliderNameOk(K)) { Err(TEXT("invalid_format"), JoinKey(Path, K), TEXT("Invalid slider name (camelCase letters and digits, starts lower case, max 32 chars).")); }
				Unit(JoinKey(Path, K), M[K]);
			}
		}

		void Item(const FString& Path, const FCharacterItem& I)
		{
			Id(Join(Path, TEXT("id")), I.Id);
			if (I.Colors.Num() > MaxColorsPerItem) { Err(TEXT("too_many"), Join(Path, TEXT("colors")), FString::Printf(TEXT("At most %d colors."), MaxColorsPerItem)); }
			for (int32 i = 0; i < I.Colors.Num(); ++i) { Color(JoinIndex(Join(Path, TEXT("colors")), i), I.Colors[i]); }
		}

		void OptionalItem(const FString& Path, const FCharacterItem& I)
		{
			if (I.IsSet()) { Item(Path, I); }
			else if (I.Colors.Num() > 0) { Err(TEXT("conflict"), Path, TEXT("An empty slot cannot have colors.")); }
		}

		void Layer(const FString& Path, const FCharacterMakeupLayer& L)
		{
			if (!L.IsSet()) { return; }
			Id(Join(Path, TEXT("style")), L.Style);
			Color(Join(Path, TEXT("color")), L.Color);
			Unit(Join(Path, TEXT("opacity")), L.Opacity);
		}
	};
}

bool FCharacterDataJson::Validate(const FCharacterData& D, TArray<FCharacterDataError>& OutErrors)
{
	const int32 ErrorsBefore = OutErrors.Num();
	FValidator V{ OutErrors };

	if (D.SchemaVersion > CurrentSchemaVersion)
	{
		V.Err(TEXT("unsupported_version"), TEXT("schemaVersion"), FString::Printf(TEXT("Version %d is newer than the supported version %d."), D.SchemaVersion, CurrentSchemaVersion));
	}
	else if (D.SchemaVersion != CurrentSchemaVersion)
	{
		V.Err(TEXT("no_migration"), TEXT("schemaVersion"), FString::Printf(TEXT("Version %d is not the current version %d; migrate first."), D.SchemaVersion, CurrentSchemaVersion));
	}
	if (!CatalogVersionOk(D.CatalogVersion)) { V.Err(TEXT("invalid_format"), TEXT("catalogVersion"), TEXT("Expected 1-32 characters of letters, digits, '.', '_' or '-'.")); }
	V.Id(TEXT("base"), D.Base);

	V.Sliders(TEXT("body"), D.Body, MaxBodySliders);
	V.Color(TEXT("skin.tone"), D.Skin.Tone);

	V.Id(TEXT("face.eyes.shape"), D.Face.Eyes.Shape);
	V.Color(TEXT("face.eyes.irisLeft"), D.Face.Eyes.IrisLeft);
	V.Color(TEXT("face.eyes.irisRight"), D.Face.Eyes.IrisRight);
	V.Id(TEXT("face.brows.style"), D.Face.Brows.Style);
	V.Color(TEXT("face.brows.color"), D.Face.Brows.Color);
	V.Id(TEXT("face.mouth.style"), D.Face.Mouth.Style);
	V.Sliders(TEXT("face.sliders"), D.Face.Sliders, MaxFaceSliders);
	if (D.Face.Details.Num() > MaxFaceDetails) { V.Err(TEXT("too_many"), TEXT("face.details"), FString::Printf(TEXT("At most %d face details."), MaxFaceDetails)); }
	TSet<FString> Seen;
	for (int32 i = 0; i < D.Face.Details.Num(); ++i)
	{
		const FString P = JoinIndex(TEXT("face.details"), i);
		V.Id(Join(P, TEXT("id")), D.Face.Details[i].Id);
		V.Unit(Join(P, TEXT("opacity")), D.Face.Details[i].Opacity);
		bool bAlready = false;
		Seen.Add(D.Face.Details[i].Id, &bAlready);
		if (bAlready) { V.Err(TEXT("duplicate"), Join(P, TEXT("id")), TEXT("Face detail used twice.")); }
	}

	V.Id(TEXT("hair.style"), D.Hair.Style);
	V.Color(TEXT("hair.color"), D.Hair.Color);
	V.Color(TEXT("hair.highlight"), D.Hair.Highlight);

	V.OptionalItem(TEXT("outfit.top"), D.Outfit.Top);
	V.OptionalItem(TEXT("outfit.bottom"), D.Outfit.Bottom);
	V.OptionalItem(TEXT("outfit.fullBody"), D.Outfit.FullBody);
	V.OptionalItem(TEXT("outfit.outerwear"), D.Outfit.Outerwear);
	V.OptionalItem(TEXT("outfit.legwear"), D.Outfit.Legwear);
	V.OptionalItem(TEXT("outfit.shoes"), D.Outfit.Shoes);
	if (D.Outfit.FullBody.IsSet() && (D.Outfit.Top.IsSet() || D.Outfit.Bottom.IsSet()))
	{
		V.Err(TEXT("conflict"), TEXT("outfit.fullBody"), TEXT("fullBody excludes top and bottom."));
	}

	if (D.Accessories.Num() > MaxAccessories) { V.Err(TEXT("too_many"), TEXT("accessories"), FString::Printf(TEXT("At most %d accessories."), MaxAccessories)); }
	Seen.Reset();
	for (int32 i = 0; i < D.Accessories.Num(); ++i)
	{
		const FString P = JoinIndex(TEXT("accessories"), i);
		V.Item(P, D.Accessories[i]);
		bool bAlready = false;
		Seen.Add(D.Accessories[i].Id, &bAlready);
		if (bAlready) { V.Err(TEXT("duplicate"), Join(P, TEXT("id")), TEXT("Accessory used twice.")); }
	}

	V.Layer(TEXT("makeup.lipstick"), D.Makeup.Lipstick);
	V.Layer(TEXT("makeup.blush"), D.Makeup.Blush);
	V.Layer(TEXT("makeup.eyeshadow"), D.Makeup.Eyeshadow);
	V.Layer(TEXT("makeup.eyeliner"), D.Makeup.Eyeliner);
	V.Id(TEXT("pose"), D.Pose);

	// Only meaningful when the rest is structurally fine, but cheap, and the limit is a hard server rule.
	if (OutErrors.Num() == ErrorsBefore)
	{
		const int32 Bytes = FTCHARToUTF8(*ToJsonString(D)).Length();
		if (Bytes > MaxSerializedBytes)
		{
			V.Err(TEXT("too_large"), FString(), FString::Printf(TEXT("Serialized size %d bytes exceeds the limit of %d."), Bytes, MaxSerializedBytes));
		}
	}
	return OutErrors.Num() == ErrorsBefore;
}

// ---------------------------------------------------------------------------------------------------------------------
// Load
// ---------------------------------------------------------------------------------------------------------------------

bool FCharacterDataJson::Load(const FString& JsonText, FCharacterData& Out, TArray<FCharacterDataError>& OutErrors, const FCharacterMigrations& Migrations)
{
	const int32 ErrorsBefore = OutErrors.Num();

	const int32 InputBytes = FTCHARToUTF8(*JsonText).Length();
	if (InputBytes > MaxInputBytes)
	{
		OutErrors.Add({ FName("too_large"), FString(), FString::Printf(TEXT("Input is %d bytes, the limit is %d."), InputBytes, MaxInputBytes) });
		return false;
	}

	TSharedPtr<FJsonValue> Root;
	TSharedRef<TJsonReader<TCHAR>> Reader = TJsonReaderFactory<TCHAR>::Create(JsonText);
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
	{
		OutErrors.Add({ FName("malformed_json"), FString(), FString::Printf(TEXT("Not valid JSON (line %d): %s"), Reader->GetLineNumber(), *Reader->GetErrorMessage()) });
		return false;
	}
	if (Root->Type != EJson::Object)
	{
		OutErrors.Add({ FName("wrong_type"), FString(), TEXT("The document must be a JSON object.") });
		return false;
	}

	const TSharedPtr<FJsonObject> Object = Root->AsObject();
	if (!Migrations.Migrate(*Object, OutErrors)) { return false; }
	if (!FromJsonObject(*Object, Out, OutErrors)) { return false; }
	Validate(Out, OutErrors);
	return OutErrors.Num() == ErrorsBefore;
}
