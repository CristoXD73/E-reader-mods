#pragma once

#include <cstdint>

// Draws the card game straight into the panel's frame: 480 x 800 upright, 1 = white. The panel is wired on its side,
// so one upright column is one run of bytes; the pictures in German.cards are stored the same way.
namespace cards {

struct Picture {
  const uint8_t* ink = nullptr;   // column by column, 1 = black
  const uint8_t* mask = nullptr;  // which dots belong to it; nullptr: all of them
  int w = 0, h = 0;
  int stride() const { return (h + 7) / 8; }
};

struct Letter {
  uint16_t code = 0, w = 0;
  const uint8_t* bits = nullptr;
};
struct Font {
  int h = 0, count = 0;
  Letter letters[112];
};

enum class Ink : uint8_t { Black, White };

class Paint {
 public:
  static constexpr int W = 480, H = 800, ROW = H / 8;

  void setFrame(uint8_t* frame) { fb = frame; }
  void setFont(int i, const Font* f) { fonts[i] = f; }
  void clip(int top, int bottom);  // only rows top..bottom-1 change
  void noClip() { clip(0, H); }

  void table(const Picture& p);    // fills the whole screen
  // tilt: how many dots the right side hangs lower than the left; shadow: the same shape in black
  void picture(const Picture& p, int x, int y, int tilt = 0, bool shadow = false);
  // A card seen while it turns: narrow (0..1) and with one side further away (-1..1).
  void turned(const Picture& p, int x, int y, float narrow, float away);
  void fill(int x, int y, int w, int h, Ink ink);
  void round(int x, int y, int w, int h, int r, Ink ink);
  void box(int x, int y, int w, int h, bool solid = false);
  void text(int font, const char* s, int x, int y, Ink ink = Ink::Black);
  void middle(int font, const char* s, int x, int y, int w, Ink ink = Ink::Black);
  int width(int font, const char* s) const;
  int height(int font) const { return fonts[font]->h; }

 private:
  const Letter* letter(int font, uint16_t code) const;
  void column(int x, int y, const uint8_t* ink, const uint8_t* mask, int h, bool shadow);
  void run(int x, int y0, int y1, Ink ink);
  uint8_t* row(int x) const { return fb + (W - 1 - x) * ROW; }
  uint8_t* fb = nullptr;
  uint8_t allowed[ROW] = {};
  const Font* fonts[4] = {};
};

}  // namespace cards
