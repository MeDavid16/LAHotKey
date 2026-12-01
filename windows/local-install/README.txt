LAHotkey - local install (signed as "David Wu, M.D.")
=====================================================

1. BEFORE unzipping: right-click the downloaded .zip > Properties >
   tick "Unblock" > OK. This stops Windows' "downloaded from the
   internet" warnings for everything inside.
2. Unzip, then double-click "Install LAHotkey.bat".
3. Windows asks once whether to install a certificate from
   "David Wu, M.D.". Click YES. (This lets your PC trust the
   signature. It only applies to this PC and your user account.)
4. LAHotkey opens. It's now in the Start menu and on your desktop.

After this, LAHotkey opens with no security warnings, and Windows
shows "David Wu, M.D." as the publisher.

Notes
- No administrator rights are needed. Installs to
  %LOCALAPPDATA%\Programs\LAHotkey.
- Run either this copy OR the Microsoft Store copy, not both at
  once: they would fight over the same hotkeys.
- The signing key is deleted right after signing, so nothing else
  can ever be signed with it. Installing a newer version later
  creates a new certificate and asks once more.
- To remove: double-click "Uninstall LAHotkey.bat". Your saved
  passwords are kept unless you run the uninstall script with
  -DeleteData.
- If Windows 11 "Smart App Control" is on, it may still block apps
  that aren't from the Store or a commercial certificate. In that
  case use the Microsoft Store version.
