import Foundation
import Vision
import ImageIO
let a = CommandLine.arguments; let dir = a[1]
let files = try! FileManager.default.contentsOfDirectory(atPath: dir).filter{$0.hasPrefix("page-")}.sorted()
var out = [String](repeating: "", count: files.count); let lock = NSLock()
DispatchQueue.concurrentPerform(iterations: 4) { t in
  var i = t; while i < files.count { autoreleasepool {
    let s = CGImageSourceCreateWithURL(URL(fileURLWithPath: dir+"/"+files[i]) as CFURL, nil)!; let im = CGImageSourceCreateImageAtIndex(s,0,nil)!
    let r = VNRecognizeTextRequest(); r.recognitionLevel = .fast; r.usesCPUOnly = true; r.usesLanguageCorrection = false; r.recognitionLanguages = ["en-US"]
    try! VNImageRequestHandler(cgImage: im).perform([r])
    var l = files[i]; for o in r.results ?? [] { guard let c = o.topCandidates(1).first else { continue }; let b = o.boundingBox
      l += String(format: "\t%.4f,%.4f,%.4f,%.4f,", b.minX, 1-b.maxY, b.width, b.height) + c.string.replacingOccurrences(of: "\t", with: " ") }
    lock.lock(); out[i] = l; lock.unlock() }; i += 4 } }
try! (out.joined(separator: "\n")+"\n").write(toFile: a[2], atomically: true, encoding: .utf8)
