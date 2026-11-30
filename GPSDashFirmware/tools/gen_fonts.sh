#!/usr/bin/env bash
# gen_fonts.sh
# Builds the GPSDash subset fonts src/fonts/ui_font_{12,14,16}.c with lv_font_conv (MIT):
#   - Montserrat Medium (OFL, shipped with LVGL) for ASCII, degree sign and middle dot
#   - Noto Sans SC Medium (SIL OFL 1.1) for every non-ASCII character in src/ui_text.h
#   - FontAwesome 5 (shipped with LVGL) for LV_SYMBOL_GPS / PAUSE / PLAY and the
#     UI_SYMBOL_* icons in src/ui_theme.h (bicycle, car, bolt, clock, map marker)
# and src/fonts/ui_font_num_64.c: Montserrat Medium 64 px, digits, '.' and '-' only.
# Re-run after changing text in src/ui_text.h. Needs node/npx and python3.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
CACHE="$ROOT/tools/.cache"
OUT="$ROOT/src/fonts"
LVGL_FONTS="$(ls -d "$ROOT"/.pio/libdeps/*/lvgl/scripts/built_in_font 2>/dev/null | head -1)"
NOTO="$CACHE/NotoSansSC-Medium.otf"

if [[ -z "$LVGL_FONTS" ]]; then
    echo "LVGL sources not found; run 'pio pkg install' first." >&2
    exit 1
fi
mkdir -p "$CACHE" "$OUT"
if [[ ! -f "$NOTO" ]]; then
    curl -fL -o "$NOTO" https://github.com/notofonts/noto-cjk/raw/main/Sans/SubsetOTF/SC/NotoSansSC-Medium.otf
fi

# Every non-ASCII character used by the UI text table, deduplicated.
SYMBOLS="$(python3 - "$ROOT/src/ui_text.h" <<'EOF'
import sys
text = open(sys.argv[1], encoding="utf-8").read()
# Skip comment lines so the header notes do not add glyphs.
body = "\n".join(l for l in text.splitlines() if not l.lstrip().startswith(("//", "*", "/*")))
print("".join(sorted({ch for ch in body if ord(ch) > 0x7E and ch not in "\u00b7\u00b0"})), end="")
EOF
)"
echo "CJK glyphs: ${#SYMBOLS}"

for SIZE in 12 14 16; do
    npx -y lv_font_conv@1.5.2 \
        --bpp 4 --size "$SIZE" --no-compress --format lvgl --lv-include lvgl.h \
        --font "$LVGL_FONTS/Montserrat-Medium.ttf" -r 0x20-0x7E -r 0xB0 -r 0xB7 \
        --font "$NOTO" --symbols "$SYMBOLS" \
        --font "$LVGL_FONTS/FontAwesome5-Solid+Brands+Regular.woff" -r 0xF124 -r 0xF04C -r 0xF04B \
        -r 0xF206 -r 0xF1B9 -r 0xF0E7 -r 0xF017 -r 0xF3C5 \
        -o "$OUT/ui_font_$SIZE.c"
    echo "ui_font_$SIZE.c written"
done

npx -y lv_font_conv@1.5.2 \
    --bpp 4 --size 64 --no-compress --format lvgl --lv-include lvgl.h \
    --font "$LVGL_FONTS/Montserrat-Medium.ttf" --symbols "0123456789.-" \
    -o "$OUT/ui_font_num_64.c"
echo "ui_font_num_64.c written"
