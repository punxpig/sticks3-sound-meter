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

void testLowFrequencyAndDc() {
  struct Reference {
    double frequency;
    double weight;
  };
  // A 计权标称曲线中的低频与中高频检查点。
  const Reference points[] = {{20.0, -50.4}, {31.5, -39.5},
                             {63.0, -26.2}, {100.0, -19.1},
                             {250.0, -8.6}, {1000.0, 0.0},
                             {4000.0, 1.0}, {8000.0, -1.1}};
  constexpr double amplitude = 9000.0;
  const double expected_dbfs =
      20.0 * std::log10(amplitude / std::sqrt(2.0) / 32768.0);
  for (const auto& point : points) {
    auto samples = sineWave(point.frequency, amplitude, 47 * 1024 * 3);
    meter::SoundLevelAnalyzer zero_dc;
    const auto unbiased = feed(zero_dc, samples);
    for (auto& sample : samples) {
      sample += 10000;
    }
    meter::SoundLevelAnalyzer with_dc;
    const auto biased = feed(with_dc, samples);
    assert(unbiased.ready && biased.ready);
    assert(std::abs(unbiased.dbfs_a - biased.dbfs_a) < 0.02);
    const float gain = biased.dbfs_a - expected_dbfs;
    const float tolerance = point.frequency >= 4000.0 ? 0.8f : 0.25f;
    assert(std::abs(gain - point.weight) < tolerance);
  }

  // 第一帧与复位后的第一个读数均不可被恒定直流抬高。
  meter::SoundLevelAnalyzer analyzer;
  for (const int16_t bias : {int16_t{10000}, int16_t{-31000}, int16_t{32767}}) {
    const std::vector<int16_t> dc(47 * 1024, bias);
    analyzer.reset();
    const auto first = analyzer.process(dc.data(), 1);
    assert(!first.ready && first.fast_dba == 0.0f);
    const auto rest = analyzer.process(dc.data() + 1, dc.size() - 1);
    assert(rest.ready && rest.dbfs_a == meter::kSilenceDbfs);
    assert(rest.fast_dba == 0.0f && rest.display_db == 1);
  }

  // 相同连续采样流分块大小不同，整窗累计能量仍一致。
  auto samples = sineWave(31.5, 9000.0);
  for (auto& sample : samples) {
    sample += 10000;
  }
  meter::SoundLevelAnalyzer regular;
  meter::SoundLevelAnalyzer odd;
  const auto whole_window = regular.process(samples.data(), samples.size());
  const auto irregular_window = feed(odd, samples, 137);
  assert(whole_window.ready && irregular_window.ready);
  assert(std::abs(whole_window.dbfs_a - irregular_window.dbfs_a) < 0.02);
}

void testQuietWave() {
  int previous_display = 0;
  float previous_energy = 0.08f;
  float previous_fast = 0.0f;
  for (const float target : {15.0f, 28.0f, 31.0f, 35.0f}) {
    const double amplitude =
        std::pow(10.0, (target - 94.0) / 20.0) * std::sqrt(2.0) * 32768.0;
    const auto samples = sineWave(1000.0, amplitude, 47 * 1024 * 2);
    meter::SoundLevelAnalyzer analyzer;
    const auto level = feed(analyzer, samples);
    assert(level.ready);
    assert(std::abs(level.leq_dba - target) < 1.0f);
    assert(level.display_db > previous_display);
    assert(level.fast_dba > previous_fast);
    assert(level.wave_energy > previous_energy + 0.02f);
    previous_display = level.display_db;
    previous_fast = level.fast_dba;
    previous_energy = level.wave_energy;
  }
  assert(meter::waveEnergyForDba(0.0f) == 0.08f);
  assert(meter::waveEnergyForDba(std::numeric_limits<float>::quiet_NaN()) == 0.08f);
  assert(meter::waveEnergyForDba(92.0f) == 1.0f);
  for (int db = 11; db <= 92; ++db) {
    assert(meter::waveEnergyForDba(db) > meter::waveEnergyForDba(db - 1));
  }
}

void testClippedWindow() {
  constexpr std::size_t frame = 1024;
  constexpr std::size_t window = 47 * frame;
  const std::vector<int16_t> clean(window, 0);
  std::vector<int16_t> mixed(2 * window + frame, 0);
  meter::SoundLevelAnalyzer analyzer;
  for (const int value : {INT16_MIN + 16, INT16_MAX - 16, INT16_MIN + 17, INT16_MAX - 17}) {
    mixed[frame] = static_cast<int16_t>(value);
    analyzer.reset();
    const auto report = analyzer.process(mixed.data(), window);
    assert(report.ready);
    assert(report.clipped == (value == INT16_MIN + 16 || value == INT16_MAX - 16));
  }
  analyzer.reset();
  mixed[frame] = INT16_MIN;
  auto level = analyzer.process(mixed.data(), window);
  assert(level.ready && level.clipped);
  level = analyzer.process(clean.data(), window);
  assert(level.ready && !level.clipped);

  analyzer.reset();
  level = analyzer.process(mixed.data(), 2 * window);
  assert(level.ready && !level.clipped);

  // 多窗调用结尾的未完成窗不能覆盖最后一个已完成窗的状态。
  mixed[2 * window] = INT16_MAX;
  analyzer.reset();
  level = analyzer.process(mixed.data(), 2 * window + frame);
  assert(level.ready && !level.clipped);
  assert(analyzer.process(clean.data(), window - frame).clipped);
  mixed[2 * window] = 0;

  mixed[window + 99] = INT16_MAX;
  analyzer.reset();
  level = analyzer.process(mixed.data(), 2 * window + frame);
  assert(level.ready && level.clipped);
  assert(!analyzer.process(nullptr, 0).clipped);

  analyzer.reset();
  level = analyzer.process(mixed.data() + frame, 1);
  assert(!level.ready && !level.clipped);
  assert(analyzer.process(clean.data(), window - 1).clipped);
  analyzer.reset();
  assert(!analyzer.process(clean.data(), window).clipped);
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
  assert(idle.fast_dba == 0.0f && idle.wave_energy == 0.08f);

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
  assert(std::abs(release.fast_dba) < 0.001f);
  assert(release.wave_energy == 0.08f);
  analyzer.reset();
  assert(analyzer.process(nullptr, 0).fast_dba == 0.0f);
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
  assert(reading.dbfs_a == meter::kSilenceDbfs);
  assert(reading.display_db == 1);
  assert(reading.wave_energy == 0.08f);

  analyzer.reset();
  analyzer.clearNoiseFloor();
  const std::vector<int16_t> dc(kSamplesPerSecond, 10000);
  const auto constant = feed(analyzer, dc);
  assert(constant.ready);
  assert(constant.dbfs_a == meter::kSilenceDbfs);
  assert(constant.display_db == 1);

  analyzer.setCalibrationOffsetDb(std::numeric_limits<float>::max());
  analyzer.reset();
  const auto digital_silence = feed(analyzer, silence);
  assert(digital_silence.ready);
  assert(digital_silence.raw_leq_dba == 0.0f);
  assert(digital_silence.display_db == 1);
  assert(digital_silence.fast_dba == 0.0f);
  const auto saturated = feed(analyzer, sineWave(1000.0, 9000.0));
  assert(saturated.ready);
  assert(saturated.display_db == 120);
  assert(saturated.wave_energy == 1.0f);
}

}  // namespace

int main() {
  testFrequencyResponse();
  testLowFrequencyAndDc();
  testQuietWave();
  testClippedWindow();
  testFrameWindows();
  testFastResponse();
  testCalibration();
  testDisplayLimits();
}
