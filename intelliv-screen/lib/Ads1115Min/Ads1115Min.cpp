#include "Ads1115Min.h"

bool Ads1115Min::present() {
  wire->beginTransmission(address);
  return wire->endTransmission() == 0;
}

int16_t Ads1115Min::readSingle(uint8_t ch) {
  // OS=1 start, MUX=100+ch (AINx vs GND), PGA=001 (+/-4.096 V), MODE=1 single,
  // DR=111 (860 SPS), comparator disabled.
  uint16_t cfg = 0x8000 | ((0x4 | (ch & 3)) << 12) | (0x1 << 9) | 0x0100 | (0x7 << 5) | 0x3;
  wire->beginTransmission(address);
  wire->write(0x01);
  wire->write(cfg >> 8);
  wire->write(cfg & 0xFF);
  if (wire->endTransmission() != 0) return 0;
  // Poll the OS bit (set when the conversion is done); give up after 5 ms.
  uint32_t t0 = micros();
  while (micros() - t0 < 5000) {
    wire->beginTransmission(address);
    wire->write(0x01);
    if (wire->endTransmission() != 0) return 0;
    if (wire->requestFrom(address, (uint8_t)2) == 2) {
      uint8_t hi = wire->read(); wire->read();
      if (hi & 0x80) break;
    }
  }
  wire->beginTransmission(address);
  wire->write(0x00);
  if (wire->endTransmission() != 0) return 0;
  if (wire->requestFrom(address, (uint8_t)2) != 2) return 0;
  uint8_t hi = wire->read(), lo = wire->read();
  return (int16_t)((hi << 8) | lo);
}
