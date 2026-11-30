import AppKit
import SwiftUI

final class AppDelegate: NSObject, NSApplicationDelegate {
    func applicationDidFinishLaunching(_ notification: Notification) {
        _ = AppModel.shared // registers the hotkeys right away, even before a window appears
    }

    func applicationShouldTerminateAfterLastWindowClosed(_ sender: NSApplication) -> Bool {
        !AppModel.shared.settings.keepRunningInMenuBar
    }

    func applicationWillTerminate(_ notification: Notification) {
        HotkeyCenter.shared.unregisterAll()
        PriorityTap.shared.stop()
    }
}

@main
struct LAHotkeyApp: App {
    @NSApplicationDelegateAdaptor(AppDelegate.self) private var delegate
    @StateObject private var model = AppModel.shared

    var body: some Scene {
        Window("LAHotkey", id: "main") {
            ContentView().environmentObject(model)
        }
        .windowResizability(.contentSize)
        .defaultPosition(.center)
        .commands { AppCommands(model: model) }

        Window("About LAHotkey", id: "about") {
            AboutView()
        }
        .windowResizability(.contentSize)
        .defaultPosition(.center)

        Window("LAHotkey Help", id: "help") {
            HelpView()
        }
        .windowResizability(.contentSize)

        Settings {
            SettingsView().environmentObject(model)
        }

        MenuBarExtra {
            MenuBarContent().environmentObject(model)
        } label: {
            Image(systemName: model.settings.hotkeysEnabled ? "key.fill" : "key")
        }
    }
}

struct MenuBarContent: View {
    @EnvironmentObject var model: AppModel
    @Environment(\.openWindow) private var openWindow

    var body: some View {
        Button("Open LAHotkey") { show("main") }
        Divider()
        Toggle("Hotkeys on", isOn: Binding(get: { model.settings.hotkeysEnabled }, set: { model.setMaster($0) }))
        Text(model.settings.hotkeysEnabled ? "\(model.readyCount) of \(Limits.slots) ready" : "Paused")
        Divider()
        if #available(macOS 14.0, *) {
            SettingsLink { Text("Settings…") }
        } else {
            Button("Settings…") { openSettingsLegacy() }
        }
        Button("Donate to author…") { NSWorkspace.shared.open(AboutText.donateURL) }
        Divider()
        Button("Quit LAHotkey") { NSApp.terminate(nil) }.keyboardShortcut("q")
    }

    private func show(_ id: String) {
        NSApp.activate(ignoringOtherApps: true)
        openWindow(id: id)
    }
}

/// macOS 13 has no SettingsLink; this is the selector the Settings scene responds to there.
func openSettingsLegacy() {
    NSApp.activate(ignoringOtherApps: true)
    NSApp.sendAction(Selector(("showSettingsWindow:")), to: nil, from: nil)
}

struct AppCommands: Commands {
    @ObservedObject var model: AppModel
    @Environment(\.openWindow) private var openWindow

    var body: some Commands {
        CommandGroup(replacing: .appInfo) {
            Button("About LAHotkey") { openWindow(id: "about") }
        }
        CommandGroup(replacing: .newItem) {}
        CommandGroup(replacing: .help) {
            Button("LAHotkey Help") { openWindow(id: "help") }.keyboardShortcut("?", modifiers: .command)
        }
        CommandMenu("Hotkeys") {
            ForEach(0..<Limits.slots, id: \.self) { i in
                Button("\(i + 1). \(model.slots[i].name)") { model.selected = i }
                    .keyboardShortcut(KeyEquivalent(Character("\(i + 1)")), modifiers: .command)
            }
            Divider()
            Toggle("Hotkeys on", isOn: Binding(get: { model.settings.hotkeysEnabled }, set: { model.setMaster($0) }))
        }
        CommandMenu("Donate") {
            Button("♥ Donate to author…") { NSWorkspace.shared.open(AboutText.donateURL) }
        }
    }
}
