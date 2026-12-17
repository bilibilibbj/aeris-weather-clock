#include "hwmon.h"

#include <ArduinoJson.h>
#include <BLE2902.h>
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>

#include <cstring>

#include "system_settings.h"
#include "screenshot.h"
#include "wallpaper.h"

namespace {

// 自定义 GATT 服务：PC 端往 data 特征写 JSON
constexpr const char* kServiceUuid = "4fafc201-1fb5-459e-8fcc-c5c9c331914b";
constexpr const char* kDataUuid = "beb5483e-36e1-4688-b7f5-ea07361b26a8";
constexpr const char* kWallUuid = "beb5483e-36e1-4688-b7f5-ea07361b26a9";
constexpr const char* kShotUuid = "beb5483e-36e1-4688-b7f5-ea07361b26aa";

constexpr uint32_t kStaleMs = 10000;  // 超过 10 秒没数据视为断开

portMUX_TYPE gMux = portMUX_INITIALIZER_UNLOCKED;
hwmon::Sample gSample;
uint32_t gSampleRev = 0;

bool gBleReady = false;
volatile bool gConnected = false;
volatile bool gAdvPending = false;
BLEAdvertising* gAdv = nullptr;

// 截屏推送
BLECharacteristic* gShotChar = nullptr;
bool gShotStreaming = false;
volatile bool gShotRequested = false;  // 由 BLE 回调置位，主循环执行抓屏
bool gShotHeaderSent = false;
uint8_t gShotPhase = 0;       // 0 发头 1 等 300ms 再发一次头 2 发数据
uint32_t gShotPhaseAt = 0;
bool gShotCaptured = false;   // 抓屏完成（数据可读）
bool gShotRawMode = false;    // true = 发原始 RGB565
uint32_t gShotReadOffset = 0; // PC 轮询读取的偏移
uint32_t gShotOffset = 0;
uint32_t gShotLastMs = 0;
constexpr size_t kShotChunk = 244;
constexpr uint32_t kShotGapMs = 4;

void storeSample(hwmon::Sample& s) {
  portENTER_CRITICAL(&gMux);
  s.revision = gSampleRev + 1;
  gSampleRev = s.revision;
  s.valid = true;
  s.lastMs = millis();
  gSample = s;
  portEXIT_CRITICAL(&gMux);
}

class DataCallbacks : public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic* ch) override {
    String value = ch->getValue();
    if (value.isEmpty()) return;

    JsonDocument doc;
    if (deserializeJson(doc, value.c_str(), value.length())) return;
    if (doc["cpu"].isNull() && doc["ram"].isNull()) return;

    hwmon::Sample s;
    s.cpu = doc["cpu"] | NAN;
    s.gpu = doc["gpu"] | NAN;
    s.gpuMem = doc["gmem"] | NAN;
    s.gpuTotal = doc["gtotal"] | NAN;
    s.ram = doc["ram"] | NAN;
    s.disk = doc["disk"] | NAN;
    s.diskRead = doc["dread"] | NAN;
    s.diskWrite = doc["dwrite"] | NAN;
    s.netUp = doc["up"] | NAN;
    s.netDown = doc["down"] | NAN;
    s.cpuTemp = doc["ctemp"] | NAN;
    s.gpuTemp = doc["gtemp"] | NAN;
    s.cpuMhz = doc["mhz"] | NAN;
    s.memUsedMb = doc["memu"] | NAN;
    s.memTotalMb = doc["memt"] | NAN;
    s.uptimeSec = doc["uptime"] | NAN;
    s.procs = doc["procs"] | NAN;
    s.gpuPower = doc["gpower"] | NAN;
    s.cpuPower = doc["cpower"] | NAN;
    const char* pc = doc["pc"] | "";
    snprintf(s.pcName, sizeof(s.pcName), "%s", pc);
    static uint32_t lastLog = 0;
    if (millis() - lastLog > 5000) {
      lastLog = millis();
      Serial.printf("[hwparse] ok cpu=%.1f ram=%.1f rd=%.1f wr=%.1f mhz=%.0f procs=%.0f\n",
                    (double)s.cpu, (double)s.ram, (double)s.diskRead,
                    (double)s.diskWrite, (double)s.cpuMhz, (double)s.procs);
    }
    storeSample(s);
  }
};

// 截屏读取：PC 先写偏移，再 READ 这里拿分片（绕开通知不可靠的问题）
class ShotCallbacks : public BLECharacteristicCallbacks {
  void onRead(BLECharacteristic* ch) override {
    uint8_t hdr[16] = {0};
    if (!gShotCaptured) {
      ch->setValue(hdr, sizeof(hdr));
      return;
    }
    if (gShotReadOffset == 0xFFFFFFFFu) {  // 请求头
      memcpy(hdr, "SHT1", 4);
      const uint16_t w = screenshot::width();
      const uint16_t h = screenshot::height();
      memcpy(hdr + 4, &w, 2);
      memcpy(hdr + 6, &h, 2);
      hdr[8] = screenshot::format();
      hdr[9] = 0;
      const uint32_t sz = (uint32_t)screenshot::size();
      memcpy(hdr + 10, &sz, 4);
      ch->setValue(hdr, sizeof(hdr));
      return;
    }
    const uint32_t total = (uint32_t)screenshot::size();
    if (gShotReadOffset >= total) {
      ch->setValue(hdr, 0);
      return;
    }
    uint32_t n = total - gShotReadOffset;
    if (n > 244) n = 244;
    ch->setValue((uint8_t*)screenshot::data() + gShotReadOffset, n);
  }
};

class WallCallbacks : public BLECharacteristicCallbacks {
  void onRead(BLECharacteristic* ch) override {
    // 回读：已接收字节数（PC 用它校验传输完整性）
    const uint32_t got = wallpaper::transferReceived();
    ch->setValue((uint8_t*)&got, sizeof(got));
  }

  void onWrite(BLECharacteristic* ch) override {
    uint8_t* data = ch->getData();
    const size_t len = ch->getLength();
    if (!data || len < 1) return;

    switch (data[0]) {
      case 0x20:  // 截屏请求：交给主循环执行（LVGL 不是线程安全的）
        gShotRawMode = (len >= 2) && (data[1] != 0);  // 1 = 原始 RGB565
        gShotCaptured = false;
        gShotReadOffset = 0xFFFFFFFFu;  // 下次读返回头
        gShotRequested = true;
        break;
      case 0x21: {  // 设置读取偏移（PC 轮询取图）
        if (len >= 5) {
          gShotReadOffset = (uint32_t)data[1] | ((uint32_t)data[2] << 8) |
                            ((uint32_t)data[3] << 16) | ((uint32_t)data[4] << 24);
        }
        break;
      }
      case 0x10:  // 动态壁纸 begin: frames(u16) fps(u8)
        if (len >= 3) {
          const uint16_t frames = (uint16_t)(data[1] | (data[2] << 8));
          wallpaper::animTransferBegin(frames, (uint8_t)data[3]);
        }
        break;
      case 0x13:  // 动态壁纸调色板（分片）
        wallpaper::animTransferPalette(data + 1, len - 1);
        break;
      case 0x11:  // 动态壁纸帧数据
        wallpaper::animTransferData(data + 1, len - 1);
        break;
      case 0x12:  // 动态壁纸 commit
        wallpaper::animTransferCommit();
        break;
      case 0x01:  // begin: total(u32) w(u16) h(u16)
        if (len >= 9) {
          const uint32_t total = (uint32_t)data[1] |
                                 ((uint32_t)data[2] << 8) |
                                 ((uint32_t)data[3] << 16) |
                                 ((uint32_t)data[4] << 24);
          const uint16_t w = (uint16_t)(data[5] | (data[6] << 8));
          const uint16_t h = (uint16_t)(data[7] | (data[8] << 8));
          wallpaper::transferBegin(total, w, h);
        }
        break;
      case 0x02:  // data
        wallpaper::transferData(data + 1, len - 1);
        break;
      case 0x03:  // commit
        wallpaper::transferCommit();
        break;
      default:
        break;
    }
  }
};

class ServerCallbacks : public BLEServerCallbacks {
  void onConnect(BLEServer* server) override {
    gConnected = true;
    // 缩小连接间隔，显著加快壁纸传输（单位 1.25ms：15~30ms）
    server->updateConnParams(server->getConnId(), 12, 24, 0, 400);
    Serial0.println("[ble] pc connected");
  }
  void onDisconnect(BLEServer* server) override {
    (void)server;
    gConnected = false;
    gAdvPending = true;  // 交给 hwmon::loop() 重新广播
    Serial0.println("[ble] pc disconnected");
  }
};

DataCallbacks gDataCallbacks;
WallCallbacks gWallCallbacks;
ServerCallbacks gServerCallbacks;

}  // namespace

namespace hwmon {

void begin() {
  if (settings::get().bleEnabled) {
    setEnabled(true);
  } else {
    Serial0.println("[ble] disabled in settings");
  }
}

ShotCallbacks gShotCallbacks;

void injectTest() {
  Sample s;
  s.cpu = 30.0f;
  s.cpuMhz = 2030.0f;
  s.cpuTemp = 29.0f;
  s.cpuPower = 56.0f;
  s.gpu = 37.0f;
  s.gpuMem = 2077.0f;
  s.gpuTotal = 8188.0f;
  s.gpuTemp = 54.0f;
  s.gpuPower = 12.0f;
  s.ram = 72.0f;
  s.memUsedMb = 22.8f * 1024.0f;
  s.memTotalMb = 32.0f * 1024.0f;
  s.diskRead = 0.0f;
  s.diskWrite = 0.75f;
  s.netDown = 0.0f;
  s.netUp = 0.0f;
  s.uptimeSec = 20220.0f;
  s.procs = 399.0f;
  s.valid = true;
  s.lastMs = millis();
  storeSample(s);
}

void setEnabled(bool on) {
  if (on == gBleReady) return;

  if (on) {
    BLEDevice::init(settings::get().bleName);
    BLEDevice::setMTU(500);  // 给较长的 JSON 留余量
    BLEServer* server = BLEDevice::createServer();
    server->setCallbacks(&gServerCallbacks);

    BLEService* service = server->createService(kServiceUuid);
    BLECharacteristic* data = service->createCharacteristic(
        kDataUuid, BLECharacteristic::PROPERTY_WRITE |
                       BLECharacteristic::PROPERTY_WRITE_NR);
    data->setCallbacks(&gDataCallbacks);

    BLECharacteristic* wall = service->createCharacteristic(
        kWallUuid, BLECharacteristic::PROPERTY_WRITE |
                       BLECharacteristic::PROPERTY_WRITE_NR |
                       BLECharacteristic::PROPERTY_READ);
    wall->setCallbacks(&gWallCallbacks);

    // 截屏：设备通过通知把画面推给电脑
    BLECharacteristic* shot = service->createCharacteristic(
        kShotUuid, BLECharacteristic::PROPERTY_READ |
                       BLECharacteristic::PROPERTY_NOTIFY);
    shot->addDescriptor(new BLE2902());
    shot->setValue((uint8_t*)"SHOT", 4);
    shot->setCallbacks(&gShotCallbacks);
    gShotChar = shot;

    service->start();

    BLEAdvertising* adv = BLEDevice::getAdvertising();
    adv->addServiceUUID(kServiceUuid);
    adv->setScanResponse(true);
    adv->start();
    gAdv = adv;

    gBleReady = true;
    gConnected = false;
    Serial.printf("[ble] advertising as \"%s\"\n", settings::get().bleName);
  } else {
    BLEDevice::deinit(true);
    gBleReady = false;
    gConnected = false;
    gAdv = nullptr;
    Serial0.println("[ble] stopped");
  }
}

void pushScreenshot();

void loop() {
  if (!gBleReady || !gAdv) return;

  // 截屏推送必须每轮都跑（下面广播守护有 2 秒节流和已连接早退）
  pushScreenshot();

  static uint32_t lastCheckMs = 0;
  const uint32_t now = millis();
  if (!gAdvPending && now - lastCheckMs < 2000) return;
  lastCheckMs = now;
  gAdvPending = false;

  if (gConnected) return;
  if (!gAdv->isAdvertising()) {
    gAdv->start();
    Serial0.println("[ble] advertising restarted");
  }
}

void pushScreenshot() {
  // 抓屏必须在主循环（Core 1）执行，BLE 回调在 Core 0
  if (gShotRequested) {
    gShotRequested = false;
    if (gConnected) {
      if (screenshot::capture(gShotRawMode)) {
        gShotCaptured = true;
        gShotStreaming = true;
        gShotHeaderSent = false;
        gShotPhase = 0;
        gShotOffset = 0;
        gShotLastMs = 0;
      } else {
        Serial0.println("[shot] capture failed");
      }
    }
    return;
  }

  if (!gShotStreaming || !gShotChar || !gConnected || !screenshot::ready()) {
    if (!gConnected) gShotStreaming = false;
    return;
  }
  const uint32_t now = millis();
  if (now - gShotLastMs < kShotGapMs) return;
  gShotLastMs = now;

  // 头部只发一次（PC 端按 SHT1 重同步）
  if (gShotPhase < 1) {
    if (false) return;
    uint8_t hdr[16];
    memcpy(hdr, "SHT1", 4);
    const uint16_t w = screenshot::width();
    const uint16_t h = screenshot::height();
    memcpy(hdr + 4, &w, 2);
    memcpy(hdr + 6, &h, 2);
    hdr[8] = screenshot::format();
    hdr[9] = 0;
    const uint32_t sz = (uint32_t)screenshot::size();
    memcpy(hdr + 10, &sz, 4);
    hdr[14] = 0;
    hdr[15] = 0;
    gShotChar->setValue(hdr, sizeof(hdr));
    gShotChar->notify();
    gShotPhase++;
    gShotPhaseAt = now;
    gShotHeaderSent = true;
    if (gShotPhase == 1) {
      Serial0.printf("[shot] streaming %u bytes fmt=%u\n", (unsigned)sz,
                     (unsigned)screenshot::format());
    }
    return;
  }

  const size_t total = screenshot::size();
  size_t n = total - gShotOffset;
  if (n > kShotChunk) n = kShotChunk;
  if (n > 0) {
    gShotChar->setValue(screenshot::data() + gShotOffset, n);
    gShotChar->notify();
    gShotOffset += n;
  }
  if (gShotOffset >= total) {
    gShotStreaming = false;
    Serial0.println("[shot] stream done");
  }
}

bool enabled() { return gBleReady; }

bool connected() { return gConnected; }

bool snapshot(Sample& out) {
  portENTER_CRITICAL(&gMux);
  out = gSample;
  portEXIT_CRITICAL(&gMux);

  if (!out.valid) return false;
  if (millis() - out.lastMs > kStaleMs) {
    out.valid = false;
    return false;
  }
  return true;
}

}  // namespace hwmon
