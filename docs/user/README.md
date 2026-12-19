# Mimea user guide

Mimea makes 3D plants: trees, palms, grasses, houseplants, seagrass and seaweed. You pick a plant (a *preset*),
change it if you like, and export it with ready-made levels of detail (LODs) for Blender, Unity, Unreal or Maya.
Plants move in wind and water in every one of those tools.

![Mimea Studio with an oak](images/studio-tour.jpg)

## Reading path

**Day 1: first plant (about 30 minutes)**
1. [Getting started](getting-started.md): install, get the textures, open a plant, export it.
2. [Studio tour](studio-tour.md): what every panel and button does.

**Day 2: make plants your own**
3. [Make a plant](make-a-plant.md): taller, wider, autumn colours, dead trees, your own projects.
4. [LODs and export](lods-and-export.md): what each LOD is, which file format to choose, checking a plant.

**Day 3: bring plants to life**
5. [Wind and water](wind-and-water.md): breeze to storm, calm lagoon to tidal channel.
6. [Meadows](meadows.md): hundreds of plants placed for you.
   - [Mimea in Jenga Dunia worlds](jenga-dunia.md): plants on real terrain, each with the wind and water of its spot.

**Your tool**
7. [Blender](blender.md) · [Unity](unity.md) · [Unreal](unreal.md) · [Maya](maya.md)

**Going further**
8. [Command line and AI agents](cli-and-agents.md): automate everything.
9. [Textures and bark](textures-and-bark.md): datasets, and bark made from your own photos.
10. [Mastering Mimea](mastering.md): new species from research, budgets, wind tuning, contributing.

## Words used in this guide

| Word | Meaning |
|---|---|
| Preset | A small text file (`.species`) that describes one plant: height, branches, leaves, textures. |
| Project | A `.mimea` file: a plant plus your export settings. |
| LOD | Level of detail. LOD0 is the full plant; LOD1 and LOD2 are lighter; LOD3 is a flat picture (billboard) for far away. |
| Dataset | The folder of textures (bark photos, leaf images) that plants use. A separate download. |
| Beaufort force | The wind scale from 0 (calm) to 12 (hurricane) that Mimea uses for wind. |
| Sea state | Waves, depth and current for sea plants (for example "Reef flat"). |

The pictures in this guide come from `scripts/make_docs_images.py`; run it again after changes to the app.
