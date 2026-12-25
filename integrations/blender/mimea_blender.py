# Blender add-on: generate a Mimea plant with the CLI and import it with its LODs.
# Install: Edit > Preferences > Add-ons > Install from Disk > this file. Set the mimea binary path.
# Scripting: import mimea_blender; mimea_blender.import_plant("/path/oak.glb", wind=True)  (also .fbx, .usda)
# Wind and water on any Mimea mesh (glTF, FBX or USD imported by hand): mimea_blender.add_wind(obj), or Object >
# Add Mimea Wind; weather for all plants: mimea_blender.set_weather(beaufort=6, sea="Reef flat"). Model: integrations/WIND.md.
bl_info = {
    "name": "Mimea Vegetation",
    "author": "Mimea contributors",
    "version": (0, 1, 0),
    "blender": (4, 2, 0),
    "location": "File > Import > Mimea Plant",
    "category": "Import-Export",
}

import json
import os
import shutil
import subprocess
import tempfile

import bpy
from mathutils import Vector

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))

def texture_root(out_dir, datasets=None):
    """The datasets folder (the add-on preference, else datasets/ next to the source checkout) relative to out_dir,
    so exported files reference textures portably. realpath: macOS temp dirs are /var -> /private/var. Different
    drives on Windows have no relative path: fall back to absolute."""
    ds = os.path.realpath(datasets or os.path.join(ROOT, "datasets"))
    try:
        return os.path.relpath(ds, os.path.realpath(out_dir)).replace("\\", "/") + "/"
    except ValueError:
        return ds.replace("\\", "/") + "/"



def import_plant(path, wind=False):
    """Import a Mimea .glb/.gltf, .fbx or .usd(a/c). LOD1+ are hidden; a glb root keeps mimea_lod_screen_sizes
    (from glTF extras). USD: Blender imports only the selected "lod" variant (LOD0), as one mesh per part."""
    before = set(bpy.data.objects)
    ext = os.path.splitext(path)[1].lower()
    if ext == ".fbx":
        bpy.ops.import_scene.fbx(filepath=path)
    elif ext in (".usd", ".usda", ".usdc", ".usdz"):
        bpy.ops.wm.usd_import(filepath=path)
    else:
        bpy.ops.import_scene.gltf(filepath=path)
    new = [o for o in bpy.data.objects if o not in before]
    roots = [o for o in new if o.parent is None]
    for o in new:
        if "_LOD" in o.name and not o.name.split("_LOD")[-1].startswith("0"):
            o.hide_viewport = o.hide_render = True  # Blender has no LOD system: keep LOD0 visible
        if wind and o.type == "MESH":
            add_wind(o, path)
    apply_materials(new, path)
    return roots[0] if roots else None


def sidecar(path):
    """<name>.mimea.json beside an exported file, or None."""
    base = os.path.splitext(path)[0]
    meta = (base[:-6] if base.endswith("_ascii") else base) + ".mimea.json"
    if not os.path.exists(meta):
        return None
    with open(meta) as f:
        return json.load(f)


def apply_materials(objects, path):
    """What Blender's importers leave out, from the sidecar: light through leaves (Translucent BSDF) or scattered in
    thick flesh (Subsurface), relief from height maps (Displacement, bump by default), and for FBX and USD the
    roughness maps and emission. The nodes stay ordinary and editable. For a glow around emissive parts add a Glare
    node (Bloom) in the compositor."""
    meta = sidecar(path)
    if not meta:
        return
    by_name = {m["name"]: m for m in meta["materials"]}
    folder = os.path.dirname(os.path.abspath(path))
    for mat in {s.material for o in objects if o.type == "MESH" for s in o.material_slots if s.material}:
        name, dot, num = mat.name.rpartition(".")  # Blender appends .001 to names already in the file
        m = by_name.get(name if dot and num.isdigit() else mat.name)
        if m is None or mat.node_tree is None or "mimea_material" in mat:
            continue
        nt = mat.node_tree
        bsdf = next((n for n in nt.nodes if n.type == "BSDF_PRINCIPLED"), None)
        out = next((n for n in nt.nodes if n.type == "OUTPUT_MATERIAL" and n.is_active_output), None)
        if bsdf is None or out is None:
            continue
        mat["mimea_material"] = True
        link, inp = nt.links.new, bsdf.inputs

        def image(key, data):
            f = os.path.normpath(os.path.join(folder, m[key])) if m.get(key) else ""
            if not os.path.exists(f):
                return None
            n = nt.nodes.new("ShaderNodeTexImage")
            n.image = bpy.data.images.load(f, check_existing=True)
            if data:
                n.image.colorspace_settings.name = "Non-Color"
            return n

        if not inp["Roughness"].is_linked:
            t = image("roughness_texture", True)
            if t:
                link(t.outputs["Color"], inp["Roughness"])
        glow = max(m.get("emissive") or [0])
        if glow > 0 and not inp["Emission Color"].is_linked and inp["Emission Strength"].default_value == 0:
            inp["Emission Strength"].default_value = glow
            inp["Emission Color"].default_value = [c / glow for c in m["emissive"]] + [1.0]
            t = image("emissive_texture", False)
            if t:
                link(t.outputs["Color"], inp["Emission Color"])
        t = image("height_texture", True) if m.get("height_m", 0) > 0 else None
        if t:
            d = nt.nodes.new("ShaderNodeDisplacement")
            d.space = "WORLD"  # metres, whatever the mesh's own unit
            d.inputs["Midlevel"].default_value, d.inputs["Scale"].default_value = 0.5, m["height_m"]
            link(t.outputs["Color"], d.inputs["Height"])
            link(d.outputs[0], out.inputs["Displacement"])
        tr = m.get("translucency", 0)
        if tr > 0 and m.get("solid"):
            inp["Subsurface Weight"].default_value = tr
            inp["Subsurface Radius"].default_value = (0.5, 1.0, 0.3)  # green flesh lets green through furthest
            inp["Subsurface Scale"].default_value = 0.02
        elif tr > 0:  # (surface <-> light from behind), then the cut-out
            leaf, mix = nt.nodes.new("ShaderNodeBsdfTranslucent"), nt.nodes.new("ShaderNodeMixShader")
            if inp["Base Color"].is_linked:
                link(inp["Base Color"].links[0].from_socket, leaf.inputs["Color"])
            else:
                leaf.inputs["Color"].default_value = inp["Base Color"].default_value
            if inp["Normal"].is_linked:
                link(inp["Normal"].links[0].from_socket, leaf.inputs["Normal"])
            mix.inputs[0].default_value = tr
            link(bsdf.outputs[0], mix.inputs[1])
            link(leaf.outputs[0], mix.inputs[2])
            top = mix
            if inp["Alpha"].is_linked:
                alpha = inp["Alpha"].links[0]
                cut, clear = nt.nodes.new("ShaderNodeMixShader"), nt.nodes.new("ShaderNodeBsdfTransparent")
                link(alpha.from_socket, cut.inputs[0])
                link(clear.outputs[0], cut.inputs[1])
                link(mix.outputs[0], cut.inputs[2])
                nt.links.remove(alpha)
                inp["Alpha"].default_value = 1.0
                top = cut
            link(top.outputs[0], out.inputs["Surface"])


# --- Wind and water ----------------------------------------------------------------------------------------
# The Mimea flow model (integrations/WIND.md; same maths as integrations/shaders/MimeaFlow.hlsl and Mimea Studio),
# built as a Geometry Nodes group from the formulas below by a small expression layer (_Ex): every arithmetic
# operation on _Ex values adds a Math node, so the graph reads like the shader. Mimea's frame is Y up, metres:
# glTF imports are Z-up (Mimea (x, y, z) = Blender (x, -z, y)), FBX imports keep Y-up mesh data under a rotated
# object ("Y Up"); the glTF importer flips V of every UV map ("glTF UV"); "Unit Scale" = mesh units per metre.
import math

WIND_GROUP = "Mimea Wind"
GROUP_VERSION = 7  # bump when the graph changes: old groups are rebuilt
BEAUFORT_MID = (0.1, 0.9, 2.5, 4.4, 6.7, 9.4, 12.3, 15.5, 19.0, 22.6, 26.5, 30.6, 35.0)  # m/s (src/flow.cpp)
SEA_STATES = {  # wave height m, period s, depth m, current m/s (East African coast, WIND.md)
    "Calm lagoon": (0.1, 3.0, 2.0, 0.05),
    "Reef flat": (0.3, 8.0, 1.5, 0.15),
    "Exposed monsoon coast": (1.0, 8.0, 5.0, 0.1),
    "Tidal channel": (0.2, 4.0, 4.0, 0.4),
}
PLANT_KEYS = ("medium", "height", "sway_hz", "lean_speed", "max_lean", "leaf_size", "flutter_hz", "stem_bend")
PLANT_DEFAULTS = {"medium": 0.0, "height": 10.0, "sway_hz": 0.5, "lean_speed": 30.0, "max_lean": 0.25,
                  "leaf_size": 0.1, "flutter_hz": 6.0, "stem_bend": 1.0}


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


class _Ex:
    """A float node socket (or constant) with arithmetic that adds Math nodes to the tree being built."""
    tree = None

    def __init__(self, v):
        self.v = v

    @classmethod
    def op(cls, op, *args):
        n = cls.tree.nodes.new("ShaderNodeMath")
        n.operation = op
        for k, a in enumerate(args):
            a = a.v if isinstance(a, _Ex) else a
            if isinstance(a, (int, float)):
                n.inputs[k].default_value = float(a)
            else:
                cls.tree.links.new(a, n.inputs[k])
        return _Ex(n.outputs[0])

    def __add__(s, o): return _Ex.op("ADD", s, o)
    def __radd__(s, o): return _Ex.op("ADD", o, s)
    def __sub__(s, o): return _Ex.op("SUBTRACT", s, o)
    def __rsub__(s, o): return _Ex.op("SUBTRACT", o, s)
    def __mul__(s, o): return _Ex.op("MULTIPLY", s, o)
    def __rmul__(s, o): return _Ex.op("MULTIPLY", o, s)
    def __truediv__(s, o): return _Ex.op("DIVIDE", s, o)
    def __rtruediv__(s, o): return _Ex.op("DIVIDE", o, s)
    def __neg__(s): return _Ex.op("MULTIPLY", s, -1.0)


def _f(name, *a): return _Ex.op(name, *a)
def _sin(x): return _f("SINE", x)
def _cos(x): return _f("COSINE", x)
def _max(a, b): return _f("MAXIMUM", a, b)
def _min(a, b): return _f("MINIMUM", a, b)
def _clamp(x, lo, hi): return _min(_max(x, lo), hi)
def _sat(x): return _clamp(x, 0.0, 1.0)
def _pow(a, b): return _f("POWER", a, b)
def _exp(x): return _f("EXPONENT", x)
def _abs(x): return _f("ABSOLUTE", x)
def _fract(x): return _f("FRACT", x)
def _gt(a, b): return _f("GREATER_THAN", a, b)  # 1.0 or 0.0
def _mix(a, b, t): return a + (b - a) * t
def _smoothstep(e0, e1, x):
    t = _sat((x - e0) / (e1 - e0))
    return t * t * (3.0 - 2.0 * t)


# ---- COPY of integrations/shaders/mimea_flow.py (tests/test_flow_copies.py keeps it equal) ----
TAU = 6.2831853


def flow_math(P, p, n, uv1, uv2, pivot, t, M):
    """The flow model on scalars (M = _Ex for the node graph; tests pass a plain-float namespace). p, n: Mimea-frame
    (x, y, z); uv1/uv2: (x, y) as exported; pivot: plant base, metres (x, z), through turn_pivot; P: plant + weather values by name."""
    W, H = P["medium"], M.max(P["height"], 0.01)
    sway, ls, ml = P["sway_hz"], P["lean_speed"], P["max_lean"]
    leaf, ffz, sb = P["leaf_size"], P["flutter_hz"], P["stem_bend"]
    # Local conditions of this plant (MimeaFlowCore::localize): turn both flows, scale wind and water speeds.
    lc_, ls_ = M.cos(P["local_dir"]), M.sin(P["local_dir"])
    awx, awz = lc_ * P["dir_x"] - ls_ * P["dir_z"], ls_ * P["dir_x"] + lc_ * P["dir_z"]
    wc_, ws_ = M.cos(P["local_water_dir"]), M.sin(P["local_water_dir"])
    aqx, aqz = wc_ * P["water_dir_x"] - ws_ * P["water_dir_z"], ws_ * P["water_dir_x"] + wc_ * P["water_dir_z"]
    dx, dz = M.mix(awx, aqx, W), M.mix(awz, aqz, W)
    P = dict(P, wind_speed=P["wind_speed"] * P["local_wind"], current=P["current"] * P["local_water"],
             orbital=P["orbital"] * P["local_water"])

    def lean(u, k):
        return ml * (1.0 - M.exp(-M.pow(M.max(u, 0.0) / M.max(ls, 1e-3), k)))

    px, py, pz = p
    s = (pivot[0] + px) * dx + (pivot[1] + pz) * dz
    rnd = M.fract(pivot[0] * 0.7548776 + pivot[1] * 0.5698403)  # per-plant phase; stable in float32
    # Air: log-profile exposure, gusts and honami travelling at 1.5x the canopy-top wind.
    U = P["wind_speed"] * M.clamp(M.log(M.max(H, 0.02) / 0.01) / 6.9078, 0.15, 1.15)
    G = P["gustiness"]
    c = M.max(1.5 * U, 0.3)
    lam = M.max(6.0 * U, 12.0)
    g = 0.5 + 0.5 * (0.65 * M.sin(TAU * (s - c * t) / lam) + 0.35 * M.sin(TAU * (s - c * t) / (0.37 * lam) + 1.7))
    g = g * g
    Ue = U * (1.0 + G * (2.0 * g - 0.75))
    l0 = lean(U, 2.0)
    oscA = M.sin(TAU * (sway * t - s * sway / c) + 0.6 * rnd)
    thA = lean(Ue, 2.0) + 1.1 * G * l0 * oscA * (0.5 + g) + 0.004 * M.sin(TAU * (0.3 * sway * t + rnd)) * M.clamp(U / 1.5, 0.0, 1.0)
    thA = M.clamp(thA, -ml, 1.15 * ml)
    loadA = M.pow(M.clamp(U / 35.0, 0.0, 1.0), 1.83)
    envA = M.smoothstep(1.0, 2.6, Ue) * (1.0 - 0.8 * M.smoothstep(11.0, 35.0, U))
    # Water: current + linear-wave orbital motion (following the displacement) + monami.
    T, L = M.max(P["period"], 0.5), M.max(P["wavelength"], 1.0)
    ph = TAU * (s / L - t / T)
    reach = M.clamp(P["orbital"] * T / TAU / (0.6 * H), 0.0, 1.0)
    lc = lean(P["current"], 1.33)
    lw = lean(P["orbital"], 1.33) * reach
    mon = M.clamp((P["current"] - 0.1) / 0.2, 0.0, 1.0) * 0.25 * lc * M.sin(TAU * (s / 4.0 - 0.06 * t))
    oscW = -M.cos(ph)
    thW = M.clamp(lc + lw * oscW + mon, -ml, ml)
    loadW = M.clamp(M.abs(thW) / M.max(ml, 1e-3), 0.0, 1.0)
    envW = 0.3 + 0.7 * loadW
    theta, load = M.mix(thA, thW, W), M.mix(loadA, loadW, W)
    osc, env, Ue = M.mix(oscA, oscW, W), M.mix(envA, envW, W), Ue * (1.0 - W)

    # Stem bend: constant-curvature arc downstream, length kept (phi + 1e-5: no division by zero).
    phi = theta * sb + 1e-5
    u, v, y = px * dx + pz * dz, -px * dz + pz * dx, M.max(py, 0.0)
    a = phi * M.min(y / H, 1.0)
    over = M.max(py - H, 0.0)
    X = H / phi * (1.0 - M.cos(a)) + over * M.sin(a)
    Y = H / phi * M.sin(a) + over * M.cos(a)
    along, up, side = X + u * M.cos(a), Y - u * M.sin(a) + M.min(py, 0.0), v
    # Limbs: one phase per limb, ~2x the trunk frequency (water: the wave).
    w, lph = uv1[0], uv1[1] * TAU
    fb = M.mix(sway * 2.0, 1.0 / T, W) * (0.85 + 0.3 * uv1[1])
    ab = H * 0.07 * w * w * (0.02 + load)
    alongA = ab * (0.55 + 0.45 * M.sin(TAU * fb * t + lph))
    upA = ab * 0.35 * M.sin(TAU * fb * 1.37 * t + lph + 1.3)
    sideA = ab * 0.3 * M.sin(TAU * fb * 0.71 * t + lph + 2.1)
    alongW = H * 0.06 * w * w * load * (osc + 0.25 * M.sin(lph))
    sideW = ab * 0.25 * M.sin(TAU * fb * t + lph)
    along, up, side = along + M.mix(alongA, alongW, W), up + upA * (1.0 - W), side + M.mix(sideA, sideW, W)
    # Leaf flutter along the normal, and every leaf/blade arcing downstream from its own base.
    wf, fph = uv2[0], uv2[1] * TAU
    fa = leaf * 0.1 * wf * env
    fl = fa * M.sin(TAU * ffz * t + fph)
    along = along + fa * 0.35 * M.sin(TAU * ffz * 1.31 * t + fph + 0.9)
    rb = M.fract(uv2[1] * 7.13)
    phiAir = (1.0 - sb) * theta + sb * (1.2 * (1.0 - M.exp(-M.pow(M.max(Ue, 0.0) / 14.0, 2.0)))) * (1.0 + 0.25 * osc)
    phiWat = theta * (1.0 + 0.2 * M.gt(sb, 0.5))
    phiL = M.mix(phiAir, phiWat, W) * (0.8 + 0.4 * rb) + 1e-5
    aL = phiL * wf
    Lb = M.min(leaf, 1.2 * H)
    along = along + Lb * (1.0 - M.cos(aL)) / phiL
    up = up + Lb * M.sin(aL) / phiL - Lb * wf
    # Back to x, y, z; never through the ground.
    nx, ny, nz = n
    qx = dx * along - dz * side + nx * fl
    qz = dz * along + dx * side + nz * fl
    qy = M.max(up + ny * fl, M.min(py, 0.0))
    return qx, qy, qz


def turn_pivot(pivot, dw, dl):
    """MimeaFlowCore::turn: a world position (x, z) in the axes of a rotated plant. dw, dl: the flow direction in the
    world and in the plant's frame, unit (x, z); the angle between them is the plant's yaw."""
    c, s = dw[0] * dl[0] + dw[1] * dl[1], dw[0] * dl[1] - dw[1] * dl[0]
    return c * pivot[0] - s * pivot[1], s * pivot[0] + c * pivot[1]


def flow_push(q, p0, pivot3, H, it, M):
    """MimeaFlowCore::push on scalars: interactor it = (x, y, z, radius) in metres (radius 0 = off) pushes the moved
    vertex q aside; p0 = rest position, pivot3 = plant base (x, y, z). Turn the x, z of both with turn_pivot."""
    wx, wz = pivot3[0] + p0[0], pivot3[2] + p0[2]
    dx, dz = wx - it[0], wz - it[2]
    dist = M.sqrt(dx * dx + dz * dz)
    f = M.clamp(1.0 - dist / M.max(it[3], 1e-4), 0.0, 1.0) * M.gt(it[3], 0.0)
    f = f * f * M.clamp(1.0 - M.abs(pivot3[1] - it[1]) / (it[3] + H), 0.0, 1.0)
    a = 0.8 * it[3] * f * M.clamp(p0[1] / M.max(H, 0.01), 0.0, 1.0)
    inv = 1.0 / M.max(dist, 1e-4)
    qx, qy, qz = q[0] + dx * inv * a, q[1], q[2] + dz * inv * a
    low = M.sqrt(M.max(qy * qy - a * a, 0.0225 * qy * qy))
    return qx, M.mix(qy, low, M.gt(qy, 0.0)), qz
# ---- END COPY ----


class _NodeMath:  # flow_math on node sockets
    sin, cos, max, min, pow, exp, abs, fract = (staticmethod(_sin), staticmethod(_cos), staticmethod(_max),
                                                staticmethod(_min), staticmethod(_pow), staticmethod(_exp),
                                                staticmethod(_abs), staticmethod(_fract))
    clamp, mix, smoothstep, gt = staticmethod(_clamp), staticmethod(_mix), staticmethod(_smoothstep), staticmethod(_gt)

    @staticmethod
    def sqrt(x):
        return _f("SQRT", x)

    @staticmethod
    def log(x):
        return _f("LOGARITHM", x, math.e)


INPUTS = (("Wind UV", "NodeSocketString", None), ("Flutter UV", "NodeSocketString", None),
          ("Y Up", "NodeSocketBool", None), ("glTF UV", "NodeSocketBool", None), ("Unit Scale", "NodeSocketFloat", 1.0),
          ("Medium", "NodeSocketFloat", 0.0), ("Height", "NodeSocketFloat", 10.0), ("Sway Hz", "NodeSocketFloat", 0.5),
          ("Lean Speed", "NodeSocketFloat", 30.0), ("Max Lean", "NodeSocketFloat", 0.25),
          ("Leaf Size", "NodeSocketFloat", 0.1), ("Flutter Hz", "NodeSocketFloat", 6.0),
          ("Stem Bend", "NodeSocketFloat", 1.0), ("Flow Dir X", "NodeSocketFloat", 1.0),
          ("Flow Dir Z", "NodeSocketFloat", 0.0), ("Water Dir X", "NodeSocketFloat", 1.0),
          ("Water Dir Z", "NodeSocketFloat", 0.0), ("World Dir X", "NodeSocketFloat", 1.0),
          ("World Dir Z", "NodeSocketFloat", 0.0), ("Local Wind", "NodeSocketFloat", 1.0),
          ("Local Wind Dir", "NodeSocketFloat", 0.0), ("Local Water", "NodeSocketFloat", 1.0),
          ("Local Water Dir", "NodeSocketFloat", 0.0), ("Wind Speed", "NodeSocketFloat", beaufort_speed(4)),
          ("Gustiness", "NodeSocketFloat", 0.3), ("Current", "NodeSocketFloat", 0.15),
          ("Orbital", "NodeSocketFloat", 0.37), ("Period", "NodeSocketFloat", 8.0), ("Wavelength", "NodeSocketFloat", 30.0),
          *[x for k in range(1, 5) for x in ((f"Interactor {k}", "NodeSocketObject", None), (f"Radius {k}", "NodeSocketFloat", 0.0))])


def _wind_group():
    ng = bpy.data.node_groups.get(WIND_GROUP)
    if ng and ng.get("mimea_version") == GROUP_VERSION:
        return ng
    if ng:  # an older Mimea Wind graph: rebuild in place so existing modifiers pick it up
        ng.nodes.clear()
        ng.interface.clear()
    else:
        ng = bpy.data.node_groups.new(WIND_GROUP, "GeometryNodeTree")
    ng["mimea_version"] = GROUP_VERSION
    io = ng.interface
    io.new_socket("Geometry", in_out="INPUT", socket_type="NodeSocketGeometry")
    io.new_socket("Geometry", in_out="OUTPUT", socket_type="NodeSocketGeometry")
    for name, kind, default in INPUTS:
        sk = io.new_socket(name, in_out="INPUT", socket_type=kind)
        if default is not None:
            sk.default_value = default
    _Ex.tree = ng
    N, link = ng.nodes.new, ng.links.new
    gi, go = N("NodeGroupInput"), N("NodeGroupOutput")
    I = lambda k: _Ex(gi.outputs[k])  # noqa: E731

    def sep(vec):
        n = N("ShaderNodeSeparateXYZ")
        link(vec, n.inputs[0])
        return [_Ex(n.outputs[k]) for k in range(3)]

    def named(name_key):
        n = N("GeometryNodeInputNamedAttribute")
        n.data_type = "FLOAT_VECTOR"
        link(gi.outputs[name_key], n.inputs["Name"])
        return sep(n.outputs["Attribute"])

    yup, gltf, k = I("Y Up"), I("glTF UV"), _max(I("Unit Scale"), 1e-6)

    def to_mimea(x, y, z):  # Y-up mesh: as is; Z-up (glTF): Mimea (x, y, z) = (x, z, -y)
        return x, _mix(z, y, yup), _mix(-y, z, yup)

    bx, by, bz = sep(N("GeometryNodeInputPosition").outputs[0])
    p = [c / k for c in to_mimea(bx, by, bz)]
    nx_, ny_, nz_ = sep(N("GeometryNodeInputNormal").outputs[0])
    n = to_mimea(nx_, ny_, nz_)
    w1, w2 = named("Wind UV"), named("Flutter UV")
    uv1 = (w1[0], _mix(w1[1], 1.0 - w1[1], gltf))  # undo the glTF importer's V flip
    uv2 = (w2[0], _mix(w2[1], 1.0 - w2[1], gltf))
    info = N("GeometryNodeObjectInfo")
    link(N("GeometryNodeSelfObject").outputs[0], info.inputs["Object"])
    ox, oy, oz = sep(info.outputs["Location"])
    # Mimea world (x, z) = Blender (x, -y), the glTF convention; turned into the plant's own axes (rotated plants)
    dw, dl = (I("World Dir X"), I("World Dir Z")), (I("Flow Dir X"), I("Flow Dir Z"))
    pivot = turn_pivot((ox, -oy), dw, dl)
    t = _Ex(N("GeometryNodeInputSceneTime").outputs["Seconds"])
    P = {key: I(label) for key, label in (("medium", "Medium"), ("height", "Height"), ("sway_hz", "Sway Hz"),
         ("lean_speed", "Lean Speed"), ("max_lean", "Max Lean"), ("leaf_size", "Leaf Size"), ("flutter_hz", "Flutter Hz"),
         ("stem_bend", "Stem Bend"), ("dir_x", "Flow Dir X"), ("dir_z", "Flow Dir Z"), ("wind_speed", "Wind Speed"),
         ("gustiness", "Gustiness"), ("current", "Current"), ("orbital", "Orbital"), ("period", "Period"),
         ("wavelength", "Wavelength"), ("water_dir_x", "Water Dir X"), ("water_dir_z", "Water Dir Z"),
         ("local_wind", "Local Wind"), ("local_dir", "Local Wind Dir"), ("local_water", "Local Water"),
         ("local_water_dir", "Local Water Dir"))}
    qx, qy, qz = flow_math(P, p, n, uv1, uv2, pivot, t, _NodeMath)
    pivot3 = (pivot[0], oz, pivot[1])
    for j in range(1, 5):  # interactors: objects push plants aside (footsteps, vehicles)
        inf = N("GeometryNodeObjectInfo")
        link(gi.outputs[f"Interactor {j}"], inf.inputs["Object"])
        ix, iy, iz = sep(inf.outputs["Location"])
        jx, jz = turn_pivot((ix, -iy), dw, dl)
        qx, qy, qz = flow_push((qx, qy, qz), p, pivot3, P["height"], (jx, iz, jz, I(f"Radius {j}")), _NodeMath)
    qx, qy, qz = qx * k, qy * k, qz * k
    out = N("ShaderNodeCombineXYZ")  # back to the mesh frame: Y-up as is; Z-up (x, -z, y)
    for idx, val in enumerate((qx, _mix(-qz, qy, yup), _mix(qy, qz, yup))):
        link(val.v, out.inputs[idx])
    setp = N("GeometryNodeSetPosition")
    link(gi.outputs["Geometry"], setp.inputs["Geometry"])
    link(out.outputs[0], setp.inputs["Position"])
    link(setp.outputs[0], go.inputs[0])
    _Ex.tree = None
    return ng


def plant_wind(obj, path=None):
    """The plant's wind response: <name>.mimea.json next to `path`, else glTF extras / FBX properties on the object
    or its parents, else defaults (a 10 m tree)."""
    meta = sidecar(path) if path else None
    if meta:
        w = meta["wind"]
        return {k: (1.0 if w[k] == "water" else 0.0) if k == "medium" else float(w.get(k, PLANT_DEFAULTS[k]))
                for k in PLANT_KEYS}
    o = obj
    while o is not None:
        if "mimea_wind" in o:  # glTF extras on the root node
            w = o["mimea_wind"]
            return {k: (1.0 if w.get(k) == "water" else 0.0) if k == "medium" else float(w.get(k, PLANT_DEFAULTS[k]))
                    for k in PLANT_KEYS}
        if "mimea_height" in o:  # FBX user properties
            return {k: float(o.get("mimea_" + k, PLANT_DEFAULTS[k])) for k in PLANT_KEYS}
        o = o.parent
    return dict(PLANT_DEFAULTS)


def add_wind(obj, path=None, beaufort=4, direction_deg=0.0, gustiness=0.3, sea="Reef flat"):
    """Add the Mimea Wind Geometry Nodes modifier to a mesh with Mimea's wind UV maps. Returns the modifier, or
    None without them. Weather: set_weather() for all plants."""
    uvs = obj.data.uv_layers
    wind = "mimea_wind" if "mimea_wind" in uvs else (uvs[1].name if len(uvs) > 1 else None)  # glTF: 2nd/3rd UV map
    flutter = "mimea_flutter" if "mimea_flutter" in uvs else (uvs[2].name if len(uvs) > 2 else None)
    if wind is None:
        return None
    up = obj.matrix_world.to_3x3().inverted() @ Vector((0, 0, 1))  # world up in mesh space
    y_up = abs(up.y) > abs(up.z)
    P = plant_wind(obj, path)
    root = obj
    while root.parent:
        root = root.parent
    # The whole plant's height, not this mesh's: USD imports have one mesh per part (a trunk is shorter than the plant).
    local_h = max(c[1 if y_up else 2] for o in (root, *root.children_recursive) if o.type == "MESH" for c in o.bound_box)
    mod = obj.modifiers.get(WIND_GROUP) or obj.modifiers.new(WIND_GROUP, "NODES")
    mod.node_group = _wind_group()
    for k, v in (("Wind UV", wind), ("Flutter UV", flutter or ""), ("Y Up", y_up), ("glTF UV", wind != "mimea_wind"),
                 ("Unit Scale", float(local_h / P["height"]) if P["height"] > 0 and local_h > 0 else 1.0),
                 ("Medium", P["medium"]), ("Height", P["height"]), ("Sway Hz", P["sway_hz"]), ("Lean Speed", P["lean_speed"]),
                 ("Max Lean", P["max_lean"]), ("Leaf Size", P["leaf_size"]), ("Flutter Hz", P["flutter_hz"]),
                 ("Stem Bend", P["stem_bend"])):
        wind_input(mod, k, v)
    set_weather(beaufort, direction_deg, gustiness, sea, objects=[obj])
    obj.update_tag()
    return mod


def set_weather(beaufort=4, direction_deg=0.0, gustiness=0.3, sea="Reef flat", objects=None,
                wave_height=None, period=None, depth=None, current=None, speed_mps=None, current_direction_deg=None):
    """Weather for every Mimea Wind modifier (or `objects`): Beaufort force 0..12 (or speed_mps), the direction the
    wind flows toward (degrees from +X toward +Y, world), gustiness, and a sea state (or your own waves) for sea
    plants; the current flows toward current_direction_deg (default: with the wind)."""
    h, T, d, c = SEA_STATES[sea]
    h, T, d, c = [x if y is None else y for x, y in ((h, wave_height), (T, period), (d, depth), (c, current))]
    ub, L = wave_at_bed(h, T, d)
    a = math.radians(direction_deg)
    world = Vector((math.cos(a), math.sin(a), 0.0))
    ca = math.radians(direction_deg if current_direction_deg is None else current_direction_deg)
    world_c = Vector((math.cos(ca), math.sin(ca), 0.0))
    speed = beaufort_speed(beaufort) if speed_mps is None else float(speed_mps)
    for o in objects or bpy.data.objects:
        mod = o.modifiers.get(WIND_GROUP) if o.type == "MESH" else None
        if mod is None or mod.node_group is None:
            continue
        def mesh_dir(w):  # a world direction in the mesh's Mimea frame (x, z), normalised
            loc = o.matrix_world.to_3x3().inverted() @ w
            fx, fz = (loc.x, loc.z) if wind_input(mod, "Y Up") else (loc.x, -loc.y)
            ln = math.hypot(fx, fz) or 1.0
            return fx / ln, fz / ln
        (fx, fz), (cx, cz) = mesh_dir(world), mesh_dir(world_c)
        for k, v in (("Flow Dir X", fx), ("Flow Dir Z", fz), ("Water Dir X", cx), ("Water Dir Z", cz),
                     ("World Dir X", world.x), ("World Dir Z", -world.y), ("Wind Speed", speed),
                     ("Gustiness", float(gustiness)), ("Current", float(c)), ("Orbital", ub), ("Period", float(T)),
                     ("Wavelength", L)):
            wind_input(mod, k, float(v))
        o.update_tag()
    return ub, L


def set_interactors(objects_and_radii, objects=None):
    """Up to 4 (object, radius in metres) pairs that push plants aside, for every Mimea Wind modifier (or
    `objects`). The objects are followed live (animate them: a character, a ball, a boat)."""
    pairs = list(objects_and_radii)[:4]
    for o in objects or bpy.data.objects:
        mod = o.modifiers.get(WIND_GROUP) if o.type == "MESH" else None
        if mod is None or mod.node_group is None:
            continue
        for k in range(4):
            ob, r = pairs[k] if k < len(pairs) else (None, 0.0)
            wind_input(mod, f"Interactor {k + 1}", ob)
            wind_input(mod, f"Radius {k + 1}", float(r))
        o.update_tag()


def wind_input(mod, name, value=None):
    """Get (value None) or set a Mimea Wind modifier input by name. Blender 5 moved them to mod.properties."""
    ident = mod.node_group.interface.items_tree[name].identifier
    props = getattr(mod, "properties", None)
    if props is not None:
        sock = getattr(props.inputs, ident)
        if value is not None:
            sock.value = value
        return sock.value
    if value is not None:  # Blender 4.x: ID properties on the modifier
        mod[ident] = value
    return mod[ident]


def read_instances(path, ext=".glb"):
    """A `mimea-instances` v1 file (Jenga Dunia, `mimea scatter`) or a legacy meadow file ([variant, x, z, yaw,
    scale] rows) as (meta, rows): every row a dict with variant, x, y, z, yaw, scale, wind, wind_dir, water and,
    when present, the ground normal nx, ny, nz (Mimea frame: Y up, metres; yaw radians)."""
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


def load_weather(path, objects=None):
    """Apply a `mimea-weather` v1 file (Jenga Dunia's world weather; directions in the Mimea frame, degrees from +x
    toward +z, converted here to Blender's from +X toward +Y = -angle)."""
    with open(path) as f:
        w = json.load(f)
    wind, sea = w.get("wind", {}), w.get("sea", {})
    toward = float(wind.get("toward_deg", 0.0))
    return set_weather(speed_mps=float(wind.get("speed_mps", beaufort_speed(4))), direction_deg=-toward,
                       gustiness=float(wind.get("gustiness", 0.3)), objects=objects,
                       wave_height=sea.get("wave_height_m"), period=sea.get("period_s"), depth=sea.get("depth_m"),
                       current=sea.get("current_mps"),
                       current_direction_deg=-float(sea["current_toward_deg"]) if "current_toward_deg" in sea else None)


INSTANCE_GROUP = "Mimea Instances"
# Instanced meadows: plants in the same 8 m band along the flow (repeating every 4 bands) and turned the same way within
# 30 degrees share one wind-driven source. The turn matters: an instance's own rotation also turns its lean.
BANDS, BAND_M, YAWS = 4, 8.0, 6


def _instances_group():
    """Geometry Nodes: instance the Instance object (evaluated, with its wind) on this mesh's points, rotated by the
    point attribute mimea_rot (Euler) and scaled by mimea_scale."""
    ng = bpy.data.node_groups.get(INSTANCE_GROUP)
    if ng:
        return ng
    ng = bpy.data.node_groups.new(INSTANCE_GROUP, "GeometryNodeTree")
    io = ng.interface
    io.new_socket("Geometry", in_out="INPUT", socket_type="NodeSocketGeometry")
    io.new_socket("Geometry", in_out="OUTPUT", socket_type="NodeSocketGeometry")
    io.new_socket("Instance", in_out="INPUT", socket_type="NodeSocketObject")
    N, link = ng.nodes.new, ng.links.new
    gi, go = N("NodeGroupInput"), N("NodeGroupOutput")
    info = N("GeometryNodeObjectInfo")
    info.transform_space = "ORIGINAL"  # the source's place and turn feed its wind only, not the instances
    info.inputs["As Instance"].default_value = True
    link(gi.outputs["Instance"], info.inputs["Object"])
    rot = N("GeometryNodeInputNamedAttribute")
    rot.data_type = "FLOAT_VECTOR"
    rot.inputs["Name"].default_value = "mimea_rot"
    scl = N("GeometryNodeInputNamedAttribute")
    scl.data_type = "FLOAT"
    scl.inputs["Name"].default_value = "mimea_scale"
    inst = N("GeometryNodeInstanceOnPoints")
    link(gi.outputs["Geometry"], inst.inputs["Points"])
    link(info.outputs["Geometry"], inst.inputs["Instance"])
    if "Rotation" in inst.inputs:
        try:
            link(rot.outputs["Attribute"], inst.inputs["Rotation"])
        except RuntimeError:  # rotation sockets that refuse vectors: convert Euler to rotation
            e = N("FunctionNodeEulerToRotation")
            link(rot.outputs["Attribute"], e.inputs[0])
            link(e.outputs[0], inst.inputs["Rotation"])
    link(scl.outputs["Attribute"], inst.inputs["Scale"])
    link(inst.outputs["Instances"], go.inputs[0])
    return ng


def _instanced_meadow(coll, meta, rows, sources, wind):
    """Large meadows: one wind-driven source per variant, band and turn (see BANDS), standing at the band's position with
    the group's yaw, so gusts roll across and every plant leans downwind; every plant is an instance of its source on
    a points mesh (shared geometry: memory stays flat). Local wind/water factors are averaged per group.
    ponytail: per-plant exact wind needs realised meshes; above ~10^5 plants use the engines' GPU path."""
    from mathutils import Matrix
    axis = []  # per variant: the direction its motion travels (the wind; the current for sea plants)
    for src in sources:
        mod = src[0].modifiers.get(WIND_GROUP) if src else None
        k = "Water" if mod is not None and wind_input(mod, "Medium") > 0.5 else "Flow"
        axis.append(Vector((wind_input(mod, k + " Dir X"), wind_input(mod, k + " Dir Z"))) if mod is not None else Vector((1.0, 0.0)))
    groups, turn = {}, 2 * math.pi / YAWS
    for r in rows:
        d = axis[r["variant"]]
        band = int(math.floor((r["x"] * d.x + r["z"] * d.y) / BAND_M)) % BANDS
        groups.setdefault((r["variant"], band, round(r["yaw"] / turn) % YAWS), []).append(r)
    for (vi, band, yaw), members in sorted(groups.items()):
        for src in sources[vi]:
            drv = src.copy()  # the group's driver: same mesh, own wind modifier, pivot at the band
            drv.parent = None
            drv.name = f"{meta['name']}_v{vi}_band{band:02d}_{yaw}_{src.name}"
            pos, d = (band + 0.5) * BAND_M, axis[vi]
            drv.matrix_world = Matrix.Translation((d.x * pos, -d.y * pos, 0.0)) @ Matrix.Rotation(-yaw * turn, 4, "Z")
            drv.hide_viewport = drv.hide_render = True
            coll.objects.link(drv)
            m = drv.modifiers.get(WIND_GROUP)
            if m is not None:
                for key, col in (("Local Wind", "wind"), ("Local Wind Dir", "wind_dir"), ("Local Water", "water"),
                                 ("Local Water Dir", "water_dir")):
                    wind_input(m, key, float(sum(r.get(col, 0.0) for r in members) / len(members)))
            pts = bpy.data.meshes.new(drv.name + "_points")
            pts.from_pydata([(r["x"], -r["z"], r["y"]) for r in members], [], [])
            rot = pts.attributes.new("mimea_rot", "FLOAT_VECTOR", "POINT")
            scl = pts.attributes.new("mimea_scale", "FLOAT", "POINT")
            for k, r in enumerate(members):
                q = Matrix.Rotation(-r["yaw"], 4, "Z")
                if "ny" in r:
                    up = Vector((r["nx"], -r["nz"], r["ny"])).normalized()
                    q = Vector((0, 0, 1)).rotation_difference(up).to_matrix().to_4x4() @ q
                rot.data[k].vector = q.to_euler()
                scl.data[k].value = r["scale"]
            holder = bpy.data.objects.new(drv.name + "_instances", pts)
            coll.objects.link(holder)
            gm = holder.modifiers.new(INSTANCE_GROUP, "NODES")
            gm.node_group = _instances_group()
            ident = gm.node_group.interface.items_tree["Instance"].identifier
            props = getattr(gm, "properties", None)
            if props is not None:
                getattr(props.inputs, ident).value = drv
            else:
                gm[ident] = drv
            holder.update_tag()


def import_meadow(path, wind=True, instance_threshold=1500, **weather):
    """Place a `mimea scatter` / Jenga Dunia instances file: each variant's .glb is imported once, then every instance
    is a linked duplicate of its LOD0 mesh (shared mesh data, own wind modifier: gusts and waves roll across the
    meadow) at its terrain height, tilted to the ground normal when the file has one, with its local wind and water
    factors. A `mimea-weather` file beside it (<name>_weather.json or weather.json) sets the weather. Returns the
    new collection."""
    meta, rows = read_instances(path)
    folder = os.path.join(os.path.dirname(os.path.abspath(path)), meta.get("assets_dir", "."))
    instanced = len(rows) > instance_threshold
    source = os.path.realpath(path)
    # Importing the same file again replaces the earlier meadow (not by name: two terrains may both have a "plants").
    for old in [c for c in bpy.data.collections if c.get("mimea_meadow") == source]:
        for o in list(old.all_objects):
            bpy.data.objects.remove(o)
        for c in list(old.children):
            bpy.data.collections.remove(c)
        bpy.data.collections.remove(old)
    coll = bpy.data.collections.new(meta["name"] + "_meadow")
    coll["mimea_meadow"] = source
    bpy.context.scene.collection.children.link(coll)
    hidden = bpy.data.collections.new(meta["name"] + "_sources")  # the imported plants, kept as hidden sources
    coll.children.link(hidden)
    sources = []
    used = {r["variant"] for r in rows}
    for vi, v in enumerate(meta["variants"]):
        root = import_plant(os.path.join(folder, v + ".glb"), wind=wind) if vi in used else None
        parts = [root, *root.children_recursive] if root else []
        for o in parts:
            o.hide_viewport = o.hide_render = True
            for c in list(o.users_collection):
                c.objects.unlink(o)
            hidden.objects.link(o)
        sources.append([o for o in parts if o.type == "MESH" and "_LOD0" in o.name])
        if vi in used and not sources[-1]:
            raise RuntimeError(f"{v}.glb has no LOD0 mesh")
    from mathutils import Matrix
    base = os.path.dirname(os.path.abspath(path))
    wfile = next((f for f in (os.path.join(base, meta["name"] + "_weather.json"), os.path.join(base, "weather.json"))
                  if os.path.exists(f)), None)

    def apply_weather(objects):
        if wfile and not weather:
            load_weather(wfile, objects=objects)
        else:
            set_weather(objects=objects, **weather)
    if wind and instanced:  # weather first: the bands follow the flow direction
        apply_weather([o for s in sources for o in s])
    for k, r in enumerate([] if instanced else rows):
        m = Matrix.Translation((r["x"], -r["z"], r["y"]))  # Mimea x, y, z -> Blender x, -z, y
        if "ny" in r:  # tilt the plant's up axis to the ground normal
            up = Vector((r["nx"], -r["nz"], r["ny"])).normalized()
            m = m @ Vector((0, 0, 1)).rotation_difference(up).to_matrix().to_4x4()
        m = m @ Matrix.Rotation(-r["yaw"], 4, "Z") @ Matrix.Scale(r["scale"], 4)
        for src in sources[r["variant"]]:
            o = src.copy()  # linked duplicate: same mesh data, copied modifiers
            o.parent = None
            o.matrix_world = m
            o.hide_viewport = o.hide_render = False
            o.name = f"{meta['name']}_{k:04d}"
            coll.objects.link(o)
            mod = o.modifiers.get(WIND_GROUP)
            if mod is not None:
                wind_input(mod, "Local Wind", float(r["wind"]))
                wind_input(mod, "Local Wind Dir", float(r["wind_dir"]))
                wind_input(mod, "Local Water", float(r["water"]))
                wind_input(mod, "Local Water Dir", float(r.get("water_dir", 0.0)))
    if instanced:
        _instanced_meadow(coll, meta, rows, sources, wind)
    if wind:
        apply_weather(list(coll.objects))
    return coll


def generate(mimea_bin, preset, out_dir, seed=-1, lods=4, wind=False, datasets=None):
    root = texture_root(out_dir, datasets)
    cmd = [mimea_bin, preset, "-o", out_dir, "-f", "glb", "-l", str(lods), "-t", root, "--json"]
    if seed >= 0:
        cmd += ["-s", str(seed)]
    res = subprocess.run(cmd, capture_output=True, text=True, check=False)
    if res.returncode != 0:
        raise RuntimeError(res.stderr.strip() or "mimea failed")
    report = json.loads(res.stdout)
    glb = next(f for f in report["files"] if f.endswith(".glb"))  # files also lists the impostor PNG
    return import_plant(glb, wind), report


class MimeaPrefs(bpy.types.AddonPreferences):
    bl_idname = __name__
    mimea_bin: bpy.props.StringProperty(name="mimea executable", subtype="FILE_PATH",
                                        default=os.path.join(ROOT, "build", "mimea"))
    datasets_dir: bpy.props.StringProperty(name="Datasets folder", subtype="DIR_PATH",
                                           description="Mimea's datasets (textures); e.g. ~/Documents/Mimea/datasets",
                                           default=os.path.join(ROOT, "datasets"))

    def draw(self, context):
        self.layout.prop(self, "mimea_bin")
        self.layout.prop(self, "datasets_dir")


class MIMEA_OT_generate(bpy.types.Operator):
    bl_idname = "mimea.generate"
    bl_label = "Mimea Plant"
    bl_options = {"REGISTER", "UNDO"}
    filepath: bpy.props.StringProperty(subtype="FILE_PATH")
    filter_glob: bpy.props.StringProperty(default="*.species", options={"HIDDEN"})
    seed: bpy.props.IntProperty(name="Seed (-1 = preset)", default=-1, min=-1)
    lods: bpy.props.IntProperty(name="LODs", default=4, min=1, max=4)
    wind: bpy.props.BoolProperty(name="Add wind", default=True, description="Geometry Nodes wind and water motion")

    def execute(self, context):
        prefs = context.preferences.addons[__name__].preferences
        out = tempfile.mkdtemp(prefix="mimea_")
        try:
            _, report = generate(bpy.path.abspath(prefs.mimea_bin), self.filepath, out, self.seed, self.lods,
                                 self.wind, bpy.path.abspath(prefs.datasets_dir) or None)
            for img in bpy.data.images:  # the plant's own maps are in the temp folder: keep them in the .blend
                if img.source == "FILE" and os.path.realpath(bpy.path.abspath(img.filepath)).startswith(os.path.realpath(out)):
                    img.pack()
        except Exception as e:  # report to the user, never fail silently
            self.report({"ERROR"}, str(e))
            return {"CANCELLED"}
        finally:
            shutil.rmtree(out, ignore_errors=True)
        self.report({"INFO"}, f"{report['name']}: {report['lods'][0]['triangles']} tris LOD0, {report['generate_ms']:.1f} ms")
        return {"FINISHED"}

    def invoke(self, context, event):
        self.filepath = os.path.join(ROOT, "presets", "")
        context.window_manager.fileselect_add(self)
        return {"RUNNING_MODAL"}


class MIMEA_OT_add_wind(bpy.types.Operator):
    """Add Mimea wind and water motion (Geometry Nodes) to the selected meshes that carry Mimea's wind UV maps"""
    bl_idname = "mimea.add_wind"
    bl_label = "Add Mimea Wind"
    bl_options = {"REGISTER", "UNDO"}

    def execute(self, context):
        n = sum(add_wind(o) is not None for o in context.selected_objects if o.type == "MESH")
        self.report({"INFO"} if n else {"WARNING"}, f"wind added to {n} mesh(es)")
        return {"FINISHED"}


def menu(self, context):
    self.layout.operator(MIMEA_OT_generate.bl_idname, text="Mimea Plant (.species)")


def object_menu(self, context):
    self.layout.operator(MIMEA_OT_add_wind.bl_idname)


def register():
    bpy.utils.register_class(MimeaPrefs)
    bpy.utils.register_class(MIMEA_OT_generate)
    bpy.utils.register_class(MIMEA_OT_add_wind)
    bpy.types.TOPBAR_MT_file_import.append(menu)
    bpy.types.VIEW3D_MT_object.append(object_menu)


def unregister():
    bpy.types.VIEW3D_MT_object.remove(object_menu)
    bpy.types.TOPBAR_MT_file_import.remove(menu)
    bpy.utils.unregister_class(MIMEA_OT_add_wind)
    bpy.utils.unregister_class(MIMEA_OT_generate)
    bpy.utils.unregister_class(MimeaPrefs)
