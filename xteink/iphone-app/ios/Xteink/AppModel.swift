import Foundation
import Combine
import CoreLocation

enum AppTab: String, CaseIterable {
    case send, control, find, link
}

final class AppModel: ObservableObject {
    static let shared = AppModel()

    @Published var tab: AppTab = .send
    @Published var sendPage = "device"
    @Published var findLoaded = false
    @Published var readerHost: String
    @Published var readerName: String
    @Published var linkKeyText: String
    @Published var findPrivateText: String
    @Published var findPublicText: String
    @Published var status = "Starting"
    @Published var sendURL: URL?
    @Published var findURL: URL?
    @Published var reloadToken = 0

    let sendServer = LocalHTTPServer(name: "send")
    let findServer = LocalHTTPServer(name: "find")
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
        findPrivateText = KeychainStore.loadText(KeychainStore.findPrivateAccount)
        findPublicText = KeychainStore.loadText(KeychainStore.findPublicAccount)
        deviceSend.hostHint = { [weak self] in self?.readerHost ?? "" }
        deviceSend.linkKey = { [weak self] in X4Key.parse(self?.linkKeyText ?? "") ?? Data() }
        deviceSend.readerName = { [weak self] in self?.readerName ?? "Xteink" }
        deviceSend.onSeen = { [weak self] in self?.noteReaderSeen(source: "Reachable over Wi-Fi") }
        deviceFind.hostHint = { [weak self] in self?.readerHost ?? "" }
        deviceFind.linkKey = { [weak self] in X4Key.parse(self?.linkKeyText ?? "") ?? Data() }
        deviceFind.publicKey = { [weak self] in Self.findPublic(self?.findPublicText ?? "") }
        deviceFind.readerName = { [weak self] in self?.readerName ?? "Xteink" }
        deviceFind.onSeen = { [weak self] source in self?.noteReaderSeen(source: source) }
        ReaderRadio.shared.onPlace = { [weak self] place in self?.saveSeenPlace(place) }
        deviceSend.refreshPlaceholderName()
    }

    func start() {
        guard !started else { return }
        started = true
        ReaderRadio.shared.start()
        sendServer.handler = { [weak self] request in self?.handle(kind: "send", request: request) ?? .missing() }
        findServer.handler = { [weak self] request in self?.handle(kind: "find", request: request) ?? .missing() }
        do {
            try sendServer.start(preferred: 18767)
            try findServer.start(preferred: 18766)
            sendURL = URL(string: "http://127.0.0.1:18767/")
            findURL = URL(string: "http://127.0.0.1:18766/")
            status = readyStatus()
        } catch {
            status = "The local app server could not start: \(error.localizedDescription)"
        }
    }

    func select(_ tab: AppTab) {
        self.tab = tab
        if tab == .find { findLoaded = true }
        if tab == .send { sendPage = sendPage }
    }

    func openSendPage(_ page: String) {
        sendPage = page
        tab = .send
    }

    func saveSettings() {
        let trimmed = readerName.trimmingCharacters(in: .whitespacesAndNewlines)
        readerName = trimmed.isEmpty ? "Xteink" : trimmed
        UserDefaults.standard.set(readerHost, forKey: "readerHost")
        UserDefaults.standard.set(readerName, forKey: "readerName")
        KeychainStore.saveText(KeychainStore.linkKeyAccount, linkKeyText)
        KeychainStore.saveText(KeychainStore.findPrivateAccount, findPrivateText)
        KeychainStore.saveText(KeychainStore.findPublicAccount, findPublicText)
        if let pub = Optional(Self.findPublic(findPublicText)), pub.count == 28 {
            ReaderRadio.shared.watch(publicKey: pub)
        }
        deviceSend.refreshPlaceholderName()
        reloadToken += 1
        status = readyStatus()
    }

    func importKey(kind: String, data: Data) {
        let text = String(data: data, encoding: .utf8)?.trimmingCharacters(in: .whitespacesAndNewlines) ?? data.base64EncodedString()
        switch kind {
        case "link": linkKeyText = text
        case "findPrivate": findPrivateText = text
        case "findPublic": findPublicText = data.count == 28 ? data.base64EncodedString() : text
        default: break
        }
        saveSettings()
    }

    func noteReaderSeen(source: String) {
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
        if X4Key.parse(linkKeyText) == nil { return "Import the reader's link key. It stays in the Keychain." }
        return "Ready to talk to \(readerName) on this Wi-Fi."
    }

    private func handle(kind: String, request: HTTPRequest) -> HTTPResponse {
        if let file = staticFile(kind: kind, path: request.path) { return file }
        return kind == "send" ? deviceSend.handle(request) : deviceFind.handle(request)
    }

    private func staticFile(kind: String, path: String) -> HTTPResponse? {
        let root = (Bundle.main.resourceURL ?? Bundle.main.bundleURL).appendingPathComponent("Web/\(kind)", isDirectory: true)
        var relative = path == "/" ? "index.html" : String(path.drop(while: { $0 == "/" }))
        if relative.contains("..") { return .missing() }
        if relative == "bridge.js" { return .text(kind == "find" ? Self.findBridgeJS : Self.bridgeJS, type: "text/javascript; charset=utf-8") }
        if relative == "ios.css" { return .text(Self.iosCSS, type: "text/css; charset=utf-8") }
        let file = root.appendingPathComponent(relative)
        guard FileManager.default.fileExists(atPath: file.path), let data = try? Data(contentsOf: file) else { return nil }
        if relative.hasSuffix("index.html"), var html = String(data: data, encoding: .utf8) {
            let flag = kind == "find" ? "<script>window.XTEINK_SIMPLE_MAP=\(Self.simpleFindMap ? "true" : "false")</script>" : ""
            html = html.replacingOccurrences(of: "</head>", with: "\(flag)<link rel=\"stylesheet\" href=\"/ios.css\"></head>")
            html = html.replacingOccurrences(of: "</body>", with: "<script src=\"/bridge.js\"></script></body>")
            let csp = kind == "find"
                ? "default-src 'none'; script-src 'self'; style-src 'self' 'unsafe-inline'; img-src 'self' data: blob: https://tiles.openfreemap.org; font-src 'self'; connect-src 'self' https://tiles.openfreemap.org; worker-src 'self' blob:; manifest-src 'self'"
                : "default-src 'none'; script-src 'self'; style-src 'self' 'unsafe-inline'; img-src 'self' data:; font-src 'self'; connect-src 'self'; manifest-src 'self'"
            return HTTPResponse(status: 200, headers: ["Content-Type": "text/html; charset=utf-8", "Content-Security-Policy": csp], body: Data(html.utf8))
        }
        return .data(data, type: Mime.type(for: relative), cache: "no-cache")
    }

    private static var simpleFindMap: Bool {
        #if targetEnvironment(simulator)
        true
        #else
        false
        #endif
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

    private static let iosCSS = """
    :root { --ios-tabs: 86px; --glass: rgb(255 255 255 / .12); --glass-line: rgb(255 255 255 / .20); }
    nav { display: none !important; }
    .og { --under: calc(28px + var(--ios-tabs) + env(safe-area-inset-bottom)) !important; }
    .sheet { bottom: calc(var(--ios-tabs) - 8px) !important; }
    .page { padding-bottom: calc(120px + var(--ios-tabs)) !important; }
    .deal { bottom: calc(18px + var(--ios-tabs)) !important; }
    .chip, .white, .white.dark, .og .card, .plain, .get, .pill, .round, .tools, .tools button {
      backdrop-filter: blur(22px) saturate(1.45);
      -webkit-backdrop-filter: blur(22px) saturate(1.45);
    }
    .chip, .white.dark, .og .card, .plain, .round, .tools {
      background: var(--glass) !important;
      box-shadow: inset 0 0 0 1px var(--glass-line);
    }
    .cards .card { background: rgb(29 29 28 / .72) !important; color: #e9e4da !important; box-shadow: inset 0 0 0 1px rgb(255 255 255 / .16); }
    .cards .card.light { background: rgb(233 228 218 / .78) !important; color: #1d1d1c !important; }
    .cards .card b { color: inherit !important; }
    .cards .card span { color: inherit !important; opacity: .78; }
    .white { background: rgb(255 255 255 / .86) !important; color: #000 !important; box-shadow: inset 0 0 0 1px rgb(255 255 255 / .35); }
    .og .card, .apps li, .stat, .words li { background: rgb(28 28 30 / .55) !important; box-shadow: inset 0 0 0 1px rgb(255 255 255 / .10); }
    .panel, .manga .page, .deal .pill {
      background: rgb(18 18 18 / .62) !important;
      backdrop-filter: blur(28px) saturate(1.35);
      -webkit-backdrop-filter: blur(28px) saturate(1.35);
    }
    .sheet { background: rgb(233 228 218 / .78) !important; backdrop-filter: blur(28px) saturate(1.3); -webkit-backdrop-filter: blur(28px) saturate(1.3); }
    .tools { background: rgb(39 39 37 / .55) !important; }
    #ios-pages { display: flex; gap: 8px; overflow-x: auto; padding: 0 4px 12px; scrollbar-width: none; }
    #ios-pages { flex-wrap: wrap; }
    #ios-pages button { flex: none; min-height: 32px; padding: 0 11px; border-radius: 16px; font-size: 13px; color: #fff; background: rgb(255 255 255 / .10); box-shadow: inset 0 0 0 1px rgb(255 255 255 / .16); backdrop-filter: blur(18px); -webkit-backdrop-filter: blur(18px); }
    #ios-pages button[aria-pressed=true] { background: rgb(255 255 255 / .88); color: #000; }
    .fallback-map { position: absolute; inset: 0; background: linear-gradient(rgb(255 255 255 / .05) 1px, transparent 1px), linear-gradient(90deg, rgb(255 255 255 / .05) 1px, transparent 1px), radial-gradient(80% 50% at 50% 28%, #2c2b28, #191918 72%); background-size: 28px 28px, 28px 28px, auto; }
    """

    private static let bridgeJS = """
    (function(){
      function post(msg){
        if (window.webkit && window.webkit.messageHandlers && window.webkit.messageHandlers.app) {
          window.webkit.messageHandlers.app.postMessage(msg);
        }
      }
      var chip = document.getElementById('findchip');
      if (chip) chip.addEventListener('click', function(e){ e.preventDefault(); post({go:'find'}); });
      var header = document.querySelector('#device > header');
      if (header && !document.getElementById('ios-pages')) {
        var bar = document.createElement('div');
        bar.id = 'ios-pages';
        [['device','Device'],['inkapp','InkApp'],['store','Book Store'],['manga','Discover'],['me','Me']].forEach(function(item){
          var b = document.createElement('button');
          b.type = 'button';
          b.textContent = item[1];
          b.dataset.page = item[0];
          b.onclick = function(){ post({page: item[0]}); if (window.tab) tab(item[0]); mark(item[0]); };
          bar.appendChild(b);
        });
        header.insertAdjacentElement('afterend', bar);
      }
      function mark(page){
        document.querySelectorAll('#ios-pages button').forEach(function(b){
          b.setAttribute('aria-pressed', b.dataset.page === page ? 'true' : 'false');
        });
      }
      window.xteinkShowPage = function(page){ if (window.tab) tab(page); mark(page); };
      mark('device');
      fetch('/app').then(r => r.json()).then(d => {
        if (!d.name) return;
        document.title = d.name;
        var h = document.querySelector('#device h1'); if (h) h.textContent = d.name;
        var about = document.getElementById('thereabout');
      }).catch(function(){});
    })();
    """

    private static let findBridgeJS = """
    (function(){
      fetch('/app').then(r => r.json()).then(d => {
        if (!d.name) return;
        document.title = 'Find ' + d.name;
        var h = document.getElementById('where');
        if (h && /Looking/.test(h.textContent)) h.textContent = 'Looking for ' + d.name;
      }).catch(function(){});
    })();
    """
}

private extension String {
    var nilIfEmpty: String? { isEmpty ? nil : self }
}
