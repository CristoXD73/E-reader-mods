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
            items = saved
        }
    }

    func all() -> [Sighting] {
        lock.lock(); defer { lock.unlock() }
        return items
    }

    func record(place: CLLocation, source: String) {
        guard place.horizontalAccuracy >= 0 else { return }
        let sighting = Sighting(
            t: Date().timeIntervalSince1970,
            lat: place.coordinate.latitude,
            lon: place.coordinate.longitude,
            acc: max(1, Int(place.horizontalAccuracy.rounded())),
            name: source,
            source: source
        )
        lock.lock()
        if let last = items.last,
           abs(last.lat - sighting.lat) < 0.00015,
           abs(last.lon - sighting.lon) < 0.00015,
           sighting.t - last.t < 120 {
            items[items.count - 1] = sighting
        } else {
            items.append(sighting)
            if items.count > 80 { items.removeFirst(items.count - 80) }
        }
        let snapshot = items
        lock.unlock()
        if let data = try? JSONEncoder().encode(snapshot) {
            try? data.write(to: url, options: .atomic)
        }
        nameLatest(sighting)
    }

    func payload() -> [String: Any] {
        let rows = all().suffix(10).reversed()
        let seen = rows.map { row -> [String: Any] in
            ["t": Int(row.t), "lat": row.lat, "lon": row.lon, "acc": row.acc, "name": row.name]
        }
        let stays = seen.map { item -> [String: Any] in
            ["lat": item["lat"]!, "lon": item["lon"]!, "acc": item["acc"]!, "from": item["t"]!, "to": item["t"]!, "times": 1, "name": item["name"]!]
        }
        return ["seen": Array(seen), "stays": Array(stays)]
    }

    private func nameLatest(_ sighting: Sighting) {
        let geocoder = CLGeocoder()
        geocoder.reverseGeocodeLocation(CLLocation(latitude: sighting.lat, longitude: sighting.lon)) { [weak self] marks, _ in
            guard let self, let mark = marks?.first else { return }
            let parts = [mark.name, mark.locality, mark.administrativeArea].compactMap { $0 }.filter { !$0.isEmpty }
            let name = parts.isEmpty ? sighting.source : parts.joined(separator: ", ")
            self.lock.lock()
            if let index = self.items.lastIndex(where: { $0.t == sighting.t && $0.lat == sighting.lat && $0.lon == sighting.lon }) {
                self.items[index].name = name
            }
            let snapshot = self.items
            self.lock.unlock()
            if let data = try? JSONEncoder().encode(snapshot) {
                try? data.write(to: self.url, options: .atomic)
            }
        }
    }
}
