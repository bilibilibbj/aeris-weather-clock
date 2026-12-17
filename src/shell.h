#pragma once

#include <Arduino.h>

#include "touch.h"

enum ShellApp : uint8_t {
  SHELL_APP_WEATHER = 0,
  SHELL_APP_SETTINGS,
  SHELL_APP_HWMON,
  SHELL_APP_ABOUT,
  SHELL_APP_COUNT
};

// 桌面外壳：应用中心、控制中心、设置、硬件监控（占位）、关于。
void shell_init();
void shell_loop();

// 处理一次滑动手势；返回 true 表示已被外壳消费（天气应用不用再翻页）。
bool shell_handle_swipe(TouchService::Swipe swipe, int16_t startX,
                        int16_t startY);

// 当前是否停留在天气应用（决定按键短按是翻天气页还是回到应用中心）。
bool shell_in_weather();
void shell_button_short();

// 由 main.cpp 实现：请求重新做一次 IP 定位
void app_request_relocate();

// UART0 调试命令：w=天气 a=应用 s=设置 h=硬件监控 b=关于 c=控制中心 n=扫描WiFi
// 只有在 config.h 打开 UART_DEBUG_LOG 时才会被调用。
void shell_uart_command(char c);
