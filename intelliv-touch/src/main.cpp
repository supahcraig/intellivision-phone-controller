// Intelliv-Touch: HW-504 analog thumbstick -> Bluetooth HID gamepad, for
// OpenEmu's Intellivision controller bindings.
//
// The ESP32 pairs with the Mac as a BLE gamepad (lib/BleGamepadMin) and
// reports the stick as X/Y axes plus 16 buttons. Only the stick is wired so
// far; the button bits are declared now and stay 0 until the keypad exists.
// The report descriptor is FINAL-SHAPE: OpenEmu keys bindings on VID/PID plus
// HID element cookies, which follow descriptor order, so nothing may be
// added or reordered later without breaking saved bindings.
//
// Wiring (DOIT ESP32 DevKit V1):
//   GND -> GND        (yellow)
//   +5V -> 3V3        (red)    powered from 3.3V so the ADC never sees >3.3V
//   VRx -> GPIO 34    (green)  ADC1
//   VRy -> GPIO 35    (white)  ADC1
//   SW  -> GPIO 25    (purple) active low, internal pull-up
//
// Hold the stick pressed in while the board powers up (or while pressing
// EN/reset) to forget every stored Bluetooth pairing. The LED flashes fast
// for a second to confirm. Do this before pairing with a different host:
// the ESP32 keeps one bond per host, and a host that has forgotten the
// controller cannot re-pair while the controller still holds the old keys.
#include <Arduino.h>
#include <BLEDevice.h>
#include <esp_gap_ble_api.h>
#include <math.h>
#include "BleGamepadMin.h"

static const int PIN_X   = 34;
static const int PIN_Y   = 35;
static const int PIN_SW  = 25;
static const int PIN_LED = 2;

static const unsigned long POLL_MS      = 20;   // 50 Hz
static const unsigned long KEEPALIVE_MS = 100;  // resend unchanged state this often

// Stick centre dead zone, in ADC counts (radius). Inside it X and Y report 0.
static const int DEADZONE = 150;

// ---- Button bit layout (report bits 0..15). FINAL; do not renumber. --------
// Nothing sets these yet. When the keypad touch regions are wired, OR the
// matching BTN_* bits into `buttons` in loop() where marked.
enum : uint16_t {
  BTN_KEY_1     = 1u << 0,
  BTN_KEY_2     = 1u << 1,
  BTN_KEY_3     = 1u << 2,
  BTN_KEY_4     = 1u << 3,
  BTN_KEY_5     = 1u << 4,
  BTN_KEY_6     = 1u << 5,
  BTN_KEY_7     = 1u << 6,
  BTN_KEY_8     = 1u << 7,
  BTN_KEY_9     = 1u << 8,
  BTN_KEY_CLEAR = 1u << 9,
  BTN_KEY_0     = 1u << 10,
  BTN_KEY_ENTER = 1u << 11,
  BTN_SIDE_TOP          = 1u << 12,
  BTN_SIDE_BOTTOM_LEFT  = 1u << 13,
  BTN_SIDE_BOTTOM_RIGHT = 1u << 14,
  BTN_SPARE     = 1u << 15,
};
// ---------------------------------------------------------------------------

BleGamepadMin gamepad("Intelliv-Touch", "DIY", 100);

// macOS connects with slave latency ~22, which lets the ESP32 sleep through
// 22 connection events (~330 ms at 15 ms) before sending a report. Whenever
// the host sets a non-zero latency, ask for latency 0 at the same interval.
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

static int centerX = 2048, centerY = 2048;

static int readAvg(int pin) {
  long sum = 0;
  for (int i = 0; i < 8; i++) sum += analogRead(pin);
  return (int)(sum / 8);
}

// Map one axis to -127..127: 0 inside the dead zone, otherwise scaled from
// the dead-zone edge to the ADC rail on that side so full travel reaches 127.
static int8_t axisValue(int raw, int centre, bool inDeadZone) {
  if (inDeadZone) return 0;
  int d = raw - centre;
  int range = d >= 0 ? (4095 - centre) : centre;
  float v = (float)d / range;                 // -1..1
  int out = (int)lroundf(v * 127.0f);
  return (int8_t)constrain(out, -127, 127);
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
  for (int i = 0; i < 10; i++) { digitalWrite(PIN_LED, i & 1); delay(100); }
}

void setup() {
  Serial.begin(115200);
  pinMode(PIN_SW, INPUT_PULLUP);
  pinMode(PIN_LED, OUTPUT);
  analogReadResolution(12);

  delay(200);
  centerX = readAvg(PIN_X);
  centerY = readAvg(PIN_Y);
  Serial.printf("Intelliv-Touch BLE gamepad. Center X=%d Y=%d\n", centerX, centerY);
  Serial.println("Advertising as 'Intelliv-Touch' (appearance Gamepad). Pair from System Settings > Bluetooth.");
  gamepad.begin();
  BLEDevice::setCustomGapHandler(onGapEvent);
  if (digitalRead(PIN_SW) == LOW) clearBonds();
}

void loop() {
  static bool wasConnected = false;
  static unsigned long lastPrint = 0, lastSend = 0;
  static uint8_t lastReport[4] = {0, 0, 0, 0};

  bool connected = gamepad.isConnected();
  if (connected != wasConnected) {
    Serial.println(connected ? "BLE: connected" : "BLE: disconnected");
    wasConnected = connected;
    if (connected) connParamRequests = 0;
  }

  int x = readAvg(PIN_X), y = readAvg(PIN_Y);
  bool pressed = digitalRead(PIN_SW) == LOW;

  int dx = x - centerX, dy = y - centerY;
  bool inDeadZone = (dx * dx + dy * dy) < (DEADZONE * DEADZONE);
  int8_t ax = axisValue(x, centerX, inDeadZone);
  int8_t ay = axisValue(y, centerY, inDeadZone);   // ADC Y grows downward = HID +Y

  uint16_t buttons = 0;
  // Stick push-in stands in for the top side button until that button exists.
  if (pressed) buttons |= BTN_SIDE_TOP;
  // >>> Keypad / other side buttons go here, e.g.  if (touch1) buttons |= BTN_KEY_1;

  gamepad.setState(buttons, ax, ay);
  uint8_t cur[4] = {(uint8_t)(buttons & 0xFF), (uint8_t)(buttons >> 8), (uint8_t)ax, (uint8_t)ay};
  unsigned long now = millis();
  if (connected && (memcmp(cur, lastReport, 4) != 0 || now - lastSend >= KEEPALIVE_MS)) {
    gamepad.sendReport();
    memcpy(lastReport, cur, 4);
    lastSend = now;
  }

  // LED: on while the stick is deflected, slow blink while unpaired.
  digitalWrite(PIN_LED, connected ? (!inDeadZone ? HIGH : LOW) : ((millis() / 500) % 2));

  if (now - lastPrint >= 100) {
    lastPrint = now;
    Serial.printf("[%6lu ms] %s X=%4d Y=%4d SW=%-7s  axisX=%4d axisY=%4d buttons=0x%04X\n",
                  now, connected ? "BLE" : "---", x, y, pressed ? "PRESSED" : "up", ax, ay, buttons);
  }
  delay(POLL_MS);
}
