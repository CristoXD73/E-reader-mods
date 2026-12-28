#include "WordleActivity.h"

#include <GfxRenderer.h>
#include <HalStorage.h>
#include <Logging.h>
#include <WiFi.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>

#include "MappedInputManager.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "wordle/Letters.h"
#include "wordle/WordleDays.h"

using wordle::LETTERS;
using wordle::Mark;
using wordle::ROWS;

namespace {
constexpr char GAME_PATH[] = "/.crosspoint/wordle/game.txt";
constexpr char RESULTS_PATH[] = "/.crosspoint/wordle/results.txt";
constexpr char KEYS[] = "qwertyuiopasdfghjkl>zxcvbnm<";  // > is Enter, < takes a letter away
constexpr int KEY_COUNT = sizeof(KEYS) - 1;
constexpr int KEY_WIDTH = 41, KEY_HEIGHT = 64, KEY_GAP = 5, KEY_ROW_GAP = 7, WIDE_KEY = 64;
constexpr int KEYS_HEIGHT = 3 * KEY_HEIGHT + 2 * KEY_ROW_GAP;
constexpr int BOTTOM = 12, COLOURS_HEIGHT = 34, NOTE_HEIGHT = 36, TILE_GAP = 7, MOST_TILE = 74;
constexpr int MARGIN = 24;  // no text comes closer to the edge of the screen
constexpr const char* PRAISE[ROWS] = {"Genius!", "Magnificent!", "Impressive!", "Splendid!", "Great!", "Phew!"};

std::string upper(std::string text) {
  for (char& c : text) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
  return text;
}
}  // namespace

// --- The game (main loop) ------------------------------------------------------------------

void WordleActivity::onEnter() {
  Activity::onEnter();
  {
    RenderLock lock;
    renderer.setOrientation(GfxRenderer::Orientation::Portrait);
  }
  openToday();
}

void WordleActivity::onExit() {
  wordle::want(false);
  Activity::onExit();
}

void WordleActivity::leave() {
  if (activityManager.somethingBehind()) return finish();
  onGoHome();
}

void WordleActivity::change(const Board& next) {
  {
    std::lock_guard<std::mutex> lock(guard);
    board = next;
  }
  requestUpdate(true);
}

// Everything from the card: the results so far, and the game if it was begun today.
void WordleActivity::openToday() {
  Board b;
  results.clear();
  doubted.clear();
  if (Storage.exists(RESULTS_PATH)) {
    const String text = Storage.readFile(RESULTS_PATH);
    for (const char* line = text.c_str(); line && *line;) {
      wordle::Result r{};
      if (wordle::parseDate(line, r.day) && strlen(line) > 11) {
        r.guesses = line[11] - '0';
        if (results.empty() || results.back().day < r.day) results.push_back(r);
      }
      line = strchr(line, '\n');
      if (line) ++line;
    }
  }
  b.score = wordle::count(results);
  online = WiFi.status() == WL_CONNECTED;
  wordle::Day today;
  if (!wordle::today(b.day)) {
    b.phase = Phase::NoClock;
  } else if (!wordle::wordOf(b.day, today)) {
    b.phase = Phase::NoWord;
  } else {
    b.phase = Phase::Playing;
    b.number = today.number;
    memcpy(b.word, today.word.c_str(), LETTERS);
    if (Storage.exists(GAME_PATH)) {
      const String text = Storage.readFile(GAME_PATH);
      int day = 0;
      if (wordle::parseDate(text.c_str(), day) && day == b.day) {
        for (const char* at = text.c_str() + 10; *at == ' ' && b.used < ROWS; at += LETTERS + 1) {
          char guess[LETTERS + 1] = {};
          strncpy(guess, at + 1, LETTERS);
          if (!wordle::isWord(guess)) break;
          memcpy(b.tries[b.used++], guess, LETTERS);
          if (strcmp(guess, b.word) == 0) {
            b.phase = Phase::Won;
            break;
          }
        }
        if (b.phase == Phase::Playing && b.used == ROWS) b.phase = Phase::Lost;
      }
    }
  }
  wordle::want(b.phase == Phase::NoWord || b.phase == Phase::NoClock);
  change(b);
  // The battery may have run out between the last try and its result.
  if ((b.phase == Phase::Won || b.phase == Phase::Lost) && (results.empty() || results.back().day < b.day))
    finishGame(b.phase == Phase::Won);
}

void WordleActivity::saveGame() const {
  char date[11];
  wordle::writeDate(board.day, date);
  String text = date;
  for (int i = 0; i < board.used; ++i) {
    text += ' ';
    text += board.tries[i];
  }
  text += '\n';
  Storage.ensureDirectoryExists("/.crosspoint/wordle");
  if (!Storage.writeFile(GAME_PATH, text)) LOG_ERR("WORDLE", "Cannot save the game");
}

void WordleActivity::finishGame(const bool won) {
  if (results.empty() || results.back().day < board.day) {
    results.push_back({board.day, won ? board.used : 0});
    String text;
    for (const auto& r : results) {
      char line[24], date[11];
      wordle::writeDate(r.day, date);
      snprintf(line, sizeof(line), "%s %d\n", date, r.guesses);
      text += line;
    }
    if (!Storage.writeFile(RESULTS_PATH, text)) LOG_ERR("WORDLE", "Cannot save the result");
  }
  Board b = board;
  b.phase = won ? Phase::Won : Phase::Lost;
  b.score = wordle::count(results);
  change(b);
}

void WordleActivity::enter() {
  Board b = board;
  if (b.typed < LETTERS) {
    b.note = "Not enough letters";
    return change(b);
  }
  if (strcmp(b.entry, b.word) != 0 && doubted != b.entry && !wordle::listed(b.entry)) {
    doubted = b.entry;
    b.note = upper(b.entry) + " is not in the list. Enter again: use it.";
    return change(b);
  }
  doubted.clear();
  memcpy(b.tries[b.used++], b.entry, LETTERS);
  const bool won = strcmp(b.entry, b.word) == 0;
  memset(b.entry, 0, sizeof(b.entry));
  b.typed = 0;
  b.note.clear();
  change(b);
  saveGame();
  if (won || b.used == ROWS) finishGame(won);
}

void WordleActivity::press(const char key) {
  if (key == '>') return enter();
  Board b = board;
  if (key == '<') {
    if (b.typed == 0) return;
    b.entry[--b.typed] = '\0';
  } else {
    if (b.typed == LETTERS) return;
    b.entry[b.typed++] = key;
  }
  b.note.clear();
  change(b);
}

void WordleActivity::lookForWord() {
  if (millis() - lookedAt < 400) return;
  lookedAt = millis();
  int day = 0;
  wordle::Day word;
  const bool there = wordle::today(day) && wordle::wordOf(day, word);
  switch (board.phase) {
    case Phase::NoClock:
    case Phase::NoWord: {
      const bool connected = WiFi.status() == WL_CONNECTED;
      if (there) return openToday();
      if (connected == online && (board.phase == Phase::NoClock) == (day == 0)) return;
      online = connected;
      Board b = board;
      b.phase = day == 0 ? Phase::NoClock : Phase::NoWord;
      b.day = day;
      return change(b);
    }
    case Phase::Playing:
      // Past midnight a game that was begun may still be finished.
      if (day > board.day && board.used == 0) openToday();
      return;
    case Phase::Won:
    case Phase::Lost:
      if (day > board.day) openToday();
      return;
  }
}

void WordleActivity::loop() {
  if (mappedInput.wasBackGesture() || mappedInput.wasReleased(MappedInputManager::Button::Back)) return leave();
  lookForWord();
  int x, y;
  if (board.phase != Phase::Playing || !mappedInput.wasScreenTapped(x, y)) return;
  // The gaps belong to the nearest key.
  for (int i = 0; i < KEY_COUNT; ++i) {
    const Box k = keyBox(i);
    if (x >= k.x - (KEY_GAP + 1) / 2 && x < k.x + k.w + (KEY_GAP + 1) / 2 && y >= k.y - (KEY_ROW_GAP + 1) / 2 &&
        y < k.y + k.h + (KEY_ROW_GAP + 1) / 2)
      return press(KEYS[i]);
  }
}

// --- The picture (render task) -------------------------------------------------------------

int WordleActivity::bodyTop() const {
  const auto& metrics = UITheme::getInstance().getMetrics();
  return metrics.topPadding + metrics.headerHeight + 10;
}

WordleActivity::Box WordleActivity::keyBox(const int index) const {
  const int width = renderer.getScreenWidth(), top = renderer.getScreenHeight() - BOTTOM - KEYS_HEIGHT;
  const int row = index < 10 ? 0 : index < 19 ? 1 : 2;
  const int column = index - (row == 0 ? 0 : row == 1 ? 10 : 19);
  const int y = top + row * (KEY_HEIGHT + KEY_ROW_GAP);
  if (row < 2) {
    const int count = row == 0 ? 10 : 9;
    const int left = (width - count * KEY_WIDTH - (count - 1) * KEY_GAP) / 2;
    return {left + column * (KEY_WIDTH + KEY_GAP), y, KEY_WIDTH, KEY_HEIGHT};
  }
  const int left = (width - 7 * KEY_WIDTH - 2 * WIDE_KEY - 8 * KEY_GAP) / 2;
  if (column == 0) return {left, y, WIDE_KEY, KEY_HEIGHT};
  return {left + WIDE_KEY + KEY_GAP + (column - 1) * (KEY_WIDTH + KEY_GAP), y, column == 8 ? WIDE_KEY : KEY_WIDTH, KEY_HEIGHT};
}

WordleActivity::Box WordleActivity::tileBox(const int row, const int column) const {
  const int top = bodyTop() + COLOURS_HEIGHT, bottom = renderer.getScreenHeight() - BOTTOM - KEYS_HEIGHT - NOTE_HEIGHT;
  const int size = std::min(MOST_TILE, (bottom - top - (ROWS - 1) * TILE_GAP) / ROWS);
  const int left = (renderer.getScreenWidth() - LETTERS * size - (LETTERS - 1) * TILE_GAP) / 2;
  return {left + column * (size + TILE_GAP), top + row * (size + TILE_GAP), size, size};
}

void WordleActivity::centered(const int font, const Box& box, const char* text, const bool black, const bool bold) const {
  const auto style = bold ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
  int32_t advance = 0;
  int capital = 0;
  if (!renderer.getCodepointMetrics(font, 'H', style, advance, capital)) capital = renderer.getFontAscenderSize(font) * 3 / 4;
  const int x = box.x + (box.w - renderer.getTextWidth(font, text, style)) / 2;
  renderer.drawText(font, x, box.y + (box.h + capital) / 2 - renderer.getFontAscenderSize(font), text, black, style);
}

void WordleActivity::fitted(const Box& box, const int space, const char* text, const bool bold) const {
  const auto style = bold ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
  int font = SMALL_FONT_ID;
  for (const int larger : {UI_12_FONT_ID, UI_10_FONT_ID})
    if (renderer.getTextWidth(larger, text, style) <= box.w - 2 * space) {
      font = larger;
      break;
    }
  centered(font, box, text, true, bold);
}

// What the three colours mean, above the tiles all the time.
void WordleActivity::drawColours() const {
  constexpr int SIZE = 24, NEXT = 7;
  static constexpr struct {
    Mark mark;
    const char* name;
  } PARTS[] = {{Mark::Right, "Right place"}, {Mark::Elsewhere, "Wrong place"}, {Mark::Absent, "Not in word"}};
  const int width = renderer.getScreenWidth(), y = bodyTop() - 2;
  int texts = 0;
  int font = UI_10_FONT_ID;
  for (int pass = 0; pass < 2; ++pass) {
    texts = 0;
    for (const auto& part : PARTS) texts += renderer.getTextWidth(font, part.name) + SIZE + NEXT;
    if (texts <= width - 2 * MARGIN - 2 * 12) break;
    font = SMALL_FONT_ID;
  }
  const int gap = std::min(24, (width - 2 * MARGIN - texts) / 2);
  int x = (width - texts - 2 * gap) / 2;
  for (const auto& part : PARTS) {
    if (part.mark == Mark::Right) renderer.fillRoundedRect(x, y, SIZE, SIZE, 4, Color::Black);
    if (part.mark == Mark::Elsewhere) renderer.fillRoundedRect(x, y, SIZE, SIZE, 4, Color::LightGray);
    if (part.mark != Mark::Right) renderer.drawRoundedRect(x, y, SIZE, SIZE, part.mark == Mark::Elsewhere ? 2 : 1, 4, true);
    const int wide = renderer.getTextWidth(font, part.name);
    centered(font, {x + SIZE + NEXT, y, wide, SIZE}, part.name, true, false);
    x += SIZE + NEXT + wide + gap;
  }
}

void WordleActivity::drawTile(const Box& box, const char letter, const Mark mark, const bool active) const {
  constexpr int RADIUS = 6;
  if (mark == Mark::Right) {
    renderer.fillRoundedRect(box.x, box.y, box.w, box.h, RADIUS, Color::Black);
  } else {
    if (mark == Mark::Elsewhere) renderer.fillRoundedRect(box.x, box.y, box.w, box.h, RADIUS, Color::LightGray);
    renderer.drawRoundedRect(box.x, box.y, box.w, box.h, active || mark == Mark::Elsewhere ? 3 : 1, RADIUS, true);
  }
  if (!letter) return;
  namespace big = wordle::letters;
  const uint8_t* bits = big::BITS[letter - 'a'];
  const int left = box.x + (box.w - big::WIDTH) / 2, top = box.y + (box.h + big::CAPITAL) / 2 - big::BASELINE;
  for (int row = 0; row < big::HEIGHT; ++row, bits += big::WIDTH / 8) {
    const auto ink = [bits](const int i) { return (bits[i >> 3] >> (7 - (i & 7)) & 1) != 0; };
    for (int at = 0; at < big::WIDTH;) {
      if (!ink(at)) {
        ++at;
        continue;
      }
      const int from = at;
      while (at < big::WIDTH && ink(at)) ++at;
      renderer.fillRect(left + from, top + row, at - from, 1, mark != Mark::Right);
    }
  }
}

void WordleActivity::drawTiles(const Board& b) const {
  for (int row = 0; row < ROWS; ++row) {
    Mark marks[LETTERS] = {};
    const bool done = row < b.used, current = row == b.used && b.phase == Phase::Playing;
    if (done) wordle::judge(b.tries[row], b.word, marks);
    for (int i = 0; i < LETTERS; ++i)
      drawTile(tileBox(row, i), done ? b.tries[row][i] : current ? b.entry[i] : '\0', marks[i], current);
  }
}

void WordleActivity::drawKeys(const Board& b) const {
  Mark best[26] = {};
  for (int row = 0; row < b.used; ++row) {
    Mark marks[LETTERS];
    wordle::judge(b.tries[row], b.word, marks);
    for (int i = 0; i < LETTERS; ++i) best[b.tries[row][i] - 'a'] = std::max(best[b.tries[row][i] - 'a'], marks[i]);
  }
  for (int i = 0; i < KEY_COUNT; ++i) {
    const Box k = keyBox(i);
    const char key = KEYS[i];
    if (key == '>' || key == '<') {
      renderer.drawRoundedRect(k.x, k.y, k.w, k.h, 2, 6, true);
      fitted(k, 7, key == '>' ? "Enter" : "Del", true);
      continue;
    }
    const Mark mark = best[key - 'a'];
    if (mark == Mark::Right) renderer.fillRoundedRect(k.x, k.y, k.w, k.h, 6, Color::Black);
    if (mark == Mark::Elsewhere) renderer.fillRoundedRect(k.x, k.y, k.w, k.h, 6, Color::LightGray);
    if (mark == Mark::None || mark == Mark::Elsewhere) renderer.drawRoundedRect(k.x, k.y, k.w, k.h, 2, 6, true);
    const char text[2] = {static_cast<char>(key - 'a' + 'A'), '\0'};
    // A letter that is not in the word loses its key.
    centered(mark == Mark::Absent ? UI_10_FONT_ID : NOTOSANS_16_FONT_ID, k, text, mark != Mark::Right, mark != Mark::Absent);
  }
}

void WordleActivity::drawScore(const Board& b) const {
  const int width = renderer.getScreenWidth(), top = renderer.getScreenHeight() - BOTTOM - KEYS_HEIGHT, left = 24;
  const int percent = b.score.played ? (b.score.won * 100 + b.score.played / 2) / b.score.played : 0;
  const struct {
    int value;
    const char* name;
  } parts[] = {{b.score.played, "Played"}, {percent, "% won"}, {b.score.streak, "Streak"}, {b.score.best, "Best"}};
  const int each = (width - 2 * left) / 4;
  for (int i = 0; i < 4; ++i) {
    char text[12];
    snprintf(text, sizeof(text), "%d", parts[i].value);
    centered(NOTOSANS_18_FONT_ID, {left + i * each, top, each, 36}, text, true, true);
    centered(UI_10_FONT_ID, {left + i * each, top + 36, each, 22}, parts[i].name, true, false);
  }
  const int most = std::max(1, *std::max_element(b.score.by, b.score.by + ROWS));
  constexpr int LINE = 20;
  for (int i = 0; i < ROWS; ++i) {
    const int y = top + 68 + i * LINE, from = left + 26, count = b.score.by[i];
    char text[12];
    snprintf(text, sizeof(text), "%d", i + 1);
    centered(UI_10_FONT_ID, {left, y, 18, LINE}, text, true, false);
    const int bar = std::max(3, (width - left - from - 40) * count / most);
    const bool now = b.phase == Phase::Won && i == b.used - 1;
    renderer.fillRectDither(from, y + 3, bar, LINE - 6, now ? Color::Black : Color::DarkGray);
    if (count == 0) continue;
    snprintf(text, sizeof(text), "%d", count);
    centered(UI_10_FONT_ID, {from + bar + 4, y, 30, LINE}, text, true, now);
  }
  centered(UI_10_FONT_ID, {0, top + 68 + ROWS * LINE, width, 24}, "The next word comes at midnight.", true, false);
}

void WordleActivity::render(RenderLock&&) {
  Board b;
  {
    std::lock_guard<std::mutex> lock(guard);
    b = board;
  }
  const int width = renderer.getScreenWidth();
  renderer.clearScreen();
  char number[24] = "";
  if (b.number > 0) snprintf(number, sizeof(number), "No. %d", b.number);
  const auto& metrics = UITheme::getInstance().getMetrics();
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, width, metrics.headerHeight}, "Wordle", number);
  const Box note{0, renderer.getScreenHeight() - BOTTOM - KEYS_HEIGHT - NOTE_HEIGHT, width, NOTE_HEIGHT};

  drawColours();
  if (b.phase == Phase::NoClock || b.phase == Phase::NoWord) {
    drawTiles(b);
    const char* what = online ? "Getting today's word..." : "Today's word needs Wi-Fi.";
    fitted({0, note.y + 50, width, 40}, MARGIN, what, true);
    if (!online) fitted({0, note.y + 90, width, 40}, MARGIN, "It comes by itself once there is a connection.", false);
    renderer.displayBuffer(HalDisplay::FAST_REFRESH);
    return;
  }
  drawTiles(b);
  if (b.phase == Phase::Playing) {
    drawKeys(b);
    if (!b.note.empty()) fitted(note, MARGIN, b.note.c_str(), true);
  } else {
    const std::string text = b.phase == Phase::Won ? PRAISE[b.used - 1] : "The word was " + upper(b.word);
    fitted(note, MARGIN, text.c_str(), true);
    drawScore(b);
  }
  renderer.displayBuffer(HalDisplay::FAST_REFRESH);
}
