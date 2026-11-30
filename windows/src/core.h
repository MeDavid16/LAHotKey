/*
 * HotKey Vault - platform-independent core logic (unit-tested on any OS).
 */
#ifndef HKV_CORE_H
#define HKV_CORE_H

#include <stddef.h>
#include <stdint.h>
#include <wchar.h>

#define HKV_SLOTS 6
#define HKV_NAME_MAX 40
#define HKV_PASSWORD_MAX 512

/* Same values as the Windows MOD_* constants used by RegisterHotKey. */
#define HKV_MOD_ALT 0x0001
#define HKV_MOD_CONTROL 0x0002
#define HKV_MOD_SHIFT 0x0004
#define HKV_MOD_WIN 0x0008

#define HKV_VK_F1 0x70
#define HKV_VK_F12 0x7B
#define HKV_VK_F24 0x87
#define HKV_VK_RETURN 0x0D

typedef struct {
    unsigned mods; /* HKV_MOD_* */
    unsigned vk;   /* Windows virtual-key code */
} Hotkey;

typedef enum { SPEED_INSTANT = 0, SPEED_FAST = 1, SPEED_CAREFUL = 2 } TypingSpeed;

typedef struct {
    int hotkeys_enabled;
    int press_enter; /* legacy app-wide setting; only used to migrate older settings files */
    int typing_speed;   /* TypingSpeed */
    int start_delay_ms; /* 0..5000 */
    int launch_at_startup;
    int start_minimized;
    int close_to_tray;
    int show_notifications;
    int disclaimer_accepted;
    int priority_mode; /* override other programs' hotkeys with a keyboard hook */
    int tray_hint_shown; /* the one-time "still running in the tray" notice was shown */
    int win_x, win_y, win_w, win_h; /* last window position and size (0 = not saved yet) */
    int selected_slot; /* hotkey shown in the main window (0-5) */
} Settings;

typedef struct {
    wchar_t name[HKV_NAME_MAX + 1];
    Hotkey hotkey;
    int enabled;
    int press_enter; /* press Enter after typing this hotkey's password */
} SlotConfig;

extern const Hotkey HKV_DEFAULT_HOTKEYS[HKV_SLOTS];

void settings_defaults(Settings *s);
void settings_sanitize(Settings *s);
void slot_defaults(SlotConfig *slot, int index);

/* Name of a supported key ("F12", "K", "Num 3", "Page Up"), or NULL if unsupported. */
const wchar_t *hk_key_name(unsigned vk);

/* "Ctrl + Shift + F12". Returns number of characters written (excluding NUL). */
size_t hk_format(Hotkey hk, wchar_t *out, size_t cap);

/* NULL if usable as a password hotkey, otherwise a short user-facing reason. */
const wchar_t *hk_validate(Hotkey hk);

int hk_equal(Hotkey a, Hotkey b);

/* Returns index of a slot (other than `self`) using the same hotkey, or -1. */
int hk_find_duplicate(const SlotConfig *slots, int count, int self, Hotkey hk);

/* Per-character delay in ms for a typing speed. */
int typing_char_delay(int speed);

/* One keyboard event for SendInput. */
typedef struct {
    uint16_t vk;
    uint16_t scan;
    uint32_t flags; /* KEYEVENTF_UNICODE (4) and/or KEYEVENTF_KEYUP (2) */
} KeyEvent;

#define HKV_KEYEVENTF_KEYUP 0x0002
#define HKV_KEYEVENTF_UNICODE 0x0004

/*
 * Plans the key events to type a UTF-16 string: a Unicode key down/up per code unit
 * (exact characters on any keyboard layout, no escaping), skipping CR/LF/TAB, plus Enter
 * if requested. `group_ends[i]` receives the event index after character i, so callers can
 * pause between characters. Returns the number of events, or -1 if `cap` is too small.
 */
int plan_typing(const uint16_t *text, size_t len, int press_enter, KeyEvent *events, size_t cap,
                int *group_ends, int *group_count);

/*
 * Like plan_typing, but types an optional username first, then Tab, then the password
 * (a full login in one keystroke). With an empty username it is identical to plan_typing.
 */
int plan_login(const uint16_t *user, size_t ulen, const uint16_t *pw, size_t plen, int press_enter, KeyEvent *events,
               size_t cap, int *group_ends, int *group_count);

#define HKV_VK_TAB 0x09
#define HKV_USERNAME_MAX 256

/* True if the password is acceptable (non-empty, <= max, no line breaks or tabs). */
const wchar_t *password_validate(const wchar_t *pw);

#endif
