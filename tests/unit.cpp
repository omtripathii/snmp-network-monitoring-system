#include "model.hpp"
#include <cassert>
#include <iostream>
using namespace watch;
int main() {
  Sample a{100, 1, 1ULL << 34, 1, 0, 0};
  auto b = a;
  b.ticks += 200;
  b.when += std::chrono::seconds(2);
  b.rx += 250000;
  b.tx += 125000;
  b.errors = 5;
  auto r = compare(a, b);
  assert(r && r->rx == 1 && r->tx == 0.5 && r->errors == 5);
  for (int i = 0; i < 5; ++i) {
    auto bad = b;
    if (i == 0)
      bad.ticks = 1;
    if (i == 1)
      bad.discontinuity = 1;
    if (i == 2)
      bad.rx = 0;
    if (i == 3)
      bad.tx = 0;
    if (i == 4)
      bad.when = a.when;
    assert(!compare(a, bad));
  }
  Monitor m;
  auto step = [&](Reading v) { return m.update(v, 2, 5); };
  assert(step({a, {}}).empty());
  assert(step({b, {}}).at(0) == "ALARM INPUT_ERRORS");
  Reading timeout{{}, "TIMEOUT"};
  assert(step(timeout).empty());
  assert(step(timeout).at(0) == "ALARM NO_RESPONSE");
  assert(step(timeout).empty());
  assert(step({b, {}}).at(0) == "CLEAR NO_RESPONSE");
  assert(!m.rates && m.errorBurst);
  b.when += std::chrono::seconds(1);
  b.link = 2;
  assert(step({b, {}}).size() == 2);
  assert(step({b, {}}).empty());
  b.link = 1;
  assert(step({b, {}}).at(0) == "CLEAR LINK_NOT_UP");
  assert(step({{}, "BAD_DATA"}).empty() && m.misses == 0);
  std::cout << "PASS rates, discontinuities, thresholds, duplicate suppression "
               "and recovery\n";
}
