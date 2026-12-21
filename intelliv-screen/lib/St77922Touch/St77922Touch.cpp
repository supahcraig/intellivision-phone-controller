#include "St77922Touch.h"

static const uint16_t REG_MAX_TOUCHES = 0x0009;
static const uint16_t REG_INFO = 0x0010;
static const uint16_t REG_REPORT = 0x0014;
static const uint8_t INFO_WITH_COORD = 0x08;
static const uint8_t REPORT_VALID = 0x80;

bool St77922Touch::readReg(uint16_t reg, uint8_t* buf, size_t len) {
  wire->beginTransmission(ADDR);
  wire->write((uint8_t)(reg >> 8));
  wire->write((uint8_t)(reg & 0xFF));
  if (wire->endTransmission(false) != 0) return false;   // repeated start
  if (wire->requestFrom((uint8_t)ADDR, len) < len) return false;
  for (size_t i = 0; i < len; i++) buf[i] = (uint8_t)wire->read();
  return true;
}

void St77922Touch::begin(TwoWire& w, int pinRst, int irq) {
  wire = &w;
  pinInt = irq;
  if (pinInt >= 0) pinMode(pinInt, INPUT_PULLUP);
  pinMode(pinRst, OUTPUT);
  digitalWrite(pinRst, LOW);
  delay(20);
  digitalWrite(pinRst, HIGH);
  delay(200);
  uint8_t n = 0;
  if (readReg(REG_MAX_TOUCHES, &n, 1) && n > 0) maxTouches = n > MAX_TOUCHES ? MAX_TOUCHES : n;
}

uint8_t St77922Touch::read(TouchPoint* out, uint8_t max) {
  if (!maxTouches || !max) return 0;
  uint32_t now = millis();
  if (pinInt >= 0 && digitalRead(pinInt) == HIGH && now - lastPoll < 8) return 0;
  lastPoll = now;

  uint8_t info = 0;
  if (!readReg(REG_INFO, &info, 1) || !(info & INFO_WITH_COORD)) return 0;
  uint8_t r[MAX_TOUCHES * RECORD];
  if (!readReg(REG_REPORT, r, (size_t)maxTouches * RECORD)) return 0;   // always the full block
  uint8_t n = 0;
  for (uint8_t i = 0; i < maxTouches && n < max; i++) {
    const uint8_t* p = r + i * RECORD;
    if (!(p[0] & REPORT_VALID)) continue;
    out[n].x = (uint16_t)(((p[0] & 0x3F) << 8) | p[1]);
    out[n].y = (uint16_t)((p[2] << 8) | p[3]);
    n++;
  }
  return n;
}
