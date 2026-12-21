#!/usr/bin/env python3
"""Turn the phone controller's overlays.json + overlay images into the files the
touchscreen firmware reads from LittleFS: one baseline JPEG per game (the card
cropped to its keypad grid and fitted into the 320x400 card area) and an
index.json with titles, grid fractions and side-button labels.

    make_overlays.py --db ../overlays.json --images ../overlays --out data

Images that overlays.json only gives a url for are downloaded into --images
first (the root overlays/ folder is gitignored and filled the same way by
server.py). Run with the PlatformIO venv's python, which has Pillow.
"""
import argparse, json, os, re, sys, urllib.request

CARD_BOX = (320, 400)   # the keypad area on the 320x480 screen
SIDE_SIZE = (320, 80)   # the side-button strip under it
KEYPAD_DEFAULT_SIZE = (272, 400)
JPEG_QUALITY = 85
KEY_LABELS = ["1", "2", "3", "4", "5", "6", "7", "8", "9", "CLEAR", "0", "ENTER"]


SLUG_MAX = 32 - len("-side.jpg")   # LittleFS file names are at most 32 characters


def slug(title):
    return re.sub(r"[^a-z0-9]+", "-", title.lower()).strip("-")[:SLUG_MAX].rstrip("-")


def crop_box(grid, size):
    """Outer grid edges as (left, top, right, bottom) pixels. Values <= 1 are fractions of the image."""
    w, h = size
    def px(v, full): return int(round(v * full)) if v <= 1 else int(round(v))
    cols, rows = grid["cols"], grid["rows"]
    return (px(cols[0], w), px(rows[0], h), px(cols[-1], w), px(rows[-1], h))


def fit(size, box=CARD_BOX):
    """Largest size with the same aspect that fits in box; width rounded down to a multiple of 4."""
    w, h = size
    bw, bh = box
    if w * bh <= bw * h:          # height-limited
        fh = bh
        fw = (w * bh) // h
    else:                         # width-limited
        fw = bw
        fh = (h * bw) // w
    fw -= fw % 4
    return (fw, fh)


def grid_fractions(grid, box):
    """Grid edges as fractions of the cropped card (box = crop_box result), so
    the outer edges become 0 and 1. A fractional grid is normalised directly;
    a pixel grid is measured against the crop box."""
    cols, rows = grid["cols"], grid["rows"]
    if all(v <= 1 for v in cols + rows):
        c0, c1, r0, r1 = cols[0], cols[-1], rows[0], rows[-1]
        return {"cols": [(c - c0) / (c1 - c0) for c in cols], "rows": [(r - r0) / (r1 - r0) for r in rows]}
    l, t, r, b = box
    return {"cols": [(c - l) / (r - l) for c in cols], "rows": [(y - t) / (b - t) for y in rows]}


def _font(size):
    from PIL import ImageFont
    try:
        return ImageFont.load_default(size=size)
    except TypeError:            # very old Pillow: fixed-size bitmap font
        return ImageFont.load_default()


def _text_fit(draw, text, box_w, max_size, min_size=10):
    """Largest font size (<= max_size) at which text fits in box_w pixels."""
    size = max_size
    while size > min_size:
        f = _font(size)
        if draw.textlength(text, font=f) <= box_w:
            return f
        size -= 2
    return _font(min_size)


def render_side(labels):
    """320x80 strip with three zones: top, bottom-left, bottom-right side buttons."""
    from PIL import Image, ImageDraw
    img = Image.new("RGB", SIDE_SIZE, (24, 24, 28))
    d = ImageDraw.Draw(img)
    names = [labels.get("top") or "TOP", labels.get("bl") or "LEFT", labels.get("br") or "RIGHT"]
    zone = SIDE_SIZE[0] // 3
    for i, name in enumerate(names):
        x0 = i * zone
        d.rounded_rectangle([x0 + 4, 6, x0 + zone - 5, SIDE_SIZE[1] - 7], radius=8, outline=(120, 120, 130), width=2)
        f = _text_fit(d, name, zone - 16, 22)
        tw = d.textlength(name, font=f)
        d.text((x0 + (zone - tw) / 2, SIDE_SIZE[1] / 2), name, fill=(235, 235, 235), font=f, anchor="lm")
    return img


def render_fallback_keypad():
    """Plain 3x4 keypad used when no overlay matches the running game."""
    from PIL import Image, ImageDraw
    w, h = KEYPAD_DEFAULT_SIZE
    img = Image.new("RGB", (w, h), (30, 30, 34))
    d = ImageDraw.Draw(img)
    cw, ch = w / 3, h / 4
    for i, label in enumerate(KEY_LABELS):
        r, c = divmod(i, 3)
        x0, y0 = c * cw, r * ch
        d.rounded_rectangle([x0 + 5, y0 + 5, x0 + cw - 6, y0 + ch - 6], radius=10, fill=(60, 60, 68), outline=(150, 150, 160), width=2)
        f = _text_fit(d, label, cw - 20, 44 if len(label) == 1 else 22)
        tw = d.textlength(label, font=f)
        d.text((x0 + (cw - tw) / 2, y0 + ch / 2), label, fill=(240, 240, 240), font=f, anchor="lm")
    return img


def _default_fetch(url, dest):
    req = urllib.request.Request(url, headers={"User-Agent": "intelliv-screen-make-overlays/1.0"})
    with urllib.request.urlopen(req, timeout=30) as r, open(dest, "wb") as f:
        f.write(r.read())


def _image_path(game, images_dir):
    if game.get("image"):
        return os.path.join(images_dir, os.path.basename(game["image"]))
    if game.get("url"):
        return os.path.join(images_dir, os.path.basename(game["url"].split("?")[0]))
    return None


def build(db, images_dir, out_dir, fetch=_default_fetch):
    from PIL import Image
    os.makedirs(out_dir, exist_ok=True)
    default_grid = db.get("default_grid")
    games = []
    for g in db.get("games", []):
        titles = g.get("titles") or []
        if not titles:
            continue
        path = _image_path(g, images_dir)
        if path is None:
            print(f"skip {titles[0]}: no image or url", file=sys.stderr)
            continue
        if not os.path.exists(path):
            if fetch is None or not g.get("url"):
                print(f"skip {titles[0]}: image missing", file=sys.stderr)
                continue
            fetch(g["url"], path)
        img = Image.open(path).convert("RGB")
        grid = g.get("grid") or default_grid
        box = crop_box(grid, img.size)
        card = img.crop(box)
        w, h = fit(card.size)
        card = card.resize((w, h), Image.LANCZOS)
        fname = slug(titles[0]) + ".jpg"
        card.save(os.path.join(out_dir, fname), "JPEG", quality=JPEG_QUALITY, optimize=True, progressive=False)
        side = g.get("side") or None
        side_file = None
        if side:
            side_file = slug(titles[0]) + "-side.jpg"
            render_side(side).save(os.path.join(out_dir, side_file), "JPEG", quality=JPEG_QUALITY, progressive=False)
        games.append({
            "titles": titles,
            "file": fname,
            "w": w, "h": h,
            "grid": grid_fractions(grid, box),
            "side": side,
            "side_file": side_file,
            "labels": g.get("labels") or [],
        })
    render_fallback_keypad().save(os.path.join(out_dir, "keypad-default.jpg"), "JPEG", quality=JPEG_QUALITY, progressive=False)
    render_side({}).save(os.path.join(out_dir, "side-default.jpg"), "JPEG", quality=JPEG_QUALITY, progressive=False)
    with open(os.path.join(out_dir, "index.json"), "w") as f:
        json.dump({"games": games}, f, indent=1)
    return games


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--db", default=os.path.join(os.path.dirname(__file__), "..", "..", "overlays.json"))
    ap.add_argument("--images", default=os.path.join(os.path.dirname(__file__), "..", "..", "overlays"))
    ap.add_argument("--out", default=os.path.join(os.path.dirname(__file__), "..", "data"))
    a = ap.parse_args(argv)
    with open(a.db) as f:
        db = json.load(f)
    games = build(db, a.images, a.out)
    total = sum(os.path.getsize(os.path.join(a.out, g["file"])) for g in games)
    print(f"{len(games)} overlays -> {a.out} ({total // 1024} KB of JPEG)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
