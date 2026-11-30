/*
 * ui.cpp
 * GPSDash user interface (LVGL 8). Layout follows aidlc-docs/UI美化设计方案.md
 * (RIDE page: aidlc-docs/骑行页面.md):
 * shared status bar (0-30), page content (34-296), footer (298-320).
 * All coordinates are absolute screen pixels on the 240x320 portrait panel.
 */
#include "ui.h"

#include <lvgl.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>

#include "ui_text.h"
#include "ui_theme.h"

using theme::c;

namespace {

constexpr lv_coord_t kW = 240;
constexpr uint32_t kUiPeriodMs = 250;
constexpr uint8_t kSatRows = 8;
constexpr lv_coord_t kSkyCx = 120, kSkyCy = 150, kSkyR = 84;  // must match img_sky
// RIDE speed gauge: 270 degree ring, 0 at the lower left
constexpr lv_coord_t kGaugeCx = 120, kGaugeCy = 118, kGaugeR = 82, kGaugeW = 10;
constexpr lv_coord_t kGaugeBaseline = 146;  // baseline of the speed digits
constexpr float kKmhToMph = 0.621371f;

lv_style_t stScreen, stCard;

// Widgets of the shared frame
lv_obj_t *content, *chipDot, *chipLabel, *timeLabel, *hintLabel;
const char *const *hints = nullptr;
uint8_t hintCount = 0, hintIndex = 0;
uint32_t lastUiMs = 0;
// Page whose widgets are in Refs; set by uiShowPage() so building and
// refreshing never depend on when the caller updates the global `page`.
Page shownPage = INIT;

// Widgets of the current page. Reset whenever a page is built.
struct Refs {
    // INIT
    lv_obj_t *initDot[5], *initValue[5], *initBar, *initElapsed;
    // MAIN
    lv_obj_t *speed, *unit, *waitTag, *maxSpeed, *avgSpeed, *chartSpeed, *chartAlt, *pause[2];
    lv_obj_t *trip, *altitude, *satsUsed, *hdop, *stale, *latName, *latValue, *lonName, *lonValue;
    int32_t speedTenths;
    // SATELLITES
    // RIDE
    lv_obj_t *rideGlow, *rideArc, *rideMaxDot, *rideInt, *rideDec, *rideUnit, *rideStateDot, *rideState;
    lv_obj_t *rideTile[4], *rideTimeIcon;
    float rideScale;  // gauge full scale in the display unit
    bool rideLive;
    lv_obj_t *tile[4], *filterLabel, *rowTag[kSatRows], *rowPrn[kSatRows], *rowBar[kSatRows], *rowValue[kSatRows];
    lv_obj_t *more, *empty;
    // SKY
    lv_obj_t *skyDot[MAX_SATS], *skyPrn[MAX_SATS], *skyInfo, *skyEmpty;
    bool skyShown[MAX_SATS];
    // RAW
    lv_obj_t *rawTile[3], *rawChip[5], *rawChipLabel[5], *liveDot, *liveLabel, *rawBody;
};
Refs ui;

// Last valid position, shown greyed out after the fix is lost.
double lastLat = NAN, lastLon = NAN;

// ---------------------------------------------------------------- helpers

lv_obj_t *box(lv_obj_t *parent, lv_coord_t x, lv_coord_t y, lv_coord_t w, lv_coord_t h) {
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_clear_flag(o, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    return o;
}

lv_obj_t *card(lv_obj_t *parent, lv_coord_t x, lv_coord_t y, lv_coord_t w, lv_coord_t h) {
    lv_obj_t *o = box(parent, x, y, w, h);
    lv_obj_add_style(o, &stCard, 0);
    return o;
}

lv_obj_t *dot(lv_obj_t *parent, lv_coord_t x, lv_coord_t y, lv_coord_t size, uint32_t color) {
    lv_obj_t *o = box(parent, x, y, size, size);
    lv_obj_set_style_radius(o, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(o, c(color), 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    return o;
}

lv_obj_t *text(lv_obj_t *parent, lv_coord_t x, lv_coord_t y, const char *s, const lv_font_t *font, uint32_t color) {
    lv_obj_t *o = lv_label_create(parent);
    lv_label_set_text(o, s);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_style_text_font(o, font, 0);
    lv_obj_set_style_text_color(o, c(color), 0);
    return o;
}

// Fixed-width label with aligned text, for values whose width changes.
lv_obj_t *field(lv_obj_t *parent, lv_coord_t x, lv_coord_t y, lv_coord_t w, lv_text_align_t align, const lv_font_t *font,
                uint32_t color) {
    lv_obj_t *o = text(parent, x, y, "", font, color);
    lv_obj_set_width(o, w);
    lv_label_set_long_mode(o, LV_LABEL_LONG_CLIP);
    lv_obj_set_style_text_align(o, align, 0);
    return o;
}

void setColor(lv_obj_t *label, uint32_t color) { lv_obj_set_style_text_color(label, c(color), 0); }

void opaAnimCb(void *obj, int32_t v) { lv_obj_set_style_opa(static_cast<lv_obj_t *>(obj), v, 0); }

// Endless breathing / blinking of a small status dot.
void breathe(lv_obj_t *obj, uint32_t periodMs) {
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, obj);
    lv_anim_set_exec_cb(&a, opaAnimCb);
    lv_anim_set_values(&a, LV_OPA_COVER, LV_OPA_20);
    lv_anim_set_time(&a, periodMs / 2);
    lv_anim_set_playback_time(&a, periodMs / 2);
    lv_anim_set_repeat_count(&a, LV_ANIM_REPEAT_INFINITE);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_in_out);
    lv_anim_start(&a);
}

void fadeIn(lv_obj_t *obj, uint32_t timeMs) {
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, obj);
    lv_anim_set_exec_cb(&a, opaAnimCb);
    lv_anim_set_values(&a, LV_OPA_TRANSP, LV_OPA_COVER);
    lv_anim_set_time(&a, timeMs);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
    lv_anim_start(&a);
}

uint8_t countVisible(bool usedOnly) {
    uint8_t n = 0;
    for (uint8_t i = 0; i < satCount; i++) {
        const Sat &s = sats[i];
        if (!s.valid) continue;
        if (filter == GPS && s.cons != CONS_GPS) continue;
        if (filter == BDS && s.cons != CONS_BDS) continue;
        if (usedOnly && !s.inUse) continue;
        n++;
    }
    return n;
}

const char *filterName() { return filter == GPS ? txt::kFilterGps : filter == BDS ? txt::kFilterBds : txt::kFilterAll; }

bool dataTimedOut() { return nmeaCount > 0 && lastGpsMs == 0; }

lv_obj_t *makeBar(lv_obj_t *parent, lv_coord_t x, lv_coord_t y, lv_coord_t w, lv_coord_t h, int32_t max) {
    lv_obj_t *bar = lv_bar_create(parent);
    lv_obj_clear_flag(bar, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_pos(bar, x, y);
    lv_obj_set_size(bar, w, h);
    lv_bar_set_range(bar, 0, max);
    lv_obj_set_style_radius(bar, h / 2, LV_PART_MAIN);
    lv_obj_set_style_radius(bar, h / 2, LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(bar, c(theme::kSurfaceHi), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_color(bar, c(theme::kAccent), LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_set_style_anim_time(bar, 400, LV_PART_MAIN);
    return bar;
}

// Line chart with a fading area fill below the line (lv_example_chart_2 approach).
void chartAreaCb(lv_event_t *e) {
    lv_obj_t *obj = lv_event_get_target(e);
    lv_obj_draw_part_dsc_t *dsc = lv_event_get_draw_part_dsc(e);
    if (dsc->part != LV_PART_ITEMS || !dsc->p1 || !dsc->p2) return;

    lv_draw_mask_line_param_t lineMask;
    lv_draw_mask_line_points_init(&lineMask, dsc->p1->x, dsc->p1->y, dsc->p2->x, dsc->p2->y,
                                  LV_DRAW_MASK_LINE_SIDE_BOTTOM);
    const int16_t lineMaskId = lv_draw_mask_add(&lineMask, nullptr);
    lv_draw_mask_fade_param_t fadeMask;
    lv_draw_mask_fade_init(&fadeMask, &obj->coords, LV_OPA_COVER, obj->coords.y1, LV_OPA_TRANSP, obj->coords.y2);
    const int16_t fadeMaskId = lv_draw_mask_add(&fadeMask, nullptr);

    lv_draw_rect_dsc_t rect;
    lv_draw_rect_dsc_init(&rect);
    rect.bg_opa = LV_OPA_40;
    rect.bg_color = dsc->line_dsc->color;
    lv_area_t a;
    a.x1 = dsc->p1->x;
    a.x2 = dsc->p2->x - 1;
    a.y1 = LV_MIN(dsc->p1->y, dsc->p2->y);
    a.y2 = obj->coords.y2;
    lv_draw_rect(dsc->draw_ctx, &rect, &a);

    lv_draw_mask_free_param(&lineMask);
    lv_draw_mask_free_param(&fadeMask);
    lv_draw_mask_remove_id(lineMaskId);
    lv_draw_mask_remove_id(fadeMaskId);
}

lv_obj_t *makeChart(lv_obj_t *parent, lv_coord_t x, lv_coord_t y, lv_coord_t w, lv_coord_t h, uint32_t color) {
    lv_obj_t *chart = lv_chart_create(parent);
    lv_obj_clear_flag(chart, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_pos(chart, x, y);
    lv_obj_set_size(chart, w, h);
    lv_chart_set_type(chart, LV_CHART_TYPE_LINE);
    lv_chart_set_point_count(chart, HIST_LEN);
    lv_chart_set_div_line_count(chart, 0, 0);
    lv_obj_set_style_line_width(chart, 2, LV_PART_ITEMS);
    lv_obj_set_style_line_rounded(chart, true, LV_PART_ITEMS);
    lv_obj_set_style_size(chart, 0, LV_PART_INDICATOR);
    lv_chart_add_series(chart, c(color), LV_CHART_AXIS_PRIMARY_Y);
    lv_obj_add_event_cb(chart, chartAreaCb, LV_EVENT_DRAW_PART_BEGIN, nullptr);
    return chart;
}

// Copy the history ring buffer into the chart, oldest to newest and right-aligned so
// new samples enter at the right, then fit the Y range. lv_coord_t is 16-bit, so
// speed is stored x10 and altitude in whole metres.
void fillChart(lv_obj_t *chart, const float *values, float scale, bool altitude) {
    lv_chart_series_t *s = lv_chart_get_series_next(chart, nullptr);
    if (!s) return;
    float lo = INFINITY, hi = -INFINITY;
    const uint8_t empty = HIST_LEN - histN;
    for (uint8_t slot = 0; slot < HIST_LEN; slot++) {
        lv_coord_t v = LV_CHART_POINT_NONE;
        if (slot >= empty) {
            const float value = values[(histAt + slot) % HIST_LEN];  // histAt - histN + (slot - empty)
            if (isfinite(value)) {
                v = (lv_coord_t)lroundf(value * scale);
                lo = std::min(lo, value);
                hi = std::max(hi, value);
            }
        }
        lv_chart_set_value_by_id(chart, s, slot, v);
    }

    lv_coord_t minY = 0, maxY = 100;
    if (isfinite(lo)) {
        if (altitude) {
            const float pad = std::max(2.0f, (hi - lo) * 0.25f);
            minY = (lv_coord_t)floorf((lo - pad) * scale);
            maxY = (lv_coord_t)ceilf((hi + pad) * scale);
        } else {
            maxY = (lv_coord_t)ceilf(std::max(10.0f, hi * 1.25f) * scale);
        }
    }
    lv_chart_set_range(chart, LV_CHART_AXIS_PRIMARY_Y, minY, maxY);
    lv_chart_refresh(chart);
}

void speedAnimCb(void *obj, int32_t v) {
    ui.speedTenths = v;
    lv_label_set_text_fmt(static_cast<lv_obj_t *>(obj), "%ld.%ld", (long)(v / 10), (long)(v % 10));
}

// Local time (NMEA UTC + UTC_OFFSET_MINUTES) as hh:mm:ss, or dashes without a valid time.
void formatLocalTime(char *buf, size_t size) {
    if (!timeValid) {
        snprintf(buf, size, "--:--:--");
        return;
    }
    constexpr int kDayMinutes = 24 * 60;
    const int local = ((hh * 60 + mm + UTC_OFFSET_MINUTES) % kDayMinutes + kDayMinutes) % kDayMinutes;
    snprintf(buf, size, "%02d:%02d:%02u", local / 60, local % 60, (unsigned)ss);
}

lv_coord_t textWidth(const char *s, const lv_font_t *font) {
    lv_point_t size;
    lv_txt_get_size(&size, s, font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    return size.x;
}

// One ring segment of the RIDE gauge; the span is set with setGaugeSpan().
lv_obj_t *gaugeArc(lv_obj_t *parent, lv_coord_t r, lv_coord_t w, uint32_t color, lv_opa_t opa, bool rounded) {
    lv_obj_t *arc = lv_arc_create(parent);
    lv_obj_remove_style(arc, nullptr, LV_PART_KNOB);
    lv_obj_clear_flag(arc, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(arc, r * 2, r * 2);
    lv_obj_set_pos(arc, kGaugeCx - r, kGaugeCy - r);
    lv_arc_set_rotation(arc, 135);
    lv_arc_set_bg_angles(arc, 0, 270);
    lv_obj_set_style_arc_width(arc, w, LV_PART_MAIN);
    lv_obj_set_style_arc_color(arc, c(color), LV_PART_MAIN);
    lv_obj_set_style_arc_opa(arc, opa, LV_PART_MAIN);
    lv_obj_set_style_arc_rounded(arc, rounded, LV_PART_MAIN);
    lv_obj_set_style_arc_width(arc, 0, LV_PART_INDICATOR);
    return arc;
}

// Show the gauge segment from fraction `from` to `to` (0..1 of the 270 degrees).
void setGaugeSpan(lv_obj_t *arc, float from, float to) {
    lv_arc_set_bg_angles(arc, (uint16_t)lroundf(from * 270), (uint16_t)lroundf(to * 270));
}

void gaugePoint(float r, float frac, lv_coord_t *x, lv_coord_t *y) {
    const float rad = (135.0f + 270.0f * frac) * (float)M_PI / 180.0f;
    *x = kGaugeCx + (lv_coord_t)lroundf(r * cosf(rad));
    *y = kGaugeCy + (lv_coord_t)lroundf(r * sinf(rad));
}

// Speed digits and value arc of the RIDE page. tenths is in the display unit.
// Bicycle / e-bike: 64 px integer + 28 px decimal; car: integer only.
void rideShowSpeed(int32_t tenths) {
    char whole[8], decimal[4] = "";
    if (!ui.rideLive) snprintf(whole, sizeof(whole), "--");
    else if (rideMode == RIDE_CAR) snprintf(whole, sizeof(whole), "%ld", (long)((tenths + 5) / 10));
    else {
        snprintf(whole, sizeof(whole), "%ld", (long)(tenths / 10));
        snprintf(decimal, sizeof(decimal), ".%ld", (long)(tenths % 10));
    }
    lv_label_set_text(ui.rideInt, whole);
    lv_label_set_text(ui.rideDec, decimal);
    const lv_font_t *fi = &ui_font_num_64, *fd = &lv_font_montserrat_28;
    const lv_coord_t wi = textWidth(whole, fi), wd = decimal[0] ? textWidth(decimal, fd) : 0;
    const lv_coord_t x = kGaugeCx - (wi + wd) / 2;
    lv_obj_set_pos(ui.rideInt, x, kGaugeBaseline - (fi->line_height - fi->base_line));
    lv_obj_set_pos(ui.rideDec, x + wi, kGaugeBaseline - (fd->line_height - fd->base_line) + 2);

    const float frac = ui.rideLive ? std::min(tenths / 10.0f / ui.rideScale, 1.0f) : 0.0f;
    if (frac < 0.005f) {
        lv_obj_add_flag(ui.rideArc, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(ui.rideGlow, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    lv_obj_clear_flag(ui.rideArc, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(ui.rideGlow, LV_OBJ_FLAG_HIDDEN);
    setGaugeSpan(ui.rideArc, 0, frac);
    setGaugeSpan(ui.rideGlow, 0, frac);
}

void rideSpeedAnimCb(void *, int32_t v) {
    ui.speedTenths = v;
    rideShowSpeed(v);
}

// ---------------------------------------------------------------- frame

void hintTimerCb(lv_timer_t *) {
    if (!hintLabel || hintCount < 2) return;
    hintIndex = (hintIndex + 1) % hintCount;
    lv_label_set_text(hintLabel, hints[hintIndex]);
    fadeIn(hintLabel, 300);
}

void contentAnimCb(void *obj, int32_t v) {
    lv_obj_t *o = static_cast<lv_obj_t *>(obj);
    lv_obj_set_style_opa(o, v, 0);
    lv_obj_set_style_translate_y(o, (LV_OPA_COVER - v) * 8 / LV_OPA_COVER, 0);
}

// Builds the screen with status bar and footer, returns the content layer.
lv_obj_t *buildFrame(const char *title, const char *const *pageHints, uint8_t pageHintCount) {
    lv_obj_t *scr = lv_obj_create(nullptr);
    lv_obj_clear_flag(scr, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_style(scr, &stScreen, 0);

    // Status bar: icon + page title / time / fix chip
    text(scr, 10, 7, LV_SYMBOL_GPS, &ui_font_14, theme::kAccent);
    lv_obj_t *titleLabel = text(scr, 28, 6, title, &ui_font_14, theme::kText);
    if (shownPage == INIT) lv_obj_set_style_text_letter_space(titleLabel, 2, 0);
    timeLabel = field(scr, 98, 9, 60, LV_TEXT_ALIGN_RIGHT, &lv_font_montserrat_12, theme::kText2);
    // INIT: the brand title needs the width. RIDE: the clock is a large tile in the content.
    if (shownPage == INIT || shownPage == RIDE) lv_obj_add_flag(timeLabel, LV_OBJ_FLAG_HIDDEN);

    lv_obj_t *chip = box(scr, 164, 5, 68, 20);
    lv_obj_set_style_radius(chip, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(chip, c(theme::kSurfaceHi), 0);
    lv_obj_set_style_bg_opa(chip, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(chip, c(theme::kBorder), 0);
    lv_obj_set_style_border_width(chip, 1, 0);
    chipDot = dot(chip, 8, 6, 6, theme::kAmber);
    chipLabel = field(chip, 16, 1, 48, LV_TEXT_ALIGN_CENTER, &ui_font_12, theme::kAmber);
    breathe(chipDot, 1800);

    // Accent hairline fading out to the right
    lv_obj_t *line = box(scr, 8, 30, 224, 1);
    lv_obj_set_style_bg_color(line, c(theme::kAccent), 0);
    lv_obj_set_style_bg_grad_color(line, c(theme::kBgTop), 0);
    lv_obj_set_style_bg_grad_dir(line, LV_GRAD_DIR_HOR, 0);
    lv_obj_set_style_bg_opa(line, LV_OPA_COVER, 0);

    // Footer: page indicator (RIDE..RAW) and rotating key hints
    if (shownPage != INIT) {
        lv_coord_t x = 10;
        for (uint8_t p = RIDE; p <= RAW; p++) {
            const bool active = p == shownPage;
            lv_obj_t *d = box(scr, x, 308, active ? 14 : 4, 4);
            lv_obj_set_style_radius(d, 2, 0);
            lv_obj_set_style_bg_color(d, c(active ? theme::kAccent : theme::kText3), 0);
            lv_obj_set_style_bg_opa(d, LV_OPA_COVER, 0);
            x += (active ? 14 : 4) + 5;
        }
    }
    hints = pageHints;
    hintCount = pageHintCount;
    hintIndex = 0;
    hintLabel = field(scr, 62, 302, 170, LV_TEXT_ALIGN_RIGHT, &ui_font_12, theme::kText2);
    lv_label_set_text(hintLabel, hints[0]);

    // Content layer: full-screen transparent object so children use screen coordinates.
    lv_obj_t *layer = box(scr, 0, 0, kW, 320);
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, layer);
    lv_anim_set_exec_cb(&a, contentAnimCb);
    lv_anim_set_values(&a, LV_OPA_TRANSP, LV_OPA_COVER);
    lv_anim_set_time(&a, 220);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
    lv_anim_start(&a);
    contentAnimCb(layer, LV_OPA_TRANSP);
    return layer;
}

// ---------------------------------------------------------------- page builders

void pulseAnimCb(void *obj, int32_t v) {
    lv_obj_t *ring = static_cast<lv_obj_t *>(obj);
    const lv_coord_t size = 72 + v * 64 / 1000;
    lv_obj_set_pos(ring, 120 - size / 2, 104 - size / 2);
    lv_obj_set_size(ring, size, size);
    lv_obj_set_style_border_opa(ring, (lv_opa_t)(170 * (1000 - v) / 1000), 0);
}

void buildInit() {
    static const char *const pageHints[] = {txt::kHintSkip};
    content = buildFrame("GPSDASH", pageHints, 1);

    // Hero: faint globe, two expanding pulse rings, spinner arc and the satellite emblem
    lv_obj_t *globe = lv_img_create(content);
    lv_img_set_src(globe, &img_globe);
    lv_obj_set_style_img_opa(globe, LV_OPA_70, 0);
    lv_obj_set_pos(globe, 120 - img_globe.header.w / 2, 104 - img_globe.header.h / 2);

    for (uint8_t i = 0; i < 2; i++) {
        lv_obj_t *ring = box(content, 0, 0, 72, 72);
        lv_obj_set_style_radius(ring, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_border_color(ring, c(theme::kAccent), 0);
        lv_obj_set_style_border_width(ring, 1, 0);
        lv_anim_t a;
        lv_anim_init(&a);
        lv_anim_set_var(&a, ring);
        lv_anim_set_exec_cb(&a, pulseAnimCb);
        lv_anim_set_values(&a, 0, 1000);
        lv_anim_set_time(&a, 2400);
        lv_anim_set_delay(&a, i * 1200);
        lv_anim_set_repeat_count(&a, LV_ANIM_REPEAT_INFINITE);
        lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
        lv_anim_start(&a);
        pulseAnimCb(ring, 1000);  // invisible until its first cycle starts
    }

    lv_obj_t *spinner = lv_spinner_create(content, 1600, 75);
    lv_obj_clear_flag(spinner, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(spinner, 92, 92);
    lv_obj_set_pos(spinner, 120 - 46, 104 - 46);
    lv_obj_set_style_arc_width(spinner, 2, LV_PART_MAIN);
    lv_obj_set_style_arc_color(spinner, c(theme::kBorder), LV_PART_MAIN);
    lv_obj_set_style_arc_width(spinner, 3, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(spinner, c(theme::kAccent), LV_PART_INDICATOR);
    lv_obj_set_style_arc_rounded(spinner, true, LV_PART_INDICATOR);

    lv_obj_t *logo = lv_img_create(content);
    lv_img_set_src(logo, &img_logo);
    lv_obj_set_pos(logo, 120 - img_logo.header.w / 2, 104 - img_logo.header.h / 2);

    lv_obj_t *subtitle = field(content, 0, 172, kW, LV_TEXT_ALIGN_CENTER, &ui_font_14, theme::kText2);
    lv_label_set_text(subtitle, txt::kSubtitle);
    lv_obj_set_style_text_letter_space(subtitle, 2, 0);

    // System check list
    lv_obj_t *list = card(content, 12, 200, 216, 92);
    static const char *const rows[] = {txt::kRowSystem, txt::kRowUart, txt::kRowNmea, txt::kRowSats, txt::kRowFix};
    for (uint8_t i = 0; i < 5; i++) {
        const lv_coord_t y = 6 + i * 16;
        text(list, 12, y, rows[i], &ui_font_12, theme::kText2);
        ui.initValue[i] = field(list, 110, y, 80, LV_TEXT_ALIGN_RIGHT, &ui_font_12, theme::kAmber);
        ui.initDot[i] = dot(list, 196, y + 6, 6, theme::kAmber);
    }

    // Progress hairline above the footer, elapsed time in the footer
    ui.initBar = makeBar(content, 12, 294, 216, 2, 100);
    lv_obj_set_style_anim_time(ui.initBar, 600, LV_PART_MAIN);
    lv_obj_set_style_bg_grad_color(ui.initBar, c(theme::kOk), LV_PART_INDICATOR);
    lv_obj_set_style_bg_grad_dir(ui.initBar, LV_GRAD_DIR_HOR, LV_PART_INDICATOR);
    ui.initElapsed = text(content, 12, 302, "", &ui_font_12, theme::kText3);
}

void buildRide() {
    static const char *const pageHints[] = {txt::kHintPage, txt::kHintRideTimer, txt::kHintRideMode};
    content = buildFrame(rideMode == RIDE_CAR ? txt::kPageDrive : txt::kPageRide, pageHints, 3);
    const float k = unitMph ? kKmhToMph : 1.0f;
    const bool car = rideMode == RIDE_CAR;
    ui.rideScale = car ? 160.0f : 50.0f;

    // Ring: track, e-bike limit zone, glow + value arc, ticks, max-speed marker
    gaugeArc(content, kGaugeR, kGaugeW, theme::kSurfaceHi, LV_OPA_COVER, true);
    if (rideMode == RIDE_EBIKE) {
        lv_obj_t *zone = gaugeArc(content, kGaugeR, kGaugeW, theme::kErr, LV_OPA_30, false);
        setGaugeSpan(zone, std::min(EBIKE_SPEED_LIMIT_KMH * k / ui.rideScale, 1.0f), 1);
    }
    ui.rideGlow = gaugeArc(content, kGaugeR + 4, kGaugeW + 8, theme::kAccent, LV_OPA_10, true);
    ui.rideArc = gaugeArc(content, kGaugeR, kGaugeW, theme::kAccent, LV_OPA_COVER, true);
    const uint8_t steps = car ? 8 : 5;  // every 20 / every 10
    for (uint8_t i = 0; i <= steps; i++) {
        lv_coord_t x, y;
        gaugePoint(kGaugeR - 16, (float)i / steps, &x, &y);
        dot(content, x - 1, y - 1, 3, theme::kText3);
    }
    ui.rideMaxDot = dot(content, 0, 0, 10, theme::kAmber);
    lv_obj_set_style_border_color(ui.rideMaxDot, c(theme::kBgTop), 0);
    lv_obj_set_style_border_width(ui.rideMaxDot, 2, 0);

    // Mode pill
    char modeText[32];
    snprintf(modeText, sizeof(modeText), "%s %s",
             car ? UI_SYMBOL_CAR : rideMode == RIDE_EBIKE ? UI_SYMBOL_BOLT : UI_SYMBOL_BIKE,
             car ? txt::kModeCar : rideMode == RIDE_EBIKE ? txt::kModeEbike : txt::kModeBike);
    lv_obj_t *modePill = box(content, kGaugeCx - 34, 62, 68, 19);
    lv_obj_set_style_radius(modePill, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(modePill, c(theme::kAccent), 0);
    lv_obj_set_style_bg_opa(modePill, LV_OPA_20, 0);
    lv_obj_set_style_border_color(modePill, c(theme::kAccent), 0);
    lv_obj_set_style_border_width(modePill, 1, 0);
    lv_label_set_text(field(modePill, 0, 1, 68, LV_TEXT_ALIGN_CENTER, &ui_font_12, theme::kAccent), modeText);

    // Speed, unit, scale ends and the state line between them
    ui.rideInt = text(content, 0, 0, "", &ui_font_num_64, theme::kText);
    ui.rideDec = text(content, 0, 0, "", &lv_font_montserrat_28, theme::kText);
    ui.rideUnit = field(content, 0, 151, kW, LV_TEXT_ALIGN_CENTER, &lv_font_montserrat_14, theme::kAccent);
    lv_label_set_text(ui.rideUnit, unitMph ? "mph" : "km/h");
    lv_coord_t ex, ey;
    gaugePoint(kGaugeR - kGaugeW / 2, 0, &ex, &ey);
    lv_label_set_text(field(content, ex - 20, ey + 8, 40, LV_TEXT_ALIGN_CENTER, &lv_font_montserrat_10, theme::kText3),
                      "0");
    gaugePoint(kGaugeR - kGaugeW / 2, 1, &ex, &ey);
    lv_label_set_text(field(content, ex - 20, ey + 8, 40, LV_TEXT_ALIGN_CENTER, &lv_font_montserrat_10, theme::kText3),
                      car ? "160" : "50");
    ui.rideStateDot = dot(content, 0, 182, 6, theme::kAmber);
    ui.rideState = field(content, 60, 176, 120, LV_TEXT_ALIGN_CENTER, &ui_font_12, theme::kText2);

    // 2x2 tiles: clock / ride time / distance / average
    static const char *const names[] = {txt::kClock, txt::kRideTime, txt::kDistance, txt::kAvg};
    static const char *const icons[] = {UI_SYMBOL_CLOCK, LV_SYMBOL_PLAY, UI_SYMBOL_PIN, nullptr};
    const char *const units[] = {nullptr, nullptr, "km", unitMph ? "mph" : "km/h"};
    for (uint8_t i = 0; i < 4; i++) {
        lv_obj_t *tile = card(content, 8 + (i % 2) * 114, 198 + (i / 2) * 50, 110, 46);
        lv_obj_t *icon = nullptr;
        if (icons[i]) icon = text(tile, 9, 4, icons[i], &ui_font_12, i == 1 ? theme::kOk : theme::kAccent);
        else dot(tile, 10, 10, 6, theme::kAccent);
        text(tile, icons[i] ? 25 : 21, 4, names[i], &ui_font_12, theme::kText2);
        if (units[i])
            lv_label_set_text(field(tile, 50, 6, 52, LV_TEXT_ALIGN_RIGHT, &lv_font_montserrat_10, theme::kText3),
                              units[i]);
        ui.rideTile[i] = text(tile, 9, 20, "", &lv_font_montserrat_20, theme::kText);
        if (i == 1) ui.rideTimeIcon = icon;
    }
    ui.speedTenths = 0;
    ui.rideLive = false;
    rideShowSpeed(0);  // "--" until refreshRide() sees a fix
}

void buildMain() {
    static const char *const pageHints[] = {txt::kHintPage, txt::kHintMainCurve, txt::kHintMainUnit};
    content = buildFrame(txt::kPageMain, pageHints, 3);

    // Hero speed card
    lv_obj_t *hero = card(content, 8, 38, 224, 82);
    lv_obj_t *contour = lv_img_create(hero);
    lv_img_set_src(contour, &img_contour);
    lv_obj_align(contour, LV_ALIGN_RIGHT_MID, 0, 0);
    text(hero, 12, 7, txt::kSpeed, &ui_font_12, theme::kText2);
    ui.waitTag = text(hero, 68, 7, txt::kWaitFix, &ui_font_12, theme::kAmber);
    ui.speed = field(hero, 4, 24, 116, LV_TEXT_ALIGN_RIGHT, &lv_font_montserrat_48, theme::kText);
    ui.unit = text(hero, 124, 52, "", &lv_font_montserrat_12, theme::kAccent);
    lv_obj_t *sep = box(hero, 150, 12, 1, 58);
    lv_obj_set_style_bg_color(sep, c(theme::kBorder), 0);
    lv_obj_set_style_bg_opa(sep, LV_OPA_COVER, 0);
    text(hero, 160, 7, txt::kMax, &ui_font_12, theme::kText2);
    ui.maxSpeed = text(hero, 160, 22, "", &lv_font_montserrat_16, theme::kText);
    text(hero, 160, 42, txt::kAvg, &ui_font_12, theme::kText2);
    ui.avgSpeed = text(hero, 160, 57, "", &lv_font_montserrat_16, theme::kText);
    ui.speedTenths = 0;

    // Trend cards
    static const char *const trendNames[] = {txt::kSpeedTrend, txt::kAltTrend};
    static const uint32_t trendColors[] = {theme::kAccent, theme::kAmber};
    for (uint8_t i = 0; i < 2; i++) {
        lv_obj_t *trend = card(content, 8 + i * 114, 126, 110, 54);
        dot(trend, 9, 10, 6, trendColors[i]);
        text(trend, 20, 4, trendNames[i], &ui_font_12, theme::kText2);
        ui.pause[i] = text(trend, 92, 4, LV_SYMBOL_PAUSE, &ui_font_12, theme::kAmber);
        lv_obj_t *chart = makeChart(trend, 6, 24, 98, 26, trendColors[i]);
        (i == 0 ? ui.chartSpeed : ui.chartAlt) = chart;
    }

    // Metric tiles: trip / altitude / satellites used/visible
    static const char *const tileNames[] = {txt::kTrip, txt::kAltitude, txt::kSatellites};
    static const char *const tileUnits[] = {"km", "m", ""};
    lv_obj_t **tileValues[] = {&ui.trip, &ui.altitude, &ui.satsUsed};
    for (uint8_t i = 0; i < 3; i++) {
        lv_obj_t *tile = card(content, 8 + i * 76, 186, 72, 46);
        text(tile, 8, 4, tileNames[i], &ui_font_12, theme::kText2);
        lv_label_set_text(field(tile, 30, 7, 34, LV_TEXT_ALIGN_RIGHT, &lv_font_montserrat_10, theme::kText3), tileUnits[i]);
        *tileValues[i] = text(tile, 8, 22, "", &lv_font_montserrat_16, theme::kText);
        lv_label_set_recolor(*tileValues[i], true);
    }

    // Position card
    lv_obj_t *pos = card(content, 8, 238, 224, 56);
    text(pos, 10, 4, txt::kPosition, &ui_font_12, theme::kText2);
    ui.stale = text(pos, 42, 4, txt::kStale, &ui_font_12, theme::kAmber);
    ui.hdop = field(pos, 112, 6, 102, LV_TEXT_ALIGN_RIGHT, &lv_font_montserrat_12, theme::kText2);
    ui.latName = text(pos, 10, 21, "", &ui_font_12, theme::kText2);
    ui.latValue = text(pos, 42, 19, "", &ui_font_14, theme::kText);
    ui.lonName = text(pos, 10, 37, "", &ui_font_12, theme::kText2);
    ui.lonValue = text(pos, 42, 35, "", &ui_font_14, theme::kText);
}

void buildSatellites() {
    static const char *const pageHints[] = {txt::kHintPage, txt::kHintConstellation, txt::kLegendBars};
    content = buildFrame(txt::kPageSats, pageHints, 3);

    static const char *const names[] = {txt::kVisible, txt::kUsed, txt::kFixMode, "HDOP"};
    for (uint8_t i = 0; i < 4; i++) {
        lv_obj_t *tile = card(content, 8 + i * 57, 38, 53, 50);
        lv_obj_t *name = field(tile, 0, 5, 53, LV_TEXT_ALIGN_CENTER, &ui_font_12, theme::kText2);
        lv_label_set_text(name, names[i]);
        ui.tile[i] = field(tile, 0, 23, 53, LV_TEXT_ALIGN_CENTER, &lv_font_montserrat_20, theme::kText);
    }

    text(content, 10, 95, txt::kSignal, &ui_font_12, theme::kText);
    text(content, 62, 98, "C/N0 dB-Hz", &lv_font_montserrat_10, theme::kText3);
    lv_obj_t *pill = box(content, 184, 94, 48, 19);
    lv_obj_set_style_radius(pill, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(pill, c(theme::kAccent), 0);
    lv_obj_set_style_bg_opa(pill, LV_OPA_20, 0);
    lv_obj_set_style_border_color(pill, c(theme::kAccent), 0);
    lv_obj_set_style_border_width(pill, 1, 0);
    ui.filterLabel = field(pill, 0, 1, 48, LV_TEXT_ALIGN_CENTER, &ui_font_12, theme::kAccent);

    lv_obj_t *list = card(content, 8, 118, 224, 176);
    for (uint8_t i = 0; i < kSatRows; i++) {
        const lv_coord_t y = 7 + i * 18;
        ui.rowTag[i] = text(list, 10, y + 1, "", &lv_font_montserrat_10, theme::kText3);
        ui.rowPrn[i] = text(list, 40, y, "", &lv_font_montserrat_12, theme::kText);
        ui.rowBar[i] = makeBar(list, 70, y + 4, 118, 6, 55);
        ui.rowValue[i] = field(list, 190, y, 24, LV_TEXT_ALIGN_RIGHT, &lv_font_montserrat_12, theme::kText);
    }
    ui.more = text(list, 10, 152, "", &ui_font_12, theme::kText3);
    ui.empty = field(list, 0, 70, 224, LV_TEXT_ALIGN_CENTER, &ui_font_14, theme::kText3);
}

void buildSky() {
    static const char *const pageHints[] = {txt::kHintPage, txt::kHintConstellation, txt::kLegendDots};
    content = buildFrame(txt::kPageSky, pageHints, 3);

    lv_obj_t *disc = lv_img_create(content);
    lv_img_set_src(disc, &img_sky);
    lv_obj_set_pos(disc, kSkyCx - img_sky.header.w / 2, kSkyCy - img_sky.header.h / 2);

    text(content, kSkyCx - 7, 36, txt::kDirN, &ui_font_14, theme::kAccent);
    text(content, kSkyCx - 7, 246, txt::kDirS, &ui_font_14, theme::kText2);
    text(content, 6, kSkyCy - 10, txt::kDirW, &ui_font_14, theme::kText2);
    text(content, 220, kSkyCy - 10, txt::kDirE, &ui_font_14, theme::kText2);

    ui.skyEmpty = field(content, 0, kSkyCy + 14, kW, LV_TEXT_ALIGN_CENTER, &ui_font_12, theme::kText3);

    for (uint8_t i = 0; i < MAX_SATS; i++) {
        ui.skyDot[i] = dot(content, 0, 0, 10, theme::kAccent);
        ui.skyPrn[i] = text(content, 0, 0, "", &lv_font_montserrat_10, theme::kText2);
        lv_obj_add_flag(ui.skyDot[i], LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(ui.skyPrn[i], LV_OBJ_FLAG_HIDDEN);
        ui.skyShown[i] = false;
    }

    lv_obj_t *info = box(content, 30, 272, 180, 22);
    lv_obj_set_style_radius(info, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(info, c(theme::kSurface), 0);
    lv_obj_set_style_bg_opa(info, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(info, c(theme::kBorder), 0);
    lv_obj_set_style_border_width(info, 1, 0);
    ui.skyInfo = field(info, 0, 3, 180, LV_TEXT_ALIGN_CENTER, &ui_font_12, theme::kText);
}

void buildRaw() {
    static const char *const pageHints[] = {txt::kHintPage, txt::kHintRawPause, txt::kHintRawClear};
    content = buildFrame(txt::kPageRaw, pageHints, 3);

    static const char *const names[] = {txt::kRx, txt::kSentences, txt::kErrors};
    for (uint8_t i = 0; i < 3; i++) {
        lv_obj_t *tile = card(content, 8 + i * 76, 38, 72, 44);
        text(tile, 8, 4, names[i], &ui_font_12, theme::kText2);
        ui.rawTile[i] = text(tile, 8, 21, "", &lv_font_montserrat_16, theme::kText);
    }

    text(content, 10, 91, txt::kFilter, &ui_font_12, theme::kText2);
    static const char *const chipNames[] = {txt::kFilterAll, "GGA", "RMC", "GSA", "GSV"};
    for (uint8_t i = 0; i < 5; i++) {
        lv_obj_t *chipObj = box(content, 40 + i * 38, 90, 36, 19);
        lv_obj_set_style_radius(chipObj, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_color(chipObj, c(theme::kAccent), 0);
        lv_obj_set_style_border_color(chipObj, c(theme::kAccent), 0);
        ui.rawChip[i] = chipObj;
        ui.rawChipLabel[i] = field(chipObj, 0, 1, 36, LV_TEXT_ALIGN_CENTER, &ui_font_12, theme::kText3);
        lv_label_set_text(ui.rawChipLabel[i], chipNames[i]);
    }

    lv_obj_t *term = card(content, 8, 114, 224, 180);
    ui.liveDot = dot(term, 11, 10, 6, theme::kOk);
    breathe(ui.liveDot, 1000);
    ui.liveLabel = text(term, 22, 4, "", &ui_font_12, theme::kOk);
    char uart[24];
    snprintf(uart, sizeof(uart), "UART %lu 8N1", (unsigned long)GPS_BAUD);
    lv_label_set_text(field(term, 100, 7, 114, LV_TEXT_ALIGN_RIGHT, &lv_font_montserrat_10, theme::kText3), uart);
    lv_obj_t *rule = box(term, 8, 24, 208, 1);
    lv_obj_set_style_bg_color(rule, c(theme::kBorder), 0);
    lv_obj_set_style_bg_opa(rule, LV_OPA_COVER, 0);

    // Lines never wrap: the label grows to its content and the clip box cuts it off.
    lv_obj_t *clip = box(term, 8, 29, 208, 146);
    ui.rawBody = text(clip, 0, 0, "", &lv_font_montserrat_10, theme::kText2);
    lv_label_set_recolor(ui.rawBody, true);
    lv_obj_set_style_text_line_space(ui.rawBody, 1, 0);
}

// ---------------------------------------------------------------- page refresh

void refreshFrame() {
    uint32_t color = theme::kAmber;
    const char *status = txt::kNoFix;
    if (fix) {
        color = theme::kOk;
        status = mode == 3 ? txt::kFix3d : mode == 2 ? txt::kFix2d : txt::kFixOk;
    } else if (dataTimedOut()) {
        color = theme::kErr;
        status = txt::kTimeout;
    }
    lv_label_set_text(chipLabel, status);
    setColor(chipLabel, color);
    lv_obj_set_style_bg_color(chipDot, c(color), 0);

    char clock[12];
    formatLocalTime(clock, sizeof(clock));
    lv_label_set_text(timeLabel, clock);
}

void refreshInit() {
    const uint8_t visible = countVisible(false);
    char buf[24];
    struct RowState {
        const char *text;
        uint32_t color;
    } rows[5] = {
        {txt::kReady, theme::kOk},
        {txt::kReady, theme::kOk},
        {nmeaCount ? txt::kReceiving : txt::kWaiting, nmeaCount ? theme::kAccent : theme::kAmber},
        {visible ? buf : txt::kSearching, visible ? theme::kAccent : theme::kAmber},
        {fix ? txt::kLocked : txt::kWaiting, fix ? theme::kOk : theme::kAmber},
    };
    snprintf(buf, sizeof(buf), txt::kSatCountFmt, (unsigned)visible);
    for (uint8_t i = 0; i < 5; i++) {
        lv_label_set_text(ui.initValue[i], rows[i].text);
        setColor(ui.initValue[i], rows[i].color);
        lv_obj_set_style_bg_color(ui.initDot[i], c(rows[i].color), 0);
    }
    lv_bar_set_value(ui.initBar, 40 + (nmeaCount ? 30 : 0) + (visible ? 15 : 0) + (fix ? 15 : 0), LV_ANIM_ON);

    const unsigned long seconds = (lv_tick_get() - startMs) / 1000;
    lv_label_set_text_fmt(ui.initElapsed, txt::kElapsedFmt, seconds / 60, seconds % 60);
}

void refreshRide() {
    const float k = unitMph ? kKmhToMph : 1.0f;
    const bool live = fix && isfinite(speed);
    const bool over = live && rideMode == RIDE_EBIKE && speed > EBIKE_SPEED_LIMIT_KMH;
    if (live != ui.rideLive) {
        ui.rideLive = live;
        lv_anim_del(ui.rideInt, rideSpeedAnimCb);
        rideShowSpeed(ui.speedTenths);
    }

    // Speed with the same short tween as MAIN
    if (live) {
        const int32_t target = (int32_t)lroundf(speed * k * 10);
        if (target != ui.speedTenths && !lv_anim_get(ui.rideInt, rideSpeedAnimCb)) {
            lv_anim_t a;
            lv_anim_init(&a);
            lv_anim_set_var(&a, ui.rideInt);
            lv_anim_set_exec_cb(&a, rideSpeedAnimCb);
            lv_anim_set_values(&a, ui.speedTenths, target);
            lv_anim_set_time(&a, 400);
            lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
            lv_anim_start(&a);
        }
    } else if (ui.speedTenths != 0) {
        ui.speedTenths = 0;
        rideShowSpeed(0);
    }

    const uint32_t numColor = !live || ridePaused ? theme::kText3 : over ? theme::kErr : theme::kText;
    setColor(ui.rideInt, numColor);
    setColor(ui.rideDec, numColor);
    setColor(ui.rideUnit, over ? theme::kErr : theme::kAccent);
    lv_obj_set_style_arc_color(ui.rideArc, c(over ? theme::kErr : theme::kAccent), LV_PART_MAIN);
    lv_obj_set_style_arc_color(ui.rideGlow, c(over ? theme::kErr : theme::kAccent), LV_PART_MAIN);

    if (live && rideMaxSpeed > 0) {
        lv_coord_t x, y;
        gaugePoint(kGaugeR - kGaugeW / 2, std::min(rideMaxSpeed * k / ui.rideScale, 1.0f), &x, &y);
        lv_obj_set_pos(ui.rideMaxDot, x - 5, y - 5);
        lv_obj_clear_flag(ui.rideMaxDot, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(ui.rideMaxDot, LV_OBJ_FLAG_HIDDEN);
    }

    // State line: waiting for fix > paused > overspeed > max speed
    char state[40];
    uint32_t stateColor = theme::kAmber;
    bool showDot = false;
    if (!live) snprintf(state, sizeof(state), "%s", txt::kWaitFix);
    else if (ridePaused) snprintf(state, sizeof(state), LV_SYMBOL_PAUSE " %s", txt::kPaused);
    else if (over) {
        snprintf(state, sizeof(state), txt::kOverSpeedFmt, (int)lroundf(EBIKE_SPEED_LIMIT_KMH * k));
        stateColor = theme::kErr;
    } else {
        snprintf(state, sizeof(state), "%s %.1f", txt::kMax, rideMaxSpeed * k);
        stateColor = theme::kText2;
        showDot = true;
    }
    lv_label_set_text(ui.rideState, state);
    setColor(ui.rideState, stateColor);
    if (showDot) {
        lv_obj_set_x(ui.rideStateDot, kGaugeCx - textWidth(state, &ui_font_12) / 2 - 10);
        lv_obj_clear_flag(ui.rideStateDot, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(ui.rideStateDot, LV_OBJ_FLAG_HIDDEN);
    }

    // Tiles
    char clock[12];
    formatLocalTime(clock, sizeof(clock));
    lv_label_set_text(ui.rideTile[0], clock);
    const unsigned long secs = rideMovingMs / 1000;
    lv_label_set_text_fmt(ui.rideTile[1], "%02lu:%02lu:%02lu", secs / 3600, secs / 60 % 60, secs % 60);
    setColor(ui.rideTile[1], ridePaused ? theme::kAmber : theme::kText);
    lv_label_set_text(ui.rideTimeIcon, ridePaused ? LV_SYMBOL_PAUSE : LV_SYMBOL_PLAY);
    setColor(ui.rideTimeIcon, ridePaused ? theme::kAmber : theme::kOk);
    lv_label_set_text_fmt(ui.rideTile[2], rideDistanceKm < 100 ? "%.2f" : "%.1f", rideDistanceKm);
    // Moving average: distance over the time spent moving, stops excluded
    const double hours = rideMovingMs / 3600000.0;
    lv_label_set_text_fmt(ui.rideTile[3], "%.1f", hours > 0 ? rideDistanceKm / hours * k : 0.0);
}

void refreshMain() {
    const float k = unitMph ? kKmhToMph : 1.0f;

    // Speed with a short tween between readings
    if (fix && isfinite(speed)) {
        const int32_t target = (int32_t)lroundf(speed * k * 10);
        if (target != ui.speedTenths && !lv_anim_get(ui.speed, speedAnimCb)) {
            lv_anim_t a;
            lv_anim_init(&a);
            lv_anim_set_var(&a, ui.speed);
            lv_anim_set_exec_cb(&a, speedAnimCb);
            lv_anim_set_values(&a, ui.speedTenths, target);
            lv_anim_set_time(&a, 400);
            lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
            lv_anim_start(&a);
        } else if (!lv_anim_get(ui.speed, speedAnimCb)) {
            speedAnimCb(ui.speed, target);
        }
        lv_obj_add_flag(ui.waitTag, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_anim_del(ui.speed, speedAnimCb);
        ui.speedTenths = 0;
        lv_label_set_text(ui.speed, "--.-");
        lv_obj_clear_flag(ui.waitTag, LV_OBJ_FLAG_HIDDEN);
    }
    lv_label_set_text(ui.unit, unitMph ? "mph" : "km/h");
    lv_label_set_text_fmt(ui.maxSpeed, "%.1f", maxSpeed * k);
    lv_label_set_text_fmt(ui.avgSpeed, "%.1f", speedN ? speedSum / speedN * k : 0.0);

    for (lv_obj_t *icon : ui.pause) {
        if (curvePaused) lv_obj_clear_flag(icon, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(icon, LV_OBJ_FLAG_HIDDEN);
    }
    fillChart(ui.chartSpeed, speedHist, 10.0f, false);
    fillChart(ui.chartAlt, altHist, 1.0f, true);

    lv_label_set_text_fmt(ui.trip, distanceKm < 100 ? "%.2f" : "%.1f", distanceKm);
    if (fix && isfinite(alt)) lv_label_set_text_fmt(ui.altitude, "%.1f", alt);
    else lv_label_set_text(ui.altitude, "--.-");
    lv_label_set_text_fmt(ui.satsUsed, "%02u#4A5B78 /#%02u", (unsigned)used, (unsigned)countVisible(false));

    if (isfinite(hdop) && hdop > 0) lv_label_set_text_fmt(ui.hdop, "HDOP  %.1f", hdop);
    else lv_label_set_text(ui.hdop, "HDOP  --");

    // Position: live while fixed, otherwise the last valid value marked as stale
    if (fix && isfinite(lat) && isfinite(lon)) {
        lastLat = lat;
        lastLon = lon;
    }
    const bool live = fix && isfinite(lat) && isfinite(lon);
    if (live) lv_obj_add_flag(ui.stale, LV_OBJ_FLAG_HIDDEN);
    else if (isfinite(lastLat)) lv_obj_clear_flag(ui.stale, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(ui.stale, LV_OBJ_FLAG_HIDDEN);
    lv_label_set_text(ui.latName, isfinite(lastLat) && lastLat < 0 ? txt::kSouth : txt::kNorth);
    lv_label_set_text(ui.lonName, isfinite(lastLon) && lastLon < 0 ? txt::kWest : txt::kEast);
    if (isfinite(lastLat)) {
        lv_label_set_text_fmt(ui.latValue, "%.5f\xC2\xB0", fabs(lastLat));
        lv_label_set_text_fmt(ui.lonValue, "%.5f\xC2\xB0", fabs(lastLon));
    } else {
        lv_label_set_text(ui.latValue, "--.-----\xC2\xB0");
        lv_label_set_text(ui.lonValue, "---.-----\xC2\xB0");
    }
    setColor(ui.latValue, live ? theme::kText : theme::kText3);
    setColor(ui.lonValue, live ? theme::kText : theme::kText3);
}

void refreshSatellites() {
    // Visible satellites of the selected constellation, strongest first
    uint8_t order[MAX_SATS];
    uint8_t n = 0;
    for (uint8_t i = 0; i < satCount; i++) {
        const Sat &s = sats[i];
        if (!s.valid) continue;
        if (filter == GPS && s.cons != CONS_GPS) continue;
        if (filter == BDS && s.cons != CONS_BDS) continue;
        order[n++] = i;
    }
    std::sort(order, order + n, [](uint8_t a, uint8_t b) {
        if (sats[a].snr != sats[b].snr) return sats[a].snr > sats[b].snr;
        return sats[a].inUse && !sats[b].inUse;
    });

    const uint8_t usedCount = filter == ALL && used ? used : countVisible(true);
    lv_label_set_text_fmt(ui.tile[0], "%u", (unsigned)n);
    lv_label_set_text_fmt(ui.tile[1], "%u", (unsigned)usedCount);
    setColor(ui.tile[1], theme::kAccent);
    lv_label_set_text(ui.tile[2], fix ? (mode == 3 ? "3D" : mode == 2 ? "2D" : "OK") : "--");
    setColor(ui.tile[2], fix ? theme::kOk : theme::kText3);
    if (isfinite(hdop) && hdop > 0) lv_label_set_text_fmt(ui.tile[3], "%.1f", hdop);
    else lv_label_set_text(ui.tile[3], "--");
    lv_label_set_text(ui.filterLabel, filterName());

    for (uint8_t r = 0; r < kSatRows; r++) {
        lv_obj_t *objs[] = {ui.rowTag[r], ui.rowPrn[r], ui.rowBar[r], ui.rowValue[r]};
        if (r >= n) {
            for (lv_obj_t *o : objs) lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
            continue;
        }
        for (lv_obj_t *o : objs) lv_obj_clear_flag(o, LV_OBJ_FLAG_HIDDEN);
        const Sat &s = sats[order[r]];
        const uint32_t color = theme::kCons[s.cons < 7 ? s.cons : 0];
        lv_label_set_text(ui.rowTag[r], theme::kConsTag[s.cons < 7 ? s.cons : 0]);
        setColor(ui.rowTag[r], color);
        lv_label_set_text_fmt(ui.rowPrn[r], "%03u", (unsigned)s.id);
        setColor(ui.rowPrn[r], s.inUse ? theme::kText : theme::kText2);
        lv_obj_set_style_bg_color(ui.rowBar[r], c(color), LV_PART_INDICATOR);
        lv_obj_set_style_bg_opa(ui.rowBar[r], !s.snr ? LV_OPA_TRANSP : s.inUse ? LV_OPA_COVER : LV_OPA_40,
                                LV_PART_INDICATOR);
        lv_bar_set_value(ui.rowBar[r], std::min<int>(s.snr, 55), LV_ANIM_ON);
        if (s.snr) lv_label_set_text_fmt(ui.rowValue[r], "%u", (unsigned)s.snr);
        else lv_label_set_text(ui.rowValue[r], "--");
        setColor(ui.rowValue[r], s.inUse ? theme::kText : theme::kText2);
    }

    if (n > kSatRows) {
        lv_label_set_text_fmt(ui.more, txt::kMoreFmt, (unsigned)(n - kSatRows));
        lv_obj_clear_flag(ui.more, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(ui.more, LV_OBJ_FLAG_HIDDEN);
    }
    lv_label_set_text(ui.empty, n ? "" : (dataTimedOut() ? txt::kTimeout : txt::kNoSats));
}

void refreshSky() {
    uint8_t shown = 0;
    for (uint8_t i = 0; i < MAX_SATS; i++) {
        lv_obj_t *d = ui.skyDot[i];
        lv_obj_t *prn = ui.skyPrn[i];
        bool visible = i < satCount && sats[i].valid;
        if (visible && filter == GPS && sats[i].cons != CONS_GPS) visible = false;
        if (visible && filter == BDS && sats[i].cons != CONS_BDS) visible = false;
        if (!visible) {
            lv_obj_add_flag(d, LV_OBJ_FLAG_HIDDEN);
            lv_obj_add_flag(prn, LV_OBJ_FLAG_HIDDEN);
            ui.skyShown[i] = false;
            continue;
        }
        shown++;
        const Sat &s = sats[i];
        const uint32_t color = theme::kCons[s.cons < 7 ? s.cons : 0];
        // Requirement 8.4: r = R * (90 - E) / 90, x = cx + r sin(A), y = cy - r cos(A)
        const float r = kSkyR * (90 - s.el) / 90.0f;
        const float az = s.az * (float)M_PI / 180.0f;
        const lv_coord_t x = kSkyCx + (lv_coord_t)lroundf(r * sinf(az));
        const lv_coord_t y = kSkyCy - (lv_coord_t)lroundf(r * cosf(az));
        lv_obj_set_pos(d, x - 5, y - 5);
        lv_obj_set_pos(prn, x + 6, y - 13);
        lv_label_set_text_fmt(prn, "%u", (unsigned)s.id);
        if (s.inUse) {
            // Used: solid dot with a soft halo
            lv_obj_set_style_bg_color(d, c(color), 0);
            lv_obj_set_style_bg_opa(d, LV_OPA_COVER, 0);
            lv_obj_set_style_border_width(d, 0, 0);
            lv_obj_set_style_outline_color(d, c(color), 0);
            lv_obj_set_style_outline_width(d, 3, 0);
            lv_obj_set_style_outline_opa(d, LV_OPA_30, 0);
        } else {
            // Visible only: hollow ring
            lv_obj_set_style_bg_color(d, c(theme::kBgTop), 0);
            lv_obj_set_style_bg_opa(d, LV_OPA_COVER, 0);
            lv_obj_set_style_border_color(d, c(color), 0);
            lv_obj_set_style_border_width(d, 2, 0);
            lv_obj_set_style_outline_width(d, 0, 0);
        }
        if (!ui.skyShown[i]) {
            lv_obj_clear_flag(d, LV_OBJ_FLAG_HIDDEN);
            lv_obj_clear_flag(prn, LV_OBJ_FLAG_HIDDEN);
            fadeIn(d, 300);
            fadeIn(prn, 300);
            ui.skyShown[i] = true;
        }
    }

    if (shown) {
        lv_label_set_text(ui.skyEmpty, "");
    } else {
        lv_label_set_text(ui.skyEmpty, dataTimedOut() ? txt::kTimeout : txt::kNoSatsFound);
        setColor(ui.skyEmpty, dataTimedOut() ? theme::kErr : theme::kText3);
    }
    const uint8_t usedCount = filter == ALL && used ? used : countVisible(true);
    lv_label_set_text_fmt(ui.skyInfo, txt::kSkyInfoFmt, (unsigned)shown, (unsigned)usedCount, filterName());
}

void formatCount(lv_obj_t *label, uint32_t v) {
    if (v < 10000) lv_label_set_text_fmt(label, "%lu", (unsigned long)v);
    else if (v < 1000000) lv_label_set_text_fmt(label, "%.1fK", v / 1000.0);
    else lv_label_set_text_fmt(label, "%.2fM", v / 1000000.0);
}

void refreshRaw() {
    formatCount(ui.rawTile[0], rxBytes);
    formatCount(ui.rawTile[1], nmeaCount);
    formatCount(ui.rawTile[2], errCount);
    setColor(ui.rawTile[2], errCount ? theme::kErr : theme::kText);

    for (uint8_t i = 0; i < 5; i++) {
        const bool on = i == rawFilter;
        lv_obj_set_style_bg_opa(ui.rawChip[i], on ? LV_OPA_20 : LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(ui.rawChip[i], on ? 1 : 0, 0);
        setColor(ui.rawChipLabel[i], on ? theme::kAccent : theme::kText3);
    }

    if (rawPaused) {
        lv_obj_add_flag(ui.liveDot, LV_OBJ_FLAG_HIDDEN);
        lv_label_set_text(ui.liveLabel, LV_SYMBOL_PAUSE " ");
        lv_label_ins_text(ui.liveLabel, LV_LABEL_POS_LAST, txt::kPaused);
        lv_obj_set_x(ui.liveLabel, 10);
        setColor(ui.liveLabel, theme::kAmber);
        return;  // keep the frozen text on screen
    }
    lv_obj_clear_flag(ui.liveDot, LV_OBJ_FLAG_HIDDEN);
    lv_label_set_text(ui.liveLabel, txt::kLive);
    lv_obj_set_x(ui.liveLabel, 22);
    setColor(ui.liveLabel, theme::kOk);

    // Newest matching sentences, oldest at the top (auto-scroll look)
    static const char *const types[] = {nullptr, "GGA", "RMC", "GSA", "GSV"};
    constexpr uint8_t kVisibleLines = 12;
    uint8_t pick[kVisibleLines];
    uint8_t n = 0;
    for (uint8_t back = 1; back <= RAW_LINES && n < kVisibleLines; back++) {
        const uint8_t idx = (rawAt + RAW_LINES - back) % RAW_LINES;
        const char *line = rawLines[idx];
        if (!line[0]) continue;
        if (rawFilter && !strstr(line, types[rawFilter])) continue;
        pick[n++] = idx;
    }
    static char buf[kVisibleLines * (RAW_LINE_LEN + 16)];
    int pos = 0;
    buf[0] = 0;
    for (int8_t i = n - 1; i >= 0; i--) {
        const char *line = rawLines[pick[i]];
        // Colour the "$xxYYY" sentence tag by type
        uint32_t color = theme::kText;
        if (strstr(line, "GGA")) color = theme::kAccent;
        else if (strstr(line, "RMC")) color = theme::kOk;
        else if (strstr(line, "GSA")) color = theme::kAmber;
        else if (strstr(line, "GSV")) color = theme::kViolet;
        const char *comma = strchr(line, ',');
        const int tagLen = comma ? (int)(comma - line) : (int)strlen(line);
        pos += snprintf(buf + pos, sizeof(buf) - pos, "#%06lX %.*s#%s%s", (unsigned long)color, tagLen, line,
                        comma ? comma : "", i ? "\n" : "");
        if (pos >= (int)sizeof(buf)) break;
    }
    lv_label_set_text(ui.rawBody, buf);
}

void refreshPage() {
    refreshFrame();
    switch (shownPage) {
        case INIT: refreshInit(); break;
        case RIDE: refreshRide(); break;
        case MAIN: refreshMain(); break;
        case SATELLITES: refreshSatellites(); break;
        case SKY: refreshSky(); break;
        default: refreshRaw(); break;
    }
}

}  // namespace

// ---------------------------------------------------------------- public API

void uiInit() {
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

    lv_timer_create(hintTimerCb, 3000, nullptr);
}

void uiShowPage(Page p) {
    lv_obj_t *old = lv_scr_act();
    ui = Refs{};
    shownPage = p;
    switch (p) {
        case INIT: buildInit(); break;
        case RIDE: buildRide(); break;
        case MAIN: buildMain(); break;
        case SATELLITES: buildSatellites(); break;
        case SKY: buildSky(); break;
        default: buildRaw(); break;
    }
    lv_obj_t *scr = lv_obj_get_parent(content);
    refreshPage();
    lastUiMs = lv_tick_get();
    lv_scr_load(scr);
    if (old && old != scr) lv_obj_del_async(old);
}

void uiUpdate() {
    const uint32_t now = lv_tick_get();
    if (!content || now - lastUiMs < kUiPeriodMs) return;
    lastUiMs = now;
    refreshPage();
}
