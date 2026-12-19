"""Maya integration, tested headlessly in Maya 2027 + mayaUsd 0.37 by tests/test_maya_import.py.
Script Editor (Python):  import mimea_maya; mimea_maya.generate("oak")
The FBX LOD group imports as a native Maya lodGroup node (screen-height thresholds), one shading group
per part, UV set mimea_wind and colour set colorSet0. USD (.usda) also works through mayaUsd
(File > Import or a stage/proxy); its "lod" variant set switches LODs.
"""
import json
import os
import subprocess
import sys
import tempfile

import maya.cmds as cmds

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
EXE = os.environ.get("MIMEA_BIN") or os.path.join(ROOT, "build", "mimea" + (".exe" if os.name == "nt" else ""))

def texture_root(out_dir):
    """datasets/ relative to out_dir, so exported files reference textures portably. realpath: macOS temp dirs
    are /var -> /private/var. Different drives on Windows have no relative path: fall back to absolute."""
    ds = os.path.realpath(os.path.join(ROOT, "datasets"))
    try:
        return os.path.relpath(ds, os.path.realpath(out_dir)).replace("\\", "/") + "/"
    except ValueError:
        return ds.replace("\\", "/") + "/"



def import_fbx(path):
    if not cmds.pluginInfo("fbxmaya", query=True, loaded=True):
        cmds.loadPlugin("fbxmaya")
    nodes = cmds.file(path, i=True, type="FBX", ignoreVersion=True, returnNewNodes=True)
    # Mimea writes texture paths relative to the FBX (-t, impostor and generated PNGs), but Maya resolves a
    # relative fileTextureName against the project's workspace, so the textures came in missing. Anchor them.
    base = os.path.dirname(os.path.abspath(path))
    for f in cmds.ls(nodes, type="file"):
        p = cmds.getAttr(f + ".fileTextureName")
        if p and not os.path.isabs(p):
            cmds.setAttr(f + ".fileTextureName", os.path.normpath(os.path.join(base, p)), type="string")
    return nodes


def generate(preset, seed=None, lods=4):
    """Run the mimea CLI on presets/<preset>.species and import the FBX."""
    out = tempfile.mkdtemp(prefix="mimea_")
    cmd = [EXE, os.path.join(ROOT, "presets", preset + ".species"), "-o", out, "-f", "fbx", "-l", str(lods),
           "-t", texture_root(out), "--json"]
    if seed is not None:
        cmd += ["-s", str(seed)]
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode:
        raise RuntimeError(r.stderr)
    report = json.loads(r.stdout)
    fbx = [f for f in report["files"] if f.endswith(".fbx")][0]
    return import_fbx(fbx)


# ---------------------------------------------------------------------------------------------------------------
# Wind and water (integrations/WIND.md) and meadows / Jenga Dunia worlds (integrations/JENGA_DUNIA.md).
# Maya is Y up in centimetres: the Mimea frame x 100, no rotation. The mimeaFlow deformer (mimea_flow_deformer.py)
# runs the shared flow model with numpy on every vertex, driven by time1.
import math

HERE = os.path.dirname(os.path.abspath(__file__))
DEFORMER = "mimeaFlow"
BEAUFORT_MID = (0.1, 0.9, 2.5, 4.4, 6.7, 9.4, 12.3, 15.5, 19.0, 22.6, 26.5, 30.6, 35.0)  # m/s (src/flow.cpp)
SEA_STATES = {"Calm lagoon": (0.1, 3.0, 2.0, 0.05), "Reef flat": (0.3, 8.0, 1.5, 0.15),
              "Exposed monsoon coast": (1.0, 8.0, 5.0, 0.1), "Tidal channel": (0.2, 4.0, 4.0, 0.4)}
PLANT_ATTRS = (("medium", "medium"), ("height", "height"), ("swayHz", "sway_hz"), ("leanSpeed", "lean_speed"),
               ("maxLean", "max_lean"), ("leafSize", "leaf_size"), ("flutterHz", "flutter_hz"), ("stemBend", "stem_bend"))
# Maya's FBX importer keeps V as written (measured by tests/test_maya_wind.py against the glb); Unreal's flips it.
FBX_FLIPS_V = False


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


def compiled_plugin():
    """The compiled mimeaFlow plug-in (integrations/maya/plugin, built by CMake when Maya is installed): env
    MIMEA_MAYA_PLUGIN (a path, or "python" to force the Python node), build/maya/ in a source checkout, or a
    plug-ins/ folder beside this script. None when not built."""
    env = os.environ.get("MIMEA_MAYA_PLUGIN", "")
    if env.lower() == "python":
        return None
    ext = {"darwin": ".bundle", "win32": ".mll"}.get(sys.platform, ".so")
    for p in (env, os.path.join(ROOT, "build", "maya", "mimea_flow" + ext), os.path.join(HERE, "plug-ins", "mimea_flow" + ext)):
        if p and os.path.exists(p):
            return p
    return None


def load_plugin():
    """Load the mimeaFlow deformer: the compiled plug-in when built (fast), else the Python one (numpy). Both have
    the same node name and attributes. Returns the loaded plug-in's name."""
    for name in ("mimea_flow", "mimea_flow_deformer"):
        if cmds.pluginInfo(name, query=True, loaded=True):
            return name
    path = compiled_plugin()
    if path:
        try:
            cmds.loadPlugin(path, quiet=True)
            return "mimea_flow"
        except RuntimeError:  # built for another Maya version: fall back
            pass
    cmds.loadPlugin(os.path.join(HERE, "mimea_flow_deformer.py"), quiet=True)
    return "mimea_flow_deformer"


def plant_wind(path=None):
    """The plant's wind response from <name>.mimea.json next to `path` (defaults: a 10 m tree)."""
    w = {"medium": 0.0, "height": 10.0, "sway_hz": 0.5, "lean_speed": 30.0, "max_lean": 0.25, "leaf_size": 0.1,
         "flutter_hz": 6.0, "stem_bend": 1.0}
    if path:
        base = os.path.splitext(path)[0]
        meta = (base[:-6] if base.endswith("_ascii") else base) + ".mimea.json"
        if os.path.exists(meta):
            s = json.load(open(meta))["wind"]
            w.update({k: (1.0 if s[k] == "water" else 0.0) if k == "medium" else float(s.get(k, w[k])) for k in w})
    return w


def _mesh_height(shape):
    return cmds.polyEvaluate(shape, boundingBox=True)[1][1]  # local Y max (Mimea plants stand on y = 0)


def add_wind(mesh, path=None, flip_v=FBX_FLIPS_V, **weather):
    """Add a mimeaFlow deformer to a Mimea mesh (transform or shape) with its wind response (from `path`'s sidecar).
    Returns the deformer node. Weather: set_weather() for all plants."""
    load_plugin()
    shapes = cmds.listRelatives(mesh, shapes=True, fullPath=True, noIntermediate=True) or [mesh]
    w = plant_wind(path)
    local_h = max(_mesh_height(shapes[0]), 1e-6)
    node = cmds.deformer(mesh, type=DEFORMER)[0]
    cmds.connectAttr("time1.outTime", node + ".time", force=True)
    cmds.setAttr(node + ".flipV", bool(flip_v))
    for attr, key in PLANT_ATTRS:
        cmds.setAttr(node + "." + attr, float(w[key]))
    cmds.setAttr(node + ".unitScale", local_h / max(w["height"], 1e-6))
    set_weather(nodes=[node], **weather)
    return node


def _world_dir_to_mesh(node, deg):
    """A world direction (degrees from +X toward +Z, Maya world = Mimea frame) in the deformed mesh's local frame."""
    shape = (cmds.deformer(node, query=True, geometry=True) or [None])[0]
    a = math.radians(deg)
    dx, dz = math.cos(a), math.sin(a)
    if shape:
        xf = cmds.listRelatives(shape, parent=True, fullPath=True)[0]
        m = cmds.xform(xf, query=True, matrix=True, worldSpace=True)  # row-major 4x4: rows = local axes in world
        lx, lz = dx * m[0] + dz * m[2], dx * m[8] + dz * m[10]  # project on the local X and Z axes
        ln = math.hypot(lx, lz) or 1.0
        return lx / ln, lz / ln
    return dx, dz


def set_weather(beaufort=4, direction_deg=0.0, gustiness=0.3, sea="Reef flat", nodes=None, wave_height=None,
                period=None, depth=None, current=None, speed_mps=None, current_direction_deg=None):
    """Weather for every mimeaFlow deformer (or `nodes`): Beaufort force (or speed_mps), the direction the wind flows
    toward (degrees from +X toward +Z, world), gustiness, a sea state or your own waves; the current flows toward
    current_direction_deg (default: with the wind)."""
    h, T, d, c = SEA_STATES[sea]
    h, T, d, c = [x if y is None else y for x, y in ((h, wave_height), (T, period), (d, depth), (c, current))]
    ub, L = wave_at_bed(h, T, d)
    speed = beaufort_speed(beaufort) if speed_mps is None else float(speed_mps)
    for node in nodes if nodes is not None else (cmds.ls(type=DEFORMER) or []):
        fx, fz = _world_dir_to_mesh(node, direction_deg)
        cx, cz = _world_dir_to_mesh(node, direction_deg if current_direction_deg is None else current_direction_deg)
        for attr, val in (("windSpeed", speed), ("gustiness", gustiness), ("flowDirX", fx), ("flowDirZ", fz),
                          ("waterDirX", cx), ("waterDirZ", cz), ("current", c), ("orbital", ub), ("period", T),
                          ("wavelength", L)):
            cmds.setAttr(node + "." + attr, float(val))
    return ub, L


def load_weather(path, nodes=None):
    """Apply a `mimea-weather` v1 file (Jenga Dunia). Its directions are in the Mimea frame (from +x toward +z), which
    is Maya's world frame, so angles carry over unchanged."""
    w = json.load(open(path))
    wind, sea = w.get("wind", {}), w.get("sea", {})
    return set_weather(speed_mps=float(wind.get("speed_mps", beaufort_speed(4))), direction_deg=float(wind.get("toward_deg", 0.0)),
                       gustiness=float(wind.get("gustiness", 0.3)), nodes=nodes, wave_height=sea.get("wave_height_m"),
                       period=sea.get("period_s"), depth=sea.get("depth_m"), current=sea.get("current_mps"),
                       current_direction_deg=sea.get("current_toward_deg"))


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


def _rotation_deg(r):
    """Maya Euler XYZ degrees for a row: yaw (radians, turning +x toward +z = Maya rotateY negative) then the tilt to
    the ground normal when the row has one."""
    import maya.api.OpenMaya as om2
    q = om2.MQuaternion(-r["yaw"], om2.MVector(0, 1, 0))
    if "ny" in r:
        q = q * om2.MVector(0, 1, 0).rotateTo(om2.MVector(r["nx"], r["ny"], r["nz"]).normal())
    e = q.asEulerRotation()
    return [math.degrees(e.x), math.degrees(e.y), math.degrees(e.z)]


BANDS, BAND_M = 16, 2.0


def import_meadow(path, wind=True, exact_threshold=200, **weather):
    """Place a `mimea-instances` file (Jenga Dunia world vegetation, `mimea scatter`) in the scene: each variant
    (<assets_dir>/<v>.fbx) is imported once (LOD0 kept, the rest deleted). Up to `exact_threshold` plants: one
    deformed copy per plant (exact local wind and water). Above: a Maya instancer fed by wind drivers, one per
    variant and band (BANDS bands of BAND_M metres along the flow, local factors averaged per band), so gusts and
    waves roll across while memory stays flat. A `mimea-weather` file beside it (<name>_weather.json or weather.json)
    sets the weather. Returns the group node."""
    load_plugin()
    meta, rows = read_instances(path)
    folder = os.path.join(os.path.dirname(os.path.abspath(path)), meta.get("assets_dir", "."))
    group = cmds.group(empty=True, name=meta["name"] + "_meadow")
    sources = []
    for v in meta["variants"]:
        fbx = os.path.join(folder, v + ".fbx")
        nodes = import_fbx(fbx)
        meshes = [m for m in cmds.ls(nodes, type="transform", long=True) if m.endswith("_LOD0") or "_LOD0" in m.split("|")[-1]]
        lod0 = meshes[0] if meshes else None
        if lod0:
            lod0 = cmds.parent(lod0, world=True)[0]
            roots = [n for n in cmds.ls(nodes, type="transform", long=True) if cmds.objExists(n) and not cmds.listRelatives(n, parent=True)]
            for r in roots:
                if r != lod0 and cmds.objExists(r):
                    cmds.delete(r)
            cmds.setAttr(lod0 + ".visibility", False)
        sources.append((lod0, fbx))
    cast = meta.get("cast_shadows", True) is not False
    weather_file = next((f for f in (os.path.join(os.path.dirname(os.path.abspath(path)), meta["name"] + "_weather.json"),
                                     os.path.join(os.path.dirname(os.path.abspath(path)), "weather.json")) if os.path.exists(f)), None)

    def place(xf, r):
        cmds.xform(xf, worldSpace=True, translation=(r["x"] * 100.0, r["y"] * 100.0, r["z"] * 100.0),
                   rotation=_rotation_deg(r), scale=(r["scale"],) * 3)

    deformers = []
    if len(rows) <= exact_threshold:
        for k, r in enumerate(rows):
            src, fbx = sources[r["variant"]]
            if not src:
                continue
            xf = cmds.duplicate(src, name="%s_%04d" % (meta["name"], k))[0]
            cmds.setAttr(xf + ".visibility", True)
            xf = cmds.parent(xf, group)[0]
            place(xf, r)
            if wind:
                node = add_wind(xf, fbx)
                for attr, key in (("localWind", "wind"), ("localWindDir", "wind_dir"), ("localWater", "water"), ("localWaterDir", "water_dir")):
                    cmds.setAttr(node + "." + attr, float(r[key]))
                deformers.append(node)
            for s in cmds.listRelatives(xf, shapes=True, fullPath=True) or []:
                cmds.setAttr(s + ".castsShadows", cast)
    else:
        a = math.radians(0.0)
        if weather_file:
            a = math.radians(float(json.load(open(weather_file)).get("wind", {}).get("toward_deg", 0.0)))
        elif "direction_deg" in weather:
            a = math.radians(float(weather["direction_deg"]))
        dx, dz = math.cos(a), math.sin(a)
        bands = {}
        for r in rows:
            b = int(math.floor((r["x"] * dx + r["z"] * dz) / BAND_M)) % BANDS
            bands.setdefault((r["variant"], b), []).append(r)
        drivers, points, rot, scl, idx = [], [], [], [], []
        import maya.api.OpenMaya as om2
        for (vi, b), members in sorted(bands.items()):
            src, fbx = sources[vi]
            if not src:
                continue
            drv = cmds.duplicate(src, name="%s_v%d_band%02d" % (meta["name"], vi, b))[0]
            drv = cmds.parent(drv, group)[0]
            pos = (b + 0.5) * BAND_M * 100.0
            cmds.xform(drv, worldSpace=True, translation=(dx * pos, 0.0, dz * pos))  # the band's pivot for the gust phase
            cmds.setAttr(drv + ".visibility", False)
            if wind:
                node = add_wind(drv, fbx)
                for attr, key in (("localWind", "wind"), ("localWindDir", "wind_dir"), ("localWater", "water"), ("localWaterDir", "water_dir")):
                    cmds.setAttr(node + "." + attr, float(sum(r[key] for r in members) / len(members)))
                deformers.append(node)
            for s in cmds.listRelatives(drv, shapes=True, fullPath=True) or []:
                cmds.setAttr(s + ".castsShadows", cast)
            for r in members:
                points.append(om2.MVector(r["x"] * 100.0, r["y"] * 100.0, r["z"] * 100.0))
                rot.append(om2.MVector(*_rotation_deg(r)))
                scl.append(om2.MVector(r["scale"], r["scale"], r["scale"]))
                idx.append(float(len(drivers)))
            drivers.append(drv)
        inst = cmds.createNode("instancer", name=meta["name"] + "_instancer")
        cmds.setAttr(inst + ".rotationAngleUnits", 0)  # degrees
        for k, drv in enumerate(drivers):
            cmds.connectAttr(drv + ".matrix", "%s.inputHierarchy[%d]" % (inst, k), force=True)
        # inputPoints: array attribute data (position, rotation, scale, objectIndex), as MASH and particles feed it.
        # API 1: API 2.0 has no MFnArrayAttrsData.
        import maya.OpenMaya as om1
        sel = om1.MSelectionList()
        sel.add(inst)
        obj = om1.MObject()
        sel.getDependNode(0, obj)
        plug = om1.MFnDependencyNode(obj).findPlug("inputPoints", False)
        fn = om1.MFnArrayAttrsData()
        data = fn.create()
        for name, arr in (("position", points), ("rotation", rot), ("scale", scl)):
            va = fn.vectorArray(name)
            for vct in arr:
                va.append(om1.MVector(vct.x, vct.y, vct.z))
        da = fn.doubleArray("objectIndex")
        for x in idx:
            da.append(x)
        plug.setMObject(data)
        inst = cmds.parent(inst, group)[0] if cmds.listRelatives(inst, parent=True) is None else inst
    if wind:
        if weather_file and not weather:
            load_weather(weather_file, nodes=deformers)
        else:
            set_weather(nodes=deformers, **weather)
    return group


def set_time(seconds=None):
    """Pause the wind at a moment (seconds) or follow Maya's time again (None)."""
    for node in cmds.ls(type=DEFORMER) or []:
        if seconds is None:
            cmds.connectAttr("time1.outTime", node + ".time", force=True)
        else:
            for c in cmds.listConnections(node + ".time", plugs=True, source=True) or []:
                cmds.disconnectAttr(c, node + ".time")
            import maya.api.OpenMaya as om2
            cmds.setAttr(node + ".time", om2.MTime(seconds, om2.MTime.kSeconds).asUnits(om2.MTime.uiUnit()))
