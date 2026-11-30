/*
 * display_driver.h
 * ST7789 240x320 SPI panel driver for LVGL. Pixels are sent with ESP-IDF
 * spi_master DMA; the flush returns at once and reports completion to LVGL
 * from the SPI interrupt.
 */
#pragma once
#include <lvgl.h>
#include <stdint.h>

constexpr uint16_t kDisplayWidth = 240;
constexpr uint16_t kDisplayHeight = 320;
// Pixels per LVGL draw buffer (32 lines); also the largest single SPI DMA transfer.
constexpr uint32_t kDisplayBufferPixels = kDisplayWidth * 32;

// Initialise the SPI bus and the panel. Call once before lv_init().
void displayBegin();
// LVGL flush_cb. Draw buffers must be in DMA-capable internal RAM.
void displayFlush(lv_disp_drv_t *driver, const lv_area_t *area, lv_color_t *pixels);
