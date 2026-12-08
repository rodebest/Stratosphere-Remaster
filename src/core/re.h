// Stratosphere rebuild - core helpers shared by all rebuilt modules.
//
// The rebuild runs inside the original strat.exe (image base 0x400000, no relocations).
// Every function we rebuild is registered with RE_REPLACE(), which patches a jump at the
// original address to our C++ version. Functions not yet rebuilt keep running as the
// original 1998 machine code, so the game stays playable at every step.
#pragma once
#include <windows.h>
#include <stdint.h>
// M124i: the CRT bridge declarations. Every rebuilt function calls the SmartHeap/CRT
// through src/core/crt_compat.h instead of RE_FUNC() into the library ranges
// (gate: `python tools/scripts/crt_calls.py --check`).
#include "crt_compat.h"

#ifdef __cplusplus
extern "C" {
#endif

void re_log(const char *fmt, ...);
// Sets up the log lock; DllMain calls it before anything else (re_log also calls it).
void re_log_init(void);
// `out` = "<directory of strat.exe>\name" (the bare name if that cannot be built).
// strat_re.log, strat_re_coverage.txt and strat_re_selftest.txt are written there.
const char *re_exe_dir_file(const char *name, char *out, size_t cap);
// The whole value of an environment variable (malloc'ed, free() it), NULL if unset.
char *re_env_dup(const char *name);

// The original 1998 code faults at `va` on this path (for example a store through
// a NULL object after a failed allocation), and the rebuild keeps that crash.
// Logs "Strat_Fault: original faults at <va>" to strat_re.log, then raises a
// non-continuable EXCEPTION_ACCESS_VIOLATION (the same exception code the
// original raises, so the crash logger and the self-test treat both alike) and
// terminates the process if anything returns from it. Use this instead of a
// write through a constant address: GCC may turn such a write into a trap or
// drop the code around it (review 2026-11-09, 2.5).
__attribute__((noreturn)) void Strat_Fault(uint32_t va);

// Patch a 5-byte JMP at `orig` to `repl`. Returns 0 on success.
int re_patch_jump(uintptr_t orig, const void *repl, const char *name);
// Patch a CALL rel32 instruction at `site` to call `target` instead.
int re_patch_call(uintptr_t site, const void *target, const char *name);
// Write raw bytes into the original image (code or data).
int re_patch_bytes(uintptr_t addr, const void *bytes, size_t len, const char *name);

typedef struct re_replacement {
    uintptr_t addr;          // original function address in strat.exe
    const void *fn;          // rebuilt implementation
    const char *name;        // original name / description
    const char *source;      // original 1998 source file, if known
    void **orig_out;         // RE_WRAP only: receives a trampoline to the original code
    size_t prologue_len;     // RE_WRAP only: bytes of whole instructions moved to the trampoline
    struct re_replacement *next;
    volatile LONG hits;      // calls seen, counted only when STRAT_RE_COVERAGE=1
    const char *expect_hex;  // RE_*_SIG only: hex of the exact bytes expected at `addr`;
                             // re_install_all verifies them BEFORE patching and skips the
                             // hook (logged) on any mismatch, so a wrong build/offset can
                             // never corrupt the image.
    const char *file;        // the rebuilt source file that registers the hook (__FILE__, set by
                             // the macros). STRAT_RE_DISABLE_SRC matches its base name.
} re_replacement;

// Hook `orig` but keep the original callable: copies the first `prologue_len` bytes (whole
// instructions, no relative jumps/calls) into a trampoline and returns it. NULL on failure.
void *re_hook_with_trampoline(uintptr_t orig, const void *repl, size_t prologue_len, const char *name);

void re_register(re_replacement *r);
// The registration for `addr` (RE_REPLACE preferred over RE_WRAP), or NULL. Used by the self-test.
const re_replacement *re_find(uintptr_t addr);
void re_install_all(void);
int re_count(void);

#ifdef __cplusplus
}
#endif

// Access a global variable of the original game by address.
#define RE_GLOBAL(type, addr) (*(type *)(uintptr_t)(addr))
// Pointer to an original function, for calling code that is not rebuilt yet.
// M127b: the standalone exe does NOT contain the 1998 machine code at those addresses, so
// there the ADDRESS argument is resolved by name through the generated table
// src/core/rebuilt_callees.h (see the M127b block at the bottom of this file, active only
// with -DSTRAT_STANDALONE, which build.ps1 -Standalone must pass). The proxy-DLL build keeps
// the plain cast below, byte for byte.
#define RE_FUNC_RAW_(type, addr) ((type)(uintptr_t)(addr))
// A function pointer that is not an original VA (a variable, a vtable slot): always the
// plain cast, in both builds. The two RE_FUNC sites of that kind (image_dispatch.cpp
// `loader`, world.cpp heightfield vtable slot 6) use this macro instead (M127b).
#define RE_FN_VAR(type, ptr) ((type)(uintptr_t)(ptr))

// Register a rebuilt function. Usage at file scope:
//   RE_REPLACE(0x4123a0, MyRebuiltFn, "Mengine.cpp");
// The third argument is the ORIGINAL 1998 file or subsystem name, free text, "" when not
// known. The rebuilt file is recorded by the macro itself (__FILE__, review 4.2): that is
// what STRAT_RE_DISABLE_SRC=menu.cpp matches.
#define RE_CONCAT2(a, b) a##b
#define RE_CONCAT(a, b) RE_CONCAT2(a, b)
// 142-fix-1: the registrar STRUCT (not just the variable) must have internal linkage.
// `static struct re_reg_t_<line>` gave the variable internal but the class external
// linkage, so every TU with a hook on the same source line emitted the same mangled
// ctor and the linker kept one COMDAT copy: at -O0 (ctors not inlined) the surviving
// ctor re-registered one file's node from every colliding TU - lost hooks plus a cycle
// in g_list (re_count() spun forever). The unnamed namespace gives the class, its ctor
// and the object internal linkage in every TU. The macros are only ever used at file
// scope (call sites may end with ';': an empty declaration after a namespace
// definition is legal at namespace scope).
#define RE_REGISTER_(addr, fn, src, orig, len)                                             \
    namespace {                                                                            \
    static re_replacement RE_CONCAT(re_rep_, __LINE__) = {(uintptr_t)(addr), (const void *)&(fn), #fn, src, \
                                                          (void **)(orig), (len), 0, 0, 0, __FILE__}; \
    static struct RE_CONCAT(re_reg_t_, __LINE__) {                                         \
        RE_CONCAT(re_reg_t_, __LINE__)() { re_register(&RE_CONCAT(re_rep_, __LINE__)); }   \
    } RE_CONCAT(re_reg_, __LINE__);                                                        \
    }
// RE_FN_PTR_DEF_ (M127b block at the bottom) additionally defines the pointer that the
// standalone build calls by name. It expands to nothing in the proxy build. M127c may
// compile the registration itself away in standalone - this part must stay.
#define RE_REPLACE(addr, fn, src) RE_REGISTER_(addr, fn, src, 0, 0) RE_FN_PTR_DEF_(addr, fn)

// Register a wrapper around an original function that still calls it through `orig`
// (a function pointer variable). `len` = size of the whole instructions at the start of the
// original that get moved into the trampoline (>= 5, no relative jumps/calls among them).
//   RE_WRAP(0x51d880, MyPlay, g_origPlay, 6, "smack");
#define RE_WRAP(addr, fn, orig, len, src) RE_REGISTER_(addr, fn, src, &(orig), len)

// RE_WRAP that is registered only when the environment variable `env` is set (any
// value) when the DLL loads. Without it the original code stays unpatched. For the
// debug traces in src/debug (review 2.10); check_hooks.py checks it like RE_WRAP.
//   RE_WRAP_ENV("STRAT_RE_TRACE_INPUT", 0x425900, Trace_WndProc, g_origWndProc, 7, "debug");
// 142-fix-1: same unnamed-namespace registrar as RE_REGISTER_ (see its comment).
#define RE_WRAP_ENV(env, addr, fn, orig, len, src)                                         \
    namespace {                                                                            \
    static re_replacement RE_CONCAT(re_rep_, __LINE__) = {(uintptr_t)(addr), (const void *)&(fn), #fn, src, \
                                                          (void **)&(orig), (len), 0, 0, 0, __FILE__}; \
    static struct RE_CONCAT(re_reg_t_, __LINE__) {                                         \
        RE_CONCAT(re_reg_t_, __LINE__)() {                                                 \
            if (GetEnvironmentVariableA(env, 0, 0) != 0)                                   \
                re_register(&RE_CONCAT(re_rep_, __LINE__));                                \
        }                                                                                  \
    } RE_CONCAT(re_reg_, __LINE__);                                                        \
    }

// Same as RE_REPLACE/RE_WRAP but with a runtime byte-pattern signature: `sig` is a
// hex string of the exact bytes the original image must still hold at `addr` when the
// hook installs. On mismatch the hook is skipped and logged instead of patched, so a
// wrong build or a shifted offset can never corrupt the image. check_hooks.py also
// verifies the signature against original/strat.exe at build time.
//   RE_WRAP_SIG(0x4a3d40, MyTick, g_origTick, 11, "clock", "83ec085333db55563bcb57");
// 142-fix-1: same unnamed-namespace registrar as RE_REGISTER_ (see its comment).
#define RE_REGISTER_SIG_(addr, fn, src, orig, len, sig)                                    \
    namespace {                                                                            \
    static re_replacement RE_CONCAT(re_rep_, __LINE__) = {(uintptr_t)(addr), (const void *)&(fn), #fn, src, \
                                                          (void **)(orig), (len), 0, 0, sig, __FILE__}; \
    static struct RE_CONCAT(re_reg_t_, __LINE__) {                                           \
        RE_CONCAT(re_reg_t_, __LINE__)() { re_register(&RE_CONCAT(re_rep_, __LINE__)); }     \
    } RE_CONCAT(re_reg_, __LINE__);                                                        \
    }
// RE_FN_PTR_DEF_ (see the M127b block below) likewise belongs to every RE_REPLACE_SIG hook.
#define RE_REPLACE_SIG(addr, fn, src, sig) RE_REGISTER_SIG_(addr, fn, src, 0, 0, sig) RE_FN_PTR_DEF_(addr, fn)
#define RE_WRAP_SIG(addr, fn, orig, len, src, sig) RE_REGISTER_SIG_(addr, fn, src, &(orig), len, sig)

// ---------------------------------------------------------------------------
// M127b: how RE_FUNC finds a rebuilt callee in the STANDALONE build
// (docs/standalone_link.md bucket 2). The proxy DLL patches a 5-byte jump at the original
// VA, so RE_FUNC(T, 0x...) is correct there: it lands on our own code. build/strat_re.exe
// holds no 1998 code, so the same immediate would land somewhere random in our own .text -
// silently wrong. In the standalone build the address argument is pasted onto
// "strat_re_callee_", which gives
//   - for a VA with an RE_REPLACE(_SIG) hook: an `extern void *const` (declared in the
//     generated header, one per hook) that the hook's OWN file defines through
//     RE_FN_PTR_DEF_ below as (void *)&<canonical name>. The call therefore binds to the
//     rebuilt function by symbol: a name that does not exist is a LINK error, not a jump
//     into unrelated code, and no prototype has to be duplicated anywhere;
//   - for a callee VA with no hook yet: a macro yielding the raw address, so the standalone
//     build still compiles. Those VAs are the M127d buckets (the generated header lists them).
// src/core/rebuilt_callees.h is GENERATED from the RE_REPLACE lines in src/ by
// `python tools/scripts/gen_rebuilt_callees.py` (scan rules in its docstring), including an
// alias for every alternate spelling of a VA (0x403f60 = 0x00403f60).
// build.ps1 -Standalone passes -DSTRAT_STANDALONE (TASKS.md HC7). Without that define
// everything here is the old RE_FUNC.
#ifdef STRAT_STANDALONE
#include "rebuilt_callees.h"
#define RE_FUNC(type, addr) RE_FUNC_RAW_(type, RE_CONCAT(strat_re_callee_, addr))
#ifdef __cplusplus
#define RE_FN_PTR_DEF_(addr, fn) extern "C" void *const RE_CONCAT(strat_re_callee_, addr) = (void *)&(fn);
#else
#define RE_FN_PTR_DEF_(addr, fn) extern void *const RE_CONCAT(strat_re_callee_, addr) = (void *)&(fn);
#endif
// Milestone 127c: no hooks in the standalone exe. There is no 1998 image to patch, so nothing is
// registered: an RE_REPLACE keeps only the named pointer that RE_FUNC calls through, a wrap registers
// nothing (its original body is not in the exe: lines 127d-1 to 127d-3 rebuild the three wraps).
// re_register / re_install_all stay declared above, so code that names them still compiles.
#undef RE_REPLACE
#undef RE_REPLACE_SIG
#undef RE_WRAP
#undef RE_WRAP_SIG
#undef RE_WRAP_ENV
#define RE_REPLACE(addr, fn, src) RE_FN_PTR_DEF_(addr, fn)
#define RE_REPLACE_SIG(addr, fn, src, sig) RE_FN_PTR_DEF_(addr, fn)
#define RE_WRAP(addr, fn, orig, len, src)
#define RE_WRAP_SIG(addr, fn, orig, len, src, sig)
#define RE_WRAP_ENV(env, addr, fn, orig, len, src)
// M127d-10: the exe's own start-up (src/core/standalone_init.cpp), called as the FIRST
// statement of WinMain 0x00424100 (src/game/d3dapp.cpp). It runs what DllMain and
// re_startup run in the proxy build (code fixups, control word, log, crash filter,
// watchdog, run marker; docs/standalone_link.md "Start-up of the exe").
#ifdef __cplusplus
extern "C" void Strat_StandaloneInit(void);
#else
void Strat_StandaloneInit(void);
#endif
#else
// The proxy-DLL build: unchanged, byte for byte.
#define RE_FUNC(type, addr) RE_FUNC_RAW_(type, addr)
#define RE_FN_PTR_DEF_(addr, fn)
#endif
