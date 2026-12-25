#!/usr/bin/env python3
"""Convert Weber & Penn (1995, "Creation and Rendering of Realistic Trees", SIGGRAPH) tree parameters into
Mimea presets: presets/weber_penn/<species>.species.

Input: datasets/presets/weber_penn_presets.json (from the MIT weber-penn-py repository; where its numbers
came from is unverified). Usage:
    python3 -I scripts/weber_penn_to_mimea.py [path/to/weber_penn_presets.json]

W&P numbers stem levels like Mimea: 0 = trunk, n = order-n branches. W&P puts most per-level parameters on
the stem they describe (nDownAngle = angle of a level-n stem from its parent), while Mimea puts the child
COUNT, spacing and azimuth step on the parent ([levelN] branches/start/rotate) and the rest on the child.

Mapping (W&P -> Mimea)
  Scale, ScaleV            -> height, height_var (ScaleV capped at 0.5*Scale: Mimea draws height uniformly
                              in height +- var, and W&P's CA Black Oak would otherwise reach 0 m)
  0Length, 0LengthV        -> [level0] length, length_var
  Ratio, 0Scale, RatioPower
                           -> base_radius = Scale * 0Length * Ratio * 0Scale (W&P: radius_trunk =
                              length_trunk * Ratio * 0Scale). Children: W&P radius_child = radius_parent *
                              (len_child/len_parent)^RatioPower; Mimea radius_child = radius_parent *
                              radius_ratio * sqrt(len_child/len_parent), so
                              [levelN] radius_ratio = nLength^(RatioPower - 0.5), evaluated at nLength
                              (both are capped by the parent radius at the attach point).
  Flare                    -> flare (W&P: exponential swell over the bottom 1/8 of the trunk; Mimea: quadratic
                              over the bottom 10%. Same peak value, slightly different profile.)
  Levels                   -> levels (both: stem orders, leaves on the last one)
  Shape                    -> crown_shape: Mimea's envelope closest (least squares over the crown) to W&P's
                              ShapeRatio. 0 conical, 1 spherical, 3 cylindrical and 4 tapered cylindrical have
                              exact Mimea equivalents; 2 hemispherical, 5 flame (W&P's peaks 30% up the crown,
                              Mimea's 70%), 6 inverse conical and 7 tend flame are approximated; 8 envelope
                              (pruning) is treated as cylindrical.
  BaseSize                 -> [level0] start (W&P: no branches below BaseSize of the trunk)
  nBranches                -> [level(n-1)] branches (count of level-n children per parent)
                              W&P spreads level >= 2 children over the whole parent: [levelN>=1] start = 0
  nRotate, nRotateV        -> [level(n-1)] rotate, rotate_var (Mimea reads the azimuth step on the parent)
  nDownAngle, nDownAngleV  -> [levelN] down_angle, down_angle_var
  nLength, nLengthV        -> [levelN] length, length_var (fraction of parent length in both)
  nCurve                   -> [levelN] curve (total bend along the stem in both)
  nCurveV, nCurveRes       -> [levelN] wobble = |nCurveV| / nCurveRes. W&P adds a random bend of up to
                              +-nCurveV/nCurveRes at EVERY segment, which is exactly Mimea's wobble. (Mapping it
                              to curve_var instead bends the whole stem by up to +-nCurveV: the willow trunk,
                              0CurveV = 120, then lay almost flat.) curve_var stays 0.
  nCurveRes                -> [levelN] segments
  nTaper                   -> [levelN] taper (clamped to [0, 1])
  AttractionUp             -> [levelN>=2] gravity = -AttractionUp * 90 deg, clamped to [-180, 180]. W&P bends
                              level >= 2 stems up by AttractionUp * declination (radians) in total; for a
                              horizontal stem the declination is 90 deg. Negative AttractionUp (weeping) bends
                              down, which Mimea's gravity does with a positive value.
  Leaves                   -> leaves_per_stem; leaves are spread over the whole stem (leaf_start = 0)
  LeafScale, LeafScaleX    -> leaf_size, leaf_aspect; leaf_size_var = 0 (W&P has no leaf size variation)
  LeafShape 0 (ellipse)    -> leaf_shape = 1 (ellipse)
  (Levels)DownAngle        -> leaf_down_angle (W&P places leaves like one more stem level; Levels = 4 has no
                              level-4 angle in the input, so Mimea's default is kept)

Budget (Mimea verify: <= 150k LOD0 triangles, <= 500 ms). W&P counts are for offline rendering, so:
  - segments: levels >= 2 use at most SEG_CAP segments (nCurveRes is also W&P's render-quality knob);
  - stems: when the last stem level would have more than STEM_CAP stems, the deepest branches count is cut
    (then the next one up). The plant gets fewer, not denser, twigs;
  - leaves: when the plant would have more than LEAF_CAP leaves, leaves_per_stem is scaled by
    q = LEAF_CAP / leaves and leaf_size by 1 / sqrt(q), W&P's own LeafQuality rule (same leaf area), but
    leaf_size grows at most 2x (q floored at 0.25 for the size): below that the foliage gets thinner.
  Every change is written as a comment line into the generated preset.

Not mapped (Mimea has no equivalent, or the value cannot be expressed)
  0ScaleV                  random trunk radius scale (all 0 here)
  nSegSplits, nSplitAngle, nSplitAngleV, 0BaseSplits
                           dichotomous stem splitting / clones. Mimea `trunks` start at the ground and each
                           carries the full branch count, so base splits are NOT mapped to trunks (it would
                           triple the crown).
  nCurveBack               S-shaped stems
  nCurveV < 0              W&P helical stems: only |nCurveV| is used (as wobble)
  nDownAngleV < 0          W&P: angle varies with position along the parent (lower = steeper). Mimea has no
                           positional down angle: |nDownAngleV| becomes random variation.
  nRotate < 0              W&P: alternating left/right placement. Mapped to a spiral of step |nRotate|.
  nTaper > 1               W&P spherical end / periodic (knobbly) taper
  W&P child length rule    level >= 2 children shrink toward the parent tip (len_parent - 0.6 * offset);
                           Mimea uses one fraction of the parent length everywhere
  Lobes, LobeDepth         lobed trunk cross-section (Mimea `ribs` would rib every stem)
  PruneRatio, PruneWidth, PruneWidthPeak, PrunePowerLow, PrunePowerHigh
                           pruning envelope
  LeafShape != 0           other W&P leaf outlines (none used in the input)
  Leaves < 0               W&P leaf fans
  colours / textures       W&P has none: Mimea defaults (untextured bark and ellipse leaves)
"""
import json
import math
import os
import re
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
OUT = os.path.join(ROOT, "presets", "weber_penn")
SRC = os.path.join(ROOT, "datasets", "presets", "weber_penn_presets.json")

STEM_CAP = 2500   # last-level stems; tuned so every preset passes `mimea verify`
LEAF_CAP = 12000  # leaves
SEG_CAP = 4       # segments on levels >= 2

# Category per input species: must be a category Mimea already uses (presets/README.md). Unknown = error.
CATEGORY = {"Quaking Aspen": "Broadleaf Trees", "Black Tupelo": "Broadleaf Trees",
            "Weeping Willow": "Broadleaf Trees", "CA Black Oak": "Broadleaf Trees"}

# W&P ShapeRatio(shape, r): r = 1 at the crown base, 0 at the top.
WP_SHAPE = {
    0: lambda r: 0.2 + 0.8 * r,
    1: lambda r: 0.2 + 0.8 * math.sin(math.pi * r),
    2: lambda r: 0.2 + 0.8 * math.sin(0.5 * math.pi * r),
    3: lambda r: 1.0,
    4: lambda r: 0.5 + 0.5 * r,
    5: lambda r: r / 0.7 if r <= 0.7 else (1 - r) / 0.3,
    6: lambda r: 1 - 0.8 * r,
    7: lambda r: 0.5 + 0.5 * r / 0.7 if r <= 0.7 else 0.5 + 0.5 * (1 - r) / 0.3,
    8: lambda r: 1.0,  # envelope: pruning shapes the crown, not ShapeRatio
}
# Mimea crown_shape(t) from src/generator.cpp: t = 0 at the crown base, 1 at the top.
MIMEA_SHAPE = {
    0: lambda t: 0.2 + 0.8 * (1 - t),
    1: lambda t: 0.2 + 0.8 * math.sin(math.pi * t),
    2: lambda t: 1.0,
    3: lambda t: 0.5 + 0.5 * (1 - t),
    4: lambda t: t / 0.7 if t <= 0.7 else (1 - t) / 0.3,
    5: lambda t: 0.3 + 0.7 * t,
}


def nearest_shape(wp):
    ts = [i / 100 for i in range(101)]
    err = {m: sum((f(t) - WP_SHAPE[wp](1 - t)) ** 2 for t in ts) for m, f in MIMEA_SHAPE.items()}
    return min(err, key=err.get)


def num(v):
    return ("%.4f" % v).rstrip("0").rstrip(".") if isinstance(v, float) else str(v)


def convert(common, p):
    notes = []
    levels = int(p["Levels"])
    g = {"name": re.sub(r"[^a-z0-9]+", "_", common.lower()).strip("_"), "seed": 1}
    scale, scale_v = p["Scale"], p["ScaleV"]
    if scale_v > 0.5 * scale:
        notes.append("height_var clamped: ScaleV %s > 0.5 * Scale" % num(scale_v))
        scale_v = 0.5 * scale
    g["height"], g["height_var"] = float(scale), float(scale_v)
    g["base_radius"] = float(scale * p["0Length"] * p["Ratio"] * p["0Scale"])
    g["flare"] = float(p["Flare"])
    g["levels"] = levels
    g["crown_shape"] = nearest_shape(p["Shape"])
    if p["Shape"] not in (0, 1, 3, 4):
        notes.append("W&P Shape %d approximated by crown_shape %d" % (p["Shape"], g["crown_shape"]))

    lv = [dict() for _ in range(levels)]
    for n in range(levels):
        L = lv[n]
        L["length"], L["length_var"] = float(p["%dLength" % n]), float(p["%dLengthV" % n])
        L["segments"] = max(1, min(64 if n < 2 else SEG_CAP, int(p["%dCurveRes" % n])))
        if L["segments"] < p["%dCurveRes" % n]:
            notes.append("level%d segments %d -> %d" % (n, p["%dCurveRes" % n], L["segments"]))
        L["taper"] = float(min(1.0, max(0.0, p["%dTaper" % n])))
        if p["%dTaper" % n] > 1:
            notes.append("level%d taper %s > 1 clamped to 1" % (n, num(p["%dTaper" % n])))
        L["curve"] = float(p["%dCurve" % n])
        L["wobble"] = float(abs(p["%dCurveV" % n]) / max(1, p["%dCurveRes" % n]))
        if n == 0:
            L["start"] = float(p["BaseSize"])
            continue
        L["start"] = 0.0
        L["down_angle"], L["down_angle_var"] = float(p["%dDownAngle" % n]), float(abs(p["%dDownAngleV" % n]))
        L["radius_ratio"] = float(p["%dLength" % n] ** (p["RatioPower"] - 0.5))
        if n >= 2:
            L["gravity"] = float(max(-180.0, min(180.0, -p["AttractionUp"] * 90.0)))
            if abs(p["AttractionUp"] * 90.0) > 180:
                notes.append("level%d gravity clamped to %s (AttractionUp %s)" % (n, num(L["gravity"]), num(p["AttractionUp"])))
        lv[n - 1]["branches"] = int(p["%dBranches" % n])
        lv[n - 1]["rotate"], lv[n - 1]["rotate_var"] = float(abs(p["%dRotate" % n])), float(p["%dRotateV" % n])

    leaves = abs(int(p["Leaves"]))
    leaf_size = float(p["LeafScale"])
    # Budget: segments (above), stems, then leaves (see header).
    counts = [lv[n]["branches"] for n in range(levels - 1)]
    total = math.prod(counts)
    n = levels - 2
    while total > STEM_CAP and n >= 0:
        keep = max(1, int(counts[n] * STEM_CAP / total))
        if keep < counts[n]:
            notes.append("level%d branches %d -> %d (stem budget)" % (n, counts[n], keep))
            counts[n] = keep
        total, n = math.prod(counts), n - 1
    for i, c in enumerate(counts):
        lv[i]["branches"] = c
    if total * leaves > LEAF_CAP:
        new = max(1, LEAF_CAP // total)
        grow = 1 / math.sqrt(max(0.25, new / leaves))
        notes.append("leaf quality: leaves_per_stem %d -> %d, leaf_size %s -> %s"
                     % (leaves, new, num(leaf_size), num(leaf_size * grow)))
        leaves, leaf_size = new, leaf_size * grow
    g.update(leaves_per_stem=leaves, leaf_start=0.0, leaf_size=leaf_size, leaf_size_var=0.0,
             leaf_aspect=float(p["LeafScaleX"]), leaf_shape=1)
    if "%dDownAngle" % levels in p:
        g["leaf_down_angle"] = float(p["%dDownAngle" % levels])
    else:
        notes.append("no %dDownAngle for the leaves: Mimea default leaf_down_angle" % levels)
    if p["LeafShape"] != 0:
        notes.append("LeafShape %d not mapped (ellipse used)" % p["LeafShape"])

    head = ["# %s: %s (Weber & Penn 1995 parameters, via weber-penn-py; provenance unverified). "
            "Generated by scripts/weber_penn_to_mimea.py." % (CATEGORY[common], common),
            "# Mapping and unmapped parameters: see the script header. Do not hand-edit; re-run the script."]
    head += ["# " + s for s in notes]
    body = ["%s = %s" % (k, num(v)) for k, v in g.items()]
    for n, L in enumerate(lv):
        body += ["", "[level%d]" % n] + ["%s = %s" % (k, num(v)) for k, v in L.items()]
    return g["name"], "\n".join(head + body) + "\n", notes


def main():
    src = sys.argv[1] if len(sys.argv) > 1 else SRC
    with open(src) as f:
        data = json.load(f)
    os.makedirs(OUT, exist_ok=True)
    for common, p in data.items():
        name, text, notes = convert(common, p)
        if name == "weeping_willow":  # the catalog has one too: plants in one export folder need different names
            text = text.replace("name = weeping_willow\n", "name = weeping_willow_wp\n", 1)
        with open(os.path.join(OUT, name + ".species"), "w") as f:
            f.write(text)
        print("%-16s %s" % (name, "; ".join(notes) or "no clamps"))


if __name__ == "__main__":
    main()
