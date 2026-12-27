// 校时前后的模式切换，以及低电、插电和偶发电量跳变。
#include "battery.h"
#include "period.h"

#include <cassert>

int main() {
  using period::Mode;
  using period::Period;
  using period::resolve;
  assert(resolve(Mode::Auto, -1) == Period::Day);
  assert(resolve(Mode::Auto, 5) == Period::Night);
  assert(resolve(Mode::Auto, 6) == Period::Day);
  assert(resolve(Mode::Auto, 21) == Period::Day);
  assert(resolve(Mode::Auto, 22) == Period::Night);
  assert(resolve(Mode::Day, 23) == Period::Day);
  assert(resolve(Mode::Night, 12) == Period::Night);
  assert(resolve(Mode::Night, -1) == Period::Night);
  assert(period::next(Mode::Auto) == Mode::Day);
  assert(period::next(Mode::Day) == Mode::Night);
  assert(period::next(Mode::Night) == Mode::Auto);

  battery::Gauge gauge;
  assert(gauge.update(-1, false).level == -1);
  assert(gauge.update(46, false).level == 46);
  assert(gauge.update(47, true).level == 47);
  assert(gauge.update(72, true).level == 47);
  assert(gauge.update(45, false).level == 47);
  assert(gauge.update(14, false).level == 46);
  assert(gauge.update(-1, true).powered);
  assert(gauge.update(12, false).level == 45);
  assert(gauge.update(11, false).low());
  assert(battery::Gauge{}.update(20, true).low());
  assert(!battery::Gauge{}.update(21, true).low());
  assert(battery::Gauge{}.update(105, false).level == 100);
}
