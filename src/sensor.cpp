#include "sensor.h"

#include <Wire.h>

#include "board_pins.h"
#include "config.h"

namespace {

uint8_t shtCrc8(const uint8_t* data, size_t len) {
  uint8_t crc = 0xFF;
  for (size_t i = 0; i < len; ++i) {
    crc ^= data[i];
    for (uint8_t bit = 0; bit < 8; ++bit) {
      crc = (crc & 0x80) ? (uint8_t)((crc << 1) ^ 0x31) : (uint8_t)(crc << 1);
    }
  }
  return crc;
}

bool readRaw(uint16_t& rawTemp, uint16_t& rawHum) {
  // Single shot, high repeatability, no clock stretching: 0x2400.
  Wire.beginTransmission(SHT31_ADDR);
  Wire.write(0x24);
  Wire.write(0x00);
  if (Wire.endTransmission() != 0) return false;

  delay(20);

  if (Wire.requestFrom((uint8_t)SHT31_ADDR, (uint8_t)6) != 6) return false;

  uint8_t b[6] = {0};
  for (uint8_t i = 0; i < 6; ++i) {
    if (!Wire.available()) return false;
    b[i] = (uint8_t)Wire.read();
  }

  if (shtCrc8(b, 2) != b[2] || shtCrc8(b + 3, 2) != b[5]) return false;

  rawTemp = ((uint16_t)b[0] << 8) | b[1];
  rawHum = ((uint16_t)b[3] << 8) | b[4];
  return true;
}

}  // namespace

void SensorService::begin() {
  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);
  Wire.setClock(100000);

  Wire.beginTransmission(SHT31_ADDR);
  present_ = Wire.endTransmission() == 0;
  if (present_) {
    Serial.printf("[sensor] SHT31 found at 0x%02X\n", SHT31_ADDR);
  } else {
    Serial.println("[sensor] SHT31 not found, indoor values disabled");
  }
  data_.valid = false;
}

bool SensorService::readSht31(float& temperature, float& humidity) {
  uint16_t rawTemp = 0;
  uint16_t rawHum = 0;

  for (uint8_t attempt = 0; attempt < 2; ++attempt) {
    if (readRaw(rawTemp, rawHum)) {
      temperature = -45.0f + 175.0f * (float)rawTemp / 65535.0f;
      temperature += SENSOR_TEMP_OFFSET;
      humidity = 100.0f * (float)rawHum / 65535.0f;
      if (humidity < 0.0f) humidity = 0.0f;
      if (humidity > 100.0f) humidity = 100.0f;
      return true;
    }
    delay(5);
  }
  return false;
}

void SensorService::loop() {
  const uint32_t now = millis();
  if (now - lastReadMs_ < SENSOR_PERIOD_MS) return;
  lastReadMs_ = now;

  if (!present_) {
    Wire.beginTransmission(SHT31_ADDR);
    present_ = Wire.endTransmission() == 0;
    if (!present_) return;
  }

  float t = NAN;
  float h = NAN;
  if (readSht31(t, h)) {
    data_.valid = true;
    data_.temp = t;
    data_.humidity = h;
    data_.revision++;
    warned_ = false;
  } else {
    if (data_.valid) data_.revision++;
    data_.valid = false;
    if (!warned_) {
      warned_ = true;
      Serial.println("[sensor] read failed, check wiring/pull-ups");
    }
  }
}
