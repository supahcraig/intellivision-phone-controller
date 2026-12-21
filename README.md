# intellivision-phone-controller

Use your iPhone as an Intellivision controller for [OpenEmu](https://openemu.org) on a Mac: a touch keypad
showing the game's own overlay card, a touch disc, the three side buttons, and the overlay switches
automatically to match the game you're playing. Two phones give you player 1 and player 2.

This is a proof of concept, and it's a bit fiddly to set up. The interface as a whole works: every key,
the disc and the side buttons reach the game, and the right card shows up. But it isn't a fantastic
way to play just yet.

<p align="center">
  <img src="docs/mockups.png" width="800" alt="The controller page on four iPhones, showing the overlay cards for Night Stalker, Advanced Dungeons &amp; Dragons, Astrosmash and Bomb Squad as touch keypads, each with a touch disc flanked by tall side buttons named for that game">
</p>

## How it works

![Architecture: two phones, players 1 and 2 in Utopia, talk to server.py over a WebSocket; server.py sends key codes to vhid-bridge, which drives the Karabiner virtual HID keyboard that OpenEmu reads. server.py reads OpenEmu's window title to pick the overlay card, and downloads card images from intvfunhouse.com once.](docs/how-it-works.svg)

The phone page sends key presses and disc directions to `server.py` over a WebSocket. The server looks
up the matching key in your OpenEmu bindings and sends its HID code to `vhid-bridge`, which presses it on
a virtual keyboard. To OpenEmu, it's an ordinary keyboard. Meanwhile the server reads OpenEmu's window
title to work out which game is running, and tells the phone which overlay card to show.

## What sucks about it

* The controller disc is small, and it's easy to have your finger slide off the region while you're not lookking.
* the action button layout is not very good, intuitive, or ergonomic
* the fact that it runs as a web page means the browser is eating valuable real estate
* adding overlays means editing json by hand (or relying on Claude)
* probably a thousand things I haven't even considered yet

---

## Why a virtual keyboard?

OpenEmu reads keyboards straight from the HID layer (`IOHIDManager`). Ordinary synthetic key events
(`CGEventPost`, what most "send a keystroke" tools use) never reach it, so games ignore them. A virtual
HID keyboard looks like real hardware, so OpenEmu accepts it. The keys sent are read from your own OpenEmu
bindings, so whatever you've bound is what the phone presses.

## Requirements

- macOS with OpenEmu and the Intellivision core
- Xcode command line tools (`clang`, `git`)
- Python 3 (stdlib only, nothing to `pip install`)
- An iPhone on the same Wi-Fi network
- Admin rights (to install and approve the driver)

Managed/corporate Macs may block third-party driver extensions.

## Setup

### 1. Install the virtual keyboard driver (one time)

Download `Karabiner-DriverKit-VirtualHIDDevice-9.0.0.pkg` from the
[v9.0.0 release](https://github.com/pqrs-org/Karabiner-DriverKit-VirtualHIDDevice/releases/tag/v9.0.0)
(the bridge is built against that version's client protocol), then:

```sh
sudo installer -pkg Karabiner-DriverKit-VirtualHIDDevice-9.0.0.pkg -target /
/Applications/.Karabiner-VirtualHIDDevice-Manager.app/Contents/MacOS/Karabiner-VirtualHIDDevice-Manager activate
```

Approve the extension in **System Settings → General → Login Items & Extensions → Driver Extensions**.

### 2. Build the bridge (one time)

```sh
make -C vhid-bridge      # clones the driver's client headers into vendor/ and compiles
```

### 3. Run it: three terminal tabs

```sh
# tab 1: driver daemon
sudo '/Library/Application Support/org.pqrs/Karabiner-DriverKit-VirtualHIDDevice/Applications/Karabiner-VirtualHIDDevice-Daemon.app/Contents/MacOS/Karabiner-VirtualHIDDevice-Daemon'

# tab 2: bridge (wait for "virtual_hid_keyboard_ready 1")
sudo ./vhid-bridge/vhid-bridge

# tab 3: phone server
python3 -I server.py --vhid
```

The server prints the URL to open on the phone, e.g. `http://192.168.x.x:8765/`.

### 4. Permissions macOS will ask for

| Prompt | Why |
|---|---|
| Driver extension approval | the virtual keyboard |
| Accessibility for your terminal app | reading OpenEmu's window title to pick the overlay |
| Input Monitoring for your terminal app | optional: only for the latency test, to see keys arrive at the HID layer |
| Allow incoming connections (firewall) for Python | so the phone can reach the server |

### 5. On the phone

Open the URL in Safari, then **Share → Add to Home Screen** and launch it from there for a full-screen
app with no Safari bars. Tap the dot in the top-right corner for the event log, the game list and the
**Player 1 / Player 2** switch.

## Overlays

**The easy way:** open **http://localhost:8765/admin** in a browser on the Mac. Pick a game or add one,
paste the card's URL, then drag the green grid lines onto the gaps between the printed keys (**Suggest grid**
gives you a starting point to nudge). Fill in the side-button names and press **Save**. Phones pick the change
up within a couple of seconds. Saving only works from the Mac itself, not from other devices on your Wi-Fi.

<p align="center">
  <img src="docs/admin-grid.gif" width="760" alt="The setup page with the Utopia card: green grid lines are dragged one at a time from the default positions onto the gaps between the printed keys, and the phone preview beside it updates until the printed side text is gone and the whole 0 key shows">
</p>

Under the hood, `overlays.json` maps game titles to overlay card images:

```json
{
  "titles": ["TRON - Deadly Discs", "Tron Deadly Discs"],
  "url": "https://www.intvfunhouse.com/mattel/overlay/disc-000.jpg",
  "grid": { "cols": [30, 122, 213, 308], "rows": [147, 243, 340, 432, 498] },
  "labels": ["clear", "0", "enter"],
  "side": { "top": "Top", "bl": "Lower L", "br": "Lower R" }
}
```

| Field | |
|---|---|
| `titles` | names to match against OpenEmu's window title (case/punctuation-insensitive, partial match) |
| `url` | where the card image lives. The server downloads it into `overlays/` (named after the URL's file name) the first time, and uses that cached copy from then on. A failed download is retried every minute |
| `image` | optional: a local path instead of, or as well as, a url (e.g. a card you scanned yourself) |
| `image_p2`, `url_p2` | optional: a different card for player 2 (e.g. Microsurgeon left/right) |
| `grid` | optional: zone edges in image pixels, 4 column edges and 5 row edges, measured at the gaps between printed keys. The card is cropped to the outer edges. Without it, `default_grid` (fractions of the card) is used |
| `labels` | optional: keys with no artwork that should show faint text labels |
| `side` | optional: names for the three side buttons |

Drop a new image into `overlays/` and the server adds an entry for it within a couple of seconds, using
the filename as the title (`burger-time-overlay.png` → "Burger Time") and the default grid. Phones pick
up changes to `overlays.json` without a reload.

Overlay images aren't included in this repo. The cards in `overlays.json` link to the scans on
[Intellivision Funhouse](https://www.intvfunhouse.com/) and are downloaded on first run. To refresh one,
delete its file from `overlays/`.

## Touchscreen controller (intelliv-screen)

The newest piece: an ESP32-S3 with a 3.5" touch panel that shows the game's
keypad overlay and pairs as a Bluetooth gamepad, with a real thumbstick wired
in over I2C. `bridge/screen_push.py` tells it which game is running. See
[intelliv-screen/README.md](intelliv-screen/README.md) for build, pairing and
troubleshooting, and [intelliv-screen/docs/wiring.md](intelliv-screen/docs/wiring.md)
for the pin-by-pin tables behind this diagram.

![Wiring: the ES3C35P's 4-pin I2C port feeds a breadboard junction; from there 3V3, GND, SDA and SCL run to the MCP23017 (0x27) and ADS1115 (0x48). The HW-504 thumbstick's VRx/VRy go to ADS A0/A1, its SW to MCP PA0, and three momentary side buttons go to MCP PA1..PA3 with the other leg on the ground bus.](intelliv-screen/docs/wiring.svg)

## Two players

OpenEmu keyboard bindings decide which player a key belongs to, so player 2 needs its **own** set of keys,
even though nobody types them (the phone does). Set player 2's Intellivision keyboard bindings in
OpenEmu → Preferences → Controls to keys that player 1 doesn't use. `add_p2_bindings.py` can write a
ready-made set (top-row digits, `[` `]`, I J K L, Z A S). Quit OpenEmu first; it backs up your bindings.

Careful: assigning one of player 1's keys to player 2 in OpenEmu's Preferences silently removes it from
player 1.

## Latency

<img src="docs/latency.png" width="300" align="right" alt="The phone page's panel showing latency test results: Wi-Fi about 3.5 ms each way, server to HID layer median 1.7 ms, touch to page handler median 23 ms, estimated tap to OpenEmu input about 28 ms">

The page has a built-in latency test: tap the status dot in the top-right corner, then **Latency test**.
It times each leg of a key press separately:

| Leg | How it's measured | My run |
|---|---|---|
| Touch → page handler | gap between the touch event's timestamp and the page's code running, from your real taps | 23 ms median (max 25) |
| Phone → Mac over Wi-Fi | 40 WebSocket round trips, halved | ~3.5 ms (round trip median 7, p90 11, max 117) |
| Server → bridge | time for the bridge to accept a key | 0.3 ms median |
| Server → HID layer | a listener on the Mac (`hid_latency.py`) watches keyboards through the same macOS API OpenEmu reads keys with, and timestamps when the test key arrives | 1.7 ms median (max 7) |
| **Tap → OpenEmu's input** | sum of the medians | **~28 ms** |

Results also go to the server's log.

What it doesn't measure:

- **The touchscreen itself.** A web page only learns about a touch once iOS delivers it, so the time from
  finger to touch event isn't visible from a web page.
- **The emulator and the display.** The game sees the key on its next frame (up to ~17 ms at 60 fps),
  and the display adds its own delay. A slow-motion video of the phone and the screen is the way to
  measure finger-to-picture.

My run was one test on home Wi-Fi with an iPhone and Safari. Most of the delay is the phone, not the
network or the Mac. Wi-Fi is usually quick but has occasional spikes (one round trip took 117 ms).

<br clear="right">

## Files

| | |
|---|---|
| `server.py` | HTTP + WebSocket server, game-title watcher, overlays watcher/downloader |
| `index.html` | the phone page |
| `admin.html` | the setup page on the Mac (`/admin`): add games, drag the grid, save |
| `tests/` | `python3 -I tests/test_admin.py` |
| `keys_vhid.py` | input backend: virtual keyboard via the bridge, mapping from your OpenEmu bindings |
| `keys.py` | synthetic-event backend (doesn't work with OpenEmu; kept for comparison/other emulators) |
| `vhid-bridge/` | tiny C++ client for the Karabiner virtual keyboard |
| `probe.py` | hands-off test: holds Right, taps keypad 1 once OpenEmu is frontmost |
| `hid_latency.py` | HID-layer key listener for the latency test (`python3 -I hid_latency.py` checks Input Monitoring and prints keys as they arrive) |
| `add_p2_bindings.py` | writes player-2 keyboard bindings into OpenEmu's bindings file |

## Uninstall the driver

```sh
bash '/Library/Application Support/org.pqrs/Karabiner-DriverKit-VirtualHIDDevice/scripts/uninstall/deactivate_driver.sh'
sudo bash '/Library/Application Support/org.pqrs/Karabiner-DriverKit-VirtualHIDDevice/scripts/uninstall/remove_files.sh'
```

## Other ideas that may or may not have merit

- **Tilt to steer.** Use the phone's gyroscope as the disc: tilt to move, with the keypad and side buttons
  still on screen. The server already accepts tilt messages; the page needs the motion code back. iOS
  only gives motion data to pages served over HTTPS, so this needs a local certificate the phone trusts
  (the server serves HTTPS on port 8766 once `cert.pem` and `key.pem` are in this folder).
- **A dedicated controller.** An ESP32-S3 (or RP2040) that shows up as a real USB keyboard would remove the
  driver, the daemon and the root bridge entirely, and is the first step toward a dedicated touchscreen
  controller.  A proper d-bad and buttons could make this much more usable.
- **Proper mobilie app** this would make it not run in a browser, and could give access to haptics and/or Kishi-style controllers.
