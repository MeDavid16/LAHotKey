#include "hook.h"
#include "core.h"

#define MAX_KEYS 16
#define REHOOK_MS 30000 /* re-install regularly: stays first in line, and recovers if Windows drops the hook */
#define VK_MENU_MASK 0xE8 /* unassigned key code, used to stop Alt from opening the active app's menu bar */

static CRITICAL_SECTION g_lock;
static BOOL g_lock_ready;
static HookKey g_keys[MAX_KEYS];
static int g_nkeys;
static volatile BYTE g_vk_used[256]; /* fast pre-check: is this key part of any hotkey? */
static HWND g_notify;
static UINT g_msg;
static HANDLE g_thread;
static DWORD g_thread_id;
static HHOOK g_hook;
static volatile LONG g_running;
static BYTE g_swallowed[256]; /* keys whose key-down we swallowed (to also swallow repeats and the key-up) */

static unsigned current_mods(void) {
    unsigned m = 0;
    if (GetAsyncKeyState(VK_CONTROL) & 0x8000) m |= HKV_MOD_CONTROL;
    if (GetAsyncKeyState(VK_SHIFT) & 0x8000) m |= HKV_MOD_SHIFT;
    if (GetAsyncKeyState(VK_MENU) & 0x8000) m |= HKV_MOD_ALT;
    if ((GetAsyncKeyState(VK_LWIN) | GetAsyncKeyState(VK_RWIN)) & 0x8000) m |= HKV_MOD_WIN;
    return m;
}

static BOOL is_modifier(DWORD vk) {
    switch (vk) {
    case VK_SHIFT: case VK_LSHIFT: case VK_RSHIFT:
    case VK_CONTROL: case VK_LCONTROL: case VK_RCONTROL:
    case VK_MENU: case VK_LMENU: case VK_RMENU:
    case VK_LWIN: case VK_RWIN:
        return TRUE;
    default:
        return FALSE;
    }
}

/* Must stay fast: Windows removes hooks that take too long. */
static LRESULT CALLBACK hook_proc(int code, WPARAM wp, LPARAM lp) {
    if (code == HC_ACTION) {
        const KBDLLHOOKSTRUCT *k = (const KBDLLHOOKSTRUCT *)lp;
        DWORD vk = k->vkCode & 0xFF;
        BOOL down = wp == WM_KEYDOWN || wp == WM_SYSKEYDOWN;
        BOOL injected = (k->flags & LLKHF_INJECTED) != 0; /* includes LAHotkey's own typing */
        if (!injected && !is_modifier(vk)) {
            if (!down) {
                if (g_swallowed[vk]) { g_swallowed[vk] = 0; return 1; }
            } else if (g_swallowed[vk]) {
                return 1; /* auto-repeat of a hotkey being held: swallow, don't fire again */
            } else if (g_vk_used[vk]) { /* almost every keystroke stops at this one array lookup */
                unsigned mods = current_mods();
                int slot = -1;
                EnterCriticalSection(&g_lock);
                for (int i = 0; i < g_nkeys; i++)
                    if (g_keys[i].vk == vk && g_keys[i].mods == mods) { slot = g_keys[i].slot; break; }
                LeaveCriticalSection(&g_lock);
                if (slot >= 0) {
                    g_swallowed[vk] = 1;
                    if (mods & (HKV_MOD_ALT | HKV_MOD_WIN)) {
                        /* Without this, releasing Alt would open the active window's menu bar (or Start for Win). */
                        INPUT mask[2] = {0};
                        mask[0].type = mask[1].type = INPUT_KEYBOARD;
                        mask[0].ki.wVk = mask[1].ki.wVk = VK_MENU_MASK;
                        mask[1].ki.dwFlags = KEYEVENTF_KEYUP;
                        SendInput(2, mask, sizeof(INPUT));
                    }
                    PostMessageW(g_notify, g_msg, (WPARAM)slot, 0);
                    return 1; /* swallow: the other program's hotkey never fires */
                }
            }
        }
    }
    return CallNextHookEx(NULL, code, wp, lp);
}

static void install(void) {
    if (g_hook) UnhookWindowsHookEx(g_hook);
    g_hook = SetWindowsHookExW(WH_KEYBOARD_LL, hook_proc, GetModuleHandleW(NULL), 0);
}

static DWORD WINAPI hook_thread(LPVOID arg) {
    HANDLE ready = arg;
    MSG m;
    PeekMessageW(&m, NULL, WM_USER, WM_USER, PM_NOREMOVE); /* create this thread's message queue */
    install();
    InterlockedExchange(&g_running, g_hook != NULL);
    SetEvent(ready);
    UINT_PTR timer = SetTimer(NULL, 0, REHOOK_MS, NULL);
    while (GetMessageW(&m, NULL, 0, 0) > 0) {
        if (m.message == WM_TIMER && m.wParam == timer) install();
    }
    KillTimer(NULL, timer);
    if (g_hook) { UnhookWindowsHookEx(g_hook); g_hook = NULL; }
    InterlockedExchange(&g_running, 0);
    return 0;
}

BOOL hook_start(HWND notify, UINT msg) {
    if (!g_lock_ready) { InitializeCriticalSection(&g_lock); g_lock_ready = TRUE; }
    if (g_thread) return hook_running();
    g_notify = notify;
    g_msg = msg;
    ZeroMemory(g_swallowed, sizeof g_swallowed);
    HANDLE ready = CreateEventW(NULL, TRUE, FALSE, NULL);
    g_thread = CreateThread(NULL, 64 * 1024, hook_thread, ready, STACK_SIZE_PARAM_IS_A_RESERVATION, &g_thread_id);
    if (g_thread) WaitForSingleObject(ready, 3000);
    CloseHandle(ready);
    if (!hook_running()) { hook_stop(); return FALSE; }
    return TRUE;
}

void hook_stop(void) {
    if (!g_thread) return;
    PostThreadMessageW(g_thread_id, WM_QUIT, 0, 0);
    WaitForSingleObject(g_thread, 3000);
    CloseHandle(g_thread);
    g_thread = NULL;
    g_thread_id = 0;
}

BOOL hook_running(void) { return g_running != 0; }

void hook_set_keys(const HookKey *keys, int count) {
    if (!g_lock_ready) { InitializeCriticalSection(&g_lock); g_lock_ready = TRUE; }
    if (count > MAX_KEYS) count = MAX_KEYS;
    EnterCriticalSection(&g_lock);
    for (int i = 0; i < count; i++) g_keys[i] = keys[i];
    g_nkeys = count;
    for (int v = 0; v < 256; v++) g_vk_used[v] = 0;
    for (int i = 0; i < count; i++) g_vk_used[keys[i].vk & 0xFF] = 1;
    LeaveCriticalSection(&g_lock);
}
