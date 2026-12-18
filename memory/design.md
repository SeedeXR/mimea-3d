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
