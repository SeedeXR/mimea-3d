#!/usr/bin/env python3
"""Blender wind and water check: export oak (air) and a seagrass (water) as glb, import each with
integrations/blender, set the weather, evaluate two frames. Ground-level vertices must not move, leaf tips must,
and every vertex must match flow_math evaluated in plain Python (the same formulas as the node graph and
integrations/shaders/MimeaFlow.hlsl).
Usage: test_blender_wind.py <mimea binary> [blender]. Exits 0 (skip) when Blender is not installed.
Runs itself a second time inside Blender (detected by `import bpy`)."""
import math
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, "..")
CASES = (("oak", dict(beaufort=6, direction_deg=30)), ("marine/zostera_marina", dict(sea="Reef flat", direction_deg=-60)))


def outside(mimea, blender):
    if not blender or not os.path.exists(blender):
        print("SKIP: Blender not installed")
        return 0
    out = tempfile.mkdtemp(prefix="mimea_bwind_")
    for name, _ in CASES:
        subprocess.run([mimea, os.path.join(ROOT, "presets", name + ".species"), "-o", out, "-f", "glb", "-l", "1"],
                       check=True, capture_output=True)
    res = subprocess.run([blender, "-b", "--factory-startup", "--python-exit-code", "1",
                          "--python", os.path.abspath(__file__), "--", out], capture_output=True, text=True)
    print("\n".join(l for l in res.stdout.splitlines() if l.startswith(("wind", "FAIL", "PASS"))))
    if res.returncode:
        print(res.stdout[-3000:], res.stderr[-2000:])
    shutil.rmtree(out, ignore_errors=True)
    return res.returncode


class PyMath:  # flow_math on plain floats
    sin, cos, exp, log = math.sin, math.cos, math.exp, math.log
    max, min, abs = staticmethod(max), staticmethod(min), staticmethod(abs)

    @staticmethod
    def pow(a, b): return a ** b if a > 0 else 0.0
    @staticmethod
    def fract(x): return x - math.floor(x)
    @staticmethod
    def clamp(x, lo, hi): return min(max(x, lo), hi)
    @staticmethod
    def mix(a, b, t): return a + (b - a) * t
    @staticmethod
    def gt(a, b): return 1.0 if a > b else 0.0
    @staticmethod
    def smoothstep(e0, e1, x):
        t = min(max((x - e0) / (e1 - e0), 0.0), 1.0)
        return t * t * (3.0 - 2.0 * t)


def inside(out):
    import bpy
    sys.path.insert(0, os.path.join(ROOT, "integrations", "blender"))
    import mimea_blender as mb

    for name, weather in CASES:
        bpy.ops.wm.read_factory_settings(use_empty=True)
        glb = os.path.join(out, name.rsplit("/", 1)[-1] + ".glb")
        mb.import_plant(glb, wind=True)
        obj = next(o for o in bpy.data.objects if o.type == "MESH" and o.modifiers.get(mb.WIND_GROUP))
        obj.parent.location = (3.0, -2.0, 0.0) if obj.parent else obj.location  # off the origin: pivot term matters
        bpy.context.view_layer.update()
        mb.set_weather(**weather)
        mod = obj.modifiers[mb.WIND_GROUP]
        g = lambda k: mb.wind_input(mod, k)  # noqa: E731
        me = obj.data
        P = {key: g(label) for key, label in (("medium", "Medium"), ("height", "Height"), ("sway_hz", "Sway Hz"),
             ("lean_speed", "Lean Speed"), ("max_lean", "Max Lean"), ("leaf_size", "Leaf Size"), ("flutter_hz", "Flutter Hz"),
             ("stem_bend", "Stem Bend"), ("dir_x", "Flow Dir X"), ("dir_z", "Flow Dir Z"), ("wind_speed", "Wind Speed"),
             ("gustiness", "Gustiness"), ("current", "Current"), ("orbital", "Orbital"), ("period", "Period"),
             ("wavelength", "Wavelength"))}
        k = g("Unit Scale")
        assert not g("Y Up") and g("glTF UV"), "glb import should be Z-up with flipped V"
        uv1 = [(0.0, 0.0)] * len(me.vertices)
        uv2 = [(0.0, 0.0)] * len(me.vertices)
        for loop in me.loops:
            uv1[loop.vertex_index] = tuple(me.uv_layers[g("Wind UV")].data[loop.index].uv)
            uv2[loop.vertex_index] = tuple(me.uv_layers[g("Flutter UV")].data[loop.index].uv)
        loc = obj.matrix_world.translation
        pivot = (loc.x, -loc.y)
        fps = bpy.context.scene.render.fps

        def evaluated(frame):
            bpy.context.scene.frame_set(frame)
            return [v.co.copy() for v in obj.evaluated_get(bpy.context.evaluated_depsgraph_get()).data.vertices]

        a, b = evaluated(1), evaluated(40)
        t = 40 / fps
        err = 0.0
        for i, v in enumerate(me.vertices):
            p = (v.co.x / k, v.co.z / k, -v.co.y / k)
            n = (v.normal.x, v.normal.z, -v.normal.y)
            q = mb.flow_math(P, p, n, (uv1[i][0], 1.0 - uv1[i][1]), (uv2[i][0], 1.0 - uv2[i][1]), pivot, t, PyMath)
            want = (q[0] * k, -q[2] * k, q[1] * k)
            err = max(err, max(abs(want[j] - b[i][j]) for j in range(3)))
        H = P["height"] * k
        ground = [(a[i] - b[i]).length for i, v in enumerate(me.vertices) if v.co.z < 1e-4 * H]
        tips = [(a[i] - b[i]).length for i in range(len(a)) if uv2[i][0] > 0.9]
        moved = sum(d > 1e-3 * H for d in tips) / max(1, len(tips))
        print(f"wind: {name} ({'water' if P['medium'] else 'air'}): {len(a)} verts, max deviation from flow_math "
              f"{err:.1e} m; ground verts {len(ground)} max move {max(ground) if ground else 0:.1e}; leaf tips {len(tips)}, "
              f"{moved:.0%} moved")
        assert err < 1e-4 * max(1.0, H), f"{name}: node graph differs from flow_math"
        assert ground and max(ground) < 1e-5 * max(1.0, H), f"{name}: ground-level vertices move"
        assert tips and moved > 0.9, f"{name}: leaf tips do not move"
    print("PASS")


if __name__ == "__main__":
    try:
        import bpy  # noqa: F401
    except ImportError:
        blender = sys.argv[2] if len(sys.argv) > 2 else (
            shutil.which("blender") or "/Applications/Blender.app/Contents/MacOS/Blender")
        sys.exit(outside(sys.argv[1], blender))
    inside(sys.argv[sys.argv.index("--") + 1])
