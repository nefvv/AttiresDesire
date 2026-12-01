"""Creates or rebuilds the creator stage map L_CreatorStage (FR-001, spec Â§6.2).

Idempotent: if the map exists it is loaded, every actor tagged ADStage is removed and the stage
is rebuilt with the same settings, then the map is saved.

Run in the editor (Python console, MCP) or headless:
    UnrealEditor-Cmd.exe AttiresDesire.uproject -run=pythonscript -script="Scripts/Editor/create_creator_stage.py"

Contents: key (directional), fill (point) and rim (spot) light, a low sky light for ambient,
ACreatorBackdrop, ACreatorCharacter with the base body SK_BodyA + DT_BodySliders and, if built,
CO_Character + all item definitions (Scripts/Editor/build_character_object.py), player start,
unbound post-process volume (manual exposure, subtle bloom), game mode override ACreatorGameMode,
the toon look settings DA_ToonLook on the character (Scripts/Editor/create_toon_materials.py).

Then L_PerfTest (spec §7.6) is rebuilt as a copy of the stage plus an APerfTestDirector, which runs
the scripted performance sequence when the game starts with -perftest (Scripts/perf.ps1).
"""

import unreal

MAP_PATH = "/Game/AttiresDesire/Maps/L_CreatorStage"
BODY_PATH = "/Game/AttiresDesire/Characters/Base/BodyA/SK_BodyA"
SLIDERS_PATH = "/Game/AttiresDesire/Characters/Base/BodyA/DT_BodySliders"
CHARACTER_OBJECT_PATH = "/Game/AttiresDesire/Characters/Base/CO_Character"
ITEMS_ROOT = "/Game/AttiresDesire/Items"
LOOK_SETTINGS_PATH = "/Game/AttiresDesire/Materials/Toon/DA_ToonLook"
PERF_MAP_PATH = "/Game/AttiresDesire/Maps/L_PerfTest"
STAGE_TAG = "ADStage"


def log(msg):
    unreal.log(f"[create_creator_stage] {msg}")


def open_or_create_map():
    level_subsystem = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    if unreal.EditorAssetLibrary.does_asset_exist(MAP_PATH):
        log(f"loading {MAP_PATH}")
        if not level_subsystem.load_level(MAP_PATH):
            raise RuntimeError(f"could not load {MAP_PATH}")
    else:
        log(f"creating {MAP_PATH}")
        if not level_subsystem.new_level(MAP_PATH):
            raise RuntimeError(f"could not create {MAP_PATH}")
    return level_subsystem


def clear_stage(actor_subsystem):
    removed = 0
    for actor in actor_subsystem.get_all_level_actors():
        if STAGE_TAG in [str(t) for t in actor.tags]:
            actor_subsystem.destroy_actor(actor)
            removed += 1
    log(f"removed {removed} existing stage actors")


def spawn(actor_subsystem, actor_class, label, location, rotation=unreal.Rotator(0, 0, 0)):
    actor = actor_subsystem.spawn_actor_from_class(actor_class, location, rotation)
    if actor is None:
        raise RuntimeError(f"could not spawn {label}")
    actor.set_actor_label(label)
    actor.tags = list(actor.tags) + [STAGE_TAG]
    actor.set_folder_path("Stage")
    return actor


def look_at(src, dst):
    return unreal.MathLibrary.find_look_at_rotation(src, dst)


def build_lights(actor_subsystem):
    # Subject faces +X, its right side is +Y. Key from front-right above, fill front-left, rim behind.
    key = spawn(actor_subsystem, unreal.DirectionalLight, "KeyLight", unreal.Vector(0, 0, 400),
                unreal.Rotator(roll=0, pitch=-40, yaw=-135))
    kc = key.light_component
    kc.set_mobility(unreal.ComponentMobility.MOVABLE)
    kc.set_intensity(4.0)  # lux
    kc.set_light_color(unreal.LinearColor(1.0, 0.95, 0.88, 1.0))
    kc.set_cast_shadows(True)

    fill_loc = unreal.Vector(320, -260, 150)
    fill = spawn(actor_subsystem, unreal.PointLight, "FillLight", fill_loc)
    fc = fill.point_light_component
    fc.set_mobility(unreal.ComponentMobility.MOVABLE)
    fc.set_intensity_units(unreal.LightUnits.CANDELAS)
    fc.set_intensity(14.0)
    fc.set_attenuation_radius(1500.0)
    fc.set_light_color(unreal.LinearColor(0.80, 0.87, 1.0, 1.0))
    fc.set_cast_shadows(False)

    rim_loc = unreal.Vector(-260, 140, 260)
    rim = spawn(actor_subsystem, unreal.SpotLight, "RimLight", rim_loc,
                look_at(rim_loc, unreal.Vector(0, 0, 140)))
    rc = rim.spot_light_component
    rc.set_mobility(unreal.ComponentMobility.MOVABLE)
    rc.set_intensity_units(unreal.LightUnits.CANDELAS)
    rc.set_intensity(90.0)
    rc.set_attenuation_radius(1200.0)
    rc.set_inner_cone_angle(20.0)
    rc.set_outer_cone_angle(38.0)
    rc.set_light_color(unreal.LinearColor(0.90, 0.95, 1.0, 1.0))
    rc.set_cast_shadows(False)

    sky = spawn(actor_subsystem, unreal.SkyLight, "AmbientSkyLight", unreal.Vector(0, 0, 300))
    sc = sky.light_component
    sc.set_mobility(unreal.ComponentMobility.MOVABLE)
    sc.set_editor_property("source_type", unreal.SkyLightSourceType.SLS_CAPTURED_SCENE)
    sc.set_intensity(0.35)
    sc.set_cast_shadows(False)


def build_post_process(actor_subsystem):
    ppv = spawn(actor_subsystem, unreal.PostProcessVolume, "StagePostProcess", unreal.Vector(0, 0, 0))
    ppv.set_editor_property("unbound", True)
    s = ppv.get_editor_property("settings")
    # Manual exposure: the toon look needs a stable brightness while the camera moves.
    s.set_editor_property("override_auto_exposure_method", True)
    s.set_editor_property("auto_exposure_method", unreal.AutoExposureMethod.AEM_MANUAL)
    s.set_editor_property("override_auto_exposure_apply_physical_camera_exposure", True)
    s.set_editor_property("auto_exposure_apply_physical_camera_exposure", False)
    s.set_editor_property("override_auto_exposure_bias", True)
    s.set_editor_property("auto_exposure_bias", 0.0)
    # Subtle bloom (spec Â§6.2); color grading LUT comes with the toon look work (D16).
    s.set_editor_property("override_bloom_intensity", True)
    s.set_editor_property("bloom_intensity", 0.3)
    # No motion blur: orbiting and preset blends should stay sharp in a creator viewport.
    s.set_editor_property("override_motion_blur_amount", True)
    s.set_editor_property("motion_blur_amount", 0.0)
    s.set_editor_property("override_vignette_intensity", True)
    s.set_editor_property("vignette_intensity", 0.25)
    ppv.set_editor_property("settings", s)


def build_character(actor_subsystem):
    body = unreal.load_asset(BODY_PATH)
    sliders = unreal.load_asset(SLIDERS_PATH)
    if body is None or sliders is None:
        raise RuntimeError("base body assets missing: run Scripts/Editor/import_base_body.py first")
    character = spawn(actor_subsystem, unreal.CreatorCharacter, "CreatorCharacter", unreal.Vector(0, 0, 0))
    character.set_editor_property("body_sliders", sliders)
    mesh = character.get_editor_property("body")
    mesh.set_skeletal_mesh_asset(body)

    # Items (M0, D17/D18): the Mutable object and the item list stand in for the item catalog (M1).
    if unreal.EditorAssetLibrary.does_asset_exist(CHARACTER_OBJECT_PATH):
        character.set_editor_property("character_object", unreal.load_asset(CHARACTER_OBJECT_PATH))
        registry = unreal.AssetRegistryHelpers.get_asset_registry()
        items = [d.get_asset() for d in registry.get_assets_by_path(ITEMS_ROOT, recursive=True)]
        items = sorted((i for i in items if isinstance(i, unreal.ItemDefinition)), key=lambda i: str(i.get_editor_property("item_id")))
        character.set_editor_property("items", items)
        log(f"character items: {[str(i.get_editor_property('item_id')) for i in items]}")
    else:
        log("CO_Character not built yet: the character has no items")

    if unreal.EditorAssetLibrary.does_asset_exist(LOOK_SETTINGS_PATH):
        character.set_editor_property("look_settings", unreal.load_asset(LOOK_SETTINGS_PATH))
        log("character look settings: DA_ToonLook")
    else:
        log("DA_ToonLook not built yet: no toon look variants")


def main():
    level_subsystem = open_or_create_map()
    actor_subsystem = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    clear_stage(actor_subsystem)

    spawn(actor_subsystem, unreal.CreatorBackdrop, "Backdrop", unreal.Vector(0, 0, 0))
    build_character(actor_subsystem)
    spawn(actor_subsystem, unreal.PlayerStart, "PlayerStart", unreal.Vector(400, 0, 100),
          unreal.Rotator(roll=0, pitch=0, yaw=180))
    build_lights(actor_subsystem)
    build_post_process(actor_subsystem)

    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    world.get_world_settings().set_editor_property("default_game_mode", unreal.CreatorGameMode.static_class())

    if not level_subsystem.save_current_level():
        raise RuntimeError("could not save the level")
    log(f"saved {MAP_PATH}")
    build_perf_map(level_subsystem)


def build_perf_map(level_subsystem):
    """L_PerfTest = the stage (same lights, character, items, look) + the perf director."""
    if unreal.EditorAssetLibrary.does_asset_exist(PERF_MAP_PATH):
        if not unreal.EditorAssetLibrary.delete_asset(PERF_MAP_PATH):
            raise RuntimeError(f"could not replace {PERF_MAP_PATH}; is the file locked (git lfs lock)?")
    if not unreal.EditorAssetLibrary.duplicate_asset(MAP_PATH, PERF_MAP_PATH):
        raise RuntimeError(f"could not create {PERF_MAP_PATH}")
    if not level_subsystem.load_level(PERF_MAP_PATH):
        raise RuntimeError(f"could not load {PERF_MAP_PATH}")
    actor_subsystem = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    spawn(actor_subsystem, unreal.PerfTestDirector, "PerfTestDirector", unreal.Vector(0, -300, 0))
    if not level_subsystem.save_current_level():
        raise RuntimeError(f"could not save {PERF_MAP_PATH}")
    log(f"saved {PERF_MAP_PATH} (stage + PerfTestDirector)")


main()
