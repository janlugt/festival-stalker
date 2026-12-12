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

using namespace stalker;

namespace {

// ── Settings ───────────────────────────────────────────────────────────────
// Ring orientation per tracker, found with the bringup-ring sketch: the
// physical index of the LED that points along the LSM303's +X axis, and
// whether indices increase clockwise when looking at the LEDs. Each prototype
// is glued together by hand, so each has its own.
const DisplayConfig DISPLAY_CONFIGS[] = {
    {4, false, 60},  // tracker 0: glued the same way as tracker 1
    {4, false, 60},  // tracker 1: measured 2026-12-12
};
static_assert(TRACKER_ID < sizeof(DISPLAY_CONFIGS) / sizeof(DISPLAY_CONFIGS[0]),
              "add a DISPLAY_CONFIGS entry for this TRACKER_ID");
const DisplayConfig DISPLAY_CONFIG = DISPLAY_CONFIGS[TRACKER_ID];
// Compass calibration per tracker, used when flash holds none. A calibration
// with 'c' is saved in flash, but every USB upload erases the whole flash, so
// copy the "Calibration saved" values here to keep them across uploads.
const MagCalibration BUILTIN_CALS[] = {
    {{0, 0, 0}, {1, 1, 1}},                                     // tracker 0: not calibrated yet
    {{0.117f, -0.248f, -0.328f}, {0.984f, 1.137f, 0.906f}},  // tracker 1: 2026-12-12
};
static_assert(TRACKER_ID < sizeof(BUILTIN_CALS) / sizeof(BUILTIN_CALS[0]),
              "add a BUILTIN_CALS entry for this TRACKER_ID");
// Magnetic declination (east positive). About +2.5° in the Netherlands in
// 2026; look it up for other places.
const float MAG_DECLINATION_DEG = 2.5f;

const uint32_t IMU_PERIOD_MS = 50;
const uint32_t FRAME_PERIOD_MS = 50;
const uint32_t STATUS_PERIOD_MS = 1000;
const uint32_t CALIBRATION_MS = 30000;
const float HEADING_ALPHA = 0.25f;
const uint32_t GPS_CARRIED_INTERVAL_MS = 60UL * 1000;
const uint32_t GPS_STATIONARY_INTERVAL_MS = 15UL * 60 * 1000;
const uint32_t GPS_MAX_AWAKE_MS = 45UL * 1000;  // give up on a fix after this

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
AngleFilter heading_filter;
MagCalibration mag_cal = identityCalibration();
MagCalibrator calibrator;
DutyCycleBudget duty(DUTY_CYCLE_LIMIT);

bool imu_ok = false;
bool radio_ok = false;
bool debug = true;
Mode mode = MODE_CARRIED;
uint8_t tx_cycles = 0;
bool calibrating = false;
uint32_t calibration_start_ms = 0;
bool ring_lit = false;
float battery_v = 0;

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
    mag_cal = BUILTIN_CALS[TRACKER_ID];
    Serial.println("Compass calibration: built-in (send 'c' and rotate the tracker to redo it)");
  }
}

void saveCalibration() {
  StoredCalibration s = {CAL_MAGIC, mag_cal};
  cal_store.write(s);
}

void readBattery() {
  battery_v = analogRead(board::VBAT_PIN) * 2.0f * 3.3f / 1024.0f;
}

float trueHeading() { return normalizeDeg(heading_filter.value() + MAG_DECLINATION_DEG); }

uint8_t cyclesNow(uint32_t now) {
  if (mode == MODE_VIEWING || peers.viewerActive(now)) return CYCLES_VIEWING;
  return mode == MODE_CARRIED ? CYCLES_CARRIED : CYCLES_STATIONARY;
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
  if (battery_v > 1.0f && battery_v < board::LOW_BATTERY_V) flags |= FLAG_LOW_BATTERY;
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
    if (debug) Serial.printf("tx %u bytes, %u entries, %lu ms airtime\n", len, packet.count,
                             (unsigned long)airtime);
  }
}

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
    if (debug) {
      Serial.printf("rx from %u: %u entries, %u new, flags 0x%02X, rssi %d snr %.1f\n",
                    packet.sender, packet.count, updated, packet.flags, rssi, snr);
    }
  }
}

void updateImu(uint32_t now) {
  Vec3 a, m;
  if (!imu_ok || !imu.read(&a, &m)) return;
  motion.update(a, now);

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
  // Stay on until the first fix (cold start), and while someone is looking.
  if (!gps.everFixed() || mode == MODE_VIEWING) {
    gps.wake(now);
    return;
  }
  if (gps.awake()) {
    bool got_fix = gps.hasFixSince(gps.stateSinceMs());
    if (got_fix || now - gps.stateSinceMs() > GPS_MAX_AWAKE_MS) gps.standby(now);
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
  if (mode != MODE_VIEWING) {
    if (ring_lit) {
      ring.clear();
      ring.show();
      ring_lit = false;
    }
    return;
  }
  if (!peers.ownKnown()) {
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
    if (!p.known && !p.heard) continue;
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
    Serial.println();
  }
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
      case '?':
      case 'h':
        Serial.println("Commands: c=calibrate compass  x=clear calibration  d=toggle debug  s=status");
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
  }
}
