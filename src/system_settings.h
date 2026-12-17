#pragma once

#include <Arduino.h>

// 运行时系统设置：掉电保存在 NVS，WiFi/蓝牙/亮度/音量都从这里读。
// config.h 里的 WIFI_SSID/WIFI_PASSWORD 只作为出厂默认值。
struct SystemSettings {
  char wifiSsid[33];
  char wifiPass[65];
  char bleName[24];
  char geoCity[24];  // 最近一次 IP 定位到的城市（只用于显示，不持久化）
  uint8_t volume;      // 0..100
  uint8_t brightness;  // 0..100（需要把背光改接到 GPIO14 才真正生效）
  bool bleEnabled;
  bool wifiEnabled;
  bool hasWifiCreds;
};

namespace settings {

void begin();                 // 从 NVS 载入（没有就用 config.h 的默认值）
const SystemSettings& get();
uint32_t revision();          // 任何一项变更都会 +1，供其它模块轮询

void setWifi(const char* ssid, const char* pass);
void clearWifi();
void setBleEnabled(bool on);
void setWifiEnabled(bool on);
void setBleName(const char* name);
void setVolume(uint8_t v);
void setBrightness(uint8_t v);
void setGeoCity(const char* city);  // 只更新显示用的城市名，不触发重连

}  // namespace settings
