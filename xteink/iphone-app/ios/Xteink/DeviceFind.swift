import Foundation

/// Find: makes the reader's light flash, and keeps the places where it was last seen.
final class DeviceFind: ObservableObject {
    enum Step: Equatable { case idle, calling, waiting, waking, flashing, done, stopped, failed(String) }

    @Published private(set) var step: Step = .idle

    private let lock = NSLock()
    private var stop = false
    private var running = false
    private var shown: Step = .idle
    private var placeReadAt = Date.distantPast
    var publicKey: () -> Data = { Data() }
    var readerName: () -> String = { "Xteink" }
    var onSeen: (String) -> Void = { _ in }

    /// Called again and again: it may be out of reach at first.
    private static let patience: TimeInterval = 10 * 60

    func ping() {
        lock.lock()
        defer { lock.unlock() }
        guard !running else { return }
        running = true
        stop = false
        show(.calling)
        DispatchQueue.global(qos: .userInitiated).async { self.play() }
    }

    func stopPing() {
        lock.lock(); defer { lock.unlock() }
        stop = true
    }

    private var halted: Bool { lock.lock(); defer { lock.unlock() }; return stop }

    /// Call with the lock held.
    private func show(_ next: Step) {
        guard next != shown else { return }
        shown = next
        DispatchQueue.main.async { self.step = next }
    }

    private func set(_ next: Step) { lock.lock(); show(next); lock.unlock() }

    private func play() {
        let end = Date().addingTimeInterval(Self.patience)
        var result = Step.stopped
        while !halted {
            do {
                set(.waiting)
                try ReaderWatch.wakeAndWait(minutes: 2, going: { !self.halted }) { status in
                    ReaderWatch.shared.noted(status)
                    if (status["state"] as? String) == "nap" { self.set(.waking) }
                }
                if halted { break }
                set(.flashing)
                try flash()
                result = halted ? .stopped : .done
                break
            } catch X4Refusal.wrongKey {
                result = .failed(X4Refusal.wrongKey.localizedDescription)
                break
            } catch {
                if !ReaderHub.shared.paired { result = .failed(error.localizedDescription); break }
                if Date() > end { result = .failed("It did not hear the call. It may be too far away or out of battery."); break }
            }
        }
        lock.lock()
        running = false
        show(result)
        lock.unlock()
    }

    private func flash() throws {
        try ReaderHub.shared.run(.quick) { link in
            let settings = (try? link.settings()) ?? [:]
            let level = settings["frontlightBrightness"] as? Int ?? 40
            let on = (settings["frontlightOn"] as? Int ?? 1) != 0
            defer {
                _ = try? link.ask("light", extra: ["percent": max(1, level)])
                if !on { _ = try? link.ask("light", extra: ["percent": 0]) }
            }
            let end = Date().addingTimeInterval(10)
            var bright = true
            while Date() < end, !halted {
                _ = try link.ask("light", extra: ["percent": bright ? 100 : 0])
                bright.toggle()
                Thread.sleep(forTimeInterval: 0.4)
            }
        }
    }

    /// The reader keeps its own last place, by town. It helps when the phone was not there.
    func readPlace(_ link: X4Link) {
        guard Date().timeIntervalSince(placeReadAt) > 600, !link.isBroken else { return }
        placeReadAt = Date()
        guard let data = try? link.get("/Location/findmy.json"),
              let place = try? JSONSerialization.jsonObject(with: data) as? [String: Any],
              let lat = place["lat"] as? Double, let lon = place["lon"] as? Double,
              let at = place["at"] as? Double, at > 1_600_000_000, lat != 0 || lon != 0 else { return }
        let names = [place["place"], place["city"]].compactMap { $0 as? String }.filter { !$0.isEmpty }
        LocationHistory.shared.recordFromReader(lat: lat, lon: lon, at: at, name: names.first ?? "Its last place")
    }

    // MARK: The location signal

    /// Sent while it sleeps, so that iPhones passing by can place it. It needs no Wi-Fi. Nil: not known yet.
    @Published private(set) var signalOn: Bool? = UserDefaults.standard.object(forKey: "signalOn") as? Bool
    @Published private(set) var signalBusy = false
    @Published private(set) var signalNote = ""
    var onPublicKey: (Data) -> Void = { _ in }

    private static let keyFile = "/.crosspoint/findmy.key", restFile = "/.crosspoint/findmy.off"

    func heardAbout(_ status: [String: Any]) {
        guard let on = status["beacon"] as? Bool else { return }
        UserDefaults.standard.set(on, forKey: "signalOn")
        DispatchQueue.main.async { if !self.signalBusy { self.signalOn = on } }
    }

    /// The reader's own half of the key lets this phone recognise its signal.
    func learnKey(_ link: X4Link) {
        guard publicKey().count != 28 else { return }
        for file in [Self.keyFile, Self.restFile] where !link.isBroken {
            if let key = try? link.get(file), key.count == 28 { return onPublicKey(key) }
        }
    }

    /// Without its key the reader sends nothing. The key waits beside it on the card, so it can always be turned on again.
    static func switchSignal(_ on: Bool, get: (String) throws -> Data, put: (Data, String) throws -> Void) throws {
        let current = (try? get(keyFile)) ?? Data()
        if on {
            guard current.count != 28 else { return }
            let kept = (try? get(restFile)) ?? Data()
            guard kept.count == 28 else { throw X4Error.message("The signal's key is not on the reader.") }
            try put(kept, keyFile)
        } else {
            guard current.count == 28 else { return }
            try put(current, restFile)
            guard try get(restFile) == current else { throw X4Error.message("The key could not be kept, so the signal stays on.") }
            try put(Data([0]), keyFile)
        }
    }

    func setSignal(_ on: Bool) {
        guard !signalBusy else { return }
        let before = signalOn
        signalBusy = true
        signalOn = on
        signalNote = "Telling the reader."
        DispatchQueue.global(qos: .userInitiated).async {
            var note = "", now = before
            do {
                now = try Self.reach { link in
                    try Self.switchSignal(on, get: { try link.get($0) }, put: { try link.put($0, path: $1) })
                    return try link.ask("status")["beacon"] as? Bool
                }
                if now != on { note = "The reader did not take it. Try again." }
            } catch { note = error.localizedDescription }
            if let now { UserDefaults.standard.set(now, forKey: "signalOn") }
            DispatchQueue.main.async { self.signalOn = now; self.signalNote = note; self.signalBusy = false }
        }
    }

    /// Runs once the reader is on the line, and calls it if it sleeps. Its screen stays as it is.
    private static func reach<T>(_ body: (X4Link) throws -> T) throws -> T {
        let end = Date().addingTimeInterval(ReaderWatch.callFor)
        defer { ReaderRadio.shared.call(.link, on: false) }
        while true {
            do { return try ReaderHub.shared.run(.quick, body) } catch {
                if case X4Refusal.wrongKey = error { throw error }
                guard ReaderHub.shared.paired else { throw error }
                guard Date() < end else {
                    let problem = ReaderRadio.shared.callProblem
                    throw X4Error.message(problem.isEmpty ? "The reader did not answer, so nothing was changed." : problem)
                }
                ReaderRadio.shared.call(.link, on: true, key: ReaderHub.shared.linkKey())
                Thread.sleep(forTimeInterval: 0.6)
            }
        }
    }

    // MARK: The web page's requests

    func handle(_ request: HTTPRequest) -> HTTPResponse {
        switch (request.method, request.path) {
        case ("GET", "/app"): return .json(["name": readerName()])
        case ("POST", "/ping"): ping(); return .json([:] as [String: String])
        case ("POST", "/stop"): stopPing(); return .json([:] as [String: String])
        default: return .missing()
        }
    }

    func listenNearby() {
        let key = publicKey()
        if key.count == 28 { ReaderRadio.shared.watch(publicKey: key) }
        if ReaderRadio.shared.nearby { onSeen("Heard over Bluetooth") }
    }
}
