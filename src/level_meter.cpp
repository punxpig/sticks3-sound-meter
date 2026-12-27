// 连续 A 计权滤波、等效声级、快速电平与底噪修正。
#include "level_meter.h"

#include <cmath>

namespace meter {
namespace {

constexpr float kInvFullScale = 1.0f / 32768.0f;
constexpr float kDefaultCalibrationOffsetDb = 94.0f;
constexpr float kAWeightingGainLinear = 1.2588819f;  // 1 kHz 增益补偿
constexpr float kSampleRate = 48000.0f;
constexpr std::size_t kFrameSamples = 1024;
constexpr std::size_t kLeqWindowSamples = 48000;
constexpr float kDisabledNoiseFloorDba = -1.0f;
constexpr int kMinDisplayDb = 1;
constexpr int kMaxDisplayDb = 120;
constexpr float kFastAttackAlpha = 0.45f;
constexpr float kFastReleaseAlpha = 0.16f;
constexpr float kLn10Over10 = 0.2302585092994045684f;

struct FilterSection {
  float b0;
  float b1;
  float a1;
};

float clampFloat(float value, float low, float high) {
  if (value < low) {
    return low;
  }
  if (value > high) {
    return high;
  }
  return value;
}

int displayDbFromDba(float dba) {
  if (!std::isfinite(dba) || dba <= kMinDisplayDb) {
    return kMinDisplayDb;
  }
  if (dba >= kMaxDisplayDb) {
    return kMaxDisplayDb;
  }
  return static_cast<int>(std::lround(dba));
}

bool validNoiseFloorDba(float dba) {
  return std::isfinite(dba) && dba >= 0.0f;
}

float dbaToPower(float dba) {
  return std::pow(10.0f, dba * 0.1f);
}

float differenceDba(float total, float floor) {
  const float power = dbaToPower(total) - dbaToPower(floor);
  if (std::isfinite(power) && power > 0.0f) {
    return 10.0f * std::log10(power);
  }

  // 极端值或接近的两个声级在对数域相减。
  return total + std::log(-std::expm1((floor - total) * kLn10Over10)) /
                     kLn10Over10;
}

float prewarpedAngularFrequency(float frequency) {
  constexpr float pi = 3.14159265358979323846f;
  return 2.0f * kSampleRate * std::tan(pi * frequency / kSampleRate);
}

FilterSection highPass(float frequency) {
  const float w = prewarpedAngularFrequency(frequency);
  const float k = 2.0f * kSampleRate;
  const float normalizer = 1.0f / (k + w);
  return {k * normalizer, -k * normalizer, (w - k) * normalizer};
}

FilterSection lowPass(float frequency) {
  const float w = prewarpedAngularFrequency(frequency);
  const float k = 2.0f * kSampleRate;
  const float normalizer = 1.0f / (k + w);
  return {w * normalizer, w * normalizer, (w - k) * normalizer};
}

inline float runSection(float b0, float b1, float a1, float& x1, float& y1,
                        float x) {
  const float y = b0 * x + b1 * x1 - a1 * y1;
  x1 = x;
  y1 = y;
  return y;
}

float dbfsFromEnergy(float sum_squares, std::size_t count) {
  const float rms = std::sqrt(sum_squares / static_cast<float>(count));
  return rms < 1.0e-7f ? kSilenceDbfs : 20.0f * std::log10(rms);
}

float rawLevelForDbfs(float dbfs, float offset) {
  // 数字静音不随校准偏移量增大而抬升。
  return dbfs <= kSilenceDbfs ? 0.0f : dbfs + offset;
}

}  // namespace

float waveEnergyForDba(float dba) {
  if (!std::isfinite(dba)) {
    return 0.08f;
  }
  if (dba >= 92.0f) {
    return 1.0f;
  }
  // 10 dBA 起逐步放大轻声变化，保留较响声级的波形幅度。
  if (dba < 45.0f) {
    return clampFloat(0.08f + (dba - 10.0f) * (0.27f / 35.0f), 0.08f, 0.35f);
  }
  return clampFloat(0.35f + (dba - 45.0f) * (0.65f / 47.0f), 0.35f, 1.0f);
}

SoundLevelAnalyzer::SoundLevelAnalyzer(float calibration_offset_db)
    : calibration_offset_db_(kDefaultCalibrationOffsetDb),
      last_dbfs_a_(kSilenceDbfs),
      fast_ema_dba_(0.0f),
      noise_floor_dba_(kDisabledNoiseFloorDba),
      sum_squares_(0.0f),
      sample_count_(0),
      filter_initialized_(false),
      window_clipped_(false),
      last_window_clipped_(false) {
  setCalibrationOffsetDb(calibration_offset_db);

  // A 计权的四阶高通、二阶低通经双线性变换离散化。
  const FilterSection sections[] = {
      highPass(20.598997f), highPass(20.598997f), highPass(107.65265f),
      highPass(737.86223f), lowPass(12194.217f), lowPass(12194.217f)};
  for (int i = 0; i < 6; ++i) {
    b0_[i] = sections[i].b0;
    b1_[i] = sections[i].b1;
    a1_[i] = sections[i].a1;
    x1_[i] = 0.0f;
    y1_[i] = 0.0f;
  }
}

void SoundLevelAnalyzer::reset() {
  for (int i = 0; i < 6; ++i) {
    x1_[i] = 0.0f;
    y1_[i] = 0.0f;
  }
  last_dbfs_a_ = kSilenceDbfs;
  fast_ema_dba_ = 0.0f;
  filter_initialized_ = false;
  window_clipped_ = false;
  last_window_clipped_ = false;
  sum_squares_ = 0.0f;
  sample_count_ = 0;
}

WeightedLevel SoundLevelAnalyzer::process(const int16_t* samples,
                                          std::size_t count) {
  bool ready = false;
  if (samples != nullptr) {
    while (count != 0) {
      const auto size = count < kFrameSamples ? count : kFrameSamples;
      if (processFrame(samples, size)) {
        ready = true;
      }
      samples += size;
      count -= size;
    }
  }

  const float raw = rawLevelForDbfs(last_dbfs_a_, calibration_offset_db_);
  const float corrected = subtractNoiseFloorDba(raw, noise_floor_dba_);
  return {ready, last_dbfs_a_, raw, corrected,
          ready ? displayDbFromDba(corrected) : 0, fast_ema_dba_,
          waveEnergyForDba(fast_ema_dba_), ready && last_window_clipped_};
}

bool SoundLevelAnalyzer::processFrame(const int16_t* samples,
                                     std::size_t count) {
  // 连续高通滤波消除直流，初始化历史值以抑制启动时的阶跃。
  if (!filter_initialized_) {
    x1_[0] = static_cast<float>(samples[0]) * kInvFullScale;
    filter_initialized_ = true;
  }

  // 缓存滤波系数，利用 ESP32-S3 的单精度浮点运算。
  const float b0_0 = b0_[0], a1_0 = a1_[0];
  const float b0_1 = b0_[1], b1_1 = b1_[1], a1_1 = a1_[1];
  const float b0_2 = b0_[2], b1_2 = b1_[2], a1_2 = a1_[2];
  const float b0_3 = b0_[3], b1_3 = b1_[3], a1_3 = a1_[3];
  const float b0_4 = b0_[4], b1_4 = b1_[4], a1_4 = a1_[4];
  const float b0_5 = b0_[5], b1_5 = b1_[5], a1_5 = a1_[5];

  float frame_sum_sq = 0.0f;
  // M5Unified 的 16 位输出在两端各保留 16 个码值。
  constexpr int kLimitMargin = 16;
  bool frame_clipped = false;
  for (std::size_t i = 0; i < count; ++i) {
    const int16_t sample = samples[i];
    frame_clipped |= sample <= INT16_MIN + kLimitMargin || sample >= INT16_MAX - kLimitMargin;
    float x = static_cast<float>(sample) * kInvFullScale;
    // 先求差再乘系数，避免大直流偏置影响微弱信号的精度。
    const float first = b0_0 * (x - x1_[0]) - a1_0 * y1_[0];
    x1_[0] = x;
    y1_[0] = first;
    x = first;
    x = runSection(b0_1, b1_1, a1_1, x1_[1], y1_[1], x);
    x = runSection(b0_2, b1_2, a1_2, x1_[2], y1_[2], x);
    x = runSection(b0_3, b1_3, a1_3, x1_[3], y1_[3], x);
    x = runSection(b0_4, b1_4, a1_4, x1_[4], y1_[4], x);
    x = runSection(b0_5, b1_5, a1_5, x1_[5], y1_[5], x);
    x *= kAWeightingGainLinear;
    frame_sum_sq += x * x;
  }

  window_clipped_ |= frame_clipped;
  sum_squares_ += frame_sum_sq;
  sample_count_ += count;

  // 快速电平独立于 Leq，每个约 21 ms 的音频帧更新一次。
  const float frame_raw_dba =
      rawLevelForDbfs(dbfsFromEnergy(frame_sum_sq, count), calibration_offset_db_);
  const float frame_dba = subtractNoiseFloorDba(frame_raw_dba, noise_floor_dba_);
  const float clamped_fast =
      clampFloat(frame_dba, 0.0f, kMaxDisplayDb);
  const float alpha =
      clamped_fast > fast_ema_dba_ ? kFastAttackAlpha : kFastReleaseAlpha;
  // 短块按实际持续时间更新，保持约 21 ms 整帧的快慢响应。
  const float frame_alpha = count == kFrameSamples
      ? alpha
      : 1.0f - std::pow(1.0f - alpha,
                         static_cast<float>(count) / kFrameSamples);
  fast_ema_dba_ += frame_alpha * (clamped_fast - fast_ema_dba_);

  // 以完整帧结算等效声级，1024 样本帧每 47 帧产生一次读数。
  if (sample_count_ < kLeqWindowSamples) {
    return false;
  }

  last_dbfs_a_ = dbfsFromEnergy(sum_squares_, sample_count_);
  last_window_clipped_ = window_clipped_;
  window_clipped_ = false;
  sum_squares_ = 0.0f;
  sample_count_ = 0;
  return true;
}

void SoundLevelAnalyzer::setCalibrationOffsetDb(float calibration_offset_db) {
  if (std::isfinite(calibration_offset_db)) {
    calibration_offset_db_ = calibration_offset_db;
  }
}

float SoundLevelAnalyzer::calibrationOffsetDb() const {
  return calibration_offset_db_;
}

float SoundLevelAnalyzer::lastDbfsA() const {
  return last_dbfs_a_;
}

void SoundLevelAnalyzer::setNoiseFloorDba(float noise_floor_dba) {
  noise_floor_dba_ = validNoiseFloorDba(noise_floor_dba)
                         ? noise_floor_dba
                         : kDisabledNoiseFloorDba;
}

void SoundLevelAnalyzer::clearNoiseFloor() {
  noise_floor_dba_ = kDisabledNoiseFloorDba;
}

bool SoundLevelAnalyzer::hasNoiseFloor() const {
  return validNoiseFloorDba(noise_floor_dba_);
}

float SoundLevelAnalyzer::noiseFloorDba() const {
  return noise_floor_dba_;
}

bool estimateNoiseFloorDba(float measured_total_dba, float reference_dba,
                           float& noise_floor_dba) {
  if (!std::isfinite(measured_total_dba) || !std::isfinite(reference_dba) ||
      measured_total_dba <= reference_dba) {
    return false;
  }

  const float estimate = differenceDba(measured_total_dba, reference_dba);
  if (!validNoiseFloorDba(estimate)) {
    return false;
  }
  noise_floor_dba = estimate;
  return true;
}

float subtractNoiseFloorDba(float measured_total_dba, float noise_floor_dba) {
  if (!std::isfinite(measured_total_dba)) {
    return 0.0f;
  }
  if (!validNoiseFloorDba(noise_floor_dba)) {
    return measured_total_dba;
  }
  if (measured_total_dba <= noise_floor_dba) {
    return 0.0f;
  }
  return differenceDba(measured_total_dba, noise_floor_dba);
}

}  // namespace meter
