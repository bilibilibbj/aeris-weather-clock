#include "screenshot.h"

#include <esp32-hal-psram.h>
#include <lvgl.h>

namespace {

uint16_t* capBuf = nullptr;   // 抓屏用 RGB565 整屏缓冲
uint8_t* outBuf = nullptr;    // 编码结果
size_t outLen = 0;
uint8_t outFormat = screenshot::kFormatRaw;

// 抓屏状态：由 flush 回调填充
volatile bool capArmed = false;
volatile bool capDone = false;

// RLE：每条记录 3 字节 = 颜色(2, 小端) + 重复次数(1)
size_t rleEncode(const uint16_t* px, size_t count, uint8_t* out, size_t cap) {
  size_t o = 0;
  size_t i = 0;
  while (i < count) {
    const uint16_t color = px[i];
    size_t run = 1;
    while (i + run < count && px[i + run] == color && run < 255) ++run;
    if (o + 3 > cap) return 0;  // 放不下
    out[o++] = (uint8_t)(color & 0xFF);
    out[o++] = (uint8_t)(color >> 8);
    out[o++] = (uint8_t)run;
    i += run;
  }
  return o;
}

}  // namespace

namespace screenshot {

void begin() {
  if (capBuf) return;
  capBuf = (uint16_t*)ps_malloc(kRawBytes);
  outBuf = (uint8_t*)ps_malloc(kEncCap);
  if (!capBuf || !outBuf) {
    Serial0.println("[shot] psram alloc failed");
    if (capBuf) {
      free(capBuf);
      capBuf = nullptr;
    }
    if (outBuf) {
      free(outBuf);
      outBuf = nullptr;
    }
    return;
  }
  Serial0.printf("[shot] ready buf=%uKB\n", (unsigned)((kRawBytes + kEncCap) / 1024));
}

bool ready() { return capBuf != nullptr && outBuf != nullptr; }

}  // namespace

namespace screenshot {

void captureArea(int x1, int y1, int x2, int y2, const uint16_t* pixels) {
  if (!capArmed || !capBuf || !pixels) return;
  const int w = x2 - x1 + 1;
  for (int y = y1; y <= y2; ++y) {
    if (y < 0 || y >= kH) continue;
    const int px = x1 < 0 ? 0 : x1;
    const int n = (x2 >= kW ? kW - 1 : x2) - px + 1;
    if (n <= 0) continue;
    memcpy(capBuf + (size_t)y * kW + px,
           pixels + (size_t)(y - y1) * w + (px - x1), (size_t)n * 2);
  }
  if (y2 >= kH - 1) capDone = true;
}

bool capture(bool force_raw) {
  if (!ready()) return false;

  capDone = false;
  capArmed = true;
  // 整屏失效后同步刷新一次，flush 回调会把内容拷进 capBuf
  lv_obj_invalidate(lv_scr_act());
  lv_obj_invalidate(lv_layer_top());
  for (int i = 0; i < 3 && !capDone; ++i) {
    lv_refr_now(nullptr);
    delay(20);
  }
  capArmed = false;

  if (!capDone) {
    Serial0.println("[shot] refresh incomplete");
    return false;
  }

  // 电脑端要求原始数据时直接给 RGB565（省设备 CPU，PC 负责生成）
  if (force_raw) {
    memcpy(outBuf, capBuf, kRawBytes);
    outLen = kRawBytes;
    outFormat = kFormatRaw;
    Serial0.printf("[shot] captured raw %u bytes\n", (unsigned)outLen);
    return true;
  }

  // 否则先试 RLE，压不动就直接发原始数据
  const size_t rleLen = rleEncode(capBuf, (size_t)kW * kH, outBuf, kEncCap);
  if (rleLen > 0 && rleLen < kRawBytes) {
    outLen = rleLen;
    outFormat = kFormatRle;
  } else {
    memcpy(outBuf, capBuf, kRawBytes);
    outLen = kRawBytes;
    outFormat = kFormatRaw;
  }

  Serial0.printf("[shot] captured %u bytes (fmt=%u, raw=%u)\n", (unsigned)outLen,
                 (unsigned)outFormat, (unsigned)kRawBytes);
  return true;
}

const uint8_t* data() { return outBuf; }
size_t size() { return outLen; }
uint8_t format() { return outFormat; }
uint16_t width() { return kW; }
uint16_t height() { return kH; }

}  // namespace screenshot
