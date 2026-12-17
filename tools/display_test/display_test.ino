// Minimal ILI9341 bring-up test.  No LVGL, no WiFi, no touch.
// Serial: 115200.  Screen should cycle red -> green -> blue -> white -> black.
#include <Arduino.h>
#include <Arduino_GFX_Library.h>

static const int PIN_DC = 9;
static const int PIN_CS = 10;
static const int PIN_SCK = 12;
static const int PIN_MOSI = 11;
static const int PIN_MISO = 13;
static const int PIN_RST = 8;

Arduino_DataBus *bus =
    new Arduino_ESP32SPI(PIN_DC, PIN_CS, PIN_SCK, PIN_MOSI, PIN_MISO);
Arduino_GFX *gfx = new Arduino_ILI9341(bus, PIN_RST, 1, false);

void setup() {
  Serial.begin(115200);
  delay(800);
  Serial.println();
  Serial.println("[test] ILI9341 bring-up");

  bool ok = gfx->begin(20000000);
  Serial.printf("[test] begin(20MHz)=%d\n", ok);
  gfx->invertDisplay(false);

  const uint16_t colors[] = {RED, GREEN, BLUE, WHITE, BLACK};
  const char *names[] = {"RED", "GREEN", "BLUE", "WHITE", "BLACK"};
  for (int pass = 0; pass < 2; ++pass) {
    for (int i = 0; i < 5; ++i) {
      gfx->fillScreen(colors[i]);
      Serial.printf("[test] fill %s\n", names[i]);
      delay(1200);
    }
  }
  Serial.println("[test] done");
}

void loop() { delay(1000); }
