#include "MangaStore.h"

#include <ArduinoJson.h>
#include <HalStorage.h>
#include <Logging.h>
#include <Natural.h>
#include <PageFiles.h>

#include <algorithm>
#include <cstring>

#include "MangaCatalogs.h"
#include "util/StringUtils.h"

namespace manga {
namespace {

constexpr char LIBRARY[] = "/Manga/.data/library.json";

std::string withoutEnding(const std::string& name) {
  const size_t dot = name.rfind('.');
  return isArchiveName(name) && dot != std::string::npos ? name.substr(0, dot) : name;
}

// Written next to the old file first, so that one of them is always whole.
bool writeSafely(const std::string& path, const JsonDocument& doc) {
  String text;
  serializeJson(doc, text);
  const std::string fresh = path + ".new";
  if (Storage.writeFile(fresh.c_str(), text) && Storage.replaceFile(fresh.c_str(), path.c_str())) return true;
  LOG_ERR("MANGA", "Cannot write %s", path.c_str());
  return false;
}

bool readJson(const std::string& path, JsonDocument& doc) {
  if (!Storage.exists(path.c_str())) return false;
  std::string text;
  if (!Storage.readFileToString("MANGA", path, 2 * 1024 * 1024, text)) return false;
  return !deserializeJson(doc, text);
}

struct Entry {
  std::string name;
  bool folder;
};

std::vector<Entry> entries(const std::string& path, bool* pictures = nullptr) {
  std::vector<Entry> out;
  HalFile folder = Storage.open(path.c_str());
  if (!folder || !folder.isDirectory()) return out;
  char name[256];
  for (HalFile file = folder.openNextFile(); file; file = folder.openNextFile()) {
    file.getName(name, sizeof(name));
    if (name[0] == '.') continue;
    if (file.isDirectory())
      out.push_back({name, true});
    else if (isArchiveName(name))
      out.push_back({name, false});
    else if (pictures && isPictureName(name))
      *pictures = true;
  }
  std::sort(out.begin(), out.end(), [](const Entry& a, const Entry& b) { return naturalLess(a.name, b.name); });
  return out;
}

// Every folder that holds pictures and every archive is a chapter; folders of volumes are looked into.
void collect(const std::string& path, const std::string& under, const int depth, std::vector<Chapter>& out) {
  bool pictures = false;
  const auto inside = entries(path, &pictures);
  if (pictures && !under.empty()) {
    out.push_back({under, under, path, ""});
    return;
  }
  // Loose pictures next to chapters are a cover; without chapters they are the manga.
  if (pictures && inside.empty()) {
    const size_t slash = path.rfind('/');
    out.push_back({".", path.substr(slash + 1), path, ""});
    return;
  }
  for (const auto& entry : inside) {
    const std::string key = under.empty() ? entry.name : under + "/" + entry.name;
    if (!entry.folder)
      out.push_back({key, withoutEnding(key), path + "/" + entry.name, ""});
    else if (depth > 0)
      collect(path + "/" + entry.name, key, depth - 1, out);
  }
}

}  // namespace

std::string hashOf(const std::string& text) {
  uint64_t hash = 14695981039346656037ull;
  for (const char c : text) hash = (hash ^ static_cast<uint8_t>(c)) * 1099511628211ull;
  char out[17];
  snprintf(out, sizeof(out), "%08lx%08lx", static_cast<unsigned long>(hash >> 32), static_cast<unsigned long>(hash & 0xFFFFFFFF));
  return out;
}

std::string fileName(const std::string& name) {
  std::string out = StringUtils::sanitizeFilename(name, 80);
  while (!out.empty() && (out.back() == ' ' || out.back() == '.')) out.pop_back();
  return out.empty() ? "Manga" : out;
}

std::string Series::mark() const { return hashOf(key()); }

MangaStore& MangaStore::instance() {
  static MangaStore store;
  return store;
}

void MangaStore::load() {
  if (loaded) return;
  loaded = true;
  Storage.ensureDirectoryExists(ROOT);
  Storage.ensureDirectoryExists(DATA);
  JsonDocument doc(BigJson::instance());
  if (!readJson(LIBRARY, doc)) return;
  const JsonObjectConst p = doc["settings"];
  prefs.view.direction = static_cast<Direction>(std::clamp<int>(p["direction"] | 1, 1, 3));
  prefs.view.turn = static_cast<Turn>(std::clamp<int>(p["turn"] | 1, 1, 2));
  prefs.view.zoom = static_cast<Zoom>(std::clamp<int>(p["zoom"] | 1, 1, 5));
  prefs.sorting = static_cast<Prefs::Sorting>(std::clamp<int>(p["sorting"] | 0, 0, 2));
  prefs.lastFirst = p["lastFirst"] | false;
  prefs.numbers = p["numbers"] | true;
  prefs.turning = static_cast<Prefs::Turning>(std::clamp<int>(p["turning"] | 0, 0, 2));
  prefs.trim = p["trim"] | true;
  prefs.lookForNew = p["lookForNew"] | true;
  prefs.cardOnly = p["cardOnly"] | false;
  prefs.language = p["language"] | "en";
  for (const JsonObjectConst from : doc["manga"].as<JsonArrayConst>()) {
    Series s;
    s.path = from["path"] | "";
    s.name = from["name"] | "";
    s.catalog = from["catalog"] | "";
    s.id = from["id"] | "";
    s.chapter = from["chapter"] | "";
    s.chapterName = from["chapterName"] | "";
    s.added = from["added"] | 0u;
    s.opened = from["opened"] | 0u;
    s.page = from["page"] | 0;
    s.pages = from["pages"] | 0;
    s.chapters = from["chapters"] | 0;
    s.unread = from["unread"] | 0;
    s.inLibrary = from["library"] | true;
    s.linked = from["linked"] | false;
    if (s.name.empty() || s.path.empty() || (!s.catalog.empty() && s.catalog != WEB)) continue;  // other catalogs are gone
    counter = std::max({counter, s.added, s.opened});
    list.push_back(std::move(s));
  }
}

bool MangaStore::save() {
  JsonDocument doc(BigJson::instance());
  const JsonObject p = doc["settings"].to<JsonObject>();
  p["direction"] = static_cast<int>(prefs.view.direction);
  p["turn"] = static_cast<int>(prefs.view.turn);
  p["zoom"] = static_cast<int>(prefs.view.zoom);
  p["sorting"] = static_cast<int>(prefs.sorting);
  p["lastFirst"] = prefs.lastFirst;
  p["numbers"] = prefs.numbers;
  p["turning"] = static_cast<int>(prefs.turning);
  p["trim"] = prefs.trim;
  p["lookForNew"] = prefs.lookForNew;
  p["cardOnly"] = prefs.cardOnly;
  p["language"] = prefs.language;
  const JsonArray all = doc["manga"].to<JsonArray>();
  for (const auto& s : list) {
    const JsonObject to = all.add<JsonObject>();
    to["path"] = s.path;
    to["name"] = s.name;
    if (!s.catalog.empty()) {
      to["catalog"] = s.catalog;
      to["id"] = s.id;
    }
    if (!s.chapter.empty()) {
      to["chapter"] = s.chapter;
      to["chapterName"] = s.chapterName;
      to["page"] = s.page;
      to["pages"] = s.pages;
    }
    to["added"] = s.added;
    to["opened"] = s.opened;
    to["chapters"] = s.chapters;
    to["unread"] = s.unread;
    to["library"] = s.inLibrary;
    if (s.linked) to["linked"] = true;
  }
  return writeSafely(LIBRARY, doc);
}

bool MangaStore::scan() {
  load();
  bool changed = false;
  // Gone from the card. One from a catalog stays: its folder is only there while something is downloaded.
  const size_t before = list.size();
  list.erase(std::remove_if(list.begin(), list.end(),
                            [](const Series& s) { return s.catalog.empty() && !Storage.exists(s.path.c_str()); }),
             list.end());
  changed = list.size() != before;
  for (const auto& entry : entries(ROOT)) {
    const std::string path = std::string(ROOT) + "/" + entry.name;
    if (std::any_of(list.begin(), list.end(), [&](const Series& s) { return s.path == path; })) continue;
    Series s;
    s.path = path;
    s.name = withoutEnding(entry.name);
    const auto found = chapters(s);
    if (found.empty()) continue;  // nothing to read in it
    s.chapters = static_cast<uint16_t>(found.size());
    s.unread = static_cast<uint16_t>(unread(found, progress(s)));
    s.added = ++counter;
    list.push_back(std::move(s));
    changed = true;
  }
  for (const auto& manga : linkedManga()) changed = link(manga.url, manga.name) || changed;
  return changed;
}

// Once for every address: what the user takes out of the library afterwards stays out.
bool MangaStore::link(const std::string& url, const std::string& name) {
  const std::string key = std::string(WEB) + ":" + url, path = std::string(ROOT) + "/" + fileName(name);
  // Chapters of it that came from the PC: the same manga, which now knows its website.
  const auto card = std::find_if(list.begin(), list.end(), [&](const Series& s) { return s.catalog.empty() && s.path == path; });
  Series* known = find(key);
  if (card == list.end()) {
    if (known && known->linked) return false;
    if (!known) {
      Series s;
      s.path = path;
      s.name = name;
      s.catalog = WEB;
      s.id = url;
      list.push_back(std::move(s));
      known = &list.back();
    }
    known->linked = known->inLibrary = true;
    known->added = ++counter;
    return true;
  }
  const Series old = *card;
  if (known) {
    // Both were read: one manga from now on, at the place that was read last.
    Progress marks = progress(*known);
    for (const auto& [chapter, seen] : progress(old).chapters) marks.chapters.insert({chapter, seen});
    saveProgress(*known, marks);
    if (old.opened > known->opened) {
      known->chapter = old.chapter;
      known->chapterName = old.chapterName;
      known->page = old.page;
      known->pages = old.pages;
      known->opened = old.opened;
    }
    known->linked = known->inLibrary = true;
    list.erase(card);  // moves the others: known is not good any more
  } else {
    card->catalog = WEB;
    card->id = url;
    card->linked = true;
    if (Storage.exists(progressPath(old).c_str())) Storage.replaceFile(progressPath(old).c_str(), progressPath(*card).c_str());
  }
  const Series now = *find(key);
  const std::string before = coverPath(old), after = coverPath(now);
  if (Storage.exists(before.c_str()) && !Storage.exists(after.c_str())) Storage.replaceFile(before.c_str(), after.c_str());
  for (const std::string& left : {before, progressPath(old)})
    if (Storage.exists(left.c_str())) Storage.remove(left.c_str());
  keepMarks(key, chapters(now));
  return true;
}

void MangaStore::keepMarks(const std::string& key, const std::vector<Chapter>& online) {
  Series* s = find(key);
  if (!s) return;
  Progress marks = progress(*s);
  const auto fromCard = [](const Text& k) { return !k.empty() && k.view()[0] != '/'; };  // the website's begin with /
  std::vector<std::pair<std::string, Seen>> old;
  for (const auto& [k, seen] : marks.chapters)
    if (fromCard(k)) old.push_back({k.str(), seen});
  bool moved = false;
  for (const auto& c : online) {
    const std::string name = fileName(c.name);
    for (const auto& [k, seen] : old) {
      if (withoutEnding(k) != name || marks.chapters.count(c.key)) continue;
      marks.chapters[c.key] = seen;
      marks.chapters.erase(Text(k));
      moved = true;
      break;
    }
    if (fromCard(s->chapter) && withoutEnding(s->chapter) == name) {
      s->chapter = c.key;
      s->chapterName = c.name;
      save();
    }
  }
  if (moved) saveProgress(*s, marks);
}

Series* MangaStore::find(const std::string& key) {
  load();
  for (auto& s : list)
    if (s.key() == key) return &s;
  return nullptr;
}

Series* MangaStore::findByMark(const std::string& mark) {
  load();
  for (auto& s : list)
    if (s.mark() == mark || (s.linked && hashOf(s.path) == mark)) return &s;  // the second: before it had its website
  return nullptr;
}

Series& MangaStore::put(const Series& series) {
  if (Series* known = find(series.key())) return *known;
  list.push_back(series);
  list.back().added = ++counter;
  return list.back();
}

void MangaStore::toLibrary(const std::string& key, const bool in) {
  if (Series* s = find(key)) {
    s->inLibrary = in;
    if (in) s->added = ++counter;
  }
}

void MangaStore::forgetReading(const std::string& key) {
  if (Series* s = find(key)) {
    s->opened = 0;
    s->chapter.clear();
    s->chapterName.clear();
    s->page = s->pages = 0;
  }
}

void MangaStore::stoppedAt(const std::string& key, const Chapter& chapter, const Seen& seen, const int unreadLeft) {
  Series* s = find(key);
  if (!s) return;
  s->opened = ++counter;
  s->chapter = chapter.key;
  s->chapterName = chapter.name;
  s->page = seen.page;
  s->pages = seen.pages;
  s->unread = static_cast<uint16_t>(unreadLeft);
}

std::vector<const Series*> MangaStore::library() const {
  std::vector<const Series*> out;
  for (const auto& s : list)
    if (s.inLibrary && !(prefs.cardOnly && !s.catalog.empty() && !Storage.exists(s.path.c_str()))) out.push_back(&s);
  std::stable_sort(out.begin(), out.end(), [this](const Series* a, const Series* b) {
    if (prefs.sorting == Prefs::LastAdded) return a->added > b->added;
    if (prefs.sorting == Prefs::LastRead && (a->opened || b->opened)) return a->opened > b->opened;
    return naturalLess(a->name, b->name);
  });
  return out;
}

std::vector<const Series*> MangaStore::history() const {
  std::vector<const Series*> out;
  for (const auto& s : list)
    if (s.opened) out.push_back(&s);
  std::sort(out.begin(), out.end(), [](const Series* a, const Series* b) { return a->opened > b->opened; });
  return out;
}

std::string MangaStore::progressPath(const Series& series) { return std::string(DATA) + "/" + series.mark() + ".json"; }
std::string MangaStore::coverPath(const Series& series) { return std::string(DATA) + "/" + series.mark() + ".cover"; }
std::string MangaStore::chapterFolder(const Series& series, const Chapter& chapter) {
  return series.path + "/" + fileName(chapter.name);
}

std::vector<Chapter> MangaStore::chapters(const Series& series) const {
  std::vector<Chapter> out;
  if (series.catalog.empty()) {
    if (isArchiveName(series.path))
      out.push_back({".", series.name, series.path, ""});
    else
      collect(series.path, "", 2, out);
    return out;
  }
  std::vector<Entry> there = entries(series.path);  // downloaded here, or sent by the PC as an archive
  std::vector<bool> named(there.size());
  std::string text;
  const std::string path = std::string(DATA) + "/" + series.mark() + ".list";
  if (Storage.exists(path.c_str())) Storage.readFileToString("MANGA", path, 2 * 1024 * 1024, text);
  // One chapter a line: key, name, data, with tabs between them.
  for (size_t at = 0; at < text.size();) {
    const size_t end = std::min(text.find('\n', at), text.size());
    const size_t one = text.find('\t', at), two = one == std::string::npos ? one : text.find('\t', one + 1);
    if (two != std::string::npos && two < end) {
      Chapter c{text.substr(at, one - at), text.substr(one + 1, two - one - 1), "", text.substr(two + 1, end - two - 1)};
      const std::string folder = fileName(c.name);
      for (size_t i = 0; i < there.size(); ++i) {
        const Entry& entry = there[i];
        if (entry.name != folder && (entry.folder || withoutEnding(entry.name) != folder)) continue;
        c.path = series.path + "/" + entry.name;
        named[i] = true;
      }
      if (!prefs.cardOnly || !c.path.empty()) out.push_back(std::move(c));
    }
    at = end + 1;
  }
  // On the card, but not on the website's list, or there is no list yet: it can be read all the same.
  for (size_t i = 0; i < there.size(); ++i)
    if (!named[i]) out.push_back({there[i].name, withoutEnding(there[i].name), series.path + "/" + there[i].name, ""});
  return out;
}

bool MangaStore::saveOnlineChapters(const Series& series, const std::vector<Chapter>& chapters) const {
  String text;
  for (const auto& c : chapters) {
    text += c.key.c_str();
    text += '\t';
    text += c.name.c_str();
    text += '\t';
    text += c.data.c_str();
    text += '\n';
  }
  const std::string path = std::string(DATA) + "/" + series.mark() + ".list";
  return Storage.writeFile(path.c_str(), text);
}

Progress MangaStore::progress(const Series& series) const {
  Progress out;
  JsonDocument doc(BigJson::instance());
  if (!readJson(progressPath(series), doc)) return out;
  out.view.direction = static_cast<Direction>(std::clamp<int>(doc["direction"] | 0, 0, 3));
  out.view.turn = static_cast<Turn>(std::clamp<int>(doc["turn"] | 0, 0, 2));
  out.view.zoom = static_cast<Zoom>(std::clamp<int>(doc["zoom"] | 0, 0, 5));
  for (const JsonPairConst pair : doc["chapters"].as<JsonObjectConst>()) {
    const JsonArrayConst a = pair.value();
    out.chapters[pair.key().c_str()] = Seen{a[0] | uint16_t{0}, a[1] | uint16_t{0}, a[2] | uint16_t{0}, (a[3] | 0) != 0};
  }
  return out;
}

bool MangaStore::saveProgress(const Series& series, const Progress& progress) const {
  JsonDocument doc(BigJson::instance());
  doc["manga"] = series.key();
  if (progress.view.direction != Direction::Default) doc["direction"] = static_cast<int>(progress.view.direction);
  if (progress.view.turn != Turn::Default) doc["turn"] = static_cast<int>(progress.view.turn);
  if (progress.view.zoom != Zoom::Default) doc["zoom"] = static_cast<int>(progress.view.zoom);
  const JsonObject chapters = doc["chapters"].to<JsonObject>();
  for (const auto& [key, seen] : progress.chapters) {
    const JsonArray a = chapters[key].to<JsonArray>();
    a.add(seen.page);
    a.add(seen.pages);
    a.add(seen.at);
    a.add(seen.read ? 1 : 0);
  }
  return writeSafely(progressPath(series), doc);
}

int MangaStore::unread(const std::vector<Chapter>& chapters, const Progress& progress) {
  return static_cast<int>(std::count_if(chapters.begin(), chapters.end(), [&](const Chapter& c) {
    const auto it = progress.chapters.find(c.key);
    return it == progress.chapters.end() || !it->second.read;
  }));
}

View MangaStore::viewFor(const Progress& progress, const Series& series) const {
  View view = prefs.view;
  const View usual = series.catalog.empty() ? View{Direction::Default, Turn::Default, Zoom::Default}
                                            : usualView(series.catalog, series.id);
  for (const View& own : {usual, progress.view}) {
    if (own.direction != Direction::Default) view.direction = own.direction;
    if (own.turn != Turn::Default) view.turn = own.turn;
    if (own.zoom != Zoom::Default) view.zoom = own.zoom;
    if (view.zoom == Zoom::Bigger && view.direction != Direction::Down) view.turn = Turn::Sideways;
  }
  return view;
}

}  // namespace manga
