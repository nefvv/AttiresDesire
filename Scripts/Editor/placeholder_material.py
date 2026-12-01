"""Placeholder master materials for body, item and look-test material instances (until the toon materials, D16).

Engine materials like /Engine/BasicShapes/BasicShapeMaterial can't carry the usage flags our meshes
need, and the editor only sets missing flags on the fly for saved meshes: Mutable's generated
(transient) meshes then render with the default material ("Material with missing usage flag was
applied to skeletal mesh /Engine/Transient..."). M_Placeholder (opaque) and M_PlaceholderMasked
(cut-out by the texture's alpha) are project materials with the flags set (USAGE_FLAGS), used as
parents by every placeholder material instance.

Parameters (shared with the toon materials, ToonMaterials:: in C++): Color (vector) x BaseColorTexture
(texture, default white).

As a module (import scripts): ensure_master(masked=False), ensure_instance(dest, name, linear_color,
texture=None, masked=False).
As a script (idempotent): creates/updates both masters and reparents every material instance under
/Game/AttiresDesire whose parent is BasicShapeMaterial:
    ./Scripts/run_editor_script.ps1 Scripts/Editor/placeholder_material.py
"""

import unreal

MASTER_DIR = "/Game/AttiresDesire/Materials"
MASTER_NAME = "M_Placeholder"
MASKED_NAME = "M_PlaceholderMasked"
MASTER_PATH = f"{MASTER_DIR}/{MASTER_NAME}"
LEGACY_PARENT = "/Engine/BasicShapes/BasicShapeMaterial"
COLOR_PARAMETER = "Color"
TEXTURE_PARAMETER = "BaseColorTexture"
WHITE = "/Engine/EngineResources/WhiteSquareTexture"

# Everything a character material is rendered with: skinned meshes (body, items, Mutable's generated
# mesh) with morph targets (body slider morphs). Keep in sync with CharacterMaterials::RequiredUsages (C++ test).
USAGE_FLAGS = (unreal.MaterialUsage.MATUSAGE_SKELETAL_MESH, unreal.MaterialUsage.MATUSAGE_MORPH_TARGETS)
USAGE_PROPERTIES = ("used_with_skeletal_mesh", "used_with_morph_targets")


def log(msg):
    unreal.log(f"[placeholder_material] {msg}")


def save(asset):
    if not unreal.EditorAssetLibrary.save_loaded_asset(asset, only_if_is_dirty=False):
        raise RuntimeError(f"could not save {asset.get_path_name()}; is the file locked (git lfs lock)?")


def _build_graph(mat, masked):
    mel = unreal.MaterialEditingLibrary
    mel.delete_all_material_expressions(mat)
    color = mel.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -600, -100)
    color.set_editor_property("parameter_name", COLOR_PARAMETER)
    color.set_editor_property("default_value", unreal.LinearColor(0.5, 0.5, 0.5, 1.0))
    tex = mel.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, -600, 100)
    tex.set_editor_property("parameter_name", TEXTURE_PARAMETER)
    tex.set_editor_property("texture", unreal.load_asset(WHITE))
    mul = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -300, 0)
    mel.connect_material_expressions(color, "", mul, "A")
    mel.connect_material_expressions(tex, "RGB", mul, "B")
    mel.connect_material_property(mul, "", unreal.MaterialProperty.MP_BASE_COLOR)
    rough = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -300, 250)
    rough.set_editor_property("r", 0.7)
    mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    if masked:
        mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
        mel.connect_material_property(tex, "A", unreal.MaterialProperty.MP_OPACITY_MASK)


def ensure_master(masked=False):
    mel = unreal.MaterialEditingLibrary
    name = MASKED_NAME if masked else MASTER_NAME
    path = f"{MASTER_DIR}/{name}"
    changed = False
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        mat = unreal.load_asset(path)
    else:
        mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, MASTER_DIR, unreal.Material, unreal.MaterialFactoryNew())
        changed = True
    if TEXTURE_PARAMETER not in [str(n) for n in mel.get_texture_parameter_names(mat)]:
        _build_graph(mat, masked)
        changed = True
    for usage, prop in zip(USAGE_FLAGS, USAGE_PROPERTIES):
        if not mat.get_editor_property(prop):
            mel.set_material_usage(mat, usage)
            changed = True
    if changed:
        mel.recompile_material(mat)
        save(mat)
        log(f"updated {path} (Color x {TEXTURE_PARAMETER}, usage flags: {', '.join(USAGE_PROPERTIES)})")
    return mat


def ensure_instance(dest, name, color, texture=None, masked=False):
    """Material instance dest/name of M_Placeholder(Masked) with Color = color (LinearColor) and an
    optional BaseColorTexture. Saves only when changed."""
    path = f"{dest}/{name}"
    mel = unreal.MaterialEditingLibrary
    changed = False
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        mi = unreal.load_asset(path)
    else:
        mi = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            name, dest, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        changed = True
    master = ensure_master(masked)
    if mi.get_editor_property("parent") != master:
        mel.set_material_instance_parent(mi, master)
        changed = True
    current = mel.get_material_instance_vector_parameter_value(mi, COLOR_PARAMETER)
    if not all(abs(getattr(current, c) - getattr(color, c)) < 1e-4 for c in ("r", "g", "b", "a")):
        mel.set_material_instance_vector_parameter_value(mi, COLOR_PARAMETER, color)
        changed = True
    if texture is not None and mel.get_material_instance_texture_parameter_value(mi, TEXTURE_PARAMETER) != texture:
        mel.set_material_instance_texture_parameter_value(mi, TEXTURE_PARAMETER, texture)
        changed = True
    if changed:
        save(mi)
    return mi


def reparent_legacy_instances():
    """Moves existing instances from BasicShapeMaterial to M_Placeholder, keeping their Color."""
    master = ensure_master()
    ensure_master(masked=True)
    mel = unreal.MaterialEditingLibrary
    moved = []
    for path in unreal.EditorAssetLibrary.list_assets("/Game/AttiresDesire", recursive=True):
        asset = unreal.load_asset(path)
        if not isinstance(asset, unreal.MaterialInstanceConstant):
            continue
        parent = asset.get_editor_property("parent")
        if parent is None or parent.get_path_name().split(".")[0] != LEGACY_PARENT:
            continue
        color = mel.get_material_instance_vector_parameter_value(asset, COLOR_PARAMETER)
        mel.set_material_instance_parent(asset, master)
        mel.set_material_instance_vector_parameter_value(asset, COLOR_PARAMETER, color)
        save(asset)
        moved.append(asset.get_name())
    log(f"reparented to {MASTER_NAME}: {moved or 'none'}")


if __name__ == "__main__":
    reparent_legacy_instances()
