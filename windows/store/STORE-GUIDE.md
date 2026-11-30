# Publishing LAHotkey to the Microsoft Store

Everything in this folder is ready except the three identity values from Partner Center, which go into the package.

| File | What it's for |
|---|---|
| `out/LAHotkey_2.4.0.0_x64.msix` | The package you upload (built once your identity values are in) |
| `listing/screenshots/*.png` | Store screenshots, 1366×768 |
| `listing/BoxArt-1x1-1080.png`, `listing/PosterArt-2x3-720x1080.png` | Store logo art |
| `listing/privacy-policy.html` | Privacy policy page to put online |
| `build_msix.py` | Rebuilds the package (any OS with Python 3) |
| `build_msix_windows.ps1` | Backup builder using Microsoft's MakeAppx (needs the Windows SDK) |

---

## Step 1 – Create your developer account (free)

1. Go to <https://storedeveloper.microsoft.com> → **Get started for free** → **Individual developer**.
2. Sign in with your Microsoft account and finish the ID + selfie check.

## Step 2 – Reserve the name

Partner Center → **Apps and games** → **New product** → **MSIX or PWA app** → enter **LAHotkey** → **Reserve product name**.

> Choose **MSIX or PWA app**, not "EXE or MSI app". Only MSIX packages are signed by the Store for free, and signing is what removes the security warnings.

## Step 3 – Get the identity values and build the package

Open the app → **Product management** → **Product identity**. Copy:

- `Package/Identity/Name`
- `Package/Identity/Publisher`
- `Package/Properties/PublisherDisplayName`

Send them to Claude, or build it yourself:

```
python build_msix.py --name "<Name>" --publisher "<Publisher>" --publisher-display-name "<PublisherDisplayName>"
```

## Step 4 – Privacy policy (done)

Published on GitHub: <https://github.com/MeDavid16/LAHotKey/blob/main/PRIVACY.md>

(Optional: to also get the nicer page in `docs/`, turn on GitHub Pages in the repo's Settings → Pages → Deploy from branch → `main` / `docs`. It then appears at https://medavid16.github.io/LAHotKey/privacy.html.)

## Step 5 – Start a submission

In the app's page, click **Start submission** and fill in each section.

### Pricing and availability
- **Markets:** all markets (or only those you want)
- **Visibility:** Public audience, discoverable
- **Pricing:** Free

### Properties
- **Category:** Utilities & tools
- **Privacy policy URL:** https://github.com/MeDavid16/LAHotKey/blob/main/PRIVACY.md
- **Website:** https://github.com/MeDavid16/LAHotKey
- **Support contact:** medavid16@hotmail.com
- **Product declarations:** leave the defaults; nothing else applies
- **System requirements:** Keyboard → *Required*

### Age ratings
Answer the questionnaire: it's a utility, with no violence, no user interaction or sharing, no purchases, no location. It should come out as suitable for everyone.

### Packages
Drag in `out/LAHotkey_2.4.0.0_x64.msix`. Device family: **Desktop** only.

### Store listings → English (United States)

**Description**

```
LAHotkey types your passwords for you.

Save a login to a hotkey such as F12, click into any login box, and press the key. LAHotkey types your password instantly, in any app or website. No more typing long passwords dozens of times a day.

• 6 hotkeys, each with its own name, keys and login
• Optional username: types the username, presses Tab, then the password
• Optional "Press Enter after typing" to sign in with a single key
• Priority mode: your hotkeys work even if another program uses the same keys
• Tells you which program is using a key when there's a clash
• A safe "Try it" box to test hotkeys before using them for real
• Runs quietly in the system tray, tiny and fast (about 150 KB)

Private by design: passwords are encrypted with your Windows account (Windows Data Protection) and never leave your PC. No accounts, no internet connection, no tracking.

Made by David Wu, M.D.

Disclaimer: LAHotkey is provided "as is", without warranty of any kind. Use it at your own discretion. The author is not responsible for any loss or damage from its use. Anyone who can use your PC while you're signed in can press your hotkeys, so lock your PC (Windows key + L) when you step away.
```

**Short description** (optional)

```
Press a hotkey to automatically enter your password.
```

**What's new in this version**

```
First Microsoft Store release.
```

**Product features** (one per line)

```
Type any saved password with one hotkey
Six customizable hotkeys with names
Optional username + Tab + password
Optional Enter to sign in automatically
Priority over other programs' shortcuts
Explains which program is using a key
Passwords encrypted with your Windows account
Tiny, fast, runs in the system tray
```

**Screenshots:** upload the 4 files from `listing/screenshots/` in order.
**Store logos:** 1:1 box art → `listing/BoxArt-1x1-1080.png`; 2:3 poster art → `listing/PosterArt-2x3-720x1080.png`.

**Search terms** (up to 7)

```
password
hotkey
auto type
login
keyboard shortcut
password typer
productivity
```

**Copyright:** `© 2026 David Wu, M.D.`

### Submission options → Notes for certification

Paste this in. It answers the questions reviewers usually ask about apps that use the keyboard:

```
LAHotkey is a local password-typing utility. The user saves a password to a hotkey (default F12); pressing the hotkey types it into the focused app using SendInput.

How to test:
1. Accept the disclaimer on first launch.
2. Click "Set password...", enter any test password, Save.
3. Click into Notepad and press F12. The password is typed.
4. Inside LAHotkey, the "Try it" box at the bottom shows what a hotkey types.

runFullTrust: LAHotkey is a classic Win32 desktop app (C, no installer).

Keyboard access: hotkeys are registered with RegisterHotKey. Only if a hotkey is already taken by another program and the user leaves "priority mode" on, a low-level keyboard hook is installed; it only compares key presses against the user's own hotkeys and never records or stores other keystrokes.

Data: passwords are encrypted with Windows DPAPI and kept in the app's own AppData folder. The app makes no network connections. The only link opens the author's PayPal donation page in the browser (optional donation, nothing is unlocked by it).

Start with Windows: uses the packaged StartupTask (off by default); the app's Settings button opens Windows' Startup apps page.
```

Then **Submit to the Store**. Certification usually takes 1 to 3 business days, and you'll get an email.

---

## After it's published

- People install from the Store with no security warnings. Updates arrive automatically.
- To ship an update: raise the version (e.g. `--version 2.4.1.0`; the last number must stay 0), rebuild, then **Update** the submission and upload the new package.
- If you used the old standalone .exe, your saved passwords don't carry over to the Store version (Store apps keep their own copy of app data). Set them up again in the Store version, then use **Settings → Delete all** in the old copy.

## If something is rejected

- **"Package failed validation"** on upload: run `build_msix_windows.ps1` on a Windows PC with the Windows SDK installed to build with Microsoft's own tool, then upload that package.
- **Keyboard hook / security question:** the certification notes above answer it. Reply to the reviewer with the same text.
- **Donation link:** the Store allows external donation links in free desktop apps as long as nothing is unlocked by paying. If a reviewer objects anyway, tell Claude and the button can be hidden in the Store build.
