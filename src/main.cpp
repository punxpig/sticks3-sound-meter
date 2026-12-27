// 采集麦克风数据，处理按键和串口设置，分别推送数字区和声波。
#include "battery.h"
#include "commands.h"
#include "display.h"
#include "level_meter.h"
#include "network_clock.h"
#include "period.h"

#include <M5Unified.h>
#include <Preferences.h>

#include <array>
#include <cmath>

namespace {

constexpr uint32_t kSampleRate = 48000;
constexpr uint32_t kBatteryInterval = 3000;
constexpr float kDefaultOffset = 94.0f;
constexpr float kNoFloor = -1.0f;

struct Calibration {
  float offset = kDefaultOffset;
  float floor = kNoFloor;
};

Preferences settings;
clock_sync::NetworkClock clockService;
commands::LineReader serialInput;
meter::SoundLevelAnalyzer analyzer;
meter::WeightedLevel latest{};
period::Mode mode = period::Mode::Auto;
battery::Gauge gauge;
screen::State display;
screen::Display renderer;
float waveEnergy = 0.12f;
bool storageReady = false;
uint32_t lastBatteryCheck = 0;

void loadSettings() {
  storageReady = settings.begin("s3meter", false);
  if (!storageReady) {
    Serial.println("Storage unavailable, running offline with defaults");
    return;
  }
  Calibration saved;
  if (settings.getBytes("calibration", &saved, sizeof(saved)) == sizeof(saved)) {
    analyzer.setCalibrationOffsetDb(saved.offset);
    analyzer.setNoiseFloorDba(saved.floor);
  }
  const auto value = settings.getUChar("mode", 0);
  if (value <= static_cast<uint8_t>(period::Mode::Night)) {
    mode = static_cast<period::Mode>(value);
  }
  clockService.begin(settings);
}

void saveCalibration(Calibration next) {
  if (!storageReady || !std::isfinite(next.offset) ||
      settings.putBytes("calibration", &next, sizeof(next)) != sizeof(next)) {
    Serial.println("ERR calibration not saved");
    return;
  }
  analyzer.setCalibrationOffsetDb(next.offset);
  analyzer.setNoiseFloorDba(next.floor);
  latest.ready = false;
  Serial.printf("OK offset=%.2f floor=%.2f\n", next.offset, next.floor);
}

void setMode(period::Mode next) {
  mode = next;
  const bool saved = storageReady && settings.putUChar("mode", static_cast<uint8_t>(mode));
  Serial.printf("Mode %s%s\n", period::name(mode), saved ? "" : " (not saved)");
}

void printHelp() {
  Serial.println("StickS3 Sound Meter");
  Serial.println("CAL dBA | NOISECAL dBA | CLEARNOISE | OFFSET dB | RESETCAL");
  Serial.println("MODE AUTO | MODE DAY | MODE NIGHT | Button A cycles modes");
  Serial.println("WIFI <ssid> <password> | WIFICLEAR | HELP");
  Serial.printf("mode=%s network=%s offset=%.2f floor=%.2f mic=%s\n",
                period::name(mode), clockService.configured() ? "set" : "off",
                analyzer.calibrationOffsetDb(), analyzer.noiseFloorDba(),
                display.mic_error ? "off" : "0dB");
}

void handle(const commands::Command& cmd) {
  using commands::Type;
  const float offset = analyzer.calibrationOffsetDb();
  const float floor = analyzer.noiseFloorDba();
  if ((cmd.type == Type::Cal || cmd.type == Type::NoiseCal) && !latest.ready) {
    Serial.println("ERR wait for a new reading");
    return;
  }
  switch (cmd.type) {
    case Type::Cal:
      saveCalibration({meter::calibrationOffsetForReferenceDba(
                           latest.dbfs_a, cmd.value, floor), floor});
      break;
    case Type::NoiseCal: {
      float estimate;
      if (!meter::estimateNoiseFloorDba(latest.raw_leq_dba, cmd.value, estimate)) {
        Serial.println("ERR raw level must exceed the quiet reference");
        return;
      }
      saveCalibration({offset, estimate});
      break;
    }
    case Type::ClearNoise:
      saveCalibration({offset, kNoFloor});
      break;
    case Type::Offset:
      saveCalibration({cmd.value, floor});
      break;
    case Type::ResetCal:
      saveCalibration({});
      break;
    case Type::ModeAuto:
      setMode(period::Mode::Auto);
      break;
    case Type::ModeDay:
      setMode(period::Mode::Day);
      break;
    case Type::ModeNight:
      setMode(period::Mode::Night);
      break;
    case Type::Wifi:
      Serial.println(clockService.setNetwork(cmd.ssid, cmd.password)
                         ? "OK network saved" : "ERR network not saved");
      break;
    case Type::WifiClear:
      Serial.println(clockService.forgetNetwork()
                         ? "OK network removed" : "ERR cannot remove network");
      break;
    case Type::Help:
      printHelp();
      break;
  }
}

void readSerial() {
  commands::Command command;
  while (Serial.available() > 0) {
    const auto result = serialInput.push(static_cast<char>(Serial.read()), command);
    if (result == commands::ReadResult::Ready) {
      handle(command);
      command = {};
    } else if (result == commands::ReadResult::Invalid) {
      Serial.println("ERR invalid command, type HELP");
    }
  }
}

bool startMicrophone() {
  M5.Speaker.end();
  M5.Mic.setSampleRate(kSampleRate);
  // M5Unified 0.2.17 的第一次 record 可能重新初始化芯片。先让驱动
  // 确认采样率，再设置增益，避免其默认值覆盖我们的配置。
  if (!M5.Mic.begin() ||
      !M5.Mic.record(static_cast<int16_t*>(nullptr), 0, kSampleRate)) {
    return false;
  }
  // ES8311 的 ADC_VOLUME 寄存器写入 0xBF 对应 0 dB。
  m5gfx::i2c::i2c_temporary_switcher_t bus(1, GPIO_NUM_47, GPIO_NUM_48);
  const bool ok = M5.In_I2C.writeRegister8(0x18, 0x17, 0xbf, 400000) &&
                  M5.In_I2C.readRegister8(0x18, 0x17, 400000) == 0xbf;
  bus.restore();
  if (!ok) M5.Mic.end();
  return ok;
}

void capture() {
  // M5Unified 可同时占用两个缓冲区。第三次入队后，最早的一帧才可读。
  static std::array<std::array<int16_t, 1024>, 3> buffers{};
  static std::size_t next = 0;
  static unsigned warmup = 2;
  auto& input = buffers[next];
  if (!M5.Mic.record(input.data(), input.size(), kSampleRate)) {
    latest = {};
    display.db = 0;
    display.mic_error = true;
    Serial.println("ERR cannot record");
    return;
  }
  next = (next + 1) % buffers.size();
  if (warmup) {
    --warmup;
    return;
  }
  const auto& complete = buffers[next];
  const auto reading = analyzer.process(complete.data(), complete.size());
  waveEnergy = reading.wave_energy;
  if (!reading.ready) return;

  latest = reading;
  display.db = latest.display_db;
  Serial.printf("SPL leq_dba=%.1f raw=%.1f dbfsA=%.2f display=%d fast=%.1f mode=%s\n",
                latest.leq_dba, latest.raw_leq_dba, latest.dbfs_a,
                latest.display_db, latest.fast_dba, period::name(mode));
}

void updateBattery(uint32_t now) {
  lastBatteryCheck = now;
  const bool powered = M5.Power.getVBUSVoltage() >= 4500 ||
                       M5.Power.isCharging() == m5::Power_Class::is_charging;
  display.battery = gauge.update(M5.Power.getBatteryLevel(), powered);
}

void refresh(uint32_t now) {
  display.period = period::resolve(mode, clockService.hour());
  const auto changed = renderer.update(display, waveEnergy, now);
  if (changed.brightness) M5.Display.setBrightness(screen::brightness(display.period));
  if (changed.panel) {
    M5.Display.pushImage(0, 0, screen::kWidth, screen::kWaveTop, renderer.panel.data());
  }
  if (changed.band) {
    M5.Display.pushImage(0, screen::kWaveTop, screen::kWidth, screen::kWaveHeight,
                         renderer.band.data());
  }
}

}  // namespace

void setup() {
  setCpuFrequencyMhz(80);
  Serial.begin(115200);
  M5.begin(M5.config());
  if (M5.Display.width() > M5.Display.height()) {
    M5.Display.setRotation(M5.Display.getRotation() ^ 1);
  }
  if (M5.getBoard() != m5::board_t::board_M5StickS3 ||
      M5.Display.width() != screen::kWidth || M5.Display.height() != screen::kHeight) {
    for (;;) {
      Serial.println("ERR expected M5Stack StickS3 with 135x240 display");
      delay(3000);
    }
  }
  M5.Display.setSwapBytes(true);
  M5.Power.setExtOutput(false);
  M5.Power.setBatteryCharge(true);
  display.mic_error = !startMicrophone();
  loadSettings();
  updateBattery(millis());
  refresh(millis());
  printHelp();
}

void loop() {
  M5.update();
  if (M5.BtnA.wasClicked()) setMode(period::next(mode));
  readSerial();
  const uint32_t now = millis();
  clockService.service(now);
  if (now - lastBatteryCheck >= kBatteryInterval) updateBattery(now);
  if (!display.mic_error) capture();
  refresh(millis());
  if (display.mic_error) delay(50);
}
