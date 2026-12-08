// Milestone 10 (audit F3): the game opens HKEY_LOCAL_MACHINE\Software\Kodiak
// Interactive\Stratosphere\1.00.000 (string at 0x0054252c) with KEY_ALL_ACCESS
// (0xf003f) for every registry access, all through four helpers:
//   Hook_RegCreateKey     0x0041ab20 create (ECX = PHKEY out-holder, stack args subKey + root)
//   CRegistryKey_Close    0x0041ab60 close + flush (ECX = &handle)
//   CRegistryKey_SetValue 0x0041ab80 RegSetValueExA (ECX = &handle)
//   CRegistryKey_QueryValue 0x0041abb0 RegQueryValueExA (ECX = &handle)
// The three users: player name "My name" (REG_SZ, read at init with the
// GetUserNameA -> "Player" fallbacks, written when changed), "Show Tutorial
// Menu" (REG_DWORD, read at startup, written 0 once dismissed) and
// "KMissionHash<n>" values (REG_DWORD, per-mission cache with defaults).
// On Windows 11 a non-elevated user cannot create HKLM keys: ERROR_ACCESS_DENIED
// leaves the handle 0, so the helpers silently no-op - no crash, but the player
// name never persists and the tutorial menu re-shows every boot.
// With [misc] registryredirect = 1 the HKLM create is redirected to HKCU (the
// subkey path is used as-is). With registryredirect = <name> (review 2026-11-09, 9.2) it
// goes to HKCU\<subkey path>\<name>: a key of its own for a test copy, so test runs
// do not change the values of the real install. The first time that key is created the
// hook copies the values the game would have seen at the stock location into it. The close/set/query helpers operate purely on the
// handle the caller stores, so only the create call (Hook_RegCreateKey 0x0041ab20) needs
// hooking; it is a RE_REPLACE that re-implements the 55-byte wrapper in C.
#pragma once
#include <stdint.h>
#include <string.h>

#define REG_ROOT_HKLM 0x80000002u
#define REG_ROOT_HKCU 0x80000001u

// Pure decision core (unit-tested): where should the create call open the key?
// Only an HKLM request under the redirect flag moves to HKCU; every other root
// (none exist in the binary, but be safe) passes through untouched.
static inline uintptr_t RegFix_Root(int redirect, uintptr_t requested)
{
    if (redirect && requested == REG_ROOT_HKLM)
        return REG_ROOT_HKCU;
    return requested;
}

// [misc] registryredirect: 0/off/no/false (or missing) -> 0; 1/on/yes/true -> 1 (HKCU,
// same path); any other text -> 2 (HKCU, own sub-key) with the name in `name`:
// letters, digits, '_', '-', '.' are kept, every other character becomes '_', at most
// REGFIX_NAME_MAX characters. Pure, unit-tested.
#define REGFIX_NAME_MAX 32
static inline int RegFix_ParseSetting(const char *v, char *name, size_t cap)
{
    static const char *const off[] = {"0", "off", "no", "false"};
    static const char *const on[] = {"1", "on", "yes", "true"};
    if (cap)
        name[0] = 0;
    if (!v || !v[0])
        return 0;
    for (const char *w : off)
        if (_stricmp(v, w) == 0)
            return 0;
    for (const char *w : on)
        if (_stricmp(v, w) == 0)
            return 1;
    size_t n = 0;
    for (; v[n] && n < REGFIX_NAME_MAX && n + 1 < cap; n++) {
        char c = v[n];
        bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
                  c == '_' || c == '-' || c == '.';
        name[n] = ok ? c : '_';
    }
    name[n] = 0;
    return 2;
}

// "<subKey>\<name>" into out. 0 when it does not fit or an input is empty (the caller
// must then NOT fall back to the stock key).
static inline int RegFix_SubKey(const char *subKey, const char *name, char *out, size_t cap)
{
    if (!subKey || !subKey[0] || !name || !name[0])
        return 0;
    size_t a = strlen(subKey), b = strlen(name);
    while (a && subKey[a - 1] == '\\')
        a--;
    if (!a || a + 1 + b + 1 > cap)
        return 0;
    memcpy(out, subKey, a);
    out[a] = '\\';
    memcpy(out + a + 1, name, b + 1);
    return 1;
}
