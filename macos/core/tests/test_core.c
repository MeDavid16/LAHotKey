/* Unit tests for the macOS core. Any OS:  cc -std=c11 -Icore core/tests/test_core.c core/lah_core.c && ./a.out */
#include "../lah_core.h"

#include <stdio.h>
#include <string.h>

static int passes, fails;
#define CHECK(c, name)                                                                                                 \
    do {                                                                                                               \
        if (c) passes++;                                                                                               \
        else { fails++; printf("FAIL: %s (line %d)\n", name, __LINE__); }                                              \
    } while (0)

int main(void) {
    char buf[8192];
    const char *words[] = {"F12", "Shift + F12", "Control + F12", "Option + F12", "Option + Shift + F12", "Control + Option + F12"};
    const char *syms[] = {"F12", "\xE2\x87\xA7" "F12", "\xE2\x8C\x83" "F12", "\xE2\x8C\xA5" "F12",
                          "\xE2\x8C\xA5\xE2\x87\xA7" "F12", "\xE2\x8C\x83\xE2\x8C\xA5" "F12"};
    for (int i = 0; i < LAH_SLOTS; i++) {
        lah_format(LAH_DEFAULT_HOTKEYS[i], buf, sizeof buf, 1);
        CHECK(strcmp(buf, words[i]) == 0, "default hotkeys in words");
        lah_format(LAH_DEFAULT_HOTKEYS[i], buf, sizeof buf, 0);
        CHECK(strcmp(buf, syms[i]) == 0, "default hotkeys as symbols");
        CHECK(lah_validate(LAH_DEFAULT_HOTKEYS[i]) == NULL, "defaults valid");
        for (int j = 0; j < i; j++) CHECK(!lah_equal(LAH_DEFAULT_HOTKEYS[i], LAH_DEFAULT_HOTKEYS[j]), "defaults unique");
    }
    LahHotkey k = {LAH_MOD_CONTROL | LAH_MOD_OPTION | LAH_MOD_SHIFT | LAH_MOD_COMMAND, 0x28};
    lah_format(k, buf, sizeof buf, 0);
    CHECK(strcmp(buf, "\xE2\x8C\x83\xE2\x8C\xA5\xE2\x87\xA7\xE2\x8C\x98K") == 0, "Apple modifier order ⌃⌥⇧⌘");
    lah_format((LahHotkey){LAH_MOD_CONTROL, 0x7B}, buf, sizeof buf, 1);
    CHECK(strcmp(buf, "Control + Left Arrow") == 0, "arrow name");
    lah_format((LahHotkey){0, 0x2A}, buf, sizeof buf, 1);
    CHECK(strcmp(buf, "Not set") == 0, "unsupported key");
    lah_format(k, buf, 5, 1);
    CHECK(strlen(buf) <= 4, "format truncates safely");

    CHECK(lah_validate((LahHotkey){0, 0x28}) != NULL, "plain letter rejected");
    CHECK(lah_validate((LahHotkey){LAH_MOD_COMMAND, 0x08}) != NULL, "Command+C rejected (app shortcut)");
    CHECK(lah_validate((LahHotkey){LAH_MOD_COMMAND | LAH_MOD_SHIFT, 0x14}) != NULL, "Shift+Command+3 rejected (screenshot)");
    CHECK(lah_validate((LahHotkey){LAH_MOD_CONTROL | LAH_MOD_COMMAND, 0x0C}) != NULL, "Control+Command+Q rejected (lock)");
    CHECK(lah_validate((LahHotkey){LAH_MOD_OPTION | LAH_MOD_COMMAND, 0x35}) != NULL, "Option+Command+Esc rejected");
    CHECK(lah_validate((LahHotkey){LAH_MOD_CONTROL | LAH_MOD_OPTION, 0x28}) == NULL, "Control+Option+K ok");
    CHECK(lah_validate((LahHotkey){LAH_MOD_COMMAND, 0x6F}) == NULL, "Command+F12 ok");
    CHECK(lah_validate((LahHotkey){0, 0x65}) == NULL, "F9 alone ok");

    CHECK(lah_system_warning((LahHotkey){LAH_MOD_CONTROL, 0x7E}) != NULL, "Control+Up warns (Mission Control)");
    CHECK(strstr(lah_system_warning((LahHotkey){LAH_MOD_CONTROL, 0x7E}), "Mission Control") != NULL, "warning names it");
    CHECK(lah_system_warning((LahHotkey){LAH_MOD_CONTROL, LAH_KEY_F12}) == NULL, "Control+F12 no system warning");

    const char *running[] = {"com.apple.finder", "com.raycast.macos", "com.hnc.Discord"};
    int likely = lah_explain((LahHotkey){LAH_MOD_OPTION, 0x31}, running, 3, 0, buf, sizeof buf);
    CHECK(likely == 1 && strstr(buf, "Most likely: Raycast") && strstr(buf, "Discord") && strstr(buf, "Try again"),
          "Raycast Option+Space identified");
    likely = lah_explain((LahHotkey){LAH_MOD_OPTION, 0x31}, running, 3, 1, buf, sizeof buf);
    CHECK(likely == 1 && strstr(buf, "Priority mode is on") && !strstr(buf, "Try again"), "override wording");
    const char *none[] = {"com.apple.finder"};
    likely = lah_explain((LahHotkey){LAH_MOD_CONTROL | LAH_MOD_OPTION, 0x7B}, none, 1, 0, buf, sizeof buf);
    CHECK(likely == 0 && strstr(buf, "Rectangle") && strstr(buf, "Magnet") && strstr(buf, "doesn't appear to be open"),
          "window managers suggested when not running");
    likely = lah_explain((LahHotkey){LAH_MOD_CONTROL, 0x7E}, none, 1, 0, buf, sizeof buf);
    CHECK(likely == 1 && strstr(buf, "macOS itself uses"), "system shortcut explained");
    likely = lah_explain((LahHotkey){LAH_MOD_CONTROL | LAH_MOD_OPTION, 0x0C}, none, 1, 0, buf, sizeof buf);
    CHECK(likely == 0 && strstr(buf, "No likely app"), "fallback advice");
    char tiny[30];
    lah_explain((LahHotkey){LAH_MOD_OPTION, 0x31}, running, 3, 0, tiny, sizeof tiny);
    CHECK(strlen(tiny) < sizeof tiny, "explanation never overruns its buffer");
    CHECK(lah_char_delay(0) == 0 && lah_char_delay(2) > lah_char_delay(1), "speeds");

    printf("%d passed, %d failed\n", passes, fails);
    return fails ? 1 : 0;
}
