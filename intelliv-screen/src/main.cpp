// intelliv-screen: ES3C35P touchscreen Intellivision controller.
// Task 1 smoke test: colour bands prove the QSPI panel driver.
#include <Arduino.h>
#include "pins.h"
#include <St77922Qspi.h>

static St77922Qspi lcd(PIN_LCD_CS, PIN_LCD_SCLK, PIN_LCD_D0, PIN_LCD_D1, PIN_LCD_D2, PIN_LCD_D3, PIN_LCD_BL);

void setup() {
  Serial.begin(115200);
  delay(1500);
  lcd.begin();
  lcd.setBacklight(100);
  const uint16_t bands[4] = {0xF800, 0x07E0, 0x001F, 0xFFFF};   // red, green, blue, white
  for (int i = 0; i < 4; i++) lcd.fillRect(0, i * 120, 320, 120, bands[i]);
  lcd.fillRect(0, 0, 320, 4, 0x0000);
  lcd.fillRect(0, 476, 320, 4, 0x0000);
  lcd.fillRect(0, 0, 4, 480, 0x0000);
  lcd.fillRect(316, 0, 4, 480, 0x0000);
  Serial.println("screen: init done");
}

void loop() { Serial.printf("[%lu ms] alive, PSRAM free %u\n", millis(), ESP.getFreePsram()); delay(1000); }
