// Differential self-test: the original 1998 function and its rebuilt version get the same inputs,
// and everything they produce is compared byte for byte.
//
// How it runs: tools/test/selftest.ps1 starts a private copy of strat.exe with STRAT_RE_SELFTEST=1.
// The loader then installs NO hooks; it only patches the exe's entry point to re_selftest_main(), so
// the game never initialises (no window, no DirectX, no CRT start-up) and the original code at every
// address is untouched. For each test and each case the body below runs twice with the same random
// sequence: first with st.fn = the original address, then with st.fn = the rebuilt function from the
// RE_REPLACE registry. Before each side the exe's writable sections (.data/.bss) are reset to their
// start-up contents and the test buffers are zeroed. After both sides the runner compares:
//   - the values passed to st.ret(),
//   - every st.buf() buffer,
//   - the whole .data/.bss of strat.exe (so writes to globals are checked without listing them),
//   - the x87 control word,
//   - the exception, if one was raised (both sides must fault the same way; e.g. an IDIV by zero).
//     A case where both fault is still compared: what the two sides wrote before the fault (st.ret,
//     buffers, globals) must match. All cases faulting = BAD; more than half = WEAK (listed, and
//     counted apart from PASS; it does not change the exit code),
//   - around every st.call(): how many bytes the function popped (ESP), whether EBX, ESI, EDI or EBP
//     changed, how many values it left on the x87 stack and the direction flag. A difference is its
//     own FAIL ("stack off by 4 bytes", "EBX changed"): that is a wrong calling convention.
// Uninitialised stack: st.call() fills 48 KB below ESP with a byte pattern (a5) before the function
// runs, on both sides. Each case also runs the ORIGINAL once more with another pattern (5a). If the
// original gives different results for the two patterns it reads stack it never wrote; the test then
// ends as UNINIT (its own class, not FAIL: the comparison with the rebuilt code means nothing there).
// NONDET = the original differs between two identical runs (a clock, a counter): fix the test.
// Results: strat_re_selftest.txt in the working directory.
//
// Writing a test (src/selftest/st_<subsystem>.cpp; one test per rebuilt function):
//   RE_SELFTEST(0x004fd520, "CDaveArchive_GetHeaderSizeByChunkType", 300) {
//       signed char t = (signed char)st.range(0, 255);
//       st.ret(st.call<int (__attribute__((fastcall)) *)(signed char)>(t));
//   }
// Rules: the function-pointer type must match the rebuilt function's declaration (convention and
// arguments); call st.buf() once per slot per run; draw all inputs from st.rand()/range()/fill() so
// both sides see the same values; only test functions that do not need the game to be initialised
// (no heap, no DirectX, no files) unless the body sets up what they read.
#pragma once
#include "re.h"
#include <stddef.h>

struct re_st_ctx;
typedef void (*re_st_body)(re_st_ctx &st);

typedef struct re_selftest {
    uintptr_t addr;          // original function address (must be RE_REPLACEd in src/)
    const char *name;
    int cases;               // how many random cases to run
    re_st_body body;
    const char *file;
    struct re_selftest *next;
    // RE_SELFTEST_SIDES: both sides get st.fn = the original address and the body
    // chooses by st.side what to run (used to test an RE_WRAP hook body, whose
    // address has no RE_REPLACE function to compare against). 0 = normal test.
    int sides_in_body;
} re_selftest;

void re_selftest_register(re_selftest *t);
// Called by re_startup() when STRAT_RE_SELFTEST is set: patches the exe entry point. Returns 0 on success.
int re_selftest_install(void);

struct re_st_ctx {
    const void *fn;          // function under test: the original address, then the rebuilt function
    int side;                // 0 = original, 1 = rebuilt
    int index;               // case number (0-based)

    // Random numbers, identical sequence on both sides of a case.
    uint32_t rand();
    uint32_t range(uint32_t lo, uint32_t hi);   // inclusive
    void fill(void *p, size_t n);

    // Test buffer `slot` (0..7) of `size` bytes (max 1 MB): zeroed, at the same address on both sides,
    // followed by an inaccessible page so an overrun faults. Compared after both sides.
    void *buf(int slot, size_t size);

    // Record a result value (compared between the two sides).
    void ret_bytes(const void *p, size_t n);
    template <class T> void ret(const T &v) { ret_bytes(&v, sizeof v); }
    void ret_ld(long double v) { ret_bytes(&v, 10); }   // x87 80-bit value (the 2 padding bytes are ignored)

    // Leave [addr, addr+len) of strat.exe's data out of the comparison (e.g. a tick counter).
    void ignore(uintptr_t addr, size_t len);

    // Call the function under test through the given function-pointer type. The call goes through
    // a stub that fills the stack below ESP with the current pattern and records the registers
    // before and after (see the top of this file); a body that calls st.fn directly gets neither.
    void *call_stub();
    template <class F, class... A> auto call(A... a) -> decltype(((F)0)(a...))
    {
        return ((F)call_stub())(a...);
    }
};

// 142-fix-1: the registrar struct gets internal linkage through an unnamed namespace
// (same ODR story as RE_REGISTER_ in re.h: `static struct re_st_reg_t_<line>` had the
// class at external linkage, so equal source lines in different st_*.cpp shared one
// COMDAT ctor; at -O0 the tests were lost/cyclic and re_selftest_main spun in its
// `for (t = g_tests; ...)` walk). The body function stays at file scope: the macro is
// followed by its { } body at the call site, and the file-scope static declaration is
// visible from inside the unnamed namespace.
#define RE_SELFTEST(addr, name, cases)                                                            \
    static void RE_CONCAT(re_st_body_, __LINE__)(re_st_ctx & st);                                 \
    namespace {                                                                                   \
    static re_selftest RE_CONCAT(re_st_, __LINE__) = {(uintptr_t)(addr), name, cases,             \
                                                      RE_CONCAT(re_st_body_, __LINE__), __FILE__, 0, 0}; \
    static struct RE_CONCAT(re_st_reg_t_, __LINE__) {                                             \
        RE_CONCAT(re_st_reg_t_, __LINE__)() { re_selftest_register(&RE_CONCAT(re_st_, __LINE__)); } \
    } RE_CONCAT(re_st_reg_, __LINE__);                                                            \
    }                                                                                             \
    static void RE_CONCAT(re_st_body_, __LINE__)(re_st_ctx & st)

// Like RE_SELFTEST, for a hook body that wraps the original (RE_WRAP): st.fn is the
// original address on BOTH sides; side 0 calls it directly, side 1 runs the hook
// logic around it (st.side tells which). The address must be registered (RE_WRAP
// or RE_REPLACE); the comparison is the same as for RE_SELFTEST.
// 142-fix-1: unnamed-namespace registrar, same as RE_SELFTEST above.
#define RE_SELFTEST_SIDES(addr, name, cases)                                                      \
    static void RE_CONCAT(re_st_body_, __LINE__)(re_st_ctx & st);                                 \
    namespace {                                                                                   \
    static re_selftest RE_CONCAT(re_st_, __LINE__) = {(uintptr_t)(addr), name, cases,             \
                                                      RE_CONCAT(re_st_body_, __LINE__), __FILE__, 0, 1}; \
    static struct RE_CONCAT(re_st_reg_t_, __LINE__) {                                             \
        RE_CONCAT(re_st_reg_t_, __LINE__)() { re_selftest_register(&RE_CONCAT(re_st_, __LINE__)); } \
    } RE_CONCAT(re_st_reg_, __LINE__);                                                            \
    }                                                                                             \
    static void RE_CONCAT(re_st_body_, __LINE__)(re_st_ctx & st)

#ifdef STRAT_STANDALONE
// Milestone 127c: the standalone exe has no self-test (build.ps1 -Standalone leaves src/selftest out).
// Should a test body ever sit in another file, it compiles as an unused static function and is
// never registered. The macros are followed by the body, so they cannot expand to nothing.
#undef RE_SELFTEST
#undef RE_SELFTEST_SIDES
#define RE_SELFTEST(addr, name, cases) \
    [[maybe_unused]] static void RE_CONCAT(re_st_body_, __LINE__)(re_st_ctx & st)
#define RE_SELFTEST_SIDES(addr, name, cases) \
    [[maybe_unused]] static void RE_CONCAT(re_st_body_, __LINE__)(re_st_ctx & st)
#endif
