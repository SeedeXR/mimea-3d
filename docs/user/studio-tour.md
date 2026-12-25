# Studio tour

Mimea Studio is one window with panels. Every number below matches a marker in the picture.

![Mimea Studio with numbered panels](images/studio-tour.jpg)

| # | Part | What it does |
|---|---|---|
| 1 | Library | All presets by category. Search box, **All / Core / Catalog** filters, list or thumbnail view. |
| 2 | Viewport | The plant in 3D, with a grid like Blender's. |
| 3 | Properties | Every setting of the plant, in groups. Changes show at once. |
| 4 | Export | Formats, number of LODs, output folder, the Export button. |
| 5 | Inspect / Console | Inspect: per-LOD triangles, sizes and budget checks. Console: the log. |
| 6 | Weather card | Wind force for land plants, or the sea state for sea plants (while the wind preview is on). |
| 7 | Stats card | Triangles and vertices of the shown LOD, generation time, plant height. |
| 8 | LOD and view buttons | LOD 0-3, auto LOD, compare LODs, wireframe, wind, grid, frame. |
| 9 | Status bar | Ready/working, timing, triangle and vertex count, textures found, FPS, version. |
| 10 | Menus | File, Edit, View, Help. |
| 11 | Toolbar | New, save, undo/redo, seed, regenerate, export, and view toggles. |

## 1. Library

![Library panel](images/studio-library.jpg) ![Library as thumbnails](images/studio-library-grid.jpg)

- Click a plant to open it. Categories open and close with a click.
- **Core** shows Mimea's own presets (including Houseplants and **Marine**); **Catalog** shows the equivalents of
  the PlantFactory Plant Catalog (local use, see [textures and bark](textures-and-bark.md)).
- The grid button switches to thumbnails. Thumbnails are drawn in the background and kept for next time.

## 2. Viewport

![Viewport](images/studio-viewport.jpg)

Orbit, pan and zoom with the mouse (see [getting started](getting-started.md#4-look-around)). The red line is the
X axis and the green line the ground axis that becomes Blender's Y. The grid spacing follows your zoom.

**Compare LODs (C)** shows all four LODs with their triangle counts and their share of LOD0:

![Compare LODs](images/studio-compare-lods.jpg)

## 3. Properties

![Properties panel](images/studio-properties.jpg)

Groups: **Plant** (name, seed, height, trunk), **Crown**, **Branching** (tabs: Trunk, Branch 1-3), **Leaves**,
**Leaf texture**, **Materials**, **Rosette** (leaves from the ground), **Flowers**, **Fruit**, **Forces**.

- Drag a slider or double-click it to type a value.
- The circular arrow on the right resets one value to the preset's value.
- Hover a name for an explanation. The full list is in `presets/README.md`.
- **Seed** changes the random shape but keeps the species: use **+** / **−** or **Ctrl+R** (⌘R) for a new seed.
- Undo and redo work for every change: **Ctrl+Z** and **Ctrl+Shift+Z** (⌘ on macOS).

## 4. Export

See [LODs and export](lods-and-export.md). The panel remembers the last folder and formats in your project.

## 5. Inspect and Console

![Console](images/studio-console.jpg)

- **Inspect** lists each LOD with triangles, vertices, share of LOD0, estimated size and the screen size where it
  switches, plus a list of checks (green when the plant is within its budgets).
- **Console** shows what Mimea is doing. Tick debug/info/warn/error to filter, type in the filter box, copy or clear.

## 6. Weather card

![Weather card: Force 6](images/studio-weather-wind.jpg)

With the wind preview on (**Space**), the card shows:
- **Land plants:** the Beaufort force slider with its meaning (Force 6: "Strong breeze: large branches in motion"),
  the direction the wind blows toward, and how gusty it is.
- **Sea plants:** a sea-state list (Calm lagoon, Reef flat, Exposed monsoon coast, Tidal channel) with the waves,
  depth, current and the water speed at the seabed.

More in [Wind and water](wind-and-water.md).

## 7. Menus and shortcuts

| Menu | Items |
|---|---|
| File | New preset, Open (Ctrl+O), Open recent, Save (Ctrl+S), Save as (Ctrl+Shift+S), Export (Ctrl+E), Rescan library, Preferences, Quit (Ctrl+Q) |
| Edit | Undo (Ctrl+Z), Redo (Ctrl+Shift+Z or Ctrl+Y), New seed (Ctrl+R), Regenerate (F5) |
| View | Show/hide each panel, Wireframe (W), Wind preview (Space), Grid (G), Bloom (B), Compare LODs (C), Frame plant (F), Reset layout |
| Help | Shortcuts (F1), Set up datasets, About Mimea |

On macOS, **Ctrl** in this table is the **⌘ Command** key.

**Preferences** (File ▸ Preferences): the datasets folder, the presets folder and the UI scale.
