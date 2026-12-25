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
ctest --test-dir build -j 6 --output-on-failure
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
python3 scripts/package.py --with-catalog   # also the PlantFactory-catalog equivalents (your own machine only)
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

## PlantFactory catalogue (local use)
Mimea ships its own equivalent of every species in e-on/Bentley's free PlantFactory *Plant Catalog*
(`presets/catalog/`, 187 plants; Library > **Catalog**). Those equivalents and the original catalogue are for
**local use only**: they are not part of the public Hugging Face dataset, and the original archives must never
be committed, uploaded or redistributed (e-on EULA). Mimea never opens the archives either: it is a clean-room
implementation and does not read or reverse-engineer `.zeon`/`.tpf` content.

To get the original catalogue on your machine (about 20 GB, 13 zip archives, PlantCatalog 2019.1 to 2023.3):

1. **With the script (recommended).** From the source tree run
   ```sh
   python3 -I scripts/fetch_datasets.py --only bentley
   ```
   It reads Bentley's free-downloads page, downloads every Plant Catalog archive into
   `datasets/proprietary/bentley/` (git-ignored), resumes interrupted downloads (run it again), records each file
   in `datasets/manifest.lock.json`, and stops before your disk would drop below 10 GB free.
2. **By hand.** Open
   [Bentley: e-on software free downloads](https://www.bentley.com/en/products/e-on-software/e-on-software-free-downloads/),
   go to the *Plant Catalog* downloads, download each `PlantCatalog_<year>.<quarter>_….zip` you want, and save
   them in `datasets/proprietary/bentley/`. Accept the licence shown on that page.
3. **Use them** with PlantFactory itself (the archives are PlantFactory content, e.g. to compare a species with
   Mimea's equivalent). Mimea's own catalog presets work without them.

**PlantFactory's bark photos (optional, local).** If PlantFactory itself is installed, its content library has
bark photos (acacia, conifer, ficus, three palm trunks, pine, plane, white oak; macOS:
`/Users/Shared/e-onsoftware/PlantFactory/Bitmaps/Bark`). Link them for the catalog presets with
```sh
python3 -I scripts/fetch_datasets.py --only plantfactory   # elsewhere: --plantfactory-library <folder with Bitmaps/>
```
This makes `datasets/proprietary/plantfactory` point at your install (a link, not a copy; Windows without
symlink rights copies the bark folder). Catalog presets name these photos in `bark_local`; Mimea uses them when
present and otherwise falls back to the open bark photo, then to generated bark. The EULA allows tools that work
alongside PlantFactory (section 8) but no redistribution (section 6): `scripts/publish_hf.py` refuses to upload
anything that references `datasets/proprietary/`.

Installers and uploads never carry the original archives (`datasets/proprietary/` is always excluded), and they
leave out the catalog equivalents too: `scripts/publish_hf.py` never uploads them, and `scripts/package.py` adds
them only with `--with-catalog`, for a package you build for your own machine.

## Bark from your own photos
Photograph a trunk, cut it out (transparent background), then:
```sh
pip install pillow numpy
python3 scripts/bark_from_photo.py trunk.png datasets/textures/bark/mine my_bark            # seamless photo set
blender -b --factory-startup -P scripts/blender_bark_material.py -- datasets/textures/bark/mine my_bark \
        datasets/textures/bark/mine --size 2048 --lichen 0.1 --blend my_bark.blend          # artist material + bake
python3 scripts/bark_stats.py datasets/textures/bark/mine/my_bark_Color.jpg                 # measure it
```
The Blender step keeps the photo's real detail and removes what gives a tile away: texture bombing (random
offset and slight rotation per Voronoi cell, joins blended by height), large-scale colour drift, crevice
darkening and lichen on raised bark. It bakes seamless `_bombed_Color/NormalGL/Roughness.jpg` maps for any
engine and saves the node material for further work in Blender.

## Marine catalogue
`presets/marine/` (35 plants; Library > **Marine**): 14 seagrasses (flowering plants) and 21 seaweeds (brown,
green and red algae, which are not plants), Western Indian Ocean and Zanzibar species first: turtle grass, tape
seagrass, sickle seagrass, giant and bull kelp, bladderwrack, sea lettuce, sea grapes, Halimeda, the farmed
cottonii and spinosum, and the "sea moss" species (Irish moss, Gracilaria). No corals. Sizes come from field
guides and papers (`memory/research_sea_plants.md`), cited in every preset header; `y = 0` is the seabed. Edit
`scripts/make_marine.py` and re-run it rather than the generated files.

## Mimea Studio
```sh
open build/studio/Mimea.app --args presets/marula.species     # macOS (Linux: build/studio/mimea-studio, Windows: build\studio\Mimea.exe)
build/studio/Mimea.app/Contents/MacOS/Mimea --frames 60 --screenshot ui.png   # smoke test + "eyes" for CI and agents
```
**Projects (`.mimea`).** Save writes a project: the plant (same keys as a `.species` preset) plus a
trailing `[project]` block with export formats, LOD count and output folder (stored relative to the project,
so a project folder can move). The CLI and MCP read `.mimea` files like presets.
Library (239 presets in 14 categories, incl. Houseplants), registry-driven properties with reset, undo/redo, a viewport (orbit/pan/zoom, LOD 0-3 or auto, wireframe, wind and water preview with a weather card: Beaufort force for land plants, East African sea states for sea plants), Inspect (per-LOD triangles, sizes and budget checks), async export, a log console, toasts and shortcuts (F1).

**Generated leaf textures.** Set `leaf_gen = 1` and Mimea draws the leaf itself: outline (elliptic, cordate,
sagittate, lanceolate, obovate, split Monstera), midrib and secondary veins, fenestrations, variegation (marbled,
banded, margin) and gloss. It writes `<name>_leaf.png`, `_leaf_normal.png` and `_leaf_roughness.png` next to the
model, and several variants share one atlas. The Houseplants presets (Monstera, pothos, Alocasia, fiddle-leaf fig,
peace lily, snake plant, rubber plant, ZZ plant) and taro use it. Sizes come from extension services and floras,
cited in each preset's header.

## Batch, binary USD
```sh
./build/mimea batch presets -o out -f glb,usda -j 8      # every preset, one plant per thread (identical to serial)
python3 scripts/usda_to_usdc.py out/*.usda --check      # binary USD via pip install usd-core
```

## Verify and render ("eyes")
```sh
./build/mimea verify presets/oak.species --json   # budgets, LOD chain, validity, ground, file sizes, textures; exit 3 on failure
./build/mimea render presets/oak.species -o oak.png --lod all --view iso
```

## Use it from…
| Tool | How |
|---|---|
| Blender | Install `integrations/blender/mimea_blender.py`, then File > Import > Mimea Plant ("Add wind" on by default). Scripting: `mimea_blender.import_plant(path, wind=True)` takes .glb, .fbx or .usda. Wind and water on any imported Mimea mesh: Object > Add Mimea Wind, or `mimea_blender.add_wind(obj)` (Geometry Nodes, frame-driven); weather: `mimea_blender.set_weather(beaufort=6, sea="Reef flat")` |
| Unity | Copy `integrations/unity/Editor`, `Runtime` and `Shaders` into `Assets/`. FBX gets a LODGroup on import; for glb (glTFast) use Tools > Mimea > Add LOD Group. Wind and water: `Mimea/Foliage` (URP 14+; tick "Wind UV from glTF" for glb) + a `MimeaWeather` component + Tools > Mimea > Apply Wind, or `MimeaWind.hlsl` in a Shader Graph Custom Function node. See `integrations/unity/README.md` |
| Unreal | Run `integrations/unreal/mimea_unreal.py`: `import_plant(path)` imports the FBX with its LODs and wind/water materials (`set_wind`, `set_sea` for the weather), see `integrations/unreal/README.md` |
| Maya | Run `integrations/maya/mimea_maya.py`: `generate("oak")` or `import_fbx(path)`. The FBX LOD group becomes a `lodGroup` (screen-height thresholds); USD through mayaUsd keeps the `lod` variant set |
| AI agents | `claude mcp add mimea -- python3 <abs>/mcp/mimea_mcp.py` |

Meadows and stands: `mimea scatter <preset> --area 4` exports seed variants plus `<name>_meadow.json` (blue-noise placements at the measured density for seagrasses); Blender, Unreal and Unity import it with `import_meadow`. Interactors (footsteps, vehicles, divers) push plants aside in every engine.

Wind and water motion (`integrations/WIND.md`): one research-based model, from a calm breeze to a storm and from a calm lagoon to a tidal channel, shared by Mimea Studio, Unreal, Unity and Blender. Plants sway at their own natural frequency, lean with the square of the wind and saturate, bend by their real stiffness (a baobab's trunk stays still while its limbs move; bamboo and palms bend far), gusts and grass waves travel across the scene, leaves flutter and stream, and sea plants follow the waves and currents. Exports carry two wind UV sets (limb bend + phase, leaf flutter + phase) and each plant's response (glTF extras, USD customData, FBX properties, `<name>.mimea.json`). Blender wind and imports are tested headlessly (`tests/test_blender_wind.py`, `tests/test_blender_import.py`: ctests `blender_wind`, `blender_import` when Blender is found; the Geometry Nodes graph matches the reference formulas to 0.04 mm); Maya 2027 + mayaUsd likewise (`tests/test_maya_import.py`, ctest `maya_import` when `mayapy` is found). Unity is tested in batch mode in Unity 6000.4 (`integrations/unity/Tests`) and Unreal in UE 5.9 (`integrations/unreal/run_unreal_test.py`, Metal renderer): import, LODs, materials, UVs and the wind materials' shader compilation; the motion has not been watched on screen in either engine.

## Docs
Start with `session_start.md`. Then read `project_context.md`, `architecture.md`, `instruction.md`, `test.md`, `design.md`, `presets/README.md`, `todo.md` and `handover_session.md`.

## Licence
Project code is Apache-2.0 (`LICENSE`). The Autodesk FBX SDK is proprietary: its licence (section 1.1.3) lets you distribute Mimea binaries that link it, so end users never download it. Its headers and libraries must never be committed here, though, so contributors building from source install it themselves or build with `-DMIMEA_WITH_FBXSDK=OFF`. Required notice: `THIRD_PARTY.md`. Datasets keep their own licences (`datasets/manifest.lock.json`). The Bentley/e-on Plant Catalogs are proprietary: for local use only, never commit or redistribute them.
