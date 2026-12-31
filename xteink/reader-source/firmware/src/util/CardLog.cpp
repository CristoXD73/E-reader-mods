#include "CardLog.h"

#include <Arduino.h>
#include <HalStorage.h>
#include <Logging.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>
#include <utility>

#include "ClickGuard.h"

namespace cardlog {
namespace {
constexpr char FOLDER[] = "/.crosspoint/logs", FILE_NAME[] = "/.crosspoint/logs/log.txt";
constexpr uint32_t SAVE_MS = 20000, SOON = 8, CLOCK_MAGIC = 0x434C4F44;
constexpr size_t MOST = 1024 * 1024;
constexpr int OLDER = 19;
constexpr time_t REAL_CLOCK = 1735689600;  // 2025

// The time at which this start began, so that lines from before a restart get their time as well.
// The time zone is only known a little after the card, and not at all in a nap: how far it is from UTC is kept as well.
RTC_NOINIT_ATTR uint32_t startedAt, startedMagic;
RTC_NOINIT_ATTR int32_t zone;
uint32_t startedBefore = 0;
bool card = false, zoneKnown = false, failed = false, justPaused = false;
uint32_t savedAt = 0, clickedAt = 0;
const char* shown = nullptr;
ClickGuard guard;

std::string older(const int n) { return std::string(FOLDER) + "/log-" + std::to_string(n) + ".txt"; }

void setClock() {
  const time_t now = time(nullptr);
  startedAt = now > REAL_CLOCK ? static_cast<uint32_t>(now - millis() / 1000) : 0;
  startedMagic = CLOCK_MAGIC;
  const char* tz = getenv("TZ");
  if (!startedAt || !zoneKnown || !tz || strcmp(tz, "UTC0") == 0) return;  // UTC0: also for a moment while the clock is set
  tm here{}, utc{};
  localtime_r(&now, &here);
  gmtime_r(&now, &utc);
  int days = here.tm_yday - utc.tm_yday;
  if (days > 1) days = -1;
  if (days < -1) days = 1;
  zone = days * 86400 + (here.tm_hour - utc.tm_hour) * 3600 + (here.tm_min - utc.tm_min) * 60;
}

// "[88877] [INF] [BLE] text" with the time of day in front instead.
int withTime(char* out, const size_t size, const char* line, const bool before) {
  char* rest = nullptr;
  const unsigned long ms = line[0] == '[' ? strtoul(line + 1, &rest, 10) : 0;
  if (!rest || strncmp(rest, "] ", 2) != 0) return snprintf(out, size, "%s", line);
  const uint32_t base = before ? startedBefore : startedAt;
  if (!base) return snprintf(out, size, "+%lu.%03lu s %s", ms / 1000, ms % 1000, rest + 2);
  const time_t at = static_cast<time_t>(base + ms / 1000) + zone;
  tm t{};
  gmtime_r(&at, &t);
  return snprintf(out, size, "%04d-%02d-%02d %02d:%02d:%02d.%03lu %s", t.tm_year + 1900, t.tm_mon + 1, t.tm_mday, t.tm_hour, t.tm_min,
                  t.tm_sec, ms % 1000, rest + 2);
}

void moveOn() {
  Storage.remove(older(OLDER).c_str());
  for (int n = OLDER - 1; n > 0; --n)
    if (Storage.exists(older(n).c_str())) Storage.rename(older(n).c_str(), older(n + 1).c_str());
  Storage.rename(FILE_NAME, older(1).c_str());
}
}  // namespace

void save() {
  savedAt = millis();
  if (!card || !unsavedLogs()) return;
  setClock();
  HalFile file;
  char line[256], out[300];
  bool before = false, open = false;
  uint32_t missed = 0;
  for (int i = 0; i < 40 && nextUnsavedLog(line, sizeof(line), before, missed); ++i) {
    if (strstr(line, "[MEM]") && !missed) continue;  // every ten seconds, and only of use while somebody looks
    if (!open) {
      file = Storage.open(FILE_NAME, O_WRONLY | O_CREAT | O_APPEND);
      open = static_cast<bool>(file);
      if (!open) {
        if (!failed) LOG_ERR("LOG", "The log on the card cannot be written");
        failed = true;
        return;
      }
      failed = false;
    }
    if (missed) {
      const int n = snprintf(out, sizeof(out), "(%lu lines missing here)\n", static_cast<unsigned long>(missed));
      file.write(out, n);
    }
    int n = withTime(out, sizeof(out), line, before);
    if (n <= 0) continue;
    n = std::min<int>(n, sizeof(out) - 2);
    if (out[n - 1] != '\n') out[n++] = '\n';
    file.write(out, n);
  }
  if (!open) return;
  const size_t size = file.size();
  file.close();
  if (size > MOST) moveOn();
}

void cardReady(const char* build) {
  startedBefore = startedMagic == CLOCK_MAGIC ? startedAt : 0;
  if (startedMagic != CLOCK_MAGIC) zone = 0;
  setClock();
  card = true;
  Storage.ensureDirectoryExists(FOLDER);
  if (build) LOG_INF("LOG", "---- started, software %s, reason %d", build, static_cast<int>(esp_reset_reason()));
  if (!build && unsavedLogs() >= SOON) save();
}

void zoneReady() {
  zoneKnown = true;
  save();
}

void tick(const char* screen) {
  if (screen && (!shown || strcmp(shown, screen) != 0)) {
    shown = screen;
    LOG_INF("LOG", "Screen %s", screen);
  }
  if (guard.back(millis())) LOG_INF("TURN", "The clicker is quiet and works again");
  if (unsavedLogs() >= SOON || millis() - savedAt > SAVE_MS) save();
}

void turned(const char* who, const bool forward) {
  // In manga a click arrives as a press of a button; it was written down already.
  if (clickedAt && millis() - clickedAt < 500 && strcmp(who, "button") == 0) return;
  LOG_INF("TURN", "%s, by %s", forward ? "Next" : "Previous", who);
}

bool clicker(const char* what) {
  const auto is = guard.press(millis());
  if (is == ClickGuard::Is::JustPaused) {
    LOG_ERR("TURN", "The clicker presses by itself: paused until it is quiet for 5 s");
    justPaused = true;
  }
  if (is != ClickGuard::Is::Fine) return false;
  clickedAt = std::max<uint32_t>(1, millis());
  LOG_INF("TURN", "%s, by the clicker", what);
  return true;
}

bool takePaused() { return std::exchange(justPaused, false); }
}  // namespace cardlog
