#pragma once

#include "app_data.h"

class SensorService {
 public:
  void begin();
  void loop();
  SensorData snapshot() const { return data_; }

 private:
  bool readSht31(float& temperature, float& humidity);
  SensorData data_;
  uint32_t lastReadMs_ = 0;
  bool present_ = false;
  bool warned_ = false;
};
