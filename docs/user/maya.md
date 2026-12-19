# Mimea in Maya

Tested headlessly in Maya 2027 with mayaUsd 0.37 (`tests/test_maya_import.py`). No picture here: the Maya test runs
without a viewport.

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

## Wind

Maya has no Mimea wind yet: the data is in the file (UV sets), but no deformer reads it. Use Blender, Unity or
Unreal for moving plants.
