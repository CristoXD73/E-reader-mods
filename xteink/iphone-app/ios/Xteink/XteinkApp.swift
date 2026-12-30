import SwiftUI

@main
struct XteinkApp: App {
    @StateObject private var model = AppModel.shared
    @AppStorage("introSeen") private var introSeen = false

    var body: some Scene {
        WindowGroup {
            ZStack {
                ContentView()
                #if os(iOS)
                if !introSeen {
                    IntroView { pair in
                        if pair { model.show(.link) }
                        withAnimation(.easeInOut(duration: 0.45)) { introSeen = true }
                    }
                    .transition(.opacity.combined(with: .scale(scale: 1.06)))
                    .zIndex(1)
                }
                #endif
            }
                .environmentObject(model)
                .preferredColorScheme(.dark)
                .onAppear { model.start() }
                .onOpenURL { model.take([$0]) }
                #if os(macOS)
                .frame(minWidth: 820, minHeight: 700)
                #endif
        }
        #if os(iOS)
        .backgroundTask(.appRefresh(Daily.task)) { await Daily.morning(AppModel.shared.deviceSend) }
        #endif
    }
}
