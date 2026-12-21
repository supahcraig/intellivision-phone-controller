// Game selection over GATT: the host writes the running game's title to one
// characteristic; the firmware matches it against the overlay index and shows
// the card. The last title is kept in NVS so the card survives a power cycle.
#pragma once
#include <Arduino.h>
#include <BLEServer.h>
#include <functional>

class GameService {
public:
  static constexpr const char* SERVICE_UUID = "6e400001-a5a5-4d2e-9d32-1b7d5c6e0001";
  static constexpr const char* CHAR_UUID    = "6e400002-a5a5-4d2e-9d32-1b7d5c6e0001";

  // Creates the service on an already-started server (after the HID service,
  // so HID handles do not move), restores the stored title and reports it via
  // onGame, then reports every later write. onGame runs in the BLE task.
  void begin(BLEServer* server, std::function<void(const String&)> onGame);
  String current() const { return title; }
  // Bracket the card switch: if the firmware resets while a title is being
  // applied, the next boot drops that title instead of crashing forever.
  void markApplying(bool on);

private:
  class Cb;
  void onWrite(const String& v);
  String title;
  std::function<void(const String&)> cb;
};
