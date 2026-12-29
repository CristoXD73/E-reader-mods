#pragma once

#include <FreeInkUICore.h>

#include <array>
#include <string>

#include "GreyCovers.h"

class GfxRenderer;
struct RecentBook;

// The covers of the home page, in greys. Each is made once from the picture in the book, or from the one that was chosen
// for it, in exactly the size it is shown in, and kept on the card next to the book's other files. The ones on the
// screen also stay in memory, so coming back to the page reads nothing.
class HomeCoverCache {
 public:
  static constexpr size_t MAX_COVERS = 7;
  explicit HomeCoverCache(GfxRenderer& renderer) : renderer(renderer) {}
  static void forget();  // a cover was changed
  bool paint(freeink::ui::Rect rect, size_t index, const std::string& path);

  // Where the cover of this size is kept; thumbPath is any file name in the book's own folder.
  static std::string pathFor(const std::string& thumbPath, int width, int height);
  static greycovers::Cover read(const std::string& path, int width, int height);  // empty: it was not made yet
  // Makes that file. False: the book has no cover that can be shown.
  static bool make(const RecentBook& book, const std::string& path, int width, int height);
  // The same, only into memory. chosen: the one that was chosen for the book counts too.
  static greycovers::Cover press(const RecentBook& book, int width, int height, bool chosen);

 private:
  struct Kept {
    std::string path;
    greycovers::Cover cover;
  };
  static std::array<Kept, MAX_COVERS> kept;
  GfxRenderer& renderer;
};
