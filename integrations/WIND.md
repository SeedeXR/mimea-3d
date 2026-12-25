# Mimea wind and water motion

One motion model for every engine: `integrations/shaders/MimeaFlow.hlsl` (Unreal Custom node, Unity include),
ported line for line to GLSL in `studio/viewport.cpp` (the studio preview) and to Python in
`integrations/shaders/mimea_flow.py` (`flow_math`: builds Blender's Geometry Nodes graph, runs Maya's mimeaFlow
deformer with numpy, and is the test reference; the Blender add-on embeds an exact copy, `tests/test_flow_copies.py`). Research and sources: `memory/research_wind.md`. Change the model in all four places together; a unit
test keeps the Unity copy (`integrations/unity/Shaders/MimeaFlow.hlsl`) identical to the shared one, and
`tests/test_blender_wind.py` checks Blender's evaluated vertices against `flow_math` (air and water).

## Principles (from the research)
- **Plants keep their own frequencies.** Trunks, branches, blades and leaves oscillate at their natural
  frequencies at every wind speed (lock-in; Py et al. 2006). Wind changes amplitudes, the mean lean and the gust
  pattern, never the frequencies.
- **Lean grows like U², then saturates** (tree deflection ~ U², Jackson et al. 2021; reconfiguring drag,
  Vogel exponent -0.7 to -1.1, Gosselin 2019). In water, blades follow drag ~ U^(4/3) (Luhar & Nepf 2011).
- **Gusts and honami travel downstream** at ~1.5x the canopy-top wind and peak ~1.4x the mean (IEC gust factor);
  neighbours bend in turn because the gust field lives in world space.
- **Short plants feel less wind** (log profile, z0 = 1 cm: a 5 cm lawn ~0.23x the 10 m wind, 1 m ~0.67x).
- **Stiffness follows build.** Slender stems (bamboo H/D > 100, palms ~45) bend far; massive trunks (baobab
  H/D ~ 3, cacti) stay still while their limbs move. Calcified chains (Halimeda) only flex a few degrees.
- **Under water, plants go with the flow**: they follow the water displacement (a quarter period behind the
  velocity), excursion A = u_b T / 2pi; blades longer than the excursion move only near the tip.
- **Length is kept**: stems bend into constant-curvature arcs (like a bend deformer), not shears or rotations, so
  grass laid flat by a storm keeps its length and never pierces the ground.

## Data
Per vertex (exported in glTF, USD and FBX):

| Channel | glTF / FBX / USD | x | y |
|---|---|---|---|
| UV1 | `TEXCOORD_1` / `mimea_wind` / `primvars:mimea_wind` | branch bend weight: 0 on trunks, distance along the branches from where the limb leaves its trunk, over the plant's longest such distance | phase shared by the whole limb (its twigs, leaves and fruit move with it) |
| UV2 | `TEXCOORD_2` / `mimea_flutter` / `primvars:mimea_flutter` | flutter weight: 0 on wood and at the leaf stalk, 1 at the leaf tip (0 on rigid succulent leaves) | leaf phase |

Per plant (`Model::Wind`; glTF `extras.mimea_wind` on the root node, USD `customData.mimea_wind`, FBX root
user properties `mimea_*`, and the sidecar `<name>.mimea.json` with the material slots):

| Value | Meaning | How it is set |
|---|---|---|
| `medium` | air or water | species `medium` (all marine presets: water) |
| `height` | m | generated mesh |
| `sway_hz` | natural sway frequency | 1.6/sqrt(H): 0.2-0.5 Hz for 14-20 m trees, ~2 Hz for 0.7 m crops, within 2x of every measured value found (Jackson 2021, Moore & Maguire 2004, Py 2006, saguaro: Moore 2025) |
| `lean_speed`, `max_lean` | lean(U) = max_lean (1 - exp(-(U/lean_speed)^k)), radians of tip slope | air: by height (grass ~75 deg flat, big trees ~15 deg) times slenderness H/D / 40 (capped at 46 deg for woody stems). Water: by slenderness (seagrass and kelp swept by 0.06-0.2 m/s; stocky Kappaphycus and calcified Halimeda nearly rigid) |
| `leaf_size`, `flutter_hz` | flutter amplitude scale, frequency | leaf size; 7 sqrt(0.12/size) Hz (cherry leaves 6-8 Hz, Tadrist 2018) |
| `stem_bend` | 1: bends on its stems; 0: no real stem (grass tuft, seagrass shoot) | stems' height over plant height |

World (one per scene; studio weather card, Unreal `MPC_MimeaFlow`, Unity `MimeaWeather`):
- **Wind**: Beaufort 0-12 to m/s (WMO band midpoints), direction, gustiness (0.3 = peaks ~1.4x the mean).
- **Sea**: wave height, period, depth and current to near-bed orbital velocity u_b = pi H / (T sinh kh) and
  wavelength (dispersion w^2 = g k tanh kh). Presets from East African measurements:

| Sea state | Waves | Depth | Current | u_b (computed) |
|---|---|---|---|---|
| Calm lagoon | 0.1 m, 3 s | 2 m | 0.05 m/s | 0.08 m/s |
| Reef flat (Kunduchi tidal flat) | 0.3 m, 8 s | 1.5 m | 0.15 m/s | 0.37 m/s |
| Exposed monsoon coast | 1.0 m, 8 s | 5 m | 0.1 m/s | 0.63 m/s |
| Tidal channel (Chwaka Bay) | 0.2 m, 4 s | 4 m | 0.4 m/s | 0.10 m/s |

## Layers (in `MimeaFlowCore::run`)
1. **Stem bend** (air): lean at the gusty local wind + sway at `sway_hz` whose phase travels with the wind
   (honami), arc-bent downstream, scaled by `stem_bend`. Water: current lean + wave sway following the water
   displacement + monami (slow coherent waving of meadows above 0.1 m/s current).
2. **Limbs**: offset ~ H x weight^2 x load, at ~2x the trunk frequency, one phase per limb; load ~ (U/35)^1.83
   (Tadrist 2018). In water they follow the wave.
3. **Leaf flutter** along the leaf normal at `flutter_hz`: starts ~1.35 m/s, full by ~2.6 m/s, fades above
   ~11 m/s as leaves roll up (Tadrist 2018, Li 2021).
4. **Leaf / blade bend**: every leaf or blade arcs downstream from its own base: the whole motion of grass and
   seagrass; tree leaves stream like this only in strong wind.

Frames: the core works in Mimea's frame (Y up, metres, base at the origin). Unreal: Mimea (x, y, z) = Unreal
(X, Z, Y) cm and the FBX importers flip V; Unity: Mimea (x, y, z) = Unity (-x, y, z), glTFast flips V.

## Engines
- **Studio**: wind preview (Space); the weather card picks Beaufort / direction / gusts, or the sea state for
  underwater plants. `--beaufort N`, `--sea N`, `--wind-dir D` with `--frames N --screenshot out.png` capture it.
- **Unreal**: `mimea_unreal.import_plant(fbx)` (see `unreal/README.md`); weather: `set_wind(beaufort, direction_deg,
  gustiness)`, `set_sea("Reef flat")`, or at runtime the `MPC_MimeaFlow` vectors `FlowDirection`, `Wind`
  (speed, gustiness), `Water` (current, u_b, period, wavelength).
- **Unity**: `Mimea/Foliage` + a `MimeaWeather` component; Tools > Mimea > Apply Wind copies the sidecar values
  onto the materials (see `unity/README.md`).
- **Maya**: `mimea_maya.add_wind(mesh, fbx)` (the mimeaFlow deformer, C++ with a numpy fallback), `set_weather`, `load_weather`,
  `set_time`, `import_meadow` (exact copies up to 200 plants, an instancer with shared drivers above).
- **Blender**: `mimea_blender.import_plant(path, wind=True)` (or Object > Add Mimea Wind) adds the "Mimea Wind"
  Geometry Nodes modifier with the plant's response (sidecar, glTF extras or FBX properties); `set_weather(beaufort,
  direction_deg, gustiness, sea)` sets every plant. Works for glb, FBX and USD imports. `scripts/render_preview.py
  ... --wind 10` renders a plant in a storm.

## Interaction
Up to 4 interactors (footsteps, vehicles, a boat or diver in a seagrass bed) push plants aside: a sphere at a world
position with a radius moves every point within it outward, more toward the tips, by up to 80% of the radius, and
lowers it to keep its length (`MimeaFlowCore::push`, applied after `run`). Studio: none. Unreal: `MPC_MimeaFlow`
`Interactor0-3` (world cm + radius cm; Blueprint updates them each frame) or `set_interactors([(x, y, z, r)])`.
Unity: `MimeaWeather.interactors` (transforms) + `interactorRadius`. Blender: the modifier's `Interactor 1-4` object
slots + `Radius 1-4`, followed live, or `set_interactors([(obj, radius)])`.

## Rotated plants
The model runs in the plant's own axes: flow directions are turned into them, and so must every world position be, or
rotated neighbours would take their gusts from different places. `MimeaFlowCore::turn(p, dw, dl)` (`turn_pivot` in
Python) does it for the pivot and the interactors, from the flow direction in the world (`dw`) and in the plant's axes
(`dl`). Unity: `MimeaPivot` in `MimeaWind.hlsl` (Shader Graph: put it before `MimeaFlow`). Unreal: transforms use
Instance space (World to Local would mean the component, not the instance). `tests/test_flow_copies.py` checks that a
plant moves the same way at any yaw.

## Meadows and stands
`mimea scatter <preset> --area 4 [--density N] [--variants 3]` writes a few seed variants and `<name>_meadow.json`
(blue-noise placements: variant, x, z, yaw, scale). Density defaults to the preset's `scatter_density`: measured for
seagrasses (shoots/m2 over shoots per clump: Thalassia 996, Syringodium 4351, Thalassodendron 531, Enhalus 248 at
Gazi Bay, Posidonia 610 at 5 m), else plants about half their height apart. Importers place every plant at its own
world position, so gusts and waves roll across the meadow: Blender `import_meadow(json)` (linked duplicates),
Unreal `import_meadow(json)` (one HISM actor per variant), Unity Tools > Mimea > Import Meadow, Maya
`import_meadow(json)`. Instanced meadows in Blender and Maya share one deformed source between plants of a variant in
the same 8 m band along the flow (repeating every 4) that face the same way within 30 degrees (Maya: 45, its sources
cost more).

## Limits
- One wind direction per scene; no local vortices or wind zones (interactors cover footsteps and vehicles).
- Branch motion is per limb (one phase per first-order limb), not a full pivot hierarchy (Pivot Painter style).
- Measured lean angles for most species and kelp phase lags were not found; those constants are estimates
  anchored on the nearest measurements (marked [E] in `memory/research_wind.md`).
