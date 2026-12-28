import Foundation
import Security

enum KeychainStore {
    private static let service = "app.xteink.companion"

    static func save(_ account: String, data: Data) {
        let query: [String: Any] = [
            kSecClass as String: kSecClassGenericPassword,
            kSecAttrService as String: service,
            kSecAttrAccount as String: account
        ]
        SecItemDelete(query as CFDictionary)
        guard !data.isEmpty else { return }
        var add = query
        add[kSecValueData as String] = data
        add[kSecAttrAccessible as String] = kSecAttrAccessibleAfterFirstUnlockThisDeviceOnly
        SecItemAdd(add as CFDictionary, nil)
    }

    static func load(_ account: String) -> Data {
        let query: [String: Any] = [
            kSecClass as String: kSecClassGenericPassword,
            kSecAttrService as String: service,
            kSecAttrAccount as String: account,
            kSecReturnData as String: true,
            kSecMatchLimit as String: kSecMatchLimitOne
        ]
        var item: CFTypeRef?
        let status = SecItemCopyMatching(query as CFDictionary, &item)
        guard status == errSecSuccess, let data = item as? Data else { return Data() }
        return data
    }

    static func saveText(_ account: String, _ text: String) {
        save(account, data: Data(text.utf8))
    }

    static func loadText(_ account: String) -> String {
        String(data: load(account), encoding: .utf8) ?? ""
    }

    static let linkKeyAccount = "reader-link-key"
    static let findPrivateAccount = "findmy-private-key"
    static let findPublicAccount = "findmy-public-key"
}
