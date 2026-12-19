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
float3 q = F.run(pm, nm, float2(UV1.x, 1.0 - UV1.y), float2(UV2.x, 1.0 - UV2.y), Plant, Plant2, piv,
                 float4(d, Wind.x, Wind.y), float4(d, Water.x, Water.y), float4(Water.z, Water.w, 0.0, 0.0), Time);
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
    if have != {"FlowDirection", "Wind", "Water", "TimeControl", "Interactor0", "Interactor1", "Interactor2", "Interactor3"}:
        ub, L = wave_at_bed(*SEA_STATES["Reef flat"][:3])
        vs = []
        for n, c in (("FlowDirection", (1, 0, 0, 0)), ("Wind", (beaufort_speed(4), 0.3, 0, 0)),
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


def set_wind(beaufort=4, direction_deg=0.0, gustiness=0.3):
    """Editor default weather: Beaufort force 0..12, direction the wind blows toward (degrees from +X toward +Y)."""
    a = math.radians(direction_deg)
    _set_mpc("FlowDirection", (math.cos(a), math.sin(a), 0, 0))
    _set_mpc("Wind", (beaufort_speed(beaufort), gustiness, 0, 0))


def set_time(seconds=None):
    """Wind time: None = the engine clock; a number = a fixed moment (pause, scrub, captures)."""
    _set_mpc("TimeControl", (0, 0, 0, 0) if seconds is None else (1, float(seconds), 0, 0))


def set_interactors(spheres=()):
    """Up to 4 interactors that push plants aside: [(x, y, z, radius)] in Unreal world centimetres. Editor helper;
    at runtime set the MPC vectors Interactor0-3 from Blueprint each frame (footsteps, vehicles, divers)."""
    spheres = list(spheres)[:4]
    for k in range(4):
        _set_mpc("Interactor%d" % k, tuple(spheres[k]) if k < len(spheres) else (0, 0, 0, 0))


def set_sea(state="Reef flat", wave_height=None, period=None, depth=None, current=None):
    """Underwater plants: a named East African scenario, or your own wave height/period/depth/current."""
    h, T, d, c = SEA_STATES[state]
    h, T, d, c = [x if y is None else y for x, y in ((h, wave_height), (T, period), (d, depth), (c, current))]
    ub, L = wave_at_bed(h, T, d)
    _set_mpc("Water", (c, ub, T, L))
    return ub, L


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
             "I0", "I1", "I2", "I3")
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
    for node, pin in ((pos, "Position"), (nloc, "Normal"), (uv1, "UV1"), (uv2, "UV2"), (piv, "Pivot"), (fdl, "FlowDir"),
                      (wind, "Wind"), (water, "Water"), (plant, "Plant"), (plant2, "Plant2"), (tm, "Time"),
                      (coll("Interactor0", 1360), "I0"), (coll("Interactor1", 1440), "I1"),
                      (coll("Interactor2", 1520), "I2"), (coll("Interactor3", 1600), "I3")):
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


def import_meadow(path, dest="/Game/Mimea", folder=None):
    """Place a `mimea scatter` meadow (<name>_meadow.json, FBX variants next to it) in the open level: each variant
    is imported once with import_plant, then one StaticMeshActor per instance (Mimea x, z metres -> Unreal X, Y cm)
    in the World Outliner folder `folder`. Every actor has its own world position, so gusts and waves roll across.
    ponytail: one actor per plant (fine for hundreds); use Foliage / HISM for tens of thousands."""
    meta = json.load(open(path))
    base = os.path.dirname(os.path.abspath(path))
    meshes = []
    for v in meta["variants"]:
        sm = next((_EAL.load_asset(str(p)) for p in import_plant(os.path.join(base, v + ".fbx"), dest + "/" + meta["name"])
                   if isinstance(_EAL.load_asset(str(p)), unreal.StaticMesh)), None)
        meshes.append(sm)
    actors = []
    sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    for k, (vi, x, z, yaw, s) in enumerate(meta["instances"]):
        if meshes[vi] is None:
            continue
        a = sub.spawn_actor_from_object(meshes[vi], unreal.Vector(x * 100.0, z * 100.0, 0.0),
                                        unreal.Rotator(0.0, 0.0, math.degrees(yaw)))
        a.set_actor_scale3d(unreal.Vector(s, s, s))
        a.set_actor_label("%s_%04d" % (meta["name"], k))
        a.set_folder_path(folder or (meta["name"] + "_meadow"))
        actors.append(a)
    unreal.log("mimea: meadow %s: %d plants" % (meta["name"], len(actors)))
    return actors
