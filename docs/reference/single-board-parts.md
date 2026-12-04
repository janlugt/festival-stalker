# Single-board parts

Notes from manufacturer datasheets for the parts on the integrated board
([pcb/](../../pcb/README.md)), read 2026-12-04. Stock and prices are in
the PCB README.

## Ebyte E22-900M22S (LoRa, SX1262)

Source: E22-M series user manual V1.5 (2026-09-18), section 3.2,
https://www.cdebyte.com/products/E22-900M22S (Downloads tab).

- **Module:** 14 × 20 × 3 mm, 850–930 MHz, 22 dBm. 32 MHz TCXO powered by the SX1262's DIO3; the firmware must configure DIO3 as TCXO supply, 2.2 V.
- **Supply:** 1.8–3.7 V per the manual; LCSC lists 2.5–3.7 V.
- **Pins:** 22 castellated pads, 11 per 20 mm side, 1.27 mm pitch.
  - Seen from the top, pin 1 is at the bottom right and numbering runs counter-clockwise. Pins 1–3 and 20–22 are at the bottom (3-pad groups); there is a 5.57 mm gap, then 4–11 and 12–19.
  - Pin 12 is 2.00 mm from the top edge, and pin 22 is 1.00 mm from the bottom edge.
  - The pad-to-outline distance across the 14 mm width is not dimensioned.

| Pin | Name | Pin | Name |
| --- | --- | --- | --- |
| 1–5 | GND | 14 | BUSY |
| 6 | RXEN (high = RX switch) | 15 | NRST (active low) |
| 7 | TXEN (high = TX switch; to an MCU pin or DIO2) | 16 | MISO |
| 8 | DIO2 | 17 | MOSI |
| 9 | VCC | 18 | SCK |
| 10–12 | GND | 19 | NSS |
| 13 | DIO1 | 20, 22 | GND |
| | | 21 | ANT (50 Ω stamp pad) |

- **Antenna:** IPEX connector on top, in the corner by pins 20–22.
- **TXEN tied to DIO2:** enable DIO2 RF-switch control in software (SetDio2AsRfSwitchCtrl).
- **Different modules, don't confuse:**
  - The E22-900MM22S (10 × 10 mm) has a different pinout.
  - The M30S and M33S use pin 10 as a second VCC.

## u-blox MAX-M10S (GPS)

Sources: data sheet UBX-20035208 R08, integration manual UBX-20053088 R05.

| Pin | Name | Pin | Name |
| --- | --- | --- | --- |
| 1 | GND | 10 | GND |
| 2 | TXD | 11 | RF_IN |
| 3 | RXD | 12 | GND |
| 4 | TIMEPULSE | 13 | LNA_EN (output, leave open) |
| 5 | EXTINT | 14 | VCC_RF (output) |
| 6 | V_BCKP | 15 | VIO_SEL (open = 3.3 V, GND = 1.8 V) |
| 7 | V_IO | 16 | SDA |
| 8 | VCC | 17 | SCL |
| 9 | RESET_N (open; internal pull-up, no capacitor) | 18 | SAFEBOOT_N (open) |

- **Supplies:**
  - VCC and V_IO must both be present for operation. In 3 V designs they may be switched off together, with V_BCKP held up, for hardware backup mode.
  - With them off, don't drive the PIOs, including RXD.
  - V_IO ramp: 25–35000 µs/V.
- **Startup:** nothing may pull TIMEPULSE low at startup, because it is tied to SAFEBOOT_N through 1 kΩ.
- **Current:** tracking 7.5–10 mA; backup (V_BCKP) about 28 µA; hot start 1 s.
- **RF:** LNA and SAW filter built in; a passive antenna connects directly via 50 Ω.
- **Interfaces:** default UART 9600 baud 8N1, NMEA. I²C address 0x42.

## ST LSM303AGR (accelerometer + magnetometer)

Source: datasheet DocID027765 Rev 11, https://www.st.com/resource/en/datasheet/lsm303agr.pdf

| Pin | Name | Pin | Name |
| --- | --- | --- | --- |
| 1 | SCL | 7 | INT_MAG/DRDY |
| 2 | CS_XL (high = I²C) | 8 | GND |
| 3 | CS_MAG (high = I²C) | 9 | VDD |
| 4 | SDA | 10 | VDD_IO |
| 5 | C1: 220 nF to GND, low ESR, close to pins 5/6 | 11 | INT_2_XL |
| 6 | GND | 12 | INT_1_XL |

- **I²C addresses:** accelerometer 0x19, magnetometer 0x1E, both fixed. External pull-ups to VDD_IO.
- **Decoupling:** 100 nF + 10 µF on VDD, 100 nF on VDD_IO.
- **Package:** LGA-12 2 × 2 × 1 mm, 0.5 mm pitch, pad rows 1.5 mm apart. Land pattern in TN0018 (not read).
- **Rust:** `lsm303agr` crate, the driver used on the micro:bit v2.

## Richtek RT9080-33GJ5 (3.3 V LDO)

Source: DS9080-09, https://www.richtek.com/assets/product_file/RT9080/DS9080-09.pdf

- **Pins:** 1 VIN, 2 GND, 3 EN, 4 NC, 5 VOUT (TSOT-23-5).
- **EN:** active high (on above 0.9 V, off below 0.4 V). It must not float, and it may be tied to VIN. In shutdown, VOUT is discharged through ~80 Ω.
- **Capacitors:** ≥ 1 µF in and out (≥ 0.7 µF effective).
- **Specs:** 2 µA quiescent, 600 mA.

## TP4054 (LiPo charger)

Source: Top Power ASIC datasheet, https://www.lcsc.com/datasheet/C32574.pdf (Chinese).

- **Pins:** 1 CHRG, 2 GND, 3 BAT, 4 VCC, 5 PROG (SOT-23-5). This is the same pinout as the MCP73831.
- **PROG resistor:**
  - Above 0.15 A: R = (1000 / I) × (1.2 − 4/3 · I).
  - Up to 0.15 A: R = 1000 / I.
  - Examples: 2 kΩ ≈ 360 mA, 2.5 kΩ ≈ 313 mA, 10 kΩ = 100 mA.
  - PROG floating = charger off.
- **CHRG** is open-drain:
  - strong low while charging;
  - weak 20 µA pull-down when done;
  - high-Z with no input.

## Shou Han MSK12C02 (slide switch)

Source: https://www.lcsc.com/datasheet/C431540.pdf

- **Switch:** SPDT, 12 V / 50 mA, so it switches an enable line, not battery current. Pin 2 is the common.
- **Footprint:** KiCad's `SW_SPDT_Shouhan_MSK12C02` matches the datasheet.

## BAT Wireless BWGNSCNX18-18W4 (GNSS patch)

Source: datasheet August-21-2025-A01, https://www.lcsc.com/datasheet/C784395.pdf

- **Antenna:** passive ceramic patch, 18 × 18 × 4 mm, 1575/1561 MHz, RHCP, VSWR < 2, gain about 1 dBi (0.65 dBi measured).
- **Not dimensioned:**
  - The feed-pin offset, which measures about 1.75 mm from centre on the drawing.
  - The pin diameter.
  - The ground plane the specs assume.
- **Pin:** sticks out about 1.5 mm below the patch.
