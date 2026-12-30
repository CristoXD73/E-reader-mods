#pragma once

#include <string>
#include <vector>

#include "SleepPictures.h"
#include "activities/UiListActivity.h"
#include "manga/MangaWorker.h"

// Choosing the sleep screen: all covers and pictures of the card in a list, one of them as large as the screen, how it
// looks while the reader sleeps, and making it the sleep screen.
class SleepPicturesActivity final : public UiListActivity {
 public:
  SleepPicturesActivity(GfxRenderer& renderer, MappedInputManager& mappedInput) : UiListActivity("SleepPictures", renderer, mappedInput) {}

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  void prepareForSleep() override { lightAgain = false; }
  bool preventAutoSleep() override { return finding || opening || saving || view == View::Trying; }
  bool keepsColors() const override { return view != View::List; }  // it looks as it will while sleeping, also in dark mode

 private:
  enum class View : uint8_t { List, Large, Trying };
  enum Bar { PREVIOUS_PAGE, NEXT_PAGE };
  static constexpr freeink::ui::ActionId ACTION_BAR = ACTION_USER, ACTION_TAB = ACTION_USER + 1;
  static constexpr int COLUMNS = 3, WIDTH = 114, HEIGHT = 190;  // the shape of the screen
  static constexpr int BAR_Y = 724;                             // the buttons under the large picture

  struct Item {
    sleeppictures::Source source;
    greycovers::Cover cover;
    manga::CoverLook look;
    bool looked = false;
  };
  struct Answer {
    std::vector<sleeppictures::Source> found;
    greycovers::Cover cover;
    bool odd = false;
  };

  int listCount() const override { return static_cast<int>(shown.size()); }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  bool handleCustomInput() override;
  bool handleButtons() override;
  const char* headerTitle() const override { return "Sleep screen"; }

  static void barAction(const freeink::ui::ActionEvent& event, void* user);
  static void tabAction(const freeink::ui::ActionEvent& event, void* user);
  void look();  // at the card
  void choose(int tab);
  void sift();
  void takeSmall();
  void askSmall();
  void turn(int by);
  int pages() const { return std::max(1, (listCount() + perPage - 1) / perPage); }

  void open(int index, bool wholePicture);
  void tapped(int x, int y);
  void tryIt(bool on);
  void keep();
  void drawBar() const;
  void button(int x, int width, const char* label, bool filled) const;

  std::vector<Item> items;
  std::vector<int> shown;  // the items of the chosen tab
  int tab = 0, page = 0, perPage = COLUMNS * 3, fresh = 0;

  manga::worker::TicketPtr finding, pressing, opening, saving;
  std::shared_ptr<Answer> foundNow, smallNow, largeNow;
  int pressed = -1, wanted = -1;

  View view = View::List;
  greycovers::Cover large;
  int at = -1;  // which of the shown ones is large
  bool whole = false, odd = false;
  bool saved = false;       // said under the list until the next step
  std::string nowPath;      // what was made the sleep screen here
  bool slowOpening = false;  // only then it is said that a picture is being opened
  unsigned long openingSince = 0;
  const char* trouble = nullptr;
  bool lightAgain = false;
  unsigned long tryingSince = 0;
};
