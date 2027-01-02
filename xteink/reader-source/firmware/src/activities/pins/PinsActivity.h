#pragma once

#include <memory>
#include <string>
#include <vector>

#include "Pins.h"
#include "activities/UiListActivity.h"
#include "manga/MangaWorker.h"

// The pins of one board: small ones side by side, one of them as large as the screen, saving it, and making it the
// sleep screen.
class PinsActivity final : public UiListActivity {
 public:
  PinsActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, pins::Board board)
      : UiListActivity("Pins", renderer, mappedInput), board(std::move(board)) {}

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool preventAutoSleep() override { return asking || opening || working; }
  bool keepsColors() const override { return large != nullptr; }  // a picture is no negative, also in dark mode

 private:
  enum Bar { PREVIOUS_PAGE, NEXT_PAGE, AGAIN };
  static constexpr freeink::ui::ActionId ACTION_BAR = ACTION_USER;
  static constexpr int COLUMNS = 3, WIDTH = 136, HEIGHT = 204;  // most pins are 2 to 3
  static constexpr int BAR_Y = 724;                             // the buttons under the large picture

  struct Item {
    pins::Pin pin;
    greycovers::Cover cover;
    bool failed = false;
  };
  struct Answer {
    std::vector<pins::Pin> pins;
    std::string why;
    greycovers::Cover cover;
    bool odd = false, kept = false;
  };

  int listCount() const override { return static_cast<int>(items.size()); }
  int pages() const { return std::max(1, (listCount() + perPage - 1) / perPage); }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  bool handleCustomInput() override;
  bool handleButtons() override;
  const char* headerTitle() const override { return board.name.c_str(); }

  static void barAction(const freeink::ui::ActionEvent& event, void* user);
  void ask();
  void fill(std::vector<pins::Pin> from);
  void takeSmall();
  void askSmall();
  void turn(int by);
  void open(int index, bool wholePicture);
  void keep(bool asSleepScreen);
  void tapped(int x, int y);
  void button(int x, int width, const char* label, bool filled) const;
  void drawBar() const;

  pins::Board board;
  std::vector<Item> items;
  int page = 0, perPage = COLUMNS * 3, fresh = 0;
  bool wifiAsked = false, old = false;  // old: what was kept from the last time
  std::string why;

  manga::worker::TicketPtr asking, pressing, opening, working;
  std::shared_ptr<Answer> answer, smallNow, largeNow;
  int pressed = -1;

  greycovers::Cover large;
  int at = 0, wanted = 0;
  bool whole = true, odd = false, kept = false, bar = true, sleeping = false, slowOpening = false;
  unsigned long openingSince = 0;
  const char* say = nullptr;
};
