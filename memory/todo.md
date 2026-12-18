# Roadmap & Tracker

Legend:
- `[x]` done, with the date.
- `[ ]` open.
- ~~struck through~~ means the requirement changed; the replacement follows with the reason.

## M0 - Foundations (2026-12-18)
- [x] Clean-room decision: `app/` is a closed-source binary, and the ASWF proposal (#1059) was declined. The source is not public yet.
- [x] C++17 + CMake core with no third-party dependency in the core.
- [x] Preset format and validating parser (unknown keys are errors, safe names).
- [x] Deterministic skeleton generator: trunk + 3 branch orders, multi-trunk, crown shapes, curvature, gravity.
- [x] Tube meshing with parallel-transport frames; leaf cards from atlas cells.
- [x] LOD chain 0-3 with nested leaf subsets, plus a billboard LOD with a baked 512 px impostor.
- [x] Exporters: glb, usda (variant set), obj, FBX.
  - ~~Hand-written ASCII FBX writer~~ → **Autodesk FBX SDK** backend, binary and ASCII. Reason: the user chose the SDK as the key dependency for reliability; it is the reference implementation, including `FbxLODGroup`.
- [x] CLI with `--json` report (timings, peak RSS, per-LOD stats).
- [x] MCP server (stdio, stdlib Python) with tools `list_presets`, `get_preset`, `generate_plant` (overrides).
- [x] Blender add-on (verified headless in Blender 5.3).
- [x] 8 presets calibrated to Tallo genus p90 height/DBH: oak, pine, spruce, birch, willow, maple, palm, shrub.
- [x] Dataset fetcher (resumable, size checks, lock manifest): CC0 textures, Tallo, BAAD, Weber-Penn params, Quercus TLS sample, Bentley Plant Catalogs (local only).
- [x] Tests: unit, integration (FBX SDK readback), regression baseline, perf, CLI smoke, MCP e2e.
- [x] Conformance: Khronos glTF validator 0/0 on all presets; USD, OBJ and FBX import in Blender with matching triangle counts.
- [x] Governance docs (12 files).
- [x] Linux (GCC 14, Docker) build + ctest without the FBX SDK: 0 warnings, 3/3 passed (2026-12-18).

## M0.5 - PlantFactory vegetation coverage (2026-12-18)
- [x] Category coverage: all 13 PlantFactory vegetation categories (from `app/Environment/categories.xml`) have at least one preset; 22 presets in total.
- [x] Generator features: basal rosettes, curved/shaped/thick leaves, pinnate leaflets, flower heads, ribbed stems, planar climbers, ground clamp, rosette-only plants.
- [x] LOD fixes: stem culling relative to trunk radius; petals never dropped; at least ~8 leaves kept.
- [x] Species-level coverage: 187/187 PlantCatalog entries have a preset in `presets/catalog/` (see INDEX.md), from the public species lists.
  - ~~Match PlantFactory plants 100%~~ → species/variant coverage 100%, geometry clean-room. Reason: PlantFactory's plant data is proprietary (EULA §6/§7), stored in `.zeon` archives that cannot be inspected, and copying it would make the Apache-2.0 project infringing. ~~Use Ghidra on PlantFactory~~ → declined for the same reason; use the user manual, the literature, field data and Bentley's eventual source release instead.
- [x] African set: 21 presets (coconut with nuts, baobab, acacias, miombo, Tendaguru coastal-forest trees, savanna grasses, sisal).
- [x] Realism features: fruits (hanging / on axis), wobble, trunk bulge, umbrella crowns, prop roots, elevation, leaf litter, bark normal maps + glTF tangents, tip caps, leaf-cluster cards.
- [x] Quality pass on weak presets: eucalyptus (tinted pendulous clusters, pale smooth bark), royal poinciana and jacaranda (flat crowns, flowering through the crown), bottle palm (bulge), Bird's Nest spruce (flattened mound), umbrella thorn (flat top), mossy bark for colonised variants.
- [x] ez-tree review (MIT, github.com/dgreenheck/ez-tree, eztree.dev): adopted crossed leaf cards, rounded canopy normals, growth force, world-scaled bark UVs, roughness maps, wind weights (UV2), tints, leaf spray textures and 11 CC0 ambientCG barks. Re-implemented in C++, no code copied.
- [ ] Live editor like eztree.dev: a small web or desktop preview with sliders, seed, LOD toggle and triangle/time stats (candidates: Mimea core compiled to WebAssembly plus three.js, or a Dear ImGui desktop viewer).
- [ ] Engine wind shaders that read UV2 (Unity Shader Graph subgraph, Unreal material function, Blender geometry nodes).
- [ ] Autumn and seasonal variants (aspen spray texture is already downloaded).
- [x] Bark textures: 15 CC0 sets (Poly Haven ×4, ambientCG ×11); leaf sprays: ez-tree oak/ash/aspen/pine (MIT).
- [ ] Read the PlantFactory user manual (`app/Documentation/TPF Documentation.pdf`; needs pdftotext) for the feature list, and compare features, not data.
- [x] Stem end caps (blunt tips are domed).
- [ ] Flower centre disc (daisy, sunflower) and cattail/spike heads.

## M0.7 - Mimea 0.2: rename, studio, harness (2026-12-18, in progress)
- [x] Rename Sylva -> Mimea everywhere (code, binaries, env vars MIMEA_*, MCP server, integrations, docs). Historical handover entries are kept as written.
- [ ] `VERSION` file as the single source of truth (CMake project version, generated `mimea_version.h`, CLI/MCP/studio report it, ctest checks it).
- [ ] Parameter registry (one table drives parser, serializer, studio UI, MCP schema and docs) + `to_text()` round-trip.
- [ ] Logging layer (levels, stderr/file/callback sinks, thread-safe) + `--log-level/--log-file`; errors carry context everywhere.
- [ ] CLI `render` ("eyes": PNG views/LOD sheet) and `verify` (budgets: tris, file sizes, time, memory, LOD monotonic, textures, ground, glb re-read) -> JSON report, non-zero exit on failure.
- [ ] MCP harness: verify_plant, render_plant (image content), inspect_asset; e2e harness test.
- [ ] Mimea Studio (Dear ImGui docking, GLFW, OpenGL 3.3): dark theme, Lucide icons, Inter font, library browser, properties from registry, viewport (orbit/pan/zoom, LODs, wireframe, wind preview), asset report, console, export, undo/redo, shortcuts, toasts, async generation.
- [ ] Studio tests: state/undo/library unit tests + headless ImGui smoke test of every panel; CI builds the studio on Linux/macOS/Windows.

## M1 - Verify in every host (next)
- [ ] Unity 6000.4: import FBX and glb (glTFast), check LODGroup creation and thresholds. `integrations/unity` is UNTESTED.
- [ ] Unreal 5.x: run `mimea_unreal.import_fbx`, confirm a single StaticMesh with 4 LODs, and test with Interchange on and off. UNTESTED.
- [ ] Maya 2025+: FBX LOD group → `lodGroup`; USD variant switching via mayaUsd. UNTESTED.
- [ ] Windows build with MSVC, with and without the FBX SDK (`libfbxsdk-md.lib` path glob is UNVERIFIED).
- [ ] Linux build with the FBX SDK (library path layout UNVERIFIED).
- [ ] Run `usdchecker` on the .usda output (OpenUSD tools not installed here).
- [ ] Put `codebase/` under git and enable the CI workflow (`.github/workflows/ci.yml`).

## M2 - Quality
- [ ] Multi-view impostor (one view per crossed quad, or an octahedral atlas) plus a normal map for the impostor.
- [ ] Configurable impostor resolution and compressed PNG (currently stored deflate, ~1 MB; marked `ponytail:`).
- [ ] Bark normal/roughness maps in materials (already downloaded: `*_nor_gl_1k.jpg`, `*_rough_1k.jpg`).
- [ ] Atlas cell orientation parameter, so LeafSet030 (sideways oak leaves) and Foliage001 (grass) become usable.
- [ ] Conifer needle-cluster texture (PineNeedles001 is dead brown needles, so conifers are untextured cards for now).
- [ ] Branch-collar blending and trunk root flare geometry.
- [ ] Wind: per-vertex hierarchy weights in vertex colours (engine-agnostic sway).
- [ ] Seasonal variation (leaf colour or density curves).

## M3 - Data-driven calibration
- [ ] Fit `length`, `down_angle` and `branches` per genus against the Quercus TLS point clouds (`datasets/scans`).
- [ ] Convert the Weber & Penn 1995 parameters (`datasets/presets/weber_penn_presets.json`) into Mimea presets, citing the paper. The provenance of the MIT repo's values is unverified.
- [ ] Crown-radius allometry from Tallo (`crown_radius_m`) as a validation metric in tests.

## M4 - Performance
- [ ] Reserve vertex buffers from the skeleton counts (profile first).
- [ ] Parallel batch generation (`mimea batch dir/`) with one plant per thread.
- [ ] Binary USD (.usdc) when OpenUSD is available, since usda is ~11 MB of text for oak.
