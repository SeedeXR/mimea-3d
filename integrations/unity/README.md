# Mimea in Unity

Tested in Unity 6000.4.8f1 with URP 17.4.0 and glTFast (`com.unity.cloud.gltfast`) 6.14.1, in batch mode on macOS
(batch test 2026-12-19, `Tests/`: all checks pass for oak, monstera and mpingo, FBX and glb). Nothing has been looked at on
screen yet: the wind motion and the shading are compiled and wired up, but no one has watched them.

## Install
Copy `Editor/` and `Shaders/` into `Assets/`. Do not copy `Tests/`: it is a batch-mode check for a throwaway project.

## LODs
- **FBX**: the LODGroup is added on import (`MimeaLodGroup`, an AssetPostprocessor). There are 4 LODs, which switch at 50%, 25%, 10% and 2% of screen height. The billboard casts no shadows. Each LOD is one renderer with one submesh per material (bark, leaf, ...).
- **glb** (glTFast): drop the model in a scene, select it, then **Tools > Mimea > Add LOD Group**. This gives the same 4 LODs with the same thresholds. Each LOD has one renderer per material.

Both importers give the same result in metres, at the same positions. Unity mirrors X: Mimea's (x, y, z) becomes (-x, y, z). Vertex colours (baked AO, leaf tint) and the wind UVs arrive on both paths.

## Wind
Mimea writes UV2 = (sway weight, phase). It arrives as mesh `uv1` (UV1 in Shader Graph, TEXCOORD1 in HLSL).

- **Mimea/Foliage** (URP shader): set `Wind Amplitude` in object units, which are metres here (the studio uses 1.2% of plant height). **Tick "Wind UV from glTF" on materials used with glb imports.**
- **Shader Graph**: a Custom Function node with `MimeaWind.hlsl` (see the comment at the top of that file). For glb, feed UV1 as (x, 1 - y).

Why the glTF toggle: glTFast flips V of every UV set, TEXCOORD_1 included. This was measured: every glb vertex has `uv1.y == 1 - FBX uv1.y`. The FBX path keeps the exported phase. Without the toggle, glb plants still sway out of sync with each other, but not with the same phases as Mimea Studio.

## Test (batch mode)
`Tests/run_unity_test.py` (stdlib Python) builds a throwaway URP project, exports the presets as glb + fbx into it and
runs `MimeaImportTest.Run`. It prints one `[mimea] PASS/FAIL` line per check and exits non-zero on any failure:

    cmake -S . -B build -G Ninja -DMIMEA_BUILD_STUDIO=OFF && cmake --build build   # mimea --version: fbx: yes
    python3 integrations/unity/Tests/run_unity_test.py --project /tmp/mimea_unity_test --datasets <path>/datasets

Options: `--unity <editor binary>` (default: Hub's 6000.4.8f1 on macOS), `--mimea`, `--presets oak,monstera,mpingo`,
`--keep` (keep the project and logs; otherwise both are deleted). It needs a licensed Unity, network for the packages
and ~2 GB free while running. Dataset textures are copied into `Assets/Mimea/datasets/` and the plants are exported
with `-t ../datasets/`, because Unity only imports files under `Assets/`; do the same in a real project.
Checks: one LODGroup with 4 LODs at 0.5/0.25/0.1/0.02 and no billboard shadows; per LOD one material per Mimea part
(the FBX layer-0 regression); a texture on every material; vertex colours; uv1 on every LOD, equal between FBX and glb
up to the V flip; `Mimea/Foliage` and `MimeaWind.hlsl` compile (base variant) for Metal, Vulkan, D3D and GLES3x.
