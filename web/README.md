# Debug console (Web Serial)

A static page that talks to a tracker over USB with
[Web Serial](https://developer.chrome.com/docs/capabilities/serial). It
shows the tracker's status, its peers (distance, bearing, ages, RSSI,
battery) on a table and a radar, the raw log, and buttons for the serial
commands. It also updates the firmware. No build step and no server.

**Views:** radar (no network), map (OpenStreetMap tiles) and satellite
(Esri World Imagery; OpenStreetMap has no imagery). The map views show this
tracker with its heading, and each peer in its colour with its distance; a
red outline means a low battery, faded means its position is over 5 minutes
old. They follow the trackers until you drag the map. Those two views load
tiles from those servers, which shows them the area you're looking at.
Leaflet is in `vendor/leaflet/`, unchanged.

**Use it:** plug a tracker in, open the page in Chrome on a Mac or on
Android (with a USB-C OTG adapter) and click **Connect**. The tracker's port is the Feather's (`Feather M0` or
`usbmodem…`). Close any other serial monitor first: only one program can
hold the port. Web Serial needs HTTPS or `localhost`. The page reconnects by
itself after a reflash.

**Run it locally:**

```bash
python3 -m http.server 8765 --bind 127.0.0.1 --directory web
```

Then open <http://localhost:8765>.

**Hosting:** `.github/workflows/pages.yml` runs the native tests, builds
the tracker firmware for every `tracker<N>` environment in
`firmware-proto/platformio.ini`, and publishes this folder plus
`firmware/tracker<N>.bin` and `firmware/index.json` to GitHub Pages, on
every push to `main` that touches `web/` or `firmware-proto/`. Enable it
once under the repository's Settings → Pages → Source: GitHub Actions.

**Firmware update** (`flasher.js`), for the Feather M0:

1. Pick a published build (check the tracker number) or a `.bin` file, for example
   `firmware-proto/.pio/build/tracker0/firmware.bin`. The page checks that
   it is a SAMD21 image linked at 0x2000, and asks before writing another
   tracker's firmware (that changes the tracker's ID and colour).
2. **Update firmware** opens the tracker's port at 1200 baud, which resets
   it into its bootloader (the same trick `pio run -t upload` uses). The
   bootloader is a different USB device (PID 0x000B), so the first time
   Chrome needs you to pick it: click **Select the bootloader port**.
3. The page then talks SAM-BA to the bootloader, like `bossac`: erase from
   0x2000, write in 4 KB blocks, check each block's CRC, and reset. It
   takes a few seconds; the page reconnects afterwards.

A failed update leaves the Feather in its bootloader, so just run it again.
If the tracker doesn't start at all, double-press its reset button (the red
LED pulses) and run the update with no tracker connected. Updating erases a
compass calibration saved on the tracker, as every upload does; it then uses
its `BUILTIN_CALS` entry.

To try the published builds locally, copy them into `web/firmware/`
(ignored by git) with the same `index.json` layout.

**How it works:** on connect the page sends `J`, and the tracker then
prints one JSON status line per second next to its normal text (`j` turns
it off again; it is off after every restart, and the page sends `J` again
when the lines stop). The JSON fields:

| Field | Meaning |
| --- | --- |
| `t` | `"status"` |
| `id`, `up` | tracker ID, uptime in s |
| `mode`, `cal` | `viewing` / `carried` / `stationary`; compass calibration running |
| `tilt`, `hdg` | tilt and true heading in degrees |
| `gps`, `sats` | GPS awake; satellites in use |
| `gpsFor`, `search`, `nudges` | seconds in the current GPS state; the next/current window searches long; times a silent GPS was woken again |
| `precise`, `preciseOwn`, `cycles` | high accuracy mode (shaken here or asked by a tracker within 100 m); seconds left of our own shake; sending every N base cycles |
| `lat`, `lon`, `age` | own fix and its age in s (only with a fix) |
| `bat` | own battery in mV |
| `tx`, `txSkip`, `rx`, `rxBad`, `dutyMs` | packets sent, skipped for the duty cycle, received, rejected; airtime used in the last hour |
| `peers[]` | per peer: `id`; `lat`, `lon`, `age` if its position is known; `heard` (s ago), `rssi`, `flags` if heard directly; `bat`, `batAge` if its battery is known |

With `J` on, every received packet is also printed as
`{"t":"rx","from":1,"rssi":-60,"snr":9.5,"flags":0,"pos":[[id,lat,lon,age_s],...],"bat":[[id,mV,age_s],...]}`.

**Telemetry:** the page records the status lines, received packets, other
output and the commands it sent, with the time, in the browser's IndexedDB
(`telemetry.js`). **Export JSON** downloads it all; **Clear** deletes it. It
stays in that browser only, and includes positions.

To try the page without a tracker, call `stalkerFeed('<a JSON line>')` in
the browser console.

**Platforms** (the selector next to Connect; `ports.js`): only Chrome on
Android and Chrome on a Mac are supported. The page picks the profile from
the browser and warns if the selected one doesn't match.

- **Android** uses WebUSB. Chrome's Web Serial on Android lists only
  Bluetooth serial ports (checked on an Android 17 phone), but Android
  leaves USB devices to Chrome, so the page drives the tracker's USB serial
  (CDC ACM) interface itself: line coding, DTR, and the bulk endpoints. The
  firmware needs nothing extra for this. Plug the tracker in with a USB-C
  OTG adapter.
- **Mac** uses Web Serial. macOS keeps the tracker's serial interface for
  its own driver, so WebUSB can't open it there.

Both only list trackers (USB vendor IDs 0x239A, Adafruit, and 0x2E8A,
Raspberry Pi), and the firmware update works over either.
