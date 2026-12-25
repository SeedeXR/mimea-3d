#!/usr/bin/env python3
"""Download reference datasets into datasets/<group>/ (git-ignored). Stdlib only, resumable.

Groups (default: textures traits presets):
  textures  CC0 bark (Poly Haven, ambientCG x11) + leaf atlases (ambientCG CC0, ez-tree MIT), 1k  ~140 MB
  traits    Tallo allometry CSV (CC-BY-4.0) + BAAD (CC0)                       ~50 MB
  presets   Weber & Penn 1995 parameters, weber-penn-py presets.json (MIT)     ~5 KB
  scans     Zenodo 10817201 Quercus TLS point clouds (CC-BY-4.0)               ~167 MB
  bentley   e-on/Bentley PlantFactory Plant Catalogs, scraped from the free-downloads
            page (signed links expire). PROPRIETARY EULA: local research use only, never
            commit or redistribute, do not reverse engineer the .zeon archives.  ~20 GB

Usage: python3 -I scripts/fetch_datasets.py [--with scans bentley] [--only textures]
       python3 -I scripts/fetch_datasets.py --only plantfactory   # link an installed PlantFactory library (local only)
"""
import argparse
import hashlib
import json
import os
import re
import shutil
import sys
import urllib.request
import zipfile

# MIMEA_DATASETS overrides the target folder (e.g. local_install.py --datasets-dir, tests).
ROOT = os.environ.get("MIMEA_DATASETS") or os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "datasets")
UA = {"User-Agent": "mimea-dataset-fetch/1.0"}
MIN_FREE = 10 * 2**30  # stop before the disk gets tight

PH = "https://dl.polyhaven.org/file/ph-assets/Textures/jpg/1k/{0}/{0}_{1}_1k.jpg"
ACG = "https://ambientcg.com/get?file={0}_1K-JPG.zip"
ZEN = "https://zenodo.org/api/records/{0}/files/{1}/content"
EZ = "https://media.githubusercontent.com/media/dgreenheck/ez-tree/HEAD/"  # Git LFS media endpoint

HF_DS = "https://huggingface.co/datasets/alexmkwizu/mimea-3d-assets/resolve/main/"  # the public Mimea dataset
GROUPS = {
    "textures": [(PH.format(a, m), f"textures/bark/{a}_{m}_1k.jpg", "CC0 Poly Haven")
                 for a in ("bark_willow", "pine_bark", "bark_platanus", "japanese_zelkova_bark")
                 for m in ("diff", "nor_gl", "rough")]
               + [(ACG.format(a), f"textures/leaves/{a}_1K-JPG.zip", "CC0 ambientCG")
                  for a in ("LeafSet024", "LeafSet030", "Foliage001", "PineNeedles001")]
               + [(ACG.format(a), f"textures/bark/{a}_1K-JPG.zip", "CC0 ambientCG (same sets as ez-tree)")
                  for a in ("Bark001", "Bark002", "Bark003", "Bark004", "Bark006", "Bark007", "Bark008",
                            "Bark012", "Bark013", "Bark014", "Bark015")]
               + [(HF_DS + f"textures/bark/tendaguru/{f}", f"textures/bark/tendaguru/{f}", "CC BY 4.0 Mimea (Tendaguru bark set)")
                  for n in ("tendaguru_bark_a", "tendaguru_bark_b", "tendaguru_deadwood")
                  for f in (f"{n}_bombed_Color.jpg", f"{n}_bombed_NormalGL.jpg", f"{n}_bombed_Roughness.jpg")]
               + [(HF_DS + "textures/bark/tendaguru/LICENSE.md", "textures/bark/tendaguru/LICENSE.md", "CC BY 4.0 Mimea")]
               + [(EZ + f"src/app/public/textures/leaves/{a}.png", f"textures/leaves/eztree/{a}.png",
                   "MIT (c) 2024 Daniel Greenheck, ez-tree; keep textures/leaves/eztree/LICENSE")
                  for a in ("oak", "ash", "aspen", "pine")]
               + [("https://raw.githubusercontent.com/dgreenheck/ez-tree/HEAD/LICENSE", "textures/leaves/eztree/LICENSE", "MIT notice")],
    "traits": [(ZEN.format(6637599, f), f"traits/{f}", "CC-BY-4.0 Tallo (Jucker et al. 2022)")
               for f in ("Tallo.csv", "Tallo_metadata.csv", "Tallo_references.csv")]
              + [("https://github.com/dfalster/baad/releases/download/v1.0.1/baad_data.zip",
                  "traits/baad_data.zip", "CC0 BAAD v1.0.1")],
    "presets": [("https://raw.githubusercontent.com/aidannewsome/weber-penn-py/HEAD/presets.json",
                 "presets/weber_penn_presets.json", "MIT weber-penn-py (values from Weber & Penn 1995)")],
    "scans": [(ZEN.format(10817201, "Quercus.zip"), "scans/Quercus.zip", "CC-BY-4.0 Zenodo 10817201")],
}
BENTLEY_PAGE = "https://www.bentley.com/en/products/e-on-software/e-on-software-free-downloads/"


def bentley_items():
    req = urllib.request.Request(BENTLEY_PAGE, headers={"User-Agent": "Mozilla/5.0"})
    html = urllib.request.urlopen(req, timeout=60).read().decode("utf-8", "replace")
    urls = sorted(set(u.replace("&amp;", "&") for u in re.findall(
        r"https://cdnllnw\.bentley\.com/assets/Plant_Catalog/[^\"'<> ]+", html)))
    return [(u, "proprietary/bentley/" + u.split("?")[0].rsplit("/", 1)[1],
             "PROPRIETARY e-on EULA, local use only") for u in urls]


def fetch(url, rel, attempts=8):
    """CDNs drop long transfers: resume from the .part file until complete."""
    for i in range(attempts):
        try:
            return fetch_once(url, rel)
        except (OSError, RuntimeError) as e:
            if "not enough disk" in str(e) or i == attempts - 1:
                raise
            print(f"[retry {i + 1}] {rel}: {e}", file=sys.stderr, flush=True)


def fetch_once(url, rel):
    dest = os.path.join(ROOT, rel)
    os.makedirs(os.path.dirname(dest), exist_ok=True)
    part = dest + ".part"
    if os.path.exists(dest):
        return dest, "cached"
    have = os.path.getsize(part) if os.path.exists(part) else 0
    headers = dict(UA, **({"Range": f"bytes={have}-"} if have else {}))
    with urllib.request.urlopen(urllib.request.Request(url, headers=headers), timeout=120) as r:
        if have and r.status != 206:  # server ignored Range: restart
            have = 0
        total = have + int(r.headers.get("Content-Length") or 0)
        if shutil.disk_usage(ROOT).free - (total - have) < MIN_FREE:
            raise RuntimeError(f"not enough disk for {rel} ({total / 2**30:.2f} GB), keeping {MIN_FREE / 2**30:.0f} GB free")
        with open(part, "ab" if have else "wb") as f:
            shutil.copyfileobj(r, f, 1 << 20)
    if total and os.path.getsize(part) != total:
        raise RuntimeError(f"size mismatch for {rel}: {os.path.getsize(part)} != {total}")
    os.replace(part, dest)
    return dest, "downloaded"


def sha256(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for b in iter(lambda: f.read(1 << 20), b""):
            h.update(b)
    return h.hexdigest()


# Where PlantFactory installs its content library (Bitmaps/Bark, ...). Only the macOS path is verified;
# elsewhere pass --plantfactory-library <folder containing Bitmaps/>.
PF_LIBRARY = ["/Users/Shared/e-onsoftware/PlantFactory"]


def link_plantfactory(library=None):
    """Make an installed PlantFactory library's bitmaps visible to catalog presets (bark_local) as
    datasets/proprietary/plantfactory -> <library>/Bitmaps. A link, not a copy: nothing leaves this machine,
    and datasets/proprietary is excluded from git, packages and the Hugging Face dataset (e-on EULA section 6)."""
    src = next((os.path.join(d, "Bitmaps") for d in ([library] if library else PF_LIBRARY) if os.path.isdir(os.path.join(d, "Bitmaps"))), None)
    if not src:
        raise FileNotFoundError("no PlantFactory library with a Bitmaps/ folder found; pass --plantfactory-library")
    dest = os.path.join(ROOT, "proprietary", "plantfactory")
    os.makedirs(os.path.dirname(dest), exist_ok=True)
    if os.path.islink(dest):
        os.remove(dest)
    if os.path.exists(dest):
        raise FileExistsError(dest + " exists and is not a link; remove it first")
    try:
        os.symlink(src, dest, target_is_directory=True)
        how = "linked"
    except OSError:  # Windows without symlink rights: local copy of the bark folder only
        shutil.copytree(os.path.join(src, "Bark"), os.path.join(dest, "Bark"))
        how = "copied"
    print(f"[{how}] proprietary/plantfactory -> {src} (PROPRIETARY e-on EULA, local use only)", flush=True)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--with", dest="extra", nargs="*", default=[], choices=["scans", "bentley"])
    ap.add_argument("--only", nargs="*", choices=[*GROUPS, "bentley", "plantfactory"])
    ap.add_argument("--files", nargs="*", help="only items whose file name is listed (e.g. one catalog archive)")
    ap.add_argument("--plantfactory-library", help="PlantFactory content folder (contains Bitmaps/); default: the macOS install")
    a = ap.parse_args()
    if "plantfactory" in (a.only or []):
        link_plantfactory(a.plantfactory_library)
        a.only.remove("plantfactory")
    if a.only == []:
        return 0
    groups = a.only or ["textures", "traits", "presets", *a.extra]
    os.makedirs(ROOT, exist_ok=True)
    manifest_path = os.path.join(ROOT, "manifest.lock.json")
    manifest = json.load(open(manifest_path)) if os.path.exists(manifest_path) else {}
    failed = 0
    for g in groups:
        items = bentley_items() if g == "bentley" else GROUPS[g]
        if a.files:
            items = [it for it in items if os.path.basename(it[1]) in a.files]
        for url, rel, lic in items:
            try:
                dest, how = fetch(url, rel)
                if dest.endswith(".zip") and rel.startswith("textures/"):
                    with zipfile.ZipFile(dest) as z:  # small CC0 texture zips only
                        z.extractall(dest[:-4])
                if rel not in manifest:
                    manifest[rel] = {"url": url.split("?")[0], "license": lic,
                                     "bytes": os.path.getsize(dest), "sha256": sha256(dest)}
                    json.dump(manifest, open(manifest_path, "w"), indent=1, sort_keys=True)
                print(f"[{how}] {rel} ({os.path.getsize(dest) / 2**20:.1f} MB) {lic}", flush=True)
            except Exception as e:  # keep going; report at the end
                failed += 1
                print(f"[FAILED] {rel}: {e}", file=sys.stderr, flush=True)
    print(f"done, {failed} failed", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
