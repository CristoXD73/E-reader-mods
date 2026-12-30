#pragma once

#include <string>

#include "WebPages.h"

// The public catalogue of a library that lends with Libby: anybody may look through it without signing in. Only looking:
// borrowing needs Libby itself, which lets no other apps in. Further pages of a list are closed to programs (robots.txt),
// so there is only the first one, and the search.
namespace manga::library {

struct Book {
  Text title, subtitle, author, about;
  bool free = false;
  int days = 0;  // to wait, about
  int copies = 0;
};

// The library's address, from a small file on the card; empty when there is none yet.
std::string home();
bool setHome(const std::string& typed);

// From the worker only. out.manga and books belong together, one by one.
bool open(const std::string& url, web::Look& out, web::Big<Book>& books, std::string& why);
bool search(const std::string& words, web::Look& out, web::Big<Book>& books, std::string& why);

}  // namespace manga::library
