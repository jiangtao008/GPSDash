#!/usr/bin/env bash
# build_ride_mockup.sh
# Renders the RIDE page design mockups (ride_mockup.cpp) with the firmware's LVGL
# config and palette. Uses mockup-only fonts with the extra glyphs, generated into
# tools/preview/build/mock/, so src/fonts stays untouched. Run tools/preview/build.sh
# once first (it builds liblvgl.a). Output: PNG 1x + 2x and a contact sheet.
#
# Usage: build_ride_mockup.sh <out_dir>
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../../.." && pwd)"
HERE="$ROOT/tools/preview/mockup"
BUILD="$ROOT/tools/preview/build"
MOCK="$BUILD/mock"
OUT="${1:-$HERE/out}"
LVGL="$(ls -d "$ROOT"/.pio/libdeps/*/lvgl 2>/dev/null | head -1)"
[[ -f "$BUILD/liblvgl.a" ]] || { echo "Run tools/preview/build.sh first." >&2; exit 1; }
[[ -f "$MOCK/ui_font_12.c" ]] || { echo "Mockup fonts missing in $MOCK." >&2; exit 1; }
mkdir -p "$OUT" "$MOCK/obj"
CFLAGS=(-O1 -g0 -w -DGPSDASH_PREVIEW -DLV_CONF_INCLUDE_SIMPLE -DLV_LVGL_H_INCLUDE_SIMPLE
        -I"$ROOT/include" -I"$LVGL" -I"$LVGL/src" -I"$ROOT/src")
for f in "$MOCK"/*.c "$ROOT"/src/assets/*.c; do
    o="$MOCK/obj/$(basename "$f" .c).o"
    [[ "$o" -nt "$f" ]] || cc -c "${CFLAGS[@]}" -o "$o" "$f"
done
c++ -std=gnu++17 "${CFLAGS[@]}" -o "$MOCK/ride_mockup" "$HERE/ride_mockup.cpp" "$MOCK"/obj/*.o "$BUILD/liblvgl.a" -lm
rm -f "$OUT"/*.ppm
"$MOCK/ride_mockup" "$OUT"
python3 - "$OUT" "$ROOT/tools/.cache/NotoSansSC-Medium.otf" "$ROOT/tools/preview/out/2_main.png" <<'EOF'
import glob, os, sys
from PIL import Image, ImageDraw, ImageFont
out, fontPath, ref = sys.argv[1:4]
names = {
    "A1_gauge_bike": "A1 环形·自行车", "A2_gauge_ebike_overspeed": "A2 环形·电动车超速",
    "A3_gauge_car": "A3 环形·汽车", "A4_gauge_paused": "A4 环形·已暂停", "A5_gauge_nofix": "A5 环形·未定位",
    "B1_big_bike": "B1 大字·自行车", "B2_big_ebike_overspeed": "B2 大字·电动车超速",
    "B3_big_car": "B3 大字·汽车", "B4_big_nofix": "B4 大字·未定位",
}
tiles = []
if os.path.exists(ref):
    tiles.append(("现有 仪表盘（参考）", Image.open(ref).convert("RGB").resize((480, 640), Image.NEAREST)))
for f in sorted(glob.glob(os.path.join(out, "*.ppm"))):
    key = os.path.basename(f)[:-4]
    im = Image.open(f).convert("RGB")
    im.save(os.path.join(out, key + "_1x.png"))
    big = im.resize((480, 640), Image.NEAREST)
    big.save(os.path.join(out, key + "_2x.png"))
    os.remove(f)
    tiles.append((names.get(key, key), big))
font = ImageFont.truetype(fontPath, 22)
cols = 5
rows = (len(tiles) + cols - 1) // cols
sheet = Image.new("RGB", (cols * 500 + 20, rows * 690 + 20), (40, 40, 40))
d = ImageDraw.Draw(sheet)
for i, (name, im) in enumerate(tiles):
    x, y = 20 + (i % cols) * 500, 20 + (i // cols) * 690
    sheet.paste(im, (x, y))
    d.text((x, y + 648), name, fill=(220, 220, 220), font=font)
sheet.save(os.path.join(out, "sheet.png"))
print(f"{len(tiles)} images -> {out}")
EOF
