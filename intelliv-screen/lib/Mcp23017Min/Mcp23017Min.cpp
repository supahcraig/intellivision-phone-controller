#include "Mcp23017Min.h"

static const uint8_t IODIRA = 0x00, IODIRB = 0x01, GPPUA = 0x0C, GPPUB = 0x0D, GPIOA = 0x12, GPIOB = 0x13;

void Mcp23017Min::writeReg(uint8_t reg, uint8_t v) {
  wire->beginTransmission(address); wire->write(reg); wire->write(v); wire->endTransmission();
}
uint8_t Mcp23017Min::readReg(uint8_t reg) {
  wire->beginTransmission(address); wire->write(reg);
  if (wire->endTransmission() != 0) return 0xFF;
  if (wire->requestFrom(address, (uint8_t)1) != 1) return 0xFF;
  return wire->read();
}
bool Mcp23017Min::begin(TwoWire& w, uint8_t addr) {
  wire = &w; address = addr;
  wire->beginTransmission(address);
  if (wire->endTransmission() != 0) return false;
  writeReg(IODIRA, 0xFF);
  writeReg(IODIRB, 0xFF);
  return true;
}
void Mcp23017Min::setPullupsA(uint8_t mask) { writeReg(GPPUA, mask); }
void Mcp23017Min::setPullupsB(uint8_t mask) { writeReg(GPPUB, mask); }
uint8_t Mcp23017Min::readPullupsA() { return readReg(GPPUA); }
uint8_t Mcp23017Min::readA() { return readReg(GPIOA); }
uint8_t Mcp23017Min::readB() { return readReg(GPIOB); }
