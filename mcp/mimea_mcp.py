#!/usr/bin/env python3
"""Mimea MCP server (stdio, JSON-RPC 2.0, newline-delimited). Stdlib only; wraps the mimea CLI.

Register with an MCP client, e.g. Claude Code:
  claude mcp add mimea -- python3 /path/to/codebase/mcp/mimea_mcp.py
Env: MIMEA_BIN (default build/mimea[.exe]), MIMEA_OUT (default out/).
"""
import json
import os
import re
import subprocess
import sys
import tempfile

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
PRESETS = os.path.join(ROOT, "presets")
EXE = os.environ.get("MIMEA_BIN") or os.path.join(ROOT, "build", "mimea" + (".exe" if os.name == "nt" else ""))
OUT = os.environ.get("MIMEA_OUT") or os.path.join(ROOT, "out")
VERSION = "0.1.0"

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
]


def preset_path(p):
    if re.fullmatch(r"[A-Za-z0-9_-]+(/[A-Za-z0-9_-]+)?", p):  # "oak" or "catalog/english_oak_lone"
        p = os.path.join(PRESETS, p + ".species")
        if not os.path.isfile(p) and "/" not in p[len(PRESETS) + 1:]:
            alt = os.path.join(PRESETS, "catalog", os.path.basename(p))
            p = alt if os.path.isfile(alt) else p
    if not os.path.isfile(p):
        raise ValueError(f"preset not found: {p}")
    return p


def with_overrides(text, overrides):
    """Global keys go before the first [section] (after the preset's own, so they win);
    'levelN.key' entries are appended under their section. Last value wins in the parser."""
    glob, levels = [], {}
    for k, v in overrides.items():
        if not re.fullmatch(r"(level[0-3]\.)?[a-z_]+", k) or "\n" in str(v):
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
        for d in ("", "catalog"):  # core presets, then one per PlantCatalog entry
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
        if not os.path.isfile(EXE):
            raise RuntimeError(f"mimea binary not found at {EXE}; build it (cmake --build build) or set MIMEA_BIN")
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
               "-t", os.path.relpath(os.path.join(ROOT, "datasets"), out) + "/", "--json"]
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
    raise ValueError(f"unknown tool: {name}")


def handle(msg):
    method, mid = msg.get("method"), msg.get("id")
    if mid is None:  # notification (e.g. notifications/initialized): no reply
        return None
    if method == "initialize":
        result = {"protocolVersion": msg.get("params", {}).get("protocolVersion", "2025-06-18"),
                  "capabilities": {"tools": {}}, "serverInfo": {"name": "mimea", "version": VERSION}}
    elif method == "ping":
        result = {}
    elif method == "tools/list":
        result = {"tools": TOOLS}
    elif method == "tools/call":
        p = msg.get("params", {})
        try:
            result = {"content": [{"type": "text", "text": call(p.get("name"), p.get("arguments") or {})}], "isError": False}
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
        if reply is not None:
            sys.stdout.write(json.dumps(reply) + "\n")
            sys.stdout.flush()


if __name__ == "__main__":
    main()
