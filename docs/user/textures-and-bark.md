# Textures and bark

## The dataset

Plants use free textures: bark photos (Poly Haven, ambientCG, CC0), leaf pictures (ambientCG CC0, ez-tree MIT) and a
bark set photographed at Tendaguru, Tanzania (CC BY 4.0). Get them in the Studio with **Help ▸ Set up datasets ▸
Download** (see [Getting started](getting-started.md#2-get-the-textures-once)), or from a source checkout:

```sh
python3 -I scripts/fetch_datasets.py                    # textures, trait data and presets (the default groups)
python3 -I scripts/fetch_datasets.py --only textures    # just the textures
```

Everything is also on Hugging Face (`alexmkwizu/mimea-3d-assets`), with ready-made plants. When a preset has no
photo for its bark, Mimea draws bark itself (six patterns: furrowed, smooth, birch, palm rings, pine plates,
peeling), seamless, with a normal map.

## Bark from your own photos

You can turn a photo of a trunk into a seamless bark material, the way a 3D artist would in Blender.

1. Photograph a trunk in soft light, straight on. Cut out the trunk (transparent background) in any photo app.
2. Make a seamless photo set:
   ```sh
   pip install pillow numpy
   python3 scripts/bark_from_photo.py trunk.png datasets/textures/bark/mine my_bark
   ```
3. Build the artist material in Blender and bake it: random offsets per cell so no tile repeats, colour drift,
   darker crevices and lichen on raised bark:
   ```sh
   blender -b --factory-startup -P scripts/blender_bark_material.py -- datasets/textures/bark/mine my_bark \
           datasets/textures/bark/mine --size 2048 --lichen 0.1 --blend my_bark.blend
   ```
   You get `my_bark_bombed_Color.jpg`, `_NormalGL.jpg` and `_Roughness.jpg`, plus the Blender material.
4. Use it in a preset:
   ```
   bark_texture = textures/bark/mine/my_bark_bombed_Color.jpg
   bark_normal = textures/bark/mine/my_bark_bombed_NormalGL.jpg
   bark_roughness = textures/bark/mine/my_bark_bombed_Roughness.jpg
   bark_tile = 0.75
   ```

The mpingo and its dead snag use bark made this way from the Tendaguru photos:

![Mpingo and its snag with photo bark](images/make-mpingo-and-snag.jpg)

## Relief, glow and light through leaves

These settings are in the Studio's **Materials** section and in any `.species` file. All of them travel with the
plant to Blender, Maya, Unity and Unreal.

![Bark without and with relief, an aloe lit from behind, glowing fruit](images/materials.jpg)

*Left to right: oak bark, the same bark with `bark_displace = 0.05`, light inside an aloe, a baobab with `fruit_glow = 6`.*

| What you want | Setting | Try |
|---|---|---|
| Deep cracks in the bark | `bark_displace`: depth in metres | `0.03` for an oak |
| A lumpy, uneven trunk | `bark_noise`: bump size as a share of the trunk's radius; `bark_noise_size`: metres between bumps | `0.1` and `0.5` |
| Leaves that light up against the sun | `leaf_translucency` (0 to 1) | `0.3`; `0.5` for thin petals |
| Juicy fruit | `fruit_translucency` (0 to 1) | `0.4` |
| Plants that glow at night | `leaf_glow`, `flower_glow`, `fruit_glow` (0 to 100), `glow_color` | `3` |

- **Relief** needs a height map. Bark that Mimea draws makes its own; the ambientCG photo barks in the presets come
  with one (`bark_height`). PlantFactory's photos have none, so a plant with relief uses its free bark instead.
- **Noise** changes the mesh itself, so the outline of the trunk changes and it works in every program. Relief is done
  by the renderer: the outline stays straight, and it costs no triangles.
- **Very thick trunks:** raise `bark_tile` (metres per repeat of the picture) so the pattern does not show as bands;
  the baobab uses `4`.
- **Glow above 1** is brighter than white. The Studio shows the halo around it (**View ▸ Bloom**, key **B**); in other
  programs the halo is their own Bloom effect.

## PlantFactory library (local only)

If e-on/Bentley PlantFactory is installed, Mimea can use its bark photos for the catalog plants **on your machine
only**: `python3 -I scripts/fetch_datasets.py --only plantfactory` links them. Mimea never copies, uploads or
packages them, and never opens PlantFactory's own plant files. How to download the free Plant Catalog is in the
main `README.md`.
