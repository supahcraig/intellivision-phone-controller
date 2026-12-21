# Touchscreen Controller (intelliv-screen) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Firmware for the ES3C35P ESP32-S3 touchscreen board that shows the current Intellivision overlay as a touch keypad, reads a thumbstick over I2C, and presents the same BLE HID gamepad as `intelliv-touch`, plus a host script that tells it which game is running.

**Architecture:** Arduino framework on PlatformIO. A hand-rolled QSPI panel driver (raw ESP-IDF `spi_master`, modelled on the vendor example) and a tiny I2C driver for the touch block built into the ST77922. Pure logic (title matching, grid hit-testing, axis shaping) lives in a header-only Arduino-free library so it runs under PlatformIO's native Unity tests. Overlays are converted at build time into a LittleFS image. The existing `lib/BleGamepadMin` is shared via `lib_extra_dirs`; a second GATT service carries the game title.

**Tech Stack:** PlatformIO (`~/.platformio/penv/bin/pio`), espressif32 Arduino, ESP-IDF spi_master, Wire, LittleFS, Preferences (NVS), bitbank2/JPEGDEC 1.8.x, Unity (native tests), Python 3 + Pillow (asset tool, run with the PlatformIO venv's python), bleak (bridge).

**Spec:** docs/superpowers/specs/2026-12-20-touchscreen-controller-design.md

## Global Constraints

- HID report descriptor, report layout (16 buttons, int8 X, int8 Y), VID 0xAC05 / PID 0x0A82, appearance 0x03C4 and device name **Intelliv-Touch** are unchanged. `lib/BleGamepadMin` is shared from `intelliv-touch/lib`; any S3-specific change must be `#ifdef`-guarded and `cd intelliv-touch && pio run` must still succeed.
- Button bits: 0-8 keypad 1-9, 9 Clear, 10 0, 11 Enter, 12 side top, 13 side bottom-left, 14 side bottom-right, 15 spare. Stick push-in sets bit 12.
- Board: `esp32-s3-devkitc-1`, 16 MB flash, OPI PSRAM, `-DARDUINO_USB_MODE=1 -DARDUINO_USB_CDC_ON_BOOT=1 -DBOARD_HAS_PSRAM`, partitions `default_16MB.csv` (LittleFS in the `spiffs` slot, 0x360000 bytes). Serial 115200 on `/dev/cu.usbmodem11201`.
- Pins (fixed by the board): QSPI CS 10, SCLK 12, D0 11, D1 13, D2 14, D3 9; backlight 41 (active high); touch I2C SDA 38 / SCL 39 at 400 kHz, touch RST 48, touch INT 47; WS2812 LED 40; boot button 0. External: MCP23017 at **0x27**, stick SW on PA0; ADS1115 at **0x48**, VRx A0, VRy A1, range ±4.096 V; codec at 0x18 is left alone.
- The screen is portrait 320x480. ST77922 column addresses and widths must be multiples of 4.
- Images are never sent over BLE. Fallback keypad is drawn when no overlay matches.
- Firmware never edits `~/sandbox/intelliv-touch` (stale copy). Commit after each task on branch `touchscreen`, push after each commit.
- Root `overlays/` is gitignored (images are downloaded from `overlays.json` urls); the asset tool must download missing ones itself.

## Review Focus

1. Touch report partially read: the ST77922 keeps returning the same stale point if fewer than `maxTouches*8` bytes are read. Test in Task 2 (driver always reads the full block, asserted via a mock Wire log).
2. A keypad touch that starts on one key and slides onto another must not emit two keys; the key latched at touch-down stays until lift. Test in Task 6 (`test_slide_keeps_first_key`).
3. BLE disconnect while a finger or the stick is held: on reconnect the first report must reflect current state, not a stale `lastReport` cache. Test in Task 4 (`lastReport` reset on connect; bench-verified).
4. Game title with no match, an empty string, or an overlay file missing from LittleFS must leave the controller usable: fallback keypad drawn, buttons still work. Tests in Task 7 (`test_match_none`) and Task 6 (missing file path).
5. Fingers landing in the 4-pixel column gutter or exactly on a grid edge: hit test must return exactly one key or none, never two. Test in Task 6 (`test_hit_on_edge_single_key`).

---

## File structure

```
intelliv-screen/
  platformio.ini                 envs: es3c35p (firmware), native (unit tests)
  src/pins.h                     every GPIO, I2C address, layout constant
  src/main.cpp                   setup/loop: poll inputs, build report, drive LED
  src/screen.h/.cpp              layout + drawing (card, fallback keypad, side strip, highlight)
  src/overlays.h/.cpp            LittleFS index.json loader -> OverlayDb for IntvLogic
  src/game_service.h/.cpp        GATT "Game" characteristic + NVS persistence
  lib/IntvLogic/IntvLogic.h      header-only, no Arduino: norm/match, grid hit test, axis shaping
  lib/St77922Qspi/*.h/.cpp       QSPI panel driver (begin, setWindow, pushPixels, fillRect, backlight)
  lib/St77922Touch/*.h/.cpp      touch block driver (begin/reset, read up to N points)
  lib/Ads1115Min/*.h/.cpp        single-shot read of one channel
  lib/Mcp23017Min/*.h/.cpp       configure pull-ups, read GPIOA/GPIOB
  test/test_logic/test_main.cpp  Unity tests for IntvLogic (native)
  tools/make_overlays.py         overlays.json + images -> data/ (LittleFS content)
  tools/test_make_overlays.py    unittest for the tool
  data/                          generated, gitignored
  docs/wiring.svg, docs/wiring.md
  README.md
bridge/screen_push.py            host push (bleak); imports server.current_game
tests/test_screen_push.py        unittest, bleak mocked
```

---

### Task 1: Project skeleton and display bring-up

**Files:**
- Create: `intelliv-screen/platformio.ini`, `intelliv-screen/src/pins.h`, `intelliv-screen/src/main.cpp`, `intelliv-screen/lib/St77922Qspi/St77922Qspi.h`, `intelliv-screen/lib/St77922Qspi/St77922Qspi.cpp`, `intelliv-screen/.gitignore` (`.pio`, `data/`, `wifi_secrets.h`)

**Interfaces:**
- Produces: `class St77922Qspi { void begin(); void setBacklight(uint8_t pct); void setWindow(uint16_t x, uint16_t y, uint16_t w, uint16_t h); void pushPixels(const uint16_t* bigEndianRgb565, size_t count); void fillRect(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t rgb565); void blit(uint16_t x, uint16_t y, uint16_t w, uint16_t h, const uint16_t* bigEndianRgb565); static constexpr uint16_t W = 320, H = 480; }`. `fillRect`/`blit` round `x` down and `w` down to multiples of 4 (as the vendor does). Pixels are RGB565 **byte-swapped** (high byte first) on the wire.
- `pins.h` constants: `PIN_LCD_CS 10, PIN_LCD_SCLK 12, PIN_LCD_D0 11, PIN_LCD_D1 13, PIN_LCD_D2 14, PIN_LCD_D3 9, PIN_LCD_BL 41, PIN_TOUCH_SDA 38, PIN_TOUCH_SCL 39, PIN_TOUCH_RST 48, PIN_TOUCH_INT 47, PIN_RGB_LED 40, PIN_BOOT_BTN 0, I2C_ADDR_MCP 0x27, I2C_ADDR_ADS 0x48, I2C_ADDR_TOUCH 0x55`.

- [ ] **Step 1: Write `platformio.ini`**

```ini
[env:es3c35p]
platform = espressif32
board = esp32-s3-devkitc-1
framework = arduino
board_build.arduino.memory_type = qio_opi
board_build.flash_mode = qio
board_build.psram_type = opi
board_upload.flash_size = 16MB
board_build.partitions = default_16MB.csv
board_build.filesystem = littlefs
monitor_speed = 115200
upload_port = /dev/cu.usbmodem11201
monitor_port = /dev/cu.usbmodem11201
build_flags = -DARDUINO_USB_MODE=1 -DARDUINO_USB_CDC_ON_BOOT=1 -DBOARD_HAS_PSRAM
lib_extra_dirs = ../intelliv-touch/lib
lib_deps = bitbank2/JPEGDEC@^1.8.0
test_ignore = test_logic

[env:native]
platform = native
test_framework = unity
build_flags = -std=c++17
lib_ldf_mode = off
lib_deps =
```
(The native env compiles only `lib/IntvLogic` and `test/test_logic`; use `test_build_src = no`.)

- [ ] **Step 2: Implement `St77922Qspi`** in the two files above, a raw `spi_master` driver on `SPI2_HOST` at 80 MHz, `SPI_MODE0`, half-duplex, bus flags `SPICOMMON_BUSFLAG_MASTER | IOMUX_PINS | QUAD`, CS driven manually as a GPIO (not by the SPI peripheral). Protocol, from the vendor example (github.com/ydedox/st77922, Example_01):
  - Register write: 1-line; `cmd=0x02` (8 bits), `addr=reg<<8` (24 bits), then `len` data bytes.
  - Pixel write: after `setWindow` (regs 0x2A, 0x2B with inclusive 16-bit start/end), QIO mode; first chunk `cmd=0x32`, `addr=0x003C00`, following chunks of the same CS-low burst add `SPI_TRANS_VARIABLE_DUMMY` with no cmd/addr; chunk size 0x4000 pixels; `max_transfer_sz = 0x4000*16+8`.
  - `begin()`: CS/BL as outputs, BL high, bus init, run the init table in Appendix A (each entry: reg, bytes, delay ms), then `setWindow(0,0,320,480)` and MADCTL 0x36 = 0x00 (portrait).
  - `setBacklight`: LEDC PWM on pin 41, 5 kHz, 8-bit.

- [ ] **Step 3: `main.cpp` smoke test**: `begin()`, then paint four horizontal bands (red, green, blue, white) with `fillRect`, and a 4-px black frame; print `"screen: init done"` on Serial.

- [ ] **Step 4: Build and flash**

Run: `cd intelliv-screen && ~/.platformio/penv/bin/pio run -e es3c35p -t upload`
Expected: `[SUCCESS]`; the panel shows the four bands, correct colours, no mirroring (red at the top, USB connector at the bottom edge). Ask the user to confirm colours and orientation if a photo isn't available.

- [ ] **Step 5: Commit**

```bash
git add intelliv-screen && git commit -m "intelliv-screen: project skeleton and ST77922 QSPI display bring-up" && git push
```

---

### Task 2: Touch driver

**Files:**
- Create: `intelliv-screen/lib/St77922Touch/St77922Touch.h`, `.cpp`
- Modify: `intelliv-screen/src/main.cpp`

**Interfaces:**
- Produces: `struct TouchPoint { uint16_t x, y; };` `class St77922Touch { void begin(TwoWire& w, int pinRst, int pinInt); uint8_t read(TouchPoint* out, uint8_t max); }` returning the number of valid points (0..max) in panel-native portrait coordinates (x 0-319, y 0-479). `begin` pulses RST low 20 ms, high, waits 200 ms, and reads register 0x0009 (max touches) once.

- [ ] **Step 1: Implement the driver.** Register map (16-bit big-endian register address, repeated-start read): 0x0010 info byte, bit 3 = report available; 0x0009 max touches (clamp 1..10); 0x0014 report block of `maxTouches*8` bytes, each `[valid:1|rsvd:1|x_h:6] x_l y_h y_l area intensity rsvd rsvd`, valid = bit 7 of byte 0. **Always read the whole block in one `requestFrom`**; a partial read leaves the controller returning the same stale point. If INT (47) is high and the last poll was < 8 ms ago, return 0 without touching the bus.

- [ ] **Step 2: Bench check in `main.cpp`**: on each loop, read up to 2 points; for each, `fillRect(x&~3, y, 4, 4, white)` and print `"touch n=%d  (%d,%d)"` at most every 100 ms.

Run: `pio run -e es3c35p -t upload`, then capture 15 s of serial while touching the four corners.
Expected: top-left prints near (0,0), bottom-right near (319,479), two fingers give `n=2`, lifting gives `n=0` within 50 ms.

- [ ] **Step 3: Commit** `"intelliv-screen: ST77922 built-in touch driver"` and push.

---

### Task 3: Stick and switch over I2C, with axis shaping under test

**Files:**
- Create: `intelliv-screen/lib/Ads1115Min/Ads1115Min.h/.cpp`, `intelliv-screen/lib/Mcp23017Min/Mcp23017Min.h/.cpp`, `intelliv-screen/lib/IntvLogic/IntvLogic.h`, `intelliv-screen/test/test_logic/test_main.cpp`
- Modify: `src/main.cpp`

**Interfaces:**
- `class Ads1115Min { void begin(TwoWire&, uint8_t addr); int16_t readSingle(uint8_t ch); }`: single-shot, ±4.096 V (PGA=001), 860 SPS, blocks until OS bit set (≤ 2 ms), returns the signed 16-bit result.
- `class Mcp23017Min { bool begin(TwoWire&, uint8_t addr); void setPullupsA(uint8_t mask); uint8_t readA(); uint8_t readB(); }` using registers IODIRA 0x00, GPPUA 0x0C, GPIOA 0x12, GPIOB 0x13 (BANK=0).
- `IntvLogic.h` (namespace `intv`, no Arduino includes):
  - `int8_t axisValue(int raw, int centre, int railHigh, bool inDeadZone)` → 0 inside dead zone, else scaled from centre to the rail on that side, clamped -127..127. (Port of `intelliv-touch/src/main.cpp` `axisValue`, with the rail a parameter: ADS full scale for 3.3 V is 26400 counts.)
  - `bool inDeadZone(int dx, int dy, int radius)`.
  - Constants: `ADS_FULL_SCALE_3V3 = 26400`, `DEADZONE_ADS = 150 * 26400 / 4095` (same feel as the 12-bit firmware, ≈ 967).

- [ ] **Step 1: Write failing tests** in `test/test_logic/test_main.cpp` (Unity):

```cpp
void test_axis_centre_is_zero()      { TEST_ASSERT_EQUAL_INT8(0, intv::axisValue(13200, 13200, 26400, true)); }
void test_axis_full_right_is_127()   { TEST_ASSERT_EQUAL_INT8(127, intv::axisValue(26400, 13200, 26400, false)); }
void test_axis_full_left_is_m127()   { TEST_ASSERT_EQUAL_INT8(-127, intv::axisValue(0, 13200, 26400, false)); }
void test_axis_half_right()          { TEST_ASSERT_INT8_WITHIN(1, 64, intv::axisValue(19800, 13200, 26400, false)); }
void test_axis_overrange_clamps()    { TEST_ASSERT_EQUAL_INT8(127, intv::axisValue(27000, 13200, 26400, false)); }
void test_deadzone_edge()            { TEST_ASSERT_TRUE(intv::inDeadZone(900, 0, 967)); TEST_ASSERT_FALSE(intv::inDeadZone(1000, 0, 967)); }
```

- [ ] **Step 2: Run tests, expect compile failure** (`IntvLogic.h` missing).

Run: `cd intelliv-screen && ~/.platformio/penv/bin/pio test -e native`

- [ ] **Step 3: Implement `IntvLogic.h` axis functions**, then the two I2C drivers.

- [ ] **Step 4: Run tests, expect PASS** (same command; all 6 green).

- [ ] **Step 5: Wire into `main.cpp`**: `Wire.begin(38, 39, 400000)`; centre calibration at boot = average of 8 reads per axis; print `X=%d Y=%d SW=%s axisX=%d axisY=%d` every 100 ms. Flash, capture 15 s while moving the stick.
Expected: axis values reach ±127 at the extremes, 0 centred, SW prints PRESSED on push-in. Note which physical direction gives +X and +Y; +Y must be **down** (if the stick is mounted so pushing away reads low, invert in `main.cpp` and comment why).

- [ ] **Step 6: Commit** `"intelliv-screen: thumbstick over ADS1115/MCP23017 with tested axis shaping"` and push.

---

### Task 4: BLE gamepad from the new board

**Files:**
- Modify: `src/main.cpp`; possibly `intelliv-touch/lib/BleGamepadMin/*` (guarded)

**Interfaces:**
- Consumes: `BleGamepadMin gamepad("Intelliv-Touch", "DIY", 100); begin(); isConnected(); setState(buttons, x, y); sendReport();` and `BLEDevice::setCustomGapHandler` with the latency-0 request copied from `intelliv-touch/src/main.cpp`.
- Produces: `static void clearBonds()` (copied), triggered when PA0 is low at boot **or** a touch is present at boot; `static void setLed(uint8_t r,g,b)` via `neopixelWrite(40, ...)`.

- [ ] **Step 1: Build with the shared lib**: `pio run -e es3c35p`. If Bluedroid headers differ on S3, fix inside `#ifdef CONFIG_IDF_TARGET_ESP32S3` and confirm `cd ../intelliv-touch && pio run` still passes.

- [ ] **Step 2: Report loop**: buttons = `BTN_SIDE_TOP` when PA0 low; X/Y from Task 3; send on change or every 1000 ms keepalive (as today); on a connect edge reset `lastReport` to a value that cannot match so the first report always goes out. LED: pulse blue while advertising, dim green when connected, white flashes during bond clear.

- [ ] **Step 3: Pair with the Mac.** The Mac still holds the old controller's bond: run `blueutil --unpair <addr>` for the old Intelliv-Touch first (or forget it in System Settings), then pair the new board. In OpenEmu > Preferences > Controls confirm the stick moves the disc and push-in is Button 13.

- [ ] **Step 4: Commit** `"intelliv-screen: BLE gamepad with stick, push-in and hold-at-boot pairing reset"` and push.

---

### Task 5: Overlay asset pipeline

**Files:**
- Create: `intelliv-screen/tools/make_overlays.py`, `intelliv-screen/tools/test_make_overlays.py`

**Interfaces:**
- CLI: `python make_overlays.py --db ../overlays.json --images ../overlays --out data`. Exit 0; writes `data/index.json` and `data/<slug>.jpg`.
- Functions (importable): `slug(title: str) -> str` (lowercase, non-alphanumerics → `-`, trimmed); `crop_box(grid: dict, size: tuple[int,int]) -> tuple[int,int,int,int]` (outer grid edges in pixels; fractions × size when a value ≤ 1); `fit(size, box=(320, 400)) -> (w, h)` preserving aspect, `w` rounded **down to a multiple of 4**; `grid_fractions(grid, crop_box) -> {"cols": [4 floats], "rows": [5 floats]}` relative to the cropped image; `build(db, images_dir, out_dir, fetch=urllib) -> list[dict]`.
- `index.json` schema: `{"games": [{"titles": [...], "file": "bomb-squad.jpg", "w": 268, "h": 400, "grid": {"cols": [...4], "rows": [...5]}, "side": {"top": "...", "bl": "...", "br": "..."} | null, "labels": [...] | []}]}`.
- Output JPEGs: baseline (not progressive), quality 85, RGB.

- [ ] **Step 1: Install Pillow in the PlatformIO venv**: `~/.platformio/penv/bin/pip install pillow`.

- [ ] **Step 2: Write failing tests** (`unittest`, run as `~/.platformio/penv/bin/python -I tools/test_make_overlays.py`):

```python
def test_slug(self): self.assertEqual(slug("TRON - Deadly Discs"), "tron-deadly-discs")
def test_crop_box_pixels(self): self.assertEqual(crop_box({"cols":[44,124,206,291],"rows":[136,229,338,429,494]}, (338,538)), (44,136,291,494))
def test_crop_box_fractions(self): self.assertEqual(crop_box({"cols":[0.11,0.37,0.62,0.89],"rows":[0.26,0.44,0.63,0.8,0.92]}, (300,500)), (33,130,267,460))
def test_fit_multiple_of_4(self): self.assertEqual(fit((247,358)), (272,400))        # floor(247*400/358)=275 -> down to 272
def test_fit_wide_image(self): self.assertEqual(fit((800,400)), (320,160))
def test_grid_fractions_edges(self):
    g = grid_fractions({"cols":[44,124,206,291],"rows":[136,229,338,429,494]}, (44,136,291,494))
    self.assertAlmostEqual(g["cols"][0], 0.0); self.assertAlmostEqual(g["cols"][3], 1.0); self.assertAlmostEqual(g["rows"][4], 1.0)
def test_build_writes_index_and_jpeg(self):  # tmp dir, a generated 338x538 RGB image, no url fetch
    ...assert index.json has one game, file exists, PIL.open(file).size == (w, h), w % 4 == 0, format == "JPEG"
def test_build_downloads_missing(self):  # fetch stub records the url and writes a tiny image
```

- [ ] **Step 3: Run, expect ImportError.** **Step 4: Implement.** **Step 5: Run, expect all PASS.**

- [ ] **Step 6: Generate real assets and upload the filesystem**

Run: `cd intelliv-screen && ~/.platformio/penv/bin/python tools/make_overlays.py --db ../overlays.json --images ../overlays --out data && ~/.platformio/penv/bin/pio run -e es3c35p -t uploadfs`
Expected: 9 JPEGs + index.json, total well under 3 MB; uploadfs `[SUCCESS]`.

- [ ] **Step 7: Commit** `"intelliv-screen: build-time overlay asset tool (LittleFS index + JPEGs)"` and push. `data/` stays ignored.

---

### Task 6: Overlay rendering and the touch keypad

**Files:**
- Create: `src/overlays.h/.cpp`, `src/screen.h/.cpp`
- Modify: `lib/IntvLogic/IntvLogic.h`, `test/test_logic/test_main.cpp`, `src/main.cpp`

**Interfaces:**
- `IntvLogic.h` additions:
  - `struct Grid { float cols[4]; float rows[5]; };` `struct Rect { int x, y, w, h; };` `struct TouchPointLite { int x, y; };`
  - `int keypadHit(const Grid&, const Rect& card, int tx, int ty)` → 0..11 (row-major: 1 2 3 / 4 5 6 / 7 8 9 / Clear 0 Enter) or -1. Edges: a point on a shared edge belongs to the lower-index cell; outside the outer edges → -1.
  - `int sideHit(int tx, int ty)` → 12, 13, 14 for the three bottom zones (`y >= 400`, thirds of 320) or -1.
  - `struct TouchState { int latched[2]; }` and `uint16_t touchButtons(TouchState&, const Grid&, const Rect& card, const TouchPointLite* pts, int n)`: a finger latches the button it landed on and keeps it until lift, even if it slides; a second finger on a keypad key while one keypad key is held is ignored; side buttons combine freely.
- `overlays.h`: `struct Overlay { String titles[6]; uint8_t nTitles; String file; uint16_t w, h; intv::Grid grid; String side[3]; bool hasSide; };` `bool loadOverlayIndex(std::vector<Overlay>&)` from `/index.json` (ArduinoJson is **not** used; parse with the Arduino core's `cJSON` from ESP-IDF, available as `#include <cJSON.h>`).
- `screen.h`: `class Screen { void begin(St77922Qspi&); void showOverlay(const Overlay*); /* nullptr = fallback */ void showSide(const Overlay*); void highlight(int button, bool on); intv::Rect cardRect() const; }`. `showOverlay` decodes the JPEG from LittleFS with JPEGDEC (`setPixelType(RGB565_BIG_ENDIAN)`, draw callback → `blit`), centred in 320x400, black elsewhere; fallback draws a 3x4 grid of outlined cells with large digits using the Adafruit-style 5x7 font scaled 4x (a 60-byte digit font table in `screen.cpp` is fine). `highlight` draws/erases a 3-px inverted border around the cell.

- [ ] **Step 1: Write failing Unity tests**

```cpp
static const intv::Grid G = {{0.f, .333f, .667f, 1.f}, {0.f, .25f, .5f, .75f, 1.f}};
static const intv::Rect CARD = {26, 0, 268, 400};
void test_hit_key1_topleft()        { TEST_ASSERT_EQUAL(0, intv::keypadHit(G, CARD, 30, 5)); }
void test_hit_enter_bottomright()   { TEST_ASSERT_EQUAL(11, intv::keypadHit(G, CARD, 290, 395)); }
void test_hit_outside_card()        { TEST_ASSERT_EQUAL(-1, intv::keypadHit(G, CARD, 5, 100)); }
void test_hit_on_edge_single_key()  { int x = CARD.x + (int)(.333f * CARD.w); TEST_ASSERT_EQUAL(0, intv::keypadHit(G, CARD, x, 5)); }
void test_side_zones()              { TEST_ASSERT_EQUAL(12, intv::sideHit(10, 450)); TEST_ASSERT_EQUAL(13, intv::sideHit(160, 450)); TEST_ASSERT_EQUAL(14, intv::sideHit(310, 450)); TEST_ASSERT_EQUAL(-1, intv::sideHit(160, 399)); }
void test_slide_keeps_first_key()   { intv::TouchState s{}; intv::TouchPointLite p{30,5}; TEST_ASSERT_EQUAL_HEX16(1<<0, intv::touchButtons(s,G,CARD,&p,1)); p = {200,5}; TEST_ASSERT_EQUAL_HEX16(1<<0, intv::touchButtons(s,G,CARD,&p,1)); TEST_ASSERT_EQUAL_HEX16(0, intv::touchButtons(s,G,CARD,&p,0)); }
void test_second_keypad_finger_ignored() { intv::TouchState s{}; intv::TouchPointLite p[2] = {{30,5},{200,5}}; TEST_ASSERT_EQUAL_HEX16(1<<0, intv::touchButtons(s,G,CARD,p,2)); }
void test_key_plus_side_button()    { intv::TouchState s{}; intv::TouchPointLite p[2] = {{30,5},{160,450}}; TEST_ASSERT_EQUAL_HEX16((1<<0)|(1<<13), intv::touchButtons(s,G,CARD,p,2)); }
```

- [ ] **Step 2: Run, expect failure. Step 3: Implement the IntvLogic additions. Step 4: Run, expect PASS.**

- [ ] **Step 5: Implement `overlays.cpp` and `screen.cpp`**; in `main.cpp` mount LittleFS, load the index, show the first overlay at boot (temporary until Task 7), feed touch points through `touchButtons` and OR the result into `buttons`; call `highlight` after `sendReport`. Missing file or decode failure → fallback keypad and a Serial warning, never a halt.

- [ ] **Step 6: Bench**: flash, confirm the Bomb Squad card appears centred within 1 s of boot, taps light the right cell and OpenEmu's Controls pane shows Buttons 1-12 for the twelve keys, 13-15 for the bottom strip. Temporarily rename `index.json` on the device (or flash an empty filesystem) and confirm the fallback keypad appears.

- [ ] **Step 7: Commit** `"intelliv-screen: overlay card rendering and touch keypad with tested hit logic"` and push.

---

### Task 7: Game selection service and title matching

**Files:**
- Create: `src/game_service.h/.cpp`
- Modify: `lib/IntvLogic/IntvLogic.h`, `test/test_logic/test_main.cpp`, `src/main.cpp`

**Interfaces:**
- `IntvLogic.h`: `void normTitle(const char* in, char* out, size_t outLen)` (lowercase, every run of non-alphanumerics dropped, as `index.html`'s `norm`); `template<class F> int matchTitle(const char* title, int nGames, F aliasesOf)` where `aliasesOf(i, j)` returns alias `j` of game `i` or nullptr; returns the game index whose alias has the **longest** normalised length among those where either normalised string contains the other; -1 if none or if the normalised title is empty.
- `game_service.h`: `class GameService { void begin(BLEServer*, std::function<void(const String&)> onGame); String current(); }`. Service UUID `6e400001-a5a5-4d2e-9d32-1b7d5c6e0001`, characteristic UUID `6e400002-a5a5-4d2e-9d32-1b7d5c6e0001`, properties READ | WRITE | WRITE_NR, encryption required to match the HID service. Value persisted in NVS namespace `screen`, key `game` (Preferences); on `begin` the stored value is applied via `onGame`.
- Consumes: `BleGamepadMin` must expose its `BLEServer*` — add `BLEServer* server() const` to the shared lib (additive, harmless to the classic build). The service is created **after** `gamepad.begin()` so HID handles are unchanged; verify with the Mac still pairing and OpenEmu bindings intact.

- [ ] **Step 1: Failing tests**

```cpp
static const char* ALIASES[][4] = {{"Bomb Squad",0,0,0},{"TRON - Deadly Discs","Tron Deadly Discs",0,0},{"Advanced Dungeons & Dragons","AD&D Cloudy Mountain","Dungeons & Dragons",0}};
static const char* aliasOf(int i, int j) { return j < 4 ? ALIASES[i][j] : nullptr; }
void test_norm()                 { char b[64]; intv::normTitle("TRON - Deadly Discs (1981)", b, sizeof b); TEST_ASSERT_EQUAL_STRING("trondeadlydiscs1981", b); }
void test_match_exact()          { TEST_ASSERT_EQUAL(0, intv::matchTitle("Bomb Squad", 3, aliasOf)); }
void test_match_substring()      { TEST_ASSERT_EQUAL(1, intv::matchTitle("Tron Deadly Discs (1981)(Mattel)", 3, aliasOf)); }
void test_match_longest_wins()   { TEST_ASSERT_EQUAL(2, intv::matchTitle("Advanced Dungeons & Dragons: Cloudy Mountain", 3, aliasOf)); }
void test_match_none()           { TEST_ASSERT_EQUAL(-1, intv::matchTitle("Astrosmash", 3, aliasOf)); TEST_ASSERT_EQUAL(-1, intv::matchTitle("", 3, aliasOf)); }
```

- [ ] **Step 2-4: Run (fail), implement, run (pass).**

- [ ] **Step 5: Implement `GameService`** and hook it in `main.cpp`: on write → match → `screen.showOverlay(match >= 0 ? &db[match] : nullptr)`; log `"game: '<title>' -> <alias or fallback>"`.

- [ ] **Step 6: Bench with a generic BLE tool** (e.g. LightBlue on the phone or `bleak` one-liner from the Mac): write `"Night Stalker"` to the characteristic → the card switches; write `"Pong"` → fallback keypad; power-cycle → last card returns. Re-check OpenEmu bindings still work after the GATT change (macOS may need a forget-and-re-pair once; document if so).

- [ ] **Step 7: Commit** `"intelliv-screen: Game GATT characteristic with tested title matching and NVS persistence"` and push.

---

### Task 8: Host push bridge

**Files:**
- Create: `bridge/screen_push.py`, `tests/test_screen_push.py`
- Modify: `pi/runcommand-onstart.sh` (start the bridge if not running, Pi only), `pi/runcommand-onend.sh` if needed

**Interfaces:**
- `screen_push.py`: imports `server.current_game` (add repo root to `sys.path`). `async def run(poll_s=1.0, name="Intelliv-Touch", client_factory=BleakClient, scanner=BleakScanner, game_fn=current_game, log=print)`: find the device by name, connect, write the title when it changes (UTF-8, ≤ 64 bytes, truncated), re-scan/reconnect on disconnect with 2 s backoff, exit cleanly on SIGINT. Characteristic UUID as in Task 7. CLI: `python3 bridge/screen_push.py [--once]`.
- Pure helper: `def encode_title(title: str | None) -> bytes` (None/empty → `b""`, else UTF-8 cut to 64 bytes on a character boundary).

- [ ] **Step 1: Failing tests** (`python3 -I tests/test_screen_push.py`, bleak replaced by fakes so the test needs no bleak install):

```python
def test_encode_empty(self): self.assertEqual(encode_title(None), b""); self.assertEqual(encode_title(""), b"")
def test_encode_truncates_64(self): self.assertEqual(len(encode_title("x"*100)), 64)
def test_pushes_on_change_only(self):  # fake client records writes; game_fn yields A, A, B, then stop
    self.assertEqual(writes, [b"A", b"B"])
def test_reconnects_after_disconnect(self):  # fake client raises BleakError once; expect a second connect
```

- [ ] **Step 2-4: Run (fail), implement, run (pass).** Install bleak for real use: `python3 -m pip install --user bleak` on the Mac; `sudo pip3 install bleak` on the Pi (Python 3.7: pin `bleak<0.21`).

- [ ] **Step 5: Mac test (the gate from the spec).** With the board paired and connected, run `python3 bridge/screen_push.py`, launch a game in OpenEmu, expect the card to change within 2 s and a log line. **If macOS refuses** (cannot discover the peripheral or GATT write errors because the system owns the HID connection), stop here, record the exact error in the README's bridge section, and proceed to Task 8b.

- [ ] **Step 6: Commit** `"bridge: push the running game's title to the touchscreen controller over BLE"` and push.

---

### Task 8b (only if Task 8 step 5 failed on the Mac): Wi-Fi listener fallback

**Files:**
- Create: `src/net_game.h/.cpp`, `src/wifi_secrets.h.example` (`#define WIFI_SSID "" / WIFI_PASS "" / SERVER_HOST "192.168.1.x" / SERVER_PORT 8765`); `wifi_secrets.h` is gitignored.

**Interfaces:**
- `class NetGame { void begin(std::function<void(const String&)> onGame); void loop(); }`: joins Wi-Fi, opens a WebSocket client to `server.py` (same port and path the phone page uses; read them from `index.html`), handles `{"game": "<title>"}` messages by calling `onGame`, reconnects with backoff. Use the Arduino core's `WiFi` and a minimal hand-rolled WebSocket client (text frames only, masking required) — no new library — or `links2004/WebSockets` if hand-rolling exceeds ~150 lines.
- BLE and Wi-Fi coexist on the S3; verify report latency stays unchanged with the OpenEmu latency view.

- [ ] Steps: implement, bench (start a game in OpenEmu, card changes), commit `"intelliv-screen: Wi-Fi fallback listener for the server's game push"`, push.

---

### Task 9: Documentation and wiring diagram

**Files:**
- Create: `intelliv-screen/README.md`, `intelliv-screen/docs/wiring.svg`, `intelliv-screen/docs/wiring.md`
- Modify: root `README.md` (add a short pointer section, no rewriting of existing prose), `intelliv-touch/README.md` (one paragraph: that board is retired, see intelliv-screen)

- [ ] **Step 1: `wiring.svg`** in the style of `intelliv-touch/docs/wiring.svg`: the S3's 4-pin I2C port, the breadboard junction, the MCP23017 board (ribbon: VCC red, GND black, SDA green, SCL yellow; INTA/INTB unconnected; PA0 to stick SW), the ADS1115 (VDD, GND, SDA, SCL, ADDR→GND, A0←VRx, A1←VRy) and the stick fed from 3V3. Render check with headless Chrome: `"/Applications/Google Chrome.app/Contents/MacOS/Google Chrome" --headless=new --disable-gpu --no-first-run --window-size=1000,1000 --screenshot=/private/tmp/claude-501/s/825644266513/scratchpad/wiring.png file://$PWD/intelliv-screen/docs/wiring.svg` and view the PNG.

- [ ] **Step 2: `wiring.md`**: the per-connection tables from the design session (S3↔MCP ribbon, MCP↔ADS, MCP↔stick, ADS↔stick, ADS straps), I2C address table, the "VRx must never touch SCL" lesson.

- [ ] **Step 3: `README.md`** sections: What this is; Hardware (board facts, DevKitC-1 unused, link to wiring); Build and flash (pio env, `make_overlays.py`, `uploadfs`); Pairing (forget the old Intelliv-Touch first; hold-at-boot reset); Game push (bridge on Mac/Pi, Wi-Fi fallback if built); Troubleshooting (touch address, stale touch, 4-px alignment).

- [ ] **Step 4: Commit** `"intelliv-screen: README, wiring diagram and pointers from the older READMEs"` and push.

---

## Appendix A: ST77922 init table (vendor Example_01, verbatim)

Each row is `{reg, bytes, len, delay_ms}`.

```c
    {0xF1, (uint8_t []){0x00}, 1, 0},
    {0x60, (uint8_t []){0x00, 0x00, 0x00}, 3, 0},
    {0x65, (uint8_t []){0x80}, 1, 0},
    {0x79, (uint8_t []){0x06}, 1, 0},
    {0x7B, (uint8_t []){0x00, 0x08, 0x08}, 3, 0},
    {0x80, (uint8_t []){0x55, 0x62, 0x2F, 0x17, 0xF0, 0x52, 0x70, 0xD2, 0x52, 0x62, 0xEA}, 11, 0},
    {0x81, (uint8_t []){0x26, 0x52, 0x72, 0x27}, 4, 0},
    {0x84, (uint8_t []){0x92, 0x25}, 2, 0},
    {0x87, (uint8_t []){0x10, 0x10, 0x58, 0x00, 0x02, 0x3A}, 6, 0},
    {0x88, (uint8_t []){0x00, 0x00, 0x2C, 0x10, 0x04, 0x00, 0x00, 0x00, 0x01, 0x01, 0x01, 0x01, 0x01, 0x00, 0x06}, 15, 0},
    {0x89, (uint8_t []){0x00, 0x00, 0x00}, 3, 0},
    {0x8A, (uint8_t []){0x13, 0x00, 0x2C, 0x00, 0x00, 0x2C, 0x10, 0x10, 0x00, 0x3E, 0x19}, 11, 0},
    {0x8B, (uint8_t []){0x15, 0xB1, 0xB1, 0x44, 0x96, 0x2C, 0x10, 0x97, 0x8E}, 9, 0},
    {0x8C, (uint8_t []){0x1D, 0xB1, 0xB1, 0x44, 0x96, 0x2C, 0x10, 0x50, 0x0F, 0x01, 0xC5, 0x12, 0x09}, 13, 0},
    {0x8D, (uint8_t []){0x0C}, 1, 0},
    {0x8E, (uint8_t []){0x33, 0x01, 0x0C, 0x13, 0x01, 0x01}, 6, 0},
    {0xB3, (uint8_t []){0x00, 0x30}, 2, 0},
    {0xF1, (uint8_t []){0x00}, 1, 0},
    {0x71, (uint8_t []){0xC0}, 1, 0},
    {0x66, (uint8_t []){0x02, 0x3F}, 2,  0},
    {0xBE, (uint8_t []){0x1E, 0x00, 0x9D}, 3, 0},
    {0x70, (uint8_t []){0x01, 0xA6, 0x11, 0x40, 0xE0, 0x00, 0x11, 0x60, 0x11, 0x00, 0x00, 0x1A}, 12, 0},
    {0x90, (uint8_t []){0x04, 0x04, 0x55, 0x74, 0x00, 0x40, 0x43, 0x2D, 0x2D}, 9, 0},
    {0x91, (uint8_t []){0x04, 0x04, 0x55, 0x75, 0x00, 0x40, 0x42, 0x2D, 0x2D}, 9, 0},
    {0x92, (uint8_t []){0x04, 0x44, 0x55, 0xC0, 0x06, 0x00, 0x07, 0x05, 0x90, 0x2D}, 10, 0},
    {0x93, (uint8_t []){0x04, 0x43, 0x11, 0x00, 0x00, 0x00, 0x00, 0x05, 0x90, 0x2D}, 10, 0},
    {0x94, (uint8_t []){0x00, 0x00, 0x00, 0x00, 0x00, 0x00}, 6, 0},
    {0x95, (uint8_t []){0x96, 0x16, 0x00, 0x00, 0xFF}, 5, 0},
    {0x96, (uint8_t []){0x44, 0x53, 0x03, 0x12, 0x23, 0x24, 0x06, 0x05, 0x9A, 0x2D, 0x00, 0x44}, 12, 0},
    {0x97, (uint8_t []){0x44, 0x53, 0x47, 0x56, 0x20, 0x20, 0x02, 0x01, 0x9A, 0x2D, 0x00, 0x44}, 12, 0},
    {0xBA, (uint8_t []){0x55, 0x9A, 0x2D, 0x9A, 0x2D}, 5, 0},
    {0x9A, (uint8_t []){0x40, 0x00, 0x06, 0x00, 0x00, 0x00, 0x00}, 7, 0},
    {0x9B, (uint8_t []){0x00, 0x00, 0x06, 0x00, 0x00, 0x00, 0x00}, 7, 0},
    {0x9C, (uint8_t []){0x5C, 0x12, 0x00, 0x00, 0x10, 0x12, 0x00, 0x00, 0x10, 0x02, 0x00, 0x00, 0x00}, 13, 0},
    {0x9D, (uint8_t []){0x8A, 0x51, 0x00, 0x00, 0x00, 0x80, 0x1E, 0x01}, 8, 0},
    {0x9E, (uint8_t []){0x51, 0x00, 0x00, 0x00, 0x80, 0x1E, 0x01}, 7, 0},
    {0xB4, (uint8_t []){0x1D, 0x1C, 0x1E, 0x0B, 0x14, 0x02, 0x13, 0x09, 0x1E, 0x00, 0x1E, 0x10}, 12, 0},
    {0xB5, (uint8_t []){0x1D, 0x1C, 0x1E, 0x0A, 0x15, 0x03, 0x11, 0x08, 0x1E, 0x01, 0x1E, 0x12}, 12, 0},
    {0xB6, (uint8_t []){0x77, 0x77, 0x00, 0x0A, 0xFF, 0x0A, 0xFF}, 7, 0},
    {0x86, (uint8_t []){0xC6, 0x04, 0xB1, 0x02, 0x58, 0x12, 0x58, 0x0C, 0x13, 0x01, 0xA5, 0x00, 0xA5, 0xA5}, 14, 0},
    {0xB7, (uint8_t []){0x07, 0x0A, 0x0E, 0x06, 0x05, 0x03, 0x2B, 0x03, 0x03, 0x42, 0x07, 0x10, 0x10, 0x2E, 0x3F, 0x0D}, 16, 0},
    {0xB8, (uint8_t []){0x07, 0x0A, 0x0D, 0x05, 0x05, 0x02, 0x2B, 0x02, 0x03, 0x42, 0x06, 0x10, 0x0F, 0x2E, 0x3F, 0x0D}, 16, 0},
    {0xB9, (uint8_t []){0x23, 0x23}, 2, 0},
    {0xBF, (uint8_t []){0x10, 0x14, 0x14, 0x0B, 0x0B, 0x0B}, 6, 0},
    {0xF2, (uint8_t []){0x00}, 1, 0},
    {0x73, (uint8_t []){0x04, 0xDA, 0x12, 0x54, 0x47}, 5, 0},
    {0x77, (uint8_t []){0x6B, 0x5B, 0xFD, 0xC3, 0xC5}, 5, 0},
    {0x7A, (uint8_t []){0x15, 0x27}, 2, 0},
    {0x7B, (uint8_t []){0x04, 0x57}, 2, 0},
    {0x7E, (uint8_t []){0x01, 0x0E}, 2, 0},
    {0xBF, (uint8_t []){0x36}, 1, 0},
    {0xE3, (uint8_t []){0x40, 0x40}, 2, 0},
    {0xF0, (uint8_t []){0x00}, 1, 0},
    {0xD0, (uint8_t []){0x00}, 1, 0},
    {0x2A, (uint8_t []){0x00, 0x00, 0x01, 0x3F}, 4, 0},
    {0x2B, (uint8_t []){0x00, 0x00, 0x01, 0xDF}, 4, 0},
    {0x21, (uint8_t []){0x00}, 0, 0},
    {0x11, (uint8_t []){0x00}, 0, 120},
    {0x29, (uint8_t []){0x00}, 0, 0},
    {0x2C, (uint8_t []){0x00}, 0, 0},
    {0x3A, (uint8_t []){0x01}, 1, 0},
    {0x36, (uint8_t []){0x00}, 1, 0},
    {0x35, (uint8_t []){0x01}, 1, 20},
```
