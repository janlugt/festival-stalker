"""Build the Festival Stalker KiCad project from design.py.

Adapted from dc-sensor's pcb/integrated/build.py. Run with KiCad's bundled
Python (it provides the pcbnew module):

    KPY=/Applications/KiCad/KiCad.app/Contents/Frameworks/Python.framework/Versions/Current/bin/python3
    $KPY pcb/build.py all        # sch + pcb + route + check + export + render

Steps (each can be run on its own):
    sch     write festival-stalker.kicad_sch (symbols from KiCad's libraries, net labels on every pin)
    pcb     place footprints, draw the outline, add planes and keep-outs → festival-stalker.kicad_pcb (unrouted)
    route   export Specctra DSN, run Freerouting, import the routes, add and fill GND pours
    finish  rerun Freerouting on the routed board to complete any remaining connections
    import  import the last Freerouting session again (no rerouting)
    pours   re-add and fill the outer GND pours (run automatically after routing)
    check   KiCad ERC + DRC (with schematic parity); fails on any error
    export  Gerbers, drill files, JLCPCB BOM and pick-and-place → pcb/jlcpcb/
    render  3D renders → pcb/render-*.png
    fixvias apply the footprint fixes to the routed board and move vias out of SMD pads in place
            (follow with pours, check, export); avoids a full reroute

In design.py, pins can be given by number or by name; a name covers every
pin with that name (e.g. all IOVDD pins of the RP2350).
"""
import csv
import json
import math
import os
import re
import subprocess
import sys
import uuid
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import design as D  # noqa: E402

NAME = "festival-stalker"
KICAD = "/Applications/KiCad/KiCad.app/Contents"
KICAD_CLI = KICAD + "/MacOS/kicad-cli"
SYMBOLS = KICAD + "/SharedSupport/symbols/"
FOOTPRINTS = KICAD + "/SharedSupport/footprints/"
LOCAL_LIB = "festival-stalker"
JAVA = "/opt/homebrew/opt/openjdk/bin/java"
FREEROUTING = os.path.expanduser("~/.local/share/freerouting/freerouting-2.6.0.jar")
SCH = os.path.join(HERE, NAME + ".kicad_sch")
PCB = os.path.join(HERE, NAME + ".kicad_pcb")
OUT = os.path.join(HERE, "jlcpcb")
ORIGIN = (100.0, 100.0)  # KiCad page position of the board centre

# Stable UUIDs, so rebuilding doesn't churn the files.
NS = uuid.UUID("3b1d5c2e-7f4a-4e0b-9c6d-2a8f1e5b7c90")


def uid(*parts):
    return str(uuid.uuid5(NS, "/".join(parts)))


ROOT_UUID = uid("root")


# ── S-expression helpers (tokens keep their original quoting) ───────────────
def tokenize(s):
    return re.findall(r'\(|\)|"(?:[^"\\]|\\.)*"|[^\s()]+', s)


def parse(tokens, i=0):
    out = []
    while i < len(tokens):
        t = tokens[i]
        if t == "(":
            sub, i = parse(tokens, i + 1)
            out.append(sub)
        elif t == ")":
            return out, i + 1
        else:
            out.append(t)
            i += 1
    return out, i


def dump(node, indent=0):
    if not isinstance(node, list):
        return node
    simple = all(not isinstance(n, list) for n in node)
    if simple:
        return "(" + " ".join(node) + ")"
    pad = "\t" * (indent + 1)
    head = [n for n in node[:2] if not isinstance(n, list)]
    rest = node[len(head):]
    return "(" + " ".join(head) + "\n" + "\n".join(pad + dump(n, indent + 1) for n in rest) + "\n" + "\t" * indent + ")"


def q(s):
    return '"' + str(s).replace("\\", "\\\\").replace('"', '\\"') + '"'


def unq(s):
    return s[1:-1] if s.startswith('"') else s


_libs = {}


def lib_symbols(lib):
    if lib not in _libs:
        path = os.path.join(HERE, "lib", LOCAL_LIB + ".kicad_sym") if lib == LOCAL_LIB else SYMBOLS + lib + ".kicad_sym"
        tree, _ = parse(tokenize(open(path).read()))
        _libs[lib] = {unq(n[1]): n for n in tree[0] if isinstance(n, list) and n and n[0] == "symbol"}
    return _libs[lib]


def flat_symbol(lib_id):
    """The library symbol as it must be embedded in a schematic (derived symbols flattened)."""
    lib, name = lib_id.split(":")
    syms = lib_symbols(lib)
    node = [list(x) if isinstance(x, list) else x for x in syms[name]]
    ext = [n for n in node if isinstance(n, list) and n[0] == "extends"]
    if ext:
        parent = flat_symbol(lib + ":" + unq(ext[0][1]))
        pname = unq(parent[1]).split(":")[1]
        props = {unq(n[1]): n for n in node if isinstance(n, list) and n[0] == "property"}
        out = [node[0], q(lib_id)]
        for n in parent[2:]:
            if isinstance(n, list) and n[0] == "property" and unq(n[1]) in props:
                out.append(props.pop(unq(n[1])))
            elif isinstance(n, list) and n[0] == "symbol":
                out.append(["symbol", q(unq(n[1]).replace(pname, name, 1))] + n[2:])
            else:
                out.append(n)
        out[2:2] = list(props.values())
        return out
    node[1] = q(lib_id)
    return node


def symbol_pins(sym):
    """[(number, (x, y), angle)] for every pin of a (flattened) symbol."""
    return [(num, xy, ang) for num, _, xy, ang in symbol_pins_named(sym)]


def symbol_pins_named(sym):
    """[(number, name, (x, y), angle)] for every pin of a (flattened) symbol."""
    pins = []

    def walk(n):
        for m in n:
            if isinstance(m, list) and m:
                if m[0] == "pin":
                    at = next(x for x in m if isinstance(x, list) and x[0] == "at")
                    num = unq(next(x for x in m if isinstance(x, list) and x[0] == "number")[1])
                    name = unq(next(x for x in m if isinstance(x, list) and x[0] == "name")[1])
                    pins.append((num, name, (float(at[1]), float(at[2])), float(at[3])))
                else:
                    walk(m)
    walk(sym)
    return pins


def resolve_pins(p, sym):
    """design.py pin map → {pin number: net}. Keys are pin numbers or pin names."""
    named = symbol_pins_named(sym)
    numbers = {n for n, _, _, _ in named}
    out = {}
    for key, net in p["pins"].items():
        if key in numbers:
            nums = [key]
        else:
            nums = [n for n, name, _, _ in named if name == key]
            if not nums:
                raise SystemExit(f"{p['ref']}: no pin numbered or named {key!r}")
        for n in nums:
            if n in out and out[n] != net:
                raise SystemExit(f"{p['ref']} pin {n} assigned twice ({out[n]}, {net})")
            out[n] = net
    missing = sorted(numbers - set(out), key=lambda n: (len(n), n))
    if missing:
        names = {n: name for n, name, _, _ in named}
        raise SystemExit(f"{p['ref']}: pins without an entry in design.py (use None for unconnected): "
                         + ", ".join(f"{n} {names[n]}" for n in missing))
    return out


# ── Schematic ────────────────────────────────────────────────────────────────
def font(size=1.27):
    return f"(effects (font (size {size} {size})))"


def build_schematic():
    lib_ids = sorted({p["lib_id"] for p in D.parts} | {"power:PWR_FLAG"})
    flats = {l: flat_symbol(l) for l in lib_ids}
    body, labels, ncs = [], [], []

    # Lay the symbols out in rows on an A1 sheet.
    x, y, row_h = 25.4, 30.48, 0.0
    placements = []
    items = list(D.parts) + [dict(ref=f"#FLG{i + 1}", lib_id="power:PWR_FLAG", value="PWR_FLAG", footprint="",
                                  pins={"1": n}, lcsc="", dnp=False, power_flag=True) for i, n in enumerate(D.POWER_NETS)]
    for p in items:
        pins = symbol_pins(flats[p["lib_id"]])
        xs = [pt[1][0] for pt in pins] or [0]
        ys = [pt[1][1] for pt in pins] or [0]
        w = max(xs) - min(xs) + 45.72
        h = max(ys) - min(ys) + 15.24
        if x + w > 800:
            x, y, row_h = 25.4, y + row_h, 0.0
        sx = round((x - min(xs) + 22.86) / 2.54) * 2.54
        sy = round((y + max(ys) + 7.62) / 2.54) * 2.54
        placements.append((p, sx, sy, pins))
        x += w
        row_h = max(row_h, h)

    for p, sx, sy, pins in placements:
        p["resolved"] = resolve_pins(p, flats[p["lib_id"]])
        u = uid("sym", p["ref"])
        hidden = "(hide yes)"
        props = [
            f'(property "Reference" {q(p["ref"])} (at {sx} {sy - 2.54} 0) {font()})',
            f'(property "Value" {q(p["value"])} (at {sx} {sy + 2.54} 0) {font()})',
            f'(property "Footprint" {q(p["footprint"])} (at {sx} {sy} 0) (effects (font (size 1.27 1.27)) {hidden}))',
            f'(property "Datasheet" "" (at {sx} {sy} 0) (effects (font (size 1.27 1.27)) {hidden}))',
            f'(property "LCSC" {q(p.get("lcsc") or "")} (at {sx} {sy} 0) (effects (font (size 1.27 1.27)) {hidden}))',
        ]
        flags = "(in_bom no) (on_board no)" if p.get("power_flag") else \
            f"(in_bom {'no' if p['dnp'] and not p.get('lcsc') else 'yes'}) (on_board yes)"
        dnp = "yes" if p["dnp"] else "no"
        pin_entries = " ".join(f'(pin {q(n)} (uuid {q(uid("pin", p["ref"], n))}))' for n, _, _ in pins)
        body.append(f'(symbol (lib_id {q(p["lib_id"])}) (at {sx} {sy} 0) (unit 1) (exclude_from_sim no) {flags} '
                    f'(dnp {dnp}) (uuid {q(u)}) {" ".join(props)} {pin_entries} '
                    f'(instances (project {q(NAME)} (path {q("/" + ROOT_UUID)} (reference {q(p["ref"])}) (unit 1)))))')
        for num, (px, py), ang in pins:
            ex, ey = round(sx + px, 4), round(sy - py, 4)
            net = p["resolved"][num]
            if net is None:
                ncs.append(f'(no_connect (at {ex} {ey}) (uuid {q(uid("nc", p["ref"], num))}))')
                continue
            la = {0: 180, 180: 0, 90: 270, 270: 90}[int(ang) % 360]
            just = "left" if la in (0, 90) else "right"
            labels.append(f'(global_label {q(net)} (shape passive) (at {ex} {ey} {la}) (fields_autoplaced yes) '
                          f'(effects (font (size 1.27 1.27)) (justify {just})) (uuid {q(uid("lbl", p["ref"], num))}) '
                          f'(property "Intersheetrefs" "${{INTERSHEET_REFS}}" (at {ex} {ey} 0) '
                          f'(effects (font (size 1.27 1.27)) (hide yes))))')

    lib_text = "\n".join("\t\t" + dump(flats[l], 2) for l in lib_ids)
    text = (f'(kicad_sch\n\t(version 20250114)\n\t(generator "festival-stalker-build")\n\t(generator_version "10.0")\n'
            f'\t(uuid {q(ROOT_UUID)})\n\t(paper "A1")\n'
            f'\t(title_block (title "Festival Stalker") (comment 1 "Generated by pcb/build.py from pcb/design.py"))\n'
            f'\t(lib_symbols\n{lib_text}\n\t)\n'
            + "".join(f"\t{b}\n" for b in body + labels + ncs)
            + '\t(sheet_instances (path "/" (page "1")))\n\t(embedded_fonts no)\n)\n')
    with open(SCH, "w") as f:
        f.write(text)
    print(f"wrote {os.path.relpath(SCH)}: {len(D.parts)} parts, {len(labels)} pin labels, {len(ncs)} no-connects")


RULES = {  # mm; well inside JLCPCB's standard 4-layer capabilities
    "min_track_width": 0.09, "min_clearance": 0.127, "min_via_diameter": 0.45, "min_via_annular_width": 0.1,
    "min_through_hole_diameter": 0.2, "min_hole_clearance": 0.2, "min_hole_to_hole": 0.25,
    "min_copper_edge_clearance": 0.3, "min_text_height": 0.8, "min_text_thickness": 0.12, "min_silk_clearance": 0.0,
}
RF_WIDTH = 0.35  # ~50 ohm microstrip over In1 on JLCPCB's JLC04161H-7628 stackup (check with their calculator)
# name, track, clearance, via, drill, nets. Supply tracks are 0.25 mm so they can leave the
# RP2350's 0.4 mm-pitch pads; 0.4 mm only for the battery, USB and LED rails.
NETCLASSES = [
    ("Default", 0.15, 0.13, 0.6, 0.3, []),
    ("Power", 0.4, 0.15, 0.6, 0.3, ["VBUS", "VBAT", "LED_VDD"]),
    ("Supply", 0.25, 0.13, 0.6, 0.3, ["GND", "+3V3", "+1V1", "GPS_VCC", "VREG_LX", "VREG_AVDD", "VBCKP"]),
    ("RF", RF_WIDTH, 0.3, 0.6, 0.3, ["GPS_RF"]),
]


def write_project():
    """festival-stalker.kicad_pro (from a KiCad template) with our design rules and net classes."""
    template = KICAD + "/SharedSupport/template/API_Series-500/API_Series-500.kicad_pro"
    d = json.load(open(template))
    d["meta"]["filename"] = NAME + ".kicad_pro"
    d["board"]["design_settings"]["rules"].update(RULES)
    base = d["net_settings"]["classes"][0]
    classes = []
    for i, (name, track, clear, via, drill, _) in enumerate(NETCLASSES):
        c = dict(base)
        c.update(name=name, track_width=track, clearance=clear, via_diameter=via, via_drill=drill,
                 priority=2147483647 if name == "Default" else i)
        classes.append(c)
    d["net_settings"]["classes"] = classes
    d["net_settings"]["netclass_patterns"] = [{"netclass": name, "pattern": n}
                                              for name, *_, nets in NETCLASSES for n in nets]
    d["net_settings"]["netclass_assignments"] = None
    d["sheets"] = [[ROOT_UUID, "Root"]]
    d["boards"] = []
    # We strip silkscreen marks from library passives on purpose (see build_pcb).
    d["board"]["design_settings"]["rule_severities"]["lib_footprint_mismatch"] = "ignore"
    with open(os.path.join(HERE, NAME + ".kicad_pro"), "w") as f:
        json.dump(d, f, indent=2)
    with open(os.path.join(HERE, NAME + ".kicad_dru"), "w") as f:
        f.write('(version 1)\n(rule "small pads may have one thermal spoke"\n'
                '\t(constraint min_resolved_spokes 1))\n')
    # Project library tables list every library used, so the project works without
    # KiCad's global tables (KiCad's own libraries via its standard path variables).
    sym_libs = sorted({p["lib_id"].split(":")[0] for p in D.parts} | {"power"})
    fp_libs = sorted({p["footprint"].split(":")[0] for p in D.parts})

    def entry(name, uri):
        return f'\t(lib (name "{name}") (type "KiCad") (uri "{uri}") (options "") (descr ""))\n'
    with open(os.path.join(HERE, "sym-lib-table"), "w") as f:
        f.write("(sym_lib_table\n\t(version 7)\n" + "".join(
            entry(l, f"${{KIPRJMOD}}/lib/{l}.kicad_sym" if l == LOCAL_LIB else f"${{KICAD10_SYMBOL_DIR}}/{l}.kicad_sym")
            for l in sym_libs) + ")\n")
    with open(os.path.join(HERE, "fp-lib-table"), "w") as f:
        f.write("(fp_lib_table\n\t(version 7)\n" + "".join(
            entry(l, f"${{KIPRJMOD}}/lib/{l}.pretty" if l == LOCAL_LIB else f"${{KICAD10_FOOTPRINT_DIR}}/{l}.pretty")
            for l in fp_libs) + ")\n")



# ── Board ────────────────────────────────────────────────────────────────────
def pcbnew_mod():
    import pcbnew
    return pcbnew


def P(x, y):
    pcbnew = pcbnew_mod()
    return pcbnew.VECTOR2I(pcbnew.FromMM(ORIGIN[0] + x), pcbnew.FromMM(ORIGIN[1] - y))


def outline_shapes(board):
    """Round board outline."""
    pcbnew = pcbnew_mod()
    sh = pcbnew.PCB_SHAPE(board, pcbnew.SHAPE_T_CIRCLE)
    sh.SetLayer(pcbnew.Edge_Cuts)
    sh.SetWidth(pcbnew.FromMM(0.1))
    sh.SetCenter(P(0, 0))
    sh.SetEnd(P(D.BOARD_R, 0))
    board.Add(sh)


def circle(r, n=96, cx=0.0, cy=0.0):
    return [(cx + r * math.cos(2 * math.pi * i / n), cy + r * math.sin(2 * math.pi * i / n)) for i in range(n)]


def annulus(r_in, r_out, n=96, gap_deg=0.0):
    """Keyhole polygon: outer circle, then the inner circle backwards, joined at 12 o'clock."""
    a0 = math.radians(90 + gap_deg / 2)
    span = 2 * math.pi - math.radians(gap_deg)
    outer = [(r_out * math.cos(a0 + span * i / n), r_out * math.sin(a0 + span * i / n)) for i in range(n + 1)]
    inner = [(r_in * math.cos(a0 + span * i / n), r_in * math.sin(a0 + span * i / n)) for i in range(n, -1, -1)]
    return outer + inner


def main_area():
    """Whole board (pours keep their own edge clearance)."""
    return circle(D.BOARD_R + 1)


def poly(pts):
    """SHAPE_POLY_SET from board-coordinate points."""
    pcbnew = pcbnew_mod()
    ps = pcbnew.SHAPE_POLY_SET()
    ps.NewOutline()
    for x, y in pts:
        ps.Append(P(x, y))
    return ps


def add_zone(board, net, layer, pts, priority=0, name=""):
    pcbnew = pcbnew_mod()
    z = pcbnew.ZONE(board)
    z.SetLayer(layer)
    z.SetNet(board.FindNet(net))
    z.SetZoneName(name or f"{net} {board.GetLayerName(layer)}")
    z.SetAssignedPriority(priority)
    z.SetMinThickness(pcbnew.FromMM(0.2))
    z.SetLocalClearance(pcbnew.FromMM(0.2))
    z.SetThermalReliefGap(pcbnew.FromMM(0.3))
    z.SetThermalReliefSpokeWidth(pcbnew.FromMM(0.3))
    z.SetPadConnection(pcbnew.ZONE_CONNECTION_THERMAL)
    ol = z.Outline()
    if hasattr(ol, "NewOutline"):
        ol.NewOutline()
        for x, y in pts:
            ol.Append(P(x, y))
    else:                       # pcbnew sometimes returns an unwrapped pointer here
        ps = poly(pts)
        ps.thisown = False      # the zone takes ownership
        z.SetOutline(ps)
    board.Add(z)
    return z


def add_rule_area(board, pts, layers, pours=True):
    """Rule area: no tracks or vias (and optionally no pours) inside the polygon."""
    pcbnew = pcbnew_mod()
    z = pcbnew.ZONE(board)
    z.SetIsRuleArea(True)
    z.SetDoNotAllowTracks(True)
    z.SetDoNotAllowVias(True)
    z.SetDoNotAllowZoneFills(not pours)
    z.SetDoNotAllowPads(False)
    z.SetDoNotAllowFootprints(False)
    ls = pcbnew.LSET()
    for l in layers:
        ls.AddLayer(l)
    z.SetLayerSet(ls)
    ol = z.Outline()
    ol.NewOutline()
    for x, y in pts:
        ol.Append(P(x, y))
    board.Add(z)


def rect(x0, y0, x1, y1):
    return [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]


def add_keepout(board, cx, cy, r, layers):
    """Rule area: no tracks, vias or pours within r of (cx, cy) (screw heads on mounting holes)."""
    pcbnew = pcbnew_mod()
    z = pcbnew.ZONE(board)
    z.SetIsRuleArea(True)
    z.SetDoNotAllowTracks(True)
    z.SetDoNotAllowVias(True)
    z.SetDoNotAllowZoneFills(True)
    z.SetDoNotAllowPads(False)
    z.SetDoNotAllowFootprints(False)
    ls = pcbnew.LSET()
    for l in layers:
        ls.AddLayer(l)
    z.SetLayerSet(ls)
    ol = z.Outline()
    ol.NewOutline()
    for i in range(24):
        a = 2 * math.pi * i / 24
        ol.Append(P(cx + r * math.cos(a), cy + r * math.sin(a)))
    board.Add(z)


def setup_rules(board):
    """Design rules well inside JLCPCB's standard 4-layer capabilities."""
    pcbnew = pcbnew_mod()
    mm = pcbnew.FromMM
    board.SetCopperLayerCount(4)
    board.SetLayerType(pcbnew.In1_Cu, pcbnew.LT_POWER)
    board.SetLayerType(pcbnew.In2_Cu, pcbnew.LT_POWER)
    ds = board.GetDesignSettings()
    ds.m_TrackMinWidth = mm(0.127)
    ds.m_MinClearance = mm(0.127)
    ds.m_ViasMinSize = mm(0.45)
    ds.m_ViasMinAnnularWidth = mm(0.1)
    ds.m_MinThroughDrill = mm(0.2)
    ds.m_HoleClearance = mm(0.2)
    ds.m_HoleToHoleMin = mm(0.25)
    ds.m_CopperEdgeClearance = mm(0.3)
    ds.m_SilkClearance = mm(0.0)
    ds.m_SolderMaskMinWidth = mm(0.0)
    ns = ds.m_NetSettings
    for name, track, clear, via, drill, nets in NETCLASSES:
        nc = ns.GetDefaultNetclass() if name == "Default" else pcbnew.NETCLASS(name)
        nc.SetTrackWidth(mm(track))
        nc.SetClearance(mm(clear))
        nc.SetViaDiameter(mm(via))
        nc.SetViaDrill(mm(drill))
        if name != "Default":
            ns.SetNetclass(name, nc)
        for net in nets:
            ns.SetNetclassPatternAssignment(net, name)


def schematic_netlist():
    """{(ref, pin): net} from the schematic, exported by kicad-cli (includes KiCad's unconnected-(...) nets)."""
    path = os.path.join(HERE, "build", NAME + ".net")
    os.makedirs(os.path.dirname(path), exist_ok=True)
    subprocess.check_call([KICAD_CLI, "sch", "export", "netlist", "--format", "kicadsexpr", "-o", path, SCH],
                          stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    tree, _ = parse(tokenize(open(path).read()))
    nets_node = next(n for n in tree[0] if isinstance(n, list) and n[0] == "nets")
    pins = {}
    for net in nets_node[1:]:
        name = unq(next(x for x in net if isinstance(x, list) and x[0] == "name")[1])
        for node in (x for x in net if isinstance(x, list) and x[0] == "node"):
            ref = unq(next(x for x in node if isinstance(x, list) and x[0] == "ref")[1])
            pin = unq(next(x for x in node if isinstance(x, list) and x[0] == "pin")[1])
            pins[(ref, pin)] = name
    # Cross-check with design.py.
    for p in D.parts:
        for num, net in resolve_pins(p, flat_symbol(p["lib_id"])).items():
            got = pins.get((p["ref"], num))
            if net and got != net:
                raise SystemExit(f"netlist mismatch {p['ref']}.{num}: design.py {net}, schematic {got}")
    return pins


# JLCPCB's default minimum via hole is 0.3 mm. KiCad's RP2350 footprint has 0.2 mm thermal vias in
# its exposed pad; enlarge them (drill, pad diameter) instead of paying for the 0.2 mm option.
MIN_PAD_HOLE = (0.3, 0.6)


def fix_footprint(pcbnew, fp):
    """Enlarge plated pad holes below JLCPCB's default via size (KiCad's thermal-via footprints)."""
    drill, size = (pcbnew.FromMM(v) for v in MIN_PAD_HOLE)
    n = 0
    for pad in fp.Pads():
        d = pad.GetDrillSize()
        if pad.GetAttribute() == pcbnew.PAD_ATTRIB_PTH and 0 < d.x < drill and d.x == d.y:
            pad.SetDrillSize(pcbnew.VECTOR2I(drill, drill))
            if pad.GetSizeX() < size:
                pad.SetSize(pcbnew.F_Cu, pcbnew.VECTOR2I(size, size))
            n += 1
    return n


def build_pcb():
    pcbnew = pcbnew_mod()
    board = pcbnew.BOARD()
    setup_rules(board)
    sch_pins = schematic_netlist()
    nets = sorted(set(sch_pins.values()))
    netinfo = {}
    for n in nets:
        ni = pcbnew.NETINFO_ITEM(board, n)
        board.Add(ni)
        netinfo[n] = ni
    outline_shapes(board)
    for p in D.parts:
        lib, name = p["footprint"].split(":")
        path = os.path.join(HERE, "lib", lib + ".pretty") if lib == LOCAL_LIB else FOOTPRINTS + lib + ".pretty"
        fp = pcbnew.FootprintLoad(path, name)
        if fp is None:
            raise SystemExit(f"footprint {p['footprint']} not found")
        fp.SetFPID(pcbnew.LIB_ID(lib, name))
        fix_footprint(pcbnew, fp)
        fp.SetReference(p["ref"])
        fp.SetValue(p["value"])
        fp.SetPath(pcbnew.KIID_PATH("/" + uid("sym", p["ref"])))
        x, y, rot = p["at"]
        fp.SetPosition(P(x, y))
        fp.SetOrientationDegrees(rot)
        fp.SetField("LCSC", p.get("lcsc") or "")
        for field in fp.GetFields():
            if field.GetName() == "LCSC":
                field.SetLayer(pcbnew.F_Fab)
                field.SetVisible(False)
        if p["dnp"]:
            fp.SetDNP(True)
            fp.SetExcludedFromBOM(True)
            fp.SetExcludedFromPosFiles(True)
        ref = fp.Reference()
        ref.SetTextSize(pcbnew.VECTOR2I(pcbnew.FromMM(0.8), pcbnew.FromMM(0.8)))
        ref.SetTextThickness(pcbnew.FromMM(0.12))
        ref.SetVisible(False)   # too dense for reference designators; see the silkscreen labels
        for pad in fp.Pads():
            n = pad.GetNumber()
            if n and (p["ref"], n) in sch_pins:
                pad.SetNet(netinfo[sch_pins[(p["ref"], n)]])
            elif n and n not in ("SH", "MP"):   # unconnected shell/mounting pads are fine
                raise SystemExit(f"{p['ref']} pad {n} has no net in the schematic")
        if p["footprint"] in (D.R0402, D.C0402):  # tightly packed: drop their silkscreen marks
            for g in list(fp.GraphicalItems()):
                if g.GetLayer() == pcbnew.F_SilkS and g.GetClass() != "PCB_FIELD":
                    fp.Remove(g)
        board.Add(fp)
    # Inner planes: GND on In1. In2 is split: +3V3 inside, LED_VDD in the ring under the LEDs.
    add_zone(board, "GND", pcbnew.In1_Cu, main_area(), name="GND plane")
    add_zone(board, "+3V3", pcbnew.In2_Cu, circle(D.LED_R - 3.3), name="3V3 plane")
    add_zone(board, "LED_VDD", pcbnew.In2_Cu, annulus(D.LED_R - 2.9, D.BOARD_R + 1, gap_deg=1.0), name="LED_VDD plane")
    copper = [pcbnew.F_Cu, pcbnew.In1_Cu, pcbnew.In2_Cu, pcbnew.B_Cu]
    # Keep the router away from the board edge (KiCad's edge clearance isn't passed to Freerouting).
    n = 48
    for k in range(n):
        a0, a1 = 2 * math.pi * k / n, 2 * math.pi * (k + 1) / n
        r0, r1 = D.BOARD_R - 0.45, D.BOARD_R + 1
        add_rule_area(board, [(r0 * math.cos(a0), r0 * math.sin(a0)), (r1 * math.cos(a0), r1 * math.sin(a0)),
                              (r1 * math.cos(a1), r1 * math.sin(a1)), (r0 * math.cos(a1), r0 * math.sin(a1))], copper)
    # No tracks or vias on the top layer under the GNSS patch, except the feed line.
    ax, ay, _ = next(p["at"] for p in D.parts if p["ref"] == "AE1")
    h, fy = 9.35, 0.7
    for r in (rect(ax - h, ay + fy, ax + h, ay + h), rect(ax - h, ay - h, ax + h, ay - fy), rect(ax - h, ay - fy, ax + 0.4, ay + fy)):
        add_rule_area(board, r, [pcbnew.F_Cu])
    # No top-layer tracks or vias under the E22 module (it has exposed copper underneath).
    ex, ey, _ = next(p["at"] for p in D.parts if p["ref"] == "U3")
    add_rule_area(board, rect(ex - 5.6, ey - 9.8, ex + 5.6, ey + 9.8), [pcbnew.F_Cu])
    # No ground plane under the core regulator's inductor (Raspberry Pi layout guidance).
    lx, ly, _ = next(p["at"] for p in D.parts if p["ref"] == "L1")
    add_rule_area(board, rect(lx - 1.2, ly - 1.0, lx + 1.2, ly + 1.0), [pcbnew.In1_Cu], pours=False)
    # USB-C GND/shell pads and the RP2350's exposed pad: solid connections to the pours.
    for fp in board.GetFootprints():
        if fp.GetReference() in ("J1", "U1"):
            for pad in fp.Pads():
                if pad.GetNetname() == "GND":
                    pad.SetLocalZoneConnection(pcbnew.ZONE_CONNECTION_FULL)
    prerouted(board)
    add_silkscreen(board)
    pcbnew.SaveBoard(PCB, board)
    print(f"wrote {os.path.relpath(PCB)}: {len(D.parts)} footprints, {len([n for n in nets if not n.startswith('unconnected')])} nets")


LABEL_OFFSETS = {"CHG": (0, 1.5), "BOOT": (0, -4.6), "COMPASS": (0, -3.3)}
EDGE_LABEL_INSET = {"BAT": 6.5, "ON": 5.0}


def add_silkscreen(board):
    pcbnew = pcbnew_mod()

    def text(s, x, y, size=1.0, layer=None, rot=0, mirror=False):
        t = pcbnew.PCB_TEXT(board)
        t.SetText(s)
        t.SetLayer(layer if layer is not None else pcbnew.F_SilkS)
        t.SetTextSize(pcbnew.VECTOR2I(pcbnew.FromMM(size), pcbnew.FromMM(size)))
        t.SetTextThickness(pcbnew.FromMM(0.15))
        t.SetPosition(P(x, y))
        t.SetTextAngleDegrees(rot)
        t.SetMirrored(mirror)
        board.Add(t)

    for p in D.parts:
        lbl = p.get("label")
        if not lbl:
            continue
        x, y, rot = p["at"]
        if lbl in EDGE_LABEL_INSET:       # edge parts: label just inside, upright
            r = math.hypot(x, y)
            k = (r - EDGE_LABEL_INSET[lbl]) / r
            text(lbl, x * k, y * k, 0.9)
        else:
            dx, dy = LABEL_OFFSETS[lbl]
            text(lbl, x + dx, y + dy, 0.9)
    for p in D.parts:                     # SWD pad letters
        if p["ref"].startswith("TP"):
            x, y, _ = p["at"]
            text(p["value"], x, y + 1.5, 0.8)
    text("FESTIVAL STALKER", 0, 4.0, 1.5, pcbnew.B_SilkS, mirror=True)
    text("2026-12", 0, 1.6, 1.0, pcbnew.B_SilkS, mirror=True)
    text("SWD: C=SWCLK D=SWDIO R=RUN (top side)", 0, -1.0, 0.8, pcbnew.B_SilkS, mirror=True)


def prerouted(board):
    """Locked tracks the autorouter must keep: the GNSS feed line (patch feed pin to RF_IN)."""
    pcbnew = pcbnew_mod()
    pads = {(fp.GetReference(), pad.GetNumber()): pad for fp in board.GetFootprints() for pad in fp.Pads()}
    a, b = pads[("AE1", "1")], pads[("U4", "11")]
    t = pcbnew.PCB_TRACK(board)
    t.SetLayer(pcbnew.F_Cu)
    t.SetWidth(pcbnew.FromMM(RF_WIDTH))
    t.SetStart(a.GetPosition())
    t.SetEnd(b.GetPosition())
    t.SetNet(a.GetNet())
    t.SetLocked(True)
    board.Add(t)


# ── Routing ──────────────────────────────────────────────────────────────────
def route(passes=40, finish=False, run_router=True):
    """Autoroute with Freerouting.

    finish=True keeps the existing routing and only completes it; run_router=False
    imports the last session file (pcb/build/*.ses) without running Freerouting again.
    """
    pcbnew = pcbnew_mod()
    board = pcbnew.LoadBoard(PCB)
    # pcbnew's Python wrappers misbehave after board.Remove(): collect first, remove last.
    drop = [z for z in board.Zones() if z.GetZoneName() in ("GND top", "GND bottom")]   # re-added later
    if not finish:
        drop += [t for t in board.GetTracks() if not t.IsLocked()]
    for item in drop:
        board.Remove(item)
    dsn = os.path.join(HERE, "build", NAME + ".dsn")
    ses = os.path.join(HERE, "build", NAME + ".ses")
    os.makedirs(os.path.dirname(dsn), exist_ok=True)
    if run_router:
        if os.path.exists(ses):
            os.remove(ses)
        if not pcbnew.ExportSpecctraDSN(board, dsn):
            raise SystemExit("DSN export failed")
        # No vias inside SMD pads: solder wicks down them. Freerouting 2.6 ignores (attach off) and
        # via_at_smd, so write a via keep-out over every SMD pad (DSN units: um, y up).
        with open(dsn) as f:
            text = f.read()
        text = text.replace("(structure\n", "(structure\n    (control (via_at_smd off))\n" + pad_via_keepouts(pcbnew, board), 1)
        with open(dsn, "w") as f:
            f.write(text)
        cmd = [JAVA, "-jar", FREEROUTING, "-de", dsn, "-do", ses, "-mp", str(passes), "--gui.enabled=false",
               # Freerouting 2.6's fanout stage drops vias onto SMD pads despite (attach off) / via_at_smd off.
               "--router.fanout.enabled=false"]
        print("running", " ".join(os.path.basename(c) if c.startswith("/") else c for c in cmd))
        with open(os.path.join(HERE, "build", "freerouting.log"), "w") as log:
            rc = subprocess.call(cmd, stdout=log, stderr=subprocess.STDOUT, cwd=os.path.join(HERE, "build"))
        if rc != 0 or not os.path.exists(ses):
            raise SystemExit(f"Freerouting failed (exit {rc}), see pcb/build/freerouting.log")
    if not pcbnew.ImportSpecctraSES(board, ses):
        raise SystemExit("SES import failed")
    pcbnew.SaveBoard(PCB, board)
    # pcbnew's Python objects are unreliable after the import: add the pours in a fresh process.
    subprocess.check_call([sys.executable, os.path.abspath(__file__), "pours"])


def pad_via_keepouts(pcbnew, board, margin=0.15):
    """DSN via keep-outs over every SMD pad, grown by a drill radius so no hole lands in a pad (thermal pads excepted)."""
    out = []
    m = pcbnew.FromMM(margin)
    for p in board.GetPads():
        if p.GetAttribute() != pcbnew.PAD_ATTRIB_SMD or min(p.GetSizeX(), p.GetSizeY()) > pcbnew.FromMM(2):
            continue
        bb = p.GetBoundingBox()
        x0, x1 = (pcbnew.ToMM(v) * 1000 for v in (bb.GetLeft() - m, bb.GetRight() + m))
        y0, y1 = (-pcbnew.ToMM(v) * 1000 for v in (bb.GetBottom() + m, bb.GetTop() - m))
        layer = "F.Cu" if p.IsOnLayer(pcbnew.F_Cu) else "B.Cu"
        out.append(f'    (via_keepout "" (rect {layer} {x0:.1f} {y0:.1f} {x1:.1f} {y1:.1f}))\n')
    return "".join(out)


def fixvias():
    """Fix the routed board in place: enlarge small pad holes and move vias out of SMD pads.

    Each via found inside an SMD pad is moved to the nearest spot just outside the pad that clears
    other copper, and bridged with a short F.Cu track to the pad and short tracks (on the other
    layers it connected) back to its old position, so connectivity is kept without rerouting.
    """
    pcbnew = pcbnew_mod()
    board = pcbnew.LoadBoard(PCB)
    enlarged = sum(fix_footprint(pcbnew, fp) for fp in board.GetFootprints())
    smd = [p for fp in board.GetFootprints() for p in fp.Pads() if p.GetAttribute() == pcbnew.PAD_ATTRIB_SMD]
    tracks = list(board.GetTracks())
    remove, add, stuck = [], [], []
    for v in (t for t in tracks if t.GetClass() == "PCB_VIA" and not t.IsLocked()):
        pad = next((p for p in smd if p.GetNetCode() == v.GetNetCode() and p.HitTest(v.GetPosition())), None)
        if pad is None:
            continue
        name = f"{pad.GetParentFootprint().GetReference()}.{pad.GetNumber()} ({v.GetNetname()})"
        old = v.GetPosition()
        # tracks on other layers that end at the via: they get a bridge to the new position
        links = {}
        for t in tracks:
            if t.GetClass() == "PCB_TRACK" and t.GetNetCode() == v.GetNetCode() and t.GetLayer() != pad.GetLayer() \
                    and (t.GetStart() == old or t.GetEnd() == old):
                links[t.GetLayer()] = max(links.get(t.GetLayer(), 0), t.GetWidth())
        spot = via_spot(pcbnew, board, pad, v, links)
        if spot is None:
            stuck.append(name)
            continue
        nv = pcbnew.PCB_VIA(board)
        nv.SetPosition(spot)
        nv.SetWidth(v.GetWidth(pcbnew.F_Cu))
        nv.SetDrill(v.GetDrillValue())
        nv.SetNet(v.GetNet())
        add.append(nv)
        for layer, width in [(pad.GetLayer(), pcbnew.FromMM(0.2))] + list(links.items()):
            tr = pcbnew.PCB_TRACK(board)
            tr.SetStart(pad.GetPosition() if layer == pad.GetLayer() else old)
            tr.SetEnd(spot)
            tr.SetWidth(width)
            tr.SetLayer(layer)
            tr.SetNet(v.GetNet())
            add.append(tr)
        remove.append(v)
        print(f"moved via out of pad {name}")
    for t in remove:
        board.Remove(t)
    for t in add:
        board.Add(t)
    pcbnew.SaveBoard(PCB, board)
    print(f"fixvias: enlarged {enlarged} pad holes, moved {len(remove)} vias out of pads")
    if stuck:
        raise SystemExit("no free spot next to: " + ", ".join(stuck))


def via_spot(pcbnew, board, pad, via, links, clearance=0.15):
    """Nearest via position just outside `pad` that clears other nets' copper on F.Cu and B.Cu,
    including the bridge tracks: pad -> spot on the pad's layer, old via -> spot on `links` layers."""
    r = via.GetWidth(pcbnew.F_Cu) // 2
    gap = pcbnew.FromMM(clearance)
    c, old = pad.GetPosition(), via.GetPosition()
    half = max(pad.GetSizeX(), pad.GetSizeY()) // 2
    others = [t for t in board.GetTracks() if t is not via and t.GetNetCode() != via.GetNetCode()]
    others += [p for p in board.GetPads() if p.GetNetCode() != via.GetNetCode()]
    # a via that connects the pad to an inner plane must stay over that plane
    planes = [z for z in board.Zones() if not z.GetIsRuleArea() and z.GetNetCode() == via.GetNetCode()
              and z.GetLayer() in (pcbnew.In1_Cu, pcbnew.In2_Cu)]
    for k in range(16):
        dist = half + r + gap + pcbnew.FromMM(0.1) * k
        for ang in range(0, 360, 10):
            pt = pcbnew.VECTOR2I(int(c.x + dist * math.cos(math.radians(ang))),
                                 int(c.y + dist * math.sin(math.radians(ang))))
            if planes and not any(z.Outline().Contains(pt) for z in planes):
                continue
            shapes = {pcbnew.F_Cu: [pcbnew.SHAPE_CIRCLE(pt, r)], pcbnew.B_Cu: [pcbnew.SHAPE_CIRCLE(pt, r)]}
            shapes[pad.GetLayer()].append(pcbnew.SHAPE_SEGMENT(c, pt, pcbnew.FromMM(0.2)))
            for layer, width in links.items():
                shapes.setdefault(layer, []).append(pcbnew.SHAPE_SEGMENT(old, pt, width))
            if not any(it.IsOnLayer(layer) and it.GetEffectiveShape(layer).Collide(sh, gap)
                       for it in others for layer, lst in shapes.items() for sh in lst):
                return pt
    return None


def pours():
    """(Re)add the outer GND pours and fill all zones.

    Runs in its own process, loading and saving the board once: pcbnew's Python
    objects become unusable after a save or an SES import.
    """
    pcbnew = pcbnew_mod()
    board = pcbnew.LoadBoard(PCB)
    tracks = list(board.GetTracks())
    n_vias = len([t for t in tracks if t.GetClass() == "PCB_VIA"])
    zones = list(board.Zones())
    old = [z for z in zones if z.GetZoneName() in ("GND top", "GND bottom")]
    keep = [z for z in zones if z not in old]
    # Lower priority than the planes. Add before removing (see route()).
    new = [add_zone(board, "GND", pcbnew.F_Cu, main_area(), name="GND top"),
           add_zone(board, "GND", pcbnew.B_Cu, main_area(), name="GND bottom")]
    for z in old:
        board.Remove(z)
    filler = pcbnew.ZONE_FILLER(board)
    filler.Fill(keep + new)
    pcbnew.SaveBoard(PCB, board)
    print(f"routed: {len(tracks) - n_vias} track segments, {n_vias} vias; pours filled")


# ── Checks ───────────────────────────────────────────────────────────────────
def check():
    """KiCad ERC and DRC (with schematic parity). Fails on any error; warnings are listed."""
    os.makedirs(os.path.join(HERE, "build"), exist_ok=True)
    erc = os.path.join(HERE, "build", "erc.json")
    drc = os.path.join(HERE, "build", "drc.json")
    subprocess.call([KICAD_CLI, "sch", "erc", "--format", "json", "--severity-all", "-o", erc, SCH],
                    stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    subprocess.call([KICAD_CLI, "pcb", "drc", "--schematic-parity", "--severity-all", "--refill-zones",
                     "--format", "json", "-o", drc, PCB], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    e = json.load(open(erc))
    d = json.load(open(drc))
    issues = [("ERC", v) for sh in e["sheets"] for v in sh["violations"]]
    issues += [("DRC", v) for k in ("violations", "unconnected_items", "schematic_parity") for v in d.get(k, [])]
    errors = [(src, v) for src, v in issues if v["severity"] == "error"]
    for src, v in issues:
        items = "; ".join(i["description"] for i in v.get("items", []))
        print(f"  {src} {v['severity']}: {v['description']} | {items[:160]}")
    print(f"check: {len(errors)} errors, {len(issues) - len(errors)} warnings (reports in pcb/build/)")
    if errors:
        raise SystemExit(1)


# ── Fabrication outputs ──────────────────────────────────────────────────────
def export():
    """Gerbers + drill (zipped), BOM and pick-and-place for JLCPCB, in pcb/jlcpcb/."""
    gerbers = os.path.join(OUT, "gerbers")
    os.makedirs(gerbers, exist_ok=True)
    for f in os.listdir(gerbers):
        os.remove(os.path.join(gerbers, f))
    layers = "F.Cu,In1.Cu,In2.Cu,B.Cu,F.Paste,F.SilkS,B.SilkS,F.Mask,B.Mask,Edge.Cuts"
    subprocess.check_call([KICAD_CLI, "pcb", "export", "gerbers", "--layers", layers, "--no-x2", "--no-netlist",
                           "--subtract-soldermask", "-o", gerbers + "/", PCB], stdout=subprocess.DEVNULL)
    subprocess.check_call([KICAD_CLI, "pcb", "export", "drill", "--format", "excellon", "--excellon-units", "mm",
                           "--excellon-separate-th", "-o", gerbers + "/", PCB], stdout=subprocess.DEVNULL)
    zpath = os.path.join(OUT, f"{NAME}-gerbers.zip")
    with zipfile.ZipFile(zpath, "w", zipfile.ZIP_DEFLATED) as z:
        for f in sorted(os.listdir(gerbers)):
            z.write(os.path.join(gerbers, f), f)

    # BOM: one line per (value, footprint, LCSC part); parts without an LCSC number aren't assembled.
    groups = {}
    for p in D.parts:
        if p["dnp"] or not p.get("lcsc"):
            continue
        key = (p["value"], p["footprint"].split(":")[1], p["lcsc"])
        groups.setdefault(key, []).append(p["ref"])
    natural = lambda r: (re.sub(r"\d", "", r), int(re.sub(r"\D", "", r) or 0))
    with open(os.path.join(OUT, f"{NAME}-bom.csv"), "w", newline="") as f:
        w = csv.writer(f)
        w.writerow(["Comment", "Designator", "Footprint", "LCSC Part #"])
        for (value, fp, lcsc), refs in sorted(groups.items(), key=lambda kv: natural(sorted(kv[1], key=natural)[0])):
            w.writerow([value, ",".join(sorted(refs, key=natural)), fp, lcsc])

    # Pick and place, from KiCad's position export (same coordinates as the Gerbers).
    pos = os.path.join(HERE, "build", NAME + "-pos.csv")
    subprocess.check_call([KICAD_CLI, "pcb", "export", "pos", "--format", "csv", "--units", "mm", "--side", "front",
                           "--exclude-dnp", "-o", pos, PCB], stdout=subprocess.DEVNULL)
    assembled = {r for refs in groups.values() for r in refs}
    with open(pos) as f, open(os.path.join(OUT, f"{NAME}-cpl.csv"), "w", newline="") as out:
        w = csv.writer(out)
        w.writerow(["Designator", "Mid X", "Mid Y", "Layer", "Rotation"])
        rows = [r for r in csv.DictReader(f) if r["Ref"] in assembled]
        for r in sorted(rows, key=lambda r: natural(r["Ref"])):
            w.writerow([r["Ref"], f'{float(r["PosX"]):.4f}mm', f'{float(r["PosY"]):.4f}mm', "Top", f'{float(r["Rot"]):.1f}'])
    missing = assembled - {r["Ref"] for r in rows}
    if missing:
        raise SystemExit(f"pick-and-place is missing {sorted(missing)}")
    print(f"export: {len(os.listdir(gerbers))} Gerber/drill files → {os.path.relpath(zpath)}, "
          f"BOM {len(groups)} lines / {len(assembled)} parts, CPL {len(rows)} parts")


# ── Renders ──────────────────────────────────────────────────────────────────
def render():
    """Top and bottom 3D renders (raytraced) next to the README."""
    for side in ("top", "bottom"):
        out = os.path.join(HERE, f"render-{side}.png")
        subprocess.check_call([KICAD_CLI, "pcb", "render", "--side", side, "--quality", "high", "--width", "1400",
                               "--height", "1400", "--background", "opaque", "-o", out, PCB],
                              stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        print("wrote", os.path.relpath(out))


if __name__ == "__main__":
    steps = sys.argv[1:] or ["all"]
    if "all" in steps:
        steps = ["sch", "pcb", "route", "check", "export", "render"]
    if "pcb" in steps and "sch" not in steps:
        write_project()
    for step in steps:
        if step == "sch":
            write_project()
            build_schematic()
        elif step == "pcb":
            build_pcb()
        elif step == "route":
            route()
        elif step == "finish":
            route(passes=10, finish=True)
        elif step == "import":
            route(run_router=False)
        elif step == "fixvias":
            fixvias()
        elif step == "pours":
            pours()
        elif step == "check":
            check()
        elif step == "export":
            export()
        elif step == "render":
            render()
        else:
            raise SystemExit(f"unknown step {step}")
