<p align="center"><img src="branding/icons/png/mimea-128.png" width="96" alt="Mimea logo"></p>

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

## Install
Download the installer for your OS from a release (or the CI artifacts), or build it yourself:
```sh
python3 scripts/package.py                  # macOS Mimea-<v>.dmg | Windows installer + zip | Linux .deb + .tar.gz -> dist/
python3 scripts/package.py --with-datasets  # same, with the open datasets inside (offline, local use)
```
The script configures a Release build (FBX SDK linked when installed; `--no-fbx` to skip), runs the tests,
packages with CPack and writes `dist/SHA256SUMS`. macOS builds are ad-hoc signed; pass
`--sign "Developer ID Application: …" --notarize <profile>` for distribution. Installers register `.mimea`
projects and `.species` presets with the Mimea icon, so a double-click opens them.

**Datasets.** Textures, scans and trait data are a separate download: the public
[Mimea dataset](https://huggingface.co/datasets/alexmkwizu/mimea-3d-assets) on Hugging Face. In the app,
*Help > Set up datasets > Download* fetches the folders you tick (textures ~110 MB are what plants need) into
`~/Documents/Mimea/datasets`, with progress, cancel and resume, and switches to them when done. It uses the
system `curl` (macOS, Windows 10+, Linux), so no extra library ships. Already have a copy? Pick its folder:
Mimea finds `textures/` inside it, in a `datasets/` subfolder, or in a Hugging Face cache (`hf download`
without `--local-dir`), and remembers it. It also looks in `MIMEA_DATASETS` and next to the app. From a
source checkout, `scripts/fetch_datasets.py` fetches the same open data from the original sources.

## Mimea Studio
```sh
open build/studio/Mimea.app --args presets/marula.species     # macOS (Linux: build/studio/mimea-studio, Windows: build\studio\Mimea.exe)
build/studio/Mimea.app/Contents/MacOS/Mimea --frames 60 --screenshot ui.png   # smoke test + "eyes" for CI and agents
```
**Projects (`.mimea`).** Save writes a project: the plant (same keys as a `.species` preset) plus a
trailing `[project]` block with export formats, LOD count and output folder (stored relative to the project,
so a project folder can move). The CLI and MCP read `.mimea` files like presets.
Library (239 presets in 14 categories, incl. Houseplants), registry-driven properties with reset, undo/redo, a viewport (orbit/pan/zoom, LOD 0-3 or auto, wireframe, wind preview from the exported UV2 weights), Inspect (per-LOD triangles, sizes and budget checks), async export, a log console, toasts and shortcuts (F1).

**Generated leaf textures.** Set `leaf_gen = 1` and Mimea draws the leaf itself: outline (elliptic, cordate,
sagittate, lanceolate, obovate, split Monstera), midrib and secondary veins, fenestrations, variegation (marbled,
banded, margin) and gloss. It writes `<name>_leaf.png`, `_leaf_normal.png` and `_leaf_roughness.png` next to the
model, and several variants share one atlas. The Houseplants presets (Monstera, pothos, Alocasia, fiddle-leaf fig,
peace lily, snake plant, rubber plant, ZZ plant) and taro use it. Sizes come from extension services and floras,
cited in each preset's header.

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
