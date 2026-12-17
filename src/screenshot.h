#pragma once

#include <Arduino.h>

// 屏幕截图：把当前 LVGL 画面抓成 RGB565，编码后由 BLE 通知发给电脑。
//
// 抓屏原理：临时让 flush 回调把像素同时拷进 PSRAM 缓冲，然后强制整屏刷新一次。
// 编码：优先 RLE（界面大面积纯色时非常小），RLE 反而更大时退回原始 RGB565。
namespace screenshot {

constexpr int kW = 320;
constexpr int kH = 240;
constexpr size_t kRawBytes = (size_t)kW * kH * 2;
constexpr size_t kEncCap = 240 * 1024;
constexpr uint8_t kFormatRaw = 0;
constexpr uint8_t kFormatRle = 1;

void begin();
bool ready();

// 由 flush 回调调用：把刚刷新的区域拷进抓屏缓冲
void captureArea(int x1, int y1, int x2, int y2, const uint16_t* pixels);

// 抓一帧并编码。返回 false 表示抓屏失败。
bool capture(bool force_raw = false);

const uint8_t* data();
size_t size();
uint8_t format();
uint16_t width();
uint16_t height();

}  // namespace screenshot
