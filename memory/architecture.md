# Architecture

## Overview
```mermaid
flowchart LR
  P[preset .species] --> PS[parse_species<br/>species.cpp]
  PS --> G[generate<br/>generator.cpp]
  G -->|Skeleton: stems + leaves + bounds| L[build_lod x N<br/>generator.cpp]
  L -->|Mesh per LOD| M[Model]
  L --> I[bake_impostor<br/>impostor.cpp] --> M
  M --> E1[write_glb] & E2[write_usda / write_obj] & E3[write_fbx<br/>Autodesk FBX SDK] & E4[write_png impostor]
  CLI[mimea CLI main.cpp] --> PS
  MCP[mcp/mimea_mcp.py] -->|subprocess --json| CLI
  BL[Blender add-on] -->|subprocess| CLI
  MA[Maya script] -->|subprocess| CLI
  E1 --> Blender & Unity
  E3 --> Maya & Unreal & Unity
  E2 --> Maya
```

## Modules (`src/`)
- **vecmath.h** (header only): `Vec3`, rotation, `Rng` (SplitMix64), `hash01`. Has no dependencies.
- **mimea.h**: the whole public API and data types. It is the only header consumers include.
- **species.cpp**: parses the `key = value` / `[levelN]` preset format. It validates ranges, rejects unknown keys and enforces `valid_name`.
- **generator.cpp**:
  - `generate()` grows the recursive stems (trunk plus up to 3 branch orders) and places the leaves.
  - `build_lod()` turns the skeleton into a mesh: it sweeps tubes with parallel-transport frames, builds leaf quads from atlas cells, and builds billboards.
  - `default_lods()` and `build_model()` assemble the LOD chain.
- **impostor.cpp**: a CPU rasterizer that bakes the billboard texture, plus a PNG writer with no dependencies.
- **export_gltf.cpp**: `.glb` (glTF 2.0 binary). One node per LOD, and `extras.mimea_lod_screen_sizes` on the root.
- **export_text.cpp**: `.usda` uses a `lod` variant set with UsdPreviewSurface materials. `.obj` writes one file per LOD plus a `.mtl`.
- **export_fbx.cpp**: FBX through the Autodesk FBX SDK. It writes an `FbxLODGroup` root with one `FbxMesh` child per LOD and per-polygon material slots. Built only when `MIMEA_WITH_FBXSDK` is on (stubs otherwise).
- **main.cpp**: the CLI. It handles arguments, timing, peak RSS, a JSON report and the impostor PNG.

## Studio, registry, logging, harness (0.2)
- **Parameter registry** (`src/params.*`): one table of every preset key (type, hard limits, slider range, group, label, help). It drives the parser (`species.cpp`), the serializer (`species_to_text`, exact round-trip for all 230 presets), the studio Properties panel and the docs. To add a parameter, add a `Species` field and one registry row.
- **Logging** (`src/log.*`): thread-safe; levels trace..error; stderr, file and callback sinks; CLI `--log-level/--log-file`. The studio console is a callback sink. The core logs preset loads (debug), skeleton counts (debug) and every written file (info).
- **Version:** `VERSION`, then CMake `project(VERSION)`, then the generated `mimea_version.h`. The CLI, studio and MCP all report it, and ctest `cli_version` checks it.
- **Verification harness:**
  - `mimea verify`: budgets, LOD chain, validity, ground, files, textures, glb re-read; JSON; exit 3 on failure.
  - `mimea render`: PNG "eyes", flat-shaded via `render_view`.
  - MCP tools `verify_plant`, `render_plant` (image content) and `inspect_asset`.
  - `Mimea --frames N --screenshot` (the studio executable) captures the real UI.
- **Studio** (`studio/`):
  - `app_state.*`: document + undo, library, async latest-wins generator, export, budgets, log buffer, toasts. No UI or GL.
  - `ui.*`: every panel, drawn against an abstract `ViewportRenderer`.
  - `viewport.*`: OpenGL 3.3, MSAA HDR FBO, alpha-to-coverage with coverage-preserving mips, sRGB textures, roughness, bark parallax, light through leaves and inside solid flesh, emission, bloom (B), wind sway.
  - `theme.*`: design tokens and fonts.
  - `main.cpp`: GLFW loop that sleeps on events when idle.
  - `studio_tests.cpp`: headless via ImGui's null backend.
- **Dependencies:** fetched by CMake (FetchContent, pinned) and never vendored. Studio is optional: `-DMIMEA_BUILD_STUDIO=OFF`.

## Distribution, projects, datasets (0.3)
- **Branding:** `branding/` holds the supplied sources (`mimea-icon.svg` glyph, `mimea-logo.png` 2160 px). `scripts/make_icons.sh` (ImageMagick + iconutil) writes `branding/icons/`: `mimea.icns` (Apple 824/1024 grid), `mimea.ico` (16-256), `png/mimea-N.png`. Outputs are committed, so builds need no image tools.
- **Install layouts** (`cmake/Packaging.cmake`), all found by `main.cpp resource_dirs()`:
  - macOS `Mimea.app`: `MacOS/Mimea`, `Helpers/mimea` (CLI; `MacOS/mimea` would overwrite `Mimea` on case-insensitive APFS), `Resources/{studio_assets,presets,mcp,integrations,datasets?}`. Info.plist declares `io.github.seedexr.mimea.project` (.mimea) and `.preset` (.species).
  - Windows: `Mimea.exe` (icon + VERSIONINFO resource, GUI subsystem) with resources beside it, CLI in `bin\mimea.exe` (beside `Mimea.exe` it would overwrite it: NTFS is case-insensitive too). NSIS writes the HKCR associations.
  - Linux: `bin/{mimea,mimea-studio}`, `share/mimea/...`, `.desktop`, shared-mime-info XML, hicolor icons.
- **Installers:** CPack DragNDrop (DMG, ad-hoc or Developer ID signed at install time), NSIS + ZIP, DEB + TGZ. `scripts/package.py` = configure, build, ctest, cpack, optional notarization, SHA256SUMS.
- **Release hygiene:** `-ffile-prefix-map` on Clang/GCC and `MIMEA_DEV_PATHS=OFF` keep build-machine paths out of shipped binaries (verified with `strings`).
- **`.mimea` projects:** plant keys + trailing `[project]` block (format 1: export formats, LODs, output folder relative to the project). The core parser skips `[project]`, so the CLI/MCP read projects; the studio restores the export settings.
- **Datasets:** `datasets_root()` accepts the folder, a parent with `datasets/` or `mimea-3d-assets/`, or a Hugging Face cache (hub, repo or snapshots dir; newest snapshot). Discovery order: `--datasets`, saved choice (`settings.ini`), `MIMEA_DATASETS`, bundled copy, source tree (dev builds), `~/Documents/Mimea/datasets`, HF cache. `MIMEA_BUNDLE_DATASETS=ON` ships open data only: `proprietary/` is always excluded.
- **In-app dataset download (`studio/downloader.*`):** worker thread drives the system `curl` through `run_process` (posix_spawn / CreateProcess, no shell, cancellable). Lists each chosen folder with the HF tree API (minimal JSON scanner `parse_hf_tree`), skips files already complete, downloads in batches of 12 (`--parallel --parallel-max 4 --continue-at -` into `.part`), checks every size, renames atomically. curl's exit code is not trusted alone (8.14 exits 0 after a failed `file://` transfer with `--retry`): listings must arrive fresh and non-empty, files must match their size. On success `App::update` calls `set_datasets_dir`. Repo/page: CMake `MIMEA_DATASET_REPO` / `MIMEA_DATASET_URL` (public dataset by default).
- **Generated leaf textures (`src/leaftex.cpp`):** per-pixel evaluation in vein space (x across in half-widths, y base->tip, secondary-vein coordinate traced back to the midrib). Outline, veins, splits, fenestrations, variegation and the normal-map height all come from those coordinates. Atlas of leaf_atlas_cols x rows variants (512 px cells), cached by parameter text (mutex, <= 16 entries). `build_model` puts the images in `Model::images`; CLI/studio export write them next to the model, the viewport uploads them from memory. ~50 ms cold.
- **PNG:** core writes deflate-compressed PNG via stb_image_write (isolated in `png_stb.cpp`, warnings off). Impostors went from 1 MB (stored) to ~90 KB.
- **macOS document opening:** `platform_mac.mm` adds `application:openURLs:` to GLFW's `GLFWApplicationDelegate` class before `glfwInit`, so Finder double-clicks (also at launch) reach the app.

## Data model
- `Species`: global parameters plus `LevelParams level[4]`. See `presets/README.md`.
- `Skeleton`: `Stem{level, points[], radius[]}`, `Leaf{pos, dir, normal, length}` and the bounding box.
- `Material`: base, normal, roughness, height and emission textures plus `translucency`, `solid` (thick flesh:
  scattering instead of see-through), `emissive` (HDR) and `height_m` (relief depth; 0.5 in the height map is the mesh
  surface). glTF, USD and FBX each carry what their format allows; `<name>.mimea.json` carries all of it, and the
  Blender, Maya, Unity and Unreal importers build their materials from that file. Bloom belongs to each renderer.
- `Part`: one material's vertex streams (pos, nrm, uv) plus `uint32` indices. `Mesh` is a list of `Part`s.
- `Model`: name, materials (bark, leaf, impostor), meshes per LOD, `LodSettings` per LOD, and the impostor `Image`.

## Conventions
- **Wind data:** every vertex carries TEXCOORD_1 (glTF) / `primvars:mimea_wind` (USD) / UV set `mimea_wind` (FBX). x = wind weight (0 anchored trunk base to 1 at twig tips and leaves; fruit 0.9; billboard top 0.3), y = sway phase in 0..1 (per branch or leaf). Engines drive sway shaders from UV2: weight scales amplitude, phase de-syncs neighbours. OBJ has no slot.
- Y-up, metres, right-handed, counter-clockwise front faces.
- UV origin is bottom-left internally. The glTF writer flips V because glTF's origin is top-left.
- FBX scenes are created as `MayaYUp` with the metre unit. Importers convert to cm and Z-up as needed.

## LOD strategy (`default_lods`)
| LOD | radial segments | axial stride | min stem radius | leaves kept | switch (screen height) |
|---|---|---|---|---|---|
| 0 | 4-12 | 1 | 0 | 100% | 50% |
| 1 | 3-8 | 2 | 8 mm | 45% | 25% |
| 2 | 3-5 | 4 | 30 mm | 15% | 10% |
| 3 | billboard: 3 crossed quads plus a 512 px impostor baked from LOD1 | | | | 2% |

Leaves kept at lower LODs are scaled by 1/sqrt(keep) to preserve crown coverage. Subsets are nested via `hash01(index)`.

## Process flows
- **CLI run:**
  1. `load_species`
  2. Apply `--seed` / `--name` / `--texture-root`.
  3. `build_model`
  4. Write the impostor PNG.
  5. Run each requested exporter.
  6. Print a report (text or `--json`).

  Exit codes: 0 = success, 1 = runtime error (I/O, preset), 2 = usage error.
- **MCP call:**
  1. The client sends `tools/call generate_plant`.
  2. The server validates the overrides and writes a temporary preset.
  3. It runs `mimea --json` and returns the report.
- **Datasets:** `scripts/fetch_datasets.py` downloads resumably into `datasets/<group>/` and records `datasets/manifest.lock.json` (URL, licence, bytes, sha256).

## Infrastructure and scalability
- Stateless single-process tool. Batch generation scales by running processes in parallel (one plant per process, typically < 41 MB).
- The core API is re-entrant (no globals), so threads can generate different plants concurrently.
- There is no database. Persistent state is limited to presets (text), datasets (files plus a lock manifest) and outputs.

## Security considerations
- Plant names are restricted to `[A-Za-z0-9_-]{1,64}` because they become file and node names, which prevents path traversal.
- The preset parser rejects unknown keys, non-finite numbers and out-of-range counts. Counts are capped (`branches` <= 500, `leaves_per_stem` <= 1000) to bound memory.
- MCP overrides must match `(levelN.)?[a-z_]+` and cannot contain newlines (no injection into presets). The subprocess is called with an argument list, never a shell.
- Dataset downloads: HTTPS, with sizes checked. Archives are extracted only for the CC0 texture group. Proprietary data stays in git-ignored `datasets/proprietary/`.

## External dependencies
| Dependency | Use | Licence | Vendored |
|---|---|---|---|
| C++17 standard library | everything | - | - |
| Autodesk FBX SDK 2020.3.x | FBX export and test readback | Autodesk proprietary (free) | never |
| libxml2, zlib, iconv (system) | required by the FBX SDK static library | MIT / zlib | no |
| Python 3 standard library | MCP server, dataset fetcher, tests | PSF | no |
