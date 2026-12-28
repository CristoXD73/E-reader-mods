import CryptoKit
import Darwin
import Foundation

/// Pairs with a reader whose "Pair iPhone" screen is open (Settings > Network > Pair iPhone).
/// Both sides make a fresh X25519 secret. The reader shows a 4-digit number; this side shows
/// the same number. The reader sends its link key, locked with AES-GCM, only after Allow is
/// pressed on the reader. The key is returned to the caller and is never logged.
final class X4Pair {
    static let port: UInt16 = 8137

    struct Offer {
        let host: String
        let code: String
    }

    private var fd: Int32 = -1
    private var key = Data()
    private let lock = NSLock()
    private var stopped = false
    private(set) var host = ""

    deinit { close() }

    var isCancelled: Bool {
        lock.lock(); defer { lock.unlock() }
        return stopped
    }

    /// Safe from any thread. Wakes a waiting read; the pairing thread then closes the socket itself.
    func cancel() {
        lock.lock(); defer { lock.unlock() }
        stopped = true
        if fd >= 0 { shutdown(fd, SHUT_RDWR) }
    }

    func close() {
        lock.lock(); defer { lock.unlock() }
        if fd >= 0 { Darwin.close(fd) }
        fd = -1
        key = Data()
    }

    /// Connects and returns the check number to compare with the reader's screen.
    func start(host: String) throws -> Offer {
        close()
        self.host = host
        let opened = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP)
        lock.lock()
        fd = opened
        lock.unlock()
        guard opened >= 0 else { throw X4Error.message("Cannot open a connection to the Xteink.") }
        var timeout = timeval(tv_sec: 8, tv_usec: 0)
        setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, socklen_t(MemoryLayout<timeval>.size))
        setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &timeout, socklen_t(MemoryLayout<timeval>.size))
        var addr = sockaddr_in()
        addr.sin_family = sa_family_t(AF_INET)
        addr.sin_port = Self.port.bigEndian
        addr.sin_addr.s_addr = inet_addr(host)
        guard connect(to: &addr, seconds: 5) else {
            close()
            throw X4Error.message("No answer from \(host). Keep Pair iPhone open on the reader, use the same Wi-Fi, and check that the address matches the one on its screen.")
        }
        let hello = try read(8)
        guard hello == Data("X4PAIR1\n".utf8) else {
            close()
            throw X4Error.message("Something else answered in the Xteink's place.")
        }
        let mine = Curve25519.KeyAgreement.PrivateKey()
        let minePub = mine.publicKey.rawRepresentation
        try write(minePub)
        let theirsPub = try read(32)
        let theirs = try Curve25519.KeyAgreement.PublicKey(rawRepresentation: theirsPub)
        let shared = try mine.sharedSecretFromKeyAgreement(with: theirs)
        var secret = shared.withUnsafeBytes { Data($0) }
        key = Self.digest("xteink-pair-key", secret, minePub, theirsPub)
        let check = Self.digest("xteink-pair-check", secret, minePub, theirsPub)
        secret.resetBytes(in: 0..<secret.count)
        let number = (Int(check[0]) << 8 | Int(check[1])) % 10000
        // Waiting for the person to press Allow on the reader.
        timeout = timeval(tv_sec: 150, tv_usec: 0)
        setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, socklen_t(MemoryLayout<timeval>.size))
        return Offer(host: host, code: String(format: "%04d", number))
    }

    /// Waits until the reader allows or refuses. Returns the link key as 64 hex characters.
    func finish() throws -> String {
        defer { close() }
        // The key packet starts with random bytes, so compare the whole refusal, not only its first letter.
        let refusal = Data("X4NO\n".utf8)
        let first = try read(refusal.count)
        if first == refusal {
            throw X4Error.message("The reader said No, or nobody pressed Allow within 2 minutes.")
        }
        let rest = try read(12 + 32 + 16 - refusal.count)
        let packet = first + rest
        let nonce = packet.prefix(12)
        let cipher = packet.dropFirst(12).prefix(32)
        let tag = packet.suffix(16)
        let box = try AES.GCM.SealedBox(nonce: AES.GCM.Nonce(data: nonce), ciphertext: cipher, tag: tag)
        let plain = try AES.GCM.open(box, using: SymmetricKey(data: key))
        guard plain.count == 32 else { throw X4Error.message("The reader sent something unreadable.") }
        return plain.map { String(format: "%02x", $0) }.joined()
    }

    /// A plain connect can wait over a minute when nothing is at the address.
    private func connect(to addr: inout sockaddr_in, seconds: Int) -> Bool {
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
        for _ in 0..<(seconds * 5) {
            if isCancelled { return false }
            var poller = pollfd(fd: fd, events: Int16(POLLOUT), revents: 0)
            guard poll(&poller, 1, 200) > 0 else { continue }
            var problem: Int32 = 0
            var length = socklen_t(MemoryLayout<Int32>.size)
            getsockopt(fd, SOL_SOCKET, SO_ERROR, &problem, &length)
            return problem == 0
        }
        return false
    }

    private static func digest(_ label: String, _ shared: Data, _ client: Data, _ reader: Data) -> Data {
        var hasher = SHA256()
        hasher.update(data: Data(label.utf8))
        hasher.update(data: shared)
        hasher.update(data: client)
        hasher.update(data: reader)
        return Data(hasher.finalize())
    }

    private func read(_ count: Int) throws -> Data {
        var out = Data()
        var buffer = [UInt8](repeating: 0, count: count)
        while out.count < count {
            let n = Darwin.read(fd, &buffer, count - out.count)
            if n <= 0 { throw X4Error.message("The reader closed pairing before it finished.") }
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
                if n <= 0 { throw X4Error.message("The connection to the Xteink broke.") }
                sent += n
            }
        }
    }
}
