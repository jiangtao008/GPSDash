/*
 * ride_mockup.cpp
 * Design mockup of the planned RIDE page (bicycle / e-bike / car), rendered
 * with the same LVGL build, palette and frame as the firmware UI. Static
 * screenshots only; not part of the firmware build. See build_ride_mockup.sh.
 *
 * Usage: ride_mockup <out_dir>
 */
#include <lvgl.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "ui_theme.h"

LV_FONT_DECLARE(mock_font_64)
LV_FONT_DECLARE(mock_font_80)

using theme::c;

namespace {

constexpr int W = 240, H = 320;
uint16_t frame[W * H];
lv_style_t stScreen, stCard;

// FontAwesome glyphs added to the mockup fonts
#define SYM_CLOCK "\xEF\x80\x97"
#define SYM_PLAY "\xEF\x81\x8B"
#define SYM_PAUSE "\xEF\x81\x8C"
#define SYM_PIN "\xEF\x8F\x85"
#define SYM_BIKE "\xEF\x88\x86"
#define SYM_CAR "\xEF\x86\xB9"
#define SYM_MOTO "\xEF\x88\x9C"
#define SYM_BOLT "\xEF\x83\xA7"

// ---------------------------------------------------------------- helpers (same as ui.cpp)

lv_obj_t *box(lv_obj_t *p, lv_coord_t x, lv_coord_t y, lv_coord_t w, lv_coord_t h) {
    lv_obj_t *o = lv_obj_create(p);
    lv_obj_clear_flag(o, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    return o;
}
lv_obj_t *card(lv_obj_t *p, lv_coord_t x, lv_coord_t y, lv_coord_t w, lv_coord_t h) {
    lv_obj_t *o = box(p, x, y, w, h);
    lv_obj_add_style(o, &stCard, 0);
    return o;
}
lv_obj_t *dot(lv_obj_t *p, lv_coord_t x, lv_coord_t y, lv_coord_t s, uint32_t color) {
    lv_obj_t *o = box(p, x, y, s, s);
    lv_obj_set_style_radius(o, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(o, c(color), 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    return o;
}
lv_obj_t *text(lv_obj_t *p, lv_coord_t x, lv_coord_t y, const char *s, const lv_font_t *f, uint32_t color) {
    lv_obj_t *o = lv_label_create(p);
    lv_label_set_text(o, s);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_style_text_font(o, f, 0);
    lv_obj_set_style_text_color(o, c(color), 0);
    return o;
}
lv_obj_t *field(lv_obj_t *p, lv_coord_t x, lv_coord_t y, lv_coord_t w, lv_text_align_t a, const lv_font_t *f,
                uint32_t color, const char *s) {
    lv_obj_t *o = text(p, x, y, s, f, color);
    lv_obj_set_width(o, w);
    lv_label_set_long_mode(o, LV_LABEL_LONG_CLIP);
    lv_obj_set_style_text_align(o, a, 0);
    return o;
}
lv_coord_t textWidth(const char *s, const lv_font_t *f) {
    lv_point_t p;
    lv_txt_get_size(&p, s, f, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    return p.x;
}
lv_obj_t *pill(lv_obj_t *p, lv_coord_t x, lv_coord_t y, lv_coord_t w, const char *s, uint32_t color, bool filled) {
    lv_obj_t *o = box(p, x, y, w, 19);
    lv_obj_set_style_radius(o, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(o, c(filled ? color : theme::kSurfaceHi), 0);
    lv_obj_set_style_bg_opa(o, filled ? LV_OPA_20 : LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(o, c(filled ? color : theme::kBorder), 0);
    lv_obj_set_style_border_width(o, 1, 0);
    field(o, 0, 1, w, LV_TEXT_ALIGN_CENTER, &ui_font_12, color, s);
    return o;
}
// Ring segment from value a to b on a 270 degree gauge (0 at lower left).
lv_obj_t *ring(lv_obj_t *p, lv_coord_t cx, lv_coord_t cy, lv_coord_t r, lv_coord_t w, float a, float b, uint32_t color,
               lv_opa_t opa, bool rounded) {
    lv_obj_t *arc = lv_arc_create(p);
    lv_obj_remove_style(arc, nullptr, LV_PART_KNOB);
    lv_obj_clear_flag(arc, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(arc, r * 2, r * 2);
    lv_obj_set_pos(arc, cx - r, cy - r);
    lv_arc_set_rotation(arc, 135);
    lv_arc_set_bg_angles(arc, (uint16_t)lroundf(a * 270), (uint16_t)lroundf(b * 270));
    lv_obj_set_style_arc_width(arc, w, LV_PART_MAIN);
    lv_obj_set_style_arc_color(arc, c(color), LV_PART_MAIN);
    lv_obj_set_style_arc_opa(arc, opa, LV_PART_MAIN);
    lv_obj_set_style_arc_rounded(arc, rounded, LV_PART_MAIN);
    lv_obj_set_style_arc_width(arc, 0, LV_PART_INDICATOR);
    return arc;
}
void gaugePoint(lv_coord_t cx, lv_coord_t cy, float r, float frac, lv_coord_t *x, lv_coord_t *y) {
    const float rad = (135.0f + 270.0f * frac) * 3.14159265f / 180.0f;
    *x = (lv_coord_t)lroundf(cx + r * cosf(rad));
    *y = (lv_coord_t)lroundf(cy + r * sinf(rad));
}

// ---------------------------------------------------------------- mock state

enum Mode { BIKE, EBIKE, CAR };
enum State { RIDING, PAUSED, NOFIX };

struct Scene {
    Mode mode;
    State state;
    float speed, maxSpeed, avgSpeed, distanceKm, limit;  // limit 0 = no overspeed zone
    const char *clock, *rideTime;
};

const char *modeName(Mode m) { return m == BIKE ? "自行车" : m == EBIKE ? "电动车" : "汽车"; }
const char *modeIcon(Mode m) { return m == BIKE ? SYM_BIKE : m == EBIKE ? SYM_BOLT : SYM_CAR; }
float modeMax(Mode m) { return m == CAR ? 160.0f : 50.0f; }

// ---------------------------------------------------------------- frame (same as ui.cpp buildFrame)

lv_obj_t *buildFrame(const Scene &s, const char *hint, bool showTime) {
    lv_obj_t *scr = lv_obj_create(nullptr);
    lv_obj_clear_flag(scr, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_style(scr, &stScreen, 0);

    text(scr, 10, 7, LV_SYMBOL_GPS, &ui_font_14, theme::kAccent);
    text(scr, 28, 6, s.mode == CAR ? "驾驶" : "骑行", &ui_font_14, theme::kText);
    if (showTime) field(scr, 98, 9, 60, LV_TEXT_ALIGN_RIGHT, &lv_font_montserrat_12, theme::kText2, s.clock);

    const bool fixed = s.state != NOFIX;
    const uint32_t chipColor = fixed ? theme::kOk : theme::kAmber;
    lv_obj_t *chip = box(scr, 164, 5, 68, 20);
    lv_obj_set_style_radius(chip, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(chip, c(theme::kSurfaceHi), 0);
    lv_obj_set_style_bg_opa(chip, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(chip, c(theme::kBorder), 0);
    lv_obj_set_style_border_width(chip, 1, 0);
    dot(chip, 8, 6, 6, chipColor);
    field(chip, 16, 1, 48, LV_TEXT_ALIGN_CENTER, &ui_font_12, chipColor, fixed ? "3D定位" : "未定位");

    lv_obj_t *line = box(scr, 8, 30, 224, 1);
    lv_obj_set_style_bg_color(line, c(theme::kAccent), 0);
    lv_obj_set_style_bg_grad_color(line, c(theme::kBgTop), 0);
    lv_obj_set_style_bg_grad_dir(line, LV_GRAD_DIR_HOR, 0);
    lv_obj_set_style_bg_opa(line, LV_OPA_COVER, 0);

    // Five page dots now: RIDE is assumed to be the first page after INIT.
    lv_coord_t x = 10;
    for (uint8_t i = 0; i < 5; i++) {
        const bool active = i == 0;
        lv_obj_t *d = box(scr, x, 308, active ? 14 : 4, 4);
        lv_obj_set_style_radius(d, 2, 0);
        lv_obj_set_style_bg_color(d, c(active ? theme::kAccent : theme::kText3), 0);
        lv_obj_set_style_bg_opa(d, LV_OPA_COVER, 0);
        x += (active ? 14 : 4) + 5;
    }
    field(scr, 62, 302, 170, LV_TEXT_ALIGN_RIGHT, &ui_font_12, theme::kText2, hint);
    return scr;
}

void loadScreen(lv_obj_t *scr) {
    lv_obj_t *old = lv_scr_act();
    lv_scr_load(scr);
    if (old && old != scr) lv_obj_del(old);
}

// Value + small unit, right-aligned so that the whole group ends at xEnd.
void valueWithUnit(lv_obj_t *p, lv_coord_t xEnd, lv_coord_t y, const char *value, const lv_font_t *font,
                   uint32_t color, const char *unit, lv_coord_t unitDy) {
    lv_coord_t uw = unit ? textWidth(unit, &lv_font_montserrat_12) + 3 : 0;
    lv_coord_t vw = textWidth(value, font);
    text(p, xEnd - uw - vw, y, value, font, color);
    if (unit) text(p, xEnd - uw + 3, y + unitDy, unit, &lv_font_montserrat_12, theme::kText3);
}

// ---------------------------------------------------------------- variant A: ring gauge + 2x2 tiles

void buildGauge(const Scene &s) {
    const bool riding = s.state == RIDING, nofix = s.state == NOFIX;
    const bool over = riding && s.limit > 0 && s.speed > s.limit;
    lv_obj_t *scr = buildFrame(s, riding || nofix ? "K2 暂停计时 · 长按切换模式" : "K2 开始计时 · 双击清零", false);

    constexpr lv_coord_t cx = 120, cy = 118, r = 82, w = 10;
    const float max = modeMax(s.mode);
    const float frac = nofix ? 0 : fminf(s.speed / max, 1.0f);
    const uint32_t valueColor = over ? theme::kErr : theme::kAccent;

    // Ring: track, optional overspeed zone, glow + value, max-speed marker
    ring(scr, cx, cy, r, w, 0, 1, theme::kSurfaceHi, LV_OPA_COVER, true);
    if (s.limit > 0) ring(scr, cx, cy, r, w, s.limit / max, 1, theme::kErr, LV_OPA_30, false);
    if (frac > 0.01f) {
        ring(scr, cx, cy, r + 4, w + 8, 0, frac, valueColor, LV_OPA_10, true);
        ring(scr, cx, cy, r, w, 0, frac, valueColor, LV_OPA_COVER, true);
    }
    // Ticks inside the ring
    const uint8_t steps = s.mode == CAR ? 8 : 5;
    for (uint8_t i = 0; i <= steps; i++) {
        lv_coord_t x, y;
        gaugePoint(cx, cy, r - 16, (float)i / steps, &x, &y);
        dot(scr, x - 1, y - 1, 3, theme::kText3);
    }
    if (!nofix && s.maxSpeed > 0) {
        lv_coord_t x, y;
        gaugePoint(cx, cy, r - w / 2, fminf(s.maxSpeed / max, 1.0f), &x, &y);
        lv_obj_t *m = dot(scr, x - 5, y - 5, 10, theme::kAmber);
        lv_obj_set_style_border_color(m, c(theme::kBgTop), 0);
        lv_obj_set_style_border_width(m, 2, 0);
    }

    // Mode pill
    char modeText[32];
    snprintf(modeText, sizeof(modeText), "%s %s", modeIcon(s.mode), modeName(s.mode));
    pill(scr, cx - 34, 62, 68, modeText, theme::kAccent, true);

    // Speed number: integer at 64px, one decimal at 28px (car: integer only)
    char ip[8], dp[8] = "";
    const uint32_t numColor = nofix || s.state == PAUSED ? theme::kText3 : over ? theme::kErr : theme::kText;
    if (nofix) snprintf(ip, sizeof(ip), "--");
    else if (s.mode == CAR) snprintf(ip, sizeof(ip), "%d", (int)lroundf(s.speed));
    else {
        const int t = (int)lroundf(s.speed * 10);
        snprintf(ip, sizeof(ip), "%d", t / 10);
        snprintf(dp, sizeof(dp), ".%d", t % 10);
    }
    const lv_font_t *fi = &mock_font_64, *fd = &lv_font_montserrat_28;
    const lv_coord_t wi = textWidth(ip, fi), wd = dp[0] ? textWidth(dp, fd) : 0;
    const lv_coord_t x0 = cx - (wi + wd) / 2, baseline = 146;
    text(scr, x0, baseline - (fi->line_height - fi->base_line), ip, fi, numColor);
    if (dp[0]) text(scr, x0 + wi, baseline - (fd->line_height - fd->base_line) + 2, dp, fd, numColor);
    field(scr, 0, 151, W, LV_TEXT_ALIGN_CENTER, &lv_font_montserrat_14, over ? theme::kErr : theme::kAccent, "km/h");

    // Scale ends and the line between them
    lv_coord_t ex, ey;
    gaugePoint(cx, cy, r - w / 2, 0, &ex, &ey);
    field(scr, ex - 20, ey + 8, 40, LV_TEXT_ALIGN_CENTER, &lv_font_montserrat_10, theme::kText3, "0");
    gaugePoint(cx, cy, r - w / 2, 1, &ex, &ey);
    field(scr, ex - 20, ey + 8, 40, LV_TEXT_ALIGN_CENTER, &lv_font_montserrat_10, theme::kText3,
          s.mode == CAR ? "160" : "50");
    char mid[48];
    uint32_t midColor = theme::kText2;
    if (nofix) {
        snprintf(mid, sizeof(mid), "等待定位");
        midColor = theme::kAmber;
    } else if (s.state == PAUSED) {
        snprintf(mid, sizeof(mid), SYM_PAUSE " 已暂停");
        midColor = theme::kAmber;
    } else if (over) {
        snprintf(mid, sizeof(mid), "超速 限速 %d", (int)s.limit);
        midColor = theme::kErr;
    } else
        snprintf(mid, sizeof(mid), "最高 %.1f", s.maxSpeed);
    lv_obj_t *midLabel = field(scr, 60, 176, 120, LV_TEXT_ALIGN_CENTER, &ui_font_12, midColor, mid);
    if (!nofix && s.state == RIDING && !over) {
        // amber dot before "max" to link it with the ring marker
        const lv_coord_t tw = textWidth(mid, &ui_font_12);
        dot(scr, 120 - tw / 2 - 10, 182, 6, theme::kAmber);
    }
    (void)midLabel;

    // 2x2 tiles
    struct Tile {
        const char *icon, *name, *value, *unit;
        uint32_t iconColor;
    };
    char dist[16], avg[16];
    snprintf(dist, sizeof(dist), s.distanceKm < 100 ? "%.2f" : "%.1f", s.distanceKm);
    if (nofix && s.distanceKm == 0) snprintf(dist, sizeof(dist), "0.00");
    snprintf(avg, sizeof(avg), "%.1f", s.avgSpeed);
    const Tile tiles[4] = {
        {SYM_CLOCK, "时间", s.clock, nullptr, theme::kAccent},
        {s.state == PAUSED ? SYM_PAUSE : SYM_PLAY, "用时", s.rideTime, nullptr,
         s.state == PAUSED ? theme::kAmber : theme::kOk},
        {SYM_PIN, "距离", dist, "km", theme::kAccent},
        {nullptr, "平均", avg, "km/h", theme::kAccent},
    };
    for (uint8_t i = 0; i < 4; i++) {
        lv_obj_t *t = card(scr, 8 + (i % 2) * 114, 198 + (i / 2) * 50, 110, 46);
        lv_coord_t lx = 9;
        if (tiles[i].icon) {
            text(t, 9, 4, tiles[i].icon, &ui_font_12, tiles[i].iconColor);
            lx = 25;
        } else {
            dot(t, 10, 10, 6, theme::kAccent);
            lx = 21;
        }
        text(t, lx, 4, tiles[i].name, &ui_font_12, theme::kText2);
        const uint32_t vc = (i == 1 && s.state == PAUSED) ? theme::kAmber : theme::kText;
        if (tiles[i].unit) {
            text(t, 9, 20, tiles[i].value, &lv_font_montserrat_20, vc);
            field(t, 50, 6, 52, LV_TEXT_ALIGN_RIGHT, &lv_font_montserrat_10, theme::kText3, tiles[i].unit);
        } else
            text(t, 9, 20, tiles[i].value, &lv_font_montserrat_20, vc);
    }
    loadScreen(scr);
}

// ---------------------------------------------------------------- variant B: big digits + list

void buildBig(const Scene &s) {
    const bool riding = s.state == RIDING, nofix = s.state == NOFIX;
    const bool over = riding && s.limit > 0 && s.speed > s.limit;
    lv_obj_t *scr = buildFrame(s, "K2 暂停计时 · 长按切换模式", false);

    // Hero card
    lv_obj_t *hero = card(scr, 8, 36, 224, 124);
    text(hero, 12, 6, "当前速度", &ui_font_12, theme::kText2);
    char modeText[32];
    snprintf(modeText, sizeof(modeText), "%s %s", modeIcon(s.mode), modeName(s.mode));
    pill(hero, 146, 5, 68, modeText, theme::kAccent, true);
    if (nofix) text(hero, 68, 6, "等待定位", &ui_font_12, theme::kAmber);

    char sp[12];
    if (nofix) snprintf(sp, sizeof(sp), "--.-");
    else if (s.mode == CAR) snprintf(sp, sizeof(sp), "%d", (int)lroundf(s.speed));
    else snprintf(sp, sizeof(sp), "%.1f", s.speed);
    const uint32_t numColor = nofix ? theme::kText3 : over ? theme::kErr : theme::kText;
    const lv_font_t *f = &mock_font_80;
    const lv_coord_t baseline = 86;
    field(hero, 4, baseline - (f->line_height - f->base_line), 166, LV_TEXT_ALIGN_RIGHT, f, numColor, sp);
    text(hero, 174, 66, "km/h", &lv_font_montserrat_14, over ? theme::kErr : theme::kAccent);

    // Speed bar with max marker and optional limit zone
    const float max = modeMax(s.mode);
    lv_obj_t *track = box(hero, 12, 94, 200, 6);
    lv_obj_set_style_radius(track, 3, 0);
    lv_obj_set_style_bg_color(track, c(theme::kSurfaceHi), 0);
    lv_obj_set_style_bg_opa(track, LV_OPA_COVER, 0);
    if (s.limit > 0) {
        const lv_coord_t lx = (lv_coord_t)(200 * s.limit / max);
        lv_obj_t *zone = box(hero, 12 + lx, 94, 200 - lx, 6);
        lv_obj_set_style_radius(zone, 3, 0);
        lv_obj_set_style_bg_color(zone, c(theme::kErr), 0);
        lv_obj_set_style_bg_opa(zone, LV_OPA_30, 0);
    }
    if (!nofix) {
        const lv_coord_t vw = (lv_coord_t)(200 * fminf(s.speed / max, 1.0f));
        lv_obj_t *val = box(hero, 12, 94, vw, 6);
        lv_obj_set_style_radius(val, 3, 0);
        lv_obj_set_style_bg_color(val, c(over ? theme::kErr : theme::kAccent), 0);
        lv_obj_set_style_bg_grad_color(val, c(over ? theme::kAmber : theme::kOk), 0);
        lv_obj_set_style_bg_grad_dir(val, LV_GRAD_DIR_HOR, 0);
        lv_obj_set_style_bg_opa(val, LV_OPA_COVER, 0);
        const lv_coord_t mx = (lv_coord_t)(200 * fminf(s.maxSpeed / max, 1.0f));
        lv_obj_t *m = box(hero, 12 + mx - 1, 91, 3, 12);
        lv_obj_set_style_radius(m, 1, 0);
        lv_obj_set_style_bg_color(m, c(theme::kAmber), 0);
        lv_obj_set_style_bg_opa(m, LV_OPA_COVER, 0);
    }
    char stat[48];
    snprintf(stat, sizeof(stat), "超速 限速 %d", (int)s.limit);
    if (!nofix) {
        char avg[24], mx[24];
        snprintf(avg, sizeof(avg), "平均 %.1f", s.avgSpeed);
        snprintf(mx, sizeof(mx), "最高 %.1f", s.maxSpeed);
        field(hero, 12, 102, 120, LV_TEXT_ALIGN_LEFT, &ui_font_12, over ? theme::kErr : theme::kText2,
              over ? stat : avg);
        lv_obj_t *mxLabel = field(hero, 100, 102, 112, LV_TEXT_ALIGN_RIGHT, &ui_font_12, theme::kText2, mx);
        (void)mxLabel;
        dot(hero, 212 - textWidth(mx, &ui_font_12) - 10, 108, 6, theme::kAmber);
    }

    // List card: clock / distance / ride time
    lv_obj_t *list = card(scr, 8, 166, 224, 128);
    char dist[16];
    snprintf(dist, sizeof(dist), s.distanceKm < 100 ? "%.2f" : "%.1f", s.distanceKm);
    struct Row {
        const char *icon, *name, *value, *unit;
        uint32_t iconColor, valueColor;
    } rows[3] = {
        {SYM_CLOCK, "时间", s.clock, nullptr, theme::kAccent, theme::kText},
        {SYM_PIN, "距离", dist, "km", theme::kAccent, theme::kText},
        {s.state == PAUSED ? SYM_PAUSE : SYM_PLAY, "用时", s.rideTime, nullptr,
         s.state == PAUSED ? theme::kAmber : theme::kOk, s.state == PAUSED ? theme::kAmber : theme::kText},
    };
    for (uint8_t i = 0; i < 3; i++) {
        const lv_coord_t y = 2 + i * 42;
        text(list, 12, y + 13, rows[i].icon, &ui_font_14, rows[i].iconColor);
        text(list, 32, y + 12, rows[i].name, &ui_font_14, theme::kText2);
        valueWithUnit(list, 212, y + 5, rows[i].value, &lv_font_montserrat_28, rows[i].valueColor, rows[i].unit, 14);
        if (i < 2) {
            lv_obj_t *rule = box(list, 10, y + 41, 202, 1);
            lv_obj_set_style_bg_color(rule, c(theme::kBorder), 0);
            lv_obj_set_style_bg_opa(rule, LV_OPA_COVER, 0);
        }
    }
    loadScreen(scr);
}

// ---------------------------------------------------------------- output

void flush(lv_disp_drv_t *drv, const lv_area_t *a, lv_color_t *px) {
    for (int y = a->y1; y <= a->y2; y++)
        for (int x = a->x1; x <= a->x2; x++) {
            const uint16_t v = (px++)->full;
            frame[y * W + x] = LV_COLOR_16_SWAP ? (uint16_t)((v >> 8) | (v << 8)) : v;
        }
    lv_disp_flush_ready(drv);
}

void shot(const char *dir, const char *name) {
    lv_obj_invalidate(lv_scr_act());
    lv_refr_now(nullptr);
    char path[512];
    snprintf(path, sizeof(path), "%s/%s.ppm", dir, name);
    FILE *f = fopen(path, "wb");
    if (!f) return;
    fprintf(f, "P6\n%d %d\n255\n", W, H);
    for (int i = 0; i < W * H; i++) {
        const uint16_t v = frame[i];
        const uint8_t rgb[3] = {(uint8_t)(((v >> 11) & 0x1F) * 255 / 31), (uint8_t)(((v >> 5) & 0x3F) * 255 / 63),
                                (uint8_t)((v & 0x1F) * 255 / 31)};
        fwrite(rgb, 1, 3, f);
    }
    fclose(f);
}

}  // namespace

int main(int argc, char **argv) {
    const char *out = argc > 1 ? argv[1] : ".";
    lv_init();
    static lv_color_t buf[W * H];
    static lv_disp_draw_buf_t draw;
    lv_disp_draw_buf_init(&draw, buf, nullptr, W * H);
    static lv_disp_drv_t drv;
    lv_disp_drv_init(&drv);
    drv.hor_res = W;
    drv.ver_res = H;
    drv.flush_cb = flush;
    drv.draw_buf = &draw;
    lv_disp_drv_register(&drv);

    lv_style_init(&stScreen);
    lv_style_set_bg_color(&stScreen, c(theme::kBgTop));
    lv_style_set_bg_grad_color(&stScreen, c(theme::kBgBottom));
    lv_style_set_bg_grad_dir(&stScreen, LV_GRAD_DIR_VER);
    lv_style_set_bg_dither_mode(&stScreen, LV_DITHER_ORDERED);
    lv_style_set_bg_opa(&stScreen, LV_OPA_COVER);
    lv_style_set_text_color(&stScreen, c(theme::kText));
    lv_style_set_text_font(&stScreen, &ui_font_12);
    lv_style_init(&stCard);
    lv_style_set_bg_color(&stCard, c(theme::kSurface));
    lv_style_set_bg_grad_color(&stCard, c(0x0C1526));
    lv_style_set_bg_grad_dir(&stCard, LV_GRAD_DIR_VER);
    lv_style_set_bg_dither_mode(&stCard, LV_DITHER_ORDERED);
    lv_style_set_bg_opa(&stCard, LV_OPA_COVER);
    lv_style_set_border_color(&stCard, c(theme::kBorder));
    lv_style_set_border_width(&stCard, 1);
    lv_style_set_radius(&stCard, 10);

    const Scene bike{BIKE, RIDING, 23.6f, 32.5f, 18.4f, 12.56f, 0, "08:32:15", "00:42:15"};
    const Scene ebikeOver{EBIKE, RIDING, 27.3f, 28.1f, 21.7f, 8.43f, 25, "08:32:15", "00:23:40"};
    const Scene car{CAR, RIDING, 86.0f, 112.0f, 54.2f, 128.4f, 0, "08:32:15", "02:21:05"};
    const Scene paused{BIKE, PAUSED, 0.0f, 32.5f, 18.4f, 12.56f, 0, "08:32:15", "00:42:15"};
    const Scene nofix{BIKE, NOFIX, 0, 0, 0, 0, 0, "--:--:--", "00:00:00"};

    buildGauge(bike);
    shot(out, "A1_gauge_bike");
    buildGauge(ebikeOver);
    shot(out, "A2_gauge_ebike_overspeed");
    buildGauge(car);
    shot(out, "A3_gauge_car");
    buildGauge(paused);
    shot(out, "A4_gauge_paused");
    buildGauge(nofix);
    shot(out, "A5_gauge_nofix");
    buildBig(bike);
    shot(out, "B1_big_bike");
    buildBig(ebikeOver);
    shot(out, "B2_big_ebike_overspeed");
    buildBig(car);
    shot(out, "B3_big_car");
    buildBig(nofix);
    shot(out, "B4_big_nofix");
    return 0;
}
