#!/usr/bin/env python3
"""
gen_assets.py
Draws the GPSDash decorative images procedurally (no third-party artwork) and
writes them as LVGL 8 image descriptors (LV_IMG_CF_TRUE_COLOR_ALPHA, RGB565 +
alpha) into src/assets/.

Usage:  python3 tools/gen_assets.py [--png out_dir]
Requires Pillow and numpy. Every image is drawn at 4x and downsampled for
anti-aliasing.
"""
import argparse
import math
import os

import numpy as np
from PIL import Image, ImageDraw

SS = 4  # supersampling factor
ACCENT = (34, 211, 238)
ACCENT_DEEP = (14, 116, 190)
BORDER = (42, 63, 99)

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT_DIR = os.path.join(ROOT, "src", "assets")


def canvas(w, h):
    return Image.new("RGBA", (w * SS, h * SS), (0, 0, 0, 0))


def finish(img, w, h):
    return img.resize((w, h), Image.LANCZOS)


def rgba(color, alpha):
    return (color[0], color[1], color[2], int(max(0, min(255, alpha))))


# --------------------------------------------------------------------------- logo
def draw_logo(size=60):
    """Satellite emblem: body, two solar panels on a diagonal, signal arcs."""
    S = size * SS
    img = canvas(size, size)
    sat = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(sat)
    cx = cy = S / 2
    u = SS  # one output pixel

    # Solar panels with cell grid
    pw, ph, gap = 15 * u, 10 * u, 9 * u
    for side in (-1, 1):
        x0 = cx + side * gap if side > 0 else cx - gap - pw
        box = [x0, cy - ph / 2, x0 + pw, cy + ph / 2]
        d.rounded_rectangle(box, radius=1.5 * u, fill=(16, 38, 70, 255), outline=rgba(ACCENT, 255), width=int(1.2 * u))
        for k in (1, 2):
            x = x0 + pw * k / 3
            d.line([x, cy - ph / 2 + u, x, cy + ph / 2 - u], fill=rgba(ACCENT, 150), width=int(0.8 * u))
        d.line([x0 + u, cy, x0 + pw - u, cy], fill=rgba(ACCENT, 110), width=int(0.8 * u))
        # strut
        sx0, sx1 = (cx + 5 * u, x0) if side > 0 else (x0 + pw, cx - 5 * u)
        d.line([sx0, cy, sx1, cy], fill=rgba(ACCENT, 230), width=int(1.6 * u))

    # Body with vertical gradient
    bw = 10 * u
    body = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    bd = ImageDraw.Draw(body)
    for i in range(int(bw * 1.3)):
        t = i / (bw * 1.3)
        col = tuple(int(ACCENT[j] * (1 - t) + ACCENT_DEEP[j] * t) for j in range(3))
        y = cy - bw * 0.65 + i
        bd.line([cx - bw / 2, y, cx + bw / 2, y], fill=rgba(col, 255))
    mask = Image.new("L", (S, S), 0)
    ImageDraw.Draw(mask).rounded_rectangle([cx - bw / 2, cy - bw * 0.65, cx + bw / 2, cy + bw * 0.65],
                                           radius=2.5 * u, fill=255)
    sat.paste(body, (0, 0), mask)
    # antenna dish on top of the body
    d.line([cx, cy - bw * 0.65, cx, cy - bw * 0.65 - 3 * u], fill=rgba(ACCENT, 255), width=int(1.2 * u))
    d.ellipse([cx - 2.2 * u, cy - bw * 0.65 - 5.5 * u, cx + 2.2 * u, cy - bw * 0.65 - 1.5 * u],
              fill=rgba((230, 250, 255), 255))

    sat = sat.rotate(-35, resample=Image.BICUBIC, center=(cx, cy))
    img.alpha_composite(sat)

    # Signal arcs toward the lower left
    d = ImageDraw.Draw(img)
    for k, (r, a) in enumerate(((15, 230), (20.5, 160), (26, 90))):
        rr = r * u
        d.arc([cx - rr, cy - rr, cx + rr, cy + rr], start=118, end=152, fill=rgba(ACCENT, a), width=int(1.6 * u))
    return finish(img, size, size)


# --------------------------------------------------------------------------- globe
def draw_globe(size=150):
    """Orthographic wireframe globe, tilted, back side dimmer."""
    S = size * SS
    img = canvas(size, size)
    d = ImageDraw.Draw(img)
    cx = cy = S / 2
    R = (size / 2 - 3) * SS
    tilt, rot = math.radians(22), math.radians(25)

    def project(lat, lon):
        x = math.cos(lat) * math.sin(lon + rot)
        y = math.sin(lat)
        z = math.cos(lat) * math.cos(lon + rot)
        y2 = y * math.cos(tilt) - z * math.sin(tilt)
        z2 = y * math.sin(tilt) + z * math.cos(tilt)
        return cx + R * x, cy - R * y2, z2

    def polyline(points):
        for (x0, y0, z0), (x1, y1, z1) in zip(points, points[1:]):
            front = (z0 + z1) / 2 > 0
            d.line([x0, y0, x1, y1], fill=rgba(ACCENT, 70 if front else 22), width=SS)

    steps = 180
    for lat_deg in (-60, -30, 0, 30, 60):
        lat = math.radians(lat_deg)
        polyline([project(lat, 2 * math.pi * i / steps) for i in range(steps + 1)])
    for lon_deg in range(0, 180, 30):
        lon = math.radians(lon_deg)
        polyline([project(math.pi * i / steps - math.pi / 2, lon) for i in range(steps + 1)] +
                 [project(math.pi / 2 - math.pi * i / steps, lon + math.pi) for i in range(steps + 1)])
    d.ellipse([cx - R, cy - R, cx + R, cy + R], outline=rgba(ACCENT, 95), width=SS)
    return finish(img, size, size)


# --------------------------------------------------------------------------- contour
def draw_contour(w=140, h=82):
    """Topographic contour lines, fading out to the left."""
    img = canvas(w, h)
    d = ImageDraw.Draw(img)
    ox, oy = (w + 24) * SS, -6 * SS
    for i, base in enumerate(range(34, 220, 11)):
        pts = []
        for k in range(361):
            t = math.radians(k)
            r = base * (1 + 0.10 * math.sin(3 * t + i * 0.6) + 0.06 * math.sin(5 * t + 1.3 + i * 0.3))
            pts.append((ox + r * SS * math.cos(t), oy + r * SS * 0.78 * math.sin(t)))
        d.line(pts, fill=rgba(ACCENT, 255 if i % 4 == 0 else 150), width=SS)
    img = finish(img, w, h)

    a = np.asarray(img).astype(np.float32)
    xs = np.linspace(0, 1, w)[None, :]
    ys = np.linspace(0, 1, h)[:, None]
    fade = np.clip(xs * 1.3 - 0.15, 0, 1) ** 1.6 * np.clip(np.minimum(ys, 1 - ys) * 6, 0, 1)
    a[..., 3] *= fade * 0.22
    return Image.fromarray(a.astype(np.uint8))


# --------------------------------------------------------------------------- sky plot
def draw_sky(size=184, R=84):
    """Sky plot base: radial-tinted disc, 0/30/60 degree rings, cross, azimuth ticks."""
    S = size * SS
    cx = cy = S / 2
    RR = R * SS

    # Radial tint inside the horizon ring
    yy, xx = np.mgrid[0:S, 0:S]
    dist = np.hypot(xx - cx + 0.5, yy - cy + 0.5) / RR
    fill = np.zeros((S, S, 4), np.float32)
    fill[..., 0], fill[..., 1], fill[..., 2] = 20, 44, 78
    fill[..., 3] = np.where(dist <= 1, 150 - 90 * dist, 0)
    img = Image.fromarray(fill.astype(np.uint8))
    d = ImageDraw.Draw(img)

    # Cross lines (dashed)
    dash = 3 * SS
    for k in range(int(-RR), int(RR), dash * 2):
        d.line([cx + k, cy, cx + k + dash, cy], fill=rgba(BORDER, 200), width=SS)
        d.line([cx, cy + k, cx, cy + k + dash], fill=rgba(BORDER, 200), width=SS)

    # Elevation rings: 60 deg at R/3, 30 deg at 2R/3, horizon at R
    for frac, alpha in ((1 / 3, 170), (2 / 3, 170)):
        r = RR * frac
        d.ellipse([cx - r, cy - r, cx + r, cy + r], outline=rgba(BORDER, alpha), width=SS)
    d.ellipse([cx - RR, cy - RR, cx + RR, cy + RR], outline=rgba((70, 100, 150), 255), width=int(1.5 * SS))

    # Azimuth ticks outside the horizon
    for deg in range(0, 360, 10):
        major = deg % 30 == 0
        a = math.radians(deg)
        r0, r1 = RR + 2 * SS, RR + (6 if major else 4) * SS
        col = ACCENT if deg == 0 else (110, 140, 185)
        d.line([cx + r0 * math.sin(a), cy - r0 * math.cos(a), cx + r1 * math.sin(a), cy - r1 * math.cos(a)],
               fill=rgba(col, 255 if major else 120), width=int((1.5 if major else 1) * SS))

    # Zenith marker
    d.ellipse([cx - 1.5 * SS, cy - 1.5 * SS, cx + 1.5 * SS, cy + 1.5 * SS], fill=rgba((110, 140, 185), 255))
    return finish(img, size, size)


# --------------------------------------------------------------------------- export
def to_c(name, img):
    w, h = img.size
    px = np.asarray(img.convert("RGBA")).reshape(-1, 4).astype(np.uint32)
    rgb565 = ((px[:, 0] >> 3) << 11) | ((px[:, 1] >> 2) << 5) | (px[:, 2] >> 3)
    lo, hi, alpha = rgb565 & 0xFF, rgb565 >> 8, px[:, 3]

    def rows(triples):
        flat = [f"0x{v:02x}" for t in triples for v in t]
        return "\n".join("  " + ",".join(flat[i:i + 24]) + "," for i in range(0, len(flat), 24))

    plain = rows(zip(lo, hi, alpha))
    swapped = rows(zip(hi, lo, alpha))
    return f"""// Generated by tools/gen_assets.py - do not edit.
#include "lvgl.h"

#ifndef LV_ATTRIBUTE_MEM_ALIGN
#define LV_ATTRIBUTE_MEM_ALIGN
#endif

static const LV_ATTRIBUTE_MEM_ALIGN uint8_t {name}_map[] = {{
#if LV_COLOR_DEPTH != 16
#error "{name}: generated for LV_COLOR_DEPTH 16"
#elif LV_COLOR_16_SWAP == 0
{plain}
#else
{swapped}
#endif
}};

const lv_img_dsc_t {name} = {{
    .header.cf = LV_IMG_CF_TRUE_COLOR_ALPHA,
    .header.always_zero = 0,
    .header.reserved = 0,
    .header.w = {w},
    .header.h = {h},
    .data_size = {w * h * 3},
    .data = {name}_map,
}};
"""


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--png", help="also write PNG previews to this directory")
    args = parser.parse_args()

    images = {
        "img_logo": draw_logo(),
        "img_globe": draw_globe(),
        "img_contour": draw_contour(),
        "img_sky": draw_sky(),
    }
    os.makedirs(OUT_DIR, exist_ok=True)
    for name, img in images.items():
        with open(os.path.join(OUT_DIR, name + ".c"), "w") as f:
            f.write(to_c(name, img))
        if args.png:
            os.makedirs(args.png, exist_ok=True)
            img.save(os.path.join(args.png, name + ".png"))
        print(f"{name}: {img.size[0]}x{img.size[1]}, {img.size[0] * img.size[1] * 3 / 1024:.1f} KB")


if __name__ == "__main__":
    main()
