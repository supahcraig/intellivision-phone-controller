// Capacitive touch block built into the ST77922 (ES3C35P boards), I2C 0x55.
//
// Not FT6x36-compatible: 16-bit big-endian register addresses, repeated-start
// reads. Register map (vendor esp_lcd_touch_st77922 / Launcher's driver):
//   0x0009  max touches (1 byte)
//   0x0010  info byte, bit 3 = a coordinate report is available
//   0x0014  report block, maxTouches x 7 bytes (verified on the bench, the
//           vendor struct is 7 bytes; some write-ups say 8):
//           [valid:1|rsvd:1|x_h:6] x_l y_h y_l area intensity rsvd
// The WHOLE block must be read in one transfer; a partial read leaves the
// controller returning the same stale point forever.
// Coordinates are panel-native portrait: x 0..319, y 0..479.
#pragma once
#include <Arduino.h>
#include <Wire.h>

struct TouchPoint { uint16_t x, y; };

class St77922Touch {
public:
  static constexpr uint8_t ADDR = 0x55;
  static constexpr uint8_t MAX_TOUCHES = 10;
  static constexpr uint8_t RECORD = 7;

  // Pulses RST (low 20 ms, high, wait 200 ms) and reads the max-touch count.
  void begin(TwoWire& w, int pinRst, int pinInt);
  // Fills out[] with up to max valid points and returns how many, or -1 when
  // the controller has no new report this poll (it flags one roughly every
  // 50 ms while a finger is down; -1 is "no change", NOT "no fingers").
  int read(TouchPoint* out, uint8_t max);
  bool present() const { return maxTouches > 0; }

private:
  bool readReg(uint16_t reg, uint8_t* buf, size_t len);
  TwoWire* wire = nullptr;
  int pinInt = -1;
  uint8_t maxTouches = 0;
  uint32_t lastPoll = 0;
};
