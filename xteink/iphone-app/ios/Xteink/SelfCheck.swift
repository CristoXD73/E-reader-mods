#if DEBUG
import CoreGraphics
import CoreText
import Foundation
import ImageIO

/// Tries the app's own parts on a virtual iPhone while it is being built; the reader itself is never needed.
/// Started with `-check 1`. The answers go to Documents/check.txt.
enum SelfCheck {
    private static var lines: [String] = []

    static func run(_ send: DeviceSend) {
        DispatchQueue.global().async {
            pictures()
            comics(send)
            reading()
            pages()
            calling()
            internet()
            daily(send)
            let good = lines.allSatisfy { $0.hasPrefix("ok") }
            let text = (lines + [good ? "ALL GOOD (\(lines.count))" : "SOMETHING IS WRONG"]).joined(separator: "\n") + "\n"
            try? Data(text.utf8).write(to: FileManager.default.urls(for: .documentDirectory, in: .userDomainMask)[0].appendingPathComponent("check.txt"))
        }
    }

    private static func say(_ what: String, _ good: Bool, _ more: String = "") { lines.append("\(good ? "ok " : "BAD") \(what)\(more.isEmpty ? "" : " (\(more))")") }

    private static func attempt(_ what: String, _ body: () throws -> (Bool, String)) {
        do { let (good, more) = try body(); say(what, good, more) } catch { say(what, false, error.localizedDescription) }
    }

    /// Grey from black at the left to white at the right.
    private static func ramp(_ width: Int, _ height: Int) -> Data {
        EinkImage.grayPNG(width: width, height: height, pixels: (0..<width * height).map { UInt8($0 % width * 255 / max(1, width - 1)) })
    }

    private static func pictures() {
        attempt("a photo becomes a wallpaper with mixed greys") {
            let made = try FileFit.fit(name: "Ramp.png", data: ramp(960, 1600))
            let body = [UInt8](made.data.dropFirst(70))
            var changes = 0
            for x in 1..<120 where body[400 * 120 + x] != body[400 * 120 + x - 1] { changes += 1 }
            return (made.data.count == 70 + 120 * 800 && made.path == "/wallpapers/Ramp.bmp" && changes > 20, "\(made.data.count) bytes, \(changes) changes")
        }
        attempt("a drawing stays plain") {
            let body = [UInt8](try FileFit.fit(name: "Ramp.png", data: ramp(960, 1600), plain: true).data.dropFirst(70))
            var changes = 0
            for x in 1..<120 where body[400 * 120 + x] != body[400 * 120 + x - 1] { changes += 1 }
            return (changes < 9 && body[400 * 120] == 0 && body[400 * 120 + 119] == 255, "\(changes) changes")
        }
        attempt("a see-through picture stays see-through") {
            let ctx = CGContext(data: nil, width: 480, height: 800, bitsPerComponent: 8, bytesPerRow: 0, space: CGColorSpaceCreateDeviceRGB(), bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue)!
            ctx.setFillColor(red: 0, green: 0, blue: 0, alpha: 1)
            ctx.fill(CGRect(x: 0, y: 0, width: 480, height: 200))
            let made = try FileFit.fit(name: "Hole.png", data: EinkImage.png(from: ctx.makeImage()!), clear: true)
            let source = CGImageSourceCreateWithData(made.data as CFData, nil)!, image = CGImageSourceCreateImageAtIndex(source, 0, nil)!
            return (made.path == "/.sleep-overlay/Hole.png" && ![.none, .noneSkipLast, .noneSkipFirst].contains(image.alphaInfo), "alpha \(image.alphaInfo.rawValue)")
        }
    }

    /// A made-up shelf the way the reader sends it. Not in the app that goes out.
    static func shelf() -> X4Link.Shot? {
        guard let url = Bundle.main.resourceURL?.appendingPathComponent("ReaderApps/shelf.bin"), let raw = try? Data(contentsOf: url), raw.count == 96000 else { return nil }
        return X4Link.Shot(name: "Home", width: 800, height: 480, turn: 0, raw: raw, planes: 2)
    }

    private static func calling() {
        attempt("the reader's four greys arrive as four tones, in every way it can be turned") {
            // 8 x 2 points: black, dark, light, white, twice; the second row is all black.
            let low: [UInt8] = [0b01010101, 0], high: [UInt8] = [0b00110011, 0], want = EinkImage.tones([0, 43, 125, 255])
            var good = Set(want).count == 4 && want == want.sorted()
            for turn in 0..<4 {
                let made = try X4Link.points(X4Link.Shot(name: "", width: 8, height: 2, turn: turn, raw: Data(low + high), planes: 2))
                let first: [UInt8]
                switch turn {
                case 0: first = (0..<8).map { made.pixels[$0 * 2 + 1] }
                case 2: first = (0..<8).map { made.pixels[(7 - $0) * 2] }
                case 1: first = (0..<8).map { made.pixels[8 + 7 - $0] }
                default: first = (0..<8).map { made.pixels[$0] }
                }
                good = good && first == want + want
            }
            let old = try X4Link.points(X4Link.Shot(name: "", width: 8, height: 2, turn: 3, raw: Data(low)))
            return (good && old.pixels[0] == want[0] && old.pixels[1] == want[3], "\(want)")
        }
        attempt("a shelf becomes a sharp picture, quickly") {
            guard let shot = shelf() else { return (false, "no picture") }
            let from = Date(), png = try shot.png(), took = Date().timeIntervalSince(from)
            return (png.count > 20000 && took < 2, "\(png.count / 1024) KB in \(Int(took * 1000)) ms")
        }
        say("every app has a clip", ReaderShow.all.count == 10 && ReaderShow.all.allSatisfy { $0.frames.count >= 2 }, "\(ReaderShow.all.count) apps, \(ReaderShow.all.reduce(0) { $0 + $1.frames.count }) pictures")
        // The same numbers as scratch test of the reader's code: key 0...31, five-minute number 5995000.
        let key = Data((0..<32).map { UInt8($0) }), at = Date(timeIntervalSince1970: 5995000 * 300 + 7)
        let link = ReaderRadio.name(.link, key: key, at: at).map { String(format: "%02x", $0) }.joined()
        let wake = ReaderRadio.name(.wake, key: key, at: at).map { String(format: "%02x", $0) }.joined()
        say("the call is what the reader expects", link == "248bd73b29f8f815e72356ba29cb7fa1" && wake == "a8f0b5530c8f7299ae5c7a1f71f32f25", link + " " + wake)
        attempt("the location signal goes off and on again, and its key is never lost") {
            let secret = Data((0..<28).map { UInt8($0 + 1) })
            var card = ["/.crosspoint/findmy.key": secret]
            func get(_ path: String) throws -> Data { guard let data = card[path] else { throw X4Error.message("not there") }; return data }
            func change(_ on: Bool) throws { try DeviceFind.switchSignal(on, get: get, put: { card[$1] = $0 }) }
            try change(false); try change(false)
            let off = card["/.crosspoint/findmy.key"]?.count == 1 && card["/.crosspoint/findmy.off"] == secret
            try change(true); try change(true)
            return (off && card["/.crosspoint/findmy.key"] == secret, "")
        }
        say("the top shade of a white and a black picture", EinkImage.topShade(EinkImage.grayPNG(width: 480, height: 800, pixels: Array(repeating: 255, count: 384000))) > 0.98
            && EinkImage.topShade(EinkImage.grayPNG(width: 480, height: 800, pixels: Array(repeating: 0, count: 384000))) < 0.02)
    }

    private static func comics(_ send: DeviceSend) {
        attempt("a comic keeps its order and is made to fit") {
            var zip = ZipWriter()
            for name in ["10.png", "2.png", "1.png"] { zip.add(name, ramp(name == "1.png" ? 2000 : 1000, name == "10.png" ? 6000 : 1500)) }
            let made = try FileFit.fit(name: "One_Two.cbz", data: zip.finish())
            guard let out = ZipReader(made.data) else { return (false, "no archive") }
            let sizes = out.entries.compactMap { out.read($0) }.compactMap { CGImageSourceCreateWithData($0 as CFData, nil) }.map(BookMaker.pixels)
            // The strip of 1000 x 6000 becomes 480 x 2880: three screens and a rest.
            return (made.path == "/Manga/One Two.cbz" && sizes.count == 6 && sizes[0].0 > 1300 && sizes[1].0 <= 800 && sizes[2].0 == 480 && sizes[5].1 == 480, sizes.map { "\($0.0)x\($0.1)" }.joined(separator: " "))
        }
        attempt("no page may look into the home network") {
            let bad = ["http://192.168.0.19/", "http://localhost:80/", "http://reader.local/", "http://[::1]/", "http://2130706433/", "file:///etc/hosts"]
            return (bad.allSatisfy { (try? Net.get($0)) == nil } && Net.isPublic(URL(string: "https://www.gutenberg.org/")!), "")
        }
        attempt("orders without the app's own mark are refused") {
            (send.handle(HTTPRequest(method: "POST", path: "/fetch", query: [:], queryString: "", headers: [:], body: Data())).status == 403, "")
        }
    }

    private static func reading() {
        let log = "{\"start\":1798329600,\"tz\":-300,\"secs\":60,\"title\":\"T\",\"path\":\"/Books/t.epub\",\"to\":5000}\n{\"start\":1798329600,\"tz\":0,\"secs\":30,\"title\":\"T\",\"path\":\"/Books/t.epub\",\"to\":4000}\n{\"start\":1798329600,\"secs\":999,\"title\":\"M\",\"path\":\"/Manga/m/1.cbz\"}\nbroken\n"
        let read = ReadingLog.reading(Data(log.utf8))
        say("reading days, without manga", read.days == ["2026-12-26": 60, "2026-12-27": 30] && read.books == [.init(title: "T", secs: 90, to: 50)], "\(read.days)")
        let marks = ReadingLog.highlights(Data("Jane Eyre (Brontë)\r\n- Page 3\r\n\r\nI am no bird.\r\n==========\r\nB\r\n- Page 1\r\n\r\nTwo\r\n==========\r\n".utf8))
        say("highlights", marks.map(\.text) == ["Two", "I am no bird."] && marks.last?.book == "Jane Eyre (Brontë)")
        let words = ReadingLog.words(Data("{\"word\":\"ran\",\"headword\":\"run\",\"definition\":\"<b>to</b> go &amp; fast\",\"title\":\"T\"}\n".utf8))
        say("words", words == [.init(word: "run", means: "to go & fast", book: "T")], words.first?.means ?? "")
        let list = Data("{\"word\":\"ran\",\"headword\":\"run\"}\nbroken\n{\"word\":\"sea\"}\n{\"word\":\"runs\",\"headword\":\"run\"}\n".utf8)
        say("a deleted word leaves the others alone", ReadingLog.without(["run"], list) == Data("broken\n{\"word\":\"sea\"}\n".utf8) && ReadingLog.without(["x"], list) == list && ReadingLog.without(["sea", "run"], Data("{\"word\":\"sea\"}\n".utf8)).isEmpty)
        say("passwords stay out of the backup", Backup.isSecret("wifi.json") && Backup.isSecret("content.key") && Backup.isSecret("libby.json") && !Backup.isSecret("settings.json"))
    }

    private static func pages() {
        attempt("a web page becomes a book with its picture") {
            let story = String(repeating: "<p>The quick brown fox jumps over the lazy dog again and again.</p>", count: 30)
            let html = "<html><head><title>x</title><meta property=\"og:title\" content=\"Fox &amp; Dog\"></head><body><nav>Menu</nav><article>\(story)<img src=\"/a.png\" alt=\"\"></article><footer>Bye</footer></body></html>"
            var asked = ""
            let page = try Article.book(html, at: URL(string: "https://example.com/news/1")!) { asked = $0; return ramp(640, 480) }
            let made = try FileFit.fit(name: page.name, data: page.data)
            guard let book = ZipReader(made.data) else { return (false, "no book") }
            let text = book.entries.filter { $0.name.hasSuffix(".xhtml") }.compactMap { book.read($0) }.map { String(decoding: $0, as: UTF8.self) }.joined()
            return (made.title == "Fox & Dog" && asked == "https://example.com/a.png" && text.contains("quick brown") && !text.contains("Menu") && text.contains("<img"), made.path)
        }
        for name in ["make.html", "make.js", "manga.html", "ideas.js", "tiles/tools.json", "tiles/quote.png"] {
            let page = try? Net.get("http://127.0.0.1:18767/\(name)", home: true)
            say("the app gives out \(name)", (page?.data.count ?? 0) > 200)
        }
    }

    private static func internet() {
        attempt("the book store") {
            let shelf = try Catalog.look(Catalog.gutenberg)
            let found = try Catalog.search(shelf, "frankenstein")
            guard let book = found.books.first(where: { $0.title.lowercased().contains("frankenstein") && !($0.epub + $0.deep).isEmpty }) else { return (false, "\(shelf.books.count) books, not found") }
            let file = try Catalog.fetch(book), made = try FileFit.fit(name: file.name, data: file.data)
            return (shelf.books.count > 10 && !shelf.next.isEmpty && shelf.books.contains { $0.cover.hasPrefix("https") } && made.path.hasPrefix("/Books/"), "\(shelf.books.count) books, \(made.path)")
        }
        attempt("every subject begins at once") {
            let start = Date(), counts = Museum.themes.map { theme in theme.ask.reduce(0) { $0 + ($1.key.readyPage($1.value)?.works.count ?? 0) } }, took = Date().timeIntervalSince(start)
            return ((counts.min() ?? 0) >= 8 && took < 1, "\(counts) in \(Int(took * 1000)) ms")
        }
        for (museum, words) in [(Museum.cleveland, "hokusai"), (.wellcome, "skulls"), (.nasa, "galaxies")] {
            attempt("pictures from \(museum.rawValue)") {
                let start = Date(), page = try museum.look(words, page: 0), listed = Date().timeIntervalSince(start), second = try museum.look(words, page: 1)
                guard let one = page.works.first else { return (false, "nothing") }
                let small = PictureStore.small(try Kept.data(one.picture), side: 700)
                let made = try FileFit.fit(name: "a.jpg", data: Kept.data(one.large))
                let again = Date()
                _ = try Kept.data(one.large)
                let kept = Date().timeIntervalSince(again)
                return (page.works.count > 8 && Set(page.works.map(\.id)).isDisjoint(with: second.works.map(\.id)) && small != nil && max(small!.width, small!.height) <= 700 && made.data.count == 96_070 && kept < 0.1,
                        "\(page.works.count) pictures in \(String(format: "%.1f", listed)) s")
            }
        }
        attempt("every typeface can be drawn with itself") {
            let bad = FreeFont.all.filter { font in
                guard let raw = try? font.file(), let face = FreeFont.face(raw) else { return true }
                let family = CTFontCopyFamilyName(CTFontCreateWithFontDescriptor(face, 20, nil)) as String
                return !family.lowercased().hasPrefix(String(font.name.lowercased().prefix(4)))
            }
            return (bad.isEmpty, bad.isEmpty ? "\(FreeFont.all.count) typefaces" : bad.map(\.name).joined(separator: ", "))
        }
        attempt("a typeface goes to its own folder") {
            let files = try FreeFont.all[0].fetch(), paths = try files.map { try FileFit.fit(name: $0.name, data: $0.data).path }
            return (paths.count == 4 && paths[0] == "/fonts/Spectral/Spectral-Regular.ttf" && Set(paths).count == 4, paths.joined(separator: " "))
        }
        attempt("a page from the internet") {
            let page = try Article.fetch("https://en.wikipedia.org/wiki/Electronic_paper"), made = try FileFit.fit(name: page.name, data: page.data)
            return (made.title.contains("lectronic paper") && made.data.count > 20_000, "\(made.title), \(made.data.count) bytes")
        }
    }

    private static func daily(_ send: DeviceSend) {
        attempt("a new sleep screen every day") {
            defer { try? Daily.shared.set(id: "", name: "", days: []) }
            let today = DayName.format(Date())
            try Daily.shared.set(id: "quote", name: "Famous Quotes", days: [(today, ramp(480, 800))])
            Daily.shared.today(send)
            Daily.shared.today(send)
            let made = send.queue().filter { $0.title == "Every morning" }
            made.forEach { send.dropItem($0.id) }
            return (made.count == 1 && Daily.shared.state["until"] == today, "\(made.count) in the queue")
        }
        attempt("a chapter comes with all its pages") {
            let art = try Museum.cleveland.look("moon", page: 0).works.prefix(3).map(\.picture)
            let body: [String: Any] = ["url": "https://example.com/m", "title": "Check", "cover": art.first ?? "", "chapter": ["name": "Chapter 1", "url": "https://example.com/m/1"], "pages": Array(art), "referer": "", "send": false]
            let answer = send.handle(HTTPRequest(method: "POST", path: "/order", query: [:], queryString: "", headers: ["x-xteink": "1"], body: try JSONSerialization.data(withJSONObject: body)))
            var item: DeviceSend.QueueItem?
            for _ in 0..<120 {
                Thread.sleep(forTimeInterval: 0.5)
                item = send.queue().first { $0.title == "Check, Chapter 1" }
                if item?.state != "getting" { break }
            }
            let count = item.flatMap { send.file($0.id) }.flatMap { ZipReader($0.data) }?.entries.count ?? 0
            if let item { send.dropItem(item.id) }
            _ = send.handle(HTTPRequest(method: "POST", path: "/forget", query: [:], queryString: "", headers: ["x-xteink": "1"], body: Data("{\"url\":\"https://example.com/m\"}".utf8)))
            return (answer.status == 200 && item?.state == "kept" && count == art.count && count > 0, "\(item?.state ?? "gone"), \(count) pages. \(item?.why ?? "")")
        }
    }
}
#endif
