// Festival Stalker prototype tracker firmware.
//
// Ties the portable core logic (lib/core) to the hardware: GPS, LSM303,
// LoRa and the LED ring. See the README for the design and firmware-proto/
// README.md for building, flashing and the serial commands.
#include <Adafruit_NeoPixel.h>
#include <Arduino.h>
#include <FlashStorage.h>
#include <Wire.h>

#include "board.h"
#include "display.h"
#include "gps.h"
#include "heading.h"
#include "lsm303dlhc.h"
#include "motion.h"
#include "peers.h"
#include "protocol.h"
#include "radio.h"
#include "schedule.h"
#include "stalker_config.h"
#include "tracker_config.h"

using namespace stalker;

namespace {

// ── Settings ───────────────────────────────────────────────────────────────
// Per-tracker ring orientation, compass calibration and declination.
const DisplayConfig& DISPLAY_CONFIG = tracker_config::DISPLAY_CONFIG;
const float MAG_DECLINATION_DEG = tracker_config::MAG_DECLINATION_DEG;

const uint32_t IMU_PERIOD_MS = 50;
const uint32_t FRAME_PERIOD_MS = 50;
const uint32_t STATUS_PERIOD_MS = 1000;
const uint32_t CALIBRATION_MS = 30000;
const float HEADING_ALPHA = 0.25f;
const uint32_t GPS_CARRIED_INTERVAL_MS = 60UL * 1000;
const uint32_t GPS_STATIONARY_INTERVAL_MS = 15UL * 60 * 1000;
const uint32_t GPS_MAX_AWAKE_MS = 45UL * 1000;  // give up on a fix after this...
// ...unless the previous window found nothing: then search this long. After
// a while indoors the receiver needs fresh orbit data, which takes more
// than 45 s of continuous signal; short windows would never get there.
const uint32_t GPS_SEARCH_MS = 5UL * 60 * 1000;

// ── Calibration storage (cleared by every firmware upload) ───────────────
struct StoredCalibration {
  uint32_t magic;
  MagCalibration cal;
};
const uint32_t CAL_MAGIC = 0x314C4143;  // "CAL1"
FlashStorage(cal_store, StoredCalibration);

// ── State ──────────────────────────────────────────────────────────────────
Adafruit_NeoPixel ring(NUM_LEDS, board::RING_PIN, NEO_GRB + NEO_KHZ800);
Lsm303dlhc imu;
Gps gps;
Radio radio;
PeerTable peers(TRACKER_ID);
MotionTracker motion;
ShakeDetector shake;
AngleFilter heading_filter;
MagCalibration mag_cal = identityCalibration();
MagCalibrator calibrator;
DutyCycleBudget duty(DUTY_CYCLE_LIMIT);

bool imu_ok = false;
bool radio_ok = false;
bool debug = true;
bool json = false;  // one JSON status line per second, for the web page
Mode mode = MODE_CARRIED;
uint8_t tx_cycles = 0;
bool calibrating = false;
uint32_t calibration_start_ms = 0;
bool ring_lit = false;
float battery_v = 0;

bool gps_search = false;    // the last GPS window ended without a fix
bool shaken = false;        // we were shaken (asked for high accuracy)...
uint32_t shaken_ms = 0;     // ...at this time

uint32_t last_imu_ms = 0, last_frame_ms = 0, last_status_ms = 0;
uint32_t next_tx_ms = 0;
uint32_t tx_count = 0, rx_count = 0, rx_rejected = 0, tx_skipped = 0;

// ── Helpers ────────────────────────────────────────────────────────────────
void loadCalibration() {
  StoredCalibration s = cal_store.read();
  if (s.magic == CAL_MAGIC) {
    mag_cal = s.cal;
    Serial.println("Compass calibration loaded from flash");
  } else {
    mag_cal = tracker_config::BUILTIN_CAL;
    Serial.println("Compass calibration: built-in (send 'c' and rotate the tracker to redo it)");
  }
}

void saveCalibration() {
  StoredCalibration s = {CAL_MAGIC, mag_cal};
  cal_store.write(s);
}

void readBattery() {
  float v = analogRead(board::VBAT_PIN) * 2.0f * 3.3f / 1024.0f;
  // The reading jumps by ~0.1 V with the radio and LED load: smooth it.
  battery_v = battery_v < 1.0f ? v : 0.8f * battery_v + 0.2f * v;
  if (battery_v > 1.0f) peers.setOwnBattery((uint16_t)(battery_v * 1000.0f + 0.5f), millis());
}

float trueHeading() { return normalizeDeg(heading_filter.value() + MAG_DECLINATION_DEG); }

// High accuracy (GPS on, send every cycle): we were shaken in the last
// PRECISE_MS, or a shaken tracker nearby asked for it.
uint32_t ownPreciseLeftMs(uint32_t now) {
  if (!shaken || now - shaken_ms >= PRECISE_MS) return 0;
  return PRECISE_MS - (now - shaken_ms);
}
bool precise(uint32_t now) { return ownPreciseLeftMs(now) > 0 || peers.preciseRequested(now); }

uint8_t cyclesNow(uint32_t now) {
  if (precise(now)) return CYCLES_PRECISE;
  return mode == MODE_STATIONARY ? CYCLES_STATIONARY : CYCLES_CARRIED;
}

void scheduleTx(uint32_t now) {
  tx_cycles = cyclesNow(now);
  if (gps.timeSynced(now)) {
    next_tx_ms = now + msUntilSlot(gps.utcMsOfDay(now), TRACKER_ID, tx_cycles);
  } else {
    // No GPS time yet: send at a random point in the period (ALOHA).
    next_tx_ms = now + BASE_CYCLE_MS * (tx_cycles - 1) + random(BASE_CYCLE_MS);
  }
}

void transmit(uint32_t now) {
  uint8_t flags = 0;
  if (mode == MODE_VIEWING) flags |= FLAG_VIEWING;
  if (ownPreciseLeftMs(now) > 0) flags |= FLAG_PRECISE;
  if (battery_v > 1.0f && battery_v * 1000.0f < LOW_BATTERY_MV) flags |= FLAG_LOW_BATTERY;
  Packet packet;
  peers.fillPacket(&packet, flags, now);
  uint8_t buf[MAX_PACKET_LEN];
  uint8_t len = encodePacket(packet, buf, sizeof(buf));
  if (len == 0) return;

  uint32_t airtime = loraAirtimeMs(len, board::LORA_SF, board::LORA_BW_HZ, board::LORA_CR_DENOM,
                                   board::LORA_PREAMBLE);
  if (!duty.allows(airtime, now)) {
    tx_skipped++;
    if (debug) Serial.println("tx skipped: duty-cycle budget used up");
    return;
  }
  if (radio.send(buf, len)) {
    duty.record(airtime, now);
    tx_count++;
    if (debug) Serial.printf("tx %u bytes, %u pos, %u bat, %lu ms airtime\n", len, packet.count,
                             packet.battery_count, (unsigned long)airtime);
  }
}

void printRxJson(const Packet& p, int16_t rssi, float snr);

void handleRadio(uint32_t now) {
  uint8_t buf[MAX_PACKET_LEN];
  uint8_t len;
  int16_t rssi;
  float snr;
  while (radio.poll(buf, &len, &rssi, &snr)) {
    Packet packet;
    if (!decodePacket(buf, len, &packet)) {
      rx_rejected++;
      continue;
    }
    uint8_t updated = peers.merge(packet, rssi, now);
    rx_count++;
    if (json) printRxJson(packet, rssi, snr);
    if (debug) {
      Serial.printf("rx from %u: %u pos (%u new), %u bat, flags 0x%02X, rssi %d snr %.1f\n",
                    packet.sender, packet.count, updated, packet.battery_count, packet.flags, rssi, snr);
    }
  }
}

void updateImu(uint32_t now) {
  Vec3 a, m;
  if (!imu_ok || !imu.read(&a, &m)) return;
  motion.update(a, now);
  if (!calibrating && shake.update(a, now)) {
    shaken = true;
    shaken_ms = now;
    if (debug) Serial.println("shake: high accuracy for 3 min, for trackers within 100 m");
  }

  if (calibrating) {
    calibrator.add(m);
    if (now - calibration_start_ms >= CALIBRATION_MS) {
      calibrating = false;
      if (calibrator.good()) {
        mag_cal = calibrator.result();
        saveCalibration();
        Serial.printf("Calibration saved: offset %.3f %.3f %.3f, scale %.3f %.3f %.3f\n",
                      mag_cal.offset.x, mag_cal.offset.y, mag_cal.offset.z, mag_cal.scale.x,
                      mag_cal.scale.y, mag_cal.scale.z);
      } else {
        Serial.println("Calibration failed: not rotated enough in all directions. Try again.");
      }
    }
  }
  heading_filter.update(headingDeg(a, applyCalibration(m, mag_cal)), HEADING_ALPHA);
}

void updateGpsPower(uint32_t now) {
  // Stay on until the first fix (cold start), while someone looks at the
  // ring, and in high accuracy mode.
  if (!gps.everFixed() || mode == MODE_VIEWING || precise(now)) {
    gps.wake(now);
    if (gps.hasFixSince(now - 2000)) gps_search = false;
    return;
  }
  if (gps.awake()) {
    bool got_fix = gps.hasFixSince(gps.stateSinceMs());
    uint32_t limit = gps_search ? GPS_SEARCH_MS : GPS_MAX_AWAKE_MS;
    if (got_fix || now - gps.stateSinceMs() > limit) {
      gps_search = !got_fix;
      if (debug && !got_fix) Serial.println("gps: no fix in this window, searching longer next time");
      gps.standby(now);
    }
  } else {
    uint32_t interval = mode == MODE_CARRIED ? GPS_CARRIED_INTERVAL_MS : GPS_STATIONARY_INTERVAL_MS;
    if (now - gps.stateSinceMs() >= interval) gps.wake(now);
  }
}

void showFrame(const Rgb* frame) {
  for (uint8_t i = 0; i < NUM_LEDS; i++) ring.setPixelColor(i, frame[i].r, frame[i].g, frame[i].b);
  ring.show();
  ring_lit = true;
}

void render(uint32_t now) {
  Rgb frame[NUM_LEDS];
  if (calibrating) {
    renderCalibrating(now, DISPLAY_CONFIG, frame);
    showFrame(frame);
    return;
  }
  if (shaken && now - shaken_ms < PRECISE_PULSE_MS) {
    // Confirm the shake: the whole ring fades in and out twice in our color.
    float phase = (float)(now - shaken_ms) / PRECISE_PULSE_MS;  // 0..1
    float level = 0.5f - 0.5f * cosf(phase * 4.0f * (float)M_PI);  // two smooth bumps
    level = level * level / 6.0f;  // perceptually smoother, and dim
    Rgb c = trackerColor(TRACKER_ID);
    Rgb lit = {(uint8_t)(c.r * level), (uint8_t)(c.g * level), (uint8_t)(c.b * level)};
    for (uint8_t i = 0; i < NUM_LEDS; i++) frame[i] = lit;
    showFrame(frame);
    return;
  }
  if (mode != MODE_VIEWING) {
    if (ring_lit) {
      ring.clear();
      ring.show();
      ring_lit = false;
    }
    return;
  }
  if (!peers.ownFresh(now)) {
    // No fix, or too old to point the right way.
    renderNoFix(now, DISPLAY_CONFIG, frame);
  } else {
    renderPeers(peers, trueHeading(), now, DISPLAY_CONFIG, frame);
    if (peers.knownOthers() == 0 && (now / 1000) % 2 == 0) {
      // Nobody around yet: blink our own color straight ahead.
      Rgb c = trackerColor(TRACKER_ID);
      uint8_t led = physicalLed(0, DISPLAY_CONFIG);
      frame[led].r = c.r / 16;
      frame[led].g = c.g / 16;
      frame[led].b = c.b / 16;
    }
  }
  showFrame(frame);
}

void printStatus(uint32_t now) {
  Serial.printf("[%lus] %s tilt %.0f hdg %.0f | gps %s", (unsigned long)(now / 1000),
                modeName(mode), motion.tilt(), trueHeading(), gps.awake() ? "on" : "standby");
  const Peer& self = peers.peer(TRACKER_ID);
  if (self.known) {
    Serial.printf(" fix %.6f,%.6f age %lus sats %lu", self.pos.lat_e7 * 1e-7, self.pos.lon_e7 * 1e-7,
                  (unsigned long)(peers.ageMs(TRACKER_ID, now) / 1000), (unsigned long)gps.satellites());
  } else {
    Serial.print(" no fix");
  }
  Serial.printf(" | tx %lu/%u cyc rx %lu duty %lus | bat %.2fV\n", (unsigned long)tx_count, tx_cycles,
                (unsigned long)rx_count, (unsigned long)(duty.usedMs(now) / 1000), battery_v);
  for (uint8_t id = 0; id < MAX_TRACKERS; id++) {
    if (id == TRACKER_ID) continue;
    const Peer& p = peers.peer(id);
    if (!p.known && !p.heard && !p.battery_known) continue;
    Serial.printf("    peer %u:", id);
    if (p.known && self.known) {
      Vector v = vectorTo(self.pos, p.pos);
      Serial.printf(" %.0f m at %.0f deg, age %lus", v.distance_m, v.bearing_deg,
                    (unsigned long)(peers.ageMs(id, now) / 1000));
    } else if (p.known) {
      Serial.printf(" position age %lus", (unsigned long)(peers.ageMs(id, now) / 1000));
    }
    if (p.heard) {
      Serial.printf(" | heard %lus ago, rssi %d, flags 0x%02X", (unsigned long)((now - p.heard_ms) / 1000),
                    p.rssi, p.flags);
    }
    if (p.battery_known) {
      Serial.printf(" | bat %.2fV%s age %lus", p.battery_mv / 1000.0f, peers.batteryLow(id) ? " LOW" : "",
                    (unsigned long)(peers.batteryAgeMs(id, now) / 1000));
    }
    Serial.println();
  }
}

// One status line as JSON, for the Web Serial page (web/). Printed in small
// pieces: the SAMD core's printf truncates at 79 characters.
void printJson(uint32_t now) {
  const Peer& self = peers.peer(TRACKER_ID);
  Serial.printf("{\"t\":\"status\",\"id\":%d,\"up\":%lu", TRACKER_ID, (unsigned long)(now / 1000));
  Serial.printf(",\"mode\":\"%s\",\"tilt\":%.0f,\"hdg\":%.1f", modeName(mode), motion.tilt(),
                trueHeading());
  Serial.printf(",\"cal\":%s,\"gps\":%s,\"sats\":%lu", calibrating ? "true" : "false",
                gps.awake() ? "true" : "false", (unsigned long)gps.satellites());
  Serial.printf(",\"gpsFor\":%lu,\"search\":%s,\"nudges\":%lu",
                (unsigned long)((now - gps.stateSinceMs()) / 1000), gps_search ? "true" : "false",
                (unsigned long)gps.nudges());
  Serial.printf(",\"precise\":%s,\"preciseOwn\":%lu,\"cycles\":%u", precise(now) ? "true" : "false",
                (unsigned long)(ownPreciseLeftMs(now) / 1000), tx_cycles);
  if (self.known) {
    Serial.printf(",\"lat\":%.7f,\"lon\":%.7f", self.pos.lat_e7 * 1e-7, self.pos.lon_e7 * 1e-7);
    Serial.printf(",\"age\":%lu", (unsigned long)(peers.ageMs(TRACKER_ID, now) / 1000));
  }
  Serial.printf(",\"bat\":%u,\"tx\":%lu,\"txSkip\":%lu", (unsigned)(battery_v * 1000.0f + 0.5f),
                (unsigned long)tx_count, (unsigned long)tx_skipped);
  Serial.printf(",\"rx\":%lu,\"rxBad\":%lu,\"dutyMs\":%lu", (unsigned long)rx_count,
                (unsigned long)rx_rejected, (unsigned long)duty.usedMs(now));
  Serial.print(",\"peers\":[");
  bool first = true;
  for (uint8_t id = 0; id < MAX_TRACKERS; id++) {
    if (id == TRACKER_ID) continue;
    const Peer& p = peers.peer(id);
    if (!p.known && !p.heard && !p.battery_known) continue;
    Serial.printf("%s{\"id\":%u", first ? "" : ",", id);
    first = false;
    if (p.known) {
      Serial.printf(",\"lat\":%.7f,\"lon\":%.7f", p.pos.lat_e7 * 1e-7, p.pos.lon_e7 * 1e-7);
      Serial.printf(",\"age\":%lu", (unsigned long)(peers.ageMs(id, now) / 1000));
    }
    if (p.heard) {
      Serial.printf(",\"heard\":%lu,\"rssi\":%d,\"flags\":%u",
                    (unsigned long)((now - p.heard_ms) / 1000), p.rssi, p.flags);
    }
    if (p.battery_known) {
      Serial.printf(",\"bat\":%u,\"batAge\":%lu", p.battery_mv,
                    (unsigned long)(peers.batteryAgeMs(id, now) / 1000));
    }
    Serial.print("}");
  }
  Serial.println("]}");
}

// A received packet as one JSON line, for the web page's telemetry:
// {"t":"rx","from":1,"rssi":-60,"snr":9.5,"flags":0,
//  "pos":[[id,lat,lon,age_s],...],"bat":[[id,mV,age_s],...]}
void printRxJson(const Packet& p, int16_t rssi, float snr) {
  Serial.printf("{\"t\":\"rx\",\"from\":%u,\"rssi\":%d,\"snr\":%.1f,\"flags\":%u,\"pos\":[", p.sender,
                rssi, snr, p.flags);
  for (uint8_t i = 0; i < p.count; i++) {
    const Entry& e = p.entries[i];
    Serial.printf("%s[%u,%.7f,%.7f,%u]", i ? "," : "", e.id, e.pos.lat_e7 * 1e-7, e.pos.lon_e7 * 1e-7,
                  e.age_s);
  }
  Serial.print("],\"bat\":[");
  for (uint8_t i = 0; i < p.battery_count; i++) {
    const BatteryEntry& b = p.batteries[i];
    Serial.printf("%s[%u,%u,%u]", i ? "," : "", b.id, b.mv, b.age_s);
  }
  Serial.println("]}");
}

void handleSerial(uint32_t now) {
  while (Serial.available()) {
    switch (Serial.read()) {
      case 'c':
        calibrator.reset();
        calibrating = true;
        calibration_start_ms = now;
        Serial.println("Calibrating for 30 s: rotate the tracker slowly through every orientation");
        break;
      case 'x':
        mag_cal = identityCalibration();
        saveCalibration();
        Serial.println("Calibration cleared");
        break;
      case 'd':
        debug = !debug;
        Serial.printf("Debug output %s\n", debug ? "on" : "off");
        break;
      case 's':
        printStatus(now);
        break;
      case 'p':  // same as shaking the tracker
        shaken = true;
        shaken_ms = now;
        Serial.println("High accuracy for 3 min, for trackers within 100 m");
        break;
      case 'J':
        json = true;
        break;
      case 'j':
        json = false;
        break;
      case '?':
      case 'h':
        Serial.println("Commands: c=calibrate compass  x=clear calibration  d=toggle debug");
        Serial.println("          s=status  J/j=JSON status lines on/off  p=high accuracy (like a shake)");
        break;
      default:
        break;
    }
  }
}

}  // namespace

void setup() {
  Serial.begin(115200);
  uint32_t start = millis();
  while (!Serial && millis() - start < 2000) {
  }
  pinMode(board::LED_PIN, OUTPUT);
  ring.begin();
  ring.clear();
  ring.show();

  Rgb color = trackerColor(TRACKER_ID);
  Serial.printf("\nFestival Stalker prototype, tracker %d (color %u,%u,%u)\n", TRACKER_ID, color.r,
                color.g, color.b);

  imu_ok = imu.begin();
  if (!imu_ok) Serial.println("LSM303 not found: check wiring (see docs/hardware.md)");
  loadCalibration();

  gps.begin();
  radio_ok = radio.begin();
  if (!radio_ok) Serial.println("LoRa radio init failed");

  randomSeed(analogRead(A0) ^ (TRACKER_ID * 7919));
  readBattery();
  scheduleTx(millis());
  Serial.println("Send '?' for commands");
}

void loop() {
  uint32_t now = millis();
  handleSerial(now);

  gps.poll(now);
  LatLon pos;
  uint32_t fix_ms;
  if (gps.takeFix(&pos, &fix_ms)) peers.setOwn(pos, fix_ms);

  if (radio_ok) handleRadio(now);

  if (now - last_imu_ms >= IMU_PERIOD_MS) {
    last_imu_ms = now;
    updateImu(now);
    if (motion.mode() != mode) {
      mode = motion.mode();
      if (debug) Serial.printf("mode: %s\n", modeName(mode));
      scheduleTx(now);
    }
  }
  if (cyclesNow(now) != tx_cycles) scheduleTx(now);
  updateGpsPower(now);

  if (radio_ok && (int32_t)(now - next_tx_ms) >= 0) {
    transmit(now);
    scheduleTx(millis());
  }

  if (now - last_frame_ms >= FRAME_PERIOD_MS) {
    last_frame_ms = now;
    render(now);
  }

  if (now - last_status_ms >= STATUS_PERIOD_MS) {
    last_status_ms = now;
    peers.expire(now);
    readBattery();
    digitalWrite(board::LED_PIN, (now / 1000) % 2 == 0 && !peers.ownKnown());  // blink until first fix
    if (debug) printStatus(now);
    if (json) printJson(now);
  }
}
