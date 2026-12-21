# intelliv-touch: ESP32 thumbstick as a Bluetooth disc

> **Retired.** This DevKit build has been superseded by
> [intelliv-screen](../intelliv-screen/), an ESP32-S3 touchscreen controller
> that keeps the same HID report layout (so OpenEmu bindings carry over) and
> shares `lib/BleGamepadMin` from this directory. The notes below describe the
> original board and remain valid for it.

A hardware companion to the phone controller: an HW-504 analog thumbstick on
an ESP32 that pairs with the Mac as a Bluetooth **gamepad** (this branch;
`main` still presents a keyboard). OpenEmu sees X/Y axes and 16 buttons and
binds them directly in Preferences > Controls. No server, no bridge.

**The HID report descriptor is final-shape on purpose.** OpenEmu stores
bindings keyed on vendor/product ID plus each HID element's cookie, and
cookies follow element order in the descriptor. So the descriptor already
declares everything the finished controller will report, even though only
the stick is wired today:

| Report ID 1 | Field | Intended use |
|---|---|---|
| bits 0-11 | Buttons 1-12 | keypad 1 2 3 4 5 6 7 8 9 Clear 0 Enter |
| bits 12-14 | Buttons 13-15 | side buttons: top, bottom-left, bottom-right |
| bit 15 | Button 16 | spare |
| int8 | X | stick, -127..127, 0 inside the dead zone |
| int8 | Y | stick, +Y is down |

Vendor/product ID as the Mac reads them: 0xAC05 / 0x0A82, unchanged from
the keyboard firmware. GAP appearance is Gamepad (0x03C4). The HID service
has a single Input Report (ID 1); no output, boot or media-key reports.
The gamepad implementation is the local `lib/BleGamepadMin`, hand-rolled on
the ESP32 Arduino BLE HID helper so the descriptor bytes are exactly these.

**Switching a Mac from the keyboard firmware:** macOS caches the HID
descriptor per pairing. Forget "Intelliv-Touch" in System Settings >
Bluetooth, then pair again, or it will keep treating the device as a keyboard.

## Hardware

DOIT ESP32 DevKit V1 (classic ESP32, CP2102 serial) and an HW-504 / KY-023
joystick module.

![Wiring: DOIT ESP32 DevKit V1 pinout with the five thumbstick wires](docs/wiring.svg)

For planning the keypad and side buttons, [docs/pinout.md](docs/pinout.md)
lists what every header pin can do (ADC, touch, DAC, SPI, I2C, UART, the
strapping pins to avoid) and which pins are still free;
[docs/pinout.svg](docs/pinout.svg) is the same as a diagram.

| HW-504 | ESP32 | Note |
|--------|-------|------|
| GND    | GND   | |
| +5V    | 3V3   | Power from 3.3 V so the ADC never sees more than 3.3 V |
| VRx    | GPIO 34 | ADC1, input-only |
| VRy    | GPIO 35 | ADC1, input-only |
| SW     | GPIO 25 | Active low, internal pull-up |

ADC1 pins are used so the stick keeps working if WiFi is ever enabled
(ADC2 is unavailable while WiFi is on).

## Setting up PlatformIO and VS Code from scratch

The build system is [PlatformIO](https://platformio.org). It installs its
own copy of Python, the ESP32 toolchain, esptool and the Arduino framework,
so nothing else is needed on the Mac. Steps, in order:

1. **Install VS Code** from <https://code.visualstudio.com>.
2. **Install the PlatformIO IDE extension.** In VS Code open the Extensions
   view (Cmd+Shift+X), search `PlatformIO IDE`, install the one published by
   *PlatformIO* (id `platformio.platformio-ide`). It installs PlatformIO
   Core into `~/.platformio/penv` the first time; wait for the "PlatformIO
   IDE installed" message and reload when asked. This also puts the `pio`
   command at `~/.platformio/penv/bin/pio`.
3. **Open this folder, not the repo root.** PlatformIO only recognises a
   project when `platformio.ini` is at the top of a workspace folder. Either
   *File > Open Folder* on `intelliv-touch/`, or with the whole repo open use
   *File > Add Folder to Workspace* and add `intelliv-touch/`. When you open
   this folder VS Code offers to install the recommended extension (from
   `.vscode/extensions.json`) if it is missing.
4. **Let it fetch the platform.** On first open PlatformIO reads
   `platformio.ini` and downloads the `espressif32` platform, the Arduino
   framework and the `ESP32 BLE Keyboard` library (a few hundred MB, a few
   minutes). The PlatformIO toolbar appears at the bottom of the window when
   it is ready: a house icon (PlatformIO home), a tick (build), an arrow
   (upload), a rubbish bin (clean), a plug (serial monitor).
5. **Plug in the board.** The DevKit V1 has a CP2102 USB-serial chip; macOS
   has had a built-in driver since Big Sur, so it shows up as
   `/dev/cu.usbserial-0001` with no install. (If you also see
   `/dev/cu.SLAB_USBtoUART`, that is the Silicon Labs driver offering the
   same port under a second name; either works.) `platformio.ini` pins the
   port to `/dev/cu.usbserial-0001`; if yours differs, run `ls /dev/cu.*`
   and change `upload_port` and `monitor_port`.
6. **Build and flash:** click the arrow in the toolbar, or in a terminal:

       cd intelliv-touch
       pio run -t upload      # build and flash over USB
       pio device monitor     # watch the decoded stick on serial, Ctrl+C to quit

   If `pio` is not found, use the full path `~/.platformio/penv/bin/pio` or
   add that directory to your PATH.

7. **Pair it.** System Settings > Bluetooth, connect to "Intelliv-Touch".
   The onboard LED blinks while unpaired and goes dark once connected.

   **Moving it to another host** (Mac to Pi or back): the controller keeps
   one bond per host, and a host that has forgotten the controller cannot
   re-pair while the controller still holds the old keys. Hold the stick
   pressed in, tap the board's EN (reset) button, keep holding until the
   LED flashes fast for a second: every stored pairing is gone and it is
   advertising fresh. Pair from the new host. The device identity does not
   change, so OpenEmu's saved bindings survive the round trip.

Things that bite:

- **Upload fails with "could not open port" or the monitor shows garbage:**
  something else has the serial port, almost always a `pio device monitor`
  still running in another terminal. Close it (Ctrl+C) and retry. Only one
  program can hold the port at a time.
- **No need to hold BOOT:** the DevKit V1 auto-resets into the bootloader
  over the USB-serial DTR/RTS lines. If an upload ever hangs at
  "Connecting....", hold the BOOT button on the board until it starts writing.
- **Flash too small:** the BLE keyboard stack needs more than the default
  1.25 MB app partition. `platformio.ini` sets `board_build.partitions =
  huge_app.csv`; don't remove it.
- **Stale IntelliSense squiggles** in VS Code are harmless;
  `.vscode/c_cpp_properties.json` is regenerated by PlatformIO and is
  gitignored for that reason.

## RetroPie (jzIntv) instead of OpenEmu

The same controller works on a Raspberry Pi running RetroPie, alongside the
phone keypad path in `pi/` at the repo root. Tested on a Pi 3B+, Raspbian
Buster, BlueZ 5.50, the RetroPie jzIntv build (SDL2).

1. **Pair from the Pi.** Over SSH, with the controller advertising (see the
   host-switch note above if it was paired to a Mac):

   ```sh
   bluetoothctl
   agent NoInputNoOutput
   default-agent
   scan on              # wait for "Intelliv-Touch" to appear, then:
   pair 8C:4F:00:3D:10:02
   trust 8C:4F:00:3D:10:02
   quit
   ```

   Use your board's address from the scan. It connects on its own after
   pairing, and from then on whenever it is powered. The kernel makes it a
   `/dev/input/js*` gamepad with X/Y axes and 16 buttons. On BlueZ 5.50 run
   bluetoothctl interactively like this: a one-shot `bluetoothctl scan on`
   exits immediately and stops scanning with it.

2. **Install the launch hook** that binds it in jzIntv:

   ```sh
   cp pi/runcommand-onstart.sh pi/runcommand-onend.sh /opt/retropie/configs/all/
   ```

   jzIntv numbers joysticks JS0, JS1, ... in `/dev/input/js*` order, and the
   number depends on what else is plugged in, so the hook looks the
   controller up at every launch and writes `/dev/shm/intelliv-touch.kbd`,
   a jzIntv kbdhackfile binding the stick to the left controller's 16-way
   disc and the 16 button bits to keypad 1-9, Clear, 0, Enter, then the top,
   bottom-left and bottom-right action buttons. It writes a comment-only file
   when the controller is absent so jzIntv still starts.

3. **Point jzIntv at the file.** Add `--kbdhackfile=/dev/shm/intelliv-touch.kbd`
   to each `jzintv` line in `/opt/retropie/configs/intellivision/emulators.cfg`.

Launch any Intellivision game; the stick is the disc and pressing it in is
the top side button. The phone keypad keeps working at the same time.

## What the firmware does

- Reads both axes (8-sample average) and the push button at 50 Hz.
- Reports X and Y as -127..127 (0 within a 150-count dead zone around the
  centre measured at boot, scaled so full travel reaches the rails). Sends a
  report on any change and at least every 100 ms.
- Holding the stick in during power-up or reset clears every stored
  Bluetooth pairing (fast LED flash), for moving between hosts.
- Pressing the stick in reports Button 13 (the top side action button slot)
  so there is one fire button to play with until the real side buttons are
  wired. The other 15 button bits stay 0. `src/main.cpp` has the `BTN_*`
  bit layout and a marked spot in `loop()` where keypad touch regions will
  set them.
- Fixes BLE lag: macOS connects with slave latency 22 (about 330 ms of
  input delay at a 15 ms interval); the firmware asks for latency 0 on every
  connection and macOS accepts.

The onboard LED blinks slowly while unpaired, and lights while any key is held.
