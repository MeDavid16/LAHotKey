import AppKit
import Carbon

/// Types text into the frontmost app by posting keyboard events (needs Accessibility permission).
/// Each character is sent as Unicode, so it's typed exactly on any keyboard layout.
enum Typer {
    /// Marks LAHotkey's own events so the priority tap ignores them.
    static let marker: Int64 = 0x4C41_484B

    static var isTrusted: Bool { AXIsProcessTrusted() }

    /// Shows macOS's "allow LAHotkey to control your computer" prompt (once per app version).
    static func requestTrust() {
        let key = kAXTrustedCheckOptionPrompt.takeUnretainedValue() as String
        _ = AXIsProcessTrustedWithOptions([key: true] as CFDictionary)
    }

    static func openAccessibilitySettings() {
        if let url = URL(string: "x-apple.systempreferences:com.apple.preference.security?Privacy_Accessibility") {
            NSWorkspace.shared.open(url)
        }
    }

    enum Failure: Error { case keysHeld, notAllowed }

    /// Types `username`, Tab, `password`, then optionally Enter. Calls `done` on the main thread.
    static func type(username: String?, password: String, pressEnter: Bool, startDelayMs: Int, charDelayMs: Int,
                     hotkeyKey: UInt32, done: @escaping (Failure?) -> Void) {
        DispatchQueue.global(qos: .userInitiated).async {
            let result = typeNow(username: username, password: password, pressEnter: pressEnter,
                                 startDelayMs: startDelayMs, charDelayMs: charDelayMs, hotkeyKey: hotkeyKey)
            DispatchQueue.main.async { done(result) }
        }
    }

    private static func typeNow(username: String?, password: String, pressEnter: Bool, startDelayMs: Int, charDelayMs: Int,
                                hotkeyKey: UInt32) -> Failure? {
        guard isTrusted else { return .notAllowed }
        // Wait until the hotkey is released, or typed letters would become shortcuts.
        let held: CGEventFlags = [.maskCommand, .maskShift, .maskAlternate, .maskControl]
        let deadline = Date().addingTimeInterval(4)
        while !CGEventSource.flagsState(.combinedSessionState).intersection(held).isEmpty ||
                CGEventSource.keyState(.combinedSessionState, key: CGKeyCode(hotkeyKey)) {
            if Date() > deadline { return .keysHeld }
            usleep(10_000)
        }
        if startDelayMs > 0 { usleep(useconds_t(startDelayMs * 1000)) }

        let source = CGEventSource(stateID: .hidSystemState)
        func post(_ event: CGEvent?) {
            guard let event else { return }
            event.flags = []
            event.setIntegerValueField(.eventSourceUserData, value: marker)
            event.post(tap: .cghidEventTap)
        }
        func typeText(_ text: String) {
            for ch in text where ch != "\r" && ch != "\n" && ch != "\t" {
                var units = Array(String(ch).utf16)
                let down = CGEvent(keyboardEventSource: source, virtualKey: 0, keyDown: true)
                down?.keyboardSetUnicodeString(stringLength: units.count, unicodeString: &units)
                let up = CGEvent(keyboardEventSource: source, virtualKey: 0, keyDown: false)
                up?.keyboardSetUnicodeString(stringLength: units.count, unicodeString: &units)
                post(down)
                post(up)
                usleep(useconds_t(max(charDelayMs, 1) * 1000))
            }
        }
        func press(_ key: Int) {
            post(CGEvent(keyboardEventSource: source, virtualKey: CGKeyCode(key), keyDown: true))
            post(CGEvent(keyboardEventSource: source, virtualKey: CGKeyCode(key), keyDown: false))
            usleep(useconds_t(max(charDelayMs, 5) * 1000))
        }
        if let username, !username.isEmpty {
            typeText(username)
            press(kVK_Tab)
        }
        typeText(password)
        if pressEnter { press(kVK_Return) }
        return nil
    }
}
