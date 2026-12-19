# PlantFactory vs Mimea: feature comparison (2026-12-19)

Source: the PlantFactory 2024 reference manual (`app/Documentation/TPF Documentation.pdf`, 932 pages; page numbers
in brackets). Features only: no data, code or text was copied, nothing was decompiled. Status: has / partial / missing.

## Where Mimea is ahead
Automation (CLI, batch, verify, MCP server), glTF export, tested Blender/Unity/Unreal/Maya integrations, a
research-based wind and water model with per-species response, sea plants. The manual documents no general Python API.

## Summary by area
- **Modelling**: node graph, MetaNodes, loops (64, 287-510): missing (Mimea: fixed parameters, 4 stem levels).
  Child distribution, whorls, phyllotaxis, caps, flares, roots: has. Pruning: partial (no radius reduction).
  AutoGrowth simulation with buds, apical dominance, light (575-622): missing. Global biases (attractor,
  repeller, swirl, cone; 69-70): partial (force, gravity, curve, wobble). Junction blending/subdivision (570):
  partial (collar only). CutOutLeaf alpha-fitted outlines (663-680): partial. Age and health (68): missing.
  Growing on objects (70, 533): partial (ground, wall plane). Manual painting/touch-up (266-282), GoZ: missing.
- **Materials**: layered/mixed/procedural material graphs (173-500): partial (fixed slots, hard-coded bark and
  leaf generators). Seasonal sets (241-248): partial. Up to 8 vertex colour sets (93): partial (AO + leaf shade).
- **LOD/export**: geometry targets, quads (78): partial (triangles). LOD count/boost/pixel triggers (80-82):
  partial (fixed 1-4). Envelope hull (83): missing. Formats (744): Mimea glb/usda/obj/fbx; no Alembic/GoZ.
  Bake materials to atlases, UDIM, channel packing, normal-green flip, alpha merge (748-750): missing/partial.
  Global scale and axis (744): missing (integrations convert). Leaf-cluster (branch-to-card) export (770-778):
  missing. Billboard with normal/PBR maps (747): has.
- **Wind/animation**: breeze/flutter (71-74): has (research model). Baked animation export: static/animated bones,
  point caches, cyclic, fps (750-751): missing. Pivot Painter 2.0 (784-787): partial (one phase per limb).
  Skinning rig (79): missing.
- **Integration/UI**: host plugins with live editing (779-784): partial. Nanite (784): untested. Scattering: n/a in
  PlantFactory (handed to Vue); Mimea: meadow scatter (2026-12-19). Built-in path tracer (792-881): partial.

## Top gaps worth building (ranked; size)
1. Baked wind animation export: bones or point caches, cyclic, FBX/USD/Alembic (L).
2. Per-branch pivot hierarchy for wind, Pivot Painter 2.0 style, up to 4 levels (M).
3. Branch-to-card baking: render twigs to colour/normal/opacity/AO atlases for mid LODs (M-L).
4. Export texture options: shared atlas, padding, ORM packing, DirectX/OpenGL normal flip, per-LOD sizes (M).
5. Configurable LOD chain: count, ratio, envelope hull (M).
6. Alpha-fitted leaf cards: tight polygons around atlas alpha to cut overdraw (S).
7. Age and health parameters: seedling to mature, damaged, dead (M).
8. Growth around objects and more growth forces: attractor, repeller, cone, crown volumes (M).
9. Hero-quality branch meshes: welded junctions, quad/subdivision-friendly (M).
10. Growth simulation or deeper recursion beyond 4 levels (L).
