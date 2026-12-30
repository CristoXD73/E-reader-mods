import SwiftUI

@main
struct XteinkApp: App {
    @StateObject private var model = AppModel.shared

    var body: some Scene {
        WindowGroup {
            ContentView()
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
