#include "BookProgress.h"

#include <Epub.h>
#include <FsHelpers.h>
#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>
#include <Txt.h>
#include <Xtc.h>

#include <algorithm>
#include <array>

namespace {
uint32_t readLe32(const uint8_t* p) {
  return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
}

// Home asks for every recent book's progress each time it opens. The answer only
// changes when the saved position (progress.bin) or the book's metadata cache
// (book.bin, or the XTC index) changes, so remember it with the sizes and
// contents of those files and reuse it while they are the same. Static, so it
// survives leaving and returning to Home.
struct ProgressMemo {
  std::string path;
  std::string progressPath;
  std::array<uint8_t, 10> data{};
  int size = -1;  // bytes read from progress.bin
  uint64_t metaSize = 0;
  int percent = -1;
  bool used = false;
};
constexpr size_t MEMO_SLOTS = 8;
std::array<ProgressMemo, MEMO_SLOTS> memos;
size_t memoNext = 0;

uint64_t fileSizeOrZero(const std::string& path) {
  HalFile file;
  if (!Storage.openFileForRead("HOME", path, file)) return 0;
  const uint64_t size = file.size();
  file.close();
  return size;
}

// Reads progress.bin into data; returns its size, or -1 when missing or unreadable.
int readProgressFile(const std::string& path, std::array<uint8_t, 10>& data) {
  HalFile file;
  if (!Storage.openFileForRead("HOME", path, file)) return -1;
  const auto size = file.size();
  if (size > data.size()) {
    file.close();
    return -2;  // unexpected size: never matches a memo, computed normally
  }
  const int n = size == 0 ? 0 : file.read(data.data(), size);
  file.close();
  return n == static_cast<int>(size) ? static_cast<int>(size) : -1;
}
}  // namespace

int loadBookProgress(const std::string& path) {
  uint8_t data[10]{};
  if (FsHelpers::hasReflowableBookExtension(path)) {
    const auto cache = Epub::findCachePath(path, "/.crosspoint");
    HalFile file;
    if (!Storage.exists(path.c_str()) || !Storage.openFileForRead("HOME", cache + "/progress.bin", file)) return -1;
    const auto size = file.size();
    if ((size != 4 && size != 6 && size != 10) || file.read(data, size) != static_cast<int>(size)) return -1;
    file.close();
    const uint16_t spine = data[0] | (data[1] << 8);
    const int page = data[2] | (data[3] << 8);
    const int total = size >= 6 ? data[4] | (data[5] << 8) : 0;
    uint32_t before, through, bookSize, first;
    if (!BookMetadataCache::readProgressSizes(cache, spine, before, through, bookSize, first)) return -1;
    if (Txt::isTxtOrMd(path) && !Txt::validateCache(path, cache, first)) return -1;
    const float fraction = total > 0 && page != UINT16_MAX ? std::clamp(float(page) / total, 0.0f, 1.0f) : 0;
    const float progress = (float(before) + fraction * float(through - before)) / float(bookSize);
    return std::clamp(static_cast<int>(progress * 100 + 0.5f), 0, 100);
  }
  if (FsHelpers::hasXtcExtension(path)) {
    auto xtc = makeUniqueNoThrow<Xtc>(path, "/.crosspoint");
    if (!xtc) {
      LOG_ERR("HOME", "OOM: XTC progress metadata");
      return -1;
    }
    HalFile file;
    if (!Storage.openFileForRead("HOME", xtc->getCachePath() + "/progress.bin", file) || file.read(data, 4) != 4)
      return -1;
    file.close();
    if (!xtc->load()) return -1;
    const uint32_t page = readLe32(data);
    if (xtc->getPageCount() == 0) return -1;
    if (page >= xtc->getPageCount()) return 100;
    return xtc->calculateProgress(page);
  }
  return -1;
}

int loadBookProgressCached(const std::string& path) {
  std::string progressPath;
  std::string metaPath;
  const bool reflowable = FsHelpers::hasReflowableBookExtension(path);
  const bool xtcBook = !reflowable && FsHelpers::hasXtcExtension(path);
  if (!reflowable && !xtcBook) return loadBookProgress(path);
  if (reflowable) {
    if (!Storage.exists(path.c_str())) return -1;
    const auto cache = Epub::findCachePath(path, "/.crosspoint");
    progressPath = cache + "/progress.bin";
    metaPath = cache + "/book.bin";
  } else {
    auto xtc = makeUniqueNoThrow<Xtc>(path, "/.crosspoint");
    if (!xtc) return loadBookProgress(path);
    progressPath = xtc->getCachePath() + "/progress.bin";
    // The XTC index lives in the book file itself; its size stands in for it.
    metaPath = path;
  }
  std::array<uint8_t, 10> data{};
  const int size = readProgressFile(progressPath, data);
  const uint64_t metaSize = fileSizeOrZero(metaPath);
  if (size >= 0) {
    for (auto& memo : memos) {
      if (memo.used && memo.path == path && memo.progressPath == progressPath && memo.size == size &&
          memo.metaSize == metaSize && std::equal(data.begin(), data.begin() + size, memo.data.begin())) {
        return memo.percent;
      }
    }
  }
  const int percent = loadBookProgress(path);
  if (size >= 0) {
    auto& memo = memos[memoNext];
    memoNext = (memoNext + 1) % MEMO_SLOTS;
    memo.path = path;
    memo.progressPath = progressPath;
    memo.data = data;
    memo.size = size;
    memo.metaSize = metaSize;
    memo.percent = percent;
    memo.used = true;
  }
  return percent;
}
