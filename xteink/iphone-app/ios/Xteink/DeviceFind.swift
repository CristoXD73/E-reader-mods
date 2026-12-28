import Foundation

final class DeviceFind {
    private let lock = NSLock()
    private var job: [String: Any] = ["what": "", "step": "", "since": 0, "why": ""]
    private var stop = false
    var hostHint: () -> String = { "" }
    var linkKey: () -> Data = { Data() }
    var publicKey: () -> Data = { Data() }
    var readerName: () -> String = { "Xteink" }
    var onSeen: (String) -> Void = { _ in }

    func snapshot() -> [String: Any] {
        lock.lock(); defer { lock.unlock() }
        return data()
    }

    func ping() {
        lock.lock(); defer { lock.unlock() }
        start("ping")
    }

    func wake() {
        lock.lock(); defer { lock.unlock() }
        start("wake")
    }

    func stopJob() {
        lock.lock(); defer { lock.unlock() }
        stop = true
        job["step"] = "stopped"
    }

    func jobStatus() -> [String: Any] {
        lock.lock(); defer { lock.unlock() }
        return job
    }

    func readerStatus() -> [String: Any] {
        lock.lock()
        defer { lock.unlock() }
        return reader()
    }

    func handle(_ request: HTTPRequest) -> HTTPResponse {
        lock.lock(); defer { lock.unlock() }
        switch (request.method, request.path) {
        case ("GET", "/data"): return .json(data())
        case ("GET", "/reader"): return .json(reader())
        case ("GET", "/job"): return .json(job)
        case ("GET", "/app"): return .json(["name": readerName()])
        case ("POST", "/ping"), ("POST", "/wake"):
            start(String(request.path.dropFirst()))
            return .json(job)
        case ("POST", "/stop"):
            stop = true
            job["step"] = "stopped"
            return .json(job)
        default: return .missing()
        }
    }

    private func data() -> [String: Any] {
        let key = publicKey()
        if key.count == 28 { ReaderRadio.shared.watch(publicKey: key) }
        if ReaderRadio.shared.nearby {
            onSeen("Heard over Bluetooth")
        }
        let history = LocationHistory.shared.payload()
        let stays = history["stays"] as? [[String: Any]] ?? []
        var problem = ""
        if stays.isEmpty {
            problem = "No location yet. When \(readerName()) is reachable over Wi-Fi or heard over Bluetooth, this device records its own place as the last known location."
        } else {
            problem = "Apple Find My history cannot be read on this iPhone or Mac. These places are where this device was when \(readerName()) was reachable or heard nearby."
        }
        if key.count != 28 {
            problem = "Import the Find My public key under Link to listen for the reader nearby. " + problem
        }
        return [
            "now": Date().timeIntervalSince1970,
            "problem": problem,
            "stays": stays,
            "seen": history["seen"] as? [[String: Any]] ?? [],
            "name": readerName()
        ]
    }

    private func reader() -> [String: Any] {
        lock.unlock()
        defer { lock.lock() }
        do {
            let status = try withReader { try $0.ask("status") }
            onSeen("Reachable over Wi-Fi")
            return [
                "battery": status["battery"] ?? NSNull(),
                "at": Date().timeIntervalSince1970,
                "awake": (status["state"] as? String) != "nap",
                "name": readerName()
            ]
        } catch {
            return ["battery": NSNull(), "at": Date().timeIntervalSince1970, "awake": false, "name": readerName()]
        }
    }

    private func start(_ what: String) {
        if ["waiting", "found", "flashing"].contains(job["step"] as? String ?? "") { return }
        stop = false
        job = ["what": what, "step": "waiting", "since": Date().timeIntervalSince1970, "why": ""]
        DispatchQueue.global().async { [weak self] in self?.play(what) }
    }

    private func play(_ what: String) {
        do {
            set("waiting")
            let status = try withReader { link -> [String: Any] in
                let status = try link.ask("status")
                _ = try link.ask("wake", extra: ["minutes": what == "wake" ? 10 : 2])
                return status
            }
            onSeen("Reachable over Wi-Fi")
            set("found")
            if what == "ping" {
                set("flashing")
                try withReader { link in
                    let end = Date().addingTimeInterval(8)
                    var on = true
                    while Date() < end {
                        lock.lock(); let halted = stop; lock.unlock()
                        if halted { break }
                        _ = try link.ask("light", extra: ["percent": on ? 100 : 0])
                        on.toggle()
                        Thread.sleep(forTimeInterval: 0.45)
                    }
                    _ = try link.ask("light", extra: ["percent": 40])
                    return [:]
                }
            }
            _ = status
            set(stop ? "stopped" : "done")
        } catch {
            lock.lock()
            job["step"] = "failed"
            job["why"] = error.localizedDescription
            lock.unlock()
        }
    }

    private func set(_ step: String) {
        lock.lock()
        if stop { job["step"] = "stopped" } else { job["step"] = step }
        lock.unlock()
    }

    private func withReader<T>(_ body: (X4Link) throws -> T) throws -> T {
        let key = linkKey()
        guard key.count == 32 else { throw X4Error.message("Import the reader's link key under Link.") }
        let link = try X4Link.reach(wait: 16, preferred: hostHint(), key: key)
        defer { link.close() }
        return try body(link)
    }
}
