// 可选的开机校时。网络配置仅保存在设备本地。
#pragma once

#include "sync_policy.h"

#include <Preferences.h>

namespace clock_sync {

class NetworkClock {
 public:
  void begin(Preferences& settings);
  bool setNetwork(const char* ssid, const char* password);
  bool forgetNetwork();
  void service(uint32_t now);
  int hour() const;
  bool configured() const { return network_.ssid[0] != '\0'; }

 private:
  struct Network {
    char ssid[33];
    char password[65];
  };

  void stopRadio();

  Preferences* settings_ = nullptr;
  Network network_{};
  Schedule schedule_;
};

}  // namespace clock_sync
