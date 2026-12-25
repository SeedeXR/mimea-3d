# Command line and AI agents

Everything the Studio does, the `mimea` command does too: for scripts, build pipelines and AI agents.
Where is it? macOS app: `Mimea.app/Contents/Helpers/mimea`; Windows: `<install>\bin\mimea.exe`; Linux:
`/usr/bin/mimea`; source build: `build/mimea`. `mimea --help` lists everything.

## Make a plant

```sh
mimea presets/oak.species -o out -f glb,fbx,usda -t ../datasets/
```

| Option | Meaning |
|---|---|
| `-o out` | Output folder |
| `-f glb,usda,obj,fbx,fbx-ascii` | Formats (default glb) |
| `-l 4` | Number of LODs, 1-4 (the fourth is the billboard) |
| `-s 42` | Another seed: same species, different shape |
| `-n my_oak` | Another name for files and nodes |
| `-t ../datasets/` | Texture root: where the dataset is, seen from the output folder |
| `--json` | A machine-readable report (triangles per LOD, timings, files) |

It prints each LOD's size and the files it wrote:

```
oak (seed 7): generated in 104 ms, exported in 298 ms, peak RSS 60 MB
  LOD0     47407 verts     36977 tris  switch < 50% screen
  LOD1     20088 verts     13501 tris  switch < 25% screen
  LOD2      5024 verts      2867 tris  switch < 10% screen
  LOD3        12 verts         6 tris  switch < 2% screen
```

## Other commands

```sh
mimea verify presets/oak.species                    # budgets and checks; exit 3 if one fails (--json for a report)
mimea render presets/oak.species -o oak.png --lod all --view iso   # quick flat picture (front|side|top|iso)
mimea batch presets/marine -o out -f glb -j 8       # every preset in a folder, 8 at a time (-r: sub-folders too)
mimea scatter presets/marine/thalassia_hemprichii.species -o meadow --area 4   # a meadow (see Meadows)
```

`verify` options: `--max-tris N`, `--max-glb-mb X`, `--max-ms X`, `--max-rss-mb X`, `-f formats`, `-t root`.

The Studio has its own command line, handy for screenshots in scripts and CI:

```sh
Mimea --frames 60 --screenshot shot.png presets/birch.species --beaufort 6     # macOS: Mimea.app/Contents/MacOS/Mimea
```
More flags: `--sea N` (0-3), `--wind-dir DEG`, `--compare`, `--library-grid`, `--presets DIR`, `--datasets DIR`.

## AI agents (MCP)

Mimea includes an MCP server, so an AI assistant can make and check plants for you. With Claude Code:

```sh
claude mcp add mimea -- python3 /path/to/mimea/mcp/mimea_mcp.py
```

Tools the agent gets:

| Tool | What it does |
|---|---|
| `list_presets` | List plants, optionally filtered ("palm", "Succulents") |
| `get_preset` | The full text of a preset |
| `generate_plant` | Make and export a plant, with optional changes such as `{"height": 12, "level1.branches": 20}` |
| `verify_plant` | Make, export and check a plant against budgets |
| `render_plant` | A preview picture the agent can look at |
| `inspect_asset` | Look inside an exported .glb: LODs, triangles, materials, missing textures |

Things you can ask an agent:
- "Make a 20 m baobab with more branches and export it as FBX for Unreal."
- "Check every palm preset against a 60k-triangle budget and tell me which fail."
- "Render the acacia from the side and tell me whether the crown looks flat enough."

The server finds `mimea` by itself; set `MIMEA_BIN`, `MIMEA_OUT` (exports) or `MIMEA_DATASETS` to override.
