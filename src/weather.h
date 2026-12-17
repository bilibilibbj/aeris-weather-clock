#pragma once

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>

#include "app_data.h"

class WeatherService {
 public:
  void begin();
  void requestRefresh();
  void requestRelocate();  // 清掉 IP 定位缓存，下次联网重新定位
  bool snapshot(WeatherData& weather, NetInfo& net);

 private:
  static void taskEntry(void* arg);
  void taskLoop();
  bool fetchWeather();
  void updateNetworkState(bool connected);
  void publishError(const char* message);
  bool wifiConfigured() const;

  SemaphoreHandle_t mutex_ = nullptr;
  TaskHandle_t task_ = nullptr;

  WeatherData data_;
  NetInfo net_;

  bool wifiStarted_ = false;
  bool timeSynced_ = false;
  bool hasWeather_ = false;
  volatile bool forceRefresh_ = false;
  volatile bool forceRelocate_ = false;

  uint32_t lastWifiAttemptMs_ = 0;
  uint32_t lastNtpAttemptMs_ = 0;
  uint32_t lastWeatherAttemptMs_ = 0;
  uint32_t lastNetworkPublishMs_ = 0;
  uint32_t wifiConnectedSinceMs_ = 0;
  uint32_t lastSettingsRevision_ = 0;
};

// 扫描 WiFi 时暂停连接状态机（否则驱动会拒绝扫描）
void weatherHoldWifi(bool hold);
