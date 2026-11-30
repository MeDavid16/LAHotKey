# LAHotkey for Mac

**Press a hotkey to automatically enter your password.**

LAHotkey types your passwords for you. Save a password to a hotkey, click into any login box, and press the keys: LAHotkey types it instantly, in any app. Passwords are kept in your Mac's Keychain and never leave your Mac.

Made by David Wu, M.D. · [Donate to author](https://paypal.me/medavid16)

## Features

- 6 hotkeys, shown one at a time with a dropdown (⌘1 to ⌘6 to switch)
- Defaults: F12, ⇧F12, ⌃F12, ⌥F12, ⌥⇧F12, ⌃⌥F12; every hotkey's keys and name can be changed
- Optional username: types username, Tab, password
- Per-hotkey "Press Return after typing" (submits the form)
- Per-hotkey on/off switch and a master switch
- Priority mode: takes over a shortcut another app already uses
- "Key taken" pop-up explains which app (or macOS feature) holds the keys and what to do
- Menu bar icon; keeps running when the window is closed (optional)
- Open at login, typing speed, wait before typing, notifications
- Light-blue look in Light Mode, navy in Dark Mode
- Universal app (Apple silicon and Intel), macOS 13 Ventura or later

## Build

You need a Mac with Xcode or the free Command Line Tools:

```bash
xcode-select --install     # once, if you don't have Xcode
cd LAHotkey-macOS
chmod +x build.sh
./build.sh                 # builds dist/LAHotkey.app, .zip and .dmg
./build.sh run             # build and open
./build.sh test            # run the core unit tests
```

Drag `dist/LAHotkey.app` into Applications.

## First run

1. The app isn't notarized, so the first time **right-click LAHotkey.app → Open → Open**.
2. Accept the disclaimer.
3. Allow LAHotkey in **System Settings → Privacy & Security → Accessibility**. This lets it type into other apps. Without it hotkeys are detected but nothing is typed.
4. Pick a hotkey, click **Set password…**, then press the hotkey in any password box.

## Good to know

- **F-keys on laptops:** you may need to hold **fn**, or turn on "Use F1, F2, etc. keys as standard function keys" in System Settings → Keyboard.
- **Secure input:** while a password box has focus, macOS blocks some keyboard monitoring. Normal LAHotkey hotkeys still work; a hotkey that is *overriding* another app's shortcut may not fire inside some password boxes. If that happens, give it different keys.
- **After rebuilding** an ad-hoc signed app, macOS may ask for Accessibility or Keychain access again. Remove the old entry in Accessibility settings and add the new one.
- Settings are in UserDefaults (`com.davidwu.LAHotkey`); passwords in the login Keychain (service `com.davidwu.LAHotkey`). **Settings → Delete all saved logins** removes both.

## Disclaimer

LAHotkey is provided "as is", without warranty of any kind. Use it at your own discretion and risk. The author, David Wu, M.D., is not responsible for any loss, damage, data breach or other consequence of using this app. Use it responsibly: anyone who can use your Mac while you're logged in can press your hotkeys, so lock your screen when you step away.
