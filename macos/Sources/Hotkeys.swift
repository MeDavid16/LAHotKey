import AppKit
import Carbon

/// Registers system-wide hotkeys with the Carbon hot-key API.
/// These work without any permission and keep working while a password field has Secure Input on.
final class HotkeyCenter {
    static let shared = HotkeyCenter()
    var onTrigger: ((Int) -> Void)?
    private var refs: [Int: EventHotKeyRef] = [:]
    private var handlerInstalled = false
    private static let signature: OSType = 0x4C41_484B // 'LAHK'

    private func installHandler() {
        guard !handlerInstalled else { return }
        var spec = EventTypeSpec(eventClass: OSType(kEventClassKeyboard), eventKind: UInt32(kEventHotKeyPressed))
        InstallEventHandler(GetApplicationEventTarget(), { (_, event, _) -> OSStatus in
            var id = EventHotKeyID()
            let status = GetEventParameter(event, EventParamName(kEventParamDirectObject), EventParamType(typeEventHotKeyID),
                                           nil, MemoryLayout<EventHotKeyID>.size, nil, &id)
            if status == noErr {
                let slot = Int(id.id)
                DispatchQueue.main.async { HotkeyCenter.shared.onTrigger?(slot) }
            }
            return noErr
        }, 1, &spec, nil, nil)
        handlerInstalled = true
    }

    private static func carbonModifiers(_ mods: UInt32) -> UInt32 {
        var m: UInt32 = 0
        if mods & Hotkey.control != 0 { m |= UInt32(controlKey) }
        if mods & Hotkey.option != 0 { m |= UInt32(optionKey) }
        if mods & Hotkey.shift != 0 { m |= UInt32(shiftKey) }
        if mods & Hotkey.command != 0 { m |= UInt32(cmdKey) }
        return m
    }

    enum Result { case ok, taken, failed }

    func register(slot: Int, hotkey: Hotkey) -> Result {
        installHandler()
        var ref: EventHotKeyRef?
        let id = EventHotKeyID(signature: HotkeyCenter.signature, id: UInt32(slot))
        let status = RegisterEventHotKey(hotkey.key, HotkeyCenter.carbonModifiers(hotkey.mods), id,
                                         GetApplicationEventTarget(), 0, &ref)
        if status == noErr, let ref {
            refs[slot] = ref
            return .ok
        }
        return status == OSStatus(eventHotKeyExistsErr) ? .taken : .failed
    }

    func unregisterAll() {
        for ref in refs.values { UnregisterEventHotKey(ref) }
        refs.removeAll()
    }
}

/// Priority mode: a keyboard event tap that catches hotkeys another app has already registered.
/// Needs Accessibility permission. Note: macOS doesn't deliver keys to event taps while a
/// password field has Secure Input on, so overridden hotkeys may not fire there.
final class PriorityTap {
    static let shared = PriorityTap()
    var onTrigger: ((Int) -> Void)?
    private(set) var keys: [(Hotkey, Int)] = []
    private var tap: CFMachPort?
    private var source: CFRunLoopSource?
    private var swallowed = Set<Int64>()

    var isRunning: Bool { tap != nil }

    func setKeys(_ newKeys: [(Hotkey, Int)]) { keys = newKeys }

    func start() -> Bool {
        if tap != nil { return true }
        let mask = (1 << CGEventType.keyDown.rawValue) | (1 << CGEventType.keyUp.rawValue)
        guard let newTap = CGEvent.tapCreate(tap: .cgSessionEventTap, place: .headInsertEventTap, options: .defaultTap,
                                             eventsOfInterest: CGEventMask(mask),
                                             callback: { _, type, event, _ in PriorityTap.shared.handle(type: type, event: event) },
                                             userInfo: nil) else { return false }
        tap = newTap
        source = CFMachPortCreateRunLoopSource(kCFAllocatorDefault, newTap, 0)
        CFRunLoopAddSource(CFRunLoopGetMain(), source, .commonModes)
        CGEvent.tapEnable(tap: newTap, enable: true)
        return true
    }

    func stop() {
        if let tap { CGEvent.tapEnable(tap: tap, enable: false) }
        if let source { CFRunLoopRemoveSource(CFRunLoopGetMain(), source, .commonModes) }
        if let tap { CFMachPortInvalidate(tap) }
        tap = nil
        source = nil
        swallowed.removeAll()
    }

    private static func modifiers(_ flags: CGEventFlags) -> UInt32 {
        var m: UInt32 = 0
        if flags.contains(.maskControl) { m |= Hotkey.control }
        if flags.contains(.maskAlternate) { m |= Hotkey.option }
        if flags.contains(.maskShift) { m |= Hotkey.shift }
        if flags.contains(.maskCommand) { m |= Hotkey.command }
        return m
    }

    /// Runs on the main thread for every key press, so it stays tiny.
    fileprivate func handle(type: CGEventType, event: CGEvent) -> Unmanaged<CGEvent>? {
        if type == .tapDisabledByTimeout || type == .tapDisabledByUserInput {
            if let tap { CGEvent.tapEnable(tap: tap, enable: true) }
            return Unmanaged.passUnretained(event)
        }
        if event.getIntegerValueField(.eventSourceUserData) == Typer.marker { return Unmanaged.passUnretained(event) }
        let code = event.getIntegerValueField(.keyboardEventKeycode)
        if type == .keyUp {
            return swallowed.remove(code) != nil ? nil : Unmanaged.passUnretained(event)
        }
        if swallowed.contains(code) { return nil } // key held down: swallow repeats
        let mods = PriorityTap.modifiers(event.flags)
        for (hotkey, slot) in keys where Int64(hotkey.key) == code && hotkey.mods == mods {
            swallowed.insert(code)
            DispatchQueue.main.async { PriorityTap.shared.onTrigger?(slot) }
            return nil // the other app never sees it
        }
        return Unmanaged.passUnretained(event)
    }
}
