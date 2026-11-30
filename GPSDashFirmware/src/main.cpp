#include <Arduino.h>
#include <Preferences.h>
#include <lvgl.h>
#include <math.h>
#include <stdio.h>
#include <algorithm>
#include <initializer_list>
#include <string.h>

#include "display_driver.h"
#include "gps_state.h"
#include "ui.h"

// Board wiring from the requirements document. Change these only in this section.
static constexpr int PIN_KEY1 = 13, PIN_KEY2 = 5, PIN_GPS_RX = 16, PIN_GPS_TX = 17;
HardwareSerial GpsSerial(1);

// ---- Screen sleep ----
// 无按键操作超过 SCREEN_SLEEP_TIMEOUT_MS 后熄屏（关背光 + 面板休眠）以省电；
// 熄屏后按任意键只亮屏，不执行按键功能。设 SCREEN_SLEEP_ENABLED 为 0 可关闭熄屏。
// 两个宏也可在 platformio.ini 的 build_flags 中覆盖，例如 -DSCREEN_SLEEP_ENABLED=0。
#ifndef SCREEN_SLEEP_ENABLED
#define SCREEN_SLEEP_ENABLED 1
#endif
#ifndef SCREEN_SLEEP_TIMEOUT_MS
#define SCREEN_SLEEP_TIMEOUT_MS 120000UL  // 120 s
#endif

// ---- Shared state (declared in gps_state.h) ----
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

// ---- Firmware-private state ----
static uint32_t firstFixMs = 0, lastSatelliteUpdateMs = 0, lastStatsMs = 0, pageShownMs = 0;
static constexpr uint32_t GPS_DATA_TIMEOUT_MS = 5000;
static constexpr uint32_t SATELLITE_DATA_TIMEOUT_MS = 15000;
static constexpr uint32_t SATELLITE_STALE_MS = 10000;  // drop satellites missing from GSV
static constexpr uint32_t INIT_MIN_SHOW_MS = 1500;     // let the startup animation play
static constexpr float MIN_MOVING_KMH = 2.0f;          // below this, position changes are GPS drift
// GGA and RMC both report fix status; keep both and combine them so the
// status does not flicker when one sentence of an epoch arrives before the other.
static bool ggaFix = false, rmcFix = false;
static uint16_t year = 0;
static uint8_t month = 0, day = 0;
static char sentence[160];
static uint8_t sentenceLen = 0;
static bool lastSentenceWasGsa = false;
static uint32_t lastLvglTickMs = 0;
static bool screenAsleep = false;  // stays false when SCREEN_SLEEP_ENABLED is 0
static uint32_t lastKeyActivityMs = 0;

// The ride mode survives power cycles in NVS; ride statistics do not.
static constexpr char kPrefsNamespace[] = "gpsdash";
static constexpr char kPrefsRideMode[] = "rideMode";

static void loadRideMode() {
    Preferences prefs;
    if (!prefs.begin(kPrefsNamespace, true)) return;  // namespace not created yet: keep the default
    const uint8_t stored = prefs.getUChar(kPrefsRideMode, RIDE_BIKE);
    prefs.end();
    if (stored < RIDE_MODE_COUNT) rideMode = stored;
}

static void saveRideMode() {
    Preferences prefs;
    if (!prefs.begin(kPrefsNamespace, false)) {
        Serial.println("[ride] NVS open failed; mode not saved");
        return;
    }
    prefs.putUChar(kPrefsRideMode, rideMode);
    prefs.end();
}

static void setPage(Page p) {
    page = p;
    pageShownMs = millis();
    uiShowPage(p);
}

static double nmeaCoord(const char *v, const char *hem) {
    if (!v || !*v) return NAN;
    double x = atof(v), deg = floor(x / 100.0), mins = x - deg * 100.0;
    double d = deg + mins / 60.0;
    if (hem && (*hem == 'S' || *hem == 'W')) d = -d;
    return d;
}

// Empty NMEA fields mean "no value"; atof() would turn them into 0.
static float fieldFloat(const char *v) { return (v && *v) ? (float)atof(v) : NAN; }

static bool parseUtcTime(const char *value, uint8_t &hours, uint8_t &minutes, uint8_t &seconds) {
    if (!value || strlen(value) < 6) return false;
    for (uint8_t i = 0; i < 6; ++i) {
        if (value[i] < '0' || value[i] > '9') return false;
    }
    const uint8_t parsedHours = (value[0] - '0') * 10 + (value[1] - '0');
    const uint8_t parsedMinutes = (value[2] - '0') * 10 + (value[3] - '0');
    const uint8_t parsedSeconds = (value[4] - '0') * 10 + (value[5] - '0');
    if (parsedHours > 23 || parsedMinutes > 59 || parsedSeconds > 60) return false;
    hours = parsedHours;
    minutes = parsedMinutes;
    seconds = parsedSeconds;
    timeValid = true;
    return true;
}

static int split(char *s, char *parts[], int cap) {
    int n = 0;
    if (cap) parts[n++] = s;
    for (char *p = s; *p && n < cap; p++)
        if (*p == ',') {
            *p = 0;
            parts[n++] = p + 1;
        }
    return n;
}

// Constellation from the two-letter talker ID; "GN" (combined) returns UNKNOWN.
static Constellation talkerConstellation(const char *talker) {
    if (!strncmp(talker, "GP", 2)) return CONS_GPS;
    if (!strncmp(talker, "GB", 2) || !strncmp(talker, "BD", 2)) return CONS_BDS;
    if (!strncmp(talker, "GL", 2)) return CONS_GLO;
    if (!strncmp(talker, "GA", 2)) return CONS_GAL;
    if (!strncmp(talker, "GQ", 2) || !strncmp(talker, "QZ", 2)) return CONS_QZSS;
    return CONS_UNKNOWN;
}

// Constellation from the NMEA PRN numbering used by combined ("GN") sentences.
static Constellation prnConstellation(uint16_t id) {
    if (id >= 1 && id <= 32) return CONS_GPS;
    if ((id >= 33 && id <= 64) || (id >= 120 && id <= 158)) return CONS_SBAS;
    if (id >= 65 && id <= 96) return CONS_GLO;
    if (id >= 193 && id <= 200) return CONS_QZSS;
    if ((id >= 201 && id <= 263) || (id >= 401 && id <= 463)) return CONS_BDS;
    if (id >= 301 && id <= 336) return CONS_GAL;
    return CONS_UNKNOWN;
}

// Satellites are keyed by (constellation, PRN): GPS 05 and BDS 05 are different satellites.
static Sat *getSat(uint8_t cons, uint16_t id) {
    for (uint8_t i = 0; i < satCount; i++)
        if (sats[i].id == id && sats[i].cons == cons) return &sats[i];
    if (satCount < MAX_SATS) {
        Sat *s = &sats[satCount++];
        *s = {id, 0, 0, 0, false, false, cons, millis()};
        return s;
    }
    return nullptr;
}

static void parseSentence(char *line) {
    if (line[0] != '$') return;
    char *star = strchr(line, '*');
    if (!star) {
        errCount++;
        return;
    }
    uint8_t check = 0;
    for (char *p = line + 1; p < star; p++) check ^= (uint8_t)*p;
    char *end = nullptr;
    long expected = strtol(star + 1, &end, 16);
    if (end == star + 1 || check != (uint8_t)expected) {
        errCount++;
        return;
    }
    *star = 0;
    char *field[40];
    int n = split(line, field, 40);
    if (!n) return;
    const char *talker = field[0] + 1;
    const char *type = field[0] + (strlen(field[0]) >= 3 ? strlen(field[0]) - 3 : 0);
    nmeaCount++;
    lastGpsMs = millis();
    const bool isGsa = !strcmp(type, "GSA");

    if (!strcmp(type, "GGA") && n > 9) {
        lat = nmeaCoord(field[2], field[3]);
        lon = nmeaCoord(field[4], field[5]);
        quality = atoi(field[6]);
        used = atoi(field[7]);
        hdop = fieldFloat(field[8]);
        alt = fieldFloat(field[9]);
        ggaFix = quality > 0;
        fix = ggaFix || rmcFix;
    } else if (!strcmp(type, "RMC") && n > 9) {
        parseUtcTime(field[1], hh, mm, ss);
        rmcFix = field[2][0] == 'A';
        fix = ggaFix || rmcFix;
        lat = nmeaCoord(field[3], field[4]);
        lon = nmeaCoord(field[5], field[6]);
        // Speed and course come from RMC and VTG; an empty field must not
        // overwrite the value the other sentence just delivered.
        const float knots = fieldFloat(field[7]);
        if (isfinite(knots)) speed = knots * 1.852f;
        const float rmcCourse = fieldFloat(field[8]);
        if (isfinite(rmcCourse)) course = rmcCourse;
        if (strlen(field[9]) >= 6) {
            day = atoi(field[9]);
            month = atoi(field[9] + 2);
            year = 2000 + atoi(field[9] + 4);
        }
        if (firstFixMs == 0 && fix) firstFixMs = millis() - startMs;
    } else if (isGsa && n >= 18) {
        // A receiver sends one GSA per constellation each epoch. Clear the
        // used flags only on the first GSA of a burst so they accumulate.
        if (!lastSentenceWasGsa)
            for (uint8_t i = 0; i < satCount; i++) sats[i].inUse = false;
        mode = atoi(field[2]);
        pdop = fieldFloat(field[15]);
        hdop = fieldFloat(field[16]);
        vdop = fieldFloat(field[17]);
        uint8_t gsaCons = talkerConstellation(talker);
        if (gsaCons == CONS_UNKNOWN && n >= 19) {
            // NMEA 4.10 system ID: 1 GPS, 2 GLONASS, 3 Galileo, 4 BeiDou, 5 QZSS.
            static const uint8_t bySystemId[] = {CONS_UNKNOWN, CONS_GPS, CONS_GLO, CONS_GAL, CONS_BDS, CONS_QZSS};
            const int systemId = atoi(field[18]);
            if (systemId > 0 && systemId < 6) gsaCons = bySystemId[systemId];
        }
        for (int i = 3; i < 15; i++) {
            const uint16_t id = atoi(field[i]);
            if (!id) continue;
            Sat *s = nullptr;
            if (gsaCons != CONS_UNKNOWN) {
                s = getSat(gsaCons, id);
            } else {
                // No system information: prefer the PRN-range constellation,
                // otherwise any known satellite with this PRN.
                const uint8_t guess = prnConstellation(id);
                for (uint8_t k = 0; k < satCount && !s; k++)
                    if (sats[k].id == id && sats[k].cons == guess) s = &sats[k];
                for (uint8_t k = 0; k < satCount && !s; k++)
                    if (sats[k].id == id) s = &sats[k];
                if (!s) s = getSat(guess, id);
            }
            if (s) s->inUse = true;
        }
    } else if (!strcmp(type, "GSV") && n >= 4) {
        const uint32_t now = millis();
        lastSatelliteUpdateMs = now;
        inView = atoi(field[3]);
        const Constellation talkerCons = talkerConstellation(talker);
        for (int i = 4; i + 3 < n; i += 4) {
            uint16_t id = atoi(field[i]);
            if (!id) continue;
            Sat *s = getSat(talkerCons != CONS_UNKNOWN ? talkerCons : prnConstellation(id), id);
            if (!s) continue;
            s->el = constrain(atoi(field[i + 1]), 0, 90);
            s->az = constrain(atoi(field[i + 2]), 0, 359);
            s->snr = constrain(atoi(field[i + 3]), 0, 99);
            s->valid = true;
            s->seenMs = now;
        }
    } else if (!strcmp(type, "VTG") && n > 7) {
        const float vtgCourse = fieldFloat(field[1]);
        if (isfinite(vtgCourse)) course = vtgCourse;
        const float kmh = fieldFloat(field[7]);
        if (isfinite(kmh)) speed = kmh;
    } else if (!strcmp(type, "ZDA") && n > 4) {
        parseUtcTime(field[1], hh, mm, ss);
        day = atoi(field[2]);
        month = atoi(field[3]);
        year = atoi(field[4]);
    }
    lastSentenceWasGsa = isGsa;
}

static void gpsPump() {
    while (GpsSerial.available()) {
        char c = GpsSerial.read();
        rxBytes++;
        if (c == '$') {
            sentenceLen = 0;
            sentence[sentenceLen++] = c;
        } else if (sentenceLen) {
            if (c == '\n') {
                sentence[sentenceLen] = 0;
                while (sentenceLen && (sentence[sentenceLen - 1] == '\r' || sentence[sentenceLen - 1] == '\n'))
                    sentence[--sentenceLen] = 0;
                strncpy(rawLines[rawAt], sentence, sizeof(rawLines[0]) - 1);
                rawLines[rawAt][sizeof(rawLines[0]) - 1] = 0;
                rawAt = (rawAt + 1) % RAW_LINES;
                parseSentence(sentence);
                sentenceLen = 0;
            } else if (sentenceLen < sizeof(sentence) - 1)
                sentence[sentenceLen++] = c;
            else
                sentenceLen = 0;
        }
    }
}

struct Key {
    uint8_t pin;
    bool activeHigh;
    bool stablePressed;
    bool rawPressed;
    bool longSent;
    bool clickPending;
    uint32_t edge;
    uint32_t pressedAt;
    uint32_t clickAt;
};

static Key k1{PIN_KEY1, true, false, false, false, false, 0, 0, 0};
static Key k2{PIN_KEY2, false, false, false, false, false, 0, 0, 0};
enum Ev { EV_NONE, EV_SHORT, EV_LONG, EV_DOUBLE };

static Ev updateKey(Key &key, uint32_t now, bool supportsDoubleClick) {
    const bool pressed = digitalRead(key.pin) == (key.activeHigh ? HIGH : LOW);

    if (pressed != key.rawPressed) {
        key.rawPressed = pressed;
        key.edge = now;
    }

    if (now - key.edge >= 30 && pressed != key.stablePressed) {
        key.stablePressed = pressed;

        if (pressed) {
            key.pressedAt = now;
            key.longSent = false;
        } else if (!key.longSent) {
            if (!supportsDoubleClick) return EV_SHORT;
            if (key.clickPending && now - key.clickAt < 300) {
                key.clickPending = false;
                return EV_DOUBLE;
            }
            key.clickPending = true;
            key.clickAt = now;
        }
    }

    // Do not turn a release near the long-press threshold into a long press
    // while its release edge is still being debounced.
    if (pressed && key.stablePressed && !key.longSent && now - key.pressedAt >= 1000) {
        key.longSent = true;
        key.clickPending = false;
        return EV_LONG;
    }

    if (key.clickPending && now - key.clickAt >= 300) {
        key.clickPending = false;
        return EV_SHORT;
    }

    return EV_NONE;
}

static void resetStats() {
    maxSpeed = 0;
    speedSum = 0;
    speedN = 0;
    distanceKm = 0;
    histAt = histN = 0;
}

static void resetRide() {
    rideMovingMs = 0;
    rideDistanceKm = 0;
    rideMaxSpeed = 0;
}

static void handleKeys() {
    uint32_t now = millis();
    Ev a = updateKey(k1, now, false);
    // K2 double click only has a function on RIDE, MAIN and RAW; elsewhere
    // report a click on release instead of waiting out the double-click window.
    Ev b = updateKey(k2, now, page == RIDE || page == MAIN || page == RAW);

#if SCREEN_SLEEP_ENABLED
    // A held key counts as activity, so the screen never sleeps mid-press.
    if (k1.stablePressed || k2.stablePressed) lastKeyActivityMs = now;
    if (screenAsleep) {
        if (!k1.stablePressed && !k2.stablePressed) return;
        // The waking press only turns the screen on: mark it consumed so its
        // release and hold produce no click, double click or long press.
        for (Key *key : {&k1, &k2}) {
            if (key->stablePressed) key->longSent = true;
            key->clickPending = false;
        }
        displaySetSleep(false);
        screenAsleep = false;
        Serial.println("[screen] key pressed; screen on");
        return;
    }
#endif

    // On the startup screen, leave as soon as the active-high KEY1 press is
    // debounced. Consume its release so it does not also advance another page.
    // A press already consumed (e.g. the one that woke the screen) is skipped.
    if (page == INIT && k1.stablePressed && !k1.longSent) {
        k1.longSent = true;
        Serial.println("[button] KEY1 GPIO13 pressed; opening RIDE");
        setPage(RIDE);
        return;
    }

    const Page pageAtKeyEvent = page;
    if (a == EV_SHORT || a == EV_DOUBLE) {
        if (pageAtKeyEvent == INIT) setPage(RIDE);
        else if (pageAtKeyEvent == RIDE) setPage(MAIN);
        else if (pageAtKeyEvent == MAIN) setPage(SATELLITES);
        else if (pageAtKeyEvent == SATELLITES) setPage(SKY);
        else if (pageAtKeyEvent == SKY) setPage(RAW);
        else setPage(RIDE);
    } else if (a == EV_LONG) {
        if (pageAtKeyEvent == INIT) setPage(RIDE);
        else if (pageAtKeyEvent == RIDE) setPage(RAW);
        else if (pageAtKeyEvent == MAIN) setPage(RIDE);
        else if (pageAtKeyEvent == SATELLITES) setPage(MAIN);
        else if (pageAtKeyEvent == SKY) setPage(SATELLITES);
        else if (pageAtKeyEvent == RAW) setPage(SKY);
    }
    // A K2 click made on the previous page must not act on the new one.
    if (page != pageAtKeyEvent) {
        k2.clickPending = false;
        b = EV_NONE;
    }
    if (b == EV_SHORT) {
        if (page == RIDE) ridePaused = !ridePaused;
        else if (page == MAIN) curvePaused = !curvePaused;
        else if (page == SATELLITES || page == SKY) filter = (Filter)((filter + 1) % 3);
        else if (page == RAW) rawPaused = !rawPaused;
    }
    if (b == EV_DOUBLE) {
        if (page == RIDE) resetRide();
        else if (page == MAIN) resetStats();
        else if (page == RAW) rawFilter = (rawFilter + 1) % 5;
    }
    if (b == EV_LONG) {
        if (page == RIDE) {
            rideMode = (rideMode + 1) % RIDE_MODE_COUNT;
            saveRideMode();
            Serial.printf("[ride] mode %u\n", (unsigned)rideMode);
            setPage(RIDE);  // rebuild: title, gauge range and ticks depend on the mode
        } else if (page == MAIN)
            unitMph = !unitMph;
        else if (page == RAW)
            for (auto &line : rawLines) line[0] = 0;
    }
}

static void expireLiveData() {
    const uint32_t now = millis();

    if (lastGpsMs != 0 && now - lastGpsMs > GPS_DATA_TIMEOUT_MS) {
        fix = ggaFix = rmcFix = false;
        timeValid = false;
        quality = 0;
        mode = 0;
        used = 0;
        inView = 0;
        speed = 0;
        alt = NAN;
        hdop = NAN;
        vdop = NAN;
        pdop = NAN;
        satCount = 0;
        for (Sat &satellite : sats) {
            satellite.valid = false;
            satellite.inUse = false;
        }
        lastGpsMs = 0;
        lastSatelliteUpdateMs = 0;
    }

    if (lastSatelliteUpdateMs != 0 && now - lastSatelliteUpdateMs > SATELLITE_DATA_TIMEOUT_MS) {
        satCount = 0;
        inView = 0;
        for (Sat &satellite : sats) {
            satellite.valid = false;
            satellite.inUse = false;
        }
        lastSatelliteUpdateMs = 0;
    }

    // Satellites that dropped below the horizon stop appearing in GSV; remove
    // them so the satellite list and sky plot only show current satellites.
    uint8_t kept = 0;
    for (uint8_t i = 0; i < satCount; i++) {
        if (now - sats[i].seenMs <= SATELLITE_STALE_MS) sats[kept++] = sats[i];
    }
    satCount = kept;
}

static void statsTick() {
    uint32_t now = millis();
    if (now - lastStatsMs < 1000) return;
    // Cap the step so a long stall in loop() cannot add a jump to the ride time.
    const uint32_t elapsedMs = std::min<uint32_t>(now - lastStatsMs, 2000);
    lastStatsMs = now;
    if (!fix || now - lastGpsMs > 2500) {
        fix = ggaFix = rmcFix = false;
        return;
    }
    if (speed > maxSpeed) maxSpeed = speed;
    speedSum += speed;
    speedN++;
    const bool rideCounting = !ridePaused;
    if (rideCounting && speed > rideMaxSpeed) rideMaxSpeed = speed;
    if (rideCounting && speed >= MIN_MOVING_KMH) rideMovingMs += elapsedMs;
    static double oldLat = NAN, oldLon = NAN;
    if (isfinite(lat) && isfinite(lon)) {
        // The reference point still follows the position while standing
        // still, so drift is never added up and counted later.
        if (isfinite(oldLat) && speed >= MIN_MOVING_KMH) {
            double r = 6371.0, p1 = oldLat * PI / 180, p2 = lat * PI / 180, dp = p2 - p1,
                   dl = (lon - oldLon) * PI / 180;
            double a = sin(dp / 2) * sin(dp / 2) + cos(p1) * cos(p2) * sin(dl / 2) * sin(dl / 2);
            double d = 2 * r * atan2(sqrt(a), sqrt(1 - a));
            if (d < 0.1) {
                distanceKm += d;
                if (rideCounting) rideDistanceKm += d;
            }
        }
        oldLat = lat;
        oldLon = lon;
    }
    if (!curvePaused) {
        speedHist[histAt] = speed;
        altHist[histAt] = alt;
        histAt = (histAt + 1) % HIST_LEN;
        if (histN < HIST_LEN) histN++;
    }
}

void setup() {
    startMs = millis();
    Serial.begin(115200);
    pinMode(PIN_KEY1, INPUT_PULLDOWN);
    pinMode(PIN_KEY2, INPUT_PULLUP);
    displayBegin();
    lv_init();
    // Start the LVGL tick at millis() instead of 0, so both clocks agree
    // (ui.cpp computes the startup elapsed time from lv_tick_get() - startMs).
    lastLvglTickMs = millis();
    lv_tick_inc(lastLvglTickMs);
    // Two buffers: LVGL renders into one while SPI DMA sends the other. DMA
    // reads them directly, so they must stay in internal RAM (static .bss).
    static lv_color_t buf1[kDisplayBufferPixels] __attribute__((aligned(4)));
    static lv_color_t buf2[kDisplayBufferPixels] __attribute__((aligned(4)));
    static lv_disp_draw_buf_t draw;
    lv_disp_draw_buf_init(&draw, buf1, buf2, kDisplayBufferPixels);
    static lv_disp_drv_t drv;
    lv_disp_drv_init(&drv);
    drv.hor_res = kDisplayWidth;
    drv.ver_res = kDisplayHeight;
    drv.flush_cb = displayFlush;
    drv.draw_buf = &draw;
    lv_disp_drv_register(&drv);
    // Animations keep LVGL busy for longer stretches; give UART more headroom.
    GpsSerial.setRxBufferSize(1024);
    GpsSerial.begin(GPS_BAUD, SERIAL_8N1, PIN_GPS_RX, PIN_GPS_TX);
    lastStatsMs = millis();
    lastKeyActivityMs = millis();
    loadRideMode();
    uiInit();
    setPage(INIT);
}

void loop() {
    gpsPump();
    expireLiveData();
    handleKeys();
    statsTick();

    // Leave the startup page once NMEA data arrives, after the intro has played.
    if (page == INIT && (fix || nmeaCount > 0) && millis() - pageShownMs >= INIT_MIN_SHOW_MS) setPage(RIDE);

    const uint32_t now = millis();
#if SCREEN_SLEEP_ENABLED
    // Moving while the RIDE page is shown counts as activity: the screen stays on
    // during a ride, sleeps after SCREEN_SLEEP_TIMEOUT_MS parked, and turns back
    // on when the rider sets off again.
    if (page == RIDE && fix && speed >= MIN_MOVING_KMH) {
        lastKeyActivityMs = now;
        if (screenAsleep) {
            displaySetSleep(false);
            screenAsleep = false;
            Serial.println("[screen] moving on RIDE; screen on");
        }
    }
    if (!screenAsleep && now - lastKeyActivityMs >= SCREEN_SLEEP_TIMEOUT_MS) {
        displaySetSleep(true);
        screenAsleep = true;
        Serial.println("[screen] no key activity; screen off");
    }
#endif

    // Keep the LVGL tick running while asleep; only skip refreshing and rendering.
    lv_tick_inc(now - lastLvglTickMs);
    lastLvglTickMs = now;
    if (!screenAsleep) {
        uiUpdate();
        lv_timer_handler();
    }
    delay(5);
}
