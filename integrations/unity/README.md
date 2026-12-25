# Mimea in Unity

Tested in Unity 6000.4.8f1 with URP 17.4.0 and glTFast (`com.unity.cloud.gltfast`) 6.14.1, in batch mode on macOS
(batch test 2026-12-19, `Tests/`: all checks pass for oak, monstera and mpingo, FBX and glb). The wind is rendered on screen in batch
(`--capture`, Metal): frames change between calm and storm and over time, and the shading looks right.

## Install
Copy `Editor/`, `Runtime/` and `Shaders/` into `Assets/`. Do not copy `Tests/`: it is a batch-mode check for a throwaway project.

## Materials
**Tools > Mimea > Apply Wind** reads `<name>.mimea.json` and fills `Mimea/Foliage`: base, normal, roughness, height and
emission maps, translucency (thin leaves: light from behind; `solid`: scattering inside thick flesh), relief depth in
metres (parallax), HDR emission, culling. It also sets the textures' import type (linear or sRGB, normal) and keeps
leaf coverage in the mips. Bloom is URP's own (a Volume, HDR on). Use the Linear colour space.

## LODs
- **FBX**: the LODGroup is added on import (`MimeaLodGroup`, an AssetPostprocessor) to every FBX with a `.mimea.json` beside it. There are 4 LODs, which switch at the plant's own sizes (50%, 25%, 10% and 2% of screen height). The billboard casts no shadows. Each LOD is one renderer with one submesh per material (bark, leaf, ...).
- **glb** (glTFast): drop the model in a scene, select it, then **Tools > Mimea > Add LOD Group**. This gives the same 4 LODs with the same thresholds. Each LOD has one renderer per material.

Both importers give the same result in metres, at the same positions. Unity mirrors X: Mimea's (x, y, z) becomes (-x, y, z). Vertex colours (baked AO, leaf tint) and the wind UVs arrive on both paths.

## Wind and water
Model, data and sources: `../WIND.md`. Mimea writes two wind UV sets: UV1 = (branch bend weight, limb phase) and
UV2 = (leaf flutter weight, leaf phase); they arrive as mesh `uv1` and `uv2` (TEXCOORD1/2). Each plant also has its
wind response in `<name>.mimea.json` next to the model.

1. Add one **MimeaWeather** component to the scene (Runtime/): Beaufort force 0-12, direction, gustiness, and the sea
   state for underwater plants (calm lagoon, reef flat, exposed monsoon coast, tidal channel, or custom waves).
2. Use **Mimea/Foliage** on the plant's materials, then select the plant and run **Tools > Mimea > Apply Wind**: it
   copies the plant's height, sway frequency, stiffness and leaf flutter from the sidecar onto the materials.
   **Tick "Wind UV from glTF" on materials used with glb imports.**
3. Shader Graph: a Custom Function node with `MimeaWind.hlsl` (`MimeaFlow`, see the comment at the top of that file).
   Pass the pivot through `MimeaPivot` first, so rotated plants keep their place in the gusts.
   `MimeaFlow.hlsl` must sit next to it; it is an exact copy of `integrations/shaders/MimeaFlow.hlsl`.

4. Interactors: give MimeaWeather up to 4 transforms (a character, a vehicle) with radii: plants within a radius are
   pushed aside. Time: "Override Time" pauses or scrubs the wind (cinematics, captures).
5. Meadows: `mimea scatter <preset> -f fbx` into Assets/, then **Tools > Mimea > Import Meadow** on the
   `<name>_meadow.json`. Up to 500 plants become GameObjects, each with a `MimeaLocal` component that keeps its
   terrain wind; above that a `MimeaMeadowRenderer` draws them.

Why the glTF toggle: glTFast flips V of every UV set (measured: every glb vertex has `uv1.y == 1 - FBX uv1.y`); the
FBX path keeps the exported phases. Without the toggle plants still move, but not with Mimea Studio's phases.

## Test (batch mode)
`Tests/run_unity_test.py` (stdlib Python) builds a throwaway URP project, exports the presets as glb + fbx into it and
runs `MimeaImportTest.Run`. It prints one `[mimea] PASS/FAIL` line per check and exits non-zero on any failure:

    cmake -S . -B build -G Ninja -DMIMEA_BUILD_STUDIO=OFF && cmake --build build   # mimea --version: fbx: yes
    python3 integrations/unity/Tests/run_unity_test.py --project /tmp/mimea_unity_test --datasets <path>/datasets

Options: `--unity <editor binary>` (default: Hub's 6000.4.8f1 on macOS), `--mimea`, `--presets oak,monstera,mpingo`,
`--keep` (keep the project and logs; otherwise both are deleted). It needs a licensed Unity, network for the packages
and ~2 GB free while running. Dataset textures are copied into `Assets/Mimea/datasets/` and the plants are exported
with `-t ../datasets/`, because Unity only imports files under `Assets/`; do the same in a real project.
`--capture DIR` adds a second run with a renderer (Metal) that renders each plant at fixed wind moments (Beaufort
0/6/10 or calm lagoon/reef flat/tidal channel) with `Tests/MimeaRenderCapture.cs`, saves PNGs and checks that the
images change (calm vs storm, two moments).
Checks: one LODGroup with 4 LODs at 0.5/0.25/0.1/0.02 and no billboard shadows; per LOD one material per Mimea part
(the FBX layer-0 regression); a texture on every material; vertex colours; uv1 on every LOD, equal between FBX and glb
up to the V flip; `Mimea/Foliage` and `MimeaWind.hlsl` (`MimeaFlow`, float and half) compile (base variant) for Metal, Vulkan, D3D and GLES3x.
