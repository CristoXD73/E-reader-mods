#pragma once
#include <algorithm>
#include <cstdint>

// Tells a clicker that presses by itself (a stuck button, something lying on it) from a person. It is paused until it has
// been quiet for a moment, then it works again without anybody doing anything.
class ClickGuard {
 public:
  enum class Is : uint8_t { Fine, JustPaused, Paused };
  static constexpr uint32_t QUIET_MS = 5000, SAME_MS = 20;

  Is press(const uint32_t now) {
    const uint32_t gap = any ? now - last : UINT16_MAX;
    if (any && gap < SAME_MS) return paused ? Is::Paused : Is::Fine;  // a double click is told as two moves at once
    any = true;
    last = now;
    if (paused && gap < QUIET_MS) return Is::Paused;
    if (paused || gap >= QUIET_MS) count = 0;
    paused = false;
    if (count == 0) {
      count = 1;
      return Is::Fine;
    }
    gaps[(count - 1) % KEPT] = static_cast<uint16_t>(gap);  // under QUIET_MS here
    count = count < 60000 ? count + 1 : count - KEPT * 500;
    if (!tooMany(30, 10000) && !tooMany(60, 60000) && !likeAMachine()) return Is::Fine;
    paused = true;
    return Is::JustPaused;
  }
  // Quiet long enough: true once.
  bool back(const uint32_t now) {
    if (!paused || now - last < QUIET_MS) return false;
    paused = false;
    count = 0;
    return true;
  }

 private:
  static constexpr uint32_t KEPT = 60, EVEN = 20, EVEN_MS = 40;
  uint16_t gaps[KEPT] = {};
  uint32_t last = 0, count = 0;
  bool any = false, paused = false;

  uint16_t gapBack(const uint32_t n) const { return gaps[(count - 2 - n) % KEPT]; }
  bool tooMany(const uint32_t presses, const uint32_t withinMs) const {
    if (count < presses) return false;
    uint32_t sum = 0;
    for (uint32_t i = 0; i + 1 < presses; ++i) sum += gapBack(i);
    return sum <= withinMs;
  }
  // Nobody presses twenty times as evenly as a clock.
  bool likeAMachine() const {
    if (count <= EVEN) return false;
    uint16_t least = UINT16_MAX, most = 0;
    for (uint32_t i = 0; i < EVEN; ++i) {
      least = std::min(least, gapBack(i));
      most = std::max(most, gapBack(i));
    }
    return most - least <= EVEN_MS;
  }
};
