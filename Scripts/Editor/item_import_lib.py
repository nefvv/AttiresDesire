"""Shared helpers of Scripts/Editor/import_item.py (spec §10.2): manifest loading, license conversion, mesh and texture import.

The rules (license completeness, budgets, naming) are NOT here: they live in C++ (ADEditor: UItemImportLibrary,
the validators), so the import script and `validate.ps1` agree. This module only moves data into Unreal.
"""

import glob
import json
import os
import subprocess

import unreal

REPO = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
ITEMS_ROOT = "/Game/AttiresDesire/Items"
SKELETON_PATH = "/Game/AttiresDesire/Characters/Base/{stem}/SK_{stem}_Skeleton"
LOD1_TRIANGLES = 0.5     # spec §7.3
LOD1_SCREEN_SIZE = 0.3   # same as the body

ACCESSORY_SLOTS = ("None", "Head", "Face", "Ears", "Neck", "Wrist", "Hand", "Waist", "Back")
SOURCES = ("Own", "MakeHuman", "OpenSource", "AIGenerated", "Commissioned", "Bought")


def log(msg):
    unreal.log(f"[import_item] {msg}")


def snake(name):
    out = ""
    for i, ch in enumerate(name):
        if ch.isupper() and i:
            out += "_"
        out += ch.upper()
    return out


ALIASES = {"AIGenerated": "AI_GENERATED"}


def enum_value(enum_cls, name, what):
    try:
        return getattr(enum_cls, ALIASES.get(name) or snake(name))
    except AttributeError:
        raise RuntimeError(f"manifest: unknown {what} '{name}'")


def save(asset):
    if not unreal.EditorAssetLibrary.save_loaded_asset(asset, only_if_is_dirty=False):
        raise RuntimeError(f"could not save {asset.get_path_name()}; is the file locked (git lfs lock)?")


def find_manifests(selector):
    """selector: a path to an item.json, an ItemId, or empty for every manifest under ArtSource/."""
    if selector and os.path.isfile(selector):
        return [os.path.abspath(selector)]
    found = []
    for root, _dirs, files in os.walk(os.path.join(REPO, "ArtSource")):
        if "item.json" in files:
            found.append(os.path.join(root, "item.json"))
    found.sort()
    if selector:
        found = [m for m in found if os.path.basename(os.path.dirname(m)) == selector]
        if not found:
            raise RuntimeError(f"no ArtSource/**/{selector}/item.json")
    return found


def load_manifest(path):
    with open(path, encoding="utf-8") as f:
        manifest = json.load(f)
    for key in ("itemId", "slot", "compatibleBases", "license"):
        if key not in manifest:
            raise RuntimeError(f"{path}: '{key}' missing")
    if os.path.basename(os.path.dirname(path)) != manifest["itemId"]:
        raise RuntimeError(f"{path}: the folder name must be the itemId '{manifest['itemId']}'")
    manifest["_dir"] = os.path.dirname(path)
    return manifest


def find_blender():
    """Blender 5.x for the morph transfer step: $AD_BLENDER, else the default install folder."""
    env = os.environ.get("AD_BLENDER", "")
    if env and os.path.isfile(env):
        return env
    candidates = sorted(glob.glob(r"C:\Program Files\Blender Foundation\Blender *\blender.exe"), reverse=True)
    if candidates:
        return candidates[0]
    raise RuntimeError("Blender not found for the morph transfer step (spec §5.2): set AD_BLENDER to blender.exe")


def run_morph_transfer(manifest):
    """Morph transfer step (spec §5.2, §10.2, D17): when the manifest has "morphSource" (draft FBX: skinned to the base
    skeleton, no shape keys), Scripts/Blender/transfer_body_morphs.py gives it every body slider morph of the first
    compatible base and writes `mesh` (+ <mesh>.morphs.json). Returns the morphs the output carries (required on the
    imported mesh), or [] when the manifest has no morphSource (the FBX is expected to carry them already)."""
    source = manifest.get("morphSource")
    if not source:
        return []
    base = manifest["compatibleBases"][0]
    body_blend = os.path.join(REPO, "ArtSource", "MakeHuman", base, f"{base}.blend")
    if not os.path.isfile(body_blend):
        raise RuntimeError(f"{manifest['itemId']}: {body_blend} not found: build the base body first (Scripts/Blender/build_base_body.py)")
    out = os.path.join(manifest["_dir"], manifest["mesh"])
    command = [find_blender(), "--background", "--python", os.path.join(REPO, "Scripts", "Blender", "transfer_body_morphs.py"), "--",
               "--body", body_blend, "--item", os.path.join(manifest["_dir"], source), "--out", out]
    log(f"{manifest['itemId']}: morph transfer from {base}: {' '.join(command[3:])}")
    result = subprocess.run(command, cwd=REPO, capture_output=True, text=True)
    for line in result.stdout.splitlines():
        if "[transfer_body_morphs]" in line:
            log(line.split("[transfer_body_morphs]", 1)[1].strip())
    if result.returncode != 0 or not os.path.isfile(out):
        raise RuntimeError(f"{manifest['itemId']}: morph transfer failed (exit {result.returncode}):\n" + "\n".join(result.stdout.splitlines()[-15:]))
    with open(os.path.splitext(out)[0] + ".morphs.json", encoding="utf-8") as f:
        return sorted(json.load(f)["carried"])


def hex_color(text):
    if not (len(text) == 7 and text[0] == "#"):
        raise RuntimeError(f"manifest: color '{text}' must be #RRGGBB")
    return unreal.Color(r=int(text[1:3], 16), g=int(text[3:5], 16), b=int(text[5:7], 16), a=255)


def license_record(manifest):
    """manifest["license"] -> unreal.AssetLicense. Missing record = the import fails (FR-133)."""
    data = manifest.get("license")
    if not data:
        raise RuntimeError(f"{manifest['itemId']}: license record missing (FR-133): add a 'license' block to item.json")
    if data.get("source") not in SOURCES:
        raise RuntimeError(f"{manifest['itemId']}: license.source must be one of {SOURCES}")
    lic = unreal.AssetLicense()
    lic.set_editor_property("source", enum_value(unreal.AssetSource, data["source"], "license source"))
    lic.set_editor_property("author", data.get("author", ""))
    lic.set_editor_property("spdx", data.get("spdx", ""))
    lic.set_editor_property("attribution", data.get("attribution", ""))
    lic.set_editor_property("origin_url", data.get("originUrl", ""))
    lic.set_editor_property("generator", data.get("generator", ""))
    lic.set_editor_property("terms_ref", data.get("termsRef", ""))
    lic.set_editor_property("approved_share_alike", bool(data.get("approvedShareAlike", False)))
    if data.get("createdAt"):
        y, m, d = (int(p) for p in data["createdAt"].split("-"))
        lic.set_editor_property("created_at", unreal.DateTime(y, m, d))
    problems = unreal.ItemImportLibrary.check_license(lic)
    if problems:
        raise RuntimeError(f"{manifest['itemId']}: license record incomplete (FR-133, CLAUDE.md §11): " + "; ".join(problems))
    return lic


def write_license_tags(asset, lic):
    # Same keys as ADEditor AssetLicense::*Key.
    tags = {}
    names = {unreal.AssetSource.OWN: "Own", unreal.AssetSource.MAKE_HUMAN: "MakeHuman", unreal.AssetSource.OPEN_SOURCE: "OpenSource",
             unreal.AssetSource.AI_GENERATED: "AIGenerated", unreal.AssetSource.COMMISSIONED: "Commissioned", unreal.AssetSource.BOUGHT: "Bought"}
    tags["AD.License.Source"] = names[lic.get_editor_property("source")]
    tags["AD.License.Author"] = lic.get_editor_property("author")
    tags["AD.License.Spdx"] = lic.get_editor_property("spdx")
    tags["AD.License.Attribution"] = lic.get_editor_property("attribution")
    tags["AD.License.OriginUrl"] = lic.get_editor_property("origin_url")
    tags["AD.License.Generator"] = lic.get_editor_property("generator")
    tags["AD.License.TermsRef"] = lic.get_editor_property("terms_ref")
    tags["AD.License.ApprovedShareAlike"] = "true" if lic.get_editor_property("approved_share_alike") else "false"
    for key, value in tags.items():
        unreal.EditorAssetLibrary.set_metadata_tag(asset, key, value)


def base_stem(base):
    return "".join(p.capitalize() for p in base.split("_"))


def import_skeletal(fbx, dest, expected_name, skeleton):
    if not os.path.isfile(fbx):
        raise RuntimeError(f"{fbx} not found")
    pipeline = unreal.InterchangeGenericAssetsPipeline()
    mesh = pipeline.get_editor_property("mesh_pipeline")
    mesh.set_editor_property("import_static_meshes", False)
    mesh.set_editor_property("import_skeletal_meshes", True)
    mesh.set_editor_property("import_morph_targets", True)
    mesh.set_editor_property("create_physics_asset", False)
    mesh.set_editor_property("build_nanite", False)  # CLAUDE.md §7
    pipeline.get_editor_property("material_pipeline").set_editor_property("import_materials", False)
    pipeline.get_editor_property("animation_pipeline").set_editor_property("import_animations", False)
    pipeline.set_editor_property("reimport_strategy", unreal.ReimportStrategyFlags.APPLY_PIPELINE_PROPERTIES)

    task = unreal.AssetImportTask()
    task.filename = fbx
    task.destination_path = dest
    task.automated = True
    task.replace_existing = True
    task.save = False
    task.set_editor_property("options", pipeline)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])

    path = f"{dest}/{expected_name}"
    asset = unreal.load_asset(path)
    if not isinstance(asset, unreal.SkeletalMesh):
        raise RuntimeError(f"import did not produce {path}: name the mesh in the FBX/manifest so the asset is called {expected_name}")
    # Interchange creates a skeleton and physics asset per mesh (UE 5.8); items use the body skeleton (same as import_placeholder_items.py).
    if not unreal.BodyAssetLibrary.assign_skeleton(asset, skeleton):
        raise RuntimeError(f"{path} does not fit the base skeleton (bones not in the skeleton, see LogADEditor)")
    asset.set_editor_property("physics_asset", None)
    return asset


def import_texture(png, dest, name, use):
    task = unreal.AssetImportTask()
    task.filename = png
    task.destination_path = dest
    task.destination_name = name
    task.automated = True
    task.replace_existing = True
    task.save = False
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    tex = unreal.load_asset(f"{dest}/{name}")
    if not isinstance(tex, unreal.Texture2D):
        raise RuntimeError(f"texture import of {png} failed")
    if use == "BC":
        tex.set_editor_property("srgb", True)
    elif use == "M":   # region mask (art style guide §2): linear, no compression artifacts on the channels
        tex.set_editor_property("srgb", False)
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
    elif use == "N":
        tex.set_editor_property("srgb", False)
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
    else:
        raise RuntimeError(f"texture use '{use}' must be BC, M or N")
    return tex


def delete_unlisted(dest, keep):
    """Interchange leaves materials / skeletons / physics assets around; the item folder holds only what the item uses."""
    for path in unreal.EditorAssetLibrary.list_assets(dest, recursive=False):
        name = path.split("/")[-1].split(".")[0]
        if name not in keep:
            unreal.EditorAssetLibrary.delete_asset(path)
            log(f"deleted unused {path}")
