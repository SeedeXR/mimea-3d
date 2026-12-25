#!/usr/bin/env python3
"""Mimea MCP server (stdio, JSON-RPC 2.0, newline-delimited). Stdlib only; wraps the mimea CLI.

Register with an MCP client, e.g. Claude Code:
  claude mcp add mimea -- python3 /path/to/codebase/mcp/mimea_mcp.py
Env: MIMEA_BIN (the CLI), MIMEA_OUT (exports), MIMEA_DATASETS (textures). Defaults work both in the source
tree (build/mimea, out/, datasets/) and in installed packages (Mimea.app/Contents/Helpers/mimea,
<install>/bin/mimea.exe, /usr/bin/mimea; exports to ~/Documents/Mimea/out).
"""
import base64
import json
import os
import struct
import re
import shutil
import subprocess
import sys
import tempfile
import urllib.parse

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
PRESETS = os.path.join(ROOT, "presets")
_EXE_NAME = "mimea" + (".exe" if os.name == "nt" else "")
_SOURCE_TREE = os.path.isfile(os.path.join(ROOT, "CMakeLists.txt"))


def _find_cli():
    candidates = [os.environ.get("MIMEA_BIN"), os.path.join(ROOT, "build", _EXE_NAME),
                  os.path.join(ROOT, "..", "Helpers", _EXE_NAME),      # macOS: Mimea.app/Contents/Resources -> Helpers
                  os.path.join(ROOT, "bin", _EXE_NAME),                # Windows: <install>/bin/mimea.exe
                  os.path.join(ROOT, "..", "..", "bin", _EXE_NAME)]    # Linux: <prefix>/share/mimea -> <prefix>/bin
    for c in candidates:
        if c and os.path.isfile(c):
            return os.path.abspath(c)
    return shutil.which("mimea") or os.path.join(ROOT, "build", _EXE_NAME)


EXE = _find_cli()
DATASETS = os.environ.get("MIMEA_DATASETS") or os.path.join(ROOT, "datasets")
# Installed packages are read-only (app bundle, Program Files): export to the user's documents instead.
OUT = os.environ.get("MIMEA_OUT") or (os.path.join(ROOT, "out") if _SOURCE_TREE
                                     else os.path.join(os.path.expanduser("~"), "Documents", "Mimea", "out"))
try:
    with open(os.path.join(ROOT, "VERSION"), encoding="utf-8") as _fh:
        VERSION = _fh.read().strip()
except OSError:
    VERSION = "unknown"

def texture_root(out_dir):
    """datasets/ relative to out_dir, so exported files reference textures portably. realpath: macOS temp dirs
    are /var -> /private/var. Different drives on Windows have no relative path: fall back to absolute."""
    ds = os.path.realpath(DATASETS)
    try:
        return os.path.relpath(ds, os.path.realpath(out_dir)).replace("\\", "/") + "/"
    except ValueError:
        return ds.replace("\\", "/") + "/"

TOOLS = [
    {"name": "list_presets",
     "description": "List presets (core + catalog/, one per PlantFactory PlantCatalog entry) with a one-line description. Optional case-insensitive filter, e.g. 'palm' or 'Succulents'.",
     "inputSchema": {"type": "object", "properties": {"filter": {"type": "string"}}}},
    {"name": "get_preset",
     "description": "Return the full text of a species preset (key = value format, [levelN] sections).",
     "inputSchema": {"type": "object", "properties": {"preset": {"type": "string"}}, "required": ["preset"]}},
    {"name": "generate_plant",
     "description": ("Generate a plant from a preset and export it. Returns per-LOD vertex/triangle counts, "
                     "timings, peak memory and written files. overrides: {'height': 12, 'level1.branches': 20}."),
     "inputSchema": {"type": "object", "properties": {
         "preset": {"type": "string", "description": "preset name (see list_presets) or path to a .species file"},
         "seed": {"type": "integer", "minimum": 0},
         "lods": {"type": "integer", "minimum": 1, "maximum": 4, "default": 4},
         "formats": {"type": "array", "items": {"enum": ["glb", "usda", "obj", "fbx", "fbx-ascii"]}, "default": ["glb"]},
         "name": {"type": "string", "pattern": "^[A-Za-z0-9_-]{1,64}$"},
         "out_dir": {"type": "string"},
         "overrides": {"type": "object", "additionalProperties": {"type": ["number", "string"]}}},
         "required": ["preset"]}},
    {"name": "verify_plant",
     "description": ("Generate, export and verify a plant against budgets: per-LOD triangles (strictly decreasing), "
                     "LOD0 triangle budget, file sizes, generation time, memory, mesh validity, ground contact, "
                     "glb structure and texture resolution. Returns the JSON report; first line is 'pass: true|false'."),
     "inputSchema": {"type": "object", "properties": {
         "preset": {"type": "string"},
         "formats": {"type": "array", "items": {"enum": ["glb", "usda", "obj", "fbx"]}, "default": ["glb"]},
         "max_tris": {"type": "number", "minimum": 0, "default": 150000},
         "max_glb_mb": {"type": "number", "minimum": 0, "default": 16},
         "max_ms": {"type": "number", "minimum": 0, "default": 500},
         "out_dir": {"type": "string"}},
         "required": ["preset"]}},
    {"name": "render_plant",
     "description": ("Eyes: render a flat-shaded orthographic preview PNG of a plant (one LOD, or all LODs side by side) "
                     "and return it as an image. Use it to check silhouette, density and LOD continuity."),
     "inputSchema": {"type": "object", "properties": {
         "preset": {"type": "string"},
         "view": {"enum": ["front", "side", "top", "iso"], "default": "front"},
         "lod": {"type": ["integer", "string"], "description": "0..3 or 'all'", "default": 0},
         "size": {"type": "integer", "minimum": 16, "maximum": 2048, "default": 512}},
         "required": ["preset"]}},
    {"name": "inspect_asset",
     "description": ("Inspect an existing .glb: file size, per-mesh (LOD) triangle and vertex counts, materials, "
                     "images and whether each texture uri resolves on disk, and root extras (LOD screen sizes)."),
     "inputSchema": {"type": "object", "properties": {"path": {"type": "string"}}, "required": ["path"]}},
]


def preset_folders():
    """"" (core presets), then every sub-folder: catalog, marine, weber_penn."""
    return [""] + sorted(d.name for d in os.scandir(PRESETS) if d.is_dir())


def preset_path(p):
    if re.fullmatch(r"[A-Za-z0-9_-]+(/[A-Za-z0-9_-]+)?", p):  # "oak" or "catalog/english_oak_lone"
        p = os.path.join(PRESETS, p + ".species")
        if not os.path.isfile(p) and "/" not in p[len(PRESETS) + 1:]:
            alts = [os.path.join(PRESETS, d, os.path.basename(p)) for d in preset_folders()[1:]]
            p = next((alt for alt in alts if os.path.isfile(alt)), p)
    if not os.path.isfile(p):
        raise ValueError(f"preset not found: {p}")
    if not os.path.realpath(p).endswith((".species", ".mimea")):
        raise ValueError("a preset is a .species or .mimea file")
    return p


def with_overrides(text, overrides):
    """Global keys go before the first [section] (after the preset's own, so they win);
    'levelN.key' entries are appended under their section. Last value wins in the parser."""
    glob, levels = [], {}
    for k, v in overrides.items():
        if not re.fullmatch(r"(level[0-3]\.)?[a-z_][a-z_0-9]*", k) or "\n" in str(v):
            raise ValueError(f"bad override: {k}")
        if "." in k:
            sec, key = k.split(".")
            levels.setdefault(sec, []).append(f"{key} = {v}")
        else:
            glob.append(f"{k} = {v}")
    m = re.search(r"^\s*\[", text, re.M)
    cut = m.start() if m else len(text)
    text = text[:cut] + "\n".join(glob) + "\n" + text[cut:]
    for sec, lines in levels.items():
        text += f"\n[{sec}]\n" + "\n".join(lines) + "\n"
    return text


def call(name, a):
    if name == "list_presets":
        items = []
        for d in preset_folders():
            for f in sorted(os.listdir(os.path.join(PRESETS, d))):
                if f.endswith(".species"):
                    with open(os.path.join(PRESETS, d, f), encoding="utf-8") as fh:
                        first = fh.readline().lstrip("# ").strip()
                    items.append(f"{(d + '/') if d else ''}{f[:-8]}: {first}")
        q = (a.get("filter") or "").lower()
        return "\n".join(i for i in items if q in i.lower())
    if name == "get_preset":
        with open(preset_path(a["preset"]), encoding="utf-8") as fh:
            return fh.read()
    if name == "generate_plant":
        need_exe()
        src = preset_path(a["preset"])
        out = os.path.abspath(a.get("out_dir") or OUT)
        os.makedirs(out, exist_ok=True)
        tmp = None
        if a.get("overrides"):
            with open(src, encoding="utf-8") as fh:
                text = with_overrides(fh.read(), a["overrides"])
            tmp = tempfile.NamedTemporaryFile("w", suffix=".species", delete=False, encoding="utf-8")
            tmp.write(text)
            tmp.close()
            src = tmp.name
        cmd = [EXE, src, "-o", out, "-f", ",".join(a.get("formats") or ["glb"]), "-l", str(a.get("lods", 4)),
               "-t", texture_root(out), "--json"]
        if "seed" in a:
            cmd += ["-s", str(int(a["seed"]))]
        if a.get("name"):
            cmd += ["-n", a["name"]]
        try:
            r = subprocess.run(cmd, capture_output=True, text=True, timeout=300)
        finally:
            if tmp:
                os.unlink(tmp.name)
        if r.returncode:
            raise RuntimeError(r.stderr.strip())
        return json.dumps(json.loads(r.stdout), indent=1)
    if name == "verify_plant":
        need_exe()
        src = preset_path(a["preset"])
        out = os.path.abspath(a.get("out_dir") or os.path.join(OUT, "verify"))
        cmd = [EXE, "verify", src, "-o", out, "-f", ",".join(a.get("formats") or ["glb"]), "--json"]
        for key, flag in (("max_tris", "--max-tris"), ("max_glb_mb", "--max-glb-mb"), ("max_ms", "--max-ms")):
            if key in a:
                cmd += [flag, str(float(a[key]))]
        r = subprocess.run(cmd, capture_output=True, text=True, timeout=300)
        if r.returncode not in (0, 3):  # 3 = a check failed: still a valid report
            raise RuntimeError(r.stderr.strip() or f"verify exited {r.returncode}")
        report = json.loads(r.stdout)
        return f"pass: {str(report['pass']).lower()}\n" + json.dumps(report, indent=1)
    if name == "render_plant":
        need_exe()
        src = preset_path(a["preset"])
        lod = str(a.get("lod", 0))
        with tempfile.TemporaryDirectory() as d:
            png = os.path.join(d, "view.png")
            cmd = [EXE, "render", src, "-o", png, "--view", a.get("view", "front"), "--lod", lod, "--size", str(int(a.get("size", 512)))]
            r = subprocess.run(cmd, capture_output=True, text=True, timeout=300)
            if r.returncode:
                raise RuntimeError(r.stderr.strip())
            with open(png, "rb") as fh:
                data = fh.read()
        return [{"type": "image", "data": base64.b64encode(data).decode("ascii"), "mimeType": "image/png"},
                {"type": "text", "text": r.stdout.strip() + f" ({len(data)} bytes PNG)"}]
    if name == "inspect_asset":
        return json.dumps(inspect_glb(a["path"]), indent=1)
    raise ValueError(f"unknown tool: {name}")


def need_exe():
    if not os.path.isfile(EXE):
        raise RuntimeError(f"mimea binary not found at {EXE}; build it (cmake --build build) or set MIMEA_BIN")


def inspect_glb(path):
    """Read a .glb header + JSON chunk (stdlib only) and summarise it."""
    path = os.path.abspath(path)
    with open(path, "rb") as fh:
        data = fh.read()
    magic, version, length = struct.unpack_from("<III", data, 0)
    if magic != 0x46546C67 or version != 2:
        raise ValueError("not a glTF 2.0 binary (.glb)")
    if length != len(data):
        raise ValueError(f"length field {length} != file size {len(data)}")
    json_len, json_type = struct.unpack_from("<II", data, 12)
    if json_type != 0x4E4F534A:
        raise ValueError("first chunk is not JSON")
    g = json.loads(data[20:20 + json_len])
    acc = g.get("accessors", [])
    meshes = []
    for m in g.get("meshes", []):
        tris = sum(acc[p["indices"]]["count"] // 3 for p in m["primitives"] if "indices" in p)
        verts = sum(acc[p["attributes"]["POSITION"]]["count"] for p in m["primitives"])
        attrs = sorted({k for p in m["primitives"] for k in p["attributes"]})
        meshes.append({"name": m.get("name"), "triangles": tris, "vertices": verts, "primitives": len(m["primitives"]), "attributes": attrs})
    base = os.path.dirname(path)
    # URIs are percent-encoded (spaces, and ':' of Windows absolute paths): decode before looking on disk.
    images = [{"uri": im.get("uri"), "exists": bool(im.get("uri")) and os.path.isfile(os.path.join(base, urllib.parse.unquote(im["uri"])))}
              for im in g.get("images", [])]
    root = next((n for n in g.get("nodes", []) if "children" in n), {})
    return {"path": path, "bytes": len(data), "generator": g.get("asset", {}).get("generator"),
            "meshes": meshes, "materials": [mt.get("name") for mt in g.get("materials", [])],
            "images": images, "all_textures_resolve": all(i["exists"] for i in images), "extras": root.get("extras", {})}


def handle(msg):
    if not isinstance(msg, dict):
        return {"jsonrpc": "2.0", "id": None, "error": {"code": -32600, "message": "invalid request: expected an object"}}
    method, mid = msg.get("method"), msg.get("id")
    if mid is None:  # notification (e.g. notifications/initialized): no reply
        return None
    if method == "initialize":
        result = {"protocolVersion": (msg.get("params") or {}).get("protocolVersion", "2025-06-18"),
                  "capabilities": {"tools": {}}, "serverInfo": {"name": "mimea", "version": VERSION}}
    elif method == "ping":
        result = {}
    elif method == "tools/list":
        result = {"tools": TOOLS}
    elif method == "tools/call":
        p = msg.get("params") or {}
        try:
            out = call(p.get("name"), p.get("arguments") or {})
            content = out if isinstance(out, list) else [{"type": "text", "text": out}]
            result = {"content": content, "isError": False}
        except Exception as e:  # tool errors are results, not protocol errors
            result = {"content": [{"type": "text", "text": f"error: {e}"}], "isError": True}
    else:
        return {"jsonrpc": "2.0", "id": mid, "error": {"code": -32601, "message": f"method not found: {method}"}}
    return {"jsonrpc": "2.0", "id": mid, "result": result}


def main():
    for line in sys.stdin:
        if not line.strip():
            continue
        try:
            reply = handle(json.loads(line))
        except json.JSONDecodeError as e:
            reply = {"jsonrpc": "2.0", "id": None, "error": {"code": -32700, "message": str(e)}}
        except Exception as e:  # one bad message must not stop the server
            reply = {"jsonrpc": "2.0", "id": None, "error": {"code": -32603, "message": f"internal error: {e}"}}
        if reply is not None:
            sys.stdout.write(json.dumps(reply) + "\n")
            sys.stdout.flush()


if __name__ == "__main__":
    main()
