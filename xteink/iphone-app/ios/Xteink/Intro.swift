#if os(iOS)
import AVFoundation
import SwiftUI

/// The first time the app is opened: a short film, and then a tour in which everything can be touched.
/// The film's red dot goes with you: it opens the tour, shows what to touch and marks the page.
struct IntroView: View {
    var done: (_ pair: Bool) -> Void

    @Environment(\.accessibilityReduceMotion) private var still
    @Environment(\.scenePhase) private var phase
    @State private var film: AVPlayer?
    @State private var touring = false
    @State private var open = false
    @State private var canSkip = false

    var body: some View {
        GeometryReader { geo in
            let insets = geo.safeAreaInsets
            let size = CGSize(width: geo.size.width + insets.leading + insets.trailing, height: geo.size.height + insets.top + insets.bottom)
            ZStack(alignment: .topLeading) {
                Look.ink
                if let film { FilmPane(player: film).accessibilityLabel("A short film about reading in peace") }
                if touring {
                    TourView(size: size, insets: insets, done: done)
                        .mask { Circle().frame(width: open ? size.height * 2.6 : 8, height: open ? size.height * 2.6 : 8).position(dot(size)) }
                }
                if canSkip && !touring {
                    Button { begin() } label: {
                        Text("Skip").font(Look.font(16, .medium)).padding(.horizontal, 18).frame(minHeight: 44)
                            .foregroundStyle(Look.bone).background(Look.ink.opacity(0.72), in: Capsule()).contentShape(Capsule())
                    }
                    .buttonStyle(.plain)
                    .position(x: size.width - 56, y: insets.top + 26)
                    .transition(.opacity)
                }
            }
            .frame(width: size.width, height: size.height)
            .clipped()
            .offset(x: -insets.leading, y: -insets.top)
        }
        .dynamicTypeSize(...DynamicTypeSize.xLarge)
        .statusBarHidden()
        .onAppear(perform: start)
        .onReceive(NotificationCenter.default.publisher(for: .AVPlayerItemDidPlayToEndTime)) { note in
            if let film, note.object as? AVPlayerItem === film.currentItem { begin() }
        }
        .onChange(of: phase) { _, now in if now == .active, !touring { film?.play() } }
    }

    /// Where the red dot of the i lies when the film ends. The film is 1080 x 2340 and fills the screen.
    private func dot(_ size: CGSize) -> CGPoint {
        let scale = max(size.width / 1080, size.height / 2340)
        return CGPoint(x: size.width / 2 + 28 * scale, y: size.height / 2 + 499 * scale)
    }

    private func start() {
        guard film == nil, !touring else { return }
        var straight = still
        #if DEBUG
        if UserDefaults.standard.object(forKey: "tour") != nil { straight = true }
        #endif
        guard !straight, let url = Bundle.main.resourceURL?.appendingPathComponent("Web/intro.mp4"), FileManager.default.fileExists(atPath: url.path) else { return begin() }
        // Quiet when the phone is on silent, and music that is already playing goes on.
        try? AVAudioSession.sharedInstance().setCategory(.ambient)
        let player = AVPlayer(url: url)
        player.play()
        film = player
        Task {
            try? await Task.sleep(for: .seconds(1.5))
            withAnimation { canSkip = true }
        }
    }

    private func begin() {
        guard !touring else { return }
        touring = true
        withAnimation(still ? .easeInOut(duration: 0.3) : .easeIn(duration: 0.75)) { open = true }
        Task {
            try? await Task.sleep(for: .seconds(0.9))
            film?.pause()
            film = nil
        }
    }
}

private struct FilmPane: UIViewRepresentable {
    let player: AVPlayer

    final class Pane: UIView {
        override class var layerClass: AnyClass { AVPlayerLayer.self }
    }

    func makeUIView(context: Context) -> Pane {
        let view = Pane()
        view.backgroundColor = UIColor(Look.ink)
        if let layer = view.layer as? AVPlayerLayer { layer.player = player; layer.videoGravity = .resizeAspectFill }
        return view
    }

    func updateUIView(_ view: Pane, context: Context) {}
}

// MARK: - The tour

private struct TourView: View {
    let size: CGSize
    let insets: EdgeInsets
    var done: (_ pair: Bool) -> Void

    @EnvironmentObject private var model: AppModel
    @Environment(\.accessibilityReduceMotion) private var still

    @State private var page = 0
    @State private var pull: CGFloat = 0
    @State private var flash = 0.0
    @State private var hits = 0

    @State private var landed = false
    @State private var cover = CGSize.zero
    @State private var sheet = CGSize.zero      // how much bigger the page was pulled
    @State private var sheetPull = CGSize.zero
    @State private var spin: CGFloat = 0        // in cards
    @State private var spinPull: CGFloat = 0
    @State private var split: CGFloat = 0.55
    @State private var leaf = 0
    @State private var leafPull: CGFloat = 0

    private static let red = Color(red: 0.91, green: 0.243, blue: 0.086)
    private static let paper = Color(white: 0.93)
    private static let last = 5
    private static let tints: [Color] = [Look.marigold, Look.sky, Look.coral, Look.leaf, Look.iris, Look.ink]
    private static let words: [(String, String)] = [
        ("Drop anything in", "Drag the book onto the reader. Word files, PDFs, web links and photos work too."),
        ("Pages that fit", "Pull the red dot. Every book is laid out again for the size it is read at."),
        ("Make your own pages", "Spin them. Quotes, lists, calendars and drawings, and a new sleep screen each morning."),
        ("Colour in, ink out", "Slide across the picture to see what the reader will show. Museums give theirs for free."),
        ("Turn pages from here", "Swipe the little phone. You can do everything on the reader without touching it."),
        ("Now yours", "Five places, five colours.")
    ]
    private static let cards: [Image] = ["quote", "word", "history", "trivia", "think", "joke"].compactMap { name in
        Bundle.main.resourceURL.flatMap { try? Data(contentsOf: $0.appendingPathComponent("Web/send/tiles/\(name).png")) }.flatMap(ControlView.image)
    }
    private static let leaves = [
        "Call me Ishmael. Some years ago, never mind how long precisely, having little or no money in my purse, and nothing particular to interest me on shore, I thought I would sail about a little and see the watery part of the world.",
        "It is a way I have of driving off the spleen and regulating the circulation. Whenever I find myself growing grim about the mouth; whenever it is a damp, drizzly November in my soul, I account it high time to get to sea as soon as I can.",
        "There is nothing surprising in this. If they but knew it, almost all men in their degree, some time or other, cherish very nearly the same feelings towards the ocean with me."
    ]

    // MARK: Measures

    private var stageHeight: CGFloat { max(260, size.height - insets.top - insets.bottom - 292) }
    /// Everything on the stage is measured in this, so it fits a small phone and a large one.
    private var unit: CGFloat { min(size.width, stageHeight / 1.12) }
    private var at: CGFloat { min(CGFloat(Self.last) + 0.12, max(-0.12, CGFloat(page) - pull / max(1, size.width))) }

    private func near(_ i: Int) -> Double { max(0, 1 - Double(abs(at - CGFloat(i))) * 1.7) }

    /// The value between two pages, following the finger.
    private func along(_ values: [CGFloat]) -> CGFloat {
        let p = min(CGFloat(Self.last), max(0, at)), i = min(Self.last - 1, Int(p))
        return values[i] + (values[i + 1] - values[i]) * (p - CGFloat(i))
    }

    private var ground: Color {
        let p = min(CGFloat(Self.last), max(0, at)), i = min(Self.last - 1, Int(p))
        return Self.tints[i].mix(with: Self.tints[i + 1], by: Double(p - CGFloat(i)))
    }

    /// Dark letters on the colours, light ones on the last page.
    private var letters: Color { Look.ink.mix(with: Look.bone, by: Double(min(1, max(0, (at - 4.35) * 3)))) }

    private var spring: Animation { still ? .easeInOut(duration: 0.25) : .spring(response: 0.5, dampingFraction: 0.78) }

    // MARK: Layout

    var body: some View {
        ZStack(alignment: .topLeading) {
            ground
            stage
                .frame(width: size.width, height: stageHeight)
                .position(x: size.width / 2, y: insets.top + 40 + stageHeight / 2)
                .accessibilityHidden(true)
            texts
                .frame(width: size.width, height: 142, alignment: .top)
                .position(x: size.width / 2, y: size.height - insets.bottom - 164)
            footer
                .padding(.horizontal, 24)
                .frame(width: size.width, height: 60)
                .position(x: size.width / 2, y: size.height - insets.bottom - 46)
            Button("Skip") { done(false) }
                .buttonStyle(.plain).font(Look.font(17, .medium)).foregroundStyle(letters)
                .frame(width: 64, height: 44).contentShape(Rectangle())
                .position(x: size.width - 48, y: insets.top + 24)
                .opacity(page == Self.last ? 0 : 1)
                .disabled(page == Self.last)
        }
        .frame(width: size.width, height: size.height)
        .contentShape(Rectangle())
        .gesture(paging)
        .sensoryFeedback(.selection, trigger: page)
        .sensoryFeedback(.impact, trigger: hits)
        .onAppear {
            #if DEBUG
            if UserDefaults.standard.object(forKey: "tour") != nil {
                page = min(Self.last, max(0, UserDefaults.standard.integer(forKey: "tour")))
                landed = page > 0
            }
            #endif
        }
    }

    private var paging: some Gesture {
        DragGesture(minimumDistance: 12)
            .onChanged { pull = $0.translation.width }
            .onEnded { drag in
                let far = drag.predictedEndTranslation.width, step = far < -size.width * 0.35 ? 1 : far > size.width * 0.35 ? -1 : 0
                go(page + step)
            }
    }

    private func go(_ to: Int) {
        withAnimation(spring) {
            page = min(Self.last, max(0, to))
            pull = 0
        }
    }

    /// The black blink an e-ink screen makes before it shows something new.
    private func ink(_ change: @escaping () -> Void) {
        hits += 1
        withAnimation(.linear(duration: 0.08)) { flash = 1 }
        Task {
            try? await Task.sleep(for: .seconds(0.14))
            change()
            withAnimation(.easeOut(duration: 0.28)) { flash = 0 }
        }
    }

    private var texts: some View {
        ZStack(alignment: .top) {
            ForEach(0...Self.last, id: \.self) { i in
                let said = i == 0 && landed ? ("That is all it takes", "It is cleaned up here, gets a good cover, and goes over by Wi-Fi.") : Self.words[i]
                VStack(spacing: 8) {
                    Text(said.0).font(Look.font(33)).lineLimit(1).minimumScaleFactor(0.7)
                    Text(said.1).font(Look.font(18)).lineSpacing(1).opacity(0.82).lineLimit(3).minimumScaleFactor(0.8)
                }
                .multilineTextAlignment(.center)
                .contentTransition(.opacity)
                .padding(.horizontal, 30)
                .foregroundStyle(letters)
                .offset(x: (CGFloat(i) - at) * size.width * 0.86)
                .opacity(near(i))
                .accessibilityHidden(i != page)
            }
        }
    }

    // MARK: Below

    private var footer: some View {
        ZStack {
            HStack {
                marks
                Spacer()
                Button { go(page + 1) } label: {
                    Text("Next").font(Look.font(18, .medium)).padding(.horizontal, 30).frame(height: 54)
                        .foregroundStyle(ground).background(Look.ink, in: Capsule()).contentShape(Capsule())
                }
                .buttonStyle(.plain)
            }
            .opacity(page == Self.last ? 0 : 1)
            .allowsHitTesting(page != Self.last)
            .accessibilityHidden(page == Self.last)

            HStack(spacing: 10) {
                if !ReaderHub.shared.paired { Pill("Pair my reader", tint: Look.marigold, wide: true) { done(true) } }
                Pill(ReaderHub.shared.paired ? "Start" : "Look around", tint: ReaderHub.shared.paired ? Look.marigold : nil, wide: true) { done(false) }
            }
            .opacity(page == Self.last ? 1 : 0)
            .offset(y: page == Self.last ? 0 : 40)
            .allowsHitTesting(page == Self.last)
            .accessibilityHidden(page != Self.last)
        }
    }

    /// The red dot stretches on its way from one page to the next.
    private var marks: some View {
        let gap: CGFloat = 19, p = min(CGFloat(Self.last), max(0, at)), between = abs(p - p.rounded())
        return ZStack(alignment: .leading) {
            ForEach(0...Self.last, id: \.self) { i in
                Circle().fill(Look.ink.opacity(0.28)).frame(width: 8, height: 8).offset(x: CGFloat(i) * gap + 3)
            }
            Capsule().fill(Look.ink).frame(width: 14 + between * 34, height: 14 - between * 7).offset(x: p * gap - between * 17)
        }
        .frame(width: gap * CGFloat(Self.last) + 14, height: 44, alignment: .leading)
        .accessibilityElement(children: .ignore)
        .accessibilityLabel("Page \(page + 1) of \(Self.last + 1)")
    }

    // MARK: The stage

    private var width: CGFloat { unit * along([0.52, 0.60, 0.40, 0.62, 0.50, 0.30]) }
    private var screen: CGSize { CGSize(width: width * 0.85, height: width * 0.85 * 5 / 3) }
    private var place: CGSize {
        CGSize(width: unit * along([0.17, 0, 0, 0, -0.16, 0]), height: unit * along([0.03, 0, -0.18, 0, -0.03, -0.35]))
    }

    private var stage: some View {
        ZStack {
            ForEach(Array(Self.cards.indices), id: \.self) { card($0) }
            reader
                .rotation3DEffect(.degrees(still ? 0 : Double(along([-16, 0, 0, 0, 18, 0]) - pull / 14)), axis: (x: 0.1, y: 1, z: 0), perspective: 0.5)
                .rotationEffect(.degrees(still ? 0 : Double(along([5, 0, -3, 0, -5, 0]))))
                .offset(place)
                .opacity(1 - near(1))
                .zIndex(0)
            if near(1) > 0 { paperSheet.zIndex(3) }
            if near(0) > 0 { bookCover.zIndex(4) }
            if near(4) > 0 { littlePhone.zIndex(4) }
            if near(5) > 0 { places.zIndex(4) }
        }
    }

    private var reader: some View {
        let bezel = width * 0.075, tall = screen.height + bezel + width * 0.19
        return ZStack(alignment: .top) {
            RoundedRectangle(cornerRadius: width * 0.02).fill(Color(white: 0.07)).frame(width: width + 5, height: tall * 0.2)
                .offset(y: tall * 0.34)
            RoundedRectangle(cornerRadius: width * 0.085, style: .continuous).fill(Color(white: 0.12)).frame(width: width, height: tall)
                .overlay { RoundedRectangle(cornerRadius: width * 0.085, style: .continuous).strokeBorder(Color(white: 0.28), lineWidth: 1) }
            shown.frame(width: screen.width, height: screen.height).clipped().offset(y: bezel)
            Circle().fill(Color(white: 0.2)).frame(width: width * 0.1, height: width * 0.1).offset(y: bezel + screen.height + width * 0.045)
        }
        .frame(width: width + 5, height: tall)
    }

    /// What is on the reader right now. Always black and white.
    private var shown: some View {
        ZStack {
            Self.paper
            Group {
                if landed { MobyCover() } else { Text("Xteink").font(Look.font(width * 0.13, .light)).foregroundStyle(Color(white: 0.55)) }
            }
            .grayscale(1).contrast(landed ? 1.25 : 1)
            .opacity(near(0))
            front.opacity(near(2))
            seascape.opacity(near(3))
            leafPage(0.066 * width).opacity(near(4))
            Text("Hello.").font(.system(size: width * 0.17, design: .serif)).foregroundStyle(Look.ink).opacity(near(5))
            Color.black.opacity(flash)
        }
    }

    private func leafPage(_ letter: CGFloat) -> some View {
        VStack(alignment: .leading, spacing: letter * 0.8) {
            Text(Self.leaves[leaf]).font(.system(size: letter, design: .serif)).lineSpacing(letter * 0.32)
            Spacer(minLength: 0)
            Text("\(leaf + 1)").font(.system(size: letter * 0.8, design: .serif)).frame(maxWidth: .infinity)
        }
        .padding(letter * 1.3)
        .foregroundStyle(Look.ink)
        .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .topLeading)
        .background(Self.paper)
    }

    /// The film's red dot. It shows what to touch.
    private var dot: some View {
        ZStack {
            Circle().fill(Self.red.opacity(0.28)).frame(width: 24, height: 24)
                .phaseAnimator([0, 1]) { ring, step in ring.scaleEffect(still ? 1.3 : 1 + step * 0.9).opacity(still ? 1 : 1 - step * 0.75) } animation: { _ in .easeInOut(duration: 0.9) }
            Circle().fill(Self.red).frame(width: 22, height: 22)
        }
        .frame(width: 60, height: 60)
        .contentShape(Circle())
    }

    // MARK: 1. Drop a book on the reader

    private var bookCover: some View {
        let wide = unit * 0.34, home = CGSize(width: -unit * 0.29, height: -unit * 0.12)
        let spot = landed ? place : CGSize(width: home.width + cover.width, height: home.height + cover.height)
        let close = min(1, max(0, (cover.width + unit * 0.05) / (unit * 0.4)))
        return MobyCover()
            .frame(width: wide, height: wide * 1.55)
            .clipShape(RoundedRectangle(cornerRadius: 4))
            .overlay(alignment: .bottomTrailing) { dot.offset(x: 22, y: 22) }
            .shadow(color: .black.opacity(0.28), radius: 14, y: 10)
            .scaleEffect(landed ? 1.15 : 1 + close * 0.12)
            .rotationEffect(.degrees(landed ? 5 : -9 + Double(close) * 12))
            .offset(spot)
            .offset(x: -at * size.width * 0.8)
            .opacity(landed ? 0 : near(0))
            .allowsHitTesting(!landed)
            .highPriorityGesture(DragGesture(minimumDistance: 2)
                .onChanged { cover = $0.translation }
                .onEnded { drag in
                    if drag.predictedEndTranslation.width > unit * 0.2 { land() } else { withAnimation(spring) { cover = .zero } }
                })
            .onTapGesture { land() }
    }

    private func land() {
        guard !landed else { return }
        ink { withAnimation(.spring(response: 0.35, dampingFraction: 0.8)) { landed = true } }
    }

    // MARK: 2. A page of any size

    private var paperSheet: some View {
        let n = CGFloat(near(1))
        let most = CGSize(width: min(size.width - 44, unit * 0.9), height: stageHeight * 0.95), least = CGSize(width: unit * 0.32, height: unit * 0.36)
        let w = min(most.width, max(least.width, unit * 0.56 + sheet.width + sheetPull.width)), h = min(most.height, max(least.height, unit * 0.82 + sheet.height + sheetPull.height))
        // On its way in and out the page is as large as the reader's screen.
        let now = CGSize(width: screen.width + (w - screen.width) * n, height: screen.height + (h - screen.height) * n)
        return VStack(alignment: .leading, spacing: 9) {
            Text("Loomings").font(.system(size: max(15, now.width * 0.1), weight: .semibold, design: .serif)).lineLimit(1).minimumScaleFactor(0.5)
            Seascape(colour: false).frame(height: max(26, now.width * 0.3)).clipped()
            Text(Self.leaves.joined(separator: " ")).font(.system(size: 13, design: .serif)).lineSpacing(3)
                .frame(minHeight: 0, maxHeight: .infinity, alignment: .topLeading).clipped()
        }
        .padding(min(18, now.width * 0.075))
        .foregroundStyle(Look.ink)
        .frame(width: now.width, height: now.height, alignment: .topLeading)
        .background(Self.paper)
        .clipShape(RoundedRectangle(cornerRadius: 6))
        .shadow(color: .black.opacity(0.22), radius: 18, y: 12)
        .overlay(alignment: .bottomTrailing) {
            dot.offset(x: 30, y: 30)
                .highPriorityGesture(DragGesture(minimumDistance: 0, coordinateSpace: .global)
                    // The page lies in the middle, so it grows on both sides.
                    .onChanged { sheetPull = CGSize(width: $0.translation.width * 2, height: $0.translation.height * 2) }
                    .onEnded { _ in
                        sheet = CGSize(width: w - unit * 0.56, height: h - unit * 0.82)
                        sheetPull = .zero
                        hits += 1
                    })
        }
        .opacity(Double(n))
    }

    // MARK: 3. Pages you make

    private var turned: CGFloat { spin + spinPull }
    private var frontCard: Int {
        let count = max(1, Self.cards.count), i = Int((-spin).rounded()) % count
        return i < 0 ? i + count : i
    }

    @ViewBuilder private var front: some View {
        if Self.cards.indices.contains(frontCard) { Self.cards[frontCard].resizable() }
    }

    /// The pages go around the reader. The one in front is on its screen.
    private func card(_ i: Int) -> some View {
        let angle = Double(CGFloat(i) + turned) * 2 * .pi / Double(max(1, Self.cards.count)), depth = cos(angle)
        let wide = unit * 0.25, n = near(2)
        return Self.cards[i].resizable()
            .frame(width: wide, height: wide * 5 / 3)
            .clipShape(RoundedRectangle(cornerRadius: 3))
            .overlay { Look.coral.opacity(max(0, 0.32 - depth * 0.4)).clipShape(RoundedRectangle(cornerRadius: 3)) }
            .shadow(color: .black.opacity(0.2), radius: 9, y: 6)
            .scaleEffect(0.86 + 0.24 * depth)
            .rotation3DEffect(.degrees(still ? 0 : sin(angle) * -32), axis: (x: 0, y: 1, z: 0), perspective: 0.5)
            .offset(x: sin(angle) * unit * 0.39 * n, y: unit * (0.15 + depth * 0.19) * n)
            .opacity(n)
            .zIndex(depth > 0 ? 1 + depth : depth - 1)
            .highPriorityGesture(DragGesture(minimumDistance: 4)
                .onChanged { spinPull = $0.translation.width / (unit * 0.36) }
                .onEnded { drag in
                    let flung = drag.predictedEndTranslation.width / (unit * 0.36), extra = min(1, max(-1, flung - spinPull))
                    settle(spin + (spinPull + extra).rounded())
                })
            .onTapGesture {
                let count = CGFloat(max(1, Self.cards.count))
                var way = (-(CGFloat(i) + spin)).truncatingRemainder(dividingBy: count)
                if way > count / 2 { way -= count } else if way < -count / 2 { way += count }
                settle(spin + way)
            }
    }

    private func settle(_ to: CGFloat) {
        let changes = to != spin
        // The dark blink hides the moment in which the screen changes.
        if changes { ink {} }
        withAnimation(spring) { spin = to; spinPull = 0 }
    }

    // MARK: 4. Colour and ink

    private var seascape: some View {
        ZStack(alignment: .leading) {
            Seascape(colour: false)
            Seascape(colour: true).mask(alignment: .leading) { Rectangle().frame(width: screen.width * split) }
            Rectangle().fill(Self.paper).frame(width: 3).offset(x: screen.width * split - 1.5)
            dot.offset(x: screen.width * split - 30, y: screen.height * 0.22)
        }
        .contentShape(Rectangle())
        .highPriorityGesture(DragGesture(minimumDistance: 0)
            .onChanged { drag in withAnimation(.interactiveSpring) { split = min(0.94, max(0.06, drag.location.x / max(1, screen.width))) } }
            .onEnded { _ in hits += 1 })
        .allowsHitTesting(page == 3)
    }

    // MARK: 5. Pages from the phone

    private var littlePhone: some View {
        let wide = unit * 0.27, n = CGFloat(near(4))
        return ZStack {
            RoundedRectangle(cornerRadius: wide * 0.17, style: .continuous).fill(Look.ink)
            leafPage(wide * 0.07)
                .offset(x: leafPull * 0.4)
                .clipShape(RoundedRectangle(cornerRadius: wide * 0.12, style: .continuous))
                .padding(wide * 0.05)
            dot.offset(x: min(wide * 0.3, max(-wide * 0.3, leafPull)), y: wide * 0.62)
        }
        .frame(width: wide, height: wide * 2.05)
        .contentShape(Rectangle())
        .shadow(color: .black.opacity(0.28), radius: 14, y: 10)
        .rotationEffect(.degrees(still ? 0 : 7 + Double(leafPull) / 12))
        .offset(x: unit * 0.31 + (1 - n) * unit * 0.5, y: unit * 0.24)
        .opacity(Double(n))
        .highPriorityGesture(DragGesture(minimumDistance: 4)
            .onChanged { leafPull = $0.translation.width }
            .onEnded { drag in
                let way = drag.translation.width
                withAnimation(spring) { leafPull = 0 }
                if abs(way) > 20 { turn(way < 0 ? 1 : -1) }
            })
        .onTapGesture { turn(1) }
    }

    private func turn(_ by: Int) {
        let count = Self.leaves.count
        ink { leaf = (leaf + by + count) % count }
    }

    // MARK: 6. The five places

    private var places: some View {
        let about = ["Books and photos in", "Books, art, manga, fonts", "Pages of your own", "Its screen, on your phone", "Reading, files, finding it"]
        return VStack(alignment: .leading, spacing: 9) {
            ForEach(Array(AppTab.allCases.enumerated()), id: \.offset) { i, tab in
                HStack(spacing: 14) {
                    Text(tab.title).font(Look.font(17, .medium)).foregroundStyle(Look.ink).frame(width: 92, height: 36).background(tab.tint, in: Capsule())
                    Text(about[i]).font(Look.font(17)).foregroundStyle(Look.bone)
                }
                .offset(x: (1 - CGFloat(near(5))) * CGFloat(i + 1) * 70)
            }
        }
        .fixedSize()
        .offset(y: unit * 0.25)
        .opacity(near(5))
        .allowsHitTesting(false)
    }
}

// MARK: - Drawn pictures

/// The cover of the book in the tour. In colour on the phone, grey on the reader.
private struct MobyCover: View {
    var body: some View {
        Canvas { ctx, size in
            let w = size.width, h = size.height
            ctx.fill(Path(CGRect(origin: .zero, size: size)), with: .color(Color(red: 0.07, green: 0.20, blue: 0.29)))
            ctx.fill(Path(ellipseIn: CGRect(x: w * 0.24, y: h * 0.34, width: w * 0.52, height: w * 0.52)), with: .color(Color(red: 0.96, green: 0.86, blue: 0.68)))
            // The tail
            var tail = Path()
            tail.move(to: CGPoint(x: w * 0.46, y: h * 0.84))
            tail.addQuadCurve(to: CGPoint(x: w * 0.12, y: h * 0.44), control: CGPoint(x: w * 0.46, y: h * 0.55))
            tail.addQuadCurve(to: CGPoint(x: w * 0.5, y: h * 0.52), control: CGPoint(x: w * 0.4, y: h * 0.42))
            tail.addQuadCurve(to: CGPoint(x: w * 0.88, y: h * 0.44), control: CGPoint(x: w * 0.6, y: h * 0.42))
            tail.addQuadCurve(to: CGPoint(x: w * 0.54, y: h * 0.84), control: CGPoint(x: w * 0.54, y: h * 0.55))
            tail.closeSubpath()
            ctx.fill(tail, with: .color(Color(red: 0.03, green: 0.09, blue: 0.13)))
            for i in 0..<4 {
                let y = h * (0.79 + Double(i) * 0.055)
                var wave = Path()
                wave.move(to: CGPoint(x: 0, y: y))
                for k in 0..<4 {
                    let from = w * Double(k) / 4
                    wave.addQuadCurve(to: CGPoint(x: from + w / 4, y: y), control: CGPoint(x: from + w / 8, y: y + (k % 2 == i % 2 ? -1 : 1) * h * 0.035))
                }
                wave.addLine(to: CGPoint(x: w, y: h)); wave.addLine(to: CGPoint(x: 0, y: h)); wave.closeSubpath()
                ctx.fill(wave, with: .color(Color(red: 0.12 + Double(i) * 0.05, green: 0.36 + Double(i) * 0.07, blue: 0.44 + Double(i) * 0.06)))
            }
            ctx.draw(Text("Moby-Dick").font(.system(size: w * 0.165, weight: .bold, design: .serif)).foregroundStyle(Look.bone), at: CGPoint(x: w / 2, y: h * 0.13))
            ctx.draw(Text("Herman Melville").font(.system(size: w * 0.08, design: .serif)).foregroundStyle(Look.bone), at: CGPoint(x: w / 2, y: h * 0.225))
        }
    }
}

/// The sea of the film: in colour, or in the four greys of the reader.
private struct Seascape: View {
    var colour: Bool

    var body: some View {
        Canvas { ctx, size in
            let w = size.width, h = size.height
            func paint(_ path: Path, _ red: Double, _ green: Double, _ blue: Double, _ grey: Double) {
                ctx.fill(path, with: .color(colour ? Color(red: red, green: green, blue: blue) : Color(white: grey)))
            }
            paint(Path(CGRect(origin: .zero, size: size)), 0.98, 0.76, 0.45, 0.93)
            paint(Path(CGRect(x: 0, y: h * 0.30, width: w, height: h * 0.30)), 0.95, 0.55, 0.38, 0.67)
            let sun = min(w, h) * 0.42
            paint(Path(ellipseIn: CGRect(x: w * 0.5 - sun / 2, y: h * 0.5 - sun / 2, width: sun, height: sun)), 0.91, 0.24, 0.09, 1)
            for i in 0..<5 {
                let y = h * (0.56 + Double(i) * 0.09)
                var wave = Path()
                wave.move(to: CGPoint(x: 0, y: y))
                for k in 0..<5 {
                    let from = w * Double(k) / 5
                    wave.addQuadCurve(to: CGPoint(x: from + w / 5, y: y), control: CGPoint(x: from + w / 10, y: y + (k % 2 == i % 2 ? -1 : 1) * h * 0.03))
                }
                wave.addLine(to: CGPoint(x: w, y: h)); wave.addLine(to: CGPoint(x: 0, y: h)); wave.closeSubpath()
                let shade = Double(i)
                paint(wave, 0.10 + shade * 0.02, 0.50 - shade * 0.08, 0.60 - shade * 0.07, [0.33, 0.67, 0.33, 0, 0.33][i])
            }
        }
    }
}
#endif
