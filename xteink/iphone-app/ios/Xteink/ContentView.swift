import SwiftUI

struct ContentView: View {
    @EnvironmentObject var model: AppModel
    @Environment(\.scenePhase) private var scenePhase
    @State private var sendNative = false

    var body: some View {
        ZStack(alignment: .bottom) {
            Look.ink.ignoresSafeArea()

            if model.tab != .find && model.tab != .control && model.tab != .link {
                sendPane
                    .opacity(model.tab == .send ? 1 : 0)
                    .allowsHitTesting(model.tab == .send)
                    .ignoresSafeArea(edges: sendNative ? [] : .all)
            }

            if model.tab == .control {
                ControlView()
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
        .onAppear {
            #if targetEnvironment(simulator)
            sendNative = true
            #endif
        }
    }

    @ViewBuilder
    private var sendPane: some View {
        if sendNative {
            NativeSendView()
        } else {
            WebPane(
                url: model.sendURL,
                reloadToken: model.reloadToken,
                page: model.sendPage,
                onFind: { model.select(.find) },
                onPage: { model.openSendPage($0) },
                onBlank: { sendNative = true }
            )
        }
    }

    /// The reader is only kept busy while its screen or place is shown.
    private var watching: Bool { scenePhase == .active && (model.tab == .control || model.tab == .find) }

    private var tabBar: some View {
        HStack(spacing: 4) {
            tabButton(.send, "Send")
            tabButton(.control, "Control")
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
