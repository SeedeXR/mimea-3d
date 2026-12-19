#!/usr/bin/env python3
"""`mimea <preset> --portable`: the dataset textures the plant uses are copied into the output folder and every
glTF image reference resolves inside it. Usage: test_cli_portable.py <mimea binary>. Skips without datasets."""
import json, os, shutil, struct, subprocess, sys, tempfile, urllib.parse

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
if not os.path.isdir(os.path.join(ROOT, "datasets", "textures")):
    print("SKIP: no datasets/textures")
    sys.exit(0)
out = tempfile.mkdtemp(prefix="mimea_portable_")
try:
    subprocess.run([sys.argv[1], os.path.join(ROOT, "presets", "oak.species"), "-o", out, "-f", "glb", "--portable"],
                   check=True, capture_output=True)
    b = open(os.path.join(out, "oak.glb"), "rb").read()
    j = json.loads(b[20:20 + struct.unpack_from("<I", b, 12)[0]])
    uris = [urllib.parse.unquote(i["uri"]) for i in j["images"]]
    missing = [u for u in uris if not os.path.exists(os.path.join(out, u))]
    outside = [u for u in uris if u.startswith(("..", "/")) or ":" in u]
    print(f"portable: {len(uris)} images, {len(missing)} missing, {len(outside)} outside the folder")
    sys.exit(1 if missing or outside or not any(u.startswith("textures/") for u in uris) else 0)
finally:
    shutil.rmtree(out, ignore_errors=True)
