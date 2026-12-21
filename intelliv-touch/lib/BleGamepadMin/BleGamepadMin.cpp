#include "BleGamepadMin.h"
#include <BLE2902.h>
#include <BLESecurity.h>
#include <HIDTypes.h>

static const uint8_t REPORT_ID = 1;

// FINAL-SHAPE report map. Do not reorder or extend; see header.
static const uint8_t REPORT_MAP[] = {
  USAGE_PAGE(1),      0x01,        // Generic Desktop
  USAGE(1),           0x05,        // Gamepad
  COLLECTION(1),      0x01,        // Application
    REPORT_ID(1),     REPORT_ID,
    // 16 buttons, one bit each
    USAGE_PAGE(1),    0x09,        // Button
    USAGE_MINIMUM(1), 0x01,
    USAGE_MAXIMUM(1), 0x10,
    LOGICAL_MINIMUM(1), 0x00,
    LOGICAL_MAXIMUM(1), 0x01,
    REPORT_SIZE(1),   0x01,
    REPORT_COUNT(1),  0x10,
    HIDINPUT(1),      0x02,        // Data, Variable, Absolute
    // X and Y, int8
    USAGE_PAGE(1),    0x01,        // Generic Desktop
    USAGE(1),         0x30,        // X
    USAGE(1),         0x31,        // Y
    LOGICAL_MINIMUM(1), 0x81,      // -127
    LOGICAL_MAXIMUM(1), 0x7F,      //  127
    REPORT_SIZE(1),   0x08,
    REPORT_COUNT(1),  0x02,
    HIDINPUT(1),      0x02,        // Data, Variable, Absolute
  END_COLLECTION(0)
};

BleGamepadMin::BleGamepadMin(const std::string& n, const std::string& m, uint8_t battery)
  : name(n.substr(0, 15)), manufacturer(m.substr(0, 15)), batteryLevel(battery) {}

void BleGamepadMin::begin() {
  BLEDevice::init(name);
  BLEServer* server = BLEDevice::createServer();
  srv = server;
  server->setCallbacks(this);

  hid = new BLEHIDDevice(server);
  // Input Report characteristic with Report Reference descriptor (ID 1, Input).
  // No output, feature, boot or media-key reports.
  input = hid->inputReport(REPORT_ID);
  hid->manufacturer()->setValue(manufacturer);

  // BLEHIDDevice::pnp() stores these big-endian in a little-endian field, so the
  // host sees VID 0xAC05 PID 0x0A82 version 0x1002: identical to the keyboard
  // firmware this replaces. Keep the arguments as they are.
  hid->pnp(0x02, 0x05ac, 0x820a, 0x0210);
  hid->hidInfo(0x00, 0x01);   // bcdHID 1.1, country 0, flags: none

  BLESecurity* security = new BLESecurity();
  security->setAuthenticationMode(ESP_LE_AUTH_REQ_SC_MITM_BOND);

  hid->reportMap((uint8_t*)REPORT_MAP, sizeof(REPORT_MAP));
  hid->startServices();   // Protocol Mode defaults to Report Protocol (1)

  BLEAdvertising* adv = server->getAdvertising();
  adv->setAppearance(HID_GAMEPAD);   // 0x03C4
  adv->addServiceUUID(hid->hidService()->getUUID());
  adv->setScanResponse(false);
  adv->start();
  hid->setBatteryLevel(batteryLevel);
}

void BleGamepadMin::onConnect(BLEServer*) {
  connected = true;
  BLE2902* cccd = (BLE2902*)input->getDescriptorByUUID(BLEUUID((uint16_t)0x2902));
  if (cccd) cccd->setNotifications(true);
}

void BleGamepadMin::onDisconnect(BLEServer* server) {
  connected = false;
  BLE2902* cccd = (BLE2902*)input->getDescriptorByUUID(BLEUUID((uint16_t)0x2902));
  if (cccd) cccd->setNotifications(false);
  server->getAdvertising()->start();
}

void BleGamepadMin::setState(uint16_t buttons, int8_t x, int8_t y) {
  report[0] = (uint8_t)(buttons & 0xFF);
  report[1] = (uint8_t)(buttons >> 8);
  report[2] = (uint8_t)x;
  report[3] = (uint8_t)y;
}

void BleGamepadMin::sendReport() {
  if (!connected) return;
  input->setValue(report, sizeof(report));
  input->notify();
}
