"""Unreal Engine integration. Tested headlessly in UE 5.9 (Interchange and legacy FBX import):
integrations/unreal/run_unreal_test.py, results in TEST_RESULTS.md.
Run in the editor's Python console:  import mimea_unreal; mimea_unreal.import_fbx(r"C:/.../oak.fbx")
The FBX carries an FbxLODGroup, so one StaticMesh with all LODs is created ("Import Mesh LODs").
UE 5.5+ imports FBX with Interchange, which converts these FbxImportUI options; with
Interchange.FeatureFlags.Import.FBX 0 the legacy importer uses them directly.
"""
import unreal

# Unreal LOD i is drawn below screen size [i]; Mimea's LOD i is drawn down to its screen_size (0.5, 0.25, 0.1,
# billboard 0.02 = cull, which a StaticMesh cannot express). Both importers ignore the FBX LOD-group thresholds
# and auto-compute, so they are set here. Pass a preset's own values if it changes them.
SCREEN_SIZES = (1.0, 0.5, 0.25, 0.1)


def import_fbx(path, dest="/Game/Mimea", screen_sizes=SCREEN_SIZES):
    ui = unreal.FbxImportUI()
    ui.set_editor_property("import_mesh", True)
    ui.set_editor_property("import_as_skeletal", False)
    ui.set_editor_property("import_materials", True)
    ui.set_editor_property("import_textures", True)
    data = ui.get_editor_property("static_mesh_import_data")
    data.set_editor_property("import_mesh_lods", True)
    data.set_editor_property("combine_meshes", True)
    # Legacy importer: without these a 16 m oak arrives 16 cm tall (metres read as cm, small triangles dropped
    # as degenerate) and the vertex colours (baked AO, leaf tint) are ignored. Interchange does both by default.
    data.set_editor_property("convert_scene_unit", True)
    data.set_editor_property("vertex_color_import_option", unreal.VertexColorImportOption.REPLACE)

    task = unreal.AssetImportTask()
    task.set_editor_property("filename", path)
    task.set_editor_property("destination_path", dest)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", True)
    task.set_editor_property("options", ui)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    paths = task.get_editor_property("imported_object_paths")
    sms = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    for p in paths:
        sm = unreal.EditorAssetLibrary.load_asset(str(p))
        if isinstance(sm, unreal.StaticMesh) and screen_sizes:
            sms.set_lod_screen_sizes(sm, list(screen_sizes)[:sm.get_num_lods()])
            unreal.EditorAssetLibrary.save_loaded_asset(sm)
    unreal.log(f"mimea: imported {list(paths)}")
    return paths


# ---------------------------------------------------------------------------------------------------------------
# Wind and water (integrations/WIND.md). One Material Parameter Collection holds the world's weather; two master
# materials (opaque, masked two-sided) run integrations/shaders/MimeaFlow.hlsl in a Custom node on World Position
# Offset; import_plant() gives every slot an instance with the plant's textures and its wind response from
# <name>.mimea.json.
import json
import math
import os

FLOW_DIR = "/Game/Mimea/Flow"
MPC = "MPC_MimeaFlow"
_HERE = os.path.dirname(os.path.abspath(__file__))
_AT = unreal.AssetToolsHelpers.get_asset_tools()
_MEL = unreal.MaterialEditingLibrary
_EAL = unreal.EditorAssetLibrary

# Beaufort band midpoints, m/s at 10 m (same table as src/flow.cpp).
BEAUFORT_MID = (0.1, 0.9, 2.5, 4.4, 6.7, 9.4, 12.3, 15.5, 19.0, 22.6, 26.5, 30.6, 35.0)
# East African coast scenarios (WIND.md): wave height m, period s, depth m, current m/s.
SEA_STATES = {
    "Calm lagoon": (0.1, 3.0, 2.0, 0.05),
    "Reef flat": (0.3, 8.0, 1.5, 0.15),
    "Exposed monsoon coast": (1.0, 8.0, 5.0, 0.1),
    "Tidal channel": (0.2, 4.0, 4.0, 0.4),
}


def beaufort_speed(b):
    b = min(max(float(b), 0.0), 12.0)
    i = min(11, int(b))
    return BEAUFORT_MID[i] + (BEAUFORT_MID[i + 1] - BEAUFORT_MID[i]) * (b - i)


def wave_at_bed(height, period, depth):
    """Linear (Airy) waves: (near-bed orbital velocity m/s, wavelength m)."""
    g, T, h = 9.81, max(0.5, period), max(0.05, depth)
    w = 2 * math.pi / T
    k = w / math.sqrt(g * h)
    for _ in range(40):
        k = 0.5 * (k + w * w / (g * math.tanh(k * h)))
    return math.pi * max(0.0, height) / (T * math.sinh(min(k * h, 700.0))), 2 * math.pi / k  # deep water: 0, no overflow


def flow_code():
    """Custom node code: the shared core plus the Unreal frame conversion (X, Z, Y cm; FBX V flipped)."""
    core = None
    for p in (os.path.join(_HERE, "..", "shaders", "MimeaFlow.hlsl"), os.path.join(_HERE, "MimeaFlow.hlsl")):
        if os.path.exists(p):
            core = open(p).read()
            break
    if core is None:
        raise RuntimeError("MimeaFlow.hlsl not found next to mimea_unreal.py or in ../shaders")
    core = "\n".join(l for l in core.splitlines() if not l.startswith(("#ifndef", "#define", "#endif")))
    return core + """
MimeaFlowCore F;
float3 pm = float3(Position.x, Position.z, Position.y) * 0.01;
float3 nm = normalize(float3(Normal.x, Normal.z, Normal.y) + 1e-6);
float3 piv = float3(Pivot.x, Pivot.z, Pivot.y) * 0.01;
float2 d = float2(FlowDir.x, FlowDir.y);
piv.xz = F.turn(piv.xz, FlowDirW.xy, d);  // into the plant's own axes: HISM plants are all rotated
float2 dw = dot(WaterDir.xy, WaterDir.xy) > 0.0 ? WaterDir.xy : d;  // the current's direction (default: with the wind)
float4 wv = float4(d, Wind.x, Wind.y), wa = float4(dw, Water.x, Water.y);
F.localize(wv, wa, Local);  // per-instance terrain/water conditions (HISM custom data 0-3; (1, 0, 1, 0) when absent)
float3 q = F.run(pm, nm, float2(UV1.x, 1.0 - UV1.y), float2(UV2.x, 1.0 - UV2.y), Plant, Plant2, piv,
                 wv, wa, float4(Water.z, Water.w, 0.0, 0.0), Time);
float4 its[4] = { I0, I1, I2, I3 };
for (int k = 0; k < 4; ++k) {  // interactors: Unreal world cm (X, Y, Z, radius) -> the plant's axes, metres
    float2 ip = F.turn(its[k].xy, FlowDirW.xy, d);
    q = F.push(q, pm, piv, Plant.y, float4(ip.x, its[k].z, ip.y, its[k].w) * 0.01);
}
float3 o = (q - pm) * 100.0;
return float3(o.x, o.z, o.y);
"""


def _load_or_create(name, path, cls, factory):
    full = "%s/%s" % (path, name)
    if _EAL.does_asset_exist(full):
        return _EAL.load_asset(full)
    return _AT.create_asset(name, path, cls, factory)


def ensure_collection(path=FLOW_DIR):
    """MPC_MimeaFlow: FlowDirection (world x, y), Wind (speed m/s, gustiness), Water (current, orbital velocity,
    period, wavelength), TimeControl (1 = use the time in G instead of the engine clock: pause, scrub, captures),
    Interactor0-3 (world position cm in RGB, radius cm in A, 0 = off: footsteps, vehicles push plants aside; update
    them every frame from Blueprint).
    Blueprints change these at runtime (Set Vector Parameter Value on the collection)."""
    mpc = _load_or_create(MPC, path, unreal.MaterialParameterCollection, unreal.MaterialParameterCollectionFactoryNew())
    have = {str(v.get_editor_property("parameter_name")) for v in mpc.get_editor_property("vector_parameters")}
    ub, L = wave_at_bed(*SEA_STATES["Reef flat"][:3])
    want = (("FlowDirection", (1, 0, 0, 0)), ("WaterDirection", (0, 0, 0, 0)), ("Wind", (beaufort_speed(4), 0.3, 0, 0)),
            ("Water", (SEA_STATES["Reef flat"][3], ub, SEA_STATES["Reef flat"][1], L)), ("TimeControl", (0, 0, 0, 0)),
            *(("Interactor%d" % k, (0, 0, 0, 0)) for k in range(4)))
    if not have >= {n for n, _ in want}:  # add what is missing; values and parameters already there stay
        vs = list(mpc.get_editor_property("vector_parameters"))
        for n, c in want:
            if n in have:
                continue
            v = unreal.CollectionVectorParameter()
            v.set_editor_property("parameter_name", n)
            v.set_editor_property("default_value", unreal.LinearColor(*c))
            vs.append(v)
        mpc.set_editor_property("vector_parameters", vs)
        _EAL.save_loaded_asset(mpc)
    return mpc


def _set_mpc(name, value):
    mpc = ensure_collection()
    vs = list(mpc.get_editor_property("vector_parameters"))
    for v in vs:
        if str(v.get_editor_property("parameter_name")) == name:
            v.set_editor_property("default_value", unreal.LinearColor(*value))
    mpc.set_editor_property("vector_parameters", vs)
    _EAL.save_loaded_asset(mpc)


def set_wind(beaufort=4, direction_deg=0.0, gustiness=0.3, speed_mps=None):
    """Editor default weather: Beaufort force 0..12 (or speed_mps), direction the wind blows toward (degrees from +X
    toward +Y)."""
    a = math.radians(direction_deg)
    _set_mpc("FlowDirection", (math.cos(a), math.sin(a), 0, 0))
    _set_mpc("Wind", (beaufort_speed(beaufort) if speed_mps is None else float(speed_mps), gustiness, 0, 0))


def set_time(seconds=None):
    """Wind time: None = the engine clock; a number = a fixed moment (pause, scrub, captures)."""
    _set_mpc("TimeControl", (0, 0, 0, 0) if seconds is None else (1, float(seconds), 0, 0))


def set_interactors(spheres=()):
    """Up to 4 interactors that push plants aside: [(x, y, z, radius)] in Unreal world centimetres. Editor helper;
    at runtime set the MPC vectors Interactor0-3 from Blueprint each frame (footsteps, vehicles, divers)."""
    spheres = list(spheres)[:4]
    for k in range(4):
        _set_mpc("Interactor%d" % k, tuple(spheres[k]) if k < len(spheres) else (0, 0, 0, 0))


def set_sea(state="Reef flat", wave_height=None, period=None, depth=None, current=None, current_direction_deg=None):
    """Underwater plants: a named East African scenario, or your own wave height/period/depth/current; the current
    flows toward current_direction_deg (degrees from +X toward +Y; None = with the wind)."""
    h, T, d, c = SEA_STATES[state]
    h, T, d, c = [x if y is None else y for x, y in ((h, wave_height), (T, period), (d, depth), (c, current))]
    ub, L = wave_at_bed(h, T, d)
    _set_mpc("Water", (c, ub, T, L))
    ca = None if current_direction_deg is None else math.radians(current_direction_deg)
    _set_mpc("WaterDirection", (0, 0, 0, 0) if ca is None else (math.cos(ca), math.sin(ca), 0, 0))
    return ub, L


def load_weather(path):
    """Apply a `mimea-weather` v1 file (Jenga Dunia). Its directions are in the Mimea frame (from +x toward +z), which
    is Unreal's from +X toward +Y, so the angles carry over unchanged."""
    w = json.load(open(path))
    wind, sea = w.get("wind", {}), w.get("sea", {})
    set_wind(speed_mps=wind.get("speed_mps", beaufort_speed(4)), direction_deg=float(wind.get("toward_deg", 0.0)),
             gustiness=float(wind.get("gustiness", 0.3)))
    if sea:
        return set_sea(wave_height=sea.get("wave_height_m"), period=sea.get("period_s"), depth=sea.get("depth_m"),
                       current=sea.get("current_mps"), current_direction_deg=sea.get("current_toward_deg"))


def _expr(mat, cls, x, y, **props):
    e = _MEL.create_material_expression(mat, cls, x, y)
    for k, v in props.items():
        e.set_editor_property(k, v)
    return e


def _wire(a, a_out, b, b_in):
    """connect_material_expressions returns False on a bad pin name instead of raising: never let that pass."""
    if not _MEL.connect_material_expressions(a, a_out, b, b_in):
        raise RuntimeError("cannot connect %s.%s -> %s.%s" % (a.get_name(), a_out, b.get_name(), b_in))


def _mask(mat, src, channel, x, y):  # one channel of a vector output (Component Mask)
    m = _expr(mat, unreal.MaterialExpressionComponentMask, x, y, **{c: c == channel for c in "rgba"})
    _wire(src, "", m, "")
    return m


def _flow_graph(mat, mpc, code=None):
    """Custom node with the flow core -> local-to-world -> World Position Offset. Returns the Custom node."""
    c = _expr(mat, unreal.MaterialExpressionCustom, -700, 600, code=code or flow_code(),
              output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    names = ("Position", "Normal", "UV1", "UV2", "Pivot", "FlowDir", "Wind", "Water", "Plant", "Plant2", "Time",
             "I0", "I1", "I2", "I3", "Local", "WaterDir", "FlowDirW")
    ins = []
    for n in names:
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", n)
        ins.append(ci)
    c.set_editor_property("inputs", ins)
    # Instance space, not Local: World -> Local always means the component, but Local -> World means the instance
    # (HLSLMaterialTranslator.cpp), so rotated HISM plants would lean in their own random directions.
    LOCAL, WORLD = unreal.MaterialVectorCoordTransformSource, unreal.MaterialVectorCoordTransform
    pos = _expr(mat, unreal.MaterialExpressionLocalPosition, -1300, 400)
    nws = _expr(mat, unreal.MaterialExpressionVertexNormalWS, -1500, 480)
    nloc = _expr(mat, unreal.MaterialExpressionTransform, -1300, 480, transform_source_type=LOCAL.TRANSFORMSOURCE_WORLD,
                 transform_type=WORLD.TRANSFORM_INSTANCE)
    _wire(nws, "", nloc, "")
    uv1 = _expr(mat, unreal.MaterialExpressionTextureCoordinate, -1300, 560, coordinate_index=1)
    uv2 = _expr(mat, unreal.MaterialExpressionTextureCoordinate, -1300, 640, coordinate_index=2)
    zero = _expr(mat, unreal.MaterialExpressionConstant3Vector, -1500, 720)  # the plant's base (not its bounds' centre)
    PS = unreal.MaterialPositionTransformSource
    piv = _expr(mat, unreal.MaterialExpressionTransformPosition, -1300, 720, transform_source_type=PS.TRANSFORMPOSSOURCE_INSTANCE,
                transform_type=PS.TRANSFORMPOSSOURCE_WORLD)
    _wire(zero, "", piv, "")

    def coll(name, y):
        return _expr(mat, unreal.MaterialExpressionCollectionParameter, -1500, y, collection=mpc, parameter_name=name)

    fd = coll("FlowDirection", 800)
    fd3 = _expr(mat, unreal.MaterialExpressionComponentMask, -1400, 800, r=True, g=True, b=True, a=False)
    _wire(fd, "", fd3, "")
    fdl = _expr(mat, unreal.MaterialExpressionTransform, -1300, 800, transform_source_type=LOCAL.TRANSFORMSOURCE_WORLD,
                transform_type=WORLD.TRANSFORM_INSTANCE)
    _wire(fd3, "", fdl, "")
    wind, water = coll("Wind", 880), coll("Water", 960)
    wd = coll("WaterDirection", 840)
    wd3 = _expr(mat, unreal.MaterialExpressionComponentMask, -1400, 840, r=True, g=True, b=True, a=False)
    _wire(wd, "", wd3, "")
    wdl = _expr(mat, unreal.MaterialExpressionTransform, -1300, 840, transform_source_type=LOCAL.TRANSFORMSOURCE_WORLD,
                transform_type=WORLD.TRANSFORM_INSTANCE)
    _wire(wd3, "", wdl, "")
    plant = _expr(mat, unreal.MaterialExpressionVectorParameter, -1300, 1040, parameter_name="MimeaPlant",
                  default_value=unreal.LinearColor(0, 10, 0.5, 30))
    plant2 = _expr(mat, unreal.MaterialExpressionVectorParameter, -1300, 1120, parameter_name="MimeaPlant2",
                   default_value=unreal.LinearColor(0.25, 0.1, 6, 1))
    clock = _expr(mat, unreal.MaterialExpressionTime, -1500, 1200)
    tc = coll("TimeControl", 1280)
    tm = _expr(mat, unreal.MaterialExpressionLinearInterpolate, -1300, 1200)  # engine clock or a fixed moment
    _wire(clock, "", tm, "A")
    _wire(_mask(mat, tc, "g", -1400, 1300), "", tm, "B")
    _wire(_mask(mat, tc, "r", -1400, 1340), "", tm, "Alpha")

    def rgba(param, y):  # a Vector Parameter's default output is RGB (3 values): append A for the float4 input
        a = _expr(mat, unreal.MaterialExpressionAppendVector, -1150, y)
        _wire(param, "", a, "A")
        _wire(param, "A", a, "B")
        return a

    plant, plant2 = rgba(plant, 1040), rgba(plant2, 1120)

    def custom(index, default, y):  # per-instance custom data (HISM), default for plain meshes
        e = _expr(mat, unreal.MaterialExpressionPerInstanceCustomData, -1500, y, data_index=index)
        e.set_editor_property("const_default_value", default)
        return e

    loc2 = _expr(mat, unreal.MaterialExpressionAppendVector, -1300, 1700)
    _wire(custom(0, 1.0, 1680), "", loc2, "A")
    _wire(custom(1, 0.0, 1720), "", loc2, "B")
    loc3 = _expr(mat, unreal.MaterialExpressionAppendVector, -1300, 1780)
    _wire(custom(2, 1.0, 1760), "", loc3, "A")
    _wire(custom(3, 0.0, 1800), "", loc3, "B")
    local = _expr(mat, unreal.MaterialExpressionAppendVector, -1150, 1740)  # (wind, wind_dir, water, water_dir)
    _wire(loc2, "", local, "A")
    _wire(loc3, "", local, "B")
    for node, pin in ((pos, "Position"), (nloc, "Normal"), (uv1, "UV1"), (uv2, "UV2"), (piv, "Pivot"), (fdl, "FlowDir"),
                      (wind, "Wind"), (water, "Water"), (plant, "Plant"), (plant2, "Plant2"), (tm, "Time"),
                      (coll("Interactor0", 1360), "I0"), (coll("Interactor1", 1440), "I1"),
                      (coll("Interactor2", 1520), "I2"), (coll("Interactor3", 1600), "I3"), (local, "Local"), (wdl, "WaterDir"), (fd3, "FlowDirW")):
        _wire(node, "", c, pin)
    tr = _expr(mat, unreal.MaterialExpressionTransform, -400, 600, transform_source_type=LOCAL.TRANSFORMSOURCE_INSTANCE,
               transform_type=WORLD.TRANSFORM_WORLD)
    _wire(c, "", tr, "")
    _MEL.connect_material_property(tr, "", unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)
    return c


GRAPH_VERSION = "2"  # bump when a master's graph changes: projects with older masters are rebuilt in place

# Relief for bark: step along the view ray until it goes under the height map (0.5 = the mesh surface). Metres per UV
# come from screen derivatives, so HeightM is real depth at any texture scale. Same maths as Mimea Studio.
RELIEF = """
float2 ux = ddx(UV), uy = ddy(UV);
float3 dx = ddx(Pos), dy = ddy(Pos);
float det = ux.x * uy.y - ux.y * uy.x;
if (abs(det) < 1e-14 || HeightM <= 0.0) return UV;
float3 T = (dx * uy.y - dy * ux.y) / det, B = (dy * ux.x - dx * uy.x) / det;
float2 slide = -float2(dot(T, View) / max(dot(T, T), 1e-6), dot(B, View) / max(dot(B, B), 1e-6)) / max(dot(Nrm, View), 0.25) * HeightM * 100.0;
float2 q = UV - slide * 0.5;
float depth = 0.0, prev = 0.0, dprev = 0.0;
LOOP
for (int k = 0; k <= 14; ++k) {
    depth = k / 14.0;
    float d = 1.0 - Tex.SampleGrad(TexSampler, q + slide * depth, ux, uy).r;
    if (d <= depth) { depth = lerp(prev, depth, (dprev - prev) / max((dprev - prev) + (depth - d), 1e-5)); break; }
    prev = depth; dprev = d;
}
return q + slide * depth;
"""


def _white_mask(path):
    """A white linear texture: the default of the roughness and height parameters (the engine's white one is sRGB,
    which their sampler type refuses)."""
    full = path + "/T_MimeaWhite"
    if _EAL.does_asset_exist(full):
        return _EAL.load_asset(full)
    import struct
    import tempfile
    import zlib
    chunk = lambda t, d: struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d))  # noqa: E731
    f = os.path.join(tempfile.mkdtemp(prefix="mimea_"), "T_MimeaWhite.png")
    with open(f, "wb") as out:
        out.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", 4, 4, 8, 2, 0, 0, 0))
                  + chunk(b"IDAT", zlib.compress((b"\0" + b"\xff" * 12) * 4)) + chunk(b"IEND", b""))
    return _import_texture(f, path, "data")


def _master(mat, mpc, masked, path):
    """The material graph of one master."""
    MP, E = unreal.MaterialProperty, unreal
    white, flat = unreal.load_asset("/Engine/EngineResources/WhiteSquareTexture"), unreal.load_asset("/Engine/EngineMaterials/DefaultNormal")
    mask = _white_mask(path)
    ST = unreal.MaterialSamplerType
    if masked:
        mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
        mat.set_editor_property("two_sided", True)
        mat.set_editor_property("opacity_mask_clip_value", 0.5)  # Mimea's cut-out threshold everywhere
        mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)

    def scalar(name, value, y):
        return _expr(mat, E.MaterialExpressionScalarParameter, -900, y, parameter_name=name, default_value=value)

    def tex(name, default, y, kind):
        e = _expr(mat, E.MaterialExpressionTextureSampleParameter2D, -900, y, parameter_name=name, texture=default, sampler_type=kind)
        if uv:
            _wire(uv, "", e, "UVs")
        return e

    def mul(a, a_out, b, b_out, x, y):
        m = _expr(mat, E.MaterialExpressionMultiply, x, y)
        _wire(a, a_out, m, "A")
        _wire(b, b_out, m, "B")
        return m

    uv = None
    if not masked:  # bark relief: compiled only into instances that switch it on
        c = _expr(mat, E.MaterialExpressionCustom, -1500, -900, code=RELIEF.replace("LOOP", "[loop]"),
                  output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT2)
        ins = []
        for n in ("Tex", "UV", "Pos", "View", "Nrm", "HeightM"):
            ci = unreal.CustomInput()
            ci.set_editor_property("input_name", n)
            ins.append(ci)
        c.set_editor_property("inputs", ins)
        uv0 = _expr(mat, E.MaterialExpressionTextureCoordinate, -1800, -900)
        for node, pin in ((_expr(mat, E.MaterialExpressionTextureObjectParameter, -1800, -1000, parameter_name="HeightMap", texture=mask,
                                 sampler_type=ST.SAMPLERTYPE_MASKS), "Tex"), (uv0, "UV"),
                          (_expr(mat, E.MaterialExpressionWorldPosition, -1800, -820,
                                 world_position_shader_offset=unreal.WorldPositionIncludedOffsets.WPT_CAMERA_RELATIVE), "Pos"),
                          (_expr(mat, E.MaterialExpressionCameraVectorWS, -1800, -760), "View"),
                          (_expr(mat, E.MaterialExpressionVertexNormalWS, -1800, -700), "Nrm"),
                          (_expr(mat, E.MaterialExpressionScalarParameter, -1800, -640, parameter_name="HeightM", default_value=0.0), "HeightM")):
            _wire(node, "", c, pin)
        uv = _expr(mat, E.MaterialExpressionStaticSwitchParameter, -1200, -900, parameter_name="Relief", default_value=False)
        _wire(c, "", uv, "True")
        _wire(uv0, "", uv, "False")
    base = tex("BaseColor", white, -200, ST.SAMPLERTYPE_COLOR)
    tint = _expr(mat, E.MaterialExpressionVectorParameter, -900, -350, parameter_name="Tint", default_value=unreal.LinearColor(1, 1, 1, 1))
    colour = mul(mul(base, "RGB", tint, "", -600, -300), "", _expr(mat, E.MaterialExpressionVertexColor, -900, -450), "", -400, -300)
    _MEL.connect_material_property(colour, "", MP.MP_BASE_COLOR)
    _MEL.connect_material_property(tex("Normal", flat, 100, ST.SAMPLERTYPE_NORMAL), "RGB", MP.MP_NORMAL)
    _MEL.connect_material_property(mul(tex("RoughnessMap", mask, 250, ST.SAMPLERTYPE_MASKS), "R", scalar("Roughness", 0.8, 400), "", -400, 250),
                                   "", MP.MP_ROUGHNESS)
    glow = _expr(mat, E.MaterialExpressionVectorParameter, -900, -700, parameter_name="EmissiveColor", default_value=unreal.LinearColor(0, 0, 0, 1))
    _MEL.connect_material_property(mul(tex("EmissiveMap", white, -600, ST.SAMPLERTYPE_COLOR), "RGB", glow, "", -400, -600), "", MP.MP_EMISSIVE_COLOR)
    # Light through leaves (Two Sided Foliage) or inside thick flesh (Subsurface): instances pick the shading model.
    _MEL.connect_material_property(mul(colour, "", scalar("Translucency", 0.0, -100), "", -200, -100), "", MP.MP_SUBSURFACE_COLOR)
    _MEL.connect_material_property(scalar("Density", 0.4, 0), "", MP.MP_OPACITY)  # Subsurface only: lower = more scattering
    if masked:
        _MEL.connect_material_property(base, "A", MP.MP_OPACITY_MASK)
    _flow_graph(mat, mpc)


def ensure_masters(path=FLOW_DIR, rebuild=False):
    """M_MimeaPlant (opaque: bark, fruit) and M_MimeaPlantMasked (two-sided, alpha mask: leaves, flowers,
    billboard). Parameters: BaseColor, Normal, RoughnessMap, EmissiveMap, HeightMap (textures), Tint, EmissiveColor
    (colours), Roughness, Translucency, Density, HeightM (scalars), Relief (static switch: bark parallax, opaque only),
    MimeaPlant/MimeaPlant2 (wind response). Masters made by an older version of this script are rebuilt in place, so
    existing instances keep their parent and values."""
    mpc = ensure_collection(path)
    out = {}
    for name, masked in (("M_MimeaPlant", False), ("M_MimeaPlantMasked", True)):
        mat = _load_or_create(name, path, unreal.Material, unreal.MaterialFactoryNew())
        if rebuild or _EAL.get_metadata_tag(mat, "MimeaGraph") != GRAPH_VERSION:
            _MEL.delete_all_material_expressions(mat)
            _master(mat, mpc, masked, path)
            _MEL.recompile_material(mat)
            _EAL.set_metadata_tag(mat, "MimeaGraph", GRAPH_VERSION)
            _EAL.save_loaded_asset(mat)
        out[masked] = mat
    return out[False], out[True]


def _import_texture(path, dest, kind="color"):
    """kind: color (sRGB), cutout (sRGB, alpha keeps its coverage in the mips), normal, or data (linear: roughness, height)."""
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", path)
    task.set_editor_property("destination_path", dest)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", False)
    _AT.import_asset_tasks([task])
    paths = task.get_editor_property("imported_object_paths")
    tex = _EAL.load_asset(str(paths[0])) if paths else None
    if tex and kind == "cutout":  # without this, crowns thin out with distance
        tex.set_editor_property("do_scale_mips_for_alpha_coverage", True)
        tex.set_editor_property("alpha_coverage_thresholds", unreal.Vector4(0.0, 0.0, 0.0, 0.5))
    if tex and kind == "data":
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
        tex.set_editor_property("srgb", False)
    if tex and kind == "normal":  # Mimea normal maps are OpenGL (+Y); Unreal expects DirectX (-Y)
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
        tex.set_editor_property("srgb", False)
        tex.set_editor_property("flip_green_channel", True)
    if tex:
        _EAL.save_loaded_asset(tex)
    return tex


def apply_flow(static_mesh, meta, model_dir, dest):
    """Give every material slot of an imported Mimea mesh a flow material instance from the sidecar data."""
    opaque, masked = ensure_masters()
    w = meta["wind"]
    plant = unreal.LinearColor(1.0 if w["medium"] == "water" else 0.0, w["height"], w["sway_hz"], w["lean_speed"])
    plant2 = unreal.LinearColor(w["max_lean"], w["leaf_size"], w["flutter_hz"], w.get("stem_bend", 1.0))
    by_name = {m["name"]: m for m in meta["materials"]}
    mats = list(static_mesh.get_editor_property("static_materials"))
    tex_dest = dest + "/Textures"
    for sm in mats:
        slot = str(sm.get_editor_property("material_slot_name"))
        m = by_name.get(slot) or next((v for k, v in by_name.items() if slot.startswith(k) or k.startswith(slot)), None)
        if m is None:
            unreal.log_warning("mimea: no sidecar material for slot %s" % slot)
            continue
        parent = masked if (m["alpha_mask"] or m["double_sided"]) else opaque
        mi = _load_or_create("MI_" + m["name"], dest, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        _MEL.set_material_instance_parent(mi, parent)
        _MEL.set_material_instance_vector_parameter_value(mi, "Tint", unreal.LinearColor(*m["color"], 1.0))
        _MEL.set_material_instance_vector_parameter_value(mi, "MimeaPlant", plant)
        _MEL.set_material_instance_vector_parameter_value(mi, "MimeaPlant2", plant2)
        have = set()
        for key, pname, kind in (("texture", "BaseColor", "cutout" if m["alpha_mask"] else "color"), ("normal_texture", "Normal", "normal"),
                                 ("roughness_texture", "RoughnessMap", "data"), ("emissive_texture", "EmissiveMap", "color"),
                                 ("height_texture", "HeightMap", "data")):
            rel = m.get(key)
            if not rel or (key == "height_texture" and parent is masked):
                continue
            p = rel if os.path.isabs(rel) else os.path.join(model_dir, rel)
            if not os.path.exists(p):
                unreal.log_warning("mimea: texture missing %s" % p)
                continue
            tex = _import_texture(p, tex_dest, kind)
            if tex:
                _MEL.set_material_instance_texture_parameter_value(mi, pname, tex)
                have.add(pname)
        trans, solid = float(m.get("translucency", 0.0)), bool(m.get("solid"))
        for pname, v in (("Roughness", 1.0 if "RoughnessMap" in have else 0.8), ("Translucency", trans),
                         ("HeightM", float(m.get("height_m", 0.0)))):
            if pname != "HeightM" or parent is opaque:
                _MEL.set_material_instance_scalar_parameter_value(mi, pname, v)
        _MEL.set_material_instance_vector_parameter_value(mi, "EmissiveColor", unreal.LinearColor(*m.get("emissive", (0, 0, 0)), 1.0))
        if parent is opaque:
            _MEL.set_material_instance_static_switch_parameter_value(mi, "Relief", "HeightMap" in have and m.get("height_m", 0) > 0)
        SM = unreal.MaterialShadingModel
        ov = unreal.MaterialInstanceBasePropertyOverrides()
        for k, v in (("override_shading_model", True), ("shading_model", SM.MSM_DEFAULT_LIT if trans <= 0 else
                      SM.MSM_SUBSURFACE if solid else SM.MSM_TWO_SIDED_FOLIAGE),
                     ("override_two_sided", True), ("two_sided", bool(m["double_sided"]))):  # the billboard has a quad per side
            ov.set_editor_property(k, v)
        mi.set_editor_property("base_property_overrides", ov)
        _MEL.update_material_instance(mi)
        _EAL.save_loaded_asset(mi)
        sm.set_editor_property("material_interface", mi)
    static_mesh.set_editor_property("static_materials", mats)
    _EAL.save_loaded_asset(static_mesh)


def import_plant(path, dest="/Game/Mimea", screen_sizes=None):
    """import_fbx + materials and wind: reads <name>.mimea.json next to the FBX and assigns flow material instances.
    screen_sizes: LOD switch sizes (default: the plant's own, from that file)."""
    base = os.path.splitext(path)[0]
    meta_path = (base[:-6] if base.endswith("_ascii") else base) + ".mimea.json"
    if not os.path.exists(meta_path):
        unreal.log_warning("mimea: %s missing; no wind materials (export with Mimea 0.3 or newer)" % meta_path)
        return import_fbx(path, dest, screen_sizes or SCREEN_SIZES)
    meta = json.load(open(meta_path))
    sizes = meta.get("lod_screen_sizes")
    paths = import_fbx(path, dest, screen_sizes or ((1.0, *sizes[:-1]) if sizes else SCREEN_SIZES))
    for p in paths:
        sm = _EAL.load_asset(str(p))
        if isinstance(sm, unreal.StaticMesh):
            apply_flow(sm, meta, os.path.dirname(os.path.abspath(path)), dest)
    return paths


def read_instances(path, ext=".fbx"):
    """A `mimea-instances` v1 file (Jenga Dunia, `mimea scatter`) or a legacy meadow file as (meta, rows): every row
    a dict by column name with defaults wind 1, wind_dir 0, water 1, water_dir 0, y 0 (Mimea frame, metres)."""
    with open(path) as f:
        meta = json.load(f)
    if meta.get("format", "mimea-instances") != "mimea-instances" or meta.get("version", 1) > 1:
        raise ValueError("%s is %s v%s; this importer reads mimea-instances v1" % (path, meta.get("format"), meta.get("version")))
    cols = meta.get("columns") or ["variant", "x", "z", "yaw", "scale"]
    defaults = {"y": 0.0, "yaw": 0.0, "scale": 1.0, "wind": 1.0, "wind_dir": 0.0, "water": 1.0, "water_dir": 0.0}
    rows = []
    for r in meta["instances"]:
        d = dict(defaults, **dict(zip(cols, r)))
        d["variant"] = int(d["variant"])
        rows.append(d)
    n = len(meta["variants"])
    if any(not 0 <= d["variant"] < n for d in rows):
        raise ValueError("%s: a plant uses a variant that is not listed (%d variants)" % (path, n))
    folder = os.path.join(os.path.dirname(os.path.abspath(path)), meta.get("assets_dir", "."))
    lost = [v for v in (meta["variants"][k] + ext for k in sorted({d["variant"] for d in rows})) if not os.path.exists(os.path.join(folder, v))]
    if lost:
        raise FileNotFoundError("the meadow's plants are missing from %s: %s" % (folder, ", ".join(lost)))
    return meta, rows


def import_meadow(path, dest="/Game/Mimea", label=None):
    """Place a `mimea-instances` file (Jenga Dunia world vegetation or `mimea scatter`) in the open level: each
    variant (<assets_dir>/<v>.fbx) is imported once with import_plant, then one actor with a hierarchical instanced
    static mesh per variant holds its plants (Mimea x, y, z metres -> Unreal X, Z, Y cm; tilted to the ground normal
    when the file has one). Per instance, custom data 0-3 = (wind, wind_dir, water, water_dir): the flow material
    reads them, so every plant gets its own terrain wind and water. Honours cull_m and cast_shadows; a `mimea-weather`
    file beside it (<name>_weather.json or weather.json) sets the weather. Returns the actors."""
    meta, rows = read_instances(path)
    base = os.path.join(os.path.dirname(os.path.abspath(path)), meta.get("assets_dir", "."))
    meshes = []
    used = {r["variant"] for r in rows}
    for vi, v in enumerate(meta["variants"]):
        sm = None
        if vi not in used:
            meshes.append(None)
            continue
        for p in import_plant(os.path.join(base, v + ".fbx"), dest + "/" + meta["name"]):
            a = _EAL.load_asset(str(p))
            if isinstance(a, unreal.StaticMesh):
                sm = a
        if sm is None:
            raise RuntimeError("mimea: %s.fbx did not import as a static mesh" % v)
        meshes.append(sm)
    eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    # Importing the same file (under the same label) again replaces the earlier meadow.
    tag = "MimeaMeadow:%s:%s" % (label or "", os.path.realpath(path))
    for old in [a for a in eas.get_all_level_actors() if tag in [str(t) for t in a.tags]]:
        eas.destroy_actor(old)
    subs = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    lib = unreal.SubobjectDataBlueprintFunctionLibrary
    actors = []
    for vi, sm in enumerate(meshes):
        mine = [r for r in rows if r["variant"] == vi]
        if sm is None or not mine:
            continue
        actor = eas.spawn_actor_from_class(unreal.Actor, unreal.Vector(0, 0, 0))
        actor.set_actor_label("%s_%s" % (label or meta["name"], meta["variants"][vi]))
        actor.tags = [tag]
        root = subs.k2_gather_subobject_data_for_instance(actor)[0]
        handle, _ = subs.add_new_subobject(unreal.AddNewSubobjectParams(
            parent_handle=root, new_class=unreal.HierarchicalInstancedStaticMeshComponent))
        hism = lib.get_object(lib.get_data(handle))
        hism.set_static_mesh(sm)
        hism.set_num_custom_data_floats(4)

        def xf(r):
            loc = unreal.Vector(r["x"] * 100.0, r["z"] * 100.0, r["y"] * 100.0)
            yaw = unreal.Rotator(0.0, 0.0, math.degrees(r["yaw"]))
            if "ny" in r:  # tilt the plant's up axis to the ground normal
                up = unreal.Vector(r["nx"], r["nz"], r["ny"])
                yaw = unreal.MathLibrary.make_rot_from_zx(up, unreal.MathLibrary.get_forward_vector(yaw))
            return unreal.Transform(location=loc, rotation=yaw, scale=[r["scale"]] * 3)

        first = hism.get_instance_count()
        hism.add_instances([xf(r) for r in mine], False, True)
        for k, r in enumerate(mine):
            for c, key in enumerate(("wind", "wind_dir", "water", "water_dir")):
                hism.set_custom_data_value(first + k, c, float(r.get(key, 1.0 if key in ("wind", "water") else 0.0)), False)
        if meta.get("cast_shadows") is False:
            hism.set_cast_shadow(False)
        if meta.get("cull_m"):
            cm = int(float(meta["cull_m"]) * 100)
            hism.set_cull_distances(int(cm * 0.8), cm)
        actors.append(actor)
    folder = os.path.dirname(os.path.abspath(path))
    for wf in (os.path.join(folder, meta["name"] + "_weather.json"), os.path.join(folder, "weather.json")):
        if os.path.exists(wf):
            load_weather(wf)
            break
    unreal.log("mimea: meadow %s: %d plants in %d instanced meshes" % (meta["name"], len(rows), len(actors)))
    return actors
