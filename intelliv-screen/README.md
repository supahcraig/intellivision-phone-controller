# intelliv-screen: touchscreen Intellivision controller

An Intellivision controller built on an LCDWIKI **ES3C35P** (ESP32-S3 with a
3.5" 320x480 capacitive touch panel). The screen shows the current game's
keypad overlay as a touch keypad plus a strip of three side buttons; a real
thumbstick is wired in through an ADS1115 ADC and an MCP23017 I/O expander.
It pairs with the Mac (or the RetroPie Pi) as a Bluetooth **gamepad** named
Intelliv-Touch, with the same HID report layout as the earlier
[intelliv-touch](../intelliv-touch/) DevKit build, so OpenEmu bindings carry
over.

The host tells the controller which game is running over a small GATT
characteristic; the controller matches the title against the overlay index
and switches cards, and remembers the last title across power cycles.

![Wiring](docs/wiring.svg)

## Hardware

- **ES3C35P**: ESP32-S3 N16R8 (16 MB flash, 8 MB PSRAM), ST77922 panel over
  QSPI, touch controller inside the ST77922 at I2C 0x55, WS2812 status LED,
  native USB. The separate ESP32-S3-DevKitC-1 is not used.
- **Waveshare MCP23017** at 0x27: stick push switch on PA0, the three side
  buttons on PA1..PA3.
- **ADS1115** at 0x48: stick X on A0, Y on A1.
- **HW-504 / KY-023 thumbstick**, fed 3.3 V.
- Three momentary buttons (optional; the on-screen strip works without them).

Connections, bus addresses and the bench lessons are in
[docs/wiring.md](docs/wiring.md).

## Build and flash

PlatformIO, environment `es3c35p`. The gamepad library is shared with
`../intelliv-touch/lib`, so keep both directories checked out side by side.

```sh
cd intelliv-screen
pio run -e es3c35p -t upload           # firmware
pio test -e native                     # logic unit tests (hit testing, axes, title matching)
```

Overlay cards are built from the repo's `overlays.json` and card images into
`data/` and uploaded as a LittleFS image. The tool needs Pillow.

```sh
python3 tools/make_overlays.py --db ../overlays.json --images ../overlays --out data
python3 -I tools/test_make_overlays.py
pio run -e es3c35p -t uploadfs
```

Cards are cropped to their keypad grid, fitted into 320x400 and saved as
4:2:0 JPEGs with the side-button labels rendered into a 320x80 strip. File
names are capped at 32 characters (a LittleFS limit).

## Pairing

1. If a Mac was paired with the old DevKit controller, forget "Intelliv-Touch"
   in System Settings > Bluetooth first; the new board has a different
   address and macOS caches HID descriptors per pairing.
2. Power the board. The LED blinks blue while advertising and goes dim green
   once a host is connected.
3. Pair from System Settings > Bluetooth. The board requests encryption
   itself on connect, which is what makes macOS actually bond.
4. In OpenEmu's Controls pane pick Intelliv-Touch and bind: the keypad is
   Buttons 1-12 (1 2 3 4 5 6 7 8 9 Clear 0 Enter), the side strip is
   Buttons 13-15, the stick is the X/Y axes.

To forget every pairing on the board, hold the stick pressed (or a finger on
the screen) while powering up, or send `c` on the serial port. `r` reboots,
`j` decodes every card once (bench check).

## Game push

The host writes the running game's title to the Game characteristic
(`6e400002-a5a5-4d2e-9d32-1b7d5c6e0001`). [bridge/screen_push.py](../bridge/screen_push.py)
does this from `server.current_game()`:

```sh
# Mac: needs pyobjc (pip install pyobjc-framework-CoreBluetooth); bleak cannot
# see a peripheral macOS already holds for HID.
python3 bridge/screen_push.py            # follow OpenEmu, Ctrl-C to stop
python3 bridge/screen_push.py --once     # push the current title and exit

# Pi (untested so far): sudo pip3 install "bleak<0.21"; pi/runcommand-onstart.sh
# starts it. It connects by address (looked up by name with bluetoothctl, or
# --address), because a gamepad BlueZ has already connected does not advertise.
```

Titles match the same way the phone page does: lowercase, non-alphanumerics
dropped, substring either way, longest alias wins. An unknown or empty title
shows the plain keypad, and the bridge sends an empty title when no game is
running. At boot the plain keypad is shown until the stored title is applied
a moment later. The title is stored in NVS and re-applied at boot; if the board
resets while drawing a card, that title is dropped on the next boot so a bad
asset cannot boot-loop the controller.

macOS keeps a stale GATT cache once a bonded device grows its table and may
file the Game characteristic under the Battery service; the bridge therefore
looks the characteristic up by UUID across every service. Forgetting and
re-pairing also clears it.

## Troubleshooting

- **Touch never answers / scan shows nothing at 0x55.** GPIO 48 (touch reset)
  must be pulsed low then high; the firmware does this in `St77922Touch::begin`.
- **Touch reports the same point forever.** The report block must be read in
  one transfer (max touches x 7 bytes); partial reads leave it stale.
- **Garbled or shifted columns.** The ST77922 only accepts windows whose x and
  width are multiples of 4; `fillRect` aligns for you, `blit` insists.
- **A card shows but the next one crashes the board.** JPEGDEC 1.8.5 faults
  when the last decode group of a row is a single MCU (card widths 257..271 px
  with 4:2:0). `Screen::drawJpeg` works around it; if you swap decoders, keep
  the test: serial `j`.
- **Keypad presses arrive as bursts in OpenEmu.** The touch controller reports
  roughly every 7 ms while a finger is down and sends an empty report on lift.
  A poll with no new report means "no change", not "lifted"; see
  `intv::holdTouches`.
- **Stick button flaps on its own.** The MCP23017 lost its pull-ups (brown-out
  or a bad wire); the firmware re-asserts them every 500 ms. Check VRx is not
  on the SCL row.
- **Nothing in I2C scan.** The stick's VRx wire is on the SCL row, or the
  MCP ribbon's SDA is on the wrong wire.

## Files

| Path | What |
|---|---|
| `src/main.cpp` | setup, main loop, BLE security, serial bench commands |
| `src/screen.*` | framebuffer, card/side-strip drawing, highlights |
| `src/overlays.*` | reads `data/index.json` |
| `src/game_service.*` | Game GATT characteristic + NVS persistence |
| `src/pins.h` | every pin and address |
| `lib/St77922Qspi`, `lib/St77922Touch` | panel and touch drivers |
| `lib/Ads1115Min`, `lib/Mcp23017Min` | minimal I2C peripheral drivers |
| `lib/IntvLogic` | pure logic: axes, hit testing, latching, hold, debounce, title matching (tested natively) |
| `tools/make_overlays.py` | builds the LittleFS asset set |
| `docs/wiring.md`, `docs/wiring.svg` | wiring |
