"""Runs inside the Unreal Editor (UnrealEditor-Cmd -ExecutePythonScript=...); started by run_unreal_test.py,
which writes the expected values (MIMEA_TEST_EXPECTED). Prints "MIMEA_TEST PASS" or "MIMEA_TEST FAIL ...".

Per preset and per import path (Interchange, then legacy FBX): mimea_unreal.import_fbx gives one StaticMesh
with 4 LODs, Mimea's triangle counts, one material slot per Mimea material with different materials per
section, textures, vertex colours, LOD screen sizes, and (matched on sample vertices) Mimea x,y,z metres ->
Unreal X,Z,Y centimetres with mimea_wind in UV channel 1 (V flipped) and mimea_flutter in channel 2: the frame
mimea_unreal.flow_code() converts. Then the flow master materials compile (Metal) and import_plant gives every slot a
flow instance with the sidecar's wind response.
"""
import json, os, sys, traceback
import unreal

HERE = os.environ.get("MIMEA_UNREAL_DIR") or os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import mimea_unreal  # noqa: E402

FAILS = []
SMES = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
MEL = unreal.MaterialEditingLibrary
NO_RENDER = os.environ.get("MIMEA_TEST_NO_RENDER") == "1"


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
            check(len(used) > 0, "%s material %s uses textures %s" % (tag, m.get_name(), used))

    uvs = SMES.get_num_uv_channels(sm, 0)
    lm = sm.get_editor_property("light_map_coordinate_index")
    check(uvs >= 3, "%s UV channels %d (lightmap index %d)" % (tag, uvs, lm))
    check(lm not in (1, 2), "%s lightmap UV does not overwrite channels 1-2 (wind, flutter)" % tag)
    flutter = [v[3].x for v in vertex_samples(sm, 0, flutter=True)] if uvs >= 3 else []
    check(flutter and min(flutter) >= -1e-3 and max(flutter) <= 1.001 and max(flutter) > 0.5,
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
        w = meta["wind"]
        for s in sm.get_editor_property("static_materials"):
            mi = s.get_editor_property("material_interface")
            ok = isinstance(mi, unreal.MaterialInstanceConstant) and mi.get_editor_property("parent") in (opaque, masked)
            check(ok, "%s slot %s uses a flow instance (%s)" % (e["name"], s.get_editor_property("material_slot_name"),
                                                                 mi.get_name() if mi else None))
            if ok:
                p = MEL.get_material_instance_vector_parameter_value(mi, "MimeaPlant")
                want = (1.0 if w["medium"] == "water" else 0.0, w["height"], w["sway_hz"], w["lean_speed"])
                got = (p.r, p.g, p.b, p.a)
                check(all(abs(a - b) < 1e-3 * max(1, abs(b)) for a, b in zip(got, want)),
                      "%s %s MimeaPlant %s == sidecar %s" % (e["name"], mi.get_name(), got, want))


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
    say("PASS" if not FAILS else "FAIL %d check(s)" % len(FAILS))


try:
    main()
finally:
    unreal.SystemLibrary.quit_editor()
