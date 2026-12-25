"""Runs inside the Unreal Editor (UnrealEditor-Cmd -ExecutePythonScript=...); started by run_unreal_test.py,
which writes the expected values (MIMEA_TEST_EXPECTED). Prints "MIMEA_TEST PASS" or "MIMEA_TEST FAIL ...".

Per preset and per import path (Interchange, then legacy FBX): mimea_unreal.import_fbx gives one StaticMesh
with 4 LODs, Mimea's triangle counts, one material slot per Mimea material with different materials per
section, textures, vertex colours, LOD screen sizes, and (matched on sample vertices) Mimea x,y,z metres ->
Unreal X,Z,Y centimetres with mimea_wind in UV channel 1 (V flipped) and mimea_flutter in channel 2: the frame
mimea_unreal.flow_code() converts. Then the flow master materials compile (Metal) and import_plant gives every slot a
flow instance with the sidecar's wind response.
"""
import json, math, os, shutil, sys, traceback
import unreal

HERE = os.environ.get("MIMEA_UNREAL_DIR") or os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import mimea_unreal  # noqa: E402

FAILS = []
SMES = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
MEL = unreal.MaterialEditingLibrary
NO_RENDER = os.environ.get("MIMEA_TEST_NO_RENDER") == "1"
CAPTURE = os.environ.get("MIMEA_CAPTURE_DIR")  # render wind frames into this folder (needs the renderer)
FLOW_MESHES = {}  # name -> StaticMesh imported by import_plant in check_flow


def say(msg):
    unreal.log("MIMEA_TEST " + msg)


def check(cond, msg):
    say(("ok   " if cond else "FAIL ") + msg)
    if not cond:
        FAILS.append(msg)


def set_interchange_fbx(on):
    unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX %d" % int(on))


def textures_of(m):
    """Texture names a material references, read from the graph or instance parameters (no compile needed)."""
    if isinstance(m, unreal.MaterialInstance):
        return [v.get_editor_property("parameter_value").get_name() for v in m.get_editor_property("texture_parameter_values")
                if v.get_editor_property("parameter_value")]
    return [x.get_editor_property("texture").get_name() for x in MEL.get_material_expressions(m)
            if isinstance(x, unreal.MaterialExpressionTextureBase) and x.get_editor_property("texture")]


def vertex_samples(sm, lod, flutter=False):
    """(position cm, uv0, uv1) of every vertex instance of a LOD, via its MeshDescription."""
    md = sm.get_static_mesh_description(lod)
    out = []
    for i in range(md.get_vertex_instance_count()):
        vi = unreal.VertexInstanceID(i)
        p = md.get_vertex_position(md.get_vertex_instance_vertex(vi))
        out.append(((p.x, p.y, p.z), md.get_vertex_instance_uv(vi, 0), md.get_vertex_instance_uv(vi, 1),
                    md.get_vertex_instance_uv(vi, 2) if flutter else None))
    return out


def check_mesh(e, path_label, dest):
    tag = "%s/%s" % (e["name"], path_label)
    paths = [str(p) for p in mimea_unreal.import_fbx(e["fbx"], dest)]
    assets = [unreal.EditorAssetLibrary.load_asset(p) for p in paths]
    meshes = [x for x in assets if isinstance(x, unreal.StaticMesh)]
    say("%s imported %s" % (tag, sorted(type(x).__name__ for x in assets)))
    check(len(meshes) == 1, "%s one StaticMesh (got %d)" % (tag, len(meshes)))
    if not meshes:
        return
    sm = meshes[0]
    say("%s import data: %s" % (tag, type(sm.get_editor_property("asset_import_data")).__name__))

    n = sm.get_num_lods()
    check(n == len(e["triangles"]), "%s LODs %d == %d" % (tag, n, len(e["triangles"])))
    got = [round(s, 3) for s in SMES.get_lod_screen_sizes(sm)]
    want = [1.0] + e["screen_sizes"][:-1]  # Unreal [i] = where LOD i starts = where Mimea's LOD i-1 ends
    check(got == want, "%s LOD screen sizes %s == %s (Mimea %s)" % (tag, got, want, e["screen_sizes"]))
    for lod in range(min(n, len(e["triangles"]))):
        tris, want = sm.get_num_triangles(lod), e["triangles"][lod]
        check(abs(tris - want) <= max(2, 0.01 * want), "%s LOD%d triangles %d ~ %d" % (tag, lod, tris, want))

    slots = sm.get_editor_property("static_materials")
    names = [str(s.get_editor_property("material_slot_name")) for s in slots]
    mats = [s.get_editor_property("material_interface") for s in slots]
    check(len(slots) == len(e["materials"]), "%s material slots %s == %s" % (tag, names, e["materials"]))
    check(all(mats) and len({m.get_path_name() for m in mats}) == len(mats),
          "%s every slot has its own material %s" % (tag, [m.get_name() if m else None for m in mats]))
    for lod in range(min(n, len(e["lod_materials"]))):
        want = e["lod_materials"][lod]
        got = [names[SMES.get_lod_material_slot(sm, lod, s)] for s in range(sm.get_num_sections(lod))]
        check(sorted(got) == sorted(want), "%s LOD%d section slots %s == %s" % (tag, lod, got, want))

    textures = [a for a in unreal.EditorAssetLibrary.list_assets(dest, recursive=True)
                if unreal.EditorAssetLibrary.find_asset_data(a).asset_class_path.asset_name == "Texture2D"]
    tnames = [t.rsplit(".", 1)[-1] for t in textures]
    missing = [t for t in e["textures"] if not any(t.lower() in x.lower() for x in tnames)]
    check(not missing, "%s textures imported %s (missing %s)" % (tag, tnames, missing))
    for m in mats:
        if m:
            used = textures_of(m)
            plain = any(x["name"] == m.get_name() and not x["texture"] for x in e.get("sidecar_materials", []))
            check(len(used) > 0 or plain, "%s material %s uses textures %s" % (tag, m.get_name(), used))

    uvs = SMES.get_num_uv_channels(sm, 0)
    lm = sm.get_editor_property("light_map_coordinate_index")
    check(uvs >= 3, "%s UV channels %d (lightmap index %d)" % (tag, uvs, lm))
    check(lm not in (1, 2), "%s lightmap UV does not overwrite channels 1-2 (wind, flutter)" % tag)
    flutter = [v[3].x for v in vertex_samples(sm, 0, flutter=True)] if uvs >= 3 else []
    thin = any(x["translucency"] > 0 and not x["solid"] for x in e.get("sidecar_materials", []))  # thick leaves do not flutter
    check(flutter and min(flutter) >= -1e-3 and max(flutter) <= 1.001 and (max(flutter) > 0.5) == thin,
          "%s mimea_flutter in UV channel 2, 0..1, leaves reach %.2f" % (tag, max(flutter) if flutter else -1))
    check(SMES.has_vertex_colors(sm), "%s has vertex colours" % tag)

    # Axes/units/V: find each sample vertex by position under a candidate axis mapping, then compare its wind UV.
    lo, hi = e["bbox_m"]
    b = sm.get_bounding_box()
    say("%s bbox cm (%.0f %.0f %.0f)..(%.0f %.0f %.0f); Mimea m (%.2f %.2f %.2f)..(%.2f %.2f %.2f)" % (
        (tag, b.min.x, b.min.y, b.min.z, b.max.x, b.max.y, b.max.z) + tuple(lo) + tuple(hi)))
    verts = vertex_samples(sm, e["wind_lod"])
    mapping = None
    for name, f in (("x,z,y", lambda p: (p[0], p[2], p[1])), ("x,-z,y", lambda p: (p[0], -p[2], p[1])),
                    ("-x,z,y", lambda p: (-p[0], p[2], p[1])), ("-x,-z,y", lambda p: (-p[0], -p[2], p[1]))):
        hits = 0
        for pos, wind in e["wind_samples"]:
            q = [100.0 * c for c in f(pos)]
            if any(sum((a - b) ** 2 for a, b in zip(q, v[0])) < 0.01 for v in verts):
                hits += 1
        if hits == len(e["wind_samples"]):
            mapping = (name, f)
            break
    check(mapping is not None and mapping[0] == "x,z,y",
          "%s Mimea (x,y,z) m -> Unreal (%s) cm, as flow_code() assumes (x,z,y)" % (tag, mapping and mapping[0]))
    if mapping:
        flipped = plain = 0
        for pos, wind in e["wind_samples"]:
            q = [100.0 * c for c in mapping[1](pos)]
            # Several vertices can share a position (blades of one shoot start at one point): any of them may match.
            same = [v[2] for v in verts if sum((a - b) ** 2 for a, b in zip(q, v[0])) < 0.01]
            flipped += any(abs(u.x - wind[0]) < 1e-3 and abs(u.y - (1.0 - wind[1])) < 1e-3 for u in same)
            plain += any(abs(u.x - wind[0]) < 1e-3 and abs(u.y - wind[1]) < 1e-3 for u in same)
        k = len(e["wind_samples"])
        say("%s wind UV1 matches: V flipped %d/%d, unflipped %d/%d" % (tag, flipped, k, plain, k))
        check(flipped == k, "%s mimea_wind in UV channel 1 with V = 1 - v" % tag)


def check_flow(expected, dest):
    """Master materials with the flow Custom node compile (Metal); a broken copy must fail; import_plant gives every
    slot a flow instance with the sidecar's wind response."""
    opaque, masked = mimea_unreal.ensure_masters(rebuild=True)
    if NO_RENDER:
        say("SKIP flow material compile: no renderer (-nullrhi; on macOS install the Metal Toolchain)")
    else:
        for m in (opaque, masked):
            errors = list(MEL.recompile_material(m))
            check(not errors, "%s compiles: errors %s" % (m.get_name(), errors))
        mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset("M_MimeaFlow_Broken", dest, unreal.Material,
                                                                       unreal.MaterialFactoryNew())
        mimea_unreal._flow_graph(mat, mimea_unreal.ensure_collection(), mimea_unreal.flow_code().replace("return", "retrun"))
        errors = list(MEL.recompile_material(mat))
        check(len(errors) > 0, "broken flow Custom node reports errors (%d)" % len(errors))
    if expected and expected[0].get("meadow"):  # import_meadow: one HISM per variant, every plant once
        meta, rows = mimea_unreal.read_instances(expected[0]["meadow"])
        actors = mimea_unreal.import_meadow(expected[0]["meadow"], "/Game/MimeaMeadowTest")
        comps = [a.get_component_by_class(unreal.HierarchicalInstancedStaticMeshComponent) for a in actors]
        total = sum(c.get_instance_count() for c in comps if c)
        check(total == len(rows) and all(c and c.get_editor_property("num_custom_data_floats") == 4 for c in comps),
              "meadow: %d of %d plants in %d HISMs with 4 custom data floats" % (total, len(rows), len(comps)))
        again = mimea_unreal.import_meadow(expected[0]["meadow"], "/Game/MimeaMeadowTest")
        level = [a for a in unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
                 if any(str(t).startswith("MimeaMeadow:") for t in a.tags)]
        check(len(level) == len(again), "importing a meadow again replaces it (%d actors, %d in the level)" % (len(again), len(level)))
        twin = os.path.join(os.path.dirname(expected[0]["meadow"]), "twin.json")  # same name, another file: both stay
        shutil.copy(expected[0]["meadow"], twin)
        for a in mimea_unreal.import_meadow(twin, "/Game/MimeaMeadowTest"):
            a.destroy_actor()
        left = [a for a in unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
                if any(str(t).startswith("MimeaMeadow:") for t in a.tags)]
        check(len(left) == len(again), "another meadow with the same name leaves the first alone (%d of %d actors left)" % (len(left), len(again)))
    masters = [m.get_path_name() for m in mimea_unreal.ensure_masters()]
    check(masters == [m.get_path_name() for m in (opaque, masked)], "masters are reused, not duplicated")
    ub, L = mimea_unreal.set_sea("Reef flat")
    check(abs(ub - 0.37) < 0.02 and 25 < L < 35, "reef flat: orbital %.3f m/s, wavelength %.1f m (research 0.37)" % (ub, L))
    for e in expected:
        meta = json.load(open(e["meta"]))
        paths = [str(p) for p in mimea_unreal.import_plant(e["fbx"], "%s/%s" % (dest, e["name"]))]
        sm = next((unreal.EditorAssetLibrary.load_asset(p) for p in paths
                   if isinstance(unreal.EditorAssetLibrary.load_asset(p), unreal.StaticMesh)), None)
        check(sm is not None, "%s import_plant made a StaticMesh" % e["name"])
        if not sm:
            continue
        FLOW_MESHES[e["name"]] = sm
        w = meta["wind"]
        for s in sm.get_editor_property("static_materials"):
            mi = s.get_editor_property("material_interface")
            ok = isinstance(mi, unreal.MaterialInstanceConstant) and mi.get_editor_property("parent") in (opaque, masked)
            check(ok, "%s slot %s uses a flow instance (%s)" % (e["name"], s.get_editor_property("material_slot_name"),
                                                                 mi.get_name() if mi else None))
            if ok:
                sm_ = mi.get_editor_property("base_property_overrides").get_editor_property("shading_model")
                m = next(x for x in meta["materials"] if mi.get_name() == "MI_" + x["name"])
                S = unreal.MaterialShadingModel
                want = S.MSM_DEFAULT_LIT if m["translucency"] <= 0 else S.MSM_SUBSURFACE if m["solid"] else S.MSM_TWO_SIDED_FOLIAGE
                val = lambda n: MEL.get_material_instance_scalar_parameter_value(mi, n)  # noqa: E731
                tex = {n: MEL.get_material_instance_texture_parameter_value(mi, n) for n in ("RoughnessMap", "EmissiveMap", "BaseColor")}
                glow = MEL.get_material_instance_vector_parameter_value(mi, "EmissiveColor")
                check(sm_ == want and abs(val("Translucency") - m["translucency"]) < 1e-4
                      and (tex["RoughnessMap"].get_name() != "T_MimeaWhite") == bool(m["roughness_texture"])
                      and abs(glow.r - m["emissive"][0]) < 1e-3
                      and (not m["alpha_mask"] or tex["BaseColor"].get_editor_property("do_scale_mips_for_alpha_coverage")),
                      "%s %s: shading %s, translucency %.2f, roughness %s, glow %.2f, relief %.3f m" % (
                          e["name"], mi.get_name(), sm_, val("Translucency"), tex["RoughnessMap"].get_name(), glow.r, m["height_m"]))
                if not NO_RENDER:
                    errors = [str(x) for x in MEL.get_statistics(mi).get_editor_property("compile_errors")] if hasattr(MEL.get_statistics(mi), "compile_errors") else []
                    check(MEL.get_statistics(mi).num_pixel_shader_instructions > 0 and not errors, "%s %s compiles (%d pixel instructions) %s" % (
                        e["name"], mi.get_name(), MEL.get_statistics(mi).num_pixel_shader_instructions, errors))
                p = MEL.get_material_instance_vector_parameter_value(mi, "MimeaPlant")
                want = (1.0 if w["medium"] == "water" else 0.0, w["height"], w["sway_hz"], w["lean_speed"])
                got = (p.r, p.g, p.b, p.a)
                check(all(abs(a - b) < 1e-3 * max(1, abs(b)) for a, b in zip(got, want)),
                      "%s %s MimeaPlant %s == sidecar %s" % (e["name"], mi.get_name(), got, want))


def capture_steps():
    """Generator (run to the end synchronously): renders each flow-material plant with a Scene Capture at fixed wind
    moments (MPC TimeControl) and checks that calm/storm and two moments differ. Writes PNGs to CAPTURE."""
    les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    les.new_level("/Game/MimeaCapture/L_Capture")
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    for rot, power in ((unreal.Rotator(0, -45, 30), 6.0), (unreal.Rotator(0, -20, 210), 2.0)):  # key and fill
        light = eas.spawn_actor_from_class(unreal.DirectionalLight, unreal.Vector(0, 0, 1000), rot)
        light.get_component_by_class(unreal.DirectionalLightComponent).set_intensity(power)
    sky = eas.spawn_actor_from_class(unreal.SkyLight, unreal.Vector(0, 0, 500))  # soft daylight fill
    sc = sky.get_component_by_class(unreal.SkyLightComponent)
    cube = unreal.load_asset("/Engine/MapTemplates/Sky/DaylightAmbientCubemap")
    if cube:
        sc.set_editor_property("source_type", unreal.SkyLightSourceType.SLS_SPECIFIED_CUBEMAP)
        sc.set_editor_property("cubemap", cube)
    sc.set_editor_property("intensity", 1.5)
    sc.recapture_sky()
    rt = unreal.RenderingLibrary.create_render_target2d(world, 800, 600, unreal.TextureRenderTargetFormat.RTF_RGBA8)
    cam = eas.spawn_actor_from_class(unreal.SceneCapture2D, unreal.Vector(0, -1000, 200), unreal.Rotator(0, 0, 90))
    comp = cam.get_component_by_class(unreal.SceneCaptureComponent2D)
    comp.set_editor_property("texture_target", rt)
    comp.set_editor_property("capture_source", unreal.SceneCaptureSource.SCS_FINAL_COLOR_LDR)
    comp.set_editor_property("capture_every_frame", False)
    comp.set_editor_property("capture_on_movement", False)
    pp = comp.get_editor_property("post_process_settings")
    for k, v in (("override_auto_exposure_min_brightness", True), ("auto_exposure_min_brightness", 1.0),
                 ("override_auto_exposure_max_brightness", True), ("auto_exposure_max_brightness", 1.0),
                 ("override_auto_exposure_bias", True), ("auto_exposure_bias", 1.0),
                 ("override_auto_exposure_method", True), ("auto_exposure_method", unreal.AutoExposureMethod.AEM_MANUAL),
                 ("override_auto_exposure_apply_physical_camera_exposure", True),
                 ("auto_exposure_apply_physical_camera_exposure", False)):  # same exposure in every frame
        pp.set_editor_property(k, v)
    comp.set_editor_property("post_process_settings", pp)
    os.makedirs(CAPTURE, exist_ok=True)

    def pixels():
        return [(c.r, c.g, c.b) for c in unreal.RenderingLibrary.read_render_target_raw(world, rt)]

    def diff(a, b):
        return sum(abs(x[0] - y[0]) + abs(x[1] - y[1]) + abs(x[2] - y[2]) for x, y in zip(a, b)) / (3.0 * max(1, len(a)))

    for name, sm in sorted(FLOW_MESHES.items()):
        if name not in ("oak", "zostera_marina"):
            continue
        actor = eas.spawn_actor_from_object(sm, unreal.Vector(0, 0, 0))
        box = sm.get_bounding_box()
        h = max(box.max.z - box.min.z, box.max.x - box.min.x)
        d = h / (2.0 * math.tan(math.radians(45.0))) * 2.0
        cam.set_actor_location(unreal.Vector((box.min.x + box.max.x) / 2, -d, (box.min.z + box.max.z) / 2), False, False)
        cam.set_actor_rotation(unreal.Rotator(0, 0, 90), False)
        water = name == "zostera_marina"
        shots = ([("calm_lagoon", "Calm lagoon", 2.0), ("reef_flat_a", "Reef flat", 2.0), ("reef_flat_b", "Reef flat", 6.0),
                  ("tidal_channel", "Tidal channel", 2.0)] if water else
                 [("bft0", 0, 2.0), ("bft6_a", 6, 2.0), ("bft6_b", 6, 2.4), ("bft10", 10, 2.0)])
        imgs, warm = [], False
        for label, weather, t in shots[:1] + shots:  # the first frame has no settled shadows or indirect light: twice
            if water:
                mimea_unreal.set_sea(weather)
            else:
                mimea_unreal.set_wind(beaufort=weather)
            mimea_unreal.set_time(t)
            unreal.AutomationLibrary.finish_loading_before_screenshot()
            for _ in range(8):
                yield
            comp.capture_scene()
            for _ in range(3):
                yield
            imgs.append(pixels())
            if len(imgs) == 1 and not warm:
                warm = True
                imgs.clear()
                continue
            unreal.RenderingLibrary.export_render_target(world, rt, CAPTURE, "%s_%s.png" % (name, label))
        lit = sum(1 for p in imgs[0] if p[0] + p[1] + p[2] > 0.05) / max(1, len(imgs[0]))
        check(lit > 0.01, "%s: the plant is visible in the capture (%.1f%% of pixels lit)" % (name, 100 * lit))
        hot = sum(1 for img in imgs for p in img if min(p) > 200)
        check(hot == 0, "%s: no white hot spots (%d pixels)" % (name, hot))
        a, b = diff(imgs[0], imgs[3]), diff(imgs[1], imgs[2])
        check(a > 0.002, "%s: %s vs %s differ by %.4f per channel (wind/water moves the mesh)" % (name, shots[0][0], shots[3][0], a))
        check(b > 0.0005, "%s: two moments differ by %.4f per channel (motion)" % (name, b))
        actor.destroy_actor()
    if "oak" in FLOW_MESHES:  # HISM: plants turned by any yaw lean downwind (the lit pixels' centre moves the same way)
        sm = FLOW_MESHES["oak"]
        lib = unreal.SubobjectDataBlueprintFunctionLibrary
        subs = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
        shifts = []
        for yaw in (0.0, 180.0, 90.0):
            actor = eas.spawn_actor_from_class(unreal.Actor, unreal.Vector(0, 0, 0))
            handle, _ = subs.add_new_subobject(unreal.AddNewSubobjectParams(
                parent_handle=subs.k2_gather_subobject_data_for_instance(actor)[0], new_class=unreal.HierarchicalInstancedStaticMeshComponent))
            h = lib.get_object(lib.get_data(handle))
            h.set_static_mesh(sm)
            h.set_num_custom_data_floats(4)
            h.add_instances([unreal.Transform(rotation=unreal.Rotator(0, 0, yaw))], False, True)
            for c, v in enumerate((1.0, 0.0, 1.0, 0.0)):
                h.set_custom_data_value(0, c, v, False)
            box = sm.get_bounding_box()
            d = (box.max.z - box.min.z) * 1.6
            cam.set_actor_location(unreal.Vector(0, -d, (box.min.z + box.max.z) / 2), False, False)
            cx = []
            for bft in (0, 11):
                mimea_unreal.set_wind(beaufort=bft)
                mimea_unreal.set_time(2.0)
                unreal.AutomationLibrary.finish_loading_before_screenshot()
                for _ in range(8):
                    yield
                comp.capture_scene()
                px = pixels()
                unreal.RenderingLibrary.export_render_target(world, rt, CAPTURE, "hism_yaw%d_bft%d.png" % (yaw, bft))
                on = [k % 800 for k, p in enumerate(px) if p[0] + p[1] + p[2] > 0.05]
                cx.append(sum(on) / max(1, len(on)))
            shifts.append(cx[1] - cx[0])
            actor.destroy_actor()
        check(all(s * shifts[0] > 0 and abs(s) > 1.0 for s in shifts),
              "HISM: wind moves a tree the same way at yaw 0, 180 and 90 (%s px)" % ", ".join("%.1f" % s for s in shifts))
    mimea_unreal.set_time(None)


def finish():
    say("PASS" if not FAILS else "FAIL %d check(s)" % len(FAILS))
    unreal.SystemLibrary.quit_editor()


def main():
    expected = json.load(open(os.environ["MIMEA_TEST_EXPECTED"]))
    say("engine %s; Interchange FBX default %s" % (unreal.SystemLibrary.get_engine_version(),
        unreal.SystemLibrary.get_console_variable_bool_value("Interchange.FeatureFlags.Import.FBX")))
    for label, on in (("interchange", True), ("legacy", False)):
        set_interchange_fbx(on)
        for e in expected:
            try:
                check_mesh(e, label, "/Game/Mimea/%s/%s" % (label, e["name"]))
            except Exception:
                say(traceback.format_exc())
                check(False, "%s/%s raised %s" % (e["name"], label, traceback.format_exc().splitlines()[-1]))
    set_interchange_fbx(True)
    try:
        check_flow(expected, "/Game/MimeaFlowTest")
    except Exception:
        say(traceback.format_exc())
        check(False, "flow materials raised %s" % traceback.format_exc().splitlines()[-1])


try:
    main()
    if CAPTURE and not NO_RENDER and FLOW_MESHES:
        # Synchronous: UnrealEditor-Cmd exits when the script returns (no ticks). finish_loading_before_screenshot
        # waits for shaders; read_render_target_raw flushes the render commands of each capture_scene().
        for _ in capture_steps():
            pass
except Exception:
    say(traceback.format_exc())
    check(False, "raised %s" % traceback.format_exc().splitlines()[-1])
finally:
    finish()
