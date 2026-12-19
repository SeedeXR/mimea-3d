# Blender add-on: generate a Mimea plant with the CLI and import it with its LODs.
# Install: Edit > Preferences > Add-ons > Install from Disk > this file. Set the mimea binary path.
# Scripting: import mimea_blender; mimea_blender.import_plant("/path/oak.glb", wind=True)  (also .fbx, .usda)
# Wind on any Mimea mesh (glTF or FBX imported by hand): mimea_blender.add_wind(obj), or Object > Add Mimea Wind.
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
import subprocess
import tempfile

import bpy
from mathutils import Vector

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))

def texture_root(out_dir):
    """datasets/ relative to out_dir, so exported files reference textures portably. realpath: macOS temp dirs
    are /var -> /private/var. Different drives on Windows have no relative path: fall back to absolute."""
    ds = os.path.realpath(os.path.join(ROOT, "datasets"))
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
            add_wind(o)
    return roots[0] if roots else None


# --- Wind -------------------------------------------------------------------------------------------------
# Same motion as Mimea Studio's viewport (studio/viewport.cpp, kMeshVS), in Mimea's Y-up frame:
#   w = weight^2 * amplitude, ph = phase * 2pi
#   x += w * sin(t*1.3f + ph + y*0.15);  z += w*0.7 * sin(t*1.7f + ph*1.3 + x*0.15)   (f = Frequency)
# UV2 = (weight 0 anchored .. 1 tips, phase 0..1). glTF import converts to Blender's Z-up (Mimea z = -Blender y);
# FBX import keeps Y-up mesh data under a rotated object, hence the "Y Up" input. The glTF importer also flips V
# of every UV map (v -> 1 - v), so the phase is flipped back ("glTF UV").
WIND_GROUP = "Mimea Wind"


def _wind_group():
    ng = bpy.data.node_groups.get(WIND_GROUP)
    if ng:
        return ng
    ng = bpy.data.node_groups.new(WIND_GROUP, "GeometryNodeTree")
    io = ng.interface
    io.new_socket("Geometry", in_out="INPUT", socket_type="NodeSocketGeometry")
    io.new_socket("Geometry", in_out="OUTPUT", socket_type="NodeSocketGeometry")
    io.new_socket("Wind UV", in_out="INPUT", socket_type="NodeSocketString")
    io.new_socket("Amplitude", in_out="INPUT", socket_type="NodeSocketFloat").default_value = 0.1
    io.new_socket("Frequency", in_out="INPUT", socket_type="NodeSocketFloat").default_value = 1.0
    io.new_socket("Y Up", in_out="INPUT", socket_type="NodeSocketBool")
    io.new_socket("glTF UV", in_out="INPUT", socket_type="NodeSocketBool")
    N, link = ng.nodes.new, ng.links.new
    gi, go = N("NodeGroupInput"), N("NodeGroupOutput")

    def m(op, a, b=0.0):  # math node; a/b are sockets or numbers
        n = N("ShaderNodeMath")
        n.operation = op
        for i, v in enumerate((a, b)):
            if isinstance(v, (int, float)):
                n.inputs[i].default_value = v
            else:
                link(v, n.inputs[i])
        return n.outputs[0]

    def switch(kind, f, t, flag="Y Up"):
        n = N("GeometryNodeSwitch")
        n.input_type = kind
        link(gi.outputs[flag], n.inputs["Switch"])
        link(f, n.inputs["False"])
        link(t, n.inputs["True"])
        return n.outputs[0]

    def xyz(x, y, z):
        n = N("ShaderNodeCombineXYZ")
        for i, v in enumerate((x, y, z)):
            if not isinstance(v, (int, float)):
                link(v, n.inputs[i])
        return n.outputs[0]

    attr = N("GeometryNodeInputNamedAttribute")
    attr.data_type = "FLOAT_VECTOR"
    link(gi.outputs["Wind UV"], attr.inputs["Name"])
    uv = N("ShaderNodeSeparateXYZ")
    link(attr.outputs["Attribute"], uv.inputs[0])
    pos = N("ShaderNodeSeparateXYZ")
    link(N("GeometryNodeInputPosition").outputs[0], pos.inputs[0])
    t = m("MULTIPLY", N("GeometryNodeInputSceneTime").outputs["Seconds"], gi.outputs["Frequency"])
    up = switch("FLOAT", pos.outputs["Z"], pos.outputs["Y"])  # Mimea y (height)
    w = m("MULTIPLY", m("MULTIPLY", uv.outputs["X"], uv.outputs["X"]), gi.outputs["Amplitude"])
    v = uv.outputs["Y"]
    ph = m("MULTIPLY", switch("FLOAT", v, m("SUBTRACT", 1.0, v), "glTF UV"), 6.2831853)
    dx = m("MULTIPLY", w, m("SINE", m("ADD", m("ADD", m("MULTIPLY", t, 1.3), ph), m("MULTIPLY", up, 0.15))))
    x2 = m("ADD", pos.outputs["X"], dx)  # the studio uses the already displaced x here
    dz = m("MULTIPLY", m("MULTIPLY", w, 0.7),
           m("SINE", m("ADD", m("ADD", m("MULTIPLY", t, 1.7), m("MULTIPLY", ph, 1.3)), m("MULTIPLY", x2, 0.15))))
    setp = N("GeometryNodeSetPosition")
    link(gi.outputs["Geometry"], setp.inputs["Geometry"])
    link(switch("VECTOR", xyz(dx, m("MULTIPLY", dz, -1.0), 0), xyz(dx, 0, dz)), setp.inputs["Offset"])
    link(setp.outputs[0], go.inputs[0])
    return ng


def add_wind(obj, amplitude=None, frequency=1.0):
    """Add the Mimea Wind Geometry Nodes modifier to a mesh with Mimea's UV2. amplitude in the mesh's local
    units; None = 1.2% of the plant's height, the studio's default. Returns the modifier, or None without UV2."""
    uvs = obj.data.uv_layers
    name = "mimea_wind" if "mimea_wind" in uvs else (uvs[1].name if len(uvs) > 1 else None)  # glTF: 2nd UV map
    if name is None:
        return None
    up = obj.matrix_world.to_3x3().inverted() @ Vector((0, 0, 1))  # world up in mesh space
    y_up = abs(up.y) > abs(up.z)
    if amplitude is None:
        amplitude = 0.012 * max(c[1 if y_up else 2] for c in obj.bound_box)
    mod = obj.modifiers.get(WIND_GROUP) or obj.modifiers.new(WIND_GROUP, "NODES")
    mod.node_group = _wind_group()
    for k, v in (("Wind UV", name), ("Amplitude", float(amplitude)), ("Frequency", float(frequency)), ("Y Up", y_up),
                 ("glTF UV", name != "mimea_wind")):
        wind_input(mod, k, v)
    obj.update_tag()
    return mod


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


def generate(mimea_bin, preset, out_dir, seed=-1, lods=4, wind=False):
    root = texture_root(out_dir)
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

    def draw(self, context):
        self.layout.prop(self, "mimea_bin")


class MIMEA_OT_generate(bpy.types.Operator):
    bl_idname = "mimea.generate"
    bl_label = "Mimea Plant"
    bl_options = {"REGISTER", "UNDO"}
    filepath: bpy.props.StringProperty(subtype="FILE_PATH")
    filter_glob: bpy.props.StringProperty(default="*.species", options={"HIDDEN"})
    seed: bpy.props.IntProperty(name="Seed (-1 = preset)", default=-1, min=-1)
    lods: bpy.props.IntProperty(name="LODs", default=4, min=1, max=4)
    wind: bpy.props.BoolProperty(name="Add wind", default=True, description="Geometry Nodes sway from UV2")

    def execute(self, context):
        prefs = context.preferences.addons[__name__].preferences
        out = tempfile.mkdtemp(prefix="mimea_")
        try:
            _, report = generate(bpy.path.abspath(prefs.mimea_bin), self.filepath, out, self.seed, self.lods,
                                 self.wind)
        except Exception as e:  # report to the user, never fail silently
            self.report({"ERROR"}, str(e))
            return {"CANCELLED"}
        self.report({"INFO"}, f"{report['name']}: {report['lods'][0]['triangles']} tris LOD0, {report['generate_ms']:.1f} ms")
        return {"FINISHED"}

    def invoke(self, context, event):
        self.filepath = os.path.join(ROOT, "presets", "")
        context.window_manager.fileselect_add(self)
        return {"RUNNING_MODAL"}


class MIMEA_OT_add_wind(bpy.types.Operator):
    """Add Mimea wind sway (Geometry Nodes) to the selected meshes that carry Mimea's UV2"""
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
