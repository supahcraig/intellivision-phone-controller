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
// STICK_ROT_0:   raw +X is screen-right, raw +Y is screen-down.
// STICK_ROT_90:  raw +X is screen-up,    raw +Y is screen-right.
// STICK_ROT_180: raw +X is screen-left,  raw +Y is screen-up.
// STICK_ROT_270: raw +X is screen-down,  raw +Y is screen-left.
// Each step is the module turned a further 90 deg clockwise as seen from the front.
enum StickRotation { STICK_ROT_0 = 0, STICK_ROT_90 = 1, STICK_ROT_180 = 2, STICK_ROT_270 = 3 };

inline int8_t negAxis(int8_t v) { return (int8_t)(v == -128 ? 127 : -v); }

inline void mapStick(int8_t rawX, int8_t rawY, StickRotation rot, int8_t& hidX, int8_t& hidY) {
  switch (rot) {
    case STICK_ROT_90:  hidX = rawY;          hidY = negAxis(rawX); break;
    case STICK_ROT_180: hidX = negAxis(rawX); hidY = negAxis(rawY); break;
    case STICK_ROT_270: hidX = negAxis(rawY); hidY = rawX;          break;
    default:            hidX = rawX;          hidY = rawY;          break;
  }
}

// ---------------------------------------------------------------------------
// Touch keypad: a 3x4 grid of keys over the overlay card, plus three side
// button zones in the strip below the card area.

constexpr int SCREEN_W_PX = 320;
constexpr int SIDE_STRIP_Y_PX = 400;

struct Grid { float cols[4]; float rows[5]; };   // fractions of the card, outer edges 0 and 1
struct Rect { int x, y, w, h; };                 // where the card is drawn on screen
struct TouchPointLite { int x, y; };

// Button index for a keypad touch: 0..11 row-major (1 2 3 / 4 5 6 / 7 8 9 /
// Clear 0 Enter), -1 outside the card. A point exactly on a shared edge
// belongs to the lower-index cell; the right/bottom outer edges are outside.
inline int keypadHit(const Grid& g, const Rect& card, int tx, int ty) {
  if (card.w <= 0 || card.h <= 0) return -1;
  float fx = (float)(tx - card.x) / card.w, fy = (float)(ty - card.y) / card.h;
  if (fx < g.cols[0] || fx >= g.cols[3] || fy < g.rows[0] || fy >= g.rows[4]) return -1;
  int col = fx <= g.cols[1] ? 0 : (fx <= g.cols[2] ? 1 : 2);
  int row = fy <= g.rows[1] ? 0 : (fy <= g.rows[2] ? 1 : (fy <= g.rows[3] ? 2 : 3));
  return row * 3 + col;
}

// Button index 12 (top), 13 (bottom-left), 14 (bottom-right) for the side
// strip under the card area, -1 elsewhere.
inline int sideHit(int tx, int ty) {
  if (ty < SIDE_STRIP_Y_PX || tx < 0 || tx >= SCREEN_W_PX) return -1;
  return 12 + (tx * 3) / SCREEN_W_PX;
}

// Per-finger latch: a finger keeps the button it landed on until it lifts,
// even if it slides. Only one keypad key may be held at a time; side buttons
// combine freely with it and with each other.
struct TouchState { int latched[2]; int px[2]; int py[2]; int count; };

inline uint16_t touchButtons(TouchState& st, const Grid& g, const Rect& card, const TouchPointLite* pts, int n) {
  if (n > 2) n = 2;
  int cur[2] = {-1, -1};
  bool have[2] = {false, false};
  if (n == st.count) {
    // Same fingers in the same slots: keep every latch (this is how a slide
    // stays on its first key).
    for (int i = 0; i < n; i++) { cur[i] = st.latched[i]; have[i] = true; }
  } else {
    // A finger came or went: match each current point to the nearest previous
    // finger (each used once) and inherit that latch.
    bool used[2] = {false, false};
    for (int pass = 0; pass < n; pass++) {
      long best = -1; int bi = -1, bj = -1;
      for (int i = 0; i < n; i++) {
        if (have[i]) continue;
        for (int j = 0; j < st.count; j++) {
          if (used[j]) continue;
          long dx = pts[i].x - st.px[j], dy = pts[i].y - st.py[j], d = dx * dx + dy * dy;
          if (best < 0 || d < best) { best = d; bi = i; bj = j; }
        }
      }
      if (bi < 0) break;
      cur[bi] = st.latched[bj]; have[bi] = true; used[bj] = true;
    }
  }
  for (int i = 0; i < n; i++) {
    if (have[i]) continue;
    int b = keypadHit(g, card, pts[i].x, pts[i].y);
    if (b < 0) b = sideHit(pts[i].x, pts[i].y);
    cur[i] = b;
  }
  // One keypad key at a time: the finger that arrived second is ignored. The
  // controller may list the new finger first, so "second" means the slot that
  // did not inherit a latch (both new: keep slot 0).
  if (n == 2 && cur[0] >= 0 && cur[0] < 12 && cur[1] >= 0 && cur[1] < 12) cur[(have[1] && !have[0]) ? 0 : 1] = -1;
  for (int i = 0; i < 2; i++) {
    st.latched[i] = i < n ? cur[i] : -1;
    st.px[i] = i < n ? pts[i].x : 0;
    st.py[i] = i < n ? pts[i].y : 0;
  }
  st.count = n;
  uint16_t bits = 0;
  for (int i = 0; i < n; i++) if (cur[i] >= 0) bits |= (uint16_t)(1u << cur[i]);
  return bits;
}

// The ST77922 touch block only flags a new report every ~50 ms. A poll with
// nothing new means "no change", not "no fingers": keep the last count until
// a fresh report says otherwise, or until the controller has been silent for
// timeoutMs (a lifted finger that never produced a final empty report).
struct TouchHold { uint8_t n; uint32_t lastFresh; };

inline uint8_t holdTouches(TouchHold& h, bool fresh, uint8_t n, uint32_t now, uint32_t timeoutMs) {
  if (fresh) { h.n = n; h.lastFresh = now; return n; }
  if (h.n && now - h.lastFresh > timeoutMs) h.n = 0;
  return h.n;
}

// Switch debounce: the raw level must hold for windowMs before it is believed.
struct Debounce { bool stable; bool raw; uint32_t since; };

inline bool debounce(Debounce& d, bool raw, uint32_t now, uint32_t windowMs) {
  if (raw != d.raw) { d.raw = raw; d.since = now; }
  else if (raw != d.stable && now - d.since > windowMs) d.stable = raw;
  return d.stable;
}

// Title matching, the same rule as the phone page's norm(): lowercase, every
// non-alphanumeric dropped. A game matches when either normalised string
// contains the other; among matches the longest normalised alias wins.
inline void normTitle(const char* in, char* out, size_t outLen) {
  size_t n = 0;
  for (; *in && n + 1 < outLen; in++) {
    char c = *in;
    if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
    if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) out[n++] = c;
  }
  out[n] = 0;
}

inline bool strContains(const char* hay, const char* needle) {
  size_t hn = 0, nn = 0;
  while (hay[hn]) hn++;
  while (needle[nn]) nn++;
  if (nn > hn) return false;
  for (size_t i = 0; i + nn <= hn; i++) {
    size_t k = 0;
    while (k < nn && hay[i + k] == needle[k]) k++;
    if (k == nn) return true;
  }
  return false;
}

template <class F>
inline int matchTitle(const char* title, int nGames, F aliasesOf) {
  char t[96];
  normTitle(title, t, sizeof t);
  if (!t[0]) return -1;
  int best = -1; size_t bestLen = 0;
  for (int i = 0; i < nGames; i++) {
    for (int j = 0;; j++) {
      const char* a = aliasesOf(i, j);
      if (!a) break;
      char an[96];
      normTitle(a, an, sizeof an);
      if (!an[0]) continue;
      if (!strContains(t, an) && !strContains(an, t)) continue;
      size_t len = 0; while (an[len]) len++;
      if (len > bestLen) { bestLen = len; best = i; }
    }
  }
  return best;
}

// MCP23017 port A, active low with pull-ups: PA0 = stick push-in (doubles as
// the top side button), PA1 = top, PA2 = bottom-left, PA3 = bottom-right.
// Returns report bits 12..14, the same bits the touch side strip produces.
inline uint16_t sideButtonsFromPortA(uint8_t portA) {
  uint16_t bits = 0;
  if (!(portA & 0x01) || !(portA & 0x02)) bits |= 1u << 12;
  if (!(portA & 0x04)) bits |= 1u << 13;
  if (!(portA & 0x08)) bits |= 1u << 14;
  return bits;
}

// Single-slot handoff of a title from the BLE task to loop(). The caller wraps
// post/take in whatever mutual exclusion the platform needs (a critical
// section on the ESP32); the struct itself is plain data, so it is testable.
struct TitleMailbox { static constexpr int CAP = 128; char text[CAP]; bool full; };

inline void mailboxPost(TitleMailbox& m, const char* title) {
  int i = 0;
  for (; title[i] && i < TitleMailbox::CAP - 1; i++) m.text[i] = title[i];
  m.text[i] = 0;
  m.full = true;
}

// Copies the newest posted title into out (CAP bytes) and empties the slot.
inline bool mailboxTake(TitleMailbox& m, char* out) {
  if (!m.full) return false;
  for (int i = 0; i < TitleMailbox::CAP; i++) { out[i] = m.text[i]; if (!m.text[i]) break; }
  m.full = false;
  return true;
}

}  // namespace intv
