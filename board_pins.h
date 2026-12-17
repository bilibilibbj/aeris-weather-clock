#pragma once

// ============================================================
//  AERIS / ESP32-S3-N16R8 pin map
//
//  Board silkscreen (left side, top -> bottom):
//    3V3 3V3 RST 4 5 6 7 15 16 17 18 8 3 46 9 10 11 12 13 14 5Vin GND
//
//  NOTE: the pin is labelled 5Vin on this clone, not 5V.  It is the board's
//  5 V rail (USB-C VBUS) and is used to feed the display VCC.  It is NOT a
//  GPIO.  Do not inject external 5 V into 5Vin while USB is plugged in.
//  Board silkscreen (right side, top -> bottom):
//    GND TX RX 1 2 42 41 40 39 38 37 36 35 0 45 48 47 21 20 19
//
//  N16R8 uses octal PSRAM on GPIO35..37.  Never use those here.
//  GPIO19/20 are native USB.  GPIO43/44 are UART0.  Leave them alone.
//  GPIO0/3/45/46 are strapping pins.  Avoid them in this design.
// ============================================================

// ---- 2.8" ILI9341, SPI2 (HSPI) ----
#define PIN_LCD_SCK   12
#define PIN_LCD_MOSI  11
#define PIN_LCD_MISO  13   // not used, kept for completeness
#define PIN_LCD_CS    10
#define PIN_LCD_DC     9
#define PIN_LCD_RST    8
// Backlight is tied to 3V3 on purpose (safe for modules without a
// backlight transistor).  GPIO7 is left free for a future dimming mod.

// ---- I2C: SHT31-D indoor sensor ----
#define PIN_I2C_SDA    4
#define PIN_I2C_SCL    5
#define SHT31_ADDR  0x44

// ---- User button: short press = next page, long press = refresh ----
#define PIN_BUTTON     6
#define BUTTON_ACTIVE_LOW 1

// ---- XPT2046 resistive touch, dedicated bit-banged SPI ----
// The touch header is separate from the display SPI header on common
// 2.8" ILI9341 touch modules.  Keep it on its own pins so the display
// bus stays untouched.
#define PIN_TOUCH_CLK  16
#define PIN_TOUCH_CS    7
#define PIN_TOUCH_DIN  17
#define PIN_TOUCH_DO   18
#define PIN_TOUCH_IRQ  15

// ---- Free expansion pins on the header ----
// GPIO21 is unused by this build.
