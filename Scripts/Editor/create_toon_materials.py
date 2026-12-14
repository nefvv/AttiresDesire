"""Creates the toon look variant materials for the M0 comparison (spec §6.1, D16 open; NFR-010).

Idempotent: every material graph is cleared and rebuilt from this script, then compiled and saved.
Run with the editor closed:
    ./Scripts/run_editor_script.ps1 Scripts/Editor/create_toon_materials.py

Creates under /Game/AttiresDesire/Materials/Toon/:
    MPC_Toon            light direction / color (copied from the key light by UCreatorLookSubsystem),
                        ambient, ramp threshold / softness, rim, outline width (px at 1080p) and color
    M_ToonA             variant A: unlit toon ramp from the MPC light + rim light. Same parameters as
                        M_Placeholder (Color x BaseColorTexture, color regions), so instances are made from any placeholder.
    M_ToonA_Masked      the same for masked sources (cut-out textures)
    M_ToonOutline       inverted hull: two-sided, back faces only, pushed out along the vertex normal by
                        OutlineWidth pixels; used as the mesh components' overlay material
    PP_ToonCel          variant B: post-process cel shading of custom-stencil pixels (lighting =
                        scene color / diffuse color, quantized to lit / shade). Deferred shading only.
    PP_ToonOutline      post-process outline: custom-depth silhouette and world-normal creases
    DA_ToonLook         UToonLookSettings with all of the above
All character materials carry the skeletal mesh and morph target usage flags (spec §6.4).
"""

import os
import sys

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import placeholder_material  # noqa: E402  (shared usage flags + parameter names)

DIR = "/Game/AttiresDesire/Materials/Toon"
MEL = unreal.MaterialEditingLibrary
WHITE = "/Engine/EngineResources/WhiteSquareTexture"

# MPC_Toon defaults. Light direction/color are overwritten at runtime from the stage's key light.
MPC_SCALARS = {
    "ShadeThreshold": 0.05,   # N.L where lit turns into shade
    "ShadeSoftness": 0.04,    # half width of the ramp edge
    "RimStrength": 0.25,
    "RimPower": 4.0,
    "OutlineWidth": 1.5,      # pixels at 1080p
    "CelThreshold": 0.35,     # variant B: light luminance where lit turns into shade
    "CelShadeLevel": 0.55,    # variant B: brightness of the shade band
    "HighlightGroup": -1.0,   # region hover highlight (spec §8.2a): ColorGroup of the materials it tints, -1 = all
}
MPC_VECTORS = {
    "LightDirection": (-0.55, 0.55, 0.63, 0.0),   # towards the light
    "LightColor": (1.0, 0.95, 0.88, 1.0),
    "AmbientColor": (0.32, 0.34, 0.42, 1.0),
    "ShadeTint": (0.78, 0.70, 0.84, 1.0),
    "OutlineColor": (0.10, 0.07, 0.09, 1.0),
    # Region hover highlight: rgb = tint, a = strength (0 = off). The capsules are written at runtime by UCreatorLookSubsystem::SetHighlight.
    "HighlightColor": (1.0, 0.80, 0.42, 0.0),
}
HIGHLIGHT_SEGMENTS = 6
for _i in range(HIGHLIGHT_SEGMENTS):
    MPC_VECTORS[f"HighlightA{_i}"] = (0.0, 0.0, 0.0, 0.0)   # xyz world position, w radius in cm (0 = slot unused)
    MPC_VECTORS[f"HighlightB{_i}"] = (0.0, 0.0, 0.0, 0.0)


def log(msg):
    unreal.log(f"[create_toon_materials] {msg}")


def save(asset):
    if not unreal.EditorAssetLibrary.save_loaded_asset(asset, only_if_is_dirty=False):
        raise RuntimeError(f"could not save {asset.get_path_name()}; is the file locked (git lfs lock)?")


def asset(name, cls, factory):
    path = f"{DIR}/{name}"
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        return unreal.load_asset(path)
    return unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, DIR, cls, factory)


# --- graph helpers ------------------------------------------------------------------------------

def node(mat, cls, x, y, **props):
    expr = MEL.create_material_expression(mat, cls, x, y)
    for key, value in props.items():
        expr.set_editor_property(key, value)
    return expr


def link(src, dst, dst_input="", src_output=""):
    if not MEL.connect_material_expressions(src, src_output, dst, dst_input):
        raise RuntimeError(f"could not connect {src.get_name()}.{src_output} -> {dst.get_name()}.{dst_input}")


def to(mat_prop, src, src_output=""):
    if not MEL.connect_material_property(src, src_output, mat_prop):
        raise RuntimeError(f"could not connect {src.get_name()} -> {mat_prop}")


def custom(mat, x, y, code, inputs, output=unreal.CustomMaterialOutputType.CMOT_FLOAT3, description="Toon"):
    expr = node(mat, unreal.MaterialExpressionCustom, x, y)
    ins = []
    for name in inputs:
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", name)
        ins.append(ci)
    expr.set_editor_property("inputs", ins)
    expr.set_editor_property("code", code)
    expr.set_editor_property("output_type", output)
    expr.set_editor_property("description", description)
    return expr


def mpc_param(mat, mpc, name, x, y):
    expr = node(mat, unreal.MaterialExpressionCollectionParameter, x, y)
    expr.set_editor_property("collection", mpc)
    expr.set_editor_property("parameter_name", name)
    return expr


def scene_texture(mat, tex_id, x, y):
    expr = node(mat, unreal.MaterialExpressionSceneTexture, x, y)
    expr.set_editor_property("scene_texture_id", tex_id)
    return expr


def reset(mat):
    MEL.delete_all_material_expressions(mat)


def finish(mat, character=True):
    if character:
        for usage in placeholder_material.USAGE_FLAGS:
            MEL.set_material_usage(mat, usage)
    MEL.recompile_material(mat)
    save(mat)


# --- assets -------------------------------------------------------------------------------------

def ensure_mpc():
    mpc = asset("MPC_Toon", unreal.MaterialParameterCollection, unreal.MaterialParameterCollectionFactoryNew())
    scalars = []
    for name, value in MPC_SCALARS.items():
        p = unreal.CollectionScalarParameter()
        p.set_editor_property("parameter_name", name)
        p.set_editor_property("default_value", value)
        scalars.append(p)
    vectors = []
    for name, value in MPC_VECTORS.items():
        p = unreal.CollectionVectorParameter()
        p.set_editor_property("parameter_name", name)
        p.set_editor_property("default_value", unreal.LinearColor(*value))
        vectors.append(p)
    mpc.set_editor_property("scalar_parameters", scalars)
    mpc.set_editor_property("vector_parameters", vectors)
    save(mpc)
    return mpc


TOON_CODE = """
float3 n = normalize(N);
float ndl = dot(n, normalize(L.xyz));
float lit = smoothstep(Threshold - Softness, Threshold + Softness, ndl);
float3 shade = Albedo * ShadeTint.rgb;
float3 col = lerp(shade, Albedo, lit) * LightColor.rgb + Albedo * Ambient.rgb * 0.35;
float rim = pow(saturate(1.0 - dot(n, normalize(V))), RimPower) * RimStrength * (0.35 + 0.65 * lit);
float3 result = col + rim * LightColor.rgb;
// Region hover highlight (spec §8.2a): a soft tint inside up to six world-space capsules (radius = distance from the bone axis to the surface, plus a margin), only while HC.a > 0 (the branch is uniform,
// so the surface costs nothing more than one compare when it is off). HG selects a ColorGroup (-1 = all materials).
if (HC.a > 0.001 && (HG < -0.5 || abs(HG - Group) < 0.5))
{
    float4 SA[6] = { A0, A1, A2, A3, A4, A5 };
    float3 SB[6] = { B0.xyz, B1.xyz, B2.xyz, B3.xyz, B4.xyz, B5.xyz };
    float m = 0.0;
    [unroll]
    for (int i = 0; i < 6; i++)
    {
        float r = SA[i].w;
        float3 pa = P - SA[i].xyz;
        float3 ba = SB[i] - SA[i].xyz;
        float h = saturate(dot(pa, ba) / max(dot(ba, ba), 1.0e-4));
        float d = length(pa - ba * h);
        m = max(m, r > 0.01 ? 1.0 - smoothstep(r * 0.8, r * 1.15, d) : 0.0);
    }
    result = lerp(result, (result * 0.8 + HC.rgb * 0.3) * lerp(float3(1, 1, 1), HC.rgb, 0.6), m * HC.a * 0.6);
}
return result;
"""


def ensure_toon(name, masked, mpc):
    mat = asset(name, unreal.Material, unreal.MaterialFactoryNew())
    reset(mat)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED if masked else unreal.BlendMode.BLEND_OPAQUE)
    color = node(mat, unreal.MaterialExpressionVectorParameter, -1200, -200, parameter_name=placeholder_material.COLOR_PARAMETER,
                 default_value=unreal.LinearColor(0.8, 0.8, 0.8, 1.0))
    tex = node(mat, unreal.MaterialExpressionTextureSampleParameter2D, -1200, 0, parameter_name=placeholder_material.TEXTURE_PARAMETER,
               texture=unreal.load_asset(WHITE))
    albedo = node(mat, unreal.MaterialExpressionMultiply, -900, -100)
    # Color regions (spec §5): the same tint as M_Placeholder (placeholder_material.add_region_tint), so the same material
    # instance parameters (ColorGroup, RegionMask, Region0..2Color) work in the lit and the toon look.
    link(placeholder_material.add_region_tint(mat, color, -2000, -200), albedo, "A")
    link(tex, albedo, "B", "RGB")
    highlight_inputs = ["P", "Group", "HG", "HC"] + [f"{k}{i}" for i in range(HIGHLIGHT_SEGMENTS) for k in ("A", "B")]
    toon = custom(mat, -400, 0, TOON_CODE, ["Albedo", "N", "V", "L", "LightColor", "Ambient", "ShadeTint", "Threshold", "Softness", "RimStrength", "RimPower"] + highlight_inputs)
    link(albedo, toon, "Albedo")
    link(node(mat, unreal.MaterialExpressionPixelNormalWS, -900, 100), toon, "N")
    link(node(mat, unreal.MaterialExpressionCameraVectorWS, -900, 200), toon, "V")
    for i, (pin, param) in enumerate([("L", "LightDirection"), ("LightColor", "LightColor"), ("Ambient", "AmbientColor"), ("ShadeTint", "ShadeTint"),
                                      ("Threshold", "ShadeThreshold"), ("Softness", "ShadeSoftness"), ("RimStrength", "RimStrength"), ("RimPower", "RimPower")]):
        link(mpc_param(mat, mpc, param, -900, 300 + 100 * i), toon, pin)
    link(node(mat, unreal.MaterialExpressionWorldPosition, -900, 1200), toon, "P")
    link(node(mat, unreal.MaterialExpressionScalarParameter, -900, 1300, parameter_name=placeholder_material.GROUP_PARAMETER, default_value=0.0), toon, "Group")
    link(mpc_param(mat, mpc, "HighlightGroup", -900, 1400), toon, "HG")
    link(mpc_param(mat, mpc, "HighlightColor", -900, 1500), toon, "HC")
    for i in range(HIGHLIGHT_SEGMENTS):
        link(mpc_param(mat, mpc, f"HighlightA{i}", -900, 1600 + 200 * i), toon, f"A{i}")
        link(mpc_param(mat, mpc, f"HighlightB{i}", -900, 1700 + 200 * i), toon, f"B{i}")
    to(unreal.MaterialProperty.MP_EMISSIVE_COLOR, toon)
    if masked:
        to(unreal.MaterialProperty.MP_OPACITY_MASK, tex, "A")
    finish(mat)
    return mat


OUTLINE_WPO = """
// Width in pixels at 1080p: one pixel at distance d spans 2 d tan(fov_y / 2) / 1080 world units.
return normalize(N) * (Width * 2.0 * length(P - C) * TanHalfFov.y / 1080.0);
"""


def ensure_outline(mpc):
    mat = asset("M_ToonOutline", unreal.Material, unreal.MaterialFactoryNew())
    reset(mat)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
    mat.set_editor_property("two_sided", True)
    to(unreal.MaterialProperty.MP_EMISSIVE_COLOR, mpc_param(mat, mpc, "OutlineColor", -600, -200))
    back = custom(mat, -400, 0, "return S < 0.0 ? 1.0 : 0.0;", ["S"], unreal.CustomMaterialOutputType.CMOT_FLOAT1, "BackFacesOnly")
    link(node(mat, unreal.MaterialExpressionTwoSidedSign, -700, 0), back, "S")
    to(unreal.MaterialProperty.MP_OPACITY_MASK, back)
    wpo = custom(mat, -400, 300, OUTLINE_WPO, ["N", "P", "C", "TanHalfFov", "Width"], description="HullOffset")
    link(node(mat, unreal.MaterialExpressionVertexNormalWS, -800, 250), wpo, "N")
    link(node(mat, unreal.MaterialExpressionWorldPosition, -800, 350), wpo, "P")
    link(node(mat, unreal.MaterialExpressionCameraPositionWS, -800, 450), wpo, "C")
    link(node(mat, unreal.MaterialExpressionViewProperty, -800, 550, property=unreal.MaterialExposedViewProperty.MEVP_TAN_HALF_FIELD_OF_VIEW), wpo, "TanHalfFov")
    link(mpc_param(mat, mpc, "OutlineWidth", -800, 650), wpo, "Width")
    to(unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET, wpo)
    finish(mat)
    return mat


CEL_CODE = """
// Scalar test on the stencil channel (a float4 condition is ambiguous in HLSL).
if (abs(Stencil.r - Mark) > 0.5) return Scene.rgb;
float3 albedo = max(Albedo.rgb, 0.002);
float3 light = Scene.rgb / albedo;
float lum = dot(light, float3(0.2126, 0.7152, 0.0722));
float lit = smoothstep(Threshold - 0.03, Threshold + 0.03, lum);
return lerp(Albedo.rgb * ShadeTint.rgb * ShadeLevel, Albedo.rgb * LightColor.rgb, lit);
"""


def ensure_cel(mpc):
    mat = asset("PP_ToonCel", unreal.Material, unreal.MaterialFactoryNew())
    reset(mat)
    mat.set_editor_property("material_domain", unreal.MaterialDomain.MD_POST_PROCESS)
    mat.set_editor_property("blendable_location", unreal.BlendableLocation.BL_SCENE_COLOR_AFTER_DOF)
    mat.set_editor_property("blendable_priority", 0)
    cel = custom(mat, -400, 0, CEL_CODE, ["Scene", "Albedo", "Stencil", "Mark", "Threshold", "ShadeLevel", "ShadeTint", "LightColor"], description="CelShade")
    link(scene_texture(mat, unreal.SceneTextureId.PPI_POST_PROCESS_INPUT0, -900, -200), cel, "Scene", "Color")
    link(scene_texture(mat, unreal.SceneTextureId.PPI_DIFFUSE_COLOR, -900, -50), cel, "Albedo", "Color")
    stencil = scene_texture(mat, unreal.SceneTextureId.PPI_CUSTOM_STENCIL, -900, 100)
    link(stencil, cel, "Stencil", "Color")
    link(node(mat, unreal.MaterialExpressionScalarParameter, -900, 250, parameter_name="StencilValue", default_value=1.0), cel, "Mark")
    for i, (pin, param) in enumerate([("Threshold", "CelThreshold"), ("ShadeLevel", "CelShadeLevel"), ("ShadeTint", "ShadeTint"), ("LightColor", "LightColor")]):
        link(mpc_param(mat, mpc, param, -900, 350 + 100 * i), cel, pin)
    to(unreal.MaterialProperty.MP_EMISSIVE_COLOR, cel)
    finish(mat, character=False)
    return mat


POST_OUTLINE_CODE = """
// Custom depth is the character's depth (far plane elsewhere); edges are depth jumps at or inside the
// character, plus creases where the world normal turns sharply between character pixels.
float2 uv = GetDefaultSceneTextureUV(Parameters, 13);
float px = Width * ViewSize.y / 1080.0;
float2 step = px * View.BufferSizeAndInvSize.zw;
float cd = CenterDepth.r;
bool inside = cd < 1.0e6;
float3 cn = normalize(CenterNormal.rgb);
float edge = 0.0;
float2 offs[4] = { float2(step.x, 0), float2(-step.x, 0), float2(0, step.y), float2(0, -step.y) };
for (int i = 0; i < 4; i++)
{
    float d = SceneTextureLookup(uv + offs[i], 13, false).r;
    bool other = d < 1.0e6;
    if (inside || other)
    {
        float nearer = min(d, cd);
        if (abs(d - cd) > DepthThreshold * nearer) edge = 1.0;
        if (inside && other)
        {
            float3 n = normalize(SceneTextureLookup(uv + offs[i], 8, false).rgb);
            if (dot(n, cn) < NormalThreshold) edge = 1.0;
        }
    }
}
return lerp(Scene.rgb, OutlineColor.rgb, edge);
"""


def ensure_post_outline(mpc):
    mat = asset("PP_ToonOutline", unreal.Material, unreal.MaterialFactoryNew())
    reset(mat)
    mat.set_editor_property("material_domain", unreal.MaterialDomain.MD_POST_PROCESS)
    mat.set_editor_property("blendable_location", unreal.BlendableLocation.BL_SCENE_COLOR_AFTER_DOF)
    mat.set_editor_property("blendable_priority", 1)  # after PP_ToonCel
    out = custom(mat, -400, 0, POST_OUTLINE_CODE, ["Scene", "CenterDepth", "CenterNormal", "ViewSize", "Width", "OutlineColor", "DepthThreshold", "NormalThreshold"],
                 description="PostOutline")
    link(scene_texture(mat, unreal.SceneTextureId.PPI_POST_PROCESS_INPUT0, -900, -200), out, "Scene", "Color")
    link(scene_texture(mat, unreal.SceneTextureId.PPI_CUSTOM_DEPTH, -900, -50), out, "CenterDepth", "Color")
    link(scene_texture(mat, unreal.SceneTextureId.PPI_WORLD_NORMAL, -900, 100), out, "CenterNormal", "Color")
    link(node(mat, unreal.MaterialExpressionViewSize, -900, 250), out, "ViewSize")
    link(mpc_param(mat, mpc, "OutlineWidth", -900, 350), out, "Width")
    link(mpc_param(mat, mpc, "OutlineColor", -900, 450), out, "OutlineColor")
    link(node(mat, unreal.MaterialExpressionScalarParameter, -900, 550, parameter_name="DepthThreshold", default_value=0.04), out, "DepthThreshold")
    link(node(mat, unreal.MaterialExpressionScalarParameter, -900, 650, parameter_name="NormalThreshold", default_value=0.55), out, "NormalThreshold")
    to(unreal.MaterialProperty.MP_EMISSIVE_COLOR, out)
    finish(mat, character=False)
    return mat


def ensure_settings(mpc, toon, toon_masked, outline, cel, post_outline):
    path = f"{DIR}/DA_ToonLook"
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        da = unreal.load_asset(path)
    else:
        factory = unreal.DataAssetFactory()
        factory.set_editor_property("data_asset_class", unreal.ToonLookSettings)
        da = unreal.AssetToolsHelpers.get_asset_tools().create_asset("DA_ToonLook", DIR, unreal.ToonLookSettings, factory)
    da.set_editor_property("toon_material", toon)
    da.set_editor_property("toon_material_masked", toon_masked)
    da.set_editor_property("hull_outline_material", outline)
    da.set_editor_property("cel_post_process_material", cel)
    da.set_editor_property("outline_post_process_material", post_outline)
    da.set_editor_property("toon_parameters", mpc)
    da.set_editor_property("character_stencil", 1)
    save(da)
    return da


def main():
    mpc = ensure_mpc()
    toon = ensure_toon("M_ToonA", False, mpc)
    toon_masked = ensure_toon("M_ToonA_Masked", True, mpc)
    outline = ensure_outline(mpc)
    cel = ensure_cel(mpc)
    post_outline = ensure_post_outline(mpc)
    ensure_settings(mpc, toon, toon_masked, outline, cel, post_outline)
    log("done: MPC_Toon, M_ToonA, M_ToonA_Masked, M_ToonOutline, PP_ToonCel, PP_ToonOutline, DA_ToonLook")


main()
