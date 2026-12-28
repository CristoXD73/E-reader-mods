import Foundation
import CoreLocation

struct Sighting: Codable, Identifiable {
    var t: TimeInterval
    var lat: Double
    var lon: Double
    var acc: Int
    var name: String
    var source: String
    var id: String { "\(t)-\(lat)-\(lon)" }
}

final class LocationHistory {
    static let shared = LocationHistory()

    private let lock = NSLock()
    private let url: URL
    private var items: [Sighting] = []

    private init() {
        let base = FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask).first!
        let folder = base.appendingPathComponent("XteinkFind", isDirectory: true)
        try? FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
        url = folder.appendingPathComponent("history.json")
        if let data = try? Data(contentsOf: url), let saved = try? JSONDecoder().decode([Sighting].self, from: data) {
            // Older versions wrote the same place down every two minutes.
            for one in saved {
                if let last = items.last, Self.same(last, one) {
                    items[items.count - 1].t = one.t
                    if last.name == last.source { items[items.count - 1].name = one.name }
                } else { items.append(one) }
            }
        }
    }

    func all() -> [Sighting] {
        lock.lock(); defer { lock.unlock() }
        return items
    }

    /// The same place again only moves its time forward, so the list shows places and not minutes.
    func record(place: CLLocation, source: String) {
        guard place.horizontalAccuracy >= 0, place.horizontalAccuracy < 2000 else { return }
        add(Sighting(t: Date().timeIntervalSince1970, lat: place.coordinate.latitude, lon: place.coordinate.longitude,
                     acc: max(1, Int(place.horizontalAccuracy.rounded())), name: source, source: source))
    }

    /// Only when the reader was somewhere after the phone last saw it.
    func recordFromReader(lat: Double, lon: Double, at: TimeInterval, name: String) {
        if let last = all().last, at < last.t + 3600 { return }
        add(Sighting(t: at, lat: lat, lon: lon, acc: 5000, name: name, source: Self.fromReader))
    }

    static let fromReader = "The reader's own note"

    private func add(_ sighting: Sighting) {
        lock.lock()
        var fresh = sighting
        if let last = items.last, Self.same(last, sighting) {
            fresh.name = last.name
            if last.acc < sighting.acc { (fresh.lat, fresh.lon, fresh.acc) = (last.lat, last.lon, last.acc) }
            items[items.count - 1] = fresh
        } else {
            items.append(fresh)
            if items.count > 80 { items.removeFirst(items.count - 80) }
        }
        save()
        lock.unlock()
        if fresh.name == fresh.source { nameLatest(fresh) }
    }

    private static func same(_ a: Sighting, _ b: Sighting) -> Bool {
        if a.source == fromReader || b.source == fromReader { return false }
        let far = CLLocation(latitude: a.lat, longitude: a.lon).distance(from: CLLocation(latitude: b.lat, longitude: b.lon))
        return far < 150
    }

    /// Call with the lock held.
    private func save() {
        if let data = try? JSONEncoder().encode(items) { try? data.write(to: url, options: .atomic) }
        DispatchQueue.main.async { NotificationCenter.default.post(name: Self.changed, object: nil) }
    }

    static let changed = Notification.Name("XteinkPlacesChanged")

    private func nameLatest(_ sighting: Sighting) {
        let geocoder = CLGeocoder()
        geocoder.reverseGeocodeLocation(CLLocation(latitude: sighting.lat, longitude: sighting.lon)) { [weak self] marks, _ in
            guard let self, let mark = marks?.first else { return }
            let parts = [mark.name, mark.locality].compactMap { $0 }.filter { !$0.isEmpty }
            guard !parts.isEmpty else { return }
            self.lock.lock()
            if let index = self.items.lastIndex(where: { $0.lat == sighting.lat && $0.lon == sighting.lon }) {
                self.items[index].name = parts.joined(separator: ", ")
                self.save()
            }
            self.lock.unlock()
        }
    }
}
