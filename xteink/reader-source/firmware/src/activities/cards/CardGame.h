#pragma once

#include <cstdint>

#include "CardPaint.h"
#include "CardRules.h"

// The German card game: open the pack, turn a card, say how well you knew it, and the jokers count it up.
// It knows nothing about the reader: everything outside comes through Host, so the same code is tested on a Mac.
namespace cards {

enum class Show : uint8_t {
  Frame,   // one picture of an animation: as quick as the panel can
  Settle,  // the last picture: crisp
  Clean,   // flashes once and removes every trace of older pictures
};

class Host {
 public:
  virtual ~Host() = default;
  virtual uint8_t* frame() = 0;                                    // 800 x 480 panel dots, 1 = white
  virtual void show(Show how) = 0;                                 // returns when it can be seen
  virtual uint32_t ms() = 0;
  virtual int64_t now() = 0;                                       // ms since 1970; 0 without a clock
  virtual bool waiting() = 0;                                      // somebody touched the screen: hurry up
  virtual void* memory(uint32_t bytes) = 0;                        // lives until the game ends; nullptr when full
  virtual bool read(uint32_t at, void* out, uint32_t bytes) = 0;   // from German.cards
  virtual uint32_t logBytes() = 0;                                 // the answers so far
  virtual bool readLog(uint32_t at, void* out, uint32_t bytes) = 0;
  virtual bool addLog(const void* data, uint32_t bytes) = 0;
};

enum class Do : uint8_t { Tap, Next, Previous, Up, Down, Back, Idle };
struct Event {
  Do what = Do::Idle;
  int16_t x = 0, y = 0;
};

class CardGame {
 public:
  explicit CardGame(Host& host) : host(host) {}
  bool begin();                  // false: German.cards is missing or damaged, or no memory
  bool handle(const Event& e);   // false: leave the game
  void again();                  // draws the same picture once more, after another screen was on top
  const char* problem() const { return trouble; }
  // Wants an Idle event when nothing was touched for a few seconds.
  bool idles() const { return rough || (scene == Scene::Home && hops < 8); }

  enum class Scene : uint8_t { Home, Front, Back, Receipt };
  Scene where() const { return scene; }
  int cardNow() const { return n; }
  const Deck& cards() const { return deck; }

 private:
  struct Entry {
    int64_t at;
    uint16_t n;
    uint8_t rating, type;  // type 1 answer, 2 undo, 3 ten more words
    uint16_t row, check;
  };
  struct HudItem {
    int x, w;
  };
  int64_t now();
  bool loadLog();
  bool write(uint8_t type, int rating, int64_t at);
  static uint16_t check(const Entry& e);
  bool loadPicture(int id, Picture& p);
  bool loadFaces();

  void base();                                    // table, top line
  void hud(int pressed = -1);
  void troupe(int hop = -1, int up = 0);          // the six jokers
  void buttons(int pressed = 0);                  // Again, Hard, Good, Easy
  void card(const Picture& p, int x, int y, int tilt = 0);
  void drawHome(int pressed = 0, int hop = -1, int up = 0, bool pack = true);
  void drawCard(int pressed = 0, int hudPressed = -1);
  void bubble(int joker, const char* text, int up);
  void drawReceipt(int lines, float tarot);
  void rest(bool clean = false);                  // the crisp picture an animation ends on
  template <typename F>
  void animate(int length, int least, F draw);

  void goHome(bool clean);
  void openPack();
  void next();
  void deal();
  void turn();
  void rate(int rating);
  void count(const Award& a);
  void forgot();
  void undo();
  void finish();
  void tellJoker(int i);

  Host& host;
  Paint paint;
  Deck deck;
  Scene scene = Scene::Home;
  Font fonts[4];
  Picture table_, troupe_[6], sad, bigJoker, bigRocket, corner, pack, back, tarot;
  Picture face[2];
  uint8_t* faceDots = nullptr;
  uint32_t facesAt = 0;
  const char* trouble = "";
  int n = 0, last = 0, row = 0, done = 0, shownPoints = 0, hops = 0, sinceClean = 0;
  int64_t lastAt = 0;
  uint32_t lastAtMs = 0;
  uint32_t frameMs = 150;    // how long the panel needed for the last picture
  bool unsaved = false;
  bool rough = false;        // the last picture was an animation's: show it crisply when there is time
};

}  // namespace cards
