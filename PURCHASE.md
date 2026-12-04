# Purchase list

Everything that still needs to be bought, beyond what is in
[INVENTORY.md](INVENTORY.md). Quantities are for the **two prototype
trackers**, with some spares where parts are cheap.

## Prototype: required

| Qty | Part | Spec | Used for |
| --: | --- | --- | --- |
| 4 | Resistor 470 Ω | 1/4 W through-hole (anything from 300–500 Ω works) | In series with each ring's data line, at the ring end. 2 spares. |
| 2 | Electrolytic capacitor 470 µF | ≥ 6.3 V (10 V or 16 V is fine), radial, small (e.g. 8 × 12 mm) | Across each ring's PWR/GND pads. |
| 1 | Solid-core wire | ~0.5–0.8 mm (22–24 AWG) | Antennas: 82 mm per tracker. Any solid-core hookup wire works. |
| 1 set | Stranded hookup wire | 26–28 AWG, several colors (red, black, orange, green, blue, yellow) | Flying wires to the ring and compass. |
| 1 set | Heat shrink tubing | 1.5–3 mm | Insulating the joints on the header pins. |

## Prototype: recommended

| Qty | Part | Spec | Used for |
| --: | --- | --- | --- |
| 4 | Resistor 4.7 kΩ | 1/4 W through-hole | I²C pull-ups (SDA, SCL), only if the LSM303 isn't found without them. |
| 2 | Small slide switch | SPDT, 0.1" pitch | In each ring's PWR wire. Turns the ring off to measure real standby current (a dark ring still draws ~10–16 mA). |
| 1 | Multimeter with a mA range, or a USB power meter | | Measuring current per mode for the power budget. Skip if you have one. |
| 2 | Micro-USB data cable | | Programming and charging. Skip if you have them. |

Not needed: CR1220 coin cells. The GPS uses standby mode instead (see
[docs/hardware.md](docs/hardware.md)).

## Later: Rust development kit (optional, not needed yet)

To start the Rust/Embassy firmware before the custom PCB exists, using parts
close to the final design:

| Qty | Part | Notes |
| --: | --- | --- |
| 2 | Raspberry Pi Pico 2 (RP2350) | The final MCU family. `embassy-rp`. |
| 2 | SX1262 LoRa module for 868 MHz (e.g. a Pico LoRa hat or an SX1262 breakout) | The final radio. `lora-phy` has a Pico example. |
| 2 | LSM303AGR breakout (Adafruit 4413), or LIS2DH12 + LIS2MDL breakouts | Accelerometer with interrupt pins plus magnetometer. Check Rust driver support first. |

The GPS wings and NeoPixel rings from the prototype can be reused with these.

## Final product

The boards are ordered fully assembled from JLCPCB (see
[pcb/README.md](pcb/README.md) for the files and a cost estimate). Bought
separately, per tracker:

| Qty | Part | Notes |
| --: | --- | --- |
| 1 | 868 MHz flexible antenna with U.FL/IPEX cable, Molex 211140-0100 (LCSC C3285486) | Plugs into the E22 module. About $2.60; LCSC stock was low (15). |
| 1 | LiPo, 3.7 V, about 1000 mAh, JST-PH 2-pin, with protection circuit, at most 35 × 52 × 6.5 mm (e.g. 603450) | Check the polarity against the board (pin 1 = +). The case fits nothing bigger. |
| 1 | 3D-printed case: [case/](case/README.md) | Filament: the tracker's colour (PLA or PETG) and translucent PETG/PLA for the ring. |

The first batch is 5 trackers.
