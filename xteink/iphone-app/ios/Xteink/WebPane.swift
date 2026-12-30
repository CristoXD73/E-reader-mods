import SwiftUI
import WebKit

/// One of the app's own pages. It comes from the app itself, at 127.0.0.1, and may go nowhere else.
struct WebPane {
    let url: URL?
    var said: ([String: Any]) -> Void = { _ in }

    func makeCoordinator() -> Coordinator { Coordinator(said) }

    private func make(_ coordinator: Coordinator) -> WKWebView {
        let config = WKWebViewConfiguration()
        config.userContentController.add(coordinator, name: "app")
        let view = WKWebView(frame: CGRect(x: 0, y: 0, width: 390, height: 844), configuration: config)
        view.navigationDelegate = coordinator
        #if os(iOS)
        view.scrollView.contentInsetAdjustmentBehavior = .never
        view.scrollView.keyboardDismissMode = .interactive
        view.isOpaque = false
        view.backgroundColor = UIColor(Look.ink)
        view.scrollView.backgroundColor = UIColor(Look.ink)
        #else
        view.setValue(false, forKey: "drawsBackground")
        #endif
        return view
    }

    private func load(_ view: WKWebView, _ coordinator: Coordinator) {
        coordinator.said = said
        guard let url, coordinator.loaded != url else { return }
        coordinator.loaded = url
        view.load(URLRequest(url: url))
    }

    final class Coordinator: NSObject, WKNavigationDelegate, WKScriptMessageHandler {
        var said: ([String: Any]) -> Void
        var loaded: URL?

        init(_ said: @escaping ([String: Any]) -> Void) { self.said = said }

        func webView(_ webView: WKWebView, decidePolicyFor action: WKNavigationAction, decisionHandler: @escaping (WKNavigationActionPolicy) -> Void) {
            decisionHandler(action.request.url?.host == "127.0.0.1" || action.request.url?.scheme == "about" ? .allow : .cancel)
        }

        /// iOS may end a page that was not looked at for a while.
        func webViewWebContentProcessDidTerminate(_ webView: WKWebView) { webView.reload() }

        func userContentController(_ controller: WKUserContentController, didReceive message: WKScriptMessage) {
            if let body = message.body as? [String: Any] { said(body) }
        }
    }
}

#if os(iOS)
extension WebPane: UIViewRepresentable {
    func makeUIView(context: Context) -> WKWebView { make(context.coordinator) }
    func updateUIView(_ view: WKWebView, context: Context) { load(view, context.coordinator) }
    static func dismantleUIView(_ view: WKWebView, coordinator: Coordinator) { view.configuration.userContentController.removeAllScriptMessageHandlers() }
}
#else
extension WebPane: NSViewRepresentable {
    func makeNSView(context: Context) -> WKWebView { make(context.coordinator) }
    func updateNSView(_ view: WKWebView, context: Context) { load(view, context.coordinator) }
    static func dismantleNSView(_ view: WKWebView, coordinator: Coordinator) { view.configuration.userContentController.removeAllScriptMessageHandlers() }
}
#endif
