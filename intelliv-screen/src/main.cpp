// intelliv-screen: ES3C35P touchscreen Intellivision controller.
//
// Presents the same BLE HID gamepad as intelliv-touch (name, VID/PID, report
// layout), so OpenEmu and the RetroPie hook need no changes. This stage:
// thumbstick disc + push-in as the top side button; the overlay card is a
// 3x4 touch keypad and the strip under it holds the three side buttons.
//
// Hold the stick pressed in (or a finger on the screen) while powering on to
// forget every stored pairing and pair with a new host.
#include <Arduino.h>
#include <Wire.h>
#include "pins.h"
#include <St77922Qspi.h>
#include <St77922Touch.h>
#include <Ads1115Min.h>
#include <Mcp23017Min.h>
#include <IntvLogic.h>
#include <BleGamepadMin.h>
#include <LittleFS.h>
#include "overlays.h"
#include "screen.h"
#include "game_service.h"
#include <esp_gap_ble_api.h>
#include <esp_gatts_api.h>

static const uint32_t KEEPALIVE_MS = 1000;
static const uint32_t TOUCH_HOLD_MS = 150;   // controller silent this long with a finger down = lifted
static const uint32_t SW_DEBOUNCE_MS = 20;
static const uint32_t POLL_MS = 2;

enum : uint16_t {
  BTN_KEY_1 = 1u << 0, BTN_KEY_2 = 1u << 1, BTN_KEY_3 = 1u << 2, BTN_KEY_4 = 1u << 3,
  BTN_KEY_5 = 1u << 4, BTN_KEY_6 = 1u << 5, BTN_KEY_7 = 1u << 6, BTN_KEY_8 = 1u << 7,
  BTN_KEY_9 = 1u << 8, BTN_KEY_CLEAR = 1u << 9, BTN_KEY_0 = 1u << 10, BTN_KEY_ENTER = 1u << 11,
  BTN_SIDE_TOP = 1u << 12, BTN_SIDE_BOTTOM_LEFT = 1u << 13, BTN_SIDE_BOTTOM_RIGHT = 1u << 14,
  BTN_SPARE = 1u << 15,
};

static St77922Qspi lcd(PIN_LCD_CS, PIN_LCD_SCLK, PIN_LCD_D0, PIN_LCD_D1, PIN_LCD_D2, PIN_LCD_D3, PIN_LCD_BL);
static St77922Touch touch;
static Ads1115Min ads;
static Mcp23017Min mcp;
static BleGamepadMin gamepad("Intelliv-Touch", "DIY", 100);
static Screen screen;
static std::vector<Overlay> overlays;
static GameService gameService;
// Title handoff from the BLE task to loop(); the critical section covers the
// copy in both directions, so the String the BLE stack owns is never shared.
static intv::TitleMailbox gameMailbox{};
static portMUX_TYPE gameMux = portMUX_INITIALIZER_UNLOCKED;
static void postGame(const String& t) { portENTER_CRITICAL(&gameMux); intv::mailboxPost(gameMailbox, t.c_str()); portEXIT_CRITICAL(&gameMux); }
static bool takeGame(char* out) { portENTER_CRITICAL(&gameMux); bool got = intv::mailboxTake(gameMailbox, out); portEXIT_CRITICAL(&gameMux); return got; }

// Match a host-supplied title to a card and show it (fallback keypad if none).
static void applyGame(const String& t) {
  int m = intv::matchTitle(t.c_str(), (int)overlays.size(), [](int i, int j) -> const char* {
    return j < (int)overlays[i].titles.size() ? overlays[i].titles[j].c_str() : nullptr; });
  Serial.printf("game: '%s' -> %s\n", t.c_str(), m >= 0 ? overlays[m].titles[0].c_str() : "fallback keypad");
  gameService.markApplying(true);
  screen.show(m >= 0 ? &overlays[m] : nullptr);
  gameService.markApplying(false);
}
static intv::TouchState touchState{};
static uint16_t lastTouchBits = 0;
static bool haveMcp = false, haveAds = false;
static int centreX = intv::ADS_FULL_SCALE_3V3 / 2, centreY = intv::ADS_FULL_SCALE_3V3 / 2;

static void setLed(uint8_t r, uint8_t g, uint8_t b) { neopixelWrite(PIN_RGB_LED, r, g, b); }

// macOS connects with slave latency ~22, which lets the ESP32 sleep through 22
// connection events before sending a report. Whenever the host sets a non-zero
// latency, ask for latency 0 at the same interval.
static int connParamRequests = 0;
static void onGapEvent(esp_gap_ble_cb_event_t event, esp_ble_gap_cb_param_t* param) {
  if (event != ESP_GAP_BLE_UPDATE_CONN_PARAMS_EVT) return;
  auto& p = param->update_conn_params;
  Serial.printf("BLE: interval=%.2f ms latency=%u\n", p.conn_int * 1.25f, p.latency);
  if (p.latency > 0 && connParamRequests < 5) {
    connParamRequests++;
    esp_ble_conn_update_params_t req = {};
    memcpy(req.bda, p.bda, sizeof(req.bda));
    req.min_int = 12;   // 15 ms
    req.max_int = 12;
    req.latency = 0;
    req.timeout = 200;  // 2 s
    esp_ble_gap_update_conn_params(&req);
  }
}

// Log what the host asks of the GATT server (bench diagnosis).
static void onGattsEvent(esp_gatts_cb_event_t event, esp_gatt_if_t, esp_ble_gatts_cb_param_t* param) {
  switch (event) {
    case ESP_GATTS_CONNECT_EVT:
      // Ask the host to pair right away (slave security request). macOS reads
      // the encrypted HID characteristics, gets "insufficient authentication"
      // and, on some stacks, never starts pairing on its own.
      Serial.println("GATT: connect; requesting encryption");
      esp_ble_set_encryption(param->connect.remote_bda, ESP_BLE_SEC_ENCRYPT_MITM);
      break;
    case ESP_GATTS_READ_EVT:  Serial.printf("GATT: read handle %u%s\n", param->read.handle, param->read.is_long ? " (long)" : ""); break;
    case ESP_GATTS_WRITE_EVT: Serial.printf("GATT: write handle %u len %u\n", param->write.handle, param->write.len); break;
    case ESP_GATTS_MTU_EVT:   Serial.printf("GATT: mtu %u\n", param->mtu.mtu); break;
    case ESP_GATTS_CONF_EVT:  break;
    default: Serial.printf("GATT: event %d\n", (int)event); break;
  }
}

// Forget every bonded host. Only valid after BLEDevice::init().
static void clearBonds() {
  int n = esp_ble_get_bond_device_num();
  if (n > 0) {
    esp_ble_bond_dev_t* list = (esp_ble_bond_dev_t*)malloc(sizeof(esp_ble_bond_dev_t) * n);
    if (list && esp_ble_get_bond_device_list(&n, list) == ESP_OK)
      for (int i = 0; i < n; i++) esp_ble_remove_bond_device(list[i].bd_addr);
    free(list);
  }
  Serial.printf("BLE: cleared %d stored pairing(s); ready to pair with a new host\n", n);
  for (int i = 0; i < 10; i++) { setLed(i & 1 ? 80 : 0, i & 1 ? 80 : 0, i & 1 ? 80 : 0); delay(100); }
}

static int readAvg(uint8_t ch) {
  long sum = 0;
  for (int i = 0; i < 8; i++) sum += ads.readSingle(ch);
  return (int)(sum / 8);
}

static uint8_t readPortA() { return haveMcp ? mcp.readA() : 0xFF; }
static bool stickPressed() { return !(readPortA() & 0x01); }

// The MCP23017 forgets its pull-ups if it browns out; a floating PA0 then
// reads as a flapping stick button. Re-assert the register when it drifts.
static void checkMcpConfig(uint32_t now) {
  static uint32_t last = 0;
  if (!haveMcp || now - last < 500) return;
  last = now;
  if (mcp.readPullupsA() != 0xFF) { mcp.setPullupsA(0xFF); Serial.println("MCP: pull-ups re-applied"); }
}

void setup() {
  Serial.begin(115200);
  delay(1000);
  setLed(0, 0, 0);
  lcd.begin();
  lcd.setBacklight(100);
  screen.begin(lcd);
  if (!LittleFS.begin(false)) Serial.println("LittleFS: mount failed (run: pio run -t uploadfs)");
  loadOverlayIndex(overlays);
  screen.show(nullptr);   // plain keypad until the stored or pushed title arrives

  Wire.begin(PIN_TOUCH_SDA, PIN_TOUCH_SCL, I2C_FREQ_HZ);
  touch.begin(Wire, PIN_TOUCH_RST, PIN_TOUCH_INT);
  ads.begin(Wire, I2C_ADDR_ADS);
  haveAds = ads.present();
  haveMcp = mcp.begin(Wire, I2C_ADDR_MCP);
  if (haveMcp) mcp.setPullupsA(0xFF);
  if (haveAds) { centreX = readAvg(0); centreY = readAvg(1); }
  Serial.printf("Intelliv-Screen: touch %s, ADS %s (centre %d,%d), MCP %s\n", touch.present() ? "ok" : "MISSING",
                haveAds ? "ok" : "MISSING", centreX, centreY, haveMcp ? "ok" : "MISSING");

  gamepad.begin();
  gameService.begin(gamepad.server(), postGame);   // stored title (or "" = fallback) arrives through the mailbox
  BLEDevice::setCustomGapHandler(onGapEvent);
  BLEDevice::setCustomGattsHandler(onGattsEvent);
  {
    // Explicit SMP parameters: no IO, 16-byte keys, exchange encryption + identity keys.
    uint8_t iocap = ESP_IO_CAP_NONE, keySize = 16, initKey = ESP_BLE_ENC_KEY_MASK | ESP_BLE_ID_KEY_MASK,
            rspKey = ESP_BLE_ENC_KEY_MASK | ESP_BLE_ID_KEY_MASK;
    esp_ble_gap_set_security_param(ESP_BLE_SM_IOCAP_MODE, &iocap, sizeof(iocap));
    esp_ble_gap_set_security_param(ESP_BLE_SM_MAX_KEY_SIZE, &keySize, sizeof(keySize));
    esp_ble_gap_set_security_param(ESP_BLE_SM_SET_INIT_KEY, &initKey, sizeof(initKey));
    esp_ble_gap_set_security_param(ESP_BLE_SM_SET_RSP_KEY, &rspKey, sizeof(rspKey));
  }
  TouchPoint tp;
  if (stickPressed() || touch.read(&tp, 1) > 0) clearBonds();
  Serial.println("Advertising as 'Intelliv-Touch' (appearance Gamepad). Pair from System Settings > Bluetooth.");
}

void loop() {
  static bool wasConnected = false;
  static uint32_t lastPrint = 0, lastSend = 0;
  static uint8_t lastReport[4] = {0xFF, 0xFF, 0xFF, 0xFF};   // impossible value: first report always goes out
  static bool blinkState = false;

  // Bench helpers on the serial port: 'c' forgets all pairings, 'r' reboots.
  while (Serial.available()) {
    int ch = Serial.read();
    if (ch == 'c') clearBonds();
    else if (ch == 'r') ESP.restart();
    else if (ch == 'j') {   // bench: decode every card in turn
      for (size_t i = 0; i < overlays.size(); i++) {
        Serial.printf("card %u %s: ", (unsigned)i, overlays[i].file.c_str()); Serial.flush();
        uint32_t t0 = millis(); screen.show(&overlays[i]); Serial.printf("ok %lu ms\n", millis() - t0); delay(300);
      }
      screen.show(nullptr); Serial.println("card fallback: ok");
    }
  }

  { char t[intv::TitleMailbox::CAP]; if (takeGame(t)) applyGame(String(t)); }   // "" shows the fallback keypad

  bool connected = gamepad.isConnected();
  if (connected != wasConnected) {
    Serial.println(connected ? "BLE: connected" : "BLE: disconnected");
    wasConnected = connected;
    if (connected) connParamRequests = 0;
    memset(lastReport, 0xFF, sizeof(lastReport));   // resend current state after any (re)connect
  }

  // Stick
  int x = haveAds ? ads.readSingle(0) : centreX, y = haveAds ? ads.readSingle(1) : centreY;
  bool dead = intv::inDeadZone(x - centreX, y - centreY, intv::DEADZONE_ADS);
  int8_t rawAx = intv::axisValue(x, centreX, intv::ADS_FULL_SCALE_3V3, dead);
  int8_t rawAy = intv::axisValue(y, centreY, intv::ADS_FULL_SCALE_3V3, dead);
  int8_t ax, ay;
  intv::mapStick(rawAx, rawAy, STICK_ROTATION, ax, ay);
  static intv::Debounce swDebounce{};
  uint32_t now = millis();
  checkMcpConfig(now);
  uint8_t portA = readPortA();
  bool pressed = intv::debounce(swDebounce, !(portA & 0x01), now, SW_DEBOUNCE_MS);
  static intv::Debounce btnDebounce[3]{};
  uint8_t stableA = pressed ? 0xFE : 0xFF;   // PA0 from the debounced stick switch, PA1..3 debounced below
  for (int i = 0; i < 3; i++) if (intv::debounce(btnDebounce[i], !(portA & (2u << i)), now, SW_DEBOUNCE_MS)) stableA &= ~(2u << i);

  // Touch keypad and side buttons. Positions persist across polls with no
  // new report; holdTouches decides whether the fingers are still there.
  static TouchPoint pts[2];
  static intv::TouchHold hold{};
  int fresh = touch.read(pts, 2);
  uint8_t n = intv::holdTouches(hold, fresh >= 0, fresh > 0 ? (uint8_t)fresh : 0, now, TOUCH_HOLD_MS);
  intv::TouchPointLite lite[2];
  for (uint8_t i = 0; i < n; i++) lite[i] = {pts[i].x, pts[i].y};
  uint16_t touchBits = intv::touchButtons(touchState, screen.grid(), screen.cardRect(), lite, n);

  // Side buttons: touch strip OR the physical buttons on the MCP23017 (PA1..PA3;
  // the stick push-in on PA0 doubles as the top one).
  uint16_t buttons = touchBits | intv::sideButtonsFromPortA(stableA);

  gamepad.setState(buttons, ax, ay);
  uint8_t cur[4] = {(uint8_t)(buttons & 0xFF), (uint8_t)(buttons >> 8), (uint8_t)ax, (uint8_t)ay};
  if (connected && (memcmp(cur, lastReport, 4) != 0 || now - lastSend >= KEEPALIVE_MS)) {
    if (cur[0] != lastReport[0] || cur[1] != lastReport[1])
      Serial.printf("[%6lu ms] report buttons=0x%04X (touch n=%d at %d,%d)\n", now, buttons, n, n ? pts[0].x : -1, n ? pts[0].y : -1);
    gamepad.sendReport();
    memcpy(lastReport, cur, 4);
    lastSend = now;
  }

  // Highlight after the report has gone out, never before.
  if (touchBits != lastTouchBits) {
    for (int b = 0; b < 15; b++) {
      bool was = lastTouchBits & (1u << b), is = touchBits & (1u << b);
      if (was != is) screen.highlight(b, is);
    }
    lastTouchBits = touchBits;
  }

  // LED: slow blue pulse while advertising, dim green when connected.
  if (connected) setLed(0, 12, 0);
  else { bool b = (now / 500) % 2; if (b != blinkState) { blinkState = b; setLed(0, 0, b ? 40 : 0); } }

  if (now - lastPrint >= 500) {
    lastPrint = now;
    Serial.printf("[%6lu ms] %s X=%5d Y=%5d SW=%-7s axis=(%4d,%4d) buttons=0x%04X touch=%d\n", now,
                  connected ? "BLE" : "---", x, y, pressed ? "PRESSED" : "up", ax, ay, buttons, n);
  }
  delay(POLL_MS);
}
