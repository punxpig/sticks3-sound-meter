// 48 kHz PCM 的 A 计权声级估算与参考声源校准。
#pragma once

#include <cstddef>
#include <cstdint>

namespace meter {

constexpr float kSilenceDbfs = -140.0f;

struct WeightedLevel {
  bool ready;
  float dbfs_a;
  float raw_leq_dba;
  float leq_dba;
  int display_db;
  float fast_dba;
  float wave_energy;
  bool clipped;  // 本次完成的 Leq 窗内出现驱动限幅值。
};

class SoundLevelAnalyzer {
 public:
  explicit SoundLevelAnalyzer(float calibration_offset_db = 94.0f);

  void reset();

  // 输入连续的有符号 16 位单声道采样（48 kHz）。
  // 每帧最多 1024 个样本，达到 48000 个样本的帧结束时更新 Leq。
  // 大块输入会分成多帧，跨过多个窗口时返回最后一次 Leq。
  // Fast 与 wave_energy 随每帧更新。
  WeightedLevel process(const int16_t* samples, std::size_t count);
  void setCalibrationOffsetDb(float calibration_offset_db);
  float calibrationOffsetDb() const;
  float lastDbfsA() const;
  void setNoiseFloorDba(float noise_floor_dba);
  void clearNoiseFloor();
  bool hasNoiseFloor() const;
  float noiseFloorDba() const;

 private:
  bool processFrame(const int16_t* samples, std::size_t count);

  float b0_[6];
  float b1_[6];
  float a1_[6];
  float x1_[6];
  float y1_[6];
  float calibration_offset_db_;
  float last_dbfs_a_;
  float fast_ema_dba_;
  float noise_floor_dba_;
  float sum_squares_;
  std::size_t sample_count_;
  bool filter_initialized_;
  bool window_clipped_;
  bool last_window_clipped_;
};

bool estimateNoiseFloorDba(float measured_total_dba, float reference_dba,
                           float& noise_floor_dba);
float subtractNoiseFloorDba(float measured_total_dba, float noise_floor_dba);
float waveEnergyForDba(float dba);

}  // namespace meter
