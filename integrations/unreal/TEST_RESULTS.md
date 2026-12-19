# Unreal test results

2026-12-19, Unreal Engine 5.9.0 (5.9.0-61469031+++UE5+Release-5.9), macOS, headless `UnrealEditor-Cmd -ExecutePythonScript -nullrhi`.
Mimea 0.3.0 CLI with the FBX SDK 2020.3.9. Presets: oak, monstera, mpingo (with dataset textures, `-t`).

Re-run: `python3 integrations/unreal/run_unreal_test.py --datasets <path to datasets/>` (exit 0 = PASS; `--keep` keeps the project).
The project (DerivedDataCache, exports) lives in one temp dir and is deleted afterwards: about 0.33 GB while it runs
(DDC 90-130 MB, Intermediate 128 MB). Nothing is written to the engine's DerivedDataCache or the shared Zen cache.
A run takes about 30 s of editor time.

## Result (2026-12-19, wind and water flow): PASS, materials compiled with Metal
Presets oak, monstera, mpingo and marine/zostera_marina; Interchange and legacy import; Metal renderer (the Xcode
Metal Toolchain is installed), not `-nullrhi`. About 330 s of editor time, 0.9 GB project (deleted afterwards).

- `M_MimeaPlant` and `M_MimeaPlantMasked` (flow Custom node with `integrations/shaders/MimeaFlow.hlsl` on World
  Position Offset) **compile with 0 errors**; a copy with a deliberate syntax error reports 14, so the check can fail.
- The first real compile found a bug the graph-only test could not: a Vector Parameter's default output is RGB
  (float3), the Custom node wanted float4. `_flow_graph` now appends the alpha channel.
- UV channels: 1 = `mimea_wind` (V flipped, 38-43 of 38-43 sample vertices per plant), 2 = `mimea_flutter`
  (0..1, leaf tips reach 1.0; seagrass 0.96); lightmap UVs go to channel 3.
- `import_plant`: every slot of every plant gets an `MI_<material>` instance of the right master, and its
  `MimeaPlant` values equal the sidecar's (medium, height, sway Hz, lean speed).
- `set_sea("Reef flat")`: near-bed orbital velocity 0.372 m/s, wavelength 30.2 m (research table: 0.37 m/s).
- Not verified: the motion on screen (PIE), other UE versions, Windows/Linux editors, Nanite.

## Earlier result (single-layer wind, before the flow model)
 PASS, with the wind material compile skipped
```
SKIP wind material compile: no renderer (-nullrhi; on macOS install the Metal Toolchain)
PASS
```
138 checks pass, 0 fail (3 presets x 2 import paths, plus the material graph). The material compile was not run: this
Mac's Xcode Metal Toolchain is uninstalled (`xcodebuild -showComponent MetalToolchain` says so; macOS can purge it when
the disk is low), and the Metal RHI quits at startup without it. Installing it
(`xcodebuild -downloadComponent MetalToolchain`) makes the runner start the editor with Metal instead of `-nullrhi`
(expect a much larger DDC: shaders); then `MaterialEditingLibrary.recompile_material` reports the compile errors, and the test also
checks that a deliberately broken copy of the Custom node does report errors.

## Import path
UE 5.9 imports FBX with **Interchange** by default (`Interchange.FeatureFlags.Import.FBX` = true; the mesh's import
data is `InterchangeAssetImportData`). Interchange converts the `FbxImportUI` options that `mimea_unreal` passes. The test
also imports with the cvar set to 0, which uses the **legacy FBX importer** (`FbxStaticMeshImportData`). Both pass.

## Measured (same for both paths after the fixes below)
| | oak | monstera | mpingo |
|---|---|---|---|
| StaticMeshes per FBX | 1 | 1 | 1 |
| LODs | 4 | 4 | 4 |
| Triangles LOD0..3 (= Mimea `--json`) | 36977 / 13501 / 2867 / 6 | 1808 / 662 / 233 / 6 | 91824 / 14380 / 4517 / 6 |
| Material slots | bark, leaf, impostor | same | same |
| Sections | LOD0-2: bark + leaf (different slots); LOD3: impostor | same | same |
| Height | 1674 cm (Mimea 16.74 m) | 156 cm | 1321 cm |

- **Material slots are correct**: one slot per Mimea material, each with its own material, and every LOD's sections
  point at the expected slots. The earlier "everything on slot 0" FBX bug is gone in Unreal too.
- **Textures**: Interchange makes MaterialInstanceConstants, legacy makes Materials; both import the base colour and
  normal textures of every material (bark from the datasets, leaf, impostor and impostor normal). Name clashes are
  renamed (Interchange: material `oak_impostor1`; legacy: texture `oak_impostor_ncl1_1`), which is cosmetic.
- **UV channels**: 2 (0 = textures, 1 = `mimea_wind`). Lightmap UVs go to index 2, so they do not overwrite the wind.
- **Axes, units, V** (checked by finding ~40 sample vertices of LOD2 in the mesh description): Unreal position =
  Mimea (x, z, y) x 100, and UV channel 1 = (weight, 1 - phase) on every sample. These are exactly the assumptions in
  `MimeaWind.ush`.
- **Vertex colours** present.
- **LOD screen sizes**: both importers ignore the FBX LOD-group thresholds and auto-compute. `import_fbx` now sets
  1.0 / 0.5 / 0.25 / 0.1 (Unreal's value for LOD i is where Mimea's LOD i-1 ends: 0.5 / 0.25 / 0.1). Mimea's billboard
  cull at 0.02 has no StaticMesh equivalent (use the component's cull distance).
- **Wind material graph**: Custom node with all of `MimeaWind.ush`, inputs Position (Local Position), TexCoord1
  (TexCoord index 1), Time, Amplitude, Frequency, through a Local->World Transform into World Position Offset: every
  connection is accepted by `MaterialEditingLibrary`. Not compiled (see above).

## Fixed in `mimea_unreal.py`
1. Legacy importer: the oak came in 16.7 cm tall (metres read as centimetres) and lost triangles (mpingo LOD0 65220 of
   91824, dropped as degenerate at that size). Now `convert_scene_unit = True`.
2. Legacy importer: vertex colours (baked AO, leaf tint) were ignored. Now `vertex_color_import_option = REPLACE`.
3. Both: LOD screen sizes were auto-computed instead of Mimea's. Now set after import (`screen_sizes` argument).

## Not verified
- Material compile for Metal (no Metal Toolchain here); D3D/Vulkan not tried.
- The sway itself on screen, shading, and Nanite. Windows/Linux editors. UE versions other than 5.9.
- Two runs had a 15-minute pause in the middle of an import save; a third identical run had none. The whole machine
  was stalling at the time (load average 44, shell `sleep 60` taking 3 minutes), so it is treated as the environment.
