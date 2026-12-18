"""
Build the /SSMS/Maps/SSMSSample scene in UE 5.8 and capture comparison screenshots
for Screen Space Multiple Scattering (SSMS).

Run via UE 5.8 Editor:
    UnrealEditor.exe <Project>.uproject -ExecCmds="py f:/GitHub/SSFog/Scripts/build_and_capture_sample.py" -Unattended -NoSplash -NoSound -ResX=1280 -ResY=720 -Windowed
"""

import os
import shutil
import unreal

OUTPUT_DIR = r"E:\tests\SSMS_UE58_20261218\Screenshots"
MAP_PATH = "/SSMS/Maps/SSMSSample"
MAT_FOLDER = "/SSMS/Materials"

_tick_handle = None


def log(msg: str) -> None:
    unreal.log(f"[SSMS_Sample] {msg}")


def get_enum(name: str):
    if hasattr(unreal, name):
        return getattr(unreal, name)
    return getattr(unreal, f"E{name}")


def exec_cmd(world, cmd: str) -> None:
    unreal.SystemLibrary.execute_console_command(world, cmd)


def get_or_create_material(asset_name: str) -> unreal.Material:
    asset_path = f"{MAT_FOLDER}/{asset_name}"
    if unreal.EditorAssetLibrary.does_asset_exist(asset_path):
        mat = unreal.EditorAssetLibrary.load_asset(asset_path)
        if isinstance(mat, unreal.Material):
            unreal.MaterialEditingLibrary.delete_all_material_expressions(mat)
            return mat

    asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
    return asset_tools.create_asset(
        asset_name, MAT_FOLDER, unreal.Material, unreal.MaterialFactoryNew()
    )


def get_or_create_material_instance(
    asset_name: str, parent: unreal.MaterialInterface
) -> unreal.MaterialInstanceConstant:
    asset_path = f"{MAT_FOLDER}/{asset_name}"
    if unreal.EditorAssetLibrary.does_asset_exist(asset_path):
        mi = unreal.EditorAssetLibrary.load_asset(asset_path)
        if isinstance(mi, unreal.MaterialInstanceConstant):
            mi.set_editor_property("parent", parent)
            return mi

    asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
    mi = asset_tools.create_asset(
        asset_name,
        MAT_FOLDER,
        unreal.MaterialInstanceConstant,
        unreal.MaterialInstanceConstantFactoryNew(),
    )
    mi.set_editor_property("parent", parent)
    return mi


def build_materials():
    mel = unreal.MaterialEditingLibrary

    # 1. Dark matte architectural stone material
    stone_mat = get_or_create_material("M_SSMS_DarkStone")
    base_color = mel.create_material_expression(
        stone_mat, unreal.MaterialExpressionConstant3Vector, -300, -100
    )
    base_color.set_editor_property(
        "constant", unreal.LinearColor(0.055, 0.065, 0.085, 1.0)
    )
    roughness = mel.create_material_expression(
        stone_mat, unreal.MaterialExpressionConstant, -300, 80
    )
    roughness.set_editor_property("r", 0.78)
    mel.connect_material_property(
        base_color, "", unreal.MaterialProperty.MP_BASE_COLOR
    )
    mel.connect_material_property(
        roughness, "", unreal.MaterialProperty.MP_ROUGHNESS
    )
    mel.recompile_material(stone_mat)
    unreal.EditorAssetLibrary.save_asset(stone_mat.get_path_name(), False)

    # 2. HDR emissive beacon base material
    beacon_mat = get_or_create_material("M_SSMS_EmissiveBeacon")
    color_param = mel.create_material_expression(
        beacon_mat, unreal.MaterialExpressionVectorParameter, -450, -100
    )
    color_param.set_editor_property("parameter_name", "EmissiveColor")
    color_param.set_editor_property(
        "default_value", unreal.LinearColor(1.0, 0.85, 0.65, 1.0)
    )
    strength_param = mel.create_material_expression(
        beacon_mat, unreal.MaterialExpressionScalarParameter, -450, 120
    )
    strength_param.set_editor_property("parameter_name", "EmissiveStrength")
    strength_param.set_editor_property("default_value", 30.0)

    mul = mel.create_material_expression(
        beacon_mat, unreal.MaterialExpressionMultiply, -200, 0
    )
    mel.connect_material_expressions(color_param, "", mul, "A")
    mel.connect_material_expressions(strength_param, "", mul, "B")
    mel.connect_material_property(
        mul, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR
    )

    dark_base = mel.create_material_expression(
        beacon_mat, unreal.MaterialExpressionConstant3Vector, -200, -180
    )
    dark_base.set_editor_property(
        "constant", unreal.LinearColor(0.02, 0.02, 0.02, 1.0)
    )
    mel.connect_material_property(
        dark_base, "", unreal.MaterialProperty.MP_BASE_COLOR
    )
    mel.recompile_material(beacon_mat)
    unreal.EditorAssetLibrary.save_asset(beacon_mat.get_path_name(), False)

    # 3. Color instances for beacons
    specs = [
        ("MI_Beacon_Warm", unreal.LinearColor(1.0, 0.56, 0.18, 1.0), 85.0),
        ("MI_Beacon_Cyan", unreal.LinearColor(0.22, 0.78, 1.0, 1.0), 80.0),
        ("MI_Beacon_White", unreal.LinearColor(0.95, 0.97, 1.0, 1.0), 110.0),
    ]
    instances = {}
    for name, col, strength in specs:
        mi = get_or_create_material_instance(name, beacon_mat)
        mel.set_material_instance_vector_parameter_value(
            mi, "EmissiveColor", col
        )
        mel.set_material_instance_scalar_parameter_value(
            mi, "EmissiveStrength", strength
        )
        mel.update_material_instance(mi)
        unreal.EditorAssetLibrary.save_asset(mi.get_path_name(), False)
        instances[name] = mi

    return stone_mat, instances


def spawn_mesh(
    actor_sub: unreal.EditorActorSubsystem,
    mesh: unreal.StaticMesh,
    material: unreal.MaterialInterface,
    location: unreal.Vector,
    scale: unreal.Vector,
    rotation: unreal.Rotator = unreal.Rotator(0.0, 0.0, 0.0),
    label: str = "",
) -> unreal.StaticMeshActor:
    actor = actor_sub.spawn_actor_from_class(
        unreal.StaticMeshActor, location, rotation
    )
    smc = actor.static_mesh_component
    smc.set_static_mesh(mesh)
    smc.set_material(0, material)
    actor.set_actor_scale3d(scale)
    if label:
        actor.set_actor_label(label)
    return actor


def spawn_beacon(
    actor_sub: unreal.EditorActorSubsystem,
    sphere_mesh: unreal.StaticMesh,
    material: unreal.MaterialInterface,
    location: unreal.Vector,
    sphere_scale: float,
    light_color: unreal.LinearColor,
    light_intensity: float,
    attenuation_radius: float,
    label: str,
) -> None:
    mesh_actor = spawn_mesh(
        actor_sub,
        sphere_mesh,
        material,
        location,
        unreal.Vector(sphere_scale, sphere_scale, sphere_scale),
        label=f"{label}_Mesh",
    )
    mesh_actor.static_mesh_component.set_cast_shadow(False)

    pt_actor = actor_sub.spawn_actor_from_class(
        unreal.PointLight, location, unreal.Rotator(0.0, 0.0, 0.0)
    )
    pt_actor.set_actor_label(f"{label}_Light")
    plc = pt_actor.point_light_component
    plc.set_intensity(light_intensity)
    plc.set_light_color(light_color)
    plc.set_attenuation_radius(attenuation_radius)
    plc.set_source_radius(sphere_scale * 50.0)
    plc.set_cast_shadows(True)


def build_scene(stone_mat, beacon_instances):
    level_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)

    world = unreal.EditorLoadingAndSavingUtils.new_blank_map(False)

    plane_mesh = unreal.EditorAssetLibrary.load_asset(
        "/Engine/BasicShapes/Plane.Plane"
    )
    cube_mesh = unreal.EditorAssetLibrary.load_asset(
        "/Engine/BasicShapes/Cube.Cube"
    )
    sphere_mesh = unreal.EditorAssetLibrary.load_asset(
        "/Engine/BasicShapes/Sphere.Sphere"
    )

    # Ground plane (large enough to cover horizon smoothly)
    spawn_mesh(
        actor_sub,
        plane_mesh,
        stone_mat,
        unreal.Vector(3500.0, 0.0, 0.0),
        unreal.Vector(2000.0, 2000.0, 1.0),
        label="GroundPlane",
    )

    # Architectural corridor pillars & overhead beams from X = 600 to 7200 cm
    for idx, x in enumerate(range(600, 7400, 650)):
        for side_name, y in (("L", -520.0), ("R", 520.0)):
            spawn_mesh(
                actor_sub,
                cube_mesh,
                stone_mat,
                unreal.Vector(float(x), y, 360.0),
                unreal.Vector(0.9, 0.9, 7.2),
                label=f"Pillar_{idx}_{side_name}",
            )
        if idx % 2 == 0:
            spawn_mesh(
                actor_sub,
                cube_mesh,
                stone_mat,
                unreal.Vector(float(x), 0.0, 740.0),
                unreal.Vector(0.85, 11.4, 0.7),
                label=f"Beam_{idx}",
            )

    # Distant silhouette towers to show depth layering through dense fog
    spawn_mesh(
        actor_sub,
        cube_mesh,
        stone_mat,
        unreal.Vector(8200.0, -260.0, 600.0),
        unreal.Vector(2.2, 2.2, 12.0),
        label="FarTower_Left",
    )
    spawn_mesh(
        actor_sub,
        cube_mesh,
        stone_mat,
        unreal.Vector(8600.0, 310.0, 750.0),
        unreal.Vector(2.6, 2.6, 15.0),
        label="FarTower_Right",
    )

    # Glowing beacons (mix of low height-fog lanterns and high streetlamps)
    beacons = [
        (
            "Beacon_NearWarm",
            beacon_instances["MI_Beacon_Warm"],
            unreal.Vector(1050.0, -340.0, 145.0),
            0.55,
            unreal.LinearColor(1.0, 0.62, 0.25, 1.0),
            1800.0,
            1400.0,
        ),
        (
            "Beacon_NearCyan",
            beacon_instances["MI_Beacon_Cyan"],
            unreal.Vector(1750.0, 340.0, 420.0),
            0.60,
            unreal.LinearColor(0.30, 0.80, 1.0, 1.0),
            2400.0,
            1600.0,
        ),
        (
            "Beacon_MidWarm",
            beacon_instances["MI_Beacon_Warm"],
            unreal.Vector(2650.0, -320.0, 130.0),
            0.70,
            unreal.LinearColor(1.0, 0.58, 0.22, 1.0),
            3200.0,
            2000.0,
        ),
        (
            "Beacon_MidWhite",
            beacon_instances["MI_Beacon_White"],
            unreal.Vector(3600.0, 320.0, 430.0),
            0.85,
            unreal.LinearColor(0.95, 0.97, 1.0, 1.0),
            4200.0,
            2400.0,
        ),
        (
            "Beacon_FarCyan",
            beacon_instances["MI_Beacon_Cyan"],
            unreal.Vector(4850.0, -280.0, 160.0),
            1.05,
            unreal.LinearColor(0.28, 0.80, 1.0, 1.0),
            5500.0,
            2800.0,
        ),
        (
            "Beacon_DeepWarm",
            beacon_instances["MI_Beacon_Warm"],
            unreal.Vector(6200.0, 240.0, 380.0),
            1.35,
            unreal.LinearColor(1.0, 0.60, 0.24, 1.0),
            7000.0,
            3200.0,
        ),
        (
            "Beacon_Core",
            beacon_instances["MI_Beacon_White"],
            unreal.Vector(7600.0, 0.0, 260.0),
            2.10,
            unreal.LinearColor(1.0, 0.96, 0.90, 1.0),
            11000.0,
            4500.0,
        ),
    ]
    for label, mi, loc, scale, col, intensity, radius in beacons:
        spawn_beacon(
            actor_sub, sphere_mesh, mi, loc, scale, col, intensity, radius, label
        )

    # Twilight directional light & sky
    sun = actor_sub.spawn_actor_from_class(
        unreal.DirectionalLight,
        unreal.Vector(0.0, 0.0, 800.0),
        unreal.Rotator(pitch=-14.0, yaw=35.0, roll=0.0),
    )
    sun.set_actor_label("TwilightDirectionalLight")
    dlc = sun.light_component
    dlc.set_intensity(1.8)
    dlc.set_light_color(unreal.LinearColor(0.42, 0.56, 0.82, 1.0))

    sky_atmo = actor_sub.spawn_actor_from_class(
        unreal.SkyAtmosphere, unreal.Vector(0.0, 0.0, 0.0), unreal.Rotator(0.0, 0.0, 0.0)
    )
    sky_atmo.set_actor_label("SkyAtmosphere")

    sky_light = actor_sub.spawn_actor_from_class(
        unreal.SkyLight, unreal.Vector(0.0, 0.0, 600.0), unreal.Rotator(0.0, 0.0, 0.0)
    )
    sky_light.set_actor_label("SkyLight")
    slc = sky_light.light_component
    slc.set_intensity(0.45)
    slc.set_editor_property("real_time_capture", True)

    # Fixed exposure PostProcessVolume so comparison shots share identical baseline exposure
    ppv = actor_sub.spawn_actor_from_class(
        unreal.PostProcessVolume, unreal.Vector(0.0, 0.0, 0.0), unreal.Rotator(0.0, 0.0, 0.0)
    )
    ppv.set_actor_label("SSMS_ExposureLockPPV")
    ppv.set_editor_property("unbound", True)
    pp_settings = ppv.get_editor_property("settings")
    pp_settings.set_editor_property("override_auto_exposure_method", True)
    pp_settings.set_editor_property(
        "auto_exposure_method", unreal.AutoExposureMethod.AEM_HISTOGRAM
    )
    pp_settings.set_editor_property("override_auto_exposure_min_brightness", True)
    pp_settings.set_editor_property("auto_exposure_min_brightness", 1.0)
    pp_settings.set_editor_property("override_auto_exposure_max_brightness", True)
    pp_settings.set_editor_property("auto_exposure_max_brightness", 1.0)
    pp_settings.set_editor_property("override_auto_exposure_bias", True)
    pp_settings.set_editor_property("auto_exposure_bias", 0.0)
    pp_settings.set_editor_property("override_bloom_intensity", True)
    pp_settings.set_editor_property("bloom_intensity", 0.25)
    ppv.set_editor_property("settings", pp_settings)

    # SSMS Fog Volume
    fog_volume = actor_sub.spawn_actor_from_class(
        unreal.SSMSFogVolume, unreal.Vector(0.0, 0.0, 0.0), unreal.Rotator(0.0, 0.0, 0.0)
    )
    fog_volume.set_actor_label("SSMSFogVolume")
    fog_comp = fog_volume.get_editor_property("fog_component")
    configure_flagship_ssms(fog_comp)

    # CameraActor (use explicit pitch/yaw/roll kwargs so roll is 0)
    camera = actor_sub.spawn_actor_from_class(
        unreal.CameraActor,
        unreal.Vector(-260.0, 0.0, 225.0),
        unreal.Rotator(pitch=-2.5, yaw=0.0, roll=0.0),
    )
    camera.set_actor_label("SSMS_MainCamera")
    cam_comp = camera.camera_component
    cam_comp.set_field_of_view(65.0)
    cam_comp.set_aspect_ratio(16.0 / 9.0)
    cam_comp.set_constraint_aspect_ratio(True)

    level_sub.pilot_level_actor(camera)
    level_sub.editor_set_game_view(True)
    unreal.EditorLoadingAndSavingUtils.save_map(world, MAP_PATH)

    return fog_comp, camera, world


def configure_flagship_ssms(fog_comp) -> None:
    fog_comp.set_editor_property("enabled", True)
    fog_comp.set_editor_property("priority", 0)
    fog_comp.set_editor_property(
        "injection_stage", get_enum("SSMSInjectionStage").BEFORE_BLOOM
    )

    gf = fog_comp.get_editor_property("global_fog")
    gf.set_editor_property("apply_global_fog", True)
    gf.set_editor_property("distance_fog", True)
    gf.set_editor_property("exclude_far_pixels", True)
    gf.set_editor_property("use_radial_distance", False)
    gf.set_editor_property("height_fog", True)
    gf.set_editor_property("height", 260.0)
    gf.set_editor_property("height_density", 1.2)
    gf.set_editor_property("start_distance", 250.0)
    gf.set_editor_property("max_density", 0.90)
    gf.set_editor_property("energy_loss", 0.15)
    gf.set_editor_property(
        "fog_color", unreal.LinearColor(0.04, 0.07, 0.12, 1.0)
    )
    gf.set_editor_property("fog_tint", unreal.LinearColor(1.0, 1.0, 1.0, 1.0))
    gf.set_editor_property("fog_mode", get_enum("SSMSFogMode").EXPONENTIAL2)
    gf.set_editor_property("fog_density", 0.015)
    fog_comp.set_editor_property("global_fog", gf)

    sc = fog_comp.get_editor_property("scattering")
    sc.set_editor_property("enable_scattering", True)
    sc.set_editor_property("threshold", 0.0)
    sc.set_editor_property("soft_knee", 0.5)
    sc.set_editor_property("radius", 6.5)
    sc.set_editor_property("blur_weight", 3.5)
    sc.set_editor_property("intensity", 0.85)
    sc.set_editor_property("high_quality", True)
    sc.set_editor_property("anti_flicker", True)
    sc.set_editor_property(
        "fade_ramp_preset", get_enum("SSMSFadeRampPreset").NON_LINEAR1
    )
    sc.set_editor_property("blur_tint", unreal.LinearColor(1.0, 1.0, 1.0, 1.0))
    fog_comp.set_editor_property("scattering", sc)


def apply_shot_preset(world, fog_comp, shot_name: str) -> None:
    configure_flagship_ssms(fog_comp)

    if shot_name == "01_no_fog":
        exec_cmd(world, "r.SSMS.Enable 0")
        exec_cmd(world, "r.SSMS.DebugView 0")
    elif shot_name == "02_global_fog_only":
        exec_cmd(world, "r.SSMS.Enable -1")
        exec_cmd(world, "r.SSMS.DebugView 0")
        sc = fog_comp.get_editor_property("scattering")
        sc.set_editor_property("enable_scattering", False)
        fog_comp.set_editor_property("scattering", sc)
    elif shot_name == "03_fog_plus_ssms":
        exec_cmd(world, "r.SSMS.Enable -1")
        exec_cmd(world, "r.SSMS.DebugView 0")
    elif shot_name == "04_height_fog_plus_ssms":
        exec_cmd(world, "r.SSMS.Enable -1")
        exec_cmd(world, "r.SSMS.DebugView 0")
        gf = fog_comp.get_editor_property("global_fog")
        gf.set_editor_property("distance_fog", False)
        gf.set_editor_property("height_fog", True)
        gf.set_editor_property("height", 210.0)
        gf.set_editor_property("height_density", 4.5)
        gf.set_editor_property("start_distance", 0.0)
        gf.set_editor_property("max_density", 0.92)
        gf.set_editor_property("fog_density", 0.035)
        gf.set_editor_property(
            "fog_color", unreal.LinearColor(0.05, 0.09, 0.14, 1.0)
        )
        fog_comp.set_editor_property("global_fog", gf)
    elif shot_name == "05_debug_fog_mask":
        exec_cmd(world, "r.SSMS.Enable -1")
        exec_cmd(world, "r.SSMS.DebugView 1")
    elif shot_name == "06_debug_scattering_buffer":
        exec_cmd(world, "r.SSMS.Enable -1")
        exec_cmd(world, "r.SSMS.DebugView 3")


def ensure_output_paths(shots) -> None:
    saved_shots_dir = os.path.join(
        unreal.Paths.project_saved_dir(), "Screenshots", "WindowsEditor"
    )
    os.makedirs(OUTPUT_DIR, exist_ok=True)
    for shot in shots:
        target = os.path.join(OUTPUT_DIR, f"{shot}.png")
        if os.path.exists(target):
            continue
        # Fallback: copy from Saved/Screenshots if UE normalized the filename
        candidate = os.path.join(saved_shots_dir, f"{shot}.png")
        if os.path.exists(candidate):
            shutil.copy2(candidate, target)


def run():
    global _tick_handle
    os.makedirs(OUTPUT_DIR, exist_ok=True)

    log("Building SSMS sample materials and level...")
    stone_mat, beacon_instances = build_materials()
    fog_comp, camera, world = build_scene(stone_mat, beacon_instances)

    level_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)

    shots = [
        "01_no_fog",
        "02_global_fog_only",
        "03_fog_plus_ssms",
        "04_height_fog_plus_ssms",
        "05_debug_fog_mask",
        "06_debug_scattering_buffer",
    ]

    state = {
        "phase": "warmup",
        "warmup_ticks": 0,
        "shot_index": 0,
        "settle_ticks": 0,
        "task": None,
    }

    def on_tick(delta_time: float):
        global _tick_handle
        try:
            if state["phase"] == "warmup":
                state["warmup_ticks"] += 1
                if state["warmup_ticks"] == 1:
                    unreal.AutomationLibrary.finish_loading_before_screenshot()
                if state["warmup_ticks"] >= 60:
                    log("Warmup complete. Starting screenshot sequence...")
                    state["phase"] = "setup_shot"
                return

            if state["phase"] == "setup_shot":
                if state["shot_index"] >= len(shots):
                    state["phase"] = "finish"
                    return
                shot_name = shots[state["shot_index"]]
                log(f"Preparing shot: {shot_name}")
                apply_shot_preset(world, fog_comp, shot_name)
                level_sub.editor_invalidate_viewports()
                state["settle_ticks"] = 0
                state["phase"] = "settle"
                return

            if state["phase"] == "settle":
                state["settle_ticks"] += 1
                if state["settle_ticks"] >= 15:
                    shot_name = shots[state["shot_index"]]
                    out_file = os.path.join(OUTPUT_DIR, f"{shot_name}.png")
                    log(f"Capturing screenshot to {out_file}")
                    state["task"] = unreal.AutomationLibrary.take_high_res_screenshot(
                        1280,
                        720,
                        out_file,
                        camera=camera,
                        mask_enabled=False,
                        capture_hdr=False,
                        comparison_tolerance=unreal.ComparisonTolerance.LOW,
                        comparison_notes="",
                        delay=0.35,
                        force_game_view=True,
                    )
                    state["phase"] = "wait_task"
                return

            if state["phase"] == "wait_task":
                task = state["task"]
                if task is None or not task.is_valid_task() or task.is_task_done():
                    state["shot_index"] += 1
                    state["phase"] = "setup_shot"
                return

            if state["phase"] == "finish":
                if _tick_handle is not None:
                    unreal.unregister_slate_post_tick_callback(_tick_handle)
                    _tick_handle = None

                configure_flagship_ssms(fog_comp)
                exec_cmd(world, "r.SSMS.Enable -1")
                exec_cmd(world, "r.SSMS.DebugView 0")
                unreal.EditorLoadingAndSavingUtils.save_map(world, MAP_PATH)
                ensure_output_paths(shots)
                log("All screenshots captured and sample map saved. Exiting editor.")
                unreal.SystemLibrary.quit_editor()
        except Exception as exc:
            import traceback

            if _tick_handle is not None:
                unreal.unregister_slate_post_tick_callback(_tick_handle)
                _tick_handle = None
            unreal.log_error(
                f"[SSMS_Sample] Tick error: {exc}\n{traceback.format_exc()}"
            )
            unreal.SystemLibrary.quit_editor()

    _tick_handle = unreal.register_slate_post_tick_callback(on_tick)


if __name__ == "__main__":
    try:
        run()
    except Exception as exc:
        import traceback

        unreal.log_error(f"[SSMS_Sample] Fatal error: {exc}\n{traceback.format_exc()}")
        unreal.SystemLibrary.quit_editor()
