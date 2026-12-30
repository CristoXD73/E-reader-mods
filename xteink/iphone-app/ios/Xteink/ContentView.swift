import SwiftUI
#if canImport(UIKit)
import UIKit
#endif

extension AppTab {
    var title: String {
        switch self {
        case .send: return "Send"
        case .browse: return "Browse"
        case .make: return "Make"
        case .control: return "Control"
        case .me: return "Xteink"
        }
    }

    var tint: Color {
        switch self {
        case .send: return Look.marigold
        case .browse: return Look.sky
        case .make: return Look.coral
        case .control: return Look.leaf
        case .me: return Look.iris
        }
    }
}

struct ContentView: View {
    @EnvironmentObject var model: AppModel
    @Environment(\.scenePhase) private var scenePhase

    var body: some View {
        ZStack(alignment: .bottom) {
            Look.ink.ignoresSafeArea()

            switch model.tab {
            case .send: NativeSendView()
            case .browse: BrowseView()
            case .make: MakeView()
            case .control: ControlView()
            case .me: MeView()
            }

            VStack(spacing: 10) {
                if !model.toast.isEmpty {
                    Text(model.toast).font(Look.font(16, .medium)).multilineTextAlignment(.center)
                        .padding(.horizontal, 20).padding(.vertical, 12)
                        .foregroundStyle(Look.ink)
                        .background(Look.bone, in: RoundedRectangle(cornerRadius: 20))
                        .padding(.horizontal, 24)
                        .onTapGesture { model.toast = "" }
                        .transition(.opacity)
                }
                tabBar
            }
        }
        .animation(.easeOut(duration: 0.2), value: model.toast)
        .task(id: model.toast) {
            guard !model.toast.isEmpty else { return }
            try? await Task.sleep(for: .seconds(4))
            if !Task.isCancelled { model.toast = "" }
        }
        .onChange(of: watching, initial: true) { _, on in
            on ? ReaderWatch.shared.begin() : ReaderWatch.shared.end()
        }
        .onChange(of: scenePhase, initial: true) { _, phase in
            if phase == .active {
                Daily.shared.today(model.deviceSend)
                model.deviceSend.resume()
            }
            if phase == .background {
                finishSending()
                Daily.askForMorning()
            }
        }
    }

    /// Leaving the app does not cut off a book that is on its way.
    private func finishSending() {
        #if os(iOS)
        let send = model.deviceSend
        guard send.isMoving else { return send.pause() }
        var task = UIBackgroundTaskIdentifier.invalid
        let end = { DispatchQueue.main.async { if task != .invalid { UIApplication.shared.endBackgroundTask(task); task = .invalid } } }
        task = UIApplication.shared.beginBackgroundTask { end() }
        DispatchQueue.global().async {
            while send.isMoving { Thread.sleep(forTimeInterval: 0.5) }
            DispatchQueue.main.async { if UIApplication.shared.applicationState == .background { send.pause() } }
            end()
        }
        #endif
    }

    /// The reader is only kept busy while its screen or place is shown.
    private var watching: Bool { scenePhase == .active && (model.tab == .control || (model.tab == .me && model.page == .find)) }

    private var tabBar: some View {
        HStack(spacing: 2) {
            ForEach(AppTab.allCases, id: \.self) { tab in
                let on = model.tab == tab
                Button { model.select(tab) } label: {
                    Text(tab.title)
                        .font(Look.font(16, on ? .medium : .regular))
                        .lineLimit(1).minimumScaleFactor(0.8)
                        .frame(maxWidth: .infinity, minHeight: 44)
                        .foregroundStyle(on ? Look.ink : Look.bone.opacity(0.72))
                        .background(on ? tab.tint : .clear, in: Capsule())
                        .contentShape(Capsule())
                }
                .buttonStyle(.plain)
                .accessibilityAddTraits(on ? .isSelected : [])
            }
        }
        .padding(5)
        .background(Look.raised, in: Capsule())
        .overlay(Capsule().strokeBorder(Look.bone.opacity(0.12)))
        .padding(.horizontal, 14)
        .padding(.bottom, 6)
    }
}

// MARK: - Pieces that several screens use

struct Pill: View {
    var title: String
    var tint: Color?
    var wide = false
    var action: () -> Void

    init(_ title: String, tint: Color? = nil, wide: Bool = false, action: @escaping () -> Void) {
        self.title = title; self.tint = tint; self.wide = wide; self.action = action
    }

    var body: some View {
        Button(action: action) {
            Text(title).font(Look.font(wide ? 18 : 16, .medium)).lineLimit(1)
                .padding(.horizontal, 18)
                .frame(maxWidth: wide ? .infinity : nil, minHeight: wide ? 54 : 42)
                .foregroundStyle(tint == nil ? Look.bone : Look.ink)
                .background(tint ?? Look.raised, in: Capsule())
                .contentShape(Capsule())
        }
        .buttonStyle(.plain)
    }
}

/// A row of choices that scrolls sideways.
struct Chips: View {
    var names: [String]
    var chosen: String
    var tint: Color
    var pick: (String) -> Void

    var body: some View {
        ScrollView(.horizontal) {
            HStack(spacing: 8) {
                ForEach(names, id: \.self) { name in
                    Pill(name, tint: name == chosen ? tint : nil) { pick(name) }
                        .accessibilityAddTraits(name == chosen ? .isSelected : [])
                }
            }
            .padding(.horizontal, 20)
        }
        .scrollIndicators(.hidden)
    }
}

struct SearchField: View {
    var prompt: String
    @Binding var text: String
    var go: () -> Void

    var body: some View {
        HStack(spacing: 10) {
            Image(systemName: "magnifyingglass").foregroundStyle(Look.quiet)
            TextField(prompt, text: $text)
                .textFieldStyle(.plain).font(Look.font(18)).autocorrectionDisabled().submitLabel(.search).onSubmit(go)
            if !text.isEmpty {
                Button { text = "" } label: { Image(systemName: "xmark.circle.fill").foregroundStyle(Look.quiet).frame(width: 36, height: 44) }
                    .buttonStyle(.plain).accessibilityLabel("Clear")
            }
        }
        .padding(.leading, 16).padding(.trailing, 6)
        .frame(minHeight: 48)
        .background(Look.raised, in: RoundedRectangle(cornerRadius: 16))
    }
}

/// The system's own share sheet.
enum Share {
    static func show(_ url: URL) {
        #if os(iOS)
        let scene = UIApplication.shared.connectedScenes.compactMap { $0 as? UIWindowScene }.first { $0.activationState == .foregroundActive }
        guard var top = scene?.keyWindow?.rootViewController else { return }
        while let next = top.presentedViewController { top = next }
        let sheet = UIActivityViewController(activityItems: [url], applicationActivities: nil)
        sheet.popoverPresentationController?.sourceView = top.view
        top.present(sheet, animated: true)
        #else
        NSWorkspace.shared.activateFileViewerSelecting([url])
        #endif
    }

    static func show(_ data: Data, name: String) {
        let folder = FileManager.default.temporaryDirectory.appendingPathComponent("share", isDirectory: true)
        try? FileManager.default.removeItem(at: folder)
        try? FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
        let file = folder.appendingPathComponent(name)
        guard (try? data.write(to: file)) != nil else { return }
        show(file)
    }
}
