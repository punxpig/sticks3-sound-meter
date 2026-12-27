// 使用合成 PCM 验证采样窗口、计权响应和校准结果。
#include "level_meter.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <limits>
#include <vector>

namespace {

constexpr std::size_t kSamplesPerSecond = 48000;
constexpr double kPi = 3.14159265358979323846;

std::vector<int16_t> sineWave(double frequency, double amplitude,
                              std::size_t count = kSamplesPerSecond) {
  std::vector<int16_t> samples(count);
  for (std::size_t i = 0; i < count; ++i) {
    const double phase = 2.0 * kPi * frequency * i / kSamplesPerSecond;
    samples[i] = static_cast<int16_t>(std::lround(amplitude * std::sin(phase)));
  }
  return samples;
}

meter::WeightedLevel feed(meter::SoundLevelAnalyzer& analyzer,
                          const std::vector<int16_t>& samples,
                          std::size_t frame_size = 1024) {
  meter::WeightedLevel level{};
  for (std::size_t offset = 0; offset < samples.size(); offset += frame_size) {
    const std::size_t size = std::min(frame_size, samples.size() - offset);
    const auto reading = analyzer.process(samples.data() + offset, size);
    if (reading.ready) {
      level = reading;
    }
  }
  return level;
}

void testFrequencyResponse() {
  const auto reference_wave = sineWave(1000.0, 9000.0);
  meter::SoundLevelAnalyzer reference;
  const auto level = feed(reference, reference_wave);
  const double expected_dbfs = 20.0 * std::log10(9000.0 / std::sqrt(2.0) / 32768.0);
  assert(level.ready);
  assert(std::abs(level.dbfs_a - expected_dbfs) < 0.35);

  meter::SoundLevelAnalyzer low;
  const auto low_level = feed(low, sineWave(100.0, 9000.0));
  assert(low_level.ready);
  assert(low_level.dbfs_a < level.dbfs_a - 15.0f);

  meter::SoundLevelAnalyzer quiet;
  const auto quiet_level = feed(quiet, sineWave(1000.0, 900.0));
  assert(quiet_level.ready);
  assert(std::abs(level.dbfs_a - quiet_level.dbfs_a - 20.0f) < 0.1f);
  assert(quiet_level.display_db < level.display_db);
  assert(quiet_level.fast_dba < level.fast_dba);
  assert(quiet_level.wave_energy < level.wave_energy);
}

void testFrameWindows() {
  constexpr std::size_t kFrame = 1024;
  constexpr std::size_t kWindow = 47 * kFrame;
  const auto wave = sineWave(123.0, 9000.0, 3 * kWindow + kFrame);
  meter::SoundLevelAnalyzer analyzer;
  meter::SoundLevelAnalyzer contiguous;
  std::size_t windows = 0;

  for (std::size_t offset = 0; offset < wave.size(); offset += kFrame) {
    const auto reading = analyzer.process(wave.data() + offset, kFrame);
    const bool expected_ready = (offset + kFrame) % kWindow == 0;
    assert(reading.ready == expected_ready);
    if (expected_ready) {
      const auto expected = contiguous.process(wave.data() + windows * kWindow,
                                               kWindow);
      assert(expected.ready);
      assert(reading.dbfs_a == expected.dbfs_a);
      assert(reading.fast_dba == expected.fast_dba);
      assert(reading.wave_energy == expected.wave_energy);
      ++windows;
    }
  }
  assert(windows == 3);

  meter::SoundLevelAnalyzer one_call;
  const auto last_window = one_call.process(wave.data(), wave.size());
  const auto last_frame = analyzer.process(nullptr, 0);
  assert(last_window.ready);
  assert(last_window.dbfs_a == contiguous.lastDbfsA());
  assert(last_window.fast_dba == last_frame.fast_dba);
  assert(last_window.wave_energy == last_frame.wave_energy);

  analyzer.reset();
  assert(!analyzer.process(wave.data(), kSamplesPerSecond - 1).ready);
  const auto paused = analyzer.process(nullptr, 1);
  const auto empty = analyzer.process(wave.data(), 0);
  assert(!paused.ready && !empty.ready);
  assert(paused.fast_dba == empty.fast_dba);
  assert(paused.wave_energy == empty.wave_energy);
  assert(analyzer.process(wave.data() + kSamplesPerSecond - 1, 1).ready);
  assert(!analyzer.process(wave.data(), 1).ready);
}

void testFastResponse() {
  meter::SoundLevelAnalyzer analyzer;
  const auto frame = sineWave(1500.0, 9000.0, 1024);
  const std::vector<int16_t> silence(1024, 0);
  const auto idle = analyzer.process(silence.data(), silence.size());
  assert(!idle.ready);
  assert(idle.fast_dba == 30.0f && idle.wave_energy == 0.08f);

  const auto attack = analyzer.process(frame.data(), frame.size());
  assert(!attack.ready);
  assert(attack.fast_dba > idle.fast_dba + 10.0f);
  assert(attack.wave_energy > idle.wave_energy);
  const auto rising = analyzer.process(frame.data(), frame.size());
  assert(!rising.ready);
  assert(rising.fast_dba > attack.fast_dba);
  auto peak = rising;
  for (int i = 0; i < 15; ++i) {
    peak = analyzer.process(frame.data(), frame.size());
  }
  assert(peak.fast_dba > rising.fast_dba);
  auto release = analyzer.process(silence.data(), silence.size());
  assert(release.fast_dba < peak.fast_dba);
  assert(release.fast_dba > 30.0f);
  assert(release.wave_energy <= peak.wave_energy);
  for (int i = 0; i < 100; ++i) {
    release = analyzer.process(silence.data(), silence.size());
  }
  assert(std::abs(release.fast_dba - 30.0f) < 0.001f);
  assert(release.wave_energy == 0.08f);
  analyzer.reset();
  assert(analyzer.process(nullptr, 0).fast_dba == 30.0f);
}

void testCalibration() {
  const auto wave = sineWave(1000.0, 9000.0);
  meter::SoundLevelAnalyzer analyzer;
  analyzer.setCalibrationOffsetDb(110.0f);
  analyzer.setCalibrationOffsetDb(std::numeric_limits<float>::quiet_NaN());
  assert(analyzer.calibrationOffsetDb() == 110.0f);

  auto reading = feed(analyzer, wave);
  assert(reading.ready);
  assert(std::abs(reading.raw_leq_dba - (reading.dbfs_a + 110.0f)) < 0.01f);
  assert(reading.raw_leq_dba == reading.leq_dba);
  assert(reading.display_db == static_cast<int>(std::lround(reading.leq_dba)));

  float floor = 0.0f;
  assert(meter::estimateNoiseFloorDba(54.0f, 45.0f, floor));
  assert(floor > 53.0f && floor < 54.0f);
  assert(std::abs(meter::subtractNoiseFloorDba(54.0f, floor) - 45.0f) < 0.05f);
  assert(std::abs(meter::subtractNoiseFloorDba(75.0f, floor) - 75.0f) < 0.05f);
  const float saved_floor = floor;
  assert(!meter::estimateNoiseFloorDba(45.0f, 45.0f, floor));
  assert(!meter::estimateNoiseFloorDba(40.0f, 45.0f, floor));
  assert(!meter::estimateNoiseFloorDba(std::numeric_limits<float>::infinity(),
                                      45.0f, floor));
  assert(floor == saved_floor);
  assert(meter::subtractNoiseFloorDba(45.0f, floor) == 0.0f);
  assert(meter::subtractNoiseFloorDba(45.0f, -1.0f) == 45.0f);

  const float offset = meter::calibrationOffsetForReferenceDba(-28.0f, 70.0f, -1.0f);
  assert(std::abs(offset - 98.0f) < 0.01f);
  const float corrected_offset =
      meter::calibrationOffsetForReferenceDba(-28.0f, 70.0f, floor);
  const float raw = -28.0f + corrected_offset;
  assert(std::abs(meter::subtractNoiseFloorDba(raw, floor) - 70.0f) < 0.05f);

  analyzer.setNoiseFloorDba(80.0f);
  analyzer.reset();
  assert(analyzer.hasNoiseFloor());
  assert(analyzer.noiseFloorDba() == 80.0f);
  assert(analyzer.calibrationOffsetDb() == 110.0f);
  reading = feed(analyzer, wave);
  assert(reading.ready);
  assert(reading.raw_leq_dba > reading.leq_dba);
  analyzer.clearNoiseFloor();
  assert(!analyzer.hasNoiseFloor());
  analyzer.setNoiseFloorDba(std::numeric_limits<float>::infinity());
  assert(!analyzer.hasNoiseFloor());
}

void testDisplayLimits() {
  const std::vector<int16_t> silence(kSamplesPerSecond, 0);
  meter::SoundLevelAnalyzer analyzer;
  analyzer.setNoiseFloorDba(40.0f);
  const auto reading = feed(analyzer, silence);
  assert(reading.ready);
  assert(reading.dbfs_a == -90.0f);
  assert(reading.display_db == 30);
  assert(reading.wave_energy == 0.08f);

  analyzer.reset();
  analyzer.clearNoiseFloor();
  const std::vector<int16_t> dc(kSamplesPerSecond, 10000);
  const auto constant = feed(analyzer, dc);
  assert(constant.ready);
  assert(constant.dbfs_a == -90.0f);
  assert(constant.display_db == 30);

  analyzer.setCalibrationOffsetDb(std::numeric_limits<float>::max());
  const auto saturated = feed(analyzer, sineWave(1000.0, 9000.0));
  assert(saturated.ready);
  assert(saturated.display_db == 120);
  assert(saturated.wave_energy == 1.0f);
}

}  // namespace

int main() {
  testFrequencyResponse();
  testFrameWindows();
  testFastResponse();
  testCalibration();
  testDisplayLimits();
}
