// intelliv-screen: ES3C35P touchscreen Intellivision controller.
// Task 2 bench test: draw a white dot where the panel is touched.
#include <Arduino.h>
#include <Wire.h>
#include "pins.h"
#include <St77922Qspi.h>
#include <St77922Touch.h>

static St77922Qspi lcd(PIN_LCD_CS, PIN_LCD_SCLK, PIN_LCD_D0, PIN_LCD_D1, PIN_LCD_D2, PIN_LCD_D3, PIN_LCD_BL);
static St77922Touch touch;

void setup() {
  Serial.begin(115200);
  delay(1500);
  lcd.begin();
  lcd.setBacklight(100);
  lcd.fillRect(0, 0, 320, 480, 0x2104);   // dark grey
  Wire.begin(PIN_TOUCH_SDA, PIN_TOUCH_SCL, I2C_FREQ_HZ);
  touch.begin(Wire, PIN_TOUCH_RST, PIN_TOUCH_INT);
  Serial.printf("screen: init done; touch %s\n", touch.present() ? "present" : "NOT FOUND");
}

void loop() {
  static uint32_t lastPrint = 0, lastBeat = 0, events = 0;
  static uint8_t maxN = 0;
  TouchPoint pts[2];
  uint8_t n = touch.read(pts, 2);
  if (n) { events++; if (n > maxN) maxN = n; }
  for (uint8_t i = 0; i < n; i++) lcd.fillRect(pts[i].x & ~3, pts[i].y, 4, 4, 0xFFFF);
  uint32_t now = millis();
  if (n && now - lastPrint >= 100) {
    lastPrint = now;
    Serial.printf("touch n=%d  (%d,%d)", n, pts[0].x, pts[0].y);
    if (n > 1) Serial.printf("  (%d,%d)", pts[1].x, pts[1].y);
    Serial.println();
  }
  if (now - lastBeat >= 1000) {
    lastBeat = now;
    Serial.printf("[%lu ms] touch %s, events=%lu, max fingers=%d\n", now, touch.present() ? "ok" : "MISSING", events, maxN);
  }
  delay(2);
}
