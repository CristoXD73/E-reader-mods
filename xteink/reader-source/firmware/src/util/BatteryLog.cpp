#include "BatteryLog.h"

#include <Arduino.h>
#include <HalStorage.h>
#include <Logging.h>
#include <esp_rtc_time.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <ctime>
#include <memory>

// In BatteryMonitor.cpp. The charge in 1/256 %: the gauge knows it finer than the class above it tells.
bool batteryFineLevel(uint16_t& level);
uint16_t batteryMillivolts();

namespace batterylog {
namespace {
constexpr char FOLDER[] = "/.crosspoint/battery", STATE[] = "/.crosspoint/battery/state.bin", PAST[] = "/.crosspoint/battery/past.bin";
constexpr char LOG_FILE[] = "/.crosspoint/battery/log.csv", LOG_OLD[] = "/.crosspoint/battery/log-old.csv";
constexpr uint32_t MAGIC = 0x42415431, VERSION = 1;  // "BAT1"
constexpr uint16_t PERCENT = 256, SETTLE = 64, NEW_CHARGE = 5 * PERCENT;
constexpr uint32_t ACCOUNT_MS = 1000, LEVEL_MS = 15000, SAVE_MS = 10 * 60 * 1000, BOOT_MS = 300;
constexpr size_t LOG_MAX = 1024 * 1024;
constexpr int HOURS = 168, PASTS = 8;
constexpr uint32_t REAL_CLOCK = 1735689600;  // 2025

// Milliamperes; only how they stand to each other matters. The light, the panel, the Wi-Fi and the sleep are fitted to
// 64 lines of log.csv of this reader (27 hours, December 2026): the light takes 2.7 times and sleep 7 times what the
// data sheets had suggested. The rest is still from data sheets. WIFI is the Wi-Fi being on, also while it is held awake
// for the PC; WIFI_BUSY is only for real loading.
constexpr float FAST = 45, SLOW = 28, LIGHT = 108, WIFI = 20, WIFI_BUSY = 95, REMOTE = 12, BEACON = 60, PANEL = 68, ASLEEP = 2.0f;

struct Facts {  // since the last line of the log, seconds
  float fast, slow, light, wifi, wifiBusy, remote, beacon, panel, sleep;
};
struct State {
  uint32_t magic, version;
  uint32_t since;                   // UTC
  uint16_t level, startLevel;       // the last one that was shared out
  uint16_t chargeFrom;
  uint8_t known, charging, fromCharge, sleeping;
  uint32_t freshS;                  // seconds without any drop since the start
  uint64_t sleepFromUs;
  uint32_t hour;                    // UTC / 3600 of the newest place in the ring
  uint16_t hourAwakeS, spare;
  Facts facts;
  uint32_t factSeconds[USERS];
  uint32_t seconds[USERS];
  uint16_t times[USERS];
  float pending[USERS][PARTS];      // mAs that no drop has covered yet
  float used[USERS][PARTS];         // 1/256 %
  uint8_t hourLevel[HOURS], hourAwake[HOURS];  // half percent; quarter minutes
  uint32_t sum;                     // last
};
RTC_NOINIT_ATTR State s;

bool needCard = false, cardOk = false, dirty = false;
uint32_t lastAccount = 0, lastLevel = 0, lastSave = 0, lastPass = 0, panelMs = 0;
User lastUser = User::Home;
std::vector<Past> past;

uint32_t sumOf(const State& state) {
  uint32_t hash = 2166136261u;
  const auto* bytes = reinterpret_cast<const uint8_t*>(&state);
  for (size_t i = 0; i < offsetof(State, sum); ++i) hash = (hash ^ bytes[i]) * 16777619u;
  return hash;
}
void seal() { s.sum = sumOf(s); }
bool good(const State& state) { return state.magic == MAGIC && state.version == VERSION && state.sum == sumOf(state); }

uint32_t utc() {
  const time_t now = time(nullptr);
  return now > static_cast<time_t>(REAL_CLOCK) ? static_cast<uint32_t>(now) : 0;
}

struct Name {
  const char* begins;
  User user;
};
// The first that fits. A screen that is not here belongs to what was open before it: menus, questions, the keyboard.
constexpr Name NAMES[] = {
    {"EpubReader", User::Books}, {"XtcReader", User::Books},     {"ClipSelection", User::Books}, {"Dictionary", User::Books},
    {"TextSettings", User::Books}, {"KOReaderSync", User::Books}, {"Manga", User::Manga},        {"Wordle", User::Wordle},
    {"Cards", User::German},     {"WordList", User::Words},      {"FindMy", User::FindMy},       {"CrossPointWebServer", User::Send},
    {"Calibre", User::Send},     {"UsbDrive", User::Send},       {"NetworkMode", User::Send},    {"PluginCatalog", User::Addons},
    {"PluginHub", User::Addons}, {"OpdsBook", User::Web},        {"OpdsServerList", User::Web},  {"Library", User::Library},
    {"Home", User::Home},        {"Apps", User::Home},           {"FileBrowser", User::Files},   {"BmpViewer", User::Files},
    {"Battery", User::Battery},  {"Transfer", User::Update},     {"OtaUpdate", User::Update},    {"SdFirmware", User::Update},
    {"Settings", User::Settings}, {"BleSettings", User::Settings}, {"ClockSettings", User::Settings}, {"FontDownload", User::Settings},
};
bool usesWifi(const User user) {
  return user == User::Send || user == User::FindMy || user == User::Addons || user == User::Web || user == User::Update;
}

void need(const User user, const Part part, const float milliampSeconds) {
  s.pending[static_cast<int>(user)][static_cast<int>(part)] += milliampSeconds;
}
void ran(const User user, const uint32_t seconds) {
  s.seconds[static_cast<int>(user)] += seconds;
  s.factSeconds[static_cast<int>(user)] += seconds;
}
void clearPending() { memset(s.pending, 0, sizeof(s.pending)); }

float extraOf(const float (&table)[USERS][PARTS]) {
  float sum = 0;
  for (int u = 0; u < USERS; ++u)
    if (isExtra(static_cast<User>(u)))
      for (const float v : table[u]) sum += v;
  return sum;
}
float sumOf(const float (&table)[USERS][PARTS]) {
  float sum = 0;
  for (const auto& row : table)
    for (const float v : row) sum += v;
  return sum;
}

void startOver(const uint16_t level, const bool fromCharge) {
  s.since = utc();
  s.level = s.startLevel = level;
  s.fromCharge = fromCharge;
  s.known = 1;
  s.freshS = 0;
  clearPending();
  memset(s.used, 0, sizeof(s.used));
  memset(s.seconds, 0, sizeof(s.seconds));
  memset(s.times, 0, sizeof(s.times));
  s.hour = 0;
}

void keepPast() {
  Past p;
  p.from = s.since;
  p.to = utc();
  p.used = sumOf(s.used) / PERCENT;
  p.extra = extraOf(s.used) / PERCENT;
  p.bookSeconds = s.seconds[static_cast<int>(User::Books)];
  for (int u = 0; u < USERS; ++u)
    if (u != static_cast<int>(User::Asleep) && u != static_cast<int>(User::Signal) && u != static_cast<int>(User::PcLink)) p.awakeSeconds += s.seconds[u];
  if (p.used < 5 || !p.from || p.to <= p.from) return;  // says nothing
  past.insert(past.begin(), p);
  if (past.size() > PASTS) past.resize(PASTS);
}

// A new hour of the chart. Hours that were slept through get the level they ended with.
void moveHour() {
  const uint32_t now = utc() / 3600;
  if (!now || !s.known) return;
  const auto put = [](const uint32_t hour, const uint8_t awake) {
    s.hourLevel[hour % HOURS] = static_cast<uint8_t>(std::min(200, s.level * 2 / PERCENT));
    s.hourAwake[hour % HOURS] = awake;
  };
  if (s.hour == 0 || now > s.hour + HOURS) {
    memset(s.hourLevel, 0, sizeof(s.hourLevel));
    memset(s.hourAwake, 0, sizeof(s.hourAwake));
    s.hour = now;
    s.hourAwakeS = 0;
  }
  while (s.hour < now) {
    put(++s.hour, 0);
    s.hourAwakeS = 0;
  }
  put(s.hour, static_cast<uint8_t>(std::min(240, s.hourAwakeS / 15)));
}

void observe(const uint16_t level, const bool charging) {
  if (!s.known) startOver(level, false);
  if (!s.since) s.since = utc();
  if (charging) {
    if (!s.charging) s.chargeFrom = s.level;
    s.charging = 1;
    s.level = level;
    clearPending();
  } else {
    const uint16_t before = s.charging ? s.chargeFrom : s.level;
    const bool wasCharging = s.charging;
    s.charging = 0;
    if (level >= before + NEW_CHARGE) {  // also when nobody saw the cable
      keepPast();
      startOver(level, true);
      dirty = true;
    } else if (wasCharging) {
      s.level = level;
      clearPending();
    } else if (level + SETTLE <= s.level) {
      const float all = sumOf(s.pending), drop = s.level - level;
      if (all > 0) {
        for (int u = 0; u < USERS; ++u)
          for (int p = 0; p < PARTS; ++p) s.used[u][p] += drop * s.pending[u][p] / all;
      } else {
        s.used[static_cast<int>(User::Other)][static_cast<int>(Part::Processor)] += drop;
      }
      s.level = level;
      s.freshS = 0;
      clearPending();
    }
    // A level that rises a little is the gauge changing its mind after a heavy load; it is waited for.
  }
  moveHour();
}

// Full and still on the cable the charger says nothing, so the time only starts to count when the first bit is gone.
void waitForFirstDrop(const uint32_t seconds) {
  if (sumOf(s.used) > 0) return;
  s.freshS += seconds;
  if (s.freshS > 3 * 3600 && s.level > 98 * PERCENT) startOver(s.level, s.fromCharge);
}

void sleptUntilNow() {
  if (!s.sleeping) return;
  s.sleeping = 0;
  const uint64_t now = esp_rtc_get_time_us(), up = static_cast<uint64_t>(millis()) * 1000;
  if (now < s.sleepFromUs + up) return;
  const uint32_t seconds = static_cast<uint32_t>((now - s.sleepFromUs - up) / 1000000);
  if (s.charging) return;
  ran(User::Asleep, seconds);
  need(User::Asleep, Part::Sleep, seconds * ASLEEP);
  s.facts.sleep += seconds;
  waitForFirstDrop(seconds);
}

void writeLine() {
  uint32_t any = 0;
  std::string who;
  for (int u = 0; u < USERS; ++u) {
    if (!s.factSeconds[u]) continue;
    any += s.factSeconds[u];
    who += (who.empty() ? "" : " ") + std::string(1, 'a' + u) + ":" + std::to_string(s.factSeconds[u]);
  }
  if (any < 60) return;
  Storage.ensureDirectoryExists(FOLDER);
  const bool fresh = !Storage.exists(LOG_FILE);
  HalFile file = Storage.open(LOG_FILE, O_WRONLY | O_CREAT | O_APPEND);
  if (!file) return;
  uint16_t level = s.level;
  batteryFineLevel(level);
  char line[220];
  const Facts& f = s.facts;
  const int n = snprintf(line, sizeof(line), "%s%lu,%.2f,%u,%d,%.0f,%.0f,%.1f,%.0f,%.0f,%.0f,%.1f,%.1f,%.0f,",
                         fresh ? "utc,level,mv,charging,fast,slow,light,wifi,wifi_busy,remote,beacon,panel,sleep,who\n" : "",
                         static_cast<unsigned long>(utc()), static_cast<double>(level) / PERCENT, batteryMillivolts(), s.charging, f.fast,
                         f.slow, f.light, f.wifi, f.wifiBusy, f.remote, f.beacon, f.panel, f.sleep);
  who += "\n";
  const bool ok = n > 0 && n < static_cast<int>(sizeof(line)) && file.write(line, n) == static_cast<size_t>(n) &&
                  file.write(who.data(), who.size()) == who.size();
  const size_t size = file.size();
  file.close();
  if (!ok) return LOG_ERR("BATT", "The log cannot be written");
  s.facts = {};
  memset(s.factSeconds, 0, sizeof(s.factSeconds));
  if (size > LOG_MAX) {
    Storage.remove(LOG_OLD);
    Storage.rename(LOG_FILE, LOG_OLD);
  }
}
}  // namespace

const char* name(const User user) {
  constexpr const char* names[USERS] = {"Books", "Manga", "Wordle", "German", "My Words", "Find my", "Find my signal", "Send", "Add-ons",
                                        "Online books", "Library", "Home", "Files", "Settings", "Battery", "Updates", "PC link", "Asleep", "Other"};
  return names[static_cast<int>(user)];
}
const char* name(const Part part) {
  constexpr const char* names[PARTS] = {"Screen", "Front light", "Wi-Fi", "Bluetooth", "Processor", "Asleep"};
  return names[static_cast<int>(part)];
}
bool isExtra(const User user) {
  switch (user) {
    case User::Books: case User::Library: case User::Home: case User::Files: case User::Settings: case User::Asleep: case User::Other:
      return false;
    default:
      return true;
  }
}

void begin() {
  needCard = !good(s);
  if (needCard) {
    memset(&s, 0, sizeof(s));
    s.magic = MAGIC;
    s.version = VERSION;
  }
  sleptUntilNow();
  seal();
}

void cardReady() {
  cardOk = true;
  HalFile file;
  if (needCard && Storage.exists(STATE) && Storage.openFileForRead("BATT", STATE, file)) {
    auto kept = std::make_unique<State>();
    if (file.read(kept.get(), sizeof(State)) == static_cast<int>(sizeof(State)) && good(*kept)) {
      s = *kept;
      s.sleeping = 0;  // the clock it was measured with has started again
      clearPending();
    }
    file.close();
  }
  needCard = false;
  uint32_t head[2];
  Past p;
  if (past.empty() && Storage.exists(PAST) && Storage.openFileForRead("BATT", PAST, file)) {
    if (file.read(head, sizeof(head)) == static_cast<int>(sizeof(head)) && head[0] == MAGIC && head[1] == VERSION)
      while (past.size() < PASTS && file.read(&p, sizeof(p)) == static_cast<int>(sizeof(p))) past.push_back(p);
    file.close();
  }
  seal();
}

void tick(const Now& now) {
  const uint32_t at = millis();
  if (now.panelBusy) panelMs += std::min<uint32_t>(at - lastPass, 100);
  lastPass = at;
  const uint32_t passed = at - lastAccount;
  if (passed < ACCOUNT_MS) return;
  lastAccount = at - passed % 1000;
  const uint32_t whole = passed / 1000;
  const float seconds = whole;

  User user = lastUser;
  for (const auto& n : NAMES)
    if (strncmp(now.screen, n.begins, strlen(n.begins)) == 0) {
      user = n.user;
      break;
    }
  if (user != lastUser) ++s.times[static_cast<int>(user)];
  lastUser = user;
  const float panel = panelMs / 1000.0f;
  panelMs = 0;
  // Nobody is there: it is only awake because of these.
  if (now.idleMs > 60000 && now.linkBusy) user = User::PcLink;
  else if (now.idleMs > 60000 && now.mangaLoading) user = User::Manga;
  if (!now.charging) {
    ran(user, whole);
    need(user, Part::Processor, seconds * (now.fast ? FAST : SLOW));
    (now.fast ? s.facts.fast : s.facts.slow) += seconds;
    need(user, Part::Screen, panel * PANEL);
    s.facts.panel += panel;
    need(user, Part::Light, seconds * LIGHT * now.light / 100);
    s.facts.light += seconds * now.light / 100;
    if (now.wifi) {
      // The Wi-Fi is up for the PC, whatever is on the screen, unless that needs it itself.
      const User for_ = usesWifi(user) ? user : now.mangaLoading ? User::Manga : User::PcLink;
      need(for_, Part::Wifi, seconds * (now.mangaLoading ? WIFI_BUSY : WIFI));
      (now.wifiBusy ? s.facts.wifiBusy : s.facts.wifi) += seconds;
      if (for_ == User::PcLink && user != User::PcLink) s.seconds[static_cast<int>(User::PcLink)] += whole;
    }
    if (now.remote) {
      need(user, Part::Bluetooth, seconds * REMOTE);
      s.facts.remote += seconds;
    }
    waitForFirstDrop(whole);
  }
  s.hourAwakeS = static_cast<uint16_t>(std::min<uint32_t>(3600, s.hourAwakeS + whole));
  seal();
  if (dirty || at - lastSave > SAVE_MS) save();
}

bool levelDue() { return lastLevel == 0 || millis() - lastLevel >= LEVEL_MS; }

void readLevel(const bool charging) {
  lastLevel = std::max<uint32_t>(1, millis());
  uint16_t level;
  if (!batteryFineLevel(level)) return;
  observe(level, charging);
  seal();
}

void background(const User user, const bool charging, const uint32_t bluetoothMs, const uint32_t wifiMs) {
  const uint32_t at = millis();
  const float up = (at - lastAccount + (lastAccount ? 0 : BOOT_MS)) / 1000.0f;
  lastAccount = at;
  if (!charging) {
    ran(user, static_cast<uint32_t>(std::lround(up)));
    ++s.times[static_cast<int>(user)];
    need(user, Part::Processor, up * FAST);
    need(user, Part::Bluetooth, bluetoothMs / 1000.0f * BEACON);
    need(user, Part::Wifi, wifiMs / 1000.0f * WIFI_BUSY);
    s.facts.fast += up;
    s.facts.beacon += bluetoothMs / 1000.0f;
    s.facts.wifiBusy += wifiMs / 1000.0f;
  }
  readLevel(charging);
}

void asleep() {
  s.sleeping = 1;
  s.sleepFromUs = esp_rtc_get_time_us();
  seal();
}

void save() {
  lastSave = millis();
  if (!cardOk) return;
  writeLine();
  seal();
  Storage.ensureDirectoryExists(FOLDER);
  HalFile file;
  if (!Storage.openFileForWrite("BATT", STATE, file) || file.write(&s, sizeof(s)) != sizeof(s)) LOG_ERR("BATT", "Not saved");
  file.close();
  if (!dirty) return;
  dirty = false;
  const uint32_t head[2] = {MAGIC, VERSION};
  if (!Storage.openFileForWrite("BATT", PAST, file)) return;
  file.write(head, sizeof(head));
  for (const auto& p : past) file.write(&p, sizeof(p));
  file.close();
}

Report report() {
  Report r;
  uint16_t level = s.level;
  batteryFineLevel(level);
  r.level = static_cast<float>(level) / PERCENT;
  r.charging = s.charging;
  r.fromCharge = s.fromCharge;
  r.since = s.since;
  const uint32_t now = utc();
  if (s.since && now > s.since) r.hours = (now - s.since) / 3600.0f;
  r.used = sumOf(s.used) / PERCENT;
  r.extra = extraOf(s.used) / PERCENT;
  if (r.used >= 1.5f && r.hours >= 6) {  // sooner it would be a guess
    r.daysLeft = r.level / (r.used / r.hours) / 24;
    if (r.used - r.extra > 0.5f) r.daysLeftPlain = r.level / ((r.used - r.extra) / r.hours) / 24;
  }
  const auto fill = [](std::vector<Row>& rows, const int count, const int others, const auto& at) {
    for (int i = 0; i < count; ++i) {
      Row row{i, 0, 0, 0, {}};
      for (int k = 0; k < others; ++k) {
        const float v = at(i, k) / PERCENT;
        row.used += v;
        if (v >= 0.005f) row.shares.emplace_back(k, v);
      }
      std::sort(row.shares.begin(), row.shares.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
      rows.push_back(std::move(row));
    }
  };
  fill(r.users, USERS, PARTS, [](const int u, const int p) { return s.used[u][p]; });
  fill(r.parts, PARTS, USERS, [](const int p, const int u) { return s.used[u][p]; });
  for (auto& row : r.users) row.seconds = s.seconds[row.what], row.times = s.times[row.what];
  const Row& books = r.users[static_cast<int>(User::Books)];
  if (books.seconds >= 900 && books.used >= 0.25f) r.bookPerHour = books.used * 3600 / books.seconds;
  for (auto* rows : {&r.users, &r.parts}) {
    rows->erase(std::remove_if(rows->begin(), rows->end(), [](const Row& row) { return row.used < 0.005f; }), rows->end());
    std::sort(rows->begin(), rows->end(), [](const Row& a, const Row& b) { return a.used > b.used; });
  }
  if (s.hour && s.since) {
    const uint32_t first = std::max(s.since / 3600, s.hour - HOURS + 1);
    for (uint32_t h = first; h <= s.hour; ++h)
      if (s.hourLevel[h % HOURS]) r.chart.push_back({s.hourLevel[h % HOURS] / 2.0f, s.hourAwake[h % HOURS] >= 8});
  }
  r.past = past;
  return r;
}

}  // namespace batterylog