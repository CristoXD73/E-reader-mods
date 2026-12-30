import SwiftUI
import MapKit
import CoreLocation

struct NativeFindView: View {
    @EnvironmentObject var model: AppModel
    @ObservedObject private var reader = ReaderWatch.shared
    @ObservedObject var find: DeviceFind
    @State private var places: [Sighting] = []
    @State private var showPlaces = false
    @State private var position: MapCameraPosition = .automatic

    var body: some View {
        ZStack(alignment: .bottom) {
            map
            sheet
        }
        .background(Look.ink.ignoresSafeArea())
        .onAppear { load(); find.listenNearby() }
        .onReceive(NotificationCenter.default.publisher(for: LocationHistory.changed)) { _ in load() }
    }

    private var map: some View {
        Map(position: $position) {
            if let last = places.first {
                let spot = CLLocationCoordinate2D(latitude: last.lat, longitude: last.lon)
                if last.acc > 100 {
                    MapCircle(center: spot, radius: Double(last.acc)).foregroundStyle(Look.bone.opacity(0.15))
                }
                Marker(model.readerName, systemImage: "book.closed", coordinate: spot).tint(Look.ink)
            }
        }
        .mapStyle(.standard(elevation: .flat, pointsOfInterest: .excludingAll))
        .safeAreaPadding(.bottom, 330)
        .ignoresSafeArea()
    }

    private var sheet: some View {
        VStack(alignment: .leading, spacing: 14) {
            VStack(alignment: .leading, spacing: 3) {
                Text(places.first?.name ?? "No place yet").font(Look.font(26, .light)).lineLimit(2)
                Text(about).font(Look.font(15)).foregroundStyle(Look.ink.opacity(0.65))
            }
            Button { busy ? find.stopPing() : find.ping() } label: {
                HStack(spacing: 10) {
                    if busy { ProgressView().tint(Look.bone) } else { Image(systemName: "light.max") }
                    Text(busy ? "Stop" : "Flash its light")
                }
                .font(Look.font(18, .medium))
                .frame(maxWidth: .infinity, minHeight: 52)
                .foregroundStyle(Look.bone)
                .background(Look.ink, in: Capsule())
            }
            .buttonStyle(.plain)
            if !words.isEmpty {
                Text(words).font(Look.font(15)).foregroundStyle(Look.ink.opacity(0.75)).fixedSize(horizontal: false, vertical: true)
            }
            Toggle(isOn: Binding(get: { find.signalOn ?? true }, set: { find.setSignal($0) })) {
                VStack(alignment: .leading, spacing: 1) {
                    Text("Location signal").font(Look.font(17, .medium))
                    Text(find.signalNote.isEmpty ? (find.signalOn == false ? "Off. Saves battery, but iPhones cannot place it." : "iPhones nearby can place it while it sleeps, without Wi-Fi.") : find.signalNote)
                        .font(Look.font(14)).foregroundStyle(Look.ink.opacity(0.65)).fixedSize(horizontal: false, vertical: true)
                }
            }
            .tint(Color(red: 0.33, green: 0.56, blue: 0.25))
            .disabled(find.signalBusy)
            if places.count > 1 {
                Button { withAnimation(.snappy) { showPlaces.toggle() } } label: {
                    HStack {
                        Text("Earlier places")
                        Spacer()
                        Image(systemName: "chevron.down").rotationEffect(.degrees(showPlaces ? 180 : 0))
                    }
                    .font(Look.font(15, .medium))
                    .frame(minHeight: 32)
                    .contentShape(Rectangle())
                }
                .buttonStyle(.plain)
                if showPlaces {
                    ScrollView {
                        VStack(alignment: .leading, spacing: 10) {
                            ForEach(places.dropFirst()) { place in
                                HStack(alignment: .firstTextBaseline) {
                                    Text(place.name).lineLimit(1)
                                    Spacer()
                                    Text(Self.when(place.t)).foregroundStyle(Look.ink.opacity(0.6))
                                }
                                .font(Look.font(15))
                            }
                        }
                    }
                    .frame(maxHeight: 180)
                }
            }
        }
        .foregroundStyle(Look.ink)
        .padding(20)
        .padding(.bottom, 74)
        .frame(maxWidth: .infinity, alignment: .leading)
        .background {
            UnevenRoundedRectangle(topLeadingRadius: 28, topTrailingRadius: 28).fill(Look.bone).ignoresSafeArea(edges: .bottom)
        }
    }

    private var busy: Bool {
        switch find.step {
        case .calling, .waiting, .waking, .flashing: return true
        default: return false
        }
    }

    private var about: String {
        guard let last = places.first else {
            return "This phone saves the place each time it reaches \(model.readerName)."
        }
        var text = "Last here \(Self.when(last.t))"
        if last.source == LocationHistory.fromReader { text = "Around here \(Self.when(last.t))" }
        if let battery = reader.battery { text += " · \(battery)%" }
        return text
    }

    private var words: String {
        switch find.step {
        case .idle, .stopped: return ""
        case .calling: return "Calling it."
        case .waiting: return "Calling it over Bluetooth. Stay near it and keep this open."
        case .waking: return "Found it. Waking it up."
        case .flashing: return "Flashing now. Look for the light."
        case .done: return "It flashed. Not seen it? Flash it again."
        case .failed(let why): return why
        }
    }

    private func load() {
        let before = places.first?.id
        places = Array(LocationHistory.shared.all().suffix(10).reversed())
        guard let first = places.first, first.id != before else { return }
        let span = first.acc > 1000 ? 0.12 : 0.012
        position = .region(MKCoordinateRegion(center: CLLocationCoordinate2D(latitude: first.lat, longitude: first.lon),
                                              span: MKCoordinateSpan(latitudeDelta: span, longitudeDelta: span)))
    }

    private static func when(_ t: TimeInterval) -> String {
        let date = Date(timeIntervalSince1970: t)
        if Date().timeIntervalSince(date) < 90 { return "just now" }
        return date.formatted(.relative(presentation: .named))
    }
}
