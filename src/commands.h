// 串口指令的数据结构与逐字节接收接口。
#pragma once

#include <cstddef>

namespace commands {

enum class Type {
  Help,
  Cal,
  NoiseCal,
  ClearNoise,
  Offset,
  ResetCal,
  ModeAuto,
  ModeDay,
  ModeNight,
  Wifi,
  WifiClear,
};

struct Command {
  Type type = Type::Help;
  float value = 0.0f;
  char ssid[33] = {};
  char password[65] = {};
};

enum class ReadResult {
  Pending,
  Ready,
  Invalid,
};

class LineReader {
 public:
  // 仅 Ready 时使用 command，处理结束后清空其中的凭据。
  ReadResult push(char ch, Command& command);

 private:
  char line_[160] = {};
  std::size_t length_ = 0;
  bool discarding_ = false;
};

}  // namespace commands
