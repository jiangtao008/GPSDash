#include "display_driver.h"

#include <Arduino.h>
#include <driver/gpio.h>
#include <driver/spi_master.h>
#include <string.h>

namespace {
constexpr uint8_t kBacklightPin = 7;
constexpr uint8_t kDataCommandPin = 8;
constexpr uint8_t kResetPin = 9;
constexpr uint8_t kChipSelectPin = 10;
constexpr uint8_t kMosiPin = 11;
constexpr uint8_t kClockPin = 12;
// GPIO 10/11/12 are the SPI2 IO_MUX pins, so 40 MHz runs without the GPIO
// matrix. If the panel shows noise or wrong colours, go back to 20 MHz.
constexpr int kSpiFrequency = 40 * 1000 * 1000;
constexpr spi_host_device_t kSpiHost = SPI2_HOST;

// Flags in spi_transaction_t::user, read by the SPI callbacks.
constexpr uintptr_t kDcData = 1;     // DC high (data); otherwise DC low (command)
constexpr uintptr_t kFlushDone = 2;  // last transaction of a flush

// One flush queues: CASET, column data, RASET, row data, RAMWR, pixels.
constexpr uint8_t kFlushTransactions = 6;

spi_device_handle_t device = nullptr;
spi_transaction_t flushTrans[kFlushTransactions];  // must live until the DMA is done
uint8_t pendingTrans = 0;
lv_disp_drv_t *volatile flushDriver = nullptr;

// SPI interrupt, before each transaction: drive DC for command or data.
void preTransfer(spi_transaction_t *t) {
    const uintptr_t flags = reinterpret_cast<uintptr_t>(t->user);
    gpio_set_level(static_cast<gpio_num_t>(kDataCommandPin), (flags & kDcData) ? 1 : 0);
}

// SPI interrupt, after each transaction. lv_disp_flush_ready() only clears
// flags, so it may be called here; LVGL keeps rendering the other buffer.
void postTransfer(spi_transaction_t *t) {
    const uintptr_t flags = reinterpret_cast<uintptr_t>(t->user);
    if (flags & kFlushDone) lv_disp_flush_ready(flushDriver);
}

// Blocking transfer, used for panel initialisation and sleep / wake commands.
void sendBlocking(uintptr_t flags, uint8_t value) {
    spi_transaction_t t = {};
    t.flags = SPI_TRANS_USE_TXDATA;
    t.length = 8;
    t.tx_data[0] = value;
    t.user = reinterpret_cast<void *>(flags);
    ESP_ERROR_CHECK(spi_device_polling_transmit(device, &t));
}

void writeCommand(uint8_t command) { sendBlocking(0, command); }
void writeData(uint8_t data) { sendBlocking(kDcData, data); }
}  // namespace

void displayBegin() {
    pinMode(kBacklightPin, OUTPUT);
    pinMode(kDataCommandPin, OUTPUT);
    pinMode(kResetPin, OUTPUT);
    digitalWrite(kDataCommandPin, HIGH);

    // SPI2 with DMA; chip select is driven by the SPI peripheral.
    spi_bus_config_t bus = {};
    bus.mosi_io_num = kMosiPin;
    bus.miso_io_num = -1;
    bus.sclk_io_num = kClockPin;
    bus.quadwp_io_num = -1;
    bus.quadhd_io_num = -1;
    bus.data4_io_num = -1;
    bus.data5_io_num = -1;
    bus.data6_io_num = -1;
    bus.data7_io_num = -1;
    bus.max_transfer_sz = kDisplayBufferPixels * sizeof(lv_color_t);
    ESP_ERROR_CHECK(spi_bus_initialize(kSpiHost, &bus, SPI_DMA_CH_AUTO));

    spi_device_interface_config_t dev = {};
    dev.clock_speed_hz = kSpiFrequency;
    dev.mode = 0;
    dev.spics_io_num = kChipSelectPin;
    dev.queue_size = kFlushTransactions;
    dev.pre_cb = preTransfer;
    dev.post_cb = postTransfer;
    ESP_ERROR_CHECK(spi_bus_add_device(kSpiHost, &dev, &device));

    digitalWrite(kResetPin, LOW);
    delay(50);
    digitalWrite(kResetPin, HIGH);
    delay(120);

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

    digitalWrite(kBacklightPin, HIGH);
}

void displayFlush(
    lv_disp_drv_t *driver,
    const lv_area_t *area,
    lv_color_t *colors) {
    // ST7789 expects RGB565 pixels with the high byte sent first. LVGL is built
    // with LV_COLOR_16_SWAP=1, so the buffer is already in that byte order.
    static_assert(LV_COLOR_16_SWAP == 1, "displayFlush requires LV_COLOR_16_SWAP=1");

    // LVGL calls flush only after the previous flush reported ready, so those
    // transactions are complete; collect them to free the queue slots.
    spi_transaction_t *done = nullptr;
    for (; pendingTrans; --pendingTrans) spi_device_get_trans_result(device, &done, portMAX_DELAY);

    flushDriver = driver;
    memset(flushTrans, 0, sizeof(flushTrans));

    // Address window: column range (0x2A) then row range (0x2B), each a command plus 4 data bytes.
    const lv_coord_t window[2][2] = {{area->x1, area->x2}, {area->y1, area->y2}};
    for (uint8_t i = 0; i < 2; i++) {
        spi_transaction_t &command = flushTrans[i * 2];
        command.flags = SPI_TRANS_USE_TXDATA;
        command.length = 8;
        command.tx_data[0] = i == 0 ? 0x2A : 0x2B;

        spi_transaction_t &data = flushTrans[i * 2 + 1];
        data.flags = SPI_TRANS_USE_TXDATA;
        data.length = 32;
        data.user = reinterpret_cast<void *>(kDcData);
        data.tx_data[0] = static_cast<uint8_t>(window[i][0] >> 8);
        data.tx_data[1] = static_cast<uint8_t>(window[i][0] & 0xFF);
        data.tx_data[2] = static_cast<uint8_t>(window[i][1] >> 8);
        data.tx_data[3] = static_cast<uint8_t>(window[i][1] & 0xFF);
    }

    flushTrans[4].flags = SPI_TRANS_USE_TXDATA;
    flushTrans[4].length = 8;
    flushTrans[4].tx_data[0] = 0x2C;  // RAM write

    const uint32_t width = static_cast<uint32_t>(area->x2 - area->x1 + 1);
    const uint32_t height = static_cast<uint32_t>(area->y2 - area->y1 + 1);
    flushTrans[5].length = width * height * sizeof(lv_color_t) * 8;  // in bits
    flushTrans[5].tx_buffer = colors;
    flushTrans[5].user = reinterpret_cast<void *>(kDcData | kFlushDone);

    for (spi_transaction_t &t : flushTrans) {
        ESP_ERROR_CHECK(spi_device_queue_trans(device, &t, portMAX_DELAY));
        pendingTrans++;
    }
}

void displaySetSleep(bool sleep) {
    // Blocking commands must not interleave with a queued DMA flush; let it finish.
    spi_transaction_t *done = nullptr;
    for (; pendingTrans; --pendingTrans) spi_device_get_trans_result(device, &done, portMAX_DELAY);

    if (sleep) {
        digitalWrite(kBacklightPin, LOW);
        writeCommand(0x28);  // Display off
        writeCommand(0x10);  // Sleep in
    } else {
        writeCommand(0x11);  // Sleep out
        delay(120);          // ST7789 needs 120 ms after sleep out to stabilise
        writeCommand(0x29);  // Display on
        digitalWrite(kBacklightPin, HIGH);
    }
}
