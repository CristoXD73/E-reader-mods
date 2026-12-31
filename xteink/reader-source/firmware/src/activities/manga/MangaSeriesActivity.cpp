#include "MangaSeriesActivity.h"

#include <GfxRenderer.h>
#include <HalStorage.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <PageFiles.h>

#include <algorithm>

#include "MangaReaderActivity.h"
#include "activities/ActivityManager.h"
#include "activities/network/WifiSelectionActivity.h"
#include "components/UITheme.h"
#include "manga/MangaCatalogs.h"

namespace fui = freeink::ui;
using namespace manga;

MangaSeriesActivity::MangaSeriesActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, Series series)
    : UiListActivity("MangaSeries", renderer, mappedInput, /*wantsTouchLongPress=*/true), series(std::move(series)) {}

void MangaSeriesActivity::onEnter() {
  UiListActivity::onEnter();
  reload();
  if (!series.catalog.empty() && !MANGA.prefs.cardOnly) askCatalog();
}

void MangaSeriesActivity::reload() {
  RenderLock lock;
  if (const Series* known = MANGA.find(series.key())) series = *known;
  chapters = MANGA.chapters(series);
  progress = MANGA.progress(series);
  remember();
}

// The library shows how much there is to read.
void MangaSeriesActivity::remember() {
  if (Series* known = MANGA.find(series.key())) {
    const auto count = static_cast<uint16_t>(chapters.size());
    const auto left = static_cast<uint16_t>(MangaStore::unread(chapters, progress));
    if (known->chapters == count && known->unread == left) return;
    known->chapters = count;
    known->unread = left;
    MANGA.save();
  }
}

void MangaSeriesActivity::askCatalog() {
  if (asking || !worker::online()) return;
  askFailed = false;
  answer = std::make_shared<std::vector<Chapter>>();
  asking = worker::ask([series = series, language = MANGA.prefs.language, answer = answer](worker::Ticket&) {
    return fetchChapters(series, language, *answer);
  });
}

void MangaSeriesActivity::connect() {
  auto wifi = makeUniqueNoThrow<WifiSelectionActivity>(renderer, mappedInput);
  if (!wifi) return;
  startActivityForResult(std::move(wifi), [this](const ActivityResult&) {
    askCatalog();
    requestUpdate();
  });
}

void MangaSeriesActivity::loop() {
  if (asking && asking->done) {
    if (asking->good && !answer->empty()) {
      MANGA.saveOnlineChapters(series, *answer);
      MANGA.keepMarks(series.key(), *answer);
      reload();
    } else {
      askFailed = true;
    }
    asking.reset();
    answer.reset();
    requestUpdate();
  }
  if (news != worker::news() && !series.catalog.empty() && !popup.isActive()) {
    // A chapter that arrived on the card shows at once; how far the next one is, only now and then.
    const int left = worker::leftOf(series);
    if (left != leftBefore || millis() - drawnAt > 10000) {
      news = worker::news();
      if (left != leftBefore) reload();
      leftBefore = left;
      drawnAt = millis();
      requestUpdate();
    }
  }
  UiListActivity::loop();
}

int MangaSeriesActivity::chapterAt(const int row) const {
  const int at = row - FIRST_CHAPTER;
  return MANGA.prefs.lastFirst ? static_cast<int>(chapters.size()) - 1 - at : at;
}

// Where reading goes on: the chapter it stopped in, or the first one that was not read.
int MangaSeriesActivity::nextToRead() const {
  const auto isRead = [this](const Chapter& c) {
    const auto it = progress.chapters.find(c.key);
    return it != progress.chapters.end() && it->second.read;
  };
  const auto last = std::find_if(chapters.begin(), chapters.end(), [this](const Chapter& c) { return c.key == series.chapter; });
  if (last != chapters.end() && !isRead(*last)) return static_cast<int>(last - chapters.begin());
  const auto from = last == chapters.end() ? chapters.begin() : last;
  auto next = std::find_if_not(from, chapters.end(), isRead);
  if (next == chapters.end()) next = std::find_if_not(chapters.begin(), chapters.end(), isRead);
  return next == chapters.end() ? 0 : static_cast<int>(next - chapters.begin());
}

void MangaSeriesActivity::fillRow(const int row, fui::ListItem& item) {
  label.clear();
  value.clear();
  subtitle.clear();
  item.actionValue = static_cast<int16_t>(row);
  if (row == 0) {
    if (chapters.empty()) {
      label = asking ? "Getting the chapters" : series.catalog.empty() ? "Nothing to read in here"
                                            : worker::online()         ? "The website does not answer"
                                                                       : "Connect to Wi-Fi";
      subtitle = asking ? "One moment" : series.catalog.empty() ? "" : "Tap to try again";
    } else {
      const Chapter& next = chapters[nextToRead()];
      const auto seen = progress.chapters.find(next.key);
      const bool begun = series.opened != 0;
      label = begun ? "Continue reading" : "Start reading";
      subtitle = next.name;
      if (seen != progress.chapters.end() && seen->second.pages)
        subtitle += ", page " + std::to_string(seen->second.page + 1) + " of " + std::to_string(seen->second.pages);
    }
  } else if (row == 1) {
    label = "Options";
    subtitle = series.catalog.empty() ? "Reading direction, size, marks" : "Reading direction, size, downloads, library";
    const int left = series.catalog.empty() ? 0 : worker::leftOf(series);
    value = asking && !chapters.empty() ? "Looking for new chapters"
            : left > 0                  ? std::to_string(left) + " to download"
            : askFailed                 ? "No answer"
                                        : "";
  } else {
    const int at = chapterAt(row);
    if (at < 0 || at >= static_cast<int>(chapters.size())) return;
    const Chapter& c = chapters[at];
    label = c.name;
    const auto seen = progress.chapters.find(c.key);
    if (seen != progress.chapters.end())
      value = seen->second.read ? "Read" : std::to_string(seen->second.page + 1) + " / " + std::to_string(seen->second.pages);
    if (!series.catalog.empty()) {
      std::string where = "On the card";
      if (c.path.empty()) {
        const auto place = worker::placeOf(series, c);
        using Is = worker::Place::Is;
        where = place.is == Is::Waiting  ? "Waiting"
                : place.is == Is::Failed ? "Tried again later"
                : place.is == Is::None   ? ""
                : place.pages == 0       ? "Downloading"
                                         : "Downloading " + std::to_string(place.got) + " of " + std::to_string(place.pages);
      }
      if (!where.empty()) value += (value.empty() ? "" : ", ") + where;
    }
  }
  item.label = label.c_str();
  if (!subtitle.empty()) item.subtitle = subtitle.c_str();
  if (!value.empty()) item.value = value.c_str();
}

void MangaSeriesActivity::buildScreen(UiScreen& screen) {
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
    static_cast<MangaSeriesActivity*>(ctx)->fillRow(index, item);
  };
  props.rowProviderCtx = this;
  syncListViewport(screen, props);
  screen.list(props);
}

void MangaSeriesActivity::read(const std::string& chapter) {
  MANGA.put(series);
  auto reader = makeUniqueNoThrow<MangaReaderActivity>(renderer, mappedInput, series, chapter);
  if (!reader) return;
  startActivityForResult(std::move(reader), [this](const ActivityResult&) {
    reload();
    requestUpdate();
  });
}

void MangaSeriesActivity::activateIndex(const int index) {
  if (popup.isActive() || index < 0 || index >= listCount()) return;
  app.clearTapFlash();
  nav.selected = index;
  if (index == 1) return openOptions();
  if (chapters.empty()) {
    if (series.catalog.empty()) return onBackButton();
    if (worker::online())
      askCatalog();
    else
      connect();
    return requestUpdate();
  }
  if (index == 0) {
    const Chapter& next = chapters[nextToRead()];
    return read(next.key == series.chapter ? "" : next.key);
  }
  const Chapter& chosen = chapters[chapterAt(index)];
  const auto seen = progress.chapters.find(chosen.key);
  read(chosen.key == series.chapter && seen != progress.chapters.end() && !seen->second.read ? "" : chosen.key);
}

void MangaSeriesActivity::confirm(const std::string& question, const char* yes, std::function<void()> then) {
  const char* options[] = {tr(STR_CANCEL), yes};
  popup.showMessage(series.name.c_str(), question.c_str(), options, 2, 0, [this, then = std::move(then)](const int chosen) {
    if (chosen == 1) {
      then();
      reload();
    }
    requestUpdate();
  });
  requestUpdate();
}

void MangaSeriesActivity::mark(const int first, const int last, const bool read) {
  for (int i = std::max(0, first); i <= last && i < static_cast<int>(chapters.size()); ++i) {
    if (read) {
      progress.chapters[chapters[i].key].read = true;
    } else {
      progress.chapters.erase(chapters[i].key);
    }
  }
  MANGA.put(series);
  MANGA.saveProgress(series, progress);
}

void MangaSeriesActivity::onRowLongPress(const int index) {
  if (popup.isActive() || index < 0 || index >= listCount()) return;
  app.clearTapFlash();
  nav.selected = index;
  if (index < FIRST_CHAPTER) return openOptions();
  const int at = chapterAt(index);
  const Chapter chosen = chapters[at];
  const auto seen = progress.chapters.find(chosen.key);
  const bool isRead = seen != progress.chapters.end() && seen->second.read;
  enum Do { Mark, Before, Load, Stop, Delete };
  std::vector<const char*> names{isRead ? "Mark as not read" : "Mark as read"};
  std::vector<Do> actions{Mark};
  if (at > 0) {
    names.push_back("Mark all before it as read");
    actions.push_back(Before);
  }
  if (chosen.path.empty()) {
    const bool queued = worker::queued(series, chosen);
    names.push_back(queued ? "Stop its download" : "Download");
    actions.push_back(queued ? Stop : Load);
  } else if (chosen.path != series.path) {
    names.push_back("Delete from the card");
    actions.push_back(Delete);
  }
  popup.show(chosen.name.c_str(), names.data(), static_cast<int>(names.size()), 0, [this, at, chosen, isRead, actions](const int i) {
    switch (actions[i]) {
      case Mark:
        mark(at, at, !isRead);
        break;
      case Before:
        mark(0, at - 1, true);
        break;
      case Load:
        MANGA.toLibrary(MANGA.put(series).key(), true);
        MANGA.save();
        worker::download(series, {chosen});
        break;
      case Stop:
        worker::cancel(series.key(), chosen.key);
        break;
      case Delete:
        return confirm("Delete “" + chosen.name + "” from the card?", tr(STR_DELETE), [chosen] {
          if (!(isArchiveName(chosen.path) ? Storage.remove(chosen.path.c_str()) : Storage.removeDir(chosen.path.c_str())))
            LOG_ERR("MANGA", "Cannot delete %s", chosen.path.c_str());
        });
    }
    reload();
    requestUpdate();
  });
  requestUpdate();
}

void MangaSeriesActivity::openView(const int which) {
  static const char* const ways[] = {"As in the settings", "Right to left", "Left to right", "Downwards"};
  static const char* const turns[] = {"As in the settings", "Upright", "On its side"};
  static const char* const zooms[] = {"As in the settings", "Smart", "Full width", "Full height", "Whole page", "Bigger"};
  const int now = which == 0   ? static_cast<int>(progress.view.direction)
                  : which == 1 ? static_cast<int>(progress.view.turn)
                               : static_cast<int>(progress.view.zoom);
  popup.show(which == 0 ? "Reading direction" : which == 1 ? "How the reader is held" : "Size of the pages",
             which == 0 ? ways : which == 1 ? turns : zooms, which == 0 ? 4 : which == 1 ? 3 : 6, now, [this, which](const int i) {
               if (which == 0) progress.view.direction = static_cast<Direction>(i);
               if (which == 1) progress.view.turn = static_cast<Turn>(i);
               if (which == 2) progress.view.zoom = static_cast<Zoom>(i);
               MANGA.put(series);
               MANGA.saveProgress(series, progress);
               requestUpdate();
             });
  requestUpdate();
}

void MangaSeriesActivity::openDownloads() {
  static const char* const names[] = {"The next chapter", "The next 5 chapters", "All chapters not read yet", "All chapters"};
  popup.show("Download", names, 4, 0, [this](const int chosen) {
    std::vector<Chapter> wanted;
    const int from = chosen == 3 ? 0 : nextToRead();
    const size_t most = chosen == 0 ? 1 : chosen == 1 ? 5 : chapters.size();
    for (int i = from; i < static_cast<int>(chapters.size()) && wanted.size() < most; ++i) {
      const auto seen = progress.chapters.find(chapters[i].key);
      const bool isRead = seen != progress.chapters.end() && seen->second.read;
      if (chapters[i].path.empty() && (chosen == 3 || !isRead)) wanted.push_back(chapters[i]);
    }
    // What is downloaded belongs to the library.
    MANGA.toLibrary(MANGA.put(series).key(), true);
    MANGA.save();
    worker::download(series, wanted);
    requestUpdate();
  });
  requestUpdate();
}

void MangaSeriesActivity::openOptions() {
  enum Do { Way, Held, Size, Load, Look, Library, AllRead, NoneRead, Delete };
  std::vector<const char*> names{"Reading direction", "How the reader is held", "Size of the pages"};
  std::vector<Do> actions{Way, Held, Size};
  const auto add = [&](const char* name, const Do action) {
    names.push_back(name);
    actions.push_back(action);
  };
  const Series* known = MANGA.find(series.key());
  const bool inLibrary = known && known->inLibrary;
  const bool online = !series.catalog.empty();
  if (online) {
    if (!chapters.empty()) add("Download", Load);
    add("Look for new chapters", Look);
    add(inLibrary ? "Take out of the library" : "Put into the library", Library);
  }
  if (!chapters.empty()) {
    add("Mark all as read", AllRead);
    add("Mark all as not read", NoneRead);
  }
  if (Storage.exists(series.path.c_str())) add(online ? "Delete the downloads" : "Delete from the card", Delete);
  popup.show(series.name.c_str(), names.data(), static_cast<int>(names.size()), 0, [this, actions, inLibrary, online](const int i) {
    switch (actions[i]) {
      case Way:
      case Held:
      case Size:
        return openView(static_cast<int>(actions[i]));
      case Load:
        return openDownloads();
      case Look:
        if (worker::online())
          askCatalog();
        else
          connect();
        break;
      case Library:
        MANGA.toLibrary(MANGA.put(series).key(), !inLibrary);
        MANGA.save();
        break;
      case AllRead:
      case NoneRead:
        mark(0, static_cast<int>(chapters.size()) - 1, actions[i] == AllRead);
        break;
      case Delete:
        return confirm(online ? "Delete all downloaded chapters from the card?" : "Delete this manga from the card?", tr(STR_DELETE),
                       [this, online] {
                         const bool gone = isArchiveName(series.path) ? Storage.remove(series.path.c_str())
                                                                      : Storage.removeDir(series.path.c_str());
                         if (!gone) LOG_ERR("MANGA", "Cannot delete %s", series.path.c_str());
                         if (gone && !online) onBackButton();
                       });
    }
    reload();
    requestUpdate();
  });
  requestUpdate();
}

bool MangaSeriesActivity::handleCustomInput() {
  return popup.handleInput(mappedInput, [this] { requestUpdate(); });
}

void MangaSeriesActivity::onBackButton() {
  if (activityManager.somethingBehind()) return finish();
  activityManager.goToManga();
}

void MangaSeriesActivity::render(RenderLock&& lock) {
  if (popup.isActive() && behind != popup.number()) {
    behind = popup.number();
    drawList();
  }
  if (popup.processRender(renderer, mappedInput)) return;
  UiListActivity::render(std::move(lock));
}
