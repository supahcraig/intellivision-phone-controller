// The overlay index produced by tools/make_overlays.py, read from LittleFS.
#pragma once
#include <Arduino.h>
#include <vector>
#include <IntvLogic.h>

struct Overlay {
  std::vector<String> titles;
  String file;        // card JPEG in LittleFS, e.g. "/bomb-squad.jpg"
  String sideFile;    // side-strip JPEG, or "" for the default strip
  uint16_t w = 0, h = 0;
  intv::Grid grid{};
};

// Loads /index.json. Returns false (and leaves db empty) if the filesystem or
// file is missing or malformed; the firmware then shows the fallback keypad.
bool loadOverlayIndex(std::vector<Overlay>& db);
