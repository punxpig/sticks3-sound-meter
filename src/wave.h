// 底部双层声波的动画状态与 RGB565 渲染。
#pragma once

#include "screen.h"

namespace screen {

uint16_t accent(Tone tone);

class Wave {
 public:
  Wave();

  // 输入相邻帧间隔和声级能量，写满 kWidth × kWaveHeight 个像素。
  void draw(uint16_t* pixels, Tone tone, float energy, uint32_t elapsed_ms);

 private:
  struct Rgb {
    float r, g, b;
  };

  struct Palette {
    Rgb primary, secondary;
  };

  static Palette paletteForTone(Tone tone);
  float sinAt(float radians) const;
  void paint(uint16_t* pixels, float amp) const;

  float phase_ = 0.0f;
  float smooth_energy_ = 0.15f;
  Rgb primary_{46.0f, 224.0f, 136.0f};
  Rgb secondary_{56.0f, 189.0f, 248.0f};
  float sin_lut_[256] = {};
  float envelope_[kWidth] = {};

  friend uint16_t accent(Tone tone);
};

}  // namespace screen
