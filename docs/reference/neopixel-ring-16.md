# NeoPixel Ring 16 × 5050 RGB (Adafruit 1463)

Sources (read 2026-12-04):

- https://www.adafruit.com/product/1463
- https://learn.adafruit.com/adafruit-neopixel-uberguide/basic-connections
- https://learn.adafruit.com/adafruit-neopixel-uberguide/best-practices

## Specs

- 16 individually addressable RGB LEDs, WS2812B or SK6812 (either can ship).
- Single-wire data line at 800 kHz, chainable through data out.
- Power: 5 V DC nominal, 4–7 V works.
- ~18 mA constant-current drive per color channel. Full white is ~60 mA per
  LED, ~1 A for the whole ring.
- Size: outer diameter 44.5 mm, inner diameter 31.7 mm, 6.7 mm thick, 3 g.
- Since 2014 it has extra power and ground breakout pads.
- The pad labels on the back are not given in the text. Check the silkscreen.
- Needs a real-time MCU for the timing: fine on the SAMD21 and the RP2040
  (PIO), not on Linux boards.
- Price (2026-12): $9.95. In stock.

## Best practices (Überguide)

- Put a 300–500 Ω resistor in the data line, at the end closest to the
  NeoPixels.
- Put a 500–1000 µF capacitor, 6.3 V or higher, across + and – at the
  NeoPixels.
- With a 3.3 V controller and a 5 V supply, the guide recommends a level
  shifter (74AHCT125 or 74HCT245). Powering the ring from a 3.7–4.2 V LiPo
  avoids needing one.
- From a Feather or Flora on LiPo: + to the VBAT/BAT pad, GND to GND, data
  to a GPIO.

## Guides

- Primary: https://learn.adafruit.com/adafruit-neopixel-uberguide
