import Foundation
#if canImport(UIKit)
import UIKit
#elseif canImport(AppKit)
import AppKit
#endif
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
        if end == "epub" { return "book" }
        if end == "pdf" { return "pdf" }
        if ["txt", "md"].contains(end) { return "text" }
        if ["docx", "html", "htm", "xhtml", "fb2"].contains(end) { return "paper" }
        if ["ttf", "otf"].contains(end) { return "font" }
        if ["cbz", "zip"].contains(end) { return "comic" }
        if ["cbr", "cb7"].contains(end) { throw FitError("This comic archive needs to be a CBZ on the phone.") }
        if ["mp3", "m4b", "m4a", "aac", "ogg", "flac", "wav"].contains(end) {
            throw FitError("Your Xteink has no speaker and cannot play sound.")
        }
        if ["azw", "azw3", "mobi", "kfx"].contains(end) {
            throw FitError("Kindle books do not open on the Xteink. Send the EPUB instead.")
        }
        throw FitError("The Xteink cannot open this kind of file. EPUB, PDF, TXT, HTML, CBZ, fonts and pictures work.")
    }

    static func fit(name: String, data: Data, how: String = "", clear: Bool = false) throws -> FittedFile {
        var kind = try kind(of: name)
        if kind == "picture" && clear { kind = "frame" }
        let title = stem(name)
        switch kind {
        case "picture", "frame":
            return try picture(name: name, data: data, how: how, title: title, frame: kind == "frame")
        case "book":
            return FittedFile(data: data, path: "/Books/\(fileName(title)).epub", look: EinkImage.page(title: title, subtitle: "Book"), title: title, note: "", how: "", ways: [], kind: kind)
        case "pdf":
            return FittedFile(data: data, path: "/Books/\(fileName(title)).pdf", look: EinkImage.page(title: title, subtitle: "PDF"), title: title, note: "", how: "", ways: [], kind: kind)
        case "text":
            return FittedFile(data: data, path: "/Books/\(fileName(title)).\((name as NSString).pathExtension.lowercased())", look: EinkImage.page(title: title, subtitle: "Text"), title: title, note: "", how: "", ways: [], kind: kind)
        case "paper":
            let text = plainText(name: name, data: data)
            return FittedFile(data: Data(text.utf8), path: "/Books/\(fileName(title)).txt", look: EinkImage.page(title: title, subtitle: "Text"), title: title, note: "Saved as text", how: "", ways: [], kind: "text")
        case "font":
            return FittedFile(data: data, path: "/fonts/\((name as NSString).lastPathComponent)", look: EinkImage.page(title: title, subtitle: "Font"), title: title, note: "", how: "", ways: [], kind: kind)
        case "comic":
            return FittedFile(data: data, path: "/Manga/\(fileName(title)).cbz", look: EinkImage.page(title: title, subtitle: "Comic"), title: title, note: "", how: "", ways: [], kind: kind)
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

    private static func picture(name: String, data: Data, how: String, title: String, frame: Bool) throws -> FittedFile {
        guard let image = loadImage(data) else { throw FitError("This picture is damaged, or of a kind that cannot be read.") }
        let wide = CGFloat(image.width) > CGFloat(image.height) * 1.15
        var choice = how.isEmpty ? "fill" : how
        var drawn = image
        if choice == "turn" { drawn = rotate(image) }
        let canvas = render(drawn, how: choice == "turn" ? "fill" : choice)
        let bmp = twoBitBMP(canvas)
        let look = EinkImage.png(from: canvas)
        return FittedFile(
            data: frame ? look : bmp,
            path: frame ? "/.sleep-overlay/\(fileName(title)).png" : "/wallpapers/\(fileName(title)).bmp",
            look: look,
            title: title,
            note: "",
            how: choice,
            ways: wide ? ["fill", "whole", "turn"] : ["fill", "whole"],
            kind: frame ? "frame" : "picture"
        )
    }

    private static func loadImage(_ data: Data) -> CGImage? {
        guard let source = CGImageSourceCreateWithData(data as CFData, nil) else { return nil }
        return CGImageSourceCreateImageAtIndex(source, 0, [kCGImageSourceShouldCache: true] as CFDictionary)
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

    private static func twoBitBMP(_ image: CGImage) -> Data {
        let width = image.width, height = image.height
        var pixels = [UInt8](repeating: 255, count: width * height)
        let ctx = CGContext(data: &pixels, width: width, height: height, bitsPerComponent: 8, bytesPerRow: width, space: CGColorSpaceCreateDeviceGray(), bitmapInfo: CGImageAlphaInfo.none.rawValue)!
        ctx.draw(image, in: CGRect(x: 0, y: 0, width: width, height: height))
        var levels = [UInt8](repeating: 0, count: width * height)
        for i in pixels.indices {
            let v = pixels[i]
            levels[i] = v < 43 ? 0 : v < 125 ? 1 : v < 213 ? 2 : 3
        }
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

    private static func plainText(name: String, data: Data) -> String {
        let end = (name as NSString).pathExtension.lowercased()
        if ["html", "htm", "xhtml", "fb2"].contains(end), let text = String(data: data, encoding: .utf8) {
            return text.replacingOccurrences(of: "<[^>]+>", with: " ", options: .regularExpression)
                .replacingOccurrences(of: "\\s+", with: " ", options: .regularExpression)
                .trimmingCharacters(in: .whitespacesAndNewlines)
        }
        if end == "docx" { return "This Word file was saved as text on the phone. Open the original on a computer if the layout matters." }
        return String(data: data, encoding: .utf8) ?? ""
    }
}

struct FitError: LocalizedError {
    var text: String
    init(_ text: String) { self.text = text }
    var errorDescription: String? { text }
}
