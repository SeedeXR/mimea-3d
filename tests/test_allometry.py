#!/usr/bin/env python3
"""Crown allometry check against Tallo (Jucker et al. 2022, CC-BY-4.0): crown radius / height of each core
tree preset vs the distribution of crown_radius_m / height_m over the trees of the preset's genus.

Usage: python3 -I tests/test_allometry.py <mimea CLI> <datasets dir>
Exit 0 and a SKIP message when <datasets>/traits/Tallo.csv is absent (CI has no datasets).

Presets: presets/*.species (not catalog/ or weber_penn/) whose first header line has a tree category
(Broadleaf Trees, Coniferous, Palms) and names a Tallo genus as the first word in parentheses, e.g.
"Broadleaf oak (Quercus)". Tallo is a tree database, so houseplants and succulents are not compared.
Model: LOD0 glb, bounds from the POSITION accessors' min/max (all primitives). Height = max y; crown radius =
mean of the half x and z extents (Tallo: half the mean crown diameter). Bounding-box extents slightly
overstate the mean radius of an irregular crown.
Tallo: trees of the genus with height and crown radius, neither flagged as an outlier.
Fails only when a preset's ratio is outside the genus's 5th-95th percentile and the genus has >= MIN_N trees.
"""
import csv
import glob
import json
import os
import re
import struct
import subprocess
import sys
import tempfile

MIN_N = 20  # fewer Tallo trees: report only, no verdict
TREE_CATEGORIES = ("Broadleaf Trees", "Coniferous", "Palms")
ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))


def pct(xs, q):  # linear interpolation between order statistics; xs sorted
    i = q * (len(xs) - 1)
    lo = int(i)
    return xs[lo] + (xs[min(lo + 1, len(xs) - 1)] - xs[lo]) * (i - lo)


def glb_bounds(path):
    with open(path, "rb") as f:
        b = f.read()
    n = struct.unpack_from("<I", b, 12)[0]
    j = json.loads(b[20:20 + n])
    lo, hi = [1e30] * 3, [-1e30] * 3
    for p in j["meshes"][0]["primitives"]:  # LOD0
        a = j["accessors"][p["attributes"]["POSITION"]]
        lo = [min(x, y) for x, y in zip(lo, a["min"])]
        hi = [max(x, y) for x, y in zip(hi, a["max"])]
    return lo, hi


def main():
    if len(sys.argv) != 3:
        sys.exit("usage: test_allometry.py <mimea> <datasets dir>")
    cli, datasets = sys.argv[1], sys.argv[2]
    tallo = os.path.join(datasets, "traits", "Tallo.csv")
    if not os.path.isfile(tallo):
        print("SKIP: %s not found (run scripts/fetch_datasets.py)" % tallo)
        return 0

    with open(tallo, newline="") as f:
        rows = [r for r in csv.DictReader(f) if r["height_outlier"] == "N" and r["crown_radius_outlier"] == "N"]
    genera = {r["genus"] for r in rows}

    presets = {}  # preset name -> (genus, path)
    for path in sorted(glob.glob(os.path.join(ROOT, "presets", "*.species"))):
        with open(path) as f:
            first = f.readline()
        if not first.lstrip("# ").startswith(TREE_CATEGORIES):
            continue
        names = re.findall(r"\(([A-Z][a-z]+)", first)  # "(Lindi/Mtwara farms): cashew (Anacardium ...)"
        found = [g for g in names if g in genera]
        presets[os.path.basename(path)[:-8]] = (found[0] if found else (names or ["?"])[0], path)

    ratios = {g: [] for g, _ in presets.values()}
    for r in rows:
        if r["genus"] in ratios:
            try:
                h, cr = float(r["height_m"]), float(r["crown_radius_m"])
            except ValueError:  # NA
                continue
            if h > 0 and cr > 0:
                ratios[r["genus"]].append(cr / h)

    print("%-16s %-12s %6s %6s %6s %6s | %6s %6s %6s %6s %6s  %s"
          % ("preset", "genus", "h m", "cr m", "cr/h", "n", "p5", "p10", "p50", "p90", "p95", "verdict"))
    failures = []
    with tempfile.TemporaryDirectory() as tmp:
        for name, (genus, path) in sorted(presets.items()):
            xs = sorted(ratios[genus])
            if not xs:
                print("%-16s %-12s not in Tallo" % (name, genus))
                continue
            subprocess.run([cli, path, "-o", tmp, "-f", "glb", "-l", "1", "-n", name], check=True,
                           stdout=subprocess.DEVNULL)
            lo, hi = glb_bounds(os.path.join(tmp, name + ".glb"))
            h, cr = hi[1], ((hi[0] - lo[0]) + (hi[2] - lo[2])) / 4
            ratio = cr / h
            p5, p95 = pct(xs, 0.05), pct(xs, 0.95)
            if len(xs) < MIN_N:
                verdict = "thin sample, no verdict"
            elif p5 <= ratio <= p95:
                verdict = "ok"
            else:
                verdict = "FAIL (outside p5-p95)"
                failures.append(name)
            print("%-16s %-12s %6.1f %6.2f %6.3f %6d | %6.3f %6.3f %6.3f %6.3f %6.3f  %s"
                  % (name, genus, h, cr, ratio, len(xs), p5, pct(xs, 0.1), pct(xs, 0.5), pct(xs, 0.9), p95, verdict))
    if failures:
        print("FAIL: crown radius / height outside the genus p5-p95: " + ", ".join(failures))
        return 1
    print("PASS")
    return 0


if __name__ == "__main__":
    sys.exit(main())
