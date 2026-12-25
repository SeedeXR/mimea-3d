# LODs and export

## What are LODs?

A tree far away does not need every leaf. Mimea makes four versions of every plant:

| LOD | What it is | Shown when the plant covers |
|---|---|---|
| LOD0 | The full plant | more than 50% of the screen height |
| LOD1 | Fewer leaves and branch sides | 25-50% |
| LOD2 | Much lighter | 10-25% |
| LOD3 | A billboard: crossed pictures of the plant (12 triangles) | 2-10% (below 2% it disappears) |

![The oak's four LODs in Blender](images/lods-blender.jpg)

The same, as Mimea's quick flat preview (`mimea render ... --lod all`):

![Flat preview of the LODs](images/cli-render-lods.png)

For the oak: LOD0 has 37k triangles, LOD1 13.5k, LOD2 2.9k, LOD3 6. Engines switch automatically: Unity gets a
LODGroup, Unreal sets the screen sizes, Maya gets a lodGroup, USD a `lod` variant set.

## Which format?

| Format | Best for | Notes |
|---|---|---|
| **glb** (glTF binary) | Blender, the web, Unity with glTFast | One file, all LODs, wind data, textures referenced next to it |
| **FBX binary** | Unity, Unreal, Maya | LOD group, wind UV sets `mimea_wind` and `mimea_flutter` |
| **FBX ascii** | Reading the file yourself | Same content, text |
| **USD** (.usda) | USD pipelines, Maya with mayaUsd, Omniverse | `lod` variant set; wind as primvars |
| **OBJ** | Anything else | One file per LOD, no wind data |

Every export also writes `<name>.mimea.json`: the plant's height, wind behaviour and materials, read by the
Unreal, Unity and Blender importers.

## Texture paths

Bark and leaf pictures stay in the dataset folder; exported files point at them with a path relative to the
export folder. In the Studio this happens for you. On the command line use `-t` (texture root):

```sh
mimea presets/oak.species -o out -f glb,fbx -t ../datasets/
```

Generated textures (generated leaves, the billboard picture) are written next to the model.

## File sizes and checks

Run **verify** to check a plant before you ship it:

```sh
mimea verify presets/oak.species
```

It checks the triangle budget, that every LOD is lighter than the one before, mesh validity, that nothing goes
under the ground, file sizes (glb under 16 MB by default), generation time and that every texture is found. It
exits with code 3 if a check fails. The same checks are in the Studio's **Inspect** panel.

**Next:** [Wind and water](wind-and-water.md).
