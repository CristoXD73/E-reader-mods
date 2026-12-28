import SwiftUI
import WebKit
#if canImport(UIKit)
import UIKit
#elseif canImport(AppKit)
import AppKit
#endif

struct WebPane: View {
    let url: URL?
    let reloadToken: Int
    let page: String?
    var onFind: () -> Void
    var onPage: (String) -> Void
    var onBlank: () -> Void = {}

    var body: some View {
        WebViewRepresentable(url: url, reloadToken: reloadToken, page: page, onFind: onFind, onPage: onPage, onBlank: onBlank)
    }
}

#if os(iOS)
struct WebViewRepresentable: UIViewRepresentable {
    let url: URL?
    let reloadToken: Int
    let page: String?
    var onFind: () -> Void
    var onPage: (String) -> Void
    var onBlank: () -> Void

    func makeCoordinator() -> Coordinator { Coordinator(onFind: onFind, onPage: onPage, onBlank: onBlank) }
    func makeUIView(context: Context) -> WKWebView { makeWebView(context: context) }
    func updateUIView(_ view: WKWebView, context: Context) {
        context.coordinator.onFind = onFind
        context.coordinator.onPage = onPage
        context.coordinator.onBlank = onBlank
        context.coordinator.pageWanted = page
        load(view, context: context)
        showPage(view, context: context)
    }
}
#elseif os(macOS)
struct WebViewRepresentable: NSViewRepresentable {
    let url: URL?
    let reloadToken: Int
    let page: String?
    var onFind: () -> Void
    var onPage: (String) -> Void
    var onBlank: () -> Void

    func makeCoordinator() -> Coordinator { Coordinator(onFind: onFind, onPage: onPage, onBlank: onBlank) }
    func makeNSView(context: Context) -> WKWebView { makeWebView(context: context) }
    func updateNSView(_ view: WKWebView, context: Context) {
        context.coordinator.onFind = onFind
        context.coordinator.onPage = onPage
        context.coordinator.onBlank = onBlank
        context.coordinator.pageWanted = page
        load(view, context: context)
        showPage(view, context: context)
    }
}
#endif

extension WebViewRepresentable {
    func makeWebView(context: Context) -> WKWebView {
        let config = WKWebViewConfiguration()
        config.userContentController.add(context.coordinator, name: "app")
        config.defaultWebpagePreferences.allowsContentJavaScript = true
        let view = WKWebView(frame: CGRect(x: 0, y: 0, width: 390, height: 844), configuration: config)
        view.navigationDelegate = context.coordinator
        #if os(iOS)
        view.scrollView.contentInsetAdjustmentBehavior = .never
        view.isOpaque = true
        view.backgroundColor = .black
        view.scrollView.backgroundColor = .black
        #else
        view.setValue(false, forKey: "drawsBackground")
        #endif
        return view
    }

    func load(_ view: WKWebView, context: Context) {
        guard let url else { return }
        if context.coordinator.loaded != url || context.coordinator.reloadToken != reloadToken {
            context.coordinator.loaded = url
            context.coordinator.reloadToken = reloadToken
            context.coordinator.ready = false
            context.coordinator.checkedBlank = false
            view.load(URLRequest(url: url))
        }
    }

    func showPage(_ view: WKWebView, context: Context) {
        guard let page, context.coordinator.ready, context.coordinator.page != page else { return }
        context.coordinator.page = page
        view.evaluateJavaScript("window.xteinkShowPage && window.xteinkShowPage('\(page)')", completionHandler: nil)
    }

    final class Coordinator: NSObject, WKNavigationDelegate, WKScriptMessageHandler {
        var onFind: () -> Void
        var onPage: (String) -> Void
        var onBlank: () -> Void
        var loaded: URL?
        var reloadToken = -1
        var ready = false
        var page: String?
        var pageWanted: String?
        var checkedBlank = false

        init(onFind: @escaping () -> Void, onPage: @escaping (String) -> Void, onBlank: @escaping () -> Void) {
            self.onFind = onFind
            self.onPage = onPage
            self.onBlank = onBlank
        }

        func webView(_ webView: WKWebView, didFinish navigation: WKNavigation!) {
            ready = true
            if let page = pageWanted {
                self.page = page
                webView.evaluateJavaScript("window.xteinkShowPage && window.xteinkShowPage('\(page)')", completionHandler: nil)
            }
            checkPaint(webView)
        }

        func webView(_ webView: WKWebView, didFail navigation: WKNavigation!, withError error: Error) {
            DispatchQueue.main.async { self.onBlank() }
        }

        func webView(_ webView: WKWebView, didFailProvisionalNavigation navigation: WKNavigation!, withError error: Error) {
            DispatchQueue.main.async { self.onBlank() }
        }

        func webViewWebContentProcessDidTerminate(_ webView: WKWebView) {
            DispatchQueue.main.async { self.onBlank() }
        }

        func userContentController(_ userContentController: WKUserContentController, didReceive message: WKScriptMessage) {
            guard let body = message.body as? [String: Any] else { return }
            if body["go"] as? String == "find" {
                DispatchQueue.main.async { self.onFind() }
            }
            if let page = body["page"] as? String {
                DispatchQueue.main.async { self.onPage(page) }
            }
        }

        private func checkPaint(_ webView: WKWebView) {
            guard !checkedBlank else { return }
            checkedBlank = true
            DispatchQueue.main.asyncAfter(deadline: .now() + 0.9) { [weak self, weak webView] in
                guard let self, let webView else { return }
                webView.takeSnapshot(with: nil) { image, _ in
                    if Self.isBlank(image) {
                        self.onBlank()
                    }
                }
            }
        }

        private static func isBlank(_ image: Any?) -> Bool {
            #if os(iOS)
            guard let image = image as? UIImage, let cg = image.cgImage else { return true }
            #else
            guard let image = image as? NSImage, let cg = image.cgImage(forProposedRect: nil, context: nil, hints: nil) else { return true }
            #endif
            let width = min(cg.width, 24), height = min(cg.height, 24)
            guard width > 0, height > 0 else { return true }
            var pixels = [UInt8](repeating: 0, count: width * height * 4)
            guard let ctx = CGContext(data: &pixels, width: width, height: height, bitsPerComponent: 8, bytesPerRow: width * 4, space: CGColorSpaceCreateDeviceRGB(), bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue) else { return true }
            ctx.draw(cg, in: CGRect(x: 0, y: 0, width: width, height: height))
            var minV = 255, maxV = 0
            for i in stride(from: 0, to: pixels.count, by: 4) {
                let v = (Int(pixels[i]) + Int(pixels[i + 1]) + Int(pixels[i + 2])) / 3
                minV = min(minV, v)
                maxV = max(maxV, v)
            }
            return maxV - minV < 8
        }
    }
}
