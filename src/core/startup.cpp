#include "re.h"
#include "selftest.h"
#include "../debug/headless_sim.h"
#include <string.h>

// Sanity check that we are inside the exact strat.exe build this rebuild targets
// (v1.00, linked 1998-05-19 21:51:31 UTC = PE TimeDateStamp 0x3561fee3, SHA-256
// 3fce3790...). Patching any other build would corrupt it.
static bool is_expected_build(void)
{
    HMODULE exe = GetModuleHandleA(0);
    if ((uintptr_t)exe != 0x400000)
        return false;
    IMAGE_DOS_HEADER *dos = (IMAGE_DOS_HEADER *)exe;
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)((uint8_t *)exe + dos->e_lfanew);
    return nt->FileHeader.TimeDateStamp == 0x3561fee3 && nt->OptionalHeader.AddressOfEntryPoint == 0x12a760;
}

// Run marker (review 2.10, 2026-11-10): "strat_re.running" next to strat.exe exists
// while the game runs. re_startup creates it and re_shutdown (DLL_PROCESS_DETACH, i.e.
// ExitProcess) deletes it. A crash, a kill or TerminateProcess (the hang watchdog)
// leaves it behind, so the next start knows the previous run did not end cleanly.
static char g_runMarker[MAX_PATH];

static bool run_marker_path(char *out, size_t cap)
{
    DWORD n = GetModuleFileNameA(0, out, (DWORD)cap);
    if (!n || n >= cap)
        return false;
    char *slash = strrchr(out, '\\');
    static const char name[] = "strat_re.running";
    if (!slash || (size_t)(slash + 1 - out) + sizeof name > cap)
        return false;
    memcpy(slash + 1, name, sizeof name);
    return true;
}

// Returns true when the marker of an earlier run was still there.
static bool run_marker_begin(void)
{
    if (!run_marker_path(g_runMarker, sizeof g_runMarker)) {
        g_runMarker[0] = 0;
        return false;
    }
    bool stale = GetFileAttributesA(g_runMarker) != INVALID_FILE_ATTRIBUTES;
    HANDLE h = CreateFileA(g_runMarker, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_DELETE, 0,
                           CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
    if (h == INVALID_HANDLE_VALUE) {
        re_log("run marker: cannot create %s (%lu)", g_runMarker, GetLastError());
        g_runMarker[0] = 0;
        return stale;
    }
    char line[32];
    int len = wsprintfA(line, "pid=%lu\r\n", GetCurrentProcessId());
    DWORD wrote;
    WriteFile(h, line, (DWORD)len, &wrote, 0);
    CloseHandle(h);
    return stale;
}

void re_shutdown(void)
{
    if (g_runMarker[0])
        DeleteFileA(g_runMarker);
}

void re_startup(void)
{
    re_log("Stratosphere rebuild loader, %d rebuilt functions registered", re_count());
    if (!is_expected_build()) {
        re_log("strat.exe is not the expected v1.00 build - rebuilt code NOT installed");
        return;
    }
    // STRAT_RE_SELFTEST=1 (or a list of addresses): run the differential self-test instead of the
    // game. No hook is installed, so every original function is still intact (tools/test/selftest.ps1).
    char sel[4];
    if (GetEnvironmentVariableA("STRAT_RE_SELFTEST", sel, sizeof sel)) {
        re_log("STRAT_RE_SELFTEST is set: no hooks installed, running the self-test instead of the game");
        if (re_selftest_install() != 0)
            re_log("selftest: could not patch the entry point");
        return;
    }
    re_install_all();
    HeadlessSim_InitIfEnabled();

    // System cursor repair (review 2.10): only after a run that did not end cleanly, or
    // with STRAT_RE_CURSOR_REPAIR=1 (the old reload on every start). Not here under the
    // loader lock: Cursor_RepairSystemCursors runs it on its own thread.
    bool stale = run_marker_begin();
    char rep[4];
    bool force = GetEnvironmentVariableA("STRAT_RE_CURSOR_REPAIR", rep, sizeof rep) && rep[0] == '1';
    if (stale || force) {
        re_log("cursor repair: %s", stale ? "the previous run did not exit cleanly (strat_re.running was left)"
                                          : "STRAT_RE_CURSOR_REPAIR=1");
        void Cursor_RepairSystemCursors(void);
        Cursor_RepairSystemCursors();
    }
}

#ifdef STRAT_STANDALONE
// M127d-10: the two parts of re_startup that the standalone exe DOES want, split out so
// Strat_StandaloneInit (core/standalone_init.cpp) can run them at the same point of its
// sequence without the proxy-only steps (build check, self-test branch, hook install).
// Called only from standalone_init.cpp; docs/standalone_link.md "Start-up of the exe".
void Strat_StandaloneRunMarker(void)
{
    bool stale = run_marker_begin();
    char rep[4];
    bool force = GetEnvironmentVariableA("STRAT_RE_CURSOR_REPAIR", rep, sizeof rep) && rep[0] == '1';
    if (stale || force) {
        re_log("cursor repair: %s", stale ? "the previous run did not exit cleanly (strat_re.running was left)"
                                          : "STRAT_RE_CURSOR_REPAIR=1");
        void Cursor_RepairSystemCursors(void);
        Cursor_RepairSystemCursors();
    }
}

// The DLL_PROCESS_DETACH side of DllMain (re_shutdown): atexit runs it on a clean exit;
// a crash or TerminateProcess leaves the marker, as in the proxy build.
void Strat_StandaloneRunMarkerEnd(void)
{
    re_shutdown();
}
#endif
