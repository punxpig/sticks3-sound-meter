// 手动模式优先。尚未校时或时钟不可用时，自动模式以白天显示。
#pragma once

#include <cstdint>

namespace period {

enum class Mode : uint8_t { Auto, Day, Night };
enum class Period { Day, Night };

inline Mode next(Mode mode) {
  if (mode == Mode::Auto) return Mode::Day;
  if (mode == Mode::Day) return Mode::Night;
  return Mode::Auto;
}

inline const char* name(Mode mode) {
  if (mode == Mode::Day) return "DAY";
  if (mode == Mode::Night) return "NIGHT";
  return "AUTO";
}

inline Period resolve(Mode mode, int hour) {
  if (mode == Mode::Day) return Period::Day;
  if (mode == Mode::Night) return Period::Night;
  const bool night = (hour >= 0 && hour < 6) || (hour >= 22 && hour < 24);
  return night ? Period::Night : Period::Day;
}

}  // namespace period
