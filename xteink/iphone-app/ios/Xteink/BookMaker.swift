import Foundation
import ImageIO
import NaturalLanguage
import PDFKit
import CoreGraphics
import CoreText
import CryptoKit
import UniformTypeIdentifiers
#if canImport(UIKit)
import UIKit
#elseif canImport(AppKit)
import AppKit
#endif

/// Makes one kind of book out of all the others: an EPUB with pictures the reader draws quickly and sharply.
enum BookMaker {
    struct Book {
        var data: Data
        var title: String
        var author = ""
        var note = ""
        var cover: Data?
        var comic = false
    }

    enum Kind: Equatable { case heading(Int), text, item, quote, code, rule, picture(String) }
    struct Block { var kind: Kind; var html = "" }

    struct Draft {
        var title = ""
        var author = ""
        var blocks: [Block] = []
        var pictures: [String: Data] = [:]
        var cover: Data?
    }

    static let types = ["epub", "pdf", "txt", "text", "md", "markdown", "html", "htm", "xhtml", "docx", "odt", "rtf", "fb2", "mobi", "azw", "azw3", "prc"]

    static func make(name: String, data: Data) throws -> Book {
        let end = (name as NSString).pathExtension.lowercased()
        let stem = FileFit.stem(name)
        var draft: Draft
        var note = "Made into an EPUB"
        switch end {
        case "epub": return try tidy(data, stem: stem)
        case "pdf":
            guard let pdf = PDFDocument(data: data) else { throw FitError("This PDF is damaged.") }
            if pdf.isLocked { throw FitError("This PDF needs a password. Save a copy without one and send that.") }
            guard let read = PDFText.read(pdf) else { return try scanned(pdf, stem: stem) }
            draft = read
            note = "Made into an EPUB. Text only, without the PDF's pictures"
        case "docx": draft = try OfficeText.word(data)
        case "odt": draft = try OfficeText.openDocument(data)
        case "fb2": draft = try FictionText.read(data)
        case "rtf": draft = try rich(data)
        case "mobi", "azw", "azw3", "prc": draft = try KindleText.read(data)
        case "html", "htm", "xhtml": draft = HTMLText.read(text(data))
        case "md", "markdown": draft = PlainText.markdown(text(data))
        default: draft = PlainText.read(text(data))
        }
        guard draft.blocks.contains(where: { !$0.html.isEmpty }) else { throw FitError("There is no text in this file.") }
        if draft.title.isEmpty { draft.title = stem }
        // Files from the internet are often called "Title{Last, First": that is no title, and no cover is found with it.
        if let brace = draft.title.firstIndex(of: "{"), brace != draft.title.startIndex {
            let by = draft.title[draft.title.index(after: brace)...].prefix { $0 != "}" }.split(separator: ",")
                .map { $0.trimmingCharacters(in: .whitespaces) }.filter { !$0.isEmpty }
            if draft.author.isEmpty { draft.author = by.count == 2 ? by[1] + " " + by[0] : by.joined(separator: ", ") }
            draft.title = draft.title[..<brace].trimmingCharacters(in: .whitespaces)
            // "[Jumper 1 - Jumper 1] Jumper": the series in front.
            if draft.title.hasPrefix("["), let end = draft.title.firstIndex(of: "]") {
                let rest = draft.title[draft.title.index(after: end)...].trimmingCharacters(in: .whitespaces)
                if !rest.isEmpty { draft.title = rest }
            }
        }
        PlainText.findChapters(&draft)
        let cover = draft.cover ?? cover(title: draft.title, author: draft.author)
        return Book(data: EpubFile.build(draft, cover: cover), title: draft.title, author: draft.author, note: note, cover: cover)
    }

    static func text(_ data: Data) -> String {
        if data.starts(with: [0xEF, 0xBB, 0xBF]) { return String(decoding: data.dropFirst(3), as: UTF8.self) }
        if data.starts(with: [0xFF, 0xFE]) || data.starts(with: [0xFE, 0xFF]) { return String(data: data, encoding: .utf16) ?? "" }
        if let text = String(data: data, encoding: .utf8) { return text }
        // Old files say their alphabet in the head, or not at all.
        let head = String(data: data.prefix(1500), encoding: .isoLatin1) ?? ""
        if let found = head.range(of: "(charset|encoding)=[\"']?[A-Za-z0-9_-]+", options: .regularExpression) {
            let label = head[found].split(separator: "=").last.map { $0.trimmingCharacters(in: CharacterSet(charactersIn: "\"'")) } ?? ""
            let encoding = CFStringConvertIANACharSetNameToEncoding(label as CFString)
            if encoding != kCFStringEncodingInvalidId,
               let text = String(data: data, encoding: String.Encoding(rawValue: CFStringConvertEncodingToNSStringEncoding(encoding))) { return text }
        }
        var guess: NSString?
        _ = NSString.stringEncoding(for: data, encodingOptions: [.allowLossyKey: false], convertedString: &guess, usedLossyConversion: nil)
        return (guess as String?) ?? String(data: data, encoding: .windowsCP1252) ?? String(decoding: data, as: UTF8.self)
    }

    static func escape(_ text: some StringProtocol) -> String {
        var out = ""
        out.reserveCapacity(text.utf8.count)
        for c in text.unicodeScalars {
            switch c {
            case "&": out += "&amp;"
            case "<": out += "&lt;"
            case ">": out += "&gt;"
            case "\"": out += "&quot;"
            case "\n", "\t", "\r": out.unicodeScalars.append(c)
            default: if c.value >= 32, c.value != 0xFFFE, c.value != 0xFFFF { out.unicodeScalars.append(c) }
            }
        }
        return out
    }

    // MARK: Pictures

    /// A grey JPEG no larger than the screen can show. The reader draws these fastest.
    static func jpeg(_ data: Data, most: Int = 800) -> Data? {
        guard let source = CGImageSourceCreateWithData(data as CFData, nil) else { return nil }
        let options: [CFString: Any] = [kCGImageSourceCreateThumbnailFromImageAlways: true, kCGImageSourceThumbnailMaxPixelSize: most,
                                        kCGImageSourceCreateThumbnailWithTransform: true]
        let size = pixels(source)
        let image = max(size.0, size.1) > most ? CGImageSourceCreateThumbnailAtIndex(source, 0, options as CFDictionary)
            : CGImageSourceCreateImageAtIndex(source, 0, nil)
        return image.flatMap { encode($0, UTType.jpeg) }
    }

    static func pixels(_ source: CGImageSource) -> (Int, Int) {
        let all = CGImageSourceCopyPropertiesAtIndex(source, 0, nil) as? [CFString: Any]
        return (all?[kCGImagePropertyPixelWidth] as? Int ?? 0, all?[kCGImagePropertyPixelHeight] as? Int ?? 0)
    }

    static func encode(_ image: CGImage, _ type: UTType) -> Data? {
        guard image.width > 0, image.height > 0,
              let ctx = CGContext(data: nil, width: image.width, height: image.height, bitsPerComponent: 8, bytesPerRow: 0,
                                  space: CGColorSpaceCreateDeviceGray(), bitmapInfo: CGImageAlphaInfo.none.rawValue) else { return nil }
        let all = CGRect(x: 0, y: 0, width: image.width, height: image.height)
        ctx.setFillColor(gray: 1, alpha: 1)
        ctx.fill(all)
        ctx.interpolationQuality = .high
        ctx.draw(image, in: all)
        let out = NSMutableData()
        guard let grey = ctx.makeImage(), let to = CGImageDestinationCreateWithData(out, type.identifier as CFString, 1, nil) else { return nil }
        CGImageDestinationAddImage(to, grey, [kCGImageDestinationLossyCompressionQuality: 0.8,
                                              kCGImagePropertyJFIFDictionary: [kCGImagePropertyJFIFIsProgressive: false]] as CFDictionary)
        return CGImageDestinationFinalize(to) ? out as Data : nil
    }

    /// For books that bring no cover: the title large enough to read on a small shelf.
    static func cover(title: String, author: String) -> Data? {
        let wide = 480, high = 800
        guard let ctx = CGContext(data: nil, width: wide, height: high, bitsPerComponent: 8, bytesPerRow: 0,
                                  space: CGColorSpaceCreateDeviceGray(), bitmapInfo: CGImageAlphaInfo.none.rawValue) else { return nil }
        ctx.setFillColor(gray: 0.95, alpha: 1)
        ctx.fill(CGRect(x: 0, y: 0, width: wide, height: high))
        func write(_ text: String, _ size: CGFloat, _ grey: CGFloat, _ box: CGRect) {
            var align = CTTextAlignment.left, breaking = CTLineBreakMode.byWordWrapping
            let settings = withUnsafePointer(to: &align) { a in withUnsafePointer(to: &breaking) { b in
                CTParagraphStyleCreate([CTParagraphStyleSetting(spec: .alignment, valueSize: MemoryLayout<CTTextAlignment>.size, value: a),
                                        CTParagraphStyleSetting(spec: .lineBreakMode, valueSize: MemoryLayout<CTLineBreakMode>.size, value: b)], 2)
            } }
            let string = NSAttributedString(string: text, attributes: [
                NSAttributedString.Key(kCTFontAttributeName as String): CTFontCreateWithName("Georgia" as CFString, size, nil),
                NSAttributedString.Key(kCTForegroundColorAttributeName as String): CGColor(gray: grey, alpha: 1),
                NSAttributedString.Key(kCTParagraphStyleAttributeName as String): settings])
            let setter = CTFramesetterCreateWithAttributedString(string)
            CTFrameDraw(CTFramesetterCreateFrame(setter, CFRange(location: 0, length: 0), CGPath(rect: box, transform: nil), nil), ctx)
        }
        let longest = title.split(separator: " ").map(\.count).max() ?? 1
        let size = min(84, max(34, min(700 / CGFloat(max(longest, 1)), 1500 / CGFloat(max(title.count, 1)) + 30)))
        write(title, size, 0.08, CGRect(x: 44, y: 230, width: 400, height: 500))
        ctx.setFillColor(gray: 0.2, alpha: 1)
        ctx.fill(CGRect(x: 44, y: 190, width: 60, height: 4))
        write(author, 32, 0.3, CGRect(x: 44, y: 50, width: 400, height: 120))
        return ctx.makeImage().flatMap { encode($0, .jpeg) }
    }

    private static func draw(_ page: PDFPage, high: CGFloat) -> CGImage? {
        let box = page.bounds(for: .cropBox)
        let turned = page.rotation % 180 != 0
        let size = turned ? CGSize(width: box.height, height: box.width) : box.size
        guard size.width > 1, size.height > 1 else { return nil }
        let scale = high / max(size.width, size.height)
        let width = Int(size.width * scale), height = Int(size.height * scale)
        guard width > 0, height > 0,
              let ctx = CGContext(data: nil, width: width, height: height, bitsPerComponent: 8, bytesPerRow: 0,
                                  space: CGColorSpaceCreateDeviceGray(), bitmapInfo: CGImageAlphaInfo.none.rawValue) else { return nil }
        ctx.setFillColor(gray: 1, alpha: 1)
        ctx.fill(CGRect(x: 0, y: 0, width: width, height: height))
        ctx.scaleBy(x: scale, y: scale)
        page.draw(with: .cropBox, to: ctx)
        return ctx.makeImage()
    }

    static func pagePicture(_ page: PDFPage, high: CGFloat) -> Data? { draw(page, high: high).flatMap { encode($0, .jpeg) } }

    /// A PDF of photographed pages has no text to take out, so the pages go across as a comic.
    private static func scanned(_ pdf: PDFDocument, stem: String) throws -> Book {
        var zip = ZipWriter()
        var made = 0
        for i in 0..<pdf.pageCount {
            autoreleasepool {
                if let page = pdf.page(at: i), let picture = pagePicture(page, high: 1200) {
                    zip.add(String(format: "%04d.jpg", i + 1), picture, pack: false)
                    made += 1
                }
            }
        }
        guard made > 0 else { throw FitError("This PDF has no pages that can be shown.") }
        return Book(data: zip.finish(), title: stem, note: "Scanned pages. It opens under Manga on the reader",
                    cover: pdf.page(at: 0).flatMap { pagePicture($0, high: 800) }, comic: true)
    }

    private static func rich(_ data: Data) throws -> Draft {
        guard let text = try? NSAttributedString(data: data, options: [.documentType: NSAttributedString.DocumentType.rtf], documentAttributes: nil) else {
            throw FitError("This RTF file is damaged.")
        }
        var draft = Draft()
        let string = text.string as NSString
        #if canImport(UIKit)
        typealias AnyFont = UIFont
        #else
        typealias AnyFont = NSFont
        #endif
        var sizes: [CGFloat: Int] = [:]
        text.enumerateAttribute(.font, in: NSRange(location: 0, length: text.length)) { font, range, _ in
            if let font = font as? AnyFont { sizes[font.pointSize, default: 0] += range.length }
        }
        let body = sizes.max { $0.value < $1.value }?.key ?? 12
        string.enumerateSubstrings(in: NSRange(location: 0, length: string.length), options: .byParagraphs) { _, range, _, _ in
            var html = "", big = true, any = false
            text.enumerateAttributes(in: range) { attributes, part, _ in
                let words = string.substring(with: part).replacingOccurrences(of: "\u{FFFC}", with: "")
                guard !words.trimmingCharacters(in: .whitespaces).isEmpty else { html += words.isEmpty ? "" : " "; return }
                any = true
                var piece = escape(words)
                if let font = attributes[.font] as? AnyFont {
                    if font.pointSize < body * 1.2 { big = false }
                    #if canImport(UIKit)
                    let bold = font.fontDescriptor.symbolicTraits.contains(.traitBold), slanted = font.fontDescriptor.symbolicTraits.contains(.traitItalic)
                    #else
                    let bold = font.fontDescriptor.symbolicTraits.contains(.bold), slanted = font.fontDescriptor.symbolicTraits.contains(.italic)
                    #endif
                    if slanted { piece = "<i>\(piece)</i>" }
                    if bold { piece = "<b>\(piece)</b>" }
                }
                html += piece
            }
            if any { draft.blocks.append(Block(kind: big && range.length < 120 ? .heading(2) : .text, html: html)) }
        }
        return draft
    }

    // MARK: EPUB in, better EPUB out

    /// Keeps the book as it is and only mends what the reader is slow or unable to show.
    static func tidy(_ data: Data, stem: String) throws -> Book {
        guard let zip = ZipReader(data), let container = zip.read("META-INF/container.xml"),
              let opfPath = attribute("full-path", in: String(decoding: container, as: UTF8.self)),
              let opfData = zip.read(opfPath) else { throw FitError("This EPUB is damaged.") }
        if let locks = zip.read("META-INF/encryption.xml") {
            let text = String(decoding: locks, as: UTF8.self)
            let fontsOnly = ["http://www.idpf.org/2008/embedding", "http://ns.adobe.com/pdf/enc#RC"]
            let ways = matches("EncryptionMethod[^>]*Algorithm=[\"']([^\"']+)", in: text)
            if zip.entry("META-INF/rights.xml") != nil || ways.contains(where: { !fontsOnly.contains($0) }) {
                throw FitError("The shop locked this book to its own app, so it cannot be opened elsewhere. Look for a copy without copy protection.")
            }
        }
        let opf = String(decoding: opfData, as: UTF8.self)
        let title = element("dc:title", in: opf).flatMap { $0.isEmpty ? nil : $0 } ?? stem

        var fresh: [String: Data] = [:]
        var renamed: [(String, String)] = []
        for entry in zip.entries {
            let end = (entry.name as NSString).pathExtension.lowercased()
            autoreleasepool {
                switch end {
                case "jpg", "jpeg", "png":
                    guard let old = zip.read(entry), let source = CGImageSourceCreateWithData(old as CFData, nil) else { return }
                    let size = pixels(source)
                    let large = max(size.0, size.1) > 1000
                    if end == "png" {
                        let laced = old.count > 28 && old[old.startIndex + 28] == 1
                        guard large || laced else { return }
                        let options: [CFString: Any] = [kCGImageSourceCreateThumbnailFromImageAlways: true, kCGImageSourceThumbnailMaxPixelSize: min(800, max(size.0, size.1))]
                        fresh[entry.name] = CGImageSourceCreateThumbnailAtIndex(source, 0, options as CFDictionary).flatMap { encode($0, .png) }
                    } else if large || progressive(old) {
                        fresh[entry.name] = jpeg(old)
                    }
                case "webp", "gif", "bmp", "tif", "tiff", "avif", "heic", "jxl":
                    guard let old = zip.read(entry), let new = jpeg(old) else { return }
                    fresh[entry.name] = new
                    renamed.append((entry.name, entry.name + ".jpg"))
                default: return
                }
            }
        }
        var note = ""
        var out = data
        if !fresh.isEmpty {
            note = "Pictures made to fit the reader"
            let names = Dictionary(uniqueKeysWithValues: renamed)
            let swaps = Set(renamed.map { ($0.0 as NSString).lastPathComponent })
            var writer = ZipWriter()
            writer.add("mimetype", Data("application/epub+zip".utf8), pack: false)
            for entry in zip.entries where entry.name != "mimetype" && !entry.name.hasSuffix("/") {
                if let new = fresh[entry.name] { writer.add(names[entry.name] ?? entry.name, new, pack: false); continue }
                guard var content = zip.read(entry) else { throw FitError("This EPUB is damaged.") }
                if !swaps.isEmpty, ["opf", "xhtml", "html", "htm", "css", "ncx", "xml"].contains((entry.name as NSString).pathExtension.lowercased()),
                   var text = String(data: content, encoding: .utf8) {
                    for old in swaps {
                        for form in Set([old, old.addingPercentEncoding(withAllowedCharacters: .urlPathAllowed) ?? old]) {
                            let pattern = "(?<=[/\"'(])" + NSRegularExpression.escapedPattern(for: form) + "(?=[\"')#])"
                            text = text.replacingOccurrences(of: pattern, with: NSRegularExpression.escapedTemplate(for: form + ".jpg"), options: .regularExpression)
                        }
                    }
                    if entry.name == opfPath { text = retype(text) }
                    content = Data(text.utf8)
                }
                writer.add(entry.name, content)
            }
            out = writer.finish()
        }
        let look = coverPath(opf, at: opfPath).flatMap { fresh[$0] ?? zip.read($0) }.flatMap { jpeg($0) }
        let author = element("dc:creator", in: opf) ?? ""
        return Book(data: out, title: title, author: author, note: note, cover: look ?? cover(title: title, author: author))
    }

    private static func retype(_ opf: String) -> String {
        var text = opf
        for item in matches("(<(?:opf:)?item\\b[^>]*>)", in: opf) where item.contains(".jpg\"") || item.contains(".jpg'") {
            text = text.replacingOccurrences(of: item, with: item.replacingOccurrences(of: "media-type=[\"'][^\"']*[\"']", with: "media-type=\"image/jpeg\"", options: .regularExpression))
        }
        return text
    }

    private static func coverPath(_ opf: String, at path: String) -> String? {
        let items = matches("(<(?:opf:)?item\\b[^>]*>)", in: opf)
        let metas = matches("(<(?:opf:)?meta\\b[^>]*>)", in: opf)
        let id = metas.first { attribute("name", in: $0) == "cover" }.flatMap { attribute("content", in: $0) }
        let item = items.first { (attribute("properties", in: $0) ?? "").contains("cover-image") } ?? items.first { id != nil && attribute("id", in: $0) == id }
        guard let href = item.flatMap({ attribute("href", in: $0) })?.removingPercentEncoding else { return nil }
        let folder = (path as NSString).deletingLastPathComponent
        let full = folder.isEmpty ? href : folder + "/" + href
        return full.hasPrefix("..") ? nil : (("/" + full) as NSString).standardizingPath.trimmingCharacters(in: CharacterSet(charactersIn: "/"))
    }

    /// Progressive JPEGs show blurred on the reader.
    static func progressive(_ data: Data) -> Bool {
        let bytes = [UInt8](data.prefix(400_000))
        var at = 2
        while at + 9 < bytes.count, bytes[at] == 0xFF {
            let marker = bytes[at + 1]
            if marker == 0xC2 { return true }
            if marker == 0xC0 || marker == 0xC1 || marker == 0xDA { return false }
            at += 2 + Int(bytes[at + 2]) << 8 + Int(bytes[at + 3])
        }
        return false
    }

    static func matches(_ pattern: String, in text: String) -> [String] {
        guard let finder = try? NSRegularExpression(pattern: pattern, options: [.caseInsensitive]) else { return [] }
        let all = text as NSString
        return finder.matches(in: text, range: NSRange(location: 0, length: all.length)).map { all.substring(with: $0.range(at: 1)) }
    }

    static func attribute(_ name: String, in text: String) -> String? { matches("\\b\(name)\\s*=\\s*[\"']([^\"']*)[\"']", in: text).first }

    static func element(_ name: String, in text: String) -> String? {
        matches("<\(name)\\b[^>]*>([\\s\\S]*?)</\(name)>", in: text).first
            .map { HTMLText.decode($0.replacingOccurrences(of: "<[^>]+>", with: "", options: .regularExpression)).trimmingCharacters(in: .whitespacesAndNewlines) }
    }
}

// MARK: - Writing an EPUB

enum EpubFile {
    private struct Chapter { var title: String?; var html = "" }

    static func build(_ draft: BookMaker.Draft, cover: Data?) -> Data {
        var files: [(name: String, data: Data)] = []
        var names: [String: String] = [:]
        for (key, data) in draft.pictures.sorted(by: { $0.key < $1.key }) {
            guard let small = BookMaker.jpeg(data) else { continue }
            let name = "p\(files.count + 1).jpg"
            names[key] = name
            files.append((name, small))
        }
        let chapters = split(draft, names)
        let sample = String(draft.blocks.prefix(80).map(\.html).joined(separator: " ").replacingOccurrences(of: "<[^>]+>", with: "", options: .regularExpression).prefix(4000))
        let guesser = NLLanguageRecognizer()
        guesser.processString(sample)
        let language = guesser.dominantLanguage?.rawValue ?? "en"
        let sum = SHA256.hash(data: Data((draft.title + draft.author + sample).utf8)).prefix(16).map { String(format: "%02x", $0) }.joined()
        let title = BookMaker.escape(draft.title)

        var zip = ZipWriter()
        zip.add("mimetype", Data("application/epub+zip".utf8), pack: false)
        func put(_ name: String, _ text: String) { zip.add(name, Data(text.utf8)) }
        let xml = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
        put("META-INF/container.xml", xml + "<container version=\"1.0\" xmlns=\"urn:oasis:names:tc:opendocument:xmlns:container\"><rootfiles><rootfile full-path=\"book/book.opf\" media-type=\"application/oebps-package+xml\"/></rootfiles></container>")
        put("book/style.css", "body{margin:0}p{margin:0;text-indent:1.2em}h1,h2,h3{text-align:center;margin:1.2em 0 .8em}h1+p,h2+p,h3+p{text-indent:0}blockquote{margin:.6em 1.2em}.q{text-indent:0;margin:.4em 1.2em}.i{text-indent:0;text-align:center;margin:.6em 0}")
        var manifest = "", spine = "", points = "", list = ""
        for (i, chapter) in chapters.enumerated() {
            let name = "c\(i + 1).xhtml"
            put("book/" + name, xml + "<html xmlns=\"http://www.w3.org/1999/xhtml\" xml:lang=\"\(language)\"><head><title>\(chapter.title ?? title)</title><link rel=\"stylesheet\" type=\"text/css\" href=\"style.css\"/></head><body>\n\(chapter.html)</body></html>")
            manifest += "<item id=\"c\(i + 1)\" href=\"\(name)\" media-type=\"application/xhtml+xml\"/>"
            spine += "<itemref idref=\"c\(i + 1)\"/>"
            if let label = chapter.title ?? (i == 0 ? title : nil) {
                points += "<navPoint id=\"n\(i + 1)\" playOrder=\"\(i + 1)\"><navLabel><text>\(label)</text></navLabel><content src=\"\(name)\"/></navPoint>"
                list += "<li><a href=\"\(name)\">\(label)</a></li>"
            }
        }
        for (i, file) in files.enumerated() {
            zip.add("book/" + file.name, file.data, pack: false)
            manifest += "<item id=\"p\(i + 1)\" href=\"\(file.name)\" media-type=\"image/jpeg\"/>"
        }
        var meta = ""
        if let cover {
            zip.add("book/cover.jpg", cover, pack: false)
            manifest += "<item id=\"cover\" href=\"cover.jpg\" media-type=\"image/jpeg\" properties=\"cover-image\"/>"
            meta = "<meta name=\"cover\" content=\"cover\"/>"
        }
        let author = draft.author.isEmpty ? "" : "<dc:creator>\(BookMaker.escape(draft.author))</dc:creator>"
        let stamp = ISO8601DateFormatter().string(from: Date())
        put("book/nav.xhtml", xml + "<html xmlns=\"http://www.w3.org/1999/xhtml\" xmlns:epub=\"http://www.idpf.org/2007/ops\"><head><title>\(title)</title></head><body><nav epub:type=\"toc\"><ol>\(list)</ol></nav></body></html>")
        put("book/toc.ncx", xml + "<ncx xmlns=\"http://www.daisy.org/z3986/2005/ncx/\" version=\"2005-1\"><head><meta name=\"dtb:uid\" content=\"urn:sha:\(sum)\"/></head><docTitle><text>\(title)</text></docTitle><navMap>\(points)</navMap></ncx>")
        put("book/book.opf", xml + "<package xmlns=\"http://www.idpf.org/2007/opf\" version=\"3.0\" unique-identifier=\"id\"><metadata xmlns:dc=\"http://purl.org/dc/elements/1.1/\"><dc:identifier id=\"id\">urn:sha:\(sum)</dc:identifier><dc:title>\(title)</dc:title>\(author)<dc:language>\(language)</dc:language><meta property=\"dcterms:modified\">\(stamp)</meta>\(meta)</metadata><manifest><item id=\"nav\" href=\"nav.xhtml\" media-type=\"application/xhtml+xml\" properties=\"nav\"/><item id=\"ncx\" href=\"toc.ncx\" media-type=\"application/x-dtbncx+xml\"/><item id=\"css\" href=\"style.css\" media-type=\"text/css\"/>\(manifest)</manifest><spine toc=\"ncx\">\(spine)</spine></package>")
        return zip.finish()
    }

    /// Chapters begin at the highest heading that comes more than once. Long ones are cut so the reader opens them fast.
    private static func split(_ draft: BookMaker.Draft, _ names: [String: String]) -> [Chapter] {
        var levels: [Int: Int] = [:]
        for block in draft.blocks { if case .heading(let n) = block.kind { levels[n, default: 0] += 1 } }
        let top = levels.filter { $0.value > 1 }.keys.min() ?? levels.keys.min() ?? 0
        var out = [Chapter()]
        var listing = false
        func close() { if listing { out[out.count - 1].html += "</ul>\n"; listing = false } }
        for block in draft.blocks {
            var html = ""
            if block.kind != .item { close() }
            switch block.kind {
            case .heading(let n):
                let plain = block.html.replacingOccurrences(of: "<[^>]+>", with: "", options: .regularExpression).trimmingCharacters(in: .whitespaces)
                if n <= top {
                    if out[out.count - 1].html.isEmpty { out[out.count - 1].title = plain } else { out.append(Chapter(title: plain)) }
                }
                html = "<h\(min(n, 6))>\(block.html)</h\(min(n, 6))>\n"
            case .text: html = "<p>\(block.html)</p>\n"
            case .quote: html = "<p class=\"q\">\(block.html)</p>\n"
            case .code: html = "<pre>\(block.html)</pre>\n"
            case .rule: html = "<hr/>\n"
            case .picture(let key): if let name = names[key] { html = "<p class=\"i\"><img src=\"\(name)\" alt=\"\"/></p>\n" }
            case .item:
                if !listing { html = "<ul>"; listing = true }
                html += "<li>\(block.html)</li>\n"
            }
            if out[out.count - 1].html.utf8.count > 90_000 { let more = listing && block.kind == .item && !html.hasPrefix("<ul>"); if more { out[out.count - 1].html += "</ul>\n"; html = "<ul>" + html }; out.append(Chapter()) }
            out[out.count - 1].html += html
        }
        close()
        return out.filter { !$0.html.isEmpty }
    }
}

// MARK: - Reading the other kinds

/// Web pages and anything that looks like them.
enum HTMLText {
    private static let marks = ["b": "b", "strong": "b", "i": "i", "em": "i", "cite": "i", "u": "u", "sup": "sup", "sub": "sub", "s": "s", "del": "s"]
    private static let skipped: Set<String> = ["script", "style", "svg", "noscript", "template", "iframe", "nav", "footer", "aside", "form", "button", "select", "head"]
    private static let breaking: Set<String> = ["p", "div", "section", "article", "main", "header", "table", "tr", "figure", "figcaption", "dl", "dt", "dd", "ul", "ol", "body", "address", "center"]

    static func read(_ html: String, web: Bool = true) -> BookMaker.Draft {
        var draft = BookMaker.Draft()
        draft.title = BookMaker.element("title", in: String(html.prefix(20_000))) ?? ""
        let bytes = Array(html.utf8)
        var kind = BookMaker.Kind.text
        var words = "", open: [String] = [], stackOfLists: [Int?] = [], quote = 0, code = 0, space = true
        func flush() {
            for mark in open.reversed() { words += "</\(mark)>" }
            if words.replacingOccurrences(of: "<[^>]+>", with: "", options: .regularExpression).contains(where: { !$0.isWhitespace }) {
                draft.blocks.append(.init(kind: kind == .text && quote > 0 ? .quote : kind, html: words.trimmingCharacters(in: code > 0 ? .newlines : .whitespacesAndNewlines)))
            }
            words = open.map { "<\($0)>" }.joined()
            space = true
        }
        func write(_ slice: ArraySlice<UInt8>) {
            let text = decode(String(decoding: slice, as: UTF8.self))
            if code > 0 { words += BookMaker.escape(text); return }
            var piece = ""
            for c in text.unicodeScalars {
                if c == " " || c == "\n" || c == "\t" || c == "\r" { if !space { piece += " "; space = true } } else { piece.unicodeScalars.append(c); space = false }
            }
            words += BookMaker.escape(piece)
        }
        var at = 0
        while at < bytes.count {
            guard bytes[at] == 60, at + 1 < bytes.count, bytes[at + 1] == 47 || bytes[at + 1] == 33 || bytes[at + 1] == 63 || isLetter(bytes[at + 1]) else {
                var end = at + 1
                while end < bytes.count, bytes[end] != 60 { end += 1 }
                write(bytes[at..<end])
                at = end
                continue
            }
            if bytes[at + 1] == 33, at + 3 < bytes.count, bytes[at + 2] == 45, bytes[at + 3] == 45 {
                at = find(Array("-->".utf8), bytes, from: at + 4).map { $0 + 3 } ?? bytes.count
                continue
            }
            var end = at + 1, inside: UInt8 = 0
            while end < bytes.count, inside != 0 || bytes[end] != 62 {
                if inside != 0 { if bytes[end] == inside { inside = 0 } } else if bytes[end] == 34 || bytes[end] == 39 { inside = bytes[end] }
                end += 1
            }
            let tag = String(decoding: bytes[(at + 1)..<min(end, bytes.count)], as: UTF8.self)
            at = end + 1
            let closing = tag.hasPrefix("/")
            var name = tag.drop { $0 == "/" }.prefix { !$0.isWhitespace && $0 != "/" }.lowercased()
            if let colon = name.lastIndex(of: ":") { name = String(name[name.index(after: colon)...]) }
            if skipped.contains(name), !closing, web || !["nav", "aside", "footer"].contains(name) {
                if !tag.hasSuffix("/") {
                    var next = find(Array("</\(name)".utf8), bytes, from: at) ?? bytes.count
                    while next < bytes.count, bytes[next] != 62 { next += 1 }
                    at = min(next + 1, bytes.count)
                }
                continue
            }
            if let mark = marks[name] {
                if closing {
                    if let index = open.lastIndex(of: mark) {
                        let above = open[(index + 1)...]
                        words += above.reversed().map { "</\($0)>" }.joined() + "</\(mark)>" + above.map { "<\($0)>" }.joined()
                        open.remove(at: index)
                    }
                } else if !open.contains(mark) { words += "<\(mark)>"; open.append(mark) }
                continue
            }
            switch name {
            case "h1", "h2", "h3", "h4", "h5", "h6":
                flush(); kind = closing ? .text : .heading(Int(name.dropFirst()) ?? 2)
            case "br": if code > 0 { words += "\n" } else { words += "<br/>"; space = true }
            case "hr": flush(); draft.blocks.append(.init(kind: .rule))
            case "li":
                flush()
                kind = closing ? .text : .item
                if !closing, let last = stackOfLists.last, let number = last {
                    kind = .quote; words += "\(number). "; stackOfLists[stackOfLists.count - 1] = number + 1
                }
            case "blockquote": flush(); quote = max(0, quote + (closing ? -1 : 1))
            case "pre": if closing { flush(); code = max(0, code - 1); kind = .text } else { flush(); code += 1; kind = .code }
            case "td", "th": if closing, !space { words += " \u{00B7} "; space = true }
            case "img", "image":
                let number = BookMaker.attribute("recindex", in: tag).flatMap { Int($0) }
                    ?? BookMaker.matches("kindle:embed:([0-9A-V]+)", in: tag).first.flatMap { Int($0, radix: 32) }
                if let number { flush(); draft.blocks.append(.init(kind: .picture(String(number)))) }
                if let source = BookMaker.attribute("src", in: tag), source.hasPrefix("data:image"), let comma = source.firstIndex(of: ","),
                   let data = Data(base64Encoded: String(source[source.index(after: comma)...]), options: .ignoreUnknownCharacters) {
                    flush()
                    let key = String(format: "%05d", draft.pictures.count)
                    draft.pictures[key] = data
                    draft.blocks.append(.init(kind: .picture(key)))
                }
            case "ul", "ol":
                flush(); kind = .text
                if closing { _ = stackOfLists.popLast() } else { stackOfLists.append(name == "ol" ? 1 : nil) }
            case "pagebreak": flush()
            case "p" where !closing && !stackOfLists.isEmpty && words.count < 5: break
            default: if breaking.contains(name) { if kind != .item || closing { flush() }; if closing, kind != .item { kind = .text } }
            }
        }
        flush()
        return draft
    }

    private static func isLetter(_ c: UInt8) -> Bool { (c | 32) >= 97 && (c | 32) <= 122 }

    private static func find(_ what: [UInt8], _ bytes: [UInt8], from: Int) -> Int? {
        guard from + what.count <= bytes.count else { return nil }
        for i in from...(bytes.count - what.count) where bytes[i] == what[0] {
            if (1..<what.count).allSatisfy({ (bytes[i + $0] == what[$0]) || ((bytes[i + $0] | 32) == what[$0] && isLetter(what[$0])) }) { return i }
        }
        return nil
    }

    private static let named: [String: String] = [
        "amp": "&", "lt": "<", "gt": ">", "quot": "\"", "apos": "'", "nbsp": "\u{00A0}", "ndash": "–", "mdash": "—", "hellip": "…",
        "lsquo": "‘", "rsquo": "’", "ldquo": "“", "rdquo": "”", "sbquo": "‚", "bdquo": "„", "laquo": "«", "raquo": "»", "copy": "©", "reg": "®",
        "trade": "™", "deg": "°", "middot": "·", "bull": "•", "shy": "\u{00AD}", "times": "×", "frac12": "½", "frac14": "¼", "pound": "£", "euro": "€",
        "cent": "¢", "sect": "§", "para": "¶", "dagger": "†", "szlig": "ß", "oelig": "œ", "aelig": "æ", "AElig": "Æ", "oslash": "ø", "Oslash": "Ø",
        "aring": "å", "Aring": "Å", "iexcl": "¡", "iquest": "¿", "ensp": " ", "emsp": " ", "thinsp": " ", "zwnj": "", "zwj": "", "ordf": "ª", "ordm": "º"
    ]
    private static let accents: [String: String] = ["acute": "\u{301}", "grave": "\u{300}", "circ": "\u{302}", "tilde": "\u{303}", "uml": "\u{308}", "cedil": "\u{327}", "caron": "\u{30C}"]

    static func decode(_ text: String) -> String {
        guard text.contains("&") else { return text }
        var out = "", rest = Substring(text)
        while let at = rest.firstIndex(of: "&") {
            out += rest[..<at]
            rest = rest[at...]
            guard let end = rest.prefix(12).firstIndex(of: ";") else { out += "&"; rest = rest.dropFirst(); continue }
            let name = String(rest[rest.index(after: at)..<end])
            var found: String?
            if name.hasPrefix("#") {
                let hex = name.dropFirst().first == "x" || name.dropFirst().first == "X"
                found = UInt32(name.dropFirst(hex ? 2 : 1), radix: hex ? 16 : 10).flatMap(Unicode.Scalar.init).map { String(Character($0)) }
            } else if let plain = named[name] { found = plain } else if let first = name.first, let accent = accents[String(name.dropFirst())] {
                found = (String(first) + accent).precomposedStringWithCanonicalMapping
            }
            if let found { out += found; rest = rest[rest.index(after: end)...] } else { out += "&"; rest = rest.dropFirst() }
        }
        return out + rest
    }
}

enum PlainText {
    private static let chapter = try! NSRegularExpression(pattern: "^((chapter|part|book|act|scene|kapitel|chapitre|cap[ií]tulo|capitolo|teil|partie|parte)\\s+([0-9]+|[ivxlc]+|[a-zà-ÿ-]+)\\b.{0,70}|prologue|epilogue|preface|introduction|foreword|afterword|prolog|epilog|vorwort|pr[oó]logo|ep[ií]logo|[ivxlc]{1,7}\\.?)$", options: .caseInsensitive)

    static func isChapter(_ text: String) -> Bool {
        text.count < 60 && text.last != "." && text.last != "," && chapter.firstMatch(in: text, range: NSRange(location: 0, length: (text as NSString).length)) != nil
    }

    static func read(_ raw: String) -> BookMaker.Draft {
        var draft = BookMaker.Draft()
        let lines = raw.replacingOccurrences(of: "\r\n", with: "\n").replacingOccurrences(of: "\r", with: "\n").replacingOccurrences(of: "\u{0C}", with: "\n\n").components(separatedBy: "\n")
        for line in lines.prefix(60) {
            if draft.title.isEmpty, line.hasPrefix("Title: ") { draft.title = line.dropFirst(7).trimmingCharacters(in: .whitespaces) }
            if draft.author.isEmpty, line.hasPrefix("Author: ") { draft.author = line.dropFirst(8).trimmingCharacters(in: .whitespaces) }
        }
        let lengths = lines.map(\.count).filter { $0 > 0 }.sorted()
        // Many old texts break every line at about 70 letters.
        let wrapped = lengths.count > 20 && lengths[lengths.count * 98 / 100] < 100 && lengths[lengths.count * 6 / 10] > 45
        var part: [String] = []
        func flush() {
            let text = part.joined(separator: " ").trimmingCharacters(in: .whitespaces)
            defer { part = [] }
            guard !text.isEmpty else { return }
            if text.range(of: "^([*\\-_=~•·#] ?){3,}$", options: .regularExpression) != nil { draft.blocks.append(.init(kind: .rule)); return }
            let heading = text.count < 90 && chapter.firstMatch(in: text, range: NSRange(location: 0, length: (text as NSString).length)) != nil
            draft.blocks.append(.init(kind: heading ? .heading(2) : .text, html: BookMaker.escape(text)))
        }
        for line in lines {
            let clean = line.trimmingCharacters(in: .whitespaces)
            if clean.isEmpty || !wrapped { flush() }
            if wrapped, part.count > 0, line.hasPrefix("    ") || line.hasPrefix("\t") { flush() }
            if !clean.isEmpty { part.append(clean) }
        }
        flush()
        return draft
    }

    /// Files without real headings still say "Chapter 1" on a line of its own.
    static func findChapters(_ draft: inout BookMaker.Draft) {
        if draft.blocks.contains(where: { if case .heading = $0.kind { true } else { false } }) { return }
        for i in draft.blocks.indices where draft.blocks[i].kind == .text && draft.blocks[i].html.utf8.count < 200 {
            let text = draft.blocks[i].html.replacingOccurrences(of: "<[^>]+>", with: "", options: .regularExpression).trimmingCharacters(in: .whitespaces)
            if text.count < 90, chapter.firstMatch(in: text, range: NSRange(location: 0, length: (text as NSString).length)) != nil { draft.blocks[i] = .init(kind: .heading(2), html: BookMaker.escape(HTMLText.decode(text))) }
        }
    }

    static func markdown(_ raw: String) -> BookMaker.Draft {
        var draft = BookMaker.Draft()
        var part: [String] = [], code: [String]?
        func flush(_ kind: BookMaker.Kind = .text) {
            if !part.isEmpty { draft.blocks.append(.init(kind: kind, html: inline(part.joined(separator: " ")))) }
            part = []
        }
        for line in raw.replacingOccurrences(of: "\r\n", with: "\n").components(separatedBy: "\n") {
            let clean = line.trimmingCharacters(in: .whitespaces)
            if clean.hasPrefix("```") {
                if let lines = code { draft.blocks.append(.init(kind: .code, html: BookMaker.escape(lines.joined(separator: "\n")))); code = nil } else { flush(); code = [] }
                continue
            }
            if code != nil { code?.append(line); continue }
            if clean.isEmpty { flush(); continue }
            if let marks = clean.range(of: "^#{1,6} +", options: .regularExpression) {
                flush()
                let level = clean.prefix { $0 == "#" }.count
                let words = clean[marks.upperBound...].trimmingCharacters(in: CharacterSet(charactersIn: "# "))
                if draft.title.isEmpty, level == 1 { draft.title = words.replacingOccurrences(of: "[*_`]", with: "", options: .regularExpression) }
                draft.blocks.append(.init(kind: .heading(level), html: inline(words)))
            } else if clean.range(of: "^([-*_] ?){3,}$", options: .regularExpression) != nil { flush(); draft.blocks.append(.init(kind: .rule))
            } else if let bullet = clean.range(of: "^[-*+] +", options: .regularExpression) { flush(); draft.blocks.append(.init(kind: .item, html: inline(String(clean[bullet.upperBound...]))))
            } else if clean.range(of: "^[0-9]+[.)] ", options: .regularExpression) != nil { flush(); draft.blocks.append(.init(kind: .quote, html: inline(clean)))
            } else if clean.hasPrefix(">") { flush(); draft.blocks.append(.init(kind: .quote, html: inline(clean.drop { $0 == ">" || $0 == " " }.description)))
            } else { part.append(clean) }
        }
        if let lines = code { draft.blocks.append(.init(kind: .code, html: BookMaker.escape(lines.joined(separator: "\n")))) }
        flush()
        return draft
    }

    private static func inline(_ text: String) -> String {
        var html = BookMaker.escape(text)
        for (pattern, with) in [("!\\[([^\\]]*)\\]\\([^)]*\\)", "$1"), ("\\[([^\\]]+)\\]\\([^)]*\\)", "$1"), ("`([^`]+)`", "$1"),
                                ("\\*\\*([^*]+)\\*\\*", "<b>$1</b>"), ("__([^_]+)__", "<b>$1</b>"), ("\\*([^*\\s][^*]*)\\*", "<i>$1</i>"), ("(?<![\\w])_([^_]+)_(?![\\w])", "<i>$1</i>")] {
            html = html.replacingOccurrences(of: pattern, with: with, options: .regularExpression)
        }
        return html
    }
}

/// Walks XML with the path of open elements. Names come without their prefix.
class XMLWalk: NSObject, XMLParserDelegate {
    var path: [String] = []
    func walk(_ data: Data) -> Bool {
        let parser = XMLParser(data: data)
        parser.delegate = self
        return parser.parse()
    }
    func opened(_ name: String, _ attributes: [String: String]) {}
    func closed(_ name: String) {}
    func said(_ text: String) {}

    private static func short(_ name: String) -> String { name.split(separator: ":").last.map(String.init) ?? name }
    func parser(_ parser: XMLParser, didStartElement name: String, namespaceURI: String?, qualifiedName: String?, attributes: [String: String]) {
        let name = Self.short(name)
        path.append(name)
        opened(name, Dictionary(attributes.map { (Self.short($0.key), $0.value) }, uniquingKeysWith: { a, _ in a }))
    }
    func parser(_ parser: XMLParser, didEndElement name: String, namespaceURI: String?, qualifiedName: String?) {
        closed(Self.short(name))
        path.removeLast()
    }
    func parser(_ parser: XMLParser, foundCharacters string: String) { said(string) }
}

enum OfficeText {
    static func word(_ data: Data) throws -> BookMaker.Draft {
        guard let zip = ZipReader(data), let body = zip.read("word/document.xml") else { throw FitError("This Word file is damaged or has a password.") }
        let styles = WordStyles()
        if let sheet = zip.read("word/styles.xml") { _ = styles.walk(sheet) }
        let links = Links()
        if let list = zip.read("word/_rels/document.xml.rels") { _ = links.walk(list) }
        let words = WordBody(styles.levels)
        guard words.walk(body) else { throw FitError("This Word file is damaged.") }
        var draft = words.draft
        for block in draft.blocks {
            if case .picture(let id) = block.kind, let target = links.targets[id] {
                draft.pictures[id] = zip.read(target.hasPrefix("/") ? String(target.dropFirst()) : "word/" + target)
            }
        }
        if let core = zip.read("docProps/core.xml").map({ String(decoding: $0, as: UTF8.self) }) {
            draft.title = BookMaker.element("dc:title", in: core) ?? ""
            draft.author = BookMaker.element("dc:creator", in: core) ?? ""
        }
        return draft
    }

    static func openDocument(_ data: Data) throws -> BookMaker.Draft {
        guard let zip = ZipReader(data), let body = zip.read("content.xml") else { throw FitError("This document is damaged or has a password.") }
        let words = OpenBody()
        guard words.walk(body) else { throw FitError("This document is damaged.") }
        var draft = words.draft
        for block in draft.blocks { if case .picture(let path) = block.kind { draft.pictures[path] = zip.read(path) } }
        if let meta = zip.read("meta.xml").map({ String(decoding: $0, as: UTF8.self) }) {
            draft.title = BookMaker.element("dc:title", in: meta) ?? ""
            draft.author = BookMaker.element("meta:initial-creator", in: meta) ?? BookMaker.element("dc:creator", in: meta) ?? ""
        }
        return draft
    }

    private final class Links: XMLWalk {
        var targets: [String: String] = [:]
        override func opened(_ name: String, _ a: [String: String]) { if name == "Relationship", let id = a["Id"] { targets[id] = a["Target"] } }
    }

    /// Style names are translated by Word, their inner names are not.
    private final class WordStyles: XMLWalk {
        var levels: [String: Int] = [:]
        private var id = ""
        override func opened(_ name: String, _ a: [String: String]) {
            if name == "style" { id = a["styleId"] ?? "" }
            if name == "name", path.dropLast().last == "style", let value = a["val"]?.lowercased() {
                if value == "title" { levels[id] = 1 }
                if value.hasPrefix("heading "), let n = Int(value.dropFirst(8)) { levels[id] = min(n, 6) }
            }
        }
    }

    private final class WordBody: XMLWalk {
        var draft = BookMaker.Draft()
        private let levels: [String: Int]
        private var html = "", kind = BookMaker.Kind.text, bold = false, slanted = false, pictures: [String] = [], run = ""
        init(_ levels: [String: Int]) { self.levels = levels }

        override func opened(_ name: String, _ a: [String: String]) {
            let off = ["0", "false", "none"].contains(a["val"] ?? "")
            switch name {
            case "p": html = ""; kind = .text; pictures = []
            case "pStyle": if let level = levels[a["val"] ?? ""] { kind = .heading(level) }
            case "numPr": if kind == .text { kind = .item }
            case "r": bold = false; slanted = false; run = ""
            case "b": if path.contains("r") { bold = !off }
            case "i": if path.contains("r") { slanted = !off }
            case "br": run += a["type"] == "page" ? "" : "<br/>"
            case "tab": if path.contains("r") { run += " " }
            case "blip": if let id = a["embed"] { pictures.append(id) }
            default: break
            }
        }
        override func said(_ text: String) { if path.last == "t" { run += BookMaker.escape(text) } }
        override func closed(_ name: String) {
            if name == "r" {
                if !run.isEmpty { html += (bold ? "<b>" : "") + (slanted ? "<i>" : "") + run + (slanted ? "</i>" : "") + (bold ? "</b>" : "") }
                run = ""
            }
            if name == "p" {
                if html.replacingOccurrences(of: "<[^>]+>", with: "", options: .regularExpression).contains(where: { !$0.isWhitespace }) { draft.blocks.append(.init(kind: kind, html: html)) }
                draft.blocks += pictures.map { .init(kind: .picture($0)) }
                html = ""; pictures = []
            }
        }
    }

    private final class OpenBody: XMLWalk {
        var draft = BookMaker.Draft()
        private var html = "", kind = BookMaker.Kind.text, style = "", bold: Set<String> = [], slanted: Set<String> = [], spans: [String] = [], pictures: [String] = []
        override func opened(_ name: String, _ a: [String: String]) {
            switch name {
            case "style": style = a["name"] ?? ""
            case "text-properties":
                if a["font-weight"] == "bold" { bold.insert(style) }
                if a["font-style"] == "italic" { slanted.insert(style) }
            case "h": html = ""; kind = .heading(min(6, Int(a["outline-level"] ?? "") ?? 2))
            case "p": html = ""; kind = path.contains("list-item") ? .item : .text
            case "span":
                let id = a["style-name"] ?? ""
                html += (bold.contains(id) ? "<b>" : "") + (slanted.contains(id) ? "<i>" : "")
                spans.append((slanted.contains(id) ? "</i>" : "") + (bold.contains(id) ? "</b>" : ""))
            case "s", "tab": html += " "
            case "line-break": html += "<br/>"
            case "image": if let href = a["href"] { pictures.append(href) }
            default: break
            }
        }
        override func said(_ text: String) { if path.contains("p") || path.contains("h") { html += BookMaker.escape(text.replacingOccurrences(of: "\n", with: " ")) } }
        override func closed(_ name: String) {
            if name == "span" { html += spans.popLast() ?? "" }
            guard name == "p" || name == "h" else { return }
            if html.contains(where: { !$0.isWhitespace }) { draft.blocks.append(.init(kind: kind, html: html)) }
            draft.blocks += pictures.map { .init(kind: .picture($0)) }
            html = ""; pictures = []
        }
    }
}

enum FictionText {
    static func read(_ data: Data) throws -> BookMaker.Draft {
        var plain = data
        if let zip = ZipReader(data), let inner = zip.entries.first(where: { $0.name.lowercased().hasSuffix(".fb2") }), let found = zip.read(inner) { plain = found }
        let walk = Walk()
        guard walk.walk(plain) || !walk.draft.blocks.isEmpty else { throw FitError("This FB2 book is damaged.") }
        var draft = walk.draft
        draft.author = walk.author.joined(separator: " ")
        draft.cover = walk.cover.flatMap { draft.pictures[$0] }.flatMap { BookMaker.jpeg($0) }
        return draft
    }

    private final class Walk: XMLWalk {
        var draft = BookMaker.Draft(), author: [String] = [], cover: String?
        private var html = "", binary = "", coded = "", depth = 0
        override func opened(_ name: String, _ a: [String: String]) {
            let picture = (a["href"] ?? "").replacingOccurrences(of: "#", with: "")
            switch name {
            case "section": depth += 1
            case "p", "v", "subtitle", "text-author": if !path.contains("title") { html = "" }
            case "title": html = ""
            case "strong": html += "<b>"
            case "emphasis": html += "<i>"
            case "image": if path.contains("coverpage") { cover = picture } else if path.contains("body") { draft.blocks.append(.init(kind: .picture(picture))) }
            case "empty-line": break
            case "binary": binary = a["id"] ?? ""; coded = ""
            default: break
            }
        }
        override func said(_ text: String) {
            if path.last == "binary" { coded += text; return }
            if path.contains("title-info") {
                let clean = text.trimmingCharacters(in: .whitespacesAndNewlines)
                if clean.isEmpty { return }
                if path.last == "book-title" { draft.title += clean }
                if path.contains("author"), ["first-name", "last-name"].contains(path.last ?? "") { author.append(clean) }
            }
            if path.contains("body") { html += BookMaker.escape(text.replacingOccurrences(of: "\n", with: " ")) }
        }
        override func closed(_ name: String) {
            func add(_ kind: BookMaker.Kind) {
                let clean = html.trimmingCharacters(in: .whitespaces)
                if !clean.isEmpty { draft.blocks.append(.init(kind: kind, html: clean)) }
                html = ""
            }
            switch name {
            case "section": depth -= 1
            case "strong": html += "</b>"
            case "emphasis": html += "</i>"
            case "p" where path.contains("title"): html += " "
            case "p" where path.contains("body"): add(path.contains("cite") || path.contains("epigraph") ? .quote : .text)
            case "v", "text-author": add(.quote)
            case "subtitle": add(.heading(min(6, depth + 2)))
            case "title" where path.contains("body"): add(.heading(max(1, min(6, depth + 1))))
            case "binary": draft.pictures[binary] = Data(base64Encoded: coded, options: .ignoreUnknownCharacters)
            default: break
            }
        }
    }
}

/// Text out of a PDF, put back into paragraphs. A PDF only knows where each line is on the page.
enum PDFText {
    private struct Line { var text: String; var box: CGRect; var page: Int }

    /// Nothing when the pages are pictures.
    static func read(_ pdf: PDFDocument) -> BookMaker.Draft? {
        var pages: [[Line]] = []
        var letters = 0
        for i in 0..<pdf.pageCount {
            autoreleasepool {
                var lines: [Line] = []
                if let page = pdf.page(at: i), let all = page.selection(for: page.bounds(for: .mediaBox)) {
                    for line in all.selectionsByLine() {
                        let text = (line.string ?? "").replacingOccurrences(of: "\\s+", with: " ", options: .regularExpression).trimmingCharacters(in: .whitespaces)
                        if !text.isEmpty { lines.append(Line(text: text, box: line.bounds(for: page), page: i)); letters += text.count }
                    }
                }
                pages.append(lines)
            }
        }
        guard pdf.pageCount > 0, letters > 40 * pdf.pageCount || letters > 3000 && letters > 15 * pdf.pageCount else { return nil }

        // Running heads and page numbers: the same words at the edge of many pages.
        func key(_ line: Line) -> String { line.text.lowercased().replacingOccurrences(of: "[0-9ivxlc]+$|^[0-9ivxlc]+|[0-9]+", with: "#", options: .regularExpression) }
        var edges: [String: Int] = [:]
        for page in pages where page.count > 2 { for line in Set([key(page[0]), key(page[page.count - 1])]) { edges[line, default: 0] += 1 } }
        let often = max(3, pages.count / 8)
        for i in pages.indices {
            while let first = pages[i].first, pages[i].count > 2, edges[key(first)] ?? 0 >= often { pages[i].removeFirst() }
            while let last = pages[i].last, pages[i].count > 2, edges[key(last)] ?? 0 >= often { pages[i].removeLast() }
        }

        let lines = pages.flatMap { $0 }
        guard !lines.isEmpty else { return nil }
        var tall: [Int: Int] = [:]
        for line in lines { tall[Int((line.box.height * 2).rounded()), default: 0] += line.text.count }
        let body = CGFloat(tall.max { $0.value < $1.value }?.key ?? 24) / 2
        var marks: [Int: String] = [:]
        if let root = pdf.outlineRoot {
            for i in 0..<root.numberOfChildren {
                if let item = root.child(at: i), let label = item.label, let page = item.destination?.page ?? (item.action as? PDFActionGoTo)?.destination.page, marks[pdf.index(for: page)] == nil {
                    marks[pdf.index(for: page)] = label.trimmingCharacters(in: .whitespacesAndNewlines)
                }
            }
        }
        if marks.count < 2 { marks = [:] }

        var draft = BookMaker.Draft()
        var part = "", heading = "", previous: Line?
        func flush() {
            if !heading.isEmpty { draft.blocks.append(.init(kind: .heading(marks.isEmpty ? 2 : 3), html: BookMaker.escape(heading))); heading = "" }
            if !part.isEmpty { draft.blocks.append(.init(kind: .text, html: BookMaker.escape(part))); part = "" }
        }
        for page in pages {
            guard let first = page.first else { continue }
            let label = marks[first.page]
            if let label { flush(); draft.blocks.append(.init(kind: .heading(1), html: BookMaker.escape(label))); previous = nil }
            let normal = page.filter { abs($0.box.height - body) < body * 0.2 }
            let left = normal.map(\.box.minX).sorted().dropFirst(normal.count / 10).first ?? 0
            let right = normal.map(\.box.maxX).sorted().dropLast(normal.count / 10).last ?? 0
            for line in page {
                if let label, line.text.caseInsensitiveCompare(label) == .orderedSame { continue }
                if line.box.height > body * 1.22, line.text.count < 90, line.text.contains(where: \.isLetter) {
                    if !part.isEmpty { flush() }
                    heading += (heading.isEmpty ? "" : " ") + line.text
                    previous = line
                    continue
                }
                if !heading.isEmpty { flush(); previous = nil }
                if PlainText.isChapter(line.text) { flush(); draft.blocks.append(.init(kind: .text, html: BookMaker.escape(line.text))); previous = nil; continue }
                if let last = previous, !part.isEmpty {
                    let ended = last.text.last.map { ".!?:”\"’»…".contains($0) } ?? false
                    let turned = last.page != line.page
                    let gap = turned ? 0 : last.box.minY - line.box.maxY
                    let indented = line.box.minX > left + body * 0.6 && line.box.minX < left + body * 6 && last.box.minX < line.box.minX - body * 0.4
                    let short = last.box.maxX < right - (right - left) * 0.12
                    if gap > body * 0.9 || (indented && (ended || short)) || (ended && short) { flush() }
                }
                if part.last == "-", let c = line.text.first, c.isLowercase { part.removeLast(); part += line.text } else if part.last == "\u{00AD}" { part.removeLast(); part += line.text } else {
                    part += (part.isEmpty ? "" : " ") + line.text
                }
                previous = line
            }
        }
        flush()
        let about = pdf.documentAttributes ?? [:]
        if let title = about[PDFDocumentAttribute.titleAttribute] as? String, title.count > 2, title.range(of: "^microsoft|^untitled|\\.[a-z]{3,4}$|^[0-9]+$", options: [.regularExpression, .caseInsensitive]) == nil {
            draft.title = title.trimmingCharacters(in: .whitespacesAndNewlines)
        }
        draft.author = (about[PDFDocumentAttribute.authorAttribute] as? String ?? "").trimmingCharacters(in: .whitespacesAndNewlines)
        draft.cover = pdf.page(at: 0).flatMap { BookMaker.pagePicture($0, high: 800) }
        return draft
    }
}
