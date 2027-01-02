#include <algorithm>
#include <cstring>

#include "Pins.h"
#include "manga/WebPages.h"

// What is read and written without the card or the network; test_pins_names.sh tries it on the PC.
namespace pins {
namespace {

constexpr char SITE[] = "https://www.pinterest.com/";

std::string trimmed(const std::string& text) {
  const size_t from = text.find_first_not_of(" \t\r\n"), to = text.find_last_not_of(" \t\r\n");
  return from == std::string::npos ? "" : text.substr(from, to - from + 1);
}

}  // namespace

std::string feedOf(std::string typed) {
  typed = trimmed(typed);
  typed = typed.substr(0, typed.find_first_of("?#"));
  if (const size_t scheme = typed.find("://"); scheme != std::string::npos) typed = typed.substr(scheme + 3);
  const size_t first = typed.find('/');
  const std::string host = typed.substr(0, first);
  if (host.find("pinterest.") != std::string::npos) {
    if (first == std::string::npos) return "";
    typed = typed.substr(first + 1);
  } else if (host.find('.') != std::string::npos && first != std::string::npos) {
    return "";  // another website
  }
  if (!typed.empty() && typed[0] == '@') typed.erase(0, 1);
  std::vector<std::string> parts;
  for (size_t at = 0; at < typed.size();) {
    const size_t end = std::min(typed.find('/', at), typed.size());
    std::string part = trimmed(typed.substr(at, end - at)), safe;
    for (char c : part) {
      static constexpr char HEX_DIGITS[] = "0123456789ABCDEF";
      const auto u = static_cast<unsigned char>(c);
      if (c == ' ') c = '-';  // how the website writes the name of a board
      if (isalnum(u) || strchr("-_.~%", c))
        safe += c;
      else
        (((safe += '%') += HEX_DIGITS[u >> 4]) += HEX_DIGITS[u & 15]);
    }
    if (!safe.empty()) parts.push_back(safe);
    at = end + 1;
  }
  if (parts.empty()) return "";
  for (const char* no : {"pin", "search", "ideas", "today", "settings", "business"})
    if (parts[0] == no) return "";
  if (parts.size() > 1 && parts[1].size() > 4 && parts[1].compare(parts[1].size() - 4, 4, ".rss") == 0) parts[1].resize(parts[1].size() - 4);
  const bool board = parts.size() > 1 && parts[1][0] != '_' && parts[1] != "feed";  // _saved and _created are the profile itself
  return SITE + parts[0] + "/" + (board ? parts[1] : std::string("feed")) + ".rss";
}

std::string nameOf(const std::string& feed) {
  const size_t from = strlen(SITE);
  if (feed.size() < from + 5) return feed;
  const std::string path = feed.substr(from, feed.size() - from - 4);
  const size_t cut = path.find('/');
  std::string board = cut == std::string::npos ? "" : path.substr(cut + 1);
  if (board.empty() || board == "feed") return path.substr(0, cut);
  std::replace(board.begin(), board.end(), '-', ' ');
  board[0] = static_cast<char>(toupper(static_cast<unsigned char>(board[0])));
  return board;
}

std::vector<Pin> parse(const std::string& xml) {
  std::vector<Pin> all;
  for (size_t at = xml.find("<item>"); at != std::string::npos && all.size() < 200;) {
    const size_t end = std::min(xml.find("</item>", at), xml.size());
    Pin pin;
    const size_t from = xml.find("https://i.pinimg.com/", at);
    if (from < end) {
      const size_t stop = std::min(xml.find_first_of("&\"'<> ", from), end);
      pin.picture = xml.substr(from, stop - from);
      const size_t title = xml.find("<title>", at), close = xml.find("</title>", at);
      if (title < end && close < end && close > title) {
        std::string words = xml.substr(title + 7, close - title - 7);
        if (words.compare(0, 9, "<![CDATA[") == 0 && words.size() >= 12) words = words.substr(9, words.size() - 12);
        pin.title = trimmed(manga::web::plainText(words));
      }
      if (std::none_of(all.begin(), all.end(), [&](const Pin& p) { return p.picture == pin.picture; })) all.push_back(std::move(pin));
    }
    at = xml.find("<item>", end);
  }
  return all;
}

}  // namespace pins
