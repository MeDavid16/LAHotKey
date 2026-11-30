#include "core.h"

#include <string.h>

const Hotkey HKV_DEFAULT_HOTKEYS[HKV_SLOTS] = {
    {0, HKV_VK_F12},
    {HKV_MOD_SHIFT, HKV_VK_F12},
    {HKV_MOD_CONTROL, HKV_VK_F12},
    {HKV_MOD_ALT, HKV_VK_F12},
    {HKV_MOD_SHIFT | HKV_MOD_ALT, HKV_VK_F12},
    {HKV_MOD_CONTROL | HKV_MOD_ALT, HKV_VK_F12},
};

void settings_defaults(Settings *s) {
    s->hotkeys_enabled = 1;
    s->press_enter = 0;
    s->typing_speed = SPEED_FAST;
    s->start_delay_ms = 100;
    s->launch_at_startup = 0;
    s->start_minimized = 0;
    s->close_to_tray = 1;
    s->show_notifications = 0;
    s->disclaimer_accepted = 0;
    s->priority_mode = 1;
    s->tray_hint_shown = 0;
    s->win_x = s->win_y = s->win_w = s->win_h = 0;
    s->selected_slot = 0;
}

static int clamp_bool(int v) { return v ? 1 : 0; }

void settings_sanitize(Settings *s) {
    s->hotkeys_enabled = clamp_bool(s->hotkeys_enabled);
    s->press_enter = clamp_bool(s->press_enter);
    if (s->typing_speed < SPEED_INSTANT || s->typing_speed > SPEED_CAREFUL) s->typing_speed = SPEED_FAST;
    if (s->start_delay_ms < 0) s->start_delay_ms = 0;
    if (s->start_delay_ms > 5000) s->start_delay_ms = 5000;
    s->launch_at_startup = clamp_bool(s->launch_at_startup);
    s->start_minimized = clamp_bool(s->start_minimized);
    s->close_to_tray = clamp_bool(s->close_to_tray);
    s->show_notifications = clamp_bool(s->show_notifications);
    s->disclaimer_accepted = clamp_bool(s->disclaimer_accepted);
    s->priority_mode = clamp_bool(s->priority_mode);
    s->tray_hint_shown = clamp_bool(s->tray_hint_shown);
    if (s->selected_slot < 0 || s->selected_slot >= HKV_SLOTS) s->selected_slot = 0;
    if (s->win_w < 0 || s->win_w > 20000 || s->win_h < 0 || s->win_h > 20000) s->win_w = s->win_h = 0;
}

static void wcopy(wchar_t *dst, const wchar_t *src, size_t cap) {
    size_t i = 0;
    if (cap == 0) return;
    for (; src[i] && i + 1 < cap; i++) dst[i] = src[i];
    dst[i] = 0;
}

void slot_defaults(SlotConfig *slot, int index) {
    static const wchar_t *digits = L"123456";
    wcopy(slot->name, L"Password ?", HKV_NAME_MAX + 1);
    slot->name[9] = digits[index % HKV_SLOTS];
    slot->hotkey = HKV_DEFAULT_HOTKEYS[index % HKV_SLOTS];
    slot->enabled = 1;
    slot->press_enter = 0;
}

const wchar_t *hk_key_name(unsigned vk) {
    static const wchar_t *fkeys[] = {L"F1",  L"F2",  L"F3",  L"F4",  L"F5",  L"F6",  L"F7",  L"F8",
                                     L"F9",  L"F10", L"F11", L"F12", L"F13", L"F14", L"F15", L"F16",
                                     L"F17", L"F18", L"F19", L"F20", L"F21", L"F22", L"F23", L"F24"};
    static const wchar_t *letters[] = {L"A", L"B", L"C", L"D", L"E", L"F", L"G", L"H", L"I",
                                       L"J", L"K", L"L", L"M", L"N", L"O", L"P", L"Q", L"R",
                                       L"S", L"T", L"U", L"V", L"W", L"X", L"Y", L"Z"};
    static const wchar_t *digits[] = {L"0", L"1", L"2", L"3", L"4", L"5", L"6", L"7", L"8", L"9"};
    static const wchar_t *numpad[] = {L"Num 0", L"Num 1", L"Num 2", L"Num 3", L"Num 4",
                                      L"Num 5", L"Num 6", L"Num 7", L"Num 8", L"Num 9"};
    if (vk >= HKV_VK_F1 && vk <= HKV_VK_F24) return fkeys[vk - HKV_VK_F1];
    if (vk >= 'A' && vk <= 'Z') return letters[vk - 'A'];
    if (vk >= '0' && vk <= '9') return digits[vk - '0'];
    if (vk >= 0x60 && vk <= 0x69) return numpad[vk - 0x60];
    switch (vk) {
    case 0x20: return L"Space";
    case 0x21: return L"Page Up";
    case 0x22: return L"Page Down";
    case 0x23: return L"End";
    case 0x24: return L"Home";
    case 0x25: return L"Left";
    case 0x26: return L"Up";
    case 0x27: return L"Right";
    case 0x28: return L"Down";
    case 0x2D: return L"Insert";
    case 0x2E: return L"Delete";
    case 0x13: return L"Pause";
    case 0x91: return L"Scroll Lock";
    default: return NULL;
    }
}

static size_t append(wchar_t *out, size_t pos, size_t cap, const wchar_t *s) {
    while (*s && pos + 1 < cap) out[pos++] = *s++;
    if (cap) out[pos < cap ? pos : cap - 1] = 0;
    return pos;
}

size_t hk_format(Hotkey hk, wchar_t *out, size_t cap) {
    size_t pos = 0;
    const wchar_t *key = hk_key_name(hk.vk);
    if (cap == 0) return 0;
    out[0] = 0;
    if (!key) return append(out, 0, cap, L"Not set");
    /* Order matches the app's labels: Ctrl, Shift, Alt. */
    if (hk.mods & HKV_MOD_CONTROL) pos = append(out, pos, cap, L"Ctrl + ");
    if (hk.mods & HKV_MOD_SHIFT) pos = append(out, pos, cap, L"Shift + ");
    if (hk.mods & HKV_MOD_ALT) pos = append(out, pos, cap, L"Alt + ");
    return append(out, pos, cap, key);
}

static int is_standalone(unsigned vk) { return (vk >= HKV_VK_F1 && vk <= HKV_VK_F24) || vk == 0x13 || vk == 0x91; }

const wchar_t *hk_validate(Hotkey hk) {
    if (hk.mods & HKV_MOD_WIN) return L"Windows key combinations are reserved by Windows. Use Ctrl, Shift or Alt.";
    if (!hk_key_name(hk.vk)) return L"That key isn't supported. Use a function key, letter, number or navigation key.";
    if (!is_standalone(hk.vk) && !(hk.mods & (HKV_MOD_CONTROL | HKV_MOD_ALT)))
        return L"Use Ctrl or Alt with this key, or pick a function key (F1 to F24).";
    if ((hk.mods & HKV_MOD_ALT) && hk.vk == 0x73) return L"Alt + F4 closes windows. Pick another combination.";
    if ((hk.mods & HKV_MOD_ALT) && (hk.mods & HKV_MOD_CONTROL) && hk.vk == 0x2E)
        return L"Ctrl + Alt + Delete is reserved by Windows.";
    return NULL;
}

int hk_equal(Hotkey a, Hotkey b) {
    return a.vk == b.vk && (a.mods & 0x0F) == (b.mods & 0x0F);
}

int hk_find_duplicate(const SlotConfig *slots, int count, int self, Hotkey hk) {
    for (int i = 0; i < count; i++)
        if (i != self && hk_equal(slots[i].hotkey, hk)) return i;
    return -1;
}

int typing_char_delay(int speed) {
    return speed == SPEED_INSTANT ? 0 : speed == SPEED_FAST ? 8 : 35;
}

/* Appends the key events for a UTF-16 string; returns new event count or -1 on overflow. */
static int plan_text(const uint16_t *text, size_t len, KeyEvent *events, size_t n, size_t cap, int *group_ends, int *groups) {
    for (size_t i = 0; i < len; i++) {
        uint16_t u = text[i];
        if (u == '\r' || u == '\n' || u == '\t') continue;
        int pair = (u >= 0xD800 && u <= 0xDBFF && i + 1 < len && text[i + 1] >= 0xDC00 && text[i + 1] <= 0xDFFF);
        int units = pair ? 2 : 1;
        if (n + (size_t)units * 2 > cap) return -1;
        for (int k = 0; k < units; k++) {
            uint16_t cu = text[i + k];
            events[n++] = (KeyEvent){0, cu, HKV_KEYEVENTF_UNICODE};
            events[n++] = (KeyEvent){0, cu, HKV_KEYEVENTF_UNICODE | HKV_KEYEVENTF_KEYUP};
        }
        i += (size_t)units - 1;
        if (group_ends) group_ends[*groups] = (int)n;
        (*groups)++;
    }
    return (int)n;
}

static int plan_key(uint16_t vk, KeyEvent *events, size_t n, size_t cap, int *group_ends, int *groups) {
    if (n + 2 > cap) return -1;
    events[n++] = (KeyEvent){vk, 0, 0};
    events[n++] = (KeyEvent){vk, 0, HKV_KEYEVENTF_KEYUP};
    if (group_ends) group_ends[*groups] = (int)n;
    (*groups)++;
    return (int)n;
}

int plan_login(const uint16_t *user, size_t ulen, const uint16_t *pw, size_t plen, int press_enter, KeyEvent *events,
               size_t cap, int *group_ends, int *group_count) {
    int groups = 0, n = 0;
    if (user && ulen) {
        n = plan_text(user, ulen, events, 0, cap, group_ends, &groups);
        if (n < 0) return -1;
        n = plan_key(HKV_VK_TAB, events, (size_t)n, cap, group_ends, &groups);
        if (n < 0) return -1;
    }
    n = plan_text(pw, plen, events, (size_t)n, cap, group_ends, &groups);
    if (n < 0) return -1;
    if (press_enter) {
        n = plan_key(HKV_VK_RETURN, events, (size_t)n, cap, group_ends, &groups);
        if (n < 0) return -1;
    }
    if (group_count) *group_count = groups;
    return n;
}

int plan_typing(const uint16_t *text, size_t len, int press_enter, KeyEvent *events, size_t cap, int *group_ends,
                int *group_count) {
    return plan_login(NULL, 0, text, len, press_enter, events, cap, group_ends, group_count);
}

const wchar_t *password_validate(const wchar_t *pw) {
    size_t len = 0;
    if (!pw || !pw[0]) return L"Please enter a password.";
    for (; pw[len]; len++)
        if (pw[len] == '\r' || pw[len] == '\n' || pw[len] == '\t') return L"Passwords can't contain line breaks or tabs.";
    if (len > HKV_PASSWORD_MAX) return L"Password is too long (512 characters at most).";
    return NULL;
}
