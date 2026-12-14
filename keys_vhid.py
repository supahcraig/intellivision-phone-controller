"""Replaceable input backend: virtual HID keyboard via vhid-bridge (Karabiner DriverKit) on 127.0.0.1:8767.

Key -> HID usage comes from the user's OpenEmu Intellivision keyboard bindings (read-only), so the phone
sends exactly what OpenEmu expects (e.g. INTV 1 is bound to numpad 7 there, not numpad 1).
"""
import os, plistlib, socket, threading

BINDINGS = os.path.expanduser("~/Library/Application Support/OpenEmu/Bindings/Default.oebindings")
NAMES = {**{str(d): f"OEIntellivisionButton{d}" for d in range(10)},
         "clear": "OEIntellivisionButtonClear", "enter": "OEIntellivisionButtonEnter",
         "up": "OEIntellivisionButtonUp", "down": "OEIntellivisionButtonDown",
         "left": "OEIntellivisionButtonLeft", "right": "OEIntellivisionButtonRight",
         "top": "OEIntellivisionButtonTopAction", "bl": "OEIntellivisionButtonBottomLeftAction",
         "br": "OEIntellivisionButtonBottomRightAction"}

def load_players():
    """{player number: {key name: HID usage}} for every player OpenEmu has keyboard bindings for."""
    with open(BINDINGS, "rb") as f:
        players = plistlib.load(f)["openemu.system.intellivision"]["keyboardPlayerBindings"]
    return {i + 1: {k: b[n]["OEHIDEventKeycode"] for k, n in NAMES.items() if n in b} for i, b in enumerate(players)}

PLAYERS = load_players()

def reload():
    global PLAYERS
    PLAYERS = load_players()
    return sorted(PLAYERS)
_sock, _lock = None, threading.Lock()

def _conn():
    global _sock
    if _sock is None:
        _sock = socket.create_connection(("127.0.0.1", 8767), timeout=1)
    return _sock

def can_post():
    try:
        with _lock: _conn()
        return True
    except OSError:
        return False

def key(name, down, player=1):
    """Raises KeyError if OpenEmu has no keyboard binding for this player/key."""
    global _sock
    msg = f"{'down' if down else 'up'} {PLAYERS[player][name]}\n".encode()
    with _lock:
        try:
            s = _conn(); s.sendall(msg); s.recv(16)
        except OSError:
            _sock = None; raise

def raw(usage, down):
    """Press/release a HID usage directly (latency test key), on the same bridge connection."""
    global _sock
    with _lock:
        try:
            s = _conn(); s.sendall(f"{'down' if down else 'up'} {int(usage)}\n".encode()); s.recv(16)
        except OSError:
            _sock = None; raise

if __name__ == "__main__":
    print(PLAYERS)
