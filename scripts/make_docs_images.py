#!/usr/bin/env python3
"""Regenerate the pictures in docs/user/images/ (the user guide).

    python3 -I scripts/make_docs_images.py [--only NAME ...] [--captures DIR]

Needs a built tree (build/mimea, build/studio Mimea Studio), the datasets (datasets/textures), Blender and
ImageMagick (`magick`). Studio pictures come from the app's own screenshot mode (--frames N --screenshot),
plant pictures from Blender (scripts/render_preview.py), flat previews from `mimea render`. Unity and Unreal
pictures are copied from the engine tests' --capture folders (run_unity_test.py / run_unreal_test.py
--capture DIR); pass --captures with a folder holding unity/ and unreal/ sub-folders, or skip them.
"""
import argparse
import os
import platform
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
OUT = os.path.join(ROOT, "docs", "user", "images")
MIMEA = os.path.join(ROOT, "build", "mimea")
STUDIO = {"Darwin": os.path.join(ROOT, "build", "studio", "Mimea.app", "Contents", "MacOS", "Mimea")}.get(
    platform.system(), os.path.join(ROOT, "build", "studio", "mimea-studio"))
BLENDER = shutil.which("blender") or "/Applications/Blender.app/Contents/MacOS/Blender"
TMP = tempfile.mkdtemp(prefix="mimea_docs_")
VIEWPORT = "1740x1000+500+170"  # viewport area of a 3024x1720 (Retina) Studio window


def run(*cmd, **kw):
    subprocess.run([str(c) for c in cmd], check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, **kw)


def magick(*args):
    run("magick", *args)


def studio(name, preset, *flags):
    """Full Studio window as PNG (temporary)."""
    png = os.path.join(TMP, name + "_full.png")
    run(STUDIO, os.path.join(ROOT, "presets", preset + ".species"), "--frames", "60", *flags, "--screenshot", png)
    # Privacy: the Console's log lines show absolute paths (home folder): blur them in every picture.
    magick(png, "(", "+clone", "-crop", "1740x190+496+1300", "-blur", "0x9", ")", "-geometry", "+496+1300",
           "-composite", png)
    return png


def jpg(src, name, *ops):
    """Save a compact JPEG in docs/user/images."""
    magick(src, *ops, "-strip", "-quality", "82", os.path.join(OUT, name + ".jpg"))


def export(preset, folder, *extra):
    """glb with texture paths relative to `folder` (as Blender needs them)."""
    os.makedirs(folder, exist_ok=True)
    root = os.path.relpath(os.path.join(ROOT, "datasets"), folder) + "/"
    run(MIMEA, preset if preset.endswith(".species") else os.path.join(ROOT, "presets", preset + ".species"),
        "-o", folder, "-f", "glb", "-t", root, *extra)


def blender(png, glbs, *flags):
    run(BLENDER, "-b", "-P", os.path.join(ROOT, "scripts", "render_preview.py"), "--", png, *glbs, *flags)


def trimmed(png, name, height=420):
    jpg(png, name, "-fuzz", "3%", "-trim", "+repage", "-bordercolor", "#bcbcbc", "-border", "24", "-resize", f"x{height}")


def variant(preset, name, edits):
    """A copy of a preset with top-level keys replaced or added (e.g. {"height": "20"})."""
    lines = open(os.path.join(ROOT, "presets", preset + ".species")).read().splitlines()
    first_level = next((i for i, l in enumerate(lines) if l.startswith("[")), len(lines))
    seen = set()
    for i in range(first_level):
        k = lines[i].split("=")[0].strip()
        if k in edits:
            lines[i] = f"{k} = {edits[k]}"
            seen.add(k)
    lines[first_level:first_level] = [f"{k} = {v}" for k, v in edits.items() if k not in seen]
    lines = [f"name = {name}" if l.startswith("name =") else l for l in lines]
    path = os.path.join(TMP, name + ".species")
    open(path, "w").write("\n".join(lines) + "\n")
    return path


# --------------------------------------------------------------------------------------------- pictures
def tour():
    full = studio("tour", "oak")
    half = os.path.join(TMP, "tour_half.png")
    magick(full, "-resize", "1512x860", half)
    # Numbered markers on the panels (coordinates on the 1512x860 window).
    marks = [(1, 120, 92, "Library"), (2, 560, 92, "Viewport"), (3, 1300, 92, "Properties"),
             (4, 1300, 625, "Export"), (5, 500, 607, "Inspect / Console"), (6, 625, 470, "Weather card"),
             (7, 512, 128, "Stats"), (8, 790, 118, "LOD + view buttons"), (9, 560, 846, "Status bar"),
             (10, 262, 14, "Menus"), (11, 440, 42, "Toolbar")]
    draw = []
    for n, x, y, _ in marks:
        draw += ["-fill", "#f2b134", "-stroke", "#1b1b1b", "-strokewidth", "2", "-draw", f"circle {x},{y} {x + 13},{y}",
                 "-stroke", "none", "-fill", "#1b1b1b", "-pointsize", "16", "-annotate", f"+{x - (9 if n > 9 else 5)}+{y + 6}", str(n)]
    magick(half, "-font", "Helvetica-Bold", *draw, "-strip", "-quality", "82", os.path.join(OUT, "studio-tour.jpg"))
    # Close-ups of the panels.
    magick(full, "-crop", "490x1560+0+130", "+repage", "-resize", "x700", "-quality", "82", os.path.join(OUT, "studio-library.jpg"))
    magick(full, "-crop", "780x1080+2240+130", "+repage", "-resize", "x700", "-quality", "82", os.path.join(OUT, "studio-properties.jpg"))
    magick(full, "-crop", "780x480+2240+1210", "+repage", "-resize", "x330", "-quality", "82", os.path.join(OUT, "studio-export.jpg"))
    magick(full, "-crop", "1740x480+496+1190", "+repage", "-resize", "x300", "-quality", "82", os.path.join(OUT, "studio-console.jpg"))
    jpg(full, "studio-viewport", "-crop", VIEWPORT, "+repage", "-resize", "1000x")


def library_grid():
    jpg(studio("grid", "oak", "--library-grid"), "studio-library-grid", "-crop", "490x1560+0+130", "+repage", "-resize", "x700")


def compare_lods():
    jpg(studio("compare", "oak", "--compare"), "studio-compare-lods", "-crop", VIEWPORT, "+repage", "-resize", "1000x")


def weather_cards():
    jpg(studio("wind", "birch", "--beaufort", "6"), "studio-weather-wind", "-crop", VIEWPORT, "+repage", "-resize", "1000x")
    for sea, label in ((0, "calm"), (1, "reef"), (3, "channel")):
        jpg(studio(f"sea{sea}", "marine/zostera_marina", "--sea", str(sea)), f"studio-sea-{label}", "-crop", VIEWPORT,
            "+repage", "-resize", "640x")


def first_plant():
    jpg(studio("first", "baobab"), "studio-first-plant", "-resize", "1400x")


def flat_preview():
    png = os.path.join(TMP, "oak_lods.png")
    run(MIMEA, "render", os.path.join(ROOT, "presets", "oak.species"), "-o", png, "--lod", "all", "--view", "front", "--size", "320")
    magick(png, "-strip", os.path.join(OUT, "cli-render-lods.png"))


def lods_blender():
    d = os.path.join(TMP, "lods")
    export("oak", d)
    png = os.path.join(TMP, "oak_lods_blender.png")
    blender(png, [os.path.join(d, "oak.glb")], "--lods")
    trimmed(png, "lods-blender", 380)


def make_a_plant():
    """Variants side by side in one scene, so their real sizes compare."""
    d = os.path.join(TMP, "make")
    os.makedirs(d, exist_ok=True)
    cases = [("oak", None), ("oak_tall", {"height": "20"}), ("oak_wide", {"height": "11", "crown_shape": "5"}),
             ("oak_autumn", {"season": "0.7"})]
    for name, edits in cases:
        export("oak" if edits is None else variant("oak", name, edits), d)
    glb = lambda n: os.path.join(d, n + ".glb")  # noqa: E731
    for picture, names in (("make-oak-sizes", ("oak", "oak_tall", "oak_wide")), ("make-oak-season", ("oak", "oak_autumn"))):
        png = os.path.join(TMP, picture + ".png")
        blender(png, [glb(n) for n in names])
        trimmed(png, picture, 380)
    for preset in ("mpingo", "mpingo_snag"):  # a living tree and its dead snag (bark from photos)
        export(preset, d)
    png = os.path.join(TMP, "mpingo.png")
    blender(png, [glb("mpingo"), glb("mpingo_snag")])
    trimmed(png, "make-mpingo-and-snag", 380)


def wind():
    d = os.path.join(TMP, "wind")
    for p in ("bamboo", "birch", "grass"):
        export(p, d)
    for b in (0, 6, 10):
        for p, h in (("bamboo", 380), ("birch", 380), ("grass", 260)):
            if b == 6 and p != "bamboo":  # the guide shows Force 6 for bamboo only
                continue
            png = os.path.join(TMP, f"{p}{b}.png")
            blender(png, [os.path.join(d, p + ".glb")], "--wind", str(b))
            trimmed(png, f"wind-{p}-bft{b}", h)


def halimeda():
    d = os.path.join(TMP, "hal")
    export("marine/halimeda_opuntia", d)
    png = os.path.join(TMP, "hal.png")
    blender(png, [os.path.join(d, "halimeda_opuntia.glb")])
    trimmed(png, "halimeda", 300)


MEADOW_SCRIPT = r'''
import bpy, sys, os, math
sys.path.insert(0, os.path.join(sys.argv[-3], "integrations", "blender"))
import mimea_blender as mb
bpy.ops.wm.read_factory_settings(use_empty=True)
mb.import_meadow(sys.argv[-2], sea="Reef flat")
sc = bpy.context.scene
sc.frame_set(48)
cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam")); sc.collection.objects.link(cam)
cam.location = (0.0, -2.2, 0.9); cam.rotation_euler = (math.radians(72), 0, 0); sc.camera = cam
sun = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN")); sun.rotation_euler = (0.6, 0.2, 0.4)
sc.collection.objects.link(sun)
g = bpy.data.meshes.new("g"); g.from_pydata([(-5,-5,0),(5,-5,0),(5,5,0),(-5,5,0)], [], [(0,1,2,3)])
sc.collection.objects.link(bpy.data.objects.new("g", g))
w = bpy.data.worlds.new("w"); w.color = (0.55, 0.7, 0.75); sc.world = w
engines = [e.identifier for e in bpy.types.RenderSettings.bl_rna.properties["engine"].enum_items]
sc.render.engine = "BLENDER_EEVEE" if "BLENDER_EEVEE" in engines else "BLENDER_EEVEE_NEXT"
sc.render.resolution_x, sc.render.resolution_y = 1000, 600
sc.render.filepath = sys.argv[-1]
bpy.ops.render.render(write_still=True)
'''


def meadow():
    d = os.path.join(TMP, "meadow")
    os.makedirs(d, exist_ok=True)
    root = os.path.relpath(os.path.join(ROOT, "datasets"), d) + "/"
    run(MIMEA, "scatter", os.path.join(ROOT, "presets", "marine", "thalassia_hemprichii.species"), "-o", d, "-f", "glb",
        "-l", "1", "--area", "1.5", "-t", root)
    script = os.path.join(TMP, "meadow.py")
    open(script, "w").write(MEADOW_SCRIPT)
    png = os.path.join(TMP, "meadow.png")
    run(BLENDER, "-b", "--factory-startup", "--python", script, "--", ROOT,
        os.path.join(d, "thalassia_hemprichii_meadow.json"), png)
    jpg(png, "meadow-thalassia", "-resize", "1000x")


def captures(folder):
    """Engine pictures from the test runners' --capture folders: <folder>/unity, <folder>/unreal."""
    for engine in ("unity", "unreal"):
        src = os.path.join(folder, engine)
        if not os.path.isdir(src):
            print(f"no {src}: skipped")
            continue
        for row, files in (("trees", ("oak_bft0", "oak_bft10")), ("sea", ("zostera_marina_calm_lagoon", "zostera_marina_tidal_channel"))):
            if engine == "unity" and row == "trees":
                files = ("bamboo_bft0", "bamboo_bft10", "oak_bft10")
            paths = [os.path.join(src, f + ".png") for f in files]
            if all(os.path.exists(p) for p in paths):
                magick(*paths, "-resize", "x300", "+append", "-strip", "-quality", "82",
                       os.path.join(OUT, f"{engine}-{row}.jpg"))


JOBS = {"tour": tour, "library_grid": library_grid, "compare_lods": compare_lods, "weather_cards": weather_cards,
        "first_plant": first_plant, "flat_preview": flat_preview, "lods_blender": lods_blender,
        "make_a_plant": make_a_plant, "wind": wind, "halimeda": halimeda, "meadow": meadow}


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--only", nargs="*", choices=sorted(JOBS), help="regenerate only these pictures")
    ap.add_argument("--captures", help="folder with unity/ and unreal/ capture PNGs from the engine tests")
    a = ap.parse_args()
    os.makedirs(OUT, exist_ok=True)
    for name in a.only or JOBS:
        print("-", name, flush=True)
        JOBS[name]()
    if a.captures:
        captures(a.captures)
    shutil.rmtree(TMP, ignore_errors=True)
    total = sum(os.path.getsize(os.path.join(OUT, f)) for f in os.listdir(OUT))
    print(f"{len(os.listdir(OUT))} images, {total / 1e6:.1f} MB in {OUT}")


if __name__ == "__main__":
    sys.exit(main())
