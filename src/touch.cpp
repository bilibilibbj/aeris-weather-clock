#include "touch.h"

#include <Arduino.h>
#include <Preferences.h>
#include <math.h>

#include "board_pins.h"
#include "config.h"

TouchService touch;

namespace {

// XPT2046 control bytes: 12-bit, differential, power-down.
constexpr uint8_t CMD_X = 0xD0;
constexpr uint8_t CMD_Y = 0x90;

// Four calibration targets.  Keep them away from the screen edge.
constexpr int16_t TARGET_X[TouchService::CAL_POINTS] = {40, 280, 40, 280};
constexpr int16_t TARGET_Y[TouchService::CAL_POINTS] = {72, 72, 190, 190};

constexpr uint32_t CAL_MAGIC = 0x41455254UL;  // "AERT"
constexpr uint16_t CAL_VERSION = 1;
constexpr uint32_t POLL_MS = 15;

struct CalibrationBlob {
  uint32_t magic;
  uint16_t version;
  uint16_t reserved;
  float a;
  float b;
  float c;
  float d;
  float e;
  float f;
};

bool finiteCalibration(const CalibrationBlob& b) {
  return b.magic == CAL_MAGIC && b.version == CAL_VERSION &&
         isfinite(b.a) && isfinite(b.b) && isfinite(b.c) &&
         isfinite(b.d) && isfinite(b.e) && isfinite(b.f) &&
         fabsf(b.a) + fabsf(b.b) > 0.0001f &&
         fabsf(b.d) + fabsf(b.e) > 0.0001f;
}

// Partial-pivot 3x3 solve.  A and b are copied, out receives the solution.
bool solve3(double A[3][3], const double b[3], double out[3]) {
  double m[3][4];
  for (int r = 0; r < 3; ++r) {
    for (int c = 0; c < 3; ++c) m[r][c] = A[r][c];
    m[r][3] = b[r];
  }

  for (int col = 0; col < 3; ++col) {
    int pivot = col;
    for (int r = col + 1; r < 3; ++r) {
      if (fabs(m[r][col]) > fabs(m[pivot][col])) pivot = r;
    }
    if (fabs(m[pivot][col]) < 1e-9) return false;
    if (pivot != col) {
      for (int c = col; c < 4; ++c) {
        const double t = m[col][c];
        m[col][c] = m[pivot][c];
        m[pivot][c] = t;
      }
    }
    const double div = m[col][col];
    for (int c = col; c < 4; ++c) m[col][c] /= div;
    for (int r = 0; r < 3; ++r) {
      if (r == col) continue;
      const double f = m[r][col];
      for (int c = col; c < 4; ++c) m[r][c] -= f * m[col][c];
    }
  }
  for (int i = 0; i < 3; ++i) out[i] = m[i][3];
  return true;
}

}  // namespace

void TouchService::initPins() {
  pinMode(PIN_TOUCH_CS, OUTPUT);
  digitalWrite(PIN_TOUCH_CS, HIGH);
  pinMode(PIN_TOUCH_CLK, OUTPUT);
  digitalWrite(PIN_TOUCH_CLK, LOW);
  pinMode(PIN_TOUCH_DIN, OUTPUT);
  digitalWrite(PIN_TOUCH_DIN, LOW);
  pinMode(PIN_TOUCH_DO, INPUT);
  pinMode(PIN_TOUCH_IRQ, INPUT_PULLUP);
}

bool TouchService::begin(bool force_calibration) {
#if !TOUCH_ENABLE
  (void)force_calibration;
  calibrated_ = false;
  return false;
#else
  initPins();
  calibrated_ = loadCalibration();
  calibration_failed_ = false;
  Serial0.printf("[touch] %s\n", calibrated_ ? "calibration loaded" : "no calibration");

  if (force_calibration || !calibrated_) {
    startCalibration();
    return true;
  }
  return false;
#endif
}

bool TouchService::loadCalibration() {
  Preferences prefs;
  if (!prefs.begin("aeris", true)) return false;

  bool ok = false;
  CalibrationBlob blob{};
  const size_t len = prefs.getBytesLength("tcal");
  if (len == sizeof(blob) &&
      prefs.getBytes("tcal", &blob, sizeof(blob)) == sizeof(blob) &&
      finiteCalibration(blob)) {
    calibration_.a = blob.a;
    calibration_.b = blob.b;
    calibration_.c = blob.c;
    calibration_.d = blob.d;
    calibration_.e = blob.e;
    calibration_.f = blob.f;
    ok = true;
  }
  prefs.end();
  return ok;
}

bool TouchService::saveCalibration() const {
  Preferences prefs;
  if (!prefs.begin("aeris", false)) return false;

  CalibrationBlob blob;
  blob.magic = CAL_MAGIC;
  blob.version = CAL_VERSION;
  blob.reserved = 0;
  blob.a = calibration_.a;
  blob.b = calibration_.b;
  blob.c = calibration_.c;
  blob.d = calibration_.d;
  blob.e = calibration_.e;
  blob.f = calibration_.f;

  const bool ok = prefs.putBytes("tcal", &blob, sizeof(blob)) == sizeof(blob);
  prefs.end();
  return ok;
}

void TouchService::startCalibration() {
#if TOUCH_ENABLE
  calibrating_ = true;
  calibration_failed_ = false;
  calibration_step_ = 0;
  wait_release_ = false;
  pressed_ = false;
  swipe_ = Swipe::NONE;
  Serial0.println("[touch] calibration start");
#endif
}

void TouchService::cancelCalibration() {
  calibrating_ = false;
  calibration_failed_ = false;
  wait_release_ = false;
  pressed_ = false;
  swipe_ = Swipe::NONE;
}

void TouchService::getCalibrationTarget(uint8_t index, int16_t& x, int16_t& y) {
  if (index >= CAL_POINTS) index = 0;
  x = TARGET_X[index];
  y = TARGET_Y[index];
}

bool TouchService::touched() const {
#if TOUCH_USE_IRQ
  return digitalRead(PIN_TOUCH_IRQ) == LOW;
#else
  return true;
#endif
}

uint16_t TouchService::readAxis(uint8_t command) {
  digitalWrite(PIN_TOUCH_CS, LOW);

  for (int i = 7; i >= 0; --i) {
    digitalWrite(PIN_TOUCH_DIN, (command >> i) & 0x01);
    delayMicroseconds(1);
    digitalWrite(PIN_TOUCH_CLK, HIGH);
    delayMicroseconds(1);
    digitalWrite(PIN_TOUCH_CLK, LOW);
  }

  uint16_t value = 0;
  for (int i = 0; i < 16; ++i) {
    digitalWrite(PIN_TOUCH_CLK, HIGH);
    delayMicroseconds(1);
    value = (uint16_t)((value << 1) | (digitalRead(PIN_TOUCH_DO) ? 1 : 0));
    digitalWrite(PIN_TOUCH_CLK, LOW);
    delayMicroseconds(1);
  }

  digitalWrite(PIN_TOUCH_CS, HIGH);
  // XPT2046 returns 12 significant bits, MSB first, after the command.
  return (uint16_t)(value >> 3);
}

bool TouchService::readRaw(RawPoint& raw) {
  uint32_t x = 0;
  uint32_t y = 0;
  for (uint8_t i = 0; i < 4; ++i) {
    x += readAxis(CMD_X);
    y += readAxis(CMD_Y);
  }
  x /= 4;
  y /= 4;

  // Reject open-bus / no-touch readings.
  if (x < 80 || y < 80 || x > 4015 || y > 4015) return false;
  raw.x = (uint16_t)x;
  raw.y = (uint16_t)y;
  return true;
}

TouchPoint TouchService::mapPoint(const RawPoint& raw) const {
  float x = calibration_.a * raw.x + calibration_.b * raw.y + calibration_.c;
  float y = calibration_.d * raw.x + calibration_.e * raw.y + calibration_.f;
  if (x < 0) x = 0;
  if (x > 319) x = 319;
  if (y < 0) y = 0;
  if (y > 239) y = 239;

  TouchPoint p;
  p.x = (int16_t)lroundf(x);
  p.y = (int16_t)lroundf(y);
  return p;
}

void TouchService::debugDump() {
  Preferences prefs;
  const bool opened = prefs.begin("aeris", true);
  const size_t len = opened ? prefs.getBytesLength("tcal") : 0;
  CalibrationBlob blob{};
  size_t got = 0;
  if (opened && len == sizeof(blob)) {
    got = prefs.getBytes("tcal", &blob, sizeof(blob));
  }
  if (opened) prefs.end();

  Serial0.printf("[tcal] ns=%d len=%u got=%u magic=%08X ver=%u\n", opened ? 1 : 0,
                 (unsigned)len, (unsigned)got, (unsigned)blob.magic,
                 (unsigned)blob.version);
  if (got == sizeof(blob)) {
    Serial0.printf("[tcal] a=%.6f b=%.6f c=%.3f d=%.6f e=%.6f f=%.3f\n",
                   blob.a, blob.b, blob.c, blob.d, blob.e, blob.f);
  }
  Serial0.printf("[tcal] in-use a=%.6f b=%.6f c=%.3f d=%.6f e=%.6f f=%.3f ok=%d\n",
                 calibration_.a, calibration_.b, calibration_.c,
                 calibration_.d, calibration_.e, calibration_.f,
                 calibrated_ ? 1 : 0);
}

void TouchService::setCalibrationRaw(float a, float b, float c, float d,
                                     float e, float f) {
  calibration_.a = a;
  calibration_.b = b;
  calibration_.c = c;
  calibration_.d = d;
  calibration_.e = e;
  calibration_.f = f;
  calibrated_ = true;
}

bool TouchService::persistCalibration() { return saveCalibration(); }

void TouchService::finishSwipe() {
  const int dx = (int)last_point_.x - (int)press_start_.x;
  const int dy = (int)last_point_.y - (int)press_start_.y;
  if (abs(dx) > 55 && abs(dy) < 45) {
    swipe_ = dx < 0 ? Swipe::LEFT : Swipe::RIGHT;
  } else if (abs(dy) > 45 && abs(dx) < 45) {
    // 手指向上 = UP，向下 = DOWN（用于下拉控制中心 / 上滑关闭）
    swipe_ = dy < 0 ? Swipe::UP : Swipe::DOWN;
  }
}

void TouchService::loop() {
#if !TOUCH_ENABLE
  return;
#else
  const uint32_t now = millis();
  if (now - last_poll_ms_ < POLL_MS) return;
  last_poll_ms_ = now;

  RawPoint raw;
  const bool down = touched() && readRaw(raw);

  if (!down) {
    if (pressed_) {
      if (!calibrating_) finishSwipe();
      pressed_ = false;
    }
    if (calibrating_ || wait_release_) wait_release_ = false;
    return;
  }

  if (calibrating_) {
    if (!wait_release_) {
      cal_raw_[calibration_step_] = raw;
      calibration_step_++;
      wait_release_ = true;
      Serial0.printf("[touch] cal point %u/%u raw=%u,%u\n",
                    (unsigned)calibration_step_, (unsigned)CAL_POINTS,
                    (unsigned)raw.x, (unsigned)raw.y);

      if (calibration_step_ >= CAL_POINTS) {
        if (computeCalibration() && saveCalibration()) {
          calibrated_ = true;
          calibration_failed_ = false;
          Serial0.println("[touch] calibration OK");
        } else {
          calibration_failed_ = true;
          Serial0.println("[touch] calibration FAILED");
        }
        calibrating_ = false;
        wait_release_ = true;
      }
    }
    return;
  }

  if (!calibrated_) return;
  if (wait_release_) return;  // ignore the finger that finished calibration

  const TouchPoint p = mapPoint(raw);
  if (!pressed_) {
    pressed_ = true;
    press_start_ = p;
    last_point_ = p;
    swipe_ = Swipe::NONE;
    if (debug_log_) {
      Serial0.printf("[tap] raw=%u,%u -> %d,%d\n", (unsigned)raw.x,
                     (unsigned)raw.y, (int)p.x, (int)p.y);
    }
  }
  last_point_ = p;
  point_ = p;
#endif
}

void TouchService::read(lv_indev_data_t* data) {
  if (!data) return;
  data->point.x = point_.x;
  data->point.y = point_.y;
  data->state = (calibrated_ && !calibrating_ && pressed_)
                    ? LV_INDEV_STATE_PRESSED
                    : LV_INDEV_STATE_RELEASED;
}

TouchService::Swipe TouchService::consumeSwipe() {
  const Swipe s = swipe_;
  swipe_ = Swipe::NONE;
  return s;
}

bool TouchService::computeCalibration() {
  // Least-squares affine fit: screen = A * raw + B.
  double M[CAL_POINTS][3];
  double A[3][3] = {};
  double bx[3] = {};
  double by[3] = {};

  for (uint8_t i = 0; i < CAL_POINTS; ++i) {
    M[i][0] = cal_raw_[i].x;
    M[i][1] = cal_raw_[i].y;
    M[i][2] = 1.0;
    for (int r = 0; r < 3; ++r) {
      bx[r] += M[i][r] * TARGET_X[i];
      by[r] += M[i][r] * TARGET_Y[i];
      for (int c = 0; c < 3; ++c) A[r][c] += M[i][r] * M[i][c];
    }
  }

  double cx[3];
  double cy[3];
  if (!solve3(A, bx, cx) || !solve3(A, by, cy)) return false;

  Calibration c;
  c.a = (float)cx[0];
  c.b = (float)cx[1];
  c.c = (float)cx[2];
  c.d = (float)cy[0];
  c.e = (float)cy[1];
  c.f = (float)cy[2];

  if (!isfinite(c.a) || !isfinite(c.b) || !isfinite(c.c) ||
      !isfinite(c.d) || !isfinite(c.e) || !isfinite(c.f) ||
      fabsf(c.a) + fabsf(c.b) < 0.0001f ||
      fabsf(c.d) + fabsf(c.e) < 0.0001f) {
    return false;
  }

  // Reject a fit that is visibly wrong; the user can tap the points again.
  for (uint8_t i = 0; i < CAL_POINTS; ++i) {
    const float px = c.a * cal_raw_[i].x + c.b * cal_raw_[i].y + c.c;
    const float py = c.d * cal_raw_[i].x + c.e * cal_raw_[i].y + c.f;
    if (hypotf(px - TARGET_X[i], py - TARGET_Y[i]) > 45.0f) {
      return false;
    }
  }

  calibration_ = c;
  return true;
}
