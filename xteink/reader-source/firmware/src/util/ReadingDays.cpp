#include "ReadingDays.h"

#include <Arduino.h>
#include <HalClock.h>
#include <HalStorage.h>
#include <Logging.h>

#include <algorithm>

namespace readingdays {
namespace {
constexpr char FILE_PATH[] = "/.crosspoint/reading_days.bin";
constexpr uint32_t MAGIC = 0x31594452;  // "RDY1"
constexpr uint32_t SAVE_EVERY_MS = 5 * 60 * 1000;

struct Day {
  int32_t day = 0;  // days since 1970, local
  uint32_t seconds = 0;
};
struct Log {
  uint32_t magic = MAGIC;
  std::array<Day, 14> days{};
};

Log days;
bool loaded = false;
bool dirty = false;
bool wasReading = false;
uint32_t lastTick = 0;
uint32_t lastSave = 0;
uint32_t restMs = 0;

int32_t dayNumber(const struct tm& t) {
  // Days since 1970 of a calendar date (Hinnant).
  const int month = t.tm_mon + 1;
  const int year = t.tm_year + 1900 - (month <= 2);
  const int era = year / 400;
  const int yoe = year - era * 400;
  const int doy = (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + t.tm_mday - 1;
  return era * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468;
}

bool today(int32_t& day, int& weekday) {
  struct tm now{};
  if (!halClock.localTime(now) || now.tm_year < 125) return false;
  day = dayNumber(now);
  weekday = (day + 3) % 7;  // 1970 began on a Thursday; 0 = Monday
  return true;
}

// The last pages and how long they counted. Kept through sleep, or a page left open would begin anew with every waking.
constexpr uint32_t MOST_PER_PAGE_MS = 3 * 60 * 1000;
struct Page {
  uint32_t page, ms, used;
};
RTC_DATA_ATTR Page pages[24];
RTC_DATA_ATTR uint32_t pageUses = 0;
RTC_DATA_ATTR int32_t pagesDay = 0;

// How much of this time still counts for the page.
uint32_t countFor(const uint32_t page, const uint32_t passed) {
  if (page == 0) return passed;
  static uint32_t askedAt = 0;
  int32_t day;
  int weekday;
  if ((pagesDay == 0 || millis() - askedAt > 10000) && today(day, weekday)) {
    askedAt = millis();
    if (day != pagesDay) std::fill(std::begin(pages), std::end(pages), Page{});  // pages may be read again
    pagesDay = day;
  }
  Page* at = std::find_if(std::begin(pages), std::end(pages), [page](const Page& p) { return p.page == page; });
  if (at == std::end(pages)) {
    at = std::min_element(std::begin(pages), std::end(pages), [](const Page& a, const Page& b) { return a.used < b.used; });
    *at = {page, 0, 0};
  }
  at->used = ++pageUses;
  const uint32_t counts = std::min(passed, MOST_PER_PAGE_MS - std::min(at->ms, MOST_PER_PAGE_MS));
  at->ms += counts;
  return counts;
}

void load() {
  if (loaded) return;
  loaded = true;
  if (!Storage.exists(FILE_PATH)) return;
  HalFile file;
  Log read;
  if (Storage.openFileForRead("DAYS", FILE_PATH, file) && file.read(&read, sizeof(read)) == sizeof(read) &&
      read.magic == MAGIC)
    days = read;
}

void add(const uint32_t seconds) {
  int32_t day;
  int weekday;
  if (!today(day, weekday)) return;
  load();
  Day* slot = nullptr;
  for (auto& d : days.days)
    if (d.day == day) slot = &d;
  if (!slot) {
    slot = &*std::min_element(days.days.begin(), days.days.end(), [](const Day& a, const Day& b) { return a.day < b.day; });
    *slot = Day{day, 0};
  }
  slot->seconds += seconds;
  dirty = true;
}
}  // namespace

void tick(const bool reading, const uint32_t page) {
  const uint32_t now = millis();
  const uint32_t passed = now - lastTick;
  lastTick = now;
  if (reading && wasReading && passed < 60000) {
    restMs += countFor(page, passed);
    if (restMs >= 10000) {
      add(restMs / 1000);
      restMs %= 1000;
    }
  }
  if (dirty && ((wasReading && !reading) || now - lastSave > SAVE_EVERY_MS)) save();
  wasReading = reading;
}

void save() {
  if (!dirty) return;
  dirty = false;
  lastSave = millis();
  HalFile file;
  if (!Storage.openFileForWrite("DAYS", FILE_PATH, file) || file.write(&days, sizeof(days)) != sizeof(days))
    LOG_ERR("DAYS", "Reading time not saved");
}

bool thisWeek(std::array<uint32_t, 7>& seconds) {
  seconds.fill(0);
  int32_t day;
  int weekday;
  if (!today(day, weekday)) return false;
  load();
  const int32_t monday = day - weekday;
  for (const auto& d : days.days)
    if (d.day >= monday && d.day < monday + 7) seconds[d.day - monday] = d.seconds;
  return true;
}
}  // namespace readingdays
