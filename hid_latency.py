"""Latency probe: watch keyboards at the HID layer (IOHIDManager, the same API OpenEmu reads keys with)
and timestamp when a key arrives, on the same clock as now_ns().

Needs macOS Input Monitoring permission for the app that runs the server (e.g. iTerm).

  python3 -I hid_latency.py      # check permission / prompt for it, then print keys as they arrive
"""
import ctypes, ctypes.util, threading, time

_iokit = ctypes.cdll.LoadLibrary(ctypes.util.find_library("IOKit"))
_cf = ctypes.cdll.LoadLibrary(ctypes.util.find_library("CoreFoundation"))
_libc = ctypes.cdll.LoadLibrary(ctypes.util.find_library("c"))

# --- one clock for everything: mach_absolute_time, the clock HID event timestamps use ---
class _Timebase(ctypes.Structure):
    _fields_ = [("numer", ctypes.c_uint32), ("denom", ctypes.c_uint32)]
_tb = _Timebase(); _libc.mach_timebase_info(ctypes.byref(_tb))
_libc.mach_absolute_time.restype = ctypes.c_uint64

def ticks_to_ns(t): return t * _tb.numer // _tb.denom
def now_ns(): return ticks_to_ns(_libc.mach_absolute_time())

V = ctypes.c_void_p
_cf.CFRunLoopGetCurrent.restype = V
_cf.CFRunLoopRun.restype = None
_cf.CFStringCreateWithCString.restype = V; _cf.CFStringCreateWithCString.argtypes = [V, ctypes.c_char_p, ctypes.c_uint32]
_cf.CFNumberCreate.restype = V; _cf.CFNumberCreate.argtypes = [V, ctypes.c_int, V]
_cf.CFDictionaryCreate.restype = V
_cf.CFDictionaryCreate.argtypes = [V, ctypes.POINTER(V), ctypes.POINTER(V), ctypes.c_long, V, V]
_iokit.IOHIDManagerCreate.restype = V; _iokit.IOHIDManagerCreate.argtypes = [V, ctypes.c_uint32]
_iokit.IOHIDManagerSetDeviceMatching.argtypes = [V, V]
_iokit.IOHIDManagerScheduleWithRunLoop.argtypes = [V, V, V]
_iokit.IOHIDManagerOpen.restype = ctypes.c_int32; _iokit.IOHIDManagerOpen.argtypes = [V, ctypes.c_uint32]
_iokit.IOHIDValueGetElement.restype = V; _iokit.IOHIDValueGetElement.argtypes = [V]
_iokit.IOHIDValueGetIntegerValue.restype = ctypes.c_long; _iokit.IOHIDValueGetIntegerValue.argtypes = [V]
_iokit.IOHIDValueGetTimeStamp.restype = ctypes.c_uint64; _iokit.IOHIDValueGetTimeStamp.argtypes = [V]
_iokit.IOHIDElementGetUsagePage.restype = ctypes.c_uint32; _iokit.IOHIDElementGetUsagePage.argtypes = [V]
_iokit.IOHIDElementGetUsage.restype = ctypes.c_uint32; _iokit.IOHIDElementGetUsage.argtypes = [V]
_iokit.IOHIDCheckAccess.restype = ctypes.c_uint32; _iokit.IOHIDCheckAccess.argtypes = [ctypes.c_uint32]
_iokit.IOHIDRequestAccess.restype = ctypes.c_bool; _iokit.IOHIDRequestAccess.argtypes = [ctypes.c_uint32]

_LISTEN = 1                                    # kIOHIDRequestTypeListenEvent (Input Monitoring)
ACCESS = {0: "granted", 1: "denied", 2: "not decided yet"}

def access():
    return ACCESS.get(_iokit.IOHIDCheckAccess(_LISTEN), "unknown")

def request_access():
    """Shows macOS's Input Monitoring prompt if the user hasn't decided yet. Returns True if granted."""
    return bool(_iokit.IOHIDRequestAccess(_LISTEN))

_CB = ctypes.CFUNCTYPE(None, V, ctypes.c_int32, V, V)
_events, _cond = [], threading.Condition()      # (usage, value, arrival_ns, hid_stamp_ns)
_state = {"ok": None, "error": None}

def _on_value(ctx, result, sender, value):
    arrival = now_ns()
    el = _iokit.IOHIDValueGetElement(value)
    if _iokit.IOHIDElementGetUsagePage(el) != 7: return          # keyboard/keypad page only
    usage = _iokit.IOHIDElementGetUsage(el)
    if usage < 4 or usage > 0xE7: return                           # skip the roll-over/reserved slots
    ev = (usage, _iokit.IOHIDValueGetIntegerValue(value), arrival, ticks_to_ns(_iokit.IOHIDValueGetTimeStamp(value)))
    with _cond:
        _events.append(ev); del _events[:-200]; _cond.notify_all()
_cb = _CB(_on_value)                                              # keep a reference: ctypes callbacks must not be freed

def _cfstr(s): return _cf.CFStringCreateWithCString(None, s.encode(), 0x08000100)
def _cfint(n):
    v = ctypes.c_int32(n); return _cf.CFNumberCreate(None, 3, ctypes.byref(v))   # kCFNumberSInt32Type

def _run(ready):
    mgr = _iokit.IOHIDManagerCreate(None, 0)
    keys = (V * 2)(_cfstr("DeviceUsagePage"), _cfstr("DeviceUsage"))
    vals = (V * 2)(_cfint(1), _cfint(6))                           # Generic Desktop / Keyboard
    kcb = V.in_dll(_cf, "kCFTypeDictionaryKeyCallBacks"); vcb = V.in_dll(_cf, "kCFTypeDictionaryValueCallBacks")
    match = _cf.CFDictionaryCreate(None, keys, vals, 2, ctypes.addressof(kcb), ctypes.addressof(vcb))
    _iokit.IOHIDManagerSetDeviceMatching(mgr, match)
    _iokit.IOHIDManagerRegisterInputValueCallback.argtypes = [V, _CB, V]
    _iokit.IOHIDManagerRegisterInputValueCallback(mgr, _cb, None)
    mode = V.in_dll(_cf, "kCFRunLoopDefaultMode")
    _iokit.IOHIDManagerScheduleWithRunLoop(mgr, _cf.CFRunLoopGetCurrent(), mode)
    rc = _iokit.IOHIDManagerOpen(mgr, 0) & 0xFFFFFFFF
    _state["ok"] = rc == 0
    if rc: _state["error"] = "not permitted (grant Input Monitoring)" if rc == 0xE00002E2 else f"IOHIDManagerOpen 0x{rc:08x}"
    ready.set()
    if rc == 0: _cf.CFRunLoopRun()

def start():
    """Start listening in a background thread. Returns (True, None) or (False, reason)."""
    if _state["ok"] is None:
        ready = threading.Event()
        threading.Thread(target=_run, args=(ready,), daemon=True).start()
        ready.wait(3)
    return bool(_state["ok"]), _state["error"]

def wait_for(usage, value, after_ns, timeout=1.0):
    """First event for usage/value that arrived after after_ns: (arrival_ns, hid_stamp_ns), or None."""
    end = time.monotonic() + timeout
    with _cond:
        while True:
            for u, v, arr, stamp in _events:
                if u == usage and v == value and arr >= after_ns:
                    return arr, stamp
            left = end - time.monotonic()
            if left <= 0: return None
            _cond.wait(left)

if __name__ == "__main__":
    print("Input Monitoring:", access())
    if access() != "granted":
        print("asking macOS for Input Monitoring…", "granted" if request_access() else "not granted yet")
    ok, err = start()
    print("listening" if ok else f"could not listen: {err}")
    if ok:
        print("press keys (Ctrl-C to stop)")
        seen = 0
        while True:
            with _cond:
                _cond.wait(1)
                new = _events[seen:]; seen = len(_events)
            for u, v, arr, stamp in new:
                print(f"usage {u:3d} {'down' if v else 'up  '}  arrived {(arr - stamp) / 1e6:6.3f} ms after its HID timestamp")
