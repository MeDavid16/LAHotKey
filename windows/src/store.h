#ifndef HKV_STORE_H
#define HKV_STORE_H

#include <windows.h>
#include "core.h"

typedef struct {
    Settings settings;
    SlotConfig slots[HKV_SLOTS];
    wchar_t *secret[HKV_SLOTS]; /* DPAPI-encrypted password, base64; NULL if none */
    wchar_t *user[HKV_SLOTS];   /* DPAPI-encrypted optional username, base64; NULL if none */
} AppData;

/* Loads %APPDATA%\LAHotkey\settings.ini (moving it from the old "HotKey Vault" folder if needed) (defaults for anything missing or invalid). */
void store_load(AppData *d);
/* Saves atomically (temp file + rename). Returns FALSE and sets GetLastError on failure. */
BOOL store_save(const AppData *d);
const wchar_t *store_dir(void);
const wchar_t *store_file(void);

/* Encrypts with the current Windows user's key. Returns malloc'd base64 or NULL. */
wchar_t *secret_encrypt(const wchar_t *password);
/* Decrypts; returns malloc'd string the caller must wipe with secret_free, or NULL. */
wchar_t *secret_decrypt(const wchar_t *b64);
void secret_free(wchar_t *s);

/* TRUE when running as a Microsoft Store (MSIX) package. */
BOOL store_is_packaged(void);
/* The folder Explorer should open to show the data file (the package's private copy when packaged). */
const wchar_t *store_visible_dir(void);

/* Start with Windows (HKCU Run key). Does nothing when packaged: there Windows' "Startup apps" setting decides. */
BOOL startup_set(BOOL enable);
/* Removes the old "HotKey Vault" startup entry; re-adds it under the new name if it was on. */
void startup_migrate(BOOL enabled);

#endif
