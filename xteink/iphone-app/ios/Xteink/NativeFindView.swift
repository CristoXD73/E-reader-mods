import SwiftUI
import MapKit
import CoreLocation

struct NativeFindView: View {
    @EnvironmentObject var model: AppModel
    @State private var stays: [Sighting] = []
    @State private var problem = ""
    @State private var battery: Int?
    @State private var jobNote = ""
    @State private var position: MapCameraPosition = .automatic

    var body: some View {
        ZStack(alignment: .bottom) {
            map
            sheet
        }
        .background(Color.black.ignoresSafeArea())
        .foregroundStyle(.white)
        .onAppear { reload(freshReader: true) }
        .task {
            while !Task.isCancelled {
                try? await Task.sleep(nanoseconds: 8_000_000_000)
                if model.tab == .find { reload(freshReader: false) }
            }
        }
    }

    @ViewBuilder
    private var map: some View {
        if stays.isEmpty {
            ZStack {
                Color(red: 0.10, green: 0.10, blue: 0.09)
                GridBackground()
                VStack(spacing: 8) {
                    Image(systemName: "location.slash")
                        .font(.system(size: 28, weight: .semibold))
                    Text("No location yet")
                        .font(.system(size: 20, weight: .semibold))
                    Text("A place is saved when this device can reach \(model.readerName) or hear it nearby.")
                        .font(.system(size: 14))
                        .foregroundStyle(Color(white: 0.7))
                        .multilineTextAlignment(.center)
                        .padding(.horizontal, 32)
                }
                .padding(.bottom, 280)
            }
            .ignoresSafeArea()
        } else {
            Map(position: $position) {
                ForEach(stays) { stay in
                    Marker(stay.name, coordinate: CLLocationCoordinate2D(latitude: stay.lat, longitude: stay.lon))
                }
            }
            .mapStyle(.standard(elevation: .flat, pointsOfInterest: .excludingAll))
            .ignoresSafeArea()
        }
    }

    private var sheet: some View {
        VStack(alignment: .leading, spacing: 12) {
            Capsule()
                .fill(Color.black.opacity(0.18))
                .frame(width: 40, height: 4)
                .frame(maxWidth: .infinity)
            Text(stays.first?.name ?? "No location yet")
                .font(.system(size: 22, weight: .semibold))
                .foregroundStyle(Color(white: 0.12))
            Text(subtitle)
                .font(.system(size: 15))
                .foregroundStyle(Color(white: 0.32))
            if !problem.isEmpty {
                Text(problem)
                    .font(.system(size: 13))
                    .foregroundStyle(Color(red: 0.55, green: 0.18, blue: 0.12))
            }
            if let battery {
                Text("Battery \(battery)%")
                    .font(.system(size: 14, weight: .semibold))
                    .foregroundStyle(Color(white: 0.2))
            }
            HStack(spacing: 8) {
                Button("Ping") { ping() }
                    .buttonStyle(.borderedProminent)
                    .tint(.black)
                Button("Wake") { wake() }
                    .buttonStyle(.bordered)
                Button("Look again") { reload(freshReader: true) }
                    .buttonStyle(.bordered)
            }
            if !jobNote.isEmpty {
                Text(jobNote)
                    .font(.system(size: 13))
                    .foregroundStyle(Color(white: 0.32))
            }
            if stays.isEmpty {
                Text("Last 10 locations")
                    .font(.system(size: 15, weight: .semibold))
                    .foregroundStyle(Color(white: 0.12))
                Text("None yet.")
                    .font(.system(size: 14))
                    .foregroundStyle(Color(white: 0.38))
            } else {
                Text("Last 10 locations")
                    .font(.system(size: 15, weight: .semibold))
                    .foregroundStyle(Color(white: 0.12))
                ForEach(Array(stays.prefix(10))) { stay in
                    VStack(alignment: .leading, spacing: 2) {
                        Text(stay.name).font(.system(size: 15, weight: .semibold)).foregroundStyle(Color(white: 0.12))
                        Text(Self.when(stay.t)).font(.system(size: 13)).foregroundStyle(Color(white: 0.38))
                    }
                }
            }
        }
        .padding(18)
        .padding(.bottom, 118)
        .frame(maxWidth: .infinity, alignment: .leading)
        .background(Color(red: 0.91, green: 0.89, blue: 0.85), in: UnevenRoundedRectangle(topLeadingRadius: 28, bottomLeadingRadius: 0, bottomTrailingRadius: 0, topTrailingRadius: 28))
    }

    private var subtitle: String {
        if let stay = stays.first {
            return "Seen \(Self.when(stay.t))"
        }
        return "A place is saved when this device can reach the reader or hear it nearby."
    }

    private func reload(freshReader: Bool) {
        DispatchQueue.global().async {
            let snap = model.deviceFind.snapshot()
            let reader = freshReader ? model.deviceFind.readerStatus() : [:]
            let job = model.deviceFind.jobStatus()
            let history = LocationHistory.shared.all().suffix(10).reversed()
            DispatchQueue.main.async {
                stays = Array(history)
                problem = snap["problem"] as? String ?? ""
                if let value = reader["battery"] as? Int { battery = value }
                if let step = job["step"] as? String, !step.isEmpty {
                    jobNote = step == "failed" ? (job["why"] as? String ?? "No answer") : step.capitalized
                }
                if let first = stays.first {
                    position = .region(MKCoordinateRegion(
                        center: CLLocationCoordinate2D(latitude: first.lat, longitude: first.lon),
                        span: MKCoordinateSpan(latitudeDelta: 0.02, longitudeDelta: 0.02)
                    ))
                }
            }
        }
    }

    private func ping() {
        model.deviceFind.ping()
        jobNote = "Waiting"
    }

    private func wake() {
        model.deviceFind.wake()
        jobNote = "Waiting"
    }

    private static func when(_ t: TimeInterval) -> String {
        let date = Date(timeIntervalSince1970: t)
        let formatter = DateFormatter()
        formatter.dateStyle = .medium
        formatter.timeStyle = .short
        return formatter.string(from: date)
    }
}

private struct GridBackground: View {
    var body: some View {
        Canvas { context, size in
            let step: CGFloat = 28
            var path = Path()
            var x: CGFloat = 0
            while x <= size.width {
                path.move(to: CGPoint(x: x, y: 0))
                path.addLine(to: CGPoint(x: x, y: size.height))
                x += step
            }
            var y: CGFloat = 0
            while y <= size.height {
                path.move(to: CGPoint(x: 0, y: y))
                path.addLine(to: CGPoint(x: size.width, y: y))
                y += step
            }
            context.stroke(path, with: .color(.white.opacity(0.06)), lineWidth: 1)
        }
        .ignoresSafeArea()
    }
}
