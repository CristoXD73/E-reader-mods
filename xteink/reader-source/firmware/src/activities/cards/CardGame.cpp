#include "CardGame.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace cards {
namespace {
constexpr int CARD_X = 16, CARD_Y = 74, CARD_W = 448, CARD_H = 600;
constexpr int PACK_X = 98, PACK_Y = 146, PACK_W = 284, PACK_H = 380, TEAR = 76;
constexpr int JOKER_X = 7, JOKER_STEP = 79, JOKER_W = 71, JOKER_Y = 692;
constexpr int KEYS_Y = 688, KEYS_H = 100, KEY_W = 109, KEY_STEP = 118, KEY_X = 6;
constexpr int START_Y = 622, START_H = 58, CLOSE_X = 414, CLOSE_W = 56;
constexpr int SMALL = 0, MIDDLE = 1, LARGE = 2, HUGE_ = 3;
constexpr int TAROT_X = 134, TAROT_Y = 452, PAPER_X = 52, PAPER_W = 376;
constexpr int CLEAN_EVERY = 12;
constexpr uint32_t FILE_HEAD = 832;
enum Pic { TABLE = 0, TROUPE = 1, SAD = 7, BIG_JOKER = 8, BIG_ROCKET = 9, CORNER = 10, PACKS = 11, BACKS = 18, TAROTS = 25 };

const char* const RATINGS[] = {"Again", "Hard", "Good", "Easy"};
const char* const SAYS[] = {"+10 for every word you know", "+3 for a der word", "+3 for a die word",
                            "+3 for a das word", "+5 for a brand new word", "multiplies as your row grows"};
const char* const TAROT[][2] = {{"Der Narr", "the fool"}, {"Der Magier", "the magician"}, {"Die Hohepriesterin", "the high priestess"},
    {"Die Herrscherin", "the empress"}, {"Der Herrscher", "the emperor"}, {"Der Hierophant", "the hierophant"}, {"Die Liebenden", "the lovers"},
    {"Der Wagen", "the chariot"}, {"Die Gerechtigkeit", "justice"}, {"Der Eremit", "the hermit"}, {"Das Glücksrad", "the wheel of fortune"},
    {"Die Kraft", "strength"}, {"Der Gehängte", "the hanged man"}, {"Der Tod", "death"}, {"Die Mäßigkeit", "temperance"},
    {"Der Teufel", "the devil"}, {"Der Turm", "the tower"}, {"Der Stern", "the star"}, {"Der Mond", "the moon"}, {"Die Sonne", "the sun"},
    {"Das Gericht", "judgement"}, {"Die Welt", "the world"}};

float easeOut(const float t) { return 1 - (1 - t) * (1 - t); }
bool inside(const Event& e, const int x, const int y, const int w, const int h) {
  return e.x >= x && e.x < x + w && e.y >= y && e.y < y + h;
}
constexpr int HUD_X[] = {6, 64, 148, 284, 372}, HUD_W[] = {52, 78, 130, 82, 98};
}  // namespace

// Every animation is drawn for the moment its picture will be seen, so a slow panel shows fewer pictures of the same
// movement instead of a slower one, but never fewer than `least`. A touch ends it at once.
template <typename F>
void CardGame::animate(const int length, const int least, F draw) {
  const uint32_t from = host.ms();
  int shown = 0;
  for (float t = 0; t < 1;) {
    t = std::min(1.0f, static_cast<float>(host.ms() - from + frameMs) / length);
    if (++shown < least) t = std::min(t, static_cast<float>(shown) / least);
    if (host.waiting()) t = 1;
    draw(t);
    const uint32_t before = host.ms();
    host.show(Show::Frame);
    frameMs = std::clamp<uint32_t>((frameMs + host.ms() - before) / 2, 30, 600);
  }
}

// --- Files -------------------------------------------------------------------------------

bool CardGame::loadPicture(const int id, Picture& p) {
  struct {
    uint32_t at;
    uint16_t w, h;
    uint32_t mask;
  } e;
  if (!host.read(32 + id * 12, &e, sizeof(e)) || !e.at || !e.w || !e.h || e.w > 480 || e.h > 800) return false;
  const uint32_t size = static_cast<uint32_t>(e.w) * ((e.h + 7) / 8);
  if (!p.ink) p.ink = static_cast<uint8_t*>(host.memory(e.mask ? size * 2 : size));
  if (!p.ink || !host.read(e.at, const_cast<uint8_t*>(p.ink), e.mask ? size * 2 : size)) return false;
  p.mask = e.mask ? p.ink + size : nullptr;
  p.w = e.w;
  p.h = e.h;
  return true;
}

bool CardGame::loadFaces() {
  const uint32_t size = CARD_W * CARD_H / 8;
  return host.read(facesAt + static_cast<uint32_t>(n - 1) * 2 * size, faceDots, size * 2);
}

int64_t CardGame::now() {
  const int64_t t = host.now();
  if (t > 0) return t;
  return lastAt + (host.ms() - lastAtMs);  // no clock: go on from the last answer
}

uint16_t CardGame::check(const Entry& e) {
  uint32_t c = 0x5A17;
  const auto mix = [&c](const uint32_t v) { c = c * 31 + v; };
  mix(static_cast<uint32_t>(e.at));
  mix(static_cast<uint32_t>(e.at >> 32));
  mix(e.n);
  mix(e.rating | e.type << 8);
  mix(e.row);
  return static_cast<uint16_t>(c ^ c >> 16);
}

// The progress is a list of answers: playing them again gives every card's state. A line is added per answer, so
// switching the reader off at any moment loses nothing.
bool CardGame::loadLog() {
  static_assert(sizeof(Entry) == 16);
  const uint32_t bytes = host.logBytes() / sizeof(Entry) * sizeof(Entry);
  Entry list[32];
  for (uint32_t at = 0; at < bytes;) {
    const uint32_t part = std::min<uint32_t>(sizeof(list), bytes - at);
    if (!host.readLog(at, list, part)) return false;
    for (uint32_t i = 0; i < part / sizeof(Entry); ++i) {
      const Entry& e = list[i];
      if (e.check != check(e)) continue;
      int undone, undoneRow;
      if (e.type == 1 && e.n >= 1 && e.n <= deck.words() && e.rating >= AGAIN && e.rating <= EASY)
        deck.record(e.n, e.rating, e.row, e.at);
      else if (e.type == 2) deck.undo(undone, undoneRow);
      else if (e.type == 3) deck.addMore(e.at);
      lastAt = std::max(lastAt, e.at);
    }
    at += part;
  }
  lastAtMs = host.ms();
  deck.forgetPast();
  return true;
}

bool CardGame::write(const uint8_t type, const int rating, const int64_t at) {
  Entry e{at, static_cast<uint16_t>(n), static_cast<uint8_t>(rating), type, static_cast<uint16_t>(row), 0};
  e.check = check(e);
  unsaved = !host.addLog(&e, sizeof(e));
  return !unsaved;
}

bool CardGame::begin() {
  trouble = "German.cards is missing or damaged";
  struct {
    char magic[4];
    uint32_t version, words, faces;
    uint16_t w, h;
    uint32_t startPart;
  } head;
  if (!host.read(0, &head, sizeof(head)) || memcmp(head.magic, "GCRD", 4) || head.version != 1 || head.words == 0 ||
      head.words > 5000 || head.w != CARD_W || head.h != CARD_H)
    return false;
  facesAt = head.faces;
  faceDots = static_cast<uint8_t*>(host.memory(CARD_W * CARD_H / 8 * 2));
  char* genders = static_cast<char*>(host.memory(head.words));
  if (!faceDots || !genders) {
    trouble = "Not enough memory";
    return false;
  }
  if (!host.read(FILE_HEAD, genders, head.words)) return false;
  deck.setWords(genders, static_cast<int>(head.words));
  bool ok = loadPicture(TABLE, table_) && loadPicture(SAD, sad) && loadPicture(BIG_JOKER, bigJoker) &&
            loadPicture(BIG_ROCKET, bigRocket) && loadPicture(CORNER, corner);
  for (int i = 0; i < 6; ++i) ok = ok && loadPicture(TROUPE + i, troupe_[i]);
  for (int i = 0; ok && i < 4; ++i) {
    struct {
      uint32_t at;
      uint16_t h, count;
    } f;
    struct {
      uint16_t code, w;
      uint32_t at;
    } list[112];
    ok = host.read(800 + i * 8, &f, sizeof(f)) && f.count >= 95 && f.count <= 112 && host.read(f.at, list, f.count * 8);
    if (!ok) break;
    const uint32_t stride = (f.h + 7) / 8, from = list[0].at, all = list[f.count - 1].at + list[f.count - 1].w * stride - from;
    uint8_t* bits = all < 200000 ? static_cast<uint8_t*>(host.memory(all)) : nullptr;
    ok = bits && host.read(from, bits, all);
    fonts[i].h = f.h;
    fonts[i].count = f.count;
    for (int k = 0; k < f.count; ++k) fonts[i].letters[k] = {list[k].code, list[k].w, bits + (list[k].at - from)};
    paint.setFont(i, &fonts[i]);
  }
  if (!ok) return false;
  if (!loadLog()) {
    trouble = "Your progress could not be read";
    return false;
  }
  const int weekday = (dayNumber(now()) + 4) % 7;  // 1970 began on a Thursday; 0 = Sunday
  if (!loadPicture(PACKS + weekday, pack) || !loadPicture(BACKS + weekday, back)) return false;
  back.mask = corner.ink;
  face[0] = {faceDots, corner.ink, CARD_W, CARD_H};
  face[1] = {faceDots + CARD_W * CARD_H / 8, corner.ink, CARD_W, CARD_H};
  paint.setFrame(host.frame());
  paint.noClip();
  trouble = "";
  shownPoints = deck.day(now()).points;
  goHome(true);
  return true;
}

// --- Drawing -----------------------------------------------------------------------------

void CardGame::base() {
  paint.setFrame(host.frame());
  paint.table(table_);
}

void CardGame::hud(const int pressed) {
  char t[24];
  const auto item = [&](const int i, const char* s, const int font) {
    paint.box(HUD_X[i], 8, HUD_W[i], 52, pressed == i);
    paint.middle(font, s, HUD_X[i], 8 + (52 - paint.height(font)) / 2 + 3, HUD_W[i], pressed == i ? Ink::White : Ink::Black);
  };
  item(0, "×", MIDDLE);
  if (deck.undoable()) item(1, "Undo", SMALL);
  snprintf(t, sizeof(t), "%d", shownPoints);
  item(2, unsaved ? "not saved!" : t, unsaved ? SMALL : MIDDLE);
  const int m = multiplier(row + 1);  // what the next word counts
  snprintf(t, sizeof(t), "×%d.%d", m / 10, m % 10);
  item(3, t, m > 10 ? MIDDLE : SMALL);
  snprintf(t, sizeof(t), "%d left", deck.counts(now()).left);
  item(4, t, SMALL);
}

void CardGame::troupe(const int hop, const int up) {
  for (int i = 0; i < 6; ++i) {
    const int x = JOKER_X + i * JOKER_STEP, y = JOKER_Y - (i == hop ? up : 0), tilt = i == hop && up ? (i % 2 ? 10 : -10) : 0;
    paint.picture(troupe_[i], x + 3, y + 4, tilt, true);
    paint.picture(troupe_[i], x, y, tilt);
  }
}

void CardGame::buttons(const int pressed) {
  const int64_t t = now();
  for (int r = AGAIN; r <= EASY; ++r) {
    const int x = KEY_X + (r - 1) * KEY_STEP;
    const bool dark = pressed ? pressed == r : r == GOOD;
    const Ink ink = dark ? Ink::White : Ink::Black;
    char wait[16];
    waitText(answer(deck.card(n), r, t), t, wait, sizeof(wait));
    paint.box(x, KEYS_Y, KEY_W, KEYS_H, dark);
    paint.middle(MIDDLE, RATINGS[r - 1], x, KEYS_Y + 13, KEY_W, ink);
    paint.middle(SMALL, wait, x, KEYS_Y + 58, KEY_W, ink);
  }
}

void CardGame::card(const Picture& p, const int x, const int y, const int tilt) {
  paint.picture(p, x + 6, y + 8, tilt, true);
  paint.picture(p, x, y, tilt);
}

void CardGame::drawHome(const int pressed, const int hop, const int up, const bool withPack) {
  base();
  paint.text(HUGE_, "deutsch", 14, 10);
  paint.box(CLOSE_X, 8, CLOSE_W, 52, pressed == 2);
  paint.middle(MIDDLE, "×", CLOSE_X, 13, CLOSE_W, pressed == 2 ? Ink::White : Ink::Black);
  if (withPack) {
    paint.picture(pack, PACK_X + 8, PACK_Y + 10, 0, true);
    paint.picture(pack, PACK_X, PACK_Y);
  }
  const Counts c = deck.counts(now());
  const struct {
    const char* name;
    int value;
  } facts[] = {{"New", c.fresh}, {"Review", c.review + c.learning}, {"Days", deck.daysInARow(now())}, {"Points", shownPoints}};
  for (int i = 0; i < 4; ++i) {
    char t[16];
    snprintf(t, sizeof(t), "%d", facts[i].value);
    const int x = KEY_X + i * KEY_STEP;
    paint.box(x, 534, KEY_W, 78);
    paint.middle(SMALL, facts[i].name, x, 541, KEY_W);
    paint.middle(MIDDLE, t, x, 565, KEY_W);
  }
  char t[40];
  if (c.left) snprintf(t, sizeof(t), c.left == 1 ? "Deal 1 card" : "Deal %d cards", c.left);
  else snprintf(t, sizeof(t), c.unseen ? "Learn 10 more words" : "Done for today");
  paint.box(KEY_X, START_Y, 463, START_H, pressed != 1);
  paint.middle(MIDDLE, t, KEY_X, START_Y + 9, 463, pressed != 1 ? Ink::White : Ink::Black);
  troupe(hop, up);
}

void CardGame::drawCard(const int pressed, const int hudPressed) {
  base();
  hud(hudPressed);
  card(face[scene == Scene::Back], CARD_X, CARD_Y);
  if (scene == Scene::Back) buttons(pressed);
  else troupe();
}

void CardGame::bubble(const int joker, const char* text, const int up) {
  const int w = std::max(66, paint.width(MIDDLE, text) + 26), middle = JOKER_X + joker * JOKER_STEP + JOKER_W / 2;
  const int x = std::clamp(middle - w / 2, 6, 470 - w), y = JOKER_Y - up - 66;
  paint.box(x, y, w, 54, true);
  paint.middle(MIDDLE, text, x, y + 7, w, Ink::White);
}

void CardGame::rest(const bool clean) {
  if (clean || (sinceClean >= CLEAN_EVERY && !host.waiting())) {
    sinceClean = 0;
    host.show(Show::Clean);
  } else if (!host.waiting()) {
    host.show(Show::Settle);
  } else {
    host.show(Show::Frame);
    rough = true;
    return;
  }
  rough = false;
}

// --- Playing -----------------------------------------------------------------------------

void CardGame::goHome(const bool clean) {
  scene = Scene::Home;
  hops = 0;
  drawHome();
  rest(clean);
}

void CardGame::openPack() {
  drawHome(1);
  host.show(Show::Frame);
  // It shakes...
  animate(560, 4, [&](const float t) {
    drawHome(1, -1, 0, false);
    const int dx = static_cast<int>(std::sin(t * 19) * 14 * (1 - t * 0.4f));
    paint.picture(pack, PACK_X + dx + 8, PACK_Y + 10, dx, true);
    paint.picture(pack, PACK_X + dx, PACK_Y, dx);
  });
  row = last = done = 0;
  deck.forgetPast();
  n = deck.pick(0, now());
  if (!n || !loadFaces()) {
    trouble = "This card could not be read";
    goHome(true);
    return;
  }
  // ...the top tears off and today's card comes out of it, face down.
  animate(900, 5, [&](const float t) {
    base();
    const float rise = std::max(0.0f, (t - 0.3f) / 0.7f), fall = std::max(0.0f, (t - 0.5f) / 0.5f);
    const int py = PACK_Y + static_cast<int>(fall * fall * 700), cy = PACK_Y + 60 - static_cast<int>(easeOut(rise) * (PACK_Y + 60 - CARD_Y));
    if (rise > 0) {  // only what already sticks out of the pack is seen
      paint.clip(0, std::min(800, py + TEAR));
      paint.turned(back, CARD_X, cy, 0.62f + 0.38f * easeOut(rise), 0);
      paint.noClip();
    }
    paint.clip(std::max(0, py + TEAR), 800);
    if (py < 800) paint.picture(pack, PACK_X, py);
    paint.noClip();
    const int off = static_cast<int>(t * 420);
    paint.clip(0, std::max(0, PACK_Y - off + TEAR + off / 5));
    if (t < 0.8f) paint.picture(pack, PACK_X + off, PACK_Y - off, off / 3);
    paint.noClip();
  });
  scene = Scene::Front;
  animate(420, 3, [&](const float t) {
    base();
    hud();
    troupe();
    const float a = t * 3.14159f, narrow = std::fabs(std::cos(a));
    paint.turned(t < 0.5f ? back : face[0], CARD_X, CARD_Y, narrow, (t < 0.5f ? 1 : -1) * (1 - narrow));
  });
  drawCard();
  rest();
}

void CardGame::next() {
  n = deck.pick(last, now());
  if (!n) {
    finish();
    return;
  }
  if (!loadFaces()) {
    trouble = "This card could not be read";
    goHome(true);
    return;
  }
  scene = Scene::Front;
  deal();
}

void CardGame::deal() {
  animate(330, 2, [&](const float t) {
    const float far = 1 - easeOut(t);
    base();
    hud();
    troupe();
    card(face[0], CARD_X + static_cast<int>(far * 260), CARD_Y + static_cast<int>(far * 640), static_cast<int>(far * 120));
  });
  drawCard();
  rest();
}

void CardGame::turn() {
  const int from = scene == Scene::Back, to = 1 - from;
  scene = to ? Scene::Back : Scene::Front;
  animate(420, 3, [&](const float t) {
    base();
    hud();
    if (scene == Scene::Back && t > 0.5f) buttons();
    else troupe();
    const float narrow = std::fabs(std::cos(t * 3.14159f));
    paint.turned(face[t < 0.5f ? from : to], CARD_X, CARD_Y, narrow, (t < 0.5f ? 1 : -1) * (1 - narrow));
  });
  drawCard();
  rest();
}

void CardGame::rate(const int rating) {
  drawCard(rating);
  const int64_t t = now();
  write(1, rating, t);
  const int rowBefore = row;
  const Award a = deck.record(n, rating, rowBefore, t);
  lastAt = t;
  lastAtMs = host.ms();
  host.show(Show::Frame);
  last = n;
  ++done;
  ++sinceClean;
  row = a.row;
  if (rating == AGAIN) {
    forgot();
  } else {
    // The card flies off, a little further for the easier answers.
    animate(300, 2, [&](const float t2) {
      base();
      hud();
      troupe();
      card(face[1], CARD_X + static_cast<int>(t2 * t2 * (rating - 2) * 160), CARD_Y - static_cast<int>(t2 * t2 * 760),
           static_cast<int>(t2 * (rating - 2) * 110));
    });
    count(a);
  }
  shownPoints = deck.day(now()).points;
  next();
}

// The jokers count the word up, one after the other, always in the same order.
void CardGame::count(const Award& a) {
  int sum = 0;
  const auto scene2 = [&](const char* text, const int joker, const char* tag, const int up) {
    base();
    hud();
    paint.box(110, 230, 260, 190);
    paint.middle(HUGE_, text, 110, 253, 260);
    troupe(joker, up);
    if (up) bubble(joker, tag, up);
  };
  const auto beat = [&](const int joker, const int add) {
    char text[16], tag[16];
    sum += add;
    snprintf(text, sizeof(text), "%d", sum);
    snprintf(tag, sizeof(tag), "+%d", add);
    if (host.waiting()) return;
    animate(200, 1, [&](const float t) { scene2(text, joker, tag, t < 1 ? 14 : 28); });
  };
  beat(0, 10);
  if (a.article) beat(a.article, 3);
  if (a.fresh) beat(4, 5);
  if (host.waiting()) return;
  char text[16], tag[16];
  snprintf(text, sizeof(text), "%d", a.points);
  snprintf(tag, sizeof(tag), "×%d.%d", a.tenths / 10, a.tenths % 10);
  if (a.row == ROW_FULL + 1 || a.row % 25 == 0) {  // a full row: the rocket starts
    animate(900, 5, [&](const float t) {
      base();
      hud();
      troupe();
      const int y = 800 - static_cast<int>(t * t * 1100);
      paint.box(90, 84, 300, 84, true);
      paint.middle(LARGE, tag, 90, 90, 300, Ink::White);
      paint.picture(bigRocket, 134 + 8, y + 10, 0, true);
      paint.picture(bigRocket, 134, y);
    });
  }
  if (a.tenths > 10) animate(240, 1, [&](const float t) { scene2(text, 5, tag, t < 1 ? 14 : 28); });
  // The points run up in the top line while the box shows what this word was worth.
  const int from = shownPoints, to = deck.day(now()).points;
  animate(260, 1, [&](const float t) {
    shownPoints = from + static_cast<int>((to - from) * t);
    scene2(text, -1, "", 0);
  });
}

// A forgotten word: the sad clown takes the card with him. It still pays 2 points for trying.
void CardGame::forgot() {
  const int from = shownPoints, to = deck.day(now()).points;
  animate(260, 1, [&](const float t) {
    base();
    hud();
    troupe();
    card(face[1], CARD_X + static_cast<int>(std::sin(t * 12) * 20), CARD_Y, static_cast<int>(std::sin(t * 9) * 16));
  });
  animate(560, 4, [&](const float t) {
    shownPoints = from + static_cast<int>((to - from) * t);
    base();
    hud();
    troupe();
    card(face[1], CARD_X, CARD_Y + static_cast<int>(t * t * 760), static_cast<int>(t * -140));
    const int y = 240 - static_cast<int>((1 - easeOut(std::min(1.0f, t * 1.6f))) * 520);
    paint.picture(sad, 134 + 7, y + 9, 0, true);
    paint.picture(sad, 134, y);
    paint.box(84, y + 300, 312, 60, true);
    paint.middle(MIDDLE, "comes back soon", 84, y + 310, 312, Ink::White);
  });
  if (!host.waiting()) host.show(Show::Settle);
}

void CardGame::undo() {
  if (!deck.undoable()) return;
  drawCard(0, 1);
  host.show(Show::Frame);
  int back2, rowBefore;
  write(2, 0, now());
  deck.undo(back2, rowBefore);
  n = back2;
  row = rowBefore;
  last = 0;
  done = std::max(0, done - 1);
  shownPoints = deck.day(now()).points;
  if (!loadFaces()) {
    trouble = "This card could not be read";
    goHome(true);
    return;
  }
  scene = Scene::Back;  // the answer was wrong, not the card: straight back to the four buttons
  animate(330, 2, [&](const float t) {
    base();
    hud();
    buttons();
    card(face[1], CARD_X, CARD_Y - static_cast<int>((1 - easeOut(t)) * 700));
  });
  drawCard();
  rest();
}

void CardGame::drawReceipt(const int lines, const float tarotSide) {
  const int64_t t = now();
  const Day d = deck.day(t);
  const struct {
    const char* name;
    int value;
  } list[] = {{"Answers", d.done}, {"Remembered", d.right}, {"New words", d.fresh},
              {"Best row", d.best}, {"Days in a row", deck.daysInARow(t)}, {"Points", d.points}};
  base();
  const int h = 96 + lines * 50;
  paint.fill(PAPER_X + 6, 14, PAPER_W, h, Ink::Black);
  paint.fill(PAPER_X, 0, PAPER_W, h + 6, Ink::Black);
  paint.fill(PAPER_X + 4, 0, PAPER_W - 8, h + 2, Ink::White);
  paint.middle(LARGE, "done", PAPER_X, 8, PAPER_W);
  for (int i = 0; i < lines; ++i) {
    char v[16];
    snprintf(v, sizeof(v), "%d", list[i].value);
    const int y = 90 + i * 50;
    paint.fill(PAPER_X + 20, y - 2, PAPER_W - 40, 2, Ink::Black);
    paint.text(MIDDLE, list[i].name, PAPER_X + 20, y + 2);
    paint.text(MIDDLE, v, PAPER_X + PAPER_W - 20 - paint.width(MIDDLE, v), y + 2);
  }
  if (tarotSide > 0 && tarot.ink) {
    if (tarotSide >= 1) paint.picture(tarot, TAROT_X + 6, TAROT_Y + 8, 0, true);
    paint.turned(tarot, TAROT_X, TAROT_Y, tarotSide, 1 - tarotSide);
    if (tarotSide >= 1) {
      const char* const* name = TAROT[static_cast<uint32_t>(dayNumber(t)) * 7 % 22];
      const int w = paint.width(SMALL, name[0]) + paint.width(SMALL, name[1]) + 50, x = (480 - w) / 2;
      paint.box(x, 746, w, 44);
      paint.text(SMALL, name[0], x + 16, 753);
      paint.text(SMALL, name[1], x + w - 16 - paint.width(SMALL, name[1]), 753);
    }
  }
}

void CardGame::finish() {
  scene = Scene::Receipt;
  deck.forgetPast();
  const bool ok = loadPicture(TAROTS + static_cast<int>(static_cast<uint32_t>(dayNumber(now())) * 7 % 22), tarot);
  if (!ok) tarot.ink = nullptr;
  animate(1100, 6, [&](const float t) { drawReceipt(static_cast<int>(t * 6), 0); });
  if (ok) animate(420, 3, [&](const float t) { drawReceipt(6, std::sin(t * 1.5708f)); });
  drawReceipt(6, 1);
  sinceClean = 0;
  rest(true);
}

void CardGame::tellJoker(const int i) {
  const auto draw = [&](const int up) {
    if (scene == Scene::Home) drawHome(0, i, up);
    else {
      base();
      hud();
      card(face[0], CARD_X, CARD_Y);
      troupe(i, up);
    }
  };
  animate(200, 1, [&](const float t) { draw(t < 1 ? 16 : 30); });
  draw(30);
  const int w = paint.width(SMALL, SAYS[i]) + 32, x = std::clamp(JOKER_X + i * JOKER_STEP + 36 - w / 2, 6, 470 - w);
  paint.box(x, JOKER_Y - 88, w, 50, true);
  paint.middle(SMALL, SAYS[i], x, JOKER_Y - 79, w, Ink::White);
  rest();
}

void CardGame::again() {
  if (scene == Scene::Home) drawHome();
  else if (scene == Scene::Receipt) drawReceipt(6, 1);
  else drawCard();
  rest(true);
}

bool CardGame::handle(const Event& e) {
  if (e.what == Do::Idle && rough) {
    rough = false;
    host.show(Show::Settle);
    return true;
  }
  const bool tap = e.what == Do::Tap;
  int joker = -1;
  if (tap && e.y >= JOKER_Y - 4) joker = std::clamp((e.x - JOKER_X + 4) / JOKER_STEP, 0, 5);
  switch (scene) {
    case Scene::Home: {
      if (e.what == Do::Idle) {  // somebody is looking: a joker hops now and then
        const int who = hops++ * 5 % 6;
        animate(300, 2, [&](const float t) { drawHome(0, who, static_cast<int>(std::sin(t * 3.14159f) * 26)); });
        drawHome();
        rest();
        return true;
      }
      if (e.what == Do::Back || (tap && inside(e, CLOSE_X - 14, 0, 100, 76))) return false;
      if (joker >= 0) {
        tellJoker(joker);
        return true;
      }
      if (e.what != Do::Next && !(tap && (inside(e, PACK_X, PACK_Y, PACK_W, PACK_H) || inside(e, 0, START_Y - 4, 480, START_H + 10))))
        return true;
      const Counts c = deck.counts(now());
      if (!c.left) {
        if (!c.unseen) return true;
        const int64_t t = now();
        write(3, 0, t);
        deck.addMore(t);
      }
      openPack();
      return true;
    }
    case Scene::Front:
    case Scene::Back: {
      if (e.what == Do::Idle) return true;
      if (e.what == Do::Back || (tap && e.y < 68 && e.x < 61)) {
        drawCard(0, 0);
        host.show(Show::Frame);
        shownPoints = deck.day(now()).points;
        goHome(false);
        return true;
      }
      if (tap && e.y < 68) {
        if (e.x < 145) undo();
        return true;
      }
      if (scene == Scene::Front) {
        if (joker >= 0) tellJoker(joker);
        else if (e.what != Do::Previous) turn();
        else undo();
        return true;
      }
      if (tap && e.y >= KEYS_Y - 8) rate(std::clamp((e.x - KEY_X + 4) / KEY_STEP, 0, 3) + 1);
      else if (tap) turn();
      else if (e.what == Do::Next || e.what == Do::Up) rate(GOOD);
      else rate(AGAIN);
      return true;
    }
    case Scene::Receipt:
      if (e.what != Do::Idle) goHome(false);
      return true;
  }
  return true;
}

}  // namespace cards
