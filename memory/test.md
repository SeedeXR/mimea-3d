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
| Performance | `test_regression_and_perf` | Per-plant time (all LODs) is under budget. Timings are printed on every run. |
| Format conformance | manual / pre-release, see below | Reference tools accept the outputs. |
| Visual | `scripts/render_preview.py` | The plants look plausible, and LOD and impostor continuity holds. |

Run everything: `ctest --test-dir build --output-on-failure`.

## Format conformance (run when an exporter or the geometry changes)
- **glTF**: the Khronos `gltf-validator` (npm) must report 0 errors and 0 warnings, with external textures resolved.
- **FBX**: the SDK readback in ctest, plus Blender `import_scene.fbx`. The triangle sum across LODs must match the baseline.
- **USD**: Blender `wm.usd_import` must give LOD0 triangles (the default variant). Run `usdchecker` when available.
- **OBJ**: Blender `wm.obj_import` triangle count equals LOD0.
- **Unity / Unreal / Maya**: currently UNTESTED. The first run in each host app must be logged in `handover_session.md`.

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
