#include "Library.h"

#include <ArduinoJson.h>
#include <HalStorage.h>
#include <Logging.h>

#include <algorithm>

#include "MangaCatalogs.h"

namespace manga::library {
namespace {

constexpr char PLACE[] = "/.crosspoint/library.txt";
constexpr char SEARCH[] = "/search?mediaType=ebook&format=ebook-epub-adobe&query=";

std::string originOf(const std::string& url) {
  const size_t from = url.find("://");
  return from == std::string::npos ? "" : url.substr(0, std::min(url.size(), url.find_first_of("/?#", from + 3)));
}

// Words without the marks of a web page. Bold and italic stand inside a sentence; other marks part the words.
std::string clean(const std::string_view html) {
  std::string text;
  for (size_t at = 0; at < html.size(); ++at) {
    const size_t end = html[at] == '<' ? html.find('>', at) : std::string_view::npos;
    if (end == std::string_view::npos) {
      text += html[at];
      continue;
    }
    std::string_view mark = html.substr(at + 1, end - at - 1);
    if (!mark.empty() && mark.front() == '/') mark.remove_prefix(1);
    if (mark != "i" && mark != "b" && mark != "em" && mark != "strong") text += ' ';
    at = end;
  }
  text = web::plainText(text);
  std::string out;
  for (const char c : text)
    if (c != ' ' || (!out.empty() && out.back() != ' ')) out += c;
  while (!out.empty() && out.back() == ' ') out.pop_back();
  return out;
}
// Everything that is not said here is left out while reading: the page holds much more about each book.
bool readBooks(const std::string_view page, const std::string& origin, web::Look& out, web::Big<Book>& books) {
  size_t at = page.find("window.OverDrive.titleCollection");
  if (at == std::string_view::npos) return false;
  at = page.find('[', at);
  if (at == std::string_view::npos) return false;
  JsonDocument filter(BigJson::instance());
  JsonObject one = filter.add<JsonObject>();
  for (const char* name : {"id", "title", "subtitle", "firstCreatorName", "description", "isAvailable", "estimatedWaitDays", "ownedCopies"}) one[name] = true;
  one["type"]["id"] = true;
  one["covers"]["cover150Wide"]["href"] = true;
  one["formats"][0]["id"] = true;
  JsonDocument doc(BigJson::instance());
  const auto problem = deserializeJson(doc, page.data() + at, page.size() - at, DeserializationOption::Filter(filter), DeserializationOption::NestingLimit(24));
  if (problem) {
    LOG_ERR("LIBRARY", "The list cannot be read: %s", problem.c_str());
    return false;
  }
  for (JsonObject b : doc.as<JsonArray>()) {
    bool epub = false;
    for (JsonObject f : b["formats"].as<JsonArray>()) epub |= std::string_view(f["id"] | "").find("ebook-epub") == 0;
    const std::string_view id = b["id"] | "", title = b["title"] | "";
    if (!epub || id.empty() || title.empty()) continue;  // audiobooks, magazines, and what the reader cannot show
    web::Tile tile;
    tile.url = origin + "/media/" + std::string(id);
    tile.name = clean(title);
    for (const char c : std::string_view(b["covers"]["cover150Wide"]["href"] | "")) {
      if (c == '{') tile.cover += "%7B";
      else if (c == '}') tile.cover += "%7D";
      else tile.cover += c;
    }
    Book book;
    book.title = tile.name;
    book.subtitle = clean(b["subtitle"] | "");
    book.author = clean(b["firstCreatorName"] | "");
    book.about = clean(b["description"] | "");
    book.free = b["isAvailable"] | false;
    book.days = b["estimatedWaitDays"] | 0;
    book.copies = b["ownedCopies"] | 0;
    out.manga.push_back(std::move(tile));
    books.push_back(std::move(book));
  }
  return true;
}

// The lists of the menu, up to where those with audiobooks begin.
void readLists(const std::string_view page, const std::string& origin, web::Look& out) {
  constexpr std::string_view LINK = "href=\"/collection";
  for (size_t at = page.find(LINK); at != std::string_view::npos && out.lists.size() < 12; at = page.find(LINK, at + 1)) {
    const size_t from = at + 6, quote = page.find('"', from), open = page.find('>', from), close = page.find("</a>", from);
    if (quote == std::string_view::npos || open == std::string_view::npos || close == std::string_view::npos || close < open) return;
    const std::string_view way = page.substr(from, quote - from);
    if (way.rfind("/collections/", 0) == 0) return;
    web::Way list;
    list.url = origin + std::string(way);
    list.name = clean(page.substr(open + 1, close - open - 1));
    if (!list.name.empty() && std::none_of(out.lists.begin(), out.lists.end(), [&](const web::Way& l) { return l.url == list.url; }))
      out.lists.push_back(std::move(list));
  }
}

bool load(const std::string& url, web::Look& out, web::Big<Book>& books, bool& understood, std::string& why) {
  Text html;
  std::string at;
  int status = 0;
  out = {};
  books.clear();
  if (!fetchHtml(url, "", html, at, why, status)) return false;
  const std::string origin = originOf(at);
  out.at = at;
  readLists(html.view(), origin, out);
  understood = readBooks(html.view(), origin, out, books);
  out.searches.push_back(origin + SEARCH);
  LOG_INF("LIBRARY", "%u bytes: %u books, %u lists", static_cast<unsigned>(html.size()), static_cast<unsigned>(books.size()),
          static_cast<unsigned>(out.lists.size()));
  return true;
}

}  // namespace

std::string home() {
  std::string text;
  if (Storage.exists(PLACE)) Storage.readFileToString("LIBRARY", PLACE, 400, text);
  text.resize(std::min(text.size(), text.find_first_of("\r\n \t")));
  return originOf(text);
}

bool setHome(const std::string& typed) {
  std::string url = typed;
  url.erase(std::remove_if(url.begin(), url.end(), [](const char c) { return static_cast<unsigned char>(c) <= ' '; }), url.end());
  if (url.find("://") == std::string::npos) url = "https://" + url;
  url = originOf(url);
  if (url.find('.') == std::string::npos) return false;
  HalFile file;
  return Storage.openFileForWrite("LIBRARY", PLACE, file) && file.write(reinterpret_cast<const uint8_t*>(url.data()), url.size()) == url.size();
}

bool open(const std::string& url, web::Look& out, web::Big<Book>& books, std::string& why) {
  bool understood = false;
  if (!load(url, out, books, understood, why)) return false;
  // The front page has only the lists: the first one is what there is to see.
  if (books.empty() && !out.lists.empty() && url == originOf(url)) {
    const std::string first = out.lists.front().url.str();
    if (!load(first, out, books, understood, why)) return false;
  }
  if (!books.empty()) return true;
  why = understood ? "There are no books in this list that the reader can show." : "The library's page looks different from what the reader knows.";
  return false;
}

bool search(const std::string& words, web::Look& out, web::Big<Book>& books, std::string& why) {
  bool understood = false;
  if (!load(home() + SEARCH + web::escaped(words), out, books, understood, why)) return false;
  if (!books.empty()) return true;
  why = "Nothing was found for \xE2\x80\x9C" + words + "\xE2\x80\x9D.";
  return false;
}

}  // namespace manga::library
