#include "system_settings.h"

#include <Preferences.h>

#include <cstring>

#include "config.h"

namespace {

Preferences prefs;
SystemSettings cfg;
uint32_t cfgRevision = 1;

void copyStr(char* dst, size_t size, const char* src) {
  if (!dst || size == 0) return;
  if (!src) src = "";
  snprintf(dst, size, "%s", src);
}

void defaults() {
  memset(&cfg, 0, sizeof(cfg));
  copyStr(cfg.wifiSsid, sizeof(cfg.wifiSsid), WIFI_SSID);
  copyStr(cfg.wifiPass, sizeof(cfg.wifiPass), WIFI_PASSWORD);
  copyStr(cfg.bleName, sizeof(cfg.bleName), "AERIS-Clock");
  cfg.volume = 60;
  cfg.brightness = 100;
  cfg.bleEnabled = true;
  cfg.wifiEnabled = true;
  cfg.hasWifiCreds = strlen(cfg.wifiSsid) > 0 &&
                     strcmp(cfg.wifiSsid, "YOUR_WIFI_SSID") != 0;
}

void persist() {
  prefs.putString("ssid", cfg.wifiSsid);
  prefs.putString("pass", cfg.wifiPass);
  prefs.putString("ble", cfg.bleName);
  prefs.putUChar("vol", cfg.volume);
  prefs.putUChar("bri", cfg.brightness);
  prefs.putBool("bleOn", cfg.bleEnabled);
  prefs.putBool("wifiOn", cfg.wifiEnabled);
}

}  // namespace

namespace settings {

void begin() {
  defaults();
  prefs.begin("aeris", false);

  if (prefs.isKey("ssid")) {
    copyStr(cfg.wifiSsid, sizeof(cfg.wifiSsid),
            prefs.getString("ssid", "").c_str());
    copyStr(cfg.wifiPass, sizeof(cfg.wifiPass),
            prefs.getString("pass", "").c_str());
    cfg.hasWifiCreds = strlen(cfg.wifiSsid) > 0;
  }
  if (prefs.isKey("ble")) {
    copyStr(cfg.bleName, sizeof(cfg.bleName),
            prefs.getString("ble", "AERIS-Clock").c_str());
  }
  if (prefs.isKey("vol")) cfg.volume = prefs.getUChar("vol", 60);
  if (prefs.isKey("bri")) cfg.brightness = prefs.getUChar("bri", 100);
  if (prefs.isKey("bleOn")) cfg.bleEnabled = prefs.getBool("bleOn", true);
  if (prefs.isKey("wifiOn")) cfg.wifiEnabled = prefs.getBool("wifiOn", true);

  cfgRevision++;
  Serial.printf("[cfg] loaded ssid=%s hasCreds=%d vol=%u bri=%u ble=%d\n",
                cfg.wifiSsid, cfg.hasWifiCreds ? 1 : 0, (unsigned)cfg.volume,
                (unsigned)cfg.brightness, cfg.bleEnabled ? 1 : 0);
}

const SystemSettings& get() { return cfg; }

uint32_t revision() { return cfgRevision; }

void setWifi(const char* ssid, const char* pass) {
  copyStr(cfg.wifiSsid, sizeof(cfg.wifiSsid), ssid);
  copyStr(cfg.wifiPass, sizeof(cfg.wifiPass), pass);
  cfg.hasWifiCreds = strlen(cfg.wifiSsid) > 0;
  cfg.wifiEnabled = true;
  persist();
  cfgRevision++;
  Serial.printf("[cfg] wifi set to %s\n", cfg.wifiSsid);
}

void clearWifi() {
  cfg.wifiSsid[0] = '\0';
  cfg.wifiPass[0] = '\0';
  cfg.hasWifiCreds = false;
  persist();
  cfgRevision++;
}

void setBleEnabled(bool on) {
  if (cfg.bleEnabled == on) return;
  cfg.bleEnabled = on;
  persist();
  cfgRevision++;
}

void setWifiEnabled(bool on) {
  if (cfg.wifiEnabled == on) return;
  cfg.wifiEnabled = on;
  persist();
  cfgRevision++;
}

void setBleName(const char* name) {
  copyStr(cfg.bleName, sizeof(cfg.bleName), name);
  persist();
  cfgRevision++;
}

void setVolume(uint8_t v) {
  if (v > 100) v = 100;
  if (cfg.volume == v) return;
  cfg.volume = v;
  persist();
  cfgRevision++;
}

void setBrightness(uint8_t v) {
  if (v > 100) v = 100;
  if (cfg.brightness == v) return;
  cfg.brightness = v;
  persist();
  cfgRevision++;
}

void setGeoCity(const char* city) {
  copyStr(cfg.geoCity, sizeof(cfg.geoCity), city);
}

}  // namespace settings
