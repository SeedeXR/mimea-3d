"""Maya integration (UNTESTED in Maya - see todo.md).
Script Editor (Python):  import mimea_maya; mimea_maya.generate("oak")
The FBX LOD group imports as a native Maya lodGroup node. USD (.usda) also works through
mayaUsd; its "lod" variant set switches LODs.
"""
import json
import os
import subprocess
import tempfile

import maya.cmds as cmds

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
EXE = os.environ.get("MIMEA_BIN") or os.path.join(ROOT, "build", "mimea" + (".exe" if os.name == "nt" else ""))

def texture_root(out_dir):
    """datasets/ relative to out_dir, so exported files reference textures portably. realpath: macOS temp dirs
    are /var -> /private/var. Different drives on Windows have no relative path: fall back to absolute."""
    ds = os.path.realpath(os.path.join(ROOT, "datasets"))
    try:
        return os.path.relpath(ds, os.path.realpath(out_dir)).replace("\\", "/") + "/"
    except ValueError:
        return ds.replace("\\", "/") + "/"



def import_fbx(path):
    if not cmds.pluginInfo("fbxmaya", query=True, loaded=True):
        cmds.loadPlugin("fbxmaya")
    return cmds.file(path, i=True, type="FBX", ignoreVersion=True, returnNewNodes=True)


def generate(preset, seed=None, lods=4):
    """Run the mimea CLI on presets/<preset>.species and import the FBX."""
    out = tempfile.mkdtemp(prefix="mimea_")
    cmd = [EXE, os.path.join(ROOT, "presets", preset + ".species"), "-o", out, "-f", "fbx", "-l", str(lods),
           "-t", texture_root(out), "--json"]
    if seed is not None:
        cmd += ["-s", str(seed)]
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode:
        raise RuntimeError(r.stderr)
    report = json.loads(r.stdout)
    fbx = [f for f in report["files"] if f.endswith(".fbx")][0]
    return import_fbx(fbx)
