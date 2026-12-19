# Mind Map

```mermaid
mindmap
  root((Mimea))
    Inputs
      presets/*.species
        8 species: oak pine spruce birch willow maple palm shrub
        calibrated height/DBH from Tallo p90
      datasets/ (git-ignored)
        textures: Poly Haven bark CC0, ambientCG leaf atlases CC0
        traits: Tallo CC-BY-4.0, BAAD CC0
        presets: Weber-Penn 1995 params (MIT repo)
        scans: Zenodo Quercus TLS CC-BY-4.0
        proprietary: Bentley Plant Catalogs (local only)
    Core C++17
      species.cpp parser + validation
      generator.cpp skeleton, tubes, leaves, LODs
      impostor.cpp rasterizer + PNG
      exporters
        glb
        usda variant set
        obj per LOD
        fbx via Autodesk SDK LODGroup
    Interfaces
      CLI mimea (--json)
      MCP server (stdio, stdlib Python)
      C++ API mimea.h
    Integrations
      Blender add-on (verified headless)
      Unity LODGroup script + URP wind shader (batch-tested, Unity 6000.4)
      Unreal Python importer (untested)
      Maya Python importer (headless-tested, Maya 2027 + mayaUsd)
    Quality
      ctest: unit, integration, regression baseline, perf
      Khronos glTF validator
      FBX SDK readback + Blender import
      Blender preview renders
    Governance docs
      agent_profile session_start instruction philosophy
      architecture mindmap project_context design
      docs test todo handover_session
```

## Key relationships
- `Species` -> `generate()` -> `Skeleton` is the single source of geometry. Every LOD and the impostor are derived from it, which guarantees consistency.
- `LodSettings.screen_size` reaches the engines three ways:
  - glTF: extras.
  - USD: customData.
  - FBX: LOD group thresholds.

  Unity's postprocessor uses the same defaults.
- Texture paths in presets are relative to `datasets/`. The CLI's `--texture-root` rebases them for each output directory, and the integrations compute it automatically.
- Tests depend on `presets/` and `tests/baseline.txt`. Any change to generation shows up as a baseline diff.
