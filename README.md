# Festival Stalker

Small handheld trackers for a group of friends at a festival. Each tracker has
an LED ring that points toward every other tracker in the group. A lit LED
shows the direction and its brightness shows roughly how far away that friend
is. The trackers need no phones, cell coverage or Wi-Fi: they share GPS
positions with each other over LoRa radio.

The tracker hangs on a lanyard most of the time. You pick it up and hold it
flat when you want to find your friends.

## Goals

- **Group size:** 5 trackers in the first batch of the integrated board.
- **Battery:** a full festival weekend (~60 h) without charging.
- **Region:** EU, 868 MHz ISM band.
- **Firmware:** Arduino/C++ (PlatformIO) for the prototype on the Feather
  M0s. Rust with [Embassy](https://embassy.dev) for the final product on a
  Raspberry Pi RP2350/RP2040 chip.
- **Storage:** the trackers sit in a drawer most of the year. A slow first
  GPS fix at the start of a festival is fine, as long as later fixes are
  fast.
- **No encryption:** position packets are sent in the clear.
- Each tracker gets its own colored case, and its LED color on the other
  trackers matches that case.

## How it works

```
   GPS ──► own position ─┐
                          ├─► bearing + distance to each peer ──► LED index + brightness
 LoRa ◄─► peer table ─────┘                 ▲
                                            │
              compass + accelerometer ──► heading, tilt, motion
                                         (orients the display, decides when
                                          it is on and how often to send)
```

1. **Locate.** The GPS module gives the tracker its own position and an
   accurate UTC time.
2. **Share.** Each tracker periodically broadcasts a LoRa packet with its own
   position plus the positions it has heard from other trackers, each with a
   last-seen time. This gossip/relay means a friend who is out of direct
   radio range can still show up, with older data, through someone in
   between.
3. **Compute.** For each known peer, the tracker works out the bearing and
   distance from its own position. At festival distances (< a few km) a flat
   equirectangular approximation is accurate enough.
4. **Orient.** The tilt-compensated compass gives the tracker's heading, so
   `relative angle = bearing − heading`, which is then mapped to the nearest
   LED: one of 16 (22.5° apart) on the prototype's NeoPixel ring, one of 29
   (about 11° apart) on the single board.
5. **Display.** The LED at that angle lights up in the peer's color, brighter
   when closer. A peer within the **proximity threshold** (configurable,
   default 50 m) blinks. Stale peers fade out.

## Operating modes

The accelerometer drives everything. The display only matters while someone
is looking at it, and position updates only matter while someone is moving.

| Mode | Detected by | LED ring | GPS | Radio |
|---|---|---|---|---|
| **Viewing** | Held roughly flat (on below 25° tilt, off above 30°) | On | Continuous, 1 Hz | Like carried |
| **Carried** | Hanging/tilted and moving | Off | Duty-cycled, one fix every ~30–60 s | Send every 60 s, listen in peer slots |
| **Stationary** | No motion for a few minutes | Off | Standby/backup (keeps hot-start data) | Send rarely (e.g. every 5 min), listen briefly |

**High accuracy: shake to find your friends.** At 10–50 m, a minute-old
position is wrong by a large angle. Keeping the GPS on whenever trackers are
that close would drain friends who walk together, so it is on request:
shake the tracker sideways a few times while holding it flat. The ring
pulses twice, and for 3 minutes every tracker within 100 m keeps its GPS on
and sends every 10 s, whatever its mode. Shaking again restarts the 3
minutes. Fresh positions from the others arrive within about 5–15 s (GPS
wake-up plus their next send slot). Nothing else raises the rates: looking
at the ring only keeps your own GPS on.

**GPS search.** After a while indoors the receiver needs fresh orbit data,
which takes longer than a short wake-up window. If a window ends without a
fix, the next one searches for up to 5 minutes.

Switching modes:

- Picking the tracker up switches immediately to **Viewing**. The GPS kept
  its satellite data and time in standby/backup, so a hot start takes ~1–5 s.
  Meanwhile the display shows the last known positions, with stale peers
  dimmed.
- **GPS fix times:**
  - First power-on after months in a drawer: a cold start, ~30 s or more
    with open sky. That's acceptable.
  - During the festival: the GPS never loses power completely, so every fix
    after the first is a hot start.

## Hardware

### Prototype (per tracker)

The current parts are enough for **two complete prototype trackers**. See
[INVENTORY.md](INVENTORY.md) for full specs.

| Function | Part | Adafruit PID | Connection |
|---|---|---|---|
| MCU + LoRa | Feather M0 RFM95 LoRa (SAMD21 + SX1276) | 3178 | — (RFM95 on SPI, CS 8, RST 4, IRQ 3) |
| GPS | Ultimate GPS FeatherWing (MTK3333) | 3133 | `Serial1` (pins 0/1), stacked with short headers 2940/3002 |
| Compass + accel | FLORA LSM303DLHC | 1247 | I2C (SDA 20, SCL 21), 3V, GND |
| Display | NeoPixel Ring 16 × RGB | 1463 | Data on pin 6, power from `BAT` |
| Power | LiPo 3.7 V 1200 mAh / 2500 mAh | 258 / 328 | JST-PH on the Feather; voltage readable on A7 |

No extra parts are needed for the prototype. The GPS wings run without a
coin cell (see the GPS note below).

Wiring notes:

- **Power the LED ring from `BAT`, not `USB`.** The ring's data input wants
  ~0.7 × its supply voltage. From a 3.7–4.2 V battery, 3.3 V data works
  reliably. From 5 V USB it is marginal. Add a ~300–500 Ω resistor in series
  with the data line and a ~500–1000 µF capacitor across the ring's power.
  Switch the ring's power with a MOSFET so it draws nothing when off; idle
  NeoPixels still draw ~1 mA each.
- **Mount the compass flat and away from magnetic or current-carrying
  parts:** the battery, the LoRa antenna and the LED power wiring.
- **GPS power saving without a coin cell:** don't use the wing's `EN` pin to
  save power. Pulling `EN` low cuts the main supply, and without a coin cell
  the GPS forgets its satellite data. Instead, put the MTK3333 in standby
  with a PMTK command (`$PMTK161,0*28`) and wake it by sending any byte over
  the UART. Its RAM is kept, so the next fix is a hot start. The periodic
  mode (`PMTK225`) is an alternative to test.
- **The FLORA LSM303 has no interrupt pins,** so the prototype polls the
  accelerometer. The final board should use an accelerometer with a
  wake-on-motion interrupt.
- **The LoRa antenna:** solder a quarter-wave wire antenna, 8.2 cm for 868 MHz.

### Final product

One custom PCB per tracker with everything integrated, in a colored case.
The first version is designed: see [pcb/README.md](pcb/README.md) for the
circuit, GPIO map, order files and a cost estimate (about $59 per tracker
for 5, before shipping and VAT). The 3D-printed case is in
[case/](case/README.md): a coloured body and cap with a translucent ring
over the LEDs, holding the board, a LiPo and the LoRa flex antenna.

**Rule for choosing parts:** the final firmware is Rust + Embassy, so every
part needs either an existing `no_std` Rust driver (ideally one using
`embedded-hal(-async)` 1.0) or a register interface simple enough to drive
directly. This matters more than small differences in specs.

- **MCU: RP2350A** running `embassy-rp`, which Embassy maintains officially.
  It has better low-power modes than the RP2040, which matters for the
  weekend battery target. Its PIO drives the LEDs (`embassy-rp` has a PIO
  WS2812 driver).
- **LoRa: Ebyte E22-900M22S** (SX1262 with TCXO) and an external flexible
  antenna on its IPEX connector. It receives at ~5 mA instead of the SX1276's
  ~12 mA, and `lora-phy` supports it.
- **GPS: u-blox MAX-M10S** (~7.5–10 mA tracking) with an 18 mm ceramic patch
  on the board.
  - **No coin cell:** an always-on 1 µA regulator off the LiPo feeds the
    module's backup supply, even with the power switch off. The GPS keeps its
    time and satellite data, so fixes after switching on are hot starts.
  - Talk to it over UART with NMEA (parsed with a crate such as `nmea`), so
    no vendor-specific driver is needed.
- **Motion and compass: LSM303AGR**, a single-chip accelerometer +
  magnetometer and the successor of the discontinued LSM303DLHC. Its
  accelerometer interrupts are wired to the MCU, so a motion or tilt
  interrupt can wake it from sleep. Mature `lsm303agr` crate.
- **LEDs:** 16 × WS2812B-2020 around the board edge, behind a diffuser in the
  case, with a switch on the whole LED rail.
- **Power:** TP4054 LiPo charger on USB-C, an RT9080 3.3 V regulator (2 µA)
  enabled by a slide switch, and battery- and USB-voltage measurement.

## Radio protocol

As implemented in the prototype (`firmware-proto/lib/core/protocol.h`,
`schedule.h`). The Rust firmware must speak the same protocol.

**Band:** use the **869.40–869.65 MHz** sub-band (centered on 869.525 MHz).
Under ETSI EN 300 220 it allows a **10% duty cycle** and up to 500 mW ERP. The
general 868.0–868.6 MHz sub-band only allows 1%. The SX1276 can transmit at
up to +20 dBm (100 mW).

**Packet:**

```
header:    'F' 'S' | version(1) = 2 | sender id(1) | flags(1) | positions(1)
positions: id(1) | lat i32 LE 1e-7°(4) | lon i32 LE 1e-7°(4) | age s u16 LE(2)   × positions
batteries: id(1) | level(1) | age s u16 LE(2)                     × 0..8, to the end
flags:     0x01 viewing | 0x02 low battery | 0x04 no fix | 0x08 high accuracy requested
level:     battery voltage = 2.50 V + level × 10 mV (2.50–5.05 V)
```

The header is 6 bytes, each position 11 and each battery report 4. A packet
about 5 trackers is 6 + 5 × 11 + 5 × 4 = **81 bytes** (126 bytes for the
maximum of 8 IDs).

- The sender's own entries come first in both lists, with the age of its
  last fix and of its last battery reading.
- A sender without a fix sets flag 0x04 and sends no position of its own,
  but still sends its battery level.
- Battery reports are relayed like positions, so every tracker learns which
  ones are almost empty, even those out of direct range. The `'F' 'S'` magic plus sync
word 0x12 keep out other LoRa traffic, such as Meshtastic, which also uses
869.525 MHz in the EU (sync word 0x2B).

Radio settings: 869.525 MHz, SF9, BW 125 kHz, CR 4/5, preamble 8, CRC on,
17 dBm.

**Airtime** at BW 125 kHz, CR 4/5, 81 bytes (5 trackers):

| SF | Airtime | Minimum interval at 10% | Minimum interval at 1% |
|---|---|---|---|
| SF7 | ~0.14 s | ~1.4 s | ~14 s |
| SF9 | ~0.47 s | ~4.7 s | ~47 s |
| SF10 | ~0.86 s | ~8.6 s | ~86 s |

The battery reports add about a quarter to the airtime (0.37 s at SF9
without them).

SF9 is a reasonable starting point: it gives good range in a crowd, and the
10% sub-band leaves plenty of room for it.

**Time slots:** GPS gives every tracker the same UTC clock.

- The base cycle is 10 s, with 8 slots of 1.25 s.
- Tracker `i` starts sending 150 ms into slot `i`, counted from UTC
  midnight.
- Trackers send every 6th cycle (once a minute), stationary ones every
  30th (every 5 minutes), and every cycle in high accuracy mode.
- Slower modes use the same slot, so trackers in different modes never
  collide.
- A shaken tracker sets the high-accuracy flag for 3 minutes. Every
  tracker within 100 m of it (or at an unknown distance) that hears the
  flag sends every cycle with its GPS on, until 30 s after the last
  packet with the flag.

A tracker without GPS time sends at random times instead (ALOHA). Later,
for power, the radio should sleep between slots and only listen in the
other trackers' slots; the prototype listens continuously.

**Merging:** when a packet comes in, keep whichever entry for each tracker
is newest (lowest `age` after adjusting for when it was received). Positions
and battery reports are merged separately, each by its own age. Never let a
relayed entry overwrite your own position or battery. Drop entries older
than ~30 min.

## Compass

- When held in the hand the tracker won't be perfectly level, so the heading
  is **tilt-compensated** using the accelerometer.
- The magnetometer needs **hard- and soft-iron calibration** once it is
  mounted (rotate the device through all orientations and record the
  min/max). Store the result in flash.
- GPS bearings are relative to true north, but the compass points to
  magnetic north. Correct for magnetic declination, which is roughly 1–3° E
  in Western Europe and can be configured.
- Light low-pass filtering keeps the LEDs from jittering. The LED spacing
  (22.5° on the prototype, about 11° on the single board) hides most of the
  noise anyway.

## Display

- One LED covers 22.5° on the prototype and about 11° on the single board,
  so peers a little apart in direction still get their own LEDs there. When
  two peers land on the same LED, alternate between their colors.
- Distance → brightness on a roughly logarithmic scale, e.g. full brightness
  at 50 m and dimmest at 1 km or more.
- Within the proximity threshold (default 50 m), the peer's LED blinks.
- When a peer's battery is low (below 3.5 V, roughly the last 10–15%), its
  LED flicks off twice every 2 s, so others know it may disappear soon.
- When a peer goes stale (no update in a few minutes), its LED fades.
  Eventually it is hidden.
- At startup, while the tracker has no GPS fix, or when its own fix is
  older than 2 minutes, show a status animation instead of peers: directions
  from an old own position are unreliable.
- Keep overall brightness low. All LEDs at full white draw about 1 A (16
  NeoPixels on the prototype, or 29 smaller LEDs at about 36 mA each on the
  single board).

## Power budget (rough)

Estimated current per mode for the prototype hardware (SAMD21, MTK3333,
SX1276):

| Mode | MCU | GPS | Radio (avg) | LEDs | Total |
|---|---|---|---|---|---|
| Viewing | ~10 mA | ~30 mA | ~10 mA | ~20 mA | **~70 mA** |
| Carried (GPS duty-cycled) | ~2 mA | ~5 mA | ~2 mA | 0 | **~9 mA** |
| Stationary | ~1 mA | ~0.5 mA (standby, verify) | ~0.5 mA | 0 | **~2 mA** |

Example weekend of 60 h: 4 h viewing, 30 h carried, 26 h stationary
(sleeping, at the campsite):

`4 × 70 + 30 × 9 + 26 × 2 ≈ 600 mAh`, which fits in the 1200 mAh battery
with margin. **Without** duty-cycling the GPS while carried, it is ~1.5 Ah,
which needs the 2500 mAh pack. So GPS duty cycling and motion detection are
what make the weekend target possible.

These numbers are estimates. Measuring the real current draw is part of the
roadmap.

## Firmware

**Prototype:** Arduino/C++ with PlatformIO on the Feather M0s, in
[firmware-proto/](firmware-proto/README.md).
- **Libraries:** arduino-LoRa (sandeepmistry/LoRa), TinyGPSPlus,
  Adafruit_NeoPixel and FlashStorage, plus our own small LSM303DLHC driver.
- **Goal:** prove the protocol, the modes and the display behavior, and
  measure the real current draw.
- **Porting to Rust:** all logic is plain, Arduino-free C++ in `lib/core`
  (one module per concern, with native tests), so it ports to Rust
  module by module.

**Final product:** the target stack is **Rust + Embassy** (`embassy-executor`, `embassy-time`,
`embassy-sync`) with [`lora-phy`](https://github.com/lora-rs/lora-rs) for
the radio in LoRa point-to-point mode.

| Platform | Embassy support | Notes |
|---|---|---|
| RP2040 / RP2350 (`embassy-rp`) | Official, first-class | `lora-phy` has an RP Pico example. This is the final-product target. |
| SAMD21 / Feather M0 (`atsamd-hal`) | Not an official Embassy HAL | `atsamd-hal` has async SPI/I2C/UART/EIC and works with `embassy-executor`, but has no `embassy-time` driver. There is no SX1276 example for SAMD21, so the radio glue would have to be written by hand. |

The packet format and protocol rules in this README are the contract
between the two implementations. Keep them up to date as the prototype
changes them.

## Roadmap

1. **Set up the PlatformIO project** for the Feather M0. Done: the core
   logic, the tracker firmware and the bring-up sketches are written and
   build; the core logic is tested natively. Not yet run on hardware.
2. **Bring-up:** get each module working on its own: GPS fix over UART,
   LSM303 heading and tilt, LED ring, LoRa ping-pong between two boards.
3. **Single-tracker logic:** bearing/distance maths, tilt-compensated
   heading, calibration, showing a hard-coded target on the ring.
4. **Two-tracker PoC:** exchange positions over LoRa and point at each other.
   Field-test the range and compass accuracy.
5. **Modes and power:** motion and orientation detection, GPS duty cycling,
   radio time slots, LED power switching. Measure the real current draw.
6. **Multi-peer:** peer table, gossip merging, stale handling. Test with
   5 nodes (simulated peers if there is not enough hardware).
7. **Integrated design:** schematic and PCB (RP2350 + SX1262 + GPS + IMU +
   LEDs + charger), then the case. First versions generated and checked
   (PCB with a cost estimate in [pcb/](pcb/README.md), case in
   [case/](case/README.md)); not ordered or printed yet.
8. **Phone page:** a web page for Android (Chrome, WebUSB) that connects to
   a tracker over USB-C to show its status, change settings, update the
   firmware and show a map of the trackers it knows. Planned in
   [docs/web-app.md](docs/web-app.md); the board supports it as it is.

## Project layout

- [INVENTORY.md](INVENTORY.md): parts on hand, with specs and links
- [docs/hardware.md](docs/hardware.md): prototype BOM, wiring diagrams,
  assembly and bring-up checklist (drawings generated by `docs/wiring.py`)
- [docs/web-app.md](docs/web-app.md): plan for the Android phone page
- [web/](web/README.md): Web Serial debug console for the trackers (hosted on GitHub Pages)
  (WebUSB): USB protocol, firmware updates, offline map
- [docs/reference/](docs/reference/): notes from datasheets, product pages
  and guides
- [PURCHASE.md](PURCHASE.md): what still needs to be bought
- [firmware-proto/](firmware-proto/README.md): prototype firmware
  (Arduino/C++, PlatformIO)
- [pcb/](pcb/README.md): single-board design (KiCad, generated from
  `pcb/design.py`), JLCPCB order files and cost estimate
- [case/](case/README.md): 3D-printed case (OpenSCAD), print files and a
  fit check against the board
