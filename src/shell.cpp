// 桌面外壳：应用中心、控制中心（顶部下拉）、设置（WiFi 扫描 + 屏幕键盘）、
// 硬件监控、关于。
//
// 交互约定（与 main.cpp 的手势路由配合）：
//   * 顶部 60px 内向下滑        -> 控制中心
//   * 左缘 40px 内向右滑        -> 应用中心
//   * 应用内滑动 / 短按按键     -> 返回应用中心
//   * 天气应用内左右滑          -> 切换天气的 6 个页面

#include "shell.h"

#include <time.h>

#include "screenshot.h"
#include "touch.h"
#include <esp_wifi.h>
#include "weather.h"

#include <Arduino.h>
#include <BLEDevice.h>
#include <WiFi.h>
#include <lvgl.h>

#include "config.h"
#include "fonts.h"
#include "hwmon.h"
#include "system_settings.h"
#include "ui.h"
#include "wallpaper.h"

// 校准入口在 main.cpp
void app_begin_touch_calibration();

namespace {

// ---------------- 配色（与 ui.cpp 一致） ----------------
constexpr uint32_t C_BG = 0x060A0F;
constexpr uint32_t C_CARD = 0x0E1620;
constexpr uint32_t C_BORDER = 0x1B2A38;
constexpr uint32_t C_TEXT = 0xF2F6FA;
constexpr uint32_t C_DIM = 0x8FA3B5;
constexpr uint32_t C_FAINT = 0x5A6C7C;
constexpr uint32_t C_ACCENT = 0x5EE7FF;
constexpr uint32_t C_ACCENT_DARK = 0x1E6FD9;
constexpr uint32_t C_GREEN = 0x4ADE80;
constexpr uint32_t C_AMBER = 0xFBBF24;
constexpr uint32_t C_RED = 0xF87171;
constexpr uint32_t C_INK = 0x08121A;

static inline lv_color_t col(uint32_t v) { return lv_color_hex(v); }

enum View : uint8_t {
  VIEW_WEATHER,
  VIEW_APPS,
  VIEW_SETTINGS,
  VIEW_ABOUT,
  VIEW_HWMON,
  VIEW_WALL,
};

View g_view = VIEW_WEATHER;

// ---------------- 基础控件 ----------------
lv_obj_t* obj_new(lv_obj_t* parent) {
  lv_obj_t* o = lv_obj_create(parent);
  lv_obj_remove_style_all(o);
  lv_obj_clear_flag(o, LV_OBJ_FLAG_SCROLLABLE);
  return o;
}

lv_obj_t* mk_label(lv_obj_t* parent, const char* text, int x, int y, int w,
                   int h, uint32_t color,
                   lv_text_align_t align = LV_TEXT_ALIGN_LEFT) {
  lv_obj_t* l = lv_label_create(parent);
  lv_label_set_text(l, text);
  lv_obj_set_pos(l, x, y);
  lv_obj_set_size(l, w, h);
  lv_obj_set_style_text_font(l, &ui_18, 0);
  lv_obj_set_style_text_color(l, col(color), 0);
  lv_obj_set_style_text_align(l, align, 0);
  lv_label_set_long_mode(l, LV_LABEL_LONG_CLIP);
  return l;
}

void set_label(lv_obj_t* label, const char* text) {
  if (!label || !text) return;
  if (strcmp(lv_label_get_text(label), text) != 0) {
    lv_label_set_text(label, text);
  }
}

void style_card(lv_obj_t* o, uint32_t bg, int radius) {
  lv_obj_set_style_bg_color(o, col(bg), 0);
  lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(o, radius, 0);
  lv_obj_set_style_border_width(o, 0, 0);
  lv_obj_set_style_pad_all(o, 0, 0);
}

lv_obj_t* mk_card(lv_obj_t* parent, int x, int y, int w, int h, uint32_t bg,
                  int radius) {
  lv_obj_t* o = obj_new(parent);
  lv_obj_set_pos(o, x, y);
  lv_obj_set_size(o, w, h);
  style_card(o, bg, radius);
  return o;
}

lv_obj_t* mk_button(lv_obj_t* parent, const char* text, int x, int y, int w,
                    int h, uint32_t bg, uint32_t fg, lv_event_cb_t cb,
                    void* user) {
  lv_obj_t* b = obj_new(parent);
  lv_obj_set_pos(b, x, y);
  lv_obj_set_size(b, w, h);
  style_card(b, bg, 8);
  lv_obj_add_flag(b, LV_OBJ_FLAG_CLICKABLE);
  if (cb) lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, user);
  mk_label(b, text, 0, (h - 20) / 2, w, 20, fg, LV_TEXT_ALIGN_CENTER);
  return b;
}

lv_obj_t* mk_slider(lv_obj_t* parent, int x, int y, int w, uint8_t value,
                    lv_event_cb_t cb, void* user) {
  lv_obj_t* s = lv_slider_create(parent);
  lv_obj_set_pos(s, x, y);
  lv_obj_set_size(s, w, 10);
  lv_slider_set_range(s, 0, 100);
  lv_slider_set_value(s, value, LV_ANIM_OFF);
  lv_obj_set_style_bg_color(s, col(C_BORDER), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(s, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_radius(s, 5, LV_PART_MAIN);
  lv_obj_set_style_bg_color(s, col(C_ACCENT), LV_PART_INDICATOR);
  lv_obj_set_style_bg_opa(s, LV_OPA_COVER, LV_PART_INDICATOR);
  lv_obj_set_style_radius(s, 5, LV_PART_INDICATOR);
  lv_obj_set_style_bg_color(s, col(C_TEXT), LV_PART_KNOB);
  lv_obj_set_style_pad_all(s, 3, LV_PART_KNOB);
  if (cb) lv_obj_add_event_cb(s, cb, LV_EVENT_VALUE_CHANGED, user);
  return s;
}

void mk_divider(lv_obj_t* parent, int x, int y, int w) {
  lv_obj_t* line = obj_new(parent);
  lv_obj_set_pos(line, x, y);
  lv_obj_set_size(line, w, 1);
  lv_obj_set_style_bg_color(line, col(C_BORDER), 0);
  lv_obj_set_style_bg_opa(line, LV_OPA_COVER, 0);
}

lv_obj_t* mk_screen() {
  lv_obj_t* s = lv_obj_create(NULL);
  lv_obj_remove_style_all(s);
  lv_obj_set_size(s, 320, 240);
  lv_obj_set_style_bg_color(s, col(C_BG), 0);
  lv_obj_set_style_bg_opa(s, LV_OPA_COVER, 0);
  lv_obj_clear_flag(s, LV_OBJ_FLAG_SCROLLABLE);
  return s;
}

void mk_header(lv_obj_t* screen, const char* title, lv_event_cb_t back_cb) {
  mk_label(screen, title, 14, 5, 200, 24, C_TEXT);
  if (back_cb) {
    mk_button(screen, "返回", 246, 4, 60, 26, C_CARD, C_TEXT, back_cb, nullptr);
  }
  mk_divider(screen, 14, 34, 292);
}

// ---------------- 页面声明 ----------------
lv_obj_t* scr_apps = nullptr;
lv_obj_t* scr_wall = nullptr;
lv_obj_t* scr_settings = nullptr;
lv_obj_t* scr_about = nullptr;
lv_obj_t* scr_hwmon = nullptr;

void show_weather();
void show_apps();
void show_settings();
void show_about();
void show_hwmon();
void show_wall();
void refresh_wall();
void build_wall_screen();
const char* wallLabel();
void on_settings_touch(lv_event_t*);
void settings_rebuild();
void settings_reset_scroll();

void refresh_hwmon();

// ---------------- 控制中心 ----------------
lv_obj_t* cc_root = nullptr;
lv_obj_t* cc_panel = nullptr;
lv_obj_t* cc_clock = nullptr;
lv_obj_t* cc_wifi_txt = nullptr;
lv_obj_t* cc_ble_txt = nullptr;
lv_obj_t* cc_wifi_btn = nullptr;
lv_obj_t* cc_ble_btn = nullptr;
lv_obj_t* cc_bri_val = nullptr;
lv_obj_t* cc_vol_val = nullptr;
bool cc_open = false;

void cc_refresh();

void on_cc_wifi(lv_event_t*) {
  settings::setWifiEnabled(!settings::get().wifiEnabled);
  cc_refresh();
}
void on_cc_ble(lv_event_t*) {
  settings::setBleEnabled(!settings::get().bleEnabled);
  cc_refresh();
}
void on_cc_bri(lv_event_t* e) {
  lv_obj_t* s = lv_event_get_target(e);
  settings::setBrightness((uint8_t)lv_slider_get_value(s));
  cc_refresh();
}
void on_cc_vol(lv_event_t* e) {
  lv_obj_t* s = lv_event_get_target(e);
  settings::setVolume((uint8_t)lv_slider_get_value(s));
  cc_refresh();
}
void on_cc_dismiss(lv_event_t* e) {
  if (lv_event_get_target(e) != cc_root) return;  // 点面板内部不关闭
  if (cc_root) lv_obj_add_flag(cc_root, LV_OBJ_FLAG_HIDDEN);
  cc_open = false;
}
void on_cc_to_weather(lv_event_t*) {
  cc_open = false;
  if (cc_root) lv_obj_add_flag(cc_root, LV_OBJ_FLAG_HIDDEN);
  show_weather();
}
void on_cc_to_apps(lv_event_t*) {
  cc_open = false;
  if (cc_root) lv_obj_add_flag(cc_root, LV_OBJ_FLAG_HIDDEN);
  show_apps();
}
void on_cc_to_settings(lv_event_t*) {
  cc_open = false;
  if (cc_root) lv_obj_add_flag(cc_root, LV_OBJ_FLAG_HIDDEN);
  show_settings();
}

void cc_build() {
  cc_root = obj_new(lv_layer_top());
  lv_obj_set_pos(cc_root, 0, 0);
  lv_obj_set_size(cc_root, 320, 240);
  lv_obj_set_style_bg_color(cc_root, col(0x000000), 0);
  lv_obj_set_style_bg_opa(cc_root, LV_OPA_60, 0);
  lv_obj_add_flag(cc_root, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(cc_root, on_cc_dismiss, LV_EVENT_CLICKED, nullptr);
  lv_obj_add_flag(cc_root, LV_OBJ_FLAG_HIDDEN);

  cc_panel = mk_card(cc_root, 0, 0, 320, 214, C_CARD, 16);
  lv_obj_add_flag(cc_panel, LV_OBJ_FLAG_CLICKABLE);

  cc_clock = mk_label(cc_panel, "--:--", 16, 8, 288, 24, C_DIM,
                      LV_TEXT_ALIGN_RIGHT);

  cc_wifi_btn = mk_button(cc_panel, "WiFi", 16, 36, 140, 30, C_CARD, C_TEXT,
                          on_cc_wifi, nullptr);
  cc_wifi_txt = mk_label(cc_wifi_btn, "开", 100, 5, 32, 20, C_ACCENT,
                         LV_TEXT_ALIGN_RIGHT);
  cc_ble_btn = mk_button(cc_panel, "蓝牙", 164, 36, 140, 30, C_CARD, C_TEXT,
                         on_cc_ble, nullptr);
  cc_ble_txt = mk_label(cc_ble_btn, "开", 100, 5, 32, 20, C_ACCENT,
                        LV_TEXT_ALIGN_RIGHT);

  mk_label(cc_panel, "亮度", 16, 76, 48, 22, C_DIM);
  mk_slider(cc_panel, 68, 82, 180, settings::get().brightness, on_cc_bri,
            nullptr);
  cc_bri_val = mk_label(cc_panel, "--", 252, 76, 56, 22, C_TEXT,
                        LV_TEXT_ALIGN_RIGHT);

  mk_label(cc_panel, "音量", 16, 102, 48, 22, C_DIM);
  mk_slider(cc_panel, 68, 108, 180, settings::get().volume, on_cc_vol, nullptr);
  cc_vol_val = mk_label(cc_panel, "--", 252, 102, 56, 22, C_TEXT,
                        LV_TEXT_ALIGN_RIGHT);

  // 音乐控制：先占位（S3 只有 BLE，做不了 A2DP；后续用 BLE HID 媒体键）
  mk_label(cc_panel, "音乐", 16, 128, 48, 22, C_DIM);
  mk_button(cc_panel, "|<", 68, 124, 52, 28, C_BG, C_DIM, nullptr, nullptr);
  mk_button(cc_panel, ">", 126, 124, 52, 28, C_BG, C_DIM, nullptr, nullptr);
  mk_button(cc_panel, ">|", 184, 124, 52, 28, C_BG, C_DIM, nullptr, nullptr);

  mk_button(cc_panel, "天气", 16, 158, 92, 28, C_BG, C_TEXT, on_cc_to_weather,
            nullptr);
  mk_button(cc_panel, "应用", 114, 158, 92, 28, C_BG, C_TEXT, on_cc_to_apps,
            nullptr);
  mk_button(cc_panel, "设置", 212, 158, 92, 28, C_BG, C_TEXT, on_cc_to_settings,
            nullptr);
}

void cc_refresh() {
  const SystemSettings& s = settings::get();

  struct tm ti;
  if (getLocalTime(&ti, 0)) {
    char buf[16];
    snprintf(buf, sizeof(buf), "%02d:%02d", ti.tm_hour, ti.tm_min);
    set_label(cc_clock, buf);
  }

  set_label(cc_wifi_txt, s.wifiEnabled ? "开" : "关");
  lv_obj_set_style_bg_color(cc_wifi_btn,
                            col(s.wifiEnabled ? C_ACCENT_DARK : C_BG), 0);
  set_label(cc_ble_txt, s.bleEnabled ? "开" : "关");
  lv_obj_set_style_bg_color(cc_ble_btn,
                            col(s.bleEnabled ? C_ACCENT_DARK : C_BG), 0);

  char buf[16];
  snprintf(buf, sizeof(buf), "%u%%", (unsigned)s.brightness);
  set_label(cc_bri_val, buf);
  snprintf(buf, sizeof(buf), "%u%%", (unsigned)s.volume);
  set_label(cc_vol_val, buf);
}

void cc_open_panel() {
  if (!cc_root || cc_open) return;
  cc_open = true;
  cc_refresh();
  lv_obj_clear_flag(cc_root, LV_OBJ_FLAG_HIDDEN);
  lv_obj_move_foreground(cc_root);
  lv_obj_set_y(cc_panel, -214);
  lv_anim_t a;
  lv_anim_init(&a);
  lv_anim_set_var(&a, cc_panel);
  lv_anim_set_values(&a, -214, 0);
  lv_anim_set_time(&a, 180);
  lv_anim_set_exec_cb(&a, (lv_anim_exec_xcb_t)lv_obj_set_y);
  lv_anim_start(&a);
}

void cc_close_panel() {
  if (!cc_open) return;
  cc_open = false;
  if (cc_root) lv_obj_add_flag(cc_root, LV_OBJ_FLAG_HIDDEN);
}

// ---------------- 导航 ----------------
void on_back_to_apps(lv_event_t*) { show_apps(); }

// 导航状态：防止连点 / 点击伴随的滑动把刚打开的页面又弹回去
uint32_t g_ignore_swipe_until = 0;
uint32_t g_last_nav_ms = 0;
lv_obj_t* app_tile_icons[SHELL_APP_COUNT] = {};

void nav_finish() {
  g_last_nav_ms = millis();
  g_ignore_swipe_until = millis() + 350;
  (void)touch.consumeSwipe();  // 丢掉这次点击里顺带的滑动
}

void show_weather() {
  g_view = VIEW_WEATHER;
  ui_show_main();
  nav_finish();
}

void show_apps() {
  g_view = VIEW_APPS;
  if (scr_apps) lv_scr_load(scr_apps);
  nav_finish();
}

void show_settings() {
  g_view = VIEW_SETTINGS;
  settings_rebuild();
  if (scr_settings) {
    settings_reset_scroll();
    lv_scr_load(scr_settings);
  }
  nav_finish();
}

void show_about() {
  g_view = VIEW_ABOUT;
  if (scr_about) lv_scr_load(scr_about);
  nav_finish();
}

void show_hwmon() {
  g_view = VIEW_HWMON;
  refresh_hwmon();
  if (scr_hwmon) lv_scr_load(scr_hwmon);
  nav_finish();
}

void show_wall() {
  g_view = VIEW_WALL;
  refresh_wall();
  if (scr_wall) lv_scr_load(scr_wall);
  nav_finish();
}

// ---------------- 应用中心 ----------------
// 图标用 LVGL 矢量绘制，避免依赖位图资源。
void icon_rect(lv_draw_ctx_t* ctx, int ox, int oy, float x, float y, float w,
               float h, float r, uint32_t color) {
  lv_draw_rect_dsc_t dsc;
  lv_draw_rect_dsc_init(&dsc);
  dsc.bg_color = col(color);
  dsc.bg_opa = LV_OPA_COVER;
  dsc.radius = (lv_coord_t)(r + 0.5f);
  dsc.border_width = 0;
  lv_area_t a;
  a.x1 = ox + (lv_coord_t)(x + 0.5f);
  a.y1 = oy + (lv_coord_t)(y + 0.5f);
  a.x2 = ox + (lv_coord_t)(x + w + 0.5f) - 1;
  a.y2 = oy + (lv_coord_t)(y + h + 0.5f) - 1;
  lv_draw_rect(ctx, &dsc, &a);
}

void icon_circle(lv_draw_ctx_t* ctx, int ox, int oy, float cx, float cy,
                 float r, uint32_t color) {
  icon_rect(ctx, ox, oy, cx - r, cy - r, r * 2.0f, r * 2.0f, r, color);
}

void icon_line(lv_draw_ctx_t* ctx, int ox, int oy, float x1, float y1, float x2,
               float y2, float w, uint32_t color) {
  lv_draw_line_dsc_t dsc;
  lv_draw_line_dsc_init(&dsc);
  dsc.color = col(color);
  dsc.width = (lv_coord_t)(w + 0.5f);
  if (dsc.width < 1) dsc.width = 1;
  dsc.round_start = 1;
  dsc.round_end = 1;
  lv_point_t p1;
  p1.x = ox + (lv_coord_t)(x1 + 0.5f);
  p1.y = oy + (lv_coord_t)(y1 + 0.5f);
  lv_point_t p2;
  p2.x = ox + (lv_coord_t)(x2 + 0.5f);
  p2.y = oy + (lv_coord_t)(y2 + 0.5f);
  lv_draw_line(ctx, &dsc, &p1, &p2);
}

void icon_ring(lv_draw_ctx_t* ctx, int ox, int oy, float cx, float cy, float r,
               float width, uint32_t color) {
  lv_draw_rect_dsc_t dsc;
  lv_draw_rect_dsc_init(&dsc);
  dsc.bg_opa = LV_OPA_TRANSP;
  dsc.border_color = col(color);
  dsc.border_width = (lv_coord_t)(width + 0.5f);
  dsc.radius = LV_RADIUS_CIRCLE;
  lv_area_t a;
  a.x1 = ox + (lv_coord_t)(cx - r + 0.5f);
  a.y1 = oy + (lv_coord_t)(cy - r + 0.5f);
  a.x2 = ox + (lv_coord_t)(cx + r + 0.5f);
  a.y2 = oy + (lv_coord_t)(cy + r + 0.5f);
  lv_draw_rect(ctx, &dsc, &a);
}

void app_icon_draw_cb(lv_event_t* e) {
  lv_obj_t* obj = lv_event_get_target(e);
  lv_draw_ctx_t* ctx = lv_event_get_draw_ctx(e);
  if (!obj || !ctx) return;

  lv_area_t coords;
  lv_obj_get_coords(obj, &coords);
  const int ox = coords.x1;
  const int oy = coords.y1;
  const int size = lv_area_get_width(&coords);
  if (size <= 0) return;
  const float s = (float)size / 48.0f;  // 以 48x48 为设计基准

  const int app = (int)(intptr_t)lv_obj_get_user_data(obj);

  switch (app) {
    case SHELL_APP_WEATHER: {
      // 太阳 + 云
      icon_circle(ctx, ox, oy, 31 * s, 16 * s, 7 * s, 0xFFD166);
      icon_circle(ctx, ox, oy, 15 * s, 29 * s, 6.5f * s, 0xDCEBFF);
      icon_circle(ctx, ox, oy, 24 * s, 25 * s, 8.5f * s, 0xDCEBFF);
      icon_circle(ctx, ox, oy, 33 * s, 30 * s, 6.0f * s, 0xDCEBFF);
      icon_rect(ctx, ox, oy, 13 * s, 28 * s, 22 * s, 9 * s, 5 * s, 0xDCEBFF);
      break;
    }
    case SHELL_APP_SETTINGS: {
      // 三条滑块
      const uint32_t c = 0x4ADE80;
      icon_line(ctx, ox, oy, 9 * s, 14 * s, 39 * s, 14 * s, 1.8f * s, 0x1B2A38);
      icon_line(ctx, ox, oy, 9 * s, 14 * s, 20 * s, 14 * s, 2.2f * s, c);
      icon_circle(ctx, ox, oy, 20 * s, 14 * s, 3.2f * s, c);
      icon_line(ctx, ox, oy, 9 * s, 24 * s, 39 * s, 24 * s, 1.8f * s, 0x1B2A38);
      icon_line(ctx, ox, oy, 9 * s, 24 * s, 31 * s, 24 * s, 2.2f * s, c);
      icon_circle(ctx, ox, oy, 31 * s, 24 * s, 3.2f * s, c);
      icon_line(ctx, ox, oy, 9 * s, 34 * s, 39 * s, 34 * s, 1.8f * s, 0x1B2A38);
      icon_line(ctx, ox, oy, 9 * s, 34 * s, 15 * s, 34 * s, 2.2f * s, c);
      icon_circle(ctx, ox, oy, 15 * s, 34 * s, 3.2f * s, c);
      break;
    }
    case SHELL_APP_HWMON: {
      // 柱状图
      const uint32_t c = 0xFBBF24;
      icon_rect(ctx, ox, oy, 10 * s, 25 * s, 7 * s, 13 * s, 2.5f * s, c);
      icon_rect(ctx, ox, oy, 20 * s, 15 * s, 7 * s, 23 * s, 2.5f * s, c);
      icon_rect(ctx, ox, oy, 30 * s, 21 * s, 7 * s, 17 * s, 2.5f * s, c);
      icon_line(ctx, ox, oy, 8 * s, 40 * s, 40 * s, 40 * s, 1.6f * s, 0x1B2A38);
      break;
    }
    default: {
      // 圆圈 + i
      const uint32_t c = 0x8FA3B5;
      icon_ring(ctx, ox, oy, 24 * s, 24 * s, 14 * s, 2.6f * s, c);
      icon_circle(ctx, ox, oy, 24 * s, 17 * s, 2.2f * s, c);
      icon_rect(ctx, ox, oy, 22.7f * s, 22 * s, 2.6f * s, 11 * s, 1.3f * s, c);
      break;
    }
  }
}

void on_app_tile(lv_event_t* e) {
  // 防连点：一次导航之后 400ms 内忽略重复点击
  if (millis() - g_last_nav_ms < 400) return;
  const int app = (int)(intptr_t)lv_event_get_user_data(e);
  switch (app) {
    case SHELL_APP_SETTINGS: show_settings(); break;
    case SHELL_APP_HWMON: show_hwmon(); break;
    case SHELL_APP_ABOUT: show_about(); break;
    default: show_weather(); break;
  }
}

void mk_app_tile(lv_obj_t* screen, int app, int x, int y, const char* title) {
  lv_obj_t* tile = mk_card(screen, x, y, 148, 88, C_CARD, 18);
  lv_obj_add_flag(tile, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(tile, on_app_tile, LV_EVENT_CLICKED,
                      (void*)(intptr_t)app);

  lv_obj_t* icon = obj_new(tile);
  lv_obj_set_pos(icon, 50, 10);
  lv_obj_set_size(icon, 48, 48);
  lv_obj_set_style_bg_opa(icon, LV_OPA_TRANSP, 0);
  // 关键：图标只是装饰，绝不能吃掉卡片上的点击（否则点图标没反应）。
  lv_obj_clear_flag(icon, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_flag(icon, LV_OBJ_FLAG_EVENT_BUBBLE);
  lv_obj_set_user_data(icon, (void*)(intptr_t)app);
  lv_obj_add_event_cb(icon, app_icon_draw_cb, LV_EVENT_DRAW_MAIN, nullptr);

  lv_obj_t* label = mk_label(tile, title, 0, 62, 148, 22, C_TEXT,
                             LV_TEXT_ALIGN_CENTER);
  lv_obj_clear_flag(label, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_flag(label, LV_OBJ_FLAG_EVENT_BUBBLE);
  app_tile_icons[app] = icon;
}

void build_apps_screen() {
  scr_apps = mk_screen();
  wallpaper::attach(scr_apps);
  mk_label(scr_apps, "应用", 14, 5, 200, 24, C_TEXT);
  mk_button(scr_apps, "返回", 246, 4, 60, 26, C_CARD, C_TEXT, on_back_to_apps,
            nullptr);
  mk_divider(scr_apps, 14, 34, 292);

  mk_app_tile(scr_apps, SHELL_APP_WEATHER, 12, 42, "天气");
  mk_app_tile(scr_apps, SHELL_APP_SETTINGS, 160, 42, "设置");
  mk_app_tile(scr_apps, SHELL_APP_HWMON, 12, 136, "硬件监控");
  mk_app_tile(scr_apps, SHELL_APP_ABOUT, 160, 136, "关于");
}

// ---------------- 设置 ----------------
lv_obj_t* st_content = nullptr;
lv_obj_t* st_wifi_state = nullptr;
lv_obj_t* st_ble_btn = nullptr;
lv_obj_t* st_geo = nullptr;

struct ScanEntry {
  char ssid[33];
  int8_t rssi;
  bool enc;
};
ScanEntry scanResults[8];
int scanCount = 0;
bool scanning = false;
uint32_t scanStartedMs = 0;
uint8_t scanTries = 0;
uint32_t scanRetryAt = 0;
constexpr uint8_t kScanMaxTries = 4;
constexpr uint32_t kScanTimeoutMs = 15000;

void scan_kick();
void scan_finish(bool ok);

// 密码输入层
lv_obj_t* pw_root = nullptr;
lv_obj_t* pw_panel = nullptr;
lv_obj_t* pw_title = nullptr;
lv_obj_t* pw_ta = nullptr;
lv_obj_t* pw_kb = nullptr;
char pw_ssid[33];

void on_settings_scan(lv_event_t*);
void on_settings_ble(lv_event_t*);
void on_settings_bri(lv_event_t* e);
void on_settings_vol(lv_event_t* e);
void on_settings_relocate(lv_event_t*);
void on_settings_wall(lv_event_t*);
void on_ssid_click(lv_event_t* e);
void open_password_for(const char* ssid);
void on_pw_ready(lv_event_t* e);
void on_pw_cancel(lv_event_t* e);

void scan_kick() {
  scanTries++;
  const int16_t r = WiFi.scanNetworks(true, false);
  Serial0.printf("[wifi] scan try=%u mode=%d ret=%d status=%d\n",
                 (unsigned)scanTries, (int)WiFi.getMode(), (int)r,
                 (int)WiFi.status());
  if (r == WIFI_SCAN_FAILED) {
    if (scanTries >= kScanMaxTries) {
      scan_finish(false);
    } else {
      scanRetryAt = millis() + 700;  // 驱动还在连接态，稍后重试
    }
  }
}

void scan_finish(bool ok) {
  scanning = false;
  weatherHoldWifi(false);
  if (!ok) {
    scanCount = 0;
    Serial0.println("[wifi] scan give up");
  }
  if (st_wifi_state) {
    lv_label_set_text(st_wifi_state, ok ? "选择网络" : "扫描失败，请重试");
  }
  settings_rebuild();
}

void on_settings_scan(lv_event_t*) {
  if (scanning) return;

  // 扫描需要 WiFi：如果之前被关掉，这里自动打开
  if (!settings::get().wifiEnabled) {
    settings::setWifiEnabled(true);
    Serial0.println("[wifi] scan: enabled wifi automatically");
  }
  if (WiFi.getMode() == WIFI_OFF) WiFi.mode(WIFI_STA);

  // 暂停天气任务；驱动可能卡在异常状态（扫描会返回 ESP_ERR_WIFI_STATE），
  // 这里做一次硬复位：断开 -> 关射频 -> 重新 STA，实测可恢复扫描。
  weatherHoldWifi(true);
  WiFi.disconnect(true);
  delay(150);
  WiFi.mode(WIFI_OFF);
  delay(300);
  WiFi.mode(WIFI_STA);
  delay(400);

  scanning = true;
  scanCount = 0;
  scanTries = 0;
  scanRetryAt = 0;
  scanStartedMs = millis();
  if (st_wifi_state) lv_label_set_text(st_wifi_state, "扫描中...");
  scan_kick();
}

void on_settings_ble(lv_event_t*) {
  const bool next = !settings::get().bleEnabled;
  settings::setBleEnabled(next);
  hwmon::setEnabled(next);
  settings_rebuild();
}

void on_settings_bri(lv_event_t* e) {
  lv_obj_t* s = lv_event_get_target(e);
  settings::setBrightness((uint8_t)lv_slider_get_value(s));
}

void on_settings_vol(lv_event_t* e) {
  lv_obj_t* s = lv_event_get_target(e);
  settings::setVolume((uint8_t)lv_slider_get_value(s));
}

void on_settings_relocate(lv_event_t*) {
  app_request_relocate();
  set_label(st_geo, "定位中...");
}

// 扫描结果回调（由 shell_loop 轮询后触发重建）
void collect_scan_results(int16_t count) {
  scanCount = 0;
  for (int16_t i = 0; i < count && scanCount < 8; ++i) {
    const String ssid = WiFi.SSID(i);
    if (ssid.length() == 0) continue;
    bool dup = false;
    for (int k = 0; k < scanCount; ++k) {
      if (strcmp(scanResults[k].ssid, ssid.c_str()) == 0) {
        dup = true;
        break;
      }
    }
    if (dup) continue;
    snprintf(scanResults[scanCount].ssid, sizeof(scanResults[scanCount].ssid),
             "%s", ssid.c_str());
    scanResults[scanCount].rssi = (int8_t)WiFi.RSSI(i);
    scanResults[scanCount].enc =
        WiFi.encryptionType(i) != WIFI_AUTH_OPEN;
    scanCount++;
  }
  WiFi.scanDelete();
}

void on_ssid_click(lv_event_t* e) {
  const int idx = (int)(intptr_t)lv_event_get_user_data(e);
  if (idx < 0 || idx >= scanCount) return;
  open_password_for(scanResults[idx].ssid);
}

// 自绘键盘：不用 lv_keyboard（依赖主题与符号字体，实测会崩），
// 直接用 btnmatrix + 自己的按键表，样式完全可控。
const char* kb_map_lower[] = {
    "q", "w", "e", "r", "t", "y", "u", "i", "o", "p", "\n",
    "a", "s", "d", "f", "g", "h", "j", "k", "l", "删", "\n",
    "大写", "z", "x", "c", "v", "b", "n", "m", "123", "\n",
    "取消", "空格", "连接", nullptr};

const char* kb_map_upper[] = {
    "Q", "W", "E", "R", "T", "Y", "U", "I", "O", "P", "\n",
    "A", "S", "D", "F", "G", "H", "J", "K", "L", "删", "\n",
    "abc", "Z", "X", "C", "V", "B", "N", "M", "123", "\n",
    "取消", "空格", "连接", nullptr};

const char* kb_map_sym[] = {
    "1", "2", "3", "4", "5", "6", "7", "8", "9", "0", "\n",
    "-", "_", "=", "+", "[", "]", "{", "}", "\\", "删", "\n",
    "abc", ".", "@", "#", "$", "%", "&", "*", "(", ")", "\n",
    "取消", "空格", "连接", nullptr};

void on_kb_key(lv_event_t* e) {
  lv_obj_t* bm = lv_event_get_target(e);
  const uint16_t id = lv_btnmatrix_get_selected_btn(bm);
  if (id == LV_BTNMATRIX_BTN_NONE) return;
  const char* txt = lv_btnmatrix_get_btn_text(bm, id);
  if (!txt || txt[0] == '\0') return;

  if (strcmp(txt, "删") == 0) {
    if (pw_ta) lv_textarea_del_char(pw_ta);
    return;
  }
  if (strcmp(txt, "取消") == 0) {
    on_pw_cancel(nullptr);
    return;
  }
  if (strcmp(txt, "连接") == 0) {
    on_pw_ready(nullptr);
    return;
  }
  if (strcmp(txt, "空格") == 0) {
    if (pw_ta) lv_textarea_add_text(pw_ta, " ");
    return;
  }
  if (strcmp(txt, "大写") == 0) {
    lv_btnmatrix_set_map(bm, kb_map_upper);
    return;
  }
  if (strcmp(txt, "abc") == 0) {
    lv_btnmatrix_set_map(bm, kb_map_lower);
    return;
  }
  if (strcmp(txt, "123") == 0) {
    lv_btnmatrix_set_map(bm, kb_map_sym);
    return;
  }
  if (pw_ta) lv_textarea_add_text(pw_ta, txt);
}

void build_password_keyboard(lv_obj_t* parent) {
  pw_kb = lv_btnmatrix_create(parent);
  lv_obj_set_pos(pw_kb, 4, 112);
  lv_obj_set_size(pw_kb, 312, 104);
  lv_btnmatrix_set_map(pw_kb, kb_map_lower);
  lv_btnmatrix_set_btn_ctrl_all(pw_kb, LV_BTNMATRIX_CTRL_CLICK_TRIG);

  lv_obj_set_style_bg_opa(pw_kb, LV_OPA_TRANSP, LV_PART_MAIN);
  lv_obj_set_style_border_width(pw_kb, 0, LV_PART_MAIN);
  lv_obj_set_style_pad_all(pw_kb, 0, LV_PART_MAIN);
  lv_obj_set_style_pad_row(pw_kb, 3, LV_PART_MAIN);
  lv_obj_set_style_pad_column(pw_kb, 3, LV_PART_MAIN);

  lv_obj_set_style_bg_color(pw_kb, col(0x1B2A38), LV_PART_ITEMS);
  lv_obj_set_style_bg_opa(pw_kb, LV_OPA_COVER, LV_PART_ITEMS);
  lv_obj_set_style_radius(pw_kb, 7, LV_PART_ITEMS);
  lv_obj_set_style_border_width(pw_kb, 0, LV_PART_ITEMS);
  lv_obj_set_style_text_color(pw_kb, col(C_TEXT), LV_PART_ITEMS);
  lv_obj_set_style_text_font(pw_kb, &ui_18, LV_PART_ITEMS);

  // 最后一行三键：取消 / 空格 / 连接，宽度 3:4:3
  lv_btnmatrix_set_btn_width(pw_kb, 30, 3);
  lv_btnmatrix_set_btn_width(pw_kb, 31, 4);
  lv_btnmatrix_set_btn_width(pw_kb, 32, 3);

  lv_obj_add_event_cb(pw_kb, on_kb_key, LV_EVENT_VALUE_CHANGED, nullptr);
}

void open_password_for(const char* ssid) {
  snprintf(pw_ssid, sizeof(pw_ssid), "%s", ssid ? ssid : "");

  if (!pw_root) {
    pw_root = obj_new(lv_layer_top());
    lv_obj_set_pos(pw_root, 0, 0);
    lv_obj_set_size(pw_root, 320, 240);
    lv_obj_set_style_bg_color(pw_root, col(0x000000), 0);
    lv_obj_set_style_bg_opa(pw_root, LV_OPA_60, 0);
    lv_obj_add_flag(pw_root, LV_OBJ_FLAG_CLICKABLE);

    pw_panel = mk_card(pw_root, 0, 24, 320, 216, C_CARD, 16);
    lv_obj_add_flag(pw_panel, LV_OBJ_FLAG_CLICKABLE);

    pw_title = mk_label(pw_panel, "连接 WiFi", 14, 8, 292, 22, C_TEXT);

    pw_ta = lv_textarea_create(pw_panel);
    lv_obj_set_pos(pw_ta, 14, 32);
    lv_obj_set_size(pw_ta, 292, 34);
    lv_textarea_set_one_line(pw_ta, true);
    lv_textarea_set_password_mode(pw_ta, true);
    lv_textarea_set_max_length(pw_ta, 64);
    lv_textarea_set_placeholder_text(pw_ta, "WiFi 密码");
    lv_obj_set_style_text_font(pw_ta, &ui_18, 0);
    lv_obj_set_style_bg_color(pw_ta, col(C_BG), 0);
    lv_obj_set_style_text_color(pw_ta, col(C_TEXT), 0);
    lv_obj_set_style_border_color(pw_ta, col(C_BORDER), 0);
    lv_obj_set_style_border_width(pw_ta, 1, 0);
    lv_obj_set_style_radius(pw_ta, 8, 0);

    mk_button(pw_panel, "连接", 14, 74, 140, 30, C_ACCENT_DARK, C_TEXT,
              on_pw_ready, nullptr);
    mk_button(pw_panel, "取消", 166, 74, 140, 30, C_BG, C_DIM, on_pw_cancel,
              nullptr);

    // 键盘：自绘按键矩阵（见 build_password_keyboard）
    build_password_keyboard(pw_panel);

    lv_obj_add_flag(pw_root, LV_OBJ_FLAG_HIDDEN);
  }

  char buf[64];
  snprintf(buf, sizeof(buf), "连接 %s", pw_ssid);
  set_label(pw_title, buf);
  lv_textarea_set_text(pw_ta, "");
  lv_obj_clear_flag(pw_root, LV_OBJ_FLAG_HIDDEN);
  lv_obj_move_foreground(pw_root);
}

void on_pw_ready(lv_event_t*) {
  const char* pass = pw_ta ? lv_textarea_get_text(pw_ta) : "";
  settings::setWifi(pw_ssid, pass);
  if (pw_root) lv_obj_add_flag(pw_root, LV_OBJ_FLAG_HIDDEN);
  settings_rebuild();
  if (st_wifi_state) lv_label_set_text(st_wifi_state, "正在连接...");
}

void on_pw_cancel(lv_event_t*) {
  if (pw_root) lv_obj_add_flag(pw_root, LV_OBJ_FLAG_HIDDEN);
}

void settings_rebuild() {
  if (!st_content) return;
  lv_obj_clean(st_content);

  const SystemSettings& s = settings::get();
  int y = 0;

  // WiFi 状态
  char buf[64];
  if (!s.hasWifiCreds) {
    snprintf(buf, sizeof(buf), "未配置");
  } else if (WiFi.status() == WL_CONNECTED) {
    snprintf(buf, sizeof(buf), "%s 已连接", s.wifiSsid);
  } else {
    snprintf(buf, sizeof(buf), "%s 未连接", s.wifiSsid);
  }
  mk_label(st_content, "WiFi", 2, y + 2, 48, 22, C_DIM);
  st_wifi_state = mk_label(st_content, buf, 54, y + 2, 160, 22,
                           WiFi.status() == WL_CONNECTED ? C_GREEN : C_AMBER);
  mk_button(st_content, scanning ? "扫描中" : "扫描", 222, y, 66, 26,
            scanning ? C_BORDER : C_ACCENT_DARK, C_TEXT, on_settings_scan,
            nullptr);
  y += 28;

  // 扫描结果列表
  if (scanCount > 0) {
    for (int i = 0; i < scanCount; ++i) {
      lv_obj_t* row = mk_card(st_content, 2, y, 286, 26, C_BG, 6);
      lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
      lv_obj_add_event_cb(row, on_ssid_click, LV_EVENT_CLICKED,
                          (void*)(intptr_t)i);
      mk_label(row, scanResults[i].ssid, 8, 3, 180, 20, C_TEXT);
      snprintf(buf, sizeof(buf), "%s %d", scanResults[i].enc ? "加密" : "开放",
               (int)scanResults[i].rssi);
      mk_label(row, buf, 190, 3, 90, 20, C_FAINT, LV_TEXT_ALIGN_RIGHT);
      y += 28;
    }
    y += 4;
  }

  mk_divider(st_content, 0, y, 288);
  y += 4;

  // IP 定位
  mk_label(st_content, "定位", 2, y + 3, 48, 22, C_DIM);
  st_geo = mk_label(st_content, s.geoCity[0] ? s.geoCity : "未定位", 54, y + 3,
                    136, 22, C_TEXT);
  mk_button(st_content, "重新定位", 196, y, 92, 26, C_BG, C_TEXT,
            on_settings_relocate, nullptr);
  y += 26;

  // 蓝牙
  mk_label(st_content, "蓝牙", 2, y + 3, 48, 22, C_DIM);
  mk_label(st_content, s.bleEnabled ? "开启（BLE）" : "关闭", 54, y + 3, 150,
           22, s.bleEnabled ? C_GREEN : C_DIM);
  st_ble_btn = mk_button(st_content, s.bleEnabled ? "关闭" : "打开", 222, y,
                         66, 26, C_BG, C_TEXT, on_settings_ble, nullptr);
  y += 26;

  // 亮度
  mk_label(st_content, "亮度", 2, y + 3, 48, 22, C_DIM);
  mk_slider(st_content, 54, y + 8, 160, s.brightness, on_settings_bri, nullptr);
  snprintf(buf, sizeof(buf), "%u%%", (unsigned)s.brightness);
  mk_label(st_content, buf, 222, y + 3, 66, 22, C_TEXT, LV_TEXT_ALIGN_RIGHT);
  y += 26;

  // 音量
  mk_label(st_content, "音量", 2, y + 3, 48, 22, C_DIM);
  mk_slider(st_content, 54, y + 8, 160, s.volume, on_settings_vol, nullptr);
  snprintf(buf, sizeof(buf), "%u%%", (unsigned)s.volume);
  mk_label(st_content, buf, 222, y + 3, 66, 22, C_TEXT, LV_TEXT_ALIGN_RIGHT);
  y += 26;

  // 壁纸
  mk_label(st_content, "壁纸", 2, y + 3, 48, 22, C_DIM);
  mk_label(st_content, wallLabel(), 54, y + 3, 150, 22, C_TEXT);
  mk_button(st_content, "选择", 222, y, 66, 26, C_BG, C_TEXT, on_settings_wall,
            nullptr);
  y += 26;

  // 触摸校准
  mk_label(st_content, "触摸校准", 2, y + 3, 72, 22, C_DIM);
  mk_label(st_content, "点击后依次点四个十字", 78, y + 3, 140, 22, C_DIM);
  mk_button(st_content, "开始", 222, y, 66, 26, C_BG, C_TEXT,
            on_settings_touch, nullptr);
  y += 26;

  Serial0.printf("[set] content height=%d (container 194)\n", y);
}

void build_settings_screen() {
  scr_settings = mk_screen();
  mk_header(scr_settings, "设置", on_back_to_apps);

  st_content = lv_obj_create(scr_settings);
  lv_obj_set_pos(st_content, 12, 40);
  lv_obj_set_size(st_content, 296, 194);
  lv_obj_set_style_bg_opa(st_content, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(st_content, 0, 0);
  lv_obj_set_style_pad_all(st_content, 0, 0);
  lv_obj_set_scroll_dir(st_content, LV_DIR_VER);
  lv_obj_set_scrollbar_mode(st_content, LV_SCROLLBAR_MODE_AUTO);
  lv_obj_set_style_width(st_content, 3, LV_PART_SCROLLBAR);
}

void settings_reset_scroll() {
  if (st_content) lv_obj_scroll_to_y(st_content, 0, LV_ANIM_OFF);
}

// ---------------- 壁纸 ----------------
lv_obj_t* wl_content = nullptr;
lv_obj_t* wl_status = nullptr;

void on_wall_preset(lv_event_t* e) {
  const int index = (int)(intptr_t)lv_event_get_user_data(e);
  wallpaper::applyPreset(index);
  refresh_wall();
}

void on_wall_anim(lv_event_t* e) {
  const int index = (int)(intptr_t)lv_event_get_user_data(e);
  wallpaper::applyAnimPreset(index);
  refresh_wall();
}

void on_settings_wall(lv_event_t*) { show_wall(); }

void on_settings_touch(lv_event_t*) {
  g_view = VIEW_WEATHER;  // 校准结束后主界面会接管
  app_begin_touch_calibration();
}

const char* wallLabel() {
  const int k = wallpaper::current();
  if (k >= 10 && k <= 13) return wallpaper::animName(k - 10);
  if (k == 14) return "电脑动画";
  if (k >= wallpaper::kPresetCount) return "电脑壁纸";
  return wallpaper::presetName(k);
}

void refresh_wall() {
  if (!wl_content) return;
  lv_obj_clean(wl_content);

  const int cur = wallpaper::current();
  char buf[64];

  for (int i = 0; i < wallpaper::kPresetCount; ++i) {
    const int y = i * 30;
    lv_obj_t* row = mk_card(wl_content, 0, y, 296, 28, C_BG, 8);
    lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(row, on_wall_preset, LV_EVENT_CLICKED,
                        (void*)(intptr_t)i);

    // 三段色块近似预览渐变
    for (int band = 0; band < 3; ++band) {
      lv_obj_t* seg = obj_new(row);
      lv_obj_set_pos(seg, 6, 5 + band * 6);
      lv_obj_set_size(seg, 40, 6);
      lv_obj_set_style_bg_color(seg,
                                col(wallpaper::presetColor(i, band)), 0);
      lv_obj_set_style_bg_opa(seg, LV_OPA_COVER, 0);
      lv_obj_clear_flag(seg, LV_OBJ_FLAG_CLICKABLE);
      lv_obj_add_flag(seg, LV_OBJ_FLAG_EVENT_BUBBLE);
    }

    mk_label(row, wallpaper::presetName(i), 56, 3, 120, 22, C_TEXT);
    if (cur == i) {
      mk_label(row, "当前", 226, 3, 60, 22, C_ACCENT, LV_TEXT_ALIGN_RIGHT);
    }
  }

  // 动态壁纸（程序化生成，零存储）
  const int animBase = wallpaper::kPresetCount * 30;
  for (int i = 0; i < wallpaper::kAnimCount; ++i) {
    const int y = animBase + i * 30;
    lv_obj_t* row = mk_card(wl_content, 0, y, 296, 28, C_BG, 8);
    lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(row, on_wall_anim, LV_EVENT_CLICKED,
                        (void*)(intptr_t)i);

    lv_obj_t* badge = mk_card(row, 6, 5, 26, 18, C_ACCENT_DARK, 6);
    mk_label(badge, "动", 0, 0, 26, 18, C_TEXT, LV_TEXT_ALIGN_CENTER);

    mk_label(row, wallpaper::animName(i), 42, 3, 140, 22, C_TEXT);
    if (cur == 10 + i) {
      mk_label(row, "当前", 226, 3, 60, 22, C_ACCENT, LV_TEXT_ALIGN_RIGHT);
    }
  }

  // 电脑传输状态
  const int st = wallpaper::transferState();
  if (st == 1) {
    const uint32_t total = wallpaper::transferTotal();
    const uint32_t got = wallpaper::transferReceived();
    snprintf(buf, sizeof(buf), "接收中 %u%%",
             (unsigned)(total ? (got * 100 / total) : 0));
  } else if (st == 2) {
    snprintf(buf, sizeof(buf), "已接收");
  } else if (st == 3) {
    snprintf(buf, sizeof(buf), "传输出错");
  } else if (wallpaper::hasAnimation()) {
    snprintf(buf, sizeof(buf), "动画播放中");
  } else if (wallpaper::hasCustom()) {
    snprintf(buf, sizeof(buf), "已存电脑壁纸");
  } else {
    snprintf(buf, sizeof(buf), "等待");
  }
  const int statusY = animBase + wallpaper::kAnimCount * 30 + 6;
  mk_label(wl_content, "电脑传输", 0, statusY, 120, 22, C_DIM);
  wl_status = mk_label(wl_content, buf, 120, statusY, 176, 22, C_TEXT,
                       LV_TEXT_ALIGN_RIGHT);
}

void build_wall_screen() {
  scr_wall = mk_screen();
  mk_header(scr_wall, "壁纸", on_back_to_apps);

  wl_content = lv_obj_create(scr_wall);
  lv_obj_set_pos(wl_content, 12, 40);
  lv_obj_set_size(wl_content, 296, 194);
  lv_obj_set_style_bg_opa(wl_content, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(wl_content, 0, 0);
  lv_obj_set_style_pad_all(wl_content, 0, 0);
  lv_obj_set_scroll_dir(wl_content, LV_DIR_VER);
  lv_obj_set_scrollbar_mode(wl_content, LV_SCROLLBAR_MODE_AUTO);
}

// ---------------- 关于 ----------------
lv_obj_t* about_wifi = nullptr;
lv_obj_t* about_mem = nullptr;

void refresh_about() {
  char buf[96];
  if (WiFi.status() == WL_CONNECTED) {
    snprintf(buf, sizeof(buf), "%s  %ddBm", WiFi.localIP().toString().c_str(),
             (int)WiFi.RSSI());
  } else {
    snprintf(buf, sizeof(buf), "未连接");
  }
  set_label(about_wifi, buf);

  snprintf(buf, sizeof(buf), "堆 %uKB   PSRAM %uKB",
           (unsigned)(ESP.getFreeHeap() / 1024),
           (unsigned)(ESP.getFreePsram() / 1024));
  set_label(about_mem, buf);
}

void build_about_screen() {
  scr_about = mk_screen();
  mk_header(scr_about, "关于", on_back_to_apps);

  mk_label(scr_about, "AERIS 天气时钟", 16, 44, 288, 24, C_TEXT);
  mk_label(scr_about, "版本", 16, 78, 60, 22, C_FAINT);
  mk_label(scr_about, FW_VERSION, 84, 78, 220, 22, C_TEXT);
  mk_label(scr_about, "WiFi", 16, 102, 60, 22, C_FAINT);
  about_wifi = mk_label(scr_about, "--", 84, 102, 220, 22, C_TEXT);
  mk_label(scr_about, "内存", 16, 126, 60, 22, C_FAINT);
  about_mem = mk_label(scr_about, "--", 84, 126, 220, 22, C_TEXT);
  mk_label(scr_about, "数据：Open-Meteo", 16, 176, 288, 20, C_FAINT);
}

// ---------------- 硬件监控（占位） ----------------
lv_obj_t* hw_ble = nullptr;
lv_obj_t* hw_cpu = nullptr;
lv_obj_t* hw_gpu = nullptr;
lv_obj_t* hw_ram = nullptr;
lv_obj_t* hw_disk = nullptr;
lv_obj_t* hw_freq = nullptr;
lv_obj_t* hw_vram = nullptr;
lv_obj_t* hw_mem = nullptr;
lv_obj_t* hw_uptime = nullptr;
lv_obj_t* hw_procs = nullptr;
lv_obj_t* hw_temp = nullptr;
lv_obj_t* hw_power = nullptr;
lv_obj_t* hw_rn[9] = {};
lv_obj_t* hw_rv[9] = {};
lv_obj_t* hw_net = nullptr;

// 速率单位自适应：B/s → KB/s → MB/s → GB/s
static void fmt_rate(char* out, size_t n, float mbPerSec) {
  const double b = (double)mbPerSec * 1048576.0;
  if (b >= 1073741824.0) {
    snprintf(out, n, "%.2f GB/s", b / 1073741824.0);
  } else if (b >= 1048576.0) {
    snprintf(out, n, "%.2f MB/s", b / 1048576.0);
  } else if (b >= 1024.0) {
    snprintf(out, n, "%.1f KB/s", b / 1024.0);
  } else {
    snprintf(out, n, "%.0f B/s", b);
  }
}

// 将两段文本拼成一行（自动跳过空项）
static void join2(char* out, size_t n, const char* a, const char* b) {
  if (a[0] && b[0]) {
    snprintf(out, n, "%s  %s", a, b);
  } else {
    snprintf(out, n, "%s%s", a, b);
  }
}

void refresh_hwmon() {
  char buf[128];
  char p1[48];
  char p2[48];
  bool show[9];
  for (int i = 0; i < 9; ++i) show[i] = true;  // 无数据时先显示完整骨架

  if (!hwmon::enabled()) {
    set_label(hw_ble, "已关闭");
  } else {
    set_label(hw_ble, hwmon::connected() ? "已连接" : "等待数据");
  }

  hwmon::Sample s;
  const bool has = hwmon::snapshot(s);

  if (!has) {
    for (int i = 1; i < 9; ++i) {
      set_label(hw_rv[i], "--");
    }
    for (int i = 0; i < 9; ++i) show[i] = true;
  } else {
    // ---- CPU：占用 / 频率 一行；温度 / 功耗 一行 ----
    p1[0] = 0;
    p2[0] = 0;
    if (!isnan(s.cpu)) {
      snprintf(p1, sizeof(p1), "占用 %.0f%%", (double)s.cpu);
    }
    if (!isnan(s.cpuMhz) && s.cpuMhz > 0.0f) {
      snprintf(p2, sizeof(p2), "频率 %.2fG", (double)(s.cpuMhz / 1000.0f));
    }
    if (p1[0] || p2[0]) {
      join2(buf, sizeof(buf), p1, p2);
      set_label(hw_cpu, buf);
      show[1] = true;
    }
    p1[0] = 0;
    p2[0] = 0;
    if (!isnan(s.cpuTemp)) {
      snprintf(p1, sizeof(p1), "温度 %.0fC", (double)s.cpuTemp);
    }
    if (!isnan(s.cpuPower) && s.cpuPower > 0.0f) {
      snprintf(p2, sizeof(p2), "功耗 %.0fW", (double)s.cpuPower);
    }
    if (p1[0] || p2[0]) {
      join2(buf, sizeof(buf), p1, p2);
      set_label(hw_freq, buf);  // 第二行复用 hw_freq 标签
      show[2] = true;
    }

    // ---- GPU：占用 / 温度 一行；显存 / 功耗 一行 ----
    p1[0] = 0;
    p2[0] = 0;
    if (!isnan(s.gpu)) {
      snprintf(p1, sizeof(p1), "占用 %.0f%%", (double)s.gpu);
    }
    if (!isnan(s.gpuTemp)) {
      snprintf(p2, sizeof(p2), "温度 %.0fC", (double)s.gpuTemp);
    }
    if (p1[0] || p2[0]) {
      join2(buf, sizeof(buf), p1, p2);
      set_label(hw_gpu, buf);
      show[3] = true;
    }
    p1[0] = 0;
    p2[0] = 0;
    if (!isnan(s.gpuMem) && !isnan(s.gpuTotal) && s.gpuTotal > 0.0f) {
      snprintf(p1, sizeof(p1), "显存 %.0f/%.0f", (double)s.gpuMem,
               (double)s.gpuTotal);
    }
    if (!isnan(s.gpuPower) && s.gpuPower > 0.0f) {
      snprintf(p2, sizeof(p2), "功耗 %.0fW", (double)s.gpuPower);
    }
    if (p1[0] || p2[0]) {
      join2(buf, sizeof(buf), p1, p2);
      set_label(hw_vram, buf);  // 第二行复用 hw_vram 标签
      show[4] = true;
    }

    // ---- 内存 ----
    if (!isnan(s.ram)) {
      if (!isnan(s.memUsedMb) && !isnan(s.memTotalMb) && s.memTotalMb > 0.0f) {
        snprintf(buf, sizeof(buf), "%.0f%%   %.1f/%.0f GB", (double)s.ram,
                 (double)(s.memUsedMb / 1024.0f),
                 (double)(s.memTotalMb / 1024.0f));
      } else {
        snprintf(buf, sizeof(buf), "%.0f%%", (double)s.ram);
      }
      set_label(hw_mem, buf);
      show[5] = true;
    }

    // ---- 磁盘 ----
    if (!isnan(s.diskRead) && !isnan(s.diskWrite)) {
      char rd[24], wr[24];
      fmt_rate(rd, sizeof(rd), s.diskRead);
      fmt_rate(wr, sizeof(wr), s.diskWrite);
      snprintf(buf, sizeof(buf), "读 %s  写 %s", rd, wr);
      set_label(hw_disk, buf);
      show[6] = true;
    }

    // ---- 网络 ----
    if (!isnan(s.netDown) && !isnan(s.netUp)) {
      char dn[24], up[24];
      fmt_rate(dn, sizeof(dn), s.netDown);
      fmt_rate(up, sizeof(up), s.netUp);
      snprintf(buf, sizeof(buf), "下 %s  上 %s", dn, up);
      set_label(hw_net, buf);
      show[7] = true;
    }

    // ---- 运行时间 / 进程 ----
    if (!isnan(s.uptimeSec) && s.uptimeSec >= 0.0f) {
      const uint32_t sec = (uint32_t)s.uptimeSec;
      const uint32_t d = sec / 86400;
      const uint32_t h = (sec % 86400) / 3600;
      const uint32_t m = (sec % 3600) / 60;
      if (!isnan(s.procs) && s.procs > 0.0f) {
        if (d > 0) {
          snprintf(buf, sizeof(buf), "%u 天 %u 小时 · %.0f 进程", (unsigned)d,
                   (unsigned)h, (double)s.procs);
        } else {
          snprintf(buf, sizeof(buf), "%u 小时 %u 分 · %.0f 进程", (unsigned)h,
                   (unsigned)m, (double)s.procs);
        }
      } else if (d > 0) {
        snprintf(buf, sizeof(buf), "%u 天 %u 小时", (unsigned)d, (unsigned)h);
      } else {
        snprintf(buf, sizeof(buf), "%u 小时 %u 分", (unsigned)h, (unsigned)m);
      }
      set_label(hw_uptime, buf);
      show[8] = true;
    }
  }

  // 组名兜底：第二行可见而第一行隐藏时，把组名挪到第二行
  if (!show[1] && show[2]) {
    set_label(hw_rn[2], "CPU");
  } else {
    set_label(hw_rn[2], "");
  }
  if (!show[3] && show[4]) {
    set_label(hw_rn[4], "GPU");
  } else {
    set_label(hw_rn[4], "");
  }

  // 动态布局
  int y = 36;
  for (int i = 0; i < 9; ++i) {
    lv_obj_t* n = hw_rn[i];
    lv_obj_t* v = hw_rv[i];
    if (!n || !v) continue;
    if (!show[i]) {
      lv_obj_add_flag(n, LV_OBJ_FLAG_HIDDEN);
      lv_obj_add_flag(v, LV_OBJ_FLAG_HIDDEN);
      continue;
    }
    lv_obj_clear_flag(n, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(v, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_pos(n, 14, y);
    lv_obj_set_pos(v, 68, y);
    y += 18;
  }
}

void build_hwmon_screen() {
  scr_hwmon = mk_screen();
  wallpaper::attach(scr_hwmon);  // 和主界面一样铺壁纸
  // 再压一层暗色蒙版：壁纸偏亮时保证文字可读
  lv_obj_t* hw_veil = obj_new(scr_hwmon);
  lv_obj_set_pos(hw_veil, 0, 0);
  lv_obj_set_size(hw_veil, 320, 240);
  lv_obj_set_style_bg_color(hw_veil, col(0x000000), 0);
  lv_obj_set_style_bg_opa(hw_veil, LV_OPA_50, 0);
  lv_obj_clear_flag(hw_veil, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(hw_veil, LV_OBJ_FLAG_EVENT_BUBBLE);
  mk_header(scr_hwmon, "硬件监控", on_back_to_apps);

  // 9 行：状态 / CPU×2 / GPU×2 / 内存 / 磁盘 / 网络 / 运行
  static const char* kNames[9] = {"状态", "CPU", "", "GPU", "",
                                  "内存", "磁盘", "网络", "运行"};
  lv_obj_t** kTargets[9] = {&hw_ble,  &hw_cpu, &hw_freq, &hw_gpu, &hw_vram,
                            &hw_mem,  &hw_disk, &hw_net, &hw_uptime};
  for (int i = 0; i < 9; ++i) {
    const int y = 36 + i * 18;
    hw_rn[i] = mk_label(scr_hwmon, kNames[i], 14, y, 62, 18, C_FAINT);
    hw_rv[i] = mk_label(scr_hwmon, "--", 68, y, 246, 18, C_TEXT);
    *kTargets[i] = hw_rv[i];
  }
}

}  // namespace

// ---------------- 对外接口 ----------------

// ---------------- 常驻时间（非主界面时显示在顶部标题右侧） ----------------
lv_obj_t* top_clock_box = nullptr;
lv_obj_t* top_clock_lbl = nullptr;
bool top_clock_shown = false;
int top_clock_min = -1;

void build_top_clock() {
  top_clock_box = obj_new(lv_layer_top());
  lv_obj_set_pos(top_clock_box, 128, 4);
  lv_obj_set_size(top_clock_box, 64, 24);
  lv_obj_set_style_bg_color(top_clock_box, col(0x000000), 0);
  lv_obj_set_style_bg_opa(top_clock_box, LV_OPA_50, 0);
  lv_obj_set_style_radius(top_clock_box, 10, 0);
  lv_obj_clear_flag(top_clock_box, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(top_clock_box, LV_OBJ_FLAG_EVENT_BUBBLE);
  top_clock_lbl = mk_label(top_clock_box, "--:--", 0, 2, 64, 20, C_TEXT,
                           LV_TEXT_ALIGN_CENTER);
  lv_obj_add_flag(top_clock_box, LV_OBJ_FLAG_HIDDEN);
}

void refresh_top_clock() {
  if (!top_clock_box) return;
  // 主界面（天气第 0 页）已有大时钟，不需要；控制中心有自己的时钟
  const bool show = !cc_open && (g_view != VIEW_WEATHER || ui_current_page() != 0);
  if (show != top_clock_shown) {
    top_clock_shown = show;
    if (show) {
      lv_obj_clear_flag(top_clock_box, LV_OBJ_FLAG_HIDDEN);
    } else {
      lv_obj_add_flag(top_clock_box, LV_OBJ_FLAG_HIDDEN);
    }
  }
  if (!show) return;
  time_t now = time(nullptr);
  struct tm tv;
  localtime_r(&now, &tv);
  if (tv.tm_min != top_clock_min) {
    top_clock_min = tv.tm_min;
    char buf[8];
    snprintf(buf, sizeof(buf), "%02d:%02d", tv.tm_hour, tv.tm_min);
    set_label(top_clock_lbl, buf);
  }
}

void shell_init() {
  cc_build();
  build_apps_screen();
  build_settings_screen();
  build_hwmon_screen();
  build_about_screen();
  build_wall_screen();
  build_top_clock();
  g_view = VIEW_WEATHER;
  Serial0.printf("[shell] ready; tile icons clickable=%d,%d,%d,%d\n",
                app_tile_icons[0] ? (lv_obj_has_flag(app_tile_icons[0], LV_OBJ_FLAG_CLICKABLE) ? 1 : 0) : -1,
                app_tile_icons[1] ? (lv_obj_has_flag(app_tile_icons[1], LV_OBJ_FLAG_CLICKABLE) ? 1 : 0) : -1,
                app_tile_icons[2] ? (lv_obj_has_flag(app_tile_icons[2], LV_OBJ_FLAG_CLICKABLE) ? 1 : 0) : -1,
                app_tile_icons[3] ? (lv_obj_has_flag(app_tile_icons[3], LV_OBJ_FLAG_CLICKABLE) ? 1 : 0) : -1);
}

void shell_loop() {
  static uint32_t last = 0;
  const uint32_t now = millis();
  if (now - last < 250) return;
  last = now;

  if (cc_open) cc_refresh();
  refresh_top_clock();

  if (g_view == VIEW_SETTINGS) {
    if (scanning) {
      const int16_t r = WiFi.scanComplete();
      if (r >= 0) {
        collect_scan_results(r);
        Serial0.printf("[wifi] scan done raw=%d kept=%d\n", (int)r, scanCount);
        scan_finish(true);
      } else if (r == WIFI_SCAN_FAILED) {
        if (scanRetryAt && now >= scanRetryAt && scanTries < kScanMaxTries) {
          scanRetryAt = 0;
          scan_kick();
        } else if (now - scanStartedMs > kScanTimeoutMs) {
          scan_finish(false);
        }
      } else if (now - scanStartedMs > kScanTimeoutMs) {
        scan_finish(false);
      }
    }
    static uint32_t geo_tick = 0;
    if (now - geo_tick > 2000) {
      geo_tick = now;
      const SystemSettings& s = settings::get();
      set_label(st_geo, s.geoCity[0] ? s.geoCity : "未定位");
    }
  } else if (g_view == VIEW_WALL) {
    static uint32_t wall_tick = 0;
    if (now - wall_tick > 500) {
      wall_tick = now;
      const int st = wallpaper::transferState();
      if (st == 1) {
        char b[32];
        const uint32_t total = wallpaper::transferTotal();
        const uint32_t got = wallpaper::transferReceived();
        snprintf(b, sizeof(b), "接收中 %u%%",
                 (unsigned)(total ? (got * 100 / total) : 0));
        set_label(wl_status, b);
      } else if (st == 2) {
        set_label(wl_status, "已接收");
      }
    }
  } else if (g_view == VIEW_HWMON) {
    static uint32_t hw_tick = 0;
    if (now - hw_tick > 900) {
      hw_tick = now;
      refresh_hwmon();
    }
  } else if (g_view == VIEW_ABOUT) {
    static uint32_t about_tick = 0;
    if (now - about_tick > 2000) {
      about_tick = now;
      refresh_about();
    }
  }
}

bool shell_handle_swipe(TouchService::Swipe swipe, int16_t startX,
                        int16_t startY) {
  // 刚打开页面时，点击抬起产生的滑动不要生效
  if (millis() < g_ignore_swipe_until) return true;
  if (cc_open) {
    if (swipe == TouchService::Swipe::UP || swipe == TouchService::Swipe::DOWN) {
      cc_close_panel();
    }
    return true;
  }

  // 顶部下拉 -> 控制中心
  if (swipe == TouchService::Swipe::DOWN && startY < 60) {
    cc_open_panel();
    return true;
  }

  // 左缘右滑 -> 应用中心
  if (swipe == TouchService::Swipe::RIGHT && startX < 40) {
    if (g_view != VIEW_APPS) show_apps();
    return true;
  }

  if (g_view != VIEW_WEATHER) {
    // 应用内：向右滑返回应用中心
    if (swipe == TouchService::Swipe::RIGHT) show_apps();
    return true;
  }
  return false;  // 天气应用：交给翻页
}

bool shell_in_weather() { return g_view == VIEW_WEATHER && !cc_open; }

void shell_button_short() {
  if (cc_open) {
    cc_close_panel();
    return;
  }
  if (g_view == VIEW_WEATHER) {
    ui_next_page();
  } else {
    show_apps();
  }
}

void shell_uart_command(char c) {
  switch (c) {
    case 'w': show_weather(); break;
    case 'a': show_apps(); break;
    case 's': show_settings(); break;
    case 'h': show_hwmon(); break;
    case 'b': show_about(); break;
    case 'c':
      if (cc_open) {
        cc_close_panel();
      } else {
        cc_open_panel();
      }
      break;
    case 'n': on_settings_scan(nullptr); break;
    case 'k': open_password_for("TEST-WiFi"); break;
    case 'x':
      if (pw_root) lv_obj_add_flag(pw_root, LV_OBJ_FLAG_HIDDEN);
      break;
    case 'g': show_wall(); break;
    case 'y': wallpaper::testPattern(); break;
    case 'r': g_view = VIEW_WEATHER; app_begin_touch_calibration(); break;
    case 'l': touch.debugDump(); break;
    case 'T': hwmon::injectTest(); if (g_view == VIEW_HWMON) refresh_hwmon(); break;
    case 'H': {
      show_hwmon();
      Serial.println("[hwmon] page opened");
      break;
    }
    case 'V':
      // 串口身份探测（PC 端用来找对端口）
      Serial0.print("AERIS1\n");
      Serial.print("AERIS1\n");
      break;
    case 'S': {
      // 串口传图：头 12 字节 + RLE 数据（走 USB CDC，速度快）
      if (!screenshot::capture()) break;
      const uint32_t sz = (uint32_t)screenshot::size();
      uint8_t hdr[16];
      memcpy(hdr, "SHT2", 4);
      const uint16_t w = screenshot::width();
      const uint16_t h = screenshot::height();
      memcpy(hdr + 4, &w, 2);
      memcpy(hdr + 6, &h, 2);
      hdr[8] = screenshot::format();
      hdr[9] = 0;
      memcpy(hdr + 10, &sz, 4);
      hdr[14] = 0;
      hdr[15] = 0;
      Serial.write(hdr, sizeof(hdr));
      Serial.write(screenshot::data(), sz);
      Serial.flush();
      break;
    }
    case 'u': {
      const bool ok = screenshot::capture();
      Serial0.printf("[shot] local capture=%d size=%u fmt=%u\n", ok ? 1 : 0,
                     (unsigned)screenshot::size(), (unsigned)screenshot::format());
      break;
    }
    case 'd': {
      // WiFi 扫描底层诊断：打印 esp_wifi_scan_start 的真实错误码
      wifi_mode_t wm = WIFI_MODE_NULL;
      esp_wifi_get_mode(&wm);
      Serial0.printf("[wifi] diag mode=%d status=%d bits=%08X\n", (int)wm,
                     (int)WiFi.status(),
                     (unsigned)WiFiGenericClass::getStatusBits());
      weatherHoldWifi(true);
      WiFi.disconnect(true);
      delay(150);
      WiFi.mode(WIFI_OFF);
      delay(300);
      WiFi.mode(WIFI_STA);
      delay(400);
      esp_err_t e1 = esp_wifi_scan_start(nullptr, false);
      Serial0.printf("[wifi] after reset, scan_all err=%d (%s)\n", (int)e1,
                     esp_err_to_name(e1));
      if (e1 == ESP_OK) {
        vTaskDelay(pdMS_TO_TICKS(250));
        e1 = ESP_OK;
      }
      wifi_scan_config_t cfg;
      memset(&cfg, 0, sizeof(cfg));
      cfg.show_hidden = false;
      cfg.scan_type = WIFI_SCAN_TYPE_ACTIVE;
      cfg.scan_time.active.min = 100;
      cfg.scan_time.active.max = 300;
      const esp_err_t e2 = esp_wifi_scan_start(&cfg, true);
      Serial0.printf("[wifi] blocking scan err=%d (%s)\n", (int)e2,
                     esp_err_to_name(e2));
      if (e2 == ESP_OK) {
        uint16_t n = 0;
        esp_wifi_scan_get_ap_num(&n);
        Serial0.printf("[wifi] ap count=%u\n", (unsigned)n);
        wifi_ap_record_t recs[8];
        uint16_t want = n > 8 ? 8 : n;
        if (want && esp_wifi_scan_get_ap_records(&want, recs) == ESP_OK) {
          for (uint16_t i = 0; i < want; ++i) {
            Serial0.printf("[wifi] ap%u rssi=%d ssid=%s\n", (unsigned)i,
                           (int)recs[i].rssi, (const char*)recs[i].ssid);
          }
        }
      }
      weatherHoldWifi(false);
      break;
    }
    case 'f':
      Serial0.printf("[wifi] mode=%d status=%d enabled=%d ssid=%s\n",
                     (int)WiFi.getMode(), (int)WiFi.status(),
                     settings::get().wifiEnabled ? 1 : 0,
                     settings::get().wifiSsid);
      if (g_view == VIEW_SETTINGS) {
        on_settings_scan(nullptr);
      } else {
        show_settings();
        on_settings_scan(nullptr);
      }
      break;
    case 'j': {
      // 从 UART 读一行 6 个浮点系数并保存
      char buf[128];
      size_t n = 0;
      const uint32_t t0 = millis();
      while (millis() - t0 < 3000 && n < sizeof(buf) - 1) {
        while (Serial0.available() > 0 && n < sizeof(buf) - 1) {
          const char c = (char)Serial0.read();
          if (c == '\n' || c == '\r') {
            n = n ? sizeof(buf) - 1 : 0;
            if (n) break;
            continue;
          }
          buf[n++] = c;
        }
        if (n == sizeof(buf) - 1) break;
        delay(5);
      }
      buf[n] = 0;
      float a, b, c, d, e, f;
      if (sscanf(buf, "%f %f %f %f %f %f", &a, &b, &c, &d, &e, &f) == 6) {
        touch.setCalibrationRaw(a, b, c, d, e, f);
        const bool ok = touch.persistCalibration();
        Serial0.printf("[tcal] set a=%.6f b=%.6f c=%.3f d=%.6f e=%.6f f=%.3f saved=%d\n",
                       a, b, c, d, e, f, ok ? 1 : 0);
      } else {
        Serial0.printf("[tcal] bad input: %s\n", buf);
      }
      break;
    }
    case 'm':
      touch.setDebugLog(!touch.debugLog());
      Serial0.printf("[tap] log=%d\n", touch.debugLog() ? 1 : 0);
      break;
    case 'o':
      Serial0.println("[sys] reboot");
      Serial0.flush();
      delay(60);
      ESP.restart();
      break;
    case 'v': {
      const uint16_t* px = wallpaper::debugFrame();
      const uint16_t* pal = wallpaper::debugPalette();
      Serial0.printf("[px] ");
      for (int i = 0; i < 8; ++i) Serial0.printf("%04X ", px ? px[i] : 0);
      Serial0.printf("| mid ");
      for (int i = 0; i < 4; ++i) {
        Serial0.printf("%04X ", px ? px[320 * 120 + i] : 0);
      }
      wallpaper::debugInfo();
      Serial0.printf("\n[pal] ");
      for (int i = 0; i < 6; ++i) Serial0.printf("%04X ", pal ? pal[i] : 0);
      Serial0.printf("\n");
      break;
    }
    case 'z': {
      const int k = wallpaper::current();
      const int next = (k >= 10 && k <= 13) ? (k - 10 + 1) % wallpaper::kAnimCount : 0;
      wallpaper::applyAnimPreset(next);
      if (g_view == VIEW_WALL) refresh_wall();
      break;
    }
    case 'q':
      Serial0.printf("[ble] on=%d conn=%d adv=%d mtu=%d\n",
                     hwmon::enabled() ? 1 : 0, hwmon::connected() ? 1 : 0,
                     BLEDevice::getAdvertising() &&
                             BLEDevice::getAdvertising()->isAdvertising()
                         ? 1
                         : 0,
                     (int)BLEDevice::getMTU());
      Serial0.printf("[wall] kind=%d anim=%d frames=%u rx=%d %u/%u tick=%lu\n",
                     wallpaper::current(), wallpaper::hasAnimation() ? 1 : 0,
                     (unsigned)wallpaper::kMaxAnimFrames,
                     wallpaper::transferState(),
                     (unsigned)wallpaper::transferReceived(),
                     (unsigned)wallpaper::transferTotal(),
                     (unsigned long)wallpaper::animFrameCounter());
      break;
    case 't':
      hwmon::setEnabled(!hwmon::enabled());
      if (g_view == VIEW_HWMON) refresh_hwmon();
      break;
    case 'i': {
      lv_obj_t* o = pw_kb;
      if (!o) {
        Serial0.println("[kb] not created");
        break;
      }
      lv_area_t a;
      lv_obj_get_coords(o, &a);
      const char* k0 = lv_btnmatrix_get_btn_text(o, 0);
      Serial0.printf(
          "[kb] pos=%d,%d size=%d,%d abs=%d,%d..%d,%d hidden=%d key0=%s\n",
          (int)lv_obj_get_x(o), (int)lv_obj_get_y(o),
          (int)lv_obj_get_width(o), (int)lv_obj_get_height(o), (int)a.x1,
          (int)a.y1, (int)a.x2, (int)a.y2,
          lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN) ? 1 : 0, k0 ? k0 : "?");
      break;
    }
    case 'P': ui_next_page(); break;  // 天气下一页（调试）
    case 'p': {
      hwmon::Sample s;
      const bool ok = hwmon::snapshot(s);
      Serial0.printf(
          "[hw] ok=%d cpu=%.1f gpu=%.1f ram=%.1f rd=%.1f wr=%.1f up=%.2f "
          "down=%.2f pc=%s\n",
          ok ? 1 : 0, (double)s.cpu, (double)s.gpu, (double)s.ram,
          (double)s.diskRead, (double)s.diskWrite, (double)s.netUp, (double)s.netDown, s.pcName);
      break;
    }
    case '?':
      Serial0.println(
          "[cmd] w=weather a=apps s=settings h=hwmon b=about "
          "c=controlcenter n=scan");
      break;
    default: break;
  }
  Serial0.printf("[cmd] '%c' view=%d\n", c, (int)g_view);
}
