// 无配置时离线，成功时关闭 Wi-Fi，超时退避并处理 millis 回绕。
#include "sync_policy.h"

#include <cassert>

int main() {
  using namespace clock_sync;
  Schedule schedule;
  assert(schedule.tick(0, false, false) == Action::None);
  schedule.configure(true);
  assert(schedule.tick(0, false, false) == Action::Connect);
  assert(schedule.tick(10, false, false) == Action::None);
  assert(schedule.tick(50, true, false) == Action::RequestTime);
  assert(schedule.tick(60, true, false) == Action::None);
  assert(schedule.tick(90, true, true) == Action::PowerOff);
  assert(schedule.ready() && !schedule.active());
  assert(schedule.tick(900000, false, false) == Action::None);

  schedule.configure(true);
  assert(schedule.tick(UINT32_MAX - 99, false, false) == Action::Connect);
  assert(schedule.tick(29899, false, false) == Action::None);
  assert(schedule.tick(29900, false, false) == Action::PowerOff);
  assert(!schedule.ready());
  assert(schedule.tick(329899, false, true) == Action::None);
  assert(schedule.tick(329900, false, false) == Action::Connect);
  assert(schedule.tick(330000, true, false) == Action::RequestTime);
  assert(schedule.tick(359900, true, false) == Action::PowerOff);
  assert(!schedule.active() && !schedule.ready());
  schedule.configure(false);
  assert(schedule.tick(900000, true, true) == Action::None);
}
