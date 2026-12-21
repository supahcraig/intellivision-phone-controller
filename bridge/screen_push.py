#!/usr/bin/env python3
"""Push the running game's title to the Intelliv-Touch touchscreen controller.

The controller exposes one GATT characteristic (see intelliv-screen/src/game_service.h);
whatever title is written there picks the overlay card on its screen. This script
polls server.current_game() (OpenEmu's window title on the Mac, RetroPie's
/dev/shm/intv-phone-game on the Pi) and writes the title whenever it changes.

    python3 bridge/screen_push.py            # run until Ctrl-C
    python3 bridge/screen_push.py --once     # push the current title and exit

Transports:
  * macOS: CoreBluetooth through pyobjc (pip install pyobjc-framework-CoreBluetooth).
    bleak cannot see the controller here, because macOS already holds the
    connection for HID and a connected peripheral does not advertise; it has to
    be fetched with retrieveConnectedPeripheralsWithServices (Battery service).
    macOS also keeps a stale GATT cache once a bonded device grows its table
    and may list the Game characteristic under the Battery service, so the
    characteristic is looked up by UUID across every service.
  * Linux (Pi): bleak over BlueZ (pip install "bleak<0.21" on Python 3.7), connecting
    by address since a connected gamepad does not advertise. Untested on the Pi so far.
"""
import argparse, asyncio, os, signal, sys, time

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, HERE)

SERVICE_UUID = "6e400001-a5a5-4d2e-9d32-1b7d5c6e0001"
CHAR_UUID = "6e400002-a5a5-4d2e-9d32-1b7d5c6e0001"
DEVICE_NAME = "Intelliv-Touch"
MAX_BYTES = 64


def encode_title(title):
    """UTF-8, at most 64 bytes, cut on a character boundary. None/'' -> b''."""
    if not title:
        return b""
    b = title.encode("utf-8")
    while len(b) > MAX_BYTES:
        title = title[:-1]
        b = title.encode("utf-8")
    return b


def default_game_fn():
    """server.current_game; server.py reads sys.argv at import, so hide ours."""
    argv, sys.argv = sys.argv, sys.argv[:1]
    try:
        from server import current_game
    finally:
        sys.argv = argv
    return current_game


async def run(poll_s=1.0, transport=None, game_fn=None, log=print, polls=None, backoff_s=2.0, stop=None):
    """Poll game_fn every poll_s seconds and write the title when it changes.

    transport: object with async connect() -> bool, write(bytes), close().
    polls: stop after this many polls (None = run until stop is set).
    A failed write drops the connection; the title is re-sent once reconnected.
    """
    if game_fn is None:
        game_fn = default_game_fn()
    sent = None            # last title the controller acknowledged
    connected = False
    n = 0
    while polls is None or n < polls:
        n += 1
        if stop is not None and stop.is_set():
            break
        try:
            title = game_fn()
        except Exception as e:                 # e.g. osascript timed out: unknown, not "no game"
            log("screen_push: game lookup failed (%s)" % e)
            if polls is None or n < polls:
                await asyncio.sleep(poll_s)
            continue
        want = encode_title(title)                 # b"" = no game: the controller shows the plain keypad
        if want != sent:
            if not connected:
                connected = await transport.connect()
                if not connected:
                    log("screen_push: controller not found, retrying")
                    await asyncio.sleep(backoff_s)
                    continue
                log("screen_push: connected to %s" % DEVICE_NAME)
            try:
                await transport.write(want)
                sent = want
                log("screen_push: game -> %r" % title)
            except Exception as e:             # link lost: reconnect on the next pass
                log("screen_push: write failed (%s), reconnecting" % e)
                connected = False
                await transport.close()
                await asyncio.sleep(backoff_s)
                continue
        if polls is None or n < polls:
            await asyncio.sleep(poll_s)
    if connected:
        await transport.close()


# --- macOS: CoreBluetooth -------------------------------------------------------

class CoreBluetoothTransport:
    """Talks to the controller macOS is already connected to for HID."""
    def __init__(self, name=DEVICE_NAME, timeout_s=15.0):
        import objc  # noqa: F401  (pyobjc-framework-CoreBluetooth)
        from Foundation import NSObject, NSRunLoop, NSDate
        import CoreBluetooth as CB
        self.CB, self.NSRunLoop, self.NSDate = CB, NSRunLoop, NSDate
        self.name, self.timeout_s = name, timeout_s
        self.char = None; self.peripheral = None; self.err = None
        outer = self

        class Delegate(NSObject):
            state = "init"
            def centralManagerDidUpdateState_(self, c):
                if c.state() != CB.CBManagerStatePoweredOn:
                    self.state = "off"; return
                # HID (1812) and our own UUID return nothing here; Battery does.
                ps = c.retrieveConnectedPeripheralsWithServices_([CB.CBUUID.UUIDWithString_("180F")])
                ps = [p for p in ps if (p.name() or "").startswith(outer.name)]
                if not ps:
                    self.state = "absent"; return
                outer.peripheral = ps[0]; outer.peripheral.setDelegate_(self)
                c.connectPeripheral_options_(outer.peripheral, None)
            def centralManager_didConnectPeripheral_(self, c, p): p.discoverServices_(None)
            def centralManager_didFailToConnectPeripheral_error_(self, c, p, e): self.state = "absent"
            def centralManager_didDisconnectPeripheral_error_(self, c, p, e): outer.char = None; self.state = "lost"
            def peripheral_didDiscoverServices_(self, p, e):
                self.pending = list(p.services() or [])
                if not self.pending: self.state = "nochar"; return
                for s in self.pending: p.discoverCharacteristics_forService_([CB.CBUUID.UUIDWithString_(CHAR_UUID)], s)
            def peripheral_didDiscoverCharacteristicsForService_error_(self, p, s, e):
                self.pending.remove(s)
                for ch in (s.characteristics() or []):
                    outer.char = ch; self.state = "ready"
                if not self.pending and outer.char is None: self.state = "nochar"
            def peripheral_didWriteValueForCharacteristic_error_(self, p, ch, e):
                outer.err = e; self.state = "written"

        self.delegate = Delegate.alloc().init()
        self.central = None

    def _pump(self, until, timeout_s):
        t0 = time.time()
        while self.delegate.state not in until and time.time() - t0 < timeout_s:
            self.NSRunLoop.currentRunLoop().runUntilDate_(self.NSDate.dateWithTimeIntervalSinceNow_(0.05))
        return self.delegate.state

    async def connect(self):
        self.char = None; self.delegate.state = "init"
        self.central = self.CB.CBCentralManager.alloc().initWithDelegate_queue_(self.delegate, None)
        return self._pump(("ready", "absent", "nochar", "off"), self.timeout_s) == "ready"

    async def write(self, data):
        if self.char is None:
            raise ConnectionError("not connected")
        self.err = None; self.delegate.state = "writing"
        self.peripheral.writeValue_forCharacteristic_type_(bytes(data), self.char, self.CB.CBCharacteristicWriteWithResponse)
        state = self._pump(("written", "lost"), 5.0)
        if state != "written" or self.err is not None:
            raise ConnectionError("write %s: %s" % (state, self.err))

    async def close(self):
        if self.central is not None and self.peripheral is not None:
            self.central.cancelPeripheralConnection_(self.peripheral)
        self.char = None


# --- Linux (Pi): bleak -----------------------------------------------------------

class BleakTransport:
    """Linux/BlueZ. A bonded gamepad that BlueZ has already connected does not
    advertise, so scanning cannot find it; connect by address instead. The
    address comes from --address or from `bluetoothctl devices` by name."""
    def __init__(self, name=DEVICE_NAME, address=None, timeout_s=10.0):
        from bleak import BleakClient
        self.BleakClient = BleakClient
        self.name, self.address, self.timeout_s = name, address, timeout_s
        self.client = None

    def _lookup_address(self):
        import subprocess
        try:
            out = subprocess.run(["bluetoothctl", "devices"], capture_output=True, text=True, timeout=5).stdout
        except Exception:
            return None
        for line in out.splitlines():                 # "Device CC:68:C7:8E:76:AD Intelliv-Touch"
            parts = line.split(" ", 2)
            if len(parts) == 3 and parts[0] == "Device" and parts[2].strip() == self.name:
                return parts[1]
        return None

    async def connect(self):
        addr = self.address or self._lookup_address()
        if not addr:
            return False
        self.client = self.BleakClient(addr, timeout=self.timeout_s)
        await self.client.connect()
        return True

    async def write(self, data):
        await self.client.write_gatt_char(CHAR_UUID, data, response=True)

    async def close(self):
        if self.client is not None:
            try: await self.client.disconnect()
            except Exception: pass
        self.client = None


def make_transport(address=None):
    return CoreBluetoothTransport() if sys.platform == "darwin" else BleakTransport(address=address)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--once", action="store_true", help="push the current title and exit")
    ap.add_argument("--poll", type=float, default=1.0, help="seconds between title checks (default 1)")
    ap.add_argument("--address", help="controller's Bluetooth address (Linux; default: look it up by name with bluetoothctl)")
    a = ap.parse_args()
    stop = asyncio.Event()

    async def go():
        loop = asyncio.get_running_loop()
        for s in (signal.SIGINT, signal.SIGTERM):
            try: loop.add_signal_handler(s, stop.set)
            except NotImplementedError: pass
        await run(poll_s=a.poll, transport=make_transport(a.address), polls=1 if a.once else None, stop=stop)
    asyncio.run(go())


if __name__ == "__main__":
    main()
