// Firmware update for the Feather M0 (SAMD21) over Web Serial.
//
// Speaks SAM-BA to the Feather's bootloader, the protocol `bossac` (and so
// `pio run -t upload`) uses, with the Arduino bootloader's extensions:
//
//   N#                 binary mode                       → "\n\r"
//   V#                 version, e.g. "v1.1 [Arduino:XYZ] …"  → "…\n\r"
//   X<addr>#           erase flash from addr to the end  → "X\n\r"
//   S<addr>,<len>#     then len raw bytes: write to RAM (in a separate USB packet)
//   Y<addr>,0#         use RAM at addr as the source     → "Y\n\r"
//   Y<addr>,<len>#     copy len bytes from it to flash   → "Y\n\r"
//   Z<addr>,<len>#     CRC-16 of memory                  → "Z<8 hex>#\n\r"
//   W<addr>,<value>#   write a word (used to reset)
//
// Addresses and lengths are 8 hex digits. The firmware starts after the
// 8 KB bootloader, at 0x2000 (upload.offset_address for the board). The R
// command (read memory) is unreliable over USB above 64 bytes, so blocks
// are verified with Z instead.

export const FEATHER_VID = 0x239a;
export const FLASH_START = 0x2000;
export const FLASH_END = 0x40000; // 256 KB
const RAM_START = 0x20000000;
const RAM_END = 0x20008000; // 32 KB
const RAM_BUFFER = 0x20005000; // bossac uses 0x20004000 + applet: free bootloader RAM
const CHUNK = 4096; // bossac's write buffer size
const PAGE = 64;

const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const hex = (n) => n.toString(16).toUpperCase().padStart(8, '0');
const enc = new TextEncoder();
const dec = new TextDecoder();

// CRC-16/XMODEM, as the bootloader's Z command computes it.
export function crc16(bytes) {
  let crc = 0;
  for (const b of bytes) {
    crc ^= b << 8;
    for (let i = 0; i < 8; i++) crc = crc & 0x8000 ? ((crc << 1) ^ 0x1021) & 0xffff : (crc << 1) & 0xffff;
  }
  return crc;
}

// Checks that `image` looks like a firmware for this board, linked at 0x2000:
// the vector table starts with the initial stack pointer (in RAM) and the
// reset handler (a Thumb address in the firmware's flash).
export function checkImage(image) {
  if (image.length < 8) return 'the file is too small to be a firmware';
  if (image.length > FLASH_END - FLASH_START) return `the file is too large (${image.length} bytes, at most ${FLASH_END - FLASH_START})`;
  const v = new DataView(image.buffer, image.byteOffset, image.byteLength);
  const sp = v.getUint32(0, true), reset = v.getUint32(4, true);
  if (sp < RAM_START || sp > RAM_END) return 'not a Feather M0 firmware (bad stack pointer); pick the .bin, not the .uf2 or .hex';
  if (!(reset & 1) || reset < FLASH_START || reset >= FLASH_START + image.length) {
    return 'not a Feather M0 firmware linked at 0x2000 (bad reset address)';
  }
  return null;
}

// Raw byte access to a serial port, with timeouts.
class Link {
  constructor(port) {
    this.port = port;
    this.rx = new Uint8Array(0);
    this.wake = null;
    this.closed = false;
  }

  async open() {
    // A large buffer: Chrome's Web Serial (default 255 bytes) otherwise
    // sends a block in 255-byte writes, which don't line up with the
    // bootloader's 64-byte USB packets.
    await this.port.open({ baudRate: 115200, bufferSize: 16384 });
    this.writer = this.port.writable.getWriter();
    this.reader = this.port.readable.getReader();
    this.loop = (async () => {
      try {
        for (;;) {
          const { value, done } = await this.reader.read();
          if (done) break;
          const n = new Uint8Array(this.rx.length + value.length);
          n.set(this.rx);
          n.set(value, this.rx.length);
          this.rx = n;
          this.wake?.();
        }
      } catch {
        // The port went away (for example after the reset).
      }
      this.closed = true;
      this.wake?.();
    })();
  }

  async write(data) {
    await this.writer.write(typeof data === 'string' ? enc.encode(data) : data);
  }

  // Waits until `end` has arrived and returns everything up to and including it.
  async readUntil(end, timeoutMs, step = '') {
    const e = enc.encode(end);
    const deadline = Date.now() + timeoutMs;
    for (;;) {
      const i = indexOf(this.rx, e);
      if (i >= 0) {
        const out = this.rx.slice(0, i + e.length);
        this.rx = this.rx.slice(i + e.length);
        return dec.decode(out);
      }
      const left = deadline - Date.now();
      if (left <= 0 || this.closed) {
        throw new Error(`no reply from the bootloader${step ? ` to "${step}"` : ''} (waited for ${JSON.stringify(end)}, got ${JSON.stringify(dec.decode(this.rx))})`);
      }
      await new Promise((r) => {
        this.wake = r;
        setTimeout(r, left);
      });
      this.wake = null;
    }
  }

  async drain(ms) {
    await new Promise((r) => setTimeout(r, ms));
    this.rx = new Uint8Array(0);
  }

  async close() {
    try { await this.reader.cancel(); } catch {}
    try { await this.loop; } catch {}
    try { this.reader.releaseLock(); } catch {}
    try { this.writer.releaseLock(); } catch {}
    try { await this.port.close(); } catch {}
  }
}

function indexOf(hay, needle) {
  outer: for (let i = 0; i + needle.length <= hay.length; i++) {
    for (let j = 0; j < needle.length; j++) if (hay[i + j] !== needle[j]) continue outer;
    return i;
  }
  return -1;
}

// Puts a running tracker into its bootloader: opening the port at 1200 baud
// and dropping DTR makes the Arduino core reset into it ("1200 bps touch").
// The bootloader then shows up as a new USB device (PID 0x000B on the Feather).
export async function touch1200(port) {
  await port.open({ baudRate: 1200 });
  try {
    await port.setSignals({ dataTerminalReady: false });
  } catch {
    // The reset can already be happening.
  }
  try { await port.close(); } catch {}
}

// Writes `image` (a .bin linked at 0x2000) through the bootloader on `port`,
// verifies it and starts it. `progress(fraction, text)` reports along the way.
export async function flash(port, image, progress = () => {}, log = () => {}) {
  const problem = checkImage(image);
  if (problem) throw new Error(problem);
  const link = new Link(port);
  await link.open();
  try {
    progress(0, 'talking to the bootloader');
    await link.write('N#');
    await link.drain(200);
    await link.write('V#');
    const version = (await link.readUntil('\n\r', 2000, 'version')).trim();
    log(`bootloader ${version}`);
    const ext = /\[Arduino:([A-Z]*)\]/.exec(version)?.[1] ?? '';
    if (!['X', 'Y', 'Z'].every((c) => ext.includes(c))) {
      throw new Error(`unsupported bootloader "${version}" (needs the Arduino X/Y/Z extensions)`);
    }

    progress(0, 'erasing');
    const t0 = Date.now();
    await link.write(`X${hex(FLASH_START)}#`);
    await link.readUntil('X\n\r', 30000, 'erase');
    log(`erased in ${((Date.now() - t0) / 1000).toFixed(1)} s`);

    const total = image.length;
    // Blocks go to the bootloader's RAM in one S transfer each, as bossac
    // does. If the bootloader stops answering (seen over WebUSB on Android),
    // resynchronise and send that block, and the rest, in 64-byte pieces.
    let piece = CHUNK;
    const writeBlock = async (addr, chunk) => {
      for (let o = 0; o < chunk.length; o += piece) {
        const part = chunk.subarray(o, Math.min(chunk.length, o + piece));
        await sendS(RAM_BUFFER + o, part);
      }
      await link.write(`Y${hex(RAM_BUFFER)},0#`);
      await link.readUntil('Y\n\r', 2000, 'select the RAM buffer');
      await link.write(`Y${hex(addr)},${hex(chunk.length)}#`);
      await link.readUntil('Y\n\r', 5000, 'write flash');
      await link.write(`Z${hex(addr)},${hex(chunk.length)}#`);
      const reply = await link.readUntil('#\n\r', 2000, 'checksum');
      const got = parseInt(/Z([0-9A-Fa-f]{1,8})#/.exec(reply)?.[1] ?? 'x', 16);
      const want = crc16(chunk);
      if (got !== want) throw new Error(`verify failed at 0x${hex(addr)}: CRC ${got.toString(16)}, expected ${want.toString(16)}`);
    };
    // The bootloader reads S data packet by packet and drops whatever else a
    // packet holds: a command sharing a packet with the start or the end of
    // the data is lost, or shifts the data. Chrome's Web Serial makes that
    // likely: a write resolves once Chrome has buffered it, and Chrome then
    // merges and splits buffered writes freely. So:
    // - the command is padded to exactly one 64-byte packet with "N#"
    //   commands in front (each answered with "\n\r", skipped by readUntil);
    // - each write gets time to leave Chrome before the next one goes in.
    const sendS = async (addr, data) => {
      const cmd = `S${hex(addr)},${data.length.toString(16).toUpperCase().padStart(5, '0')}#`; // 16 bytes
      await link.write('N#'.repeat((PAGE - cmd.length) / 2) + cmd);
      await sleep(15);
      await link.write(data);
      await sleep(15 + Math.ceil(data.length / 256)); // ~4 ms per 4 KB on the bus, plus margin
    };
    const resync = async () => {
      // If the bootloader is still waiting for S data, this completes it;
      // the zero bytes after that are ignored by its command parser.
      await link.write(new Uint8Array(CHUNK));
      await sleep(200);
      await link.write('N#');
      await link.drain(300);
    };

    for (let off = 0; off < total; off += CHUNK) {
      const len = Math.min(CHUNK, total - off);
      const padded = Math.ceil(len / PAGE) * PAGE;
      const chunk = new Uint8Array(padded).fill(0xff);
      chunk.set(image.subarray(off, off + len));
      const addr = FLASH_START + off;
      try {
        await writeBlock(addr, chunk);
      } catch (e) {
        log(`block 0x${hex(addr)} failed (${e.message}); retrying in ${PAGE}-byte pieces`);
        await resync();
        piece = PAGE;
        await writeBlock(addr, chunk);
        log(`block 0x${hex(addr)} written in ${PAGE}-byte pieces`);
      }
      progress((off + len) / total, `writing ${Math.round((off + len) / 1024)} of ${Math.round(total / 1024)} KB`);
    }
    log(`wrote and verified ${total} bytes in ${Math.ceil(total / CHUNK)} blocks`);

    progress(1, 'restarting');
    // Reset through the Cortex-M AIRCR register; the bootloader then starts
    // the new firmware. The port disappears, so don't wait for a reply.
    await link.write(`W${hex(0xe000ed0c)},${hex(0x05fa0004)}#`);
    return version;
  } finally {
    await link.close();
  }
}
