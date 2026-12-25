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
    subprocess.run([mimea, "scatter", os.path.join(ROOT, "presets", "marine", "thalassia_hemprichii.species"), "-o", out,
                    "-f", "glb", "-l", "1", "--area", "1", "--max", "6", "--variants", "2"], check=True, capture_output=True)
    res = subprocess.run([blender, "-b", "--factory-startup", "--python-exit-code", "1",
                          "--python", os.path.abspath(__file__), "--", out], capture_output=True, text=True)
    print("\n".join(l for l in res.stdout.splitlines() if l.startswith(("wind", "FAIL", "PASS"))))
    if res.returncode:
        print(res.stdout[-3000:], res.stderr[-2000:])
    shutil.rmtree(out, ignore_errors=True)
    return res.returncode


class PyMath:  # flow_math on plain floats
    sin, cos, exp, log, sqrt = math.sin, math.cos, math.exp, math.log, math.sqrt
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
        obj.parent.location = (3.0, -2.0, 0.0)  # off the origin and turned: the pivot term matters
        obj.parent.rotation_mode = "XYZ"
        obj.parent.rotation_euler = (0.0, 0.0, 0.9)
        bpy.context.view_layer.update()
        mb.set_weather(**weather)
        mod = obj.modifiers[mb.WIND_GROUP]
        g = lambda k: mb.wind_input(mod, k)  # noqa: E731
        if "sea" in weather:  # local conditions (Jenga Dunia per-instance factors) and a current across the wind
            mb.set_weather(**weather, current_direction_deg=40.0)
            for key, val in (("Local Wind", 1.3), ("Local Wind Dir", 0.4), ("Local Water", 0.6), ("Local Water Dir", -0.7)):
                mb.wind_input(mod, key, val)
        me = obj.data
        P = {key: g(label) for key, label in (("medium", "Medium"), ("height", "Height"), ("sway_hz", "Sway Hz"),
             ("lean_speed", "Lean Speed"), ("max_lean", "Max Lean"), ("leaf_size", "Leaf Size"), ("flutter_hz", "Flutter Hz"),
             ("stem_bend", "Stem Bend"), ("dir_x", "Flow Dir X"), ("dir_z", "Flow Dir Z"), ("wind_speed", "Wind Speed"),
             ("gustiness", "Gustiness"), ("current", "Current"), ("orbital", "Orbital"), ("period", "Period"),
             ("wavelength", "Wavelength"), ("water_dir_x", "Water Dir X"), ("water_dir_z", "Water Dir Z"),
             ("local_wind", "Local Wind"), ("local_dir", "Local Wind Dir"), ("local_water", "Local Water"),
             ("local_water_dir", "Local Water Dir"))}
        k = g("Unit Scale")
        assert not g("Y Up") and g("glTF UV"), "glb import should be Z-up with flipped V"
        uv1 = [(0.0, 0.0)] * len(me.vertices)
        uv2 = [(0.0, 0.0)] * len(me.vertices)
        for loop in me.loops:
            uv1[loop.vertex_index] = tuple(me.uv_layers[g("Wind UV")].data[loop.index].uv)
            uv2[loop.vertex_index] = tuple(me.uv_layers[g("Flutter UV")].data[loop.index].uv)
        loc = obj.matrix_world.translation
        dw, dl = (g("World Dir X"), g("World Dir Z")), (g("Flow Dir X"), g("Flow Dir Z"))
        pivot = mb.turn_pivot((loc.x, -loc.y), dw, dl)
        assert abs(dw[0] * dl[0] + dw[1] * dl[1] - math.cos(0.9)) < 1e-5, "the plant's yaw is not in its flow direction"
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
        if P["medium"]:  # interactor: an empty beside the shoot pushes the blades away (and matches flow_push)
            em = bpy.data.objects.new("diver", None)
            bpy.context.scene.collection.objects.link(em)
            em.location = (loc.x + 0.12, loc.y, loc.z + 0.05)
            mb.set_interactors([(em, 0.4)], objects=[obj])
            pushed = evaluated(40)
            jx, jz = mb.turn_pivot((em.location.x, -em.location.y), dw, dl)
            it = (jx, em.location.z, jz, 0.4)
            pivot3 = (pivot[0], loc.z, pivot[1])
            err = away = 0.0
            for i, v in enumerate(me.vertices):
                p = (v.co.x / k, v.co.z / k, -v.co.y / k)
                n = (v.normal.x, v.normal.z, -v.normal.y)
                q = mb.flow_math(P, p, n, (uv1[i][0], 1.0 - uv1[i][1]), (uv2[i][0], 1.0 - uv2[i][1]), pivot, t, PyMath)
                q = mb.flow_push(q, p, pivot3, P["height"], it, PyMath)
                want = (q[0] * k, -q[2] * k, q[1] * k)
                err = max(err, max(abs(want[j] - pushed[i][j]) for j in range(3)))
                # every vertex moves away from the diver, never toward it (horizontal plane)
                ex, ey = jx - pivot[0], -(jz - pivot[1])  # the diver in the plant's local frame
                away = min(away, (pushed[i].x - b[i].x) * (v.co.x - ex) + (pushed[i].y - b[i].y) * (v.co.y - ey))
            shift = max((b[i] - pushed[i]).length for i in range(len(b)))
            print(f"wind: {name} interactor: max deviation from flow_push {err:.1e} m, blades pushed up to {shift:.3f} m away")
            assert err < 1e-4 and shift > 0.02 and away > -1e-6, f"{name}: interactor push wrong"

    # Meadow: every placement becomes an object; clumps sharing a mesh move differently (own place in the waves).
    bpy.ops.wm.read_factory_settings(use_empty=True)
    meadow = os.path.join(out, "thalassia_hemprichii_meadow.json")
    coll = mb.import_meadow(meadow, sea="Reef flat")
    import json
    n = len(json.load(open(meadow))["instances"])
    objs = sorted(coll.objects, key=lambda o: o.name)
    by_mesh = {}
    for o in objs:
        by_mesh.setdefault(o.data.name, []).append(o)
    pair = next((v for v in by_mesh.values() if len(v) >= 2), None)
    bpy.context.scene.frame_set(40)
    dg = bpy.context.evaluated_depsgraph_get()
    diff = 0.0
    if pair:
        a_, b_ = (o.evaluated_get(dg).data.vertices for o in pair[:2])
        diff = max((a_[i].co - b_[i].co).length for i in range(len(a_)))
    print(f"wind: meadow {len(objs)} of {n} plants, {len(by_mesh)} shared meshes, same-mesh clumps differ by {diff:.4f}")
    assert len(objs) == n and pair and diff > 1e-4, "meadow import or per-plant motion failed"

    # The instanced path (large worlds): every plant is one instance of its band's wind-driven source.
    bpy.ops.wm.read_factory_settings(use_empty=True)
    coll = mb.import_meadow(meadow, sea="Reef flat", instance_threshold=0)
    bpy.context.scene.frame_set(40)
    dg = bpy.context.evaluated_depsgraph_get()
    holders = [o for o in coll.objects if o.modifiers.get(mb.INSTANCE_GROUP)]
    count = sum(1 for inst in dg.object_instances if inst.is_instance and inst.parent and inst.parent.original in holders)
    drivers = [o for o in coll.objects if o.modifiers.get(mb.WIND_GROUP)]
    bands = {o.name.split("_band")[1][:2] for o in drivers}
    print(f"wind: instanced meadow {count} instances of {n} plants, {len(drivers)} band drivers in {len(bands)} bands")
    assert count == n and drivers, "instanced meadow does not place every plant once"
    rows = mb.read_instances(meadow)[1]
    places = [inst.matrix_world.translation.copy() for inst in dg.object_instances if inst.is_instance and inst.parent and inst.parent.original in holders]
    off = max(min((p - mb.Vector((r["x"], -r["z"], r["y"]))).length for p in places) for r in rows)
    print(f"wind: instanced plants stand within {off:.1e} m of their rows")
    assert off < 1e-4, "instanced plants are displaced"
    # Every plant leans down the current, whatever its yaw: compare the mean tip shift of calm and strong current.
    def lean(current):
        mb.set_weather(objects=drivers, wave_height=0.0, current=current, direction_deg=25.0)
        bpy.context.view_layer.update()
        out = []
        for inst in bpy.context.evaluated_depsgraph_get().object_instances:
            if inst.is_instance and inst.parent and inst.parent.original in holders:
                vs = inst.object.data.vertices
                c = sum((v.co for v in vs), mb.Vector()) / len(vs)
                out.append((inst.matrix_world.to_3x3() @ c).copy())
        return out
    want = mb.Vector((math.cos(math.radians(25)), math.sin(math.radians(25)), 0))
    worst = min((b_ - a_).normalized().dot(want) for a_, b_ in zip(lean(0.0), lean(0.4)))
    print(f"wind: every instanced plant leans within {math.degrees(math.acos(min(1, worst))):.0f} degrees of the current")
    assert worst > math.cos(math.radians(50)), "instanced plants lean in their own directions"
    again = mb.import_meadow(meadow, sea="Reef flat", instance_threshold=0)
    assert len([c for c in bpy.data.collections if "mimea_meadow" in c]) == 1 and len(again.objects) == len(holders) + len(drivers), "re-import duplicates the meadow"
    twin = os.path.join(out, "twin.json")  # another file with the same name inside: both stay
    shutil.copy(meadow, twin)
    mb.import_meadow(twin, sea="Reef flat", instance_threshold=0)
    assert len([c for c in bpy.data.collections if "mimea_meadow" in c]) == 2, "a meadow replaced another one with the same name"
    print("PASS")


if __name__ == "__main__":
    try:
        import bpy  # noqa: F401
    except ImportError:
        blender = sys.argv[2] if len(sys.argv) > 2 else (
            shutil.which("blender") or "/Applications/Blender.app/Contents/MacOS/Blender")
        sys.exit(outside(sys.argv[1], blender))
    inside(sys.argv[sys.argv.index("--") + 1])
