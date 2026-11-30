#include "known.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#ifdef _WIN32
#define VSWPRINTF _vsnwprintf /* never null-terminates on overflow; handled below */
#else
#define VSWPRINTF vswprintf
#endif

#define A HKV_MOD_ALT
#define C HKV_MOD_CONTROL
#define S HKV_MOD_SHIFT

typedef struct {
    unsigned mods, vk;
    const wchar_t *action;
} KnownCombo;

typedef struct {
    const wchar_t *name;
    const wchar_t *exes; /* ';'-separated, lower-case */
    const wchar_t *fix;
    const KnownCombo *combos;
    int ncombos;
    int any_combo; /* claims whatever hotkeys the user picked (e.g. an older copy of this app) */
} KnownApp;

/* Default shortcuts as published by the vendors. Users may have changed them. */
static const KnownCombo NVIDIA[] = {
    {A, 'Z', L"open the NVIDIA overlay"},     {A, 0x70, L"take a screenshot"},
    {A, 0x71, L"start photo mode"},           {A, 0x72, L"open game filters"},
    {A, 0x77, L"toggle broadcasting"},        {A, 0x78, L"start or stop recording"},
    {A, 0x79, L"save an instant replay"},     {A | S, 0x79, L"turn instant replay on or off"},
    {A, 0x7B, L"show or hide the FPS counter"}, {C | A, 'M', L"toggle the microphone"},
};
static const KnownCombo AMD[] = {
    {A, 'R', L"open the AMD overlay"},        {C | S, 'I', L"take a screenshot"},
    {C | S, 'S', L"save an instant replay"},  {C | S, 'J', L"save a GIF"},
    {C | S, 'U', L"save an in-game replay"},  {C | S, 'E', L"start or stop recording"},
    {C | S, 'C', L"toggle the camera"},       {C | S, 'M', L"record a region"},
    {C | S, 'G', L"toggle live streaming"},   {C | S, 'L', L"toggle performance logging"},
    {C | S, 'O', L"show the performance overlay"}, {A, 'K', L"toggle Radeon Boost"},
    {A, 'L', L"toggle Radeon Anti-Lag"},      {A, 'U', L"toggle Radeon Super Resolution"},
    {0, 0x7A, L"toggle Radeon Chill"},
};
static const KnownCombo POWERTOYS[] = {{A, 0x20, L"open PowerToys Run"}};
static const KnownCombo KEEPASS[] = {{C | A, 'A', L"auto-type a password"}};
static const KnownCombo ONEPASSWORD[] = {{C | S, 0x20, L"open Quick Access"}};

static const KnownApp APPS[] = {
    {L"HotKey Vault (an older version of this app)", L"hotkeyvault.exe;hotkey vault.exe",
     L"Quit it: right-click its tray icon and choose Quit. You can then delete the old file.", NULL, 0, 1},
    {L"the NVIDIA app / GeForce Experience", L"nvidia overlay.exe;nvidia share.exe;nvidia app.exe",
     L"Press Alt + Z to open the NVIDIA overlay, open Settings > Shortcuts, and change or clear it.", NVIDIA,
     (int)(sizeof NVIDIA / sizeof *NVIDIA), 0},
    {L"AMD Software: Adrenalin Edition", L"radeonsoftware.exe;amdrsserv.exe;amdrssrcext.exe",
     L"Open AMD Software, click the gear (Settings) > Hotkeys, and change or turn off that hotkey.", AMD,
     (int)(sizeof AMD / sizeof *AMD), 0},
    {L"Microsoft PowerToys", L"powertoys.exe", L"Open PowerToys Settings and change that tool's shortcut.", POWERTOYS, 1, 0},
    {L"KeePass", L"keepass.exe", L"In KeePass, go to Tools > Options > Integration and change the global auto-type hotkey.",
     KEEPASS, 1, 0},
    {L"1Password", L"1password.exe", L"In 1Password, go to Settings > General and change the Quick Access shortcut.",
     ONEPASSWORD, 1, 0},
    /* Programs that let users set their own global hotkeys (no fixed defaults we can match). */
    {L"Discord", L"discord.exe", L"Discord: User Settings > Keybinds.", NULL, 0, 0},
    {L"OBS Studio", L"obs64.exe;obs32.exe", L"OBS: Settings > Hotkeys.", NULL, 0, 0},
    {L"ShareX", L"sharex.exe", L"ShareX: Hotkey settings.", NULL, 0, 0},
    {L"Greenshot", L"greenshot.exe", L"Greenshot: Preferences > Hotkeys.", NULL, 0, 0},
    {L"Lightshot", L"lightshot.exe", L"Lightshot: Options > Hotkeys.", NULL, 0, 0},
    {L"Snagit", L"snagit32.exe;snagiteditor.exe", L"Snagit: Capture window > Preferences > Hotkeys.", NULL, 0, 0},
    {L"AutoHotkey", L"autohotkey.exe;autohotkey32.exe;autohotkey64.exe;autohotkeyu64.exe;autohotkeyux.exe",
     L"An AutoHotkey script is running; edit or close the script.", NULL, 0, 0},
    {L"Logitech G HUB", L"lghub.exe;lghub_agent.exe", L"G HUB: check key assignments.", NULL, 0, 0},
    {L"Razer Synapse", L"razer synapse 3.exe;razercentral.exe;razer synapse service.exe", L"Synapse: check key bindings.", NULL, 0, 0},
    {L"Corsair iCUE", L"icue.exe", L"iCUE: check key actions.", NULL, 0, 0},
    {L"SteelSeries GG", L"steelseriesgg.exe", L"GG: check its shortcuts.", NULL, 0, 0},
    {L"MSI Afterburner", L"msiafterburner.exe", L"Afterburner: Settings > Hotkeys.", NULL, 0, 0},
    {L"RivaTuner Statistics Server", L"rtss.exe", L"RTSS: Setup > Hotkeys.", NULL, 0, 0},
    {L"Bandicam", L"bdcam.exe", L"Bandicam: check its hotkeys.", NULL, 0, 0},
    {L"Ditto", L"ditto.exe", L"Ditto: Options > Keyboard shortcuts.", NULL, 0, 0},
    {L"Everything", L"everything.exe", L"Everything: Tools > Options > Keyboard.", NULL, 0, 0},
    {L"Zoom", L"zoom.exe", L"Zoom: Settings > Keyboard shortcuts (global shortcuts).", NULL, 0, 0},
    {L"Flow Launcher", L"flow.launcher.exe", L"Flow Launcher: Settings > Hotkey.", NULL, 0, 0},
    {L"DeepL", L"deepl.exe", L"DeepL: Settings > Shortcuts.", NULL, 0, 0},
    {L"KeePassXC", L"keepassxc.exe", L"KeePassXC: Settings > General > Auto-Type.", NULL, 0, 0},
};
#define NAPPS ((int)(sizeof APPS / sizeof *APPS))

static int is_running(const KnownApp *app, const wchar_t *const *running, int n) {
    const wchar_t *p = app->exes;
    while (*p) {
        const wchar_t *end = wcschr(p, L';');
        size_t len = end ? (size_t)(end - p) : wcslen(p);
        for (int i = 0; i < n; i++)
            if (running[i] && wcslen(running[i]) == len && wcsncmp(running[i], p, len) == 0) return 1;
        if (!end) break;
        p = end + 1;
    }
    return 0;
}

static const wchar_t *default_action(const KnownApp *app, Hotkey hk) {
    for (int i = 0; i < app->ncombos; i++)
        if (app->combos[i].vk == hk.vk && app->combos[i].mods == (hk.mods & (A | C | S))) return app->combos[i].action;
    return NULL;
}

typedef struct { wchar_t *out; size_t cap, len; } Out;
static void put(Out *o, const wchar_t *fmt, ...) {
    va_list ap;
    if (o->len + 1 >= o->cap) return;
    va_start(ap, fmt);
    size_t room = o->cap - o->len - 1;
    int n = VSWPRINTF(o->out + o->len, room, fmt, ap);
    va_end(ap);
    if (n >= 0 && (size_t)n < room) o->len += (size_t)n;
    else o->len = o->cap - 1; /* truncated */
    o->out[o->len] = 0;
}

static int explain(Hotkey hk, const wchar_t *const *running, int nrunning, wchar_t *out, size_t cap, int overriding) {
    Out o = {out, cap, 0};
    if (cap) out[0] = 0;
    wchar_t key[64];
    hk_format(hk, key, 64);
    int likely = 0;

    if (overriding)
        put(&o, L"Another program has also registered %ls. Priority mode is on, so LAHotkey catches the key first: "
                L"your hotkey works, and the other program's shortcut for this key won't respond while LAHotkey is "
                L"running. Windows doesn't reveal which program it is. Here is LAHotkey's best guess:\n\n", key);
    else
        put(&o, L"Windows lets only one program use a global hotkey at a time, and it doesn't reveal which "
                L"program has it. Here is LAHotkey's best guess:\n\n");

    /* 1. Running programs that claim this exact combination. */
    for (int i = 0; i < NAPPS; i++) {
        const KnownApp *app = &APPS[i];
        if (!is_running(app, running, nrunning)) continue;
        const wchar_t *act = default_action(app, hk);
        if (app->any_combo) {
            put(&o, L"\x2022 Most likely: %ls is running and is using the same hotkeys.\n   Fix: %ls\n\n", app->name, app->fix);
            likely++;
        } else if (act) {
            put(&o, L"\x2022 Most likely: %ls (running now). By default it uses %ls to %ls.\n   Fix: %ls\n\n", app->name, key,
                act, app->fix);
            likely++;
        }
    }

    /* 2. F12 and Shift + F12 are reserved by Windows for debuggers. */
    if (hk.vk == HKV_VK_F12 && (hk.mods & (A | C)) == 0) {
        put(&o, L"\x2022 Windows reserves %ls for debugging tools. On many PCs (especially ones with Visual Studio or other "
                L"developer tools installed) no app can use it as a hotkey.\n   Fix: choose a different key, such as Ctrl + F12.\n\n",
            key);
        likely++;
    }

    /* 3. Known defaults of programs that aren't running right now. */
    if (likely == 0) {
        for (int i = 0; i < NAPPS; i++) {
            const KnownApp *app = &APPS[i];
            const wchar_t *act = default_action(app, hk);
            if (act && !is_running(app, running, nrunning))
                put(&o, L"\x2022 %ls uses %ls by default to %ls. It doesn't appear to be open, but a background part of it may "
                        L"still hold the key.\n   Fix: %ls\n\n", app->name, key, act, app->fix);
        }
    }

    /* 4. Other running programs that can claim hotkeys. */
    int others = 0;
    for (int i = 0; i < NAPPS; i++) {
        const KnownApp *app = &APPS[i];
        if (app->ncombos || app->any_combo || !is_running(app, running, nrunning)) continue;
        if (others++ == 0) put(&o, L"\x2022 These running programs can set their own hotkeys. Check their shortcut settings:\n");
        put(&o, L"   \x2013 %ls  (%ls)\n", app->name, app->fix);
    }
    if (others) put(&o, L"\n");

    if (likely == 0 && others == 0 && o.len < 400)
        put(&o, L"\x2022 No likely program was found. A background tool (keyboard or mouse software, a screenshot or "
                L"recording tool, or a game launcher) may have claimed it.\n\n");

    if (overriding)
        put(&o, L"If you need that program's shortcut, give this hotkey a different combination with \x201C" L"Change "
                L"hotkey\x201D, or turn off priority mode in Settings.");
    else
        put(&o, L"To fix it, click \x201C" L"Change hotkey\x201D to pick another combination, or turn off the shortcut in the "
                L"other program and click \x201CTry again\x201D.");
    return likely;
}

int explain_taken(Hotkey hk, const wchar_t *const *running, int nrunning, wchar_t *out, size_t cap) {
    return explain(hk, running, nrunning, out, cap, 0);
}

int explain_override(Hotkey hk, const wchar_t *const *running, int nrunning, wchar_t *out, size_t cap) {
    return explain(hk, running, nrunning, out, cap, 1);
}
