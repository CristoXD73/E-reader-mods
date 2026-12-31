#pragma once

#include <GreyPress.h>

#include <atomic>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "MangaStore.h"

// Everything of the manga that takes long, one thing after the other in a task of its own: asking the catalogs, getting
// the pages of an online chapter, making covers, downloading chapters.
namespace manga::worker {

struct Ticket {
  std::atomic<bool> done{false};
  std::atomic<bool> good{false};
  std::atomic<bool> stop{false};  // nobody waits for it any more
};
using TicketPtr = std::shared_ptr<Ticket>;

// The work runs on the worker's task and must not touch the store or the screen.
TicketPtr ask(std::function<bool(Ticket&)> work);

bool online();

// The page of an online chapter; it is in cacheFolder() when the ticket is good.
TicketPtr getPage(const Series& series, const Chapter& chapter, int page);
TicketPtr getPages(const Series& series, const Chapter& chapter, int from, int count);
std::string cacheFolder(const Series& series, const Chapter& chapter);
// The file of a page that is there already, or an empty string.
std::string pageFile(const std::string& folder, int page);
std::string pageNote(const std::string& folder, int page);
// Keeps only the chapters named (by key) of the pages that were read online.
void tidyCache(const Series& series, const std::vector<std::string>& keep);
void clearCache();

inline constexpr int COVER_WIDTH = 136;
inline constexpr int COVER_HEIGHT = 196;
TicketPtr makeCover(const Series& series);
bool readCover(const Series& series, Picture& out);
// Covers of websites that are looked through; they belong to no manga of the library.
std::string coverPath(const std::string& name);
TicketPtr getCover(const std::string& url, const std::string& referer, const std::string& path);
bool readCoverFile(const std::string& path, Picture& out);

struct Download {
  enum class State : uint8_t { Waiting, Running, Failed };
  Series series;
  Chapter chapter;
  int got = 0;
  int pages = 0;
  State state = State::Waiting;
};
void download(const Series& series, const std::vector<Chapter>& chapters);
std::vector<Download> downloads();
bool queued(const Series& series, const Chapter& chapter);
// Where a chapter stands: they come one by one, in the order they were asked for.
struct Place {
  enum class Is : uint8_t { None, Waiting, Now, Failed } is = Is::None;
  int got = 0, pages = 0;
};
Place placeOf(const Series& series, const Chapter& chapter);
int leftOf(const Series& series);
void cancel(const std::string& series, const std::string& chapter);
void cancelAll();
void retry();     // the ones that failed, and goes on when there is a network again
bool working();   // pages are on their way: stay awake
uint32_t news();  // goes up whenever a download moved on

// Downloads go on without the manga screen: these are for the main loop and for the reader that looks asleep.
bool waiting();       // there is something left that has not failed
int left();           // so many chapters, the failed ones too
void goOn();          // starts the worker when it is not busy; the failed ones get another chance every ten minutes
void hold(bool on);   // no new page is begun, and the connections are closed
bool still();         // no page is on its way right now

}  // namespace manga::worker
