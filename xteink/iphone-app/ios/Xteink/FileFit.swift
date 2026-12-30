import Foundation
#if canImport(UIKit)
import UIKit
#elseif canImport(AppKit)
import AppKit
#endif
import CoreText
import ImageIO
import UniformTypeIdentifiers

struct FittedFile {
    var data: Data
    var path: String
    var look: Data
    var title: String
    var note: String
    var how: String
    var ways: [String]
    var kind: String
}

enum FileFit {
    static let pictures = ["jpg", "jpeg", "png", "webp", "gif", "bmp", "heic", "heif", "tif", "tiff"]

    static func kind(of name: String) throws -> String {
        let end = (name as NSString).pathExtension.lowercased()
        if pictures.contains(end) { return "picture" }
        if BookMaker.types.contains(end) || name.lowercased().hasSuffix(".fb2.zip") { return "book" }
        if ["ttf", "otf"].contains(end) { return "font" }
        if ["cbz", "zip"].contains(end) { return "comic" }
        if ["cbr", "cb7"].contains(end) { throw FitError("This comic archive needs to be a CBZ on the phone.") }
        if ["mp3", "m4b", "m4a", "aac", "ogg", "flac", "wav"].contains(end) {
            throw FitError("Your Xteink has no speaker and cannot play sound.")
        }
        if end == "kfx" { throw FitError("This kind of Kindle file is locked to Kindle. Look for the EPUB of this book.") }
        if ["doc", "pages"].contains(end) { throw FitError("Save this one as Word (.docx), PDF or EPUB first, then send that.") }
        throw FitError("This kind of file cannot be read. EPUB, PDF, Word, Kindle, web pages, text, FB2, CBZ, fonts and pictures work.")
    }

    static func fit(name: String, data: Data, how: String = "", clear: Bool = false, plain: Bool = false) throws -> FittedFile {
        var kind = try kind(of: name)
        if kind == "picture" && clear { kind = "frame" }
        let title = stem(name)
        switch kind {
        case "picture", "frame":
            return try picture(name: name, data: data, how: how, title: title, frame: kind == "frame", plain: plain)
        case "book":
            let book = try BookMaker.make(name: name.lowercased().hasSuffix(".fb2.zip") ? String(name.dropLast(4)) : name, data: data)
            // The author keeps two books of the same name apart.
            let file = fileName(book.author.isEmpty || book.author.count > 40 ? book.title : "\(book.title.prefix(60)) - \(book.author)")
            let path = book.comic ? "/Manga/\(file).cbz" : "/Books/\(file).epub"
            return FittedFile(data: book.data, path: path, look: book.cover ?? EinkImage.page(title: book.title, subtitle: ""), title: book.title, note: book.note, how: "", ways: [], kind: "book")
        case "font":
            return try font(name: name, data: data)
        case "comic":
            let comic = try Comic.refit(data)
            return FittedFile(data: comic.data, path: "/Manga/\(fileName(title)).cbz", look: comic.first, title: title, note: "", how: "", ways: [], kind: kind)
        default:
            throw FitError("The Xteink cannot open this kind of file.")
        }
    }

    static func stem(_ name: String) -> String {
        let base = ((name as NSString).deletingPathExtension)
        let cleaned = base.replacingOccurrences(of: "[_\\s]+", with: " ", options: .regularExpression).trimmingCharacters(in: .whitespaces)
        return cleaned.isEmpty ? "Untitled" : cleaned
    }

    static func fileName(_ title: String) -> String {
        let cleaned = title.replacingOccurrences(of: "[<>:\"/\\\\|?*\\x00-\\x1f]+", with: " ", options: .regularExpression)
            .replacingOccurrences(of: "\\s+", with: " ", options: .regularExpression)
            .trimmingCharacters(in: CharacterSet(charactersIn: " ."))
        return String((cleaned.isEmpty ? "Untitled" : cleaned).prefix(80))
    }

    /// The reader looks for its typefaces in a folder of their own.
    private static func font(name: String, data: Data) throws -> FittedFile {
        guard data.count <= 8 << 20 else { throw FitError("This font is larger than 8 MB. The Xteink has no room for that.") }
        guard let one = (CTFontManagerCreateFontDescriptorsFromData(data as CFData) as? [CTFontDescriptor])?.first else { throw FitError("This font is damaged, or not a real TTF or OTF.") }
        let family = CTFontDescriptorCopyAttribute(one, kCTFontFamilyNameAttribute) as? String ?? stem(name)
        let style = CTFontDescriptorCopyAttribute(one, kCTFontStyleNameAttribute) as? String ?? "Regular"
        func clean(_ text: String) -> String { text.replacingOccurrences(of: "[^A-Za-z0-9_-]+", with: "", options: .regularExpression) }
        let short = clean(family).isEmpty ? "Font" : clean(family), look = clean(style).isEmpty ? "Regular" : clean(style)
        return FittedFile(data: data, path: "/fonts/\(short)/\(short)-\(look).\((name as NSString).pathExtension.lowercased())", look: EinkImage.page(title: family, subtitle: style),
                          title: "\(family) \(style)", note: "Font. Choose it in Settings, Reader, Text Settings", how: "", ways: [], kind: "font")
    }

    /// `plain` is for drawings that were made for this screen: letters stay sharp. Photos get their greys mixed out of dots.
    private static func picture(name: String, data: Data, how: String, title: String, frame: Bool, plain: Bool) throws -> FittedFile {
        guard let image = loadImage(data) else { throw FitError("This picture is damaged, or of a kind that cannot be read.") }
        if frame { return try overlay(image, title: title) }
        let wide = CGFloat(image.width) > CGFloat(image.height) * 1.15
        let choice = how.isEmpty ? "fill" : how
        let canvas = render(choice == "turn" ? rotate(image) : image, how: choice == "turn" ? "fill" : choice)
        let levels = levels(canvas, plain: plain)
        return FittedFile(
            data: twoBitBMP(levels),
            path: "/wallpapers/\(fileName(title)).bmp",
            look: EinkImage.grayPNG(width: 480, height: 800, pixels: levels.map { [0, 85, 170, 255][Int($0)] }),
            title: title,
            note: "",
            how: choice,
            ways: wide ? ["fill", "whole", "turn"] : ["fill", "whole"],
            kind: "picture"
        )
    }

    /// Lies over the page that was open, so its see-through parts have to stay see-through.
    private static func overlay(_ image: CGImage, title: String) throws -> FittedFile {
        let width = 480, height = 800
        var pixels = [UInt8](repeating: 0, count: width * height * 4)
        let info = CGImageAlphaInfo.premultipliedLast.rawValue
        guard let ctx = CGContext(data: &pixels, width: width, height: height, bitsPerComponent: 8, bytesPerRow: width * 4, space: CGColorSpaceCreateDeviceRGB(), bitmapInfo: info) else { throw FitError("This picture is too large.") }
        let scale = min(CGFloat(width) / CGFloat(image.width), CGFloat(height) / CGFloat(image.height))
        let size = CGSize(width: CGFloat(image.width) * scale, height: CGFloat(image.height) * scale)
        ctx.interpolationQuality = .high
        ctx.draw(image, in: CGRect(x: (CGFloat(width) - size.width) / 2, y: (CGFloat(height) - size.height) / 2, width: size.width, height: size.height))
        var out = [UInt8](repeating: 0, count: pixels.count)
        for i in stride(from: 0, to: pixels.count, by: 4) where pixels[i + 3] >= 128 {
            let alpha = Double(pixels[i + 3]) / 255
            let grey = (0.299 * Double(pixels[i]) + 0.587 * Double(pixels[i + 1]) + 0.114 * Double(pixels[i + 2])) / alpha
            let level = UInt8(min(3, max(0, (grey / 85).rounded()))) * 85
            out[i] = level; out[i + 1] = level; out[i + 2] = level; out[i + 3] = 255
        }
        guard let to = CGContext(data: &out, width: width, height: height, bitsPerComponent: 8, bytesPerRow: width * 4, space: CGColorSpaceCreateDeviceRGB(), bitmapInfo: info), let made = to.makeImage() else { throw FitError("This picture is too large.") }
        let png = EinkImage.png(from: made)
        return FittedFile(data: png, path: "/.sleep-overlay/\(fileName(title)).png", look: png, title: title, note: "", how: "", ways: [], kind: "frame")
    }

    /// Upright, however the phone was held, and no larger than useful.
    private static func loadImage(_ data: Data) -> CGImage? {
        guard let source = CGImageSourceCreateWithData(data as CFData, nil) else { return nil }
        let size = BookMaker.pixels(source)
        let options: [CFString: Any] = [kCGImageSourceCreateThumbnailFromImageAlways: true, kCGImageSourceThumbnailMaxPixelSize: max(1, min(2400, max(size.0, size.1))),
                                        kCGImageSourceCreateThumbnailWithTransform: true]
        return CGImageSourceCreateThumbnailAtIndex(source, 0, options as CFDictionary)
    }

    private static func rotate(_ image: CGImage) -> CGImage {
        let width = image.height, height = image.width
        let color = CGColorSpaceCreateDeviceRGB()
        guard let ctx = CGContext(data: nil, width: width, height: height, bitsPerComponent: 8, bytesPerRow: 0, space: color, bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue) else { return image }
        ctx.translateBy(x: CGFloat(width) / 2, y: CGFloat(height) / 2)
        ctx.rotate(by: .pi / 2)
        ctx.draw(image, in: CGRect(x: -CGFloat(image.width) / 2, y: -CGFloat(image.height) / 2, width: CGFloat(image.width), height: CGFloat(image.height)))
        return ctx.makeImage() ?? image
    }

    private static func render(_ image: CGImage, how: String) -> CGImage {
        let width = 480, height = 800
        let color = CGColorSpaceCreateDeviceGray()
        let ctx = CGContext(data: nil, width: width, height: height, bitsPerComponent: 8, bytesPerRow: width, space: color, bitmapInfo: CGImageAlphaInfo.none.rawValue)!
        ctx.setFillColor(gray: 1, alpha: 1)
        ctx.fill(CGRect(x: 0, y: 0, width: width, height: height))
        let src = CGSize(width: image.width, height: image.height)
        let scale = how == "whole" ? min(CGFloat(width) / src.width, CGFloat(height) / src.height) : max(CGFloat(width) / src.width, CGFloat(height) / src.height)
        let draw = CGSize(width: src.width * scale, height: src.height * scale)
        let rect = CGRect(x: (CGFloat(width) - draw.width) / 2, y: (CGFloat(height) - draw.height) / 2, width: draw.width, height: draw.height)
        ctx.interpolationQuality = .high
        ctx.draw(image, in: rect)
        return ctx.makeImage()!
    }

    /// 0 black, 1 dark, 2 light, 3 white for every point, from the top.
    private static func levels(_ image: CGImage, plain: Bool) -> [UInt8] {
        let width = image.width, height = image.height
        var pixels = [UInt8](repeating: 255, count: width * height)
        let ctx = CGContext(data: &pixels, width: width, height: height, bitsPerComponent: 8, bytesPerRow: width, space: CGColorSpaceCreateDeviceGray(), bitmapInfo: CGImageAlphaInfo.none.rawValue)!
        ctx.draw(image, in: CGRect(x: 0, y: 0, width: width, height: height))
        if plain { return pixels.map { $0 < 43 ? 0 : $0 < 125 ? 1 : $0 < 213 ? 2 : 3 } }
        // The darkest and the lightest half percent become black and white.
        var counts = [Int](repeating: 0, count: 256)
        for v in pixels { counts[Int(v)] += 1 }
        let few = pixels.count / 200
        var low = 0, high = 255, sum = 0
        while low < 254 { sum += counts[low]; if sum > few { break }; low += 1 }
        sum = 0
        while high > low + 1 { sum += counts[high]; if sum > few { break }; high -= 1 }
        var tone = pixels.map { min(255, max(0, (Float($0) - Float(low)) * 255 / Float(high - low))) }
        // What the four greys of this screen look like. What a point is off by goes to its neighbours.
        let greys: [Float] = [0, 43, 125, 255]
        var out = [UInt8](repeating: 0, count: pixels.count)
        for y in 0..<height {
            for x in 0..<width {
                let i = y * width + x, v = tone[i]
                let level = v < 21.5 ? 0 : v < 84 ? 1 : v < 190 ? 2 : 3
                out[i] = UInt8(level)
                let off = v - greys[level]
                if x + 1 < width { tone[i + 1] += off * 7 / 16 }
                if y + 1 < height {
                    if x > 0 { tone[i + width - 1] += off * 3 / 16 }
                    tone[i + width] += off * 5 / 16
                    if x + 1 < width { tone[i + width + 1] += off / 16 }
                }
            }
        }
        return out
    }

    private static func twoBitBMP(_ levels: [UInt8]) -> Data {
        let width = 480, height = levels.count / 480
        let rowBytes = ((width + 15) / 16) * 4
        var rows = Data(count: rowBytes * height)
        rows.withUnsafeMutableBytes { raw in
            let out = raw.bindMemory(to: UInt8.self)
            for y in 0..<height {
                for x in stride(from: 0, to: width, by: 4) {
                    var packed: UInt8 = 0
                    for k in 0..<4 {
                        let level = x + k < width ? levels[y * width + x + k] : 0
                        packed |= level << (6 - 2 * k)
                    }
                    out[y * rowBytes + x / 4] = packed
                }
            }
        }
        var palette = Data()
        for grey: UInt8 in [0, 85, 170, 255] { palette.append(contentsOf: [grey, grey, grey, 0]) }
        var header = Data("BM".utf8)
        func append32(_ value: UInt32) { var v = value.littleEndian; withUnsafeBytes(of: &v) { header.append(contentsOf: $0) } }
        func append16(_ value: UInt16) { var v = value.littleEndian; withUnsafeBytes(of: &v) { header.append(contentsOf: $0) } }
        append32(UInt32(70 + rows.count))
        append32(0)
        append32(70)
        append32(40)
        append32(UInt32(width))
        var neg = Int32(-height).littleEndian
        withUnsafeBytes(of: &neg) { header.append(contentsOf: $0) }
        append16(1)
        append16(2)
        append32(0)
        append32(UInt32(rows.count))
        append32(2835)
        append32(2835)
        append32(4)
        append32(4)
        return header + palette + rows
    }
}

struct FitError: LocalizedError {
    var text: String
    init(_ text: String) { self.text = text }
    var errorDescription: String? { text }
}
