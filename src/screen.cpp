// 上半屏只绘制有变化的读数、状态和电量。
#include "screen.h"
#include "wave.h"

#include <algorithm>
#include <cmath>

namespace screen {
namespace {

constexpr uint16_t kWhite = 0xffff;
constexpr uint16_t kLabel = 0xef7e;  // 232, 236, 244
constexpr uint16_t kMuted = 0xc63a;  // 192, 198, 210
constexpr int kCenter = kWidth / 2;

struct Glyph {
  int width;
  int height;
  const uint8_t* mask;
};

#include "glyphs.inc"

uint16_t shade(uint16_t color, int coverage) {
  const int r = (color >> 11) * coverage / 15;
  const int g = ((color >> 5) & 63) * coverage / 15;
  const int b = (color & 31) * coverage / 15;
  return static_cast<uint16_t>((r << 11) | (g << 5) | b);
}

void draw(Panel& panel, const Glyph& glyph, int left, int center_y, uint16_t color) {
  const int top = center_y - glyph.height / 2;
  for (int y = 0; y < glyph.height; ++y) {
    for (int x = 0; x < glyph.width; ++x) {
      const int i = y * glyph.width + x;
      const int pair = glyph.mask[i / 2];
      const int alpha = i % 2 == 0 ? pair >> 4 : pair & 15;
      panel[(top + y) * kWidth + left + x] = shade(color, alpha);
    }
  }
}

void centered(Panel& panel, const Glyph& glyph, int y, uint16_t color) {
  draw(panel, glyph, kCenter - glyph.width / 2, y, color);
}

void drawBattery(Panel& panel, battery::Status status) {
  const uint16_t color = status.low() ? 0xfa8b
                         : status.level >= 0 && status.powered ? accent(Tone::Safe)
                                                              : kLabel;
  int right = kWidth - 13 - percent.width;
  draw(panel, percent, right, 17, color);
  int level = std::min(status.level, 100);
  if (level < 0) {
    draw(panel, dash, right - 8, 17, color);
    draw(panel, dash, right - 16, 17, color);
    return;
  }
  do {
    const auto& digit = small[level % 10];
    right -= digit.width + 3;
    draw(panel, digit, right, 17, color);
    level /= 10;
  } while (level);
}

// 低于两位显示范围时，用圆头折线标记下限。
void drawLessThan(Panel& panel, int left, int center_y) {
  constexpr float dx = 17.0f;
  constexpr float dy = 10.0f;
  for (int y = -14; y <= 14; ++y) {
    for (int x = -4; x <= 21; ++x) {
      const float t = std::clamp((dx * x + dy * std::abs(y)) / (dx * dx + dy * dy),
                                 0.0f, 1.0f);
      const float u = x - t * dx;
      const float v = std::abs(y) - t * dy;
      const float cover = std::clamp(4.0f - std::sqrt(u * u + v * v), 0.0f, 1.0f);
      panel[(center_y + y) * kWidth + left + x] = shade(kWhite, std::lround(15 * cover));
    }
  }
}

void drawNumber(Panel& panel, int db) {
  constexpr int y = 78;
  if (db <= 0) {
    draw(panel, dash, kCenter - 10, y, kMuted);
    draw(panel, dash, kCenter + 5, y, kMuted);
    return;
  }

  const bool under = db < 10;
  db = std::clamp(db, 10, 120);
  const int first = db < 100 ? 10 : 100;
  const int gap = db < 100 ? 4 : 2;
  int width = 0;
  for (int place = first; place; place /= 10) {
    width += large[db / place % 10].width + (place > 1 ? gap : 0);
  }
  const int prefix = under ? 30 : 0;
  int x = kCenter - (width + prefix) / 2;
  if (under) {
    drawLessThan(panel, x + 4, y);
    x += prefix;
  }
  for (int place = first; place; place /= 10) {
    const auto& digit = large[db / place % 10];
    draw(panel, digit, x, y, kWhite);
    x += digit.width + gap;
  }
}

void drawStatus(Panel& panel, Tone tone) {
  const auto& label = tone == Tone::Safe ? safe : tone == Tone::High ? high : loud;
  const uint16_t color = accent(tone);
  constexpr int y = 150;
  constexpr int radius = 4;
  constexpr int dot_x = 41;
  for (int dy = -radius; dy <= radius; ++dy) {
    for (int dx = -radius; dx <= radius; ++dx) {
      const float distance = std::sqrt(static_cast<float>(dx * dx + dy * dy));
      const float coverage = std::clamp(radius + 0.5f - distance, 0.0f, 1.0f);
      panel[(y + dy) * kWidth + dot_x + dx] = shade(color, std::lround(coverage * 15));
    }
  }
  draw(panel, label, 53, y, color);
}

}  // namespace

Tone toneFor(int db, period::Period period) {
  const bool night = period == period::Period::Night;
  if (db >= (night ? 55 : 85)) return Tone::Loud;
  if (db >= (night ? 45 : 70)) return Tone::High;
  return Tone::Safe;
}

uint8_t brightness(period::Period period) {
  return period == period::Period::Night ? 80 : 150;
}

void render(Panel& panel, const State& state) {
  panel.fill(0);
  if (state.mic_error) {
    centered(panel, micError, 102, accent(Tone::High));
    centered(panel, checkMic, 128, kMuted);
    return;
  }
  const bool daytime = state.period == period::Period::Day;
  draw(panel, daytime ? day : night, daytime ? 15 : 13, 18, kLabel);
  drawBattery(panel, state.battery);
  drawNumber(panel, state.db);
  centered(panel, unit, 118, kMuted);
  drawStatus(panel, toneFor(state.db, state.period));
}

}  // namespace screen
