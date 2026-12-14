"""Imports the body hide regions of the placeholder items (spec §5.2, §10.2; FR-030).

Since M1 the items themselves come in through the manifest pipeline (Scripts/Editor/import_item.py, which runs the
Blender morph transfer step first); this script only imports the hide regions that build_placeholder_items.py writes.

Idempotent: re-running reimports the region FBX files over the existing assets and rewrites the license metadata.

Source: ArtSource/Placeholders/body_a_regions (built by Scripts/Blender/build_placeholder_items.py from body_a).
Run after Scripts/Editor/import_base_body.py; then import_item.py for the items and build_character_object.py.

Run in the editor (Python console, MCP) or headless:
    UnrealEditor-Cmd.exe AttiresDesire.uproject -run=pythonscript -script="Scripts/Editor/import_placeholder_items.py"

Creates the hide regions under /Game/AttiresDesire/Characters/Base/BodyA/Regions/SK_BodyA_Hide_<region>.
License records (FR-133): package metadata AD.License.* on the meshes.
"""

import json
import os
import sys

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import placeholder_material  # noqa: E402  (sibling module: M_Placeholder with skeletal/morph usage flags)

REPO = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
SOURCE = os.path.join(REPO, "ArtSource", "Placeholders")
BUILD_RECORD = os.path.join(SOURCE, "placeholders.build.json")
SKELETON_PATH = "/Game/AttiresDesire/Characters/Base/BodyA/SK_BodyA_Skeleton"
REGIONS_DEST = "/Game/AttiresDesire/Characters/Base/BodyA/Regions"
SKIN_MI_PATH = "/Game/AttiresDesire/Characters/Base/BodyA/Materials/MI_BodyA_Skin"
ITEMS_ROOT = "/Game/AttiresDesire/Items"

# ItemId -> slot, folder, placeholder color (sRGB) of the single color region.
ITEMS = {
    "hair_short_01": {"slot": unreal.ItemSlot.HAIR, "folder": "Hair", "color": (58, 38, 30)},
    "hair_ponytail_01": {"slot": unreal.ItemSlot.HAIR, "folder": "Hair", "color": (96, 62, 40)},
    "top_tank_01": {"slot": unreal.ItemSlot.TOP, "folder": "Top", "color": (77, 115, 179)},
}

AUTHOR = "Attire's Desire (generated placeholder, Scripts/Blender/build_placeholder_items.py, from the MakeHuman CC0 base mesh)"
LICENSE_TAGS = {
    "AD.License.Source": "MakeHuman",
    "AD.License.Author": AUTHOR,
    "AD.License.Spdx": "CC0-1.0",
    "AD.License.OriginUrl": "http://www.makehumancommunity.org/",
    "AD.License.TermsRef": "ArtSource/licenses/makehuman-cc0.md",
}


def log(msg):
    unreal.log(f"[import_placeholder_items] {msg}")


def save(asset):
    if not unreal.EditorAssetLibrary.save_loaded_asset(asset, only_if_is_dirty=False):
        raise RuntimeError(f"could not save {asset.get_path_name()}; is the file locked (git lfs lock)?")


def import_skeletal(fbx, dest, expected_name, skeleton):
    if not os.path.isfile(fbx):
        raise RuntimeError(f"{fbx} not found. Run Scripts/Blender/build_placeholder_items.py first.")
    pipeline = unreal.InterchangeGenericAssetsPipeline()
    mesh = pipeline.get_editor_property("mesh_pipeline")
    mesh.set_editor_property("import_static_meshes", False)
    mesh.set_editor_property("import_skeletal_meshes", True)
    mesh.set_editor_property("import_morph_targets", True)
    mesh.set_editor_property("create_physics_asset", False)
    mesh.set_editor_property("build_nanite", False)  # CLAUDE.md §7
    pipeline.get_editor_property("material_pipeline").set_editor_property("import_materials", False)
    pipeline.get_editor_property("animation_pipeline").set_editor_property("import_animations", False)
    pipeline.set_editor_property("reimport_strategy", unreal.ReimportStrategyFlags.APPLY_PIPELINE_PROPERTIES)

    task = unreal.AssetImportTask()
    task.filename = fbx
    task.destination_path = dest
    task.automated = True
    task.replace_existing = True
    task.save = False
    task.set_editor_property("options", pipeline)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])

    path = f"{dest}/{expected_name}"
    asset = unreal.load_asset(path)
    if not isinstance(asset, unreal.SkeletalMesh):
        raise RuntimeError(f"import did not produce {path} (got {task.get_editor_property('imported_object_paths')})")
    # Interchange ignores the pipeline's Skeleton option for scripted imports (UE 5.8) and creates a
    # skeleton per mesh; switch to the body skeleton (bone trees checked) and drop the generated one.
    if not unreal.BodyAssetLibrary.assign_skeleton(asset, skeleton):
        raise RuntimeError(f"{path} does not fit {SKELETON_PATH} (see LogADEditor)")
    # Interchange also creates a physics asset per mesh even with create_physics_asset off; items and
    # regions follow the body's physics, so drop the reference (the asset is deleted afterwards).
    asset.set_editor_property("physics_asset", None)
    return asset


def delete_interchange_leftovers(dest, keep):
    """Interchange creates materials named after the FBX slots and a skeleton/physics asset per import
    even when they're not used; the items use MI_ instances and the body skeleton."""
    for path in unreal.EditorAssetLibrary.list_assets(dest, recursive=False):
        name = path.split("/")[-1].split(".")[0]
        if name not in keep:
            unreal.EditorAssetLibrary.delete_asset(path)
            log(f"deleted unused {path}")



def assign_single_material(mesh, mi):
    materials = list(mesh.get_editor_property("materials"))
    if len(materials) != 1:
        raise RuntimeError(f"{mesh.get_name()} has {len(materials)} material slots, expected 1")
    materials[0].set_editor_property("material_interface", mi)
    mesh.set_editor_property("materials", materials)



def write_license_tags(asset):
    for key, value in LICENSE_TAGS.items():
        unreal.EditorAssetLibrary.set_metadata_tag(asset, key, value)





def import_regions(skeleton, record):
    skin = unreal.load_asset(SKIN_MI_PATH)
    keep = set()
    for region, rec in record["regions"].items():
        name = rec["mesh"]
        mesh = import_skeletal(os.path.join(SOURCE, "body_a_regions", f"{name}.fbx"), REGIONS_DEST, name, skeleton)
        assign_single_material(mesh, skin)
        write_license_tags(mesh)
        save(mesh)
        keep.add(name)
        log(f"region {region}: {name} ({rec['body_skin_faces']} body skin faces)")
    delete_interchange_leftovers(REGIONS_DEST, keep)


def main():
    with open(BUILD_RECORD, encoding="utf-8") as f:
        record = json.load(f)
    skeleton = unreal.load_asset(SKELETON_PATH)
    if skeleton is None:
        raise RuntimeError(f"{SKELETON_PATH} missing: run Scripts/Editor/import_base_body.py first")
    import_regions(skeleton, record)
    log("done")


main()
