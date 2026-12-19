// Intelliv-Touch: HW-504 analog thumbstick -> Bluetooth keyboard, for driving
// OpenEmu's Intellivision controller bindings.
//
// The ESP32 pairs with the Mac as a BLE keyboard and holds arrow keys to match
// the stick direction (two at once for diagonals). OpenEmu binds only four
// disc directions, so output is 8-way; the full 16-sector disc position is
// still decoded and printed on serial for diagnostics.
//
// Wiring (DOIT ESP32 DevKit V1):
//   GND -> GND        (yellow)
//   +5V -> 3V3        (red)    powered from 3.3V so the ADC never sees >3.3V
//   VRx -> GPIO 34    (green)  ADC1
//   VRy -> GPIO 35    (white)  ADC1
//   SW  -> GPIO 25    (purple) active low, internal pull-up
#include <Arduino.h>
#include <BleKeyboard.h>
#include <BLEDevice.h>
#include <esp_gap_ble_api.h>
#include <math.h>

// ---- Key mapping: change these to match your OpenEmu bindings ----------
static const uint8_t KEY_DIR_UP    = KEY_UP_ARROW;
static const uint8_t KEY_DIR_DOWN  = KEY_DOWN_ARROW;
static const uint8_t KEY_DIR_LEFT  = KEY_LEFT_ARROW;
static const uint8_t KEY_DIR_RIGHT = KEY_RIGHT_ARROW;
static const uint8_t KEY_STICK_BTN = 'z';   // stick push-in
// ------------------------------------------------------------------------

static const int PIN_X   = 34;
static const int PIN_Y   = 35;
static const int PIN_SW  = 25;
static const int PIN_LED = 2;

static const unsigned long POLL_MS = 20;

// 8-way decode by per-axis deflection, as a fraction (0..1) of the distance
// from centre to the ADC rail. The pots on this module hit their electrical
// limit at roughly two thirds of the stick's mechanical travel, so an
// angle-based decode stalls near the corners; per-axis thresholds do not.
//   PRIMARY: the dominant axis presses its arrow key at ON, releases at OFF.
//            Tuned in-game: 65/57 gives one step per bump in OpenEmu.
//   DIAG:    the other axis only joins (making a diagonal) past this, so a
//            diagonal needs a deliberate push into the corner.
static const float PRIMARY_ON  = 0.65f, PRIMARY_OFF = 0.57f;
static const float DIAG_ON     = 0.78f, DIAG_OFF    = 0.70f;

// Serial-log only: 16-sector disc decode.
static const int   DEADZONE   = 150;   // ADC counts; radius treated as centred
static const float HYSTERESIS = 4.0f;  // degrees past a sector edge before switching

BleKeyboard bleKeyboard("Intelliv-Touch", "DIY", 100);

// macOS connects with slave latency ~22, which lets the ESP32 sleep through
// 22 connection events (~330 ms at 15 ms) before sending a key report. That
// is a very noticeable lag on every press. Whenever the host sets a non-zero
// latency, ask for latency 0 at the same 15 ms interval; Apple accepts this.
static int connParamRequests = 0;
static void onGapEvent(esp_gap_ble_cb_event_t event, esp_ble_gap_cb_param_t* param) {
  if (event != ESP_GAP_BLE_UPDATE_CONN_PARAMS_EVT) return;
  auto& p = param->update_conn_params;
  Serial.printf("BLE: interval=%.2f ms latency=%u\n", p.conn_int * 1.25f, p.latency);
  if (p.latency > 0 && connParamRequests < 5) {
    connParamRequests++;
    esp_ble_conn_update_params_t req = {};
    memcpy(req.bda, p.bda, sizeof(req.bda));
    req.min_int = 12;   // 12 * 1.25 ms = 15 ms
    req.max_int = 12;
    req.latency = 0;
    req.timeout = 200;  // 2 s
    esp_ble_gap_update_conn_params(&req);
  }
}

static int centerX = 2048, centerY = 2048;

static const char* DIRS16[16] = {
  "N","NNE","NE","ENE","E","ESE","SE","SSE",
  "S","SSW","SW","WSW","W","WNW","NW","NNW"
};

static int readAvg(int pin) {
  long sum = 0;
  for (int i = 0; i < 8; i++) sum += analogRead(pin);
  return (int)(sum / 8);
}

// Normalised deflection of one axis: -1 at the low rail, +1 at the high rail.
static float normAxis(int raw, int centre) {
  int d = raw - centre;
  return d >= 0 ? (float)d / (4095 - centre) : (float)d / centre;
}

// Per-axis 8-way decode with hysteresis. Updates the four key flags in place.
static void decode8(float nx, float ny, bool& up, bool& down, bool& left, bool& right) {
  float ax = fabsf(nx), ay = fabsf(ny);
  bool xHeld = left || right, yHeld = up || down;

  bool xPrimary = ax >= ay;
  float xOn  = xPrimary ? PRIMARY_ON  : DIAG_ON;
  float xOff = xPrimary ? PRIMARY_OFF : DIAG_OFF;
  float yOn  = xPrimary ? DIAG_ON     : PRIMARY_ON;
  float yOff = xPrimary ? DIAG_OFF    : PRIMARY_OFF;

  bool xActive = xHeld ? (ax > xOff) : (ax > xOn);
  bool yActive = yHeld ? (ay > yOff) : (ay > yOn);

  right = xActive && nx > 0;
  left  = xActive && nx < 0;
  down  = yActive && ny > 0;   // ADC Y grows downward
  up    = yActive && ny < 0;
}

static const char* name8(bool up, bool down, bool left, bool right) {
  if (up   && right) return "NE";
  if (down && right) return "SE";
  if (down && left)  return "SW";
  if (up   && left)  return "NW";
  if (up)    return "N";
  if (right) return "E";
  if (down)  return "S";
  if (left)  return "W";
  return "-";
}

// Angle in degrees, 0 = up, clockwise. Returns false if inside the dead zone.
static bool stickAngle(int dx, int dy, float& angleDeg, float& mag) {
  float fx = (float)dx, fy = (float)-dy;
  float r = sqrtf(fx * fx + fy * fy);
  mag = fminf(r / 1900.0f, 1.0f);
  if (r < DEADZONE) return false;
  float a = atan2f(fx, fy) * 180.0f / (float)M_PI;
  if (a < 0) a += 360.0f;
  angleDeg = a;
  return true;
}

// Quantise angle into n equal sectors centred on 0 deg, with hysteresis.
static int quantize(float a, int n, int prev) {
  float width = 360.0f / n;
  int sector = (int)floorf((a + width / 2) / width) % n;
  if (prev >= 0 && sector != prev) {
    float d = a - prev * width;
    while (d > 180) d -= 360;
    while (d < -180) d += 360;
    if (fabsf(d) < width / 2 + HYSTERESIS) return prev;
  }
  return sector;
}

// Key is down over BLE exactly while `want` is true.
static void setKey(uint8_t key, bool want, bool& held) {
  if (want == held) return;
  if (bleKeyboard.isConnected()) {
    if (want) bleKeyboard.press(key); else bleKeyboard.release(key);
  }
  held = want;
}

void setup() {
  Serial.begin(115200);
  pinMode(PIN_SW, INPUT_PULLUP);
  pinMode(PIN_LED, OUTPUT);
  analogReadResolution(12);

  delay(200);
  centerX = readAvg(PIN_X);
  centerY = readAvg(PIN_Y);
  Serial.printf("Intelliv-Touch BLE keyboard. Center X=%d Y=%d\n", centerX, centerY);
  Serial.println("Advertising as 'Intelliv-Touch'. Pair from System Settings > Bluetooth.");
  bleKeyboard.begin();
  BLEDevice::setCustomGapHandler(onGapEvent);
}

void loop() {
  static int  prev16 = -1;
  static bool hUp = false, hDown = false, hLeft = false, hRight = false, hBtn = false;
  static bool wasConnected = false;
  static unsigned long lastPrint = 0;

  bool connected = bleKeyboard.isConnected();
  if (connected != wasConnected) {
    Serial.println(connected ? "BLE: connected" : "BLE: disconnected");
    wasConnected = connected;
    if (connected) connParamRequests = 0;
    else hUp = hDown = hLeft = hRight = hBtn = false;
  }

  int x = readAvg(PIN_X), y = readAvg(PIN_Y);
  bool pressed = digitalRead(PIN_SW) == LOW;

  bool up = hUp, down = hDown, left = hLeft, right = hRight;
  decode8(normAxis(x, centerX), normAxis(y, centerY), up, down, left, right);
  setKey(KEY_DIR_UP,    up,      hUp);
  setKey(KEY_DIR_DOWN,  down,    hDown);
  setKey(KEY_DIR_LEFT,  left,    hLeft);
  setKey(KEY_DIR_RIGHT, right,   hRight);
  setKey(KEY_STICK_BTN, pressed, hBtn);

  // LED: on while any key is held, slow blink while unpaired.
  bool anyKey = up || down || left || right || pressed;
  digitalWrite(PIN_LED, connected ? (anyKey ? HIGH : LOW) : ((millis() / 500) % 2));

  if (millis() - lastPrint >= 100) {
    lastPrint = millis();
    float angle = 0, mag = 0;
    int s16 = stickAngle(x - centerX, y - centerY, angle, mag) ? quantize(angle, 16, prev16) : -1;
    prev16 = s16;
    if (s16 < 0)
      Serial.printf("[%6lu ms] %s X=%4d Y=%4d SW=%-7s disc=--  dir=-    8way=%-3s angle=  ---  mag=%.2f\n",
                    millis(), connected ? "BLE" : "---", x, y, pressed ? "PRESSED" : "up",
                    name8(up, down, left, right), mag);
    else
      Serial.printf("[%6lu ms] %s X=%4d Y=%4d SW=%-7s disc=%2d  dir=%-4s 8way=%-3s angle=%5.1f  mag=%.2f\n",
                    millis(), connected ? "BLE" : "---", x, y, pressed ? "PRESSED" : "up",
                    s16, DIRS16[s16], name8(up, down, left, right), angle, mag);
  }
  delay(POLL_MS);
}
