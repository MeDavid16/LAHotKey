import Foundation
import Security
import ServiceManagement

struct SlotConfig: Codable, Equatable {
    var name: String
    var hotkey: Hotkey
    var enabled = true
    var pressEnter = false
    var hasPassword = false
    var hasUsername = false

    static func defaults(_ slot: Int) -> SlotConfig {
        SlotConfig(name: "Password \(slot + 1)", hotkey: Hotkey.defaultFor(slot: slot))
    }
}

struct AppSettings: Codable, Equatable {
    var hotkeysEnabled = true
    var priorityMode = true
    var typingSpeed = 1          // 0 instant, 1 fast, 2 careful
    var startDelayMs = 100
    var launchAtLogin = false
    var keepRunningInMenuBar = true
    var showNotifications = false
    var disclaimerAccepted = false
    var selectedSlot = 0
}

struct SavedState: Codable {
    var settings = AppSettings()
    var slots: [SlotConfig] = (0..<Limits.slots).map(SlotConfig.defaults)
}

/// Settings live in UserDefaults; passwords and usernames live in the macOS Keychain.
enum Store {
    private static let key = "LAHotkey.state.v1"

    static func load() -> SavedState {
        guard let data = UserDefaults.standard.data(forKey: key),
              var state = try? JSONDecoder().decode(SavedState.self, from: data) else { return SavedState() }
        // Repair anything missing or invalid so a damaged file never breaks the app.
        if state.slots.count != Limits.slots {
            state.slots = (0..<Limits.slots).map { $0 < state.slots.count ? state.slots[$0] : SlotConfig.defaults($0) }
        }
        for i in 0..<Limits.slots {
            if state.slots[i].hotkey.validationError != nil { state.slots[i].hotkey = Hotkey.defaultFor(slot: i) }
            let trimmed = state.slots[i].name.trimmingCharacters(in: .whitespaces)
            state.slots[i].name = trimmed.isEmpty ? "Password \(i + 1)" : String(trimmed.prefix(Limits.nameMax))
            // The Keychain is the source of truth for what is saved.
            state.slots[i].hasPassword = Keychain.get(account: Keychain.passwordAccount(i)) != nil
            state.slots[i].hasUsername = Keychain.get(account: Keychain.usernameAccount(i)) != nil
        }
        state.settings.typingSpeed = min(max(state.settings.typingSpeed, 0), 2)
        state.settings.startDelayMs = min(max(state.settings.startDelayMs, 0), 5000)
        state.settings.selectedSlot = min(max(state.settings.selectedSlot, 0), Limits.slots - 1)
        return state
    }

    static func save(_ state: SavedState) {
        if let data = try? JSONEncoder().encode(state) { UserDefaults.standard.set(data, forKey: key) }
    }

    static func eraseSettings() { UserDefaults.standard.removeObject(forKey: key) }
}

/// Minimal Keychain wrapper (generic passwords, this Mac only, available after first unlock).
enum Keychain {
    static let service = "com.davidwu.LAHotkey"
    static func passwordAccount(_ slot: Int) -> String { "hotkey\(slot + 1).password" }
    static func usernameAccount(_ slot: Int) -> String { "hotkey\(slot + 1).username" }

    private static func query(_ account: String) -> [String: Any] {
        [kSecClass as String: kSecClassGenericPassword,
         kSecAttrService as String: service,
         kSecAttrAccount as String: account]
    }

    @discardableResult
    static func set(_ value: String?, account: String) -> Bool {
        guard let value, !value.isEmpty else {
            let status = SecItemDelete(query(account) as CFDictionary)
            return status == errSecSuccess || status == errSecItemNotFound
        }
        let data = Data(value.utf8)
        let update: [String: Any] = [kSecValueData as String: data]
        var status = SecItemUpdate(query(account) as CFDictionary, update as CFDictionary)
        if status == errSecItemNotFound {
            var add = query(account)
            add[kSecValueData as String] = data
            add[kSecAttrAccessible as String] = kSecAttrAccessibleAfterFirstUnlockThisDeviceOnly
            add[kSecAttrLabel as String] = "LAHotkey"
            status = SecItemAdd(add as CFDictionary, nil)
        }
        return status == errSecSuccess
    }

    static func get(account: String) -> String? {
        var q = query(account)
        q[kSecReturnData as String] = true
        q[kSecMatchLimit as String] = kSecMatchLimitOne
        var result: AnyObject?
        guard SecItemCopyMatching(q as CFDictionary, &result) == errSecSuccess, let data = result as? Data else { return nil }
        return String(data: data, encoding: .utf8)
    }

    static func deleteAll() {
        let q: [String: Any] = [kSecClass as String: kSecClassGenericPassword, kSecAttrService as String: service]
        SecItemDelete(q as CFDictionary)
    }
}

enum LoginItem {
    /// Turns "Open at login" on or off. Returns an error message, or nil on success.
    static func set(_ enabled: Bool) -> String? {
        do {
            if enabled {
                if SMAppService.mainApp.status != .enabled { try SMAppService.mainApp.register() }
            } else if SMAppService.mainApp.status == .enabled {
                try SMAppService.mainApp.unregister()
            }
            return nil
        } catch {
            return "macOS didn't allow changing “Open at login”: \(error.localizedDescription)"
        }
    }
}
