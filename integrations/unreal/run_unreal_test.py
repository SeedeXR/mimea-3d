#!/usr/bin/env python3
"""Headless Unreal Editor test of the Mimea integration (stdlib only).

Exports presets to FBX (+ glb, read here for the expected values), creates a throwaway project, runs
test_unreal_import.py inside UnrealEditor-Cmd and exits 0 only if it prints "MIMEA_TEST PASS".
The project (exports and DerivedDataCache included) is deleted afterwards unless --keep.

  python3 integrations/unreal/run_unreal_test.py --datasets ../datasets [--project DIR] [--keep]
"""
import argparse, json, os, shutil, struct, subprocess, sys, tempfile, time
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]
EDITOR = {"darwin": "Mac/UnrealEditor-Cmd", "linux": "Linux/UnrealEditor-Cmd", "win32": "Win64/UnrealEditor-Cmd.exe"}

UPROJECT = {"FileVersion": 3, "EngineAssociation": "", "Category": "", "Description": "Mimea import test",
            "Plugins": [{"Name": "PythonScriptPlugin", "Enabled": True},
                        {"Name": "EditorScriptingUtilities", "Enabled": True}]}
# The DDC must live in the project so deleting it frees the space (the default is the shared Zen cache).
ENGINE_INI = """[DerivedDataCacheGraphs]
MimeaTest=(Local(Path=%GAMEDIR%DerivedDataCache, PromptIfMissing=false, DeprecationWarning=false))
"""


def glb_json_and_bin(path):
    b = Path(path).read_bytes()
    n = struct.unpack_from("<I", b, 12)[0]
    j = json.loads(b[20:20 + n])
    m = struct.unpack_from("<I", b, 20 + n)[0]
    return j, b[28 + n:28 + n + m]


def accessor(j, bin_, i):
    a = j["accessors"][i]
    v = j["bufferViews"][a["bufferView"]]
    k = {"VEC2": 2, "VEC3": 3}[a["type"]]
    fmt, size, scale = {5126: ("f", 4, 1.0), 5123: ("H", 2, 65535.0)}[a["componentType"]]  # wind sets: normalized uint16
    stride = v.get("byteStride", size * k)
    off = v.get("byteOffset", 0) + a.get("byteOffset", 0)
    return [tuple(x / scale for x in struct.unpack_from("<%d%s" % (k, fmt), bin_, off + stride * e)) for e in range(a["count"])]


def expectations(name, report, glb):
    """What Unreal should show, from Mimea's --json report and its glb (same mesh as the FBX)."""
    j, bin_ = glb_json_and_bin(glb)
    mats = [m["name"] for m in j["materials"]]
    images = j.get("images", [])
    tex = set()
    for m in j["materials"]:
        for key in (m.get("pbrMetallicRoughness", {}).get("baseColorTexture"), m.get("normalTexture")):
            if key is not None:
                tex.add(Path(images[j["textures"][key["index"]]["source"]]["uri"]).stem)
    meshes = {x["name"]: j["meshes"][x["mesh"]] for x in j["nodes"] if "mesh" in x}
    lods = [meshes["%s_LOD%d" % (name, i)] for i in range(len(report["lods"]))]
    lo, hi = [1e9] * 3, [-1e9] * 3
    for p in lods[0]["primitives"]:
        a = j["accessors"][p["attributes"]["POSITION"]]
        lo = [min(x, y) for x, y in zip(lo, a["min"])]
        hi = [max(x, y) for x, y in zip(hi, a["max"])]
    # A few vertices of the last mesh LOD with their wind UV (raw, as written to the FBX "mimea_wind" set).
    samples = []
    for p in lods[-2]["primitives"]:
        pos = accessor(j, bin_, p["attributes"]["POSITION"])
        wind = accessor(j, bin_, p["attributes"]["TEXCOORD_1"])
        step = max(1, len(pos) // 20)
        samples += [[list(pos[i]), list(wind[i])] for i in range(0, len(pos), step)]
    return {"name": name, "triangles": [l["triangles"] for l in report["lods"]],
            "screen_sizes": [l["screen_size"] for l in report["lods"]], "materials": mats,
            "lod_materials": [[mats[p["material"]] for p in l["primitives"]] for l in lods],
            "textures": sorted(tex), "bbox_m": [lo, hi], "wind_samples": samples, "wind_lod": len(lods) - 2}


def dir_size(p):
    return sum(f.stat().st_size for f in Path(p).rglob("*") if f.is_file() and not f.is_symlink())


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--engine", default=os.environ.get("UE_ROOT", "/Users/Shared/Epic Games/UE_5.9"))
    ap.add_argument("--mimea", default=str(REPO / "build" / "mimea"))
    ap.add_argument("--datasets", default=str(REPO / "datasets"), help="Mimea datasets/ (textures)")
    ap.add_argument("--presets", default="oak,monstera,mpingo,marine/zostera_marina")
    ap.add_argument("--project", help="project dir to create (default: a new temp dir)")
    ap.add_argument("--keep", action="store_true", help="keep the project, its DDC and exports")
    ap.add_argument("--ddc", help="keep Unreal's shader cache in this folder and reuse it: later runs take about a minute")
    ap.add_argument("--timeout", type=int, default=7200, help="editor timeout in seconds")
    ap.add_argument("--nullrhi", action="store_true", help="no renderer: skip the wind material compile")
    ap.add_argument("--capture", help="also render wind frames (Scene Capture, Metal) into this folder")
    ap.add_argument("--min-free-gb", type=float, default=8.0, help="refuse to start below this much free disk")
    a = ap.parse_args()

    editor = Path(a.engine) / "Engine" / "Binaries" / EDITOR[sys.platform]
    datasets = Path(a.datasets).resolve()
    for p in (editor, Path(a.mimea), datasets):
        if not p.exists():
            sys.exit("missing: %s" % p)
    if sys.platform == "darwin" and not a.nullrhi and subprocess.run(["xcrun", "metal", "-v"], capture_output=True).returncode:
        print("WARNING: Metal Toolchain missing (xcodebuild -downloadComponent MetalToolchain): running with -nullrhi, "
              "the wind material is built but not compiled")
        a.nullrhi = True
    proj = Path(a.project or tempfile.mkdtemp(prefix="mimea_unreal_test_")).resolve()
    if a.project and proj.exists() and any(proj.iterdir()):
        sys.exit("project dir not empty: %s" % proj)
    free = shutil.disk_usage(proj.parent if not proj.exists() else proj).free / 1e9
    if free < a.min_free_gb:
        sys.exit("only %.1f GB free (< %.1f): Unreal's shader cache needs several GB" % (free, a.min_free_gb))

    ok, ddc = False, str(Path(a.ddc).resolve() if a.ddc else proj / "DerivedDataCache")
    try:
        (proj / "Config").mkdir(parents=True, exist_ok=True)
        (proj / "MimeaTest.uproject").write_text(json.dumps(UPROJECT, indent=1))
        (proj / "Config" / "DefaultEngine.ini").write_text(ENGINE_INI)
        exports = proj / "exports"
        exports.mkdir()
        troot = os.path.relpath(datasets, exports) + "/"
        expected = []
        for name in a.presets.split(","):
            preset = Path(name) if name.endswith(".species") else REPO / "presets" / (name + ".species")
            out = subprocess.run([a.mimea, str(preset), "-o", str(exports), "-f", "fbx,glb", "-t", troot, "--json"],
                                 check=True, capture_output=True, text=True).stdout
            base = json.loads(out)["name"]
            e = expectations(base, json.loads(out), exports / (base + ".glb"))
            e["fbx"] = str(exports / (base + ".fbx"))
            e["meta"] = str(exports / (base + ".mimea.json"))
            e["sidecar_materials"] = json.loads(Path(e["meta"]).read_text())["materials"]
            expected.append(e)
        # A small meadow for import_meadow (HISM per variant, per-instance custom data).
        subprocess.run([a.mimea, "scatter", str(REPO / "presets" / "marine" / "thalassia_hemprichii.species"), "-o", str(exports / "meadow"),
                        "-f", "fbx,glb", "--area", "1", "--max", "40", "-t", "../" + troot], check=True, capture_output=True)
        expected[0]["meadow"] = str(exports / "meadow" / "thalassia_hemprichii_meadow.json")
        (proj / "expected.json").write_text(json.dumps(expected))

        log = proj / "editor.log"
        env = dict(os.environ, MIMEA_TEST_EXPECTED=str(proj / "expected.json"), MIMEA_UNREAL_DIR=str(HERE),
                   MIMEA_TEST_NO_RENDER="1" if a.nullrhi else "0",
                   **({"MIMEA_CAPTURE_DIR": str(Path(a.capture).absolute())} if a.capture else {}),
                   **{"UE-LocalDataCachePath": ddc})
        # Full editor, not -run=pythonscript: editor subsystems (StaticMeshEditorSubsystem) are None in commandlets.
        cmd = [str(editor), str(proj / "MimeaTest.uproject"), "-ExecutePythonScript=" + str(HERE / "test_unreal_import.py"),
               "-unattended", "-nosplash", "-nopause", "-stdout", "-FullStdOutLogOutput", "-ddc=MimeaTest",
               "-LocalDataCachePath=" + ddc] + (["-nullrhi"] if a.nullrhi else [])
        print("running:", " ".join(cmd), "\nlog:", log, flush=True)
        t0 = time.time()
        with open(log, "w") as f:
            rc = subprocess.run(cmd, stdout=f, stderr=subprocess.STDOUT, env=env, timeout=a.timeout).returncode
        lines = [l.split("MIMEA_TEST", 1)[1].strip() for l in log.read_text(errors="replace").splitlines()
                 if "MIMEA_TEST" in l]
        print("\n".join(lines))
        ok = "PASS" in lines and not any(l.startswith("FAIL") for l in lines)
        print("editor exit %d after %.0f s; project used %.2f GB" % (rc, time.time() - t0, dir_size(proj) / 1e9))
    finally:
        if a.keep:
            print("kept", proj)
        else:
            shutil.rmtree(proj, ignore_errors=True)
    print("PASS" if ok else "FAIL")
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
