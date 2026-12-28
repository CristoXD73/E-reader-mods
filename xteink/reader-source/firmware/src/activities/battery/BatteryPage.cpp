#include "BatteryPage.h"

#include <GfxRenderer.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ctime>

#include "BatteryArt.h"
#include "fontIds.h"

namespace batterypage {
namespace {
using batterylog::Report;
using batterylog::Row;
using batterylog::User;
using batterylog::Part;
constexpr int LEFT = 24, RIGHT = 456, WIDE = RIGHT - LEFT, TEXT_X = 80;
constexpr auto BOLD = EpdFontFamily::BOLD;
constexpr auto PLAIN = EpdFontFamily::REGULAR;

struct Pen {
  const GfxRenderer& r;

  int text(const int font, const int x, const int y, const std::string& t, const EpdFontFamily::Style style = PLAIN, const int width = WIDE,
           const bool black = true) const {
    const std::string fits = r.truncatedText(font, t.c_str(), width, style);
    r.drawText(font, x, y, fits.c_str(), black, style);
    return x + r.getTextWidth(font, fits.c_str(), style);
  }
  void right(const int font, const int y, const std::string& t, const EpdFontFamily::Style style = PLAIN) const {
    r.drawText(font, RIGHT - r.getTextWidth(font, t.c_str(), style), y, t.c_str(), true, style);
  }
  void middle(const int font, const int y, const std::string& t, const EpdFontFamily::Style style = PLAIN) const {
    r.drawCenteredText(font, y, r.truncatedText(font, t.c_str(), WIDE, style).c_str(), true, style);
  }
  void bits(const uint8_t* data, const int x, const int y, const int w, const int h) const {
    const int line = (w + 7) / 8;
    for (int row = 0; row < h; ++row)
      for (int i = 0; i < w; ++i)
        if (!(data[row * line + i / 8] >> (7 - i % 8) & 1)) r.drawPixel(x + i, y + row);
  }
  // A track with the share of it that is filled.
  void bar(const int x, const int y, const int w, const int h, const float share) const {
    r.fillRoundedRect(x, y, w, h, h / 2, Color::LightGray);
    const int full = std::clamp<int>(std::lround(w * share), h, w);
    r.fillRoundedRect(x, y, full, h, h / 2, Color::Black);
  }
};

std::string number(const char* format, const float value) {
  char text[24];
  snprintf(text, sizeof(text), format, static_cast<double>(value));
  return text;
}
std::string percent(const float value) { return value < 0.005f ? "0 %" : value < 0.095f ? "0.1 %" : number(value < 9.95f ? "%.1f %%" : "%.0f %%", value); }
std::string lasting(const uint32_t seconds) {
  const uint32_t minutes = (seconds + 30) / 60;
  if (minutes < 1) return "less than a minute";
  if (minutes < 60) return std::to_string(minutes) + " min";
  if (minutes < 48 * 60) return std::to_string(minutes / 60) + " h" + (minutes % 60 ? " " + std::to_string(minutes % 60) + " min" : "");
  return std::to_string((minutes + 720) / 1440) + " days";
}
std::string days(const float d) {
  if (d < 1.9f) return std::to_string(std::max<int>(1, std::lround(d * 24))) + " hours";
  return (d < 9.5f ? number("%.1f", d) : std::to_string(std::lround(d))) + " days";
}
std::string when(const uint32_t utc, const char* format) {
  const time_t t = utc;
  struct tm local;
  localtime_r(&t, &local);
  char text[40];
  strftime(text, sizeof(text), format, &local);
  std::string t2 = text;
  for (size_t two; (two = t2.find("  ")) != std::string::npos;) t2.erase(two, 1);
  return t2;
}
std::string times(const uint32_t n, const char* one, const char* many) {
  return n == 1 ? one : std::to_string(n) + " " + many;
}

bool inBackground(const int user) {
  return user == static_cast<int>(User::Signal) || user == static_cast<int>(User::PcLink) || user == static_cast<int>(User::Asleep);
}
const char* nameOf(const bool users, const int what) { return users ? name(static_cast<User>(what)) : name(static_cast<Part>(what)); }

std::string caption(const Row& row, const bool users) {
  if (!users) {
    if (row.what == static_cast<int>(Part::Sleep)) return "the chip, ready to wake up";
    if (row.shares.empty()) return "";
    return "most for " + std::string(name(static_cast<User>(row.shares[0].first)));
  }
  if (row.what == static_cast<int>(User::Signal)) return "sent " + times(row.times, "once", "times while asleep");
  if (row.what == static_cast<int>(User::PcLink)) return "Wi-Fi and listening, " + lasting(row.seconds);
  std::string t = lasting(row.seconds);
  if (row.seconds >= 300) t += ", " + percent(row.used * 3600 / row.seconds) + " an hour";
  return t;
}

void header(const Pen& pen, const std::string& title) {
  const GfxRenderer& r = pen.r;
  r.clearScreen();
  for (int i = 0; i < 3; ++i) {
    r.drawLine(25, 60 + i, 46, 60 + i);
    r.drawLine(25, 61 + i, 34, 52 + i);
    r.drawLine(25, 61 + i, 34, 70 + i);
  }
  pen.text(UI_12_FONT_ID, 58, 61 - r.getLineHeight(UI_12_FONT_ID) / 2, title, BOLD, 390);
  r.fillRect(0, 91, 480, 3);
}

// The level in tall figures; returns where it ends.
int level(const Pen& pen, const float value, const int y) {
  const std::string digits = std::to_string(std::clamp<int>(std::lround(value), 0, 100));
  int x = LEFT - 4;
  for (const char c : digits) {
    pen.bits(figures[c - '0'], x, y, figureW[c - '0'], FIGURE_H);
    x += figureW[c - '0'];
  }
  return pen.text(NOTOSANS_18_FONT_ID, x + 6, y + FIGURE_H - 40, "%", BOLD);
}

void chart(const Pen& pen, const Report& report, const int top, const int height) {
  const GfxRenderer& r = pen.r;
  for (const int part : {0, 50}) {
    const int y = top + height * part / 100;
    for (int x = LEFT; x < RIGHT; x += 6) r.fillRect(x, y, 2, 1);
  }
  const int hours = report.chart.size();
  const int room = std::max(hours, 24);  // a young chart starts at the left and leaves room for the day
  for (int i = 0; i < hours; ++i) {
    const int x0 = LEFT + WIDE * i / room, x1 = LEFT + WIDE * (i + 1) / room;
    const int gap = x1 - x0 >= 5 ? 2 : 0;
    const int h = std::max<int>(2, std::lround(height * report.chart[i].level / 100));
    if (report.chart[i].awake) r.fillRect(x0, top + height - h, x1 - x0 - gap, h);
    else r.fillRectDither(x0, top + height - h, x1 - x0 - gap, h, Color::LightGray);
  }
  r.fillRect(LEFT, top + height, WIDE, 2);
  const int y = top + height + 6;
  if (report.since) pen.text(SMALL_FONT_ID, LEFT, y, when(std::max<uint32_t>(report.since, report.since ? time(nullptr) - hours * 3600 : 0), "%a %l %p"));
  // What the two kinds of bars are.
  int x = 196;
  r.fillRect(x, y + 5, 12, 12);
  x = pen.text(SMALL_FONT_ID, x + 18, y, "used") + 18;
  r.fillRectDither(x, y + 5, 12, 12, Color::LightGray);
  pen.text(SMALL_FONT_ID, x + 18, y, "asleep");
  pen.right(SMALL_FONT_ID, y, "now");
}

void split(const Pen& pen, const Report& report, const int y) {
  const GfxRenderer& r = pen.r;
  const float extra = report.used > 0 ? report.extra / report.used : 0;
  pen.text(UI_10_FONT_ID, LEFT, y, "Normal use " + percent(report.used - report.extra), BOLD);
  pen.right(UI_10_FONT_ID, y, "Extras " + percent(report.extra), BOLD);
  const int top = y + 28, h = 16;
  if (report.used < 0.05f) return r.drawRect(LEFT, top, WIDE, h, 2, true);
  const int edge = LEFT + std::clamp<int>(std::lround(WIDE * (1 - extra)), 10, WIDE - 10);
  r.fillRect(LEFT, top, edge - LEFT - 2, h);
  r.drawRect(edge + 1, top, RIGHT - edge - 1, h, 2, true);
  for (int x = edge + 1 - h; x < RIGHT; x += 7)  // hatched
    for (int k = 0; k < h; ++k)
      for (int w = 0; w < 2; ++w)
        if (x + k + w > edge && x + k + w < RIGHT) r.drawPixel(x + k + w, top + h - 1 - k);
}

void tabs(const Pen& pen, const Report& report, const View::Tab chosen) {
  const GfxRenderer& r = pen.r;
  constexpr const char* names[] = {"Apps", "Hardware", "Earlier"};
  const int count = report.past.empty() ? 2 : 3;
  for (int i = 0; i < count; ++i) {
    const int x0 = LEFT + WIDE * i / count, w = WIDE / count;
    const bool on = i == static_cast<int>(chosen);
    const auto style = on ? BOLD : PLAIN;
    r.drawText(UI_10_FONT_ID, x0 + (w - r.getTextWidth(UI_10_FONT_ID, names[i], style)) / 2, TABS_Y + 9, names[i], true, style);
    if (on) r.fillRect(x0, TABS_Y + TABS_H - 4, w, 4);
  }
  r.fillRect(LEFT, TABS_Y + TABS_H - 1, WIDE, 1);
}

void pageDots(const Pen& pen, const int page, const int count) {
  if (count < 2) return;
  for (int i = 0; i < count; ++i) {
    const int x = 240 - (count * 30 - 8) / 2 + i * 30;
    if (i == page) pen.r.fillRect(x, 781, 22, 5);
    else pen.r.drawRect(x, 781, 22, 5, 1, true);
  }
}

void row(const Pen& pen, const int y, const uint8_t* icon, const std::string& title, const std::string& value, const float share,
         const std::string& below) {
  pen.bits(icon, LEFT, y + 10, 40, 40);
  pen.text(UI_10_FONT_ID, TEXT_X, y + 2, title, BOLD, 280);
  pen.right(UI_10_FONT_ID, y + 2, value, BOLD);
  pen.bar(TEXT_X, y + 27, RIGHT - TEXT_X, 7, share);
  pen.text(SMALL_FONT_ID, TEXT_X, y + 37, below, PLAIN, RIGHT - TEXT_X);
}

void list(const Pen& pen, const Report& report, const View& view) {
  const bool users = view.tab == View::Tab::Apps;
  const auto& rows = users ? report.users : report.parts;
  if (rows.empty()) {
    pen.middle(UI_12_FONT_ID, 540, "Measuring has just begun", BOLD);
    pen.middle(UI_10_FONT_ID, 578, "The first figures come as soon as");
    pen.middle(UI_10_FONT_ID, 604, "a little of the battery is gone.");
    return;
  }
  for (int i = 0; i < ROWS && view.page * ROWS + i < static_cast<int>(rows.size()); ++i) {
    const Row& item = rows[view.page * ROWS + i];
    row(pen, ROW_Y + i * ROW_H, (users ? userIcons40 : partIcons40)[item.what], nameOf(users, item.what), percent(item.used),
        item.used / rows[0].used, caption(item, users));
  }
}

void earlier(const Pen& pen, const Report& report, const View& view) {
  for (int i = 0; i < ROWS && view.page * ROWS + i < static_cast<int>(report.past.size()); ++i) {
    const auto& p = report.past[view.page * ROWS + i];
    const float perDay = p.used / ((p.to - p.from) / 86400.0f);
    row(pen, ROW_Y + i * ROW_H, userIcons40[static_cast<int>(User::Battery)], when(p.from, "%b %e") + " to " + when(p.to, "%b %e"),
        days(100 / perDay) + " a charge", std::min(1.0f, p.extra / p.used),
        "extras " + percent(p.extra * 100 / p.used) + " of it, read for " + lasting(p.bookSeconds));
  }
}

void details(const Pen& pen, const Report& report, const View& view) {
  const bool users = view.tab == View::Tab::Apps;
  const auto& rows = users ? report.users : report.parts;
  if (view.opened >= static_cast<int>(rows.size())) return;
  const Row& item = rows[view.opened];
  header(pen, nameOf(users, item.what));
  pen.bits((users ? userIcons80 : partIcons80)[item.what], LEFT, 116, 80, 80);
  pen.text(NOTOSANS_18_FONT_ID, 126, 116, percent(item.used), BOLD);
  pen.text(UI_10_FONT_ID, 126, 164, percent(item.used * 100 / std::max(report.used, 0.01f)) + " of everything used", PLAIN, 330);
  int y = 222;
  const auto line = [&](const std::string& t) {
    pen.text(UI_10_FONT_ID, LEFT, y, t);
    y += 30;
  };
  if (users) {
    const User user = static_cast<User>(item.what);
    if (user == User::Signal) {
      line("While asleep, it wakes up every 2 minutes");
      line("and calls out, so that iPhones can find it.");
      line("Sent " + times(item.times, "once", "times") + ", " + lasting(item.seconds) + " in all");
    } else if (user == User::PcLink) {
      line("Keeps the Wi-Fi on for the PC while you read,");
      line("and listens for it every 30 seconds when asleep.");
      line("On for " + lasting(item.seconds) + " in all");
    } else if (user == User::Asleep) {
      line("The picture needs no power. This is what");
      line("the chip needs to be ready to wake up.");
      line("Asleep for " + lasting(item.seconds));
    } else {
      line("Used for " + lasting(item.seconds) + ", opened " + times(item.times, "once", "times"));
      if (item.seconds >= 300) {
        const float hourly = item.used * 3600 / item.seconds;
        line(percent(hourly) + " of the battery an hour");
        if (user != User::Books && report.bookPerHour > 0)
          line("One hour costs as much as " + lasting(std::lround(hourly / report.bookPerHour * 3600)) + " in a book");
      }
    }
  } else {
    line("Estimated from how long each part ran.");
  }
  y += 14;
  pen.text(UI_12_FONT_ID, LEFT, y, users ? "What it needed" : "What needed it", BOLD);
  y += 32;
  pen.r.fillRect(LEFT, y, WIDE, 1);
  y += 12;
  const auto& shares = item.shares;
  for (size_t i = 0; i < shares.size() && y + ROW_H - 10 < 800; ++i, y += ROW_H - 6) {
    const auto [what, used] = shares[i];
    pen.bits((users ? partIcons40 : userIcons40)[what], LEFT, y + 2, 40, 40);
    pen.text(UI_10_FONT_ID, TEXT_X, y + 2, nameOf(!users, what), BOLD, 280);
    pen.right(UI_10_FONT_ID, y + 2, percent(used), BOLD);
    pen.bar(TEXT_X, y + 30, RIGHT - TEXT_X, 7, used / shares[0].second);
  }
}
}  // namespace

int pages(const Report& report, const View::Tab tab) {
  const size_t rows = tab == View::Tab::Apps ? report.users.size() : tab == View::Tab::Hardware ? report.parts.size() : report.past.size();
  return std::max<int>(1, (rows + ROWS - 1) / ROWS);
}

bool onBack(const int x, const int y) { return x < 90 && y >= 30 && y < 92; }

void draw(const GfxRenderer& renderer, const Report& report, const View& view) {
  const Pen pen{renderer};
  if (view.opened >= 0) return details(pen, report, view);
  header(pen, "Battery");
  const int x = std::max(level(pen, report.level, 108), 200) + 20;
  const int room = RIGHT - x;
  if (report.charging) {
    pen.text(UI_12_FONT_ID, x, 108, "Charging", BOLD, room);
  } else if (report.daysLeft > 0) {
    pen.text(UI_12_FONT_ID, x, 108, days(report.daysLeft) + " left", BOLD, room);
    if (report.daysLeftPlain > report.daysLeft * 1.05f) {
      pen.text(UI_10_FONT_ID, x, 138, days(report.daysLeftPlain) + " without", PLAIN, room);
      pen.text(UI_10_FONT_ID, x, 162, "the extras", PLAIN, room);
    } else {
      pen.text(UI_10_FONT_ID, x, 138, "if you go on like this", PLAIN, room);
    }
  } else {
    pen.text(UI_12_FONT_ID, x, 108, "Still measuring", BOLD, room);
    pen.text(UI_10_FONT_ID, x, 138, "how long it lasts", PLAIN, room);
  }
  chart(pen, report, 202, 90);
  split(pen, report, 330);
  tabs(pen, report, view.tab);
  if (view.tab == View::Tab::Earlier) earlier(pen, report, view);
  else list(pen, report, view);
  pageDots(pen, view.page, pages(report, view.tab));
}

}  // namespace batterypage