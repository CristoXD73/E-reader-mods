import Foundation
import Combine
import CoreLocation

enum AppTab: String, CaseIterable {
    case send, browse, make, control, me
}

enum MePage { case files, find, link }

final class AppModel: ObservableObject {
    static let shared = AppModel()

    @Published var tab: AppTab = .send
    /// What is open under Xteink.
    @Published var page: MePage?
    /// A few words over the tabs, for a moment.
    @Published var toast = ""
    @Published var readerHost: String
    @Published var readerName: String
    @Published var linkKeyText: String
    @Published var findPublicText: String
    @Published var status = "Starting"
    @Published private var home: URL?
    @Published var adding = 0
    @Published var addNote = ""

    let sendServer = LocalHTTPServer(name: "send")
    let deviceSend = DeviceSend()
    let deviceFind = DeviceFind()
    private var started = false
    private var lastSeenSource: String?
    private var lastSeenAt: Date?

    private init() {
        let defaults = UserDefaults.standard
        readerHost = defaults.string(forKey: "readerHost") ?? ""
        readerName = defaults.string(forKey: "readerName")?.trimmingCharacters(in: .whitespacesAndNewlines).nilIfEmpty ?? "Xteink"
        linkKeyText = KeychainStore.loadText(KeychainStore.linkKeyAccount)
        findPublicText = KeychainStore.loadText(KeychainStore.findPublicAccount)
        deviceSend.readerName = { [weak self] in self?.readerName ?? "Xteink" }
        ReaderHub.shared.hostHint = { [weak self] in self?.readerHost ?? "" }
        ReaderHub.shared.linkKey = { [weak self] in X4Key.parse(self?.linkKeyText ?? "") ?? Data() }
        ReaderWatch.shared.onSeen = { [weak self] in self?.noteReaderSeen(source: "Reachable over Wi-Fi") }
        ReaderWatch.shared.onConnected = { [weak self] link in self?.deviceFind.readPlace(link); self?.deviceFind.learnKey(link) }
        ReaderWatch.shared.onStatus = { [weak self] status in self?.deviceFind.heardAbout(status) }
        deviceFind.onPublicKey = { [weak self] key in
            DispatchQueue.main.async {
                self?.findPublicText = key.base64EncodedString()
                KeychainStore.saveText(KeychainStore.findPublicAccount, key.base64EncodedString())
                ReaderRadio.shared.watch(publicKey: key)
            }
        }
        ReaderRadio.shared.onHeard = { [weak self] in self?.noteReaderSeen(source: "Heard over Bluetooth") }
        deviceFind.publicKey = { [weak self] in Self.findPublic(self?.findPublicText ?? "") }
        deviceFind.readerName = { [weak self] in self?.readerName ?? "Xteink" }
        deviceFind.onSeen = { [weak self] source in self?.noteReaderSeen(source: source) }
        ReaderRadio.shared.onPlace = { [weak self] place in self?.saveSeenPlace(place) }
        #if DEBUG
        // Which screen to photograph while the app is being built.
        if let first = defaults.string(forKey: "tab").flatMap(AppTab.init(rawValue:)) { tab = first }
        if let under = defaults.string(forKey: "under") { page = ["files": .files, "find": .find, "link": .link][under] }
        #endif
    }

    func start() {
        guard !started else { return }
        started = true
        ReaderRadio.shared.start()
        // Its signal gives a place even when the reader is on no Wi-Fi.
        ReaderRadio.shared.watch(publicKey: Self.findPublic(findPublicText))
        sendServer.handler = { [weak self] request in self.map { $0.staticFile(request.path) ?? $0.deviceSend.handle(request) } ?? .missing() }
        do {
            try sendServer.start(preferred: 18767)
            home = URL(string: "http://127.0.0.1:18767/")
            status = readyStatus()
        } catch {
            status = "The local app server could not start: \(error.localizedDescription)"
        }
        #if DEBUG
        if UserDefaults.standard.bool(forKey: "check") { SelfCheck.run(deviceSend) }
        #endif
    }

    func select(_ tab: AppTab) {
        if tab == .me, self.tab == .me { page = nil }
        self.tab = tab
    }

    func show(_ page: MePage) {
        self.page = page
        tab = .me
    }

    /// The address of one of the app's own pages.
    func page(_ name: String) -> URL? { home.flatMap { URL(string: name, relativeTo: $0)?.absoluteURL } }

    /// Books opened here from Files, Mail, Safari and other apps.
    func take(_ urls: [URL]) {
        tab = .send
        adding += urls.count
        addNote = ""
        DispatchQueue.global(qos: .userInitiated).async {
            for url in urls {
                let access = url.startAccessingSecurityScopedResource()
                defer { if access { url.stopAccessingSecurityScopedResource() } }
                var problem = ""
                var got: Data?
                var wrong: NSError?
                // Files that still live in iCloud are fetched first.
                NSFileCoordinator().coordinate(readingItemAt: url, options: [], error: &wrong) { got = try? Data(contentsOf: $0) }
                if let got { problem = self.fit(url.lastPathComponent, got) } else { problem = "It could not be opened." }
                self.added(url.lastPathComponent, problem)
            }
        }
    }

    func take(picture data: Data, name: String) {
        adding += 1
        addNote = ""
        DispatchQueue.global(qos: .userInitiated).async { self.added(name, self.fit(name, data)) }
    }

    /// Something that has to be fetched or made first.
    func take(_ label: String, sleep: Bool = false, _ work: @escaping () throws -> [(name: String, data: Data)]) {
        adding += 1
        addNote = ""
        toast = "Getting \(label)"
        DispatchQueue.global(qos: .userInitiated).async {
            var problem = ""
            do { for one in try work() { try self.deviceSend.addFile(name: one.name, data: one.data, send: true, sleep: sleep) } } catch { problem = error.localizedDescription }
            self.added(label, problem)
            if problem.isEmpty { DispatchQueue.main.async { self.toast = "\(label) is on its way" } }
        }
    }

    /// Text from anywhere. A lone link means the page behind it.
    func take(text: String, title: String = "") {
        let plain = text.trimmingCharacters(in: .whitespacesAndNewlines)
        guard !plain.isEmpty else { return }
        if !plain.contains(where: \.isWhitespace), plain.contains("."), let url = URL(string: plain.contains("://") ? plain : "https://" + plain), Net.isPublic(url) {
            return take(url.host ?? "The page") { [try Article.fetch(plain)] }
        }
        let first = plain.split(separator: "\n").first.map { String($0.prefix(60)) } ?? "Text"
        let name = FileFit.fileName(title.isEmpty ? first : title)
        take(name) { [(name + ".txt", Data(plain.utf8))] }
    }

    private func fit(_ name: String, _ data: Data) -> String {
        do { try deviceSend.addFile(name: name, data: data, send: true); return "" } catch { return error.localizedDescription }
    }

    private func added(_ name: String, _ problem: String) {
        DispatchQueue.main.async {
            self.adding = max(0, self.adding - 1)
            if !problem.isEmpty { self.addNote += (self.addNote.isEmpty ? "" : "\n") + "\(name): \(problem)"; if self.tab != .send { self.toast = "\(name): \(problem)" } }
        }
    }

    func saveSettings() {
        let trimmed = readerName.trimmingCharacters(in: .whitespacesAndNewlines)
        readerName = trimmed.isEmpty ? "Xteink" : trimmed
        UserDefaults.standard.set(readerHost, forKey: "readerHost")
        UserDefaults.standard.set(readerName, forKey: "readerName")
        KeychainStore.saveText(KeychainStore.linkKeyAccount, linkKeyText)
        KeychainStore.saveText(KeychainStore.findPublicAccount, findPublicText)
        if let pub = Optional(Self.findPublic(findPublicText)), pub.count == 28 {
            ReaderRadio.shared.watch(publicKey: pub)
        }
        status = readyStatus()
    }

    func importKey(kind: String, data: Data) {
        let text = String(data: data, encoding: .utf8)?.trimmingCharacters(in: .whitespacesAndNewlines) ?? data.base64EncodedString()
        switch kind {
        case "link": linkKeyText = text
        case "findPublic": findPublicText = data.count == 28 ? data.base64EncodedString() : text
        default: break
        }
        saveSettings()
    }

    func noteReaderSeen(source: String) {
        guard Thread.isMainThread else { return DispatchQueue.main.async { self.noteReaderSeen(source: source) } }
        lastSeenSource = source
        lastSeenAt = Date()
        ReaderRadio.shared.requestPlaceIfNeeded()
        if let place = ReaderRadio.shared.place {
            saveSeenPlace(place)
        }
    }

    private func saveSeenPlace(_ place: CLLocation) {
        guard let source = lastSeenSource, let seenAt = lastSeenAt else { return }
        guard Date().timeIntervalSince(seenAt) < 180 else { return }
        LocationHistory.shared.record(place: place, source: source)
    }

    private func readyStatus() -> String {
        if X4Key.parse(linkKeyText) == nil { return "Pair the reader first." }
        return "Ready to talk to \(readerName) on this Wi-Fi."
    }

    private func staticFile(_ path: String) -> HTTPResponse? {
        let relative = String(path.drop(while: { $0 == "/" }))
        guard !relative.isEmpty, !relative.contains(".."), let root = Bundle.main.resourceURL?.appendingPathComponent("Web/send", isDirectory: true) else { return nil }
        let file = root.appendingPathComponent(relative)
        guard let data = try? Data(contentsOf: file) else { return nil }
        var answer = HTTPResponse.data(data, type: Mime.type(for: relative), cache: "no-cache")
        if relative.hasSuffix(".html") {
            answer.headers["Content-Security-Policy"] = "default-src 'none'; script-src 'self'; style-src 'self' 'unsafe-inline'; img-src 'self' data: blob:; font-src 'self'; connect-src 'self'"
        }
        return answer
    }

    private static func findPublic(_ text: String) -> Data {
        let trimmed = text.trimmingCharacters(in: .whitespacesAndNewlines)
        if let data = Data(base64Encoded: trimmed), data.count == 28 { return data }
        if trimmed.count == 56 {
            var data = Data()
            var index = trimmed.startIndex
            while index < trimmed.endIndex {
                let next = trimmed.index(index, offsetBy: 2)
                if let byte = UInt8(trimmed[index..<next], radix: 16) { data.append(byte) }
                index = next
            }
            if data.count == 28 { return data }
        }
        let raw = Data(trimmed.utf8)
        return raw.count == 28 ? raw : Data()
    }
}

private extension String {
    var nilIfEmpty: String? { isEmpty ? nil : self }
}
