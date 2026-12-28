#pragma once

#include <Bitmap.h>
#include <FreeInkUICore.h>
#include <HalMemory.h>
#include <HalStorage.h>

#include <array>
#include <string>

class GfxRenderer;

// Thumbnail decoding and PSRAM region snapshots for the cover grid home.
// The snapshots are kept in static storage, so they survive leaving Home and
// coming back; each slot remembers the file it was drawn from and is redrawn
// only when that file, its size, the slot rectangle, the orientation or night
// mode changed.
class HomeCoverCache {
 public:
  static constexpr size_t MAX_COVERS = 7;
  explicit HomeCoverCache(GfxRenderer& renderer) : renderer(renderer) {}
  void begin();
  void prepare();
  void invalidate();
  void invalidate(size_t index);
  bool paint(freeink::ui::Rect rect, size_t index, const std::string& path);

 private:
  struct CachedCover {
    freeink::ui::Rect rect{};
    size_t offset = 0;
    size_t bytes = 0;
    bool valid = false;
    bool drawn = false;     // false when the slot showed the placeholder
    uint64_t fileSize = 0;  // size of the thumbnail file when it was drawn
    std::string path;
  };
  static HalMemory::PsramBuffer coverCache;
  static std::array<CachedCover, MAX_COVERS> cachedCovers;
  static size_t coverCacheCapacity;
  static size_t coverCacheUsed;
  static int coverCacheOrientation;
  static bool coverCacheInverted;

  HalFile coverFile;
  Bitmap coverBitmap{coverFile};
  GfxRenderer& renderer;
};
