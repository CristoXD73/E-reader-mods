// Tries how Pinterest names and feeds are understood, without the reader:  test_pins_names.cpp is built by test_pins_names.sh
#include <cstdio>
#include <fstream>
#include <iterator>

#include "activities/pins/Pins.h"

static int bad = 0;
static void same(const std::string& typed, const std::string& want) {
  const std::string got = pins::feedOf(typed);
  const bool good = got == want;
  bad += !good;
  printf("%s %s -> %s%s\n", good ? "ok   " : "WRONG", typed.c_str(), got.c_str(), good ? "" : (" instead of " + want).c_str());
}
int main(int count, char** files) {
  const std::string P = "https://www.pinterest.com/";
  same("nasa", P + "nasa/feed.rss");
  same(" @nasa ", P + "nasa/feed.rss");
  same("nasa/Space Art", P + "nasa/Space-Art.rss");
  same("https://ca.pinterest.com/nasa/space-art/?invite=1", P + "nasa/space-art.rss");
  same("https://www.pinterest.com/nasa/_saved/", P + "nasa/feed.rss");
  same("www.pinterest.co.uk/nasa/space-art/stars/", P + "nasa/space-art.rss");
  same(P + "nasa/feed.rss", P + "nasa/feed.rss");
  same(P + "nasa/space-art.rss", P + "nasa/space-art.rss");
  same("nasa/caf\xC3\xA9", P + "nasa/caf%C3%A9.rss");
  same("https://www.pinterest.com/pin/12345/", "");
  same("https://www.pinterest.com/search/pins/?q=cats", "");
  same("https://example.com/nasa", "");
  same("https://pin.it/abc", "");
  same("", "");
  same("///", "");
  printf("names: %s | %s\n", pins::nameOf(P + "nasa/space-art.rss").c_str(), pins::nameOf(P + "nasa/feed.rss").c_str());
  for (int i = 1; i < count; ++i) {
    std::ifstream in(files[i], std::ios::binary);
    std::string xml((std::istreambuf_iterator<char>(in)), {});
    const auto all = pins::parse(xml);
    printf("%s: %zu pins, first: %s | %s\n", files[i], all.size(), all.empty() ? "" : all[0].title.c_str(), all.empty() ? "" : all[0].picture.c_str());
    bad += all.empty();
    for (size_t cut = 0; cut < xml.size(); cut += 97) pins::parse(xml.substr(0, cut));  // a feed that breaks off anywhere
  }
  pins::parse("<item>");
  pins::parse("<item><title></title>https://i.pinimg.com/");
  puts(bad ? "WRONG" : "ALL GOOD");
  return bad != 0;
}
