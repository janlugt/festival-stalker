"""Generate the prototype wiring drawings for one Festival Stalker tracker.

Usage: python3 docs/wiring.py docs/

Writes:
  wiring-overview.svg       what connects to what (top view of the Feather)
  wiring-feather-bottom.svg where to solder the wires (Feather underside)

The Feather M0 RFM95 is drawn with USB on the left. Header geometry follows
the Feather specification: the 16-pin header on the bottom edge (Rst at the
USB end), the 12-pin header on the top edge, aligned with the far end, rows
0.8" apart, 0.1" pitch. The GPS FeatherWing is stacked on top of the Feather
and needs no wires of its own (it uses the RX/TX header pins).
"""
import os
import sys

P = 2.54
FL, FW = 50.8, 22.86  # Feather board size (mm)

RED, ORANGE, BLACK = "#e02020", "#ff8c1a", "#111111"
BLUE, YELLOW, GREEN = "#1e88ff", "#f2c200", "#2bd14f"
FEATHER, FEATHER_EDGE = "#1d1d1f", "#000000"
PAD, PAD_EDGE = "#e8c46a", "#8a6d1f"

# Header pin names, index 0 at the USB end
PINS16 = ["RST", "3V", "AREF", "GND", "A0", "A1", "A2", "A3", "A4", "A5",
          "SCK", "MO", "MI", "RX", "TX", "*"]
PINS12 = [None] * 4 + ["BAT", "EN", "USB", "13", "12", "11", "10", "9", "6",
                       "5", "SCL", "SDA"]

# Nets: name, colour, legend text
NETS = {
    "BAT": (RED, "BAT (LiPo, 3.7–4.2 V)"),
    "3V": (ORANGE, "3V"),
    "GND": (BLACK, "GND"),
    "SDA": (BLUE, "SDA"),
    "SCL": (YELLOW, "SCL"),
    "D6": (GREEN, "LED data (pin 6)"),
}


def attrs(kw):
    return " ".join(f'{k.replace("_", "-")}="{v}"' for k, v in kw.items())


class Canvas:
    """SVG builder that can flip a region left to right (for the bottom view)."""

    def __init__(self, mirror_axis=None):
        self.axis = mirror_axis  # x coordinate to mirror around, or None
        self.out = []

    @property
    def mirror(self):
        return self.axis is not None

    def X(self, x):
        return 2 * self.axis - x if self.mirror else x

    def raw(self, s):
        self.out.append(s)

    def rect(self, x, y, w, h, **kw):
        x = self.X(x + w) if self.mirror else x
        self.raw(f'<rect x="{x:.2f}" y="{y:.2f}" width="{w:.2f}" height="{h:.2f}" {attrs(kw)}/>')

    def circle(self, cx, cy, r, **kw):
        self.raw(f'<circle cx="{self.X(cx):.2f}" cy="{cy:.2f}" r="{r}" {attrs(kw)}/>')

    def line(self, x1, y1, x2, y2, **kw):
        self.raw(f'<line x1="{self.X(x1):.2f}" y1="{y1:.2f}" x2="{self.X(x2):.2f}" y2="{y2:.2f}" {attrs(kw)}/>')

    def polyline(self, pts, **kw):
        p = " ".join(f"{self.X(x):.2f},{y:.2f}" for x, y in pts)
        self.raw(f'<polyline points="{p}" fill="none" {attrs(kw)}/>')

    def text(self, x, y, t, size, anchor="start", rot=None, **kw):
        x = self.X(x)
        if self.mirror and rot is None:
            anchor = {"start": "end", "end": "start"}.get(anchor, anchor)
        tr = f' transform="rotate({rot} {x:.2f} {y:.2f})"' if rot is not None else ""
        self.raw(f'<text x="{x:.2f}" y="{y:.2f}" font-size="{size}" text-anchor="{anchor}"{tr} {attrs(kw)}>{t}</text>')


class Feather:
    def __init__(self, x, y):
        self.x, self.y = x, y

    def px(self, i):
        return self.x + 6.35 + i * P

    @property
    def top_y(self):
        return self.y + 1.27

    @property
    def bot_y(self):
        return self.y + FW - 1.27

    def pin(self, name):
        if name in PINS12:
            return self.px(PINS12.index(name)), self.top_y
        return self.px(PINS16.index(name)), self.bot_y

    @property
    def ant(self):
        return self.x + FL - 1.0, self.y + FW / 2


def title(cv, text, subtitle):
    cv.raw(f'<text x="4" y="7" font-size="3.4" font-weight="bold" fill="#222">{text}</text>')
    for i, line in enumerate(subtitle):
        cv.raw(f'<text x="4" y="{11.5 + i * 3}" font-size="2" fill="#555">{line}</text>')


def legend(cv, names, y):
    x = 6
    for n in names:
        color, label = NETS[n]
        cv.raw(f'<line x1="{x}" y1="{y}" x2="{x + 5}" y2="{y}" stroke="{color}" stroke-width="0.9"/>')
        cv.raw(f'<text x="{x + 6}" y="{y + 0.65}" font-size="1.8" fill="#222">{label}</text>')
        x += 6 + len(label) * 0.95 + 4


def notes(cv, lines, y):
    for i, n in enumerate(lines):
        cv.raw(f'<text x="6" y="{y + i * 3}" font-size="1.8" fill="#333">{n}</text>')


def wire(cv, pts, color, dashed=False, ends=True):
    extra = dict(stroke_dasharray="1.2,0.9") if dashed else {}
    cv.polyline(pts, stroke="#ffffff", stroke_width=1.4, stroke_linejoin="round", stroke_opacity=0.9)
    cv.polyline(pts, stroke=color, stroke_width=0.7, stroke_linejoin="round", stroke_linecap="round", **extra)
    if ends:
        for x, y in (pts[0], pts[-1]):
            cv.circle(x, y, 0.55, fill=color, stroke="#fff", stroke_width=0.15)


def draw_feather(cv, f, underside=False):
    x, y = f.x, f.y
    cv.rect(x, y, FL, FW, rx=1.4, fill=FEATHER, stroke=FEATHER_EDGE, stroke_width=0.3)
    for mx, my in [(x + 1.6, y + 1.6), (x + FL - 1.6, y + 1.6), (x + 1.6, y + FW - 1.6), (x + FL - 1.6, y + FW - 1.6)]:
        cv.circle(mx, my, 0.9, fill="#fff", stroke="#666", stroke_width=0.2)
    cy = y + FW / 2
    dash = dict(fill="none", stroke="#bbbbbb", stroke_width=0.3, stroke_dasharray="1,0.8")
    if not underside:
        cv.rect(x - 1.0, cy - 4, 6, 8, rx=0.6, fill="#b7bcc2", stroke="#6d737a", stroke_width=0.25)  # micro-USB
        cv.rect(x + 1.2, y + 2.2, 8.5, 6.0, rx=0.4, fill="#f2efe6", stroke="#8a8578", stroke_width=0.25)  # JST
        cv.text(x + 5.45, y + 5.9, "JST", 1.3, "middle", fill="#555", font_weight="bold")
        cv.rect(x + 18, cy - 3.5, 7, 7, fill="#2b2b2b", stroke="#444", stroke_width=0.2)
        cv.text(x + 21.5, cy + 0.5, "SAMD21", 1.15, "middle", fill="#bbb")
        cv.rect(x + FL - 18.5, y + 3.4, 16, 16, rx=0.3, fill="#c9ccd1", stroke="#80858c", stroke_width=0.25)
        cv.text(x + FL - 10.5, cy + 0.6, "RFM95", 1.9, "middle", fill="#333", font_weight="bold")
        cv.text(x + 24, cy + 5.0, "Feather M0 LoRa", 1.6, "middle", fill="#fff", font_weight="bold")
    else:
        cv.rect(x - 1.0, cy - 4, 6, 8, rx=0.6, **dash)
        cv.rect(x + FL - 18.5, y + 3.4, 16, 16, rx=0.3, **dash)
        cv.text(x + FL - 10.5, cy + 0.6, "RFM95 (on top)", 1.4, "middle", fill="#ccc")
        cv.text(x + 18, cy + 0.6, "Feather M0 LoRa, underside", 1.6, "middle", fill="#fff", font_weight="bold")
    # ANT pad
    ax, ay = f.ant
    cv.rect(ax - 0.9, ay - 1.2, 1.8, 2.4, rx=0.3, fill=PAD, stroke=PAD_EDGE, stroke_width=0.2)
    cv.text(ax - 1.6, ay + 0.5, "ANT", 1.2, "end", fill="#fff", font_weight="bold")
    # Header holes
    for i in range(16):
        cv.circle(f.px(i), f.bot_y, 0.8, fill=PAD if not underside else "#c7c7c7",
                  stroke=PAD_EDGE if not underside else "#7d7d7d", stroke_width=0.2)
    for i in range(4, 16):
        cv.circle(f.px(i), f.top_y, 0.8, fill=PAD if not underside else "#c7c7c7",
                  stroke=PAD_EDGE if not underside else "#7d7d7d", stroke_width=0.2)


def pin_label(cv, f, name, label=None):
    x, y = f.pin(name)
    t = label or name
    halo = dict(stroke=FEATHER, stroke_width=0.45, paint_order="stroke")
    if y == f.top_y:
        cv.text(x + 0.45, y + 1.4, t, 1.2, rot=90, fill="#fff", font_weight="bold", **halo)
    else:
        cv.text(x + 0.45, y - 1.4, t, 1.2, rot=-90, fill="#fff", font_weight="bold", **halo)


def resistor(cv, x, y0, y1, label):
    """Vertical resistor between y0 and y1 at x."""
    ym = (y0 + y1) / 2
    cv.rect(x - 0.9, ym - 2.0, 1.8, 4.0, rx=0.7, fill="#d9c3a0", stroke="#7a6440", stroke_width=0.2)
    for i, c in enumerate(["#ffeb3b", "#7a3f00", "#7a3f00"]):  # 470 Ω: yellow violet brown
        c = ["#ffd400", "#8e44ad", "#7a3f00"][i]
        cv.rect(x - 0.9, ym - 1.3 + i * 0.9, 1.8, 0.45, fill=c)
    cv.text(x + 1.5, ym + 0.6, label, 1.5, fill="#222", font_weight="bold")


def ring(cv, cx, cy):
    ro, ri = 44.5 / 2, 31.7 / 2
    cv.circle(cx, cy, ro, fill="#1d1d1f", stroke="#000", stroke_width=0.3)
    cv.circle(cx, cy, ri, fill="#ffffff", stroke="#000", stroke_width=0.3)
    import math
    rm = (ro + ri) / 2
    for k in range(16):
        a = math.radians(-90 + k * 22.5)
        x, y = cx + rm * math.cos(a), cy + rm * math.sin(a)
        cv.raw(f'<rect x="{x - 2.5:.2f}" y="{y - 2.5:.2f}" width="5" height="5" rx="0.4" fill="#f4f4f4" '
               f'stroke="#888" stroke-width="0.2" transform="rotate({k * 22.5} {x:.2f} {y:.2f})"/>')
        cv.circle(x, y, 1.3, fill="#ffffff", stroke="#cfcfcf", stroke_width=0.2)
    cv.text(cx, cy - 3.0, "NeoPixel Ring 16", 2.0, "middle", fill="#222", font_weight="bold")
    cv.text(cx, cy + 2.2, "pads on the back:", 1.5, "middle", fill="#555")
    cv.text(cx, cy + 4.4, "check the silkscreen", 1.5, "middle", fill="#555")


def ring_pads(cx, cy):
    import math
    rm = (44.5 / 2 + 31.7 / 2) / 2
    out = {}
    for name, deg in (("GND", 112.5), ("PWR", 90 + 0), ("DIN", 67.5)):
        a = math.radians(deg)
        out[name] = (cx + rm * math.cos(a), cy + rm * math.sin(a))
    return out


def lsm303(cv, cx, cy):
    cv.circle(cx, cy, 7, fill="#1d1d1f", stroke="#000", stroke_width=0.3)
    cv.rect(cx - 1.5, cy - 1.5, 3, 3, fill="#333", stroke="#555", stroke_width=0.2)
    pads = {"SCL": (cx - 3.0, cy - 4.5), "SDA": (cx + 3.0, cy - 4.5),
            "3V": (cx - 5.0, cy + 1.0), "GND": (cx + 0.0, cy + 5.2)}
    for n, (x, y) in pads.items():
        cv.circle(x, y, 1.1, fill=PAD, stroke=PAD_EDGE, stroke_width=0.2)
    cv.text(cx + 8.5, cy + 0.2, "FLORA LSM303", 1.9, fill="#222", font_weight="bold")
    cv.text(cx + 8.5, cy + 2.7, "mount flat, chip side up", 1.5, fill="#555")
    cv.text(cx + 8.5, cy + 4.9, "pad positions: follow the silkscreen", 1.5, fill="#555")
    return pads


# ── Overview ──────────────────────────────────────────────────────────────
def overview():
    cv = Canvas()
    title(cv, "Festival Stalker prototype: wiring for one tracker",
          ["Top view. The GPS FeatherWing stacks on top of the Feather (not drawn) and needs no wires.",
           "Wires are soldered to the header pins on the Feather's underside; see the underside view."])
    f = Feather(37, 80)
    draw_feather(cv, f)

    rcx, rcy = 62, 41
    ring(cv, rcx, rcy)
    rp = ring_pads(rcx, rcy)
    lp = lsm303(cv, 116, 102)

    bat, d6 = f.pin("BAT"), f.pin("6")
    scl, sda = f.pin("SCL"), f.pin("SDA")
    v3, gnd = f.pin("3V"), f.pin("GND")

    # Ring: BAT → PWR, pin 6 → 470 Ω → DIN, GND around the left side
    wire(cv, [bat, (bat[0], 72), (rp["PWR"][0], 72), rp["PWR"]], RED)
    wire(cv, [d6, (d6[0], 70), (rp["DIN"][0], 70), rp["DIN"]], GREEN)
    resistor(cv, rp["DIN"][0], 63.5, 69.5, "470 Ω")
    wire(cv, [gnd, (gnd[0], 109), (4, 109), (4, 68), (rp["GND"][0], 68), rp["GND"]], BLACK)
    # 470 µF across PWR/GND, soldered on the back of the ring
    gx, gy = rp["GND"]
    px_, py_ = rp["PWR"]
    mx, my = (gx + px_) / 2, max(gy, py_) + 3.6
    cv.polyline([(gx, gy), (mx - 1.6, my)], stroke="#999", stroke_width=0.35)
    cv.polyline([(px_, py_), (mx + 1.6, my)], stroke="#999", stroke_width=0.35)
    cv.rect(mx - 2.6, my - 1.5, 5.2, 3.0, rx=0.8, fill="#2f4fa8", stroke="#1b2f66", stroke_width=0.25)
    cv.rect(mx - 2.6, my - 1.5, 1.0, 3.0, fill="#cfd8ff")
    cv.text(mx + 0.4, my + 0.55, "470µF", 1.15, "middle", fill="#fff", font_weight="bold")
    cv.text(mx - 2.0, my - 2.0, "–", 1.6, "middle", fill="#222", font_weight="bold")
    cv.text(mx + 3.4, my - 1.6, "+", 1.6, "middle", fill="#222", font_weight="bold")
    for n, (x, y) in rp.items():
        cv.circle(x, y, 1.0, fill=PAD, stroke=PAD_EDGE, stroke_width=0.2)
    for n, (x, y) in rp.items():
        tx, ty = rcx + (x - rcx) * 0.62, rcy + (y - rcy) * 0.62
        cv.line(x, y, tx, ty + 0.4, stroke="#888", stroke_width=0.15)
        cv.text(tx, ty - 0.2, n, 1.5, "middle", fill="#222", font_weight="bold",
                stroke="#fff", stroke_width=0.5, paint_order="stroke")

    # LSM303: SCL/SDA over the top right, 3V under the board (dashed), GND below
    wire(cv, [scl, (scl[0], 77), (lp["SCL"][0], 77), lp["SCL"]], YELLOW)
    wire(cv, [sda, (sda[0], 75), (lp["SDA"][0], 75), lp["SDA"]], BLUE)
    wire(cv, [v3, (v3[0], 99.5)], ORANGE, ends=False)
    wire(cv, [(v3[0], 99.5), (f.x + FL, 99.5)], ORANGE, dashed=True, ends=False)
    wire(cv, [(f.x + FL, 99.5), (lp["3V"][0] - 2, 99.5), (lp["3V"][0] - 2, lp["3V"][1]), lp["3V"]], ORANGE, ends=False)
    for x, y in (v3, lp["3V"]):
        cv.circle(x, y, 0.55, fill=ORANGE, stroke="#fff", stroke_width=0.15)
    wire(cv, [gnd, (gnd[0], 106.5), (lp["GND"][0], 106.5), lp["GND"]], BLACK)
    for n, (x, y) in lp.items():
        dx, anchor = {"SCL": (-1.8, "end"), "SDA": (1.8, "start"), "3V": (-1.8, "end"), "GND": (1.8, "start")}[n]
        dy = {"SCL": -1.0, "SDA": -1.0, "3V": -1.4, "GND": 2.2}[n]
        cv.text(x + dx, y + dy, n, 1.4, anchor, fill="#222", font_weight="bold")
    cv.text(f.x + FL + 1.5, 98.4, "(3V runs under the board)", 1.2, fill="#c25e00")

    # Battery, plugged into the JST connector
    cv.rect(9, 78, 22, 22, rx=1.2, fill="#c0c4c9", stroke="#7d828a", stroke_width=0.3)
    cv.rect(9, 78, 22, 4, rx=1.2, fill="#a7abb1")
    cv.text(20, 88.5, "LiPo 3.7 V", 1.8, "middle", fill="#222", font_weight="bold")
    cv.text(20, 91.3, "1200 mAh", 1.6, "middle", fill="#333")
    cv.text(20, 95.5, "(drawn small)", 1.3, "middle", fill="#555")
    cv.polyline([(31, 81), (34, 81), (34, 84), (f.x + 1.2, 84)], stroke=RED, stroke_width=0.5)
    cv.polyline([(31, 82.2), (33.2, 82.2), (33.2, 85.4), (f.x + 1.2, 85.4)], stroke=BLACK, stroke_width=0.5)
    cv.text(20, 76.5, "JST-PH plug", 1.4, "middle", fill="#555")

    # Antenna
    ax, ay = f.ant
    cv.polyline([(ax, ay), (106, ay)], stroke="#9a7a2a", stroke_width=0.5)
    cv.text(90, ay - 1.2, "82 mm wire antenna", 1.4, fill="#222")
    cv.text(90, ay + 2.4, "(868 MHz, drawn short)", 1.3, fill="#555")

    for n in ("BAT", "6", "SCL", "SDA", "3V", "GND"):
        pin_label(cv, f, n)

    ly = 117
    legend(cv, ["BAT", "D6", "GND", "3V", "SDA", "SCL"], ly)
    notes(cv, [
        "• The ring runs from BAT, not USB: at 3.7–4.2 V the Feather's 3.3 V data signal is read reliably.",
        "• Put the 470 Ω resistor in the data wire at the ring end, and the 470 µF capacitor across the ring's PWR/GND pads (+ to PWR).",
        "• Feather GND gets two wires: one to the ring, one to the LSM303.",
        "• Keep the LSM303 flat and a few cm away from the battery, the antenna and the ring's power wires.",
    ], ly + 5)
    return cv


# ── Underside view ────────────────────────────────────────────────────────
WIRE_LABELS = [
    # pin, net colour, label (top-row wires go up, bottom-row wires go down)
    ("BAT", RED, "BAT → ring PWR (and + of the 470 µF)"),
    ("6", GREEN, "6 → 470 Ω → ring DIN"),
    ("SCL", YELLOW, "SCL → LSM303 SCL"),
    ("SDA", BLUE, "SDA → LSM303 SDA"),
    ("3V", ORANGE, "3V → LSM303 3V"),
    ("GND", BLACK, "GND → ring GND and LSM303 GND (2 wires)"),
]


def underside():
    # Mirror around the Feather's centre line so the board stays in place.
    f = Feather(47, 52)
    cv = Canvas(mirror_axis=f.x + FL / 2)
    title(cv, "Festival Stalker prototype: Feather underside (solder side)",
          ["Seen from below, flipped left to right: USB is now on the right.",
           "Solder each wire to the stub of the header pin that sticks out below the Feather."])
    draw_feather(cv, f, underside=True)

    top_labels = [n for n in ("BAT", "6", "SCL", "SDA")]
    bot_labels = [n for n in ("3V", "GND")]
    info = {p: (c, t) for p, c, t in WIRE_LABELS}

    # Top-row wires fan out upward to stacked labels
    for k, n in enumerate(top_labels):
        x, y = f.pin(n)
        color, text = info[n]
        ly = 44 - k * 5
        lx = f.x - 6
        wire(cv, [(x, y), (x, ly), (lx, ly)], color, ends=False)
        cv.circle(x, y, 0.75, fill=color, stroke="#fff", stroke_width=0.2)
        cv.text(lx - 1.0, ly + 0.6, text, 1.8, "end", fill="#222")
        pin_label(cv, f, n)
    for k, n in enumerate(bot_labels):
        x, y = f.pin(n)
        color, text = info[n]
        ly = 84 + k * 5
        lx = f.x - 6
        wire(cv, [(x, y), (x, ly), (lx, ly)], color, ends=False)
        cv.circle(x, y, 0.75, fill=color, stroke="#fff", stroke_width=0.2)
        cv.text(lx - 1.0, ly + 0.6, text, 1.8, "end", fill="#222")
        pin_label(cv, f, n)
    for n in ("RX", "TX"):
        pin_label(cv, f, n)

    # Side view of the stack
    sx, sy = 6, 102
    cv.raw(f'<text x="{sx}" y="{sy - 4}" font-size="2" font-weight="bold" fill="#222">Stack, side view</text>')
    cv.raw(f'<rect x="{sx + 10}" y="{sy}" width="50.8" height="1.6" fill="#1d1d1f"/>')
    cv.raw(f'<text x="{sx + 63}" y="{sy + 1.3}" font-size="1.6" fill="#222">GPS FeatherWing (short male headers, 3002)</text>')
    for i in range(16):
        x = sx + 10 + 6.35 + i * P
        cv.raw(f'<rect x="{x - 0.3:.2f}" y="{sy + 1.6}" width="0.6" height="5" fill="#d4af37"/>')
    cv.raw(f'<rect x="{sx + 10 + 5}" y="{sy + 3.6}" width="41" height="3.4" fill="#333"/>')
    cv.raw(f'<text x="{sx + 63}" y="{sy + 5.8}" font-size="1.6" fill="#222">short female headers (2940), soldered to the Feather</text>')
    cv.raw(f'<rect x="{sx + 10}" y="{sy + 7}" width="50.8" height="1.6" fill="#1d1d1f"/>')
    cv.raw(f'<text x="{sx + 63}" y="{sy + 8.4}" font-size="1.6" fill="#222">Feather M0 LoRa</text>')
    for i in range(16):
        x = sx + 10 + 6.35 + i * P
        cv.raw(f'<rect x="{x - 0.3:.2f}" y="{sy + 8.6}" width="0.6" height="2.4" fill="#d4af37"/>')
    for i, (c, xo) in enumerate([(ORANGE, 1), (BLACK, 3)]):
        x = sx + 10 + 6.35 + xo * P
        cv.raw(f'<polyline points="{x:.2f},{sy + 10.5} {x:.2f},{sy + 12.5} {x - 6 - i * 2:.2f},{sy + 14}" '
               f'fill="none" stroke="{c}" stroke-width="0.6"/>')
    cv.raw(f'<text x="{sx + 63}" y="{sy + 11.6}" font-size="1.6" fill="#222">wires soldered to the pin stubs below</text>')

    notes(cv, [
        "• RX/TX carry the GPS serial link through the headers: no wires there.",
        "• Dry-fit the stack first. If the parts under the GPS wing touch the RFM95 or the JST, use standard-height headers.",
        "• Insulate the joints (heat shrink): the pins are only 2.54 mm apart.",
    ], 123)
    return cv


def write(cv, path, h):
    with open(path, "w") as fh:
        fh.write(f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 160 {h}" width="1600" height="{h * 10}" '
                 f'font-family="Helvetica, Arial, sans-serif">\n<rect width="160" height="{h}" fill="#ffffff"/>\n')
        fh.write("\n".join(cv.out))
        fh.write("\n</svg>\n")


if __name__ == "__main__":
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.dirname(os.path.abspath(__file__))
    write(overview(), os.path.join(out, "wiring-overview.svg"), 136)
    write(underside(), os.path.join(out, "wiring-feather-bottom.svg"), 134)
