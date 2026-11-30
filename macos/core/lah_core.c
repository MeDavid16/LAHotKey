#include "lah_core.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#define C LAH_MOD_CONTROL
#define O LAH_MOD_OPTION
#define S LAH_MOD_SHIFT
#define M LAH_MOD_COMMAND

/* macOS virtual key codes */
enum {
    K_RETURN = 0x24, K_TAB = 0x30, K_SPACE = 0x31, K_DELETE = 0x33, K_ESCAPE = 0x35,
    K_F1 = 0x7A, K_F2 = 0x78, K_F3 = 0x63, K_F4 = 0x76, K_F5 = 0x60, K_F6 = 0x61, K_F7 = 0x62, K_F8 = 0x64,
    K_F9 = 0x65, K_F10 = 0x6D, K_F11 = 0x67, K_F12 = 0x6F, K_F13 = 0x69, K_F14 = 0x6B, K_F15 = 0x71,
    K_F16 = 0x6A, K_F17 = 0x40, K_F18 = 0x4F, K_F19 = 0x50, K_F20 = 0x5A,
    K_HOME = 0x73, K_PAGEUP = 0x74, K_FWDDELETE = 0x75, K_END = 0x77, K_PAGEDOWN = 0x79,
    K_LEFT = 0x7B, K_RIGHT = 0x7C, K_DOWN = 0x7D, K_UP = 0x7E,
    K_Q = 0x0C, K_A = 0x00, K_C = 0x08, K_D = 0x02,
};

const LahHotkey LAH_DEFAULT_HOTKEYS[LAH_SLOTS] = {
    {0, K_F12}, {S, K_F12}, {C, K_F12}, {O, K_F12}, {O | S, K_F12}, {C | O, K_F12},
};

typedef struct { unsigned key; const char *name; } KeyName;
static const KeyName KEYS[] = {
    {0x00, "A"}, {0x0B, "B"}, {0x08, "C"}, {0x02, "D"}, {0x0E, "E"}, {0x03, "F"}, {0x05, "G"}, {0x04, "H"},
    {0x22, "I"}, {0x26, "J"}, {0x28, "K"}, {0x25, "L"}, {0x2E, "M"}, {0x2D, "N"}, {0x1F, "O"}, {0x23, "P"},
    {0x0C, "Q"}, {0x0F, "R"}, {0x01, "S"}, {0x11, "T"}, {0x20, "U"}, {0x09, "V"}, {0x0D, "W"}, {0x07, "X"},
    {0x10, "Y"}, {0x06, "Z"},
    {0x1D, "0"}, {0x12, "1"}, {0x13, "2"}, {0x14, "3"}, {0x15, "4"}, {0x17, "5"}, {0x16, "6"}, {0x1A, "7"},
    {0x1C, "8"}, {0x19, "9"},
    {0x52, "Keypad 0"}, {0x53, "Keypad 1"}, {0x54, "Keypad 2"}, {0x55, "Keypad 3"}, {0x56, "Keypad 4"},
    {0x57, "Keypad 5"}, {0x58, "Keypad 6"}, {0x59, "Keypad 7"}, {0x5B, "Keypad 8"}, {0x5C, "Keypad 9"},
    {K_F1, "F1"}, {K_F2, "F2"}, {K_F3, "F3"}, {K_F4, "F4"}, {K_F5, "F5"}, {K_F6, "F6"}, {K_F7, "F7"},
    {K_F8, "F8"}, {K_F9, "F9"}, {K_F10, "F10"}, {K_F11, "F11"}, {K_F12, "F12"}, {K_F13, "F13"},
    {K_F14, "F14"}, {K_F15, "F15"}, {K_F16, "F16"}, {K_F17, "F17"}, {K_F18, "F18"}, {K_F19, "F19"},
    {K_F20, "F20"},
    {K_SPACE, "Space"}, {K_HOME, "Home"}, {K_END, "End"}, {K_PAGEUP, "Page Up"}, {K_PAGEDOWN, "Page Down"},
    {K_FWDDELETE, "Forward Delete"}, {K_LEFT, "Left Arrow"}, {K_RIGHT, "Right Arrow"}, {K_UP, "Up Arrow"},
    {K_DOWN, "Down Arrow"},
};

/* Compact names used in the symbol style. */
static const char *short_name(unsigned key) {
    switch (key) {
    case K_LEFT: return "\xE2\x86\x90";  /* ← */
    case K_RIGHT: return "\xE2\x86\x92"; /* → */
    case K_UP: return "\xE2\x86\x91";    /* ↑ */
    case K_DOWN: return "\xE2\x86\x93";  /* ↓ */
    case K_PAGEUP: return "PgUp";
    case K_PAGEDOWN: return "PgDn";
    case K_FWDDELETE: return "Del";
    default: return lah_key_name(key);
    }
}

const char *lah_key_name(unsigned key) {
    for (size_t i = 0; i < sizeof KEYS / sizeof *KEYS; i++)
        if (KEYS[i].key == key) return KEYS[i].name;
    return NULL;
}

int lah_is_function_key(unsigned key) {
    static const unsigned f[] = {K_F1, K_F2, K_F3, K_F4, K_F5, K_F6, K_F7, K_F8, K_F9, K_F10,
                                 K_F11, K_F12, K_F13, K_F14, K_F15, K_F16, K_F17, K_F18, K_F19, K_F20};
    for (size_t i = 0; i < sizeof f / sizeof *f; i++)
        if (f[i] == key) return 1;
    return 0;
}

typedef struct { char *out; size_t cap, len; } Buf;

static void put(Buf *b, const char *fmt, ...) {
    if (!b->cap || b->len + 1 >= b->cap) return;
    va_list ap;
    va_start(ap, fmt);
    size_t room = b->cap - b->len;
    int n = vsnprintf(b->out + b->len, room, fmt, ap);
    va_end(ap);
    if (n < 0) return;
    if ((size_t)n >= room) {
        /* Truncated: cut back to a whole UTF-8 character. */
        size_t end = b->cap - 1;
        while (end > b->len && (((unsigned char)b->out[end]) & 0xC0) == 0x80) end--;
        b->out[end] = 0;
        b->len = end;
    } else {
        b->len += (size_t)n;
    }
}

size_t lah_format(LahHotkey hk, char *out, size_t cap, int style) {
    Buf b = {out, cap, 0};
    if (cap) out[0] = 0;
    const char *name = style ? lah_key_name(hk.key) : short_name(hk.key);
    if (!name) { put(&b, "Not set"); return b.len; }
    if (style == 0) {
        if (hk.mods & C) put(&b, "\xE2\x8C\x83"); /* ⌃ */
        if (hk.mods & O) put(&b, "\xE2\x8C\xA5"); /* ⌥ */
        if (hk.mods & S) put(&b, "\xE2\x87\xA7"); /* ⇧ */
        if (hk.mods & M) put(&b, "\xE2\x8C\x98"); /* ⌘ */
        put(&b, "%s", name);
    } else {
        if (hk.mods & C) put(&b, "Control + ");
        if (hk.mods & O) put(&b, "Option + ");
        if (hk.mods & S) put(&b, "Shift + ");
        if (hk.mods & M) put(&b, "Command + ");
        put(&b, "%s", name);
    }
    return b.len;
}

const char *lah_validate(LahHotkey hk) {
    if (!lah_key_name(hk.key)) return "That key isn't supported. Use a function key, letter, number, arrow or Space.";
    if ((hk.mods & (C | M)) == (C | M) && hk.key == K_Q) return "Control + Command + Q locks the screen. Pick another combination.";
    if ((hk.mods & (O | M)) == (O | M) && hk.key == K_ESCAPE) return "Option + Command + Escape is Force Quit. Pick another combination.";
    if (!lah_is_function_key(hk.key) && !(hk.mods & (C | O)))
        return "Use Control or Option with this key (Command shortcuts belong to apps), or pick a function key.";
    return NULL;
}

int lah_equal(LahHotkey a, LahHotkey b) { return a.key == b.key && (a.mods & 15u) == (b.mods & 15u); }

int lah_char_delay(int speed) { return speed <= 0 ? 0 : speed == 1 ? 6 : 30; }

/* ---------------- knowledge of who uses which shortcut ---------------- */

typedef struct { unsigned mods, key; const char *action; } Combo;
typedef struct {
    const char *name;
    const char *ids; /* ';'-separated bundle identifiers; "system" = always present */
    const char *fix;
    const Combo *combos;
    int ncombos;
} App;

static const Combo SYSTEM[] = {
    {C, K_UP, "open Mission Control"},        {C, K_DOWN, "show the app's windows"},
    {C, K_LEFT, "move one Space to the left"}, {C, K_RIGHT, "move one Space to the right"},
    {C, K_SPACE, "switch to the previous input source"}, {C | O, K_SPACE, "switch to the next input source"},
    {0, K_F11, "show the desktop"},           {C, K_F2, "move focus to the menu bar"},
    {C, K_F3, "move focus to the Dock"},
};
static const Combo RAYCAST[] = {{O, K_SPACE, "open Raycast"}};
static const Combo ALFRED[] = {{O, K_SPACE, "open Alfred"}};
static const Combo THINGS[] = {{C, K_SPACE, "open Quick Entry"}};
static const Combo RECTANGLE[] = {
    {C | O, K_LEFT, "snap a window to the left half"}, {C | O, K_RIGHT, "snap a window to the right half"},
    {C | O, K_UP, "snap a window to the top half"},    {C | O, K_DOWN, "snap a window to the bottom half"},
    {C | O, K_RETURN, "maximize a window"},             {C | O, K_C, "center a window"},
};
static const Combo MAGNET[] = {
    {C | O, K_LEFT, "snap a window to the left half"}, {C | O, K_RIGHT, "snap a window to the right half"},
    {C | O, K_UP, "snap a window to the top half"},    {C | O, K_DOWN, "snap a window to the bottom half"},
    {C | O, K_RETURN, "maximize a window"},
};

#define N(a) ((int)(sizeof a / sizeof *a))
static const App APPS[] = {
    {"macOS", "system",
     "Open System Settings > Keyboard > Keyboard Shortcuts, find the shortcut and turn it off or change it.", SYSTEM, N(SYSTEM)},
    {"Raycast", "com.raycast.macos", "Raycast Settings > General > Raycast Hotkey.", RAYCAST, N(RAYCAST)},
    {"Alfred", "com.runningwithcrayons.Alfred", "Alfred Preferences > General > Alfred Hotkey.", ALFRED, N(ALFRED)},
    {"Things", "com.culturedcode.ThingsMac", "Things Settings > Quick Entry.", THINGS, N(THINGS)},
    {"Rectangle", "com.knollsoft.Rectangle", "Rectangle's menu-bar icon > Settings > Shortcuts.", RECTANGLE, N(RECTANGLE)},
    {"Magnet", "com.crowdcafe.windowmagnet", "Magnet's menu-bar icon > Settings > Keyboard shortcuts.", MAGNET, N(MAGNET)},
    /* Apps that let users set their own global shortcuts */
    {"Keyboard Maestro", "com.stairways.keyboardmaestro.engine", "Keyboard Maestro: check your macros' hot key triggers.", NULL, 0},
    {"BetterTouchTool", "com.hegenberg.BetterTouchTool", "BetterTouchTool: Keyboard shortcuts.", NULL, 0},
    {"BetterSnapTool", "com.hegenberg.BetterSnapTool", "BetterSnapTool: Settings > Keyboard shortcuts.", NULL, 0},
    {"Hammerspoon", "org.hammerspoon.Hammerspoon", "Hammerspoon: edit your init.lua hotkeys.", NULL, 0},
    {"Karabiner-Elements", "org.pqrs.Karabiner-Elements.Settings;org.pqrs.Karabiner-Menu", "Karabiner: check your rules.", NULL, 0},
    {"CleanShot X", "pl.maketheweb.cleanshotx", "CleanShot X: Settings > Shortcuts.", NULL, 0},
    {"Shottr", "cc.ffitch.shottr", "Shottr: Settings > Hotkeys.", NULL, 0},
    {"Moom", "com.manytricks.Moom", "Moom: Settings > Keyboard.", NULL, 0},
    {"Maccy", "org.p0deje.Maccy", "Maccy: Settings > General > Open.", NULL, 0},
    {"Paste", "com.wiheads.paste", "Paste: Settings > Shortcuts.", NULL, 0},
    {"1Password", "com.1password.1password", "1Password: Settings > General > Keyboard shortcuts.", NULL, 0},
    {"Discord", "com.hnc.Discord", "Discord: User Settings > Keybinds.", NULL, 0},
    {"OBS Studio", "com.obsproject.obs-studio", "OBS: Settings > Hotkeys.", NULL, 0},
    {"Zoom", "us.zoom.xos", "Zoom: Settings > Keyboard Shortcuts.", NULL, 0},
    {"Spotify", "com.spotify.client", "Spotify: Settings > Keyboard shortcuts.", NULL, 0},
};
#define NAPPS N(APPS)

static int app_running(const App *a, const char *const *running, int n) {
    if (strcmp(a->ids, "system") == 0) return 1;
    const char *p = a->ids;
    while (*p) {
        const char *end = strchr(p, ';');
        size_t len = end ? (size_t)(end - p) : strlen(p);
        for (int i = 0; i < n; i++)
            if (running[i] && strlen(running[i]) == len && strncmp(running[i], p, len) == 0) return 1;
        if (!end) break;
        p = end + 1;
    }
    return 0;
}

static const char *app_action(const App *a, LahHotkey hk) {
    for (int i = 0; i < a->ncombos; i++)
        if (a->combos[i].key == hk.key && a->combos[i].mods == (hk.mods & 15u)) return a->combos[i].action;
    return NULL;
}

const char *lah_system_warning(LahHotkey hk) {
    static char msg[200];
    const char *act = app_action(&APPS[0], hk);
    if (!act) return NULL;
    char key[64];
    lah_format(hk, key, sizeof key, 1);
    snprintf(msg, sizeof msg, "macOS normally uses %s to %s, so this hotkey may not reach LAHotkey.", key, act);
    return msg;
}

int lah_explain(LahHotkey hk, const char *const *running, int nrunning, int overriding, char *out, size_t cap) {
    Buf b = {out, cap, 0};
    if (cap) out[0] = 0;
    char key[64];
    lah_format(hk, key, sizeof key, 1);
    int likely = 0;

    if (overriding)
        put(&b, "Another app has also registered %s. Priority mode is on, so LAHotkey catches the key first: your "
                "hotkey works, and the other app's shortcut for this key won't respond while LAHotkey is running. "
                "macOS doesn't reveal which app it is. Here is LAHotkey's best guess:\n\n", key);
    else
        put(&b, "macOS lets only one app use a global hotkey at a time, and it doesn't reveal which app has it. "
                "Here is LAHotkey's best guess:\n\n");

    for (int i = 0; i < NAPPS; i++) {
        const App *a = &APPS[i];
        const char *act = app_action(a, hk);
        if (!act || !app_running(a, running, nrunning)) continue;
        if (strcmp(a->ids, "system") == 0)
            put(&b, "\xE2\x80\xA2 macOS itself uses %s to %s.\n   Fix: %s\n\n", key, act, a->fix);
        else
            put(&b, "\xE2\x80\xA2 Most likely: %s (running now). By default it uses %s to %s.\n   Fix: %s\n\n", a->name, key,
                act, a->fix);
        likely++;
    }
    if (likely == 0) {
        for (int i = 0; i < NAPPS; i++) {
            const App *a = &APPS[i];
            const char *act = app_action(a, hk);
            if (act && !app_running(a, running, nrunning))
                put(&b, "\xE2\x80\xA2 %s uses %s by default to %s. It doesn't appear to be open, but a helper of it may "
                        "still hold the key.\n   Fix: %s\n\n", a->name, key, act, a->fix);
        }
    }
    int others = 0;
    for (int i = 0; i < NAPPS; i++) {
        const App *a = &APPS[i];
        if (a->ncombos || !app_running(a, running, nrunning)) continue;
        if (others++ == 0) put(&b, "\xE2\x80\xA2 These running apps can set their own global shortcuts. Check their settings:\n");
        put(&b, "   \xE2\x80\x93 %s  (%s)\n", a->name, a->fix);
    }
    if (others) put(&b, "\n");
    if (likely == 0 && others == 0)
        put(&b, "\xE2\x80\xA2 No likely app was found. A background utility (window manager, clipboard tool, launcher or "
                "keyboard software) may have claimed it.\n\n");
    if (overriding)
        put(&b, "If you need that app's shortcut, give this hotkey different keys with \xE2\x80\x9C" "Change keys\xE2\x80\x9D, "
                "or turn off priority mode in Settings.");
    else
        put(&b, "To fix it, click \xE2\x80\x9C" "Change keys\xE2\x80\x9D to pick another combination, or turn off the shortcut "
                "in the other app and click \xE2\x80\x9CTry again\xE2\x80\x9D.");
    return likely;
}
