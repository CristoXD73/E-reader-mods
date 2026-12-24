#!/usr/bin/env python3
"""Puts the card game into the reader's firmware (../../xteink/firmware). Safe to run again after a change here.
Then: ../../xteink/bin/x4build, bin/x4 update, bin/x4 put German.cards /Cards"""
import os, shutil, sys
HERE = os.path.dirname(os.path.abspath(__file__)); FW = os.path.join(HERE, '../../xteink/firmware'); SDK = 'freeink-sdk/libs/display/FreeInkDisplay/'
changes = []                                                          # everything is checked before anything is written

def edit(path, *pairs, unless=None):
    full = os.path.join(FW, path); s = old = open(full, encoding='utf-8').read()
    if unless and unless in s: return                                 # already in, and others changed the lines around it
    for find, put in pairs:
        if put in s: continue
        if s.count(find) != 1: sys.exit(f'{path}: this place changed, look at it by hand:\n{find}')
        s = s.replace(find, put)
    if s != old: changes.append((full, s))

# The two short waveforms. Only the UC8279 has them; other panels go on using their normal quick refresh.
edit(SDK + 'src/driver/PanelDriver.h', ('  virtual void setReaderRefresh(bool reading) { (void)reading; }\n', '''  virtual void setReaderRefresh(bool reading) { (void)reading; }
  // Animations. 1: the next Fast refreshes are pictures of a movement, with short pushes. 2: the next one is
  // where it stops, and finishes every dot. 0: normal.
  virtual void setAnimation(uint8_t step) { (void)step; }
'''))
edit(SDK + 'include/FreeInkDisplay.h', ('  void setReaderRefresh(bool reading);\n', '  void setReaderRefresh(bool reading);\n  void setAnimation(uint8_t step);  // see PanelDriver::setAnimation\n'))
edit(SDK + 'src/FreeInkDisplay.cpp', ('void FreeInkDisplay::setOverlayFullTone(', '''void FreeInkDisplay::setAnimation(const uint8_t step) {
  if (_driver) _driver->setAnimation(step);
}

void FreeInkDisplay::setOverlayFullTone('''))
edit(SDK + 'src/driver/Uc8279X4Driver.h',
     ('  void setReaderRefresh(bool reading) override { _readerRefresh = reading; }\n', '  void setReaderRefresh(bool reading) override { _readerRefresh = reading; }\n  void setAnimation(uint8_t step) override { _animation = step; }\n'),
     ('  bool _readerRefresh = false;\n', '''  bool _readerRefresh = false;
  // Animations (setAnimation): the last picture, the pushes each dot is still owed (two planes) and those of this
  // picture. Allocated by the first animation, freed by requestResync().
  uint8_t _animation = 0;
  uint32_t* _ink = nullptr;
  bool _inkValid = false;
  bool _oldPlaneBehind = false;  // DTM1 still holds the push pattern of an animation picture
'''))
edit(SDK + 'src/driver/Uc8279X4Driver.cpp',
     ('''  streamPlane(bus, CMD_DTM2, fb);
  // Seed the old plane white across''', '''  if (!_ink && _animation && _s3Stock) {
    _ink = static_cast<uint32_t*>(heap_caps_malloc(_bufferSize * 4, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    _inkValid = false;
  }
  if (!fast || !_ink || !_inkValid) _animation = 0;
  if (_ink && fb) {
    const uint32_t words = _bufferSize / 4;
    AnimationInk ink{_ink, _ink + words, _ink + words * 2};
    if (_animation) {
      // The old plane says "the other colour" for every dot that needs a push, whether it changed just now or not.
      uint32_t* const drive = _ink + words * 3;
      ink.next(reinterpret_cast<const uint32_t*>(fb), drive, words, _animation == 2);
      streamPlaneXor(bus, CMD_DTM1, fb, reinterpret_cast<const uint8_t*>(drive), false);
    } else {
      if (fast && _oldPlaneBehind) streamPlane(bus, CMD_DTM1, reinterpret_cast<const uint8_t*>(_ink));
      ink.start(reinterpret_cast<const uint32_t*>(fb), words);
      _inkValid = true;
    }
  }

  streamPlane(bus, CMD_DTM2, fb);
  // Seed the old plane white across'''),
     ('''  if (turnTables) {
    for (uint8_t t = 0; t < 5; ++t) {
      uint8_t table[GRAY_LUT_LEN] = {};
      memcpy(table, kReaderTurn[t], sizeof(kReaderTurn[t]));
''', '''  if (turnTables || _animation) {
    for (uint8_t t = 0; t < 5; ++t) {
      uint8_t table[GRAY_LUT_LEN] = {};
      memcpy(table, kReaderTurn[t], sizeof(kReaderTurn[t]));
      if (_animation) {
        // One short push per picture of a movement (up to three for each dot, see AnimationInk), a long one at its end.
        table[1] = static_cast<uint8_t>((table[1] & 0xC0) | (_animation == 1 ? FREEINK_UC8279X4_MOVE_FRAMES : 16));
        table[2] = table[3] = table[4] = 0;
      }
'''),
     ('  bus.data(turnTables ? _cfg.psr0 : static_cast<uint8_t>(_cfg.psr0 & 0xDF));', '  bus.data(turnTables || _animation ? _cfg.psr0 : static_cast<uint8_t>(_cfg.psr0 & 0xDF));'),
     ('#include "Uc8279X4Driver.h"\n', '#include "Uc8279X4Driver.h"\n#include "AnimationInk.h"\n'),
     ('''  streamPlane(bus, CMD_DTM1, fb);
  _oldPlaneValid = true;
  _needFullClear = false;

  if (_pendingTurnOff) {''', '''  if (_animation == 1) {
    _oldPlaneBehind = true;  // the next picture writes this plane itself
  } else {
    streamPlane(bus, CMD_DTM1, fb);
    _oldPlaneBehind = false;
  }
  _oldPlaneValid = true;
  _needFullClear = false;

  if (_pendingTurnOff) {'''),
     ('''void Uc8279X4Driver::requestResync(uint8_t settlePasses) {\n''', '''void Uc8279X4Driver::requestResync(uint8_t settlePasses) {
  heap_caps_free(_ink);
  _ink = nullptr;
'''),
     ('namespace freeink {\nnamespace {\n// UC8279 (800x480', '''// How many of a page turn's 21 frames one picture of an animation gets.
#ifndef FREEINK_UC8279X4_MOVE_FRAMES
#define FREEINK_UC8279X4_MOVE_FRAMES 8
#endif

namespace freeink {
namespace {
// UC8279 (800x480'''))
edit('lib/hal/HalDisplay.h', ('  void setReaderRefresh(bool reading) { einkDisplay.setReaderRefresh(reading); }\n', '''  void setReaderRefresh(bool reading) { einkDisplay.setReaderRefresh(reading); }
  // Move: the next FAST refresh is one picture of an animation. Rest: the one where it stops.
  enum class Animation : uint8_t { Off, Move, Rest };
  void setAnimation(Animation step) { einkDisplay.setAnimation(static_cast<uint8_t>(step)); }
  void requestResync() { einkDisplay.requestResync(); }
'''))
edit('src/activities/Activity.h', ('  virtual bool isReaderActivity() const { return false; }\n', '  virtual bool isReaderActivity() const { return false; }\n  virtual bool keepsColors() const { return false; }  // true: dark mode does not turn its pictures into negatives\n'))
edit('src/activities/ActivityManager.cpp',
     ('      display.setInverted(SETTINGS.screenInverted != 0);', '      display.setInverted(SETTINGS.screenInverted != 0 && !currentActivity->keepsColors());'),
     ('#include "browser/OpdsBookBrowserActivity.h"\n', '#include "browser/OpdsBookBrowserActivity.h"\n#include "cards/CardsActivity.h"\n'),
     ('  if (FsHelpers::hasImageExtension(path)) {\n    auto activity = makeUniqueNoThrow<BmpViewerActivity>', '''  if (path == CardsActivity::GAME_PATH) {
    auto activity = makeUniqueNoThrow<CardsActivity>(renderer, mappedInput);
    if (activity) replaceActivity(std::move(activity));
    return;
  }

  if (FsHelpers::hasImageExtension(path)) {
    auto activity = makeUniqueNoThrow<BmpViewerActivity>'''), unless='CardsActivity::GAME_PATH')
if 'GO_CARDS' not in open(os.path.join(FW, 'src/components/CoverGridHomeUi.cpp'), encoding='utf-8').read():  # the button row belongs to the Desk; others add to it too
    edit('src/components/CoverGridHomeUi.h', ('  static constexpr int GO_WORDS = 1002;  // selectedAction(): the collected words\n', '''  static constexpr int GO_WORDS = 1002;  // selectedAction(): the collected words
      static constexpr int GO_CARDS = 1003;  // selectedAction(): the German card game
    '''))
    edit('src/components/CoverGridHomeUi.cpp',
         ('#include "icons/words.h"\n', '#include "icons/cards.h"\n#include "icons/words.h"\n'),
         # Seven places: a little closer together, or "Bookshelf" does not fit next to them any more.
         ('  constexpr int16_t ICON_SLOT = 46;\n', '  constexpr int16_t ICON_SLOT = 40;\n'),
         ('const std::array<Way, 6> ways{{', 'const std::array<Way, 7> ways{{'),
         ('{WordsIcon, GO_WORDS}}};', '{WordsIcon, GO_WORDS},\n                                 {CardsIcon, GO_CARDS}}};'))
edit('src/activities/home/HomeActivity.cpp',
     ('#include "activities/words/WordListActivity.h"\n', '#include "activities/cards/CardsActivity.h"\n#include "activities/words/WordListActivity.h"\n'),
     ('    if (touched == CoverGridHomeUi::GO_WORDS) {\n', '''    if (touched == CoverGridHomeUi::GO_CARDS) {
      startActivityForResult(std::make_unique<CardsActivity>(renderer, mappedInput),
                             [this](const ActivityResult&) { requestUpdate(); });
      return;
    }
    if (touched == CoverGridHomeUi::GO_WORDS) {
'''), unless='GO_CARDS')

# The button: two playing cards, drawn on its side like every icon here (0 = black).
def icon():
    px = [[0] * 32 for _ in range(32)]                                # upright, [y][x]
    def rect(x0, y0, x1, y1, v):
        for y in range(y0, y1):
            for x in range(x0, x1): px[y][x] = v
    def card(x, y, w, h):
        rect(x, y, x + w, y + h, 1); rect(x + 3, y + 3, x + w - 3, y + h - 3, 0)
        for cx, cy in ((x, y), (x + w - 1, y), (x, y + h - 1), (x + w - 1, y + h - 1)): px[cy][cx] = 0
    card(11, 3, 17, 22); rect(3, 6, 22, 30, 0); card(4, 7, 17, 22)
    for i in range(5): rect(12 - i, 13 + i, 13 + i, 14 + i, 1); rect(12 - i, 22 - i, 13 + i, 23 - i, 1)
    return px
px = icon()
data = []
for row in range(32):
    bits = [px[c][31 - row] for c in range(32)]
    data += [sum((0 if bits[b * 8 + i] else 1) << (7 - i) for i in range(8)) for b in range(4)]
lines = ['    ' + ' '.join(f'0x{v:02X},' for v in data[i:i + 16]) for i in range(0, 128, 16)]
changes.append((os.path.join(FW, 'src/components/icons/cards.h'), '#pragma once\n#include <cstdint>\n\n// size: 32x32\nstatic const uint8_t CardsIcon[] = {\n' + '\n'.join(lines).rstrip(',') + '};\n'))
if '--look' in sys.argv:
    print('\n'.join(''.join('##' if v else '  ' for v in r) for r in px)); sys.exit('would change: ' + ', '.join(os.path.relpath(f, FW) for f, t in changes if not os.path.exists(f) or open(f, encoding="utf-8").read() != t))
shutil.copy2(os.path.join(HERE, 'ink/AnimationInk.h'), os.path.join(FW, SDK, 'src/driver'))
to = os.path.join(FW, 'src/activities/cards'); os.makedirs(to, exist_ok=True)
for d in ('src', 'activity'):
    for f in sorted(os.listdir(os.path.join(HERE, d))): shutil.copy2(os.path.join(HERE, d, f), to)
for full, s in changes:
    if not os.path.exists(full) or open(full, encoding='utf-8').read() != s: open(full, 'w', encoding='utf-8').write(s)
print('done')
