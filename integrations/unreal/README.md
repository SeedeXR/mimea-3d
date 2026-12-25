# Mimea in Unreal

**Tested** in UE 5.9 (Interchange and legacy FBX import, Metal renderer): import, LODs, materials, textures, UVs,
axes, the wind and water materials, and rendered frames (calm against storm, instances turned by 0, 90 and 180°). Details:
`TEST_RESULTS.md`. Re-run: `python3 integrations/unreal/run_unreal_test.py --datasets <datasets/> --ddc <cache folder>` (the first run
compiles shaders for some minutes; with the kept cache later runs take about 80 s).

## Import
`mimea_unreal.py`: `import_fbx(path)` makes one Static Mesh with all LODs (Interchange, the UE 5.5+ default, or the
legacy importer), with Mimea's LOD screen sizes (1.0 / 0.5 / 0.25 / 0.1), centimetres and vertex colours.
Unreal position = Mimea (x, z, y) x 100. The FBX UV sets arrive as:

| FBX UV set | Unreal UV channel | Material node |
|---|---|---|
| `map1` (textures) | 0 | `TexCoord[0]` |
| `mimea_wind` (x = sway weight 0..1, y = phase 0..1) | 1 | `TexCoord[1]` (Coordinate Index = 1) |

Keep "Generate Lightmap UVs" writing to channel 2 or higher (the default is the first free channel, 2), so it does not overwrite `mimea_wind`.

## Wind and water
Model, data and sources: `../WIND.md`.

    import mimea_unreal
    mimea_unreal.import_plant(r"C:/.../oak.fbx")        # FBX + its oak.mimea.json: materials with wind
    mimea_unreal.set_wind(beaufort=6, direction_deg=30)  # editor default weather
    mimea_unreal.set_sea("Reef flat")                    # underwater plants (or wave_height=, period=, depth=, current=)
    mimea_unreal.set_time(2.0)                           # a fixed moment (None = engine clock)
    mimea_unreal.set_interactors([(0, 0, 0, 150)])       # push plants aside: x, y, z, radius in cm (Blueprint: MPC Interactor0-3)
    mimea_unreal.import_meadow(r"C:/.../thalassia_hemprichii_meadow.json")  # `mimea scatter -f fbx` output

`import_plant` builds once, in `/Game/Mimea/Flow`:
- `MPC_MimeaFlow`, a Material Parameter Collection with `FlowDirection` (world x, y), `Wind` (speed m/s, gustiness)
  and `Water` (current, near-bed orbital velocity, wave period, wavelength). Change these at runtime with
  **Set Vector Parameter Value** on the collection.
- `M_MimeaPlant` (opaque: bark, fruit) and `M_MimeaPlantMasked` (two-sided, alpha mask: leaves, flowers, billboard):
  BaseColor x Tint x Vertex Color, Normal, RoughnessMap x Roughness, EmissiveMap x EmissiveColor, Translucency (into
  Subsurface Color), relief (`HeightMap`, `HeightM`, static switch `Relief`; opaque only), and a Custom node with
  `integrations/shaders/MimeaFlow.hlsl` on World Position Offset. The masters carry a version tag: a newer script
  rebuilds them in place.

Then every material slot of the plant gets an instance `MI_<material>` with its textures (Mimea's OpenGL normal maps
imported with the green channel flipped), its shading model (Two Sided Foliage for thin leaves, Subsurface for thick
flesh, Default Lit otherwise), and its wind response (`MimeaPlant`, `MimeaPlant2` from the sidecar).
`import_fbx` alone still imports with Unreal's own materials and no wind.

UV channels: 0 textures, 1 `mimea_wind`, 2 `mimea_flutter`; lightmap UVs go to channel 3. Unreal position =
Mimea (x, z, y) x 100, and both importers store V flipped; the Custom node code converts both.
