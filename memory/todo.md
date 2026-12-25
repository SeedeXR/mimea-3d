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
- [x] Blender add-on (verified headless in Blender 5.3). `import_plant` takes glb, fbx and usda; ctest `blender_import` checks LODs, per-part materials, images, vertex colours, wind UV and modifier for oak, monstera, mpingo (2026-12-19).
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
- [x] Engine wind shaders, Unity: compiled in Unity 6000.4.8f1 / URP 17.4.0 (2026-12-19, batch test `integrations/unity/Tests/run_unity_test.py`). `Mimea/Foliage` compiles all 3 passes (base variant, vertex + fragment) for Metal, Vulkan, D3D and GLES3x. `MimeaWind.hlsl` compiles as an include (float and half). Axes and units were measured: FBX and glTFast both give (-x, y, z) in metres, scale 1. The glTFast V flip was measured too (glb uv1.y == 1 - FBX uv1.y on every vertex), so `Mimea/Foliage` now has a "Wind UV from glTF" toggle.
  - [x] Unity: wind on screen: `run_unity_test.py --capture` renders oak, bamboo and seagrass with Metal through URP at Beaufort 0/6/10 and three sea states; frames change with weather and time, shading (vertex colour, textures, two-sided leaves) looks right (2026-12-19).
  - [ ] Unity: a Shader Graph sample. Not built: .shadergraph is an undocumented JSON format with no public authoring API, so a generated graph would be fragile; Mimea/Foliage covers URP and the README gives the 2-minute Custom Function setup (MimeaFlow + MimeaPush).
- [x] Engine wind shaders, Unreal: axis/unit/V assumptions MEASURED in UE 5.9 (Mimea x,y,z m -> Unreal X,Z,Y cm, V = 1 - v, both importers).
  - ~~Unreal: compile the single-layer `MimeaWind.ush`~~ -> replaced by the research-based flow model (`integrations/WIND.md`, 2026-12-19): `mimea_unreal.import_plant` builds `MPC_MimeaFlow` + two master materials and compiles them with the Metal renderer in `run_unreal_test.py`. Reason: the user asked for wind from breeze to storm and for sea plants; the old wobble had no direction, lean, gusts or layers.
  - [x] Unreal: wind on screen: `run_unreal_test.py --capture` renders through Scene Capture (Metal) at Beaufort 0/6/10 and sea states with the MPC time control; frames change with weather and time (2026-12-19).
- [x] Autumn and seasonal variants: any deciduous preset with `season` > 0.
- [x] Bark textures: 15 CC0 sets (Poly Haven ×4, ambientCG ×11); leaf sprays: ez-tree oak/ash/aspen/pine (MIT).
- [x] Read the PlantFactory user manual and compare features, not data: `memory/plantfactory_feature_gap.md` (2026-12-19).
- [ ] PlantFactory gaps (ranked in plantfactory_feature_gap.md): baked wind animation export (L); per-branch pivot
  hierarchy (M); branch-to-card baking (M-L); export texture options (M); configurable LOD chain (M); alpha-fitted
  leaf cards (S); age and health (M); growth around objects and more forces (M); welded junctions/quads (M);
  growth simulation or deeper recursion (L).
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

## M0.8 - Textures for every species, marine catalogue (2026-12-19)
- [x] Bark on every species: generated seamless bark (`src/barktex.cpp`; 6 patterns, colour + normal + roughness) is the fallback when no photo is present. Rules in `scripts/texture_rules.py` (core presets written explicitly, catalog derived per genus).
- [x] PlantFactory bark photos for the catalog equivalents, local only: `fetch_datasets.py --only plantfactory` links the installed library; `bark_local` (69 catalog presets: acacia, conifer, pine, ficus, date/short/tall palm, white oak). Never published: `publish_hf.py` refuses any reference to `datasets/proprietary/`.
- [x] Leaf texture on every leafy species: generated (`leaf_gen`) for the 129 colour-only ones. New outlines 8 palmate-lobed, 9 water lily, 10 lotus, 11 strip (shaped meshes); parallel venation; margin teeth.
- [x] glTF image URIs percent-encoded (spaces in texture names); `mimea verify` decodes them.
- [x] Marine catalogue, `presets/marine/` (35): 14 seagrasses and 21 seaweeds, sourced (`memory/research_sea_plants.md`), generated by `scripts/make_marine.py`; published with the core plants.
- [x] Bark from field photos, the artist workflow (2026-12-19): `scripts/bark_from_photo.py` (cut-out trunk photo -> straightened, light-flattened, vines painted out, seamless colour/normal/roughness), `scripts/bark_stats.py` (measures palette, fissures, elongation, lichen, relief; used to compare photo vs generated), `scripts/blender_bark_material.py` (Blender node material: texture bombing with height-blended joins, macro variation, crevice darkening, height-masked lichen, all 4D-torus noise so the bake tiles; bakes 2048 JPEG maps, saves the .blend). First set: 3 Tendaguru photos (2 living bark, 1 dead wood) in `datasets/textures/bark/tendaguru/` (local; not yet published or assigned to species: waiting for the species names and the user's licence choice).
- [x] Tendaguru bark set published as CC BY 4.0 (user's choice; credit "Tendaguru bark set, Mimea project (SeedeXR)"): cut-outs only, never the original photos (no GPS in them, but one frame shows a person). Species research (agent, sources in the handover): living tree = Dalbergia melanoxylon (mpingo) at medium confidence from spine-tipped short shoots, crooked stem, strip-flaking bark, rocky hill thicket; runner-up Terminalia sericea. Per the user ("put it as a variable to the most close"): `mpingo` uses bark set b; new `mpingo_snag` (dead, leafless) uses the dead-wood set.
  - [ ] Confirm the species: compound leaves with 7-13 leaflets, flat papery pods, or a slash showing near-black heartwood would confirm mpingo.
- [x] ~~Procedural "flaky" and "dead wood" bark patterns calibrated only on statistics~~ dropped: they matched the numbers but looked like cartoons (stained-glass cells, dot lichen). Replaced by the photo-based Blender material above.
- [x] Generated furrowed and plated bark did not tile vertically (v was rescaled before a periodic lookup); fixed.
- [x] Palm crowns (coconut and the 7 catalog palms built on it): ~100 leaflets a side instead of 45, fronds ascending (less gravity), 2026-12-19. Catalog olives: leafy-spray cards (new leaf outline 12) with silvery undersides: a full crown at 24k instead of 88k triangles (2.4 MB instead of 18 MB).
- [x] Marine sizes: fruit_size is a RADIUS; sea grapes, Sargassum bladders, Eucheuma spines and the bull kelp bulb had been entered as diameters (twice too big) and are fixed; unsourced bladder sizes are marked as estimates; generator floors lowered (fruit radius 0.3 mm, leaf 2 mm). Coral weed: pink axes with pale tips.
- [x] ~~Halimeda: chains of plate cards read like lettuce~~ -> rebuilt as chains of thick calcified segments (`leaf_arrangement = 2`), each turned into its own plane, 18.8k triangles (2026-12-19).
- [x] Meadows: `mimea scatter` (blue noise, measured seagrass densities) + `import_meadow` in Blender, Unreal and Unity (2026-12-19).
- [x] ~~PlantFactory leaf images~~: decided not to use (they are sprays cut for PlantFactory's own geometry; Mimea's generated leaves and open textures cover all presets).
- [x] Catalog archives mirrored in a private HF dataset (sha256 list included); local copies deleted; `local_install.py` (git-ignored) restores them from the mirror or Bentley (2026-12-19).
- [ ] PlantFactory executable is not in `app/` (only libraries, docs, plugins): catalog plants cannot be opened or exported with PlantFactory here.

## M1 - Verify in every host (next)
- [x] Unity 6000.4.8f1 + URP 17.4.0 + glTFast 6.14.1 (2026-12-19, batch mode, macOS): FBX and glb of oak, monstera and mpingo import. LODGroup: 4 LODs at 0.5/0.25/0.1/0.02, billboard without shadows. FBX path via the postprocessor, glb path via Tools > Mimea > Add LOD Group. Materials, textures, vertex colours and wind uv1 match between FBX and glb. Re-runnable: `python3 integrations/unity/Tests/run_unity_test.py --project <tmp dir> --datasets <datasets>` (recreated 2026-12-19, 134 checks ALL PASS, ~75 s, needs ~2 GB free while running; deletes the project afterwards). Not in ctest: it needs a licensed Unity and package downloads. Fixed on the way: (1) the menu threw MissingComponentException (`GetComponent() ?? AddComponent()` keeps the Editor's fake-null), now TryGetComponent; (2) the FBX exporter put per-polygon materials on layer 1, so Unity made one submesh per LOD with the default material. Materials now go on layer 0 (`tests.cpp` checks it). This probably also affected Unreal and Maya.
  - [ ] Unity on Windows/Linux editors, HDRP or the Built-in pipeline, and older URP 14-16: not run.
- [x] Unreal 5.9 (2026-12-19, headless `-nullrhi`, macOS): `python3 integrations/unreal/run_unreal_test.py --datasets <datasets/>` PASSES (138 checks) for oak, monstera and mpingo with Interchange (the 5.9 default) and the legacy FBX importer: one StaticMesh, 4 LODs, triangle counts equal to `mimea --json`, 3 material slots (bark/leaf/impostor) with the right slot per section (the slot-0 bug is gone), textures, vertex colours, 2 UV channels (wind in 1, lightmap in 2). Project + DDC stay in a temp dir (~0.33 GB) and are deleted. Fixed in `mimea_unreal.py`: legacy import came in 100x too small and dropped triangles (now convert_scene_unit), legacy ignored vertex colours (now REPLACE), both auto-computed LOD screen sizes (now set to 1.0/0.5/0.25/0.1). Results: `integrations/unreal/TEST_RESULTS.md`.
  - [ ] Unreal: Windows/Linux editors, other UE 5.x versions, Nanite: not run (not installed here). The Metal compile is done.
- [x] Maya 2027 + mayaUsd 0.37 (2026-12-19, mayapy, macOS): ctest `maya_import` (`tests/test_maya_import.py`). FBX: one lodGroup, 4 LODs, screen-height thresholds 50/25/10 %, triangles = `--json`, bark and leaf on separate shading groups (the material-slot fix holds), `mimea_wind` UV set, colorSet0. USD: proxy stage keeps the 4-variant `lod` set with `mimea_wind`; `mayaUSDImport` gives LOD0 with UV set, displayColor and materials. Fixed: relative texture paths (impostor, generated textures) resolved against the Maya project, not the FBX, so they were missing; `import_fbx` now anchors them to the FBX folder.
  - [ ] Maya 2025/2026, Windows/Linux Maya, and the viewport look (lodGroup switching on screen, OpenPBR shading): not run.
  - [x] FBX exporter writes `RelativeFilename` relative to the CLI's working directory, not the FBX (FbxFileTexture::SetFileName gets a relative path). Maya/Blender use `FileName` so it is harmless there; fix if another host reads `RelativeFilename`. FIXED 2026-12-19: Filename is now the absolute path from the FBX's resolved folder, so the SDK derives a correct RelativeFilename (same-folder files get the SDK's leading '/'); tests.cpp checks it from a different working directory.
- [x] Windows with the FBX SDK: the glob was wrong (SDK 2020.3.9 has lib/x64/release, no vs20xx level; found by listing the installer with 7-Zip); fixed (x64/arm64); CI job `fbx` builds and tests it (2026-12-19). Without the SDK: CI `build`.
- [x] Linux with the FBX SDK: the glob was wrong (lib/release/libfbxsdk.a); fixed and verified in Docker (Ubuntu 22.04 amd64, SDK 2020.3.9: builds, 9/9 tests, fbx: yes); CI job `fbx` (2026-12-19).
- [x] OpenUSD 26.11 validators: 0 errors on 6 representative files; follow-ups applied (extent, float2 wind, displayColor, unused materials, unique names).
- [x] `codebase/` is the git repo SeedeXR/mimea-3d; CI builds, tests and packages on macOS, Windows and Linux.

## M2 - Quality
- [x] Multi-view impostor: one view per crossed quad (3:1 atlas) plus a tangent-space impostor normal map. (Octahedral atlas: not needed so far.)
- [x] Configurable impostor resolution (`impostor_size`, px per view); compressed PNG.
- [x] Bark normal/roughness maps in materials (`bark_normal`, `bark_roughness`; used by baobab, fever tree and others).
- [x] Atlas cell orientation (`leaf_atlas_rotate`).
- [x] Generated conifer needle sprays (`leaf_outline = 7`), used by spruce and its catalog relatives.
- [x] Branch collars (`collar`) and surface roots (`roots`, `root_reach`, `root_thickness`).
- [x] ~~Wind: per-vertex hierarchy weights in vertex colours~~ -> UV1 = branch bend weight (continuous across junctions) + limb phase, UV2 = leaf flutter + leaf phase, per-plant response in exports (WIND.md). Reason: vertex colours already carry AO and leaf tint.
- [x] Blender: flow model as Geometry Nodes (`mimea_blender.flow_math`), glb/FBX/USD, matches the Python reference to 0.04 mm (2026-12-19).
- [x] Wind interaction: 4 interactors (footsteps, vehicles, divers) in every engine (2026-12-19).
- [x] Jenga Dunia integration, Mimea side (2026-12-19/20): `mimea info` (habitat depth ranges for 11 sea plants), `--portable` (race-safe), mimea-instances/mimea-weather v1 readers, per-plant local flow (wind, wind_dir, water, water_dir) in every engine, instanced meadows (Blender GN bands, Unreal HISM + custom data, Unity MimeaMeadowRenderer); contract `integrations/JENGA_DUNIA.md`; tested on JD's real fixtures.
- [x] Maya wind and meadows (owner: "build maya support", 2026-12-20): mimeaFlow deformer (shared flow_math with numpy), add_wind/set_weather/load_weather/set_time/import_meadow (exact <= 200, instancer with banded drivers above); test_maya_wind: equals flow_math to 1.8e-8 m.
- [x] Maya speed: C++ mimeaFlow deformer (integrations/maya/plugin, CMake when Maya is found, shipped in packages): 4.1 ms vs 51 ms per frame on a 47k-vertex oak; JD coast 0.20 s vs 1.9 s per frame (2026-12-20).
- [x] Materials: relief, mesh noise, emission, bloom (Studio), light through leaves and inside solid flesh, in core, exports, Studio and all four engines (2026-12-25).
- [ ] Maya: prebuilt plug-ins for other Maya versions/platforms (Windows .mll, Linux .so) need those Mayas or their devkits.
- [ ] Jenga Dunia: JD-side plugins and docs are built in the JD session; Mimea re-tests its importers on JD's 10^5/10^6 fixtures (474k, 936k) in Blender.
- [ ] Wind: full pivot hierarchy (per-branch pivots, Pivot Painter style) for hero trees; multiple wind zones; vortices (L).
- [x] Wind: watched on screen in Unity and Unreal through render captures (Unity Shader Graph sample: see above).
- [x] Seasons (`deciduous`, `season`, `autumn_color`): turning per cell/leaf, leaf fall, recoloured photo textures.

## M3 - Data-driven calibration
- [~] Fit `length`, `down_angle` and `branches` per genus against the Quercus TLS point clouds (`datasets/scans`). The oak crown base is done (`memory/research_quercus_tls.md`). Still open: branch angles (needs the TreeQSM files from Zenodo 10817201), the oak crown width (wider than the scans), and the fact that every preset grows above its `height`.
- [x] Convert the Weber & Penn 1995 parameters (`datasets/presets/weber_penn_presets.json`) into Mimea presets, citing the paper. The provenance of the MIT repo's values is unverified. Done: `scripts/weber_penn_to_mimea.py` → `presets/weber_penn/` (4 species).
- [x] Crown-radius allometry from Tallo (`crown_radius_m`) as a validation metric in tests (`tests/test_allometry.py`, ctest `allometry_tallo`). With the datasets present it fails for 9 presets: birch, cashew, maple, mopane, mpingo, pod_mahogany, spruce, umbrella_thorn and willow. Those presets still need fixing.

## M4 - Performance
- [x] ~~Reserve vertex buffers~~ Profiled first: build_lod is ~1% of the time, so not worth it. The real hotspots were the impostor bake (~70%, now 1.67x faster: incremental edge functions, depth test first) and PNG deflate (~17%).
- [x] `mimea batch <dir>`: one plant per thread, byte-identical to serial, 5.3x faster on 10 cores (ctest `cli_batch`).
- [x] Binary USD: `scripts/usda_to_usdc.py` (usd-core; oak 8.5 -> 3.8 MB, prims and LOD variants checked).
