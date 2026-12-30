#include "WebPages.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>

namespace manga::web {
namespace {

using Str = std::string_view;
constexpr size_t NONE = Str::npos;

bool digit(const char c) { return c >= '0' && c <= '9'; }
bool letter(const char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
bool space(const char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f'; }
char small(const char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; }

std::string lower(const Str s) {
  std::string out(s);
  for (char& c : out) c = small(c);
  return out;
}
Str trim(Str s) {
  while (!s.empty() && space(s.front())) s.remove_prefix(1);
  while (!s.empty() && space(s.back())) s.remove_suffix(1);
  return s;
}
bool has(const Str s, const Str part) { return s.find(part) != NONE; }
bool begins(const Str s, const Str with) { return s.substr(0, with.size()) == with; }
bool ends(const Str s, const Str with) { return s.size() >= with.size() && s.substr(s.size() - with.size()) == with; }

uint64_t hash(const Str s) {
  uint64_t h = 14695981039346656037ull;
  for (const char c : s) h = (h ^ static_cast<uint8_t>(c)) * 1099511628211ull;
  return h;
}
bool addNew(std::vector<uint64_t>& known, const Str s) {
  const uint64_t h = hash(s);
  if (std::find(known.begin(), known.end(), h) != known.end()) return false;
  known.push_back(h);
  return true;
}

void addUtf8(std::string& out, const uint32_t code) {
  if (code < 0x80) {
    out += static_cast<char>(code);
  } else if (code < 0x800) {
    out += static_cast<char>(0xC0 | code >> 6);
    out += static_cast<char>(0x80 | (code & 63));
  } else if (code < 0x10000) {
    out += static_cast<char>(0xE0 | code >> 12);
    out += static_cast<char>(0x80 | (code >> 6 & 63));
    out += static_cast<char>(0x80 | (code & 63));
  } else if (code < 0x110000) {
    out += static_cast<char>(0xF0 | code >> 18);
    out += static_cast<char>(0x80 | (code >> 12 & 63));
    out += static_cast<char>(0x80 | (code >> 6 & 63));
    out += static_cast<char>(0x80 | (code & 63));
  }
}

// &amp; and its like become what they stand for.
std::string plain(const Str s) {
  static constexpr struct { const char* name; uint32_t code; } NAMES[] = {
      {"amp", '&'}, {"quot", '"'}, {"apos", '\''}, {"lt", '<'}, {"gt", '>'}, {"nbsp", ' '}, {"ndash", 0x2013},
      {"mdash", 0x2014}, {"lsquo", 0x2018}, {"rsquo", 0x2019}, {"ldquo", 0x201C}, {"rdquo", 0x201D}, {"hellip", 0x2026},
      {"raquo", 0xBB}, {"laquo", 0xAB}, {"eacute", 0xE9}, {"egrave", 0xE8}, {"agrave", 0xE0}, {"aacute", 0xE1},
      {"iacute", 0xED}, {"oacute", 0xF3}, {"uacute", 0xFA}, {"ntilde", 0xF1}, {"ccedil", 0xE7}, {"auml", 0xE4},
      {"ouml", 0xF6}, {"uuml", 0xFC}, {"szlig", 0xDF}, {"copy", 0xA9}, {"middot", 0xB7}, {"bull", 0x2022}};
  std::string out;
  out.reserve(s.size());
  for (size_t i = 0; i < s.size(); ++i) {
    const size_t end = s[i] == '&' ? s.substr(i, 12).find(';') : NONE;
    if (end == NONE || end < 2) {
      out += s[i];
      continue;
    }
    const Str name = s.substr(i + 1, end - 1);
    uint32_t code = 0;
    if (name[0] == '#') {
      const std::string number(name.substr(1));
      code = number.empty()                         ? 0
             : number[0] == 'x' || number[0] == 'X' ? strtoul(number.c_str() + 1, nullptr, 16)
                                                    : strtoul(number.c_str(), nullptr, 10);
      if (code == 0xA0) code = ' ';
    } else {
      for (const auto& known : NAMES)
        if (name == known.name) code = known.code;
    }
    if (code < 32) {
      out += '&';
      continue;
    }
    addUtf8(out, code);
    i += end;
  }
  return out;
}

// One line without needless spaces, not longer than `most` bytes and not cut inside of a letter.
std::string words(const Str s, const size_t most) {
  std::string out;
  for (const char c : s) {
    if (static_cast<uint8_t>(c) >= 32 && !space(c))
      out += c;
    else if (!out.empty() && out.back() != ' ')
      out += ' ';
  }
  if (out.size() > most) {
    size_t end = most;
    while (end > 0 && (out[end] & 0xC0) == 0x80) --end;
    out.resize(end);
  }
  while (!out.empty() && out.back() == ' ') out.pop_back();
  return out;
}

struct Address {
  Str origin, host, path, query;  // query with its question mark
};
Address split(const Str url) {
  Address a;
  const size_t scheme = url.find("://");
  if (scheme == NONE) return a;
  size_t end = url.find_first_of("/?#", scheme + 3);
  if (end == NONE) end = url.size();
  a.origin = url.substr(0, end);
  a.host = url.substr(scheme + 3, end - scheme - 3);
  const size_t hash = std::min(url.find('#', end), url.size()), ask = std::min(url.find('?', end), hash);
  a.path = url.substr(end, ask - end);
  a.query = url.substr(ask, hash - ask);
  return a;
}
Str withoutSlash(Str s) {
  while (!s.empty() && s.back() == '/') s.remove_suffix(1);
  return s;
}
Str lastPart(const Str path) {
  const Str p = withoutSlash(path);
  const size_t slash = p.rfind('/');
  return slash == NONE ? p : p.substr(slash + 1);
}

// Icons, logos and advertisements are no covers and no pages.
bool noise(const Str url) {
  const std::string s = lower(url);
  const Str p = Str(s).substr(0, s.find('?'));
  if (ends(p, ".svg") || ends(p, ".gif")) return true;
  for (const char* bad : {"logo", "avatar", "banner", "/ad/", "/ads/"})
    if (has(s, bad)) return true;
  for (const char* bad : {"icon", "ico_"})
    for (size_t at = s.find(bad); at != std::string::npos; at = s.find(bad, at + 1))
      if (at == 0 || !(letter(s[at - 1]) || digit(s[at - 1]) || s[at - 1] == '_')) return true;
  return false;
}
bool pictureName(const Str url) {
  const std::string p = lower(url.substr(0, url.find_first_of("?#")));
  for (const char* end : {".jpg", ".jpeg", ".png", ".webp", ".avif"})
    if (ends(p, end)) return true;
  return false;
}

// The address of an EPUB file, as far as one can tell.
bool epubAddress(const Str url) {
  const std::string s = lower(url);
  const size_t scheme = s.find("://"), path = scheme == std::string::npos ? 0 : s.find('/', scheme + 3);
  // Links that hand the file on to somebody else's cloud are no files.
  if (path != std::string::npos && s.find("/send/", path) != std::string::npos) return false;
  return path != std::string::npos && (s.find(".epub", path) != std::string::npos || s.find("=epub", path) != std::string::npos);
}

// ------------------------------------------------------------------------------------------ the page as it is written

struct Link {
  Text url, text, title, cover;
  bool rel = false, next = false;  // it says itself that it leads to the next page
  bool epub = false;
};
struct Choice {
  std::vector<Way> options;
};
struct Page {
  std::string at, base, title, metaTitle, metaCover, metaAuthor, mainPicture, form;
  Big<Link> links;
  Big<Text> pictures;
  std::vector<Str> scripts;
  std::vector<Choice> choices;
  std::vector<std::string> loose;  // names of search fields that belong to no form
  Page(Str html, const std::string& at);
};

struct Attribute {
  std::string name;
  Str value;
};

Page::Page(const Str html, const std::string& where) : at(where), base(where) {
  std::vector<Attribute> attributes;
  const auto get = [&](const char* name) {
    for (const auto& a : attributes)
      if (a.name == name) return a.value;
    return Str();
  };
  int link = -1;
  bool inTitle = false, inOption = false;
  struct {
    bool open = false, good = false;
    std::string action, hidden, field;
  } now;
  const auto text = [&](const Str s) {
    if (inTitle) title += s;
    if (link >= 0 && links[link].text.size() < 400) {
      links[link].text += ' ';
      links[link].text.append(s.data(), std::min<size_t>(s.size(), 400));
    }
    if (inOption && !choices.empty() && !choices.back().options.empty() && choices.back().options.back().name.size() < 60)
      choices.back().options.back().name.append(s.data(), std::min<size_t>(s.size(), 60));
  };
  for (size_t i = 0; i < html.size();) {
    if (html[i] != '<') {
      const size_t end = std::min(html.find('<', i), html.size());
      text(html.substr(i, end - i));
      i = end;
      continue;
    }
    if (begins(html.substr(i, 4), "<!--")) {
      const size_t end = html.find("-->", i + 4);
      i = end == NONE ? html.size() : end + 3;
      continue;
    }
    size_t n = i + 1;
    const bool closing = n < html.size() && html[n] == '/';
    if (closing) ++n;
    const size_t from = n;
    while (n < html.size() && (letter(html[n]) || digit(html[n]))) ++n;
    if (n == from) {
      if (n < html.size() && (html[n] == '!' || html[n] == '?')) {
        const size_t end = html.find('>', n);
        i = end == NONE ? html.size() : end + 1;
      } else {
        ++i;
      }
      continue;
    }
    const std::string tag = lower(html.substr(from, std::min<size_t>(n - from, 12)));
    attributes.clear();
    while (n < html.size() && html[n] != '>') {
      if (space(html[n]) || html[n] == '/') {
        ++n;
        continue;
      }
      const size_t start = n;
      while (n < html.size() && !space(html[n]) && html[n] != '=' && html[n] != '>' && html[n] != '/') ++n;
      if (n == start) {
        ++n;
        continue;
      }
      const Str name = html.substr(start, n - start);
      size_t after = n;
      while (after < html.size() && space(html[after])) ++after;
      Str value;
      if (after < html.size() && html[after] == '=') {
        n = after + 1;
        while (n < html.size() && space(html[n])) ++n;
        if (n < html.size() && (html[n] == '"' || html[n] == '\'')) {
          const size_t end = std::min(html.find(html[n], n + 1), html.size());
          value = html.substr(n + 1, end - n - 1);
          n = std::min(end + 1, html.size());
        } else {
          const size_t begin = n;
          while (n < html.size() && !space(html[n]) && html[n] != '>') ++n;
          value = html.substr(begin, n - begin);
        }
      }
      if (attributes.size() < 40) attributes.push_back({lower(name.substr(0, 24)), value});
    }
    i = std::min(n + 1, html.size());

    if (closing) {
      if (tag == "title") inTitle = false;
      if (tag == "a") link = -1;
      if (tag == "option" || tag == "select") inOption = false;
      if (tag == "form") {
        if (now.open && now.good && !now.field.empty() && form.empty() && !now.action.empty())
          form = now.action + (has(now.action, "?") ? "&" : "?") + now.hidden + now.field + "=";
        now = {};
      }
      continue;
    }
    if (tag == "script" || tag == "style") {
      size_t end = i;
      for (;; ++end) {
        end = html.find("</", end);
        if (end == NONE || lower(html.substr(end + 2, tag.size())) == tag) break;
      }
      end = std::min(end, html.size());
      if (tag == "script" && end > i) scripts.push_back(html.substr(i, end - i));
      i = end;
    } else if (tag == "title") {
      inTitle = title.empty();
    } else if (tag == "base") {
      if (const auto to = join(at, plain(get("href"))); !to.empty()) base = to;
    } else if (tag == "meta") {
      const Str name = get("property").empty() ? get("name") : get("property");
      if (name == "og:title") metaTitle = plain(get("content"));
      if (name == "og:image") metaCover = join(base, plain(get("content")));
      if (name == "og:novel:author" || name == "book:author") metaAuthor = words(plain(get("content")), 100);
    } else if (tag == "a") {
      link = -1;
      Link l;
      l.url = join(base, plain(get("href")));
      if (l.url.empty()) continue;
      l.title = words(plain(get("title")), 200);
      l.rel = has(lower(get("rel")), "next");
      l.next = has(lower(get("class")), "next");
      l.epub = has(lower(get("type")), "epub") || epubAddress(l.url.view());
      links.push_back(std::move(l));
      link = static_cast<int>(links.size()) - 1;
    } else if (tag == "img") {
      Str source;
      for (const char* name : {"data-src", "data-lazy-src", "data-original", "data-url", "data-cfsrc", "src"})
        if (const Str value = trim(get(name)); source.empty() && !value.empty() && !begins(value, "data:")) source = value;
      if (source.empty()) {
        source = trim(get("srcset").empty() ? get("data-srcset") : get("srcset"));
        source = source.substr(0, source.find_first_of(" ,"));
      }
      const std::string url = source.empty() ? "" : join(base, plain(source));
      if (url.empty()) continue;
      pictures.push_back(url);
      if (link >= 0) {
        if (links[link].cover.empty()) links[link].cover = url;
        if (links[link].title.empty()) links[link].title = words(plain(get("alt")), 200);
      }
      if (mainPicture.empty() && !noise(url)) {
        const std::string about = lower(get("id")) + " " + lower(get("class")) + " " + lower(get("alt"));
        for (const char* hint : {"image", "page", "comic", "manga", "chapter"})
          if (has(about, hint)) mainPicture = url;
      }
    } else if (tag == "select") {
      choices.push_back({});
    } else if (tag == "option") {
      inOption = false;
      const std::string url = choices.empty() || get("value").empty() ? "" : join(base, plain(get("value")));
      if (!url.empty() && choices.back().options.size() < 2000) {
        choices.back().options.push_back({url, ""});
        inOption = true;
      }
    } else if (tag == "form") {
      now = {};
      now.open = true;
      now.good = get("method").empty() || lower(get("method")) == "get";
      // A form that says neither where it goes nor how is made by a script.
      if (get("method").empty() && get("action").empty()) now.good = false;
      now.action = get("action").empty() ? base : join(base, plain(get("action")));
    } else if (tag == "input") {
      const std::string type = lower(get("type")), name = plain(get("name"));
      if (type == "password") now.good = false;
      if (now.open && type == "hidden" && !name.empty()) now.hidden += escaped(name) + "=" + escaped(plain(get("value"))) + "&";
      if (!type.empty() && type != "text" && type != "search") continue;
      if (now.open && now.field.empty()) now.field = name;
      const std::string about = lower(get("id")) + lower(get("class")) + lower(get("placeholder")) + type;
      if (!now.open && !name.empty() && has(about, "search") && loose.size() < 2) loose.push_back(name);
    }
  }
}

// ---------------------------------------------------------------------------------------------------------- chapters

struct Number {
  float value = 0;
  size_t at = NONE;  // where the word begins
  explicit operator bool() const { return at != NONE; }
};

// "Chapter 12", "ch-12.5", "episode_3". Wants small letters.
Number numberIn(const Str s) {
  static constexpr const char* NAMES[] = {"chapter", "chapitre", "capitulo", "cap\xC3\xADtulo", "kapitel", "episode",
                                          "\xC3\xA9pisode", "chap", "cap", "ch", "ep"};
  for (size_t i = 0; i < s.size(); ++i) {
    if (i > 0 && (letter(s[i - 1]) || digit(s[i - 1]) || (s[i - 1] & 0x80))) continue;
    for (const char* name : NAMES) {
      if (!begins(s.substr(i), name)) continue;
      size_t n = i + strlen(name);
      while (n < s.size() && (space(s[n]) || strchr("._/#:-", s[n]))) ++n;
      if (n >= s.size() || !digit(s[n])) continue;
      size_t end = n;
      while (end < s.size() && digit(s[end])) ++end;
      std::string number(s.substr(n, end - n));
      if (end + 1 < s.size() && (s[end] == '.' || s[end] == '-') && digit(s[end + 1])) {
        size_t more = end + 1;
        while (more < s.size() && digit(s[more])) ++more;
        if (more - end <= 3) number += "." + std::string(s.substr(end + 1, more - end - 1));
      }
      return {strtof(number.c_str(), nullptr), i};
    }
  }
  return {};
}

// Where an address says which chapter it is. Some only write c001.
Number numberInPath(const Str path) {
  const Str p = withoutSlash(path);
  const size_t last = p.rfind('/') == NONE ? 0 : p.rfind('/') + 1;
  if (Number n = numberIn(p.substr(last))) {
    n.at += last;
    return n;
  }
  if (const Number n = numberIn(p)) return n;
  const Str part = p.substr(last);
  if (part.size() < 2 || part[0] != 'c') return {};
  bool point = false;
  for (size_t i = 1; i < part.size(); ++i) {
    if (part[i] == '.' && !point && i > 1 && i + 1 < part.size())
      point = true;
    else if (!digit(part[i]))
      return {};
  }
  return {strtof(std::string(part.substr(1)).c_str(), nullptr), last};
}

Str cutEnd(Str s) {
  while (!s.empty() && strchr("/._-", s.back())) s.remove_suffix(1);
  return s;
}

// What is left of a chapter's address without the chapter: the same for all chapters of one manga.
std::string seriesOf(const Str url) {
  const std::string path = lower(split(url).path);
  const Number n = numberInPath(path);
  if (!n) {
    const Str p = withoutSlash(path);
    return std::string(p.substr(0, p.rfind('/') == NONE ? 0 : p.rfind('/')));
  }
  Str s = cutEnd(Str(path).substr(0, n.at)), rest = s;
  while (!rest.empty() && digit(rest.back())) rest.remove_suffix(1);
  if (rest.size() < s.size()) {
    rest = cutEnd(rest);
    for (const char* name : {"volume", "vol", "season", "v"})
      if (ends(rest, name) && rest.size() > strlen(name) && strchr("/._-", rest[rest.size() - strlen(name) - 1]))
        return std::string(cutEnd(rest.substr(0, rest.size() - strlen(name))));
  }
  return std::string(s);
}

Number numberOf(const Link& l) {
  if (const Number n = numberIn(lower(words(plain(l.text.view()), 120)))) return n;
  return numberInPath(lower(split(l.url.view()).path));
}

// "Chapter 12 3 days ago" is chapter 12.
std::string chapterName(const Link& l, const float number) {
  std::string name = words(plain(l.text.view()), 80);
  if (!numberIn(lower(name))) {
    char text[32];
    snprintf(text, sizeof(text), "Chapter %g", static_cast<double>(number));
    return text;
  }
  const auto dropWords = [&name](int count) {
    size_t end = name.size();
    while (count-- > 0 && end != std::string::npos) end = name.rfind(' ', end == 0 ? 0 : end - 1);
    if (end != std::string::npos && end > 6 && numberIn(lower(name.substr(0, end)))) name.resize(end);
  };
  if (ends(lower(name), " ago")) dropWords(3);
  if (ends(lower(name), " new")) dropWords(1);
  const size_t last = name.rfind(' ');
  if (last != std::string::npos && std::count(name.begin() + static_cast<long>(last), name.end(), '/') == 2) dropWords(1);
  return name;
}

std::string titleOf(const Page& page) {
  std::string t = words(page.metaTitle.empty() ? plain(page.title) : page.metaTitle, 160);
  for (const char* cut : {" | ", " \xE2\x80\x93 ", " \xE2\x80\x94 ", " \xE2\x80\xA2 ", " \xC2\xBB "}) t = t.substr(0, t.find(cut));
  if (const size_t dash = t.rfind(" - "); dash != std::string::npos && dash > 0) t.resize(dash);
  if (begins(lower(t), "read ")) t.erase(0, 5);
  std::string low = lower(t);
  for (const char* word : {" online", " free", " scan"})
    for (size_t at = low.find(word); at != std::string::npos; at = low.find(word, at + 1)) {
      const size_t end = at + strlen(word);
      if (end < low.size() && (letter(low[end]) || digit(low[end]))) continue;
      t.resize(at);
      low.resize(at);
      break;
    }
  for (const char* word : {" read", " manga", " manhwa", " manhua"})
    if (low.size() < words(page.title, 400).size() && ends(low, word)) {
      t.resize(t.size() - strlen(word));
      low = lower(t);
    }
  return std::string(trim(t));
}

std::string nameFromAddress(const Str url) {
  std::string name(lastPart(split(url).path));
  for (char& c : name)
    if (c == '-' || c == '_') c = ' ';
  if (!name.empty() && name[0] >= 'a' && name[0] <= 'z') name[0] = static_cast<char>(name[0] - 32);
  return words(name, 90);
}

bool listName(const std::string& low) {
  static constexpr const char* NAMES[] = {"popular", "hot",      "latest", "new",      "newest", "completed", "directory",
                                          "trending", "ranking", "top",    "updated",  "updates", "browse",    "all"};
  for (size_t at = 0; at < low.size();) {
    const size_t end = std::min(low.find(' ', at), low.size());
    for (const char* name : NAMES)
      if (Str(low).substr(at, end - at) == name) return true;
    at = end + 1;
  }
  return false;
}

// Addresses that differ only in their numbers belong together.
uint64_t groupOf(const Str url) {
  const Address a = split(url);
  std::string s(a.host);
  bool number = false;
  for (const char c : a.path.substr(0, a.path.rfind('/'))) {
    if (!digit(c) || !number) s += digit(c) ? '#' : c;
    number = digit(c);
  }
  return hash(s);
}
struct Group {
  uint64_t key;
  std::vector<std::string> urls;
};
void sortIn(std::vector<Group>& groups, std::vector<uint64_t>& known, std::string url) {
  if (!addNew(known, url)) return;
  const uint64_t key = groupOf(url);
  for (auto& g : groups)
    if (g.key == key) {
      g.urls.push_back(std::move(url));
      return;
    }
  groups.push_back({key, {std::move(url)}});
}
std::vector<std::string> largest(std::vector<Group>& groups) {
  Group* best = nullptr;
  for (auto& g : groups)
    if (!best || g.urls.size() > best->urls.size()) best = &g;
  return best ? std::move(best->urls) : std::vector<std::string>();
}

// How sure it is that a link leads to the next page of a list.
int nextSign(const Link& l) {
  if (l.rel) return 3;
  if (l.next) return 2;
  const std::string low = lower(words(plain(l.text.view()), 60));
  if (low == "next page" || low == ">" || low == "\xE2\x80\xBA" || low == "\xC2\xBB") return 1;
  return begins(low, "next") && low.size() < 11 && std::none_of(low.begin() + 4, low.end(), [](const char c) { return letter(c) || digit(c); });
}

Look lookAt(const Page& page, const std::string& at);

}  // namespace

std::string hostOf(const Str url) {
  const std::string host = lower(split(url).host);
  return begins(host, "www.") ? host.substr(4) : host;
}

std::string plainText(const std::string& text) { return std::string(plain(text)); }

std::string escaped(const std::string& s) {
  std::string out;
  char hex[4];
  for (const char c : s) {
    if (letter(c) || digit(c) || c == '-' || c == '_' || c == '.') {
      out += c;
    } else if (c == ' ') {
      out += '+';
    } else {
      snprintf(hex, sizeof(hex), "%%%02X", static_cast<uint8_t>(c));
      out += hex;
    }
  }
  return out;
}

std::string join(const std::string& base, Str to) {
  to = trim(to);
  to = to.substr(0, to.find('#'));
  if (to.empty()) return "";
  const Address a = split(base);
  std::string url;
  const size_t colon = to.find(':');
  if (colon != NONE && colon < to.find_first_of("/?")) {
    const std::string scheme = lower(to.substr(0, colon));
    if (scheme != "http" && scheme != "https") return "";
    url = to;
  } else if (begins(to, "//")) {
    url = std::string(base.substr(0, base.find(':') + 1)) + std::string(to);
  } else if (to[0] == '/') {
    url = std::string(a.origin) + std::string(to);
  } else if (to[0] == '?') {
    url = std::string(a.origin) + std::string(a.path.empty() ? Str("/") : a.path) + std::string(to);
  } else {
    std::string folder(a.path.substr(0, a.path.rfind('/') == NONE ? 0 : a.path.rfind('/')));
    while (begins(to, "./") || begins(to, "../")) {
      const bool up = begins(to, "../");
      to.remove_prefix(up ? 3 : 2);
      if (up) folder.resize(folder.rfind('/') == std::string::npos ? 0 : folder.rfind('/'));
    }
    url = std::string(a.origin) + folder + "/" + std::string(to);
  }
  std::string out;
  char hex[4];
  for (const char c : url) {
    if (static_cast<uint8_t>(c) > 32 && static_cast<uint8_t>(c) < 127 && c != '"' && c != '<' && c != '>') {
      out += c;
    } else if (!space(c) || c == ' ') {
      snprintf(hex, sizeof(hex), "%%%02X", static_cast<uint8_t>(c));
      out += hex;
    }
  }
  return split(out).host.empty() ? "" : out;
}

Look look(const Str html, const std::string& at) { return lookAt(Page(html, at), at); }

namespace {

Look lookAt(const Page& page, const std::string& at) {
  Look out;
  out.at = at;
  out.title = titleOf(page);
  out.cover = page.metaCover;
  const std::string home = hostOf(at);
  const Str here = withoutSlash(at);

  struct Set {
    std::string series;
    int count = 0;
  };
  std::vector<Set> sets;
  std::vector<uint64_t> known;
  std::vector<int> setOf(page.links.size(), -1);
  std::vector<float> numbers(page.links.size(), 0);
  std::vector<bool> isChapter(page.links.size(), false);
  int total = 0;
  for (size_t i = 0; i < page.links.size(); ++i) {
    const Link& l = page.links[i];
    const Number n = numberOf(l);
    if (!n) continue;
    isChapter[i] = true;
    numbers[i] = n.value;
    if (withoutSlash(l.url.view()) == here || !addNew(known, withoutSlash(l.url.view()))) continue;
    const std::string series = seriesOf(l.url.view());
    auto it = std::find_if(sets.begin(), sets.end(), [&](const Set& s) { return s.series == series; });
    if (it == sets.end()) it = sets.insert(sets.end(), Set{series, 0});
    ++it->count;
    ++total;
    setOf[i] = static_cast<int>(it - sets.begin());
  }
  std::string own = lower(lastPart(split(at).path));
  own = own.substr(0, own.rfind('.') == std::string::npos ? own.size() : own.rfind('.'));
  int best = -1;
  bool mine = false;
  for (size_t i = 0; i < sets.size(); ++i) {
    const bool same = !own.empty() && has(sets[i].series + "/", "/" + own + "/");
    if (best < 0 || (same && !mine) || (same == mine && sets[i].count > sets[best].count)) best = static_cast<int>(i);
    mine = mine || same;
  }
  const bool most = best >= 0 && sets[best].count * 2 > total;
  if (!own.empty() && best >= 0 && (mine || (most && (sets.size() < 4 || has(sets[best].series, own))))) {
    for (size_t i = 0; i < page.links.size(); ++i)
      if (setOf[i] == best) out.chapters.push_back({page.links[i].url, chapterName(page.links[i], numbers[i]), numbers[i]});
    std::stable_sort(out.chapters.begin(), out.chapters.end(), [](const Part& a, const Part& b) { return a.number < b.number; });
    int sure = 0;
    for (size_t i = 0; i < page.links.size(); ++i) {
      const Link& l = page.links[i];
      if (isChapter[i] || hostOf(l.url.view()) != home || withoutSlash(l.url.view()) == here) continue;
      if (const int sign = nextSign(l); sign > sure) {
        sure = sign;
        out.next = l.url.str();
      }
    }
    return out;
  }

  // A list. The name of a manga may stand on its cover, or on a second link to the same place.
  known.clear();
  for (size_t i = 0; i < page.links.size() && out.manga.size() < 200; ++i) {
    const Link& l = page.links[i];
    const Str path = withoutSlash(split(l.url.view()).path);
    if (l.cover.empty() || isChapter[i] || noise(l.cover.view()) || path.empty() || hostOf(l.url.view()) != home ||
        withoutSlash(l.url.view()) == here || !addNew(known, withoutSlash(l.url.view())))
      continue;
    std::string name = words(l.title.empty() ? plain(l.text.view()) : l.title.str(), 90);
    for (size_t k = 0; k < page.links.size() && name.empty(); ++k)
      if (page.links[k].url == l.url)
        name = words(page.links[k].title.empty() ? plain(page.links[k].text.view()) : page.links[k].title.str(), 90);
    if (name.empty()) name = nameFromAddress(l.url.view());
    if (!name.empty()) out.manga.push_back({l.url, name, l.cover});
  }
  known.clear();
  int sure = 0;
  for (size_t i = 0; i < page.links.size(); ++i) {
    const Link& l = page.links[i];
    if (isChapter[i] || hostOf(l.url.view()) != home || withoutSlash(l.url.view()) == here) continue;
    const std::string name = words(plain(l.text.view()), 60), low = lower(name);
    const int sign = nextSign(l);
    if (sign > sure) {
      sure = sign;
      out.next = l.url.str();
    }
    // A manga may have "new" in its name too: those stand where the manga of this list stand.
    const Str place = withoutSlash(split(l.url.view()).path), folder = place.substr(0, place.rfind('/') == NONE ? 0 : place.rfind('/'));
    if (!folder.empty() && std::any_of(out.manga.begin(), out.manga.end(), [&](const Tile& m) {
          const Str path = withoutSlash(split(m.url.view()).path);
          return path.substr(0, path.rfind('/')) == folder;
        }))
      continue;
    if (l.cover.empty() && name.size() > 2 && name.size() <= 24 && listName(low) && out.lists.size() < 8 &&
        !withoutSlash(split(l.url.view()).path).empty() && addNew(known, l.url.view()))
      out.lists.push_back({l.url, name});
  }
  if (!page.form.empty()) out.searches.push_back(page.form);
  const std::string origin(split(at).origin);
  for (const auto& name : page.loose) out.searches.push_back(origin + "/search?" + escaped(name) + "=");
  for (const char* usual : {"/search?q=", "/search?name=", "/?s=", "/search?keyword="})
    if (std::find(out.searches.begin(), out.searches.end(), origin + usual) == out.searches.end()) out.searches.push_back(origin + usual);
  return out;
}

}  // namespace

bool speaksOf(const Look& found, const std::string& wanted) {
  const std::string low = lower(wanted);
  for (size_t at = 0; at < low.size();) {
    const size_t end = std::min(low.find(' ', at), low.size());
    const Str word = Str(low).substr(at, end - at);
    if (word.size() > 2 || word.size() == low.size())
      for (const auto& m : found.manga)
        if (has(lower(m.name.view()), word)) return true;
    at = end + 1;
  }
  return false;
}

Pages pagesOf(const Str html, const std::string& at) {
  const Page page(html, at);
  Pages out;
  std::vector<Group> groups;
  std::vector<uint64_t> known;
  for (const auto& p : page.pictures)
    if (!noise(p.view())) sortIn(groups, known, p.str());
  out.pictures = largest(groups);
  // Some websites only put the pages into a script. In the order in which they stand there.
  for (const Str script : page.scripts) {
    groups.clear();
    known.clear();
    for (size_t i = 0; i < script.size(); ++i) {
      if (script[i] != '"' && script[i] != '\'') continue;
      const size_t end = script.find_first_of("\"'<> \t\r\n", i + 1);
      if (end == NONE) break;
      if (script[end] != script[i] || end - i < 6 || end - i > 500) {
        i = script[end] == '"' || script[end] == '\'' ? end - 1 : end;
        continue;
      }
      std::string url;
      for (size_t k = i + 1; k < end; ++k)
        if (script[k] != '\\') url += script[k];
      if ((begins(url, "http") || url[0] == '/') && pictureName(url) && !noise(url))
        if (std::string full = join(page.base, url); !full.empty()) sortIn(groups, known, std::move(full));
      i = end;
    }
    if (auto better = largest(groups); better.size() > out.pictures.size()) out.pictures = std::move(better);
  }
  // Or every page has a web page of its own, and a field to choose from them.
  Str stem = withoutSlash(Str(at).substr(0, at.find_first_of("?#")));
  Str last = stem.substr(stem.rfind('/') + 1);
  last = last.substr(0, last.find('.'));
  if (!last.empty() && std::all_of(last.begin(), last.end(), digit) && numberInPath(lower(split(stem.substr(0, stem.rfind('/'))).path)))
    stem = stem.substr(0, stem.rfind('/'));
  for (const auto& choice : page.choices) {
    std::vector<std::string> places;
    std::vector<uint64_t> once;
    for (const auto& option : choice.options) {
      const std::string name = words(option.name.view(), 60);
      const bool number = !name.empty() && std::all_of(name.begin(), name.end(), digit);
      if (number && begins(option.url.view(), stem) && addNew(once, option.url.view())) places.push_back(option.url.str());
    }
    if (places.size() > 1 && places.size() > out.pictures.size() && places.size() > out.places.size()) out.places = std::move(places);
  }
  if (!out.places.empty()) out.pictures.clear();
  return out;
}

std::string mainPicture(const Str html, const std::string& at) {
  const Page page(html, at);
  if (!page.mainPicture.empty()) return page.mainPicture;
  std::vector<Group> groups;
  std::vector<uint64_t> known;
  for (const auto& p : page.pictures)
    if (!noise(p.view())) sortIn(groups, known, p.str());
  const auto all = largest(groups);
  return all.empty() ? "" : all.front();
}

// ------------------------------------------------------------------------------------------------------------- books

namespace {

// The words of a page, without all that stands around them. Paragraphs belong to the box they stand in; the box with
// the most words is the text.
class Words {
 public:
  Written read(Str html);

 private:
  struct Box {
    char tag[8] = {};
    int up = -1;
    bool skip = false;
    size_t own = 0, score = 0;
  };
  struct Part {
    int box = 0;
    bool head = false;
    Text text;
    size_t letters = 0;
  };
  void add(Str raw);
  void style();
  void flush(bool head = false);

  Big<Box> boxes;
  Big<Part> parts;
  int now = 0;
  Text line;
  size_t letters = 0, linked = 0;
  bool gap = false, inLink = false, italicOn = false, boldOn = false;
  int italic = 0, bold = 0, heading = 0;
};

void Words::style() {
  const bool wantItalic = italic > 0, wantBold = bold > 0;
  if (wantItalic == italicOn && wantBold == boldOn) return;
  if (boldOn) line += "</b>";
  if (italicOn) line += "</i>";
  if (wantItalic) line += "<i>";
  if (wantBold) line += "<b>";
  italicOn = wantItalic;
  boldOn = wantBold;
}

void Words::add(const Str raw) {
  const std::string text = plain(raw);
  for (size_t i = 0; i < text.size(); ++i) {
    const auto c = static_cast<uint8_t>(text[i]);
    if (c == 0xE2 && text.compare(i, 3, "\xE2\x80\x8B") == 0) {  // a space without width
      i += 2;
      continue;
    }
    if (c <= ' ') {
      gap = true;
      continue;
    }
    if (gap && letters > 0) {
      // What was slanted ends before the space.
      if ((italicOn && italic == 0) || (boldOn && bold == 0)) style();
      line += ' ';
    }
    gap = false;
    style();
    ++letters;
    if (inLink) ++linked;
    if (c == '&') {
      line += "&amp;";
    } else if (c == '<') {
      line += "&lt;";
    } else if (c == '>') {
      line += "&gt;";
    } else if (c < 0x80) {
      line += static_cast<char>(c);
    } else {
      // Whole letters stay; a byte that is none comes from an older alphabet.
      const int more = c >= 0xF0 && c < 0xF5 ? 3 : c >= 0xE0 && c < 0xF0 ? 2 : c >= 0xC2 && c < 0xE0 ? 1 : 0;
      bool whole = more > 0 && i + more < text.size();
      for (int k = 1; whole && k <= more; ++k) whole = (text[i + k] & 0xC0) == 0x80;
      if (whole) {
        line.append(text.data() + i, more + 1);
        i += more;
      } else {
        static constexpr uint16_t OLD[] = {0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014};
        std::string letterOut;
        addUtf8(letterOut, c >= 0x91 && c <= 0x97 ? OLD[c - 0x91] : c == 0x85 ? 0x2026 : c < 0xA0 ? '?' : c);
        line.append(letterOut.data(), letterOut.size());
      }
    }
  }
}

void Words::flush(const bool head) {
  italic = bold = 0;
  style();
  // A line of links is a menu.
  if (letters > 0 && !boxes[now].skip && (head || linked * 10 <= letters * 6) && parts.size() < 20000) {
    Part p;
    p.box = now;
    p.head = head;
    p.text = std::move(line);
    p.letters = letters;
    parts.push_back(std::move(p));
  }
  line = Text();
  letters = linked = 0;
  gap = false;
}

bool oneOf(const std::string& tag, const std::initializer_list<const char*> names) {
  for (const char* name : names)
    if (tag == name) return true;
  return false;
}

Written Words::read(const Str html) {
  boxes.push_back(Box());
  for (size_t i = 0; i < html.size();) {
    if (html[i] != '<') {
      const size_t end = std::min(html.find('<', i), html.size());
      add(html.substr(i, end - i));
      i = end;
      continue;
    }
    if (begins(html.substr(i, 4), "<!--")) {
      const size_t end = html.find("-->", i + 4);
      i = end == NONE ? html.size() : end + 3;
      continue;
    }
    const bool closing = i + 1 < html.size() && html[i + 1] == '/';
    const size_t from = i + 1 + closing;
    size_t n = from;
    while (n < html.size() && (letter(html[n]) || digit(html[n]))) ++n;
    if (n == from) {
      const bool note = from < html.size() && (html[from] == '!' || html[from] == '?');
      if (!note) add(html.substr(i, 1));
      const size_t end = note ? html.find('>', from) : i;
      i = end == NONE ? html.size() : end + 1;
      continue;
    }
    const std::string tag = lower(html.substr(from, std::min<size_t>(n - from, 11)));
    // The end of the tag; a > may stand in quotes.
    char quote = 0;
    size_t end = n;
    for (; end < html.size() && (quote || html[end] != '>'); ++end)
      if (quote ? html[end] == quote : ((html[end] == '"' || html[end] == '\'') && html[end - 1] == '=')) quote = quote ? 0 : html[end];
    if (end >= html.size() && quote) end = std::min(html.find('>', n), html.size());
    const Str inside = html.substr(n, end - n);
    i = std::min(end + 1, html.size());

    if (!closing && oneOf(tag, {"script", "style", "noscript", "svg", "template", "iframe", "select", "button", "textarea", "head"})) {
      for (size_t at = i;; ++at) {
        at = html.find("</", at);
        if (at != NONE && lower(html.substr(at + 2, tag.size())) != tag) continue;
        const size_t after = at == NONE ? NONE : html.find('>', at);
        i = after == NONE ? html.size() : after + 1;
        break;
      }
      continue;
    }
    if (tag == "i" || tag == "em") {
      italic = std::max(0, italic + (closing ? -1 : 1));
    } else if (tag == "b" || tag == "strong") {
      bold = std::max(0, bold + (closing ? -1 : 1));
    } else if (tag == "a") {
      inLink = !closing;
    } else if (tag.size() == 2 && tag[0] == 'h' && digit(tag[1])) {
      flush(closing);
    } else if (tag == "hr") {
      flush();
      if (!closing && !boxes[now].skip) {
        Part p;
        p.box = now;
        p.text = "* * *";
        parts.push_back(std::move(p));
      }
    } else if (oneOf(tag, {"p", "br", "li", "tr", "ul", "ol", "pre", "dd", "dt", "table", "blockquote", "figcaption"})) {
      flush();
    } else if (oneOf(tag, {"div", "section", "article", "main", "td", "body", "nav", "header", "footer", "aside", "center"})) {
      flush();
      inLink = false;
      if (closing) {
        int to = now;
        while (to > 0 && strncmp(boxes[to].tag, tag.c_str(), sizeof(Box::tag) - 1) != 0) to = boxes[to].up;
        if (to > 0) now = boxes[to].up;
      } else if (boxes.size() < 20000) {
        Box b;
        strncpy(b.tag, tag.c_str(), sizeof(b.tag) - 1);
        b.up = now;
        b.skip = boxes[now].skip || oneOf(tag, {"nav", "header", "footer", "aside"});
        const std::string about = lower(inside.substr(0, 600));
        if (!b.skip && has(about, "display:none") + has(about, "display: none") > 0) b.skip = true;
        if (!b.skip && tag != "body" && !has(about, "content") && !has(about, "wrap"))
          for (const char* bad : {"comment", "sidebar", "footer", "share", "related", "breadcrumb"}) b.skip = b.skip || has(about, bad);
        boxes.push_back(b);
        now = static_cast<int>(boxes.size()) - 1;
      }
    }
  }
  flush();

  for (const auto& p : parts)
    if (!p.head) boxes[p.box].own += p.letters;
  for (size_t i = boxes.size(); i-- > 0;) {
    boxes[i].score += boxes[i].own;
    const int up = boxes[i].up;
    if (up < 0) continue;
    boxes[up].score += boxes[i].own / 2;
    if (boxes[up].up >= 0) boxes[boxes[up].up].score += boxes[i].own / 4;
  }
  int best = 0;
  for (size_t i = 0; i < boxes.size(); ++i)
    if (boxes[i].score > boxes[best].score) best = static_cast<int>(i);
  Written out;
  for (const auto& p : parts) {
    int box = p.box;
    while (box >= 0 && box != best) box = boxes[box].up;
    if (box < 0) continue;
    if (out.xhtml.empty()) out.headed = p.head;
    out.xhtml += p.head ? "<h2>" : "<p>";
    out.xhtml.append(p.text.data(), p.text.size());
    out.xhtml += p.head ? "</h2>\n" : "</p>\n";
    if (!p.head) out.letters += p.letters;
  }
  return out;
}

}  // namespace

Written wordsOf(const Str html) { return Words().read(html); }

bool saysEpub(const Str text) {
  const std::string s = lower(text);
  for (size_t at = s.find("epub"); at != std::string::npos; at = s.find("epub", at + 1))
    if ((at == 0 || !letter(s[at - 1])) && (at + 4 >= s.size() || !letter(s[at + 4]))) return true;
  return false;
}

BookLook lookBooks(Str html, const std::string& at) {
  BookLook out;
  out.at = at;
  if (begins(html, "\xEF\xBB\xBF")) html.remove_prefix(3);
  const Str start = trim(html.substr(0, 4096));
  if (begins(start, "{") || ((begins(start, "<?xml") || begins(start, "<feed")) && has(start, "<feed"))) {
    out.catalogue = true;
    return out;
  }
  const Page page(html, at);
  Look found = lookAt(page, at);
  out.title = std::move(found.title);
  out.author = page.metaAuthor.empty() ? hostOf(at) : page.metaAuthor;
  out.chapters = std::move(found.chapters);
  out.next = std::move(found.next);
  for (auto& l : found.lists) out.lists.push_back(std::move(l));
  out.searches = std::move(found.searches);

  const std::string home = hostOf(at);
  const Str here = withoutSlash(at);
  std::vector<uint64_t> known;
  struct Set {
    uint64_t key;
    size_t weight = 0;
    int count = 0;
  };
  std::vector<Set> sets;
  Big<uint64_t> keys;
  for (const auto& l : page.links) {
    const Str url = l.url.view();
    std::string name = words(plain(l.text.view()), 110);
    if (name.empty()) name = l.title.str();
    if (has(url, "/send/")) continue;
    const bool epub = l.epub || (name.size() <= 40 && saysEpub(name));
    if (epub) {
      if (out.files.size() < 200 && addNew(known, url)) out.files.push_back({l.url, name.empty() ? nameFromAddress(url) : name});
      continue;
    }
    if (name.size() < 3 || hostOf(url) != home || withoutSlash(url) == here || out.links.size() >= 400 || !addNew(known, withoutSlash(url))) continue;
    const Address a = split(url);
    if (withoutSlash(a.path).empty() && a.query.empty()) continue;
    // Where every book is a number, words at the same place are something else.
    const Str last = withoutSlash(a.path).substr(withoutSlash(a.path).rfind('/') + 1);
    const bool number = !last.empty() && std::all_of(last.begin(), last.end(), [](const char c) { return digit(c); });
    const uint64_t key = groupOf(url) ^ (number ? 0x9E3779B97F4A7C15ull : 0);
    out.links.push_back({l.url, name});
    keys.push_back(key);
    if (numberOf(l)) continue;
    auto it = std::find_if(sets.begin(), sets.end(), [&](const Set& s) { return s.key == key; });
    if (it == sets.end()) it = sets.insert(sets.end(), Set{key});
    it->weight += std::min<size_t>(name.size(), 60);
    ++it->count;
  }
  if (out.chapters.empty()) {
    for (auto& t : found.manga)
      if (!epubAddress(t.url.view())) out.books.push_back({t.url, t.name});
    if (out.books.size() < 3) {
      // Without covers: the links that are built alike and say the most.
      const auto best = std::max_element(sets.begin(), sets.end(), [](const Set& a, const Set& b) { return a.weight < b.weight; });
      out.books.clear();
      if (best != sets.end() && best->count >= 3)
        for (size_t i = 0; i < keys.size(); ++i)
          if (keys[i] == best->key) out.books.push_back(out.links[i]);
    }
  }
  out.readable = wordsOf(html).letters >= 1200;
  return out;
}

}  // namespace manga::web
