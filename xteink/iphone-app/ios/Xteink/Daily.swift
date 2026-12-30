import Foundation
#if os(iOS)
import BackgroundTasks
#endif

/// A new sleep screen every day. The pictures for the coming days wait here; one goes to the reader each morning.
final class Daily {
    static let shared = Daily()
    static let task = "app.xteink.morning"

    private let lock = NSLock()
    private let folder = FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask)[0].appendingPathComponent("Daily", isDirectory: true)
    private var about: [String: String]

    private init() {
        about = (try? JSONDecoder().decode([String: String].self, from: Data(contentsOf: folder.appendingPathComponent("daily.json")))) ?? [:]
    }

    /// id, name and the last day there is a picture for. Empty when it is off.
    var state: [String: String] {
        lock.lock(); defer { lock.unlock() }
        return about.filter { ["id", "name", "until"].contains($0.key) }
    }

    func set(id: String, name: String, days: [(day: String, png: Data)], sent: Bool = false) throws {
        lock.lock(); defer { lock.unlock() }
        try? FileManager.default.removeItem(at: folder)
        about = [:]
        guard let last = days.map(\.day).max() else { return }
        try FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
        for one in days { try one.png.write(to: folder.appendingPathComponent(one.day + ".png")) }
        about = ["id": id, "name": name, "until": last]
        if sent { about["sent"] = DayName.format(Date()) }
        save()
    }

    /// Puts today's picture in the queue, once a day.
    func today(_ send: DeviceSend) {
        lock.lock()
        let day = DayName.format(Date())
        guard about["sent"] != day, let png = try? Data(contentsOf: folder.appendingPathComponent(day + ".png")) else { return lock.unlock() }
        about["sent"] = day
        save()
        lock.unlock()
        do { try send.addFile(name: "Every morning.png", data: png, send: true, sleep: true, plain: true) } catch {
            lock.lock(); about["sent"] = nil; save(); lock.unlock()
        }
    }

    private func save() { try? JSONEncoder().encode(about).write(to: folder.appendingPathComponent("daily.json"), options: .atomic) }

    /// iOS decides when this runs, mostly at night or early in the morning.
    static func askForMorning() {
        #if os(iOS)
        let request = BGAppRefreshTaskRequest(identifier: task)
        request.earliestBeginDate = Date().addingTimeInterval(3 * 3600)
        try? BGTaskScheduler.shared.submit(request)
        #endif
    }

    /// Sends what waits, for as long as iOS lets the app run unseen.
    static func morning(_ send: DeviceSend) async {
        askForMorning()
        shared.today(send)
        send.resume()
        for _ in 0..<40 {
            try? await Task.sleep(for: .milliseconds(500))
            if Task.isCancelled || !send.isWaiting { break }
        }
        send.pause()
    }
}
