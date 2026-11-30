import AppKit
import SwiftUI

// MARK: - colours

enum Palette {
    /// Light blue in Light Mode, deep navy in Dark Mode.
    static let background = Color(nsColor: NSColor(name: nil) { appearance in
        appearance.bestMatch(from: [.darkAqua, .aqua]) == .darkAqua
            ? NSColor(srgbRed: 0.10, green: 0.14, blue: 0.21, alpha: 1)
            : NSColor(srgbRed: 0.894, green: 0.937, blue: 0.984, alpha: 1)
    })
    static let card = Color(nsColor: .controlBackgroundColor)
    static let border = Color(nsColor: .separatorColor)

    static func statusColor(_ s: SlotStatus) -> Color {
        switch s {
        case .active: return .green
        case .overriding: return .blue
        case .paused, .off: return .secondary
        case .noPassword: return .orange
        case .duplicate, .taken: return .red
        }
    }
}

// MARK: - main window

struct ContentView: View {
    @EnvironmentObject var model: AppModel
    @Environment(\.openWindow) private var openWindow

    var body: some View {
        let i = model.selected
        VStack(alignment: .leading, spacing: 12) {
            header
            if !model.trusted && model.anyPassword { AccessibilityBanner() }
            Picker("Hotkey", selection: $model.selected) {
                ForEach(0..<Limits.slots, id: \.self) { n in Text(model.pickerTitle(n)).tag(n) }
            }
            .labelsHidden()
            .help("Choose which of the 6 hotkeys to view and edit (⌘1 to ⌘6).")
            SlotCard(slot: i)
            TryItBar()
        }
        .padding(16)
        .frame(width: 460)
        .fixedSize(horizontal: false, vertical: true)
        .background(Palette.background)
        .sheet(item: $model.sheet) { sheet in
            switch sheet {
            case .welcome: WelcomeSheet()
            case .rename(let n): RenameSheet(slot: n)
            case .login(let n): LoginSheet(slot: n)
            case .keys(let n): KeyRecorderSheet(slot: n)
            case .explain(let e): ExplanationSheet(explanation: e)
            }
        }
        .onAppear {
            if !model.settings.disclaimerAccepted { model.sheet = .welcome }
        }
        .onReceive(NotificationCenter.default.publisher(for: NSApplication.didResignActiveNotification)) { _ in
            model.hideSecrets()
        }
    }

    private var header: some View {
        VStack(alignment: .leading, spacing: 4) {
            HStack(alignment: .firstTextBaseline) {
                Text("LAHotkey").font(.title2.bold())
                Text("by David Wu, M.D.").font(.callout).foregroundStyle(.secondary)
                Spacer()
                Toggle("Hotkeys on", isOn: Binding(get: { model.settings.hotkeysEnabled }, set: { model.setMaster($0) }))
                    .toggleStyle(.switch)
                    .controlSize(.small)
                    .help("Turn all hotkeys on or off.")
            }
            Text("Press a hotkey to automatically enter your password.")
                .font(.callout)
            Text(model.statusLine.text)
                .font(.caption)
                .foregroundStyle(model.statusLine.color)
                .fixedSize(horizontal: false, vertical: true)
        }
    }
}

struct AccessibilityBanner: View {
    var body: some View {
        HStack(alignment: .top, spacing: 10) {
            Image(systemName: "exclamationmark.triangle.fill").foregroundStyle(.orange)
            VStack(alignment: .leading, spacing: 6) {
                Text("Allow LAHotkey to type for you").font(.callout.bold())
                Text("macOS needs your OK before an app can type into other apps. Turn on LAHotkey in System Settings > Privacy & Security > Accessibility.")
                    .font(.caption)
                    .fixedSize(horizontal: false, vertical: true)
                Button("Open Settings…") {
                    Typer.requestTrust()
                    Typer.openAccessibilitySettings()
                }
                .controlSize(.small)
            }
        }
        .padding(10)
        .frame(maxWidth: .infinity, alignment: .leading)
        .background(RoundedRectangle(cornerRadius: 8).fill(Color.orange.opacity(0.12)))
        .overlay(RoundedRectangle(cornerRadius: 8).stroke(Color.orange.opacity(0.5)))
    }
}

struct SlotCard: View {
    @EnvironmentObject var model: AppModel
    let slot: Int

    var body: some View {
        let s = model.slots[slot]
        let st = model.status[slot]
        VStack(alignment: .leading, spacing: 10) {
            // Name row
            HStack(spacing: 8) {
                Text("\(slot + 1)")
                    .font(.caption.bold())
                    .frame(width: 20, height: 20)
                    .background(Circle().fill(Color.accentColor))
                    .foregroundStyle(.white)
                Text(s.name).font(.headline).lineLimit(1).truncationMode(.tail)
                Button("Rename") { model.sheet = .rename(slot) }
                    .buttonStyle(.link)
                    .controlSize(.small)
                Spacer()
                Button(action: { model.statusClicked(slot) }) {
                    Text(st.label)
                        .font(.caption.bold())
                        .padding(.horizontal, 8).padding(.vertical, 2)
                        .background(Capsule().fill(Palette.statusColor(st).opacity(0.15)))
                        .foregroundStyle(Palette.statusColor(st))
                }
                .buttonStyle(.plain)
                .help(statusHelp(st))
                Toggle("", isOn: Binding(get: { s.enabled }, set: { model.setEnabled(slot, $0) }))
                    .toggleStyle(.switch)
                    .labelsHidden()
                    .controlSize(.mini)
                    .help("Turn this hotkey on or off.")
            }

            Divider()

            // Keys row
            HStack(spacing: 4) {
                Text("Keys").font(.caption).foregroundStyle(.secondary).frame(width: 52, alignment: .leading)
                ForEach(Array(s.hotkey.keycaps.enumerated()), id: \.offset) { item in
                    if item.offset > 0 { Text("+").font(.caption).foregroundStyle(.secondary) }
                    Text(item.element)
                        .font(.system(.caption, design: .rounded).weight(.medium))
                        .padding(.horizontal, 6).padding(.vertical, 3)
                        .background(RoundedRectangle(cornerRadius: 5).fill(Color(nsColor: .windowBackgroundColor)))
                        .overlay(RoundedRectangle(cornerRadius: 5).stroke(Palette.border))
                }
                Spacer(minLength: 4)
                Button("Change keys…") { model.sheet = .keys(slot) }.controlSize(.small)
            }

            // Login row
            HStack(spacing: 6) {
                Text("Login").font(.caption).foregroundStyle(.secondary).frame(width: 52, alignment: .leading)
                if let shown = model.revealed[slot] {
                    Text(shown).font(.system(.callout, design: .monospaced)).textSelection(.disabled).lineLimit(1).truncationMode(.middle)
                } else if s.hasPassword {
                    Text(s.hasUsername ? "Username + password saved" : "Password saved")
                        .font(.callout)
                    Text("••••••").foregroundStyle(.secondary)
                } else {
                    Text("No password yet").font(.callout).foregroundStyle(.orange)
                }
                Spacer(minLength: 4)
                if s.hasPassword {
                    Button(model.revealed[slot] == nil ? "Show" : "Hide") { model.toggleReveal(slot) }
                        .controlSize(.small)
                        .help("Show the saved login for 8 seconds.")
                    Button("Edit login…") { model.sheet = .login(slot) }.controlSize(.small)
                    Button(role: .destructive) { confirmRemove(s.name) } label: { Image(systemName: "trash") }
                        .controlSize(.small)
                        .help("Remove the saved login.")
                } else {
                    Button("Set password…") { model.sheet = .login(slot) }
                        .controlSize(.small)
                        .keyboardShortcut(.defaultAction)
                }
            }

            // After typing
            HStack(spacing: 6) {
                Text("After").font(.caption).foregroundStyle(.secondary).frame(width: 52, alignment: .leading)
                Toggle("Press Return (submits the form)", isOn: Binding(get: { s.pressEnter }, set: { model.setPressEnter(slot, $0) }))
                    .toggleStyle(.checkbox)
                    .font(.callout)
                    .help("When on, LAHotkey presses Return after typing, which usually signs you in.")
            }
        }
        .padding(12)
        .background(RoundedRectangle(cornerRadius: 10).fill(Palette.card))
        .overlay(RoundedRectangle(cornerRadius: 10).stroke(Palette.border))
    }

    private func statusHelp(_ st: SlotStatus) -> String {
        switch st {
        case .active: return "Ready. Click into a password box and press the keys."
        case .overriding: return "Works, and takes priority over another app's shortcut. Click for details."
        case .paused: return "All hotkeys are paused. Click to turn them back on."
        case .off: return "This hotkey is off. Click to turn it on."
        case .noPassword: return "Click to save a password for this hotkey."
        case .duplicate: return "Another hotkey uses the same keys. Click for details."
        case .taken: return "Another app is using these keys. Click to see which one."
        }
    }

    private func confirmRemove(_ name: String) {
        let alert = NSAlert()
        alert.messageText = "Remove the login for “\(name)”?"
        alert.informativeText = "The saved password is deleted from your Keychain. The hotkey and its name stay."
        alert.addButton(withTitle: "Remove")
        alert.addButton(withTitle: "Cancel")
        alert.buttons.first?.hasDestructiveAction = true
        if alert.runModal() == .alertFirstButtonReturn { model.removeLogin(slot) }
    }
}

struct TryItBar: View {
    @EnvironmentObject var model: AppModel
    @FocusState private var focused: Bool

    var body: some View {
        HStack(spacing: 6) {
            Text("Try it").font(.caption).foregroundStyle(.secondary)
            TextField("Click here, then press a hotkey", text: $model.tryText)
                .textFieldStyle(.roundedBorder)
                .focused($focused)
            Button("Clear") { model.tryText = "" }
                .controlSize(.small)
                .disabled(model.tryText.isEmpty)
        }
        .help("A safe place to test: what a hotkey would type appears here. It's never saved.")
    }
}

// MARK: - sheets

struct SheetFrame<Content: View>: View {
    let title: String
    @ViewBuilder var content: Content
    var body: some View {
        VStack(alignment: .leading, spacing: 12) {
            Text(title).font(.headline)
            content
        }
        .padding(20)
        .frame(width: 400)
    }
}

struct RenameSheet: View {
    @EnvironmentObject var model: AppModel
    @Environment(\.dismiss) private var dismiss
    let slot: Int
    @State private var name = ""

    var body: some View {
        SheetFrame(title: "Rename hotkey \(slot + 1)") {
            TextField("Name, e.g. Work email", text: $name)
                .textFieldStyle(.roundedBorder)
                .onChange(of: name) { v in if v.count > Limits.nameMax { name = String(v.prefix(Limits.nameMax)) } }
            Text("\(name.count) of \(Limits.nameMax) characters").font(.caption).foregroundStyle(.secondary)
            HStack {
                Button("Default name") { name = SlotConfig.defaults(slot).name }
                Spacer()
                Button("Cancel", role: .cancel) { dismiss() }.keyboardShortcut(.cancelAction)
                Button("Save") { model.rename(slot, to: name); dismiss() }
                    .keyboardShortcut(.defaultAction)
                    .disabled(name.trimmingCharacters(in: .whitespaces).isEmpty)
            }
        }
        .onAppear { name = model.slots[slot].name }
    }
}

struct LoginSheet: View {
    @EnvironmentObject var model: AppModel
    @Environment(\.dismiss) private var dismiss
    let slot: Int
    @State private var username = ""
    @State private var password = ""
    @State private var showChars = false
    @State private var error: String?

    var body: some View {
        let editing = model.slots[slot].hasPassword
        SheetFrame(title: "\(editing ? "Edit login" : "Set password") for “\(model.slots[slot].name)”") {
            Grid(alignment: .leading, horizontalSpacing: 8, verticalSpacing: 8) {
                GridRow {
                    Text("Username").gridColumnAlignment(.trailing)
                    TextField("Optional", text: $username).textFieldStyle(.roundedBorder)
                }
                GridRow {
                    Text("Password")
                    Group {
                        if showChars {
                            TextField(editing ? "Leave empty to keep the current one" : "Required", text: $password)
                        } else {
                            SecureField(editing ? "Leave empty to keep the current one" : "Required", text: $password)
                        }
                    }
                    .textFieldStyle(.roundedBorder)
                }
                GridRow {
                    Color.clear.frame(width: 1, height: 1)
                    Toggle("Show characters", isOn: $showChars).toggleStyle(.checkbox).font(.caption)
                }
            }
            Text("With a username, LAHotkey types the username, presses Tab, then types the password. Both are stored in your macOS Keychain.")
                .font(.caption).foregroundStyle(.secondary)
                .fixedSize(horizontal: false, vertical: true)
            if let error { Text(error).font(.caption).foregroundStyle(.red) }
            HStack {
                Spacer()
                Button("Cancel", role: .cancel) { clear(); dismiss() }.keyboardShortcut(.cancelAction)
                Button("Save") {
                    if let err = model.setLogin(slot, username: username, password: password) {
                        error = err
                    } else {
                        clear()
                        dismiss()
                        model.explainIfTaken(slot)
                    }
                }
                .keyboardShortcut(.defaultAction)
                .disabled(password.isEmpty && !editing)
            }
        }
        .onAppear { username = model.currentUsername(slot) }
    }

    private func clear() { password = ""; username = "" }
}

/// Records a new key combination by listening to key presses while the sheet is open.
struct KeyRecorderSheet: View {
    @EnvironmentObject var model: AppModel
    @Environment(\.dismiss) private var dismiss
    let slot: Int
    @State private var captured: Hotkey?
    @State private var liveMods: UInt32 = 0
    @State private var message: String?
    @State private var warning: String?
    @State private var monitor: Any?

    var body: some View {
        SheetFrame(title: "New keys for “\(model.slots[slot].name)”") {
            Text("Press the new key combination now, e.g. ⌃⌥P or ⇧F11. Function keys (F1–F20) work alone or with modifiers; other keys need ⌃ Control or ⌥ Option.")
                .font(.callout)
                .fixedSize(horizontal: false, vertical: true)
            Text(display)
                .font(.system(size: 22, weight: .semibold, design: .rounded))
                .frame(maxWidth: .infinity, minHeight: 48)
                .background(RoundedRectangle(cornerRadius: 8).fill(Color(nsColor: .textBackgroundColor)))
                .overlay(RoundedRectangle(cornerRadius: 8).stroke(Color.accentColor, lineWidth: 2))
            if let message { Text(message).font(.caption).foregroundStyle(.red) }
            if let warning { Text(warning).font(.caption).foregroundStyle(.orange).fixedSize(horizontal: false, vertical: true) }
            Text("On a laptop keyboard you may need to hold fn to press F-keys.").font(.caption).foregroundStyle(.secondary)
            HStack {
                Button("Use default (\(Hotkey.defaultFor(slot: slot).symbols))") { model.resetHotkey(slot); close() }
                Spacer()
                Button("Cancel", role: .cancel) { close() }
                Button("Save") { save() }
                    .disabled(captured == nil || message != nil)
            }
        }
        .onAppear(perform: start)
        .onDisappear(perform: stop)
    }

    private var display: String {
        if let captured { return captured.symbols }
        if liveMods == 0 { return "Waiting for keys…" }
        var m = ""
        if liveMods & Hotkey.control != 0 { m += "⌃" }
        if liveMods & Hotkey.option != 0 { m += "⌥" }
        if liveMods & Hotkey.shift != 0 { m += "⇧" }
        if liveMods & Hotkey.command != 0 { m += "⌘" }
        return m + " …"
    }

    private static func mods(_ f: NSEvent.ModifierFlags) -> UInt32 {
        var m: UInt32 = 0
        if f.contains(.control) { m |= Hotkey.control }
        if f.contains(.option) { m |= Hotkey.option }
        if f.contains(.shift) { m |= Hotkey.shift }
        if f.contains(.command) { m |= Hotkey.command }
        return m
    }

    private func start() {
        model.setSuspended(true) // so the current hotkeys can be pressed and recorded
        monitor = NSEvent.addLocalMonitorForEvents(matching: [.keyDown, .flagsChanged]) { event in
            if event.type == .flagsChanged {
                liveMods = Self.mods(event.modifierFlags)
                return nil
            }
            let mods = Self.mods(event.modifierFlags)
            if event.keyCode == 53 && mods == 0 { close(); return nil }   // Esc cancels
            if event.keyCode == 36 && mods == 0 && captured != nil { save(); return nil } // Return saves
            let hk = Hotkey(key: UInt32(event.keyCode), mods: mods)
            captured = hk
            if let err = hk.validationError {
                message = err
            } else if let other = (0..<Limits.slots).first(where: { $0 != slot && model.slots[$0].hotkey == hk }) {
                message = "Already used by “\(model.slots[other].name)”."
            } else {
                message = nil
            }
            warning = message == nil ? hk.systemWarning : nil
            return nil
        }
    }

    private func stop() {
        if let monitor { NSEvent.removeMonitor(monitor) }
        monitor = nil
        model.setSuspended(false)
    }

    private func save() {
        guard let captured else { return }
        if let err = model.setHotkey(slot, to: captured) { message = err; return }
        close()
        model.explainIfTaken(slot)
    }

    private func close() {
        stop()
        dismiss()
    }
}

struct ExplanationSheet: View {
    @EnvironmentObject var model: AppModel
    @Environment(\.dismiss) private var dismiss
    let explanation: Explanation

    var body: some View {
        SheetFrame(title: explanation.title) {
            ScrollView {
                Text(explanation.body)
                    .font(.callout)
                    .frame(maxWidth: .infinity, alignment: .leading)
                    .fixedSize(horizontal: false, vertical: true)
                    .textSelection(.enabled)
            }
            .frame(maxHeight: 260)
            HStack {
                Button("Change keys…") {
                    let i = explanation.slot
                    dismiss()
                    DispatchQueue.main.asyncAfter(deadline: .now() + 0.35) { model.sheet = .keys(i) }
                }
                Spacer()
                if explanation.canRetry {
                    Button("Try again") {
                        let i = explanation.slot
                        dismiss()
                        DispatchQueue.main.asyncAfter(deadline: .now() + 0.35) { model.retry(i) }
                    }
                }
                Button("OK") { dismiss() }.keyboardShortcut(.defaultAction)
            }
        }
    }
}

struct WelcomeSheet: View {
    @EnvironmentObject var model: AppModel
    @State private var agreed = false

    var body: some View {
        VStack(alignment: .leading, spacing: 12) {
            HStack(spacing: 12) {
                Image(nsImage: NSApp.applicationIconImage).resizable().frame(width: 48, height: 48)
                VStack(alignment: .leading) {
                    Text("Welcome to LAHotkey").font(.title3.bold())
                    Text("Made by David Wu, M.D.").font(.callout).foregroundStyle(.secondary)
                }
            }
            Text(AboutText.description).font(.callout).fixedSize(horizontal: false, vertical: true)
            VStack(alignment: .leading, spacing: 4) {
                Text("How to use it").font(.callout.bold())
                Text("1. Pick a hotkey and click “Set password…”.\n2. Click into any password box.\n3. Press the hotkey. LAHotkey types the password for you.")
                    .font(.callout)
                    .fixedSize(horizontal: false, vertical: true)
            }
            GroupBox {
                Text(AboutText.disclaimer)
                    .font(.caption)
                    .fixedSize(horizontal: false, vertical: true)
                    .frame(maxWidth: .infinity, alignment: .leading)
            } label: {
                Text("Disclaimer").font(.caption.bold())
            }
            Toggle("I have read the disclaimer and use LAHotkey at my own discretion.", isOn: $agreed)
                .toggleStyle(.checkbox)
                .font(.callout)
            HStack {
                Button("Quit") { NSApp.terminate(nil) }
                Spacer()
                Button("Get started") {
                    model.acceptDisclaimer()
                    model.sheet = nil
                    if !Typer.isTrusted { Typer.requestTrust() }
                }
                .keyboardShortcut(.defaultAction)
                .disabled(!agreed)
            }
        }
        .padding(20)
        .frame(width: 440)
        .interactiveDismissDisabled()
    }
}

// MARK: - settings

struct SettingsView: View {
    @EnvironmentObject var model: AppModel

    private func binding<T>(_ path: WritableKeyPath<AppSettings, T>) -> Binding<T> {
        Binding(get: { model.settings[keyPath: path] },
                set: { v in model.updateSettings { $0[keyPath: path] = v } })
    }

    var body: some View {
        Form {
            Section {
                Toggle("Priority mode: take over keys another app already uses", isOn: binding(\.priorityMode))
                Text("Lets LAHotkey's keys work even if another app has the same shortcut. Needs Accessibility permission.")
                    .font(.caption).foregroundStyle(.secondary)
                Picker("Typing speed", selection: binding(\.typingSpeed)) {
                    Text("Fast").tag(0)
                    Text("Normal").tag(1)
                    Text("Slow (for picky websites)").tag(2)
                }
                Picker("Wait before typing", selection: binding(\.startDelayMs)) {
                    Text("None").tag(0)
                    Text("0.1 second").tag(100)
                    Text("0.3 second").tag(300)
                    Text("1 second").tag(1000)
                }
            }
            Section {
                Toggle("Open LAHotkey when I log in", isOn: binding(\.launchAtLogin))
                Toggle("Keep running in the menu bar when the window is closed", isOn: binding(\.keepRunningInMenuBar))
                Toggle("Show a notification after typing", isOn: binding(\.showNotifications))
            }
            Section {
                HStack {
                    Button("Reset all keys to defaults") { model.resetAllHotkeys() }
                    Spacer()
                    Button("Delete all saved logins…", role: .destructive) { confirmDeleteAll() }
                }
                if let err = model.errorMessage {
                    Text(err).font(.caption).foregroundStyle(.red)
                }
            }
        }
        .formStyle(.grouped)
        .frame(width: 480)
        .fixedSize()
    }

    private func confirmDeleteAll() {
        let alert = NSAlert()
        alert.messageText = "Delete all saved logins and settings?"
        alert.informativeText = "Every password and username is removed from your Keychain, and all names, keys and settings go back to defaults. This can't be undone."
        alert.addButton(withTitle: "Delete All")
        alert.addButton(withTitle: "Cancel")
        alert.buttons.first?.hasDestructiveAction = true
        if alert.runModal() == .alertFirstButtonReturn { model.deleteAll() }
    }
}

// MARK: - about & help

enum AboutText {
    static let version = Bundle.main.infoDictionary?["CFBundleShortVersionString"] as? String ?? "2.3.0"
    static let donateURL = URL(string: "https://paypal.me/medavid16")!
    static let description = "LAHotkey types your passwords for you. Save a password to a hotkey, click into any login box, and press the keys: LAHotkey types it instantly, in any app. Passwords are kept in your Mac's Keychain and never leave your Mac."
    static let disclaimer = "LAHotkey is provided “as is”, without warranty of any kind. Use it at your own discretion and risk. The author, David Wu, M.D., is not responsible for any loss, damage, data breach or other consequence of using this app. Use it responsibly: anyone who can use your Mac while you're logged in can press your hotkeys, so lock your screen when you step away."
}

struct AboutView: View {
    var body: some View {
        VStack(spacing: 10) {
            Image(nsImage: NSApp.applicationIconImage).resizable().frame(width: 72, height: 72)
            Text("LAHotkey").font(.title.bold())
            Text("Version \(AboutText.version)").font(.caption).foregroundStyle(.secondary)
            Text("Made by David Wu, M.D.").font(.callout)
            Text(AboutText.description).font(.callout).multilineTextAlignment(.center).fixedSize(horizontal: false, vertical: true)
            Text(AboutText.disclaimer).font(.caption).foregroundStyle(.secondary).multilineTextAlignment(.center).fixedSize(horizontal: false, vertical: true)
            Link(destination: AboutText.donateURL) {
                Label("Donate to author", systemImage: "heart.fill")
            }
            .buttonStyle(.borderedProminent)
            Text("© 2026 David Wu, M.D.").font(.caption2).foregroundStyle(.secondary)
        }
        .padding(24)
        .frame(width: 400)
        .background(Palette.background)
    }
}

struct HelpView: View {
    private let items: [(String, String)] = [
        ("Set up a hotkey", "Pick a hotkey from the list, click “Set password…”, and save. Add a username too if you want LAHotkey to fill both boxes."),
        ("Use it", "Click into a password box in any app or website, then press the hotkey. Turn on “Press Return” to sign in automatically."),
        ("Change the keys", "Click “Change keys…” and press the new combination. Function keys (F1–F20) work alone or with modifiers; other keys need ⌃ Control or ⌥ Option. On laptops you may need to hold fn for F-keys."),
        ("“Key taken”", "Another app already uses that shortcut. Click the red label to see which app and what to do. With priority mode on (Settings), LAHotkey takes the key over instead."),
        ("Permission", "macOS asks you to allow LAHotkey under System Settings > Privacy & Security > Accessibility. Without it LAHotkey can't type into other apps."),
        ("Switch quickly", "Use ⌘1 to ⌘6 to jump between hotkeys. LAHotkey keeps running in the menu bar when you close the window."),
        ("Safety", "Passwords are stored in your Keychain. Shown passwords hide after 8 seconds or when you switch apps. Lock your Mac (⌃⌘Q) when you walk away."),
    ]

    var body: some View {
        ScrollView {
            VStack(alignment: .leading, spacing: 12) {
                Text("LAHotkey Help").font(.title2.bold())
                ForEach(items, id: \.0) { item in
                    VStack(alignment: .leading, spacing: 3) {
                        Text(item.0).font(.headline)
                        Text(item.1).font(.callout).fixedSize(horizontal: false, vertical: true)
                    }
                }
            }
            .padding(20)
        }
        .frame(width: 440, height: 480)
        .background(Palette.background)
    }
}
