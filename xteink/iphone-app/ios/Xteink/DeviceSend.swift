import Foundation

final class DeviceSend {
    private let lock = NSLock()
    private let root: URL
    private var items: [[String: Any]] = []
    private var looks: [String: Data] = [:]
    private var shelf: [String: Any] = ["sites": [], "manga": []]
    private var reader: [String: Any] = ["step": "", "battery": NSNull(), "why": ""]
    private var stop = false
    private var travelling = false
    private var gathering = false
    var readerName: () -> String = { "Xteink" }

    init() {
        let base = FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask).first!
        root = base.appendingPathComponent("XteinkSend", isDirectory: true)
        try? FileManager.default.createDirectory(at: root, withIntermediateDirectories: true)
        load()
    }

    /// Answers the pages inside the app. What needs the internet or the reader never holds up the queue.
    func handle(_ request: HTTPRequest) -> HTTPResponse {
        if request.method == "POST", request.headers["x-xteink"] == nil { return .json(["why": "Open this from the app."], status: 403) }
        switch (request.method, request.path) {
        case ("POST", "/fetch"): return web(request)
        case ("GET", "/cover"): return cover(request)
        case ("GET", "/today"): return today(request)
        case ("GET", "/daily"): return .json(Daily.shared.state)
        case ("POST", "/daily"): return daily(request)
        case ("GET", "/mine"): return .data(ReadingStore.shared.json(), type: "application/json")
        case ("POST", "/mine"):
            do { try ReadingStore.shared.fetch(.full) } catch { return .json(["why": error.localizedDescription], status: 422) }
            return .data(ReadingStore.shared.json(), type: "application/json")
        default: break
        }
        lock.lock(); defer { lock.unlock() }
        switch (request.method, request.path) {
        case ("GET", "/app"): return .json(["name": readerName()])
        case ("GET", "/shelf"): return .json(shelf)
        case ("POST", "/add"): return add(request)
        case ("POST", "/site"): return site(request)
        case ("POST", "/forget"): forget(request); return .json(shelf)
        case ("POST", "/order"): return order(request)
        default: return .missing()
        }
    }

    /// Converts without holding the lock: a big book takes a moment and the screen reads the queue meanwhile.
    private func add(_ request: HTTPRequest) -> HTTPResponse {
        let name = request.query["name"] ?? "file"
        lock.unlock()
        let result = Result { try FileFit.fit(name: name, data: request.body, clear: request.query["clear"] == "1", plain: request.query["plain"] == "1") }
        lock.lock()
        switch result {
        case .failure(let error): return .json(["why": error.localizedDescription], status: 422)
        case .success(let made):
            let id = Self.newID()
            var item: [String: Any] = [
                "id": id, "title": made.title, "name": name, "kind": made.kind, "state": "ready", "note": made.note,
                "why": "", "size": request.body.count, "made": made.data.count,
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
            store(id, made.data)
            save()
            if request.query["auto"] == "1" { send(ids: [id]) }
            return .json(["ok": true])
        }
    }

    private func send(ids: [String]?) {
        for i in items.indices {
            let id = items[i]["id"] as? String ?? ""
            let state = items[i]["state"] as? String ?? ""
            if (ids == nil && state == "ready") || (ids?.contains(id) == true && ["ready", "kept"].contains(state)) {
                items[i]["why"] = ""
                if items[i]["pages"] != nil {  // its pages never all came
                    items[i]["state"] = "getting"
                    items[i]["then"] = "queued"
                    continue
                }
                items[i]["state"] = "queued"
                items[i]["done"] = 0
                items[i]["of"] = items[i]["made"] ?? 1
            }
        }
        reader["step"] = "waiting"
        reader["why"] = ""
        stop = false
        save()
        gather()
        keepGoing()
    }

    /// Sends what is waiting, now or as soon as the reader answers.
    func resume() {
        lock.lock(); defer { lock.unlock() }
        stop = false
        keepGoing()
        gather()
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

    /// Something is still on its way to this phone or to the reader.
    var isWaiting: Bool {
        lock.lock(); defer { lock.unlock() }
        return items.contains { ["getting", "queued", "sending"].contains($0["state"] as? String ?? "") }
    }

    private func keepGoing() {
        guard !travelling, items.contains(where: { $0["state"] as? String == "queued" }) else { return }
        travelling = true
        DispatchQueue.global(qos: .userInitiated).async { [weak self] in self?.travel() }
    }

    private func travel() {
        var searchAt = Date().addingTimeInterval(45)
        // Not for ever: each call it hears costs the reader some battery.
        var callUntil = Date().addingTimeInterval(ReaderWatch.callFor)
        defer { ReaderRadio.shared.call(.link, on: false) }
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
                try ReaderHub.shared.run(wide ? .full : .quick) { link in
                    ReaderRadio.shared.call(.link, on: false)
                    callUntil = .distantPast
                    try self.carry(link)
                }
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
                if !hopeless {
                    ReaderRadio.shared.call(.link, on: Date() < callUntil, key: ReaderHub.shared.linkKey())
                    Thread.sleep(forTimeInterval: 0.6)
                }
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
            guard let data = bytes(id), !data.isEmpty, let path = items[index]["path"] as? String else {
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
                if let cover = try? Data(contentsOf: root.appendingPathComponent("\(id).cover")) {
                    try? link.put(cover, path: (path as NSString).deletingLastPathComponent + "/cover.jpg")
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

    func addFile(name: String, data: Data, send: Bool = false, sleep: Bool = false, plain: Bool = false) throws {
        lock.lock(); defer { lock.unlock() }
        let response = add(HTTPRequest(method: "POST", path: "/add", query: ["name": name, "auto": send ? "1" : "0", "sleep": sleep ? "1" : "0", "plain": plain ? "1" : "0"], queryString: "", headers: [:], body: data))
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
        forgetItem(id)
        save()
    }

    private func ensureFolder(_ link: X4Link, path: String) throws {
        let parts = path.split(separator: "/").dropLast()
        var built = ""
        for part in parts {
            built += "/" + part
            _ = try? link.ask("folder", extra: ["path": built])
        }
    }

    private func tidy() {
        for id in items.filter({ $0["state"] as? String == "sent" }).compactMap({ $0["id"] as? String }) { forgetItem(id) }
        save()
    }

    private func forgetItem(_ id: String) {
        items.removeAll { $0["id"] as? String == id }
        looks[id] = nil
        for end in ["bin", "png", "cover"] { try? FileManager.default.removeItem(at: root.appendingPathComponent("\(id).\(end)")) }
    }

    // MARK: Manga

    private func site(_ request: HTTPRequest) -> HTTPResponse {
        let body = json(request)
        guard let url = body["url"] as? String, !url.isEmpty else { return .json(["why": "That address is empty."], status: 422) }
        let list = body["title"] == nil ? "sites" : "manga"
        var all = shelf[list] as? [[String: Any]] ?? []
        if !all.contains(where: { $0["url"] as? String == url }) {
            all.append(list == "sites" ? ["url": url, "name": body["name"] as? String ?? url]
                : ["url": url, "title": body["title"] as? String ?? "Manga", "cover": body["cover"] as? String ?? "", "got": [String]()])
            shelf[list] = all
            save()
        }
        return .json(shelf)
    }

    private func forget(_ request: HTTPRequest) {
        let url = json(request)["url"] as? String ?? ""
        shelf["sites"] = (shelf["sites"] as? [[String: Any]] ?? []).filter { $0["url"] as? String != url }
        shelf["manga"] = (shelf["manga"] as? [[String: Any]] ?? []).filter { $0["url"] as? String != url }
        save()
    }

    /// One chapter. The page inside the app found where its pictures are; they are fetched here.
    private func order(_ request: HTTPRequest) -> HTTPResponse {
        let body = json(request)
        guard let pages = body["pages"] as? [String], !pages.isEmpty, pages.count <= 1500, let chapter = body["chapter"] as? [String: Any] else {
            return .json(["why": "No pages were found."], status: 422)
        }
        let title = FileFit.fileName(body["title"] as? String ?? "Manga"), name = FileFit.fileName(chapter["name"] as? String ?? "Chapter")
        let path = "/Manga/\(title)/\(name).cbz", url = body["url"] as? String ?? "", cover = body["cover"] as? String ?? ""
        let same = items.filter { $0["path"] as? String == path }
        if same.contains(where: { ["getting", "sending"].contains($0["state"] as? String ?? "") }) { return .json(["ok": true]) }
        for old in same.compactMap({ $0["id"] as? String }) { forgetItem(old) }
        let id = Self.newID()
        items.append([
            "id": id, "title": "\(title), \(name)", "name": "\(name).cbz", "kind": "manga", "state": "getting", "note": "\(pages.count) pages", "why": "",
            "made": 0, "done": 0, "of": pages.count, "sleep": false, "path": path, "keep": body["send"] as? Bool != true, "there": false,
            "pages": pages, "referer": body["referer"] as? String ?? url, "cover": cover, "then": body["send"] as? Bool == true ? "queued" : "kept"
        ])
        var manga = shelf["manga"] as? [[String: Any]] ?? []
        let at = manga.firstIndex { $0["url"] as? String == url }
        var one = at.map { manga[$0] } ?? ["url": url, "title": body["title"] as? String ?? title, "cover": cover]
        one["got"] = Array(Set((one["got"] as? [String] ?? []) + [chapter["url"] as? String ?? ""]))
        if let at { manga[at] = one } else { manga.append(one) }
        shelf["manga"] = manga
        save()
        gather()
        return .json(["ok": true])
    }

    private func gather() {
        guard !gathering, items.contains(where: { $0["state"] as? String == "getting" }) else { return }
        gathering = true
        DispatchQueue.global(qos: .utility).async { [weak self] in
            while let self, self.gatherOne() {}
        }
    }

    /// Fetches one chapter, page after page, the way a visitor would.
    private func gatherOne() -> Bool {
        lock.lock()
        guard let item = items.first(where: { $0["state"] as? String == "getting" }), let id = item["id"] as? String else {
            gathering = false
            lock.unlock()
            return false
        }
        lock.unlock()
        let referer = item["referer"] as? String ?? "", pages = item["pages"] as? [String] ?? []
        struct Gone: Error {}
        do {
            var raw: [Data] = []
            for (i, page) in pages.enumerated() {
                var got: Data?
                for turn in 0..<3 where got == nil {
                    do { got = try Net.get(page, referer: referer, most: 40 << 20, wait: 40).data } catch {
                        if turn == 2 { throw FitError("Page \(i + 1) did not come. \(error.localizedDescription)") }
                        Thread.sleep(forTimeInterval: Double(turn + 1))
                    }
                }
                // Made small at once: a whole chapter in full size does not fit in the phone's memory.
                autoreleasepool { raw += got.map(Comic.pages) ?? [] }
                guard has(id) else { throw Gone() }
                change(id) { $0["done"] = i + 1 }
            }
            guard let first = raw.first else { throw FitError("The pictures of this chapter cannot be read.") }
            var zip = ZipWriter()
            for (i, page) in raw.enumerated() { zip.add(String(format: "%04d.jpg", i + 1), page, pack: false) }
            let data = zip.finish()
            let address = item["cover"] as? String ?? ""
            let cover = address.isEmpty ? nil : (try? Net.get(address, referer: item["referer"] as? String ?? "", wait: 15).data).flatMap { BookMaker.jpeg($0, most: 800) }
            guard has(id) else { throw Gone() }
            try? cover?.write(to: root.appendingPathComponent("\(id).cover"))
            change(id) { one in
                one["state"] = one["then"] ?? "kept"
                one["pages"] = nil
                one["made"] = data.count
                one["done"] = 0
                one["of"] = data.count
            }
            lock.lock()
            looks[id] = first
            store(id, data)
            save()
            stop = false
            keepGoing()
            lock.unlock()
        } catch is Gone {
        } catch {
            change(id) { $0["state"] = "ready"; $0["done"] = 0; $0["why"] = error.localizedDescription }
            lock.lock(); save(); lock.unlock()
        }
        return true
    }

    private func has(_ id: String) -> Bool {
        lock.lock(); defer { lock.unlock() }
        return items.contains { $0["id"] as? String == id }
    }

    // MARK: For the pages inside the app

    private func web(_ request: HTTPRequest) -> HTTPResponse {
        let body = json(request)
        do {
            let page = try Net.get(body["url"] as? String ?? "", referer: body["referer"] as? String ?? "")
            return .json(["text": page.text, "at": page.at.absoluteString])
        } catch { return .json(["why": error.localizedDescription], status: 422) }
    }

    private func cover(_ request: HTTPRequest) -> HTTPResponse {
        guard let page = try? Net.get(request.query["url"] ?? "", referer: request.query["from"] ?? "", wait: 15), page.type.hasPrefix("image/"), !page.type.contains("svg") else { return .missing() }
        return .data(page.data, type: page.type, cache: "private, max-age=86400")
    }

    private func today(_ request: HTTPRequest) -> HTTPResponse {
        guard let month = Int(request.query["m"] ?? ""), let day = Int(request.query["d"] ?? ""), (1...12).contains(month), (1...31).contains(day) else { return .missing() }
        do {
            let page = try Net.get(String(format: "https://en.wikipedia.org/api/rest_v1/feed/onthisday/selected/%02d/%02d", month, day))
            let all = (try JSONSerialization.jsonObject(with: page.data) as? [String: Any])?["selected"] as? [[String: Any]] ?? []
            let events = all.compactMap { one -> [String: Any]? in
                guard let year = one["year"] as? Int, let text = one["text"] as? String else { return nil }
                return ["year": year, "text": text]
            }.sorted { ($0["year"] as? Int ?? 0) < ($1["year"] as? Int ?? 0) }
            return .json(["events": events])
        } catch { return .json(["why": "Wikipedia does not answer right now."], status: 422) }
    }

    private func daily(_ request: HTTPRequest) -> HTTPResponse {
        let body = json(request)
        let days = (body["days"] as? [[String: String]] ?? []).compactMap { one -> (day: String, png: Data)? in
            guard let day = one["day"], day.range(of: "^\\d{4}-\\d\\d-\\d\\d$", options: .regularExpression) != nil, let png = one["png"].flatMap({ Data(base64Encoded: $0) }) else { return nil }
            return (day, png)
        }
        do { try Daily.shared.set(id: body["id"] as? String ?? "", name: body["name"] as? String ?? "", days: days, sent: true) } catch {
            return .json(["why": "The pictures could not be kept: this phone is full."], status: 422)
        }
        if !days.isEmpty { Daily.askForMorning() }  // the page has already sent today's
        return .json(Daily.shared.state)
    }

    private static func newID() -> String { String(UUID().uuidString.replacingOccurrences(of: "-", with: "").prefix(12)).lowercased() }

    private func json(_ request: HTTPRequest) -> [String: Any] {
        (try? JSONSerialization.jsonObject(with: request.body) as? [String: Any]) ?? [:]
    }

    private func save() {
        let payload: [String: Any] = ["items": items, "shelf": shelf]
        if let data = try? JSONSerialization.data(withJSONObject: payload) {
            try? data.write(to: root.appendingPathComponent("state.json"))
        }
    }

    /// Files stay on disk until they are sent; in memory they would add up.
    private func store(_ id: String, _ data: Data) {
        try? data.write(to: root.appendingPathComponent("\(id).bin"))
        try? looks[id]?.write(to: root.appendingPathComponent("\(id).png"))
    }

    private func bytes(_ id: String) -> Data? { try? Data(contentsOf: root.appendingPathComponent("\(id).bin"), options: .mappedIfSafe) }

    /// For the share sheet: the file as it would go to the reader.
    func file(_ id: String) -> (name: String, data: Data)? {
        lock.lock(); defer { lock.unlock() }
        guard let path = items.first(where: { $0["id"] as? String == id })?["path"] as? String, let data = bytes(id), !data.isEmpty else { return nil }
        return ((path as NSString).lastPathComponent, data)
    }

    private func load() {
        guard let data = try? Data(contentsOf: root.appendingPathComponent("state.json")),
              let json = try? JSONSerialization.jsonObject(with: data) as? [String: Any] else { return }
        items = json["items"] as? [[String: Any]] ?? []
        shelf = json["shelf"] as? [String: Any] ?? shelf
        for i in items.indices {
            guard let id = items[i]["id"] as? String else { continue }
            if ["sending", "checking"].contains(items[i]["state"] as? String ?? "") { items[i]["state"] = "queued"; items[i]["done"] = 0 }
            looks[id] = try? Data(contentsOf: root.appendingPathComponent("\(id).png"))
        }
        // Earlier versions made chapters without anything in them.
        for id in items.filter({ $0["pages"] == nil && $0["kind"] as? String == "manga" }).compactMap({ $0["id"] as? String }) where (bytes(id)?.count ?? 0) == 0 { forgetItem(id) }
    }
}
