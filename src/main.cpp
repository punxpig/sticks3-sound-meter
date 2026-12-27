// 采集麦克风数据，处理按键和串口设置，分别推送数字区和声波。
#include "audio_capture.h"
#include "battery.h"
#include "calibration.h"
#include "commands.h"
#include "display.h"
#include "level_meter.h"
#include "network_clock.h"
#include "period.h"

#include <M5Unified.h>
#include <Preferences.h>
#include <esp_attr.h>
#include <esp_system.h>

namespace {

constexpr uint32_t kSampleRate = 48000;
constexpr uint32_t kBatteryInterval = 3000;
// 仅对长时间不释放缓冲区的驱动重启一次，避免硬件故障时反复重启。
constexpr uint32_t kStallReset = 0x534c4d31;
RTC_NOINIT_ATTR volatile uint32_t restartGuard;
uint8_t healthyWindows = 0;
using meter::Calibration;
using meter::kNoFloor;

audio::Capture capture;
uint32_t sequence = 0;
uint32_t animationFrames = 0;
Preferences settings;
clock_sync::NetworkClock clockService;
commands::LineReader serialInput;
meter::SoundLevelAnalyzer analyzer;
meter::WeightedLevel latest{};
period::Mode mode = period::Mode::Auto;
battery::Gauge gauge;
screen::State display;
screen::Display renderer;
float waveEnergy = 0.08f;
bool storageReady = false;
uint32_t lastBatteryCheck = 0;

void loadSettings() {
  storageReady = settings.begin("s3meter", false);
  if (!storageReady) {
    Serial.println("Storage unavailable, running offline with defaults");
    return;
  }
  Calibration saved;
  if (settings.getBytes("calibration", &saved, sizeof(saved)) == sizeof(saved) &&
      meter::validCalibration(saved)) {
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
  if (!storageReady || !meter::validCalibration(next) ||
      settings.putBytes("calibration", &next, sizeof(next)) != sizeof(next)) {
    Serial.println("ERR calibration not saved");
    return;
  }
  analyzer.setCalibrationOffsetDb(next.offset);
  analyzer.setNoiseFloorDba(next.floor);
  analyzer.reset();
  latest = {};
  waveEnergy = 0.08f;
  display.db = 0;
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
  if (cmd.type == Type::Cal || cmd.type == Type::NoiseCal) {
    if (!latest.ready) {
      Serial.println("ERR wait for a new reading");
      return;
    }
    if (latest.clipped || latest.dbfs_a <= meter::kSilenceDbfs) {
      Serial.println("ERR clipped or silent input");
      return;
    }
  }
  Calibration next;
  switch (cmd.type) {
    case Type::Cal:
      if (!meter::calibrate({offset, floor}, latest, cmd.value, next)) {
        Serial.println("ERR check reference and noise floor");
        return;
      }
      saveCalibration(next);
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
      if (!meter::changeOffset({offset, floor}, cmd.value, next)) {
        Serial.println("ERR incompatible noise floor, use CLEARNOISE first");
        return;
      }
      saveCalibration(next);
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
  for (int i = 0; i < 64 && Serial.available() > 0; ++i) {
    const auto result = serialInput.push(static_cast<char>(Serial.read()), command);
    if (result == commands::ReadResult::Ready) {
      handle(command);
      command = {};
    } else if (result == commands::ReadResult::Invalid) {
      Serial.println("ERR invalid command, type HELP");
    }
  }
}

struct StickInput {
  bool start() {
    M5.Mic.setSampleRate(kSampleRate);
    // 驱动首次 record 可能重新初始化芯片。先确认采样率，再校验增益。
    if (!M5.Mic.begin() ||
        !M5.Mic.record(static_cast<int16_t*>(nullptr), 0, kSampleRate)) {
      return false;
    }
    // ES8311 的 ADC_VOLUME 寄存器写入 0xBF 对应 0 dB。
    m5gfx::i2c::i2c_temporary_switcher_t bus(1, GPIO_NUM_47, GPIO_NUM_48);
    const bool ok = M5.In_I2C.writeRegister8(0x18, 0x17, 0xbf, 400000) &&
                    M5.In_I2C.readRegister8(0x18, 0x17, 400000) == 0xbf;
    bus.restore();
    return ok;
  }

  void stop() { M5.Mic.end(); }
  size_t pending() const { return M5.Mic.isRecording(); }
  bool submit(audio::Samples& samples) {
    return M5.Mic.record(samples.data(), samples.size(), kSampleRate);
  }
};

void sampleAudio(uint32_t now) {
  static StickInput input;
  switch (capture.poll(input, now)) {
    case audio::Event::Idle:
      return;
    case audio::Event::Started:
      if (display.mic_error) Serial.println("Microphone restarted");
      display.mic_error = false;
      return;
    case audio::Event::Stalled:
      if (restartGuard != kStallReset) {
        restartGuard = kStallReset;
        Serial.println("ERR microphone stalled, restarting");
        ESP.restart();
      }
      return;
    case audio::Event::Failed:
      healthyWindows = 0;
      analyzer.reset();
      latest = {};
      display.db = 0;
      display.mic_error = true;
      waveEnergy = 0.08f;
      Serial.printf("ERR microphone, retry_ms=%lu\n",
                    static_cast<unsigned long>(capture.retryDelay()));
      return;
    case audio::Event::Frame:
      break;
  }

  const auto& samples = capture.completed();
  const auto level = analyzer.process(samples.data(), samples.size());
  waveEnergy = level.wave_energy;
  if (!level.ready) return;

  capture.readingReady();
  if (restartGuard == kStallReset && ++healthyWindows >= 30) {
    restartGuard = 0;
  }
  latest = level;
  display.db = latest.display_db;
  // 设备侧时间与序号用于区分采集延迟和 USB 分批送达。
  Serial.printf("SPL leq_dba=%.1f raw=%.1f dbfsA=%.2f display=%d fast=%.1f mode=%s "
                "seq=%lu ms=%lu frames=%lu clip=%d\n",
                latest.leq_dba, latest.raw_leq_dba, latest.dbfs_a,
                latest.display_db, latest.fast_dba, period::name(mode),
                static_cast<unsigned long>(++sequence), static_cast<unsigned long>(now),
                static_cast<unsigned long>(animationFrames), latest.clipped ? 1 : 0);
  if (Serial) Serial.flush();
}

void updateBattery(uint32_t now) {
  lastBatteryCheck = now;
  const bool powered = M5.Power.getVBUSVoltage() >= 4500 ||
                       M5.Power.isCharging() == m5::Power_Class::is_charging;
  display.battery = gauge.update(M5.Power.getBatteryLevel(), powered);
}

void refresh(uint32_t now) {
  static int hour = -1;
  static uint32_t lastCheck = 0;
  if (now - lastCheck >= 1000) {
    hour = clockService.hour();
    lastCheck = now;
  }
  display.period = period::resolve(mode, hour);
  const auto changed = renderer.update(display, waveEnergy, now);
  if (changed.brightness) M5.Display.setBrightness(screen::brightness(display.period));
  if (changed.panel) {
    M5.Display.pushImage(0, 0, screen::kWidth, screen::kWaveTop, renderer.panel.data());
  }
  if (changed.band) {
    M5.Display.pushImage(0, screen::kWaveTop, screen::kWidth, screen::kWaveHeight,
                         renderer.band.data());
    if (!display.mic_error) ++animationFrames;
  }
}

}  // namespace

void setup() {
  if (esp_reset_reason() != ESP_RST_SW) restartGuard = 0;
  setCpuFrequencyMhz(80);
  Serial.begin(115200);
  Serial.setTxTimeoutMs(8);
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
  M5.Speaker.end();
  loadSettings();
  sampleAudio(millis());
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
  sampleAudio(millis());
  refresh(millis());
  delay(display.mic_error ? 25 : 3);
}
