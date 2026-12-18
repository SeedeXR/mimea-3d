# Mimea

A lightweight, cross-platform procedural vegetation generator: text presets go in, and plants with a proper LOD chain come out for Unity, Unreal, Maya and Blender. It is a C++17 clean-room research project; see `project_context.md` for background.

- 7.5 MB self-contained binary. A plant with 4 LODs and a baked impostor takes 4-30 ms and uses ≤ 41 MB of RAM (measured 2026-12-18, Apple Silicon).
- Exports glTF 2.0 (.glb), USD (.usda with a `lod` variant set), FBX (Autodesk FBX SDK, with an LOD group) and OBJ.
- Ships with a CLI, an MCP server for AI agents, a Blender add-on, and Unity, Unreal and Maya scripts.

## Quick start
```sh
cmake -S . -B build                 # Autodesk FBX SDK auto-detected; -DMIMEA_WITH_FBXSDK=OFF to skip FBX
cmake --build build
ctest --test-dir build --output-on-failure
python3 -I scripts/fetch_datasets.py          # CC0 textures + trait data (~100 MB)
./build/mimea presets/oak.species -o out -f glb,fbx,usda -t ../datasets/
```
Output: `out/oak.glb`, `out/oak.fbx`, `out/oak.usda` and `out/oak_impostor.png`, each containing nodes `oak_LOD0` to `oak_LOD3`.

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
Project code is Apache-2.0 (`LICENSE`). The Autodesk FBX SDK is proprietary and is not included; install it yourself. Datasets keep their own licences (`datasets/manifest.lock.json`). The Bentley/e-on Plant Catalogs are proprietary: for local use only, never commit or redistribute them.
