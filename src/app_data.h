#pragma once

#include <Arduino.h>
#include <time.h>

// ============================================================
//  预报表数上限
//  Open-Meteo forecast_days 最大 16；这里取 15 天，留一天余量。
// ============================================================
inline constexpr uint8_t kForecastDays = 15;
inline constexpr uint8_t kHourlyHours = 24;
inline constexpr uint8_t kMaxAlerts = 3;
inline constexpr uint8_t kLifeCount = 8;

enum class WeatherKind : uint8_t {
  CLEAR_DAY = 0,
  CLEAR_NIGHT,
  PARTLY_DAY,
  PARTLY_NIGHT,
  CLOUDY,
  FOG,
  DRIZZLE,
  RAIN,
  SNOW,
  THUNDER
};

// ---- 逐小时 ----
// 全部用定点整数存储，WeatherData 可以安全地按值拷贝。
struct HourlyPoint {
  int16_t temp10;   // 温度 * 10 °C
  int16_t code;     // WMO weather code
  uint8_t pop;      // 降水概率 %
  uint8_t uv10;     // 紫外线指数 * 10（0..160）
  uint8_t wind10;   // 风速 * 10 m/s（0..255 = 0..25.5 m/s）
  uint8_t isDay;    // 1 = 白天
};

// ---- 逐日 ----
struct DailyForecast {
  int16_t code;
  int16_t tmax10;
  int16_t tmin10;
  int16_t precip10;     // 日累计降水 * 10 mm
  uint16_t sunriseMin;  // 当日 00:00 起的分钟数
  uint16_t sunsetMin;
  uint8_t pop;        // 降水概率 %
  uint8_t uvMax10;    // 紫外线峰值 * 10
  uint8_t windMax10;  // 最大风速 * 10 m/s
  uint8_t gustMax10;  // 最大阵风 * 10 m/s
  uint8_t month;
  uint8_t mday;
  uint8_t weekday;  // 0 = 周日
};

// ---- 预警 ----
enum class AlertLevel : uint8_t { BLUE = 0, YELLOW = 1, ORANGE = 2, RED = 3 };

struct WeatherAlert {
  char text[24];  // 例如 "暴雨黄色预警"
  AlertLevel level;
};

// ---- 生活指数 ----
// name/level 指向字符串字面量，不占用运行时内存。
struct LifeIndex {
  const char* name;
  const char* level;
};

// ---- 实况环境数据（除温度/湿度/风以外）----
struct EnvNow {
  float windDir = NAN;     // 风向 °
  float pressure = NAN;    // 海平面气压 hPa
  float cloud = NAN;       // 云量 %
  float uv = NAN;          // 紫外线指数（当前小时）
  float visibility = NAN;  // 能见度 m
  float dewPoint = NAN;    // 露点 °C
  float gust = NAN;        // 阵风 m/s
};

struct WeatherData {
  bool valid = false;
  uint32_t revision = 0;
  time_t updatedEpoch = 0;

  // 实况
  int16_t code = -1;
  bool isDay = true;
  char city[24] = "";  // 运行时城市名（IP 定位或 config.h）
  float temp = NAN;
  float feels = NAN;
  float humidity = NAN;
  float wind = NAN;
  float precipitation = NAN;
  EnvNow env;

  // 逐小时
  HourlyPoint hourly[kHourlyHours];
  uint8_t hourlyCount = 0;      // 实际有效条数
  uint8_t hourlyStartHour = 0;  // hourly[0] 对应的小时（0..23）

  // 逐日
  DailyForecast days[kForecastDays];
  uint8_t dayCount = 0;

  // 预警（按严重程度从高到低排列）
  WeatherAlert alerts[kMaxAlerts];
  uint8_t alertCount = 0;

  // 生活指数
  LifeIndex life[kLifeCount];
  uint8_t lifeCount = 0;
};

struct SensorData {
  bool valid = false;
  uint32_t revision = 0;
  float temp = NAN;
  float humidity = NAN;
};

struct NetInfo {
  uint32_t revision = 0;
  bool configured = false;
  bool wifiConnected = false;
  bool timeSynced = false;
  bool weatherOnline = false;
  bool fetching = false;
  int8_t rssi = 0;
  char ip[16] = "--";
  char lastError[64] = "";
};

// Shared helpers (implemented in weather.cpp).
WeatherKind weather_kind_from_code(int code, bool isDay);
const char* weather_text_cn(int code);
const char* weather_text_short(int code);
const char* weekday_cn(int wday);
const char* uv_level_cn(float uv);
const char* wind_dir_cn(float degrees);
const char* alert_level_cn(AlertLevel level);
