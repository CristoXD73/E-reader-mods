#pragma once

#include <memory>
#include <string>
#include <vector>

#include "activities/UiListActivity.h"
#include "components/OptionPopup.h"
#include "manga/MangaStore.h"
#include "manga/MangaWorker.h"

// One manga: go on reading, its chapters, and what else can be done with it.
class MangaSeriesActivity final : public UiListActivity {
 public:
  MangaSeriesActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, manga::Series series);

  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool preventAutoSleep() override { return asking != nullptr; }

 private:
  static constexpr int FIRST_CHAPTER = 2;  // the rows before the chapters
  int listCount() const override { return FIRST_CHAPTER + static_cast<int>(chapters.size()); }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  void onRowLongPress(int index) override;
  bool handleCustomInput() override;
  void onBackButton() override;
  const char* headerTitle() const override { return series.name.c_str(); }

  void reload();
  void askCatalog();
  void connect();
  void read(const std::string& chapter);
  void openOptions();
  void openView(int which);
  void openDownloads();
  void confirm(const std::string& question, const char* yes, std::function<void()> then);
  void mark(int first, int last, bool read);
  void remember();
  int chapterAt(int row) const;  // from the row to the place in `chapters`
  int nextToRead() const;
  void fillRow(int row, freeink::ui::ListItem& item);

  manga::Series series;
  std::vector<manga::Chapter> chapters;
  manga::Progress progress;
  manga::worker::TicketPtr asking;
  std::shared_ptr<std::vector<manga::Chapter>> answer;
  bool askFailed = false;
  uint32_t news = 0;
  int leftBefore = -1;     // chapters that were still to come
  uint32_t drawnAt = 0;    // when the news of the downloads were drawn last
  OptionPopup popup;
  uint32_t behind = 0;  // the question the list was drawn behind
  std::string label, value, subtitle;  // of the row that is being drawn
};
