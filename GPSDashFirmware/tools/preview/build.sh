#!/usr/bin/env bash
# build.sh
# Builds and runs the host UI preview, then writes PNG screenshots (2x) and a
# contact sheet to tools/preview/out/. Needs clang/gcc, python3 + Pillow, and
# the LVGL sources fetched by 'pio pkg install'.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
HERE="$ROOT/tools/preview"
BUILD="$HERE/build"
OUT="$HERE/out"
LVGL="$(ls -d "$ROOT"/.pio/libdeps/*/lvgl 2>/dev/null | head -1)"
if [[ -z "$LVGL" ]]; then
    echo "LVGL sources not found; run 'pio pkg install' first." >&2
    exit 1
fi
mkdir -p "$BUILD/obj" "$OUT"

CFLAGS=(-O1 -g0 -w -DGPSDASH_PREVIEW -DLV_CONF_INCLUDE_SIMPLE -DLV_LVGL_H_INCLUDE_SIMPLE
        -I"$ROOT/include" -I"$LVGL" -I"$LVGL/src" -I"$ROOT/src")

# LVGL library (built once, reused)
if [[ ! -f "$BUILD/liblvgl.a" || "$ROOT/include/lv_conf.h" -nt "$BUILD/liblvgl.a" ]]; then
    rm -f "$BUILD"/obj/*.o
    export PREVIEW_CFLAGS="${CFLAGS[*]}" PREVIEW_OBJ="$BUILD/obj" PREVIEW_LVGL="$LVGL"
    find "$LVGL/src" -name '*.c' -print0 | xargs -0 -P 8 -n 1 sh -c \
        'o="$PREVIEW_OBJ/$(echo "${1#$PREVIEW_LVGL/}" | tr / _).o"; cc -c $PREVIEW_CFLAGS -o "$o" "$1"' _
    ar rcs "$BUILD/liblvgl.a" "$BUILD"/obj/*.o
fi

# UI sources from the firmware + preview driver
mkdir -p "$BUILD/res"
for f in "$ROOT"/src/fonts/*.c "$ROOT"/src/assets/*.c; do
    o="$BUILD/res/$(basename "$f" .c).o"
    [[ "$o" -nt "$f" ]] || cc -c "${CFLAGS[@]}" -o "$o" "$f"
done
c++ -std=gnu++17 -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers "${CFLAGS[@]/-w/}" \
    -o "$BUILD/preview" "$HERE/preview.cpp" "$ROOT/src/ui.cpp" "$BUILD"/res/*.o "$BUILD/liblvgl.a" -lm

rm -f "$OUT"/*.ppm "$OUT"/*.png
"$BUILD/preview" "$OUT" > /dev/null

python3 - "$OUT" <<'EOF'
import glob, os, sys
from PIL import Image, ImageDraw
out = sys.argv[1]
files = sorted(glob.glob(os.path.join(out, "*.ppm")))
tiles = []
for f in files:
    im = Image.open(f).convert("RGB").resize((480, 640), Image.NEAREST)
    im.save(f[:-4] + ".png")
    os.remove(f)
    tiles.append((os.path.basename(f)[:-4], im))
cols = 4
rows = (len(tiles) + cols - 1) // cols
sheet = Image.new("RGB", (cols * 500 + 20, rows * 680 + 20), (40, 40, 40))
d = ImageDraw.Draw(sheet)
for i, (name, im) in enumerate(tiles):
    x, y = 20 + (i % cols) * 500, 20 + (i // cols) * 680
    sheet.paste(im, (x, y))
    d.text((x, y + 645), name, fill=(220, 220, 220))
sheet.save(os.path.join(out, "sheet.png"))
print(f"{len(tiles)} screenshots -> {out}")
EOF
