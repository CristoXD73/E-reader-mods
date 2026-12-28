import SwiftUI
import UniformTypeIdentifiers

struct SettingsView: View {
    @EnvironmentObject var model: AppModel
    @State private var importing: String?
    @State private var pairing = false
    @State private var pairCode = ""
    @State private var pairNote = ""
    @State private var pairSession: X4Pair?

    var body: some View {
        ScrollView {
            VStack(alignment: .leading, spacing: 18) {
                Text("Link")
                    .font(.system(size: 28, weight: .semibold))
                Text("This app talks to \(model.readerName) itself, over Wi-Fi. Keys stay in the Keychain and are never built into the app.")
                    .foregroundStyle(Color(white: 0.62))
                    .font(.system(size: 15))

                field("Reader name", text: $model.readerName, prompt: "Xteink")
                Text("This name is used everywhere the reader is named, and it stays after the app is closed.")
                    .font(.system(size: 13))
                    .foregroundStyle(Color(white: 0.62))

                field("Reader address, if you know it", text: $model.readerHost, prompt: "192.168.0.19")
                Text("Leave this empty to try 192.168.0.19 and then each address on this Wi-Fi. A typed address is tried first.")
                    .font(.system(size: 13))
                    .foregroundStyle(Color(white: 0.62))

                pairBlock

                keyBlock("Reader link key", text: $model.linkKeyText, kind: "link", help: "Paste the 64-character link key, or import link.key.")
                keyBlock("Find My private key", text: $model.findPrivateText, kind: "findPrivate", help: "Import private.key. It stays on this device.")
                keyBlock("Find My public key", text: $model.findPublicText, kind: "findPublic", help: "Import public.key so the app can hear the reader nearby.")

                Button("Save") { model.saveSettings() }
                    .buttonStyle(.glassProminent)
                    .frame(maxWidth: .infinity)

                Text(model.status)
                    .font(.system(size: 14))
                    .foregroundStyle(Color(white: 0.72))
                    .padding(.top, 6)

                VStack(alignment: .leading, spacing: 8) {
                    Text("What this device can do")
                        .font(.system(size: 17, weight: .semibold))
                    Text("Send finds \(model.readerName) on this Wi-Fi and copies files over the reader's own link. Pictures are made to fit the screen here. The file and photo pickers are the system ones.")
                        .font(.system(size: 14))
                        .foregroundStyle(Color(white: 0.62))
                    Text(ReaderRadio.doorbellNote)
                        .font(.system(size: 14))
                        .foregroundStyle(Color(white: 0.62))
                    Text("Apple's Find My location history cannot be fetched on this iPhone or Mac. When the reader is reachable over Wi-Fi or heard over Bluetooth, the app records this device's own place as the last known location.")
                        .font(.system(size: 14))
                        .foregroundStyle(Color(white: 0.62))
                }
                .padding(16)
                .glassEffect(.regular, in: .rect(cornerRadius: 18))
            }
            .padding(.horizontal, 20)
            .padding(.top, 12)
            .padding(.bottom, 28)
        }
        .padding(.bottom, 108)
        .background(Color.black.ignoresSafeArea())
        .foregroundStyle(.white)
        .fileImporter(isPresented: Binding(get: { importing != nil }, set: { if !$0 { importing = nil } }), allowedContentTypes: [.data, .plainText, .item]) { result in
            guard let kind = importing, case .success(let url) = result else { return }
            let access = url.startAccessingSecurityScopedResource()
            defer { if access { url.stopAccessingSecurityScopedResource() } }
            if let data = try? Data(contentsOf: url) { model.importKey(kind: kind, data: data) }
            importing = nil
        }
    }

    private var pairBlock: some View {
        VStack(alignment: .leading, spacing: 8) {
            Text("Pair with the reader")
                .font(.system(size: 17, weight: .semibold))
            Text("On the reader open Settings, Connectivity, Pair iPhone. Then tap Pair iPhone here. Both screens show a number.")
                .font(.system(size: 13))
                .foregroundStyle(Color(white: 0.62))
            if !pairCode.isEmpty {
                Text(pairCode)
                    .font(.system(size: 40, weight: .semibold, design: .monospaced))
                    .frame(maxWidth: .infinity)
            }
            if !pairNote.isEmpty {
                Text(pairNote)
                    .font(.system(size: 14))
                    .foregroundStyle(Color(white: 0.72))
            }
            if pairing {
                Button("Cancel") { stopPairing() }
                    .buttonStyle(.glass)
            } else {
                Button("Pair iPhone") { startPairing() }
                    .buttonStyle(.glassProminent)
            }
        }
        .padding(16)
        .frame(maxWidth: .infinity, alignment: .leading)
        .glassEffect(.regular, in: .rect(cornerRadius: 18))
        .onDisappear { if pairing { stopPairing() } }
    }

    private func stopPairing() {
        pairSession?.cancel()
        pairSession = nil
        pairing = false
        pairCode = ""
        pairNote = "Pairing cancelled."
    }

    private func startPairing() {
        pairing = true
        pairCode = ""
        pairNote = "Looking for the reader…"
        let typed = model.readerHost.trimmingCharacters(in: .whitespacesAndNewlines)
        let host = typed.isEmpty ? X4Link.usualHost : typed
        let session = X4Pair()
        pairSession = session
        DispatchQueue.global(qos: .userInitiated).async {
            do {
                let offer = try session.start(host: host)
                DispatchQueue.main.async {
                    guard !session.isCancelled else { return }
                    pairCode = offer.code
                    pairNote = "Same number on the reader? Choose Allow there. If the reader gives you no way to press Allow, its software needs an update. Until then, use Import Reader link key below."
                }
                let key = try session.finish()
                DispatchQueue.main.async {
                    guard !session.isCancelled else { return }
                    model.readerHost = offer.host
                    model.linkKeyText = key
                    model.saveSettings()
                    pairNote = "Paired. The link key is saved in the Keychain."
                    pairCode = ""
                    pairing = false
                }
            } catch {
                DispatchQueue.main.async {
                    guard !session.isCancelled else { return }
                    pairNote = error.localizedDescription
                    pairCode = ""
                    pairing = false
                }
            }
        }
    }

    private func field(_ title: String, text: Binding<String>, prompt: String) -> some View {
        VStack(alignment: .leading, spacing: 6) {
            Text(title).font(.system(size: 13)).foregroundStyle(Color(white: 0.62))
            TextField(prompt, text: text)
                .textFieldStyle(.plain)
                #if os(iOS)
                .textInputAutocapitalization(.words)
                .keyboardType(title == "Reader address, if you know it" ? .URL : .default)
                #endif
                .autocorrectionDisabled()
                .padding(14)
                .glassEffect(.regular, in: .rect(cornerRadius: 16))
        }
    }

    private func keyBlock(_ title: String, text: Binding<String>, kind: String, help: String) -> some View {
        VStack(alignment: .leading, spacing: 6) {
            Text(title).font(.system(size: 13)).foregroundStyle(Color(white: 0.62))
            SecureField(help, text: text)
                .textFieldStyle(.plain)
                .padding(14)
                .glassEffect(.regular, in: .rect(cornerRadius: 16))
            Button("Import \(title)") { importing = kind }
                .buttonStyle(.glass)
        }
    }
}
