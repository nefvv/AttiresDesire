"""Click-to-edit body regions of the base body (FR-010, FR-011, spec §8.2a, D28, D37).

Idempotent (safe to run twice). Run with the editor closed:
    ./Scripts/run_editor_script.ps1 Scripts/Editor/setup_body_regions.py

Does:
    * SK_BodyA_PhysicsAsset: replaces the generated bodies by one picking body per bone (capsules / a sphere on the head),
      defined below in the reference pose of body_a. They are the targets of the CreatorPick trace channel; they follow the
      bones (and with them the height slider's bone scale), the shapes keep their size.
    * DT_BodyRegions (row struct FBodyRegionRow): region -> physics bodies, item slots, category, camera framing, highlight capsules.
Binary assets touched (lock before running: git lfs lock): SK_BodyA_PhysicsAsset.uasset, DT_BodyRegions.uasset (new on the first run).
"""

import json
import unreal

DEST = "/Game/AttiresDesire/Characters/Base/BodyA"
MESH_PATH = DEST + "/SK_BodyA"
TABLE_PATH = DEST + "/DT_BodyRegions"

def v(x, y, z):
    return unreal.Vector(x, y, z)


def log(msg):
    unreal.log(f"[setup_body_regions] {msg}")


def mirror(point):
    return (-point[0], point[1], point[2])


# --- picking bodies: bone, end point A, end point B (reference pose component space, cm; +X left, +Y front, +Z up), radius -------------
# Sized for the body at the default sliders; the height slider moves the bodies with the bones, the shapes keep their size
# (about +-12 % at the extremes), so radii are a little generous.
BODIES = [
    ("pelvis", (-10, 0, 80), (10, 0, 80), 11.0),
    ("spine_01", (0, -1, 88), (0, -1, 98), 12.0),
    ("spine_03", (0, 1, 102), (0, 1, 125), 13.0),
    ("neck_01", (0, 0, 131), (0, 3, 140), 5.0),
    ("head", (0, 4, 150), (0, 4, 150), 10.5),
]
for side, sign in (("l", 1), ("r", -1)):
    arm = [
        (f"clavicle_{side}", (2, 2, 127.8), (15.4, 2, 126.3), 5.0),
        (f"upperarm_{side}", (15.4, 2, 126.3), (31.0, 2.4, 109.2), 5.5),
        (f"lowerarm_{side}", (31.0, 2.4, 109.2), (42.0, 15.9, 97.2), 4.5),
        (f"hand_{side}", (42.0, 15.9, 97.2), (46.9, 25.8, 87.8), 4.5),
        (f"thigh_{side}", (9.5, 1.7, 81.5), (13.4, 4.8, 44.6), 8.5),
        (f"calf_{side}", (13.4, 4.8, 44.6), (16.2, 3.3, 11.0), 6.0),
        (f"foot_{side}", (16.5, 3.0, 6.8), (17.1, 13.8, 1.1), 4.5),
        (f"ball_{side}", (17.1, 13.8, 1.1), (17.4, 20.0, 1.0), 3.5),
    ]
    for bone, a, b, r in arm:
        if sign < 0:
            a, b = mirror(a), mirror(b)
        BODIES.append((bone, a, b, r))


def seg(a, b, radius, off_a=(0, 0, 0), off_b=(0, 0, 0)):
    return {"BoneA": a, "BoneB": b, "OffsetA": dict(zip("XYZ", off_a)), "OffsetB": dict(zip("XYZ", off_b)), "Radius": radius}


def framing(focus, framed, elevation):
    return {"FocusHeightRatio": focus, "FramedHeightRatio": framed, "Elevation": elevation}


def zone(mn, mx):
    return {"Min": dict(zip("XYZ", mn)), "Max": dict(zip("XYZ", mx))}


def both(bone_fmt):
    return [bone_fmt.format(s) for s in ("l", "r")]


def regions():
    hair_group = 4  # CharacterColors::Hair (CharacterApply.h); a test checks it
    arms = []
    for s in ("l", "r"):
        arms += [seg(f"clavicle_{s}", f"upperarm_{s}", 5.5),
                 seg(f"upperarm_{s}", f"lowerarm_{s}", 5.5),
                 seg(f"lowerarm_{s}", f"middle_03_{s}", 5.0)]
    legs = [seg("thigh_l", "thigh_r", 10.5)]
    for s in ("l", "r"):
        legs += [seg(f"thigh_{s}", f"calf_{s}", 8.5)]
    legs += [seg("calf_l", "foot_l", 6.5), seg("calf_r", "foot_r", 6.5)]
    feet = []
    for s in ("l", "r"):
        feet += [seg(f"foot_{s}", f"ball_{s}", 5.5), seg(f"ball_{s}", f"ball_{s}", 4.5, off_b=(0, 6, 0))]

    def row(name, display, category, sub, bodies, slots, frame, highlight, **extra):
        r = {"Name": name, "DisplayName": f'NSLOCTEXT("BodyRegions", "{name}", "{display}")', "Category": category, "SubSection": sub,
             "PickBodies": bodies, "ItemSlots": slots, "Framing": frame, "Highlight": highlight}
        r.update(extra)
        return r

    return [
        row("face", "Face", "face", "", ["head"], ["Eyes", "Brows", "Mouth", "Lipstick", "Blush", "Eyeshadow", "Eyeliner", "FaceDetail"],
            framing(0.93, 0.24, 2.0), [seg("head", "head", 11.5, off_a=(0, 0, 5), off_b=(0, 0, 5))]),
        # Hair claims the top and back of the head (the head body's zones); it can only be picked while hair is worn.
        row("hair", "Hair", "hair", "", ["head"], ["Hair"], framing(0.95, 0.30, 8.0),
            [seg("head", "head", 12.5, off_a=(0, 2, 153), off_b=(0, 2, 153)), seg("head", "head", 8.0, off_a=(0, -2, 150), off_b=(0, -9, 126))],
            PickPriority=10, bRequiresItem=True, HighlightColorGroup=hair_group,
            PickZones=[zone((-20, -20, 155), (20, 30, 200)), zone((-20, -20, 140), (20, 3, 200))]),
        row("torso", "Torso", "body", "torso", ["spine_01", "spine_03", "neck_01"], ["Top", "Outerwear", "FullBody"], framing(0.66, 0.42, 4.0),
            [seg("spine_01", "spine_03", 13.5), seg("spine_03", "neck_01", 12.5), seg("neck_01", "head", 5.0, off_b=(0, 0, -3))]),
        row("arms", "Arms", "body", "arms", ["clavicle_l", "upperarm_l", "lowerarm_l", "hand_l", "clavicle_r", "upperarm_r", "lowerarm_r", "hand_r"], [],
            framing(0.70, 0.46, 4.0), arms),
        row("legs", "Legs", "body", "legs", ["pelvis", "thigh_l", "calf_l", "thigh_r", "calf_r"], ["Bottom", "Legwear"], framing(0.30, 0.62, 3.0), legs),
        row("feet", "Feet", "outfit", "shoes", ["foot_l", "ball_l", "foot_r", "ball_r"], ["Shoes"], framing(0.04, 0.20, 15.0), feet),
    ]


def build_bodies(mesh):
    specs = []
    for bone, a, b, r in BODIES:
        s = unreal.PickBodySpec()
        s.set_editor_property("bone", bone)
        s.set_editor_property("a", v(*a))
        s.set_editor_property("b", v(*b))
        s.set_editor_property("radius", r)
        specs.append(s)
    if not unreal.BodyAssetLibrary.build_pick_physics_asset(mesh, specs):
        raise RuntimeError("could not build the picking bodies")
    pa = mesh.get_editor_property("physics_asset")
    if not unreal.EditorAssetLibrary.save_loaded_asset(pa, only_if_is_dirty=False):
        raise RuntimeError(f"could not save {pa.get_path_name()}; is the file locked (git lfs lock)?")
    log(f"{len(specs)} picking bodies in {pa.get_name()}")


def ensure_table():
    if unreal.EditorAssetLibrary.does_asset_exist(TABLE_PATH):
        table = unreal.load_asset(TABLE_PATH)
    else:
        factory = unreal.DataTableFactory()
        factory.set_editor_property("struct", unreal.BodyRegionRow.static_struct())
        table = unreal.AssetToolsHelpers.get_asset_tools().create_asset("DT_BodyRegions", DEST, unreal.DataTable, factory)
    rows = regions()
    if not unreal.DataTableFunctionLibrary.fill_data_table_from_json_string(table, json.dumps(rows)):
        raise RuntimeError("could not fill DT_BodyRegions")
    if not unreal.EditorAssetLibrary.save_loaded_asset(table, only_if_is_dirty=False):
        raise RuntimeError(f"could not save {TABLE_PATH}; is the file locked (git lfs lock)?")
    log(f"DT_BodyRegions rows: {[r['Name'] for r in rows]}")


def main():
    mesh = unreal.load_asset(MESH_PATH)
    build_bodies(mesh)
    ensure_table()
    log("done")


main()
