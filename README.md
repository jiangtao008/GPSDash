# GPSDash

基于 ESP32-S3 的手持 GPS 信息终端。设备通过 UART 接收 E108-GN02D GPS 模块输出的 NMEA 0183 数据，解析定位、卫星和运动信息，在 240×320 竖屏 TFT 上实时显示，用两个物理按键切换页面和操作。

## 功能

- 五个页面：INIT（初始化）、MAIN（主界面）、SATELLITES（卫星）、SKY PLOT（天空图）、RAW DATA（原始数据）
- 解析 GGA / RMC / GSA / GSV / VTG / ZDA 语句，带校验和检查
- 实时速度、最高速度、平均速度、累计距离统计，支持 km/h 与 mph 切换
- 速度曲线和海拔曲线
- 卫星信号强度与天空分布图，可按 ALL / GPS / BDS 过滤
- 原始 NMEA 数据查看，可暂停、按语句类型过滤
- 数据超时处理：5 秒无有效 NMEA 时清除定位数据，15 秒无 GSV 时清除卫星数据；行程统计和接收计数保留

## 目录结构

```text
GPSDash/
├── GPSDashFirmware/        PlatformIO 固件工程（Arduino + LVGL 8.3）
│   ├── platformio.ini
│   ├── include/lv_conf.h   LVGL 配置
│   └── src/
│       ├── main.cpp            GPS 解析、页面 UI、按键逻辑
│       └── display_driver.*    ST7789 屏幕驱动与 LVGL 刷新回调
├── hardware/               OpenSCAD 外壳模型
│   ├── enclosure_front.scad    外壳前面板（概念版）
│   └── screen_mount.scad       2.4 寸屏幕边框（试装用）
├── 需求文档_v1.0.md         完整需求说明
└── LICENSE
```

## 硬件

| 部件 | 型号 / 规格 |
|---|---|
| 主控 | ESP32-S3（esp32-s3-devkitc-1） |
| 屏幕 | 240×320 TFT，ST7789，SPI，RGB565 |
| GPS | E108-GN02D，UART，默认 9600 波特率 |
| 按键 | 独立按键 × 2 |

### 引脚分配

| 功能 | GPIO | 说明 |
|---|---|---|
| TFT BL / DC / RST | 7 / 8 / 9 | 背光、数据命令选择、复位 |
| TFT CS / MOSI / SCLK | 10 / 11 / 12 | SPI |
| GPS UART1 RX | 16 | 接 GPS TXD |
| GPS UART1 TX | 17 | 接 GPS RXD |
| KEY1 | 13 | 高电平有效，`INPUT_PULLDOWN`，另一端接 3V3 |
| KEY2 | 5 | 低电平有效，`INPUT_PULLUP`，另一端接 GND |

注意事项：

- GPS 与 ESP32 必须共地，1PPS 暂不连接。
- GPS 串口逻辑电平为 2.8V。ESP32-S3 TX 输出 3.3V，接线前需确认 GPS RXD 的耐压，必要时加电平转换。
- GPIO 13 / 5 / 16 / 17 为初步规划，接线前请对照所用开发板原理图，确认未被板载 Flash、PSRAM、USB 等占用。

## 编译与烧录

需要安装 [PlatformIO](https://platformio.org/)（CLI 或 VS Code 插件）。

```sh
cd GPSDashFirmware
pio run                 # 编译
pio run -t upload       # 烧录
pio device monitor      # 串口监视，115200 波特率
```

如果 GPS 模块的波特率被改过，修改 `src/main.cpp` 中的 `GPS_BAUD`。

## 按键操作

KEY1 负责页面切换，KEY2 负责页面内功能。

| 页面 | KEY1 短按 | KEY1 长按 | KEY2 短按 | KEY2 双击 | KEY2 长按 |
|---|---|---|---|---|---|
| INIT | 进入 MAIN | 进入 MAIN | - | - | - |
| MAIN | 下一页 SATELLITES | 进入 RAW DATA | 暂停 / 继续曲线 | 重置统计 | 切换 km/h / mph |
| SATELLITES | 下一页 SKY PLOT | 返回 MAIN | 切换卫星过滤 | - | - |
| SKY PLOT | 下一页 RAW DATA | 返回 SATELLITES | 切换卫星过滤 | - | - |
| RAW DATA | 回到 MAIN | 返回 SKY PLOT | 暂停 / 继续 | 切换语句过滤（ALL/GGA/RMC/GSA/GSV） | 清空数据 |

启动后停在 INIT 页面，收到有效 NMEA 语句后自动进入 MAIN，也可以按 KEY1 跳过等待。长按阈值 1 秒，双击间隔 300 毫秒，消抖 30 毫秒。

## 外壳模型

`hardware/` 下的模型使用 [OpenSCAD](https://openscad.org/) 打开，按 F6 渲染后导出 STL。屏幕尺寸为实测值；GPS、电池和按键位置仍是占位参数，拿到实际尺寸后再调整。

## 当前状态

这是第一版集成固件，适合用于联调。GPS 模块输出语句、屏幕控制器和预留引脚在烧录前都需要对照实际硬件确认，需求文档中也有若干硬件细节标为待确认。固件实现细节见 [GPSDashFirmware/README.md](GPSDashFirmware/README.md)，完整需求见 [需求文档_v1.0.md](需求文档_v1.0.md)。

## 许可证

[MIT](LICENSE)
