#pragma once
#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace watch {
using Clock = std::chrono::steady_clock;
struct Sample {
  uint64_t ticks, link, rx, tx, errors, discontinuity;
  Clock::time_point when = Clock::now();
};
struct Reading {
  std::optional<Sample> sample;
  std::string error;
};
struct Rates {
  double rx, tx;
  uint64_t errors;
};

inline std::optional<Rates> compare(const Sample &a, const Sample &b) {
  double dt = std::chrono::duration<double>(b.when - a.when).count();
  if (dt <= 0 || b.ticks < a.ticks || b.discontinuity != a.discontinuity ||
      b.rx < a.rx || b.tx < a.tx || b.errors < a.errors)
    return {};
  return Rates{(b.rx - a.rx) * 8.0 / dt / 1e6, (b.tx - a.tx) * 8.0 / dt / 1e6,
               b.errors - a.errors};
}

struct Monitor {
  unsigned misses = 0;
  bool unavailable = false, linkFault = false, errorBurst = false;
  std::optional<Sample> last;
  std::optional<Rates> rates;
  std::string state = "STARTING";
  std::vector<std::string> update(const Reading &r, unsigned limit,
                                  unsigned threshold) {
    std::vector<std::string> events;
    rates.reset();
    if (!r.sample) {
      last.reset();
      if (r.error != "TIMEOUT") {
        misses = 0;
        state = r.error;
        return events;
      }
      if (misses < limit)
        ++misses;
      if (misses >= limit && !unavailable) {
        unavailable = true;
        events.push_back("ALARM NO_RESPONSE");
      }
      state = unavailable ? "NO_RESPONSE" : "RETRY";
      return events;
    }
    if (unavailable)
      events.push_back("CLEAR NO_RESPONSE");
    unavailable = false;
    misses = 0;
    const Sample &s = *r.sample;
    if (last)
      rates = compare(*last, s);
    last = s;
    bool fault = s.link != 1;
    if (fault != linkFault)
      events.push_back(fault ? "ALARM LINK_NOT_UP" : "CLEAR LINK_NOT_UP");
    linkFault = fault;
    // A missing baseline cannot confirm recovery from an error burst.
    if (rates) {
      bool burst = rates->errors >= threshold;
      if (burst != errorBurst)
        events.push_back(burst ? "ALARM INPUT_ERRORS" : "CLEAR INPUT_ERRORS");
      errorBurst = burst;
    }
    state = linkFault ? "LINK_NOT_UP" : errorBurst ? "INPUT_ERRORS" : "OK";
    return events;
  }
};
} // namespace watch
