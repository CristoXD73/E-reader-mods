#pragma once

#include <GreyPress.h>

#include <cstdint>
#include <memory>

class GfxRenderer;

// Book covers in the panel's real four greys on an otherwise black and white page. While the page is drawn a cover goes
// into the frame as black and white dots, which is good enough for a quick look; show() then puts the whole page on the
// panel with the covers in greys, in one refresh.
namespace greycovers {

using Cover = std::shared_ptr<const manga::Picture>;

// The points of the frame lie in one long row; a step on the screen, to the right or down, is always the same step there.
struct Way {
  int start = 0, right = 0, down = 0;
};
Way wayFor(const GfxRenderer& renderer, int x, int y);

// Before a page is drawn, and when it is left.
void clear();
void place(const GfxRenderer& renderer, const Cover& cover, int x, int y);
// Something lies on the cover that was placed last: this part of the screen stays as the page drew it.
void spare(int x, int y, int width, int height);

// False: nothing was shown, because there are no covers, the colours are turned over or the panel cannot.
bool show(GfxRenderer& renderer);
// The same, but only this part of the screen is refreshed; the rest must be on the panel already.
bool showPart(GfxRenderer& renderer, int x, int y, int width, int height);
// Tells whether a part of the frame is another one than before.
uint32_t sumOf(const GfxRenderer& renderer, int x, int y, int width, int height);
// The covers are in greys on the panel; this makes a newly drawn frame fit to them, so a small part of the page can be
// refreshed without touching them.
void keep(const GfxRenderer& renderer);

// For a picture of the screen: greys as dots instead of black.
void intoCopy(const uint8_t* frame, uint8_t* copy);
// The same with the real greys, for seengreys' two planes. Both start as a copy of the frame. False: there are none.
bool intoPlanes(const uint8_t* frame, uint8_t* low, uint8_t* high);

}  // namespace greycovers
