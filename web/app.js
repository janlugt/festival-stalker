// Festival Stalker debug console: talks to a tracker over Web Serial.
//
// The tracker prints text for people, and with `J` one JSON status line per
// second (see printJson in firmware-proto/src/app/main.cpp). This page sends
// `J` on connect, shows the JSON as a status panel, peer table and radar, and
// everything else in the log.

import { FEATHER_VID, checkImage, flash, touch1200 } from './flasher.js';
import { PROFILES, defaultProfile, detectPlatform, webSerial, webUsb } from './ports.js';
import { Telemetry } from './telemetry.js';

const BAUD = 115200; // never 1200: on the Feather that resets into the bootloader
const LOW_BATTERY_MV = 3500; // LOW_BATTERY_MV in lib/core/stalker_config.h
const STALE_AFTER_S = 5 * 60; // STALE_AFTER_MS
const FLAG_VIEWING = 0x01;
const FLAG_LOW_BATTERY = 0x02;
const FLAG_NO_FIX = 0x04;
const FLAG_PRECISE = 0x08;
const PALETTE = [
  [255, 0, 0], [0, 255, 0], [0, 0, 255], [255, 180, 0],
  [255, 0, 255], [0, 255, 255], [255, 80, 0], [255, 255, 255],
]; // PALETTE in lib/core/display.cpp
const LOG_MAX_LINES = 3000;

const $ = (id) => document.getElementById(id);

let port = null;
let reader = null;
let writer = null;
let readDone = null;
let wantConnected = false; // reopen the port when it comes back (reflash, replug)
let updating = false; // a firmware update owns the USB ports
const APIS = { webserial: webSerial, webusb: webUsb };
let profile = defaultProfile(); // 'android', 'mac' or null
const apiName = () => (profile ? PROFILES[profile].api : null);
const api = () => APIS[apiName()];
let lastPortInfo = null;
let lastJsonMs = 0;
let lastStatus = null;
const logLines = [];

// ── Geo ─────────────────────────────────────────────────────────────────────
const R = 6371000;
const rad = (d) => (d * Math.PI) / 180;
const deg = (r) => (r * 180) / Math.PI;
const norm = (d) => ((d % 360) + 360) % 360;

function vectorTo(from, to) {
  const p1 = rad(from.lat), p2 = rad(to.lat), dl = rad(to.lon - from.lon);
  const a = Math.sin((p2 - p1) / 2) ** 2 + Math.cos(p1) * Math.cos(p2) * Math.sin(dl / 2) ** 2;
  const distance = 2 * R * Math.asin(Math.min(1, Math.sqrt(a)));
  const y = Math.sin(dl) * Math.cos(p2);
  const x = Math.cos(p1) * Math.sin(p2) - Math.sin(p1) * Math.cos(p2) * Math.cos(dl);
  return { distance, bearing: norm(deg(Math.atan2(y, x))) };
}

// ── Formatting ──────────────────────────────────────────────────────────────
const fmtDist = (m) => (m < 1000 ? `${m.toFixed(0)} m` : `${(m / 1000).toFixed(2)} km`);
function fmtAge(s) {
  if (s == null) return '–';
  if (s < 60) return `${s} s`;
  if (s < 3600) return `${Math.floor(s / 60)} min ${s % 60} s`;
  return `${Math.floor(s / 3600)} h ${Math.floor((s % 3600) / 60)} min`;
}
function fmtUptime(s) {
  const h = Math.floor(s / 3600), m = Math.floor((s % 3600) / 60);
  return h ? `${h} h ${m} min` : m ? `${m} min ${s % 60} s` : `${s} s`;
}
function fmtRelative(bearing, heading) {
  const r = ((bearing - heading + 540) % 360) - 180; // -180..180, + is right
  if (Math.abs(r) < 10) return 'ahead';
  if (Math.abs(r) > 170) return 'behind';
  return `${Math.abs(r).toFixed(0)}° ${r > 0 ? 'right' : 'left'}`;
}
const rgb = (id) => `rgb(${PALETTE[id % PALETTE.length].join(',')})`;
function batteryHtml(mv, ageS) {
  if (mv == null) return '<span class="dim">–</span>';
  const low = mv < LOW_BATTERY_MV;
  const v = `${(mv / 1000).toFixed(2)} V`;
  const age = ageS != null ? ` <span class="dim">(${fmtAge(ageS)} ago)</span>` : '';
  return `<span class="${low ? 'low' : ''}">${v}${low ? ' LOW' : ''}</span>${age}`;
}
const escapeHtml = (s) =>
  s.replace(/[&<>"]/g, (c) => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' })[c]);

// ── Log ─────────────────────────────────────────────────────────────────────
function log(text, kind = '') {
  const stamp = new Date().toLocaleTimeString();
  logLines.push(`${stamp} ${kind === 'sent' ? '> ' : ''}${text}`);
  if (logLines.length > LOG_MAX_LINES) logLines.shift();
  if (kind === 'json' && !$('show-json').checked) return;
  const el = $('log');
  const line = document.createElement('div');
  line.className = kind;
  line.textContent = kind === 'sent' ? `> ${text}` : text;
  el.appendChild(line);
  while (el.childElementCount > LOG_MAX_LINES) el.firstElementChild.remove();
  if ($('autoscroll').checked) el.scrollTop = el.scrollHeight;
}

// ── Serial ──────────────────────────────────────────────────────────────────
function setState(text, cls) {
  const s = $('conn-state');
  s.textContent = text;
  s.className = `pill ${cls}`;
  const connected = cls === 'on';
  $('connect').hidden = connected || cls === 'wait';
  $('disconnect').hidden = !(connected || cls === 'wait');
  for (const b of document.querySelectorAll('[data-cmd], #send-form button')) b.disabled = !connected;
}

async function open(p) {
  port = p;
  await port.open({ baudRate: BAUD });
  lastPortInfo = port.getInfo();
  const enc = new TextEncoderStream();
  enc.readable.pipeTo(port.writable).catch(() => {});
  writer = enc.writable.getWriter();
  const dec = new TextDecoderStream();
  readDone = port.readable.pipeTo(dec.writable).catch(() => {});
  reader = dec.readable.getReader();
  setState('connected', 'on');
  log('connected', 'sys');
  lastJsonMs = 0;
  setTimeout(() => send('J', true), 300);
  readLoop();
}

async function readLoop() {
  let buf = '';
  try {
    for (;;) {
      const { value, done } = await reader.read();
      if (done) break;
      buf += value;
      let i;
      while ((i = buf.indexOf('\n')) >= 0) {
        const line = buf.slice(0, i).replace(/\r$/, '');
        buf = buf.slice(i + 1);
        handleLine(line);
      }
    }
  } catch (e) {
    log(`read error: ${e.message}`, 'sys');
  }
  await close('lost');
}

// reason: 'user' (Disconnect), 'lost' (unplugged, reset) or 'update'.
async function close(reason) {
  if (!port) return;
  const p = port;
  port = null;
  try { await reader?.cancel(); } catch {}
  try { await readDone; } catch {}
  try { await writer?.close(); } catch {}
  try { await p.close(); } catch {}
  reader = writer = readDone = null;
  if (reason === 'user') wantConnected = false;
  setState(wantConnected ? 'waiting for the tracker…' : 'not connected', wantConnected ? 'wait' : 'off');
  log({ user: 'disconnected', lost: 'connection lost', update: 'disconnected for the update' }[reason], 'sys');
  return p;
}

async function send(text, quiet = false) {
  if (!writer) return;
  await writer.write(text);
  if (!quiet) {
    log(text, 'sent');
    telemetry.add('sent', lastStatus?.id, text);
  }
}

function handleLine(line) {
  if (line.startsWith('{')) {
    try {
      const msg = JSON.parse(line);
      if (msg.t === 'status') {
        lastJsonMs = Date.now();
        lastStatus = msg;
        telemetry.add('status', msg.id, msg);
        render();
        log(line, 'json');
        return;
      }
      if (msg.t === 'rx') {
        telemetry.add('rx', lastStatus?.id, msg);
        log(line, 'json');
        return;
      }
    } catch {
      // Not JSON after all (or cut off): show it as text.
    }
  }
  telemetry.add('text', lastStatus?.id, line);
  log(line);
}

// The tracker forgets `J` when it restarts: ask again if the JSON stops.
setInterval(() => {
  if (port && writer && Date.now() - lastJsonMs > 4000) send('J', true);
}, 2000);

// ── Rendering ───────────────────────────────────────────────────────────────
function render() {
  const s = lastStatus;
  if (!s) return;
  const showCoords = $('show-coords').checked;
  const own = s.lat != null ? { lat: s.lat, lon: s.lon } : null;

  $('tracker-id').innerHTML = `<span class="swatch" style="background:${rgb(s.id)}"></span>${s.id}`;
  const fast = s.precise
    ? `, high accuracy (${s.preciseOwn ? `shaken here, ${fmtAge(s.preciseOwn)} left` : 'asked by a nearby tracker'})`
    : '';
  $('s-mode').textContent = `${s.mode}${s.cal ? ' (calibrating)' : ''}${fast}`;
  $('s-hdg').textContent = `${s.hdg.toFixed(0)}°`;
  $('s-tilt').textContent = `${s.tilt.toFixed(0)}°`;
  $('s-bat').innerHTML = batteryHtml(s.bat);
  const gpsFor = s.gpsFor != null ? ` for ${fmtAge(s.gpsFor)}` : '';
  $('s-gps').textContent = `${s.gps ? 'on' : 'standby'}${gpsFor}${s.search ? ', long search' : ''}, ${s.sats} satellites`;
  $('s-fix').textContent = own
    ? `${showCoords ? `${s.lat.toFixed(6)}, ${s.lon.toFixed(6)}, ` : ''}${fmtAge(s.age)} old${s.age > 120 ? ' (too old: ring shows no fix)' : ''}`
    : 'no fix';
  $('s-radio').textContent =
    `sent ${s.tx}${s.txSkip ? ` (${s.txSkip} skipped)` : ''}, received ${s.rx}${s.rxBad ? ` (${s.rxBad} rejected)` : ''}`;
  $('s-duty').textContent = `${(s.dutyMs / 1000).toFixed(1)} s of 360 s per hour`;
  $('s-up').textContent = fmtUptime(s.up);

  const rows = s.peers.map((p) => {
    const v = own && p.lat != null ? vectorTo(own, { lat: p.lat, lon: p.lon }) : null;
    const flags = p.flags ?? 0;
    const tags = [
      flags & FLAG_VIEWING ? 'viewing' : null,
      flags & FLAG_LOW_BATTERY ? 'low bat' : null,
      flags & FLAG_NO_FIX ? 'no fix' : null,
      flags & FLAG_PRECISE ? 'shaken' : null,
      p.heard == null && p.lat != null ? 'relayed' : null,
    ].filter(Boolean);
    const stale = p.age != null && p.age > STALE_AFTER_S;
    return `<tr class="${stale ? 'dim' : ''}">
      <td><span class="swatch" style="background:${rgb(p.id)}"></span>${p.id}</td>
      <td>${v ? fmtDist(v.distance) : p.lat != null ? (showCoords ? `${p.lat.toFixed(6)}, ${p.lon.toFixed(6)}` : 'no own fix') : '–'}</td>
      <td>${v ? `${v.bearing.toFixed(0)}° <span class="dim">${fmtRelative(v.bearing, s.hdg)}</span>` : '–'}</td>
      <td>${p.age != null ? fmtAge(p.age) : '–'}</td>
      <td>${p.heard != null ? `${fmtAge(p.heard)} ago` : '<span class="dim">not directly</span>'}</td>
      <td>${p.rssi != null ? `${p.rssi} dBm` : '–'}</td>
      <td>${tags.map((t) => `<span class="tag">${t}</span>`).join('') || '–'}</td>
      <td>${batteryHtml(p.bat, p.batAge)}</td>
    </tr>`;
  });
  $('peers').tBodies[0].innerHTML = rows.join('') || '<tr><td colspan="8" class="empty">No peers yet</td></tr>';

  if (view === 'radar') renderRadar(s, own);
  else renderMap(s, own);
}

// ── Map and satellite views (Leaflet) ────────────────────────────────────────
// Tiles: OpenStreetMap's standard tiles, and Esri World Imagery for the
// satellite view (OpenStreetMap has no imagery of its own).
let view = localStorage.getItem('view') || 'radar';
let map = null;
let tileLayers = null;
let markers = null;

function ensureMap() {
  if (map) return;
  map = L.map('map', { zoomControl: true });
  tileLayers = {
    map: L.tileLayer('https://tile.openstreetmap.org/{z}/{x}/{y}.png', {
      maxZoom: 19,
      attribution: '&copy; <a href="https://www.openstreetmap.org/copyright">OpenStreetMap</a> contributors',
    }),
    satellite: L.tileLayer('https://server.arcgisonline.com/ArcGIS/rest/services/World_Imagery/MapServer/tile/{z}/{y}/{x}', {
      maxZoom: 19,
      attribution: 'Imagery &copy; Esri, Maxar, Earthstar Geographics, and the GIS User Community',
    }),
  };
  markers = L.layerGroup().addTo(map);
  map.setView([0, 0], 2);
  // Moving the map by hand stops it following the trackers.
  map.on('dragstart', () => {
    $('follow').checked = false;
  });
  map.on('zoomend', () => lastStatus && view !== 'radar' && renderMap(lastStatus, lastStatus.lat != null ? lastStatus : null));
}

function setView(v) {
  view = v;
  localStorage.setItem('view', v);
  for (const b of document.querySelectorAll('[data-view]')) b.classList.toggle('on', b.dataset.view === v);
  const isMap = v !== 'radar';
  $('radar').toggleAttribute('hidden', isMap); // an SVG element has no .hidden property
  $('map').hidden = !isMap;
  $('heading-up-label').hidden = isMap;
  $('follow-label').hidden = !isMap;
  if (isMap) {
    ensureMap();
    for (const [k, layer] of Object.entries(tileLayers)) {
      if (k === v) layer.addTo(map);
      else layer.remove();
    }
    map.invalidateSize();
    fitted = false;
  }
  render();
  if (!lastStatus) $('radar-scale').textContent = isMap ? 'waiting for the tracker' : '';
}

let fitted = false;
function renderMap(s, own) {
  ensureMap();
  markers.clearLayers();
  const points = [];
  const peers = s.peers.filter((p) => p.lat != null);
  for (const p of peers) {
    const ll = [p.lat, p.lon];
    points.push(ll);
    const stale = p.age > STALE_AFTER_S;
    const low = p.bat != null && p.bat < LOW_BATTERY_MV;
    if (own) {
      L.polyline([[own.lat, own.lon], ll], { color: rgb(p.id), weight: 2, dashArray: '4 6', opacity: stale ? 0.4 : 0.9 }).addTo(markers);
    }
    const v = own ? vectorTo(own, p) : null;
    const label = `${p.id}${v ? ` · ${fmtDist(v.distance)}` : ''}${stale ? ` · ${fmtAge(p.age)} old` : ''}${low ? ' · LOW' : ''}`;
    L.circleMarker(ll, {
      radius: 8,
      color: low ? '#e03131' : '#222',
      weight: low ? 3 : 1.5,
      fillColor: rgb(p.id),
      fillOpacity: stale ? 0.35 : 0.95,
    })
      .bindTooltip(label, { permanent: true, direction: 'right', offset: [8, 0], className: 'peer-label' })
      .addTo(markers);
  }
  if (own) {
    const ll = [own.lat, own.lon];
    points.push(ll);
    // Heading: a short line from our position, 40 px long at any zoom.
    const c = map.latLngToContainerPoint(ll);
    const h = rad(s.hdg);
    const tip = map.containerPointToLatLng([c.x + 40 * Math.sin(h), c.y - 40 * Math.cos(h)]);
    L.polyline([ll, tip], { color: '#6c3bd1', weight: 4 }).addTo(markers);
    L.circleMarker(ll, { radius: 9, color: '#fff', weight: 3, fillColor: rgb(s.id), fillOpacity: 1 })
      .bindTooltip(`${s.id} (this tracker)`, { direction: 'right', offset: [10, 0], className: 'peer-label' })
      .addTo(markers);
  }
  if ($('follow').checked && points.length) {
    if (points.length === 1) {
      if (!fitted) map.setView(points[0], 17);
      else map.panTo(points[0], { animate: false });
    } else {
      map.fitBounds(points, { padding: [40, 40], maxZoom: 18, animate: false });
    }
    fitted = true;
  }
  $('radar-scale').textContent = own
    ? peers.length ? '' : 'no peer positions yet'
    : peers.length ? 'no own fix: showing peers only' : 'waiting for a GPS fix';
}

function niceRange(m) {
  for (const r of [50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000, 50000]) if (m <= r) return r;
  return 100000;
}

function renderRadar(s, own) {
  const svg = $('radar');
  const headingUp = $('heading-up').checked;
  const rot = headingUp ? -s.hdg : 0; // screen angle = bearing + rot
  const peers = own
    ? s.peers.filter((p) => p.lat != null).map((p) => ({ ...p, v: vectorTo(own, p) }))
    : [];
  const range = niceRange(Math.max(10, ...peers.map((p) => p.v.distance)));
  const pt = (bearing, r) => {
    const a = rad(bearing + rot);
    return [r * Math.sin(a), -r * Math.cos(a)];
  };
  const parts = [];
  for (const f of [1 / 3, 2 / 3, 1]) parts.push(`<circle class="ring" r="${100 * f}"/>`);
  parts.push('<line class="axis" x1="-100" y1="0" x2="100" y2="0"/><line class="axis" x1="0" y1="-100" x2="0" y2="100"/>');
  const [nx, ny] = pt(0, 106);
  parts.push(`<text class="label" x="${nx}" y="${ny}" text-anchor="middle" dominant-baseline="middle">N</text>`);
  // Forward: straight up in heading-up mode, along the heading otherwise.
  const [fx, fy] = pt(s.hdg, 100);
  const [lx, ly] = pt(s.hdg - 4, 88);
  const [rx, ry] = pt(s.hdg + 4, 88);
  parts.push(`<polygon class="forward" points="${fx},${fy} ${lx},${ly} ${rx},${ry}"/>`);
  parts.push(`<circle r="3" fill="${rgb(s.id)}" stroke="currentColor" stroke-width="0.5"/>`);
  for (const p of peers) {
    const [x, y] = pt(p.v.bearing, (100 * p.v.distance) / range);
    const stale = p.age > STALE_AFTER_S;
    const low = p.bat != null && p.bat < LOW_BATTERY_MV;
    parts.push(
      `<circle cx="${x}" cy="${y}" r="5" fill="${rgb(p.id)}" fill-opacity="${stale ? 0.3 : 1}" stroke="${low ? 'var(--warn)' : 'currentColor'}" stroke-width="${low ? 2 : 0.5}"/>` +
        `<text class="label" x="${x + 7}" y="${y + 3}">${p.id}</text>`,
    );
  }
  svg.innerHTML = parts.join('');
  $('radar-scale').textContent = own
    ? `outer ring ${fmtDist(range)}${peers.length ? '' : ' · no peer positions yet'}`
    : 'waiting for a GPS fix';
}

// ── UI wiring ───────────────────────────────────────────────────────────────
// Shows the profile's hint, and why connecting won't work if it won't.
function applyProfile() {
  $('profile').value = profile ?? '';
  const p = profile ? PROFILES[profile] : null;
  $('profile-hint').textContent = p ? p.hint : '';
  $('profile-hint').hidden = !p;
  let problem = null;
  const detected = detectPlatform();
  if (!p) {
    problem = 'Supported: Chrome on Android and Chrome on a Mac. Pick one of those platforms to try it anyway.';
  } else if (!api().available) {
    problem = `${p.label} needs ${api().name}, which this browser doesn't have. Use Chrome (over HTTPS or from localhost).`;
  } else if (detected && detected !== profile) {
    problem = `This looks like ${PROFILES[detected].label}, but the ${p.label} profile is selected.`;
  }
  $('unsupported').textContent = problem ?? '';
  $('unsupported').hidden = !problem;
  const usable = !!p && api().available;
  $('connect').disabled = !usable;
  $('fw-start').disabled = !fw || !usable;
}

$('profile').addEventListener('change', async () => {
  wantConnected = false;
  if (port) await close('user');
  profile = $('profile').value || null;
  if (profile) localStorage.setItem('profile', profile);
  lastPortInfo = null;
  applyProfile();
});
localStorage.removeItem('transport'); // replaced by the profile

{
  $('connect').addEventListener('click', async () => {
    try {
      const p = await api().requestPort();
      wantConnected = true;
      await open(p);
    } catch (e) {
      if (e.name !== 'NotFoundError') log(`could not connect: ${e.message}`, 'sys');
      if (!port) setState('not connected', 'off');
    }
  });
  $('disconnect').addEventListener('click', async () => {
    wantConnected = false;
    if (port) await close('user');
    else setState('not connected', 'off');
  });
  // A reflash or replug makes the port disappear and come back.
  for (const [name, a] of Object.entries(APIS)) {
    if (!a.available) continue;
    a.onConnect(async (p) => {
      if (name !== apiName() || !wantConnected || port || updating) return;
      const info = p.getInfo();
      if (lastPortInfo && (info.usbVendorId !== lastPortInfo.usbVendorId || info.usbProductId !== lastPortInfo.usbProductId)) return;
      await new Promise((r) => setTimeout(r, 500)); // let the tracker start its USB serial
      try {
        await open(p);
      } catch (err) {
        log(`could not reconnect: ${err.message}`, 'sys');
      }
    });
  }
}

// ── Firmware update ─────────────────────────────────────────────────────────
// Sources: a local .bin, or the builds the Pages workflow publishes in
// firmware/index.json ({commit, built, files: [{id, file, size}]}).
let fw = null; // {image, name, trackerId}

function fwInfo(text, cls = '') {
  $('fw-info').textContent = text;
  $('fw-info').className = `hint left ${cls}`;
}
function fwStatus(text, cls = '') {
  $('fw-status').textContent = text;
  $('fw-status').className = `hint left ${cls}`;
}
function setFirmware(image, name, trackerId) {
  const problem = checkImage(image);
  fw = problem ? null : { image, name, trackerId };
  if (problem) fwInfo(`${name}: ${problem}`, 'error');
  else fwInfo(`${name}: ${(image.length / 1024).toFixed(1)} KB${trackerId != null ? `, for tracker ${trackerId}` : ''}`);
  $('fw-start').disabled = !fw || !profile || !api().available;
}

async function loadManifest() {
  try {
    const r = await fetch('firmware/index.json', { cache: 'no-cache' });
    if (!r.ok) return;
    const m = await r.json();
    for (const f of m.files) {
      const o = document.createElement('option');
      o.value = f.file;
      o.dataset.id = f.id;
      o.textContent = `Tracker ${f.id}, build ${m.commit} (${m.built})`;
      $('fw-source').insertBefore(o, $('fw-source').lastElementChild);
    }
    if (m.files.length) {
      $('fw-source').selectedIndex = 0;
      selectSource();
    }
  } catch {
    // Run locally: no published builds, files only.
  }
}

async function selectSource() {
  const opt = $('fw-source').selectedOptions[0];
  const fromFile = opt.value === 'file';
  $('fw-file').hidden = !fromFile;
  fw = null;
  $('fw-start').disabled = true;
  fwInfo('');
  if (fromFile) {
    if ($('fw-file').files[0]) await loadFile();
    return;
  }
  fwInfo(`downloading ${opt.value}…`);
  try {
    const r = await fetch(`firmware/${opt.value}`, { cache: 'no-cache' });
    if (!r.ok) throw new Error(`HTTP ${r.status}`);
    setFirmware(new Uint8Array(await r.arrayBuffer()), opt.value, Number(opt.dataset.id));
  } catch (e) {
    fwInfo(`could not download ${opt.value}: ${e.message}`, 'error');
  }
}

async function loadFile() {
  const f = $('fw-file').files[0];
  if (!f) return;
  const m = /tracker(\d+)/i.exec(f.name);
  setFirmware(new Uint8Array(await f.arrayBuffer()), f.name, m ? Number(m[1]) : null);
}

// Waits for the bootloader's port to appear among the ports we may use.
async function findBootloaderPort(appInfo, timeoutMs) {
  const deadline = Date.now() + timeoutMs;
  while (Date.now() < deadline) {
    await new Promise((r) => setTimeout(r, 300));
    for (const p of await api().getPorts()) {
      const i = p.getInfo();
      if (i.usbVendorId === FEATHER_VID && (!appInfo || i.usbProductId !== appInfo.usbProductId)) return p;
    }
  }
  return null;
}

// Asks the user to pick the bootloader's port (needs a click of its own).
function pickBootloaderPort() {
  return new Promise((resolve, reject) => {
    const b = $('fw-pick');
    b.hidden = false;
    b.onclick = async () => {
      try {
        resolve(await api().requestPort([FEATHER_VID]));
      } catch (e) {
        reject(e);
      } finally {
        b.hidden = true;
      }
    };
  });
}

async function startUpdate() {
  if (!fw) return;
  const connectedId = lastStatus?.id;
  if (port && fw.trackerId != null && connectedId != null && fw.trackerId !== connectedId &&
      !confirm(`This is tracker ${connectedId}, and the firmware is for tracker ${fw.trackerId}. Its ID and colour will change. Continue?`)) {
    return;
  }
  updating = true;
  $('fw-start').disabled = true;
  $('fw-progress').hidden = false;
  $('fw-progress').value = 0;
  const reconnect = !!port;
  try {
    let boot;
    if (port) {
      fwStatus('restarting the tracker into its bootloader');
      const info = lastPortInfo;
      const appPort = await close('update');
      wantConnected = true;
      await touch1200(appPort);
      boot = await findBootloaderPort(info, 6000);
      if (!boot) {
        fwStatus('The bootloader is up. Click "Select the bootloader port" and pick it (Chrome asks once per device).');
        boot = await pickBootloaderPort();
      }
    } else {
      fwStatus('pick the Feather in its bootloader (double-press reset first)');
      boot = await api().requestPort([FEATHER_VID]);
    }
    await new Promise((r) => setTimeout(r, 300));
    const t0 = Date.now();
    log(`updating over ${api().name}`, 'sys');
    const version = await flash(
      boot,
      fw.image,
      (f, text) => {
        $('fw-progress').value = f;
        fwStatus(text);
      },
      (text) => log(`update: ${text}`, 'sys'),
    );
    const secs = ((Date.now() - t0) / 1000).toFixed(1);
    log(`firmware ${fw.name} written in ${secs} s (bootloader ${version})`, 'sys');
    fwStatus(`Done in ${secs} s: ${fw.name} is running.${reconnect ? ' Reconnecting…' : ''}`, 'done');
    if (reconnect) setState('waiting for the tracker…', 'wait');
  } catch (e) {
    fwStatus(`Update failed: ${e.message}. The Feather stays in its bootloader (red LED pulses): run the update again.`, 'error');
    log(`update failed: ${e.message}`, 'sys');
  } finally {
    updating = false;
    $('fw-start').disabled = !fw;
    $('fw-pick').hidden = true;
  }
  // The tracker may have come back while we were busy.
  if (wantConnected && !port) {
    await new Promise((r) => setTimeout(r, 1500));
    for (const p of await api().getPorts()) {
      const i = p.getInfo();
      if (!port && lastPortInfo && i.usbVendorId === lastPortInfo.usbVendorId && i.usbProductId === lastPortInfo.usbProductId) {
        try { await open(p); } catch {}
      }
    }
  }
}

$('fw-source').addEventListener('change', selectSource);
$('fw-file').addEventListener('change', loadFile);
$('fw-start').addEventListener('click', startUpdate);
loadManifest();

for (const b of document.querySelectorAll('[data-cmd]')) {
  b.addEventListener('click', () => {
    if (b.dataset.confirm && !confirm(b.dataset.confirm)) return;
    send(b.dataset.cmd);
  });
}
$('send-form').addEventListener('submit', (e) => {
  e.preventDefault();
  const t = $('send-text').value;
  if (t) send(t);
  $('send-text').value = '';
});
$('clear-log').addEventListener('click', () => {
  $('log').textContent = '';
  logLines.length = 0;
});
$('save-log').addEventListener('click', () => {
  const blob = new Blob([logLines.join('\n') + '\n'], { type: 'text/plain' });
  const a = document.createElement('a');
  a.href = URL.createObjectURL(blob);
  a.download = `tracker-log-${new Date().toISOString().replace(/[:.]/g, '-')}.txt`;
  a.click();
  URL.revokeObjectURL(a.href);
});
for (const id of ['show-coords', 'heading-up', 'follow']) $(id).addEventListener('change', render);
for (const b of document.querySelectorAll('[data-view]')) b.addEventListener('click', () => setView(b.dataset.view));
setView(view);
applyProfile();

// ── Telemetry ────────────────────────────────────────────────────────────────
const telemetry = new Telemetry();

async function showTelemetryStats() {
  try {
    const s = await telemetry.stats();
    const when = (t) => new Date(t).toLocaleString();
    $('tm-stats').textContent = s.count
      ? `${s.count.toLocaleString()} records, ${when(s.first)} to ${when(s.last)}`
      : 'nothing recorded yet';
  } catch (e) {
    $('tm-stats').textContent = `storage unavailable: ${e.message}`;
  }
}

$('tm-record').checked = telemetry.enabled;
$('tm-record').addEventListener('change', () => telemetry.setEnabled($('tm-record').checked));
$('tm-export').addEventListener('click', async () => {
  const records = await telemetry.all();
  const out = {
    exported: new Date().toISOString(),
    format: 'festival-stalker telemetry v1: kind is status | rx | text | sent; data is the tracker JSON line or text',
    records: records.map((r) => ({ time: new Date(r.t).toISOString(), kind: r.kind, tracker: r.tracker, data: r.data })),
  };
  const blob = new Blob([JSON.stringify(out)], { type: 'application/json' });
  const a = document.createElement('a');
  a.href = URL.createObjectURL(blob);
  a.download = `festival-stalker-telemetry-${new Date().toISOString().replace(/[:.]/g, '-')}.json`;
  a.click();
  URL.revokeObjectURL(a.href);
});
$('tm-clear').addEventListener('click', async () => {
  if (!confirm('Delete all recorded telemetry from this browser? This cannot be undone.')) return;
  await telemetry.clear();
  showTelemetryStats();
});
telemetry.open().then(showTelemetryStats, (e) => {
  $('tm-stats').textContent = `storage unavailable: ${e.message}`;
});
setInterval(showTelemetryStats, 5000);

setState('not connected', 'off');

// For trying the page without a tracker: paste a JSON status line into
// `stalkerFeed('{"t":"status",...}')` in the browser console.
window.stalkerFeed = handleLine;
