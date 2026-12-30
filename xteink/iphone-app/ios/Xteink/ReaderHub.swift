import Foundation
import Combine

/// The app's one line to the reader. The reader serves one connection at a time and a new one costs several
/// round trips, so it stays open while it is in use and closes soon after, to let the owner's computer in.
final class ReaderHub {
    static let shared = ReaderHub()

    /// `quick` tries the addresses that worked before. `full` also searches the Wi-Fi.
    enum Search { case quick, full }

    private static let idleClose: TimeInterval = 12
    private static let trustFor: TimeInterval = 4

    private let work = DispatchQueue(label: "app.xteink.reader", qos: .userInitiated)
    private var link: X4Link?
    private var linkedWith = Data()
    private var usedAt = Date.distantPast
    var hostHint: () -> String = { "" }
    var linkKey: () -> Data = { Data() }

    var paired: Bool { linkKey().count == 32 }

    /// Waits for its turn. Never call it from the main thread or from inside another `run`.
    func run<T>(_ search: Search = .full, _ body: (X4Link) throws -> T) throws -> T {
        try work.sync {
            let key = linkKey()
            guard key.count == 32 else { throw X4Error.message("Pair the reader under Xteink first.") }
            let link = try ready(search, key: key)
            defer {
                usedAt = Date()
                if link.isBroken { drop() } else { closeWhenIdle() }
            }
            return try body(link)
        }
    }

    func close() { work.async { self.drop() } }

    private func ready(_ search: Search, key: Data) throws -> X4Link {
        if let link, linkedWith == key {
            // After a pause the reader may be gone. Asking first means a tap is never sent twice.
            if Date().timeIntervalSince(usedAt) < Self.trustFor { return link }
            link.patience(3)
            if (try? link.ask("status")) != nil, !link.isBroken {
                link.patience(X4Link.usualPatience)
                return link
            }
        }
        drop()
        let fresh = try X4Link.reach(wait: search == .quick ? 0 : 12, preferred: hostHint(), key: key)
        link = fresh
        linkedWith = key
        return fresh
    }

    private func drop() {
        link?.close()
        link = nil
    }

    private func closeWhenIdle() {
        work.asyncAfter(deadline: .now() + Self.idleClose) { [weak self] in
            guard let self, Date().timeIntervalSince(self.usedAt) >= Self.idleClose - 0.5 else { return }
            self.drop()
        }
    }
}

enum ReaderAction: Equatable {
    case tap(x: Double, y: Double, hold: Bool)
    case swipe(x: Double, y: Double, x2: Double, y2: Double)
    case key(String)
    case home
    case open(String)
    case sleep

    func perform(_ link: X4Link) throws {
        switch self {
        case let .tap(x, y, hold):
            try Self.patiently { _ = try link.ask("tap", extra: hold ? ["x": x, "y": y, "ms": 800] : ["x": x, "y": y]) }
        case let .swipe(x, y, x2, y2):
            try Self.patiently { _ = try link.ask("swipe", extra: ["x": x, "y": y, "x2": x2, "y2": y2]) }
        case let .key(name):
            try Self.patiently { _ = try link.ask("key", extra: ["key": name]) }
        case .home: _ = try link.ask("open", extra: ["what": "home"])
        case let .open(what): _ = try link.ask("open", extra: ["what": what])
        case .sleep: _ = try link.ask("sleep")
        }
    }

    /// The reader refuses a touch while the one before is still down.
    private static func patiently(_ body: () throws -> Void) throws {
        for _ in 0..<8 {
            do { return try body() } catch X4Refusal.busyTouch { Thread.sleep(forTimeInterval: 0.06) }
        }
        try body()
    }
}

/// What the app knows about the reader, and the only place that decides it.
/// A reader that sleeps on battery is silent until it is called, so silence is normal and never an error.
final class ReaderWatch: ObservableObject {
    static let shared = ReaderWatch()

    enum Phase: Equatable { case unpaired, looking, awake, asleep, resting, waking, missing }

    @Published private(set) var phase: Phase = .looking
    @Published private(set) var picture: Data?
    /// How light the top edge of the picture is, for the strip beside the camera.
    @Published private(set) var shade = 1.0
    @Published private(set) var battery: Int?
    @Published private(set) var seenAt: Date?
    @Published private(set) var hint = ""
    @Published var light: Double = 0

    var onSeen: () -> Void = {}
    var onStatus: ([String: Any]) -> Void = { _ in }
    /// Quick looks at files while the reader is on the line anyway.
    var onConnected: (X4Link) -> Void = { _ in }

    /// An awake reader may miss a few answers before the app says anything about it.
    static let grace: TimeInterval = 10

    private let queue = DispatchQueue(label: "app.xteink.watch", qos: .userInitiated)
    private let lock = NSLock()
    private var active = false
    private var round = 0
    private var waiting = 0
    private var raw = Data()
    private var mark: UInt32 = 0  // the reader's name for the picture in raw
    private var touchedAt = Date.distantPast
    private var statusAt = Date.distantPast
    private var failures = 0
    private var now: Phase = .looking
    private var heardAt: Date?
    private var haveSleepPicture = false
    private var wantedLight: Int?
    private var wakeWanted = false

    private init() {
        let defaults = UserDefaults.standard
        if let t = defaults.object(forKey: "readerSeenAt") as? Double {
            heardAt = Date(timeIntervalSince1970: t)
            seenAt = heardAt
        }
        picture = try? Data(contentsOf: Self.file("last-screen.png"))
        if let picture { shade = EinkImage.topShade(picture) }
        #if DEBUG
        if Self.posing {
            picture = SelfCheck.shelf().flatMap { try? $0.png() }
            if let picture { shade = EinkImage.topShade(picture) }
            now = .awake; phase = .awake; battery = 100
        }
        #endif
    }

    var title: String {
        switch phase {
        case .unpaired: return "Not paired yet"
        case .looking: return "Looking for it"
        case .awake: return "Awake"
        case .asleep: return "Asleep"
        case .resting: return "Probably asleep"
        case .waking: return "Waking up"
        case .missing: return "Not on this Wi-Fi yet"
        }
    }

    #if DEBUG
    /// For a picture of the reader's view without a reader.
    private static var posing: Bool { UserDefaults.standard.bool(forKey: "pose") }
    #endif

    // MARK: Watching

    func begin() {
        lock.lock()
        defer { lock.unlock() }
        #if DEBUG
        if Self.posing { return }
        #endif
        guard !active else { return }
        active = true
        round += 1
        touchedAt = Date()
        let mine = round
        queue.async { self.look(mine) }
    }

    func end() {
        lock.lock()
        active = false
        round += 1
        lock.unlock()
        ReaderHub.shared.close()
    }

    private func current(_ mine: Int) -> Bool {
        lock.lock(); defer { lock.unlock() }
        return active && round == mine
    }

    private func look(_ mine: Int) {
        guard current(mine) else { return }
        glance()
        queue.asyncAfter(deadline: .now() + pause()) { self.look(mine) }
    }

    private func pause() -> TimeInterval {
        switch now {
        case .awake:
            // Longer than the line stays open unused, so the owner's computer gets its turn.
            let quiet = Date().timeIntervalSince(touchedAt)
            return quiet < 60 ? 0.8 : quiet < 180 ? 3 : 20
        case .unpaired: return 5
        // On battery it listens for only four seconds at a time.
        default: return failures == 0 ? 5 : 1
        }
    }

    private func glance() {
        guard ReaderHub.shared.paired else { return become(.unpaired) }
        // Now and then search the whole Wi-Fi: the reader's address can change.
        let search: ReaderHub.Search = failures == 2 || (failures > 0 && failures % 12 == 0) ? .full : .quick
        do {
            try ReaderHub.shared.run(search) { link in
                if now != .awake || Date().timeIntervalSince(statusAt) > 20 {
                    heard(try link.ask("status"))
                    onConnected(link)
                }
                if now == .awake {
                    // Fetching the screen keeps the reader awake. After a while with nobody here, only ask how it is.
                    if raw.isEmpty || Date().timeIntervalSince(touchedAt) < 180 { try fetchScreen(link) }
                } else if !haveSleepPicture, !wakeWanted {
                    fetchSleepPicture(link)
                }
            }
            failures = 0
            if wakeWanted, now == .asleep { wakeNow() }
        } catch X4Refusal.asleep {
            failures = 0
            fellAsleep()
        } catch X4Refusal.wrongKey {
            become(.unpaired)
            say(X4Refusal.wrongKey.localizedDescription)
        } catch {
            missed()
        }
    }

    /// An answer to "status" that another part of the app got.
    func noted(_ status: [String: Any]) { queue.async { self.heard(status) } }

    /// Every answer to "status", whoever in the app asked.
    private func heard(_ status: [String: Any]) {
        onStatus(status)
        let level = status["battery"] as? Int
        let nap = (status["state"] as? String) == "nap"
        statusAt = Date()
        heardAt = statusAt
        UserDefaults.standard.set(statusAt.timeIntervalSince1970, forKey: "readerSeenAt")
        onSeen()
        DispatchQueue.main.async {
            if let level { self.battery = level }
            self.seenAt = Date()
        }
        nap ? fellAsleep() : become(.awake)
    }

    private func missed() {
        failures += 1
        switch now {
        case .asleep, .waking, .resting: return  // silence is what sleep sounds like
        case .awake:
            if let heardAt, Date().timeIntervalSince(heardAt) < Self.grace { return }
            raw = Data()
            become(.resting)
        case .looking, .missing, .unpaired:
            // One miss is normal while the phone's Wi-Fi wakes up.
            if failures > 1 { become(heardAt == nil ? .missing : .resting) }
        }
    }

    private func fellAsleep() {
        if now != .asleep { haveSleepPicture = false; raw = Data() }
        become(.asleep)
    }

    private func become(_ next: Phase) {
        guard next != now || next == .looking else { return }
        now = next
        DispatchQueue.main.async {
            self.phase = next
            if next == .awake { self.hint = "" }
        }
    }

    // MARK: Pictures

    @discardableResult
    private func fetchScreen(_ link: X4Link) throws -> Bool {
        let shot = try link.screen(seen: raw.isEmpty ? 0 : mark)
        heardAt = Date()
        guard !shot.same, shot.raw != raw else { return false }
        raw = shot.raw
        mark = shot.mark
        show(try shot.png(), keep: true)
        return true
    }

    private func fetchSleepPicture(_ link: X4Link) {
        haveSleepPicture = true
        if let kept = try? Data(contentsOf: Self.file("sleep-screen.png")) { show(kept, keep: false) }
        guard let found = ReaderPreview.sleepPNG(link: link) else { return }
        try? found.write(to: Self.file("sleep-screen.png"), options: .atomic)
        show(found, keep: false)
    }

    private func show(_ png: Data, keep: Bool) {
        if keep { try? png.write(to: Self.file("last-screen.png"), options: .atomic) }
        let shade = EinkImage.topShade(png)
        DispatchQueue.main.async { self.picture = png; self.shade = shade }
    }

    private static func file(_ name: String) -> URL {
        FileManager.default.urls(for: .cachesDirectory, in: .userDomainMask)[0].appendingPathComponent(name)
    }

    // MARK: Commands

    func act(_ action: ReaderAction) {
        count(1)
        queue.async {
            self.count(-1)
            self.touchedAt = Date()
            do {
                try ReaderHub.shared.run(.quick) { link in
                    try action.perform(link)
                    if action == .sleep { return }
                    try self.follow(link)
                }
                self.failures = 0
                if action == .sleep {
                    self.fellAsleep()
                    ReaderHub.shared.close()
                }
            } catch X4Refusal.asleep {
                self.fellAsleep()
            } catch {
                self.missed()
            }
        }
    }

    /// Shows the new page the moment the reader has drawn it. Another tap ends the wait.
    private func follow(_ link: X4Link) throws {
        let end = Date().addingTimeInterval(1.6)
        var changed = false
        while Date() < end, pending == 0 {
            Thread.sleep(forTimeInterval: 0.05)
            let new = try fetchScreen(link)
            if changed, !new { return }
            changed = changed || new
        }
    }

    /// Wakes it now, or the moment it is heard again.
    func wake() {
        say("")
        queue.async {
            self.touchedAt = Date()
            guard self.now != .awake, self.now != .waking else { return }
            self.wakeWanted = true
            self.wakeNow()
        }
    }

    /// Opens something on the reader, and wakes it first if it has to.
    func open(_ what: String) {
        say("")
        // The reader's view comes up first; it starts a new round of looking.
        queue.asyncAfter(deadline: .now() + 0.4) {
            self.touchedAt = Date()
            if self.now != .awake { self.wakeNow() }
            if self.now == .awake { self.act(.open(what)) }
        }
    }

    private func wakeNow() {
        let before = now
        lock.lock(); let mine = round; lock.unlock()
        become(.waking)
        do {
            try Self.wakeAndWait(going: { self.current(mine) })
            wakeWanted = false
            failures = 0
            become(.awake)
            glance()
        } catch X4Refusal.wrongKey {
            wakeWanted = false
            become(.unpaired)
            say(X4Refusal.wrongKey.localizedDescription)
        } catch {
            failures += 1
            become(before == .asleep ? .asleep : .resting)
            let problem = ReaderRadio.shared.callProblem
            say(problem.isEmpty ? "It did not hear the call. Hold the phone close to it and tap again, or press its power button." : problem)
        }
    }

    private func say(_ text: String) { DispatchQueue.main.async { self.hint = text } }

    /// Asleep it listens for a call every 10 to 30 seconds, and then needs a few seconds to start.
    static let callFor: TimeInterval = 75

    /// Asks it over Wi-Fi, and calls it over Bluetooth until it answers.
    static func wakeAndWait(minutes: Int = 10, going: () -> Bool = { true }, seen: ([String: Any]) -> Void = { _ in }) throws {
        let hub = ReaderHub.shared
        let end = Date().addingTimeInterval(callFor)
        var tries = 0
        defer { ReaderRadio.shared.call(.wake, on: false) }
        while going(), tries == 0 || Date() < end {
            tries += 1
            do {
                let status = try hub.run(tries % 8 == 0 ? .full : .quick) { link -> [String: Any] in
                    let status = try link.ask("status")
                    seen(status)
                    _ = try link.ask("wake", extra: ["minutes": minutes])
                    return status
                }
                if (status["state"] as? String) != "nap" { return }
                hub.close()  // it starts again now
            } catch X4Refusal.wrongKey {
                throw X4Refusal.wrongKey
            } catch {
                guard hub.paired else { throw error }
                if tries == 1 { ReaderRadio.shared.call(.wake, on: true, key: hub.linkKey()) }
            }
            Thread.sleep(forTimeInterval: 0.6)
        }
        throw X4Error.message("It did not wake up.")
    }

    func readLight() {
        queue.async {
            guard let settings = try? ReaderHub.shared.run(.quick, { try $0.settings() }) else { return }
            let on = (settings["frontlightOn"] as? Int ?? 0) != 0
            let level = on ? Double(settings["frontlightBrightness"] as? Int ?? 0) : 0
            DispatchQueue.main.async { self.light = level }
        }
    }

    /// While the slider moves only the newest value is sent.
    func setLight(_ percent: Int) {
        lock.lock()
        let idle = wantedLight == nil
        wantedLight = percent
        lock.unlock()
        guard idle else { return }
        count(1)
        queue.async {
            self.count(-1)
            self.touchedAt = Date()
            self.lock.lock()
            let value = self.wantedLight ?? percent
            self.wantedLight = nil
            self.lock.unlock()
            do { try ReaderHub.shared.run(.quick) { _ = try $0.ask("light", extra: ["percent": value]) } } catch { self.missed() }
        }
    }

    private func count(_ by: Int) { lock.lock(); waiting += by; lock.unlock() }
    private var pending: Int { lock.lock(); defer { lock.unlock() }; return waiting }
}
