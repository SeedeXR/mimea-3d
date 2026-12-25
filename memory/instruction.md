# Implementation Instructions

## Directory structure
```
codebase/
  CMakeLists.txt         build (core lib, CLI, tests); FBX SDK detection
  src/                   C++17 core + CLI (see architecture.md)
  presets/               *.species plant presets + README (parameter reference)
  tests/                 tests.cpp (ctest), test_mcp.py, test_blender_wind.py, test_blender_import.py, test_maya_import.py, baseline.txt
  mcp/mimea_mcp.py       MCP server (stdio)
  integrations/          blender/ unity/Editor/ unreal/ maya/
  scripts/               fetch_datasets.py, render_preview.py (Blender visual QA)
  .github/workflows/     CI (Linux, macOS, Windows)
  datasets/ build/ out/  git-ignored
  *.md                   governance docs
```

## Build
```sh
cmake -S . -B build                         # FBX SDK auto-detected; or -DFBXSDK_ROOT=<dir>
cmake -S . -B build -DMIMEA_WITH_FBXSDK=OFF # without FBX (glb/usda/obj only)
cmake --build build --config Release
ctest --test-dir build -C Release -j 6 --output-on-failure
```
FBX SDK install locations searched:
- macOS: `/Applications/Autodesk/FBX SDK/<ver>`
- Windows: `C:/Program Files/Autodesk/FBX/FBX SDK/<ver>`
- Linux: `/usr/autodesk/fbxsdk*`, `/opt/fbxsdk*`, `~/fbxsdk*`

Mimea links the static library, so the binary is self-contained.

## Mimea Studio
- Built by default (`MIMEA_BUILD_STUDIO=ON`). The first configure downloads pinned GLFW 3.4, Dear ImGui 1.93.1-docking, stb, Lucide 1.94.0 and Inter 4.1 (needs network). Use `-DMIMEA_BUILD_STUDIO=OFF` for the core and CLI only.
- Linux needs `libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev libgl-dev`.
- **Publishing (standing rule):** after any change to `presets/*.species`, run `python3 -I scripts/publish_hf.py` (verifies every plant, uploads `assets/core`, `presets` and the card). Never publish `presets/catalog/` (PlantFactory-catalog equivalents: local use only) or `datasets/proprietary/`. Also publishes `presets/marine/`, `weber_penn/` and the CC BY 4.0 `textures/bark/tendaguru/`. Auth: `HF_TOKEN` from the environment, else `codebase/.env.local` (git-ignored, mode 600; never print or commit it), else the `hf auth login` session.
- Run with `build/studio/Mimea.app/Contents/MacOS/Mimea [file]` (macOS bundle), `build/studio/mimea-studio` (Linux) or `build\studio\Mimea.exe` (Windows). Release installers: `python3 scripts/package.py [--with-datasets]` (see README > Install). Settings and log live in the per-user config folder (macOS `~/Library/Application Support/Mimea`, Linux `~/.config/mimea`, Windows `%APPDATA%/Mimea`).
- UI code must stay GL-free (`ui.cpp` talks to `ViewportRenderer`) so `studio_tests.cpp` can drive every panel headless. A new panel or dialog gets a frame in the headless test.

## Coding standards
- **C++17, no exceptions across the API.** Return `bool` and fill a `std::string& err` with the file, line and value.
- **Naming.** `snake_case` for functions and variables, `PascalCase` for types, `kConstant` for constants. Everything lives in `namespace mimea`.
- **Warnings.** The build must be clean under `-Wall -Wextra -Wpedantic` (`/W4` on MSVC). Keep warnings at zero.
- **Data.** Use plain structs and free functions. No inheritance, singletons or global mutable state. File-local helpers go in an anonymous namespace.
- **Memory.** Prefer `std::vector` with known sizes; stream large text through buffered `FILE*`. No `new` or `delete`; use RAII (`unique_ptr` with a custom deleter, SDK `Guard`).
- **Floats.** `float` for geometry. Text formats use `%g`, except glTF min/max, which use `%.9g` so they round-trip exactly.
- **Randomness.** Only `Rng` and `hash01` from `vecmath.h`.
- **Comments.** Explain *why*, units and conventions. `ponytail:` marks a deliberate shortcut (limit plus upgrade path).
- **Python** (MCP, scripts, integrations): standard library only, run with `-I` on downloaded data, `subprocess` with an argument list (never `shell=True`).

## How to add things
- **A species.**
  1. Copy a preset.
  2. Calibrate height and DBH from `datasets/traits/Tallo.csv` (genus p90) and cite it in the header comment.
  3. Run `scripts/render_preview.py`.
  4. Add the species to `kPresets` in `tests/tests.cpp`.
  5. Run with `MIMEA_UPDATE_BASELINE=1`.
- **A preset parameter.**
  1. Add the field and its default to `Species` or `LevelParams` in `mimea.h`.
  2. Add it to the parser table with range validation.
  3. Use it in `generator.cpp`.
  4. Document it in `presets/README.md`.
  5. Add a parser test.
- **An exporter.**
  1. Write a `write_x(const Model&, path, err)` function in its own `.cpp`.
  2. Wire it into the CLI format list and the MCP enum.
  3. Validate it with that format's reference tool.
  4. Add an integration test.
- **An integration.** It must call the CLI or read exported files. Never link the core into a host application process without a review.

## Process: change -> verify -> record
1. Read `session_start.md`.
2. Make the smallest change.
3. Build with zero warnings.
4. Run `ctest`.
5. Run the validators for any touched format (see `test.md`).
6. Do a visual check if geometry changed.
7. Update `todo.md` and `handover_session.md`.

## Optimisation principles
- Measure first (`--json`: generate_ms, export_ms, peak_rss_mb). The perf test prints per-preset timings.
- Hot paths:
  - Tube sweep: amortised `push_back`; reserve if it ever shows up in a profile.
  - Leaf quads.
  - Impostor raster: O(tris × covered pixels).
  - Text export: dominated by `fprintf`.
- No GPU requirement. The impostor is baked on the CPU at 512 px (~5-15 ms).

## CI/CD
- `.github/workflows/ci.yml` builds and tests on ubuntu, macOS and Windows with `-DMIMEA_WITH_FBXSDK=OFF`, because the SDK licence forbids fetching it in public CI.
- FBX paths are tested locally, or on a self-hosted runner where the SDK is installed.
- Releases: tag `vX.Y.Z`, keep the CLI version string (`main.cpp kVersion`) and `CMakeLists.txt` in sync, and summarise changes in `handover_session.md`.

## Deployment
`cmake --install build --prefix <dir>` installs `bin/mimea` and `share/mimea/presets`. Ship the integration folders and `mcp/` next to the binary.
