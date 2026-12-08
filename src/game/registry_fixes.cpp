// Registry redirect (Milestone 10, audit F3). The game opens every key with
// KEY_ALL_ACCESS under HKLM (0x80000002) - see src/core/registry_fix.h for the
// full table. On Windows 11 without admin the create fails with
// ERROR_ACCESS_DENIED and the handle stays 0, so the helpers silently no-op.
// Hook: RE_REPLACE of the create wrapper Hook_RegCreateKey (0x0041ab20; all 11 sites pass
// root 0x80000002); [misc] registryredirect = 1 redirects it to HKCU,
// registryredirect = <name> to HKCU\<path>\<name> (a test copy's own key, review 9.2).
//
// ABI of Hook_RegCreateKey (decomp/strat_all.asm 0x0041ab20..0x0041ab54):
//   ECX = PHKEY out-holder, stack args (subKey, hRoot), callee-pop 8
//   (RET 0x8), returns EAX = the out-holder. Same shape the audited camera
//   wrappers use, so GCC gets __attribute__((thiscall)) with `out` first.
#include <windows.h>
#include <stdio.h>
#include <stdlib.h> // getenv: STRAT_RE_REGISTRY_REDIRECT
#include "../core/re.h"
#include "../core/config.h"
#include "../core/registry_fix.h"

// Original first 5 bytes at 0x0041ab20 (PUSH ESI; MOV ESI,ECX; MOV ECX,[ESP+0xc]
// operand byte) - re_install_all skips the hook on any mismatch. The literal must
// stay inline: check_hooks.py's parser only matches quoted signature arguments.

int g_regRedirect = -1; // -1 = not parsed yet; 0 stock, 1 HKCU, 2 HKCU + own sub-key
static char g_regName[REGFIX_NAME_MAX + 1];

static void RegRedirect_Init(void)
{
    // Env STRAT_RE_REGISTRY_REDIRECT (same values) wins over the ini key: the headless
    // harness sets it to 0 so the rebuilt pass reads the same key as the 1998 pass,
    // which runs with every hook off (139-fix-1: ShowTutMenu read 0 from the test-copy
    // key vs 1 at HKLM, so the main-menu tour gate differed).
    const char *env = getenv("STRAT_RE_REGISTRY_REDIRECT");
    // 140-ini: default "1" (HKLM is ACCESS_DENIED for a non-elevated user on Windows 11,
    // so the player name and tutorial flag never persist; see docs/deviations.md).
    // strict-1998 = "0" (HKLM); the env variable wins over both.
    const char *ini =
        Config_Strict1998() ? "0" : Config_String("misc", "registryredirect", "1");
    g_regRedirect = RegFix_ParseSetting(env ? env : ini, g_regName, sizeof g_regName);
    re_log("registry: RegistryRedirect=%d%s%s", g_regRedirect, g_regRedirect == 2 ? " sub-key " : "",
           g_regName);
}

// A fresh own sub-key starts with the values the game had at the stock location, so the
// test copy keeps its player name and tutorial flag. The sources are opened READ-ONLY, in
// this order, and the first one that holds values is copied:
//   1. HKLM\<path>            what the unpatched game reads (Windows serves the per-user
//                             virtual store here when the process is virtualized)
//   2. HKCU\Software\Classes\VirtualStore\MACHINE\SOFTWARE\WOW6432Node\<path after "Software\">
//                             the same virtual store by name, for a process that is not
//                             virtualized (an exe with a manifest)
//   3. HKCU\<path>            where registryredirect = 1 kept them
static unsigned RegRedirect_CopyValues(HKEY src, HKEY dst)
{
    unsigned copied = 0;
    for (DWORD i = 0;; i++) {
        char name[256];
        static BYTE data[4096];
        DWORD nameLen = sizeof name, dataLen = sizeof data, type = 0;
        LONG rc = RegEnumValueA(src, i, name, &nameLen, 0, &type, data, &dataLen);
        if (rc == ERROR_NO_MORE_ITEMS)
            break;
        if (rc != ERROR_SUCCESS)
            continue; // a value over 4 KB or a long name: skipped (the game writes none)
        if (RegSetValueExA(dst, name, 0, type, data, dataLen) == ERROR_SUCCESS)
            copied++;
    }
    return copied;
}

static void RegRedirect_Seed(HKEY dst, const char *subKey)
{
    char vs[512] = "";
    static const char sw[] = "Software\\";
    if (_strnicmp(subKey, sw, sizeof sw - 1) == 0)
        snprintf(vs, sizeof vs, "Software\\Classes\\VirtualStore\\MACHINE\\SOFTWARE\\WOW6432Node\\%s",
                 subKey + sizeof sw - 1);
    const struct {
        HKEY root;
        const char *path, *what;
    } srcs[] = {
        {HKEY_LOCAL_MACHINE, subKey, "HKLM"},
        {HKEY_CURRENT_USER, vs, "the HKCU virtual store"},
        {HKEY_CURRENT_USER, subKey, "HKCU"},
    };
    for (const auto &s : srcs) {
        HKEY src;
        if (!s.path[0] || RegOpenKeyExA(s.root, s.path, 0, KEY_READ, &src) != ERROR_SUCCESS)
            continue;
        unsigned copied = RegRedirect_CopyValues(src, dst);
        RegCloseKey(src);
        if (copied) {
            re_log("registry: new sub-key '%s': %u values copied from %s", g_regName, copied, s.what);
            return;
        }
    }
    re_log("registry: new sub-key '%s' starts empty (no stock values found)", g_regName);
}

__attribute__((thiscall)) HKEY *Hook_RegCreateKey(HKEY *out, const char *subKey,
                                                 HKEY hRoot)
{
    DWORD *d = (DWORD *)out;
    // The original dereferences the out-holder UNCONDITIONALLY: 0x0041ab27
    // LEA EAX,[ESI+4], 0x0041ab2a MOV [ESI],0, 0x0041ab39 MOV [EAX],0xffffffff,
    // and 0x0041ab30 PUSH EAX (ESI+4) as lpdwDisposition. A NULL out faults at
    // 0x0041ab2a in the original, so no null guard here (all 11 call sites pass
    // a real holder).
    d[0] = 0;          // handle = 0 until opened
    d[1] = 0xffffffff; // disposition = REG_CREATED_NEW_KEY sentinel
    if (g_regRedirect < 0)
        RegRedirect_Init();
    HKEY root = (HKEY)RegFix_Root(g_regRedirect, (uintptr_t)hRoot);
    if (g_regRedirect == 2 && (uintptr_t)hRoot == REG_ROOT_HKLM) {
        char own[512];
        if (!RegFix_SubKey(subKey, g_regName, own, sizeof own)) {
            // Never fall back to the stock key from a copy that asked for its own.
            re_log("registry: sub-key path too long or empty, key NOT opened");
            return out; // handle 0: the set/query/close helpers no-op, as on access denied
        }
        if (RegCreateKeyExA(root, own, 0, NULL, 0, 0xf003f, NULL, out, d + 1) == ERROR_SUCCESS &&
            d[1] == REG_CREATED_NEW_KEY)
            RegRedirect_Seed(*out, subKey);
        return out;
    }
    RegCreateKeyExA(root, subKey, 0, NULL, 0, 0xf003f, NULL,
                    out, d + 1);
    return out; // original returns the out-holder in EAX
}
RE_REPLACE_SIG(0x0041ab20, Hook_RegCreateKey, "registry", "568bf18b4c");
