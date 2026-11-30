/*
 * HotKey Vault - native Windows app (Win32 API, no frameworks, no runtime to install).
 * Stores up to six passwords and types one into the active window when its hotkey is pressed.
 */
#define WIN32_LEAN_AND_MEAN
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <shellapi.h>
#include <tlhelp32.h>
#include <stdio.h>
#include <stdlib.h>

#include "core.h"
#include "hook.h"
#include "known.h"
#include "resource.h"
#include "store.h"

#define APP_NAME L"LAHotkey"
#define APP_VERSION L"2.4.0"
#define APP_AUTHOR L"David Wu, M.D."
#define DONATE_URL L"https://paypal.me/medavid16"
#define WND_CLASS L"LAHotkey.Main"

#define APP_DESCRIPTION                                                                                                \
    L"LAHotkey stores up to six passwords and types any of them into the active app or website when you press " \
    L"its hotkey. Passwords are encrypted with your Windows account and never leave your PC."
#define APP_DISCLAIMER                                                                                                 \
    L"Use at your own discretion. LAHotkey is provided \"as is\", without warranty of any kind. The creator "     \
    L"accepts no responsibility for how it is used, or for any loss, damage or unauthorized access resulting from "  \
    L"its use. Store only passwords that belong to you, lock your PC when you step away, and please use this app "   \
    L"responsibly."

#define WM_APP_TRAY (WM_APP + 1)
#define WM_APP_SHOW (WM_APP + 2)
#define WM_APP_TYPED (WM_APP + 3)
#define WM_APP_HOOKKEY (WM_APP + 4) /* a hotkey caught by the priority-mode keyboard hook */
#define TIMER_REVEAL 1
#define REVEAL_MS 8000
#define REPEAT_COOLDOWN_MS 400

enum {
    CMD_SETTINGS = 40001, CMD_HELP, CMD_ABOUT, CMD_DONATE, CMD_OPEN, CMD_TOGGLE_ALL, CMD_EXIT, CMD_HIDE,
    ID_MASTER = 2000, ID_TEST_EDIT, ID_TEST_SHOW, ID_TEST_CLEAR, ID_PICKER, CMD_SELECT_BASE = 2100,
    ID_SLOT_BASE = 3000
};
enum { F_RENAME, F_TOGGLE, F_KEY, F_SETPW, F_SHOW, F_REMOVE, F_ENTER, F_COUNT };
#define CARD_H 162 /* card height at 96 DPI */
/* Compact single-card layout, at 96 DPI */
#define WIN_W 520
#define MARGIN 20
#define PICKER_Y (MARGIN + 82)
#define CARD_Y (PICKER_Y + 28 + 10)
#define TEST_Y (CARD_Y + CARD_H + 10)
#define TEST_H 48
#define WIN_H (TEST_Y + TEST_H + MARGIN)
#define SLOT_ID(slot, field) (ID_SLOT_BASE + (slot) * 10 + (field))

typedef enum { ST_ACTIVE, ST_PAUSED, ST_OFF, ST_NOPW, ST_DUPLICATE, ST_TAKEN, ST_OVERRIDE } SlotStatus;

/* ---------------- state ---------------- */
static HINSTANCE g_inst;
static HWND g_wnd;
static AppData g_data;
static SlotStatus g_status[HKV_SLOTS];
static BOOL g_registered[HKV_SLOTS];
static BOOL g_suspended;
static BOOL g_priority_ok; /* priority mode is on and its hook can run */
static volatile LONG g_typing;
static volatile DWORD g_last_typed;
static wchar_t *g_revealed[HKV_SLOTS];
static DWORD g_reveal_until[HKV_SLOTS];
static HWND g_ctl[HKV_SLOTS][F_COUNT];
static HWND g_master, g_test_edit, g_test_show, g_test_clear, g_picker;
static int g_sel; /* hotkey shown in the main window */
static RECT g_cards[HKV_SLOTS], g_test_rect, g_header, g_pills[HKV_SLOTS];
static HACCEL g_accel;
static UINT g_dpi = 96;
static HFONT f_title, f_body, f_bold, f_small, f_key, f_mono, f_badge;
static HDC g_measure_dc; /* reused for text measurement */
static HWND g_tooltip;
static HBRUSH br_bg, br_card;
static NOTIFYICONDATAW g_nid;
static BOOL g_tray_added;
static UINT WM_TASKBARCREATED;
static HICON g_icon_big, g_icon_small;
static wchar_t g_font_text[LF_FACESIZE] = L"Segoe UI", g_font_display[LF_FACESIZE] = L"Segoe UI";

/* ---------------- colors ----------------
   Light-blue Windows 11 palette, or the user's system colors when High Contrast is on. */
typedef struct {
    COLORREF bg, card, border, text, muted, accent, accent_soft, accent_text, ok, ok_soft, bad, bad_soft, idle_soft,
        key_face, key_border, key_shadow, toggle_off, knob;
} Palette;
static Palette g_pal;
static BOOL g_high_contrast;
#define C_BG g_pal.bg
#define C_CARD g_pal.card
#define C_BORDER g_pal.border
#define C_TEXT g_pal.text
#define C_MUTED g_pal.muted
#define C_ACCENT g_pal.accent
#define C_ACCENT_SOFT g_pal.accent_soft
#define C_OK g_pal.ok
#define C_OK_SOFT g_pal.ok_soft
#define C_BAD g_pal.bad
#define C_BAD_SOFT g_pal.bad_soft
#define C_IDLE_SOFT g_pal.idle_soft
#define C_KEY_FACE g_pal.key_face
#define C_KEY_BORDER g_pal.key_border
#define C_KEY_SHADOW g_pal.key_shadow
#define C_TOGGLE_OFF g_pal.toggle_off
#define C_KNOB g_pal.knob

static void init_palette(void) {
    HIGHCONTRASTW hc = {sizeof hc};
    g_high_contrast = (SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof hc, &hc, 0) && (hc.dwFlags & HCF_HIGHCONTRASTON)) ||
                      GetEnvironmentVariableW(L"HKV_FORCE_HIGH_CONTRAST", NULL, 0) > 0; /* test hook */
    if (g_high_contrast) {
        COLORREF win = GetSysColor(COLOR_WINDOW), txt = GetSysColor(COLOR_WINDOWTEXT);
        COLORREF hl = GetSysColor(COLOR_HIGHLIGHT), hlt = GetSysColor(COLOR_HIGHLIGHTTEXT);
        COLORREF gray = GetSysColor(COLOR_GRAYTEXT), link = GetSysColor(COLOR_HOTLIGHT);
        g_pal = (Palette){win, win, txt, txt, gray, link, win, hlt, txt, win, txt, win, win,
                          GetSysColor(COLOR_BTNFACE), txt, txt, txt, hlt};
        g_pal.accent = hl; /* filled toggles use the highlight color with highlight text */
        g_pal.accent_text = txt; /* numbers and the byline stay readable on any High Contrast theme */
        (void)link;
    } else {
        g_pal = (Palette){RGB(228, 239, 251), RGB(255, 255, 255), RGB(200, 218, 238), RGB(26, 26, 26), RGB(96, 96, 96),
                          RGB(15, 108, 189), RGB(225, 237, 248), RGB(15, 108, 189), RGB(15, 123, 15), RGB(223, 240, 223),
                          RGB(196, 43, 28), RGB(250, 226, 223), RGB(235, 240, 246), RGB(255, 255, 255), RGB(204, 204, 204),
                          RGB(190, 190, 190), RGB(138, 138, 138), RGB(255, 255, 255)};
    }
}

static int S(int v) { return MulDiv(v, (int)g_dpi, 96); }

/* ================= fonts ================= */
static int CALLBACK font_enum_cb(const LOGFONTW *lf, const TEXTMETRICW *tm, DWORD type, LPARAM found) {
    (void)lf; (void)tm; (void)type;
    *(BOOL *)found = TRUE;
    return 0;
}

static BOOL font_exists(const wchar_t *face) {
    LOGFONTW lf = {0};
    BOOL found = FALSE;
    lf.lfCharSet = DEFAULT_CHARSET;
    lstrcpynW(lf.lfFaceName, face, LF_FACESIZE);
    HDC dc = GetDC(NULL);
    EnumFontFamiliesExW(dc, &lf, font_enum_cb, (LPARAM)&found, 0);
    ReleaseDC(NULL, dc);
    return found;
}

static HFONT make_font(const wchar_t *face, int pt, int weight) {
    return CreateFontW(-MulDiv(pt, (int)g_dpi, 72), 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                       CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, face);
}

static void free_fonts(void) {
    HFONT *all[] = {&f_title, &f_body, &f_bold, &f_small, &f_key, &f_mono, &f_badge};
    for (size_t i = 0; i < sizeof all / sizeof *all; i++)
        if (*all[i]) { DeleteObject(*all[i]); *all[i] = NULL; }
}

static void create_fonts(void) {
    free_fonts();
    f_title = make_font(g_font_display, 20, FW_SEMIBOLD);
    f_body = make_font(g_font_text, 10, FW_NORMAL);
    f_bold = make_font(g_font_text, 11, FW_SEMIBOLD);
    f_small = make_font(g_font_text, 9, FW_NORMAL);
    f_key = make_font(g_font_text, 9, FW_SEMIBOLD);
    f_badge = make_font(g_font_text, 9, FW_BOLD);
    f_mono = make_font(L"Consolas", 10, FW_NORMAL);
}

/* ================= helpers ================= */
static void error_box(HWND owner, const wchar_t *title, const wchar_t *msg) {
    MessageBoxW(owner, msg, title, MB_OK | MB_ICONWARNING);
}

static BOOL save_or_warn(void) {
    if (store_save(&g_data)) return TRUE;
    wchar_t msg[512];
    swprintf(msg, 512, L"Your changes couldn't be saved (error %lu).\n\nCheck that this folder can be written to:\n%ls",
             GetLastError(), store_dir());
    error_box(g_wnd, APP_NAME, msg);
    return FALSE;
}

static void open_url(const wchar_t *url) { ShellExecuteW(g_wnd, L"open", url, NULL, NULL, SW_SHOWNORMAL); }

static void clear_reveal(int i) {
    if (g_revealed[i]) { secret_free(g_revealed[i]); g_revealed[i] = NULL; }
}

static void notify(const wchar_t *title, const wchar_t *text, BOOL error) {
    if (!g_tray_added) return;
    NOTIFYICONDATAW n = g_nid;
    n.uFlags = NIF_INFO;
    lstrcpynW(n.szInfoTitle, title, 64);
    lstrcpynW(n.szInfo, text, 256);
    n.dwInfoFlags = error ? NIIF_WARNING : (NIIF_USER | NIIF_LARGE_ICON | NIIF_NOSOUND);
    n.hBalloonIcon = g_icon_big;
    Shell_NotifyIconW(NIM_MODIFY, &n);
}

/* ================= hotkeys ================= */
static void unregister_all(void) {
    for (int i = 0; i < HKV_SLOTS; i++)
        if (g_registered[i]) { UnregisterHotKey(g_wnd, i + 1); g_registered[i] = FALSE; }
}

static void update_tray_tip(void);

/* Re-registers system-wide hotkeys and recomputes every slot's status. */
static void apply_hotkeys(void) {
    unregister_all();
    for (int i = 0; i < HKV_SLOTS; i++) {
        SlotConfig *s = &g_data.slots[i];
        if (!s->enabled) { g_status[i] = ST_OFF; continue; }
        if (!g_data.secret[i]) { g_status[i] = ST_NOPW; continue; }
        BOOL dup = FALSE;
        for (int j = 0; j < i; j++)
            if (g_data.slots[j].enabled && g_data.secret[j] && hk_equal(g_data.slots[j].hotkey, s->hotkey)) dup = TRUE;
        if (dup) { g_status[i] = ST_DUPLICATE; continue; }
        if (!g_data.settings.hotkeys_enabled || g_suspended) { g_status[i] = ST_PAUSED; continue; }
        /* MOD_NOREPEAT: holding the keys down fires once, not repeatedly. */
        if (RegisterHotKey(g_wnd, i + 1, s->hotkey.mods | MOD_NOREPEAT, s->hotkey.vk)) {
            g_registered[i] = TRUE;
            g_status[i] = ST_ACTIVE;
        } else {
            /* Another program owns it. In priority mode the keyboard hook catches it first anyway. */
            g_status[i] = g_priority_ok ? ST_OVERRIDE : ST_TAKEN;
        }
    }
    /* Priority mode: the hook handles every working hotkey, so other programs never get them. */
    HookKey keys[HKV_SLOTS];
    int n = 0;
    for (int i = 0; i < HKV_SLOTS; i++)
        if (g_status[i] == ST_ACTIVE || g_status[i] == ST_OVERRIDE)
            keys[n++] = (HookKey){g_data.slots[i].hotkey.mods, g_data.slots[i].hotkey.vk, i};
    hook_set_keys(keys, n);
    /* Run the keyboard hook only while it has work to do: zero per-keystroke cost otherwise. */
    if (g_priority_ok && n > 0) {
        if (!hook_running() && !hook_start(g_wnd, WM_APP_HOOKKEY)) {
            g_priority_ok = FALSE; /* couldn't start: fall back to normal hotkeys and say so */
            notify(APP_NAME, L"Priority mode couldn't start, so hotkeys used by other programs won't work.", TRUE);
            apply_hotkeys();
            return;
        }
    } else if (hook_running()) {
        hook_stop();
    }
    update_tray_tip();
}

/* Applies the priority-mode setting; the hook itself starts and stops in apply_hotkeys() as needed. */
static void apply_priority_mode(void) {
    g_priority_ok = g_data.settings.priority_mode;
    apply_hotkeys();
}

static void set_suspended(BOOL v) {
    g_suspended = v;
    apply_hotkeys();
}

/* ================= typing ================= */
typedef struct {
    int slot;
    wchar_t *password;
    wchar_t *user; /* optional; typed first, then Tab */
    int press_enter, pre_delay, char_delay;
    unsigned vk;
} TypeJob;

static BOOL keys_held(unsigned vk) {
    static const int mods[] = {VK_SHIFT, VK_CONTROL, VK_MENU, VK_LWIN, VK_RWIN};
    for (size_t i = 0; i < sizeof mods / sizeof *mods; i++)
        if (GetAsyncKeyState(mods[i]) & 0x8000) return TRUE;
    return vk && (GetAsyncKeyState((int)vk) & 0x8000);
}

/* Runs on a worker thread so the window stays responsive. Result: 0 ok, 1 blocked, 2 keys held, 3 error. */
static DWORD WINAPI type_thread(LPVOID arg) {
    TypeJob *job = arg;
    int result = 0;
    DWORD deadline = GetTickCount() + 4000;
    while (keys_held(job->vk)) {
        if ((LONG)(GetTickCount() - deadline) > 0) { result = 2; break; }
        Sleep(10);
    }
    if (result == 0) {
        if (job->pre_delay > 0) Sleep((DWORD)job->pre_delay);
        size_t len = wcslen(job->password), ulen = job->user ? wcslen(job->user) : 0;
        len += ulen + 1; /* room for username + Tab */
        size_t cap = len * 4 + 8;
        KeyEvent *ev = malloc(cap * sizeof *ev);
        int *ends = malloc((len + 2) * sizeof *ends);
        INPUT *in = malloc(cap * sizeof *in);
        int groups = 0;
        int n = (ev && ends && in) ? plan_login((const uint16_t *)job->user, ulen, (const uint16_t *)job->password,
                                                wcslen(job->password), job->press_enter, ev, cap, ends, &groups)
                                     : -1;
        if (n < 0) {
            result = 3;
        } else {
            ZeroMemory(in, (size_t)n * sizeof *in);
            for (int i = 0; i < n; i++) {
                in[i].type = INPUT_KEYBOARD;
                in[i].ki.wVk = ev[i].vk;
                in[i].ki.wScan = ev[i].scan;
                in[i].ki.dwFlags = ev[i].flags;
            }
            if (job->char_delay <= 0) {
                if (SendInput((UINT)n, in, sizeof(INPUT)) != (UINT)n) result = 1;
            } else {
                int start = 0;
                for (int g = 0; g < groups && result == 0; g++) {
                    UINT count = (UINT)(ends[g] - start);
                    if (SendInput(count, in + start, sizeof(INPUT)) != count) result = 1;
                    start = ends[g];
                    Sleep((DWORD)job->char_delay);
                }
            }
            SecureZeroMemory(in, (size_t)n * sizeof *in);
            SecureZeroMemory(ev, (size_t)n * sizeof *ev);
        }
        free(ev); free(ends); free(in);
    }
    PostMessageW(g_wnd, WM_APP_TYPED, (WPARAM)job->slot, (LPARAM)result);
    secret_free(job->password);
    secret_free(job->user);
    free(job);
    g_last_typed = GetTickCount();
    InterlockedExchange(&g_typing, 0);
    return 0;
}

static void on_hotkey(int slot) {
    if (slot < 0 || slot >= HKV_SLOTS) return;
    if (GetTickCount() - g_last_typed < REPEAT_COOLDOWN_MS) return;
    if (InterlockedCompareExchange(&g_typing, 1, 0) != 0) return; /* already typing */
    /* If LAHotkey itself is the active window, always type into the "Try it" box,
       never into the hotkey list or a button. */
    if (GetForegroundWindow() == g_wnd && GetFocus() != g_test_edit) SetFocus(g_test_edit);
    wchar_t *pw = secret_decrypt(g_data.secret[slot]);
    TypeJob *job = calloc(1, sizeof *job);
    if (!pw || !job) {
        secret_free(pw); free(job);
        InterlockedExchange(&g_typing, 0);
        notify(APP_NAME L" - couldn't type", L"This password couldn't be decrypted. Set it again.", TRUE);
        return;
    }
    job->slot = slot;
    job->password = pw;
    job->user = g_data.user[slot] ? secret_decrypt(g_data.user[slot]) : NULL;
    job->press_enter = g_data.slots[slot].press_enter;
    job->pre_delay = g_data.settings.start_delay_ms;
    job->char_delay = typing_char_delay(g_data.settings.typing_speed);
    job->vk = g_data.slots[slot].hotkey.vk;
    HANDLE t = CreateThread(NULL, 64 * 1024, type_thread, job, STACK_SIZE_PARAM_IS_A_RESERVATION, NULL);
    if (t) CloseHandle(t);
    else { secret_free(pw); secret_free(job->user); free(job); InterlockedExchange(&g_typing, 0); }
}

/* ================= tray ================= */
static void update_tray_tip(void) {
    if (!g_tray_added) return;
    int active = 0;
    for (int i = 0; i < HKV_SLOTS; i++) active += g_status[i] == ST_ACTIVE;
    g_nid.uFlags = NIF_TIP | NIF_SHOWTIP;
    if (g_data.settings.hotkeys_enabled)
        swprintf(g_nid.szTip, 128, APP_NAME L" - %d of %d hotkeys ready", active, HKV_SLOTS);
    else
        swprintf(g_nid.szTip, 128, APP_NAME L" - hotkeys paused");
    Shell_NotifyIconW(NIM_MODIFY, &g_nid);
}

static void tray_add(void) {
    ZeroMemory(&g_nid, sizeof g_nid);
    g_nid.cbSize = sizeof g_nid;
    g_nid.hWnd = g_wnd;
    g_nid.uID = 1;
    g_nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP | NIF_SHOWTIP;
    g_nid.uCallbackMessage = WM_APP_TRAY;
    g_nid.hIcon = g_icon_small;
    lstrcpynW(g_nid.szTip, APP_NAME, 128);
    g_tray_added = Shell_NotifyIconW(NIM_ADD, &g_nid);
    if (g_tray_added) {
        g_nid.uVersion = NOTIFYICON_VERSION_4;
        Shell_NotifyIconW(NIM_SETVERSION, &g_nid);
    }
    update_tray_tip();
}

static void tray_menu(void) {
    HMENU m = CreatePopupMenu();
    AppendMenuW(m, MF_STRING, CMD_OPEN, L"&Open " APP_NAME);
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING | (g_data.settings.hotkeys_enabled ? MF_CHECKED : 0), CMD_TOGGLE_ALL, L"&Hotkeys active");
    AppendMenuW(m, MF_STRING, CMD_SETTINGS, L"&Settings...");
    AppendMenuW(m, MF_STRING, CMD_HELP, L"How to &use");
    AppendMenuW(m, MF_STRING, CMD_ABOUT, L"&About");
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING, CMD_DONATE, L"&Donate to author");
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING, CMD_EXIT, L"&Quit");
    SetMenuDefaultItem(m, CMD_OPEN, FALSE);
    POINT pt;
    GetCursorPos(&pt);
    SetForegroundWindow(g_wnd);
    TrackPopupMenuEx(m, TPM_RIGHTBUTTON | TPM_BOTTOMALIGN, pt.x, pt.y, g_wnd, NULL);
    PostMessageW(g_wnd, WM_NULL, 0, 0);
    DestroyMenu(m);
}

static void show_main(void) {
    if (IsIconic(g_wnd)) ShowWindow(g_wnd, SW_RESTORE);
    else ShowWindow(g_wnd, SW_SHOW);
    SetForegroundWindow(g_wnd);
}

/* ================= layout & painting ================= */
static BOOL any_password(void) {
    for (int i = 0; i < HKV_SLOTS; i++)
        if (g_data.secret[i]) return TRUE;
    return FALSE;
}

static int status_ready_count(void) {
    int n = 0;
    for (int i = 0; i < HKV_SLOTS; i++) n += g_status[i] == ST_ACTIVE || g_status[i] == ST_OVERRIDE;
    return n;
}

static void set_text(HWND h, const wchar_t *t) {
    wchar_t cur[64];
    GetWindowTextW(h, cur, 64);
    if (wcscmp(cur, t) != 0) SetWindowTextW(h, t);
}

static int text_width(HFONT font, const wchar_t *t) {
    if (!g_measure_dc) g_measure_dc = CreateCompatibleDC(NULL);
    HGDIOBJ old = SelectObject(g_measure_dc, font);
    SIZE sz = {0};
    GetTextExtentPoint32W(g_measure_dc, t, (int)wcslen(t), &sz);
    SelectObject(g_measure_dc, old);
    return sz.cx;
}

/* Updates button labels/visibility to match the data. */
static void sync_picker(void);

static void sync_controls(void) {
    for (int i = 0; i < HKV_SLOTS; i++) {
        BOOL sel = i == g_sel, has = g_data.secret[i] != NULL;
        set_text(g_ctl[i][F_SETPW], has ? L"Edit login..." : L"Set password...");
        set_text(g_ctl[i][F_SHOW], g_revealed[i] ? L"Hide" : L"Show");
        for (int f = 0; f < F_COUNT; f++) {
            BOOL visible = sel && ((f != F_SHOW && f != F_REMOVE) || has);
            if (!visible && GetFocus() == g_ctl[i][f]) SetFocus(g_picker); /* never leave focus on a hidden control */
            ShowWindow(g_ctl[i][f], visible ? SW_SHOWNA : SW_HIDE);
        }
        InvalidateRect(g_ctl[i][F_TOGGLE], NULL, FALSE);
        Button_SetCheck(g_ctl[i][F_ENTER], g_data.slots[i].press_enter ? BST_CHECKED : BST_UNCHECKED);
    }
    if (g_picker) sync_picker();
    InvalidateRect(g_master, NULL, FALSE);
}

static const wchar_t *pill_text(SlotStatus st) {
    switch (st) {
    case ST_ACTIVE: return L"Active";
    case ST_OVERRIDE: return L"Overriding";
    case ST_PAUSED: return L"Paused";
    case ST_OFF: return L"Off";
    case ST_NOPW: return L"No password";
    case ST_DUPLICATE: return L"Duplicate";
    default: return L"Key taken";
    }
}

static const wchar_t *status_word(SlotStatus st) {
    switch (st) {
    case ST_ACTIVE: return L"ready";
    case ST_OVERRIDE: return L"ready, overriding another app";
    case ST_PAUSED: return L"paused";
    case ST_OFF: return L"off";
    case ST_NOPW: return L"no password yet";
    case ST_DUPLICATE: return L"duplicate keys";
    default: return L"key taken";
    }
}

/* Keeps the hotkey list's text (name, keys, status) up to date without flicker. */
static void sync_picker(void) {
    for (int i = 0; i < HKV_SLOTS; i++) {
        wchar_t key[64], item[160], cur[160] = L"";
        hk_format(g_data.slots[i].hotkey, key, 64);
        swprintf(item, 160, L"%d.  %ls   (%ls)  \x2013  %ls", i + 1, g_data.slots[i].name, key, status_word(g_status[i]));
        int count = (int)SendMessageW(g_picker, CB_GETCOUNT, 0, 0);
        if (count > i && SendMessageW(g_picker, CB_GETLBTEXTLEN, i, 0) < 160) SendMessageW(g_picker, CB_GETLBTEXT, i, (LPARAM)cur);
        if (wcscmp(cur, item) == 0) continue;
        if (count > i) SendMessageW(g_picker, CB_DELETESTRING, i, 0);
        SendMessageW(g_picker, CB_INSERTSTRING, i, (LPARAM)item);
    }
    if ((int)SendMessageW(g_picker, CB_GETCURSEL, 0, 0) != g_sel) SendMessageW(g_picker, CB_SETCURSEL, g_sel, 0);
}

static int pill_width(SlotStatus st) {
    wchar_t label[32];
    swprintf(label, 32, (st == ST_TAKEN || st == ST_DUPLICATE || st == ST_OVERRIDE) ? L"%ls \x2013 why?" : L"%ls", pill_text(st));
    return text_width(f_key, label) + S(20);
}

static void layout(void) {
    RECT rc;
    GetClientRect(g_wnd, &rc);
    int m = S(MARGIN);
    int col_w = rc.right - m * 2;
    int bh = S(28);

    SetRect(&g_header, m, m, rc.right - m, S(PICKER_Y) - S(6));
    SetWindowPos(g_master, NULL, rc.right - m - S(44), m + S(6), S(44), S(24), SWP_NOZORDER | SWP_NOACTIVATE);
    SetWindowPos(g_picker, NULL, m, S(PICKER_Y), col_w, S(28) + S(24) * HKV_SLOTS, SWP_NOZORDER | SWP_NOACTIVATE);

    RECT card = {m, S(CARD_Y), m + col_w, S(CARD_Y) + S(CARD_H)};
    for (int i = 0; i < HKV_SLOTS; i++) {
        RECT *c = &g_cards[i];
        *c = card;
        if (i != g_sel) { SetRectEmpty(&g_pills[i]); continue; }
        int pad = S(16);

        int rename_w = S(66);
        int name_w = text_width(f_bold, g_data.slots[i].name);
        int name_x = c->left + pad + S(34);
        int max_name = col_w - pad * 2 - S(34) - rename_w - S(6) - pill_width(g_status[i]) - S(10) - S(44) - S(8);
        if (name_w > max_name) name_w = max_name;
        SetWindowPos(g_ctl[i][F_RENAME], NULL, name_x + name_w + S(4), c->top + S(13), rename_w, S(26), SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(g_ctl[i][F_TOGGLE], NULL, c->right - pad - S(44), c->top + S(14), S(44), S(24), SWP_NOZORDER | SWP_NOACTIVATE);

        SetWindowPos(g_ctl[i][F_KEY], NULL, c->right - pad - S(108), c->top + S(52), S(108), bh, SWP_NOZORDER | SWP_NOACTIVATE);

        int x = c->right - pad;
        int y = c->top + S(90);
        if (g_data.secret[i]) {
            x -= S(70); SetWindowPos(g_ctl[i][F_REMOVE], NULL, x, y, S(70), bh, SWP_NOZORDER | SWP_NOACTIVATE);
            x -= S(60) + S(4); SetWindowPos(g_ctl[i][F_SHOW], NULL, x, y, S(60), bh, SWP_NOZORDER | SWP_NOACTIVATE);
            x -= S(96) + S(4); SetWindowPos(g_ctl[i][F_SETPW], NULL, x, y, S(96), bh, SWP_NOZORDER | SWP_NOACTIVATE);
        } else {
            x -= S(118); SetWindowPos(g_ctl[i][F_SETPW], NULL, x, y, S(118), bh, SWP_NOZORDER | SWP_NOACTIVATE);
        }

        SetWindowPos(g_ctl[i][F_ENTER], NULL, c->left + pad + S(80), c->top + S(126), col_w - pad * 2 - S(80), S(24),
                     SWP_NOZORDER | SWP_NOACTIVATE);
    }

    int ty = S(TEST_Y);
    SetRect(&g_test_rect, m, ty, rc.right - m, ty + S(TEST_H));
    int ex = m + S(14) + S(52);
    int ew = rc.right - m - S(12) - S(64) - S(6) - S(58) - S(6) - ex;
    SetWindowPos(g_test_edit, NULL, ex, ty + S(10), ew, S(28), SWP_NOZORDER | SWP_NOACTIVATE);
    SetWindowPos(g_test_show, NULL, ex + ew + S(6), ty + S(10), S(58), S(28), SWP_NOZORDER | SWP_NOACTIVATE);
    SetWindowPos(g_test_clear, NULL, ex + ew + S(6) + S(58) + S(6), ty + S(10), S(64), S(28), SWP_NOZORDER | SWP_NOACTIVATE);
    sync_controls();
    InvalidateRect(g_wnd, NULL, FALSE);
}

/* Uses the DC's built-in brush and pen, so painting allocates no GDI objects. */
static void fill_round(HDC dc, const RECT *r, int radius, COLORREF fill, COLORREF border) {
    HGDIOBJ ob = SelectObject(dc, GetStockObject(DC_BRUSH)), op = SelectObject(dc, GetStockObject(DC_PEN));
    SetDCBrushColor(dc, fill);
    SetDCPenColor(dc, border);
    RoundRect(dc, r->left, r->top, r->right, r->bottom, radius, radius);
    SelectObject(dc, ob); SelectObject(dc, op);
}

static void fill_ellipse(HDC dc, int l, int t, int r, int b, COLORREF fill, COLORREF border) {
    HGDIOBJ ob = SelectObject(dc, GetStockObject(DC_BRUSH)), op = SelectObject(dc, GetStockObject(DC_PEN));
    SetDCBrushColor(dc, fill);
    SetDCPenColor(dc, border);
    Ellipse(dc, l, t, r, b);
    SelectObject(dc, ob); SelectObject(dc, op);
}

static void draw_text(HDC dc, HFONT f, COLORREF color, const wchar_t *t, RECT r, UINT flags) {
    SelectObject(dc, f);
    SetTextColor(dc, color);
    DrawTextW(dc, t, -1, &r, flags | DT_NOPREFIX);
}

/* Draws "Ctrl + F12" as keyboard keycaps. */
static void draw_keycaps(HDC dc, Hotkey hk, int x, int cy, BOOL dim) {
    wchar_t label[64];
    hk_format(hk, label, 64);
    /* Split "Ctrl + Shift + F12" on " + " in place. */
    wchar_t *parts[4];
    int count = 0;
    wchar_t *p = label;
    parts[count++] = p;
    while ((p = wcsstr(p, L" + ")) != NULL && count < 4) { *p = 0; p += 3; parts[count++] = p; }
    SelectObject(dc, f_key);
    int h = S(26);
    BOOL first = TRUE;
    for (int idx = 0; idx < count; idx++) {
        wchar_t *part = parts[idx];
        if (!first) {
            RECT pr = {x, cy - h / 2, x + S(14), cy + h / 2};
            draw_text(dc, f_small, C_MUTED, L"+", pr, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            x += S(14);
        }
        SIZE sz;
        SelectObject(dc, f_key);
        GetTextExtentPoint32W(dc, part, (int)wcslen(part), &sz);
        int w = sz.cx + S(16);
        if (w < S(30)) w = S(30);
        RECT shadow = {x, cy - h / 2 + S(2), x + w, cy + h / 2 + S(2)};
        fill_round(dc, &shadow, S(8), C_KEY_SHADOW, C_KEY_SHADOW);
        RECT key = {x, cy - h / 2, x + w, cy + h / 2};
        fill_round(dc, &key, S(8), C_KEY_FACE, C_KEY_BORDER);
        draw_text(dc, f_key, dim ? C_MUTED : C_TEXT, part, key, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        x += w;
        first = FALSE;
    }
}

static RECT draw_pill(HDC dc, int right, int cy, SlotStatus st) {
    COLORREF bg, fg;
    switch (st) {
    case ST_ACTIVE: bg = C_OK_SOFT; fg = C_OK; break;
    case ST_OVERRIDE: bg = C_ACCENT_SOFT; fg = C_ACCENT; break;
    case ST_DUPLICATE:
    case ST_TAKEN: bg = C_BAD_SOFT; fg = C_BAD; break;
    default: bg = C_IDLE_SOFT; fg = C_MUTED; break;
    }
    const wchar_t *text = pill_text(st);
    BOOL problem = st == ST_TAKEN || st == ST_DUPLICATE || st == ST_OVERRIDE;
    wchar_t label[32];
    swprintf(label, 32, problem ? L"%ls \x2013 why?" : L"%ls", text); /* invites a click for the explanation */
    SelectObject(dc, f_key);
    SIZE sz;
    GetTextExtentPoint32W(dc, label, (int)wcslen(label), &sz);
    RECT r = {right - sz.cx - S(20), cy - S(10), right, cy + S(10)};
    fill_round(dc, &r, S(20), bg, problem ? fg : bg);
    draw_text(dc, f_key, fg, label, r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    return r;
}

static void paint(HDC dc, const RECT *client) {
    FillRect(dc, client, br_bg);
    SetBkMode(dc, TRANSPARENT);

    /* header: app name + byline, one-line description, status */
    RECT r = {g_header.left, g_header.top, g_header.right - S(140), g_header.top + S(32)};
    draw_text(dc, f_title, C_TEXT, APP_NAME, r, DT_LEFT | DT_SINGLELINE | DT_VCENTER);
    int title_w = text_width(f_title, APP_NAME);
    RECT by = {r.left + title_w + S(10), r.top + S(5), r.right, r.bottom};
    draw_text(dc, f_small, g_pal.accent_text, L"by " APP_AUTHOR, by, DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
    RECT lr = {g_header.right - S(44) - S(130), g_header.top + S(6), g_header.right - S(50), g_header.top + S(30)};
    draw_text(dc, f_small, C_MUTED, g_data.settings.hotkeys_enabled ? L"Hotkeys on" : L"Paused", lr,
              DT_RIGHT | DT_SINGLELINE | DT_VCENTER);

    RECT d = {g_header.left, g_header.top + S(34), g_header.right, g_header.top + S(54)};
    draw_text(dc, f_body, C_TEXT, L"Press a hotkey to automatically enter your password.", d,
              DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);

    int problems = 0, overrides = 0;
    for (int k = 0; k < HKV_SLOTS; k++) {
        problems += g_status[k] == ST_TAKEN || g_status[k] == ST_DUPLICATE;
        overrides += g_status[k] == ST_OVERRIDE;
    }
    wchar_t sub[200];
    COLORREF sub_color = C_MUTED;
    if (problems) {
        swprintf(sub, 200, L"%d hotkey%ls can't be used. Pick %ls in the list below to see why.", problems,
                 problems == 1 ? L"" : L"s", problems == 1 ? L"it" : L"them");
        sub_color = C_BAD;
    } else if (g_data.settings.hotkeys_enabled && status_ready_count() == 0 && !any_password()) {
        swprintf(sub, 200, L"Get started: click \x201CSet password...\x201D below.");
        sub_color = g_pal.accent_text;
    } else if (!g_data.settings.hotkeys_enabled) {
        swprintf(sub, 200, L"All hotkeys are paused. Turn them back on at the top right.");
    } else if (overrides) {
        swprintf(sub, 200, L"%d of %d hotkeys ready (%d overriding another app).", status_ready_count(), HKV_SLOTS, overrides);
    } else {
        swprintf(sub, 200, L"%d of %d hotkeys ready. Switch between them with the list (or Ctrl+1 to Ctrl+6).",
                 status_ready_count(), HKV_SLOTS);
    }
    RECT st = {g_header.left, g_header.top + S(55), g_header.right, g_header.top + S(73)};
    draw_text(dc, f_small, sub_color, sub, st, DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);

    /* the selected hotkey's card */
    int i = g_sel;
    RECT c = g_cards[i];
    int pad = S(16);
    fill_round(dc, &c, S(10), C_CARD, C_BORDER);

    RECT b = {c.left + pad, c.top + S(14), c.left + pad + S(24), c.top + S(38)};
    fill_ellipse(dc, b.left, b.top, b.right, b.bottom, C_ACCENT_SOFT, g_high_contrast ? C_TEXT : C_ACCENT_SOFT);
    wchar_t num[4];
    swprintf(num, 4, L"%d", i + 1);
    draw_text(dc, f_badge, g_pal.accent_text, num, b, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    RECT rb;
    GetWindowRect(g_ctl[i][F_RENAME], &rb);
    MapWindowPoints(NULL, g_wnd, (POINT *)&rb, 2);
    RECT nr = {c.left + pad + S(34), c.top + S(12), rb.left - S(4), c.top + S(40)};
    draw_text(dc, f_bold, g_data.slots[i].enabled ? C_TEXT : C_MUTED, g_data.slots[i].name, nr,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    g_pills[i] = draw_pill(dc, c.right - pad - S(44) - S(10), c.top + S(26), g_status[i]);

    RECT cap = {c.left + pad, c.top + S(52), c.left + pad + S(80), c.top + S(80)};
    draw_text(dc, f_small, C_MUTED, L"Hotkey", cap, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    draw_keycaps(dc, g_data.slots[i].hotkey, c.left + pad + S(80), c.top + S(65), !g_data.slots[i].enabled);

    RECT pc = {c.left + pad, c.top + S(90), c.left + pad + S(80), c.top + S(118)};
    draw_text(dc, f_small, C_MUTED, g_data.user[i] ? L"Login" : L"Password", pc, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    RECT sb;
    GetWindowRect(g_ctl[i][F_SETPW], &sb);
    MapWindowPoints(NULL, g_wnd, (POINT *)&sb, 2);
    RECT pv = {c.left + pad + S(80), c.top + S(90), sb.left - S(8), c.top + S(118)};
    if (!g_data.secret[i])
        draw_text(dc, f_body, C_MUTED, L"Not set", pv, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    else if (g_revealed[i])
        draw_text(dc, f_mono, C_TEXT, g_revealed[i], pv, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    else if (g_data.user[i])
        draw_text(dc, f_body, C_MUTED, L"Login saved", pv, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    else
        draw_text(dc, f_body, C_MUTED, L"\x25CF\x25CF\x25CF\x25CF\x25CF\x25CF", pv, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    RECT fc = {c.left + pad, c.top + S(124), c.left + pad + S(80), c.top + S(152)};
    draw_text(dc, f_small, C_MUTED, L"After typing", fc, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    /* "Try it" bar */
    fill_round(dc, &g_test_rect, S(10), C_CARD, C_BORDER);
    RECT tt = {g_test_rect.left + S(14), g_test_rect.top, g_test_rect.left + S(66), g_test_rect.bottom};
    draw_text(dc, f_bold, C_TEXT, L"Try it", tt, DT_LEFT | DT_SINGLELINE | DT_VCENTER);
}

/* Windows 11-style toggle switch (owner-drawn button). */
static void draw_toggle(const DRAWITEMSTRUCT *di, BOOL on) {
    HDC dc = di->hDC;
    RECT r = di->rcItem;
    HWND parent = GetParent(di->hwndItem);
    (void)parent;
    FillRect(dc, &r, di->hwndItem == g_master ? br_bg : br_card);
    int h = S(20), w = S(40);
    int x = r.left + (r.right - r.left - w) / 2, y = r.top + (r.bottom - r.top - h) / 2;
    RECT track = {x, y, x + w, y + h};
    if (on) fill_round(dc, &track, h, C_ACCENT, C_ACCENT);
    else fill_round(dc, &track, h, C_CARD, C_TOGGLE_OFF);
    int k = S(12);
    int kx = on ? track.right - S(4) - k : track.left + S(4);
    int ky = y + (h - k) / 2;
    fill_ellipse(dc, kx, ky, kx + k, ky + k, on ? C_KNOB : C_TOGGLE_OFF, on ? C_KNOB : C_TOGGLE_OFF);
    if (di->itemState & ODS_FOCUS) {
        RECT f = track;
        InflateRect(&f, S(3), S(3));
        DrawFocusRect(dc, &f);
    }
}

/* ================= dialogs ================= */
typedef struct { int slot; } DlgCtx;

static INT_PTR CALLBACK rename_proc(HWND d, UINT msg, WPARAM wp, LPARAM lp) {
    static int slot;
    switch (msg) {
    case WM_INITDIALOG: {
        slot = (int)lp;
        wchar_t label[96], key[64];
        hk_format(g_data.slots[slot].hotkey, key, 64);
        swprintf(label, 96, L"Name for the %ls hotkey:", key);
        SetDlgItemTextW(d, IDC_LABEL, label);
        SendDlgItemMessageW(d, IDC_EDIT, EM_LIMITTEXT, HKV_NAME_MAX, 0);
        SendDlgItemMessageW(d, IDC_EDIT, EM_SETCUEBANNER, TRUE, (LPARAM)L"For example: Work email");
        SetDlgItemTextW(d, IDC_EDIT, g_data.slots[slot].name);
        SendDlgItemMessageW(d, IDC_EDIT, EM_SETSEL, 0, -1);
        SetFocus(GetDlgItem(d, IDC_EDIT));
        return FALSE;
    }
    case WM_COMMAND:
        if (LOWORD(wp) == IDC_EDIT && HIWORD(wp) == EN_CHANGE) {
            wchar_t buf[HKV_NAME_MAX + 2], cnt[16];
            GetDlgItemTextW(d, IDC_EDIT, buf, HKV_NAME_MAX + 2);
            int len = (int)wcslen(buf);
            swprintf(cnt, 16, L"%d/%d", len, HKV_NAME_MAX);
            SetDlgItemTextW(d, IDC_COUNT, cnt);
            /* Trim to test emptiness. */
            BOOL blank = TRUE;
            for (int i = 0; i < len; i++) if (buf[i] != ' ') blank = FALSE;
            EnableWindow(GetDlgItem(d, IDOK), !blank);
            SetDlgItemTextW(d, IDC_ERROR, blank ? L"Please enter a name." : L"");
            return TRUE;
        }
        if (LOWORD(wp) == IDOK) {
            wchar_t buf[HKV_NAME_MAX + 2];
            GetDlgItemTextW(d, IDC_EDIT, buf, HKV_NAME_MAX + 2);
            wchar_t *s = buf;
            while (*s == ' ') s++;
            size_t len = wcslen(s);
            while (len && s[len - 1] == ' ') s[--len] = 0;
            if (!*s) return TRUE;
            wchar_t old[HKV_NAME_MAX + 1];
            lstrcpynW(old, g_data.slots[slot].name, HKV_NAME_MAX + 1);
            lstrcpynW(g_data.slots[slot].name, s, HKV_NAME_MAX + 1);
            if (!save_or_warn()) { lstrcpynW(g_data.slots[slot].name, old, HKV_NAME_MAX + 1); return TRUE; }
            EndDialog(d, IDOK);
            return TRUE;
        }
        if (LOWORD(wp) == IDCANCEL) { EndDialog(d, IDCANCEL); return TRUE; }
        break;
    }
    return FALSE;
}

static void password_dialog_update(HWND d, int slot) {
    BOOL has_pw_text = GetWindowTextLengthW(GetDlgItem(d, IDC_EDIT)) > 0;
    EnableWindow(GetDlgItem(d, IDOK), has_pw_text || g_data.secret[slot] != NULL);
}

static INT_PTR CALLBACK password_proc(HWND d, UINT msg, WPARAM wp, LPARAM lp) {
    static int slot;
    switch (msg) {
    case WM_INITDIALOG: {
        slot = (int)lp;
        wchar_t label[96];
        swprintf(label, 96, L"Login for \x201C%ls\x201D", g_data.slots[slot].name);
        SetDlgItemTextW(d, IDC_LABEL, label);
        SetWindowTextW(d, g_data.secret[slot] ? L"Change login" : L"Set password");
        SendDlgItemMessageW(d, IDC_USER, EM_LIMITTEXT, HKV_USERNAME_MAX, 0);
        SendDlgItemMessageW(d, IDC_USER, EM_SETCUEBANNER, TRUE, (LPARAM)L"Optional, e.g. name@example.com");
        SendDlgItemMessageW(d, IDC_EDIT, EM_LIMITTEXT, HKV_PASSWORD_MAX, 0);
        if (g_data.secret[slot])
            SendDlgItemMessageW(d, IDC_EDIT, EM_SETCUEBANNER, TRUE, (LPARAM)L"Leave blank to keep the current password");
        if (g_data.user[slot]) {
            wchar_t *u = secret_decrypt(g_data.user[slot]);
            if (u) { SetDlgItemTextW(d, IDC_USER, u); secret_free(u); }
        }
        password_dialog_update(d, slot);
        SetFocus(GetDlgItem(d, g_data.secret[slot] ? IDC_EDIT : IDC_USER));
        return FALSE;
    }
    case WM_COMMAND:
        if ((LOWORD(wp) == IDC_EDIT || LOWORD(wp) == IDC_USER) && HIWORD(wp) == EN_CHANGE) {
            password_dialog_update(d, slot);
            SetDlgItemTextW(d, IDC_ERROR, L"");
            return TRUE;
        }
        if (LOWORD(wp) == IDC_SHOWPW) {
            BOOL show = IsDlgButtonChecked(d, IDC_SHOWPW) == BST_CHECKED;
            SendDlgItemMessageW(d, IDC_EDIT, EM_SETPASSWORDCHAR, show ? 0 : 0x25CF, 0);
            InvalidateRect(GetDlgItem(d, IDC_EDIT), NULL, TRUE);
            return TRUE;
        }
        if (LOWORD(wp) == IDOK) {
            wchar_t *pw = calloc(HKV_PASSWORD_MAX + 2, sizeof(wchar_t));
            wchar_t *user = calloc(HKV_USERNAME_MAX + 2, sizeof(wchar_t));
            if (!pw || !user) { free(pw); free(user); return TRUE; }
            GetDlgItemTextW(d, IDC_EDIT, pw, HKV_PASSWORD_MAX + 2);
            GetDlgItemTextW(d, IDC_USER, user, HKV_USERNAME_MAX + 2);
            /* Trim spaces around the username (a common copy-paste accident). */
            wchar_t *u = user;
            while (*u == ' ') u++;
            size_t ul = wcslen(u);
            while (ul && u[ul - 1] == ' ') u[--ul] = 0;
            const wchar_t *err = NULL;
            if (pw[0] || !g_data.secret[slot]) err = password_validate(pw);
            if (!err && wcspbrk(u, L"\t\r\n")) err = L"Usernames can't contain tabs or line breaks.";
            if (err) { SetDlgItemTextW(d, IDC_ERROR, err); secret_free(pw); secret_free(user); return TRUE; }

            wchar_t *enc_pw = pw[0] ? secret_encrypt(pw) : NULL;
            wchar_t *enc_user = u[0] ? secret_encrypt(u) : NULL;
            BOOL enc_failed = (pw[0] && !enc_pw) || (u[0] && !enc_user);
            secret_free(pw);
            secret_free(user);
            SetDlgItemTextW(d, IDC_EDIT, L""); /* don't leave it in the control */
            if (enc_failed) {
                free(enc_pw); free(enc_user);
                SetDlgItemTextW(d, IDC_ERROR, L"Windows couldn't encrypt this login.");
                return TRUE;
            }
            wchar_t *old_pw = g_data.secret[slot], *old_user = g_data.user[slot];
            if (enc_pw) g_data.secret[slot] = enc_pw;
            g_data.user[slot] = enc_user;
            if (!save_or_warn()) {
                g_data.secret[slot] = old_pw; g_data.user[slot] = old_user;
                free(enc_pw); free(enc_user);
                return TRUE;
            }
            if (enc_pw) free(old_pw);
            free(old_user);
            clear_reveal(slot);
            EndDialog(d, IDOK);
            return TRUE;
        }
        if (LOWORD(wp) == IDCANCEL) { EndDialog(d, IDCANCEL); return TRUE; }
        break;
    }
    return FALSE;
}

static Hotkey hotkey_from_control(HWND ctl) {
    LRESULT v = SendMessageW(ctl, HKM_GETHOTKEY, 0, 0);
    unsigned vk = LOBYTE(LOWORD(v)), f = HIBYTE(LOWORD(v));
    Hotkey hk = {0, vk};
    if (f & HOTKEYF_CONTROL) hk.mods |= HKV_MOD_CONTROL;
    if (f & HOTKEYF_SHIFT) hk.mods |= HKV_MOD_SHIFT;
    if (f & HOTKEYF_ALT) hk.mods |= HKV_MOD_ALT;
    return hk;
}

static INT_PTR CALLBACK hotkey_proc(HWND d, UINT msg, WPARAM wp, LPARAM lp) {
    static int slot;
    switch (msg) {
    case WM_INITDIALOG: {
        slot = (int)lp;
        set_suspended(TRUE); /* so pressing an existing hotkey records it instead of typing */
        wchar_t label[96], key[64], cur[96];
        swprintf(label, 96, L"New hotkey for \x201C%ls\x201D:", g_data.slots[slot].name);
        SetDlgItemTextW(d, IDC_LABEL, label);
        hk_format(g_data.slots[slot].hotkey, key, 64);
        swprintf(cur, 96, L"Current: %ls", key);
        SetDlgItemTextW(d, IDC_CURRENT, cur);
        Hotkey hk = g_data.slots[slot].hotkey;
        WORD f = (WORD)(((hk.mods & HKV_MOD_CONTROL) ? HOTKEYF_CONTROL : 0) | ((hk.mods & HKV_MOD_SHIFT) ? HOTKEYF_SHIFT : 0) |
                        ((hk.mods & HKV_MOD_ALT) ? HOTKEYF_ALT : 0));
        SendDlgItemMessageW(d, IDC_HOTKEY, HKM_SETHOTKEY, MAKEWORD(hk.vk, f), 0);
        SetFocus(GetDlgItem(d, IDC_HOTKEY));
        return FALSE;
    }
    case WM_COMMAND:
        if (LOWORD(wp) == IDC_HOTKEY && HIWORD(wp) == EN_CHANGE) {
            Hotkey hk = hotkey_from_control(GetDlgItem(d, IDC_HOTKEY));
            const wchar_t *err = hk.vk ? hk_validate(hk) : L"";
            SetDlgItemTextW(d, IDC_ERROR, err ? err : L"");
            EnableWindow(GetDlgItem(d, IDOK), err == NULL);
            return TRUE;
        }
        if (LOWORD(wp) == IDOK) {
            Hotkey hk = hotkey_from_control(GetDlgItem(d, IDC_HOTKEY));
            const wchar_t *err = hk.vk ? hk_validate(hk) : L"Press a key combination first.";
            if (err) { SetDlgItemTextW(d, IDC_ERROR, err); return TRUE; }
            int dup = hk_find_duplicate(g_data.slots, HKV_SLOTS, slot, hk);
            if (dup >= 0) {
                wchar_t m[96];
                swprintf(m, 96, L"Already used by \x201C%ls\x201D.", g_data.slots[dup].name);
                SetDlgItemTextW(d, IDC_ERROR, m);
                return TRUE;
            }
            Hotkey old = g_data.slots[slot].hotkey;
            g_data.slots[slot].hotkey = hk;
            if (!save_or_warn()) { g_data.slots[slot].hotkey = old; return TRUE; }
            EndDialog(d, IDOK);
            return TRUE;
        }
        if (LOWORD(wp) == IDCANCEL) { EndDialog(d, IDCANCEL); return TRUE; }
        break;
    case WM_DESTROY:
        set_suspended(FALSE);
        break;
    }
    return FALSE;
}

static const int DELAYS[] = {0, 100, 300, 500, 1000};
static const wchar_t *DELAY_NAMES[] = {L"None", L"0.1 seconds", L"0.3 seconds", L"0.5 seconds", L"1 second"};

static BOOL confirm(HWND owner, const wchar_t *title, const wchar_t *text, const wchar_t *action);
static void reset_all_hotkeys(void);
static void delete_all(void);

static INT_PTR CALLBACK settings_proc(HWND d, UINT msg, WPARAM wp, LPARAM lp) {
    (void)lp;
    Settings *s = &g_data.settings;
    switch (msg) {
    case WM_INITDIALOG: {
        CheckDlgButton(d, IDC_S_STARTUP, s->launch_at_startup);
        if (store_is_packaged()) { /* Store apps start with Windows through Windows' own "Startup apps" list */
            ShowWindow(GetDlgItem(d, IDC_S_STARTUP), SW_HIDE);
            ShowWindow(GetDlgItem(d, IDC_S_STARTUPLBL), SW_SHOW);
            ShowWindow(GetDlgItem(d, IDC_S_STARTUPAPPS), SW_SHOW);
        }
        CheckDlgButton(d, IDC_S_MINIMIZED, s->start_minimized);
        CheckDlgButton(d, IDC_S_TRAY, s->close_to_tray);
        CheckDlgButton(d, IDC_S_NOTIFY, s->show_notifications);
        CheckDlgButton(d, IDC_S_PRIORITY, s->priority_mode);
        HWND sp = GetDlgItem(d, IDC_S_SPEED), dl = GetDlgItem(d, IDC_S_DELAY);
        SendMessageW(sp, CB_ADDSTRING, 0, (LPARAM)L"Instant");
        SendMessageW(sp, CB_ADDSTRING, 0, (LPARAM)L"Fast");
        SendMessageW(sp, CB_ADDSTRING, 0, (LPARAM)L"Careful (for picky apps)");
        SendMessageW(sp, CB_SETCURSEL, s->typing_speed, 0);
        int sel = 1;
        for (int i = 0; i < 5; i++) {
            SendMessageW(dl, CB_ADDSTRING, 0, (LPARAM)DELAY_NAMES[i]);
            if (DELAYS[i] == s->start_delay_ms) sel = i;
        }
        SendMessageW(dl, CB_SETCURSEL, sel, 0);
        return TRUE;
    }
    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case IDC_S_OPENDATA:
            CreateDirectoryW(store_dir(), NULL);
            ShellExecuteW(d, L"open", store_visible_dir(), NULL, NULL, SW_SHOWNORMAL);
            return TRUE;
        case IDC_S_STARTUPAPPS:
            ShellExecuteW(d, L"open", L"ms-settings:startupapps", NULL, NULL, SW_SHOWNORMAL);
            return TRUE;
        case IDC_S_RESETKEYS:
            if (confirm(d, L"Reset all hotkeys?", L"Every hotkey goes back to its default key combination. Your passwords and names are kept.", L"Reset"))
                reset_all_hotkeys();
            return TRUE;
        case IDC_S_DELETEALL:
            if (confirm(d, L"Delete everything?", L"All saved passwords, names and settings will be permanently deleted. This can't be undone.", L"Delete all")) {
                delete_all();
                EndDialog(d, IDCANCEL);
            }
            return TRUE;
        case IDOK: {
            Settings old = *s;
            s->launch_at_startup = IsDlgButtonChecked(d, IDC_S_STARTUP) == BST_CHECKED;
            s->start_minimized = IsDlgButtonChecked(d, IDC_S_MINIMIZED) == BST_CHECKED;
            s->close_to_tray = IsDlgButtonChecked(d, IDC_S_TRAY) == BST_CHECKED;
            s->show_notifications = IsDlgButtonChecked(d, IDC_S_NOTIFY) == BST_CHECKED;
            s->priority_mode = IsDlgButtonChecked(d, IDC_S_PRIORITY) == BST_CHECKED;
            s->typing_speed = (int)SendDlgItemMessageW(d, IDC_S_SPEED, CB_GETCURSEL, 0, 0);
            int di = (int)SendDlgItemMessageW(d, IDC_S_DELAY, CB_GETCURSEL, 0, 0);
            s->start_delay_ms = DELAYS[di >= 0 && di < 5 ? di : 1];
            settings_sanitize(s);
            if (!save_or_warn()) { *s = old; return TRUE; }
            if (old.launch_at_startup != s->launch_at_startup && !startup_set(s->launch_at_startup))
                error_box(d, APP_NAME, L"Windows didn't allow changing the startup setting.");
            EndDialog(d, IDOK);
            return TRUE;
        }
        case IDCANCEL: EndDialog(d, IDCANCEL); return TRUE;
        }
        break;
    }
    return FALSE;
}

/* ---- task dialogs ---- */
static BOOL confirm(HWND owner, const wchar_t *title, const wchar_t *text, const wchar_t *action) {
    TASKDIALOG_BUTTON buttons[] = {{IDOK, action}, {IDCANCEL, L"Cancel"}};
    TASKDIALOGCONFIG tc = {0};
    tc.cbSize = sizeof tc;
    tc.hwndParent = owner;
    tc.dwFlags = TDF_POSITION_RELATIVE_TO_WINDOW | TDF_ALLOW_DIALOG_CANCELLATION;
    tc.pszWindowTitle = APP_NAME;
    tc.pszMainIcon = TD_WARNING_ICON;
    tc.pszMainInstruction = title;
    tc.pszContent = text;
    tc.cButtons = 2;
    tc.pButtons = buttons;
    tc.nDefaultButton = IDCANCEL;
    int pressed = IDCANCEL;
    TaskDialogIndirect(&tc, &pressed, NULL, NULL);
    return pressed == IDOK;
}

static HRESULT CALLBACK welcome_cb(HWND h, UINT n, WPARAM wp, LPARAM lp, LONG_PTR ref) {
    (void)lp; (void)ref;
    if (n == TDN_CREATED) SendMessageW(h, TDM_ENABLE_BUTTON, IDOK, FALSE);
    if (n == TDN_VERIFICATION_CLICKED) SendMessageW(h, TDM_ENABLE_BUTTON, IDOK, wp);
    if (n == TDN_HYPERLINK_CLICKED) open_url((const wchar_t *)lp);
    return S_OK;
}

/* First-run welcome + disclaimer. Returns FALSE if the user chose to exit. */
static BOOL show_welcome(void) {
    TASKDIALOG_BUTTON buttons[] = {{IDOK, L"Continue"}, {IDCANCEL, L"Exit"}};
    TASKDIALOGCONFIG tc = {0};
    tc.cbSize = sizeof tc;
    tc.hwndParent = IsWindowVisible(g_wnd) ? g_wnd : NULL;
    tc.hInstance = g_inst;
    tc.dwFlags = TDF_USE_HICON_MAIN | TDF_POSITION_RELATIVE_TO_WINDOW;
    tc.hMainIcon = g_icon_big;
    tc.pszWindowTitle = APP_NAME;
    tc.pszMainInstruction = L"Welcome to " APP_NAME;
    tc.pszContent = APP_DESCRIPTION L"\n\nMade by " APP_AUTHOR L".\n\nDisclaimer: " APP_DISCLAIMER;
    tc.pszVerificationText = L"I understand, and I will use this app at my own discretion and responsibly.";
    tc.cButtons = 2;
    tc.pButtons = buttons;
    tc.pfCallback = welcome_cb;
    tc.cxWidth = 260;
    int pressed = IDCANCEL;
    BOOL checked = FALSE;
    TaskDialogIndirect(&tc, &pressed, NULL, &checked);
    return pressed == IDOK && checked;
}

static HRESULT CALLBACK link_cb(HWND h, UINT n, WPARAM wp, LPARAM lp, LONG_PTR ref) {
    (void)h; (void)wp; (void)ref;
    if (n == TDN_HYPERLINK_CLICKED) open_url((const wchar_t *)lp);
    return S_OK;
}

static void show_about(void) {
    TASKDIALOG_BUTTON buttons[] = {{CMD_DONATE, L"\x2665 Donate to author"}, {IDCLOSE, L"Close"}};
    TASKDIALOGCONFIG tc = {0};
    tc.cbSize = sizeof tc;
    tc.hwndParent = g_wnd;
    tc.hInstance = g_inst;
    tc.dwFlags = TDF_USE_HICON_MAIN | TDF_ENABLE_HYPERLINKS | TDF_POSITION_RELATIVE_TO_WINDOW | TDF_ALLOW_DIALOG_CANCELLATION;
    tc.hMainIcon = g_icon_big;
    tc.pszWindowTitle = L"About " APP_NAME;
    tc.pszMainInstruction = APP_NAME L"  " APP_VERSION;
    tc.pszContent = APP_DESCRIPTION L"\n\nMade by " APP_AUTHOR;
    tc.pszFooterIcon = TD_SHIELD_ICON;
    tc.pszFooter = L"Disclaimer: " APP_DISCLAIMER;
    tc.cButtons = 2;
    tc.pButtons = buttons;
    tc.nDefaultButton = IDCLOSE;
    tc.pfCallback = link_cb;
    tc.cxWidth = 260;
    int pressed = 0;
    TaskDialogIndirect(&tc, &pressed, NULL, NULL);
    if (pressed == CMD_DONATE) open_url(DONATE_URL);
}

static void show_help(void) {
    TASKDIALOGCONFIG tc = {0};
    tc.cbSize = sizeof tc;
    tc.hwndParent = g_wnd;
    tc.hInstance = g_inst;
    tc.dwFlags = TDF_USE_HICON_MAIN | TDF_POSITION_RELATIVE_TO_WINDOW | TDF_ALLOW_DIALOG_CANCELLATION;
    tc.hMainIcon = g_icon_big;
    tc.pszWindowTitle = L"How to use " APP_NAME;
    tc.pszMainInstruction = L"Three steps";
    tc.pszContent =
        L"1.  Pick a hotkey from the list (there are six) and click \x201CSet password...\x201D.\n"
        L"2.  Click where you want it, such as a password box on a website.\n"
        L"3.  Press the hotkey. The password is typed for you.";
    tc.pszExpandedInformation =
        L"\x2022 Default hotkeys: F12, Shift + F12, Ctrl + F12, Alt + F12, Shift + Alt + F12, Ctrl + Alt + F12.\n"
        L"\x2022 To use a different key, click \x201C" L"Change...\x201D next to a hotkey.\n"
        L"\x2022 To rename a hotkey, click the pencil (Rename) next to its name.\n"
        L"\x2022 Add a username to type a whole login: username, Tab, then password.\n"
        L"\x2022 Tick \x201CPress Enter after typing\x201D on a hotkey to submit the form automatically.\n"
        L"\x2022 Click a hotkey's status label for help, such as \x201CKey taken\x201D.\n"
        L"\x2022 Switch between hotkeys with the list at the top, or Ctrl+1 to Ctrl+6.\n"
        L"\x2022 Test a hotkey in the \x201CTry it\x201D box: Tab and Enter show as [Tab] and [Enter].\n"
        L"\x2022 Shortcuts: F1 help, Ctrl+, settings, Esc hide to tray, Ctrl+Q quit.\n"
        L"\x2022 Closing the window keeps the app running in the system tray. Right-click the tray icon to quit.\n"
        L"\x2022 Priority mode (on by default, in Settings) lets your hotkeys work even if another program uses the same keys. Those show \x201COverriding\x201D; click it to see which program.\n"
        L"\x2022 \x201CKey taken\x201D (priority mode off) means another program already uses that combination. Click it to see which program is likely responsible.\n"
        L"\x2022 Apps running as administrator only accept typing if " APP_NAME L" also runs as administrator.";
    tc.pszExpandedControlText = L"Hide tips";
    tc.pszCollapsedControlText = L"Show tips";
    tc.dwCommonButtons = TDCBF_CLOSE_BUTTON;
    tc.cxWidth = 260;
    TaskDialogIndirect(&tc, NULL, NULL, NULL);
}

/* ================= actions ================= */
static void refresh_all(void) {
    apply_hotkeys();
    layout();
}

static void reset_all_hotkeys(void) {
    SlotConfig backup[HKV_SLOTS];
    memcpy(backup, g_data.slots, sizeof backup);
    for (int i = 0; i < HKV_SLOTS; i++) g_data.slots[i].hotkey = HKV_DEFAULT_HOTKEYS[i];
    if (!save_or_warn()) memcpy(g_data.slots, backup, sizeof backup);
    refresh_all();
}

static void delete_all(void) {
    for (int i = 0; i < HKV_SLOTS; i++) {
        clear_reveal(i);
        free(g_data.secret[i]);
        g_data.secret[i] = NULL;
        free(g_data.user[i]);
        g_data.user[i] = NULL;
        slot_defaults(&g_data.slots[i], i);
    }
    int accepted = g_data.settings.disclaimer_accepted;
    BOOL had_startup = g_data.settings.launch_at_startup;
    settings_defaults(&g_data.settings);
    g_data.settings.disclaimer_accepted = accepted;
    if (had_startup) startup_set(FALSE);
    save_or_warn();
    refresh_all();
}

static void toggle_reveal(int i) {
    if (g_revealed[i]) {
        clear_reveal(i);
    } else {
        wchar_t *pw = secret_decrypt(g_data.secret[i]);
        wchar_t *user = g_data.user[i] ? secret_decrypt(g_data.user[i]) : NULL;
        if (pw && user) {
            size_t n = wcslen(user) + wcslen(pw) + 8;
            g_revealed[i] = malloc(n * sizeof(wchar_t));
            if (g_revealed[i]) swprintf(g_revealed[i], n, L"%ls \x21E5 %ls", user, pw);
            secret_free(pw);
        } else {
            g_revealed[i] = pw;
        }
        secret_free(user);
        if (!g_revealed[i]) {
            error_box(g_wnd, APP_NAME, L"This password couldn't be decrypted. It may have been saved by a different Windows user. Please set it again.");
        } else {
            g_reveal_until[i] = GetTickCount() + REVEAL_MS;
            SetTimer(g_wnd, TIMER_REVEAL, 250, NULL);
        }
    }
    sync_controls();
    InvalidateRect(g_wnd, &g_cards[i], FALSE);
}

/* Lower-case names of running programs, for explain_taken(). Caller frees with free_running(). */
static int list_running(wchar_t ***out) {
    int n = 0, cap = 0;
    wchar_t **list = NULL;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap != INVALID_HANDLE_VALUE) {
        PROCESSENTRY32W pe = {sizeof pe};
        for (BOOL ok = Process32FirstW(snap, &pe); ok; ok = Process32NextW(snap, &pe)) {
            if (n == cap) {
                cap = cap ? cap * 2 : 128;
                wchar_t **grown = realloc(list, (size_t)cap * sizeof *list);
                if (!grown) break;
                list = grown;
            }
            CharLowerW(pe.szExeFile);
            list[n] = _wcsdup(pe.szExeFile);
            if (list[n]) n++;
        }
        CloseHandle(snap);
    }
    *out = list;
    return n;
}

static void free_running(wchar_t **list, int n) {
    for (int i = 0; i < n; i++) free(list[i]);
    free(list);
}

enum { BTN_CHANGE = 200, BTN_RETRY };

static void slot_command(int slot, int field);

/* Explains why a hotkey is "Key taken" and offers to change it or try again. */
static void show_taken(int slot) {
    BOOL retried = FALSE;
    while (g_status[slot] == ST_TAKEN) {
        wchar_t **running;
        int nrun = list_running(&running);
        wchar_t *body = malloc(6144 * sizeof(wchar_t));
        if (!body) { free_running(running, nrun); return; }
        explain_taken(g_data.slots[slot].hotkey, (const wchar_t *const *)running, nrun, body, 6144);
        free_running(running, nrun);

        wchar_t key[64], title[128];
        hk_format(g_data.slots[slot].hotkey, key, 64);
        swprintf(title, 128, retried ? L"%ls is still in use" : L"%ls is already in use", key);
        TASKDIALOG_BUTTON buttons[] = {{BTN_CHANGE, L"Change hotkey..."}, {BTN_RETRY, L"Try again"}, {IDCLOSE, L"Close"}};
        TASKDIALOGCONFIG tc = {0};
        tc.cbSize = sizeof tc;
        tc.hwndParent = g_wnd;
        tc.dwFlags = TDF_POSITION_RELATIVE_TO_WINDOW | TDF_ALLOW_DIALOG_CANCELLATION;
        tc.pszWindowTitle = APP_NAME;
        tc.pszMainIcon = TD_WARNING_ICON;
        tc.pszMainInstruction = title;
        tc.pszContent = body;
        tc.cButtons = 3;
        tc.pButtons = buttons;
        tc.nDefaultButton = BTN_CHANGE;
        tc.cxWidth = 300;
        int pressed = IDCLOSE;
        TaskDialogIndirect(&tc, &pressed, NULL, NULL);
        free(body);
        if (pressed == BTN_CHANGE) { slot_command(slot, F_KEY); return; }
        if (pressed != BTN_RETRY) return;
        apply_hotkeys();
        layout();
        retried = TRUE;
    }
    if (retried) notify(APP_NAME, L"The hotkey is free now and ready to use.", FALSE);
}

/* Explains which program's hotkey LAHotkey is overriding in priority mode. */
static void show_override(int slot) {
    wchar_t **running;
    int nrun = list_running(&running);
    wchar_t *body = malloc(6144 * sizeof(wchar_t));
    if (!body) { free_running(running, nrun); return; }
    explain_override(g_data.slots[slot].hotkey, (const wchar_t *const *)running, nrun, body, 6144);
    free_running(running, nrun);
    wchar_t key[64], title[128];
    hk_format(g_data.slots[slot].hotkey, key, 64);
    swprintf(title, 128, L"%ls works, and is overriding another program", key);
    TASKDIALOG_BUTTON buttons[] = {{BTN_CHANGE, L"Change hotkey..."}, {IDCLOSE, L"OK"}};
    TASKDIALOGCONFIG tc = {0};
    tc.cbSize = sizeof tc;
    tc.hwndParent = g_wnd;
    tc.dwFlags = TDF_POSITION_RELATIVE_TO_WINDOW | TDF_ALLOW_DIALOG_CANCELLATION;
    tc.pszWindowTitle = APP_NAME;
    tc.pszMainIcon = TD_INFORMATION_ICON;
    tc.pszMainInstruction = title;
    tc.pszContent = body;
    tc.cButtons = 2;
    tc.pButtons = buttons;
    tc.nDefaultButton = IDCLOSE;
    tc.cxWidth = 300;
    int pressed = IDCLOSE;
    TaskDialogIndirect(&tc, &pressed, NULL, NULL);
    free(body);
    if (pressed == BTN_CHANGE) slot_command(slot, F_KEY);
}

static void show_duplicate(int slot) {
    int other = -1;
    for (int j = 0; j < slot; j++)
        if (hk_equal(g_data.slots[j].hotkey, g_data.slots[slot].hotkey)) other = j;
    wchar_t key[64], body[400];
    hk_format(g_data.slots[slot].hotkey, key, 64);
    swprintf(body, 400, L"\x201C%ls\x201D and \x201C%ls\x201D both use %ls, so only the first one works. Give one of them a "
                        L"different hotkey.", other >= 0 ? g_data.slots[other].name : L"Another hotkey",
             g_data.slots[slot].name, key);
    TASKDIALOG_BUTTON buttons[] = {{BTN_CHANGE, L"Change hotkey..."}, {IDCLOSE, L"Close"}};
    TASKDIALOGCONFIG tc = {0};
    tc.cbSize = sizeof tc;
    tc.hwndParent = g_wnd;
    tc.dwFlags = TDF_POSITION_RELATIVE_TO_WINDOW | TDF_ALLOW_DIALOG_CANCELLATION;
    tc.pszWindowTitle = APP_NAME;
    tc.pszMainIcon = TD_WARNING_ICON;
    tc.pszMainInstruction = L"Two hotkeys use the same keys";
    tc.pszContent = body;
    tc.cButtons = 2;
    tc.pButtons = buttons;
    int pressed = IDCLOSE;
    TaskDialogIndirect(&tc, &pressed, NULL, NULL);
    if (pressed == BTN_CHANGE) slot_command(slot, F_KEY);
}

static void set_master(BOOL on);

/* Clicking a status label does the most helpful thing for that status. */
static void pill_clicked(int slot) {
    switch (g_status[slot]) {
    case ST_TAKEN: show_taken(slot); break;
    case ST_OVERRIDE: show_override(slot); break;
    case ST_DUPLICATE: show_duplicate(slot); break;
    case ST_NOPW: slot_command(slot, F_SETPW); break;
    case ST_OFF: slot_command(slot, F_TOGGLE); break;
    case ST_PAUSED: set_master(TRUE); break;
    default: break;
    }
}

static int pill_at(int x, int y) {
    POINT pt = {x, y};
    for (int i = 0; i < HKV_SLOTS; i++)
        if (g_status[i] != ST_ACTIVE && PtInRect(&g_pills[i], pt)) return i;
    return -1;
}

/* Shows another hotkey in the main window. */
static void select_slot(int slot) {
    if (slot < 0 || slot >= HKV_SLOTS || slot == g_sel) return;
    for (int i = 0; i < HKV_SLOTS; i++) clear_reveal(i);
    g_sel = slot;
    g_data.settings.selected_slot = slot;
    store_save(&g_data); /* best effort: just remembers which hotkey was shown */
    layout();
}

static void slot_command(int slot, int field) {
    switch (field) {
    case F_RENAME:
        if (DialogBoxParamW(g_inst, MAKEINTRESOURCEW(IDD_RENAME), g_wnd, rename_proc, slot) == IDOK) layout();
        break;
    case F_TOGGLE:
        g_data.slots[slot].enabled = !g_data.slots[slot].enabled;
        if (!save_or_warn()) g_data.slots[slot].enabled = !g_data.slots[slot].enabled;
        refresh_all();
        break;
    case F_KEY: {
        INT_PTR r = DialogBoxParamW(g_inst, MAKEINTRESOURCEW(IDD_HOTKEY), g_wnd, hotkey_proc, slot);
        refresh_all(); /* also resumes hotkeys if the dialog was closed any way */
        if (r == IDOK && g_status[slot] == ST_TAKEN) show_taken(slot);
        break;
    }
    case F_SETPW:
        if (DialogBoxParamW(g_inst, MAKEINTRESOURCEW(IDD_PASSWORD), g_wnd, password_proc, slot) == IDOK) {
            refresh_all();
            if (g_status[slot] == ST_TAKEN) show_taken(slot);
        }
        break;
    case F_SHOW:
        toggle_reveal(slot);
        break;
    case F_ENTER:
        g_data.slots[slot].press_enter = !g_data.slots[slot].press_enter;
        if (!save_or_warn()) g_data.slots[slot].press_enter = !g_data.slots[slot].press_enter;
        sync_controls();
        break;
    case F_REMOVE: {
        wchar_t text[160];
        swprintf(text, 160, L"The login saved for \x201C%ls\x201D will be deleted. The hotkey stops working until you add a new one.",
                 g_data.slots[slot].name);
        if (!confirm(g_wnd, L"Remove password?", text, L"Remove")) break;
        wchar_t *old = g_data.secret[slot], *old_user = g_data.user[slot];
        g_data.secret[slot] = NULL;
        g_data.user[slot] = NULL;
        if (!save_or_warn()) { g_data.secret[slot] = old; g_data.user[slot] = old_user; break; }
        free(old);
        free(old_user);
        clear_reveal(slot);
        refresh_all();
        break;
    }
    }
}

static void set_master(BOOL on) {
    g_data.settings.hotkeys_enabled = on;
    if (!save_or_warn()) g_data.settings.hotkeys_enabled = !on;
    apply_hotkeys();
    sync_controls();
    InvalidateRect(g_wnd, NULL, FALSE);
}

/* ================= window ================= */
/* Remembers where the window is, so it reopens in the same place next time. */
static void remember_window_rect(void) {
    WINDOWPLACEMENT wp = {sizeof wp};
    if (!g_wnd || !GetWindowPlacement(g_wnd, &wp)) return;
    RECT r = wp.rcNormalPosition;
    Settings *s = &g_data.settings;
    if (s->win_x == r.left && s->win_y == r.top && s->win_w == r.right - r.left && s->win_h == r.bottom - r.top) return;
    s->win_x = r.left; s->win_y = r.top; s->win_w = r.right - r.left; s->win_h = r.bottom - r.top;
    store_save(&g_data); /* best effort; not worth an error message */
}

/* Gives memory that the hidden window no longer needs back to Windows. */
static void trim_memory(void) { SetProcessWorkingSetSize(GetCurrentProcess(), (SIZE_T)-1, (SIZE_T)-1); }

/* Every way of quitting goes through here, so the window position is saved before the window disappears. */
static void quit_app(void) {
    if (IsWindowVisible(g_wnd) && !IsIconic(g_wnd)) remember_window_rect();
    DestroyWindow(g_wnd);
}

static void hide_to_tray(void) {
    remember_window_rect();
    ShowWindow(g_wnd, SW_HIDE);
    for (int i = 0; i < HKV_SLOTS; i++) clear_reveal(i);
    sync_controls();
    SetWindowTextW(g_test_edit, L"");
    if (!g_data.settings.tray_hint_shown) {
        notify(APP_NAME L" is still running",
               L"Your hotkeys keep working. Click the tray icon to open LAHotkey, or right-click it and choose Quit.", FALSE);
        g_data.settings.tray_hint_shown = 1;
        store_save(&g_data);
    }
    trim_memory();
}

static HWND make_button(const wchar_t *text, int id, DWORD style) {
    HWND h = CreateWindowExW(0, L"BUTTON", text, WS_CHILD | WS_VISIBLE | WS_TABSTOP | style, 0, 0, 10, 10, g_wnd,
                             (HMENU)(INT_PTR)id, g_inst, NULL);
    SendMessageW(h, WM_SETFONT, (WPARAM)f_body, FALSE);
    return h;
}

static void create_controls(void) {
    g_master = make_button(L"", ID_MASTER, BS_OWNERDRAW);
    SetWindowTextW(g_master, L"Hotkeys on");
    for (int i = 0; i < HKV_SLOTS; i++) {
        g_ctl[i][F_RENAME] = make_button(L"Rename", SLOT_ID(i, F_RENAME), BS_PUSHBUTTON);
        g_ctl[i][F_TOGGLE] = make_button(L"Enabled", SLOT_ID(i, F_TOGGLE), BS_OWNERDRAW);
        g_ctl[i][F_KEY] = make_button(L"Change keys...", SLOT_ID(i, F_KEY), BS_PUSHBUTTON);
        g_ctl[i][F_SETPW] = make_button(L"Set password...", SLOT_ID(i, F_SETPW), BS_PUSHBUTTON);
        g_ctl[i][F_SHOW] = make_button(L"Show", SLOT_ID(i, F_SHOW), BS_PUSHBUTTON);
        g_ctl[i][F_REMOVE] = make_button(L"Remove", SLOT_ID(i, F_REMOVE), BS_PUSHBUTTON);
        g_ctl[i][F_ENTER] = make_button(L"Press Enter (submits the form)", SLOT_ID(i, F_ENTER), BS_CHECKBOX);
    }
    g_test_edit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL | ES_PASSWORD,
                                  0, 0, 10, 10, g_wnd, (HMENU)(INT_PTR)ID_TEST_EDIT, g_inst, NULL);
    SendMessageW(g_test_edit, WM_SETFONT, (WPARAM)f_body, FALSE);
    SendMessageW(g_test_edit, EM_SETCUEBANNER, TRUE, (LPARAM)L"Click here, then press a hotkey");
    g_test_show = make_button(L"Show", ID_TEST_SHOW, BS_AUTOCHECKBOX);
    g_picker = CreateWindowExW(0, WC_COMBOBOXW, L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST, 0, 0, 10,
                               200, g_wnd, (HMENU)(INT_PTR)ID_PICKER, g_inst, NULL);
    SendMessageW(g_picker, WM_SETFONT, (WPARAM)f_body, FALSE);
    SetWindowPos(g_picker, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE); /* first in Tab order */

    /* Tooltips for the rename buttons and toggles. */
    g_tooltip = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, NULL, WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX, 0, 0, 0, 0,
                                g_wnd, NULL, g_inst, NULL);
    for (int i = 0; i < HKV_SLOTS; i++) {
        TOOLINFOW ti = {sizeof ti};
        ti.uFlags = TTF_IDISHWND | TTF_SUBCLASS;
        ti.hwnd = g_wnd;
        ti.uId = (UINT_PTR)g_ctl[i][F_RENAME];
        ti.lpszText = L"Rename this hotkey";
        SendMessageW(g_tooltip, TTM_ADDTOOLW, 0, (LPARAM)&ti);
        ti.uId = (UINT_PTR)g_ctl[i][F_TOGGLE];
        ti.lpszText = L"Turn this hotkey on or off";
        SendMessageW(g_tooltip, TTM_ADDTOOLW, 0, (LPARAM)&ti);
        ti.uId = (UINT_PTR)g_ctl[i][F_SHOW];
        ti.lpszText = L"Show the saved login for 8 seconds";
        SendMessageW(g_tooltip, TTM_ADDTOOLW, 0, (LPARAM)&ti);
        ti.uId = (UINT_PTR)g_ctl[i][F_REMOVE];
        ti.lpszText = L"Remove this password";
        SendMessageW(g_tooltip, TTM_ADDTOOLW, 0, (LPARAM)&ti);
        ti.uId = (UINT_PTR)g_ctl[i][F_ENTER];
        ti.lpszText = L"Submit the form automatically: presses Enter right after the password is typed";
        SendMessageW(g_tooltip, TTM_ADDTOOLW, 0, (LPARAM)&ti);
    }
    TOOLINFOW tm = {sizeof tm};
    tm.uFlags = TTF_IDISHWND | TTF_SUBCLASS;
    tm.hwnd = g_wnd;
    tm.uId = (UINT_PTR)g_master;
    tm.lpszText = L"Turn all hotkeys on or off";
    SendMessageW(g_tooltip, TTM_ADDTOOLW, 0, (LPARAM)&tm);
    g_test_clear = make_button(L"Clear", ID_TEST_CLEAR, BS_PUSHBUTTON);
}

static void apply_fonts_to_children(void) {
    for (int i = 0; i < HKV_SLOTS; i++)
        for (int f = 0; f < F_COUNT; f++)
            SendMessageW(g_ctl[i][f], WM_SETFONT, (WPARAM)f_body, FALSE);
    SendMessageW(g_test_edit, WM_SETFONT, (WPARAM)f_body, FALSE);
    SendMessageW(g_test_show, WM_SETFONT, (WPARAM)f_body, FALSE);
    SendMessageW(g_test_clear, WM_SETFONT, (WPARAM)f_body, FALSE);
    SendMessageW(g_picker, WM_SETFONT, (WPARAM)f_body, FALSE);
}

static HMENU build_menu(void) {
    HMENU bar = CreateMenu();
    HMENU file = CreatePopupMenu();
    AppendMenuW(file, MF_STRING, CMD_SETTINGS, L"&Settings...\tCtrl+,");
    AppendMenuW(file, MF_STRING, CMD_HELP, L"&How to use\tF1");
    AppendMenuW(file, MF_SEPARATOR, 0, NULL);
    AppendMenuW(file, MF_STRING, CMD_HIDE, L"&Hide to tray\tEsc");
    AppendMenuW(file, MF_STRING, CMD_EXIT, L"E&xit\tCtrl+Q");
    AppendMenuW(bar, MF_POPUP, (UINT_PTR)file, L"&File");
    AppendMenuW(bar, MF_STRING, CMD_SETTINGS, L"&Settings");
    AppendMenuW(bar, MF_STRING, CMD_HELP, L"&How to use");
    AppendMenuW(bar, MF_STRING, CMD_ABOUT, L"&About");
    MENUITEMINFOW mi = {sizeof mi};
    mi.fMask = MIIM_FTYPE | MIIM_ID | MIIM_STRING;
    mi.fType = MFT_STRING | MFT_RIGHTJUSTIFY;
    mi.wID = CMD_DONATE;
    mi.dwTypeData = L"\x2665 &Donate to author";
    InsertMenuItemW(bar, GetMenuItemCount(bar), TRUE, &mi);
    MENUINFO info = {sizeof info};
    info.fMask = MIM_BACKGROUND;
    info.hbrBack = br_bg; /* light blue menu bar to match the window */
    SetMenuInfo(bar, &info);
    return bar;
}

#define WND_STYLE (WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN)
static void fit_window_to_content(HWND h) {
    RECT r = {0, 0, S(WIN_W), S(WIN_H)};
    AdjustWindowRectExForDpi(&r, WND_STYLE, TRUE, 0, g_dpi);
    SetWindowPos(h, NULL, 0, 0, r.right - r.left, r.bottom - r.top, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
}

static LRESULT CALLBACK wnd_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_TASKBARCREATED && WM_TASKBARCREATED) { tray_add(); return 0; } /* Explorer restarted */
    switch (msg) {
    case WM_CREATE:
        g_wnd = h;
        g_dpi = GetDpiForWindow(h);
        create_fonts();
        create_controls();
        return 0;
    case WM_SIZE:
        if (wp != SIZE_MINIMIZED) layout();
        return 0;
    case WM_DPICHANGED: {
        g_dpi = HIWORD(wp);
        create_fonts();
        apply_fonts_to_children();
        RECT *r = (RECT *)lp;
        SetWindowPos(h, NULL, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
        fit_window_to_content(h);
        layout();
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        RECT rc;
        GetClientRect(h, &rc);
        /* Double-buffered to avoid flicker. */
        HDC mem = CreateCompatibleDC(dc);
        HBITMAP bmp = CreateCompatibleBitmap(dc, rc.right, rc.bottom);
        HGDIOBJ old = SelectObject(mem, bmp);
        paint(mem, &rc);
        BitBlt(dc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
        SelectObject(mem, old);
        DeleteObject(bmp);
        DeleteDC(mem);
        EndPaint(h, &ps);
        return 0;
    }
    case WM_CTLCOLORBTN:
    case WM_CTLCOLORSTATIC: {
        HDC dc = (HDC)wp;
        SetBkMode(dc, TRANSPARENT);
        return (LRESULT)br_card;
    }
    case WM_DRAWITEM: {
        DRAWITEMSTRUCT *di = (DRAWITEMSTRUCT *)lp;
        if (di->CtlID == ID_MASTER) { draw_toggle(di, g_data.settings.hotkeys_enabled); return TRUE; }
        int rel = (int)di->CtlID - ID_SLOT_BASE;
        if (rel >= 0 && rel % 10 == F_TOGGLE) { draw_toggle(di, g_data.slots[rel / 10].enabled); return TRUE; }
        return FALSE;
    }
    case WM_COMMAND: {
        int id = LOWORD(wp);
        if (id >= ID_SLOT_BASE && id < ID_SLOT_BASE + HKV_SLOTS * 10) {
            slot_command((id - ID_SLOT_BASE) / 10, (id - ID_SLOT_BASE) % 10);
            return 0;
        }
        if (id >= CMD_SELECT_BASE && id < CMD_SELECT_BASE + HKV_SLOTS) {
            select_slot(id - CMD_SELECT_BASE);
            return 0;
        }
        switch (id) {
        case ID_PICKER: {
            /* Follow the list however its selection changes (click, keyboard, or closing it). */
            int n = HIWORD(wp);
            if (n == CBN_SELCHANGE || n == CBN_SELENDOK || n == CBN_CLOSEUP || n == CBN_KILLFOCUS) {
                int cur = (int)SendMessageW(g_picker, CB_GETCURSEL, 0, 0);
                if (cur >= 0 && cur != g_sel) select_slot(cur);
                else if (cur < 0) SendMessageW(g_picker, CB_SETCURSEL, g_sel, 0);
            }
            break;
        }
        case ID_MASTER: set_master(!g_data.settings.hotkeys_enabled); break;
        case CMD_TOGGLE_ALL: set_master(!g_data.settings.hotkeys_enabled); break;
        case ID_TEST_SHOW:
            SendMessageW(g_test_edit, EM_SETPASSWORDCHAR, Button_GetCheck(g_test_show) == BST_CHECKED ? 0 : 0x25CF, 0);
            InvalidateRect(g_test_edit, NULL, TRUE);
            break;
        case ID_TEST_CLEAR: SetWindowTextW(g_test_edit, L""); SetFocus(g_test_edit); break;
        case CMD_SETTINGS:
            show_main();
            if (DialogBoxParamW(g_inst, MAKEINTRESOURCEW(IDD_SETTINGS), h, settings_proc, 0) == IDOK) {
                apply_priority_mode();
                layout();
            }
            break;
        case CMD_HELP: show_main(); show_help(); break;
        case CMD_ABOUT: show_main(); show_about(); break;
        case CMD_DONATE: open_url(DONATE_URL); break;
        case CMD_OPEN: show_main(); break;
        case CMD_HIDE: if (g_tray_added) hide_to_tray(); break;
        case CMD_EXIT: quit_app(); break;
        case IDCANCEL: /* Esc */
            if (g_data.settings.close_to_tray && g_tray_added) hide_to_tray();
            break;
        }
        return 0;
    }
    case WM_HOTKEY:
        on_hotkey((int)wp - 1);
        return 0;
    case WM_APP_HOOKKEY:
        on_hotkey((int)wp);
        return 0;
    case WM_LBUTTONUP: {
        int slot = pill_at(GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
        if (slot >= 0) pill_clicked(slot);
        return 0;
    }
    case WM_SETCURSOR:
        if ((HWND)wp == h && LOWORD(lp) == HTCLIENT) {
            POINT pt;
            GetCursorPos(&pt);
            ScreenToClient(h, &pt);
            if (pill_at(pt.x, pt.y) >= 0) { SetCursor(LoadCursorW(NULL, (LPCWSTR)IDC_HAND)); return TRUE; }
        }
        break;
    case WM_APP_TYPED: {
        int slot = (int)wp, result = (int)lp;
        if (result == 0) {
            if (g_data.settings.show_notifications) {
                wchar_t t[128], key[64];
                hk_format(g_data.slots[slot].hotkey, key, 64);
                swprintf(t, 128, L"Typed \x201C%ls\x201D (%ls)", g_data.slots[slot].name, key);
                notify(APP_NAME, t, FALSE);
            }
        } else {
            notify(APP_NAME L" - couldn't type",
                   result == 1 ? L"Windows blocked the typing. The target window may be running as administrator."
                   : result == 2 ? L"Release the hotkey so the password can be typed."
                                 : L"Something went wrong while typing.",
                   TRUE);
        }
        return 0;
    }
    case WM_TIMER:
        if (wp == TIMER_REVEAL) {
            BOOL any = FALSE;
            DWORD now = GetTickCount();
            for (int i = 0; i < HKV_SLOTS; i++) {
                if (!g_revealed[i]) continue;
                if ((LONG)(now - g_reveal_until[i]) >= 0) { clear_reveal(i); InvalidateRect(h, &g_cards[i], FALSE); sync_controls(); }
                else any = TRUE;
            }
            if (!any) KillTimer(h, TIMER_REVEAL);
        }
        return 0;
    case WM_APP_TRAY:
        switch (LOWORD(lp)) {
        case NIN_SELECT:
        case NIN_KEYSELECT:
        case WM_LBUTTONDBLCLK: show_main(); break;
        case WM_CONTEXTMENU: tray_menu(); break;
        }
        return 0;
    case WM_APP_SHOW:
        show_main();
        return 0;
    case WM_CLOSE:
        if (g_data.settings.close_to_tray && g_tray_added) hide_to_tray();
        else quit_app();
        return 0;
    case WM_EXITSIZEMOVE:
        remember_window_rect();
        return 0;
    case WM_SETTINGCHANGE:
    case WM_SYSCOLORCHANGE:
    case WM_THEMECHANGED: {
        /* High Contrast switched on/off: rebuild colors and repaint everything. */
        BOOL was = g_high_contrast;
        init_palette();
        if (was != g_high_contrast || msg == WM_SYSCOLORCHANGE) {
            DeleteObject(br_bg); DeleteObject(br_card);
            br_bg = CreateSolidBrush(C_BG);
            br_card = CreateSolidBrush(C_CARD);
            MENUINFO info = {sizeof info};
            info.fMask = MIM_BACKGROUND;
            info.hbrBack = br_bg;
            SetMenuInfo(GetMenu(h), &info);
            DrawMenuBar(h);
            RedrawWindow(h, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_FRAME);
        }
        break;
    }
    case WM_ENDSESSION:
        if (wp) quit_app();
        return 0;
    case WM_DESTROY:
        hook_stop();
        unregister_all();
        if (g_tray_added) Shell_NotifyIconW(NIM_DELETE, &g_nid);
        for (int i = 0; i < HKV_SLOTS; i++) clear_reveal(i);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

/* Esc hides to tray; Tab / Shift+Tab move focus between controls. Only Tab is routed through the
   dialog manager, so typing letters can never "click" a button by its first letter. */
static BOOL pre_translate(MSG *m) {
    if (m->message != WM_KEYDOWN || GetAncestor(m->hwnd, GA_ROOT) != g_wnd) return FALSE;
    /* While a hotkey is typing into the "Try it" box, show Tab and Enter as symbols instead of
       moving focus, so the whole login (username, Tab, password, Enter) is visible there. */
    if (g_typing && m->hwnd == g_test_edit && (m->wParam == VK_TAB || m->wParam == VK_RETURN)) {
        SendMessageW(g_test_edit, EM_REPLACESEL, TRUE, (LPARAM)(m->wParam == VK_TAB ? L" [Tab] " : L" [Enter]"));
        return TRUE;
    }
    if (m->wParam == VK_ESCAPE) {
        SendMessageW(g_wnd, WM_COMMAND, IDCANCEL, 0);
        return TRUE;
    }
    if (m->wParam == VK_TAB) return IsDialogMessageW(g_wnd, m);
    return FALSE;
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE prev, PWSTR cmd, int show) {
    (void)prev;
    g_inst = inst;

    /* One copy at a time: a second launch just brings the first window forward. */
    HANDLE mutex = CreateMutexW(NULL, TRUE, L"Local\\LAHotkey.SingleInstance");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        HWND other = FindWindowW(WND_CLASS, NULL);
        if (other) {
            DWORD pid = 0;
            GetWindowThreadProcessId(other, &pid);
            AllowSetForegroundWindow(pid);
            PostMessageW(other, WM_APP_SHOW, 0, 0);
        }
        return 0;
    }

    INITCOMMONCONTROLSEX icc = {sizeof icc, ICC_STANDARD_CLASSES | ICC_HOTKEY_CLASS | ICC_LINK_CLASS};
    InitCommonControlsEx(&icc);
    if (font_exists(L"Segoe UI Variable Text")) lstrcpynW(g_font_text, L"Segoe UI Variable Text", LF_FACESIZE);
    if (font_exists(L"Segoe UI Variable Display")) lstrcpynW(g_font_display, L"Segoe UI Variable Display", LF_FACESIZE);

    store_load(&g_data);
    startup_migrate(g_data.settings.launch_at_startup); /* from the app's old name */
    WM_TASKBARCREATED = RegisterWindowMessageW(L"TaskbarCreated");
    init_palette();
    br_bg = CreateSolidBrush(C_BG);
    br_card = CreateSolidBrush(C_CARD);
    g_icon_big = (HICON)LoadImageW(inst, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON, GetSystemMetrics(SM_CXICON) * 2,
                                   GetSystemMetrics(SM_CYICON) * 2, LR_DEFAULTCOLOR);
    g_icon_small = (HICON)LoadImageW(inst, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON),
                                     GetSystemMetrics(SM_CYSMICON), LR_DEFAULTCOLOR);

    WNDCLASSEXW wc = {sizeof wc};
    wc.lpfnWndProc = wnd_proc;
    wc.hInstance = inst;
    wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(IDI_APP));
    wc.hIconSm = g_icon_small;
    wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
    wc.hbrBackground = br_bg;
    wc.lpszClassName = WND_CLASS;
    RegisterClassExW(&wc);

    g_sel = g_data.settings.selected_slot;
    HWND h = CreateWindowExW(0, WND_CLASS, APP_NAME, WND_STYLE, CW_USEDEFAULT, CW_USEDEFAULT,
                             800, 640, NULL, build_menu(), inst, NULL);
    if (!h) return 1;
    fit_window_to_content(h);
    {
        Settings *st = &g_data.settings;
        RECT saved = {st->win_x, st->win_y, st->win_x + st->win_w, st->win_y + st->win_h};
        RECT cur;
        GetWindowRect(h, &cur);
        if (st->win_w > 0 && st->win_h > 0 && MonitorFromRect(&saved, MONITOR_DEFAULTTONULL)) {
            (void)cur;
            SetWindowPos(h, NULL, st->win_x, st->win_y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE); /* fixed size; keep position */
        }
    }
    tray_add();
    apply_priority_mode();
    layout();

    BOOL hidden = wcsstr(cmd, L"--hidden") != NULL || g_data.settings.start_minimized;
    if (!g_data.settings.disclaimer_accepted || !g_tray_added) hidden = FALSE;
    if (!hidden) {
        ShowWindow(h, show == SW_SHOWMINNOACTIVE || show == SW_HIDE ? SW_SHOWNORMAL : show);
        UpdateWindow(h);
    } else {
        trim_memory();
    }
    if (!g_data.settings.disclaimer_accepted) {
        if (!show_welcome()) { DestroyWindow(h); }
        else { g_data.settings.disclaimer_accepted = 1; save_or_warn(); }
    }

    ACCEL keys[3 + HKV_SLOTS] = {
        {FVIRTKEY, VK_F1, CMD_HELP},
        {FVIRTKEY | FCONTROL, VK_OEM_COMMA, CMD_SETTINGS},
        {FVIRTKEY | FCONTROL, 'Q', CMD_EXIT},
    };
    for (int i = 0; i < HKV_SLOTS; i++) keys[3 + i] = (ACCEL){FVIRTKEY | FCONTROL, (WORD)('1' + i), (WORD)(CMD_SELECT_BASE + i)};
    g_accel = CreateAcceleratorTableW(keys, 3 + HKV_SLOTS);

    MSG m;
    while (GetMessageW(&m, NULL, 0, 0) > 0) {
        if (g_accel && TranslateAcceleratorW(g_wnd, g_accel, &m)) continue;
        if (!pre_translate(&m)) {
            TranslateMessage(&m);
            DispatchMessageW(&m);
        }
    }
    if (g_accel) DestroyAcceleratorTable(g_accel);
    free_fonts();
    if (g_measure_dc) DeleteDC(g_measure_dc);
    DeleteObject(br_bg);
    DeleteObject(br_card);
    if (mutex) { ReleaseMutex(mutex); CloseHandle(mutex); }
    return 0;
}
