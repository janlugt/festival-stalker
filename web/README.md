# Debug console (Web Serial)

A static page that talks to a tracker over USB with
[Web Serial](https://developer.chrome.com/docs/capabilities/serial). It
shows the tracker's status, its peers (distance, bearing, ages, RSSI,
battery) on a table and a radar, the raw log, and buttons for the serial
commands. It also updates the firmware. No build step, no server, and no
requests outside its own site.

**Use it:** plug a tracker in, open the page in Chrome or Edge on a computer
and click **Connect**. The tracker's port is the Feather's (`Feather M0` or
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
| `lat`, `lon`, `age` | own fix and its age in s (only with a fix) |
| `bat` | own battery in mV |
| `tx`, `txSkip`, `rx`, `rxBad`, `dutyMs` | packets sent, skipped for the duty cycle, received, rejected; airtime used in the last hour |
| `peers[]` | per peer: `id`; `lat`, `lon`, `age` if its position is known; `heard` (s ago), `rssi`, `flags` if heard directly; `bat`, `batAge` if its battery is known |

To try the page without a tracker, call `stalkerFeed('<a JSON line>')` in
the browser console.

**Phones:** Chrome on Android gets Web Serial for USB from Android 17. Older
Android versions need WebUSB instead (see [the phone page plan](../docs/web-app.md)).
