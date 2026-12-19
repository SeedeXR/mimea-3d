"""Turn a cut-out photo of a trunk (transparent background) into a seamless bark texture set.

    python3 scripts/bark_from_photo.py <photo.png> <out_dir> <name> [--size 1024] [--strength 4]

Writes <out_dir>/<name>_Color.jpg, <name>_NormalGL.png and <name>_Roughness.jpg (the ambientCG layout the
presets already use). Needs Pillow and NumPy (pip install pillow numpy); not used at runtime.

Steps: (1) follow the trunk: per row, the widest opaque run gives the centre and half-width; the centre line is
smoothed, and every row is resampled around it, so a leaning or curved trunk becomes a straight strip;
(2) keep the middle of the trunk (edges of a cylinder are foreshortened) and the rows wide enough for it;
(3) paint out green vines/leaves (--keep-green keeps them); flatten lighting: divide by a heavily blurred luminance (removes the round-trunk shading and gradients);
(4) square tile at the photo's scale (lengths of the strip side by side), made seamless axis by axis;
(5) height = high-passed luminance -> OpenGL normal map (green up) and roughness (crevices rougher).
"""
import argparse
import os

import numpy as np
from PIL import Image, ImageFilter


def widest_run(row):
    """(start, end) of the longest run of True in a 1-D bool array, or None."""
    d = np.diff(np.concatenate(([0], row.astype(np.int8), [0])))
    starts, ends = np.flatnonzero(d == 1), np.flatnonzero(d == -1)
    if len(starts) == 0:
        return None
    i = int(np.argmax(ends - starts))
    return starts[i], ends[i]


def straighten(rgba, keep=0.7):
    a = rgba[..., 3] > 200
    rows = [(y, *r) for y in range(a.shape[0]) if (r := widest_run(a[y])) and r[1] - r[0] > 16]
    ys = np.array([r[0] for r in rows])
    c = np.array([(r[1] + r[2]) / 2 for r in rows])
    hw = np.array([(r[2] - r[1]) / 2 for r in rows])
    k = max(5, len(ys) // 40) | 1  # smooth the centre line (bark ridges and twigs make the outline jagged)
    c = np.convolve(np.pad(c, k // 2, mode="edge"), np.ones(k) / k, mode="valid")
    half = int(np.percentile(hw, 30) * keep)
    ok = hw * 0.98 >= half / keep * keep  # rows where the kept band stays inside the trunk
    ok &= hw >= half
    ys, c = ys[ok], c[ok]
    xs = np.arange(-half, half)
    strip = np.stack([rgba[y, np.clip((cx + xs).astype(int), 0, rgba.shape[1] - 1), :3] for y, cx in zip(ys, c)])
    return strip.astype(np.float32) / 255.0


def remove_green(img, radius=6):
    """Paint out green plant matter (vines, leaves on the bark): fill it from the surrounding bark by a
    normalised blur that ignores the masked pixels."""
    r, g, b = img[..., 0], img[..., 1], img[..., 2]
    m = (g - np.maximum(r, b)) > 0.03
    m = np.asarray(Image.fromarray((m * 255).astype(np.uint8)).filter(ImageFilter.MaxFilter(5)), np.float32) / 255 > 0.5
    keep = (~m).astype(np.float32)

    def blur(x):
        u8 = Image.fromarray((np.clip(x, 0, 1) * 255).astype(np.uint8))  # Pillow blurs 8-bit images only
        return np.asarray(u8.filter(ImageFilter.GaussianBlur(radius)), np.float32) / 255
    den = np.maximum(blur(keep), 1e-3)
    fill = np.stack([blur(img[..., c] * keep) / den for c in range(3)], axis=2)
    return np.where(m[..., None], fill, img)


def flatten_light(img):
    lum = img.mean(axis=2)
    sigma = max(img.shape[:2]) / 12
    blur = np.asarray(Image.fromarray((lum * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(sigma)), np.float32) / 255
    return np.clip(img * (lum.mean() / np.maximum(blur, 0.05))[..., None], 0, 1)


def _ramp(n, band):
    d = np.clip(np.minimum(np.arange(n), n - 1 - np.arange(n)) / (band * n), 0, 1)  # 0 at the edges, 1 inside
    return d * d * (3 - 2 * d)


def make_seamless(t, band=0.15):
    """One axis at a time: blend with a copy rolled by half along that axis, using the copy only near that
    axis' edges. (Doing both axes at once leaks the rolled copy's own centre seam in near the edges.)"""
    for axis in (1, 0):
        n = t.shape[axis]
        w = _ramp(n, band)
        w = w[None, :, None] if axis == 1 else w[:, None, None]
        t = t * w + np.roll(t, n // 2, axis=axis) * (1 - w)
    return t


def square_from_strip(strip, overlap=0.12):
    """Square tile at the photo's own scale: n lengths of the straightened trunk side by side (n = how many
    fit), cross-faded where they meet."""
    h, w = strip.shape[:2]
    n = max(1, int(np.sqrt(h / w)))
    side = n * w
    cols = [strip[i * side:(i + 1) * side] for i in range(n)]
    out = cols[0]
    ov = max(2, int(overlap * w))
    for col in cols[1:]:  # overlap ov columns, linear cross-fade
        f = np.linspace(0, 1, ov)[None, :, None]
        out = np.concatenate([out[:, :-ov], out[:, -ov:] * (1 - f) + col[:, :ov] * f, col[:, ov:]], axis=1)
    side = min(out.shape[0], out.shape[1])
    return out[:side, :side]


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("photo"), ap.add_argument("out_dir"), ap.add_argument("name")
    ap.add_argument("--size", type=int, default=1024)
    ap.add_argument("--strength", type=float, default=4.0, help="normal map strength")
    ap.add_argument("--keep-green", action="store_true", help="keep green plant matter (default: painted out)")
    a = ap.parse_args()
    rgba = np.asarray(Image.open(a.photo).convert("RGBA"))
    strip = straighten(rgba)
    if not a.keep_green:
        strip = remove_green(strip)
    strip = flatten_light(strip)
    tile = square_from_strip(strip)
    src_px = tile.shape[1]
    tile = np.asarray(Image.fromarray((tile * 255).astype(np.uint8)).resize((a.size, a.size), Image.LANCZOS), np.float32) / 255
    tile = make_seamless(tile)
    lum = tile.mean(axis=2)
    low = np.asarray(Image.fromarray((lum * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(a.size / 64)), np.float32) / 255
    h = lum - 0.5 * low  # keep relief, drop slow shading
    h = (h - h.min()) / max(1e-6, h.max() - h.min())
    gx = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) * a.strength  # wraps: the normal map tiles too
    gy = (np.roll(h, 1, 0) - np.roll(h, -1, 0)) * a.strength
    nz = 1 / np.sqrt(gx * gx + gy * gy + 1)
    normal = np.stack([-gx * nz, -gy * nz, nz], axis=2) * 0.5 + 0.5
    rough = np.clip(0.95 - 0.3 * h, 0.5, 1.0)
    os.makedirs(a.out_dir, exist_ok=True)
    base = os.path.join(a.out_dir, a.name)
    Image.fromarray((tile * 255).astype(np.uint8)).save(base + "_Color.jpg", quality=90)
    Image.fromarray((normal * 255).astype(np.uint8)).save(base + "_NormalGL.png", optimize=True)
    Image.fromarray((rough * 255).astype(np.uint8)).save(base + "_Roughness.jpg", quality=90)
    print(f"{a.name}: strip {strip.shape[1]}x{strip.shape[0]} px, tile {src_px} px -> {a.size}x{a.size} in {a.out_dir}")


if __name__ == "__main__":
    main()
