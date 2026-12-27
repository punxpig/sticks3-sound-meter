// 动画帧不得重刷未变化的数字区，计时器溢出也不能停住波形。
#include "display.h"

#include <algorithm>
#include <cassert>

int main() {
  screen::Display display;
  screen::State state;
  constexpr uint32_t start = UINT32_MAX - 25;
  auto changes = display.update(state, 0.2f, start);
  assert(changes.panel && changes.band && changes.brightness);
  const auto first = display.band;
  changes = display.update(state, 0.9f, start + 49);
  assert(!changes.panel && !changes.band && !changes.brightness);
  assert(display.band == first);
  changes = display.update(state, 0.9f, start + 50);
  assert(!changes.panel && changes.band && !changes.brightness);
  assert(display.band != first);

  state.db = 58;
  changes = display.update(state, 0.9f, start + 60);
  assert(changes.panel && !changes.band && !changes.brightness);
  assert(display.panel[150 * screen::kWidth + 41] == screen::accent(screen::Tone::Safe));
  state.period = period::Period::Night;
  changes = display.update(state, 0.9f, start + 80);
  assert(changes.panel && !changes.band && changes.brightness);
  assert(display.panel[150 * screen::kWidth + 41] == screen::accent(screen::Tone::Loud));
  state.battery = {57, true};
  changes = display.update(state, 0.9f, start + 100);
  assert(changes.panel && changes.band && !changes.brightness);
  const auto stable = display.panel;
  for (int i = 3; i <= 100; ++i) {
    changes = display.update(state, 0.4f, start + 50 * i);
    assert(!changes.panel && changes.band && !changes.brightness);
    assert(display.panel == stable);
  }

  state.mic_error = true;
  changes = display.update(state, 0, start + 5001);
  assert(changes.panel && changes.band);
  assert(std::all_of(display.band.begin(), display.band.end(), [](auto p) { return p == 0; }));
  changes = display.update(state, 0, start + 5101);
  assert(!changes.panel && !changes.band);
}
