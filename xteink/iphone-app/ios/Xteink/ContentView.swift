import SwiftUI
#if canImport(UIKit)
import UIKit
#endif

struct ContentView: View {
    @EnvironmentObject var model: AppModel
    @Environment(\.scenePhase) private var scenePhase
    @State private var extras = false

    var body: some View {
        ZStack(alignment: .bottom) {
            Look.ink.ignoresSafeArea()

            if model.tab == .send {
                sendPane
                    .opacity(model.tab == .send ? 1 : 0)
                    .allowsHitTesting(model.tab == .send)
                    .ignoresSafeArea(edges: extras ? .bottom : [])
            }

            if model.tab == .control {
                ControlView()
            }

            if model.tab == .apps {
                AppsView()
            }

            if model.tab == .find {
                NativeFindView(find: model.deviceFind)
            }

            if model.tab == .link {
                SettingsView()
            }

            tabBar
        }
        .onChange(of: watching, initial: true) { _, on in
            on ? ReaderWatch.shared.begin() : ReaderWatch.shared.end()
        }
        .onChange(of: scenePhase, initial: true) { _, phase in
            if phase == .active { model.deviceSend.resume() }
            if phase == .background { finishSending() }
        }
        .onChange(of: model.adding) { _, count in if count > 0 { extras = false } }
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

    @ViewBuilder
    private var sendPane: some View {
        if !extras {
            NativeSendView { extras = true }
        } else {
            VStack(spacing: 0) {
                Button { extras = false } label: {
                    HStack(spacing: 8) {
                        Image(systemName: "chevron.left").font(.system(size: 15, weight: .medium))
                        Text("Send").font(Look.font(18))
                    }
                    .frame(minHeight: 44).padding(.horizontal, 18).contentShape(Rectangle())
                }
                .buttonStyle(.plain).foregroundStyle(Look.bone).accessibilityLabel("Back to Send")
                .frame(maxWidth: .infinity, alignment: .leading)
                WebPane(
                    url: model.sendURL,
                    reloadToken: model.reloadToken,
                    page: model.sendPage,
                    onFind: { model.select(.find) },
                    onPage: { model.openSendPage($0) }
                )
            }
            .background(Color.black.ignoresSafeArea())
        }
    }

    /// The reader is only kept busy while its screen or place is shown.
    private var watching: Bool { scenePhase == .active && (model.tab == .control || model.tab == .find) }

    private var tabBar: some View {
        HStack(spacing: 4) {
            tabButton(.send, "Send")
            tabButton(.control, "Control")
            tabButton(.apps, "Apps")
            tabButton(.find, "Find")
            tabButton(.link, "Link")
        }
        .padding(5)
        .background(Look.raised, in: Capsule())
        .overlay(Capsule().strokeBorder(Look.bone.opacity(0.12)))
        .padding(.horizontal, 16)
        .padding(.bottom, 6)
    }

    private func tabButton(_ tab: AppTab, _ title: String) -> some View {
        let on = model.tab == tab
        return Button { model.select(tab) } label: {
            Text(title)
                .font(Look.font(16, on ? .medium : .regular))
                .frame(maxWidth: .infinity, minHeight: 44)
                .foregroundStyle(on ? Look.ink : Look.bone.opacity(0.72))
                .background(on ? Look.bone : .clear, in: Capsule())
                .contentShape(Capsule())
        }
        .buttonStyle(.plain)
        .accessibilityAddTraits(on ? .isSelected : [])
    }
}
