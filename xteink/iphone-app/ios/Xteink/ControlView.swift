import SwiftUI
#if canImport(UIKit)
import UIKit
#elseif canImport(AppKit)
import AppKit
#endif

struct ControlView: View {
    @EnvironmentObject var model: AppModel
    @Environment(\.scenePhase) private var scenePhase
    @State private var image: Data?
    @State private var label = "Looking for the reader"
    @State private var asleep = false
    @State private var note = ""

    var body: some View {
        VStack(spacing: 16) {
            Text(model.readerName)
                .font(.system(size: 28, weight: .semibold))
                .frame(maxWidth: .infinity, alignment: .leading)
            Text(label)
                .font(.system(size: 15))
                .foregroundStyle(Color(white: 0.7))
                .frame(maxWidth: .infinity, alignment: .leading)

            screen
                .frame(maxWidth: 280)

            LazyVGrid(columns: Array(repeating: GridItem(.flexible(), spacing: 8), count: 4), spacing: 8) {
                control("Page back") { send(["key": "prev"]) }
                control("Page on") { send(["key": "next"]) }
                control("Back") { send(["key": "back"]) }
                control("Home") { send(["key": "home"]) }
                control("Wake") { send(["wake": true]) }
                control("Sleep") { send(["sleep": true]) }
                control("Refresh") { refresh(force: true) }
                Color.clear.frame(minHeight: 40)
            }
            if !note.isEmpty {
                Text(note)
                    .font(.system(size: 13))
                    .foregroundStyle(Color(white: 0.62))
                    .frame(maxWidth: .infinity, alignment: .leading)
            }
            Spacer()
        }
        .padding(.horizontal, 20)
        .padding(.top, 18)
        .padding(.bottom, 108)
        .background(Color.black.ignoresSafeArea())
        .foregroundStyle(.white)
        .onAppear { refresh(force: true) }
        .onChange(of: scenePhase) { _, phase in
            if phase == .active, model.tab == .control { refresh(force: true) }
        }
        .task(id: liveKey) {
            while !Task.isCancelled {
                try? await Task.sleep(nanoseconds: 1_500_000_000)
                if model.tab == .control, scenePhase == .active {
                    refresh(force: false)
                }
            }
        }
    }

    private var liveKey: String {
        "\(model.tab == .control)-\(scenePhase == .active)"
    }

    @ViewBuilder
    private var screen: some View {
        GeometryReader { geo in
            ZStack {
                RoundedRectangle(cornerRadius: 18).fill(Color(white: 0.12))
                if let image, let shown = platformImage(image) {
                    shown
                        .resizable()
                        .scaledToFit()
                        .clipShape(RoundedRectangle(cornerRadius: 12))
                        .padding(10)
                } else {
                    Text(asleep ? "Asleep" : "No screen yet")
                        .foregroundStyle(Color(white: 0.6))
                }
            }
            .contentShape(Rectangle())
            .gesture(DragGesture(minimumDistance: 0).onEnded { value in
                let w = max(geo.size.width, 1), h = max(geo.size.height, 1)
                let start = value.startLocation, end = value.location
                if hypot(end.x - start.x, end.y - start.y) > 28 {
                    send(["swipe": true, "x1": start.x / w, "y1": start.y / h, "x2": end.x / w, "y2": end.y / h])
                } else {
                    send(["x": end.x / w, "y": end.y / h])
                }
            })
            .overlay(alignment: .top) {
                if asleep {
                    Text("Asleep")
                        .font(.system(size: 13, weight: .semibold))
                        .padding(.horizontal, 10)
                        .padding(.vertical, 5)
                        .background(.black.opacity(0.55), in: Capsule())
                        .padding(.top, 16)
                }
            }
        }
        .aspectRatio(480 / 800, contentMode: .fit)
    }

    private func control(_ title: String, action: @escaping () -> Void) -> some View {
        Button(action: action) {
            Text(title)
                .font(.system(size: 13, weight: .semibold))
                .lineLimit(1)
                .minimumScaleFactor(0.7)
                .frame(maxWidth: .infinity, minHeight: 40)
        }
        .buttonStyle(.glass)
    }

    private func refresh(force: Bool) {
        DispatchQueue.global().async {
            do {
                let snap = try model.deviceSend.preview(stable: true)
                DispatchQueue.main.async {
                    model.noteReaderSeen(source: "Reachable over Wi-Fi")
                    guard let snap else { return }
                    if force || image != snap.png { image = snap.png }
                    asleep = snap.asleep
                    label = snap.asleep ? "Asleep" : snap.label
                    note = snap.exact ? "" : snap.label
                }
            } catch {
                DispatchQueue.main.async {
                    label = error.localizedDescription
                }
            }
        }
    }

    private func send(_ body: [String: Any]) {
        DispatchQueue.global().async {
            do {
                try model.deviceSend.control(body)
                let snap = try model.deviceSend.preview(stable: true)
                DispatchQueue.main.async {
                    guard let snap else { return }
                    image = snap.png
                    asleep = snap.asleep
                    label = snap.asleep ? "Asleep" : snap.label
                }
            } catch {
                DispatchQueue.main.async { note = error.localizedDescription }
            }
        }
    }

    private func platformImage(_ data: Data) -> Image? {
        #if canImport(UIKit)
        guard let image = UIImage(data: data) else { return nil }
        return Image(uiImage: image)
        #else
        guard let image = NSImage(data: data) else { return nil }
        return Image(nsImage: image)
        #endif
    }
}
