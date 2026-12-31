#include "MangaWorker.h"

#include <ArduinoJson.h>
#include <HalMemory.h>
#include <HalStorage.h>
#include <Logging.h>
#include <PageFiles.h>
#include <Pictures.h>
#include <PreparePage.h>
#include <WiFi.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <algorithm>
#include <cstring>
#include <deque>
#include <mutex>

#include "MangaCatalogs.h"
#include "network/HttpDownloader.h"

namespace manga::worker {
namespace {

constexpr char CACHE[] = "/.crosspoint/manga";
constexpr char QUEUE[] = "/Manga/.data/downloads.json";
constexpr uint32_t STACK = 12288;  // 7 KB were used at most
constexpr int TRIES = 3;
constexpr uint32_t RETRY_MS = 4000;

struct Job {
  TicketPtr ticket;
  std::function<bool(Ticket&)> work;
};

// All of this is guarded by the mutex.
std::mutex guard;
std::deque<Job> jobs;
std::vector<Download> queue;
bool queueLoaded = false;
bool running = false;
std::string dropped;  // the chapter that was cancelled while it was being downloaded

std::atomic<uint32_t> moved{0};
std::atomic<bool> fetching{false};
std::atomic<bool> held{false};
std::atomic<bool> stepping{false};
int failedInRow = 0;  // the worker's own

std::string idOf(const Series& series, const Chapter& chapter) { return series.key() + "\n" + chapter.key; }

void saveQueue() {
  JsonDocument doc(BigJson::instance());
  {
    std::lock_guard<std::mutex> lock(guard);
    const JsonArray all = doc.to<JsonArray>();
    for (const auto& d : queue) {
      const JsonObject to = all.add<JsonObject>();
      to["path"] = d.series.path;
      to["name"] = d.series.name;
      to["catalog"] = d.series.catalog;
      to["id"] = d.series.id;
      to["key"] = d.chapter.key;
      to["chapter"] = d.chapter.name;
      to["data"] = d.chapter.data;
    }
  }
  if (doc.as<JsonArrayConst>().size() == 0) {
    if (Storage.exists(QUEUE)) Storage.remove(QUEUE);
    return;
  }
  String text;
  serializeJson(doc, text);
  if (!Storage.writeFile(QUEUE, text)) LOG_ERR("MANGA", "Cannot remember the downloads");
}

void loadQueue() {
  static std::mutex loading;  // nobody may see the list before it is whole
  std::lock_guard<std::mutex> one(loading);
  {
    std::lock_guard<std::mutex> lock(guard);
    if (queueLoaded) return;
    queueLoaded = true;
  }
  // Not readFile(): it refuses more than 50000 bytes, and a long list has more. The .bak is there when a write was cut off.
  const std::string from = Storage.exists(QUEUE) ? QUEUE : std::string(QUEUE) + ".bak";
  if (!Storage.exists(from.c_str())) return;
  std::string text;
  if (!Storage.readFileToString("MANGA", from, 2 * 1024 * 1024, text)) {
    LOG_ERR("MANGA", "The list of downloads cannot be read now");
    std::lock_guard<std::mutex> lock(guard);
    queueLoaded = false;  // tried again later
    return;
  }
  JsonDocument doc(BigJson::instance());
  if (deserializeJson(doc, text)) {
    LOG_ERR("MANGA", "The list of downloads is damaged");
    return;
  }
  std::lock_guard<std::mutex> lock(guard);
  for (const JsonObjectConst from : doc.as<JsonArrayConst>()) {
    Download d;
    d.series.path = from["path"] | "";
    d.series.name = from["name"] | "";
    d.series.catalog = from["catalog"] | "";
    d.series.id = from["id"] | "";
    d.chapter.key = from["key"] | "";
    d.chapter.name = from["chapter"] | "";
    d.chapter.data = from["data"] | "";
    if (d.series.id.empty()) continue;
    if (queue.empty()) d.pages = pageCount(d.series, d.chapter);  // the others are not begun; looking takes long
    queue.push_back(std::move(d));
  }
}

const char* endingFor(const std::string& url) {
  const std::string path = url.substr(0, url.find('?'));
  for (const char* end : {".png", ".gif", ".bmp"})
    if (path.size() > 4 && path.compare(path.size() - 4, 4, end) == 0) return end;
  return ".jpg";
}

std::string pageName(const std::string& folder, const int page, const char* ending) {
  char name[16];
  snprintf(name, sizeof(name), "/%03d%s", page + 1, ending);
  return folder + name;
}

bool looksRight(const std::string& path) {
  HalFile file;
  if (!Storage.openFileForRead("MANGA", path, file)) return false;
  const size_t size = std::min<size_t>(file.size(), 64 * 1024);
  Bytes head = takeBytes(size);
  PictureInfo info;
  return head && file.read(head.get(), size) == static_cast<int>(size) && probePicture(head.get(), size, info) &&
         info.kind != PictureInfo::Kind::Webp;
}

// One page into the cache, unless it is there. Page -1: only find out which pages there are. Runs on the worker's task.
bool fetchPage(const Series& series, const Chapter& chapter, const int page) {
  const std::string folder = cacheFolder(series, chapter);
  if (page >= 0 && !pageFile(folder, page).empty()) return true;
  Storage.ensureDirectoryExists(CACHE);
  Storage.ensureDirectoryExists(folder.substr(0, folder.rfind('/')).c_str());
  Storage.ensureDirectoryExists(folder.c_str());
  if (pageCount(series, chapter) == 0 && !fetchPageList(series, chapter, folder)) return false;
  if (page < 0) return true;
  PageAddress address;
  if (!fetchPageAddress(series, chapter, page, address)) return false;
  const std::string path = pageName(folder, page, endingFor(address.url));
  const std::string fresh = path + ".new";
  if (!address.note.empty()) Storage.writeFile(pageName(folder, page, ".txt").c_str(), String(address.note.c_str()));
  const auto result = HttpDownloader::downloadToFile(address.url, fresh, nullptr, nullptr, "", "", {{"Referer", address.referer}});
  if (result == HttpDownloader::OK && looksRight(fresh) && Storage.replaceFile(fresh.c_str(), path.c_str())) return true;
  if (Storage.exists(fresh.c_str())) Storage.remove(fresh.c_str());
  if (HttpDownloader::lastStatus() == 404) {
    // Gone for good, or never there: an empty page takes its place, so that the others can be read.
    static constexpr uint8_t EMPTY[] = {'B', 'M', 66, 0, 0, 0, 0, 0, 0, 0, 62, 0, 0, 0, 40, 0, 0, 0, 8, 0, 0, 0,
                                        1, 0, 0, 0, 1, 0, 1, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0,
                                        0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 255, 255, 255, 0, 0xFF, 0, 0, 0};
    HalFile file;
    return Storage.openFileForWrite("MANGA", pageName(folder, page, ".bmp"), file) &&
           file.write(EMPTY, sizeof(EMPTY)) == sizeof(EMPTY);
  }
  LOG_ERR("MANGA", "Page %d of %s did not come (%d, status %d)", page + 1, chapter.name.c_str(), result,
          HttpDownloader::lastStatus());
  return false;
}

// The next page of the first download that can go on. False: nothing to do now.
bool downloadStep(uint32_t& waitMs) {
  static int tries = 0;
  waitMs = 0;
  Download d;
  {
    std::lock_guard<std::mutex> lock(guard);
    const auto it = std::find_if(queue.begin(), queue.end(), [](const Download& q) { return q.state != Download::State::Failed; });
    if (it == queue.end() || !online()) {
      if (it != queue.end()) it->state = Download::State::Waiting;
      fetching = false;
      return false;
    }
    if (it->state != Download::State::Running) ++moved;
    it->state = Download::State::Running;
    dropped.clear();
    d = *it;
  }
  fetching = true;
  const std::string id = idOf(d.series, d.chapter);
  const std::string folder = cacheFolder(d.series, d.chapter);
  if (d.pages == 0 && fetchPage(d.series, d.chapter, -1)) d.pages = pageCount(d.series, d.chapter);
  while (d.got < d.pages && !pageFile(folder, d.got).empty()) ++d.got;
  bool finished = d.pages > 0 && d.got >= d.pages, failed = false;
  if (!finished) {
    if (d.pages > 0 && fetchPage(d.series, d.chapter, d.got)) {
      tries = 0;
      ++d.got;
      finished = d.got >= d.pages;
    } else if (++tries < TRIES) {
      waitMs = RETRY_MS;
    } else {
      tries = 0;
      failed = online();  // without a network it just waits
    }
  }
  bool gone;
  {
    std::lock_guard<std::mutex> lock(guard);
    gone = dropped == id;
  }
  if (finished && !gone) {
    // Whole chapters only ever appear under /Manga.
    const std::string place = MangaStore::chapterFolder(d.series, d.chapter);
    if (const std::string list = folder + PAGE_LIST; Storage.exists(list.c_str())) Storage.remove(list.c_str());
    Storage.ensureDirectoryExists(ROOT);
    Storage.ensureDirectoryExists(d.series.path.c_str());
    if (!Storage.exists(place.c_str()) && !Storage.rename(folder.c_str(), place.c_str())) {
      LOG_ERR("MANGA", "Cannot move %s into place", d.chapter.name.c_str());
      finished = false;
      failed = true;
    } else {
      LOG_INF("MANGA", "Downloaded %s, %d pages", d.chapter.name.c_str(), d.pages);
    }
  }
  bool ended = false;
  {
    std::lock_guard<std::mutex> lock(guard);
    const auto it = std::find_if(queue.begin(), queue.end(), [&](const Download& q) { return idOf(q.series, q.chapter) == id; });
    if (it != queue.end()) {
      it->got = d.got;
      it->pages = d.pages;
      if (failed) it->state = Download::State::Failed;
      // A website that is down: hundreds of chapters need not find that out one by one.
      failedInRow = failed ? failedInRow + 1 : tries == 0 ? 0 : failedInRow;
      if (failedInRow >= 3) {
        failedInRow = 0;
        LOG_ERR("MANGA", "The downloads rest for a while");
        for (auto& q : queue) q.state = Download::State::Failed;
      }
      if (finished) {
        queue.erase(it);
        ended = true;
      }
    }
  }
  if (gone) Storage.removeDir(folder.c_str());
  if (ended) saveQueue();
  ++moved;
  return true;
}

void workerTask(void*) {
  loadQueue();
  uint32_t idleSince = millis();
  uint32_t nextTry = 0;
  for (;;) {
    Job job;
    {
      std::lock_guard<std::mutex> lock(guard);
      if (!jobs.empty()) {
        job = std::move(jobs.front());
        jobs.pop_front();
      }
    }
    if (job.work) {
      HttpDownloader::dropConnections();
      job.ticket->good = !job.ticket->stop && job.work(*job.ticket);
      job.ticket->done = true;
      idleSince = millis();
#ifndef SIMULATOR
      LOG_INF("MANGA", "Work done, free %u, lowest %u, stack left %u", static_cast<unsigned>(ESP.getFreeHeap()),
              static_cast<unsigned>(ESP.getMinFreeHeap()), static_cast<unsigned>(uxTaskGetStackHighWaterMark(nullptr)));
#endif
      continue;
    }
    uint32_t waitMs = 0;
    stepping = true;  // before looking at held: whoever holds waits for this to end
    if (!held && static_cast<int32_t>(millis() - nextTry) >= 0) {
      HttpDownloader::keepConnections();
      if (downloadStep(waitMs)) {
        nextTry = millis() + waitMs;
        idleSince = millis();
        // Open connections cost memory, and books and pages need it more.
        if (HalMemory::getInternalHeap().freeBytes < 40000) HttpDownloader::dropConnections();
        stepping = false;
        continue;
      }
    }
    if (held || !fetching) HttpDownloader::dropConnections();
    stepping = false;
    // Its stack is worth having back when nothing was asked for a while.
    if (millis() - idleSince > 15000) {
      std::lock_guard<std::mutex> lock(guard);
      if (jobs.empty()) {
        running = false;
        fetching = false;
        break;
      }
    }
    vTaskDelay(pdMS_TO_TICKS(40));
  }
  HttpDownloader::dropConnections();
  vTaskDelete(nullptr);
}

void wake() {
  {
    std::lock_guard<std::mutex> lock(guard);
    if (running) return;
    running = true;
  }
  if (xTaskCreate(workerTask, "Manga", STACK, nullptr, 1, nullptr) == pdPASS) return;
  LOG_ERR("MANGA", "No memory for the worker");
  std::lock_guard<std::mutex> lock(guard);
  running = false;
  for (auto& job : jobs) job.ticket->done = true;
  jobs.clear();
}

}  // namespace

bool online() { return WiFi.status() == WL_CONNECTED; }

TicketPtr ask(std::function<bool(Ticket&)> work) {
  auto ticket = std::make_shared<Ticket>();
  {
    std::lock_guard<std::mutex> lock(guard);
    jobs.push_back({ticket, std::move(work)});
  }
  wake();
  return ticket;
}

TicketPtr getPage(const Series& series, const Chapter& chapter, const int page) {
  return ask([series, chapter, page](Ticket&) { return fetchPage(series, chapter, page); });
}

TicketPtr getPages(const Series& series, const Chapter& chapter, const int from, const int count) {
  return ask([series, chapter, from, count](Ticket& ticket) {
    for (int page = from; page < from + count && !ticket.stop; ++page)
      if (!fetchPage(series, chapter, page)) return false;
    return true;
  });
}

std::string cacheFolder(const Series& series, const Chapter& chapter) {
  return std::string(CACHE) + "/" + series.mark() + "/" + hashOf(chapter.key + "\n" + chapter.data);
}

std::string pageFile(const std::string& folder, const int page) {
  for (const char* ending : {".jpg", ".png", ".gif", ".bmp"}) {
    std::string path = pageName(folder, page, ending);
    if (Storage.exists(path.c_str())) return path;
  }
  return "";
}

std::string pageNote(const std::string& folder, const int page) {
  const std::string path = pageName(folder, page, ".txt");
  std::string text;
  if (Storage.exists(path.c_str())) Storage.readFileToString("MANGA", path, 4096, text);
  return text;
}

void tidyCache(const Series& series, const std::vector<std::string>& keep) {
  const std::string folder = std::string(CACHE) + "/" + series.mark();
  HalFile dir = Storage.open(folder.c_str());
  if (!dir || !dir.isDirectory()) return;
  std::vector<std::string> old;
  char name[64];
  for (HalFile file = dir.openNextFile(); file; file = dir.openNextFile()) {
    file.getName(name, sizeof(name));
    const std::string path = folder + "/" + name;
    if (std::find(keep.begin(), keep.end(), path) == keep.end()) old.push_back(path);
  }
  dir.close();
  for (const auto& d : downloads()) {
    const std::string wanted = cacheFolder(d.series, d.chapter);
    old.erase(std::remove(old.begin(), old.end(), wanted), old.end());
  }
  for (const auto& path : old) Storage.removeDir(path.c_str());
}

void clearCache() {
  if (Storage.exists(CACHE)) Storage.removeDir(CACHE);
}

TicketPtr makeCover(const Series& series) {
  return ask([series](Ticket&) {
    Bytes bytes;
    size_t size = 0;
    Wish wish;
    if (series.catalog.empty()) {
      // A picture called cover, or the first page of the first chapter.
      PageFiles files;
      if (!isArchiveName(series.path)) {
        for (const char* name : {"/cover.jpg", "/cover.jpeg", "/cover.png"}) {
          HalFile file;
          const std::string path = series.path + name;
          if (!Storage.exists(path.c_str()) || !Storage.openFileForRead("MANGA", path, file)) continue;
          size = std::min<size_t>(file.size(), PageFiles::MOST_BYTES);
          bytes = takeBytes(size);
          if (bytes && file.read(bytes.get(), size) != static_cast<int>(size)) bytes.reset();
          break;
        }
      }
      if (!bytes) {
        const auto chapters = MANGA.chapters(series);
        if (!chapters.empty() && files.open(chapters.front().path)) bytes = files.read(0, size);
      }
      wish.cutAt = 0;  // the jacket of a manga opens to the right: its front is on the left
    } else {
      std::string url;
      if (!online() || !fetchCoverUrl(series, url)) return false;
      std::string answer;
      if (!HttpDownloader::fetchUrl(url, [&](const uint8_t* data, const size_t length) {
            if (answer.size() + length > 2 * 1024 * 1024) return false;
            answer.append(reinterpret_cast<const char*>(data), length);
            return true;
          }, "", "", {{"Referer", series.id}}))
        return false;
      size = answer.size();
      bytes = takeBytes(size);
      if (bytes) memcpy(bytes.get(), answer.data(), size);
    }
    if (!bytes) return false;
    wish.screen = {COVER_WIDTH, COVER_HEIGHT};
    wish.fill = wish.inkOnly = true;
    const Picture cover = preparePage(bytes.get(), size, wish);
    HalFile file;
    return cover && Storage.openFileForWrite("MANGA", MangaStore::coverPath(series), file) &&
           file.write(cover.data.get(), cover.bytes()) == cover.bytes();
  });
}

bool readCover(const Series& series, Picture& out) {
  out.width = COVER_WIDTH;
  out.height = COVER_HEIGHT;
  out.rowBytes = (COVER_WIDTH + 3) / 4;
  HalFile file;
  const std::string path = MangaStore::coverPath(series);
  if (!Storage.exists(path.c_str()) || !Storage.openFileForRead("MANGA", path, file) || file.size() != out.bytes()) return false;
  out.data = takeBytes(out.bytes());
  return out.data && file.read(out.data.get(), out.bytes()) == static_cast<int>(out.bytes());
}

std::string coverPath(const std::string& name) { return std::string(CACHE) + "/covers/" + name + ".cover"; }

TicketPtr getCover(const std::string& url, const std::string& referer, const std::string& path) {
  return ask([url, referer, path](Ticket&) {
    Bytes bytes = takeBytes(PageFiles::MOST_BYTES / 4);
    size_t size = 0;
    if (!bytes || !HttpDownloader::fetchUrl(url, [&](const uint8_t* data, const size_t length) {
          if (size + length > PageFiles::MOST_BYTES / 4) return false;
          memcpy(bytes.get() + size, data, length);
          size += length;
          return true;
        }, "", "", {{"Referer", referer}}))
      return false;
    Wish wish;
    wish.screen = {COVER_WIDTH, COVER_HEIGHT};
    wish.fill = wish.inkOnly = true;
    const Picture cover = preparePage(bytes.get(), size, wish);
    if (!cover) return false;
    Storage.ensureDirectoryExists(CACHE);
    Storage.ensureDirectoryExists((std::string(CACHE) + "/covers").c_str());
    HalFile file;
    return Storage.openFileForWrite("MANGA", path, file) && file.write(cover.data.get(), cover.bytes()) == cover.bytes();
  });
}

bool readCoverFile(const std::string& path, Picture& out) {
  out.width = COVER_WIDTH;
  out.height = COVER_HEIGHT;
  out.rowBytes = (COVER_WIDTH + 3) / 4;
  HalFile file;
  if (!Storage.exists(path.c_str()) || !Storage.openFileForRead("MANGA", path, file) || file.size() != out.bytes()) return false;
  out.data = takeBytes(out.bytes());
  return out.data && file.read(out.data.get(), out.bytes()) == static_cast<int>(out.bytes());
}

void download(const Series& series, const std::vector<Chapter>& chapters) {
  loadQueue();
  {
    std::lock_guard<std::mutex> lock(guard);
    for (const auto& chapter : chapters) {
      const auto same = std::find_if(queue.begin(), queue.end(),
                                     [&](const Download& d) { return idOf(d.series, d.chapter) == idOf(series, chapter); });
      if (same != queue.end()) {
        same->state = Download::State::Waiting;
        continue;
      }
      Download d;
      d.series = series;
      d.chapter = chapter;
      d.pages = pageCount(series, chapter);
      queue.push_back(std::move(d));  // 0 pages: not known yet
    }
  }
  saveQueue();
  ++moved;
  wake();
}

std::vector<Download> downloads() {
  loadQueue();
  std::lock_guard<std::mutex> lock(guard);
  return queue;
}

bool queued(const Series& series, const Chapter& chapter) {
  std::lock_guard<std::mutex> lock(guard);
  return std::any_of(queue.begin(), queue.end(),
                     [&](const Download& d) { return idOf(d.series, d.chapter) == idOf(series, chapter); });
}

Place placeOf(const Series& series, const Chapter& chapter) {
  loadQueue();
  std::lock_guard<std::mutex> lock(guard);
  const auto it = std::find_if(queue.begin(), queue.end(),
                               [&](const Download& d) { return idOf(d.series, d.chapter) == idOf(series, chapter); });
  if (it == queue.end()) return {};
  if (it->state == Download::State::Failed) return {Place::Is::Failed};
  if (it->state == Download::State::Running && fetching) return {Place::Is::Now, it->got, it->pages};
  return {Place::Is::Waiting};
}

int leftOf(const Series& series) {
  loadQueue();
  std::lock_guard<std::mutex> lock(guard);
  return static_cast<int>(std::count_if(queue.begin(), queue.end(), [&](const Download& d) { return d.series.key() == series.key(); }));
}

void cancel(const std::string& series, const std::string& chapter) {
  std::string folder;
  {
    std::lock_guard<std::mutex> lock(guard);
    const auto it = std::find_if(queue.begin(), queue.end(),
                                 [&](const Download& d) { return d.series.key() == series && d.chapter.key == chapter; });
    if (it == queue.end()) return;
    // The worker cleans up behind the one it is busy with.
    if (it->state == Download::State::Running)
      dropped = idOf(it->series, it->chapter);
    else
      folder = cacheFolder(it->series, it->chapter);
    queue.erase(it);
  }
  if (!folder.empty() && Storage.exists(folder.c_str())) Storage.removeDir(folder.c_str());
  saveQueue();
  ++moved;
}

void cancelAll() {
  for (const auto& d : downloads()) cancel(d.series.key(), d.chapter.key);
}

void retry() {
  loadQueue();
  bool any;
  {
    std::lock_guard<std::mutex> lock(guard);
    for (auto& d : queue)
      if (d.state == Download::State::Failed) d.state = Download::State::Waiting;
    any = !queue.empty();
  }
  ++moved;
  if (any) wake();
}

bool working() { return fetching; }

bool waiting() {
  loadQueue();
  std::lock_guard<std::mutex> lock(guard);
  return std::any_of(queue.begin(), queue.end(), [](const Download& d) { return d.state != Download::State::Failed; });
}

int left() {
  loadQueue();
  std::lock_guard<std::mutex> lock(guard);
  return static_cast<int>(queue.size());
}

void goOn() {
  static uint32_t lastChance = 0;
  if (held || !online()) return;
  if (!waiting()) {
    if (left() == 0 || millis() - lastChance < 10 * 60000) return;
    lastChance = millis();
    return retry();
  }
  if (!fetching) wake();
}

void hold(const bool on) { held = on; }
bool still() { return !stepping; }
uint32_t news() { return moved; }

}  // namespace manga::worker
