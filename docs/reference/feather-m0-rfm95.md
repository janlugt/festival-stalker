# Feather M0 RFM95 LoRa (Adafruit 3178)

Sources (read 2026-12-04):

- https://www.adafruit.com/product/3178
- https://learn.adafruit.com/adafruit-feather-m0-radio-with-lora-radio-module/pinouts
- https://learn.adafruit.com/adafruit-feather/feather-specification
- Pinout PDF (not read): https://github.com/adafruit/Adafruit-Feather-M0-RFM-LoRa-PCB

## Specs

- MCU: ATSAMD21G18, ARM Cortex-M0+, 48 MHz, 256 KB flash, 32 KB RAM, no
  EEPROM, native USB.
- Logic and power are 3.3 V. The 3.3 V regulator supplies 500 mA peak.
- Built-in LiPo charger at 100 mA, with a status LED. JST-PH battery connector.
- I/O: 20 GPIO, 10 analog inputs, 1 analog output (DAC), 8 PWM.
- Radio: RFM95 (SX127x-based) LoRa at 868/915 MHz ISM (selected in
  software), +5 to +20 dBm (up to 100 mW).
- Price (2026-12): $34.95. In stock.

## Pins used on the board

| Pin | Use | Notes |
| --- | --- | --- |
| 8 | RFM95 CS | Not on the headers. |
| 3 | RFM95 IRQ (DIO0) | Not on the headers. |
| 4 | RFM95 reset | Not on the headers. Different from the board's RST pin. |
| 9 / A7 | Battery voltage divider | Reads half the battery voltage, ~2 V. |
| 13 | Red LED next to USB | |
| — | RFM95 IO1, IO2, IO3, IO5 | Breakout pads. Their location is not given in the text. |

All logic is 3.3 V.

## Header pinout (Feather standard)

From the Feather specification, with USB at one end. The 16-pin header is on
one long edge and the 12-pin header on the other, 0.8" apart. The 12-pin
header lines up with the far (non-USB) end. The 4 empty positions at the USB
end are where the JST battery connector sits.

| Position from USB end | 16-pin header | 12-pin header |
| --: | --- | --- |
| 1 | RST | — |
| 2 | 3V | — |
| 3 | AREF | — |
| 4 | GND | — |
| 5 | A0 | BAT |
| 6 | A1 | EN |
| 7 | A2 | USB |
| 8 | A3 | 13 |
| 9 | A4 | 12 |
| 10 | A5 | 11 |
| 11 | SCK | 10 |
| 12 | MOSI | 9 |
| 13 | MISO | 6 |
| 14 | RX (0) | 5 |
| 15 | TX (1) | SCL (21) |
| 16 | free pin (`*`) | SDA (20) |

The spec says the free pin "has no consistent functionality" across
Feathers. Its use on the M0 is not stated.

## Guides

- Downloads (EagleCAD, Fritzing, datasheets): https://learn.adafruit.com/adafruit-feather-m0-radio-with-lora-radio-module/downloads
- LoRaWAN / TTN with Feather: https://learn.adafruit.com/the-things-network-for-feather
- All guides: https://learn.adafruit.com/products/3178/guides
- Certification PDFs: https://cdn-shop.adafruit.com/product-files/3178/ (`3178_authorization.pdf`, `3178_testreport.pdf`, `3178_compliance_report.pdf`, `3178_exposure_report.pdf`, `3178_model_declaration.pdf`, `3178_RFM95C_diagram.pdf`)
