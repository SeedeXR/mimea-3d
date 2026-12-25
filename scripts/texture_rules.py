"""Bark and leaf texture rules shared by the catalog generator and the core presets.

Every species ends up with a bark texture and (if it has leaves) a leaf texture:
  * bark: bark_gen = 1 with a genus-appropriate pattern is always set. It is the fallback, used when the
    preset's photo (bark_texture, open CC0 data) is absent, e.g. on a machine without datasets/.
  * catalog presets also get bark_local: PlantFactory's own bark photo for that genus, read from a licensed
    local install (scripts/fetch_datasets.py --only plantfactory). Local use only: never published or packaged.
  * leaves without a photo get a generated leaf texture (leaf_gen = 1): real outlines for card leaves,
    the "strip" outline (11) for shaped meshes (blades, leaflets, succulent leaves) whose mesh is the outline.

Usage:  python3 -I scripts/texture_rules.py --apply-core   # write the rules into presets/*.species and weber_penn/
"""
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

# Bark pattern by keyword (common or scientific name, lower case). First match wins; default furrowed (0).
BARK_PATTERNS = [
    (2, "birch betula aspen tremuloides"),
    (3, "palm cocos coconut phoenix washingtonia roystonea trachycarpus butia chamaerops borassus hyphaene dypsis "
        "cycas sago chamaedorea hyophorbe archontophoenix adonidia veitchia bamboo bambusa phyllostachys"),
    (4, "pinus pine ponderosa lodgepole larix"),
    (5, "eucalyptus platanus plane psidium guava arbutus lagerstroemia melaleuca"),
    (1, "ficus fig fagus beech citrus lemon orange hibiscus coleus fuchsia banana musa taro colocasia plumeria "
        "frangipani adansonia baobab xanthophloea fever_tree marula sclerocarya olive olea lupin rhododendron "
        "grass grasses reed cattail sedge papyrus seagrass alga algae kelp wrack"),
]
# PlantFactory's installed bark photos (relative to datasets/), by keyword. (colour, normal or "")
PF = "proprietary/plantfactory/Bark/"
# Conifer Bark and Palm Short Trunk do not tile vertically: fine on slim or short stems, but giant sequoia (open photo
# instead) and the tall Washingtonia palms (Palm Trunk, which tiles) showed a seam at every repeat.
PF_BARK = [
    ("acacia vachellia senegalia", "Acacia Bark.jpg", ""),
    ("pinus pine", "Pin Bark.jpg", "Pin Bark_NOR.png"),
    ("abies picea tsuga thuja cupressus juniperus taxodium cedrus larix spruce fir hemlock cypress cedar juniper",
     "Conifer Bark.png", "Conifer Bark_NOR.png"),
    ("ficus", "Ficus Bark.jpg", ""),
    ("phoenix date", "Palm Date Bark.png", "Palm Date Bark_NOR.png"),
    ("chamaerops trachycarpus livistona butia cycas windmill jelly sago", "Palm Short Trunk.jpg", "Palm Short Trunk_NOR.png"),
    ("roystonea cocos coconut archontophoenix adonidia hyophorbe dypsis chamaedorea veitchia royal christmas alexander bottle butterfly palm",
     "Palm Trunk.png", "Palm Trunk_NOR.png"),
    ("platanus plane", "Platanus Bark.png", ""),
    ("quercus oak", "White Oak Bark.jpg", "White Oak Bark_NOR.png"),
]
MONOCOT = ("grass poa festuca fescue reed phragmites cattail typha sedge cyperus papyrus carex juncus palm cocos phoenix "
           "agave aloe sisal yucca dracaena dragon cordyline cabbage bamboo musa banana canna strelitzia bird_of_paradise "
           "tulip lily lilium hymenocallis zantedeschia arum heliconia lobster vriesea flaming tillandsia airplant "
           "pennisetum themeda hyparrhenia elephant_grass red_oat sansevieria seagrass")
# Card-leaf outlines by keyword (leaf_shape 0); default elliptic.
CARD_OUTLINES = [("ivy hedera", dict(leaf_outline=8, leaf_lobes=5)), ("nymphaea water_lily", dict(leaf_outline=9)),
                 ("nelumbo lotus", dict(leaf_outline=10)), ("fig ficus_carica maple acer", dict(leaf_outline=8, leaf_lobes=5)),
                 ("palm", dict(leaf_outline=3))]


def _hit(keys, text):
    """Whole-word match ("fir" must not hit "fireweed"); multi-word keys use '_'; simple plurals ("palms") count."""
    words = re.findall(r"[a-z]+", text)
    toks = set(words) | {w[:-1] for w in words if w.endswith("s")}
    joined = "_" + "_".join(words) + "_"
    return any(("_" + k + "_") in joined if "_" in k else k in toks for k in keys.split())


def _rgb(s):
    return [float(x) for x in s.split()]


def _fmt(c):
    return " ".join(f"{max(0.0, min(1.0, x)):.3g}" for x in c)


def assign(g, text, catalog=False):
    """Mutate g (global key -> value strings) in place. text: name + scientific name, lower case, '_' for spaces."""
    if "bark_gen" not in g:
        pattern = next((p for p, keys in BARK_PATTERNS if _hit(keys, text)), 0)
        if pattern == 0 and float(g.get("height", "10")) <= 1.5:  # herbaceous / small stems: no furrowed bark
            pattern = 1
        g["bark_gen"] = "1"
        g["bark_pattern"] = str(pattern)
        bc = _rgb(g.get("bark_color", "0.3 0.22 0.16"))
        g["bark_color2"] = _fmt([0.10, 0.09, 0.08] if pattern == 2 else [x * (1.25 if pattern == 5 else 0.45) for x in bc])
    if catalog and "bark_local" not in g:
        hit = next(((c, n) for keys, c, n in PF_BARK if _hit(keys, text)), None)
        if hit:
            g["bark_local"] = PF + hit[0]
            if hit[1]:
                g["bark_local_normal"] = PF + hit[1]
    photo = re.fullmatch(r"(textures/bark/(Bark\d+_1K-JPG)/\2)_Color\.jpg", g.get("bark_texture", ""))
    if photo:  # ambientCG sets include a height map: bark relief (bark_displace) works without looking for one
        g.setdefault("bark_height", photo[1] + "_Displacement.jpg")
    leafy = int(float(g.get("leaves_per_stem", "0"))) > 0 or int(float(g.get("basal_leaves", "0"))) > 0
    if leafy and not g.get("leaf_texture") and g.get("leaf_gen") != "1":
        g["leaf_gen"] = "1"
        mono = _hit(MONOCOT, text)
        if g.get("leaf_shape", "0") != "0":
            g["leaf_outline"] = "11"
        else:
            for k, v in next((o for keys, o in CARD_OUTLINES if _hit(keys, text)), {}).items():
                g[k] = str(v)
        g["leaf_venation"] = "1" if mono else "0"
        g["leaf_veins"] = "6" if mono else "5"
        lc = _rgb(g.get("leaf_color", "0.2 0.4 0.12"))
        g.setdefault("leaf_vein_color", _fmt([x * 1.3 + 0.05 for x in lc]))
        if _hit("alga algae", text):  # seaweed blades have no veins (Fucus' midrib is the blade's mesh)
            g["leaf_veins"] = "0"
    return g


def auto_keys(path):
    """Keys a preset got from these rules (written after the marker comment), so derived presets can re-derive them."""
    keys, on = set(), False
    for l in open(path):
        if l.startswith("["):
            break
        on = on or "texture_rules.py" in l
        s = l.split("#", 1)[0].strip()
        if on and "=" in s:
            keys.add(s.split("=", 1)[0].strip())
    return keys


def _apply_file(path):
    """Append missing keys to the global section of a .species file (keeps comments and layout)."""
    lines = open(path).read().split("\n")
    end = next((i for i, l in enumerate(lines) if re.match(r"\s*\[", l)), len(lines))
    g = {}
    for l in lines[:end]:
        s = l.split("#", 1)[0].strip()
        if "=" in s:
            k, v = (x.strip() for x in s.split("=", 1))
            g[k] = v
    head = " ".join(l.lstrip("# ") for l in lines[:3] if l.startswith("#")).lower()
    text = (os.path.basename(path)[:-8] + " " + re.sub(r"[^a-z]+", "_", head)).lower()
    before = dict(g)
    assign(g, text)
    new = [f"{k} = {v}" for k, v in g.items() if k not in before]
    if not new:
        return 0
    while end > 0 and not lines[end - 1].strip():
        end -= 1
    mark = "# Textures (scripts/texture_rules.py): generated bark is the fallback when no photo is present."
    lines[end:end] = ([] if any("texture_rules.py" in l for l in lines[:end]) else [mark]) + new
    open(path, "w").write("\n".join(lines))
    return len(new)


if __name__ == "__main__":
    if sys.argv[1:] != ["--apply-core"]:
        sys.exit(__doc__)
    import glob
    files = sorted(glob.glob(os.path.join(ROOT, "presets", "*.species")) + glob.glob(os.path.join(ROOT, "presets", "weber_penn", "*.species")))
    changed = {os.path.relpath(p, ROOT): n for p in files if (n := _apply_file(p))}
    print(f"{len(changed)} of {len(files)} presets updated:", ", ".join(changed))
