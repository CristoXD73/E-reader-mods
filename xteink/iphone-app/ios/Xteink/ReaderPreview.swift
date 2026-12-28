import Foundation
import ImageIO

enum ReaderPreview {
    struct Snapshot {
        /// Nothing when the reader's sleep screen cannot be copied; keep the last picture then.
        var png: Data?
        var asleep: Bool
        var label: String
    }

    static func capture(link: X4Link) throws -> Snapshot {
        let status = try link.ask("status")
        ReaderWatch.shared.noted(status)
        if (status["state"] as? String) == "nap" {
            return Snapshot(png: sleepPNG(link: link), asleep: true, label: "Asleep")
        }
        let shot = try link.screen()
        return Snapshot(png: try shot.png(), asleep: false, label: shot.name)
    }

    /// The owner's sleep picture from the memory card. Other sleep screens are drawn by the reader itself.
    static func sleepPNG(link: X4Link) -> Data? {
        let mode = (try? link.settings())?["sleepScreen"] as? Int ?? 2
        let single: [String], folders: [String]
        switch mode {
        case 2, 4: (single, folders) = (["/sleep.bmp"], ["/.sleep", "/sleep"])
        case 7, 8: (single, folders) = (["/sleep-overlay.bmp", "/sleep-overlay.png"], ["/.sleep-overlay", "/sleep-overlay"])
        default: return nil
        }
        for path in single { if let png = picture(link, path) { return png } }
        for folder in folders {
            for name in ((try? link.list(folder)) ?? []).compactMap({ $0["name"] as? String }) {
                guard name.lowercased().hasSuffix(".bmp") || name.lowercased().hasSuffix(".png") else { continue }
                return picture(link, folder + "/" + name)
            }
        }
        return nil
    }

    private static func picture(_ link: X4Link, _ path: String) -> Data? {
        guard !link.isBroken, let data = try? link.get(path), !data.isEmpty,
              let source = CGImageSourceCreateWithData(data as CFData, nil),
              let image = CGImageSourceCreateImageAtIndex(source, 0, nil) else { return nil }
        return EinkImage.png(from: image)
    }
}
