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
- One shading group per material; textures are re-anchored to the FBX's folder so they are found.
- The wind data arrives as UV sets `mimea_wind` and `mimea_flutter` and the colour set `colorSet0`.
- `generate` uses the `mimea` program from the `MIMEA_BIN` environment variable, or `build/mimea` in a source
  checkout.

**USD:** File ▸ Import an `.usda` through mayaUsd; its **lod** variant set switches LODs.

## Wind and water

Mimea's wind and water run in Maya through the **mimeaFlow** deformer (`integrations/maya/mimea_flow_deformer.py`).
It uses the same model as Blender, Unity, Unreal and the studio, evaluated with numpy on every vertex and driven by
Maya's time. `tests/test_maya_wind.py` checks it against the reference model: the deformed oak matches to 0.00002 mm.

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
- Above that: one Maya **instancer** fed by wind drivers. There is one driver per variant and band: 16 bands of 2 m
  along the flow. Gusts and waves still roll across, and the plants share geometry.
- A weather file beside the instances file (`<name>_weather.json`) sets the weather.
- Maya is Y up in centimetres: plants land at the Mimea position × 100, the same frame as Jenga Dunia's terrain FBX.

**Speed:** the deformer runs in Python, so it suits playblasts and renders rather than real-time playback. On a
1,199-plant Jenga Dunia coast (111 drivers, oaks of 47,000 vertices) one frame takes about 1.8 s and the scene peaks
at about 3.2 GB. For faster playback, scatter fewer variants or use the LOD1 mesh for distant plants.
