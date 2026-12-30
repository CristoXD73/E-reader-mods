import CryptoKit
import Foundation
import ImageIO
import UniformTypeIdentifiers

/// Fetches from the internet, for people who wait on another thread.
enum Net {
    struct Page {
        var data: Data
        var at: URL
        var type: String
        var text: String { BookMaker.text(data) }
    }

    static func get(_ address: String, referer: String = "", most: Int = 8 << 20, wait: TimeInterval = 25, home: Bool = false, anew: Bool = false) throws -> Page {
        guard let url = URL(string: address) ?? address.addingPercentEncoding(withAllowedCharacters: .urlFragmentAllowed).flatMap(URL.init(string:)),
              ["http", "https"].contains(url.scheme?.lowercased() ?? "") else { throw FitError("That is not a web address.") }
        guard home || isPublic(url) else { throw FitError("That address is not on the internet.") }
        var request = URLRequest(url: url, timeoutInterval: wait)
        request.setValue("Mozilla/5.0 (compatible; personal-reader/1.0)", forHTTPHeaderField: "User-Agent")
        request.setValue("en,*;q=0.5", forHTTPHeaderField: "Accept-Language")
        if !referer.isEmpty { request.setValue(referer, forHTTPHeaderField: "Referer") }
        let box = Box(), done = DispatchSemaphore(value: 0)
        // A new connection, when the one that is open may be the trouble.
        let line = anew ? connect() : session
        defer { if anew { line.finishTasksAndInvalidate() } }
        let task = line.dataTask(with: request) { data, response, error in
            box.data = data; box.response = response; box.error = error
            done.signal()
        }
        task.resume()
        guard done.wait(timeout: .now() + wait + 1) == .success else {
            task.cancel()
            throw FitError("\(url.host ?? "The website") takes too long to answer.")
        }
        if let error = box.error {
            let offline = (error as? URLError)?.code == .notConnectedToInternet
            throw FitError(offline ? "This phone is not online." : "\(url.host ?? "The website") does not answer.")
        }
        let answer = box.response as? HTTPURLResponse
        switch answer?.statusCode ?? 0 {
        case 200..<300: break
        case 300..<400: throw FitError("That website sends the app somewhere it may not go.")
        case 401: throw FitError("That page needs a password.")
        case 404, 410: throw FitError("That page is not there any more.")
        case 403, 429, 503: throw FitError("That website does not let apps in, or wants a pause. Try again later.")
        default: throw FitError("\(url.host ?? "The website") has a problem right now.")
        }
        guard let data = box.data, data.count <= most else { throw FitError("That page is too large.") }
        return Page(data: data, at: answer?.url ?? url, type: (answer?.mimeType ?? "").lowercased())
    }

    /// Pages may not send the app to machines at home.
    static func isPublic(_ url: URL) -> Bool {
        guard let host = url.host?.lowercased(), host.contains("."), !host.contains(":") else { return false }
        if [".local", ".localhost", ".lan", ".internal", ".home.arpa"].contains(where: host.hasSuffix) { return false }
        // An address of numbers is never needed for a website.
        return host.split(separator: ".").last?.first?.isLetter == true
    }

    private final class Box: @unchecked Sendable {
        var data: Data?
        var response: URLResponse?
        var error: Error?
    }

    private final class Doorman: NSObject, URLSessionTaskDelegate, @unchecked Sendable {
        func urlSession(_ session: URLSession, task: URLSessionTask, willPerformHTTPRedirection response: HTTPURLResponse,
                        newRequest request: URLRequest, completionHandler: @escaping (URLRequest?) -> Void) {
            let outside = task.originalRequest?.url.map(Net.isPublic) ?? true
            let next = request.url.map(Net.isPublic) ?? false
            completionHandler(!outside || next ? request : nil)
        }
    }

    private static let session = connect()

    private static func connect() -> URLSession {
        let setup = URLSessionConfiguration.default
        setup.waitsForConnectivity = false
        return URLSession(configuration: setup, delegate: Doorman(), delegateQueue: nil)
    }
}

/// Files from the web that stay on the phone, so that nothing is fetched twice. iOS may clear them away when space is short.
enum Kept {
    private static let folder: URL = {
        let url = FileManager.default.urls(for: .cachesDirectory, in: .userDomainMask)[0].appendingPathComponent("kept", isDirectory: true)
        try? FileManager.default.createDirectory(at: url, withIntermediateDirectories: true)
        DispatchQueue.global(qos: .utility).async { tidy(url) }
        return url
    }()

    static func file(_ address: String) -> URL {
        folder.appendingPathComponent(SHA256.hash(data: Data(address.utf8)).map { String(format: "%02x", $0) }.joined())
    }

    /// Never on the main thread.
    static func data(_ address: String, most: Int = 30 << 20, wait: TimeInterval = 25) throws -> Data {
        let place = file(address)
        if let kept = try? Data(contentsOf: place), !kept.isEmpty { return kept }
        let fresh = try Net.get(address, most: most, wait: wait).data
        try? fresh.write(to: place, options: .atomic)
        return fresh
    }

    /// An answer that may change: kept for a week. A server that hangs is asked again soon, over a new connection.
    static func answer(_ address: String) throws -> Data {
        let place = file(address)
        if let day = (try? place.resourceValues(forKeys: [.contentModificationDateKey]))?.contentModificationDate, day.timeIntervalSinceNow > -7 * 86400,
           let kept = try? Data(contentsOf: place), !kept.isEmpty { return kept }
        let fresh: Data
        if let quick = try? Net.get(address, wait: 5).data { fresh = quick } else { fresh = try Net.get(address, wait: 12, anew: true).data }
        try? fresh.write(to: place, options: .atomic)
        return fresh
    }

    /// 150 MB at most, the oldest go first.
    private static func tidy(_ folder: URL) {
        let keys: Set<URLResourceKey> = [.fileSizeKey, .contentModificationDateKey]
        let files = ((try? FileManager.default.contentsOfDirectory(at: folder, includingPropertiesForKeys: Array(keys))) ?? []).compactMap { url -> (URL, Int, Date)? in
            guard let about = try? url.resourceValues(forKeys: keys) else { return nil }
            return (url, about.fileSize ?? 0, about.contentModificationDate ?? .distantPast)
        }
        var room = 150 << 20
        for (url, size, _) in files.sorted(by: { $0.2 > $1.2 }) {
            room -= size
            if room < 0 { try? FileManager.default.removeItem(at: url) }
        }
    }
}

/// Pictures for the screen: fetched several at a time, made no larger than they are shown, and kept.
final class PictureStore: @unchecked Sendable {
    static let shared = PictureStore()

    private let ready = NSCache<NSString, CGImage>()
    private let queue = OperationQueue()
    private let lock = NSLock()
    private var waiting: [String: [CheckedContinuation<CGImage?, Never>]] = [:]

    private init() {
        ready.totalCostLimit = 120 << 20
        queue.maxConcurrentOperationCount = 8
        queue.qualityOfService = .userInitiated
    }

    private static func key(_ address: String, _ side: Int) -> String { "\(side) \(address)" }

    /// At once, if it is in memory.
    func now(_ address: String, side: Int) -> CGImage? { ready.object(forKey: Self.key(address, side) as NSString) }

    func picture(_ address: String, side: Int) async -> CGImage? {
        guard !address.isEmpty else { return nil }
        if let made = now(address, side: side) { return made }
        let key = Self.key(address, side)
        return await withCheckedContinuation { asker in
            lock.lock()
            let first = waiting[key] == nil
            waiting[key, default: []].append(asker)
            lock.unlock()
            guard first else { return }
            queue.addOperation {
                let made = (try? Kept.data(address)).flatMap { Self.small($0, side: side) }
                if let made { self.ready.setObject(made, forKey: key as NSString, cost: made.bytesPerRow * made.height) }
                self.lock.lock()
                let askers = self.waiting.removeValue(forKey: key) ?? []
                self.lock.unlock()
                askers.forEach { $0.resume(returning: made) }
            }
        }
    }

    /// Before it is on the screen.
    func ahead(_ addresses: [String], side: Int) {
        for address in addresses where now(address, side: side) == nil { Task { _ = await picture(address, side: side) } }
    }

    static func small(_ raw: Data, side: Int) -> CGImage? {
        guard let source = CGImageSourceCreateWithData(raw as CFData, nil) else { return nil }
        return CGImageSourceCreateThumbnailAtIndex(source, 0, [kCGImageSourceCreateThumbnailFromImageAlways: true, kCGImageSourceCreateThumbnailWithTransform: true,
                                                               kCGImageSourceShouldCacheImmediately: true, kCGImageSourceThumbnailMaxPixelSize: side] as CFDictionary)
    }
}

/// A page from the web becomes a small book; a link to a book is simply that book.
enum Article {
    static func fetch(_ address: String) throws -> (name: String, data: Data) {
        let trimmed = address.trimmingCharacters(in: .whitespacesAndNewlines)
        let page = try Net.get(trimmed.contains("://") ? trimmed : "https://" + trimmed, most: 150 << 20, wait: 60)
        let ends = ["application/epub+zip": "epub", "application/pdf": "pdf", "text/plain": "txt", "image/jpeg": "jpg", "image/png": "png", "image/webp": "webp"]
        let last = page.at.lastPathComponent
        let known = (try? FileFit.kind(of: last)) != nil && !["html", "htm", "xhtml"].contains((last as NSString).pathExtension.lowercased())
        if let end = ends[page.type] { return (known ? last : FileFit.fileName((last as NSString).deletingPathExtension) + "." + end, page.data) }
        if known, !page.type.contains("html") { return (last, page.data) }
        return try book(page.text, at: page.at) { try? Net.get($0, referer: page.at.absoluteString, most: 6 << 20, wait: 15).data }
    }

    static func book(_ html: String, at: URL, picture: (String) -> Data?) throws -> (name: String, data: Data) {
        let title = meta("og:title", html) ?? BookMaker.element("title", in: html).map(HTMLText.decode) ?? at.host ?? "Page"
        var body = heart(html)
        body = pictures(in: body, at: at, picture: picture)
        let clean = title.trimmingCharacters(in: .whitespacesAndNewlines)
        let heading = body.range(of: "<h1", options: .caseInsensitive) == nil ? "<h1>\(BookMaker.escape(clean))</h1>" : ""
        let whole = "<html><head><title>\(BookMaker.escape(clean))</title></head><body>\(heading)<p><i>\(BookMaker.escape(at.host ?? ""))</i></p>\(body)</body></html>"
        guard words(in: body) > 60 else { throw FitError("There is hardly any text on that page. Some websites only show it in a browser.") }
        return (FileFit.fileName(clean) + ".html", Data(whole.utf8))
    }

    /// The part with the most words: an article, the main part, or everything.
    private static func heart(_ html: String) -> String {
        for tag in ["article", "main"] {
            let found = BookMaker.matches("(?is)<\(tag)\\b[^>]*>(.*?)</\(tag)>", in: html).max { $0.count < $1.count }
            if let found, words(in: found) > 150 { return found }
        }
        guard let start = html.range(of: "<body", options: .caseInsensitive) else { return html }
        return String(html[start.lowerBound...])
    }

    private static func words(in html: String) -> Int {
        html.replacingOccurrences(of: "(?is)<(script|style|nav|footer)\\b.*?</\\1>|<[^>]+>", with: " ", options: .regularExpression)
            .split(whereSeparator: \.isWhitespace).count
    }

    private static func meta(_ name: String, _ html: String) -> String? {
        let head = String(html.prefix(200_000))
        guard let expression = try? NSRegularExpression(pattern: "<meta[^>]+>", options: .caseInsensitive) else { return nil }
        for match in expression.matches(in: head, range: NSRange(head.startIndex..., in: head)) {
            guard let range = Range(match.range, in: head) else { continue }
            let tag = String(head[range])
            if BookMaker.attribute("property", in: tag) == name || BookMaker.attribute("name", in: tag) == name,
               let content = BookMaker.attribute("content", in: tag), !content.isEmpty { return HTMLText.decode(content) }
        }
        return nil
    }

    /// Pictures are put into the page itself, a dozen at most.
    private static func pictures(in html: String, at: URL, picture: (String) -> Data?) -> String {
        guard let expression = try? NSRegularExpression(pattern: "<img\\b[^>]*>", options: .caseInsensitive) else { return html }
        var out = "", from = html.startIndex, count = 0
        for match in expression.matches(in: html, range: NSRange(html.startIndex..., in: html)) {
            guard let range = Range(match.range, in: html), range.lowerBound >= from else { continue }
            out += html[from..<range.lowerBound]
            from = range.upperBound
            guard count < 12 else { continue }
            let tag = String(html[range])
            let source = ["data-src", "data-original", "src"].lazy.compactMap { BookMaker.attribute($0, in: tag) }.first { !$0.isEmpty && !$0.hasPrefix("data:") }
            guard let source, !source.lowercased().contains(".svg"), let full = URL(string: HTMLText.decode(source), relativeTo: at)?.absoluteString,
                  let raw = picture(full), let info = CGImageSourceCreateWithData(raw as CFData, nil) else { continue }
            let size = BookMaker.pixels(info)
            guard size.0 >= 200, size.1 >= 120, let small = BookMaker.jpeg(raw) else { continue }
            out += "<img src=\"data:image/jpeg;base64,\(small.base64EncodedString())\">"
            count += 1
        }
        return out + html[from...]
    }
}

/// Comic pages the reader draws quickly: grey, no larger than it can use, and long strips cut into screens.
enum Comic {
    static func pages(_ raw: Data) -> [Data] {
        guard let source = CGImageSourceCreateWithData(raw as CFData, nil) else { return [] }
        let (width, height) = BookMaker.pixels(source)
        guard width > 0, height > 0, width * height < 120_000_000 else { return [] }
        if Double(height) > Double(width) * 2.6 { return strip(source, width, height) }
        let most = width > height ? (1400.0, 1000.0) : (800.0, 1300.0)
        let scale = min(1, most.0 / Double(width), most.1 / Double(height))
        return BookMaker.jpeg(raw, most: max(1, Int((Double(max(width, height)) * scale).rounded()))).map { [$0] } ?? []
    }

    private static func strip(_ source: CGImageSource, _ width: Int, _ height: Int) -> [Data] {
        guard let image = CGImageSourceCreateImageAtIndex(source, 0, nil) else { return [] }
        let high = Double(height) * 480 / Double(width)
        var out: [Data] = [], top = 0.0
        while top < high {
            var cut = min(800, high - top)
            if high - top - cut < 120 { cut = high - top }  // no crumb at the end
            let rows = Int(cut.rounded(.up))
            guard rows > 0, let ctx = CGContext(data: nil, width: 480, height: rows, bitsPerComponent: 8, bytesPerRow: 0,
                                                space: CGColorSpaceCreateDeviceGray(), bitmapInfo: CGImageAlphaInfo.none.rawValue) else { break }
            ctx.setFillColor(gray: 1, alpha: 1)
            ctx.fill(CGRect(x: 0, y: 0, width: 480, height: rows))
            ctx.interpolationQuality = .high
            // Drawing starts at the bottom, so the strip is hung with its cut at the top.
            ctx.draw(image, in: CGRect(x: 0, y: Double(rows) - high + top, width: 480, height: high))
            if let part = ctx.makeImage(), let small = BookMaker.encode(part, .jpeg) { out.append(small) }
            top += cut
        }
        return out
    }

    /// Any set of pictures as one comic file.
    static func file(_ pictures: [Data], each: (Int) throws -> Void = { _ in }) throws -> (data: Data, first: Data) {
        var zip = ZipWriter(), count = 0, first: Data?
        for (i, raw) in pictures.enumerated() {
            autoreleasepool {
                for page in pages(raw) {
                    count += 1
                    zip.add(String(format: "%04d.jpg", count), page, pack: false)
                    if first == nil { first = page }
                }
            }
            try each(i + 1)
        }
        guard let first else { throw FitError("There are no pictures in it that can be read.") }
        return (zip.finish(), first)
    }

    /// A comic archive, page by page in its own order.
    static func refit(_ archive: Data) throws -> (data: Data, first: Data) {
        guard let zip = ZipReader(archive) else { throw FitError("This comic is damaged: it cannot be opened.") }
        let names = zip.entries.filter { entry in
            let name = (entry.name as NSString).lastPathComponent
            return !name.hasPrefix(".") && !entry.name.hasPrefix("__MACOSX") && FileFit.pictures.contains((name as NSString).pathExtension.lowercased())
        }.sorted { $0.name.localizedStandardCompare($1.name) == .orderedAscending }
        var out = ZipWriter(), count = 0, first: Data?
        for entry in names {
            autoreleasepool {
                for page in zip.read(entry).map(pages) ?? [] {
                    count += 1
                    out.add(String(format: "%04d.jpg", count), page, pack: false)
                    if first == nil { first = page }
                }
            }
        }
        guard let first else { throw FitError("There are no pictures in this file.") }
        return (out.finish(), first)
    }
}
