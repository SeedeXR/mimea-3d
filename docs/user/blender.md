# Mimea in Blender

Tested in Blender 5.3 (headless tests import glb, FBX and USD and check the wind against reference formulas).

## 1. Install the add-on

1. **Edit ▸ Preferences ▸ Add-ons ▸ Install from Disk**, pick `integrations/blender/mimea_blender.py`, enable
   **Mimea Vegetation**.
2. In the add-on preferences set **mimea executable** to your `mimea` program (macOS app:
   `Mimea.app/Contents/Helpers/mimea`; Windows: `<install>\bin\mimea.exe`; Linux: `/usr/bin/mimea`).

## 2. Import a plant

**From an exported file (recommended):** export from the Studio or the CLI with `-t` so textures resolve, then in
Blender's Python console:

```python
import mimea_blender
mimea_blender.import_plant("/path/to/out/oak.glb", wind=True)    # also .fbx or .usda
```

You get one object per LOD under a root; LOD1-3 are hidden (Blender has no automatic LODs). With `wind=True` each
mesh gets the **Mimea Wind** modifier.

The materials are completed too: light through leaves, soft light inside thick succulents, glow, roughness, and bark
relief as a **Displacement** node (a bump by default; for real geometry set the material's **Displacement** to
*Displacement and Bump* and subdivide the trunk). For a halo around glowing parts add a **Glare** node set to
**Bloom** in the compositor.

![The oak's LODs in Blender](images/lods-blender.jpg)

**From a preset:** **File ▸ Import ▸ Mimea Plant (.species)** runs `mimea` for you and imports the result. Options:
seed, number of LODs, **Add wind**. Set the add-on's two preferences once (**Edit ▸ Preferences ▸ Add-ons ▸ Mimea
Vegetation**): the `mimea` executable and the **Datasets folder** (where Help ▸ Set up datasets put them, for example
`~/Documents/Mimea/datasets`), so imported plants find their textures.

**Any Mimea mesh you imported by hand:** select it and use **Object ▸ Add Mimea Wind**.

## 3. Weather

```python
mimea_blender.set_weather(beaufort=6, direction_deg=30, gustiness=0.3, sea="Reef flat")
```

It sets every Mimea Wind modifier in the file. `direction_deg` is the direction the wind blows toward, from +X
toward +Y. Press play: the plants move with the timeline. For your own waves use
`set_weather(sea="Reef flat", wave_height=0.5, period=9, depth=2, current=0.2)`.

![Bamboo at Force 0 and Force 10, rendered in Blender](images/wind-bamboo-bft0.jpg) ![](images/wind-bamboo-bft10.jpg)

## 4. Push plants aside

Pick up to four objects (a character, a ball, a boat) that push plants within a radius in metres. They are
followed live, so animate them:

```python
ball = bpy.data.objects["Ball"]
mimea_blender.set_interactors([(ball, 1.5)])
```

Or pick them in the modifier's **Interactor 1-4** and **Radius 1-4** fields.

## 5. Meadows

```python
mimea_blender.import_meadow("/path/to/meadow/thalassia_hemprichii_meadow.json", sea="Reef flat")
```

See [Meadows](meadows.md).

## 6. Pictures from the command line

`scripts/render_preview.py` renders plants with Blender in the background:

```sh
blender -b -P scripts/render_preview.py -- oak.png out/oak.glb              # one plant
blender -b -P scripts/render_preview.py -- lods.png out/oak.glb --lods      # its LODs side by side
blender -b -P scripts/render_preview.py -- storm.png out/bamboo.glb --wind 10   # Force 10
```

## Troubleshooting

| Problem | Fix |
|---|---|
| Pink/missing textures | Export with `-t` pointing at your datasets (the Studio does this), or set the datasets folder in Mimea |
| Plants do not move | Is the timeline playing? Is the modifier **Mimea Wind** on the mesh? Run `set_weather(...)` |
| Sea plant does not move | It moves with the sea state, not the wind: `set_weather(sea="Reef flat")` |
