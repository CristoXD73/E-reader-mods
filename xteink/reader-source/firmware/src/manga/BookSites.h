#pragma once

#include <atomic>
#include <memory>
#include <string>
#include <vector>

#include "WebPages.h"

// Books from the websites the user added: files that are there to be downloaded, and books that are read online chapter
// by chapter, which become one EPUB. Like the manga ones: no website is known by name, and one that lets no apps in, or
// wants a sign-in, is left alone.
namespace manga::books {

// These ask the network and take their time: only from the worker. why: words for the user when it did not work.
bool open(const std::string& url, web::BookLook& out, std::string& why);
bool search(const std::vector<std::string>& ways, const std::string& words, web::BookLook& out, std::string& why);

// What is being fetched. The screen reads it while the worker writes: only the counters until the ticket is done.
struct Job {
  std::atomic<int> done{0}, of{0};  // chapters, or bytes of a file
  bool stop = false;                // set by the screen
  std::string path;                 // the finished book
  std::string why;                  // what went wrong; there may be a book all the same, only shorter
  bool webPage = false;             // no file came but another page: it can be opened
};
using JobPtr = std::shared_ptr<Job>;

bool getFile(const std::string& url, const std::string& referer, const std::string& path, Job& job);
// `count` chapters from the one with this address on; more pages of the list are asked for when they are needed.
bool makeBook(const web::BookLook& from, const std::string& firstUrl, int count, Job& job);
bool makeFromPage(const web::BookLook& page, Job& job);

std::string placeFor(const std::string& name);  // in the folder of the books
std::string nameOf(const web::BookLook& page, const web::Way& file);

}  // namespace manga::books
