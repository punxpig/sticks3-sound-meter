// 电池电压偶尔会突跳，显示最近五个有效百分比的中位数。
#pragma once

#include <algorithm>
#include <array>
#include <cstddef>

namespace battery {

struct Status {
  int level = -1;
  bool powered = false;

  bool low() const { return level >= 0 && level <= 20; }
};

class Gauge {
 public:
  Status update(int percent, bool powered) {
    if (percent >= 0) {
      values_[next_] = std::min(percent, 100);
      next_ = (next_ + 1) % values_.size();
      count_ = std::min(count_ + 1, values_.size());
    }
    if (count_ == 0) return {};
    auto sorted = values_;
    std::sort(sorted.begin(), sorted.begin() + count_);
    return {sorted[count_ / 2], powered};
  }

 private:
  std::array<int, 5> values_{};
  std::size_t count_ = 0;
  std::size_t next_ = 0;
};

}  // namespace battery
