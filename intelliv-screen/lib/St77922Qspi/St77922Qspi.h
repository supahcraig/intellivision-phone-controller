// ST77922 320x480 panel over QSPI, raw ESP-IDF spi_master.
//
// The chip takes register writes on ONE data line (opcode 0x02, address
// reg<<8) and pixel data on FOUR (opcode 0x32, address 0x003C00), which the
// stock Arduino graphics libraries cannot express, hence this driver. It is
// modelled on the vendor's Example_01 (github.com/ydedox/st77922).
//
// Pixels are RGB565 with the high byte first on the wire. Column addresses
// and widths must be multiples of 4; fillRect/blit round down to satisfy that.
#pragma once
#include <Arduino.h>
#include <driver/spi_master.h>

class St77922Qspi {
public:
  static constexpr uint16_t W = 320, H = 480;

  St77922Qspi(int cs, int sclk, int d0, int d1, int d2, int d3, int bl)
      : pinCs(cs), pinSclk(sclk), pinD0(d0), pinD1(d1), pinD2(d2), pinD3(d3), pinBl(bl) {}

  void begin();
  void setBacklight(uint8_t pct);
  void setWindow(uint16_t x, uint16_t y, uint16_t w, uint16_t h);
  // Stream pixels into the current window. Must be called once per window.
  void pushPixels(const uint16_t* bigEndianRgb565, size_t count);
  void fillRect(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t rgb565);
  void blit(uint16_t x, uint16_t y, uint16_t w, uint16_t h, const uint16_t* bigEndianRgb565);

  static inline uint16_t swap(uint16_t c) { return (uint16_t)((c >> 8) | (c << 8)); }

private:
  void writeReg(uint8_t reg, const uint8_t* data, uint8_t len);
  bool align(uint16_t& x, uint16_t& y, uint16_t& w, uint16_t& h) const;

  int pinCs, pinSclk, pinD0, pinD1, pinD2, pinD3, pinBl;
  spi_device_handle_t dev = nullptr;
  uint16_t* fillBuf = nullptr;   // one chunk of a solid colour, PSRAM
};
