/*
 * preview.cpp
 * Host-side (macOS/Linux) renderer for the GPSDash UI. Compiles the firmware's
 * ui.cpp, fonts and images against LVGL, feeds mock GPS data and writes each
 * page as a PPM screenshot. Not part of the firmware build.
 *
 * Usage: preview <out_dir>
 */
#include <lvgl.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "gps_state.h"
#include "ui.h"

// ---- Shared state normally owned by main.cpp ----
Sat sats[MAX_SATS];
uint8_t satCount = 0, used = 0, inView = 0, quality = 0, mode = 0;
float hdop = NAN, vdop = NAN, pdop = NAN, alt = NAN, speed = 0, course = NAN, maxSpeed = 0;
double lat = NAN, lon = NAN, distanceKm = 0, speedSum = 0;
uint32_t speedN = 0, rxBytes = 0, nmeaCount = 0, errCount = 0, startMs = 0, lastGpsMs = 0;
bool fix = false, timeValid = false, curvePaused = false, unitMph = false, rawPaused = false;
uint8_t hh = 0, mm = 0, ss = 0;
float speedHist[HIST_LEN], altHist[HIST_LEN];
uint8_t histAt = 0, histN = 0;
char rawLines[RAW_LINES][RAW_LINE_LEN];
uint8_t rawAt = 0;
Page page = INIT;
Filter filter = ALL;
uint8_t rawFilter = 0;
uint8_t rideMode = RIDE_BIKE;
bool ridePaused = false;
uint32_t rideMovingMs = 0;
double rideDistanceKm = 0;
float rideMaxSpeed = 0;

static constexpr int W = 240, H = 320;
static uint16_t frame[W * H];

static void flush(lv_disp_drv_t *drv, const lv_area_t *a, lv_color_t *px) {
    for (int y = a->y1; y <= a->y2; y++)
        for (int x = a->x1; x <= a->x2; x++) {
            const uint16_t v = (px++)->full;
            frame[y * W + x] = LV_COLOR_16_SWAP ? (uint16_t)((v >> 8) | (v << 8)) : v;
        }
    lv_disp_flush_ready(drv);
}

static void run(uint32_t ms) {
    for (uint32_t t = 0; t < ms; t += 5) {
        lv_tick_inc(5);
        uiUpdate();
        lv_timer_handler();
    }
}

static void shot(const char *dir, const char *name) {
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
    printf("%s\n", path);
}

static void show(Page p, uint32_t settleMs) {
    page = p;
    uiShowPage(p);
    run(settleMs);
}

static void mockLiveData() {
    fix = true;
    timeValid = true;
    quality = 1;
    mode = 3;
    used = 12;
    inView = 18;
    hdop = 0.9f;
    pdop = 1.6f;
    vdop = 1.3f;
    alt = 128.5f;
    speed = 36.8f;
    maxSpeed = 68.5f;
    speedSum = 32.4 * 600;
    speedN = 600;
    distanceKm = 12.56;
    lat = 31.230416;
    lon = 121.473701;
    hh = 0;  // UTC 00:32:15 -> 08:32:15 Beijing time
    mm = 32;
    ss = 15;
    rxBytes = 125800;
    nmeaCount = 2560;
    errCount = 0;
    lastGpsMs = 1;
    rideMode = RIDE_BIKE;
    ridePaused = false;
    rideMaxSpeed = 32.5f;
    rideDistanceKm = 12.56;
    rideMovingMs = (42 * 60 + 15) * 1000UL;  // 12.56 km in 00:42:15 -> 17.8 km/h

    for (uint8_t i = 0; i < HIST_LEN; i++) {
        speedHist[i] = 30 + 18 * sinf(i * 0.22f) + 6 * sinf(i * 0.9f);
        altHist[i] = 120 + 9 * sinf(i * 0.08f + 1) + i * 0.15f;
    }
    histN = HIST_LEN;
    histAt = 0;

    struct {
        uint8_t cons;
        uint16_t id, az;
        uint8_t el, snr;
        bool inUse;
    } list[] = {
        {CONS_GPS, 3, 45, 62, 44, true},   {CONS_GPS, 8, 120, 35, 39, true},  {CONS_GPS, 14, 300, 18, 28, false},
        {CONS_GPS, 17, 210, 74, 46, true}, {CONS_GPS, 22, 330, 50, 41, true}, {CONS_GPS, 27, 160, 9, 17, false},
        {CONS_BDS, 6, 80, 55, 43, true},   {CONS_BDS, 9, 250, 40, 37, true},  {CONS_BDS, 16, 15, 28, 33, true},
        {CONS_BDS, 23, 190, 66, 45, true}, {CONS_BDS, 35, 280, 12, 0, false}, {CONS_GLO, 65, 100, 22, 30, true},
        {CONS_GLO, 72, 350, 44, 35, true}, {CONS_GLO, 79, 230, 15, 21, false}, {CONS_GAL, 5, 140, 58, 40, true},
        {CONS_GAL, 11, 60, 25, 26, false}, {CONS_GAL, 24, 310, 70, 38, false}, {CONS_GPS, 31, 270, 5, 12, false},
    };
    satCount = 0;
    for (auto &s : list) sats[satCount++] = {s.id, s.az, s.el, s.snr, true, s.inUse, s.cons, 0};

    const char *raw[] = {
        "$GNRMC,003215.00,A,3113.8249,N,12128.4221,E,19.87,135.0,301124,,,A*6B",
        "$GNVTG,135.0,T,,M,19.87,N,36.80,K,A*2D",
        "$GNGGA,003215.00,3113.8249,N,12128.4221,E,1,12,0.9,128.5,M,9.1,M,,*4C",
        "$GNGSA,A,3,03,08,17,22,,,,,,,,,1.6,0.9,1.3,1*0B",
        "$GNGSA,A,3,06,09,16,23,,,,,,,,,1.6,0.9,1.3,4*0E",
        "$GPGSV,2,1,07,03,62,045,44,08,35,120,39,14,18,300,28,17,74,210,46*7A",
        "$GPGSV,2,2,07,22,50,330,41,27,09,160,17,31,05,270,12*4F",
        "$BDGSV,2,1,05,06,55,080,43,09,40,250,37,16,28,015,33,23,66,190,45*6C",
        "$BDGSV,2,2,05,35,12,280,*5E",
        "$GLGSV,1,1,03,65,22,100,30,72,44,350,35,79,15,230,21*61",
        "$GAGSV,1,1,03,05,58,140,40,11,25,060,26,24,70,310,38*6A",
        "$GNZDA,003215.00,30,11,2024,00,00*7C",
        "$GNRMC,003216.00,A,3113.8251,N,12128.4232,E,20.12,135.2,301124,,,A*6F",
        "$GNGGA,003216.00,3113.8251,N,12128.4232,E,1,12,0.9,128.6,M,9.1,M,,*41",
    };
    rawAt = 0;
    for (const char *line : raw) {
        strncpy(rawLines[rawAt], line, RAW_LINE_LEN - 1);
        rawAt = (rawAt + 1) % RAW_LINES;
    }
}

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
    uiInit();

    // Startup page before any NMEA data, mid-animation
    show(INIT, 1400);
    shot(out, "1_init");

    // Startup page with data arriving (satellites found, no fix yet)
    nmeaCount = 12;
    mockLiveData();
    fix = false;
    show(INIT, 1400);
    shot(out, "1_init_receiving");

    // RIDE page: bicycle, paused, no fix, e-bike over the limit, car
    mockLiveData();
    speed = 23.6f;
    show(RIDE, 1500);
    shot(out, "1b_ride");
    ridePaused = true;
    speed = 0;
    run(1000);
    shot(out, "1b_ride_paused");
    ridePaused = false;
    fix = false;
    run(1000);
    shot(out, "1b_ride_nofix");
    fix = true;
    rideMode = RIDE_EBIKE;
    speed = 27.3f;
    rideMaxSpeed = 28.1f;
    show(RIDE, 1500);
    shot(out, "1b_ride_ebike_overspeed");
    rideMode = RIDE_CAR;
    speed = 86.0f;
    rideMaxSpeed = 112.0f;
    rideDistanceKm = 128.4;
    rideMovingMs = (2 * 3600 + 21 * 60 + 5) * 1000UL;
    show(RIDE, 1500);
    shot(out, "1b_ride_car");

    mockLiveData();
    show(MAIN, 100);
    shot(out, "2_main_transition");
    run(1500);
    shot(out, "2_main");

    fix = false;
    curvePaused = true;
    show(MAIN, 1500);
    shot(out, "2_main_nofix");
    curvePaused = false;

    mockLiveData();
    show(SATELLITES, 1500);
    shot(out, "3_satellites");
    filter = BDS;
    run(600);
    shot(out, "3_satellites_bds");
    filter = ALL;

    show(SKY, 1500);
    shot(out, "4_sky");

    show(RAW, 1500);
    shot(out, "5_raw");
    rawPaused = true;
    rawFilter = 1;
    errCount = 3;
    run(600);
    shot(out, "5_raw_paused_gga");
    return 0;
}
