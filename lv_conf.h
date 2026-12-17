#pragma once

#define LV_CONF_H 1

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

#define LV_CONF_SKIP 0
#define LV_COLOR_DEPTH 16
#define LV_COLOR_16_SWAP 0

#define LV_MEM_CUSTOM 0
// LVGL 的堆放到 8MB PSRAM（N16R8 一直闲置的那块），把内部 RAM 留给 WiFi/TLS。
// 内存池仍然由 LVGL 自带 tlsf 管理，lv_mem_monitor 可正常统计。
#define LV_MEM_POOL_INCLUDE <esp32-hal-psram.h>
#define LV_MEM_POOL_ALLOC(size) ps_malloc(size)
#define LV_MEM_SIZE (384U * 1024U)
#define LV_MEM_BUF_MAX_NUM 16

// 设置页 WiFi 密码输入需要键盘 / 输入框 / 按键矩阵
#define LV_USE_TEXTAREA 1
#define LV_USE_KEYBOARD 1
#define LV_USE_BTNMATRIX 1

#define LV_DISP_DEF_REFR_PERIOD 25
#define LV_INDEV_DEF_READ_PERIOD 30

#define LV_DPI_DEF 130

#define LV_USE_LOG 0
#define LV_USE_ASSERT_NULL 1
#define LV_USE_ASSERT_MALLOC 1

#define LV_USE_FLEX 1
#define LV_USE_GRID 1
#define LV_USE_ANIMIMG 0
#define LV_USE_CANVAS 0

#define LV_FONT_MONTSERRAT_12 0
#define LV_FONT_MONTSERRAT_14 1
#define LV_FONT_MONTSERRAT_16 0
#define LV_FONT_MONTSERRAT_18 0
#define LV_FONT_MONTSERRAT_20 0
#define LV_FONT_MONTSERRAT_22 0
#define LV_FONT_MONTSERRAT_24 0
#define LV_FONT_MONTSERRAT_28 0
#define LV_FONT_MONTSERRAT_32 0
#define LV_FONT_MONTSERRAT_36 0
#define LV_FONT_MONTSERRAT_40 0
#define LV_FONT_MONTSERRAT_44 0
#define LV_FONT_MONTSERRAT_48 0
#define LV_FONT_DEFAULT &lv_font_montserrat_14

#define LV_USE_THEME_DEFAULT 1
#define LV_THEME_DEFAULT_DARK 1
#define LV_THEME_DEFAULT_GROW 0
#define LV_THEME_DEFAULT_TRANSITION_TIME 120

#define LV_USE_PERF_MONITOR 0
#define LV_USE_MEM_MONITOR 0

#ifdef __cplusplus
}
#endif
