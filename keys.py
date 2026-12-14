"""Replaceable input backend: synthetic macOS key events via CoreGraphics (ctypes, no deps)."""
import ctypes, ctypes.util
cg = ctypes.CDLL(ctypes.util.find_library("ApplicationServices"))
cg.CGEventCreateKeyboardEvent.restype = ctypes.c_void_p
cg.CGEventCreateKeyboardEvent.argtypes = [ctypes.c_void_p, ctypes.c_uint16, ctypes.c_bool]
cg.CGEventPost.argtypes = [ctypes.c_uint32, ctypes.c_void_p]
cg.CFRelease.argtypes = [ctypes.c_void_p]
cg.CGPreflightPostEventAccess.restype = ctypes.c_bool
cg.CGRequestPostEventAccess.restype = ctypes.c_bool
kCGHIDEventTap = 0

# mac virtual keycodes, matched to the user's OpenEmu Intellivision keyboard bindings
KEYCODES = {
    "up": 126, "down": 125, "left": 123, "right": 124,
    "1": 83, "2": 84, "3": 85, "4": 86, "5": 87, "6": 88, "7": 89, "8": 91, "9": 92, "0": 82,
    "clear": 27,  # '-'
    "enter": 24,  # '='
    "top": 7, "bl": 12, "br": 13,  # side buttons: X, Q, W
}

def can_post():
    return cg.CGPreflightPostEventAccess()

def request_access():
    return cg.CGRequestPostEventAccess()

def reload():
    return [1]

def key(name, down, player=1):
    if player != 1: raise KeyError(f"player {player}")
    ev = cg.CGEventCreateKeyboardEvent(None, KEYCODES[name], down)
    cg.CGEventPost(kCGHIDEventTap, ev)
    cg.CFRelease(ev)
