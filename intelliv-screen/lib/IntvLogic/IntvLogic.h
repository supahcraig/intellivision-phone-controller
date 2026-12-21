// Pure controller logic, no Arduino dependencies, so it runs under the native
// Unity tests (pio test -e native) as well as on the ESP32-S3.
#pragma once
#include <stdint.h>
#include <stddef.h>

namespace intv {

// ADS1115 at +/-4.096 V full scale: 3.3 V reads 3.3/4.096*32767 = 26400.
constexpr int ADS_FULL_SCALE_3V3 = 26400;
// Same feel as the 12-bit DevKit firmware's radius of 150 counts out of 4095.
constexpr int DEADZONE_ADS = 150 * ADS_FULL_SCALE_3V3 / 4095;   // 967

inline bool inDeadZone(int dx, int dy, int radius) {
  return (long)dx * dx + (long)dy * dy < (long)radius * radius;
}

// Map one axis to -127..127: 0 inside the dead zone, otherwise scaled from
// the centre to the rail on that side so full travel reaches +/-127.
inline int8_t axisValue(int raw, int centre, int railHigh, bool deadZone) {
  if (deadZone) return 0;
  int d = raw - centre;
  int range = d >= 0 ? (railHigh - centre) : centre;
  if (range <= 0) return 0;
  long out = ((long)d * 127 + (d >= 0 ? range / 2 : -range / 2)) / range;
  if (out > 127) out = 127;
  if (out < -127) out = -127;
  return (int8_t)out;
}

// How the thumbstick module is mounted relative to the screen.
// STICK_ROT_0: raw +X is screen-right, raw +Y is screen-down.
// STICK_ROT_90: raw +X is screen-up, raw +Y is screen-right (the bench layout).
enum StickRotation { STICK_ROT_0 = 0, STICK_ROT_90 = 1 };

inline void mapStick(int8_t rawX, int8_t rawY, StickRotation rot, int8_t& hidX, int8_t& hidY) {
  if (rot == STICK_ROT_90) { hidX = rawY; hidY = (int8_t)(rawX == -128 ? 127 : -rawX); }
  else { hidX = rawX; hidY = rawY; }
}

}  // namespace intv
