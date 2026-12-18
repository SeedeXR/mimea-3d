# Design System & UX Standards

Mimea has no GUI of its own. Its "interface" is the CLI, the MCP tools, the preset format and the host-app integrations. The same HCI rules apply to all of them.

## Users and their primary flows
1. **Technical artist in a DCC.**
   1. File > Import > Mimea Plant (Blender) or `mimea_maya.generate("oak")`.
   2. The plant appears with LOD0 visible.
   3. They tweak the preset and re-import.
2. **Pipeline TD.** Runs `mimea preset -o dir -f glb,fbx --json` from a batch script and parses the JSON report.
3. **Engine user.** Imports the FBX into Unity or Unreal. The LOD group is set up automatically, or via Tools > Mimea > Add LOD Group.
4. **AI agent.** MCP `list_presets` -> `get_preset` -> `generate_plant` (with overrides) -> reads the report.
5. **Researcher.** `fetch_datasets.py`, then calibrates preset heights from `traits/Tallo.csv`.

## Information architecture
- **Preset**: global section first, then `[level0]` trunk -> `[level3]` twigs. Each preset opens with a header comment giving the species, its data source and its calibration status.
- **Outputs**: `<out>/<name>.<ext>` plus `<name>_impostor.png`; OBJ adds `<name>_LOD<n>.obj` and `<name>.mtl`.
- **Node naming everywhere**: `<name>` root, then `<name>_LOD<n>` children, then materials `<name>_bark|leaf|impostor`. One convention means one mental model across all tools.

## Interaction principles (HCI heuristics applied)
- **Visible system status.** Every CLI run ends with a summary: time, peak memory, per-LOD vertex and triangle counts, the switch threshold, and the files written. The Blender operator reports LOD0 triangles and the time.
- **Error prevention.** Unknown preset keys and invalid values are rejected with the line number and the offending text, e.g. `line 1: unknown key or invalid value: hieght = 5`. Plant names are validated before any file is written.
- **Recognition over recall.** `mimea --help` lists every flag with its default; MCP tool schemas carry enums and ranges; `presets/README.md` documents each parameter with its unit.
- **Consistency.** The same defaults (LOD thresholds 50/25/10/2%) appear in every exporter and integration.
- **Minimal cognitive load.** One required argument (the preset), safe defaults (glb, 4 LODs, `out/`). Advanced control comes through the preset, not a wall of flags.
- **Reversibility.** Generation never modifies inputs; the Blender operator supports undo.
- **Clear progress.** The dataset fetcher prints one line per file with its size and licence, plus a retry notice and a final failure count.

## Feedback patterns and states
| State | CLI | MCP | Blender |
|---|---|---|---|
| Success | summary to stdout, exit 0 | `isError: false` + JSON report | INFO report |
| User error | `error: …` + usage, exit 2 | `isError: true` + message | ERROR report, operator cancelled |
| Runtime error | `error: …`, exit 1 | `isError: true` + stderr | ERROR report |
| FBX SDK missing | explicit message with the fix (`-DMIMEA_WITH_FBXSDK=ON -DFBXSDK_ROOT=…`) | same | n/a (uses glb) |
| Verify: all checks pass | `PASS` table (or `--json` with `"pass": true`), exit 0 | `verify_plant`: text starts `pass: true` + report, `isError: false` | n/a |
| Verify: a budget/check fails | `FAIL` table naming each failed check with its value and limit, exit 3 | `pass: false` + report, still `isError: false` (a failed check is a result, not a tool error) | n/a |
| Render ("eyes") | one line naming the view, LODs and PNG path, exit 0 | `render_plant`: image content (PNG) + text summary | n/a |

## Design tokens (visual defaults)
- Default bark colour is `0.30 0.22 0.16` and default leaf colour is `0.22 0.40 0.12` (linear). When a texture is assigned, the material colour becomes white so the texture is not tinted.
- Materials: roughness 0.9, metallic 0. Leaves are double-sided with alpha MASK.
- Impostor: 512 × 512 RGBA. Shading is 35% ambient plus 65% Lambert from light direction (0.35, 0.8, 0.5). Engines should disable shadow casting on it.

## Accessibility
- CLI output is plain text with no colour-only signalling, and it is screen-reader friendly. `--json` serves tooling.
- Messages name the file, line and value, so they need no visual context.
- Integrations follow their host app's accessibility; Mimea adds no custom widgets.

## Responsiveness and scale
Output scales by data, not UI: from 4 LODs down to 1, preset complexity bounded by validated caps, and the impostor resolution fixed at 512 (planned to become configurable, see `todo.md`).


## Mimea Studio (0.2)
**Principle:** Blender's panel model, made simpler. There is one viewport, everything else is docked around it, and no mode switching.

### Layout
- **Menu bar:** File, Edit, View, Help.
- **Toolbar:** new, save, undo, redo, seed, regenerate, export, wireframe, wind, grid, frame; the document title is centred.
- **Docked panels:**
  - Library (left).
  - Viewport (centre).
  - Properties above Export (right).
  - Inspect and Console as tabs (bottom).
- **Status bar:** generation state, triangles and vertices, FPS, version.
- **File menu:** New, Open... (Ctrl+O, native dialog), Open recent (last 10, missing files dropped, Clear), Save, Save as... (native dialog; `.species` added when missing), Export.
- **Library views:** list (small thumbnail per row) or grid (96 px cards). The category holding the open preset starts expanded.
- **Folder fields** (export output, Preferences datasets/presets) have a folder-picker button; exported files have Reveal buttons.
- **Reset:** View > Reset layout.

### Interaction rules
- **Live preview:** every property edit regenerates asynchronously (80 ms debounce; the latest edit wins), so the UI never blocks.
- **Undo:** one slider drag is one undo step (coalesced within 0.75 s).
- **Defaults are visible:** labels of default values are dimmed; changed values show a reset button.
- **Self-explaining controls:** every control has a tooltip (help, preset key, slider range). Texture fields are pickers over `datasets/textures` and warn when a file is missing. Invalid plant names are shown in red and never applied.
- **Viewport:**
  - Left drag orbits. Right or middle drag, or Shift + left drag, pans. The wheel zooms.
  - F frames the plant. 1-4 picks a LOD and 0 switches to auto LOD (by projected size, like an engine LOD group). W wireframe, G grid, Space wind.
  - C compares all LODs side by side with the same camera; each column is labelled with triangles and share of LOD0.
  - **Grid (G), Blender-style:** endless floor grid drawn per pixel in a shader (one quad, no vertex buffer). Spacing follows the camera distance in powers of 10 (0.1 m / 1 m / 10 m); the finer level fades out while zooming out, so lines never pop. Anti-aliased, fades with distance and at grazing angles. Axes coloured like Blender: X red `#ff3352`, the other ground axis green `#8bdc00` (Mimea Z = Blender Y after import). Drawn before the plant without depth writes.
- **Thumbnails:** rendered off the UI thread by the CPU rasterizer (LOD1, 96 px), cached as PNG keyed by preset text + version, uploaded at most 16 per frame.
- **Native dialogs:** OS dialogs block the event loop, so input state is cleared afterwards. Without them (init failure) Open points to the Library and Save As uses the in-app path dialog.
- **Destructive actions confirm:** opening another preset or quitting with unsaved changes asks Save / Discard / Cancel. Saves are atomic (write a temp file, then rename).
- **Errors:** never modal dead-ends. They show a toast, a line in the console and the status bar text. The last good model stays visible.

### Tokens (`studio/theme.*`)
- **Colours:**
  - background `#16181d`, panel `#1d2027`, frame `#262a33`, border `#2a2e37`;
  - text `#e6e8ee`, dim text `#969eac`;
  - accent (Mimea green) `#4ade80`, warning `#fbbf24`, error `#f87171`.
- **Shape:** one corner radius, `tok::kRadius` = **2.5 px maximum**, for windows, frames, popups, tabs, scrollbars, cards and overlays. It is not scaled with UI scale. Padding 10/8.
- **Components (`studio/widgets.*`):** ImGui behaviour (IDs, keyboard nav, disabled state, IsItemEdited) with Mimea drawing and Lucide glyphs only:
  - Checkbox: square (font size x 1.07), unchecked = frame fill + 1 px strong border (lighter on hover); checked = accent fill + Lucide `check` in `kOnAccent`.
  - Section header (Properties groups): subtle bar, Lucide chevron right/down, accent group icon. Open state in window storage.
  - Tree header (Library categories): chevron + label, background only on hover; search forces open without changing the stored state.
  - Combo: Lucide `chevron-down` cell instead of ImGui's arrow block.
  - Slider: value bar (Blender-style fill from the left, 2 px accent handle) so numbers are never covered by a grab block.
  - Menu toggles: Lucide `check` in the menu's check column.
  - Seed stepper: Lucide `minus` / `plus` icon buttons.
- **Dock chrome:** no node window-menu triangle and no duplicate node close cross; tab close crosses appear on hover only.
- **Type and icons:** Inter 15 px; Lucide icons merged (fixed advance, so icons align); ProggyClean for the console.

### Accessibility
- Keyboard: every command has a menu item and a shortcut.
- Colour is never the only signal: icons and text accompany every state.
- UI scale is in Preferences, and the HiDPI scale comes from the OS.
