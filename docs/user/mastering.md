# Mastering Mimea

## Write a new species from research

A preset is a text file. Start from a similar plant, then set each value from real measurements.

1. **Copy a close relative.** A new palm? Copy `presets/coconut.species`. A shrub? `presets/shrub.species`.
2. **Find the numbers.** Floras, extension services and papers give height, trunk diameter, crown shape, leaf
   length and width, leaf count. Write the sources in comments (`# ...`) at the top, as every Mimea preset does.
3. **Set the plant:**
   ```
   name = my_palm
   seed = 1
   height = 14            # metres, from the flora
   height_var = 2
   base_radius = 0.18     # trunk radius at the base (half the diameter)
   levels = 2             # trunk + fronds
   leaves_per_stem = 140
   leaf_size = 0.6
   ```
   Branch levels go in `[level0]` (trunk), `[level1]`, ...: `length`, `branches`, `down_angle`, `curve`,
   `gravity`, `break_chance` and more. Every key, its range and meaning is in `presets/README.md`.
4. **Look at it** in the Studio from several sides, in wind, and against photos of the real plant.
5. **Check it:** `mimea verify presets/my_palm.species`.

Under water? Set `medium = 1`: the plant moves with waves and currents. A meadow plant? Set `scatter_density`
(plants per m²) from a field survey.

## Realism checklist

- Height, trunk thickness and crown width match the measurements (the Inspect panel and stats card show the height).
- The silhouette from far away (LOD2 and the billboard) still reads as the species: press **C**.
- Leaf size is real (the Studio grid has 1 m squares at medium zoom).
- In wind: big trees sway slowly, grass quickly; slender stems bend more. If a plant moves wrongly, check its
  `height` and `base_radius`: Mimea derives its stiffness from them.

## Budgets and performance

| Check | Default limit | Change with |
|---|---|---|
| LOD0 triangles | 150,000 | `mimea verify --max-tris` |
| glb file size | 16 MB | `--max-glb-mb` |
| Generation time | 500 ms | `--max-ms` |

To lighten a plant: fewer `leaves_per_stem`, fewer `branches` on the last level, fewer `segments`, leaf cards with
several leaves in one texture (an atlas) instead of many single leaves. Every LOD must be lighter than the one
before; `verify` checks it.

## Wind tuning

Mimea computes each plant's wind response (sway frequency, how far it leans, leaf flutter) from its size and shape;
it is written to `<name>.mimea.json`. The rules and research are in `integrations/WIND.md`. To see a plant in a
storm without an engine:

```sh
Mimea --frames 60 --beaufort 10 --screenshot storm.png presets/my_palm.species
```

## Contributing

- Read `memory/session_start.md`, then `memory/instruction.md` (coding rules) and `memory/test.md` (tests).
- Build and test: `cmake --build build && ctest --test-dir build`. New presets are tested automatically.
- After a deliberate change in plant shape, update the regression baseline: `MIMEA_UPDATE_BASELINE=1 build/mimea_tests`,
  and say why in the commit.
- Pictures in this guide: `python3 -I scripts/make_docs_images.py`.
