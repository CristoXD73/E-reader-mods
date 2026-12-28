#pragma once

#include "GreyPress.h"
#include "PageLayout.h"

namespace manga {

struct Wish {
  Extent screen;
  View view;  // without any Default in it
  bool closer = false;
  bool trim = true;      // leave out an empty border
  bool inkOnly = false;  // pure black and white, for covers
  bool fill = false;     // exactly the size of the screen, cut to its shape
  int cutAt = 50;        // from where a wider page is cut: 0 left, 50 the middle, 100 right
};

// From the file of a page to the picture as it is shown. Empty when the file is damaged or of an unknown kind.
Picture preparePage(const uint8_t* data, size_t size, const Wish& wish);

}  // namespace manga
