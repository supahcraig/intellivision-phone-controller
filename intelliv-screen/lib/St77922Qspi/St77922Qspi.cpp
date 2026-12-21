#include "St77922Qspi.h"
#include <string.h>

// Pixels per SPI transaction (vendor value). Each is 2 bytes.
static const size_t CHUNK = 0x4000;

struct InitCmd { uint8_t cmd; uint8_t data[16]; uint8_t len; uint16_t delayMs; };

// Vendor init table (ydedox/st77922 Example_01 Simple_test.ino), generated
// verbatim from the active st77922_lcd_init[]; do not edit by hand.
static const InitCmd INIT[] = {
    {0xF1, {0x00}, 1, 0},
    {0x60, {0x00, 0x00, 0x00}, 3, 0},
    {0x65, {0x80}, 1, 0},
    {0x79, {0x06}, 1, 0},
    {0x7B, {0x00, 0x08, 0x08}, 3, 0},
    {0x80, {0x55, 0x62, 0x2F, 0x17, 0xF0, 0x52, 0x70, 0xD2, 0x52, 0x62, 0xEA}, 11, 0},
    {0x81, {0x26, 0x52, 0x72, 0x27}, 4, 0},
    {0x84, {0x92, 0x25}, 2, 0},
    {0x87, {0x10, 0x10, 0x58, 0x00, 0x02, 0x3A}, 6, 0},
    {0x88, {0x00, 0x00, 0x2C, 0x10, 0x04, 0x00, 0x00, 0x00, 0x01, 0x01, 0x01, 0x01, 0x01, 0x00, 0x06}, 15, 0},
    {0x89, {0x00, 0x00, 0x00}, 3, 0},
    {0x8A, {0x13, 0x00, 0x2C, 0x00, 0x00, 0x2C, 0x10, 0x10, 0x00, 0x3E, 0x19}, 11, 0},
    {0x8B, {0x15, 0xB1, 0xB1, 0x44, 0x96, 0x2C, 0x10, 0x97, 0x8E}, 9, 0},
    {0x8C, {0x1D, 0xB1, 0xB1, 0x44, 0x96, 0x2C, 0x10, 0x50, 0x0F, 0x01, 0xC5, 0x12, 0x09}, 13, 0},
    {0x8D, {0x0C}, 1, 0},
    {0x8E, {0x33, 0x01, 0x0C, 0x13, 0x01, 0x01}, 6, 0},
    {0xB3, {0x00, 0x30}, 2, 0},
    {0xF1, {0x00}, 1, 0},
    {0x71, {0xC0}, 1, 0},
    {0xBE, {0x1E, 0x00, 0x9D}, 3, 0},
    {0x70, {0x01, 0xA6, 0x11, 0x40, 0xE0, 0x00, 0x11, 0x60, 0x11, 0x00, 0x00, 0x1A}, 12, 0},
    {0x90, {0x04, 0x04, 0x55, 0x74, 0x00, 0x40, 0x43, 0x2D, 0x2D}, 9, 0},
    {0x91, {0x04, 0x04, 0x55, 0x75, 0x00, 0x40, 0x42, 0x2D, 0x2D}, 9, 0},
    {0x92, {0x04, 0x44, 0x55, 0xC0, 0x06, 0x00, 0x07, 0x05, 0x90, 0x2D}, 10, 0},
    {0x93, {0x04, 0x43, 0x11, 0x00, 0x00, 0x00, 0x00, 0x05, 0x90, 0x2D}, 10, 0},
    {0x94, {0x00, 0x00, 0x00, 0x00, 0x00, 0x00}, 6, 0},
    {0x95, {0x96, 0x16, 0x00, 0x00, 0xFF}, 5, 0},
    {0x96, {0x44, 0x53, 0x03, 0x12, 0x23, 0x24, 0x06, 0x05, 0x9A, 0x2D, 0x00, 0x44}, 12, 0},
    {0x97, {0x44, 0x53, 0x47, 0x56, 0x20, 0x20, 0x02, 0x01, 0x9A, 0x2D, 0x00, 0x44}, 12, 0},
    {0xBA, {0x55, 0x9A, 0x2D, 0x9A, 0x2D}, 5, 0},
    {0x9A, {0x40, 0x00, 0x06, 0x00, 0x00, 0x00, 0x00}, 7, 0},
    {0x9B, {0x00, 0x00, 0x06, 0x00, 0x00, 0x00, 0x00}, 7, 0},
    {0x9C, {0x5C, 0x12, 0x00, 0x00, 0x10, 0x12, 0x00, 0x00, 0x10, 0x02, 0x00, 0x00, 0x00}, 13, 0},
    {0x9D, {0x8A, 0x51, 0x00, 0x00, 0x00, 0x80, 0x1E, 0x01}, 8, 0},
    {0x9E, {0x51, 0x00, 0x00, 0x00, 0x80, 0x1E, 0x01}, 7, 0},
    {0xB4, {0x1D, 0x1C, 0x1E, 0x0B, 0x14, 0x02, 0x13, 0x09, 0x1E, 0x00, 0x1E, 0x10}, 12, 0},
    {0xB5, {0x1D, 0x1C, 0x1E, 0x0A, 0x15, 0x03, 0x11, 0x08, 0x1E, 0x01, 0x1E, 0x12}, 12, 0},
    {0xB6, {0x77, 0x77, 0x00, 0x0A, 0xFF, 0x0A, 0xFF}, 7, 0},
    {0x86, {0xC6, 0x04, 0xB1, 0x02, 0x58, 0x12, 0x58, 0x0C, 0x13, 0x01, 0xA5, 0x00, 0xA5, 0xA5}, 14, 0},
    {0xB7, {0x07, 0x0A, 0x0E, 0x06, 0x05, 0x03, 0x2B, 0x03, 0x03, 0x42, 0x07, 0x10, 0x10, 0x2E, 0x3F, 0x0D}, 16, 0},
    {0xB8, {0x07, 0x0A, 0x0D, 0x05, 0x05, 0x02, 0x2B, 0x02, 0x03, 0x42, 0x06, 0x10, 0x0F, 0x2E, 0x3F, 0x0D}, 16, 0},
    {0xB9, {0x23, 0x23}, 2, 0},
    {0xBF, {0x10, 0x14, 0x14, 0x0B, 0x0B, 0x0B}, 6, 0},
    {0xF2, {0x00}, 1, 0},
    {0x73, {0x04, 0xDA, 0x12, 0x54, 0x47}, 5, 0},
    {0x77, {0x6B, 0x5B, 0xFD, 0xC3, 0xC5}, 5, 0},
    {0x7A, {0x15, 0x27}, 2, 0},
    {0x7B, {0x04, 0x57}, 2, 0},
    {0x7E, {0x01, 0x0E}, 2, 0},
    {0xBF, {0x36}, 1, 0},
    {0xE3, {0x40, 0x40}, 2, 0},
    {0xF0, {0x00}, 1, 0},
    {0xD0, {0x00}, 1, 0},
    {0x2A, {0x00, 0x00, 0x01, 0x3F}, 4, 0},
    {0x2B, {0x00, 0x00, 0x01, 0xDF}, 4, 0},
    {0x21, {0}, 0, 0},
    {0x11, {0}, 0, 120},
    {0x29, {0}, 0, 0},
    {0x2C, {0}, 0, 0},
    {0x3A, {0x01}, 1, 0},
    {0x36, {0x00}, 1, 0},
    {0x35, {0x01}, 1, 20},
};

void St77922Qspi::writeReg(uint8_t reg, const uint8_t* data, uint8_t len) {
  spi_transaction_ext_t t;
  memset(&t, 0, sizeof(t));
  t.base.flags = SPI_TRANS_VARIABLE_CMD | SPI_TRANS_VARIABLE_ADDR;
  t.base.cmd = 0x02;
  t.base.addr = (uint32_t)reg << 8;
  t.command_bits = 8;
  t.address_bits = 24;
  t.base.tx_buffer = len ? data : nullptr;
  t.base.length = 8u * len;
  digitalWrite(pinCs, LOW);
  spi_device_polling_transmit(dev, (spi_transaction_t*)&t);
  digitalWrite(pinCs, HIGH);
}

void St77922Qspi::begin() {
  pinMode(pinCs, OUTPUT);
  digitalWrite(pinCs, HIGH);
  pinMode(pinBl, OUTPUT);
  digitalWrite(pinBl, HIGH);

  spi_bus_config_t bus = {};
  bus.data0_io_num = pinD0;
  bus.data1_io_num = pinD1;
  bus.sclk_io_num = pinSclk;
  bus.data2_io_num = pinD2;
  bus.data3_io_num = pinD3;
  bus.max_transfer_sz = (int)(CHUNK * 2 + 8);
  bus.flags = SPICOMMON_BUSFLAG_MASTER | SPICOMMON_BUSFLAG_IOMUX_PINS | SPICOMMON_BUSFLAG_QUAD;
  ESP_ERROR_CHECK(spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO));

  spi_device_interface_config_t cfg = {};
  cfg.command_bits = 0;
  cfg.address_bits = 0;
  cfg.mode = 0;
  cfg.clock_speed_hz = 80000000;
  cfg.spics_io_num = -1;            // CS is driven by hand so a burst can span transactions
  cfg.flags = SPI_DEVICE_HALFDUPLEX;
  cfg.queue_size = 17;
  ESP_ERROR_CHECK(spi_bus_add_device(SPI2_HOST, &cfg, &dev));

  for (const InitCmd& c : INIT) {
    writeReg(c.cmd, c.data, c.len);
    if (c.delayMs) delay(c.delayMs);
  }
  fillBuf = (uint16_t*)heap_caps_malloc(CHUNK * 2, MALLOC_CAP_SPIRAM | MALLOC_CAP_DMA);
  if (!fillBuf) fillBuf = (uint16_t*)heap_caps_malloc(CHUNK * 2, MALLOC_CAP_DMA);
  fillRect(0, 0, W, H, 0x0000);
}

void St77922Qspi::setBacklight(uint8_t pct) {
  static bool attached = false;
  if (!attached) { ledcSetup(0, 5000, 8); ledcAttachPin(pinBl, 0); attached = true; }
  ledcWrite(0, (uint32_t)constrain(pct, 0, 100) * 255 / 100);
}

void St77922Qspi::setWindow(uint16_t x, uint16_t y, uint16_t w, uint16_t h) {
  uint16_t x1 = x + w - 1, y1 = y + h - 1;
  uint8_t cx[4] = {(uint8_t)(x >> 8), (uint8_t)x, (uint8_t)(x1 >> 8), (uint8_t)x1};
  uint8_t cy[4] = {(uint8_t)(y >> 8), (uint8_t)y, (uint8_t)(y1 >> 8), (uint8_t)y1};
  writeReg(0x2A, cx, 4);
  writeReg(0x2B, cy, 4);
}

void St77922Qspi::pushPixels(const uint16_t* px, size_t count) {
  spi_transaction_ext_t t;
  memset(&t, 0, sizeof(t));
  bool first = true;
  digitalWrite(pinCs, LOW);
  while (count > 0) {
    size_t n = count > CHUNK ? CHUNK : count;
    if (first) {
      t.base.flags = SPI_TRANS_MODE_QIO | SPI_TRANS_VARIABLE_CMD | SPI_TRANS_VARIABLE_ADDR;
      t.base.cmd = 0x32;
      t.base.addr = 0x003C00;
      t.command_bits = 8;
      t.address_bits = 24;
      first = false;
    } else {
      // Continuation inside the same CS-low burst: no opcode, no address.
      t.base.flags = SPI_TRANS_MODE_QIO | SPI_TRANS_VARIABLE_CMD | SPI_TRANS_VARIABLE_ADDR | SPI_TRANS_VARIABLE_DUMMY;
      t.command_bits = 0;
      t.address_bits = 0;
      t.dummy_bits = 0;
    }
    t.base.tx_buffer = px;
    t.base.length = n * 16;
    spi_device_polling_transmit(dev, (spi_transaction_t*)&t);
    px += n;
    count -= n;
  }
  digitalWrite(pinCs, HIGH);
}

bool St77922Qspi::align(uint16_t& x, uint16_t& y, uint16_t& w, uint16_t& h) const {
  if (x >= W || y >= H) return false;
  if (x + w > W) w = W - x;
  if (y + h > H) h = H - y;
  if (x % 4) { w += x % 4; x -= x % 4; }
  if (w % 4) w += 4 - (w % 4);          // grow so every requested pixel is covered
  if (x + w > W) w = W - x;
  return w > 0 && h > 0;
}

void St77922Qspi::fillRect(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t rgb565) {
  if (!align(x, y, w, h) || !fillBuf) return;
  size_t total = (size_t)w * h, n = total > CHUNK ? CHUNK : total;
  uint16_t c = swap(rgb565);
  for (size_t i = 0; i < n; i++) fillBuf[i] = c;
  setWindow(x, y, w, h);
  // pushPixels streams one buffer; reuse the same chunk for the whole area.
  spi_transaction_ext_t t;
  memset(&t, 0, sizeof(t));
  bool first = true;
  digitalWrite(pinCs, LOW);
  while (total > 0) {
    size_t k = total > CHUNK ? CHUNK : total;
    if (first) {
      t.base.flags = SPI_TRANS_MODE_QIO | SPI_TRANS_VARIABLE_CMD | SPI_TRANS_VARIABLE_ADDR;
      t.base.cmd = 0x32; t.base.addr = 0x003C00; t.command_bits = 8; t.address_bits = 24;
      first = false;
    } else {
      t.base.flags = SPI_TRANS_MODE_QIO | SPI_TRANS_VARIABLE_CMD | SPI_TRANS_VARIABLE_ADDR | SPI_TRANS_VARIABLE_DUMMY;
      t.command_bits = 0; t.address_bits = 0; t.dummy_bits = 0;
    }
    t.base.tx_buffer = fillBuf;
    t.base.length = k * 16;
    spi_device_polling_transmit(dev, (spi_transaction_t*)&t);
    total -= k;
  }
  digitalWrite(pinCs, HIGH);
}

void St77922Qspi::blit(uint16_t x, uint16_t y, uint16_t w, uint16_t h, const uint16_t* px) {
  // Caller guarantees x and w are multiples of 4 (the layout code keeps them so).
  if (x >= W || y >= H || (x % 4) || (w % 4)) return;
  if (x + w > W || y + h > H) return;
  setWindow(x, y, w, h);
  pushPixels(px, (size_t)w * h);
}
