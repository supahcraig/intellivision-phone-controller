// Every pin and bus address of the ES3C35P controller build, in one place.
#pragma once

// ST77922 panel, QSPI on SPI2 (FSPI IOMUX pins; the driver requires IOMUX).
#define PIN_LCD_CS    10
#define PIN_LCD_SCLK  12
#define PIN_LCD_D0    11
#define PIN_LCD_D1    13
#define PIN_LCD_D2    14
#define PIN_LCD_D3    9
#define PIN_LCD_BL    41   // backlight, active high, PWM

// Touch block inside the ST77922, on the board's I2C bus (shared with the
// ES8311 codec at 0x18 and the external MCP23017 / ADS1115).
#define PIN_TOUCH_SDA 38
#define PIN_TOUCH_SCL 39
#define PIN_TOUCH_RST 48   // idles low; the touch block answers only after a pulse
#define PIN_TOUCH_INT 47   // active-low hint

#define PIN_RGB_LED   40   // single WS2812
#define PIN_BOOT_BTN  0

#define I2C_ADDR_TOUCH 0x55
#define I2C_ADDR_MCP   0x27   // Waveshare MCP23017 board, fixed on the board
#define I2C_ADDR_ADS   0x48   // ADS1115, ADDR to GND
#define I2C_FREQ_HZ    400000

// Thumbstick mounting (see intv::StickRotation): 0, 90, 180 or 270. Pick the
// one that makes stick-up read as HID -Y. The first bench layout was ROT_90;
// the module was then turned around, so the current build is ROT_270.
#define STICK_ROTATION intv::STICK_ROT_270

// Screen layout (portrait 320x480): card area on top, side-button strip below.
#define SCREEN_W      320
#define SCREEN_H      480
#define CARD_AREA_H   400
#define SIDE_STRIP_Y  400
