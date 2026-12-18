# Blender add-on: generate a Mimea plant with the CLI and import it with its LODs.
# Install: Edit > Preferences > Add-ons > Install from Disk > this file. Set the mimea binary path.
# Scripting: import mimea_blender; mimea_blender.import_plant("/path/oak.glb")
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

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))

def texture_root(out_dir):
    """datasets/ relative to out_dir, so exported files reference textures portably. realpath: macOS temp dirs
    are /var -> /private/var. Different drives on Windows have no relative path: fall back to absolute."""
    ds = os.path.realpath(os.path.join(ROOT, "datasets"))
    try:
        return os.path.relpath(ds, os.path.realpath(out_dir)).replace("\\", "/") + "/"
    except ValueError:
        return ds.replace("\\", "/") + "/"



def import_plant(glb_path):
    """Import a Mimea .glb. LOD1+ are hidden; the root keeps mimea_lod_screen_sizes (from glTF extras)."""
    before = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=glb_path)
    new = [o for o in bpy.data.objects if o not in before]
    roots = [o for o in new if o.parent is None]
    for o in new:
        if "_LOD" in o.name and not o.name.split("_LOD")[-1].startswith("0"):
            o.hide_viewport = o.hide_render = True  # Blender has no LOD system: keep LOD0 visible
    return roots[0] if roots else None


def generate(mimea_bin, preset, out_dir, seed=-1, lods=4):
    root = texture_root(out_dir)
    cmd = [mimea_bin, preset, "-o", out_dir, "-f", "glb", "-l", str(lods), "-t", root, "--json"]
    if seed >= 0:
        cmd += ["-s", str(seed)]
    res = subprocess.run(cmd, capture_output=True, text=True, check=False)
    if res.returncode != 0:
        raise RuntimeError(res.stderr.strip() or "mimea failed")
    report = json.loads(res.stdout)
    glb = next(f for f in report["files"] if f.endswith(".glb"))  # files also lists the impostor PNG
    return import_plant(glb), report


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

    def execute(self, context):
        prefs = context.preferences.addons[__name__].preferences
        out = tempfile.mkdtemp(prefix="mimea_")
        try:
            _, report = generate(bpy.path.abspath(prefs.mimea_bin), self.filepath, out, self.seed, self.lods)
        except Exception as e:  # report to the user, never fail silently
            self.report({"ERROR"}, str(e))
            return {"CANCELLED"}
        self.report({"INFO"}, f"{report['name']}: {report['lods'][0]['triangles']} tris LOD0, {report['generate_ms']:.1f} ms")
        return {"FINISHED"}

    def invoke(self, context, event):
        self.filepath = os.path.join(ROOT, "presets", "")
        context.window_manager.fileselect_add(self)
        return {"RUNNING_MODAL"}


def menu(self, context):
    self.layout.operator(MIMEA_OT_generate.bl_idname, text="Mimea Plant (.species)")


def register():
    bpy.utils.register_class(MimeaPrefs)
    bpy.utils.register_class(MIMEA_OT_generate)
    bpy.types.TOPBAR_MT_file_import.append(menu)


def unregister():
    bpy.types.TOPBAR_MT_file_import.remove(menu)
    bpy.utils.unregister_class(MIMEA_OT_generate)
    bpy.utils.unregister_class(MimeaPrefs)
