"""Imports an item from ArtSource into the project (spec §10.2; NFR-061, FR-133, FR-135).

Idempotent: re-running reimports the assets over the existing ones and rewrites the item definition.
Everything the item needs is in its manifest `ArtSource/**/<ItemId>/item.json` (folder name = ItemId):

    {
      "itemId": "top_tank_01", "slot": "Top", "accessorySlot": "None", "compatibleBases": ["body_a"],
      "mesh": "SK_Top_Tank01.fbx",                         # FBX next to the manifest, skinned to the base skeleton + body slider morphs
      "textures": [ {"file": "T_Top_Tank01_BC.png", "use": "BC"}, {"file": "T_Top_Tank01_M.png", "use": "M"} ],   # optional; BC = base color, M = region mask, N = normal
      "colorRegions": [ {"name": "main", "color": "#4D73B3"} ],   # 1-3 for outfit items and accessories (FR-026)
      "hidesBodyRegions": ["torso"], "tags": ["placeholder"],
      "slotFallback": false, "retired": false, "replacedBy": "",
      "morphSource": "SK_Top_Tank01.src.fbx",                    # optional: draft FBX (skinned to the base skeleton, no shape keys); the import first runs the
                                                                  # Blender morph transfer step (Scripts/Blender/transfer_body_morphs.py, spec §5.2) which writes "mesh"
                                                                  # with every body slider morph (needs Blender 5.x: $env:AD_BLENDER or the default install folder)
      "requiredMorphs": ["weight_min", "weight_max"],            # optional: morphs that must exist on the imported mesh (added automatically from the transfer step)
      "license": { "source": "Own|MakeHuman|OpenSource|AIGenerated|Commissioned|Bought", "author": "...", "spdx": "...",
                   "attribution": "...", "originUrl": "...", "generator": "...", "termsRef": "ArtSource/licenses/<file>", "createdAt": "YYYY-MM-DD" }
    }

The import FAILS (nothing is written) when the license record is missing or incomplete (same rules as the license
validator: CC-BY needs attribution, AI-generated needs generator + terms, NC/ND never, ...), and afterwards when the
item violates a validator rule (budgets, naming, ...); the failing item's assets are then left for inspection.

Select what to import with environment variables (the editor must be closed):
    $env:AD_ITEM = "top_tank_01"            # an ItemId or a path to an item.json; unset = every manifest under ArtSource/
    $env:AD_DEFINITION_ONLY = "1"           # only (re)write DA_<ItemId> from the manifest on the existing assets (migration), no mesh / texture import
    $env:AD_MATERIAL_ONLY = "1"             # keep the imported mesh; (re)import the textures, set up MI_<Name> (color group, region mask) and rewrite DA_<ItemId>
    ./Scripts/run_editor_script.ps1 Scripts/Editor/import_item.py
Afterwards: ./Scripts/run_editor_script.ps1 Scripts/Editor/build_character_object.py (CO_Character is generated from the item definitions, D32),
bump [AttiresDesire.Catalog] Version in Config/DefaultGame.ini, commit Schema/item-ids.json.

Creates under /Game/AttiresDesire/Items/<Slot>/<ItemId>/: SK_<Name> (LOD0 + LOD1 50 %), MI_<Name>, T_<Name>_<Use>, DA_<ItemId>.
MI_<Name> gets the color-region setup (spec §5): ColorGroup = the group of the item's slot (C++ CharacterColors::GroupForSlot, via
UItemImportLibrary) and RegionMask = the "M" texture (R/G/B = color region 0/1/2, one region per `colorRegions` entry).
Thumbnails are not rendered here (needs a GPU; the thumbnail tool comes with the creator UI, FR-032).
"""

import os
import sys

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import item_import_lib as lib  # noqa: E402
import placeholder_material  # noqa: E402


def expected_names(item_id):
    parts = item_id.split("_")
    number = parts.pop()
    stem = parts[0].capitalize() + (("_" + "".join(p.capitalize() for p in parts[1:])) if len(parts) > 1 else "") + number
    return "SK_" + stem, "MI_" + stem, "T_" + stem


def ensure_definition(dest, manifest, lic, mesh):
    item_id = manifest["itemId"]
    name = f"DA_{item_id}"
    path = f"{dest}/{name}"
    item = unreal.load_asset(path) if unreal.EditorAssetLibrary.does_asset_exist(path) else None
    if item is None:
        factory = unreal.DataAssetFactory()
        factory.set_editor_property("data_asset_class", unreal.ItemDefinition)
        item = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, dest, unreal.ItemDefinition, factory)
    regions = []
    for r in manifest.get("colorRegions", []):
        region = unreal.ColorRegion()
        region.set_editor_property("name", r["name"])
        region.set_editor_property("default_color", lib.hex_color(r["color"]))
        regions.append(region)
    item.set_editor_property("item_id", item_id)
    item.set_editor_property("slot", lib.enum_value(unreal.ItemSlot, manifest["slot"], "slot"))
    item.set_editor_property("accessory_slot", lib.enum_value(unreal.AccessorySlot, manifest.get("accessorySlot", "None"), "accessory slot"))
    item.set_editor_property("compatible_bases", manifest["compatibleBases"])
    if mesh is not None:
        item.set_editor_property("mesh", mesh)
    item.set_editor_property("color_regions", regions)
    item.set_editor_property("hides_body_regions", manifest.get("hidesBodyRegions", []))
    item.set_editor_property("tags", manifest.get("tags", []))
    item.set_editor_property("license", lic)
    item.set_editor_property("slot_fallback", bool(manifest.get("slotFallback", False)))
    item.set_editor_property("retired", bool(manifest.get("retired", False)))
    item.set_editor_property("replaced_by", manifest.get("replacedBy", ""))
    return item


def setup_material(manifest, dest, mi_name, t_stem, lic, keep):
    """Imports the manifest's textures and creates / updates MI_<Name>: Color = first region, BaseColorTexture (BC),
    ColorGroup of the slot and RegionMask (M). Adds the texture names to keep."""
    base_texture = None
    mask_texture = None
    for tex in manifest.get("textures", []):
        tname = f"{t_stem}_{tex['use']}"
        texture = lib.import_texture(os.path.join(manifest["_dir"], tex["file"]), dest, tname, tex["use"])
        lib.write_license_tags(texture, lic)
        lib.save(texture)
        keep.add(tname)
        if tex["use"] == "BC":
            base_texture = texture
        elif tex["use"] == "M":
            mask_texture = texture
    first = manifest["colorRegions"][0]["color"] if manifest.get("colorRegions") else "#808080"
    linear = unreal.MathLibrary.conv_color_to_linear_color(lib.hex_color(first))
    mi = placeholder_material.ensure_instance(dest, mi_name, linear, base_texture) if base_texture else placeholder_material.ensure_instance(dest, mi_name, linear)
    group = unreal.ItemImportLibrary.color_group_for_item(
        lib.enum_value(unreal.ItemSlot, manifest["slot"], "slot"),
        lib.enum_value(unreal.AccessorySlot, manifest.get("accessorySlot", "None"), "accessory slot"))
    placeholder_material.set_region_setup(mi, group, mask_texture)
    return mi


def import_one(manifest_path, definition_only, material_only=False):
    manifest = lib.load_manifest(manifest_path)
    item_id = manifest["itemId"]
    lic = lib.license_record(manifest)            # fails before anything is written
    slot_folder = manifest["slot"]
    dest = f"{lib.ITEMS_ROOT}/{slot_folder}/{item_id}"
    sk_name, mi_name, t_stem = expected_names(item_id)
    mesh = None

    if definition_only:
        path = f"{dest}/DA_{item_id}"
        if not unreal.EditorAssetLibrary.does_asset_exist(path):
            raise RuntimeError(f"{path} does not exist: run without AD_DEFINITION_ONLY first")
        existing = unreal.load_asset(path)
        mesh = existing.get_editor_property("mesh")
        item = ensure_definition(dest, manifest, lic, None)
    elif material_only:
        path = f"{dest}/DA_{item_id}"
        if not unreal.EditorAssetLibrary.does_asset_exist(path):
            raise RuntimeError(f"{path} does not exist: run without AD_MATERIAL_ONLY first")
        mesh = unreal.load_asset(path).get_editor_property("mesh")
        keep = {sk_name, mi_name, f"DA_{item_id}"}
        setup_material(manifest, dest, mi_name, t_stem, lic, keep)
        item = ensure_definition(dest, manifest, lic, None)
    else:
        if "mesh" not in manifest:
            raise RuntimeError(f"{item_id}: manifest has no 'mesh'")
        bases = manifest["compatibleBases"]
        skeleton = unreal.load_asset(lib.SKELETON_PATH.format(stem=lib.base_stem(bases[0])))
        if skeleton is None:
            raise RuntimeError(f"skeleton of base '{bases[0]}' missing: import the base body first")
        carried = lib.run_morph_transfer(manifest)
        mesh = lib.import_skeletal(os.path.join(manifest["_dir"], manifest["mesh"]), dest, sk_name, skeleton)
        names = {str(n) for n in mesh.get_all_morph_target_names()}
        missing = sorted((set(manifest.get("requiredMorphs", [])) | set(carried)) - names)
        if missing:
            raise RuntimeError(f"{item_id}: mesh lacks the body slider morphs {missing} (spec §5.2)")
        if not unreal.BodyAssetLibrary.generate_reduced_lod(mesh, 1, lib.LOD1_TRIANGLES, lib.LOD1_SCREEN_SIZE):
            raise RuntimeError(f"could not generate LOD1 for {sk_name}")
        keep = {sk_name, mi_name, f"DA_{item_id}"}
        mi = setup_material(manifest, dest, mi_name, t_stem, lic, keep)
        materials = list(mesh.get_editor_property("materials"))
        for m in materials:
            m.set_editor_property("material_interface", mi)
        mesh.set_editor_property("materials", materials)
        lib.write_license_tags(mesh, lic)
        lib.save(mesh)
        item = ensure_definition(dest, manifest, lic, mesh)
        lib.delete_unlisted(dest, keep)

    if mesh is not None and not unreal.ItemImportLibrary.refresh_stats(item):
        raise RuntimeError(f"{item_id}: could not measure the mesh")
    lib.save(item)

    return item


def check_and_register(item):
    """Validator rules after everything is written (catalog-wide rules need all items of the batch saved first)."""
    item_id = str(item.get_editor_property("item_id"))
    problems = [p for p in unreal.ItemImportLibrary.check_item(item) if not p.startswith("warning: ")]
    if problems:
        raise RuntimeError(f"{item_id}: validator rules violated (spec §10.4): " + "; ".join(problems))
    if not unreal.ItemImportLibrary.add_to_ledger(item_id):
        raise RuntimeError("could not write Schema/item-ids.json")
    stats = item.get_editor_property("stats")
    lib.log(f"{item_id}: ok, {stats.get_editor_property('triangles')} triangles, "
            f"{stats.get_editor_property('sections')} sections, {stats.get_editor_property('lod_count')} LODs")


def main():
    selector = os.environ.get("AD_ITEM", "")
    definition_only = os.environ.get("AD_DEFINITION_ONLY", "") == "1"
    manifests = lib.find_manifests(selector)
    if not manifests:
        raise RuntimeError("no item.json manifests found under ArtSource/")
    material_only = os.environ.get("AD_MATERIAL_ONLY", "") == "1"
    items = [import_one(path, definition_only, material_only) for path in manifests]
    for item in items:
        check_and_register(item)
    lib.log("done")


main()
