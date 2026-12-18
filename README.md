# Mimea

A lightweight, cross-platform procedural vegetation generator: text presets go in, and plants with a proper LOD chain come out for Unity, Unreal, Maya and Blender. It is a C++17 clean-room research project; see `project_context.md` for background.

- Version in `VERSION` (single source of truth). 7.5 MB self-contained CLI binary. A plant with 4 LODs and a baked impostor takes 4-30 ms and uses ≤ 41 MB of RAM (measured 2026-12-18, Apple Silicon).
- Exports glTF 2.0 (.glb), USD (.usda with a `lod` variant set), FBX (Autodesk FBX SDK, with an LOD group) and OBJ.
- Ships with a CLI, an MCP server for AI agents, a Blender add-on, and Unity, Unreal and Maya scripts.

## Quick start
```sh
cmake -S . -B build                 # Autodesk FBX SDK auto-detected; -DMIMEA_WITH_FBXSDK=OFF to skip FBX
cmake --build build
ctest --test-dir build --output-on-failure
python3 -I scripts/fetch_datasets.py          # CC0 textures + trait data (~100 MB)
./build/mimea presets/oak.species -o out -f glb,fbx,usda -t ../datasets/
./build/mimea verify presets/oak.species          # budgets + validity report; exit 3 if a check fails
./build/mimea render presets/oak.species -o out/oak_lods.png --lod all --view iso   # preview PNG ("eyes")
```
Output: `out/oak.glb`, `out/oak.fbx`, `out/oak.usda` and `out/oak_impostor.png`, each containing nodes `oak_LOD0` to `oak_LOD3`.

## Mimea Studio
```sh
./build/studio/mimea_studio presets/marula.species          # Dear ImGui app: library, live properties, LOD viewport, export
./build/studio/mimea_studio --frames 60 --screenshot ui.png # smoke test + "eyes" for CI and agents
```
Library (230 presets in 13 PlantFactory categories), registry-driven properties with reset, undo/redo, a viewport (orbit/pan/zoom, LOD 0-3 or auto, wireframe, wind preview from the exported UV2 weights), Inspect (per-LOD triangles, sizes and budget checks), async export, a log console, toasts and shortcuts (F1).

## Verify and render ("eyes")
```sh
./build/mimea verify presets/oak.species --json   # budgets, LOD chain, validity, ground, file sizes, textures; exit 3 on failure
./build/mimea render presets/oak.species -o oak.png --lod all --view iso
```

## Use it from…
| Tool | How |
|---|---|
| Blender | Install `integrations/blender/mimea_blender.py`, then File > Import > Mimea Plant |
| Unity | Copy `integrations/unity/Editor` into `Assets/`. FBX gets a LODGroup on import; for glb use Tools > Mimea > Add LOD Group |
| Unreal | Run `integrations/unreal/mimea_unreal.py`: `import_fbx(path)`, with Import Mesh LODs enabled |
| Maya | Run `integrations/maya/mimea_maya.py`: `generate("oak")`. The FBX LOD group becomes a `lodGroup` |
| AI agents | `claude mcp add mimea -- python3 <abs>/mcp/mimea_mcp.py` |

The Unity, Unreal and Maya integrations are **not yet tested in those applications** (see `todo.md`).

## Docs
Start with `session_start.md`. Then read `project_context.md`, `architecture.md`, `instruction.md`, `test.md`, `design.md`, `presets/README.md`, `todo.md` and `handover_session.md`.

## Licence
Project code is Apache-2.0 (`LICENSE`). The Autodesk FBX SDK is proprietary: its licence (section 1.1.3) lets you distribute Mimea binaries that link it, so end users never download it. Its headers and libraries must never be committed here, though, so contributors building from source install it themselves or build with `-DMIMEA_WITH_FBXSDK=OFF`. Required notice: `THIRD_PARTY.md`. Datasets keep their own licences (`datasets/manifest.lock.json`). The Bentley/e-on Plant Catalogs are proprietary: for local use only, never commit or redistribute them.
