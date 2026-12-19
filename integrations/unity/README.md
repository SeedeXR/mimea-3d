# Mimea in Unity

Tested in Unity 6000.4.8f1 with URP 17.4.0 and glTFast (`com.unity.cloud.gltfast`) 6.14.1, in batch mode on macOS
(batch test 2026-12-19, script since lost and to be recreated: all checks pass for oak and monstera, FBX and glb). Nothing has been looked at on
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
