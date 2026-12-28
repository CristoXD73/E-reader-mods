#include "WordleDays.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <HalClock.h>
#include <HalStorage.h>
#include <Logging.h>
#include <esp_heap_caps.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <algorithm>
#include <atomic>
#include <vector>

#include "WordleRules.h"
#include "manga/MangaWorker.h"
#include "network/HttpDownloader.h"
#include "util/Whereabouts.h"

namespace wordle {
namespace {
constexpr char FILE_PATH[] = "/.crosspoint/wordle/days.txt";
constexpr char ADDRESS[] = "https://www.nytimes.com/svc/wordle/v2/";
constexpr int AHEAD = 7;
constexpr uint32_t LOOK_AGAIN_MS = 10UL * 60 * 1000;
constexpr uint32_t RETRY_MS = 30UL * 60 * 1000;
constexpr uint32_t RETRY_WANTED_MS = 15UL * 1000;
constexpr uint32_t TASK_STACK = 12 * 1024;
constexpr size_t MAX_ANSWER = 2048;

enum class Ask : uint8_t { Idle, Running, Done };
std::atomic<Ask> ask{Ask::Idle};
std::vector<int> asked;  // written before the task starts
std::vector<Day> got;    // the task writes it while Running, the loop reads it once Done

std::vector<Day> days;
bool loaded = false, waiting = false, failed = false;
uint32_t nextAt = 0;

// Nobody who looks into the file should learn the word: every letter is 13 places off.
std::string turned(std::string word) {
  for (char& c : word) c = static_cast<char>('a' + (c - 'a' + 13) % 26);
  return word;
}

bool fetchDay(const int day, Day& out) {
  char date[11];
  writeDate(day, date);
  std::string answer;
  if (!HttpDownloader::fetchUrl(std::string(ADDRESS) + date + ".json", [&answer](const uint8_t* data, const size_t len) {
        if (answer.size() + len > MAX_ANSWER) return false;
        answer.append(reinterpret_cast<const char*>(data), len);
        return true;
      }))
    return false;
  JsonDocument doc;
  if (deserializeJson(doc, answer)) return false;
  out.day = day;
  out.word = doc["solution"] | "";
  out.number = doc["days_since_launch"] | 0;
  return out.word.size() == LETTERS && isWord(out.word.c_str()) && strcmp(doc["print_date"] | "", date) == 0;
}

void askTask(void*) {
#ifndef SIMULATOR
  // The certificate of this address is checked with numbers that take tens of KB. They fit into the large memory;
  // in the small one, 2 KB were left.
  heap_caps_malloc_extmem_enable(256);
#endif
  for (const int day : asked) {
    Day d;
    if (!fetchDay(day, d)) break;
    got.push_back(std::move(d));
  }
#ifndef SIMULATOR
  heap_caps_malloc_extmem_enable(CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL);
  LOG_INF("WORDLE", "Free %u, lowest %u, stack left %u", static_cast<unsigned>(ESP.getFreeHeap()),
          static_cast<unsigned>(ESP.getMinFreeHeap()), static_cast<unsigned>(uxTaskGetStackHighWaterMark(nullptr)));
#endif
  ask = Ask::Done;
  vTaskDelete(nullptr);
}

void load() {
  if (loaded) return;
  loaded = true;
  if (!Storage.exists(FILE_PATH)) return;
  const String text = Storage.readFile(FILE_PATH);
  for (const char* line = text.c_str(); *line;) {
    char date[11], word[6];
    Day d;
    if (sscanf(line, "%10s %d %5s", date, &d.number, word) == 3 && parseDate(date, d.day) && isWord(word) &&
        strlen(word) == LETTERS) {
      d.word = turned(word);
      days.push_back(std::move(d));
    }
    line = strchr(line, '\n');
    if (!line) break;
    ++line;
  }
}

void save() {
  String text;
  for (const auto& d : days) {
    char line[40], date[11];
    writeDate(d.day, date);
    snprintf(line, sizeof(line), "%s %d %s\n", date, d.number, turned(d.word).c_str());
    text += line;
  }
  Storage.ensureDirectoryExists("/.crosspoint");
  Storage.ensureDirectoryExists("/.crosspoint/wordle");
  if (!Storage.writeFile(FILE_PATH, text)) LOG_ERR("WORDLE", "Cannot keep the words");
}

bool known(const int day) {
  return std::any_of(days.begin(), days.end(), [day](const Day& d) { return d.day == day; });
}

bool memoryForTls() {
#ifdef SIMULATOR
  return true;
#else
  return ESP.getFreeHeap() > HttpDownloader::MIN_TLS_FREE_HEAP + TASK_STACK &&
         ESP.getMaxAllocHeap() > HttpDownloader::MIN_TLS_MAX_ALLOC;
#endif
}
}  // namespace

bool today(int& day) {
  struct tm now;
  if (!halClock.localTime(now) || now.tm_year < 126) return false;
  day = dayNumber(now.tm_year + 1900, now.tm_mon + 1, now.tm_mday);
  return true;
}

bool wordOf(const int day, Day& out) {
  load();
  const auto it = std::find_if(days.begin(), days.end(), [day](const Day& d) { return d.day == day; });
  if (it == days.end()) return false;
  out = *it;
  return true;
}

void want(const bool on) {
  if (on && !waiting && ask != Ask::Running) nextAt = 0;
  waiting = on;
}
bool wanted() { return waiting; }
bool unanswered() { return failed; }
bool asking() { return ask == Ask::Running; }

void tick() {
  if (ask == Ask::Running) return;
  int now;
  if (ask == Ask::Done) {
    ask = Ask::Idle;
    load();
    failed = got.empty();
    if (!today(now)) now = 0;
    days.erase(std::remove_if(days.begin(), days.end(), [now](const Day& d) { return d.day < now - 1 || d.day > now + 60; }),
               days.end());
    for (auto& d : got)
      if (!known(d.day)) days.push_back(std::move(d));
    std::sort(days.begin(), days.end(), [](const Day& a, const Day& b) { return a.day < b.day; });
    if (!failed) save();
    LOG_INF("WORDLE", "%u of %u words came", static_cast<unsigned>(got.size()), static_cast<unsigned>(asked.size()));
    nextAt = millis() + (got.size() == asked.size() ? 1000 : waiting ? RETRY_WANTED_MS : RETRY_MS);
    if (nextAt == 0) nextAt = 1;
    got.clear();
    return;
  }
  if (nextAt != 0 && static_cast<int32_t>(millis() - nextAt) < 0) return;
  if (!today(now)) return;
  load();
  asked.clear();
  // Today's by itself, so that nobody has to wait for the others.
  if (!known(now)) asked.push_back(now);
  else
    for (int i = 1; i <= AHEAD; ++i)
      if (!known(now + i)) asked.push_back(now + i);
  if (asked.empty()) {
    nextAt = millis() + LOOK_AGAIN_MS;
    if (nextAt == 0) nextAt = 1;
    return;
  }
  // One connection at a time: two do not fit into the memory.
  if (whereabouts::asking() || manga::worker::working() || !memoryForTls()) return;
  got.clear();
  ask = Ask::Running;
  if (xTaskCreate(askTask, "Wordle", TASK_STACK, nullptr, 1, nullptr) != pdPASS) ask = Ask::Done;
}

}  // namespace wordle
