// 驱动 Wi-Fi 和 SNTP，不向串口输出网络名、地址或密码。
#include "network_clock.h"

#include <WiFi.h>
#include <esp_sntp.h>

#include <atomic>
#include <cstring>
#include <ctime>

namespace clock_sync {
namespace {

constexpr long kUtcOffsetSeconds = 8 * 3600;
constexpr char kNetworkKey[] = "wifi";
std::atomic<bool> receivedTime{false};

void onTimeSync(timeval*) { receivedTime = true; }

}  // namespace

void NetworkClock::begin(Preferences& settings) {
  settings_ = &settings;
  // 只由本应用管理一份配置，不让 Wi-Fi 驱动另存副本。
  WiFi.persistent(false);
  WiFi.setAutoReconnect(false);
  if (settings.getBytes(kNetworkKey, &network_, sizeof(network_)) != sizeof(network_) ||
      network_.ssid[32] != '\0' || network_.password[64] != '\0') {
    network_ = {};
  }
  schedule_.configure(configured());
}

bool NetworkClock::setNetwork(const char* ssid, const char* password) {
  Network next{};
  if (!settings_ || !*ssid || std::strlen(ssid) >= sizeof(next.ssid) ||
      std::strlen(password) >= sizeof(next.password)) {
    return false;
  }
  std::strcpy(next.ssid, ssid);
  std::strcpy(next.password, password);
  if (settings_->putBytes(kNetworkKey, &next, sizeof(next)) != sizeof(next)) {
    return false;
  }
  stopRadio();
  network_ = next;
  schedule_.configure(true);
  return true;
}

bool NetworkClock::forgetNetwork() {
  stopRadio();
  network_ = {};
  schedule_.configure(false);
  return settings_ && (!settings_->isKey(kNetworkKey) || settings_->remove(kNetworkKey));
}

void NetworkClock::stopRadio() {
  if (WiFi.getMode() != WIFI_OFF) {
    if (esp_sntp_enabled()) esp_sntp_stop();
    WiFi.disconnect(true, true);
    WiFi.mode(WIFI_OFF);
  }
  receivedTime = false;
}

void NetworkClock::service(uint32_t now) {
  const bool connected = schedule_.active() && WiFi.status() == WL_CONNECTED;
  switch (schedule_.tick(now, connected, receivedTime.load())) {
    case Action::Connect:
      WiFi.mode(WIFI_STA);
      WiFi.begin(network_.ssid, network_.password);
      break;
    case Action::RequestTime:
      receivedTime = false;
      sntp_set_time_sync_notification_cb(onTimeSync);
      configTime(kUtcOffsetSeconds, 0, "pool.ntp.org", "ntp.aliyun.com", "time.nist.gov");
      break;
    case Action::PowerOff:
      stopRadio();
      Serial.println(schedule_.ready() ? "Time synced, Wi-Fi off"
                                       : "Sync timed out, retry in 5 minutes");
      break;
    case Action::None:
      break;
  }
}

int NetworkClock::hour() const {
  if (!schedule_.ready()) return -1;
  const std::time_t now = std::time(nullptr);
  std::tm local{};
  return localtime_r(&now, &local) ? local.tm_hour : -1;
}

}  // namespace clock_sync
