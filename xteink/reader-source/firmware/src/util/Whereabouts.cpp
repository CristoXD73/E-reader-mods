#include "Whereabouts.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <HalStorage.h>
#include <Logging.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <atomic>
#include <cmath>
#include <cstdlib>
#include <cstring>

#include "CrossPointSettings.h"
#include "Timezones.h"
#include "activities/RenderLock.h"
#include "network/HttpDownloader.h"

namespace whereabouts {
namespace {
constexpr char FILE_PATH[] = "/.crosspoint/place.json";
// Both answer without an account. They see the internet address and nothing else.
constexpr const char* SERVICES[] = {"https://ipapi.co/json/", "https://ipwho.is/"};
constexpr uint32_t AGAIN_MS = 6UL * 3600 * 1000;
constexpr uint32_t RETRY_MS = 10UL * 60 * 1000;
constexpr uint32_t TASK_STACK = 16 * 1024;
constexpr size_t MAX_ANSWER = 4096;
constexpr float HOME_KM = 250;

struct Zone {
  const char* id;    // IANA name, or its beginning when it ends in '/' or '_'
  const char* name;  // how our entry begins
};
constexpr Zone ZONES[] = {
    {"America/Toronto", "New York"},      {"America/New_York", "New York"},     {"America/Detroit", "New York"},
    {"America/Montreal", "New York"},     {"America/Iqaluit", "New York"},      {"America/Indiana/", "New York"},
    {"America/Kentucky/", "New York"},    {"America/Nassau", "New York"},       {"America/Port-au-Prince", "New York"},
    {"America/Vancouver", "Los Angeles"}, {"America/Los_Angeles", "Los Angeles"}, {"America/Tijuana", "Los Angeles"},
    {"America/Edmonton", "Denver"},       {"America/Denver", "Denver"},         {"America/Boise", "Denver"},
    {"America/Phoenix", "Phoenix"},       {"America/Whitehorse", "Phoenix"},    {"America/Hermosillo", "Phoenix"},
    {"America/Winnipeg", "Chicago"},      {"America/Chicago", "Chicago"},       {"America/Menominee", "Chicago"},
    {"America/North_Dakota/", "Chicago"}, {"America/Regina", "Mexico City"},    {"America/Mexico_City", "Mexico City"},
    {"America/Monterrey", "Mexico City"}, {"America/Costa_Rica", "Mexico City"}, {"America/Guatemala", "Mexico City"},
    {"America/El_Salvador", "Mexico City"}, {"America/Managua", "Mexico City"}, {"America/Halifax", "Halifax"},
    {"America/Moncton", "Halifax"},       {"Atlantic/Bermuda", "Halifax"},      {"America/St_Johns", "St. John's"},
    {"America/Anchorage", "Anchorage"},   {"America/Juneau", "Anchorage"},      {"Pacific/Honolulu", "Honolulu"},
    {"America/Bogota", "Bogota"},         {"America/Lima", "Bogota"},           {"America/Panama", "Bogota"},
    {"America/Jamaica", "Bogota"},        {"America/Cancun", "Bogota"},         {"America/Guayaquil", "Bogota"},
    {"America/Caracas", "Caracas"},       {"America/La_Paz", "Caracas"},        {"America/Puerto_Rico", "Caracas"},
    {"America/Santo_Domingo", "Caracas"}, {"America/Barbados", "Caracas"},      {"America/Santiago", "Santiago"},
    {"America/Argentina/", "Buenos Aires"}, {"America/Buenos_Aires", "Buenos Aires"}, {"America/Montevideo", "Buenos Aires"},
    {"America/Sao_Paulo", "Sao Paulo"},   {"America/Bahia", "Sao Paulo"},       {"America/Fortaleza", "Sao Paulo"},
    {"America/Recife", "Sao Paulo"},      {"Atlantic/Azores", "Azores"},        {"Atlantic/Reykjavik", "UTC"},
    {"Africa/Accra", "UTC"},              {"Africa/Abidjan", "UTC"},            {"Africa/Dakar", "UTC"},
    {"Europe/London", "London"},          {"Europe/Dublin", "London"},          {"Europe/Lisbon", "London"},
    {"Atlantic/Canary", "London"},        {"Atlantic/Madeira", "London"},       {"Europe/Athens", "Athens"},
    {"Europe/Helsinki", "Athens"},        {"Europe/Kiev", "Athens"},            {"Europe/Kyiv", "Athens"},
    {"Europe/Bucharest", "Athens"},       {"Europe/Sofia", "Athens"},           {"Europe/Riga", "Athens"},
    {"Europe/Tallinn", "Athens"},         {"Europe/Vilnius", "Athens"},         {"Asia/Nicosia", "Athens"},
    {"Europe/Istanbul", "Moscow"},        {"Europe/Moscow", "Moscow"},          {"Europe/Minsk", "Moscow"},
    {"Asia/Riyadh", "Moscow"},            {"Asia/Baghdad", "Moscow"},           {"Asia/Qatar", "Moscow"},
    {"Asia/Kuwait", "Moscow"},            {"Europe/", "Berlin"},                {"Africa/Tunis", "Lagos"},
    {"Africa/Algiers", "Lagos"},          {"Africa/Casablanca", "Lagos"},       {"Africa/Lagos", "Lagos"},
    {"Africa/Cairo", "Cairo"},            {"Asia/Jerusalem", "Jerusalem"},      {"Africa/Johannesburg", "Johannesburg"},
    {"Africa/Harare", "Johannesburg"},    {"Africa/Nairobi", "Nairobi"},        {"Africa/Addis_Ababa", "Nairobi"},
    {"Asia/Tehran", "Tehran"},            {"Asia/Dubai", "Dubai"},              {"Asia/Tbilisi", "Dubai"},
    {"Asia/Yerevan", "Dubai"},            {"Asia/Baku", "Dubai"},               {"Asia/Kabul", "Kabul"},
    {"Asia/Karachi", "Karachi"},          {"Asia/Tashkent", "Karachi"},         {"Asia/Almaty", "Karachi"},
    {"Asia/Kolkata", "India"},            {"Asia/Calcutta", "India"},           {"Asia/Colombo", "India"},
    {"Asia/Kathmandu", "Kathmandu"},      {"Asia/Dhaka", "Dhaka"},              {"Asia/Yangon", "Yangon"},
    {"Asia/Bangkok", "Bangkok"},          {"Asia/Jakarta", "Bangkok"},          {"Asia/Ho_Chi_Minh", "Bangkok"},
    {"Asia/Shanghai", "China"},           {"Asia/Hong_Kong", "China"},          {"Asia/Taipei", "China"},
    {"Asia/Macau", "China"},              {"Asia/Singapore", "Singapore"},      {"Asia/Manila", "Singapore"},
    {"Asia/Kuala_Lumpur", "Singapore"},   {"Asia/Makassar", "Singapore"},       {"Australia/Perth", "Perth"},
    {"Asia/Tokyo", "Tokyo"},              {"Asia/Seoul", "Tokyo"},              {"Australia/Darwin", "Darwin"},
    {"Australia/Adelaide", "Adelaide"},   {"Australia/Brisbane", "Brisbane"},   {"Pacific/Guam", "Brisbane"},
    {"Australia/", "Sydney"},             {"Pacific/Auckland", "Auckland"},     {"Pacific/Fiji", "Fiji"},
};

// "-0500", "-05:00" or seconds, in quarter hours.
bool quarterHours(JsonVariantConst flat, JsonVariantConst seconds, int& out) {
  if (seconds.is<int>()) {
    out = seconds.as<int>() / 900;
    return true;
  }
  const char* text = flat | "";
  if ((text[0] != '+' && text[0] != '-') || strlen(text) < 5) return false;
  const int hours = (text[1] - '0') * 10 + text[2] - '0';
  const char* minutes = text + (text[3] == ':' ? 4 : 3);
  out = (hours * 4 + ((minutes[0] - '0') * 10 + minutes[1] - '0') / 15) * (text[0] == '-' ? -1 : 1);
  return true;
}

uint8_t entry(const char* begin) {
  for (size_t i = 0; i < timezones::count(); ++i)
    if (strncmp(timezones::table()[i].name, begin, strlen(begin)) == 0) return static_cast<uint8_t>(i);
  return 255;
}

uint8_t zoneFor(const char* id, const int offset, const bool offsetKnown) {
  for (const auto& zone : ZONES) {
    const size_t length = strlen(zone.id);
    const bool beginning = zone.id[length - 1] == '/';
    if (beginning ? strncmp(id, zone.id, length) == 0 : strcmp(id, zone.id) == 0) return entry(zone.name);
  }
  if (!offsetKnown) return 255;
  // A zone the list does not have: right until its clocks change, and asked again by then.
  for (size_t i = 0; i < timezones::count(); ++i)
    if (timezones::table()[i].stdOffsetQ == offset && strncmp(timezones::table()[i].name, "UTC", 3) == 0)
      return static_cast<uint8_t>(i);
  return 255;
}

float number(JsonVariantConst v) { return v.is<const char*>() ? strtof(v.as<const char*>(), nullptr) : v.as<float>(); }

bool understand(const std::string& answer, Place& out) {
  JsonDocument doc;
  if (deserializeJson(doc, answer)) return false;
  const JsonVariantConst zone = doc["timezone"];
  const char* id = zone.is<const char*>() ? zone.as<const char*>() : (zone["id"] | "");
  const char* city = doc["city"] | "";
  if (!id[0] || !city[0] || doc["latitude"].isNull() || doc["longitude"].isNull()) return false;
  int offset = 0;
  const bool offsetKnown = quarterHours(doc["utc_offset"], zone["offset"], offset);
  out.city = city;
  out.lat = number(doc["latitude"]);
  out.lon = number(doc["longitude"]);
  out.zone = zoneFor(id, offset, offsetKnown);
  return out.zone != 255 && out.lat >= -90 && out.lat <= 90 && out.lon >= -180 && out.lon <= 180;
}

enum class Ask : uint8_t { Idle, Running, Found, Failed };
std::atomic<Ask> ask{Ask::Idle};
Place found;  // the task writes it while Running, the loop reads it once Found
Place known;
Place home;
bool loaded = false;
bool due = true;
uint32_t nextAt = 0;

void askTask(void*) {
  bool good = false;
  for (const char* service : SERVICES) {
    std::string answer;
    if (HttpDownloader::fetchUrl(service, [&answer](const uint8_t* data, const size_t len) {
          if (answer.size() + len > MAX_ANSWER) return false;
          answer.append(reinterpret_cast<const char*>(data), len);
          return true;
        }) &&
        understand(answer, found)) {
      good = true;
      break;
    }
  }
  ask = good ? Ask::Found : Ask::Failed;
  vTaskDelete(nullptr);
}

void load() {
  if (loaded) return;
  loaded = true;
  if (!Storage.exists(FILE_PATH)) return;
  JsonDocument doc;
  if (deserializeJson(doc, Storage.readFile(FILE_PATH))) return;
  const auto take = [](JsonVariantConst from, Place& to) {
    to.city = from["city"] | "";
    to.lat = from["lat"] | 0.0f;
    to.lon = from["lon"] | 0.0f;
    to.zone = from["zone"] | 255;
  };
  take(doc, known);
  take(doc["home"], home);
}

bool save() {
  JsonDocument doc;
  const auto put = [](JsonObject to, const Place& from) {
    to["city"] = from.city;
    to["lat"] = from.lat;
    to["lon"] = from.lon;
    to["zone"] = from.zone;
  };
  put(doc.to<JsonObject>(), known);
  if (!home.city.empty()) put(doc["home"].to<JsonObject>(), home);
  String text;
  serializeJson(doc, text);
  if (Storage.writeFile(FILE_PATH, text)) return true;
  LOG_ERR("PLACE", "Cannot remember the place");
  return false;
}

bool atHome(const Place& place) {
  if (home.city.empty() || place.zone != home.zone) return false;
  const float north = (place.lat - home.lat) * 111.2f;
  const float east = (place.lon - home.lon) * 111.2f * std::cos(home.lat * 0.0174533f);
  return north * north + east * east < HOME_KM * HOME_KM;
}
}  // namespace

bool here(Place& out) {
  load();
  if (known.city.empty() || known.zone != timezones::activeIndex()) return false;
  out = known;
  return true;
}

bool setHome(const Place& place) {
  RenderLock lock;
  load();
  home = place;
  home.zone = timezones::activeIndex();
  if (atHome(known) || known.city.empty()) known = home;
  return save();
}

bool asking() { return ask == Ask::Running; }

bool tick() {
  switch (ask.load()) {
    case Ask::Running:
      return false;
    case Ask::Failed:
      ask = Ask::Idle;
      nextAt = millis() + RETRY_MS;
      LOG_INF("PLACE", "No answer; again later");
      return false;
    case Ask::Found: {
      ask = Ask::Idle;
      due = false;
      nextAt = millis() + AGAIN_MS;
      RenderLock lock;  // the home page reads the place while it draws
      load();
      if (atHome(found)) found = home;
      const bool moved = found.zone != known.zone;
      if (!moved && found.city == known.city) return false;
      known = found;
      save();
      // A zone picked by hand stays until the reader turns up in another one.
      if (moved && SETTINGS.clockTimezone != known.zone) {
        SETTINGS.clockTimezone = known.zone;
        SETTINGS.saveToFile();
        timezones::applyToClock();
      }
      LOG_INF("PLACE", "A new place, clock on %s", timezones::table()[known.zone].name);
      return true;
    }
    case Ask::Idle:
      break;
  }
  if (nextAt != 0 && static_cast<int32_t>(millis() - nextAt) < 0) return false;
  if (!due && nextAt == 0) return false;
  ask = Ask::Running;
  if (xTaskCreate(askTask, "Whereabouts", TASK_STACK, nullptr, 1, nullptr) != pdPASS) ask = Ask::Failed;
  return false;
}

void offline() {
  if (!due) nextAt = 0;
  due = true;
}
}  // namespace whereabouts
