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
            VStack(spacing: 8) {
                device(top: geo.safeAreaInsets.top)
                Spacer(minLength: 0)
                controls
                    .frame(height: 48)
                    .padding(.horizontal, 14)
            }
            .padding(.bottom, 68)
            .ignoresSafeArea(edges: .top)
        }
        .background(Look.ink.ignoresSafeArea())
        .foregroundStyle(Look.bone)
        #if os(iOS)
        .statusBarHidden()
        #endif
        .onChange(of: reader.phase) { _, phase in if phase != .awake { showLight = false } }
    }

    /// On both sides of the camera, where the phone's own clock and battery would be.
    private var status: some View {
        HStack(spacing: 7) {
            Circle()
                .fill(awake ? Color(red: 0.55, green: 0.76, blue: 0.52) : Look.quiet.opacity(0.6))
                .frame(width: 6, height: 6)
            Text(reader.title)
            Spacer()
            if let battery = reader.battery { Text("\(battery)%").foregroundStyle(Look.quiet) }
        }
        .font(Look.font(16))
        .animation(.easeInOut(duration: 0.25), value: reader.phase)
        .accessibilityElement(children: .combine)
    }

    // MARK: The reader

    /// The reader's body runs to the very top of the phone. Its screen starts under the camera, so nothing on it is hidden.
    private func device(top: CGFloat) -> some View {
        VStack(spacing: 0) {
            status
                .padding(.horizontal, 36)
                .frame(height: max(top - 4, 34))
            screen
                .aspectRatio(480.0 / 800.0, contentMode: .fit)
                .clipShape(RoundedRectangle(cornerRadius: 8))
                .padding([.horizontal, .bottom], 6)
        }
        .frame(maxWidth: .infinity)
        .background(Look.raised, in: UnevenRoundedRectangle(bottomLeadingRadius: 14, bottomTrailingRadius: 14))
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
        default: return reader.hint.isEmpty ? "Tap to wake" : "It will wake soon"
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
                    .tint(Look.bone)
                    .accessibilityLabel("Light")
                key("xmark", "Close light") { showLight = false }.frame(width: 44)
            }
            .padding(.horizontal, 6)
        } else {
            HStack(spacing: 0) {
                key("chevron.left", "Previous page") { reader.act(.key("prev")) }
                key("arrow.uturn.backward", "Back") { reader.act(.key("back")) }
                key("house", "Home") { reader.act(.home) }
                key("sun.max", "Light") { reader.readLight(); showLight = true }
                key("moon", "Sleep") { reader.act(.sleep) }
                key("chevron.right", "Next page") { reader.act(.key("next")) }
            }
            .opacity(awake ? 1 : 0.25)
            .disabled(!awake)
        }
    }

    private func key(_ icon: String, _ name: String, action: @escaping () -> Void) -> some View {
        Button { tick(); action() } label: {
            Image(systemName: icon)
                .font(.system(size: 19, weight: .light))
                .frame(maxWidth: .infinity, minHeight: 48)
                .contentShape(Rectangle())
        }
        .buttonStyle(.plain)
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
