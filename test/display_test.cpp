// 动画帧不得重刷未变化的数字区，计时器溢出也不能停住波形。
#include "display.h"

#include <algorithm>
#include <cassert>

void testIndependentRefresh() {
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
  state.mic_error = false;
  changes = display.update(state, 0.15f, start + 9000);
  assert(changes.panel && changes.band);
  assert(std::any_of(display.band.begin(), display.band.end(), [](auto p) { return p != 0; }));
  changes = display.update(state, 0.15f, start + 9001);
  assert(!changes.panel && !changes.band);
  changes = display.update(state, 0.15f, start + 9050);
  assert(!changes.panel && changes.band);
}

void testCaptureCadence() {
  screen::Display display;
  screen::Wave direct;
  screen::Band expected{};
  screen::State state;
  state.db = 58;
  constexpr uint32_t start = UINT32_MAX - 100;
  uint32_t last = start;
  int frames = 0;
  // 48 kHz、1024 点的采样循环，每 21.33 ms 左右提供一次刷新机会。
  constexpr int blocks = 470;
  for (int i = 0; i <= blocks; ++i) {
    const uint32_t now = start + (i * 1024u * 1000u) / 48000u;
    const auto changes = display.update(state, 0.15f, now);
    assert(changes.panel == (i == 0));
    if (changes.band) {
      if (i != 0) {
        assert(now - last >= 25 && now - last <= 65);
      }
      // 动画始终使用相邻实际帧的间隔，定时余量只决定刷新时机。
      direct.draw(expected.data(), screen::Tone::Safe, 0.15f, now - last);
      assert(display.band == expected);
      last = now;
      ++frames;
    }
  }
  constexpr uint32_t duration = blocks * 1024u * 1000u / 48000u;
  assert(frames == 1 + duration / screen::kFrameIntervalMs);
}

void testJitterAndStall() {
  screen::Display display;
  screen::State state;
  constexpr uint32_t start = UINT32_MAX - 23;
  assert(display.update(state, 0.15f, start).band);
  uint32_t last = 0;
  uint32_t elapsed = 0;
  int frames = 0;
  constexpr uint32_t delays[] = {18, 27, 15, 25, 21, 24, 19};
  for (int i = 0; i < 470; ++i) {
    elapsed += delays[i % 7];
    const auto changes = display.update(state, 0.15f, start + elapsed);
    if (!changes.band) continue;
    assert(elapsed - last >= 25);
    assert(elapsed - last <= 90);
    last = elapsed;
    ++frames;
  }
  int target = elapsed / screen::kFrameIntervalMs;
  assert(frames >= target - 1 && frames <= target);

  elapsed += 10000;
  assert(display.update(state, 0.15f, start + elapsed).band);
  assert(!display.update(state, 0.15f, start + elapsed + 1).band);
  assert(!display.update(state, 0.15f, start + elapsed + 49).band);
  assert(display.update(state, 0.15f, start + elapsed + 50).band);
}

int main() {
  testIndependentRefresh();
  testCaptureCadence();
  testJitterAndStall();
}
