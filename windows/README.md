# LAHotkey

**Made by David Wu, M.D.**

LAHotkey stores up to six passwords and types any of them into the active app or website when you press its hotkey. Passwords are encrypted with your Windows account and never leave your PC.

> **Disclaimer: use at your own discretion.** LAHotkey is provided "as is", without warranty of any kind. The creator accepts no responsibility for how it is used, or for any loss, damage or unauthorized access resulting from its use. Store only passwords that belong to you, lock your PC when you step away, and please use this app responsibly.

**One file, about 140 KB, nothing to install.** Copy `LAHotkey.exe` anywhere and double-click it. Windows 10 or 11, 64-bit.

## Use it

**Press a hotkey to automatically enter your password.** The compact window shows one hotkey at a time; pick any of the six from the list at the top (or press Ctrl+1 to Ctrl+6).

1. Pick a hotkey from the list and click **Set password...**. Optionally add a username: the hotkey then types *username, Tab, password*, a whole login in one press.
2. Click where you want it, such as a password box on a website.
3. Press the hotkey. Defaults: F12, Shift+F12, Ctrl+F12, Alt+F12, Shift+Alt+F12, Ctrl+Alt+F12.

- **Press Enter after typing:** each hotkey has its own checkbox. Tick it to submit the login form automatically; leave it off to just type.
- **Rename:** the Rename button next to a hotkey's name.
- **Change a hotkey:** **Change keys...**, then press the new combination. **Edit login...** changes the saved username or password.
- **Priority mode (on by default):** your hotkeys work even if another program (for example NVIDIA's or AMD's overlay) registered the same keys. LAHotkey catches the key first with a keyboard hook, types your password, and the other program's shortcut for that key doesn't fire. Those hotkeys show a blue **Overriding – why?** label naming the likely program. Turn it off in Settings if you'd rather let other programs keep their shortcuts.
- **Status labels are clickable.** With priority mode off, a red **Key taken – why?** label opens an explanation of which program most likely owns that key (for example the NVIDIA or AMD overlay, or the F12 key Windows reserves for debuggers), how to free it, and **Change hotkey** / **Try again** buttons.
- **Menu bar:** File, Settings, How to use, About, and **♥ Donate to author** (https://paypal.me/medavid16) on the right.
- **Keyboard:** F1 help, Ctrl+, settings, Esc hide to tray, Ctrl+Q quit.
- Closing the window keeps it running in the system tray (a one-time notice says so; right-click the tray icon to quit). You can turn this off in Settings.
- Remembers its window position, supports Windows High Contrast themes, and scales sharply on high-DPI screens.

## Efficiency

- Uses no CPU while idle (measured: 0.00 s over 10 s).
- The priority-mode keyboard hook only runs while at least one hotkey needs it, and rejects every other keystroke with a single table lookup.
- Painting allocates no drawing objects; memory the hidden window doesn't need is handed back to Windows when it goes to the tray.
- No runtime, no installer, no background services: one ~140 KB file using only DLLs built into Windows.

Settings: priority mode, typing speed, wait before typing, start with Windows, start minimized, keep running in tray, notifications, open data folder, reset hotkeys, delete all.

Data lives in `%APPDATA%\LAHotkey\settings.ini`. Passwords and usernames in it are encrypted with Windows DPAPI, so only your Windows account on this PC can read them. Settings from the previous name (HotKey Vault) are moved over automatically.

Windows may say "Windows protected your PC" because the app isn't code-signed: click **More info**, then **Run anyway**.

## Build

- **On Windows:** run `build.bat`. It needs a C compiler: [w64devkit](https://github.com/skeeto/w64devkit) (unzip, run `w64devkit.exe`, then `build.bat`), or a Visual Studio "x64 Native Tools" prompt.
- **On Linux/macOS (cross-compile):** install `mingw-w64`, then run `make`.

## Tests

- `make test`: unit tests for core logic and the conflict explainer, 62 checks.
- `tests/wine_e2e.py`: drives the real .exe under Wine + Xvfb with xdotool, 56 checks, including a fake "NVIDIA Overlay.exe" that grabs Alt+F12 and a login typed into Notepad.

## Layout

```
src/core.c     hotkey rules, key names, typing plan (login + password), settings cleanup
src/known.c    which programs commonly claim which hotkeys; builds the "Key taken" explanation
src/hook.c     priority mode: low-level keyboard hook that catches hotkeys before other programs
src/store.c    settings file, DPAPI encryption, start-with-Windows, migration from HotKey Vault
src/main.c     window, cards, menu bar, tray, dialogs, global hotkeys, typing
res/           icon, manifest (Windows 11 controls, per-monitor DPI), dialogs, version info
```
