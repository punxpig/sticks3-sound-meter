// 用设备的两块 RGB565 缓冲区导出预览，不另写一套绘制逻辑。
#include "display.h"

#include <array>
#include <cstdio>
#include <cstdlib>

namespace {

template <typename Pixels>
void writeRgb(const Pixels& pixels) {
  std::array<unsigned char, screen::kWidth * 3> line{};
  std::size_t i = 0;
  for (uint16_t pixel : pixels) {
    line[i++] = (pixel >> 11) * 255 / 31;
    line[i++] = ((pixel >> 5) & 63) * 255 / 63;
    line[i++] = (pixel & 31) * 255 / 31;
    if (i == line.size()) {
      std::fwrite(line.data(), 1, i, stdout);
      i = 0;
    }
  }
}

struct Scene {
  screen::State state;
  float energy;
  screen::Display display{};
};

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 1;
  const int db = std::atoi(argv[1]);
  const int frames = std::atoi(argv[2]);
  if ((db && (db < 30 || db > 120)) || frames < 1 || frames > 200) return 1;
  using period::Period;
  Scene scenes[] = {
      {{Period::Day, {85, false}, 58}, 0.35f},
      {{Period::Day, {52, true}, 74}, 0.65f},
      {{Period::Night, {15, false}, 88}, 0.92f},
      {{Period::Day, {100, true}, 104}, 1.0f},
  };
  const int count = db ? 2 : 4;
  if (db) {
    scenes[0].state.db = db;
    scenes[0].energy = (db - 32.0f) / 60.0f;
    scenes[1] = scenes[0];
    scenes[1].state.period = Period::Night;
  }
  // 先让动画从开机默认色过渡到对应时段和声级的颜色。
  constexpr int warmup = 20;
  for (int n = 0; n < warmup + frames; ++n) {
    for (int i = 0; i < count; ++i) {
      auto& scene = scenes[i];
      scene.display.update(scene.state, scene.energy, n * screen::kFrameIntervalMs);
      if (n >= warmup) {
        writeRgb(scene.display.panel);
        writeRgb(scene.display.band);
      }
    }
  }
  return std::ferror(stdout) ? 1 : 0;
}
