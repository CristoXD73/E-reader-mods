import SwiftUI

/// Everything the reader can do, each with a clip: small apps that go over from here, and those it already has.
struct ReaderShow: Identifiable {
    var id: String
    var title: String
    var about: String
    /// To be sent. Nil: it is part of the reader's own software.
    var app: ReaderApp?
    /// What the reader is asked to open.
    var place = ""
    var tint: Color
    var frames: [Image]
    /// Seconds for one picture.
    var pace = 1.6

    static let all: [ReaderShow] = {
        func own(_ id: String, _ title: String, _ about: String, _ place: String, _ tint: Color, pace: Double = 1.6) -> ReaderShow {
            ReaderShow(id: id, title: title, about: about, place: place, tint: tint, frames: clip(id), pace: pace)
        }
        func small(_ id: String, _ tint: Color, pace: Double = 1.6) -> ReaderShow? {
            guard let app = ReaderApp.all.first(where: { $0.folder == id }) else { return nil }
            return ReaderShow(id: id, title: app.title, about: app.about, app: app, tint: tint, frames: clip(id), pace: pace)
        }
        let list: [ReaderShow?] = [
            own("wordle", "Wordle", "The same word the whole world gets, once a day.", "wordle", Look.marigold, pace: 1.2),
            small("twenty48", Look.coral, pace: 0.8),
            own("manga", "Manga", "Browse your websites, download chapters, read offline.", "manga", Look.sky),
            small("mines", Look.leaf, pace: 1),
            own("booksites", "Book sites", "Whole novels from the web, made into one book.", "apps", Look.iris),
            small("habits", Look.marigold),
            own("words", "My Words", "Hold a word in a book and it waits for you here.", "apps", Look.coral, pace: 2.4),
            small("calendar", Look.sky, pace: 1),
            own("findmy", "Find my", "Where your reader was last seen.", "findmy", Look.leaf, pace: 0.5),
            own("library", "Library", "Every book on the card, by date, title or author.", "library", Look.iris, pace: 2),
        ]
        return list.compactMap { $0 }.filter { !$0.frames.isEmpty }
    }()

    private static func clip(_ id: String) -> [Image] {
        guard let folder = Bundle.main.resourceURL?.appendingPathComponent("ReaderApps/clips", isDirectory: true) else { return [] }
        var found: [Image] = []
        while let data = try? Data(contentsOf: folder.appendingPathComponent("\(id)-\(found.count + 1).png")), let one = ControlView.image(data) { found.append(one) }
        return found
    }
}

/// One app fills the phone, the next is one swipe up.
struct AppReels: View {
    var toGrid: () -> Void

    @State private var at: String? = ReaderShow.all.first?.id
    @Environment(\.accessibilityReduceMotion) private var still
    private static let end = "end"

    /// Which one to photograph while the app is being built.
    private static var first: String? {
        #if DEBUG
        if let name = UserDefaults.standard.string(forKey: "reel") { return name }
        #endif
        return ReaderShow.all.first?.id
    }

    var body: some View {
        ScrollView(.vertical) {
            LazyVStack(spacing: 0) {
                ForEach(ReaderShow.all) { show in
                    Reel(show: show, playing: at == show.id, toGrid: toGrid)
                        .containerRelativeFrame([.horizontal, .vertical])
                        .id(show.id)
                }
                caughtUp
                    .containerRelativeFrame([.horizontal, .vertical])
                    .id(Self.end)
            }
            .scrollTargetLayout()
        }
        .scrollTargetBehavior(.paging)
        .scrollPosition(id: $at)
        .scrollIndicators(.hidden)
        .ignoresSafeArea()
        .background(Look.ink.ignoresSafeArea())
        .onAppear { if let first = Self.first, first != at { DispatchQueue.main.async { at = first } } }
        #if os(iOS)
        .sensoryFeedback(.selection, trigger: at)
        .statusBarHidden()
        #endif
    }

    private var caughtUp: some View {
        VStack(spacing: 0) {
            Spacer()
            HStack(spacing: -34) {
                ForEach(Array(ReaderShow.all.prefix(5).enumerated()), id: \.element.id) { n, show in
                    show.frames[show.frames.count - 1].resizable().scaledToFit()
                        .frame(width: 92)
                        .clipShape(RoundedRectangle(cornerRadius: 6))
                        .padding(5)
                        .background(show.tint, in: RoundedRectangle(cornerRadius: 11))
                        .rotationEffect(.degrees(at == Self.end ? Double(n - 2) * 9 : 0))
                        .offset(y: at == Self.end ? CGFloat(abs(n - 2) * abs(n - 2)) * 7 : 60)
                }
            }
            .animation(still ? nil : .spring(response: 0.6, dampingFraction: 0.65), value: at)
            .accessibilityHidden(true)
            Text("You're caught up!").font(Look.font(38, .medium)).padding(.top, 44)
            Text("Come back soon!").font(Look.font(22)).foregroundStyle(Look.quiet).padding(.top, 4)
            Spacer()
            VStack(spacing: 10) {
                Pill("Back to the top", tint: Look.marigold, wide: true) { withAnimation(.easeInOut(duration: 0.5)) { at = ReaderShow.all.first?.id } }
                Pill("Change to grid", wide: true, action: toGrid)
            }
            .padding(.horizontal, 28)
            .padding(.bottom, 126)
        }
        .foregroundStyle(Look.bone)
        .frame(maxWidth: .infinity, maxHeight: .infinity)
        .background(Look.ink)
    }
}

private struct Reel: View {
    var show: ReaderShow
    var playing: Bool
    var toGrid: () -> Void

    @EnvironmentObject private var model: AppModel
    @ObservedObject private var sender = AppSender.shared
    @Environment(\.accessibilityReduceMotion) private var still
    @State private var frame = 0
    @State private var paused = false
    /// The panel turns over for a moment before the next picture stands, like the real one.
    @State private var flash = false

    var body: some View {
        VStack(alignment: .leading, spacing: 0) {
            HStack(alignment: .bottom, spacing: 14) {
                device
                rail
            }
            .frame(maxHeight: .infinity, alignment: .bottom)
            Text(show.title).font(Look.font(32, .medium)).padding(.top, 20)
            Text(show.about).font(Look.font(17)).opacity(0.78).lineLimit(2, reservesSpace: true).padding(.top, 2)
        }
        .foregroundStyle(Look.ink)
        .padding(.horizontal, 20)
        .padding(.top, 128)
        .padding(.bottom, 112)
        .frame(maxWidth: .infinity, maxHeight: .infinity)
        .background(show.tint)
        .contentShape(Rectangle())
        .task(id: playing && !paused && !still ? frame : -1) {
            guard playing, !paused, !still, show.frames.count > 1 else { return }
            try? await Task.sleep(for: .seconds(frame == show.frames.count - 1 ? show.pace + 1.2 : show.pace))
            if !Task.isCancelled { turn(1) }
        }
        .onChange(of: playing) { _, on in if on { frame = 0; paused = false } }
    }

    private func turn(_ by: Int) {
        let count = show.frames.count
        frame = (frame + by + count) % count
        guard !still, show.pace > 0.6 else { return }
        flash = true
        DispatchQueue.main.asyncAfter(deadline: .now() + 0.07) { flash = false }
    }

    private var device: some View {
        GeometryReader { geo in
            let screenWidth = geo.size.width * 0.83
            ZStack {
                RoundedRectangle(cornerRadius: 20).fill(Look.ink).shadow(color: .black.opacity(0.25), radius: 18, y: 10)
                VStack(spacing: 0) {
                    ZStack {
                        Color.white
                        show.frames[min(frame, show.frames.count - 1)].resizable().interpolation(.high)
                        if flash { Color.black.opacity(0.85) }
                    }
                    .frame(width: screenWidth, height: screenWidth * 800 / 480)
                    .clipShape(RoundedRectangle(cornerRadius: 4))
                    Circle().fill(Look.raised).frame(width: geo.size.width * 0.1).padding(.top, geo.size.width * 0.045)
                }
                .padding(.top, geo.size.width * 0.03)
            }
        }
        .aspectRatio(69 / 111.4 * 0.97, contentMode: .fit)
        .overlay(alignment: .top) { bars.padding(.horizontal, 6).offset(y: -14) }
        // Only touches here, no dragging: a finger that moves always belongs to the swipe to the next app.
        .overlay {
            HStack(spacing: 0) {
                Color.clear.contentShape(Rectangle()).onTapGesture { turn(-1) }
                Color.clear.contentShape(Rectangle()).onTapGesture { paused.toggle() }
                Color.clear.contentShape(Rectangle()).onTapGesture { turn(1) }
            }
        }
        .overlay {
            if paused {
                Image(systemName: "play.fill").font(.system(size: 34)).foregroundStyle(Look.bone).frame(width: 78, height: 78)
                    .background(Look.ink.opacity(0.75), in: Circle()).allowsHitTesting(false)
            }
        }
        .accessibilityElement()
        .accessibilityLabel("\(show.title), picture \(frame + 1) of \(show.frames.count)")
        .accessibilityAdjustableAction { turn($0 == .increment ? 1 : -1) }
    }

    /// Which picture of the clip is up.
    private var bars: some View {
        HStack(spacing: 4) {
            ForEach(show.frames.indices, id: \.self) { n in
                Capsule().fill(Look.ink.opacity(n <= frame ? 0.9 : 0.22)).frame(height: 4)
            }
        }
        .accessibilityHidden(true)
    }

    private var rail: some View {
        VStack(spacing: 18) {
            Spacer(minLength: 0)
            action
            button("square.grid.2x2", "Grid", action: toGrid)
        }
        .frame(width: 58)
    }

    @ViewBuilder
    private var action: some View {
        if let app = show.app {
            switch sender.states[app.id] ?? .none {
            case .none: button("paperplane.fill", "Send", strong: true) { sender.send([app]) }
            case .waiting: busy("Calling", nil)
            case .sending(let part): busy("\(Int(part * 100))%", part)
            case .there: button("checkmark", "Sent", strong: true) {}
            case .failed(let why): button("arrow.clockwise", "Again", strong: true) { model.toast = why; sender.send([app]) }
            }
        } else {
            button("play.rectangle.fill", "Open", strong: true) {
                guard ReaderHub.shared.paired else { model.toast = "Pair the reader under Xteink first."; return }
                model.select(.control)
                ReaderWatch.shared.open(show.place)
            }
        }
    }

    private func busy(_ words: String, _ part: Double?) -> some View {
        VStack(spacing: 5) {
            Group { if let part { ProgressView(value: part).progressViewStyle(.circular) } else { ProgressView() } }
                .tint(Look.bone).frame(width: 56, height: 56).background(Look.ink, in: Circle())
            Text(words).font(Look.font(14, .medium)).lineLimit(1).fixedSize()
        }
    }

    private func button(_ icon: String, _ words: String, strong: Bool = false, action: @escaping () -> Void) -> some View {
        VStack(spacing: 5) {
            Button(action: action) { Image(systemName: icon).font(.system(size: 21, weight: .medium)) }
                .buttonStyle(KeyStyle(shape: .init(cornerRadius: 28), resting: strong ? Look.ink : Look.ink.opacity(0.14), words: strong ? show.tint : Look.ink, lit: Look.bone))
                .frame(width: 56, height: 56)
                .accessibilityLabel("\(words) \(show.title)")
            Text(words).font(Look.font(14, .medium)).accessibilityHidden(true)
        }
    }
}
