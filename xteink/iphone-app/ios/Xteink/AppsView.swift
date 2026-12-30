import SwiftUI

/// Small apps for the reader itself. They come with this app and go to the reader's /plugins folder.
struct ReaderApp: Identifiable {
    var id: String
    var folder: String
    var title: String
    var about: String
    var binary: Data
    var manifest: Data
    var picture: Data?

    static let all: [ReaderApp] = ["calendar", "habits", "twenty48", "mines"].compactMap { load($0) }

    private static func load(_ folder: String) -> ReaderApp? {
        guard let root = Bundle.main.resourceURL?.appendingPathComponent("ReaderApps", isDirectory: true),
              let binary = try? Data(contentsOf: root.appendingPathComponent("apps/\(folder)/app.bin")),
              let manifest = try? Data(contentsOf: root.appendingPathComponent("apps/\(folder)/manifest.json")),
              let words = try? JSONSerialization.jsonObject(with: manifest) as? [String: Any],
              let id = words["id"] as? String else { return nil }
        return ReaderApp(id: id, folder: folder, title: words["title"] as? String ?? folder, about: words["description"] as? String ?? "",
                         binary: binary, manifest: manifest,
                         picture: try? Data(contentsOf: root.appendingPathComponent("pictures/\(folder).png")))
    }
}

final class AppSender: ObservableObject {
    static let shared = AppSender()

    enum State: Equatable { case none, waiting, sending(Double), there, failed(String) }

    @Published private(set) var states: [String: State] = [:]

    private let queue = DispatchQueue(label: "app.xteink.apps", qos: .userInitiated)

    var busy: Bool {
        states.values.contains { state in
            switch state {
            case .waiting, .sending: return true
            default: return false
            }
        }
    }

    func send(_ apps: [ReaderApp]) {
        for app in apps { states[app.id] = .waiting }
        queue.async {
            for app in apps {
                do {
                    try ReaderHub.shared.run { try self.put(app, $0) }
                    self.set(app, .there)
                } catch {
                    self.set(app, .failed(error.localizedDescription))
                    // The others would only wait for the same silence.
                    if !(error is Clash) {
                        for rest in apps where rest.id != app.id {
                            DispatchQueue.main.async { if self.states[rest.id] == .waiting { self.states[rest.id] = State.none } }
                        }
                        return
                    }
                }
            }
        }
    }

    /// Which ones the reader already has, if it is listening right now.
    func look() {
        guard !busy else { return }
        queue.async {
            try? ReaderHub.shared.run(.quick) { link in
                for app in ReaderApp.all {
                    let same = Self.same(try? link.get("/plugins/\(app.folder)/manifest.json"), app.manifest)
                        && Self.same(try? link.get("/plugins/\(app.folder)/app.bin"), app.binary)
                    if link.isBroken { return }
                    self.set(app, same ? .there : State.none)
                }
            }
        }
    }

    private struct Clash: LocalizedError {
        var errorDescription: String? { "The reader already has a different app in this place. Nothing was changed." }
    }

    /// Only these two files are written: the app keeps its saves beside them. The reader checks each file's sum itself.
    private func put(_ app: ReaderApp, _ link: X4Link) throws {
        let place = "/plugins/\(app.folder)"
        if let old = try? link.get(place + "/manifest.json"),
           let words = try? JSONSerialization.jsonObject(with: old) as? [String: Any],
           words["id"] as? String != app.id { throw Clash() }
        try link.put(app.binary, path: place + "/app.bin") { done, of in
            self.set(app, .sending(Double(done) / Double(max(of, 1))))
        }
        try link.put(app.manifest, path: place + "/manifest.json")
    }

    private static func same(_ a: Data?, _ b: Data) -> Bool { a == b }

    private func set(_ app: ReaderApp, _ state: State) { DispatchQueue.main.async { self.states[app.id] = state } }
}

struct AppsView: View {
    @EnvironmentObject var model: AppModel
    @ObservedObject private var sender = AppSender.shared

    var body: some View {
        ScrollView {
            VStack(alignment: .leading, spacing: 18) {
                HStack(alignment: .firstTextBaseline) {
                    Text("Small apps for the reader").font(Look.font(20))
                    Spacer()
                    pill("Send all", on: true) { sender.send(ReaderApp.all) }
                        .disabled(sender.busy).opacity(sender.busy ? 0.4 : 1)
                }
                Text("They open after the next reader update. You can send them now.")
                    .font(Look.font(16)).foregroundStyle(Look.quiet)
                LazyVGrid(columns: [GridItem(.flexible(), spacing: 14, alignment: .top), GridItem(.flexible(), alignment: .top)], spacing: 22) {
                    ForEach(ReaderApp.all) { card($0) }
                }
            }
            .padding(.horizontal, 20)
            .padding(.top, 12)
            .padding(.bottom, 100)
        }
        .background(Look.ink.ignoresSafeArea())
        .foregroundStyle(Look.bone)
        .onAppear { sender.look() }
    }

    private func card(_ app: ReaderApp) -> some View {
        VStack(alignment: .leading, spacing: 8) {
            if let data = app.picture, let shown = ControlView.image(data) {
                shown.resizable().scaledToFit()
                    .clipShape(RoundedRectangle(cornerRadius: 8))
                    .padding(5)
                    .background(Look.raised, in: RoundedRectangle(cornerRadius: 12))
                    .accessibilityHidden(true)
            }
            Text(app.title).font(Look.font(19, .medium))
            Text(app.about).font(Look.font(14)).foregroundStyle(Look.quiet)
                .lineLimit(2, reservesSpace: true)
            status(app)
        }
    }

    @ViewBuilder
    private func status(_ app: ReaderApp) -> some View {
        switch sender.states[app.id] ?? State.none {
        case .none:
            pill("Send", on: false) { sender.send([app]) }.accessibilityLabel("Send \(app.title)")
        case .waiting:
            Text("Waiting").font(Look.font(15)).foregroundStyle(Look.quiet).frame(minHeight: 40)
        case .sending(let part):
            ProgressView(value: part).tint(Look.bone).frame(minHeight: 40)
        case .there:
            Label("On your \(model.readerName)", systemImage: "checkmark").font(Look.font(15)).frame(minHeight: 40)
        case .failed(let why):
            pill("Try again", on: false) { sender.send([app]) }.accessibilityLabel("Try \(app.title) again")
            Text(why).font(Look.font(13)).foregroundStyle(Look.quiet)
        }
    }

    private typealias State = AppSender.State

    private func pill(_ title: String, on: Bool, action: @escaping () -> Void) -> some View {
        Button(action: action) {
            Text(title).font(Look.font(16, .medium))
                .padding(.horizontal, 20)
                .frame(minHeight: 40)
                .foregroundStyle(on ? Look.ink : Look.bone)
                .background(on ? Look.sky : Look.raised, in: Capsule())
        }
        .buttonStyle(.plain)
    }
}
