// 底噪换算在更改偏移后仍须指向同一个麦克风信号。
#include "calibration.h"

#include <cassert>
#include <cmath>
#include <limits>

int main() {
  using namespace meter;
  const Calibration saved{94, 54.1f};
  Calibration next{};
  assert(changeOffset(saved, 104, next));
  assert(std::abs(next.floor - 64.1f) < 0.001f);
  const float before = subtractNoiseFloorDba(56, saved.floor);
  assert(std::abs(subtractNoiseFloorDba(66, next.floor) - before - 10) < 0.001f);
  assert(changeOffset(next, 94, next));
  assert(std::abs(next.floor - saved.floor) < 0.001f);

  WeightedLevel reading{};
  reading.ready = true;
  reading.dbfs_a = -38;
  assert(calibrate(saved, reading, 60, next));
  assert(std::abs(next.offset - 102.51f) < 0.02f);
  assert(std::abs(next.floor - next.offset - (saved.floor - saved.offset)) < 0.001f);
  assert(std::abs(subtractNoiseFloorDba(reading.dbfs_a + next.offset, next.floor) - 60) < 0.001f);
  assert(calibrate(next, reading, 60, next));
  assert(std::abs(next.offset - 102.51f) < 0.02f);

  assert(calibrate({}, reading, 60, next));
  assert(next.floor == kNoFloor && next.offset == 98);
  assert(!changeOffset(saved, 38.9f, next));
  assert(!changeOffset(saved, std::numeric_limits<float>::infinity(), next));
  assert(!changeOffset(saved, -201.0f, next));
  assert(!validCalibration({94, std::numeric_limits<float>::quiet_NaN()}));
  assert(!calibrate(saved, reading, 201, next));
  reading.clipped = true;
  assert(!calibrate(saved, reading, 60, next));
  reading.clipped = false;
  reading.dbfs_a = -41;
  assert(!calibrate(saved, reading, 60, next));
  reading.dbfs_a = kSilenceDbfs;
  assert(!calibrate({}, reading, 60, next));
  reading.ready = false;
  reading.dbfs_a = -38;
  assert(!calibrate({}, reading, 60, next));
  assert(next.floor == kNoFloor && next.offset == 98);
}
