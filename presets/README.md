# Preset format (`*.species`)

`key = value` lines, `# comments`, and the sections `[level0]` (trunk) to `[level3]` (finest twigs). Unknown keys and invalid values are errors, reported with the line number. A key may appear more than once; the last value wins, which is how MCP overrides work.

## Global keys
| key | default | unit / range | meaning |
|---|---|---|---|
| name | tree | `[A-Za-z0-9_-]{1,64}` | file and node name |
| seed | 1 | int ≥ 0 | random seed (deterministic) |
| height, height_var | 10, 1 | m | tree height ± variation |
| base_radius | 0.2 | m | trunk radius at the ground |
| flare | 0.3 | fraction | extra radius in the bottom 10% of the trunk |
| trunks, trunk_spread | 1, 15 | 0..64, degrees | multi-stem plants; 0 = rosette only (needs basal_leaves); spread ≥ 60 = creeping |
| crown_shape | 0 | 0 conical, 1 spherical, 2 cylindrical, 3 tapered, 4 flame, 5 umbrella | trunk-branch length envelope |
| levels | 3 | 1..4 | stem orders used |
| leaves_per_stem | 12 | 0..1000 | leaves on each last-level stem |
| leaf_start | 0.3 | 0..1 | leaves are spread over [leaf_start, 1] of a stem |
| leaf_size, leaf_size_var | 0.12, 0.03 | m | leaf card length |
| leaf_aspect | 0.6 | width/length | use 1 for square atlas cells |
| leaf_down_angle | 50 | degrees | leaf angle from its stem |
| leaf_atlas_cols, leaf_atlas_rows | 1, 1 | 1..16 | leaf texture grid; each leaf uses one cell, petiole at the bottom |
| bark_color, leaf_color | see design.md | `r g b`, 0..1 linear | colour when untextured; leaf_color also shades the impostor |
| leaf_arrangement | 0 | 0 spiral, 1 pinnate, 2 chain | pinnate = two opposite rows shrinking to the tip (ferns, fronds); chain = segments end to end along every stem, each in its own plane (Halimeda; use with leaf_thickness) |
| leaf_segments | 1 | 1..16 | strip segments per leaf; LOD1 halves it, LOD2 divides by 8 |
| leaf_shape | 0 | 0 card, 1 ellipse, 2 blade | outline (use 0 with atlas textures) |
| leaf_bend | 0 | degrees | droop toward the ground along the leaf |
| leaf_thickness | 0 | m | > 0 makes solid lens-section leaves (succulents) |
| leaf_cup | 0 | degrees | blade halves fold about the midrib: + V/channelled (*Strelitzia*), - drooping (*Musa*). LOD0-1 only |
| leaf_wave | 0 | fraction | margin ruffle amplitude of the half-width (*Canna*, *Zantedeschia*). LOD0 only |
| leaf_waves | 4 | count | ruffles per margin |
| leaf_back, leaf_back_color | 0, purple | 0..1, rgb | underside colour: a single-sided back layer (doubles leaf triangles); generated leaves get their own underside texture |
| leaf_color_var, ao | 0.35, 0.5 | 0..1 | vertex colours: per-leaf shade variation and baked ambient occlusion (COLOR_0 / displayColor / FBX) |
| leaf_translucency | 0.3 | 0..1 | light through leaves and petals (glTF KHR_materials_diffuse_transmission) |
| leaf_atlas_rotate | 0 | quarter turns | rotate each atlas cell (sideways leaf sets) |
| collar | 0.25 | fraction | branch collar swelling where a branch joins its parent (mesh only) |
| roots, root_reach, root_thickness | 0, 0.25, 0.35 | count, fraction of height, fraction of trunk radius | surface roots along the ground (mature trees) |
| flower_disc, flower_disc_color | 0, yellow | fraction of petal length, rgb | flower centre disc (daisy, sunflower) |
| impostor_size | 512 | px | billboard texture resolution |
| deciduous, season, autumn_color | 0, 0, yellow | 0/1, 0..1, rgb | seasons: leaves turn (per atlas cell / per leaf) and fall past mid-autumn; photo leaf textures are recoloured, generated ones redrawn. African trees: the dry season |
| needle_length, needle_angle | 0.25, 55 | fraction of card length, degrees | leaf_outline 7: generated conifer needle spray (twig + side shoots) |
| leaf_gen | 0 | 0/1 | 1: generate the leaf texture (replaces leaf_texture); use leaf_shape 0 cards and an atlas (e.g. 2 x 2) for variants |
| leaf_outline | 0 | enum | 0 elliptic, 1 cordate, 2 sagittate (scalloped), 3 lanceolate, 4 obovate/fiddle, 5 split (Monstera), 6 oblique (Begonia), 7 needle spray (conifers), 8 palmate-lobed (fig, maple, ivy), 9 notched round (water lily), 10 peltate round (lotus), 11 strip (leaf_shape 1/2 meshes: the mesh is the outline), 12 leafy spray (a twig with small opposite leaves on one card: olive-like crowns at a fraction of the triangles; needle_length/needle_angle set leaf length/angle, leaf_vein_width leaf width) |
| leaf_venation | 0 | 0/1 | 0 pinnate (net-veined dicots), 1 parallel (grasses, palms, agave, seagrass); round and lobed outlines are radial |
| leaf_lobes | 5 | count | outline 8: palmate lobes |
| leaf_teeth, leaf_tooth_size | 0, 0.1 | per side, fraction of half-width | toothed margins (hibiscus, aloe, serrate seagrass) |
| leaf_veins, leaf_vein_width, leaf_vein_color | 7, 1, green | count, relative, rgb | secondary vein pairs; bold light veins = Alocasia |
| leaf_holes | 0 | 0..1 | fenestrations and margin splits |
| leaf_variegation, leaf_var_type, leaf_var_color | 0, 0, cream | 0..1, enum, rgb | 0 marbled streaks (pothos), 1 cross bands (snake plant), 2 margin band, 3 feathered (Calathea), 4 spots (Begonia) |
| leaf_gloss | 0 | 0..1 | glossy leaves get a roughness map |
| basal_leaves, basal_angle, basal_leaf_size | 0, 30, 0 | count, degrees from vertical, m (0 = leaf_size) | ground rosette (grasses, agave, tulip, water lily) |
| flower_petals, flower_size, flower_cup, flower_chance | 0, 0.03, 80, 1 | count, m, degrees (90 open, ~25 cup), 0..1 | flower head at each last-level stem tip |
| flower_color, flower_texture | 0.92 0.85 0.35, – | | flower material |
| ribs, rib_depth | 0, 0.1 | count, fraction of radius (≤ 0.9) | ribbed stems (cacti) |
| planar | 0 | 0/1 | growth confined to the wall plane z = 0 (climbers); leaves face +Z |
| trunk_bulge, trunk_bulge_pos | 0, 0.3 | fraction, height fraction | swollen trunks (baobab, bottle palm, royal palm) |
| fruits_per_stem, fruit_level | 0, -1 | count, stem level (-1 = last) | fruit on each stem of that level |
| fruit_start, fruit_size, fruit_elong | 0.8, 0.05, 1 | 0..1, m (radius), length/width | placement and ellipsoid shape |
| fruit_hang, fruit_axis | 0, 0 | m, 0 hang / 1 on stem axis | stalk length (sausage tree, dates); axis=1 for cattail heads |
| fruit_color | 0.45 0.35 0.15 | `r g b` | fruit material |
| prop_roots, prop_root_height | 0, 0.3 | count, trunk fraction | stilt roots arching to the ground (mangrove) |
| elevation | 0 | m | lift the plant (epiphytes, hanging Spanish moss) |
| medium | 0 | 0 air, 1 water | what moves the plant: wind, or waves and currents (all marine presets). See integrations/WIND.md |
| scatter_density | 0 | plants per m2 | meadow density for `mimea scatter` (measured for five seagrasses); 0 = about half a height apart |
| basal_spread | 0 | m | scatter radius of basal leaves (leaf litter) |
| bark_normal | – | path relative to `datasets/` | OpenGL-convention bark normal map (exported with tangents in glTF) |
| bark_roughness | – | path relative to `datasets/` | greyscale roughness map (glTF metallicRoughness, USD roughness) |
| bark_gen, bark_pattern | 0, 0 | 0/1, enum | generated seamless bark (colour, normal, roughness): 0 furrowed, 1 smooth, 2 birch, 3 ringed palm, 4 plated pine, 5 peeling camo. With a bark photo set it is the fallback, used only when the photo is missing |
| bark_height | – | path relative to `datasets/` | height map for photo bark (0.5 = the surface); generated bark makes its own |
| bark_displace | 0 | m, 0..0.5 | relief depth, black to white of the height map: parallax or displacement in renderers (0 = off) |
| bark_noise, bark_noise_size | 0, 0.5 | 0..0.6 of the radius, m | lumps modelled into the trunk and branches (changes the mesh) |
| fruit_translucency | 0 | 0..1 | light scattered inside fruit |
| leaf_glow, flower_glow, fruit_glow, glow_color | 0, 0, 0, `0.25 0.95 0.75` | 0..100, `r g b` | emission (above 1 = HDR, blooms) |
| bark_color2, bark_scale | dark, 2 | rgb, features per repeat | crevice / lenticel / scar colour; pattern density |
| bark_local, bark_local_normal | – | path relative to `datasets/` | local-only photo (a licensed PlantFactory library linked by `fetch_datasets.py --only plantfactory`), preferred when present; never published |
| bark_tile | 1.0 | m per texture repeat | world-scaled bark UVs: thick trunks wrap several times (0 = one wrap per stem) |
| leaf_tint, bark_tint | 1 1 1 | `r g b` | multiply the texture (grey-green gums from a green atlas) |
| leaf_cross | 0 | 0/1 | second card at 90 degrees around each leaf: full crowns from every view |
| leaf_normal_round | 0 | 0..1 | blend leaf normals toward the crown's outward direction (soft canopy shading) |
| force, force_strength | 0 1 0, 0 | `x y z`, degrees per stem | world growth force; thinner stems bend more (wind-swept, phototropism) |
| crown_flatten, crown_base | 0, 0.5 | 0..0.95, height fraction | squash the crown above crown_base into a flat layer (umbrella acacia, miombo) |
| flowers_per_stem | 0 | 0..100 | flower clusters scattered along last-level stems (flowering crowns) |
| bark_texture, leaf_texture | – | path relative to `datasets/` | the CLI's `--texture-root` rebases it |

## Level keys (`[levelN]`)
| key | default | meaning |
|---|---|---|
| length, length_var | 1, 0 | level0: fraction of height; others: fraction of parent length |
| radius_ratio | 0.5 | child base radius / parent radius at the attach point |
| branches | 0 | child stems (next level) per stem, 0..500 |
| start | 0.2 | children are spread over [start, 1] of the stem |
| down_angle, down_angle_var | 45, 10 | degrees between child and parent |
| rotate, rotate_var | 137.5, 10 | azimuth step between children (phyllotaxis) |
| curve, curve_var | 0, 0 | total bend along the stem, degrees |
| gravity | 0 | bend toward the ground over the stem, degrees (negative bends up) |
| taper | 1 | 1 = cone to tip, 0 = cylinder |
| segments | 8 | axial segments, 1..64 |
| wobble | 0 | random kink per segment, degrees (gnarled branches) |
| break_chance | 0 | probability a stem of this order is snapped off: blunt stub, nothing beyond (old/dead trees, browsing) |
| break_at | 0.6 | where along the stem it snaps, fraction (+-0.2) |
| whorl | 1 | count | children per node: > 1 = whorls (pine/spruce tiers) |
| break_below | 0 | > 0: only stems attached below this fraction of their parent snap (forest self-pruning: dead stubs under the live crown) |

## Leaf spray cards
`textures/leaves/eztree/{oak,ash,aspen,pine}.png` are whole sprays on one card (MIT, from ez-tree; `fetch_datasets.py` downloads them with their LICENSE). Use them with `leaf_atlas_cols = rows = 1`, `leaf_aspect = 1`, `leaf_cross = 1`, and `leaf_size` ≈ the spray length (0.4-0.8 m). ash = compound/pinnate leaves (African savanna and miombo trees), pine = conifer sprays, aspen = autumn yellow.

## Calibration
Heights and base radii come from the Tallo database (CC-BY-4.0, Jucker et al. 2022): genus 90th-percentile height and DBH, as named in each preset's header. All shape parameters are hand-tuned and **not calibrated**, except the oak's crown base: it was checked against TLS scans (`datasets/scans`; see `memory/research_quercus_tls.md`). `tests/test_allometry.py` (ctest `allometry_tallo`) compares each tree preset's crown radius / height with the Tallo genus p5-p95.

## Weber & Penn set
`presets/weber_penn/` holds the Weber & Penn (1995) parameter sets from weber-penn-py, whose provenance is unverified. They are generated by `scripts/weber_penn_to_mimea.py`; its header documents every mapping, approximation and unmapped parameter. Re-run the script instead of editing these files by hand.

## PlantFactory PlantCatalog coverage
`presets/catalog/` holds one preset per PlantCatalog entry (187 entries, 2019.1-2023.3), generated by `scripts/make_catalog.py` from `scripts/plantcatalog_inventory.txt` (names from e-on's public species lists). `presets/catalog/INDEX.md` maps every entry to its preset, archetype, variant and size source. These are clean-room equivalents: same species and variant, not copies of PlantFactory's models.

## African / Tendaguru set
coconut, baobab, umbrella_thorn, fever_tree, marula, mopane, miombo (Brachystegia), julbernardia, sausage_tree, doum_palm, borassus_palm, candelabra_euphorbia, mango, cashew, tamarind, mpingo, mninga, pod_mahogany, red_oat_grass, elephant_grass, sisal. Sizes are Tallo species p90 where measured (see each header).

## Coverage of PlantFactory vegetation categories
| PlantFactory category | Mimea presets |
|---|---|
| Broadleaf Trees | oak, maple, birch, willow |
| Coniferous | pine, spruce |
| Palms | palm |
| Bushes | shrub, rose |
| Climbers | ivy |
| Ground Covers | clover, fern |
| Grasses & Weeds | grass, bamboo |
| Perennials | lavender, fern |
| Flowers | daisy, tulip, rose |
| Succulents (incl. cacti) | agave, aloe, saguaro |
| Water Plants | water_lily |
| Tropical | banana, bamboo, palm |

Every generated plant stays above the ground (y ≥ 0). Stems creep along the ground, and leaf tips are lifted.
