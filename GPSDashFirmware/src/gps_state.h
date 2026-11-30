/*
 * gps_state.h
 * Shared GPS / application state. main.cpp owns and updates it (NMEA parsing,
 * keys, trip statistics); ui.cpp only reads it, except for the UI-side flags.
 * The host preview (tools/preview) defines the same variables with mock data.
 */
#pragma once

#include <stdint.h>

enum Page : uint8_t { INIT, MAIN, SATELLITES, SKY, RAW };
enum Filter : uint8_t { ALL, GPS, BDS };

// GNSS system of a satellite, from the NMEA talker ID or, for "GN"
// sentences, from the PRN range / GSA system ID.
enum Constellation : uint8_t {
    CONS_UNKNOWN, CONS_GPS, CONS_BDS, CONS_GLO, CONS_GAL, CONS_QZSS, CONS_SBAS
};

struct Sat {
    uint16_t id, az;
    uint8_t el, snr;
    bool valid, inUse;
    uint8_t cons;     // Constellation
    uint32_t seenMs;  // millis() of the last GSV entry for this satellite
};

static constexpr uint32_t GPS_BAUD = 9600;
// Local time shown in the status bar = NMEA UTC time + this offset (UTC+8 by default).
static constexpr int16_t UTC_OFFSET_MINUTES = 8 * 60;
static constexpr uint8_t MAX_SATS = 40;
static constexpr uint8_t HIST_LEN = 48;
static constexpr uint8_t RAW_LINES = 17;
static constexpr uint8_t RAW_LINE_LEN = 80;

// Position / fix
extern bool fix, timeValid;
extern uint8_t quality, mode, used, inView;
extern float hdop, vdop, pdop, alt, speed, course;
extern double lat, lon;
extern uint8_t hh, mm, ss;

// Satellites
extern Sat sats[MAX_SATS];
extern uint8_t satCount;

// Trip statistics and history
extern float maxSpeed;
extern double distanceKm, speedSum;
extern uint32_t speedN;
extern float speedHist[HIST_LEN], altHist[HIST_LEN];
extern uint8_t histAt, histN;

// Receiver counters and raw sentences. startMs is millis() at boot; main.cpp
// aligns the LVGL tick to millis(), so ui.cpp may compare it with lv_tick_get().
extern uint32_t rxBytes, nmeaCount, errCount, startMs, lastGpsMs;
extern char rawLines[RAW_LINES][RAW_LINE_LEN];
extern uint8_t rawAt;

// Page and key-controlled view options
extern Page page;
extern Filter filter;
extern uint8_t rawFilter;
extern bool curvePaused, unitMph, rawPaused;
