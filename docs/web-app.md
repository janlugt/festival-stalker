# Phone page (Android, over USB-C)

A web page that talks to a tracker plugged into an Android phone with a
USB-C cable. It shows the tracker's status, changes its settings, updates its
firmware, and shows a map of the tracker and the other trackers it knows.

Status: planned. Nothing is built yet. The board needs no changes for it
(see [Hardware](#hardware)).

## Scope

| Feature | First version |
| --- | --- |
| **Status** | Battery voltage and charging, GPS fix (position, accuracy, satellites, UTC), heading, mode (viewing, carried, stationary), radio counters (sent, received, last RSSI/SNR), firmware version, uptime. |
| **Settings** | Tracker ID (which also sets its colour), name, LED brightness cap, proximity threshold, magnetic declination. Start a compass calibration, flash the LEDs to identify the tracker, reboot. |
| **Firmware update** | Pick a firmware file (or the latest release hosted with the page) and write it to the tracker. |
| **Map** | The tracker's own position and every peer it knows, in each peer's colour, with the age of each position and whether it was heard directly or relayed. |

A first step exists: [web/](../web/README.md) is a Web Serial debug console
for the prototype, over the tracker's text and JSON serial output. It also
updates the Feather's firmware (SAM-BA through its bootloader, over Web
Serial too). On Android
it uses WebUSB to drive the tracker's USB serial (CDC ACM) interface
directly: Chrome's Web Serial on an Android 17 phone listed only Bluetooth
devices. So the final board can expose a plain USB serial port and still
work from a phone; no vendor-specific interface is needed.

Android only, in Chrome. iOS has no WebUSB or Web Serial, and its apps can't
talk to a custom USB device, so an iPhone version would need different
hardware (Bluetooth) and a native app.

## Hardware

The single board supports this as it is:

- **USB device.** The RP2350's USB D+/D− go to the USB-C receptacle (through
  the 27 Ω resistors and the USBLC6 ESD protection). The 5.1 kΩ pull-downs on
  CC1/CC2 make the tracker a USB device, so the phone acts as host and
  powers the bus, as it does for a USB stick.
- **Cable detection.** The firmware sees VBUS on GP29 (ADC3, VBUS / 2), so it
  can stay awake and keep USB running while a cable is in.
- **The power switch must be on.** USB power only feeds the charger. The
  3.3 V regulator that powers the RP2350 runs from the battery and is enabled
  by the switch. With the switch off, plugging in only charges the battery.
  Changing this would mean also feeding the regulator from VBUS (for example
  through a diode-OR); not planned.
- **It charges from the phone.** The charger draws up to about 340 mA from
  the phone while connected. That's fine for a few minutes of setup, but it
  drains the phone if left plugged in. The page should say so.
- **USB 1.1 full speed** (12 Mbit/s): a 1–2 MB firmware image takes a few
  seconds.

## Connection: WebUSB

The tracker shows up as a USB device with one vendor-specific interface
(class 0xFF) and a pair of bulk endpoints. The page opens it with
[WebUSB](https://developer.chrome.com/docs/capabilities/usb):

```js
const dev = await navigator.usb.requestDevice({ filters: [{ vendorId: VID, productId: PID }] });
await dev.open();
await dev.selectConfiguration(1);
await dev.claimInterface(0);
```

- **Rust side:** `embassy-usb` provides the descriptors, including the
  WebUSB BOS descriptor with a landing page URL (`embassy_usb::class::web_usb`).
  Add Microsoft OS 2.0 descriptors too, so Chrome on Windows can open the
  device without a driver; handy for development.
- **USB IDs:** Raspberry Pi gives out free product IDs under its vendor ID
  (0x2E8A) for RP2040/RP2350 projects; request one. Until then, use a test
  ID during development only.
- **Permissions:** Chrome asks the user to pick the device the first time;
  after that the page can reopen it without asking. WebUSB needs a secure
  page (HTTPS, or `localhost` during development).

## Protocol

Request/response messages over the bulk endpoints, plus status messages the
tracker pushes while connected. Little-endian, fixed layouts, in the same
style as the [radio packet](../README.md#radio-protocol). Keep this section
as the contract between the firmware and the page.

```
frame:   length u16 (payload bytes) | type u8 | seq u8 | payload
```

`seq` is echoed in the reply, so the page can match replies to requests.
Unknown types get an `Error` reply, so old pages and new firmware (or the
other way round) fail clearly instead of misreading data.

| Type | Direction | Payload |
| --- | --- | --- |
| `0x01 Hello` | page → tracker | (empty) |
| `0x81 HelloReply` | tracker → page | protocol version u8, firmware version (string), board revision u8, unique chip ID (8 bytes), tracker ID u8 |
| `0x02 GetStatus` | page → tracker | (empty) |
| `0x82 Status` | both (reply, and pushed once a second) | battery mV u16, flags u8 (charging, USB, fix, low battery), lat i32 1e-7°, lon i32 1e-7°, horizontal accuracy dm u16, satellites u8, UTC (unix s) u32, heading 0.1° u16, mode u8, packets sent/received u32, last RSSI i8, last SNR i8, uptime s u32 |
| `0x03 GetPeers` | page → tracker | (empty) |
| `0x83 Peers` | tracker → page | count u8, then per peer: ID u8, lat i32, lon i32, age s u16, flags u8 (relayed, viewing, low battery), last RSSI i8 |
| `0x04 GetSettings` | page → tracker | (empty) |
| `0x84 Settings` | tracker → page | settings struct (below) |
| `0x05 SetSettings` | page → tracker | settings struct; the tracker checks, stores and replies with `Settings` |
| `0x06 Command` | page → tracker | command u8: identify (flash LEDs), start compass calibration, reboot, reboot into the bootloader |
| `0xFF Error` | tracker → page | code u8, message (string) |

**Settings struct:** version u8, tracker ID u8, name (16 bytes UTF-8),
brightness cap u8, proximity threshold m u16, declination 0.1° i16, then the
compass calibration (offsets and scales, read only from the page; set by
running a calibration). The firmware keeps it in a flash sector with a CRC
(for example with the `sequential-storage` crate), and falls back to
defaults when the CRC or version doesn't match.

**Group settings.** All trackers in a group must agree on the radio settings
and must not share an ID. The page should warn when the ID being set is
already among the tracker's known peers.

## Firmware update

Recommended: the RP2350's boot ROM, which has its own USB interface
(PICOBOOT), always present and impossible to break.

1. The page sends `Command: reboot into the bootloader`. The firmware calls
   the boot ROM's reboot function in BOOTSEL mode, with the USB drive
   disabled so only PICOBOOT appears.
2. The tracker re-enumerates as the Raspberry Pi boot ROM (VID 0x2E8A, PID
   0x000F). The page asks the user to pick it; Chrome needs one tap here,
   because it's a different device.
3. The page writes the image with PICOBOOT commands (exclusive access, erase,
   write, then reboot), the protocol `picotool` uses. It's documented in the
   RP2350 datasheet's boot ROM chapter.
4. The tracker restarts into the new firmware. The page reconnects and checks
   the version in `HelloReply`.

If an update is interrupted, the tracker stays in (or can be put back into)
the boot ROM: hold BOOTSEL while switching on, then run the update again.
Firmware files are published as plain binaries (or UF2) next to the page.

**Check first:** that Chrome on Android lets a page claim the boot ROM's
PICOBOOT interface. It is a vendor-class interface, which WebUSB allows,
but this hasn't been tried. If it doesn't work, the fallback is an update
over the tracker's own protocol into a second flash slot (RP2350 partition
tables with A/B images, or `embassy-boot`). That needs more firmware work,
but no reconnect.

## Map

- **Data:** the tracker's own position (`Status`) and its peer table
  (`Peers`), polled every few seconds while connected. Each peer is drawn in
  its tracker's colour, faded when stale, marked when relayed. The page can
  keep a trail of positions it has seen during the session; the tracker
  itself keeps no history.
- **Offline first.** Mobile data at a festival is often poor. Ship the map as
  a [PMTiles](https://docs.protomaps.com/pmtiles/) extract of the festival
  area (a few MB at zoom 12–17), served with the page and cached by a
  service worker, and draw it with MapLibre GL. Online tile servers are
  optional; OpenStreetMap's own tile servers don't allow bulk downloading for
  offline use, which is another reason for an extract.
- **Privacy:** with a local extract, no positions or tile requests leave the
  phone. The page needs no server beyond static hosting.
- **No map available:** fall back to a radar view: own position in the
  centre, peers by bearing and distance with range rings. It needs no map
  data at all.
- **Later:** overlay the festival's own site map (an image placed with
  three reference points).

## Page

- Static site: TypeScript, Vite, MapLibre GL, a service worker for offline
  use (installable as an app from Chrome's menu). No backend.
- Hosted on any HTTPS static host (for example Forgejo or GitHub Pages).
  The URL goes into the firmware's WebUSB landing page descriptor.
- Show the charging warning while connected, and refuse to start a firmware
  update below about 3.6 V battery.

## Development path

1. Fix the protocol above in a small shared spec, with test vectors (byte
   dumps) that both sides check.
2. Build the page against a stub. The prototype's Feather M0 (SAMD21) also
   has native USB, and the Adafruit TinyUSB stack for Arduino supports
   WebUSB, so status, peers and the map can be tried on the prototype before
   the board exists. Firmware update is RP2350-specific.
3. Add the USB interface to the Rust firmware (`embassy-usb`), then the
   update flow on a real RP2350 board.
