# Project Context

## Vision
An open-source, lightweight, cross-platform procedural vegetation generator that produces production-ready plants with proper LODs for Unity, Unreal, Maya and Blender. Academic research project.

## Background (verified 2026-12-18)
- `../app/` holds the installed commercial **PlantFactory** (e-on software / Bentley): 626 MB of closed-source macOS binaries under a proprietary EULA. It cannot be modified, and its EULA restricts reverse engineering and redistribution.
- ASWF TAC issue #1059 proposed open-sourcing VUE and PlantFactory (Apache-2.0). **TAC declined the project**; a maintainer comment says the release will instead go through the Linux Foundation, and code cleanup is ongoing. No public source repository existed at the time of writing (`github.com/vue3d-project` was not found).
- Therefore Mimea is a **clean-room** implementation: original code; it neither decompiles nor copies `app/`, the Bentley catalogs or their file formats. If Bentley publishes the source, compare and merge deliberately, and record decisions in `handover_session.md`.

## Objectives
1. Generate trees, palms and shrubs from small text presets, deterministically (preset + seed).
2. Ship LOD chains: LOD0 hero mesh -> LOD1/2 reduced -> LOD3 billboard with a baked impostor texture.
3. Export glTF 2.0 (.glb), USD (.usda), FBX (Autodesk FBX SDK, binary/ASCII), OBJ.
4. Integrate with Blender (add-on), Unity (LODGroup editor script), Unreal (Python importer) and Maya (Python importer), plus a CLI and an MCP server for agents.
5. Run on Windows, macOS and Linux with low CPU, RAM and GPU use (no GPU needed to generate).

## Deliverables
`mimea` CLI and `mimea_core` library (C++17, CMake), presets, dataset fetcher, integrations, MCP server, tests, and these governance docs.

## Success metrics (current measurements in `handover_session.md`)
- Generation of all 4 LODs < 100 ms per plant; CLI peak RSS < 64 MB (measured: 4-30 ms, 16-41 MB on Apple Silicon, Release).
- Binary < 10 MB with FBX SDK statically linked (measured 7.5 MB), compared with 626 MB for the commercial install.
- Zero errors and warnings from the Khronos glTF validator; FBX readable by the Autodesk SDK and by Blender; USD and OBJ import in Blender with matching triangle counts.
- `ctest` green on all three OSes in CI.

## Constraints
- C++17, CMake >= 3.16; the core has no third-party dependency. The Autodesk FBX SDK is the FBX backend: required by default, can be switched off with `-DMIMEA_WITH_FBXSDK=OFF`, and is never vendored (licence).
- Apache-2.0 for project code. Datasets keep their own licences (CC0 / CC-BY-4.0 / MIT); Bentley catalogs are proprietary and kept local only.
- Coordinate convention: Y-up, metres, right-handed, CCW front faces.

## Target users
Technical artists, game and VFX pipeline TDs, researchers in procedural botany, and AI agents driving asset generation over MCP.

## Evaluation criteria
Visual plausibility (Blender preview renders), LOD continuity (nested leaf subsets, impostor matches silhouette), format validity, performance budgets, and maintainability (a new contributor builds, tests and adds a preset in under 30 minutes).
