import SwiftUI

struct ContentView: View {
    @EnvironmentObject var model: AppModel
    @Namespace private var glassNS
    @State private var sendNative = false

    var body: some View {
        ZStack(alignment: .bottom) {
            Color.black.ignoresSafeArea()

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
                NativeFindView()
            }

            if model.tab == .link {
                SettingsView()
            }

            glassTabBar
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

    private var glassTabBar: some View {
        GlassEffectContainer(spacing: 18) {
            HStack(spacing: 6) {
                tabButton(.send, "Send", "square.and.arrow.up")
                tabButton(.control, "Control", "rectangle.and.hand.point.up.left")
                tabButton(.find, "Find", "location")
                tabButton(.link, "Link", "key")
            }
            .padding(6)
            .glassEffect(.regular.interactive(), in: .capsule)
        }
        .padding(.horizontal, 16)
        .padding(.bottom, 10)
    }

    private func tabButton(_ tab: AppTab, _ title: String, _ icon: String) -> some View {
        Button {
            model.select(tab)
        } label: {
            VStack(spacing: 3) {
                Image(systemName: icon)
                    .font(.system(size: 15, weight: .semibold))
                Text(title)
                    .font(.system(size: 10, weight: .semibold))
            }
            .frame(maxWidth: .infinity, minHeight: 46)
            .foregroundStyle(model.tab == tab ? Color.white : Color.white.opacity(0.72))
        }
        .buttonStyle(.plain)
        .glassEffect(model.tab == tab ? .regular.tint(.white.opacity(0.18)).interactive() : .clear.interactive(), in: .capsule)
        .glassEffectID(tab.rawValue, in: glassNS)
        .accessibilityLabel(title)
        .accessibilityAddTraits(model.tab == tab ? .isSelected : [])
    }
}
