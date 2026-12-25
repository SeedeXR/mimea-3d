"""Generate the Marine catalogue: presets/marine/*.species and presets/marine/INDEX.md.

Seagrasses (flowering plants) and seaweeds (algae: not plants; labelled brown/green/red alga). No corals or
other animals. Every size comes from memory/research_sea_plants.md (source keys in brackets in each header);
values marked "typ." are a typical value picked inside the sourced range.

Modelling: a preset is one clump as found on the seabed (y = 0 is the seabed). Seagrass = a group of shoots
from one rhizome patch, each with its leaf fascicle; scatter clumps in the engine for a meadow. Kelps grow
up from a holdfast. Gas bladders (pneumatocysts), seaweed "grapes" and calcified segments use the fruit organ.

Usage: python3 -I scripts/make_marine.py
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import texture_rules  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "presets", "marine")

SEAGRASS = dict(levels="1", flare="0", trunk_spread="22", leaf_shape="2", leaf_segments="6", leaf_start="0.92",
                leaf_down_angle="10", leaf_size_var="0.25", leaf_translucency="0.45", bark_color="0.32 0.30 0.20")
BLADE_GREEN = "0.20 0.36 0.12"


def seagrass(name, common, sci, note, src, *, shoots, stem_h, rhizome_r, leaves, leaf_l, leaf_w, bend=25, color=BLADE_GREEN,
             extra=None, lv=None):
    g = dict(SEAGRASS, trunks=str(shoots), height=f"{stem_h:g}", height_var=f"{stem_h * 0.2:.3g}", base_radius=f"{rhizome_r:g}",
             leaves_per_stem=str(leaves), leaf_size=f"{leaf_l:g}", leaf_aspect=f"{leaf_w / leaf_l:.3g}", leaf_bend=str(bend),
             leaf_color=color)
    g.update(extra or {})
    return name, "Seagrass (flowering plant)", common, sci, note, src, g, {0: {**dict(length="1", taper="0.3", curve_var="8", segments="3"), **(lv or {})}}


def alga(name, group, common, sci, note, src, g, levels):
    base = dict(flare="0", leaf_translucency="0.5")
    base.update(g)
    return name, group, common, sci, note, src, base, levels


SPECIES = [
    # ---- Seagrasses: Western Indian Ocean first (Tanzania/Zanzibar), then global ------------------------------
    seagrass("thalassia_hemprichii", "Turtle grass (Indo-Pacific)", "Thalassia hemprichii",
             "Ribbon leaves 4-10 mm wide, 10-17 veins, red/black tannin bars; Gazi Bay canopy 18.4 cm. TZ: 58 records.",
             "RS, MD98, G17, GBIF", shoots=7, stem_h=0.03, rhizome_r=0.0018, leaves=3, leaf_l=0.20, leaf_w=0.007, bend=30,
             extra=dict(leaf_variegation="0.12", leaf_var_type="1", leaf_var_color="0.32 0.16 0.10")),
    seagrass("enhalus_acoroides", "Tape seagrass", "Enhalus acoroides",
             "Leaves to 200 cm x ~2 cm (Gazi canopy 55 cm), inrolled margins; old sheaths persist as black bristles. TZ: 5.",
             "RS, MD98, G17, GBIF", shoots=4, stem_h=0.08, rhizome_r=0.007, leaves=4, leaf_l=0.6, leaf_w=0.016, bend=45,
             extra=dict(bark_color="0.08 0.07 0.06", leaf_cup="20")),
    seagrass("cymodocea_serrulata", "Toothed seagrass", "Cymodocea serrulata",
             "Leaves to 15 cm x 4-9 mm, 13-17 veins, toothed margin; purple triangular sheath. TZ: 18.",
             "RS, MD98, D91, GBIF", shoots=8, stem_h=0.04, rhizome_r=0.0014, leaves=4, leaf_l=0.13, leaf_w=0.006, bend=25,
             extra=dict(bark_color="0.40 0.22 0.32")),
    seagrass("cymodocea_rotundata", "Round-tipped seagrass", "Cymodocea rotundata",
             "Leaves 7-15 cm x 2-4 mm, 9-15 veins, rounded notched tip; pale purple sheath 1.5-5.5 cm. TZ: 16.",
             "RS, MD98, GBIF", shoots=9, stem_h=0.035, rhizome_r=0.0012, leaves=3, leaf_l=0.11, leaf_w=0.003, bend=20,
             extra=dict(bark_color="0.45 0.30 0.38")),
    seagrass("syringodium_isoetifolium", "Noodle seagrass", "Syringodium isoetifolium",
             "Terete (cylindrical) leaves to 30 cm, 1-2 mm thick, no visible veins; Gazi canopy 23.3 cm. TZ: 6.",
             "RS, MD98, G17, GBIF", shoots=10, stem_h=0.04, rhizome_r=0.0009, leaves=3, leaf_l=0.23, leaf_w=0.0015, bend=35,
             extra=dict(leaf_thickness="0.0015")),
    seagrass("halodule_uninervis", "Narrow-leaf seagrass", "Halodule uninervis",
             "Leaves to 15 cm x 0.5-5 mm, 3 veins, three-toothed tip. TZ: 15.",
             "RS, MD98, GBIF", shoots=12, stem_h=0.02, rhizome_r=0.0007, leaves=2, leaf_l=0.10, leaf_w=0.002, bend=25),
    seagrass("halodule_wrightii", "Shoal grass", "Halodule wrightii",
             "Rhizome 1.64 mm, internodes 20 mm, 3.2 leaves per shoot; leaf size not verified (typ. as H. uninervis). TZ: 10.",
             "MD98, GBIF", shoots=12, stem_h=0.02, rhizome_r=0.0008, leaves=3, leaf_l=0.10, leaf_w=0.0015, bend=25),
    seagrass("zostera_marina", "Eelgrass", "Zostera marina",
             "Strap leaves 30-110 cm x 2-12 mm, 5-11 veins, rounded tip; canopy 15-250 cm. Not in Tanzania.",
             "GB, USDA, VIMS, GN02, MD98", shoots=6, stem_h=0.04, rhizome_r=0.0018, leaves=4, leaf_l=0.6, leaf_w=0.005, bend=55),
    seagrass("zostera_capensis", "Cape eelgrass", "Zostera capensis",
             "Leaves 10-30 cm x ~1 mm (weak source); South African estuaries to Kenya; Zanzibar herbarium specimens.",
             "KP (weak), D91, GBIF", shoots=10, stem_h=0.02, rhizome_r=0.0007, leaves=5, leaf_l=0.2, leaf_w=0.0015, bend=40),
    seagrass("posidonia_oceanica", "Neptune grass", "Posidonia oceanica",
             "Fascicles of 5-10 leaves 20-40 cm (to 1 m) x 5-12 mm; brown older tips; thick rhizome. Mediterranean.",
             "CW, MD98, SG16, EEA", shoots=5, stem_h=0.06, rhizome_r=0.005, leaves=6, leaf_l=0.45, leaf_w=0.009, bend=35,
             extra=dict(leaf_color_var="0.6", leaf_color="0.22 0.36 0.12")),
    # Halophila: paired oval leaves on long petioles; one short stem per leaf pair, lying out over the sand.
    ("halophila_ovalis", "Seagrass (flowering plant)", "Spoon seagrass", "Halophila ovalis",
     "Paired oval leaves 1-4 x 0.5-2 cm on petioles 0.4-8 cm, 10-28 cross-veins, from a thin pale rhizome. TZ: 6.",
     "RS, MD98, GBIF",
     dict(levels="1", flare="0", trunks="14", trunk_spread="55", height="0.035", height_var="0.01", base_radius="0.0006",
          leaves_per_stem="2", leaf_start="1", leaf_size="0.022", leaf_size_var="0.3", leaf_aspect="0.5", leaf_shape="0",
          leaf_down_angle="35", leaf_color="0.22 0.40 0.14", leaf_translucency="0.45", bark_color="0.75 0.72 0.62",
          leaf_gen="1", leaf_outline="0", leaf_veins="12", leaf_vein_color="0.38 0.55 0.28"),
     {0: dict(length="1", taper="0.2", curve_var="20", segments="3")}),
    ("halophila_stipulacea", "Seagrass (flowering plant)", "Broadleaf paddle weed", "Halophila stipulacea",
     "Linear-oblong leaves to 6 cm x 8-10 mm, serrate, 10-40 cross-veins; 0.5-70 m deep. TZ: 15.",
     "RS, W20, MD98, GBIF",
     dict(levels="1", flare="0", trunks="10", trunk_spread="35", height="0.03", height_var="0.01", base_radius="0.0006",
          leaves_per_stem="2", leaf_start="1", leaf_size="0.045", leaf_size_var="0.25", leaf_aspect="0.2", leaf_shape="0",
          leaf_down_angle="20", leaf_color="0.20 0.38 0.12", leaf_translucency="0.45", bark_color="0.70 0.68 0.58",
          leaf_gen="1", leaf_outline="3", leaf_veins="16", leaf_teeth="18", leaf_tooth_size="0.06", leaf_vein_color="0.35 0.52 0.25"),
     {0: dict(length="1", taper="0.2", curve_var="15", segments="3")}),
    seagrass("thalassodendron_ciliatum", "Sickle seagrass", "Thalassodendron ciliatum",
             "Woody erect stems 10-65 cm with a terminal fan of leaves to 15 cm x 0.5-1.5 cm, 17-27 veins, toothed tip; "
             "Gazi canopy 36.7 cm. TZ: 71 (44 Zanzibar).", "RS, K01, G17, MD98, GBIF",
             shoots=5, stem_h=0.3, rhizome_r=0.0025, leaves=7, leaf_l=0.11, leaf_w=0.01, bend=40,
             extra=dict(leaf_start="0.9", leaf_down_angle="25", bark_color="0.28 0.20 0.14", trunk_spread="18"),
             lv=dict(taper="0.4", curve_var="15")),
    ("amphibolis_antarctica", "Seagrass (flowering plant)", "Wire weed", "Amphibolis antarctica",
     "Much-branched wiry stems to 1.5 m, 1.5 mm thick; tip clusters of 8-10 leaves to 5 x 1 cm, twisted. S Australia.",
     "SA, vK (weak), MD98",
     dict(levels="3", flare="0", trunks="3", trunk_spread="15", height="0.8", height_var="0.15", base_radius="0.0008",
          leaves_per_stem="9", leaf_start="0.85", leaf_size="0.045", leaf_size_var="0.2", leaf_aspect="0.2", leaf_shape="2",
          leaf_segments="4", leaf_bend="25", leaf_down_angle="30", leaf_color="0.30 0.40 0.15", leaf_translucency="0.45",
          bark_color="0.35 0.28 0.18"),
     {0: dict(length="1", taper="0.3", curve_var="12", segments="8", branches="6", start="0.3", down_angle="35"),
      1: dict(length="0.35", taper="0.4", curve_var="15", segments="4", branches="3", start="0.5", down_angle="35"),
      2: dict(length="0.35", taper="0.4", curve_var="15", segments="3")}),

    # ---- Kelps (brown algae) --------------------------------------------------------------------------------
    alga("giant_kelp", "Brown alga (kelp)", "Giant kelp", "Macrocystis pyrifera",
         "Fronds to 45 m (typ. 9-13 m), stipe <=10 mm, blade on every node with a pear-shaped gas bladder at its base; "
         "floating surface canopy. Modelled 12 m (depth). Not in Tanzania.", "FAO-MAC, SEANET, FRYE1915",
         dict(levels="1", trunks="8", trunk_spread="12", height="12", height_var="2", base_radius="0.005", roots="10",
              root_reach="0.12", root_thickness="0.6", leaves_per_stem="70", leaf_start="0.08", leaf_size="0.45",
              leaf_size_var="0.2", leaf_aspect="0.14", leaf_shape="1", leaf_segments="5", leaf_bend="35", leaf_down_angle="50",
              leaf_wave="0.35", leaf_waves="10", leaf_color="0.42 0.30 0.10", bark_color="0.38 0.27 0.10",
              fruits_per_stem="66", fruit_level="0", fruit_start="0.1", fruit_size="0.03", fruit_elong="1.6", fruit_color="0.48 0.36 0.14"),  # bladder size not found: estimate
         {0: dict(length="1", taper="0.2", curve_var="25", segments="24", gravity="-10")}),
    alga("bull_kelp", "Brown alga (kelp)", "Bull kelp", "Nereocystis luetkeana",
         "Single stipe to 30-35 m, hollow above, ending in one gas bulb carrying 30-60 strap blades ~4 m long, "
         "0.6 mm thick. Modelled 10 m stipe. NE Pacific.", "DOB2021, SEANET, COL2020, LIG2020",
         dict(levels="1", trunks="1", height="10", height_var="1.5", base_radius="0.006", roots="8", root_reach="0.08",
              root_thickness="0.6", trunk_bulge="5", trunk_bulge_pos="1", leaves_per_stem="36", leaf_start="0.995",
              leaf_size="3.0", leaf_size_var="0.2", leaf_aspect="0.014", leaf_shape="2", leaf_segments="10", leaf_bend="80",
              leaf_down_angle="70", leaf_wave="0.3", leaf_waves="16", leaf_color="0.40 0.30 0.10", bark_color="0.36 0.26 0.10",
              fruits_per_stem="1", fruit_level="0", fruit_start="1", fruit_size="0.06", fruit_elong="1.3", fruit_axis="1",
              fruit_color="0.42 0.31 0.12"),  # bulb 9-15 cm across (weak source)
         {0: dict(length="1", taper="-1.5", curve_var="20", segments="20")}),
    alga("laminaria_hyperborea", "Brown alga (kelp)", "Forest kelp", "Laminaria hyperborea",
         "Stiff rough erect stipe to 1 m (often covered in red algae); glossy blade ~1 m split into 5-20 digits. NE Atlantic.",
         "MARLIN-LH, AB-FS",
         dict(levels="1", trunks="1", height="1.0", height_var="0.2", base_radius="0.012", roots="9", root_reach="0.1",
              root_thickness="0.5", leaves_per_stem="12", leaf_start="0.99", leaf_size="0.8", leaf_size_var="0.25",
              leaf_aspect="0.07", leaf_shape="2", leaf_segments="6", leaf_bend="55", leaf_down_angle="18",
              leaf_color="0.40 0.29 0.10", bark_color="0.30 0.22 0.10"),
         {0: dict(length="1", taper="0.6", curve_var="6", segments="6")}),
    alga("laminaria_digitata", "Brown alga (kelp)", "Oarweed", "Laminaria digitata",
         "Smooth flexible oval stipe; leathery glossy blade with 5-20 digits; 1-4 m (typ. 1.5 m). NE Atlantic.",
         "MARLIN-LD, AB-FS",
         dict(levels="1", trunks="1", height="0.45", height_var="0.1", base_radius="0.008", roots="8", root_reach="0.08",
              root_thickness="0.5", leaves_per_stem="10", leaf_start="0.99", leaf_size="1.1", leaf_size_var="0.25",
              leaf_aspect="0.06", leaf_shape="2", leaf_segments="8", leaf_bend="75", leaf_down_angle="25",
              leaf_color="0.36 0.26 0.09", bark_color="0.32 0.23 0.09"),
         {0: dict(length="1", taper="0.4", curve_var="25", segments="6", gravity="20")}),
    alga("sugar_kelp", "Brown alga (kelp)", "Sugar kelp", "Saccharina latissima",
         "Short flexible stipe <60 cm; one undivided blade 4-5 m with frilly wavy margin and pitted surface. N Atlantic/Pacific.",
         "MARLIN-SL, AB-FS",
         dict(levels="1", trunks="3", trunk_spread="15", height="0.3", height_var="0.08", base_radius="0.004", roots="6",
              root_reach="0.05", root_thickness="0.5", leaves_per_stem="1", leaf_start="1", leaf_size="2.5",
              leaf_size_var="0.3", leaf_aspect="0.08", leaf_shape="1", leaf_segments="12", leaf_bend="70", leaf_down_angle="5",
              leaf_wave="0.5", leaf_waves="20", leaf_color="0.48 0.36 0.12", bark_color="0.40 0.30 0.11"),
         {0: dict(length="1", taper="0.3", curve_var="10", segments="5")}),
    alga("sea_bamboo", "Brown alga (kelp)", "Sea bamboo", "Ecklonia maxima",
         "Hollow gas-filled stipe to 15 m ending in a float bulb that carries the blades (secondary blades ~3 m, weak). "
         "Modelled 8 m. South Africa.", "ROTH2024",
         dict(levels="1", trunks="1", height="8", height_var="1.5", base_radius="0.02", roots="10", root_reach="0.12",
              root_thickness="0.5", trunk_bulge="2.5", trunk_bulge_pos="1", leaves_per_stem="12", leaf_start="0.995",
              leaf_size="2.0", leaf_size_var="0.25", leaf_aspect="0.06", leaf_shape="2", leaf_segments="8", leaf_bend="70",
              leaf_down_angle="40", leaf_color="0.38 0.28 0.10", bark_color="0.36 0.27 0.10",
              fruits_per_stem="1", fruit_level="0", fruit_start="1", fruit_size="0.14", fruit_elong="1.2", fruit_axis="1",
              fruit_color="0.40 0.30 0.11"),  # float bulb size not found: estimate
         {0: dict(length="1", taper="-0.6", curve_var="15", segments="16")}),
    alga("ecklonia_radiata", "Brown alga (kelp)", "Common kelp", "Ecklonia radiata",
         "0.3-2 m; solid stipe 2-20 cm x 2-12 mm; lateral blades 5-20 x 1-10 cm with 2-4 mm spines. Australia/S Africa.",
         "FLORA-ER",
         dict(levels="1", trunks="1", height="0.25", height_var="0.08", base_radius="0.005", roots="7", root_reach="0.05",
              root_thickness="0.5", leaves_per_stem="16", leaf_start="0.55", leaf_size="0.2", leaf_size_var="0.3",
              leaf_aspect="0.3", leaf_shape="0", leaf_down_angle="40", leaf_color="0.38 0.27 0.09", bark_color="0.34 0.25 0.09",
              leaf_gen="1", leaf_outline="3", leaf_veins="0", leaf_teeth="22", leaf_tooth_size="0.05", leaf_wave="0.1",
              leaf_waves="6", leaf_arrangement="1"),
         {0: dict(length="1", taper="0.4", curve_var="10", segments="6")}),
    # ---- Fucoids and Sargassum (brown algae) -------------------------------------------------------------------
    alga("bladderwrack", "Brown alga (wrack)", "Bladderwrack", "Fucus vesiculosus",
         "Dichotomous fronds with a midrib and paired spherical gas bladders; to 1 m sheltered (<20 cm exposed). N Atlantic.",
         "MARLIN-FV, AB-FS",
         dict(levels="3", trunks="3", trunk_spread="25", height="0.45", height_var="0.1", base_radius="0.003",
              leaves_per_stem="6", leaf_start="0.1", leaf_size="0.09", leaf_size_var="0.2", leaf_aspect="0.18", leaf_shape="1",
              leaf_down_angle="15", leaf_color="0.36 0.30 0.10", bark_color="0.34 0.28 0.10",
              fruits_per_stem="4", fruit_level="-1", fruit_start="0.2", fruit_size="0.005", fruit_elong="1.0", fruit_color="0.40 0.33 0.12"),  # bladder size not found: estimate
         {0: dict(length="1", taper="0.3", curve_var="15", segments="5", branches="2", start="0.45", down_angle="30"),
          1: dict(length="0.6", taper="0.3", curve_var="15", segments="4", branches="2", start="0.6", down_angle="30"),
          2: dict(length="0.5", taper="0.3", curve_var="15", segments="3")}),
    alga("knotted_wrack", "Brown alga (wrack)", "Knotted wrack", "Ascophyllum nodosum",
         "Strap fronds to 2 m x 1 cm, no midrib, irregular branching; single egg-shaped bladders along the axis "
         "(~1 per year); olive to yellow-brown. N Atlantic.", "AB-FS, MARLIN-AN",
         dict(levels="2", trunks="5", trunk_spread="30", height="1.2", height_var="0.3", base_radius="0.004",
              bark_color="0.42 0.36 0.12", leaves_per_stem="0",
              fruits_per_stem="7", fruit_level="0", fruit_start="0.15", fruit_size="0.008", fruit_elong="1.5", fruit_axis="1",  # bladder size not found: estimate
              fruit_color="0.45 0.38 0.13"),
         {0: dict(length="1", taper="0.4", curve_var="35", segments="12", branches="4", start="0.3", down_angle="25", gravity="15"),
          1: dict(length="0.4", taper="0.5", curve_var="25", segments="6")}),
    alga("sargassum", "Brown alga (Sargassum)", "Wireweed / gulfweed", "Sargassum muticum",
         "Bushy branched axis with leaf-like blades, spherical gas bladders and small receptacles; to 10 m in summer "
         "(1-2 m native); pelagic relatives float in mats. Sargassum: TZ 118 records.", "AB-FS, SIUDA2024, GBIF",
         dict(levels="3", trunks="1", height="1.2", height_var="0.3", base_radius="0.0025", leaves_per_stem="14",
              leaf_start="0.1", leaf_size="0.04", leaf_size_var="0.3", leaf_aspect="0.18", leaf_shape="1", leaf_down_angle="45",
              leaf_color="0.48 0.38 0.12", bark_color="0.40 0.32 0.10",
              fruits_per_stem="10", fruit_level="-1", fruit_start="0.1", fruit_size="0.002", fruit_elong="1.0", fruit_hang="0.003",  # 1-6 mm bladders
              fruit_color="0.50 0.40 0.14"),
         {0: dict(length="1", taper="0.5", curve_var="10", segments="10", branches="14", start="0.1", down_angle="40"),
          1: dict(length="0.3", taper="0.5", curve_var="15", segments="4", branches="4", start="0.3", down_angle="45"),
          2: dict(length="0.4", taper="0.5", curve_var="15", segments="3")}),
    # ---- Green algae -------------------------------------------------------------------------------------------
    alga("sea_lettuce", "Green alga", "Sea lettuce", "Ulva lactuca",
         "Broad crumpled translucent sheet to 30 cm, two cells thick, small disc holdfast. TZ: 17.", "MARLIN-UL, SWIE, GBIF",
         dict(levels="1", trunks="1", height="0.01", base_radius="0.001", basal_leaves="9", basal_angle="70",
              basal_leaf_size="0.16", leaf_size="0.16", leaf_size_var="0.3", leaf_aspect="0.7", leaf_shape="1", leaf_segments="8",
              leaf_bend="30", leaf_wave="0.25", leaf_waves="5", leaf_translucency="0.8", leaf_color="0.30 0.62 0.20",
              bark_color="0.30 0.55 0.20"),
         {0: dict(length="1", taper="0.5", segments="2")}),
    alga("gut_weed", "Green alga", "Gut weed", "Ulva intestinalis",
         "Unbranched hollow tubes 10-30 cm x 6-18 mm, inflated and constricted, bright green, bleaching white. TZ: 11.",
         "MARLIN-UI, GBIF",
         dict(levels="1", trunks="18", trunk_spread="35", height="0.22", height_var="0.07", base_radius="0.004",
              leaves_per_stem="0", bark_color="0.35 0.65 0.18"),
         {0: dict(length="1", taper="0.2", curve_var="40", segments="8", gravity="25")}),
    alga("sea_grapes", "Green alga", "Sea grapes", "Caulerpa racemosa",
         "Stolon 1-2 mm with erect branches to 3 cm (to 10-30 cm by variety) bearing radial grape-like ramuli 2-3 mm. TZ: 115.",
         "FLORA-CR, GBIF",
         dict(levels="1", trunks="12", trunk_spread="25", height="0.06", height_var="0.02", base_radius="0.0007",
              leaves_per_stem="0", bark_color="0.35 0.58 0.20",
              fruits_per_stem="26", fruit_level="0", fruit_start="0.2", fruit_size="0.0014", fruit_elong="1.0", fruit_hang="0.0015",  # 2-3 mm grapes (radius)
              fruit_color="0.30 0.60 0.20"),
         {0: dict(length="1", taper="0.1", curve_var="15", segments="4")}),
    alga("caulerpa_taxifolia", "Green alga", "Feather caulerpa", "Caulerpa taxifolia",
         "Stolon 1-2 mm; flattened feather-like fronds 3-10 cm, opposite upcurved pinnules constricted at the base. TZ: 67.",
         "HAW-CT, GBIF",
         dict(levels="1", trunks="10", trunk_spread="22", height="0.08", height_var="0.02", base_radius="0.0008",
              leaves_per_stem="22", leaf_start="0.12", leaf_size="0.009", leaf_size_var="0.2", leaf_aspect="0.22", leaf_shape="1",
              leaf_down_angle="55", leaf_bend="-15", leaf_arrangement="1", leaf_color="0.20 0.48 0.12", bark_color="0.22 0.48 0.13"),
         {0: dict(length="1", taper="0.3", curve_var="10", segments="4")}),
    alga("codium_fragile", "Green alga", "Dead man's fingers", "Codium fragile",
         "Dark green spongy branches ~5 mm thick, repeatedly dichotomous from a small disc, 15-40 cm.", "AB-FS",
         dict(levels="4", trunks="3", trunk_spread="25", height="0.1", height_var="0.03", base_radius="0.0028", leaves_per_stem="0",
              bark_color="0.14 0.28 0.08"),
         {0: dict(length="1", taper="0", curve_var="12", segments="4", branches="2", start="0.95", down_angle="28"),
          1: dict(length="0.9", taper="0", curve_var="15", segments="4", branches="2", start="0.95", down_angle="28", radius_ratio="0.95"),
          2: dict(length="0.9", taper="0", curve_var="15", segments="4", branches="2", start="0.95", down_angle="28", radius_ratio="0.95"),
          3: dict(length="0.9", taper="0.3", curve_var="15", segments="3", radius_ratio="0.95")}),
    alga("halimeda_opuntia", "Green alga (calcified)", "Cactus alga", "Halimeda opuntia",
         "Chains of calcified kidney/three-lobed segments 3-8 x 4-10 mm, branching in mats; clumps 15-34 cm; "
         "greenish to cream. TZ: 73.", "SI-HO, GBIF",
         # The segments are the plant: rigid calcified plates end to end (leaf_arrangement 2 = chain), each turned
         # into its own plane, joined by tiny flexible uncalcified nodes (the thin stems). Branching at segments.
         dict(levels="3", trunks="6", trunk_spread="45", height="0.08", height_var="0.02", base_radius="0.0004",
              leaf_arrangement="2", leaf_size="0.0075", leaf_size_var="0.0015", leaf_aspect="1.35", leaf_shape="1",
              leaf_segments="4", leaf_thickness="0.0015", leaf_color="0.50 0.62 0.36", leaf_color_var="0.45",
              leaf_translucency="0.05", bark_color="0.62 0.66 0.48"),
         {0: dict(length="1", taper="0", curve_var="35", segments="6", branches="5", start="0.1", down_angle="40"),
          1: dict(length="0.55", taper="0", curve_var="35", segments="4", branches="3", start="0.1", down_angle="40", radius_ratio="1"),
          2: dict(length="0.4", taper="0", curve_var="30", segments="3", radius_ratio="1")}),
    # ---- Red algae ---------------------------------------------------------------------------------------------
    alga("kappaphycus_alvarezii", "Red alga (farmed)", "Cottonii", "Kappaphycus alvarezii",
         "Tough fleshy axes 1-2 cm thick, irregular mostly first-order branching, to 2 m; green to yellow-orange; "
         "farmed in Zanzibar since 1989. TZ: 38.", "HAW-KA, AMBIO2020, GBIF",
         dict(levels="3", trunks="1", height="0.5", height_var="0.1", base_radius="0.012", leaves_per_stem="0",
              bark_color="0.55 0.52 0.18"),
         {0: dict(length="1", taper="0.2", curve_var="35", segments="8", branches="10", start="0.1", down_angle="50"),
          1: dict(length="0.5", taper="0.5", curve_var="35", segments="5", branches="4", start="0.25", down_angle="50", radius_ratio="0.9"),
          2: dict(length="0.4", taper="0.4", curve_var="30", segments="3", radius_ratio="0.9")}),
    alga("eucheuma_denticulatum", "Red alga (farmed)", "Spinosum", "Eucheuma denticulatum",
         "To 20 cm; round axes ~5 mm tapering to 2-3 mm with whorls of conical 1-2 mm spines every 2-10 mm; red-brown "
         "to green; Zanzibar's main farmed seaweed (cuttings every 20-25 cm on lines). TZ: 131.", "FLORA-ED, FAO-EU, GBIF",
         dict(levels="3", trunks="1", height="0.18", height_var="0.04", base_radius="0.0025", leaves_per_stem="0",
              bark_color="0.45 0.20 0.14",
              fruits_per_stem="24", fruit_level="-1", fruit_start="0", fruit_size="0.0003", fruit_elong="3", fruit_color="0.48 0.24 0.16"),  # spines 1-2 mm long
         {0: dict(length="1", taper="0.5", curve_var="30", segments="6", branches="6", start="0.2", down_angle="45"),
          1: dict(length="0.5", taper="0.5", curve_var="30", segments="4", branches="3", start="0.3", down_angle="45"),
          2: dict(length="0.4", taper="0.6", curve_var="25", segments="3")}),
    alga("gracilaria", "Red alga (sea moss)", "Ogo / sea moss", "Gracilaria gracilis",
         "To 60 cm; cylindrical cartilaginous branches ~3 mm with tapered tips, disc holdfast; dark brown to purple-red. "
         "Gracilaria: TZ 153.", "AB-FS, GBIF",
         dict(levels="3", trunks="2", trunk_spread="20", height="0.4", height_var="0.1", base_radius="0.0016", leaves_per_stem="0",
              bark_color="0.42 0.14 0.16"),
         {0: dict(length="1", taper="0.5", curve_var="30", segments="8", branches="16", start="0.1", down_angle="40"),
          1: dict(length="0.5", taper="0.6", curve_var="30", segments="5", branches="6", start="0.2", down_angle="40", radius_ratio="0.75"),
          2: dict(length="0.4", taper="0.7", curve_var="25", segments="3", radius_ratio="0.75")}),
    alga("irish_moss", "Red alga (sea moss)", "Irish moss", "Chondrus crispus",
         "Under 15 cm; flat dichotomous fan-shaped fronds; purple-red to yellow-green, female tips iridescent "
         "blue-violet under water. N Atlantic.", "AB-FS",
         dict(levels="3", trunks="3", trunk_spread="25", height="0.06", height_var="0.015", base_radius="0.0012",
              leaves_per_stem="2", leaf_start="0.9", leaf_size="0.028", leaf_size_var="0.25", leaf_aspect="0.45", leaf_shape="1",
              leaf_down_angle="25", leaf_wave="0.3", leaf_waves="4", leaf_color="0.42 0.12 0.20", bark_color="0.40 0.12 0.18"),
         {0: dict(length="1", taper="0.2", curve_var="15", segments="4", branches="2", start="0.9", down_angle="30"),
          1: dict(length="0.7", taper="0.2", curve_var="15", segments="3", branches="2", start="0.9", down_angle="30"),
          2: dict(length="0.6", taper="0.3", curve_var="15", segments="3")}),
    alga("coral_weed", "Red alga (coralline)", "Coral weed", "Corallina officinalis",
         "A calcified red ALGA (not a coral): jointed segments, opposite pinnate branching, to 12 cm; pink-purple with "
         "white joints and tips; on a crust ~70 mm across.", "MARLIN-CO",
         dict(levels="3", trunks="6", trunk_spread="22", height="0.08", height_var="0.02", base_radius="0.0006",
              leaves_per_stem="0", bark_color="0.52 0.24 0.36",
              fruits_per_stem="1", fruit_level="-1", fruit_start="1", fruit_size="0.0009", fruit_elong="1.5", fruit_axis="1",
              fruit_color="0.86 0.80 0.82"),  # pale tips only; the segments themselves are the pink axes
         {0: dict(length="1", taper="0.2", curve_var="10", segments="6", branches="8", start="0.2", down_angle="45"),
          1: dict(length="0.3", taper="0.3", curve_var="10", segments="3", branches="3", start="0.3", down_angle="45"),
          2: dict(length="0.4", taper="0.3", curve_var="10", segments="2")}),
]


# Measured shoot densities (shoots/m2) for meadows: Gazi Bay, Kenya [G17]; Posidonia at 5 m [EEA].
SHOOTS_M2 = {"thalassia_hemprichii": 996, "enhalus_acoroides": 248, "syringodium_isoetifolium": 4351,
             "thalassodendron_ciliatum": 531, "posidonia_oceanica": 610}
# Measured depth ranges (m; None = not found), memory/research_sea_plants.md: [W20] Indian Ocean range, [SLB weak],
# [EEA] lower limit, [SA], [FAO-MAC], [MARLIN-*]/[AB-FS], [HAW-KA], [SI-HO], [MARLIN-CO].
DEPTH_M = {"halophila_stipulacea": (1.5, 37), "thalassodendron_ciliatum": (2, 17), "posidonia_oceanica": (None, 35),
           "amphibolis_antarctica": (None, 23), "giant_kelp": (7, 40), "laminaria_hyperborea": (1, 36),
           "laminaria_digitata": (0, 20), "kappaphycus_alvarezii": (1, 17), "gracilaria": (None, 20),
           "halimeda_opuntia": (None, 44), "coral_weed": (0, 18)}


def write(name, group, common, sci, note, src, g, levels, seed):
    g = dict(g)
    g.setdefault("seed", str(seed))
    g.setdefault("medium", "1")  # moved by waves and currents (integrations/WIND.md)
    if name in DEPTH_M:  # habitat for world builders (Jenga Dunia picks species by water depth)
        lo, hi = DEPTH_M[name]
        if lo is not None:
            g.setdefault("habitat_depth_min", f"{lo:g}")
        if hi is not None:
            g.setdefault("habitat_depth_max", f"{hi:g}")
    if name in SHOOTS_M2:  # measured meadow density -> clumps per m2 for `mimea scatter`
        g.setdefault("scatter_density", f"{SHOOTS_M2[name] / max(1, int(g.get('trunks', '1'))):.4g}")
    texture_rules.assign(g, f"marine {group} {common} {sci}".lower())
    header = [f"Marine: {common} ({sci}). {group}." + ("" if "plant" in group else " Algae are not plants."),
              note,
              f"Sources [{src}]: see memory/research_sea_plants.md. y = 0 is the seabed.",
              "Generated by scripts/make_marine.py - edit the table there, not this file."]
    lines = ["# " + h for h in header] + [f"name = {name}"] + [f"{k} = {v}" for k, v in g.items()]
    for i in sorted(levels):
        lines += ["", f"[level{i}]"] + [f"{k} = {v}" for k, v in levels[i].items()]
    open(os.path.join(OUT, name + ".species"), "w").write("\n".join(lines) + "\n")
    return f"| {group} | {common} | *{sci}* | `marine/{name}` | {src} |"


def main():
    os.makedirs(OUT, exist_ok=True)
    rows = [write(*s, seed=101 + i) for i, s in enumerate(SPECIES)]
    with open(os.path.join(OUT, "INDEX.md"), "w") as f:
        f.write("# Marine catalogue\n\nSeagrasses (flowering plants) and seaweeds (algae, not plants). No corals or other animals. "
                "Sizes and sources: memory/research_sea_plants.md. Generated by scripts/make_marine.py.\n\n"
                f"Presets: {len(rows)}\n\n| Group | Common name | Scientific name | Preset | Sources |\n|---|---|---|---|---|\n")
        f.write("\n".join(rows) + "\n")
    print(f"{len(rows)} marine presets in {OUT}")


if __name__ == "__main__":
    if len(sys.argv) > 1:  # takes no options: --help must not rewrite the presets
        sys.exit(__doc__)
    main()
