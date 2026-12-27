// 模拟驱动的两个异步队列槽，覆盖预热、断流、失败退避与恢复。
#include "audio_capture.h"

#include <cassert>
#include <deque>

namespace {

struct Input {
  bool starts = true;
  bool accepts = true;
  int attempts = 0;
  int stops = 0;
  std::deque<audio::Samples*> pending_frames;

  bool start() { ++attempts; return starts; }
  void stop() { assert(pending_frames.empty()); ++stops; }
  unsigned pending() const { return pending_frames.size(); }
  bool submit(audio::Samples& frame) {
    if (!accepts) return false;
    assert(pending() < 2);
    for (auto* held : pending_frames) assert(held != &frame);
    frame.fill(-1);
    pending_frames.push_back(&frame);
    return true;
  }
  void complete(int16_t value) {
    pending_frames.front()->fill(value);
    pending_frames.pop_front();
  }
};

}  // namespace

int main() {
  using audio::Event;
  audio::Capture mic;
  Input input;
  uint32_t t = UINT32_MAX - 250;
  input.starts = false;
  assert(mic.poll(input, t) == Event::Failed);
  assert(mic.poll(input, t + 499) == Event::Idle && input.attempts == 1);
  t += 500;
  assert(mic.poll(input, t) == Event::Failed);
  assert(mic.retryDelay() == 1000);
  input.starts = true;
  t += 1000;
  assert(mic.poll(input, t) == Event::Started);
  assert(mic.poll(input, t) == Event::Idle);
  assert(mic.poll(input, t) == Event::Idle);
  assert(mic.poll(input, t + 499) == Event::Idle);
  t += 500;
  assert(mic.poll(input, t) == Event::Failed && input.stops == 2);
  assert(mic.poll(input, t + 4999) == Event::Idle && input.stops == 2);
  assert(mic.poll(input, t + 5000) == Event::Stalled && input.stops == 2);
  assert(mic.poll(input, t + 5001) == Event::Idle && input.stops == 2);
  input.complete(0);
  assert(mic.poll(input, t + 5002) == Event::Idle && input.stops == 2);
  input.complete(0);
  t += 5003;
  assert(mic.poll(input, t) == Event::Started);
  auto run = [&](int first) {
    assert(mic.poll(input, t) == Event::Idle);
    assert(mic.poll(input, t) == Event::Idle);
    for (int i = 0; i < 60; ++i) {
      input.complete(first + i);
      t += 21;
      const auto state = mic.poll(input, t);
      if (i < 3) {
        assert(state == Event::Idle);
      } else {
        assert(state == Event::Frame);
        for (auto sample : mic.completed()) assert(sample == first + i);
      }
    }
  };
  run(1);
  mic.readingReady();
  input.complete(0);
  input.accepts = false;
  assert(mic.poll(input, ++t) == Event::Failed);
  assert(mic.retryDelay() == 500);
  assert(input.pending() == 1);
  input.complete(0);
  input.accepts = true;
  t += 500;
  assert(mic.poll(input, t) == Event::Started);
  run(100);
  input.complete(0);
  input.accepts = false;
  assert(mic.poll(input, ++t) == Event::Failed);
  input.complete(0);
  input.starts = false;
  for (int i = 0; i < 9; ++i) {
    t += mic.retryDelay();
    assert(mic.poll(input, t) == Event::Failed);
  }
  assert(mic.retryDelay() == 30000);
}
