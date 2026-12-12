// Serial ports for the page, over Web Serial or over WebUSB.
//
// Web Serial uses the operating system's USB serial driver; that is what
// works on a computer. Android Chrome lists only Bluetooth serial ports on
// many phones, but Android leaves USB devices to apps, so there the page
// drives the tracker's USB serial (CDC ACM) interface itself over WebUSB.
// Both look the same to the rest of the page: a subset of Web Serial's
// SerialPort (open, readable, writable, setSignals, getInfo, close).

// Feather M0 / Adafruit, and Raspberry Pi (RP2350) for the final board.
export const TRACKER_VIDS = [0x239a, 0x2e8a];

const CDC_COMM = 0x02;
const CDC_DATA = 0x0a;
const SET_LINE_CODING = 0x20;
const SET_CONTROL_LINE_STATE = 0x22;

class UsbSerialPort {
  constructor(device) {
    this.device = device;
    this.readable = null;
    this.writable = null;
    this.dtr = false;
    this.rts = false;
  }

  getInfo() {
    return { usbVendorId: this.device.vendorId, usbProductId: this.device.productId };
  }

  async open({ baudRate }) {
    const d = this.device;
    await d.open();
    if (!d.configuration) await d.selectConfiguration(1);
    const ifaces = d.configuration.interfaces;
    const withClass = (cls) => {
      for (const i of ifaces) {
        const alt = i.alternates.find((a) => a.interfaceClass === cls);
        if (alt) return { iface: i, alt };
      }
      return null;
    };
    const comm = withClass(CDC_COMM);
    const data = withClass(CDC_DATA);
    if (!data) {
      await d.close();
      throw new Error('this USB device has no serial (CDC) interface');
    }
    this.commIf = comm ? comm.iface.interfaceNumber : data.iface.interfaceNumber;
    try {
      if (comm) await d.claimInterface(comm.iface.interfaceNumber);
      await d.claimInterface(data.iface.interfaceNumber);
    } catch (e) {
      await d.close().catch(() => {});
      throw new Error(`could not claim the USB serial interface (${e.message}); is another app using it?`);
    }
    if (data.iface.alternate?.alternateSetting !== data.alt.alternateSetting) {
      await d.selectAlternateInterface(data.iface.interfaceNumber, data.alt.alternateSetting);
    }
    this.epIn = data.alt.endpoints.find((e) => e.direction === 'in' && e.type === 'bulk').endpointNumber;
    this.epOut = data.alt.endpoints.find((e) => e.direction === 'out' && e.type === 'bulk').endpointNumber;

    await this.setLineCoding(baudRate);
    await this.setSignals({ dataTerminalReady: true, requestToSend: true });

    let closed = false;
    this.readable = new ReadableStream({
      pull: async (c) => {
        try {
          for (;;) {
            const r = await d.transferIn(this.epIn, 4096);
            if (r.status === 'stall') {
              await d.clearHalt('in', this.epIn);
              continue;
            }
            if (r.data && r.data.byteLength) {
              c.enqueue(new Uint8Array(r.data.buffer, r.data.byteOffset, r.data.byteLength));
              return;
            }
          }
        } catch (e) {
          // Closing the device fails the pending transfer: end the stream.
          try {
            if (closed) c.close();
            else c.error(e);
          } catch {
            // Already cancelled.
          }
        }
      },
      cancel: () => {
        closed = true;
      },
    });
    this.writable = new WritableStream({
      write: async (chunk) => {
        const r = await d.transferOut(this.epOut, chunk);
        if (r.status === 'stall') {
          await d.clearHalt('out', this.epOut);
          throw new Error('USB write stalled');
        }
      },
    });
  }

  async setLineCoding(baudRate) {
    const b = new DataView(new ArrayBuffer(7));
    b.setUint32(0, baudRate, true);
    b.setUint8(4, 0); // 1 stop bit
    b.setUint8(5, 0); // no parity
    b.setUint8(6, 8); // 8 data bits
    await this.device.controlTransferOut(
      { requestType: 'class', recipient: 'interface', request: SET_LINE_CODING, value: 0, index: this.commIf },
      b.buffer,
    );
  }

  async setSignals(s) {
    if ('dataTerminalReady' in s) this.dtr = s.dataTerminalReady;
    if ('requestToSend' in s) this.rts = s.requestToSend;
    await this.device.controlTransferOut({
      requestType: 'class',
      recipient: 'interface',
      request: SET_CONTROL_LINE_STATE,
      value: (this.dtr ? 1 : 0) | (this.rts ? 2 : 0),
      index: this.commIf,
    });
  }

  async close() {
    this.readable = this.writable = null;
    if (this.device.opened) await this.device.close();
  }
}

// One wrapper per USBDevice, so the page can compare ports by identity.
const wrappers = new Map();
const wrap = (d) => {
  if (!wrappers.has(d)) wrappers.set(d, new UsbSerialPort(d));
  return wrappers.get(d);
};

export const webSerial = {
  name: 'Web Serial',
  available: 'serial' in navigator,
  requestPort: (vids = TRACKER_VIDS) => navigator.serial.requestPort({ filters: vids.map((v) => ({ usbVendorId: v })) }),
  getPorts: () => navigator.serial.getPorts(),
  onConnect: (cb) => navigator.serial.addEventListener('connect', (e) => cb(e.target)),
};

export const webUsb = {
  name: 'WebUSB',
  available: 'usb' in navigator,
  requestPort: async (vids = TRACKER_VIDS) => wrap(await navigator.usb.requestDevice({ filters: vids.map((v) => ({ vendorId: v })) })),
  getPorts: async () => (await navigator.usb.getDevices()).filter((d) => TRACKER_VIDS.includes(d.vendorId)).map(wrap),
  onConnect: (cb) => navigator.usb.addEventListener('connect', (e) => cb(wrap(e.device))),
};

// Supported platforms. Each uses the one connection that works there:
// - Android: WebUSB. Web Serial on Android only lists Bluetooth serial
//   ports on most phones, but Android leaves USB devices to Chrome.
// - Mac: Web Serial. macOS keeps the tracker's serial interface for its own
//   driver, so WebUSB can't open it.
export const PROFILES = {
  android: {
    label: 'Android',
    api: 'webusb',
    hint: 'Chrome on Android over WebUSB. Plug the tracker in with a USB-C OTG adapter.',
  },
  mac: {
    label: 'Mac',
    api: 'webserial',
    hint: 'Chrome on a Mac over Web Serial. Close other serial monitors first: only one program can use the port.',
  },
};

export function detectPlatform() {
  const ua = navigator.userAgent;
  if (/Android/i.test(ua)) return 'android';
  if (/Macintosh|Mac OS X/.test(ua) && !/iPhone|iPad/.test(ua) && navigator.maxTouchPoints <= 1) return 'mac';
  return null;
}

// The saved choice, else the detected platform, else none.
export function defaultProfile() {
  const saved = localStorage.getItem('profile');
  return saved in PROFILES ? saved : detectPlatform();
}
