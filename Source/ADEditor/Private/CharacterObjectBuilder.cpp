#include "CharacterObjectBuilder.h"

#include "ADEditorLog.h"
#include "CharacterAssembler.h"
#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphPin.h"
#include "EdGraph/EdGraphSchema.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/SkinnedAssetCommon.h"
#include "ItemDefinition.h"
#include "Materials/MaterialInterface.h"
#include "MuCO/CustomizableObject.h"
#include "MuCO/CustomizableObjectParameterTypeDefinitions.h"
#include "MuCOE/EdGraphSchema_CustomizableObject.h"
#include "Rendering/SkeletalMeshModel.h"
#include "UObject/UnrealType.h"

const TCHAR* UCharacterObjectBuilder::HideableTag = TEXT("AD_BodyHideable");

namespace
{
	using FSchema = UEdGraphSchema_CustomizableObject;

	/** Collects problems instead of stopping at the first one, so one run reports everything. */
	struct FBuildContext
	{
		UEdGraph* Graph = nullptr;
		TArray<FString> Errors;
		TArray<FString> Notes;
		int32 Nodes = 0;

		void Error(const FString& Message) { Errors.Add(Message); }
	};

	// --- reflection on Mutable's private node classes -------------------------------------------

	UClass* NodeClass(FBuildContext& Ctx, const TCHAR* Name)
	{
		// UCustomizableObjectNode's header needs Mutable-internal headers, so the base class is found by name too.
		static UClass* BaseClass = FindObject<UClass>(nullptr, TEXT("/Script/CustomizableObjectEditor.CustomizableObjectNode"));
		UClass* Class = FindObject<UClass>(nullptr, *FString::Printf(TEXT("/Script/CustomizableObjectEditor.%s"), Name));
		if (!Class || !BaseClass || !Class->IsChildOf(BaseClass))
		{
			Ctx.Error(FString::Printf(TEXT("Mutable node class %s not found (Mutable version changed?)"), Name));
			return nullptr;
		}
		return Class;
	}

	template <typename TProperty>
	TProperty* Prop(FBuildContext& Ctx, UObject* Obj, const TCHAR* Name)
	{
		TProperty* Property = CastField<TProperty>(Obj->GetClass()->FindPropertyByName(Name));
		if (!Property)
		{
			Ctx.Error(FString::Printf(TEXT("%s has no property %s of the expected type (Mutable version changed?)"), *Obj->GetClass()->GetName(), Name));
		}
		return Property;
	}

	void SetString(FBuildContext& Ctx, UObject* Obj, const TCHAR* Name, const FString& Value)
	{
		if (FStrProperty* P = Prop<FStrProperty>(Ctx, Obj, Name)) { P->SetPropertyValue_InContainer(Obj, Value); }
	}

	void SetName(FBuildContext& Ctx, UObject* Obj, const TCHAR* Name, FName Value)
	{
		if (FNameProperty* P = Prop<FNameProperty>(Ctx, Obj, Name)) { P->SetPropertyValue_InContainer(Obj, Value); }
	}

	void SetBool(FBuildContext& Ctx, UObject* Obj, const TCHAR* Name, bool bValue)
	{
		if (FBoolProperty* P = Prop<FBoolProperty>(Ctx, Obj, Name)) { P->SetPropertyValue_InContainer(Obj, bValue); }
	}

	void SetInt(FBuildContext& Ctx, UObject* Obj, const TCHAR* Name, int64 Value)
	{
		if (FNumericProperty* P = Prop<FNumericProperty>(Ctx, Obj, Name)) { P->SetIntPropertyValue(P->ContainerPtrToValuePtr<void>(Obj), Value); }
	}

	void SetEnum(FBuildContext& Ctx, UObject* Obj, const TCHAR* Name, int64 Value)
	{
		FProperty* Property = Obj->GetClass()->FindPropertyByName(Name);
		if (FEnumProperty* EnumProp = CastField<FEnumProperty>(Property))
		{
			EnumProp->GetUnderlyingProperty()->SetIntPropertyValue(EnumProp->ContainerPtrToValuePtr<void>(Obj), Value);
		}
		else if (FByteProperty* ByteProp = CastField<FByteProperty>(Property))
		{
			ByteProp->SetIntPropertyValue(ByteProp->ContainerPtrToValuePtr<void>(Obj), Value);
		}
		else
		{
			Ctx.Error(FString::Printf(TEXT("%s has no enum property %s"), *Obj->GetClass()->GetName(), Name));
		}
	}

	void SetObject(FBuildContext& Ctx, UObject* Obj, const TCHAR* Name, UObject* Value)
	{
		if (FObjectPropertyBase* P = Prop<FObjectPropertyBase>(Ctx, Obj, Name)) { P->SetObjectPropertyValue_InContainer(Obj, Value); }
	}

	void SetSoftObject(FBuildContext& Ctx, UObject* Obj, const TCHAR* Name, UObject* Value)
	{
		if (FSoftObjectProperty* P = Prop<FSoftObjectProperty>(Ctx, Obj, Name)) { P->SetPropertyValue_InContainer(Obj, FSoftObjectPtr(Value)); }
	}

	/** Sizes an array of struct property Name to Num default entries (e.g. pin references a node allocates pins for). */
	void SetArrayNum(FBuildContext& Ctx, UObject* Obj, const TCHAR* Name, int32 Num)
	{
		if (FArrayProperty* P = Prop<FArrayProperty>(Ctx, Obj, Name))
		{
			FScriptArrayHelper Helper(P, P->ContainerPtrToValuePtr<void>(Obj));
			Helper.Resize(Num);
		}
	}

	void SetStrings(FBuildContext& Ctx, UObject* Obj, const TCHAR* Name, const TArray<FString>& Values)
	{
		FArrayProperty* P = Prop<FArrayProperty>(Ctx, Obj, Name);
		if (P && CastField<FStrProperty>(P->Inner))
		{
			*P->ContainerPtrToValuePtr<TArray<FString>>(Obj) = Values;
		}
		else if (P)
		{
			Ctx.Error(FString::Printf(TEXT("%s.%s is not a string array"), *Obj->GetClass()->GetName(), Name));
		}
	}

	// --- graph helpers ---------------------------------------------------------------------------

	/**
	 * Lifecycle of Mutable's FCustomizableObjectSchemaAction_NewNode::CreateNode; Setup runs before the
	 * pins exist. CreateNode also calls BeginConstruct and PostBackwardsCompatibleFixup, which none of the
	 * node classes used here override for new nodes (only legacy fixups), so they are skipped.
	 */
	UEdGraphNode* Spawn(FBuildContext& Ctx, const TCHAR* ClassName, int32 X, int32 Y, TFunctionRef<void(UEdGraphNode*)> Setup)
	{
		UClass* Class = NodeClass(Ctx, ClassName);
		if (!Class)
		{
			return nullptr;
		}
		UEdGraphNode* Node = NewObject<UEdGraphNode>(Ctx.Graph, Class, NAME_None, RF_Transactional);
		Setup(Node);
		Ctx.Graph->AddNode(Node, /*bFromUI*/ false, /*bSelectNewNode*/ false);
		Node->CreateNewGuid();
		Node->PostPlacedNewNode();
		Node->ReconstructNode();
		Node->NodePosX = X;
		Node->NodePosY = Y;
		++Ctx.Nodes;
		return Node;
	}

	/** Nth pin of a category and direction, optionally with an exact name. */
	UEdGraphPin* FindPin(FBuildContext& Ctx, UEdGraphNode* Node, EEdGraphPinDirection Direction, FName Category, const TCHAR* Name = nullptr, int32 Nth = 0)
	{
		if (!Node)
		{
			return nullptr;
		}
		for (UEdGraphPin* Pin : Node->Pins)
		{
			if (Pin->Direction == Direction && Pin->PinType.PinCategory == Category && !Pin->bOrphanedPin && (!Name || Pin->PinName == FName(Name)) && Nth-- == 0)
			{
				return Pin;
			}
		}
		Ctx.Error(FString::Printf(TEXT("%s has no %s pin %s%s"), *Node->GetClass()->GetName(),
			Direction == EGPD_Input ? TEXT("input") : TEXT("output"), *Category.ToString(), Name ? *FString::Printf(TEXT(" '%s'"), Name) : TEXT("")));
		return nullptr;
	}

	void Connect(FBuildContext& Ctx, UEdGraphPin* Output, UEdGraphPin* Input)
	{
		if (!Output || !Input)
		{
			return; // already reported
		}
		if (!Ctx.Graph->GetSchema()->TryCreateConnection(Output, Input))
		{
			Ctx.Error(FString::Printf(TEXT("could not connect %s.%s -> %s.%s"), *Output->GetOwningNode()->GetClass()->GetName(), *Output->PinName.ToString(),
				*Input->GetOwningNode()->GetClass()->GetName(), *Input->PinName.ToString()));
		}
	}

	UMaterialInterface* SectionMaterial(const USkeletalMesh* Mesh, int32 LOD, int32 Section)
	{
		const FSkeletalMeshLODModel& Model = Mesh->GetImportedModel()->LODModels[LOD];
		int32 MaterialIndex = Model.Sections[Section].MaterialIndex;
		if (const FSkeletalMeshLODInfo* Info = Mesh->GetLODInfo(LOD); Info && Info->LODMaterialMap.IsValidIndex(Section) && Info->LODMaterialMap[Section] != INDEX_NONE)
		{
			MaterialIndex = Info->LODMaterialMap[Section];
		}
		const TArray<FSkeletalMaterial>& Materials = Mesh->GetMaterials();
		return Materials.IsValidIndex(MaterialIndex) ? Materials[MaterialIndex].MaterialInterface.Get() : nullptr;
	}

	FName SectionSlotName(const USkeletalMesh* Mesh, int32 LOD, int32 Section)
	{
		const FSkeletalMeshLODModel& Model = Mesh->GetImportedModel()->LODModels[LOD];
		const int32 MaterialIndex = Model.Sections[Section].MaterialIndex;
		const TArray<FSkeletalMaterial>& Materials = Mesh->GetMaterials();
		return Materials.IsValidIndex(MaterialIndex) ? Materials[MaterialIndex].ImportedMaterialSlotName : NAME_None;
	}

	/** Skeletal mesh node of Mesh (real-time morph targets on or off). */
	UEdGraphNode* MeshNode(FBuildContext& Ctx, USkeletalMesh* Mesh, bool bRealTimeMorphs, int32 X, int32 Y)
	{
		return Spawn(Ctx, TEXT("CustomizableObjectNodeSkeletalMesh"), X, Y, [&](UEdGraphNode* Node)
		{
			SetSoftObject(Ctx, Node, TEXT("SkeletalMesh"), Mesh);
			SetBool(Ctx, Node, TEXT("bUseAllRealTimeMorphs"), bRealTimeMorphs);
		});
	}

	UEdGraphPin* SectionMeshPin(FBuildContext& Ctx, UEdGraphNode* MeshNodePtr, int32 LOD, int32 Section)
	{
		const FString Name = FString::Printf(TEXT("LOD %d - Section %d - Mesh"), LOD, Section);
		return FindPin(Ctx, MeshNodePtr, EGPD_Output, FSchema::PC_Mesh, *Name);
	}

	/**
	 * Skeletal Mesh Make node with NumLODs LOD pins, each fed by mesh section nodes of Mesh (LOD clamped
	 * to the mesh's LOD count). Sections whose slot is in TaggedSlots get Tag. Returns the make node.
	 */
	UEdGraphNode* MakeMesh(FBuildContext& Ctx, USkeletalMesh* Mesh, int32 NumLODs, const TArray<FName>& TaggedSlots, const FString& Tag, int32 X, int32 Y)
	{
		UEdGraphNode* Source = MeshNode(Ctx, Mesh, /*bRealTimeMorphs*/ true, X - 900, Y);
		// The node allocates one LOD pin per LODPins entry (at least one).
		UEdGraphNode* Make = Spawn(Ctx, TEXT("CONodeSkeletalMeshMake_V2"), X, Y, [&](UEdGraphNode* Node) { SetArrayNum(Ctx, Node, TEXT("LODPins"), NumLODs); });
		if (!Source || !Make)
		{
			return nullptr;
		}

		const FSkeletalMeshModel* Model = Mesh->GetImportedModel();
		int32 Row = 0;
		for (int32 LOD = 0; LOD < NumLODs; ++LOD)
		{
			const int32 MeshLOD = FMath::Min(LOD, Model->LODModels.Num() - 1);
			const int32 NumSections = Model->LODModels[MeshLOD].Sections.Num();
			UEdGraphPin* LODPin = FindPin(Ctx, Make, EGPD_Input, FSchema::PC_MeshSection, nullptr, LOD);
			for (int32 Section = 0; Section < NumSections; ++Section)
			{
				UMaterialInterface* Material = SectionMaterial(Mesh, MeshLOD, Section);
				const bool bTagged = TaggedSlots.Contains(SectionSlotName(Mesh, MeshLOD, Section));
				UEdGraphNode* SectionNode = Spawn(Ctx, TEXT("CONodeSkeletalMeshSection"), X - 450, Y + 180 * Row++, [&](UEdGraphNode* Node)
				{
					SetObject(Ctx, Node, TEXT("Material"), Material);
					if (bTagged)
					{
						SetStrings(Ctx, Node, TEXT("Tags"), { Tag });
					}
				});
				Connect(Ctx, SectionMeshPin(Ctx, Source, MeshLOD, Section), FindPin(Ctx, SectionNode, EGPD_Input, FSchema::PC_Mesh));
				Connect(Ctx, FindPin(Ctx, SectionNode, EGPD_Output, FSchema::PC_MeshSection), LODPin);
			}
		}
		return Make;
	}

	int32 LODCount(const USkeletalMesh* Mesh)
	{
		return Mesh->GetImportedModel()->LODModels.Num();
	}
}

bool UCharacterObjectBuilder::Build(UCustomizableObject* Object, const FCharacterObjectSpec& Spec, FString& OutReport)
{
	FBuildContext Ctx;
	if (!Object || !Spec.BodyMesh)
	{
		OutReport = TEXT("Build: no Customizable Object or body mesh.");
		return false;
	}
	FObjectPropertyBase* SourceProp = CastField<FObjectPropertyBase>(UCustomizableObject::StaticClass()->FindPropertyByName(TEXT("Source")));
	Ctx.Graph = SourceProp ? Cast<UEdGraph>(SourceProp->GetObjectPropertyValue_InContainer(Object)) : nullptr;
	if (!Ctx.Graph)
	{
		OutReport = TEXT("Build: the Customizable Object has no source graph (create it with the Customizable Object factory).");
		return false;
	}

	Object->Modify();
	Ctx.Graph->Modify();
	for (UEdGraphNode* Node : TArray<UEdGraphNode*>(Ctx.Graph->Nodes))
	{
		Ctx.Graph->RemoveNode(Node);
	}

	// Real-time morph targets: body slider morphs stay runtime weights on the generated mesh (D17).
	{
		FBoolProperty* P = CastField<FBoolProperty>(UCustomizableObject::StaticClass()->FindPropertyByName(TEXT("bEnableRealTimeMorphTargets")));
		if (P) { P->SetPropertyValue_InContainer(Object, true); }
		else { Ctx.Error(TEXT("UCustomizableObject has no bEnableRealTimeMorphTargets")); }
	}

	const int32 NumLODs = LODCount(Spec.BodyMesh);
	const FString BodyName = CharacterObjectNames::BodyComponent;

	// Base object + body component.
	UEdGraphNode* Base = Spawn(Ctx, TEXT("CustomizableObjectNodeObject"), 1800, 0, [&](UEdGraphNode* Node)
	{
		SetString(Ctx, Node, TEXT("ObjectName"), TEXT("Character"));
	});
	UEdGraphNode* Component = Spawn(Ctx, TEXT("CONodeComponentSkeletalMesh"), 1400, 0, [&](UEdGraphNode* Node)
	{
		SetObject(Ctx, Node, TEXT("ReferenceSkeletalMesh"), Spec.BodyMesh);
		SetName(Ctx, Node, TEXT("ComponentName"), FName(BodyName));
	});
	UEdGraphNode* ObjectMake = Spawn(Ctx, TEXT("CONodeSkeletalMeshObjectMake"), 1000, 0, [&](UEdGraphNode* Node)
	{
		SetInt(Ctx, Node, TEXT("NumLODs"), NumLODs);
		SetString(Ctx, Node, TEXT("SkeletalMeshName"), BodyName);
	});
	UEdGraphNode* BodyMake = MakeMesh(Ctx, Spec.BodyMesh, NumLODs, Spec.HideableBodySlots, HideableTag, 600, 0);
	Connect(Ctx, FindPin(Ctx, BodyMake, EGPD_Output, FSchema::PC_SkeletalMesh), FindPin(Ctx, ObjectMake, EGPD_Input, FSchema::PC_SkeletalMesh));
	Connect(Ctx, FindPin(Ctx, ObjectMake, EGPD_Output, FSchema::PC_SkeletalMesh_Passthrough), FindPin(Ctx, Component, EGPD_Input, FSchema::PC_SkeletalMesh_Passthrough));
	Connect(Ctx, FindPin(Ctx, Component, EGPD_Output, FSchema::PC_Component), FindPin(Ctx, Base, EGPD_Input, FSchema::PC_Component, TEXT("Components")));

	// Items grouped by slot, in enum order so the graph layout is stable.
	TMap<EItemSlot, TArray<UItemDefinition*>> BySlot;
	for (UItemDefinition* Item : Spec.Items)
	{
		if (!Item || Item->bRetired)
		{
			continue;
		}
		if (Item->ItemId.IsNone() || !Item->Mesh.LoadSynchronous())
		{
			Ctx.Error(FString::Printf(TEXT("%s: ItemId or Mesh missing"), *GetNameSafe(Item)));
			continue;
		}
		BySlot.FindOrAdd(Item->Slot).Add(Item);
	}
	BySlot.KeySort([](EItemSlot A, EItemSlot B) { return static_cast<uint8>(A) < static_cast<uint8>(B); });

	int32 Y = 1200;
	for (TPair<EItemSlot, TArray<UItemDefinition*>>& Entry : BySlot)
	{
		Entry.Value.Sort([](const UItemDefinition& A, const UItemDefinition& B) { return A.ItemId.LexicalLess(B.ItemId); });
		const FString Parameter = ItemSlots::ParameterName(Entry.Key);
		const UItemDefinition* const* Default = Entry.Value.FindByPredicate([&](const UItemDefinition* Item) { return Spec.DefaultItems.Contains(Item->ItemId); });

		UEdGraphNode* Group = Spawn(Ctx, TEXT("CustomizableObjectNodeObjectGroup"), 1400, Y, [&](UEdGraphNode* Node)
		{
			SetString(Ctx, Node, TEXT("GroupName"), Parameter);
			SetEnum(Ctx, Node, TEXT("GroupType"), static_cast<int64>(Default ? ECustomizableObjectGroupType::COGT_ONE : ECustomizableObjectGroupType::COGT_ONE_OR_NONE));
			SetString(Ctx, Node, TEXT("DefaultValue"), Default ? (*Default)->ItemId.ToString() : FString());
		});
		Connect(Ctx, FindPin(Ctx, Group, EGPD_Output, FSchema::PC_Object, TEXT("Group")), FindPin(Ctx, Base, EGPD_Input, FSchema::PC_Object, TEXT("Children")));
		Ctx.Notes.Add(FString::Printf(TEXT("group %s (%s, default %s):"), *Parameter, Default ? TEXT("one") : TEXT("one or none"),
			Default ? *(*Default)->ItemId.ToString() : ItemSlots::EmptyOption));

		for (UItemDefinition* Item : Entry.Value)
		{
			USkeletalMesh* Mesh = Item->Mesh.Get();
			UEdGraphNode* Child = Spawn(Ctx, TEXT("CustomizableObjectNodeObjectChild"), 1000, Y, [&](UEdGraphNode* Node)
			{
				SetString(Ctx, Node, TEXT("ObjectName"), Item->ItemId.ToString());
			});
			Connect(Ctx, FindPin(Ctx, Child, EGPD_Output, FSchema::PC_Object, TEXT("Object")), FindPin(Ctx, Group, EGPD_Input, FSchema::PC_Object, TEXT("Objects")));
			UEdGraphPin* Modifiers = FindPin(Ctx, Child, EGPD_Input, FSchema::PC_Modifier, TEXT("Modifiers"));

			UEdGraphNode* Merge = Spawn(Ctx, TEXT("CONodeModifierMutableSkeletalMeshMerge"), 600, Y, [&](UEdGraphNode* Node)
			{
				SetName(Ctx, Node, TEXT("ParentSkeletalMeshName"), FName(BodyName));
			});
			UEdGraphNode* ItemMake = MakeMesh(Ctx, Mesh, NumLODs, {}, FString(), 200, Y);
			Connect(Ctx, FindPin(Ctx, ItemMake, EGPD_Output, FSchema::PC_SkeletalMesh), FindPin(Ctx, Merge, EGPD_Input, FSchema::PC_SkeletalMesh));
			Connect(Ctx, FindPin(Ctx, Merge, EGPD_Output, FSchema::PC_Modifier), Modifiers);

			TArray<FString> Hidden;
			for (const FName& Region : Item->HidesBodyRegions)
			{
				const TObjectPtr<USkeletalMesh>* RegionMesh = Spec.HideRegions.Find(Region);
				if (!RegionMesh || !*RegionMesh)
				{
					Ctx.Error(FString::Printf(TEXT("%s hides body region '%s', which has no region mesh"), *Item->ItemId.ToString(), *Region.ToString()));
					continue;
				}
				UEdGraphNode* Remove = Spawn(Ctx, TEXT("CustomizableObjectNodeModifierRemoveMesh"), 600, Y + 300, [&](UEdGraphNode* Node)
				{
					SetStrings(Ctx, Node, TEXT("RequiredTags"), { HideableTag });
				});
				UEdGraphNode* RegionNode = MeshNode(Ctx, *RegionMesh, /*bRealTimeMorphs*/ false, 200, Y + 300);
				Connect(Ctx, SectionMeshPin(Ctx, RegionNode, 0, 0), FindPin(Ctx, Remove, EGPD_Input, FSchema::PC_Mesh));
				Connect(Ctx, FindPin(Ctx, Remove, EGPD_Output, FSchema::PC_Modifier), Modifiers);
				Hidden.Add(Region.ToString());
			}
			Ctx.Notes.Add(FString::Printf(TEXT("  %s: %s, %d LODs%s"), *Item->ItemId.ToString(), *Mesh->GetName(), LODCount(Mesh),
				Hidden.IsEmpty() ? TEXT("") : *FString::Printf(TEXT(", hides %s"), *FString::Join(Hidden, TEXT(", ")))));
			Y += 900;
		}
		Y += 300;
	}

	Ctx.Graph->NotifyGraphChanged();
	Object->MarkPackageDirty();

	TArray<FString> Lines;
	Lines.Add(FString::Printf(TEXT("CO graph: %d nodes, body %s (%d LODs, hideable slots %s)"), Ctx.Nodes, *Spec.BodyMesh->GetName(), NumLODs,
		*FString::JoinBy(Spec.HideableBodySlots, TEXT(", "), [](FName N) { return N.ToString(); })));
	Lines.Append(Ctx.Notes);
	for (const FString& Error : Ctx.Errors)
	{
		Lines.Add(TEXT("ERROR: ") + Error);
	}
	OutReport = FString::Join(Lines, TEXT("\n"));
	UE_LOG(LogADEditor, Display, TEXT("%s"), *OutReport);
	return Ctx.Errors.IsEmpty();
}

bool UCharacterObjectBuilder::Compile(UCustomizableObject* Object, FString& OutReport)
{
	if (!Object)
	{
		OutReport = TEXT("Compile: no Customizable Object.");
		return false;
	}
	FCompileParams Params;
	Params.bAsync = false;
	Params.OptimizationLevel = ECustomizableObjectOptimizationLevel::Maximum;
	Params.TextureCompression = ECustomizableObjectTextureCompression::Fast;
	FCompileCallbackParams Result;
	Params.CallbackNative.BindLambda([&Result](const FCompileCallbackParams& InResult) { Result = InResult; });

	const double Start = FPlatformTime::Seconds();
	Object->Compile(Params);
	const bool bOk = Result.bCompiled && !Result.bErrors && !Result.bRequestFailed;
	OutReport = FString::Printf(TEXT("Compile %s in %.1f s (compiled %d, errors %d, warnings %d, failed %d, skipped %d); parameters: %d"),
		bOk ? TEXT("OK") : TEXT("FAILED"), FPlatformTime::Seconds() - Start, Result.bCompiled, Result.bErrors, Result.bWarnings, Result.bRequestFailed, Result.bSkipped,
		Object->GetParameterCount());
	for (int32 Index = 0; bOk && Index < Object->GetParameterCount(); ++Index)
	{
		const FString& Name = Object->GetParameterName(Index);
		TArray<FString> Options;
		for (int32 Value = 0; Value < Object->GetEnumParameterNumValues(Name); ++Value)
		{
			Options.Add(Object->GetEnumParameterValue(Name, Value));
		}
		OutReport += FString::Printf(TEXT("\n  %s: %s"), *Name, *FString::Join(Options, TEXT(", ")));
	}
	UE_LOG(LogADEditor, Display, TEXT("%s"), *OutReport);
	return bOk;
}
