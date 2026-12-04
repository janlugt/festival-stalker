# FLORA LSM303 accelerometer/compass v1.0 (Adafruit 1247)

Sources (read 2026-12-04):

- https://www.adafruit.com/product/1247
- https://learn.adafruit.com/flora-accelerometer
- https://learn.adafruit.com/flora-accelerometer/wiring-with-conductive-thread

## Specs

- Chip: LSM303DLHC, a 3-axis accelerometer plus a 3-axis magnetometer.
- I²C. The product page lists the addresses as 0x32 / 0x3C (8-bit write
  addresses). As 7-bit addresses these are 0x19 (accelerometer) and 0x1E
  (magnetometer).
- Round sew-on board, 14 mm diameter, 1.8 mm thick.
- Pads: 3V, SDA, SCL, GND. The exact positions on the board are only shown
  in images.
- No interrupt pins are broken out, so the prototype has to poll the
  accelerometer.
- Discontinued. Adafruit's replacement is PID 4413 (LSM303AGR, STEMMA QT).
- The pages don't say whether the board has SDA/SCL pull-ups.

## Guides

- https://learn.adafruit.com/flora-accelerometer
