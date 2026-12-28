#pragma once

#include "RowSink.h"

namespace manga {

struct PictureInfo {
  enum class Kind : uint8_t { Unknown, Jpeg, Png, Gif, Bmp, Webp } kind = Kind::Unknown;
  int width = 0;
  int height = 0;
};

// Tells format and size from the first bytes of a file; its name does not matter.
bool probePicture(const uint8_t* data, size_t size, PictureInfo& info);

// Hands the picture over as grey rows. JPEGs may come smaller, but at least wantedWidth wide if they are that large.
bool decodePicture(const uint8_t* data, size_t size, const PictureInfo& info, int wantedWidth, RowSink& sink);

}  // namespace manga
