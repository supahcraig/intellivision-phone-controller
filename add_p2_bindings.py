"""Add Intellivision player-2 keyboard bindings to OpenEmu (backs up first; player 1 untouched).
Waits until OpenEmu has quit so it can't overwrite the change."""
import copy, os, plistlib, shutil, subprocess, sys, time

BIND = os.path.expanduser("~/Library/Application Support/OpenEmu/Bindings/Default.oebindings")
BACKUP_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), "backup")
P2 = {  # OpenEmu button -> HID keyboard usage
    **{f"OEIntellivisionButton{d}": 29 + d for d in range(1, 10)},  # top-row 1..9 = 30..38
    "OEIntellivisionButton0": 39,                                  # top-row 0
    "OEIntellivisionButtonClear": 47, "OEIntellivisionButtonEnter": 48,  # [ ]
    "OEIntellivisionButtonUp": 12, "OEIntellivisionButtonDown": 14,      # I K
    "OEIntellivisionButtonLeft": 13, "OEIntellivisionButtonRight": 15,   # J L
    "OEIntellivisionButtonTopAction": 29,                           # Z
    "OEIntellivisionButtonBottomLeftAction": 4,                     # A
    "OEIntellivisionButtonBottomRightAction": 22,                   # S
}

while subprocess.run(["pgrep", "-x", "OpenEmu"], capture_output=True).returncode == 0:
    time.sleep(1)
time.sleep(1)

raw = open(BIND, "rb").read()
fmt = plistlib.FMT_BINARY if raw.startswith(b"bplist") else plistlib.FMT_XML
data = plistlib.loads(raw)
players = data["openemu.system.intellivision"]["keyboardPlayerBindings"]
OVERWRITE = "--overwrite-p2" in sys.argv
if len(players) >= 2 and not OVERWRITE:
    sys.exit("Player 2 keyboard bindings already exist; not changing anything (use --overwrite-p2).")
p1 = players[0]
used = {v["OEHIDEventKeycode"] for v in p1.values()}
clash = used & set(P2.values())
if clash:
    sys.exit(f"P2 keys clash with P1: {sorted(clash)}; not changing anything.")

os.makedirs(BACKUP_DIR, exist_ok=True)
bk = os.path.join(BACKUP_DIR, "Default.oebindings." + time.strftime("%Y%m%d-%H%M%S"))
shutil.copy2(BIND, bk)
template = next(iter(p1.values()))
p2 = {name: {**copy.deepcopy(template), "OEHIDEventKeycode": usage} for name, usage in P2.items()}
if len(players) >= 2: players[1] = p2      # replace player 2 only; player 1 untouched
else: players.append(p2)
tmp = BIND + ".tmp"
with open(tmp, "wb") as f:
    plistlib.dump(data, f, fmt=fmt)
os.replace(tmp, BIND)
print(f"backup: {bk}")
print(f"added player 2 ({len(P2)} keys); format {'binary' if fmt == plistlib.FMT_BINARY else 'xml'}")
