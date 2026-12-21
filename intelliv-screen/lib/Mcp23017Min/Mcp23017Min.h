// Minimal MCP23017 (BANK=0 register map): all pins inputs, optional pull-ups.
#pragma once
#include <Arduino.h>
#include <Wire.h>

class Mcp23017Min {
public:
  bool begin(TwoWire& w, uint8_t addr);     // false if the chip does not answer
  void setPullupsA(uint8_t mask);
  void setPullupsB(uint8_t mask);
  uint8_t readPullupsA();                   // GPPUA as the chip holds it (0xFF on bus error)
  uint8_t readA();                          // GPIOA, bit n = PAn (1 = high)
  uint8_t readB();

private:
  void writeReg(uint8_t reg, uint8_t v);
  uint8_t readReg(uint8_t reg);
  TwoWire* wire = nullptr;
  uint8_t address = 0x27;
};
