#!/usr/bin/env python3
"""MCP end-to-end smoke test: speaks JSON-RPC to the server over stdio like a real client."""
import atexit
import base64
import json
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
SERVER = os.path.join(HERE, "..", "mcp", "mimea_mcp.py")


# Folder name that stresses JSON escaping. Windows forbids '"' in names, but every Windows path already
# contains backslashes, which is exactly what broke the CLI's JSON there.
ODD_DIR = "odd dir" if os.name == "nt" else 'odd "quote" \\ dir'


def main():
    out = tempfile.mkdtemp(prefix="mimea_mcp_")
    atexit.register(shutil.rmtree, out, ignore_errors=True)
    reqs = [
        {"jsonrpc": "2.0", "id": 1, "method": "initialize", "params": {"protocolVersion": "2025-06-18", "capabilities": {}, "clientInfo": {"name": "test", "version": "0"}}},
        {"jsonrpc": "2.0", "method": "notifications/initialized"},
        {"jsonrpc": "2.0", "id": 2, "method": "tools/list"},
        {"jsonrpc": "2.0", "id": 3, "method": "tools/call", "params": {"name": "list_presets", "arguments": {}}},
        {"jsonrpc": "2.0", "id": 4, "method": "tools/call", "params": {"name": "generate_plant", "arguments": {
            "preset": "oak", "seed": 42, "lods": 3, "formats": ["glb", "usda"], "out_dir": out,
            "overrides": {"height": 9, "level1.branches": 6}}}},
        {"jsonrpc": "2.0", "id": 5, "method": "tools/call", "params": {"name": "generate_plant", "arguments": {"preset": "nope"}}},
        {"jsonrpc": "2.0", "id": 6, "method": "bogus"},
        {"jsonrpc": "2.0", "id": 7, "method": "tools/call", "params": {"name": "list_presets", "arguments": {"filter": "baobab"}}},
        {"jsonrpc": "2.0", "id": 8, "method": "tools/call", "params": {"name": "generate_plant", "arguments": {
            "preset": "catalog/english_oak_seedling", "lods": 2, "formats": ["glb"], "out_dir": out}}},
        {"jsonrpc": "2.0", "id": 9, "method": "tools/call", "params": {"name": "verify_plant", "arguments": {
            "preset": "oak", "out_dir": os.path.join(out, "verify")}}},
        {"jsonrpc": "2.0", "id": 10, "method": "tools/call", "params": {"name": "verify_plant", "arguments": {
            "preset": "oak", "out_dir": os.path.join(out, "verify"), "max_tris": 10}}},
        {"jsonrpc": "2.0", "id": 11, "method": "tools/call", "params": {"name": "render_plant", "arguments": {
            "preset": "oak", "view": "iso", "lod": "all", "size": 128}}},
        {"jsonrpc": "2.0", "id": 12, "method": "tools/call", "params": {"name": "inspect_asset", "arguments": {
            "path": os.path.join(out, "oak.glb")}}},
        {"jsonrpc": "2.0", "id": 13, "method": "tools/call", "params": {"name": "generate_plant", "arguments": {
            "preset": "palm", "lods": 2, "out_dir": os.path.join(out, ODD_DIR)}}},
        {"jsonrpc": "2.0", "id": 14, "method": "tools/call", "params": {"name": "list_presets", "arguments": {"filter": "sugar_kelp"}}},
        {"jsonrpc": "2.0", "id": 15, "method": "tools/call", "params": {"name": "get_preset", "arguments": {"preset": os.path.abspath(__file__)}}},
        {"jsonrpc": "2.0", "id": 16, "method": "initialize", "params": None},
        {"jsonrpc": "2.0", "id": 17, "method": "tools/call", "params": {"name": "generate_plant", "arguments": {
            "preset": "sugar_kelp", "lods": 1, "out_dir": out, "overrides": {"bark_color2": "0.1 0.2 0.1", "leaf_glow": 2}}}},
        [],  # not a request object: an error reply, and the server keeps running
        {"jsonrpc": "2.0", "id": 18, "method": "ping"},
    ]
    p = subprocess.run([sys.executable, "-I", SERVER], input="\n".join(json.dumps(r) for r in reqs) + "\n",
                       capture_output=True, text=True, timeout=120, env=dict(os.environ, **({"MIMEA_BIN": sys.argv[1]} if len(sys.argv) > 1 else {})))
    replies = {r["id"]: r for r in map(json.loads, p.stdout.splitlines())}
    assert set(replies) == set(range(1, 19)) | {None}, replies.keys()  # the notification got no reply
    assert replies[1]["result"]["serverInfo"]["name"] == "mimea"
    assert {t["name"] for t in replies[2]["result"]["tools"]} == {"list_presets", "get_preset", "generate_plant",
                                                                 "verify_plant", "render_plant", "inspect_asset"}
    with open(os.path.join(HERE, "..", "VERSION"), encoding="utf-8") as fh:
        assert replies[1]["result"]["serverInfo"]["version"] == fh.read().strip()
    assert "oak:" in replies[3]["result"]["content"][0]["text"]
    r4 = replies[4]["result"]
    assert not r4["isError"], r4
    report = json.loads(r4["content"][0]["text"])
    assert report["seed"] == 42 and len(report["lods"]) == 3, report
    assert all(os.path.isfile(f) for f in report["files"]), report["files"]
    assert replies[5]["result"]["isError"]
    assert replies[6]["error"]["code"] == -32601
    assert "catalog/african_continental_baobab" in replies[7]["result"]["content"][0]["text"]
    assert not replies[8]["result"]["isError"], replies[8]
    # Harness: verify passes on the shipped preset and fails (without a tool error) on an impossible budget.
    v_ok, v_bad = replies[9]["result"], replies[10]["result"]
    assert not v_ok["isError"] and v_ok["content"][0]["text"].startswith("pass: true"), v_ok
    assert not v_bad["isError"] and v_bad["content"][0]["text"].startswith("pass: false"), v_bad
    bad = json.loads(v_bad["content"][0]["text"].split("\n", 1)[1])
    assert [c["name"] for c in bad["checks"] if not c["ok"]] == ["lod0_triangles"], bad
    # Eyes: a real PNG image comes back.
    img = replies[11]["result"]["content"][0]
    assert img["type"] == "image" and img["mimeType"] == "image/png", img.keys()
    png = base64.b64decode(img["data"])
    assert png[:8] == b"\x89PNG\r\n\x1a\n" and len(png) > 1000, len(png)
    # Inspect: triangle counts read back from the glb match what generate_plant reported.
    info = json.loads(replies[12]["result"]["content"][0]["text"])
    assert [m["triangles"] for m in info["meshes"]] == [l["triangles"] for l in report["lods"]], (info["meshes"], report["lods"])
    if os.path.isdir(os.path.join(HERE, "..", "datasets", "textures")):  # datasets fetched (local runs)
        assert info["all_textures_resolve"], info["images"]
    else:  # CI has no datasets: textures generated next to the model exist (bark falls back to generated bark),
        # and every texture that points into datasets/ must be reported missing, not silently skipped.
        own = [i for i in info["images"] if "/" not in i["uri"]]
        refs = [i for i in info["images"] if "/" in i["uri"]]
        assert own and all(i["exists"] for i in own), info["images"]
        assert refs and not info["all_textures_resolve"] and not any(i["exists"] for i in refs), info["images"]
    # CLI JSON stays valid when paths contain quotes / backslashes (Windows paths always have backslashes).
    assert not replies[13]["result"]["isError"], replies[13]
    assert "marine/sugar_kelp" in replies[14]["result"]["content"][0]["text"]
    assert replies[15]["result"]["isError"]  # only .species / .mimea files are readable
    assert replies[None]["error"]["code"] == -32600 and replies[18]["result"] == {}
    assert not replies[17]["result"]["isError"], replies[17]
    print("mcp ok:", report["lods"][0]["triangles"], "tris LOD0")


if __name__ == "__main__":
    main()
