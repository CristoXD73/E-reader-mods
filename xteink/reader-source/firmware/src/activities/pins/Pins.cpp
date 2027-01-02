#include "Pins.h"

#include <CoverPress.h>
#include <HalStorage.h>
#include <Logging.h>
#include <Pictures.h>

#include <algorithm>
#include <cstring>

#include "manga/MangaStore.h"
#include "network/HttpDownloader.h"

namespace pins {
namespace {

constexpr char LIST[] = "/.crosspoint/pinterest.txt";
constexpr char PLACE[] = "/.crosspoint/pins";
constexpr char OWN[] = "/wallpapers";
constexpr size_t MOST_FEED = 512 * 1024, MOST_PICTURE = 1024 * 1024, MOST_FILES = 300;

std::string fileOf(const std::string& address, const char* ending) { return std::string(PLACE) + "/" + manga::hashOf(address) + ending; }

std::string trimmed(const std::string& text) {
  const size_t from = text.find_first_not_of(" \t\r\n"), to = text.find_last_not_of(" \t\r\n");
  return from == std::string::npos ? "" : text.substr(from, to - from + 1);
}

bool fetch(const std::string& url, const size_t most, std::string& out) {
  out.clear();
  return HttpDownloader::fetchUrl(url, [&](const uint8_t* data, const size_t length) {
    if (out.size() + length > most) return false;
    out.append(reinterpret_cast<const char*>(data), length);
    return true;
  });
}

// The same picture in another size.
std::string inSize(const std::string& picture, const char* size) {
  const size_t from = picture.find("pinimg.com/");
  const size_t begin = from + 11, end = from == std::string::npos ? from : picture.find('/', begin);
  return end == std::string::npos ? picture : picture.substr(0, begin) + size + picture.substr(end);
}

bool write(const std::string& path, const void* data, const size_t size) {
  HalFile file;
  return Storage.ensureDirectoryExists(PLACE) && Storage.openFileForWrite("PINS", path, file) &&
         file.write(static_cast<const uint8_t*>(data), size) == size;
}

// Pictures of boards that were looked at long ago make room. They come again when they are wanted.
void tidy(const std::vector<Pin>& wanted) {
  std::vector<std::string> old;
  size_t count = 0;
  {
    HalFile folder = Storage.open(PLACE);
    if (!folder || !folder.isDirectory()) return;
    std::vector<std::string> marks;
    for (const auto& pin : wanted) marks.push_back(manga::hashOf(pin.picture));
    char name[80];
    for (HalFile file = folder.openNextFile(); file; file = folder.openNextFile()) {
      file.getName(name, sizeof(name));
      if (strstr(name, ".xml")) continue;
      ++count;
      if (std::none_of(marks.begin(), marks.end(), [&](const std::string& mark) { return strncmp(name, mark.c_str(), mark.size()) == 0; }))
        old.push_back(std::string(PLACE) + "/" + name);
    }
  }
  if (count <= MOST_FILES) return;
  for (const auto& path : old) Storage.remove(path.c_str());
  LOG_INF("PINS", "%u old pictures taken away", static_cast<unsigned>(old.size()));
}

std::string ownPath(const Pin& pin) {
  std::string name;
  for (const char c : pin.title) {
    if (name.size() >= 40) break;
    if (isalnum(static_cast<unsigned char>(c)) || c == ' ' || c == '-') name += c;
  }
  if (name.size() >= 40) name.resize(std::min(name.rfind(' '), name.size()));  // no half words
  name = trimmed(name);
  return std::string(OWN) + "/" + (name.empty() ? "Pin" : name) + " " + manga::hashOf(pin.picture).substr(0, 6) + ".jpg";
}

}  // namespace

std::vector<Board> boards() {
  std::vector<Board> all;
  std::string text;
  if (!Storage.exists(LIST) || !Storage.readFileToString("PINS", LIST, 32 * 1024, text)) return all;
  for (size_t at = 0; at < text.size() && all.size() < 100;) {
    const size_t end = std::min(text.find('\n', at), text.size());
    const std::string line = trimmed(text.substr(at, end - at));
    at = end + 1;
    const size_t tab = line.find('\t');
    const std::string feed = feedOf(line.substr(0, tab));
    if (feed.empty() || std::any_of(all.begin(), all.end(), [&](const Board& b) { return b.feed == feed; })) continue;
    const std::string name = tab == std::string::npos ? "" : trimmed(line.substr(tab + 1));
    all.push_back({feed, name.empty() ? nameOf(feed) : name});
  }
  return all;
}

namespace {
bool keep(const std::vector<Board>& all) {
  std::string text;
  for (const auto& board : all) text += board.feed + "\t" + board.name + "\n";
  return Storage.writeFile(LIST, String(text.c_str()));
}
}  // namespace

bool add(const Board& board) {
  auto all = boards();
  if (std::any_of(all.begin(), all.end(), [&](const Board& b) { return b.feed == board.feed; })) return true;
  all.push_back(board);
  return keep(all);
}

void drop(const std::string& feed) {
  auto all = boards();
  all.erase(std::remove_if(all.begin(), all.end(), [&](const Board& b) { return b.feed == feed; }), all.end());
  keep(all);
}

std::vector<Pin> kept(const std::string& feed) {
  const std::string path = fileOf(feed, ".xml");
  std::string xml;
  if (!Storage.exists(path.c_str()) || !Storage.readFileToString("PINS", path, MOST_FEED, xml)) return {};
  return parse(xml);
}

bool load(const std::string& feed, std::vector<Pin>& out, std::string& why) {
  std::string xml;
  if (!fetch(feed, MOST_FEED, xml)) {
    const int status = HttpDownloader::lastStatus();
    LOG_ERR("PINS", "The feed did not come, status %d", status);
    why = status == 404 ? "There is no public board or profile with this name." : status == 403 || status == 429 ? "Pinterest does not answer the reader right now." : "Pinterest did not answer.";
    return false;
  }
  out = parse(xml);
  if (out.empty()) {
    why = "There are no public pins here.";
    return false;
  }
  write(fileOf(feed, ".xml"), xml.data(), xml.size());
  tidy(out);
  LOG_INF("PINS", "%u pins", static_cast<unsigned>(out.size()));
  return true;
}

greycovers::Cover small(const Pin& pin, const int width, const int height, const std::atomic<bool>& stop) {
  const std::string path = fileOf(pin.picture, ".grey");
  auto made = std::make_shared<manga::Picture>();
  made->width = width;
  made->height = height;
  made->rowBytes = (static_cast<size_t>(width) + 3) / 4;
  {
    HalFile file;
    if (Storage.exists(path.c_str()) && Storage.openFileForRead("PINS", path, file) && file.size() == made->bytes()) {
      made->data = manga::takeBytes(made->bytes());
      if (made->data && file.read(made->data.get(), made->bytes()) == static_cast<int>(made->bytes())) return made;
    }
  }
  manga::Bytes bytes = manga::takeBytes(MOST_PICTURE);
  size_t size = 0;
  if (!bytes || !HttpDownloader::fetchUrl(pin.picture, [&](const uint8_t* data, const size_t length) {
        if (stop || size + length > MOST_PICTURE) return false;
        memcpy(bytes.get() + size, data, length);
        size += length;
        return true;
      }))
    return nullptr;
  *made = manga::pressCover(bytes.get(), size, width, height);
  if (!made->data) return nullptr;
  write(path, made->data.get(), made->bytes());
  return made;
}

std::string large(const Pin& pin) {
  const std::string path = fileOf(pin.picture, ".jpg");
  if (Storage.exists(path.c_str())) return path;
  if (!Storage.ensureDirectoryExists(PLACE)) return "";
  const std::string fresh = path + ".new";
  for (const char* size : {"736x", "474x"}) {
    if (HttpDownloader::downloadToFile(inSize(pin.picture, size), fresh) == HttpDownloader::OK && Storage.replaceFile(fresh.c_str(), path.c_str())) return path;
    if (Storage.exists(fresh.c_str())) Storage.remove(fresh.c_str());
  }
  LOG_ERR("PINS", "The picture did not come, status %d", HttpDownloader::lastStatus());
  return "";
}

bool saved(const Pin& pin) { return Storage.exists(ownPath(pin).c_str()); }

bool save(const Pin& pin) {
  const std::string from = large(pin), to = ownPath(pin), fresh = to + ".new";
  if (from.empty() || !Storage.ensureDirectoryExists(OWN)) return false;
  bool good = false;
  {
    HalFile in, out;
    const manga::Bytes part = manga::takeBytes(8192);
    if (!part || !Storage.openFileForRead("PINS", from, in) || !Storage.openFileForWrite("PINS", fresh, out)) return false;
    size_t left = in.size();
    good = left > 0;
    while (good && left > 0) {
      const size_t now = std::min<size_t>(left, 8192);
      good = in.read(part.get(), now) == static_cast<int>(now) && out.write(part.get(), now) == now;
      left -= now;
    }
    if (out.isOpen()) good = out.close() && good;
  }
  good = good && Storage.replaceFile(fresh.c_str(), to.c_str());
  if (!good && Storage.exists(fresh.c_str())) Storage.remove(fresh.c_str());
  LOG_INF("PINS", "%s %s", good ? "Saved" : "Not saved", to.c_str());
  return good;
}

}  // namespace pins
