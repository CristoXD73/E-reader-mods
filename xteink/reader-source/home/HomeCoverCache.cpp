#include "HomeCoverCache.h"

#include <GfxRenderer.h>
#include <HalDisplay.h>
#include <Logging.h>

#include <algorithm>

#include "UITheme.h"

namespace fui = freeink::ui;

HalMemory::PsramBuffer HomeCoverCache::coverCache;
std::array<HomeCoverCache::CachedCover, HomeCoverCache::MAX_COVERS> HomeCoverCache::cachedCovers{};
size_t HomeCoverCache::coverCacheCapacity = 0;
size_t HomeCoverCache::coverCacheUsed = 0;
int HomeCoverCache::coverCacheOrientation = -1;
bool HomeCoverCache::coverCacheInverted = false;

void HomeCoverCache::begin() {
  // Kept from an earlier visit to Home: reuse the snapshots instead of allocating again.
  if (coverCache) return;
  // Cover regions do not overlap. Each may widen by one physical byte per row.
  coverCacheCapacity = renderer.getRegionByteSize(0, 0, renderer.getScreenWidth(), renderer.getScreenHeight()) +
                       MAX_COVERS * std::max(renderer.getScreenWidth(), renderer.getScreenHeight());
  coverCache = HalMemory::allocatePsram(coverCacheCapacity);
  if (!coverCache) {
    LOG_ERR("HOME", "PSRAM cover cache unavailable (%u bytes); rendering uncached", unsigned(coverCacheCapacity));
    coverCacheCapacity = 0;
  }
}

void HomeCoverCache::invalidate() {
  coverCacheUsed = 0;
  for (auto& cached : cachedCovers) cached = CachedCover{};
}

void HomeCoverCache::invalidate(size_t index) {
  if (index < cachedCovers.size()) cachedCovers[index].valid = false;
}

void HomeCoverCache::prepare() {
  const int orientation = static_cast<int>(renderer.getOrientation());
  // Night mode stores images pre-inverted, so a snapshot from the other
  // polarity would paste back as a negative.
  const bool inverted = display.isInverted();
  if (coverCacheOrientation != orientation || coverCacheInverted != inverted) {
    invalidate();
    coverCacheOrientation = orientation;
    coverCacheInverted = inverted;
  }
}

bool HomeCoverCache::paint(fui::Rect rect, size_t index, const std::string& path) {
  if (index >= cachedCovers.size()) return false;
  auto& cached = cachedCovers[index];
  uint8_t* const cacheData = coverCache.get();
  const bool sameRect = cached.rect.x == rect.x && cached.rect.y == rect.y && cached.rect.width == rect.width &&
                        cached.rect.height == rect.height;
  if (coverCache && cached.valid && sameRect && cached.path == path) {
    // Same file as when the snapshot was taken? A regenerated thumbnail of a
    // different size is drawn again; a placeholder is redrawn once its file appears.
    bool sameFile = false;
    if (path.empty()) {
      sameFile = !cached.drawn;
    } else if (Storage.openFileForRead("HOME", path, coverFile)) {
      sameFile = cached.drawn && static_cast<uint64_t>(coverFile.size()) == cached.fileSize;
      coverFile.close();
    } else {
      sameFile = !cached.drawn;
    }
    if (sameFile &&
        renderer.copyBufferToRegion(rect.x, rect.y, rect.width, rect.height, cacheData + cached.offset, cached.bytes)) {
      return true;
    }
  }
  cached.valid = false;
  bool drawn = false;
  uint64_t fileSize = 0;
  if (!path.empty() && Storage.openFileForRead("HOME", path, coverFile)) {
    fileSize = coverFile.size();
    if (coverBitmap.parseHeaders() == BmpReaderError::Ok && coverBitmap.getWidth() > 0 && coverBitmap.getHeight() > 0) {
      // The art nudges a few px right of center; the spine below hugs its
      // left edge either way.
      constexpr int ART_SHIFT = 3;
      drawn = GUI.drawCoverThumbFill(renderer, coverBitmap, Rect{rect.x, rect.y, rect.width, rect.height}, ART_SHIFT);
      if (drawn) {
        renderer.drawRect(rect.x, rect.y, rect.width, rect.height);
        // False spine glued to the art's left edge (centered art means that
        // edge moves with each cover's fit margin): a dark band with a
        // dithered crease makes every cover read as a bound book. Drawn here
        // so the PSRAM snapshot below captures it.
        const int artLeft = std::max<int>(rect.x, rect.x + (rect.width - coverBitmap.getWidth()) / 2 + ART_SHIFT);
        renderer.fillRect(artLeft, rect.y, 3, rect.height);
        renderer.fillRectDither(artLeft + 3, rect.y, 2, rect.height, Color::LightGray);
      }
    }
    coverFile.close();
  }
  if (!drawn) {
    GUI.drawCoverPlaceholder(renderer, Rect{rect.x, rect.y, rect.width, rect.height});
    renderer.drawRect(rect.x, rect.y, rect.width, rect.height);
  }
  cached.path = path;
  cached.drawn = drawn;
  cached.fileSize = fileSize;
  if (coverCache) {
    const size_t needed = renderer.getRegionByteSize(rect.x, rect.y, rect.width, rect.height);
    if (needed > cached.bytes && needed <= coverCacheCapacity - coverCacheUsed) {
      cached.offset = coverCacheUsed;
      cached.bytes = needed;
      coverCacheUsed += needed;
    }
    if (needed > 0 && needed <= cached.bytes) {
      cached.rect = rect;
      cached.valid =
          renderer.copyRegionToBuffer(rect.x, rect.y, rect.width, rect.height, cacheData + cached.offset, cached.bytes);
    }
  }
  return true;  // The cover slot is painted, including fallback art.
}
