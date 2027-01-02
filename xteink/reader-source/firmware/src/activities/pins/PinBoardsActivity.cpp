#include "PinBoardsActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>
#include <Memory.h>

#include "PinsActivity.h"
#include "activities/util/KeyboardEntryActivity.h"
#include "components/UITheme.h"

namespace fui = freeink::ui;

void PinBoardsActivity::onEnter() {
  reload();
  UiListActivity::onEnter();
}

void PinBoardsActivity::reload() {
  auto now = pins::boards();
  RenderLock lock;
  boards = std::move(now);
}

void PinBoardsActivity::fillRow(const int row, fui::ListItem& item) {
  item.actionValue = static_cast<int16_t>(row);
  subtitle.clear();
  if (row < static_cast<int>(boards.size())) {
    label = boards[row].name;
    // Whose it is: between the website and the name of the feed.
    const std::string& feed = boards[row].feed;
    const size_t end = feed.rfind('/'), from = feed.rfind('/', end - 1) + 1;
    subtitle = feed.compare(end, std::string::npos, "/feed.rss") == 0 ? "All public pins" : "by " + feed.substr(from, end - from);
  } else {
    label = "Add a board";
    subtitle = "A profile name, or name/board. It has to be public.";
  }
  item.label = label.c_str();
  item.subtitle = subtitle.c_str();
}

void PinBoardsActivity::buildScreen(UiScreen& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  screen.setContentMarginFromScreen(fui::Insets{
      static_cast<int16_t>(safe.y + metrics.topPadding + metrics.headerHeight),
      static_cast<int16_t>(renderer.getScreenWidth() - (safe.x + safe.width)),
      static_cast<int16_t>(renderer.getScreenHeight() - (safe.y + safe.height)), static_cast<int16_t>(safe.x)});
  screen.spacer(static_cast<int16_t>(metrics.verticalSpacing));
  fui::ListProps props;
  props.count = static_cast<uint16_t>(listCount());
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch | fui::InputLongPress;
  props.rowProvider = [](void* ctx, const uint16_t index, fui::ListItem& item) {
    static_cast<PinBoardsActivity*>(ctx)->fillRow(index, item);
  };
  props.rowProviderCtx = this;
  syncListViewport(screen, props);
  screen.list(props);
}

void PinBoardsActivity::render(RenderLock&& lock) {
  if (popup.isActive() && behind != popup.number()) {
    behind = popup.number();
    drawList();
  }
  if (popup.processRender(renderer, mappedInput)) return;
  UiListActivity::render(std::move(lock));
}

bool PinBoardsActivity::handleCustomInput() {
  return popup.handleInput(mappedInput, [this] { requestUpdate(); });
}

void PinBoardsActivity::open(const pins::Board& board) {
  auto page = makeUniqueNoThrow<PinsActivity>(renderer, mappedInput, board);
  if (!page) return;
  startActivityForResult(std::move(page), [this](const ActivityResult&) {
    reload();
    requestUpdate();
  });
}

void PinBoardsActivity::type(const std::string& before) {
  auto keyboard = makeUniqueNoThrow<KeyboardEntryActivity>(renderer, mappedInput, "Profile, or name/board", before, 200, InputType::Url);
  if (!keyboard) return;
  startActivityForResult(std::move(keyboard), [this](const ActivityResult& result) {
    requestUpdate();
    if (result.isCancelled) return;
    const std::string typed = std::get<KeyboardResult>(result.data).text, feed = pins::feedOf(typed);
    if (typed.empty()) return;
    if (feed.empty()) {
      static const char* const options[] = {"OK"};
      popup.showMessage("Pinterest", "Type the name of a profile, or name/board.", options, 1, 0, [](int) {});
      return;
    }
    // It goes on the list once its pins came, so a wrong name leaves nothing behind.
    open({feed, pins::nameOf(feed)});
  });
}

void PinBoardsActivity::activateIndex(const int index) {
  if (popup.isActive() || index < 0 || index >= listCount()) return;
  app.clearTapFlash();
  if (index == static_cast<int>(boards.size())) return type("");
  open(pins::Board(boards[index]));
}

void PinBoardsActivity::onRowLongPress(const int index) {
  if (popup.isActive() || index < 0 || index >= listCount()) return;
  if (index >= static_cast<int>(boards.size())) return activateIndex(index);
  app.clearTapFlash();
  const pins::Board board = boards[index];
  static const char* const options[] = {"Open", "Take this board away"};
  popup.show(board.name.c_str(), options, 2, 0, [this, board](const int chosen) {
    if (chosen == 0) return open(board);
    pins::drop(board.feed);
    reload();
  });
  requestUpdate();
}
