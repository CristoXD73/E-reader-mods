import Foundation
import Network

struct HTTPRequest {
    var method: String
    var path: String
    var query: [String: String]
    var queryString: String
    var headers: [String: String]
    var body: Data
}

struct HTTPResponse {
    var status: Int
    var headers: [String: String]
    var body: Data

    static func json(_ value: Any, status: Int = 200) -> HTTPResponse {
        let data = (try? JSONSerialization.data(withJSONObject: value, options: [])) ?? Data("{}".utf8)
        return HTTPResponse(status: status, headers: ["Content-Type": "application/json; charset=utf-8"], body: data)
    }

    static func text(_ text: String, status: Int = 200, type: String = "text/plain; charset=utf-8") -> HTTPResponse {
        HTTPResponse(status: status, headers: ["Content-Type": type], body: Data(text.utf8))
    }

    static func data(_ data: Data, type: String, status: Int = 200, cache: String = "no-store") -> HTTPResponse {
        HTTPResponse(status: status, headers: ["Content-Type": type, "Cache-Control": cache], body: data)
    }

    static func missing() -> HTTPResponse {
        .text("Not found", status: 404)
    }
}

final class LocalHTTPServer {
    let name: String
    private let queue: DispatchQueue
    private var listener: NWListener?
    var handler: ((HTTPRequest) -> HTTPResponse)?
    private(set) var port: UInt16 = 0

    init(name: String) {
        self.name = name
        self.queue = DispatchQueue(label: "xteink.http.\(name)")
    }

    func start(preferred: UInt16) throws {
        let params = NWParameters.tcp
        params.allowLocalEndpointReuse = true
        params.requiredInterfaceType = .loopback
        guard let nwPort = NWEndpoint.Port(rawValue: preferred) else {
            throw NSError(domain: "Xteink", code: 1, userInfo: [NSLocalizedDescriptionKey: "Bad port"])
        }
        let listener = try NWListener(using: params, on: nwPort)
        listener.newConnectionHandler = { [weak self] connection in
            self?.accept(connection)
        }
        listener.start(queue: queue)
        self.listener = listener
        self.port = preferred
    }

    private func accept(_ connection: NWConnection) {
        connection.start(queue: queue)
        receive(connection, buffer: Data())
    }

    private func receive(_ connection: NWConnection, buffer: Data) {
        connection.receive(minimumIncompleteLength: 1, maximumLength: 64 * 1024) { [weak self] data, _, isComplete, error in
            guard let self else { return }
            var next = buffer
            if let data { next.append(data) }
            if let request = Self.parse(next) {
                DispatchQueue.global(qos: .userInitiated).async { self.send(self.handler?(request) ?? .missing(), on: connection) }
                return
            }
            if error != nil || isComplete || next.count > 90 << 20 {
                connection.cancel()
                return
            }
            self.receive(connection, buffer: next)
        }
    }

    private func send(_ response: HTTPResponse, on connection: NWConnection) {
        var header = "HTTP/1.1 \(response.status) \(Self.reason(response.status))\r\n"
        var headers = response.headers
        headers["Content-Length"] = String(response.body.count)
        headers["Connection"] = "close"
        headers["Referrer-Policy"] = "no-referrer"
        headers["X-Content-Type-Options"] = "nosniff"
        if headers["Cache-Control"] == nil { headers["Cache-Control"] = "no-store" }
        for (key, value) in headers {
            header += "\(key): \(value)\r\n"
        }
        header += "\r\n"
        var payload = Data(header.utf8)
        payload.append(response.body)
        connection.send(content: payload, completion: .contentProcessed { _ in
            connection.cancel()
        })
    }

    private static func parse(_ data: Data) -> HTTPRequest? {
        guard let range = data.range(of: Data("\r\n\r\n".utf8)) else { return nil }
        let head = data.subdata(in: data.startIndex..<range.lowerBound)
        guard let text = String(data: head, encoding: .utf8) else { return nil }
        let lines = text.split(separator: "\r\n", omittingEmptySubsequences: false)
        guard let first = lines.first else { return nil }
        let parts = first.split(separator: " ")
        guard parts.count >= 2 else { return nil }
        var headers: [String: String] = [:]
        for line in lines.dropFirst() {
            guard let colon = line.firstIndex(of: ":") else { continue }
            let key = line[..<colon].trimmingCharacters(in: .whitespaces).lowercased()
            let value = line[line.index(after: colon)...].trimmingCharacters(in: .whitespaces)
            headers[key] = value
        }
        let length = Int(headers["content-length"] ?? "0") ?? 0
        let bodyStart = range.upperBound
        let available = data.count - bodyStart
        if available < length { return nil }
        let body = length > 0 ? data.subdata(in: bodyStart..<(bodyStart + length)) : Data()
        let rawPath = String(parts[1])
        let split = rawPath.split(separator: "?", maxSplits: 1, omittingEmptySubsequences: false)
        let path = String(split[0]).removingPercentEncoding ?? String(split[0])
        let queryString = split.count > 1 ? String(split[1]) : ""
        return HTTPRequest(
            method: String(parts[0]),
            path: path,
            query: Self.queryItems(queryString),
            queryString: queryString,
            headers: headers,
            body: body
        )
    }

    private static func queryItems(_ query: String) -> [String: String] {
        var items: [String: String] = [:]
        for pair in query.split(separator: "&") {
            let bits = pair.split(separator: "=", maxSplits: 1, omittingEmptySubsequences: false)
            let key = String(bits[0]).removingPercentEncoding ?? String(bits[0])
            let value = bits.count > 1 ? (String(bits[1]).removingPercentEncoding ?? String(bits[1])) : ""
            items[key] = value
        }
        return items
    }

    private static func reason(_ status: Int) -> String {
        switch status {
        case 200: return "OK"
        case 400: return "Bad Request"
        case 401: return "Unauthorized"
        case 403: return "Forbidden"
        case 404: return "Not Found"
        case 413: return "Payload Too Large"
        case 422: return "Unprocessable Entity"
        case 502: return "Bad Gateway"
        default: return "OK"
        }
    }
}

enum Mime {
    static func type(for name: String) -> String {
        switch (name as NSString).pathExtension.lowercased() {
        case "html": return "text/html; charset=utf-8"
        case "js", "mjs": return "text/javascript; charset=utf-8"
        case "css": return "text/css; charset=utf-8"
        case "json": return "application/json"
        case "png": return "image/png"
        case "jpg", "jpeg": return "image/jpeg"
        case "gif": return "image/gif"
        case "svg": return "image/svg+xml"
        case "ttf": return "font/ttf"
        case "otf": return "font/otf"
        case "webmanifest": return "application/manifest+json"
        case "txt": return "text/plain; charset=utf-8"
        default: return "application/octet-stream"
        }
    }
}
