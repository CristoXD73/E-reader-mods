import Foundation
import CryptoKit
import Darwin
import Security

enum X4Error: Error, LocalizedError {
    case message(String)
    var errorDescription: String? {
        if case .message(let text) = self { return text }
        return nil
    }
}

/// Answers the app acts on instead of showing.
enum X4Refusal: Error, LocalizedError {
    case asleep, busyTouch, wrongKey
    var errorDescription: String? {
        switch self {
        case .asleep: return "The Xteink is asleep."
        case .busyTouch: return "The Xteink is still busy with the last touch."
        case .wrongKey: return "The reader has a different key. Pair it again under Xteink."
        }
    }
}

private enum X4Failure: Error {
    case unreachable, wrongKey, busy
}

enum X4Key {
    static func parse(_ raw: String) -> Data? {
        let trimmed = raw.trimmingCharacters(in: .whitespacesAndNewlines)
        if trimmed.count == 64, let data = Data(hex: trimmed), data.count == 32 { return data }
        if let data = Data(base64Encoded: trimmed), data.count == 32 { return data }
        let bytes = Data(trimmed.utf8)
        return bytes.count == 32 ? bytes : nil
    }

    static func parse(_ data: Data) -> Data? {
        if data.count == 32 { return data }
        return parse(String(data: data, encoding: .utf8) ?? "")
    }
}

final class X4Link {
    static let port: UInt16 = 8135
    static let callPort: UInt16 = 8136
    static let chunk = 16384

    private var fd: Int32 = -1
    private var session = Data()
    private var sent: UInt64 = 0
    private var got: UInt64 = 0
    private var hungUp = false
    /// The connection cannot be used any more. An error the reader itself sent does not break it.
    private(set) var isBroken = false
    static let usualPatience = 15

    deinit { close() }

    static let usualHost = "192.168.0.19"

    private static let lastHostKey = "lastReaderHost"

    /// Finds the reader and opens the one real connection to it.
    /// The reader serves one connection at a time, so nothing here opens one just to look.
    static func reach(wait: TimeInterval, preferred: String?, key: Data) throws -> X4Link {
        var refusal: Error?
        func open(_ host: String, seconds: Int) -> X4Link? {
            for attempt in 0..<2 {
                do {
                    let link = try connect(host: host, key: key, seconds: seconds)
                    UserDefaults.standard.set(host, forKey: lastHostKey)
                    return link
                } catch X4Failure.unreachable {
                    return nil
                } catch X4Failure.wrongKey {
                    refusal = X4Refusal.wrongKey
                    return nil
                } catch X4Failure.busy {
                    refusal = X4Error.message("The reader is busy with another connection. Try again in a few seconds.")
                    if attempt == 0 { Thread.sleep(forTimeInterval: 0.5) }
                } catch {
                    refusal = error
                    return nil
                }
            }
            return nil
        }

        var known: [String] = []
        for host in [preferred, UserDefaults.standard.string(forKey: lastHostKey), usualHost] {
            let host = host?.trimmingCharacters(in: .whitespacesAndNewlines) ?? ""
            if !host.isEmpty, host != "255.255.255.255", !known.contains(host) { known.append(host) }
        }
        for host in known {
            if let link = open(host, seconds: 2) { return link }
            if let refusal { throw refusal }
        }
        guard wait > 0 else { throw X4Error.message("The Xteink is asleep or away.") }
        if let host = scanLocalSubnet(wait: min(6, max(3, wait / 3)), extraHosts: known), let link = open(host, seconds: 5) {
            return link
        }
        if refusal == nil, let host = listenForBroadcast(wait: max(2, wait / 2), preferred: preferred),
           let link = open(host, seconds: 5) {
            return link
        }
        throw refusal ?? X4Error.message("The Xteink is probably asleep. Press its power button and try again. If it is awake, check that both are on the same Wi-Fi and that Local Network is on for Xteink in the iPhone's Settings.")
    }

    private static func connect(host: String, key: Data, seconds: Int) throws -> X4Link {
        let link = X4Link()
        try link.open(host: host, key: key, seconds: seconds)
        return link
    }

    func close() {
        if fd >= 0 { Darwin.close(fd) }
        fd = -1
    }

    func ask(_ job: String, extra: [String: Any] = [:], onData: ((Data) -> Void)? = nil) throws -> [String: Any] {
        var body = extra
        body["do"] = job
        let payload = try JSONSerialization.data(withJSONObject: body)
        try send(kind: UInt8(ascii: "J"), data: payload)
        return try answer(onData: onData)
    }

    func send(kind: UInt8, data: Data) throws {
        var head = Data()
        var size = UInt32(data.count).littleEndian
        withUnsafeBytes(of: &size) { head.append(contentsOf: $0) }
        head.append(kind)
        var packet = head
        packet.append(data)
        packet.append(seal(session, parts: [Data("M".utf8), u64(sent), head, data]).prefix(16))
        try write(packet)
        sent += 1
    }

    func answer(onData: ((Data) -> Void)? = nil) throws -> [String: Any] {
        while true {
            let (kind, data) = try receive()
            if kind == UInt8(ascii: "D") {
                onData?(data)
                continue
            }
            let reply = (try? JSONSerialization.jsonObject(with: data) as? [String: Any]) ?? [:]
            if reply["percent"] != nil { continue }
            if let error = reply["error"] as? String {
                if error == "asleep" { throw X4Refusal.asleep }
                if error == "the last touch is not finished" || error == "a button is being pressed" { throw X4Refusal.busyTouch }
                throw X4Error.message("The Xteink said: \(error)")
            }
            return reply
        }
    }

    func put(_ data: Data, path: String, progress: ((Int, Int) -> Void)? = nil) throws {
        let digest = SHA256.hash(data: data).map { String(format: "%02x", $0) }.joined()
        let go = try ask("put", extra: ["path": path, "size": data.count, "sha256": digest])
        patience(60)
        defer { patience(Self.usualPatience) }
        guard (go["go"] as? Bool) == true else { throw X4Error.message("The Xteink did not start taking the file.") }
        var at = 0
        while at < data.count {
            let end = min(data.count, at + Self.chunk)
            try send(kind: UInt8(ascii: "D"), data: data.subdata(in: at..<end))
            at = end
            progress?(at, data.count)
        }
        _ = try answer()
    }

    func get(_ path: String) throws -> Data {
        var parts = Data()
        _ = try ask("get", extra: ["path": path], onData: { parts.append($0) })
        return parts
    }

    func list(_ folder: String) throws -> [[String: Any]] {
        var raw = Data()
        _ = try ask("list", extra: ["path": folder], onData: { raw.append($0) })
        return String(data: raw, encoding: .utf8)?
            .split(separator: "\n")
            .compactMap { try? JSONSerialization.jsonObject(with: Data($0.utf8)) as? [String: Any] } ?? []
    }

    /// The reader's settings come as pieces of one JSON text, then an "ok".
    func settings() throws -> [String: Any] {
        var parts = Data()
        _ = try ask("settings", onData: { parts.append($0) })
        return (try? JSONSerialization.jsonObject(with: parts) as? [String: Any]) ?? [:]
    }

    struct Shot {
        var name: String
        var width: Int
        var height: Int
        var turn: Int
        var raw: Data
        /// 2: the panel's real greys, the low bits first and then the high ones. 1: black and white.
        var planes = 1
        /// How light the four greys of this panel are, 0 to 255.
        var levels = [0, 43, 125, 255]
        /// The reader's name for exactly this picture. 0 from readers with older software.
        var mark: UInt32 = 0
        /// The phone has this one already; nothing was sent.
        var same = false
        func png() throws -> Data { try X4Link.png(self) }
    }

    func screen(seen: UInt32 = 0) throws -> Shot {
        var raw = Data()
        let head = try ask("screen", extra: ["greys": true, "seen": Int(seen)])
        _ = try answer(onData: { raw.append($0) })
        return Shot(name: head["screen"] as? String ?? "", width: head["width"] as? Int ?? 0,
                    height: head["height"] as? Int ?? 0, turn: head["orientation"] as? Int ?? 0, raw: raw,
                    planes: head["planes"] as? Int ?? 1, levels: head["levels"] as? [Int] ?? [0, 43, 125, 255],
                    mark: (head["mark"] as? NSNumber)?.uint32Value ?? 0, same: head["same"] as? Bool ?? false)
    }

    /// How long to wait for an answer, in seconds.
    func patience(_ seconds: Int) {
        var timeout = timeval(tv_sec: seconds, tv_usec: 0)
        setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, socklen_t(MemoryLayout<timeval>.size))
    }

    private func open(host: String, key: Data, seconds: Int) throws {
        fd = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP)
        guard fd >= 0 else { throw X4Error.message("Cannot open a connection to the Xteink.") }
        patience(4)
        var timeout = timeval(tv_sec: 8, tv_usec: 0)
        var yes: Int32 = 1
        // Small messages go out at once, and a closed connection never ends the app.
        setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &yes, socklen_t(MemoryLayout<Int32>.size))
        setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &yes, socklen_t(MemoryLayout<Int32>.size))
        setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &timeout, socklen_t(MemoryLayout<timeval>.size))
        var addr = sockaddr_in()
        addr.sin_family = sa_family_t(AF_INET)
        addr.sin_port = Self.port.bigEndian
        addr.sin_addr.s_addr = inet_addr(host)
        guard addr.sin_addr.s_addr != INADDR_NONE, Self.connect(fd, to: &addr, seconds: seconds) else {
            throw X4Failure.unreachable
        }
        let greeting: Data
        do { greeting = try read(8) } catch { throw hungUp ? X4Failure.busy : error }
        guard greeting == Data("X4LINK1\n".utf8) else { throw X4Error.message("Something else answered in the Xteink's place.") }
        let theirs = try read(16)
        var mine = Data(count: 16)
        mine.withUnsafeMutableBytes { _ = SecRandomCopyBytes(kSecRandomDefault, 16, $0.baseAddress!) }
        try write(mine + seal(key, parts: [Data("mac".utf8), theirs, mine]))
        // With a wrong key the reader hangs up here instead of answering.
        let proof: Data
        do { proof = try read(32) } catch { throw hungUp ? X4Failure.wrongKey : error }
        guard proof == seal(key, parts: [Data("reader".utf8), mine, theirs]) else {
            throw X4Failure.wrongKey
        }
        session = seal(key, parts: [Data("session".utf8), theirs, mine])
        patience(Self.usualPatience)
    }

    private func receive() throws -> (UInt8, Data) {
        let head = try read(5)
        let size = head.prefix(4).withUnsafeBytes { $0.load(as: UInt32.self).littleEndian }
        guard size <= Self.chunk else { isBroken = true; throw X4Error.message("The Xteink sent something unreadable.") }
        let data = try read(Int(size))
        let theirs = try read(16)
        let mine = seal(session, parts: [Data("R".utf8), u64(got), head, data]).prefix(16)
        guard theirs == Data(mine) else { isBroken = true; throw X4Error.message("A message from the Xteink was damaged.") }
        got += 1
        return (head[4], data)
    }

    private func read(_ count: Int) throws -> Data {
        var out = Data()
        var buffer = [UInt8](repeating: 0, count: count)
        while out.count < count {
            let n = Darwin.read(fd, &buffer, count - out.count)
            if n <= 0 {
                hungUp = n == 0
                isBroken = true
                throw X4Error.message("The connection to the Xteink broke.")
            }
            out.append(contentsOf: buffer.prefix(n))
        }
        return out
    }

    private func write(_ data: Data) throws {
        try data.withUnsafeBytes { raw in
            var sent = 0
            let base = raw.bindMemory(to: UInt8.self).baseAddress!
            while sent < data.count {
                let n = Darwin.write(fd, base + sent, data.count - sent)
                if n <= 0 { isBroken = true; throw X4Error.message("The connection to the Xteink broke.") }
                sent += n
            }
        }
    }

    /// UDP broadcast needs Apple's multicast entitlement on iOS. Unicast does not.
    private static func scanLocalSubnet(wait: TimeInterval, extraHosts: [String?] = []) -> String? {
        var hosts = localUnicastHosts()
        for extra in extraHosts {
            guard let extra, !extra.isEmpty, extra != "255.255.255.255", !hosts.contains(extra) else { continue }
            hosts.insert(extra, at: 0)
        }
        return listen(wait: wait, hosts: hosts, broadcast: false)
    }

    private static func listenForBroadcast(wait: TimeInterval, preferred: String?) -> String? {
        var hosts: [String] = []
        if let preferred, !preferred.isEmpty { hosts.append(preferred) }
        hosts.append(usualHost)
        return listen(wait: wait, hosts: hosts, broadcast: true)
    }

    private static func listen(wait: TimeInterval, hosts: [String], broadcast: Bool) -> String? {
        let ear = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP)
        guard ear >= 0 else { return nil }
        defer { Darwin.close(ear) }
        var yes: Int32 = 1
        if broadcast {
            setsockopt(ear, SOL_SOCKET, SO_BROADCAST, &yes, socklen_t(MemoryLayout<Int32>.size))
        }
        setsockopt(ear, SOL_SOCKET, SO_REUSEADDR, &yes, socklen_t(MemoryLayout<Int32>.size))
        var addr = sockaddr_in()
        addr.sin_family = sa_family_t(AF_INET)
        addr.sin_port = callPort.bigEndian
        addr.sin_addr = in_addr(s_addr: INADDR_ANY)
        _ = withUnsafePointer(to: &addr) {
            $0.withMemoryRebound(to: sockaddr.self, capacity: 1) {
                bind(ear, $0, socklen_t(MemoryLayout<sockaddr_in>.size))
            }
        }
        let end = Date().addingTimeInterval(max(1, wait))
        var lastKnock = Date.distantPast
        while Date() < end {
            if Date().timeIntervalSince(lastKnock) > 0.8 {
                for host in hosts { knock(ear, host: host) }
                if broadcast { knock(ear, host: "255.255.255.255") }
                lastKnock = Date()
            }
            var timeout = timeval(tv_sec: 0, tv_usec: 250_000)
            setsockopt(ear, SOL_SOCKET, SO_RCVTIMEO, &timeout, socklen_t(MemoryLayout<timeval>.size))
            var from = sockaddr_in()
            var fromLen = socklen_t(MemoryLayout<sockaddr_in>.size)
            var buffer = [UInt8](repeating: 0, count: 200)
            let got = withUnsafeMutablePointer(to: &from) {
                $0.withMemoryRebound(to: sockaddr.self, capacity: 1) {
                    recvfrom(ear, &buffer, buffer.count, 0, $0, &fromLen)
                }
            }
            if got > 0 {
                let text = String(bytes: buffer.prefix(Int(got)), encoding: .utf8) ?? ""
                if text.hasPrefix("X4LINK1 "), !text.contains("simulator") {
                    return String(cString: inet_ntoa(from.sin_addr))
                }
            }
        }
        return nil
    }

    private static func localUnicastHosts() -> [String] {
        var hosts: [String] = []
        var seen = Set<String>()
        var ifaddr: UnsafeMutablePointer<ifaddrs>?
        guard getifaddrs(&ifaddr) == 0, let first = ifaddr else { return hosts }
        defer { freeifaddrs(first) }
        var ptr: UnsafeMutablePointer<ifaddrs>? = first
        while let iface = ptr {
            defer { ptr = iface.pointee.ifa_next }
            let flags = Int32(iface.pointee.ifa_flags)
            guard (flags & IFF_UP) != 0, (flags & IFF_LOOPBACK) == 0 else { continue }
            guard let addr = iface.pointee.ifa_addr, addr.pointee.sa_family == sa_family_t(AF_INET) else { continue }
            guard let maskPtr = iface.pointee.ifa_netmask else { continue }
            let ip = UInt32(bigEndian: addr.withMemoryRebound(to: sockaddr_in.self, capacity: 1) { $0.pointee.sin_addr.s_addr })
            var mask = UInt32(bigEndian: maskPtr.withMemoryRebound(to: sockaddr_in.self, capacity: 1) { $0.pointee.sin_addr.s_addr })
            if mask < 0xFFFFFF00 { mask = 0xFFFFFF00 }
            let network = ip & mask
            let broadcast = network | ~mask
            var host = network &+ 1
            while host < broadcast {
                if host != ip {
                    var packed = in_addr(s_addr: host.bigEndian)
                    let text = String(cString: inet_ntoa(packed))
                    if seen.insert(text).inserted { hosts.append(text) }
                }
                host &+= 1
            }
        }
        return hosts
    }

    /// A plain connect can wait over a minute when nothing is at the address.
    private static func connect(_ fd: Int32, to addr: inout sockaddr_in, seconds: Int) -> Bool {
        let flags = fcntl(fd, F_GETFL, 0)
        _ = fcntl(fd, F_SETFL, flags | O_NONBLOCK)
        defer { _ = fcntl(fd, F_SETFL, flags) }
        let started = withUnsafePointer(to: &addr) {
            $0.withMemoryRebound(to: sockaddr.self, capacity: 1) {
                Darwin.connect(fd, $0, socklen_t(MemoryLayout<sockaddr_in>.size))
            }
        }
        if started == 0 { return true }
        guard errno == EINPROGRESS else { return false }
        var poller = pollfd(fd: fd, events: Int16(POLLOUT), revents: 0)
        guard poll(&poller, 1, Int32(seconds * 1000)) > 0 else { return false }
        var problem: Int32 = 0
        var length = socklen_t(MemoryLayout<Int32>.size)
        getsockopt(fd, SOL_SOCKET, SO_ERROR, &problem, &length)
        return problem == 0
    }

    private static func knock(_ ear: Int32, host: String?) {
        guard let host, !host.isEmpty else { return }
        var addr = sockaddr_in()
        addr.sin_family = sa_family_t(AF_INET)
        addr.sin_port = port.bigEndian
        addr.sin_addr.s_addr = inet_addr(host)
        var message = Array("X4LINK?".utf8)
        _ = withUnsafePointer(to: &addr) {
            $0.withMemoryRebound(to: sockaddr.self, capacity: 1) {
                sendto(ear, &message, message.count, 0, $0, socklen_t(MemoryLayout<sockaddr_in>.size))
            }
        }
    }

    private static func png(_ shot: Shot) throws -> Data {
        let made = try points(shot)
        return EinkImage.sharp(width: made.width, height: made.height, pixels: made.pixels)
    }

    /// The panel's bits as the picture a person sees, in the tones of ink on this paper.
    static func points(_ shot: Shot) throws -> (width: Int, height: Int, pixels: [UInt8]) {
        let width = shot.width, height = shot.height, stride = width / 8, size = stride * height
        guard width > 0, height > 0, shot.raw.count >= size * max(1, shot.planes) else { throw X4Error.message("The screen picture was empty.") }
        let upright = shot.turn == 0 || shot.turn == 2
        let outWidth = upright ? height : width, outHeight = upright ? width : height
        let tones = EinkImage.tones(shot.levels), high = shot.planes > 1 ? size : 0
        var out = [UInt8](repeating: 0, count: width * height)
        shot.raw.withUnsafeBytes { (raw: UnsafeRawBufferPointer) in
            out.withUnsafeMutableBufferPointer { to in
                for y in 0..<height {
                    for x in 0..<width {
                        let byte = y * stride + (x >> 3), shift = 7 - UInt8(x & 7)
                        let grey = Int((raw[byte] >> shift) & 1) | Int((raw[high + byte] >> shift) & 1) << 1
                        let at: Int
                        switch shot.turn {
                        case 0: at = x * outWidth + (height - 1 - y)
                        case 2: at = (width - 1 - x) * outWidth + y
                        case 1: at = (height - 1 - y) * outWidth + (width - 1 - x)
                        default: at = y * outWidth + x
                        }
                        to[at] = tones[grey]
                    }
                }
            }
        }
        return (outWidth, outHeight, out)
    }
}

private func seal(_ key: Data, parts: [Data]) -> Data {
    var mac = HMAC<SHA256>.init(key: SymmetricKey(data: key))
    for part in parts { mac.update(data: part) }
    return Data(mac.finalize())
}

private func u64(_ value: UInt64) -> Data {
    var little = value.littleEndian
    return withUnsafeBytes(of: &little) { Data($0) }
}

private extension Data {
    init?(hex: String) {
        let chars = Array(hex)
        guard chars.count % 2 == 0 else { return nil }
        var data = Data()
        var index = 0
        while index < chars.count {
            guard let byte = UInt8(String(chars[index...index + 1]), radix: 16) else { return nil }
            data.append(byte)
            index += 2
        }
        self = data
    }
}
