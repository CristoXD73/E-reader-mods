import SwiftUI

/// Pages for the reader's screen that you make yourself. Every tile shows the real page.
struct MakeView: View {
    struct Tool: Codable, Identifiable, Hashable { var id: String; var name: String; var group: String; var about: String; var daily: Bool }

    @EnvironmentObject var model: AppModel
    @State private var open: Tool?
    @State private var daily = Daily.shared.state

    private static let folder = Bundle.main.resourceURL?.appendingPathComponent("Web/send/tiles", isDirectory: true)
    private static let tools: [Tool] = {
        guard let url = folder?.appendingPathComponent("tools.json"), let raw = try? Data(contentsOf: url) else { return [] }
        return (try? JSONDecoder().decode([Tool].self, from: raw)) ?? []
    }()
    private static let groups: [(name: String, tint: Color)] = [("Every day", Look.marigold), ("Creation", Look.coral), ("Delight", Look.iris), ("Calendar", Look.sky), ("Reading & Habits", Look.leaf)]
    private static let pictures: [String: Image] = Dictionary(uniqueKeysWithValues: tools.compactMap { tool in
        folder.flatMap { try? Data(contentsOf: $0.appendingPathComponent(tool.id + ".png")) }.flatMap(ControlView.image).map { (tool.id, $0) }
    })

    var body: some View {
        ScrollView {
            LazyVStack(alignment: .leading, spacing: 14) {
                Text("Make").font(Look.font(30, .light)).padding(.top, 12)
                if let name = daily["name"], let id = daily["id"] {
                    Button { open = Self.tools.first { $0.id == id } } label: {
                        HStack(spacing: 12) {
                            Image(systemName: "sunrise").font(.system(size: 20))
                            VStack(alignment: .leading, spacing: 1) {
                                Text("Every morning: \(name)").font(Look.font(18, .medium))
                                Text("It goes to the reader when this app is opened, or by itself when iOS allows it.").font(Look.font(14)).opacity(0.75)
                            }
                            Spacer(minLength: 0)
                        }
                        .multilineTextAlignment(.leading)
                        .padding(16).foregroundStyle(Look.ink).background(Look.marigold, in: RoundedRectangle(cornerRadius: 18))
                    }
                    .buttonStyle(.plain)
                }
                ForEach(Self.groups, id: \.name) { group in
                    Text(group.name).font(Look.font(21, .medium)).foregroundStyle(group.tint).padding(.top, 14)
                    LazyVGrid(columns: Array(repeating: GridItem(.flexible(), spacing: 12, alignment: .top), count: 3), spacing: 18) {
                        ForEach(Self.tools.filter { $0.group == group.name }) { tool in
                            Button { open = tool } label: { tile(tool, group.tint) }.buttonStyle(.plain)
                        }
                    }
                }
            }
            .padding(.horizontal, 20).padding(.bottom, 100)
        }
        .scrollIndicators(.hidden)
        .foregroundStyle(Look.bone)
        #if os(iOS)
        .fullScreenCover(item: $open, onDismiss: { daily = Daily.shared.state }) { tool in screen(tool) }
        #else
        .sheet(item: $open, onDismiss: { daily = Daily.shared.state }) { tool in screen(tool).frame(width: 460, height: 780) }
        #endif
        .onAppear {
            #if DEBUG
            if let id = UserDefaults.standard.string(forKey: "tool") { open = Self.tools.first { $0.id == id } }
            #endif
        }
    }

    private func screen(_ tool: Tool) -> some View {
        ToolScreen(tool: tool, tint: Self.groups.first { $0.name == tool.group }?.tint ?? Look.coral).environmentObject(model)
    }

    private func tile(_ tool: Tool, _ tint: Color) -> some View {
        VStack(alignment: .leading, spacing: 8) {
            Group {
                if let picture = Self.pictures[tool.id] { picture.resizable().scaledToFit() } else { Look.bone.aspectRatio(3 / 5, contentMode: .fit) }
            }
            .clipShape(RoundedRectangle(cornerRadius: 3))
            .padding(.horizontal, 13).padding(.vertical, 12)
            .background(tint, in: RoundedRectangle(cornerRadius: 12))
            Text(tool.name).font(Look.font(15)).lineLimit(2).multilineTextAlignment(.leading)
        }
        .contentShape(Rectangle())
        .accessibilityElement(children: .ignore)
        .accessibilityLabel("\(tool.name). \(tool.about)")
        .accessibilityAddTraits(.isButton)
    }
}

private struct ToolScreen: View {
    @EnvironmentObject var model: AppModel
    @Environment(\.dismiss) private var dismiss
    var tool: MakeView.Tool
    var tint: Color

    var body: some View {
        VStack(spacing: 0) {
            HStack {
                Text(tool.name).font(Look.font(22)).lineLimit(1)
                Spacer()
                Button { dismiss() } label: { Text("Done").font(Look.font(18, .medium)).foregroundStyle(tint).frame(minWidth: 60, minHeight: 44, alignment: .trailing).contentShape(Rectangle()) }
                    .buttonStyle(.plain)
            }
            .padding(.horizontal, 20).padding(.vertical, 4)
            WebPane(url: model.page("make.html?tool=\(tool.id)&tint=\(hex)")) { message in
                if let text = message["share"] as? String, let data = Data(base64Encoded: text) { Share.show(data, name: FileFit.fileName(tool.name) + ".png") }
            }
            .ignoresSafeArea(edges: .bottom)
        }
        .foregroundStyle(Look.bone)
        .background(Look.ink.ignoresSafeArea())
    }

    /// The page paints its buttons in the same colour.
    private var hex: String {
        switch tint {
        case Look.marigold: return "f2b441"
        case Look.sky: return "75b7e5"
        case Look.leaf: return "95c777"
        case Look.iris: return "b79eef"
        default: return "f67b6c"
        }
    }
}
