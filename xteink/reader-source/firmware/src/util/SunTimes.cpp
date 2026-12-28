#include "SunTimes.h"

#include <HalClock.h>

#include <cmath>
#include <cstring>

#include "Timezones.h"
#include "Whereabouts.h"

namespace suntimes {
namespace {
struct Place {
  const char* zone;  // how the entry in the time zone list begins
  const char* city;
  float lat;
  float lon;
};
constexpr Place PLACES[] = {
    {"Honolulu", "Honolulu", 21.31f, -157.86f},   {"Anchorage", "Anchorage", 61.22f, -149.90f},
    {"Los Angeles", "Los Angeles", 34.05f, -118.24f}, {"Denver", "Denver", 39.74f, -104.99f},
    {"Phoenix", "Phoenix", 33.45f, -112.07f},     {"Chicago", "Chicago", 41.88f, -87.63f},
    {"Mexico City", "Mexico City", 19.43f, -99.13f}, {"New York", "New York", 40.71f, -74.01f},
    {"Bogota", "Bogota", 4.71f, -74.07f},         {"Halifax", "Halifax", 44.65f, -63.58f},
    {"St. John's", "St. John's", 47.56f, -52.71f}, {"Sao Paulo", "Sao Paulo", -23.55f, -46.63f},
    {"London", "London", 51.51f, -0.13f},         {"Berlin", "Berlin", 52.52f, 13.41f},
    {"Athens", "Athens", 37.98f, 23.73f},         {"Cairo", "Cairo", 30.04f, 31.24f},
    {"India", "New Delhi", 28.61f, 77.21f},       {"China", "Beijing", 39.90f, 116.41f},
    {"Tokyo", "Tokyo", 35.68f, 139.69f},          {"Sydney", "Sydney", -33.87f, 151.21f},
    {"Auckland", "Auckland", -36.85f, 174.76f},
};
constexpr double RAD = 0.017453292519943295;

// Minutes after midnight UTC (may lie outside 0..1440), or NAN; the usual almanac formula.
double event(const float lat, const float lon, const int dayOfYear, const bool rise) {
  const double lngHour = lon / 15.0;
  const double t = dayOfYear + ((rise ? 6 : 18) - lngHour) / 24.0;
  const double m = 0.9856 * t - 3.289;
  double l = std::fmod(m + 1.916 * std::sin(m * RAD) + 0.020 * std::sin(2 * m * RAD) + 282.634 + 720.0, 360.0);
  double ra = std::fmod(std::atan(0.91764 * std::tan(l * RAD)) / RAD + 360.0, 360.0);
  ra += std::floor(l / 90.0) * 90.0 - std::floor(ra / 90.0) * 90.0;
  const double sinDec = 0.39782 * std::sin(l * RAD);
  const double cosDec = std::cos(std::asin(sinDec));
  const double cosH = (std::cos(90.833 * RAD) - sinDec * std::sin(lat * RAD)) / (cosDec * std::cos(lat * RAD));
  if (cosH > 1 || cosH < -1) return NAN;
  const double h = (rise ? 360.0 - std::acos(cosH) / RAD : std::acos(cosH) / RAD) / 15.0;
  return (h + ra / 15.0 - 0.06571 * t - 6.622 - lngHour) * 60.0;
}

int toLocal(const double utcMinutes, const int offset) {
  if (std::isnan(utcMinutes)) return -1;
  const int minutes = static_cast<int>(std::lround(utcMinutes)) + offset;
  return ((minutes % 1440) + 1440) % 1440;
}
}  // namespace

bool today(Sun& out) {
  struct tm local{};
  time_t now = 0;
  if (!halClock.localTime(local) || !halClock.utcNow(now) || local.tm_year < 125) return false;
  whereabouts::Place place;
  if (!whereabouts::here(place)) {
    const char* zone = timezones::table()[timezones::activeIndex()].name;
    for (const auto& p : PLACES) {
      if (strncmp(zone, p.zone, strlen(p.zone)) != 0) continue;
      place.city = p.city;
      place.lat = p.lat;
      place.lon = p.lon;
    }
    if (place.city.empty()) return false;
  }
  struct tm utc{};
  gmtime_r(&now, &utc);
  int offset = (local.tm_hour - utc.tm_hour) * 60 + local.tm_min - utc.tm_min;
  if (local.tm_yday != utc.tm_yday) offset += (local.tm_year != utc.tm_year ? local.tm_year > utc.tm_year : local.tm_yday > utc.tm_yday) ? 1440 : -1440;
  out.rise = toLocal(event(place.lat, place.lon, local.tm_yday + 1, true), offset);
  out.set = toLocal(event(place.lat, place.lon, local.tm_yday + 1, false), offset);
  out.city = std::move(place.city);
  return true;
}
}  // namespace suntimes
