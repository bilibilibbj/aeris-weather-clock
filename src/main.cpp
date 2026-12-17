#include <Arduino.h>
#include <Arduino_GFX_Library.h>
#include <lvgl.h>

#include "app_data.h"
#include "board_pins.h"
#include "config.h"
#include "fonts.h"
#include "sensor.h"
#include "shell.h"
#include "hwmon.h"
#include "system_settings.h"
#include "screenshot.h"
#include "touch.h"
#include "ui.h"
#include "wallpaper.h"
#include "weather.h"

namespace {

Arduino_DataBus* bus = new Arduino_ESP32SPI(
    PIN_LCD_DC, PIN_LCD_CS, PIN_LCD_SCK, PIN_LCD_MOSI, PIN_LCD_MISO);
Arduino_GFX* gfx =
    new Arduino_ILI9341(bus, PIN_LCD_RST, LCD_ROTATION, false);

lv_disp_draw_buf_t draw_buf;
lv_color_t buf1[320 * 20];
lv_color_t buf2[320 * 20];

WeatherService weather;
SensorService sensor;
bool button_lock = false;

enum class ButtonEvent : uint8_t { NONE, SHORT, LONG };

void flush_cb(lv_disp_drv_t* drv, const lv_area_t* area, lv_color_t* color_p) {
  const uint32_t w = area->x2 - area->x1 + 1;
  const uint32_t h = area->y2 - area->y1 + 1;
  gfx->draw16bitRGBBitmap(area->x1, area->y1, (uint16_t*)color_p, w, h);
  screenshot::captureArea(area->x1, area->y1, area->x2, area->y2,
                          (const uint16_t*)color_p);
  lv_disp_flush_ready(drv);
}

void touch_read_cb(lv_indev_drv_t* drv, lv_indev_data_t* data) {
  (void)drv;
  touch.read(data);
}

void request_refresh() {
  weather.requestRefresh();
}

void begin_touch_calibration() {
  touch.startCalibration();
  ui_show_calibration();
}

ButtonEvent poll_button(uint32_t now, bool& lock_until_release) {
  static bool raw_last = HIGH;
  static bool pressed = false;
  static bool long_fired = false;
  static uint32_t last_change = 0;
  static uint32_t press_start = 0;

  const bool raw = digitalRead(PIN_BUTTON);
  if (lock_until_release) {
    // The button was held at power-up to force touch calibration.  Ignore
    // that initial hold until it is released, so it cannot skip calibration.
    raw_last = raw;
    last_change = now;
    if (raw == HIGH) lock_until_release = false;
    return ButtonEvent::NONE;
  }

  if (raw != raw_last) {
    raw_last = raw;
    last_change = now;
  }

  if (now - last_change > 25) {
    const bool is_down = (raw == LOW);
    if (is_down && !pressed) {
      pressed = true;
      press_start = now;
      long_fired = false;
    } else if (!is_down && pressed) {
      pressed = false;
      if (!long_fired) return ButtonEvent::SHORT;
    }
  }

  if (pressed && !long_fired && now - press_start > 1200) {
    long_fired = true;
    return ButtonEvent::LONG;
  }
  return ButtonEvent::NONE;
}

void update_time_ui() {
  static int last_sec = -2;
  static bool last_valid = false;

  struct tm timeinfo;
  const bool ok = getLocalTime(&timeinfo, 0);
  if (ok) {
    if (!last_valid || timeinfo.tm_sec != last_sec) {
      ui_update_time(&timeinfo, true);
      last_sec = timeinfo.tm_sec;
      last_valid = true;
    }
  } else if (last_valid || last_sec == -2) {
    ui_update_time(nullptr, false);
    last_sec = -1;
    last_valid = false;
  }
}

}  // namespace

void setup() {
  Serial.begin(115200);
#if UART_DEBUG_LOG
  // UART0 接到开发板上的 CH343（USB-UART）那个 USB-C 口。
  // 原生 USB 口没插时，也能从这里看运行状态。
  Serial0.begin(115200);
  Serial0.printf("\n[uart] AERIS %s debug console\n", FW_VERSION);
#endif
  delay(250);
  Serial.printf("\n\nAERIS weather clock %s\n", FW_VERSION);
  Serial.printf("board: ESP32-S3-N16R8, flash=%u MB, psram=%u MB\n",
                (unsigned)(ESP.getFlashChipSize() / (1024UL * 1024UL)),
                (unsigned)(ESP.getPsramSize() / (1024UL * 1024UL)));

  if (!gfx->begin(40000000)) {
    Serial.println("[lcd] begin() failed, continuing anyway");
  }
  gfx->invertDisplay(LCD_INVERT != 0);
  gfx->fillScreen(0x0000);

  lv_init();
  lv_disp_draw_buf_init(&draw_buf, buf1, buf2, 320 * 20);

  static lv_disp_drv_t disp_drv;
  lv_disp_drv_init(&disp_drv);
  disp_drv.hor_res = 320;
  disp_drv.ver_res = 240;
  disp_drv.flush_cb = flush_cb;
  disp_drv.draw_buf = &draw_buf;
  disp_drv.full_refresh = 0;
  lv_disp_drv_register(&disp_drv);

  settings::begin();
  hwmon::begin();
  wallpaper::begin();
  screenshot::begin();
  ui_init();
  shell_init();

  pinMode(PIN_BUTTON, INPUT_PULLUP);
  const bool force_calibration = digitalRead(PIN_BUTTON) == LOW;
  button_lock = force_calibration;

  ui_set_refresh_callback(request_refresh);
  ui_set_calibrate_callback(begin_touch_calibration);

  static lv_indev_drv_t indev_drv;
  lv_indev_drv_init(&indev_drv);
  indev_drv.type = LV_INDEV_TYPE_POINTER;
  indev_drv.read_cb = touch_read_cb;
  lv_indev_drv_register(&indev_drv);

  sensor.begin();
  weather.begin();

  if (touch.begin(force_calibration)) {
    ui_show_calibration();
  } else {
    ui_show_main();
  }

  // Draw the initial placeholders immediately.
  ui_update_time(nullptr, false);
  WeatherData w;
  NetInfo n;
  if (weather.snapshot(w, n)) {
    ui_update_weather(w);
    ui_update_network(n);
  }
  ui_update_sensor(sensor.snapshot());

  Serial.println("[ui] ready");
}

void loop() {
  static uint32_t last_tick = 0;
  static uint32_t last_weather_rev = UINT32_MAX;
  static uint32_t last_net_rev = UINT32_MAX;
  static uint32_t last_sensor_rev = UINT32_MAX;
  static bool was_calibrating = false;
  static uint8_t last_cal_step = 255;

  const uint32_t now = millis();
  lv_tick_inc(now - last_tick);
  last_tick = now;

  lv_timer_handler();
  update_time_ui();
  sensor.loop();
  touch.loop();
  shell_loop();
  hwmon::loop();
  wallpaper::tick();

#if UART_DEBUG_LOG
  // UART0 调试命令：w/a/s/h/b/c/n/?（见 shell.cpp）
  while (Serial0.available() > 0) {
    const int ch = Serial0.read();
    if (ch > 0) shell_uart_command((char)ch);
  }
  // USB CDC 也接受同样的命令（调试方便）
  while (Serial.available() > 0) {
    const int ch = Serial.read();
    if (ch > 0) shell_uart_command((char)ch);
  }
#endif

  const bool calibrating = touch.isCalibrating();
  if (calibrating) {
    if (touch.calibrationStep() != last_cal_step) {
      ui_update_calibration(touch.calibrationStep());
      last_cal_step = touch.calibrationStep();
    }
  } else if (was_calibrating) {
    if (touch.calibrationFailed()) {
      ui_show_calibration_error();
    } else if (touch.isCalibrated()) {
      ui_show_main();
    }
    last_cal_step = 255;
  }
  was_calibrating = calibrating;

  const ButtonEvent button = poll_button(now, button_lock);
  if (touch.isCalibrating()) {
    // Long press BOOT skips a broken/unconnected touch panel.
    if (button == ButtonEvent::LONG) {
      touch.cancelCalibration();
      ui_show_main();
    }
  } else if (touch.calibrationFailed()) {
    if (button == ButtonEvent::SHORT) {
      touch.startCalibration();
      ui_show_calibration();
    } else if (button == ButtonEvent::LONG) {
      touch.cancelCalibration();
      ui_show_main();
    }
  } else {
    if (button == ButtonEvent::SHORT) {
      shell_button_short();
      Serial.printf("[ui] short press, page=%d\n", ui_current_page());
    } else if (button == ButtonEvent::LONG) {
      weather.requestRefresh();
      Serial.println("[ui] manual weather refresh");
    }

    const TouchService::Swipe swipe = touch.consumeSwipe();
    if (swipe != TouchService::Swipe::NONE) {
      if (!shell_handle_swipe(swipe, touch.swipeStartX(),
                              touch.swipeStartY())) {
        if (swipe == TouchService::Swipe::LEFT) {
          ui_next_page();
        } else if (swipe == TouchService::Swipe::RIGHT) {
          ui_prev_page();
        }
      }
    }
  }

  WeatherData w;
  NetInfo n;
  if (weather.snapshot(w, n)) {
    if (w.revision != last_weather_rev) {
      ui_update_weather(w);
      last_weather_rev = w.revision;
    }
    if (n.revision != last_net_rev) {
      ui_update_network(n);
      last_net_rev = n.revision;
    }
  }

#if UART_DEBUG_LOG
  // 天气数据变化时、以及每 UART_DEBUG_PERIOD_MS，往 UART0 打一份状态。
  {
    static uint32_t last_dbg_ms = 0;
    static uint32_t last_dbg_rev = UINT32_MAX;
    const bool due = (uint32_t)(now - last_dbg_ms) >= UART_DEBUG_PERIOD_MS;
    if (due || w.revision != last_dbg_rev) {
      last_dbg_ms = now;
      last_dbg_rev = w.revision;

      lv_mem_monitor_t mon;
      lv_mem_monitor(&mon);
      Serial0.printf(
          "[stat] valid=%d city=%s days=%u hours=%u alerts=%u life=%u "
          "heap=%lu lvfree=%u\n",
          w.valid ? 1 : 0, w.city[0] ? w.city : "-", (unsigned)w.dayCount,
          (unsigned)w.hourlyCount, (unsigned)w.alertCount,
          (unsigned)w.lifeCount, (unsigned long)ESP.getFreeHeap(),
          (unsigned)mon.free_size);
      for (uint8_t i = 0; i < w.alertCount; ++i) {
        Serial0.printf("[stat] alert %s (level=%u)\n", w.alerts[i].text,
                       (unsigned)w.alerts[i].level);
      }
      for (uint8_t i = 0; i < w.lifeCount; ++i) {
        Serial0.printf("[stat] life %s=%s\n", w.life[i].name, w.life[i].level);
      }
      if (w.dayCount > 0) {
        const DailyForecast& d0 = w.days[0];
        Serial0.printf(
            "[stat] day0 %02u/%02u weekday=%u tmax10=%d tmin10=%d pop=%u "
            "uv10=%u sr=%02u:%02u ss=%02u:%02u precip10=%d gust10=%u\n",
            (unsigned)d0.month, (unsigned)d0.mday, (unsigned)d0.weekday,
            (int)d0.tmax10, (int)d0.tmin10, (unsigned)d0.pop,
            (unsigned)d0.uvMax10, (unsigned)(d0.sunriseMin / 60),
            (unsigned)(d0.sunriseMin % 60), (unsigned)(d0.sunsetMin / 60),
            (unsigned)(d0.sunsetMin % 60), (int)d0.precip10,
            (unsigned)d0.gustMax10);
      }
      if (w.hourlyCount > 0) {
        const HourlyPoint& h0 = w.hourly[0];
        Serial0.printf("[stat] hour0 temp10=%d code=%d pop=%u startHour=%u\n",
                       (int)h0.temp10, (int)h0.code, (unsigned)h0.pop,
                       (unsigned)w.hourlyStartHour);
      }
    }
  }
#endif

  const SensorData s = sensor.snapshot();
  if (s.revision != last_sensor_rev) {
    ui_update_sensor(s);
    last_sensor_rev = s.revision;
  }

  delay(5);
}

// 设置页“重新定位”按钮的钩子（weather 在匿名命名空间里，这里暴露给 shell）
void app_request_relocate() { weather.requestRelocate(); }

void app_begin_touch_calibration() { begin_touch_calibration(); }
