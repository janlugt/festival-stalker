"""The Festival Stalker single-board design: parts, connections and placement.

This file is the single source of truth. build.py turns it into the KiCad
schematic and board. Keep it compatible with KiCad's bundled Python (3.9).

Placement coordinates are in mm, origin at the board centre, x to the right,
y up, as seen from the top. +y is "forward" (12 o'clock). Rotation is KiCad's
(degrees, counter-clockwise). Angles on the ring (theta) are measured
clockwise from 12 o'clock.

Pins can be given by number or by pin name (a name covers every pin with that
name, e.g. all IOVDD pins of the RP2350).

GPIO map (RP2350A):
    GP0  UART0 TX  -> GPS RXD        GP19 E22 RXEN
    GP1  UART0 RX  <- GPS TXD        GP20 SPI0 RX   <- E22 MISO
    GP2  GPS power, active low       GP21 SPI0 CSn  -> E22 NSS
    GP3  GPS TIMEPULSE (PPS)         GP22 SPI0 SCK  -> E22 SCK
    GP4  GPS EXTINT                  GP23 SPI0 TX   -> E22 MOSI
    GP5  LSM303AGR INT_MAG/DRDY      GP24 E22 NRST
    GP6  I2C1 SDA                    GP25 E22 BUSY
    GP7  I2C1 SCL                    GP26 E22 DIO1
    GP8  LSM303AGR INT_1_XL          GP28 ADC2 battery voltage / 2
    GP9  LSM303AGR INT_2_XL          GP29 ADC3 USB voltage / 2
    GP10 LED data (via 1 k)          QSPI_SS  BOOTSEL button (readable)
    GP17 LED power, active high
    GP11-16, GP18, GP27: spare
"""
import math

# ── Board ────────────────────────────────────────────────────────────────────
BOARD_R = 34.0          # round board, 68 mm across
LED_R = 31.6            # radius of the LED centres
# About 11 degrees apart, spread evenly over the free arcs of the edge. Four
# things cross the LED band and need gaps: the power switch (135), the USB-C
# receptacle (180), the battery connector (225, its plug overhangs the band)
# and the LoRa antenna cable (it crosses the band between about 289 and 300
# on its way to the E22's IPEX, see the case). The firmware uses this table.
LED_STEP = 11.25
# (first, last) LED angle of each free arc
LED_ARCS = [(147.5, 166.5),      # switch .. USB-C
            (193.5, 213.75),     # USB-C .. battery connector
            (236.25, 288.5),     # battery connector .. antenna cable
            (300.0, 482.5)]      # antenna cable .. switch (wraps past 12 o'clock)


def _ring():
    out = []
    for a, b in LED_ARCS:
        n = max(1, round((b - a) / LED_STEP))
        out += [round((a + (b - a) * i / n) % 360, 2) for i in range(n + 1)]
    return sorted(out)


LED_THETA = _ring()     # clockwise from just past 12 o'clock
N_LEDS = len(LED_THETA)
# The data chain starts at the LED nearest the MCU's LED pin (just below 3
# o'clock) and runs clockwise.
LED_CHAIN_START = min(range(N_LEDS), key=lambda k: abs(LED_THETA[k] - 101.25))

# ── Library shortcuts ───────────────────────────────────────────────────────
R0402 = "Resistor_SMD:R_0402_1005Metric"
C0402 = "Capacitor_SMD:C_0402_1005Metric"
C0603 = "Capacitor_SMD:C_0603_1608Metric"
C0805 = "Capacitor_SMD:C_0805_2012Metric"
TP = "TestPoint:TestPoint_Pad_D1.0mm"
LIB = "festival-stalker"

# LCSC part numbers. Passives are JLCPCB Basic parts.
LCSC = {
    "100nF": "C1525", "220nF": "C16772", "1uF": "C52923", "4.7uF": "C23733", "10uF": "C15850", "15pF": "C1548",
    "27R": "C25100", "33R": "C25105", "1k": "C11702", "2.2k": "C25879", "5.1k": "C25905", "10k": "C25744",
    "100k": "C25741", "1M": "C26083",
}
CAP_FP = {"10uF": C0805}

parts = []


def part(ref, lib_id, value, footprint, pins, at, lcsc=None, dnp=False, label=None):
    """pins: {pin number or name: net name}; at: (x, y, rotation) on the board."""
    parts.append(dict(ref=ref, lib_id=lib_id, value=value, footprint=footprint, pins=pins,
                      at=at, lcsc=lcsc if lcsc is not None else LCSC.get(value), dnp=dnp, label=label))


def R(ref, value, a, b, at):
    part(ref, "Device:R", value, R0402, {"1": a, "2": b}, at)


def C(ref, value, a, b, at):
    part(ref, "Device:C", value, CAP_FP.get(value, C0402), {"1": a, "2": b}, at)


def polar(theta, r):
    """Board position at angle theta (clockwise from 12 o'clock) and radius r."""
    t = math.radians(theta)
    return r * math.sin(t), r * math.cos(t)


def edge_rot(theta):
    """Rotation that points a footprint's +y (KiCad, i.e. its 'down') radially outward at theta."""
    return (180.0 - theta) % 360


def at_edge(theta, r):
    x, y = polar(theta, r)
    return (round(x, 3), round(y, 3), round(edge_rot(theta), 2))


# ── USB-C, ESD protection, battery charger ──────────────────────────────────
part("J1", "Connector:USB_C_Receptacle_USB2.0_16P", "USB-C", "Connector_USB:USB_C_Receptacle_HRO_TYPE-C-31-M-12",
     {"A1": "GND", "B1": "GND", "A12": "GND", "B12": "GND", "SH": "GND",
      "A4": "VBUS", "B4": "VBUS", "A9": "VBUS", "B9": "VBUS",
      "A5": "CC1", "B5": "CC2", "A6": "USB_CONN_DP", "B6": "USB_CONN_DP", "A7": "USB_CONN_DM", "B7": "USB_CONN_DM",
      "A8": None, "B8": None},
     (0.0, -BOARD_R + 3.65, 0), lcsc="C165948")
R("R1", "5.1k", "CC1", "GND", (-6.6, -24.0, 90))
R("R2", "5.1k", "CC2", "GND", (6.6, -23.6, 90))
part("U5", "Power_Protection:USBLC6-2SC6", "USBLC6-2SC6", "Package_TO_SOT_SMD:SOT-23-6",
     {"1": "USB_CONN_DP", "6": "USB_CONN_DP", "3": "USB_CONN_DM", "4": "USB_CONN_DM", "2": "GND", "5": "VBUS"},
     (2.6, -21.6, 0), lcsc="C7519")
R("R3", "27R", "USB_CONN_DP", "USB_DP", (2.0, -17.6, 90))
R("R4", "27R", "USB_CONN_DM", "USB_DM", (1.0, -17.6, 90))

# TP4054 charger (same pinout as the MCP73831 symbol): 2.2 k on PROG = ~340 mA.
part("U6", "Battery_Management:MCP73831-2-OT", "TP4054-42", "Package_TO_SOT_SMD:SOT-23-5",
     {"1": "CHRG", "2": "GND", "3": "VBAT", "4": "VBUS", "5": "PROG"}, (-9.0, -21.0, 0), lcsc="C32574")
C("C1", "10uF", "VBUS", "GND", (-5.6, -21.0, 90))
C("C2", "10uF", "VBAT", "GND", (-12.0, -24.2, 0))
R("R5", "2.2k", "PROG", "GND", (-9.0, -23.4, 0))
R("R6", "1k", "VBUS", "CHRG_LED", (-9.0, -18.6, 0))
part("D1", "Device:LED", "Red", "LED_SMD:LED_0603_1608Metric", {"1": "CHRG", "2": "CHRG_LED"},
     (-6.0, -17.0, 180), lcsc="C2286", label="CHG")

# ── Battery, power switch, 3.3 V regulator, GPS backup supply ──────────────
part("J2", "Connector_Generic_MountingPin:Conn_01x02_MountingPin", "Battery", "Connector_JST:JST_PH_S2B-PH-SM4-TB_1x02-1MP_P2.00mm_Horizontal",
     {"1": "VBAT", "2": "GND", "MP": "GND"}, at_edge(225.0, 23.5), lcsc="C295747", label="BAT")
# J2 sits inward with its opening facing the edge; the plug reaches over the
# gap between LEDs 16 and 17, so the cable leaves the board there.
# Slide switch: common (2) drives the regulator's enable to VBAT (on) or GND (off).
# It only switches the enable line (the switch is rated 50 mA).
part("SW2", "Switch:SW_SPDT", "MSK12C02", "Button_Switch_SMD:SW_SPDT_Shouhan_MSK12C02",
     {"1": "VBAT", "2": "REG_EN", "3": "GND"}, at_edge(135.0, 31.35), lcsc="C431540", label="ON")
part("U7", "Regulator_Linear:AP2112K-3.3", "RT9080-33GJ5", "Package_TO_SOT_SMD:TSOT-23-5",
     {"1": "VBAT", "2": "GND", "3": "REG_EN", "4": None, "5": "+3V3"}, (17.0, -15.0, 0), lcsc="C841192")
C("C3", "1uF", "VBAT", "GND", (17.0, -17.4, 0))
C("C4", "10uF", "+3V3", "GND", (20.4, -15.0, 90))
# Always-on 3.3 V (1 uA) for the GPS backup domain, straight from the battery,
# so the GPS keeps its almanac, ephemeris and RTC while the tracker is off.
part("U8", "Regulator_Linear:XC6206PxxxMR", "XC6206P332MR", "Package_TO_SOT_SMD:SOT-23",
     {"1": "GND", "2": "VBCKP", "3": "VBAT"}, (21.0, 14.4, 0), lcsc="C5446")
C("C5", "1uF", "VBAT", "GND", (18.0, 18.0, 0))
C("C6", "1uF", "VBCKP", "GND", (21.0, 17.0, 0))
# Battery and USB voltage dividers (ADC2 / ADC3).
R("R7", "1M", "VBAT", "VBAT_SENSE", (-6.8, -9.8, 0))
R("R8", "1M", "VBAT_SENSE", "GND", (-6.8, -10.8, 0))
C("C7", "100nF", "VBAT_SENSE", "GND", (-6.8, -11.8, 0))
R("R9", "100k", "VBUS", "VBUS_SENSE", (-6.8, -12.8, 0))
R("R10", "100k", "VBUS_SENSE", "GND", (-6.8, -13.8, 0))

# ── RP2350A and its support parts ───────────────────────────────────────────
MCU = (2.0, -9.0)     # rotated 180°: QSPI/USB/regulator pins face down, GPIO0-11 right, GPIO19-29 left


def near_mcu(dx, dy, rot):
    return (round(MCU[0] + dx, 3), round(MCU[1] + dy, 3), rot)


part("U1", "MCU_RaspberryPi:RP2350A", "RP2350A", "Package_DFN_QFN:QFN-60-1EP_7x7mm_P0.4mm_EP3.4x3.4mm_ThermalVias",
     {"IOVDD": "+3V3", "DVDD": "+1V1", "VREG_AVDD": "VREG_AVDD", "VREG_PGND": "GND", "VREG_LX": "VREG_LX",
      "VREG_VIN": "+3V3", "VREG_FB": "+1V1", "USB_OTP_VDD": "+3V3", "QSPI_IOVDD": "+3V3", "ADC_AVDD": "+3V3",
      "GND": "GND", "XIN": "XIN", "XOUT": "XOUT_R", "SWCLK": "SWCLK", "SWDIO": "SWDIO", "RUN": "RUN",
      "USB_DM": "USB_DM", "USB_DP": "USB_DP",
      "QSPI_SD3": "QSPI_SD3", "QSPI_SCLK": "QSPI_SCLK", "QSPI_SD0": "QSPI_SD0", "QSPI_SD2": "QSPI_SD2",
      "QSPI_SD1": "QSPI_SD1", "~{QSPI_SS}": "QSPI_SS",
      "GPIO0": "GPS_RXD", "GPIO1": "GPS_TXD", "GPIO2": "GPS_EN_N", "GPIO3": "GPS_PPS", "GPIO4": "GPS_EXTINT",
      "GPIO5": "IMU_DRDY", "GPIO6": "SDA", "GPIO7": "SCL", "GPIO8": "IMU_INT1", "GPIO9": "IMU_INT2",
      "GPIO10": "LED_GPIO", "GPIO11": None,
      "GPIO12": None, "GPIO13": None, "GPIO14": None, "GPIO15": None, "GPIO16": None, "GPIO17": "LED_EN",
      "GPIO18": None,
      "GPIO19": "E22_RXEN", "GPIO20": "E22_MISO", "GPIO21": "E22_NSS", "GPIO22": "E22_SCK", "GPIO23": "E22_MOSI",
      "GPIO24": "E22_NRST", "GPIO25": "E22_BUSY", "GPIO26/ADC0": "E22_DIO1", "GPIO27/ADC1": None,
      "GPIO28/ADC2": "VBAT_SENSE", "GPIO29/ADC3": "VBUS_SENSE"},
     near_mcu(0, 0, 180), lcsc="C42411118")
# Core regulator (Raspberry Pi minimal design): 3.3 uH from VREG_LX to +1V1,
# 4.7 uF on VREG_VIN and on +1V1, VREG_AVDD through 33 R with 4.7 uF.
part("L1", "Device:L", "3.3uH", "Inductor_SMD:L_Abracon_AOTA-B201610S",
     {"1": "+1V1", "2": "VREG_LX"}, near_mcu(-3.6, -6.2, 0), lcsc="C42411119")
C("C10", "4.7uF", "GND", "+3V3", near_mcu(-1.4, -5.6, 90))       # VREG_VIN pin 49
C("C11", "4.7uF", "+1V1", "GND", near_mcu(-6.0, -6.2, 90))       # regulator output
R("R11", "33R", "+3V3", "VREG_AVDD", near_mcu(-4.75, -3.8, 90))
C("C12", "4.7uF", "VREG_AVDD", "GND", near_mcu(-5.75, -3.8, 90))
# Decoupling: one 100 nF per supply pin (pins 44 and 45 share one), 4.7 uF at DVDD pin 23.
C("C13", "100nF", "+3V3", "GND", near_mcu(4.75, -2.8, 90))      # IOVDD pin 1
C("C14", "100nF", "+1V1", "GND", near_mcu(4.75, -0.8, 90))      # DVDD pin 6
C("C15", "100nF", "+3V3", "GND", near_mcu(4.75, 1.2, 90))       # IOVDD pin 11
C("C16", "100nF", "+3V3", "GND", near_mcu(2.0, 4.75, 0))        # IOVDD pin 20
C("C17", "4.7uF", "+1V1", "GND", near_mcu(-0.2, 4.75, 0))       # DVDD pin 23
C("C18", "100nF", "+3V3", "GND", near_mcu(-3.4, 4.75, 0))       # IOVDD pin 30
C("C19", "100nF", "+3V3", "GND", near_mcu(-4.75, 0.6, 90))      # IOVDD pin 38
C("C20", "100nF", "+1V1", "GND", near_mcu(-6.0, -1.4, 90))     # DVDD pin 39
C("C21", "100nF", "+3V3", "GND", near_mcu(-7.0, -1.4, 90))     # ADC_AVDD 44 + IOVDD 45
C("C22", "100nF", "+3V3", "GND", near_mcu(0.4, -5.1, 90))      # USB_OTP_VDD + QSPI_IOVDD (53/54)
# 12 MHz crystal (Raspberry Pi's reference part), 1 k on XOUT, 15 pF load caps.
part("Y1", "Device:Crystal_GND24", "12MHz ABM8-272-T3", "Crystal:Crystal_SMD_3225-4Pin_3.2x2.5mm",
     {"1": "XIN", "3": "XOUT", "2": "GND", "4": "GND"}, near_mcu(1.5, 7.7, 0), lcsc="C20625731")
R("R12", "1k", "XOUT_R", "XOUT", near_mcu(-1.6, 6.8, 90))
C("C23", "15pF", "XIN", "GND", near_mcu(-2.7, 8.0, 90))
C("C24", "15pF", "XOUT", "GND", near_mcu(4.4, 8.0, 90))
# Flash, BOOTSEL button (QSPI_SS to GND through 1 k), pull-up on QSPI_SS.
part("U2", "Memory_Flash:W25Q128JVS", "W25Q128JVSIQ", "Package_SO:SOIC-8_5.3x5.3mm_P1.27mm",
     {"1": "QSPI_SS", "2": "QSPI_SD1", "3": "QSPI_SD2", "4": "GND", "5": "QSPI_SD0", "6": "QSPI_SCLK",
      "7": "QSPI_SD3", "8": "+3V3"}, near_mcu(7.6, -9.6, 0), lcsc="C97521")
C("C25", "100nF", "+3V3", "GND", near_mcu(7.6, -5.9, 0))
R("R13", "10k", "QSPI_SS", "+3V3", near_mcu(4.2, -5.9, 0))
R("R14", "1k", "QSPI_SS", "BOOTSEL", near_mcu(11.6, -5.9, 0))
part("SW1", "Switch:SW_Push", "BOOTSEL", "Button_Switch_SMD:SW_Push_1P1T_XKB_TS-1187A",
     {"1": "BOOTSEL", "2": "GND"}, (21.0, -6.0, 90), lcsc="C318884", label="BOOT")
# SWD and reset test pads (not assembled; pogo pins or soldered wires).
for i, (net, lbl) in enumerate([("SWCLK", "C"), ("SWDIO", "D"), ("RUN", "R"), ("GND", "G"), ("+3V3", "V")]):
    part(f"TP{i + 1}", "Connector:TestPoint", lbl, TP, {"1": net}, (-4.4 + 2.2 * i, 22.5, 0), lcsc="", dnp=True)

# ── LoRa: Ebyte E22-900M22S (SX1262, TCXO), external antenna on its IPEX ────
# TXEN is tied to DIO2 (the SX1262 drives the RF switch, SetDio2AsRfSwitchCtrl);
# RXEN is a GPIO, high while receiving. The ANT pad is left open (IPEX used).
part("U3", LIB + ":E22-900M22S", "E22-900M22S", LIB + ":Ebyte_E22-xxxM22S",
     {"GND": "GND", "RXEN": "E22_RXEN", "TXEN": "E22_TXEN", "DIO2": "E22_TXEN", "VCC": "+3V3",
      "DIO1": "E22_DIO1", "BUSY": "E22_BUSY", "NRST": "E22_NRST", "MISO": "E22_MISO", "MOSI": "E22_MOSI",
      "SCK": "E22_SCK", "NSS": "E22_NSS", "ANT": None},
     (-17.5, 1.0, 180), lcsc="C411293")
C("C30", "10uF", "+3V3", "GND", (-22.0, -11.0, 0))
C("C31", "100nF", "+3V3", "GND", (-26.4, -4.5, 90))
R("R15", "10k", "E22_NSS", "+3V3", (-8.4, -3.0, 90))

# ── GPS: u-blox MAX-M10S, passive 18 mm patch, switched supply ─────────────
# VCC and V_IO are switched together (allowed for 3 V designs); V_BCKP stays
# powered from U8. Default UART 9600 baud, NMEA. While the GPS is off, the
# firmware must not drive GPS_RXD high (no back-powering through the pin).
part("U4", "RF_GPS:MAX-M10S", "MAX-M10S", "RF_GPS:ublox_MAX",
     {"GND": "GND", "TXD": "GPS_TXD", "RXD": "GPS_RXD", "TIMEPULSE": "GPS_PPS", "EXTINT": "GPS_EXTINT",
      "V_BCKP": "VBCKP", "VCC_IO": "GPS_VCC", "VCC": "GPS_VCC", "~{RESET}": None, "RF_IN": "GPS_RF",
      "LNA_EN": None, "VCC_RF": None, "VIO_SEL": None, "SDA": None, "SCL": None, "~{SAFEBOOT}": None},
     (16.0, 6.7, 180), lcsc="C4153167")
part("AE1", LIB + ":GNSS_Patch", "GNSS patch 18x18", LIB + ":GNSS_Patch_18x18mm", {"1": "GPS_RF"},
     (0.0, 10.0, 0), lcsc="C784395")
C("C32", "10uF", "GPS_VCC", "GND", (23.6, 4.0, 90))
C("C33", "100nF", "GPS_VCC", "GND", (23.6, 7.0, 90))
C("C34", "100nF", "VBCKP", "GND", (23.6, 9.4, 90))
part("Q1", "Transistor_FET:AO3401A", "AO3401A", "Package_TO_SOT_SMD:SOT-23",
     {"G": "GPS_EN_N", "S": "+3V3", "D": "GPS_VCC"}, (16.5, 15.2, 0), lcsc="C15127")
R("R16", "100k", "GPS_EN_N", "+3V3", (13.2, 15.2, 90))

# ── Compass: LSM303AGR (accelerometer 0x19, magnetometer 0x1E) ─────────────
part("U9", LIB + ":LSM303AGR", "LSM303AGR", "Package_LGA:LGA-12_2x2mm_P0.5mm",
     {"SCL": "SCL", "CS_XL": "+3V3", "CS_MAG": "+3V3", "SDA": "SDA", "C1": "IMU_C1", "GND": "GND",
      "INT_MAG": "IMU_DRDY", "VDD": "+3V3", "VDD_IO": "+3V3", "INT_2_XL": "IMU_INT2", "INT_1_XL": "IMU_INT1"},
     (14.0, -6.0, 0), lcsc="C126671", label="COMPASS")
C("C35", "220nF", "IMU_C1", "GND", (12.4, -8.0, 0))
C("C36", "100nF", "+3V3", "GND", (15.6, -8.0, 0))
C("C37", "10uF", "+3V3", "GND", (16.8, -4.4, 90))
R("R17", "10k", "SDA", "+3V3", (12.0, -3.4, 90))
R("R18", "10k", "SCL", "+3V3", (13.0, -3.4, 90))

# ── LED ring: 29 x WS2812B-2020 (V6, 3.3 V data OK) on a switched VBAT rail ─
# P-FET high-side switch, gate pulled to VBAT, pulled low by an N-FET from
# LED_EN. 10 k pull-down keeps the ring off during boot (RP2350-E9). While the
# ring is off, the firmware must hold the data line low.
part("Q2", "Transistor_FET:AO3401A", "AO3401A", "Package_TO_SOT_SMD:SOT-23",
     {"G": "LED_GATE", "S": "VBAT", "D": "LED_VDD"}, (-17.0, 16.0, 0), lcsc="C15127")
part("Q3", "Transistor_FET:2N7002", "2N7002", "Package_TO_SOT_SMD:SOT-23",
     {"G": "LED_EN", "S": "GND", "D": "LED_GATE"}, (-13.0, 16.0, 0), lcsc="C8545")
R("R19", "100k", "LED_GATE", "VBAT", (-17.0, 13.4, 0))
R("R20", "10k", "LED_EN", "GND", (-13.0, 13.4, 0))
C("C38", "10uF", "LED_VDD", "GND", (-20.4, 16.0, 90))
R("R21", "1k", "LED_GPIO", "LED_DIN0", (14.0, -10.4, 0))

for k in range(N_LEDS):
    theta = LED_THETA[k]
    x, y = polar(theta, LED_R)
    i = (k - LED_CHAIN_START) % N_LEDS     # position in the data chain
    # Rotation 180 - theta puts DOUT on the clockwise side, so the chain runs clockwise.
    part(f"D{10 + k}", "LED:WS2812B-2020", "WS2812B-2020", "LED_SMD:LED_WS2812B-2020_PLCC4_2.0x2.0mm",
         {"DIN": f"LED_DIN{i}", "DOUT": f"LED_DIN{i + 1}" if i < N_LEDS - 1 else None,
          "VDD": "LED_VDD", "VSS": "GND"},
         (round(x, 3), round(y, 3), round(edge_rot(theta), 2)), lcsc="C52917434")
    cx, cy = polar(theta, LED_R - 2.35)
    C(f"C{40 + k}", "100nF", "LED_VDD", "GND", (round(cx, 3), round(cy, 3), round((90 - theta) % 360, 2)))

# Nets that get a PWR_FLAG: no power output drives them.
POWER_NETS = ["GND", "VBUS", "VREG_AVDD", "LED_VDD", "GPS_VCC", "+1V1"]
