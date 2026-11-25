"""Imports the base body body_a into Unreal (FR-021, FR-030 prep, spec §5.2, §10.2).

Idempotent: re-running reimports the FBX over the existing assets, re-creates missing material
instances, rewrites DT_BodySliders rows and the license metadata, then saves.

Source: ArtSource/MakeHuman/body_a/SK_BodyA.fbx, built by Scripts/Blender/build_base_body.py.

Run in the editor (Python console, MCP) or headless:
    UnrealEditor-Cmd.exe AttiresDesire.uproject -run=pythonscript -script="Scripts/Editor/import_base_body.py"

Creates under /Game/AttiresDesire/Characters/Base/BodyA/:
    SK_BodyA, SK_BodyA_Skeleton, SK_BodyA_PhysicsAsset   (Interchange; Nanite off, no animations)
    Materials/MI_BodyA_Skin|Underwear|Eyes                 placeholder colors until the toon materials (D16)
    DT_BodySliders                                         weight / chest / height -> <id>_min / <id>_max
License record (FR-133) as package metadata AD.License.* on SK_BodyA (checked by UAssetLicenseValidator).
"""

import json
import os

import unreal

REPO = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
FBX = os.path.join(REPO, "ArtSource", "MakeHuman", "body_a", "SK_BodyA.fbx")
DEST = "/Game/AttiresDesire/Characters/Base/BodyA"
MAT_DEST = DEST + "/Materials"
MESH_PATH = DEST + "/SK_BodyA"
SLIDERS_PATH = DEST + "/DT_BodySliders"
PARENT_MATERIAL = "/Engine/BasicShapes/BasicShapeMaterial"

# Slot name (from Blender) -> (material instance name, placeholder color).
MATERIALS = {
    "M_BodyA_Skin": ("MI_BodyA_Skin", unreal.LinearColor(0.80, 0.62, 0.52, 1.0)),
    "M_BodyA_Underwear": ("MI_BodyA_Underwear", unreal.LinearColor(0.16, 0.18, 0.26, 1.0)),
    "M_BodyA_Eyes": ("MI_BodyA_Eyes", unreal.LinearColor(0.90, 0.90, 0.93, 1.0)),
}

SLIDERS = [
    {"Name": "weight", "DisplayName": 'NSLOCTEXT("BodySliders", "weight", "Weight")', "MinMorph": "weight_min", "MaxMorph": "weight_max", "DefaultValue": 0.5},
    {"Name": "chest", "DisplayName": 'NSLOCTEXT("BodySliders", "chest", "Chest")', "MinMorph": "chest_min", "MaxMorph": "chest_max", "DefaultValue": 0.5},
    {"Name": "height", "DisplayName": 'NSLOCTEXT("BodySliders", "height", "Height")', "MinMorph": "height_min", "MaxMorph": "height_max", "DefaultValue": 0.5},
]

LICENSE = {
    "AD.License.Source": "MakeHuman",
    "AD.License.Author": "MakeHuman team (base mesh, targets, game_engine rig); assembled for Attire's Desire",
    "AD.License.Spdx": "CC0-1.0",
    "AD.License.OriginUrl": "http://www.makehumancommunity.org/",
    "AD.License.TermsRef": "ArtSource/licenses/makehuman-cc0.md",
}


def log(msg):
    unreal.log(f"[import_base_body] {msg}")


def import_fbx():
    if not os.path.isfile(FBX):
        raise RuntimeError(f"{FBX} not found. Run Scripts/Blender/build_base_body.py first.")

    pipeline = unreal.InterchangeGenericAssetsPipeline()
    mesh = pipeline.get_editor_property("mesh_pipeline")
    mesh.set_editor_property("import_static_meshes", False)
    mesh.set_editor_property("import_skeletal_meshes", True)
    mesh.set_editor_property("import_morph_targets", True)
    mesh.set_editor_property("create_physics_asset", True)
    mesh.set_editor_property("build_nanite", False)  # no Nanite on skeletal meshes (CLAUDE.md §7)
    pipeline.get_editor_property("material_pipeline").set_editor_property("import_materials", False)
    pipeline.get_editor_property("animation_pipeline").set_editor_property("import_animations", False)
    # Re-imports must take the new pipeline settings, not the ones stored on the asset.
    pipeline.set_editor_property("reimport_strategy", unreal.ReimportStrategyFlags.APPLY_PIPELINE_PROPERTIES)

    task = unreal.AssetImportTask()
    task.filename = FBX
    task.destination_path = DEST
    task.automated = True
    task.replace_existing = True
    task.save = False
    task.set_editor_property("options", pipeline)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])

    body = unreal.load_asset(MESH_PATH)
    if not isinstance(body, unreal.SkeletalMesh):
        raise RuntimeError(f"import did not produce {MESH_PATH} (got {task.get_editor_property('imported_object_paths')})")
    log(f"imported {MESH_PATH}")
    return body


def ensure_material_instance(name, color):
    path = f"{MAT_DEST}/{name}"
    mi = unreal.load_asset(path) if unreal.EditorAssetLibrary.does_asset_exist(path) else None
    if mi is None:
        mi = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            name, MAT_DEST, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    unreal.MaterialEditingLibrary.set_material_instance_parent(mi, unreal.load_asset(PARENT_MATERIAL))
    unreal.MaterialEditingLibrary.set_material_instance_vector_parameter_value(mi, "Color", color)
    unreal.EditorAssetLibrary.save_loaded_asset(mi)
    return mi


def assign_materials(body):
    materials = list(body.get_editor_property("materials"))
    assigned = []
    for i, slot in enumerate(materials):
        slot_name = str(slot.get_editor_property("material_slot_name"))
        entry = next((v for k, v in MATERIALS.items() if slot_name.startswith(k)), None)
        if entry is None:
            raise RuntimeError(f"unexpected material slot '{slot_name}' on SK_BodyA")
        slot.set_editor_property("material_interface", ensure_material_instance(*entry))
        materials[i] = slot
        assigned.append(slot_name)
    body.set_editor_property("materials", materials)
    log(f"material slots: {assigned}")


def ensure_sliders_table():
    if unreal.EditorAssetLibrary.does_asset_exist(SLIDERS_PATH):
        table = unreal.load_asset(SLIDERS_PATH)
    else:
        factory = unreal.DataTableFactory()
        factory.set_editor_property("struct", unreal.BodySliderRow.static_struct())
        table = unreal.AssetToolsHelpers.get_asset_tools().create_asset("DT_BodySliders", DEST, unreal.DataTable, factory)
    if not unreal.DataTableFunctionLibrary.fill_data_table_from_json_string(table, json.dumps(SLIDERS)):
        raise RuntimeError("could not fill DT_BodySliders")
    unreal.EditorAssetLibrary.save_loaded_asset(table)
    log(f"DT_BodySliders rows: {[r['Name'] for r in SLIDERS]}")


def check_morphs(body):
    names = set(str(n) for n in body.get_all_morph_target_names())
    missing = [m for r in SLIDERS for m in (r["MinMorph"], r["MaxMorph"]) if m not in names]
    if missing:
        raise RuntimeError(f"SK_BodyA lacks morph targets {missing} (has {sorted(names)})")
    log(f"morph targets: {sorted(names)}")


def delete_interchange_materials():
    """Interchange creates materials named after the FBX slots even with import_materials off;
    the mesh uses the MI_ placeholders instead, so these are unreferenced leftovers."""
    for slot_name in MATERIALS:
        path = f"{DEST}/{slot_name}"
        if unreal.EditorAssetLibrary.does_asset_exist(path):
            unreal.EditorAssetLibrary.delete_asset(path)
            log(f"deleted unused {path}")


def log_bounds(body):
    bounds = body.get_bounds()
    log(f"bounds origin {bounds.origin}, extent {bounds.box_extent}")


def write_license(body):
    for key, value in LICENSE.items():
        unreal.EditorAssetLibrary.set_metadata_tag(body, key, value)


def main():
    body = import_fbx()
    check_morphs(body)
    assign_materials(body)
    write_license(body)
    unreal.EditorAssetLibrary.save_loaded_asset(body)
    delete_interchange_materials()
    log_bounds(body)
    ensure_sliders_table()
    for asset_path in unreal.EditorAssetLibrary.list_assets(DEST, recursive=True):
        unreal.EditorAssetLibrary.save_asset(asset_path, only_if_is_dirty=True)
    log("done")


main()
