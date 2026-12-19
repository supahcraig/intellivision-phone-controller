# intelliv-touch: ESP32 thumbstick as a Bluetooth disc

A hardware companion to the phone controller: an HW-504 analog thumbstick on
an ESP32 that pairs with the Mac as a Bluetooth keyboard and holds the arrow
keys OpenEmu has bound to the Intellivision disc. No server, no bridge: pair
it once in System Settings and it types directly into OpenEmu.

## Hardware

DOIT ESP32 DevKit V1 (classic ESP32, CP2102 serial) and an HW-504 / KY-023
joystick module.

| HW-504 | ESP32 | Note |
|--------|-------|------|
| GND    | GND   | |
| +5V    | 3V3   | Power from 3.3 V so the ADC never sees more than 3.3 V |
| VRx    | GPIO 34 | ADC1, input-only |
| VRy    | GPIO 35 | ADC1, input-only |
| SW     | GPIO 25 | Active low, internal pull-up |

ADC1 pins are used so the stick keeps working if WiFi is ever enabled
(ADC2 is unavailable while WiFi is on).

## Build and flash

[PlatformIO](https://platformio.org) project, Arduino framework.

    pio run -t upload      # build and flash over USB
    pio device monitor     # watch the decoded stick on serial (115200)

Then pair "Intelliv-Touch" from System Settings > Bluetooth. macOS may run
its Keyboard Setup Assistant; just close it.

## What the firmware does

- Reads both axes (8-sample average) and the push button at 50 Hz.
- Decodes 8 directions per axis: the dominant axis presses its arrow key at
  65% deflection and releases at 57%; the other axis joins for a diagonal
  only past 78%. These were tuned in OpenEmu so one bump moves one step and
  a full push moves continuously.
- Holds the keys over BLE for exactly as long as the stick is deflected.
  Push-in sends `z`. The key map is the constant block at the top of
  `src/main.cpp`.
- Fixes BLE lag: macOS connects with slave latency 22 (about 330 ms of key
  delay at a 15 ms interval); the firmware asks for latency 0 on every
  connection and macOS accepts.
- Also decodes the full 16-sector disc position and prints it on serial,
  since OpenEmu only binds four directions today.

The onboard LED blinks slowly while unpaired, and lights while any key is held.
