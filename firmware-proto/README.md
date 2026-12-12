# Prototype firmware

Arduino/C++ firmware for the prototype trackers: a Feather M0 RFM95 with a
GPS FeatherWing, an LSM303 and a NeoPixel ring (see
[docs/hardware.md](../docs/hardware.md)). Built with PlatformIO.

The final product will run Rust + Embassy on an RP2350. So all the logic
lives in `lib/core` as plain C++11 with no Arduino dependencies, with one
module per concern. Each module can be ported to a Rust module one-to-one,
and the native tests can be ported with it.

## Layout

| Path | Contents |
| --- | --- |
| `lib/core/` | Portable logic. `stalker_config.h` holds the tunables; `geo` does bearings, distances and LED mapping; `protocol` is the packet format; `peers` is the gossip peer table; `heading` covers the tilt-compensated compass and calibration; `motion` decides the viewing/carried/stationary mode; `schedule` handles GPS time slots, LoRa airtime and the duty-cycle budget; `display` renders the ring. |
| `lib/drivers/` | Register-level LSM303DLHC driver. |
| `src/app/` | Tracker firmware: `main.cpp`, `gps` (NMEA, UTC time, standby), `radio` (LoRa), `board.h` (pins, radio settings). |
| `src/bringup/` | One small test sketch per module. |
| `test/native/` | Native tests for `lib/core`. |

## Building and flashing

```bash
make test
```

```bash
pio run -e tracker0 -t upload
```

```bash
pio run -e tracker1 -t upload
```

```bash
pio device monitor
```

Each tracker needs its own ID: there is one environment per ID (`tracker0`,
`tracker1`). The ID sets its radio slot and its color (0 red, 1 green,
2 blue, 3 yellow, 4 magenta). If an upload doesn't start, double-click the
Feather's reset button to enter the bootloader.

## Bring-up

Run these in order after soldering (see the checklist in
[docs/hardware.md](../docs/hardware.md)). Open `pio device monitor` after
each upload.

| Environment | What it checks |
| --- | --- |
| `bringup-gps` | NMEA passthrough. Keys: `s` standby, `w` wake, `r` RMC+GGA at 1 Hz, `a` all sentences. |
| `bringup-imu` | I²C scan (expect 0x19 and 0x1E), then accelerometer, magnetometer, tilt and raw heading. Lay it flat with +X pointing north: the heading should be near 0 and increase clockwise. |
| `bringup-ring` | Lights LED 0 red, then walks the index around. Use this to set the tracker's `DISPLAY_CONFIGS` entry in `src/app/tracker_config.h`: which physical LED points along the LSM303's +X, and whether indices go clockwise. |
| `bringup-north0` / `bringup-north1` | Compass needle: lights the LED pointing to true north in red and the forward LED in dim blue, using the tracker's settings from `tracker_config.h`. Turn the board: the red LED should keep pointing north. Checks the ring orientation and the compass calibration together. |
| `bringup-lora0` / `bringup-lora1` | Ping between two trackers, with RSSI and SNR. |

## Using the tracker firmware

Serial commands (115200 baud):

| Key | Action |
| --- | --- |
| `c` | Calibrate the compass. Rotate the tracker slowly through every orientation for 30 s; the ring shows a rainbow spinner meanwhile. The result is stored in flash. |
| `x` | Clear the calibration. |
| `d` | Turn the once-a-second status output on or off. |
| `s` | Print the status once. |
| `p` | High accuracy for 3 minutes, the same as shaking the tracker. |

Firmware uploads erase flash, including a saved calibration. To keep a
calibration, copy the numbers from the "Calibration saved" line into the
tracker's `BUILTIN_CALS` entry in `src/app/tracker_config.h`. The firmware
uses those whenever flash holds no calibration. Calibrate with everything
mounted in its final position.

What the ring shows (only in viewing mode, i.e. held flat and moving):

- A white spinner: no GPS fix, or our own fix is over 2 minutes old (peer
  directions would be wrong).
- Your own color blinking straight ahead: you have a fix but no peers yet.
- Peers in their colors, in their direction: brighter means closer,
  blinking means within 50 m, dim means their position is over 5 minutes
  old. Peers that land on the same LED take turns.
- A peer's LED that flicks off twice every 2 s: its battery is below 3.5 V.

Debug console: [`web/`](../web/README.md) is a Web Serial page that shows the
status, peers, battery levels and log in a browser, with buttons for the
commands. It turns on a JSON status line with `J`.

Battery levels: every packet carries the sender's battery voltage and the
latest it has heard for the others, each with its age, so the levels spread
through the group like positions. The status line (`s`, or every second
with `d`) shows each peer's voltage and its age, with `LOW` below 3.5 V.

## Behavior and known limitations

- **Modes:** these come from the accelerometer, with thresholds in
  `stalker_config.h`. The GPS stays on until its first fix, and stays on in
  viewing mode. Otherwise it is woken every 60 s (carried) or 15 min
  (stationary) for one fix, then put back in standby. A window gives up
  after 45 s; if it found nothing, the next one searches for up to 5 min
  (after a while indoors the receiver needs fresh orbit data). If the GPS
  stays silent while awake, it is sent another wake-up byte.
- **High accuracy:** shaking the tracker sideways while holding it flat
  (4 pushes back and forth, see `SHAKE_*` in `stalker_config.h`) pulses
  the ring twice. For 3 minutes it then keeps its GPS on, sends every
  cycle, and sets the high-accuracy flag; trackers within 100 m that hear
  it do the same (without the flag) until 30 s after its last packet. The
  `p` command does the same as a shake.
- **Transmit timing:** with GPS time, tracker `i` sends 150 ms into slot
  `i` of each 10 s cycle. Viewing and carried send every 6th cycle,
  stationary every 30th, high accuracy every cycle. Before GPS time is available,
  transmit times are random.
- **Duty cycle:** a rolling-hour budget enforces the 10% limit of the
  869.4–869.65 MHz sub-band.
- **Not done yet (power phase):**
  - The radio listens continuously instead of only in peer slots.
  - The MCU never sleeps.
  - Sending blocks the loop for ~470 ms (81 bytes at SF9).
  - The ring draws idle current even when dark.
  - The GPS standby current is still unmeasured.
- **Not verified on hardware yet:**
  - The LSM303DLHC axis conventions (magnetometer vs accelerometer). The
    `bringup-imu` heading check confirms them.
  - The motion threshold (0.02 g between samples) against real hand
    jitter.
