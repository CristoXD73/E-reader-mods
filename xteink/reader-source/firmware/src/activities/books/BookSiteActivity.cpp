#include "BookSiteActivity.h"

#include <GfxRenderer.h>
#include <HalStorage.h>
#include <I18n.h>
#include <LibraryBuilder.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>
#include <climits>

#include "OpdsServerStore.h"
#include "RecentBooksStore.h"
#include "activities/ActivityManager.h"
#include "activities/browser/OpdsBookBrowserActivity.h"
#include "activities/network/WifiSelectionActivity.h"
#include "activities/util/KeyboardEntryActivity.h"
#include "components/UITheme.h"
#include "util/BookCacheUtils.h"

namespace fui = freeink::ui;
using namespace manga;

namespace {
constexpr unsigned long PROGRESS_MS = 2500;
constexpr int SOME = 25;
constexpr size_t MOST_PAGES = 12;  // that Back remembers
}  // namespace

BookSiteActivity::BookSiteActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::string url, std::string name)
    : UiListActivity("BookSite", renderer, mappedInput), name(std::move(name)) {
  page.heading = this->name;
  page.url = std::move(url);
}

void BookSiteActivity::onEnter() {
  UiListActivity::onEnter();
  app.on(ACTION_AGAIN, &BookSiteActivity::againAction, this);
  if (rows.empty() && !asking && why.empty()) open(page.url, name);
}

void BookSiteActivity::onExit() {
  if (asking) asking->stop = true;
  if (making) {
    job->stop = true;
    making->stop = true;
  }
  UiListActivity::onExit();
}

// -------------------------------------------------------------------------------------------------- asking the website

// True when there is no network; then it is asked for, and `then` follows.
bool BookSiteActivity::needsWifi(std::function<void()> then) {
  if (worker::online()) {
    wifiAsked = false;
    return false;
  }
  if (wifiAsked) {
    wifiAsked = false;
    say("There is no Wi-Fi.");
    return true;
  }
  wifiAsked = true;
  auto wifi = makeUniqueNoThrow<WifiSelectionActivity>(renderer, mappedInput);
  if (!wifi) return true;
  startActivityForResult(std::move(wifi), [this, then = std::move(then)](const ActivityResult&) {
    then();
    requestUpdate();
  });
  return true;
}

// Words that only have to be read; on an empty screen they stand there instead.
void BookSiteActivity::say(const std::string& words) {
  if (rows.empty()) {
    RenderLock lock;
    why = words;
  } else {
    static const char* const options[] = {"OK"};
    popup.showMessage(name.c_str(), words.c_str(), options, 1, 0, [](int) {});
  }
  requestUpdate();
}

void BookSiteActivity::open(const std::string& url, const std::string& heading, const bool addToList) {
  if (asking || making) return;
  if (needsWifi([this, url, heading, addToList] { open(url, heading, addToList); })) return;
  {
    RenderLock lock;
    why.clear();
    more = addToList;
    wantedUrl = url;
    wantedHeading = heading;
    answer = std::make_shared<Answer>();
    if (looking.empty())
      asking = worker::ask([url, answer = answer](worker::Ticket&) { return books::open(url, answer->look, answer->why); });
    else
      asking = worker::ask([ways = searches, words = looking, answer = answer](worker::Ticket&) {
        return books::search(ways, words, answer->look, answer->why);
      });
  }
  requestUpdate();
}

// The website answered.
void BookSiteActivity::take() {
  const bool good = asking->good;
  web::BookLook look = std::move(answer->look);
  const std::string problem = answer->why.empty() ? "That did not work." : answer->why;
  {
    RenderLock lock;
    asking.reset();
    answer.reset();
    looking.clear();
  }
  if (!good) {
    if (more) page.look.next.clear();
    return say(problem);
  }
  if (look.catalogue) return openCatalogue(look.at);
  {
    RenderLock lock;
    if (!look.searches.empty()) searches = look.searches;
    if (more) {
      const size_t from = page.look.chapters.size() + page.look.books.size();
      const auto add = [](auto& to, auto& news) {
        for (auto& n : news)
          if (to.size() < 2000 && std::none_of(to.begin(), to.end(), [&](const auto& t) { return t.url == n.url; })) to.push_back(std::move(n));
      };
      page.selected = nav.selected;
      add(page.look.chapters, look.chapters);
      std::stable_sort(page.look.chapters.begin(), page.look.chapters.end(),
                       [](const web::Part& a, const web::Part& b) { return a.number < b.number; });
      add(page.look.books, look.books);
      // A next page with nothing new is the last one.
      page.look.next = page.look.chapters.size() + page.look.books.size() > from ? look.next : "";
    } else {
      if (!rows.empty()) {
        page.selected = nav.selected;
        if (before.size() >= MOST_PAGES) before.erase(before.begin() + 1);
        before.push_back(std::move(page));
      }
      page = Page{};
      page.heading = wantedHeading;
      page.url = wantedUrl;
      page.look = std::move(look);
    }
    arrange();
  }
  moveSelectionTo(std::min(page.selected, std::max(0, listCount() - 1)));
  requestUpdate();
}

void BookSiteActivity::openCatalogue(const std::string& url) {
  OpdsServer server;
  server.name = wantedHeading;
  server.url = url;
  auto catalogue = makeUniqueNoThrow<OpdsBookBrowserActivity>(renderer, mappedInput, std::move(server), false, true);
  if (!catalogue) return;
  const bool alone = rows.empty();
  startActivityForResult(std::move(catalogue), [this, alone](const ActivityResult&) {
    if (alone) return finish();
    requestUpdate();
  });
}

// Which rows the page has. What is a book comes first.
void BookSiteActivity::arrange() {
  rows.clear();
  const web::BookLook& l = page.look;
  const auto each = [this](const Kind kind, const size_t count) {
    for (size_t i = 0; i < count; ++i) rows.push_back({kind, static_cast<int16_t>(i)});
  };
  if (!searches.empty()) rows.push_back({Kind::Find, 0});
  each(Kind::File, l.files.size());
  if (!l.chapters.empty()) rows.push_back({Kind::Whole, 0});
  each(Kind::Chapter, l.chapters.size());
  if (l.readable && l.chapters.empty()) rows.push_back({Kind::Words, 0});
  if (page.all) {
    each(Kind::Link, l.links.size());
    return;
  }
  each(Kind::Book, l.books.size());
  if (!l.next.empty()) rows.push_back({Kind::More, 0});
  each(Kind::List, l.lists.size());
  if (l.links.size() > l.books.size()) rows.push_back({Kind::Everything, 0});
}

// ---------------------------------------------------------------------------------------------------------- the book

void BookSiteActivity::make(const std::string& what, std::function<bool(books::Job&)> work) {
  if (asking || making) return;
  if (needsWifi([this, what, work] { make(what, work); })) return;
  {
    RenderLock lock;
    makingName = what;
    shownDone = -1;
    shownAt = millis();
    job = std::make_shared<books::Job>();
    making = worker::ask([job = job, work = std::move(work)](worker::Ticket&) { return work(*job); });
  }
  requestUpdate();
}

// The book is there, or it is not.
void BookSiteActivity::took() {
  const books::JobPtr was = job;
  {
    RenderLock lock;
    making.reset();
    job.reset();
  }
  if (was->path.empty()) {
    if (was->webPage) return open(makingUrl, makingName);
    return say(was->why.empty() ? "That did not work." : was->why);
  }
  clearReplacedBook(was->path);
  library::markLibraryIndexDirty();
  RECENT_BOOKS.addArrived(was->path);
  static const char* const options[] = {"Read it now", "Stay here"};
  const std::string words = was->why.empty() ? "It is in your library." : "It is in your library, but it ends early. " + was->why;
  popup.showMessage(makingName.c_str(), words.c_str(), options, 2, 0, [this, path = was->path](const int chosen) {
    if (chosen == 0) activityManager.goToReader(path);
  });
  requestUpdate();
}

void BookSiteActivity::file(const web::Way& way) {
  const std::string title = books::nameOf(page.look, way), path = books::placeFor(title), url = way.url.str();
  const auto get = [this, title, path, url, from = page.look.at] {
    makingUrl = url;
    make(title, [url, from, path](books::Job& j) { return books::getFile(url, from, path, j); });
  };
  if (!Storage.exists(path.c_str())) return get();
  static const char* const options[] = {"Read it", "Get it again"};
  popup.showMessage(title.c_str(), "You have this book already.", options, 2, 0, [path, get](const int chosen) {
    if (chosen == 0) return activityManager.goToReader(path);
    get();
  });
  requestUpdate();
}

void BookSiteActivity::chapters(const int from) {
  const auto begin = [this](const std::string& what, const std::string& first, const int count) {
    // The worker has its own copy: the page may be left meanwhile.
    auto look = std::make_shared<web::BookLook>();
    look->at = page.look.at;
    look->title = page.look.title.empty() ? page.heading : page.look.title;
    look->author = page.look.author;
    look->chapters = page.look.chapters;
    look->next = page.look.next;
    make(what, [look, first, count](books::Job& j) { return books::makeBook(*look, first, count, j); });
  };
  const std::string title = page.look.title.empty() ? page.heading : page.look.title;
  if (from < 0) return begin(title, "", INT_MAX);
  const web::Part& part = page.look.chapters[from];
  const std::string first = part.url.str(), label = part.name.str();
  static const char* const options[] = {"Only this chapter", "This and the next 24", "From here to the end"};
  popup.show(label.c_str(), options, 3, 0, [begin, title, label, first](const int chosen) {
    begin(chosen == 0 ? label : title, first, chosen == 0 ? 1 : chosen == 1 ? SOME : INT_MAX);
  });
  requestUpdate();
}

// ---------------------------------------------------------------------------------------------------------- drawing

void BookSiteActivity::fillRow(const int row, fui::ListItem& item) {
  if (row < 0 || row >= static_cast<int>(rows.size())) return;
  subtitle.clear();
  value.clear();
  item.actionValue = static_cast<int16_t>(row);
  const web::BookLook& l = page.look;
  const Row r = rows[row];
  switch (r.kind) {
    case Kind::Find:
      label = "Search";
      break;
    case Kind::File:
      label = books::nameOf(l, l.files[r.at]);
      subtitle = l.files[r.at].name.str();
      if (subtitle.empty() || subtitle == label) subtitle = "EPUB, tap to download";
      if (Storage.exists(books::placeFor(label).c_str())) value = "On the card";
      break;
    case Kind::Whole:
      label = "Get the whole book";
      subtitle = std::to_string(l.chapters.size()) + (l.next.empty() ? " chapters in one book" : " chapters and more, in one book");
      break;
    case Kind::Chapter:
      label = l.chapters[r.at].name.str();
      break;
    case Kind::Book:
      label = l.books[r.at].name.str();
      break;
    case Kind::Words:
      label = "Save this page as a book";
      break;
    case Kind::List:
      label = l.lists[r.at].name.str();
      value = "List";
      break;
    case Kind::More:
      label = l.chapters.empty() ? "More books" : "More chapters";
      break;
    case Kind::Everything:
      label = "All links on this page";
      break;
    case Kind::Link:
      label = l.links[r.at].name.str();
      break;
  }
  item.label = label.c_str();
  if (!subtitle.empty()) item.subtitle = subtitle.c_str();
  if (!value.empty()) item.value = value.c_str();
}

void BookSiteActivity::buildScreen(UiScreen& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  screen.setContentMarginFromScreen(fui::Insets{
      static_cast<int16_t>(safe.y + metrics.topPadding + metrics.headerHeight),
      static_cast<int16_t>(renderer.getScreenWidth() - (safe.x + safe.width)),
      static_cast<int16_t>(renderer.getScreenHeight() - (safe.y + safe.height)), static_cast<int16_t>(safe.x)});
  if (asking || making || rows.empty()) {
    auto style = screen.theme().bodyText;
    style.maxLines = 8;
    std::string words;
    if (making) {
      const int done = job->done, of = job->of;
      words = "Getting " + makingName + ". ";
      if (makingUrl.empty())
        words += of > 0 ? std::to_string(done) + " of " + std::to_string(of) + " chapters" : "Looking at the chapters";
      else if (done > 0)
        words += of > 0 ? std::to_string(static_cast<int>(done * 100LL / of)) + " %" : std::to_string(done / 1024) + " KB";
    } else if (asking) {
      words = more                ? "Getting more"
              : looking.empty() ? "Opening " + wantedHeading
                                : "Searching for \xE2\x80\x9C" + looking + "\xE2\x80\x9D";
    } else {
      words = why + " Tap to try again.";
      screen.frame().hit(screen.body(), ACTION_AGAIN, 0, fui::InputTouch);
    }
    screen.centeredText(words.c_str(), style);
    return;
  }
  screen.spacer(static_cast<int16_t>(metrics.verticalSpacing));
  fui::ListProps props;
  props.count = static_cast<uint16_t>(listCount());
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch;
  props.rowProvider = [](void* ctx, const uint16_t index, fui::ListItem& item) {
    static_cast<BookSiteActivity*>(ctx)->fillRow(index, item);
  };
  props.rowProviderCtx = this;
  syncListViewport(screen, props);
  screen.list(props);
}

void BookSiteActivity::render(RenderLock&& lock) {
  if (popup.isActive() && behind != popup.number()) {
    behind = popup.number();
    drawList();
  }
  if (popup.processRender(renderer, mappedInput)) return;
  UiListActivity::render(std::move(lock));
}

// ------------------------------------------------------------------------------------------------------------ doing

void BookSiteActivity::loop() {
  if (asking && asking->done) take();
  if (making) {
    if (making->done) {
      took();
    } else if (job->done != shownDone && millis() - shownAt >= PROGRESS_MS) {
      shownDone = job->done;
      shownAt = millis();
      requestUpdate();
    }
  }
  UiListActivity::loop();
}

bool BookSiteActivity::handleCustomInput() {
  if (popup.handleInput(mappedInput, [this] { requestUpdate(); })) return true;
  // The screen with the reason why there is nothing has no rows, but it can be tapped.
  if (!asking && !making && rows.empty() && !why.empty() && mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    again();
    return true;
  }
  return false;
}

void BookSiteActivity::again() {
  open(wantedUrl.empty() ? page.url : wantedUrl, wantedHeading.empty() ? name : wantedHeading);
}

void BookSiteActivity::againAction(const fui::ActionEvent&, void* user) {
  auto* self = static_cast<BookSiteActivity*>(user);
  self->app.clearTapFlash();
  if (!self->popup.isActive() && !self->asking && !self->making && self->rows.empty()) self->again();
}

// Stops what is going on, or leads to the page before, or out of the website.
void BookSiteActivity::onBackButton() {
  if (making) {
    RenderLock lock;
    job->stop = true;
    making->stop = true;
    making.reset();
    job.reset();
    return requestUpdate();
  }
  if (asking) {
    asking->stop = true;
    RenderLock lock;
    asking.reset();
    answer.reset();
    looking.clear();
    if (!rows.empty()) return requestUpdate();
  } else if (page.all || !before.empty()) {
    {
      RenderLock lock;
      if (page.all) {
        page.all = false;
        page.selected = 0;
      } else {
        page = std::move(before.back());
        before.pop_back();
      }
      why.clear();
      arrange();
    }
    moveSelectionTo(std::min(page.selected, std::max(0, listCount() - 1)));
    return requestUpdate();
  }
  finish();
}

void BookSiteActivity::find() {
  auto keyboard = makeUniqueNoThrow<KeyboardEntryActivity>(renderer, mappedInput, "Search " + name, "", 60, InputType::Text);
  if (!keyboard) return;
  startActivityForResult(std::move(keyboard), [this](const ActivityResult& result) {
    if (!result.isCancelled) {
      looking = std::get<KeyboardResult>(result.data).text;
      if (!looking.empty()) open(searches.front(), "\xE2\x80\x9C" + looking + "\xE2\x80\x9D");
    }
    requestUpdate();
  });
}

void BookSiteActivity::activateIndex(const int index) {
  if (popup.isActive() || asking || making || index < 0 || index >= listCount()) return;
  app.clearTapFlash();
  const Row row = rows[index];
  const web::BookLook& l = page.look;
  const auto go = [this](const web::Way& way) { open(way.url.str(), way.name.str()); };
  switch (row.kind) {
    case Kind::Find:
      return find();
    case Kind::File:
      return file(web::Way(l.files[row.at]));
    case Kind::Whole:
      makingUrl.clear();
      return chapters(-1);
    case Kind::Chapter:
      makingUrl.clear();
      return chapters(row.at);
    case Kind::Book:
      return go(l.books[row.at]);
    case Kind::Words: {
      makingUrl.clear();
      auto look = std::make_shared<web::BookLook>();
      look->at = l.at;
      look->title = l.title.empty() ? page.heading : l.title;
      look->author = l.author;
      return make(look->title, [look](books::Job& j) { return books::makeFromPage(*look, j); });
    }
    case Kind::List:
      return go(l.lists[row.at]);
    case Kind::More:
      return open(std::string(l.next), page.heading, true);
    case Kind::Everything: {
      {
        RenderLock lock;
        page.all = true;
        arrange();
      }
      moveSelectionTo(0);
      return requestUpdate();
    }
    case Kind::Link:
      return go(l.links[row.at]);
  }
}
