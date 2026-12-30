#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "Text.h"

// Finds the manga on a website's page, the chapters of a manga and the pages of a chapter, the way a person would. It
// knows no website by name. The same rules as sites.py of the PC app; try_web_pages.cpp compares them with real pages.
namespace manga::web {

template <typename T>
using Big = std::vector<T, BigAllocator<T>>;

struct Way {  // a link with a name
  Text url;
  Text name;
};
struct Tile {  // one manga of a list
  Text url;
  Text name;
  Text cover;
};
struct Part {  // one chapter
  Text url;
  Text name;
  float number = 0;
};

struct Look {
  std::string at;  // the address of the page
  std::string title;
  std::string cover;
  Big<Part> chapters;  // from the first to the last; there are some when the page belongs to one manga
  Big<Tile> manga;     // otherwise: the ones it lists
  Big<Way> lists;      // other lists of the website: popular, latest ...
  std::string next;    // the next page of this list
  std::vector<std::string> searches;  // addresses that may search the website; what is looked for goes to the end
};
Look look(std::string_view html, const std::string& at);

// The same for a website with books: files to get, a book that is read chapter by chapter, or a list of books.
bool saysEpub(std::string_view text);  // the word, not the middle of "Republic"
struct BookLook {
  std::string at, title, author;
  bool catalogue = false;  // no web page but an OPDS catalog
  bool readable = false;   // the page itself holds a longer text
  Big<Way> files;          // EPUB files
  Big<Part> chapters;
  Big<Way> books;
  Big<Way> links;          // everything with a name, for websites that are built in another way
  Big<Way> lists;
  std::string next;        // more chapters, or more books
  std::vector<std::string> searches;
};
BookLook lookBooks(std::string_view html, const std::string& at);

struct Written {
  Text xhtml;  // paragraphs and headlines, ready for an EPUB
  size_t letters = 0;
  bool headed = false;  // it begins with a headline of its own
};
Written wordsOf(std::string_view html);  // the text of a page without menus and the like

struct Pages {
  std::vector<std::string> pictures;  // the pages themselves
  std::vector<std::string> places;    // or, when every page has a web page of its own, those
};
Pages pagesOf(std::string_view html, const std::string& at);
// The page on the web page of one page.
std::string mainPicture(std::string_view html, const std::string& at);

std::string join(const std::string& base, std::string_view to);  // a full address, or nothing when it is not one
std::string hostOf(std::string_view url);                        // without www.
std::string plainText(const std::string& text);              // &amp; and the like as letters, one space at a time
std::string escaped(const std::string& words);                   // for the end of an address
bool speaksOf(const Look& found, const std::string& words);      // whether a list answers the search

}  // namespace manga::web
