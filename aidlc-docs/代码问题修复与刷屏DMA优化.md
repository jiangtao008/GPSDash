# 代码问题修复与刷屏 DMA 优化

- 范围：`GPSDashFirmware/src` 的 `main.cpp`、`ui.cpp`、`gps_state.h`、`display_driver.{h,cpp}`
- 已确认：修复代码审查第一部分第 1～6、8 条；第 7 条（`0xB6` 初始化命令）暂不处理；性能部分只做刷屏（SPI 提速 + DMA）

## 1. 改动设计

| # | 问题 | 方案 |
|---|---|---|
| 1 | 启动页"已用时"混用 `lv_tick` 与 `millis()`，开机首帧下溢 | `lv_init()` 后先 `lv_tick_inc(millis())`，让 LVGL 时钟与 `millis()` 对齐，`ui.cpp` 公式不变 |
| 2 | 静止漂移累计里程 | 速度低于 `MIN_MOVING_KMH`（2 km/h）时只更新参考点，不累加距离 |
| 3 | 空字段被 `atof` 解析成 0；`fix`/`speed` 多语句互相覆盖 | 新增 `fieldFloat()`，空字段返回 NaN；速度、航向只在字段非空时更新；`fix = ggaFix \|\| rmcFix` |
| 4 | 数据超时后时间停住 | 超时时清 `timeValid`，顶部显示 `--:--:--` |
| 5 | 时区写死 +8 | `gps_state.h` 新增 `UTC_OFFSET_MINUTES`，按分钟换算并处理跨零点 |
| 6 | K2 单击延迟、跨页误触发 | 只在 MAIN / RAW（双击有功能）开启双击检测；K1 翻页时丢弃 K2 未决单击 |
| 8 | `buildFrame()`/`refreshPage()` 依赖全局 `page` | `ui.cpp` 内部记录 `shownPage`，以 `uiShowPage(p)` 的参数为准 |
| 刷屏 | `SPI.writeBytes` 阻塞，双缓冲无效，20 MHz | 改用 ESP-IDF `spi_master` + DMA，40 MHz；每次刷新排队 6 个事务（CASET/数据/RASET/数据/RAMWR/像素），`pre_cb` 切 DC，像素事务的 `post_cb` 调 `lv_disp_flush_ready()`，渲染与传输并行 |

## 2. 验收标准（EARS）

- 当设备上电进入启动页时，系统应显示从 `00:00` 开始递增的已用时，不出现异常大的数值。
- 当速度低于 2 km/h 时，系统不应累加里程。
- 当 NMEA 语句的海拔、HDOP、速度或航向字段为空时，系统不应把该值显示或记录为 0。
- 当 GGA 与 RMC 在同一秒内对定位状态给出不同结论时，定位状态芯片不应来回闪烁。
- 当 GPS 数据超时（5 秒无语句）时，系统应把顶部时间显示为 `--:--:--`。
- 系统应按 `UTC_OFFSET_MINUTES` 显示本地时间，并在跨越零点时正确回绕。
- 当处于卫星页或天空图页时，系统应在 K2 释放后立即切换星座过滤，不等待双击窗口。
- 当 K1 翻页时，系统不应把上一页尚未确认的 K2 单击作用到新页面。
- 当 LVGL 刷新屏幕时，系统应通过 DMA 异步发送像素，并在传输完成后通知 LVGL；画面内容与改动前一致。
- 如果 40 MHz 下出现花屏或颜色错误，把 `display_driver.cpp` 的 `kSpiFrequency` 降回 20 MHz 即可回退。
