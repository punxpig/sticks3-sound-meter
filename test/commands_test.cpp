// 宿主机测试串口指令的语法、长度限制及错误后恢复。
#include "commands.h"

#include <cassert>
#include <cstring>
#include <string>

namespace {

using commands::Command;
using commands::LineReader;
using commands::ReadResult;
using commands::Type;

ReadResult send(LineReader& reader, Command& command, const std::string& line) {
  for (char ch : line) {
    assert(reader.push(ch, command) == ReadResult::Pending);
  }
  return reader.push('\n', command);
}

void expectReady(LineReader& reader, Command& command, const std::string& line,
                 Type type) {
  assert(send(reader, command, line) == ReadResult::Ready);
  assert(command.type == type);
}

void expectInvalid(LineReader& reader, Command& command, const std::string& line) {
  assert(send(reader, command, line) == ReadResult::Invalid);
  assert(command.value == 0.0f);
  for (char ch : command.ssid) {
    assert(ch == '\0');
  }
  for (char ch : command.password) {
    assert(ch == '\0');
  }
}

}  // namespace

int main() {
  LineReader reader;
  Command command;

  expectReady(reader, command, "HELP", Type::Help);
  expectReady(reader, command, " CLEARNOISE ", Type::ClearNoise);
  expectReady(reader, command, "RESETCAL", Type::ResetCal);
  expectReady(reader, command, "MODE AUTO", Type::ModeAuto);
  expectReady(reader, command, "MODE  DAY", Type::ModeDay);
  expectReady(reader, command, "MODE\tNIGHT ", Type::ModeNight);
  expectReady(reader, command, "WIFICLEAR", Type::WifiClear);

  expectReady(reader, command, "CAL 62.5", Type::Cal);
  assert(command.value == 62.5f);
  expectReady(reader, command, "NOISECAL 45", Type::NoiseCal);
  assert(command.value == 45.0f);
  expectReady(reader, command, "OFFSET -12.5", Type::Offset);
  assert(command.value == -12.5f);
  expectReady(reader, command, "OFFSET +9.4e1", Type::Offset);
  assert(command.value == 94.0f);
  expectReady(reader, command, "CAL 0 ", Type::Cal);
  expectReady(reader, command, "CAL 200", Type::Cal);
  expectReady(reader, command, "OFFSET -200", Type::Offset);

  for (const char* line : {"CAL", "CAL -1", "CAL 200.1", "NOISECAL 201",
                           "OFFSET 201", "OFFSET -201", "CAL 70dBA",
                           "CAL 1 2", "CAL 0x1p5", "CAL nan", "CAL inf",
                           "OFFSET 1e999", "OFFSET 1e-999", "CAL 1.5.2",
                           "MODE DAYLIGHT", "MODE DAY NIGHT", "HELP extra",
                           "RESETCAL 0", "unknown"}) {
    expectInvalid(reader, command, line);
  }

  expectReady(reader, command, "WIFI example example-pass", Type::Wifi);
  assert(std::strcmp(command.ssid, "example") == 0);
  assert(std::strcmp(command.password, "example-pass") == 0);
  expectReady(reader, command, "WIFI \"Example network\" example pass ", Type::Wifi);
  assert(std::strcmp(command.ssid, "Example network") == 0);
  assert(std::strcmp(command.password, "example pass ") == 0);
  expectReady(reader, command, "WIFI example  with spaces ", Type::Wifi);
  assert(std::strcmp(command.password, " with spaces ") == 0);
  expectReady(reader, command, "WIFI \"example\\\"network\\\\\" pass", Type::Wifi);
  assert(std::strcmp(command.ssid, "example\"network\\") == 0);
  expectReady(reader, command, "WIFI example ", Type::Wifi);
  assert(command.password[0] == '\0');

  const std::string ssid(32, 'S');
  const std::string password(64, 'P');
  expectReady(reader, command, "WIFI " + ssid + " " + password, Type::Wifi);
  assert(command.ssid == ssid);
  assert(command.password == password);
  std::string escaped;
  for (int i = 0; i < 32; ++i) {
    escaped += "\\\\";
  }
  expectReady(reader, command, "WIFI \"" + escaped + "\" " + password, Type::Wifi);
  assert(command.ssid == std::string(32, '\\'));
  assert(command.password == password);

  expectInvalid(reader, command, "WIFI " + ssid + "S " + password);
  expectInvalid(reader, command, "WIFI " + ssid + " " + password + "P");
  expectInvalid(reader, command, "WIFI \"\" pass");
  expectInvalid(reader, command, "WIFI \"unclosed pass");
  expectInvalid(reader, command, "WIFI \"example\"pass");
  expectInvalid(reader, command, "WIFI example");
  expectInvalid(reader, command, "WIFI example bad\tpass");
  expectInvalid(reader, command, "WIFI \"example\tnetwork\" pass");

  // 超长行或非法控制字符之后的文字必须随整行丢弃。
  expectInvalid(reader, command, std::string(159, 'X') + "RESETCAL");
  expectInvalid(reader, command, std::string("HELP\0RESETCAL", 13));
  expectInvalid(reader, command, std::string("HELP\x7f") + "RESETCAL");
  expectReady(reader, command, "HELP", Type::Help);

  assert(reader.push(' ', command) == ReadResult::Pending);
  assert(reader.push('\n', command) == ReadResult::Pending);
  for (char ch : std::string("MODE AUTO")) {
    assert(reader.push(ch, command) == ReadResult::Pending);
  }
  assert(reader.push('\r', command) == ReadResult::Ready);
  assert(command.type == Type::ModeAuto);
  assert(reader.push('\n', command) == ReadResult::Pending);
  expectReady(reader, command, "RESETCAL", Type::ResetCal);
}
