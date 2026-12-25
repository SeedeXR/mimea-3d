# Mimea in Maya

Tested headlessly in Maya 2027 with mayaUsd 0.37 (`tests/test_maya_import.py`, `tests/test_maya_wind.py`). No
picture here: the Maya tests run without a viewport.

## Import a plant

In the Script Editor (Python):

```python
import sys; sys.path.append(r"<Mimea>/integrations/maya")
import mimea_maya
mimea_maya.import_fbx(r"/path/to/out/oak.fbx")    # an exported FBX
mimea_maya.generate("oak")                        # or run mimea on a preset and import the result
```

- The FBX LOD group becomes a native **lodGroup** (switches by screen height).
- One shading group per material, with a **Standard Surface** built from `oak.mimea.json` beside the FBX: roughness,
  light through leaves (thin walled), soft light inside thick succulents, glow, and bark relief as displacement.
  Arnold renders it as is; for a halo around glowing parts add Arnold's **Bloom** imager.
- Textures are re-anchored to the FBX's folder so they are found. `generate` keeps them in your project's
  `sourceimages/mimea/`.
- The wind data arrives as UV sets `mimea_wind` and `mimea_flutter` and the colour set `colorSet0`.
- `generate` uses the `mimea` program from the `MIMEA_BIN` environment variable, or `build/mimea` in a source
  checkout.

**USD:** File ▸ Import an `.usda` through mayaUsd; its **lod** variant set switches LODs.

## Wind and water

Mimea's wind and water run in Maya through the **mimeaFlow** deformer, driven by Maya's time. It uses the same model
as Blender, Unity, Unreal and the studio, and comes in two builds with the same node and attributes:
- **Compiled (C++, fast):** `integrations/maya/plugin/`, built by CMake when Maya is installed
  (`build/maya/mimea_flow.bundle`, `.so` or `.mll`). Installers ship it in `integrations/maya/plug-ins/`. Rebuild it
  for each Maya version you use (`MAYA_LOCATION` picks the Maya).
- **Python fallback:** `mimea_flow_deformer.py` (numpy), used when no compiled plug-in matches your Maya.

`mimea_maya` loads the compiled one when it can. `MIMEA_MAYA_PLUGIN=python` forces the fallback. `tests/test_maya_wind.py`
checks both against the reference model: the deformed oak matches to 0.00002 mm.

```python
import mimea_maya
nodes = mimea_maya.import_fbx(r"/path/to/out/oak.fbx")
mimea_maya.add_wind("oak_LOD0", r"/path/to/out/oak.fbx")      # reads oak.mimea.json beside the FBX
mimea_maya.set_weather(beaufort=8, direction_deg=30)          # every mimeaFlow node in the scene
mimea_maya.set_weather(sea="Tidal channel")                   # sea plants: waves and current
mimea_maya.set_time(2.0)                                      # freeze at a moment; set_time(None) follows time1
```

Press play: the plant moves. The deformer has keyable attributes (`windSpeed`, `gustiness`, `localWind`, ...) if you
want to animate the weather by hand. Directions are in Maya's world frame (degrees from +X toward +Z).

## Meadows and Jenga Dunia worlds

```python
mimea_maya.import_meadow(r"/path/to/thalassia_hemprichii_meadow.json")   # `mimea scatter` or a Jenga Dunia world
```

- Up to 200 plants: one deformed copy per plant, each with its own terrain wind and water.
- Above that: one Maya **instancer** fed by wind drivers. Plants of one shape that stand in the same 8 m band along the
  flow and face roughly the same way share a driver. Gusts and waves still roll across, every plant leans downwind,
  and the plants share geometry.
- Importing the same meadow again replaces it.
- A weather file beside the instances file (`<name>_weather.json`) sets the weather.
- Maya is Y up in centimetres: plants land at the Mimea position × 100, the same frame as Jenga Dunia's terrain FBX.

**Speed** (Maya 2027, Apple Silicon):

| | Compiled | Python fallback |
|---|---|---|
| One oak (47,407 vertices), per frame | 4.1 ms | 51 ms |
| 1,369-plant Jenga Dunia planting (96 drivers), per frame | 0.21 s | |
| Same planting, import | 2.8 s | |
