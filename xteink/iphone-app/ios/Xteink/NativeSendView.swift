import SwiftUI
import UniformTypeIdentifiers
#if canImport(UIKit)
import UIKit
#elseif canImport(AppKit)
import AppKit
#endif

struct NativeSendView: View {
    @EnvironmentObject var model: AppModel
    @State private var items: [DeviceSend.QueueItem] = []
    @State private var thumb: Data?
    @State private var label = "Looking for the reader"
    @State private var about = ""
    @State private var note = ""
    @State private var picking = false
    @State private var busy = false

    var body: some View {
        ScrollView {
            VStack(alignment: .leading, spacing: 16) {
                HStack(alignment: .firstTextBaseline) {
                    Text("Send")
                        .font(.system(size: 28, weight: .semibold))
                    Spacer()
                    Button("Find") { model.select(.find) }
                        .buttonStyle(.glass)
                }

                screen
                    .frame(maxWidth: 220)
                    .frame(maxWidth: .infinity)

                Text(label)
                    .font(.system(size: 17, weight: .semibold))
                    .frame(maxWidth: .infinity)
                Text(about)
                    .font(.system(size: 14))
                    .foregroundStyle(Color(white: 0.62))
                    .multilineTextAlignment(.center)
                    .frame(maxWidth: .infinity)

                HStack(spacing: 10) {
                    Button("Add files") { picking = true }
                        .buttonStyle(.glass)
                        .frame(maxWidth: .infinity)
                    Button(readyCount == 0 ? "Connect" : (readyCount == 1 ? "Send" : "Send \(readyCount)")) {
                        if readyCount == 0 { refresh(force: true) } else { sendReady() }
                    }
                    .buttonStyle(.glassProminent)
                    .frame(maxWidth: .infinity)
                    .disabled(busy)
                }

                if items.isEmpty {
                    Text("Books, pictures, comics and fonts added here are made to fit \(model.readerName) first.")
                        .font(.system(size: 14))
                        .foregroundStyle(Color(white: 0.62))
                } else {
                    ForEach(items) { item in
                        HStack(spacing: 12) {
                            look(item.look)
                            VStack(alignment: .leading, spacing: 3) {
                                Text(item.title).font(.system(size: 16, weight: .semibold))
                                Text(line(item))
                                    .font(.system(size: 13))
                                    .foregroundStyle(Color(white: 0.62))
                            }
                            Spacer()
                            if !["queued", "sending", "checking"].contains(item.state) {
                                Button("Remove") { drop(item.id) }
                                    .font(.system(size: 13, weight: .semibold))
                            }
                        }
                        .padding(12)
                        .glassEffect(.regular, in: .rect(cornerRadius: 16))
                    }
                }

                if !note.isEmpty {
                    Text(note)
                        .font(.system(size: 13))
                        .foregroundStyle(Color(white: 0.62))
                }
            }
            .padding(.horizontal, 20)
            .padding(.top, 18)
            .padding(.bottom, 120)
        }
        .background(Color.black.ignoresSafeArea())
        .foregroundStyle(.white)
        .fileImporter(isPresented: $picking, allowedContentTypes: [.item], allowsMultipleSelection: true) { result in
            guard case .success(let urls) = result else { return }
            add(urls)
        }
        .onAppear { refresh(force: true) }
        .onChange(of: model.readerName) { _, _ in refresh(force: true) }
        .onChange(of: model.reloadToken) { _, _ in refresh(force: true) }
        .task {
            while !Task.isCancelled {
                try? await Task.sleep(nanoseconds: 60_000_000_000)
                if model.tab == .send { refresh(force: false) }
            }
        }
    }

    private var readyCount: Int { items.filter { $0.state == "ready" }.count }

    @ViewBuilder
    private var screen: some View {
        ZStack {
            RoundedRectangle(cornerRadius: 18).fill(Color(white: 0.12))
            if let thumb, let shown = platformImage(thumb) {
                shown
                    .resizable()
                    .scaledToFit()
                    .clipShape(RoundedRectangle(cornerRadius: 12))
                    .padding(10)
            } else {
                Text("No screen yet")
                    .foregroundStyle(Color(white: 0.6))
            }
        }
        .aspectRatio(480 / 800, contentMode: .fit)
    }

    private func look(_ data: Data?) -> some View {
        Group {
            if let data, let shown = platformImage(data) {
                shown.resizable().scaledToFill()
            } else {
                Color(white: 0.18)
            }
        }
        .frame(width: 42, height: 64)
        .clipShape(RoundedRectangle(cornerRadius: 6))
    }

    private func line(_ item: DeviceSend.QueueItem) -> String {
        if !item.why.isEmpty { return item.why }
        if !item.note.isEmpty { return item.note }
        switch item.state {
        case "ready": return "Ready to send"
        case "queued": return "Waiting"
        case "sending": return "Sending"
        case "sent": return "On \(model.readerName)"
        default: return item.state
        }
    }

    private func refresh(force: Bool) {
        busy = true
        DispatchQueue.global().async {
            let status = model.deviceSend.readerStatus()
            let thumb = model.deviceSend.thumbnail()
            let queue = model.deviceSend.queue()
            DispatchQueue.main.async {
                items = queue
                self.thumb = thumb.png
                let name = status["name"] as? String ?? model.readerName
                if status["there"] as? Bool == true {
                    let battery = status["battery"] as? Int
                    let asleep = status["asleep"] as? Bool == true
                    label = name
                    about = battery.map { "Battery \($0)%. \(asleep ? "Asleep, and listening." : "Awake, on your Wi-Fi.")" } ?? (asleep ? "Asleep, and listening." : "Awake, on your Wi-Fi.")
                    model.noteReaderSeen(source: "Reachable over Wi-Fi")
                } else {
                    label = "\(name) is resting"
                    about = (status["why"] as? String) ?? "Connect looks for it on this Wi-Fi."
                }
                if force { note = "" }
                busy = false
            }
        }
    }

    private func add(_ urls: [URL]) {
        busy = true
        DispatchQueue.global().async {
            var problem = ""
            for url in urls {
                let access = url.startAccessingSecurityScopedResource()
                defer { if access { url.stopAccessingSecurityScopedResource() } }
                do {
                    let data = try Data(contentsOf: url)
                    try model.deviceSend.addFile(name: url.lastPathComponent, data: data)
                } catch {
                    problem = error.localizedDescription
                }
            }
            let queue = model.deviceSend.queue()
            DispatchQueue.main.async {
                items = queue
                note = problem
                busy = false
            }
        }
    }

    private func sendReady() {
        model.deviceSend.sendReady()
        items = model.deviceSend.queue()
        note = "Sending to \(model.readerName)."
    }

    private func drop(_ id: String) {
        model.deviceSend.dropItem(id)
        items = model.deviceSend.queue()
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
