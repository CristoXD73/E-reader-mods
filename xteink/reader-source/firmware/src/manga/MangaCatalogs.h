#pragma once

#include <string>
#include <vector>

#include "MangaStore.h"
#include "WebPages.h"

// Manga that are read page by page from websites the user added, as NoBoru does it. The websites come from the PC app
// or are typed in here. Nothing is known about any website; one that lets no apps in is left alone.
namespace manga {

inline constexpr char WEB[] = "web";  // Series::catalog of a manga from a website; its id is the address

struct Site {
  std::string url;
  std::string name;
};
enum class For : uint8_t { Manga, Books };
std::vector<Site> sites(For what = For::Manga);
// The pages of single manga the user gave to the PC app: they belong into the library.
std::vector<Site> linkedManga();
// Gives the address as it was kept, or nothing when it is not one.
std::string addSite(const std::string& typed, For what = For::Manga);
void dropSite(const std::string& url, For what = For::Manga);

View usualView(const std::string& catalog, const std::string& id);

// These ask the network and take their time: only from the worker. why: words for the user when it did not work.
// A web page as it is written; at: where it was in the end. status: what the website answered, 0 for nothing.
bool fetchHtml(const std::string& url, const std::string& referer, Text& html, std::string& at, std::string& why, int& status);
bool openPage(const std::string& url, web::Look& out, std::string& why);
bool searchSite(const std::vector<std::string>& ways, const std::string& words, web::Look& out, std::string& why);
bool fetchChapters(const Series& series, const std::string& language, std::vector<Chapter>& out);
bool fetchCoverUrl(const Series& series, std::string& url);
bool fetchPageList(const Series& series, const Chapter& chapter, const std::string& folder);

struct PageAddress {
  std::string url;
  std::string note;     // words that belong to the page and are not on it
  std::string referer;  // the web page it stands on
};
inline constexpr char PAGE_LIST[] = "/pages.txt";  // in the chapter's folder of the cache
int pageCount(const Series& series, const Chapter& chapter);  // without the network; 0: not known yet
bool fetchPageAddress(const Series& series, const Chapter& chapter, int page, PageAddress& out);

}  // namespace manga
