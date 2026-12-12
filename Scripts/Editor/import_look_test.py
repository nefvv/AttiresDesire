"""Imports the anime-face look-test model for the toon comparison (spec §13 M0, D26; look test only).

Idempotent: reimports over the existing assets, rewrites material instances and license metadata.
Source: ArtSource/LookTest/seed_san/ (Scripts/Blender/convert_look_test.py). Run with the editor closed:
    ./Scripts/run_editor_script.ps1 Scripts/Editor/import_look_test.py

Creates under /Game/AttiresDesire/LookTest/SeedSan/ (folder never cooked, Config/DefaultGame.ini):
    SK_SeedSan (+ its own skeleton; no physics asset), Textures/T_SeedSan_*,
    MI_SeedSan_<slot>: instances of M_Placeholder / M_PlaceholderMasked with the glTF base color
    texture and factor, so the toon variants (ToonMaterials::MakeToonInstance) pick them up.
Spawned in play with `ad.LookTest on` (UCreatorLookTestSettings).
"""

import json
import os
import sys

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import placeholder_material  # noqa: E402

REPO = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
SOURCE = os.path.join(REPO, "ArtSource", "LookTest", "seed_san")
DEST = "/Game/AttiresDesire/LookTest/SeedSan"
TEX_DEST = DEST + "/Textures"
MESH_NAME = "SK_SeedSan"

LICENSE_TAGS = {
    "AD.License.Source": "OpenSource",
    "AD.License.Author": "VirtualCast, Inc. (converted for a look test, Scripts/Blender/convert_look_test.py)",
    "AD.License.Spdx": "LicenseRef-VRM-Public-License-1.0",
    "AD.License.Attribution": "Seed-san model by VirtualCast, Inc. (VRM Public License 1.0)",
    "AD.License.OriginUrl": "https://github.com/vrm-c/vrm-specification/tree/master/samples/Seed-san",
    "AD.License.TermsRef": "ArtSource/licenses/vrm-seed-san.md",
}


def log(msg):
    unreal.log(f"[import_look_test] {msg}")


def save(asset):
    if not unreal.EditorAssetLibrary.save_loaded_asset(asset, only_if_is_dirty=False):
        raise RuntimeError(f"could not save {asset.get_path_name()}; is the file locked (git lfs lock)?")


def tag_license(asset):
    for key, value in LICENSE_TAGS.items():
        unreal.EditorAssetLibrary.set_metadata_tag(asset, key, value)
    save(asset)


def run_tasks(tasks):
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)


def import_textures(record):
    names = sorted({m["texture"] for m in record["materials"].values() if m["texture"]})
    tasks = []
    for name in names:
        task = unreal.AssetImportTask()
        task.filename = os.path.join(SOURCE, "textures", name)
        task.destination_path = TEX_DEST
        task.destination_name = os.path.splitext(name)[0]
        task.automated = True
        task.replace_existing = True
        task.save = False
        tasks.append(task)
    run_tasks(tasks)
    textures = {}
    for name in names:
        tex = unreal.load_asset(f"{TEX_DEST}/{os.path.splitext(name)[0]}")
        if not isinstance(tex, unreal.Texture2D):
            raise RuntimeError(f"texture {name} did not import")
        tex.set_editor_property("srgb", True)
        tag_license(tex)
        textures[name] = tex
    log(f"textures: {len(textures)}")
    return textures


def import_mesh():
    pipeline = unreal.InterchangeGenericAssetsPipeline()
    mesh = pipeline.get_editor_property("mesh_pipeline")
    mesh.set_editor_property("import_static_meshes", False)
    mesh.set_editor_property("import_skeletal_meshes", True)
    mesh.set_editor_property("import_morph_targets", False)
    mesh.set_editor_property("create_physics_asset", False)
    mesh.set_editor_property("build_nanite", False)  # CLAUDE.md §7
    pipeline.get_editor_property("material_pipeline").set_editor_property("import_materials", False)
    pipeline.get_editor_property("animation_pipeline").set_editor_property("import_animations", False)
    pipeline.set_editor_property("reimport_strategy", unreal.ReimportStrategyFlags.APPLY_PIPELINE_PROPERTIES)
    task = unreal.AssetImportTask()
    task.filename = os.path.join(SOURCE, f"{MESH_NAME}.fbx")
    task.destination_path = DEST
    task.automated = True
    task.replace_existing = True
    task.save = False
    task.set_editor_property("options", pipeline)
    run_tasks([task])
    asset = unreal.load_asset(f"{DEST}/{MESH_NAME}")
    if not isinstance(asset, unreal.SkeletalMesh):
        raise RuntimeError(f"import did not produce {DEST}/{MESH_NAME}")
    asset.set_editor_property("physics_asset", None)
    return asset


def assign_materials(mesh, record, textures):
    materials = list(mesh.get_editor_property("materials"))
    assigned = []
    for i, slot in enumerate(materials):
        slot_name = str(slot.get_editor_property("material_slot_name"))
        rec = record["materials"].get(slot_name)
        if rec is None:
            raise RuntimeError(f"slot {slot_name} has no material record in seed_san.build.json")
        factor = rec["color"]
        color = unreal.LinearColor(factor[0], factor[1], factor[2], factor[3] if len(factor) > 3 else 1.0)  # glTF factors are linear
        texture = textures.get(rec["texture"]) if rec["texture"] else None
        masked = rec["alphaMode"] != "OPAQUE"
        mi = placeholder_material.ensure_instance(DEST, f"MI_SeedSan_{slot_name}", color, texture, masked)
        slot.set_editor_property("material_interface", mi)
        materials[i] = slot
        assigned.append(f"{slot_name}{' (masked)' if masked else ''}")
    mesh.set_editor_property("materials", materials)
    log(f"material slots: {assigned}")


def delete_leftovers(keep_prefixes):
    for path in unreal.EditorAssetLibrary.list_assets(DEST, recursive=False):
        name = path.split("/")[-1].split(".")[0]
        if name.endswith("_PhysicsAsset") or not any(name.startswith(p) for p in keep_prefixes):
            unreal.EditorAssetLibrary.delete_asset(path)
            log(f"deleted unused {path}")


def main():
    with open(os.path.join(SOURCE, "seed_san.build.json"), encoding="utf-8") as f:
        record = json.load(f)
    textures = import_textures(record)
    mesh = import_mesh()
    assign_materials(mesh, record, textures)
    tag_license(mesh)
    skeleton = mesh.get_editor_property("skeleton")
    if skeleton:
        tag_license(skeleton)
    delete_leftovers([MESH_NAME, "MI_SeedSan_"])
    log(f"done: {DEST}/{MESH_NAME} ({record['triangles']} triangles, {record['bones']} bones, {record['height_cm']} cm)")


main()
