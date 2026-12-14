"""Color-region setup of the base body and the placeholder masters (spec §5, art style guide §2; FR-020, FR-022, FR-023, FR-025).

Idempotent (safe to run twice). Run with the editor closed. This script
rebuilds M_Placeholder / M_PlaceholderMasked when they lack the region parameters; rerun create_toon_materials.py afterwards
so M_ToonA / M_ToonA_Masked get the same parameters:
    ./Scripts/run_editor_script.ps1 Scripts/Editor/setup_region_materials.py
    ./Scripts/run_editor_script.ps1 Scripts/Editor/create_toon_materials.py
Items get their setup from import_item.py (AD_MATERIAL_ONLY=1 for existing ones).

Does:
    * M_Placeholder, M_PlaceholderMasked: Color x BaseColorTexture plus the color regions (ColorGroup, RegionMask, Region0..2Color),
      T_RegionMask_Default (all red = the whole surface is region 0)
    * MI_BodyA_Skin: ColorGroup = skin (CharacterData skin.tone)
    * MI_BodyA_Eyes: ColorGroup = eyes, RegionMask = T_BodyA_Eyes_M (R = left iris, G = right iris; the sclera keeps Color), from
      ArtSource/Placeholders/body_a_masks/ (Scripts/Blender/bake_placeholder_masks.py)
    * MI_BodyA_Underwear: untouched (ColorGroup 0, never tinted)
"""

import os
import sys

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import item_import_lib as lib  # noqa: E402
import placeholder_material  # noqa: E402

BODY_DIR = "/Game/AttiresDesire/Characters/Base/BodyA"
MATERIALS = f"{BODY_DIR}/Materials"
TEXTURES = f"{BODY_DIR}/Textures"
EYES_MASK_PNG = os.path.join(lib.REPO, "ArtSource", "Placeholders", "body_a_masks", "T_BodyA_Eyes_M.png")
AUTHOR = "Attire's Desire project (generated placeholder mask, Scripts/Blender/bake_placeholder_masks.py)"


def log(msg):
    unreal.log(f"[setup_region_materials] {msg}")


def tag_own(asset):
    for key, value in {"AD.License.Source": "Own", "AD.License.Author": AUTHOR}.items():
        unreal.EditorAssetLibrary.set_metadata_tag(asset, key, value)


def ensure_tagged(asset):
    if str(unreal.EditorAssetLibrary.get_metadata_tag(asset, "AD.License.Source")) != "Own":
        tag_own(asset)
        placeholder_material.save(asset)


def main():
    placeholder_material.ensure_master(False, rebuild=True)   # the graph is redrawn from this script every run (like create_toon_materials.py)
    placeholder_material.ensure_master(True, rebuild=True)
    default_mask = placeholder_material.ensure_default_mask()
    ensure_tagged(default_mask)

    skin = unreal.load_asset(f"{MATERIALS}/MI_BodyA_Skin")
    group = unreal.ItemImportLibrary.color_group_for_body_part("skin")
    log(f"MI_BodyA_Skin: group {group}, {'updated' if placeholder_material.set_region_setup(skin, group) else 'unchanged'}")

    mask_path = f"{TEXTURES}/T_BodyA_Eyes_M"
    if not unreal.EditorAssetLibrary.does_asset_exist(mask_path):
        mask = lib.import_texture(EYES_MASK_PNG, TEXTURES, "T_BodyA_Eyes_M", "M")
        tag_own(mask)
        lib.save(mask)
    mask = unreal.load_asset(mask_path)
    ensure_tagged(mask)
    eyes = unreal.load_asset(f"{MATERIALS}/MI_BodyA_Eyes")
    group = unreal.ItemImportLibrary.color_group_for_body_part("eyes")
    log(f"MI_BodyA_Eyes: group {group}, mask {mask.get_name()}, {'updated' if placeholder_material.set_region_setup(eyes, group, mask) else 'unchanged'}")
    log("done")


main()
