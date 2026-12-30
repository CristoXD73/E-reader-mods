import CoreText
import Foundation

struct StoreBook: Identifiable, Hashable {
    var id: String { title + by + epub + open + deep }
    var title = ""
    var by = ""
    var cover = ""
    var epub = ""   // the file itself
    var open = ""   // another shelf
    var deep = ""   // the page that knows the file
}

/// Book catalogues that speak OPDS: Project Gutenberg, and a Calibre library of one's own.
enum Catalog {
    struct Shelf { var url = ""; var title = ""; var next = ""; var search = ""; var books: [StoreBook] = [] }

    static let gutenberg = "https://www.gutenberg.org/ebooks/search.opds/?sort_order=downloads"
    private static let gutenbergSearch = "https://www.gutenberg.org/ebooks/search.opds/?query={searchTerms}"

    static let subjects: [(name: String, url: String)] = [("Popular", gutenberg), ("New", "https://www.gutenberg.org/ebooks/search.opds/?sort_order=release_date")]
        + [("Science fiction", "science fiction"), ("Horror", "horror"), ("Mystery", "detective"), ("Adventure", "adventure"), ("Love", "love stories"), ("Philosophy", "philosophy"),
           ("Poetry", "poetry"), ("History", "history"), ("For children", "children"), ("Short stories", "short stories")].map { ($0.0, fill(gutenbergSearch, "subject:" + $0.1)) }

    static func fill(_ template: String, _ what: String) -> String {
        var allowed = CharacterSet.alphanumerics
        allowed.insert(charactersIn: "-._~")
        return template.replacingOccurrences(of: "\\{searchTerms\\??\\}", with: NSRegularExpression.escapedTemplate(for: what.addingPercentEncoding(withAllowedCharacters: allowed) ?? what), options: .regularExpression)
            .replacingOccurrences(of: "\\{[^}]*\\}", with: "", options: .regularExpression)
    }

    /// `home` lets it reach a library on one's own Wi-Fi.
    static func look(_ url: String, home: Bool = false) throws -> Shelf {
        let page = try Net.get(url, home: home)
        guard page.data.prefix(4096).range(of: Data("<feed".utf8)) != nil else { throw FitError("This is not a book catalogue. Look for its OPDS address.") }
        let feed = Feed(at: page.at)
        guard feed.walk(page.data) else { throw FitError("This catalogue is damaged.") }
        feed.shelf.url = page.at.absoluteString
        if page.at.host == "www.gutenberg.org" { feed.shelf.search = gutenbergSearch } else if !feed.about.isEmpty, feed.shelf.search.isEmpty { feed.shelf.search = template(feed.about, home: home) }
        return feed.shelf
    }

    static func search(_ shelf: Shelf, _ what: String, home: Bool = false) throws -> Shelf {
        guard !shelf.search.isEmpty else { throw FitError("This catalogue cannot be searched.") }
        return try look(fill(shelf.search, what), home: home)
    }

    static func fetch(_ book: StoreBook, home: Bool = false) throws -> (name: String, data: Data) {
        var file = book.epub
        if file.isEmpty, !book.deep.isEmpty { file = try look(book.deep, home: home).books.first { !$0.epub.isEmpty }?.epub ?? "" }
        guard !file.isEmpty else { throw FitError("There is no EPUB of this book.") }
        let page = try Net.get(file, most: 150 << 20, wait: 60, home: home)
        guard page.data.starts(with: Data("PK".utf8)) else { throw FitError("The library sent a web page instead of the book. Try again later.") }
        return (FileFit.fileName(book.title) + ".epub", page.data)
    }

    private static func template(_ url: String, home: Bool) -> String {
        guard let page = try? Net.get(url, most: 1 << 18, home: home) else { return "" }
        let found = Description()
        _ = found.walk(page.data)
        return URL(string: found.best.replacingOccurrences(of: "{", with: "%7B").replacingOccurrences(of: "}", with: "%7D"), relativeTo: page.at)?.absoluteString.removingPercentEncoding ?? ""
    }

    private final class Description: XMLWalk {
        var best = ""
        override func opened(_ name: String, _ attributes: [String: String]) {
            if name == "Url", best.isEmpty, attributes["type"]?.contains("atom") == true { best = attributes["template"] ?? "" }
        }
    }

    private final class Feed: XMLWalk {
        var shelf = Shelf()
        var about = ""
        private let at: URL
        private var book: StoreBook?
        private var words = ""
        private var content = ""

        init(at: URL) { self.at = at }

        private func full(_ to: String) -> String { URL(string: to, relativeTo: at)?.absoluteString ?? "" }

        override func opened(_ name: String, _ attributes: [String: String]) {
            words = ""
            if name == "entry" { book = StoreBook(); content = ""; return }
            guard name == "link", let href = attributes["href"] else { return }
            let rel = attributes["rel"] ?? "", kind = attributes["type"] ?? ""
            if book == nil {
                if rel == "next" { shelf.next = full(href) }
                if rel == "search" {
                    if href.contains("{") { shelf.search = full(href.replacingOccurrences(of: "{", with: "%7B").replacingOccurrences(of: "}", with: "%7D")).replacingOccurrences(of: "%7B", with: "{").replacingOccurrences(of: "%7D", with: "}") } else { about = full(href) }
                }
                return
            }
            if rel.contains("opds-spec.org/image") {
                if !href.hasPrefix("data:"), book?.cover.isEmpty == true || rel.contains("thumbnail") { book?.cover = full(href) }
            } else if rel.contains("opds-spec.org/acquisition"), kind.contains("epub+zip") {
                if book?.epub.isEmpty == true, !["/buy", "/borrow", "/sample"].contains(where: rel.hasSuffix) { book?.epub = full(href) }
            } else if kind.contains("atom+xml"), !rel.contains("acquisition"), book?.open.isEmpty == true { book?.open = full(href) }
        }

        override func said(_ text: String) { words += text }

        override func closed(_ name: String) {
            let text = words.split(whereSeparator: \.isWhitespace).joined(separator: " ")
            words = ""
            guard var one = book else {
                if name == "title", shelf.title.isEmpty { shelf.title = text }
                return
            }
            switch name {
            case "title": if one.title.isEmpty { one.title = text }
            case "name": one.by += (one.by.isEmpty ? "" : ", ") + text
            case "content", "summary": if content.isEmpty { content = text }
            case "entry":
                if one.by.isEmpty { one.by = String(content.prefix(80)) }
                if one.epub.isEmpty, one.open.range(of: "/ebooks/\\d+\\.opds$", options: .regularExpression) != nil { one.deep = one.open; one.open = "" }
                if let number = BookMaker.matches("^https://www\\.gutenberg\\.org/ebooks/(\\d+)\\.opds$", in: one.deep).first {
                    one.cover = "https://www.gutenberg.org/cache/epub/\(number)/pg\(number).cover.medium.jpg"
                }
                if !one.title.isEmpty, !(one.epub + one.open + one.deep).isEmpty { shelf.books.append(one) }
                book = nil
                return
            default: break
            }
            book = one
        }
    }
}

/// Free pictures of three collections. Each has its own server, and they are asked at the same time.
enum Museum: String, CaseIterable {
    case cleveland, wellcome, nasa

    /// `picture` is for lists, `large` for the reader. `shape` is width by height.
    struct Work: Identifiable, Hashable { var id: String; var title: String; var by: String; var picture: String; var large: String; var shape: Double }
    struct Page { var works: [Work]; var more: Bool }
    struct Theme { var name: String; var ask: [Museum: String] }

    /// Every subject goes to the collections that are good at it.
    static let themes: [Theme] = [
        Theme(name: "Hokusai", ask: [.cleveland: "Hokusai"]), Theme(name: "Hiroshige", ask: [.cleveland: "Hiroshige"]),
        Theme(name: "Moon", ask: [.cleveland: "moon", .nasa: "full moon"]), Theme(name: "Space", ask: [.nasa: "nebula"]), Theme(name: "Galaxies", ask: [.nasa: "galaxy"]),
        Theme(name: "Landscape", ask: [.cleveland: "landscape"]), Theme(name: "Sea", ask: [.cleveland: "sea", .wellcome: "sea"]),
        Theme(name: "Flowers", ask: [.cleveland: "flowers", .wellcome: "botanical flower"]), Theme(name: "Birds", ask: [.cleveland: "birds", .wellcome: "birds engraving"]),
        Theme(name: "Cat", ask: [.cleveland: "cat"]), Theme(name: "Skull", ask: [.wellcome: "skull", .cleveland: "skull"]), Theme(name: "Anatomy", ask: [.wellcome: "anatomy"]),
        Theme(name: "Saturn", ask: [.nasa: "saturn"]), Theme(name: "Night", ask: [.cleveland: "night"]), Theme(name: "Architecture", ask: [.cleveland: "architecture"]),
        Theme(name: "Portrait", ask: [.cleveland: "portrait"])
    ]

    private static let count = 40

    /// The first page of every subject comes with the app (tools/museums.py), so that nobody waits for a server to begin.
    private static let ready: [String: [String: Any]] = {
        guard let url = Bundle.main.resourceURL?.appendingPathComponent("Web/send/museums.json"), let raw = try? Data(contentsOf: url) else { return [:] }
        return (try? JSONSerialization.jsonObject(with: raw)) as? [String: [String: Any]] ?? [:]
    }()

    func readyPage(_ what: String) -> Page? { Self.ready["\(rawValue)|\(what)"].flatMap { try? read($0) } }

    /// `page` counts from 0.
    func look(_ what: String, page: Int) throws -> Page {
        if page == 0, let first = readyPage(what), !first.works.isEmpty { return first }
        let address: String, ask: [(String, String)]
        switch self {
        case .cleveland:
            address = "https://openaccess-api.clevelandart.org/api/artworks/"
            ask = [("q", what), ("cc0", "1"), ("has_image", "1"), ("limit", String(Self.count)), ("skip", String(page * Self.count)), ("fields", "id,title,creators,images")]
        case .wellcome:
            address = "https://api.wellcomecollection.org/catalogue/v2/images"
            ask = [("query", what), ("pageSize", String(Self.count)), ("page", String(page + 1)), ("locations.license", "pdm,cc-0")]
        case .nasa:
            address = "https://images-api.nasa.gov/search"
            ask = [("q", what), ("media_type", "image"), ("page_size", String(Self.count)), ("page", String(page + 1))]
        }
        var parts = URLComponents(string: address)!
        parts.queryItems = ask.map { URLQueryItem(name: $0.0, value: $0.1) }
        // A plus sign would be read as a space.
        parts.percentEncodedQuery = parts.percentEncodedQuery?.replacingOccurrences(of: "+", with: "%2B")
        let whole = parts.url!.absoluteString
        do { return try read(Kept.answer(whole)) } catch {
            try? FileManager.default.removeItem(at: Kept.file(whole))  // an answer nobody can read is not kept
            throw error
        }
    }

    /// Wide pictures lose too much on a tall screen and are left out.
    func read(_ raw: Data) throws -> Page {
        guard let top = try? JSONSerialization.jsonObject(with: raw) as? [String: Any] else { throw FitError("The collection does not answer right now.") }
        return try read(top)
    }

    private func read(_ top: [String: Any]) throws -> Page {
        let rows: [[String: Any]]?
        switch self {
        case .cleveland: rows = top["data"] as? [[String: Any]]
        case .wellcome: rows = top["results"] as? [[String: Any]]
        case .nasa: rows = (top["collection"] as? [String: Any])?["items"] as? [[String: Any]]
        }
        guard let rows else { throw FitError("The collection does not answer right now.") }
        return Page(works: rows.compactMap(work).filter { $0.shape > 0.2 && $0.shape <= 1.25 }, more: rows.count == Self.count)
    }

    private func work(_ one: [String: Any]) -> Work? {
        func number(_ any: Any?) -> Double { Double("\(any ?? "")") ?? 0 }
        switch self {
        case .cleveland:
            guard let id = one["id"] as? NSNumber, let web = (one["images"] as? [String: Any])?["web"] as? [String: Any], let url = web["url"] as? String, number(web["height"]) > 0 else { return nil }
            let by = ((one["creators"] as? [[String: Any]])?.first?["description"] as? String ?? "").components(separatedBy: " (").first ?? ""
            return Work(id: "c\(id)", title: one["title"] as? String ?? "Untitled", by: by, picture: url, large: url, shape: number(web["width"]) / number(web["height"]))
        case .wellcome:
            guard let id = one["id"] as? String, let info = (one["thumbnail"] as? [String: Any])?["url"] as? String, info.hasSuffix("/info.json") else { return nil }
            let at = String(info.dropLast("/info.json".count))
            return Work(id: "w\(id)", title: (one["source"] as? [String: Any])?["title"] as? String ?? "Untitled", by: "Wellcome Collection",
                        picture: at + "/full/500,/0/default.jpg", large: at + "/full/1000,/0/default.jpg", shape: number(one["aspectRatio"]))
        case .nasa:
            guard let about = (one["data"] as? [[String: Any]])?.first, let id = about["nasa_id"] as? String else { return nil }
            let sizes = (one["links"] as? [[String: Any]] ?? []).compactMap { link -> (String, Double, Double)? in
                guard let url = link["href"] as? String, url.lowercased().hasSuffix(".jpg"), number(link["height"]) > 0, number(link["width"]) > 0 else { return nil }
                return (url, number(link["width"]), number(link["height"]))
            }.sorted { $0.1 < $1.1 }
            guard let small = sizes.first(where: { $0.1 >= 400 }) ?? sizes.last, let big = sizes.first(where: { $0.1 >= 700 && $0.2 >= 800 }) ?? sizes.last else { return nil }
            return Work(id: "n" + id, title: about["title"] as? String ?? "Untitled", by: "NASA", picture: small.0, large: big.0, shape: small.1 / small.2)
        }
    }
}

/// Free typefaces that read well on e-ink (SIL Open Font License), from Google Fonts.
struct FreeFont: Identifiable {
    var id: String { name }
    var name: String, folder: String, start: String, about: String
    var styles = ["Regular", "Bold", "Italic", "BoldItalic"]

    static let all = [
        FreeFont(name: "Spectral", folder: "spectral", start: "Spectral", about: "Made for reading on screens"),
        FreeFont(name: "Crimson Text", folder: "crimsontext", start: "CrimsonText", about: "Like an old printed novel"),
        FreeFont(name: "PT Serif", folder: "ptserif", start: "PT_Serif-Web", about: "Strong and clear"),
        FreeFont(name: "Gentium Book Plus", folder: "gentiumbookplus", start: "GentiumBookPlus", about: "A little heavier, good on e-ink"),
        FreeFont(name: "Atkinson Hyperlegible", folder: "atkinsonhyperlegible", start: "AtkinsonHyperlegible", about: "Letters that cannot be mixed up"),
        FreeFont(name: "IBM Plex Serif", folder: "ibmplexserif", start: "IBMPlexSerif", about: "Modern, with firm edges"),
        FreeFont(name: "Zilla Slab", folder: "zillaslab", start: "ZillaSlab", about: "Thick feet, easy in small sizes"),
        FreeFont(name: "Neuton", folder: "neuton", start: "Neuton", about: "Narrow: more words on a page", styles: ["Regular", "Bold", "Italic"]),
        FreeFont(name: "Cardo", folder: "cardo", start: "Cardo", about: "Classic, for old books", styles: ["Regular", "Bold", "Italic"]),
        FreeFont(name: "Alegreya Sans", folder: "alegreyasans", start: "AlegreyaSans", about: "Warm, without feet"),
        FreeFont(name: "Fira Sans", folder: "firasans", start: "FiraSans", about: "Plain and open"),
        FreeFont(name: "Andika", folder: "andika", start: "Andika", about: "For learning to read"),
        FreeFont(name: "Charis SIL", folder: "charissil", start: "CharisSIL", about: "Sturdy, made for poor printers"),
        FreeFont(name: "Comic Neue", folder: "comicneue", start: "ComicNeue", about: "Loose handwriting"),
        FreeFont(name: "Courier Prime", folder: "courierprime", start: "CourierPrime", about: "A typewriter")
    ]

    func fetch() throws -> [(name: String, data: Data)] { try styles.map { ("\(start)-\($0).ttf", try file($0)) } }

    /// Never on the main thread.
    func file(_ style: String = "Regular") throws -> Data {
        try Kept.data("https://raw.githubusercontent.com/google/fonts/main/ofl/\(folder)/\(start)-\(style).ttf", wait: 40)
    }

    static func face(_ data: Data) -> CTFontDescriptor? { CTFontManagerCreateFontDescriptorFromData(data as CFData) }
}
