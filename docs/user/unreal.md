# Mimea in Unreal

Tested in Unreal Engine 5.9 (Interchange and the legacy FBX importer, Metal renderer: the wind materials compile
and rendered frames show the motion). Details: `integrations/unreal/README.md`.

## 1. Import a plant with wind

1. Export the plant as **FBX** (with `-t` so textures are found).
2. In Unreal: **Tools ▸ Execute Python Script** or the Python console:

```python
import sys; sys.path.append(r"<Mimea>/integrations/unreal")
import mimea_unreal
mimea_unreal.import_plant(r"C:/path/to/out/oak.fbx")
```

You get one Static Mesh with all four LODs (screen sizes 1.0 / 0.5 / 0.25 / 0.1) and, for every material slot, a
material instance with the plant's textures and wind behaviour (from `oak.mimea.json`). The first time, Mimea builds
`/Game/Mimea/Flow`: the weather collection `MPC_MimeaFlow` and two master materials (opaque for bark, two-sided
masked for leaves). A newer Mimea updates those two masters in place; your instances keep their values.

What the instances set for you:

| Plant part | In Unreal |
|---|---|
| Thin leaves and petals | **Two Sided Foliage** shading: light glows through (parameter `Translucency`) |
| Thick flesh (aloe, cactus, fruit) | **Subsurface** shading; lower `Density` = light travels further |
| Glowing parts | `EmissiveColor` and `EmissiveMap`; the glow around them is Unreal's own **Bloom** (Post Process Volume) |
| Bark relief | `Relief` switch and `HeightM` (metres): cracks shift as you walk past |
| Cut-out leaves | the texture keeps its leaf area in the distance, so crowns do not thin out |

## 2. Weather

```python
mimea_unreal.set_wind(beaufort=6, direction_deg=30, gustiness=0.3)
mimea_unreal.set_sea("Reef flat")        # or wave_height=, period=, depth=, current=
```

At runtime a Blueprint changes the same values with **Set Vector Parameter Value** on `MPC_MimeaFlow`:
`FlowDirection` (x, y), `Wind` (speed m/s, gustiness), `Water` (current, orbital velocity, period, wavelength).

![Unreal: oak at Force 0 and Force 10](images/unreal-trees.jpg)

![Unreal: eelgrass in a calm lagoon and a tidal channel](images/unreal-sea.jpg)

## 3. Push plants aside, freeze time

```python
mimea_unreal.set_interactors([(0, 0, 0, 150)])   # x, y, z, radius in centimetres (up to 4)
mimea_unreal.set_time(2.0)                       # a fixed moment; set_time(None) = live
```

In a game, update `Interactor0-3` of `MPC_MimeaFlow` every frame from the player or a vehicle.

## 4. Meadows

```python
mimea_unreal.import_meadow(r"C:/path/to/meadow/thalassia_hemprichii_meadow.json")
```

Export the meadow with `-f fbx`. You get one actor per plant shape in a World Outliner folder, each drawing all its
plants in one go (a Hierarchical Instanced Static Mesh), so tens of thousands are fine. Importing the same meadow
again replaces it. See [Meadows](meadows.md).

## Troubleshooting

| Problem | Fix |
|---|---|
| Plant 100 times too small | Use `import_plant` / `import_fbx` (they set the unit conversion) |
| No motion | Materials must be the `MI_` instances `import_plant` made; check `MPC_MimeaFlow` values |
| Materials still compiling | Wait for the shader compile counter at the bottom right of the editor |
