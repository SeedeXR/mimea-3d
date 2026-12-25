#!/usr/bin/env python3
"""Build production installers for Mimea on the current OS, in one command.

    python3 scripts/package.py                    # macOS .dmg / Windows installer + zip / Linux .deb + .tar.gz
    python3 scripts/package.py --with-datasets    # also ship the open datasets inside (offline, local use)

Steps: configure (Release) -> build -> test (ctest) -> package (CPack) -> [macOS notarize] -> checksums.
Artifacts land in dist/ with a SHA256SUMS file. Everything is native: CMake, the platform compiler, CPack
(hdiutil on macOS, NSIS on Windows when installed, dpkg on Linux). No other dependencies.

The Autodesk FBX SDK is linked when installed (release builds should have it: FBX export is a key
feature); pass --no-fbx to build without it. Its licence allows redistributing Mimea binaries that link it
(THIRD_PARTY.md); the SDK files themselves are never copied into packages.

Catalog: the PlantFactory-catalog equivalents (presets/catalog) are for local use and are left out unless
--with-catalog is given; such a package is for your own machine only.

Datasets: --with-datasets copies datasets/ (or --datasets DIR) into the package, excluding proprietary/
(Bentley catalogs, not redistributable) and texture zips that duplicate extracted files. Without it,
people point the app at a downloaded dataset folder on first run ("Set up datasets").

macOS signing: ad-hoc by default (runs locally; Gatekeeper warns on other Macs). For distribution pass
--sign "Developer ID Application: NAME (TEAMID)" and --notarize PROFILE (an `xcrun notarytool
store-credentials` keychain profile).
"""
import argparse
import hashlib
import os
import platform
import shutil
import subprocess
import sys
import time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def run(cmd, **kw):
    print("+ " + " ".join(cmd), flush=True)
    t = time.time()
    subprocess.run(cmd, check=True, **kw)
    print(f"  ({time.time() - t:.1f} s)", flush=True)


def sha256(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--with-datasets", action="store_true", help="bundle the open datasets (offline/local use)")
    ap.add_argument("--datasets", default=os.path.join(ROOT, "datasets"), help="datasets folder to bundle")
    ap.add_argument("--with-catalog", action="store_true",
                    help="include the PlantFactory-catalog equivalents (local use only: never distribute that package)")
    ap.add_argument("--no-fbx", action="store_true", help="build without the Autodesk FBX SDK")
    ap.add_argument("--build-dir", default=os.path.join(ROOT, "build-release"))
    ap.add_argument("--dist", default=os.path.join(ROOT, "dist"))
    ap.add_argument("--dataset-url", default="", help="override the dataset page shown in the app (default: the public Mimea dataset)")
    ap.add_argument("--sign", default="-", help="macOS codesign identity ('-' = ad-hoc)")
    ap.add_argument("--notarize", default="", help="macOS notarytool keychain profile (needs --sign Developer ID)")
    ap.add_argument("--universal", action="store_true", help="macOS: arm64 + x86_64 binary")
    ap.add_argument("--skip-tests", action="store_true")
    ap.add_argument("--jobs", type=int, default=os.cpu_count() or 4)
    a = ap.parse_args()

    if a.with_datasets and not os.path.isdir(os.path.join(a.datasets, "textures")):
        sys.exit(f"error: no textures/ in {a.datasets}: run scripts/fetch_datasets.py first, or pass --datasets DIR")
    if a.dataset_url and not a.dataset_url.startswith("https://"):
        sys.exit("error: --dataset-url must be https://")
    if a.notarize and a.sign == "-":
        sys.exit("error: notarization needs a Developer ID identity (--sign)")

    system = platform.system()
    cfg = ["cmake", "-S", ROOT, "-B", a.build_dir, "-DCMAKE_BUILD_TYPE=Release",
           f"-DMIMEA_WITH_FBXSDK={'OFF' if a.no_fbx else 'ON'}",
           f"-DMIMEA_BUNDLE_DATASETS={'ON' if a.with_datasets else 'OFF'}",
           f"-DMIMEA_BUNDLE_CATALOG={'ON' if a.with_catalog else 'OFF'}",
           f"-DMIMEA_DATASETS_SOURCE={os.path.abspath(a.datasets)}",
           *([f"-DMIMEA_DATASET_URL={a.dataset_url}"] if a.dataset_url else []),
           "-DMIMEA_DEV_PATHS=OFF"]  # no source-tree paths in shipped binaries
    if system == "Darwin":
        cfg.append(f"-DMIMEA_CODESIGN_IDENTITY={a.sign}")
        if a.universal:
            cfg.append("-DCMAKE_OSX_ARCHITECTURES=arm64;x86_64")
    if shutil.which("ninja") and system != "Windows":
        cfg += ["-G", "Ninja"]
    run(cfg)
    run(["cmake", "--build", a.build_dir, "--config", "Release", "--parallel", str(a.jobs)])
    if not a.skip_tests:
        run(["ctest", "--test-dir", a.build_dir, "-C", "Release", "-j", "4", "--output-on-failure"])

    os.makedirs(a.dist, exist_ok=True)
    run(["cpack", "--config", os.path.join(a.build_dir, "CPackConfig.cmake"), "-C", "Release", "-B", a.dist])
    shutil.rmtree(os.path.join(a.dist, "_CPack_Packages"), ignore_errors=True)

    artifacts = sorted(os.path.join(a.dist, f) for f in os.listdir(a.dist)
                       if f.startswith(("Mimea-", "mimea_")) and f.endswith((".dmg", ".exe", ".zip", ".deb", ".tar.gz")))
    if not artifacts:
        sys.exit("error: CPack produced no installer")

    if system == "Darwin" and a.notarize:
        for dmg in (p for p in artifacts if p.endswith(".dmg")):
            run(["codesign", "--force", "--sign", a.sign, "--timestamp", dmg])
            run(["xcrun", "notarytool", "submit", dmg, "--keychain-profile", a.notarize, "--wait"])
            run(["xcrun", "stapler", "staple", dmg])

    with open(os.path.join(a.dist, "SHA256SUMS"), "w", encoding="utf-8") as f:
        for p in artifacts:
            f.write(f"{sha256(p)}  {os.path.basename(p)}\n")
    print("\nartifacts:")
    for p in artifacts:
        print(f"  {os.path.getsize(p) / 1e6:8.1f} MB  {p}")
    print(f"  checksums: {os.path.join(a.dist, 'SHA256SUMS')}")


if __name__ == "__main__":
    main()
