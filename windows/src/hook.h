/*
 * Priority mode: a low-level keyboard hook that sees key presses before Windows hands them to
 * other programs' hotkeys, so LAHotkey's hotkeys work even if another program registered them.
 */
#ifndef HKV_HOOK_H
#define HKV_HOOK_H

#include <windows.h>

typedef struct {
    unsigned mods; /* HKV_MOD_* (Ctrl/Shift/Alt) */
    unsigned vk;
    int slot;
} HookKey;

/* Starts the hook on its own thread; matched hotkeys post `msg` (wParam = slot) to `notify`. */
BOOL hook_start(HWND notify, UINT msg);
void hook_stop(void);
BOOL hook_running(void);
/* Replaces the set of hotkeys the hook should catch (empty = let every key through). */
void hook_set_keys(const HookKey *keys, int count);

#endif
