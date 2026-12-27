// 完整接收一行后解析指令，限制输入长度及数值范围。
#include "commands.h"

#include <cerrno>
#include <cmath>
#include <cstdlib>
#include <cstring>

namespace commands {
namespace {

bool isSeparator(char ch) {
  return ch == ' ' || ch == '\t';
}

const char* skipSeparators(const char* text) {
  while (isSeparator(*text)) {
    ++text;
  }
  return text;
}

bool matchesWord(const char* text, const char* word) {
  const std::size_t size = std::strlen(word);
  return std::strncmp(text, word, size) == 0 &&
         *skipSeparators(text + size) == '\0';
}

bool readNumber(const char* text, float minValue, float maxValue, float& value) {
  // 串口只接受十进制数，支持小数和科学计数法。
  const char* start = skipSeparators(text);
  const char* unsignedStart = start;
  if (*unsignedStart == '+' || *unsignedStart == '-') {
    ++unsignedStart;
  }
  if (unsignedStart[0] == '0' &&
      (unsignedStart[1] == 'x' || unsignedStart[1] == 'X')) {
    return false;
  }

  errno = 0;
  char* end = nullptr;
  const float number = std::strtof(start, &end);
  if (end == start || *skipSeparators(end) != '\0' || errno == ERANGE ||
      !std::isfinite(number) || number < minValue || number > maxValue) {
    return false;
  }

  value = number;
  return true;
}

bool readWifi(const char* text, Command& command) {
  const char* cursor = skipSeparators(text);
  const bool quoted = *cursor == '"';
  if (quoted) {
    ++cursor;
  }

  std::size_t size = 0;
  while (*cursor != '\0') {
    if ((quoted && *cursor == '"') || (!quoted && isSeparator(*cursor))) {
      break;
    }
    if (quoted && *cursor == '\\' &&
        (cursor[1] == '\\' || cursor[1] == '"')) {
      ++cursor;
    }
    if (*cursor == '\t' || size >= sizeof(command.ssid) - 1) {
      return false;
    }
    command.ssid[size++] = *cursor++;
  }

  if (quoted) {
    if (*cursor != '"') {
      return false;
    }
    ++cursor;
  }
  if (size == 0 || !isSeparator(*cursor)) {
    return false;
  }
  command.ssid[size] = '\0';

  // SSID 后的一个分隔符之外，密码中的空格原样保留。
  const char* password = cursor + 1;
  const std::size_t length = std::strlen(password);
  if (length >= sizeof(command.password) || std::strchr(password, '\t')) {
    return false;
  }
  std::memcpy(command.password, password, length + 1);
  return true;
}

bool parse(char* line, Command& command) {
  char* word = line;
  while (isSeparator(*word)) {
    ++word;
  }
  char* args = word;
  while (*args != '\0' && !isSeparator(*args)) {
    ++args;
  }
  if (*args != '\0') {
    *args++ = '\0';
  }

  if (std::strcmp(word, "CAL") == 0) {
    command.type = Type::Cal;
    return readNumber(args, 0.0f, 200.0f, command.value);
  }
  if (std::strcmp(word, "NOISECAL") == 0) {
    command.type = Type::NoiseCal;
    return readNumber(args, 0.0f, 200.0f, command.value);
  }
  if (std::strcmp(word, "OFFSET") == 0) {
    command.type = Type::Offset;
    return readNumber(args, -200.0f, 200.0f, command.value);
  }
  if (std::strcmp(word, "WIFI") == 0) {
    command.type = Type::Wifi;
    return readWifi(args, command);
  }
  if (std::strcmp(word, "MODE") == 0) {
    const char* mode = skipSeparators(args);
    if (matchesWord(mode, "AUTO")) {
      command.type = Type::ModeAuto;
    } else if (matchesWord(mode, "DAY")) {
      command.type = Type::ModeDay;
    } else if (matchesWord(mode, "NIGHT")) {
      command.type = Type::ModeNight;
    } else {
      return false;
    }
    return true;
  }

  if (*skipSeparators(args) != '\0') {
    return false;
  }
  if (std::strcmp(word, "HELP") == 0) {
    command.type = Type::Help;
  } else if (std::strcmp(word, "CLEARNOISE") == 0) {
    command.type = Type::ClearNoise;
  } else if (std::strcmp(word, "RESETCAL") == 0) {
    command.type = Type::ResetCal;
  } else if (std::strcmp(word, "WIFICLEAR") == 0) {
    command.type = Type::WifiClear;
  } else {
    return false;
  }
  return true;
}

}  // namespace

ReadResult LineReader::push(char ch, Command& command) {
  if (ch == '\r' || ch == '\n') {
    ReadResult result = ReadResult::Pending;
    command = Command{};
    if (discarding_) {
      result = ReadResult::Invalid;
    } else if (*skipSeparators(line_) != '\0') {
      result = parse(line_, command) ? ReadResult::Ready : ReadResult::Invalid;
    }
    // 缓冲区用后清空，错误指令也不会留下凭据。
    std::memset(line_, 0, sizeof(line_));
    length_ = 0;
    discarding_ = false;
    if (result != ReadResult::Ready) {
      command = Command{};
    }
    return result;
  }

  if (discarding_) {
    return ReadResult::Pending;
  }
  const auto byte = static_cast<unsigned char>(ch);
  if ((byte < 0x20 && ch != '\t') || byte == 0x7f ||
      length_ >= sizeof(line_) - 1) {
    // 跳过整条错误输入，避免其尾部被误执行为另一条指令。
    discarding_ = true;
    std::memset(line_, 0, sizeof(line_));
    length_ = 0;
    return ReadResult::Pending;
  }

  line_[length_++] = ch;
  return ReadResult::Pending;
}

}  // namespace commands
