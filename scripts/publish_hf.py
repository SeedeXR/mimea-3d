#!/usr/bin/env python3
"""Publish Mimea's plants to the Hugging Face dataset (standing rule: run after any change to presets/).

    python3 -I scripts/publish_hf.py              # build every preset, verify it, upload assets + presets + card
    python3 -I scripts/publish_hf.py --dry-run    # build and verify only; print what would be uploaded

Layout written (and uploaded) exactly as the dataset card documents:
    assets/core/<name>.glb, <name>_impostor.png, <name>_leaf*.png      (presets/*.species)
    presets/...                                                         (the core .species sources and README.md)
    README.md                                                           (scripts/hf_dataset_card.md, filled in)
The PlantFactory-catalog equivalents (presets/catalog/) are for local use only and are never uploaded; the
upload also deletes any copy of them from the dataset.
Textures are referenced as ../../textures/... so they resolve inside the dataset repo; textures/, traits/,
scans/ and reference/ are uploaded separately (they change rarely) and are never touched here.

Safety: every plant must pass `mimea verify` or nothing is uploaded. datasets/proprietary/ is never read.
Needs: the built CLI (build/mimea), the `hf` CLI logged in with write access (`hf auth whoami`).
"""
import argparse
import os
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
REPO = os.environ.get("MIMEA_HF_REPO", "alexmkwizu/mimea-3d-assets")
EXE = os.path.join(ROOT, "build", "mimea" + (".exe" if os.name == "nt" else ""))


def load_env_local():
    """HF_TOKEN from codebase/.env.local (git-ignored, mode 600) when not already set; hf reads HF_TOKEN."""
    path = os.path.join(ROOT, ".env.local")
    if "HF_TOKEN" in os.environ or not os.path.isfile(path):
        return
    for line in open(path, encoding="utf-8"):
        k, _, v = line.strip().partition("=")
        if k == "HF_TOKEN" and v:
            os.environ["HF_TOKEN"] = v.strip().strip('"')


OWN_TEXTURES = ["textures/bark/tendaguru"]  # CC BY 4.0 field photos and textures made for Mimea


def presets(sub):
    d = os.path.join(ROOT, "presets", sub)
    return sorted(os.path.join(d, f) for f in os.listdir(d) if f.endswith(".species"))


def run(cmd, quiet=False):
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode != 0:
        sys.exit(f"error: {' '.join(cmd)}\n{r.stdout}{r.stderr}")
    if not quiet and r.stdout.strip():
        print(r.stdout.strip())
    return r.stdout


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--dry-run", action="store_true", help="build and verify, do not upload")
    ap.add_argument("--stage", help="staging folder (default: a temporary folder)")
    ap.add_argument("--message", default="", help="commit message (default: generated)")
    a = ap.parse_args()
    load_env_local()
    if not os.path.isfile(EXE):
        sys.exit(f"error: {EXE} not found: build first (cmake --build build)")
    version = open(os.path.join(ROOT, "VERSION"), encoding="utf-8").read().strip()
    stage = a.stage or tempfile.mkdtemp(prefix="mimea_hf_")
    shutil.rmtree(os.path.join(stage, "assets"), ignore_errors=True)
    shutil.rmtree(os.path.join(stage, "presets"), ignore_errors=True)

    counts = {}
    for sub, files in (("core", presets("")), ("weber_penn", presets("weber_penn")), ("marine", presets("marine"))):  # catalog: local only
        out = os.path.join(stage, "assets", sub)
        os.makedirs(out, exist_ok=True)
        for p in files:  # verify first (budgets, LODs, mesh validity, ground), then export into the dataset layout
            run([EXE, "verify", p, "-o", os.path.join(stage, "_verify")], quiet=True)
            run([EXE, p, "-o", out, "-f", "glb", "-t", "../../"], quiet=True)
        counts[sub] = len(files)
        print(f"{sub}: {len(files)} plants verified and exported", flush=True)
    shutil.rmtree(os.path.join(stage, "_verify"), ignore_errors=True)
    shutil.copytree(os.path.join(ROOT, "presets"), os.path.join(stage, "presets"),
                    ignore=shutil.ignore_patterns("__pycache__", ".DS_Store", "catalog"))
    # Open texture sets made for Mimea (explicit list; datasets/proprietary is never read).
    for rel in OWN_TEXTURES:
        src = os.path.join(ROOT, "datasets", rel)
        if not os.path.isdir(src):
            sys.exit(f"missing {src}: run the texture scripts first (see its LICENSE.md)")
        shutil.copytree(src, os.path.join(stage, rel), dirs_exist_ok=True, ignore=shutil.ignore_patterns(".DS_Store", "*.blend1"))
    card = open(os.path.join(ROOT, "scripts", "hf_dataset_card.md"), encoding="utf-8").read()
    card = card.replace("{{version}}", version).replace("{{core_count}}", str(counts["core"])).replace(
        "{{weber_penn_count}}", str(counts["weber_penn"])).replace("{{marine_count}}", str(counts["marine"]))
    open(os.path.join(stage, "README.md"), "w", encoding="utf-8").write(card)

    # Licence guard: nothing staged may point into datasets/proprietary (Bentley catalogs, local PlantFactory library).
    for d, _, fs in os.walk(stage):
        for f in fs:
            if f.endswith((".species", ".gltf", ".glb", ".usda", ".mtl", ".json")):
                if b"proprietary/" in open(os.path.join(d, f), "rb").read():
                    sys.exit(f"refusing to publish: {os.path.join(d, f)} references datasets/proprietary")
    n_files = sum(len(fs) for _, _, fs in os.walk(stage))
    size = sum(os.path.getsize(os.path.join(d, f)) for d, _, fs in os.walk(stage) for f in fs)
    print(f"staged {n_files} files ({size / 1e6:.1f} MB) in {stage}")
    if a.dry_run:
        print("dry run: nothing uploaded")
        return 0
    msg = a.message or f"Mimea {version}: {counts['core']} core + {counts['weber_penn']} Weber & Penn + {counts['marine']} marine plants"
    # --delete removes files under assets/ and presets/ that no longer exist (renamed/removed plants); the
    # rest of the repo (textures, traits, scans, reference) is outside these patterns and stays untouched.
    run(["hf", "upload", REPO, stage, ".", "--repo-type", "dataset", "--include", "assets/**", "--include", "presets/**",
         "--include", "README.md", *[x for r in OWN_TEXTURES for x in ("--include", r + "/**")],
         "--delete", "assets/**", "--delete", "presets/**", "--commit-message", msg])
    # Belt and braces: the catalog equivalents must not remain on the dataset (deleted by the patterns above).
    print(f"uploaded to https://huggingface.co/datasets/{REPO}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
