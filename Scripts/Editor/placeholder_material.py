"""Placeholder master materials for body, item and look-test material instances (until the toon materials, D16).

Engine materials like /Engine/BasicShapes/BasicShapeMaterial can't carry the usage flags our meshes
need, and the editor only sets missing flags on the fly for saved meshes: Mutable's generated
(transient) meshes then render with the default material ("Material with missing usage flag was
applied to skeletal mesh /Engine/Transient..."). M_Placeholder (opaque) and M_PlaceholderMasked
(cut-out by the texture's alpha) are project materials with the flags set (USAGE_FLAGS), used as
parents by every placeholder material instance.

Parameters (shared with the toon materials, ToonMaterials:: / CharacterColors:: in C++): Color (vector) x
BaseColorTexture (texture, default white), and the color regions (spec §5, art style guide §2):
ColorGroup (scalar, which part of CharacterData colors the material), RegionMask (texture, R/G/B = region
0/1/2, default T_RegionMask_Default = all red) and Region0Color..Region2Color (vector, alpha 1 = set; the
runtime writes them). tint = Color, then per region lerp(tint, RegionNColor, mask.channel * alpha).

As a module (import scripts): ensure_master(masked=False, rebuild=False; rebuild redraws the graph), ensure_instance(dest, name, linear_color,
texture=None, masked=False).
As a script (idempotent): creates/updates both masters and reparents every material instance under
/Game/AttiresDesire whose parent is BasicShapeMaterial:
    ./Scripts/run_editor_script.ps1 Scripts/Editor/placeholder_material.py
"""

import os
import struct
import tempfile
import zlib

import unreal

MASTER_DIR = "/Game/AttiresDesire/Materials"
MASTER_NAME = "M_Placeholder"
MASKED_NAME = "M_PlaceholderMasked"
MASTER_PATH = f"{MASTER_DIR}/{MASTER_NAME}"
LEGACY_PARENT = "/Engine/BasicShapes/BasicShapeMaterial"
COLOR_PARAMETER = "Color"
TEXTURE_PARAMETER = "BaseColorTexture"
WHITE = "/Engine/EngineResources/WhiteSquareTexture"
GROUP_PARAMETER = "ColorGroup"
MASK_PARAMETER = "RegionMask"
REGION_PARAMETERS = ("Region0Color", "Region1Color", "Region2Color")
DEFAULT_MASK_NAME = "T_RegionMask_Default"
DEFAULT_MASK_PATH = f"{MASTER_DIR}/{DEFAULT_MASK_NAME}"

# Everything a character material is rendered with: skinned meshes (body, items, Mutable's generated
# mesh) with morph targets (body slider morphs). Keep in sync with CharacterMaterials::RequiredUsages (C++ test).
USAGE_FLAGS = (unreal.MaterialUsage.MATUSAGE_SKELETAL_MESH, unreal.MaterialUsage.MATUSAGE_MORPH_TARGETS)
USAGE_PROPERTIES = ("used_with_skeletal_mesh", "used_with_morph_targets")


def log(msg):
    unreal.log(f"[placeholder_material] {msg}")


def save(asset):
    if not unreal.EditorAssetLibrary.save_loaded_asset(asset, only_if_is_dirty=False):
        raise RuntimeError(f"could not save {asset.get_path_name()}; is the file locked (git lfs lock)?")


def _png_bytes(width, height, rgb):
    """A solid-color RGB PNG (no imaging library in Unreal's Python)."""
    raw = b"".join(b"\x00" + bytes(rgb) * width for _ in range(height))

    def chunk(kind, data):
        body = kind + data
        return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body) & 0xFFFFFFFF)

    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b""))


def set_mask_import_settings(tex):
    """Region masks are linear data (art style guide §2)."""
    tex.set_editor_property("srgb", False)
    tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
    tex.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_FROM_TEXTURE_GROUP)


def ensure_default_mask():
    """T_RegionMask_Default: 4x4, red everywhere = the whole surface is region 0 (default of RegionMask)."""
    if unreal.EditorAssetLibrary.does_asset_exist(DEFAULT_MASK_PATH):
        return unreal.load_asset(DEFAULT_MASK_PATH)
    png = os.path.join(tempfile.gettempdir(), f"{DEFAULT_MASK_NAME}.png")
    with open(png, "wb") as f:
        f.write(_png_bytes(4, 4, (255, 0, 0)))
    task = unreal.AssetImportTask()
    task.filename = png
    task.destination_path = MASTER_DIR
    task.destination_name = DEFAULT_MASK_NAME
    task.automated = True
    task.replace_existing = True
    task.save = False
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    tex = unreal.load_asset(DEFAULT_MASK_PATH)
    if not isinstance(tex, unreal.Texture2D):
        raise RuntimeError("could not import the default region mask")
    set_mask_import_settings(tex)
    save(tex)
    return tex


def add_region_tint(mat, color, x, y):
    """Adds the region nodes next to the Color parameter node and returns the node that outputs the tint (rgb).
    tint = Color; tint = lerp(tint, RegionNColor.rgb, RegionMask.<channel N> * RegionNColor alpha). The material's
    BaseColorTexture multiplies it afterwards. ColorGroup is routed through the node so the parameter stays in the graph."""
    mel = unreal.MaterialEditingLibrary
    mask = mel.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, x, y + 200)
    mask.set_editor_property("parameter_name", MASK_PARAMETER)
    mask.set_editor_property("texture", ensure_default_mask())
    mask.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)
    group = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, x, y + 400)
    group.set_editor_property("parameter_name", GROUP_PARAMETER)
    group.set_editor_property("default_value", 0.0)
    # A vector parameter's default output is rgb; alpha (1 = region set) is its own output.
    code = ("float3 t = Color.rgb;\n"
            "t = lerp(t, R0.rgb, saturate(Mask.r) * A0);\n"
            "t = lerp(t, R1.rgb, saturate(Mask.g) * A1);\n"
            "t = lerp(t, R2.rgb, saturate(Mask.b) * A2);\n"
            "return t + Group * 0.0;")
    tint = mel.create_material_expression(mat, unreal.MaterialExpressionCustom, x + 300, y)
    ins = []
    for name in ("Color", "Mask", "R0", "A0", "R1", "A1", "R2", "A2", "Group"):
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", name)
        ins.append(ci)
    tint.set_editor_property("inputs", ins)
    tint.set_editor_property("code", code)
    tint.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    tint.set_editor_property("description", "RegionTint")
    mel.connect_material_expressions(color, "", tint, "Color")
    mel.connect_material_expressions(mask, "RGB", tint, "Mask")
    for i, name in enumerate(REGION_PARAMETERS):
        region = mel.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, x, y + 600 + 200 * i)
        region.set_editor_property("parameter_name", name)
        region.set_editor_property("default_value", unreal.LinearColor(1.0, 1.0, 1.0, 0.0))
        mel.connect_material_expressions(region, "", tint, f"R{i}")
        mel.connect_material_expressions(region, "A", tint, f"A{i}")
    mel.connect_material_expressions(group, "", tint, "Group")
    return tint


def _build_graph(mat, masked):
    mel = unreal.MaterialEditingLibrary
    mel.delete_all_material_expressions(mat)
    color = mel.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -600, -100)
    color.set_editor_property("parameter_name", COLOR_PARAMETER)
    color.set_editor_property("default_value", unreal.LinearColor(0.5, 0.5, 0.5, 1.0))
    tex = mel.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, -600, 100)
    tex.set_editor_property("parameter_name", TEXTURE_PARAMETER)
    tex.set_editor_property("texture", unreal.load_asset(WHITE))
    mul = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -100, 0)
    mel.connect_material_expressions(add_region_tint(mat, color, -1100, 300), "", mul, "A")
    mel.connect_material_expressions(tex, "RGB", mul, "B")
    mel.connect_material_property(mul, "", unreal.MaterialProperty.MP_BASE_COLOR)
    rough = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -300, 250)
    rough.set_editor_property("r", 0.7)
    mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    if masked:
        mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
        mel.connect_material_property(tex, "A", unreal.MaterialProperty.MP_OPACITY_MASK)


def ensure_master(masked=False, rebuild=False):
    mel = unreal.MaterialEditingLibrary
    name = MASKED_NAME if masked else MASTER_NAME
    path = f"{MASTER_DIR}/{name}"
    changed = False
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        mat = unreal.load_asset(path)
    else:
        mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, MASTER_DIR, unreal.Material, unreal.MaterialFactoryNew())
        changed = True
    if rebuild or not {TEXTURE_PARAMETER, MASK_PARAMETER} <= {str(n) for n in mel.get_texture_parameter_names(mat)}:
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


def set_region_setup(mi, group, mask=None):
    """Sets ColorGroup (CharacterColors:: group id from C++) and optionally the RegionMask texture on a material
    instance of M_Placeholder; saves only when something changed. Returns True when it did."""
    mel = unreal.MaterialEditingLibrary
    changed = False
    if int(round(mel.get_material_instance_scalar_parameter_value(mi, GROUP_PARAMETER))) != group:
        mel.set_material_instance_scalar_parameter_value(mi, GROUP_PARAMETER, float(group))
        changed = True
    if mask is not None and mel.get_material_instance_texture_parameter_value(mi, MASK_PARAMETER) != mask:
        mel.set_material_instance_texture_parameter_value(mi, MASK_PARAMETER, mask)
        changed = True
    if changed:
        save(mi)
    return changed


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
