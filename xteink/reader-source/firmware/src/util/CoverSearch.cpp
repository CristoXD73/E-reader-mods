#include "CoverSearch.h"

#include <ArduinoJson.h>
#include <CoverPress.h>
#include <Epub.h>
#include <HalStorage.h>
#include <Logging.h>
#include <Pictures.h>
#include <SecureHttpClient.h>
#include <esp_heap_caps.h>
#include <freertos/FreeRTOS.h>
#include <freertos/idf_additions.h>
#include <freertos/semphr.h>
#include <freertos/task.h>

#include <algorithm>
#include <cctype>
#include <cstring>
#include <deque>
#include <mutex>
#include <string_view>

#include "manga/Text.h"
#include "network/WifiPowerSaveGuard.h"
#include "util/PluginHttp.h"

namespace coversearch {
namespace {

constexpr size_t MOST_ANSWER = 512 * 1024, MOST_PICTURE = 3 * 1024 * 1024;
constexpr size_t ENOUGH = 36, EACH = 14, FEW = 9;
constexpr uint32_t PATIENCE_MS = 10000;

using Client = freeink::SecureHttpClient;

void prepare(Client& client) {
  client.setTimeout(PATIENCE_MS);
  client.setInsecure();
  client.setFollowRedirects(4);
  client.setUserAgent("CrossPoint-ESP32-" CROSSPOINT_VERSION);
}

bool get(Client& client, const std::string& url, const size_t most, manga::Bytes& bytes, size_t& size,
         const Client::AbortCallback& stop = nullptr) {
  size = 0;
  bytes = manga::takeBytes(most);
  if (!bytes || !client.begin(url)) return false;
  const int status = client.GET([&](const uint8_t* data, const size_t length) {
    if (size + length > most) return false;
    memcpy(bytes.get() + size, data, length);
    size += length;
    return true;
  }, stop);
  return status == 200 && client.responseComplete() && size > 0;
}

// One question to a collection: the connection is of no use to the next one, which is somewhere else.
bool ask(const std::string& url, manga::Bytes& bytes, size_t& size, const std::atomic<bool>& stop) {
  auto client = std::make_unique<Client>();
  prepare(*client);
  const unsigned long from = millis();
  const bool good = get(*client, url, MOST_ANSWER, bytes, size, [&stop] { return stop.load(); });
  LOG_INF("COVER", "%s answered %d in %lu ms; lowest memory %u KB", url.substr(8, url.find('/', 8) - 8).c_str(), client->getStatus(),
          millis() - from, static_cast<unsigned>(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL) / 1024));
  return good;
}

bool getJson(const std::string& url, JsonDocument& doc, const std::atomic<bool>& stop) {
  manga::Bytes bytes;
  size_t size = 0;
  if (!ask(url, bytes, size, stop)) return false;
  return !deserializeJson(doc, bytes.get(), size);
}

// Letters and digits in lower case, one space between words. Other alphabets and accents stay as they are.
std::string plain(const std::string& text) {
  std::string out;
  for (const unsigned char c : text) {
    if (c >= 0x80 || isalnum(c))
      out += static_cast<char>(c < 0x80 ? tolower(c) : c);
    else if (!out.empty() && out.back() != ' ' && c != '\'')
      out += ' ';
  }
  while (!out.empty() && out.back() == ' ') out.pop_back();
  return out;
}

// The title without a subtitle, a series or an edition.
std::string mainTitle(const std::string& title) {
  std::string t = title.substr(0, title.find_first_of(":;([{", 1));
  if (const size_t dash = t.find(" - "); dash != std::string::npos && dash > 2) t.resize(dash);
  return plain(t);
}

void add(std::vector<Found>& found, std::string small, std::string large) {
  if (found.size() >= ENOUGH) return;
  if (std::any_of(found.begin(), found.end(), [&](const Found& f) { return f.large == large; })) return;
  found.push_back({std::move(small), std::move(large)});
}

// The pictures come without TLS: they are public, and its handshake would take longer than the picture.
bool apple(const std::string& title, const std::string& author, const char* country, std::vector<Found>& found,
           const std::atomic<bool>& stop) {
  JsonDocument doc(manga::BigJson::instance());
  const std::string words = author.empty() ? title : title + " " + author;
  if (!getJson("https://itunes.apple.com/search?media=ebook&limit=25&country=" + std::string(country) +
                   "&term=" + pluginhttp::urlEncodeQuery(words), doc, stop))
    return false;
  for (const JsonObjectConst book : doc["results"].as<JsonArrayConst>()) {
    if (plain(book["trackName"] | "").find(title) == std::string::npos) continue;
    const std::string url = book["artworkUrl100"] | "";
    const size_t name = url.rfind('/');
    if (name == std::string::npos || url.compare(0, 8, "https://") != 0) continue;
    const std::string folder = "http://" + url.substr(8, name - 8);
    add(found, folder + "/240x360bb.jpg", folder + "/800x1200bb.jpg");
  }
  return true;
}

void addOpen(std::vector<Found>& found, const long id) {
  if (id <= 0) return;
  const std::string url = "http://covers.openlibrary.org/b/id/" + std::to_string(id);
  add(found, url + "-M.jpg", url + "-L.jpg");
}

bool openLibrary(const std::string& title, const std::string& author, std::vector<Found>& found, std::string& work,
                 const std::atomic<bool>& stop) {
  JsonDocument doc(manga::BigJson::instance());
  std::string url = "https://openlibrary.org/search.json?fields=key,title,cover_i&limit=20&title=" + pluginhttp::urlEncodeQuery(title);
  if (!author.empty()) url += "&author=" + pluginhttp::urlEncodeQuery(author);
  if (!getJson(url, doc, stop)) return false;
  const size_t most = found.size() + EACH;
  for (const JsonObjectConst book : doc["docs"].as<JsonArrayConst>()) {
    if (plain(book["title"] | "").find(title) == std::string::npos) continue;
    if (work.empty()) work = book["key"] | "";
    if (found.size() < most) addOpen(found, book["cover_i"] | 0L);
  }
  return true;
}

// The other editions of the same book.
void openEditions(const std::string& work, std::vector<Found>& found, const std::atomic<bool>& stop) {
  if (work.compare(0, 7, "/works/") != 0) return;
  JsonDocument filter, editions(manga::BigJson::instance());
  filter["entries"][0]["covers"] = true;
  manga::Bytes bytes;
  size_t size = 0;
  if (ask("https://openlibrary.org" + work + "/editions.json?limit=60", bytes, size, stop) &&
      !deserializeJson(editions, bytes.get(), size, DeserializationOption::Filter(filter)))
    for (const JsonObjectConst edition : editions["entries"].as<JsonArrayConst>()) addOpen(found, edition["covers"][0] | 0L);
}

std::string between(const std::string& text, const char* from, const char* to) {
  size_t a = text.find(from);
  if (a == std::string::npos) return {};
  a += strlen(from);
  const size_t b = text.find(to, a);
  return b == std::string::npos ? std::string() : text.substr(a, b - a);
}

// The feed works without a key; the newer service answers "too many requests" to everybody who has none.
bool google(const std::string& title, const std::string& author, std::vector<Found>& found, const std::atomic<bool>& stop) {
  manga::Bytes bytes;
  size_t size = 0;
  std::string words = "intitle:\"" + title + "\"";
  if (!author.empty()) words += " inauthor:\"" + author + "\"";
  if (!ask("https://www.google.com/books/feeds/volumes?max-results=20&q=" + pluginhttp::urlEncodeQuery(words), bytes, size, stop))
    return false;
  const std::string_view all(reinterpret_cast<const char*>(bytes.get()), size);
  const size_t most = found.size() + EACH;
  for (size_t at = all.find("<entry"); at != std::string_view::npos && found.size() < most;) {
    const size_t next = all.find("<entry", at + 6);
    const std::string entry(all.substr(at, next == std::string_view::npos ? next : next - at));
    at = next;
    if (plain(between(entry, "<title type='text'>", "</title>")).find(title) == std::string::npos) continue;
    if (entry.find("printsec=frontcover") == std::string::npos) continue;  // it has no picture
    const std::string id = between(entry, "books/content?id=", "&amp;");
    if (id.empty() || id.size() > 20) continue;
    const std::string url = "http://books.google.com/books/publisher/content/images/frontcover/" + id;
    add(found, url + "?fife=w220-h330", url + "?fife=w800-h1200");
  }
  return true;
}

bool readFile(const std::string& path, manga::Bytes& bytes, size_t& size) {
  HalFile file;
  if (!Storage.openFileForRead("COVER", path, file)) return false;
  size = file.size();
  if (size == 0 || size > MOST_PICTURE) return false;
  bytes = manga::takeBytes(size);
  return bytes && file.read(bytes.get(), size) == static_cast<int>(size);
}

}  // namespace

std::vector<Found> own(const std::string& bookPath) {
  std::vector<Found> found;
  const std::string name = bookPath.substr(bookPath.rfind('/') + 1);
  const std::string path = "/Covers/" + name.substr(0, name.rfind('.'));
  if (!Storage.exists(path.c_str())) return found;
  HalFile folder = Storage.open(path.c_str());
  if (!folder || !folder.isDirectory()) return found;
  char file[256];
  for (HalFile entry = folder.openNextFile(); entry && found.size() < EACH; entry = folder.openNextFile()) {
    entry.getName(file, sizeof(file));
    if (file[0] == '.' || entry.isDirectory()) continue;
    const std::string picture = path + "/" + file;
    const std::string kind = plain(picture.substr(picture.rfind('.') + 1));
    if (kind == "jpg" || kind == "jpeg") found.push_back({picture, picture});
  }
  std::sort(found.begin(), found.end(), [](const Found& a, const Found& b) { return a.small < b.small; });
  return found;
}

bool find(const std::string& title, const std::string& author, const More& more, const std::atomic<bool>& stop) {
  const WifiPowerSaveGuard awake;
  const Room room;
  std::vector<Found> found;
  size_t told = 0;
  const auto tell = [&] {
    if (found.size() > told) more(std::vector<Found>(found.begin() + told, found.end()));
    told = found.size();
  };
  const std::string name = mainTitle(title);
  if (name.empty()) return true;
  // The first of several authors; more words than that find less.
  const std::string who = plain(author.substr(0, author.find_first_of(";&")));
  bool answered = false;
  std::string work;
  // First names are often wrong or written another way ("Stephen Jay Gould" for Steven Gould), so the last name is
  // tried when there are few; without any author only when there is nothing at all.
  std::vector<std::string> authors{who};
  if (const size_t space = who.rfind(' '); space != std::string::npos && who.size() - space > 3) authors.push_back(who.substr(space + 1));
  if (!who.empty()) authors.emplace_back();
  for (const std::string& by : authors) {
    if (found.size() >= FEW || (by.empty() && !found.empty())) break;
    // Google first: its pictures come in a tenth of a second, those of the Open Library in one or two.
    answered |= google(name, by, found, stop);
    tell();
    if (stop) return answered;
    answered |= openLibrary(name, by, found, work, stop);
    tell();
    if (stop) return answered;
    answered |= apple(name, by, "US", found, stop);
    if (!stop && found.size() < FEW) answered |= apple(name, by, "DE", found, stop);
    tell();
    if (stop) return answered;
  }
  if (found.size() < ENOUGH) openEditions(work, found, stop);
  tell();
  LOG_INF("COVER", "%u covers found", static_cast<unsigned>(found.size()));
  return answered;
}

bool rightAuthor(const std::string& title, const std::string& author, std::string& right, const std::atomic<bool>& stop) {
  right.clear();
  const std::string name = mainTitle(title), who = plain(author);
  const size_t space = who.rfind(' ');
  // Several authors, or a name of one word: nothing to be sure about.
  if (name.empty() || space == std::string::npos || author.find_first_of(";&,") != std::string::npos) return true;
  const std::string last = who.substr(space + 1);
  const auto lastOf = [](const std::string& n) { return n.substr(n.rfind(' ') + 1); };
  // "J R R Tolkien" and "Philip K Dick" are the same people as "John Ronald Reuel Tolkien" and "Philip Dick".
  const auto same = [](const std::string& a, const std::string& b) {
    const std::string x = a.substr(0, a.find(' ')), y = b.substr(0, b.find(' '));
    return x == y || (x[0] == y[0] && (x.size() == 1 || y.size() == 1));
  };
  const WifiPowerSaveGuard awake;
  const Room room;
  JsonDocument doc(manga::BigJson::instance());
  if (!getJson("https://openlibrary.org/search.json?fields=title,author_name,edition_count&limit=50&title=" +
                   pluginhttp::urlEncodeQuery(name) + "&author=" + pluginhttp::urlEncodeQuery(last), doc, stop))
    return false;
  std::string found, foundPlain;
  for (const JsonObjectConst book : doc["docs"].as<JsonArrayConst>()) {
    if (mainTitle(book["title"] | "") != name) continue;
    for (const JsonVariantConst person : book["author_name"].as<JsonArrayConst>()) {
      const std::string shown = person | "", other = plain(shown);
      if (other.find(' ') == std::string::npos || lastOf(other) != last) continue;
      if (same(other, who)) return true;  // it is right as it is
      if ((book["edition_count"] | 0) < 2) continue;
      if (!found.empty() && !same(other, foundPlain)) return true;  // two of them: not sure
      if (found.empty()) {
        found = shown;
        foundPlain = other;
      }
    }
  }
  right = found;
  LOG_INF("COVER", "Author of %s: %s", name.c_str(), right.empty() ? "kept" : right.c_str());
  return true;
}

namespace {
std::mutex roomGuard;
int rooms = 0;
}  // namespace

Room::Room() {
  std::lock_guard<std::mutex> lock(roomGuard);
  if (rooms++ == 0) heap_caps_malloc_extmem_enable(256);
}

Room::~Room() {
  std::lock_guard<std::mutex> lock(roomGuard);
  if (--rooms == 0) heap_caps_malloc_extmem_enable(CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL);
}

namespace {

using Ended = std::shared_ptr<std::atomic<bool>>;

// The tasks that get the pictures. They are made once and sleep when there is nothing to do: their stacks are in the
// large memory, where they cost nothing that is scarce, and ending such a task crashed the reader (vTaskDeleteWithCaps).
struct Pool {
  std::mutex guard;
  std::deque<std::pair<Loader::JobPtr, Ended>> jobs;
  std::mutex pressing;  // one picture at a time is taken apart; the others are on their way meanwhile
  SemaphoreHandle_t news = xSemaphoreCreateCounting(64, 0);
  int tasks = 0;
};
Pool& pool() {
  static Pool* const p = new Pool;
  return *p;
}

void loadOne(Client& client, Loader::Job& job, const Ended& ended) {
  manga::Bytes bytes = std::move(job.bytes);
  size_t size = job.size;
  manga::PictureInfo info;
  const unsigned long from = millis();
  // What stands in for a cover that is missing is no JPEG, or only a point. The square ones belong to audiobooks.
  if ((bytes || get(client, job.url, MOST_PICTURE / 4, bytes, size, [&ended] { return ended->load(); })) && !*ended &&
      manga::probePicture(bytes.get(), size, info) && info.kind == manga::PictureInfo::Kind::Jpeg && info.width >= 80 &&
      info.height >= 100 && (job.url[0] == '/' || (info.width * 100 < info.height * 85 && info.width * 100 > info.height * 50))) {
    const unsigned long got = millis();
    std::lock_guard<std::mutex> lock(pool().pressing);
    if (!*ended) job.picture = manga::pressCover(bytes.get(), size, job.width, job.height);
    LOG_DBG("COVER", "%u KB, %dx%d in %lu ms, pressed after %lu: %s", static_cast<unsigned>(size / 1024), info.width, info.height,
            got - from, millis() - got, job.url.substr(0, 40).c_str());
  } else {
    LOG_DBG("COVER", "None after %lu ms (%d): %s", millis() - from, client.getStatus(), job.url.substr(0, 60).c_str());
  }
}

void loaderTask(void*) {
  std::unique_ptr<Client> client;
  std::unique_ptr<Room> room;
  for (;;) {
    // The connection is kept for a moment, and nothing at all while the tasks sleep.
    if (xSemaphoreTake(pool().news, client ? pdMS_TO_TICKS(1500) : portMAX_DELAY) != pdTRUE) {
      client.reset();
      room.reset();
      continue;
    }
    std::pair<Loader::JobPtr, Ended> next;
    {
      std::lock_guard<std::mutex> lock(pool().guard);
      if (pool().jobs.empty()) continue;
      next = std::move(pool().jobs.front());
      pool().jobs.pop_front();
    }
    if (!*next.second) {
      if (!room) room = std::make_unique<Room>();
      if (!client) {
        client = std::make_unique<Client>();
        prepare(*client);
      }
      loadOne(*client, *next.first, next.second);
    }
    next.first->done = true;
  }
}

}  // namespace

Loader::Loader() : ended(std::make_shared<std::atomic<bool>>(false)) {
  // Nothing in these tasks writes to the flash, so their stacks can be in the large memory.
  for (int& i = pool().tasks; i < AT_ONCE; ++i)
    if (xTaskCreateWithCaps(&loaderTask, "covers", 12288, nullptr, 1, nullptr, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) != pdPASS) {
      LOG_ERR("COVER", "No memory for a loader");
      break;
    }
}

Loader::~Loader() { *ended = true; }

Loader::JobPtr Loader::get(const std::string& url, const int width, const int height) {
  auto job = std::make_shared<Job>();
  job->url = url;
  job->width = width;
  job->height = height;
  if (pool().tasks == 0 || (url[0] == '/' && !readFile(url, job->bytes, job->size))) {
    job->done = true;
    return job;
  }
  {
    std::lock_guard<std::mutex> lock(pool().guard);
    pool().jobs.emplace_back(job, ended);
  }
  xSemaphoreGive(pool().news);
  return job;
}

bool keep(const Found& found, const std::string& bookPath) {
  const std::string path = Epub::chosenCoverPath(bookPath), fresh = path + ".new";
  Storage.ensureDirectoryExists("/.crosspoint/covers");
  const WifiPowerSaveGuard awake;
  const Room room;
  auto client = std::make_unique<Client>();
  prepare(*client);
  for (const std::string* url : {&found.large, &found.small}) {
    manga::Bytes bytes;
    size_t size = 0;
    manga::PictureInfo info;
    // The sleep screen is made from it too, and wants a JPEG.
    if (!((*url)[0] == '/' ? readFile(*url, bytes, size) : get(*client, *url, MOST_PICTURE, bytes, size)) || !manga::probePicture(bytes.get(), size, info) ||
        info.kind != manga::PictureInfo::Kind::Jpeg || !manga::pressCover(bytes.get(), size, 60, 90))
      continue;
    HalFile file;
    if (!Storage.openFileForWrite("COVER", fresh, file) || file.write(bytes.get(), size) != size) return false;
    file.close();
    if (!Storage.replaceFile(fresh.c_str(), path.c_str())) return false;
    LOG_INF("COVER", "%dx%d kept, %u KB", info.width, info.height, static_cast<unsigned>(size / 1024));
    return true;
  }
  return false;
}

}  // namespace coversearch
