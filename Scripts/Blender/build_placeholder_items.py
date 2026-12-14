"""Builds the M0 placeholder items and body hide regions from body_a (spec §5.2, §10.2, §13 M0).

Run headless (Blender 5.3; no add-ons needed), after Scripts/Blender/build_base_body.py:
    blender.exe --background ArtSource/MakeHuman/body_a/body_a.blend --python Scripts/Blender/build_placeholder_items.py -- --out ArtSource/Placeholders [--preview-dir <dir>]

Placeholders only (CLAUDE.md §11: agents don't author final art). Every item is an offset shell of
body_a faces chosen by a geometric rule, so it follows the real conventions without hand modelling:
    * skin weights = the body's weights of the covered vertices (bones of SK_BodyA_Skeleton);
    * NO morph targets here: the item drafts (<Name>.src.fbx, neutral shape + skin weights only) get
      the body's slider morphs from the item pipeline's morph transfer step
      (Scripts/Blender/transfer_body_morphs.py, run by Scripts/Editor/import_item.py because the
      manifests have "morphSource"; spec §5.2, D17, D36), the same way a real item would;
    * an outer and an inner (flipped) layer joined by a rim, so the item needs no two-sided material.
The height slider is a bone scale (D31): items follow it through their skin weights.

Items (ItemId -> what):
    hair_short_01     short cropped hair: scalp shell down to the nape
    hair_ponytail_01  shorter scalp shell plus a generated ponytail, rigid on the head bone
    top_tank_01       sleeveless top from the hips to the shoulders; hides body region "torso"

Body hide regions (removed from the body's skin section under items that list them in
HidesBodyRegions, FR-030): SK_BodyA_Hide_<region> holds body faces at the body's exact vertex
positions (Mutable's Remove Mesh matches vertices by position). Regions never include the underwear
(FR-125) or eye sections.
    torso             skin faces under top_tank_01 at least 3 cm from its edge (in every shape key)

Output (all overwritten, the script is idempotent):
    <item_id>/SK_<Name>.src.fbx (the draft; SK_<Name>.fbx is made from it by the transfer step),
    body_a_regions/SK_BodyA_Hide_<region>.fbx, placeholders.blend,
    placeholders.build.json (rules, offsets, triangle counts per item).
The body_a.blend opened as input is not modified (the result is saved under --out only).
"""

import argparse
import json
import math
import os
import sys

import bmesh
import bpy
from mathutils import Vector

BODY = "SK_BodyA"
RIG = "Armature"
SKIN_MATERIAL = "M_BodyA_Skin"
UNDERWEAR_MATERIAL = "M_BodyA_Underwear"
EYES_MATERIAL = "M_BodyA_Eyes"

# Offsets in cm (scene unit scale 0.01). Outer surface / inner surface above the skin.
HAIR_OFFSETS = (1.4, 0.5)
TOP_OFFSETS = (0.8, 0.35)
# At an item's edge the inner layer tucks this far into the body (cm), so the rim seals against the
# skin: otherwise you can look under a raised edge (armholes in the concave armpit) and see the
# underwear or skin in shadow as dark strips (M0 bug). Hide regions keep a margin to the edge, so the
# skin the edge tucks into is never removed.
EDGE_TUCK = -0.3

TORSO_BONES = ("pelvis", "spine_01", "spine_02", "spine_03", "clavicle_l", "clavicle_r")
ARM_BONES = ("upperarm_l", "upperarm_r", "lowerarm_l", "lowerarm_r")

# Top: vertices mostly on the torso bones, not on arms or neck, above the hips.
TOP_MIN_Z = 89.0
TOP_MIN_TORSO_WEIGHT = 0.6
TOP_MAX_ARM_WEIGHT = 0.25
TOP_MAX_NECK_WEIGHT = 0.25

# Hair: head-bone faces of the cranium (body faces -Y; eyes at z ~148.7, crown at z ~159.1).
HAIR_MIN_HEAD_WEIGHT = 0.5


def hair_short_rule(c):
    """Face center c -> covered. Top of the head above the hairline, the back down to the nape,
    the sides above and behind the ears (|x| > 7.2 is the ears, left uncovered)."""
    ax = abs(c.x)
    if ax > 7.2:
        return False
    if c.z >= 153.0:
        return True
    if c.y >= -3.5 and c.z >= 143.0:
        return True
    return ax >= 5.8 and c.y >= -8.5 and c.z >= 149.5


def hair_ponytail_rule(c):
    """Pulled-back hair: scalp only, nothing on the nape."""
    ax = abs(c.x)
    if ax > 7.2:
        return False
    if c.z >= 152.5:
        return True
    return c.y >= -3.0 and c.z >= 147.0


# Ponytail: tapered tube from the back of the head, on the head bone only.
PONYTAIL = {
    "root": Vector((0.0, 4.6, 151.0)),   # just behind the scalp shell at the back of the head
    "points": [Vector((0.0, 6.5, 150.5)), Vector((0.0, 8.5, 146.0)), Vector((0.0, 9.0, 139.0)),
               Vector((0.0, 8.0, 131.0)), Vector((0.0, 6.5, 124.0))],
    "radii": [2.4, 2.8, 2.5, 1.9, 0.6],
    "sides": 10,
}

ITEMS = [
    {"id": "hair_short_01", "mesh": "SK_Hair_Short01", "material": "M_Hair_Short01", "kind": "hair", "rule": hair_short_rule},
    {"id": "hair_ponytail_01", "mesh": "SK_Hair_Ponytail01", "material": "M_Hair_Ponytail01", "kind": "hair", "rule": hair_ponytail_rule, "ponytail": PONYTAIL},
    {"id": "top_tank_01", "mesh": "SK_Top_Tank01", "material": "M_Top_Tank01", "kind": "top", "hides": ["torso"]},
]

# Hide regions keep a margin to the item's edge: at a raised edge (armholes in the concave armpit,
# lifted further by the chest morphs) you can look under the item at grazing angles, and a removed
# skin face there shows as a hole (M0 bug: gray/black strips at the armpits). Distance is measured
# to the item coverage's boundary vertices, in the basis and every shape key (cm).
REGIONS = {"torso": {"mesh": "SK_BodyA_Hide_torso", "from_item": "top_tank_01", "margin_cm": 3.0}}


def log(msg):
    print(f"[build_placeholder_items] {msg}", flush=True)


def parse_args():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    p = argparse.ArgumentParser()
    p.add_argument("--out", required=True)
    p.add_argument("--preview-dir", default="")
    return p.parse_args(argv)


# --- selection rules --------------------------------------------------------------------------

def weight_lookup(obj):
    idx = {g.index: g.name for g in obj.vertex_groups}

    def weights(v):
        return {idx[g.group]: g.weight for g in v.groups if g.group in idx}
    return weights


def material_faces(mesh, name):
    slot = [m.name for m in mesh.materials].index(name)
    return {p.index for p in mesh.polygons if p.material_index == slot}


def top_faces(body):
    """Faces (skin and underwear) whose vertices all belong to the torso by bone weights."""
    mesh = body.data
    weights = weight_lookup(body)
    eyes = material_faces(mesh, EYES_MATERIAL)
    covered = set()
    for v in mesh.vertices:
        w = weights(v)
        torso = sum(w.get(b, 0.0) for b in TORSO_BONES)
        arm = sum(w.get(b, 0.0) for b in ARM_BONES)
        if v.co.z >= TOP_MIN_Z and torso >= TOP_MIN_TORSO_WEIGHT and arm < TOP_MAX_ARM_WEIGHT and w.get("neck_01", 0.0) < TOP_MAX_NECK_WEIGHT:
            covered.add(v.index)
    return {p.index for p in mesh.polygons if p.index not in eyes and all(i in covered for i in p.vertices)}


def hair_faces(body, rule):
    mesh = body.data
    weights = weight_lookup(body)
    eyes = material_faces(mesh, EYES_MATERIAL)
    on_head = {v.index for v in mesh.vertices if weights(v).get("head", 0.0) >= HAIR_MIN_HEAD_WEIGHT}
    faces = set()
    for p in mesh.polygons:
        if p.index in eyes or not all(i in on_head for i in p.vertices):
            continue
        if rule(p.center):
            faces.add(p.index)
    return faces


def keep_largest_island(mesh, faces):
    """Drops stray faces the rules pick up (e.g. single faces at the hairline)."""
    by_vert = {}
    for f in faces:
        for v in mesh.polygons[f].vertices:
            by_vert.setdefault(v, []).append(f)
    seen, best = set(), set()
    for start in faces:
        if start in seen:
            continue
        island, stack = set(), [start]
        while stack:
            f = stack.pop()
            if f in island:
                continue
            island.add(f)
            for v in mesh.polygons[f].vertices:
                stack.extend(n for n in by_vert[v] if n not in island)
        seen |= island
        if len(island) > len(best):
            best = island
    return best


def away_from_boundary(obj, faces, margin):
    """Faces of `faces` whose vertices are all at least `margin` from the boundary of `faces`,
    in the basis and in every shape key (the boundary moves with the morphs)."""
    from mathutils import kdtree
    mesh = obj.data
    edge_use = {}
    for f in faces:
        for e in mesh.polygons[f].edge_keys:
            edge_use[e] = edge_use.get(e, 0) + 1
    boundary = sorted({v for e, n in edge_use.items() if n == 1 for v in e})
    shapes = [k.data for k in mesh.shape_keys.key_blocks] if mesh.shape_keys else [mesh.vertices]
    trees = []
    for shape in shapes:
        tree = kdtree.KDTree(len(boundary))
        for i, v in enumerate(boundary):
            tree.insert(shape[v].co, i)
        tree.balance()
        trees.append((shape, tree))
    return {f for f in faces
            if all(tree.find(shape[v].co)[2] >= margin for shape, tree in trees for v in mesh.polygons[f].vertices)}


# --- mesh building ----------------------------------------------------------------------------

def copy_faces(body, faces, name):
    """New object with only `faces` of the body (keeps vertex groups, shape keys, UVs) and the armature modifier."""
    obj = body.copy()
    obj.data = body.data.copy()
    obj.name = obj.data.name = name
    bpy.context.scene.collection.objects.link(obj)
    bm = bmesh.new()
    bm.from_mesh(obj.data)
    bm.faces.ensure_lookup_table()
    doomed = [f for f in bm.faces if f.index not in faces]
    bmesh.ops.delete(bm, geom=doomed, context="FACES_ONLY")
    loose = [v for v in bm.verts if not v.link_faces]
    bmesh.ops.delete(bm, geom=loose, context="VERTS")
    bm.to_mesh(obj.data)
    bm.free()
    obj.data.update()
    return obj


def set_single_material(obj, name, color):
    mat = bpy.data.materials.get(name) or bpy.data.materials.new(name)
    mat.diffuse_color = color
    obj.data.materials.clear()
    obj.data.materials.append(mat)
    for p in obj.data.polygons:
        p.material_index = 0


def per_key_normals(bm, layers):
    """Vertex normals of each shape (layer name -> list indexed by vert index)."""
    basis = [v.co.copy() for v in bm.verts]
    normals = {}
    for name, layer in layers.items():
        for v in bm.verts:
            v.co = v[layer] if layer is not None else basis[v.index]
        bm.normal_update()
        normals[name] = [v.normal.copy() for v in bm.verts]
    for v in bm.verts:
        v.co = basis[v.index]
    bm.normal_update()
    return normals


def make_shell(obj, outer, inner, tuck=EDGE_TUCK):
    """Turns the surface copy into an outer + inner (flipped) layer with a rim, offset per shape key.
    Boundary vertices of the inner layer go `tuck` below the skin, so the rim seals the edge."""
    bm = bmesh.new()
    bm.from_mesh(obj.data)
    bm.verts.ensure_lookup_table()
    bm.faces.ensure_lookup_table()
    shape = bm.verts.layers.shape
    layers = {"__basis": None}
    for key in obj.data.shape_keys.key_blocks[1:]:
        layers[key.name] = shape[key.name]
    basis_layer = shape.get("Basis")
    normals = per_key_normals(bm, layers)

    orig_verts = list(bm.verts)
    orig_faces = list(bm.faces)
    boundary = [(e, e.link_faces[0]) for e in bm.edges if e.is_boundary]
    edge_verts = {v for e, _ in boundary for v in e.verts}

    dup = bmesh.ops.duplicate(bm, geom=orig_verts + list(bm.edges) + orig_faces)
    vmap = dup["vert_map"]
    inner_faces = [f for f in dup["geom"] if isinstance(f, bmesh.types.BMFace)]
    bmesh.ops.reverse_faces(bm, faces=inner_faces)

    def offset(v, src, amount):
        for name, layer in layers.items():
            n = normals[name][src.index]
            if layer is None:
                v.co = src.co + n * amount
                if basis_layer is not None:
                    v[basis_layer] = v.co
            else:
                v[layer] = src[layer] + n * amount

    # Inner first (reads the original surface), then the outer layer in place.
    for v in orig_verts:
        offset(vmap[v], v, tuck if v in edge_verts else inner)
    surface = {v: (v.co.copy(), {name: v[layer].copy() for name, layer in layers.items() if layer is not None}) for v in orig_verts}
    for v in orig_verts:
        co, keys = surface[v]
        for name, layer in layers.items():
            n = normals[name][v.index]
            if layer is None:
                v.co = co + n * outer
                if basis_layer is not None:
                    v[basis_layer] = v.co
            else:
                v[layer] = keys[name] + n * outer

    for e, face in boundary:
        a, b = e.verts
        quad = bm.faces.new((a, b, vmap[b], vmap[a]))
        quad.material_index = 0
        # Flat rim with sharp edges: otherwise the rim (perpendicular to the layers) bends the smooth
        # vertex normals of both layers at the edge and draws a dark band along it.
        quad.smooth = False
        e.smooth = False
        inner_edge = bm.edges.get((vmap[a], vmap[b]))
        if inner_edge is not None:
            inner_edge.smooth = False
        quad.normal_update()
        mid = (a.co + b.co) * 0.5
        if quad.normal.dot(mid - face.calc_center_median()) < 0.0:
            quad.normal_flip()

    bm.to_mesh(obj.data)
    bm.free()
    obj.data.update()


def add_ponytail(obj, spec):
    """Tapered tube along spec points, weighted 100 % to the head bone. Each shape key moves the
    tube by the key's delta of the nearest shell vertex to the root (so it stays attached)."""
    mesh = obj.data
    keys = mesh.shape_keys.key_blocks
    root = spec["root"]
    nearest = min(range(len(mesh.vertices)), key=lambda i: (mesh.vertices[i].co - root).length)
    deltas = {k.name: k.data[nearest].co - keys[0].data[nearest].co for k in keys[1:]}

    bm = bmesh.new()
    bm.from_mesh(mesh)
    shape = bm.verts.layers.shape
    deform = bm.verts.layers.deform.verify()
    head_group = obj.vertex_groups["head"].index
    sides = spec["sides"]
    rings = []
    pts = spec["points"]
    for i, (p, r) in enumerate(zip(pts, spec["radii"])):
        d = (pts[min(i + 1, len(pts) - 1)] - pts[max(i - 1, 0)]).normalized()
        side = Vector((1.0, 0.0, 0.0))
        up = d.cross(side).normalized()
        ring = []
        for s in range(sides):
            a = 2.0 * math.pi * s / sides
            v = bm.verts.new(p + (side * math.cos(a) + up * math.sin(a)) * r)
            v[deform][head_group] = 1.0
            for k in keys:
                v[shape[k.name]] = v.co + deltas.get(k.name, Vector())
            ring.append(v)
        rings.append(ring)
    for r0, r1 in zip(rings, rings[1:]):
        for s in range(sides):
            f = bm.faces.new((r0[s], r0[(s + 1) % sides], r1[(s + 1) % sides], r1[s]))
            f.smooth = True
    # Winding (ring s, s+1 on this ring, then the next ring) faces outwards; caps face along the tube ends.
    for ring, flip in ((rings[0], True), (rings[-1], False)):
        cap = bm.faces.new(ring if not flip else list(reversed(ring)))
        cap.smooth = True
    bm.normal_update()
    bm.to_mesh(mesh)
    bm.free()
    mesh.update()


def max_key_deltas(obj):
    """Largest vertex movement (cm) of each shape key. Unreal drops morph targets that don't move
    any vertex, so items only carry the body morphs that reach them (e.g. no chest on hair)."""
    keys = obj.data.shape_keys.key_blocks
    basis = keys[0].data
    return {k.name: round(max(((k.data[i].co - basis[i].co).length for i in range(len(basis))), default=0.0), 3) for k in keys[1:]}


def triangles(obj):
    return sum(len(p.vertices) - 2 for p in obj.data.polygons)


def strip_shape_keys(obj):
    if obj.data.shape_keys:
        obj.shape_key_clear()


def export_fbx(obj, rig, path):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    rig.select_set(True)
    bpy.context.view_layer.objects.active = rig
    # Same settings as SK_BodyA.fbx (build_base_body.py): cm scene, no scaling, same rig axes.
    bpy.ops.export_scene.fbx(
        filepath=path, use_selection=True, object_types={"ARMATURE", "MESH"},
        apply_unit_scale=True, apply_scale_options="FBX_SCALE_NONE",
        mesh_smooth_type="FACE", use_mesh_modifiers=False, add_leaf_bones=False,
        primary_bone_axis="Y", secondary_bone_axis="X", armature_nodetype="NULL",
        use_armature_deform_only=True, bake_anim=False, use_custom_props=False)
    log(f"wrote {path}")


def render_previews(objs, body, out_dir):
    os.makedirs(out_dir, exist_ok=True)
    scene = bpy.context.scene
    scene.render.engine = "BLENDER_WORKBENCH"
    scene.display.shading.light = "STUDIO"
    scene.display.shading.color_type = "MATERIAL"
    scene.render.resolution_x, scene.render.resolution_y = 700, 1000
    cam_data = bpy.data.cameras.new("PreviewCam")
    cam_data.type = "ORTHO"
    cam_data.ortho_scale = 190.0
    cam_data.clip_end = 5000.0
    cam = bpy.data.objects.new("PreviewCam", cam_data)
    scene.collection.objects.link(cam)
    scene.camera = cam
    shots = [("front", (0, -500, 85), (math.radians(90), 0, 0)),
             ("back", (0, 500, 85), (math.radians(90), 0, math.radians(180))),
             ("side", (500, 0, 85), (math.radians(90), 0, math.radians(90)))]
    for item_id, obj in objs.items():
        for other in objs.values():
            other.hide_render = other is not obj
        for name, loc, rot in shots:
            cam.location, cam.rotation_euler = loc, rot
            scene.render.filepath = os.path.join(out_dir, f"{item_id}_{name}.png")
            bpy.ops.render.render(write_still=True)
    bpy.data.objects.remove(cam, do_unlink=True)


ITEM_COLORS = {
    "hair": (0.16, 0.10, 0.08, 1.0),
    "top": (0.30, 0.45, 0.70, 1.0),
}


def main():
    args = parse_args()
    out_dir = os.path.abspath(args.out)
    body = bpy.data.objects[BODY]
    rig = bpy.data.objects[RIG]
    if abs(bpy.context.scene.unit_settings.scale_length - 0.01) > 1e-6:
        raise RuntimeError("body_a.blend is not in centimeters (unit scale 0.01); rebuild it with build_base_body.py")
    body_mesh = body.data

    record = {"source_body": "ArtSource/MakeHuman/body_a/body_a.blend", "blender_version": bpy.app.version_string,
              "offsets_cm": {"hair": HAIR_OFFSETS, "top": TOP_OFFSETS, "edge_tuck": EDGE_TUCK}, "items": {}, "regions": {}}
    item_faces = {}
    objs = {}
    for item in ITEMS:
        if item["kind"] == "top":
            faces = top_faces(body)
            offsets = TOP_OFFSETS
        else:
            faces = hair_faces(body, item["rule"])
            offsets = HAIR_OFFSETS
        faces = keep_largest_island(body_mesh, faces)
        item_faces[item["id"]] = faces
        obj = copy_faces(body, faces, item["mesh"])
        set_single_material(obj, item["material"], ITEM_COLORS[item["kind"]])
        make_shell(obj, *offsets)
        if "ponytail" in item:
            add_ponytail(obj, item["ponytail"])
        strip_shape_keys(obj)   # the morphs come from the transfer step (see module docstring)
        objs[item["id"]] = obj
        record["items"][item["id"]] = {
            "mesh": item["mesh"], "material": item["material"], "kind": item["kind"],
            "body_faces": len(faces), "triangles": triangles(obj), "vertices": len(obj.data.vertices),
            "morphs": "from the morph transfer step (<mesh>.morphs.json next to the item mesh)",
            "hides_body_regions": item.get("hides", []),
        }
        log(f"{item['id']}: {len(faces)} body faces -> {triangles(obj)} triangles")

    skin = material_faces(body_mesh, SKIN_MATERIAL)
    region_objs = {}
    for region, spec in REGIONS.items():
        faces = away_from_boundary(body, item_faces[spec["from_item"]], spec["margin_cm"]) & skin
        obj = copy_faces(body, faces, spec["mesh"])
        strip_shape_keys(obj)
        set_single_material(obj, SKIN_MATERIAL, (0.8, 0.2, 0.2, 1.0))
        region_objs[region] = obj
        record["regions"][region] = {"mesh": spec["mesh"], "body_skin_faces": len(faces), "triangles": triangles(obj),
                                     "from_item": spec["from_item"], "margin_cm": spec["margin_cm"]}
        log(f"region {region}: {len(faces)} skin faces")

    for item in ITEMS:
        export_fbx(objs[item["id"]], rig, os.path.join(out_dir, item["id"], f"{item['mesh']}.src.fbx"))
    for region, spec in REGIONS.items():
        export_fbx(region_objs[region], rig, os.path.join(out_dir, "body_a_regions", f"{spec['mesh']}.fbx"))

    if args.preview_dir:
        body.hide_render = False
        render_previews(objs, body, os.path.abspath(args.preview_dir))

    prefs = bpy.context.preferences.filepaths
    saved_versions, prefs.save_version = prefs.save_version, 0
    try:
        bpy.ops.wm.save_as_mainfile(filepath=os.path.join(out_dir, "placeholders.blend"), compress=True, copy=True)
    finally:
        prefs.save_version = saved_versions

    with open(os.path.join(out_dir, "placeholders.build.json"), "w", encoding="utf-8") as f:
        json.dump(record, f, indent=2)
        f.write("\n")
    log("done")


main()
