#include "ui.h"

#include <Arduino.h>
#include <math.h>
#include <string.h>

#include "config.h"
#include "fonts.h"
#include "touch.h"
#include "wallpaper.h"

namespace {

// ------------------------------------------------------------
//  Palette
// ------------------------------------------------------------
constexpr uint32_t HEX_BG = 0x060A0F;
constexpr uint32_t HEX_CARD = 0x0E1620;
constexpr uint32_t HEX_CARD_BORDER = 0x1B2A38;
constexpr uint32_t HEX_TEXT = 0xF2F6FA;
constexpr uint32_t HEX_TEXT_DIM = 0x8FA3B5;
constexpr uint32_t HEX_TEXT_FAINT = 0x5A6C7C;
constexpr uint32_t HEX_ACCENT = 0x5EE7FF;
constexpr uint32_t HEX_LINE = 0x1A2733;
constexpr uint32_t HEX_GREEN = 0x4ADE80;
constexpr uint32_t HEX_AMBER = 0xFBBF24;
constexpr uint32_t HEX_RED = 0xF87171;

constexpr uint32_t ICON_SUN = 0xFFD166;
constexpr uint32_t ICON_SUN_GLOW = 0xFFC94D;
constexpr uint32_t ICON_CLOUD = 0xDCEBFF;
constexpr uint32_t ICON_CLOUD_DARK = 0x8CA9C4;
constexpr uint32_t ICON_RAIN = 0x62D7FF;
constexpr uint32_t ICON_SNOW = 0xC8EDFF;
constexpr uint32_t ICON_BOLT = 0xFFD54A;

static inline lv_color_t col(uint32_t hex) {
  return lv_color_hex(hex);
}

static void set_text(lv_obj_t* label, const char* text) {
  if (!label || !text) return;
  if (strcmp(lv_label_get_text(label), text) != 0) {
    lv_label_set_text(label, text);
  }
}

static lv_obj_t* make_label(lv_obj_t* parent, const char* text, int x, int y,
                            int w, int h, const lv_font_t* font, uint32_t color,
                            lv_text_align_t align = LV_TEXT_ALIGN_LEFT) {
  lv_obj_t* label = lv_label_create(parent);
  lv_label_set_text(label, text);
  lv_obj_set_pos(label, x, y);
  lv_obj_set_size(label, w, h);
  lv_obj_set_style_text_font(label, font, 0);
  lv_obj_set_style_text_color(label, col(color), 0);
  lv_obj_set_style_text_align(label, align, 0);
  lv_label_set_long_mode(label, LV_LABEL_LONG_CLIP);
  return label;
}

static void make_divider(lv_obj_t* parent, int x, int y, int w) {
  lv_obj_t* line = lv_obj_create(parent);
  lv_obj_remove_style_all(line);
  lv_obj_set_pos(line, x, y);
  lv_obj_set_size(line, w, 1);
  lv_obj_set_style_bg_color(line, col(HEX_LINE), 0);
  lv_obj_set_style_bg_opa(line, LV_OPA_COVER, 0);
  lv_obj_clear_flag(line, LV_OBJ_FLAG_SCROLLABLE);
}

static lv_obj_t* make_dot(lv_obj_t* parent, int x, int y, int size,
                          uint32_t color) {
  lv_obj_t* dot = lv_obj_create(parent);
  lv_obj_remove_style_all(dot);
  lv_obj_set_pos(dot, x, y);
  lv_obj_set_size(dot, size, size);
  lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_color(dot, col(color), 0);
  lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
  lv_obj_clear_flag(dot, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
  return dot;
}

static lv_obj_t* make_screen() {
  lv_obj_t* screen = lv_obj_create(NULL);
  lv_obj_remove_style_all(screen);
  lv_obj_set_size(screen, 320, 240);
  lv_obj_set_style_bg_color(screen, col(HEX_BG), 0);
  lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);
  lv_obj_clear_flag(screen, LV_OBJ_FLAG_SCROLLABLE);
  return screen;
}

// ------------------------------------------------------------
//  Weather icons: vector drawing, no bitmap assets
// ------------------------------------------------------------
struct IconCanvas {
  lv_draw_ctx_t* ctx;
  int ox;
  int oy;
  float scale;
  lv_color_t bg;
};

static inline int ix(const IconCanvas& c, float v) {
  return c.ox + (int)(v * c.scale + 0.5f);
}
static inline int iy(const IconCanvas& c, float v) {
  return c.oy + (int)(v * c.scale + 0.5f);
}

static void fill_circle(IconCanvas& c, float x, float y, float r,
                        uint32_t color, lv_opa_t opa = LV_OPA_COVER) {
  int cx = ix(c, x);
  int cy = iy(c, y);
  int rr = (int)(r * c.scale + 0.5f);
  if (rr < 1) rr = 1;

  lv_draw_rect_dsc_t dsc;
  lv_draw_rect_dsc_init(&dsc);
  dsc.bg_color = col(color);
  dsc.bg_opa = opa;
  dsc.radius = LV_RADIUS_CIRCLE;
  dsc.border_width = 0;

  lv_area_t area;
  area.x1 = cx - rr;
  area.y1 = cy - rr;
  area.x2 = cx + rr;
  area.y2 = cy + rr;
  lv_draw_rect(c.ctx, &dsc, &area);
}

static void fill_round_rect(IconCanvas& c, float x, float y, float w, float h,
                            float r, uint32_t color,
                            lv_opa_t opa = LV_OPA_COVER) {
  lv_draw_rect_dsc_t dsc;
  lv_draw_rect_dsc_init(&dsc);
  dsc.bg_color = col(color);
  dsc.bg_opa = opa;
  dsc.radius = (lv_coord_t)(r * c.scale + 0.5f);
  dsc.border_width = 0;

  lv_area_t area;
  area.x1 = ix(c, x);
  area.y1 = iy(c, y);
  area.x2 = ix(c, x + w) - 1;
  area.y2 = iy(c, y + h) - 1;
  lv_draw_rect(c.ctx, &dsc, &area);
}

static void icon_line(IconCanvas& c, float x1, float y1, float x2, float y2,
                      float width, uint32_t color,
                      lv_opa_t opa = LV_OPA_COVER) {
  lv_draw_line_dsc_t dsc;
  lv_draw_line_dsc_init(&dsc);
  dsc.color = col(color);
  dsc.width = (lv_coord_t)(width * c.scale + 0.5f);
  if (dsc.width < 1) dsc.width = 1;
  dsc.opa = opa;
  dsc.round_start = 1;
  dsc.round_end = 1;

  lv_point_t p1;
  p1.x = ix(c, x1);
  p1.y = iy(c, y1);
  lv_point_t p2;
  p2.x = ix(c, x2);
  p2.y = iy(c, y2);
  lv_draw_line(c.ctx, &dsc, &p1, &p2);
}

static void fill_polygon(IconCanvas& c, const float* xy, uint8_t count,
                         uint32_t color) {
  if (count > 8) count = 8;
  lv_point_t points[8];
  for (uint8_t i = 0; i < count; ++i) {
    points[i].x = ix(c, xy[i * 2]);
    points[i].y = iy(c, xy[i * 2 + 1]);
  }

  lv_draw_rect_dsc_t dsc;
  lv_draw_rect_dsc_init(&dsc);
  dsc.bg_color = col(color);
  dsc.bg_opa = LV_OPA_COVER;
  dsc.border_width = 0;
  lv_draw_polygon(c.ctx, &dsc, points, count);
}

static void draw_sun(IconCanvas& c, float cx, float cy, float r, bool rays) {
  if (rays) {
    fill_circle(c, cx, cy, r + 7.0f, ICON_SUN_GLOW, LV_OPA_20);
    for (int i = 0; i < 8; ++i) {
      const float a = (float)i * 0.7853982f;
      const float cs = cosf(a);
      const float sn = sinf(a);
      icon_line(c, cx + cs * (r + 2.5f), cy + sn * (r + 2.5f),
                cx + cs * (r + 7.0f), cy + sn * (r + 7.0f), 2.2f, ICON_SUN);
    }
  }
  fill_circle(c, cx, cy, r, ICON_SUN);
}

static void draw_moon(IconCanvas& c, float cx, float cy, float r,
                      bool stars) {
  fill_circle(c, cx, cy, r + 6.0f, ICON_SUN_GLOW, LV_OPA_20);
  fill_circle(c, cx, cy, r, ICON_SUN);

  // Subtract a background-coloured disc to make the crescent.  This works
  // because every icon sits on a solid colour (screen or forecast card).
  lv_draw_rect_dsc_t dsc;
  lv_draw_rect_dsc_init(&dsc);
  dsc.bg_color = c.bg;
  dsc.bg_opa = LV_OPA_COVER;
  dsc.radius = LV_RADIUS_CIRCLE;
  dsc.border_width = 0;

  const int rr = (int)(r * 0.98f * c.scale + 0.5f);
  const int ox = ix(c, cx + r * 0.62f);
  const int oy = iy(c, cy - r * 0.48f);
  lv_area_t area;
  area.x1 = ox - rr;
  area.y1 = oy - rr;
  area.x2 = ox + rr;
  area.y2 = oy + rr;
  lv_draw_rect(c.ctx, &dsc, &area);

  if (stars) {
    fill_circle(c, cx + 18, cy - 15, 1.4f, ICON_SNOW, LV_OPA_90);
    fill_circle(c, cx + 22, cy - 2, 1.0f, ICON_SNOW, LV_OPA_70);
    fill_circle(c, cx + 12, cy - 21, 1.0f, ICON_SNOW, LV_OPA_60);
  }
}

static void draw_cloud(IconCanvas& c, float dx, float dy, float scale,
                       uint32_t color, uint32_t shadow) {
  const float baseX = 32.0f;
  const float baseY = 32.0f;
  auto X = [&](float x) { return baseX + (x - baseX) * scale + dx; };
  auto Y = [&](float y) { return baseY + (y - baseY) * scale + dy; };

  fill_circle(c, X(24), Y(41), 9.5f * scale, shadow, LV_OPA_60);
  fill_circle(c, X(36), Y(34), 13.0f * scale, shadow, LV_OPA_60);
  fill_circle(c, X(48), Y(41), 9.0f * scale, shadow, LV_OPA_60);
  fill_round_rect(c, X(22), Y(38), 28.0f * scale, 13.0f * scale,
                  6.5f * scale, shadow, LV_OPA_60);

  fill_circle(c, X(24), Y(39), 9.0f * scale, color);
  fill_circle(c, X(36), Y(32), 12.5f * scale, color);
  fill_circle(c, X(48), Y(39), 8.5f * scale, color);
  fill_round_rect(c, X(21), Y(36), 29.0f * scale, 13.0f * scale,
                  6.5f * scale, color);
}

static void draw_snowflake(IconCanvas& c, float cx, float cy, float r) {
  icon_line(c, cx - r, cy, cx + r, cy, 1.5f, ICON_SNOW);
  icon_line(c, cx - r * 0.5f, cy - r * 0.85f, cx + r * 0.5f, cy + r * 0.85f,
            1.5f, ICON_SNOW);
  icon_line(c, cx + r * 0.5f, cy - r * 0.85f, cx - r * 0.5f, cy + r * 0.85f,
            1.5f, ICON_SNOW);
}

static void draw_icon(IconCanvas& c, WeatherKind kind) {
  const uint32_t darkCloud = ICON_CLOUD_DARK;
  const uint32_t lightCloud = ICON_CLOUD;

  switch (kind) {
    case WeatherKind::CLEAR_DAY:
      draw_sun(c, 32, 32, 11.0f, true);
      break;

    case WeatherKind::CLEAR_NIGHT:
      draw_moon(c, 30, 32, 13.0f, true);
      break;

    case WeatherKind::PARTLY_DAY:
      draw_sun(c, 22, 21, 7.5f, true);
      draw_cloud(c, 5.0f, 8.0f, 0.90f, lightCloud, darkCloud);
      break;

    case WeatherKind::PARTLY_NIGHT:
      draw_moon(c, 21, 21, 7.5f, false);
      draw_cloud(c, 5.0f, 8.0f, 0.90f, lightCloud, darkCloud);
      break;

    case WeatherKind::CLOUDY:
      draw_cloud(c, 9.0f, -5.0f, 0.78f, darkCloud, darkCloud);
      draw_cloud(c, 0.0f, 4.0f, 1.0f, lightCloud, darkCloud);
      break;

    case WeatherKind::FOG:
      draw_cloud(c, 0.0f, -9.0f, 0.90f, lightCloud, darkCloud);
      icon_line(c, 14, 49, 50, 49, 2.2f, ICON_CLOUD_DARK);
      icon_line(c, 11, 56, 47, 56, 2.2f, ICON_CLOUD_DARK);
      icon_line(c, 17, 61, 53, 61, 2.2f, ICON_CLOUD_DARK);
      break;

    case WeatherKind::DRIZZLE:
      draw_cloud(c, 0.0f, -4.0f, 1.0f, lightCloud, darkCloud);
      icon_line(c, 24, 51, 22, 56, 2.0f, ICON_RAIN);
      icon_line(c, 36, 51, 34, 56, 2.0f, ICON_RAIN);
      icon_line(c, 48, 51, 46, 56, 2.0f, ICON_RAIN);
      break;

    case WeatherKind::RAIN:
      draw_cloud(c, 0.0f, -4.0f, 1.0f, lightCloud, darkCloud);
      icon_line(c, 25, 50, 21, 59, 2.4f, ICON_RAIN);
      icon_line(c, 37, 50, 33, 59, 2.4f, ICON_RAIN);
      icon_line(c, 49, 50, 45, 59, 2.4f, ICON_RAIN);
      break;

    case WeatherKind::SNOW:
      draw_cloud(c, 0.0f, -5.0f, 1.0f, lightCloud, darkCloud);
      draw_snowflake(c, 25, 55, 4.5f);
      draw_snowflake(c, 37, 58, 4.0f);
      draw_snowflake(c, 49, 55, 4.5f);
      break;

    case WeatherKind::THUNDER: {
      static const float bolt[] = {
          37, 46, 28, 55, 34, 55, 31, 63, 43, 50, 36, 50,
      };
      draw_cloud(c, 0.0f, -6.0f, 1.0f, lightCloud, darkCloud);
      fill_polygon(c, bolt, 6, ICON_BOLT);
      break;
    }
  }
}

static void weather_icon_draw_cb(lv_event_t* e) {
  lv_obj_t* obj = lv_event_get_target(e);
  lv_draw_ctx_t* draw_ctx = lv_event_get_draw_ctx(e);
  if (!obj || !draw_ctx) return;

  lv_area_t coords;
  lv_obj_get_coords(obj, &coords);
  const int size = lv_area_get_width(&coords);
  if (size <= 0) return;

  IconCanvas canvas;
  canvas.ctx = draw_ctx;
  canvas.ox = coords.x1;
  canvas.oy = coords.y1;
  canvas.scale = (float)size / 64.0f;

  lv_obj_t* parent = lv_obj_get_parent(obj);
  if (parent && lv_obj_get_style_bg_opa(parent, 0) > LV_OPA_TRANSP) {
    canvas.bg = lv_obj_get_style_bg_color(parent, 0);
  } else {
    canvas.bg = col(HEX_CARD);
  }

  WeatherKind kind =
      (WeatherKind)(uintptr_t)lv_obj_get_user_data(obj);
  draw_icon(canvas, kind);
}

static lv_obj_t* make_weather_icon(lv_obj_t* parent, int size,
                                   WeatherKind kind) {
  lv_obj_t* obj = lv_obj_create(parent);
  lv_obj_remove_style_all(obj);
  lv_obj_set_size(obj, size, size);
  lv_obj_set_style_bg_opa(obj, LV_OPA_TRANSP, 0);
  lv_obj_clear_flag(obj, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_user_data(obj, (void*)(uintptr_t)kind);
  lv_obj_add_event_cb(obj, weather_icon_draw_cb, LV_EVENT_DRAW_MAIN, NULL);
  return obj;
}

static void set_icon_kind(lv_obj_t* icon, WeatherKind kind) {
  if (!icon) return;
  lv_obj_set_user_data(icon, (void*)(uintptr_t)kind);
  lv_obj_invalidate(icon);
}

// ------------------------------------------------------------
//  Widgets
// ------------------------------------------------------------
struct MainWidgets {
  lv_obj_t* dot;
  lv_obj_t* city;
  lv_obj_t* date;
  lv_obj_t* time;
  lv_obj_t* seconds;
  lv_obj_t* sec_bar;
  lv_obj_t* icon;
  lv_obj_t* temp;
  lv_obj_t* desc;
  lv_obj_t* feels;
  lv_obj_t* humidity;
  lv_obj_t* wind;
  lv_obj_t* range;
  lv_obj_t* alert_card;
  lv_obj_t* alert_text;
  lv_obj_t* indoor;
  lv_obj_t* updated;
};

struct HourlyRow {
  lv_obj_t* time;
  lv_obj_t* icon;
  lv_obj_t* temp;
  lv_obj_t* pop;
  lv_obj_t* wind;
};

struct DailyRow {
  lv_obj_t* date;
  lv_obj_t* week;
  lv_obj_t* icon;
  lv_obj_t* temp;
  lv_obj_t* pop;
};

struct EnvCell {
  lv_obj_t* name;
  lv_obj_t* value;
};

struct LifeRow {
  lv_obj_t* name;
  lv_obj_t* level;
};

struct InfoWidgets {
  lv_obj_t* temp;
  lv_obj_t* humidity;
  lv_obj_t* wifi;
  lv_obj_t* ip;
  lv_obj_t* weather;
  lv_obj_t* memory;
  lv_obj_t* status;
};

// ------------------------------------------------------------
//  页面
// ------------------------------------------------------------
constexpr int kPageCount = 6;
enum PageIndex : int {
  PAGE_MAIN = 0,
  PAGE_HOURLY,
  PAGE_DAILY,
  PAGE_ENV,
  PAGE_LIFE,
  PAGE_INFO,
};

MainWidgets main_ui;
InfoWidgets info_ui;
HourlyRow hourly_ui[kHourlyHours];
DailyRow daily_ui[kForecastDays];
EnvCell env_ui[12];
LifeRow life_ui[kLifeCount];
lv_obj_t* screens[kPageCount] = {};
lv_obj_t* page_dots[kPageCount][kPageCount] = {};
int current_page = 0;

void (*refresh_callback)() = nullptr;
void (*calibrate_callback)() = nullptr;

lv_obj_t* cal_screen = nullptr;
lv_obj_t* cal_rings[TouchService::CAL_POINTS] = {};
lv_obj_t* cal_progress = nullptr;
lv_obj_t* cal_status = nullptr;

static void page_dot_cb(lv_event_t* e) {
  const int page = (int)(intptr_t)lv_event_get_user_data(e);
  ui_goto_page(page);
}

static void refresh_dot_cb(lv_event_t* e) {
  (void)e;
  if (refresh_callback) refresh_callback();
}

static void calibrate_dot_cb(lv_event_t* e) {
  (void)e;
  if (calibrate_callback) calibrate_callback();
}

static void make_page_dots(lv_obj_t* parent, int page) {
  const int x0 = 160 - (kPageCount * 18) / 2;
  for (int i = 0; i < kPageCount; ++i) {
    // A transparent 18x18 hit target with a small visible dot in the centre.
    // This gives a usable touch target without the dots overlapping.
    lv_obj_t* hit = lv_obj_create(parent);
    lv_obj_remove_style_all(hit);
    lv_obj_set_pos(hit, x0 + i * 18, 221);
    lv_obj_set_size(hit, 18, 18);
    lv_obj_set_style_bg_opa(hit, LV_OPA_TRANSP, 0);
    lv_obj_clear_flag(hit, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(hit, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(hit, page_dot_cb, LV_EVENT_CLICKED,
                        (void*)(intptr_t)i);

    page_dots[page][i] = make_dot(hit, 6, 6, 5,
                                  i == 0 ? HEX_ACCENT : 0x263442);
  }
}

static void refresh_page_dots() {
  for (int page = 0; page < kPageCount; ++page) {
    for (int i = 0; i < kPageCount; ++i) {
      if (!page_dots[page][i]) continue;
      lv_obj_set_style_bg_color(
          page_dots[page][i],
          col(i == current_page ? HEX_ACCENT : 0x263442), 0);
    }
  }
}

static void build_main_screen(lv_obj_t* screen) {
  wallpaper::attach(screen);  // 壁纸 + 暗色蒙版垫在最底层
  main_ui.dot = make_dot(screen, 16, 16, 7, HEX_RED);
  lv_obj_add_flag(main_ui.dot, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_ext_click_area(main_ui.dot, 10);
  lv_obj_add_event_cb(main_ui.dot, refresh_dot_cb, LV_EVENT_CLICKED, NULL);
  lv_obj_add_event_cb(main_ui.dot, calibrate_dot_cb, LV_EVENT_LONG_PRESSED,
                      NULL);
  main_ui.city = make_label(screen, WEATHER_CITY, 30, 5, 120, 24, &ui_18,
                            HEX_TEXT);
  main_ui.date = make_label(screen, "正在同步时间", 160, 5, 144, 24, &ui_18,
                            HEX_TEXT_DIM, LV_TEXT_ALIGN_RIGHT);

  main_ui.time = make_label(screen, "--:--", 16, 26, 214, 54, &clock_64,
                            HEX_TEXT);
  main_ui.seconds = make_label(screen, "--", 228, 58, 60, 24, &ui_18,
                               HEX_TEXT_DIM);

  lv_obj_t* bar_bg = lv_obj_create(screen);
  lv_obj_remove_style_all(bar_bg);
  lv_obj_set_pos(bar_bg, 16, 86);
  lv_obj_set_size(bar_bg, 288, 3);
  lv_obj_set_style_radius(bar_bg, 2, 0);
  lv_obj_set_style_bg_color(bar_bg, col(HEX_LINE), 0);
  lv_obj_set_style_bg_opa(bar_bg, LV_OPA_COVER, 0);
  lv_obj_clear_flag(bar_bg, LV_OBJ_FLAG_SCROLLABLE);

  main_ui.sec_bar = lv_obj_create(bar_bg);
  lv_obj_remove_style_all(main_ui.sec_bar);
  lv_obj_set_pos(main_ui.sec_bar, 0, 0);
  lv_obj_set_size(main_ui.sec_bar, 3, 3);
  lv_obj_set_style_radius(main_ui.sec_bar, 2, 0);
  lv_obj_set_style_bg_color(main_ui.sec_bar, col(HEX_ACCENT), 0);
  lv_obj_set_style_bg_opa(main_ui.sec_bar, LV_OPA_COVER, 0);
  lv_obj_clear_flag(main_ui.sec_bar, LV_OBJ_FLAG_SCROLLABLE);

  main_ui.icon = make_weather_icon(screen, 68, WeatherKind::CLEAR_DAY);
  lv_obj_set_pos(main_ui.icon, 16, 94);

  main_ui.temp = make_label(screen, "--°", 90, 94, 110, 42, &num_44,
                            HEX_TEXT);
  main_ui.desc = make_label(screen, "正在获取天气", 92, 139, 110, 24, &ui_18,
                            HEX_TEXT_DIM);

  main_ui.feels = make_label(screen, "体感 --°", 196, 94, 108, 22, &ui_18,
                             HEX_TEXT_DIM, LV_TEXT_ALIGN_RIGHT);
  main_ui.humidity = make_label(screen, "湿度 --%", 196, 118, 108, 22,
                                &ui_18, HEX_TEXT_DIM, LV_TEXT_ALIGN_RIGHT);
  main_ui.wind = make_label(screen, "风速 --m/s", 196, 142, 108, 22, &ui_18,
                            HEX_TEXT_DIM, LV_TEXT_ALIGN_RIGHT);

  // 预警条与“今日高低温”共用同一位置：有预警时显示预警，没有时显示温度范围。
  main_ui.range = make_label(screen, "最高 --°   最低 --°", 16, 169, 288, 22,
                             &ui_18, HEX_TEXT_DIM, LV_TEXT_ALIGN_CENTER);

  main_ui.alert_card = lv_obj_create(screen);
  lv_obj_remove_style_all(main_ui.alert_card);
  lv_obj_set_pos(main_ui.alert_card, 16, 168);
  lv_obj_set_size(main_ui.alert_card, 288, 24);
  lv_obj_set_style_radius(main_ui.alert_card, 8, 0);
  lv_obj_set_style_bg_color(main_ui.alert_card, col(0xF2C200), 0);
  lv_obj_set_style_bg_opa(main_ui.alert_card, LV_OPA_COVER, 0);
  lv_obj_clear_flag(main_ui.alert_card, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(main_ui.alert_card, LV_OBJ_FLAG_HIDDEN);
  main_ui.alert_text = make_label(main_ui.alert_card, "", 0, 3, 288, 18,
                                  &ui_18, 0x101418, LV_TEXT_ALIGN_CENTER);

  make_divider(screen, 16, 196, 288);
  main_ui.indoor = make_label(screen, "室内 --", 16, 204, 174, 22, &ui_18,
                              HEX_TEXT_DIM);
  main_ui.updated = make_label(screen, "等待更新", 190, 204, 114, 22, &ui_18,
                               HEX_TEXT_FAINT, LV_TEXT_ALIGN_RIGHT);

  make_page_dots(screen, PAGE_MAIN);
}

// 可竖向滚动列表：内容超出高度时用手指上下拖动。
static lv_obj_t* make_scroll_list(lv_obj_t* screen, int y, int h) {
  lv_obj_t* list = lv_obj_create(screen);
  lv_obj_set_pos(list, 0, y);
  lv_obj_set_size(list, 320, h);
  lv_obj_set_style_bg_color(list, col(HEX_BG), 0);
  lv_obj_set_style_bg_opa(list, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(list, 0, 0);
  lv_obj_set_style_pad_all(list, 0, 0);
  lv_obj_set_style_radius(list, 0, 0);
  lv_obj_set_scroll_dir(list, LV_DIR_VER);
  lv_obj_set_scrollbar_mode(list, LV_SCROLLBAR_MODE_ACTIVE);
  return list;
}

static void build_hourly_screen(lv_obj_t* screen) {
  make_label(screen, "逐小时", 16, 5, 180, 24, &ui_18, HEX_TEXT);
  make_divider(screen, 16, 30, 288);

  make_label(screen, "时间", 24, 33, 48, 20, &ui_18, HEX_TEXT_FAINT);
  make_label(screen, "天气", 80, 33, 48, 20, &ui_18, HEX_TEXT_FAINT);
  make_label(screen, "温度", 118, 33, 48, 20, &ui_18, HEX_TEXT_FAINT);
  make_label(screen, "降水", 172, 33, 44, 20, &ui_18, HEX_TEXT_FAINT);
  make_label(screen, "风速", 224, 33, 60, 20, &ui_18, HEX_TEXT_FAINT,
             LV_TEXT_ALIGN_RIGHT);

  lv_obj_t* list = make_scroll_list(screen, 54, 164);
  for (int i = 0; i < kHourlyHours; ++i) {
    const int y = i * 30;
    HourlyRow& row = hourly_ui[i];
    row.time = make_label(list, "--:--", 24, y + 4, 52, 22, &ui_18,
                          HEX_TEXT_DIM);
    row.icon = make_weather_icon(list, 22, WeatherKind::CLEAR_DAY);
    lv_obj_set_pos(row.icon, 80, y + 4);
    row.temp = make_label(list, "--°", 112, y + 4, 48, 22, &ui_18, HEX_TEXT);
    row.pop = make_label(list, "--%", 170, y + 4, 44, 22, &ui_18, HEX_ACCENT);
    row.wind = make_label(list, "--", 230, y + 4, 56, 22, &ui_18,
                          HEX_TEXT_DIM, LV_TEXT_ALIGN_RIGHT);
  }

  make_page_dots(screen, PAGE_HOURLY);
}

static void build_daily_screen(lv_obj_t* screen) {
  make_label(screen, "15 日预报", 16, 5, 180, 24, &ui_18, HEX_TEXT);
  make_divider(screen, 16, 30, 288);

  make_label(screen, "日期", 24, 33, 54, 20, &ui_18, HEX_TEXT_FAINT);
  make_label(screen, "星期", 78, 33, 44, 20, &ui_18, HEX_TEXT_FAINT);
  make_label(screen, "天气", 126, 33, 28, 20, &ui_18, HEX_TEXT_FAINT);
  make_label(screen, "低/高", 166, 33, 80, 20, &ui_18, HEX_TEXT_FAINT);
  make_label(screen, "降水", 248, 33, 40, 20, &ui_18, HEX_TEXT_FAINT,
             LV_TEXT_ALIGN_RIGHT);

  lv_obj_t* list = make_scroll_list(screen, 54, 164);
  for (int i = 0; i < kForecastDays; ++i) {
    const int y = i * 34;
    DailyRow& row = daily_ui[i];
    row.date = make_label(list, "--/--", 24, y + 6, 54, 22, &ui_18,
                          HEX_TEXT_DIM);
    row.week = make_label(list, "--", 78, y + 6, 44, 22, &ui_18,
                          HEX_TEXT_FAINT);
    row.icon = make_weather_icon(list, 26, WeatherKind::CLEAR_DAY);
    lv_obj_set_pos(row.icon, 124, y + 4);
    row.temp = make_label(list, "--/--°", 158, y + 6, 84, 22, &ui_18,
                          HEX_TEXT);
    row.pop = make_label(list, "--%", 250, y + 6, 40, 22, &ui_18,
                         HEX_ACCENT, LV_TEXT_ALIGN_RIGHT);
  }

  make_page_dots(screen, PAGE_DAILY);
}

static void make_env_cell(lv_obj_t* screen, int index, const char* name, int x,
                          int y) {
  lv_obj_t* card = lv_obj_create(screen);
  lv_obj_remove_style_all(card);
  lv_obj_set_pos(card, x, y);
  lv_obj_set_size(card, 148, 29);
  lv_obj_set_style_radius(card, 8, 0);
  lv_obj_set_style_bg_color(card, col(HEX_CARD), 0);
  lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
  lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);

  env_ui[index].name = make_label(card, name, 8, 3, 70, 22, &ui_18,
                                  HEX_TEXT_DIM);
  env_ui[index].value = make_label(card, "--", 76, 3, 64, 22, &ui_18,
                                   HEX_TEXT, LV_TEXT_ALIGN_RIGHT);
}

static void build_env_screen(lv_obj_t* screen) {
  make_label(screen, "环境数据", 16, 5, 180, 24, &ui_18, HEX_TEXT);
  make_divider(screen, 16, 30, 288);

  static const char* names[12] = {"紫外线", "UV峰值", "湿度", "体感",
                                  "气压hPa", "风向", "风速m/s", "阵风m/s",
                                  "云量", "能见度", "日出", "日落"};
  for (int i = 0; i < 12; ++i) {
    const int col0 = i % 2;
    const int row = i / 2;
    make_env_cell(screen, i, names[i], col0 == 0 ? 12 : 160, 36 + row * 31);
  }

  make_page_dots(screen, PAGE_ENV);
}

static void build_life_screen(lv_obj_t* screen) {
  make_label(screen, "生活指数", 16, 5, 180, 24, &ui_18, HEX_TEXT);
  make_divider(screen, 16, 30, 288);

  for (int i = 0; i < kLifeCount; ++i) {
    const int y = 36 + i * 22;
    life_ui[i].name = make_label(screen, "--", 24, y, 100, 22, &ui_18,
                                 HEX_TEXT_DIM);
    life_ui[i].level = make_label(screen, "--", 120, y, 180, 22, &ui_18,
                                  HEX_TEXT, LV_TEXT_ALIGN_RIGHT);
  }

  make_page_dots(screen, PAGE_LIFE);
}

static void build_info_screen(lv_obj_t* screen) {
  make_label(screen, "设备状态", 16, 5, 160, 24, &ui_18, HEX_TEXT);
  make_divider(screen, 16, 34, 288);

  const int y0 = 42;
  const int step = 28;
  make_label(screen, "室内温度", 18, y0, 110, 22, &ui_18, HEX_TEXT_DIM);
  info_ui.temp = make_label(screen, "--", 120, y0, 184, 22, &ui_18,
                            HEX_TEXT, LV_TEXT_ALIGN_RIGHT);

  make_label(screen, "室内湿度", 18, y0 + step, 110, 22, &ui_18,
             HEX_TEXT_DIM);
  info_ui.humidity = make_label(screen, "--", 120, y0 + step, 184, 22,
                                &ui_18, HEX_TEXT, LV_TEXT_ALIGN_RIGHT);

  make_label(screen, "WiFi 信号", 18, y0 + step * 2, 110, 22, &ui_18,
             HEX_TEXT_DIM);
  info_ui.wifi = make_label(screen, "--", 120, y0 + step * 2, 184, 22,
                            &ui_18, HEX_TEXT, LV_TEXT_ALIGN_RIGHT);

  make_label(screen, "IP 地址", 18, y0 + step * 3, 110, 22, &ui_18,
             HEX_TEXT_DIM);
  info_ui.ip = make_label(screen, "--", 120, y0 + step * 3, 184, 22,
                          &ui_18, HEX_TEXT, LV_TEXT_ALIGN_RIGHT);

  make_label(screen, "天气数据", 18, y0 + step * 4, 110, 22, &ui_18,
             HEX_TEXT_DIM);
  info_ui.weather = make_label(screen, "--", 120, y0 + step * 4, 184, 22,
                               &ui_18, HEX_TEXT, LV_TEXT_ALIGN_RIGHT);

  make_label(screen, "可用内存", 18, y0 + step * 5, 110, 22, &ui_18,
             HEX_TEXT_DIM);
  info_ui.memory = make_label(screen, "--", 120, y0 + step * 5, 184, 22,
                              &ui_18, HEX_TEXT, LV_TEXT_ALIGN_RIGHT);

  info_ui.status = make_label(screen, "正在启动...", 10, 206, 300, 20,
                              &ui_18, HEX_TEXT_FAINT, LV_TEXT_ALIGN_CENTER);

  make_page_dots(screen, PAGE_INFO);
}

static void format_update_time(time_t epoch, char* buf, size_t size) {
  if (epoch <= 0) {
    snprintf(buf, size, "等待更新");
    return;
  }
  struct tm tm_local;
  localtime_r(&epoch, &tm_local);
  snprintf(buf, size, "%02d:%02d 更新", tm_local.tm_hour, tm_local.tm_min);
}

static void make_calibration_mark(lv_obj_t* parent, int x, int y, int index) {
  lv_obj_t* h = lv_obj_create(parent);
  lv_obj_remove_style_all(h);
  lv_obj_set_pos(h, x - 15, y - 1);
  lv_obj_set_size(h, 30, 2);
  lv_obj_set_style_bg_color(h, col(HEX_ACCENT), 0);
  lv_obj_set_style_bg_opa(h, LV_OPA_COVER, 0);
  lv_obj_clear_flag(h, LV_OBJ_FLAG_SCROLLABLE);

  lv_obj_t* v = lv_obj_create(parent);
  lv_obj_remove_style_all(v);
  lv_obj_set_pos(v, x - 1, y - 15);
  lv_obj_set_size(v, 2, 30);
  lv_obj_set_style_bg_color(v, col(HEX_ACCENT), 0);
  lv_obj_set_style_bg_opa(v, LV_OPA_COVER, 0);
  lv_obj_clear_flag(v, LV_OBJ_FLAG_SCROLLABLE);

  lv_obj_t* ring = lv_obj_create(parent);
  lv_obj_remove_style_all(ring);
  lv_obj_set_pos(ring, x - 18, y - 18);
  lv_obj_set_size(ring, 36, 36);
  lv_obj_set_style_bg_opa(ring, LV_OPA_TRANSP, 0);
  lv_obj_set_style_radius(ring, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_border_width(ring, 1, 0);
  lv_obj_set_style_border_color(ring, col(HEX_TEXT_FAINT), 0);
  lv_obj_clear_flag(ring, LV_OBJ_FLAG_SCROLLABLE);
  cal_rings[index] = ring;
}

}  // namespace

void ui_init() {
  for (int i = 0; i < kPageCount; ++i) screens[i] = make_screen();

  build_main_screen(screens[PAGE_MAIN]);
  build_hourly_screen(screens[PAGE_HOURLY]);
  build_daily_screen(screens[PAGE_DAILY]);
  build_env_screen(screens[PAGE_ENV]);
  build_life_screen(screens[PAGE_LIFE]);
  build_info_screen(screens[PAGE_INFO]);

  current_page = PAGE_MAIN;
  lv_scr_load(screens[PAGE_MAIN]);
  refresh_page_dots();

  lv_mem_monitor_t mon;
  lv_mem_monitor(&mon);
  Serial.printf("[ui] %d pages, lvgl mem free=%u B, frag=%u%%, used=%u%%\n",
                kPageCount, (unsigned)mon.free_size, (unsigned)mon.frag_pct,
                (unsigned)mon.used_pct);
}

void ui_show_main() {
  current_page = 0;
  lv_scr_load(screens[0]);
  refresh_page_dots();
}

void ui_show_calibration() {
  if (!cal_screen) cal_screen = make_screen();
  lv_obj_clean(cal_screen);

  make_label(cal_screen, "触摸校准", 16, 4, 160, 24, &ui_18, HEX_TEXT);
  make_label(cal_screen, "依次点击十字", 16, 28, 200, 20, &ui_18,
             HEX_TEXT_DIM);
  cal_progress = make_label(cal_screen, "0 / 4", 220, 4, 84, 24, &ui_18,
                            HEX_ACCENT, LV_TEXT_ALIGN_RIGHT);

  for (int i = 0; i < TouchService::CAL_POINTS; ++i) {
    int16_t x = 0;
    int16_t y = 0;
    TouchService::getCalibrationTarget((uint8_t)i, x, y);
    make_calibration_mark(cal_screen, x, y, i);
  }

  cal_status = make_label(cal_screen, "长按 BOOT 跳过", 10, 218, 300,
                          20, &ui_18, HEX_TEXT_DIM, LV_TEXT_ALIGN_CENTER);
  lv_scr_load(cal_screen);
  ui_update_calibration(0);
}

void ui_update_calibration(uint8_t step) {
  if (!cal_progress) return;
  char buf[16];
  if (step > TouchService::CAL_POINTS) step = TouchService::CAL_POINTS;
  snprintf(buf, sizeof(buf), "%u / %u", (unsigned)step,
           (unsigned)TouchService::CAL_POINTS);
  set_text(cal_progress, buf);

  for (int i = 0; i < TouchService::CAL_POINTS; ++i) {
    if (!cal_rings[i]) continue;
    uint32_t color = HEX_TEXT_FAINT;
    if (i < step) {
      color = HEX_GREEN;
    } else if (i == step) {
      color = HEX_ACCENT;
    }
    lv_obj_set_style_border_color(cal_rings[i], col(color), 0);
  }

  if (cal_status) {
    set_text(cal_status, step >= TouchService::CAL_POINTS
                             ? "校准完成"
                             : "长按 BOOT 跳过");
    lv_obj_set_style_text_color(cal_status, col(HEX_TEXT_DIM), 0);
  }
}

void ui_show_calibration_error() {
  if (!cal_screen) return;
  if (cal_status) {
    set_text(cal_status, "校准失败：短按重试，长按跳过");
    lv_obj_set_style_text_color(cal_status, col(HEX_RED), 0);
  }
  lv_scr_load(cal_screen);
}

void ui_set_refresh_callback(void (*cb)()) {
  refresh_callback = cb;
}

void ui_set_calibrate_callback(void (*cb)()) {
  calibrate_callback = cb;
}

void ui_update_time(const struct tm* timeinfo, bool valid) {
  if (!valid || !timeinfo) {
    set_text(main_ui.time, "--:--");
    set_text(main_ui.seconds, "--");
    set_text(main_ui.date, "正在同步时间");
    if (main_ui.sec_bar) lv_obj_set_width(main_ui.sec_bar, 3);
    return;
  }

  char buf[24];
  snprintf(buf, sizeof(buf), "%02d:%02d", timeinfo->tm_hour, timeinfo->tm_min);
  set_text(main_ui.time, buf);

  snprintf(buf, sizeof(buf), "%02d", timeinfo->tm_sec);
  set_text(main_ui.seconds, buf);

  snprintf(buf, sizeof(buf), "%d月%d日 %s", timeinfo->tm_mon + 1,
           timeinfo->tm_mday, weekday_cn(timeinfo->tm_wday));
  set_text(main_ui.date, buf);

  int width = 3 + (timeinfo->tm_sec * 285) / 59;
  if (width > 288) width = 288;
  lv_obj_set_width(main_ui.sec_bar, width);
}

static uint32_t alert_bg_color(AlertLevel level) {
  switch (level) {
    case AlertLevel::RED:
      return 0xE5484D;
    case AlertLevel::ORANGE:
      return 0xF28000;
    case AlertLevel::YELLOW:
      return 0xF2C200;
    default:
      return 0x3B82F6;
  }
}

static uint32_t alert_fg_color(AlertLevel level) {
  return (level == AlertLevel::YELLOW || level == AlertLevel::ORANGE)
             ? 0x0B1016
             : 0xFFFFFF;
}

static void format_clock_minutes(uint16_t minutes, char* buf, size_t size) {
  if (minutes >= 24 * 60) {
    snprintf(buf, size, "--:--");
    return;
  }
  snprintf(buf, size, "%02u:%02u", (unsigned)(minutes / 60),
           (unsigned)(minutes % 60));
}

void ui_update_weather(const WeatherData& weather) {
  char buf[96];

  if (!weather.valid) {
    set_text(main_ui.temp, "--°");
    set_text(main_ui.desc, "正在获取天气");
    set_text(main_ui.feels, "体感 --°");
    set_text(main_ui.humidity, "湿度 --%");
    set_text(main_ui.wind, "风速 --m/s");
    set_text(main_ui.range, "最高 --°   最低 --°");
    lv_obj_add_flag(main_ui.alert_card, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(main_ui.range, LV_OBJ_FLAG_HIDDEN);
    set_text(main_ui.updated, "等待更新");

    for (int i = 0; i < kHourlyHours; ++i) {
      set_text(hourly_ui[i].time, "--:--");
      set_text(hourly_ui[i].temp, "--°");
      set_text(hourly_ui[i].pop, "--%");
      set_text(hourly_ui[i].wind, "--");
    }
    for (int i = 0; i < kForecastDays; ++i) {
      set_text(daily_ui[i].date, "--/--");
      set_text(daily_ui[i].week, "--");
      set_text(daily_ui[i].temp, "--/--°");
      set_text(daily_ui[i].pop, "--%");
    }
    for (int i = 0; i < 12; ++i) set_text(env_ui[i].value, "--");
    for (int i = 0; i < kLifeCount; ++i) {
      set_text(life_ui[i].name, "--");
      set_text(life_ui[i].level, "--");
    }
    return;
  }

  WeatherKind kind = weather_kind_from_code(weather.code, weather.isDay);
  set_icon_kind(main_ui.icon, kind);
  set_text(main_ui.city, weather.city[0] ? weather.city : WEATHER_CITY);

  snprintf(buf, sizeof(buf), "%.0f°", (double)weather.temp);
  set_text(main_ui.temp, buf);
  set_text(main_ui.desc, weather_text_cn(weather.code));

  if (isnan(weather.feels)) {
    set_text(main_ui.feels, "体感 --°");
  } else {
    snprintf(buf, sizeof(buf), "体感 %.0f°", (double)weather.feels);
    set_text(main_ui.feels, buf);
  }

  if (isnan(weather.humidity)) {
    set_text(main_ui.humidity, "湿度 --%");
  } else {
    snprintf(buf, sizeof(buf), "湿度 %.0f%%", (double)weather.humidity);
    set_text(main_ui.humidity, buf);
  }

  if (isnan(weather.wind)) {
    set_text(main_ui.wind, "风速 --m/s");
  } else {
    snprintf(buf, sizeof(buf), "风速 %.1fm/s", (double)weather.wind);
    set_text(main_ui.wind, buf);
  }

  if (weather.dayCount > 0) {
    snprintf(buf, sizeof(buf), "最高 %.0f°   最低 %.0f°",
             (double)(weather.days[0].tmax10 / 10.0f),
             (double)(weather.days[0].tmin10 / 10.0f));
    set_text(main_ui.range, buf);
  } else {
    set_text(main_ui.range, "最高 --°   最低 --°");
  }

  // 预警条：有预警时占用这一行，没有预警时退回显示今日高低温。
  if (weather.alertCount > 0) {
    const WeatherAlert& alert = weather.alerts[0];
    if (weather.alertCount > 1) {
      snprintf(buf, sizeof(buf), "%s 等%u条", alert.text,
               (unsigned)weather.alertCount);
    } else {
      snprintf(buf, sizeof(buf), "%s", alert.text);
    }
    set_text(main_ui.alert_text, buf);
    lv_obj_set_style_bg_color(main_ui.alert_card,
                              col(alert_bg_color(alert.level)), 0);
    lv_obj_set_style_text_color(main_ui.alert_text,
                                col(alert_fg_color(alert.level)), 0);
    lv_obj_clear_flag(main_ui.alert_card, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(main_ui.range, LV_OBJ_FLAG_HIDDEN);
  } else {
    lv_obj_add_flag(main_ui.alert_card, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(main_ui.range, LV_OBJ_FLAG_HIDDEN);
  }

  char update[24];
  format_update_time(weather.updatedEpoch, update, sizeof(update));
  set_text(main_ui.updated, update);

  // ---- 逐小时 ----
  for (int i = 0; i < kHourlyHours; ++i) {
    HourlyRow& row = hourly_ui[i];
    if (i >= weather.hourlyCount) {
      set_text(row.time, "--:--");
      set_text(row.temp, "--°");
      set_text(row.pop, "--%");
      set_text(row.wind, "--");
      continue;
    }
    const HourlyPoint& p = weather.hourly[i];
    if (i == 0) {
      set_text(row.time, "现在");
    } else {
      const int hh = (weather.hourlyStartHour + i) % 24;
      snprintf(buf, sizeof(buf), "%02d:00", hh);
      set_text(row.time, buf);
    }
    set_icon_kind(row.icon, weather_kind_from_code(p.code, p.isDay != 0));
    snprintf(buf, sizeof(buf), "%.0f°", (double)(p.temp10 / 10.0f));
    set_text(row.temp, buf);
    snprintf(buf, sizeof(buf), "%u%%", (unsigned)p.pop);
    set_text(row.pop, buf);
    snprintf(buf, sizeof(buf), "%.1f", (double)(p.wind10 / 10.0f));
    set_text(row.wind, buf);
  }

  // ---- 逐日 ----
  for (int i = 0; i < kForecastDays; ++i) {
    DailyRow& row = daily_ui[i];
    if (i >= weather.dayCount) {
      set_text(row.date, "--/--");
      set_text(row.week, "--");
      set_text(row.temp, "--/--°");
      set_text(row.pop, "--%");
      continue;
    }
    const DailyForecast& day = weather.days[i];
    snprintf(buf, sizeof(buf), "%02u/%02u", (unsigned)day.month,
             (unsigned)day.mday);
    set_text(row.date, buf);
    if (i == 0) {
      set_text(row.week, "今天");
    } else if (i == 1) {
      set_text(row.week, "明天");
    } else {
      set_text(row.week, weekday_cn(day.weekday));
    }
    set_icon_kind(row.icon, weather_kind_from_code(day.code, true));
    snprintf(buf, sizeof(buf), "%.0f/%.0f°", (double)(day.tmin10 / 10.0f),
             (double)(day.tmax10 / 10.0f));
    set_text(row.temp, buf);
    snprintf(buf, sizeof(buf), "%u%%", (unsigned)day.pop);
    set_text(row.pop, buf);
  }

  // ---- 环境数据 ----
  // 格子窄，紫外线只显示数值；等级含义在“生活指数 / 防晒”里给出。
  if (isnan(weather.env.uv)) {
    set_text(env_ui[0].value, "--");
  } else {
    snprintf(buf, sizeof(buf), "%.1f", (double)weather.env.uv);
    set_text(env_ui[0].value, buf);
  }

  if (weather.dayCount > 0) {
    snprintf(buf, sizeof(buf), "%.1f",
             (double)(weather.days[0].uvMax10 / 10.0f));
    set_text(env_ui[1].value, buf);
  } else {
    set_text(env_ui[1].value, "--");
  }

  if (isnan(weather.humidity)) {
    set_text(env_ui[2].value, "--");
  } else {
    snprintf(buf, sizeof(buf), "%.0f%%", (double)weather.humidity);
    set_text(env_ui[2].value, buf);
  }

  if (isnan(weather.feels)) {
    set_text(env_ui[3].value, "--");
  } else {
    snprintf(buf, sizeof(buf), "%.0f°", (double)weather.feels);
    set_text(env_ui[3].value, buf);
  }

  if (isnan(weather.env.pressure)) {
    set_text(env_ui[4].value, "--");
  } else {
    snprintf(buf, sizeof(buf), "%.0f", (double)weather.env.pressure);
    set_text(env_ui[4].value, buf);
  }

  set_text(env_ui[5].value, wind_dir_cn(weather.env.windDir));

  if (isnan(weather.wind)) {
    set_text(env_ui[6].value, "--");
  } else {
    snprintf(buf, sizeof(buf), "%.1f", (double)weather.wind);
    set_text(env_ui[6].value, buf);
  }

  if (isnan(weather.env.gust)) {
    set_text(env_ui[7].value, "--");
  } else {
    snprintf(buf, sizeof(buf), "%.1f", (double)weather.env.gust);
    set_text(env_ui[7].value, buf);
  }

  if (isnan(weather.env.cloud)) {
    set_text(env_ui[8].value, "--");
  } else {
    snprintf(buf, sizeof(buf), "%.0f%%", (double)weather.env.cloud);
    set_text(env_ui[8].value, buf);
  }

  if (isnan(weather.env.visibility)) {
    set_text(env_ui[9].value, "--");
  } else {
    snprintf(buf, sizeof(buf), "%.0fkm",
             (double)(weather.env.visibility / 1000.0f));
    set_text(env_ui[9].value, buf);
  }

  if (weather.dayCount > 0) {
    format_clock_minutes(weather.days[0].sunriseMin, buf, sizeof(buf));
    set_text(env_ui[10].value, buf);
    format_clock_minutes(weather.days[0].sunsetMin, buf, sizeof(buf));
    set_text(env_ui[11].value, buf);
  } else {
    set_text(env_ui[10].value, "--:--");
    set_text(env_ui[11].value, "--:--");
  }

  // ---- 生活指数 ----
  for (int i = 0; i < kLifeCount; ++i) {
    if (i < weather.lifeCount) {
      set_text(life_ui[i].name, weather.life[i].name);
      set_text(life_ui[i].level, weather.life[i].level);
    } else {
      set_text(life_ui[i].name, "--");
      set_text(life_ui[i].level, "--");
    }
  }
}

void ui_update_sensor(const SensorData& sensor) {
  if (!sensor.valid) {
    set_text(main_ui.indoor, "室内 --");
    set_text(info_ui.temp, "未检测到");
    set_text(info_ui.humidity, "未检测到");
    return;
  }

  char buf[48];
  snprintf(buf, sizeof(buf), "室内 %.1f°C  %.0f%%", (double)sensor.temp,
           (double)sensor.humidity);
  set_text(main_ui.indoor, buf);

  snprintf(buf, sizeof(buf), "%.1f °C", (double)sensor.temp);
  set_text(info_ui.temp, buf);
  snprintf(buf, sizeof(buf), "%.1f %%", (double)sensor.humidity);
  set_text(info_ui.humidity, buf);
}

void ui_update_network(const NetInfo& net) {
  uint32_t dotColor = HEX_RED;
  if (net.configured && net.wifiConnected) {
    dotColor = (net.timeSynced && net.weatherOnline) ? HEX_GREEN : HEX_AMBER;
  }
  if (main_ui.dot) {
    lv_obj_set_style_bg_color(main_ui.dot, col(dotColor), 0);
  }

  char buf[96];
  if (!net.configured) {
    set_text(info_ui.wifi, "未配置");
    set_text(info_ui.ip, "--");
    set_text(info_ui.weather, "--");
  } else if (!net.wifiConnected) {
    set_text(info_ui.wifi, "未连接");
    set_text(info_ui.ip, "--");
    set_text(info_ui.weather, "离线");
  } else {
    snprintf(buf, sizeof(buf), "已连接 %d dBm", (int)net.rssi);
    set_text(info_ui.wifi, buf);
    set_text(info_ui.ip, net.ip[0] ? net.ip : "--");

    if (net.fetching) {
      set_text(info_ui.weather, "刷新中");
    } else if (net.weatherOnline) {
      set_text(info_ui.weather, "在线");
    } else {
      set_text(info_ui.weather, "离线");
    }
  }

  snprintf(buf, sizeof(buf), "%uKB / %uMB", (unsigned)(ESP.getFreeHeap() / 1024),
           (unsigned)(ESP.getPsramSize() / (1024UL * 1024UL)));
  set_text(info_ui.memory, buf);

  uint32_t statusColor = HEX_TEXT_FAINT;
  if (!net.configured) {
    set_text(info_ui.status, "请到设置里选择 WiFi");
    statusColor = HEX_RED;
  } else if (!net.wifiConnected) {
    set_text(info_ui.status, "WiFi 未连接，正在重试");
    statusColor = HEX_RED;
  } else if (!net.timeSynced) {
    set_text(info_ui.status, "正在同步时间...");
    statusColor = HEX_AMBER;
  } else if (net.fetching) {
    set_text(info_ui.status, "正在刷新天气...");
    statusColor = HEX_AMBER;
  } else if (!net.weatherOnline) {
    set_text(info_ui.status,
             net.lastError[0] ? net.lastError : "天气获取失败，稍后重试");
    statusColor = HEX_AMBER;
  } else {
    set_text(info_ui.status, "");
    statusColor = HEX_TEXT_FAINT;
  }
  lv_obj_set_style_text_color(info_ui.status, col(statusColor), 0);
}

void ui_goto_page(int page) {
  if (page < 0 || page >= kPageCount || page == current_page) return;
  const int old_page = current_page;
  current_page = page;
  lv_scr_load_anim(screens[current_page],
                   page > old_page ? LV_SCR_LOAD_ANIM_MOVE_LEFT
                                   : LV_SCR_LOAD_ANIM_MOVE_RIGHT,
                   180, 0, false);
  refresh_page_dots();
}

void ui_next_page() {
  ui_goto_page((current_page + 1) % kPageCount);
}

void ui_prev_page() {
  ui_goto_page((current_page + kPageCount - 1) % kPageCount);
}

int ui_current_page() {
  return current_page;
}
