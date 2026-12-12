// Telemetry recording in the browser's IndexedDB, for analysis after a test.
//
// Every record: { t: ms since 1970, kind, tracker, data }, where kind is
// "status" (the tracker's JSON status line), "rx" (a packet it received),
// "text" (any other line it printed) or "sent" (a command from the page).
// Records stay in this browser until cleared; nothing is uploaded.

const DB_NAME = 'festival-stalker';
const STORE = 'telemetry';

function request(r) {
  return new Promise((resolve, reject) => {
    r.onsuccess = () => resolve(r.result);
    r.onerror = () => reject(r.error);
  });
}

export class Telemetry {
  constructor() {
    this.db = null;
    this.queue = [];
    this.enabled = localStorage.getItem('telemetry') !== 'off';
  }

  async open() {
    const r = indexedDB.open(DB_NAME, 1);
    r.onupgradeneeded = () => {
      const store = r.result.createObjectStore(STORE, { keyPath: 'id', autoIncrement: true });
      store.createIndex('t', 't');
    };
    this.db = await request(r);
    // Write in batches: one transaction per second, not per line.
    setInterval(() => this.flush(), 1000);
  }

  setEnabled(on) {
    this.enabled = on;
    localStorage.setItem('telemetry', on ? 'on' : 'off');
  }

  add(kind, tracker, data) {
    if (!this.enabled) return;
    this.queue.push({ t: Date.now(), kind, tracker: tracker ?? null, data });
  }

  async flush() {
    if (!this.db || !this.queue.length) return;
    const batch = this.queue;
    this.queue = [];
    const tx = this.db.transaction(STORE, 'readwrite');
    const store = tx.objectStore(STORE);
    for (const rec of batch) store.add(rec);
    await new Promise((resolve, reject) => {
      tx.oncomplete = resolve;
      tx.onerror = () => reject(tx.error);
    });
  }

  // { count, first, last } (times in ms, null when empty).
  async stats() {
    if (!this.db) return { count: 0, first: null, last: null };
    const store = this.db.transaction(STORE).objectStore(STORE);
    const count = await request(store.count());
    if (!count) return { count, first: null, last: null };
    const index = store.index('t');
    const first = await request(index.openCursor(null, 'next'));
    const last = await request(index.openCursor(null, 'prev'));
    return { count, first: first?.value.t ?? null, last: last?.value.t ?? null };
  }

  async all() {
    await this.flush();
    return request(this.db.transaction(STORE).objectStore(STORE).getAll());
  }

  async clear() {
    this.queue = [];
    const tx = this.db.transaction(STORE, 'readwrite');
    await request(tx.objectStore(STORE).clear());
  }
}
