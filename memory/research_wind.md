# Research: wind on plants, water on sea plants (2026-12-19)

Three web-research passes for the motion model in `integrations/WIND.md`. Tags: [M] measured, [D] derived,
[E] estimate. "Not found" means searched without result. Primary papers were often paywalled; where a number
came from an abstract or a secondary citation it says so.

## 1. Wind scale (Beaufort, WMO / NWS land criteria)
Midpoints used (m/s at 10 m): 0.1, 0.9, 2.5, 4.4, 6.7, 9.4, 12.3, 15.5, 19.0, 22.6, 26.5, 30.6, 35.
Land text: 3 "leaves and small twigs in constant motion"; 4 "small branches are moved"; 5 "small trees in leaf
begin to sway"; 6 "large branches in motion"; 7 "whole trees in motion"; 8 "breaks twigs off trees";
10 "trees uprooted". Sources: Wikipedia Beaufort scale (Met Office/RMetS), NWS Miami, Hong Kong Observatory.

## 2. Trees
- Sway frequency: conifers f0 linear in DBH/H^2 (602 trees, 8 species; Moore & Maguire 2004, Trees 18:195).
  Broadleaves fit a pendulum f0 ~ 1/sqrt(H) (Jackson et al. 2021, Biogeosciences 18:4059). Sitka spruce
  0.35 Hz at 14.2 m [M]; white spruce ~0.4 Hz [M] (Flesch & Wilson 1999); sycamore 0.26 Hz [FE model]
  (Jackson 2019, J R Soc Interface); leafless f0 +19% [M]; black locust 0.26-0.34 Hz [M] (Forests 13:1243).
- Damping: internal < 5% (Moore & Maguire 2004); broadleaf forest 8.6% summer, 3.9% winter [M] (Jackson 2019).
- Branches: large Douglas-fir branches near the whole-tree frequency (Spatz et al. 2007, abstract); damping
  optimum at branch f ~ 2x trunk (Theckes, de Langre & Boutillon 2011); cherry branch mode ~1 Hz, dominant above
  ~5 m/s, amplitude ~ U^(11/6) (Tadrist et al. 2018).
- Leaves: cherry torsion 6 +- 1 Hz, spectrum ~8 Hz; flutter starts ~1.35 m/s, saturates ~2.6 m/s, erratic
  above ~3 m/s [M] (Tadrist 2018). Camphor leaves roll into cones at ~11 m/s, tear off above ~30 m/s
  (Li et al. 2021, wind tunnel to 60 m/s).
- Lean: field deflection ~ U^2 (Jackson 2021); Scots pine crown-centre bending < 5 cm at 4-8 m/s (Peltola 1993).
  Measured trunk lean vs wind speed: not found. Vogel exponents: -0.72 to -1.1 for pines/hemlock (Gosselin 2019
  review). Crown frontal area -36..-54% at 20 m/s (Rudnicki et al. 2004).
- Breakage ~42 m/s regardless of size (Virot et al. 2016, PRE 93:023001; disputed in PRE 94:067001).
- Gusts: 3-s gust / 10-min mean = 1.4 (IEC 61400-1). Canopy eddies travel ~1.55-1.8 U_h (Finnigan 2000,
  Dupont 2010).
- Industry: Crysis (GPU Gems 3 ch.16: main bending with length kept, detail bending, edge flutter, vertex
  colours), SpeedTree (global/branch/ripple layers), UE Pivot Painter 2 (per-element pivots), Ghost of Tsushima
  (global wind + Perlin gusts), Horizon Zero Dawn (global wind field texture).

## 3. Grass and crops
- Honami: frequency = the plants' f0 whatever the wind (lock-in); phase speed ~1.4 U_h (2.0 at low wind);
  wavelength grows with U (~2h to 8.7h); wheat example lambda 1.4 m, f 2.2 Hz, c 3.1 m/s (Py, de Langre &
  Moulia 2006, JFM 568:425; Dupont et al. 2010, JFM 652:5). Finnigan 1979: 1.6 U_h over wheat.
- Frequencies [M]: wheat 2.5 Hz, alfalfa 1.05 Hz at 0.69 m (Py 2006); cereals 1.03-1.6 Hz (Susko 2019);
  barley 0.6 Hz. Lawn blades: not found; cantilever estimate 3-8 Hz [E].
- Alfalfa ~0.1 m tip deflection at ~9 m/s canopy-top wind [M] (~8 degrees [D]).
- Lodging (crops flattened) at 14.9-26.5 m/s by severity [M] (PLoS One 2016); robust wheat 26-28 m/s gusts.
- Wind near the ground: log profile, z0 ~ 0.01 m: 5 cm lawn ~0.23 U10 [D].
- Grass systems reviewed: Three.js Grassworks (commercial; direction, intensity, noise scale, speed: a
  scrolling noise field; nothing physical to borrow), Ghost of Tsushima (Bezier blades, Perlin wind, clumps),
  Jahrmann & Wimmer 2017 (Bezier tip simulation, length preservation, recovery), Unreal SimpleGrassWind,
  Unity waving grass, Staggart, Godot grass demos. Shared ideas: world-space noise shared by neighbours, small
  per-blade variation, bending in world space, length kept, bent blades respond less.

## 4. Species stiffness
- Baobab: trunk 10-14 m diameter, 5-25 m tall; wood 0.09-0.17 g/cm3, up to 79% water, E ~0.5-2 GPa
  (Chapotin et al. 2006). H/D 2-5: trunk effectively rigid [D]; measured sway not found; old baobabs collapse
  rather than uproot.
- Bamboo: E 5-25 GPa (Moso ~33); Bambusa vulgaris 10-20 m x 4-10 cm; Oxytenanthera abyssinica 6-10 m x
  3-8 cm, often leaning (Ethiopian MoA manual). Culm f0 not found; tube cantilever 0.3-0.6 Hz [D]. Culms
  "bend without damage and rebound quickly"; deflection angles not found.
- Palms: coconut MOE 13.8 GPa at 12% (CIRAD); drag coefficient 0.61 at 10 m/s -> 0.19 at 60 m/s, slender
  palms curve in the lower half (Sterken 2021, Sci Rep 11:22134); hurricane survival 77-93% (UF/IFAS FOR120).
  Sway f0 not found; 0.2-0.35 Hz [D].
- Saguaro f1 = 14.38 d/h^2 + 0.73 Hz (0.55-3.7 Hz), damping ~2%, mm/s motion (Moore 2025, Am J Bot).
  Tree aloes do not bend; they topple (BMC Ecology 14:7). Euphorbia candelabrum: not found.
- Cantilever: tip deflection = 64 F H^3 / (3 pi E D^4); f1 ~ (r_g/H^2) sqrt(E/rho), hence f0 ~ D/H^2.
- Storm leans used for calibration (Bft 10): broadleaf 5-10, conifer 5-12, palm 5-15, bamboo 20-45, baobab
  and cacti < 1, tall savanna grass 35-60, lawn 30-50 degrees [E, anchored on the alfalfa and Peltola values].

## 5. Water (Western Indian Ocean)
- Linear wave theory: u_b = pi H / (T sinh kh); excursion A = u_b T / 2pi; shallow-water orbits flatten to a
  back-and-forth line at the bed (Bosboom & Stive, Coastal Dynamics, TU Delft).
- Kunduchi (Dar es Salaam): Hs ~1 m, T ~8 s at breaking; tidal flat H 0.1-0.4 m, T 8 s [M] (UDSM).
  Kenya forecasts Hs 0.6-0.9 m (NE monsoon), 1.5-2.1 m (SE monsoon). Zanzibar spring tidal range 3.2 m.
  Chwaka Bay channels: ebb ~45 cm/s, flood ~35 cm/s [M] (Nyandwi & Mwaipopo 2000). Gazi Bay seagrass and reef
  zones < 0.30 m/s [M] (Kitheka 1997).
- Seagrass: Cauchy and buoyancy numbers govern reconfiguration (Luhar & Nepf 2011, 2016); blades ride the flow
  when the wave excursion is about their length or less; sway frequency = wave frequency; canopy flow ~20%
  below the flow above. Monami: Kelvin-Helmholtz vortices 0.01-0.11 Hz in the lab (Ghisalberti & Nepf 2002);
  synchronous waving above ~10 cm/s in the field (Grizzle et al. 1996).
- Kelps go with the flow until it reverses (Koehl 1984, 1986); Nereocystis stipes flexible and extensible.
  Phase lag and sweep distance: not found.
- Halimeda: calcified segments (60-80% aragonite) joined by short flexible uncalcified nodes; H. opuntia
  segments 3-8 x 4-10 mm, three-lobed in sheltered lagoons, kidney-shaped on exposed shores, dense clumps
  to 25 cm, branching in many planes (SeaLifeBase, NEMESIS, Bishop Museum key). Node stiffness: not found.
- Visual: Abzu (GDC 2017) procedural kelp; Pixar Luca's SeaWind OSL motion; particles should follow the same
  orbits [D].
