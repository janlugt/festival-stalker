// Native tests for lib/core. Run with `make test` from firmware-proto/.
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "display.h"
#include "geo.h"
#include "heading.h"
#include "motion.h"
#include "peers.h"
#include "protocol.h"
#include "schedule.h"
#include "stalker_config.h"

using namespace stalker;

static int failures = 0;
static int checks = 0;

#define CHECK(cond)                                                    \
  do {                                                                 \
    checks++;                                                          \
    if (!(cond)) {                                                     \
      failures++;                                                      \
      printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);         \
    }                                                                  \
  } while (0)

#define CHECK_NEAR(a, b, tol)                                                          \
  do {                                                                                 \
    checks++;                                                                          \
    double _a = (a), _b = (b);                                                         \
    if (fabs(_a - _b) > (tol)) {                                                       \
      failures++;                                                                      \
      printf("  FAIL %s:%d: %s = %g, expected %g ± %g\n", __FILE__, __LINE__, #a, _a, \
             _b, (double)(tol));                                                       \
    }                                                                                  \
  } while (0)

// Angular difference in degrees, [-180, 180).
static double angleDiff(double a, double b) {
  double d = fmod(a - b + 540.0, 360.0) - 180.0;
  return d;
}

#define CHECK_ANGLE(a, b, tol) CHECK_NEAR(angleDiff((a), (b)), 0.0, (tol))

static LatLon ll(double lat, double lon) {
  LatLon p = {(int32_t)lround(lat * 1e7), (int32_t)lround(lon * 1e7)};
  return p;
}

// ── geo ──────────────────────────────────────────────────────────────────
static void test_geo() {
  CHECK_NEAR(normalizeDeg(-90), 270, 1e-4);
  CHECK_NEAR(normalizeDeg(720), 0, 1e-4);

  LatLon a = ll(52.0, 5.0);
  // 0.001° latitude ≈ 111.2 m due north.
  Vector n = vectorTo(a, ll(52.001, 5.0));
  CHECK_NEAR(n.distance_m, 111.2, 0.5);
  CHECK_ANGLE(n.bearing_deg, 0, 0.1);
  // Due east: 0.001° longitude at 52° ≈ 68.5 m.
  Vector e = vectorTo(a, ll(52.0, 5.001));
  CHECK_NEAR(e.distance_m, 68.5, 0.5);
  CHECK_ANGLE(e.bearing_deg, 90, 0.1);
  CHECK_ANGLE(vectorTo(a, ll(51.999, 5.0)).bearing_deg, 180, 0.1);
  CHECK_ANGLE(vectorTo(a, ll(52.0, 4.999)).bearing_deg, 270, 0.1);
  // ~1 km to the north-east.
  Vector ne = vectorTo(a, ll(52.00636, 5.01033));
  CHECK_NEAR(ne.distance_m, 1000, 10);
  CHECK_ANGLE(ne.bearing_deg, 45, 1);
  // Across the antimeridian takes the short way.
  Vector am = vectorTo(ll(0, 179.9995), ll(0, -179.9995));
  CHECK_NEAR(am.distance_m, 111.2, 0.5);
  CHECK_ANGLE(am.bearing_deg, 90, 0.1);

  CHECK(ledForAngle(0, 16) == 0);
  CHECK(ledForAngle(11, 16) == 0);
  CHECK(ledForAngle(12, 16) == 1);
  CHECK(ledForAngle(90, 16) == 4);
  CHECK(ledForAngle(-11, 16) == 0);
  CHECK(ledForAngle(-12, 16) == 15);
  CHECK(ledForAngle(359, 16) == 0);
  CHECK(ledForAngle(180, 16) == 8);

  CHECK_NEAR(brightnessForDistance(10), 1.0, 1e-6);
  CHECK_NEAR(brightnessForDistance(50), 1.0, 1e-6);
  CHECK_NEAR(brightnessForDistance(5000), DIMMEST_LEVEL, 1e-6);
  float mid = brightnessForDistance(223.6f);  // geometric middle of 50..1000
  CHECK_NEAR(mid, (1.0 + DIMMEST_LEVEL) / 2, 0.01);
  CHECK(brightnessForDistance(100) > brightnessForDistance(200));
}

// ── protocol ─────────────────────────────────────────────────────────────
static void test_protocol() {
  Packet p;
  p.sender = 2;
  p.flags = FLAG_VIEWING;
  p.count = 2;
  p.entries[0].id = 2;
  p.entries[0].pos = ll(52.123456, 5.654321);
  p.entries[0].age_s = 0;
  p.entries[1].id = 4;
  p.entries[1].pos = ll(-33.9, -70.7);
  p.entries[1].age_s = 65535;
  p.battery_count = 2;
  p.batteries[0].id = 2;
  p.batteries[0].mv = 3871;
  p.batteries[0].age_s = 0;
  p.batteries[1].id = 6;
  p.batteries[1].mv = 6000;  // clamped to 5.05 V
  p.batteries[1].age_s = 1200;

  uint8_t buf[MAX_PACKET_LEN];
  uint8_t len = encodePacket(p, buf, sizeof(buf));
  CHECK(len == HEADER_LEN + 2 * ENTRY_LEN + 2 * BATTERY_LEN);
  CHECK(buf[0] == 'F' && buf[1] == 'S' && buf[2] == PROTOCOL_VERSION && buf[5] == 2);

  Packet q;
  CHECK(decodePacket(buf, len, &q));
  CHECK(q.sender == 2 && q.flags == FLAG_VIEWING && q.count == 2);
  CHECK(q.entries[0].pos.lat_e7 == p.entries[0].pos.lat_e7);
  CHECK(q.entries[0].pos.lon_e7 == p.entries[0].pos.lon_e7);
  CHECK(q.entries[1].id == 4 && q.entries[1].age_s == 65535);
  CHECK(q.entries[1].pos.lat_e7 == p.entries[1].pos.lat_e7);
  CHECK(q.entries[1].pos.lon_e7 == p.entries[1].pos.lon_e7);
  CHECK(q.battery_count == 2);
  CHECK(q.batteries[0].id == 2 && q.batteries[0].mv == 3870 && q.batteries[0].age_s == 0);  // 10 mV steps
  CHECK(q.batteries[1].id == 6 && q.batteries[1].mv == 5050 && q.batteries[1].age_s == 1200);

  // Little-endian on the wire: lat of entry 0 starts at byte 7 (after its id).
  int32_t lat = p.entries[0].pos.lat_e7;
  CHECK(buf[6] == 2 && buf[7] == (uint8_t)lat && buf[10] == (uint8_t)(lat >> 24));
  // Battery entries follow the positions: id, level, age.
  uint8_t* b = buf + HEADER_LEN + 2 * ENTRY_LEN;
  CHECK(b[0] == 2 && b[1] == 137 && b[2] == 0 && b[3] == 0);
  CHECK(b[4] == 6 && b[5] == 255 && b[6] == (uint8_t)1200 && b[7] == (uint8_t)(1200 >> 8));

  // Positions only, no batteries: decodes with an empty battery list.
  Packet only_pos = p;
  only_pos.battery_count = 0;
  uint8_t len_pos = encodePacket(only_pos, buf, sizeof(buf));
  CHECK(len_pos == HEADER_LEN + 2 * ENTRY_LEN);
  CHECK(decodePacket(buf, len_pos, &q) && q.count == 2 && q.battery_count == 0);
  // Batteries only (a tracker without a fix).
  Packet only_bat = p;
  only_bat.count = 0;
  uint8_t len_bat = encodePacket(only_bat, buf, sizeof(buf));
  CHECK(len_bat == HEADER_LEN + 2 * BATTERY_LEN);
  CHECK(decodePacket(buf, len_bat, &q) && q.count == 0 && q.battery_count == 2 && q.batteries[1].id == 6);

  // A full packet: 8 positions and 8 batteries is 6 + 88 + 32 = 126 bytes.
  p.count = MAX_TRACKERS;
  p.battery_count = MAX_TRACKERS;
  for (uint8_t i = 0; i < MAX_TRACKERS; i++) {
    p.entries[i].id = i;
    p.entries[i].pos = ll(52, 5);
    p.entries[i].age_s = i;
    p.batteries[i].id = i;
    p.batteries[i].mv = 3700;
    p.batteries[i].age_s = i;
  }
  CHECK(MAX_PACKET_LEN == 126);
  CHECK(encodePacket(p, buf, sizeof(buf)) == 126);
  CHECK(encodePacket(p, buf, 125) == 0);
  // Back to the small packet (2 positions, 2 batteries) for the rejection tests.
  only_pos.battery_count = 2;
  len = encodePacket(only_pos, buf, sizeof(buf));

  // Rejections.
  uint8_t bad[MAX_PACKET_LEN];
  memcpy(bad, buf, len);
  CHECK(!decodePacket(bad, 5, &q));            // too short
  CHECK(!decodePacket(bad, len - 1, &q));      // not a whole battery entry
  bad[5] = 3;
  CHECK(!decodePacket(bad, len, &q));          // position count past the end
  memcpy(bad, buf, len);
  bad[5] = MAX_TRACKERS + 1;
  CHECK(!decodePacket(bad, len, &q));          // position count too large
  bad[0] = 'X';
  CHECK(!decodePacket(bad, len, &q));          // magic
  memcpy(bad, buf, len);
  bad[2] = 99;
  CHECK(!decodePacket(bad, len, &q));          // version
  memcpy(bad, buf, len);
  bad[3] = MAX_TRACKERS;
  CHECK(!decodePacket(bad, len, &q));          // sender out of range
  memcpy(bad, buf, len);
  bad[HEADER_LEN] = 200;
  CHECK(!decodePacket(bad, len, &q));          // entry id out of range
  memcpy(bad, buf, len);
  bad[HEADER_LEN + 2 * ENTRY_LEN] = MAX_TRACKERS;
  CHECK(!decodePacket(bad, len, &q));          // battery id out of range
  memcpy(bad, buf, len);
  bad[5] = 0;
  CHECK(decodePacket(bad, HEADER_LEN, &q) && q.count == 0 && q.battery_count == 0);  // header only is fine
}

// ── peers ────────────────────────────────────────────────────────────────
static Packet makePacket(uint8_t sender, uint8_t flags) {
  Packet p;
  memset(&p, 0, sizeof(p));
  p.sender = sender;
  p.flags = flags;
  return p;
}

static void addEntry(Packet* p, uint8_t id, LatLon pos, uint16_t age_s) {
  Entry& e = p->entries[p->count++];
  e.id = id;
  e.pos = pos;
  e.age_s = age_s;
}

static void addBattery(Packet* p, uint8_t id, uint16_t mv, uint16_t age_s) {
  BatteryEntry& b = p->batteries[p->battery_count++];
  b.id = id;
  b.mv = mv;
  b.age_s = age_s;
}

static void test_peers() {
  PeerTable t(1);
  CHECK(!t.ownKnown());
  CHECK(t.knownOthers() == 0);

  // No fix yet: the packet says so and has no entries.
  Packet out;
  t.fillPacket(&out, 0, 1000);
  CHECK(out.count == 0 && out.battery_count == 0 && (out.flags & FLAG_NO_FIX));
  // Without a fix, the battery still goes out.
  t.setOwnBattery(3950, 1000);
  t.fillPacket(&out, 0, 4000);
  CHECK(out.count == 0 && out.battery_count == 1);
  CHECK(out.batteries[0].id == 1 && out.batteries[0].mv == 3950 && out.batteries[0].age_s == 3);

  uint32_t now = 100000;
  t.setOwn(ll(52, 5), now - 2000);
  CHECK(t.ownKnown());

  // Tracker 0 tells us about itself (fresh) and about 2 (30 s old), and
  // something about us (ignored).
  Packet p = makePacket(0, 0);
  addEntry(&p, 0, ll(52.001, 5), 0);
  addEntry(&p, 2, ll(52.002, 5), 30);
  addEntry(&p, 1, ll(10, 10), 0);
  CHECK(t.merge(p, -80, now) == 2);
  CHECK(t.knownOthers() == 2);
  CHECK(t.peer(1).pos.lat_e7 == ll(52, 5).lat_e7);  // own position untouched
  CHECK(t.peer(0).heard && t.peer(0).rssi == -80);
  CHECK(t.ageMs(2, now) == 30000);

  // An older report about 2 doesn't replace the newer one...
  Packet older = makePacket(3, 0);
  addEntry(&older, 2, ll(40, 5), 60);
  CHECK(t.merge(older, -90, now + 1000) == 0);
  CHECK(t.peer(2).pos.lat_e7 == ll(52.002, 5).lat_e7);
  // ...but a newer one does.
  Packet newer = makePacket(3, 0);
  addEntry(&newer, 2, ll(52.003, 5), 5);
  CHECK(t.merge(newer, -90, now + 1000) == 1);
  CHECK(t.peer(2).pos.lat_e7 == ll(52.003, 5).lat_e7);
  CHECK(t.peer(3).heard && !t.peer(3).known);  // heard, but sent no own entry

  // Our packet: own entry first, then 0 and 2, with ages.
  t.fillPacket(&out, FLAG_VIEWING, now + 3000);
  CHECK(out.sender == 1 && out.flags == FLAG_VIEWING);
  CHECK(out.count == 3);
  CHECK(out.entries[0].id == 1 && out.entries[0].age_s == 5);
  CHECK(out.entries[1].id == 0 && out.entries[1].age_s == 3);
  CHECK(out.entries[2].id == 2 && out.entries[2].age_s == 7);

  // Packets from ourselves (echoes) are ignored entirely.
  Packet echo = makePacket(1, FLAG_VIEWING);
  addEntry(&echo, 5, ll(1, 1), 0);
  CHECK(t.merge(echo, -50, now) == 0);
  CHECK(!t.peer(5).known);

  // Battery reports: own and relayed, newest wins, never about ourselves.
  PeerTable bt(1);
  bt.setOwnBattery(4000, now);
  Packet bp = makePacket(0, 0);
  addBattery(&bp, 0, 3400, 0);    // tracker 0 is almost empty
  addBattery(&bp, 2, 3900, 600);  // relayed: 2 had 3.9 V ten minutes ago
  addBattery(&bp, 1, 3000, 0);    // about us: ignored
  bt.merge(bp, -80, now);
  CHECK(bt.peer(0).battery_known && bt.peer(0).battery_mv == 3400 && bt.batteryLow(0));
  CHECK(bt.peer(2).battery_known && bt.batteryAgeMs(2, now) == 600000 && !bt.batteryLow(2));
  CHECK(bt.peer(1).battery_mv == 4000);
  CHECK(!bt.peer(0).known);  // a battery report alone gives no position
  Packet old_bat = makePacket(3, 0);
  addBattery(&old_bat, 2, 4100, 900);  // older than what we have
  bt.merge(old_bat, -80, now);
  CHECK(bt.peer(2).battery_mv == 3900);
  Packet new_bat = makePacket(3, 0);
  addBattery(&new_bat, 2, 3800, 60);
  bt.merge(new_bat, -80, now);
  CHECK(bt.peer(2).battery_mv == 3800);
  // We pass them on with their ages: own first, then 0 and 2.
  bt.fillPacket(&out, 0, now + 10000);
  CHECK(out.battery_count == 3);
  CHECK(out.batteries[0].id == 1 && out.batteries[0].age_s == 10);
  CHECK(out.batteries[1].id == 0 && out.batteries[1].mv == 3400 && out.batteries[1].age_s == 10);
  CHECK(out.batteries[2].id == 2 && out.batteries[2].age_s == 70);
  // Old reports are forgotten like positions.
  bt.expire(now + FORGET_AFTER_MS + 1000);
  CHECK(!bt.peer(0).battery_known && !bt.peer(2).battery_known && bt.peer(1).battery_known);

  // Own fix freshness: the ring needs a recent position of its own.
  PeerTable fr(0);
  CHECK(!fr.ownFresh(now));
  fr.setOwn(ll(52, 5), now);
  CHECK(fr.ownFresh(now + OWN_FIX_MAX_AGE_MS));
  CHECK(!fr.ownFresh(now + OWN_FIX_MAX_AGE_MS + 1));

  // High-accuracy requests: from a shaken tracker within PRECISE_RANGE_M.
  PeerTable pr(0);
  Packet shaken = makePacket(1, FLAG_PRECISE);
  addEntry(&shaken, 1, ll(52.0008, 5), 0);  // ~89 m north
  CHECK(!pr.preciseRequested(now));
  pr.merge(shaken, -60, now);
  CHECK(pr.preciseRequested(now));  // own position unknown: honour it
  CHECK(pr.preciseRequested(now + PRECISE_HOLD_MS - 1));
  CHECK(!pr.preciseRequested(now + PRECISE_HOLD_MS));
  pr.setOwn(ll(52, 5), now);
  pr.merge(shaken, -60, now + 100000);
  CHECK(pr.preciseRequested(now + 100000));  // within 100 m
  Packet far_shaken = makePacket(2, FLAG_PRECISE);
  addEntry(&far_shaken, 2, ll(52.0012, 5), 0);  // ~133 m
  pr.merge(far_shaken, -60, now + 200000);
  CHECK(!pr.preciseRequested(now + 200000));
  Packet nopos = makePacket(3, FLAG_PRECISE | FLAG_NO_FIX);  // sender has no fix
  pr.merge(nopos, -60, now + 300000);
  CHECK(pr.preciseRequested(now + 300000));
  Packet plain = makePacket(1, FLAG_VIEWING);  // viewing alone asks for nothing
  pr.merge(plain, -60, now + 400000);
  CHECK(!pr.preciseRequested(now + 400000));

  // Expiry forgets others, never ourselves.
  t.expire(now + FORGET_AFTER_MS + 10000);
  CHECK(t.knownOthers() == 0);
  CHECK(t.ownKnown());

  // Wrap-around of millis() is harmless.
  PeerTable w(0);
  uint32_t near_wrap = 0xFFFFF000UL;
  Packet a = makePacket(1, 0);
  addEntry(&a, 1, ll(52, 5), 10);
  CHECK(w.merge(a, -70, near_wrap) == 1);
  Packet b = makePacket(1, 0);
  addEntry(&b, 1, ll(52.1, 5), 0);
  CHECK(w.merge(b, -70, near_wrap + 8000) == 1);  // now wrapped past 0
  CHECK(w.ageMs(1, near_wrap + 9000) == 1000);
}

// ── heading ──────────────────────────────────────────────────────────────
// Field for a device rotated `heading` degrees clockwise from north, lying
// flat. Device frame: +X forward, +Y left, +Z up. The earth field points
// north and downwards (dip ~67° in NL).
static Vec3 flatField(double heading_deg) {
  double h = heading_deg * M_PI / 180.0;
  double H = 0.18, V = 0.44;  // gauss
  // North in device coordinates: forward component cos(h), left component sin(h).
  Vec3 m = {(float)(H * cos(h)), (float)(H * sin(h)), (float)-V};
  return m;
}

// Rotate a device-frame vector as if the device were pitched nose-up by
// `pitch` degrees (rotation about the Y axis).
static Vec3 pitchUp(Vec3 v, double pitch_deg) {
  double p = pitch_deg * M_PI / 180.0;
  // A world vector seen from a device pitched up by p.
  Vec3 r = {(float)(v.x * cos(p) - v.z * sin(p)), v.y, (float)(v.x * sin(p) + v.z * cos(p))};
  return r;
}

static Vec3 rollRight(Vec3 v, double roll_deg) {
  double r = roll_deg * M_PI / 180.0;
  Vec3 o = {v.x, (float)(v.y * cos(r) - v.z * sin(r)), (float)(v.y * sin(r) + v.z * cos(r))};
  return o;
}

static void test_heading() {
  Vec3 up = {0, 0, 1};
  for (int h = 0; h < 360; h += 30) CHECK_ANGLE(headingDeg(up, flatField(h)), h, 0.05);

  // Tilted: the heading stays the same.
  for (int h = 0; h < 360; h += 45) {
    for (int tilt = -40; tilt <= 40; tilt += 20) {
      Vec3 a = pitchUp(up, tilt), m = pitchUp(flatField(h), tilt);
      CHECK_ANGLE(headingDeg(a, m), h, 0.05);
      a = rollRight(up, tilt);
      m = rollRight(flatField(h), tilt);
      CHECK_ANGLE(headingDeg(a, m), h, 0.05);
    }
  }

  CHECK_NEAR(tiltDeg(up), 0, 1e-3);
  CHECK_NEAR(tiltDeg(pitchUp(up, 30)), 30, 0.01);
  Vec3 side = {0, 1, 0};
  CHECK_NEAR(tiltDeg(side), 90, 0.01);

  // Calibration removes a hard-iron offset and unequal axis gains.
  MagCalibrator cal;
  Vec3 offset = {0.10f, -0.05f, 0.20f};
  Vec3 gain = {1.0f, 1.2f, 0.9f};
  for (int i = 0; i < 360; i += 3) {
    for (int j = -80; j <= 80; j += 20) {
      double az = i * M_PI / 180, el = j * M_PI / 180;
      Vec3 f = {(float)(0.48 * cos(el) * cos(az)), (float)(0.48 * cos(el) * sin(az)),
                (float)(0.48 * sin(el))};
      Vec3 raw = {f.x * gain.x + offset.x, f.y * gain.y + offset.y, f.z * gain.z + offset.z};
      cal.add(raw);
    }
  }
  CHECK(cal.good());
  MagCalibration c = cal.result();
  CHECK_NEAR(c.offset.x, 0.10, 0.005);
  CHECK_NEAR(c.offset.y, -0.05, 0.005);
  CHECK_NEAR(c.offset.z, 0.20, 0.005);
  for (int h = 0; h < 360; h += 45) {
    Vec3 f = flatField(h);
    Vec3 raw = {f.x * gain.x + offset.x, f.y * gain.y + offset.y, f.z * gain.z + offset.z};
    CHECK_ANGLE(headingDeg(up, applyCalibration(raw, c)), h, 1.0);
  }

  MagCalibrator lazy;  // only rotated flat: Z barely moves, not good enough
  for (int i = 0; i < 400; i++) {
    Vec3 f = flatField(i);
    lazy.add(f);
  }
  CHECK(!lazy.good());

  // Angle filter across the wrap.
  AngleFilter af;
  af.update(350, 0.5f);
  CHECK_ANGLE(af.update(10, 0.5f), 0, 0.5);
}

// ── motion ───────────────────────────────────────────────────────────────
static void test_motion() {
  MotionTracker m;
  Vec3 flat = {0, 0, 1}, hanging = {1, 0, 0};
  uint32_t t = 0;
  m.update(hanging, t);
  CHECK(m.mode() == MODE_CARRIED);

  // Pick it up and hold it flat (with some hand jitter): viewing.
  for (int i = 0; i < 20; i++) {
    t += 50;
    Vec3 a = flat;
    a.x = (i % 2) ? 0.03f : 0.0f;
    m.update(a, t);
  }
  CHECK(m.mode() == MODE_VIEWING);

  // Slight tilt within the hysteresis band keeps it in viewing.
  t += 50;
  m.update(pitchUp(flat, 28), t);
  CHECK(m.mode() == MODE_VIEWING);
  t += 50;
  m.update(pitchUp(flat, 35), t);
  CHECK(m.mode() == MODE_CARRIED);

  // Flat on a table without motion: drops out of viewing after a minute,
  // then becomes stationary.
  t += 50;
  m.update(flat, t);
  CHECK(m.mode() == MODE_VIEWING);
  for (uint32_t end = t + VIEW_NEEDS_MOTION_WITHIN_MS + 100; t < end;) {
    t += 50;
    m.update(flat, t);
  }
  CHECK(m.mode() == MODE_CARRIED);
  for (uint32_t end = t + STATIONARY_AFTER_MS; t < end;) {
    t += 50;
    m.update(flat, t);
  }
  CHECK(m.mode() == MODE_STATIONARY);

  // Any motion wakes it up again.
  t += 50;
  m.update(hanging, t);
  CHECK(m.mode() == MODE_CARRIED);

  // Shake: sideways pushes back and forth while held flat.
  ShakeDetector sh;
  uint32_t st = 1000000;
  auto push = [&](float x, float y, float z) {
    st += 50;
    return sh.update({x, y, z}, st);
  };
  bool fired = false;
  for (int i = 0; i < 3; i++) {  // 3 pushes: not yet
    fired |= push(i % 2 ? -0.9f : 0.9f, 0.1f, 1.0f);
    fired |= push(0.0f, 0.0f, 1.0f);
  }
  CHECK(!fired);
  CHECK(push(-0.9f, -0.1f, 1.0f));  // the 4th push in the opposite direction
  // Keeping on shaking doesn't trigger again right away.
  fired = false;
  for (int i = 0; i < 8; i++) fired |= push(i % 2 ? 0.9f : -0.9f, 0.0f, 1.0f);
  CHECK(!fired);
  // After the cooldown, a new shake triggers again (y axis works too).
  st += SHAKE_COOLDOWN_MS;
  fired = false;
  for (int i = 0; i < 4; i++) fired |= push(0.0f, i % 2 ? -0.8f : 0.8f, 0.9f);
  CHECK(fired);

  // Pushes in the same direction (a bump, walking) don't count.
  ShakeDetector sh2;
  fired = false;
  for (int i = 0; i < 10; i++) {
    st += 50;
    fired |= sh2.update({0.9f, 0.0f, 1.0f}, st);
    st += 50;
    fired |= sh2.update({0.0f, 0.0f, 1.0f}, st);
  }
  CHECK(!fired);
  // Too slow: more than SHAKE_GAP_MS between pushes.
  for (int i = 0; i < 6; i++) {
    st += SHAKE_GAP_MS + 50;
    fired |= sh2.update({i % 2 ? -0.9f : 0.9f, 0.0f, 1.0f}, st);
  }
  CHECK(!fired);
  // Not flat (hanging): gravity off the z axis, nothing counts.
  for (int i = 0; i < 8; i++) {
    st += 50;
    fired |= sh2.update({i % 2 ? -0.9f : 0.9f, 0.0f, 0.2f}, st);
  }
  CHECK(!fired);
  // Up and down while flat (jumping): no sideways pushes.
  for (int i = 0; i < 8; i++) {
    st += 50;
    fired |= sh2.update({0.1f, 0.0f, i % 2 ? 0.3f : 1.9f}, st);
  }
  CHECK(!fired);
}

// ── schedule ─────────────────────────────────────────────────────────────
static void test_schedule() {
  // Tracker 0 sends 150 ms into each 10 s cycle, tracker 3 at 3 × 1250 + 150.
  CHECK(msUntilSlot(0, 0, 1) == 150);
  CHECK(msUntilSlot(150, 0, 1) == 0);
  CHECK(msUntilSlot(151, 0, 1) == 9999);
  CHECK(msUntilSlot(0, 3, 1) == 3900);
  CHECK(msUntilSlot(12345, 3, 1) == (10000 + 3900 - 12345));  // later in this cycle
  CHECK(msUntilSlot(14000, 3, 1) == (20000 + 3900 - 14000));  // already passed: next cycle
  // Every 6 cycles: aligned to whole minutes.
  CHECK(msUntilSlot(61000, 0, CYCLES_CARRIED) == 60000 + 150 - 1000);
  // Slots line up across modes: a carried tracker's slot is also its
  // viewing slot, so modes never collide.
  for (uint8_t id = 0; id < MAX_TRACKERS; id++) {
    uint32_t t = 7UL * 60000 + 1;
    uint32_t w = msUntilSlot(t, id, CYCLES_STATIONARY);
    CHECK(msUntilSlot(t + w, id, CYCLES_PRECISE) == 0);
  }
  // Wraps at midnight.
  CHECK(msUntilSlot(MS_PER_DAY - 100, 0, 1) == 250);

  // Airtime matches the README table: SF9/125 kHz/4:5, 60 bytes ≈ 370 ms.
  CHECK_NEAR(loraAirtimeMs(60, 9, 125000, 5, 8), 370, 2);
  CHECK_NEAR(loraAirtimeMs(58, 7, 125000, 5, 8), 113, 3);
  CHECK_NEAR(loraAirtimeMs(58, 10, 125000, 5, 8), 660, 15);
  // SF12 uses low data rate optimisation: 10 bytes ≈ 991 ms.
  CHECK_NEAR(loraAirtimeMs(10, 12, 125000, 5, 8), 991, 5);

  DutyCycleBudget d(0.10f);
  CHECK(d.limitMs() == 360000);
  uint32_t t = 5 * 60000;
  CHECK(d.allows(1000, t));
  for (int i = 0; i < 360; i++) d.record(1000, t + i * 1000);  // 360 s in 6 minutes
  CHECK(!d.allows(1, t + 360000));
  CHECK(d.usedMs(t + 360000) == 360000);
  // An hour later it has all rolled off.
  CHECK(d.usedMs(t + 3600000 + 360000) == 0);
  CHECK(d.allows(1000, t + 3600000 + 360000));
}

// ── display ──────────────────────────────────────────────────────────────
static int litCount(const Rgb* f) {
  int n = 0;
  for (int i = 0; i < NUM_LEDS; i++) n += (f[i].r || f[i].g || f[i].b) ? 1 : 0;
  return n;
}

static void test_display() {
  DisplayConfig cfg = {0, true, 255};
  CHECK(physicalLed(0, cfg) == 0 && physicalLed(4, cfg) == 4);
  DisplayConfig ccw = {3, false, 255};
  CHECK(physicalLed(0, ccw) == 3 && physicalLed(1, ccw) == 2 && physicalLed(4, ccw) == 15);

  PeerTable t(0);
  Rgb f[NUM_LEDS];
  uint32_t now = 10 * 60 * 1000;

  renderPeers(t, 0, now, cfg, f);
  CHECK(litCount(f) == 0);  // no own fix: nothing

  t.setOwn(ll(52, 5), now);
  Packet p = makePacket(1, 0);
  addEntry(&p, 1, ll(52, 5.003), 0);  // ~205 m due east
  t.merge(p, -80, now);

  renderPeers(t, 0, now, cfg, f);  // facing north: east is LED 4
  CHECK(litCount(f) == 1);
  CHECK(f[4].g > 0 && f[4].r == 0);  // tracker 1 is green
  renderPeers(t, 90, now, cfg, f);   // facing east: straight ahead
  CHECK(f[0].g > 0);
  renderPeers(t, 180, now, cfg, f);  // facing south: to the left (LED 12)
  CHECK(f[12].g > 0);

  // Closer means brighter.
  uint8_t far_level = f[12].g;
  Packet close = makePacket(1, 0);
  addEntry(&close, 1, ll(52, 5.0012), 0);  // ~82 m
  t.merge(close, -80, now + 1);
  renderPeers(t, 180, now + 1, cfg, f);
  CHECK(f[12].g > far_level);

  // Within 50 m it blinks.
  Packet near = makePacket(1, 0);
  addEntry(&near, 1, ll(52, 5.0003), 0);  // ~20 m
  t.merge(near, -80, now + 2);
  int on = 0, off = 0;
  for (uint32_t dt = 0; dt < 2000; dt += 50) {
    renderPeers(t, 0, now + 2 + dt, cfg, f);
    if (litCount(f)) on++; else off++;
  }
  CHECK(on > 10 && off > 10);

  // Stale peers are dimmer; forgotten peers disappear.
  renderPeers(t, 0, now + 2, cfg, f);
  Rgb fresh = f[4];
  renderPeers(t, 0, now + 2 + STALE_AFTER_MS + 1, cfg, f);
  CHECK(f[4].g < fresh.g || litCount(f) == 0);  // dim (or in the blink-off phase)
  renderPeers(t, 0, now + 2 + FORGET_AFTER_MS + 1, cfg, f);
  CHECK(litCount(f) == 0);

  // Two peers on the same LED take turns.
  PeerTable s(0);
  s.setOwn(ll(52, 5), now);
  Packet two = makePacket(1, 0);
  addEntry(&two, 1, ll(52.002, 5), 0);
  addEntry(&two, 2, ll(52.004, 5), 0);
  s.merge(two, -80, now);
  bool saw_green = false, saw_blue = false;
  for (uint32_t dt = 0; dt < 3000; dt += 100) {
    renderPeers(s, 0, now + dt, cfg, f);
    CHECK(litCount(f) == 1);
    saw_green |= f[0].g > 0;
    saw_blue |= f[0].b > 0;
  }
  CHECK(saw_green && saw_blue);

  // A peer with a low battery flicks off twice per period; a full one doesn't.
  PeerTable lb(0);
  lb.setOwn(ll(52, 5), now);
  Packet lp = makePacket(1, 0);
  addEntry(&lp, 1, ll(52.002, 5), 0);  // ~220 m north, no proximity blink
  addBattery(&lp, 1, 3400, 0);
  lb.merge(lp, -80, now);
  uint32_t base = (now / LOW_BATTERY_PERIOD_MS + 1) * LOW_BATTERY_PERIOD_MS;  // start of a period
  renderPeers(lb, 0, base + 10, cfg, f);
  CHECK(litCount(f) == 0);                             // first gap
  renderPeers(lb, 0, base + LOW_BATTERY_GAP_MS + 10, cfg, f);
  CHECK(litCount(f) == 1);                             // between the gaps
  renderPeers(lb, 0, base + 2 * LOW_BATTERY_GAP_MS + 10, cfg, f);
  CHECK(litCount(f) == 0);                             // second gap
  renderPeers(lb, 0, base + LOW_BATTERY_PERIOD_MS / 2, cfg, f);
  CHECK(litCount(f) == 1);                             // rest of the period
  Packet full = makePacket(1, 0);
  addBattery(&full, 1, 4100, 0);
  lb.merge(full, -80, now + 1);
  renderPeers(lb, 0, base + 10, cfg, f);
  CHECK(litCount(f) == 1);

  // Brightness cap.
  DisplayConfig dim = {0, true, 64};
  renderPeers(s, 0, now, dim, f);
  CHECK(f[0].g <= 64 && f[0].b <= 64);

  renderNoFix(now, cfg, f);
  CHECK(litCount(f) == 1);
  renderCalibrating(now, cfg, f);
  CHECK(litCount(f) == 4);
}

int main() {
  struct {
    const char* name;
    void (*fn)();
  } tests[] = {
      {"geo", test_geo},         {"protocol", test_protocol}, {"peers", test_peers},
      {"heading", test_heading}, {"motion", test_motion},     {"schedule", test_schedule},
      {"display", test_display},
  };
  for (size_t i = 0; i < sizeof(tests) / sizeof(tests[0]); i++) {
    int before = failures;
    tests[i].fn();
    printf("%-10s %s\n", tests[i].name, failures == before ? "ok" : "FAILED");
  }
  printf("%d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
