// 偏移与底噪沿用同一份闪存记录，换算时一起移动。
#pragma once

#include "level_meter.h"

#include <cmath>

namespace meter {

constexpr float kNoFloor = -1.0f;

struct Calibration {
  float offset = 94.0f;
  float floor = kNoFloor;
};

inline bool validCalibration(Calibration value) {
  return std::isfinite(value.offset) && value.offset >= -200 && value.offset <= 200 &&
         (value.floor == kNoFloor || (std::isfinite(value.floor) && value.floor >= 0));
}

inline bool changeOffset(Calibration current, float offset, Calibration& next) {
  if (!validCalibration(current)) return false;
  float floor = current.floor;
  if (floor != kNoFloor) {
    floor += offset - current.offset;
    // 负数会与禁用标志冲突。保留现有校准，避免悄悄丢失底噪。
    if (floor < 0) return false;
  }
  const Calibration updated{offset, floor};
  if (!validCalibration(updated)) return false;
  next = updated;
  return true;
}

inline bool calibrate(Calibration current, const WeightedLevel& level,
                      float reference, Calibration& next) {
  if (!level.ready || level.clipped || level.dbfs_a <= kSilenceDbfs ||
      !std::isfinite(reference) || reference < 0 || reference > 200) return false;

  const float raw = level.dbfs_a + current.offset;
  if (current.floor != kNoFloor && raw <= current.floor) return false;
  const float measured = subtractNoiseFloorDba(raw, current.floor);
  return changeOffset(current, current.offset + (reference - measured), next);
}

}  // namespace meter
