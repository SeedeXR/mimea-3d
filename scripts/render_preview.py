# Visual QA: render plants with Blender in the background.
#   blender -b -P scripts/render_preview.py -- OUT.png FILE.glb [FILE.glb ...] [--lods] [--wind BEAUFORT [--sea NAME]]
# Plants are laid out in a row; --lods also shows LOD1..3 (offset behind LOD0) for one file.
import math
import os
import sys

import bpy

sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", "integrations", "blender"))
import mimea_blender  # noqa: E402

args = sys.argv[sys.argv.index("--") + 1:]
show_lods = "--lods" in args
args = [a for a in args if a != "--lods"]
wind = sea = None  # --wind B: Mimea wind at Beaufort B (frame 48 shown); --sea NAME for sea plants
if "--wind" in args:
    k = args.index("--wind")
    wind = float(args[k + 1])
    del args[k:k + 2]
if "--sea" in args:
    k = args.index("--sea")
    sea = args[k + 1]
    del args[k:k + 2]
out_png, files = args[0], args[1:]

bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
x, max_h = 0.0, 1.0
for f in files:
    root = mimea_blender.import_plant(os.path.abspath(f), wind=wind is not None)
    kids = sorted(root.children, key=lambda o: o.name)
    bpy.context.view_layer.update()
    width = max(max(o.dimensions.x, o.dimensions.y) for o in kids)  # Blender is Z-up: x,y are ground axes
    h = max(o.dimensions.z for o in kids)
    if show_lods:
        for i, o in enumerate(kids):
            o.hide_viewport = o.hide_render = False
            o.location.x = i * width * 1.1
        x = len(kids) * width * 1.1
    else:
        root.location.x = x + width / 2
        x += width * 1.1
    max_h = max(max_h, h)

if wind is not None:
    mimea_blender.set_weather(beaufort=wind, direction_deg=0.0, sea=sea or "Reef flat")
    scene.frame_set(48)
ground = bpy.data.meshes.new("ground")
ground.from_pydata([(-1e3, -1e3, 0), (1e3, -1e3, 0), (1e3, 1e3, 0), (-1e3, 1e3, 0)], [], [(0, 1, 2, 3)])
scene.collection.objects.link(bpy.data.objects.new("ground", ground))

sun = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN"))
sun.data.energy = 4
sun.rotation_euler = (math.radians(40), 0, math.radians(30))
scene.collection.objects.link(sun)
scene.world = bpy.data.worlds.new("w")
scene.world.color = (0.55, 0.65, 0.8)

cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
cam.data.type = "ORTHO"
cam.data.ortho_scale = max(x, max_h) * 1.05
cx = (x if show_lods else x) / 2 - (0 if not show_lods else width * 0.55)
tilt = math.radians(15)  # look slightly down so flat plants (pads, rosettes) are visible
dist = 3 * max(x, max_h)  # close enough for depth precision, far enough to see everything
cam.location = (cx, -dist * math.cos(tilt), max_h / 2 + dist * math.sin(tilt))
cam.data.clip_start, cam.data.clip_end = dist * 0.01, dist * 4
cam.rotation_euler = (math.radians(90) - tilt, 0, 0)
scene.collection.objects.link(cam)
scene.camera = cam

scene.render.engine = "BLENDER_EEVEE" if "BLENDER_EEVEE" in {e.identifier for e in bpy.types.RenderSettings.bl_rna.properties["engine"].enum_items} else "BLENDER_EEVEE_NEXT"
scene.render.resolution_x = 1600
scene.render.resolution_y = int(1600 * max_h / max(x, max_h)) + 40
scene.render.filepath = os.path.abspath(out_png)
bpy.ops.render.render(write_still=True)
print("rendered", out_png)
