#include "GreyCovers.h"

#include <GfxRenderer.h>
#include <HalDisplay.h>
#include <Logging.h>

#include <algorithm>
#include <iterator>
#include <vector>

#include "SoftInk.h"

namespace freeink {
extern bool quickImage;
extern uint16_t grayPart[4];
}

namespace greycovers {

Way wayFor(const GfxRenderer& renderer, const int x, const int y) {
  const int wide = renderer.getDisplayWidthBytes() * 8, high = display.getDisplayHeight();
  Way way;
  switch (renderer.getOrientation()) {
    case GfxRenderer::Portrait:
      way = {(high - 1) * wide, -wide, 1};
      break;
    case GfxRenderer::PortraitInverted:
      way = {wide - 1, wide, -1};
      break;
    case GfxRenderer::LandscapeClockwise:
      way = {high * wide - 1, -1, -wide};
      break;
    default:
      way = {0, 1, wide};
      break;
  }
  way.start += x * way.right + y * way.down;
  return way;
}

namespace {

struct Spot {
  Cover cover;
  int x = 0, y = 0;
  Way way;
  int holeLeft = 0, holeTop = 0, holeRight = 0, holeBottom = 0;  // in the cover
};
std::vector<Spot> spots;  // only touched while the screen is locked

// Which greys are white, one bit a grey: for each of four neighbouring points.
using Look = uint8_t[4];
constexpr Look DOTS = {0b1000, 0b1100, 0b1100, 0b1010};  // a quarter of the dark grey and half of the light one
constexpr Look BASE = {0b1000, 0b1000, 0b1000, 0b1000};  // only white
constexpr Look LOW_BIT = {0b1010, 0b1010, 0b1010, 0b1010};
constexpr Look HIGH_BIT = {0b1100, 0b1100, 0b1100, 0b1100};

template <typename Point>
void each(const Spot& spot, Point&& point) {
  const manga::Picture& p = *spot.cover;
  for (int y = 0; y < p.height; ++y) {
    const uint8_t* line = p.data.get() + p.rowBytes * y;
    int at = spot.way.start + y * spot.way.down;
    const bool hole = y >= spot.holeTop && y < spot.holeBottom;
    for (int x = 0; x < p.width; ++x, at += spot.way.right) {
      if (hole && x >= spot.holeLeft && x < spot.holeRight) continue;
      point(at, line[x >> 2] >> (6 - (x & 3) * 2) & 3, (y & 1) << 1 | (x & 1));
    }
  }
}

void draw(const Spot& spot, uint8_t* frame, const Look& look, const bool turned = false) {
  each(spot, [&](const int at, const int grey, const int corner) {
    const uint8_t mask = static_cast<uint8_t>(0x80 >> (at & 7));
    if ((look[corner] >> grey & 1) != turned)
      frame[at >> 3] |= mask;
    else
      frame[at >> 3] &= static_cast<uint8_t>(~mask);
  });
}

void drawAll(uint8_t* frame, const Look& look, const bool turned = false) {
  for (const auto& spot : spots) draw(spot, frame, look, turned);
}

void turnOver(uint8_t* frame) {
  for (size_t i = 0; i < display.getBufferSize(); ++i) frame[i] = static_cast<uint8_t>(~frame[i]);
}

}  // namespace

void clear() { spots.clear(); }

void place(const GfxRenderer& renderer, const Cover& cover, const int x, const int y) {
  if (!cover || !*cover || x < 0 || y < 0 || x + cover->width > renderer.getScreenWidth() ||
      y + cover->height > renderer.getScreenHeight())
    return;
  Spot spot;
  spot.cover = cover;
  spot.x = x;
  spot.y = y;
  spot.way = wayFor(renderer, x, y);
  draw(spot, renderer.getFrameBuffer(), DOTS, display.isInverted());
  spots.push_back(std::move(spot));
}

void spare(const int x, const int y, const int width, const int height) {
  if (spots.empty()) return;
  Spot& spot = spots.back();
  spot.holeLeft = x - spot.x;
  spot.holeTop = y - spot.y;
  spot.holeRight = spot.holeLeft + width;
  spot.holeBottom = spot.holeTop + height;
}

bool show(GfxRenderer& renderer) {
  if (spots.empty() && !softink::any()) return false;
  // In dark mode the page is drawn black on white and turned over on its way out, which greys do not survive: here the
  // page is turned over first, and the covers go into it as they are.
  const bool dark = display.isInverted();
  if (dark) display.adoptInverted(false);
  if (!renderer.grayscaleCapabilities(HalDisplay::GrayscaleMode::Direct).supported() ||
      !renderer.displayGrayscaleBase(HalDisplay::GrayscaleMode::Direct)) {
    if (dark) display.adoptInverted(true);
    return false;
  }
  const unsigned long from = millis();
  uint8_t* frame = renderer.getFrameBuffer();
  if (dark) turnOver(frame);
  drawAll(frame, LOW_BIT);
  softink::draw(frame, 0b1010);
  renderer.copyGrayscaleLsbBuffers();
  drawAll(frame, HIGH_BIT);
  softink::draw(frame, 0b1100);
  renderer.copyGrayscaleMsbBuffers();
  const unsigned long sentAt = millis();
  freeink::quickImage = true;
  renderer.displayGrayBuffer();
  freeink::quickImage = false;
  drawAll(frame, BASE);
  softink::draw(frame, 0b1000);
  renderer.cleanupGrayscaleWithFrameBuffer();
  if (dark) {
    turnOver(frame);
    display.adoptInverted(true);
  }
  softink::shown();
  LOG_INF("COVER", "%u covers in greys: ready in %lu ms, panel %lu ms", static_cast<unsigned>(spots.size()), sentAt - from,
          millis() - sentAt);
  return true;
}

bool showPart(GfxRenderer& renderer, const int x, const int y, const int width, const int height) {
  if (width <= 0 || height <= 0) return false;
  const int wide = renderer.getDisplayWidthBytes() * 8;
  const int one = wayFor(renderer, x, y).start, other = wayFor(renderer, x + width - 1, y + height - 1).start;
  const int left = std::min(one % wide, other % wide) & ~7, right = std::max(one % wide, other % wide) | 7;
  const int top = std::min(one / wide, other / wide), bottom = std::max(one / wide, other / wide);
  const int part[4] = {left, top, right - left + 1, bottom - top + 1};
  std::copy(std::begin(part), std::end(part), freeink::grayPart);
  LOG_INF("COVER", "Only %dx%d at %d,%d of the panel", part[2], part[3], part[0], part[1]);
  const bool good = show(renderer);
  std::fill(std::begin(freeink::grayPart), std::end(freeink::grayPart), uint16_t{0});
  return good;
}

uint32_t sumOf(const GfxRenderer& renderer, const int x, const int y, const int width, const int height) {
  const Way way = wayFor(renderer, x, y);
  const uint8_t* frame = renderer.getFrameBuffer();
  uint32_t sum = 2166136261u;
  for (int py = 0; py < height; ++py) {
    int at = way.start + py * way.down;
    for (int px = 0; px < width; ++px, at += way.right) sum = (sum ^ (frame[at >> 3] >> (7 - (at & 7)) & 1)) * 16777619u;
  }
  return sum;
}

void keep(const GfxRenderer& renderer) {
  drawAll(renderer.getFrameBuffer(), BASE, display.isInverted());
  softink::draw(renderer.getFrameBuffer(), 0b1000, display.isInverted());
}

void intoCopy(const uint8_t* frame, uint8_t* copy) {
  const bool dark = display.isInverted();
  for (const auto& spot : spots) {
    // Something else may be on the screen by now, or lie over the cover.
    int different = 0;
    each(spot, [&](const int at, const int grey, int) { different += (frame[at >> 3] >> (7 - (at & 7)) & 1) != ((grey == 3) != dark); });
    if (different == 0) draw(spot, copy, DOTS, dark);
  }
  softink::intoCopy(frame, copy, dark);
}

bool intoPlanes(const uint8_t* frame, uint8_t* low, uint8_t* high) {
  const bool dark = display.isInverted();
  bool some = false;
  for (const auto& spot : spots) {
    int different = 0;
    each(spot, [&](const int at, const int grey, int) { different += (frame[at >> 3] >> (7 - (at & 7)) & 1) != ((grey == 3) != dark); });
    if (different != 0) continue;
    draw(spot, low, LOW_BIT, dark);
    draw(spot, high, HIGH_BIT, dark);
    some = true;
  }
  return softink::intoPlanes(frame, low, high, dark) || some;
}

}  // namespace greycovers
