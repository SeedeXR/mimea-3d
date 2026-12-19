# Mimea in Jenga Dunia worlds

[Jenga Dunia](https://github.com/SeedeXR/jenga-dunia) builds whole worlds: terrain, erosion, rivers, coasts,
biomes and weather. Mimea grows the plants. Together, every plant lands on the terrain where its biome, slope and
water depth suit it, and moves with the wind and water of its own spot. Ridge trees bend more than valley trees,
and seagrass on an exposed reef flat sways more than seagrass in a sheltered bay.

The exact file formats and conventions are in [`integrations/JENGA_DUNIA.md`](../../integrations/JENGA_DUNIA.md).
This page is the user view.

![A Jenga Dunia coast with Mimea oaks and grass, imported in Blender](images/jd-coast-blender.jpg)

*A 512 m Jenga Dunia coast in Blender: terrain from Jenga Dunia, 1,199 Mimea plants placed by biome and slope.*

## How it works, in four steps
1. **In Jenga Dunia**, add Mimea vegetation to a scatter and pick species per biome. For sea plants Jenga Dunia also
   checks the water depth, using Mimea's measured habitat ranges (for example giant kelp grows at 7-40 m).
2. **Jenga Dunia asks Mimea** about each species (`mimea info`), then generates a few variants of each
   (`mimea <preset> -s <seed> -n <name>_v<k>`). Point Jenga Dunia at the `mimea` program with the node's `mimea_bin`
   setting or the `MIMEA_BIN` environment variable.
3. **Jenga Dunia writes two files** beside its terrain export:
   - **Instances:** where every plant stands (on the terrain surface), how it is turned and scaled, and its local
     factors:
     - `wind`: more on ridges, less in valleys;
     - `wind_dir`: wind channelled along slopes;
     - `water`: wave and current strength at that depth;
     - `water_dir`: currents running along the shore.
   - **Weather:** the world wind and the sea state (waves from Jenga Dunia's wind-sea model).
4. **In your engine**, import the terrain as usual, then import the vegetation with Mimea's importer. The weather
   file is picked up automatically:

| Engine | Import the vegetation |
|---|---|
| Blender | `import mimea_blender; mimea_blender.import_meadow("/path/to/<name>_instances.json")` |
| Unreal | `import mimea_unreal; mimea_unreal.import_meadow(r"C:/path/to/<name>_instances.json")` |
| Unity | put the files under `Assets/`, then **Tools ▸ Mimea ▸ Import Meadow** and pick the instances file |

Large worlds are fine: each engine switches to GPU instancing above a few hundred plants (see the table in the
contract). In Blender a 2 km Jenga Dunia coast with 35,832 plants imports in about 5 seconds and animates at about
0.4 s per frame using 0.84 GB.

![A Mimea seagrass meadow drawn by Unity's MimeaMeadowRenderer](images/unity-meadow-instanced.jpg)

*Unity drawing a seagrass meadow with GPU instancing (`MimeaMeadowRenderer`), leaning in a tidal current.*

## Changing the weather afterwards
The weather file only sets the starting point. Change it like any Mimea weather (see [Wind and water](wind-and-water.md)):
- Blender: `mimea_blender.set_weather(beaufort=8)` or `load_weather(path)`.
- Unreal: `mimea_unreal.set_wind(beaufort=8)`, or at runtime the `MPC_MimeaFlow` vectors.
- Unity: the **MimeaWeather** component.
Each plant keeps its local factors, so the terrain still shapes the motion.

## Where the buttons are
Jenga Dunia ships the integration as its `mimea` plugin (`plugins/mimea/` in Jenga Dunia):

| Tool | Plant a Jenga Dunia terrain with Mimea |
|---|---|
| Blender | **Object ▸ Jenga Dunia ▸ Plant with Mimea** (the `jenga_dunia_mimea` extension), on a terrain the Jenga Dunia bridge imported |
| Unreal | `jd_mimea.py` in `plugins/mimea/unreal/` |
| Unity | `JengaDuniaMimea.cs` in `plugins/mimea/unity/Editor/` |
| Maya | `jd_mimea_maya.py` in `plugins/mimea/maya/`, on a terrain group from Jenga Dunia's Maya import |

Jenga Dunia's own guide (`docs/user/mimea.md` in that repository) walks through each one.

## Status
- **Working in all four tools on real Jenga Dunia worlds**, tested by both projects.
- **Large worlds:**
  - Unreal places 91,957 plants with positions matching to 3e-11 cm.
  - Unity draws 91,957 plants in under a second.
  - Maya plants 1,209 in about 4 s.
