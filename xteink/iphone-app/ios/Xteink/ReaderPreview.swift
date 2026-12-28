import Foundation
import ImageIO
#if canImport(UIKit)
import UIKit
#elseif canImport(AppKit)
import AppKit
#endif

enum ReaderPreview {
    struct Snapshot {
        var png: Data
        var asleep: Bool
        var label: String
        var exact: Bool
    }

    static func capture(link: X4Link, waitForStable: Bool) throws -> Snapshot? {
        let status = try link.ask("status")
        let asleep = (status["state"] as? String) == "nap"
        if asleep {
            return try sleepPicture(link: link, status: status)
        }
        guard let png = try stableScreen(link: link, wait: waitForStable) else { return nil }
        let screen = status["screen"] as? String ?? "Awake"
        return Snapshot(png: png, asleep: false, label: screen, exact: true)
    }

    static func sleepPicture(link: X4Link, status: [String: Any]) throws -> Snapshot {
        let settings = readerSettings(link: link, status: status)
        let mode = intValue(settings["sleepScreen"] ?? status["sleepScreen"]) ?? 2
        if let png = customSleepPNG(link: link, mode: mode) {
            return Snapshot(png: png, asleep: true, label: "Asleep", exact: true)
        }
        let note: String
        switch mode {
        case 0: note = "Asleep. The reader is showing its dark sleep screen."
        case 1: note = "Asleep. The reader is showing its light sleep screen."
        case 3, 4, 8: note = "Asleep. The cover sleep screen cannot be copied without waking the reader."
        case 5: note = "Asleep. The reader is showing a blank sleep screen."
        case 6: note = "Asleep. Quick resume keeps the last page. An exact copy would need a firmware change."
        default: note = "Asleep. The sleep picture could not be read from the memory card."
        }
        return Snapshot(png: EinkImage.page(title: "Asleep", subtitle: note), asleep: true, label: "Asleep", exact: false)
    }

    private static func stableScreen(link: X4Link, wait: Bool) throws -> Data? {
        var last = try link.screenPNG()
        let attempts = wait ? 5 : 1
        for _ in 0..<attempts {
            Thread.sleep(forTimeInterval: 0.35)
            let next = try link.screenPNG()
            if next == last { return next }
            last = next
        }
        return nil
    }

    private static func readerSettings(link: X4Link, status: [String: Any]) -> [String: Any] {
        if let nested = status["settings"] as? [String: Any] { return nested }
        if let asked = try? link.ask("settings") { return asked }
        if let asked = try? link.ask("getsettings") { return asked }
        for path in ["/.crosspoint/settings.json", "/.crosspoint/CrossPointSettings.json", "/settings.json"] {
            if let data = try? link.get(path),
               let json = try? JSONSerialization.jsonObject(with: data) as? [String: Any] {
                return json
            }
        }
        return status
    }

    private static func customSleepPNG(link: X4Link, mode: Int) -> Data? {
        var paths: [String] = []
        switch mode {
        case 2, 4:
            paths = ["/sleep.bmp", "/sleep.pxc"] + folderImages(link, "/.sleep") + folderImages(link, "/sleep")
        case 7, 8:
            paths = ["/sleep-overlay.bmp", "/sleep-overlay.png"] + folderImages(link, "/.sleep-overlay") + folderImages(link, "/sleep-overlay")
        default:
            paths = ["/sleep.bmp"]
        }
        for path in paths {
            guard let data = try? link.get(path), !data.isEmpty, let png = png(from: data) else { continue }
            return png
        }
        return nil
    }

    private static func folderImages(_ link: X4Link, _ folder: String) -> [String] {
        let rows = (try? link.list(folder)) ?? []
        return rows.compactMap { row -> String? in
            let name = (row["name"] as? String) ?? (row["path"] as? String) ?? ""
            let lower = name.lowercased()
            guard lower.hasSuffix(".bmp") || lower.hasSuffix(".png") || lower.hasSuffix(".pxc") else { return nil }
            if name.hasPrefix("/") { return name }
            return folder + "/" + name
        }
    }

    static func png(from data: Data) -> Data? {
        guard let source = CGImageSourceCreateWithData(data as CFData, nil),
              let image = CGImageSourceCreateImageAtIndex(source, 0, nil) else { return nil }
        return EinkImage.png(from: image)
    }

    private static func intValue(_ value: Any?) -> Int? {
        if let n = value as? Int { return n }
        if let n = value as? Double { return Int(n) }
        if let s = value as? String { return Int(s) }
        return nil
    }
}
