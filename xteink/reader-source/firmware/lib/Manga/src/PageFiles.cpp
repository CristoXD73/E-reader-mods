#include "PageFiles.h"

#include <FsHelpers.h>
#include <InflateStream.h>
#include <Logging.h>

#include <algorithm>
#include <cstring>

#include "Natural.h"

namespace manga {
namespace {

uint16_t half(const uint8_t* p) { return static_cast<uint16_t>(p[0] | p[1] << 8); }
uint32_t word(const uint8_t* p) { return p[0] | p[1] << 8 | p[2] << 16 | static_cast<uint32_t>(p[3]) << 24; }

// macOS and Windows leave files behind that only look like pages.
bool hidden(const std::string_view path) {
  const size_t slash = path.rfind('/');
  return path[slash == std::string_view::npos ? 0 : slash + 1] == '.' || path.starts_with("__MACOSX/");
}

}  // namespace

bool isPictureName(const std::string_view name) {
  for (const char* end : {".jpg", ".jpeg", ".png", ".gif", ".bmp"})
    if (FsHelpers::checkFileExtension(name, end)) return true;
  return false;
}

bool isArchiveName(const std::string_view name) {
  return FsHelpers::checkFileExtension(name, ".cbz") || FsHelpers::checkFileExtension(name, ".zip");
}

bool PageFiles::open(const std::string& where) {
  path = where;
  pages.clear();
  {
    HalFile place = Storage.open(path.c_str());
    if (!place) return false;
    archive = !place.isDirectory();  // whatever its name: downloads have none yet
  }
  if (!(archive ? openArchive() : openFolder())) return false;
  std::sort(pages.begin(), pages.end(), [](const Page& a, const Page& b) { return naturalLess(a.name, b.name); });
  if (archive)
    for (auto& page : pages) std::string().swap(page.name);
  return true;
}

bool PageFiles::openFolder() {
  HalFile folder = Storage.open(path.c_str());
  if (!folder || !folder.isDirectory()) return false;
  char name[256];
  for (HalFile file = folder.openNextFile(); file; file = folder.openNextFile()) {
    file.getName(name, sizeof(name));
    if (file.isDirectory() || name[0] == '.' || !isPictureName(name)) continue;
    Page page;
    page.name = name;
    page.size = file.size();
    pages.push_back(std::move(page));
  }
  return true;
}

bool PageFiles::openArchive() {
  HalFile file;
  if (!Storage.openFileForRead("MANGA", path, file)) return false;
  const size_t size = file.size();
  // The list of contents is at the end, behind it a comment of any length.
  const size_t tail = std::min<size_t>(size, 65536 + 22);
  Bytes end = takeBytes(tail);
  if (!end || tail < 22 || !file.seek(size - tail) || file.read(end.get(), tail) != static_cast<int>(tail)) return false;
  size_t p = tail - 22;
  while (word(end.get() + p) != 0x06054b50)
    if (p-- == 0) return false;
  const uint32_t listBytes = word(end.get() + p + 12), listAt = word(end.get() + p + 16);
  if (listAt > size || listBytes > size - listAt || listBytes > 4 * 1024 * 1024) return false;
  end.reset();
  Bytes list = takeBytes(listBytes);
  if (!list || !file.seek(listAt) || file.read(list.get(), listBytes) != static_cast<int>(listBytes)) return false;
  for (size_t at = 0; at + 46 <= listBytes && word(list.get() + at) == 0x02014b50;) {
    const uint8_t* e = list.get() + at;
    const size_t nameBytes = half(e + 28), next = at + 46 + nameBytes + half(e + 30) + half(e + 32);
    if (next > listBytes) break;
    Page page;
    page.name.assign(reinterpret_cast<const char*>(e + 46), nameBytes);
    page.method = half(e + 10);
    page.packed = word(e + 20);
    page.size = word(e + 24);
    page.at = word(e + 42);
    at = next;
    if (page.name.empty() || hidden(page.name) || !isPictureName(page.name) || half(e + 8) & 1) continue;
    pages.push_back(std::move(page));
  }
  return true;
}

Bytes PageFiles::read(const int number, size_t& size) {
  size = 0;
  if (number < 0 || number >= count()) return {};
  const Page& page = pages[number];
  if (page.size == 0 || page.size > MOST_BYTES) return {};
  HalFile file;
  if (!Storage.openFileForRead("MANGA", archive ? path : path + "/" + page.name, file)) return {};
  if (archive) {
    uint8_t head[30];
    if (!file.seek(page.at) || file.read(head, 30) != 30 || word(head) != 0x04034b50) return {};
    if (!file.seek(page.at + 30 + half(head + 26) + half(head + 28))) return {};
  }
  const bool packed = archive && page.method == 8;
  if (archive && !packed && page.method != 0) return {};
  const size_t stored = packed ? page.packed : page.size;
  if (stored > MOST_BYTES) return {};
  Bytes bytes = takeBytes(stored);
  if (!bytes || file.read(bytes.get(), stored) != static_cast<int>(stored)) {
    LOG_ERR("MANGA", "Page %d of %s cannot be read", number + 1, path.c_str());
    return {};
  }
  file.close();
  if (packed) {
    Bytes out = takeBytes(page.size);
    InflateStream stream;
    if (!out || !stream.init(false)) return {};
    stream.setSource(bytes.get(), stored);
    if (!stream.read(out.get(), page.size)) return {};
    bytes = std::move(out);
  }
  size = page.size;
  return bytes;
}

}  // namespace manga
