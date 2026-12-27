#include "wave.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <limits>

namespace {

constexpr int kPixels = screen::kWidth * screen::kWaveHeight;
using Pixels = std::array<uint16_t, kPixels>;

int crestHeight(const Pixels& pixels) {
  for (int y = 0; y < screen::kWaveHeight; ++y) {
    for (int x = 0; x < screen::kWidth; ++x) {
      if (pixels[y * screen::kWidth + x] != 0) return y;
    }
  }
  return screen::kWaveHeight;
}

void testEdgesAndAnimation() {
  std::array<uint16_t, kPixels + 2> guarded;
  guarded.fill(0xFFFF);
  screen::Wave wave;
  wave.draw(guarded.data() + 1, screen::Tone::Safe, 0.2f, 33);
  const auto first = guarded;
  assert(guarded.front() == 0xFFFF && guarded.back() == 0xFFFF);
  wave.draw(guarded.data() + 1, screen::Tone::Safe, 0.2f, 33);
  assert(guarded != first);

  // 波形两端收束到中线，列内不能出现断层或未写入的像素。
  assert(guarded.front() == 0xFFFF && guarded.back() == 0xFFFF);
  for (int y = 0; y < screen::kWaveHeight; ++y) {
    assert(guarded[1 + y * screen::kWidth] ==
           guarded[(y + 1) * screen::kWidth]);
  }
  for (int x = 0; x < screen::kWidth; ++x) {
    assert(guarded[1 + x] == 0);
    assert(guarded[1 + (screen::kWaveHeight - 1) * screen::kWidth + x] != 0);
  }
}

void testEnergy() {
  screen::Wave quiet, loud;
  Pixels low{}, high{};
  for (int i = 0; i < 60; ++i) {
    quiet.draw(low.data(), screen::Tone::Safe, 0.08f, 33);
    loud.draw(high.data(), screen::Tone::Safe, 1.0f, 33);
  }
  int low_crest = screen::kWaveHeight;
  int high_crest = screen::kWaveHeight;
  for (int i = 0; i < 240; ++i) {
    quiet.draw(low.data(), screen::Tone::Safe, 0.08f, 33);
    loud.draw(high.data(), screen::Tone::Safe, 1.0f, 33);
    low_crest = std::min(low_crest, crestHeight(low));
    high_crest = std::min(high_crest, crestHeight(high));
  }
  assert(high_crest + 6 < low_crest);
}

Pixels settled(screen::Tone tone) {
  screen::Wave wave;
  Pixels frame{};
  for (int i = 0; i < 120; ++i) wave.draw(frame.data(), tone, 0.5f, 33);
  return frame;
}

void testColor() {
  assert(screen::accent(screen::Tone::Safe) == 0x2F11);
  assert(screen::accent(screen::Tone::High) == 0xFDC4);
  assert(screen::accent(screen::Tone::Loud) == 0xFA6A);

  const uint16_t safe = settled(screen::Tone::Safe).back();
  const uint16_t high = settled(screen::Tone::High).back();
  const uint16_t loud = settled(screen::Tone::Loud).back();
  const auto red = [](uint16_t p) { return static_cast<int>(p >> 11) * 2; };
  const auto green = [](uint16_t p) { return static_cast<int>((p >> 5) & 63); };
  const auto blue = [](uint16_t p) { return static_cast<int>(p & 31) * 2; };
  assert(green(safe) > red(safe));
  assert(red(high) > green(high) && green(high) > blue(high));
  assert(red(loud) > blue(loud) && blue(loud) > green(loud));
}

void testInputLimits() {
  auto sameFrame = [](float a, uint32_t ms_a, float b, uint32_t ms_b) {
    screen::Wave wave_a, wave_b;
    Pixels frame_a{}, frame_b{};
    wave_a.draw(frame_a.data(), screen::Tone::Safe, a, ms_a);
    wave_b.draw(frame_b.data(), screen::Tone::Safe, b, ms_b);
    assert(frame_a == frame_b);
  };

  sameFrame(-1.0f, 0, 0.08f, 8);
  sameFrame(2.0f, std::numeric_limits<uint32_t>::max(), 1.0f, 100);
  sameFrame(std::numeric_limits<float>::quiet_NaN(), 33, 0.08f, 33);
  sameFrame(std::numeric_limits<float>::infinity(), 33, 1.0f, 33);
  sameFrame(-std::numeric_limits<float>::infinity(), 33, 0.08f, 33);
}

}  // namespace

int main() {
  testEdgesAndAnimation();
  testEnergy();
  testColor();
  testInputLimits();
}
