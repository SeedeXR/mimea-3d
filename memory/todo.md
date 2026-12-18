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
- [x] ~~Live editor like eztree.dev~~ Delivered as Mimea Studio (Dear ImGui desktop: sliders, seed, LOD/compare, triangle/time stats). A WebAssembly build stays optional.
- [x] Engine wind shaders that read UV2, Blender: Geometry Nodes modifier in `integrations/blender` (import checkbox, Object > Add Mimea Wind, `add_wind()`), tested headlessly by ctest `blender_wind` (leaves move, anchored verts don't, matches the studio formula to 1e-6).
- [ ] Engine wind shaders, Unity/Unreal: WRITTEN BUT UNTESTED. `integrations/unity/Shaders` (`MimeaWind.hlsl` Custom Function + `Mimea/Foliage` URP shader), `integrations/unreal/MimeaWind.ush` + README (Custom node). Check in the engines: compile, axis/unit assumptions, glTFast V flip.
- [x] Autumn and seasonal variants: any deciduous preset with `season` > 0.
- [x] Bark textures: 15 CC0 sets (Poly Haven ×4, ambientCG ×11); leaf sprays: ez-tree oak/ash/aspen/pine (MIT).
- [ ] Read the PlantFactory user manual (`app/Documentation/TPF Documentation.pdf`; needs pdftotext) for the feature list, and compare features, not data.
- [x] Stem end caps (blunt tips are domed).
- [x] Flower centre disc (`flower_disc`). Cattail/spike heads: `fruit_axis` already covers them.

## M0.7 - Mimea 0.2: rename, studio, harness (2026-12-18, in progress)
- [x] Rename Sylva -> Mimea everywhere (code, binaries, env vars MIMEA_*, MCP server, integrations, docs). Historical handover entries are kept as written.
- [x] `VERSION` file as the single source of truth (CMake, generated header, CLI/MCP/studio, ctest `cli_version`).
- [x] Parameter registry drives parser, serializer (exact round-trip for all 230 presets) and studio Properties.
- [x] Logging layer + `--log-level/--log-file`; studio console sink.
- [x] CLI `render` and `verify`; MCP `verify_plant`, `render_plant` (image), `inspect_asset`; e2e harness test.
- [x] Mimea Studio: docked panels, Lucide + Inter, registry properties, MSAA viewport with LODs/auto LOD/wind/wireframe, Inspect, export, console, undo/redo, shortcuts, toasts, atomic saves, unsaved-changes guard.
- [x] Studio headless tests + CI builds the studio on Linux/macOS/Windows (Linux verified in Docker).
- [x] All 230 presets pass `mimea verify` (leaf/petal ground lift at emit time; tube vertices clamped to the ground; catalog seedlings/litter use small single cards; 4 presets brought inside budgets).
- [x] FBX SDK licence reviewed: Mimea binaries linking the SDK may be redistributed (section 1.1.3) with the section 1.1.5 notice (CLI `--licenses`, About box, THIRD_PARTY.md); the SDK files themselves stay out of the repo.
- [x] Release packaging: `scripts/package.py` (DMG / NSIS+ZIP / DEB+TGZ, `--with-datasets`), app icon from the Mimea logo, `.mimea` + `.species` file associations with the icon, CI builds and uploads installers.
- [ ] Developer ID signing + notarization run (needs an Apple Developer account; code path written, untested).
- [ ] Windows installer: click through install, `.mimea` double-click and uninstall on a real Windows machine (CI only builds it).
- [x] Linux packages built on ubuntu-22.04 (glibc 2.35) plus an AppImage (linuxdeploy), checked in CI; AppImage also built and run locally in Docker.
- [x] ~~Decide the public dataset download URL~~ The dataset is public (2026-12-19); in-app Download (curl-based, resumable) and page link use it.
- [x] Houseplants: procedural leaf textures (outline, veins, fenestration, variegation, gloss) and 8 houseplant presets + taro, sizes from cited sources.
- [x] Two-tone leaves (`leaf_back`): single-sided back layer, own underside texture for generated leaves; Calathea (feathered) and Begonia (spots) patterns.
- [x] Houseplants uploaded. Rule (user): core plants publish automatically with `scripts/publish_hf.py`; PlantFactory-catalog equivalents never (local use only, removed from the dataset).
- [x] `break_below`: self-pruning stubs under the live crown (catalog forest variants).
- [ ] Verify the in-app download on Windows (curl.exe from System32) and Linux desktops by hand; CI covers it with file:// URLs only.
- [x] Studio: native Open/Save As/folder dialogs (nativefiledialog-extended; Linux via xdg-desktop-portal), Open Recent (persisted), Library thumbnails (list + grid, disk-cached), side-by-side LOD compare, Reveal in file manager.
- [ ] Native dialogs and Reveal on Windows and Linux desktops: built and unit-tested with fakes, but not yet clicked through by a person.

## M1 - Verify in every host (next)
- [ ] Unity 6000.4: import FBX and glb (glTFast), check LODGroup creation and thresholds. `integrations/unity` is UNTESTED.
- [ ] Unreal 5.x: run `mimea_unreal.import_fbx`, confirm a single StaticMesh with 4 LODs, and test with Interchange on and off. UNTESTED.
- [ ] Maya 2025+: FBX LOD group → `lodGroup`; USD variant switching via mayaUsd. UNTESTED.
- [ ] Windows build with MSVC, with and without the FBX SDK (`libfbxsdk-md.lib` path glob is UNVERIFIED).
- [ ] Linux build with the FBX SDK (library path layout UNVERIFIED).
- [x] OpenUSD 26.11 validators: 0 errors on 6 representative files; follow-ups applied (extent, float2 wind, displayColor, unused materials, unique names).
- [x] `codebase/` is the git repo SeedeXR/mimea-3d; CI builds, tests and packages on macOS, Windows and Linux.

## M2 - Quality
- [x] Multi-view impostor: one view per crossed quad (3:1 atlas) plus a tangent-space impostor normal map. (Octahedral atlas: not needed so far.)
- [x] Configurable impostor resolution (`impostor_size`, px per view); compressed PNG.
- [x] Bark normal/roughness maps in materials (`bark_normal`, `bark_roughness`; used by baobab, fever tree and others).
- [x] Atlas cell orientation (`leaf_atlas_rotate`).
- [x] Generated conifer needle sprays (`leaf_outline = 7`), used by spruce and its catalog relatives.
- [x] Branch collars (`collar`) and surface roots (`roots`, `root_reach`, `root_thickness`).
- [ ] Wind: per-vertex hierarchy weights in vertex colours (engine-agnostic sway).
- [x] Seasons (`deciduous`, `season`, `autumn_color`): turning per cell/leaf, leaf fall, recoloured photo textures.

## M3 - Data-driven calibration
- [~] Fit `length`, `down_angle` and `branches` per genus against the Quercus TLS point clouds (`datasets/scans`). The oak crown base is done (`memory/research_quercus_tls.md`). Still open: branch angles (needs the TreeQSM files from Zenodo 10817201), the oak crown width (wider than the scans), and the fact that every preset grows above its `height`.
- [x] Convert the Weber & Penn 1995 parameters (`datasets/presets/weber_penn_presets.json`) into Mimea presets, citing the paper. The provenance of the MIT repo's values is unverified. Done: `scripts/weber_penn_to_mimea.py` → `presets/weber_penn/` (4 species).
- [x] Crown-radius allometry from Tallo (`crown_radius_m`) as a validation metric in tests (`tests/test_allometry.py`, ctest `allometry_tallo`). With the datasets present it fails for 9 presets: birch, cashew, maple, mopane, mpingo, pod_mahogany, spruce, umbrella_thorn and willow. Those presets still need fixing.

## M4 - Performance
- [x] ~~Reserve vertex buffers~~ Profiled first: build_lod is ~1% of the time, so not worth it. The real hotspots were the impostor bake (~70%, now 1.67x faster: incremental edge functions, depth test first) and PNG deflate (~17%).
- [x] `mimea batch <dir>`: one plant per thread, byte-identical to serial, 5.3x faster on 10 cores (ctest `cli_batch`).
- [x] Binary USD: `scripts/usda_to_usdc.py` (usd-core; oak 8.5 -> 3.8 MB, prims and LOD variants checked).
