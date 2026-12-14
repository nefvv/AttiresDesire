"""Builds the base body body_a from MakeHuman CC0 assets via MPFB (spec §5.2, §10.2).

Run headless (Blender 5.3 with the MPFB extension installed and enabled):
    blender.exe --background --python Scripts/Blender/build_base_body.py -- --out ArtSource/MakeHuman/body_a [--preview-dir <dir>]

MPFB (GPL) is used as a tool only: this script calls its services to create the human, apply
macro targets and fit the game-engine rig. No MPFB code is copied. The resulting mesh, targets,
rig and weights are MakeHuman CC0 data.

Output (all overwritten, so the script is idempotent):
    SK_BodyA.fbx        mesh + rig + shape keys for Unreal (Scripts/Editor/import_base_body.py)
    body_a.blend        Blender source
    body_a.build.json   macros, versions, slider extremes, bone scales and stats of this build

Shape keys (spec §5.2): <slider>_min / <slider>_max for weight, chest, muscle and hips. Each key is
the mesh at that MakeHuman extreme (a macro value or a measure target pair) with everything else
neutral. Slider v in [0, 1] drives _min with max(0, 1 - 2v) and _max with max(0, 2v - 1).

Two-stage morphs (spec §5.2): a slider listed in HALF_STAGES also gets a half-way key
(<slider>_<end>_half = the mesh at the macro value half-way between neutral and the extreme), so
the in-between values interpolate over half the rotation (the chest normals, M0 known issue).

Height is a bone-scale slider (D31), not a shape key: the script measures the body at the height
macro extremes and records height_m and the uniform root scale for each end in body_a.build.json
(bone_scale_sliders). import_base_body.py writes those scales into DT_BodySliders.

Sections: Body (skin), Underwear (placeholder region of the body mesh, FR-125, never hidden),
Eyes (MakeHuman eyeball helpers, placeholder until the anime head exists).
"""

import argparse
import importlib
import json
import math
import os
import sys

import addon_utils
import bmesh
import bpy
from mathutils import Vector

MPFB = "bl_ext.blender_org.mpfb"

# body_a neutral (decision 2026-11-25: feminine young adult). MakeHuman age 0.5 = 25 years.
NEUTRAL_MACROS = {
    "gender": 0.0,
    "age": 0.5,
    "muscle": 0.5,
    "weight": 0.5,
    "proportions": 0.5,
    "height": 0.5,
    "cupsize": 0.5,
    "firmness": 0.5,
}

# Morph sliders: id -> (MakeHuman macro, macro value baked into _min, value baked into _max).
# A string instead of a macro is a pair of MakeHuman modifier targets ("<decr>", "<incr>") loaded at weight 1.
MACRO_SLIDERS = {
    "weight": ("weight", 0.0, 1.0),
    "chest": ("cupsize", 0.0, 1.0),
    "muscle": ("muscle", 0.0, 1.0),
}
# Target sliders (Claude's choice for the two M1 sliders beyond weight/chest/height, D36): hips = the
# MakeHuman hip circumference measure targets (hips narrower / wider; the waist-to-hip proportion
# is what changes the silhouette of an anime fashion character most).
TARGET_SLIDERS = {
    "hips": ("measure-hips-circ-decr", "measure-hips-circ-incr"),
}
SLIDERS = list(MACRO_SLIDERS) + list(TARGET_SLIDERS)

# Half-way keys (two-stage morphs): (slider, end) -> macro value of the half-way shape.
HALF_STAGES = {
    ("chest", "max"): 0.75,
}

# Bone-scale sliders (D31): id -> (macro, value at slider 0, value at slider 1). Only the body
# height at those values is measured. Height keeps the D29 range: the full macro spans
# 1.24-2.29 m; 0.30-0.65 gives about 1.45-1.80 m.
BONE_SCALE_SLIDERS = {
    "height": ("height", 0.30, 0.65),
}

RIG = "game_engine"
KEEP_GROUPS = ("body", "helper-l-eye", "helper-r-eye")
EYE_GROUPS = ("helper-l-eye", "helper-r-eye")

MATERIALS = (
    ("M_BodyA_Skin", (0.80, 0.64, 0.55, 1.0)),
    ("M_BodyA_Underwear", (0.20, 0.22, 0.30, 1.0)),
    ("M_BodyA_Eyes", (0.92, 0.92, 0.95, 1.0)),
)
SKIN, UNDERWEAR, EYES = 0, 1, 2


def log(msg):
    print(f"[build_base_body] {msg}", flush=True)


def parse_args():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    p = argparse.ArgumentParser()
    p.add_argument("--out", required=True)
    p.add_argument("--preview-dir", default="")
    return p.parse_args(argv)


def mpfb(module, cls):
    return getattr(importlib.import_module(f"{MPFB}.{module}"), cls)


def ensure_mpfb():
    if MPFB not in bpy.context.preferences.addons:
        addon_utils.enable(MPFB, default_set=True)
    if MPFB not in bpy.context.preferences.addons:
        raise RuntimeError("MPFB extension is not installed/enabled in this Blender")


def clear_scene():
    for obj in list(bpy.data.objects):
        bpy.data.objects.remove(obj, do_unlink=True)
    for coll in (bpy.data.meshes, bpy.data.armatures, bpy.data.materials, bpy.data.cameras, bpy.data.lights):
        for block in list(coll):
            coll.remove(block)


def mix_coords(obj):
    """Vertex positions of the current shape-key mix (no modifiers)."""
    key = obj.shape_key_add(name="__mix", from_mix=True)
    coords = [0.0] * (len(key.data) * 3)
    key.data.foreach_get("co", coords)
    obj.shape_key_remove(key)
    return coords


def set_macros(obj, values):
    props = mpfb("entities.objectproperties", "HumanObjectProperties")
    targets = mpfb("services.targetservice", "TargetService")
    for name, value in values.items():
        props.set_value(name, value, entity_reference=obj)
    targets.reapply_macro_details(obj)


def group_members(obj, names):
    idx = {obj.vertex_groups[n].index for n in names}
    return {v.index for v in obj.data.vertices if any(g.group in idx for g in v.groups)}


def min_z(coords, verts):
    return min(coords[i * 3 + 2] for i in verts)


def joint_center(obj, coords, name):
    verts = group_members(obj, [name])
    c = Vector((0.0, 0.0, 0.0))
    for i in verts:
        c += Vector(coords[i * 3:i * 3 + 3])
    return c / len(verts)


def face_center(poly, coords):
    c = Vector((0.0, 0.0, 0.0))
    for v in poly.vertices:
        c += Vector(coords[v * 3:v * 3 + 3])
    return c / len(poly.vertices)


def underwear_faces(mesh, coords, chest_max, body_verts, crotch_z, pelvis_z, bust_z):
    """Placeholder briefs + bra region on the body (front is -Y). Our own rule, no art authored.

    Faces that the chest_max key pushes forward are breast tissue and always count as bra, so the
    bra still covers at the chest slider's maximum."""
    faces = set()
    for poly in mesh.polygons:
        if not all(v in body_verts for v in poly.vertices):
            continue
        c = face_center(poly, coords)
        ax = abs(c.x)
        moved = face_center(poly, chest_max) - c
        if ax < 0.15 and c.y < -0.03 and c.z > bust_z - 0.2 and moved.length > 0.012:
            faces.add(poly.index)
            continue
        # Briefs: from the crotch, leg openings rising towards the hips, up to below the navel.
        if ax < 0.19 and crotch_z - 0.01 + 0.8 * ax <= c.z <= pelvis_z + 0.11:
            faces.add(poly.index)
        # Bra: cups in front around the bust line, a band around the back under it.
        elif ax < 0.15 and bust_z - 0.075 <= c.z <= bust_z + 0.055 and c.y < -0.045:
            faces.add(poly.index)
        elif ax < 0.16 and bust_z - 0.075 <= c.z <= bust_z - 0.035:
            faces.add(poly.index)
    return faces


def make_materials(obj):
    obj.data.materials.clear()
    for name, color in MATERIALS:
        mat = bpy.data.materials.new(name)
        mat.diffuse_color = color
        obj.data.materials.append(mat)


def delete_unkept_vertices(obj, keep):
    """Removes helper/joint geometry. bmesh keeps the shape key layers."""
    bm = bmesh.new()
    bm.from_mesh(obj.data)
    bm.verts.ensure_lookup_table()
    doomed = [v for v in bm.verts if v.index not in keep]
    bmesh.ops.delete(bm, geom=doomed, context="VERTS")
    bm.to_mesh(obj.data)
    bm.free()
    obj.data.update()


def to_centimeters(rig, body):
    """Rescales the scene to centimeters with applied transforms (unit scale 0.01, objects at
    scale 1). Otherwise the m->cm conversion lands as a x100 scale on the Root bone in Unreal,
    which breaks bone-scale sliders and retargeting (D31)."""
    scene = bpy.context.scene
    scene.unit_settings.system = "METRIC"
    scene.unit_settings.scale_length = 0.01
    rig.scale = (100.0, 100.0, 100.0)
    bpy.context.view_layer.update()
    bpy.ops.object.select_all(action="DESELECT")
    rig.select_set(True)
    body.select_set(True)
    bpy.context.view_layer.objects.active = rig
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True, properties=False)
    bpy.context.view_layer.update()
    zs = [(body.matrix_world @ v.co).z for v in body.data.vertices]
    pelvis_z = (rig.matrix_world @ rig.data.bones["pelvis"].head_local).z
    log(f"centimeters: body height {max(zs) - min(zs):.2f}, pelvis z {pelvis_z:.2f}, rig scale {tuple(rig.scale)}, mesh scale {tuple(body.scale)}")
    if abs(rig.scale[0] - 1.0) > 1e-6 or abs(body.scale[0] - 1.0) > 1e-6 or not 100.0 < max(zs) - min(zs) < 250.0:
        raise RuntimeError("centimeter conversion failed")


def render_previews(obj, rig, out_dir):
    os.makedirs(out_dir, exist_ok=True)
    scene = bpy.context.scene
    scene.render.engine = "BLENDER_WORKBENCH"
    scene.display.shading.light = "STUDIO"
    scene.display.shading.color_type = "MATERIAL"
    scene.render.resolution_x, scene.render.resolution_y = 900, 1000
    scene.render.film_transparent = False
    cam_data = bpy.data.cameras.new("PreviewCam")
    cam_data.type = "ORTHO"
    cam_data.ortho_scale = 1.9
    cam = bpy.data.objects.new("PreviewCam", cam_data)
    scene.collection.objects.link(cam)
    scene.camera = cam
    keys = obj.data.shape_keys.key_blocks
    shots = [("front", (0, -5, 0.85), (math.radians(90), 0, 0), None),
             ("back", (0, 5, 0.85), (math.radians(90), 0, math.radians(180)), None),
             ("side", (5, 0, 0.85), (math.radians(90), 0, math.radians(90)), None)]
    for key in [k.name for k in keys[1:]]:
        shots.append((key, (0, -5, 0.85), (math.radians(90), 0, 0), key))
    for name, loc, rot, key in shots:
        for kb in keys[1:]:
            kb.value = 1.0 if kb.name == key else 0.0
        cam.location, cam.rotation_euler = loc, rot
        scene.render.filepath = os.path.join(out_dir, f"body_a_{name}.png")
        bpy.ops.render.render(write_still=True)
    for kb in keys[1:]:
        kb.value = 0.0
    bpy.data.objects.remove(cam, do_unlink=True)


def main():
    args = parse_args()
    out_dir = os.path.abspath(args.out)
    os.makedirs(out_dir, exist_ok=True)
    ensure_mpfb()
    clear_scene()

    human_service = mpfb("services.humanservice", "HumanService")
    target_service = mpfb("services.targetservice", "TargetService")

    macros = target_service.get_default_macro_info_dict()
    macros.update(NEUTRAL_MACROS)
    body = human_service.create_human(macro_detail_dict=macros)
    body.name = body.data.name = "SK_BodyA"

    keep = group_members(body, KEEP_GROUPS)
    body_verts = group_members(body, ["body"])
    eye_verts = group_members(body, EYE_GROUPS)

    neutral = mix_coords(body)
    extremes = {}
    for slider, (macro, low, high) in MACRO_SLIDERS.items():
        for end, value in (("min", low), ("max", high)):
            set_macros(body, {macro: value})
            extremes[f"{slider}_{end}"] = mix_coords(body)
        for (half_slider, end), value in HALF_STAGES.items():
            if half_slider == slider:
                set_macros(body, {macro: value})
                extremes[f"{slider}_{end}_half"] = mix_coords(body)
        set_macros(body, {macro: NEUTRAL_MACROS[macro]})
    for slider, (decr, incr) in TARGET_SLIDERS.items():
        for end, target in (("min", decr), ("max", incr)):
            key = target_service.load_target(body, target_service.target_full_path(target), weight=1.0, name="__target")
            extremes[f"{slider}_{end}"] = mix_coords(body)
            body.shape_key_remove(key)
    log("captured slider extremes: " + ", ".join(extremes))

    def body_height(coords):
        zs = [coords[i * 3 + 2] for i in body_verts]
        return max(zs) - min(zs)

    neutral_height = body_height(neutral)
    bone_scales = {}
    for slider, (macro, low, high) in BONE_SCALE_SLIDERS.items():
        entry = {"macro": macro, "macro_at_min": low, "macro_at_max": high, "neutral_height_m": round(neutral_height, 4)}
        for end, value in (("min", low), ("max", high)):
            set_macros(body, {macro: value})
            h = body_height(mix_coords(body))
            entry[f"height_m_at_{end}"] = round(h, 4)
            entry[f"scale_at_{end}"] = round(h / neutral_height, 5)
        set_macros(body, {macro: NEUTRAL_MACROS[macro]})
        bone_scales[slider] = entry
    log(f"bone-scale sliders: {bone_scales}")

    # Landmarks for the underwear region, measured on the neutral body.
    midline = [i for i in body_verts if abs(neutral[i * 3]) < 0.002]
    crotch_z = min_z(neutral, midline)
    pelvis_z = joint_center(body, neutral, "joint-pelvis").z
    spine1_z = joint_center(body, neutral, "joint-spine-1").z
    spine2_z = joint_center(body, neutral, "joint-spine-2").z
    bust_z = spine2_z + 0.55 * (spine1_z - spine2_z)

    rig = human_service.add_builtin_rig(body, RIG, import_weights=True)
    rig.name = "Armature"  # Unreal skips an armature node named Armature (no extra root bone)
    target_service.bake_targets(body)

    body.shape_key_add(name="Basis", from_mix=False)
    for name, coords in extremes.items():
        key = body.shape_key_add(name=name, from_mix=False)
        key.data.foreach_set("co", coords)
        key.value = 0.0

    make_materials(body)
    uw = underwear_faces(body.data, neutral, extremes["chest_max"], body_verts, crotch_z, pelvis_z, bust_z)
    for poly in body.data.polygons:
        if all(v in eye_verts for v in poly.vertices):
            poly.material_index = EYES
        elif poly.index in uw:
            poly.material_index = UNDERWEAR
        else:
            poly.material_index = SKIN
        poly.use_smooth = True

    for mod in list(body.modifiers):
        if mod.type != "ARMATURE":
            body.modifiers.remove(mod)
    delete_unkept_vertices(body, keep)
    bone_names = {b.name for b in rig.data.bones}
    for vg in list(body.vertex_groups):
        if vg.name not in bone_names:
            body.vertex_groups.remove(vg)

    mesh = body.data
    tris = sum(len(p.vertices) - 2 for p in mesh.polygons)
    per_section = {MATERIALS[i][0]: sum(len(p.vertices) - 2 for p in mesh.polygons if p.material_index == i) for i in range(3)}
    zs = [v.co.z for v in mesh.vertices]
    stats = {
        "vertices": len(mesh.vertices),
        "triangles": tris,
        "triangles_per_section": per_section,
        "sections": len(MATERIALS),
        "bones": len(rig.data.bones),
        "height_m": round(max(zs) - min(zs), 4),
        "shape_keys": [k.name for k in mesh.shape_keys.key_blocks[1:]],
    }
    log(f"stats: {stats}")

    if args.preview_dir:
        render_previews(body, rig, os.path.abspath(args.preview_dir))

    to_centimeters(rig, body)

    bpy.ops.object.select_all(action="DESELECT")
    body.select_set(True)
    rig.select_set(True)
    bpy.context.view_layer.objects.active = rig
    fbx = os.path.join(out_dir, "SK_BodyA.fbx")
    bpy.ops.export_scene.fbx(
        filepath=fbx, use_selection=True, object_types={"ARMATURE", "MESH"},
        # Scene is in cm with unit scale 0.01 (to_centimeters), so nothing is scaled on export.
        apply_unit_scale=True, apply_scale_options="FBX_SCALE_NONE",
        mesh_smooth_type="FACE", use_mesh_modifiers=False, add_leaf_bones=False,
        primary_bone_axis="Y", secondary_bone_axis="X", armature_nodetype="NULL",
        use_armature_deform_only=True, bake_anim=False, use_custom_props=False)
    # No body_a.blend1 backup next to the source; restore the user's preference afterwards.
    prefs = bpy.context.preferences.filepaths
    saved_versions, prefs.save_version = prefs.save_version, 0
    try:
        bpy.ops.wm.save_as_mainfile(filepath=os.path.join(out_dir, "body_a.blend"), compress=True)
    finally:
        prefs.save_version = saved_versions

    record = {
        "asset": "body_a",
        "source": "MakeHuman base mesh, macro targets, game_engine rig and weights (CC0-1.0) via MPFB",
        "blender_version": bpy.app.version_string,
        "mpfb_version": ".".join(str(x) for x in addon_utils.module_bl_info(importlib.import_module(MPFB)).get("version", ())) or "see blender_manifest.toml",
        "neutral_macros": NEUTRAL_MACROS,
        "sliders": {
            **{s: {"macro": m, "macro_at_min": lo, "macro_at_max": hi} for s, (m, lo, hi) in MACRO_SLIDERS.items()},
            **{s: {"targets": {"min": d, "max": i}} for s, (d, i) in TARGET_SLIDERS.items()},
        },
        "half_stages": {f"{s}_{e}": {"macro_value": v, "morph": f"{s}_{e}_half"} for (s, e), v in HALF_STAGES.items()},
        "bone_scale_sliders": bone_scales,
        "rig": RIG,
        "underwear_landmarks_m": {"crotch_z": round(crotch_z, 4), "pelvis_z": round(pelvis_z, 4), "bust_z": round(bust_z, 4)},
        "stats": stats,
    }
    with open(os.path.join(out_dir, "body_a.build.json"), "w", encoding="utf-8") as f:
        json.dump(record, f, indent=2)
        f.write("\n")
    log(f"wrote {fbx}")


main()
