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
    return math.pi * max(0.0, height) / (T * math.sinh(k * h)), 2 * math.pi / k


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
float2 dw = dot(WaterDir.xy, WaterDir.xy) > 0.0 ? WaterDir.xy : d;  // the current's direction (default: with the wind)
float4 wv = float4(d, Wind.x, Wind.y), wa = float4(dw, Water.x, Water.y);
F.localize(wv, wa, Local);  // per-instance terrain/water conditions (HISM custom data 0-3; (1, 0, 1, 0) when absent)
float3 q = F.run(pm, nm, float2(UV1.x, 1.0 - UV1.y), float2(UV2.x, 1.0 - UV2.y), Plant, Plant2, piv,
                 wv, wa, float4(Water.z, Water.w, 0.0, 0.0), Time);
float4 its[4] = { I0, I1, I2, I3 };
for (int k = 0; k < 4; ++k)  // interactors: Unreal world cm (X, Y, Z, radius) -> Mimea frame metres
    q = F.push(q, pm, piv, Plant.y, float4(its[k].x, its[k].z, its[k].y, its[k].w) * 0.01);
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
    if have != {"FlowDirection", "WaterDirection", "Wind", "Water", "TimeControl", "Interactor0", "Interactor1", "Interactor2",
                "Interactor3"}:
        ub, L = wave_at_bed(*SEA_STATES["Reef flat"][:3])
        vs = []
        for n, c in (("FlowDirection", (1, 0, 0, 0)), ("WaterDirection", (0, 0, 0, 0)), ("Wind", (beaufort_speed(4), 0.3, 0, 0)),
                     ("Water", (SEA_STATES["Reef flat"][3], ub, SEA_STATES["Reef flat"][1], L)),
                     ("TimeControl", (0, 0, 0, 0)),
                     ("Interactor0", (0, 0, 0, 0)), ("Interactor1", (0, 0, 0, 0)),
                     ("Interactor2", (0, 0, 0, 0)), ("Interactor3", (0, 0, 0, 0))):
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
             "I0", "I1", "I2", "I3", "Local", "WaterDir")
    ins = []
    for n in names:
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", n)
        ins.append(ci)
    c.set_editor_property("inputs", ins)
    LOCAL, WORLD = unreal.MaterialVectorCoordTransformSource, unreal.MaterialVectorCoordTransform
    pos = _expr(mat, unreal.MaterialExpressionLocalPosition, -1300, 400)
    nws = _expr(mat, unreal.MaterialExpressionVertexNormalWS, -1500, 480)
    nloc = _expr(mat, unreal.MaterialExpressionTransform, -1300, 480, transform_source_type=LOCAL.TRANSFORMSOURCE_WORLD,
                 transform_type=WORLD.TRANSFORM_LOCAL)
    _wire(nws, "", nloc, "")
    uv1 = _expr(mat, unreal.MaterialExpressionTextureCoordinate, -1300, 560, coordinate_index=1)
    uv2 = _expr(mat, unreal.MaterialExpressionTextureCoordinate, -1300, 640, coordinate_index=2)
    piv = _expr(mat, unreal.MaterialExpressionObjectPositionWS, -1300, 720)

    def coll(name, y):
        return _expr(mat, unreal.MaterialExpressionCollectionParameter, -1500, y, collection=mpc, parameter_name=name)

    fd = coll("FlowDirection", 800)
    fd3 = _expr(mat, unreal.MaterialExpressionComponentMask, -1400, 800, r=True, g=True, b=True, a=False)
    _wire(fd, "", fd3, "")
    fdl = _expr(mat, unreal.MaterialExpressionTransform, -1300, 800, transform_source_type=LOCAL.TRANSFORMSOURCE_WORLD,
                transform_type=WORLD.TRANSFORM_LOCAL)
    _wire(fd3, "", fdl, "")
    wind, water = coll("Wind", 880), coll("Water", 960)
    wd = coll("WaterDirection", 840)
    wd3 = _expr(mat, unreal.MaterialExpressionComponentMask, -1400, 840, r=True, g=True, b=True, a=False)
    _wire(wd, "", wd3, "")
    wdl = _expr(mat, unreal.MaterialExpressionTransform, -1300, 840, transform_source_type=LOCAL.TRANSFORMSOURCE_WORLD,
                transform_type=WORLD.TRANSFORM_LOCAL)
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
                      (coll("Interactor2", 1520), "I2"), (coll("Interactor3", 1600), "I3"), (local, "Local"), (wdl, "WaterDir")):
        _wire(node, "", c, pin)
    tr = _expr(mat, unreal.MaterialExpressionTransform, -400, 600, transform_source_type=LOCAL.TRANSFORMSOURCE_LOCAL,
               transform_type=WORLD.TRANSFORM_WORLD)
    _wire(c, "", tr, "")
    _MEL.connect_material_property(tr, "", unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)
    return c


def ensure_masters(path=FLOW_DIR, rebuild=False):
    """M_MimeaPlant (opaque: bark, fruit) and M_MimeaPlantMasked (two-sided, alpha mask: leaves, flowers,
    billboard). Parameters: BaseColor, Normal (textures), Tint (colour), MimeaPlant/MimeaPlant2 (wind response)."""
    mpc = ensure_collection(path)
    out = {}
    for name, masked in (("M_MimeaPlant", False), ("M_MimeaPlantMasked", True)):
        full = "%s/%s" % (path, name)
        if _EAL.does_asset_exist(full) and not rebuild:
            out[masked] = _EAL.load_asset(full)
            continue
        if _EAL.does_asset_exist(full):
            _EAL.delete_asset(full)
        mat = _AT.create_asset(name, path, unreal.Material, unreal.MaterialFactoryNew())
        if masked:
            mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
            mat.set_editor_property("two_sided", True)
        white = unreal.load_asset("/Engine/EngineResources/WhiteSquareTexture")
        flat = unreal.load_asset("/Engine/EngineMaterials/DefaultNormal")
        base = _expr(mat, unreal.MaterialExpressionTextureSampleParameter2D, -900, -200, parameter_name="BaseColor", texture=white)
        nrm = _expr(mat, unreal.MaterialExpressionTextureSampleParameter2D, -900, 100, parameter_name="Normal", texture=flat,
                    sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
        tint = _expr(mat, unreal.MaterialExpressionVectorParameter, -900, -350, parameter_name="Tint",
                     default_value=unreal.LinearColor(1, 1, 1, 1))
        vc = _expr(mat, unreal.MaterialExpressionVertexColor, -900, -450)
        m1 = _expr(mat, unreal.MaterialExpressionMultiply, -600, -300)
        _wire(base, "RGB", m1, "A")
        _wire(tint, "", m1, "B")
        m2 = _expr(mat, unreal.MaterialExpressionMultiply, -400, -300)
        _wire(m1, "", m2, "A")
        _wire(vc, "", m2, "B")
        _MEL.connect_material_property(m2, "", unreal.MaterialProperty.MP_BASE_COLOR)
        _MEL.connect_material_property(nrm, "RGB", unreal.MaterialProperty.MP_NORMAL)
        rough = _expr(mat, unreal.MaterialExpressionScalarParameter, -600, 250, parameter_name="Roughness", default_value=0.8)
        _MEL.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
        if masked:
            _MEL.connect_material_property(base, "A", unreal.MaterialProperty.MP_OPACITY_MASK)
        _flow_graph(mat, mpc)
        _MEL.recompile_material(mat)
        _EAL.save_loaded_asset(mat)
        out[masked] = mat
    return out[False], out[True]


def _import_texture(path, dest, normal=False):
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", path)
    task.set_editor_property("destination_path", dest)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", False)
    _AT.import_asset_tasks([task])
    paths = task.get_editor_property("imported_object_paths")
    tex = _EAL.load_asset(str(paths[0])) if paths else None
    if tex and normal:  # Mimea normal maps are OpenGL (+Y); Unreal expects DirectX (-Y)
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
        for key, pname, normal in (("texture", "BaseColor", False), ("normal_texture", "Normal", True)):
            rel = m.get(key)
            if not rel:
                continue
            p = rel if os.path.isabs(rel) else os.path.join(model_dir, rel)
            if not os.path.exists(p):
                unreal.log_warning("mimea: texture missing %s" % p)
                continue
            tex = _import_texture(p, tex_dest, normal)
            if tex:
                _MEL.set_material_instance_texture_parameter_value(mi, pname, tex)
        _EAL.save_loaded_asset(mi)
        sm.set_editor_property("material_interface", mi)
    static_mesh.set_editor_property("static_materials", mats)
    _EAL.save_loaded_asset(static_mesh)


def import_plant(path, dest="/Game/Mimea", screen_sizes=SCREEN_SIZES):
    """import_fbx + wind: reads <name>.mimea.json next to the FBX and assigns flow material instances."""
    paths = import_fbx(path, dest, screen_sizes)
    base = os.path.splitext(path)[0]
    meta_path = (base[:-6] if base.endswith("_ascii") else base) + ".mimea.json"
    if not os.path.exists(meta_path):
        unreal.log_warning("mimea: %s missing; no wind materials (export with Mimea 0.4+)" % meta_path)
        return paths
    meta = json.load(open(meta_path))
    for p in paths:
        sm = _EAL.load_asset(str(p))
        if isinstance(sm, unreal.StaticMesh):
            apply_flow(sm, meta, os.path.dirname(os.path.abspath(path)), dest)
    return paths


def read_instances(path):
    """A `mimea-instances` v1 file (Jenga Dunia, `mimea scatter`) or a legacy meadow file as (meta, rows): every row
    a dict by column name with defaults wind 1, wind_dir 0, water 1, water_dir 0, y 0 (Mimea frame, metres)."""
    meta = json.load(open(path))
    cols = meta.get("columns") or ["variant", "x", "z", "yaw", "scale"]
    defaults = {"y": 0.0, "wind": 1.0, "wind_dir": 0.0, "water": 1.0, "water_dir": 0.0}
    rows = []
    for r in meta["instances"]:
        d = dict(defaults, **dict(zip(cols, r)))
        d["variant"] = int(d["variant"])
        rows.append(d)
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
    for v in meta["variants"]:
        sm = None
        for p in import_plant(os.path.join(base, v + ".fbx"), dest + "/" + meta["name"]):
            a = _EAL.load_asset(str(p))
            if isinstance(a, unreal.StaticMesh):
                sm = a
        meshes.append(sm)
    eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    subs = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    lib = unreal.SubobjectDataBlueprintFunctionLibrary
    actors = []
    for vi, sm in enumerate(meshes):
        mine = [r for r in rows if r["variant"] == vi]
        if sm is None or not mine:
            continue
        actor = eas.spawn_actor_from_class(unreal.Actor, unreal.Vector(0, 0, 0))
        actor.set_actor_label("%s_%s" % (label or meta["name"], meta["variants"][vi]))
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
