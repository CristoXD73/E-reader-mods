#include "FindMyActivity.h"

#include <ArduinoJson.h>
#include <GfxRenderer.h>
#include <HalClock.h>
#include <HalDisplay.h>
#include <HalPowerManager.h>
#include <HalStorage.h>
#include <Logging.h>
#include <WiFi.h>
#include <esp_crt_bundle.h>
#include <esp_http_client.h>

#include <algorithm>

#include "Beacon.h"
#include "FindMyArt.h"
#include "MappedInputManager.h"
#include "fontIds.h"

namespace {
constexpr char LAST_FILE[] = "/Location/findmy.json";
constexpr char PLACES_FILE[] = "/Location/places.json";
constexpr char TEXT_FILE[] = "/Location/Last known location.txt";
constexpr char SERVICE[] = "https://ipwho.is/?fields=success,city,region,country,latitude,longitude,timezone";
constexpr int PIN_X = 140, PIN_Y = 144, PIN = 200;  // steps of 8: the panel refreshes whole bytes
constexpr int SWING_MS = 1670, PICTURES = 12;
constexpr int FIND_Y = 568, MARK_Y = 656, NAMES_Y = 200, NAMES_STEP = 96, BUTTON_X = 40, BUTTON_W = 400, BUTTON_H = 72;
constexpr const char* NAMES[] = {"Home", "Work", "School", "A friend's place"};
constexpr size_t MAX_NETWORKS = 24;

bool onButton(const int top, const int x, const int y) {
  return x >= BUTTON_X && x < BUTTON_X + BUTTON_W && y >= top && y < top + BUTTON_H;
}
bool onBack(const int x, const int y) { return x < 90 && y >= 30 && y < 92; }
}  // namespace

// --- The search: a task of its own. It may outlive the page, so both hold on to it. -------------

struct FindMyActivity::Search {
  std::vector<std::string> networks;
  Fix fix;
  bool joined = false, answered = false;
  std::atomic<bool> done{false};
};

namespace {
using Search = FindMyActivity::Search;
std::weak_ptr<Search> running;

bool ask(std::string& answer) {
  esp_http_client_config_t config = {};
  config.url = SERVICE;
  config.timeout_ms = 8000;
  config.crt_bundle_attach = esp_crt_bundle_attach;
  config.user_agent = "FindMyReader/1.0";
  esp_http_client_handle_t client = esp_http_client_init(&config);
  if (!client) return false;
  bool ok = false;
  if (esp_http_client_open(client, 0) == ESP_OK) {
    esp_http_client_fetch_headers(client);
    char part[256];
    int got;
    while (answer.size() < 4096 && (got = esp_http_client_read(client, part, sizeof(part))) > 0) answer.append(part, got);
    ok = esp_http_client_get_status_code(client) == 200 && !answer.empty();
    LOG_INF("FIND", "Place service: status %d", esp_http_client_get_status_code(client));
  } else {
    LOG_ERR("FIND", "Place service not reached");
  }
  esp_http_client_close(client);
  esp_http_client_cleanup(client);
  return ok;
}

bool connected() { return WiFi.getMode() != WIFI_MODE_NULL && WiFi.status() == WL_CONNECTED; }

// The link to the PC looks after the Wi-Fi; this only listens, and turns the radio on by itself where no known network is.
void work(void* argument) {
  const std::unique_ptr<std::shared_ptr<Search>> held(static_cast<std::shared_ptr<Search>*>(argument));
  Search& s = **held;
  const uint32_t from = millis();
  while (!connected() && millis() - from < 12000) vTaskDelay(pdMS_TO_TICKS(100));
  s.joined = connected();
  const bool ownRadio = WiFi.getMode() == WIFI_MODE_NULL;
  if (ownRadio) WiFi.mode(WIFI_STA);
  int heard = -1;
  for (int i = 0; i < 3 && heard < 0; ++i) {
    heard = WiFi.scanNetworks(false, true);
    if (heard < 0) vTaskDelay(pdMS_TO_TICKS(1500));
  }
  std::vector<std::pair<int, int>> order;
  for (int i = 0; i < heard; ++i) order.emplace_back(-WiFi.RSSI(i), i);
  std::sort(order.begin(), order.end());
  for (const auto& [signal, i] : order) {
    if (s.networks.size() >= MAX_NETWORKS) break;
    s.networks.emplace_back(WiFi.BSSIDstr(i).c_str());
  }
  WiFi.scanDelete();
  if (ownRadio && !connected()) WiFi.mode(WIFI_OFF);
  LOG_INF("FIND", "%d networks heard after %lu ms, joined %d", heard, millis() - from, s.joined);
  if (s.joined) {
    std::string answer;
    JsonDocument doc;
    if (ask(answer) && !deserializeJson(doc, answer) && (doc["success"] | true) && (doc["city"] | "")[0]) {
      s.fix.city = doc["city"] | "";
      s.fix.region = doc["region"] | "";
      s.fix.country = doc["country"] | "";
      s.fix.lat = doc["latitude"] | 0.0;
      s.fix.lon = doc["longitude"] | 0.0;
      s.fix.offset = doc["timezone"]["offset"] | 0;
      s.answered = true;
    }
  }
  LOG_INF("FIND", "Search done after %lu ms, spare stack %u", millis() - from,
          static_cast<unsigned>(uxTaskGetStackHighWaterMark(nullptr)));
  s.done = true;
}

void workTask(void* argument) {
  work(argument);  // everything of its own is gone before the task ends
  vTaskDelete(nullptr);
}

bool read(const char* path, JsonDocument& doc) {
  std::string raw;
  return Storage.exists(path) && Storage.readFileToString("FIND", path, 32 * 1024, raw) && !deserializeJson(doc, raw);
}

bool save(const char* path, const JsonDocument& doc) {
  String raw;
  serializeJsonPretty(doc, raw);
  return Storage.writeFile(path, raw);
}

std::string when(const FindMyActivity::Fix& f) {
  if (f.at <= 0) return "";
  const time_t local = static_cast<time_t>(f.at + f.offset);
  struct tm t;
  gmtime_r(&local, &t);
  char text[40];
  strftime(text, sizeof(text), "%a %b %e, %I:%M %p", &t);
  return text;
}
}  // namespace

// --- Main loop ----------------------------------------------------------------------------

void FindMyActivity::onEnter() {
  Activity::onEnter();
  {
    RenderLock lock;
    renderer.setOrientation(GfxRenderer::Orientation::Portrait);
  }
  load();
  find();
}

void FindMyActivity::change(const View next) {
  {
    RenderLock lock;
    view = next;
    pictures = 0;
  }
  requestUpdate(true);
}

void FindMyActivity::leave() {
  if (activityManager.somethingBehind()) return finish();
  onGoHome();
}

void FindMyActivity::find() {
  problem.clear();
  powerManager.setPowerSaving(false);
  search = running.lock();
  if (!search) {
    search = std::make_shared<Search>();
    running = search;
    auto* held = new std::shared_ptr<Search>(search);
    if (xTaskCreatePinnedToCore(workTask, "find", 16 * 1024, held, 1, nullptr, 0) != pdPASS) {
      delete held;
      search->done = true;
    }
  }
  startedAt = millis();
  drawn = false;
  change(View::Searching);
}

void FindMyActivity::searchEnded() {
  const auto s = std::move(search);
  search.reset();
  RenderLock lock;
  around = s->networks;
  const Marked* place = recognise();
  if (s->answered || place) {
    Fix now = s->answered ? s->fix : last;
    now.place = place ? place->name : "";
    time_t utc = 0;
    now.at = halClock.utcNow(utc) && utc > 1735689600 ? utc : 0;
    last = now;
    if (!saveLast()) problem = "Could not save it on the card.";
  } else {
    problem = s->joined ? "The place service did not answer. This is the last known one."
                        : "No known Wi-Fi here. This is the last known place.";
  }
  LOG_INF("FIND", "%d pictures. Place known %d, town known %d, networks %u", pictures, place != nullptr, s->answered,
          static_cast<unsigned>(around.size()));
}

void FindMyActivity::loop() {
  int x = 0, y = 0;
  const bool tapped = mappedInput.wasScreenTapped(x, y);
  const bool back = mappedInput.wasReleased(MappedInputManager::Button::Back) || (tapped && onBack(x, y));
  if (view == View::Searching) {
    if (back) return leave();
    if (search->done && millis() - startedAt > SWING_MS * 2) {
      searchEnded();
      change(View::Main);
    } else if (drawn.exchange(false)) {
      requestUpdate(true);
    }
    return;
  }
  if (back) {
    if (view == View::Main) return leave();
    return change(View::Main);
  }
  if (!tapped) return;
  if (view == View::Main) {
    if (onButton(FIND_Y, x, y)) return find();
    if (onButton(MARK_Y, x, y)) return change(View::Names);
    return;
  }
  for (int i = 0; i < 4; ++i)
    if (onButton(NAMES_Y + i * NAMES_STEP, x, y)) return mark(NAMES[i]);
}

void FindMyActivity::mark(const char* name) {
  {
    RenderLock lock;
    if (around.empty()) {
      problem = "No Wi-Fi heard here, so it cannot be recognised.";
    } else {
      places.erase(std::remove_if(places.begin(), places.end(), [&](const Marked& p) { return p.name == name; }), places.end());
      places.push_back({name, around});
      last.place = name;
      problem = savePlaces() && saveLast() ? "" : "Could not save it on the card.";
    }
  }
  change(View::Main);
}

// The marked place whose networks are heard again. A router or two may have gone since.
const FindMyActivity::Marked* FindMyActivity::recognise() const {
  const Marked* best = nullptr;
  float bestShare = 0;
  for (const auto& p : places) {
    int common = 0;
    for (const auto& n : p.networks) common += std::count(around.begin(), around.end(), n) > 0;
    const size_t fewer = std::min(p.networks.size(), around.size());
    if (!fewer) continue;
    const float share = static_cast<float>(common) / fewer;
    if (common >= std::min<int>(2, fewer) && share >= 0.3f && share > bestShare) best = &p, bestShare = share;
  }
  return best;
}

void FindMyActivity::load() {
  JsonDocument doc;
  if (read(LAST_FILE, doc)) {
    last.place = doc["place"] | "";
    last.city = doc["city"] | "";
    last.region = doc["region"] | "";
    last.country = doc["country"] | "";
    last.lat = doc["lat"] | 0.0;
    last.lon = doc["lon"] | 0.0;
    last.at = doc["at"] | 0LL;
    last.offset = doc["offset"] | 0;
  }
  JsonDocument marked;
  if (!read(PLACES_FILE, marked)) return;
  for (JsonObjectConst p : marked["places"].as<JsonArrayConst>()) {
    Marked m{p["name"] | "", {}};
    for (JsonVariantConst n : p["networks"].as<JsonArrayConst>()) m.networks.emplace_back(n | "");
    if (!m.name.empty()) places.push_back(std::move(m));
  }
}

bool FindMyActivity::saveLast() const {
  Storage.ensureDirectoryExists("/Location");
  JsonDocument doc;
  doc["place"] = last.place;
  doc["city"] = last.city;
  doc["region"] = last.region;
  doc["country"] = last.country;
  doc["lat"] = last.lat;
  doc["lon"] = last.lon;
  doc["at"] = last.at;
  doc["offset"] = last.offset;
  std::string text = "Last known location of this reader\n\n";
  if (!last.place.empty()) text += last.place + "\n";
  text += last.city + ", " + last.region + ", " + last.country + "\n" + when(last) + "\n";
  const bool kept = save(LAST_FILE, doc);
  return Storage.writeFile(TEXT_FILE, String(text.c_str())) && kept;
}

bool FindMyActivity::savePlaces() const {
  Storage.ensureDirectoryExists("/Location");
  JsonDocument doc;
  for (const auto& p : places) {
    JsonObject o = doc["places"].add<JsonObject>();
    o["name"] = p.name;
    for (const auto& n : p.networks) o["networks"].add(n);
  }
  return save(PLACES_FILE, doc);
}

// --- Render task --------------------------------------------------------------------------

void FindMyActivity::button(const int y, const char* label, const bool filled) const {
  if (filled) renderer.fillRoundedRect(BUTTON_X, y, BUTTON_W, BUTTON_H, 16, Color::Black);
  else renderer.drawRoundedRect(BUTTON_X, y, BUTTON_W, BUTTON_H, 3, 16, true);
  const int w = renderer.getTextWidth(UI_12_FONT_ID, label, EpdFontFamily::BOLD);
  renderer.drawText(UI_12_FONT_ID, BUTTON_X + (BUTTON_W - w) / 2, y + (BUTTON_H - renderer.getLineHeight(UI_12_FONT_ID)) / 2, label,
                    !filled, EpdFontFamily::BOLD);
}

void FindMyActivity::header(const char* title) const {
  renderer.clearScreen();
  for (int i = 0; i < 3; ++i) {
    renderer.drawLine(25, 60 + i, 46, 60 + i);
    renderer.drawLine(25, 61 + i, 34, 52 + i);
    renderer.drawLine(25, 61 + i, 34, 70 + i);
  }
  renderer.drawText(UI_12_FONT_ID, 58, 61 - renderer.getLineHeight(UI_12_FONT_ID) / 2, title, true, EpdFontFamily::BOLD);
  char battery[12];
  snprintf(battery, sizeof(battery), "%u%%", static_cast<unsigned>(powerManager.getBatteryPercentage()));
  renderer.drawText(SMALL_FONT_ID, 456 - renderer.getTextWidth(SMALL_FONT_ID, battery), 12, battery);
  renderer.fillRect(0, 91, 480, 3);
}

void FindMyActivity::centered(const int font, const int y, const std::string& text, const bool bold) const {
  const auto style = bold ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
  renderer.drawCenteredText(font, y, renderer.truncatedText(font, text.c_str(), 440, style).c_str(), true, style);
}

void FindMyActivity::pin(const int picture, const bool whole) const {
  renderer.fillRect(PIN_X, PIN_Y, PIN, PIN, false);
  renderer.drawIcon(FindMySearch200[picture], PIN_X, PIN_Y, PIN);
  display.setAnimation(HalDisplay::Animation::Draw);
  whole ? renderer.displayBuffer(HalDisplay::FAST_REFRESH) : renderer.displayWindow(PIN_X, PIN_Y, PIN, PIN);
  display.setAnimation(HalDisplay::Animation::Off);
}

void FindMyActivity::render(RenderLock&&) {
  if (view == View::Searching) {
    if (pictures == 0) {
      header("Find my Xteink");
      centered(NOTOSANS_18_FONT_ID, 372, "Looking around", true);
      centered(UI_12_FONT_ID, 426, "Listening for the Wi-Fi nearby");
      renderer.drawIcon(FindMySearch200[0], PIN_X, PIN_Y, PIN);
      renderer.displayBuffer(HalDisplay::HALF_REFRESH);
      pin(0, true);  // the first one only prepares the fast mode
      startedAt = millis();
      lastPicture = 0;
    }
    // The picture for the moment it will be seen: a slow panel skips some, the swing keeps its pace.
    const unsigned long from = millis();
    pin((from - startedAt + lastPicture / 2) % SWING_MS * PICTURES / SWING_MS, false);
    lastPicture = millis() - from;
    ++pictures;
    drawn = true;
    return;
  }
  if (view == View::Names) {
    header("What is this place?");
    centered(UI_10_FONT_ID, 128, "Recognised later by the Wi-Fi around it.");
    for (int i = 0; i < 4; ++i) button(NAMES_Y + i * NAMES_STEP, NAMES[i], false);
    renderer.displayBuffer(HalDisplay::FAST_REFRESH);
    return;
  }
  header("Find my Xteink");
  renderer.drawIcon(last.known() ? FindMySpot200 : FindMyGlobe200, PIN_X, PIN_Y, PIN);
  if (last.known()) {
    const std::string town = last.city + (last.region.empty() ? "" : ", " + last.region);
    centered(NOTOSANS_18_FONT_ID, 372, last.place.empty() ? last.city : last.place, true);
    centered(UI_12_FONT_ID, 426, last.place.empty() ? last.region : town);
    centered(UI_10_FONT_ID, 464, when(last));
  } else {
    centered(NOTOSANS_18_FONT_ID, 372, "Not found yet", true);
  }
  if (!problem.empty()) centered(UI_10_FONT_ID, 508, problem);
  button(FIND_Y, "Find it now", true);
  button(MARK_Y, "Mark this place", false);
  if (findbeacon::ready()) centered(SMALL_FONT_ID, 752, "Asleep, it can also be found by iPhones that pass by");
  renderer.displayBuffer(HalDisplay::HALF_REFRESH);
}