/* Unit tests for core.c. Build & run on any OS:  cc -std=c11 -Isrc tests/test_core.c src/core.c && ./a.out */
#include "../src/core.h"
#include "../src/known.h"

#include <stdio.h>
#include <string.h>

static int fails, passes;
#define CHECK(c, name)                                                                                                 \
    do {                                                                                                               \
        if (c) { passes++; } else { fails++; printf("FAIL: %s (line %d)\n", name, __LINE__); }                         \
    } while (0)

static int weq(const wchar_t *a, const wchar_t *b) { return a && b && wcscmp(a, b) == 0; }

int main(void) {
    wchar_t buf[64];
    const wchar_t *expected[HKV_SLOTS] = {L"F12", L"Shift + F12", L"Ctrl + F12", L"Alt + F12", L"Shift + Alt + F12", L"Ctrl + Alt + F12"};
    for (int i = 0; i < HKV_SLOTS; i++) {
        hk_format(HKV_DEFAULT_HOTKEYS[i], buf, 64);
        CHECK(weq(buf, expected[i]), "default hotkey labels");
        CHECK(hk_validate(HKV_DEFAULT_HOTKEYS[i]) == NULL, "defaults are valid");
    }
    SlotConfig slots[HKV_SLOTS];
    for (int i = 0; i < HKV_SLOTS; i++) slot_defaults(&slots[i], i);
    CHECK(weq(slots[0].name, L"Password 1") && weq(slots[5].name, L"Password 6"), "default names");
    CHECK(slots[0].press_enter == 0 && slots[5].press_enter == 0, "Enter off by default for every hotkey");
    for (int i = 0; i < HKV_SLOTS; i++) CHECK(hk_find_duplicate(slots, HKV_SLOTS, i, slots[i].hotkey) == -1, "defaults unique");
    CHECK(hk_find_duplicate(slots, HKV_SLOTS, 0, (Hotkey){HKV_MOD_CONTROL, HKV_VK_F12}) == 2, "duplicate found");

    hk_format((Hotkey){HKV_MOD_CONTROL | HKV_MOD_SHIFT, 'K'}, buf, 64);
    CHECK(weq(buf, L"Ctrl + Shift + K"), "format order Ctrl Shift");
    hk_format((Hotkey){HKV_MOD_ALT, 0x63}, buf, 64);
    CHECK(weq(buf, L"Alt + Num 3"), "numpad name");
    hk_format((Hotkey){0, 0xBA}, buf, 64);
    CHECK(weq(buf, L"Not set"), "unsupported key");
    hk_format((Hotkey){HKV_MOD_CONTROL | HKV_MOD_SHIFT | HKV_MOD_ALT, HKV_VK_F12}, buf, 8);
    CHECK(wcslen(buf) == 7, "format truncates safely");

    CHECK(hk_validate((Hotkey){0, 'A'}) != NULL, "plain letter rejected");
    CHECK(hk_validate((Hotkey){HKV_MOD_SHIFT, 'A'}) != NULL, "shift+letter rejected");
    CHECK(hk_validate((Hotkey){HKV_MOD_CONTROL, 'A'}) == NULL, "ctrl+letter ok");
    CHECK(hk_validate((Hotkey){HKV_MOD_ALT, 0x73}) != NULL, "alt+F4 rejected");
    CHECK(hk_validate((Hotkey){HKV_MOD_CONTROL | HKV_MOD_ALT, 0x2E}) != NULL, "ctrl+alt+del rejected");
    CHECK(hk_validate((Hotkey){HKV_MOD_WIN, HKV_VK_F12}) != NULL, "win key rejected");
    CHECK(hk_validate((Hotkey){0, 0x76}) == NULL, "F7 alone ok");
    CHECK(hk_validate((Hotkey){HKV_MOD_CONTROL, 0xBA}) != NULL, "unsupported key rejected");

    Settings s;
    settings_defaults(&s);
    s.typing_speed = 9; s.start_delay_ms = 99999; s.press_enter = 7;
    settings_sanitize(&s);
    CHECK(s.typing_speed == SPEED_FAST && s.start_delay_ms == 5000 && s.press_enter == 1, "settings sanitized");

    KeyEvent ev[64]; int ends[16], groups = 0;
    const uint16_t pw[] = {'a', '+', '{', '\r', '\n', '\t', 0xD83D, 0xDE00};
    int n = plan_typing(pw, 8, 1, ev, 64, ends, &groups);
    CHECK(n == 2 * 3 + 4 + 2, "event count");
    CHECK(groups == 5, "groups: a + { emoji enter");
    CHECK(ev[2].scan == '+' && ev[2].flags == HKV_KEYEVENTF_UNICODE && ev[3].flags == (HKV_KEYEVENTF_UNICODE | HKV_KEYEVENTF_KEYUP), "unicode down/up");
    CHECK(ev[6].scan == 0xD83D && ev[8].scan == 0xDE00, "surrogate pair kept together");
    CHECK(ev[n - 2].vk == HKV_VK_RETURN && ev[n - 1].flags == HKV_KEYEVENTF_KEYUP, "enter last");
    CHECK(ends[2] == 6 && ends[3] == 10 && ends[4] == 12, "group ends");
    CHECK(plan_typing(pw, 8, 1, ev, 5, NULL, NULL) == -1, "capacity overflow detected");

    CHECK(password_validate(L"") != NULL, "empty password rejected");
    CHECK(password_validate(L"a\tb") != NULL, "tab rejected");
    CHECK(password_validate(L"S3cret+^%~(){}[]") == NULL, "special chars ok");
    CHECK(typing_char_delay(SPEED_INSTANT) == 0 && typing_char_delay(SPEED_CAREFUL) > typing_char_delay(SPEED_FAST), "speeds");

    /* login: username, Tab, password, Enter */
    const uint16_t user[] = {'b', 'o', 'b'}, pw2[] = {'x', 'y'};
    n = plan_login(user, 3, pw2, 2, 1, ev, 64, ends, &groups);
    CHECK(n == 6 + 2 + 4 + 2 && groups == 7, "login event and group count");
    CHECK(ev[6].vk == HKV_VK_TAB && ev[7].flags == HKV_KEYEVENTF_KEYUP, "tab between username and password");
    CHECK(ev[8].scan == 'x' && ev[n - 2].vk == HKV_VK_RETURN, "password then enter");
    CHECK(plan_login(NULL, 0, pw2, 2, 0, ev, 64, NULL, NULL) == 4, "no username = password only");
    CHECK(plan_login(user, 3, pw2, 2, 1, ev, 9, NULL, NULL) == -1, "login overflow detected");

    /* explain_taken */
    static wchar_t msg[8192];
    const wchar_t *running1[] = {L"explorer.exe", L"nvidia overlay.exe", L"discord.exe"};
    int likely = explain_taken((Hotkey){HKV_MOD_ALT, HKV_VK_F12}, running1, 3, msg, 8192);
    CHECK(likely == 1 && wcsstr(msg, L"Most likely: the NVIDIA app") && wcsstr(msg, L"FPS counter"), "NVIDIA Alt+F12 identified");
    CHECK(wcsstr(msg, L"Discord") != NULL, "other running hotkey apps listed");
    CHECK(wcsstr(msg, L"Try again") != NULL, "fix advice included");

    const wchar_t *running2[] = {L"explorer.exe"};
    likely = explain_taken((Hotkey){HKV_MOD_CONTROL | HKV_MOD_SHIFT, 'S'}, running2, 1, msg, 8192);
    CHECK(likely == 0 && wcsstr(msg, L"AMD Software") && wcsstr(msg, L"doesn't appear to be open"), "AMD default suggested when not running");

    likely = explain_taken((Hotkey){0, HKV_VK_F12}, running2, 1, msg, 8192);
    CHECK(likely == 1 && wcsstr(msg, L"reserves F12 for debugging"), "F12 debugger reservation explained");
    likely = explain_taken((Hotkey){HKV_MOD_SHIFT, HKV_VK_F12}, running2, 1, msg, 8192);
    CHECK(likely == 1 && wcsstr(msg, L"Shift + F12"), "Shift+F12 also reserved");

    const wchar_t *running3[] = {L"hotkeyvault.exe"};
    likely = explain_taken((Hotkey){HKV_MOD_CONTROL, HKV_VK_F12}, running3, 1, msg, 8192);
    CHECK(likely == 1 && wcsstr(msg, L"older version of this app"), "old HotKey Vault copy detected");

    likely = explain_taken((Hotkey){HKV_MOD_CONTROL | HKV_MOD_ALT, 'Q'}, running2, 1, msg, 8192);
    CHECK(likely == 0 && wcsstr(msg, L"No likely program"), "fallback advice when nothing matches");

    likely = explain_override((Hotkey){HKV_MOD_ALT, HKV_VK_F12}, running1, 3, msg, 8192);
    CHECK(likely == 1 && wcsstr(msg, L"Priority mode is on") && wcsstr(msg, L"NVIDIA") && wcsstr(msg, L"turn off priority mode"),
          "override explanation names the program and how to undo");
    CHECK(wcsstr(msg, L"Try again") == NULL, "override explanation has no Try again advice");
    Settings ps; settings_defaults(&ps);
    CHECK(ps.priority_mode == 1, "priority mode on by default");

    wchar_t tiny[40];
    explain_taken((Hotkey){HKV_MOD_ALT, HKV_VK_F12}, running1, 3, tiny, 40);
    CHECK(wcslen(tiny) < 40, "explanation never overruns its buffer");

    printf("%d passed, %d failed\n", passes, fails);
    return fails ? 1 : 0;
}
