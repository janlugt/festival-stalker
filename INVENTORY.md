# Parts Inventory

Parts from an Adafruit order placed 2018-09-14 (14 line items, 22 pieces).
Specs and prices were taken from adafruit.com product pages on 2026-12-04. Some
products have been revised since 2018, so the part you have may be an older
revision; see the notes.

## Summary

| PID | Item | Qty | Paid (each) | Price now | Status now |
|-----|------|----:|-----:|-----:|------|
| [3178](https://www.adafruit.com/product/3178) | Feather M0 with RFM95 LoRa Radio, 900 MHz | 2 | $34.95 | $34.95 | In stock |
| [3458](https://www.adafruit.com/product/3458) | Feather 328P (ATmega328P 3.3V @ 8 MHz) | 1 | $12.50 | $14.50 | In stock |
| [3333](https://www.adafruit.com/product/3333) | Circuit Playground Express | 1 | free | $24.95 | In stock |
| [3133](https://www.adafruit.com/product/3133) | Ultimate GPS FeatherWing | 2 | $39.95 | $24.95 | In stock (now PA1616D) |
| [1247](https://www.adafruit.com/product/1247) | FLORA Accelerometer/Compass, LSM303 v1.0 | 2 | $14.95 | – | Discontinued |
| [1559](https://www.adafruit.com/product/1559) | Flora RGB Smart NeoPixel, sheet of 20 | 1 | $34.95 | $24.95 | In stock (now v3) |
| [1463](https://www.adafruit.com/product/1463) | NeoPixel Ring, 16 x 5050 RGB | 2 | $9.95 | $9.95 | In stock |
| [1333](https://www.adafruit.com/product/1333) | Membrane LED Keypad + extras | 3 | $2.95 | $2.95 | In stock |
| [258](https://www.adafruit.com/product/258) | LiPo Battery 3.7V 1200 mAh | 2 | $9.95 | $9.95 | Out of stock |
| [328](https://www.adafruit.com/product/328) | LiPo Battery 3.7V 2500 mAh | 1 | $14.95 | $14.95 | In stock |
| [641](https://www.adafruit.com/product/641) | Stainless Conductive Thread, 3-ply, 18 m | 1 | $6.95 | $9.95 | In stock |
| [1609](https://www.adafruit.com/product/1609) | Perma-Proto Half-size Breadboard PCB | 1 | free | $4.50 | Out of stock |
| [2940](https://www.adafruit.com/product/2940) | Short Female Headers for Feather (12 + 16 pin) | 2 | $1.50 | $1.50 | In stock |
| [3002](https://www.adafruit.com/product/3002) | Short Male Headers for Feather (12 + 16 pin) | 2 | $0.50 | $0.50 | In stock |

## Microcontrollers

### Feather M0 RFM95 LoRa, 900 MHz (PID 3178) × 2
- MCU: ATSAMD21G18 Cortex-M0, 48 MHz, 256 KB flash, 32 KB RAM, native USB, no EEPROM
- Radio: RFM95 (SX127x) LoRa, 868/915 MHz ISM, +5 to +20 dBm (up to 100 mW)
- Power: 3.3 V logic. 3.3 V regulator (500 mA peak). Built-in 100 mA LiPo charger.
- I/O: 20 GPIO, 10 analog in, 1 analog out (DAC), 8 PWM
- Guide: https://learn.adafruit.com/adafruit-feather-m0-radio-with-lora-radio-module
- LoRaWAN / TTN guide: https://learn.adafruit.com/the-things-network-for-feather

### Feather 328P (PID 3458) × 1
- MCU: ATmega328P @ 8 MHz, 32 KB flash, 2 KB RAM. CP2104 USB-serial chip.
- Power: 3.3 V logic. 3.3 V regulator (500 mA peak). Built-in 100 mA LiPo charger.
- I/O: 19 GPIO plus 2 analog-only pins, 8 analog in, 6 PWM. Hardware I2C and SPI. Use SoftwareSerial for UART devices.
- Size: 50.0 × 22.8 × 7.2 mm
- Guide: https://learn.adafruit.com/adafruit-feather-328p-atmega328-atmega328p

### Circuit Playground Express (PID 3333) × 1
- MCU: ATSAMD21 Cortex-M0 @ 48 MHz, 3.3 V, 2 MB SPI flash, micro-USB
- On board: 10 mini NeoPixels, LIS3DH accelerometer, temperature, light and sound (MEMS mic) sensors, IR TX/RX, speaker, 2 buttons, slide switch
- I/O: 7 capacitive touch pads, I2C, UART, 8 analog in, 1 analog out
- Size: ~50.6 mm diameter round board
- Guide: https://learn.adafruit.com/adafruit-circuit-playground-express

## Sensors & Modules

### Ultimate GPS FeatherWing (PID 3133) × 2
- Chipset: MTK3333. The board is now sold with a PA1616D module; a 2018 unit probably has an older module revision.
- Interface: UART, NMEA 0183, 9600 baud by default. Has PPS and EN pins.
- Specs: tracks 33 satellites (searches 99), 1–10 Hz updates, ~30 mA, built-in patch antenna plus uFL connector for an external antenna
- RTC backup needs a CR1220 coin cell (not included)
- Guide: https://learn.adafruit.com/adafruit-ultimate-gps-featherwing

### FLORA Accelerometer/Compass, LSM303 v1.0 (PID 1247) × 2
- Chip: LSM303DLHC, 3-axis accelerometer and magnetometer
- Interface: I2C (addresses 0x32 / 0x3C as listed on the page; 7-bit 0x19 / 0x1E)
- Size: 14 mm diameter sew-on round board. Wire to 3V, SDA, SCL, GND.
- Discontinued. The replacement is PID 4413 (LSM303AGR, STEMMA QT).
- Guide: https://learn.adafruit.com/flora-accelerometer

## LEDs & Input

### Flora RGB Smart NeoPixel, sheet of 20 (PID 1559) × 1
- You ordered v2 (WS2811-based). The current v3 uses SK6812.
- Single-wire NeoPixel protocol, 800 kHz, chainable
- 3.5–5.5 V (works dimmer at 3.3 V). About 18.5 mA per color channel, ~55 mA max per pixel.
- Each pixel is a 12.5 mm round sew-on board
- Guide: https://learn.adafruit.com/flora-rgb-smart-pixels

### NeoPixel Ring, 16 × 5050 RGB (PID 1463) × 2
- WS2812B or SK6812 LEDs, single-wire NeoPixel protocol, chainable
- 5 V nominal (4–7 V). Up to ~60 mA per LED at full white, so ~1 A per ring.
- Outer diameter 44.5 mm, inner diameter 31.7 mm
- Guide: https://learn.adafruit.com/adafruit-neopixel-uberguide

### Membrane LED Keypad + extras (PID 1333) × 3
- One membrane switch with a red SMD LED. Adhesive back, can also be sewn.
- 19 × 35 mm keypad on a 350 mm flex cable ending in a 0.1" pitch connector
- Guide: https://learn.adafruit.com/costume-triggers-and-switches

## Power

### LiPo 3.7 V 1200 mAh (PID 258) × 2
- ~4.5 Wh. 34 × 62 × 5 mm, 23 g. JST-PH 2-pin connector.
- Has a protection circuit. Charge at up to 500 mA. No thermistor.

### LiPo 3.7 V 2500 mAh (PID 328) × 1
- ~10 Wh. 50 × 60 × 7.3 mm, 50 g. JST-PH 2-pin connector.
- Has a protection circuit. Charge at up to 1.2 A (500 mA is a good USB rate). No thermistor.

The chargers built into the Feathers run at 100 mA, so a full charge takes
roughly 12 h for the 1200 mAh pack and roughly 25 h for the 2500 mAh pack.

## Prototyping & Wiring

### Stainless Conductive Thread, 3-ply, 18 m (PID 641) × 1
- 316L stainless steel, ~0.25 mm thick, ~10 Ω per foot. Washable.
- Guide: https://learn.adafruit.com/conductive-thread

### Perma-Proto Half-size Breadboard PCB (PID 1609) × 1
- Same layout as a half-size breadboard: 30 rows plus 4 power rails. 51 × 81 mm.

### Short Female Headers for Feather (PID 2940) × 2 sets
- One 12-pin and one 16-pin header per set. 5.0 mm tall (standard headers are 8.5 mm).

### Short Male Headers for Feather (PID 3002) × 2 sets
- One 12-pin and one 16-pin header per set. Made to mate with PID 2940 for low-profile stacking.
