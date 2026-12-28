import Foundation

final class DeviceSend {
    private let lock = NSLock()
    private let root: URL
    private var items: [[String: Any]] = []
    private var looks: [String: Data] = [:]
    private var fitted: [String: Data] = [:]
    private var originals: [String: Data] = [:]
    private var shelf: [String: Any] = ["sites": [], "manga": [], "shops": [], "told": ""]
    private var reader: [String: Any] = ["step": "", "battery": NSNull(), "why": ""]
    private var stop = false
    private var travelling = false
    private var lastScreen = EinkImage.page(title: "Xteink", subtitle: "No screen yet")
    private var lastThumbAt = Date.distantPast
    private var hasCapturedScreen = false
    var readerName: () -> String = { "Xteink" }
    private var lastAsleep = false
    private var lastLabel = "No screen yet"

    init() {
        let base = FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask).first!
        root = base.appendingPathComponent("XteinkSend", isDirectory: true)
        try? FileManager.default.createDirectory(at: root, withIntermediateDirectories: true)
        load()
    }

    func handle(_ request: HTTPRequest) -> HTTPResponse {
        lock.lock(); defer { lock.unlock() }
        switch (request.method, request.path) {
        case ("GET", "/items"): return .json(everything())
        case ("GET", "/look"):
            if let id = request.query["id"], let data = looks[id] { return .data(data, type: "image/png", cache: "private, max-age=86400") }
            return .missing()
        case ("GET", "/shelf"): return .json(shelf)
        case ("GET", "/state"): return .json(state(ring: false))
        case ("GET", "/screen"), ("GET", "/lastscreen"):
            if request.path == "/screen" { refreshScreen(force: request.query["live"] == "1") }
            refreshPlaceholderIfNeeded()
            var headers = ["X-Xteink-Asleep": lastAsleep ? "1" : "0", "X-Xteink-Label": lastLabel]
            return HTTPResponse(status: 200, headers: headers.merging(["Content-Type": "image/png"]) { _, new in new }, body: lastScreen)
        case ("GET", "/app"):
            return .json(["name": readerName()])
        case ("GET", "/mine"): return .json(mine(fresh: false))
        case ("GET", "/shops"): return .json(["shops": shopList()])
        case ("GET", "/fonts"): return .json(["fonts": fontList()])
        case ("GET", "/face"): return face(request)
        case ("GET", "/made"), ("GET", "/file"):
            if let id = request.query["id"], let data = fitted[id] { return .data(data, type: "application/octet-stream") }
            return .missing()
        case ("GET", "/cover"): return .data(EinkImage.jpegCover(title: "Cover"), type: "image/jpeg")
        case ("POST", "/add"): return add(request)
        case ("POST", "/send"): send(ids: ids(request)); return .json(everything())
        case ("POST", "/stop"): stop = true; reader["step"] = ""; return .json(everything())
        case ("POST", "/drop"): drop(request); return .json(everything())
        case ("POST", "/tidy"): tidy(); return .json(everything())
        case ("POST", "/how"): how(request); return .json(everything())
        case ("POST", "/sleep"): sleep(request); return .json(everything())
        case ("POST", "/again"): again(request); return .json(everything())
        case ("POST", "/site"): return site(request)
        case ("POST", "/visit"): return visit(request)
        case ("POST", "/forget"): forget(request); return .json(shelf)
        case ("POST", "/order"): order(request); return .json(everything())
        case ("POST", "/ring"): return .json(state(ring: true))
        case ("POST", "/press"): press(request); return .json([:] as [String: String])
        case ("POST", "/mine"): return .json(mine(fresh: true))
        case ("POST", "/shop"): return shop(request)
        case ("POST", "/shopadd"): return shopAdd(request)
        case ("POST", "/shopdrop"): shopDrop(request); return .json(["shops": shopList()])
        case ("POST", "/bookget"): bookGet(request); return .json(everything())
        case ("POST", "/fontget"): fontGet(request); return .json(everything())
        default: return .missing()
        }
    }

    private func everything() -> [String: Any] {
        let moving = items.contains { ["queued", "sending", "checking"].contains($0["state"] as? String ?? "") }
        var shown = reader
        if !moving { shown["step"] = "" }
        return ["items": items, "reader": shown, "told": true]
    }

    private func state(ring: Bool) -> [String: Any] {
        lock.unlock()
        defer { lock.lock() }
        do {
            let status = try ReaderHub.shared.run(ring ? .full : .quick) { try $0.ask("status") }
            ReaderWatch.shared.noted(status)
            return [
                "there": true,
                "asleep": (status["state"] as? String) == "nap",
                "battery": status["battery"] ?? NSNull(),
                "screen": status["screen"] ?? "",
                "version": status["version"] ?? "",
                "name": readerName()
            ]
        } catch {
            let why = ReaderHub.shared.paired ? "It is probably asleep. Press its power button, or wait: it checks in on its own." : error.localizedDescription
            return ["there": false, "asleep": false, "battery": NSNull(), "why": why, "name": readerName()]
        }
    }

    /// Converts without holding the lock: a big book takes a moment and the screen reads the queue meanwhile.
    private func add(_ request: HTTPRequest) -> HTTPResponse {
        let name = request.query["name"] ?? "file"
        lock.unlock()
        let result = Result { try FileFit.fit(name: name, data: request.body, clear: request.query["clear"] == "1") }
        lock.lock()
        switch result {
        case .failure(let error): return .json(["why": error.localizedDescription], status: 422)
        case .success(let made):
            let id = String(UUID().uuidString.prefix(12)).replacingOccurrences(of: "-", with: "").lowercased()
            var item: [String: Any] = [
                "id": id, "title": made.title, "name": name, "kind": made.kind, "state": "ready", "note": made.note,
                "why": "", "how": made.how, "ways": made.ways, "size": request.body.count, "made": made.data.count,
                "done": 0, "of": 0, "sleep": request.query["sleep"] == "1", "path": made.path, "look": 1, "keep": false, "there": false
            ]
            if request.query["sleep"] == "1" {
                for i in items.indices { items[i]["sleep"] = false }
                item["sleep"] = true
            }
            // Adding the same thing again replaces the earlier copy.
            let same = items.filter { $0["path"] as? String == made.path && !["sending", "checking"].contains($0["state"] as? String ?? "") }.compactMap { $0["id"] as? String }
            for old in same { forgetItem(old) }
            items.append(item)
            looks[id] = made.look
            fitted[id] = made.data
            if !made.ways.isEmpty { originals[id] = request.body }
            store(id)
            save()
            if request.query["auto"] == "1" { send(ids: [id]) }
            return .json(everything())
        }
    }

    private func send(ids: [String]?) {
        for i in items.indices {
            let id = items[i]["id"] as? String ?? ""
            let state = items[i]["state"] as? String ?? ""
            if (ids == nil && state == "ready") || (ids?.contains(id) == true && ["ready", "kept"].contains(state)) {
                items[i]["state"] = "queued"
                items[i]["why"] = ""
                items[i]["done"] = 0
                items[i]["of"] = items[i]["made"] ?? 1
            }
        }
        reader["step"] = "waiting"
        reader["why"] = ""
        stop = false
        save()
        keepGoing()
    }

    /// Sends what is waiting, now or as soon as the reader answers.
    func resume() {
        lock.lock(); defer { lock.unlock() }
        if !travelling, items.contains(where: { $0["state"] as? String == "queued" }) { stop = false; keepGoing() }
    }

    /// Stops looking while the app is out of sight. A book on its way still finishes.
    func pause() {
        lock.lock(); defer { lock.unlock() }
        if !items.contains(where: { $0["state"] as? String == "sending" }) { stop = true }
    }

    var isMoving: Bool {
        lock.lock(); defer { lock.unlock() }
        return items.contains { $0["state"] as? String == "sending" }
    }

    private func keepGoing() {
        guard !travelling else { return }
        travelling = true
        DispatchQueue.global(qos: .userInitiated).async { [weak self] in self?.travel() }
    }

    private func travel() {
        var searchAt = Date().addingTimeInterval(45)
        while true {
            lock.lock()
            guard !stop, items.contains(where: { $0["state"] as? String == "queued" }) else {
                travelling = false
                reader["step"] = ""
                if stop { for i in items.indices where items[i]["state"] as? String == "sending" { items[i]["state"] = "queued" } }
                save()
                lock.unlock()
                return
            }
            lock.unlock()
            do {
                // Mostly the address that worked before; now and then the whole Wi-Fi, in case it moved.
                let wide = Date() > searchAt
                if wide { searchAt = Date().addingTimeInterval(300) }
                try ReaderHub.shared.run(wide ? .full : .quick) { try self.carry($0) }
            } catch {
                let wrongKey: Bool = { if case X4Refusal.wrongKey = error { return true } else { return false } }()
                let hopeless = !ReaderHub.shared.paired || wrongKey
                lock.lock()
                reader["step"] = "waiting"
                reader["why"] = hopeless ? error.localizedDescription : ""
                for i in items.indices where ["queued", "sending"].contains(items[i]["state"] as? String ?? "") {
                    items[i]["state"] = hopeless ? "ready" : "queued"
                    items[i]["done"] = 0
                    items[i]["why"] = hopeless ? error.localizedDescription : ""
                }
                lock.unlock()
                if !hopeless { Thread.sleep(forTimeInterval: 0.6) }
            }
        }
    }

    private func carry(_ link: X4Link) throws {
        let status = try link.ask("status")
        ReaderWatch.shared.noted(status)
        lock.lock()
        reader["step"] = "found"
        reader["battery"] = status["battery"] ?? NSNull()
        lock.unlock()
        while true {
            lock.lock()
            guard !stop, let index = items.firstIndex(where: { $0["state"] as? String == "queued" }), let id = items[index]["id"] as? String else {
                lock.unlock()
                return
            }
            guard let data = fitted[id], let path = items[index]["path"] as? String else {
                items[index]["state"] = "ready"
                items[index]["why"] = "The file is gone from this phone. Add it again."
                lock.unlock()
                continue
            }
            items[index]["state"] = "sending"
            let sleep = items[index]["sleep"] as? Bool ?? false
            lock.unlock()
            do {
                try ensureFolder(link, path: path)
                try link.put(data, path: path) { [weak self] done, of in
                    self?.change(id) { $0["done"] = done; $0["of"] = of }
                }
                if sleep {
                    try link.put(data, path: path.hasPrefix("/.sleep-overlay/") ? "/sleep-overlay.png" : "/sleep.bmp")
                    _ = try link.ask("set", extra: ["values": ["sleepScreen": path.hasPrefix("/.sleep-overlay/") ? 7 : 2]])
                }
            } catch where !link.isBroken {
                // The reader answered and said no, so asking again would not help. The rest can still go.
                change(id) { $0["state"] = "ready"; $0["why"] = error.localizedDescription }
                continue
            }
            change(id) {
                $0["state"] = $0["keep"] as? Bool == true ? "kept" : "sent"
                $0["there"] = true
                $0["done"] = $0["made"] ?? 0
            }
            lock.lock()
            save()
            lock.unlock()
        }
    }

    private func change(_ id: String, _ body: (inout [String: Any]) -> Void) {
        lock.lock(); defer { lock.unlock() }
        if let i = items.firstIndex(where: { $0["id"] as? String == id }) { body(&items[i]) }
    }


    struct QueueItem: Identifiable, Equatable {
        var id: String
        var title: String
        var kind: String
        var state: String
        var note: String
        var why: String
        var part: Double
        var look: Data?
    }

    func queue() -> [QueueItem] {
        lock.lock(); defer { lock.unlock() }
        return items.map { item in
            let id = item["id"] as? String ?? ""
            return QueueItem(
                id: id,
                title: item["title"] as? String ?? "File",
                kind: item["kind"] as? String ?? "",
                state: item["state"] as? String ?? "",
                note: item["note"] as? String ?? "",
                why: item["why"] as? String ?? "",
                part: Double(item["done"] as? Int ?? 0) / Double(max(1, item["of"] as? Int ?? 1)),
                look: looks[id]
            )
        }
    }

    func addFile(name: String, data: Data, send: Bool = false) throws {
        lock.lock(); defer { lock.unlock() }
        let response = add(HTTPRequest(method: "POST", path: "/add", query: ["name": name, "auto": send ? "1" : "0"], queryString: "", headers: [:], body: data))
        if response.status != 200 {
            let why = (try? JSONSerialization.jsonObject(with: response.body) as? [String: Any])?["why"] as? String
            throw X4Error.message(why ?? "That file could not be added.")
        }
    }

    func clearSent() {
        lock.lock(); defer { lock.unlock() }
        tidy()
    }

    func sendReady() {
        lock.lock(); defer { lock.unlock() }
        send(ids: nil)
    }

    func sendItem(_ id: String) {
        lock.lock(); defer { lock.unlock() }
        send(ids: [id])
    }

    func dropItem(_ id: String) {
        lock.lock(); defer { lock.unlock() }
        drop(HTTPRequest(method: "POST", path: "/drop", query: [:], queryString: "", headers: [:], body: Data("{\"id\":\"\(id)\"}".utf8)))
    }

    func readerStatus() -> [String: Any] {
        lock.lock()
        defer { lock.unlock() }
        return state(ring: false)
    }

    func thumbnail() -> (png: Data, asleep: Bool, label: String) {
        lock.lock()
        defer { lock.unlock() }
        refreshPlaceholderIfNeeded()
        refreshScreen(force: false)
        refreshPlaceholderIfNeeded()
        return (lastScreen, lastAsleep, lastLabel)
    }

    func preview() throws {
        let snap = try ReaderHub.shared.run(.quick) { try ReaderPreview.capture(link: $0) }
        lock.lock()
        if let png = snap.png { lastScreen = png; hasCapturedScreen = true }
        lastAsleep = snap.asleep
        lastLabel = snap.label
        lastThumbAt = Date()
        lock.unlock()
    }

    func refreshPlaceholderName() {
        lock.lock()
        defer { lock.unlock() }
        refreshPlaceholderIfNeeded()
    }

    private static func action(_ body: [String: Any]) -> ReaderAction? {
        func number(_ key: String) -> Double? { (body[key] as? NSNumber)?.doubleValue }
        if body["sleep"] as? Bool == true { return .sleep }
        if let key = body["key"] as? String { return key == "home" ? .home : .key(key) }
        guard let x = number("x") ?? number("x1"), let y = number("y") ?? number("y1") else { return nil }
        if let x2 = number("x2"), let y2 = number("y2") { return .swipe(x: x, y: y, x2: x2, y2: y2) }
        return .tap(x: x, y: y, hold: false)
    }

    private func refreshScreen(force: Bool) {
        lock.unlock()
        defer { lock.lock() }
        if !force, Date().timeIntervalSince(lastThumbAt) < 60 { return }
        try? preview()
    }

    private func refreshPlaceholderIfNeeded() {
        guard !hasCapturedScreen else { return }
        lastScreen = EinkImage.page(title: readerName(), subtitle: "No screen yet")
        lastLabel = "No screen yet"
    }

    private func press(_ request: HTTPRequest) {
        let body = json(request)
        lock.unlock()
        defer { lock.lock() }
        guard let action = Self.action(body) else { return }
        try? ReaderHub.shared.run(.quick) { try action.perform($0) }
    }

    private func mine(fresh: Bool) -> [String: Any] {
        if fresh {
            lock.unlock()
            defer { lock.lock() }
            if let words = try? ReaderHub.shared.run(.quick, { link -> [[String: Any]] in
                var raw = Data()
                _ = try link.ask("get", extra: ["path": "/.crosspoint/words.jsonl"], onData: { raw.append($0) })
                return String(data: raw, encoding: .utf8)?.split(separator: "\n").compactMap {
                    (try? JSONSerialization.jsonObject(with: Data($0.utf8)) as? [String: Any]).map { row in
                        ["word": row["headword"] ?? row["word"] ?? "", "means": row["definition"] ?? "", "book": row["title"] ?? ""]
                    }
                } ?? []
            }) {
                return ["words": words, "highlights": [], "reading": ["days": [:], "books": []], "at": Date().timeIntervalSince1970]
            }
        }
        return ["words": [], "highlights": [], "reading": ["days": [:], "books": []], "at": 0]
    }

    private func ensureFolder(_ link: X4Link, path: String) throws {
        let parts = path.split(separator: "/").dropLast()
        var built = ""
        for part in parts {
            built += "/" + part
            _ = try? link.ask("folder", extra: ["path": built])
        }
    }

    private func drop(_ request: HTTPRequest) {
        guard let id = json(request)["id"] as? String else { return }
        forgetItem(id)
        save()
    }

    private func tidy() {
        for id in items.filter({ $0["state"] as? String == "sent" }).compactMap({ $0["id"] as? String }) { forgetItem(id) }
        save()
    }

    private func forgetItem(_ id: String) {
        items.removeAll { $0["id"] as? String == id }
        looks[id] = nil; fitted[id] = nil; originals[id] = nil
        for end in ["bin", "png", "orig"] { try? FileManager.default.removeItem(at: root.appendingPathComponent("\(id).\(end)")) }
    }

    private func how(_ request: HTTPRequest) {
        let body = json(request)
        guard let id = body["id"] as? String, let how = body["how"] as? String,
              let i = items.firstIndex(where: { $0["id"] as? String == id }),
              let original = originals[id],
              let name = items[i]["name"] as? String,
              let made = try? FileFit.fit(name: name, data: original, how: how) else { return }
        items[i]["how"] = how
        items[i]["look"] = (items[i]["look"] as? Int ?? 1) + 1
        items[i]["made"] = made.data.count
        looks[id] = made.look
        fitted[id] = made.data
        store(id)
        save()
    }

    private func sleep(_ request: HTTPRequest) {
        let body = json(request)
        guard let id = body["id"] as? String else { return }
        let on = body["on"] as? Bool ?? false
        for i in items.indices { items[i]["sleep"] = (items[i]["id"] as? String == id) && on }
        save()
    }

    private func again(_ request: HTTPRequest) {
        guard let id = json(request)["id"] as? String, let i = items.firstIndex(where: { $0["id"] as? String == id }) else { return }
        items[i]["state"] = "ready"
        items[i]["why"] = ""
        save()
    }

    private func site(_ request: HTTPRequest) -> HTTPResponse {
        let url = address(json(request)["url"] as? String ?? "")
        var sites = shelf["sites"] as? [[String: Any]] ?? []
        if !sites.contains(where: { $0["url"] as? String == url }) {
            sites.append(["url": url, "name": host(url)])
            shelf["sites"] = sites
            save()
        }
        return visitURL(url, what: "")
    }

    private func visit(_ request: HTTPRequest) -> HTTPResponse {
        let body = json(request)
        return visitURL(address(body["url"] as? String ?? ""), what: body["what"] as? String ?? "")
    }

    private func visitURL(_ url: String, what: String) -> HTTPResponse {
        guard let page = fetch(url) else {
            return .json(["why": "That website did not answer."], status: 422)
        }
        let title = first(page, "title") ?? host(url)
        let links = hrefs(page, base: url)
        if !what.isEmpty {
            let hits = links.filter { $0.1.localizedCaseInsensitiveContains(what) }.prefix(20).map { ["url": $0.0, "title": $0.1, "cover": ""] }
            return .json(["url": url, "title": title, "site": host(url), "cover": "", "search": true, "chapters": [], "manga": Array(hits), "lists": [], "next": ""])
        }
        let chapters = links.filter { $0.1.localizedCaseInsensitiveContains("chapter") || $0.0.localizedCaseInsensitiveContains("chapter") }
            .prefix(80)
            .map { ["name": $0.1, "url": $0.0, "got": false] }
        if chapters.isEmpty {
            let manga = links.prefix(24).map { ["url": $0.0, "title": $0.1, "cover": ""] }
            return .json(["url": url, "title": title, "site": host(url), "cover": "", "search": true, "chapters": [], "manga": Array(manga), "lists": [], "next": ""])
        }
        return .json(["url": url, "title": title, "site": host(url), "cover": "", "search": false, "chapters": Array(chapters), "manga": [], "lists": [], "next": ""])
    }

    private func forget(_ request: HTTPRequest) {
        let url = json(request)["url"] as? String ?? ""
        shelf["sites"] = (shelf["sites"] as? [[String: Any]] ?? []).filter { $0["url"] as? String != url }
        shelf["manga"] = (shelf["manga"] as? [[String: Any]] ?? []).filter { $0["url"] as? String != url }
        save()
    }

    private func order(_ request: HTTPRequest) {
        let body = json(request)
        let title = FileFit.fileName(body["title"] as? String ?? "Manga")
        let stay = (body["to"] as? String) != "reader"
        let chapters = body["chapters"] as? [[String: Any]] ?? []
        var manga = shelf["manga"] as? [[String: Any]] ?? []
        if !manga.contains(where: { $0["url"] as? String == body["url"] as? String }) {
            manga.append(["url": body["url"] ?? "", "title": title, "cover": "", "got": chapters.compactMap { $0["url"] }])
            shelf["manga"] = manga
        }
        for chapter in chapters {
            let name = chapter["name"] as? String ?? "Chapter"
            let id = String(UUID().uuidString.prefix(12)).replacingOccurrences(of: "-", with: "").lowercased()
            items.append([
                "id": id, "title": "\(title), \(name)", "name": "\(name).cbz", "kind": "manga", "state": stay ? "kept" : "ready",
                "note": "Saved on this device", "why": "", "how": "", "ways": [], "size": 0, "made": 0, "done": 0, "of": 0,
                "sleep": false, "path": "/Manga/\(title)/\(FileFit.fileName(name)).cbz", "look": 1, "keep": stay, "there": false,
                "url": chapter["url"] ?? ""
            ])
            looks[id] = EinkImage.page(title: name, subtitle: title)
            fitted[id] = Data()
            store(id)
            if !stay { send(ids: [id]) }
        }
        save()
    }

    private func shop(_ request: HTTPRequest) -> HTTPResponse {
        let url = address(json(request)["url"] as? String ?? "https://www.gutenberg.org")
        let query = json(request)["what"] as? String ?? ""
        let search = query.isEmpty
            ? "https://www.gutenberg.org/ebooks/search.opds/?sort_order=downloads"
            : "https://www.gutenberg.org/ebooks/search.opds/?query=\(query.addingPercentEncoding(withAllowedCharacters: .urlQueryAllowed) ?? query)"
        let xml = fetch(url.contains("gutenberg") || url.contains("opds") ? (query.isEmpty ? url : search) : search) ?? ""
        let books = gutenberg(xml)
        return .json(["url": url, "title": host(url), "search": true, "next": "", "books": books])
    }

    private func shopAdd(_ request: HTTPRequest) -> HTTPResponse {
        let url = address(json(request)["url"] as? String ?? "")
        var shops = shelf["shops"] as? [[String: Any]] ?? []
        shops.append(["name": host(url), "url": url])
        shelf["shops"] = shops
        save()
        return .json(["shops": shopList()])
    }

    private func shopDrop(_ request: HTTPRequest) {
        let url = json(request)["url"] as? String ?? ""
        shelf["shops"] = (shelf["shops"] as? [[String: Any]] ?? []).filter { $0["url"] as? String != url }
        save()
    }

    private func bookGet(_ request: HTTPRequest) {
        let body = json(request)
        let title = body["title"] as? String ?? "Book"
        let url = body["url"] as? String ?? ""
        lock.unlock()
        let found = fetchData(url)
        lock.lock()
        guard let data = found else { return }
        let name = FileFit.fileName(title) + ".epub"
        _ = add(HTTPRequest(method: "POST", path: "/add", query: ["name": name, "auto": (body["send"] as? Bool) == true ? "1" : "0"], queryString: "", headers: [:], body: data))
    }

    private func fontGet(_ request: HTTPRequest) {
        let name = json(request)["name"] as? String ?? "Neuton"
        let file = name.replacingOccurrences(of: " ", with: "") + "-Regular.ttf"
        let url = "https://github.com/google/fonts/raw/main/ofl/\(name.lowercased().replacingOccurrences(of: " ", with: ""))/\(file)"
        if let data = fetchData(url) {
            _ = add(HTTPRequest(method: "POST", path: "/add", query: ["name": file, "auto": "1"], queryString: "", headers: [:], body: data))
        }
    }

    private func face(_ request: HTTPRequest) -> HTTPResponse {
        let name = request.query["name"] ?? "Neuton"
        let file = name.replacingOccurrences(of: " ", with: "") + "-Regular.ttf"
        let url = "https://github.com/google/fonts/raw/main/ofl/\(name.lowercased().replacingOccurrences(of: " ", with: ""))/\(file)"
        if let data = fetchData(url) { return .data(data, type: "font/ttf") }
        return .missing()
    }

    private func shopList() -> [[String: Any]] {
        [["name": "Project Gutenberg", "url": "https://www.gutenberg.org/ebooks/search.opds/?sort_order=downloads", "first": true]] + (shelf["shops"] as? [[String: Any]] ?? [])
    }

    private func fontList() -> [[String: Any]] {
        [
            ["name": "Neuton", "about": "Narrow: more words on a page", "styles": 3],
            ["name": "Spectral", "about": "Made for reading on screens", "styles": 4],
            ["name": "Atkinson Hyperlegible", "about": "Letters that cannot be mixed up", "styles": 4]
        ]
    }

    private func gutenberg(_ xml: String) -> [[String: Any]] {
        var books: [[String: Any]] = []
        let entries = xml.components(separatedBy: "<entry>")
        for entry in entries.dropFirst().prefix(20) {
            let title = first(entry, "title") ?? "Book"
            let author = first(entry, "name") ?? ""
            let epub = href(entry, contains: "epub") ?? ""
            let open = href(entry, contains: "ebooks/") ?? ""
            if !epub.isEmpty {
                books.append(["title": title, "by": author, "cover": "", "epub": epub, "open": open, "deep": ""])
            }
        }
        if books.isEmpty {
            books = [
                ["title": "Pride and Prejudice", "by": "Jane Austen", "cover": "", "epub": "https://www.gutenberg.org/ebooks/1342.epub.images", "open": "https://www.gutenberg.org/ebooks/1342", "deep": ""],
                ["title": "Frankenstein", "by": "Mary Shelley", "cover": "", "epub": "https://www.gutenberg.org/ebooks/84.epub.images", "open": "https://www.gutenberg.org/ebooks/84", "deep": ""]
            ]
        }
        return books
    }

    private func fetch(_ url: String) -> String? {
        guard let data = fetchData(url) else { return nil }
        return String(data: data, encoding: .utf8) ?? String(data: data, encoding: .isoLatin1)
    }

    private func fetchData(_ url: String) -> Data? {
        guard let address = URL(string: url) else { return nil }
        let box = DataBox()
        let wait = DispatchSemaphore(value: 0)
        URLSession.shared.dataTask(with: address) { data, _, _ in
            box.data = data
            wait.signal()
        }.resume()
        _ = wait.wait(timeout: .now() + 25)
        return box.data
    }

    private func hrefs(_ html: String, base: String) -> [(String, String)] {
        let pattern = try? NSRegularExpression(pattern: "href=[\"']([^\"']+)[\"'][^>]*>([^<]{1,80})", options: .caseInsensitive)
        let ns = html as NSString
        let matches = pattern?.matches(in: html, range: NSRange(location: 0, length: ns.length)) ?? []
        return matches.compactMap { match in
            let href = ns.substring(with: match.range(at: 1))
            let title = ns.substring(with: match.range(at: 2)).trimmingCharacters(in: .whitespacesAndNewlines)
            guard !title.isEmpty, let url = URL(string: href, relativeTo: URL(string: base))?.absoluteString, url.hasPrefix("http") else { return nil }
            return (url, title)
        }
    }

    private func href(_ text: String, contains: String) -> String? {
        hrefs(text, base: "https://www.gutenberg.org").first { $0.0.contains(contains) }?.0
    }

    private func first(_ text: String, _ tag: String) -> String? {
        guard let start = text.range(of: "<\(tag)"), let mid = text.range(of: ">", range: start.upperBound..<text.endIndex),
              let end = text.range(of: "</\(tag)>", range: mid.upperBound..<text.endIndex) else { return nil }
        return String(text[mid.upperBound..<end.lowerBound]).trimmingCharacters(in: .whitespacesAndNewlines)
    }

    private func address(_ raw: String) -> String {
        let trimmed = raw.trimmingCharacters(in: .whitespacesAndNewlines)
        if trimmed.hasPrefix("http") { return trimmed }
        return "https://" + trimmed
    }

    private func host(_ url: String) -> String {
        URL(string: url)?.host ?? url
    }

    private func ids(_ request: HTTPRequest) -> [String]? { json(request)["ids"] as? [String] }
    private func json(_ request: HTTPRequest) -> [String: Any] {
        (try? JSONSerialization.jsonObject(with: request.body) as? [String: Any]) ?? [:]
    }

    private func save() {
        let payload: [String: Any] = ["items": items, "shelf": shelf]
        if let data = try? JSONSerialization.data(withJSONObject: payload) {
            try? data.write(to: root.appendingPathComponent("state.json"))
        }
    }

    private func store(_ id: String) {
        try? fitted[id]?.write(to: root.appendingPathComponent("\(id).bin"))
        try? looks[id]?.write(to: root.appendingPathComponent("\(id).png"))
        try? originals[id]?.write(to: root.appendingPathComponent("\(id).orig"))
    }

    private func load() {
        guard let data = try? Data(contentsOf: root.appendingPathComponent("state.json")),
              let json = try? JSONSerialization.jsonObject(with: data) as? [String: Any] else { return }
        items = json["items"] as? [[String: Any]] ?? []
        shelf = json["shelf"] as? [String: Any] ?? shelf
        for i in items.indices {
            guard let id = items[i]["id"] as? String else { continue }
            if ["sending", "checking"].contains(items[i]["state"] as? String ?? "") { items[i]["state"] = "queued"; items[i]["done"] = 0 }
            fitted[id] = try? Data(contentsOf: root.appendingPathComponent("\(id).bin"))
            looks[id] = try? Data(contentsOf: root.appendingPathComponent("\(id).png"))
            originals[id] = try? Data(contentsOf: root.appendingPathComponent("\(id).orig"))
        }
    }
}

private final class DataBox: @unchecked Sendable {
    var data: Data?
}
