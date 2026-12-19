"""Measure a bark texture so a procedural bark can be calibrated against a photo (and checked afterwards).

    python3 scripts/bark_stats.py <Color image> [more images...] [--json]

For each image (a seamless colour map, e.g. from bark_from_photo.py, or a generated one) it reports:
  palette     3 tones by luminance tertile (crevice, plate, highlight) as linear RGB means, plus their spread
  crevice     fraction of dark pixels (fissures), mean fissure width (px share of the tile), horizontal
              spacing between fissures (first autocorrelation peak of the crevice mask along x, share of tile)
  elongation  vertical / horizontal correlation length of luminance (how stretched the plates are)
  lichen      fraction of pale, low-saturation spots brighter than the plates
  relief      std of high-passed luminance (proxy for depth contrast)
Needs Pillow and NumPy.
"""
import json
import sys

import numpy as np
from PIL import Image, ImageFilter


def srgb_to_lin(c):
    return np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)


def corr_length(sig, axis):
    """Lag (share of size) where the mean autocorrelation along `axis` first drops below 0.5."""
    s = sig - sig.mean()
    f = np.fft.rfft(s, axis=axis)
    ac = np.fft.irfft(f * np.conj(f), n=s.shape[axis], axis=axis)
    ac = ac.mean(axis=1 - axis)
    ac = ac / ac[0]
    below = np.flatnonzero(ac < 0.5)
    return float(below[0]) / s.shape[axis] if len(below) else 0.5


def first_peak(sig):
    """Spacing of a periodic-ish 1-D signal: first autocorrelation maximum after the first minimum."""
    s = sig - sig.mean()
    ac = np.fft.irfft(np.abs(np.fft.rfft(s)) ** 2, n=len(s))
    ac = ac / max(ac[0], 1e-9)
    n = len(s) // 2
    i = 1
    while i < n - 1 and ac[i + 1] <= ac[i]:
        i += 1
    j = i + int(np.argmax(ac[i:n])) if i < n else i
    return float(j) / len(s)


def stats(path):
    img = np.asarray(Image.open(path).convert("RGB").resize((512, 512), Image.LANCZOS), np.float32) / 255
    lin = srgb_to_lin(img)
    lum = lin @ np.array([0.2126, 0.7152, 0.0722], np.float32)
    t1, t2 = np.quantile(lum, [1 / 3, 2 / 3])
    tones = {}
    for name, m in (("crevice", lum <= t1), ("plate", (lum > t1) & (lum <= t2)), ("highlight", lum > t2)):
        tones[name] = [round(float(x), 4) for x in lin[m].mean(axis=0)]
    blur = np.asarray(Image.fromarray((lum ** (1 / 2.2) * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(12)), np.float32) / 255
    local = lum ** (1 / 2.2) - blur  # local contrast: negative in fissures, independent of lighting
    crev = local < -0.06
    # fissure width: mean horizontal run length of crevice pixels
    runs = []
    for row in crev[::8]:
        d = np.diff(np.concatenate(([0], row.astype(np.int8), [0])))
        runs += list(np.flatnonzero(d == -1) - np.flatnonzero(d == 1))
    sat = lin.max(axis=2) - lin.min(axis=2)
    lichen = (local > 0.08) & (sat < 0.6 * np.median(sat))
    return {
        "image": path.rsplit("/", 1)[-1],
        "palette_linear": tones,
        "luminance_spread": round(float(np.std(lum)), 4),
        "crevice_fraction": round(float(crev.mean()), 4),
        "fissure_width": round(float(np.mean(runs)) / 512 if runs else 0.0, 4),
        "fissure_spacing_x": round(first_peak(crev.mean(axis=0)), 4),
        "corr_length_y": round(corr_length(local, 0), 4),
        "corr_length_x": round(corr_length(local, 1), 4),
        "elongation": round(corr_length(local, 0) / max(corr_length(local, 1), 1e-4), 2),
        "lichen_fraction": round(float(lichen.mean()), 4),
        "relief": round(float(np.std(local)), 4),
    }


if __name__ == "__main__":
    paths = [a for a in sys.argv[1:] if not a.startswith("--")]
    if not paths:
        sys.exit(__doc__)
    out = [stats(p) for p in paths]
    if "--json" in sys.argv:
        print(json.dumps(out, indent=1))
    else:
        keys = [k for k in out[0] if k not in ("image", "palette_linear")]
        print(f"{'':28}" + "".join(f"{o['image'][:22]:>24}" for o in out))
        for k in keys:
            print(f"{k:28}" + "".join(f"{o[k]:>24}" for o in out))
        for t in ("crevice", "plate", "highlight"):
            print(f"{t + ' rgb':28}" + "".join(f"{' '.join(f'{x:.3f}' for x in o['palette_linear'][t]):>24}" for o in out))
