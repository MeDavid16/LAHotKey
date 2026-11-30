import Foundation

/// A global hotkey: a macOS virtual key code plus modifier bits (see core/lah_core.h).
struct Hotkey: Codable, Equatable, Hashable {
    var key: UInt32
    var mods: UInt32

    static let control: UInt32 = 1
    static let option: UInt32 = 2
    static let shift: UInt32 = 4
    static let command: UInt32 = 8

    static func defaultFor(slot: Int) -> Hotkey {
        let all = withUnsafeBytes(of: LAH_DEFAULT_HOTKEYS) { raw in Array(raw.bindMemory(to: LahHotkey.self)) }
        let d = all[max(0, min(slot, all.count - 1))]
        return Hotkey(key: UInt32(d.key), mods: UInt32(d.mods))
    }

    var c: LahHotkey { LahHotkey(mods: mods, key: key) }

    /// "⌃⌥F12"
    var symbols: String { format(style: 0) }
    /// "Control + Option + F12"
    var words: String { format(style: 1) }

    /// Separate keycap labels, e.g. ["⌃ Control", "⌥ Option", "F12"].
    var keycaps: [String] {
        var caps: [String] = []
        if mods & Hotkey.control != 0 { caps.append("⌃ Control") }
        if mods & Hotkey.option != 0 { caps.append("⌥ Option") }
        if mods & Hotkey.shift != 0 { caps.append("⇧ Shift") }
        if mods & Hotkey.command != 0 { caps.append("⌘ Command") }
        if let name = lah_key_name(key) { caps.append(String(cString: name)) } else { caps.append("Not set") }
        return caps
    }

    var validationError: String? { lah_validate(c).map { String(cString: $0) } }
    var systemWarning: String? { lah_system_warning(c).map { String(cString: $0) } }
    var isFunctionKey: Bool { lah_is_function_key(key) != 0 }

    private func format(style: Int32) -> String {
        let size = 128
        var buf = [CChar](repeating: 0, count: size)
        _ = lah_format(c, &buf, size, style)
        return String(cString: buf)
    }
}

enum Explainer {
    /// Plain-language explanation of a taken (or overridden) hotkey, using the apps running now.
    static func explain(_ hk: Hotkey, runningBundleIDs: [String], overriding: Bool) -> String {
        let cStrings = runningBundleIDs.map { strdup($0) }
        defer { cStrings.forEach { free($0) } }
        let pointers: [UnsafePointer<CChar>?] = cStrings.map { $0.map { UnsafePointer($0) } }
        let size = 8192
        var buf = [CChar](repeating: 0, count: size)
        let count = Int32(pointers.count)
        let hotkey = hk.c
        let mode: Int32 = overriding ? 1 : 0
        pointers.withUnsafeBufferPointer { ptrs in
            buf.withUnsafeMutableBufferPointer { out in
                _ = lah_explain(hotkey, ptrs.baseAddress, count, mode, out.baseAddress, size)
            }
        }
        return String(cString: buf)
    }
}

enum Limits {
    static let slots = Int(LAH_SLOTS)
    static let nameMax = Int(LAH_NAME_MAX)
    static let passwordMax = Int(LAH_PASSWORD_MAX)
    static let usernameMax = Int(LAH_USERNAME_MAX)
}
