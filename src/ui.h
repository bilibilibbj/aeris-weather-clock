#pragma once

#include <time.h>

#include "app_data.h"

void ui_init();
void ui_show_main();
void ui_show_calibration();
void ui_show_calibration_error();
void ui_update_calibration(uint8_t step);
void ui_update_time(const struct tm* timeinfo, bool valid);
void ui_update_weather(const WeatherData& weather);
void ui_update_sensor(const SensorData& sensor);
void ui_update_network(const NetInfo& net);
void ui_next_page();
void ui_prev_page();
void ui_goto_page(int page);
int ui_current_page();
void ui_set_refresh_callback(void (*cb)());
void ui_set_calibrate_callback(void (*cb)());
