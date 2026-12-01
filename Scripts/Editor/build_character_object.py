"""Builds and compiles the Mutable Customizable Object CO_Character (spec §5, D17/D18; NFR-061).

Idempotent: the whole graph is regenerated from the item definitions by UCharacterObjectBuilder
(ADEditor, C++), then compiled and saved. Re-run after adding, changing or retiring an item.

Inputs: SK_BodyA, the hide regions in BodyA/Regions (SK_BodyA_Hide_<region>), every UItemDefinition
under /Game/AttiresDesire/Items. Run after Scripts/Editor/import_placeholder_items.py.

Run in the editor (Python console, MCP) or headless:
    UnrealEditor-Cmd.exe AttiresDesire.uproject -run=pythonscript -script="Scripts/Editor/build_character_object.py"
"""

import unreal

CO_DIR = "/Game/AttiresDesire/Characters/Base"
CO_NAME = "CO_Character"
BODY_PATH = "/Game/AttiresDesire/Characters/Base/BodyA/SK_BodyA"
REGIONS_DIR = "/Game/AttiresDesire/Characters/Base/BodyA/Regions"
REGION_PREFIX = "SK_BodyA_Hide_"
ITEMS_ROOT = "/Game/AttiresDesire/Items"

# Body material slots whose faces are removed under items (never the underwear, FR-125).
HIDEABLE_BODY_SLOTS = ["M_BodyA_Skin"]
# Default item per slot; slots without one start empty (M0: the base look has short hair, no top).
DEFAULT_ITEMS = ["hair_short_01"]


def log(msg):
    unreal.log(f"[build_character_object] {msg}")


def load_regions():
    regions = {}
    for path in unreal.EditorAssetLibrary.list_assets(REGIONS_DIR, recursive=False):
        asset = unreal.load_asset(path)
        if isinstance(asset, unreal.SkeletalMesh) and asset.get_name().startswith(REGION_PREFIX):
            regions[asset.get_name()[len(REGION_PREFIX):]] = asset
    return regions


def load_items():
    registry = unreal.AssetRegistryHelpers.get_asset_registry()
    found = registry.get_assets_by_path(ITEMS_ROOT, recursive=True)
    items = []
    for data in found:
        asset = data.get_asset()
        if isinstance(asset, unreal.ItemDefinition):
            items.append(asset)
    return sorted(items, key=lambda i: str(i.get_editor_property("item_id")))


def open_or_create_object():
    path = f"{CO_DIR}/{CO_NAME}"
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        return unreal.load_asset(path)
    log(f"creating {path}")
    return unreal.AssetToolsHelpers.get_asset_tools().create_asset(
        CO_NAME, CO_DIR, unreal.CustomizableObject, unreal.CustomizableObjectFactory())


def result(value):
    """UFUNCTIONs with out parameters return (return value, out...) in Python."""
    return value if isinstance(value, tuple) else (value, "")


def main():
    body = unreal.load_asset(BODY_PATH)
    if body is None:
        raise RuntimeError("SK_BodyA missing: run Scripts/Editor/import_base_body.py first")
    items = load_items()
    if not items:
        raise RuntimeError("no item definitions found: run Scripts/Editor/import_placeholder_items.py first")
    regions = load_regions()
    log(f"items: {[str(i.get_editor_property('item_id')) for i in items]}, regions: {sorted(regions)}")

    spec = unreal.CharacterObjectSpec()
    spec.set_editor_property("body_mesh", body)
    spec.set_editor_property("hideable_body_slots", HIDEABLE_BODY_SLOTS)
    spec.set_editor_property("hide_regions", regions)
    spec.set_editor_property("items", items)
    spec.set_editor_property("default_items", DEFAULT_ITEMS)

    co = open_or_create_object()
    ok, report = result(unreal.CharacterObjectBuilder.build(co, spec))
    for line in str(report).splitlines():
        log(line)
    if not ok:
        raise RuntimeError("building the CO_Character graph failed (see above)")

    ok, report = result(unreal.CharacterObjectBuilder.compile(co))
    for line in str(report).splitlines():
        log(line)
    if not ok:
        raise RuntimeError("compiling CO_Character failed (see LogMutable above)")

    if not unreal.EditorAssetLibrary.save_loaded_asset(co, only_if_is_dirty=False):
        raise RuntimeError(f"could not save {co.get_path_name()}; is the file locked (git lfs lock)?")
    log("done")


main()
