# LAHotkey

**Press a hotkey to automatically enter your password.**

LAHotkey types your passwords for you. Save a login to a hotkey such as F12, click into any login box, and press the key: LAHotkey types it instantly, in any app. Passwords are encrypted on your own computer and never leave it.

Made by David Wu, M.D. · [Donate to author](https://paypal.me/medavid16) · [Privacy policy](https://medavid16.github.io/LAHotKey/privacy.html)

## Features

- 6 hotkeys, each with its own name, keys and login
- Optional username: types the username, presses Tab, then the password
- Optional "Press Enter after typing" to sign in with one key
- Priority mode: hotkeys work even if another program uses the same keys
- Explains which program is using a key when there's a clash
- "Try it" box to test safely
- Tiny: about 150 KB on Windows, no installer needed

## Folders

| Folder | What's in it |
|---|---|
| [`windows/`](windows) | Windows app (Win32 C). Build with `make` (MinGW) or `build.bat`. |
| [`windows/store/`](windows/store) | Microsoft Store packaging and listing kit. See [STORE-GUIDE.md](windows/store/STORE-GUIDE.md). |
| [`macos/`](macos) | macOS app (Swift/SwiftUI + shared C core). Build on a Mac with `./build.sh`. |
| [`docs/`](docs) | Website (GitHub Pages): privacy policy. |

## Disclaimer

LAHotkey is provided "as is", without warranty of any kind. Use it at your own discretion and risk. The author, David Wu, M.D., is not responsible for any loss, damage, data breach or other consequence of using this app. Anyone who can use your computer while you're signed in can press your hotkeys, so lock your screen when you step away.

© 2026 David Wu, M.D.
