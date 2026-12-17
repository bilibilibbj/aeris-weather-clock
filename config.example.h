#pragma once

// ============================================================
//  >>>>>>>>>>>>>  需要你修改的 5 个地方  <<<<<<<<<<<<<<
//  用法：把本文件复制为 config.h，再改成自己的 WiFi / 城市。
//  config.h 已加入 .gitignore，不会被提交（里面是 WiFi 密码）。
// ============================================================
#define WIFI_SSID       "YOUR_WIFI_SSID"
#define WIFI_PASSWORD   "YOUR_WIFI_PASSWORD"

// 城市中心坐标（示例：杭州）。可以到 open-meteo.com 搜索城市后取坐标。
#define WEATHER_LAT      30.2741
#define WEATHER_LON      120.1551
#define WEATHER_CITY     "杭州"

// 1 = 启动后用出口 IP 自动定位城市（覆盖上面的坐标与城市名，结果存 NVS）
// 0 = 固定使用上面的坐标
#define WEATHER_AUTO_LOCATE 1

// Open-Meteo 时区参数，/ 要写成 %2F
#define WEATHER_TZ       "Asia%2FShanghai"
// POSIX 时区串，中国没有夏令时；其他时区见 README
#define LOCAL_TZ         "CST-8"
// ============================================================

// 刷新间隔（分钟）
#define WEATHER_REFRESH_MIN   15
// 请求失败后的重试间隔（秒）
#define WEATHER_RETRY_SEC     60
// 传感器采样间隔（毫秒）
#define SENSOR_PERIOD_MS      5000
// SHT31 温度校准偏移：板子发热会让读数偏高，可在这里减 0.5~1.5
#define SENSOR_TEMP_OFFSET    0.0f
// 单次 HTTP 超时（毫秒）
#define HTTP_TIMEOUT_MS       12000

// 屏幕方向：1 = 横屏 320x240（推荐），3 = 横屏翻转
#define LCD_ROTATION          1
// 如果颜色反相（白色显示成黑色），改成 1
#define LCD_INVERT            0

// 电阻触摸 XPT2046
#define TOUCH_ENABLE          1
// 触摸模块 T_IRQ 没接时改成 0（改为轮询），T_IRQ 接线见 README
#define TOUCH_USE_IRQ         1

// NTP 服务器
#define NTP_SERVER_1 "ntp.aliyun.com"
#define NTP_SERVER_2 "ntp.tencent.com"
#define NTP_SERVER_3 "pool.ntp.org"

// 界面：版本号显示在启动日志里
#define FW_VERSION "2.5.0"

// 调试串口：每 UART_DEBUG_PERIOD_MS 把运行状态打印到 UART0。
// UART0 就是开发板上 CH343（USB-UART）那个 USB-C 口，和原生 USB 串口互不影响；
// 不想要这些调试输出就把 UART_DEBUG_LOG 改成 0。
#define UART_DEBUG_LOG 1
#define UART_DEBUG_PERIOD_MS 10000
