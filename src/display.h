// 屏幕分区独立计时。静态内容保持不变时，只发送底部 68 行。
#pragma once

#include "screen.h"
#include "wave.h"

namespace screen {

struct Changes {
  bool brightness;
  bool panel;
  bool band;
};

class Display {
 public:
  Changes update(const State& state, float energy, uint32_t now) {
    const bool light = !started_ || state.period != previous_.period;
    const bool redraw = light || state.db != previous_.db ||
                        state.mic_error != previous_.mic_error ||
                        state.battery.level != previous_.battery.level ||
                        state.battery.powered != previous_.battery.powered;
    const uint32_t elapsed = now - last_frame_;
    const bool animate = !started_ || state.mic_error != previous_.mic_error ||
                         (!state.mic_error && elapsed >= kFrameIntervalMs);
    if (redraw) render(panel, state);
    if (animate) {
      if (state.mic_error) {
        band.fill(0);
      } else {
        wave_.draw(band.data(), toneFor(state.db, state.period), energy,
                   started_ ? elapsed : 0);
      }
      last_frame_ = now;
    }
    started_ = true;
    previous_ = state;
    return {light, redraw, animate};
  }

  Panel panel{};
  Band band{};

 private:
  Wave wave_;
  State previous_{};
  uint32_t last_frame_ = 0;
  bool started_ = false;
};

}  // namespace screen
