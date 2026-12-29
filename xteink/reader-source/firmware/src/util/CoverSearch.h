#pragma once

#include <GreyPress.h>

#include <atomic>
#include <functional>
#include <memory>
#include <string>
#include <vector>

// Covers for a book from three large public collections: Google Books, the Open Library and Apple Books. Only the title
// and the author are sent. find() and keep() wait for the network and belong on the manga worker's task.
namespace coversearch {

struct Found {
  std::string small;  // address of a picture for the list, or a file on the card
  std::string large;  // and of the one that is kept
};

// The owner's own pictures for a book: the JPEGs in /Covers/<name of the book's file>, by name.
std::vector<Found> own(const std::string& bookPath);

// more: gets the covers of each collection as soon as it answers. False: none of them answered.
using More = std::function<void(std::vector<Found>&&)>;
bool find(const std::string& title, const std::string& author, const More& more, const std::atomic<bool>& stop);

// Asks the Open Library who wrote the book. right stays empty unless it is sure that author is wrong: the title is exactly
// this one, nobody of that name wrote such a book, and one person with the same last name did. False: no answer.
bool rightAuthor(const std::string& title, const std::string& author, std::string& right, const std::atomic<bool>& stop);

// While there is one, small pieces of memory are taken from the large memory too. The certificates of the collections are
// checked with numbers that take tens of KB in small pieces, and every connection has some: in the small memory, 3 KB
// were left.
class Room {
 public:
  Room();
  ~Room();
  Room(const Room&) = delete;
  Room& operator=(const Room&) = delete;
};

// Gets the small pictures, several at a time, over connections that stay open.
class Loader {
 public:
  struct Job {
    std::string url;
    int width = 0, height = 0;
    manga::Bytes bytes;  // a file from the card is read before it is handed over
    size_t size = 0;
    manga::Picture picture;  // empty when it is done: not there, or too small to be a cover
    std::atomic<bool> done{false};
  };
  using JobPtr = std::shared_ptr<Job>;
  static constexpr int AT_ONCE = 3;

  Loader();
  ~Loader();  // does not wait; what it asked for and did not get is dropped
  JobPtr get(const std::string& url, int width, int height);

 private:
  std::shared_ptr<std::atomic<bool>> ended;
};

// Keeps the picture as the chosen cover of the book.
bool keep(const Found& found, const std::string& bookPath);

}  // namespace coversearch
