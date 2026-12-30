import SwiftUI
import CoreText
#if canImport(UIKit)
import UIKit
#elseif canImport(AppKit)
import AppKit
#endif

/// The app's look: near-black, bone and Jost.
enum Look {
    static let ink = Color(red: 0.098, green: 0.098, blue: 0.094)
    static let raised = Color(red: 0.153, green: 0.153, blue: 0.145)
    static let bone = Color(red: 0.914, green: 0.894, blue: 0.855)
    static let quiet = bone.opacity(0.6)
    static let marigold = Color(red: 0.949, green: 0.706, blue: 0.255)
    static let sky = Color(red: 0.459, green: 0.718, blue: 0.898)
    static let coral = Color(red: 0.965, green: 0.482, blue: 0.424)
    static let leaf = Color(red: 0.584, green: 0.780, blue: 0.467)
    static let iris = Color(red: 0.718, green: 0.620, blue: 0.937)

    private static let registered: Void = {
        let url = Bundle.main.resourceURL?.appendingPathComponent("Web/send/Jost.ttf")
        if let url { CTFontManagerRegisterFontsForURL(url as CFURL, .process, nil) }
    }()

    static func font(_ size: CGFloat, _ weight: Font.Weight = .regular) -> Font {
        _ = registered
        return Font.custom("Jost", size: size).weight(weight)
    }
}

struct ControlView: View {
    @EnvironmentObject var model: AppModel
    @ObservedObject private var reader = ReaderWatch.shared
    @State private var showLight = false
    @State private var touch: CGPoint?

    private var awake: Bool { reader.phase == .awake }

    var body: some View {
        GeometryReader { geo in
            VStack(spacing: 0) {
                device(top: geo.safeAreaInsets.top, width: geo.size.width)
                Spacer(minLength: 14)
                controls
                    .frame(height: 54)
                    .padding(.horizontal, 14)
                Spacer(minLength: 14)
            }
            .padding(.bottom, 62)
            .ignoresSafeArea(edges: .top)
        }
        .background(Look.ink.ignoresSafeArea())
        .foregroundStyle(Look.bone)
        #if os(iOS)
        .statusBarHidden()
        #endif
        .onChange(of: reader.phase) { _, phase in if phase != .awake { showLight = false } }
    }

    // MARK: The reader

    /// The reader's screen is the top of the phone. Its own clock and battery, 20 of its 800 rows down, stand level with
    /// the camera, one on each side.
    private func device(top: CGFloat, width: CGFloat) -> some View {
        let lift = max(0, top / 2 + 1 - width * 20 / 480)
        return VStack(spacing: 0) {
            Rectangle().fill(Color(white: reader.picture == nil ? 0 : reader.shade)).opacity(awake ? 1 : 0.38)
                .background(Look.bone.opacity(0.08))
                .frame(height: lift)
            screen.aspectRatio(480.0 / 800.0, contentMode: .fit)
        }
        .frame(maxWidth: .infinity)
        .clipShape(UnevenRoundedRectangle(bottomLeadingRadius: 22, bottomTrailingRadius: 22))
    }

    private var screen: some View {
        GeometryReader { geo in
            ZStack {
                Rectangle().fill(Look.bone.opacity(0.08))
                if let data = reader.picture, let shown = Self.image(data) {
                    shown.resizable().interpolation(.high)
                        .opacity(awake ? 1 : 0.38)
                }
                if let touch {
                    Circle().fill(.black.opacity(0.22)).frame(width: 44, height: 44).position(touch)
                        .transition(.opacity)
                }
                if !awake { rest }
            }
            .contentShape(Rectangle())
            .gesture(DragGesture(minimumDistance: 0).onEnded { ended($0, in: geo.size) })
        }
        .accessibilityElement(children: .combine)
        .accessibilityLabel(awake ? "Reader screen" : "\(reader.title). Tap to wake")
        .accessibilityAddTraits(.isButton)
    }

    private var rest: some View {
        VStack(spacing: 10) {
            if reader.phase == .waking || reader.phase == .looking {
                ProgressView().tint(Look.bone)
            } else {
                Image(systemName: reader.phase == .unpaired ? "key" : "moon.zzz").font(.system(size: 26, weight: .light))
            }
            Text(restTitle).font(Look.font(20, .medium))
            if let battery = reader.battery, reader.hint.isEmpty { Text("Battery \(battery)%").font(Look.font(15)).foregroundStyle(Look.quiet) }
            if !reader.hint.isEmpty {
                Text(reader.hint).font(Look.font(15)).foregroundStyle(Look.bone.opacity(0.8))
            }
        }
        .multilineTextAlignment(.center)
        .padding(20)
        .background(Look.ink.opacity(0.82), in: RoundedRectangle(cornerRadius: 20))
        .padding(24)
    }

    private var restTitle: String {
        switch reader.phase {
        case .unpaired: return "Pair it under Xteink"
        case .looking: return "Looking for it"
        case .waking: return "Waking up"
        case .missing: return "Not on this Wi-Fi yet"
        default: return reader.hint.isEmpty ? "Asleep" : "Still asleep"
        }
    }

    private func ended(_ value: DragGesture.Value, in size: CGSize) {
        guard awake else {
            if reader.phase == .unpaired { model.show(.link) } else { reader.wake() }
            return
        }
        func part(_ v: CGFloat, _ of: CGFloat) -> Double { Double(min(max(v / max(of, 1), 0), 1)) }
        let a = value.startLocation, b = value.location
        if hypot(b.x - a.x, b.y - a.y) > 28 {
            reader.act(.swipe(x: part(a.x, size.width), y: part(a.y, size.height), x2: part(b.x, size.width), y2: part(b.y, size.height)))
        } else {
            reader.act(.tap(x: part(b.x, size.width), y: part(b.y, size.height), hold: false))
        }
        tick()
        touch = b
        withAnimation(.easeOut(duration: 0.35)) { touch = nil }
    }

    // MARK: Buttons

    @ViewBuilder
    private var controls: some View {
        if showLight {
            HStack(spacing: 12) {
                Image(systemName: "sun.min").foregroundStyle(Look.quiet)
                Slider(value: Binding(get: { reader.light }, set: { new in
                    guard new != reader.light else { return }
                    reader.light = new
                    reader.setLight(Int(new))
                }), in: 0...100, step: 1)
                    .tint(Look.leaf)
                    .accessibilityLabel("Light")
                key("xmark", "Close light") { showLight = false }.frame(width: 54)
            }
            .padding(.leading, 6)
        } else if awake {
            HStack(spacing: 8) {
                key("chevron.left", "Previous page", outer: .leading) { reader.act(.key("prev")) }
                key("arrow.uturn.backward", "Back") { reader.act(.key("back")) }.frame(width: 52)
                key("house", "Home") { reader.act(.home) }.frame(width: 52)
                key("sun.max", "Light") { reader.readLight(); showLight = true }.frame(width: 52)
                key("moon", "Sleep") { reader.act(.sleep) }.frame(width: 52)
                key("chevron.right", "Next page", outer: .trailing) { reader.act(.key("next")) }
            }
        } else {
            Button { tick(); reader.phase == .unpaired ? model.show(.link) : reader.wake() } label: {
                Text(reader.phase == .unpaired ? "Pair my reader" : reader.phase == .waking ? "Calling it" : "Wake it up").font(Look.font(18, .medium))
            }
            .buttonStyle(KeyStyle(shape: .init(cornerRadius: 27), resting: Look.leaf, words: Look.ink))
            .disabled(reader.phase == .waking || reader.phase == .looking)
            .opacity(reader.phase == .waking || reader.phase == .looking ? 0.5 : 1)
        }
    }

    /// The page keys are the wide ones, rounded on the outside like the ends of one bar.
    private func key(_ icon: String, _ name: String, outer: HorizontalEdge? = nil, action: @escaping () -> Void) -> some View {
        let left: CGFloat = outer == .leading ? 27 : 17, right: CGFloat = outer == .trailing ? 27 : 17
        return Button { tick(); action() } label: { Image(systemName: icon).font(.system(size: 20, weight: .regular)) }
            .buttonStyle(KeyStyle(shape: .init(topLeadingRadius: left, bottomLeadingRadius: left, bottomTrailingRadius: right, topTrailingRadius: right)))
            .accessibilityLabel(name)
    }

    private func tick() {
        #if canImport(UIKit)
        UIImpactFeedbackGenerator(style: .light).impactOccurred()
        #endif
    }

    static func image(_ data: Data) -> Image? {
        #if canImport(UIKit)
        return UIImage(data: data).map { Image(uiImage: $0) }
        #else
        return NSImage(data: data).map { Image(nsImage: $0) }
        #endif
    }
}

/// A key that sinks in and lights up under the finger, and springs back.
struct KeyStyle: ButtonStyle {
    var shape: UnevenRoundedRectangle
    var resting = Look.raised
    var words = Look.bone
    var lit = Look.leaf

    func makeBody(configuration: Configuration) -> some View {
        let down = configuration.isPressed
        return configuration.label
            .foregroundStyle(down ? Look.ink : words)
            .frame(maxWidth: .infinity, maxHeight: .infinity)
            .background(down ? lit : resting, in: shape)
            .overlay(shape.strokeBorder(Look.bone.opacity(down ? 0 : 0.14)))
            .contentShape(shape)
            .scaleEffect(down ? 0.9 : 1)
            .animation(down ? .easeOut(duration: 0.06) : .spring(response: 0.34, dampingFraction: 0.5), value: down)
    }
}

extension UnevenRoundedRectangle {
    init(cornerRadius r: CGFloat) { self.init(topLeadingRadius: r, bottomLeadingRadius: r, bottomTrailingRadius: r, topTrailingRadius: r) }
}
