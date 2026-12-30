#include "SleepPictures.h"

#include <Bitmap.h>
#include <BitmapHelpers.h>
#include <Epub.h>
#include <FsHelpers.h>
#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>
#include <Pictures.h>
#include <Xtc.h>

#include <algorithm>
#include <cstring>

#include "util/BookCacheUtils.h"

namespace sleeppictures {
namespace {

constexpr size_t MOST_BYTES = 5 * 1024 * 1024, MOST_PICTURES = 200;
constexpr char SMALL[] = "/.crosspoint/sleeppics";
constexpr char TAKEN_OUT[] = "/.crosspoint/sleeppic.img";
constexpr char UNFINISHED[] = "/sleep.bmp.tmp";
constexpr uint16_t OURS = 0x3458;  // in a reserved field of the file: made here, so it can be made again
constexpr uint8_t PALETTE[] = {0, 0, 0, 0, 85, 85, 85, 0, 170, 170, 170, 0, 255, 255, 255, 0};

bool readAll(const std::string& path, manga::Bytes& bytes, size_t& size) {
  HalFile file;
  if (!Storage.exists(path.c_str()) || !Storage.openFileForRead("SLEEPPIC", path, file)) return false;
  size = file.size();
  if (size < 30 || size > MOST_BYTES) return false;
  bytes = manga::takeBytes(size);
  return bytes && file.read(bytes.get(), size) == static_cast<int>(size);
}

// The picture file itself: of a book the cover that was chosen for it, or the one inside it.
bool bytesOf(const Source& source, manga::Bytes& bytes, size_t& size) {
  if (!source.book) return readAll(source.path, bytes, size);
  if (readAll(Epub::chosenCoverPath(source.path), bytes, size)) return true;
  if (FsHelpers::hasReflowableBookExtension(source.path)) {
    auto epub = makeUniqueNoThrow<Epub>(source.path, "/.crosspoint");
    if (!epub) return false;
    epub->setupCacheDir();
    const bool good = epub->extractCover(TAKEN_OUT) && readAll(TAKEN_OUT, bytes, size);
    if (Storage.exists(TAKEN_OUT)) Storage.remove(TAKEN_OUT);
    return good;
  }
  if (FsHelpers::hasXtcExtension(source.path)) {
    auto xtc = makeUniqueNoThrow<Xtc>(source.path, "/.crosspoint");
    return xtc && xtc->load() && xtc->generateCoverBmp() && readAll(xtc->getCoverBmpPath(), bytes, size);
  }
  return false;
}

manga::Picture blank(const int width, const int height, const uint8_t with) {
  manga::Picture p;
  p.width = width;
  p.height = height;
  p.rowBytes = (static_cast<size_t>(width) + 3) / 4;
  p.data = manga::takeBytes(p.bytes());
  if (p.data) memset(p.data.get(), with, p.bytes());
  return p;
}

uint32_t little(const uint8_t* at) { return at[0] | at[1] << 8 | at[2] << 16 | static_cast<uint32_t>(at[3]) << 24; }

// A file that is in the panel's four greys already is taken as it is: rounding it a second time would spoil it.
manga::Picture ready(const uint8_t* data, const size_t size) {
  if (size < 70 || memcmp(data, "BM", 2) != 0 || little(data + 18) != WIDTH || data[28] != 2 || data[29] != 0 || little(data + 30) != 0) return {};
  const int32_t high = static_cast<int32_t>(little(data + 22));
  const uint32_t from = little(data + 10), colours = 14 + little(data + 14);
  if ((high != HEIGHT && high != -HEIGHT) || colours > size - sizeof(PALETTE) || from > size || size - from < WIDTH / 4 * HEIGHT) return {};
  for (int i = 0; i < 4; ++i)
    if (memcmp(data + colours + i * 4, PALETTE + i * 4, 3) != 0) return {};
  manga::Picture p = blank(WIDTH, HEIGHT, 0xFF);
  if (!p.data) return {};
  for (int y = 0; y < HEIGHT; ++y) memcpy(p.data.get() + p.rowBytes * y, data + from + p.rowBytes * (high < 0 ? y : HEIGHT - 1 - y), p.rowBytes);
  return p;
}

// The whole picture in the middle, on black or white: whatever its own edges are closer to.
manga::Picture framed(const manga::Picture& in) {
  uint32_t sum = 0, count = 0;
  for (int x = 0; x < in.width; ++x, count += 2) sum += in.at(x, 0) + in.at(x, in.height - 1);
  for (int y = 0; y < in.height; ++y, count += 2) sum += in.at(0, y) + in.at(in.width - 1, y);
  manga::Picture out = blank(WIDTH, HEIGHT, sum * 2 >= count * 3 ? 0xFF : 0x00);
  if (!out.data) return {};
  const int left = (WIDTH - in.width) / 2, top = (HEIGHT - in.height) / 2;
  for (int y = 0; y < in.height; ++y)
    for (int x = 0; x < in.width; ++x) {
      uint8_t& four = out.data.get()[out.rowBytes * (top + y) + (left + x) / 4];
      const int shift = 6 - (left + x) % 4 * 2;
      four = static_cast<uint8_t>((four & ~(3 << shift)) | in.at(x, y) << shift);
    }
  return out;
}

std::string lower(std::string text) {
  for (char& c : text) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
  return text;
}

struct Entry {
  std::string name;
  bool folder;
};

std::vector<Entry> entries(const std::string& path) {
  std::vector<Entry> list;
  if (!Storage.exists(path.c_str())) return list;
  HalFile folder = Storage.open(path.c_str());
  if (!folder || !folder.isDirectory()) return list;
  const auto name = makeUniqueNoThrow<char[]>(500);
  if (!name) return list;
  for (HalFile entry = folder.openNextFile(); entry && list.size() < 1000; entry = folder.openNextFile()) {
    entry.getName(name.get(), 500);
    if (name[0] != '.') list.push_back({name.get(), entry.isDirectory()});
  }
  std::sort(list.begin(), list.end(), [](const Entry& a, const Entry& b) { return lower(a.name) < lower(b.name); });
  return list;
}

void collect(std::vector<Source>& into, const std::string& path, const Kind kind, const int deeper) {
  for (const auto& entry : entries(path)) {
    if (into.size() >= MOST_PICTURES) return;
    const std::string whole = path + "/" + entry.name;
    if (entry.folder) {
      if (deeper > 0) collect(into, whole, kind, deeper - 1);
    } else if (FsHelpers::hasImageExtension(entry.name)) {
      into.push_back({kind, whole, false});
    }
  }
}

std::string smallPath(const Source& source, const int width, const int height) {
  const std::string chosen = source.book ? Epub::chosenCoverPath(source.path) : std::string();
  const std::string& path = !chosen.empty() && Storage.exists(chosen.c_str()) ? chosen : source.path;
  HalFile file;
  if (!Storage.exists(path.c_str()) || !Storage.openFileForRead("SLEEPPIC", path, file)) return {};
  const std::string key = path + '|' + std::to_string(file.size()) + '|' + std::to_string(file.modificationTime()) + '|' +
                          std::to_string(width) + 'x' + std::to_string(height);
  return std::string(SMALL) + "/" + std::to_string(std::hash<std::string>{}(key)) + ".grey";
}

// The old sleep screen gets a name of its own beside the other pictures. False: it could not, and stays where it is.
bool keepOld() {
  uint8_t head[10];
  {
    HalFile file;
    if (!Storage.exists(PICTURE)) return true;
    if (!Storage.openFileForRead("SLEEPPIC", PICTURE, file)) return false;
    if (file.read(head, sizeof(head)) != sizeof(head)) return true;  // no picture at all
  }
  if ((head[6] | head[7] << 8) == OURS) return true;
  if (!Storage.ensureDirectoryExists("/wallpapers")) return false;
  for (int i = 1; i < 100; ++i) {
    const std::string to = "/wallpapers/Sleep screen before" + (i > 1 ? " " + std::to_string(i) : std::string()) + ".bmp";
    if (!Storage.exists(to.c_str())) return Storage.rename(PICTURE, to.c_str());
  }
  return false;
}

}  // namespace

std::vector<Source> find(const std::vector<RecentBook>& shelf) {
  const unsigned long from = millis();
  std::vector<Source> found;
  if (Storage.exists(PICTURE)) found.push_back({Kind::Now, PICTURE, false});
  for (const auto& book : shelf) found.push_back({Kind::Cover, book.path, true});
  collect(found, "/Covers", Kind::Cover, 1);
  // Of a manga its cover; its pages would bury everything else.
  for (const auto& series : entries("/Manga")) {
    if (!series.folder) continue;
    for (const char* name : {"/cover.jpg", "/cover.jpeg", "/cover.png"}) {
      const std::string cover = "/Manga/" + series.name + name;
      if (!Storage.exists(cover.c_str())) continue;
      found.push_back({Kind::Manga, cover, false});
      break;
    }
  }
  for (const char* folder : {"/wallpapers", "/.sleep", "/sleep"}) collect(found, folder, Kind::Picture, 1);
  // Loose pictures, and those in folders of the owner's own. The others hold what belongs to books and apps.
  static constexpr const char* NOT[] = {"covers", "manga", "wallpapers", "sleep", "screenshots", "books", "libby", "fonts", "xtdata", "xtcache",
                                        "cards", "plugins", "films", "location", "chessplay", "system volume information"};
  for (const auto& entry : entries("/")) {
    const std::string name = lower(entry.name), path = "/" + entry.name;
    if (std::any_of(std::begin(NOT), std::end(NOT), [&](const char* no) { return name == no; })) continue;
    if (entry.folder)
      collect(found, path, Kind::Picture, 1);
    else if (FsHelpers::hasImageExtension(entry.name) && name != "sleep.bmp" && found.size() < MOST_PICTURES)
      found.push_back({Kind::Picture, path, false});
  }
  collect(found, "/screenshots", Kind::Picture, 1);
  LOG_INF("SLEEPPIC", "%u pictures found in %lu ms", static_cast<unsigned>(found.size()), millis() - from);
  return found;
}

greycovers::Cover small(const Source& source, const int width, const int height) {
  // The sleep screen has the same name, size and often date whatever is on it, so it is never taken from the kept ones.
  const bool keeps = source.kind != Kind::Now;
  const std::string path = smallPath(source, width, height);
  if (path.empty()) return nullptr;
  auto made = std::make_shared<manga::Picture>(blank(width, height, 0xFF));
  if (!made->data) return nullptr;
  if (keeps) {
    HalFile file;
    if (Storage.exists(path.c_str()) && Storage.openFileForRead("SLEEPPIC", path, file) && file.size() == made->bytes() &&
        file.read(made->data.get(), made->bytes()) == static_cast<int>(made->bytes()))
      return made;
  }
  manga::Bytes bytes;
  size_t size = 0;
  if (!bytesOf(source, bytes, size)) return nullptr;
  *made = manga::pressCover(bytes.get(), size, width, height);
  if (!made->data) return nullptr;
  HalFile file;
  if (keeps && Storage.ensureDirectoryExists(SMALL) && Storage.openFileForWrite("SLEEPPIC", path, file)) file.write(made->data.get(), made->bytes());
  return made;
}

void tidy(const std::vector<Source>& sources, const int width, const int height) {
  std::vector<std::string> wanted;
  for (const auto& source : sources) wanted.push_back(smallPath(source, width, height));
  for (const auto& entry : entries(SMALL)) {
    const std::string path = std::string(SMALL) + "/" + entry.name;
    if (!entry.folder && std::find(wanted.begin(), wanted.end(), path) == wanted.end()) Storage.remove(path.c_str());
  }
}

greycovers::Cover large(const Source& source, const bool whole, bool& odd) {
  const unsigned long from = millis();
  manga::Bytes bytes;
  size_t size = 0;
  odd = false;
  if (!bytesOf(source, bytes, size)) return nullptr;
  manga::Picture made = ready(bytes.get(), size);
  manga::PictureInfo info;
  if (!made && manga::probePicture(bytes.get(), size, info)) {
    const float shape = static_cast<float>(info.width) * HEIGHT / (static_cast<float>(info.height) * WIDTH);  // 1: like the screen
    odd = shape > 1.06f || shape < 0.94f;
    if (whole && odd) {
      const int width = shape > 1 ? WIDTH : std::max(8, static_cast<int>(WIDTH * shape));
      const int height = shape > 1 ? std::max(8, static_cast<int>(HEIGHT / shape)) : HEIGHT;
      const manga::Picture inside = manga::pressCover(bytes.get(), size, width, height);
      bytes.reset();
      if (inside) made = framed(inside);
    } else {
      made = manga::pressCover(bytes.get(), size, WIDTH, HEIGHT);
    }
  }
  if (!made) {
    LOG_ERR("SLEEPPIC", "Cannot be shown: %s", source.path.c_str());
    return nullptr;
  }
  LOG_INF("SLEEPPIC", "Ready for the screen in %lu ms", millis() - from);
  return std::make_shared<const manga::Picture>(std::move(made));
}

bool use(const manga::Picture& picture) {
  if (!picture || picture.width != WIDTH || picture.height != HEIGHT) return false;
  BmpHeader header;
  createBmpHeader(&header, WIDTH, HEIGHT, BmpRowOrder::TopDown);
  constexpr size_t HEAD = sizeof(header) - sizeof(header.colors);
  header.infoHeader.biBitCount = 2;
  header.infoHeader.biClrUsed = header.infoHeader.biClrImportant = 4;
  header.infoHeader.biSizeImage = picture.bytes();
  header.fileHeader.bfReserved1 = OURS;
  header.fileHeader.bfOffBits = HEAD + sizeof(PALETTE);
  header.fileHeader.bfSize = header.fileHeader.bfOffBits + picture.bytes();
  static_assert(WIDTH % 16 == 0, "a row of the file is as long as one of the picture");
  bool good = false;
  {
    HalFile file;
    good = Storage.openFileForWrite("SLEEPPIC", UNFINISHED, file) && file.write(&header, HEAD) == HEAD &&
           file.write(PALETTE, sizeof(PALETTE)) == sizeof(PALETTE) && file.write(picture.data.get(), picture.bytes()) == picture.bytes();
    if (file.isOpen()) good = file.close() && good;
  }
  good = good && keepOld() && Storage.replaceFile(UNFINISHED, PICTURE);
  if (!good) {
    LOG_ERR("SLEEPPIC", "The sleep screen could not be changed");
    if (Storage.exists(PICTURE) && Storage.exists(UNFINISHED)) Storage.remove(UNFINISHED);
    return false;
  }
  sleepImageChanged(PICTURE);
  return true;
}

}  // namespace sleeppictures
