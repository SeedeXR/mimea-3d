#!/bin/sh
# Regenerates every platform icon from branding/mimea-logo.png (2160 px master). Needs ImageMagick 7
# (`magick`) and, for .icns, macOS `iconutil`. Outputs are committed, so builds never need these tools.
#   branding/icons/mimea-app-1024.png   macOS body: 824 px rounded square on a 1024 canvas (Apple grid)
#   branding/icons/mimea.icns           macOS app + .mimea document icon
#   branding/icons/mimea.ico            Windows app + .mimea document icon (16-256 px)
#   branding/icons/png/mimea-N.png      Linux hicolor sizes and the window icon (full-bleed rounded)
set -eu
cd "$(dirname "$0")/.."
SRC=branding/mimea-logo.png
OUT=branding/icons
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
mkdir -p "$OUT/png"

# Rounded-square masters. Corner radius 22.37% of the body (Apple's continuous-corner approximation).
magick "$SRC" -resize 1024x1024 "$TMP/full.png"
magick -size 1024x1024 xc:none -fill white -draw "roundrectangle 0,0,1023,1023,229,229" "$TMP/mask_full.png"
magick "$TMP/full.png" "$TMP/mask_full.png" -alpha off -compose CopyOpacity -composite "$TMP/rounded_full.png"
magick "$SRC" -resize 824x824 "$TMP/body.png"
magick -size 824x824 xc:none -fill white -draw "roundrectangle 0,0,823,823,184,184" "$TMP/mask_body.png"
magick "$TMP/body.png" "$TMP/mask_body.png" -alpha off -compose CopyOpacity -composite "$TMP/rounded_body.png"
magick -size 1024x1024 xc:none "$TMP/rounded_body.png" -gravity center -composite "$OUT/mimea-app-1024.png"

# Linux / window icon sizes (full-bleed rounded square reads better at small sizes).
for s in 16 24 32 48 64 128 256 512 1024; do
  magick "$TMP/rounded_full.png" -filter Lanczos -resize ${s}x${s} -strip "PNG32:$OUT/png/mimea-$s.png"
done

# Windows .ico (PNG-compressed entries).
magick "$OUT/png/mimea-16.png" "$OUT/png/mimea-24.png" "$OUT/png/mimea-32.png" "$OUT/png/mimea-48.png" \
       "$OUT/png/mimea-64.png" "$OUT/png/mimea-128.png" "$OUT/png/mimea-256.png" "$OUT/mimea.ico"

# macOS .icns via iconutil (Apple-grid body with margin).
if command -v iconutil >/dev/null 2>&1; then
  SET="$TMP/mimea.iconset"
  mkdir -p "$SET"
  for s in 16 32 128 256 512; do
    magick "$OUT/mimea-app-1024.png" -filter Lanczos -resize ${s}x${s} -strip "PNG32:$SET/icon_${s}x${s}.png"
    magick "$OUT/mimea-app-1024.png" -filter Lanczos -resize $((s*2))x$((s*2)) -strip "PNG32:$SET/icon_${s}x${s}@2x.png"
  done
  iconutil -c icns "$SET" -o "$OUT/mimea.icns"
else
  echo "iconutil not found (macOS only): kept the committed $OUT/mimea.icns" >&2
fi
echo "icons written to $OUT"
