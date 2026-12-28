// The memory model is FSRS, ported from https://github.com/AustinShelby/simple-ts-fsrs (MIT License).
#include "CardRules.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ctime>

namespace cards {
namespace {
constexpr double W[] = {0.4072, 1.1829, 3.1262, 15.4722, 7.2102, 0.5316, 1.0651, 0.0234, 1.616, 0.1544,
                        1.0824, 1.9813, 0.0953, 0.2975,  2.2042, 0.2407, 2.9466, 0.5034, 0.6567};
constexpr int64_t MIN = 60000, DAY = 86400000;
constexpr size_t PAST = 50;

double startDifficulty(const int r) { return std::clamp(W[4] - std::exp(W[5] * (r - 1)) + 1, 1.0, 10.0); }
double nextDifficulty(const double d, const int r) {
  return std::clamp(W[7] * startDifficulty(EASY) + (1 - W[7]) * (d - W[6] * (r - 3)), 1.0, 10.0);
}
}  // namespace

int32_t dayNumber(const int64_t now) {
  const time_t t = static_cast<time_t>(now / 1000);
  struct tm l {};
  localtime_r(&t, &l);
  // Days since 1970 of a calendar date (Hinnant).
  const int month = l.tm_mon + 1;
  const int year = l.tm_year + 1900 - (month <= 2);
  const int era = year / 400;
  const int yoe = year - era * 400;
  const int doy = (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + l.tm_mday - 1;
  return era * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468;
}

// Whole days, so "in 4 days" means that day from the morning on. With 90 % recall, days = stability.
int64_t inDays(const int64_t now, const double days) {
  const time_t t = static_cast<time_t>(now / 1000);
  struct tm l {};
  localtime_r(&t, &l);
  l.tm_hour = l.tm_min = l.tm_sec = 0;
  l.tm_mday += static_cast<int>(std::clamp(std::floor(days + 0.5), 1.0, 3650.0));
  l.tm_isdst = -1;
  return static_cast<int64_t>(mktime(&l)) * 1000;
}

Card answer(const Card& card, const int r, const int64_t now) {
  Card next;
  next.at = now;
  if (card.stage == Stage::New) {
    next.s = W[r - 1];
    next.d = startDifficulty(r);
    next.stage = r == EASY ? Stage::Review : Stage::Learn;
    constexpr int WAIT[] = {1, 5, 10};
    next.due = r == EASY ? inDays(now, next.s) : now + WAIT[r - 1] * MIN;
    return next;
  }
  next.d = nextDifficulty(card.d, r);
  if (card.stage != Stage::Review) {
    next.s = card.s * std::exp(W[17] * (r - 3 + W[18]));
    next.stage = r < GOOD ? card.stage : Stage::Review;
    next.due = r < GOOD ? now + (r == AGAIN ? 5 : 10) * MIN : inDays(now, next.s);
    return next;
  }
  const double recall = std::pow(1 + (19.0 / 81) * (static_cast<double>(now - card.at) / DAY / card.s), -0.5);
  if (r == AGAIN) {
    next.s = std::min(card.s, W[11] * std::pow(card.d, -W[12]) * (std::pow(card.s + 1, W[13]) - 1) *
                                  std::exp(W[14] * (1 - recall)));
    next.stage = Stage::Relearn;
    next.due = now + 5 * MIN;
    return next;
  }
  next.s = card.s * (1 + std::exp(W[8]) * (11 - card.d) * std::pow(card.s, -W[9]) *
                             (std::exp((1 - recall) * W[10]) - 1) * (r == HARD ? W[15] : r == EASY ? W[16] : 1));
  next.stage = Stage::Review;
  next.due = inDays(now, next.s);
  return next;
}

void waitText(const Card& card, const int64_t now, char* out, const int size) {
  const double ms = static_cast<double>(card.due - now);
  if (card.stage != Stage::Review) {
    snprintf(out, size, "%d min", std::max(1, static_cast<int>(std::floor(ms / MIN + 0.5))));
    return;
  }
  const int days = std::max(1, static_cast<int>(std::ceil(ms / DAY)));
  if (days < 31) {
    snprintf(out, size, days == 1 ? "1 day" : "%d days", days);
  } else if (days < 365) {
    snprintf(out, size, "%d mo", static_cast<int>(std::floor(days / 30.4 + 0.5)));
  } else {
    snprintf(out, size, "%.1f yr", days / 365.0);
  }
}

// The 1st word in a row counts x1, the 2nd x1.1, up to x2.
int multiplier(const int row) { return 10 + std::min(std::max(row - 1, 0), ROW_FULL); }

Award award(const int rating, const bool fresh, const int row, const char gender) {
  Award a;
  if (rating == AGAIN) {
    a.points = 2;
    return a;
  }
  a.row = row + 1;
  a.fresh = fresh;
  a.article = gender == 'm' ? 1 : gender == 'f' || gender == 'p' ? 2 : gender == 'n' ? 3 : 0;
  a.tenths = multiplier(a.row);
  a.points = ((10 + (a.article ? 3 : 0) + (fresh ? 5 : 0)) * a.tenths + 5) / 10;
  return a;
}

void Deck::setWords(const char* genders, const int count) {
  gender_.assign(genders, genders + count);
  cardList.assign(count, Card{});
  days.clear();
  past.clear();
  past.reserve(PAST);
}

Day* Deck::find(const int32_t day) {
  for (auto it = days.rbegin(); it != days.rend(); ++it)
    if (it->day == day) return &*it;
  return nullptr;
}

Day& Deck::open(const int64_t now) {
  const int32_t today = dayNumber(now);
  if (Day* d = find(today)) return *d;
  Day fresh;
  fresh.day = today;
  return *days.insert(std::upper_bound(days.begin(), days.end(), fresh,
                                       [](const Day& a, const Day& b) { return a.day < b.day; }),
                      fresh);
}

Day Deck::day(const int64_t now) const {
  const int32_t today = dayNumber(now);
  for (auto it = days.rbegin(); it != days.rend(); ++it)
    if (it->day == today) return *it;
  Day none;
  none.day = today;
  return none;
}

void Deck::addMore(const int64_t now, const int n) { open(now).extra += n; }

Counts Deck::counts(const int64_t now) const {
  Counts c;
  for (const Card& k : cardList) {
    if (k.stage == Stage::New) ++c.unseen;
    else if (k.stage != Stage::Review) ++c.learning;
    else if (k.due <= now) ++c.review;
  }
  const Day t = day(now);
  c.fresh = std::min(c.unseen, std::max(0, PER_DAY + t.extra - t.fresh));
  c.left = c.learning + c.review + c.fresh;
  return c;
}

int Deck::daysInARow(const int64_t now) const {
  int32_t want = dayNumber(now);
  int n = 0;
  bool first = true;
  for (auto it = days.rbegin(); it != days.rend(); ++it) {
    if (it->done == 0 || it->day > want) continue;
    if (first && it->day == want - 1) --want;  // today may still come
    if (it->day != want) break;
    first = false;
    ++n;
    --want;
  }
  return n;
}

// Learning cards that are ready, then reviews, then new words, then learning cards early.
int Deck::pick(const int last, const int64_t now) const {
  int ready = 0, review = 0, early = 0, lastOne = 0, unseen = 0;
  const auto sooner = [this](const int a, const int b) { return !b || cardList[a - 1].due < cardList[b - 1].due; };
  for (int n = 1; n <= words(); ++n) {
    const Card& k = cardList[n - 1];
    if (k.stage == Stage::New) {
      if (!unseen) unseen = n;
    } else if (k.stage == Stage::Review) {
      if (k.due <= now && sooner(n, review)) review = n;
    } else if (n == last) {
      lastOne = n;
    } else {
      if (k.due <= now && sooner(n, ready)) ready = n;
      if (sooner(n, early)) early = n;
    }
  }
  if (ready) return ready;
  if (review) return review;
  if (unseen && counts(now).fresh) return unseen;
  return early ? early : lastOne;
}

Award Deck::record(const int n, const int rating, const int row, const int64_t now) {
  Card& k = cardList[n - 1];
  Day& t = open(now);
  Past p;
  p.n = n;
  p.row = row;
  p.card = k;
  p.day = t;
  if (past.size() >= PAST) past.erase(past.begin());
  past.push_back(p);
  const bool fresh = k.stage == Stage::New;
  const Award a = award(rating, fresh, row, gender(n));
  k = answer(k, rating, now);
  t.fresh += fresh;
  t.done += 1;
  t.right += rating > AGAIN;
  t.points += a.points;
  t.best = std::max(t.best, a.row);
  return a;
}

bool Deck::undo(int& n, int& row) {
  if (past.empty()) return false;
  const Past p = past.back();
  past.pop_back();
  cardList[p.n - 1] = p.card;
  if (Day* d = find(p.day.day)) *d = p.day;
  n = p.n;
  row = p.row;
  return true;
}

}  // namespace cards
