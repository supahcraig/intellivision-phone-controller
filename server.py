"""Phone-as-Intellivision-controller POC: one stdlib server for HTTP(S) + WebSocket.

  python3 -I server.py            # HTTP on :8765 (tap test)
  python3 -I server.py --dry-run  # log events only, inject no keys
  HTTPS on :8766 also starts if cert.pem/key.pem exist in this folder (tilt test).
"""
import base64, hashlib, json, os, re, socket, ssl, struct, sys, threading, time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
_KNOWN_FLAGS = {"--vhid", "--dry-run"}
_bad = [a for a in sys.argv[1:] if a not in _KNOWN_FLAGS]
if _bad:
    sys.exit(f"unknown argument(s): {' '.join(_bad)}  (did you mean --vhid or --dry-run?)")
LINUX = sys.platform.startswith("linux")   # RetroPie on a Raspberry Pi: jzIntv + a uinput virtual keyboard
_vhid = None
if LINUX:
    import keys_uinput as keys
else:
    import keys as _cg
    try:
        import keys_vhid as _vhid
    except ImportError:
        pass
    keys = _vhid if "--vhid" in sys.argv else _cg  # replaceable input backend
try:
    import hid_latency
except Exception:   # macOS only (IOKit)
    hid_latency = None
LAT_KEY = 111   # HID usage F20: the latency test presses it; nothing should react to it
LAT = {"ok": False, "why": "not started"}
lat_lock = threading.Lock()

DRY = "--dry-run" in sys.argv
KEYPAD = {"1", "2", "3", "4", "5", "6", "7", "8", "9", "0", "clear", "enter", "top", "bl", "br"}
DIRS = {"up", "down", "left", "right"}
STALE_S = 0.5
TYPES = {".html": "text/html", ".json": "application/json", ".png": "image/png", ".jpg": "image/jpeg", ".jpeg": "image/jpeg"}
TYPES_EXT = (".png", ".jpg", ".jpeg")
MIN_HOLD_S = 0.15  # the 150ms probe tap worked in-game; phone taps were 2-60ms
lock = threading.Lock()


def latency_probe():
    """One test press: time the bridge's reply and when the key shows up at the HID layer (where OpenEmu reads it)."""
    if not LAT["ok"]:
        return {"error": LAT["why"]}
    with lat_lock:
        t0 = hid_latency.now_ns()
        keys.raw(LAT_KEY, True)
        t1 = hid_latency.now_ns()
        seen = hid_latency.wait_for(LAT_KEY, 1, t0, timeout=0.5)
        keys.raw(LAT_KEY, False)
        hid_latency.wait_for(LAT_KEY, 0, t1, timeout=0.5)
    r = {"bridge": (t1 - t0) / 1e6}
    if seen: r["hid"] = (seen[0] - t0) / 1e6
    else: r["error"] = "test key never reached the HID layer"
    return r


def log(msg):
    print(time.strftime("%H:%M:%S") + f".{int(time.time()*1000)%1000:03d} " + msg, flush=True)


def front_app():
    if LINUX: return "jzIntv"
    import subprocess
    asn = subprocess.run(["lsappinfo", "front"], capture_output=True, text=True).stdout.strip()
    out = subprocess.run(["lsappinfo", "info", "-only", "name", asn], capture_output=True, text=True).stdout
    return out.split("=", 1)[-1].strip().strip('"') or "?"


def inject(name, down, player=1):
    if DRY: return
    try:
        keys.key(name, down, player)
    except KeyError:
        log(f"  no keyboard binding for P{player} '{name}'" + ("" if LINUX else " (set one in OpenEmu > Preferences > Controls)"))


class Conn:
    """Held state for one phone connection, per controller (1/2); released on disconnect or stale disc stream.
    Messages may carry "p" (controller) so one phone can drive both controllers (e.g. Microsurgeon)."""
    def __init__(self, peer):
        self.addr, self.player = peer, 1
        self.peer, self.held_keys, self.held_dirs, self.last_tilt = f"{peer} P1", set(), {}, {}
        self.down_at, self.pending_up = {}, {}

    def tag(self, p):
        return "" if p == self.player else f" ->C{p}"

    def press(self, k, p):
        key = (k, p)
        with lock:
            t = self.pending_up.pop(key, None)
            if t: t.cancel()                      # re-pressed before its delayed release: stay held
            elif key not in self.held_keys:
                self.held_keys.add(key); inject(k, True, p)
            self.down_at[key] = time.time()
        log(f"{self.peer} KEY DOWN {k}{self.tag(p)}   [front app: {front_app()}]")

    def release(self, k, p, force=False):
        key = (k, p)
        with lock:
            if key not in self.held_keys: return
            wait = 0 if force else MIN_HOLD_S - (time.time() - self.down_at.get(key, 0))
            if wait > 0:                          # stretch short taps so the game's keypad scan sees them
                if key not in self.pending_up:
                    t = threading.Timer(wait, self._up, (k, p, f"held to {int(MIN_HOLD_S*1000)}ms"))
                    self.pending_up[key] = t; t.start()
                return
        self._up(k, p, "force" if force else "")

    def _up(self, k, p, note):
        key = (k, p)
        with lock:
            self.pending_up.pop(key, None)
            if key not in self.held_keys: return
            self.held_keys.discard(key); inject(k, False, p)
            held = int((time.time() - self.down_at.get(key, time.time())) * 1000)
        log(f"{self.peer} KEY UP   {k}{self.tag(p)}   (down {held}ms{', ' + note if note else ''})")

    def set_dirs(self, new, why, p):
        with lock:
            old = self.held_dirs.get(p, set())
            for d in old - new: inject(d, False, p)
            for d in new - old: inject(d, True, p)
            self.held_dirs[p] = set(new)
        if old != new:
            log(f"{self.peer} DIR{self.tag(p)} {'+'.join(sorted(old)) or 'neutral'} -> {'+'.join(sorted(new)) or 'neutral'} ({why})")

    def release_all(self, why):
        for k, p in list(self.held_keys): self.release(k, p, force=True)
        for p in list(self.held_dirs): self.set_dirs(set(), why, p)


def ws_recv(sock):
    def rd(n):
        b = b""
        while len(b) < n:
            c = sock.recv(n - len(b))
            if not c: raise ConnectionError
            b += c
        return b
    h = rd(2); op = h[0] & 0x0F; n = h[1] & 0x7F
    if n == 126: n = struct.unpack(">H", rd(2))[0]
    elif n == 127: n = struct.unpack(">Q", rd(8))[0]
    mask = rd(4) if h[1] & 0x80 else b"\0\0\0\0"
    data = bytes(b ^ mask[i % 4] for i, b in enumerate(rd(n)))
    return op, data


CLIENTS = {}          # sock -> send lock, for pushing the current game to every phone
GAME = {"title": None}
IGNORE_TITLES = {"", "OpenEmu", "System Files", "Preferences", "Settings", "Controls"}
GAME_SCRIPT = ('tell application "System Events" to tell process "OpenEmu" to get value of attribute "AXTitle" of every window')


GAME_FILE = "/dev/shm/intv-phone-game"   # written by RetroPie's runcommand-onstart.sh (pi/ in this repo)


def rom_title(path):
    """/home/pi/RetroPie/roms/intellivision/B-17 Bomber (1981) (Mattel) [!].int -> B-17 Bomber"""
    stem = os.path.splitext(os.path.basename(path.strip()))[0]
    return re.sub(r"\s*[\(\[][^\)\]]*[\)\]]", "", stem).strip() or None


def current_game():
    if LINUX:
        try:
            with open(GAME_FILE) as f: return rom_title(f.read())
        except FileNotFoundError:
            return None
    return mac_current_game()


def mac_current_game():
    """Frontmost OpenEmu window whose title isn't one of OpenEmu's own windows (windows come in front-to-back order)."""
    import subprocess
    r = subprocess.run(["osascript", "-e", GAME_SCRIPT], capture_output=True, text=True, timeout=5)
    if r.returncode != 0:
        return None
    for t in (x.strip() for x in r.stdout.strip().split(", ")):
        if t not in IGNORE_TITLES and t != "missing value":
            return t
    return None


def push(sock, obj):
    lock = CLIENTS.get(sock)
    if lock:
        with lock:
            try: ws_send(sock, json.dumps(obj))
            except OSError: pass


def game_watcher():
    while True:
        try:
            g = current_game()
        except Exception:
            g = None
        if g != GAME["title"]:
            GAME["title"] = g
            log(f"GAME -> {g or '(none)'}")
            for sock in list(CLIENTS): push(sock, {"game": g})
        time.sleep(1.5)


OVERLAY_DIR, OVERLAY_JSON = os.path.join(HERE, "overlays"), os.path.join(HERE, "overlays.json")
os.makedirs(os.path.join(HERE, "overlays"), exist_ok=True)


def title_from_filename(fn):
    """night-stalker-overlay.jpg -> Night Stalker"""
    stem = os.path.splitext(fn)[0]
    stem = re.sub(r"[-_ ]*overlay$", "", stem, flags=re.I)
    return " ".join(w.capitalize() for w in re.split(r"[-_ ]+", stem) if w)


IMG_PAIRS = (("image", "url"), ("image_p2", "url_p2"))


def resolve_images(db):
    """An entry may give just a url: its image is then overlays/<file name from the url>, cached there."""
    from urllib.parse import urlparse
    for g in db.get("games", []):
        for img_key, url_key in IMG_PAIRS:
            url = g.get(url_key)
            if url and not g.get(img_key):
                name = os.path.basename(urlparse(url).path)
                if name.lower().endswith(TYPES_EXT):
                    g[img_key] = f"overlays/{name}"
    return db


def load_overlays():
    with open(OVERLAY_JSON) as f:
        return resolve_images(json.load(f))


def sync_overlays():
    """Add a JSON entry for each image in overlays/ that no entry references. Returns the new titles."""
    with open(OVERLAY_JSON) as f:
        db = json.load(f)                  # written back as-is, so urls are not expanded into image paths
    used = {os.path.basename(v) for g in resolve_images(json.loads(json.dumps(db))).get("games", [])
            for k, v in g.items() if k.startswith("image") and isinstance(v, str)}
    files = sorted(f for f in os.listdir(OVERLAY_DIR) if f.lower().endswith(TYPES_EXT) and not f.startswith("."))
    for gone in sorted(used - set(files)):
        log(f"OVERLAYS: image missing for entry: {gone} (entry kept)")
    added = []
    for fn in files:
        if fn not in used:
            t = title_from_filename(fn)
            db.setdefault("games", []).append({"titles": [t], "image": f"overlays/{fn}"})
            added.append(t)
    if added:
        write_overlays(db)
    return added


ADMIN_IPS = ("127.0.0.1", "::1", "::ffff:127.0.0.1")
MAX_SAVE = 1_000_000


def validate_db(db):
    """Problems with an overlays.json document, as readable messages (empty list = fine)."""
    errs = []
    if not isinstance(db, dict) or not isinstance(db.get("games"), list):
        return ["top level must be an object with a games list"]
    def ints(v, n): return isinstance(v, list) and len(v) == n and all(isinstance(x, (int, float)) for x in v) \
        and all(a < b for a, b in zip(v, v[1:]))
    dg = db.get("default_grid")
    if dg is not None and not (isinstance(dg, dict) and ints(dg.get("cols"), 4) and ints(dg.get("rows"), 5)):
        errs.append("default_grid needs 4 ascending cols and 5 ascending rows")
    for i, g in enumerate(db["games"]):
        name = f"game {i + 1}"
        if not isinstance(g, dict): errs.append(f"{name}: must be an object"); continue
        t = g.get("titles")
        if not (isinstance(t, list) and t and all(isinstance(x, str) and x.strip() for x in t)):
            errs.append(f"{name}: titles must be a list of names"); 
        else:
            name = t[0]
        for k in ("url", "url_p2"):
            if k in g and not (isinstance(g[k], str) and g[k].startswith(("https://", "http://"))):
                errs.append(f"{name}: {k} must start with http:// or https://")
        for k in ("image", "image_p2"):
            if k in g and not (isinstance(g[k], str) and g[k].lower().endswith(TYPES_EXT)):
                errs.append(f"{name}: {k} must be a .png/.jpg path")
        if not (g.get("url") or g.get("image")):
            errs.append(f"{name}: needs a card url or image")
        if "grid" in g and not (isinstance(g["grid"], dict) and ints(g["grid"].get("cols"), 4) and ints(g["grid"].get("rows"), 5)):
            errs.append(f"{name}: grid needs 4 ascending column edges and 5 ascending row edges")
        if "side" in g and not (isinstance(g["side"], dict) and all(k in ("top", "bl", "br") and isinstance(v, str) for k, v in g["side"].items())):
            errs.append(f"{name}: side must name top / bl / br")
        if "labels" in g and not (isinstance(g["labels"], list) and all(isinstance(x, str) and x in KEYPAD for x in g["labels"])):
            errs.append(f"{name}: labels must be keypad keys (1-9, 0, clear, enter)")
    return errs


def write_overlays(db):
    tmp = OVERLAY_JSON + ".tmp"
    with open(tmp, "w") as f:
        json.dump(db, f, indent=2); f.write("\n")
    os.replace(tmp, OVERLAY_JSON)


def handle_save(client_ip, body):
    """POST /admin/save: (status, reply). Only the Mac itself may save."""
    if client_ip not in ADMIN_IPS:
        return 403, {"errors": ["saving is only allowed from this Mac"]}
    if len(body) > MAX_SAVE:
        return 400, {"errors": ["too large"]}
    try:
        db = json.loads(body)
    except ValueError as e:
        return 400, {"errors": [f"not valid JSON: {e}"]}
    errs = validate_db(db)
    if errs:
        return 400, {"errors": errs}
    write_overlays(db)
    log(f"ADMIN: saved overlays.json ({len(db['games'])} games)")
    return 200, {"ok": True}


def fetch_missing_images():
    """Download overlay images that overlays.json gives a url for but that aren't in overlays/ yet.
    url / url_p2 pair with image / image_p2. Images are cached locally and kept out of git.
    Returns True if any image is still missing (so the caller retries later)."""
    import urllib.request
    missing = False
    for g in load_overlays().get("games", []):
        for img_key, url_key in IMG_PAIRS:
            img, url = g.get(img_key), g.get(url_key)
            if not img or not url or not url.startswith(("https://", "http://")):
                continue
            dest = os.path.join(OVERLAY_DIR, os.path.basename(img))
            if os.path.exists(dest):
                continue
            try:
                req = urllib.request.Request(url, headers={"User-Agent": "intellivision-phone-controller"})
                with urllib.request.urlopen(req, timeout=15) as r:
                    ctype = r.headers.get("Content-Type", "")
                    data = r.read(5_000_001)
                if not ctype.startswith("image/") or len(data) > 5_000_000:
                    log(f"OVERLAYS: skipped {url} (type {ctype or '?'}, {len(data)} bytes)"); missing = True; continue
                with open(dest + ".tmp", "wb") as f:
                    f.write(data)
                os.replace(dest + ".tmp", dest)
                log(f"OVERLAYS: downloaded {os.path.basename(img)} from {url}")
            except Exception as e:
                log(f"OVERLAYS: download failed for {url}: {e}"); missing = True
    return missing


def overlay_watcher():
    """Every 2 s: on any change to overlays/ or overlays.json, fetch missing images, add entries for
    dropped-in images and tell phones to reload. A failed download is retried once a minute."""
    seen, retry_at = None, 0
    while True:
        try:
            snap = (sorted(os.listdir(OVERLAY_DIR)), os.path.getmtime(OVERLAY_JSON))
            if snap != seen or (retry_at and time.time() >= retry_at):
                retry_at = time.time() + 60 if fetch_missing_images() else 0
                added = sync_overlays()
                for t in added:
                    log(f"OVERLAYS: added '{t}' (default grid) to overlays.json")
                now = (sorted(os.listdir(OVERLAY_DIR)), os.path.getmtime(OVERLAY_JSON))
                if seen is not None and now != seen:   # tell phones to reload (also covers hand edits to the JSON)
                    for sock in list(CLIENTS): push(sock, {"overlays": "changed"})
                seen = now
        except Exception as e:
            log(f"OVERLAYS: error {e}")
        time.sleep(2)


def ws_send(sock, text):
    p = text.encode(); n = len(p)
    hdr = bytes([0x81, n]) if n < 126 else bytes([0x81, 126]) + struct.pack(">H", n)
    sock.sendall(hdr + p)


class Handler(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"
    def log_message(self, *a): pass

    def do_GET(self):
        if self.path == "/ws" and self.headers.get("Upgrade", "").lower() == "websocket":
            return self.websocket()
        req = self.path.split("?")[0]
        # serve only: the page, overlays.json, and images in this folder or overlays/ (bare names, no other paths)
        base = os.path.basename(req)
        img = base.lower().endswith(TYPES_EXT) and base not in ("", ".", "..")
        name = ("index.html" if req == "/" else "overlays.json" if req == "/overlays.json"
                else "admin.html" if req in ("/admin", "/admin/")
                else "raw:overlays.json" if req == "/admin/overlays.json"
                else base if img and req == "/" + base
                else "overlays/" + base if img and req == "/overlays/" + base else None)
        raw = name == "raw:overlays.json"
        if raw: name = "overlays.json"
        path = os.path.join(HERE, name) if name else None
        if not path or not os.path.exists(path):
            self.send_error(404); return
        body = (json.dumps(load_overlays()).encode() if name == "overlays.json" and not raw
                else open(path, "rb").read())
        self.send_response(200)
        self.send_header("Content-Type", TYPES[os.path.splitext(name)[1].lower()])
        self.send_header("Cache-Control", "no-store")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers(); self.wfile.write(body)

    def do_POST(self):
        if self.path.split("?")[0] != "/admin/save":
            self.send_error(404); return
        n = int(self.headers.get("Content-Length") or 0)
        body = self.rfile.read(min(n, MAX_SAVE + 1))
        status, reply = handle_save(self.client_address[0], body)
        out = json.dumps(reply).encode()
        self.send_response(status)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(out)))
        self.end_headers(); self.wfile.write(out)

    def websocket(self):
        acc = base64.b64encode(hashlib.sha1((self.headers["Sec-WebSocket-Key"] +
              "258EAFA5-E914-47DA-95CA-C5AB0DC85B11").encode()).digest()).decode()
        self.send_response(101); self.send_header("Upgrade", "websocket")
        self.send_header("Connection", "Upgrade"); self.send_header("Sec-WebSocket-Accept", acc)
        self.end_headers(); self.wfile.flush()
        sock = self.connection
        c = Conn(f"{self.client_address[0]}{' wss' if isinstance(sock, ssl.SSLSocket) else ' ws'}")
        log(f"{c.peer} CONNECTED{' (dry-run)' if DRY else ''}")
        CLIENTS[sock] = threading.Lock()
        push(sock, {"game": GAME["title"]})
        alive = [True]

        def watchdog():
            while alive[0]:
                time.sleep(0.1)
                for p, held in list(c.held_dirs.items()):
                    if held and time.time() - c.last_tilt.get(p, 0) > STALE_S:
                        c.set_dirs(set(), "stale stream", p)
        threading.Thread(target=watchdog, daemon=True).start()
        try:
            while True:
                op, data = ws_recv(sock)
                if op == 8: break
                if op == 9: sock.sendall(bytes([0x8A, 0])); continue
                if op != 1: continue
                m = json.loads(data)
                t = m.get("t")
                if t == "ping":                     # latency test: Wi-Fi round trip, measured on the phone
                    push(sock, {"pong": m.get("id"), "c": m.get("c")}); continue
                if t == "lat":                      # latency test: one test key through bridge + HID layer
                    try: r = latency_probe()
                    except OSError as e: r = {"error": f"bridge: {e}"}
                    push(sock, {"lat": m.get("id"), "c": m.get("c"), **r}); continue
                if t == "latlog":                   # the phone's summary, so it lands in this log too
                    for line in str(m.get("text", ""))[:2000].splitlines(): log(f"{c.peer} LATENCY {line}")
                    continue
                p = m.get("p") if m.get("p") in (1, 2) else c.player   # optional per-message controller
                if t == "down" and m.get("k") in KEYPAD: c.press(m["k"], p)
                elif t == "up" and m.get("k") in KEYPAD: c.release(m["k"], p)
                elif t in ("tilt", "dpad"):
                    c.last_tilt[p] = time.time()
                    c.set_dirs({d for d in m.get("dirs", []) if d in DIRS}, t, p)
                elif t == "releaseAll": c.release_all(m.get("why", "phone"))
                elif t == "hello":
                    pl = int(m.get("player", 1)) if str(m.get("player", 1)) in ("1", "2") else 1
                    if pl != c.player: c.release_all("player change")
                    c.player, c.peer = pl, f"{c.addr} P{pl}"
                    bound = keys.reload() if hasattr(keys, "reload") else [1]
                    log(f"{c.peer} is player {pl}" + ("" if pl in bound else "  (OpenEmu has NO keyboard bindings for this player yet)"))
                    push(sock, {"player": pl, "bound": pl in bound})
                push(sock, {"ack": t, "k": m.get("k"), "p": p, "dirs": sorted(c.held_dirs.get(p, ()))})
        except (ConnectionError, OSError, ValueError):
            pass
        finally:
            alive[0] = False
            CLIENTS.pop(sock, None)
            c.release_all("disconnect")
            log(f"{c.peer} DISCONNECTED (all inputs released)")


def lan_ip():
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    try:
        s.connect(("192.168.0.1", 9)); return s.getsockname()[0]
    finally:
        s.close()


if __name__ == "__main__":
    if not DRY and not keys.can_post():
        if keys is _vhid:
            sys.exit("Cannot reach vhid-bridge on 127.0.0.1:8767; start it first (sudo ./vhid-bridge/vhid-bridge) "
                     "and wait for 'virtual_hid_keyboard_ready 1', or run with --dry-run.")
        sys.exit("Cannot open /dev/uinput (is this user in the input group?); run with --dry-run to test."
                 if LINUX else "No permission to post key events; run with --dry-run or grant Accessibility.")
    if keys is _vhid and not DRY and hid_latency:
        if LAT_KEY in {u for p in keys.PLAYERS.values() for u in p.values()}:
            LAT["why"] = "F20 is bound in OpenEmu; latency test disabled"
        else:
            ok, why = hid_latency.start()
            LAT.update(ok=ok, why=why or "")
    else:
        LAT["why"] = "latency test needs --vhid (and not --dry-run)"
    log("Latency test: ready" if LAT["ok"] else f"Latency test: off ({LAT['why']})")
    ip = lan_ip()
    http = ThreadingHTTPServer(("0.0.0.0", 8765), Handler)
    threading.Thread(target=http.serve_forever, daemon=True).start()
    threading.Thread(target=game_watcher, daemon=True).start()
    threading.Thread(target=overlay_watcher, daemon=True).start()
    log(f"Tap test:  http://{ip}:8765/{'   [DRY RUN]' if DRY else ''}")
    cert, key = os.path.join(HERE, "cert.pem"), os.path.join(HERE, "key.pem")
    if os.path.exists(cert) and os.path.exists(key):
        https = ThreadingHTTPServer(("0.0.0.0", 8766), Handler)
        ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER); ctx.load_cert_chain(cert, key)
        https.socket = ctx.wrap_socket(https.socket, server_side=True)
        threading.Thread(target=https.serve_forever, daemon=True).start()
        log(f"Tilt test: https://{ip}:8766/")
    else:
        log("No cert.pem/key.pem: HTTPS (tilt) disabled")
    try:
        while True: time.sleep(3600)
    except KeyboardInterrupt:
        pass
