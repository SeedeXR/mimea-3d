"""Photo-based bark material in Blender, built the way a 3D artist would, then baked to seamless maps.

    blender -b --factory-startup -P scripts/blender_bark_material.py -- <set_dir> <name> <out_dir>
            [--repeat 2] [--size 2048] [--lichen 0.12] [--blend out.blend]

Input: a seamless photo set <set_dir>/<name>_Color.jpg, _NormalGL.png, _Roughness.jpg (scripts/bark_from_photo.py).
The photo supplies all the real detail; the node graph removes what gives a photo tile away:
  1. Texture bombing (anti-tiling): a Voronoi pattern; every cell samples the photo with its own random offset
     and a small rotation (grain stays near vertical). A second Voronoi layer, offset, covers the cell borders;
     the two layers are blended with a height blend (the higher bark wins), so joins follow cracks, not lines.
  2. Macro variation: low-frequency noise shifts value and warmth across the bark.
  3. Crevice darkening from the photo's height (luminance).
  4. Lichen: noise blotches only on raised bark (height mask), pale grey-green, rougher, slightly raised.
Every noise and Voronoi lookup is 4D on a torus (u and v each mapped to a circle), so the baked result tiles
seamlessly. Bakes albedo, tangent-space normal and roughness of the UV square (repeat x repeat photo tiles) to
<out_dir>/<name>_bombed_Color.jpg / _NormalGL.jpg / _Roughness.jpg; --blend also saves the material.
"""
import math
import os
import sys

import bpy

argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
if len(argv) < 3:
    sys.exit(__doc__)
SET_DIR, NAME, OUT = argv[0], argv[1], argv[2]
opt = {argv[i][2:]: argv[i + 1] for i in range(3, len(argv) - 1, 2)}
REPEAT, SIZE, LICHEN = float(opt.get("repeat", 2)), int(opt.get("size", 2048)), float(opt.get("lichen", 0.12))

bpy.ops.wm.read_factory_settings(use_empty=True)
mat = bpy.data.materials.new(f"Mimea bark {NAME}")
mat.use_nodes = True
nt = mat.node_tree
N, L = nt.nodes, nt.links
N.clear()
X = [0]


def node(kind, **props):
    n = N.new(kind)
    n.location = (X[0], 0)
    X[0] += 180
    for k, v in props.items():
        setattr(n, k, v)
    return n


def link(a, out, b, inp):
    L.new(a.outputs[out], b.inputs[inp])


def math_node(op, a=None, b=None, va=None, vb=None):
    m = node("ShaderNodeMath", operation=op)
    if a is not None:
        L.new(a, m.inputs[0])
    elif va is not None:
        m.inputs[0].default_value = va
    if b is not None:
        L.new(b, m.inputs[1])
    elif vb is not None:
        m.inputs[1].default_value = vb
    return m.outputs[0]


def img(path, colour):
    n = node("ShaderNodeTexImage", extension="REPEAT", interpolation="Cubic")
    n.image = bpy.data.images.load(path)
    n.image.colorspace_settings.name = "sRGB" if colour else "Non-Color"
    return n


# --- UV and torus coordinates (periodic 4D lookups) ---------------------------------------------------------
tc = node("ShaderNodeTexCoord")
sep = node("ShaderNodeSeparateXYZ")
link(tc, "UV", sep, 0)
u, v = sep.outputs[0], sep.outputs[1]


def torus(nu, nv, shift=0.0):
    """Vector + W on a torus: nu features around u, nv along v at Voronoi/Noise scale 1."""
    ru, rv = nu / (2 * math.pi), nv / (2 * math.pi)
    au, av = math_node("MULTIPLY", u, vb=2 * math.pi), math_node("MULTIPLY", v, vb=2 * math.pi)
    cu = math_node("MULTIPLY", math_node("COSINE", au), vb=ru)
    su = math_node("MULTIPLY", math_node("SINE", au), vb=ru)
    cv = math_node("MULTIPLY", math_node("COSINE", av), vb=rv)
    sv = math_node("ADD", math_node("MULTIPLY", math_node("SINE", av), vb=rv), vb=shift)
    comb = node("ShaderNodeCombineXYZ")
    L.new(cu, comb.inputs[0]), L.new(su, comb.inputs[1]), L.new(cv, comb.inputs[2])
    vec = node("ShaderNodeVectorMath", operation="ADD")
    link(comb, 0, vec, 0)
    vec.inputs[1].default_value = (shift, shift * 0.7, shift * 0.3)
    return vec.outputs[0], sv


col_path, nrm_path, rgh_path = (os.path.join(SET_DIR, f"{NAME}_{s}") for s in ("Color.jpg", "NormalGL.png", "Roughness.jpg"))
uv_scaled = node("ShaderNodeVectorMath", operation="SCALE")
link(tc, "UV", uv_scaled, 0)
uv_scaled.inputs["Scale"].default_value = REPEAT


def bombed_layer(shift):
    """Photo sampled with a per-Voronoi-cell random offset and small rotation. Returns colour, normal colour,
    roughness, height and the cell's distance to its edge."""
    vec, w = torus(4, 3, shift)  # ~4 cells around, 3 along the UV square: cells taller than wide
    vor = node("ShaderNodeTexVoronoi", voronoi_dimensions="4D", feature="F1")
    vor.inputs["Scale"].default_value = 1.0
    L.new(vec, vor.inputs["Vector"]), L.new(w, vor.inputs["W"])
    edge = node("ShaderNodeTexVoronoi", voronoi_dimensions="4D", feature="DISTANCE_TO_EDGE")
    edge.inputs["Scale"].default_value = 1.0
    L.new(vec, edge.inputs["Vector"]), L.new(w, edge.inputs["W"])
    rnd = node("ShaderNodeSeparateColor")
    link(vor, "Color", rnd, 0)
    rot = node("ShaderNodeVectorRotate", rotation_type="Z_AXIS")
    link(uv_scaled, 0, rot, "Vector")
    L.new(math_node("MULTIPLY", math_node("SUBTRACT", rnd.outputs[1], vb=0.5), vb=math.radians(20)), rot.inputs["Angle"])
    off = node("ShaderNodeVectorMath", operation="ADD")
    link(rot, 0, off, 0)
    link(vor, "Color", off, 1)  # random offset in [0,1) per cell: any offset works, the photo tile is seamless
    layer = {}
    for key, path, colour in (("col", col_path, True), ("nrm", nrm_path, False), ("rgh", rgh_path, False)):
        t = img(path, colour)
        link(off, 0, t, "Vector")
        layer[key] = t.outputs["Color"]
    bw = node("ShaderNodeRGBToBW")
    L.new(layer["col"], bw.inputs[0])
    layer["h"] = bw.outputs[0]
    layer["edge"] = edge.outputs["Distance"]
    return layer


A, B = bombed_layer(0.0), bombed_layer(3.7)
# Height blend: inside A's cells A wins; near A's borders B takes over, the higher bark winning the join.
near = node("ShaderNodeMapRange", clamp=True)
L.new(A["edge"], near.inputs["Value"])
near.inputs["From Min"].default_value, near.inputs["From Max"].default_value = 0.0, 0.12
fac = math_node("ADD", math_node("MULTIPLY", math_node("SUBTRACT", near.outputs[0], vb=0.5), vb=4.0),
                math_node("MULTIPLY", math_node("SUBTRACT", A["h"], B["h"]), vb=3.0))
fac = math_node("ADD", fac, vb=0.5)
fac = math_node("MINIMUM", math_node("MAXIMUM", fac, vb=0.0), vb=1.0)


def mix(kind, a, b, f, blend="MIX"):
    """Mix node by socket name (index layout differs between Blender versions): f = 0 gives a, 1 gives b.
    a, b, f: sockets or constants."""
    m = node("ShaderNodeMix", data_type=kind, blend_type=blend)
    ins = lambda name: next(s for s in m.inputs if s.name == name and s.enabled)  # noqa: E731
    for name, val in (("Factor", f), ("A", a), ("B", b)):
        if isinstance(val, bpy.types.NodeSocket):
            L.new(val, ins(name))
        else:
            ins(name).default_value = val
    return next(o for o in m.outputs if o.enabled)


col = mix("RGBA", B["col"], A["col"], fac)
nrm = mix("RGBA", B["nrm"], A["nrm"], fac)
rgh = mix("FLOAT", B["rgh"], A["rgh"], fac)
h = mix("FLOAT", B["h"], A["h"], fac)

# Macro variation: value and warmth drift across the bark (2-3 large blobs per UV square).
mvec, mw = torus(2, 2, 11.0)
macro = node("ShaderNodeTexNoise", noise_dimensions="4D")
macro.inputs["Scale"].default_value, macro.inputs["Detail"].default_value = 1.0, 3.0
L.new(mvec, macro.inputs["Vector"]), L.new(mw, macro.inputs["W"])
hsv = node("ShaderNodeHueSaturation")
L.new(col, hsv.inputs["Color"])
L.new(math_node("ADD", math_node("MULTIPLY", math_node("SUBTRACT", macro.outputs["Fac"], vb=0.5), vb=0.5), vb=1.0), hsv.inputs["Value"])
L.new(math_node("ADD", math_node("MULTIPLY", math_node("SUBTRACT", macro.outputs["Fac"], vb=0.5), vb=0.04), vb=0.5), hsv.inputs["Hue"])
# Crevice darkening from height.
crev = node("ShaderNodeMapRange", clamp=True)
L.new(h, crev.inputs["Value"])
crev.inputs["From Min"].default_value, crev.inputs["From Max"].default_value = 0.08, 0.35
crev.inputs["To Min"].default_value, crev.inputs["To Max"].default_value = 0.7, 1.0
base = mix("RGBA", hsv.outputs[0], crev.outputs[0], 1.0, blend="MULTIPLY")

# Lichen on raised bark: blotchy noise above a threshold set by LICHEN, masked by height.
lvec, lw = torus(10, 10, 23.0)
ln = node("ShaderNodeTexNoise", noise_dimensions="4D")
ln.inputs["Scale"].default_value, ln.inputs["Detail"].default_value, ln.inputs["Roughness"].default_value = 1.0, 8.0, 0.65
L.new(lvec, ln.inputs["Vector"]), L.new(lw, ln.inputs["W"])
thr = 0.62 - 0.6 * LICHEN
lm = node("ShaderNodeMapRange", clamp=True)
L.new(ln.outputs["Fac"], lm.inputs["Value"])
lm.inputs["From Min"].default_value, lm.inputs["From Max"].default_value = thr, thr + 0.03
raised = node("ShaderNodeMapRange", clamp=True)
L.new(h, raised.inputs["Value"])
raised.inputs["From Min"].default_value, raised.inputs["From Max"].default_value = 0.10, 0.22  # linear luminance: bark is dark
lichen = math_node("MULTIPLY", lm.outputs[0], raised.outputs[0])
albedo = mix("RGBA", base, (0.58, 0.61, 0.57, 1.0), lichen)

# Normal: photo normal (blended layers) plus a small lichen bump; roughness: photo, lichen rougher.
nmap = node("ShaderNodeNormalMap", space="TANGENT")
L.new(nrm, nmap.inputs["Color"])
bump = node("ShaderNodeBump")
bump.inputs["Strength"].default_value, bump.inputs["Distance"].default_value = 0.3, 0.002
L.new(lichen, bump.inputs["Height"])
link(nmap, "Normal", bump, "Normal")
rough = math_node("ADD", rgh, math_node("MULTIPLY", lichen, vb=0.15))
bsdf = node("ShaderNodeBsdfPrincipled")
L.new(albedo, bsdf.inputs["Base Color"])
L.new(rough, bsdf.inputs["Roughness"])
link(bump, "Normal", bsdf, "Normal")
outn = node("ShaderNodeOutputMaterial")
link(bsdf, 0, outn, "Surface")

# --- Bake the UV square --------------------------------------------------------------------------------------
bpy.ops.mesh.primitive_plane_add(size=1)
plane = bpy.context.active_object
plane.data.materials.append(mat)
sc = bpy.context.scene
sc.render.engine = "CYCLES"
sc.cycles.device = "CPU"
sc.cycles.samples = 4
sc.render.bake.margin = 0
target = node("ShaderNodeTexImage")
N.active = target
os.makedirs(OUT, exist_ok=True)
for kind, suffix, colour in (("DIFFUSE", "Color", True), ("NORMAL", "NormalGL", False), ("ROUGHNESS", "Roughness", False)):
    im = bpy.data.images.new(f"{NAME}_{suffix}", SIZE, SIZE, alpha=False, float_buffer=False)
    im.colorspace_settings.name = "sRGB" if colour else "Non-Color"
    target.image = im
    kw = dict(type=kind, use_clear=True, margin=0)
    if kind == "DIFFUSE":
        kw["pass_filter"] = {"COLOR"}
    if kind == "NORMAL":
        kw.update(normal_space="TANGENT", normal_r="POS_X", normal_g="POS_Y", normal_b="POS_Z")  # OpenGL (green up)
    bpy.ops.object.bake(**kw)
    im.filepath_raw = os.path.join(OUT, f"{NAME}_bombed_{suffix}.jpg")  # JPEG q92: ~1 MB instead of 5-9 MB PNG
    im.file_format = "JPEG"
    sc.render.image_settings.quality = 92
    im.save()
    print(f"baked {im.filepath_raw}")
if "blend" in opt:
    N.remove(target)
    bpy.ops.wm.save_as_mainfile(filepath=os.path.abspath(opt["blend"]), relative_remap=True)
    print(f"saved {opt['blend']}")
