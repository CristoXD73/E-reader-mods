#pragma once

#include <cstddef>
#include <cstdint>

// A ready-made 4-grey page (XTH) that is as wide as the panel goes on it without looking at single
// points: the file has columns of eight points a byte, the panel rows of eight points a byte.
namespace sidewayspage {
enum class Plane { Ink, DarkGray, AnyGray };  // the black-and-white base; the two grey masks

// Eight column bytes (left to right, top point first) to eight row bytes (top to bottom).
inline void turn8(const uint8_t in[8], uint8_t out[8]) {
  uint32_t x = (uint32_t(in[0]) << 24) | (uint32_t(in[1]) << 16) | (uint32_t(in[2]) << 8) | in[3];
  uint32_t y = (uint32_t(in[4]) << 24) | (uint32_t(in[5]) << 16) | (uint32_t(in[6]) << 8) | in[7];
  uint32_t t = (x ^ (x >> 7)) & 0x00AA00AA;
  x ^= t ^ (t << 7);
  t = (y ^ (y >> 7)) & 0x00AA00AA;
  y ^= t ^ (t << 7);
  t = (x ^ (x >> 14)) & 0x0000CCCC;
  x ^= t ^ (t << 14);
  t = (y ^ (y >> 14)) & 0x0000CCCC;
  y ^= t ^ (t << 14);
  t = (x & 0xF0F0F0F0) | ((y >> 4) & 0x0F0F0F0F);
  y = ((x << 4) & 0xF0F0F0F0) | (y & 0x0F0F0F0F);
  x = t;
  for (int i = 0; i < 4; ++i) {
    out[i] = static_cast<uint8_t>(x >> (24 - 8 * i));
    out[i + 4] = static_cast<uint8_t>(y >> (24 - 8 * i));
  }
}

inline uint8_t mirror(uint8_t b) {
  b = static_cast<uint8_t>((b >> 4) | (b << 4));
  b = static_cast<uint8_t>(((b & 0xCC) >> 2) | ((b & 0x33) << 2));
  return static_cast<uint8_t>(((b & 0xAA) >> 1) | ((b & 0x55) << 1));
}

// page: both bit planes, width x height, both multiples of 8. frame: the panel's own rows.
// turned: the reader is held the other way round (half a turn).
inline void draw(const uint8_t* page, const int width, const int height, const Plane plane, const bool turned,
                 uint8_t* frame) {
  const int colBytes = height / 8;
  const int stride = width / 8;
  const uint8_t* high = page;
  const uint8_t* low = page + static_cast<size_t>(width) * colBytes;
  for (int by = 0; by < colBytes; ++by) {
    for (int bx = 0; bx < stride; ++bx) {
      uint8_t in[8], rows[8];
      for (int i = 0; i < 8; ++i) {
        const size_t at = static_cast<size_t>(width - 1 - (bx * 8 + i)) * colBytes + by;
        const uint8_t a = high[at], b = low[at];
        // Values: 0 white, 1 dark grey, 2 light grey, 3 black. A set bit is white in the base, and
        // "belongs to this mask" in the grey ones.
        in[i] = plane == Plane::Ink ? static_cast<uint8_t>(~(a | b))
                : plane == Plane::DarkGray ? static_cast<uint8_t>(~a & b)
                                           : static_cast<uint8_t>(a ^ b);
      }
      turn8(in, rows);
      for (int i = 0; i < 8; ++i) {
        if (turned)
          frame[(height - 1 - (by * 8 + i)) * stride + (stride - 1 - bx)] = mirror(rows[i]);
        else
          frame[(by * 8 + i) * stride + bx] = rows[i];
      }
    }
  }
}

// All three planes at once, in tiles that fit the cache: the page lies in slow memory, and going through it
// column by column for every plane took longer than the panel itself.
inline void drawAll(const uint8_t* page, const int width, const int height, const bool turned, uint8_t* ink,
                    uint8_t* darkGray, uint8_t* anyGray) {
  constexpr int TILE = 16;
  const int colBytes = height / 8;
  const int stride = width / 8;
  const uint8_t* high = page;
  const uint8_t* low = page + static_cast<size_t>(width) * colBytes;
  uint8_t* const planes[3] = {ink, darkGray, anyGray};
  for (int ty = 0; ty < colBytes; ty += TILE) {
    const int endY = ty + TILE < colBytes ? ty + TILE : colBytes;
    for (int tx = 0; tx < stride; tx += TILE) {
      const int endX = tx + TILE < stride ? tx + TILE : stride;
      for (int bx = tx; bx < endX; ++bx) {
        for (int by = ty; by < endY; ++by) {
          uint8_t in[3][8], rows[8];
          for (int i = 0; i < 8; ++i) {
            const size_t at = static_cast<size_t>(width - 1 - (bx * 8 + i)) * colBytes + by;
            const uint8_t a = high[at], b = low[at];
            in[0][i] = static_cast<uint8_t>(~(a | b));
            in[1][i] = static_cast<uint8_t>(~a & b);
            in[2][i] = static_cast<uint8_t>(a ^ b);
          }
          for (int p = 0; p < 3; ++p) {
            turn8(in[p], rows);
            for (int i = 0; i < 8; ++i) {
              if (turned)
                planes[p][(height - 1 - (by * 8 + i)) * stride + (stride - 1 - bx)] = mirror(rows[i]);
              else
                planes[p][(by * 8 + i) * stride + bx] = rows[i];
            }
          }
        }
      }
    }
  }
}
}  // namespace sidewayspage
