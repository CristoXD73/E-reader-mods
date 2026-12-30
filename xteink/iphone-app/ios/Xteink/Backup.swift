import Foundation

/// Copies the reader's memory card to this phone, where the Files app shows it. Files that are already here are not fetched again.
final class Backup: ObservableObject {
    static let shared = Backup()

    @Published private(set) var busy = false
    @Published private(set) var line = ""
    @Published private(set) var part = 0.0
    @Published private(set) var doneAt = UserDefaults.standard.object(forKey: "backupAt") as? Double

    static let folder = FileManager.default.urls(for: .documentDirectory, in: .userDomainMask)[0].appendingPathComponent("Reader backup", isDirectory: true)

    private let lock = NSLock()
    private var stopped = false

    private struct File { var path: String; var size: Int }

    /// Passwords and keys stay on the reader.
    static func isSecret(_ name: String) -> Bool {
        let name = name.lowercased()
        return name.hasPrefix("wifi.json") || name.hasPrefix("libby.json") || name == "card.bin" || name.hasSuffix(".key") || name.hasSuffix(".pem")
    }

    /// The reader makes these folders again from the books. Only the place in the book is worth keeping.
    static func isMadeAgain(_ folder: String) -> Bool { ["epub_", "xtc_", "txt_"].contains(where: folder.hasPrefix) }

    func start() {
        guard !busy else { return }
        busy = true; line = "Looking at the card"; part = 0
        lock.lock(); stopped = false; lock.unlock()
        DispatchQueue.global(qos: .utility).async {
            let words = self.copy()
            DispatchQueue.main.async { self.busy = false; self.line = words }
        }
    }

    func stop() { lock.lock(); stopped = true; lock.unlock() }

    private var isStopped: Bool { lock.lock(); defer { lock.unlock() }; return stopped }

    private func copy() -> String {
        var failed = 0
        do {
            var files: [File] = []
            try ReaderHub.shared.run(.full) { try self.walk($0, "", &files) }
            let all = max(1, files.reduce(0) { $0 + $1.size + 2000 })
            var past = 0
            for (i, file) in files.enumerated() {
                if isStopped { return "Stopped. \(i) of \(files.count) files are here. Start again to go on." }
                do { try fetch(file) } catch {
                    if isStopped || !Self.reachable() { return "The reader stopped answering after \(i) of \(files.count) files. Wake it and start again to go on." }
                    failed += 1
                }
                past += file.size + 2000
                let part = Double(past) / Double(all)
                DispatchQueue.main.async { self.part = part; self.line = "\(i + 1) of \(files.count) files" }
            }
            var home = Self.folder, rule = URLResourceValues()
            rule.isExcludedFromBackup = true  // it would fill iCloud
            try? home.setResourceValues(rule)
            let now = Date().timeIntervalSince1970
            UserDefaults.standard.set(now, forKey: "backupAt")
            DispatchQueue.main.async { self.doneAt = now }
            return failed == 0 ? "\(files.count) files are safe on this phone." : "\(files.count - failed) files are here. \(failed) could not be read."
        } catch { return error.localizedDescription }
    }

    private static func reachable() -> Bool { (try? ReaderHub.shared.run(.quick) { try $0.ask("status") }) != nil }

    private func walk(_ link: X4Link, _ folder: String, _ files: inout [File]) throws {
        if isStopped { return }
        let inside = (folder as NSString).lastPathComponent
        for row in try link.list(folder.isEmpty ? "/" : folder) {
            guard let name = row["name"] as? String, !name.isEmpty, name != ".", name != "..", !name.contains("/"), !name.contains("\\"), !Self.isSecret(name) else { continue }
            let path = folder + "/" + name
            if row["dir"] as? Bool == true || (row["dir"] as? NSNumber)?.intValue == 1 {
                if path != "/.crosspoint/tmp", path.split(separator: "/").count < 12 { try walk(link, path, &files) }
            } else if !Self.isMadeAgain(inside) || name.contains("progress") || name.contains("bookmark") {
                files.append(File(path: path, size: (row["size"] as? NSNumber)?.intValue ?? 0))
            }
        }
    }

    private func fetch(_ file: File) throws {
        let to = Self.folder.appendingPathComponent(String(file.path.dropFirst()))
        let there = (try? FileManager.default.attributesOfItem(atPath: to.path)[.size] as? NSNumber)?.intValue
        // Small files change without changing size: settings, places in books.
        if let there, there == file.size, file.size > 64 << 10 { return }
        try FileManager.default.createDirectory(at: to.deletingLastPathComponent(), withIntermediateDirectories: true)
        let half = to.deletingLastPathComponent().appendingPathComponent(".half")
        FileManager.default.createFile(atPath: half.path, contents: nil)
        let hand = try FileHandle(forWritingTo: half)
        defer { try? hand.close(); try? FileManager.default.removeItem(at: half) }
        var problem: Error?
        _ = try ReaderHub.shared.run(.quick) { link in
            try link.ask("get", extra: ["path": file.path], onData: { piece in
                do { try hand.write(contentsOf: piece) } catch { problem = error }
            })
        }
        if let problem { throw problem }
        try? hand.close()
        try? FileManager.default.removeItem(at: to)
        try FileManager.default.moveItem(at: half, to: to)
    }
}
