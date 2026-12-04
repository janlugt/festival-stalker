"""Generate the project library (festival-stalker.kicad_sym / .pretty).

Parts that KiCad's own libraries don't have:
    E22-900M22S   Ebyte SX1262 module (symbol + footprint)
    LSM303AGR     ST accelerometer + magnetometer (symbol; footprint is KiCad's LGA-12_2x2mm_P0.5mm)
    GNSS patch    18 x 18 mm passive ceramic patch, through-hole feed pin (footprint)

Run with any Python 3:  python3 pcb/lib/generate.py
"""
import os

HERE = os.path.dirname(os.path.abspath(__file__))
NAME = "festival-stalker"


def fmt(v):
    return f"{v:.4f}".rstrip("0").rstrip(".")


# ── Symbols ──────────────────────────────────────────────────────────────────
def pin(kind, x, y, ang, name, num):
    return (f'\t\t\t(pin {kind} line (at {fmt(x)} {fmt(y)} {ang}) (length 2.54)\n'
            f'\t\t\t\t(name "{name}" (effects (font (size 1.27 1.27))))\n'
            f'\t\t\t\t(number "{num}" (effects (font (size 1.27 1.27))))\n\t\t\t)\n')


def symbol(name, ref, footprint, datasheet, descr, w, h, pins):
    """pins: [(kind, side, slot, name, number)], side in L/R/T/B, slot counts from top/left in 2.54 steps."""
    hw, hh = w / 2, h / 2
    body = ""
    for kind, side, slot, pname, num in pins:
        if side == "L":
            body += pin(kind, -hw - 2.54, hh - 2.54 * (slot + 1), 0, pname, num)
        elif side == "R":
            body += pin(kind, hw + 2.54, hh - 2.54 * (slot + 1), 180, pname, num)
        elif side == "T":
            body += pin(kind, -hw + 2.54 * (slot + 1), hh + 2.54, 270, pname, num)
        else:
            body += pin(kind, -hw + 2.54 * (slot + 1), -hh - 2.54, 90, pname, num)
    return f'''	(symbol "{name}"
		(exclude_from_sim no)
		(in_bom yes)
		(on_board yes)
		(property "Reference" "{ref}" (at {fmt(-hw)} {fmt(hh + 1.27)} 0) (effects (font (size 1.27 1.27)) (justify left)))
		(property "Value" "{name}" (at {fmt(-hw + 5.08)} {fmt(hh + 1.27)} 0) (effects (font (size 1.27 1.27)) (justify left)))
		(property "Footprint" "{footprint}" (at 0 {fmt(-hh - 6.35)} 0) (effects (font (size 1.27 1.27)) (hide yes)))
		(property "Datasheet" "{datasheet}" (at 0 {fmt(-hh - 8.89)} 0) (effects (font (size 1.27 1.27)) (hide yes)))
		(property "Description" "{descr}" (at 0 {fmt(-hh - 11.43)} 0) (effects (font (size 1.27 1.27)) (hide yes)))
		(symbol "{name}_0_1"
			(rectangle (start {fmt(-hw)} {fmt(hh)}) (end {fmt(hw)} {fmt(-hh)})
				(stroke (width 0.254) (type default))
				(fill (type background))
			)
		)
		(symbol "{name}_1_1"
{body}		)
		(embedded_fonts no)
	)
'''


E22_PINS = [
    # kind, side, slot, name, number (pin table from the E22-M series user manual V1.5, section 3.2)
    ("power_in", "T", 1, "VCC", "9"),
    ("input", "L", 0, "NSS", "19"), ("input", "L", 1, "SCK", "18"), ("input", "L", 2, "MOSI", "17"),
    ("output", "L", 3, "MISO", "16"), ("input", "L", 5, "NRST", "15"), ("output", "L", 6, "BUSY", "14"),
    ("bidirectional", "L", 7, "DIO1", "13"),
    ("bidirectional", "R", 1, "DIO2", "8"), ("input", "R", 2, "TXEN", "7"), ("input", "R", 3, "RXEN", "6"),
    ("passive", "R", 5, "ANT", "21"),
] + [("power_in", "B", i, "GND", n) for i, n in enumerate(["1", "2", "3", "4", "5", "10", "11", "12", "20", "22"])]

LSM_PINS = [
    # Table 2 of the LSM303AGR datasheet (DocID027765 Rev 11)
    ("power_in", "T", 0, "VDD", "9"), ("power_in", "T", 1, "VDD_IO", "10"),
    ("input", "L", 0, "SCL", "1"), ("bidirectional", "L", 1, "SDA", "4"),
    ("input", "L", 3, "CS_XL", "2"), ("input", "L", 4, "CS_MAG", "3"),
    ("output", "R", 0, "INT_1_XL", "12"), ("output", "R", 1, "INT_2_XL", "11"), ("output", "R", 2, "INT_MAG", "7"),
    ("passive", "R", 4, "C1", "5"),
    ("power_in", "B", 0, "GND", "6"), ("power_in", "B", 1, "GND", "8"),
]


def write_symbols():
    text = f'(kicad_symbol_lib\n\t(version 20241209)\n\t(generator "{NAME}")\n'
    text += symbol("E22-900M22S", "U", NAME + ":Ebyte_E22-xxxM22S",
                   "https://www.cdebyte.com/products/E22-900M22S",
                   "Ebyte SX1262 LoRa module, 850-930 MHz, 22 dBm, TCXO, IPEX + ANT pad, 14x20 mm",
                   20.32, 27.94, E22_PINS)
    text += symbol("LSM303AGR", "U", "Package_LGA:LGA-12_2x2mm_P0.5mm",
                   "https://www.st.com/resource/en/datasheet/lsm303agr.pdf",
                   "3-axis accelerometer + 3-axis magnetometer, I2C/SPI, LGA-12 2x2 mm",
                   15.24, 15.24, LSM_PINS)
    text += symbol("GNSS_Patch", "AE", NAME + ":GNSS_Patch_18x18mm",
                   "https://www.lcsc.com/datasheet/C784395.pdf",
                   "Passive GNSS ceramic patch antenna, single feed pin",
                   7.62, 5.08, [("passive", "B", 0, "FEED", "1")])
    text += ")\n"
    with open(os.path.join(HERE, NAME + ".kicad_sym"), "w") as f:
        f.write(text)


# ── Footprints ───────────────────────────────────────────────────────────────
def e22_pads():
    """Pad centres (KiCad footprint coordinates, top view, y down) from the E22-M manual drawing.

    Castellated pads on the 20 mm sides at x = +-7, 1.27 mm pitch. Left side,
    top to bottom: pins 12-19 (pin 12 2.00 mm from the top edge), a 5.57 mm gap,
    pins 20-22 (pin 22 1.00 mm from the bottom edge). The right side mirrors it:
    pin 1 at the bottom right, numbering counter-clockwise seen from the top.
    """
    pads = {}
    for i in range(8):
        y = -8.0 + 1.27 * i
        pads[str(12 + i)] = (-7.0, y)
        pads[str(11 - i)] = (7.0, y)
    for i in range(3):
        y = 10.0 - 1.0 - 1.27 * (2 - i)
        pads[str(20 + i)] = (-7.0, y)
        pads[str(3 - i)] = (7.0, y)
    return pads


def footprint_e22():
    pads = ""
    for num, (x, y) in sorted(e22_pads().items(), key=lambda kv: int(kv[0])):
        # 0.8 mm along the edge; from 1.1 mm inside the module edge to 0.6 mm outside it.
        cx = x - 0.25 if x > 0 else x + 0.25
        pads += (f'\t(pad "{num}" smd roundrect (at {fmt(cx)} {fmt(y)}) (size 1.7 0.8) '
                 f'(layers "F.Cu" "F.Mask" "F.Paste") (roundrect_rratio 0.25))\n')
    return f'''(footprint "Ebyte_E22-xxxM22S"
	(version 20241229)
	(generator "{NAME}")
	(layer "F.Cu")
	(descr "Ebyte E22-170/400/900M22S LoRa module, 14x20 mm, 22 castellated pads, 1.27 mm pitch (E22-M series user manual V1.5, section 3.2). IPEX connector at the pin 20-22 corner.")
	(tags "Ebyte E22 SX1262 LoRa module")
	(attr smd)
	(property "Reference" "REF**" (at 0 -11.2 0) (layer "F.SilkS") (effects (font (size 0.8 0.8) (thickness 0.12))))
	(property "Value" "Ebyte_E22-xxxM22S" (at 0 11.2 0) (layer "F.Fab") (effects (font (size 0.8 0.8) (thickness 0.12))))
	(fp_rect (start -7 -10) (end 7 10) (stroke (width 0.1) (type solid)) (fill no) (layer "F.Fab"))
	(fp_rect (start -4.6 7.0) (end -2.0 9.6) (stroke (width 0.1) (type solid)) (fill no) (layer "F.Fab"))
	(fp_text user "IPEX" (at -3.3 6.2 0) (layer "F.Fab") (effects (font (size 0.6 0.6) (thickness 0.1))))
	(fp_rect (start -8.1 -10.5) (end 8.1 10.5) (stroke (width 0.05) (type solid)) (fill no) (layer "F.CrtYd"))
	(fp_line (start -7.1 -10.1) (end 7.1 -10.1) (stroke (width 0.12) (type solid)) (layer "F.SilkS"))
	(fp_line (start -7.1 10.1) (end 7.1 10.1) (stroke (width 0.12) (type solid)) (layer "F.SilkS"))
	(fp_circle (center 7.9 10.0) (end 8.05 10.0) (stroke (width 0.3) (type solid)) (fill yes) (layer "F.SilkS"))
{pads})
'''


# Feed pin offset from the patch centre. Not dimensioned in the BAT Wireless
# datasheet (August-21-2025-A01, p.6); measured from its drawing (about 1.75
# mm). The hole is generous because the pin diameter isn't given either.
# Verify against a sample before ordering.
PATCH_FEED = (1.75, 0.0)


def footprint_patch():
    fx, fy = PATCH_FEED
    return f'''(footprint "GNSS_Patch_18x18mm"
	(version 20241229)
	(generator "{NAME}")
	(layer "F.Cu")
	(descr "18x18x4 mm passive GNSS ceramic patch, single through-hole feed pin (BAT Wireless BWGNSCNX18-18W4, LCSC C784395). Feed offset measured from the datasheet drawing; verify.")
	(tags "GNSS GPS patch antenna ceramic")
	(attr through_hole)
	(property "Reference" "REF**" (at 0 -9.8 0) (layer "F.SilkS") (hide yes) (effects (font (size 0.8 0.8) (thickness 0.12))))
	(property "Value" "GNSS_Patch_18x18mm" (at 0 9.8 0) (layer "F.Fab") (effects (font (size 0.8 0.8) (thickness 0.12))))
	(fp_rect (start -9 -9) (end 9 9) (stroke (width 0.1) (type solid)) (fill no) (layer "F.Fab"))
	(fp_rect (start -9.1 -9.1) (end 9.1 9.1) (stroke (width 0.12) (type solid)) (fill no) (layer "F.SilkS"))
	(fp_rect (start -9.35 -9.35) (end 9.35 9.35) (stroke (width 0.05) (type solid)) (fill no) (layer "F.CrtYd"))
	(pad "1" thru_hole circle (at {fmt(fx)} {fmt(fy)}) (size 2.0 2.0) (drill 1.3) (layers "*.Cu" "*.Mask"))
)
'''


def write_footprints():
    d = os.path.join(HERE, NAME + ".pretty")
    os.makedirs(d, exist_ok=True)
    for name, text in [("Ebyte_E22-xxxM22S", footprint_e22()), ("GNSS_Patch_18x18mm", footprint_patch())]:
        with open(os.path.join(d, name + ".kicad_mod"), "w") as f:
            f.write(text)


if __name__ == "__main__":
    write_symbols()
    write_footprints()
    print("wrote", NAME + ".kicad_sym and", NAME + ".pretty/")
