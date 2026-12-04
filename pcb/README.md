# Single-board tracker PCB

Everything on one round board, assembled by JLCPCB:
- RP2350A
- LoRa module (Ebyte E22-900M22S, SX1262)
- GPS (u-blox MAX-M10S with an 18 mm ceramic patch)
- Compass and accelerometer (LSM303AGR)
- 29 RGB LEDs around the edge, about 11° apart
- LiPo charger, USB-C and a power switch

![3D render, top](render-top.png)

Several parts render as bare pads, because KiCad has no 3D model for them: the LEDs, USB-C, GPS, LoRa module, patch, connectors and switches.

- **Board:** 68 mm round, 4 layers (signals / GND / split 3.3 V and LED power / signals), 1.6 mm.
- **Battery:** plugs into a JST-PH connector. The battery sits under the board, and its cable reaches the connector over the gap between two LEDs.
- **LoRa antenna:** a separate 868 MHz antenna on the E22's IPEX connector, not assembled by JLCPCB.
- **Status:** generated, fully routed and checked with KiCad: ERC and DRC with schematic parity give 0 errors. The 11 warnings are leftover router stubs and unused vias (harmless) and the USB-C silkscreen running past the board edge. No vias sit in SMD pads, and the smallest hole is 0.3 mm (JLCPCB's default). Not built yet. Treat the first order as a prototype; see [Before ordering](#before-ordering).

## Cost estimate (5 boards)

Estimated on 2026-12-04 from JLCPCB part prices and JLCPCB's published assembly fees. The PCB price itself isn't published without a login, so it's a guess; get a live quote by uploading the files.

| Item | Cost |
| --- | --: |
| Parts, $32.80 per board (34 part types) | $164.00 |
| Feeder fees: Standard PCBA charges $1.53 per part type, Basic parts included | $52.02 |
| Setup ($25.56), stencil ($8.21), handling (≥ $14.93), packing ($0.50) | $49.20 |
| Soldering: 482 SMT joints per board at $0.0016, plus hand-soldering the patch ($3.58 + $0.02 per joint) | $7.52 |
| PCB: 4 layers, 68 mm round, 5 pcs, with edge rails (estimate; see below) | ~$15 |
| **JLCPCB order, before shipping and VAT** | **~$288** |
| LoRa antennas, 5 × Molex 211140-0100 (LCSC C3285486), ordered separately | $13 |
| **Total for 5 trackers, before shipping and VAT** | **~$301, about $60 per tracker** |

Notes:
- **Shipping and VAT.** Shipping to the Netherlands (~$20–35) and 21% import VAT bring the total to roughly $385, about $77 per tracker delivered. Batteries and cases are extra.
- **Biggest parts.** Three parts make up 72% of the parts cost per board: the MAX-M10S GPS ($10.78), the E22 LoRa module ($6.92) and the LSM303AGR ($5.79).
- **Fixed costs.** About $100 of the order (setup, stencil, handling, feeders) is fixed, so it adds $20 per board at 5 boards. A 6th to 10th board costs only about $34 each.
- **Why Standard PCBA.** The LSM303AGR and the WS2812B-2020 LEDs are "Standard only" parts. Economic PCBA (cheaper setup, no fees for Basic parts) isn't available with them.
- **Edge rails.** Standard PCBA needs boards of at least 70 × 70 mm, so let JLCPCB add edge rails (an option in the PCB order), or panelize.
- **Possible savings:**
  - LIS2DH12 + MMC5603NJ instead of the LSM303AGR: about $4 less per board. But that's two parts with less mature Rust drivers, and they're also Standard only.
  - A smaller flash chip: the W25Q128 is $2.45 at JLCPCB, and the firmware needs far less than 16 MB.
  - A cheaper GPS (ATGM336H, ~$2.50) would draw 2–3× the current and need an extra LNA for the passive patch; not recommended.

## Circuit

| Block | Parts |
| --- | --- |
| USB, charging | USB-C (HRO TYPE-C-31-M-12) with 5.1 kΩ on CC1/CC2, USBLC6-2SC6 ESD, 27 Ω in D+/D−. TP4054 charger at ~310 mA (2.5 kΩ PROG) with a red charge LED. |
| Power | Slide switch (MSK12C02) on the regulator's enable pin. RT9080-33 3.3 V LDO (2 µA quiescent, 600 mA). XC6206 always-on 3.3 V (1 µA) for the GPS backup domain. Battery and USB voltage dividers to ADC2/ADC3. |
| MCU | RP2350A per Raspberry Pi's minimal design: internal switching core regulator (3.3 µH, 4.7 µF in and out, 33 Ω/4.7 µF on VREG_AVDD), W25Q128JV 16 MB flash, 12 MHz ABM8-272-T3 crystal, 100 nF per supply pin. BOOTSEL button (readable by firmware). SWD/RUN test pads. |
| LoRa | E22-900M22S on SPI0. TXEN is tied to DIO2 (the SX1262 switches TX itself), and RXEN is a GPIO. DIO3 powers the module's TCXO (firmware: 2.2 V). |
| GPS | MAX-M10S on UART0 (9600 baud NMEA by default), TIMEPULSE and EXTINT to GPIOs. VCC and V_IO are switched by a P-FET (GP2, low = on); V_BCKP stays powered, so fixes after power-up are hot starts. The passive patch connects directly to RF_IN through a short 50 Ω line (the module has an LNA and SAW filter). |
| Compass | LSM303AGR on I2C1 (accelerometer 0x19, magnetometer 0x1E), 10 kΩ pull-ups. Both accelerometer interrupts and the magnetometer's DRDY go to GPIOs. |
| LEDs | 29 × WS2812B-2020 V6 (specified for 3.3 V data at battery voltage), 100 nF each, on a VBAT rail switched by a P-FET with an N-FET driver (GP17, high = on). Data from GP10 through 1 kΩ. |

### GPIO map

| GPIO | Function | GPIO | Function |
| --- | --- | --- | --- |
| GP0 | UART0 TX → GPS RXD | GP19 | E22 RXEN |
| GP1 | UART0 RX ← GPS TXD | GP20 | SPI0 MISO ← E22 |
| GP2 | GPS power (low = on) | GP21 | E22 NSS |
| GP3 | GPS TIMEPULSE | GP22 | SPI0 SCK |
| GP4 | GPS EXTINT | GP23 | SPI0 MOSI |
| GP5 | Magnetometer DRDY | GP24 | E22 NRST |
| GP6 | I2C1 SDA | GP25 | E22 BUSY |
| GP7 | I2C1 SCL | GP26 | E22 DIO1 |
| GP8 | Accelerometer INT1 | GP27 | spare |
| GP9 | Accelerometer INT2 | GP28 | ADC2: battery voltage / 2 |
| GP10 | LED data | GP29 | ADC3: USB voltage / 2 |
| GP17 | LED power (high = on) | | |
| GP11–16, GP18 | spare (not routed) | QSPI_SS | BOOTSEL button |

### LED positions

There are 29 LEDs, numbered clockwise from 12 o'clock, k = 0–28. They sit about 11° apart (9.5–11.5°), spread evenly over the parts of the edge that are free. Four things cross the LED band and leave gaps:

| Gap | Between LEDs | Width |
| --- | --- | --- |
| Power switch, 135° | 10 (122.5°) and 11 (147.5°) | 25° |
| USB-C, 180° | 13 (166.5°) and 14 (193.5°) | 27° |
| Battery connector and plug, 225° | 16 (213.75°) and 17 (236.25°) | 22.5° |
| LoRa antenna cable, about 294° | 22 (288.5°) and 23 (300°) | 11.5°, a normal step |

Angles (degrees clockwise from 12 o'clock):

```
 k   0      1      2      3      4      5      6      7      8      9
     8.44   19.84  31.25  42.66  54.06  65.47  76.88  88.28  99.69  111.09
 k   10     11     12     13     14     15     16     17     18     19
     122.5  147.5  157    166.5  193.5  203.62 213.75 236.25 246.7  257.15
 k   20     21     22     23     24     25     26     27     28
     267.6  278.05 288.5  300    311.41 322.81 334.22 345.62 357.03
```

The data chain starts at LED 8 (99.69°, just below 3 o'clock) and runs clockwise. Chain position i is LED k = (i + 8) mod 29. The firmware should map bearings to LEDs with this angle table (`LED_THETA` in `design.py`), not by dividing the circle evenly. It can also split brightness between the two LEDs either side of a bearing, to show directions between them.

"Forward" (bearing 0°) is the board's 12 o'clock, between LEDs 28 and 0. The LSM303AGR's axes relative to the board are set by its footprint orientation (pin 1 marked on the silkscreen). Confirm them at bring-up as for the prototype.

### Firmware notes

- **GPS off:** don't drive GP0 (UART TX) high, or the MCU back-powers the GPS through its RXD pin. Set the pin to input or low first.
- **LEDs off:** hold GP10 low for the same reason.
- **LED power at boot:** GP17 has a 10 kΩ pull-down, so the ring stays off during boot.
- **GPS timing:** TIMEPULSE gives a 1 PPS edge for the radio time slots.
- **Switch off:** the RT9080 is disabled and its output discharged, so only the XC6206 (1 µA) and the GPS backup domain (~30 µA) draw from the battery, plus the 2 µA battery divider. Months in a drawer cost well under 100 mAh.

## RP2350 layout checklist

JLCPCB asked for its guide
[How to Design Layout with RP2350](https://jlcpcb.com/blog/how-to-design-layout-with-rp2350)
to be taken into account. The guide follows Raspberry Pi's
"Hardware design with RP2350" minimal board, which this design copies.
Status of each point:

| Guide | This board |
| --- | --- |
| **Core regulator:** 3.3 µH Abracon AOTA-B201610S3R3 with a polarity dot. Its orientation matters. | ✓ L1 is that part (C42411119). Pad 1 (dot) goes to +1V1 and pad 2 to VREG_LX. A third-party analysis of Raspberry Pi's Minimal board ([nstott/skills-and-tools#16](https://github.com/nstott/skills-and-tools/pull/16)) gives the same orientation; Raspberry Pi's PDF wasn't readable here. **Check in JLCPCB's placement preview that the dot sits on pad 1.** L1 and its output capacitor C11 sit next to each other, close to the chip, as on the Pico 2. |
| **VREG_AVDD:** 33 Ω + 4.7 µF RC filter. | ✓ R11 and C12, next to the pin. |
| **Decoupling:** 100 nF within 2 mm of each supply pin, plus bulk capacitance per domain. | Mostly ✓. Pad-to-pin gaps are 0.6–1.5 mm, except **C20** (DVDD pin 39, 2.1 mm) and **C21** (ADC_AVDD/IOVDD pins 44/45, 2.8 mm). Those two were moved out to free a route to the ADC pins. Bulk: 4.7 µF on VREG_VIN (C10) and on DVDD (C11, C17), as in Raspberry Pi's design, and 10 µF on +3V3 at the LDO (C4). |
| **Flash:** W25Q128JV wired directly with short QSPI traces; QSPI_SS pull-up; BOOTSEL through 1 kΩ. | ✓ R13 (10 k pull-up) and R14 (1 k to the BOOTSEL button). Traces are 7–20 mm with 2 vias each. |
| **QSPI:** length-matched within 150 µm, 50 Ω. | ✗ Not done: lengths differ by about 13 mm, about 80 ps. That is negligible at the default 75 MHz flash clock (150 MHz / 2), and Raspberry Pi's own minimal board doesn't match lengths either. If the flash misbehaves, raise the QSPI clock divider in the firmware. |
| **Crystal:** ABM8-272-T3 12 MHz, 1 kΩ on XOUT, load capacitors matched to the crystal. | ✓ Y1, R12 (1 k), C23/C24 (15 pF), Raspberry Pi's values. |
| **Buttons:** BOOTSEL and RUN. | BOOTSEL fitted (SW1). RUN is on a test pad (TP3), not a button. |
| **Assembly:** all parts on top, 0402 passives for the 0.4 mm-pitch QFN. | ✓ |

## Ordering at JLCPCB

Files are in [`jlcpcb/`](jlcpcb/):

| File | Use |
| --- | --- |
| `festival-stalker-gerbers.zip` | PCB order: upload as Gerber |
| `festival-stalker-bom.csv` | PCB Assembly: BOM (LCSC part numbers) |
| `festival-stalker-cpl.csv` | PCB Assembly: pick and place |

**Order options:** see [jlcpcb/README.md](jlcpcb/README.md) for every option to change from JLCPCB's defaults, the PCB remark for the edge rails, and two PCB fixes to make first. In short: 4 layers, stackup JLC04161H-7628 (the 0.35 mm GPS feed line is ~50 Ω on it), ENIG or lead-free HASL, Standard PCBA on the top side, edge rails and fiducials added by JLCPCB, and parts placement confirmed. The GNSS patch (AE1) is through-hole and hand-soldered by JLCPCB. The SWD/RUN test pads and the LoRa antenna aren't assembled.

**Check the part orientation in JLCPCB's assembly preview before ordering.** JLCPCB's footprints sometimes use a different zero rotation than KiCad's, often for SOT-23, SOIC, USB-C and LED parts. Pay particular attention to:
- the 29 LEDs, which are rotated to follow the ring;
- the E22 module (pin 1 at the dot);
- the RP2350 (rotated 180°).

Stock on 2026-12-04, from LCSC and the JLCPCB catalog mirror. JLCPCB's own assembly stock is what counts; check it when uploading the BOM.

| Part | LCSC | Type | Stock | Price at JLCPCB |
| --- | --- | --- | --: | --: |
| u-blox MAX-M10S-00B | C4153167 | Extended | 721 (JLCPCB) | $10.78 |
| Ebyte E22-900M22S | C411293 | Extended | 1,067 (JLCPCB) | $6.92 |
| LSM303AGRTR | C126671 | Extended | 4,358 | $5.79 |
| W25Q128JVSIQ | C97521 | Basic | 82,870 (JLCPCB) | $2.45 |
| RP2350A | C42411118 | Extended | 5,054 (JLCPCB) | $1.18 |
| BWGNSCNX18-18W4 GNSS patch | C784395 | Extended (through-hole) | 1,558 (JLCPCB) | $0.71 |
| ABM8-272-T3 12 MHz | C20625731 | Extended | 5,220 | $0.29 |
| **Abracon AOTA-B201610S3R3 3.3 µH** | C42411119 | Extended | **0 at LCSC**, JLCPCB unknown | $0.28 |
| S2B-PH-SM4-TB battery connector | C295747 | Extended | 9,854 (JLCPCB) | $0.21 |
| TYPE-C-31-M-12 | C165948 | Extended | 376,023 (JLCPCB) | $0.19 |
| USBLC6-2SC6 | C7519 | Extended | 5,930 | $0.16 |
| TP4054-42-SOT25R | C32574 | Preferred | 47,212 (JLCPCB) | $0.15 |
| RT9080-33GJ5 | C841192 | Extended | 21,649 (JLCPCB) | $0.12 |
| XC6206P332MR | C5446 | Basic | 664,781 (JLCPCB) | $0.12 |
| WS2812B-2020-V6 (×29) | C52917434 | Extended | 959,663 (JLCPCB) | $0.08 |
| AO3401A (×2), 2N7002 | C15127, C8545 | Basic | > 800,000 | $0.07, $0.02 |
| MSK12C02 slide switch | C431540 | Extended | 219,244 (JLCPCB) | $0.06 |
| TS-1187A button, KT-0603R LED | C318884, C2286 | Basic | > 400,000 | $0.02, $0.01 |
| 0402/0805 resistors and capacitors | | Basic, except 27 Ω (Extended) | > 40,000 each | |

**The RP2350's core-regulator inductor is out of stock at LCSC.** It's the part Raspberry Pi specifies, and its 2016 footprint is fixed. If JLCPCB doesn't have it, consign it (buy it at Mouser or DigiKey and send it to JLCPCB), or wait for stock. Swapping it for an untested inductor isn't recommended: the RP2350 datasheet warns that the regulator is sensitive to the inductor choice.

## Before ordering

These are not verified, and some could make a board unusable:
1. **GNSS patch feed pin.** The datasheet doesn't dimension it. The footprint uses 1.75 mm from the patch centre, measured from the datasheet drawing, with a 1.3 mm hole because the pin diameter isn't given either. Measure a sample, or ask BAT Wireless. The value is `PATCH_FEED` in `lib/generate.py`.
2. **E22 footprint.** Pad positions come from the Ebyte manual's drawing (V1.5). The distance from the pads to the module edge isn't dimensioned, so the pads assume the castellations sit on the 14 mm edges. Print the board 1:1 and lay a module on it.
3. **LSM303AGR land pattern.** KiCad's generic `LGA-12_2x2mm_P0.5mm` matches the datasheet's package drawing (0.5 mm pitch, rows 1.5 mm apart). ST's TN0018 land pattern was not checked.
4. **Battery polarity.** J2 pin 1 is + (VBAT) and pin 2 is GND. JST-PH LiPo polarity isn't standardised, so check it against the batteries you'll use (e.g. the Adafruit packs from the prototype) and swap the two nets in `design.py` if needed.
5. **Inductor stock.** L1 (C42411119) was out of stock at LCSC; see the stock table.
6. **Stock and prices.** These are a snapshot (see above). JLCPCB's own stock counts are what matter.
7. **RP2350 core inductor polarity.** L1's dot must be on pad 1 (+1V1). Check it in JLCPCB's placement preview; see the [RP2350 layout checklist](#rp2350-layout-checklist).

## Bring-up

1. Before inserting the battery, measure between VBAT, +3V3 and GND for shorts.
2. Plug in USB with the switch off. The red LED should light while a battery is charging.
3. Switch on, then plug in USB with BOOTSEL held: the board should appear as `RP2350`. Or connect a debug probe to the C/D/G pads (SWCLK, SWDIO, GND) next to the patch.
4. Check, in order:
   - LEDs (GP17 high, then data on GP10);
   - I2C scan (0x19, 0x1E);
   - GPS (GP2 low, NMEA at 9600 baud);
   - E22 (BUSY low after reset; set DIO3 TCXO to 2.2 V and DIO2 as RF switch).
5. Calibrate the compass in its case, as for the prototype.

## Files and regenerating

| File | |
| --- | --- |
| `design.py` | The design: parts, connections (per pin), placement. Edit this. |
| `build.py` | Builds everything below from `design.py` |
| `lib/generate.py` | Generates `lib/`: E22 symbol and footprint, LSM303AGR symbol, GNSS patch footprint |
| `festival-stalker.kicad_pro/.kicad_sch/.kicad_pcb` | KiCad project (open in KiCad 10 to inspect or edit) |
| `jlcpcb/` | Fabrication outputs |
| `render-*.png` | 3D renders |

```bash
KPY=/Applications/KiCad/KiCad.app/Contents/Frameworks/Python.framework/Versions/Current/bin/python3
python3 pcb/lib/generate.py
$KPY pcb/build.py all       # sch, pcb, route, check, export, render
```

**Steps.** Each can run on its own:
- `sch`: schematic.
- `pcb`: place footprints, outline, planes and keep-outs.
- `route`: Freerouting autorouter, then ground pours.
- `finish`: reruns Freerouting on the routed board to complete leftover connections; fast.
- `fixvias`: applies the footprint fixes (0.2 mm thermal vias enlarged to 0.3 mm) to the routed board and moves any via out of an SMD pad, without rerouting.
- `import`: imports the last router session again without rerouting.
- `pours`: re-adds and refills the outer GND pours.
- `check`: KiCad ERC and DRC with schematic parity; fails on any error.
- `export`: Gerbers, drill, BOM and CPL.
- `render`: 3D renders.

**Routing tools.** Routing uses [Freerouting](https://github.com/freerouting/freerouting) 2.6.0 (`~/.local/share/freerouting/freerouting-2.6.0.jar`) and Java (`brew install openjdk`). The GPS feed line is pre-routed and locked. Freerouting 2.6 ignores KiCad's "no vias in SMD pads" setting, so `build.py` adds a via keep-out over every SMD pad to the router input and turns off its fanout stage.

**Rerunning.** Freerouting isn't deterministic: each run gives a different routing. Only rerun `route` when the placement or netlist changes, and check the result. If you edit the board by hand in KiCad, don't run `build.py pcb` or `route` afterwards: they rebuild the board from `design.py` and overwrite your edits.
