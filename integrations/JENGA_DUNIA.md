# Mimea ⇄ Jenga Dunia

How Jenga Dunia (JD, procedural worlds: terrain, erosion, hydrology, biomes, weather) places Mimea plants on its
terrain and gives each plant the wind and water of its spot. This page is the canonical contract; JD's
`docs/user/mimea.md` links it and repeats the conventions table. Agreed between both projects on 2026-12-19.

```mermaid
flowchart LR
  JD[JD world: terrain, biomes, water depth, sea currents, world wind] -->|mimea info| Q[species: height, wind response, habitat]
  JD -->|mimea preset -s seed -n name_vK -f glb,fbx| A[plant variants + .mimea.json]
  JD --> I[instances file mimea-instances v1]
  JD --> W[weather file mimea-weather v1]
  A & I & W --> E[Mimea importers: Blender, Unreal, Unity]
  E --> M[plants on the terrain, moving with local wind and water]
```

- **No linking.** JD calls the `mimea` CLI as a subprocess and both sides exchange JSON. JD finds the binary from
  the node parameter `mimea_bin`, then `MIMEA_BIN`, then `PATH`. When it is missing, JD still writes the instances
  and weather files and warns `W_MIMEA_MISSING`.
- **Frame.** Mimea's frame is the glTF frame JD exports in: +X east, +Y up, +Z south, metres, absolute heights,
  origin at the world centre. JD's terrain GLB and Mimea's plants line up with no transform.

## Conventions

| Quantity | Mimea files | JD internal | Conversion |
|---|---|---|---|
| Position | x, y, z metres, Y up | same glTF frame | none |
| Yaw | radians, turning +x toward +z | same | none |
| Wind direction | `toward_deg`: the wind blows toward, degrees from +x toward +z | `azimuth_deg`: blows from, clockwise from north | `toward = (azimuth + 90) mod 360` |
| Current direction | `current_toward_deg`: flows toward, from +x toward +z | degrees clockwise from north, toward | `toward = (current - 90) mod 360` |
| Wind speed | m/s at 10 m | `speed_mps` at 10 m | none |

Engine mappings (Mimea's importers do these): Blender (x, -z, y) and `Rotation(-yaw, Z)`; Maya (x, y, z) × 100 cm and
`rotateY = -deg(yaw)`; Unreal (X, Y, Z) cm =
(x, z, y) × 100 and `Rotator(yaw=+deg)`; Unity (-x, y, z) and `Euler(0, +deg, 0)`. All three turn the same way.

## 1. Species query: `mimea info`
```sh
mimea info presets/marine/giant_kelp.species --json
```
```json
{"name":"giant_kelp","generator":"mimea 0.3.0","seed":115,"height_m":11.45,"triangles":[110786,24338,16920,6],
 "scatter_density":0.0305,"wind":{"medium":"water","height":11.45,"sway_hz":0.4728,"lean_speed":0.0591,
 "max_lean":1.35,"leaf_size":0.45,"flutter_hz":0.5,"stem_bend":1},
 "habitat":{"medium":"water","depth_m":[7,40]}}
```
`habitat.depth_m` is `[min|null, max|null]` and appears only where the research measured it (11 sea plants, from
`memory/research_sea_plants.md`). There are no elevation or slope envelopes yet: none were researched, and none are
invented. `scatter_density` is plants per m²: measured for five seagrasses, otherwise about half a height apart.

## 2. Plant variants
JD generates variants with the ordinary command:
```sh
mimea <preset.species> -s <seed> -n <preset>_v<k> -o <assets_dir> -f glb,fbx -t <texture root> --json
```
Each variant `v` is `<assets_dir>/<v>.glb|.fbx|.usda` plus `<v>.mimea.json`: the wind response, `lod_screen_sizes` and
the material slots (`texture`, `normal_texture`, `roughness_texture`, `translucency`, `solid`, `emissive`,
`emissive_texture`, `height_texture`, `height_m`; paths relative to the model). Mimea's importers build the engine
materials from it, so keep it beside the model. Copy every texture it names, not only the ones the model file lists:
glTF and FBX have no place for all of them.

## 3. Instances file: `mimea-instances` v1
```json
{"format":"mimea-instances","version":1,"name":"coast_seagrass","assets_dir":"assets",
 "variants":["thalassia_hemprichii_v0","thalassia_hemprichii_v1"],
 "cull_m":250,"cast_shadows":false,
 "columns":["variant","x","y","z","yaw","scale","wind","wind_dir","water","water_dir"],
 "instances":[[0,12.5,-1.8,40.2,1.57,0.96,1,0,0.82,0.31], ...]}
```
- `assets_dir` is relative to the instances file. Readers look columns up by name; missing columns take defaults:
  `y` 0, `wind` 1, `wind_dir` 0, `water` 1, `water_dir` 0. Optional `nx`, `ny`, `nz` give a ground normal: the plant's
  up axis tilts to it (for small plants on slopes).
- `wind`: local wind speed ÷ world wind speed. JD computes it from terrain exposure (MicroMet, Liston & Elder
  2006): ridges and windward slopes are above 1, valleys and lee slopes below 1. Forest-canopy shelter is not in v1.
- `wind_dir`: radians the local wind turns from the world wind (Ryan 1977 diversion along slopes).
- `water`: local near-bed water speed ÷ the reference near-bed speed computed from the weather file's sea block.
  JD's local value is exposure × Airy orbital speed at the local depth (full dispersion) + current; 0 on land.
- `water_dir`: radians the local current turns from the world current (alongshore near coasts).
- `cull_m` and `cast_shadows` are honoured by the importers.
- `world_extent_m` ([ex, ez], metres): the world's size. Informational for Mimea's readers, which ignore it; JD's
  engine plugins use it to place the vegetation relative to the terrain corner (Unreal Landscape, Unity Terrain).
- Readers refuse another `format` or a newer `version`, and name plant files that are missing. Importing an instances
  file with the same `name` again replaces the earlier meadow.
- `mimea scatter` writes the same format (y = 0, local factors 1, 0, 1). Legacy meadow files with
  `[variant, x, z, yaw, scale]` rows and no `columns` stay readable.

## 4. Weather file: `mimea-weather` v1
```json
{"format":"mimea-weather","version":1,
 "wind":{"speed_mps":11.2,"toward_deg":20,"gustiness":0.3},
 "sea":{"wave_height_m":0.6,"period_s":5.8,"depth_m":3.2,"current_mps":0.34,"current_toward_deg":95}}
```
JD fills `wave_height_m` and `period_s` from its wind-sea model (JONSWAP growth capped at Pierson-Moskowitz),
`depth_m` from the median depth of the instances' sea cells, and `current_mps` as ~3 % of U10 (wind drift, an
estimate). Importers look for `<name>_weather.json` or `weather.json` next to the instances file.

## 5. In the engines
The shader core applies `localize(local)` before the motion model (`integrations/shaders/MimeaFlow.hlsl`; the
GLSL and Blender ports match it): it turns the wind by `wind_dir` and the current by `water_dir`, scales the wind
speed by `wind`, and scales the near-bed water speed and current by `water`.

| Engine | Call | Per-plant local data | Scale |
|---|---|---|---|
| Blender | `mimea_blender.import_meadow(path)`, `load_weather(path)` | modifier inputs `Local Wind`, `Local Wind Dir`, `Local Water`, `Local Water Dir` | up to 1,500 plants: one linked duplicate each (exact). Above: Geometry Nodes instancing: plants in the same 8 m band along the flow (repeating every 4) and facing the same way within 30° share one wind driver (1,369 plants: 1.4 s import, 0.08 s per frame, 0.50 GB) |
| Unreal | `mimea_unreal.import_meadow(path)`, `load_weather(path)` | HISM custom data 0-3 (wind, wind_dir, water, water_dir), read by the flow material | one HISM per variant |
| Maya | `mimea_maya.import_meadow(path)`, `load_weather(path)` | mimeaFlow deformer attributes `localWind`, `localWindDir`, `localWater`, `localWaterDir` | up to 200 plants: one deformed copy each. Above: an instancer whose plants share wind drivers the same way, within 45° (1,369 plants with the compiled deformer: 2.8 s import, 0.21 s per frame, 4.4 GB) |
| Unity | Tools ▸ Mimea ▸ Import Meadow (`MimeaMeadow.Import`) | `_MimeaLocal` (instancing buffer or MaterialPropertyBlock) | up to 500 plants: GameObjects. Above: `MimeaMeadowRenderer` (`Graphics.RenderMeshInstanced`, per-plant LOD and culling) |

## Jenga Dunia's side: the `mimea` plugin
On Jenga Dunia's side the integration is its first plugin, `plugins/mimea/` in the Jenga Dunia repository:
- `plugin.json`: the manifest.
- The Rust crate `jd-plugin-mimea`: the `terrain.mimea` operation (species by habitat, MicroMet terrain exposure,
  Airy water, the instances and weather writers, parallel `mimea` variant generation). `plugins.list` reports
  whether `mimea` is found.
- Engine add-ons that plant a Jenga Dunia terrain and call Mimea's importers:
  - Blender: `plugins/mimea/blender/jenga_dunia_mimea` (Object ▸ Jenga Dunia ▸ Plant with Mimea);
  - Unreal: `plugins/mimea/unreal/jd_mimea.py`;
  - Unity: `plugins/mimea/unity/Editor/JengaDuniaMimea.cs`;
  - Maya: `plugins/mimea/maya/jd_mimea_maya.py`.
- JD runs `mimea` with `--portable --json` and writes positions in millimetres on the target engine's terrain grid
  (`engine: unity|unreal`), so plants sit on the engine's own triangulation.

## Status
- Mimea side: `mimea info`, `--portable`, the v1 readers, local flow in all engines, and the importers with tests:
  - Blender: exact and instanced paths against the reference;
  - Unreal: HISM count and custom data;
  - Unity: both paths, rendered;
  - Maya: compiled and Python deformers against the reference, both meadow paths.
- Jenga Dunia side: the `mimea` plugin above, tested in all four tools on real worlds.
  - Unreal: 91,957 plants with positions matching to 3e-11 cm.
  - Unity: 91,957 plants in 0.96 s.
  - Maya: 1,209 plants in 4.1 s with the compiled deformer.
- Shared fixtures: Jenga Dunia's Small (1,199 plants) and Coast (35,832) worlds, and scale sets of 92k, 474k and
  936k plants.
