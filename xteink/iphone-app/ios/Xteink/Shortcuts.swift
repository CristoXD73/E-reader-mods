import AppIntents
import Foundation

/// For the Shortcuts app, and with it the share sheet of every other app.
struct SendLinkIntent: AppIntent {
    static let title: LocalizedStringResource = "Send Link to Xteink"
    static let description = IntentDescription("Turns a web page into a book, or takes the book behind a link, and sends it to the reader.")
    static let openAppWhenRun = true

    @Parameter(title: "Link") var link: URL

    @MainActor func perform() async throws -> some IntentResult {
        let address = link.absoluteString
        AppModel.shared.take(link.host ?? "The page") { [try Article.fetch(address)] }
        return .result()
    }
}

struct SendTextIntent: AppIntent {
    static let title: LocalizedStringResource = "Send Text to Xteink"
    static let description = IntentDescription("Makes a book out of text and sends it to the reader.")
    static let openAppWhenRun = true

    @Parameter(title: "Text", inputOptions: String.IntentInputOptions(multiline: true)) var text: String

    @MainActor func perform() async throws -> some IntentResult {
        AppModel.shared.take(text: text)
        return .result()
    }
}
