# Handover Log

Append-only. Newest entry at the top. Timestamps are local time, `YYYY-MM-DD hh:mm:ss`.

---

## Session 1v: 2026-12-25 (request: review the whole codebase; displacement, alpha, emissive, bloom, noise displacement, subsurface scattering; no regressions; Jenga Dunia plugin up to date)

### Built
- Species parameters (all off by default): `bark_height`, `bark_displace` (relief in metres), `bark_noise` + `bark_noise_size` (lumps in the mesh), `fruit_translucency`, `leaf_glow`, `flower_glow`, `fruit_glow`, `glow_color`. `Material` and `<name>.mimea.json` carry them; the four engine importers build full materials from that file. Studio: HDR viewport with relief, scattering, emission and bloom (key B).
- Docs: materials section with picture (`docs/user/textures-and-bark.md`), per-engine notes, meadow table, WIND.md "Rotated plants".

### Fixed
- Rotated plants took their gusts from the wrong place, and instanced plants leaned in their own directions: the pivot and interactors are turned into the plant's axes in every engine (`MimeaFlowCore::turn`); Unreal uses Instance space; Blender/Maya instanced meadows group plants by place and facing (4 bands of 8 m; 6 turns in Blender, 4 in Maya: with 8 x 6 Maya needed twice the memory and three times the frame time on a Jenga Dunia planting).
- Importing a meadow again duplicated it; it now replaces the earlier import of the SAME FILE. The first version matched by name, which would have deleted the first terrain's plants when Jenga Dunia (always `plants.json`) planted a second one: every engine test now imports a same-named twin.
- Solid tapered leaves (agave, aloe, sisal, giant airplant, noodle seagrass) ended in an open tube: they close in a point, blunt ones get a cap; test counts open edges.
- Vertices no triangle uses are dropped (coconut glb 4.36 -> 3.29 MB). Tendaguru bark rebaked without its seam. Baobab and giant sequoia bark no longer shows bands (`bark_tile` 4 and 2.5; the sequoia and Washingtonia palms no longer use local photos that do not tile). Catalog presets regenerated: 42 gain `bark_height`.
- Exporting FBX from several threads (`mimea batch -f fbx`, the Studio) crashed about one run in four: the FBX SDK is not thread-safe even with one manager per thread. `write_fbx` takes a lock; the export test writes from 6 threads. Found while testing the 20 plants of PlantCatalog 2019.1.
- `bark_displace` did nothing on the 68 catalog plants that use a local PlantFactory photo (it has no height map): with relief on, the free bark is used.
- `make_catalog.py`/`make_marine.py --help` rewrote the presets; they now print help.
- CI: the Windows build-time budget and `mimea verify` measured wall time, now the process's CPU time (`mimea::cpu_ms`); the Inter font comes from two hosts (GitHub, jsDelivr) with a checksum; retrying one host was not enough. The spruces then still took 1.6 s on Windows runners, because `ctest -j 4` puts four tests on two physical cores (old and new code take the same time locally): timed shards reserve 2 slots and an over-budget plant is timed 3 times.

### Baseline (tests/baseline.txt) and why it changed
LOD0 total 7,040,492 -> 6,366,480 triangles, LOD1 2,523,125 -> 2,187,579, both from empty triangles removed; LOD2 934,800 -> 730,330 (dead pines, agave, aloe, fescue grew on purpose); LOD3 6 -> 12 (billboards are double layers). Then the five closed-tip plants lost 2-28 % more.

### Verified
ctest 27/27; Unity, Unreal, Blender and Maya tests pass; usdchecker and gltf-validator without errors.

---

## Session 1u: 2026-12-20 (request: "don't forget to build the C++ maya deformer for speed")

- `integrations/maya/plugin/mimea_flow.cpp` + CMakeLists (Maya 2027 headers in the install; Autodesk moved the devkit out): same node name, id and attributes as the Python node; mimea_maya.load_plugin prefers it (env MIMEA_MAYA_PLUGIN, build/maya, plug-ins/), falls back to Python; packages install it in integrations/maya/plug-ins.
- test_maya_wind runs both engines: both equal flow_math (1.8e-8 m); compiled 4.1 ms vs Python 51 ms per frame (47k-vertex oak); JD Small coast 0.20 s vs 1.92 s per frame, import 2.3 s vs 8.2 s.

---

## Session 1t: 2026-12-20 (request: "build maya support"; JD contract addition world_extent_m)

- `integrations/shaders/mimea_flow.py`: the Python flow model as one module (PyMath, numpy_math); the Blender add-on embeds an exact copy between COPY markers; `tests/test_flow_copies.py` checks the copy and float-vs-numpy equality.
- Maya: `mimea_flow_deformer.py` (API 1 MPxDeformerNode: API 2.0 has none in Maya 2027; plug-in files run without __file__, so the shared module path comes from MFnPlugin.loadPath), `mimea_maya.add_wind/set_weather/load_weather/set_time/read_instances/import_meadow` (instancer via API 1 MFnArrayAttrsData; attribute `rotationAngleUnits`). Maya's FBX importer keeps V (measured: 489/489).
- Verified: ctest 16/16; Maya oak matches flow_math to 1.8e-8 m; JD Small coast in Maya: 7.4 s import, ~1.8 s/frame, 3.2 GB peak.

---

## Session 1s: 2026-12-20 (request: Mimea plugin for Jenga Dunia, terrain-aware wind on real weather, JD plugins for Blender/Maya/Unreal/Unity, detailed docs with pictures for both)

- Coordinated with the jenga-dunia session (both sessions autonomous): contract `integrations/JENGA_DUNIA.md` (JSON over CLI; glTF frame; toward_deg conventions; mimea-instances v1 with columns by name incl. water_dir; mimea-weather v1; cull_m, cast_shadows). JD builds the `terrain.mimea` op (MicroMet terrain exposure, Airy water, writers) and its engine plugins; Maya for JD waits for the owner's direct confirmation to that session.
- Mimea side: `mimea info` (+ habitat_depth_min/max params from research), `--portable` (self-contained exports; race-safe copy for parallel variants; never copies PlantFactory content), localize() in the shader core (all engines), Blender v1 reader + GN banded instancing (35,832 JD plants: 5.1 s, 0.84 GB), Unreal HISM import with 4 custom data floats, Unity MimeaMeadowRenderer (RenderMeshInstanced, per-plant LOD) + GameObject path, weather files in all three, Blender datasets preference.
- Docs: `docs/user/` (14 pages + jenga-dunia.md, 33 pictures, `scripts/make_docs_images.py`), written by a parallel worker and spot-checked.
- Verified: ctest 14/14 (new cli_portable), Blender wind test (exact, instanced, interactor, local factors vs reference), Unreal 223 checks, Unity 267 checks, JD Small fixture rendered in Blender with textures; 8 parallel --portable exports into one folder: 0 failures.

---

## Session 1r: 2026-12-19 22:30:00 to 00:30:00 (request: "check todo what's remaining and finish them")

### Done
- On-screen motion: Unity batch render with Metal (`run_unity_test.py --capture`, `Tests/MimeaRenderCapture.cs`) and Unreal Scene Capture (`run_unreal_test.py --capture`); time overrides added for both (`MimeaWeather.overrideTime`, MPC `TimeControl` / `set_time`). Frames differ between calm and storm and between two moments; images reviewed.
- Unity: Apply Wind now converts imported materials to Mimea/Foliage (textures, cull, glTF V toggle).
- PlantFactory manual read and compared (features only): `memory/plantfactory_feature_gap.md`; top 10 gaps in todo.
- Meadows: `mimea scatter` (blue-noise, `scatter_density`, measured seagrass densities) + `import_meadow` for Blender, Unreal, Unity.
- Interactors (4 spheres push plants aside) in HLSL, GLSL, Blender; Unreal MPC `Interactor0-3`; Unity `MimeaWeather.interactors`.
- FBX SDK paths: Linux (`lib/release`) and Windows (`lib/x64|arm64/release`) globs were wrong: Linux verified in Docker amd64 (builds, 9/9 tests, fbx: yes), Windows layout read from Autodesk's installer with 7-Zip; CI job `fbx` downloads the SDK (cached, never committed) and builds/tests Linux + Windows with FBX.
- Unreal graph wiring now raises on any failed connection (`_wire`): a silent miswire (Collection Parameter pin names) had disabled the time control.

### Not done (and why)
- Unity Shader Graph sample: undocumented .shadergraph format, no public authoring API.
- Notarization (Apple Developer account), Windows installer and native-dialog click-through, in-app download by hand on Windows/Linux desktops: need the user or other hardware.
- Mpingo identification: needs leaf/pod photos. Unity/Unreal/Maya on other versions and platforms: not installed.
- Pivot hierarchy, wind zones, and the ten PlantFactory gaps: roadmap (M-L each).

---

## Session 1q: 2026-12-19 21:30:00 to 22:30:00 (request: "fix blender too")

- Blender: the flow model as Geometry Nodes. `flow_math` in `integrations/blender/mimea_blender.py` is written once on scalars; an expression layer (`_Ex`, Math nodes via operator overloading) builds the graph from it, and the test runs the same function on floats as the reference. Frames: glTF Z-up / FBX Y-up, glTF V flip, unit scale from the plant height. Plant values from the sidecar, glTF extras or FBX properties; `set_weather()` for the scene. `scripts/render_preview.py --wind B [--sea NAME]`.
- Found while testing: the per-plant phase hash `fract(sin(x) * 43758)` differed between float32 (GPU/Blender) and float64 by cm-scale motion; replaced in every copy by `fract(dot(pivot, (0.7549, 0.5698)))`.
- Verified: `test_blender_wind` (oak in air off the origin: max 3.7e-5 m from the reference; seagrass in water: 3.8e-6 m; ground still; all leaf tips move), `test_blender_import` (glb, FBX, USD: 98-100% of leaf tips move, ground still), ctest 13/13, Unreal 216/216 again (materials compile), Blender renders at Beaufort 0 and 10 (bamboo, birch, grass).

---

## Session 1p: 2026-12-19 19:00:00 to 21:30:00 (request: Metal Toolchain, fix Halimeda, research and build the Unreal wind material from gentle wind to storms, ocean flora and water motion; mid-task: species stiffness - baobab firm trunk, bamboo flexible - and grass research incl. grassworks.techredux.co)

### Built
- Flow model (`integrations/WIND.md`, research `memory/research_wind.md`): `integrations/shaders/MimeaFlow.hlsl` (Unreal, Unity), GLSL port in `studio/viewport.cpp`. Arc bend (length kept), gust/honami field travelling downstream, lean ~U^2 saturating, sway at natural frequency, limbs, leaf flutter with onset/roll-up envelope, per-leaf/blade bend, log-profile wind exposure; water: current + Airy orbital motion + monami.
- Data: UV1 = continuous branch bend weight + limb phase (parents now recorded on stems/leaves/fruit), UV2 = flutter + leaf phase (glTF TEXCOORD_2, FBX `mimea_flutter`, USD `primvars:mimea_flutter`); glTF wind sets as normalized uint16. Per-plant `Model::Wind` (height, sway_hz, lean_speed, max_lean, leaf_size, flutter_hz, stem_bend, medium) in glTF extras, USD customData, FBX properties and `<name>.mimea.json` (+ material slots).
- `src/flow.cpp`: Beaufort table + texts, East African sea states, Airy wave at the bed. Species `medium` (all marine presets = water); `leaf_arrangement = 2` chain (Halimeda).
- Studio: weather card (Beaufort / direction / gusts; sea state for sea plants), `--beaufort/--sea/--wind-dir` for screenshots.
- Unreal: `import_plant`, `MPC_MimeaFlow`, `M_MimeaPlant(Masked)`, `set_wind`, `set_sea`. Unity: `MimeaWeather`, Tools > Mimea > Apply Wind, Mimea/Foliage on the new model.

### Decisions
- Frequencies stay at the plant's own values at every wind speed (lock-in); wind changes amplitude, lean, gusts.
- Stiffness from slenderness H/D (baobab trunk still, bamboo/palm bend), calibrated on storm leans at Beaufort 10 (research table, mostly [E]).
- Metal Toolchain was already installed (nothing downloaded). Blender keeps the earlier single-layer sway (todo).

### Verified
- ctest 13/13; `mimea verify` core + marine 90/90 (mango was 17.6 MB > 16 MB with float wind sets: fixed by uint16); Khronos validator 9 plants 0/0.
- Unreal 5.9 with Metal: 216 checks pass, flow materials compile (first compile caught a float3/float4 bug), broken copy reports errors. Unity 6000.4: 134 checks pass, shaders compile for Metal/Vulkan/D3D/GLES3.
- Studio screenshots at Beaufort 0/6/11 (bamboo, birch, baobab, grass, coconut) and four sea states (seagrass, kelp, Halimeda).
- Not verified: motion on screen in Unity/Unreal; Windows/Linux builds of this change (CI next).

---

## Session 1o: 2026-12-19 05:40:00 to 19:00:00 (request: open items, test Blender/Unity/Maya/Unreal, private mirror of the PlantFactory catalog, git-ignored `local_install.py`, then delete local copies)

### Built
- Host tests: Unity 6000.4.8f1 + URP 17.4 + glTFast 6.14 (134 checks), Unreal 5.9 (138 checks, Interchange + legacy), Maya 2027 + mayaUsd 0.37, Blender 5.3 (153 checks). ctest registers `maya_import` / `blender_import` only when the host exists.
- FBX texture paths: FileName is now absolute from the FBX's canonical folder (the SDK derives RelativeFilename from it); textures resolve from any working directory.
- `local_install.py` (git-ignored, personal): checks or fetches open datasets and the 13 catalog archives (private HF repo or Bentley, sha256-verified), links the local PlantFactory library, builds `package.py --with-datasets --with-catalog` and installs the app.

### Decisions
- User chose to mirror the 13 Bentley archives in a PRIVATE HF dataset despite EULA section 6 ("Upload privately anyway"). It must stay private; never referenced from public files.
- Local catalog archives deleted after the mirror was verified (user request). `local_install.py --catalog private` restores them.

### Incidents
- `hf upload-large-folder` ran 4 h with 0/13 files committed (it commits only at the end), then failed when something outside this session cleared `~/.cache/huggingface/xet` ("Failed to preupload LFS: No such file or directory"). User asked to wipe the private repo and start clean: repo deleted and recreated private.
- Replaced by one `hf upload` per archive (one commit each, `HF_XET_CACHE` inside `datasets/proprietary/`) plus a watchdog that kills an attempt after 4 min with no bytes sent. 7 stalls killed; retries resume (4 GB archive re-sent in 13 min).

### Verified
- Private repo: 13 archives + README + SHA256SUMS, sizes equal to the local files, `private: true` (18:51).
- `local_install.py --catalog private` into an empty folder: 636 MB archive downloaded, sha256 verified (3.5 min). Earlier: catalog-present, open-datasets download, Bentley route and full package + install scenarios.
- Disk: 19 GB -> 39 GB free after deleting `datasets/proprietary/bentley` and the upload staging.

---

## Session 1n: 2026-12-19 02:50:00 to 04:05:00 (request: bark and leaf textures for all species, deep research on sea plants as catalogues, no corals; Maya, Blender, Unity, Unreal are installed)

### Built
- `src/barktex.cpp`: seamless generated bark, 6 patterns. Fallback order: `bark_local` (local PlantFactory photo) > `bark_texture` (CC0 photo) > generated.
- `scripts/texture_rules.py`: genus rules for bark pattern, PlantFactory photo and generated leaves; applied to all 58 core presets and every catalog preset (via `make_catalog.py`).
- Leaf outlines 8-11, parallel venation, margin teeth (`src/leaftex.cpp`).
- `scripts/make_marine.py` -> `presets/marine/` (35) from `memory/research_sea_plants.md` (two research agents, sources listed there).
- Unity integration fixes from the Unity agent (verified in Unity 6000.4.8f1 / URP 17.4 / glTFast 6.14 before it was stopped): FBX material layer, LOD Group menu, glTF wind V flip.

### Decisions
- PlantFactory: `app/` has no executable. Its installed content library (`/Users/Shared/e-onsoftware/PlantFactory`) has 11 bark photos as plain image files; the EULA forbids decoding `.tpf`/`.mat` (section 7) and redistribution (section 6) but allows interoperating tools (section 8). So the catalog links the bark photos locally (never copied or published); nothing proprietary is decoded.
- Sea plants: seagrasses labelled as flowering plants, seaweeds as algae (not plants). No corals; Corallina is a red alga.

### Incidents
- The disk filled (130 MB free) during the Unity/Unreal agent runs. Both agents were stopped; with the user's approval, about 10 GB of scratch output, Unreal's DerivedDataCache (2.4 GB) and four agent worktrees were deleted (agents' uncommitted changes saved as patches first). The Unity batch test script lived only in the deleted project: recreate it.
- Bugs found by checking renders: strip outline drawn as a circle (polar branch included 11); radial outlines stretched (x and y in different units).

### Later in the session (04:05 to 05:40)
- User supplied three Tendaguru bark cut-outs, then asked for a real material, the way an artist builds one in Blender (not a tiled photo). Built `bark_from_photo.py`, `bark_stats.py`, `blender_bark_material.py` (texture bombing, macro variation, crevice darkening, lichen; baked seamless 2048 maps). Purely procedural patterns calibrated on statistics were tried and dropped (they looked like cartoons).
- User chose CC BY 4.0 for the photos and textures. The originals stay private (a person is visible in one frame); only cut-outs are published.
- Species: researched by an agent from the bark and 19 more photos of the site (whole-tree habit, leaf litter, habitat): Dalbergia melanoxylon, medium confidence; mpingo now uses the set, plus a new `mpingo_snag`.
- Hugging Face upload blocked: the hf CLI is no longer logged in (401). Dry run passes (54 core + 4 Weber & Penn + 35 marine verified, Tendaguru set staged, licence guard clean). After `hf auth login`, run `python3 -I scripts/publish_hf.py`.

### Verified
- ctest 11/11; `mimea verify` on every preset (core, catalog, weber_penn, marine): 0 failures. Blender renders: birch, oak (PlantFactory white oak photo), date palm (PlantFactory photo), all 35 marine presets.

---

## Session 1m: 2026-12-19 (request: test and fix the Unity integration for real)

### Verified (Unity 6000.4.8f1, URP 17.4.0, glTFast 6.14.1, batch mode, macOS)
- A batch test (`integrations/unity/Tests/MimeaImportTest.cs` + `run_unity_test.py`; recreated after the first copy was lost when the disk filled) imports oak, monstera and mpingo as FBX and glb. It checks the LODGroup (4 LODs, 0.5/0.25/0.1/0.02, billboard without shadows), the renderers, materials, textures and vertex colours. It compares FBX with glb (bounds, positions, wind uv1) and compiles `Mimea/Foliage` + `MimeaWind.hlsl` for Metal, Vulkan, D3D and GLES3x. Result: ALL PASS.

### Bugs (root cause → fix)
1. Tools > Mimea > Add LOD Group threw MissingComponentException: `GetComponent<LODGroup>() ?? AddComponent` never adds, because the Editor returns a fake-null → `TryGetComponent`.
2. FBX imported with one material per LOD: CreateElementUV("mimea_wind") made layer 1, so the material/colour elements created after it landed on layer 1, and Unity reads layer 0 → wind UV is created last; `tests.cpp` checks materials are ByPolygon on layer 0.
3. glTFast flips V of TEXCOORD_1 (measured), so the glb wind phase was 1 - phase → `Mimea/Foliage` "Wind UV from glTF" toggle; the Shader Graph note says to use (x, 1 - y).

### Open
- Nobody has watched the sway or the shading on screen yet. The Shader Graph Custom Function path is not built as a graph. Other editors, pipelines and URP versions have not been run.

---

## Session 1m: 2026-12-19 (request: Weber & Penn presets, Tallo allometry test, Quercus TLS check)

### Built
- `scripts/weber_penn_to_mimea.py` → `presets/weber_penn/{quaking_aspen,black_tupelo,weeping_willow,ca_black_oak}.species`. The header documents every mapping and every unmapped parameter. The budget rules (segment, stem and leaf caps) are applied by the script and listed in each preset's header. All four pass `mimea verify`.
- `tests/test_allometry.py` (ctest `allometry_tallo`, skips without `datasets/`) compares crown radius / height with the Tallo genus p5-p95.
- Oak: level0 `start` 0.3 → 0.2, justified by 11 TLS oaks (`memory/research_quercus_tls.md`). Baseline updated.

### Findings
1. With the datasets, the allometry test fails for 9 presets (see todo.md). Their crowns are too wide for their genus; `umbrella_thorn` ends up only 3.5 m tall because of `crown_flatten`.
2. Generated plants are about 15% taller than `height`, because the branches rise above the top of the trunk.
3. `publish_hf.py` was not run: publishing is left to the user.

---

## Session 1m: 2026-12-19 02:05 → 02:45 (requests: auto-publish rule; PlantFactory catalogue local-only + README download guide; "finish the open items")

### Rules recorded
- Core plants publish to HF automatically (`scripts/publish_hf.py`); PlantFactory-catalog equivalents never (removed from the dataset; packages need `--with-catalog`).

### Built (by area)
- Leaves: two-tone undersides (own generated underside texture), Calathea/Begonia patterns, oblique outline, conifer needle sprays (y-binned, 654 -> 85 ms), atlas rotation, translucency (glTF ext).
- Plants: whorls, surface roots, branch collars (mesh only), flower discs, seasons (per-cell/per-leaf turning, leaf fall, photo textures recoloured from the real texture, impostor follows).
- Shading: vertex colours on by default (per-leaf variation, baked AO) in glTF/USD/FBX/viewport/impostor.
- Pipeline: multi-view impostor + normal map; `mimea batch` (5.3x on 10 cores); rasterizer 1.67x; profiling showed buffer reservation not worth it; usdc script; USD fixes from an OpenUSD 26.11 validation; glTF writes used materials only.
- Presets: peacock plant, polka dot begonia (sourced), Alocasia undersides, Weber & Penn x4 (agent), Tallo-calibrated crowns for birch, cashew, maple, mopane, mpingo, pod mahogany, spruce, umbrella thorn, willow; oak crown base from TLS scans (agent).
- Engine wind: Blender geometry nodes (tested, ctest `blender_wind`), Unity URP + Unreal Custom-node HLSL (untested) (agent).
- Packaging: Ubuntu 22.04 Linux builds + AppImage; CMake 3.16-3.23 configure bug fixed.

### Bugs (root cause → fix)
1. Collar changed triangle counts: skeleton radius drives LOD culling/caps → moved to the mesher.
2. Begonia/Alocasia undersides black: back tint multiplied a green texture → generated underside texture.
3. Generated needles vanished at distance (mip alpha below cut-off) → wider/denser needles, coverage measured (~19% vs ez-tree's 23%).
4. Autumn maple stayed olive: tint cannot turn green red → recolour the texture itself (luminance kept).
5. CMake < 3.24 read DOWNLOAD_EXTRACT_TIMESTAMP as a URL → CMP0135 policy.
6. Agent worktrees committed as gitlinks (`git add -A`) → untracked, `.claude/` ignored.
7. Studio "Generating..." screenshots: two leaf atlases push generation past 60 frames → screenshots use more frames.

### Verification
- ctest 11/11 locally (incl. blender_wind, allometry_tallo with datasets); verify 245/245; glTF validator 239/239 earlier batch, spot checks after changes (only expected infos); Ubuntu 22.04 Docker: build + AppImage runs (one ctest failure there not yet identified → CI on 22.04 will show it).

### Open (blocked here)
- Developer ID signing/notarization (no Apple account); Windows click-through; Unity/Unreal/Maya in-engine tests; FBX SDK on Linux/Windows.

---

## Session 1l: 2026-12-19 01:27 → 01:44 (request: "proceed" = the open items: houseplants/procedural leaves, self-pruning breaks)

### Built
- `src/leaftex.cpp` + 10 leaf-texture parameters (group "Leaf texture"): outlines, veins, holes, variegation, gloss; colour + normal + roughness maps; `Model::images`, written by CLI / studio export, uploaded by the viewport.
- Compressed PNG (stb_image_write) for all images; stb now fetched at the top level.
- Houseplants category: monstera, pothos, alocasia, fiddle_leaf_fig, peace_lily, snake_plant, rubber_plant, zz_plant; plus taro (Tropical, East African staple). Sizes from NC State Extension, RHS, PROTA, UF/IFAS, CUHK, Rev. Biol. Trop. (cited in each header); counts not found in sources are marked as estimates.
- `break_below` (level): breaks only below a fraction of the parent; catalog forest variants keep their lower limbs as dead stubs (break 0.85, at 0.12) instead of deleting them.
- `mimea verify` re-times up to 3x when over the time budget (best-of).

### Bugs / findings
1. Test assumed uncompressed PNG size; replaced by a decode-and-compare test (stb_image in the test binary).
2. Leaf texture review against the plants: Monstera too pointed with thin slits, pothos variegation mirrored, Alocasia sinus too deep, snake-plant tip blunt: all fixed (second contact sheet reviewed).
3. Preset review in the studio: fiddle-leaf fig and rubber plant too sparse (now leaves along the stem), pothos arched up then piled on the floor (now a shelf plant: base 0.9 m, vines spill over), Alocasia leaves hung too steeply, snake plant LOD2 = billboard cost (14 leaves).
4. Two dwarf spruces failed verify only under load (369 ms vs 500 ms budget): single-sample timing; best-of-3 added.

### Verification
- ctest 8/8; baseline: +36 lines (new presets, no existing value changed by the PNG/leaftex work), forest variants updated (intended). `mimea verify` 239/239. Khronos validator on the 9 new plants with textures resolved: 0 errors, 0 warnings. Screenshots: 9 houseplants (two rounds), forest pine stubs (cropped at full resolution).

### Open
- New presets are not yet in the Hugging Face dataset's `assets/` (upload is outward-facing; ask the user).

---

## Session 1k: 2026-12-19 01:16 → 01:26 (request: review Procedural-Plant-and-Foliage-Generator and plant.max-richter.dev; adopt what adds realism)

### Review
- **Plantarium** (jim-fx, MIT, TypeScript/Svelte, node graph; successor "nodarium"). Nodes: Stem, Branch, Leaf/Shape, Gravity, Noise, Break, Curve, InstanceOnStem, AlphaMap, Math... Redundant with Mimea: Noise = `wobble`, Gravity/Force = `gravity`/`force`, Curve ~ crown shapes, instancing = leaves/flowers/fruit. Not adopted: node editor (complexity), drawn leaf outlines (photo-textured cards are more realistic at game budgets). **Adopted: Break** (own implementation).
- **adremeaux Procedural Plant and Foliage Generator** (GPL-3.0, Unity C#): hero tropical foliage (aroids, begonias): leaf outline with lobes/sinus, midrib + secondary veins, distortion (cup, curl, flop, waves), abaxial colour, GPU leaf textures, hybridizer. GPL: no code (Apache project + FBX SDK §2.1.5). **Adopted as independent implementation of the botanical concepts: leaf cup + wavy margins.** Not now: procedural vein textures, abaxial colour (needs back-face material in every engine), houseplant/aroid presets — todo.

### Built
- `break_chance` / `break_at` per level (stub, capped; no children/leaves/flowers beyond; zero RNG draws when 0 so existing presets are unchanged).
- `leaf_cup`, `leaf_wave`, `leaf_waves`: midrib column, halves rotated about the blade axis, out-of-phase margin ruffles enveloped by sin(pi s); LOD0 full, LOD1 cup only, LOD2+ flat.
- Presets (checked against the real species): banana droop + ruffle (*Musa*), *Strelitzia* channelled, *Canna* / *Zantedeschia* undulate; baobab 18%/12% snapped limbs, umbrella thorn 6% (elephant browsing), oak 4%; catalog dead variants 20%/40% (twigs go first), seedlings none, cultivated jacaranda/poinciana none. Elephant grass tried and rejected: 1-3 cm blades show no fold, +1.5k tris.

### Bugs (root cause → fix)
1. First LOD wiring forced ripple segments at every LOD (banana LOD2 41 → 409 tris). Caught by the regression baseline; form is now per LOD.
2. CI ubuntu (3fc4874) aborted in `studio_headless`: Inter download timed out at configure, fallback used `AddFontDefault()` twice; ImGui 1.93 re-checks its vector/bitmap choice on frame 2 and the inputs differ off macOS. Explicit `AddFontDefaultVector` / `AddFontDefaultBitmap`; new `test_font_fallback` (ConfigMacOSXBehaviors off, 4 frames) fails on the old code, passes on the fix.

### Verification
- ctest 8/8; baseline updated (65 lines, all from the intended changes); `mimea verify` 230/230; Khronos validator on the 6 changed plants: 0 geometry errors, 0 warnings (only IO_ERROR for images the script deliberately did not load). Studio screenshots: banana old/new, baobab crown old/new, elephant grass old/new.

---

## Session 1j: 2026-12-19 01:05 → 01:16 (requests: "made the data public"; "add a download button inside mimea")

### Built
- `studio/downloader.*` + `run_process` (platform.*): in-app dataset download via system curl; Download section in "Set up datasets" (folder checkboxes with sizes, destination picker, progress bar with files/MB/speed, cancel, resume, error text); status-bar progress chip; main loop keeps redrawing while downloading.
- CMake `MIMEA_DATASET_REPO` (default the public dataset) and `MIMEA_DATASET_URL`.
- `App::setting()` read accessor.

### Bugs (root cause → fix)
1. Listing failure accepted: curl 8.14.1 exits 0 after a failed file:// transfer when `--retry` is set (reproduced in a shell), and a stale listing from the previous run was then parsed. Listing file deleted before each fetch; must exist and name files. Caught by the new e2e test (its first version passed for the wrong reason; tightened to assert the error text).
2. `settings.ini` filled with empty keys: reads used `map::operator[]`. Now `setting()`; test asserts reading never inserts.

### Verification
- Unit: `parse_hf_tree` (dirs skipped, nested lfs ignored, escapes), `url_path`. E2E with real curl over file:// (CI-safe): full download, completion flag once, no .part/work dir left, second run skips all 3 files, size mismatch rejected, missing listing rejected.
- Live HF: listing textures = 122 files / 108.9 MB in one response; batch of 6 with the app's exact curl args, sizes exact. In-app (temporary env patch, reverted): 122 files / 104 MB in 64 s, then datasets switched automatically (121 textures).
- ctest 8/8.

---

## Session 1i: 2026-12-19 01:03 (request: "for the 3d view grid, make it like the one in blender")

### Built
- Shader floor grid (`kGridVS`/`kGridFS` in studio/viewport.cpp) replacing the fixed ±20 m line grid: adaptive power-of-10 levels with cross-fade, derivative anti-aliasing, distance and grazing-angle fade, Blender axis colours.

### Bugs (root cause → fix)
- Screenshot showed a 192-triangle spike instead of baobab: since the studio became a macOS bundle, `glfwInit` chdirs into Contents/Resources (GLFW_COCOA_CHDIR_RESOURCES), so relative CLI paths no longer resolved and no preset opened. Hint disabled and all path arguments made absolute before init.
- Same cause, product impact: default export folder was `<cwd>/out` (= `/out` for Finder launches). Now `~/Documents/Mimea/out`.

### Verification
- ctest 8/8. Screenshots: baobab (26 m), clover (0.2 m), giant sequoia (49 m) all show a readable grid at their scale.

---

## Session 1h: 2026-12-18 23:08:30 → 23:37:18 (requests: Mimea icon/logo as app icon, installers for every OS, .mimea file icon, dataset download + folder auto-pickup; "option to compile everything with the dataset")

### Built
- Branding: `branding/` (supplied SVG + logo), `scripts/make_icons.sh`, committed icns/ico/png. Window/Dock icon at runtime, logo in the menu bar, About and dataset dialog.
- `.mimea` projects (format 1): parser skips `[project]`; studio saves/opens export settings; Save As defaults to .mimea; dialogs, drag-drop and Finder accept both types.
- Datasets: `datasets_root`/`scan_datasets`, discovery chain, `settings.ini` persistence, "Set up datasets" dialog (first run, Help menu, status-bar chip), Preferences folder picker with status. `MIMEA_DATASET_URL` build option (empty by default: points to `scripts/fetch_datasets.py`).
- Packaging: `cmake/Packaging.cmake`, `packaging/{macos,windows,linux}`, `scripts/package.py` (`--with-datasets`, `--sign`, `--notarize`, `--universal`). CI packages and uploads installers per OS. Version 0.3.0.

### Bugs (root cause → fix)
1. HF cache folders never matched: suffix length hand-counted as 18 (it is 17). Now computed from the string. Caught by the new test.
2. DMG mount cancelled: CPack attached the Apache licence as a click-through SLA. Disabled.
3. Bundle had no app executable: CLI `MacOS/mimea` overwrote `MacOS/Mimea` (case-insensitive APFS); also broke the signature. CLI moved to `Contents/Helpers`.
4. Release binaries contained the build machine's home path (ImGui `__FILE__`, dev fallback). `-ffile-prefix-map` + `MIMEA_DEV_PATHS=OFF`; `strings` count now 0.
5. Deployment target set in a subdirectory: core objects built for macOS 27. Moved before `project()`.
6. DEB missed X11/GL deps (GLFW dlopens them). Declared explicitly.
7. NSIS would have pointed shortcuts at `bin\Mimea.exe` and used an .icns as header image. Fixed before CI.
8. CI artifact inspection (00:01): the Windows zip had no `Mimea.exe`: the CLI `mimea.exe` overwrote it in the flat folder (case-insensitive NTFS), and the CI check only asked for "some .exe". CLI moved to `bin\`; CI now checks both executables by exact name and runs the CLI from the zip. Windows CI also installs NSIS (the runner had none, so only the zip was built).

### Verification
- macOS: ctest 8/8; DMG 8.0 MB mounts without prompts, `codesign --verify --deep --strict` passes, bundled app runs from the read-only volume with a clean HOME (resources from Contents/Resources), bundled MCP server answers `verify_plant` and exports to ~/Documents/Mimea/out.
- Finder: LaunchServices-registered copy opened `finder_test.mimea` via `open` (log: "opened …/finder_test.mimea"); test registration removed afterwards.
- `--with-datasets`: 291 MB DMG, 327 MB datasets inside, `proprietary/` absent, texture zips dropped; clean-HOME launch auto-picks the bundled datasets (121 textures).
- Linux (Docker): ctest 8/8, DEB + TGZ built; DEB installs on Debian trixie, desktop file validates, MIME globs registered, CLI exports. (Built on trixie, so it needs glibc 2.38: release DEBs should be built on an older distro.)
- Screenshots reviewed: menu-bar logo, dataset chip, "Set up datasets" dialog.

### Open
- Windows installer built only by CI (NSIS) — not clicked through on Windows. Developer ID signing/notarization untested (no account here).
- Public dataset URL undecided (HF dataset is private).

---

## Session 1g: 2026-12-18 22:59:12 → 23:08:30 (request: "use lucide icons for components, border radius max 2.5 px, improve the checkbox, premium")

### Built
- `studio/widgets.*`: checkbox, section, tree_header, begin_combo/combo, slider_float/slider_int (value bar), menu_toggle. All stock ImGui checkboxes, combos, sliders, collapsing headers, tree nodes and menu checkmarks in the UI were replaced (8 checkboxes, 8 sliders, 3 combos, 10 menu toggles).
- Radius cap: `tok::kRadius = 2.5f`, re-applied after `ScaleAllSizes`; every hard-coded radius in ui.cpp now uses the token.
- Dock chrome cleanup (NoWindowMenuButton, NoCloseButton; tab close on hover).

### Bugs
- Windows CI (`05093f8`): the new path canonicalisation made `doc.path` use backslashes while the test compared a forward-slash string. App behaviour correct; test now compares with `fs::equivalent`.

### Verification
- `test_widgets`: real mouse clicks through ImGui's input queue toggle checkbox (on/off), section (and it stays open next frame), tree header, menu toggle.
- ctest 8/8 on macOS. Screenshots reviewed: Properties (sections, value-bar sliders, seed stepper), Export/Console checkboxes, View menu ticks.

---

## Session 1f: 2026-12-18 22:05:06 → 22:59:12 (request: "don't forget the native dialogs, etc")

### Built
- `studio/platform.*`: `FileDialogs` interface + `reveal_in_file_manager` (posix_spawnp `open -R` / `xdg-open`; Windows `ShellExecuteW explorer /select,`; no shell string).
- `studio/dialogs_native.*`: nativefiledialog-extended v1.4.1 (zlib), linked only into the app; tests use a `FakeDialogs`.
- File > Open (Ctrl+O), Open recent (persisted in `<config>/recent.txt`), native Save As, folder pickers, Reveal buttons.
- Library thumbnails: `ThumbnailCache` worker, disk cache `<config>/thumbs/<stem>-<fnv1a>.png`, list + grid views.
- Viewport compare mode (C): one GL viewport column per LOD, labels with tris and % of LOD0.

### Bugs (root cause → fix)
1. Library highlight and "current category opens" never matched: library paths were `absolute()` but document paths came from argv as given. All paths now `absolute().lexically_normal()` in one place (`App::open`, scan, recent).
2. stb's vertical-flip flag is global; the thumbnail worker and the viewport would race. Both use `stbi_set_flip_vertically_on_load_thread`.

### Verification
- macOS: ctest 8/8; `studio_headless` covers Ctrl+O (with the unsaved-changes guard and cancel), Ctrl+Shift+S via dialog, cancelled dialog, recent persistence across 3 App instances, thumbnail disk-cache hits (rendered=0 second time), grid upload, compare frame.
- Linux Docker gcc:14 + libdbus-1-dev: build ok, ctest 8/8.
- Screenshots reviewed: baobab compare (LOD0 15.5k / LOD1 6.3k 41% / LOD2 2.8k 18% / LOD3 6 tris billboard), Library grid thumbnails.
- CI: three earlier macOS "cancelled" jobs had 0 steps and exactly 15 min: runner never assigned (queue), not a code failure.

### Open
- Native dialogs/Reveal not clicked through by a person on Windows/Linux.

---

## Session 1e: 2026-12-18 20:58:13 → 22:05:06 (rename to Mimea, VERSION, studio, MCP harness, HF dataset, GitHub, FBX licence)

### Decisions
- **Name:** Sylva became Mimea (Swahili for "plants") at the user's request. The older handover entries keep the old name.
- **UI stack:** Dear ImGui 1.93.1-docking + GLFW 3.4 + OpenGL 3.3 + stb_image, Lucide 1.94.0 icons, Inter 4.1. All fetched by CMake and pinned.
- **Hugging Face:** the project's private dataset repo (ID kept out of this public repo). 824 files: 230 glb + impostors, presets, open datasets, per-folder `LICENSE.md`. The Bentley catalogs are excluded (EULA). The 230 staged glb files passed the Khronos validator with textures resolving inside the repo.
- **GitHub:** `SeedeXR/mimea-3d` (public). The first commit `b319129` was pushed after a scan for personal paths and secrets.
- **FBX SDK licence** (`License.rtf`, 2020.3.9):
  - Developed Software linking the Library may be reproduced, distributed and sublicensed, free or paid, "as is" (§1.1.1, §1.1.3).
  - The notice text is mandatory (§1.1.5).
  - Our use of open-source code must not subject the SDK to other terms (§2.1.5). Our dependencies are MIT/zlib/ISC/OFL/public domain, with no GPL.
  - Distributing the SDK materials themselves is not allowed (§2.1.1(e)).
  - Rights belong to the entity that accepted the licence.

### Work (parallel)
- Lead: rename, VERSION, logging, parameter registry + serializer, studio (app_state/ui/viewport/theme/main/tests), CI, docs, licence notice.
- Fork agent: `render_view`, `mimea render`, `mimea verify`, MCP `verify_plant`/`render_plant`/`inspect_asset`, harness tests. It also found and fixed a `/var` vs `/private/var` path bug (texture paths) and a Blender integration bug (`files[0]` was the impostor PNG).

### Bugs (root cause → fix)
1. `perl -pi` in-place edits failed silently inside the project folder (the temp-file rename was blocked). Edits now go through Python writes.
2. Studio icons rendered as Inter glyphs, because Inter also has private-use glyphs and wins over the merged font. Fix: `GlyphExcludeRanges` on Inter.
3. Library showed 23 categories: core presets used old headers, and catalog headers had `[PC type ...]` and `?` suffixes. Fixed the headers and normalised in `scan_library`.
4. macOS GL warning "texture unloadable": untextured parts left unit 0 unbound. Fix: a 1×1 white texture.
5. Headless test crash: `IsPopupOpen("name")` was called between frames (no current window). Tests now read `GImGui->OpenPopupStack`.
6. Simulated shortcuts were blocked by modals the test never closed. Dialogs are now closed with Escape. Save is tested through Ctrl+S on a temp path, never `presets/`.
7. 56/230 presets dipped below ground, from card width, crossed cards and LOD enlargement. The lift now happens at vertex emit; tube vertices are clamped to the ground; catalog seedlings/litter use small single cards.
8. libstdc++ rejected `std::find`/`std::max` without `<algorithm>` (libc++ hides this). Added to every file that uses them.

### Verification
- macOS: ctest 8/8 (`unit_integration_regression`, `cli_render`, `cli_verify_pass`, `cli_verify_fail`, `cli_version`, `cli_smoke`, `mcp_e2e`, `studio_headless`).
- Linux (Docker `gcc:14` + X11 packages): full stack builds including `mimea_studio`; ctest 8/8.
- `mimea verify` over all 230 presets: 0 failures.
- Real studio screenshots reviewed (marula, royal poinciana): icons, 13 categories, viewport, overlays. 152-225 FPS on Apple M4.

### Open
- Release packaging with the FBX SDK linked, built on a machine that has the SDK.
- Windows build not yet run (expected in GitHub CI).

---

## Session 1d: 2026-12-18 17:51:02 → 20:58:13 (requests: improve weak presets; review ez-tree repo and eztree.dev)

### ez-tree review (MIT, github.com/dgreenheck/ez-tree v2.0.0, live demo eztree.dev)
- Read: `options.js`, `tree.js` (skeleton then meshing, stratified child placement, double billboards, rounded leaf normals, growth force scaled by 1/radius, per-vertex wind factor, LODs from one skeleton), CHANGELOG, texture LICENSE.md. The demo is an editor: presets, seed, Bark/Branches/Leaves/Trellis panels, triangle/vertex/build-ms readout, LOD preview, GLB export.
- Adopted (own C++, no code copied): `leaf_cross`, `leaf_normal_round`, `force`/`force_strength`, `bark_tile`, `bark_roughness`, `leaf_tint`/`bark_tint`, per-vertex wind in UV2 (glb TEXCOORD_1, USD primvar, FBX UV set), its texture sources (ambientCG CC0 Bark001-015; ez-tree leaf sprays, MIT, with LICENSE kept).
- Not adopted: trellis (Sylva `planar` covers wall climbers), instanced grass field (scene-level). Live editor recorded as a todo.

### Also built
- `crown_flatten`/`crown_base` envelope (umbrella crowns), `flowers_per_stem` (flowering crowns), impostor dithering for spray cards.

### Incidents
- `build/` disappeared between sessions (not deleted by the agent; likely a disk clean-up). Rebuilt; nothing else was missing.
- A parser edit referenced `int_in` before its definition. The build failed, and the test binary was missing until it was fixed.

### Verification
- Linux (gcc:14, no FBX SDK): 0 warnings, ctest 3/3, so the regression baseline matches across platforms.
- ctest 3/3 (FBX readback now checks 2 UV sets); 230/230 glb files report 0 errors and 0 warnings (TEXCOORD_1, TANGENT, metallicRoughness); renders reviewed for the oak/pine/spruce/baobab sprays, African compound-leaf trees, umbrella thorn LODs, gums, poinciana, jacaranda, bottle palm, nest spruce and colonised oak.

---

## Session 1c: 2026-12-18 17:15:34 → 17:51:02 (requests: African realism, Ghidra, "match PlantFactory 100%")

### Decisions
- **Ghidra / reverse engineering of PlantFactory: declined.** The EULA restricts it (§7), and code or data derived from it would contaminate the Apache-2.0 clean room. Alternatives: user manual, literature, field data, Bentley's source release.
- **"Match 100%"** is interpreted as 100% species and variant coverage of the PlantCatalog with original geometry. Visual identity is impossible without copying proprietary assets, and the assets are not inspectable (`.zeon`).
- The catalog is generated from data (`scripts/make_catalog.py`). Size priority: Tallo species p90 (not for cultivars or var.) > table height > Tallo genus p90. Genus values misled for shrubs (Erica 15.6 m, Vaccinium 5.2 m), and the Tallo sequoia sample (n=13, 13 m) is young trees: overridden.

### Research (sources)
- Tendaguru belongs to the Lindi District Coastal Forests KBA. Lindi coastal mosaic: lowland forest, Brachystegia forest, thicket, miombo; miombo is dominated by Brachystegia and Julbernardia (BirdLife/KBA factsheets, TFCG 2013 Lindi survey, Kew TIPAs).
- Coconut: 10-20 m (tall cultivars 24-30), base dia 0.4-0.5 m, fronds 4-7 m (USDA, CTAHR, ICRAF). Baobab: usually < 18 m (max 25), trunk 7-9 m (Wikipedia, FAO EcoCrop, SANBI).
- PlantCatalog inventory (sub-agent): 187 entries from archived e-on species-list PDFs and 2022-2023 release posts, saved as `scripts/plantcatalog_inventory.txt`.

### Built
- Generator: fruits, wobble, trunk bulge (+ position), umbrella crown, prop roots, elevation, basal spread, fruit on axis, a lying single trunk, tip caps, normal maps (glb/usda/obj/fbx) and glTF tangents.
- 21 African presets; 187 catalog presets; MCP `list_presets` filter and `catalog/` lookup.

### Bugs (root cause → fix)
1. Fruit stalks could reach below ground (cashew): stalk length capped by the height above ground.
2. With `elevation`, the ground clamp used the lifted origin: the clamp now uses the true ground.
3. Catalog: `.replace("x ", "")` meant for the hybrid sign also stripped the final x of Salix/Phoenix/Tamarix/Hedera helix; now a word-boundary regex.
4. Dwarf cultivars inherited full-size spruce structure (380k tris, 3.4 s): organs scale with the height ratio, and multi-stem dwarfs branch less (now ≤ 214 ms).
5. Upscaled presets inflated trunks (lotus stems): radius scales only down.
6. Pinnate leaf rows read edge-on as bare crowns: trees use spiral cluster cards; pinnate is kept for fronds.

### Verification
- ctest 3/3 on macOS; Linux gcc:14: 0 warnings, 3/3, so the 230-preset regression baseline matches across platforms.
- Khronos glTF validator: 230/230 glb files report 0 errors and 0 warnings (including the TANGENT attribute).
- Blender renders reviewed: African groups, oak variants, palms, succulents, conifers, broadleaf, small plants.

### Open
- The weakest presets need a reference-photo pass (see todo). The Bentley download is still running (proprietary, local only).

---

## Session 1b: 2026-12-18 16:35:00 → 17:15:34 (request: "all vegetation found on PlantFactory")

### Findings
- `app/` holds no readable plant list. Plants ship inside the Bentley catalogs' `.zeon` archives (proprietary; not decoded, per EULA §7). `app/Environment/categories.xml` (plain XML) gives the vegetation categories: Broadleaf Trees, Coniferous, Palms, Bushes, Climbers, Ground Covers, Grasses & Weeds, Perennials, Flowers, Succulents, Water Plants, Houseplants, Tropical.
- A research sub-agent is collecting species names from public Bentley/e-on pages.
- The docs were moved into `codebase/memory/` by the user (16:23-17:15). The README and cross-references still use root paths.

### Built
- Generator: basal rosettes, `trunks = 0`, pinnate leaflets, curved/ellipse/blade leaf strips, solid succulent leaves, flower heads, ribbed stems, planar climbers, ground clamp for stems and leaf tips.
- 14 new presets: grass, fern, daisy, tulip, lavender, agave, aloe, saguaro, ivy, clover, water_lily, bamboo, banana, rose. All 13 categories are now covered (table in `presets/README.md`).

### Bugs (root cause → fix)
1. **NaN vertices on every ellipse leaf.** `pow(sin(π·s), 0.7)` returns NaN because `sin(π)` is slightly negative in float. Clamped to ≥ 0. Missed because the tests used a hard-coded 8-preset list; they now scan `presets/`.
2. **Tulip LOD2 = LOD3.** The absolute 30 mm stem cull removed small plants' stems. `min_radius` is now a fraction of the trunk radius (0.04 / 0.15). The baseline changed deliberately: oak/pine/spruce/birch by 1-7%, and shrub LOD1/2 went up because thin stems are now kept.
3. **Aloe LOD2 = LOD1.** Shaped leaves were forced to 3 segments; the minimum is now 2.
4. **Preview script:** the layout width used Blender's Z (height), and the camera sat 1000 m away with default clipping, which produced streaks. Fixed.

### Verification
- ctest 3/3 passed; all 22 presets pass mesh validity, ground and LOD-monotonic checks; baseline updated.
- Khronos validator: all 14 new glb files report 0 errors and 0 warnings.
- Visual: Blender renders of all 14 reviewed.

---

## Session 1: 2026-12-18 15:58:31 → 16:25:00 (agent: Claude, lead; 1 research sub-agent)

### Context and decisions
- **15:58:31** Inspected `../app/`. It is the commercial PlantFactory install: 626 MB of `.dylib`s, a proprietary EULA, no source. ASWF TAC issue #1059 was read in full: the TAC declined it, and the release is planned via the Linux Foundation (cleanup "nearing completion"). No public repo exists. **Decision:** clean-room engine in `codebase/`, named "Sylva" to avoid the PlantFactory trademark. User chose C++17 + CMake and all four formats (glb, usda, FBX, OBJ).
- **16:00** Built a probe against the FBX SDK 2020.3.9 to capture the exact ASCII layout of an `FbxLODGroup`.
- **16:02** **User directive: the Autodesk FBX SDK is the key dependency.** The hand-written FBX writer was dropped. The SDK is required by default (`SYLVA_WITH_FBXSDK=ON`, static `libfbxsdk.a`), and an explicit OFF switch remains because the SDK may not be vendored or fetched in public CI.
- **16:05** **User directive: download the Bentley catalogs** ("same as downloading manually"). They are fetched into git-ignored `datasets/proprietary/bentley/`. They will not be redistributed or reverse-engineered (EULA §6, §7), and the `.zeon` archives are not parsed.
- **16:06** **User directive: provide a CLI and an MCP server.** MCP is stdlib Python over stdio JSON-RPC and wraps the CLI, so the core stays dependency-free.

### Research findings (sub-agent; spot-checked by downloading)
All entries below are verified by download (sizes and licences in `datasets/manifest.lock.json`).
- **Textures:** Poly Haven bark, CC0, 1k (bark_willow, pine_bark, bark_platanus, japanese_zelkova_bark). ambientCG leaf sets, CC0 (LeafSet024 is a green 3×3 atlas with alpha PNG; LeafSet030 is sideways dried oak; Foliage001 is grass; PineNeedles001 is dead needles).
- **Traits:** Tallo v1.0 (Zenodo 6637599, CC-BY-4.0, 46.8 MB) and BAAD v1.0.1 (CC0).
- **Presets:** weber-penn-py `presets.json` (MIT). The provenance of its values is unverified.
- **Scans:** Zenodo 10817201 Quercus.zip (CC-BY-4.0, 159 MB), which holds TLS point clouds.
- **Bentley:** 13 Plant Catalogs, 19.6 GB, behind signed CDN links that expire in 2027-07. Extra_Content packs (8.9 GB) were skipped (content unverified; the disk was 90% full).
- **Rejected:** Arbaro (GPL-2.0) and Blender Sapling (GPL-3.0), both incompatible with Apache-2.0 bundling; TRY (needs registration).

### Built
- `src/`: vecmath.h, sylva.h, species.cpp, generator.cpp, impostor.cpp, export_gltf.cpp, export_text.cpp (usda + obj), export_fbx.cpp, main.cpp.
- `presets/`: 8 species, with heights and DBH from Tallo genus p90 (computed this session).
- `tests/`: tests.cpp, test_mcp.py, baseline.txt. `mcp/sylva_mcp.py`. `integrations/` for blender, unity, unreal and maya. `scripts/`: fetch_datasets.py and render_preview.py. CI workflow, LICENSE, and the 12 governance docs.

### Bugs found and fixed (root causes)
1. **`src/math.h` shadowed the system `<math.h>`,** so `<cmath>` broke. Renamed to `vecmath.h`.
2. **glTF accessor min/max mismatch** (Khronos validator: 33-50 errors per file). `%.7g` does not round-trip a float. Fixed in the shared `num()` with `%.9g`. Now 0 errors and 0 warnings on all 8 presets.
3. **Leaves rendered dark.** glTF multiplies baseColorFactor by the texture, and the leaf tint was dark green. Textured materials now use white; the tint is used only for untextured parts and the impostor.
4. **Sparse crowns and invisible conifer needles** (seen in Blender renders). Raised branch and leaf counts and increased needle card size.
5. **Billboard LOD was flat colour.** Added the CPU impostor bake and PNG writer. Crossed-quad normals are biased upward.
6. **Bentley download truncated** at 144 MB of 636 MB (CDN dropped the connection). Added retry with HTTP Range resume (8 attempts).

7. **Hostile review:**
   - Integer preset values were parsed via `float`, so seeds above 2^24 silently changed. Now parsed with `strtoll`, with a test added.
   - `--seed -5` was silently ignored; it is now a usage error.
   - The JSON report listed a glob (`_LOD*.obj`) instead of the real OBJ files.

### Verification (real output, 2026-12-18)
- `ctest`: 3/3 passed (`unit_integration_regression`, `cli_smoke`, `mcp_e2e`). FBX binary and ASCII were read back by the SDK: LOD group, 4 children, polygon and material counts match.
- Khronos gltf-validator: all 8 `.glb` files report `errors=0 warnings=0`.
- Blender 5.3 import of oak: USD gives 56,240 triangles (= LOD0, the default variant); OBJ LOD0 gives 56,240; FBX gives 4 LOD meshes totalling 84,272 (= sum of the baseline).
- Performance (Release, Apple Silicon), per preset: generate 4-30 ms, export (glb+usda+fbx) 26-233 ms, peak RSS 16-41 MB. LOD0 4.8k-63k triangles. Binary 7.5 MB.
- Visual: `scripts/render_preview.py` renders of every preset and of the oak and birch LOD chains were reviewed.

### Blockers / open
- **16:30** Linux (Docker `gcc:14`, `-DSYLVA_WITH_FBXSDK=OFF`): 0 warnings, ctest 3/3 passed on the final code.
- Unity, Unreal and Maya integrations: **UNTESTED in host apps.** Windows build: **UNVERIFIED.** Linux with the FBX SDK: UNVERIFIED.
- Bentley download is running in the background. PlantCatalog_2019.1 and 2019.3 are partial; rerun `python3 -I scripts/fetch_datasets.py --only bentley` to resume. The fetcher stops if free disk would fall below 10 GB.
- `codebase/` is not yet a git repo (nothing committed this session).

### Next
See `todo.md` M1: verify in Unity, Unreal and Maya; Windows/MSVC; usdchecker; git init plus CI.
