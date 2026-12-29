#pragma once

#include "GreyPress.h"

namespace manga {

// Makes the small picture of a book's cover as good as the panel can show it: every point is the exact average of what
// falls on it, the greys use the whole range, edges are drawn sharper, and the rounding to the panel's four greys is
// passed on. A cover of nearly the wanted shape fills it; another one is shown whole, with white beside it.
// Empty when the file is damaged or of an unknown kind.
Picture pressCover(const uint8_t* data, size_t size, int width, int height);

// How a pressed cover looks from far away, to tell whether two pictures show the same cover: the same one comes from
// several collections in other sizes, cut a little differently and with another line of small print.
struct CoverLook {
  static constexpr int WIDE = 12, TALL = 18;
  uint8_t cells[WIDE * TALL] = {};
};
CoverLook coverLook(const Picture& cover);
bool sameCover(const CoverLook& a, const CoverLook& b);

}  // namespace manga
