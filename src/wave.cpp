#include "wave.h"

#include <algorithm>
#include <cmath>

namespace screen {
namespace {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kTwoPi = 6.28318530717958647692f;
// 两条波的倍率为 9/10 和 13/10，十圈后同时回到原相位。
constexpr float kPhasePeriod = 10.0f * kTwoPi;

uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b) {
  return static_cast<uint16_t>(((r & 0xF8) << 8) |
                               ((g & 0xFC) << 3) | (b >> 3));
}

uint8_t colorByte(float value) {
  return static_cast<uint8_t>(std::clamp(value, 0.0f, 255.0f));
}

}  // namespace

Wave::Palette Wave::paletteForTone(Tone tone) {
  switch (tone) {
    case Tone::High:
      return {{255.0f, 184.0f, 36.0f}, {255.0f, 120.0f, 48.0f}};
    case Tone::Loud:
      return {{255.0f, 76.0f, 84.0f}, {236.0f, 72.0f, 153.0f}};
    case Tone::Safe:
    default:
      return {{46.0f, 224.0f, 136.0f}, {56.0f, 189.0f, 248.0f}};
  }
}

uint16_t accent(Tone tone) {
  const auto color = Wave::paletteForTone(tone).primary;
  return rgb565(colorByte(color.r), colorByte(color.g), colorByte(color.b));
}

Wave::Wave() {
  for (int i = 0; i < 256; ++i) {
    sin_lut_[i] = std::sin(kTwoPi * static_cast<float>(i) / 256.0f);
  }
  // 包络让左右边界收束到同一高度，避免浮点舍入导致负底数的分数次幂。
  for (int x = 0; x < kWidth - 1; ++x) {
    const float nx = static_cast<float>(x) / static_cast<float>(kWidth - 1);
    envelope_[x] = std::pow(std::max(0.0f, std::sin(nx * kPi)), 1.15f);
  }
  envelope_[kWidth - 1] = 0.0f;
}

float Wave::sinAt(float radians) const {
  const float position = radians * (256.0f / kTwoPi);
  // 向下取整使负相位也能正确沿同一个周期插值。
  const int index = static_cast<int>(std::floor(position));
  const float fraction = position - static_cast<float>(index);
  const float a = sin_lut_[static_cast<unsigned>(index) & 255u];
  const float b = sin_lut_[(static_cast<unsigned>(index) + 1u) & 255u];
  return a + (b - a) * fraction;
}

void Wave::draw(uint16_t* pixels, Tone tone, float energy, uint32_t elapsed_ms) {
  const float dt = std::clamp(static_cast<float>(elapsed_ms) * 0.001f,
                              0.008f, 0.1f);
  const auto target = paletteForTone(tone);
  const float color_ease = std::clamp(dt * 7.0f, 0.0f, 1.0f);
  primary_.r += (target.primary.r - primary_.r) * color_ease;
  primary_.g += (target.primary.g - primary_.g) * color_ease;
  primary_.b += (target.primary.b - primary_.b) * color_ease;
  secondary_.r += (target.secondary.r - secondary_.r) * color_ease;
  secondary_.g += (target.secondary.g - secondary_.g) * color_ease;
  secondary_.b += (target.secondary.b - secondary_.b) * color_ease;

  // 较快跟随突然变响的声音，减弱时缓慢回落。
  const float clamped_energy =
      std::clamp(std::isnan(energy) ? 0.08f : energy, 0.08f, 1.0f);
  const float energy_ease =
      clamped_energy > smooth_energy_ ? std::clamp(dt * 12.0f, 0.0f, 1.0f)
                                      : std::clamp(dt * 4.5f, 0.0f, 1.0f);
  smooth_energy_ += (clamped_energy - smooth_energy_) * energy_ease;

  phase_ += dt * (2.2f + smooth_energy_ * 2.8f);
  if (phase_ >= kPhasePeriod) {
    phase_ -= kPhasePeriod;
  }

  paint(pixels, 7.0f + smooth_energy_ * 16.0f);
}

void Wave::paint(uint16_t* pixels, float amp) const {
  constexpr float inv_w = 1.0f / static_cast<float>(kWidth - 1);
  constexpr float base_y = static_cast<float>(kWaveHeight) * 0.50f;
  float back[kWidth];
  float front[kWidth];
  for (int x = 0; x < kWidth; ++x) {
    const float nx = static_cast<float>(x) * inv_w;
    const float env = envelope_[x];
    back[x] = base_y -
              sinAt(nx * kPi * 2.0f + phase_ * 0.9f) * (amp * 0.95f) * env;
    front[x] = base_y -
               sinAt(nx * kPi * 1.5f - phase_ * 1.3f + 2.4f) *
                   (amp * 0.68f) * env;
  }

  const float cr = primary_.r + (255.0f - primary_.r) * 0.50f;
  const float cg = primary_.g + (255.0f - primary_.g) * 0.50f;
  const float cb = primary_.b + (255.0f - primary_.b) * 0.50f;

  for (int y = 0; y < kWaveHeight; ++y) {
    uint16_t* row = pixels + y * kWidth;
    const float fy = static_cast<float>(y);

    for (int x = 0; x < kWidth; ++x) {
      float r = 0.0f;
      float g = 0.0f;
      float b = 0.0f;

      // 后层使用次色，前层使用主色和更亮的波峰。
      const float d0 = fy - back[x];
      if (d0 > -1.4f) {
        const float cov0 = std::clamp((d0 + 1.0f) * 0.5f, 0.0f, 1.0f);
        const float a_fill0 = cov0 * 0.24f;
        r = secondary_.r * a_fill0;
        g = secondary_.g * a_fill0;
        b = secondary_.b * a_fill0;
        const float line0 = std::clamp(1.0f - std::fabs(d0) * 0.61f, 0.0f, 1.0f);
        if (line0 > 0.0f) {
          const float a_l0 = line0 * 0.72f;
          const float inv0 = 1.0f - a_l0;
          r = r * inv0 + secondary_.r * a_l0;
          g = g * inv0 + secondary_.g * a_l0;
          b = b * inv0 + secondary_.b * a_l0;
        }
      }

      const float d1 = fy - front[x];
      if (d1 > -1.8f) {
        const float cov1 = std::clamp((d1 + 1.0f) * 0.5f, 0.0f, 1.0f);
        const float a_fill1 = cov1 * 0.36f;
        const float inv1 = 1.0f - a_fill1;
        r = r * inv1 + primary_.r * a_fill1;
        g = g * inv1 + primary_.g * a_fill1;
        b = b * inv1 + primary_.b * a_fill1;
        const float line1 = std::clamp(1.0f - std::fabs(d1) * 0.51f, 0.0f, 1.0f);
        if (line1 > 0.0f) {
          const float a_l1 = std::clamp(line1 * 1.05f, 0.0f, 1.0f);
          const float inv_c = 1.0f - a_l1;
          r = r * inv_c + cr * a_l1;
          g = g * inv_c + cg * a_l1;
          b = b * inv_c + cb * a_l1;
        }
      }

      row[x] = rgb565(colorByte(r), colorByte(g), colorByte(b));
    }
  }
}

}  // namespace screen
