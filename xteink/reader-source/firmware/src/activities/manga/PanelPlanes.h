#pragma once

#include <GreyPress.h>

#include "activities/reader/SidewaysPage.h"

namespace manga {

enum class Hold : uint8_t { Upright, UprightTurned, Sideways, SidewaysTurned };

// Puts part of a picture on the panel's three planes: the black-and-white base (a set bit is white) and the two masks
// for the greys. The screen's row `from` shows the picture's row `y`, for `rows` rows; its first column shows the
// picture's column `x`. What lies outside the picture stays as it is.
inline void drawPlanes(const Picture& picture, const int x, const int y, const int from, const int rows, const Hold hold,
                       const int panelWidth, const int panelHeight, uint8_t* ink, uint8_t* dark, uint8_t* anyGrey) {
  const bool upright = hold == Hold::Upright || hold == Hold::UprightTurned;
  const int screenWidth = upright ? panelHeight : panelWidth;
  const int stride = panelWidth / 8;
  // Two bits a point to one bit a plane, four points at a time.
  static const auto split = [] {
    struct {
      uint8_t high[256], low[256];
    } table{};
    for (int i = 0; i < 256; ++i)
      for (int p = 0; p < 4; ++p) {
        table.high[i] |= (i >> (7 - p * 2) & 1) << (3 - p);
        table.low[i] |= (i >> (6 - p * 2) & 1) << (3 - p);
      }
    return table;
  }();
  // Eight points of a picture row from any column on; white outside.
  const auto eight = [&](const int column, const int row, uint8_t& high, uint8_t& low) {
    high = low = 0xFF;
    if (row < 0 || row >= picture.height || column <= -8 || column >= picture.width) return;
    const uint8_t* line = picture.data.get() + picture.rowBytes * row;
    if (column >= 0 && column + 8 <= picture.width) {
      const uint8_t* p = line + column / 4;
      const int shift = column % 4 * 2;
      const uint32_t bits = shift ? (p[0] << 16 | p[1] << 8 | p[2]) >> (8 - shift) & 0xFFFF : p[0] << 8 | p[1];
      high = static_cast<uint8_t>(split.high[bits >> 8] << 4 | split.high[bits & 255]);
      low = static_cast<uint8_t>(split.low[bits >> 8] << 4 | split.low[bits & 255]);
      return;
    }
    for (int i = 0; i < 8; ++i) {
      if (column + i < 0 || column + i >= picture.width) continue;
      const int value = line[(column + i) / 4] >> (6 - (column + i) % 4 * 2) & 3;
      if (!(value & 2)) high &= static_cast<uint8_t>(~(0x80 >> i));
      if (!(value & 1)) low &= static_cast<uint8_t>(~(0x80 >> i));
    }
  };

  // In tiles of 8 x 8, whole strips after another: the picture lies in slow memory.
  for (int top = from & ~7; top < from + rows; top += 8) {
    const uint8_t wanted = static_cast<uint8_t>((top < from ? 0xFF >> (from - top) : 0xFF) &
                                                (top + 8 > from + rows ? 0xFF << (top + 8 - from - rows) : 0xFF));
    for (int left = 0; left < screenWidth; left += 8) {
      uint8_t plane[3][8];
      for (int i = 0; i < 8; ++i) {
        uint8_t high, low;
        eight(x + left, y + top + i - from, high, low);
        plane[0][i] = high & low;
        plane[1][i] = static_cast<uint8_t>(~high & low);
        plane[2][i] = high ^ low;
      }
      uint8_t* const planes[3] = {ink, dark, anyGrey};
      for (int p = 0; p < 3; ++p) {
        if (!upright) {
          for (int i = 0; i < 8; ++i) {
            if (!(wanted >> (7 - i) & 1)) continue;
            if (hold == Hold::Sideways)
              planes[p][(top + i) * stride + left / 8] = plane[p][i];
            else
              planes[p][(panelHeight - 1 - top - i) * stride + stride - 1 - left / 8] = sidewayspage::mirror(plane[p][i]);
          }
          continue;
        }
        // The screen's columns are the panel's rows.
        uint8_t turned[8];
        sidewayspage::turn8(plane[p], turned);
        for (int i = 0; i < 8; ++i) {
          uint8_t* into;
          uint8_t value = turned[i], mask = wanted;
          if (hold == Hold::Upright) {
            into = &planes[p][(panelHeight - 1 - left - i) * stride + top / 8];
          } else {
            into = &planes[p][(left + i) * stride + stride - 1 - top / 8];
            value = sidewayspage::mirror(value);
            mask = sidewayspage::mirror(mask);
          }
          *into = static_cast<uint8_t>((*into & ~mask) | (value & mask));
        }
      }
    }
  }
}

}  // namespace manga
