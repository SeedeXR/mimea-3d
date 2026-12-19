#!/usr/bin/env python3
"""Blender import check: export oak, monstera and mpingo (glb, fbx, usda) and import each with
integrations/blender (import_plant(path, wind=True)) in background Blender.
Per file: LOD objects (glb/fbx: 4 under one root, LOD1+ hidden; usda: Blender imports the LOD0 variant, the
"lod" variant set is checked through pxr), triangles = --json, bark and leaf faces on different materials,
images load (not pink), vertex colours, the wind UV map, and the Mimea Wind modifier moves leaf tips but not the ground.
Usage: test_blender_import.py <mimea binary> [blender] [datasets dir]. Exits 0 (skip) without Blender.
Runs itself a second time inside Blender (detected by `import bpy`). Textures pointing into datasets/ are
only required to load when the datasets dir exists."""
import json
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, "..")
PRESETS = ("oak", "monstera", "mpingo")
FORMATS = ("glb", "fbx", "usda")


def outside(mimea, blender, datasets):
    if not blender or not os.path.exists(blender):
        print("SKIP: Blender not installed")
        return 0
    out = tempfile.mkdtemp(prefix="mimea_bimport_")
    try:
        root = os.path.relpath(os.path.realpath(datasets), os.path.realpath(out)).replace("\\", "/") + "/"
        for p in PRESETS:
            r = subprocess.run([mimea, os.path.join(ROOT, "presets", p + ".species"), "-o", out, "-f",
                                ",".join(FORMATS), "-t", root, "--json"], check=True, capture_output=True, text=True)
            with open(os.path.join(out, p + ".json"), "w") as f:
                f.write(r.stdout)
        res = subprocess.run([blender, "-b", "--factory-startup", "--python-exit-code", "1",
                              "--python", os.path.abspath(__file__), "--", out, datasets], capture_output=True, text=True)
        print("\n".join(l for l in res.stdout.splitlines() if l.startswith(("blender", "ok", "FAIL", "PASS"))))
        if res.returncode:
            print(res.stdout[-2000:], res.stderr[-2000:])
        return res.returncode
    finally:
        shutil.rmtree(out, ignore_errors=True)


def inside(out, datasets):
    import bpy
    sys.path.insert(0, os.path.join(ROOT, "integrations", "blender"))
    import mimea_blender

    have_ds = os.path.isdir(datasets)
    fails = []
    print(f"blender {bpy.app.version_string}")

    def check(cond, msg):
        print(("ok   " if cond else "FAIL ") + msg)
        if not cond:
            fails.append(msg)

    def tris(me):
        return sum(len(p.vertices) - 2 for p in me.polygons)

    def faces_per_material(me):
        res = {}
        for p in me.polygons:
            name = me.materials[p.material_index].name if me.materials else "-"
            res[name] = res.get(name, 0) + 1
        return res

    def images(objs, tag):
        imgs = {n.image for o in objs for s in o.material_slots if s.material and s.material.node_tree
                for n in s.material.node_tree.nodes if n.type == "TEX_IMAGE" and n.image}
        bad, skipped = [], 0
        for im in imgs:
            path = bpy.path.abspath(im.filepath)
            if im.size[0] > 0:  # size loads the image; 0 = missing, drawn pink
                continue
            if not have_ds and "/datasets/" in path.replace("\\", "/"):
                skipped += 1
            else:
                bad.append(path or im.name)
        check(imgs and not bad, f"{tag}: {len(imgs)} images load" + (f" ({skipped} in datasets/ skipped: no datasets)"
              if skipped else "") + (f", missing {bad}" if bad else ""))

    def wind_moves(obj, tag):
        """Leaf tips (flutter weight > 0.9) move between two frames; vertices at ground level never do."""
        mod = obj.modifiers.get(mimea_blender.WIND_GROUP)
        check(mod is not None, f"{tag}: Mimea Wind modifier attached")
        if mod is None:
            return
        me = obj.data
        fl = mimea_blender.wind_input(mod, "Flutter UV")
        check(fl in me.uv_layers, f"{tag}: flutter UV map '{fl}'")
        if fl not in me.uv_layers:
            return
        flutter = [0.0] * len(me.vertices)
        for loop in me.loops:
            flutter[loop.vertex_index] = me.uv_layers[fl].data[loop.index].uv[0]
        up = 1 if mimea_blender.wind_input(mod, "Y Up") else 2
        H = max(v.co[up] for v in me.vertices)

        def positions(frame):
            bpy.context.scene.frame_set(frame)
            return [v.co.copy() for v in obj.evaluated_get(bpy.context.evaluated_depsgraph_get()).data.vertices]

        a, b = positions(1), positions(40)
        tips = [(a[i] - b[i]).length for i, w in enumerate(flutter) if w > 0.9]
        ground = [(a[i] - b[i]).length for i, v in enumerate(me.vertices) if v.co[up] < 1e-4 * H]
        moved = sum(d > 1e-3 * H for d in tips) / max(1, len(tips))
        check(tips and moved > 0.9 and (not ground or max(ground) < 1e-5 * max(1.0, H)),
              f"{tag}: wind moves {moved:.0%} of {len(tips)} leaf tips, ground max {max(ground) if ground else 0:.1e}")

    for p in PRESETS:
        with open(os.path.join(out, p + ".json")) as f:
            want = [l["triangles"] for l in json.load(f)["lods"]]
        for fmt in FORMATS:
            tag = f"{p}.{fmt}"
            bpy.ops.wm.read_factory_settings(use_empty=True)
            path = os.path.join(out, f"{p}.{fmt}")
            root = mimea_blender.import_plant(path, wind=True)
            meshes = [o for o in bpy.data.objects if o.type == "MESH"]
            check(root is not None and set(meshes) <= set(root.children_recursive), f"{tag}: one root '{root.name if root else None}'")
            if fmt == "usda":  # one mesh per part, LOD0 variant only
                lods = [meshes]
                try:
                    from pxr import Usd
                    stage = Usd.Stage.Open(path)  # keep a reference: prims expire with their stage
                    vs = stage.GetDefaultPrim().GetVariantSets().GetVariantSet("lod")
                    check(vs.GetVariantNames() == ["LOD0", "LOD1", "LOD2", "LOD3"], f"{tag}: lod variants {vs.GetVariantNames()}")
                except ImportError:
                    print(f"ok   {tag}: pxr not bundled, variant set not checked")
            else:
                lods = [[o] for o in sorted(meshes, key=lambda o: o.name)]
                names = [o[0].name.split("_LOD")[-1] for o in lods]
                check(names == ["0", "1", "2", "3"], f"{tag}: 4 LOD objects {[o[0].name for o in lods]}")
                check([o[0].hide_viewport for o in lods] == [False, True, True, True], f"{tag}: LOD1+ hidden")
            for i, objs in enumerate(lods):
                lt = f"{tag} LOD{i}"
                n = sum(tris(o.data) for o in objs)
                check(abs(n - want[i]) <= max(1, 0.01 * want[i]), f"{lt}: {n} triangles (CLI {want[i]})")
                mats = {}
                for o in objs:
                    for k, v in faces_per_material(o.data).items():
                        mats[k] = mats.get(k, 0) + v
                impostor = i == len(want) - 1
                if impostor:
                    check(any("impostor" in m for m in mats), f"{lt}: impostor material {sorted(mats)}")
                else:
                    bark = sum(v for m, v in mats.items() if "bark" in m)
                    leaf = sum(v for m, v in mats.items() if "leaf" in m)
                    check(bark > 0 and leaf > 0, f"{lt}: bark {bark} and leaf {leaf} faces on separate materials {sorted(mats)}")
                    check(all(o.data.color_attributes for o in objs), f"{lt}: vertex colours")
                wind_uv = "mimea_wind" if fmt != "glb" else None  # glTF: 2nd UV map (TEXCOORD_1)
                check(all((wind_uv in o.data.uv_layers) if wind_uv else len(o.data.uv_layers) > 1 for o in objs),
                      f"{lt}: wind UV map ({wind_uv or 'UV 2'})")
            images(meshes, tag)
            leafy = max(lods[0], key=lambda o: sum(1 for m in o.material_slots if m.material and "leaf" in m.material.name))
            wind_moves(leafy, f"{tag} {leafy.name}")

    print(f"FAIL: {len(fails)} check(s)" if fails else "PASS")
    if fails:
        sys.exit(1)


if __name__ == "__main__":
    try:
        import bpy  # noqa: F401
    except ImportError:
        blender = sys.argv[2] if len(sys.argv) > 2 and sys.argv[2] else (
            shutil.which("blender") or "/Applications/Blender.app/Contents/MacOS/Blender")
        datasets = sys.argv[3] if len(sys.argv) > 3 else os.path.join(ROOT, "datasets")
        sys.exit(outside(sys.argv[1], blender, datasets))
    args = sys.argv[sys.argv.index("--") + 1:]
    inside(args[0], args[1])
