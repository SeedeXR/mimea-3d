# Meadows and stands

One preset makes one plant (or one clump). `mimea scatter` places hundreds of them for you, naturally spaced,
with a few different shapes so the meadow does not repeat.

![A turtle-grass meadow on a reef flat, 1.5 x 1.5 m, about 320 clumps](images/meadow-thalassia.jpg)

## 1. Make the meadow files

```sh
mimea scatter presets/marine/thalassia_hemprichii.species -o meadow --area 4 -f glb
```

This writes into `meadow/`:
- 3 variants of the plant (`thalassia_hemprichii_v0`, `_v1`, `_v2`): same species, different seeds;
- `thalassia_hemprichii_meadow.json`: where every plant goes (variant, position, turn, size).

Options:

| Option | Meaning | Default |
|---|---|---|
| `--area 4` | The meadow is a 4 x 4 m square around the origin | 4 |
| `--density 25` | Plants per square metre | from the preset |
| `--variants 3` | How many different shapes | 3 |
| `--max 20000` | Never more plants than this | 20000 |
| `-f glb,fbx` | Formats (FBX for Unity and Unreal) | glb |
| `-l 4` | LODs per variant | 4 |

## 2. How dense?

For seagrasses the density is measured in real meadows (shoots per m², divided by shoots per clump):

| Seagrass | Shoots per m² | Where measured |
|---|---|---|
| Thalassia hemprichii (turtle grass) | 996 | Gazi Bay, Kenya |
| Syringodium isoetifolium (noodle seagrass) | 4351 | Gazi Bay, Kenya |
| Thalassodendron ciliatum (sickle seagrass) | 531 | Gazi Bay, Kenya |
| Enhalus acoroides (tape seagrass) | 248 | Gazi Bay, Kenya |
| Posidonia oceanica | 610 | Mediterranean, 5 m deep |

Other plants are placed about half their height apart unless you give `--density`. Plants never sit closer
than about 0.6 of the average spacing (natural, not in rows).

## 3. Bring it into your tool

| Tool | How |
|---|---|
| Blender | `mimea_blender.import_meadow("meadow/thalassia_hemprichii_meadow.json", sea="Reef flat")` |
| Unreal | `mimea_unreal.import_meadow(r".../thalassia_hemprichii_meadow.json")` (export with `-f fbx`) |
| Unity | Put the folder in `Assets/` (export with `-f fbx`), then **Tools ▸ Mimea ▸ Import Meadow...** |
| Maya | `mimea_maya.import_meadow(r".../thalassia_hemprichii_meadow.json")` (export with `-f fbx`) |

Every plant keeps its own place in the world, so gusts and waves roll across the meadow instead of every clump
moving together.

Small meadows give every plant its own exact wind; large ones share work between plants so they stay fast:

| Tool | Few plants | Many plants |
|---|---|---|
| Blender | up to 1,500: linked copies, own wind each | instances sharing wind by place and facing |
| Maya | up to 200: deformed copies | one instancer, wind shared the same way |
| Unity | up to 500: objects you can edit | drawn straight on the graphics card |
| Unreal | one instanced actor per plant shape, wind computed per plant | the same |

If a plant file is missing, the importer says which one. Importing the same meadow again replaces the earlier one.
