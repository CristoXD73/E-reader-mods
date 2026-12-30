import Foundation

/// What the reader wrote down by itself: reading time, words looked up and highlights. Manga do not count as reading time.
struct ReadingLog: Codable, Equatable {
    struct Word: Codable, Hashable { var word = "", means = "", book = "" }
    struct Mark: Codable, Hashable { var text = "", book = "" }
    struct Book: Codable, Hashable { var title = "", secs = 0, to = 0 }
    struct Reading: Codable, Equatable { var days: [String: Int] = [:]; var books: [Book] = [] }

    var words: [Word] = []
    var highlights: [Mark] = []
    var reading = Reading()
    var at: Double = 0

    static func words(_ raw: Data) -> [Word] {
        var out: [Word] = []
        for row in rows(raw) {
            guard let word = (row["headword"] as? String).flatMap({ $0.isEmpty ? nil : $0 }) ?? row["word"] as? String, !word.isEmpty else { continue }
            let plain = (row["definition"] as? String ?? "").replacingOccurrences(of: "<[^>]+>", with: " ", options: .regularExpression)
            let means = HTMLText.decode(plain).split(whereSeparator: \.isWhitespace).joined(separator: " ")
            out.removeAll { $0.word == word }
            out.append(Word(word: word, means: String(means.prefix(600)), book: row["title"] as? String ?? ""))
        }
        return out.reversed()
    }

    /// Kindle's way: title, place, empty line, words, a row of =.
    static func highlights(_ raw: Data) -> [Mark] {
        let text = BookMaker.text(raw).replacingOccurrences(of: "\r\n", with: "\n").replacingOccurrences(of: "={8,}\n?", with: "\u{1}", options: .regularExpression)
        return text.split(separator: "\u{1}").compactMap { part -> Mark? in
            let lines = part.trimmingCharacters(in: .whitespacesAndNewlines).components(separatedBy: "\n").map { $0.trimmingCharacters(in: .whitespaces) }
            let said = lines.dropFirst(2).filter { !$0.isEmpty }.joined(separator: " ")
            guard !said.isEmpty, let title = lines.first else { return nil }
            return Mark(text: String(said.prefix(900)), book: title.trimmingCharacters(in: CharacterSet(charactersIn: "\u{feff}")))
        }.reversed()
    }

    static func reading(_ raw: Data) -> Reading {
        var out = Reading(), books: [String: Book] = [:]
        for row in rows(raw) {
            guard let start = (row["start"] as? NSNumber)?.intValue, let secs = (row["secs"] as? NSNumber)?.intValue else { continue }
            let path = (row["path"] as? String ?? "").lowercased()
            if path.hasPrefix("/manga/") || path.hasSuffix(".cbz") || path.hasSuffix(".cbr") { continue }
            let zone = (row["tz"] as? NSNumber)?.intValue ?? 0
            out.days[day(Date(timeIntervalSince1970: Double(start + zone * 60))), default: 0] += secs
            let title = (row["title"] as? String).flatMap { $0.isEmpty ? nil : $0 } ?? path
            var book = books[title] ?? Book(title: title)
            book.secs += secs
            book.to = max(book.to, ((row["to"] as? NSNumber)?.intValue ?? 0) / 100)
            books[title] = book
        }
        out.books = Array(books.values.sorted { $0.secs == $1.secs ? $0.title < $1.title : $0.secs > $1.secs }.prefix(50))
        return out
    }

    private static func rows(_ raw: Data) -> [[String: Any]] {
        raw.split(separator: 10).compactMap { try? JSONSerialization.jsonObject(with: Data($0)) as? [String: Any] }
    }

    private static func day(_ date: Date) -> String { DayName.format(date, TimeZone(secondsFromGMT: 0)!) }
}

/// "2026-12-30", whatever calendar the phone uses.
enum DayName {
    static func format(_ date: Date, _ zone: TimeZone = .current) -> String {
        var calendar = Calendar(identifier: .gregorian)
        calendar.timeZone = zone
        let c = calendar.dateComponents([.year, .month, .day], from: date)
        return String(format: "%04d-%02d-%02d", c.year ?? 0, c.month ?? 0, c.day ?? 0)
    }
}

final class ReadingStore: ObservableObject {
    static let shared = ReadingStore()

    @Published private(set) var log = ReadingLog()
    @Published private(set) var busy = false
    @Published private(set) var why = ""

    private static let file = FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask)[0].appendingPathComponent("reading.json")

    private init() {
        if let raw = try? Data(contentsOf: Self.file), let kept = try? JSONDecoder().decode(ReadingLog.self, from: raw) { log = kept }
        #if DEBUG
        if UserDefaults.standard.bool(forKey: "demo") { log = .demo }
        #endif
    }

    /// For the tools, which draw it.
    func json() -> Data { (try? JSONEncoder().encode(DispatchQueue.main.sync { log })) ?? Data("{}".utf8) }

    func refresh(quietly: Bool = false) {
        guard !busy else { return }
        busy = true
        if !quietly { why = "" }
        DispatchQueue.global(qos: .userInitiated).async {
            var problem = ""
            do { try self.fetch(quietly ? .quick : .full) } catch { problem = error.localizedDescription }
            DispatchQueue.main.async { self.busy = false; if !quietly { self.why = problem } }
        }
    }

    /// Never on the main thread.
    func fetch(_ search: ReaderHub.Search) throws {
        let new = try ReaderHub.shared.run(search) { link -> ReadingLog in
            func file(_ path: String) throws -> Data {
                do { return try link.get(path) } catch {
                    if link.isBroken { throw error }
                    return Data()  // there is none yet
                }
            }
            return ReadingLog(words: ReadingLog.words(try file("/vocabulary.jsonl")), highlights: ReadingLog.highlights(try file("/My Clippings.txt")),
                              reading: ReadingLog.reading(try file("/.crosspoint/reading_sessions.jsonl")), at: Date().timeIntervalSince1970)
        }
        try? FileManager.default.createDirectory(at: Self.file.deletingLastPathComponent(), withIntermediateDirectories: true)
        try? JSONEncoder().encode(new).write(to: Self.file, options: .atomic)
        DispatchQueue.main.async { self.log = new }
    }
}

#if DEBUG
extension ReadingLog {
    /// Made up, for the pictures that are taken while building.
    static var demo: ReadingLog {
        var out = ReadingLog(words: [Word(word: "laconic", means: "Using few words.", book: "Middlemarch"), Word(word: "susurrus", means: "A whispering or rustling sound.", book: "Walden")],
                             highlights: [Mark(text: "I am no bird; and no net ensnares me.", book: "Jane Eyre")], at: Date().timeIntervalSince1970)
        for i in 0..<120 where (i * 7) % 5 != 0 { out.reading.days[DayName.format(Date().addingTimeInterval(Double(-i) * 86400))] = 400 + (i * 947) % 3600 }
        out.reading.books = [Book(title: "Middlemarch", secs: 41_000, to: 62), Book(title: "Walden", secs: 12_400, to: 100)]
        return out
    }
}
#endif
