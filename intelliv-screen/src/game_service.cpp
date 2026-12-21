#include "game_service.h"
#include <BLE2902.h>
#include <Preferences.h>

static const char* NVS_NS = "screen";
static const char* NVS_KEY = "game";
static const char* NVS_DIRTY = "applying";

class GameService::Cb : public BLECharacteristicCallbacks {
public:
  explicit Cb(GameService* s) : svc(s) {}
  void onWrite(BLECharacteristic* c) override { svc->onWrite(String(c->getValue().c_str())); }
private:
  GameService* svc;
};

void GameService::begin(BLEServer* server, std::function<void(const String&)> onGame) {
  cb = onGame;
  Preferences prefs;
  prefs.begin(NVS_NS, false);
  title = prefs.getString(NVS_KEY, "");
  if (prefs.getBool(NVS_DIRTY, false)) {
    Serial.printf("game: '%s' was being applied when the firmware last reset; dropping it\n", title.c_str());
    title = "";
    prefs.remove(NVS_KEY);
    prefs.putBool(NVS_DIRTY, false);
  }
  prefs.end();

  BLEService* svc = server->createService(SERVICE_UUID);
  BLECharacteristic* ch = svc->createCharacteristic(
      CHAR_UUID, BLECharacteristic::PROPERTY_READ | BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_WRITE_NR);
  ch->setAccessPermissions(ESP_GATT_PERM_READ_ENCRYPTED | ESP_GATT_PERM_WRITE_ENCRYPTED);   // same bar as HID
  ch->setValue(title.c_str());
  ch->setCallbacks(new Cb(this));
  svc->start();
  Serial.printf("game: service up, char handle %u, stored title '%s'\n", ch->getHandle(), title.c_str());
  if (cb) cb(title);
}

void GameService::markApplying(bool on) {
  Preferences prefs;
  prefs.begin(NVS_NS, false);
  prefs.putBool(NVS_DIRTY, on);
  prefs.end();
}

void GameService::onWrite(const String& v) {
  if (v == title) { if (cb) cb(v); return; }
  title = v;
  Preferences prefs;
  prefs.begin(NVS_NS, false);
  prefs.putString(NVS_KEY, title);
  prefs.end();
  if (cb) cb(title);
}
