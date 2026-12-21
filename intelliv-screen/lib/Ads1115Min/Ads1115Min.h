// Minimal ADS1115: single-shot read of one single-ended channel.
#pragma once
#include <Arduino.h>
#include <Wire.h>

class Ads1115Min {
public:
  void begin(TwoWire& w, uint8_t addr) { wire = &w; address = addr; }
  // Channel 0..3 vs GND, +/-4.096 V, 860 SPS. Blocks until the conversion is
  // ready (about 1.2 ms). Returns the raw signed 16-bit result.
  int16_t readSingle(uint8_t ch);
  bool present();

private:
  TwoWire* wire = nullptr;
  uint8_t address = 0x48;
};
