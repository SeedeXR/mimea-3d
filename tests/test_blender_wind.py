#!/usr/bin/env python3
"""Blender wind check: export oak.glb, import it with integrations/blender, add wind, evaluate two frames.
Leaves (UV2 weight > 0.9) must move; anchored vertices (weight 0) must not.
Usage: test_blender_wind.py <mimea binary> [blender]. Exits 0 (skip) when Blender is not installed.
Runs itself a second time inside Blender (detected by `import bpy`)."""
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, "..")


def outside(mimea, blender):
    if not blender or not os.path.exists(blender):
        print("SKIP: Blender not installed")
        return 0
    out = tempfile.mkdtemp(prefix="mimea_bwind_")
    subprocess.run([mimea, os.path.join(ROOT, "presets", "oak.species"), "-o", out, "-f", "glb", "-l", "1"],
                   check=True, capture_output=True)
    glb = next(os.path.join(out, f) for f in os.listdir(out) if f.endswith(".glb"))
    res = subprocess.run([blender, "-b", "--factory-startup", "--python-exit-code", "1",
                          "--python", os.path.abspath(__file__), "--", glb], capture_output=True, text=True)
    print("\n".join(l for l in res.stdout.splitlines() if l.startswith(("wind", "FAIL", "PASS"))))
    if res.returncode:
        print(res.stdout[-2000:], res.stderr[-2000:])
    return res.returncode


def inside(glb):
    import math
    import bpy
    from mathutils import Vector
    sys.path.insert(0, os.path.join(ROOT, "integrations", "blender"))
    import mimea_blender

    mimea_blender.import_plant(glb, wind=True)
    obj = next(o for o in bpy.data.objects if o.type == "MESH" and o.modifiers.get(mimea_blender.WIND_GROUP))
    me = obj.data
    mod = obj.modifiers[mimea_blender.WIND_GROUP]
    uv_name = mimea_blender.wind_input(mod, "Wind UV")
    weight = [0.0] * len(me.vertices)  # UV maps live on face corners: map them back to vertices
    phase = [0.0] * len(me.vertices)
    uv = me.uv_layers[uv_name].data
    for loop in me.loops:
        weight[loop.vertex_index], phase[loop.vertex_index] = uv[loop.index].uv
    print(f"wind: object {obj.name}, UV2 = '{uv_name}', {len(weight)} verts, amplitude {mimea_blender.wind_input(mod, 'Amplitude'):.3f}")

    def positions(frame):
        bpy.context.scene.frame_set(frame)
        ev = obj.evaluated_get(bpy.context.evaluated_depsgraph_get())
        return [v.co.copy() for v in ev.data.vertices]

    a, b = positions(1), positions(40)
    assert len(a) == len(weight), "modifier changed the vertex count"
    leaf = [(a[i] - b[i]).length for i, w in enumerate(weight) if w > 0.9]
    base = [(a[i] - b[i]).length for i, w in enumerate(weight) if w == 0.0]
    assert leaf and base, f"need both leaf ({len(leaf)}) and anchored ({len(base)}) vertices"
    moved = sum(d > 1e-3 for d in leaf) / len(leaf)
    print(f"wind: {len(leaf)} leaf verts, {moved:.1%} moved >1 mm, max {max(leaf):.4f}; "
          f"{len(base)} anchored verts, max move {max(base):.2e}")
    assert moved > 0.9, "leaves do not sway"
    assert max(base) < 1e-6, "anchored vertices move"

    # Same formula as studio/viewport.cpp kMeshVS, in Mimea's Y-up frame (glTF import: Mimea z = -Blender y).
    amp, t = mimea_blender.wind_input(mod, "Amplitude"), 40 / bpy.context.scene.render.fps
    err = 0.0
    for i, v in enumerate(me.vertices):
        u, ph = weight[i], 1.0 - phase[i]  # the glTF importer stores v as 1 - v
        x, y = v.co.x, v.co.z
        w, ph = u * u * amp, ph * 6.2831853
        dx = w * math.sin(t * 1.3 + ph + y * 0.15)
        dz = w * 0.7 * math.sin(t * 1.7 + ph * 1.3 + (x + dx) * 0.15)
        err = max(err, (b[i] - (v.co + Vector((dx, -dz, 0)))).length)
    print(f"wind: max deviation from the studio formula {err:.2e}")
    assert err < 1e-4, "motion differs from the studio's"
    print("PASS")


if __name__ == "__main__":
    try:
        import bpy  # noqa: F401
    except ImportError:
        blender = sys.argv[2] if len(sys.argv) > 2 else (
            shutil.which("blender") or "/Applications/Blender.app/Contents/MacOS/Blender")
        sys.exit(outside(sys.argv[1], blender))
    inside(sys.argv[sys.argv.index("--") + 1])
