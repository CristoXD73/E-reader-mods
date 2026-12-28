import SwiftUI
import PhotosUI
import UniformTypeIdentifiers
#if canImport(UIKit)
import UIKit
#elseif canImport(AppKit)
import AppKit
#endif

/// Pick a book and it goes. It is made to fit first, and waits by itself when the reader sleeps.
struct NativeSendView: View {
    @EnvironmentObject var model: AppModel
    var onMore: () -> Void = {}
    @State private var items: [DeviceSend.QueueItem] = []
    @State private var picking = false
    @State private var photos: [PhotosPickerItem] = []

    private var waiting: Bool { items.contains { $0.state == "queued" } && !items.contains { $0.state == "sending" } }
    private var unpaired: Bool { !ReaderHub.shared.paired }

    var body: some View {
        GeometryReader { geo in page(top: max(geo.safeAreaInsets.top, 52)) }
            .ignoresSafeArea(edges: .top)
            .background(Look.ink.ignoresSafeArea())
            #if os(iOS)
            .statusBarHidden()
            #endif
    }

    /// The title sits beside the camera.
    private func page(top: CGFloat) -> some View {
        VStack(spacing: 0) {
            // iOS keeps touches beside the camera to itself, so only the title goes up there.
            Text("Send").font(Look.font(26, .light))
                .frame(maxWidth: .infinity, alignment: .leading)
                .padding(.leading, 26)
                .frame(height: top, alignment: .bottom)

            if items.isEmpty && model.adding == 0 { empty } else { list }

            VStack(spacing: 14) {
                if !model.addNote.isEmpty { hint(model.addNote).onTapGesture { model.addNote = "" } } else if unpaired { hint("Pair the reader under Link first.") } else if waiting { hint("Press the reader's power button to send now. Or leave this open and it goes when the reader next wakes.") }
                HStack(spacing: 10) {
                    Button { picking = true } label: { wide("Add books").foregroundStyle(Look.ink).background(Look.bone, in: Capsule()) }
                    PhotosPicker(selection: $photos, maxSelectionCount: 20, matching: .images) {
                        wide("Photos").foregroundStyle(Look.bone).background(Look.raised, in: Capsule())
                    }
                    .frame(width: 104)
                    Menu {
                        Button("Book store, comics and more", action: onMore)
                        if items.contains(where: { $0.state == "sent" }) { Button("Clear sent") { model.deviceSend.clearSent(); refresh() } }
                    } label: {
                        Image(systemName: "ellipsis").font(.system(size: 18, weight: .medium)).foregroundStyle(Look.bone)
                            .frame(width: 54, height: 54).background(Look.raised, in: Circle()).contentShape(Circle())
                    }
                    .accessibilityLabel("More")
                }
                .buttonStyle(.plain)
            }
            .padding(.horizontal, 16)
            .padding(.top, 12)
            .padding(.bottom, 74)
        }
        .foregroundStyle(Look.bone)
        .fileImporter(isPresented: $picking, allowedContentTypes: [.item], allowsMultipleSelection: true) { result in
            if case .success(let urls) = result { model.take(urls) }
        }
        .onChange(of: photos) { _, chosen in
            guard !chosen.isEmpty else { return }
            photos = []
            for (i, photo) in chosen.enumerated() {
                let end = photo.supportedContentTypes.first?.preferredFilenameExtension ?? "jpg"
                let name = "Photo \(Self.stamp.string(from: Date()))\(chosen.count > 1 ? " \(i + 1)" : "").\(end)"
                Task { if let data = try? await photo.loadTransferable(type: Data.self) { model.take(picture: data, name: name) } }
            }
        }
        .task {
            while !Task.isCancelled {
                refresh()
                let busy = model.adding > 0 || items.contains { ["queued", "sending"].contains($0.state) }
                try? await Task.sleep(for: .milliseconds(busy ? 250 : 900))
            }
        }
    }

    private static let stamp: DateFormatter = {
        let format = DateFormatter()
        format.dateFormat = "d MMM HH.mm.ss"
        return format
    }()

    private var empty: some View {
        VStack(spacing: 10) {
            Text("Any book, straight to \(model.readerName)").font(Look.font(24, .light))
            Text("EPUB, PDF, Word, Kindle, web pages and text are turned into a clean book first.")
                .font(Look.font(16)).foregroundStyle(Look.quiet)
        }
        .multilineTextAlignment(.center)
        .padding(.horizontal, 40)
        .frame(maxWidth: .infinity, maxHeight: .infinity)
    }

    private var list: some View {
        ScrollView {
            LazyVStack(spacing: 0) {
                if model.adding > 0 {
                    HStack(spacing: 16) {
                        RoundedRectangle(cornerRadius: 4).fill(Look.raised).frame(width: 60, height: 90).overlay { ProgressView().tint(Look.bone) }
                        Text(model.adding == 1 ? "Making it fit" : "Making \(model.adding) fit").font(Look.font(18))
                        Spacer()
                    }
                    .padding(.vertical, 12)
                }
                ForEach(items.reversed()) { item in
                    row(item)
                    Rectangle().fill(Look.bone.opacity(0.08)).frame(height: 1)
                }
            }
            .padding(.horizontal, 22)
            .padding(.top, 10)
        }
        .scrollIndicators(.hidden)
    }

    private func row(_ item: DeviceSend.QueueItem) -> some View {
        HStack(spacing: 16) {
            cover(item.look)
            VStack(alignment: .leading, spacing: 5) {
                Text(item.title).font(Look.font(19)).lineLimit(2)
                Text(line(item)).font(Look.font(15)).foregroundStyle(Look.quiet).lineLimit(3)
                if item.state == "sending" {
                    ProgressView(value: min(1, item.part)).tint(Look.bone).padding(.top, 4)
                }
            }
            Spacer(minLength: 0)
            if item.state == "ready" { quiet(item.why.isEmpty ? "Send" : "Try again") { model.deviceSend.sendItem(item.id); refresh() } }
            if item.state != "sending" {
                Button { model.deviceSend.dropItem(item.id); refresh() } label: {
                    Image(systemName: "xmark").font(.system(size: 13, weight: .medium)).foregroundStyle(Look.quiet)
                        .frame(width: 36, height: 44).contentShape(Rectangle())
                }
                .buttonStyle(.plain)
                .accessibilityLabel("Remove \(item.title) from this list")
            }
        }
        .padding(.vertical, 12)
    }

    private func line(_ item: DeviceSend.QueueItem) -> String {
        if !item.why.isEmpty { return item.why }
        switch item.state {
        case "queued": return "Waiting for the reader"
        case "sending": return "Sending \(Int(min(1, item.part) * 100))%"
        case "sent": return item.note.contains(". ") ? "On \(model.readerName). \(item.note.components(separatedBy: ". ").last ?? "")" : "On \(model.readerName)"
        case "kept": return "Saved on this phone"
        default: return item.note.isEmpty ? "Ready" : item.note
        }
    }

    private func refresh() {
        let queue = model.deviceSend.queue()
        if queue != items { items = queue }
    }

    private func cover(_ data: Data?) -> some View {
        Group {
            if let data, let image = ControlView.image(data) { image.resizable().scaledToFill() } else { Look.raised }
        }
        .frame(width: 60, height: 90)
        .clipShape(RoundedRectangle(cornerRadius: 4))
    }

    private func hint(_ text: String) -> some View {
        Text(text).font(Look.font(15)).foregroundStyle(Look.quiet).multilineTextAlignment(.center).padding(.horizontal, 10)
    }

    private func wide(_ text: String) -> some View {
        Text(text).font(Look.font(18, .medium)).frame(maxWidth: .infinity, minHeight: 54).contentShape(Capsule())
    }

    private func quiet(_ text: String, _ action: @escaping () -> Void) -> some View {
        Button(action: action) {
            Text(text).font(Look.font(16)).foregroundStyle(Look.bone.opacity(0.72)).padding(.horizontal, 8).frame(minHeight: 44).contentShape(Rectangle())
        }
        .buttonStyle(.plain)
    }
}
