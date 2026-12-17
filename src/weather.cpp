#include "weather.h"

namespace {
volatile bool gWifiHold = false;
}

void weatherHoldWifi(bool hold) { gWifiHold = hold; }

#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <Preferences.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>

#include <math.h>

#include "config.h"
#include "system_settings.h"

namespace {

constexpr uint32_t EPOCH_2024 = 1704067200UL;  // 2024-01-01 00:00:00 UTC
constexpr uint32_t NTP_RETRY_MS = 30000;
constexpr uint32_t NTP_RESYNC_MS = 6UL * 60UL * 60UL * 1000UL;
constexpr uint32_t WIFI_RETRY_MS = 20000;
constexpr uint32_t GEO_RETRY_MS = 5UL * 60UL * 1000UL;

// ------------------------------------------------------------
//  IP 定位（ip-api.com，免费、无需 Key）
//  结果存 NVS，之后开机直接用缓存；设置页可以“重新定位”。
// ------------------------------------------------------------
struct GeoInfo {
  bool valid = false;
  float lat = WEATHER_LAT;
  float lon = WEATHER_LON;
  char city[24] = WEATHER_CITY;
  char tz[40] = WEATHER_TZ;  // 已 URL 编码，直接给 Open-Meteo
  int32_t offsetSec = 8 * 3600;
};

GeoInfo geo;

void geoApplyTimezone();
bool geoFetch();

// ------------------------------------------------------------
//  请求 URL
//  一次请求同时拿到：实况、未来 24 小时、15 日预报。
//  forecast_hours 让 hourly 从当前小时开始，报文只有 24 个点。
// ------------------------------------------------------------
const char* buildUrl() {
  static char url[896];
  snprintf(url, sizeof(url),
           "https://api.open-meteo.com/v1/forecast"
           "?latitude=%.4f&longitude=%.4f"
           "&current=temperature_2m,relative_humidity_2m,apparent_temperature,"
           "is_day,precipitation,weather_code,cloud_cover,pressure_msl,"
           "wind_speed_10m,wind_direction_10m,wind_gusts_10m,uv_index,"
           "visibility,dew_point_2m"
           "&hourly=temperature_2m,weather_code,precipitation_probability,"
           "wind_speed_10m,uv_index,is_day"
           "&daily=weather_code,temperature_2m_max,temperature_2m_min,"
           "sunrise,sunset,uv_index_max,precipitation_sum,"
           "precipitation_probability_max,wind_speed_10m_max,"
           "wind_gusts_10m_max"
           "&timezone=%s&forecast_days=%u&forecast_hours=%u&wind_speed_unit=ms",
           (double)geo.lat, (double)geo.lon, geo.tz,
           (unsigned)kForecastDays, (unsigned)kHourlyHours);
  return url;
}

void copyStr(char* dst, size_t dstSize, const char* src) {
  if (!dst || dstSize == 0) return;
  if (!src) src = "";
  snprintf(dst, dstSize, "%s", src);
}

// ------------------------------------------------------------
//  IP 定位实现
// ------------------------------------------------------------
Preferences geoPrefs;
bool geoPrefsReady = false;

void geoPrefsBegin() {
  if (geoPrefsReady) return;
  geoPrefsReady = true;
  geoPrefs.begin("geo", false);
  if (geoPrefs.isKey("valid") && geoPrefs.getBool("valid", false)) {
    geo.lat = geoPrefs.getFloat("lat", WEATHER_LAT);
    geo.lon = geoPrefs.getFloat("lon", WEATHER_LON);
    geo.offsetSec = geoPrefs.getInt("off", 8 * 3600);
    copyStr(geo.city, sizeof(geo.city),
            geoPrefs.getString("city", WEATHER_CITY).c_str());
    copyStr(geo.tz, sizeof(geo.tz), geoPrefs.getString("tz", WEATHER_TZ).c_str());
    geo.valid = true;
    settings::setGeoCity(geo.city);
    Serial.printf("[geo] cached %s (%.4f, %.4f)\n", geo.city, (double)geo.lat,
                  (double)geo.lon);
  }
}

void geoPersist() {
  if (!geoPrefsReady) geoPrefsBegin();
  geoPrefs.putBool("valid", geo.valid);
  geoPrefs.putFloat("lat", geo.lat);
  geoPrefs.putFloat("lon", geo.lon);
  geoPrefs.putInt("off", (int)geo.offsetSec);
  geoPrefs.putString("city", geo.city);
  geoPrefs.putString("tz", geo.tz);
}

void geoClear() {
  if (!geoPrefsReady) geoPrefsBegin();
  geoPrefs.clear();
  geo.valid = false;
  geo.lat = WEATHER_LAT;
  geo.lon = WEATHER_LON;
  geo.offsetSec = 8 * 3600;
  copyStr(geo.city, sizeof(geo.city), WEATHER_CITY);
  copyStr(geo.tz, sizeof(geo.tz), WEATHER_TZ);
}

// Asia/Shanghai -> Asia%2FShanghai
void urlEncodeTimezone(const char* in, char* out, size_t outSize) {
  if (!out || outSize == 0) return;
  size_t o = 0;
  for (size_t i = 0; in && in[i] && o + 4 < outSize; ++i) {
    if (in[i] == '/') {
      out[o++] = '%';
      out[o++] = '2';
      out[o++] = 'F';
    } else {
      out[o++] = in[i];
    }
  }
  out[o] = '\0';
}

// 按 UTC 偏移生成 POSIX TZ（无夏令时），让本地时间跟着定位走
void geoApplyTimezone() {
  if (!geo.valid) return;
  const int hours = geo.offsetSec / 3600;
  const int mins = (int)(labs((long)geo.offsetSec) % 3600) / 60;
  char tz[24];
  if (mins == 0) {
    snprintf(tz, sizeof(tz), "LOC%+d", -hours);
  } else {
    snprintf(tz, sizeof(tz), "LOC%+d:%02d", -hours, mins);
  }
  setenv("TZ", tz, 1);
  tzset();
  Serial.printf("[geo] local TZ -> %s\n", tz);
}

bool geoFetch() {
  WiFiClient client;
  HTTPClient http;
  http.setConnectTimeout(6000);
  http.setTimeout(6000);
  http.useHTTP10(true);

  const char* url =
      "http://ip-api.com/json/?lang=zh-CN&fields=status,message,city,"
      "regionName,lat,lon,timezone,offset";
  if (!http.begin(client, url)) {
    Serial.println("[geo] http begin failed");
    return false;
  }
  const int code = http.GET();
  if (code != HTTP_CODE_OK) {
    Serial.printf("[geo] http %d\n", code);
    http.end();
    return false;
  }
  String payload = http.getString();
  http.end();

  JsonDocument doc;
  if (deserializeJson(doc, payload)) {
    Serial.println("[geo] json parse failed");
    return false;
  }
  if (strcmp((const char*)(doc["status"] | ""), "success") != 0) {
    Serial.printf("[geo] api error: %s\n",
                  (const char*)(doc["message"] | "unknown"));
    return false;
  }
  const float lat = doc["lat"] | NAN;
  const float lon = doc["lon"] | NAN;
  if (isnan(lat) || isnan(lon)) return false;

  geo.lat = lat;
  geo.lon = lon;
  geo.offsetSec = (int32_t)(doc["offset"] | (8 * 3600));
  copyStr(geo.city, sizeof(geo.city),
          (const char*)(doc["city"] | WEATHER_CITY));
  urlEncodeTimezone((const char*)(doc["timezone"] | WEATHER_TZ), geo.tz,
                    sizeof(geo.tz));
  geo.valid = true;
  geoPersist();
  geoApplyTimezone();
  settings::setGeoCity(geo.city);
  Serial.printf("[geo] located %s (%.4f, %.4f) offset=%lds tz=%s\n", geo.city,
                (double)geo.lat, (double)geo.lon, (long)geo.offsetSec, geo.tz);
  return true;
}

// ------------------------------------------------------------
//  JSON 小工具
// ------------------------------------------------------------
float atFloat(JsonArray arr, size_t i) {
  if (arr.isNull() || i >= arr.size()) return NAN;
  JsonVariant v = arr[i];
  if (v.isNull()) return NAN;
  return v.as<float>();
}

int16_t atInt16(JsonArray arr, size_t i, int16_t fallback = -1) {
  if (arr.isNull() || i >= arr.size()) return fallback;
  JsonVariant v = arr[i];
  if (v.isNull()) return fallback;
  return (int16_t)v.as<int>();
}

uint8_t clampU8(float v, uint8_t lo, uint8_t hi) {
  if (isnan(v)) return lo;
  if (v < (float)lo) return lo;
  if (v > (float)hi) return hi;
  return (uint8_t)(v + 0.5f);
}

// 温度按 0.1°C 定点存储；缺测返回 0。
int16_t toTenths(float v) {
  if (isnan(v)) return 0;
  return (int16_t)lroundf(v * 10.0f);
}

// "2026-11-26T06:53" -> 自当日 00:00 起的分钟数
uint16_t parseClockMinutes(const char* iso) {
  if (!iso || strlen(iso) < 16) return 0;
  const int hh = (iso[11] - '0') * 10 + (iso[12] - '0');
  const int mm = (iso[14] - '0') * 10 + (iso[15] - '0');
  if (hh < 0 || hh > 23 || mm < 0 || mm > 59) return 0;
  return (uint16_t)(hh * 60 + mm);
}

// 0 = 周日。Zeller 同余，不依赖本地时区。
uint8_t weekdayFromYmd(int y, int m, int d) {
  static const int t[] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
  if (m < 3) y -= 1;
  int w = y + y / 4 - y / 100 + y / 400 + t[m - 1] + d;
  w %= 7;
  if (w < 0) w += 7;
  return (uint8_t)w;
}

// ------------------------------------------------------------
//  预警推导
//
//  Open-Meteo 不提供官方预警，这里按中央气象台公开的门限规则，
//  用预报数据在本地生成提示，只作为参考（详见 README）。
// ------------------------------------------------------------
struct AlertCandidate {
  AlertLevel level;
  const char* kind;
};

const char* level_cn(AlertLevel level) {
  switch (level) {
    case AlertLevel::RED: return "红色";
    case AlertLevel::ORANGE: return "橙色";
    case AlertLevel::YELLOW: return "黄色";
    default: return "蓝色";
  }
}

uint8_t level_rank(AlertLevel level) { return (uint8_t)level; }

void pushAlert(AlertCandidate* list, int& count, int capacity,
               AlertLevel level, const char* kind) {
  if (count >= capacity) return;
  list[count].level = level;
  list[count].kind = kind;
  count++;
}

void deriveAlerts(WeatherData& d) {
  AlertCandidate list[8];
  int n = 0;

  if (d.dayCount > 0) {
    const DailyForecast& today = d.days[0];
    const float tmax = today.tmax10 / 10.0f;
    const float tmin = today.tmin10 / 10.0f;
    const float rain = today.precip10 / 10.0f;
    const float gust = today.gustMax10 / 10.0f;
    const int code = today.code;

    // 高温
    if (tmax >= 40.0f) {
      pushAlert(list, n, 8, AlertLevel::RED, "高温");
    } else if (tmax >= 37.0f) {
      pushAlert(list, n, 8, AlertLevel::ORANGE, "高温");
    } else if (tmax >= 35.0f) {
      pushAlert(list, n, 8, AlertLevel::YELLOW, "高温");
    }

    // 霜冻 / 低温
    if (tmin <= 0.0f) pushAlert(list, n, 8, AlertLevel::BLUE, "霜冻");
    if (tmin <= -10.0f) pushAlert(list, n, 8, AlertLevel::YELLOW, "低温");

    // 寒潮：未来 48 小时最低温相对今日最低温的降幅
    if (d.dayCount >= 3) {
      float drop = 0.0f;
      for (int i = 1; i < 3; ++i) {
        const float dt = tmin - d.days[i].tmin10 / 10.0f;
        if (dt > drop) drop = dt;
      }
      if (drop >= 12.0f) {
        pushAlert(list, n, 8, AlertLevel::ORANGE, "寒潮");
      } else if (drop >= 10.0f) {
        pushAlert(list, n, 8, AlertLevel::YELLOW, "寒潮");
      } else if (drop >= 8.0f) {
        pushAlert(list, n, 8, AlertLevel::BLUE, "寒潮");
      }
    }

    // 大风（按阵风等级）
    if (gust >= 20.8f) {
      pushAlert(list, n, 8, AlertLevel::RED, "大风");
    } else if (gust >= 17.2f) {
      pushAlert(list, n, 8, AlertLevel::ORANGE, "大风");
    } else if (gust >= 13.9f) {
      pushAlert(list, n, 8, AlertLevel::YELLOW, "大风");
    } else if (gust >= 10.8f) {
      pushAlert(list, n, 8, AlertLevel::BLUE, "大风");
    }

    // 暴雨（24 小时累计）
    if (rain >= 250.0f) {
      pushAlert(list, n, 8, AlertLevel::RED, "暴雨");
    } else if (rain >= 100.0f) {
      pushAlert(list, n, 8, AlertLevel::YELLOW, "暴雨");
    } else if (rain >= 50.0f) {
      pushAlert(list, n, 8, AlertLevel::BLUE, "暴雨");
    }

    // 天气现象类
    if (code == 75 || code == 86) {
      pushAlert(list, n, 8, AlertLevel::YELLOW, "暴雪");
    }
    if (code == 56 || code == 57 || code == 66 || code == 67) {
      pushAlert(list, n, 8, AlertLevel::YELLOW, "道路结冰");
    }
    if (code == 45 || code == 48) {
      pushAlert(list, n, 8, AlertLevel::YELLOW, "大雾");
    }
  }

  // 雷电：今天起三天内出现雷暴
  const uint8_t thunderDays = (uint8_t)(d.dayCount < 3 ? d.dayCount : 3);
  for (uint8_t i = 0; i < thunderDays; ++i) {
    const int c = d.days[i].code;
    if (c == 95 || c == 96 || c == 99) {
      pushAlert(list, n, 8, AlertLevel::YELLOW, "雷电");
      break;
    }
  }

  // 按等级从高到低排序（选择排序，n 很小）
  for (int i = 0; i < n; ++i) {
    int best = i;
    for (int j = i + 1; j < n; ++j) {
      if (level_rank(list[j].level) > level_rank(list[best].level)) best = j;
    }
    if (best != i) {
      const AlertCandidate tmp = list[i];
      list[i] = list[best];
      list[best] = tmp;
    }
  }

  d.alertCount = (uint8_t)(n > kMaxAlerts ? kMaxAlerts : n);
  for (uint8_t i = 0; i < d.alertCount; ++i) {
    snprintf(d.alerts[i].text, sizeof(d.alerts[i].text), "%s%s预警",
             list[i].kind, level_cn(list[i].level));
    d.alerts[i].level = list[i].level;
  }
}

// ------------------------------------------------------------
//  生活指数
// ------------------------------------------------------------
const char* dress_level(float feels) {
  if (isnan(feels)) return "--";
  if (feels >= 30.0f) return "短袖";
  if (feels >= 26.0f) return "薄长袖";
  if (feels >= 22.0f) return "长袖";
  if (feels >= 18.0f) return "薄外套";
  if (feels >= 13.0f) return "夹克";
  if (feels >= 7.0f) return "毛衣";
  if (feels >= 0.0f) return "棉衣";
  return "羽绒服";
}

const char* spf_level(float uvMax) {
  if (isnan(uvMax)) return "--";
  if (uvMax < 3.0f) return "无需";
  if (uvMax < 6.0f) return "涂防晒";
  if (uvMax < 8.0f) return "帽子墨镜";
  if (uvMax < 11.0f) return "避免暴晒";
  return "室内活动";
}

const char* comfort_level(float temp, float rh) {
  if (isnan(temp)) return "--";
  if (isnan(rh)) rh = 60.0f;
  // 温湿指数 THI
  const float thi = temp - 0.55f * (1.0f - rh / 100.0f) * (temp - 14.4f);
  if (thi < 10.0f) return "偏冷";
  if (thi < 15.0f) return "较冷";
  if (thi < 20.0f) return "凉爽";
  if (thi < 25.0f) return "舒适";
  if (thi < 27.0f) return "较热";
  if (rh < 30.0f && temp > 20.0f) return "干燥";
  return "闷热";
}

const char* sport_level(float temp, float wind, uint8_t pop, float rain) {
  if (pop >= 60 || (!isnan(rain) && rain > 1.0f)) return "不宜";
  if (temp > 33.0f || temp < 0.0f) return "不宜";
  if (temp > 30.0f || temp < 5.0f || (!isnan(wind) && wind > 8.0f)) {
    return "较适宜";
  }
  if (pop >= 30) return "较适宜";
  return "适宜";
}

const char* car_wash_level(const WeatherData& d) {
  if (d.dayCount == 0) return "--";
  uint8_t worstPop = 0;
  float totalRain = 0.0f;
  const uint8_t n = (uint8_t)(d.dayCount < 2 ? d.dayCount : 2);
  for (uint8_t i = 0; i < n; ++i) {
    if (d.days[i].pop > worstPop) worstPop = d.days[i].pop;
    totalRain += d.days[i].precip10 / 10.0f;
  }
  if (worstPop >= 60 || totalRain > 5.0f) return "不宜";
  if (worstPop >= 40) return "较适宜";
  return "适宜";
}

const char* drying_level(float rh, uint8_t pop, float cloud, float wind) {
  if (pop >= 50) return "不宜";
  if (!isnan(rh) && rh > 85.0f) return "不宜";
  if (!isnan(cloud) && cloud > 80.0f) return "一般";
  if ((!isnan(wind) && wind < 1.0f) || (!isnan(rh) && rh > 75.0f)) return "一般";
  return "适宜";
}

const char* cold_level(float tmax, float tmin, float rh, float drop) {
  const float swing = tmax - tmin;
  if (tmin < 5.0f || swing > 10.0f || drop >= 8.0f) return "易发";
  if (swing > 7.0f || (!isnan(rh) && rh > 85.0f)) return "较易发";
  return "少发";
}

const char* umbrella_level(uint8_t pop, float precip) {
  if (pop >= 60 || (!isnan(precip) && precip > 0.5f)) return "必备";
  if (pop >= 30) return "建议携带";
  return "无需";
}

void buildLifeIndices(WeatherData& d) {
  const float feels = isnan(d.feels) ? d.temp : d.feels;
  const float uvMax = d.dayCount > 0 ? d.days[0].uvMax10 / 10.0f : NAN;
  const float tmax = d.dayCount > 0 ? d.days[0].tmax10 / 10.0f : NAN;
  const float tmin = d.dayCount > 0 ? d.days[0].tmin10 / 10.0f : NAN;
  const uint8_t pop = d.dayCount > 0 ? d.days[0].pop : 0;

  float drop = 0.0f;
  if (d.dayCount >= 3 && !isnan(tmin)) {
    for (uint8_t i = 1; i < 3; ++i) {
      const float dt = tmin - d.days[i].tmin10 / 10.0f;
      if (dt > drop) drop = dt;
    }
  }

  d.life[0] = {"穿衣", dress_level(feels)};
  d.life[1] = {"防晒", spf_level(uvMax)};
  d.life[2] = {"舒适度", comfort_level(isnan(feels) ? d.temp : feels, d.humidity)};
  d.life[3] = {"运动", sport_level(d.temp, d.wind, pop, d.precipitation)};
  d.life[4] = {"洗车", car_wash_level(d)};
  d.life[5] = {"晾晒", drying_level(d.humidity, pop, d.env.cloud, d.wind)};
  d.life[6] = {"感冒", cold_level(tmax, tmin, d.humidity, drop)};
  d.life[7] = {"雨伞", umbrella_level(pop, d.precipitation)};
  d.lifeCount = kLifeCount;
}

}  // namespace

void WeatherService::begin() {
  mutex_ = xSemaphoreCreateMutex();
  geoPrefsBegin();
  geoApplyTimezone();
  net_.configured = wifiConfigured();

  if (!net_.configured) {
    snprintf(net_.lastError, sizeof(net_.lastError), "请到设置里选择 WiFi");
  }

  const BaseType_t created =
      xTaskCreatePinnedToCore(taskEntry, "weather", 24 * 1024, this, 1, &task_, 0);
  if (created != pdPASS) {
    task_ = nullptr;
    snprintf(net_.lastError, sizeof(net_.lastError), "网络任务创建失败");
    net_.revision++;
    Serial.println("[weather] task create failed");
  }
}

bool WeatherService::wifiConfigured() const {
  // 设置页保存的凭据优先；没有则用 config.h 的出厂默认值。
  return settings::get().hasWifiCreds;
}

void WeatherService::taskEntry(void* arg) {
  static_cast<WeatherService*>(arg)->taskLoop();
}

void WeatherService::requestRefresh() {
  forceRefresh_ = true;
}

void WeatherService::requestRelocate() {
  forceRelocate_ = true;
}

bool WeatherService::snapshot(WeatherData& weather, NetInfo& net) {
  if (!mutex_) {
    weather = WeatherData();
    net = NetInfo();
    net.configured = wifiConfigured();
    return false;
  }

  if (xSemaphoreTake(mutex_, pdMS_TO_TICKS(30)) == pdTRUE) {
    weather = data_;
    net = net_;
    xSemaphoreGive(mutex_);
    return true;
  }
  return false;
}

void WeatherService::publishError(const char* message) {
  if (xSemaphoreTake(mutex_, pdMS_TO_TICKS(30)) == pdTRUE) {
    net_.weatherOnline = false;
    copyStr(net_.lastError, sizeof(net_.lastError), message);
    net_.revision++;
    xSemaphoreGive(mutex_);
  }
}

void WeatherService::updateNetworkState(bool connected) {
  const uint32_t now = millis();
  if (now - lastNetworkPublishMs_ < 1000 && net_.wifiConnected == connected) return;
  lastNetworkPublishMs_ = now;

  int8_t newRssi = 0;
  char newIp[16];
  copyStr(newIp, sizeof(newIp), "--");
  char newError[64];
  copyStr(newError, sizeof(newError), net_.lastError);

  if (connected) {
    newRssi = (int8_t)WiFi.RSSI();
    copyStr(newIp, sizeof(newIp), WiFi.localIP().toString().c_str());
    if (strcmp(newError, "WiFi 未连接") == 0 ||
        strcmp(newError, "正在同步时间") == 0) {
      newError[0] = '\0';
    }
  } else {
    copyStr(newError, sizeof(newError), "WiFi 未连接");
  }

  const bool changed = net_.wifiConnected != connected ||
                       abs((int)newRssi - (int)net_.rssi) > 1 ||
                       strcmp(net_.ip, newIp) != 0 ||
                       strcmp(net_.lastError, newError) != 0 ||
                       (!connected && net_.weatherOnline);

  if (xSemaphoreTake(mutex_, pdMS_TO_TICKS(30)) == pdTRUE) {
    net_.wifiConnected = connected;
    net_.rssi = newRssi;
    copyStr(net_.ip, sizeof(net_.ip), newIp);
    copyStr(net_.lastError, sizeof(net_.lastError), newError);
    if (!connected) net_.weatherOnline = false;
    if (changed) net_.revision++;
    xSemaphoreGive(mutex_);
  }
}

void WeatherService::taskLoop() {
  WiFi.persistent(false);
  WiFi.setAutoReconnect(true);

  for (;;) {
    const uint32_t now = millis();

    // 设置页正在扫描 WiFi：暂停本状态机，避免 begin() 让扫描返回失败
    if (gWifiHold) {
      vTaskDelay(pdMS_TO_TICKS(200));
      continue;
    }

    // 设置页/控制中心可能随时改动 WiFi（开关、新密码），这里跟着刷新。
    if (settings::revision() != lastSettingsRevision_) {
      lastSettingsRevision_ = settings::revision();
      net_.configured = wifiConfigured();
      wifiStarted_ = false;
      forceRefresh_ = true;
      if (WiFi.status() == WL_CONNECTED) WiFi.disconnect();
      Serial.printf("[wifi] settings changed, ssid=%s enabled=%d\n",
                    settings::get().wifiSsid,
                    settings::get().wifiEnabled ? 1 : 0);
    }

    if (!settings::get().wifiEnabled) {
      if (WiFi.getMode() != WIFI_OFF) {
        WiFi.disconnect(true);
        WiFi.mode(WIFI_OFF);
        Serial.println("[wifi] turned off from control center");
      }
      wifiConnectedSinceMs_ = 0;
      updateNetworkState(false);
      vTaskDelay(pdMS_TO_TICKS(500));
      continue;
    }

    if (!wifiConfigured()) {
      net_.configured = false;
      wifiConnectedSinceMs_ = 0;
      updateNetworkState(false);
      vTaskDelay(pdMS_TO_TICKS(1000));
      continue;
    }
    net_.configured = true;

    if (WiFi.status() != WL_CONNECTED) {
      wifiConnectedSinceMs_ = 0;
      updateNetworkState(false);

      if (!wifiStarted_ || now - lastWifiAttemptMs_ >= WIFI_RETRY_MS) {
        lastWifiAttemptMs_ = now;
        wifiStarted_ = true;
        Serial.printf("[wifi] connecting to %s\n", settings::get().wifiSsid);
        WiFi.mode(WIFI_STA);
        WiFi.disconnect();
        WiFi.begin(settings::get().wifiSsid, settings::get().wifiPass);
      }
      vTaskDelay(pdMS_TO_TICKS(500));
      continue;
    }

    if (wifiConnectedSinceMs_ == 0) {
      wifiConnectedSinceMs_ = now;
      forceRefresh_ = true;  // refresh after a reconnect
      Serial.printf("[wifi] connected, ip=%s rssi=%d\n",
                    WiFi.localIP().toString().c_str(), WiFi.RSSI());
    }
    updateNetworkState(true);

#if WEATHER_AUTO_LOCATE
    // IP 定位：没有缓存、或用户在设置里点了“重新定位”时拉一次
    {
      static uint32_t lastGeoAttemptMs = 0;
      if (forceRelocate_) {
        forceRelocate_ = false;
        geoClear();
        lastGeoAttemptMs = 0;
        forceRefresh_ = true;
        Serial.println("[geo] manual relocate");
      }
      if (!geo.valid &&
          (lastGeoAttemptMs == 0 || now - lastGeoAttemptMs >= GEO_RETRY_MS)) {
        lastGeoAttemptMs = now;
        if (geoFetch()) forceRefresh_ = true;
      }
    }
#else
    forceRelocate_ = false;
#endif

    time_t epoch = time(nullptr);
    if (epoch > (time_t)EPOCH_2024) {
      if (!timeSynced_) {
        timeSynced_ = true;
        forceRefresh_ = true;  // refresh once more so the "updated" stamp is valid
        if (xSemaphoreTake(mutex_, pdMS_TO_TICKS(30)) == pdTRUE) {
          net_.timeSynced = true;
          net_.lastError[0] = '\0';
          net_.revision++;
          xSemaphoreGive(mutex_);
        }
        Serial.printf("[ntp] time synced: %s", ctime(&epoch));
      }
    } else if (!timeSynced_ && (lastNtpAttemptMs_ == 0 ||
                                now - lastNtpAttemptMs_ >= NTP_RETRY_MS)) {
      lastNtpAttemptMs_ = now;
      Serial.println("[ntp] requesting time");
      configTzTime(LOCAL_TZ, NTP_SERVER_1, NTP_SERVER_2, NTP_SERVER_3);
    }

    // Periodic resync (keeps drift small without hammering the servers).
    if (timeSynced_ && now - lastNtpAttemptMs_ >= NTP_RESYNC_MS) {
      lastNtpAttemptMs_ = now;
      configTzTime(LOCAL_TZ, NTP_SERVER_1, NTP_SERVER_2, NTP_SERVER_3);
    }

    const uint32_t interval = (uint32_t)WEATHER_REFRESH_MIN * 60UL * 1000UL;
    const bool due = forceRefresh_ || !hasWeather_ ||
                     (now - lastWeatherAttemptMs_ >= interval);
    const bool retryDue = !hasWeather_ && lastWeatherAttemptMs_ != 0 &&
                          (now - lastWeatherAttemptMs_ >= WEATHER_RETRY_SEC * 1000UL);

    if (due || retryDue) {
      forceRefresh_ = false;
      lastWeatherAttemptMs_ = now;
      if (xSemaphoreTake(mutex_, pdMS_TO_TICKS(30)) == pdTRUE) {
        net_.fetching = true;
        net_.weatherOnline = hasWeather_;
        net_.revision++;
        xSemaphoreGive(mutex_);
      }

      const bool ok = fetchWeather();

      if (xSemaphoreTake(mutex_, pdMS_TO_TICKS(30)) == pdTRUE) {
        net_.fetching = false;
        net_.weatherOnline = ok || hasWeather_;
        net_.revision++;
        xSemaphoreGive(mutex_);
      }
    }

    vTaskDelay(pdMS_TO_TICKS(500));
  }
}

bool WeatherService::fetchWeather() {
  WiFiClientSecure client;
  // Public, read-only weather data; no account token is sent.  Certificate
  // pinning is intentionally omitted so the clock keeps working when the
  // provider rotates its Let's Encrypt chain.  If you want strict TLS,
  // replace this with client.setCACert(...).
  client.setInsecure();
  client.setHandshakeTimeout(10);

  HTTPClient http;
  http.setConnectTimeout(8000);
  http.setTimeout(HTTP_TIMEOUT_MS);
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  http.useHTTP10(true);

  const char* url = buildUrl();
  Serial.printf("[weather] GET %s\n", url);

  if (!http.begin(client, url)) {
    publishError("HTTP 初始化失败");
    Serial.println("[weather] begin failed");
    return false;
  }
  http.setUserAgent("AERIS-WeatherClock/2.0");

  const int httpCode = http.GET();
  if (httpCode != HTTP_CODE_OK) {
    char msg[64];
    snprintf(msg, sizeof(msg), "HTTP %d %s", httpCode,
             http.errorToString(httpCode).c_str());
    publishError(msg);
    Serial.printf("[weather] %s\n", msg);
    http.end();
    return false;
  }

  String payload = http.getString();
  http.end();
  Serial.printf("[weather] payload %u bytes\n", (unsigned)payload.length());

  JsonDocument doc;
  const DeserializationError err = deserializeJson(doc, payload);
  if (err) {
    publishError("JSON 解析失败");
    Serial.printf("[weather] json: %s\n", err.c_str());
    return false;
  }

  JsonObject current = doc["current"].as<JsonObject>();
  if (current.isNull()) {
    publishError("天气字段缺失");
    return false;
  }

  const float temp = current["temperature_2m"] | NAN;
  const int code = current["weather_code"] | -1;
  if (isnan(temp) || code < 0) {
    publishError("天气字段无效");
    return false;
  }

  WeatherData fresh;
  fresh.temp = temp;
  fresh.feels = current["apparent_temperature"] | NAN;
  fresh.humidity = current["relative_humidity_2m"] | NAN;
  fresh.wind = current["wind_speed_10m"] | NAN;
  fresh.precipitation = current["precipitation"] | NAN;
  fresh.code = (int16_t)code;
  fresh.isDay = (current["is_day"] | 1) != 0;
  fresh.updatedEpoch = time(nullptr);
  copyStr(fresh.city, sizeof(fresh.city), geo.city);

  fresh.env.windDir = current["wind_direction_10m"] | NAN;
  fresh.env.pressure = current["pressure_msl"] | NAN;
  fresh.env.cloud = current["cloud_cover"] | NAN;
  fresh.env.uv = current["uv_index"] | NAN;
  fresh.env.visibility = current["visibility"] | NAN;
  fresh.env.dewPoint = current["dew_point_2m"] | NAN;
  fresh.env.gust = current["wind_gusts_10m"] | NAN;

  // ---- 逐小时 ----
  JsonObject hourly = doc["hourly"].as<JsonObject>();
  JsonArray hTemp = hourly["temperature_2m"].as<JsonArray>();
  JsonArray hCode = hourly["weather_code"].as<JsonArray>();
  JsonArray hPop = hourly["precipitation_probability"].as<JsonArray>();
  JsonArray hWind = hourly["wind_speed_10m"].as<JsonArray>();
  JsonArray hUv = hourly["uv_index"].as<JsonArray>();
  JsonArray hDay = hourly["is_day"].as<JsonArray>();

  if (!hTemp.isNull()) {
    const size_t hours = hTemp.size();
    JsonArray hTime = hourly["time"].as<JsonArray>();
    if (!hTime.isNull() && hTime.size() > 0) {
      const char* first = hTime[0].as<const char*>();
      if (first && strlen(first) >= 13) {
        const int hh = (first[11] - '0') * 10 + (first[12] - '0');
        if (hh >= 0 && hh <= 23) fresh.hourlyStartHour = (uint8_t)hh;
      }
    }

    const size_t limit = hours < kHourlyHours ? hours : kHourlyHours;
    for (size_t i = 0; i < limit; ++i) {
      HourlyPoint& p = fresh.hourly[i];
      p.temp10 = toTenths(atFloat(hTemp, i));
      p.code = atInt16(hCode, i, 0);
      p.pop = clampU8(atFloat(hPop, i), 0, 100);
      p.wind10 = clampU8(atFloat(hWind, i) * 10.0f, 0, 255);
      p.uv10 = clampU8(atFloat(hUv, i) * 10.0f, 0, 255);
      p.isDay = (uint8_t)(atInt16(hDay, i, 1) != 0 ? 1 : 0);
    }
    fresh.hourlyCount = (uint8_t)limit;
  }

  // ---- 逐日 ----
  JsonObject daily = doc["daily"].as<JsonObject>();
  JsonArray dTime = daily["time"].as<JsonArray>();
  JsonArray dCode = daily["weather_code"].as<JsonArray>();
  JsonArray dMax = daily["temperature_2m_max"].as<JsonArray>();
  JsonArray dMin = daily["temperature_2m_min"].as<JsonArray>();
  JsonArray dSunrise = daily["sunrise"].as<JsonArray>();
  JsonArray dSunset = daily["sunset"].as<JsonArray>();
  JsonArray dUv = daily["uv_index_max"].as<JsonArray>();
  JsonArray dRain = daily["precipitation_sum"].as<JsonArray>();
  JsonArray dPop = daily["precipitation_probability_max"].as<JsonArray>();
  JsonArray dWind = daily["wind_speed_10m_max"].as<JsonArray>();
  JsonArray dGust = daily["wind_gusts_10m_max"].as<JsonArray>();

  if (dTime.isNull() || dCode.isNull() || dMax.isNull() || dMin.isNull()) {
    publishError("预报字段缺失");
    return false;
  }

  size_t days = dTime.size();
  if (days > kForecastDays) days = kForecastDays;
  fresh.dayCount = (uint8_t)days;

  for (size_t i = 0; i < days; ++i) {
    DailyForecast& day = fresh.days[i];
    const char* date = dTime[i].as<const char*>();

    int y = 2000, m = 1, dd = 1;
    if (date && strlen(date) >= 10) {
      y = (date[0] - '0') * 1000 + (date[1] - '0') * 100 +
          (date[2] - '0') * 10 + (date[3] - '0');
      m = (date[5] - '0') * 10 + (date[6] - '0');
      dd = (date[8] - '0') * 10 + (date[9] - '0');
    }
    if (m < 1 || m > 12 || dd < 1 || dd > 31) {
      m = 1;
      dd = 1;
    }
    day.month = (uint8_t)m;
    day.mday = (uint8_t)dd;
    day.weekday = weekdayFromYmd(y, m, dd);

    day.code = atInt16(dCode, i, 0);
    day.tmax10 = toTenths(atFloat(dMax, i));
    day.tmin10 = toTenths(atFloat(dMin, i));
    day.pop = clampU8(atFloat(dPop, i), 0, 100);
    day.uvMax10 = clampU8(atFloat(dUv, i) * 10.0f, 0, 255);
    day.windMax10 = clampU8(atFloat(dWind, i) * 10.0f, 0, 255);
    day.gustMax10 = clampU8(atFloat(dGust, i) * 10.0f, 0, 255);
    day.sunriseMin = parseClockMinutes(dSunrise[i].as<const char*>());
    day.sunsetMin = parseClockMinutes(dSunset[i].as<const char*>());
    // precipitation_sum 以 0.1mm 存，最大 3276.7mm
    const float rain = atFloat(dRain, i);
    day.precip10 = isnan(rain) ? 0 : (int16_t)lroundf(rain * 10.0f);
  }

  deriveAlerts(fresh);
  buildLifeIndices(fresh);

  if (xSemaphoreTake(mutex_, pdMS_TO_TICKS(50)) == pdTRUE) {
    fresh.valid = true;
    fresh.revision = data_.revision + 1;
    data_ = fresh;
    hasWeather_ = true;
    net_.weatherOnline = true;
    net_.timeSynced = timeSynced_;
    net_.lastError[0] = '\0';
    net_.revision++;
    xSemaphoreGive(mutex_);
  }

  Serial.printf(
      "[weather] %.1f C, code=%d, days=%u, hours=%u, alerts=%u, "
      "life=%u, free heap=%lu\n",
      fresh.temp, (int)fresh.code, (unsigned)fresh.dayCount,
      (unsigned)fresh.hourlyCount, (unsigned)fresh.alertCount,
      (unsigned)fresh.lifeCount, (unsigned long)ESP.getFreeHeap());
  if (fresh.alertCount > 0) {
    for (uint8_t i = 0; i < fresh.alertCount; ++i) {
      Serial.printf("[alert] %s (level=%u)\n", fresh.alerts[i].text,
                    (unsigned)fresh.alerts[i].level);
    }
  }
  if (fresh.dayCount > 0) {
    Serial.printf("[weather] today %u/%u h%u l%u pop=%u uv=%.1f sr=%02u:%02u "
                  "ss=%02u:%02u\n",
                  (unsigned)fresh.days[0].month, (unsigned)fresh.days[0].mday,
                  (unsigned)fresh.days[0].tmax10,
                  (unsigned)fresh.days[0].tmin10, (unsigned)fresh.days[0].pop,
                  fresh.days[0].uvMax10 / 10.0,
                  (unsigned)(fresh.days[0].sunriseMin / 60),
                  (unsigned)(fresh.days[0].sunriseMin % 60),
                  (unsigned)(fresh.days[0].sunsetMin / 60),
                  (unsigned)(fresh.days[0].sunsetMin % 60));
  }
  for (uint8_t i = 0; i < fresh.lifeCount; ++i) {
    Serial.printf("[life] %s: %s\n", fresh.life[i].name, fresh.life[i].level);
  }
  return true;
}

WeatherKind weather_kind_from_code(int code, bool isDay) {
  switch (code) {
    case 0:
      return isDay ? WeatherKind::CLEAR_DAY : WeatherKind::CLEAR_NIGHT;
    case 1:
    case 2:
      return isDay ? WeatherKind::PARTLY_DAY : WeatherKind::PARTLY_NIGHT;
    case 3:
      return WeatherKind::CLOUDY;
    case 45:
    case 48:
      return WeatherKind::FOG;
    case 51:
    case 53:
    case 55:
    case 56:
    case 57:
      return WeatherKind::DRIZZLE;
    case 61:
    case 63:
    case 65:
    case 66:
    case 67:
    case 80:
    case 81:
    case 82:
      return WeatherKind::RAIN;
    case 71:
    case 73:
    case 75:
    case 77:
    case 85:
    case 86:
      return WeatherKind::SNOW;
    case 95:
    case 96:
    case 99:
      return WeatherKind::THUNDER;
    default:
      return WeatherKind::CLOUDY;
  }
}

const char* weather_text_cn(int code) {
  switch (code) {
    case 0: return "晴";
    case 1: return "晴间多云";
    case 2: return "多云";
    case 3: return "阴";
    case 45:
    case 48: return "雾";
    case 51:
    case 53:
    case 55: return "毛毛雨";
    case 56:
    case 57: return "冻雨";
    case 61: return "小雨";
    case 63: return "中雨";
    case 65: return "大雨";
    case 66:
    case 67: return "冻雨";
    case 71: return "小雪";
    case 73: return "中雪";
    case 75: return "大雪";
    case 77: return "米雪";
    case 80: return "阵雨";
    case 81: return "强阵雨";
    case 82: return "暴雨";
    case 85: return "阵雪";
    case 86: return "强阵雪";
    case 95: return "雷阵雨";
    case 96:
    case 99: return "雷暴冰雹";
    default: return "未知";
  }
}

const char* weather_text_short(int code) {
  switch (code) {
    case 0: return "晴";
    case 1:
    case 2: return "多云";
    case 3: return "阴";
    case 45:
    case 48: return "雾";
    case 51:
    case 53:
    case 55: return "毛毛雨";
    case 56:
    case 57: return "冻雨";
    case 61: return "小雨";
    case 63: return "中雨";
    case 65: return "大雨";
    case 66:
    case 67: return "冻雨";
    case 71: return "小雪";
    case 73: return "中雪";
    case 75: return "大雪";
    case 77: return "米雪";
    case 80:
    case 81: return "阵雨";
    case 82: return "暴雨";
    case 85:
    case 86: return "阵雪";
    case 95:
    case 96:
    case 99: return "雷雨";
    default: return "未知";
  }
}

const char* weekday_cn(int wday) {
  static const char* names[] = {"周日", "周一", "周二", "周三",
                                "周四", "周五", "周六"};
  if (wday < 0 || wday > 6) return "";
  return names[wday];
}

const char* uv_level_cn(float uv) {
  if (isnan(uv)) return "--";
  if (uv < 3.0f) return "弱";
  if (uv < 6.0f) return "中等";
  if (uv < 8.0f) return "强";
  if (uv < 11.0f) return "很强";
  return "极强";
}

const char* wind_dir_cn(float degrees) {
  if (isnan(degrees)) return "--";
  float deg = fmodf(degrees, 360.0f);
  if (deg < 0.0f) deg += 360.0f;
  static const char* names[] = {"北", "东北", "东", "东南",
                                "南", "西南", "西", "西北"};
  const int idx = (int)((deg + 22.5f) / 45.0f) % 8;
  return names[idx];
}

const char* alert_level_cn(AlertLevel level) { return level_cn(level); }
