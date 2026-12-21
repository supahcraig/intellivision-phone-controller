// intelliv-screen: ES3C35P touchscreen Intellivision controller.
// Task 3 bench test: touch dots plus thumbstick over ADS1115 / MCP23017.
#include <Arduino.h>
#include <Wire.h>
#include "pins.h"
#include <St77922Qspi.h>
#include <St77922Touch.h>
#include <Ads1115Min.h>
#include <Mcp23017Min.h>
#include <IntvLogic.h>

static St77922Qspi lcd(PIN_LCD_CS, PIN_LCD_SCLK, PIN_LCD_D0, PIN_LCD_D1, PIN_LCD_D2, PIN_LCD_D3, PIN_LCD_BL);
static St77922Touch touch;
static Ads1115Min ads;
static Mcp23017Min mcp;
static bool haveMcp = false;
static int centreX = intv::ADS_FULL_SCALE_3V3 / 2, centreY = intv::ADS_FULL_SCALE_3V3 / 2;

static int readAvg(uint8_t ch) {
  long sum = 0;
  for (int i = 0; i < 8; i++) sum += ads.readSingle(ch);
  return (int)(sum / 8);
}

void setup() {
  Serial.begin(115200);
  delay(1500);
  lcd.begin();
  lcd.setBacklight(100);
  lcd.fillRect(0, 0, 320, 480, 0x2104);
  Wire.begin(PIN_TOUCH_SDA, PIN_TOUCH_SCL, I2C_FREQ_HZ);
  touch.begin(Wire, PIN_TOUCH_RST, PIN_TOUCH_INT);
  ads.begin(Wire, I2C_ADDR_ADS);
  haveMcp = mcp.begin(Wire, I2C_ADDR_MCP);
  if (haveMcp) mcp.setPullupsA(0xFF);
  if (ads.present()) { centreX = readAvg(0); centreY = readAvg(1); }
  Serial.printf("screen: init done; touch %s, ADS %s (centre %d,%d), MCP %s\n",
                touch.present() ? "ok" : "MISSING", ads.present() ? "ok" : "MISSING", centreX, centreY,
                haveMcp ? "ok" : "MISSING");
}

void loop() {
  static uint32_t lastPrint = 0;
  TouchPoint pts[2];
  uint8_t n = touch.read(pts, 2);
  for (uint8_t i = 0; i < n; i++) lcd.fillRect(pts[i].x & ~3, pts[i].y, 4, 4, 0xFFFF);

  int x = ads.readSingle(0), y = ads.readSingle(1);
  bool pressed = haveMcp && !(mcp.readA() & 0x01);
  bool dead = intv::inDeadZone(x - centreX, y - centreY, intv::DEADZONE_ADS);
  int8_t rawAx = intv::axisValue(x, centreX, intv::ADS_FULL_SCALE_3V3, dead);
  int8_t rawAy = intv::axisValue(y, centreY, intv::ADS_FULL_SCALE_3V3, dead);
  int8_t ax, ay;
  intv::mapStick(rawAx, rawAy, STICK_ROTATION, ax, ay);   // HID: +X right, +Y down

  static int minX = 99999, maxX = -99999, minY = 99999, maxY = -99999, presses = 0;
  static bool wasPressed = false;
  static int8_t lastAx = 0, lastAy = 0;    // most recent non-zero axis values
  if (x < minX) minX = x; if (x > maxX) maxX = x; if (y < minY) minY = y; if (y > maxY) maxY = y;
  if (pressed && !wasPressed) presses++;
  wasPressed = pressed;
  if (ax || ay) { lastAx = ax; lastAy = ay; }
  uint32_t now = millis();
  if (now - lastPrint >= 500) {
    lastPrint = now;
    Serial.printf("[%6lu ms] X=%5d Y=%5d SW=%-7s axis=(%4d,%4d) lastMoved=(%4d,%4d) Xrange=%d..%d Yrange=%d..%d presses=%d touch=%d\n",
                  now, x, y, pressed ? "PRESSED" : "up", ax, ay, lastAx, lastAy, minX, maxX, minY, maxY, presses, n);
  }
  delay(2);
}
