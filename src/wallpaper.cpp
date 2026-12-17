#include "wallpaper.h"

#include <Preferences.h>
#include <esp32-hal-psram.h>
#include <esp_partition.h>

#include <cstring>

namespace {

constexpr uint32_t kMagic = 0x41574C4Cu;   // 静态壁纸 "LWLA"
constexpr uint32_t kAwfMagic = 0x31465741; // "AWF1"
constexpr uint32_t kStaticOffset = 0;
constexpr size_t kStaticRegion = 0x28000;  // 160KB 给静态图
constexpr uint32_t kAnimOffset = 0x28000;  // AWF 从 160KB 开始
constexpr int kAwfHeader = 12 + 512;       // magic + w/h/fps/frames + palette
constexpr int kMaxLayers = 4;

uint16_t* imgBuf = nullptr;  // 显示用 RGB565（PSRAM）
uint8_t* rxBuf = nullptr;    // 接收缓冲（PSRAM）
uint8_t* idxBuf = nullptr;   // 8bpp 单帧索引（播放用，PSRAM）
uint8_t* awfAccum = nullptr; // 动画接收累加（独立，避免被播放覆盖）
lv_img_dsc_t dsc;
lv_obj_t* layers[kMaxLayers] = {};
int layerCount = 0;

int curKind = 0;  // 0..4 静态预设 5 静态自定义 10..13 动态预设 14 动态 AWF
Preferences prefs;
const esp_partition_t* blobPart = nullptr;

// 动态壁纸状态
bool animActive = false;
int animMode = 0;  // 0 = 程序化, 1 = AWF 帧序列
int animPreset = 0;
uint8_t animFps = 10;
uint16_t awfFrames = 0;
uint16_t animFrameIdx = 0;
int8_t animDir = 1;
uint32_t lastFrameMs = 0;
uint32_t animPhase = 0;
uint32_t frameCount = 0;
uint16_t animPal[256] = {};

// 传输
uint32_t rxOffset = 0;
uint32_t rxTotal = 0;
int rxState = 0;
uint16_t awfRxFrames = 0;
uint8_t awfRxFps = 10;
uint16_t awfRxFrame = 0;
size_t palOffset = 0;

const char* animNames[wallpaper::kAnimCount] = {"极光", "星空", "流云", "呼吸"};

inline uint16_t rgb565(int r, int g, int b) {
  return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

uint16_t lerp565(uint16_t a, uint16_t b, int t) {
  const int ar = (a >> 11) & 0x1F, ag = (a >> 5) & 0x3F, ab = a & 0x1F;
  const int br = (b >> 11) & 0x1F, bg = (b >> 5) & 0x3F, bb = b & 0x1F;
  const int r = ar + ((br - ar) * t) / 255;
  const int g = ag + ((bg - ag) * t) / 255;
  const int bl = ab + ((bb - ab) * t) / 255;
  return (uint16_t)((r << 11) | (g << 5) | bl);
}

struct Preset {
  const char* name;
  uint16_t stops[3];
  int stopCount;
};

Preset presets[wallpaper::kPresetCount] = {
    {"深空", {rgb565(5, 7, 12), rgb565(14, 27, 51), 0}, 2},
    {"晚霞", {rgb565(35, 16, 46), rgb565(122, 46, 58), rgb565(242, 166, 90)}, 3},
    {"森林", {rgb565(5, 20, 14), rgb565(15, 51, 37), rgb565(30, 90, 60)}, 3},
    {"极简", {rgb565(10, 11, 14), rgb565(18, 22, 28), 0}, 2},
    {"极光", {rgb565(4, 18, 28), rgb565(11, 58, 74), rgb565(30, 140, 122)}, 3},
};

// 程序化动画用的正弦查表（int8，一次性生成）
int8_t sinLut[256];
bool sinLutReady = false;

void buildSinLut() {
  for (int i = 0; i < 256; ++i) {
    sinLut[i] = (int8_t)(127.0f * sinf((float)i * 6.2831853f / 256.0f));
  }
  sinLutReady = true;
}

void generateStaticPreset(int index) {
  if (!imgBuf) return;
  if (index < 0 || index >= wallpaper::kPresetCount) index = 0;
  const Preset& p = presets[index];

  for (int y = 0; y < wallpaper::kH; ++y) {
    uint16_t color;
    if (p.stopCount <= 2) {
      color = lerp565(p.stops[0], p.stops[1], (y * 255) / (wallpaper::kH - 1));
    } else {
      const int half = wallpaper::kH / 2;
      color = (y < half)
                  ? lerp565(p.stops[0], p.stops[1], (y * 255) / (half - 1))
                  : lerp565(p.stops[1], p.stops[2],
                            ((y - half) * 255) / (wallpaper::kH - half - 1));
    }
    uint16_t* row = imgBuf + (size_t)y * wallpaper::kW;
    for (int x = 0; x < wallpaper::kW; ++x) row[x] = color;
  }

  if (index == 0) {
    uint32_t seed = 0x1234567u;
    for (int i = 0; i < 70; ++i) {
      seed = seed * 1664525u + 1013904223u;
      const int x = (int)((seed >> 8) % wallpaper::kW);
      seed = seed * 1664525u + 1013904223u;
      const int y = (int)((seed >> 8) % (wallpaper::kH / 2));
      const uint16_t star =
          (i % 7 == 0) ? rgb565(200, 220, 255) : rgb565(120, 140, 170);
      for (int dy = 0; dy < 2; ++dy) {
        for (int dx = 0; dx < 2; ++dx) {
          const int px = x + dx, py = y + dy;
          if (px < wallpaper::kW && py < wallpaper::kH) {
            imgBuf[(size_t)py * wallpaper::kW + px] = star;
          }
        }
      }
    }
  }
}

// ---------------- 程序化动态壁纸（零存储）----------------
void renderProcedural(int kind, uint32_t phase) {
  if (!imgBuf) return;
  if (!sinLutReady) buildSinLut();

  // 每帧先算一条 256 级色带，再按查表写像素，避免逐像素做浮点运算
  uint16_t ramp[256];
  uint16_t c0, c1;
  switch (kind) {
    case 0:  // 极光：青绿 → 深蓝
      c0 = rgb565(4, 24, 34);
      c1 = rgb565(40, 210, 180);
      break;
    case 1:  // 星空：近黑 → 深蓝
      c0 = rgb565(2, 4, 10);
      c1 = rgb565(28, 44, 86);
      break;
    case 2:  // 流云：紫蓝 → 暖白
      c0 = rgb565(16, 18, 44);
      c1 = rgb565(160, 176, 220);
      break;
    default:  // 呼吸：深蓝 → 青
      c0 = rgb565(4, 10, 20);
      c1 = rgb565(30, 120, 140);
      break;
  }
  for (int i = 0; i < 256; ++i) ramp[i] = lerp565(c0, c1, i);

  const int p1 = (int)(phase & 0xFF);
  const int p2 = (int)((phase * 2) & 0xFF);

  if (kind == 1) {
    // 星空：先铺底色，再画移动的星点
    for (int y = 0; y < wallpaper::kH; ++y) {
      const int t = (y * 255) / (wallpaper::kH - 1);
      uint16_t color = ramp[t >> 2];
      uint16_t* row = imgBuf + (size_t)y * wallpaper::kW;
      for (int x = 0; x < wallpaper::kW; ++x) row[x] = color;
    }
    uint32_t seed = 0x9E3779B9u;
    for (int i = 0; i < 90; ++i) {
      seed = seed * 1664525u + 1013904223u;
      const int baseX = (int)((seed >> 8) % wallpaper::kW);
      seed = seed * 1664525u + 1013904223u;
      const int y = (int)((seed >> 8) % wallpaper::kH);
      const int x = (baseX + (int)(phase * (1 + (i & 3)))) % wallpaper::kW;
      const uint16_t star = (i % 9 == 0) ? rgb565(230, 240, 255)
                                         : rgb565(120, 140, 180);
      for (int dy = 0; dy < 2; ++dy) {
        const int py = y + dy;
        if (py >= wallpaper::kH) break;
        imgBuf[(size_t)py * wallpaper::kW + x] = star;
        const int x2 = (x + 1) % wallpaper::kW;
        imgBuf[(size_t)py * wallpaper::kW + x2] = star;
      }
    }
    return;
  }

  if (kind == 3) {
    // 呼吸：整屏亮度缓慢起伏
    const int amp = 96 + (sinLut[(phase >> 1) & 0xFF] / 2);  // 32..160
    for (int y = 0; y < wallpaper::kH; ++y) {
      const int v = ((y * amp) / (wallpaper::kH - 1));
      const uint16_t color = ramp[v & 0xFF];
      uint16_t* row = imgBuf + (size_t)y * wallpaper::kW;
      for (int x = 0; x < wallpaper::kW; ++x) row[x] = color;
    }
    return;
  }

  // 极光 / 流云：二维正弦叠加
  for (int y = 0; y < wallpaper::kH; ++y) {
    const int rowBase = (y * 2 + p2) & 0xFF;
    uint16_t* row = imgBuf + (size_t)y * wallpaper::kW;
    if (kind == 0) {
      const int band = sinLut[(y + p1) & 0xFF] + 128;  // 0..255 纵向亮带
      for (int x = 0; x < wallpaper::kW; ++x) {
        const int a = sinLut[(x + p1) & 0xFF] + 128;
        const int b = sinLut[rowBase] + 128;
        int v = (a + b + band) / 3;
        row[x] = ramp[v & 0xFF];
      }
    } else {
      for (int x = 0; x < wallpaper::kW; ++x) {
        const int a = sinLut[(x / 2 + y + p1) & 0xFF] + 128;
        const int b = sinLut[rowBase] + 128;
        int v = (a + b) >> 1;
        row[x] = ramp[v & 0xFF];
      }
    }
  }
}

void refreshLayers() {
  for (int i = 0; i < layerCount; ++i) {
    if (layers[i]) lv_obj_invalidate(layers[i]);
  }
}

// ---------------- 分区读写 ----------------
bool blobPresent() {
  if (!blobPart) return false;
  uint32_t magic = 0, size = 0;
  if (esp_partition_read(blobPart, kStaticOffset, &magic, 4) != ESP_OK) {
    return false;
  }
  if (magic != kMagic) return false;
  if (esp_partition_read(blobPart, kStaticOffset + 4, &size, 4) != ESP_OK) {
    return false;
  }
  return size == (uint32_t)wallpaper::kBytes;
}

bool loadStaticBlob() {
  if (!imgBuf || !blobPresent()) return false;
  return esp_partition_read(blobPart, kStaticOffset + 8, imgBuf,
                            wallpaper::kBytes) == ESP_OK;
}

bool saveStaticBlob() {
  if (!blobPart || !rxBuf) return false;
  const uint32_t magic = kMagic;
  const uint32_t size = (uint32_t)wallpaper::kBytes;
  if (esp_partition_erase_range(blobPart, kStaticOffset, kStaticRegion) !=
      ESP_OK) {
    return false;
  }
  if (esp_partition_write(blobPart, kStaticOffset, &magic, 4) != ESP_OK) {
    return false;
  }
  if (esp_partition_write(blobPart, kStaticOffset + 4, &size, 4) != ESP_OK) {
    return false;
  }
  return esp_partition_write(blobPart, kStaticOffset + 8, rxBuf,
                             wallpaper::kBytes) == ESP_OK;
}

// AWF 头：magic(4) w(2) h(2) fps(1) rsv(1) frames(2) palette(512)
bool awfReadHeader() {
  if (!blobPart) return false;
  uint8_t hdr[kAwfHeader];
  if (esp_partition_read(blobPart, kAnimOffset, hdr, sizeof(hdr)) != ESP_OK) {
    return false;
  }
  uint32_t magic;
  memcpy(&magic, hdr, 4);
  if (magic != kAwfMagic) return false;
  uint16_t w, h, frames;
  memcpy(&w, hdr + 4, 2);
  memcpy(&h, hdr + 6, 2);
  memcpy(&frames, hdr + 10, 2);
  if (w != wallpaper::kW || h != wallpaper::kH || frames == 0 ||
      frames > wallpaper::kMaxAnimFrames) {
    return false;
  }
  awfFrames = frames;
  animFps = hdr[8] ? hdr[8] : 10;
  memcpy(animPal, hdr + 12, 512);
  return true;
}

bool awfWriteHeader() {
  if (!blobPart) return false;
  uint8_t hdr[kAwfHeader];
  uint32_t magic = kAwfMagic;
  uint16_t w = wallpaper::kW, h = wallpaper::kH;
  memcpy(hdr, &magic, 4);
  memcpy(hdr + 4, &w, 2);
  memcpy(hdr + 6, &h, 2);
  hdr[8] = awfRxFps;
  hdr[9] = 0;
  memcpy(hdr + 10, &awfRxFrames, 2);
  memcpy(hdr + 12, animPal, 512);
  return esp_partition_write(blobPart, kAnimOffset, hdr, sizeof(hdr)) == ESP_OK;
}

void expandIndexed() {
  if (!imgBuf || !idxBuf) return;
  const int n = wallpaper::kIndexBytes;
  uint16_t* out = imgBuf;
  const uint8_t* in = idxBuf;
  for (int i = 0; i < n; ++i) out[i] = animPal[in[i]];
}

bool awfLoadFrame(uint16_t index) {
  if (!blobPart || !idxBuf || index >= awfFrames) return false;
  const uint32_t off = kAnimOffset + kAwfHeader +
                       (uint32_t)index * wallpaper::kIndexBytes;
  if (esp_partition_read(blobPart, off, idxBuf, wallpaper::kIndexBytes) !=
      ESP_OK) {
    return false;
  }
  expandIndexed();
  return true;
}

void savePref() { prefs.putChar("kind", (char)curKind); }

}  // namespace

namespace wallpaper {

void begin() {
  imgBuf = (uint16_t*)ps_malloc(kBytes);
  rxBuf = (uint8_t*)ps_malloc(kBytes);
  idxBuf = (uint8_t*)ps_malloc(kIndexBytes);
  if (!imgBuf || !rxBuf || !idxBuf) {
    Serial0.println("[wall] psram alloc failed");
    return;
  }

  dsc.header.always_zero = 0;
  dsc.header.w = kW;
  dsc.header.h = kH;
  dsc.header.cf = LV_IMG_CF_TRUE_COLOR;
  dsc.data_size = kBytes;
  dsc.data = (const uint8_t*)imgBuf;

  blobPart = esp_partition_find_first(ESP_PARTITION_TYPE_DATA,
                                      ESP_PARTITION_SUBTYPE_DATA_SPIFFS, nullptr);
  if (!blobPart) Serial0.println("[wall] no data partition");
  prefs.begin("wall", false);
  curKind = (int)prefs.getChar("kind", 0);
  buildSinLut();

  if (curKind >= 10 && curKind <= 13) {
    animPreset = curKind - 10;
    animMode = 0;
    animActive = true;
    renderProcedural(animPreset, 0);
  } else if (curKind == 14 && awfReadHeader()) {
    animMode = 1;
    animActive = true;
    awfLoadFrame(0);
  } else if (curKind == 5 && loadStaticBlob()) {
    animActive = false;
  } else {
    curKind = (curKind >= 0 && curKind < kPresetCount) ? curKind : 0;
    animActive = false;
    generateStaticPreset(curKind);
  }
  Serial0.printf("[wall] ready kind=%d anim=%d frames=%u fps=%u\n", curKind,
                 animActive ? 1 : 0, (unsigned)awfFrames, (unsigned)animFps);
}

void attach(lv_obj_t* screen) {
  if (!screen || !imgBuf) return;
  lv_obj_t* img = lv_img_create(screen);
  lv_img_set_src(img, &dsc);
  lv_obj_set_pos(img, 0, 0);
  lv_obj_clear_flag(img, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(img, LV_OBJ_FLAG_EVENT_BUBBLE);

  lv_obj_t* scrim = lv_obj_create(screen);
  lv_obj_remove_style_all(scrim);
  lv_obj_set_pos(scrim, 0, 0);
  lv_obj_set_size(scrim, kW, kH);
  lv_obj_set_style_bg_color(scrim, lv_color_hex(0x000000), 0);
  lv_obj_set_style_bg_opa(scrim, LV_OPA_50, 0);
  lv_obj_clear_flag(scrim, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(scrim, LV_OBJ_FLAG_EVENT_BUBBLE);

  if (layerCount < kMaxLayers) layers[layerCount++] = img;
}

void tick() {
  if (!animActive) return;
  const uint32_t now = millis();
  const uint32_t interval = 1000u / (animFps ? animFps : 10);
  if (now - lastFrameMs < interval) return;
  lastFrameMs = now;
  animPhase++;
  frameCount++;

  if (animMode == 1) {
    if (!awfLoadFrame(animFrameIdx)) return;
    // 乒乓播放：到末尾反向，循环更自然
    if (awfFrames > 1) {
      int next = (int)animFrameIdx + animDir;
      if (next >= (int)awfFrames) {
        animDir = -1;
        next = (int)awfFrames - 2;
      } else if (next < 0) {
        animDir = 1;
        next = 1;
      }
      animFrameIdx = (uint16_t)next;
    }
  } else {
    renderProcedural(animPreset, animPhase);
  }
  refreshLayers();
}

void applyPreset(int index) {
  if (index < 0 || index >= kPresetCount) return;
  curKind = index;
  animActive = false;
  generateStaticPreset(index);
  savePref();
  refreshLayers();
  Serial0.printf("[wall] preset=%s\n", presets[index].name);
}

void applyAnimPreset(int index) {
  if (index < 0 || index >= kAnimCount) return;
  animPreset = index;
  animMode = 0;
  animActive = true;
  curKind = 10 + index;
  animPhase = 0;
  renderProcedural(index, 0);
  savePref();
  refreshLayers();
  Serial0.printf("[wall] anim=%s\n", animNames[index]);
}

bool applyCustom() {
  if (!loadStaticBlob()) return false;
  curKind = 5;
  animActive = false;
  savePref();
  refreshLayers();
  return true;
}

int current() { return curKind; }
bool hasCustom() { return blobPresent(); }
bool hasAnimation() { return curKind >= 10; }

const char* presetName(int index) {
  if (index < 0 || index >= kPresetCount) return "--";
  return presets[index].name;
}

const char* animName(int index) {
  if (index < 0 || index >= kAnimCount) return "--";
  return animNames[index];
}

uint16_t presetColor(int index, int which) {
  if (index < 0 || index >= kPresetCount) return 0;
  if (which < 0 || which > 2) which = 0;
  const Preset& p = presets[index];
  if (p.stopCount <= 2) {
    if (which == 0) return p.stops[0];
    return p.stops[p.stopCount - 1];
  }
  return p.stops[which];
}

// ---------------- 静态图传输（RGB565）----------------
bool transferBegin(uint32_t total, uint16_t w, uint16_t h) {
  if (!rxBuf || total != (uint32_t)kBytes || w != kW || h != kH) {
    rxState = 3;
    return false;
  }
  rxOffset = 0;
  rxTotal = total;
  rxState = 1;
  Serial0.println("[wall] static receive start");
  return true;
}

bool transferData(const uint8_t* data, size_t len) {
  if (rxState != 1 || !rxBuf || !data || len == 0) return false;
  if (rxOffset + len > rxTotal) {
    rxState = 3;
    return false;
  }
  memcpy(rxBuf + rxOffset, data, len);
  rxOffset += len;
  return true;
}

bool transferCommit() {
  if (rxState != 1 || rxOffset != rxTotal) {
    rxState = 3;
    return false;
  }
  memcpy(imgBuf, rxBuf, kBytes);
  const bool saved = saveStaticBlob();
  curKind = 5;
  animActive = false;
  savePref();
  rxState = 2;
  refreshLayers();
  Serial0.printf("[wall] static applied, saved=%d\n", saved ? 1 : 0);
  return saved;
}

// ---------------- 动态 AWF 传输 ----------------
bool animTransferBegin(uint16_t frames, uint8_t fps) {
  if (!blobPart || !idxBuf) return false;
  if (frames == 0 || frames > kMaxAnimFrames || fps == 0 || fps > 30) {
    rxState = 3;
    Serial0.printf("[wall] awf begin rejected frames=%u fps=%u\n",
                   (unsigned)frames, (unsigned)fps);
    return false;
  }
  awfRxFrames = frames;
  awfRxFps = fps;
  awfRxFrame = 0;
  palOffset = 0;
  awfAccum = rxBuf;   // 与播放缓冲 idxBuf 分离
  animActive = false; // 上传期间停止播放，避免互相踩

  const size_t total = kAwfHeader + (size_t)frames * kIndexBytes;
  const size_t erase = (total + 4095) & ~(size_t)4095;
  if (esp_partition_erase_range(blobPart, kAnimOffset, erase) != ESP_OK) {
    rxState = 3;
    return false;
  }
  rxOffset = 0;
  rxTotal = (uint32_t)frames * kIndexBytes;
  rxState = 1;
  Serial0.printf("[wall] awf start frames=%u fps=%u erase=%uKB\n",
                 (unsigned)frames, (unsigned)fps, (unsigned)(erase / 1024));
  return true;
}

bool animTransferPalette(const uint8_t* data, size_t len) {
  if (rxState != 1 || !data || len == 0) return false;
  if (palOffset + len > sizeof(animPal)) len = sizeof(animPal) - palOffset;
  memcpy(((uint8_t*)animPal) + palOffset, data, len);
  palOffset += len;
  return true;
}

bool animTransferData(const uint8_t* data, size_t len) {
  if (rxState != 1 || !awfAccum || !data || len == 0) return false;
  if (rxOffset + len > rxTotal) {
    rxState = 3;
    return false;
  }

  if (!awfAccum) return false;
  size_t done = 0;
  while (done < len) {
    const size_t frameFill = (size_t)rxOffset % kIndexBytes;
    size_t take = len - done;
    if (take > kIndexBytes - frameFill) take = kIndexBytes - frameFill;
    memcpy(awfAccum + frameFill, data + done, take);
    rxOffset += take;
    done += take;

    if ((size_t)rxOffset % kIndexBytes == 0) {
      const uint32_t off = kAnimOffset + kAwfHeader +
                           (uint32_t)awfRxFrame * kIndexBytes;
      if (esp_partition_write(blobPart, off, awfAccum, kIndexBytes) != ESP_OK) {
        rxState = 3;
        return false;
      }
      // 写后抽检 8 字节，防止静默失败
      uint8_t probe[8];
      if (esp_partition_read(blobPart, off, probe, 8) == ESP_OK &&
          memcmp(probe, awfAccum, 8) != 0) {
        Serial0.printf("[wall] frame %u verify failed\n", (unsigned)awfRxFrame);
        rxState = 3;
        return false;
      }
      awfRxFrame++;
    }
  }
  return true;
}

bool animTransferCommit() {
  if (rxState != 1 || rxOffset != rxTotal || awfRxFrame != awfRxFrames ||
      palOffset != sizeof(animPal)) {
    rxState = 3;
    Serial0.printf("[wall] awf commit aborted %u/%u frames %u/%u\n",
                   (unsigned)rxOffset, (unsigned)rxTotal, (unsigned)awfRxFrame,
                   (unsigned)awfRxFrames);
    return false;
  }
  if (!awfWriteHeader()) {
    rxState = 3;
    return false;
  }
  animMode = 1;
  animActive = true;
  awfFrames = awfRxFrames;
  awfAccum = nullptr;
  animFps = awfRxFps;
  animFrameIdx = 0;
  animDir = 1;
  curKind = 14;
  savePref();
  rxState = 2;
  awfLoadFrame(0);
  refreshLayers();
  Serial0.printf("[wall] awf applied frames=%u fps=%u\n", (unsigned)awfFrames,
                 (unsigned)animFps);
  return true;
}

uint32_t animFrameCounter() { return frameCount; }

void testPattern() {
  if (!imgBuf) return;
  static const uint16_t bars[8] = {0xF800, 0x07E0, 0x001F, 0xFFFF,
                                   0xFFE0, 0x07FF, 0xF81F, 0x8410};
  for (int y = 0; y < wallpaper::kH; ++y) {
    uint16_t* row = imgBuf + (size_t)y * wallpaper::kW;
    for (int x = 0; x < wallpaper::kW; ++x) {
      row[x] = bars[(x * 8) / wallpaper::kW];
    }
  }
  animActive = false;
  refreshLayers();
  Serial0.println("[wall] test pattern");
}

void debugInfo() {
  Serial0.printf("[dbg] anim=%d mode=%d frames=%u fps=%u idx=%u dir=%d\n",
                 animActive ? 1 : 0, animMode, (unsigned)awfFrames,
                 (unsigned)animFps, (unsigned)animFrameIdx, (int)animDir);
  if (!blobPart) {
    Serial0.println("[dbg] no partition");
    return;
  }
  uint8_t probe[8];
  const uint32_t off = kAnimOffset + kAwfHeader + 0 * wallpaper::kIndexBytes;
  const esp_err_t err = esp_partition_read(blobPart, off, probe, 8);
  Serial0.printf("[dbg] read err=%d idx0-7=", (int)err);
  for (int i = 0; i < 8; ++i) Serial0.printf("%02X ", probe[i]);
  Serial0.printf("\n");
  if (idxBuf) {
    Serial0.printf("[dbg] idxBuf=");
    for (int i = 0; i < 8; ++i) Serial0.printf("%02X ", idxBuf[i]);
    Serial0.printf("\n");
  }
  if (imgBuf) {
    Serial0.printf("[dbg] row120=");
    for (int i = 0; i < 8; ++i) {
      Serial0.printf("%04X ", imgBuf[320 * 120 + i * 40]);
    }
    Serial0.printf("\n");
  }
}

const uint16_t* debugFrame() { return imgBuf; }

const uint16_t* debugPalette() { return animPal; }

uint32_t transferReceived() { return rxOffset; }
uint32_t transferTotal() { return rxTotal; }
int transferState() { return rxState; }

}  // namespace wallpaper
