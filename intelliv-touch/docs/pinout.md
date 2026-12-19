# DOIT ESP32 DevKit V1 pin reference

Every pin on the 30-pin header, read top to bottom with the USB connector at
the bottom, as in [pinout.svg](pinout.svg). [wiring.svg](wiring.svg) shows
only the five pins the thumbstick uses.

Every GPIO can be a digital input or output with interrupt, and any of them
can drive PWM (16 LEDC channels) or be remapped to SPI, I2C or UART through
the GPIO matrix; the bus names below are just the defaults the Arduino core
picks. What cannot be moved: ADC channels, touch channels, DAC outputs,
input-only pins, RTC (deep-sleep wake) pins, and the strapping pins.

## Left header

 | Pin | GPIO | Functions | intelliv-touch | Notes |
|---|---|---|---|---|
| EN | — | RESET |  | Chip enable. Pulled high; pulling low resets the ESP32 (the EN button does this). Not a GPIO. |
| VP | GPIO36 | ADC1 ch0, IN ONLY, RTC |  | SENSOR_VP. Input-only, no pull-up/down. Pairs with VN for the Hall sensor. |
| VN | GPIO39 | ADC1 ch3, IN ONLY, RTC |  | SENSOR_VN. Input-only, no pull-up/down. |
| D34 | GPIO34 | ADC1 ch6, IN ONLY, RTC | stick VRx | Input-only, no pull-up/down. |
| D35 | GPIO35 | ADC1 ch7, IN ONLY, RTC | stick VRy | Input-only, no pull-up/down. |
| D32 | GPIO32 | ADC1 ch4, TOUCH 9, RTC |  | Also XTAL_32K_P if a 32 kHz crystal is fitted (it is not on this board). |
| D33 | GPIO33 | ADC1 ch5, TOUCH 8, RTC |  | Also XTAL_32K_N. |
| D25 | GPIO25 | ADC2 ch8, DAC 1, RTC | stick SW | 8-bit DAC output 1. |
| D26 | GPIO26 | ADC2 ch9, DAC 2, RTC |  | 8-bit DAC output 2. |
| D27 | GPIO27 | ADC2 ch7, TOUCH 7, RTC |  |  |
| D14 | GPIO14 | ADC2 ch6, TOUCH 6, HSPI CLK, RTC, BOOT |  | Outputs a PWM burst for a moment at boot. |
| D12 | GPIO12 | ADC2 ch5, TOUCH 5, HSPI MISO, RTC, STRAP |  | Strapping pin MTDI: must be LOW at reset or the chip selects 1.8 V flash and fails to boot. Avoid anything that pulls it high at power-up. |
| D13 | GPIO13 | ADC2 ch4, TOUCH 4, HSPI MOSI, RTC |  |  |
| GND | — | POWER | stick GND | Ground. Both GND pins are the same net. |
| VIN | — | POWER |  | 5 V in. Fed from USB through a diode; power the board here (5 V) when it is not on USB. Not regulated: do not use as a 5 V output for sensors while on USB if you care about the diode drop. |

## Right header

| Pin | GPIO | Functions | intelliv-touch | Notes |
|---|---|---|---|---|
| D23 | GPIO23 | VSPI MOSI |  |  |
| D22 | GPIO22 | I2C SCL |  | Default Wire SCL. |
| TX0 | GPIO1 | UART0 TX, BOOT |  | USB serial transmit: flashing and the Serial monitor. Prints boot messages. Leave free. |
| RX0 | GPIO3 | UART0 RX, BOOT |  | USB serial receive. High at boot. Leave free. |
| D21 | GPIO21 | I2C SDA |  | Default Wire SDA. |
| D19 | GPIO19 | VSPI MISO |  |  |
| D18 | GPIO18 | VSPI CLK |  |  |
| D5 | GPIO5 | VSPI CS, STRAP, BOOT |  | Strapping pin: must be HIGH at reset (SDIO timing). Outputs a PWM burst at boot. OK as an output once running. |
| TX2 | GPIO17 | UART2 TX |  |  |
| RX2 | GPIO16 | UART2 RX |  |  |
| D4 | GPIO4 | ADC2 ch0, TOUCH 0, RTC |  |  |
| D2 | GPIO2 | ADC2 ch2, TOUCH 2, RTC, LED, STRAP |  | Drives the onboard blue LED. Strapping pin: must be LOW or floating to enter the serial bootloader, which the LED does not interfere with. |
| D15 | GPIO15 | ADC2 ch3, TOUCH 3, HSPI CS, RTC, STRAP, BOOT |  | Strapping pin: LOW at reset silences the boot log on TX0. Outputs a PWM burst at boot. |
| GND | — | POWER |  | Ground. |
| 3V3 | — | POWER | stick +5V | 3.3 V out from the onboard regulator; shared with the ESP32, so keep peripherals to a few hundred mA total. |

## Rules of thumb

- **Analog inputs:** use ADC1 (GPIO 32–36, 39). ADC2 (GPIO 0, 2, 4, 12–15, 25–27) returns nothing while Wi-Fi is on. Bluetooth does not have this problem, but keep ADC1 so Wi-Fi stays an option.
- **Input-only pins (34, 35, 36, 39):** fine for the stick axes and for buttons with an external pull-up; they have no internal pull-ups and cannot drive anything.
- **Strapping pins (0, 2, 5, 12, 15):** their level at reset chooses the boot mode. GPIO12 is the one that bites: anything pulling it high at power-up stops the board booting. GPIO5 must stay high and GPIO2 low-or-floating at reset. Using them as outputs once running is fine; using them as inputs with external pull resistors is where it goes wrong.
- **Boot glitches (1, 3, 5, 14, 15):** these output serial text or a short PWM burst during reset. Do not hang anything on them that reacts badly to that (relays, motor drivers).
- **Touch pins (0, 2, 4, 12–15, 27, 32, 33):** the capacitive-touch inputs. Ten are on the header (GPIO0 is the BOOT button), which is exactly the budget for a twelve-key keypad minus two. A touchscreen or a resistor-ladder keypad on one ADC1 pin avoids spending GPIOs on touch at all.
- **Power:** 3V3 is regulator output shared with the ESP32; VIN accepts 5 V in when off USB. There is no 5 V output pin while on USB other than VIN itself, which sits behind a diode.
- **Deep sleep:** only RTC pins (the ones tagged RTC) can wake the chip. Not relevant yet, but it is why the stick push-in on GPIO25 could later double as a wake button.

## Pins intelliv-touch has left for the rest of the controller

Keypad (12) plus side buttons (3) need 15 inputs if wired one per pin, or 3
to 7 pins with a matrix or a resistor ladder. Free and trouble-free right now:
GPIO 4, 13, 14, 16, 17, 18, 19, 21, 22, 23, 26, 27, 32, 33 (14 pins), plus
GPIO 36 and 39 as input-only with external pull-ups. GPIO 2, 5, 12, 15 work
with care, and GPIO 1 and 3 should stay with the USB serial port.
