#include "HomeCoverCache.h"

#include <CoverPress.h>
#include <Epub.h>
#include <FsHelpers.h>
#include <GfxRenderer.h>
#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>
#include <Xtc.h>

#include <algorithm>

#include "RecentBooksStore.h"
#include "UITheme.h"

namespace fui = freeink::ui;

namespace {

constexpr size_t MOST_BYTES = 5 * 1024 * 1024;

greycovers::Cover readCover(const std::string& path, const int width, const int height) {
  HalFile file;
  if (path.empty() || !Storage.exists(path.c_str()) || !Storage.openFileForRead("COVER", path, file)) return nullptr;
  auto cover = std::make_shared<manga::Picture>();
  cover->width = width;
  cover->height = height;
  cover->rowBytes = (static_cast<size_t>(width) + 3) / 4;
  if (file.size() != cover->bytes()) return nullptr;
  cover->data = manga::takeBytes(cover->bytes());
  if (!cover->data || file.read(cover->data.get(), cover->bytes()) != static_cast<int>(cover->bytes())) return nullptr;
  return cover;
}

manga::Picture pressFile(const std::string& picture, const int width, const int height) {
  HalFile file;
  if (!Storage.exists(picture.c_str()) || !Storage.openFileForRead("COVER", picture, file)) return {};
  const size_t size = file.size();
  if (size == 0 || size > MOST_BYTES) return {};
  const manga::Bytes bytes = manga::takeBytes(size);
  if (!bytes || file.read(bytes.get(), size) != static_cast<int>(size)) return {};
  file.close();
  return manga::pressCover(bytes.get(), size, width, height);
}

// A bound book: a dark spine with a crease beside it, and a thin line around everything.
void bind(manga::Picture& p) {
  const auto set = [&p](const int x, const int y, const int grey) {
    uint8_t& four = p.data.get()[p.rowBytes * y + x / 4];
    const int shift = 6 - x % 4 * 2;
    four = static_cast<uint8_t>((four & ~(3 << shift)) | grey << shift);
  };
  for (int y = 0; y < p.height; ++y) {
    for (int x = 0; x < 3; ++x) set(x, y, 0);
    set(3, y, 1);
    set(4, y, 2);
    set(p.width - 1, y, 0);
  }
  for (int x = 0; x < p.width; ++x) {
    set(x, 0, 0);
    set(x, p.height - 1, 0);
  }
}

}  // namespace

std::array<HomeCoverCache::Kept, HomeCoverCache::MAX_COVERS> HomeCoverCache::kept{};

void HomeCoverCache::forget() {
  for (auto& k : kept) k = Kept{};
}

std::string HomeCoverCache::pathFor(const std::string& thumbPath, const int width, const int height) {
  const size_t slash = thumbPath.rfind('/');
  if (slash == std::string::npos || width < 1 || height < 1) return {};
  return thumbPath.substr(0, slash) + "/shelf_full_" + std::to_string(width) + "x" + std::to_string(height) + ".grey";
}

greycovers::Cover HomeCoverCache::read(const std::string& path, const int width, const int height) {
  return readCover(path, width, height);
}

greycovers::Cover HomeCoverCache::press(const RecentBook& book, const int width, const int height, const bool chosen) {
  const unsigned long from = millis();
  manga::Picture made;
  if (chosen) made = pressFile(Epub::chosenCoverPath(book.path), width, height);
  // Only one parser lives at a time; these objects exceed the stack budget.
  if (made) {
  } else if (FsHelpers::hasReflowableBookExtension(book.path)) {
    auto epub = makeUniqueNoThrow<Epub>(book.path, "/.crosspoint");
    if (!epub) return nullptr;
    epub->setupCacheDir();
    const std::string picture = epub->getCachePath() + "/.shelf.img";
    if (epub->extractCover(picture)) made = pressFile(picture, width, height);
    if (Storage.exists(picture.c_str())) Storage.remove(picture.c_str());
  } else if (FsHelpers::hasXtcExtension(book.path)) {
    auto xtc = makeUniqueNoThrow<Xtc>(book.path, "/.crosspoint");
    if (!xtc || !xtc->load()) return nullptr;
    // Its first page is as large as the screen: many of its black and white dots make one grey.
    if (xtc->generateCoverBmp()) made = pressFile(xtc->getCoverBmpPath(), width, height);
  }
  if (!made) {
    LOG_ERR("COVER", "No cover for %s", book.path.c_str());
    return nullptr;
  }
  bind(made);
  LOG_INF("COVER", "%dx%d made in %lu ms", width, height, millis() - from);
  return std::make_shared<const manga::Picture>(std::move(made));
}

bool HomeCoverCache::make(const RecentBook& book, const std::string& path, const int width, const int height) {
  const auto cover = press(book, width, height, true);
  if (!cover) return false;
  if (const size_t slash = path.rfind('/'); slash != std::string::npos) Storage.ensureDirectoryExists(path.substr(0, slash).c_str());
  HalFile file;
  return Storage.openFileForWrite("COVER", path, file) && file.write(cover->data.get(), cover->bytes()) == cover->bytes();
}

bool HomeCoverCache::paint(const fui::Rect rect, const size_t index, const std::string& path) {
  if (index >= kept.size()) return false;
  Kept& k = kept[index];
  if (!k.cover || k.path != path || k.cover->width != rect.width || k.cover->height != rect.height) {
    k.path = path;
    k.cover = readCover(path, rect.width, rect.height);
  }
  if (k.cover) {
    greycovers::place(renderer, k.cover, rect.x, rect.y);
  } else {
    GUI.drawCoverPlaceholder(renderer, Rect{rect.x, rect.y, rect.width, rect.height});
    renderer.drawRect(rect.x, rect.y, rect.width, rect.height);
  }
  return true;  // The cover slot is painted, including fallback art.
}
