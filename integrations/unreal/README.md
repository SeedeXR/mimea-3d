# Mimea in Unreal

**Tested** in UE 5.9 headlessly (Interchange and legacy FBX import): import, LODs, materials, textures, UVs, axes and
the wind material graph pass. The wind material compile and the sway on screen are not verified yet. Details:
`TEST_RESULTS.md`. Re-run: `python3 integrations/unreal/run_unreal_test.py --datasets <datasets/>`.

## Import
`mimea_unreal.py`: `import_fbx(path)` makes one Static Mesh with all LODs (Interchange, the UE 5.5+ default, or the
legacy importer), with Mimea's LOD screen sizes (1.0 / 0.5 / 0.25 / 0.1), centimetres and vertex colours.
Unreal position = Mimea (x, z, y) x 100. The FBX UV sets arrive as:

| FBX UV set | Unreal UV channel | Material node |
|---|---|---|
| `map1` (textures) | 0 | `TexCoord[0]` |
| `mimea_wind` (x = sway weight 0..1, y = phase 0..1) | 1 | `TexCoord[1]` (Coordinate Index = 1) |

Keep "Generate Lightmap UVs" writing to channel 2 or higher (the default is the first free channel, 2), so it does not overwrite `mimea_wind`.

## Wind material
Material functions are binary `.uasset`s, so build it once by hand (about two minutes):

1. Add a **Custom** node. Paste all of `MimeaWind.ush` into **Code**. **Output Type**: `CMOT Float 3`.
2. Add inputs named exactly `Position`, `TexCoord1`, `Time`, `Amplitude`, `Frequency`, and wire:
   - `Position` <- **Local Position** (UE 5; on UE 4 use **Pre-Skinned Local Position**). For per-instance variety feed **Absolute World Position** instead: the motion then depends on placement and no longer matches the studio.
   - `TexCoord1` <- **TexCoord** with Coordinate Index `1`.
   - `Time` <- **Time**.
   - `Amplitude` <- Scalar Parameter, centimetres (the studio uses 1.2% of plant height, e.g. 12 for a 10 m tree).
   - `Frequency` <- Scalar Parameter, default `1`.
3. Custom output -> **Transform Vector** (Source: Local Space, Destination: World Space) -> material **World Position Offset**. With Absolute World Position as input, skip the transform.
4. Leaves: Blend Mode Masked, Two Sided on, Opacity Mask from the texture alpha. Multiply Base Color by **Vertex Color** RGB: it carries baked AO and per-leaf tint.

Mimea Studio's motion is reproduced under assumptions measured in UE 5.9 with both importers: Mimea x, y, z become Unreal X, Z, Y in centimetres, and the `mimea_wind` V arrives flipped (1 - v). If you import some other way and sway looks tiny or huge, the units differ; if it pivots around the wrong axis, swap `Position.z` in the code for your up axis.
