// 在实际 RGB565 像素上检查昼夜、阈值、数字边界和电量。
#include "screen.h"
#include "wave.h"

#include <algorithm>
#include <cassert>

using period::Period;
using screen::Tone;

int main() {
  assert(screen::toneFor(69, Period::Day) == Tone::Safe);
  assert(screen::toneFor(70, Period::Day) == Tone::High);
  assert(screen::toneFor(84, Period::Day) == Tone::High);
  assert(screen::toneFor(85, Period::Day) == Tone::Loud);
  assert(screen::toneFor(44, Period::Night) == Tone::Safe);
  assert(screen::toneFor(45, Period::Night) == Tone::High);
  assert(screen::toneFor(54, Period::Night) == Tone::High);
  assert(screen::toneFor(55, Period::Night) == Tone::Loud);
  assert(screen::brightness(Period::Day) == 150);
  assert(screen::brightness(Period::Night) == 80);

  screen::Panel panel;
  auto pixel = [&](int x, int y) { return panel.at(y * screen::kWidth + x); };
  auto count = [&](int x0, int y0, int x1, int y1, uint16_t color) {
    int total = 0;
    for (int y = y0; y <= y1; ++y) {
      for (int x = x0; x <= x1; ++x) total += pixel(x, y) == color;
    }
    return total;
  };

  for (auto period : {Period::Day, Period::Night}) {
    for (int db = 1; db <= 120; ++db) {
      screen::render(panel, {period, {100, true}, db});
      assert(count(0, 55, 134, 101, 0xffff) > 500);
      assert(count(0, 111, 134, 124, 0xc63a) > 10);
      const auto color = screen::accent(screen::toneFor(db, period));
      assert(pixel(41, 150) == color);
      assert(count(53, 139, 96, 160, color) > 50);
      assert(count(0, 163, 134, 171, 0) == 9 * 135);
      for (int y = 0; y < screen::kWaveTop; ++y) {
        assert(pixel(6, y) == 0 && pixel(128, y) == 0);
      }
    }
  }

  screen::render(panel, {Period::Day, {}, 1});
  const auto below = panel;
  screen::render(panel, {Period::Day, {}, 9});
  assert(panel == below);
  screen::render(panel, {Period::Day, {}, 10});
  assert(panel != below);
  const auto ten = panel;
  screen::render(panel, {Period::Day, {}, 15});
  assert(panel != ten);
  const auto quiet = panel;
  screen::render(panel, {Period::Day, {}, 28});
  assert(panel != quiet);
  const auto soft = panel;
  screen::render(panel, {Period::Day, {}, 30});
  assert(panel != soft);

  for (int n = -1; n <= 100; ++n) {
    screen::render(panel, {Period::Day, {n, true}, 58});
    const auto color = n < 0 ? 0xef7e : n <= 20 ? 0xfa8b : screen::accent(Tone::Safe);
    assert(count(70, 11, 123, 24, color) > 0);
  }
  screen::render(panel, {});
  assert(count(0, 55, 134, 101, 0xffff) == 0);
  assert(count(55, 76, 80, 80, 0xc63a) > 0);
  screen::render(panel, {Period::Day, {}, 0, true});
  assert(pixel(41, 150) == 0);
  assert(std::count(panel.begin(), panel.end(), screen::accent(Tone::High)) > 0);
}
