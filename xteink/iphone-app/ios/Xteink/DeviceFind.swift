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

    /// On battery the reader checks in about every 30 minutes.
    private static let patience: TimeInterval = 35 * 60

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
        var tries = 0
        var result = Step.stopped
        while !halted {
            do {
                // Now and then search the whole Wi-Fi: the address can change.
                let search: ReaderHub.Search = tries == 1 || tries % 40 == 39 ? .full : .quick
                tries += 1
                let status = try ReaderHub.shared.run(search) { try $0.ask("status") }
                ReaderWatch.shared.noted(status)
                if (status["state"] as? String) == "nap" { set(.waking) }
                try ReaderWatch.wakeAndWait(minutes: 2)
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
                if Date() > end { result = .failed("It did not check in. It may be out of Wi-Fi or out of battery."); break }
                set(.waiting)
                Thread.sleep(forTimeInterval: 0.5)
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
