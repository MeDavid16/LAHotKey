#include "store.h"

#include <shlobj.h>
#include <wincrypt.h>
#include <stdio.h>
#include <stdlib.h>

static wchar_t g_dir[MAX_PATH];
static wchar_t g_file[MAX_PATH];

static void init_paths(void) {
    if (g_file[0]) return;
    wchar_t appdata[MAX_PATH] = L".";
    /* Test hook: HKV_DATA_DIR overrides the data folder (used by the automated tests). */
    DWORD n = GetEnvironmentVariableW(L"HKV_DATA_DIR", g_dir, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) {
        SHGetFolderPathW(NULL, CSIDL_APPDATA, NULL, 0, appdata);
        swprintf(g_dir, MAX_PATH, L"%ls\\LAHotkey", appdata);
        /* One-time move from the app's previous name, so nothing is lost after the rename. */
        wchar_t old_dir[MAX_PATH], old_file[MAX_PATH], new_file[MAX_PATH];
        swprintf(old_dir, MAX_PATH, L"%ls\\HotKey Vault", appdata);
        swprintf(old_file, MAX_PATH, L"%ls\\settings.ini", old_dir);
        swprintf(new_file, MAX_PATH, L"%ls\\settings.ini", g_dir);
        if (GetFileAttributesW(new_file) == INVALID_FILE_ATTRIBUTES && GetFileAttributesW(old_file) != INVALID_FILE_ATTRIBUTES) {
            CreateDirectoryW(g_dir, NULL);
            if (MoveFileExW(old_file, new_file, MOVEFILE_COPY_ALLOWED)) RemoveDirectoryW(old_dir); /* only if now empty */
        }
    }
    swprintf(g_file, MAX_PATH, L"%ls\\settings.ini", g_dir);
}

const wchar_t *store_dir(void) { init_paths(); return g_dir; }

typedef LONG (WINAPI *PFN_GetPkgFamily)(UINT32 *, PWSTR);

/* Package family name, or empty when not running from an MSIX package. */
static const wchar_t *package_family(void) {
    static int done;
    static wchar_t name[256];
    if (done) return name;
    done = 1;
    PFN_GetPkgFamily fn = (PFN_GetPkgFamily)(void *)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "GetCurrentPackageFamilyName");
    UINT32 len = 256;
    if (!fn || fn(&len, name) != ERROR_SUCCESS) name[0] = 0;
    return name;
}

BOOL store_is_packaged(void) { return package_family()[0] != 0; }

const wchar_t *store_visible_dir(void) {
    static wchar_t dir[MAX_PATH];
    init_paths();
    if (!store_is_packaged() || GetEnvironmentVariableW(L"HKV_DATA_DIR", NULL, 0)) return g_dir;
    /* Packaged apps' AppData writes land in the package's own folder; Explorer needs the real path. */
    wchar_t local[MAX_PATH] = L"";
    if (SHGetFolderPathW(NULL, CSIDL_LOCAL_APPDATA, NULL, 0, local) != S_OK) return g_dir;
    swprintf(dir, MAX_PATH, L"%ls\\Packages\\%ls\\LocalCache\\Roaming\\LAHotkey", local, package_family());
    return GetFileAttributesW(dir) != INVALID_FILE_ATTRIBUTES ? dir : g_dir;
}
const wchar_t *store_file(void) { init_paths(); return g_file; }

static int read_int(const wchar_t *sec, const wchar_t *key, int def) {
    return (int)GetPrivateProfileIntW(sec, key, def, g_file);
}

void store_load(AppData *d) {
    init_paths();
    Settings *s = &d->settings;
    settings_defaults(s);
    s->hotkeys_enabled = read_int(L"Settings", L"HotkeysEnabled", s->hotkeys_enabled);
    s->press_enter = read_int(L"Settings", L"PressEnter", s->press_enter);
    s->typing_speed = read_int(L"Settings", L"TypingSpeed", s->typing_speed);
    s->start_delay_ms = read_int(L"Settings", L"StartDelayMs", s->start_delay_ms);
    s->launch_at_startup = read_int(L"Settings", L"LaunchAtStartup", s->launch_at_startup);
    s->start_minimized = read_int(L"Settings", L"StartMinimized", s->start_minimized);
    s->close_to_tray = read_int(L"Settings", L"CloseToTray", s->close_to_tray);
    s->show_notifications = read_int(L"Settings", L"ShowNotifications", s->show_notifications);
    s->disclaimer_accepted = read_int(L"Settings", L"DisclaimerAccepted", s->disclaimer_accepted);
    s->priority_mode = read_int(L"Settings", L"PriorityMode", s->priority_mode);
    s->tray_hint_shown = read_int(L"Settings", L"TrayHintShown", s->tray_hint_shown);
    s->selected_slot = read_int(L"Settings", L"SelectedHotkey", 1) - 1;
    s->win_x = read_int(L"Window", L"X", 0);
    s->win_y = read_int(L"Window", L"Y", 0);
    s->win_w = read_int(L"Window", L"Width", 0);
    s->win_h = read_int(L"Window", L"Height", 0);
    settings_sanitize(s);

    for (int i = 0; i < HKV_SLOTS; i++) {
        wchar_t sec[16], buf[2048];
        SlotConfig *slot = &d->slots[i];
        swprintf(sec, 16, L"Slot%d", i + 1);
        slot_defaults(slot, i);
        GetPrivateProfileStringW(sec, L"Name", L"", buf, 2048, g_file);
        if (buf[0]) {
            lstrcpynW(slot->name, buf, HKV_NAME_MAX + 1);
        }
        Hotkey hk = {(unsigned)read_int(sec, L"Mods", -1), (unsigned)read_int(sec, L"Key", -1)};
        if (hk.vk != (unsigned)-1 && hk_validate(hk) == NULL) slot->hotkey = hk;
        slot->enabled = read_int(sec, L"Enabled", 1) ? 1 : 0;
        /* Older files had one app-wide PressEnter; each hotkey inherits it until changed. */
        int enter = read_int(sec, L"PressEnter", -1);
        slot->press_enter = enter == -1 ? s->press_enter : (enter ? 1 : 0);
        free(d->secret[i]);
        d->secret[i] = NULL;
        GetPrivateProfileStringW(sec, L"Secret", L"", buf, 2048, g_file);
        if (buf[0]) d->secret[i] = _wcsdup(buf);
        free(d->user[i]);
        d->user[i] = NULL;
        GetPrivateProfileStringW(sec, L"User", L"", buf, 2048, g_file);
        if (buf[0]) d->user[i] = _wcsdup(buf);
    }
}

/* Appends formatted text to a growing buffer. */
typedef struct { wchar_t *p; size_t len, cap; } WBuf;
static void wb_add(WBuf *b, const wchar_t *fmt, ...) {
    va_list ap;
    for (;;) {
        if (b->cap - b->len < 512) {
            b->cap = b->cap ? b->cap * 2 : 4096;
            b->p = realloc(b->p, b->cap * sizeof(wchar_t));
        }
        va_start(ap, fmt);
        int n = _vsnwprintf(b->p + b->len, b->cap - b->len - 1, fmt, ap);
        va_end(ap);
        if (n >= 0) { b->len += (size_t)n; b->p[b->len] = 0; return; }
        b->cap *= 2;
        b->p = realloc(b->p, b->cap * sizeof(wchar_t));
    }
}

BOOL store_save(const AppData *d) {
    init_paths();
    CreateDirectoryW(g_dir, NULL);
    const Settings *s = &d->settings;
    WBuf b = {0};
    wb_add(&b, L"\xFEFF; LAHotkey settings. Passwords and usernames are encrypted with your Windows account.\r\n");
    wb_add(&b, L"[Settings]\r\nHotkeysEnabled=%d\r\nTypingSpeed=%d\r\nStartDelayMs=%d\r\n"
               L"LaunchAtStartup=%d\r\nStartMinimized=%d\r\nCloseToTray=%d\r\nShowNotifications=%d\r\n"
               L"DisclaimerAccepted=%d\r\nPriorityMode=%d\r\nTrayHintShown=%d\r\nSelectedHotkey=%d\r\n"
               L"[Window]\r\nX=%d\r\nY=%d\r\nWidth=%d\r\nHeight=%d\r\n",
           s->hotkeys_enabled, s->typing_speed, s->start_delay_ms, s->launch_at_startup,
           s->start_minimized, s->close_to_tray, s->show_notifications, s->disclaimer_accepted, s->priority_mode,
           s->tray_hint_shown, s->selected_slot + 1, s->win_x, s->win_y, s->win_w, s->win_h);
    for (int i = 0; i < HKV_SLOTS; i++) {
        const SlotConfig *slot = &d->slots[i];
        /* Quotes keep leading/trailing spaces; the INI reader strips the outer pair. */
        wb_add(&b, L"\r\n[Slot%d]\r\nName=\"%ls\"\r\nMods=%u\r\nKey=%u\r\nEnabled=%d\r\nPressEnter=%d\r\nSecret=%ls\r\nUser=%ls\r\n", i + 1,
               slot->name, slot->hotkey.mods, slot->hotkey.vk, slot->enabled, slot->press_enter, d->secret[i] ? d->secret[i] : L"",
               d->user[i] ? d->user[i] : L"");
    }

    wchar_t tmp[MAX_PATH];
    swprintf(tmp, MAX_PATH, L"%ls.tmp", g_file);
    BOOL ok = FALSE;
    HANDLE h = CreateFileW(tmp, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h != INVALID_HANDLE_VALUE) {
        DWORD bytes = (DWORD)(b.len * sizeof(wchar_t)), written = 0;
        ok = WriteFile(h, b.p, bytes, &written, NULL) && written == bytes && FlushFileBuffers(h);
        DWORD err = GetLastError();
        CloseHandle(h);
        if (ok) ok = MoveFileExW(tmp, g_file, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
        else SetLastError(err);
        if (!ok) { err = GetLastError(); DeleteFileW(tmp); SetLastError(err); }
    }
    free(b.p);
    return ok;
}

wchar_t *secret_encrypt(const wchar_t *password) {
    DATA_BLOB in = {(DWORD)((wcslen(password) + 1) * sizeof(wchar_t)), (BYTE *)password}, out = {0};
    if (!CryptProtectData(&in, L"LAHotkey", NULL, NULL, NULL, CRYPTPROTECT_UI_FORBIDDEN, &out)) return NULL;
    DWORD chars = 0;
    wchar_t *b64 = NULL;
    DWORD flags = CRYPT_STRING_BASE64 | CRYPT_STRING_NOCRLF;
    if (CryptBinaryToStringW(out.pbData, out.cbData, flags, NULL, &chars)) {
        b64 = malloc(chars * sizeof(wchar_t));
        if (b64 && !CryptBinaryToStringW(out.pbData, out.cbData, flags, b64, &chars)) { free(b64); b64 = NULL; }
    }
    LocalFree(out.pbData);
    return b64;
}

wchar_t *secret_decrypt(const wchar_t *b64) {
    DWORD bytes = 0;
    if (!b64 || !CryptStringToBinaryW(b64, 0, CRYPT_STRING_BASE64, NULL, &bytes, NULL, NULL)) return NULL;
    BYTE *raw = malloc(bytes);
    if (!raw) return NULL;
    wchar_t *result = NULL;
    if (CryptStringToBinaryW(b64, 0, CRYPT_STRING_BASE64, raw, &bytes, NULL, NULL)) {
        DATA_BLOB in = {bytes, raw}, out = {0};
        if (CryptUnprotectData(&in, NULL, NULL, NULL, NULL, CRYPTPROTECT_UI_FORBIDDEN, &out)) {
            size_t n = out.cbData / sizeof(wchar_t);
            result = malloc((n + 1) * sizeof(wchar_t));
            if (result) { memcpy(result, out.pbData, n * sizeof(wchar_t)); result[n] = 0; }
            SecureZeroMemory(out.pbData, out.cbData);
            LocalFree(out.pbData);
        }
    }
    free(raw);
    return result;
}

void secret_free(wchar_t *s) {
    if (!s) return;
    SecureZeroMemory(s, wcslen(s) * sizeof(wchar_t));
    free(s);
}

BOOL startup_set(BOOL enable) {
    if (store_is_packaged()) return TRUE;
    HKEY key;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", 0, KEY_SET_VALUE, &key))
        return FALSE;
    LONG r;
    if (enable) {
        wchar_t exe[MAX_PATH], cmd[MAX_PATH + 32];
        GetModuleFileNameW(NULL, exe, MAX_PATH);
        swprintf(cmd, MAX_PATH + 32, L"\"%ls\" --hidden", exe);
        r = RegSetValueExW(key, L"LAHotkey", 0, REG_SZ, (const BYTE *)cmd, (DWORD)((wcslen(cmd) + 1) * sizeof(wchar_t)));
    } else {
        r = RegDeleteValueW(key, L"LAHotkey");
        if (r == ERROR_FILE_NOT_FOUND) r = ERROR_SUCCESS;
    }
    RegCloseKey(key);
    return r == ERROR_SUCCESS;
}

void startup_migrate(BOOL enabled) {
    if (store_is_packaged()) return;
    HKEY key;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", 0, KEY_QUERY_VALUE | KEY_SET_VALUE, &key))
        return;
    BOOL had_old = RegQueryValueExW(key, L"HotKey Vault", NULL, NULL, NULL, NULL) == ERROR_SUCCESS;
    if (had_old) RegDeleteValueW(key, L"HotKey Vault");
    RegCloseKey(key);
    if (had_old && enabled) startup_set(TRUE);
}
