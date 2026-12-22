# intelliv-screen wiring

![Wiring diagram](wiring.svg)

Everything external hangs off the ES3C35P's 4-pin I2C port through a
breadboard junction: two power rails (3V3, GND) and two signal rows (SDA,
SCL). The port supplies 3.3 V, so nothing needs level shifting. Colours below
are the ones used on the bench; use whatever you like, but keep them
consistent.

## Bus addresses

| Device | I2C address | Notes |
|---|---|---|
| ST77922 touch block (on the display board) | 0x55 | reset GPIO 48 must be pulsed low then high or it never answers |
| ES8311 audio codec (on the display board) | 0x18 | unused, just present on the bus |
| Waveshare MCP23017 I/O expander | 0x27 | fixed on that board (no A0..A2 pins) |
| ADS1115 ADC | 0x48 | ADDR strapped to GND |

Bus: SDA GPIO 38, SCL GPIO 39, 400 kHz.

## ES3C35P I2C port to the breadboard

| ES3C35P I2C port | Wire | Breadboard |
|---|---|---|
| GND | black | GND rail |
| 3V3 | red | 3V3 rail |
| SDA (GPIO 38) | green | SDA row |
| SCL (GPIO 39) | yellow | SCL row |

Check the port's silkscreen for the pin order; the connector is keyed but the
order differs between LCDWIKI boards.

## MCP23017 board (6-wire ribbon)

| Ribbon wire | Breadboard | Notes |
|---|---|---|
| VCC (red) | 3V3 rail | |
| GND (black) | GND rail | |
| SDA (green) | SDA row | |
| SCL (yellow) | SCL row | |
| INTA, INTB | not connected | the firmware polls |

Power can go into either the ribbon or the PB-side header, they are the same
net on the Waveshare board.

## MCP23017 GPIO header: switches

All inputs use the chip's internal pull-ups, so a switch is just a wire to GND.

| MCP23017 pin | Connect to | Report bit | Meaning |
|---|---|---|---|
| PA0 | thumbstick SW | 12 | stick push-in, doubles as the top side button |
| PA1 | momentary button 1, other leg to GND | 12 | top side button |
| PA2 | momentary button 2, other leg to GND | 13 | bottom-left side button |
| PA3 | momentary button 3, other leg to GND | 14 | bottom-right side button |
| GND | the buttons' common return | | any GND works, the header pin is just closest |

The firmware debounces each input for 20 ms and ORs them with the on-screen
side strip, so the touch strip keeps working until the buttons are in.

## ADS1115

| ADS1115 pin | Connect to |
|---|---|
| VDD | 3V3 rail |
| GND | GND rail |
| SCL | SCL row |
| SDA | SDA row |
| ADDR | GND rail (gives address 0x48) |
| ALRT | not connected |
| A0 | thumbstick VRx |
| A1 | thumbstick VRy |
| A2, A3 | not connected |

## Thumbstick (HW-504 / KY-023)

| Stick pin | Connect to |
|---|---|
| GND | GND rail |
| +5V | 3V3 rail (the pots then sweep 0..3.3 V, which is what the ADC range expects) |
| VRx | ADS1115 A0 |
| VRy | ADS1115 A1 |
| SW | MCP23017 PA0 |

`STICK_ROTATION` in `src/pins.h` (0, 90, 180 or 270) says how the module is
mounted relative to the screen and maps raw axes to screen directions. If the
stick reads reversed or sideways after re-mounting it, change that one constant
and reflash. Centre is calibrated at boot,
so do not hold the stick while powering up (holding it, or a finger on the
screen, at boot clears the Bluetooth pairings on purpose).

## Lessons from the bench

- **The stick's VRx must never share a breadboard row with SCL.** A
  potentiometer on the clock line silently corrupts every I2C read: the scan
  finds nothing, or the MCP23017 "forgets" its pull-ups. The firmware now
  re-asserts the pull-up register every half second as a backstop.
- The MCP23017 board has no header pins fitted for SDA/SCL; use the ribbon.
- With the connector hanging below the board, the breadboard rows are hard to
  seat and the labels face down. Jumper from the ribbon instead.
