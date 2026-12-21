// Minimal BLE HID gamepad for the ESP32 Arduino (Bluedroid) BLE stack.
//
// Deliberately hand-rolled so the report descriptor is exactly, and
// permanently, this shape:
//   Report ID 1: 16 buttons (16 x 1 bit), X (int8), Y (int8)
// OpenEmu keys its bindings on vendor/product ID plus each HID element's
// cookie, and cookies follow element order in the descriptor. Changing the
// order or adding fields later would invalidate every saved binding, so
// everything the controller will ever report is declared here now.
#pragma once
#include <Arduino.h>
#include <BLEDevice.h>
#include <BLEHIDDevice.h>
#include <BLEServer.h>
#include <string>

class BleGamepadMin : public BLEServerCallbacks {
public:
  // PnP ID bytes are written so the host reads VID 0xAC05 / PID 0x0A82,
  // the same identity the previous keyboard firmware presented.
  BleGamepadMin(const std::string& name, const std::string& manufacturer, uint8_t batteryLevel = 100);
  void begin();
  bool isConnected() const { return connected; }
  BLEServer* server() const { return srv; }   // for extra services added after begin()

  // buttons: bit n = button n+1. x, y: -127..127, centre 0.
  void setState(uint16_t buttons, int8_t x, int8_t y);
  void sendReport();          // send current state now

  void onConnect(BLEServer* server) override;
  void onDisconnect(BLEServer* server) override;

private:
  std::string name, manufacturer;
  uint8_t batteryLevel;
  BLEServer* srv = nullptr;
  BLEHIDDevice* hid = nullptr;
  BLECharacteristic* input = nullptr;
  volatile bool connected = false;
  uint8_t report[4] = {0, 0, 0, 0};   // buttons lo, buttons hi, x, y
};
