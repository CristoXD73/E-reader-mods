#pragma once

#include <algorithm>
#include <cstdint>

namespace manga {

// The choices NoBoru has for its reader, for all manga or for one of them. "Default" is for one of them only.
enum class Direction : uint8_t { Default, RightToLeft, LeftToRight, Down };
enum class Turn : uint8_t { Default, Upright, Sideways };
enum class Zoom : uint8_t { Default, Smart, Width, Height, Whole, Bigger };

struct View {
  Direction direction = Direction::RightToLeft;
  Turn turn = Turn::Upright;
  Zoom zoom = Zoom::Smart;
  bool operator==(const View&) const = default;
};

struct Extent {
  int width = 0;
  int height = 0;
};

// How large a page is drawn on a screen of the given size.
inline Extent fitPage(const Extent page, const Extent screen, const View& view, const bool closer) {
  if (page.width <= 0 || page.height <= 0) return {};
  const double wide = static_cast<double>(screen.width) / page.width;
  const double high = static_cast<double>(screen.height) / page.height;
  const double whole = std::min(wide, high);
  double scale = whole;
  if (view.direction == Direction::Down) {
    scale = view.zoom == Zoom::Whole ? whole : wide;
  } else if (view.zoom == Zoom::Width) {
    scale = wide;
  } else if (view.zoom == Zoom::Height) {
    scale = high;
  } else if (view.zoom == Zoom::Smart || view.zoom == Zoom::Bigger) {
    const double shape = static_cast<double>(page.height) / page.width;
    if (shape > 2.2)
      scale = wide;  // a long strip
    else if (screen.width < screen.height)
      // Two pages in one picture: one after the other. Wider still, it is a title or a banner.
      scale = shape < 0.9 && shape > 0.5 ? std::min(2 * wide, high) : whole;
    else
      scale = shape < 0.9 ? whole : wide;
  }
  if (closer) scale = std::max(scale * 1.9, 1.9 * whole);
  scale = std::min(scale, 4.0);
  return {std::max(8, static_cast<int>(page.width * scale + 0.5)), std::max(8, static_cast<int>(page.height * scale + 0.5))};
}

// The screens a page that is larger than the screen is read in. Numbered in reading order.
struct Steps {
  int across = 1;
  int down = 1;
  int count() const { return across * down; }
};

inline int stepsFor(const int length, const int screen, const int shared) {
  if (length <= screen + 4) return 1;
  if (length == 2 * screen) return 2;  // the two halves of Bigger
  // Two pages next to each other are parted in the middle; everything else repeats a little.
  if (shared == 0 || length <= 2 * screen - shared) return (length + screen - 1) / screen;
  return (length - shared + screen - shared - 1) / (screen - shared);
}

inline Steps stepsFor(const Extent picture, const Extent screen) {
  Steps steps;
  steps.across = picture.width <= 2 * screen.width ? (picture.width > screen.width + 4 ? 2 : 1)
                                                       : stepsFor(picture.width, screen.width, screen.width / 10);
  steps.down = stepsFor(picture.height, screen.height, screen.height / 12);
  return steps;
}

struct Place {
  int x = 0;
  int y = 0;
};

// Where the screen's top left corner is on the picture; negative when the picture is smaller and stands in the middle.
inline Place placeOf(const int step, const Steps& steps, const Extent picture, const Extent screen, const Direction direction) {
  int column = step % steps.across;
  if (direction == Direction::RightToLeft) column = steps.across - 1 - column;
  const int row = step / steps.across;
  const auto at = [](const int i, const int n, const int length, const int size) {
    return n > 1 ? static_cast<int>(static_cast<int64_t>(length - size) * i / (n - 1)) : (length - size) / 2;
  };
  return {at(column, steps.across, picture.width, screen.width), at(row, steps.down, picture.height, screen.height)};
}

// The step that shows a point of the picture best (given in 1/1000 of its size).
inline int stepAt(const int x, const int y, const Steps& steps, const Extent picture, const Extent screen,
                  const Direction direction) {
  int best = 0;
  int64_t nearest = INT64_MAX;
  for (int i = 0; i < steps.count(); ++i) {
    const Place p = placeOf(i, steps, picture, screen, direction);
    const int64_t dx = p.x + screen.width / 2 - static_cast<int64_t>(picture.width) * x / 1000;
    const int64_t dy = p.y + screen.height / 2 - static_cast<int64_t>(picture.height) * y / 1000;
    if (dx * dx + dy * dy < nearest) {
      nearest = dx * dx + dy * dy;
      best = i;
    }
  }
  return best;
}

}  // namespace manga
