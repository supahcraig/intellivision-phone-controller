"""Test A: once OpenEmu is frontmost, hold Right 2s, then tap keypad 1, as separate down/up events."""
import sys, time, subprocess
sys.path.insert(0, __file__.rsplit("/", 1)[0])
import keys as _cg
try:
    import keys_vhid as _vhid
except ImportError:
    _vhid = None
keys = _vhid if "--vhid" in sys.argv else _cg
if not keys.can_post():
    sys.exit("No permission to post events.")
def front():
    asn = subprocess.run(["lsappinfo", "front"], capture_output=True, text=True).stdout.strip()
    return subprocess.run(["lsappinfo", "info", "-only", "name", asn], capture_output=True, text=True).stdout
print("Waiting for you to switch away from OpenEmu, then back to it...", flush=True)
t0 = time.time()
while "OpenEmu" in front():
    time.sleep(0.3)
while "OpenEmu" not in front():
    if time.time() - t0 > 300: sys.exit("timed out waiting for OpenEmu")
    time.sleep(0.3)
time.sleep(1.0)
print("DOWN right (holding 2s)", flush=True); keys.key("right", True); time.sleep(2)
keys.key("right", False); print("UP right", flush=True); time.sleep(1.5)
print("DOWN keypad 1", flush=True); keys.key("1", True); time.sleep(0.15)
keys.key("1", False); print("UP keypad 1", flush=True)
