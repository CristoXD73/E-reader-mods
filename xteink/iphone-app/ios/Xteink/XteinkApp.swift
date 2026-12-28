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
                #if os(macOS)
                .frame(minWidth: 820, minHeight: 700)
                #endif
        }
    }
}
