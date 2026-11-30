/*
 * Knowledge of which programs commonly claim global hotkeys, used to explain "Key taken".
 * Windows has no API that reveals which program owns a hotkey, so LAHotkey combines this list
 * with the programs currently running to make an informed guess. Portable and unit-tested.
 */
#ifndef HKV_KNOWN_H
#define HKV_KNOWN_H

#include "core.h"

/*
 * Writes a plain-language explanation for why `hk` could not be registered.
 * `running` holds lower-case executable names of running processes (e.g. "discord.exe").
 * Returns the number of likely culprits found among running programs (0 = only general advice).
 */
int explain_taken(Hotkey hk, const wchar_t *const *running, int nrunning, wchar_t *out, size_t cap);

/* Same analysis, worded for priority mode: LAHotkey is overriding the other program's use of the key. */
int explain_override(Hotkey hk, const wchar_t *const *running, int nrunning, wchar_t *out, size_t cap);

#endif
