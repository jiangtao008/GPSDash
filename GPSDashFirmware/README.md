# GPSDashFirmware

PlatformIO firmware project for the ESP32-S3 GPS terminal. The project uses Arduino, LVGL 8.3, UART1 for the GPS receiver, and the GPIO assignments from `需求文档_v1.0.md`.

## Build

Open this folder as the PlatformIO project, then run:

```sh
pio run
pio run -t upload
pio device monitor
```

`platformio.ini` includes the ESP32-S3 target, Arduino framework, LVGL dependency, 115200 baud monitor, 921600 baud upload, GNU++17, and a 16 KB Arduino loop-task stack.

## Current implementation

- Five LVGL screens: INIT, MAIN, SATELLITES, SKY PLOT, and RAW DATA. The firmware starts on INIT; a valid NMEA sentence advances to MAIN, and KEY1 can skip the wait.
- UART1 NMEA reception with checksum checking and GGA/RMC/GSA/GSV/VTG/ZDA parsing.
- Basic speed, distance, and history tracking; satellite signal and sky-position display.
- Non-blocking debounced keys with short, long, and double-click actions.
- GPS reception continues while changing screens or pausing the RAW view.

## Hardware adapter note

The display adapter in `src/display_driver.cpp` follows the verified ST7789 raw-SPI initialization in `/Users/tao/project/HouseTemp/ble_gateway`: GPIO 7–12, 20 MHz SPI, RGB565, `RAMCTRL (0x0A, 0x82)`, and inversion enabled. LVGL uses the same 240×320 display and flush callback pattern. If the reference project changes its panel setup, update this adapter only.

This is a first integrated firmware baseline. GPS module sentence output, LCD controller, and the reserved GPIO assignments should be checked against the actual board/module before flashing. The requirements document itself marks several hardware details as pending confirmation.

## Display and GPIO settings

The display adapter matches the ST7789 and RGB565 setup in the existing `ble_gateway` project and uses BL/DC/RST/CS/MOSI/SCLK GPIO 7/8/9/10/11/12. GPS UART1 is RX 16 / TX 17; the default baud rate is 9600 (change `GPS_BAUD` in `src/main.cpp` only if the module was reconfigured); PPS is currently left unconnected; KEY1 is active-high on GPIO 13 (use INPUT_PULLDOWN); KEY2 is active-low on GPIO 5 (use INPUT_PULLUP). These pins are provisional per the requirements and should be checked against the exact dev board before connecting hardware.


Live data timeout policy: GPS fix data expires after 5 seconds without a valid NMEA sentence; satellite details expire after 15 seconds without a GSV sentence. Trip statistics and cumulative receive counters are preserved.
