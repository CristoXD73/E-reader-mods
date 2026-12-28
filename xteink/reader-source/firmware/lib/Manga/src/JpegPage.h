#pragma once

#include "RowSink.h"

namespace manga {

// JPEG pages in greys, at 1/8, 1/4, 1/2 or full size. Ordinary files are decoded strip by strip; progressive ones,
// which the reader's other decoder shows at an eighth of their size only, have to be collected first. Coefficients that
// a smaller picture does not need are not kept, so even those fit into memory.
class JpegPage {
 public:
  // The smallest size that is at least wantedWidth wide, or the largest that fits into memory.
  static bool decode(const uint8_t* data, size_t size, int wantedWidth, RowSink& sink);
  static bool probe(const uint8_t* data, size_t size, int& width, int& height);
};

}  // namespace manga
