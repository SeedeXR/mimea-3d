#!/usr/bin/env python3
"""MCP end-to-end smoke test: speaks JSON-RPC to the server over stdio like a real client."""
import json
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
SERVER = os.path.join(HERE, "..", "mcp", "mimea_mcp.py")


def main():
    out = tempfile.mkdtemp(prefix="mimea_mcp_")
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
    ]
    p = subprocess.run([sys.executable, "-I", SERVER], input="\n".join(json.dumps(r) for r in reqs) + "\n",
                       capture_output=True, text=True, timeout=120, env=dict(os.environ, **({"MIMEA_BIN": sys.argv[1]} if len(sys.argv) > 1 else {})))
    replies = {r["id"]: r for r in map(json.loads, p.stdout.splitlines())}
    assert set(replies) == {1, 2, 3, 4, 5, 6, 7, 8}, replies.keys()  # the notification got no reply
    assert replies[1]["result"]["serverInfo"]["name"] == "mimea"
    assert {t["name"] for t in replies[2]["result"]["tools"]} == {"list_presets", "get_preset", "generate_plant"}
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
    print("mcp ok:", report["lods"][0]["triangles"], "tris LOD0")


if __name__ == "__main__":
    main()
