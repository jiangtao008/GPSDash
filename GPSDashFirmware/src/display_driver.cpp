#include "display_driver.h"

#include <Arduino.h>
#include <SPI.h>

namespace {

constexpr uint8_t kBacklightPin = 7;
constexpr uint8_t kDataCommandPin = 8;
constexpr uint8_t kResetPin = 9;
constexpr uint8_t kChipSelectPin = 10;
constexpr uint8_t kMosiPin = 11;
constexpr uint8_t kClockPin = 12;

constexpr uint16_t kScreenWidth = 240;
constexpr uint16_t kScreenHeight = 320;
constexpr uint32_t kSpiFrequency = 20000000;

void writeCommand(uint8_t command) {
    digitalWrite(kDataCommandPin, LOW);
    digitalWrite(kChipSelectPin, LOW);
    SPI.transfer(command);
    digitalWrite(kChipSelectPin, HIGH);
}

void writeData(uint8_t data) {
    digitalWrite(kDataCommandPin, HIGH);
    digitalWrite(kChipSelectPin, LOW);
    SPI.transfer(data);
    digitalWrite(kChipSelectPin, HIGH);
}

void writeAddressWindow(const lv_area_t *area) {
    writeCommand(0x2A);  // Column address set
    writeData(static_cast<uint8_t>(area->x1 >> 8));
    writeData(static_cast<uint8_t>(area->x1 & 0xFF));
    writeData(static_cast<uint8_t>(area->x2 >> 8));
    writeData(static_cast<uint8_t>(area->x2 & 0xFF));

    writeCommand(0x2B);  // Row address set
    writeData(static_cast<uint8_t>(area->y1 >> 8));
    writeData(static_cast<uint8_t>(area->y1 & 0xFF));
    writeData(static_cast<uint8_t>(area->y2 >> 8));
    writeData(static_cast<uint8_t>(area->y2 & 0xFF));

    writeCommand(0x2C);  // RAM write
}

}  // namespace

void displayBegin() {
    pinMode(kBacklightPin, OUTPUT);
    pinMode(kDataCommandPin, OUTPUT);
    pinMode(kResetPin, OUTPUT);
    pinMode(kChipSelectPin, OUTPUT);

    digitalWrite(kDataCommandPin, HIGH);
    digitalWrite(kChipSelectPin, HIGH);

    // Use the ESP32-S3 default SPI bus, matching the working ble_gateway setup.
    SPI.begin(kClockPin, -1, kMosiPin, -1);

    digitalWrite(kResetPin, LOW);
    delay(50);
    digitalWrite(kResetPin, HIGH);
    delay(120);

    SPI.beginTransaction(SPISettings(kSpiFrequency, MSBFIRST, SPI_MODE0));

    writeCommand(0x01);  // Software reset
    delay(150);
    writeCommand(0x11);  // Sleep out
    delay(120);

    writeCommand(0x36);  // MADCTL: RGB, portrait orientation
    writeData(0x00);
    writeCommand(0x3A);  // COLMOD: 16-bit color
    writeData(0x55);

    // This RAMCTRL value is required by the working display setup.
    writeCommand(0xB6);
    writeData(0x0A);
    writeData(0x82);

    writeCommand(0x13);  // Normal display mode
    delay(10);
    writeCommand(0x21);  // Display inversion on
    writeCommand(0x29);  // Display on
    delay(10);

    SPI.endTransaction();
    digitalWrite(kBacklightPin, HIGH);
}

void displayFlush(
    lv_disp_drv_t *driver,
    const lv_area_t *area,
    lv_color_t *colors) {
    const uint32_t width = static_cast<uint32_t>(area->x2 - area->x1 + 1);
    const uint32_t height = static_cast<uint32_t>(area->y2 - area->y1 + 1);

    SPI.beginTransaction(SPISettings(kSpiFrequency, MSBFIRST, SPI_MODE0));
    writeAddressWindow(area);

    digitalWrite(kDataCommandPin, HIGH);
    digitalWrite(kChipSelectPin, LOW);

    // ST7789 expects RGB565 pixels with the high byte sent first. LVGL is built
    // with LV_COLOR_16_SWAP=1, so the buffer is already in that byte order and
    // can go out as one block instead of two SPI.transfer() calls per pixel.
    static_assert(LV_COLOR_16_SWAP == 1, "displayFlush requires LV_COLOR_16_SWAP=1");
    SPI.writeBytes(reinterpret_cast<const uint8_t *>(colors), width * height * 2);

    digitalWrite(kChipSelectPin, HIGH);
    SPI.endTransaction();
    lv_disp_flush_ready(driver);
}
