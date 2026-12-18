#!/usr/bin/env python3
"""Convert Mimea's text USD (.usda) to binary crate USD (.usdc): about 2-3x smaller (oak: 8.5 -> 3.8 MB) and faster to load.

    pip install usd-core          # Pixar's OpenUSD Python package (Apache-2.0), once
    python3 scripts/usda_to_usdc.py out/oak.usda              # writes out/oak.usdc
    python3 scripts/usda_to_usdc.py out/*.usda --check        # also re-open and compare prim counts

Texture paths are relative to the file and stay valid because the .usdc is written next to the .usda.
The core stays dependency-free, so binary USD is produced here rather than by the C++ exporter.
"""
import argparse
import os
import sys

try:
    from pxr import Usd
except ImportError:
    sys.exit("error: OpenUSD Python bindings not found: pip install usd-core")


def convert(src, check):
    dst = os.path.splitext(src)[0] + ".usdc"
    stage = Usd.Stage.Open(src)
    if not stage:
        raise RuntimeError(f"cannot open {src}")
    if not stage.GetRootLayer().Export(dst):
        raise RuntimeError(f"cannot write {dst}")
    if check:
        a, b = Usd.Stage.Open(src), Usd.Stage.Open(dst)
        na, nb = len(list(a.TraverseAll())), len(list(b.TraverseAll()))
        vs = b.GetDefaultPrim().GetVariantSets().GetVariantSet("lod").GetVariantNames() if b.GetDefaultPrim() else []
        if na != nb:
            raise RuntimeError(f"{dst}: {nb} prims, source has {na}")
        print(f"  check ok: {nb} prims, lod variants {list(vs)}")
    print(f"{src} ({os.path.getsize(src) / 1e6:.1f} MB) -> {dst} ({os.path.getsize(dst) / 1e6:.1f} MB)")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("files", nargs="+")
    ap.add_argument("--check", action="store_true", help="re-open both files and compare")
    a = ap.parse_args()
    for f in a.files:
        convert(f, a.check)


if __name__ == "__main__":
    main()
