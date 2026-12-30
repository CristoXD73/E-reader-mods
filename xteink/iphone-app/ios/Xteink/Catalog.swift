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

/// Pictures out of copyright, from the Cleveland Museum of Art's open collection (CC0).
enum Museum {
    struct Work: Identifiable, Hashable { var id: Int; var title: String; var by: String; var picture: String; var large: String }

    static let themes = ["Hokusai", "Hiroshige", "Moon", "Landscape", "Sea", "Flowers", "Birds", "Cat", "Skull", "Night", "Architecture", "Portrait"]

    static func look(_ what: String, from: Int) throws -> [Work] {
        var parts = URLComponents(string: "https://openaccess-api.clevelandart.org/api/artworks/")!
        parts.queryItems = [("q", what), ("cc0", "1"), ("has_image", "1"), ("limit", "40"), ("skip", String(from)), ("fields", "id,title,creators,images")].map { URLQueryItem(name: $0.0, value: $0.1) }
        let page = try Net.get(parts.url!.absoluteString)
        return try works(page.data)
    }

    static func works(_ raw: Data) throws -> [Work] {
        guard let all = (try? JSONSerialization.jsonObject(with: raw) as? [String: Any])?["data"] as? [[String: Any]] else { throw FitError("The museum does not answer right now.") }
        return all.compactMap { one in
            guard let id = (one["id"] as? NSNumber)?.intValue, let images = one["images"] as? [String: Any], let web = images["web"] as? [String: Any], let url = web["url"] as? String else { return nil }
            func number(_ key: String) -> Double { Double("\(web[key] ?? "")") ?? 0 }
            // Wide pictures lose too much on a tall screen.
            guard number("width") <= number("height") * 1.25 else { return nil }
            let by = ((one["creators"] as? [[String: Any]])?.first?["description"] as? String ?? "").components(separatedBy: " (").first ?? ""
            return Work(id: id, title: one["title"] as? String ?? "Untitled", by: by, picture: url, large: (images["print"] as? [String: Any])?["url"] as? String ?? url)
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

    func fetch() throws -> [(name: String, data: Data)] {
        try styles.map { style in
            let file = "\(start)-\(style).ttf"
            return (file, try Net.get("https://raw.githubusercontent.com/google/fonts/main/ofl/\(folder)/\(file)", wait: 40).data)
        }
    }
}
