// letters.swift NotoSans-Bold.ttf OUT.h ICON.h : the big letters on the tiles, 1 bit a pixel, and the icon of the home page.
import CoreGraphics
import CoreText
import Foundation
let args = CommandLine.arguments
let provider = CGDataProvider(url: URL(fileURLWithPath: args[1]) as CFURL)!
let face = CGFont(provider)!
func draw(_ text: String, _ size: CGFloat, _ w: Int, _ h: Int, _ base: CGFloat, _ back: ((CGContext) -> Void)? = nil, ink: CGFloat = 0) -> [[Bool]] {
  let c = CGContext(data: nil, width: w, height: h, bitsPerComponent: 8, bytesPerRow: w, space: CGColorSpaceCreateDeviceGray(), bitmapInfo: 0)!
  c.setFillColor(gray: 1, alpha: 1); c.fill(CGRect(x: 0, y: 0, width: w, height: h))
  back?(c)
  let font = CTFontCreateWithGraphicsFont(face, size, nil, nil)
  var ch = Array(text.utf16), glyph = [CGGlyph](repeating: 0, count: 1)
  CTFontGetGlyphsForCharacters(font, &ch, &glyph, 1)
  var box = CGRect.zero
  CTFontGetBoundingRectsForGlyphs(font, .horizontal, &glyph, &box, 1)
  var at = CGPoint(x: ((CGFloat(w) - box.width) / 2 - box.minX).rounded(), y: CGFloat(h) - base)
  c.setFillColor(gray: ink, alpha: 1)
  CTFontDrawGlyphs(font, &glyph, &at, 1, c)
  let p = c.data!.assumingMemoryBound(to: UInt8.self), row = c.bytesPerRow
  return (0..<h).map { y in (0..<w).map { x in p[y * row + x] < 128 } }
}
func bytes(_ rows: [[Bool]], inkIs one: Bool) -> [UInt8] {
  rows.flatMap { r in stride(from: 0, to: r.count, by: 8).map { i in (0..<8).reduce(UInt8(0)) { $0 << 1 | (r[i + $1] == one ? 1 : 0) } } }
}
let W = 56, H = 56, BASE = 42
var out = "#pragma once\n\n#include <cstdint>\n\n// Made by xteink/tools/wordle/letters.swift from NotoSans-Bold (SIL Open Font License): A to Z, 1 = ink.\nnamespace wordle::letters {\n"
out += "inline constexpr int WIDTH = \(W);\ninline constexpr int HEIGHT = \(H);\ninline constexpr int BASELINE = \(BASE);  // rows above it are the capital, those below the tail of the Q\ninline constexpr int CAPITAL = 40;\ninline constexpr uint8_t BITS[26][WIDTH / 8 * HEIGHT] = {\n"
for c in "ABCDEFGHIJKLMNOPQRSTUVWXYZ" {
  let r = draw(String(c), 56, W, H, CGFloat(BASE))
  if "WQ".contains(c) { for l in r { print(l.map { $0 ? "#" : "." }.joined()) } }
  if r.contains(where: { $0[0] || $0[W - 1] }) || r[0].contains(true) || r[H - 1].contains(true) { print("touches the edge:", c) }
  out += "    {" + bytes(r, inkIs: true).map(String.init).joined(separator: ",") + "},\n"
}
out += "};\n}  // namespace wordle::letters\n"
try! out.write(toFile: args[2], atomically: true, encoding: .utf8)
let icon = draw("W", 21, 32, 32, 23.5, { c in
  c.setFillColor(gray: 0, alpha: 1); c.addPath(CGPath(roundedRect: CGRect(x: 3, y: 3, width: 26, height: 26), cornerWidth: 4, cornerHeight: 4, transform: nil)); c.fillPath()
}, ink: 1)
for l in icon { print(l.map { $0 ? "#" : "." }.joined()) }
// The reader keeps its icons lying on their side: what is on the left there is on top on the screen.
let b = bytes((0..<32).map { y in (0..<32).map { x in icon[x][31 - y] } }, inkIs: false)
var t = "#pragma once\n#include <cstdint>\n\n// size: 32x32\nstatic const uint8_t WordleIcon[] = {\n"
for i in stride(from: 0, to: b.count, by: 16) { t += "    " + b[i..<i + 16].map { String(format: "0x%02X", $0) }.joined(separator: ", ") + ",\n" }
try! (t + "};\n").write(toFile: args[3], atomically: true, encoding: .utf8)
