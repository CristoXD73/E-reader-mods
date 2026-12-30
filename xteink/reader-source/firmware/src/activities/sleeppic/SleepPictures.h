#pragma once

#include <CoverPress.h>

#include <string>
#include <vector>

#include "RecentBooksStore.h"
#include "components/GreyCovers.h"

// The pictures on the card that can be the sleep screen, and making one of them the sleep screen. Everything here reads
// or writes the card for a while and belongs on the manga worker's task.
namespace sleeppictures {

inline constexpr char PICTURE[] = "/sleep.bmp";  // what SleepActivity shows
inline constexpr int WIDTH = 480, HEIGHT = 800;

enum class Kind : uint8_t { Now, Cover, Manga, Picture };

struct Source {
  Kind kind = Kind::Picture;
  std::string path;   // a picture, or a book whose cover is meant
  bool book = false;
};

// What sleeps now, then covers (the books on the shelf, then the owner's own ones), manga, pictures and screenshots.
std::vector<Source> find(const std::vector<RecentBook>& shelf);

// Small, for the list. It is made once and kept on the card.
greycovers::Cover small(const Source& source, int width, int height);
// Takes away the small ones whose pictures are gone.
void tidy(const std::vector<Source>& sources, int width, int height);

// As large as the screen. whole: nothing is cut off, with bars beside it. odd becomes true when that makes a difference.
greycovers::Cover large(const Source& source, bool whole, bool& odd);

// Makes it the sleep screen. A picture that this app did not make goes to /wallpapers first, so nothing is lost.
bool use(const manga::Picture& picture);

}  // namespace sleeppictures
