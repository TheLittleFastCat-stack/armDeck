#include "compassAPI.h"

#include <Arduino.h>
#include <Wire.h>
#include <Preferences.h>

#define MPU_ADDR 0x68
#define QMC_ADDR 0x2C

// Mapping is accepted only if the dip-angle variance is below this (heuristic)
#define MAP_ACCEPT_VARIANCE 0.05f

namespace {

struct Vec { float x, y, z; };

Vec cross(Vec a, Vec b) {
  return { a.y * b.z - a.z * b.y,
           a.z * b.x - a.x * b.z,
           a.x * b.y - a.y * b.x };
}
float dot(Vec a, Vec b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Vec normalize(Vec a) {
  float n = sqrt(dot(a, a));
  if (n < 1e-6f) return a;
  return { a.x / n, a.y / n, a.z / n };
}
float comp(Vec v, int i) { return i == 0 ? v.x : (i == 1 ? v.y : v.z); }

// ---------- I2C helpers ----------
bool writeReg(uint8_t addr, uint8_t reg, uint8_t val) {
  Wire.beginTransmission(addr);
  Wire.write(reg);
  Wire.write(val);
  return Wire.endTransmission() == 0;
}

bool readBytes(uint8_t addr, uint8_t reg, uint8_t *buf, uint8_t n) {
  Wire.beginTransmission(addr);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom(addr, (size_t)n) != n) return false;
  for (uint8_t i = 0; i < n; i++) buf[i] = Wire.read();
  return true;
}

// MPU-6050 accelerometer, raw counts (big-endian)
bool readAccel(Vec &A) {
  uint8_t b[6];
  if (!readBytes(MPU_ADDR, 0x3B, b, 6)) return false;
  A = { (float)(int16_t)((b[0] << 8) | b[1]),
        (float)(int16_t)((b[2] << 8) | b[3]),
        (float)(int16_t)((b[4] << 8) | b[5]) };
  return true;
}

// QMC5883P magnetometer, raw counts (little-endian, X Y Z). False if no new data.
bool readMag(Vec &M) {
  uint8_t status;
  if (!readBytes(QMC_ADDR, 0x09, &status, 1)) return false;
  if (!(status & 0x01)) return false;
  uint8_t b[6];
  if (!readBytes(QMC_ADDR, 0x01, b, 6)) return false;
  M = { (float)(int16_t)((b[1] << 8) | b[0]),
        (float)(int16_t)((b[3] << 8) | b[2]),
        (float)(int16_t)((b[5] << 8) | b[4]) };
  return true;
}

// ---------- Axis remap candidates: the 24 proper rotations ----------
// Candidate 0 is always the identity (no remap).
int candPerm[24][3];
int candSign[24][3];
int numCand = 0;

void buildCandidates() {
  if (numCand) return;
  const int perms[6][3] = { {0,1,2}, {0,2,1}, {1,0,2}, {1,2,0}, {2,0,1}, {2,1,0} };
  const int parity[6]   = { 1, -1, -1, 1, 1, -1 };
  for (int p = 0; p < 6; p++) {
    for (int s = 0; s < 8; s++) {
      int s0 = (s & 1) ? -1 : 1, s1 = (s & 2) ? -1 : 1, s2 = (s & 4) ? -1 : 1;
      if (parity[p] * s0 * s1 * s2 != 1) continue;
      for (int i = 0; i < 3; i++) candPerm[numCand][i] = perms[p][i];
      candSign[numCand][0] = s0; candSign[numCand][1] = s1; candSign[numCand][2] = s2;
      numCand++;
    }
  }
}

Vec remap(Vec m, int c) {
  return { candSign[c][0] * comp(m, candPerm[c][0]),
           candSign[c][1] * comp(m, candPerm[c][1]),
           candSign[c][2] * comp(m, candPerm[c][2]) };
}

String remapString(int c) {
  String s = "M = { ";
  for (int i = 0; i < 3; i++) {
    if (candSign[c][i] < 0) s += "-";
    s += "M.";
    s += "xyz"[candPerm[c][i]];
    s += (i < 2) ? ", " : " };";
  }
  return s;
}

// ---------- State ----------
Vec   offset = { 0, 0, 0 };     // hard-iron offsets (raw counts)
Vec   forward = { 1, 0, 0 };    // accel axis that defines "forward"
float declinationDeg = 0.0f;
int   axisMap = 0;              // index into the candidate table
bool  lastMapOk = false;
bool  debugPrint = false;
float heading = 0;
float lastHeading = 0;
Preferences prefs;

}  // namespace

// =====================================================================
// Public API
// =====================================================================

void beginCompass() {
  buildCandidates();

  // MPU-6050: wake from sleep, +/-2 g range
  if (!writeReg(MPU_ADDR, 0x6B, 0x00)) Serial.println("MPU6050 not found");
  writeReg(MPU_ADDR, 0x1C, 0x00);

  // QMC5883P: check chip ID, then configure
  uint8_t id = 0;
  if (!readBytes(QMC_ADDR, 0x00, &id, 1)) {
    Serial.println("QMC5883P not found");
  } else if (id != 0x80) {
    Serial.print("QMC5883P unexpected chip ID: 0x");
    Serial.println(id, HEX);
  }
  writeReg(QMC_ADDR, 0x0B, 0x08);   // range +/-8 G, set/reset on
  writeReg(QMC_ADDR, 0x0A, 0xCF);   // continuous mode, 200 Hz, OSR 8 / downsample 8

  if (loadCompassCalibration()) Serial.println("Compass calibration loaded");
  else Serial.println("No saved compass calibration, run autoCalibrateCompass()");
}

int updateCompass() {
  Vec A, M;
  if (!readAccel(A) || !readMag(M)) return 0;   // no new data, keep last heading

  M = { M.x - offset.x, M.y - offset.y, M.z - offset.z };
  M = remap(M, axisMap);

  Vec E = normalize(cross(M, A));   // east
  Vec N = normalize(cross(A, E));   // north (horizontal)

  heading = atan2(dot(E, forward), dot(N, forward)) * 180.0f / PI + declinationDeg;
  if (heading < 0)      heading += 360;
  if (heading >= 360)   heading -= 360;

  if (debugPrint) {
    Serial.print("Heading: ");
    Serial.println(heading, 1);
  }

  int newData = (lastHeading != heading) ? 1 : 0;
  lastHeading = heading;
  return newData;
}

String getHeading() {
  return (String)heading;
}

// ---------- Calibration ----------

String calibrateCompass(uint32_t ms) {
  Serial.println("Compass calibration: rotate the board through all orientations...");
  Vec M;
  Vec mn = { 1e9f, 1e9f, 1e9f }, mx = { -1e9f, -1e9f, -1e9f };
  int n = 0;
  uint32_t t0 = millis();
  while (millis() - t0 < ms) {
    if (readMag(M)) {
      mn = { min(mn.x, M.x), min(mn.y, M.y), min(mn.z, M.z) };
      mx = { max(mx.x, M.x), max(mx.y, M.y), max(mx.z, M.z) };
      n++;
    }
    delay(5);
  }
  if (n < 50) return "calibration failed: too few magnetometer samples, check wiring";

  offset = { (mn.x + mx.x) / 2, (mn.y + mx.y) / 2, (mn.z + mx.z) / 2 };
  return "offsets: " + String(offset.x, 0) + ", " + String(offset.y, 0) + ", " + String(offset.z, 0);
}

// Finds the signed axis permutation that makes the angle between the magnetic
// field and gravity constant while the board is rotated (true only when the
// mag and accel frames match). Run calibrateCompass() first.
String mapCompassAxes(uint32_t ms) {
  buildCandidates();
  Serial.println("Axis mapping: keep rotating, including upside down...");

  float sum[24] = {0}, sum2[24] = {0};
  int n = 0;
  Vec A, M;
  uint32_t t0 = millis();
  while (millis() - t0 < ms) {
    if (readAccel(A) && readMag(M)) {
      M = { M.x - offset.x, M.y - offset.y, M.z - offset.z };
      Vec An = normalize(A);
      for (int c = 0; c < numCand; c++) {
        float d = dot(normalize(remap(M, c)), An);
        sum[c] += d;
        sum2[c] += d * d;
      }
      n++;
    }
    delay(5);
  }
  if (n < 50) { lastMapOk = false; return "mapping failed: too few samples, check wiring"; }

  int best = 0;
  float bestVar = 1e9f;
  for (int c = 0; c < numCand; c++) {
    float mean = sum[c] / n;
    float var = sum2[c] / n - mean * mean;
    if (var < bestVar) { bestVar = var; best = c; }
  }
  float bestMean = sum[best] / n;

  String report = remapString(best) + "\nvariance: " + String(bestVar, 4) +
                  "  mean(M.A): " + String(bestMean, 2);

  if (bestVar < MAP_ACCEPT_VARIANCE) {
    axisMap = best;
    lastMapOk = true;
    report += "\nmapping applied";
  } else {
    lastMapOk = false;
    report += "\nvariance too high, mapping NOT applied (rotate through more orientations, keep away from metal)";
  }
  return report;
}

String autoCalibrateCompass() {
  String report = calibrateCompass();
  report += "\n" + mapCompassAxes();
  if (lastMapOk) report += "\n" + saveCompassCalibration();
  return report;
}

// ---------- Persistence ----------

String saveCompassCalibration() {
  prefs.begin("compass", false);
  prefs.putFloat("ox", offset.x);
  prefs.putFloat("oy", offset.y);
  prefs.putFloat("oz", offset.z);
  prefs.putInt("map", axisMap);
  prefs.putBool("valid", true);
  prefs.end();
  return "calibration saved";
}

bool loadCompassCalibration() {
  buildCandidates();
  prefs.begin("compass", false);
  bool valid = prefs.getBool("valid", false);
  if (valid) {
    offset.x = prefs.getFloat("ox", 0);
    offset.y = prefs.getFloat("oy", 0);
    offset.z = prefs.getFloat("oz", 0);
    int m = prefs.getInt("map", 0);
    axisMap = (m >= 0 && m < numCand) ? m : 0;
  }
  prefs.end();
  return valid;
}

// ---------- Settings ----------

void setCompassForward(float x, float y, float z) { forward = { x, y, z }; }
void setCompassDeclination(float degrees)         { declinationDeg = degrees; }
void setCompassDebug(bool enabled)                { debugPrint = enabled; }