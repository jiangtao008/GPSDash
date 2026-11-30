#ifndef LV_CONF_H
#define LV_CONF_H
#define LV_COLOR_DEPTH 16
// The flush callback sends the draw buffer as one byte stream; ST7789 wants
// the high byte first, so LVGL stores RGB565 pixels byte-swapped.
#define LV_COLOR_16_SWAP 1
#define LV_MEM_CUSTOM 0
#ifdef GPSDASH_PREVIEW
#define LV_MEM_SIZE (256U * 1024U)   // Host preview: 64-bit pointers need more room.
#else
#define LV_MEM_SIZE (96U * 1024U)    // Internal SRAM; PSRAM is not used by LVGL.
#endif
// Use the C library printf so lv_label_set_text_fmt() supports %f
// (LVGL's built-in formatter prints "f" for float conversions).
#define LV_SPRINTF_CUSTOM 1
#define LV_SPRINTF_INCLUDE <stdio.h>
#define lv_snprintf snprintf
#define lv_vsnprintf vsnprintf
#define LV_USE_LOG 0
#define LV_USE_PERF_MONITOR 0
// Every object is styled by ui.cpp; the built-in theme would only add styles to remove.
#define LV_USE_THEME_DEFAULT 0
#define LV_USE_THEME_BASIC 0
#define LV_USE_THEME_MONO 0
// Ordered dithering hides RGB565 banding in the background gradients.
#define LV_DITHER_GRADIENT 1
#define LV_USE_ARC 1
#define LV_USE_LABEL 1
#define LV_LABEL_TEXT_SELECTION 0
#define LV_USE_LINE 1
#define LV_USE_BAR 1
#define LV_USE_CHART 1
#define LV_USE_BTN 1
#define LV_USE_IMG 1
#define LV_USE_SPINNER 1
#define LV_FONT_MONTSERRAT_10 1
#define LV_FONT_MONTSERRAT_12 1
#define LV_FONT_MONTSERRAT_14 1
#define LV_FONT_MONTSERRAT_16 1
#define LV_FONT_MONTSERRAT_20 1
#define LV_FONT_MONTSERRAT_28 1
#define LV_FONT_MONTSERRAT_48 1
#define LV_FONT_DEFAULT &lv_font_montserrat_12
#endif
