/*
 * ui_text.h
 * All on-screen text of the GPSDash UI, in one place.
 *
 * This project intentionally uses Chinese UTF-8 string literals here (approved
 * exception to the "no Chinese string literals" rule). Other files reference
 * these constants only.
 *
 * tools/gen_fonts.sh extracts every non-ASCII character from this file to build
 * the subset fonts in src/fonts/. After adding or changing text, re-run it,
 * otherwise new characters render as empty boxes.
 */
#pragma once

namespace txt {

// Page titles
inline constexpr char kPageInit[] = "启动";
inline constexpr char kPageRide[] = "骑行";
inline constexpr char kPageDrive[] = "驾驶";
inline constexpr char kPageMain[] = "仪表盘";
inline constexpr char kPageSats[] = "卫星信号";
inline constexpr char kPageSky[] = "天空图";
inline constexpr char kPageRaw[] = "原始数据";

// Fix status chip
inline constexpr char kFix3d[] = "3D定位";
inline constexpr char kFix2d[] = "2D定位";
inline constexpr char kFixOk[] = "已定位";
inline constexpr char kNoFix[] = "未定位";
inline constexpr char kTimeout[] = "数据超时";

// Key hints (rotate in the footer)
inline constexpr char kHintSkip[] = "K1 跳过";
inline constexpr char kHintPage[] = "K1 翻页 · 长按上一页";
inline constexpr char kHintRideTimer[] = "K2 暂停计时 · 双击清零";
inline constexpr char kHintRideMode[] = "K2 长按 切换模式";
inline constexpr char kHintMainCurve[] = "K2 暂停曲线 · 双击清零";
inline constexpr char kHintMainUnit[] = "K2 长按 切换单位";
inline constexpr char kHintConstellation[] = "K2 切换星座";
inline constexpr char kHintRawPause[] = "K2 暂停 · 双击过滤";
inline constexpr char kHintRawClear[] = "K2 长按 清屏";

// INIT
inline constexpr char kSubtitle[] = "GNSS 定位终端";
inline constexpr char kRowSystem[] = "系统";
inline constexpr char kRowUart[] = "串口 UART";
inline constexpr char kRowNmea[] = "NMEA 数据";
inline constexpr char kRowSats[] = "卫星搜索";
inline constexpr char kRowFix[] = "首次定位";
inline constexpr char kReady[] = "就绪";
inline constexpr char kReceiving[] = "接收中";
inline constexpr char kWaiting[] = "等待";
inline constexpr char kSearching[] = "搜索中";
inline constexpr char kSatCountFmt[] = "%02u 颗";
inline constexpr char kLocked[] = "已锁定";
inline constexpr char kElapsedFmt[] = "已用时 %02lu:%02lu";

// RIDE
inline constexpr char kModeBike[] = "自行车";
inline constexpr char kModeEbike[] = "电动车";
inline constexpr char kModeCar[] = "汽车";
inline constexpr char kClock[] = "时间";
inline constexpr char kRideTime[] = "用时";
inline constexpr char kDistance[] = "距离";
inline constexpr char kOverSpeedFmt[] = "超速 限速 %d";
// MAIN
inline constexpr char kSpeed[] = "当前速度";
inline constexpr char kWaitFix[] = "等待定位";
inline constexpr char kMax[] = "最高";
inline constexpr char kAvg[] = "平均";
inline constexpr char kSpeedTrend[] = "速度趋势";
inline constexpr char kAltTrend[] = "海拔趋势";
inline constexpr char kTrip[] = "里程";
inline constexpr char kAltitude[] = "海拔";
inline constexpr char kSatellites[] = "卫星";
inline constexpr char kPosition[] = "位置";
inline constexpr char kNorth[] = "北纬";
inline constexpr char kSouth[] = "南纬";
inline constexpr char kEast[] = "东经";
inline constexpr char kWest[] = "西经";
inline constexpr char kStale[] = "已过期";

// SATELLITES
inline constexpr char kVisible[] = "可见";
inline constexpr char kUsed[] = "使用";
inline constexpr char kFixMode[] = "定位";
inline constexpr char kSignal[] = "信号强度";
inline constexpr char kFilterAll[] = "全部";
inline constexpr char kFilterGps[] = "GPS";
inline constexpr char kFilterBds[] = "北斗";
inline constexpr char kMoreFmt[] = "另有 %u 颗";
inline constexpr char kNoSats[] = "暂无卫星";
inline constexpr char kLegendBars[] = "实色 参与定位 · 暗色 仅可见";
inline constexpr char kLegendDots[] = "实心 参与定位 · 空心 仅可见";

// SKY
inline constexpr char kDirN[] = "北";
inline constexpr char kDirE[] = "东";
inline constexpr char kDirS[] = "南";
inline constexpr char kDirW[] = "西";
inline constexpr char kSkyInfoFmt[] = "可见 %02u · 使用 %02u · %s";
inline constexpr char kNoSatsFound[] = "未发现卫星";

// RAW
inline constexpr char kRx[] = "接收";
inline constexpr char kSentences[] = "语句";
inline constexpr char kErrors[] = "错误";
inline constexpr char kLive[] = "实时";
inline constexpr char kPaused[] = "已暂停";
inline constexpr char kFilter[] = "过滤";

}  // namespace txt
