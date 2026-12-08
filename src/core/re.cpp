#include "re.h"
#include <tlhelp32.h>
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

static re_replacement *g_list = 0;
static FILE *g_log = 0;
static CRITICAL_SECTION g_log_cs;
static volatile LONG g_log_state = 0; // 0 = not set up, 1 = being set up, 2 = ready
static bool g_log_rotated = false;

// Review 4.3 (2026-11-10): the diagnostic files live next to strat.exe, not in the
// current directory (stray copies collected in the repo root). Falls back to the
// bare name when the module path cannot be read or is too long.
extern "C" const char *re_exe_dir_file(const char *name, char *out, size_t cap)
{
    DWORD n = GetModuleFileNameA(0, out, (DWORD)cap);
    char *slash = (n && n < cap) ? strrchr(out, '\\') : 0;
    size_t len = strlen(name) + 1;
    if (!slash || (size_t)(slash + 1 - out) + len > cap) {
        if (len > cap)
            len = cap;
        memcpy(out, name, len);
        out[len - 1] = 0;
        return out;
    }
    memcpy(slash + 1, name, len);
    return out;
}

// The whole value of an environment variable, any length (malloc'ed; free() it), or
// NULL when it is not set. Review 4.3: fixed buffers dropped long lists silently.
extern "C" char *re_env_dup(const char *name)
{
    for (int tries = 0; tries < 4; tries++) {
        DWORD need = GetEnvironmentVariableA(name, 0, 0); // size including the NUL
        if (!need)
            return 0;
        char *buf = (char *)malloc(need);
        if (!buf)
            return 0;
        DWORD got = GetEnvironmentVariableA(name, buf, need);
        if (got && got < need)
            return buf;
        free(buf); // changed in between (another thread): ask again
    }
    return 0;
}

// Sets up the log lock once. DllMain calls it first (re_log_init); the interlocked
// guard keeps it right for programs that call re_log without DllMain (unit tests).
extern "C" void re_log_init(void)
{
    if (g_log_state == 2)
        return;
    if (InterlockedCompareExchange(&g_log_state, 1, 0) == 0) {
        InitializeCriticalSection(&g_log_cs);
        InterlockedExchange(&g_log_state, 2);
        return;
    }
    while (g_log_state != 2)
        Sleep(0);
}

extern "C" void re_log(const char *fmt, ...)
{
    re_log_init();
    EnterCriticalSection(&g_log_cs);
    if (!g_log) {
        char path[MAX_PATH], prev[MAX_PATH];
        re_exe_dir_file("strat_re.log", path, sizeof path);
        if (!g_log_rotated) {
            // Keep the previous run's log (a crash log is otherwise gone after the next
            // start): strat_re.log -> strat_re.prev.log, replacing an older one.
            g_log_rotated = true;
            re_exe_dir_file("strat_re.prev.log", prev, sizeof prev);
            MoveFileExA(path, prev, MOVEFILE_REPLACE_EXISTING);
        }
        g_log = fopen(path, "w");
    }
    if (g_log) {
        SYSTEMTIME t;
        GetLocalTime(&t);
        fprintf(g_log, "%02d:%02d:%02d.%03d ", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
        va_list ap;
        va_start(ap, fmt);
        vfprintf(g_log, fmt, ap);
        va_end(ap);
        fputc('\n', g_log);
        fflush(g_log);
    }
    LeaveCriticalSection(&g_log_cs);
}

extern "C" void Strat_Fault(uint32_t va)
{
    re_log("Strat_Fault: original faults at %08x (rebuilt path reproduces the crash)", (unsigned)va);
    // An external call the compiler cannot remove. No exception parameters: the
    // data address of the original fault is in the caller's comment, not here.
    RaiseException(EXCEPTION_ACCESS_VIOLATION, EXCEPTION_NONCONTINUABLE, 0, 0);
    TerminateProcess(GetCurrentProcess(), EXCEPTION_ACCESS_VIOLATION);
    for (;;)
        Sleep(INFINITE);
}

extern "C" int re_patch_bytes(uintptr_t addr, const void *bytes, size_t len, const char *name)
{
    DWORD old;
    if (!VirtualProtect((void *)addr, len, PAGE_EXECUTE_READWRITE, &old)) {
        re_log("PATCH FAIL %s @%08x (VirtualProtect %lu)", name, (unsigned)addr, GetLastError());
        return -1;
    }
    memcpy((void *)addr, bytes, len);
    VirtualProtect((void *)addr, len, old, &old);
    FlushInstructionCache(GetCurrentProcess(), (void *)addr, len);
    return 0;
}

static int patch_rel32(uint8_t opcode, uintptr_t at, const void *to, const char *name)
{
    uint8_t buf[5];
    int32_t rel = (int32_t)((uintptr_t)to - (at + 5));
    buf[0] = opcode;
    memcpy(buf + 1, &rel, 4);
    return re_patch_bytes(at, buf, 5, name);
}

extern "C" int re_patch_jump(uintptr_t orig, const void *repl, const char *name)
{
    return patch_rel32(0xE9, orig, repl, name);
}

extern "C" int re_patch_call(uintptr_t site, const void *target, const char *name)
{
    if (*(uint8_t *)site != 0xE8) {
        re_log("PATCH FAIL %s @%08x: not a CALL rel32", name, (unsigned)site);
        return -1;
    }
    return patch_rel32(0xE8, site, target, name);
}

// Executable memory for trampolines and coverage thunks (review 4.3): carved out of
// 64 KB blocks (one VirtualAlloc reservation each) instead of one VirtualAlloc per
// piece, which reserved 64 KB of address space for every 16 or 32 bytes. About 2000
// hooks need two blocks with coverage on, one without. Pieces are 16-byte aligned.
static uint8_t *g_exec_block = 0;
static size_t g_exec_used = 0, g_exec_blocks = 0;
static volatile LONG g_exec_lock = 0;
static const size_t kExecBlock = 64 * 1024;

static uint8_t *exec_alloc(size_t n)
{
    n = (n + 15) & ~(size_t)15;
    while (InterlockedExchange(&g_exec_lock, 1))
        Sleep(0);
    if (!g_exec_block || g_exec_used + n > kExecBlock) {
        g_exec_block = (uint8_t *)VirtualAlloc(0, kExecBlock, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
        g_exec_used = 0;
        if (g_exec_block)
            g_exec_blocks++;
    }
    uint8_t *p = 0;
    if (g_exec_block) {
        p = g_exec_block + g_exec_used;
        g_exec_used += n;
    }
    InterlockedExchange(&g_exec_lock, 0);
    return p;
}

extern "C" void *re_hook_with_trampoline(uintptr_t orig, const void *repl, size_t prologue_len, const char *name)
{
    if (prologue_len < 5 || prologue_len > 16)
        return 0;
    uint8_t *tramp = exec_alloc(prologue_len + 5);
    if (!tramp)
        return 0;
    memcpy(tramp, (void *)orig, prologue_len);
    tramp[prologue_len] = 0xE9;
    int32_t rel = (int32_t)((orig + prologue_len) - ((uintptr_t)tramp + prologue_len + 5));
    memcpy(tramp + prologue_len + 1, &rel, 4);
    if (re_patch_jump(orig, repl, name) != 0)
        return 0;
    re_log("hooked   %08x  %-40s  (original kept as trampoline)", (unsigned)orig, name);
    return tramp;
}

extern "C" void re_register(re_replacement *r)
{
    r->next = g_list;
    g_list = r;
}

extern "C" const re_replacement *re_find(uintptr_t addr)
{
    const re_replacement *wrap = 0;
    for (re_replacement *r = g_list; r; r = r->next) {
        if (r->addr != addr)
            continue;
        if (!r->orig_out)
            return r;
        wrap = r;
    }
    return wrap;
}

extern "C" int re_count(void)
{
    int n = 0;
    for (re_replacement *r = g_list; r; r = r->next)
        n++;
    return n;
}

// Coverage (STRAT_RE_COVERAGE=1): each hook jumps through a thunk "lock inc dword [hits];
// jmp fn" first, and a background thread rewrites strat_re_coverage.txt (next to strat.exe)
// every 2 s. This shows which rebuilt functions a test run actually executed. The INC only
// touches flags, which no calling convention preserves across a call, so the rebuilt
// function sees identical registers/stack. LOCK (review 4.3): calls from two threads at
// once are both counted.
static int g_coverage = 0;

static const void *coverage_thunk(re_replacement *r)
{
    uint8_t *t = exec_alloc(12);
    if (!t)
        return r->fn;
    uint32_t counter = (uint32_t)(uintptr_t)&r->hits;
    t[0] = 0xF0; // lock
    t[1] = 0xFF; // inc dword ptr [counter]
    t[2] = 0x05;
    memcpy(t + 3, &counter, 4);
    t[7] = 0xE9; // jmp fn
    int32_t rel = (int32_t)((uintptr_t)r->fn - ((uintptr_t)t + 12));
    memcpy(t + 8, &rel, 4);
    return t;
}

#ifdef STRAT_RE_COV_INSTR
// PT9 coverage build (build.ps1 -CovInstr, -finstrument-functions): the thunk above only sees calls
// that enter through the 1998 address. Rebuilt code calls most rebuilt functions by name (e.g.
// renderqueue.cpp -> CSkyAndHorizonRenderer_RenderSkyAndHorizonFill), so those were never
// counted. Here GCC calls __cyg_profile_func_enter at every instrumented function entry; a
// pointer hash of every r->fn maps it to its entry's counter. Not for A/B: the extra calls
// change code generation (x87 spills), use it only to see what a play recipe executes.
static re_replacement **g_cov_tab = 0;
static unsigned g_cov_mask = 0;

static inline __attribute__((no_instrument_function)) unsigned cov_hash(const void *p)
{
    return (unsigned)(((uintptr_t)p >> 2) * 2654435761u);
}

extern "C" __attribute__((no_instrument_function)) void __cyg_profile_func_enter(void *fn, void *)
{
    re_replacement **t = g_cov_tab;
    if (!t)
        return;
    for (unsigned i = cov_hash(fn) & g_cov_mask;; i = (i + 1) & g_cov_mask) {
        re_replacement *r = t[i];
        if (!r)
            return;
        if (r->fn == fn) {
            __sync_fetch_and_add(&r->hits, 1);
            return;
        }
    }
}

extern "C" __attribute__((no_instrument_function)) void __cyg_profile_func_exit(void *, void *) {}

static void cov_instr_table(void)
{
    unsigned n = 0, size = 1;
    for (re_replacement *r = g_list; r; r = r->next)
        n++;
    while (size < n * 4)
        size <<= 1;
    re_replacement **t = (re_replacement **)calloc(size, sizeof *t);
    if (!t)
        return;
    for (re_replacement *r = g_list; r; r = r->next) {
        if (!r->fn || r->orig_out)
            continue; // RE_WRAP entries: r->fn wraps, the thunk counts them
        unsigned i = cov_hash(r->fn) & (size - 1);
        while (t[i])
            i = (i + 1) & (size - 1);
        t[i] = r;
    }
    g_cov_mask = size - 1;
    g_cov_tab = t;
}
#endif

static DWORD WINAPI coverage_thread(LPVOID)
{
    char path[MAX_PATH];
    re_exe_dir_file("strat_re_coverage.txt", path, sizeof path);
    for (;;) {
        Sleep(2000);
        FILE *f = fopen(path, "w");
        if (!f)
            continue;
        int hit = 0, n = 0;
        for (re_replacement *r = g_list; r; r = r->next, n++)
            hit += r->hits != 0;
        fprintf(f, "%d/%d rebuilt functions executed\n", hit, n);
        for (re_replacement *r = g_list; r; r = r->next)
            fprintf(f, "%08x  %10ld  %s\n", (unsigned)r->addr, (long)r->hits, r->name);
        fclose(f);
    }
    return 0;
}

// Parse `expect_hex` ("aabbcc..") into `want` (max 32 bytes). Returns byte count, or
// -1 on malformed input (odd length, non-hex digit, too long).
static int expect_hex_parse(const char *hex, uint8_t *want, unsigned cap)
{
    unsigned n = 0;
    for (const char *p = hex; *p; p += 2) {
        if (n >= cap || !p[0] || !p[1])
            return -1;
        int hi = (p[0] >= '0' && p[0] <= '9') ? p[0] - '0' :
                 (p[0] >= 'a' && p[0] <= 'f') ? p[0] - 'a' + 10 :
                 (p[0] >= 'A' && p[0] <= 'F') ? p[0] - 'A' + 10 : -1;
        int lo = (p[1] >= '0' && p[1] <= '9') ? p[1] - '0' :
                 (p[1] >= 'a' && p[1] <= 'f') ? p[1] - 'a' + 10 :
                 (p[1] >= 'A' && p[1] <= 'F') ? p[1] - 'A' + 10 : -1;
        if (hi < 0 || lo < 0)
            return -1;
        want[n++] = (uint8_t)((hi << 4) | lo);
    }
    return n ? (int)n : -1;
}

// Runtime byte-pattern verification: 0 = signature present and matches, else the hook
// must be skipped (never patch a build we do not recognise byte-for-byte).
// Byte signatures for the hooks registered without one (review 4.2): written by
// tools/scripts/check_hooks.py --write-sigs from original/strat.exe before the compile
// (build.ps1 passes -I build\gen). A build without the file gets an empty table and one
// log line; those hooks then install unchecked, as they did before.
struct re_gen_sig {
    uintptr_t addr;
    const char *hex;
};
static const re_gen_sig g_gen_sigs[] = {
#if __has_include("hook_sigs.inc")
#include "hook_sigs.inc"
#define RE_HAVE_GEN_SIGS 1
#endif
    {0, 0}};

static const char *gen_sig_for(uintptr_t addr)
{
    for (const re_gen_sig *g = g_gen_sigs; g->addr; g++)
        if (g->addr == addr)
            return g->hex;
    return 0;
}

static int expect_hex_matches(const re_replacement *r)
{
    if (!r->expect_hex)
        return 1;
    uint8_t want[32], have[32];
    int n = expect_hex_parse(r->expect_hex, want, sizeof want);
    if (n < 0) {
        re_log("SKIP     %08x  %-40s  (malformed byte signature \"%s\": odd length, non-hex digit, "
               "empty or over 32 bytes)", (unsigned)r->addr, r->name, r->expect_hex);
        return 0;
    }
    memcpy(have, (const void *)(uintptr_t)r->addr, (size_t)n);
    if (memcmp(have, want, (size_t)n) != 0) {
        char haveHex[8 * 2 + 1];
        for (int i = 0; i < n && i < 8; i++)
            snprintf(haveHex + i * 2, 3, "%02x", have[i]);
        haveHex[n > 8 ? 16 : n * 2] = 0;
        re_log("SKIP     %08x  %-40s  (byte signature mismatch: expected %s, found %s...)",
                (unsigned)r->addr, r->name, r->expect_hex, haveHex);
        return 0;
    }
    return 1;
}

static uintptr_t dll_base(void)
{
    HMODULE self = 0;
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       (LPCSTR)dll_base, &self);
    return (uintptr_t)self;
}

// Every stack dword that looks like a code address: strat.exe .text, or this DLL
// as "dll+offset" (resolve with tools/scripts/dlladdr.py; the debug info is in dinput.dll.debug).
// "name.dll+offset" for an address inside a loaded system module (D3DIM, ddraw, ...).
static bool module_of(uint32_t v, char *out, size_t cap)
{
    HMODULE m = 0;
    if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            (LPCSTR)(uintptr_t)v, &m) || !m)
        return false;
    char path[MAX_PATH];
    if (!GetModuleFileNameA(m, path, sizeof path))
        return false;
    const char *name = strrchr(path, '\\');
    snprintf(out, cap, "%s+%x", name ? name + 1 : path, (unsigned)(v - (uintptr_t)m));
    return true;
}

static uintptr_t module_size(uintptr_t base)
{
    if (!base)
        return 0;
    const IMAGE_DOS_HEADER *dos = (const IMAGE_DOS_HEADER *)base;
    const IMAGE_NT_HEADERS *nt = (const IMAGE_NT_HEADERS *)(base + dos->e_lfanew);
    return nt->OptionalHeader.SizeOfImage;
}

// Where an address is (review 4.3): "dll+offset" only inside this DLL, "<module>+offset"
// inside strat.exe or another loaded module, else "no module" (the raw address is
// printed next to it by the callers).
static const char *addr_where(uint32_t v, uintptr_t base, char *out, size_t cap)
{
    if (base && v >= base && v < base + module_size(base))
        snprintf(out, cap, "dll+%x", (unsigned)(v - base));
    else if (!module_of(v, out, cap))
        snprintf(out, cap, "no module");
    return out;
}

static void log_stack_scan(const uint32_t *sp, int n, uintptr_t base)
{
    uintptr_t dllEnd = base + module_size(base);
    for (int i = 0; i < n && !IsBadReadPtr(sp + i, 4); i++) {
        uint32_t v = sp[i];
        if (v >= 0x00401000 && v < 0x00540000)
            re_log("  [esp+%03x] %08x exe", i * 4, v);
        else if (v >= base && v < dllEnd)
            re_log("  [esp+%03x] %08x dll+%x", i * 4, v, (unsigned)(v - base));
        else if (char m[64]; module_of(v, m, sizeof m))
            re_log("  [esp+%03x] %08x %s", i * 4, v, m);
    }
}

// Last-chance crash logger: exception, registers and a stack scan.
static LONG WINAPI crash_filter(EXCEPTION_POINTERS *ep)
{
    const EXCEPTION_RECORD *er = ep->ExceptionRecord;
    const CONTEXT *c = ep->ContextRecord;
    uintptr_t base = dll_base();
    char where[80];
    re_log("CRASH code=%08lx at %08lx (%s) access=%lu addr=%08lx", er->ExceptionCode,
           (unsigned long)c->Eip, addr_where(c->Eip, base, where, sizeof where),
           er->NumberParameters > 1 ? (unsigned long)er->ExceptionInformation[0] : 0ul,
           er->NumberParameters > 1 ? (unsigned long)er->ExceptionInformation[1] : 0ul);
    re_log("  eax=%08lx ebx=%08lx ecx=%08lx edx=%08lx esi=%08lx edi=%08lx ebp=%08lx esp=%08lx",
           c->Eax, c->Ebx, c->Ecx, c->Edx, c->Esi, c->Edi, c->Ebp, c->Esp);
    // Raw words around ESP, including the 12 dwords BELOW it: after a RET into data
    // (EIP = a global), [esp-4] is the popped "return address" and the dwords under it
    // are the stale outgoing args / return slot of the call that left ESP unbalanced.
    {
        const uint32_t *sp = (const uint32_t *)c->Esp;
        for (int i = -12; i < 24; i += 4)
            if (!IsBadReadPtr(sp + i, 16))
                re_log("  raw esp%+04x: %08x %08x %08x %08x", i * 4, sp[i], sp[i + 1], sp[i + 2], sp[i + 3]);
    }
    log_stack_scan((const uint32_t *)c->Esp, 256, base);
    return EXCEPTION_CONTINUE_SEARCH;
}

// Hang watchdog (review 2.9, 2026-11-10: off for a normal launch). On only with
// STRAT_RE_WATCHDOG=1, which the test scripts set (run.ps1, go_mission.ps1,
// go_career.ps1, dbg_run.ps1). It pings the game's main window every second
// (WM_NULL, 1 s timeout); counted from the start of the first unanswered ping it
// logs the window thread's EIP + stack at the first check after 5 s and again
// after 10 s (the line gives the measured seconds, e.g. 5 and 11), and at the limit
// (STRAT_RE_WATCHDOG_LIMIT seconds, default 20, 5..3600) ends the process so an
// exclusive-fullscreen hang never locks the desktop. STRAT_RE_NO_WATCHDOG=1
// turns it off even when STRAT_RE_WATCHDOG is set (e.g. to attach a debugger).
static DWORD g_main_tid = 0; // thread that ran DllMain = the game's main thread

// The game's main window: class "StratWinClass" (0x0054532c, the RegisterClassA
// / CreateWindowExA in Win_CreateMainWindow 0x00424970, called from WinMain at
// 0x00424549), owned by the main thread. Not "StratBlackWin" (0x00545614, the
// backdrop) and not a helper window of another thread (DDrawCompat, IME).
struct find_window_ctx {
    DWORD tid;
    HWND found;
};
static BOOL CALLBACK find_game_window(HWND h, LPARAM lp)
{
    find_window_ctx *ctx = (find_window_ctx *)lp;
    DWORD pid = 0;
    DWORD tid = GetWindowThreadProcessId(h, &pid);
    if (pid != GetCurrentProcessId() || tid != ctx->tid)
        return TRUE;
    char cls[32];
    if (GetClassNameA(h, cls, sizeof cls) && strcmp(cls, "StratWinClass") == 0) {
        ctx->found = h;
        return FALSE;
    }
    return TRUE;
}

static int g_watchdog_limit = 20; // seconds without an answer until TerminateProcess

static void log_hung_thread(DWORD tid, uintptr_t base, int secs, const char *what = "window thread")
{
    HANDLE th = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT, FALSE, tid);
    if (!th)
        return;
    CONTEXT c;
    c.ContextFlags = CONTEXT_FULL;
    uint32_t stack[256];
    int n = 0;
    // Copy everything while suspended, log after resuming: the hung thread may hold
    // the log lock or the heap lock.
    if (SuspendThread(th) != (DWORD)-1) {
        if (GetThreadContext(th, &c))
            for (const uint32_t *sp = (const uint32_t *)c.Esp; n < 256 && !IsBadReadPtr(sp + n, 4); n++)
                stack[n] = sp[n];
        ResumeThread(th);
    }
    CloseHandle(th);
    if (!n)
        return;
    char where[80];
    re_log("HANG %d s: %s %lu at %08lx (%s)", secs, what, tid, (unsigned long)c.Eip,
           addr_where(c.Eip, base, where, sizeof where));
    re_log("  eax=%08lx ebx=%08lx ecx=%08lx edx=%08lx esi=%08lx edi=%08lx ebp=%08lx esp=%08lx",
           c.Eax, c.Ebx, c.Ecx, c.Edx, c.Esi, c.Edi, c.Ebp, c.Esp);
    log_stack_scan(stack, n, base);
}

static DWORD WINAPI hang_watchdog(void *)
{
    uintptr_t base = dll_base();
    ULONGLONG hungSince = 0; // tick count at the start of the first unanswered ping
    int logged = 0;          // 1 after the 5 s log, 2 after the 10 s log
    for (;;) {
        Sleep(1000);
        find_window_ctx ctx = {g_main_tid, 0};
        EnumWindows(find_game_window, (LPARAM)&ctx);
        HWND w = ctx.found;
        DWORD_PTR r;
        ULONGLONG pingStart = GetTickCount64();
        if (!w || SendMessageTimeoutA(w, WM_NULL, 0, 0, SMTO_ABORTIFHUNG, 1000, &r)) {
            if (hungSince && pingStart - hungSince >= 5000)
                re_log("HANG cleared after %d s", (int)((pingStart - hungSince) / 1000));
            hungSince = 0;
            logged = 0;
            continue;
        }
        if (!hungSince)
            hungSince = pingStart;
        int secs = (int)((GetTickCount64() - hungSince) / 1000);
        if ((logged == 0 && secs >= 5) || (logged == 1 && secs >= 10)) {
            logged = secs >= 10 ? 2 : 1;
            DWORD wtid = GetWindowThreadProcessId(w, 0);
            log_hung_thread(wtid, base, secs);
            if (logged == 2) {
                // Every other thread too: a lock the window thread waits on is held by one of
                // them (cursor csLock hang, W11 Session 7 / PT2).
                HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
                if (snap != INVALID_HANDLE_VALUE) {
                    THREADENTRY32 te;
                    te.dwSize = sizeof te;
                    for (BOOL ok = Thread32First(snap, &te); ok; ok = Thread32Next(snap, &te))
                        if (te.th32OwnerProcessID == GetCurrentProcessId() &&
                            te.th32ThreadID != wtid && te.th32ThreadID != GetCurrentThreadId())
                            log_hung_thread(te.th32ThreadID, base, secs, "other thread");
                    CloseHandle(snap);
                }
            }
        }
        if (secs >= g_watchdog_limit) {
            re_log("HANG: no response for %d s (STRAT_RE_WATCHDOG_LIMIT=%d), terminating so the "
                   "desktop comes back", secs, g_watchdog_limit);
            TerminateProcess(GetCurrentProcess(), 0xdead);
        }
    }
}

// STRAT_RE_WATCHDOG=1 starts the watchdog unless STRAT_RE_NO_WATCHDOG=1.
// Returns the limit in seconds, or 0 when it stays off.
static int watchdog_config(void)
{
    char v[16];
    DWORD n = GetEnvironmentVariableA("STRAT_RE_NO_WATCHDOG", v, sizeof v);
    if (n && n < sizeof v && v[0] == '1')
        return 0;
    n = GetEnvironmentVariableA("STRAT_RE_WATCHDOG", v, sizeof v);
    if (!n || n >= sizeof v || v[0] != '1')
        return 0;
    int limit = 20;
    n = GetEnvironmentVariableA("STRAT_RE_WATCHDOG_LIMIT", v, sizeof v);
    if (n && n < sizeof v) {
        limit = atoi(v);
        if (limit < 5 || limit > 3600) {
            re_log("watchdog: STRAT_RE_WATCHDOG_LIMIT=%s out of range 5..3600, using 20", v);
            limit = 20;
        }
    }
    return limit;
}

#ifdef STRAT_STANDALONE
// M127d-10: the standalone exe has no DllMain, and re_install_all must never run in it
// (its patches would land in our own .text, there is no 1998 image). These are its
// non-hook steps, called first from Strat_StandaloneInit (core/standalone_init.cpp),
// which WinMain 0x00424100 calls. WinMain runs on the exe's main thread: g_main_tid has
// the same meaning it has in the proxy build (DllMain runs on the main thread there).
extern "C" void Strat_StandaloneFramework(void)
{
    SetUnhandledExceptionFilter(crash_filter);
    g_main_tid = GetCurrentThreadId();
    g_watchdog_limit = watchdog_config();
    if (g_watchdog_limit) {
        re_log("watchdog on: ping StratWinClass of thread %lu, kill after %d s",
               (unsigned long)g_main_tid, g_watchdog_limit);
        CloseHandle(CreateThread(0, 0, hang_watchdog, 0, 0, 0));
    }
}
#endif

// Default-off hooks (default_disabled.h): rebuilt functions the game must not run yet.
// Two lists: the hand-written one (known failures) and the generated one
// (default_disabled_untested.h, written by tools/scripts/gen_default_off.py --write:
// replaced functions with neither a self-test nor a coverage hit; review 7.1). Entries of
// the generated list form the group "untested": STRAT_RE_FORCE_ENABLE=untested installs
// all of them, a VA installs one, "all" installs both lists.
struct re_default_off {
    uintptr_t addr;
    const char *reason;
    int untested; // 1 = from the generated list
};
static const re_default_off g_default_off[] = {
#define RE_DEFAULT_OFF(va, why) {(uintptr_t)(va), why, 0},
#include "default_disabled.h"
#undef RE_DEFAULT_OFF
#define RE_DEFAULT_OFF_UNTESTED(va, fn) {(uintptr_t)(va), "untested: no self-test, no coverage hit", 1},
#include "default_disabled_untested.h"
#undef RE_DEFAULT_OFF_UNTESTED
    {0, 0, 0}, // end mark: the lists may be empty
};

static const re_default_off *default_off_entry(uintptr_t addr)
{
    for (const re_default_off &d : g_default_off)
        if (d.addr && d.addr == addr)
            return &d;
    return 0;
}

// Base name of a path ("D:\x\src\game\menu.cpp" -> "menu.cpp"); "?" for NULL.
static const char *re_base_name(const char *path)
{
    if (!path)
        return "?";
    const char *b = path;
    for (const char *p = path; *p; p++)
        if (*p == '/' || *p == '\\')
            b = p + 1;
    return b;
}

// One token of STRAT_RE_DISABLE_SRC against a hook (review 4.2). Case is ignored.
//   menu.cpp, menu   the rebuilt file's base name, with or without ".cpp": the WHOLE name,
//                    so "world" does not match world_editor.cpp
//   explore*         a trailing '*' = base name starts with "explore"
//   tag:Collide.cpp  the hook's 1998 tag (third macro argument), the whole tag. Only with
//                    the "tag:" prefix: the tags are free text and one tag is used in
//                    several files ("menu" in menu.cpp and menu_widgets.cpp)
// It was a substring search in the free-text tag before: "menu.cpp" matched nothing
// (the tags are "menu") and "world" also switched world_editor off.
static bool src_token_matches(const char *tok, const re_replacement *r)
{
    if (_strnicmp(tok, "tag:", 4) == 0)
        return r->source && _stricmp(r->source, tok + 4) == 0;
    const char *base = re_base_name(r->file);
    size_t tl = strlen(tok), bl = strlen(base);
    if (tl && tok[tl - 1] == '*')
        return bl >= tl - 1 && _strnicmp(base, tok, tl - 1) == 0;
    if (_stricmp(base, tok) == 0)
        return true;
    const char *dot = strrchr(base, '.');
    return dot && (size_t)(dot - base) == tl && _strnicmp(base, tok, tl) == 0;
}

// True when the list of hex tokens (any separators) contains `addr`.
static bool hex_list_has(const char *list, uintptr_t addr)
{
    for (const char *p = list; *p;) {
        char *end;
        unsigned long a = strtoul(p, &end, 16);
        if (end == p) {
            p++;
            continue;
        }
        if (a == addr)
            return true;
        p = end;
    }
    return false;
}

extern "C" void snaprec_install(void);

extern "C" void re_install_all(void)
{
    SetUnhandledExceptionFilter(crash_filter);
    g_main_tid = GetCurrentThreadId(); // DllMain runs on the main thread (static import)
    g_watchdog_limit = watchdog_config();
    if (g_watchdog_limit) {
        re_log("watchdog on: ping StratWinClass of thread %lu, kill after %d s",
               (unsigned long)g_main_tid, g_watchdog_limit);
        CloseHandle(CreateThread(0, 0, hang_watchdog, 0, 0, 0));
    }
    int ok = 0, n = 0;
    // The list variables are read whole, any length (review 4.3; they were cut off at
    // 511 characters before, without a word). "" when not set.
    static char empty[1] = "";
    // STRAT_RE_FORCE_ENABLE=4d1ba0 (or =all, or the word "untested" for the generated
    // group, also inside a list: "untested,4d1ba0") installs entries of the default-off lists.
    char *forceList = re_env_dup("STRAT_RE_FORCE_ENABLE");
    if (!forceList)
        forceList = empty;
    const bool forceAll = strcmp(forceList, "all") == 0;
    const bool forceUntested = strstr(forceList, "untested") != 0;
    unsigned offUntested = 0, onUntested = 0;
    char env[8];
    DWORD envLen = GetEnvironmentVariableA("STRAT_RE_COVERAGE", env, sizeof env);
    g_coverage = envLen && envLen < sizeof env && env[0] == '1';
    // STRAT_RE_DISABLE=4be140,404210 leaves those original functions unpatched (A/B testing).
    char *disabled = re_env_dup("STRAT_RE_DISABLE");
    if (!disabled)
        disabled = empty;
    else if (strlen(disabled) > 511)
        re_log("STRAT_RE_DISABLE: %u characters read", (unsigned)strlen(disabled));
    // STRAT_RE_DISABLE=all runs the untouched original (reference screenshots); the
    // crash logger, watchdog and screenshot thread stay active.
    bool all = strcmp(disabled, "all") == 0;
    // STRAT_RE_DISABLE_FILE=path: a list in a file (hex tokens, any separators, '#'
    // comments to end of line), e.g. a whole R-block in one boot. Up to 256 KB.
    static char fileList[256 * 1024];
    fileList[0] = 0;
    char listPath[MAX_PATH] = "";
    DWORD listLen = GetEnvironmentVariableA("STRAT_RE_DISABLE_FILE", listPath, sizeof listPath);
    if (listLen >= sizeof listPath) {
        re_log("STRAT_RE_DISABLE_FILE: path of %lu characters is longer than MAX_PATH, ignored",
               (unsigned long)listLen - 1);
    } else if (listLen) {
        HANDLE h = CreateFileA(listPath, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0);
        DWORD got = 0;
        if (h != INVALID_HANDLE_VALUE) {
            ReadFile(h, fileList, sizeof fileList - 1, &got, 0);
            CloseHandle(h);
        }
        fileList[got] = 0;
        for (char *p = fileList; *p; p++)          // blank out comments
            if (*p == '#')
                while (*p && *p != '\n')
                    *p++ = ' ';
        re_log("STRAT_RE_DISABLE_FILE %s: %lu bytes", listPath, (unsigned long)got);
    }
    // STRAT_RE_DISABLE_SRC=menu.cpp,world: disable every hook registered in one of the
    // named rebuilt source files - A/B a whole file at once (bisect by file, then by
    // function). Rules in src_token_matches() above.
    char *srcList = re_env_dup("STRAT_RE_DISABLE_SRC");
    if (!srcList)
        srcList = empty;
    unsigned srcHits = 0, unsignedHooks = 0;
    for (re_replacement *r = g_list; r; r = r->next, n++) {
        bool skip = all;
        const char *lists[2] = {disabled, fileList};
        for (const char *list : lists) {
            for (const char *p = list; *p && !skip;) {
                char *end;
                unsigned long a = strtoul(p, &end, 16);
                if (end == p) {
                    p++;
                    continue;
                }
                skip |= a == r->addr;
                p = end;
            }
        }
        if (!skip && srcList[0]) {
            for (const char *p = srcList; *p && !skip;) {
                const char *e = strchr(p, ',');
                size_t len = e ? (size_t)(e - p) : strlen(p);
                if (len && len < 128) {
                    char tok[128];
                    memcpy(tok, p, len);
                    tok[len] = 0;
                    skip = src_token_matches(tok, r);
                }
                p += len + (e ? 1 : 0);
            }
            srcHits += skip;
        }
        if (skip) {
            if (all)
                continue;
            re_log("disabled %08x  %-40s  (STRAT_RE_DISABLE)", (unsigned)r->addr, r->name);
            continue;
        }
        if (const re_default_off *d = default_off_entry(r->addr)) {
            const char *why = d->reason;
            if (!forceAll && !(d->untested && forceUntested) && !hex_list_has(forceList, r->addr)) {
                offUntested += d->untested;
                re_log("default-off %08x  %-40s  (%s; STRAT_RE_FORCE_ENABLE=%x installs it)",
                       (unsigned)r->addr, r->name, why, (unsigned)r->addr);
                continue;
            }
            onUntested += d->untested;
            re_log("force-on %08x  %-40s  (STRAT_RE_FORCE_ENABLE; default-off: %s)", (unsigned)r->addr,
                   r->name, why);
        }
        if (!r->expect_hex)
            r->expect_hex = gen_sig_for(r->addr); // no signature in the source: the generated one
        if (!r->expect_hex)
            unsignedHooks++;
        if (!expect_hex_matches(r))
            continue; // already logged as SKIP (wrong build / shifted offset)
        // instrumented build (STRAT_RE_COV_INSTR): the thunk stays too, for the naked functions that
        // are not instrumented; a call through the 1998 address then counts twice (only 0 matters).
        const void *target = g_coverage ? coverage_thunk(r) : r->fn;
        if (r->orig_out) {
            *r->orig_out = re_hook_with_trampoline(r->addr, target, r->prologue_len, r->name);
            if (*r->orig_out)
                ok++;
            continue;
        }
        if (re_patch_jump(r->addr, target, r->name) == 0) {
            ok++;
            re_log("rebuilt  %08x  %-40s  [%s; %s]", (unsigned)r->addr, r->name, re_base_name(r->file),
                   r->source && r->source[0] ? r->source : "?");
        }
    }
    if (unsignedHooks)
        re_log("%u hooks installed without a byte signature check%s", unsignedHooks,
#ifdef RE_HAVE_GEN_SIGS
               " (not in the generated table: re-run build.ps1)"
#else
               " (this DLL was built without build\\gen\\hook_sigs.inc)"
#endif
        );
    if (srcList[0])
        re_log("STRAT_RE_DISABLE_SRC=%s: %u hooks left on the original%s", srcList, srcHits,
               srcHits ? "" : " (no file or tag of that name: check the spelling)");
    for (const re_default_off &d : g_default_off)
        if (d.addr && !re_find(d.addr))
            re_log("default-off %08x has no registered hook (stale line in %s?)", (unsigned)d.addr,
                   d.untested ? "default_disabled_untested.h: re-run gen_default_off.py" : "default_disabled.h");
    if (offUntested || onUntested)
        re_log("untested group (default_disabled_untested.h): %u left on the original, %u forced on "
               "(STRAT_RE_FORCE_ENABLE=untested installs the group)", offUntested, onUntested);
    re_log("installed %d/%d rebuilt functions (%u x 64 KB of trampolines/thunks)", ok, n,
           (unsigned)g_exec_blocks);
    snaprec_install();   // plan step 5 recorder (src/debug/snapshot_rec.cpp), only with STRAT_RE_RECORD_LIST
    char *owned[3] = {forceList, disabled, srcList};
    for (char *s : owned)
        if (s != empty)
            free(s);
    if (g_coverage) {
#ifdef STRAT_RE_COV_INSTR
        cov_instr_table();
        re_log("coverage counting on (instrumented build: direct calls count too) -> strat_re_coverage.txt");
#else
        re_log("coverage counting on -> strat_re_coverage.txt");
#endif
        CloseHandle(CreateThread(0, 0, coverage_thread, 0, 0, 0));
    }
}
