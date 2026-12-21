// PageBench: a window onto the virtual e-reader. Original device body, live screen, click to touch.
import AppKit

let screenW = 1072.0, screenH = 1448.0
let side = 92.0, top = 92.0, lip = 210.0, key = 16.0            // body around the screen, in device pixels
let bodyW = screenW + side * 2 + key, bodyH = screenH + top + lip
let runDir = "/tmp/kobosim-android-\(getuid())"
let tool = Bundle.main.bundleURL.deletingLastPathComponent().appendingPathComponent("bin/kobosim").path

/// Talks to the emulator over its control socket. Used from one queue only.
final class Link {
    private var fd: Int32 = -1
    private var buf = Data()
    func close() { if fd >= 0 { Darwin.close(fd) }; fd = -1; buf = Data() }
    private func open() -> Bool {
        if fd >= 0 { return true }
        let s = socket(AF_UNIX, SOCK_STREAM, 0); if s < 0 { return false }
        var one: Int32 = 1; setsockopt(s, SOL_SOCKET, SO_NOSIGPIPE, &one, 4)
        var tv = timeval(tv_sec: 4, tv_usec: 0); setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, socklen_t(MemoryLayout<timeval>.size))
        var a = sockaddr_un(); a.sun_family = sa_family_t(AF_UNIX)
        _ = withUnsafeMutablePointer(to: &a.sun_path) { p in (runDir + "/qmp2").withCString { strcpy(UnsafeMutableRawPointer(p).assumingMemoryBound(to: CChar.self), $0) } }
        let ok = withUnsafePointer(to: &a) { $0.withMemoryRebound(to: sockaddr.self, capacity: 1) { connect(s, $0, socklen_t(MemoryLayout<sockaddr_un>.size)) } }
        if ok != 0 { Darwin.close(s); return false }
        fd = s
        guard line() != nil, ask("qmp_capabilities") else { close(); return false }
        return true
    }
    private func line() -> Data? {
        while true {
            if let i = buf.firstIndex(of: 10) { let l = buf[buf.startIndex..<i]; buf = Data(buf[buf.index(after: i)...]); return Data(l) }
            var b = [UInt8](repeating: 0, count: 16384); let n = read(fd, &b, b.count)
            if n <= 0 { return nil }
            buf.append(contentsOf: b[0..<n])
        }
    }
    private func ask(_ name: String, _ args: [String: Any]? = nil) -> Bool {
        var o: [String: Any] = ["execute": name]; if let args { o["arguments"] = args }
        guard var d = try? JSONSerialization.data(withJSONObject: o) else { return false }
        d.append(10)
        if d.withUnsafeBytes({ write(fd, $0.baseAddress, d.count) }) != d.count { close(); return false }
        while let l = line() {
            guard let r = try? JSONSerialization.jsonObject(with: l) as? [String: Any] else { continue }
            if r["return"] != nil { return true }
            if r["error"] != nil { return false }
        }
        close(); return false
    }
    func run(_ name: String, _ args: [String: Any]? = nil) -> Bool { open() && ask(name, args) }
}

func touch(_ kind: String, _ p: CGPoint) -> [[String: Any]] {
    func e(_ t: String, _ axis: String, _ v: Int, _ id: Int = 1) -> [String: Any] {
        ["type": "mtt", "data": ["type": t, "slot": 0, "tracking-id": id, "axis": axis, "value": v] as [String: Any]]
    }
    if kind == "end" { return [e("end", "x", 0, -1)] }
    func s(_ v: Double, _ size: Double) -> Int { Int(max(0, min(size - 1, v)).rounded()) }
    // the touch panel sits sideways behind the screen and reports plain pixels
    let x = s(p.y, screenH), y = Int(screenW) - 1 - s(p.x, screenW)
    // Linux drops a coordinate equal to the last one, so a new touch first moves by one pixel
    let nudge = kind == "begin" ? [e("data", "x", x ^ 1), e("data", "y", y ^ 1)] : []
    return [e(kind, "x", 0)] + nudge + [e("data", "x", x), e("data", "y", y)]
}

/// The emulator writes plain PPM pictures: a short header, then RGB bytes.
func picture(_ d: Data) -> CGImage? {
    var i = 0, f: [Int] = []
    guard d.count > 15, d[0] == 80, d[1] == 54 else { return nil }
    i = 2
    while f.count < 3 {
        while i < d.count, d[i] <= 32 { i += 1 }
        var n = 0; while i < d.count, d[i] > 32 { guard d[i] >= 48, d[i] <= 57 else { return nil }; n = n * 10 + Int(d[i] - 48); i += 1 }
        f.append(n)
    }
    i += 1
    let w = f[0], h = f[1]
    guard w > 0, h > 0, d.count - i >= w * h * 3, let p = CGDataProvider(data: d.subdata(in: i..<(i + w * h * 3)) as CFData) else { return nil }
    return CGImage(width: w, height: h, bitsPerComponent: 8, bitsPerPixel: 24, bytesPerRow: w * 3, space: CGColorSpace(name: CGColorSpace.sRGB)!,
                   bitmapInfo: CGBitmapInfo(rawValue: 0), provider: p, decode: nil, shouldInterpolate: true, intent: .defaultIntent)
}

final class DeviceView: NSView {
    let link = Link(), queue = DispatchQueue(label: "device"), jobs = DispatchQueue(label: "jobs")
    var image: CGImage?, last = Data(), note = "Off. Press the copper key to start.", busy = false, live = false
    var timer: Timer?, keyDown_ = false
    override var isFlipped: Bool { true }
    override var acceptsFirstResponder: Bool { true }
    override func acceptsFirstMouse(for event: NSEvent?) -> Bool { true }
    var k: Double { min(bounds.width / bodyW, bounds.height / bodyH) }
    var origin: CGPoint { CGPoint(x: (bounds.width - bodyW * k) / 2, y: (bounds.height - bodyH * k) / 2) }
    func device(_ e: NSEvent) -> CGPoint { let p = convert(e.locationInWindow, from: nil); return CGPoint(x: (p.x - origin.x) / k, y: (p.y - origin.y) / k) }
    let powerKey = CGRect(x: bodyW - key - 6, y: 250, width: key + 6, height: 150)

    override func draw(_ r: NSRect) {
        guard let c = NSGraphicsContext.current?.cgContext else { return }
        c.translateBy(x: origin.x, y: origin.y); c.scaleBy(x: k, y: k)
        func fill(_ r: CGRect, _ rad: Double, _ col: NSColor) { col.setFill(); NSBezierPath(roundedRect: r, xRadius: rad, yRadius: rad).fill() }
        fill(powerKey, 8, NSColor(srgbRed: 0.78, green: 0.47, blue: 0.30, alpha: 1).blended(withFraction: keyDown_ ? 0.4 : 0, of: .black)!)
        let body = CGRect(x: 0, y: 0, width: bodyW - key, height: bodyH)
        let shape = NSBezierPath(roundedRect: body, xRadius: 74, yRadius: 74)
        NSGradient(starting: NSColor(srgbRed: 0.20, green: 0.24, blue: 0.25, alpha: 1), ending: NSColor(srgbRed: 0.13, green: 0.16, blue: 0.17, alpha: 1))!.draw(in: shape, angle: 90)
        NSColor(white: 1, alpha: 0.10).setStroke(); shape.lineWidth = 3; shape.stroke()
        // three grip ridges on the lower lip
        for n in 0..<3 { fill(CGRect(x: body.midX - 150, y: top + screenH + 76 + Double(n) * 26, width: 300, height: 8), 4, NSColor(white: 0, alpha: 0.34)) }
        let s = CGRect(x: side, y: top, width: screenW, height: screenH)
        fill(s.insetBy(dx: -8, dy: -8), 10, NSColor(white: 0.05, alpha: 1))
        if live, let image {
            c.saveGState(); c.interpolationQuality = .high
            c.translateBy(x: s.minX, y: s.maxY); c.scaleBy(x: 1, y: -1); c.draw(image, in: CGRect(origin: .zero, size: s.size)); c.restoreGState()
        } else { NSColor(srgbRed: 0.87, green: 0.86, blue: 0.82, alpha: 1).setFill(); s.fill() }
        if busy || !live {
            let st = NSMutableParagraphStyle(); st.alignment = .center
            let a: [NSAttributedString.Key: Any] = [.font: NSFont.systemFont(ofSize: 38, weight: .medium), .foregroundColor: NSColor(white: 0.15, alpha: 1), .paragraphStyle: st]
            let t = NSAttributedString(string: note, attributes: a), h = t.boundingRect(with: CGSize(width: 860, height: 600), options: .usesLineFragmentOrigin).height
            let card = CGRect(x: s.midX - 470, y: s.midY - h / 2 - 34, width: 940, height: h + 68)
            fill(card, 26, NSColor(srgbRed: 0.97, green: 0.96, blue: 0.93, alpha: 0.96)); t.draw(with: card.insetBy(dx: 40, dy: 34), options: .usesLineFragmentOrigin)
        }
    }

    func begin() { timer = Timer.scheduledTimer(withTimeInterval: 0.05, repeats: true)   // 20 grabs a second: faster than the panel's quickest update (A2, about 8 a second)
                    { [weak self] _ in self?.refresh() }; registerForDraggedTypes([.fileURL]) }
    private var pending = false
    func refresh() {
        if pending { return }; pending = true
        queue.async { [self] in
            let f = runDir + "/window.ppm"
            let ok = link.run("screendump", ["filename": f, "format": "ppm"])
            let d = ok ? (try? Data(contentsOf: URL(fileURLWithPath: f))) : nil
            DispatchQueue.main.async { [self] in
                pending = false
                let was = live; live = d != nil
                if let d, d != last { last = d; image = picture(d); needsDisplay = true }
                if was != live { if !live && !busy { note = "Off. Press the copper key to start." }; needsDisplay = true }
            }
        }
    }
    func send(_ ev: [[String: Any]]) { queue.async { [self] in _ = link.run("input-send-event", ["events": ev]) } }

    private var touching = false
    override func mouseDown(with e: NSEvent) {
        let p = device(e)
        if powerKey.insetBy(dx: -24, dy: -12).contains(p) { keyDown_ = true; needsDisplay = true; live ? power(true) : start(nil); return }
        let q = CGPoint(x: p.x - side, y: p.y - top)
        if live, q.x >= 0, q.y >= 0, q.x < screenW, q.y < screenH { touching = true; send(touch("begin", q)) } else { window?.performDrag(with: e) }
    }
    override func mouseDragged(with e: NSEvent) { if touching { let p = device(e); send(touch("update", CGPoint(x: p.x - side, y: p.y - top))) } }
    override func mouseUp(with e: NSEvent) {
        if touching { touching = false; send(touch("end", .zero)) }
        if keyDown_ { keyDown_ = false; needsDisplay = true; if live { power(false) } }
    }
    func power(_ down: Bool) { send([["type": "key", "data": ["down": down, "key": ["type": "qcode", "data": "power"]] as [String: Any]]]) }

    // Typing: each key of the Mac's keyboard goes to the virtual device's keyboard as it is. Nothing is stored or logged.
    static let keys: [UInt16: String] = [0: "a", 1: "s", 2: "d", 3: "f", 4: "h", 5: "g", 6: "z", 7: "x", 8: "c", 9: "v", 11: "b", 12: "q", 13: "w", 14: "e", 15: "r", 16: "y", 17: "t",
        18: "1", 19: "2", 20: "3", 21: "4", 22: "6", 23: "5", 24: "equal", 25: "9", 26: "7", 27: "minus", 28: "8", 29: "0", 30: "bracket_right", 31: "o", 32: "u", 33: "bracket_left", 34: "i", 35: "p",
        36: "ret", 37: "l", 38: "j", 39: "apostrophe", 40: "k", 41: "semicolon", 42: "backslash", 43: "comma", 44: "slash", 45: "n", 46: "m", 47: "dot", 48: "tab", 49: "spc", 50: "grave_accent",
        51: "backspace", 53: "esc", 76: "ret", 115: "home", 117: "delete", 119: "end", 123: "left", 124: "right", 125: "down", 126: "up"]
    private var held = Set<UInt16>(), shifted = false
    private func press(_ q: String, _ down: Bool) { send([["type": "key", "data": ["down": down, "key": ["type": "qcode", "data": q]] as [String: Any]]]) }
    override func keyDown(with e: NSEvent) {
        guard live, !e.modifierFlags.contains(.command), let q = Self.keys[e.keyCode] else { return }
        if e.isARepeat { return }; held.insert(e.keyCode); press(q, true)
    }
    override func keyUp(with e: NSEvent) { if held.remove(e.keyCode) != nil, let q = Self.keys[e.keyCode] { press(q, false) } }
    override func flagsChanged(with e: NSEvent) { let s = e.modifierFlags.contains(.shift); if live, s != shifted { shifted = s; press("shift", s) } }
    override func resignFirstResponder() -> Bool { for c in held { if let q = Self.keys[c] { press(q, false) } }; held = []; if shifted { shifted = false; press("shift", false) }; return true }

    /// Run the command line tool, so the window and Claude share one set of actions.
    func job(_ title: String, _ steps: [[String]]) {
        if busy { NSSound.beep(); return }
        busy = true; note = title; needsDisplay = true
        jobs.async { [self] in
            var failure: String?
            for a in steps {
                let p = Process(), out = Pipe(); p.executableURL = URL(fileURLWithPath: tool); p.arguments = a; p.standardOutput = out; p.standardError = out
                do { try p.run() } catch { failure = error.localizedDescription; break }
                let d = out.fileHandleForReading.readDataToEndOfFile(); p.waitUntilExit()
                if p.terminationStatus != 0 { failure = String(decoding: d.suffix(600), as: UTF8.self); break }
            }
            DispatchQueue.main.async { [self] in
                busy = false; needsDisplay = true
                if let failure { let a = NSAlert(); a.messageText = "That did not work"; a.informativeText = failure; a.runModal() }
            }
        }
    }
    @objc func start(_ s: Any?) { job("Starting…", [["start"]]) }
    @objc func stop(_ s: Any?) { job("Shutting down…", [["stop"]]) }
    @objc func restart(_ s: Any?) { job("Restarting…", [["stop"], ["start"]]) }
    @objc func resetDevice(_ s: Any?) {
        let a = NSAlert(); a.messageText = "Go back to the saved state?"; a.informativeText = "Changes made in the virtual device since the last save are removed. Your real e-reader is not involved."
        a.addButton(withTitle: "Go Back"); a.addButton(withTitle: "Cancel")
        if a.runModal() == .alertFirstButtonReturn { job("Going back to the saved state…", [["stop"], ["reset"], ["start"]]) }
    }
    @objc func saveState(_ s: Any?) { job("Saving this state…", [["stop"], ["save"], ["start"]]) }
    @objc func shot(_ s: Any?) {
        guard live, let image else { NSSound.beep(); return }
        let f = DateFormatter(); f.dateFormat = "yyyy-MM-dd 'at' HH.mm.ss"
        let u = FileManager.default.urls(for: .desktopDirectory, in: .userDomainMask)[0].appendingPathComponent("PageBench \(f.string(from: Date())).png")
        do { try NSBitmapImageRep(cgImage: image).representation(using: .png, properties: [:])?.write(to: u) } catch { NSAlert(error: error).runModal() }
    }
    override func draggingEntered(_ i: NSDraggingInfo) -> NSDragOperation { live ? .copy : [] }
    override func performDragOperation(_ i: NSDraggingInfo) -> Bool {
        let u = (i.draggingPasteboard.readObjects(forClasses: [NSURL.self]) as? [URL]) ?? []; if u.isEmpty { return false }
        job("Adding \(u.count == 1 ? u[0].lastPathComponent : "\(u.count) files")…", u.map { $0.pathExtension.lowercased() == "tgz" ? ["install", $0.path] : ["push", $0.path, "/mnt/onboard/" + $0.lastPathComponent] })
        return true
    }
}

final class App: NSObject, NSApplicationDelegate {
    var window: NSWindow!; let view = DeviceView(frame: .zero)
    func applicationDidFinishLaunching(_ n: Notification) {
        let h = min(820, (NSScreen.main?.visibleFrame.height ?? 900) - 70)
        window = NSWindow(contentRect: NSRect(x: 0, y: 0, width: h * bodyW / bodyH, height: h), styleMask: [.titled, .closable, .miniaturizable, .resizable], backing: .buffered, defer: false)
        window.title = "Kobo simulator (Android test)"; window.contentAspectRatio = NSSize(width: bodyW, height: bodyH); window.contentMinSize = NSSize(width: 300, height: 300 * bodyH / bodyW)
        window.isOpaque = false; window.backgroundColor = .clear; window.contentView = view; window.center(); window.setFrameAutosaveName("device"); window.makeKeyAndOrderFront(nil); window.makeFirstResponder(view)
        let main = NSMenu()
        func menu(_ t: String, _ items: [(String, Selector, String, AnyObject?)]) { let i = NSMenuItem(), m = NSMenu(title: t); i.submenu = m; main.addItem(i); for (a, b, c, d) in items { let x = m.addItem(withTitle: a, action: b, keyEquivalent: c); x.target = d } }
        menu("PageBench", [("Hide PageBench", #selector(NSApplication.hide(_:)), "h", nil), ("Quit PageBench", #selector(NSApplication.terminate(_:)), "q", nil)])
        menu("Device", [("Start", #selector(DeviceView.start), "b", view), ("Restart", #selector(DeviceView.restart), "r", view), ("Shut Down", #selector(DeviceView.stop), "", view),
                        ("Save Picture to Desktop", #selector(DeviceView.shot), "s", view), ("Save This State", #selector(DeviceView.saveState), "", view), ("Go Back to Saved State…", #selector(DeviceView.resetDevice), "", view)])
        menu("Window", [("Close", #selector(NSWindow.performClose(_:)), "w", nil), ("Minimize", #selector(NSWindow.performMiniaturize(_:)), "m", nil)])
        NSApp.mainMenu = main; view.begin(); NSApp.activate(ignoringOtherApps: true)
    }
    func applicationShouldTerminateAfterLastWindowClosed(_ a: NSApplication) -> Bool { true }
}

let app = NSApplication.shared
if let i = CommandLine.arguments.firstIndex(of: "--render"), i + 1 < CommandLine.arguments.count {     // draw once to a file, for checking
    let v = DeviceView(frame: NSRect(x: 0, y: 0, width: 620, height: 620 * bodyH / bodyW)), f = runDir + "/window.ppm"
    if v.link.run("screendump", ["filename": f, "format": "ppm"]), let d = try? Data(contentsOf: URL(fileURLWithPath: f)) { v.image = picture(d); v.live = true }
    let r = v.bitmapImageRepForCachingDisplay(in: v.bounds)!; v.cacheDisplay(in: v.bounds, to: r)
    try! r.representation(using: .png, properties: [:])!.write(to: URL(fileURLWithPath: CommandLine.arguments[i + 1])); exit(0)
}
if let i = CommandLine.arguments.firstIndex(of: "--click"), i + 2 < CommandLine.arguments.count {      // send real mouse events through the view, for checking
    let v = DeviceView(frame: NSRect(x: 0, y: 0, width: 620, height: 620 * bodyH / bodyW)); v.live = true
    let win = NSWindow(contentRect: v.frame, styleMask: [.titled], backing: .buffered, defer: false); win.contentView = v
    let x = Double(CommandLine.arguments[i + 1])!, y = Double(CommandLine.arguments[i + 2])!
    let p = v.convert(CGPoint(x: v.origin.x + (side + x) * v.k, y: v.origin.y + (top + y) * v.k), to: nil)
    for t in [NSEvent.EventType.leftMouseDown, .leftMouseUp] {
        let e = NSEvent.mouseEvent(with: t, location: p, modifierFlags: [], timestamp: 0, windowNumber: win.windowNumber, context: nil, eventNumber: 0, clickCount: 1, pressure: 1)!
        t == .leftMouseDown ? v.mouseDown(with: e) : v.mouseUp(with: e); v.queue.sync {}; usleep(120000)
    }
    exit(0)
}
app.setActivationPolicy(.regular); let delegate = App(); app.delegate = delegate; app.run()
