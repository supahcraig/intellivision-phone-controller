"""Replaceable input backend for Linux (RetroPie on a Raspberry Pi): a virtual keyboard via /dev/uinput.

Presses jzIntv's default keys (doc/jzintv/jzintv.txt), so no key-map file or launch-option change is needed:
player 1 = jzIntv's left controller, player 2 = its right controller. Each disc direction, diagonals
included, is one of jzIntv's "fine-grain" disc keys, so a diagonal is one key, never two keys combined.

Needs write access to /dev/uinput (the pi user is in the input group). Stdlib only.
"""
import fcntl, os, struct, threading

# Linux key codes (linux/input-event-codes.h)
KEY = {"1": 2, "2": 3, "3": 4, "4": 5, "5": 6, "6": 7, "7": 8, "8": 9, "9": 10, "0": 11, "minus": 12, "equal": 13,
       "w": 17, "e": 18, "r": 19, "u": 22, "i": 23, "o": 24, "lctrl": 29, "s": 31, "d": 32, "j": 36, "k": 37,
       "lshift": 42, "z": 44, "x": 45, "c": 46, "n": 49, "m": 50, "comma": 51, "rshift": 54, "lalt": 56,
       "kp7": 71, "kp8": 72, "kp9": 73, "kp4": 75, "kp5": 76, "kp6": 77, "kp1": 79, "kp2": 80, "kp3": 81,
       "kp0": 82, "kpdot": 83, "kpenter": 96, "rctrl": 97, "ralt": 100}

# jzIntv default map 0: left controller on the numeric keypad + right modifiers, right controller on the main keys.
BUTTONS = {
    1: {**{str(d): KEY[f"kp{d}"] for d in range(1, 10)}, "0": KEY["kpdot"], "clear": KEY["kp0"],
        "enter": KEY["kpenter"], "top": KEY["rshift"], "bl": KEY["ralt"], "br": KEY["rctrl"]},
    2: {**{str(d): KEY[str(d)] for d in range(10)}, "clear": KEY["minus"], "enter": KEY["equal"],
        "top": KEY["lshift"], "bl": KEY["lalt"], "br": KEY["lctrl"]},
}
# fine-grain disc keys:  left U I O / J K / N M ,    right W E R / S D / Z X C
DISC = {
    1: {"n": "i", "ne": "o", "e": "k", "se": "comma", "s": "m", "sw": "n", "w": "j", "nw": "u"},
    2: {"n": "e", "ne": "r", "e": "d", "se": "c", "s": "x", "sw": "z", "w": "s", "nw": "w"},
}
PLAYERS = {p: {**b, "up": None, "down": None, "left": None, "right": None} for p, b in BUTTONS.items()}


def heading(dirs):
    """{'up','right'} -> 'ne'; None when centred or contradictory (up+down with nothing else)."""
    up, down, left, right = ("up" in dirs), ("down" in dirs), ("left" in dirs), ("right" in dirs)
    ns = "n" if up and not down else "s" if down and not up else ""
    ew = "e" if right and not left else "w" if left and not right else ""
    return (ns + ew) or None


def reload():
    return sorted(PLAYERS)


# --- /dev/uinput -------------------------------------------------------------------------------------------
UI_SET_EVBIT, UI_SET_KEYBIT, UI_DEV_CREATE = 0x40045564, 0x40045565, 0x5501
EV_SYN, EV_KEY, SYN_REPORT = 0, 1, 0
_fd, _lock = None, threading.Lock()
_dirs = {1: set(), 2: set()}      # directions the server holds, per player
_disc_key = {1: None, 2: None}    # the one disc key currently down, per player


def _open():
    global _fd
    if _fd is not None: return _fd
    fd = os.open("/dev/uinput", os.O_WRONLY | os.O_NONBLOCK)
    fcntl.ioctl(fd, UI_SET_EVBIT, EV_KEY)
    # Enable the whole main block too, so udev tags this as a full keyboard (SDL only reads those).
    for code in range(1, 128): fcntl.ioctl(fd, UI_SET_KEYBIT, code)
    name = b"intellivision-phone-controller"
    # struct uinput_user_dev: name[80], input_id (4 x u16), ff_effects_max, absmax/absmin/absfuzz/absflat[64]
    os.write(fd, struct.pack("80sHHHHi", name, 0x03, 0x1209, 0x1e57, 1, 0) + b"\0" * (4 * 64 * 4))
    fcntl.ioctl(fd, UI_DEV_CREATE)
    _fd = fd
    return fd


def _emit(code, down):
    fd = _open()
    ev = lambda t, c, v: struct.pack("llHHi", 0, 0, t, c, v)   # struct input_event (native long timeval)
    os.write(fd, ev(EV_KEY, code, 1 if down else 0) + ev(EV_SYN, SYN_REPORT, 0))


def can_post():
    try:
        with _lock: _open()
        return True
    except OSError:
        return False


def key(name, down, player=1):
    """Raises KeyError for an unknown player/key, like the other backends."""
    with _lock:
        if name in ("up", "down", "left", "right"):
            held = _dirs[player]
            (held.add if down else held.discard)(name)
            h = heading(held)
            new = KEY[DISC[player][h]] if h else None
            if new != _disc_key[player]:
                if _disc_key[player] is not None: _emit(_disc_key[player], False)
                if new is not None: _emit(new, True)
                _disc_key[player] = new
        else:
            _emit(BUTTONS[player][name], down)


def raw(code, down):
    """Press/release a Linux key code directly."""
    with _lock: _emit(int(code), down)


if __name__ == "__main__":
    # Self-test: create the device and tap player 1's keypad 5. Watch with: evtest (or cat /proc/bus/input/devices)
    import time
    print("uinput ok" if can_post() else "cannot open /dev/uinput")
    time.sleep(1); key("5", True); time.sleep(0.1); key("5", False); print("tapped P1 keypad 5")
