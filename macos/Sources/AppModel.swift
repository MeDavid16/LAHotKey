import AppKit
import SwiftUI
import UserNotifications

enum SlotStatus: Equatable {
    case active, overriding, paused, off, noPassword, duplicate, taken

    var label: String {
        switch self {
        case .active: return "Active"
        case .overriding: return "Overriding – why?"
        case .paused: return "Paused"
        case .off: return "Off"
        case .noPassword: return "No password"
        case .duplicate: return "Duplicate – why?"
        case .taken: return "Key taken – why?"
        }
    }

    var pickerWord: String {
        switch self {
        case .active: return "ready"
        case .overriding: return "ready, overriding another app"
        case .paused: return "paused"
        case .off: return "off"
        case .noPassword: return "no password yet"
        case .duplicate: return "duplicate keys"
        case .taken: return "key taken"
        }
    }

    var isProblem: Bool { self == .taken || self == .duplicate }
    var isReady: Bool { self == .active || self == .overriding }
}

/// What a pop-up explanation sheet shows.
struct Explanation {
    let slot: Int
    let title: String
    let body: String
    let canRetry: Bool
}

/// The pop-up sheet shown over the main window (only one at a time).
enum ActiveSheet: Identifiable {
    case welcome, rename(Int), login(Int), keys(Int), explain(Explanation)

    var id: String {
        switch self {
        case .welcome: return "welcome"
        case .rename(let i): return "rename\(i)"
        case .login(let i): return "login\(i)"
        case .keys(let i): return "keys\(i)"
        case .explain(let e): return "explain\(e.slot)-\(e.title)"
        }
    }
}

/// App state. Used only from the main thread.
final class AppModel: ObservableObject {
    static let shared = AppModel()

    @Published private(set) var slots: [SlotConfig]
    @Published private(set) var settings: AppSettings
    @Published private(set) var status: [SlotStatus] = Array(repeating: .noPassword, count: Limits.slots)
    @Published private(set) var revealed: [Int: String] = [:]
    @Published private(set) var trusted = Typer.isTrusted
    @Published var selected: Int { didSet { selectedChanged() } }
    @Published var tryText = ""
    @Published var sheet: ActiveSheet?
    @Published var errorMessage: String?

    private var suspended = false
    private var typing = false
    private var lastTyped = Date.distantPast
    private var revealToken = 0
    private var trustTimer: Timer?

    private init() {
        let state = Store.load()
        slots = state.slots
        settings = state.settings
        selected = state.settings.selectedSlot
        HotkeyCenter.shared.onTrigger = { slot in Task { @MainActor in AppModel.shared.trigger(slot) } }
        PriorityTap.shared.onTrigger = { slot in Task { @MainActor in AppModel.shared.trigger(slot) } }
        applyHotkeys()
        watchTrust()
    }

    // MARK: - persistence

    private func save() { Store.save(SavedState(settings: settings, slots: slots)) }

    private func selectedChanged() {
        guard (0..<Limits.slots).contains(selected) else { selected = 0; return }
        revealed.removeAll()
        if settings.selectedSlot != selected {
            settings.selectedSlot = selected
            save()
        }
    }

    // MARK: - hotkeys

    /// Re-registers every hotkey and works out each one's status.
    func applyHotkeys() {
        HotkeyCenter.shared.unregisterAll()
        var newStatus = [SlotStatus](repeating: .off, count: Limits.slots)
        var overrides: [(Hotkey, Int)] = []
        let canOverride = settings.priorityMode && trusted
        for i in 0..<Limits.slots {
            let s = slots[i]
            if !s.enabled { newStatus[i] = .off; continue }
            if !s.hasPassword { newStatus[i] = .noPassword; continue }
            if (0..<i).contains(where: { slots[$0].enabled && slots[$0].hasPassword && slots[$0].hotkey == s.hotkey }) {
                newStatus[i] = .duplicate; continue
            }
            if !settings.hotkeysEnabled || suspended { newStatus[i] = .paused; continue }
            switch HotkeyCenter.shared.register(slot: i, hotkey: s.hotkey) {
            case .ok: newStatus[i] = .active
            case .taken, .failed:
                if canOverride { newStatus[i] = .overriding; overrides.append((s.hotkey, i)) } else { newStatus[i] = .taken }
            }
        }
        // The event tap runs only while some hotkey needs to override another app.
        PriorityTap.shared.setKeys(overrides)
        if overrides.isEmpty {
            PriorityTap.shared.stop()
        } else if !PriorityTap.shared.start() {
            for (_, i) in overrides { newStatus[i] = .taken }
            PriorityTap.shared.setKeys([])
        }
        status = newStatus
    }

    func setSuspended(_ value: Bool) {
        suspended = value
        applyHotkeys()
    }

    var readyCount: Int { status.filter(\.isReady).count }
    var anyPassword: Bool { slots.contains(where: \.hasPassword) }

    func pickerTitle(_ i: Int) -> String {
        "\(i + 1).  \(slots[i].name)   (\(slots[i].hotkey.symbols))  –  \(status[i].pickerWord)"
    }

    var statusLine: (text: String, color: Color) {
        let problems = status.filter(\.isProblem).count
        let overrides = status.filter { $0 == .overriding }.count
        if !trusted && anyPassword {
            return ("LAHotkey needs Accessibility permission to type. See the note above.", .orange)
        }
        if problems > 0 {
            return ("\(problems) hotkey\(problems == 1 ? "" : "s") can't be used. Pick \(problems == 1 ? "it" : "them") in the list below to see why.", .red)
        }
        if settings.hotkeysEnabled && readyCount == 0 && !anyPassword {
            return ("Get started: click “Set password…” below.", .accentColor)
        }
        if !settings.hotkeysEnabled { return ("All hotkeys are paused. Turn them back on at the top right.", .secondary) }
        if overrides > 0 { return ("\(readyCount) of \(Limits.slots) hotkeys ready (\(overrides) overriding another app).", .secondary) }
        return ("\(readyCount) of \(Limits.slots) hotkeys ready. Switch between them with the list (or ⌘1 to ⌘6).", .secondary)
    }

    // MARK: - typing

    func trigger(_ slot: Int) {
        guard (0..<Limits.slots).contains(slot), !typing, Date().timeIntervalSince(lastTyped) > 0.4 else { return }
        guard let password = Keychain.get(account: Keychain.passwordAccount(slot)) else { return }
        let username = slots[slot].hasUsername ? Keychain.get(account: Keychain.usernameAccount(slot)) : nil
        let s = slots[slot]

        // If LAHotkey itself is in front, show the result in the "Try it" box instead of typing into its controls.
        if NSApp.isActive {
            var text = ""
            if let username, !username.isEmpty { text += username + " [Tab] " }
            text += password
            if s.pressEnter { text += " [Enter]" }
            tryText += text
            return
        }
        guard trusted else {
            notify(title: "LAHotkey can't type yet", body: "Allow LAHotkey in System Settings > Privacy & Security > Accessibility.")
            Typer.requestTrust()
            return
        }
        typing = true
        Typer.type(username: username, password: password, pressEnter: s.pressEnter, startDelayMs: settings.startDelayMs,
                   charDelayMs: Int(lah_char_delay(Int32(settings.typingSpeed))), hotkeyKey: s.hotkey.key) { failure in
            Task { @MainActor in
                let model = AppModel.shared
                model.typing = false
                model.lastTyped = Date()
                switch failure {
                case .none:
                    if model.settings.showNotifications { model.notify(title: "LAHotkey", body: "Typed “\(s.name)” (\(s.hotkey.symbols)).") }
                case .some(.keysHeld): model.notify(title: "LAHotkey couldn't type", body: "Release the hotkey so the password can be typed.")
                case .some(.notAllowed): model.notify(title: "LAHotkey can't type yet", body: "Allow LAHotkey in Accessibility settings.")
                }
            }
        }
    }

    // MARK: - permission

    private func watchTrust() {
        trustTimer?.invalidate()
        trustTimer = Timer.scheduledTimer(withTimeInterval: 2, repeats: true) { _ in
            Task { @MainActor in
                let model = AppModel.shared
                let now = Typer.isTrusted
                if now != model.trusted {
                    model.trusted = now
                    model.applyHotkeys()
                }
            }
        }
        trustTimer?.tolerance = 1 // let macOS batch the wake-ups
    }

    // MARK: - editing

    func rename(_ i: Int, to name: String) {
        let trimmed = name.trimmingCharacters(in: .whitespaces)
        guard !trimmed.isEmpty else { return }
        slots[i].name = String(trimmed.prefix(Limits.nameMax))
        save()
    }

    /// Returns an error message, or nil on success.
    func setHotkey(_ i: Int, to hk: Hotkey) -> String? {
        if let err = hk.validationError { return err }
        if let other = (0..<Limits.slots).first(where: { $0 != i && slots[$0].hotkey == hk }) {
            return "Already used by “\(slots[other].name)”."
        }
        slots[i].hotkey = hk
        save()
        applyHotkeys()
        return nil
    }

    func resetHotkey(_ i: Int) {
        let def = Hotkey.defaultFor(slot: i)
        if let other = (0..<Limits.slots).first(where: { $0 != i && slots[$0].hotkey == def }) {
            slots[other].hotkey = slots[i].hotkey // swap so nothing is duplicated
        }
        slots[i].hotkey = def
        save()
        applyHotkeys()
    }

    /// Saves a login. An empty password keeps the current one. Returns an error message, or nil.
    func setLogin(_ i: Int, username: String, password: String) -> String? {
        let user = username.trimmingCharacters(in: .whitespaces)
        if password.isEmpty && !slots[i].hasPassword { return "Please enter a password." }
        if password.count > Limits.passwordMax { return "Password is too long (512 characters at most)." }
        if user.count > Limits.usernameMax { return "Username is too long." }
        if password.contains(where: { $0 == "\t" || $0.isNewline }) { return "Passwords can't contain tabs or line breaks." }
        if user.contains(where: { $0 == "\t" || $0.isNewline }) { return "Usernames can't contain tabs or line breaks." }
        if !password.isEmpty, !Keychain.set(password, account: Keychain.passwordAccount(i)) {
            return "The Keychain didn't allow saving the password."
        }
        guard Keychain.set(user.isEmpty ? nil : user, account: Keychain.usernameAccount(i)) else {
            return "The Keychain didn't allow saving the username."
        }
        slots[i].hasPassword = true
        slots[i].hasUsername = !user.isEmpty
        revealed[i] = nil
        save()
        applyHotkeys()
        if !trusted { Typer.requestTrust() }
        return nil
    }

    func currentUsername(_ i: Int) -> String {
        slots[i].hasUsername ? (Keychain.get(account: Keychain.usernameAccount(i)) ?? "") : ""
    }

    func removeLogin(_ i: Int) {
        Keychain.set(nil, account: Keychain.passwordAccount(i))
        Keychain.set(nil, account: Keychain.usernameAccount(i))
        slots[i].hasPassword = false
        slots[i].hasUsername = false
        revealed[i] = nil
        save()
        applyHotkeys()
    }

    func toggleReveal(_ i: Int) {
        if revealed[i] != nil { revealed[i] = nil; return }
        guard let pw = Keychain.get(account: Keychain.passwordAccount(i)) else { return }
        let user = slots[i].hasUsername ? Keychain.get(account: Keychain.usernameAccount(i)) : nil
        revealed[i] = (user.map { "\($0) ⇥ " } ?? "") + pw
        revealToken += 1
        let token = revealToken
        DispatchQueue.main.asyncAfter(deadline: .now() + 8) {
            let model = AppModel.shared
            if model.revealToken == token { model.revealed[i] = nil }
        }
    }

    func hideSecrets() {
        revealed.removeAll()
        tryText = ""
    }

    func setEnabled(_ i: Int, _ on: Bool) { slots[i].enabled = on; save(); applyHotkeys() }
    func setPressEnter(_ i: Int, _ on: Bool) { slots[i].pressEnter = on; save() }

    func setMaster(_ on: Bool) { settings.hotkeysEnabled = on; save(); applyHotkeys() }

    func updateSettings(_ change: (inout AppSettings) -> Void) {
        let before = settings
        change(&settings)
        if before.launchAtLogin != settings.launchAtLogin, let err = LoginItem.set(settings.launchAtLogin) {
            settings.launchAtLogin = before.launchAtLogin
            errorMessage = err
        }
        if settings.priorityMode && !before.priorityMode && !trusted { Typer.requestTrust() }
        if settings.showNotifications && !before.showNotifications {
            UNUserNotificationCenter.current().requestAuthorization(options: [.alert]) { _, _ in }
        }
        save()
        applyHotkeys()
    }

    func acceptDisclaimer() {
        settings.disclaimerAccepted = true
        save()
    }

    func resetAllHotkeys() {
        for i in 0..<Limits.slots { slots[i].hotkey = Hotkey.defaultFor(slot: i) }
        save()
        applyHotkeys()
    }

    func deleteAll() {
        Keychain.deleteAll()
        let accepted = settings.disclaimerAccepted
        if settings.launchAtLogin { _ = LoginItem.set(false) }
        slots = (0..<Limits.slots).map(SlotConfig.defaults)
        settings = AppSettings()
        settings.disclaimerAccepted = accepted
        selected = 0
        revealed.removeAll()
        save()
        applyHotkeys()
    }

    // MARK: - explanations

    func explain(_ i: Int) {
        let running = NSWorkspace.shared.runningApplications.compactMap(\.bundleIdentifier)
        let hk = slots[i].hotkey
        switch status[i] {
        case .taken:
            sheet = .explain(Explanation(slot: i, title: "\(hk.words) is already in use",
                                      body: Explainer.explain(hk, runningBundleIDs: running, overriding: false), canRetry: true))
        case .overriding:
            sheet = .explain(Explanation(slot: i, title: "\(hk.words) works, and is overriding another app",
                                      body: Explainer.explain(hk, runningBundleIDs: running, overriding: true), canRetry: false))
        case .duplicate:
            let other = (0..<i).first(where: { slots[$0].hotkey == hk }).map { slots[$0].name } ?? "Another hotkey"
            sheet = .explain(Explanation(slot: i, title: "Two hotkeys use the same keys",
                                      body: "“\(other)” and “\(slots[i].name)” both use \(hk.words), so only the first one works. Give one of them different keys.",
                                      canRetry: false))
        default:
            break
        }
    }

    /// Opens the explanation if hotkey `i` turned out to be taken (after another sheet has closed).
    func explainIfTaken(_ i: Int) {
        DispatchQueue.main.asyncAfter(deadline: .now() + 0.35) {
            let model = AppModel.shared
            if model.status[i] == .taken && model.sheet == nil { model.explain(i) }
        }
    }

    /// Clicking a hotkey's status label does the most helpful thing for that status.
    func statusClicked(_ i: Int) {
        switch status[i] {
        case .taken, .overriding, .duplicate: explain(i)
        case .noPassword: sheet = .login(i)
        case .off: setEnabled(i, true)
        case .paused: setMaster(true)
        case .active: break
        }
    }

    func retry(_ i: Int) {
        applyHotkeys()
        if status[i] == .taken { explain(i) } else { notify(title: "LAHotkey", body: "The hotkey is free now and ready to use.") }
    }

    // MARK: - notifications

    func notify(title: String, body: String) {
        let content = UNMutableNotificationContent()
        content.title = title
        content.body = body
        let request = UNNotificationRequest(identifier: UUID().uuidString, content: content, trigger: nil)
        UNUserNotificationCenter.current().add(request) { _ in }
    }
}
