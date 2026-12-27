// 校时状态机。失败时关掉无线电，避免连不上路由器时持续耗电。
#pragma once

#include <cstdint>

namespace clock_sync {

enum class Action { None, Connect, RequestTime, PowerOff };

class Schedule {
 public:
  void configure(bool enabled) { phase_ = enabled ? Phase::Start : Phase::Off; }
  bool active() const { return phase_ == Phase::Link || phase_ == Phase::Time; }
  bool ready() const { return phase_ == Phase::Done; }

  Action tick(uint32_t now, bool connected, bool received_time) {
    if (phase_ == Phase::Start ||
        (phase_ == Phase::Rest && now - since_ >= 300000)) {
      phase_ = Phase::Link;
      since_ = now;
      return Action::Connect;
    }
    if (!active()) return Action::None;

    if (phase_ == Phase::Time && received_time) {
      phase_ = Phase::Done;
      return Action::PowerOff;
    }
    if (now - since_ >= 30000) {
      phase_ = Phase::Rest;
      since_ = now;
      return Action::PowerOff;
    }
    if (phase_ == Phase::Link && connected) {
      phase_ = Phase::Time;
      return Action::RequestTime;
    }
    return Action::None;
  }

 private:
  enum class Phase { Off, Start, Link, Time, Rest, Done };
  Phase phase_ = Phase::Off;
  uint32_t since_ = 0;
};

}  // namespace clock_sync
