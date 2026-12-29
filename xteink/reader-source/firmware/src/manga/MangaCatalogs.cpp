#include "MangaCatalogs.h"

#include <HalStorage.h>
#include <Logging.h>

#include <algorithm>
#include <mutex>

#include "MangaWorker.h"
#include "network/HttpDownloader.h"

namespace manga {
namespace {

// One website a line: address, tab, name; for the page of one manga another tab and "manga". The PC app writes its own file. A line of ours with a minus takes one of its
// websites away.
constexpr char OURS[] = "/Manga/.data/sites.txt";
constexpr char FROM_PC[] = "/Manga/.data/sites-pc.txt";
constexpr char BOOKS_OURS[] = "/.crosspoint/booksites.txt";  // the same for websites with books
constexpr char BOOKS_FROM_PC[] = "/.crosspoint/booksites-pc.txt";
const char* ours(const For what) { return what == For::Books ? BOOKS_OURS : OURS; }
const char* fromPc(const For what) { return what == For::Books ? BOOKS_FROM_PC : FROM_PC; }
constexpr size_t MOST_HTML = 3 * 1024 * 1024;

std::string readSmall(const char* path) {
  std::string text;
  if (Storage.exists(path)) Storage.readFileToString("MANGA", path, 64 * 1024, text);
  return text;
}

template <typename F>
void eachLine(const std::string& text, F&& f) {
  for (size_t at = 0; at < text.size();) {
    const size_t end = std::min(text.find('\n', at), text.size());
    std::string line = text.substr(at, end - at);
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (!line.empty()) f(line);
    at = end + 1;
  }
}

bool isAddress(const std::string& url) { return url.rfind("http://", 0) == 0 || url.rfind("https://", 0) == 0; }

bool load(const std::string& url, const std::string& referer, Text& html, std::string& at, std::string& why, int& status) {
  HttpDownloader::FetchOptions options;
  status = 0;
  options.statusOut = &status;
  options.finalUrlOut = &at;
  options.accept = "text/html,*/*;q=0.8";
  options.acceptLanguage = "en,*;q=0.5";
  if (!referer.empty()) options.headers.push_back({"Referer", referer});
  html.clear();
  html.reserve(128 * 1024);
  const bool good = HttpDownloader::fetchUrl(
      url,
      [&html](const uint8_t* data, const size_t length) {
        if (html.size() + length > MOST_HTML) return false;
        if (html.size() + length > html.capacity()) html.reserve(html.capacity() * 2);
        html.append(reinterpret_cast<const char*>(data), length);
        return true;
      },
      options);
  if (good && !html.empty()) return true;
  const std::string host = web::hostOf(url);
  if (status == 401 || status == 403 || status == 429 || status == 503)
    why = host + " does not let apps in. Another website may have the same.";
  else if (status == 404 || status == 410)
    why = "That page is not there any more.";
  else if (status >= 400)
    why = host + " answered with an error (" + std::to_string(status) + ").";
  else
    why = worker::online() ? host + " does not answer." : "There is no Wi-Fi.";
  LOG_ERR("MANGA", "%s: status %d, %u bytes", host.c_str(), status, static_cast<unsigned>(html.size()));
  return false;
}

bool load(const std::string& url, const std::string& referer, Text& html, std::string& at, std::string& why) {
  int status;
  return load(url, referer, html, at, why, status);
}

// What stands behind the website's name in an address: it stays the same when the website moves.
std::string keyOf(const std::string& url) {
  const size_t slash = url.find('/', url.find("://") + 3);
  return slash == std::string::npos ? url : url.substr(slash);
}

std::string pageLine(const std::string& text, int number) {
  std::string out;
  eachLine(text, [&](const std::string& line) {
    if (number-- == 0) out = line;
  });
  return out;
}

std::string listText(const Series& series, const Chapter& chapter) {
  const std::string path = worker::cacheFolder(series, chapter) + PAGE_LIST;
  std::string text;
  if (Storage.exists(path.c_str())) Storage.readFileToString("MANGA", path, 512 * 1024, text);
  return text;
}

constexpr char ONE_MANGA[] = "\tmanga";
bool isOneManga(const std::string& line) {
  const size_t length = sizeof(ONE_MANGA) - 1;
  return line.size() > length && line.compare(line.size() - length, length, ONE_MANGA) == 0 && line.find('\t') < line.size() - length;
}

}  // namespace

bool fetchHtml(const std::string& url, const std::string& referer, Text& html, std::string& at, std::string& why, int& status) {
  return load(url, referer, html, at, why, status);
}

std::vector<Site> linkedManga() {
  std::vector<Site> out;
  eachLine(readSmall(FROM_PC), [&](const std::string& line) {
    const size_t tab = line.find('\t');
    if (!isOneManga(line) || !isAddress(line) || out.size() >= 200) return;
    out.push_back({line.substr(0, tab), line.substr(tab + 1, line.size() - tab - sizeof(ONE_MANGA))});
  });
  return out;
}

std::vector<Site> sites(const For what) {
  std::vector<Site> out;
  std::vector<std::string> gone;
  const std::string own = readSmall(ours(what));
  eachLine(own, [&](const std::string& line) {
    if (line[0] == '-') gone.push_back(line.substr(1));
  });
  const auto take = [&](const std::string& line) {
    const size_t tab = line.find('\t');
    Site s{line.substr(0, tab), tab == std::string::npos ? "" : line.substr(tab + 1)};
    if (!isAddress(s.url) || out.size() >= 60) return;
    if (s.name.empty()) s.name = web::hostOf(s.url);
    if (std::none_of(out.begin(), out.end(), [&](const Site& known) { return known.url == s.url; })) out.push_back(std::move(s));
  };
  eachLine(readSmall(fromPc(what)), [&](const std::string& line) {
    if (!isOneManga(line) && std::find(gone.begin(), gone.end(), line.substr(0, line.find('\t'))) == gone.end()) take(line);
  });
  eachLine(own, take);
  return out;
}

std::string addSite(const std::string& typed, const For what) {
  std::string url = typed;
  url.erase(std::remove_if(url.begin(), url.end(), [](const char c) { return static_cast<unsigned char>(c) <= ' '; }), url.end());
  if (url.find("://") == std::string::npos) url = "https://" + url;
  const std::string host = web::hostOf(url);
  if (!isAddress(url) || host.find('.') == std::string::npos || host.back() == '.') return "";
  std::string text;
  eachLine(readSmall(ours(what)), [&](const std::string& line) {
    if (line != "-" + url && line.substr(0, line.find('\t')) != url) text += line + "\n";
  });
  text += url + "\t" + host + "\n";
  if (what == For::Manga) {
    Storage.ensureDirectoryExists(ROOT);
    Storage.ensureDirectoryExists(DATA);
  }
  return Storage.writeFile(ours(what), String(text.c_str())) ? url : "";
}

void dropSite(const std::string& url, const For what) {
  std::string text;
  eachLine(readSmall(ours(what)), [&](const std::string& line) {
    if (line.substr(0, line.find('\t')) != url && line != "-" + url) text += line + "\n";
  });
  bool pc = false;
  eachLine(readSmall(fromPc(what)), [&](const std::string& line) { pc = pc || line.substr(0, line.find('\t')) == url; });
  if (pc) text += "-" + url + "\n";
  Storage.writeFile(ours(what), String(text.c_str()));
}

View usualView(const std::string&, const std::string&) { return {Direction::Default, Turn::Default, Zoom::Default}; }

bool openPage(const std::string& url, web::Look& out, std::string& why) {
  Text html;
  std::string at;
  if (!load(url, "", html, at, why)) return false;
  out = web::look(html.view(), at);
  LOG_INF("MANGA", "%u bytes: %u chapters, %u manga", static_cast<unsigned>(html.size()), static_cast<unsigned>(out.chapters.size()),
          static_cast<unsigned>(out.manga.size()));
  if (!out.chapters.empty() || !out.manga.empty()) return true;
  why = "There are no manga on this page that the reader can find.";
  return false;
}

bool searchSite(const std::vector<std::string>& ways, const std::string& words, web::Look& out, std::string& why) {
  // Where the search of a website answered before is asked first.
  static std::mutex guard;
  static std::vector<std::pair<std::string, std::string>> known;
  std::vector<std::string> all = ways;
  if (all.empty()) return false;
  const std::string host = web::hostOf(all.front());
  {
    std::lock_guard<std::mutex> lock(guard);
    for (const auto& [name, way] : known)
      if (name == host) all.insert(all.begin(), way);
  }
  if (all.size() > 6) all.resize(6);
  for (const auto& way : all) {
    std::string problem;
    if (!openPage(way + web::escaped(words), out, problem)) {
      if (!worker::online()) {
        why = problem;
        return false;
      }
      continue;
    }
    // The names need not hold the words: many manga have a second name. A search that ignores what it is asked for
    // gives the same for nonsense.
    if (!web::speaksOf(out, words)) {
      web::Look nonsense;
      if (out.manga.empty() || (openPage(way + "qzxvqzx", nonsense, problem) && !nonsense.manga.empty() &&
                                nonsense.manga.front().url == out.manga.front().url))
        continue;
      if (!worker::online()) continue;
    }
    std::lock_guard<std::mutex> lock(guard);
    known.erase(std::remove_if(known.begin(), known.end(), [&](const auto& k) { return k.first == host; }), known.end());
    known.push_back({host, way});
    return true;
  }
  why = "Nothing was found for \xE2\x80\x9C" + words + "\xE2\x80\x9D.";
  return false;
}

bool fetchChapters(const Series& series, const std::string&, std::vector<Chapter>& out) {
  out.clear();
  web::Look found;
  std::string why;
  if (!openPage(series.id, found, why)) return false;
  std::vector<std::string> names;
  for (const auto& c : found.chapters) {
    std::string name = c.name.str();
    std::replace(name.begin(), name.end(), '\t', ' ');
    // The name is also the folder of its download: no two may have the same.
    const std::string plain = name;
    for (int n = 2; std::find(names.begin(), names.end(), fileName(name)) != names.end(); ++n) name = plain + " (" + std::to_string(n) + ")";
    names.push_back(fileName(name));
    Chapter chapter;
    chapter.key = keyOf(c.url.str());
    chapter.name = name;
    chapter.data = c.url;
    out.push_back(std::move(chapter));
  }
  return !out.empty();
}

bool fetchCoverUrl(const Series& series, std::string& url) {
  Text html;
  std::string at, why;
  if (!load(series.id, "", html, at, why)) return false;
  url = web::look(html.view(), at).cover;
  return !url.empty();
}

// Which pages a chapter has is only known after asking. It is kept next to the pages.
bool fetchPageList(const Series& series, const Chapter& chapter, const std::string& folder) {
  Text html;
  std::string at, why, text;
  if (!load(chapter.data, series.id, html, at, why)) return false;
  const web::Pages pages = web::pagesOf(html.view(), at);
  for (const auto& url : pages.pictures) text += "p\t" + url + "\n";
  for (const auto& url : pages.places) text += "w\t" + url + "\n";
  LOG_INF("MANGA", "%s has %u pages", chapter.name.c_str(), static_cast<unsigned>(pages.pictures.size() + pages.places.size()));
  return !text.empty() && Storage.writeFile((folder + PAGE_LIST).c_str(), String(text.c_str()));
}

int pageCount(const Series& series, const Chapter& chapter) {
  const std::string text = listText(series, chapter);
  return static_cast<int>(std::count(text.begin(), text.end(), '\n'));
}

bool fetchPageAddress(const Series& series, const Chapter& chapter, const int page, PageAddress& out) {
  out = {};
  const std::string line = pageLine(listText(series, chapter), page);
  if (line.size() < 3) return false;
  const std::string url = line.substr(2);
  if (line[0] == 'p') {
    out.url = url;
    out.referer = chapter.data;
    return true;
  }
  Text html;
  std::string at, why;
  if (!load(url, chapter.data, html, at, why)) return false;
  out.url = web::mainPicture(html.view(), at);
  out.referer = at;
  return !out.url.empty();
}

}  // namespace manga
