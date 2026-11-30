#pragma once

#include <lvgl.h>

void displayBegin();
void displayFlush(lv_disp_drv_t *driver, const lv_area_t *area, lv_color_t *pixels);
