#include "BookSites.h"

#include <Arduino.h>
#include <CredentialIntegrity.h>
#include <HalStorage.h>
#include <Logging.h>
#include <ZipFile.h>

#include <algorithm>
#include <cctype>
#include <climits>
#include <cstdio>
#include <cstring>
#include <string_view>

#include "MangaCatalogs.h"
#include "MangaStore.h"
#include "MangaWorker.h"
#include "network/HttpDownloader.h"

namespace manga::books {
namespace {

constexpr char FOLDER[] = "/Books";
constexpr char TEMPORARY[] = "/.crosspoint/tmp";
constexpr char UNFINISHED[] = "/.crosspoint/tmp/site-book.epub";
constexpr int MOST_CHAPTERS = 3000;
constexpr int MOST_LIST_PAGES = 100;
constexpr uint32_t PAUSE_MS = 300;  // between two chapters: a visitor, not a flood
constexpr size_t FEWEST_LETTERS = 200;

std::string escapedXml(const std::string& s) {
  std::string out;
  for (const char c : s) {
    if (c == '&') out += "&amp;";
    else if (c == '<') out += "&lt;";
    else if (c == '>') out += "&gt;";
    else if (c == '"') out += "&quot;";
    else if (static_cast<uint8_t>(c) >= ' ') out += c;
  }
  return out;
}

// Writes an EPUB piece by piece, so that a long novel needs no memory. Nothing is packed.
class Epub {
 public:
  bool begin() {
    Storage.ensureDirectoryExists(TEMPORARY);
    good = Storage.openFileForWrite("BOOKS", UNFINISHED, file);
    add("mimetype", "application/epub+zip");
    add("META-INF/container.xml",
        "<?xml version=\"1.0\"?><container version=\"1.0\" xmlns=\"urn:oasis:names:tc:opendocument:xmlns:container\"><rootfiles>"
        "<rootfile full-path=\"book.opf\" media-type=\"application/oebps-package+xml\"/></rootfiles></container>");
    return good;
  }

  bool chapter(const std::string& name, const web::Written& text) {
    names.push_back(name);
    const std::string title = escapedXml(name);
    Text page;
    page.reserve(text.xhtml.size() + title.size() * 2 + 256);
    page += "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<html xmlns=\"http://www.w3.org/1999/xhtml\"><head><title>";
    page.append(title.data(), title.size());
    page += "</title></head><body>\n";
    if (!text.headed) {
      page += "<h2>";
      page.append(title.data(), title.size());
      page += "</h2>\n";
    }
    page.append(text.xhtml.data(), text.xhtml.size());
    page += "</body></html>";
    return add("c" + std::to_string(names.size() - 1) + ".xhtml", page.view());
  }

  bool finish(const std::string& title, const std::string& author, const std::string& mark) {
    Text opf, items, spine, points;
    const auto put = [](Text& to, const std::string& s) { to.append(s.data(), s.size()); };
    for (size_t i = 0; i < names.size(); ++i) {
      const std::string n = std::to_string(i);
      put(items, "<item id=\"c" + n + "\" href=\"c" + n + ".xhtml\" media-type=\"application/xhtml+xml\"/>");
      put(spine, "<itemref idref=\"c" + n + "\"/>");
      put(points, "<navPoint id=\"n" + n + "\" playOrder=\"" + std::to_string(i + 1) + "\"><navLabel><text>" + escapedXml(names[i].str()) +
                      "</text></navLabel><content src=\"c" + n + ".xhtml\"/></navPoint>");
    }
    put(opf, "<?xml version=\"1.0\" encoding=\"utf-8\"?><package xmlns=\"http://www.idpf.org/2007/opf\" version=\"2.0\" unique-identifier=\"id\">"
             "<metadata xmlns:dc=\"http://purl.org/dc/elements/1.1/\"><dc:title>" + escapedXml(title) + "</dc:title><dc:creator>" + escapedXml(author) +
             "</dc:creator><dc:language>en</dc:language><dc:identifier id=\"id\">xteink-" + mark + "</dc:identifier></metadata><manifest>"
             "<item id=\"ncx\" href=\"toc.ncx\" media-type=\"application/x-dtbncx+xml\"/>");
    opf += items;
    opf += "</manifest><spine toc=\"ncx\">";
    opf += spine;
    opf += "</spine></package>";
    add("book.opf", opf.view());
    Text ncx;
    put(ncx, "<?xml version=\"1.0\" encoding=\"utf-8\"?><ncx xmlns=\"http://www.daisy.org/z3986/2005/ncx/\" version=\"2005-1\"><head>"
             "<meta name=\"dtb:uid\" content=\"xteink-" + mark + "\"/></head><docTitle><text>" + escapedXml(title) + "</text></docTitle><navMap>");
    ncx += points;
    ncx += "</navMap></ncx>";
    add("toc.ncx", ncx.view());
    const uint32_t start = at;
    write(central.view());
    uint8_t end[22] = {'P', 'K', 5, 6};
    set(end + 8, count, 2);
    set(end + 10, count, 2);
    set(end + 12, static_cast<uint32_t>(central.size()), 4);
    set(end + 16, start, 4);
    write({reinterpret_cast<const char*>(end), sizeof(end)});
    return file.close() && good;
  }

  void drop() {
    if (file.isOpen()) file.close();
    if (Storage.exists(UNFINISHED)) Storage.remove(UNFINISHED);
  }

 private:
  static void set(uint8_t* to, uint32_t value, int bytes) {
    for (; bytes-- > 0; value >>= 8) *to++ = static_cast<uint8_t>(value);
  }
  void write(const std::string_view data) {
    good = good && file.write(data.data(), data.size()) == data.size();
    at += static_cast<uint32_t>(data.size());
  }
  bool add(const std::string& name, const std::string_view data) {
    const uint32_t from = at, sum = credential_integrity::crc32(data), size = static_cast<uint32_t>(data.size());
    // The place in the list at the end holds the same as the head of the piece, and where that is.
    uint8_t head[46] = {'P', 'K', 1, 2, 20, 0, 20, 0};
    set(head + 14, 0x5C21, 2);  // 2026-01-01
    set(head + 16, sum, 4);
    set(head + 20, size, 4);
    set(head + 24, size, 4);
    set(head + 28, static_cast<uint32_t>(name.size()), 2);
    set(head + 42, from, 4);
    central.append(reinterpret_cast<const char*>(head), sizeof(head));
    central.append(name.data(), name.size());
    uint8_t local[30] = {'P', 'K', 3, 4};
    memcpy(local + 4, head + 6, 26);
    write({reinterpret_cast<const char*>(local), sizeof(local)});
    write(name);
    write(data);
    ++count;
    return good;
  }

  HalFile file;
  bool good = false;
  uint32_t at = 0, count = 0;
  Text central;
  web::Big<Text> names;
};

// The page where a website makes sure that a person is there. That is for the person, not for the reader.
bool asksForPerson(const std::string& at) {
  for (const char* word : {"captcha", "human-verif", "/challenge", "cdn-cgi"})
    if (at.find(word) != std::string::npos) return true;
  return false;
}

// One chapter, asked for again when the network or the website stumbled, but not when it said no.
bool fetchText(const std::string& url, const std::string& referer, web::Written& out, std::string& why, const bool& stop) {
  for (int tries = 0; tries < 3 && !stop; ++tries) {
    if (tries > 0) delay(tries * 3000);
    Text html;
    std::string at;
    int status = 0;
    if (fetchHtml(url, referer, html, at, why, status)) {
      out = web::wordsOf(html.view());
      if (out.letters >= FEWEST_LETTERS) return true;
      why = "its words are not on the page. The website may want you to sign in there.";
      return false;
    }
    if (status != 0 && status < 500) return false;
  }
  return false;
}

std::string numberText(const float number) {
  char text[24];
  snprintf(text, sizeof(text), "%g", static_cast<double>(number));
  return text;
}

bool putInPlace(const std::string& name, Job& job) {
  Storage.ensureDirectoryExists(FOLDER);
  job.path = placeFor(name);
  if (Storage.replaceFile(UNFINISHED, job.path.c_str())) return true;
  job.path.clear();
  job.why = "The book could not be written to the card.";
  return false;
}

bool speaks(const web::BookLook& found, const std::string& wanted) {
  web::Look names;
  for (const auto* list : {&found.books, &found.files})
    for (const auto& b : *list) names.manga.push_back({b.url, b.name, ""});
  return web::speaksOf(names, wanted);
}

}  // namespace

std::string placeFor(const std::string& name) { return std::string(FOLDER) + "/" + fileName(name) + ".epub"; }

std::string nameOf(const web::BookLook& page, const web::Way& file) {
  // One file on a page is what the page is about. Of more, each needs a name of its own: the words of the link, or of the
  // file, when they say something, or the title with a number.
  const std::string title = page.title.empty() ? web::hostOf(file.url.str()) : page.title;
  if (page.files.size() < 2) return title;
  const auto low = [](std::string text) {
    std::transform(text.begin(), text.end(), text.begin(), [](const unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
  };
  const std::string words = low(file.name.str());
  if (words.size() > 8 && !web::saysEpub(words) && words.find("download") == std::string::npos) return file.name.str();
  std::string url = file.url.str();
  url.resize(std::min(url.size(), url.find_first_of("?#")));
  std::string last = url.substr(url.rfind('/') + 1);
  last.resize(std::min(last.size(), low(last).find(".epub")));
  std::replace(last.begin(), last.end(), '_', ' ');
  if (last.find(' ') == std::string::npos || last.find('-') != std::string::npos) std::replace(last.begin(), last.end(), '-', ' ');
  if (std::count_if(last.begin(), last.end(), [](const unsigned char c) { return std::isalpha(c); }) >= 4 && last.find('%') == std::string::npos) return last;
  size_t at = 0;
  while (at < page.files.size() && !(page.files[at].url == file.url)) ++at;
  return at == 0 ? title : title + " " + std::to_string(at + 1);
}

bool open(const std::string& url, web::BookLook& out, std::string& why) {
  Text html;
  std::string at;
  int status = 0;
  if (!fetchHtml(url, "", html, at, why, status)) return false;
  if (asksForPerson(at)) {
    why = web::hostOf(at) + " wants to see that a person asks. Get this book with the browser of your phone or PC and send it from there.";
    return false;
  }
  if (html.size() > 4 && memcmp(html.data(), "PK\3\4", 4) == 0) {
    out = {};
    out.at = at;
    out.files.push_back({at, "The book at this address"});
    return true;
  }
  out = web::lookBooks(html.view(), at);
  LOG_INF("BOOKS", "%u bytes: %u files, %u chapters, %u books, %u links", static_cast<unsigned>(html.size()), static_cast<unsigned>(out.files.size()),
          static_cast<unsigned>(out.chapters.size()), static_cast<unsigned>(out.books.size()), static_cast<unsigned>(out.links.size()));
  if (out.catalogue || out.readable || !out.files.empty() || !out.chapters.empty() || !out.links.empty()) return true;
  why = "There is nothing on this page that the reader can use. It may be built by a script.";
  return false;
}

bool search(const std::vector<std::string>& ways, const std::string& words, web::BookLook& out, std::string& why) {
  for (size_t i = 0; i < ways.size() && i < 6; ++i) {
    std::string problem;
    if (!open(ways[i] + web::escaped(words), out, problem)) {
      if (worker::online()) continue;
      why = problem;
      return false;
    }
    if (!out.catalogue && out.chapters.empty() && speaks(out, words)) return true;
  }
  why = "Nothing was found for \xE2\x80\x9C" + words + "\xE2\x80\x9D.";
  return false;
}

bool getFile(const std::string& url, const std::string& referer, const std::string& path, Job& job) {
  Storage.ensureDirectoryExists(TEMPORARY);
  const auto result = HttpDownloader::downloadToFile(
      url, UNFINISHED,
      [&job](const size_t got, const size_t all) {
        job.of = static_cast<int>(all);
        job.done = static_cast<int>(got);
      },
      &job.stop, "", "", {{"Referer", referer}});
  if (result == HttpDownloader::OK && !job.stop) {
    const std::string file = UNFINISHED;
    size_t size = 0;
    if (ZipFile(file).getInflatedFileSize("META-INF/container.xml", &size)) {
      Storage.ensureDirectoryExists(FOLDER);
      if (Storage.replaceFile(UNFINISHED, path.c_str())) {
        job.path = path;
        return true;
      }
      job.why = "The book could not be written to the card.";
    } else {
      uint8_t first[64] = {};
      HalFile there;
      if (Storage.openFileForRead("BOOKS", UNFINISHED, there)) there.read(first, sizeof(first) - 1);
      there.close();
      const char* begin = reinterpret_cast<const char*>(first);
      while (*begin && (static_cast<uint8_t>(*begin) <= ' ' || static_cast<uint8_t>(*begin) >= 0x80)) ++begin;
      job.webPage = *begin == '<';
      job.why = "What came is not an EPUB book.";
    }
  } else {
    const int status = HttpDownloader::lastStatus();
    job.why = !worker::online()                 ? "There is no Wi-Fi."
              : status == 401 || status == 403 ? web::hostOf(url) + " only gives this book to people who signed in there."
                                               : "The book did not come. Try it again.";
  }
  if (Storage.exists(UNFINISHED)) Storage.remove(UNFINISHED);
  return false;
}

bool makeBook(const web::BookLook& from, const std::string& firstUrl, const int count, Job& job) {
  web::Big<web::Part> parts = from.chapters;
  const auto start = [&] {
    return std::find_if(parts.begin(), parts.end(), [&](const web::Part& p) { return p.url == firstUrl; }) - parts.begin();
  };
  // The rest of the list. A website may begin with the last chapter: they are put in order each time.
  std::string next = from.next;
  for (int page = 0; !next.empty() && page < MOST_LIST_PAGES && !job.stop; ++page) {
    if (count != INT_MAX && parts.size() - start() >= static_cast<size_t>(count) && (page == 0 || !parts.empty())) break;
    web::BookLook more;
    std::string why;
    delay(PAUSE_MS);
    if (!open(next, more, why)) break;
    const size_t before = parts.size();
    for (auto& c : more.chapters)
      if (parts.size() < MOST_CHAPTERS && std::none_of(parts.begin(), parts.end(), [&](const web::Part& p) { return p.url == c.url; })) parts.push_back(std::move(c));
    if (parts.size() == before) break;
    std::stable_sort(parts.begin(), parts.end(), [](const web::Part& a, const web::Part& b) { return a.number < b.number; });
    next = more.next;
  }
  size_t at = start();
  if (at >= parts.size()) at = 0;
  const size_t end = static_cast<size_t>(std::min<long long>(parts.size(), static_cast<long long>(at) + count));
  job.of = static_cast<int>(end - at);
  Epub book;
  if (!book.begin()) {
    job.why = "The book could not be written to the card.";
    book.drop();
    return false;
  }
  size_t i = at;
  for (; i < end && !job.stop; ++i) {
    web::Written text;
    std::string why;
    if (!fetchText(parts[i].url.str(), from.at, text, why, job.stop)) {
      if (!job.stop) job.why = parts[i].name.str() + ": " + why;
      break;
    }
    if (!book.chapter(parts[i].name.str(), text)) {
      job.why = "The card is full, or cannot be written to.";
      book.drop();
      return false;
    }
    job.done = static_cast<int>(i - at + 1);
    delay(PAUSE_MS);
  }
  if (job.stop || i == at) {
    book.drop();
    return false;
  }
  std::string name = from.title.empty() ? web::hostOf(from.at) : from.title;
  const std::string first = numberText(parts[at].number), last = numberText(parts[i - 1].number);
  name += i - at == 1 ? ", " + first : ", " + first + "-" + last;
  if (!book.finish(name, from.author, hashOf(from.at + first))) {
    job.why = "The card is full, or cannot be written to.";
    book.drop();
    return false;
  }
  LOG_INF("BOOKS", "Made a book of %u chapters", static_cast<unsigned>(i - at));
  return putInPlace(name, job);
}

bool makeFromPage(const web::BookLook& page, Job& job) {
  web::Written text;
  job.of = 1;
  if (!fetchText(page.at, "", text, job.why, job.stop)) return false;
  const std::string name = page.title.empty() ? web::hostOf(page.at) : page.title;
  Epub book;
  if (!book.begin() || !book.chapter(name, text) || !book.finish(name, page.author, hashOf(page.at))) {
    job.why = "The card is full, or cannot be written to.";
    book.drop();
    return false;
  }
  if (job.stop) {
    book.drop();
    return false;
  }
  return putInPlace(name, job);
}

}  // namespace manga::books
