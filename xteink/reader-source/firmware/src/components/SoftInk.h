#pragma once

#include <cstdint>

class GfxRenderer;
struct EpdFontData;

// Soft edges for the home page: letters, digits, corners and lines get the panel's two real greys where a point is only
// partly covered. The frame holds one bit a point, so the greys are kept beside it; greycovers::show() puts them on the
// panel together with the covers. Everything here does nothing special when the panel has no greys: then the page is drawn
// hard, as before.
namespace softink {

// The built-in fonts in the order of make_soft_fonts.py: 8, 10, 10 bold, 12, 12 bold.
void setFonts(const EpdFontData* const (&fonts)[5]);

// As long as it lives, the page is drawn softly. Starts with an empty page.
class Scope {
 public:
  explicit Scope(GfxRenderer& renderer);
  ~Scope();
  Scope(const Scope&) = delete;
  Scope& operator=(const Scope&) = delete;

 private:
  GfxRenderer& renderer;
};
bool on();

// cover: how much of the point is ink, 0 to 1. light: how light the ink is on the page, 0 black, 1 white.
constexpr float GREY = 0.49f;
void point(const GfxRenderer& renderer, int x, int y, float cover, float light = 0);
void fill(const GfxRenderer& renderer, int x, int y, int width, int height, float light);  // hard edges
void disc(const GfxRenderer& renderer, float x, float y, float radius, float light = 0);
void digit(const GfxRenderer& renderer, int digit, int x, int y);
// What a box with these round corners throws on the page below it.
void shadow(const GfxRenderer& renderer, int x, int y, int width, int height, int radius, int drop);

// For greycovers. look: which greys are white, one bit a grey.
bool any();
void draw(uint8_t* frame, uint8_t look, bool turned = false);
void intoCopy(const uint8_t* frame, uint8_t* copy, bool dark);
bool intoPlanes(const uint8_t* frame, uint8_t* low, uint8_t* high, bool dark);
void shown();   // the greys of this page are on the panel now
// A part of the page was refreshed in black and white, with every grey as black: gives what changed its grey, and leaves
// the rest of the panel alone.
void settle();
void leave();   // the page is left; frees the memory

}  // namespace softink