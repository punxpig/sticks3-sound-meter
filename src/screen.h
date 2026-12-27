// 数值区按需刷新，底部 68 行由声波动画单独更新。
#pragma once

#include "battery.h"
#include "period.h"

#include <array>
#include <cstdint>

namespace screen {

constexpr int kWidth = 135;
constexpr int kHeight = 240;
constexpr int kWaveTop = 172;
constexpr int kWaveHeight = kHeight - kWaveTop;
constexpr uint32_t kFrameIntervalMs = 50;
using Panel = std::array<uint16_t, kWidth * kWaveTop>;
using Band = std::array<uint16_t, kWidth * kWaveHeight>;

enum class Tone { Safe, High, Loud };

struct State {
  period::Period period = period::Period::Day;
  battery::Status battery{};
  int db = 0;  // 第一组读数完成前显示占位符。
  bool mic_error = false;
};

Tone toneFor(int db, period::Period period);
uint8_t brightness(period::Period period);
void render(Panel& panel, const State& state);

}  // namespace screen
