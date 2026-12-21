# Touchscreen controller on the ES3C35P: design

Date: 2026-12-20. Branch: `touchscreen`. Status: approved by the user 2026-12-20.

## Intent

Replace the phone-plus-server controller with a dedicated hand controller: a
3.5" capacitive touchscreen that shows the current game's overlay card as a
3x4 keypad, a physical thumbstick as the 16-way disc, and nothing on the host
beyond what already exists. It pairs as the same Bluetooth LE gamepad the
`intelliv-touch` firmware presents today, so OpenEmu (Mac) and jzIntv
(RetroPie) keep their existing bindings. This is the "dedicated controller"
item on the root README's roadmap.

## Goals

- Keypad on screen: the game's overlay image with a touch hit grid that drives
  the twelve keypad bits of the existing HID report.
- Side buttons as touch zones along the bottom edge until physical buttons
  exist.
- Thumbstick on an ADS1115 over I2C drives X/Y exactly as today (dead zone,
  int8 -127..127, +Y down); its push switch, read via an MCP23017, is the
  top side button, as today.
- The host tells the controller which game is running (push model); the
  controller switches overlays in under a second.
- Identical HID descriptor, VID/PID, appearance and device name to
  `intelliv-touch`, so OpenEmu's cookie-keyed bindings and the RetroPie
  runcommand hook work unchanged.
- Latency: touch-down to HID report sent in a few milliseconds; no UI
  framework between the touch controller and the report.

## Non-goals (this round)

- On-screen game picker. Wanted long term; the push bridge comes first and
  the design must leave room for a picker later (see Game selection).
- Audio, microphone, microSD, battery gauge. The board has them; unused.
- LVGL or any UI toolkit.
- USB HID. Bluetooth LE only, like today.
- Physical side buttons. Pins are reserved on the MCP23017 (PA1 onward).
- Player 2.

## Anti-goals

- Anything that changes the HID report descriptor or its element order. It
  is final-shape on purpose; OpenEmu bindings break if it moves.
- Pushing images over BLE. A 320x480 image is ~300 KB and would take 15-30 s
  per game switch. Images live in the board's flash; the host sends a name.
- A host daemon that must run for the controller to work at all. The
  controller is a complete gamepad without the push bridge; the bridge only
  changes which card is shown.

## Hardware (verified on the bench 2026-12-20)

LCDWIKI **ES3C35P**: ESP32-S3 N16R8 (16 MB flash, 8 MB octal PSRAM), 320x480
IPS, ST77922 over QSPI (CLK 12, D0-D3 = 11/13/14/9, CS 10, no reset GPIO),
backlight PWM GPIO 41, capacitive touch on I2C (SDA 38, SCL 39, RST 48,
INT 47), ES8311 codec at 0x18 on the same bus, WS2812 LED GPIO 40, boot
button GPIO 0, battery sense GPIO 8. Native USB: `/dev/cu.usbmodem11201`.
The user's separate ESP32-S3-DevKitC-1 is not used.

External, on the touch I2C bus through a breadboard junction off the board's
4-pin I2C port:

| Device | Addr | Wiring |
|---|---|---|
| Waveshare MCP23017 board | 0x27 (fixed on the board) | ribbon: VCC, GND, SDA, SCL; INTA/INTB unconnected. Stick SW on PA0, internal pull-up, active low |
| ADS1115 | 0x48 (ADDR to GND) | VDD 3V3, stick VRx on A0, VRy on A1, ALRT unused |
| HW-504 thumbstick | | fed from 3V3 (not 5 V), GND, VRx, VRy, SW |

All of this was verified with an I2C scanner sketch running on the ES3C35P
itself (not the DevKitC-1): on SDA 38 / SCL 39 at 400 kHz it found the
on-board codec (0x18), the MCP23017 (0x27) and the ADS1115 (0x48) on the one
bus, read the stick sweeping 0 to 3.3 V on A0/A1 and the push switch on PA0.
The board's I2C port supplies 3.3 V (measured on the breadboard rail), so no
level shifting is needed.

Touch controller: did **not** answer at 0x55 or 0x38 while GPIO 48 was left
floating. Vendor pages disagree on its address; the builder must drive GPIO
48 high, rescan, and implement whichever chip answers (0x38 is FT6x36-style,
0x55 is the vendor's claim for the ST77922 touch half).

## Approaches considered

1. **Arduino framework + Arduino_GFX, hand-rolled UI** (chosen). PlatformIO,
   same toolchain and BLE library as `intelliv-touch`. Overlay JPEGs decoded
   onto the panel, a fixed hit grid for the keypad. Fewest moving parts and
   the shortest touch-to-report path. Chosen because the on-screen UI is a
   fixed grid plus, later, a list.
2. **Arduino + Arduino_GFX + LVGL.** Nicer menus and animation for free, but
   adds a tick loop between touch and report, and the vendor demo pins
   LVGL 8 while current tooling assumes 9. Rejected for now; nothing stops
   adding it later for the picker if the hand-rolled list is painful.
3. **Native ESP-IDF** (esp_lcd, esp_lvgl_port, esp_hidd). Most robust long
   term but discards the PlatformIO flow, `lib/BleGamepadMin` and the README
   the user already has. Rejected.

## Design

### Repository layout

- `intelliv-screen/` beside `intelliv-touch/`: its own PlatformIO project
  (`board = esp32-s3-devkitc-1`, 16 MB flash, OPI PSRAM, USB CDC on boot,
  `huge_app` or a custom partition table with a LittleFS data partition).
  `lib_extra_dirs = ../intelliv-touch/lib` so `BleGamepadMin` is shared, not
  copied. If the S3 needs a change in that library, make it conditional and
  keep the classic ESP32 build green.
- `intelliv-screen/tools/make_overlays.py`: build-time asset generator (below).
- `intelliv-screen/docs/wiring.svg` + `wiring.md`: the I2C chain above, in the
  style of `intelliv-touch/docs/wiring.svg`.
- `bridge/screen_push.py` (name is the builder's call): the host-side push.
- `intelliv-screen/README.md`; a short pointer added to the root README and
  `intelliv-touch/README.md`.
- The I2C scanner spike stays out of the repo.

### Overlay assets

`make_overlays.py` reads the root `overlays.json` and `overlays/*.jpg` (the
same files the phone page uses) and produces a LittleFS image containing:

- one JPEG per game, cropped to the outer edges of its grid (so the card
  fills the keypad area) and scaled to fit the keypad area (see Layout),
  baseline JPEG so a small decoder (JPEGDEC) handles it;
- `index.json`: for each game, its `titles` list, the file name, and the grid
  as fractions of the cropped image (3 column edges become 4 x-fractions,
  5 y-fractions), plus the `side` labels and the `labels` row if present.
  Games with no grid use `default_grid`.

A game with no overlay falls back to a generated plain 3x4 keypad drawn by
the firmware (digits 1-9, Clear, 0, Enter). The host's title matching reuses
the `titles` list the server already uses.

### Screen layout (portrait, 320 wide x 480 tall)

```
+------------------------+  y=0
|                        |
|   overlay card, fit    |   keypad area 320x400, card centred,
|   inside 320x400,      |   aspect preserved, 3x4 hit grid from
|   aspect preserved     |   the game's grid fractions
|                        |
+--------+-------+-------+  y=400
|  TOP   | BOT-L | BOT-R |   side buttons, 3 zones, 80 px tall,
+--------+-------+-------+   labelled from `side` when the game has it
```

The overlay cards are roughly 2:3 after cropping, so a card fitted to 400 px
tall is about 270 px wide. Pressed keys get a cheap visible acknowledgement
(an inverted or outlined rectangle), drawn after the HID report is sent,
never before.

### Input and the HID report

Keep the report packing of `intelliv-touch/src/main.cpp`: 16 button bits in
the order BTN_KEY_1..9, CLEAR, 0, ENTER, SIDE_TOP, SIDE_BOTTOM_LEFT,
SIDE_BOTTOM_RIGHT, SPARE; int8 X, Y.

- **Touch**: poll the touch controller (or use INT on GPIO 47) for up to two
  points. Each point inside the keypad area maps to one keypad bit by the
  grid; inside the side strip, to one side bit. A real Intellivision lets
  you hold a side button while pressing a key, so two simultaneous points
  are supported; a second keypad key while one is held is ignored.
- **Stick**: ADS1115 single-shot at the fastest data rate, alternating A0
  and A1, ±4.096 V range; convert to the same int8 range and dead zone
  behaviour as today (dead zone radius expressed as a fraction of full
  scale so it matches the 12-bit firmware's feel).
- **Stick switch**: MCP23017 GPIOA bit 0, pull-up enabled, sets SIDE_TOP
  (as today). PA1..PB7 reserved for physical side buttons.
- Send a report only when something changed, as today; poll loop target
  ≤ 5 ms.

### Bluetooth

Same `BleGamepadMin` descriptor, VID 0xAC05 / PID 0x0A82, appearance 0x03C4,
device name **Intelliv-Touch** (so the RetroPie hook's name match and
OpenEmu's VID/PID keyed bindings carry over). Same bonding and security
settings. Hold-at-boot pairing reset: stick pressed at boot clears bonds, as
today; additionally, a finger held on the screen at boot does the same (the
builder decides whether both or either).

One additional GATT service, a 128-bit custom UUID, with one characteristic:

- **Game** (write, also readable; UTF-8 string ≤ 64 bytes): the game title as
  `server.py`'s `current_game()` returns it (the raw OpenEmu window title on
  the Mac; the ROM title with bracketed tags stripped on the Pi). On write,
  the firmware matches it against every game's `titles` with the rule the
  phone page uses in `index.html`: lowercase, collapse runs of
  non-alphanumerics, then bidirectional substring match with the longest
  matching alias winning. This lives in firmware (not the bridge) because the
  picker will need it too. Then it decodes that card and redraws. An empty string or no match
  shows the fallback keypad. The current title persists across power cycles
  (NVS) so the last card comes back at boot.

Adding a service after the HID service must not change the HID report
descriptor or the HID service's handle order.

### Host push bridge

A small Python script that imports `current_game()` from `server.py`, polls
it on the same cadence as `game_watcher()`, and on change writes the title
to the Game characteristic over BLE (`bleak` on both macOS and the Pi). It
reconnects when the controller comes and goes and logs each push. On the Pi
it can be started from `runcommand-onstart.sh`; on the Mac it runs alongside
or instead of `server.py`. Risk the builder must verify early: macOS may not
let a user process open GATT on a peripheral the system owns as an HID
device. Test this on the Mac in the first day. If it refuses, the agreed
fallback is **Wi-Fi**: the firmware joins the LAN (credentials in a
git-ignored header) and subscribes to the WebSocket game push `server.py`
already sends to phones, so the Mac needs no new host code. The user accepts
the Wi-Fi path as temporary proof-of-concept plumbing; the long-term answer
is the on-screen picker. Acceptance order: OpenEmu on the Mac first, jzIntv
on the Pi second.

### Status

WS2812 on GPIO 40: slow pulse while advertising, solid dim while connected,
fast flash during bond clear. Serial log on native USB at 115200 for the same
events `intelliv-touch` logs.

### Documentation

`intelliv-screen/README.md` covers: what the board is and that the DevKitC-1
is unused, the wiring (diagram + table), I2C addresses, flashing (PlatformIO
env and the `make_overlays.py` + LittleFS upload step), pairing, running the
push bridge on each host, and what to do if the touch controller address
differs on another board revision.

## Constraints

- Don't edit `~/sandbox/intelliv-touch` (stale copy). Firmware lives in this
  repo only.
- Commit and push each finished step on `touchscreen`.
- Don't rewrite the user's own prose in the root README; add a short
  section pointing at `intelliv-screen/`.
- Only one host bond at a time (as today).
- The DevKit V1 stick controller is retired (its circuit is dismantled); the
  new board replaces it. The README gets a "forget the old Intelliv-Touch"
  step for hosts that paired with it; no coexistence support.

## Left to the builder

- Choice of ST77922 driver: Arduino_GFX's built-in if it supports QSPI
  ST77922 at this panel's init sequence, else the LCDWIKI vendor driver
  files vendored under `lib/`.
- Touch controller driver, once the address is known.
- Exact partition table and LittleFS size; JPEG decoder choice.
- How the two-point touch limit interacts with the touch chip's reporting.
- Whether to render through a PSRAM framebuffer or draw directly.
- Debounce and dead zone tuning; stick axis orientation (confirm on bench
  against OpenEmu's input view).
- Naming of the bridge script and whether it becomes a mode of `server.py`.
