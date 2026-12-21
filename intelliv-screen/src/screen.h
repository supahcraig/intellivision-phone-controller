// Screen layout and drawing: the overlay card (or the fallback keypad) in the
// top 320x400, the side-button strip in the bottom 320x80, and a highlight
// around whichever key is pressed. Everything drawn is a JPEG from LittleFS
// decoded into a PSRAM framebuffer, so a highlight can be erased by
// re-blitting the original pixels.
#pragma once
#include <Arduino.h>
#include <St77922Qspi.h>
#include <IntvLogic.h>
#include "overlays.h"

class Screen {
public:
  void begin(St77922Qspi& lcd);
  // nullptr = fallback keypad (/keypad-default.jpg) and default side strip.
  void show(const Overlay* o);
  intv::Rect cardRect() const { return card; }
  const intv::Grid& grid() const { return curGrid; }
  // Button 0..11 (keypad) or 12..14 (side strip).
  void highlight(int button, bool on);

private:
  bool drawJpeg(const char* path, int x, int y, uint16_t* fb, int fbW, int fbH);
  void drawFrame(int x, int y, int w, int h, uint16_t colour);
  void restore(int x, int y, int w, int h);
  intv::Rect buttonRect(int button) const;

  St77922Qspi* lcd = nullptr;
  uint16_t* fb = nullptr;      // whole screen, 320x480, big-endian RGB565, PSRAM
  intv::Rect card{0, 0, 0, 0};
  intv::Grid curGrid{{0, 1.f / 3, 2.f / 3, 1}, {0, .25f, .5f, .75f, 1}};
};
