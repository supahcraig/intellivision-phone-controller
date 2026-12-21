# Generates docs/wiring.svg: python3 tools/make_wiring_svg.py (run from intelliv-screen/)
# Generates intelliv-screen/docs/wiring.svg
W, H = 1000, 1060
out = []
def el(s): out.append(s)
def text(x, y, s, cls="t", anchor="start", extra=""):
    el(f'<text x="{x}" y="{y}" class="{cls}" text-anchor="{anchor}" {extra}>{s}</text>')
def rect(x, y, w, h, fill, stroke, rx=4, extra=""):
    el(f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="{rx}" fill="{fill}" stroke="{stroke}" {extra}/>')
def pin(x, y, label, side="right", used=True, note=""):
    fill = "#c8a94a" if used else "#dfe3e8"
    el(f'<rect x="{x-7}" y="{y-7}" width="14" height="14" fill="{fill}" stroke="#6b5a1e"/>')
    el(f'<circle cx="{x}" cy="{y}" r="3" fill="#2b2b2b"/>')
    if side == "right":
        text(x+12, y+4, label, "pin"); 
        if note: text(x+12+len(label)*7.5+6, y+4, note, "gp")
    else:
        text(x-12, y+4, label, "pin", "end")
        if note: text(x-12-len(label)*7.5-6, y+4, note, "gp", "end")
def wire(pts, colour, width=3, dash=""):
    d = " ".join(f"{x},{y}" for x, y in pts)
    el(f'<polyline points="{d}" fill="none" stroke="{colour}" stroke-width="{width}" stroke-linejoin="round" stroke-linecap="round" {dash}/>')

RED, BLK, GRN, YEL, BLU, ORG, PUR, GRY = "#d33", "#222", "#2a9d3a", "#e0b400", "#2b6fd6", "#f07c1a", "#8e44ad", "#7a7a7a"

el(f'<svg xmlns="http://www.w3.org/2000/svg" width="{W}" height="{H}" viewBox="0 0 {W} {H}" font-family="Helvetica, Arial, sans-serif">')
el('<style>.t{font-size:13px;fill:#222}.s{font-size:11px;fill:#666}.h{font-size:18px;font-weight:bold;fill:#111}.pin{font-size:12px;fill:#f4f6f8}.pind{font-size:12px;fill:#222}.gp{font-size:10px;fill:#aab4bf}.gpd{font-size:10px;fill:#777}.lbl{font-size:12px;font-weight:bold;fill:#111}.mono{font-family:Menlo,Consolas,monospace}</style>')
rect(0, 0, W, H, "#ffffff", "none", 0)
text(24, 36, "intelliv-screen wiring: ES3C35P + MCP23017 + ADS1115 + HW-504 thumbstick + 3 side buttons", "h")
text(24, 55, "Everything hangs off the display board's 4-pin I2C port through a breadboard junction. One bus, three addresses: touch 0x55 (on the board), MCP23017 0x27, ADS1115 0x48.", "s")
text(24, 70, "Wire colours follow the bench build: red 3V3, black GND, green SDA, yellow SCL. Filled pins are the ones in use.", "s")

# ---- ES3C35P board (left) ----
bx, by, bw, bh = 40, 100, 250, 430
rect(bx, by, bw, bh, "#1f2d3d", "#0e1620", 10, 'stroke-width="2"')
rect(bx+20, by+18, bw-40, 300, "#0b0f14", "#4a5663", 4)           # screen
text(bx+bw/2, by+150, "3.5\" ST77922", "gp", "middle", 'style="font-size:12px"')
text(bx+bw/2, by+168, "320x480 touch panel", "gp", "middle")
text(bx+bw/2, by+186, "(touch at I2C 0x55)", "gp", "middle")
rect(bx+bw/2-22, by+bh-18, 44, 18, "#b9c2cc", "#6b7682", 3)        # USB-C
text(bx+bw/2, by+bh+18, "USB-C (native USB, /dev/cu.usbmodem*)", "s", "middle")
text(bx+bw/2, by+bh+34, "LCDWIKI ES3C35P: ESP32-S3 N16R8", "lbl", "middle")
# I2C port: 4 pins on the right edge near the bottom
text(bx+bw-16, by+335, "I2C port (pin order: see silkscreen)", "gp", "end")
i2c = [("GND", BLK, 350), ("3V3", RED, 375), ("SDA", GRN, 400), ("SCL", YEL, 425)]
notes = {"SDA": "GPIO38", "SCL": "GPIO39", "3V3": "3.3 V out", "GND": ""}
for name, col, yy in i2c:
    pin(bx+bw-14, by+yy, name, "left", True, notes[name])

# ---- breadboard junction (centre) ----
jx = 420
rect(jx-60, 120, 150, 420, "#f3efe6", "#cbbf9f", 8)
text(jx+15, 140, "breadboard", "lbl", "middle")
text(jx+15, 155, "junction", "s", "middle")
rails = [("GND rail", BLK, jx-30), ("3V3 rail", RED, jx-5), ("SDA row", GRN, jx+35), ("SCL row", YEL, jx+60)]
for name, col, xx in rails:
    wire([(xx, 175), (xx, 520)], col, 5)
    text(xx, 168, name.split()[0], "gpd", "middle")
wire([(jx-30, 520), (jx-30, 975), (960, 975)], BLK, 3)
text(700, 990, "ground bus (same GND as the rail)", "gpd")
text(jx+15, 535, "rails: power/GND buses, rows: SDA, SCL", "gpd", "middle")

# board -> junction wires
for (name, col, yy), (rn, rc, xx) in zip(i2c, rails):
    wire([(bx+bw+2, by+yy), (xx, by+yy)], col)

# ---- MCP23017 (right top) ----
mx, my, mw, mh = 640, 100, 320, 170
rect(mx, my, mw, mh, "#243b53", "#102033", 8, 'stroke-width="2"')
text(mx+mw/2, my+22, "Waveshare MCP23017 I/O expander (0x27)", "lbl", "middle", 'style="fill:#f4f6f8"')
text(mx+mw/2, my+38, "6-wire ribbon on the left, GPIO header along the bottom", "gp", "middle")
ribbon = [("VCC", RED, True), ("GND", BLK, True), ("SDA", GRN, True), ("SCL", YEL, True), ("INTA", GRY, False), ("INTB", GRY, False)]
for i, (name, col, used) in enumerate(ribbon):
    yy = my + 60 + i*18
    pin(mx+14, yy, name, "right", used, "" if used else "not connected")
# header pins PA0..PA3 + GND along the bottom
hdr = [("PA0", "stick SW"), ("PA1", "button: top"), ("PA2", "button: bottom-left"), ("PA3", "button: bottom-right"), ("GND", "")]
hx0 = mx + 150
for i, (name, note) in enumerate(hdr):
    xx = hx0 + i*38
    el(f'<rect x="{xx-7}" y="{my+mh-21}" width="14" height="14" fill="#c8a94a" stroke="#6b5a1e"/><circle cx="{xx}" cy="{my+mh-14}" r="3" fill="#2b2b2b"/>')
    text(xx, my+mh-26, name, "pin", "middle")
text(mx+150, my+66, "pull-ups on PA0..PA3 are internal;", "gp")
text(mx+150, my+80, "each switch just pulls its pin to GND.", "gp")
text(mx+150, my+94, "PA0 or PA1 = top, PA2 = bottom-left,", "gp")
text(mx+150, my+108, "PA3 = bottom-right (report bits 12..14)", "gp")
# ribbon wires to junction (route left then down to the rails)
for i, (name, col, used) in enumerate(ribbon[:4]):
    yy = my + 60 + i*18
    railx = {"VCC": jx-5, "GND": jx-30, "SDA": jx+35, "SCL": jx+60}[name]
    wire([(mx+2, yy), (railx + (0 if name in ("SDA","SCL") else 0), yy)], col)

# ---- ADS1115 (right middle) ----
ax, ay, aw, ah = 640, 320, 320, 120
rect(ax, ay, aw, ah, "#2d3e50", "#102033", 8, 'stroke-width="2"')
text(ax+aw/2, ay+22, "ADS1115 16-bit ADC (0x48: ADDR to GND)", "lbl", "middle", 'style="fill:#f4f6f8"')
ads = ["VDD", "GND", "SCL", "SDA", "ADDR", "ALRT", "A0", "A1", "A2", "A3"]
used = {"VDD": RED, "GND": BLK, "SCL": YEL, "SDA": GRN, "ADDR": BLK, "A0": BLU, "A1": ORG}
for i, name in enumerate(ads):
    xx = ax + 28 + i*30
    yy = ay + ah - 16
    el(f'<rect x="{xx-7}" y="{yy-7}" width="14" height="14" fill="{"#c8a94a" if name in used else "#dfe3e8"}" stroke="#6b5a1e"/><circle cx="{xx}" cy="{yy}" r="3" fill="#2b2b2b"/>')
    text(xx, yy-12, name, "pin", "middle", 'style="font-size:10px"')
text(ax+aw/2, ay+50, "A0 = VRx, A1 = VRy (0..3.3 V); ALRT, A2, A3 unused", "gp", "middle")
text(ax+aw/2, ay+64, "860 SPS single-shot, +/-4.096 V range in firmware", "gp", "middle")
# ADS bus wires: go down below the header then left to the rails
def adsx(name): return ax + 28 + ads.index(name)*30
drop = ay + ah + 10
for name, col, railx, dy in [("VDD", RED, jx-5, 10), ("GND", BLK, jx-30, 18), ("SCL", YEL, jx+60, 26), ("SDA", GRN, jx+35, 34)]:
    wire([(adsx(name), ay+ah-9), (adsx(name), ay+ah+dy), (railx, ay+ah+dy)], col)
wire([(adsx("ADDR"), ay+ah-9), (adsx("ADDR"), ay+ah+18)], BLK)   # ADDR joins the GND run
text(adsx("ADDR")+6, ay+ah+30, "ADDR to GND", "gpd")

# ---- thumbstick (bottom left) ----
sx, sy, sw, sh = 60, 620, 200, 150
rect(sx, sy, sw, sh, "#3b3b3b", "#111", 8, 'stroke-width="2"')
el(f'<circle cx="{sx+sw/2}" cy="{sy+60}" r="34" fill="#555" stroke="#222"/><circle cx="{sx+sw/2}" cy="{sy+60}" r="18" fill="#777" stroke="#222"/>')
text(sx+sw/2, sy+sh-38, "HW-504 / KY-023 thumbstick", "lbl", "middle", 'style="fill:#f4f6f8"')
stick = [("GND", BLK), ("+5V", RED), ("VRx", BLU), ("VRy", ORG), ("SW", PUR)]
for i, (name, col) in enumerate(stick):
    xx = sx + 30 + i*35; yy = sy + sh - 16
    el(f'<rect x="{xx-7}" y="{yy-7}" width="14" height="14" fill="#c8a94a" stroke="#6b5a1e"/><circle cx="{xx}" cy="{yy}" r="3" fill="#2b2b2b"/>')
    text(xx, yy-12, name, "pin", "middle", 'style="font-size:10px"')
text(sx+sw/2, sy+16, "\"+5V\" pin gets 3.3 V: pots sweep 0..3.3 V", "gp", "middle")
def stx(name): return sx + 30 + [n for n, _ in stick].index(name)*35
sb = sy + sh - 9
wire([(stx("GND"), sb), (stx("GND"), 975)], BLK)                                   # straight down to the ground bus
wire([(stx("+5V"), sb), (stx("+5V"), 812), (jx-5, 812), (jx-5, 520)], RED)          # up the 3V3 rail
wire([(stx("VRx"), sb), (stx("VRx"), 830), (adsx("A0"), 830), (adsx("A0"), ay+ah-9)], BLU)
wire([(stx("VRy"), sb), (stx("VRy"), 840), (adsx("A1"), 840), (adsx("A1"), ay+ah-9)], ORG)
pa = lambda i: hx0 + i*38
wire([(stx("SW"), sb), (stx("SW"), 852), (992, 852), (992, 288), (pa(0), 288), (pa(0), my+mh-7)], PUR)
text(300, 866, "SW to MCP PA0 (push-in = top side button)", "gpd")

# ---- three momentary buttons (bottom right) ----
bbx, bby = 700, 880
rect(bbx-20, bby-14, 280, 96, "#f7f7f7", "#bbb", 8)

labels = ["top", "bottom-left", "bottom-right"]
for i in range(3):
    cx = bbx + 20 + i*90
    el(f'<rect x="{cx-22}" y="{bby+14}" width="44" height="28" rx="4" fill="#ddd" stroke="#888"/><circle cx="{cx}" cy="{bby+28}" r="9" fill="#c0392b" stroke="#7b241c"/>')
    text(cx, bby+60, labels[i], "pind", "middle")
    # signal leg: out the top, right to the edge, up, then left onto PA1..PA3
    wire([(cx-12, bby+14), (cx-12, 870-i*4), (976+i*5, 870-i*4), (976+i*5, 296+i*6), (pa(i+1), 296+i*6), (pa(i+1), my+mh-7)], GRY, 2)
    # ground leg: down to the ground bus
    wire([(cx+12, bby+42), (cx+12, 975)], BLK, 2)
text(bbx+120, bby+76, "3 momentary buttons: one leg to PA1..PA3, the other to GND", "lbl", "middle", 'style="font-size:11px"')

# ---- legend ----
ly = 1012
for i, (name, col) in enumerate([("3V3", RED), ("GND", BLK), ("SDA", GRN), ("SCL", YEL), ("VRx", BLU), ("VRy", ORG), ("stick SW", PUR), ("buttons", GRY)]):
    xx = 40 + i*110
    wire([(xx, ly), (xx+30, ly)], col)
    text(xx+38, ly+4, name, "t")
text(40, ly+28, "Lesson from the bench: the stick's VRx must never share a row with SCL; a pot on the clock line silently corrupts every I2C read.", "s")
el('</svg>')
open('docs/wiring.svg', 'w').write("\n".join(out))
print("ok", len(out), "elements")
