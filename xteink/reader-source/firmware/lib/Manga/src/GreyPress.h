#pragma once

#include <cstdint>
#include <vector>

#include "RowSink.h"

namespace manga {

// A finished picture: two bits a point, 0 black to 3 white, the first point in the high bits.
struct Picture {
  int width = 0;
  int height = 0;
  size_t rowBytes = 0;
  Bytes data;
  explicit operator bool() const { return static_cast<bool>(data); }
  size_t bytes() const { return rowBytes * height; }
  int at(const int x, const int y) const { return data.get()[y * rowBytes + x / 4] >> (6 - x % 4 * 2) & 3; }
};

struct Box {
  int x = 0, y = 0, width = 0, height = 0;
};

// What the panel's four greys look like on a scale from 0 to 255.
inline constexpr uint8_t PANEL_GREYS[4] = {0, 43, 125, 255};
inline constexpr uint8_t PANEL_INK[4] = {0, 0, 255, 255};  // for pictures in plain black and white

// Brings grey rows to the wanted size and to the panel's greys. Shrinking takes the average of all points that fall
// together, so thin lines and small letters survive; the rounding is passed on to the points around it.
class GreyPress {
 public:
  // from: the part of the source to use. black and white: source greys that become pure black and pure white.
  bool begin(const Box& from, int width, int height, int black = 0, int white = 255,
             const uint8_t (&greys)[4] = PANEL_GREYS);
  void row(const uint8_t* source);  // every row of the source from the first on; others than wanted are skipped
  bool done() const { return outRow >= out.height; }
  Picture finish();

 private:
  void squeeze(const uint8_t* source, uint16_t* into) const;
  void emit(const uint16_t* line);

  Box from;
  Picture out;
  uint8_t tone[256];
  uint8_t greys[4];
  uint8_t nearest[256];
  std::vector<uint32_t> columnAt;  // where each target column begins in the source, 1/256 points
  std::vector<uint16_t> line;      // the current source row at target width
  std::vector<uint16_t> before;    // the one above it (enlarging)
  std::vector<uint32_t> sum;       // rows added up so far (shrinking)
  std::vector<uint16_t> mix;       // the target row
  uint32_t weight = 0;             // how much of the target row is in the sum, 1/256 rows
  std::vector<int16_t> error[2];
  uint32_t rowStep = 0;  // source rows per target row, 1/65536
  int sourceRow = 0;
  int outRow = 0;
};

// Keeps a whole picture, to look at it before it is pressed.
class GreyPage : public RowSink {
 public:
  bool begin(int width, int height) override;
  void row(const uint8_t* grey) override;

  // The part inside an even white or black border, and the greys of its paper and ink.
  Box inside(bool marks = false) const;  // marks: page numbers and signs in the margin belong to it
  // Without its empty edges.
  Box tight(Box box) const;
  // The row that parts it best near its middle: between two panels. 0: there is none.
  int gap(const Box& box) const;
  void tones(const Box& box, int& black, int& white) const;
  Picture press(const Box& box, int width, int height, int black, int white,
                const uint8_t (&greys)[4] = PANEL_GREYS) const;

  int width = 0;
  int height = 0;

 private:
  Bytes data;
  int rows = 0;
};

}  // namespace manga
