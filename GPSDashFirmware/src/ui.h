/*
 * ui.h
 * GPSDash LVGL user interface: five pages built from the shared state in
 * gps_state.h. Contains no Arduino dependencies, so the same code also runs in
 * the host preview (tools/preview).
 */
#pragma once

#include "gps_state.h"

// Create shared styles and timers. Call once after lv_init() and display registration.
void uiInit();

// Build page p and load it with the page-enter animation.
void uiShowPage(Page p);

// Refresh live values on the current page; throttles itself to 4 Hz.
void uiUpdate();
