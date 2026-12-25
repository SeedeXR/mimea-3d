#!/usr/bin/env python3
"""Generate presets/catalog/*.species: one clean-room Mimea preset for every entry of the e-on/Bentley
PlantCatalog (2019.1-2023.3, 187 entries, inventory from e-on's public species lists and release posts).

Clean room: only the species NAME, category and variant label are taken from the catalog listing.
Shapes come from Mimea archetype presets; sizes come from the Tallo database (CC-BY-4.0) when the
species or genus is measured there, otherwise from the value in this table (marked hand-tuned).
Nothing is derived from PlantFactory files.

Usage: python3 -I scripts/make_catalog.py        (needs datasets/traits/Tallo.csv for calibration)
Writes presets/catalog/*.species and presets/catalog/INDEX.md (coverage table).
"""
import collections
import copy
import csv
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import texture_rules  # noqa: E402

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
PRESETS = os.path.join(ROOT, "presets")
OUT = os.path.join(PRESETS, "catalog")
TALLO = os.path.join(ROOT, "datasets", "traits", "Tallo.csv")
ATLAS = "textures/leaves/LeafSet024_1K-JPG/LeafSet024.png"

# ---------------------------------------------------------------- preset I/O
def load(name):
    g, lv, sec = collections.OrderedDict(), collections.OrderedDict(), None
    for line in open(os.path.join(PRESETS, name + ".species")):
        line = line.split("#")[0].strip()
        if not line:
            continue
        m = re.match(r"\[level(\d)\]", line)
        if m:
            sec = int(m.group(1))
            lv.setdefault(sec, collections.OrderedDict())
            continue
        k, v = (x.strip() for x in line.split("=", 1))
        (g if sec is None else lv[sec])[k] = v
    return {"g": g, "lv": lv}


def save(path, header, p):
    lines = ["# " + h for h in header]
    lines += [f"{k} = {v}" for k, v in p["g"].items()]
    for i in sorted(p["lv"]):
        lines += ["", f"[level{i}]"] + [f"{k} = {v}" for k, v in p["lv"][i].items()]
    open(path, "w").write("\n".join(lines) + "\n")


def num(p, k, default, level=None):
    d = p["g"] if level is None else p["lv"].get(level, {})
    return float(d.get(k, default))


def setv(p, k, v, level=None):
    if isinstance(v, float):
        v = f"{v:.4g}"
    if level is None:
        p["g"][k] = str(v)
    else:
        p["lv"].setdefault(level, collections.OrderedDict())[k] = str(v)

# ---------------------------------------------------------------- Tallo calibration
def tallo_index():
    sp, ge = collections.defaultdict(list), collections.defaultdict(list)
    if not os.path.exists(TALLO):
        return sp, ge
    with open(TALLO, newline="", encoding="utf-8", errors="replace") as f:
        for r in csv.DictReader(f):
            if r["height_outlier"] == "Y":
                continue
            try:
                h, d = float(r["height_m"]), float(r["stem_diameter_cm"])
            except ValueError:
                continue
            sp[r["species"]].append((h, d))
            ge[r["genus"]].append((h, d))
    return sp, ge


def p90(v, i):
    return sorted(x[i] for x in v)[int(0.9 * (len(v) - 1))]


def calibrate(p, sci, sp, ge, fallback_h, no_tallo=False):
    binomial = " ".join(re.sub(r"\bx\b", " ", sci).split()[:2])
    genus = binomial.split()[0] if binomial else ""
    cultivar = "'" in sci or " var " in f" {sci} "  # garden forms differ from wild trees: never Tallo
    if not cultivar and not no_tallo and binomial in sp and len(sp[binomial]) >= 10:
        v, src = sp[binomial], f"Tallo species p90 (n={len(sp[binomial])})"
    elif fallback_h:  # the table's height beats a genus average (genera mix shrubs and trees)
        return f"height {fallback_h} m hand-tuned" + (" (cultivar)" if cultivar else "")
    elif genus in ge and len(ge[genus]) >= 10 and not cultivar:
        v, src = ge[genus], f"Tallo genus {genus} p90 (n={len(ge[genus])})"
    else:
        return f"height {fallback_h} m hand-tuned (not in Tallo)" if fallback_h else "archetype size"
    h, dbh = p90(v, 0), p90(v, 1)
    setv(p, "height", round(h, 1))
    setv(p, "height_var", round(0.1 * h, 2))
    setv(p, "base_radius", round(dbh / 200.0, 3))
    return f"height {h:.1f} m, DBH {dbh:.0f} cm: {src}"

# ---------------------------------------------------------------- variants
def grey(c, f=0.55):
    r, g, b = (float(x) for x in c.split())
    m = (r + g + b) / 3
    return f"{r + (m - r) * f:.3g} {g + (m - g) * f:.3g} {b + (m - b) * f:.3g}"


def leafless(p):
    for k in ("leaves_per_stem", "basal_leaves", "flower_petals", "fruits_per_stem"):
        setv(p, k, 0)
    if p["g"].get("trunks") == "0":  # rosette-only plants keep a few dead leaves
        setv(p, "basal_leaves", 6)


def v_forest(p):
    # Forest-grown: taller, narrower crown, and a clear lower trunk. The shaded lower limbs are not removed but
    # self-pruned: they remain as short dead stubs (break_below), as on real forest-grown trunks.
    setv(p, "height", num(p, "height", 10) * 1.1)
    crown_base = min(0.8, num(p, "start", 0.2, 0) + 0.25)
    setv(p, "length", num(p, "length", 0.5, 1) * 0.75, 1)
    setv(p, "break_chance", 0.85, 1)
    setv(p, "break_below", f"{crown_base:.3g}", 1)
    setv(p, "break_at", 0.12, 1)


def v_urban(p):
    setv(p, "height", num(p, "height", 10) * 0.8)
    setv(p, "start", max(0.4, num(p, "start", 0.2, 0)), 0)
    setv(p, "length", num(p, "length", 0.5, 1) * 0.8, 1)


def v_dead(p):
    leafless(p)
    setv(p, "bark_color", grey(p["g"].get("bark_color", "0.3 0.22 0.16")))
    p["g"].pop("bark_texture", None)
    for i in p["lv"]:
        if i > 0:  # broken, twisted branches; the trunk stays upright
            setv(p, "wobble", num(p, "wobble", 0, i) + 6, i)
            setv(p, "length", num(p, "length", 0.5, i) * 0.8, i)
            # Snags shed fine twigs first, then larger limbs: outer orders snap more often.
            setv(p, "break_chance", max(num(p, "break_chance", 0, i), 0.2 if i == 1 else 0.4), i)


def v_colonised(p):  # moss / lichen: mossy CC0 bark set plus a green tint
    for k, v in BARK("Bark013").items():
        setv(p, k, v)
    r, g, b = (float(x) for x in p["g"].get("bark_color", "0.3 0.22 0.16").split())
    setv(p, "bark_color", f"{r * 0.8:.3g} {min(1, g * 1.15 + 0.05):.3g} {b * 0.8:.3g}")


def v_seedling(p):
    p["g"].pop("roots", None)  # young plants have no surface roots
    for i in p["lv"]:  # young plants have no snapped limbs
        p["lv"][i].pop("break_chance", None)
        p["lv"][i].pop("break_at", None)
    setv(p, "height", 0.4)
    setv(p, "height_var", 0.08)
    setv(p, "base_radius", 0.005)
    setv(p, "levels", min(2, int(num(p, "levels", 3))))
    setv(p, "trunks", 1 if int(num(p, "trunks", 1)) > 0 else 0)
    setv(p, "branches", min(5, int(num(p, "branches", 0, 0))), 0)
    p["g"].pop("prop_roots", None)
    setv(p, "fruits_per_stem", 0)
    # A 40 cm seedling cannot carry the parent tree's 0.5-0.8 m spray cards.
    setv(p, "leaf_size", round(min(num(p, "leaf_size", 0.1), 0.08), 3))
    setv(p, "leaf_cross", 0)


def v_juvenile(p):
    p["g"].pop("roots", None)  # young plants have no surface roots
    setv(p, "height", num(p, "height", 10) * 0.3)
    setv(p, "base_radius", num(p, "base_radius", 0.2) * 0.25)
    setv(p, "levels", max(2, int(num(p, "levels", 3)) - 1))
    setv(p, "fruits_per_stem", 0)


def v_pollarded(p):
    setv(p, "height", num(p, "height", 10) * 0.45)
    setv(p, "crown_shape", 2)
    setv(p, "levels", 3)
    setv(p, "start", 0.92, 0)
    setv(p, "branches", 26, 0)
    setv(p, "length", 1.1, 1)
    setv(p, "down_angle", 25, 1)
    setv(p, "gravity", 15, 1)
    setv(p, "taper", 0.6, 0)


def v_uprooted(p):
    v_dead(p)
    setv(p, "trunks", 1)
    setv(p, "trunk_spread", 86)


def v_branch(p, dead=False):
    p["g"].pop("roots", None)  # a cut branch has no root system
    setv(p, "height", round(num(p, "height", 10) * 0.25, 2))
    setv(p, "base_radius", num(p, "base_radius", 0.2) * 0.2)
    setv(p, "trunks", 1)
    setv(p, "trunk_spread", 84)
    setv(p, "levels", max(1, int(num(p, "levels", 3)) - 1))
    for k in ("flare", "trunk_bulge"):
        p["g"].pop(k, None)
    if dead:
        v_dead(p)


def v_litter(p, needles=False):
    size = num(p, "leaf_size", 0.12)
    for k in [k for k in p["g"] if k.startswith(("fruit", "flower", "prop_root", "trunk_bulge"))]:
        p["g"].pop(k)
    p["lv"].clear()
    setv(p, "trunks", 0)
    setv(p, "base_radius", 0.05)
    setv(p, "basal_leaves", 400)
    setv(p, "basal_angle", 88)
    setv(p, "basal_spread", 1.5)
    setv(p, "basal_leaf_size", max(size, 0.05))
    setv(p, "leaf_bend", 0)
    setv(p, "leaf_color", "0.45 0.32 0.17")
    setv(p, "leaf_cross", 0)  # litter lies flat: single cards
    if "eztree" in p["g"].get("leaf_texture", ""):  # whole sprays make poor litter: single leaves from the atlas
        p["g"].update({"leaf_texture": ATLAS, "leaf_atlas_cols": "3", "leaf_atlas_rows": "3", "leaf_aspect": "1"})
        setv(p, "basal_leaf_size", min(num(p, "basal_leaf_size", 0.1), 0.14))
    if needles:
        p["g"].pop("leaf_texture", None)
        setv(p, "leaf_shape", 2)
        setv(p, "leaf_aspect", 0.03)
        setv(p, "leaf_segments", 2)
        setv(p, "basal_leaf_size", 0.15 if needles == "long" else 0.05)
        setv(p, "basal_leaves", 500)


VARIANTS = {
    "lone": lambda p: None, "forest": v_forest, "urban": v_urban, "dead": v_dead,
    "dead forest": lambda p: (v_dead(p), v_forest(p)), "dead lone": v_dead,
    "dead colonised": lambda p: (v_dead(p), v_colonised(p)),
    "forest colonised": lambda p: (v_forest(p), v_colonised(p)),
    "seedling": v_seedling, "seedlings": v_seedling, "juvenile": v_juvenile, "pollarded": v_pollarded,
    "uprooted": v_uprooted, "branch": v_branch, "dead branch": lambda p: v_branch(p, True),
    "leaf litter": v_litter,
}

# ---------------------------------------------------------------- taxa
# slug: (archetype, fallback height or None, {global overrides}, {level: {overrides}})
BROAD = dict(leaf_shape=0, leaf_segments=1, leaf_aspect=1, leaf_texture=ATLAS, leaf_atlas_cols=3, leaf_atlas_rows=3,
             leaf_cross=1, leaf_normal_round=0.5)
SPRAY = lambda img, size, n: dict(leaf_shape=0, leaf_segments=1, leaf_aspect=1, leaf_texture=f"textures/leaves/eztree/{img}.png",
                                  leaf_atlas_cols=1, leaf_atlas_rows=1, leaf_size=size, leaves_per_stem=n, leaf_cross=1, leaf_normal_round=0.5)
BARK = lambda b: dict(bark_texture=f"textures/bark/{b}_1K-JPG/{b}_1K-JPG_Color.jpg", bark_normal=f"textures/bark/{b}_1K-JPG/{b}_1K-JPG_NormalGL.jpg",
                      bark_roughness=f"textures/bark/{b}_1K-JPG/{b}_1K-JPG_Roughness.jpg")
FLOWERS = lambda color, petals=6, size=0.02, cup=60, chance=0.5: dict(flower_petals=petals, flower_size=size, flower_cup=cup, flower_chance=chance, flower_color=color)
FRUIT = lambda color, size, elong=1.0, hang=0.05, level=-1, n=2: dict(fruits_per_stem=n, fruit_size=size, fruit_elong=elong, fruit_hang=hang, fruit_color=color, fruit_level=level)
COLUMNAR = ({"crown_shape": 2}, {1: dict(down_angle=12, down_angle_var=5, length=0.3)})

OLIVE_SPRAY = {"leaf_shape": 0, "leaf_size": 0.3, "leaf_aspect": 0.6, "leaf_texture": "", "leaf_gen": 1, "leaf_outline": 12,
               "needle_length": 0.22, "needle_angle": 50, "leaf_veins": 4, "leaf_atlas_cols": 2, "leaf_atlas_rows": 2,
               "leaf_color": "0.30 0.36 0.24", "leaf_back": 1, "leaf_back_color": "0.62 0.64 0.56"}
T = {
    # Broadleaf trees
    "adansonia_digitata": ("baobab", None, {}, {}),
    "populus_nigra": ("maple", 25, {**BROAD, "crown_shape": 1, "bark_color": "0.35 0.32 0.28"}, {}),
    "populus_nigra_italica": ("maple", 25, {**BROAD, **COLUMNAR[0]}, COLUMNAR[1]),
    "jacaranda_mimosifolia": ("umbrella_thorn", 12, {**SPRAY("ash", 0.45, 5), "crown_flatten": 0.4, "leaf_color": "0.32 0.46 0.20",
                              **FLOWERS("0.58 0.45 0.88", 6, 0.13, 40, 0.9), "flowers_per_stem": 14, **BARK("Bark002")},
                              {2: dict(break_chance=0)}),  # cultivated: no browsing damage from the umbrella-thorn archetype
    "melia_azedarach": ("mango", 12, {**BROAD, "leaves_per_stem": 18, **FRUIT("0.85 0.75 0.40", 0.008, 1.0, 0.03, 2, 3)}, {}),
    "koelreuteria_bipinnata": ("mango", 12, {**BROAD, "leaves_per_stem": 18, "crown_shape": 1, **FRUIT("0.85 0.40 0.35", 0.025, 1.3, 0.04, 2, 3)}, {}),
    "quercus_palustris_green_pillar": ("oak", 18, {**COLUMNAR[0]}, COLUMNAR[1]),
    "ficus_carica": ("cashew", 6, {**BROAD, "leaf_size": 0.4, **FRUIT("0.35 0.25 0.35", 0.025, 1.3, 0.02)}, {}),
    "aesculus_pavia": ("maple", 6, {**BROAD, **FLOWERS("0.85 0.15 0.15", 8, 0.06, 12, 0.6)}, {}),
    "quercus_robur": ("oak", None, {}, {}),
    "plumeria_rubra": ("candelabra_euphorbia", 6, {"ribs": 0, "leaves_per_stem": 12, "leaf_start": 0.85, "leaf_size": 0.3, "leaf_aspect": 0.3,
                       "leaf_shape": 1, "leaf_segments": 3, "leaf_color": "0.22 0.40 0.14", "bark_color": "0.50 0.48 0.42",
                       **FLOWERS("0.95 0.55 0.70", 5, 0.04, 70, 1.0)}, {1: dict(gravity=-80)}),
    "bauhinia_blakeana": ("mango", 10, {**BROAD, **FLOWERS("0.75 0.15 0.45", 5, 0.06, 60, 0.5)}, {}),
    "citrus_limon": ("cashew", 5, {**BROAD, "crown_shape": 1, **FRUIT("0.95 0.85 0.20", 0.04, 1.3, 0.02, -1, 1)}, {}),
    "eucalyptus_viminalis": ("fever_tree", 35, {**BROAD, **BARK("Bark004"), "bark_tint": "1.0 0.97 0.9", "leaf_size": 0.32, "leaves_per_stem": 60,
                             "leaf_start": 0.45, "leaf_down_angle": 105, "leaf_tint": "0.78 0.92 0.82", "leaf_color": "0.42 0.52 0.42"},
                             {0: dict(wobble=6), 1: dict(wobble=16, length_var=0.25)}),
    "quercus_rubra": ("oak", None, {}, {}),
    # Olive: dense twiggy evergreen crown of small narrow leaves (dark grey-green above, silvery beneath), drawn as
    # leafy-spray cards (outline 12: twigs with opposite leaves): thousands of leaves at a game-asset budget.
    "olea_europaea": ("cashew", 8, {**OLIVE_SPRAY, "leaves_per_stem": 10,
                      "bark_color": "0.45 0.42 0.38", **FRUIT("0.25 0.25 0.12", 0.012, 1.3, 0.02, -1, 2)},
                      {0: dict(wobble=14), 1: dict(wobble=18, branches=12)}),
    "olea_europaea_ornamental": ("cashew", 4, {**OLIVE_SPRAY, "leaves_per_stem": 10, "crown_shape": 1}, {0: dict(wobble=20, length=0.6)}),
    "aesculus_carnea": ("maple", 15, {**BROAD, **FLOWERS("0.90 0.35 0.40", 8, 0.08, 10, 0.6)}, {}),
    "eucalyptus_camaldulensis": ("fever_tree", 30, {"crown_shape": 1, **BROAD, **BARK("Bark004"), "bark_tint": "1.0 0.97 0.9", "leaf_size": 0.32, "leaves_per_stem": 60,
                             "leaf_start": 0.45, "leaf_down_angle": 105, "leaf_tint": "0.78 0.92 0.82", "leaf_color": "0.42 0.52 0.42"},
                             {0: dict(wobble=6), 1: dict(wobble=16, length_var=0.25)}),
    "delonix_regia": ("umbrella_thorn", 12, {**SPRAY("ash", 0.55, 12), "crown_flatten": 0.7, "leaf_color": "0.30 0.46 0.18",
                      **FLOWERS("0.92 0.18 0.08", 6, 0.1, 70, 0.95), "flowers_per_stem": 6, **BARK("Bark001")},
                      {2: dict(break_chance=0)}),  # cultivated: no browsing damage from the umbrella-thorn archetype
    "eucalyptus_pauciflora": ("fever_tree", 12, {"trunks": 3, "trunk_spread": 25, **BROAD, **BARK("Bark004"), "bark_tint": "1.0 0.97 0.9", "leaf_size": 0.32, "leaves_per_stem": 60,
                             "leaf_start": 0.45, "leaf_down_angle": 105, "leaf_tint": "0.78 0.92 0.82", "leaf_color": "0.42 0.52 0.42"},
                             {0: dict(wobble=14, curve=30)}),
    "citrus_aurantium": ("cashew", 7, {**BROAD, "leaf_size": 0.3, "leaves_per_stem": 70, "crown_shape": 1, **FRUIT("0.95 0.55 0.10", 0.04, 1.0, 0.02, -1, 1)}, {}),
    "vachellia_tortilis": ("umbrella_thorn", None, {}, {}),
    "salix_babylonica": ("willow", None, {}, {}),
    "salix_alba": ("willow", 20, {"crown_shape": 1}, {2: dict(gravity=30)}),
    "rhizophora": ("mango", 12, {**BROAD, "prop_roots": 14, "prop_root_height": 0.3, "flare": 0}, {}),
    # Bushes
    "plectranthus_scutellarioides": ("rose", 0.6, {"leaf_size": 0.08, "leaf_aspect": 0.7, "flower_petals": 0, "leaf_color": "0.25 0.50 0.18"}, {}),
    "rhododendron_ferrugineum": ("rose", 1.0, {"leaf_size": 0.04, "leaf_aspect": 0.35, **FLOWERS("0.85 0.25 0.45", 5, 0.015, 40, 0.8)}, {}),
    "vaccinium_myrtillus": ("rose", 0.4, {"leaf_size": 0.025, "flower_petals": 0, **FRUIT("0.15 0.15 0.35", 0.004, 1.0, 0.0)}, {}),
    "callistemon_laevis": ("rose", 3, {"leaf_size": 0.08, "leaf_aspect": 0.15, **FLOWERS("0.85 0.10 0.15", 24, 0.04, 85, 0.6)}, {}),
    "callistemon_rigidus": ("rose", 2.5, {"leaf_size": 0.07, "leaf_aspect": 0.12, **FLOWERS("0.80 0.08 0.12", 24, 0.035, 85, 0.6)}, {}),
    "loropetalum_chinense": ("rose", 1.5, {"leaf_color": "0.32 0.15 0.20", **FLOWERS("0.90 0.35 0.60", 4, 0.025, 30, 0.6)}, {}),
    "hibiscus_rosa_sinensis": ("rose", 2.5, {"leaf_size": 0.1, **FLOWERS("0.85 0.10 0.15", 5, 0.07, 60, 0.4)}, {}),
    "ixora_chinensis": ("rose", 1.2, {"leaf_size": 0.08, **FLOWERS("0.90 0.20 0.15", 12, 0.02, 60, 0.7)}, {}),
    "calluna_vulgaris": ("lavender", 0.5, {"flower_size": 0.06, "flower_cup": 10}, {}),
    "callistemon_viminalis_little_john": ("rose", 0.9, {"leaf_size": 0.05, "leaf_aspect": 0.15, **FLOWERS("0.85 0.10 0.15", 24, 0.03, 85, 0.7)}, {}),
    "tamarix_gallica": ("rose", 4, {"leaf_size": 0.03, "leaf_aspect": 0.1, **FLOWERS("0.95 0.70 0.80", 20, 0.04, 15, 0.7)}, {}),
    "duranta_repens": ("rose", 2.5, {**FLOWERS("0.55 0.45 0.85", 5, 0.012, 60, 0.6), **FRUIT("0.95 0.70 0.10", 0.006, 1.0, 0.03)}, {}),
    "rhododendron_maximum": ("rose", 3, {"leaf_size": 0.15, "leaf_aspect": 0.3, **FLOWERS("0.95 0.85 0.90", 5, 0.03, 50, 0.6)}, {}),
    "hedera_helix_erecta": ("rose", 1.0, {"leaf_size": 0.06, "leaf_aspect": 0.9, "leaf_color": "0.15 0.32 0.12", "flower_petals": 0}, {}),
    "brugmansia_insignis": ("rose", 3.5, {"leaf_size": 0.2, **FLOWERS("0.95 0.85 0.75", 5, 0.15, 15, 0.5)}, {}),
    "choisya_ternata": ("rose", 2, {"leaf_size": 0.06, **FLOWERS("0.98 0.98 0.95", 5, 0.015, 70, 0.6)}, {}),
    "rhododendron_catawbiense": ("rose", 2.5, {"leaf_size": 0.12, "leaf_aspect": 0.35, **FLOWERS("0.70 0.35 0.75", 5, 0.03, 50, 0.6)}, {}),
    "rhododendron_boule_de_neige": ("rose", 1.5, {"leaf_size": 0.1, "leaf_aspect": 0.35, **FLOWERS("0.98 0.98 0.98", 5, 0.03, 50, 0.7)}, {}),
    "rhododendron_everestianum": ("rose", 2, {"leaf_size": 0.1, "leaf_aspect": 0.35, **FLOWERS("0.75 0.55 0.85", 5, 0.03, 50, 0.7)}, {}),
    "rhododendron_nova_zembla": ("rose", 2, {"leaf_size": 0.1, "leaf_aspect": 0.35, **FLOWERS("0.80 0.10 0.15", 5, 0.03, 50, 0.7)}, {}),
    "salix_elaeagnos": ("rose", 4, {"leaf_size": 0.1, "leaf_aspect": 0.1, "leaf_color": "0.45 0.55 0.42", "flower_petals": 0}, {}),
    "erica_carnea": ("lavender", 0.3, {"flower_size": 0.04, "flower_cup": 10, "trunk_spread": 45}, {}),
    "malvaviscus_penduliflorus": ("rose", 2.5, {"leaf_size": 0.1, **FLOWERS("0.85 0.10 0.10", 5, 0.05, 15, 0.5)}, {}),
    "lupinus_arboreus": ("rose", 1.5, {"leaf_size": 0.04, **FLOWERS("0.95 0.85 0.20", 16, 0.08, 8, 0.6)}, {}),
    # Climbers / ground covers
    "hedera_helix_wall": ("ivy", None, {}, {}),
    "hedera_helix_ground": ("clover", 1.0, {"leaf_size": 0.06, "leaf_color": "0.15 0.32 0.12", "flower_petals": 0, "leaves_per_stem": 6, "leaf_start": 0.6}, {}),
    "arachis_duranensis": ("clover", 0.5, {**FLOWERS("0.95 0.80 0.15", 4, 0.012, 70, 0.4)}, {}),
    # Coniferous
    "taxodium_distichum": ("spruce", 30, {"flare": 1.2, "leaf_color": "0.30 0.40 0.15"}, {0: dict(whorl=1)}),  # not whorled
    "picea_abies_nidiformis": ("spruce", 1.0, {"crown_shape": 2, "trunks": 7, "leaves_per_stem": 5, "trunk_spread": 60, "base_radius": 0.03, "crown_flatten": 0.5,
                               "crown_base": 0.3}, {0: dict(length=0.6)}),
    "picea_mariana": ("spruce", None, {"crown_shape": 4}, {1: dict(length=0.18)}),
    "picea_mariana_ericoides": ("spruce", 0.8, {"crown_shape": 1, "trunks": 4, "trunk_spread": 40, "base_radius": 0.03, "leaf_color": "0.35 0.45 0.50"}, {}),
    "picea_pungens": ("spruce", None, {"leaf_color": "0.38 0.50 0.55"}, {}),
    "picea_pungens_glauca_globosa": ("spruce", 1.2, {"crown_shape": 1, "base_radius": 0.05, "leaf_color": "0.40 0.55 0.62"}, {1: dict(length=0.5)}),
    "picea_pungens_koster": ("spruce", 12, {"leaf_color": "0.42 0.56 0.65"}, {}),
    "pinus_contorta": ("pine", None, {"crown_shape": 4}, {0: dict(start=0.55), 1: dict(length=0.18)}),
    "pinus_ponderosa": ("pine", None, {"crown_shape": 1, "bark_color": "0.55 0.35 0.22"}, {0: dict(start=0.55)}),
    "picea_engelmannii": ("spruce", None, {}, {}),
    "sequoiadendron_giganteum": ("spruce", 50, {"base_radius": 1.6, "flare": 0.9, "bark_tile": 2.5, "bark_color": "0.55 0.30 0.20", "leaf_color": "0.25 0.40 0.18"}, {0: dict(start=0.35, whorl=1)}),  # irregular, not whorled
    "pinus_jeffreyi": ("pine", None, {"crown_shape": 1}, {0: dict(start=0.5)}),
    "pinus_pinaster": ("pine", None, {"crown_shape": 5}, {0: dict(start=0.6, wobble=6)}),
    "picea_abies_maxwellii": ("spruce", 0.8, {"crown_shape": 1, "trunks": 6, "leaves_per_stem": 5, "trunk_spread": 50, "base_radius": 0.03}, {0: dict(length=0.6)}),
    "tsuga_mertensiana": ("spruce", 25, {"leaf_color": "0.25 0.38 0.30"}, {0: dict(whorl=1), 1: dict(gravity=40)}),
    "picea_abies": ("spruce", None, {}, {}),
    "pinus_elliottii": ("pine", None, {"crown_shape": 1}, {0: dict(start=0.6)}),
    "thuja_plicata": ("spruce", 35, {"leaf_color": "0.22 0.38 0.18", "flare": 0.6}, {0: dict(whorl=1), 1: dict(gravity=35)}),
    # Grasses & weeds
    "festuca_glauca": ("grass", None, {"basal_leaf_size": 0.2, "basal_leaves": 90, "leaf_texture": "", "leaf_shape": 2, "leaf_aspect": 0.02,
                       "leaf_color": "0.45 0.58 0.62"}, {}),
    "typha_latifolia": ("elephant_grass", 2.2, {"flower_petals": 0, "leaves_per_stem": 0, "basal_leaves": 30, "basal_leaf_size": 1.8,
                        "basal_angle": 12, "leaf_shape": 2, "leaf_aspect": 0.02, "trunks": 8,
                        "fruits_per_stem": 1, "fruit_level": 0, "fruit_axis": 1, "fruit_start": 0.86, "fruit_size": 0.015, "fruit_elong": 5,
                        "fruit_color": "0.35 0.22 0.12"}, {}),
    "phragmites_australis": ("elephant_grass", 3.0, {"flower_size": 0.2, "flower_petals": 18, "flower_cup": 20, "flower_color": "0.55 0.40 0.35"}, {}),
    "juncus_effusus_spiralis": ("red_oat_grass", 0.4, {"flower_petals": 0, "basal_leaves": 0, "leaves_per_stem": 0, "trunks": 40, "trunk_spread": 30,
                                "bark_color": "0.30 0.45 0.20"}, {0: dict(wobble=60, segments=16, curve=200, curve_var=100)}),
    "lolium_perenne": ("grass", None, {"basal_leaf_size": 0.25}, {}),
    "lawn": ("grass", None, {"basal_leaves": 400, "basal_spread": 1.0, "basal_leaf_size": 0.12, "basal_angle": 30}, {}),
    "cyperus_papyrus": ("red_oat_grass", 3.0, {"basal_leaves": 0, "flower_petals": 0, "trunks": 18, "bark_color": "0.35 0.50 0.25",
                        "leaves_per_stem": 70, "leaf_start": 0.985, "leaf_size": 0.3, "leaf_aspect": 0.02, "leaf_shape": 2,
                        "leaf_segments": 3, "leaf_bend": 35, "leaf_down_angle": 55, "leaf_color": "0.38 0.55 0.25"}, {}),
    "festuca_rubra": ("grass", None, {"basal_leaf_size": 0.3, "leaf_texture": "", "leaf_shape": 2, "leaf_aspect": 0.02, "leaf_color": "0.35 0.50 0.22"}, {}),
    "phalaris_arundinacea": ("elephant_grass", 1.5, {"leaf_size": 0.3, "flower_size": 0.12, "flower_color": "0.75 0.65 0.55"}, {}),
    "juncus_rigidus": ("red_oat_grass", 1.2, {"basal_leaves": 0, "leaves_per_stem": 0, "trunks": 50, "flower_petals": 0, "bark_color": "0.38 0.48 0.28"}, {}),
    "festuca_gautieri": ("grass", None, {"basal_leaf_size": 0.12, "basal_leaves": 120, "basal_angle": 55, "leaf_texture": "", "leaf_shape": 2,
                         "leaf_aspect": 0.02, "leaf_bend": 10, "leaf_color": "0.30 0.48 0.20"}, {}),
    "festuca_arundinacea": ("grass", None, {"basal_leaf_size": 0.6}, {}),
    "cyperus_alternifolius": ("red_oat_grass", 1.2, {"basal_leaves": 0, "flower_petals": 0, "trunks": 20, "bark_color": "0.30 0.48 0.22",
                              "leaves_per_stem": 16, "leaf_start": 0.98, "leaf_size": 0.2, "leaf_aspect": 0.08, "leaf_shape": 2,
                              "leaf_segments": 3, "leaf_bend": 30, "leaf_down_angle": 80, "leaf_color": "0.28 0.48 0.20"}, {}),
    # Palms
    "archontophoenix_alexandrae": ("coconut", 20, {"fruits_per_stem": 0}, {0: dict(curve=2, curve_var=2)}),
    "rhapis_excelsa": ("doum_palm", 3, {"trunks": 12, "trunk_spread": 10, "base_radius": 0.02, "levels": 2, "leaf_size": 0.25, "leaf_aspect": 0.12},
                       {0: dict(length=1, branches=10, start=0.6, rotate=137.5), 1: dict(length=0.15, radius_ratio=0.3, down_angle=45, gravity=20, segments=3)}),
    "hyophorbe_lagenicaulis": ("coconut", 5, {"base_radius": 0.14, "trunk_bulge": 1.3, "trunk_bulge_pos": 0.15, "fruits_per_stem": 0,
                               "leaves_per_stem": 60, "leaf_size": 0.6, "bark_color": "0.62 0.60 0.55"},
                               {0: dict(curve=0, curve_var=2, branches=6, taper=0.55), 1: dict(length=0.6, down_angle=35, gravity=65)}),
    "dypsis_lutescens": ("coconut", 7, {"trunks": 9, "trunk_spread": 14, "base_radius": 0.06, "fruits_per_stem": 0, "leaf_color": "0.40 0.55 0.22"},
                         {0: dict(branches=8), 1: dict(length=0.35, gravity=70)}),
    "washingtonia_filifera": ("borassus_palm", 15, {"fruits_per_stem": 0, "trunk_bulge": 0, "base_radius": 0.45}, {}),
    "phoenix_canariensis": ("coconut", 15, {"base_radius": 0.45, "fruits_per_stem": 0, "leaves_per_stem": 120, "leaf_color": "0.25 0.40 0.15"},
                            {0: dict(curve=0, curve_var=3, branches=60, start=0.95, taper=0.1), 1: dict(length=0.35, gravity=40)}),
    "adonidia_merrillii": ("coconut", 6, {"base_radius": 0.12, **FRUIT("0.85 0.15 0.10", 0.015, 1.3, 0.25, 0, 20)}, {0: dict(curve=3, branches=12)}),
    "phoenix_dactylifera": ("coconut", 20, {**FRUIT("0.65 0.40 0.12", 0.015, 1.5, 0.6, 0, 40), "leaf_aspect": 0.04, "leaf_color": "0.40 0.50 0.35"},
                            {0: dict(curve=5, branches=24, taper=0.1), 1: dict(gravity=25)}),
    "cycas_revoluta": ("coconut", 1.2, {"base_radius": 0.15, "fruits_per_stem": 0, "leaf_size": 0.15, "leaf_aspect": 0.08, "leaf_bend": 5,
                       "leaf_color": "0.18 0.32 0.12"}, {0: dict(curve=0, branches=30, taper=0.1), 1: dict(length=0.9, down_angle=50, gravity=25)}),
    "butia_capitata": ("coconut", 5, {"base_radius": 0.25, "leaf_color": "0.42 0.52 0.45", **FRUIT("0.95 0.65 0.15", 0.012, 1.1, 0.5, 0, 30)},
                       {0: dict(curve=2, taper=0.1), 1: dict(length=0.45, gravity=90)}),
    "chamaerops_humilis": ("borassus_palm", 2.5, {"trunks": 5, "trunk_spread": 22, "base_radius": 0.1, "trunk_bulge": 0, "fruits_per_stem": 0,
                           "leaf_size": 0.5, "leaf_color": "0.35 0.48 0.35"}, {}),
    "washingtonia_robusta": ("borassus_palm", 25, {"fruits_per_stem": 0, "trunk_bulge": 0, "base_radius": 0.3}, {0: dict(taper=0.5)}),
    "roystonea_regia": ("coconut", 20, {"trunk_bulge": 0.35, "trunk_bulge_pos": 0.5, "fruits_per_stem": 0, "bark_color": "0.70 0.68 0.64"},
                        {0: dict(curve=0, curve_var=2)}),
    "trachycarpus_fortunei": ("borassus_palm", 8, {"fruits_per_stem": 0, "trunk_bulge": 0, "base_radius": 0.12, "bark_color": "0.30 0.22 0.15"}, {}),
    # Perennials
    "nelumbo_lutea": ("water_lily", 1.0, {"trunks": 6, "trunk_spread": 15, "leaves_per_stem": 1, "leaf_start": 0.98, "leaf_size": 0.4,
                      "leaf_down_angle": 90, "flower_color": "0.98 0.92 0.55", "flower_size": 0.1, "basal_leaves": 4}, {}),
    "strelitzia_reginae": ("tulip", 1.2, {"basal_leaves": 12, "basal_leaf_size": 1.0, "basal_angle": 35, "leaf_aspect": 0.25,
                           "leaf_cup": 20, "leaf_wave": 0.04, "leaf_waves": 4,  # channelled, slightly undulate blades
                           **FLOWERS("0.95 0.50 0.10", 5, 0.12, 80, 1.0)}, {}),
    "canna_generalis": ("tulip", 1.5, {"basal_leaves": 10, "basal_leaf_size": 0.5, "leaf_aspect": 0.35, "leaves_per_stem": 6,
                        "leaf_cup": 12, "leaf_wave": 0.06, "leaf_waves": 5,  # broad blades with undulate margins
                        **FLOWERS("0.95 0.45 0.10", 6, 0.07, 30, 1.0)}, {}),
    "bellis_perennis": ("daisy", 0.12, {"flower_size": 0.012, "basal_leaf_size": 0.05}, {}),
    "polytrichum_commune": ("lawn_moss", None, {}, {}),
    "blechnum_spicant": ("fern", 0.5, {"leaf_size": 0.05, "leaf_aspect": 0.35}, {}),
    "vinca_minor": ("clover", 0.6, {"leaf_size": 0.035, "leaf_aspect": 0.5, "leaf_color": "0.15 0.32 0.12", **FLOWERS("0.45 0.40 0.85", 5, 0.012, 85, 0.3)}, {}),
    "chamerion_angustifolium": ("lavender", 1.5, {"trunks": 8, **FLOWERS("0.85 0.30 0.60", 14, 0.15, 10, 1.0)}, {}),
    "vriesea_splendens": ("aloe", 0.6, {"basal_leaves": 16, "basal_leaf_size": 0.35, "leaf_thickness": 0.004, "leaf_shape": 1, "leaf_color": "0.25 0.40 0.20",
                          "trunks": 1, "height": 0.6, "levels": 1, **FLOWERS("0.90 0.15 0.10", 2, 0.2, 5, 1.0)}, {0: dict(length=1, taper=0.3, segments=3)}),
    "tillandsia_utriculata": ("aloe", None, {"basal_leaves": 30, "basal_leaf_size": 0.5, "leaf_thickness": 0.005, "leaf_color": "0.45 0.55 0.45"}, {}),
    "equisetum_telmateia": ("lavender", 1.2, {"flower_petals": 0, "trunks": 15, "leaves_per_stem": 60, "leaf_size": 0.12, "leaf_aspect": 0.03,
                            "leaf_shape": 2, "leaf_down_angle": 80, "leaf_color": "0.40 0.55 0.25", "bark_color": "0.70 0.75 0.55"}, {}),
    "asplenium_scolopendrium": ("tulip", 0.4, {"basal_leaves": 14, "basal_leaf_size": 0.35, "basal_angle": 50, "leaf_aspect": 0.15,
                                "leaf_bend": 40, "flower_petals": 0, "trunks": 0, "leaf_color": "0.25 0.45 0.15"}, {}),
    "lupinus_polyphyllus": ("lavender", 1.0, {"trunks": 10, "leaves_per_stem": 8, "leaf_size": 0.08, **FLOWERS("0.55 0.35 0.85", 20, 0.25, 8, 1.0)}, {}),
    "vriesea_carinata": ("aloe", 0.3, {"basal_leaves": 12, "basal_leaf_size": 0.2, "leaf_thickness": 0.003, "leaf_shape": 1, "trunks": 1,
                         "height": 0.3, "levels": 1, **FLOWERS("0.95 0.30 0.15", 8, 0.06, 20, 1.0)}, {0: dict(length=1, taper=0.3, segments=3)}),
    "strelitzia_juncea": ("tulip", 1.5, {"basal_leaves": 16, "basal_leaf_size": 1.2, "basal_angle": 20, "leaf_aspect": 0.02, "leaf_shape": 2,
                          **FLOWERS("0.95 0.50 0.10", 5, 0.12, 80, 1.0)}, {}),
    "nelumbo_nucifera": ("water_lily", 1.0, {"trunks": 6, "trunk_spread": 15, "leaves_per_stem": 1, "leaf_start": 0.98, "leaf_size": 0.45,
                         "leaf_down_angle": 90, "flower_color": "0.95 0.55 0.70", "flower_size": 0.1, "basal_leaves": 4}, {}),
    "guzmania_lingulata": ("aloe", 0.4, {"basal_leaves": 18, "basal_leaf_size": 0.35, "leaf_thickness": 0.003, "leaf_shape": 1, "trunks": 1,
                           "height": 0.35, "levels": 1, "leaf_color": "0.22 0.42 0.15", **FLOWERS("0.85 0.10 0.25", 12, 0.08, 40, 1.0)},
                           {0: dict(length=1, taper=0.3, segments=3)}),
    "equisetum_hyemale": ("red_oat_grass", 1.0, {"basal_leaves": 0, "leaves_per_stem": 0, "flower_petals": 0, "trunks": 40,
                          "bark_color": "0.25 0.40 0.22", "base_radius": 0.004}, {}),
    "tillandsia_usneoides": ("red_oat_grass", 1.2, {"elevation": 2.5, "trunks": 40, "trunk_spread": 170, "basal_leaves": 0, "flower_petals": 0,
                             "leaves_per_stem": 20, "leaf_size": 0.03, "leaf_aspect": 0.1, "bark_color": "0.60 0.65 0.58", "leaf_color": "0.62 0.66 0.58"},
                             {0: dict(gravity=60, wobble=25, segments=10)}),
    "crinum_asiaticum": ("tulip", 1.2, {"trunks": 1, "basal_leaves": 20, "basal_leaf_size": 0.9, "basal_angle": 45, "leaf_aspect": 0.1,
                         "leaf_bend": 35, **FLOWERS("0.98 0.97 0.95", 12, 0.12, 70, 1.0)}, {}),
    "thuidium_tamariscinum": ("lawn_moss", None, {"leaf_color": "0.30 0.48 0.12"}, {}),
    "zantedeschia_aethiopica": ("tulip", 0.9, {"basal_leaves": 8, "basal_leaf_size": 0.45, "leaf_aspect": 0.5,
                                "leaf_cup": 10, "leaf_wave": 0.08, "leaf_waves": 4, **FLOWERS("0.98 0.98 0.95", 1, 0.15, 25, 1.0)}, {}),
    "nymphaea_alba": ("water_lily", None, {}, {}),
    "polypodium_vulgare": ("fern", 0.35, {"trunks": 10, "leaf_size": 0.06}, {}),
    "dryopteris_filix_mas": ("fern", None, {}, {}),
    # Mushrooms (no PlantFactory category: static plants)
    "boletus_edulis": ("mushroom", None, {}, {}),
    "fomitopsis_pinicola": ("mushroom", None, {"height": 0.03, "flower_cup": 100, "flower_color": "0.55 0.35 0.20", "flower_size": 0.12,
                            "flower_petals": 20}, {}),
    # Succulents
    "opuntia_ficus_indica": ("cashew", 3, {"leaves_per_stem": 3, "leaf_start": 0.5, "leaf_size": 0.4, "leaf_aspect": 0.7, "leaf_shape": 1,
                             "leaf_segments": 4, "leaf_thickness": 0.04, "leaf_texture": "", "leaf_color": "0.35 0.50 0.25",
                             "bark_color": "0.40 0.45 0.30", "fruits_per_stem": 0}, {}),
    "yucca_rostrata": ("candelabra_euphorbia", 3, {"ribs": 0, "levels": 1, "leaves_per_stem": 450, "leaf_start": 0.9, "leaf_size": 0.6,
                       "leaf_aspect": 0.06, "leaf_shape": 2, "leaf_segments": 2, "leaf_down_angle": 70, "leaf_color": "0.45 0.55 0.58",
                       "bark_color": "0.45 0.40 0.32", "base_radius": 0.12}, {0: dict(length=1, taper=0.1, branches=0)}),
    "cordyline_australis": ("doum_palm", 8, {"leaf_size": 0.8, "leaf_aspect": 0.05, "leaf_shape": 2, "leaves_per_stem": 40, "leaf_start": 0.9,
                            "leaf_down_angle": 60, "leaf_color": "0.35 0.48 0.22"}, {}),
    "euphorbia_candelabrum": ("candelabra_euphorbia", None, {}, {}),
    "dracaena_draco": ("doum_palm", 10, {"base_radius": 0.4, "levels": 4, "leaf_size": 0.5, "leaf_aspect": 0.08, "leaf_shape": 2,
                       "leaves_per_stem": 40, "leaf_start": 0.85, "leaf_down_angle": 55, "leaf_color": "0.35 0.48 0.35", "crown_shape": 5},
                       {0: dict(length=0.4, branches=5), 1: dict(length=0.5, down_angle=40, branches=3), 2: dict(length=0.5, down_angle=35, branches=3),
                        3: dict(length=0.4, radius_ratio=0.8, down_angle=30)}),
    "beaucarnea_recurvata": ("doum_palm", 5, {"trunk_bulge": 2.0, "trunk_bulge_pos": 0.02, "base_radius": 0.25, "leaf_size": 1.2,
                             "leaf_aspect": 0.015, "leaf_shape": 2, "leaf_bend": 90, "leaves_per_stem": 80, "leaf_start": 0.9,
                             "leaf_down_angle": 40, "leaf_color": "0.30 0.45 0.20"}, {}),
    "echinocactus_grusonii": ("saguaro", 0.6, {"base_radius": 0.35, "levels": 1, "ribs": 24, "rib_depth": 0.06, "flare": 0,
                              "bark_color": "0.35 0.50 0.25"}, {0: dict(length=1, taper=0.05, branches=0, segments=8)}),
    "yucca_brevifolia": ("doum_palm", 9, {"leaf_size": 0.3, "leaf_aspect": 0.06, "leaf_shape": 2, "leaves_per_stem": 90, "leaf_start": 0.75,
                         "leaf_down_angle": 75, "leaf_color": "0.38 0.48 0.30", "bark_color": "0.42 0.38 0.30"},
                         {1: dict(wobble=20, down_angle=45), 2: dict(wobble=20, down_angle=40)}),
    "carnegiea_gigantea": ("saguaro", None, {}, {}),
    "yucca_elephantipes": ("doum_palm", 6, {"trunks": 4, "trunk_spread": 15, "leaf_size": 0.8, "leaf_aspect": 0.06, "leaf_shape": 2,
                           "leaves_per_stem": 50, "leaf_start": 0.85, "leaf_down_angle": 60, "leaf_color": "0.25 0.45 0.20"}, {}),
}

# Tallo samples that do not represent mature trees of the species (young stands only).
NO_TALLO = {"sequoiadendron_giganteum"}

# Inventory entries -> (slug, variant, colour overrides). Category/common/scientific/release come from the inventory file.
CULTIVAR_LEAF = {"Fairway Mosaic": "0.55 0.30 0.30", "Fairway Yellow": "0.85 0.80 0.30", "Kong Rose": "0.80 0.30 0.45",
                 "Premium Sun Dark Chocolate": "0.25 0.12 0.10", "Saturn": "0.60 0.20 0.25", "Vulcan": "0.70 0.15 0.10",
                 "Wizard Jade": "0.75 0.85 0.55", "Wizard Velvet Red": "0.45 0.05 0.10"}
FLOWER_COLOUR = {"dark pink": "0.80 0.20 0.50", "light pink": "0.95 0.65 0.80", "silver": "0.80 0.80 0.85", "white": "0.97 0.97 0.97",
                 "fuchsia": "0.85 0.10 0.55", "pink": "0.95 0.45 0.65", "red": "0.85 0.10 0.12", "yellow": "0.97 0.85 0.15"}
VARIANT_WORDS = sorted(VARIANTS, key=len, reverse=True)


def slug_of(sci):
    s = re.sub(r"\bx\b", " ", sci.lower().replace("'", ""))  # hybrid sign only, not the x in "Salix"
    for w in VARIANT_WORDS + ["green", "pink", "red", "orange", "var rubrum", "var latifolia", "wall climber", "ground cover"]:
        s = re.sub(rf"\b{w}\b", "", s)
    return re.sub(r"[^a-z0-9]+", "_", s).strip("_")


def resolve(common, sci):
    """Map one inventory line to (taxon key, variant, colour overrides)."""
    low = sci.lower()
    variant = next((w for w in VARIANT_WORDS if re.search(rf"\b{w}\b", low)), "lone")
    extra = {}
    if "Generic grass" in common or "lawn" in low:
        return "lawn", "lone", extra
    if "pine cone engine" in common.lower():
        return "pine_cones", "lone", extra
    if "litter" in common.lower() and not sci:
        return ("pinus_ponderosa", "needle litter long" if "Long" in common else "needle litter short", extra)
    if "Plectranthus" in sci:
        for k, c in CULTIVAR_LEAF.items():
            if k in sci:
                extra["leaf_color"] = c
        return "plectranthus_scutellarioides", "lone", extra
    for k, c in FLOWER_COLOUR.items():
        if low.endswith(" " + k) and any(g in sci for g in ("Calluna", "Erica", "Guzmania")):
            extra["flower_color"] = c
    key = slug_of(sci)
    aliases = {"hedera_helix_climber": "hedera_helix_wall", "hedera_helix": "hedera_helix_wall", "rhizophora": "rhizophora",
               "plumeria_rubra": "plumeria_rubra", "loropetalum_chinense": "loropetalum_chinense", "ixora_chinensis": "ixora_chinensis",
               "canna_generalis": "canna_generalis", "pinus_contorta_latifolia": "pinus_contorta", "brugmansia_insignis": "brugmansia_insignis",
               "citrus_limon": "citrus_limon", "eucalyptus": "eucalyptus_viminalis",
               "quercus_palustris_pillar": "quercus_palustris_green_pillar"}
    if "ground cover" in low:
        key = "hedera_helix_ground"
    elif "wall climber" in low:
        key = "hedera_helix_wall"
    key = aliases.get(key, key)
    if key not in T:
        key = next((k for k in T if key.startswith(k) or k.startswith(key)), key)
    return key, variant, extra


def main():
    inv = os.path.join(os.path.dirname(__file__), "plantcatalog_inventory.txt")
    sp, ge = tallo_index()
    os.makedirs(OUT, exist_ok=True)
    archetypes = {n: load(n) for n in {a for a, *_ in T.values()} if os.path.exists(os.path.join(PRESETS, n + ".species"))}
    # Small extra archetypes defined here (no top-level preset): moss carpet, mushroom, pine cones.
    archetypes["lawn_moss"] = {"g": collections.OrderedDict(name="m", seed="3", trunks="40", trunk_spread="8", height="0.05", height_var="0.01",
                               base_radius="0.001", flare="0", levels="1", leaves_per_stem="14", leaf_start="0.2", leaf_size="0.008",
                               leaf_aspect="0.3", leaf_shape="1", leaf_segments="2", leaf_down_angle="60", leaf_color="0.28 0.45 0.12",
                               bark_color="0.35 0.40 0.20"), "lv": {0: collections.OrderedDict(length="1", taper="0.5", segments="3")}}
    archetypes["mushroom"] = {"g": collections.OrderedDict(name="m", seed="5", height="0.1", height_var="0.02", base_radius="0.015", flare="0.2",
                              levels="1", leaves_per_stem="0", flower_petals="28", flower_size="0.06", flower_cup="100",
                              flower_color="0.50 0.32 0.18", bark_color="0.90 0.86 0.75"), "lv": {0: collections.OrderedDict(length="1", taper="0", segments="3")}}
    rows, written = [], set()
    for line in open(inv, encoding="utf-8"):
        if line.startswith("#") or not line.strip():
            continue
        cat, common, sci, rel = (x.strip() for x in line.split("|"))
        key, variant, extra = resolve(common, sci)
        name = re.sub(r"[^a-z0-9]+", "_", common.lower()).strip("_")[:64]
        if key == "pine_cones":
            p = copy.deepcopy(load("pine"))
            v_litter(p, needles="short")
            setv(p, "basal_leaves", 60)
            p["g"].update({"trunks": "1", "height": "0.05", "base_radius": "0.001", "levels": "1", "trunk_spread": "88"})
            p["g"].update({"fruits_per_stem": "40", "fruit_level": "0", "fruit_start": "0", "fruit_size": "0.035", "fruit_elong": "1.6",
                           "fruit_color": "0.45 0.30 0.18"})
            p["lv"][0] = collections.OrderedDict(length="1", segments="2")
            src, arch = "hand-tuned", "pine"
        else:
            arch, h, g_over, lv_over = T[key]
            p = copy.deepcopy(archetypes[arch])
            for k, v in g_over.items():
                if v == "":
                    p["g"].pop(k, None)
                else:
                    setv(p, k, v)
            for lvl, kv in lv_over.items():
                for k, v in kv.items():
                    setv(p, k, v, lvl)
            src = calibrate(p, sci, sp, ge, h, no_tallo=key in NO_TALLO)
            if h and "Tallo" not in src:  # table height; trunk scales with it unless the table sets a radius
                scale = h / max(0.05, num(archetypes[arch], "height", h))
                if "base_radius" not in g_over and scale < 1:  # shrink trunks with the plant, never inflate them
                    setv(p, "base_radius", round(num(p, "base_radius", 0.2) * scale, 4))
                organ = min(2.0, max(0.2, scale ** 0.5))  # leaf clusters/flowers follow plant size, damped
                for k in ("leaf_size", "basal_leaf_size", "flower_size", "fruit_size"):
                    if k in p["g"] and k not in g_over:
                        setv(p, k, round(num(p, k, 0.1) * organ, 4))
                if scale < 0.5:  # multi-stem dwarfs branch less per stem
                    if int(num(p, "trunks", 1)) > 1 and "branches" in p["lv"].get(0, {}):
                        setv(p, "branches", max(8, int(num(p, "branches", 8, 0) * 0.35)), 0)
                setv(p, "height", h)
                setv(p, "height_var", round(0.1 * h, 2))
            for k, v in extra.items():
                setv(p, k, v)
            if variant.startswith("needle litter"):
                v_litter(p, needles="long" if "long" in variant else "short")
            elif variant in VARIANTS:
                VARIANTS[variant](p)
        # Textures: drop what the archetype got from texture_rules (unless this entry overrides it), then
        # derive bark pattern, leaf texture and the local PlantFactory bark photo for this species.
        arch_file = os.path.join(PRESETS, arch + ".species")
        if key != "pine_cones" and os.path.exists(arch_file):
            for k in texture_rules.auto_keys(arch_file):
                if k not in g_over and k not in extra and p["g"].get(k) == archetypes[arch]["g"].get(k):
                    p["g"].pop(k, None)
        texture_rules.assign(p["g"], f"{common} {sci} {cat}".lower(), catalog=True)
        setv(p, "name", name)
        header = [f"{cat}: {common} ({sci or 'no scientific name'}). Equivalent of PlantCatalog {rel}.",
                  f"Clean-room Mimea preset: archetype '{arch}', variant '{variant}'. Size: {src}.",
                  "Generated by scripts/make_catalog.py - edit the table there, not this file."]
        save(os.path.join(OUT, name + ".species"), header, p)
        written.add(name)
        rows.append(f"| {cat.split(' [')[0]} | {common} | {sci} | {rel} | `catalog/{name}` | {arch} / {variant} | {src} |")
    with open(os.path.join(OUT, "INDEX.md"), "w") as f:
        f.write("# PlantCatalog coverage\n\nOne Mimea preset per PlantCatalog entry (2019.1-2023.3, from e-on's public species lists). "
                "Names and categories only; all geometry is Mimea's own.\n\n"
                f"Entries: {len(rows)}  -  presets: {len(written)}\n\n"
                "| Category | Common name | Scientific name | Release | Preset | Archetype / variant | Size source |\n|---|---|---|---|---|---|---|\n")
        f.write("\n".join(rows) + "\n")
    print(f"{len(rows)} inventory entries -> {len(written)} presets in {OUT}")


if __name__ == "__main__":
    if len(sys.argv) > 1:  # takes no options: --help must not rewrite the presets
        sys.exit(__doc__)
    main()
