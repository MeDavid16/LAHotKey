/*
 * LAHotkey for macOS - core logic in portable C (unit-tested on any OS).
 * Key codes are macOS virtual key codes (kVK_*). Strings are UTF-8.
 */
#ifndef LAH_CORE_H
#define LAH_CORE_H

#include <stddef.h>

#define LAH_SLOTS 6
#define LAH_NAME_MAX 40
#define LAH_PASSWORD_MAX 512
#define LAH_USERNAME_MAX 256

/* Modifier bits (Apple order: Control, Option, Shift, Command). */
#define LAH_MOD_CONTROL 1u
#define LAH_MOD_OPTION 2u
#define LAH_MOD_SHIFT 4u
#define LAH_MOD_COMMAND 8u

#define LAH_KEY_F12 0x6F

typedef struct {
    unsigned mods; /* LAH_MOD_* */
    unsigned key;  /* macOS virtual key code */
} LahHotkey;

/* F12, Shift+F12, Control+F12, Option+F12, Shift+Option+F12, Control+Option+F12 */
extern const LahHotkey LAH_DEFAULT_HOTKEYS[LAH_SLOTS];

/* Display name of a supported key ("F12", "K", "Space", "Left Arrow"), or NULL if unsupported. */
const char *lah_key_name(unsigned key);
int lah_is_function_key(unsigned key);

/* style 0: compact symbols "⌃⌥F12"; style 1: words "Control + Option + F12".
   Returns bytes written (excluding NUL). Always NUL-terminates when cap > 0. */
size_t lah_format(LahHotkey hk, char *out, size_t cap, int style);

/* NULL if usable as a hotkey, else a short user-facing reason. */
const char *lah_validate(LahHotkey hk);

/* NULL, or a warning that macOS itself normally uses this combination. */
const char *lah_system_warning(LahHotkey hk);

int lah_equal(LahHotkey a, LahHotkey b);

/* Per-character typing delay (ms) for speed 0 (instant), 1 (fast), 2 (careful). */
int lah_char_delay(int speed);

/*
 * Explains why a hotkey is unavailable ("Key taken", overriding = 0) or what priority mode is
 * overriding (overriding = 1). `running` holds bundle identifiers of running apps.
 * Returns the number of likely culprits found among running apps.
 */
int lah_explain(LahHotkey hk, const char *const *running, int nrunning, int overriding, char *out, size_t cap);

#endif
