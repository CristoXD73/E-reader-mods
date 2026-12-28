#pragma once

#include <PageLayout.h>

#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "Text.h"

namespace manga {

inline constexpr char ROOT[] = "/Manga";
inline constexpr char DATA[] = "/Manga/.data";

// The choices for all manga.
struct Prefs {
  View view;
  enum Sorting : uint8_t { LastRead, LastAdded, ByName } sorting = LastRead;
  bool lastFirst = false;  // the list of chapters begins with the newest
  enum Turning : uint8_t { Clean, Cleanest, Quick } turning = Clean;  // how a new page takes the place of the last
  bool numbers = true;     // page numbers where there is room
  bool trim = true;        // leave out empty borders
  bool lookForNew = true;  // ask the catalogs for new chapters when the library opens
  bool cardOnly = false;   // show only what is on the card
  std::string language = "en";
};

// One manga of the library or the history.
struct Series {
  Text path;     // the folder or archive on the card; for one of a catalog the folder of its downloads
  Text name;
  Text catalog;  // empty: put on the card by hand
  Text id;       // what the catalog calls it
  Text chapter;  // where reading stopped: the chapter's key and name
  Text chapterName;
  uint32_t added = 0;   // counts up with every change: the order, no time
  uint32_t opened = 0;  // 0: never read
  uint16_t page = 0;
  uint16_t pages = 0;
  uint16_t chapters = 0;
  uint16_t unread = 0;
  bool inLibrary = true;
  bool linked = false;  // the user gave its address to the PC app

  std::string key() const { return catalog.empty() ? path.str() : catalog + ":" + id; }
  std::string mark() const;  // its name in the data folder
};

struct Chapter {
  Text key;   // the same as long as the chapter is
  Text name;
  Text path;  // on the card; empty: only in the catalog
  Text data;  // what the catalog needs to find its pages
};

// How far a chapter was read.
struct Seen {
  uint16_t page = 0;
  uint16_t pages = 0;
  uint16_t at = 0;  // where on the page: the step, or 1/1000 of its height when reading downwards
  bool read = false;
};

// What is remembered of one manga.
struct Progress {
  View view{Direction::Default, Turn::Default, Zoom::Default};
  std::map<Text, Seen, std::less<Text>, BigAllocator<std::pair<const Text, Seen>>> chapters;
};

std::string hashOf(const std::string& text);
// A name that can be a file's.
std::string fileName(const std::string& name);

class MangaStore {
 public:
  static MangaStore& instance();

  void load();
  bool save();
  // Takes in what was put into /Manga and forgets what is gone. True when something changed.
  bool scan();

  const std::vector<Series>& all() const { return list; }
  Series* find(const std::string& key);
  Series* findByMark(const std::string& mark);
  Series& put(const Series& series);  // adds it, or gives the one that is known
  void toLibrary(const std::string& key, bool in);
  void forgetReading(const std::string& key);
  // Where reading is now; it moves to the front of the history.
  void stoppedAt(const std::string& key, const Chapter& chapter, const Seen& seen, int unread);

  std::vector<const Series*> library() const;
  std::vector<const Series*> history() const;

  // From the first to the last. Of a manga from a catalog, what it said last time and what is on the card.
  std::vector<Chapter> chapters(const Series& series) const;
  bool saveOnlineChapters(const Series& series, const std::vector<Chapter>& chapters) const;
  // The chapters that were on the card before the website was asked keep their read marks.
  void keepMarks(const std::string& key, const std::vector<Chapter>& online);
  Progress progress(const Series& series) const;
  bool saveProgress(const Series& series, const Progress& progress) const;
  static int unread(const std::vector<Chapter>& chapters, const Progress& progress);
  // The view of one manga: its own choices before the ones for all.
  View viewFor(const Progress& progress, const Series& series) const;

  static std::string progressPath(const Series& series);
  static std::string coverPath(const Series& series);
  static std::string chapterFolder(const Series& series, const Chapter& chapter);

  Prefs prefs;

 private:
  bool link(const std::string& url, const std::string& name);
  bool loaded = false;
  uint32_t counter = 0;
  std::vector<Series> list;
};

#define MANGA manga::MangaStore::instance()

}  // namespace manga
