// book PAGESDIR LIST OUT.xtc [PREVIEWDIR]   LIST lines: page<TAB>wide|whole|read ; "#c<TAB>page<TAB>name" ;
// "#b<TAB>page<TAB>x0,y0,x1,y1,characters,1 when it ends in a hyphen;..." one text block, line by line (parts of the page)
import Foundation
import CoreGraphics
import ImageIO
let a = CommandLine.arguments, dir = a[1], W = 800, H = 480
let lv: [Float] = (ProcessInfo.processInfo.environment["GREYS"] ?? "0,85,170,255").split(separator: ",").map{Float($0)!}
let code: [UInt8] = [3, 1, 2, 0]   // black, dark grey, light grey, white
struct Gray { var w: Int, h: Int, p: [Float] }
func load(_ f: String) -> CGImage { CGImageSourceCreateImageAtIndex(CGImageSourceCreateWithURL(URL(fileURLWithPath: f) as CFURL, nil)!, 0, nil)! }
let space = CGColorSpace(name: CGColorSpace.genericGrayGamma2_2)!
func draw(_ im: CGImage, _ crop: CGRect, _ w: Int, _ h: Int) -> Gray {
  let c = CGContext(data: nil, width: w, height: h, bitsPerComponent: 8, bytesPerRow: w, space: space, bitmapInfo: 0)!
  c.interpolationQuality = .high; c.draw(im.cropping(to: crop)!, in: CGRect(x: 0, y: 0, width: w, height: h))
  let b = c.data!.assumingMemoryBound(to: UInt8.self); var p = [Float](repeating: 0, count: w*h); for i in 0..<w*h { p[i] = Float(b[i]) }; return Gray(w: w, h: h, p: p) }
// Edges of the scan with nothing on them, at most a twelfth of the page a side.
func trim(_ im: CGImage) -> CGRect {
  let g = draw(im, CGRect(x: 0, y: 0, width: im.width, height: im.height), 428, 338)
  func flat(_ idx: [Int]) -> Bool { let v = idx.map{g.p[$0]}; let m = v.reduce(0,+)/Float(v.count); let far = v.filter{abs($0-m) > 28}.count; return far * 100 < v.count * 1 }
  func col(_ x: Int) -> [Int] { (20..<g.h-20).map{$0*g.w+x} }; func row(_ y: Int) -> [Int] { (24..<g.w-24).map{y*g.w+$0} }
  let mx = g.w/12, my = g.h/12; var l = 4, r = g.w-5, t = 4, b = g.h-5
  while l < mx && flat(col(l)) { l += 1 }; while r > g.w-1-mx && flat(col(r)) { r -= 1 }
  while t < my && flat(row(t)) { t += 1 }; while b > g.h-1-my && flat(row(b)) { b -= 1 }
  l = max(4, l-4); t = max(4, t-4); r = min(g.w-5, r+4); b = min(g.h-5, b+4)
  let kx = CGFloat(im.width)/CGFloat(g.w), ky = CGFloat(im.height)/CGFloat(g.h)
  return CGRect(x: CGFloat(l)*kx, y: CGFloat(t)*ky, width: CGFloat(r-l+1)*kx, height: CGFloat(b-t+1)*ky).integral }
func finish(_ g: Gray, sharp: Float) -> Gray { var o = g; let w = g.w
  for y in 1..<g.h-1 { for x in 1..<w-1 { let i = y*w+x; let m = (g.p[i-1]+g.p[i+1]+g.p[i-w]+g.p[i+w])/4; o.p[i] = min(255, max(0, g.p[i] + sharp*(g.p[i]-m))) } }
  let s = stride(from: 0, to: g.p.count, by: 7).map{g.p[$0]}.sorted(); let q = { (f: Float) -> Float in s[min(s.count-1, Int(f*Float(s.count)))] }
  let mid = q(0.5); var lo = min(60, q(0.01)), hi = max(170, q(0.99)); var gamma: Float = 0.85
  // Paper is white, without specks: the commonest bright grey, when enough of the page has it.
  var bins = [Int](repeating: 0, count: 64); for v in s { bins[min(63, Int(v/4))] += 1 }
  if let k = (44..<63).max(by: { bins[$0] < bins[$1] }), (bins[k-1]+bins[k]+bins[k+1]) * 100 > s.count * 9 { hi = min(hi, Float(k*4) - 9) }
  if mid < 60 { gamma = 0.68; let dark = q(0.35); if q(0.6) - q(0.1) < 14 { lo = max(lo, dark + 6) } } // plain black page: black, without specks
  if hi - lo < 90 { hi = lo + 90 }
  for i in 0..<o.p.count { o.p[i] = 255*pow(min(1, max(0, (o.p[i]-lo)/(hi-lo))), gamma) }; return o }
// Paper made white: the shadow beside the spine taken out, the printed grain gone. Pictures keep their greys.
func paper(_ g: Gray) -> (Gray, [Bool], [UInt8]) { let n = 10, bw = g.w/n, bh = g.h/n; var top = [Float](repeating: 0, count: bw*bh), low = top
  for by in 0..<bh { for bx in 0..<bw { var v: [Float] = []; v.reserveCapacity(n*n); for y in by*n..<by*n+n { for x in bx*n..<bx*n+n { v.append(g.p[y*g.w+x]) } }; v.sort(); top[by*bw+bx] = v[85]; low[by*bw+bx] = v[45] } }
  let mid = (bw*3/20)..<(bw*17/20); var bins = [Int](repeating: 0, count: 64)
  for by in 0..<bh { for bx in mid { let i = by*bw+bx; if top[i] > 165 && top[i]-low[i] < 26 { bins[min(63, Int(top[i]/4))] += 1 } } }
  let k = (41..<64).max{bins[$0] < bins[$1]}!; let near = (max(41, k-3)...min(63, k+3)).map{bins[$0]}.reduce(0,+)
  if near*100 < 14*bh*mid.count { return (g, [], []) }
  let P = Float(k*4+2); var gain = [Float](repeating: 1, count: bw)
  let rows = (0..<bh).filter{ by in mid.filter{ abs(top[by*bw+$0]-P) < 24 }.count*100 > 62*mid.count }
  if rows.count > 4 { for bx in 0..<bw where !mid.contains(bx) { let v = rows.map{top[$0*bw+bx]}.sorted(); gain[bx] = min(2.0, max(1, P/max(60, v[v.count*6/10]))) } }
  var o = g; for y in 0..<g.h { for x in 0..<g.w { let f = min(Float(bw-1), max(0, (Float(x)+0.5)/Float(n)-0.5)); let i = Int(f), j = min(bw-1, i+1); let k = gain[i]+(gain[j]-gain[i])*(f-Float(i)); if k > 1 { o.p[y*g.w+x] = min(255, g.p[y*g.w+x]*k) } } }
  // Paper: bright, plain blocks that hang together over a good part of the page.
  var is0 = [Bool](repeating: false, count: bw*bh); for by in 0..<bh { for bx in 0..<bw { let i = by*bw+bx; let t = top[i]*gain[bx]; is0[i] = abs(t-P) < 30 && low[i]*gain[bx] > P-62 } }
  var seen = [Bool](repeating: false, count: bw*bh), keep = seen
  for s in 0..<bw*bh where is0[s] && !seen[s] { var q = [s], at = 0; seen[s] = true
    while at < q.count { let i = q[at]; at += 1; let x = i%bw, y = i/bw; for (dx,dy) in [(1,0),(-1,0),(0,1),(0,-1)] { let u = x+dx, v = y+dy; if u >= 0 && u < bw && v >= 0 && v < bh && is0[v*bw+u] && !seen[v*bw+u] { seen[v*bw+u] = true; q.append(v*bw+u) } } }
    if q.count*100 > 4*bw*bh { for i in q { keep[i] = true } } }
  // Ink and paper apart: what lies near no ink is white; letters get solid strokes and even edges, no grain.
  let w = g.w; var mask = [Bool](repeating: false, count: w*g.h), tone = [UInt8](repeating: 0, count: w*g.h), ink = mask
  var v = o.p; for y in 0..<g.h { for x in 0..<w { let f = min(Float(bw-1), max(0, (Float(x)+0.5)/Float(n)-0.5)); let i = Int(f), j = min(bw-1, i+1); let k = gain[i]+(gain[j]-gain[i])*(f-Float(i)); if k > 1.02 { v[y*w+x] = P-(P-v[y*w+x])*min(2.2, 1+(k-1)*2.5) } } }
  for y in 0..<g.h { let by = min(bh-1, y/n); for x in 0..<w where keep[by*bw+min(bw-1, x/n)] { mask[y*w+x] = true } }
  for y in 1..<g.h-1 { for x in 1..<w-1 where v[y*w+x] < P-58 { let i = y*w+x; var c = 0; for q in [i-1,i+1,i-w,i+w,i-w-1,i-w+1,i+w-1,i+w+1] where v[q] < P-40 { c += 1 }; if c > 1 { for yy in y-1...y+1 { for xx in x-1...x+1 { ink[yy*w+xx] = true } } } } }
  // Full stops and the dots on the i are faint at this size: believed only close to solid ink.
  let solid = ink; var close = [Bool](repeating: false, count: w*g.h), run = close
  for y in 0..<g.h { var last = -99; for x in 0..<w { if solid[y*w+x] { last = x }; if x-last <= 5 { run[y*w+x] = true } }; last = w+99; for x in stride(from: w-1, through: 0, by: -1) { if solid[y*w+x] { last = x }; if last-x <= 5 { run[y*w+x] = true } } }
  for x in 0..<w { var last = -99; for y in 0..<g.h { if run[y*w+x] { last = y }; if y-last <= 3 { close[y*w+x] = true } }; last = g.h+99; for y in stride(from: g.h-1, through: 0, by: -1) { if run[y*w+x] { last = y }; if last-y <= 3 { close[y*w+x] = true } } }
  for y in 1..<g.h-1 { for x in 1..<w-1 where close[y*w+x] && v[y*w+x] < P-30 { for yy in y-1...y+1 { for xx in x-1...x+1 { ink[yy*w+xx] = true } } } }
  for y in 0..<g.h { for x in 0..<w { let i = y*w+x; if !mask[i] { continue }
    if !ink[i] || y == 0 || x == 0 || y == g.h-1 || x == w-1 { tone[i] = 3; continue }
    let m = (v[i-1]+v[i+1]+v[i-w]+v[i+w])/4, u = v[i]+0.9*(v[i]-m)
    let t = min(1, max(0, (u-70)/(P-24-70))); let z = 255*powf(t, 1.25)
    var b = 0; for k in 1..<4 where abs(lv[k]-z) < abs(lv[b]-z) { b = k }; tone[i] = UInt8(b) } }
  return (o, mask, tone) }
// The row where a screen can begin or end without cutting a line of text: the plainest one of a few.
func quiet(_ d: [UInt8], _ w: Int, _ h: Int, _ rows: [Int]) -> Int { var best = rows[0], cost = 1 << 40
  for r in rows { var c = 0; if r > 0 && r < h { for x in 0..<w where d[(r-1)*w+x] != d[r*w+x] || d[r*w+x] == 0 && d[(r-1)*w+x] == 0 { c += 1 } }; if c*10 < cost*9 { cost = c; best = r } }; return best }
func dither(_ g: Gray, _ mask: [Bool] = [], _ tone: [UInt8] = []) -> [UInt8] { var p = g.p; var o = [UInt8](repeating: 0, count: p.count); let w = g.w
  for y in 0..<g.h { for x in 0..<w { let i = y*w+x; if !mask.isEmpty && mask[i] { o[i] = tone[i]; continue }; let v = p[i]; var b = 0; for k in 1..<4 where abs(lv[k]-v) < abs(lv[b]-v) { b = k }
    o[i] = UInt8(b); let e = min(64, max(-64, v-lv[b])); if x+1 < w { p[i+1] += e*7/16 }
    if y+1 < g.h { if x > 0 { p[i+w-1] += e*3/16 }; p[i+w] += e*5/16; if x+1 < w { p[i+w+1] += e/16 } } } }; return o }
// A screen of the given size with rows [from, from+h) of a picture put in its middle.
func screen(_ px: [UInt8], _ w: Int, _ h: Int, _ from: Int, _ sw: Int, _ sh: Int) -> [UInt8] {
  let n = min(sh, h-from); var edge = 0; for y in 0..<h { edge += Int(px[y*w]) + Int(px[y*w+w-1]) }
  var o = [UInt8](repeating: edge > 3*h ? 3 : 0, count: sw*sh); let ox = (sw-w)/2, oy = (sh-n)/2
  for y in 0..<n { for x in 0..<w { o[(oy+y)*sw+ox+x] = px[(from+y)*w+x] } }; return o }
func pack(_ s: [UInt8], _ w: Int, _ h: Int) -> Data { let cb = h/8; var d = [UInt8](repeating: 0, count: w*cb*2)
  for x in 0..<w { for y in 0..<h { let v = code[Int(s[y*w+x])]; let at = (w-1-x)*cb + y/8, bit = UInt8(0x80 >> (y%8)); if v & 2 != 0 { d[at] |= bit }; if v & 1 != 0 { d[w*cb+at] |= bit } } }
  var o = Data(); func p<T>(_ v: T) { withUnsafeBytes(of: v) { o.append(contentsOf: $0) } }
  p(UInt32(0x00485458).littleEndian); p(UInt16(w)); p(UInt16(h)); o.append(0); o.append(0); p(UInt32(d.count)); p(UInt64(0)); o.append(contentsOf: d); return o }
func png(_ s: [UInt8], _ w: Int, _ h: Int, _ f: String) { var d = s.map{UInt8(lv[Int($0)])}; let c = CGContext(data: &d, width: w, height: h, bitsPerComponent: 8, bytesPerRow: w, space: CGColorSpaceCreateDeviceGray(), bitmapInfo: 0)!
  let t = CGImageDestinationCreateWithURL(URL(fileURLWithPath: f) as CFURL, "public.png" as CFString, 1, nil)!; CGImageDestinationAddImage(t, c.makeImage()!, nil); CGImageDestinationFinalize(t) }
// --- The words of a page, set again: cut out of the scan and laid across the whole screen, black on white.
struct Line { var x0, y0, x1, y1: Double; var n: Int; var hyphen: Int }   // hyphen: 1 stays, 2 goes when the lines are joined
struct Word { var x0, x1: Int }
let CHAR = Double(ProcessInfo.processInfo.environment["CHAR"] ?? "12.5")!   // the width of a letter on the screen
func middle(_ v: [Double]) -> Double { let s = v.sorted(); return s.isEmpty ? 0 : s[s.count/2] }
nonisolated(unsafe) var strays = 0   // only for the report; may miss a few when threads meet
func textScreens(_ im: CGImage, _ blocks: [[Line]]) -> [[UInt8]] {
  let pw = Double(im.width), ph = Double(im.height); let side = 14, top = 10
  var out: [[Float]] = [], cv = [Float](repeating: 255, count: W*H), y = Double(top), used = false
  func next() { if used { out.append(cv) }; cv = [Float](repeating: 255, count: W*H); y = Double(top); used = false }
  for given in blocks { var lines = given
    let adv = middle(lines.filter{$0.n > 7}.map{($0.x1-$0.x0)*pw/Double($0.n)}); if adv < 3 { continue }
    let k = min(2.4, CHAR/adv), a = adv*k
    let left = lines.map{$0.x0}.min()!, right = lines.map{$0.x1}.max()!
    let crop = CGRect(x: max(0, left*pw-14), y: max(0, lines[0].y0*ph-14), width: 0, height: 0)
    let cr = CGRect(x: crop.minX, y: crop.minY, width: min(pw, right*pw+16)-crop.minX, height: min(ph, lines.last!.y1*ph+14)-crop.minY).integral
    let w = Int(Double(cr.width)*k), h = Int(Double(cr.height)*k); var g = draw(im, cr, w, h)
    // Paper and ink; white on black is turned round.
    var bins = [Int](repeating: 0, count: 32); for v in g.p { bins[min(31, Int(v/8))] += 1 }
    let paper = Float(bins.indices.max{bins[$0] < bins[$1]}!*8+4); let dark = paper < 118
    if dark { for i in 0..<g.p.count { g.p[i] = 255-g.p[i] } }
    let pap = dark ? 255-paper : paper; let s = stride(from: 0, to: g.p.count, by: 5).map{g.p[$0]}.sorted(); let ink = s[s.count/50]
    if pap - ink < 50 { continue }
    var q = g; for yy in 1..<h-1 { for x in 1..<w-1 { let i = yy*w+x; let m = (g.p[i-1]+g.p[i+1]+g.p[i-w]+g.p[i+w])/4; q.p[i] = g.p[i] + 0.8*(g.p[i]-m) } }
    let lo = ink + (pap-ink)*0.12, hi = pap - (pap-ink)*0.16
    for i in 0..<q.p.count { q.p[i] = 255*min(1, max(0, (q.p[i]-lo)/(hi-lo))) }
    var yc = lines.map{(($0.y0+$0.y1)/2*ph-Double(cr.minY))*k}
    var steps: [Double] = []; for i in 1..<max(1, yc.count) { steps.append(yc[i]-yc[i-1]) }
    let tall = middle(lines.map{($0.y1-$0.y0)*ph*k})
    let close = steps.filter{$0 > tall*0.8 && $0 < tall*2.0}; let pitch = close.isEmpty ? tall*1.35 : middle(close)
    // Rows the text reader passed over, mostly those with a black bar in them.
    var at = yc.count-1; while at > 0 { let n = Int(((yc[at]-yc[at-1])/pitch).rounded())
      if n > 1 && n < 5 { for j in stride(from: n-1, to: 0, by: -1) { let c = yc[at-1]+(yc[at]-yc[at-1])*Double(j)/Double(n); var ink = 0
        for yy in max(0, Int(c-0.25*pitch))..<min(h, Int(c+0.25*pitch)) { for x in 0..<w where q.p[yy*w+x] < 140 { ink += 1 } }
        if Double(ink) > 0.25*a*pitch { lines.insert(Line(x0: left, y0: 0, x1: right, y1: 0, n: 0, hyphen: 0), at: at); yc.insert(c, at: at) } } }
      at -= 1 }
    // Lines that end together but do not start together: a caption set against its right side.
    func spread(_ v: [Double]) -> Double { let m = middle(v); return v.isEmpty ? 0 : v.map{abs($0-m)}.reduce(0,+)/Double(v.count) }
    let own = lines.filter{$0.n > 0}; let toRight = own.count > 1 && spread(own.map{$0.x1})*3 < spread(own.map{$0.x0})
    // Ink per column and row of every line, its words and its baseline.
    var cols: [[Int]] = [], tilt: [Double] = []
    var words: [[Word]] = [], base: [Int] = [], gaps: [Double] = []; var runs: [[Word]] = []
    for c in yc { let a0 = max(0, Int(c-0.5*pitch)), a1 = min(h, Int(c+0.5*pitch)); var col = [Int](repeating: 0, count: w)
      for yy in a0..<max(a0, a1) { for x in 0..<w where q.p[yy*w+x] < 140 { col[x] += 1 } }
      var r: [Word] = []; var x = 0
      while x < w { if col[x] == 0 { x += 1; continue }; var e = x; while e < w && col[e] > 0 { e += 1 }; if let l = r.last { gaps.append(Double(x-l.x1)/a) }; r.append(Word(x0: x, x1: e)); x = e }
      runs.append(r); cols.append(col)
      // How much the line climbs or falls: the lowest ink of its left and right parts, compared.
      func foot(_ x0: Int, _ x1: Int) -> Int? { var row = [Int](repeating: 0, count: h+4); for yy in a0..<max(a0, a1) { for x in x0..<x1 where q.p[yy*w+x] < 140 && Double(col[x]) < 0.72*pitch { row[yy] += 1 } }
        var best = 5, at: Int? = nil; for yy in max(2, Int(c))..<max(3, min(h-1, Int(c+0.5*pitch))) { let d = row[yy-1]+row[yy]-row[yy+1]-row[yy+2]; if d > best { best = d; at = yy } }; return at }
      if let f = r.first, let l = r.last, Double(l.x1-f.x0) > 20*a { let third = (l.x1-f.x0)/3; if let p = foot(f.x0, f.x0+third), let t = foot(l.x1-third, l.x1), abs(p-t) < Int(0.3*pitch) { tilt.append(Double(t-p)/Double(2*third)) } }
      var row = [Int](repeating: 0, count: h+4)
      for yy in a0..<max(a0, a1) { for x in 0..<w where q.p[yy*w+x] < 140 && Double(col[x]) < 0.72*pitch { row[yy] += 1 } }
      var best = 0, at = Int(c+0.25*pitch); for yy in max(2, Int(c))..<max(3, min(h-1, Int(c+0.5*pitch))) { let d = row[yy-1]+row[yy]-row[yy+1]-row[yy+2]; if d > best { best = d; at = yy } }
      base.append(at) }
    var cut = 0.45, most = -1.0; let some = gaps.filter{$0 < 2.2}
    for t in stride(from: 0.3, to: 1.1, by: 0.05) { let lo = some.filter{$0 < t}, hi = some.filter{$0 >= t}; if lo.count < 3 || hi.count < 3 { continue }
      let ml = lo.reduce(0,+)/Double(lo.count), mh = hi.reduce(0,+)/Double(hi.count); let v = Double(lo.count)*Double(hi.count)*(mh-ml)*(mh-ml); if v > most { most = v; cut = t } }
    let wide = middle(some.filter{$0 >= cut})
    for r in runs { var o: [Word] = []; for u in r { if let l = o.last, Double(u.x0-l.x1)/a < cut { o[o.count-1].x1 = u.x1 } else { o.append(u) } }; words.append(o.filter{$0.x1-$0.x0 > 1}) }
    // The hyphen of a word that was only split for the line: the last, short piece of ink.
    for i in words.indices where lines[i].hyphen == 2 && !words[i].isEmpty { let u = words[i].count-1; var e = words[i][u].x1; let stop = max(words[i][u].x0+Int(a), e-Int(1.2*a))
      while e > stop && Double(cols[i][e-1]) <= 0.17*pitch { e -= 1 }; words[i][u].x1 = e }
    // A letter of the next column that got into the crop: narrow, apart, and outside the line as the text reader saw it.
    for i in words.indices where lines[i].n > 0 { let far = 1.3*(wide > 0 ? wide : 0.8)*a
      let l0 = (lines[i].x0*pw-Double(cr.minX))*k, l1 = (lines[i].x1*pw-Double(cr.minX))*k
      while words[i].count > 1, let l = words[i].last, Double(l.x1-l.x0) < 1.4*a, Double(l.x0) > l1-0.2*a, Double(l.x0-words[i][words[i].count-2].x1) > far { words[i].removeLast(); strays += 1 }
      while words[i].count > 1, let f = words[i].first, Double(f.x1-f.x0) < 1.4*a, Double(f.x1) < l0+0.2*a, Double(words[i][1].x0-f.x1) > far { words[i].removeFirst(); strays += 1 } }
    let slope = tilt.count > 2 ? middle(tilt) : 0, half = Double(w)/2
    // A baseline that jumps out of its row comes from its neighbours.
    let off = middle(zip(base, yc).map{Double($0)-$1}); for i in base.indices where abs(Double(base[i])-yc[i]-off) > 0.16*pitch { base[i] = Int(yc[i]+off) }
    let space = max(3, (wide > 0 ? wide : 0.8)*a), ends = words.compactMap{$0.last?.x1}.sorted(), starts = words.compactMap{$0.first?.x0}.sorted()
    // Where most lines start and end; a speck beside the column must not move it.
    let edge = Double(ends.isEmpty ? w : ends[Int(0.85*Double(ends.count-1)+0.5)]), start = Double(starts.isEmpty ? 0 : starts[(starts.count-1)/2])
    let up = Int(0.74*pitch), down = Int(0.28*pitch)
    if used { y += pitch*0.8 }; if y + 2.5*pitch > Double(H-top) { next() }
    var x = Double(side), open = false
    for (i, line) in words.enumerated() { guard let f = line.first else { continue }
      if open, let l = words[..<i].last(where: {!$0.isEmpty})?.last {
        let indent = Double(f.x0)-start
        if yc[i]-yc[i-1] > 1.5*pitch { y += pitch*1.5; x = Double(side) }
        else if toRight { x += lines[i-1].hyphen > 0 ? 0.12*a : space }
        else if lines[i-1].hyphen == 2 { x += 0.12*a }
        else if indent > 1.4*a && indent < 8*a { y += pitch; x = Double(side)+2*a }
        else if edge-Double(l.x1) > Double(f.x1-f.x0)+space+3*a { y += pitch; x = Double(side) }
        else { x += lines[i-1].hyphen > 0 ? 0.12*a : space } }
      for (j, u) in line.enumerated() { let len = Double(u.x1-u.x0)
        if j > 0 { x += min(2.2*space, Double(u.x0-line[j-1].x1)) }
        // Both halves of a word that was split for the old line stay together on the new one.
        var need = len; if j == line.count-1 && lines[i].hyphen == 2 && i+1 < words.count && yc[i+1]-yc[i] <= 1.5*pitch, let n = words[i+1].first {
          let both = len + 0.12*a + Double(n.x1-n.x0); if both < 0.7*Double(W-2*side) { need = both } }
        if x + need > Double(W-side) && x > Double(side)+1 { y += pitch; x = Double(side) }
        if y + pitch > Double(H-top)+0.1*pitch { let keep = x; next(); x = keep }
        let ox = Int(x.rounded()), oy = Int(y), shift = Int((slope*(Double(u.x0+u.x1)/2-half)).rounded())
        for r in 0..<(up+down) { let sy = base[i]+shift-up+r, dy = oy+r; if sy < 0 || sy >= h || dy >= H { continue }
          for c in 0..<(u.x1-u.x0+2) { let sx = u.x0-1+c, dx = ox-1+c; if sx < 0 || sx >= w || dx < 0 || dx >= W { continue }; cv[dy*W+dx] = min(cv[dy*W+dx], q.p[sy*w+sx]) } }
        x += len; used = true; open = true } }
    y += pitch }
  next()
  return out.map{ s in s.map{ v in var b = 0; for k in 1..<4 where abs(lv[k]-v) < abs(lv[b]-v) { b = k }; return UInt8(b) } } }
var pages: [(Int, String)] = [], marks: [(Int, String)] = [], blocks: [Int: [[Line]]] = [:]
for l in try! String(contentsOfFile: a[2], encoding: .utf8).split(separator: "\n") { let f = l.split(separator: "\t").map(String.init)
  if f[0] == "#c" { marks.append((Int(f[1])!, f[2])) }
  else if f[0] == "#b" { blocks[Int(f[1])!, default: []].append(f[2].split(separator: ";").map{ let v = $0.split(separator: ",").map{Double($0)!}; return Line(x0: v[0], y0: v[1], x1: v[2], y1: v[3], n: Int(v[4]), hyphen: Int(v[5])) }) }
  else { pages.append((Int(f[0])!, f[1])) } }
var made = [[Data]](repeating: [], count: pages.count); let lock = NSLock(); let preview: String? = a.count > 4 ? a[4] : nil
DispatchQueue.concurrentPerform(iterations: 6) { t in var i = t; while i < pages.count { autoreleasepool {
  let (n, kind) = pages[i], wide = kind == "wide"; let im = load(dir + String(format: "/page-%03d.jpeg", n)); let c = trim(im); var out: [[UInt8]] = []
  if wide { let h = Int((800*c.height/c.width).rounded()); let (clean, mask, tone) = paper(draw(im, c, W, h)); let d = dither(finish(clean, sharp: 0.9), mask, tone)
    if h <= H+12 { out = [screen(d, W, h, max(0, (h-H)/2), W, H)] } else {
      let e = quiet(d, W, h, Array(H...min(h, H+14))), t = quiet(d, W, h, Array(stride(from: h-H, through: max(1, h-H-14), by: -1)))
      out = [screen(d, W, h, e-H, W, H), screen(d, W, h, t, W, H)] } }
  else { var w = Int((480*c.width/c.height).rounded()), h = H; if w > W { w = W; h = Int((800*c.height/c.width).rounded()) }; out = [screen(dither(finish(draw(im, c, w, h), sharp: 0.5)), w, h, 0, W, H)] }
  if kind == "read" { out += textScreens(im, blocks[n] ?? []) }
  if let p = preview { for (k,s) in out.enumerated() { png(s, W, H, p + String(format: "/p%03d-%d.png", n, k)) } }
  let d = out.map{pack($0, W, H)}; lock.lock(); made[i] = d; lock.unlock() }; i += 6 } }
// The upright cover for the shelf: the title page, across the middle of a black sheet.
let im = load(dir + "/page-002.jpeg"); let cw = CGFloat(im.width), ch = CGFloat(im.height); let crop = CGRect(x: cw*0.10, y: ch*0.15, width: cw*0.82, height: ch*0.62).integral
let cvh = Int(480*crop.height/crop.width); let cv = screen(dither(finish(draw(im, crop, 480, cvh), sharp: 0.3)), 480, cvh, 0, 480, 800)
if let p = preview { png(cv, 480, 800, p + "/cover.png") }
var all = [pack(cv, 480, 800)], first: [Int: Int] = [:]
for (i,(n,_)) in pages.enumerated() { first[n] = all.count + 1; all += made[i] }   // counted from 1
var o = Data(); func put<T>(_ v: T) { withUnsafeBytes(of: v) { o.append(contentsOf: $0) } }
func text(_ s: String, _ n: Int) { var b = Array(s.utf8.prefix(n-1)); b += [UInt8](repeating: 0, count: n-b.count); o.append(contentsOf: b) }
let chapters = marks.filter{first[$0.0] != nil}; let table = 0xF8 + 96*chapters.count, data = table + 16*all.count
put(UInt32(0x48435458)); o.append(1); o.append(0); put(UInt16(all.count)); o.append(0); o.append(1); o.append(0); o.append(chapters.isEmpty ? 0 : 1); put(UInt32(1))
put(UInt64(0x38)); put(UInt64(table)); put(UInt64(data)); put(UInt64(0)); put(UInt64(0xF8)); text("The Art and Making of Control", 128); text("Future Press", 64)
for (i,c) in chapters.enumerated() { text(c.1, 80); put(UInt16(first[c.0]!)); put(UInt16(i+1 < chapters.count ? first[chapters[i+1].0]!-1 : all.count)); o.append(contentsOf: [UInt8](repeating: 0, count: 12)) }
var at = UInt64(data); for (i,p) in all.enumerated() { put(at); put(UInt32(p.count)); put(UInt16(i == 0 ? 480 : W)); put(UInt16(i == 0 ? 800 : H)); at += UInt64(p.count) }
precondition(o.count == data); for p in all { o.append(p) }
try! o.write(to: URL(fileURLWithPath: a[3])); print(pages.count, "pages,", all.count, "screens,", chapters.count, "chapters,", o.count/1_000_000, "MB,", strays, "strays cut")
