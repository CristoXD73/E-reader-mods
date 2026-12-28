#pragma once
#include <cstdint>

// Which dots an animation picture has to push, and how often. One short push does not finish a dot: it needs three.
// Pushing only what changed since the last picture leaves half-wiped edges behind (it looks torn). So every dot
// remembers how many pushes it is still owed, and gets them in the next pictures while the movement goes on.
// A dot that turns back after one push gets that one back and one more, not three: the charge stays nearly even.
namespace freeink {
struct AnimationInk {
  uint32_t *last, *high, *low;  // last picture; pushes still owed (0-3) in two bit planes

  void start(const uint32_t* now, const uint32_t words) {  // everything on the panel is finished
    for (uint32_t i = 0; i < words; ++i) last[i] = now[i], high[i] = low[i] = 0;
  }
  // drive: 1 = push this dot towards its colour in `now`. finish: the push is long enough to end it.
  void next(const uint32_t* now, uint32_t* drive, const uint32_t words, const bool finish) {
    for (uint32_t i = 0; i < words; ++i) {
      const uint32_t n = now[i], changed = n ^ last[i], h = high[i], l = low[i];
      const uint32_t once = h & ~l;  // owed two: had one push so far
      const uint32_t a = h | changed, b = (l & ~changed) | (changed & ~once);
      last[i] = n;
      drive[i] = a | b;
      high[i] = finish ? 0 : a & b;
      low[i] = finish ? 0 : a & ~b;
    }
  }
};
}  // namespace freeink
