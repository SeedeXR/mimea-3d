#!/usr/bin/env python3
"""CLI edge cases that once lost data or lied about success. Usage: test_cli_safety.py <mimea binary>. No datasets needed."""
import json, os, shutil, struct, subprocess, sys, tempfile, zlib

EXE = os.path.abspath(sys.argv[1])
work = os.path.realpath(tempfile.mkdtemp(prefix="mimea_safety_"))


def run(*args):
    return subprocess.run([EXE, *args], cwd=work, capture_output=True, text=True, timeout=120)


def png(path):  # 1 x 1 grey
    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", 1, 1, 8, 2, 0, 0, 0)) +
                chunk(b"IDAT", zlib.compress(b"\0\x80\x80\x80")) + chunk(b"IEND", b""))


def preset(name, text):
    path = os.path.join(work, "proj", name + ".species")
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", encoding="utf-8") as f:
        f.write(f"name = {name}\nheight = 3\nbase_radius = 0.1\nlevels = 1\nleaves_per_stem = 8\n{text}\n")
    return path


def bark(folder, plant):
    with open(os.path.join(work, folder, plant + ".mimea.json"), encoding="utf-8") as f:
        return next(m["texture"] for m in json.load(f)["materials"] if m["name"].endswith("_bark"))


try:
    # A photo that exists wins over generated bark, also when the output folder is new and in scatter.
    png(os.path.join(work, "proj", "datasets", "textures", "bark.png"))
    photo = preset("photo", "bark_texture = textures/bark.png\nbark_gen = 1")
    for folder, cmd, plant in (("o1", [photo, "-t", "../proj/datasets/"], "photo"), ("o2", ["scatter", photo, "--variants", "1"], "photo_v0"),
                               ("o3", ["batch", photo, "-t", "../proj/datasets/"], "photo")):
        r = run(*cmd, "-o", folder)
        assert r.returncode == 0, r.stderr
        assert bark(folder, plant).endswith("datasets/textures/bark.png"), (folder, bark(folder, plant))

    # --portable never writes outside the output folder and never copies local-only content.
    png(os.path.join(work, "proj", "datasets", "proprietary", "bark.png"))
    png(os.path.join(work, "proj", "secret.png"))
    r = run(preset("escape", "bark_texture = ../secret.png"), "-o", "dest/exports", "--portable")
    assert r.returncode == 1 and "leaves the datasets folder" in r.stderr, r.stderr
    assert not os.path.exists(os.path.join(work, "dest", "secret.png"))
    run(preset("local", "bark_texture = textures/../Proprietary/bark.png"), "-o", "dest2", "--portable")
    assert not any("roprietary" in d for _, dirs, _ in os.walk(os.path.join(work, "dest2")) for d in dirs)

    # Two presets with one name: the second is reported, not written over the first.
    a, b = preset("twin", "seed = 1"), os.path.join(work, "proj", "twin2.species")
    shutil.copy(a, b)
    r = run("batch", a, b, "-o", "twins", "--json")
    assert r.returncode == 1 and json.loads(r.stdout)["failed"] == 1, r.stdout

    # Scatter: a small area still gets its tree; bad numbers are refused; odd paths stay valid JSON.
    r = run("scatter", preset("tree", "height = 12"), "--area", "1", "--density", "0.001", "--variants", "1", "-o", "odd dir" if os.name == "nt" else 'a"b', "--json")
    assert r.returncode == 0 and json.loads(r.stdout)["instances"] == 1, (r.stdout, r.stderr)
    for bad in ("nan", "abc", "-1"):
        assert run("scatter", a, "--density", bad).returncode == 2, bad

    # Things that are not presets, and plants that would exhaust the memory, are errors.
    open(os.path.join(work, "proj", "empty.species"), "w").close()
    for bad in (os.path.join(work, "proj"), os.path.join(work, "proj", "empty.species"),
                preset("huge", "leaf_arrangement = 2\nleaf_size = 0.000001"),
                preset("giant", "height = 1000000000")):
        r = run(bad, "-o", "bad")
        assert r.returncode == 1 and r.stderr.startswith("error:"), (bad, r.returncode, r.stderr)
    print("cli safety ok")
finally:
    shutil.rmtree(work, ignore_errors=True)
