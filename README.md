# GPSDash

基于 ESP32-S3 的手持 GPS 信息终端。设备通过 UART 接收 E108-GN02D GPS 模块输出的 NMEA 0183 数据，解析定位、卫星和运动信息，在 240×320 竖屏 TFT 上实时显示，用两个物理按键切换页面和操作。

## 功能

- 六个页面：INIT（初始化）、RIDE（骑行）、MAIN（主界面）、SATELLITES（卫星）、SKY PLOT（天空图）、RAW DATA（原始数据），界面为中文
- 骑行页：环形速度表 + 时间 / 用时 / 距离 / 平均速度，支持自行车 / 电动车 / 汽车三种模式，电动车超过 25 km/h 时红色提醒
- 解析 GGA / RMC / GSA / GSV / VTG / ZDA 语句，带校验和检查
- 实时速度、最高速度、平均速度、累计距离统计，支持 km/h 与 mph 切换
- 速度曲线和海拔曲线
- 按星座区分卫星（GPS / 北斗 / GLONASS / Galileo / QZSS / SBAS），信号强度和天空图可按 全部 / GPS / 北斗 过滤
- 原始 NMEA 数据查看，可暂停、按语句类型过滤
- 数据超时处理：5 秒无有效 NMEA 时清除定位数据，15 秒无 GSV 时清除卫星数据；行程统计和接收计数保留
- 自动熄屏省电：120 秒无按键操作后关闭背光并让屏幕休眠，按任意键亮屏；熄屏期间 GPS 接收和统计照常进行，可用宏关闭

## 界面预览

以下截图由 `GPSDashFirmware/tools/preview/build.sh` 在电脑上用模拟数据渲染（2 倍尺寸），布局与设备上一致。

### 初始化页面 INIT

开机后显示系统、串口、NMEA 数据、卫星搜索和首次定位的状态。收到有效 NMEA 语句后自动进入骑行页，也可以按 KEY1 跳过。

<table>
  <tr>
    <td align="center"><img src="docs/images/1_init.png" width="240"><br>等待 GPS 数据</td>
    <td align="center"><img src="docs/images/1_init_receiving.png" width="240"><br>正在接收数据、搜索卫星</td>
  </tr>
</table>

### 骑行 RIDE
骑行时使用的页面。环形速度表显示当前速度和本次最高速度（琥珀色圆点），下方显示北京时间、骑行用时、距离和平均速度。用时只在定位有效、未暂停且速度不低于 2 km/h 时累计，平均速度不含停车时间；骑行统计独立于仪表盘的里程统计。KEY2 长按在自行车（0–50 km/h）、电动车（0–50 km/h，超过 `EBIKE_SPEED_LIMIT_KMH` 默认 25 km/h 时变红）、汽车（0–160 km/h，页名变为“驾驶”）之间切换，模式断电保存。
以下为设计效果图（同一套 LVGL 配置渲染），详见 `aidlc-docs/骑行页面.md`。
<table>
  <tr>
    <td align="center"><img src="aidlc-docs/images/骑行页面/A1_gauge_bike.png" width="240"><br>自行车</td>
    <td align="center"><img src="aidlc-docs/images/骑行页面/A4_gauge_paused.png" width="240"><br>已暂停</td>
    <td align="center"><img src="aidlc-docs/images/骑行页面/A5_gauge_nofix.png" width="240"><br>等待定位</td>
  </tr>
  <tr>
    <td align="center"><img src="aidlc-docs/images/骑行页面/A2_gauge_ebike_overspeed.png" width="240"><br>电动车超速</td>
    <td align="center"><img src="aidlc-docs/images/骑行页面/A3_gauge_car.png" width="240"><br>汽车</td>
  </tr>
</table>
### 仪表盘 MAIN

显示当前速度、最高和平均速度、速度和海拔趋势曲线、里程、海拔、卫星数、经纬度和 HDOP。失去定位时速度显示为 `--.-`，位置标记为“已过期”。

<table>
  <tr>
    <td align="center"><img src="docs/images/2_main.png" width="240"><br>3D 定位中</td>
    <td align="center"><img src="docs/images/2_main_nofix.png" width="240"><br>未定位，曲线已暂停</td>
    <td align="center"><img src="docs/images/2_main_transition.png" width="240"><br>页面切换过渡</td>
  </tr>
</table>

### 卫星信号 SATELLITES

顶部统计可见卫星数、使用卫星数、定位类型和 HDOP，下方按信号强度（C/N0）列出卫星，颜色区分星座。KEY2 切换星座过滤。

<table>
  <tr>
    <td align="center"><img src="docs/images/3_satellites.png" width="240"><br>全部星座</td>
    <td align="center"><img src="docs/images/3_satellites_bds.png" width="240"><br>只看北斗</td>
  </tr>
</table>

### 天空图 SKY PLOT

按方位角和仰角把卫星画在圆形天空图上，实心点为参与定位的卫星，空心点为仅可见的卫星。

<img src="docs/images/4_sky.png" width="240">

### 原始数据 RAW DATA

显示接收字节数、语句数、校验错误数和最近的 NMEA 原始语句，用于调试模块输出。KEY2 短按暂停，双击切换语句过滤。

<table>
  <tr>
    <td align="center"><img src="docs/images/5_raw.png" width="240"><br>实时滚动</td>
    <td align="center"><img src="docs/images/5_raw_paused_gga.png" width="240"><br>已暂停，过滤 GGA</td>
  </tr>
</table>

## 目录结构

```text
GPSDash/
├── GPSDashFirmware/        PlatformIO 固件工程（Arduino + LVGL 8.3）
│   ├── platformio.ini
│   ├── include/lv_conf.h   LVGL 配置
│   ├── src/
│   │   ├── main.cpp            GPS 解析、按键逻辑
│   │   ├── ui.cpp / ui.h       全部 LVGL 页面
│   │   ├── gps_state.h         main.cpp 与 ui.cpp 共享的状态
│   │   ├── ui_text.h           界面文字
│   │   ├── ui_theme.h          配色、字体、图片声明
│   │   ├── fonts/              生成的字体文件
│   │   ├── assets/             生成的图片资源
│   │   └── display_driver.*    ST7789 屏幕驱动与 LVGL 刷新回调
│   └── tools/
│       ├── gen_fonts.sh        生成字体（修改 ui_text.h 后需重新运行）
│       ├── gen_assets.py       生成图片资源
│       └── preview/build.sh    在电脑上渲染界面截图
├── hardware/               OpenSCAD 外壳模型
│   ├── enclosure_front.scad    外壳前面板（概念版）
│   └── screen_mount.scad       2.4 寸屏幕边框（试装用）
├── aidlc-docs/             UI 设计方案
├── docs/images/            README 使用的界面截图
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

### 不接开发板预览界面

`tools/preview/build.sh` 用电脑上的编译器和模拟数据渲染全部页面，输出 PNG 到 `tools/preview/out/`。需要 clang 或 gcc、python3 + Pillow，并先运行一次 `pio pkg install` 下载 LVGL 源码。

```sh
cd GPSDashFirmware
pio pkg install
tools/preview/build.sh
```

界面改动后如需更新 README 截图，把 `tools/preview/out/` 下的 PNG 复制到根目录的 `docs/images/`。

## 按键操作

KEY1 负责页面切换，KEY2 负责页面内功能。

| 页面 | KEY1 短按 | KEY1 长按 | KEY2 短按 | KEY2 双击 | KEY2 长按 |
|---|---|---|---|---|---|
| INIT | 进入 RIDE | 进入 RIDE | - | - | - |
| RIDE | 下一页 MAIN | 进入 RAW DATA | 暂停 / 继续计时 | 骑行统计清零 | 切换 自行车 / 电动车 / 汽车 |
| MAIN | 下一页 SATELLITES | 返回 RIDE | 暂停 / 继续曲线 | 重置统计 | 切换 km/h / mph |
| SATELLITES | 下一页 SKY PLOT | 返回 MAIN | 切换卫星过滤 | - | - |
| SKY PLOT | 下一页 RAW DATA | 返回 SATELLITES | 切换卫星过滤 | - | - |
| RAW DATA | 回到 RIDE | 返回 SKY PLOT | 暂停 / 继续 | 切换语句过滤（ALL/GGA/RMC/GSA/GSV） | 清空数据 |

启动后停在 INIT 页面，收到有效 NMEA 语句后自动进入 RIDE（INIT 至少显示 1.5 秒），也可以按 KEY1 跳过等待。长按阈值 1 秒，双击间隔 300 毫秒，消抖 30 毫秒。

### 自动熄屏

120 秒没有按键操作时自动熄屏（关背光 + 屏幕休眠）。熄屏后按 KEY1 或 KEY2 的第一下只负责亮屏，不执行上表中的功能；亮屏后再按才是正常操作。熄屏期间 GPS 接收、行程统计和曲线记录不中断。
在 RIDE 页面上，速度不低于 2 km/h 也算作操作：骑行中不熄屏，停车 120 秒后熄屏，再次出发时自动亮屏。

开关和时长在 `src/main.cpp` 顶部：

| 宏 | 默认值 | 说明 |
|---|---|---|
| `SCREEN_SLEEP_ENABLED` | `1` | 设为 `0` 关闭熄屏 |
| `SCREEN_SLEEP_TIMEOUT_MS` | `120000UL` | 无操作多久后熄屏（毫秒） |

也可以不改源码，在 `platformio.ini` 的 `build_flags` 中加 `-DSCREEN_SLEEP_ENABLED=0` 或 `-DSCREEN_SLEEP_TIMEOUT_MS=60000UL` 覆盖。设计说明见 [aidlc-docs/自动熄屏省电.md](aidlc-docs/自动熄屏省电.md)。

## 外壳模型

`hardware/` 下的模型使用 [OpenSCAD](https://openscad.org/) 打开，按 F6 渲染后导出 STL。屏幕尺寸为实测值；GPS、电池和按键位置仍是占位参数，拿到实际尺寸后再调整。

## 当前状态

这是第一版集成固件，适合用于联调。GPS 模块输出语句、屏幕控制器和预留引脚在烧录前都需要对照实际硬件确认，需求文档中也有若干硬件细节标为待确认。固件实现细节见 [GPSDashFirmware/README.md](GPSDashFirmware/README.md)，完整需求见 [需求文档_v1.0.md](需求文档_v1.0.md)。

## 许可证

[MIT](LICENSE)
