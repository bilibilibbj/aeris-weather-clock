#pragma once

#include <lvgl.h>

struct TouchPoint {
  int16_t x = 0;
  int16_t y = 0;
};

class TouchService {
 public:
  enum class Swipe : uint8_t { NONE, LEFT, RIGHT, UP, DOWN };

  static constexpr uint8_t CAL_POINTS = 4;

  // Returns true when the caller should show the calibration screen.
  bool begin(bool force_calibration);
  void loop();

  // LVGL pointer input callback.
  void read(lv_indev_data_t* data);

  bool isCalibrating() const { return calibrating_; }
  bool calibrationFailed() const { return calibration_failed_; }
  bool isCalibrated() const { return calibrated_; }
  uint8_t calibrationStep() const { return calibration_step_; }

  void startCalibration();
  void cancelCalibration();
  Swipe consumeSwipe();

  // 最近一次滑动的起点（供边缘手势判断用），单位是屏幕坐标。
  int16_t swipeStartX() const { return press_start_.x; }
  int16_t swipeStartY() const { return press_start_.y; }

  static void getCalibrationTarget(uint8_t index, int16_t& x, int16_t& y);

  // 诊断
  void debugDump();
  void setDebugLog(bool on) { debug_log_ = on; }
  bool debugLog() const { return debug_log_; }
  void setCalibrationRaw(float a, float b, float c, float d, float e, float f);
  bool persistCalibration();

 private:
  struct RawPoint {
    uint16_t x = 0;
    uint16_t y = 0;
  };

  struct Calibration {
    float a = 0.0f;
    float b = 0.0f;
    float c = 0.0f;
    float d = 0.0f;
    float e = 0.0f;
    float f = 0.0f;
  };

  void initPins();
  bool loadCalibration();
  bool saveCalibration() const;
  bool computeCalibration();
  bool readRaw(RawPoint& raw);
  uint16_t readAxis(uint8_t command);
  bool touched() const;
  TouchPoint mapPoint(const RawPoint& raw) const;
  void finishSwipe();

  Calibration calibration_;
  RawPoint cal_raw_[CAL_POINTS];
  uint8_t calibration_step_ = 0;

  TouchPoint point_;
  TouchPoint press_start_;
  TouchPoint last_point_;
  Swipe swipe_ = Swipe::NONE;

  bool calibrating_ = false;
  bool calibration_failed_ = false;
  bool calibrated_ = false;
  bool pressed_ = false;
  bool wait_release_ = false;

  bool debug_log_ = false;
  uint32_t last_poll_ms_ = 0;
};

extern TouchService touch;
