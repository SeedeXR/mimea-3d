#!/usr/bin/env python3
"""Batch test of the Unity integration in a throwaway URP project (stdlib only).

  python3 integrations/unity/Tests/run_unity_test.py --project /tmp/mimea_unity_test \
      --datasets /path/to/datasets [--unity /path/to/Unity] [--mimea build/mimea] [--keep]

Creates the project if missing (Unity -createProject, then URP + glTFast added to Packages/manifest.json), copies
Editor/, Shaders/ and MimeaImportTest.cs into Assets/Mimea/, exports the presets as glb + fbx into Assets/Mimea/Plants
with -t ../datasets/ and copies the dataset textures they use into Assets/Mimea/datasets/ (Unity only imports files
under Assets/). Then runs Unity -executeMethod MimeaImportTest.Run, prints the PASS/FAIL lines, and deletes the
project unless --keep. Exit 0 = all checks pass. Needs ~2.5 GB free while it runs (Library/ + package cache).
"""
import argparse
import json
import shutil
import struct
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
UNITY_DIR = HERE.parent
REPO = UNITY_DIR.parent.parent
PACKAGES = {"com.unity.render-pipelines.universal": "17.4.0", "com.unity.cloud.gltfast": "6.14.1"}
UNITY = "/Applications/Unity/Hub/Editor/6000.4.8f1/Unity.app/Contents/MacOS/Unity"
PREFIX = "../datasets/"
MARK = ".mimea_unity_test"  # only folders with this file are reused or deleted


def unity(exe, log, *args, graphics=False):
    cmd = [exe, "-batchmode", *([] if graphics else ["-nographics"]), "-quit", "-logFile", str(log), *map(str, args)]
    print("$", " ".join(cmd), flush=True)
    return subprocess.run(cmd).returncode


def glb_images(path):
    b = path.read_bytes()
    n = struct.unpack_from("<I", b, 12)[0]
    return [i.get("uri", "") for i in json.loads(b[20:20 + n]).get("images", [])]


def licence_lines(log):
    text = log.read_text(errors="replace") if log.exists() else ""
    return [l for l in text.splitlines() if "licens" in l.lower() and ("error" in l.lower() or "fail" in l.lower() or "no valid" in l.lower())]


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--project", required=True, help="throwaway Unity project directory")
    ap.add_argument("--unity", default=UNITY)
    ap.add_argument("--mimea", default=str(REPO / "build" / "mimea"))
    ap.add_argument("--datasets", default=str(REPO / "datasets"))
    ap.add_argument("--presets", default="oak,monstera,mpingo", help="preset names or .species files, comma-separated")
    ap.add_argument("--keep", action="store_true", help="keep the project (and logs) afterwards")
    ap.add_argument("--capture", help="also render wind frames with Metal into this folder (needs a GPU session)")
    a = ap.parse_args()

    proj = Path(a.project).resolve()
    datasets = Path(a.datasets).resolve()
    if proj.exists() and not (proj / MARK).exists() and any(proj.iterdir()):
        sys.exit(f"--project {proj} is not empty and was not made by this test: it would be deleted; pass a new folder")
    create_log = proj.parent / f"{proj.name}_create.log"
    log = proj.parent / f"{proj.name}_test.log"
    ok = False
    try:
        manifest = proj / "Packages" / "manifest.json"
        if not manifest.exists():
            unity(a.unity, create_log, "-createProject", proj)
            if not manifest.exists():
                print("FAIL: -createProject made no project", *licence_lines(create_log), sep="\n")
                return 1
            m = json.loads(manifest.read_text())
            m["dependencies"].update(PACKAGES)
            manifest.write_text(json.dumps(m, indent=2) + "\n")

        (proj / MARK).touch()

        dst = proj / "Assets" / "Mimea"
        shutil.rmtree(dst, ignore_errors=True)
        shutil.copytree(UNITY_DIR / "Editor", dst / "Editor")
        shutil.copy2(HERE / "MimeaImportTest.cs", dst / "Editor")
        shutil.copy2(HERE / "MimeaRenderCapture.cs", dst / "Editor")
        shutil.copytree(UNITY_DIR / "Shaders", dst / "Shaders")
        shutil.copytree(UNITY_DIR / "Runtime", dst / "Runtime")
        plants = dst / "Plants"
        plants.mkdir()
        for p in a.presets.split(","):
            preset = Path(p) if p.endswith(".species") else REPO / "presets" / f"{p}.species"
            subprocess.run([a.mimea, preset, "-o", plants, "-f", "glb,fbx", "-t", PREFIX],
                           check=True, stdout=subprocess.DEVNULL)
        if a.capture:  # a small meadow for the importer and the instanced renderer (MimeaRenderCapture)
            subprocess.run([a.mimea, "scatter", REPO / "presets" / "marine" / "thalassia_hemprichii.species", "-o", plants,
                            "-f", "glb,fbx", "--area", "1", "--max", "40", "-t", PREFIX], check=True, stdout=subprocess.DEVNULL)
        # The fbx references the same texture paths as the glb; the sidecar also names height maps.
        for glb in plants.glob("*.glb"):
            mats = json.loads(glb.with_suffix(".mimea.json").read_text())["materials"]
            for uri in {*glb_images(glb), *(v for m in mats for k, v in m.items() if k.endswith("texture") and v)}:
                if uri.startswith(PREFIX):
                    out = plants / uri
                    out.parent.mkdir(parents=True, exist_ok=True)
                    shutil.copy2(datasets / uri[len(PREFIX):], out)

        rc = unity(a.unity, log, "-projectPath", proj, "-executeMethod", "MimeaImportTest.Run")
        text = log.read_text(errors="replace") if log.exists() else ""
        lines = [l for l in text.splitlines() if l.startswith("[mimea] ")]
        print(*lines, sep="\n")
        if not lines:
            print("no test output; Unity exit code", rc)
            errs = [l for l in text.splitlines() if "error CS" in l] or licence_lines(log) or text.splitlines()[-40:]
            print(*errs, sep="\n")
        lock = proj / "Packages" / "packages-lock.json"
        if lock.exists():
            deps = json.loads(lock.read_text())["dependencies"]
            print("resolved:", ", ".join(f"{k} {deps[k]['version']}" for k in PACKAGES if k in deps))
        ver = proj / "ProjectSettings" / "ProjectVersion.txt"
        if ver.exists():
            print(ver.read_text().splitlines()[0])
        ok = rc == 0 and bool(lines) and not any(l.startswith("[mimea] FAIL") for l in lines)
        if a.capture and ok:  # second run with a renderer: real frames of the wind (MimeaRenderCapture.cs)
            cap_log = proj / "capture.log"
            out = Path(a.capture).absolute()
            out.mkdir(parents=True, exist_ok=True)
            rc = unity(a.unity, cap_log, "-projectPath", proj, "-executeMethod", "MimeaRenderCapture.Capture",
                       "-mimeaOut", out, graphics=True)
            text = cap_log.read_text(errors="replace") if cap_log.exists() else ""
            cap = [l for l in text.splitlines() if l.startswith("[mimea] ")]
            print(*cap, sep="\n")
            if not cap:
                print(*([l for l in text.splitlines() if "error" in l.lower()][-20:] or text.splitlines()[-40:]), sep="\n")
            ok = rc == 0 and any("CAPTURE PASS" in l for l in cap)
            print("captures in", out)
        print("RESULT:", "PASS" if ok else "FAIL")
    finally:
        if not a.keep:
            shutil.rmtree(proj, ignore_errors=True)
            create_log.unlink(missing_ok=True)
            log.unlink(missing_ok=True)
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
