#!/usr/bin/env python3
"""Maya check: export oak, monstera and mpingo (fbx + usda), import them with integrations/maya in mayapy.
FBX: one lodGroup with 4 LODs, screen-height thresholds, per-LOD triangles = --json, bark and leaf faces on
different shading groups, file textures resolve, UV set mimea_wind, vertex colours. USD via mayaUsd: the
"lod" variant set (4 LODs, triangles, mimea_wind, displayColor) and an import of LOD0. Plus generate().
Usage: test_maya_import.py <mimea binary> [mayapy] [datasets dir]. Exits 0 (skip) when Maya is not installed.
Runs itself a second time inside mayapy (argument --inside). Textures pointing into datasets/ are only
required to exist when the datasets dir does."""
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, "..")
PRESETS = ("oak", "monstera", "mpingo")
MAYAPY = "/Applications/Autodesk/maya2027/Maya.app/Contents/bin/mayapy"


def outside(mimea, mayapy, datasets):
    if not mayapy or not os.path.exists(mayapy):
        print("SKIP: Maya not installed")
        return 0
    out = tempfile.mkdtemp(prefix="mimea_maya_")
    try:
        root = os.path.relpath(os.path.realpath(datasets), os.path.realpath(out)).replace("\\", "/") + "/"
        for p in PRESETS:
            r = subprocess.run([mimea, os.path.join(ROOT, "presets", p + ".species"), "-o", out, "-f", "fbx,usda",
                                "-t", root, "--json"], check=True, capture_output=True, text=True)
            with open(os.path.join(out, p + ".json"), "w") as f:
                f.write(r.stdout)
        env = dict(os.environ, MIMEA_BIN=os.path.abspath(mimea), TMPDIR=out)  # generate()'s temp dir lands in out
        res = subprocess.run([mayapy, os.path.abspath(__file__), "--inside", out, datasets], capture_output=True,
                             text=True, env=env)
        print("\n".join(l for l in res.stdout.splitlines() if l.startswith(("maya", "ok", "FAIL", "PASS", "SKIP"))))
        if res.returncode:
            print(res.stderr[-3000:])
        return res.returncode
    finally:
        shutil.rmtree(out, ignore_errors=True)


def inside(out, datasets):
    import maya.standalone
    maya.standalone.initialize(name="python")
    import maya.cmds as cmds
    sys.path.insert(0, os.path.join(ROOT, "integrations", "maya"))
    import mimea_maya
    cmds.loadPlugin("mayaUsdPlugin", quiet=True)
    cmds.loadPlugin("fbxmaya", quiet=True)
    import mayaUsd.lib as mlib

    have_ds = os.path.isdir(datasets)
    fails = []
    print(f"maya {cmds.about(version=True)}, mayaUsd {cmds.pluginInfo('mayaUsdPlugin', q=True, version=True)}, "
          f"fbxmaya {cmds.pluginInfo('fbxmaya', q=True, version=True)}")

    def check(cond, msg):
        print(("ok   " if cond else "FAIL ") + msg, flush=True)
        if not cond:
            fails.append(msg)

    def close(a, b):  # triangle counts: allow 1 % (importers may re-triangulate)
        return abs(a - b) <= max(1, 0.01 * b)

    def textures(nodes, tag):
        files = cmds.ls(nodes, type="file") if nodes is not None else cmds.ls(type="file")
        missing, skipped = [], 0
        for f in files:
            p = cmds.workspace(expandName=cmds.getAttr(f + ".fileTextureName"))  # Maya's own resolution
            if os.path.isfile(p):
                continue
            if not have_ds and "/datasets/" in p.replace("\\", "/"):
                skipped += 1
            else:
                missing.append(p)
        check(files and not missing, f"{tag}: {len(files)} file textures resolve"
              + (f" ({skipped} in datasets/ skipped: no datasets)" if skipped else "") + (f", missing {missing}" if missing else ""))

    def faces_per_material(shape):
        """{"shadingGroup/material": face count} for one mesh shape, from shading group membership."""
        res = {}
        owners = (shape, cmds.listRelatives(shape, parent=True, fullPath=True)[0])
        for sg in set(cmds.listConnections(shape, type="shadingEngine") or []):
            key = sg + "/" + (cmds.listConnections(sg + ".surfaceShader") or ["?"])[0]
            n = 0
            for c in cmds.ls(cmds.sets(sg, q=True) or [], long=True):
                obj, _, comp = c.partition(".")
                if obj not in owners:
                    continue
                if not comp:  # whole object
                    n += cmds.polyEvaluate(shape, face=True)
                for a, b in re.findall(r"f\[(\d+)(?::(\d+))?\]", comp):
                    n += int(b or a) - int(a) + 1
            if n:
                res[key] = res.get(key, 0) + n
        return res

    def check_parts(tag, mats, impostor):
        if impostor:
            check(any("impostor" in m for m in mats), f"{tag}: impostor material {sorted(mats)}")
        else:
            bark = sum(n for m, n in mats.items() if "bark" in m)
            leaf = sum(n for m, n in mats.items() if "leaf" in m)
            check(bark > 0 and leaf > 0, f"{tag}: bark {bark} and leaf {leaf} faces on separate materials {sorted(mats)}")

    for p in PRESETS:
        with open(os.path.join(out, p + ".json")) as f:
            report = json.load(f)
        want = [l["triangles"] for l in report["lods"]]
        sizes = [l["screen_size"] for l in report["lods"]]

        # --- FBX through mimea_maya.import_fbx ---
        cmds.file(new=True, force=True)
        nodes = mimea_maya.import_fbx(os.path.join(out, p + ".fbx"))
        lgs = cmds.ls(nodes, type="lodGroup")
        check(len(lgs) == 1, f"{p}.fbx: one lodGroup ({lgs})")
        if not lgs:
            continue
        lg = lgs[0]
        kids = cmds.listRelatives(lg, children=True, type="transform") or []
        check([k.split("_LOD")[-1] for k in kids] == ["0", "1", "2", "3"], f"{p}.fbx: 4 LOD children {kids}")
        thr = cmds.getAttr(lg + ".percentageThreshold")[0]
        check(cmds.getAttr(lg + ".useScreenHeightPercentage") and
              all(abs(a - 100 * b) < 1e-3 for a, b in zip(thr, sizes)) and len(thr) == len(sizes) - 1,
              f"{p}.fbx: screen-height thresholds {list(thr)} % (screen sizes {sizes[:-1]})")
        for i, k in enumerate(kids):
            shape = cmds.listRelatives(k, shapes=True, type="mesh", fullPath=True)[0]
            tag = f"{p}.fbx LOD{i}"
            tris = cmds.polyEvaluate(shape, triangle=True)
            impostor = i == len(kids) - 1
            check(close(tris, want[i]), f"{tag}: {tris} triangles (CLI {want[i]})")
            check("mimea_wind" in (cmds.polyUVSet(shape, q=True, allUVSets=True) or []), f"{tag}: UV set mimea_wind")
            if not impostor:  # the billboard has no vertex colours
                check(bool(cmds.polyColorSet(shape, q=True, allColorSets=True)), f"{tag}: vertex colours")
            check_parts(tag, faces_per_material(shape), impostor)
        textures(nodes, f"{p}.fbx")

        # --- USD stage through a mayaUsd proxy shape: the lod variant set ---
        cmds.file(new=True, force=True)
        shape = cmds.createNode("mayaUsdProxyShape")
        cmds.setAttr(shape + ".filePath", os.path.join(out, p + ".usda"), type="string")
        stage = mlib.GetPrim(cmds.ls(shape, long=True)[0]).GetStage()
        vs = stage.GetDefaultPrim().GetVariantSets().GetVariantSet("lod")
        names = vs.GetVariantNames()
        check(names == ["LOD0", "LOD1", "LOD2", "LOD3"], f"{p}.usda: lod variants {names}")
        for i, v in enumerate(names):
            vs.SetVariantSelection(v)
            meshes = [x for x in stage.Traverse() if x.GetTypeName() == "Mesh"]
            tris = sum(sum(n - 2 for n in m.GetAttribute("faceVertexCounts").Get()) for m in meshes)
            check(close(tris, want[i]), f"{p}.usda {v}: {tris} triangles (CLI {want[i]})")
            check(meshes and all(m.HasAttribute("primvars:mimea_wind") for m in meshes), f"{p}.usda {v}: primvar mimea_wind")
        vs.SetVariantSelection("LOD0")

        # --- USD import (mayaUSDImport, LOD0 variant) ---
        cmds.file(new=True, force=True)
        cmds.mayaUSDImport(file=os.path.join(out, p + ".usda"), primPath="/")
        mats = {}
        for m in cmds.ls(type="mesh", long=True):
            tag = f"{p}.usda import {m.split('|')[-2]}"
            check("mimea_wind" in (cmds.polyUVSet(m, q=True, allUVSets=True) or []), f"{tag}: UV set mimea_wind")
            check(bool(cmds.polyColorSet(m, q=True, allColorSets=True)), f"{tag}: vertex colours (displayColor)")
            for k, n in faces_per_material(m).items():
                mats[k] = mats.get(k, 0) + n
        tris = sum(cmds.polyEvaluate(m, triangle=True) for m in cmds.ls(type="mesh"))
        check(close(tris, want[0]), f"{p}.usda import: {tris} triangles (CLI LOD0 {want[0]})")
        check_parts(f"{p}.usda import", mats, False)
        textures(None, f"{p}.usda import")

    # --- generate(): CLI + import in one call (MIMEA_BIN from the outer run) ---
    cmds.file(new=True, force=True)
    cmds.workspace(out, openWorkspace=True)  # generate() writes into the project's sourceimages: not the user's project
    nodes = mimea_maya.generate("monstera")
    lgs = cmds.ls(nodes, type="lodGroup")
    check(len(lgs) == 1 and len(cmds.listRelatives(lgs[0], children=True) or []) == 4, "generate('monstera'): lodGroup, 4 LODs")

    maya.standalone.uninitialize()
    print(f"FAIL: {len(fails)} check(s)" if fails else "PASS")
    sys.stdout.flush()
    os._exit(1 if fails else 0)  # skip mayapy's slow, noisy shutdown


if __name__ == "__main__":
    if "--inside" in sys.argv:
        i = sys.argv.index("--inside")
        inside(sys.argv[i + 1], sys.argv[i + 2])
    else:
        mayapy = sys.argv[2] if len(sys.argv) > 2 and sys.argv[2] else MAYAPY
        datasets = sys.argv[3] if len(sys.argv) > 3 else os.path.join(ROOT, "datasets")
        sys.exit(outside(sys.argv[1], mayapy, datasets))
