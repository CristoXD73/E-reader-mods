import Foundation

/// Unlocked Kindle books (MOBI, AZW3). Both keep the book as HTML in small packed records.
enum KindleText {
    static func read(_ input: Data) throws -> BookMaker.Draft {
        let damaged = FitError("This Kindle book is damaged.")
        let data = [UInt8](input)
        func u16(_ at: Int) -> Int { at >= 0 && at + 2 <= data.count ? Int(data[at]) << 8 | Int(data[at + 1]) : 0 }
        func u32(_ at: Int) -> Int { u16(at) << 16 | u16(at + 2) }
        guard data.count > 100, String(decoding: data[60..<68], as: UTF8.self) == "BOOKMOBI" else {
            throw FitError("This kind of Kindle file cannot be read. Look for the EPUB of this book.")
        }
        let count = u16(76)
        guard count > 1, 78 + count * 8 <= data.count else { throw damaged }
        var starts = (0..<count).map { u32(78 + $0 * 8) }
        starts.append(data.count)
        func record(_ n: Int) -> ArraySlice<UInt8> {
            guard n >= 0, n < count, starts[n] <= starts[n + 1], starts[n + 1] <= data.count else { return [] }
            return data[starts[n]..<starts[n + 1]]
        }

        let head = starts[0]
        guard record(0).count > 132 else { throw damaged }
        guard u16(head + 12) == 0 else {
            throw FitError("Amazon locked this book to Kindle, so it cannot be opened elsewhere. Look for a copy without copy protection.")
        }
        let packing = u16(head), pieces = u16(head + 8), length = u32(head + 20)
        guard packing == 1 || packing == 2 else { throw FitError("This Kindle book is packed in a way that cannot be read. Look for the EPUB of this book.") }
        let utf8 = u32(head + 28) == 65001, version = u32(head + 36), firstPicture = u32(head + 108)
        let extra = length >= 228 ? u16(head + 242) : 0

        var text: [UInt8] = []
        for n in 1...max(1, pieces) {
            var piece = record(n)
            // Each record may end in small notes for the Kindle itself.
            var flags = extra >> 1
            while flags != 0 {
                if flags & 1 == 1 {
                    var size = 0
                    for byte in piece.suffix(4) { if byte & 0x80 != 0 { size = 0 }; size = size << 7 | Int(byte & 0x7f) }
                    piece = piece.dropLast(min(size, piece.count))
                }
                flags >>= 1
            }
            if extra & 1 == 1, let last = piece.last { piece = piece.dropLast(min(Int(last & 3) + 1, piece.count)) }
            text += packing == 2 ? unpack(piece) : Array(piece)
        }
        if version >= 8 {
            // The newer kind puts styles and drawings after the text.
            let table = u32(head + 192)
            let flow = record(table)
            if flow.count >= 20, String(decoding: flow.prefix(4), as: UTF8.self) == "FDST" {
                let end = u32(flow.startIndex + 16)
                if end > 0, end < text.count { text = Array(text[..<end]) }
            }
        }
        let bytes = Data(text)
        let html = utf8 ? String(decoding: bytes, as: UTF8.self) : String(data: bytes, encoding: .windowsCP1252) ?? String(decoding: bytes, as: UTF8.self)
        var draft = HTMLText.read(html, web: false)

        func picture(_ number: Int) -> Data? {
            let found = record(firstPicture + number)
            return found.count > 16 ? Data(found) : nil
        }
        for block in draft.blocks { if case .picture(let key) = block.kind, let n = Int(key) { draft.pictures[key] = picture(n - 1) } }

        draft.title = ""
        let nameAt = head + u32(head + 84), nameLength = u32(head + 88)
        if nameLength > 0, nameLength < 1000, nameAt + nameLength <= data.count { draft.title = word(data[nameAt..<nameAt + nameLength], utf8) }
        if u32(head + 128) & 0x40 != 0 {
            var at = head + 16 + length
            if at + 12 <= data.count, String(decoding: data[at..<at + 4], as: UTF8.self) == "EXTH" {
                let entries = u32(at + 8)
                at += 12
                for _ in 0..<min(entries, 1000) {
                    let kind = u32(at), size = u32(at + 4)
                    guard size >= 8, at + size <= data.count else { break }
                    let value = data[at + 8..<at + size]
                    if kind == 100 { draft.author += (draft.author.isEmpty ? "" : ", ") + word(value, utf8) }
                    if kind == 503 { draft.title = word(value, utf8) }
                    if kind == 201 { draft.cover = picture(u32(at + 8)).flatMap { BookMaker.jpeg($0) } }
                    at += size
                }
            }
        }
        return draft
    }

    private static func word(_ bytes: ArraySlice<UInt8>, _ utf8: Bool) -> String {
        let text = utf8 ? String(decoding: bytes, as: UTF8.self) : String(data: Data(bytes), encoding: .windowsCP1252) ?? ""
        return HTMLText.decode(text).trimmingCharacters(in: .whitespacesAndNewlines)
    }

    private static func unpack(_ piece: ArraySlice<UInt8>) -> [UInt8] {
        var out: [UInt8] = []
        out.reserveCapacity(4096)
        var at = piece.startIndex
        while at < piece.endIndex {
            let c = piece[at]
            at += 1
            switch c {
            case 1...8:
                let end = min(at + Int(c), piece.endIndex)
                out += piece[at..<end]
                at = end
            case 0, 9...0x7f: out.append(c)
            case 0xc0...0xff: out.append(32); out.append(c ^ 0x80)
            default:
                guard at < piece.endIndex else { return out }
                let pair = Int(c) << 8 | Int(piece[at])
                at += 1
                let back = (pair >> 3) & 0x7ff
                guard back > 0, back <= out.count else { continue }
                for _ in 0..<(pair & 7) + 3 { out.append(out[out.count - back]) }
            }
        }
        return out
    }
}
