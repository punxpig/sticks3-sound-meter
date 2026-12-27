// 驱动最多持有两帧，第三块内存留给已经完成的采样。
#pragma once

#include <array>
#include <cstdint>

namespace audio {

using Samples = std::array<int16_t, 1024>;
enum class Event { Idle, Started, Frame, Failed, Stalled };

class Capture {
 public:
  // 每次最多尝试一次启动或入队，等待期间主循环仍可响应按键与串口。
  template <typename Input>
  Event poll(Input& input, uint32_t now) {
    if (draining_) {
      // end() 会等待驱动线程退出。等缓冲区释放后再停驱动，避免卡住主循环。
      if (input.pending()) {
        if (!reported_ && now - changed_ >= 5000) {
          reported_ = true;
          return Event::Stalled;
        }
        return Event::Idle;
      }
      input.stop();
      draining_ = false;
    }
    if (!running_) {
      if (now - changed_ < wait_) return Event::Idle;
      if (!input.start()) return fail(input, now);
      running_ = true;
      next_ = 0;
      // 两次入队后才有完整帧。再略过刚上电的三个过渡帧。
      warmup_ = 5;
      changed_ = now;
      return Event::Started;
    }

    if (input.pending() >= 2) {
      if (now - changed_ >= 500) return fail(input, now);
      return Event::Idle;
    }
    if (!input.submit(buffers_[next_])) return fail(input, now);
    changed_ = now;
    next_ = (next_ + 1) % buffers_.size();
    if (warmup_) {
      --warmup_;
      return Event::Idle;
    }
    return Event::Frame;
  }

  const Samples& completed() const { return buffers_[next_]; }
  void readingReady() { wait_ = 0; }
  uint32_t retryDelay() const { return wait_; }

 private:
  template <typename Input>
  Event fail(Input& input, uint32_t now) {
    draining_ = input.pending() != 0;
    reported_ = false;
    if (!draining_) input.stop();
    running_ = false;
    changed_ = now;
    // 完成一次读数才重置退避，避免设备间歇性失效时反复快速初始化。
    wait_ = !wait_ ? 500 : wait_ >= 16000 ? 30000 : wait_ * 2;
    return Event::Failed;
  }

  std::array<Samples, 3> buffers_{};
  unsigned next_ = 0;
  unsigned warmup_ = 0;
  uint32_t changed_ = 0;
  uint32_t wait_ = 0;
  bool running_ = false;
  bool draining_ = false;
  bool reported_ = false;
};

}  // namespace audio
