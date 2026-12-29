#include "BookPace.h"

#include <ArduinoJson.h>
#include <HalStorage.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <ctime>

#include "sync/ReadingSessionLog.h"

namespace bookpace {
namespace {

constexpr char LOG_PATH[] = "/.crosspoint/reading_sessions.jsonl";
constexpr int64_t DAY = 86400;
constexpr int PACE_DAYS = 14;
// Less than this says nothing about how fast a book is read.
constexpr uint32_t ENOUGH_SECONDS = 5 * 60, ENOUGH_MOVED = 100;

std::vector<Book> known;
size_t knownSize = 0;
uint32_t recentSeconds = 0;  // read in the last PACE_DAYS, all books
int64_t recentFrom = 0;      // the first session of these

void take(const char* line, const int64_t now) {
  JsonDocument entry;
  if (deserializeJson(entry, line)) return;
  const std::string path = entry["path"] | "";
  const int64_t start = entry["start"] | static_cast<int64_t>(0);
  const uint32_t seconds = entry["secs"] | static_cast<uint32_t>(0);
  const uint16_t from = entry["from"] | 0, to = entry["to"] | 0;
  if (path.empty() || seconds == 0 || seconds > 7 * DAY) return;

  auto book = std::find_if(known.begin(), known.end(), [&](const Book& b) { return b.path == path; });
  if (book == known.end()) {
    known.emplace_back();
    book = known.end() - 1;
    book->path = path;
  }
  book->title = entry["title"] | "";
  book->seconds += seconds;
  if (to > from) {
    book->movedSeconds += seconds;
    book->moved += to - from;
  }
  book->at = to;
  book->last = start + seconds;
  if (now > 0 && start > now - PACE_DAYS * DAY && start <= now) {
    recentSeconds += seconds;
    if (recentFrom == 0 || start < recentFrom) recentFrom = start;
  }
}

}  // namespace

const std::vector<Book>& books() {
  HalFile file;
  if (!Storage.exists(LOG_PATH) || !Storage.openFileForRead("PACE", LOG_PATH, file)) {
    known.clear();
    knownSize = 0;
    return known;
  }
  const size_t size = file.size();
  if (size == knownSize) return known;
  known.clear();
  recentSeconds = 0;
  recentFrom = 0;
  knownSize = size;
  const int64_t now = readingSessionLog::clockNow();

  std::string line;
  char piece[256];
  for (int got = file.read(piece, sizeof(piece)); got > 0; got = file.read(piece, sizeof(piece))) {
    for (int i = 0; i < got; ++i) {
      if (piece[i] != '\n') {
        if (line.size() < 1024) line += piece[i];
        continue;
      }
      take(line.c_str(), now);
      line.clear();
    }
  }
  std::stable_sort(known.begin(), known.end(), [](const Book& a, const Book& b) { return a.last > b.last; });
  return known;
}

const Book* find(const std::string& path) {
  for (const Book& book : books())
    if (book.path == path) return &book;
  return nullptr;
}

uint32_t secondsLeft(const std::string& path, const int percent) {
  const Book* book = find(path);
  if (!book || percent < 0 || percent >= 100) return 0;
  if (book->movedSeconds < ENOUGH_SECONDS || book->moved < ENOUGH_MOVED) return 0;
  const uint64_t left = 10000 - static_cast<uint32_t>(percent) * 100;
  return static_cast<uint32_t>(left * book->movedSeconds / book->moved);
}

std::string spoken(const uint32_t seconds) {
  const uint32_t minutes = std::max<uint32_t>(1, (seconds + 30) / 60);
  char text[32];
  if (minutes < 60)
    snprintf(text, sizeof(text), "%u min", static_cast<unsigned>(minutes));
  else if (minutes >= 600 || minutes % 60 == 0)
    snprintf(text, sizeof(text), "%u h", static_cast<unsigned>((minutes + (minutes >= 600 ? 30 : 0)) / 60));
  else
    snprintf(text, sizeof(text), "%u h %02u", static_cast<unsigned>(minutes / 60), static_cast<unsigned>(minutes % 60));
  return text;
}

std::string timeLeft(const std::string& path, const int percent, std::string& doneOn) {
  doneOn.clear();
  const uint32_t left = secondsLeft(path, percent);
  if (left == 0) return {};
  // Five minutes are as exact as this gets.
  const uint32_t rounded = left < 600 ? left : (left + 150) / 300 * 300;
  const std::string text = "about " + spoken(rounded) + " left";

  const int64_t now = readingSessionLog::clockNow();
  if (now <= 0 || recentSeconds == 0 || recentFrom == 0) return text;
  const int64_t days = std::clamp<int64_t>((now - recentFrom) / DAY + 1, 1, PACE_DAYS);
  const uint32_t perDay = recentSeconds / static_cast<uint32_t>(days);
  if (perDay < 60) return text;
  const int64_t ahead = (left - 1) / perDay;  // 0: today
  if (ahead > 60) return text;
  const time_t then = static_cast<time_t>(now + ahead * DAY);
  struct tm day;
  localtime_r(&then, &day);
  char name[24];
  strftime(name, sizeof(name), ahead < 7 ? "%A" : "%b %-d", &day);
  doneOn = std::string("Done ") + (ahead == 0 ? "today" : ahead == 1 ? "tomorrow" : name) + " at your pace";
  return text;
}

}  // namespace bookpace
