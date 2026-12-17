#pragma once

#include <Arduino.h>
#include <lvgl.h>

// 壁纸：静态预设 / 8bpp 索引格式（AWF）静态图 / 动态壁纸
//
// 动态壁纸有两种：
//   1. 程序化动画（内置，零存储）：极光 / 星空 / 流云 / 呼吸
//   2. 自定义 AWF 帧序列（PC 端由 GIF 转换，8bpp 索引 + 256 色全局调色板）
//
// 选 8bpp 索引的原因：帧体积只有 RGB565 的一半（76.8KB），播放时只需一次
// 查表展开（约 1ms），比 MJPEG/GIF 解码省一个数量级。
namespace wallpaper {

constexpr int kW = 320;
constexpr int kH = 240;
constexpr int kBytes = kW * kH * 2;
constexpr int kIndexBytes = kW * kH;  // 8bpp 单帧
constexpr int kPresetCount = 5;
constexpr int kAnimCount = 4;        // 程序化动态壁纸数量
constexpr int kMaxAnimFrames = 30;   // 自定义动画帧数上限

void begin();
void attach(lv_obj_t* screen);
void tick();  // 主循环调用：到点生成下一帧
uint32_t animFrameCounter();  // 已生成帧数（自检用）
void debugInfo();                // 动画/分区自检
void testPattern();              // 显示通路自检（8 条色条）
const uint16_t* debugFrame();    // 当前 RGB565 显示缓冲（自检）
const uint16_t* debugPalette();  // 当前动画调色板（自检）

// 静态
void applyPreset(int index);
bool applyCustom();
int current();  // 0..4 预设，5 自定义静态，10..13 动态预设，14 自定义 AWF
bool hasCustom();
bool hasAnimation();
const char* presetName(int index);
const char* animName(int index);
uint16_t presetColor(int index, int which);

// 动态预设
void applyAnimPreset(int index);

// ---- BLE 传图：静态（RGB565）----
bool transferBegin(uint32_t total, uint16_t w, uint16_t h);
bool transferData(const uint8_t* data, size_t len);
bool transferCommit();

// ---- BLE 传图：动态 AWF（8bpp 索引 + 调色板）----
bool animTransferBegin(uint16_t frames, uint8_t fps);
bool animTransferPalette(const uint8_t* data, size_t len);
bool animTransferData(const uint8_t* data, size_t len);
bool animTransferCommit();

uint32_t transferReceived();
uint32_t transferTotal();
int transferState();  // 0 空闲 1 接收中 2 完成 3 出错

}  // namespace wallpaper
