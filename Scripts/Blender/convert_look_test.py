"""Converts the anime-face look-test model (VRM) to FBX + textures for Unreal (spec §13 M0, D26).

Look test only: not an item, not part of the item pipeline, never cooked (DefaultGame.ini). Model:
Seed-san by VirtualCast, Inc. (VRM Public License 1.0: commercial use by corporations, modification
and redistribution allowed, credit required; ArtSource/licenses/vrm-seed-san.md).

Run headless (Blender 5.3 with the "VRM format" extension, MIT, from extensions.blender.org):
    blender.exe --background --python Scripts/Blender/convert_look_test.py -- --vrm ArtSource/LookTest/seed_san/Seed-san.vrm --out ArtSource/LookTest/seed_san

Output (overwritten, idempotent):
    SK_SeedSan.fbx            meshes + armature, centimeters (unit scale 0.01, applied), shape keys removed
    textures/<n>_<name>.png   base color textures straight from the VRM (glTF images)
    seed_san.build.json       material -> texture / color factor / alpha mode, stats
Conversion is a format change plus our placeholder materials; the model data is not edited.
"""

import argparse
import json
import os
import re
import struct
import sys

import addon_utils
import bpy

VRM_ADDON = "bl_ext.blender_org.vrm"


def log(msg):
    print(f"[convert_look_test] {msg}", flush=True)


def parse_args():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    p = argparse.ArgumentParser()
    p.add_argument("--vrm", required=True)
    p.add_argument("--out", required=True)
    return p.parse_args(argv)


def read_glb(path):
    """glTF JSON and binary chunk of a .vrm (glTF binary)."""
    with open(path, "rb") as f:
        magic, _, _ = struct.unpack("<4sII", f.read(12))
        if magic != b"glTF":
            raise RuntimeError(f"{path} is not a glTF binary")
        json_len, _ = struct.unpack("<I4s", f.read(8))
        doc = json.loads(f.read(json_len))
        bin_len, _ = struct.unpack("<I4s", f.read(8))
        blob = f.read(bin_len)
    return doc, blob


def safe(name):
    return re.sub(r"[^A-Za-z0-9_]+", "_", name).strip("_")


def extract_textures(doc, blob, out_dir):
    """Writes every material's base color texture; returns {material name: record}."""
    tex_dir = os.path.join(out_dir, "textures")
    os.makedirs(tex_dir, exist_ok=True)
    for old in os.listdir(tex_dir):
        os.remove(os.path.join(tex_dir, old))
    written = {}
    materials = {}
    for index, mat in enumerate(doc.get("materials", [])):
        pbr = mat.get("pbrMetallicRoughness", {})
        record = {
            "index": index,
            "color": pbr.get("baseColorFactor", [1.0, 1.0, 1.0, 1.0]),
            "alphaMode": mat.get("alphaMode", "OPAQUE"),
            "texture": None,
        }
        tex_ref = pbr.get("baseColorTexture")
        if tex_ref is not None:
            image_index = doc["textures"][tex_ref["index"]]["source"]
            if image_index not in written:
                image = doc["images"][image_index]
                view = doc["bufferViews"][image["bufferView"]]
                data = blob[view.get("byteOffset", 0): view.get("byteOffset", 0) + view["byteLength"]]
                ext = ".png" if image.get("mimeType", "image/png") == "image/png" else ".jpg"
                name = f"T_SeedSan_{image_index:02d}_{safe(image.get('name', 'image'))}{ext}"
                with open(os.path.join(tex_dir, name), "wb") as f:
                    f.write(data)
                written[image_index] = name
            record["texture"] = written[image_index]
        materials[mat.get("name", f"material_{index}")] = record
    log(f"textures: {len(written)} written for {len(materials)} materials")
    return materials


def ensure_addon():
    if VRM_ADDON not in bpy.context.preferences.addons:
        addon_utils.enable(VRM_ADDON, default_set=True)
    if VRM_ADDON not in bpy.context.preferences.addons:
        raise RuntimeError("Blender's VRM format extension is not installed: blender --command extension install --enable vrm")


def clear_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    ensure_addon()


def to_centimeters(rig, meshes):
    scene = bpy.context.scene
    scene.unit_settings.system = "METRIC"
    scene.unit_settings.scale_length = 0.01
    rig.scale = (100.0, 100.0, 100.0)
    bpy.context.view_layer.update()
    bpy.ops.object.select_all(action="DESELECT")
    rig.select_set(True)
    for m in meshes:
        m.select_set(True)
    bpy.context.view_layer.objects.active = rig
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True, properties=False)


def main():
    args = parse_args()
    vrm = os.path.abspath(args.vrm)
    out_dir = os.path.abspath(args.out)
    os.makedirs(out_dir, exist_ok=True)
    doc, blob = read_glb(vrm)
    meta = (doc.get("extensions", {}).get("VRMC_vrm") or doc.get("extensions", {}).get("VRM", {})).get("meta", {})
    materials = extract_textures(doc, blob, out_dir)

    clear_scene()
    bpy.ops.import_scene.vrm(filepath=vrm)
    rigs = [o for o in bpy.context.scene.objects if o.type == "ARMATURE"]
    if len(rigs) != 1:
        raise RuntimeError(f"expected one armature, got {[o.name for o in rigs]}")
    rig = rigs[0]
    meshes = [o for o in bpy.context.scene.objects if o.type == "MESH" and o.find_armature() == rig]
    for obj in list(bpy.context.scene.objects):
        if obj is not rig and obj not in meshes:
            bpy.data.objects.remove(obj, do_unlink=True)  # colliders, look-at targets, helpers
    for mesh in meshes:
        if mesh.data.shape_keys:
            mesh.shape_key_clear()
    rig.name = "Armature"  # Unreal skips an armature node of this name (no extra root bone)

    # Material slots keep the glTF material names (the import script matches them to the records).
    slot_names = sorted({slot.material.name for m in meshes for slot in m.material_slots if slot.material})
    to_centimeters(rig, meshes)
    zs = [(m.matrix_world @ v.co).z for m in meshes for v in m.data.vertices]
    tris = sum(len(p.vertices) - 2 for m in meshes for p in m.data.polygons)

    bpy.ops.object.select_all(action="DESELECT")
    rig.select_set(True)
    for m in meshes:
        m.select_set(True)
    bpy.context.view_layer.objects.active = rig
    fbx = os.path.join(out_dir, "SK_SeedSan.fbx")
    bpy.ops.export_scene.fbx(
        filepath=fbx, use_selection=True, object_types={"ARMATURE", "MESH"},
        apply_unit_scale=True, apply_scale_options="FBX_SCALE_NONE",
        mesh_smooth_type="FACE", use_mesh_modifiers=False, add_leaf_bones=False,
        primary_bone_axis="Y", secondary_bone_axis="X", armature_nodetype="NULL",
        use_armature_deform_only=True, bake_anim=False, use_custom_props=False, path_mode="STRIP")

    record = {
        "source": os.path.relpath(vrm, out_dir).replace("\\", "/"),
        "model": meta.get("name"),
        "authors": meta.get("authors"),
        "license_url": meta.get("licenseUrl"),
        "vrm_meta": meta,
        "blender_version": bpy.app.version_string,
        "height_cm": round(max(zs) - min(zs), 1),
        "triangles": tris,
        "bones": len(rig.data.bones),
        "material_slots": slot_names,
        "materials": materials,
    }
    with open(os.path.join(out_dir, "seed_san.build.json"), "w", encoding="utf-8") as f:
        json.dump(record, f, indent=2)
        f.write("\n")
    log(f"wrote {fbx}: {tris} triangles, {len(rig.data.bones)} bones, {record['height_cm']} cm, slots {slot_names}")


main()
