import Foundation
import Compression

/// Just enough ZIP for EPUB, Word and comic files.
struct ZipReader {
    struct Entry { var name: String; var method: UInt16; var packed: Int; var size: Int; var at: Int }

    let data: Data
    private(set) var entries: [Entry] = []

    init?(_ input: Data) {
        data = Data(input)
        guard data.count > 22 else { return nil }
        var end = data.count - 22
        let floor = max(0, data.count - 65_557)
        while end >= floor, u32(end) != 0x0605_4b50 { end -= 1 }
        guard end >= floor else { return nil }
        var at = Int(u32(end + 16))
        for _ in 0..<Int(u16(end + 10)) {
            guard at + 46 <= data.count, u32(at) == 0x0201_4b50 else { return nil }
            let nameLength = Int(u16(at + 28))
            let next = at + 46 + nameLength + Int(u16(at + 30)) + Int(u16(at + 32))
            guard next <= data.count else { return nil }
            let raw = data.subdata(in: at + 46..<at + 46 + nameLength)
            let name = String(data: raw, encoding: .utf8) ?? String(data: raw, encoding: .isoLatin1) ?? ""
            entries.append(Entry(name: name, method: u16(at + 10), packed: Int(u32(at + 20)), size: Int(u32(at + 24)), at: Int(u32(at + 42))))
            at = next
        }
    }

    func entry(_ name: String) -> Entry? {
        entries.first { $0.name == name } ?? entries.first { $0.name.caseInsensitiveCompare(name) == .orderedSame }
    }

    func read(_ name: String) -> Data? { entry(name).flatMap(read) }

    func read(_ entry: Entry) -> Data? {
        guard entry.at + 30 <= data.count, u32(entry.at) == 0x0403_4b50, entry.size <= 200 << 20 else { return nil }
        let start = entry.at + 30 + Int(u16(entry.at + 26)) + Int(u16(entry.at + 28))
        guard start + entry.packed <= data.count else { return nil }
        let packed = data.subdata(in: start..<start + entry.packed)
        if entry.method == 0 { return packed }
        guard entry.method == 8 else { return nil }
        if entry.size == 0 { return Data() }
        var out = Data(count: entry.size)
        let got = out.withUnsafeMutableBytes { to in
            packed.withUnsafeBytes { from in
                compression_decode_buffer(to.bindMemory(to: UInt8.self).baseAddress!, entry.size,
                                          from.bindMemory(to: UInt8.self).baseAddress!, packed.count, nil, COMPRESSION_ZLIB)
            }
        }
        return got == entry.size ? out : nil
    }

    private func u16(_ at: Int) -> UInt16 { UInt16(data[at]) | UInt16(data[at + 1]) << 8 }
    private func u32(_ at: Int) -> UInt32 { UInt32(u16(at)) | UInt32(u16(at + 2)) << 16 }
}

struct ZipWriter {
    private var body = Data()
    private var directory = Data()
    private var count: UInt16 = 0

    mutating func add(_ name: String, _ content: Data, pack: Bool = true) {
        var stored = content
        var method: UInt16 = 0
        if pack, let small = Self.deflate(content), small.count < content.count { stored = small; method = 8 }
        let nameData = Data(name.utf8)
        var info = Data()
        Self.put16(&info, 20); Self.put16(&info, 0x800); Self.put16(&info, method)
        Self.put16(&info, 0); Self.put16(&info, 0x5c21)
        Self.put32(&info, Self.crc(content)); Self.put32(&info, UInt32(stored.count)); Self.put32(&info, UInt32(content.count))
        Self.put16(&info, UInt16(nameData.count)); Self.put16(&info, 0)
        let at = UInt32(body.count)
        Self.put32(&body, 0x0403_4b50); body.append(info); body.append(nameData); body.append(stored)
        Self.put32(&directory, 0x0201_4b50); Self.put16(&directory, 20); directory.append(info)
        Self.put16(&directory, 0); Self.put16(&directory, 0); Self.put16(&directory, 0); Self.put32(&directory, 0)
        Self.put32(&directory, at); directory.append(nameData)
        count += 1
    }

    func finish() -> Data {
        var out = body
        out.append(directory)
        Self.put32(&out, 0x0605_4b50); Self.put16(&out, 0); Self.put16(&out, 0); Self.put16(&out, count); Self.put16(&out, count)
        Self.put32(&out, UInt32(directory.count)); Self.put32(&out, UInt32(body.count)); Self.put16(&out, 0)
        return out
    }

    private static func deflate(_ data: Data) -> Data? {
        guard data.count > 64 else { return nil }
        var out = Data(count: data.count)
        let size = out.withUnsafeMutableBytes { to in
            data.withUnsafeBytes { from in
                compression_encode_buffer(to.bindMemory(to: UInt8.self).baseAddress!, data.count,
                                          from.bindMemory(to: UInt8.self).baseAddress!, data.count, nil, COMPRESSION_ZLIB)
            }
        }
        return size > 0 ? out.prefix(size) : nil
    }

    private static let table: [UInt32] = (0..<256).map { n in
        (0..<8).reduce(UInt32(n)) { c, _ in c & 1 == 1 ? 0xEDB8_8320 ^ (c >> 1) : c >> 1 }
    }

    private static func crc(_ data: Data) -> UInt32 {
        let table = Self.table
        return ~data.withUnsafeBytes { raw in raw.reduce(UInt32.max) { table[Int(($0 ^ UInt32($1)) & 0xff)] ^ ($0 >> 8) } }
    }

    private static func put16(_ to: inout Data, _ v: UInt16) { to.append(UInt8(v & 0xff)); to.append(UInt8(v >> 8)) }
    private static func put32(_ to: inout Data, _ v: UInt32) { put16(&to, UInt16(v & 0xffff)); put16(&to, UInt16(v >> 16)) }
}
