"""Imports the base body body_a into Unreal (FR-021, FR-030 prep, spec §5.2, §10.2).

Idempotent: re-running reimports the FBX over the existing assets, removes morph targets no slider
uses any more, regenerates LOD1, re-creates missing material instances, rewrites DT_BodySliders
rows and the license metadata, then saves.

Source: ArtSource/MakeHuman/body_a/SK_BodyA.fbx, built by Scripts/Blender/build_base_body.py.

Run in the editor (Python console, MCP) or headless:
    UnrealEditor-Cmd.exe AttiresDesire.uproject -run=pythonscript -script="Scripts/Editor/import_base_body.py"

Creates under /Game/AttiresDesire/Characters/Base/BodyA/:
    SK_BodyA, SK_BodyA_Skeleton, SK_BodyA_PhysicsAsset   (Interchange; Nanite off, no animations)
                                                           LOD0 + LOD1 (50 % triangles, morph targets kept; spec §7.3)
    Materials/MI_BodyA_Skin|Underwear|Eyes                 instances of M_Placeholder (Scripts/Editor/placeholder_material.py), until the toon materials (D16)
    DT_BodySliders                                         weight / chest / muscle / hips -> <id>_min / <id>_max morphs (+ half-way morph chest_max_half);
                                                           height -> bone scale of Root (head keeps its size, D31)
License record (FR-133) as package metadata AD.License.* on SK_BodyA (checked by UAssetLicenseValidator).
"""

import json
import os
import sys

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import placeholder_material  # noqa: E402  (sibling module: M_Placeholder with skeletal/morph usage flags)

REPO = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
FBX = os.path.join(REPO, "ArtSource", "MakeHuman", "body_a", "SK_BodyA.fbx")
BUILD_RECORD = os.path.join(REPO, "ArtSource", "MakeHuman", "body_a", "body_a.build.json")
DEST = "/Game/AttiresDesire/Characters/Base/BodyA"
MAT_DEST = DEST + "/Materials"
MESH_PATH = DEST + "/SK_BodyA"
SLIDERS_PATH = DEST + "/DT_BodySliders"

# Slot name (from Blender) -> (material instance name, placeholder color).
MATERIALS = {
    "M_BodyA_Skin": ("MI_BodyA_Skin", unreal.LinearColor(0.80, 0.62, 0.52, 1.0)),
    "M_BodyA_Underwear": ("MI_BodyA_Underwear", unreal.LinearColor(0.16, 0.18, 0.26, 1.0)),
    "M_BodyA_Eyes": ("MI_BodyA_Eyes", unreal.LinearColor(0.90, 0.90, 0.93, 1.0)),
}

LOD1_TRIANGLES = 0.5  # spec §7.3: LOD1 at 50 % for detail view / gallery preview
# LOD1 only when the body is small on screen (gallery, thumbnails); the creator's full-body view
# (~0.6-0.7 screen size at 1080p) stays on LOD0.
LOD1_SCREEN_SIZE = 0.3

# Height is a bone-scale slider (D31): the skeleton root scales the body around the feet, the head
# bone counter-scales so the head keeps its size (as MakeHuman's height macro does).
HEIGHT_SCALE_BONE = "Root"
HEIGHT_KEEP_SIZE_BONES = ["head"]


def morph_row(name, display, half_stages):
    """MorphTargets row: <name>_min / <name>_max, plus the half-way morphs the build record lists (two-stage, spec §5.2)."""
    row = {"Name": name, "DisplayName": f'NSLOCTEXT("BodySliders", "{name}", "{display}")', "Driver": "MorphTargets",
           "MinMorph": f"{name}_min", "MaxMorph": f"{name}_max", "DefaultValue": 0.5}
    for end, key in (("min", "MinHalfMorph"), ("max", "MaxHalfMorph")):
        stage = half_stages.get(f"{name}_{end}")
        if stage:
            row[key] = stage["morph"]
    return row


def slider_rows():
    """DT_BodySliders rows from the build record of build_base_body.py: the morph sliders it baked (display names
    below), height as a bone-scale slider (D31). The data table is the only place that says which slider drives what."""
    with open(BUILD_RECORD, encoding="utf-8") as f:
        record = json.load(f)
    height = record["bone_scale_sliders"]["height"]
    half = record.get("half_stages", {})
    rows = [morph_row(n, d, half) for n, d in (("weight", "Weight"), ("chest", "Chest"))]
    rows.append({"Name": "height", "DisplayName": 'NSLOCTEXT("BodySliders", "height", "Height")', "Driver": "BoneScale",
                 "ScaleBone": HEIGHT_SCALE_BONE, "KeepSizeBones": HEIGHT_KEEP_SIZE_BONES,
                 "MinScale": height["scale_at_min"], "MaxScale": height["scale_at_max"], "DefaultValue": 0.5})
    rows += [morph_row(n, d, half) for n, d in (("muscle", "Muscle"), ("hips", "Hips"))]
    unknown = set(record["sliders"]) - {r["Name"] for r in rows}
    if unknown:
        raise RuntimeError(f"build record has sliders without a DT_BodySliders row definition: {sorted(unknown)}")
    return rows


SLIDERS = slider_rows()
MORPHS = {r[k] for r in SLIDERS if r["Driver"] == "MorphTargets" for k in ("MinMorph", "MaxMorph", "MinHalfMorph", "MaxHalfMorph") if k in r}

LICENSE = {
    "AD.License.Source": "MakeHuman",
    "AD.License.Author": "MakeHuman team (base mesh, targets, game_engine rig); assembled for Attire's Desire",
    "AD.License.Spdx": "CC0-1.0",
    "AD.License.OriginUrl": "http://www.makehumancommunity.org/",
    "AD.License.TermsRef": "ArtSource/licenses/makehuman-cc0.md",
}


def log(msg):
    unreal.log(f"[import_base_body] {msg}")


def save(asset):
    if not unreal.EditorAssetLibrary.save_loaded_asset(asset, only_if_is_dirty=True):
        raise RuntimeError(f"could not save {asset.get_path_name()}; is the file locked (git lfs lock)?")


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
    # Re-imports must also refresh the Skeleton asset's reference pose (bind pose changes, D31).
    mesh.set_editor_property("update_skeleton_reference_pose", True)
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
    # Parent M_Placeholder carries the usage flags Mutable-generated meshes need (skeletal mesh, morph targets).
    return placeholder_material.ensure_instance(MAT_DEST, name, color)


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
    save(table)
    log(f"DT_BodySliders rows: {[r['Name'] for r in SLIDERS]}")


def check_morphs(body):
    """Every slider morph must exist; morphs no slider uses (e.g. the old height_min/max) are removed."""
    names = set(str(n) for n in body.get_all_morph_target_names())
    missing = sorted(MORPHS - names)
    if missing:
        raise RuntimeError(f"SK_BodyA lacks morph targets {missing} (has {sorted(names)})")
    for stale in sorted(names - MORPHS):
        body.remove_morph_target(stale)
        log(f"removed unused morph target {stale}")
    log(f"morph targets: {sorted(str(n) for n in body.get_all_morph_target_names())}")


def generate_lods(body):
    """LOD1 at 50 % triangles with the morph targets remapped (spec §7.3), via UBodyAssetLibrary
    (C++, ADEditor): Python can't reach the LOD reduction settings, and the engine default
    (bRemapMorphTargets off, percentage derived from the previous LOD) drops the morphs.
    Regenerated on every run because a reimport resets LODs."""
    if not unreal.BodyAssetLibrary.generate_reduced_lod(body, 1, LOD1_TRIANGLES, LOD1_SCREEN_SIZE):
        raise RuntimeError("could not generate LOD1 for SK_BodyA")
    lods = unreal.get_editor_subsystem(unreal.SkeletalMeshEditorSubsystem).get_lod_count(body)
    if lods != 2:
        raise RuntimeError(f"SK_BodyA has {lods} LODs, expected 2")
    log(f"LODs: {lods} (LOD1 {LOD1_TRIANGLES:.0%} triangles below screen size {LOD1_SCREEN_SIZE}, morphs remapped)")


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
    if not unreal.BodyAssetLibrary.sync_skeleton_reference_pose(body):
        raise RuntimeError("could not update the skeleton reference pose")
    # A reimport keeps the old physics asset, whose bodies set the render bounds; a stale one
    # (old bind pose / units) culls the body. Generated, not hand-tuned yet (D28), so rebuild it.
    if not unreal.BodyAssetLibrary.regenerate_physics_asset(body):
        raise RuntimeError("could not regenerate the physics asset")
    generate_lods(body)
    assign_materials(body)
    write_license(body)
    save(body)
    delete_interchange_materials()
    log_bounds(body)
    ensure_sliders_table()
    failed = [p for p in unreal.EditorAssetLibrary.list_assets(DEST, recursive=True)
              if not unreal.EditorAssetLibrary.save_asset(p, only_if_is_dirty=True)]
    if failed:
        # Typically a read-only file: lockable assets are writable only while locked (git lfs lock).
        raise RuntimeError(f"could not save {failed}; are the files locked (git lfs lock)?")
    log("done")


main()
