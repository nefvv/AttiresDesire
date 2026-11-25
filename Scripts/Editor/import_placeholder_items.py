"""Imports the M0 placeholder items and body hide regions (spec §5.2, §5.4, §10.2; FR-025, FR-026, FR-133).

Idempotent: re-running reimports the FBX files over the existing assets, regenerates LOD1, rewrites
the material instances, item definitions and license metadata, then saves.

Source: ArtSource/Placeholders/ (built by Scripts/Blender/build_placeholder_items.py from body_a).
Run after Scripts/Editor/import_base_body.py; then run Scripts/Editor/build_character_object.py.

Run in the editor (Python console, MCP) or headless:
    UnrealEditor-Cmd.exe AttiresDesire.uproject -run=pythonscript -script="Scripts/Editor/import_placeholder_items.py"

Creates, per item, under /Game/AttiresDesire/Items/<Slot>/<ItemId>/:
    SK_<Name>        skinned to SK_BodyA_Skeleton, morph targets weight/chest _min/_max, LOD0 + LOD1 (50 %)
    MI_<Name>        placeholder color until the toon materials (D16)
    DA_<ItemId>      UItemDefinition (slot, mesh, HidesBodyRegions, license record)
and the hide regions under /Game/AttiresDesire/Characters/Base/BodyA/Regions/SK_BodyA_Hide_<region>.
License records (FR-133): package metadata AD.License.* on meshes, UItemDefinition.License on items.
"""

import json
import os

import unreal

REPO = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
SOURCE = os.path.join(REPO, "ArtSource", "Placeholders")
BUILD_RECORD = os.path.join(SOURCE, "placeholders.build.json")
SKELETON_PATH = "/Game/AttiresDesire/Characters/Base/BodyA/SK_BodyA_Skeleton"
REGIONS_DEST = "/Game/AttiresDesire/Characters/Base/BodyA/Regions"
SKIN_MI_PATH = "/Game/AttiresDesire/Characters/Base/BodyA/Materials/MI_BodyA_Skin"
ITEMS_ROOT = "/Game/AttiresDesire/Items"
PARENT_MATERIAL = "/Engine/BasicShapes/BasicShapeMaterial"
# An item must carry every body slider morph that moves it (spec §5.2 approach 2). Unreal drops
# morph targets that move no vertex, so morphs whose Blender delta is below this are not required.
MORPH_REQUIRED_DELTA_CM = 0.01

LOD1_TRIANGLES = 0.5   # spec §7.3
LOD1_SCREEN_SIZE = 0.3  # same as SK_BodyA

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


def ensure_material_instance(dest, name, color):
    path = f"{dest}/{name}"
    mi = unreal.load_asset(path) if unreal.EditorAssetLibrary.does_asset_exist(path) else None
    if mi is None:
        mi = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            name, dest, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    unreal.MaterialEditingLibrary.set_material_instance_parent(mi, unreal.load_asset(PARENT_MATERIAL))
    linear = unreal.Color(r=color[0], g=color[1], b=color[2], a=255)
    unreal.MaterialEditingLibrary.set_material_instance_vector_parameter_value(
        mi, "Color", unreal.MathLibrary.conv_color_to_linear_color(linear))
    save(mi)
    return mi


def assign_single_material(mesh, mi):
    materials = list(mesh.get_editor_property("materials"))
    if len(materials) != 1:
        raise RuntimeError(f"{mesh.get_name()} has {len(materials)} material slots, expected 1")
    materials[0].set_editor_property("material_interface", mi)
    mesh.set_editor_property("materials", materials)


def check_morphs(mesh, rec):
    names = {str(n) for n in mesh.get_all_morph_target_names()}
    required = {k for k, d in rec["shape_key_max_delta_cm"].items() if d >= MORPH_REQUIRED_DELTA_CM}
    missing = sorted(required - names)
    if missing:
        raise RuntimeError(f"{mesh.get_name()} lacks the body slider morphs {missing} (spec §5.2 approach 2)")
    return sorted(names)


def write_license_tags(asset):
    for key, value in LICENSE_TAGS.items():
        unreal.EditorAssetLibrary.set_metadata_tag(asset, key, value)


def license_record():
    lic = unreal.AssetLicense()
    lic.set_editor_property("source", unreal.AssetSource.MAKE_HUMAN)
    lic.set_editor_property("author", AUTHOR)
    lic.set_editor_property("spdx", LICENSE_TAGS["AD.License.Spdx"])
    lic.set_editor_property("origin_url", LICENSE_TAGS["AD.License.OriginUrl"])
    lic.set_editor_property("terms_ref", LICENSE_TAGS["AD.License.TermsRef"])
    return lic


def ensure_item_definition(dest, item_id, spec, record, mesh):
    name = f"DA_{item_id}"
    path = f"{dest}/{name}"
    item = unreal.load_asset(path) if unreal.EditorAssetLibrary.does_asset_exist(path) else None
    if item is None:
        factory = unreal.DataAssetFactory()
        factory.set_editor_property("data_asset_class", unreal.ItemDefinition)
        item = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, dest, unreal.ItemDefinition, factory)
    region = unreal.ColorRegion()
    region.set_editor_property("name", "main")
    region.set_editor_property("default_color", unreal.Color(r=spec["color"][0], g=spec["color"][1], b=spec["color"][2], a=255))
    item.set_editor_property("item_id", item_id)
    item.set_editor_property("slot", spec["slot"])
    item.set_editor_property("compatible_bases", ["body_a"])
    item.set_editor_property("mesh", mesh)
    item.set_editor_property("color_regions", [region])
    item.set_editor_property("hides_body_regions", record.get("hides_body_regions", []))
    item.set_editor_property("tags", ["placeholder"])
    item.set_editor_property("license", license_record())
    save(item)
    return item


def import_items(skeleton, record):
    for item_id, spec in ITEMS.items():
        rec = record["items"][item_id]
        dest = f"{ITEMS_ROOT}/{spec['folder']}/{item_id}"
        mesh_name = rec["mesh"]
        mi_name = "MI_" + mesh_name[len("SK_"):]
        mesh = import_skeletal(os.path.join(SOURCE, item_id, f"{mesh_name}.fbx"), dest, mesh_name, skeleton)
        morphs = check_morphs(mesh, rec)
        if not unreal.BodyAssetLibrary.generate_reduced_lod(mesh, 1, LOD1_TRIANGLES, LOD1_SCREEN_SIZE):
            raise RuntimeError(f"could not generate LOD1 for {mesh_name}")
        assign_single_material(mesh, ensure_material_instance(dest, mi_name, spec["color"]))
        write_license_tags(mesh)
        save(mesh)
        ensure_item_definition(dest, item_id, spec, rec, mesh)
        delete_interchange_leftovers(dest, {mesh_name, mi_name, f"DA_{item_id}"})
        lods = unreal.get_editor_subsystem(unreal.SkeletalMeshEditorSubsystem).get_lod_count(mesh)
        log(f"{item_id}: {mesh_name} ({rec['triangles']} triangles in Blender, {lods} LODs, morphs {morphs}), hides {rec.get('hides_body_regions', [])}")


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
    import_items(skeleton, record)
    log("done")


main()
