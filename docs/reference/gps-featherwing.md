# Ultimate GPS FeatherWing (Adafruit 3133)

Sources (read 2026-12-04):

- https://www.adafruit.com/product/3133
- https://learn.adafruit.com/adafruit-ultimate-gps-featherwing/pinouts

## Specs

- Chipset: MTK3333. It's currently sold with a PA1616D module; units bought in
  2018 may have an older module.
- UART, NMEA 0183, 9600 baud by default. Update rate 1–10 Hz.
- Tracks 33 satellites (searches 99).
- Current: ~29 mA tracking, ~35 mA navigating.
- Size: 22.9 × 51.2 × 6.7 mm, 8.8 g without the coin cell.
- Built-in patch antenna (left side) plus a uFL connector (right side) for an
  external active antenna (3 V).
- RTC backup with a CR1220 coin cell (not included).
- Price (2026-12): $24.95. In stock.

## Pins

- **Serial:** wired straight to the Feather's RX/TX header pins (GPS TX →
  Feather RX). On the Feather M0 that is `Serial1`. Jumpers on the back can
  be cut to use other pins instead (RX/TX pads next to the FIX LED).
- **Power:** from the Feather's 3V and GND pins.
- **EN:** a true power-disable line, pulled low (enabled) by default. Pull it
  high to turn the GPS off.
- **FIX:** an output, the same signal that drives the red FIX LED.
- **PPS:** a pulse-per-second output, ~3.3 V for 50–100 ms each second.
- **GPS reset:** pull low to reset. A jumper on the back can connect it to
  the Feather's reset.
- The page doesn't say whether EN, FIX and PPS reach Feather pins. They
  appear to be breakout pads only.
- The page doesn't say whether there is a prototyping area, or which side
  the coin-cell holder is on.

## Standby without a coin cell

Pulling EN high cuts the main supply. Without a coin cell, the GPS then loses
its RAM (ephemeris, time) and the next fix is a cold start. Instead, use the
MTK standby command `$PMTK161,0*28`, and wake the GPS by sending any byte. It
keeps its RAM, so the next fix is a hot start. Periodic mode (`PMTK225`) is
an alternative.

## Guides

- Main guide: https://learn.adafruit.com/adafruit-ultimate-gps-featherwing
