"""Morph transfer step of the item pipeline: gives an item mesh every body slider morph (spec §5.2, §10.2, D17, D36).

Clothing and hair follow the body through morph targets of the same names as the body's slider
morphs (weight_min/_max, chest_min/_max/_max_half, muscle_*, hips_*, ...). This step derives them from
the body's shape keys, so an item only needs its neutral shape, its skin weights and (optionally) its
region mask; new items get the morphs automatically and a new body slider reaches every item by
rerunning the step.

Run headless (Blender 5.3, no add-ons needed), from the repository root:
    blender.exe --background --python Scripts/Blender/transfer_body_morphs.py -- \
        --body ArtSource/MakeHuman/body_a/body_a.blend --item <draft>.fbx --out <item with morphs>.fbx [--report <json>]
Scripts/Editor/import_item.py runs it before the Unreal import when the manifest has "morphSource" (the draft FBX:
mesh skinned to the base skeleton, no shape keys); "mesh" is then the output file.
Also usable as a library (build scripts that already have the body open): transfer_morphs(item_obj, body_obj).

Method (surface follow, our own algorithm; no MPFB code): every item vertex p is expressed relative
to the nearest point on the body's skin (underwear included, eyes excluded): barycentric position on
the body triangle plus a signed distance d along the interpolated body normal. For each body shape
key k the vertex goes to
    foot_k + tangential + d * f(|d|) * normal_k + d * (1 - f(|d|)) * normal_0
i.e. it moves with the surface and its offset rotates with the surface normal (a tight shell keeps
its thickness around the rotating chest; this is what a Surface Deform / data transfer with
offset does). f is 1 up to NEAR_CM from the body and falls to 0 at FAR_CM, so loose parts (ponytail,
a skirt hem) translate with the nearest skin instead of swinging around a distant normal.
Keys whose largest item delta is below MIN_DELTA_CM are not added (Unreal drops such morphs
anyway; they are listed as "not reaching" in the report). The hide-region margin of the placeholders
(build_placeholder_items.py) is measured on the body's keys, independent of this step.

Skin weights are the item's own (the step never touches them); the export uses the body rig of
body_a.blend with the same export settings as SK_BodyA.fbx, so the item fits the same skeleton.
"""

import argparse
import json
import math
import os
import sys

import bmesh
import bpy
from mathutils import Vector
from mathutils.bvhtree import BVHTree

BODY_OBJECT = "SK_BodyA"
RIG_OBJECT = "Armature"
EYES_MATERIAL = "M_BodyA_Eyes"
NEAR_CM = 2.0          # up to here from the skin the item's offset rotates with the surface normal
FAR_CM = 5.0           # from here on it only translates with the nearest skin point
MIN_DELTA_CM = 0.005   # keys that move the item less are not carried (50 um: numeric noise of the MakeHuman macros, invisible)
SMOOTH_ITERATIONS = 4  # Laplacian smoothing of each key's delta field over the item's edges (tames jumps of the nearest-skin anchor in creases)
SMOOTH_FACTOR = 0.5
CLEARANCE_KEEP = 0.0   # keep-outside pass: a vertex keeps at least this fraction of its neutral offset from the morphed skin
CLEARANCE_MIN_CM = 0.2 # verify: item vertices at least this far outside the skin in the neutral shape must stay outside


def log(msg):
    print(f"[transfer_body_morphs] {msg}", flush=True)


def _falloff(distance):
    a = abs(distance)
    if a <= NEAR_CM:
        return 1.0
    if a >= FAR_CM:
        return 0.0
    return 1.0 - (a - NEAR_CM) / (FAR_CM - NEAR_CM)


def _shape_data(body):
    """Per shape (name -> (positions, normals) per body vertex). Basis first, keys in order."""
    mesh = body.data
    if mesh.shape_keys is None or len(mesh.shape_keys.key_blocks) < 2:
        raise RuntimeError("the body has no shape keys")
    bm = bmesh.new()
    bm.from_mesh(mesh)
    bm.verts.ensure_lookup_table()
    shape = bm.verts.layers.shape
    out = {}
    for key in mesh.shape_keys.key_blocks:
        layer = shape[key.name]
        positions = [v[layer].copy() for v in bm.verts]
        for v, p in zip(bm.verts, positions):
            v.co = p
        bm.normal_update()
        out[key.name] = (positions, [v.normal.copy() for v in bm.verts])
    bm.free()
    return out


def _surface(body):
    """BVH over the body's skin and underwear triangles in the basis shape (eyes excluded)."""
    mesh = body.data
    eyes = [i for i, m in enumerate(mesh.materials) if m and m.name.startswith(EYES_MATERIAL)]
    mesh.calc_loop_triangles()
    verts = [v.co.copy() for v in mesh.shape_keys.key_blocks[0].data]
    tris = [tuple(t.vertices) for t in mesh.loop_triangles if mesh.polygons[t.polygon_index].material_index not in eyes]
    return BVHTree.FromPolygons(verts, tris), tris, verts


def _barycentric(p, a, b, c):
    v0, v1, w = b - a, c - a, p - a
    d00, d01, d11 = v0.dot(v0), v0.dot(v1), v1.dot(v1)
    d20, d21 = w.dot(v0), w.dot(v1)
    denom = d00 * d11 - d01 * d01
    if abs(denom) < 1e-12:
        return 1.0, 0.0, 0.0
    v = (d11 * d20 - d01 * d21) / denom
    u = (d00 * d21 - d01 * d20) / denom
    return 1.0 - u - v, u, v


def transfer_morphs(item, body, min_delta_cm=MIN_DELTA_CM):
    """Replaces the shape keys of `item` (a mesh object in the body's space, cm) with the body's
    slider morphs. Returns {"morphs": {name: max delta cm}, "not_reaching": {name: max delta cm}}."""
    if item.data.shape_keys:
        item.shape_key_clear()
    data = _shape_data(body)
    names = list(data)
    basis_positions, basis_normals = data[names[0]]
    bvh, tris, _ = _surface(body)

    points = [v.co.copy() for v in item.data.vertices]

    def interpolate(index, w):
        ia, ib, ic = tris[index]
        foot = basis_positions[ia] * w[0] + basis_positions[ib] * w[1] + basis_positions[ic] * w[2]
        normal = (basis_normals[ia] * w[0] + basis_normals[ib] * w[1] + basis_normals[ic] * w[2]).normalized()
        return foot, normal

    def anchor_for(p):
        """Skin point q with p = q + d * normal(q): starts at the nearest point and moves along the
        interpolated normal (a shell offset along the vertex normals, like clothing, has its exact
        counterpart there; the plain nearest point jumps between triangles on curved skin)."""
        loc, _n, index, dist = bvh.find_nearest(p)
        ia, ib, ic = tris[index]
        w = _barycentric(loc, basis_positions[ia], basis_positions[ib], basis_positions[ic])
        foot, normal = interpolate(index, w)
        for _ in range(4):
            hit = bvh.ray_cast(p + normal * (dist + 1.0), -normal, 2.0 * dist + 2.0)
            if hit[0] is None:
                break
            ia, ib, ic = tris[hit[2]]
            w2 = _barycentric(hit[0], basis_positions[ia], basis_positions[ib], basis_positions[ic])
            foot2, normal2 = interpolate(hit[2], w2)
            if (p - foot2).length > dist * 1.5 + 0.5:   # wandered off to another part of the body
                break
            index, w, foot, normal = hit[2], w2, foot2, normal2
        return index, w, foot, normal

    # Per vertex: triangle, barycentric weights, signed distance, tangential rest, falloff.
    anchors = []
    for p in points:
        index, w, foot, n0 = anchor_for(p)
        d = (p - foot).dot(n0)
        anchors.append((tris[index], w, d, p - foot - n0 * d, _falloff(d), foot, n0))

    neighbors = [[] for _ in points]
    for edge in item.data.edges:
        a, b = edge.vertices
        neighbors[a].append(b)
        neighbors[b].append(a)

    def smooth(field):
        for _ in range(SMOOTH_ITERATIONS):
            field = [d if not nb else d.lerp(sum((field[j] for j in nb), Vector()) / len(nb), SMOOTH_FACTOR)
                     for d, nb in zip(field, neighbors)]
        return field

    # Distance outside the neutral skin along the nearest face's normal (what the clearance check uses).
    neutral_offset = []
    for p in points:
        loc, n, _idx, _dist = bvh.find_nearest(p)
        neutral_offset.append((p - loc).dot(n))

    deltas = {}
    for name in names[1:]:
        positions, normals = data[name]
        out = []
        for (ia, ib, ic), w, d, tangential, f, foot0, n0 in anchors:
            foot = positions[ia] * w[0] + positions[ib] * w[1] + positions[ic] * w[2]
            n = (normals[ia] * w[0] + normals[ib] * w[1] + normals[ic] * w[2]).normalized()
            out.append((foot - foot0) + (n - n0) * (d * f))
        out = smooth(out)
        # Keep-outside pass: in creases (between the breasts) the normal-offset position can end up
        # under the morphed skin; push such vertices back out to a fraction of their neutral offset.
        morphed = BVHTree.FromPolygons(positions, tris)
        for _pass in range(4 if CLEARANCE_KEEP > 0.0 else 0):
            moved = 0
            for i, (offset, p) in enumerate(zip(neutral_offset, points)):
                if offset <= 0.0:
                    continue
                q = p + out[i]
                loc, normal, _idx, _dist = morphed.find_nearest(q)
                clear = CLEARANCE_KEEP * min(offset, NEAR_CM)
                sd = (q - loc).dot(normal)
                if sd < clear - 1e-4:
                    out[i] = out[i] + normal * (clear - sd)
                    moved += 1
            if not moved:
                break
        deltas[name] = out

    result = {"morphs": {}, "not_reaching": {}}
    item.shape_key_add(name="Basis", from_mix=False)
    for name in names[1:]:
        biggest = max((d.length for d in deltas[name]), default=0.0)
        if biggest < min_delta_cm:
            result["not_reaching"][name] = round(biggest, 4)
            continue
        key = item.shape_key_add(name=name, from_mix=False)
        for kv, p, d in zip(key.data, points, deltas[name]):
            kv.co = p + d
        key.value = 0.0
        result["morphs"][name] = round(biggest, 3)
    log(f"{item.name}: carries {sorted(result['morphs'])}, not reaching {sorted(result['not_reaching'])}")
    return result


def verify_clearance(item, body):
    """Clipping pre-check in Blender (the Unreal render test is the final word): for every combination of
    slider extremes (weight, muscle, hips: min / neutral / max; chest: min / neutral / half / max) the
    item's vertices that sit at least CLEARANCE_MIN_CM outside the skin in the neutral shape must still be
    outside the morphed skin (signed distance along the nearest face normal). Returns the worst case."""
    import itertools
    data = _shape_data(body)
    _bvh0, tris, _ = _surface(body)
    base_pos = data[next(iter(data))][0]
    item_keys = item.data.shape_keys.key_blocks if item.data.shape_keys else []
    item_base = [v.co.copy() for v in item.data.vertices]
    item_delta = {k.name: [kv.co - b for kv, b in zip(k.data, item_base)] for k in item_keys[1:]}
    bvh0 = BVHTree.FromPolygons(base_pos, tris)
    outside = []
    for i, p in enumerate(item_base):
        loc, n, _idx, _d = bvh0.find_nearest(p)
        if (p - loc).dot(n) >= CLEARANCE_MIN_CM:
            outside.append(i)

    def body_state(weights):
        out = [v.copy() for v in base_pos]
        for name, w in weights.items():
            for i, (a, b) in enumerate(zip(data[name][0], base_pos)):
                out[i] += (a - b) * w
        return out

    options = {
        "weight": [{}, {"weight_min": 1.0}, {"weight_max": 1.0}],
        "muscle": [{}, {"muscle_min": 1.0}, {"muscle_max": 1.0}],
        "hips": [{}, {"hips_min": 1.0}, {"hips_max": 1.0}],
        "chest": [{}, {"chest_min": 1.0}, {"chest_max_half": 1.0}, {"chest_max": 1.0}],
    }
    options = {k: [o for o in v if all(n in data for n in o)] for k, v in options.items()}
    worst = {"distance_cm": 1e9, "combination": None, "vertices_inside": 0}
    singles = {}
    for combo in itertools.product(*options.values()):
        weights = {}
        for part in combo:
            weights.update(part)
        bvh = BVHTree.FromPolygons(body_state(weights), tris)
        inside, lowest = 0, 1e9
        for i in outside:
            p = item_base[i]
            for name, w in weights.items():
                if name in item_delta:
                    p = p + item_delta[name][i] * w
            loc, n, _idx, _d = bvh.find_nearest(p)
            sd = (p - loc).dot(n)
            lowest = min(lowest, sd)
            inside += 1 if sd < 0.0 else 0
        if len(weights) <= 1:
            singles["+".join(sorted(weights)) or "neutral"] = {"distance_cm": round(lowest, 3), "vertices_inside": inside}
        if lowest < worst["distance_cm"]:
            worst = {"distance_cm": round(lowest, 3), "combination": sorted(weights) or ["neutral"], "vertices_inside": inside}
    worst["vertices_checked"] = len(outside)
    worst["single_keys"] = singles
    log(f"clearance (vertices >= {CLEARANCE_MIN_CM} cm outside the skin must stay outside), worst of all combinations: {worst}")
    return worst


def export_fbx(item, rig, path):
    os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
    bpy.ops.object.select_all(action="DESELECT")
    item.select_set(True)
    rig.select_set(True)
    bpy.context.view_layer.objects.active = rig
    # Same settings as SK_BodyA.fbx (build_base_body.py).
    bpy.ops.export_scene.fbx(
        filepath=path, use_selection=True, object_types={"ARMATURE", "MESH"},
        apply_unit_scale=True, apply_scale_options="FBX_SCALE_NONE",
        mesh_smooth_type="FACE", use_mesh_modifiers=False, add_leaf_bones=False,
        primary_bone_axis="Y", secondary_bone_axis="X", armature_nodetype="NULL",
        use_armature_deform_only=True, bake_anim=False, use_custom_props=False)


def import_draft(path, rig):
    """Imports the draft FBX, keeps its single mesh (own skin weights) and parents it to the body rig."""
    before = set(bpy.data.objects)
    bpy.ops.import_scene.fbx(filepath=path, use_anim=False, global_scale=1.0)
    created = [o for o in bpy.data.objects if o not in before]
    meshes = [o for o in created if o.type == "MESH"]
    if len(meshes) != 1:
        raise RuntimeError(f"{path}: expected exactly one mesh, found {[m.name for m in meshes]}")
    item = meshes[0]
    for obj in created:
        if obj is not item:
            bpy.data.objects.remove(obj, do_unlink=True)
    item.parent = None
    item.matrix_world.identity()
    item.modifiers.clear()
    mod = item.modifiers.new("Armature", "ARMATURE")
    mod.object = rig
    item.parent = rig
    bone_names = {b.name for b in rig.data.bones}
    stray = [g.name for g in item.vertex_groups if g.name not in bone_names]
    if stray:
        raise RuntimeError(f"{path}: vertex groups that are not bones of the base skeleton: {stray}")
    return item


def check_space(item, body):
    """The draft must be in the body's space (cm): a unit or axis mistake would silently give wrong morphs."""
    def z_range(o):
        zs = [v.co.z for v in o.data.vertices]
        return min(zs), max(zs)
    (bmin, bmax), (imin, imax) = z_range(body), z_range(item)
    if imin < bmin - 5.0 or imax > bmax + 30.0 or imax - imin < 1.0:
        raise RuntimeError(f"the item (z {imin:.1f}..{imax:.1f}) is not in the body's space (z {bmin:.1f}..{bmax:.1f} cm): check units and axes")
    near = [v.co for v in item.data.vertices][:: max(1, len(item.data.vertices) // 200)]
    bvh, _, _ = _surface(body)
    if min(bvh.find_nearest(p)[3] for p in near) > 10.0:
        raise RuntimeError("the item is further than 10 cm from the body everywhere: check units and axes")


def parse_args():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    p = argparse.ArgumentParser()
    p.add_argument("--body", required=True, help="body .blend (body_a.blend)")
    p.add_argument("--item", required=True, help="draft FBX without shape keys")
    p.add_argument("--out", required=True, help="FBX with the body slider morphs")
    p.add_argument("--report", default="", help="JSON report (default: <out>.morphs.json)")
    return p.parse_args(argv)


def main():
    args = parse_args()
    body_path = os.path.abspath(args.body)
    bpy.ops.wm.open_mainfile(filepath=body_path)
    if abs(bpy.context.scene.unit_settings.scale_length - 0.01) > 1e-6:
        raise RuntimeError(f"{body_path} is not in centimeters (unit scale 0.01)")
    body, rig = bpy.data.objects[BODY_OBJECT], bpy.data.objects[RIG_OBJECT]
    item = import_draft(os.path.abspath(args.item), rig)
    check_space(item, body)
    result = transfer_morphs(item, body)
    clearance = verify_clearance(item, body)
    if not result["morphs"]:
        raise RuntimeError("no body morph reaches the item: is it on the body?")
    export_fbx(item, rig, os.path.abspath(args.out))
    body_keys = [k.name for k in body.data.shape_keys.key_blocks[1:]]
    report = {
        "item_mesh": item.name, "body": os.path.relpath(body_path, os.getcwd()).replace("\\", "/"),
        "body_morphs": body_keys, "carried": result["morphs"], "not_reaching": result["not_reaching"],
        "falloff_cm": {"near": NEAR_CM, "far": FAR_CM}, "min_delta_cm": MIN_DELTA_CM,
        "vertices": len(item.data.vertices),
        "clearance": clearance,
    }
    path = args.report or os.path.splitext(os.path.abspath(args.out))[0] + ".morphs.json"
    with open(path, "w", encoding="utf-8") as f:
        json.dump(report, f, indent=2)
        f.write("\n")
    log(f"wrote {args.out} and {path}")


if __name__ == "__main__":
    main()
