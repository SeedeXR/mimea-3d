# Testing & Verification

A change is **incomplete** until every applicable check below passes and performance stays within budget. Test output is reported verbatim; it is never paraphrased into "should pass".

## Test layers
| Layer | Where | What it proves |
|---|---|---|
| Unit | `tests/tests.cpp` `test_parser`, `test_determinism` | Parser accepts and rejects correctly (typos, ranges, NaN, unsafe names). Same seed gives byte-identical geometry; a different seed gives different geometry. |
| Integration | `test_exporters` | Each exporter writes a structurally valid file. FBX is **read back with the Autodesk SDK**: LOD group, child count, polygon counts, material slots. |
| Regression | `test_regression_and_perf` + `tests/baseline.txt` | Triangle counts per preset per LOD match the committed baseline exactly. |
| Smoke | ctest `cli_smoke` | The CLI runs end to end and writes glb, usda and obj. |
| End-to-end | ctest `mcp_e2e` (`tests/test_mcp.py`) | A real JSON-RPC session: initialize, list tools, generate with overrides, error paths. |
| Integration (optional) | ctest `blender_wind` (`tests/test_blender_wind.py`), only when CMake finds Blender | Imports oak.glb headlessly, adds the wind modifier, evaluates frames 1 and 40: leaves move, weight-0 vertices stay, offsets match the studio formula. |
| Integration (optional) | ctest `blender_import` (`tests/test_blender_import.py`), only when CMake finds Blender | oak, monstera, mpingo as glb, fbx and usda through `import_plant(wind=True)`: 4 LOD objects (usda: LOD0 + the `lod` variant set via pxr), triangles = `--json`, bark/leaf faces on separate materials, images load, vertex colours, wind UV, the wind modifier moves leaves only. |
| Integration (optional) | ctest `maya_import` (`tests/test_maya_import.py`), only when CMake finds `mayapy` | Same presets in Maya (mayapy): FBX via `mimea_maya.import_fbx` (one lodGroup, 4 LODs, 50/25/10 % thresholds, triangles, bark/leaf shading groups, file textures resolve, `mimea_wind` UV set, colour set); usda via a mayaUsd proxy (4 `lod` variants, triangles, `mimea_wind` primvar) and `mayaUSDImport`; `generate()`. |
| Performance | `test_regression_and_perf` | Per-plant time (all LODs) is under budget. Timings are printed on every run. |
| Format conformance | manual / pre-release, see below | Reference tools accept the outputs. |
| Visual | `scripts/render_preview.py` | The plants look plausible, and LOD and impostor continuity holds. |

Run everything: `ctest --test-dir build --output-on-failure`.

## Verification harness (`mimea verify`, `mimea render`, MCP)
`mimea verify <preset> [-o DIR] [-f formats] [-t root] [--max-tris N] [--max-glb-mb X] [--max-ms X] [--max-rss-mb X] [--json]` builds, exports (glb by default) and checks:

| Check | Rule (default budget) |
|---|---|
| lod_count | 4 LODs |
| lods_decreasing | each LOD has fewer triangles than the previous |
| lod0_triangles | <= 150000 (`--max-tris`) |
| mesh_valid | indices in range, finite positions, unit normals (±1e-3), uv count = 2 × vertices |
| above_ground | lowest vertex >= -0.5 × trunk base radius (the trunk base ring may sink into the soil; nothing else may) |
| generate_ms | <= 500 ms of CPU time (`--max-ms`) |
| peak_rss_mb | <= 512 MB (`--max-rss-mb`) |
| file_size:* | every exported file > 0 bytes; glb <= 16 MB (`--max-glb-mb`) |
| glb_structure | re-read: magic, version 2, length field = file size, JSON chunk, meshes = LOD count |
| textures_exist | every image uri resolves relative to the glb. The texture root is derived from the nearest `datasets/` above the preset (symlink-safe); the check is skipped and reported if there is none |

Exit codes: 0 all pass · 3 a check failed (the report is still printed) · 2 usage error · 1 runtime error.
`mimea render <preset> -o out.png [--view front|side|top|iso] [--lod N|all] [--size PX]` is the "eyes": an orthographic, flat-shaded PNG, with LOD3 showing the baked impostor. ctest covers `cli_render`, `cli_verify_pass` and `cli_verify_fail`.

MCP tools for agents: `verify_plant` (the same report; the first text line is `pass: true|false`), `render_plant` (returns the PNG as MCP image content), `inspect_asset` (reads any glb: per-LOD triangles/vertices, materials, image uris and whether they resolve, root extras). `tests/test_mcp.py` drives all of them end to end.

Limits: renders are flat-shaded with no texture sampling, except for the impostor. Leaf cards use the same cut-out approximation as the impostor bake.

## Format conformance (run when an exporter or the geometry changes)
- **glTF**: the Khronos `gltf-validator` (npm) must report 0 errors and 0 warnings, with external textures resolved.
- **FBX**: the SDK readback in ctest, plus Blender `import_scene.fbx`. The triangle sum across LODs must match the baseline.
- **USD**: Blender `wm.usd_import` must give LOD0 triangles (the default variant). Run `usdchecker` when available.
- **OBJ**: Blender `wm.obj_import` triangle count equals LOD0.
- **Maya**: ctest `maya_import` (Maya 2027, mayaUsd 0.37, fbxmaya 2020.3.9). **Unity**: batch-tested (see todo.md). **Unreal**: UNTESTED; the first run must be logged in `handover_session.md`.

Last full conformance run: 2026-12-18. All 8 presets passed glTF 0/0; USD, OBJ and FBX matched in Blender 5.3.

## Performance budgets (Release build)
| Metric | Budget | Measured 2026-12-18 (Apple Silicon) |
|---|---|---|
| Generate all 4 LODs + impostor, per plant | < 100 ms (test hard limit 1500 ms for slow CI) | 4-30 ms |
| CLI peak RSS (generate + glb/usda/fbx export) | < 64 MB | 16-41 MB |
| LOD0 triangles | < 400k (hard), target 40-70k | 4.8k-63k |
| Binary size (FBX SDK static) | < 10 MB | 7.5 MB |
| Dev stack memory (IDE excluded: build, tests, Blender QA) | < 2 GB target (unspecified in the brief, so this is a proposed default) | Blender headless QA is the largest consumer |

A regression of more than 20% in time, or any regression in the memory budget, blocks merge unless it is justified in `handover_session.md`.

## Resource profiling
- **CPU / time**: `mimea --json` gives `generate_ms` and `export_ms`; the perf test prints per-preset timings.
- **Memory**: `peak_rss_mb` in `--json`. On macOS, `/usr/bin/time -l` cross-checks it; on Linux, `/usr/bin/time -v`.
- **GPU**: none used; generation and impostor baking run on the CPU.
- **Disk**: watch output sizes. USDA is ~11 MB for oak (text); glb is ~4.9 MB; FBX is ~2.8 MB. Datasets are git-ignored, and the fetcher keeps 10 GB of disk free.
- **Network**: only `fetch_datasets.py` uses it, with resume and size checks.

## Rules
- **Every** feature, fix and refactor adds or updates a check that fails without it. Trivial one-liners are exempt.
- **Baseline updates** happen only after an intended geometry change: run `MIMEA_UPDATE_BASELINE=1 ./build/mimea_tests`, and record the reason and old/new counts in `handover_session.md`.
- **Never** skip, disable or loosen a failing test to get green. A broken gate is a finding to report.
- **No fabricated results**: paste real command output into the handover.
- **Edge cases already covered**: empty or zero values, NaN, unknown keys, bad sections, unsafe names, >65,535-vertex parts (32-bit index path), missing FBX SDK (stub path), MCP bad tool and bad method.
- **Concurrency**: the core has no globals. Add a multi-threaded generation test when a threaded caller exists.


## Studio and full-catalog verification (0.2)
- **`studio_headless`** (ctest) covers:
  - the library scan, document load/save, undo coalescing, latest-wins generation and export;
  - every panel and dialog through ImGui's null backend;
  - shortcuts driven by real key events (Ctrl+Z, Ctrl+S, Ctrl+E), all dialogs closed with Escape, auto LOD, and the error path (a bad preset keeps the last model).

  ImGui assertions stay on in release builds (`imconfig_mimea.h`), so misuse fails the test.
- **Real UI:** `Mimea --frames 90 --screenshot ui.png` (studio executable) is reviewed after UI changes (it caught icons rendering as Inter glyphs).
- **Full sweep:** run `mimea verify` over all 230 presets before a release. On 2026-12-18 all 230 passed after the fixes below.
- **Linux check:** Docker `gcc:14` with the X11 packages builds the full stack and passes all ctest suites. It catches missing standard headers that libc++ hides.
