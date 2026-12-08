// src/core/crt_compat.cpp - M124b: VA -> compat-function table for the library code game
// code calls directly (see crt_compat.h for what this is for, and why nothing in the proxy
// build may call into it).
//
// Row source: docs/crt_calls.md (tools/scripts/crt_calls.py, milestone 124a), table 1 =
// every block start inside the three library ranges. Kept rows = the 60 functions with
// game call sites > 0 - exactly what the standalone build (M127) must resolve. Dropped
// rows: library functions reached only from other library code (they disappear when
// SmartHeap/CRT internals are not rebuilt), the DLL import thunks and the M110/M111 game
// blocks in the same zone (docs/crt_calls.md table 2 - never shim them as CRT), and the
// SmartHeap-range thunk GetCurrentThreadId 0x00527180 (JMP [0x006005a0]).
//
// `name`/`cls`/`convention` were UNVERIFIED AI Studio labels as recorded by 124a. Only the
// VAs and the call-site evidence are from the binary; each milestone (124c..124h) re-derives
// name/convention from decomp/strat_all.asm before setting `target`. M124c (session 206)
// re-derived the 5 SmartHeap heap rows from asm and filled their targets - see the shims
// below the table comment.
#include "crt_compat.h"
#include <stdlib.h>   // host heap for the M124c shims (standalone build only)
#include <string.h>   // memset
#include <stdio.h>    // M124e host stdio (standalone build only)
#include <time.h>     // M124e mktime for the _findfirst time stamps
#include <direct.h>   // M124e _getcwd/_getdcwd/_splitpath/_makepath (MinGW)
#include <stdarg.h>   // va_list / va_start for the sprintf compat shims
#include <windows.h>  // M124e: DeleteFileA/FindFirstFileA... exact Win32 shape
#include <math.h>     // M124f: host fmod/pow/floor (standalone build only)
#include <process.h>  // M124h: host _beginthread for the _beginthread shim
#include "re.h"      // M124i: RE_FUNC() for the live-library bridge

// ---------------------------------------------------------------------------
// M124i: the bridge flag (TASKS 124i gate `crt_calls.py --check`: no rebuilt
// function may call a library VA; all of src/ goes through the compat entries,
// and THIS file is the only one allowed to name library VAs).
// loader/dinput_proxy.cpp DllMain sets it when the original strat.exe image is
// live (proxy dinput.dll and the selftest harness); unit_tests.exe and the M127
// standalone build never do. With the flag set every game-reached compat entry
// forwards to the ORIGINAL SmartHeap/CRT body, so the game keeps its own heap,
// stdio/_iob state, [ptd] rand seed, MSVC6 printf output and the CRT atexit/
// exit path - byte-identical to the old RE_FUNC() call macros in src/. With
// the flag clear the host compat bodies above run (M124c-h contracts).
// ---------------------------------------------------------------------------
extern "C" volatile long g_crt_lib_live = 0;
extern "C" void crt_compat_set_lib_live(int on) { g_crt_lib_live = on; }

// ---------------------------------------------------------------------------
// M124c heap shims. Convention + observable contract re-derived from
// decomp/strat_all.asm this session (the docs/crt_calls.md labels "crt_malloc",
// "crt_calloc", "crt_realloc", "crt_free", "crt_operator_new" and their
// "__cdecl, RET 0" entries are CONFIRMED against the asm below).
// The standalone build has no SmartHeap engine: every game call to one of these
// VAs reaches the shim, which keeps the original's calling convention and
// allocation contract and leaves the pool machinery (0x00523440 lazy pool init,
// 0x00523f90/0x005246f0 MemAllocPtr/MemReAllocPtr, new-handler 0x005234b0,
// pool globals 0x0056f934/0x0056f95c) to the host heap.
// M127d-5: since that build never sets g_crt_lib_live (no DllMain in the exe), the
// five heap shims are split - `#ifdef STRAT_STANDALONE` calls the MinGW heap and
// names no 1998 address, `#else` is the old body byte for byte (live bridge first).
// ---------------------------------------------------------------------------

// 0x005230f0 "crt_malloc" (asm 005230f0..0052315c, read this session):
// __cdecl, size at E+0x4, bare RET (callers PUSH/CALL/ADD ESP,4 - e.g.
// 0048d546..551). Contract read in asm:
//  - size == 0 allocates 4 bytes (0052311a); else (size+3)&~3 (00523121-24);
//  - pool init failure (0x00523440 leaves [0x0056f934]==0) -> NULL;
//  - on out-of-memory it calls the new handler 0x005234b0(size,1) and retries
//    while that returns non-zero; with no handler it returns NULL (game call
//    sites store the result unconditionally and many deref it, so an OOM in
//    the original either yields a pointer or faults right after).
#ifdef STRAT_STANDALONE
// 140k-fix-2 (2026-11-21) & 140e (2026-11-22): standalone heap poison and address-shuffle shims.
// Fresh SmartHeap pages arrive zeroed (so game code reading uninitialized fields sees 0), whereas
// STRAT_RE_HEAP_FILL=<hex>|off tests uninitialized heap reads and STRAT_RE_HEAP_SHUFFLE=<seed>
// allocates a random 16..4096-byte pad before each block (moving blocks on every realloc) to detect
// pointer-address ordering dependencies. When shuffle is off/0/unset, keep the zero-header fast path.
static constexpr uint32_t kStratHeapMagic = 0x53544850u; // 'STHP'

struct StratHeapHeader {
    uint32_t magic;
    size_t   alloc_size;
    void    *pad_ptr;
    uint32_t reserved;
};
static_assert(sizeof(StratHeapHeader) == 16, "StratHeapHeader must preserve 8/16-byte payload alignment");

static SRWLOCK  g_heap_rng_lock = SRWLOCK_INIT;
static LONG     g_heap_init_state = 0; // 0 = uninit, 1 = initializing, 2 = ready
static int      g_heap_fill = 0;       // -1 = no fill ('off'), else 0..255 (default 0)
static bool     g_heap_shuffle_enabled = false;
static uint32_t g_heap_shuffle_state = 0;

static void Strat_HeapInitOnce(void)
{
    if (InterlockedCompareExchange(&g_heap_init_state, 1, 0) == 0) {
        const char *e = getenv("STRAT_RE_HEAP_FILL");
        if (e == NULL || *e == 0)
            g_heap_fill = 0;
        else if (strcmp(e, "off") == 0)
            g_heap_fill = -1;
        else
            g_heap_fill = (int)(strtoul(e, NULL, 16) & 0xffu);

        const char *shuf = getenv("STRAT_RE_HEAP_SHUFFLE");
        if (shuf && shuf[0] != '\0' && strcmp(shuf, "off") != 0) {
            char *endp = NULL;
            unsigned long seed = strtoul(shuf, &endp, 0);
            if (endp != shuf && seed != 0) {
                g_heap_shuffle_enabled = true;
                g_heap_shuffle_state = (uint32_t)seed;
            }
        }
        InterlockedExchange(&g_heap_init_state, 2);
    } else {
        while (InterlockedCompareExchange(&g_heap_init_state, 2, 2) != 2)
            Sleep(0);
    }
}

static void *Strat_AllocShufflePad(void)
{
    if (!g_heap_shuffle_enabled)
        return NULL;
    AcquireSRWLockExclusive(&g_heap_rng_lock);
    uint32_t x = g_heap_shuffle_state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    if (x == 0)
        x = 0x9E3779B9u;
    g_heap_shuffle_state = x;
    ReleaseSRWLockExclusive(&g_heap_rng_lock);

    size_t pad_size = (16u + (size_t)(x % (4096u - 16u + 1u))) & ~(size_t)3u;
    void *pad = malloc(pad_size);
    if (pad)
        *(volatile uint8_t *)pad = (uint8_t)x;
    return pad;
}

static void *Strat_HeapAllocRaw(size_t rounded_size, bool zero_fill)
{
    Strat_HeapInitOnce();
    if (!g_heap_shuffle_enabled) {
        void *p = malloc(rounded_size);
        if (p) {
            if (zero_fill)
                memset(p, 0, rounded_size);
            else if (g_heap_fill >= 0)
                memset(p, g_heap_fill, rounded_size);
        }
        return p;
    }

    void *pad = Strat_AllocShufflePad();
    StratHeapHeader *hdr = (StratHeapHeader *)malloc(sizeof(StratHeapHeader) + rounded_size);
    if (!hdr) {
        if (pad)
            free(pad);
        return NULL;
    }
    hdr->magic = kStratHeapMagic;
    hdr->alloc_size = rounded_size;
    hdr->pad_ptr = pad;
    hdr->reserved = 0;

    void *payload = (void *)(hdr + 1);
    if (zero_fill)
        memset(payload, 0, rounded_size);
    else if (g_heap_fill >= 0)
        memset(payload, g_heap_fill, rounded_size);
    return payload;
}
#endif

void *crt_malloc(size_t size)
{
#ifdef STRAT_STANDALONE
    // M127d-5: the exe has no SmartHeap image to forward to and DllMain never sets
    // g_crt_lib_live, so this side names no 1998 address at all: MinGW malloc with
    // the original's size contract (0 -> 4 bytes, else (size+3)&~3).
    size = size ? ((size + 3) & ~(size_t)3) : 4;
    return Strat_HeapAllocRaw(size, false);
#else
    if (g_crt_lib_live)
        return RE_FUNC(void *(__cdecl *)(size_t), 0x005230f0)(size);
    size = size ? ((size + 3) & ~(size_t)3) : 4;
    return malloc(size); // new-handler retry loop dropped: nothing installs one
#endif
}

// 0x00523160 "crt_calloc" (asm 00523160..005231bf, read this session):
// __cdecl(num@E+0x4, size@E+0x8), bare RET. total = num*size by IMUL (00523162-66)
// - 32-bit wrap, no overflow check - then the same 0->4 / round-up-to-4 as
// crt_malloc, and ONE call to MemAllocPtr 0x00523f90 with the third argument
// hardcoded 1 (00523198 PUSH 1), where crt_malloc passes the pool option bit
// ([0x0056f95c] & 8): the body has NO memset, so the zero-fill of calloc
// happens inside the pool engine keyed on that call flag.
// Same lazy init and new-handler retry loop as crt_malloc.
void *crt_calloc(size_t num, size_t size)
{
#ifdef STRAT_STANDALONE
    // M127d-5: standalone side, no 1998 address named. One MinGW malloc of the
    // 32-bit-wrapped product (00523162-66 IMUL wraps, no overflow check), then the
    // original's 0 -> 4 / round-up-to-4, then the zero-fill that the flag 1 at
    // 00523198 asks the pool engine for (even when STRAT_RE_HEAP_FILL is set).
    size_t total = num * size;
    total = total ? ((total + 3) & ~(size_t)3) : 4;
    return Strat_HeapAllocRaw(total, true);
#else
    if (g_crt_lib_live)
        return RE_FUNC(void *(__cdecl *)(size_t, size_t), 0x00523160)(num, size);
    size_t total = num * size;             // 00523162-66: wraps like the IMUL
    total = total ? ((total + 3) & ~(size_t)3) : 4;
    void *p = malloc(total);
    if (p)
        memset(p, 0, total);               // what the flag 1 at 00523198 asks for
    return p;
#endif
}

// 0x005231c0 "crt_realloc" (asm 005231c0..0052321b, read this session):
// __cdecl(ptr@E+0x4, newsize@E+0x8), bare RET (callers PUSH/CALL/ADD ESP,8 -
// e.g. 00492af7-af9). Contract read in asm:
//  - ptr == NULL      -> return crt_malloc(newsize) (005231cd-ce);
//  - newsize == 0     -> crt_free(ptr) and return NULL (005231dc-e5; UCRT's
//                        realloc(p,0) does NOT promise that, so mirror it here);
//  - else newsize = (newsize+3)&~3 (0052320c-10; the 005231f9 re-TEST of
//    newsize is dead - it is already known non-zero, and its 0->4 block at
//    005231fd unreachable) and the call goes to sh_MemReAllocPtr 0x005246f0
//    (stdcall, RET 0xC - it cleans the three pushes) with the pool option bit
//    as third argument. No new-handler loop here: 0x005246f0 returns NULL on
//    failure and the callers' "realloc-fail -> return 0" paths in src/ model
//    exactly that.
void *crt_realloc(void *ptr, size_t newsize)
{
#ifdef STRAT_STANDALONE
    // M127d-5: standalone side, no 1998 address named. Same NULL/0 contract as the
    // comment above: NULL -> crt_malloc(newsize) (which rounds and maps 0 -> 4),
    // newsize 0 -> crt_free(ptr) and return NULL (UCRT's realloc(p,0) does not promise
    // that), else MinGW realloc (or fresh shuffled block) of the rounded size.
    if (!ptr)
        return crt_malloc(newsize);
    if (!newsize) {
        crt_free(ptr);
        return 0;
    }
    Strat_HeapInitOnce();
    newsize = (newsize + 3) & ~(size_t)3;
    if (!g_heap_shuffle_enabled) {
        size_t oldsize = _msize(ptr);
        void *p = realloc(ptr, newsize);
        if (p && g_heap_fill >= 0 && newsize > oldsize)
            memset((uint8_t *)p + oldsize, g_heap_fill, newsize - oldsize); // grown tail: fresh memory
        return p;
    }

    StratHeapHeader *old_hdr = ((StratHeapHeader *)ptr) - 1;
    if (old_hdr->magic != kStratHeapMagic) {
        void *p = realloc(ptr, newsize);
        return p;
    }
    size_t old_size = old_hdr->alloc_size;
    void *new_pad = Strat_AllocShufflePad();
    StratHeapHeader *new_hdr = (StratHeapHeader *)malloc(sizeof(StratHeapHeader) + newsize);
    if (!new_hdr) {
        if (new_pad)
            free(new_pad);
        return NULL;
    }
    new_hdr->magic = kStratHeapMagic;
    new_hdr->alloc_size = newsize;
    new_hdr->pad_ptr = new_pad;
    new_hdr->reserved = 0;

    uint8_t *new_payload = (uint8_t *)(new_hdr + 1);
    size_t copy_size = (old_size < newsize) ? old_size : newsize;
    memcpy(new_payload, ptr, copy_size);
    if (g_heap_fill >= 0 && newsize > old_size)
        memset(new_payload + old_size, g_heap_fill, newsize - old_size);

    if (old_hdr->pad_ptr)
        free(old_hdr->pad_ptr);
    old_hdr->magic = 0;
    free(old_hdr);
    return new_payload;
#else
    if (g_crt_lib_live)
        return RE_FUNC(void *(__cdecl *)(void *, size_t), 0x005231c0)(ptr, newsize);
    if (!ptr)
        return crt_malloc(newsize);                        // 005231cd-ce
    if (!newsize) {
        free(ptr);                                         // 005231dc-dd
        return 0;                                          // 005231e5
    }
    return realloc(ptr, (newsize + 3) & ~(size_t)3);       // 0052320c-10,00523215
#endif
}

// 0x00523220 "crt_free" (asm 00523220..0052322e, read this session):
// 15 bytes, __cdecl(ptr@E+0x4), bare RET (callers PUSH/CALL/ADD ESP,4). A NULL
// guard plus a call into the SmartHeap free engine 0x00524550 (which cleans its
// own argument: neither crt_free nor its callers adjust ESP after it).
// free(NULL) is a no-op - kept; game code leans on it (1221 call sites, the
// src/ Mem_Free macro). It also serves as `operator delete`: crt_calls.md has
// NO game-reached operator-delete row - the delete sites go through 0x00523220.
void crt_free(void *ptr)
{
#ifdef STRAT_STANDALONE
    // M127d-5: standalone side, no 1998 address named. The NULL guard is kept even
    // though C's free(NULL) is a no-op - it is what asm 00523224 does and game code
    // leans on it (the src/ Mem_Free macro, also as `operator delete`).
    if (!ptr)
        return;
    Strat_HeapInitOnce();
    if (!g_heap_shuffle_enabled) {
        free(ptr);
        return;
    }
    StratHeapHeader *hdr = ((StratHeapHeader *)ptr) - 1;
    if (hdr->magic != kStratHeapMagic) {
        free(ptr);
        return;
    }
    if (hdr->pad_ptr)
        free(hdr->pad_ptr);
    hdr->magic = 0;
    free(hdr);
#else
    if (g_crt_lib_live) {
        RE_FUNC(void (__cdecl *)(void *), 0x00523220)(ptr);
        return;
    }
    if (ptr)
        free(ptr);
#endif
}

// 0x00523420 "crt_operator_new" (asm 00523420..00523431, read this session):
// __cdecl(size@E+0x4), bare RET; it pushes (size,0,0), CALLs sh_shi_new
// 0x005233b0 and ADD ESP,0xC (cdecl 3 args, RET 0 - confirms crt_calls.md for
// both). sh_shi_new's body (asm 005233b0..0052341d, read this session) shows
// the contract:
//  - size == 0 -> 1 (005233b7-bb INC EDI) - differs from crt_malloc's 0 -> 4;
//    no 4-rounding at this level (MemAllocPtr 0x00523f90 rounds the block);
//  - arg2 = per-call option flags (here 0), OR'd with the pool option bit
//    ([0x0056f95c] & 8) at 005233c9; arg3 = alternate pool, 0 -> default pool
//    0x0056f934 with lazy init;
//  - on failure: retry while the new-handler call 0x005234b0(size,0) returns
//    non-zero; then if global 0x0056f92c is non-NULL CALL it and retry forever
//    (00523414-16), else return NULL (00523418). Whole-image check this
//    session: 0x0056f92c has exactly ONE reference (the read at 00523401), so
//    nothing installs a C++ new handler and `new` returns NULL on OOM - the
//    shim's contract via the host malloc.
void *crt_operator_new(size_t size)
{
#ifdef STRAT_STANDALONE
    // M127d-5: standalone side, no 1998 address named. sh_shi_new maps size 0 to 1
    // (005233bb INC EDI), not to crt_malloc's 4, and with no new handler installed
    // anywhere (0x0056f92c has one read, no write) an OOM returns NULL - which the
    // MinGW malloc already does. The rounding is crt_malloc's (00523f90 rounds).
    return crt_malloc(size ? size : 1);
#else
    if (g_crt_lib_live)
        return RE_FUNC(void *(__cdecl *)(size_t), 0x00523420)(size);
    return crt_malloc(size ? size : 1); // 1 for size 0 (005233bb), not 4
#endif
}

// ---------------------------------------------------------------------------
// M124d string/memory shims (session 207). Convention + observable contract
// re-derived from decomp/strat_all.asm per function; the docs/crt_calls.md
// label only stays where the asm confirms it. The standalone build (M127)
// maps each game call to the host CRT through these; the proxy build never
// calls them (no hooks, same rule as the 124b/124c rows).
// M127d-6 (session 298): all fourteen rows split - `#ifdef STRAT_STANDALONE` calls
// the MinGW function of the same name, or hand-writes the MSVC 6 behaviour where the
// docs/crt_calls.md row or the 124d asm comment records a difference (atoi wraps
// mod 2^32; strncmp/strnicmp/stricmp return only {+1,0,-1}; strdup allocates through
// crt_malloc; strlwr/toupper are C-locale ASCII-only); `#else` is byte for byte.
// ---------------------------------------------------------------------------

// 0x00527ee0 "memmove" (asm 00527ee0..00528177, size 664, read this session):
// __cdecl(dst@E+0x4, src@E+0x8, count@E+0xc), bare RET (no RET imm), returns
// dst - every exit loads MOV EAX,[EBP+0x8] (e.g. 00528038). Overlap decision
// at 00527ef4-ef6 (CMP EDI,ESI / JBE forward / JC 00528078 backward: ESI/EDI
// set to the ends minus 4, STD + REP MOVSD + CLD). The forward side has the
// alignment-repair copy loops (LAB_00527f1c etc.) and 8-dword jump-table
// blocks. count == 0 -> pure no-op returning dst; no NULL checks (MSVC6 has
// none here either). Byte-exact behaviour equals standard memmove.
void *crt_memmove(void *dst, const void *src, size_t count)
{
#ifdef STRAT_STANDALONE
    // M127d-6: row 0x00527ee0 "memmove" is MODERN_CRT_EQUIVALENT (docs/crt_calls.md
    // line 132) and the asm (00527ee0..00528177: overlap decision at 00527ef4-ef6)
    // is byte-exact standard memmove, so the standalone side calls MinGW memmove
    // directly and names no 1998 address.
    return memmove(dst, src, count);
#else
    if (g_crt_lib_live)
        return RE_FUNC(void *(__cdecl *)(void *, const void *, size_t), 0x00527ee0)(dst, src, count);
    return memmove(dst, src, count);
#endif
}

// 0x00528220 "strncpy" (asm 00528220..0052831d, size 254, read this session):
// __cdecl(dst@E+0x4, src@E+0x8, n@E+0xc), bare RET, returns dst. n == 0 ->
// immediate return (00528225-27). Copies at most n bytes of src; when src's
// NUL comes within n it is COPIED (0052824d-4f -> LAB_0052827a stores the zero
// byte, then dword-fast zero padding to exactly n bytes, LAB_00528294..316).
// If src has no NUL in the first n bytes, exactly n bytes are written and dst
// is NOT terminated (DEC ECX/JZ 00528272 return at 0052824b-4c). That is
// standard C strncpy; the 0x7efefeff dword NUL-scan block (LAB_005282b1) is
// only the speed path.
char *crt_strncpy(char *dst, const char *src, size_t n)
{
#ifdef STRAT_STANDALONE
    // M127d-6: row 0x00528220 "strncpy" MODERN_CRT_EQUIVALENT (docs/crt_calls.md
    // line 133); the asm (00528220..0052831d) is standard C strncpy (NUL copied and
    // zero-padding to n; no termination when src has no NUL within n) - MinGW
    // strncpy does the same.
    return strncpy(dst, src, n);
#else
    if (g_crt_lib_live)
        return RE_FUNC(char *(__cdecl *)(char *, const char *, size_t), 0x00528220)(dst, src, n);
    return strncpy(dst, src, n);
#endif
}

// 0x00528e60 "atoi" (asm 00528e60..00528e6d, size 14, read this session):
// __cdecl(str@E+0x4), bare RET, returns EAX. It is a 14-byte wrapper:
// PUSH str; CALL 0x00528dc0 (_atol); ADD ESP,4. 0x00528dc0 (asm
// 00528dc0..00528e58, read this session; NOT itself in the game-reached 60-row
// table): skips while _ctype bit 0x8 (_SPACE) is set - via the static default
// table [0x00570460] word-pair while locale flag [0x0057066c] <= 1, else via
// _isctype 0x0052e4a0 - then takes ONE '+'/'-' char, then digit loop
// EBX = EBX*10 + (c-'0') (00528e3b-49, LEA chain: pure 32-bit IMUL, NO
// saturation/clamping), stopping at the first non-0x4 (_DIGIT) char; finally
// NEG if the first post-space char was '-' (00528e4b-52). So _atol is 32-bit
// (no 64-bit accumulator) and _atoi is its low word: huge inputs WRAP mod
// 2^32, unlike modern UCRT atoi/_strtoi64 which clamp - hence the manual
// reimplementation below. The game never calls setlocale (not in the 60-row
// table, docs/crt_calls.md), so the C-locale bit sets (_SPACE = 0x09..0x0D and
// 0x20, _DIGIT = '0'..'9') are what the original uses in practice.
long crt_atol(const char *s)
{
    while (*s == ' ' || (*s >= '\t' && *s <= '\r'))  // 00528dc8-8df7: _ctype 0x8
        s++;
    const char *first = s;                          // 00528e03 MOV EBP,ESI
    if (*s == '-' || *s == '+')                     // 00528e00-0e11
        s++;
    long acc = 0;                                   // 00528e13 XOR EBX,EBX
    while (*s >= '0' && *s <= '9')                  // 00528e15-8e49: _ctype 0x4
        acc = acc * 10 + (*s++ - '0');              // 00528e3b-43 wraps like the IMUL
    if (*first == '-')                              // 00528e4b-52
        acc = -acc;
    return acc;
}

int crt_atoi(const char *s)
{
#ifdef STRAT_STANDALONE
    // M127d-6: row 0x00528e60 is flagged MODERN_CRT_EQUIVALENT (docs/crt_calls.md
    // line 158), but the 124d asm records a difference: the body is the 32-bit
    // _atol wrapper (digit loop 00528e3b-49 wraps via IMUL), while modern
    // atoi/_strtoi64 CLAMP huge inputs. MSVC 6 behaviour = the hand-written
    // crt_atol above (which names no 1998 address), low word at 00528e65.
    return (int)crt_atol(s);                        // 00528e65: the low word, sign-extended
#else
    if (g_crt_lib_live)
        return RE_FUNC(int (__cdecl *)(const char *), 0x00528e60)(s);
    return (int)crt_atol(s);                        // 00528e65: the low word, sign-extended
#endif
}

// 0x005291f0 "_strchr" (asm 005291f0..005292ab, size 193, read this session):
// __cdecl(str@E+0x4, c@E+0x8) - only the LOW BYTE of c is compared (005291f2
// MOV AL,[ESP+8]), bare RET. Byte-walk until dword-aligned (LAB_00529208),
// then the 0x7efefeff dword scan for the target byte or NUL; a found match
// returns the pointer (LEA EAX,[EDX-k] tails), passing the terminating NUL
// without a match returns EAX = 0 (LAB_00529265) - so c == 0 matches the
// terminator, exactly standard strchr.
char *crt_strchr(const char *s, int c)
{
#ifdef STRAT_STANDALONE
    // M127d-6: row 0x005291f0 "strchr" MODERN_CRT_EQUIVALENT (docs/crt_calls.md
    // line 163); asm 005291f0..005292ab compares only the low byte of c and matches
    // the NUL for c == 0 - standard strchr, so MinGW strchr directly.
    return const_cast<char *>(strchr(s, c));
#else
    if (g_crt_lib_live)
        return RE_FUNC(char *(__cdecl *)(const char *, int), 0x005291f0)(s, c);
    return const_cast<char *>(strchr(s, c));
#endif
}

// 0x00529320 "_strpbrk" (asm 00529320..00529359, size 58, read this session):
// __cdecl(str@E+0x4, accept@E+0x8), bare RET. Builds a 256-bit stack bitmap
// of the accept-set bytes (BTS [ESP],EAX at 0052933b), then scans str with
// BT [ESP],EAX / JNC (00529344-4f); returns the first byte that is in the set
// (LEA EAX,[ESI-1]) or EAX = 0 (pre-cleared at 00529324: empty str, empty set
// and no match all fall to LAB_00529354). Standard strpbrk (bytes are
// unsigned for the bitmap index).
char *crt_strpbrk(const char *s, const char *set)
{
#ifdef STRAT_STANDALONE
    // M127d-6: row 0x00529320 "strpbrk" MODERN_CRT_EQUIVALENT (docs/crt_calls.md
    // line 165); asm 00529320..00529359 = 256-bit accept bitmap scan, unsigned
    // bytes, 0 when empty/no match - standard strpbrk, so MinGW strpbrk directly.
    return const_cast<char *>(strpbrk(s, set));
#else
    if (g_crt_lib_live)
        return RE_FUNC(char *(__cdecl *)(const char *, const char *), 0x00529320)(s, set);
    return const_cast<char *>(strpbrk(s, set));
#endif
}

// 0x00529990 "_strstr" (asm 00529990..00529a0f, size 128, read this session):
// __cdecl(hay@E+0x4, needle@E+0x8), bare RET. needle[0] == 0 -> returns hay
// (0052999d-9f -> LAB_00529a0a); single-byte needle -> TAIL-JMP into
// _strchr's scan loop (005299fc-ff: MOV AL,DL; JMP 0x005291f6 - the same
// shared code 0x005291f0 enters at LAB_005291f6, returning ptr/0); the general
// path scans for needle[0] (DL) and then compares the rest pairwise
// (LAB_005299ca..ff). Returns the match pointer or EAX = 0 (005299c7).
// Standard strstr (MinGW/UCRT strstr also special-cases one-char needles).
char *crt_strstr(const char *hay, const char *needle)
{
#ifdef STRAT_STANDALONE
    // M127d-6: row 0x00529990 "strstr" MODERN_CRT_EQUIVALENT (docs/crt_calls.md
    // line 182); asm 00529990..00529a0f is standard (empty needle -> hay, 1-byte
    // needle tail-jumps into the strchr scan), so MinGW strstr directly.
    return const_cast<char *>(strstr(hay, needle));
#else
    if (g_crt_lib_live)
        return RE_FUNC(char *(__cdecl *)(const char *, const char *), 0x00529990)(hay, needle);
    return const_cast<char *>(strstr(hay, needle));
#endif
}

// 0x00535db0 "_strncmp" (asm 00535db0..00535de7, size 56, read this session):
// __cdecl(s1@E+0x4, s2@E+0x8, n@E+0xc), bare RET. n == 0 -> 0 (JECXZ
// 00535db9); strlen(s1)+1 caps the CMPSB run at 00535dc2-8b (00535dc6-8c:
// ECX = min(n, len(s1)+1), s1's NUL always ends the REPE scan), then
// REPE CMPSB / sign-of-last-byte-pair at 00535dd1-84e1. Return is ONLY the
// sign {+1, 0, -1} (JA +1, fall -2 NOT +1 = -1): a magnitude would break
// nothing at the three game sites (all test 0 at 0x00539aca..), but the shim
// keeps the sign form to match the original exactly.
int crt_strncmp(const char *s1, const char *s2, size_t n)
{
#ifdef STRAT_STANDALONE
    // M127d-6: row 0x00535db0 is flagged MODERN_CRT_EQUIVALENT (docs/crt_calls.md
    // line 398) but the asm records the difference: 00535dd1-84e1 returns ONLY the
    // sign {+1,0,-1} (JA +1, fall -1), while a host strncmp returns a difference
    // MAGNITUDE. MSVC 6 sign form written by hand around the MinGW call.
    int r = strncmp(s1, s2, n);   // same stop rules (n=0, s1 NUL, s2 NUL)
    return (r > 0) - (r < 0);     // MSVC6 returns only {+1,0,-1} here
#else
    if (g_crt_lib_live)
        return RE_FUNC(int (__cdecl *)(const char *, const char *, size_t), 0x00535db0)(s1, s2, n);
    int r = strncmp(s1, s2, n);   // same stop rules (n=0, s1 NUL, s2 NUL)
    return (r > 0) - (r < 0);     // MSVC6 returns only {+1,0,-1} here
#endif
}

// 0x00536e60 "_strdup" (asm 00536e60..0x00536eaf, size 80, read this session;
// the AI name "NEEDS_SHIM NULL-safe" from Q0007 is CONFIRMED by the asm):
// __cdecl(str@E+0x4), bare RET. NULL input -> NULL (00536e67-69); len =
// strlen(str)+1 (00536e6d-76); the allocation goes through the SmartHeap
// entry crt_malloc 0x005230f0 (00536e77) - the shim calls the M124c
// crt_malloc, so on the standalone build strdup/free stay on one heap;
// allocation failure -> NULL (00536e81-83); then len bytes INCLUDING the NUL
// are copied (REP MOVSD + MOVSB tail) and the block is returned. No
// size special case of its own: crt_malloc's round-to-4 applies (1 -> 4).
char *crt_strdup(const char *s)
{
#ifdef STRAT_STANDALONE
    // M127d-6: row 0x00536e60 "_strdup" NEEDS_SHIM (docs/crt_calls.md line 416) -
    // the difference is the ALLOCATION: 00536e77 routes it through crt_malloc, not
    // through a library strdup. Same hand-written shape (NULL -> NULL 00536e69,
    // crt_malloc(strlen+1) -> standalone heap with the M127d-5 round-to-4, failure
    // -> NULL 00536e83, copy incl. NUL), and crt_malloc names no 1998 address here.
    if (!s)
        return 0;                       // 00536e69
    size_t len = strlen(s) + 1;         // 00536e6d-76
    char *p = (char *)crt_malloc(len);  // 0x005230f0 at 00536e77
    if (!p)
        return 0;                       // 00536e83
    memcpy(p, s, len);                  // 00536e9a-84a4
    return p;
#else
    if (g_crt_lib_live)
        return RE_FUNC(char *(__cdecl *)(const char *), 0x00536e60)(s);
    if (!s)
        return 0;                       // 00536e69
    size_t len = strlen(s) + 1;         // 00536e6d-76
    char *p = (char *)crt_malloc(len);  // 0x005230f0 at 00536e77
    if (!p)
        return 0;                       // 00536e83
    memcpy(p, s, len);                  // 00536e9a-84a4
    return p;
#endif
}

// 0x005373c0 "_itoa" (asm 005373c0..005373fc, size 61, read this session):
// __cdecl(val@E+0x4, buf@E+0x8, radix@E+0xc), bare RET (callers ADD ESP,0xc),
// returns buf (005373e4/005373f9 MOV EAX,ESI). It is a wrapper: only
// radix == 10 AND val < 0 take the signed path (005373c8-73d0, flag 1 at
// 005373d6), everything else calls the engine 0x00537400 (asm
// 00537400..00537460, read this session; NOT game-reached itself) with flag 0,
// i.e. negative values with radix != 10 print as UNSIGNED (itoa(-1,b,16) =
// "ffffffff"). Engine: optional '-' + NEG (INT_MIN -> 0x80000000 prints
// "-2147483648" correctly), then the do-while digit loop at LAB_00537426 with
// TWO redundant DIV EBP per digit, digit chars 0..9 then r + 0x57 -
// LOWERCASE a-z for hex ("ff", not "FF" - matters: modelmgr writes hex names);
// no radix validation anywhere: radix 0 DIV-faults, radix 1 loops emitting
// '0'. The shim's k<33 cap deviates for radix<=1 only (original: fault/
// infinite), chosen because build.ps1 treats UB as fatal; every game site
// pushes 10 or 16 (15 call sites, e.g. ADD ESP,0xc at 0x0042867c).
char *crt_itoa(int val, char *buf, int radix)
{
#ifdef STRAT_STANDALONE
    // M127d-6: row 0x005373c0 "_itoa" MODERN_CRT_EQUIVALENT (docs/crt_calls.md line
    // 420): MinGW's _itoa carries the same MSVC semantics the asm records (signed
    // only for radix == 10 at 005373c8-73d0, negative values print UNSIGNED for any
    // other radix, LOWERCASE a-z at 00537434-8343b). The hand-written engine in the
    // #else side additionally caps radix <= 1 instead of DIV-faulting/hanging (see
    // the comment above); no game site passes such a radix (15 sites, always 10/16).
    return _itoa(val, buf, radix);
#else
    if (g_crt_lib_live)
        return RE_FUNC(char *(__cdecl *)(int, char *, int), 0x005373c0)(val, buf, radix);
    char *p = buf;
    unsigned int u;
    if (radix == 10 && val < 0) {               // 005373c8-73d0
        *p++ = '-';                             // 00537414
        u = (unsigned int)(0 - (unsigned int)val); // 00537418 NEG (INT_MIN stays 0x80000000)
    } else {
        u = (unsigned int)val;                  // flag 0 at 005373ec
    }
    char tmp[33];
    int k = 0;
    do {                                        // LAB_00537426: always one digit
        unsigned int d = u % (unsigned int)radix; // 0053742a DIV EBP (unchecked)
        u /= (unsigned int)radix;
        tmp[k++] = (char)(d + (d <= 9 ? 0x30 : 0x57)); // 00537434-8343b: LOWERCASE
    } while (u && k < 33);                      // 00537448 JA (k cap: see comment)
    while (k)
        *p++ = tmp[--k];                        // LAB_0053744e reverse
    *p = 0;                                     // 0053744a
    return buf;
#endif
}

// 0x00537470 "_strnicmp" (asm 00537470..00537570, size 257, read this session):
// __cdecl(a@E+0x4, b@E+0x8, n@E+0xc), bare RET. n == 0 -> 0 (00537479-7b).
// With the locale flag [[0x005f0428]+8] == 0 (the game) the ASCII path
// 00537493-84dc: bytes UNSIGNED, either byte NUL ends the loop (raw pair
// compared -> 0/-1/+1, 005374c5-84dc), otherwise BOTH bytes are folded
// LOWER case (BH=0x41, BL=0x5a, ADD 0x20 at 005374aa-84bc - note: stricmp
// folded UPPER, this folds lower; same sign either way) and compared; equal
// bytes DEC ECX and continue, the n-th equal pair falls to LAB_005374c5 -> 0.
// Result is ONLY the sign {+1,0,-1} (MOV ECX,-1 / JC / NEG at 005374cf-84dc),
// unlike host _strnicmp (difference magnitude) -> sign-normalized shim. The
// locale path calls _tolower_l 0x00530c10 per byte; same shape, dropped.
// UCRT _strnicmp starts in the C locale and only sign matters after
// normalization, so the host call is safe here (standalone build; both game
// sites at 0x004182fb/0x0041830f are inside CNetConnectionWizard_IsDirectPlayProviderIPXorTCP (0x004182d0)).
int crt_strnicmp(const char *a, const char *b, size_t n)
{
#ifdef STRAT_STANDALONE
    // M127d-6: row 0x00537470 is flagged MODERN_CRT_EQUIVALENT (docs/crt_calls.md
    // line 422) but the asm records the difference: the ASCII path 005374cf-84dc
    // returns ONLY the sign {+1,0,-1}, while host _strnicmp returns a difference
    // magnitude; MSVC 6 sign form written by hand around the MinGW call (folding
    // case and the n/NUL stop rules are the same there).
    int r = _strnicmp(a, b, n);     // same stop rules (n, NUL in either string)
    return (r > 0) - (r < 0);       // MSVC6 here returns only {+1,0,-1}
#else
    if (g_crt_lib_live)
        return RE_FUNC(int (__cdecl *)(const char *, const char *, size_t), 0x00537470)(a, b, n);
    int r = _strnicmp(a, b, n);     // same stop rules (n, NUL in either string)
    return (r > 0) - (r < 0);       // MSVC6 here returns only {+1,0,-1}
#endif
}

// 0x0052a0e0 "_strlwr" (asm 0052a0e0..0052a25e, size 383, read this session):
// __cdecl(str@E+0x4), bare RET, returns str. The locale-state global
// [0x005f0430] (0052a0e1) selects the path: when it is 0 - true for the whole
// game, because setlocale is NOT in the 60-row game-reached table
// (docs/crt_calls.md) - the loop at LAB_0052a0ff lowercases ONLY 'A'..'Z'
// (CMP 0x41/0x5a, ADD CL,0x20) in place; empty string returns str unchanged
// (0052a0f6-8459). The non-zero path (locale conversion via 0x00530910 plus
// SmartHeap malloc 0x005230f0 / free 0x00523220 and lock [0x005fe420]) is
// never taken in game and is dropped by the shim.
char *crt_strlwr(char *s)
{
#ifdef STRAT_STANDALONE
    // M127d-6: row 0x0052a0e0 "_strlwr" NEEDS_REIMPL (docs/crt_calls.md line 196):
    // with the game's C locale (locale global [0x005f0430] == 0 - no setlocale row)
    // the loop at LAB_0052a0ff lowercases ONLY 'A'..'Z'; a host strlwr is
    // locale/table-dependent, so the MSVC 6 ASCII behaviour is hand-written.
    for (char *p = s; *p; p++)
        if (*p >= 'A' && *p <= 'Z')
            *p = (char)(*p + 0x20);
    return s;
#else
    if (g_crt_lib_live)
        return RE_FUNC(char *(__cdecl *)(char *), 0x0052a0e0)(s);
    for (char *p = s; *p; p++)
        if (*p >= 'A' && *p <= 'Z')
            *p = (char)(*p + 0x20);
    return s;
#endif
}

// 0x0052a260 "_strrchr" (asm 0052a260..0052a286, size 39, read this session):
// __cdecl(str@E+0x4, c@E+0x8) - only the LOW BYTE of c is used (0052a272 MOV
// AL,[EBP+0xc]). strlen via SCASB (0052a267-6f), then a backward walk with
// STD + REPNE SCASB (0052a275-76), CLD before returning. Returns the pointer
// to the LAST occurrence or 0; for c == 0 the terminator byte matches at once
// (pointer to the end), exactly standard strrchr.
char *crt_strrchr(const char *s, int c)
{
#ifdef STRAT_STANDALONE
    // M127d-6: row 0x0052a260 "strrchr" MODERN_CRT_EQUIVALENT (docs/crt_calls.md
    // line 197); asm 0052a260..0052a286 = standard strrchr (low byte of c, c == 0
    // matches the terminator), so MinGW strrchr directly.
    return const_cast<char *>(strrchr(s, c));
#else
    if (g_crt_lib_live)
        return RE_FUNC(char *(__cdecl *)(const char *, int), 0x0052a260)(s, c);
    return const_cast<char *>(strrchr(s, c));
#endif
}

// 0x0052a2e0 "toupper" (asm 0x0052a2e0..0052a361, size 130, read this session;
// the docs/crt_calls.md label CONFIRMED - Q0009's 0x0052a370 is the inner
// locale-aware helper 0x0052a2e0 calls on the OTHER path, not the game's
// entry): __cdecl(c@E+0x4), bare RET. With the locale flag [0x005f0430] == 0
// (the game: no setlocale row) it is 5 instructions at 0052a2e9-2fa: if
// 0x61 <= c <= 0x7a return c - 0x20, else return c UNCHANGED - the CMPs are
// full-int signed, so EOF, negatives and >0x7a pass through. The non-zero
// path takes the lock and calls _toupper_l 0x0052a370; dropped like in
// crt_strlwr. Reimplemented, not host toupper (locale-dependent there).
int crt_toupper(int c)
{
#ifdef STRAT_STANDALONE
    // M127d-6: row 0x0052a2e0 "toupper" NEEDS_REIMPL (docs/crt_calls.md line 199):
    // the game's C-locale path is 5 instructions (0052a2e9-2fa) mapping only
    // 'a'..'z' with signed-int compares (EOF/negatives/>0x7a pass through), while a
    // host toupper consults a locale table - hand-written MSVC 6 behaviour.
    if (c >= 'a' && c <= 'z')   // 0052a2ed-83f2 signed int compares
        return c - 0x20;        // 0052a2f7
    return c;                   // 0052a361 (LAB_0052a361 also serves both)
#else
    if (g_crt_lib_live)
        return RE_FUNC(int (__cdecl *)(int), 0x0052a2e0)(c);
    if (c >= 'a' && c <= 'z')   // 0052a2ed-83f2 signed int compares
        return c - 0x20;        // 0052a2f7
    return c;                   // 0052a361 (LAB_0052a361 also serves both)
#endif
}

// 0x0052a470 "_stricmp" (asm 0052a470..0052a53f, size 208, read this session;
// the game's most-used case-insensitive compare, 51 call sites):
// __cdecl(a@E+0x8, b@E+0xc), bare RET (callers ADD ESP,8). With the locale
// flag at [[0x005f0428]+8] == 0 (the game: no setlocale row) the ASCII path
// 0052a48c-0052a4be runs: bytes are UNSIGNED; equal bytes (incl. both NULs) keep
// looping; a mismatch is folded LOWER caseless (SUB 0x41 / CMP 0x1a / SBB CL,CL /
// AND CL,0x20 / ADD AL,CL / ADD 0x41 maps A-Z onto a-z, everything else unchanged);
// if the FOLDED bytes are equal the loop restarts (0052a4b8 JZ 0x0052a48c), else
// the result is only a SIGN: CMP AL,AH (folded a - folded b) then SBB AL,AL;
// SBB AL,0xff; MOVSX at 0052a4ba-be gives { a<b: -1, a>b: +1 } - never a
// magnitude. The equal-terminator pair exits at 0052a48c-8e with AL=0 -> 0.
// So the contract is exactly { -1, 0, +1 }. The locale path calls
// the _tolower_l helper 0x00530c10 twice and returns SBB EAX,EAX; SBB EAX,-1
// - same {+1,-1} shape; dropped. NOT host _stricmp (it returns a difference
// magnitude) - this is why 124a marked the row NEEDS_REIMPL.
int crt_stricmp(const char *a, const char *b)
{
#ifdef STRAT_STANDALONE
    // M127d-6: row 0x0052a470 "_stricmp" NEEDS_REIMPL (docs/crt_calls.md line 201) -
    // host _stricmp returns a difference MAGNITUDE and folds case through a locale
    // table, while the game's ASCII path (0052a48c-0052a4be, locale flag
    // [[0x005f0428]+8] == 0) folds A-Z -> a-z on unsigned bytes and returns only
    // {+1,0,-1}. MSVC 6 behaviour hand-written, same shape as the host fallback below.
    for (;;) {
        unsigned char ca = (unsigned char)*a++;
        unsigned char cb = (unsigned char)*b++;
        if (ca == cb) {                    // 0052a496
            if (!ca)
                return 0;                  // 0052a48c-8e -> 0052a4be with AL=0 -> 0
            continue;
        }
        if (ca >= 'A' && ca <= 'Z') ca = (unsigned char)(ca + 0x20);   // 0052a4a9-0052a4b4 (A-Z -> a-z)
        if (cb >= 'A' && cb <= 'Z') cb = (unsigned char)(cb + 0x20);   // 0052a49a-0052a4a5 (A-Z -> a-z)
        if (ca == cb)
            continue;                      // 0052a4b6-0052a4b8: JZ 0x0052a48c
        return (ca > cb) ? 1 : -1;         // 0052a4ba-0052a4be (CMP AL,AH sets CF)
    }
#else
    if (g_crt_lib_live)
        return RE_FUNC(int (__cdecl *)(const char *, const char *), 0x0052a470)(a, b);
    for (;;) {
        unsigned char ca = (unsigned char)*a++;
        unsigned char cb = (unsigned char)*b++;
        if (ca == cb) {                    // 0052a496
            if (!ca)
                return 0;                  // 0052a48c-8e -> 0052a4be with AL=0 -> 0
            continue;
        }
        if (ca >= 'A' && ca <= 'Z') ca = (unsigned char)(ca + 0x20);   // 0052a4a9-0052a4b4 (A-Z -> a-z)
        if (cb >= 'A' && cb <= 'Z') cb = (unsigned char)(cb + 0x20);   // 0052a49a-0052a4a5 (A-Z -> a-z)
        if (ca == cb)
            continue;                      // 0052a4b6-0052a4b8: JZ 0x0052a48c
        return (ca > cb) ? 1 : -1;         // 0052a4ba-0052a4be (CMP AL,AH sets CF)
    }
#endif
}

// ---------------------------------------------------------------------------
// M124e stdio/file shims (session 208). Same rules as 124c/124d: convention
// and observable contract re-derived from decomp/strat_all.asm per function;
// the proxy build never calls these, only the standalone build (M127) does.
// M127d-6 (session 298): all rows split - `#ifdef STRAT_STANDALONE` calls the MinGW
// runtime (the printf family through the v* entry, file/stdio as-is; an opaque
// stream argument is a host FILE* there, because it always comes from our own
// crt_fopen) and names no 1998 address; `#else` is byte for byte.
// ---------------------------------------------------------------------------

// ---------------------------------------------------------------------------
// M143-C4 (ledger F5): MSVC 6 _output 0x0052b2b0 for the game's float format.
// Every float conversion the game passes is 'f' (scan of all .data/.rdata
// strings with a %e/%f/%g spec: "%.0f", "%.1f", "%.2f", "%.4f", "%f",
// "%4.1f" and the same inside longer strings, e.g. "DISTANCE %4.1f Km" at
// 0x005578d0 and the stats page "%.0f%%" at 0x0056d03c, pushed at 0x004f7a0c
// with a float field * 100). A host printf differs from MSVC 6 there in three
// ways the oracle measured: Inf/NaN text ("1.#INF", "1.#J", ...), the sign of
// -0.0 ("0.0") and half-way digits (MSVC 6 rounds half UP on a 17-digit
// decimal string). This path rebuilds that chain for 'f':
//   _cfltcvt 0x0052b0e0 -> _cftof 0x0052aef0 = _fltout2 0x00532530
//   ($I10_OUTPUT 0x005362b0 with 17 digits, flags 0) + _fptostr 0x00532490
//   + _cftof2 0x0052af60; '#' with precision 0 -> _forcdecpt 0x0052ac20;
//   sign prefix and padding as _output 0x0052b9d0-0x0052ba74.
// e/E/g/G and every non-float conversion still go to the host printf (no game
// format string uses e/g; the oracle shows 0 differences on the others).
// $I10_OUTPUT computes the 18th digit from a 96-bit scaled value; here it is
// the exact 18th digit (host "%.40e" truncated), so only exact 17-digit
// half-way values can differ, in the 17th digit (see msvc6_fltout).
// ---------------------------------------------------------------------------
namespace {

struct Msvc6StrFlt {        // struct _strflt filled by _fltout2 (00532579-005325b0)
    int  sign;              // '-' or ' '
    int  decpt;             // decimal exponent: value = 0.man * 10^decpt
    char man[24];           // digits, or "1#INF" / "1#IND" / "1#QNAN" / "1#SNAN"
};

// _fltout2 0x00532530: __dtold (0x005325c0) then $I10_OUTPUT(ld, 17, 0).
void msvc6_fltout(uint64_t u, Msvc6StrFlt *f)
{
    double v;
    memcpy(&v, &u, 8);                             // finite here only, so no NaN through the FPU
    int neg = (int)(u >> 63);
    unsigned ex = (unsigned)(u >> 52) & 0x7ffu;
    uint64_t frac = u & 0x000fffffffffffffull;
    f->sign = neg ? '-' : ' ';                     // 00536309 / 00536319
    if (ex == 0 && frac == 0) {                    // 00536325-30 -> 005364bf
        f->sign = ' ';                             // 005364bf: -0.0 prints unsigned
        f->decpt = 0;
        strcpy(f->man, "0");
        return;
    }
    if (ex == 0x7ffu) {                            // 0053633a: CX == 0x7fff
        // __dtold: 80-bit mantissa = integer bit | fraction << 11
        uint32_t hi = 0x80000000u | (uint32_t)(frac >> 21);
        uint32_t lo = (uint32_t)(frac << 11);
        f->decpt = 1;                              // 0053634b MOV word [EDI],1
        if (!(hi == 0x80000000u && lo == 0) && !(hi & 0x40000000u))
            strcpy(f->man, "1#SNAN");              // 00536356-0053637f
        else if (neg && hi == 0xc0000000u && lo == 0)
            strcpy(f->man, "1#IND");               // 0053638c-005363b5
        else if (hi == 0x80000000u && lo == 0)
            strcpy(f->man, "1#INF");               // 005363c1-005363e5
        else
            strcpy(f->man, "1#QNAN");              // 005363f1-00536410
        return;
    }
    // 18 digits (ndigits + 1, 00536535), then half-up on the 18th (005365a1-cf)
    char tmp[64];
    snprintf(tmp, sizeof tmp, "%.40e", neg ? -v : v);
    char d[19];
    d[0] = tmp[0];
    for (int i = 1; i < 18; i++)
        d[i] = tmp[i + 1];                         // skip the '.'
    d[18] = 0;
    int e10 = atoi(strchr(tmp, 'e') + 1);
    f->decpt = e10 + 1;
    // Known residual: on an EXACT tie at the 18th digit (5 then zeros) the
    // 1998 result depends on the rounding of its 96-bit power-of-ten scaling
    // (0x00536bb0), up for some exponents and down for others (scratch fuzz:
    // 52-76 of 80000 cases, all in %.17f/%.20f or %.3f of values >= 1e15).
    // Only the 17th significant digit moves; the game's formats (at most
    // %.4f on values far below 1e12) never print or round on it.
    if (d[17] >= '5') {
        int i = 16;
        while (i >= 0 && d[i] == '9')
            d[i--] = '0';
        if (i < 0) {                               // 005365bf: carry out -> "1", exp+1
            d[0] = '1';
            f->decpt++;
        } else {
            d[i]++;
        }
    }
    d[17] = 0;
    for (int i = 16; i > 0 && d[i] == '0'; i--)     // trailing zeros stripped
        d[i] = 0;
    strcpy(f->man, d);
}

// _fptostr 0x00532490
void msvc6_fptostr(char *buf, int digits, Msvc6StrFlt *f)
{
    const char *m = f->man;
    char *p = buf;
    *p++ = '0';                                    // 005324a6
    while (digits > 0) {                           // 005324b2-c8
        *p++ = *m ? *m++ : '0';
        digits--;
    }
    *p = 0;                                        // 005324d0
    if (digits >= 0 && (signed char)*m >= '5') {   // 005324d3-d8
        p--;
        while (*p == '9')
            *p-- = '0';                            // 005324e3
        ++*p;                                      // 005324ef ('#' -> '$', 'I' -> 'J')
    }
    if (*buf == '1')
        f->decpt++;                                // 005324f7
    else
        memmove(buf, buf + 1, strlen(buf + 1) + 1);// 005324ff-1a
}

// _shift 0x0052b150
void msvc6_shift(char *s, int dist)
{
    if (dist)
        memmove(s + dist, s, strlen(s) + 1);
}

// _cftof 0x0052aef0 + _cftof2 0x0052af60 (g_fmt = 0)
void msvc6_cftof(unsigned long long bits, char *buf, int ndec)
{
    Msvc6StrFlt f;
    msvc6_fltout(bits, &f);
    msvc6_fptostr(buf + (f.sign == '-'), f.decpt + ndec, &f);   // 0052af1e-35
    char *p = buf;
    if (f.sign == '-')
        *p++ = '-';                                // 0052af9e
    if (f.decpt <= 0) {                            // 0052afa9
        msvc6_shift(p, 1);
        *p++ = '0';
    } else {
        p += f.decpt;                              // 0052afbc
    }
    if (ndec > 0) {                                // 0052afbe
        msvc6_shift(p, 1);
        *p++ = '.';                                // [0x00570670], C locale
        if (f.decpt < 0) {                         // 0052afd8
            int n = -f.decpt;
            if (ndec < n)
                n = ndec;                          // 0052afe8-ee
            msvc6_shift(p, n);
            memset(p, '0', n);                     // 0052aff9-b00d
        }
    }
}

// _forcdecpt 0x0052ac20 (C locale: isdigit = '0'..'9')
void msvc6_forcdecpt(char *s)
{
    if (*s != 'e' && *s != 'E') {                  // 0052ac25-34
        do
            s++;
        while (*s >= '0' && *s <= '9');            // 0052ac36-61
    }
    char hold = *s;                                // 0052ac63-6d
    *s++ = '.';
    for (;;) {                                     // 0052ac6e-79
        char c = *s;
        *s++ = hold;
        if (!hold)
            break;
        hold = c;
    }
}

// The MSVC 6 _output state machine, spec by spec. 'f' is rebuilt above; the
// other conversions are handed to the host sprintf one spec at a time with '*'
// resolved first (negative '*' width = '-' flag, negative '*' precision =
// default), so each consumes exactly its own arguments.
int msvc6_vsprintf(char *out, const char *fmt, va_list ap)
{
    enum { FL_SIGN = 1, FL_SIGNSP = 2, FL_LEFT = 4, FL_LEADZERO = 8, FL_ALT = 0x80 };
    char *o = out;
    while (*fmt) {
        if (*fmt != '%') {
            *o++ = *fmt++;
            continue;
        }
        fmt++;
        int flags = 0;
        for (;; fmt++) {
            if (*fmt == '+') flags |= FL_SIGN;
            else if (*fmt == ' ') flags |= FL_SIGNSP;
            else if (*fmt == '-') flags |= FL_LEFT;
            else if (*fmt == '0') flags |= FL_LEADZERO;
            else if (*fmt == '#') flags |= FL_ALT;
            else break;
        }
        int width = 0;
        if (*fmt == '*') {
            width = va_arg(ap, int);
            if (width < 0) { flags |= FL_LEFT; width = -width; }
            fmt++;
        } else {
            while (*fmt >= '0' && *fmt <= '9')
                width = width * 10 + (*fmt++ - '0');
        }
        int prec = -1;
        if (*fmt == '.') {
            fmt++;
            prec = 0;
            if (*fmt == '*') {
                prec = va_arg(ap, int);
                if (prec < 0) prec = -1;
                fmt++;
            } else {
                while (*fmt >= '0' && *fmt <= '9')
                    prec = prec * 10 + (*fmt++ - '0');
            }
        }
        char size[4] = { 0 };
        if (*fmt == 'h' || *fmt == 'l' || *fmt == 'L') {
            size[0] = *fmt++;
        } else if (fmt[0] == 'I' && fmt[1] == '6' && fmt[2] == '4') {
            strcpy(size, "ll");
            fmt += 3;
        }
        char conv = *fmt;
        if (!conv)
            break;                                 // dangling '%': nothing written
        fmt++;
        if (conv == 'f') {
            char text[1100];                       // 1 + 309 + 1 + 512 digits + NUL fit
            if (prec < 0) prec = 6;                // 0052b73d
            if (prec > 512) prec = 512;            // the original's text buffer is 0x200 bytes
                                                   // (E+0x5c); never reached: the game's max is 6
            // the 8 bytes as bits: va_arg(ap, double) may pass through the FPU,
            // which quiets a signaling NaN ("1.#QNAN" where 1998 prints "1.#SNAN")
            msvc6_cftof(va_arg(ap, unsigned long long), text, prec);
            if ((flags & FL_ALT) && prec == 0)
                msvc6_forcdecpt(text);             // 0052b79a-b1
            const char *t = text;
            char prefix = 0;
            if (*t == '-') { prefix = '-'; t++; }  // 0052b7cb-e1
            else if (flags & FL_SIGN) prefix = '+';
            else if (flags & FL_SIGNSP) prefix = ' ';
            int len = (int)strlen(t);
            int pad = width - len - (prefix ? 1 : 0);   // 0052ba0f-19
            if (!(flags & (FL_LEFT | FL_LEADZERO)))
                for (int i = 0; i < pad; i++) *o++ = ' ';
            if (prefix) *o++ = prefix;
            if ((flags & FL_LEADZERO) && !(flags & FL_LEFT))
                for (int i = 0; i < pad; i++) *o++ = '0';
            memcpy(o, t, len);
            o += len;
            if (flags & FL_LEFT)
                for (int i = 0; i < pad; i++) *o++ = ' ';
            continue;
        }
        if (conv == '%') {
            *o++ = '%';
            continue;
        }
        // Rebuild the spec with '*' resolved and hand one argument to the host.
        char spec[48];
        int n = 0;
        spec[n++] = '%';
        if (flags & FL_LEFT) spec[n++] = '-';
        if (flags & FL_SIGN) spec[n++] = '+';
        if (flags & FL_SIGNSP) spec[n++] = ' ';
        if (flags & FL_ALT) spec[n++] = '#';
        if (flags & FL_LEADZERO) spec[n++] = '0';
        if (width) n += snprintf(spec + n, sizeof spec - n, "%d", width);
        if (prec >= 0) n += snprintf(spec + n, sizeof spec - n, ".%d", prec);
        for (const char *s = size; *s; s++) spec[n++] = *s;
        spec[n++] = conv;
        spec[n] = 0;
        switch (conv) {
        case 'd': case 'i': case 'o': case 'u': case 'x': case 'X': case 'c':
            if (size[0] == 'l' && size[1] == 'l')
                o += sprintf(o, spec, va_arg(ap, long long));
            else
                o += sprintf(o, spec, va_arg(ap, int));
            break;
        case 's': case 'p':
            o += sprintf(o, spec, va_arg(ap, void *));
            break;
        case 'e': case 'E': case 'g': case 'G':
            o += sprintf(o, spec, va_arg(ap, double));
            break;
        case 'n':
            *va_arg(ap, int *) = (int)(o - out);
            break;
        default:
            // MSVC 6 state table: an unknown character ends the spec and is
            // written as a normal character.
            *o++ = conv;
            break;
        }
    }
    *o = 0;
    return (int)(o - out);
}

} // namespace

// 0x00528320 "sprintf" (asm 00528320..0x00528387, size 104, read this session;
// 62 game call blocks, callers pop their args - e.g. ADD ESP,0xc at 0050804b):
// __cdecl(buffer@E+0x4, fmt@E+0x8, ... variadics from E+0xc), bare RET, returns
// the character count (MOV EAX,ESI where ESI = _output return). Body is the
// MSVC6 sprintf: it builds a 16-byte pseudo-stream struct at E-0x20
// {buffer twice, count=0x7fffffff, flags=0x42}, CALLs _output 0x0052b2b0 with
// (stream=&struct, fmt, va_start frame pointer LEA E+0xc), then NUL-terminates
// when no overflow. The overflow branch (CALL 0x0052b180) only fires when
// _output consumed >= the 0x7fffffff count: unreachable, dropped (host
// sprintf overflows instead; the game's sprintf targets are sized buffers and
// MSVC6 had no bound here either). MODERN: host sprintf, return int (NOT the
// char* some old RE_FUNC macros claimed - RE_NOTES 2958). MSVC6 %g/rounding
// differences vs UCRT are a save/UI formatting risk tracked by 124e prose and
// Q0007; no per-format reimpl is possible without rebuilding _output.
int crt_sprintf(char *buffer, const char *fmt, ...)
{
#ifdef STRAT_STANDALONE
    // M127d-6: row 0x00528320 "sprintf" (docs/crt_calls.md line 134).
    // M143-C4: through msvc6_vsprintf, which rebuilds _output's 'f' path (the
    // only float conversion the game uses) and hands the rest to MinGW.
    va_list ap;
    va_start(ap, fmt);
    int n = msvc6_vsprintf(buffer, fmt, ap);
    va_end(ap);
    return n;
#else
    if (g_crt_lib_live) {
        /* 00528320-00528347 (dumped this session): MSVC6 sprintf = pseudo-FILE
           { _ptr, _cnt, _base, _flag } at E-0x20 = (buffer, 0x7fffffff, buffer,
           0x42); CALL _output 0x0052b2b0(pseudo, fmt, LEA E+0xc = first vararg
           slot); NUL at the _ptr _output left unless the count overflowed
           (0052835d-68; the 0x0052b180 branch needs _cnt >= 0x7fffffff and is
           unreachable, as 124e concluded). */
        struct { char *ptr; int cnt; char *base; int flags; } ps;
        int n;
        va_list ap;
        ps.ptr = buffer; ps.cnt = 0x7fffffff; ps.base = buffer; ps.flags = 0x42;
        va_start(ap, fmt);
        n = RE_FUNC(int (__cdecl *)(void *, const char *, void *), 0x0052b2b0)
              (&ps, fmt, (void *)ap);
        va_end(ap);
        if (n < 0x7fffffff)
            *ps.ptr = 0;                 /* 00528364-68 MOV byte ptr [EAX],0x0 */
        return n;                        /* 0052836b MOV EAX,ESI */
    }
    va_list ap;
    va_start(ap, fmt);
    int n = msvc6_vsprintf(buffer, fmt, ap); // M143-C4: MSVC6 'f' path, host for the rest
    va_end(ap);
    return n;
#endif
}

// 0x005292b0 "vsprintf" (asm 005292b0..0x00529317, size 104, read this
// session; 1 game call block at 0x004dbf8e): the 124a label "sprintf" is
// WRONG - the body is byte-identical to 0x00528320 EXCEPT at 005292c3, which
// reads E+0xc as a DWORD VALUE (MOV EAX,[E+0xc]) instead of its address: the
// third argument is the va_list pointer itself, not in-frame variadics.
// __cdecl(buffer@E+0x4, fmt@E+0x8, argptr@E+0xc), bare RET, returns the char
// count; same pseudo-stream struct + _output 0x0052b2b0 call as 0x00528320.
int crt_vsprintf(char *buffer, const char *fmt, void *argptr)
{
#ifndef STRAT_STANDALONE
    // M143-C4: with the 1998 image live, the body of 0x005292b0 as crt_sprintf's
    // live branch does it (pseudo-FILE + _output 0x0052b2b0), but with the third
    // argument as the va_list VALUE (005292c3 MOV EAX,[E+0xc]). Not a call to
    // 0x005292b0 itself, so a hook there can never recurse.
    if (g_crt_lib_live) {
        struct { char *ptr; int cnt; char *base; int flags; } ps;
        ps.ptr = buffer; ps.cnt = 0x7fffffff; ps.base = buffer; ps.flags = 0x42;
        int n = RE_FUNC(int (__cdecl *)(void *, const char *, void *), 0x0052b2b0)
                  (&ps, fmt, argptr);
        if (n < 0x7fffffff)
            *ps.ptr = 0;
        return n;
    }
#endif
    // M143-C4: MSVC6 'f' formatting rebuilt (msvc6_vsprintf), host for the rest.
    return msvc6_vsprintf(buffer, fmt, (va_list)argptr);
}

// 0x00528d70 "sscanf" (asm 00528d70..0x00528db1, size 66, read this session;
// 2 game call blocks: CEditorTextInputModal_ExecuteConfirmedCommand (0x00458900) x2, 0x0045a2ac (world.cpp ".UNT" parse,
// caller ADD ESP,0x18)): __cdecl(input@E+0x4, fmt@E+0x8, ... variadics from
// E+0xc), bare RET, returns _input's conversion count in EAX. Body: strlen of
// the input via SCASB (00528d78-89), pseudo-stream at E-0x20 {string ptr,
// byte count}, CALL _input 0x0052d680 with (stream=&struct, fmt,
// LEA-of-variadics E+0xc) and flags 0x49 at E-0x14. MODERN: host sscanf.
int crt_sscanf(const char *input, const char *fmt, ...)
{
#ifdef STRAT_STANDALONE
    // M127d-6: row 0x00528d70 "sscanf" MODERN_CRT_EQUIVALENT (docs/crt_calls.md
    // line 156); variadics forwarded -> MinGW vsscanf (same conversion-count
    // return as _input's).
    va_list ap;
    va_start(ap, fmt);
    int n = vsscanf(input, fmt, ap);
    va_end(ap);
    return n;
#else
    if (g_crt_lib_live) {
        /* 00528d70-00528da5 (dumped this session): strlen via SCASB, pseudo-FILE
           { _ptr, _cnt, _base, _flag } = (input, len, input, 0x49); CALL _input
           0x0052d680(pseudo, fmt, LEA E+0xc); return its conversion count. */
        struct { char *ptr; int cnt; char *base; int flags; } ps;
        int n;
        va_list ap;
        ps.ptr = (char *)input; ps.base = (char *)input;
        ps.cnt = (int)strlen(input); ps.flags = 0x49;
        va_start(ap, fmt);
        n = RE_FUNC(int (__cdecl *)(void *, const char *, void *), 0x0052d680)
              (&ps, fmt, (void *)ap);
        va_end(ap);
        return n;                        /* 00528daa: value returned straight */
    }
    va_list ap;
    va_start(ap, fmt);
    int n = vsscanf(input, fmt, ap);
    va_end(ap);
    return n;
#endif
}

// 0x0053ab30 "printf" (asm 0053ab30..0x0053ab8a, size 91, read this session;
// the only in-image caller is library code 0x00537ca0 - the game's log path;
// smack_player.cpp:1223 Strat_Printf, callers ADD ESP,4): __cdecl(fmt@E+0x4,
// ... variadics from E+0x8), bare RET, returns _output's count. Body is the
// MSVC6 printf: lock/_locking helpers 0x0052d5e0/0x0052f700/0x0052f7c0/
// 0x0052d650 around the hardcoded stdout FILE global 0x0056fd60 (= _iob[1]),
// with CALL _output 0x0052b2b0 (stdout, fmt, LEA-of-variadics). In standalone
// no original CRT state exists: 0x0056fd60 is not initialised and the only
// FILE* that works is the host stdout. MODERN: host printf (the _iob globals
// belong to the 124h startup work; flag if the game ever writes 0x0056fd60).
int crt_printf(const char *fmt, ...)
{
#ifdef STRAT_STANDALONE
    // M127d-6: row 0x0053ab30 "printf" MODERN_CRT_EQUIVALENT (docs/crt_calls.md
    // line 426). The exe has no _iob[1] at 0x0056fd60 (that is 124h startup
    // state), so this side names no address at all: MinGW vprintf to host stdout.
    va_list ap;
    va_start(ap, fmt);
    int n = vprintf(fmt, ap);
    va_end(ap);
    return n;
#else
    if (g_crt_lib_live) {
        /* 0053ab30-0053ab8a: _lock_file2 0x0052d5e0(1, stdout 0x0056fd60);
           cookie = _stbuf 0x0052f700(stdout); _output 0x0052b2b0(stdout, fmt,
           LEA E+0x8); _ftbuf 0x0052f7c0(cookie, stdout); _unlock_file2
           0x0052d650(1, stdout); return _output's count. cdecl throughout.
           stdout = MSVC6 _iob[1].
           PT7: arg order fixed. The asm pushes 0x56fd60 FIRST (= the LAST arg):
           0053ab32 PUSH 0x56fd60 / 0053ab37 PUSH 0x1; 0053ab69 PUSH 0x56fd60 /
           0053ab6e PUSH ESI(cookie). The reversed (stdout, 1) made _lock_file2
           see index 0x56fd60 >= 0x14 and EnterCriticalSection(1 + 0x20):
           CRASH c0000005 in ntdll on entering the tutorial. */
        int cookie, n;
        va_list ap;
        RE_FUNC(void (__cdecl *)(int, void *), 0x0052d5e0)(1, (void *)0x0056fd60);
        cookie = RE_FUNC(int (__cdecl *)(void *), 0x0052f700)((void *)0x0056fd60);
        va_start(ap, fmt);
        n = RE_FUNC(int (__cdecl *)(void *, const char *, void *), 0x0052b2b0)
              ((void *)0x0056fd60, fmt, (void *)ap);
        va_end(ap);
        RE_FUNC(void (__cdecl *)(int, void *), 0x0052f7c0)(cookie, (void *)0x0056fd60);
        RE_FUNC(void (__cdecl *)(int, void *), 0x0052d650)(1, (void *)0x0056fd60);
        return n;                        /* 0053ab86 MOV EAX,EDI */
    }
    va_list ap;
    va_start(ap, fmt);
    int n = vprintf(fmt, ap);
    va_end(ap);
    return n;
#endif
}

// 0x0053ab90 "fprintf" (asm 0053ab90..0x0053abd8, size 73, read this
// session; functions.tsv name FID_conflict:_fwprintf is WRONG - arg2 is a
// char * format passed straight to _output 0x0052b2b0): __cdecl(
// stream@E+0x4, fmt@E+0x8, ... variadics from E+0xc), bare RET, returns
// _output's count. Same lock/unlock shape as printf but the stream comes from
// arg1 (0x0052d5a0/0x0052f700/0x0052f7c0/0x0052d610). Callers: 27 blocks in
// 0x005383xx (library-side logging reached from the game; image_gif.cpp /
// image_lbm.cpp already use this VA with void * stream). SHIM only because
// the FILE* is opaque: in standalone it always originates from our own
// crt_fopen (host FILE), so pass it to the host fprintf unchanged.
int crt_fprintf(void *stream, const char *fmt, ...)
{
#ifdef STRAT_STANDALONE
    // M127d-6: row 0x0053ab90 "fprintf" NEEDS_SHIM (docs/crt_calls.md line 427) -
    // the SHIM is only the opaque MSVC6 FILE*: in standalone `stream` always comes
    // from our crt_fopen, so it is a host FILE* and variadics go through MinGW
    // vfprintf unchanged (the same cast the host fallback below uses).
    va_list ap;
    va_start(ap, fmt);
    int n = vfprintf((FILE *)stream, fmt, ap);
    va_end(ap);
    return n;
#else
    if (g_crt_lib_live) {
        /* 0053ab90-0053abd8 (dumped this session; the functions.tsv name
           _fwprintf stays WRONG per 124e): _lockstream 0x0052d5a0(stream);
           cookie = 0x0052f700(stream); _output 0x0052b2b0(stream, fmt,
           LEA E+0xc); _ftbuf 0x0052f7c0(cookie, stream); 0x0052d610(stream).
           PT7: _ftbuf arg order fixed (0053abc0 PUSH ESI=stream, 0053abc1 PUSH
           EDI=cookie -> cookie is arg 1; 0052f7c0 tests [ESP+4], then uses
           [ESP+8] as the FILE*). */
        int cookie, n;
        va_list ap;
        RE_FUNC(void (__cdecl *)(void *), 0x0052d5a0)(stream);
        cookie = RE_FUNC(int (__cdecl *)(void *), 0x0052f700)(stream);
        va_start(ap, fmt);
        n = RE_FUNC(int (__cdecl *)(void *, const char *, void *), 0x0052b2b0)
              (stream, fmt, (void *)ap);
        va_end(ap);
        RE_FUNC(void (__cdecl *)(int, void *), 0x0052f7c0)(cookie, stream);
        RE_FUNC(void (__cdecl *)(void *), 0x0052d610)(stream);
        return n;                        /* 0053abd3 MOV EAX,EBX */
    }
    va_list ap;
    va_start(ap, fmt);
    int n = vfprintf((FILE *)stream, fmt, ap);
    va_end(ap);
    return n;
#endif
}

// 0x00529f40 "fopen" (asm 00529f40..0x00529f54, size 21, read this session;
// 3 call blocks in CFileManager_MountZprArchivesPass (0x004ddd90) - the VFS file open, vfs.cpp:1177): __cdecl(
// path@E+0x4, mode@E+0x8), bare RET, returns the FILE*. It is the MSVC6
// fopen = _fsopen(path, mode, 0x40): PUSH 0x40 (SH_DENYNO, sharable open)
// then CALL 0x00529f00 (_fsopen, library-internal, no game row). MODERN:
// host fopen gives the same sharable semantics on Windows.
void *crt_fopen(const char *path, const char *mode)
{
#ifdef STRAT_STANDALONE
    // M127d-6: row 0x00529f40 "fopen" MODERN_CRT_EQUIVALENT (docs/crt_calls.md
    // line 190); MSVC6 fopen = _fsopen(path, mode, SH_DENYNO) (PUSH 0x40 at
    // 00529f47) and host fopen is sharable the same way on Windows.
    return (void *)fopen(path, mode);
#else
    if (g_crt_lib_live)
        return RE_FUNC(void *(__cdecl *)(const char *, const char *), 0x00529f40)(path, mode);
    return (void *)fopen(path, mode);
#endif
}

// 0x00529680 "fread" (asm 00529680..0x005296b6, size 55, read this session;
// 9 call blocks - VFS/LZH loading, vfs.cpp:493): __cdecl(ptr@E+0x4,
// size@E+0x8, count@E+0xc, stream@E+0x10), bare RET (callers push 4),
// returns the number of items read. Body: _lockstream 0x0052d5a0(stream),
// CALL 0x005296c0 (the CRT _readn internals, cdecl with 4 pushes cleaned by
// ADD ESP,0x10), _unlock/commit 0x0052d610(stream). MODERN: host fread; the
// stream is a host FILE* because it comes from our crt_fopen.
size_t crt_fread(void *ptr, size_t size, size_t count, void *stream)
{
#ifdef STRAT_STANDALONE
    // M127d-6: row 0x00529680 "fread" MODERN_CRT_EQUIVALENT (docs/crt_calls.md
    // line 176); items-read count identical, and `stream` is a host FILE* made by
    // crt_fopen here, so MinGW fread directly.
    return fread(ptr, size, count, (FILE *)stream);
#else
    if (g_crt_lib_live)
        return RE_FUNC(size_t (__cdecl *)(void *, size_t, size_t, void *), 0x00529680)(ptr, size, count, stream);
    return fread(ptr, size, count, (FILE *)stream);
#endif
}

// 0x00529800 "fseek" (asm 00529800..0x00529831, size 50, read this session;
// 2 call blocks in CArchiveFile_FillBufferOrDecompress (0x004dd660) - the VFS/LZH reader, vfs.cpp:492): __cdecl(
// stream@E+0x4, offset@E+0x8, origin@E+0xc), bare RET, returns _lseeki64's
// status in EDI. Same lock(0x0052d5a0)/_lseek-internals(0x00529840, cdecl,
// ADD ESP,0xc)/unlock(0x0052d610) shape as fread. MODERN: host fseek; origin
// constants SEEK_SET/CUR/END = 0/1/2 in both MSVC6 and UCRT.
int crt_fseek(void *stream, long offset, int origin)
{
#ifdef STRAT_STANDALONE
    // M127d-6: row 0x00529800 "fseek" MODERN_CRT_EQUIVALENT (docs/crt_calls.md
    // line 178); SEEK_SET/CUR/END = 0/1/2 in MSVC6 and in MinGW alike, so MinGW
    // fseek directly on the host FILE* from crt_fopen.
    return fseek((FILE *)stream, offset, origin);
#else
    if (g_crt_lib_live)
        return RE_FUNC(int (__cdecl *)(void *, long, int), 0x00529800)(stream, offset, origin);
    return fseek((FILE *)stream, offset, origin);
#endif
}

// 0x005298e0 "fclose" (asm 005298e0..0x0052991c, size 61, read this session;
// 1 call block CFileManager_Destruct (0x004dd8e0) - VFS close, vfs.cpp:494): __cdecl(stream@E+0x4),
// bare RET. Reads FILE+0xc (MSVC6 _flag/_iosn area) for bit 0x40: set ->
// clear it and return -1 (the "not openable/already closed" guard); else
// lock/close-internals 0x00529920 (flush + _close handle + free buffer) /
// unlock, return their status. MODERN: host fclose (same 0 / -1 contract for
// streams our crt_fopen made; the FILE internals it touches are CRT-owned,
// never read by game code).
int crt_fclose(void *stream)
{
#ifdef STRAT_STANDALONE
    // M127d-6: row 0x005298e0 "fclose" MODERN_CRT_EQUIVALENT (docs/crt_calls.md
    // line 180); the stream is crt_fopen's host FILE*, so MinGW fclose directly
    // (same 0 / -1 contract).
    return fclose((FILE *)stream);
#else
    if (g_crt_lib_live)
        return RE_FUNC(int (__cdecl *)(void *), 0x005298e0)(stream);
    return fclose((FILE *)stream);
#endif
}

// 0x00529a10 "ftell" (asm 00529a10..0x00529a37, size 40, read this session;
// 1 call block CFileManager_MountZprArchivesPass (0x004ddd90) - VFS file-size probe, vfs.cpp:1178 stores the
// result at [EDI+0x8]): __cdecl(stream@E+0x4), bare RET.
// lock/_ftell-internals 0x00529a40/unlock wrapper. MODERN: host ftell.
long crt_ftell(void *stream)
{
#ifdef STRAT_STANDALONE
    // M127d-6: row 0x00529a10 "ftell" MODERN_CRT_EQUIVALENT (docs/crt_calls.md
    // line 183); lock/_ftell-internals wrapper around the host call - MinGW ftell
    // directly on crt_fopen's FILE*.
    return ftell((FILE *)stream);
#else
    if (g_crt_lib_live)
        return RE_FUNC(long (__cdecl *)(void *), 0x00529a10)(stream);
    return ftell((FILE *)stream);
#endif
}

// 0x00529580 "fputc" (asm 00529580..0x00529592, size 19, read this session;
// 2 call blocks in LZH_FatalError (0x004dc750) - the VFS error report writing to the stderr
// _iob global 0x0056fd80, vfs.cpp:495): __cdecl(ch@E+0x4, stream@E+0x8),
// bare RET - a tail CALL of __fputc_nolock 0x00529520(ch, stream) with
// ADD ESP,8 (cdecl, RET 0). Returns the char as int, or EOF. The 124a class
// SHIM is unnecessary: host fputc has the same contract. MODERN.
int crt_fputc(int ch, void *stream)
{
#ifdef STRAT_STANDALONE
    // M127d-6: row 0x00529580 "fputc" (docs/crt_calls.md line 175 flags SHIM; 124e
    // found that unnecessary - 00529580..00529592 is a tail call of
    // __fputc_nolock, identical char-int-or-EOF contract), so MinGW fputc directly.
    return fputc(ch, (FILE *)stream);
#else
    if (g_crt_lib_live)
        return RE_FUNC(int (__cdecl *)(int, void *), 0x00529580)(ch, stream);
    return fputc(ch, (FILE *)stream);
#endif
}

// 0x005294d0 "vfprintf" (asm 005294d0..0x00529518, size 73, read this
// session; 1 call block LZH_FatalError+0x1e (0x004dc76e) - VFS error report, vfs.cpp:496):
// __cdecl(stream@E+0x4, fmt@E+0x8, argptr@E+0xc - read as a VALUE), bare
// RET, returns _output's count. lock/_locking(0x0052f700)/_output
// 0x0052b2b0/undolock(0x0052f7c0)/unlock(0x0052d610) - the MSVC6 vfprintf.
// MODERN: host vfprintf (stream always a host FILE from our crt_fopen).
int crt_vfprintf(void *stream, const char *fmt, void *argptr)
{
#ifdef STRAT_STANDALONE
    // M127d-6: row 0x005294d0 "vfprintf" NEEDS_SHIM (docs/crt_calls.md line 173) -
    // the SHIM is only the opaque FILE*/argptr-as-VALUE shape; in standalone both
    // come from our own code, so pass them to MinGW vfprintf unchanged.
    return vfprintf((FILE *)stream, fmt, (va_list)argptr);
#else
    if (g_crt_lib_live)
        return RE_FUNC(int (__cdecl *)(void *, const char *, void *), 0x005294d0)(stream, fmt, argptr);
    return vfprintf((FILE *)stream, fmt, (va_list)argptr);
#endif
}

// 0x00528780 "unlink" (asm 00528780..0x005287ac, size 45, read this session;
// 10 game call blocks - modelmgr corrupt-cache delete, net_opcodes NACK path):
// __cdecl(path@E+0x4), bare RET (callers ADD ESP,4). Body: CALL
// [import 0x0060066c] = DeleteFileA(path); success -> 0; failure ->
// GetLastError (0x006005ac) through _set_errno 0x0052d0f0 (sets the CRT
// _doserrno/errno globals, never read by game code) and returns -1. NO
// read-only retry - which is exactly why this shim does NOT call host
// unlink(): MinGW's _unlink clears FILE_ATTRIBUTE_READONLY and retries, the
// original does not. Returns 0 / -1.
int crt_unlink(const char *path)
{
#ifdef STRAT_STANDALONE
    // M127d-6: row 0x00528780 "crt_unlink" (docs/crt_calls.md line 144 flags
    // MODERN_CRT_EQUIVALENT, but the asm records the difference: MinGW's _unlink
    // clears FILE_ATTRIBUTE_READONLY and retries, the original does not) - the
    // MSVC 6 behaviour is hand-written on DeleteFileA exactly (00528785), no retry.
    if (DeleteFileA(path))  // 00528785 via [0x0060066c]
        return 0;
    return -1;              // 005287a6 (errno/_doserrno set dropped, see above)
#else
    if (g_crt_lib_live)
        return RE_FUNC(int (__cdecl *)(const char *), 0x00528780)(path);
    if (DeleteFileA(path))  // 00528785 via [0x0060066c]
        return 0;
    return -1;              // 005287a6 (errno/_doserrno set dropped, see above)
#endif
}

// 0x005287b0 "remove" (asm 005287b0..0x005287bd, size 14, read this session;
// 6 game call blocks, image_util/menu/mpsetup call this "CRT_unlink"): a
// 14-byte tail wrapper - PUSH path, CALL crt_unlink 0x00528780, ADD ESP,4,
// bare RET. Despite the name this CRT build's remove does NOT try rmdir:
// remove == unlink exactly. (The rmdir row 0x0052a080 is its own entry.)
int crt_remove(const char *path)
{
#ifdef STRAT_STANDALONE
    // M127d-6: row 0x005287b0 "crt_remove" (docs/crt_calls.md line 145): in this
    // build remove is a 14-byte tail wrapper of crt_unlink (005287b0-8bd) and does
    // NOT try rmdir - call the compat crt_unlink (no 1998 address in standalone).
    return crt_unlink(path);
#else
    if (g_crt_lib_live)
        return RE_FUNC(int (__cdecl *)(const char *), 0x005287b0)(path);
    return crt_unlink(path);
#endif
}

// 0x00529190 "access" (asm 00529190..0x005291da, size 75, read this session;
// 2 game call blocks File_ResolveAssetPath (0x004d3f90) x4 + vfs.cpp:1179 mode-4 probes): __cdecl(
// path@E+0x4, mode@E+0x8 as a byte), bare RET. Body: GetFileAttributesA
// (import [0x00600648]); INVALID_FILE_ATTRIBUTES -> _set_errno(GetLastError)
// and -1; else if attrs bit 0x1 (READONLY) AND mode bit 0x2 (writable test)
// -> set _doserrno 13 / errno 5 and -1; else 0. Mode 4/0 (read/exists) only
// needs existence. MinGW _access differs for mode 2 (it opens the file);
// mirror the original through GetFileAttributesA exactly. Returns 0 / -1.
int crt_access(const char *path, int mode)
{
#ifdef STRAT_STANDALONE
    // M127d-6: row 0x00529190 "crt_access" (docs/crt_calls.md line 162 flags
    // MODERN_CRT_EQUIVALENT, but MinGW _access DIFFERS for mode 2 - it opens the
    // file - so the MSVC 6 shape is hand-written through GetFileAttributesA,
    // exactly like the host fallback below.
    DWORD a = GetFileAttributesA(path);          // 00529195
    if (a == INVALID_FILE_ATTRIBUTES)
        return -1;                               // 005291a0-af
    if ((a & FILE_ATTRIBUTE_READONLY) && (mode & 2))
        return -1;                               // 005291b3-005291d4
    return 0;                                    // 005291d8
#else
    if (g_crt_lib_live)
        return RE_FUNC(int (__cdecl *)(const char *, int), 0x00529190)(path, mode);
    DWORD a = GetFileAttributesA(path);          // 00529195
    if (a == INVALID_FILE_ATTRIBUTES)
        return -1;                               // 005291a0-af
    if ((a & FILE_ATTRIBUTE_READONLY) && (mode & 2))
        return -1;                               // 005291b3-005291d4
    return 0;                                    // 005291d8
#endif
}

// 0x0052a0b0 "_mkdir" (asm 0052a0b0..0x0052a0de, size 47, read this session;
// 3 game call blocks - image_util.cpp:812, mpsetup.cpp:730 cache folders):
// __cdecl(path@E+0x4), bare RET (callers ADD ESP,4). CreateDirectoryA(path,
// NULL) via import [0x00600624]; FALSE -> _set_errno(GetLastError), return
// -1; TRUE -> 0. Shimmed through CreateDirectoryA directly instead of host
// _mkdir so the Win32 argument shape (NULL SA) matches exactly.
int crt_mkdir(const char *path)
{
#ifdef STRAT_STANDALONE
    // M127d-6: row 0x0052a0b0 "crt_mkdir" MODERN_CRT_EQUIVALENT (docs/crt_calls.md
    // line 195); 124e keeps the exact Win32 shape (CreateDirectoryA with a NULL
    // security attribute, 0052a0b7) instead of host _mkdir - same hand-written
    // body, no 1998 address in standalone.
    if (CreateDirectoryA(path, NULL))            // 0052a0b7
        return 0;
    return -1;                                   // 0052a0d8
#else
    if (g_crt_lib_live)
        return RE_FUNC(int (__cdecl *)(const char *), 0x0052a0b0)(path);
    if (CreateDirectoryA(path, NULL))            // 0052a0b7
        return 0;
    return -1;                                   // 0052a0d8
#endif
}

// 0x0052a080 "_rmdir" (asm 0052a080..0x0052a0ac, size 45, read this session;
// 2 game call blocks RemoveDirectoryRecursive (0x00501ec0) / EnsureEmptyDirectoryExists (0x00502060) - image_util.cpp:809 deletes
// a downloaded token folder): __cdecl(path@E+0x4), bare RET (ADD ESP,4).
// RemoveDirectoryA(path) via import [0x00600628]; FALSE ->
// _set_errno(GetLastError), -1; TRUE -> 0. Exact Win32 shape, as with mkdir.
int crt_rmdir(const char *path)
{
#ifdef STRAT_STANDALONE
    // M127d-6: row 0x0052a080 "crt_rmdir" MODERN_CRT_EQUIVALENT (docs/crt_calls.md
    // line 194); RemoveDirectoryA exactly as the original (0052a085), like mkdir.
    if (RemoveDirectoryA(path))                  // 0052a085
        return 0;
    return -1;                                   // 0052a0a6
#else
    if (g_crt_lib_live)
        return RE_FUNC(int (__cdecl *)(const char *), 0x0052a080)(path);
    if (RemoveDirectoryA(path))                  // 0052a085
        return 0;
    return -1;                                   // 0052a0a6
#endif
}

// 0x0052a290 "getdrive" (asm 0052a290..0x0052a2d2, size 67, read this
// session; 1 call block CFileDialogScreen_PopulateDrives (0x00506950) -> dialogs.cpp:1636 `CRT_getdrive()-1`):
// __cdecl(void), bare RET. GetCurrentDirectoryA(0x104, buf) via import
// [0x00600564]; if the path's 2nd char is ':' the result is
// crt_toupper(buf[0]) (CALL 0x0052a2e0, the 124d row) minus 0x40 -> 1..26;
// otherwise 0 (no drive letter / API failure). Exact mirror.
int crt_getdrive(void)
{
#ifdef STRAT_STANDALONE
    // M127d-6: row 0x0052a290 "crt_getdrive" MODERN_CRT_EQUIVALENT (docs/crt_calls.md
    // line 198), but the original is a GetCurrentDirectoryA mirror (drive letter if
    // buf[1] == ':', else 0) - the exact hand-written shape below, with the 124d
    // crt_toupper (which names no 1998 address in standalone).
    char buf[0x104];
    if (!GetCurrentDirectoryA(sizeof(buf), buf)) // 0052a2a3
        return 0;
    if (buf[1] != ':')                           // 0052a2b1 CMP AH,0x3a
        return 0;
    return crt_toupper((unsigned char)buf[0]) - 0x40;  // 0052a2bc..0052a2c6
#else
    if (g_crt_lib_live)
        return RE_FUNC(int (__cdecl *)(void), 0x0052a290)();
    char buf[0x104];
    if (!GetCurrentDirectoryA(sizeof(buf), buf)) // 0052a2a3
        return 0;
    if (buf[1] != ':')                           // 0052a2b1 CMP AH,0x3a
        return 0;
    return crt_toupper((unsigned char)buf[0]) - 0x40;  // 0052a2bc..0052a2c6
#endif
}

// 0x00528b60 "_getcwd" (asm 00528b60..0x00528b8e, size 47, read this session;
// 3 call blocks in Win_CreateMainWindow (0x00424970) - d3dapp.cpp:10424 getcwd(buf,0x104)+strcat
// while locating the CD/data path): __cdecl(buffer@E+0x4, count@E+0x8), bare
// RET, returns buffer or NULL. Lock(0x0052d500,12)/unlock(0x0052d580,12)
// around the cwd engine 0x00528bd0(buffer, count, drive=0). MODERN: host
// _getcwd; same buffer/NULL contract (UCRT also mallocs for buffer==NULL, a
// superset - the game always passes a 0x104 buffer).
char *crt_getcwd(char *buffer, int count)
{
#ifdef STRAT_STANDALONE
    // M127d-6: row 0x00528b60 "_getcwd" MODERN_CRT_EQUIVALENT (docs/crt_calls.md
    // line 151); same buffer/NULL contract in MinGW _getcwd (the game always passes
    // a real 0x104 buffer, so UCRT's malloc-for-NULL superset is never used).
    return _getcwd(buffer, count);
#else
    if (g_crt_lib_live)
        return RE_FUNC(char *(__cdecl *)(char *, int), 0x00528b60)(buffer, count);
    return _getcwd(buffer, count);
#endif
}

// 0x00528b90 "_getdcwd" (asm 0x00528b90..0x00528bc1, size 50, read this
// session; 1 call block CFileDialogScreen_ProcessDriveDropdownInput (0x00507080) -> dialogs.cpp:749, called with
// drive=0x100 = _getdrive()): __cdecl(drive@E+0x4, buffer@E+0x8, count@E+0xc),
// bare RET, returns buffer or NULL; same lock/engine (0x00528bd0 with the
// 3 real args)/unlock shape as _getcwd. MODERN: host _getdcwd (UCRT also
// allocates for buffer==NULL - superset, game passes a real buffer).
char *crt_getdcwd(int drive, char *buffer, int count)
{
#ifdef STRAT_STANDALONE
    // M127d-6: row 0x00528b90 "_getdcwd" MODERN_CRT_EQUIVALENT (docs/crt_calls.md
    // line 152); MinGW _getdcwd takes the same three args (buffer==NULL allocation is
    // a superset the game never uses).
    return _getdcwd(drive, buffer, count);
#else
    if (g_crt_lib_live)
        return RE_FUNC(char *(__cdecl *)(int, char *, int), 0x00528b90)(drive, buffer, count);
    return _getdcwd(drive, buffer, count);
#endif
}

// The MSVC6 _finddata_t the game's callers pass (0x118 = 280 bytes; the
// offsets below are the writes seen at 00529c8d..00529cd0 / 00529db6..
// 00529df6: attrib, creation, lastaccess, lastwrite, size, name[260]).
// vfs.h CrtFindData and menu_widgets.h FortFindData already model it.
static_assert(4 + 4 + 4 + 4 + 4 + 260 == 0x118, "finddata record layout");

// 0x00529e70 (called by findfirst/findnext 3x each, asm read this session):
// FILETIME* -> time_t. Both dwords zero -> -1; else
// FileTimeToLocalFileTime (import [0x0060062c]) -> FileTimeToSystemTime
// ([0x00600630]) -> _maketime 0x0052d3e0 with the SYSTEMTIME words + dow=-1
// (7 cdecl pushes, ADD ESP,0x1c); any API failure -> -1. MinGW mktime with
// tm_isdst=-1 matches _maketime's unknown-DST input (a 1 h difference near a
// DST boundary, these stamps are listing metadata only).
static long crt_filetime_to_time32(const FILETIME *ft)
{
    if (!ft->dwLowDateTime && !ft->dwHighDateTime)
        return -1;
    FILETIME lft;
    if (!FileTimeToLocalFileTime(ft, &lft))
        return -1;
    SYSTEMTIME st;
    if (!FileTimeToSystemTime(&lft, &st))
        return -1;
    struct tm t;
    memset(&t, 0, sizeof(t));
    t.tm_year = st.wYear - 1900;
    t.tm_mon  = st.wMonth - 1;
    t.tm_mday = st.wDay;
    t.tm_hour = st.wHour;
    t.tm_min  = st.wMinute;
    t.tm_sec  = st.wSecond;
    t.tm_isdst = -1;
    return (long)mktime(&t);                     // 32-bit time_t on MinGW/i386
}

// One findfirst/findnext fill: struct writes + attrib normalisation
// (00529d9b-00529db3: SUB ECX,0x80 / NEG / SBB / AND -> FILE_ATTRIBUTE_NORMAL
// 0x80 alone stores 0), 3 time conversions, nFileSizeLow at +0x10, cFileName
// copied NUL-terminated into name[260] at +0x14.
static void crt_finddata_fill(unsigned char *fdout, const WIN32_FIND_DATAA *wfd)
{
    DWORD a = wfd->dwFileAttributes;
    *(DWORD *)fdout = (a == FILE_ATTRIBUTE_NORMAL) ? 0 : a;
    *(long *)(fdout + 0x04)  = crt_filetime_to_time32(&wfd->ftCreationTime);
    *(long *)(fdout + 0x08)  = crt_filetime_to_time32(&wfd->ftLastAccessTime);
    *(long *)(fdout + 0x0c)  = crt_filetime_to_time32(&wfd->ftLastWriteTime);
    *(DWORD *)(fdout + 0x10) = wfd->nFileSizeLow;
    memcpy(fdout + 0x14, wfd->cFileName, sizeof(wfd->cFileName));
}

// 0x00529bf0 "_findfirst" (asm 00529bf0..0x00529cf0, size 257, read this
// session; 5 game call blocks - image_util.cpp:972 token-folder delete walk,
// menu_widgets.cpp:1793 fort-file list, vfs.cpp:1180): __cdecl(spec@E+0x4,
// finddata* out@E+0x8), bare RET. FindFirstFileA via import [0x0060063c];
// INVALID -> GetLastError: FILE_NOT_FOUND(2)+1000000000h style doserrno
// writes (2 / 12 "too many open files" / 22 path), return -1; success ->
// fill the 0x118 record (crt_finddata_fill) and return the raw
// FindFirstFileA HANDLE value as the int search handle. REIMPL: host
// _findfirst fills MinGW's 64-bit-time/_finddata64 layout, not this one.
int crt_findfirst(const char *spec, void *finddata)
{
#ifdef STRAT_STANDALONE
    // M127d-6: row 0x00529bf0 "_findfirst" NEEDS_REIMPL (docs/crt_calls.md line 185)
    // - MinGW _findfirst fills its own 64-bit-time layout, not the game's 0x118
    // MSVC6 _finddata_t, so the MSVC 6 behaviour is the hand-written FindFirstFileA
    // mirror below (00529c01 + crt_finddata_fill; no 1998 address in it).
    WIN32_FIND_DATAA wfd;
    HANDLE h = FindFirstFileA(spec, &wfd);       // 00529c01
    if (h == INVALID_HANDLE_VALUE) {
        // 00529c0e-00529c6c: doserrno 2 (not found), 12, 22; game callers
        // branch on the -1 only (image_util.cpp:973).
        return -1;
    }
    crt_finddata_fill((unsigned char *)finddata, &wfd);
    return (int)(INT_PTR)h;
#else
    if (g_crt_lib_live)
        return RE_FUNC(int (__cdecl *)(const char *, void *), 0x00529bf0)(spec, finddata);
    WIN32_FIND_DATAA wfd;
    HANDLE h = FindFirstFileA(spec, &wfd);       // 00529c01
    if (h == INVALID_HANDLE_VALUE) {
        // 00529c0e-00529c6c: doserrno 2 (not found), 12, 22; game callers
        // branch on the -1 only (image_util.cpp:973).
        return -1;
    }
    crt_finddata_fill((unsigned char *)finddata, &wfd);
    return (int)(INT_PTR)h;
#endif
}

// 0x00529d20 "_findnext" (asm 00529d20..0x00529e18, size 249, read this
// session; 5 game call blocks, same loops): __cdecl(handle@E+0x4,
// finddata*@E+0x8), bare RET. FindNextFileA via import [0x00600638]; FALSE
// -> doserrno 2/12/18/22 switch, return -1; TRUE -> same record fill as
// _findfirst, return 0. REIMPL for the same struct-layout reason.
int crt_findnext(int handle, void *finddata)
{
#ifdef STRAT_STANDALONE
    // M127d-6: row 0x00529d20 "_findnext" NEEDS_REIMPL (docs/crt_calls.md line 186),
    // same record-layout reason as _findfirst: hand-written FindNextFileA mirror,
    // shared with the host fallback below.
    WIN32_FIND_DATAA wfd;
    if (!FindNextFileA((HANDLE)(INT_PTR)handle, &wfd))   // 00529d30
        return -1;              // 00529d3a-00529d95 (doserrno incl. 18 at end
                                // of the search - callers loop until -1)
    crt_finddata_fill((unsigned char *)finddata, &wfd);
    return 0;
#else
    if (g_crt_lib_live)
        return RE_FUNC(int (__cdecl *)(int, void *), 0x00529d20)(handle, finddata);
    WIN32_FIND_DATAA wfd;
    if (!FindNextFileA((HANDLE)(INT_PTR)handle, &wfd))   // 00529d30
        return -1;              // 00529d3a-00529d95 (doserrno incl. 18 at end
                                // of the search - callers loop until -1)
    crt_finddata_fill((unsigned char *)finddata, &wfd);
    return 0;
#endif
}

// 0x00529e40 "_findclose" (asm 00529e40..0x00529e60, size 33, read this
// session; 4 game call blocks, image_util.cpp:848 notes it runs
// UNCONDITIONALLY even with handle -1): __cdecl(handle@E+0x4), bare RET.
// FindClose(handle) via import [0x00600634]; FALSE -> doserrno 22, return
// -1; TRUE -> 0. SHIM = plain pass-through of the int-as-HANDLE value.
int crt_findclose(int handle)
{
#ifdef STRAT_STANDALONE
    // M127d-6: row 0x00529e40 "_findclose" NEEDS_SHIM (docs/crt_calls.md line 187) -
    // the shim is FindClose of the int-as-HANDLE value (00529e45), which the game
    // calls even with handle == -1; no MinGW call (its _findclose takes a MinGW
    // handle), same hand-written body as the host fallback.
    if (!FindClose((HANDLE)(INT_PTR)handle))     // 00529e45
        return -1;
    return 0;
#else
    if (g_crt_lib_live)
        return RE_FUNC(int (__cdecl *)(int), 0x00529e40)(handle);
    if (!FindClose((HANDLE)(INT_PTR)handle))     // 00529e45
        return -1;
    return 0;
#endif
}

// 0x0052fab0 "fflush" (asm 0052fab0..0x0052fae6, size 55, read this session;
// 1 in-image caller 0x005399f6 (library-side, reached from the image_gif
// writer via image_gif.cpp:66 Strat_Fflush): __cdecl(stream@E+0x4), bare RET.
// NULL -> _flushall 0x0052fbb0 (flush every open stream); else
// lock/_flush-internals 0x0052faf0/unlock. Returns 0 / EOF. MODERN: host
// fflush has the same NULL-flushes-all contract over the host stream set
// (all streams in standalone come from our crt_fopen). Relabelled from the
// 124a SHIM.
int crt_fflush(void *stream)
{
#ifdef STRAT_STANDALONE
    // M127d-6: row 0x0052fab0 "fflush" (docs/crt_calls.md line 293 flags SHIM; 124e
    // relabelled MODERN - NULL flushes every stream in MinGW too, 0052fab5 branches
    // to _flushall the same way), so MinGW fflush on crt_fopen's FILE* directly.
    return fflush((FILE *)stream);
#else
    if (g_crt_lib_live)
        return RE_FUNC(int (__cdecl *)(void *), 0x0052fab0)(stream);
    return fflush((FILE *)stream);
#endif
}

// 0x00528f70 "_splitpath" (asm 00528f70..0x005290e0, size 369, read this
// session; 3 game call blocks - LoadModel (0x004cc540) x3 image_dispatch.cpp:47,
// renderqueue.cpp:4363, callers ADD ESP,0x14): __cdecl(path@E+0x4,
// drive@E+0x8, dir@E+0xc, fname@E+0x10, ext@E+0x14), bare RET, void result.
// This CRT build ships the MSVC6 ANSI engine (not the wide one):
//  - strlen(path); if len>=2 && path[1]==':' -> drive = "X:" (2 chars,
//    _fstrncpy 0x0052f5c0 + [2]=0) and the tail starts at path+2, else ""
//    (00528f8d-00528fb3);
//  - scan the tail recording sep = one past the LAST '/' or '\\' (00528ff8)
//    and dot = the LAST '.' (00528ff2); an isdigit() test at 00528fdb uses
//    the _ctype table at 0x5f01e9 but only skips separator tests - digits
//    never match '/', '\' or '.', so the branch is behaviour-free (dropped);
//  - dir = [tail, sep) ("" when no separator), capped 0xff + NUL
//    (0052900b-00529044); fname = [tail, dot) when a dot was seen, else the
//    whole remainder (00529047-005290c9); ext = [dot, end) when dotted,
//    else "" (0052907a/005290d0). Every copy goes through _fstrncpy with
//    n = min(distance, 0xff) and a NUL at dst[n] (00529032).
// REIMPL: host _splitpath is UCRT's wide engine - edge behaviour (drive-only
// paths, the 0xff cap) differs; mirror the ANSI engine exactly.
void crt_splitpath(const char *path, char *drive, char *dir, char *fname, char *ext)
{
#ifdef STRAT_STANDALONE
    // M127d-6: row 0x00528f70 "_splitpath" NEEDS_REIMPL (docs/crt_calls.md line
    // 160): MinGW _splitpath is UCRT's wide engine with different edge behaviour
    // (drive-only paths, the 0xff cap), so the hand-written MSVC 6 ANSI engine
    // below (which names no 1998 address) is what standalone runs too - only the
    // live-library bridge is compiled out.
#else
    if (g_crt_lib_live) {
        RE_FUNC(void (__cdecl *)(const char *, char *, char *, char *, char *), 0x00528f70)(path, drive, dir, fname, ext);
        return;
    }
#endif
    const char *tail = path;
    if (tail[0] && tail[1] == ':') {            // 00528f8d-96
        if (drive) {
            drive[0] = tail[0];                 // _fstrncpy(dst, tail, 2)
            drive[1] = ':';
            drive[2] = 0;                       // 00528fac
        }
        tail += 2;                              // 00528fb0
    } else if (drive) {
        drive[0] = 0;                           // 00528fbd
    }
    const char *sep = 0, *dot = 0, *q = tail;
    while (*q) {
        char c = *q;
        if (c == '/' || c == '\\')
            sep = q + 1;                        // 00528ff8
        else if (c == '.')
            dot = q;                            // 00528ff2
        q++;
    }
    if (sep) {                                  // 0052900b-00529036
        size_t n = (size_t)(sep - tail);
        if (n > 0xff) n = 0xff;                 // 00529019-22
        if (dir) { memcpy(dir, tail, n); dir[n] = 0; }
        tail = sep;                             // 00529036: MOV EBP,[ESP+0x1c]
    } else if (dir) {
        dir[0] = 0;                             // 00529044
    }
    if (dot && dot >= tail) {                   // 00529047-00529051
        size_t n = (size_t)(dot - tail);
        if (n > 0xff) n = 0xff;                 // 0052905d-66
        if (fname) { memcpy(fname, tail, n); fname[n] = 0; }
        n = (size_t)(q - dot);
        if (n > 0xff) n = 0xff;                 // 00529088-90
        if (ext) { memcpy(ext, dot, n); ext[n] = 0; }   // 00529095-005290a0
    } else {                                    // 005290aa
        size_t n = (size_t)(q - tail);
        if (n > 0xff) n = 0xff;                 // 005290b4-bc
        if (fname) { memcpy(fname, tail, n); fname[n] = 0; }
        if (ext) ext[0] = 0;                    // 005290d8
    }
}

// 0x005290f0 "_makepath" (asm 005290f0..0x005290ec, size 157, read this
// session; 2 game call blocks LoadModel (0x004cc540) x3 (image_dispatch 4-way ladder),
// explore_render.cpp:509, caller ADD ESP,0x14): __cdecl(out@E+0x4,
// drive@E+0x8, dir@E+0xc, fname@E+0x10, ext@E+0x14), bare RET, void. Body:
//  - drive non-NULL and non-empty -> copy ONLY drive[0] + ':' (005290f9-09);
//  - dir non-NULL and non-empty -> copy the whole string, then helper
//    0x0052f670(dir, dir+NUL-slot) yields the last character; if it is
//    neither '/' (0x2f) nor '\' (0x5c) append a '\' (0052912b-00529142);
//  - fname non-NULL and non-empty -> whole copy (00529143-0052915a);
//  - ext non-NULL: if ext[0] != '.' prepend '.' (0052916a-71), then the
//    whole copy INCLUDING the NUL (00529172-0052917a);
//  - ext NULL -> plain NUL at the end (00529188). No output-cap anywhere:
//    the game passes _MAX_PATH buffers. REIMPL kept because UCRT's
//    _makepath normalises separators and copies the full drive string.
void crt_makepath(char *out, const char *drive, const char *dir,
                  const char *fname, const char *ext)
{
#ifdef STRAT_STANDALONE
    // M127d-6: row 0x005290f0 "_makepath" NEEDS_REIMPL (docs/crt_calls.md line
    // 161): UCRT _makepath normalises separators and copies the whole drive
    // string, while the MSVC 6 body (005290f9-00529188) is hand-written below -
    // standalone runs that mirror directly, only the bridge call is compiled out.
#else
    if (g_crt_lib_live) {
        RE_FUNC(void (__cdecl *)(char *, const char *, const char *, const char *, const char *),
                0x005290f0)(out, drive, dir, fname, ext);
        return;
    }
#endif
    char *p = out;
    if (drive && drive[0]) {
        *p++ = drive[0];                         // 00529103
        *p++ = ':';                              // 00529106
    }
    if (dir && dir[0]) {
        const char *q = dir;
        while (*q)
            *p++ = *q++;                         // 00529120-00529129
        size_t n = strlen(dir);
        if (dir[n - 1] != '/' && dir[n - 1] != '\\')
            *p++ = '\\';                         // 0052913f
    }
    if (fname && fname[0]) {
        const char *q = fname;
        while (*q)
            *p++ = *q++;                         // 00529151-0052915a
    }
    if (ext) {
        if (ext[0] && ext[0] != '.')
            *p++ = '.';                          // 0052916e
        const char *q = ext;
        do
            *p++ = *q;
        while (*q++);                            // 00529172-0052917a
        return;                                  // 00529186-87
    }
    *p = 0;                                      // 00529188
}

// ---------------------------------------------------------------------------
// M124f math and FPU compat entries (session 209). Conventions and value
// contracts re-derived from decomp/strat_all.asm this session for the four
// rows 0x005283d0, 0x0052840a, 0x00528e70 and 0x0052a540. Three of them are
// MSVC6 compiler helpers whose arguments the ORIGINAL callers put on the
// x87 register stack (`fld` y, then `fld` x, then CALL), not on the CPU
// stack, so those entries are __attribute__((naked)) with asm bodies that
// keep that ABI: entry ST(0)=first argument / ST(1)=second argument, result
// left in ST(0) with a net pop of one FPU value, EBX/ESI/EDI/EBP restored,
// bare RET - exactly the crt_calls.md note "naked, ST(0)/ST(1) in/out,
// RET 0". M127 dispatches these for original machine-code call sites, so
// that FPU-stack ABI is part of the contract, not an implementation detail.
// ---------------------------------------------------------------------------

// 0x005283d0 "_ftol" (asm 005283d0..005283f6, read this session):
// PUSH EBP; MOV EBP,ESP; ADD ESP,-0xc (005283d0-d3); FSTCW word [EBP-2]
// + WAIT (005283d6-da); MOV AX,[EBP-2]; OR AH,0xc (005283db-df: control
// word bits 10/11 = RC = 11 = chop toward zero; the PC bits 8/9 are NOT
// touched, so the ambient precision stays); MOV [EBP-4],AX; FLDCW [EBP-4]
// (005283e2-e6); FISTP qword [EBP-0xc] (005283e9); FLDCW [EBP-2]
// (005283ec, restore); MOV EAX,[EBP-0xc]; MOV EDX,[EBP-8] (005283ef-f2:
// low/high dword of the 64-bit value); LEAVE; RET (005283f5-f6).
// Contract: truncate ST(0) toward zero into an int64 returned in EDX:EAX.
// NaN, +-Inf and |x| >= 2^63 take the x87 integer-invalid path and store
// 0x8000000000000000 (INT64_MIN) - masked, no trap, under the default
// control word (and _ftol itself leaves the mask bits alone). 32-bit game
// callers only read EAX, e.g. (int)2147483648.0 wraps to 0x80000000.
// The compat entry clones the original instruction-for-instruction, so
// every behaviour above comes from the CPU for free.
extern "C" __attribute__((naked)) long long crt_ftol(void)
{
    // gas notes: the 64-bit FISTP is "fistpll" (same as src/game/menu.cpp:5435,
    // which already clones this 0x5283e9 byte); "fistpl" would be the FISTP
    // dword form. OR AH,0xc is written as OR AX,0x0c00 (same effect on the
    // control word, 005283df).
    __asm__ __volatile__(
#ifdef STRAT_STANDALONE
        /* M127d-7: row 0x005283d0 "_ftol" NEEDS_REIMPL (docs/crt_calls.md
           line 137). The standalone exe holds no 1998 image, so the
           instruction-for-instruction clone below IS the body: chop toward
           zero (OR AH,0xc -> OR AX,0x0c00 + FISTP qword), INT64_MIN from the
           masked x87 integer-invalid path on NaN / +-Inf / |x| >= 2^63.
           Exactly the MSVC 6 result, and no 1998 address is named. */
#else
        /* M124i: in the proxy forward to the original _ftol (the clone below is
           its instruction-for-instruction copy; forwarding keeps that exact). */
        "cmpl   $0,_g_crt_lib_live\n\t"
        "jz     9f\n\t"
        "movl   $0x005283d0,%%eax\n\t"
        "jmp    *%%eax\n\t"
        "9:\n\t"
#endif
        "push   %%ebp\n\t"           /* 005283d0 */
        "mov    %%esp,%%ebp\n\t"      /* 005283d1 */
        "sub    $0xc,%%esp\n\t"      /* 005283d3 */
        "fstcw  -0x2(%%ebp)\n\t"     /* 005283d6 */
        "wait\n\t"                  /* 005283da */
        "mov    -0x2(%%ebp),%%ax\n\t" /* 005283db */
        "or     $0x0c00,%%ax\n\t"    /* 005283df (OR AH,0xc) */
        "mov    %%ax,-0x4(%%ebp)\n\t" /* 005283e2 */
        "fldcw  -0x4(%%ebp)\n\t"     /* 005283e6 */
        "fistpll -0xc(%%ebp)\n\t"    /* 005283e9 (FISTP qword - 64-bit store:
                                        "fistpl" is the FISTP dword form and
                                        would leave the high slot stale) */
        "fldcw  -0x2(%%ebp)\n\t"     /* 005283ec */
        "mov    -0xc(%%ebp),%%eax\n\t"/* 005283ef */
        "mov    -0x8(%%ebp),%%edx\n\t"/* 005283f2 */
        "leave\n\t"                 /* 005283f5 */
        "ret"                       /* 005283f6 */
        :
        :
        : "memory");
}

// 0x0052840a "_CIfmod" (asm 0052840a..00528413, read this session): a 10-byte
// thunk `MOV EDX,0x0056fce0; JMP 0x0052bf20`. 0x0052bf20 (Ghidra/decomp name
// __cintrindisp2, 0052bf20..0052bf4e, read this session) is the shared
// precision-dispatch prologue of the MSVC6 asm transcendentals: it saves the
// control word (FSTCW, 0052bf2a), tests the CRT FPU-emulation flag
// [0x00570c80], spills the two FPU arguments in cdecl memory order (FXCH;
// FST [EBP-0x86]; FXCH; FST [EBP-0x7e] at 0052bf4f-5c: y at the lower pair,
// x at the higher), then calls 0x0052c1f7 /
// 0x0052bfea, which select the engine behind the global pointer block at
// 0x0056fce0, restore the control word and route the engine result code
// through the _matherr machinery (0x0052bfea..0x0052c047). The arithmetic
// itself is standard fmod: IEEE requires fmod(x,y) to return the exact
// remainder x - trunc(x/y)*y, which is representable, so the host fmod is
// bit-identical and only the naked ABI has to be kept here. Special cases
// match C99 (fmod(0,0) and fmod(+-Inf,y) -> NaN with a DOMAIN report;
// result sign follows x).
// OPERAND ORDER (plan step 5 replay, 2026-11-21): entry ST(1) = x, ST(0) = y, as
// MSVC emits `FLD x; FLD y; CALL __CIfmod`. Measured by running the 1998 code in
// Unicorn: ST(1)=7, ST(0)=3 -> 1.0 = fmod(7,3); ST(1)=10.5, ST(0)=4 -> 2.5. The
// earlier reading here ("entry ST(0)=x") had the two swapped.
// M143-C4 (ledger F5): the host fmod gave C99 results where the 1998 dispatcher
// gives its own (oracle: fmod(+-0, +-Inf) -> IND, fmod(-0, y) -> +0.0, a NaN
// operand keeps its payload). Now the dispatch is rebuilt instead (asm read
// this session): __cintrindisp2 0x0052bf20 saves the CW; __trandisp2 0x0052c1f7
// loads CW 0x133f (the fmod block 0x0056fce0 has 0x16 at +0xe, not 5), FXAMs
// y (ST0) and x (ST1), maps each through the class table 0x0057002c
// (normal 0, zero/80-bit-denormal 4, NaN/unsupported 8, Inf 12) and jumps
// through [0x0056fcf0 + class(x)*4 + class(y)]:
//          y: normal    zero      NaN       Inf
//   x normal  00528414  0052c336  0052c2cf  0052c336
//   x zero    0052c294  0052c336  0052c2cf  0052c336
//   x NaN     0052c2cd  0052c2cd  0052c2f7  0052c2cd
//   x Inf     0052c336  0052c336  0052c2cf  0052c336
// 00528414 = FXCH; FPREM until C2 clear; FSTP ST1 (the FDIV-bug flag
// [0x005f0104] is 0 on any CPU without the bug, so never _adj_fprem);
// 0052c336 = pop both, FLD tword IND [0x00570010]; 0052c294 = pop both, FLDZ;
// 0052c2cd/0052c2cf = (FXCH) FADDP: the NaN operand comes back quieted;
// 0052c2f7 = both NaN: FXCH only when ST0 (y) is quiet, then FADDP. The x87
// itself picks the NaN, as on the 1998 CPU. Back in 0x0052bfea the CW is
// restored; the error codes the handlers set only feed the _matherr report
// (0x0052c0b9), which the game never installs, and the inexact report there
// needs PM unmasked (the game's CW 0x027f masks it). Game callers (asm):
// 0x0040671b, 0x00406830, 0x004adacf, all with y = 2 * pi(float).
extern "C" __attribute__((naked)) double crt_CIfmod(void)
{
    __asm__ __volatile__(
        "push   %%ebp\n\t"                 /* 0052bf20 */
        "mov    %%esp,%%ebp\n\t"
        "sub    $0x20,%%esp\n\t"
        "push   %%ebx\n\t"                 /* 0052bf29 */
        "fnstcw -0x2(%%ebp)\n\t"           /* 0052bf2a saved CW */
        "movw   $0x133f,-0x4(%%ebp)\n\t"   /* 0052c20e */
        "fldcw  -0x4(%%ebp)\n\t"           /* 0052c219 */
        "movl   $30f,%%ebx\n\t"            /* 0052c21f class table (0x0057002c) */
        "fxam\n\t"                         /* 0052c224: y */
        "fnstsw %%ax\n\t"
        "movb   %%ah,%%cl\n\t"             /* 0052c23c */
        "fxch\n\t"
        "fxam\n\t"                         /* 0052c242: x */
        "fnstsw %%ax\n\t"
        "fxch\n\t"
        "movb   %%ah,%%ch\n\t"             /* 0052c24d */
        "shlb   $1,%%ch\n\t"
        "sarb   $1,%%ch\n\t"
        "rolb   $1,%%ch\n\t"
        "movb   %%ch,%%al\n\t"
        "andb   $0xf,%%al\n\t"
        "xlat\n\t"                         /* 0052c25d */
        "movb   %%al,%%ah\n\t"
        "shlb   $1,%%cl\n\t"
        "sarb   $1,%%cl\n\t"
        "rolb   $1,%%cl\n\t"
        "movb   %%cl,%%al\n\t"
        "andb   $0xf,%%al\n\t"
        "xlat\n\t"                         /* 0052c26a */
        "shlb   $2,%%ah\n\t"
        "orb    %%ah,%%al\n\t"
        "movsbl %%al,%%eax\n\t"            /* 0052c271 */
        "jmp    *31f(%%eax)\n\t"           /* 0052c27c-81 */
        "40:\n\t"                          /* 00528414: both normal */
        "fxch\n\t"
        "41:\n\t"
        "fprem\n\t"                        /* 0052841f */
        "fnstsw %%ax\n\t"
        "sahf\n\t"
        "jp     41b\n\t"                   /* 0052842d */
        "fstp   %%st(1)\n\t"               /* 0052842f */
        "jmp    49f\n\t"
        "42:\n\t"                          /* 0052c336: domain -> IND */
        "fstp   %%st(0)\n\t"
        "fstp   %%st(0)\n\t"
        "fldt   32f\n\t"
        "jmp    49f\n\t"
        "43:\n\t"                          /* 0052c2cd: x NaN */
        "fxch\n\t"
        "44:\n\t"                          /* 0052c2cf: y NaN */
        ".byte  0xde,0xc1\n\t"             /* 0052c2f4 FADDP ST1,ST0 */
        "jmp    49f\n\t"
        "45:\n\t"                          /* 0052c2f7: both NaN */
        "fstpt  -0x20(%%ebp)\n\t"
        "fldt   -0x20(%%ebp)\n\t"
        "testb  $0x40,-0x19(%%ebp)\n\t"    /* 0052c303: ST0 quiet bit */
        "jz     46f\n\t"
        "fxch\n\t"                         /* 0052c30c */
        "46:\n\t"
        ".byte  0xde,0xc1\n\t"             /* 0052c333 FADDP ST1,ST0 */
        "jmp    49f\n\t"
        "47:\n\t"                          /* 0052c294: x zero, y normal */
        "fstp   %%st(0)\n\t"
        "fstp   %%st(0)\n\t"
        "fldz\n\t"
        "49:\n\t"
        "fldcw  -0x2(%%ebp)\n\t"           /* 0052c03f */
        "pop    %%ebx\n\t"
        "leave\n\t"
        "ret\n\t"
        "30:\n\t"                          /* 0x0057002c */
        ".byte  8,4,8,8,8,4,8,8,0,4,12,8,0,4,12,8\n\t"
        ".p2align 2\n\t"
        "31:\n\t"                          /* 0x0056fcf0.. */
        ".long  40b,42b,44b,42b\n\t"
        ".long  47b,42b,44b,42b\n\t"
        ".long  43b,43b,45b,43b\n\t"
        ".long  42b,42b,44b,42b\n\t"
        "32:\n\t"                          /* 0x00570010: tword IND */
        ".byte  0,0,0,0,0,0,0,0xc0,0xff,0xff\n\t"
        :
        :
        : "eax", "ecx", "edx", "memory");
}

// 0x0052a540 "_CIpow" (asm 0052a540..0052a558, read this session): the
// fastcall wrapper of MSVC6's asm pow: SUB ESP,0x10 (0052a540); FXCH;
// FSTP qword [ESP] + FST qword [ESP+8] (0052a543-48: entry ST(0)=x is
// kept on the FPU stack at [E-8], popped second value y goes to [E-0x10];
// so again ST(0)=x, ST(1)=y at entry - confirmed against the core: it
// checks the EXPONENT of y from [E-0x10] at 0052a698 and pow(x,0) -> FLD1
// at 0052a702); MOV EAX,[ESP+0xc] = x's high dword (0052a54c - handed to
// the core, which reads its ECX=EAX at 0052a562); CALL 0x0052a562 (the
// fdlibm-style core, 0052a562..0x0052a733+, which reloads y from memory
// with __fload_withFB 0x00530fc5, uses FYL2X 0052a5af and exp/log helpers,
// and handles x<0 with the integer/odd-integer test at 0052a735: integer
// y -> sign-correct (-x)^y, non-integer -> quiet NaN from [0x00570010]);
// ADD ESP,0x10; RET (0052a555-58). The core also saves the control word,
// keeps CW 0x027f during the computation and restores it on exit
// (0052a565-6f, 0x00530f95, 0053101e-29).
// 140k-fix-2 (2026-11-21): the engine IS rebuilt now, instruction for
// instruction on every path a finite result takes (asm read this session):
//   0x0052a562 core: PUSH EAX + FSTCW slot; CW != 0x27f -> 0x00530f95 (DX =
//     (CW & 0x300) | 0x7f into the slot's high word, FLDCW it); exponent
//     Inf/NaN -> 0x0052a629; __fload_withFB 0x00530fc5 loads the base (ST0 =
//     base, ST1 = exponent); base Inf/NaN -> 0x0052a625; base exponent field 0
//     with mantissa 0 (+-0) -> 0x0052a698, a denormal goes on (0x0052a6a5);
//     base sign set -> 0x0052a710: FLD ST1, integer test 0x0052a735 (CL = 1
//     odd, 2 even, 0 not an integer -> NaN), FCHS the base, then the main path;
//   main 0x0052a5af: FYL2X; 0x00530f80 (FLD ST0, FRNDINT, FSUBR ST1,ST0, FXCH,
//     FCHS, F2XM1, FLD1, FADDP, FSCALE, FSTP ST1); CL == 1 -> FCHS; [0x005f0100]
//     is never written (0 in the 1998 image), so always 0x00531069: a result
//     with exponent field 0 or 0x7ff goes to the _matherr helpers (0x00530f20 ->
//     0x00532900), any other result just restores the CW (FLDCW only when the
//     slot is not 0x27f) and returns.
// Those _matherr paths (result over/underflow) and the Inf special cases are
// not rebuilt: there the host pow gives the C99 values the MSVC 6 helpers give
// (errno aside, which the game never reads). M143-C4: the NaN and zero-base
// paths ARE rebuilt now (labels 60-71 in the body). The host pow
// (a few ulps away on finite results) made strat_re.exe's 3D sound pan 302
// where the 1998 code gives 301 (greyvale tick 312, 140k gate).
// One difference left on purpose: with the precision exception UNMASKED in
// the caller's CW the original reports an inexact result through _matherr
// (0x0053108e..0x0053109d); the game always runs with every exception masked.
// OPERAND ORDER (plan step 5 replay, 2026-11-21): the reading above swapped x and y.
// Running 0x0052a540 in Unicorn gives ST(1)=2, ST(0)=3 -> 8.0; ST(1)=10, ST(0)=2 ->
// 100.0; ST(1)=0.6, ST(0)=1.5 -> 0.46476: the BASE is entry ST(1), the exponent ST(0)
// (MSVC `FLD x; FLD y; CALL __CIpow`; the 1998 dB helper loads 10.0 first). The
// standalone host-pow path computed exponent^base until this fix (3D sound energy
// and rolloff volume in msound.cpp were wrong in strat_re.exe only).
extern "C" __attribute__((naked)) double crt_CIpow(void)
{
    __asm__ __volatile__(
#ifndef STRAT_STANDALONE
        /* M124i: in the proxy keep the ORIGINAL engine while the library image
           is live (the entry ABI at 0x0052a540 matches); the rebuilt body below
           runs only when it is not (unit tests). */
        "cmpl   $0,_g_crt_lib_live\n\t"
        "jz     9f\n\t"
        "movl   $0x0052a540,%%eax\n\t"
        "jmp    *%%eax\n\t"
        "9:\n\t"
#endif
        "subl   $0x10,%%esp\n\t"       /* 0052a540 */
        "fxch\n\t"                     /* 0052a543 */
        "fstpl  (%%esp)\n\t"           /* 0052a545 base -> [E-0x10] */
        "fstl   8(%%esp)\n\t"          /* 0052a548 exponent -> [E-8], stays in ST0 */
        "movl   0xc(%%esp),%%eax\n\t"  /* exponent high dword */
        "andl   $0x7ff00000,%%eax\n\t"
        "cmpl   $0x7ff00000,%%eax\n\t" /* 0052a580: exponent Inf/NaN */
        "je     60f\n\t"
        "movl   4(%%esp),%%eax\n\t"    /* base high dword */
        "movl   %%eax,%%edx\n\t"
        "andl   $0x7ff00000,%%edx\n\t"
        "cmpl   $0x7ff00000,%%edx\n\t" /* 00530fcd: base Inf/NaN */
        "je     62f\n\t"
        "testl  %%edx,%%edx\n\t"
        "jnz    11f\n\t"
        "andl   $0x000fffff,%%eax\n\t" /* 0052a698..a6a5: +-0 vs denormal */
        "orl    (%%esp),%%eax\n\t"
        "jz     63f\n\t"
        "11:\n\t"
        "pushl  %%eax\n\t"             /* 0052a564: the CW slot */
        "fstcw  (%%esp)\n\t"           /* 0052a565 */
        "cmpw   $0x27f,(%%esp)\n\t"    /* 0052a569 */
        "je     12f\n\t"
        "movzwl (%%esp),%%edx\n\t"     /* 00530f95 */
        "andl   $0x300,%%edx\n\t"
        "orl    $0x7f,%%edx\n\t"
        "movw   %%dx,2(%%esp)\n\t"
        "fldcw  2(%%esp)\n\t"
        "12:\n\t"
        "fldl   4(%%esp)\n\t"          /* 00530fd4: ST0 = base, ST1 = exponent */
        "xorl   %%ecx,%%ecx\n\t"       /* CL = 0 (low byte of exp & 0x7ff00000) */
        "testb  $0x80,0xb(%%esp)\n\t"  /* 0052a5a2: base sign */
        "jz     13f\n\t"
        ".byte  0xd9,0xc1\n\t"         /* 0052a710 FLD ST1 */
        "call   15f\n\t"               /* 0052a712 integer test -> CL */
        ".byte  0xd9,0xe0\n\t"         /* 0052a717 FCHS: |base| */
        "testb  %%cl,%%cl\n\t"
        "jnz    13f\n\t"
        "fstp   %%st(0)\n\t"           /* 0052a721: non-integer exponent */
        "fstp   %%st(0)\n\t"
        "fldt   68f\n\t"               /* 0052a725 IND [0x00570010] (M143-C4; was host pow) */
        "cmpw   $0x27f,(%%esp)\n\t"    /* restore the CW as 0053101e */
        "je     10f\n\t"
        "fldcw  (%%esp)\n\t"
        "jmp    10f\n\t"
        "13:\n\t"
        ".byte  0xd9,0xf1\n\t"         /* 0052a5af FYL2X */
        ".byte  0xd9,0xc0,0xd9,0xfc,0xdc,0xe1,0xd9,0xc9,0xd9,0xe0\n\t" /* 00530f80.. */
        ".byte  0xd9,0xf0,0xd9,0xe8,0xde,0xc1,0xd9,0xfd,0xdd,0xd9\n\t" /* ..00530f92 */
        "cmpb   $1,%%cl\n\t"           /* 0052a5b6 */
        "jne    14f\n\t"
        ".byte  0xd9,0xe0\n\t"         /* 0052a5bb FCHS */
        "14:\n\t"
        "subl   $8,%%esp\n\t"          /* 00531069 */
        "fstl   (%%esp)\n\t"
        "movl   4(%%esp),%%eax\n\t"
        "addl   $8,%%esp\n\t"
        "andl   $0x7ff00000,%%eax\n\t"
        "jz     16f\n\t"               /* 0053107b: underflow -> _matherr path */
        "cmpl   $0x7ff00000,%%eax\n\t"
        "je     16f\n\t"               /* 00531082: overflow -> _matherr path */
        "cmpw   $0x27f,(%%esp)\n\t"    /* 00531084 */
        "je     10f\n\t"
        "fldcw  (%%esp)\n\t"           /* 005310b5 */
        "10:\n\t"
        "popl   %%edx\n\t"             /* 005310b8 */
        "addl   $0x10,%%esp\n\t"       /* 0052a555 */
        "ret\n\t"
        "15:\n\t"                      /* 0052a735 */
        ".byte  0xd9,0xc0,0xd9,0xfc,0xd8,0xd9\n\t" /* FLD ST0; FRNDINT; FCOMP ST1 */
        "movb   $0,%%cl\n\t"
        "fstsw  %%ax\n\t"
        "sahf\n\t"
        "jnz    19f\n\t"
        "fmull  20f\n\t"               /* 0052a743: * 0.5 ([0x0056ffc0]) */
        "incb   %%cl\n\t"
        ".byte  0xd9,0xc0,0xd9,0xfc,0xde,0xd9\n\t" /* FLD ST0; FRNDINT; FCOMPP */
        "fstsw  %%ax\n\t"
        "sahf\n\t"
        "jnz    21f\n\t"
        "incb   %%cl\n\t"
        "21:\n\t"
        "ret\n\t"
        "19:\n\t"
        "fstp   %%st(0)\n\t"           /* 0052a75a */
        "ret\n\t"
        "16:\n\t"
        "fstp   %%st(0)\n\t"
        "17:\n\t"                      /* restore the caller's CW, drop the slot */
        "cmpw   $0x27f,(%%esp)\n\t"
        "je     22f\n\t"
        "fldcw  (%%esp)\n\t"
        "22:\n\t"
        "addl   $4,%%esp\n\t"
        "jmp    23f\n\t"
        "18:\n\t"
        "fstp   %%st(0)\n\t"           /* drop the exponent */
        "23:\n\t"
        "call   _pow\n\t"              /* [ESP] = base, [ESP+8] = exponent: cdecl pow(base, exp) */
        "addl   $0x10,%%esp\n\t"
        "ret\n\t"
        /* M143-C4: the special inputs the 1998 core settles itself (asm read
           this session) instead of the host pow. A NaN operand: FADDP of the
           base (loaded by __fload_withFB 0x00530fc5, a NaN as tword without
           quieting) and the exponent, so the x87 picks the NaN as in 1998 -
           also pow(NaN, 0) = NaN, where C99 says 1. Exponent field 0 with base
           +-0: 0052a6f5 gives 1 for an exponent +-0 and +0 for a denormal one
           (C99: Inf for a negative one). Exponent +-Inf with |base| == 1 gives
           IND (005311f3; C99: 1). The other Inf cases still go to the host
           (0x00531110's results equal C99's there, scratch grid 0 differing);
           so do over/underflow results (_matherr path, label 16). Negative
           base with a non-integer exponent: IND (0052a721). The error codes
           (1/2/7) only feed _matherr 0x00530f20. */
        "60:\n\t"                      /* 0052a629: exponent Inf/NaN */
        "movl   0xc(%%esp),%%eax\n\t"
        "andl   $0x000fffff,%%eax\n\t"
        "orl    8(%%esp),%%eax\n\t"
        "jz     61f\n\t"
        "call   70f\n\t"               /* 0052a5fd: exponent NaN, load the base */
        ".byte  0xde,0xc1\n\t"         /* 0052a60c / 0052a61c FADDP ST1,ST0 */
        "jmp    69f\n\t"
        "61:\n\t"                      /* 0052a636: exponent Inf -> 0052a63f */
        "movl   4(%%esp),%%eax\n\t"
        "movl   %%eax,%%edx\n\t"
        "andl   $0x7ff00000,%%edx\n\t"
        "cmpl   $0x7ff00000,%%edx\n\t"
        "jne    72f\n\t"               /* base not NaN: 0x00531110 */
        "62:\n\t"                      /* 0052a625: base Inf/NaN -> 0052a63f */
        "movl   4(%%esp),%%eax\n\t"
        "andl   $0x000fffff,%%eax\n\t"
        "orl    (%%esp),%%eax\n\t"
        "jz     18b\n\t"               /* base Inf: 0x00531110 (host) */
        "call   70f\n\t"               /* base NaN: 0052a615 */
        ".byte  0xde,0xc1\n\t"         /* FADDP ST1,ST0 */
        "jmp    69f\n\t"
        "63:\n\t"                      /* 0052a6ab: base +-0, ST0 = exponent */
        "movl   0xc(%%esp),%%eax\n\t"  /* 0052a6ad */
        "testl  $0x7ff00000,%%eax\n\t"
        "jnz    64f\n\t"
        "fstp   %%st(0)\n\t"           /* 0052a6f5 */
        "andl   $0x000fffff,%%eax\n\t"
        "orl    8(%%esp),%%eax\n\t"
        "jnz    65f\n\t"
        "fld1\n\t"                     /* 0052a702: exponent +-0 */
        "jmp    69f\n\t"
        "65:\n\t"
        "fldz\n\t"                     /* 0052a709: denormal exponent */
        "jmp    69f\n\t"
        "64:\n\t"
        "call   15b\n\t"               /* 0052a6b8 integer test, pops the exponent */
        "movb   7(%%esp),%%ch\n\t"     /* 0052a6bd base sign */
        "shrb   $7,%%ch\n\t"
        "testb  $0x80,0xf(%%esp)\n\t"  /* 0052a6c4 exponent sign */
        "jz     66f\n\t"
        "fldt   67f\n\t"               /* 0052a6ce +Inf [0x00570a20] */
        "testb  %%cl,%%ch\n\t"
        "jz     69f\n\t"
        "fchs\n\t"
        "jmp    69f\n\t"
        "66:\n\t"
        "fldz\n\t"                     /* 0052a6e4 */
        "testb  %%cl,%%ch\n\t"
        "jz     69f\n\t"
        "fchs\n\t"
        "69:\n\t"
        "addl   $0x10,%%esp\n\t"       /* 0052a555 */
        "ret\n\t"
        "72:\n\t"                      /* 0x00531110 with exponent +-Inf: */
        "movl   4(%%esp),%%eax\n\t"    /* |base| == 1 -> 005311f3 IND */
        "andl   $0x7fffffff,%%eax\n\t" /* ([0x00570760], code 1; C99 says 1) */
        "cmpl   $0x3ff00000,%%eax\n\t"
        "jne    18b\n\t"               /* every other result equals C99: host */
        "cmpl   $0,(%%esp)\n\t"
        "jne    18b\n\t"
        "fstp   %%st(0)\n\t"
        "fldt   68f\n\t"
        "jmp    69b\n\t"
        "70:\n\t"                      /* __fload_withFB 0x00530fc5 on the base */
        "movl   8(%%esp),%%eax\n\t"
        "andl   $0x7ff00000,%%eax\n\t"
        "cmpl   $0x7ff00000,%%eax\n\t"
        "je     71f\n\t"
        "fldl   4(%%esp)\n\t"          /* 00530fd4 */
        "ret\n\t"
        "71:\n\t"                      /* 00530fd7: Inf/NaN as tword, not quieted */
        "subl   $12,%%esp\n\t"
        "movl   20(%%esp),%%eax\n\t"
        "orl    $0x7fff0000,%%eax\n\t"
        "movl   %%eax,6(%%esp)\n\t"
        "movl   20(%%esp),%%eax\n\t"
        "movl   16(%%esp),%%ecx\n\t"
        "shldl  $11,%%ecx,%%eax\n\t"   /* 00530feb */
        "shll   $11,%%ecx\n\t"
        "movl   %%eax,4(%%esp)\n\t"
        "movl   %%ecx,(%%esp)\n\t"
        "fldt   (%%esp)\n\t"           /* 00530ff9 */
        "addl   $12,%%esp\n\t"
        "ret\n\t"
        "67:\n\t"                      /* 0x00570a20: tword +Inf */
        ".byte  0,0,0,0,0,0,0,0x80,0xff,0x7f\n\t"
        "68:\n\t"                      /* 0x00570010: tword IND */
        ".byte  0,0,0,0,0,0,0,0xc0,0xff,0xff\n\t"
        ".p2align 3\n\t"
        "20:\n\t"
        ".double 0.5\n\t"
        :
        :
        : "eax", "ecx", "edx", "memory");
}

// 0x00528e70 "floor" (asm 00528e70..00528f68, read this session; the 124a
// label CONFIRMED): __cdecl double argument pushed at E+0x4, ST(0) result,
// bare RET. This is MSVC6's precision-guarded floor: _control87(0xffff,
// saved mask [0x0056fd30]) through 0x0052f040 (00528e70-e81), fast path
// only when the exponent test AND ECX,0x7ff0 / CMP ECX,0x7ff0 (00528e95-
// 00528ea5) says |x| is not huge; helper 0x0052eeb0 classifies and the
// slow paths raise PC (0x0052e580), round (FRNDINT via 0x0052eeb0's body)
// and FCOMP against the argument (00528f1d), and on lost precision report
// _matherr TLOSS via 0x0052e5a0/0x0052e5f0 (type 0xb, codes 8/0x10) before
// restoring the control word (0x0052f040 with the old CW again). The VALUE
// returned is the mathematical floor in every path, and floor of a double
// is exactly representable, so the host floor() matches bit for bit. The
// only behaviour not reproduced is the _matherr report - the game installs
// no matherr handler (no _matherr row in docs/crt_calls.md), and the
// exception mask keeps the in-FPU precision flag non-trapping anyway.
// MODERN passthrough, as classified by 124a.
extern "C" double crt_floor(double x)
{
#ifdef STRAT_STANDALONE
    // M127d-7: row 0x00528e70 "floor" MODERN_CRT_EQUIVALENT (docs/crt_calls.md
    // line 159). The asm 00528e70..00528f68 returns the mathematical floor in
    // EVERY path (its precision-guard only decides fast vs slow and may report
    // _matherr TLOSS, which the game never observes - no handler installed), and
    // the floor of a double is exactly representable, so MinGW floor is bit-equal
    // to the original; standalone calls it directly and names no 1998 address.
    return floor(x);
#else
    if (g_crt_lib_live)
        return RE_FUNC(double (__cdecl *)(double), 0x00528e70)(x);
    return floor(x);
#endif
}

// ---------------------------------------------------------------------------
// M124f: the x87 control word (standalone startup requirement, TASKS 124f).
// Direct evidence in the binary that the original process ran with control
// word 0x027f (PC = 53-bit "Windows standard precision", RC = nearest, all
// exceptions masked): the pow core at 0x0052a562 makes room and saves the
// control word at entry (PUSH EAX; FSTCW word ptr [ESP]; 0052a564-65) and
// compares it with 0x27f (CMP word ptr [ESP],0x27f at 0052a569); only when
// it is NOT 0x27f does it take the fix-up CALL 0x00530f95, which loads that
// saved word ([E+4] is the FSTCW slot; PUSH EAX at 0052a564 only made the
// room), rebuilds DX = (saved & 0x300)|0x7f - keeps PC, forces RC=nearest
// and all exceptions masked - and FLDCWs it (00530f95-00530fab), and its
// return path
// 0x0053101e-29 FLDCWs the saved value back only when that is not 0x27f
// either. The MSVC6 asm transcendentals therefore assume 0x027f as the
// ambient state. MinGW leaves the CPU default 0x007f (PC = 64-bit
// extended), so the standalone exe (M127) must call this ONCE at startup,
// before the first game float operation, so rebuilt and machine-code float
// results are computed at the same precision as in the original process.
// The proxy build must not call it: the original strat.exe CRT start-up
// already set 0x027f in that process, and nothing here runs before it.
// ---------------------------------------------------------------------------
extern "C" void crt_compat_init_fpu(void)
{
    static const uint16_t kMsvc6ControlWord = 0x027f;
    __asm__ __volatile__("fldcw %0" : : "m"(kMsvc6ControlWord) : "memory");
}

// ---------------------------------------------------------------------------
// Unit-test seam (TASKS 124f: "add a unit test that compares a few float
// results"). tests/unit_tests.cpp #includes this file and calls these to
// drive the naked x87-stack entries with C arguments (build the original
// `fld` y, `fld` x / CALL / `fstp` sequence). Not used by either shipped
// build; static on purpose.
// ---------------------------------------------------------------------------
static long long ftol_abi_call(double x)
{
    int lo, hi;                      /* EDX:EAX pair, read with explicit "=a"/"=d":
                                        the old "=A" constraint is deprecated and
                                        miscompiled by GCC (the 64-bit result came
                                        back with a bogus high half). */
    __asm__ __volatile__(
        "fldl %2\n\t"
        "call _crt_ftol\n\t"
        : "=a"(lo), "=d"(hi)
        : "m"(x)
        : "memory");
    return ((long long)hi << 32) | (unsigned int)lo;
}

static double fmod_abi_call(double x, double y)
{
    double r;
    __asm__ __volatile__(
        "fldl %1\n\t"                /* push x first, then y: entry ST(1)=x, ST(0)=y (MSVC) */
        "fldl %2\n\t"
        "call _crt_CIfmod\n\t"
        "fstpl %0\n\t"
        : "=m"(r)
        : "m"(x), "m"(y)
        : "eax", "ecx", "edx", "memory");
    return r;
}

static double pow_abi_call(double x, double y)
{
    double r;
    __asm__ __volatile__(
        "fldl %1\n\t"                /* base x in ST(1), exponent y in ST(0) */
        "fldl %2\n\t"
        "call _crt_CIpow\n\t"
        "fstpl %0\n\t"
        : "=m"(r)
        : "m"(x), "m"(y)
        : "eax", "ecx", "edx", "memory");
    return r;
}

// ---------------------------------------------------------------------------
// M124g: rand / srand (asm 00528390..0052839c and 005283a0..005283cc, read
// this session). Both open with CALL 0x0052bdf0 (the CRT per-thread-data
// locator) and keep the LCG seed at [ptd + 0x14]:
//   srand 0x00528390: CALL 0x0052bdf0; MOV ECX,[E+4]; MOV [EAX+0x14],ECX; RET
//       - the seed is stored UNMASKED (no AND); verified 00528395-0052839c.
//   rand  0x005283a0: MOV ECX,[EAX+0x14]; the multiply-by-214013 is built
//       from LEA/SHL/SUB: EDX = ECX+ECX*2 = 3seed (005283a8), EDX =
//       ECX+EDX*4 = 13seed (005283ab), SHL 4 = 208seed, ADD ECX = 209seed
//       (005283b1), SHL 8 = 53504seed, SUB ECX = 53503seed (005283b6).
//       Then LEA ECX,[ECX + EDX*4 + 0x269ec3] (005283b8) =
//       seed + 214012*seed + 2531011 = 214013*seed + 0x00269EC3 (= 2531011,
//       TASKS' constants CONFIRMED), every step wrapping at 32 bits. The
//       new seed is stored back to [EAX+0x14] (005283bf), and the result is
//       MOV EAX,ECX; SHR EAX,0x10 (LOGICAL: negative seeds shift in zeros);
//       AND EAX,0x7fff (005283c4-005283c7) -> a value in 0..32767. RET with
//       no stack cleanup.
// Reimplementation with the same arithmetic on uint32_t is bit-exact. The
// original seed lives in PER-THREAD data ([ptd+0x14]); _initptd 0x0052bdd0 sets it
// to 1 (MOV dword [EAX+0x14],0x1 at 0052bddb; 140k-fix-2: it was 0 here), so a
// thread that calls rand before any srand gets the 1-seeded stream, the same as
// srand(1); thread_local reproduces that one-seed-per-
// thread structure (a plain static would share one stream across threads -
// the game has secondary threads: the _beginthread row 0x005287c0 and
// mpsetup). rand has 105 call sites incl. SmartHeap's SmartHeap_GenerateRandomMutexName (0x00526df0).
// ---------------------------------------------------------------------------
static thread_local uint32_t g_crt_rand_seed = 1; // mirrors [ptd + 0x14] (_initptd: 1)

extern "C" void crt_srand(unsigned int seed)
{
#ifdef STRAT_STANDALONE
    // M127d-7: row 0x00528390 "srand" NEEDS_REIMPL (docs/crt_calls.md line 135):
    // the generator and its seed must be the MSVC 6 ones, so standalone keeps the
    // hand-written per-thread seed slot (mirrors [ptd+0x14], 00528395-9c) and
    // names no 1998 address.
    g_crt_rand_seed = (uint32_t)seed; // 00528399: stored unmasked
#else
    if (g_crt_lib_live) {
        RE_FUNC(void (__cdecl *)(uint32_t), 0x00528390)(seed);
        return;
    }
    g_crt_rand_seed = (uint32_t)seed; // 00528399: stored unmasked
#endif
}

extern "C" int crt_rand(void)
{
#ifdef STRAT_STANDALONE
    // M127d-7: row 0x005283a0 "rand" NEEDS_REIMPL (docs/crt_calls.md line 136):
    // today's rand() is a different generator entirely, so standalone runs the
    // MSVC 6 LCG written from the asm (seed*214013+2531011 wrapping at 32 bits,
    // result (seed>>16)&0x7fff, seed in the per-thread slot) and names no 1998
    // address. tests/unit_tests.cpp pins this stream.
    g_crt_rand_seed = g_crt_rand_seed * 214013u + 2531011u; // 005283a8-005283bf
    return (int)((g_crt_rand_seed >> 16) & 0x7fffu);        // 005283c4-005283c7
#else
    if (g_crt_lib_live)
        return RE_FUNC(int (__cdecl *)(void), 0x005283a0)();
    g_crt_rand_seed = g_crt_rand_seed * 214013u + 2531011u; // 005283a8-005283bf
    return (int)((g_crt_rand_seed >> 16) & 0x7fffu);        // 005283c4-005283c7
#endif
}

// M129a: peek the per-thread rand seed slot ([ptd+0x14] mirror, 00528399/005283bf)
// without advancing it, for the per-tick trace in src/core/trace.cpp. The proxy
// build's trace reads the live 1998 CRT [ptd+0x14] instead; this mirror is what
// the standalone exe's crt_rand uses.
extern "C" unsigned crt_rand_seed_peek(void)
{
    return (unsigned)g_crt_rand_seed;
}

// 0x00528a30 "time" (asm 00528a30..00528b5b, read this session; SHIM as
// classified by 124a): __cdecl, one arg (time_t *), 32-bit seconds result in
// EAX, bare RET. Body is MSVC6 _time32: GetSystemTime/GetLocalTime into two
// stack SYSTEMTIMEs ([0x00600650]/[0x00600654] thunks, 00528a3b/00528a46),
// fast path when the local SYSTEMTIME equals the cache at 0x005f0110..
// 0x005f011c (00528a51-00528a97, cached flag in EAX=[0x005f0108]), else
// GetTimeZoneInformation (00528a9e) and recompute the DAYLIGHT flag: EAX =
// -1 for TIME_ZONE_ID_INVALID (00528a9f-00528acf), 0 for STANDARD or for
// DAYLIGHT with a zero DaylightDate (00528aae-00528acb), 1 for DAYLIGHT
// (00528ac4); the flag is cached back with the TZI-derived fields
// (00528ada-00528af9). Then push the 7 local wall-clock fields (each AND
// 0xffff) plus that isdst flag and CALL 0x0052d3e0 (_maketime - name from
// 124e, re-read this session: year-1900 range-checked 1900..2038, doy LUT
// [0x00570c3c], DST bias [0x00570b58] added when arg7 == 1 or when arg7 ==
// -1 and __isindst 0x00532d40 says so; -> epoch seconds) at 00528b40;
// store through arg1 when non-NULL (00528b4f-00528b53); RET.
// Only ONE caller reaches it in the game: 0x0042502d in Win_CreateMainWindow (0x00424970)
// (d3dapp.cpp seeds srand with time(NULL) at 0x00425036), so the only
// observable output is the srand seed. Passthrough to host time() with the
// VC6 32-bit time_t wrap (truncation, matches the original 32-bit EAX for
// dates past 2038 as well); the tz-caching detail is unobservable through a
// seed.
extern "C" int32_t crt_time(int32_t *timer)
{
#ifdef STRAT_STANDALONE
    // M127d-7: row 0x00528a30 "time" NEEDS_SHIM (docs/crt_calls.md line 150):
    // the shim IS a host time() call with the VC6 32-bit time_t wrap kept
    // (the original returns 32-bit seconds; one game caller only seeds srand
    // with it, 0x00425036). Standalone calls the host path directly and names
    // no 1998 address.
    int32_t t = (int32_t)time(NULL); // VC6 time_t was 32-bit
    if (timer)
        *timer = t;                  // 00528b53 MOV [ECX],EAX
    return t;
#else
    if (g_crt_lib_live)
        return RE_FUNC(int32_t (__cdecl *)(int32_t *), 0x00528a30)(timer);
    int32_t t = (int32_t)time(NULL); // VC6 time_t was 32-bit
    if (timer)
        *timer = t;                  // 00528b53 MOV [ECX],EAX
    return t;
#endif
}

// 0x0052a020 "clock" (asm 0052a020..0x0052a063, read this session; MODERN
// as classified by 124a): __cdecl, no args, 32-bit result, bare RET. Body is
// the classic MSVC6 clock(): CALL 0x00530850 (_ftime into a 10-byte _timeb,
// slots E-0xc/E-0x8 = time / millitm), then
// EAX = (time - [0x005f0168]) * 125 via three *5 LEAs, + (millitm & 0xffff) * 8
// *... -> (secs*1000 + millis), minus ([0x005f016c] & 0xffff): milliseconds
// since the _ftime the CRT startup took into 0x005f0168/0x005f016c. So VC6
// clock() = WALL milliseconds since process start, CLOCKS_PER_SEC = 1000 -
// the same unit and epoch semantics as the UCRT clock() this shim calls
// (UCRT uses a finer base; every game caller - dialogs.cpp blinkTime /
// clickTime, screens.cpp, 19 call sites - only differences two readings, so
// resolution changes nothing observable).
extern "C" int32_t (*g_crt_clock_override)(void) = 0;

extern "C" int32_t crt_clock(void)
{
    // 140l-8: headless only (NULL otherwise) - virtual ms, same in all three passes.
    if (g_crt_clock_override)
        return g_crt_clock_override();
#ifdef STRAT_STANDALONE
    // M127d-7: row 0x0052a020 "clock" MODERN_CRT_EQUIVALENT (docs/crt_calls.md
    // line 193): VC6 clock() is wall milliseconds since process start
    // (_ftime baseline, 0052a020-063) - the same unit and epoch as the host
    // clock(), and every game caller only diffs two readings. Standalone calls
    // the host path directly and names no 1998 address.
    return (int32_t)clock();
#else
    if (g_crt_lib_live)
        return RE_FUNC(int32_t (__cdecl *)(void), 0x0052a020)();
    return (int32_t)clock();
#endif
}

// 0x00529f60 "getenv" (asm 00529f60..0x00529f87 plus the helper
// 0x00529f90, both read this session; MODERN as classified by 124a).
// Resolves the Q0009 VA contradiction: the GAME-facing entry is 0x00529f60
// (one game call site, 0x004e0075); it is a lock wrapper - PUSH 0xc;
// CALL 0x0052d500 (lock), CALL 0x00529f90 (lookup), PUSH 0xc; CALL
// 0x0052d580 (unlock), result preserved in ESI. 0x00529f90 is the unlocked
// internal lookup (only other caller 0x00532a60 = _tzset, matching Q0009's
// crt_tzset VA): walks the _environ array at [0x005f0140] (building it via
// 0x005307d0 when NULL), for each entry tests entry[namelen] == '=' (00529fe6)
// and _strnicmp (0x00530790) the name, and returns entry + namelen + 1 -
// a pointer INTO the environment block, no copy (0052a00c path). Case-
// insensitive on Win32; NULL when _environ is empty or not found.
// Passthrough to host getenv() matches: UCRT getenv() also returns a pointer
// into its own env cache, valid until the next getenv/_putenv, also case-
// insensitive on Windows. The row keeps 0x00529f60 (the game-reached entry);
// 0x00529f90 needs no row (0 game callers).
extern "C" char *crt_getenv(const char *name)
{
    return getenv(name);
}

// 0x00528940 "strtok" (asm 00528940..0x00528a27, read this session;
// REIMPL as classified by 124a): __cdecl (char *str, const char *delim),
// char * in EAX, caller pops (ADD ESP,8 seen at 0x0042435a). Structure:
//  * Build a 32-byte delimiter bitmap on the stack ([E-0x20], 00528952-
//    00528961 zero it, 00528963-00528989 set one bit per delim byte):
//    map[c>>3] |= 1<<(c&7), and because the loop tests the terminator
//    AFTER storing, bit 0 is ALWAYS set - NUL counts as a delimiter,
//    which is how the scans below stop at end-of-string.
//  * s = arg1, or [ptd + 0x18] when NULL (00528993) - PER-THREAD saved
//    pointer, hence thread_local below (same locator 0x0052bdf0 as rand).
//  * Skip delimiters (00528996-005289db): advance while map says delimiter,
//    but bail out at *s == 0. Then EDI = ESI = token start (005289df); an
//    empty remainder returns NULL (005289e1 + the NEG/SBB/AND NULL-or-EDI
//    trick at 00528a15-00528a1e).
//  * Token scan (005289e5-00528a09): at the first map-hit write a single
//    NUL over that delimiter and resume AFTER it (00528a0b-00528a0e); at a
//    string NUL stop without touching it. The saved pointer [ptd+0x18] is
//    updated on EVERY return (00528a1b), including the NULL one.
// Game callers: one site, d3dapp.cpp command-line parsing (0x00424353 with
// the copy + delims 0x005450ec, 0x00424433 with NULL continuation).
// Consecutive delimiters collapse (skip loop), no empty tokens - the
// classic MSVC behaviour, not the C99 one.
extern "C" char *crt_strtok(char *str, const char *delim)
{
#ifdef STRAT_STANDALONE
    // M127d-7: row 0x00528940 "strtok" NEEDS_REIMPL (docs/crt_calls.md line 149):
    // no bridge in standalone - the hand-written MSVC 6 body below (delimiter
    // bitmap with the NUL bit always set, per-thread saved pointer [ptd+0x18],
    // consecutive delimiters collapsed, saved pointer updated on EVERY return)
    // runs unconditionally and names no 1998 address.
#else
    if (g_crt_lib_live)
        return RE_FUNC(char *(__cdecl *)(char *, const char *), 0x00528940)(str, delim);
#endif
    unsigned char map[32] = { 0 };    // 00528952-61: 8 STOSD = 32 bytes
    const unsigned char *d = (const unsigned char *)delim;
    for (;;) {                       // 00528963-00528989 (terminator's bit
        unsigned char c = *d++;      // included: bit 0 always set)
        map[c >> 3] |= (unsigned char)(1u << (c & 7u));
        if (!c)
            break;
    }
    static thread_local char *saved; // [ptd + 0x18]
    char *s = str ? str : saved;
    while (map[(unsigned char)*s >> 3] & (1u << ((unsigned char)*s & 7u))) {
        if (!*s) { saved = s; return NULL; }   // 005289b9 + 005289e3 NULL paths
        s++;
    }
    char *tok = s;                   // 005289df
    do {
        if (map[(unsigned char)*s >> 3] & (1u << ((unsigned char)*s & 7u))) {
            *s = 0;                  // 00528a0b: ONE delimiter becomes NUL
            s++;                     // resume after it
            break;
        }
        s++;
    } while (*s);                    // 00528a05: end of string
    saved = s;                       // 00528a1b, on every path
    return tok;
}

// 0x00528530 "qsort" - MSVC6 _quicksort, asm 00528530..0x005285e7, plus its
// helpers _shortsort 0x005286e0..0x00528738 and the byte swap
// 0x00528740..0x0052876a (all read in full this session; REIMPL as
// classified by 124a). __cdecl (base, num, width, cmp), caller pops
// (ADD ESP,0x10 at the game sites), 24 game call sites (vfs, terrain
// sector lists, net opcodes, scenevis, d3dapp EnumDisplayModes, ...).
// The whole point of reimplementing instead of calling host qsort is the
// comparator-call and equal-element ORDER: this is a pointer-pivot Hoare
// partition + selection-sort small case, and several callers rely on ties
// landing where MSVC6 put them (vfs.cpp:1214 DllSortCmpFunc returns -1/1 only
// (never 0) on purpose - the tie-breaking lives in the SORT;
// sessions_301_350.md:72 sorts then memmoves away "adjacent equal" runs).
// UCRT qsort is a different algorithm entirely, so tie order would drift.
//
// Decode (registers at loop head 00528584: EDI = l, ESI = r = last element
// pointer; [E-0x100] = u = right end of the active partition):
//  * Entry: unsigned num < 2 (CMP/CHECK at 0052853a-41) or width == 0 ->
//    return. r = base + (num-1)*w. Pending-partition pairs live in the
//    0x100-byte frame between two cursors growing toward each other:
//    A ([E-0xfc]) starts at E-0xf0 going up and holds the RIGHT pointers,
//    B ([E-0xf8]) starts at E-0x78 going up and holds the LEFT pointers;
//    cnt at [E-0xf4] = 0 initially, max 30 each (no overflow check in the
//    original: the quicksort never needs more than 30 pending halves for a
//    32-bit address space).
//  * Loop head 00528584: n = (r-l)/w + 1 (unsigned DIV); n <= 8 ->
//    CALL _shortsort(l, r, w, cmp) (0052859d) then POP.
//  * Else (005285e8): mid = l + ((n-1)>>1)*w; swapmem(l, mid, w);
//    c = l (pivot VALUE now at l, tracked by POINTER); r += w (j pre-decrements).
//    5fe: c += w; if (c > u) fall to 618; if (cmp(c,l) <= 0) loop 5fe.
//    618: r -= w; if (r <= l) fall to 62e; if (cmp(r,l) >= 0) loop 618.
//    62e: r >= c -> swapmem(r,c,w), goto 5fe.
//         r <  c -> crossed: swapmem(r,l,w) (pivot lands at r);
//         branch test (0052864d-57): (int)(r-l)-1 < (int)(u-c)  (JL signed).
//         FALSE (00528659): if (l+w < r) push (l, r-w); if (c >= u) POP else
//           loop with l = c, r = u. TRUE (00528698): if (c < u) push (c, u);
//           if (l+w >= r) POP else loop with r = r-w (u updated with it).
//  * POP (005285a5): cnt--; < 0 -> return; l = [B cursor slot],
//    u = r = [A cursor slot].
//  * _shortsort 005286e0 (hi <= lo -> return): selection sort that scans the
//    MAX over [v .. hi] with STRICTLY-greater replacement (00528715 JLE keeps
//    the EARLIER candidate on ties), swaps it into hi, hi -= w, repeats
//    while hi > v (v never advances: EBX reloaded from the arg1 slot at
//    005286fe; inner scan starts at v+w with `<= hi` bound at 00528706/
//    0052871d). Swap even when max == hi (swapmem self-checks a==b).
//  * swapmem 00528740(a, b, size): return when a == b or size == 0, else a
//    byte-by-byte EXCHANGE loop (0052875c-67) - NOT a 3-way rotate.
// The C below mirrors this control flow statement by statement; pointer
// comparisons use `<` (MSVC6 emits signed Jcc for pointer diffs, identical
// for the game's arrays under 2 GB).
// ---------------------------------------------------------------------------

typedef int (__cdecl *crt_qsort_cmp_t)(const void *, const void *);

// 0x00528740: byte exchange; no-op when the two pointers are equal or the
// size is 0 (both TEST/JZ checks in the asm).
static void crt_swapmem(unsigned char *a, unsigned char *b, size_t n)
{
    if (a == b || n == 0)
        return;
    do {
        unsigned char t = *a;
        *a++ = *b;
        *b++ = t;
    } while (--n);
}

// 0x005286e0 _shortsort: selection sort of the inclusive range [lo .. hi],
// element size w; ties keep the earliest candidate (strict > at 00528715).
static void crt_qsort_shortsort(unsigned char *lo, unsigned char *hi,
                                size_t w, crt_qsort_cmp_t cmp)
{
    if (hi <= lo)                     // 005286ea-ec JBE return
        return;
    for (;;) {
        unsigned char *v = lo;        // 005286fe reloads EBX from the slot
        unsigned char *mx = v;        // EBX starts at v
        for (unsigned char *p = v + w; p <= hi; p += w)  // 00528702-706/71b-71d <= hi
            if (cmp(p, mx) > 0)       // 00528713-17 JLE keeps the earlier one
                mx = p;
        crt_swapmem(mx, hi, w);       // 0052871f-22 (also when mx == hi: no-op)
        hi -= w;                      // 0052872b
        if (!(hi > lo))               // 00528730-32 JA loop
            break;
    }
}

extern "C" void crt_qsort(void *base, size_t num, size_t width,
                          crt_qsort_cmp_t cmp)
{
#ifdef STRAT_STANDALONE
    // M127d-7: row 0x00528530 "qsort" NEEDS_REIMPL (docs/crt_calls.md line 141):
    // UCRT qsort is a different algorithm, so the tie/equal-key ORDER would
    // drift - standalone keeps the hand-written MSVC 6 _quicksort body below
    // (pointer-pivot Hoare + selection sort for n <= 8 with the EARLIER max on
    // ties) and names no 1998 address.
#else
    if (g_crt_lib_live) {
        RE_FUNC(void (__cdecl *)(void *, size_t, size_t, crt_qsort_cmp_t), 0x00528530)(base, num, width, cmp);
        return;
    }
#endif
    if (num < 2 || width == 0)        // 0052853a-41 / 0052854e-50
        return;
    unsigned char *l = (unsigned char *)base;
    unsigned char *r = l + (num - 1) * width;
    unsigned char *stkA[30];          // cursor A: RIGHT halves  (E-0xfc / E-0xf0)
    unsigned char *stkB[30];          // cursor B: LEFT  halves   (E-0xf8 / E-0x78)
    int cnt = 0;

    for (;;) {
        unsigned char *u = r;         // [E-0x100] init at 00528578
        for (;;) {
            size_t nb = (size_t)(r - l);
            size_t n = nb / width + 1;            // 00528584-8c
            if (n <= 8) {                         // 0052858d-90 JA -> partition
                crt_qsort_shortsort(l, r, width, cmp);
                break;                            // POP
            }
            u = r;
            {
                unsigned char *mid = l + (n >> 1) * width;          // 0052858c INC EAX + 005285e8 SHR EAX,1
                crt_swapmem(l, mid, width);       // 005285f2
            }
            unsigned char *c = l;                 // pivot pointer (EBP) 005285fa
            r += width;                           // 005285fc
            for (;;) {
                c += width;                       // 5fe
                if (c > u)                        // 00528604 JA -> 618
                    goto down;
                if (cmp(c, l) <= 0)               // 00528616 JLE -> 5fe
                    continue;
            down:
                r -= width;                       // 618
                if (r <= l)                       // 0052861c JBE -> 62e
                    goto crossed_test;
                if (cmp(r, l) >= 0)               // 0052862c JGE -> 618
                    goto down;
            crossed_test:
                if (r >= c) {                     // 0052862e-32
                    crt_swapmem(r, c, width);     // 00528635
                    continue;                     // 0052863d -> 5fe
                }
                // 0052863f-40: pivot value moves from l to r
                crt_swapmem(r, l, width);
                break;
            }
            // branch test 00528645-57 (JL is SIGNED on the byte counts)
            if ((long)(r - l) - 1 < (long)(u - c)) {
                if (c < u) { stkB[cnt] = c; stkA[cnt] = u; cnt++; }  // 698-6bb
                if (l + width >= r)
                    break;                        // POP
                r -= width;                       // 6ca (u follows via [E-0x100])
                continue;                         // 005286d0 loop on left part
            }
            if (l + width < r) { stkB[cnt] = l; stkA[cnt] = r - width; cnt++; } // 659-681
            if (c >= u)
                break;                            // 687 POP
            l = c; r = u;                         // 68d-693 loop on right part
            continue;
        }
        // POP (005285a5): one more pending pair?
        if (--cnt < 0)
            return;
        l = stkB[cnt];
        u = stkA[cnt];
        r = u;
        // note: after POP the outer for(;;) recomputes and enters the inner
        // loop again - u is only read on the partition path, which always
        // re-assigns u = r before using it, so keeping it live matches the
        // [E-0x100] slot faithfully.
    }
}

// ---------------------------------------------------------------------------
// M124h: startup / process-exit / SEH-support entries (asm read this session).
//
// atexit 0x005284d0 (size 21, asm 005284d0..005284e4): __cdecl, one argument
// (the handler pointer), bare RET - callers do PUSH handler / CALL 0x005284d0
// / ADD ESP,4 (e.g. the site at 0x004728d3, world.cpp:3000 Strat_atexit;
// 20 direct game callers, 40 sites per docs/crt_calls.md:140). Body:
//   MOV EAX,[E+4] ; PUSH EAX ; CALL 0x00528440 (_onexit) ; ADD ESP,4 ;
//   NEG EAX ; SBB EAX,EAX ; NEG EAX ; DEC EAX ; RET
// (005284d0-005284e4). NEG sets CF only when its source is non-zero, so the
// chain is "result = onexit-success ? 0 : -1": non-NULL from _onexit ->
// SBB -> -1 -> NEG -> 1 -> DEC -> 0; NULL -> 0 -> DEC -> -1. That is the VC6
// atexit contract (0 = OK, -1 = no room), not the host's (0 vs EINVAL).
// _onexit 0x00528440 itself has no game-reached row (docs/crt_calls.md:139:
// 0 game call sites; it is only atexit's callee), so no table row is added:
// the standalone build gets the handler list from the host CRT.
// ---------------------------------------------------------------------------
extern "C" int crt_atexit(void (*fn)(void))
{
#ifdef STRAT_STANDALONE
    // M127d-7: row 0x005284d0 "atexit" MODERN_CRT_EQUIVALENT (docs/crt_calls.md
    // line 140): _onexit plus the NEG/SBB/NEG/DEC chain = the VC6 return
    // contract (0 = OK, -1 = no room); the host atexit keeps that mapped. The
    // standalone exe gets the handler list from the MinGW CRT startup, so this
    // side is the host call directly and names no 1998 address.
    return atexit(fn) == 0 ? 0 : -1; // 005284d0-005284e4: 0 on success, -1 on failure
#else
    if (g_crt_lib_live)
        return RE_FUNC(int (__cdecl *)(void (*)(void)), 0x005284d0)(fn);
    return atexit(fn) == 0 ? 0 : -1; // 005284d0-005284e4: 0 on success, -1 on failure
#endif
}

// exit 0x00529390 (size 18, asm 00529390..005293a1): __cdecl, one argument
// (the exit status), bare RET - the RET at 005293a1 is unreachable because the
// callee terminates the process. Body:
//   MOV EAX,[E+4] ; PUSH 0 ; PUSH 0 ; PUSH EAX ; CALL 0x005293d0 ;
//   ADD ESP,0xc ; RET
// i.e. the VC6 exit() front-end over the internal doexit(status, 0, 0) at
// 0x005293d0 (doexit: run the atexit handlers LIFO, flush/close the streams,
// then ExitProcess). Callers (fnctx): game code ONCE, at 0x004dc787 in
// LZH_FatalError (0x004dc750) (docs/re_notes_archive/sessions_001_050.md:1142 - "must never
// run in a healthy game", the R15 coverage MUST==0 rule), and twice from the
// CRT startup entry 0x0052a760 (0x0052a812, 0x0052a8b6).
// MODERN passthrough: the host exit() has the same observable contract (LIFO
// atexit handlers, stdio flush, process exit code = status) and never returns.
// A unit test cannot cover it: calling it ends the test process, so the check
// here is only that the table row points at this function.
extern "C" void crt_exit(int32_t status)
{
#ifdef STRAT_STANDALONE
    // M127d-7: row 0x00529390 "exit" MODERN_CRT_EQUIVALENT (docs/crt_calls.md
    // line 167): front end over doexit(status, 0, 0) = atexit handlers LIFO,
    // flush/close the streams, ExitProcess - the MinGW CRT exit() has that same
    // observable contract. Standalone calls it directly and names no 1998
    // address; the handler list is the one crt_atexit above registers.
    exit((int)status); // 00529399: doexit(status, 0, 0) -> ExitProcess
#else
    if (g_crt_lib_live) {
        RE_FUNC(void (__cdecl *)(int32_t), 0x00529390)(status);
        return;
    }
    exit((int)status); // 00529399: doexit(status, 0, 0) -> ExitProcess
#endif
}

// crt_chkstk 0x00528d40 (size 47, asm 00528d40..0x00528d6e, read this session) -
// the MSVC6 _alloca_probe that the VC6 compiler emits as
// `MOV EAX,<frame bytes> / CALL 0x00528d40` at the entry of every function with
// a local frame of one page or more (docs/crt_calls.md:155: 8 game call sites,
// e.g. 0x0042a615/0x0042a7c5/0x00436535, and menu.cpp:5657 records the
// `MOV EAX,0x3748` + CALL bytes as the sig prefix; the CRT itself probes
// through it once at 0x00536c45). No stack arguments, bare RET at 00528d6e, so
// the ABI is exactly "EAX in / EAX,ECX scratch, everything else preserved".
// Original body (all 18 instructions seen in the dump):
//   PUSH ECX ; CMP EAX,0x1000 ; LEA ECX,[ESP+0x8] ; JC skip
//   loop:  SUB ECX,0x1000 ; SUB EAX,0x1000 ; TEST [ECX],EAX ;
//          CMP EAX,0x1000 ; JNC loop            (00528d4c-00528d5e)
//   skip:  SUB ECX,EAX ; MOV EAX,ESP ; TEST [ECX],EAX ; MOV ESP,ECX ;
//          MOV ECX,[EAX] ; MOV EAX,[EAX+4] ; PUSH EAX ; RET   (00528d60-00528d6e)
// With ESP = E at entry ([E] = return address): after PUSH ECX the saved ECX is
// at [E-4] and ECX = E+4; the loop touches one dword in every 0x1000-byte page
// below the caller's argument area, the last TEST touches the lowest one, then
// ESP = E+4-total. [EAX] (= E-4) gives back the saved ECX and [EAX+4] (= E) the
// return address, which is re-PUSHed so RET lands on it: on return
// ESP = E+4-bytes, i.e. the frame is allocated and ECX is as it was.
// The contract is pure CPU/stack bookkeeping - a C body cannot lower the
// CALLER's ESP - so the reimplementation is a naked function that re-derives
// those 18 instructions (AT&T form). Nothing is invented: every instruction and
// both branch directions come from the bytes above.
extern "C" __attribute__((naked)) void crt_chkstk(void)
{
    __asm__ __volatile__(
        "push   %%ecx\n\t"              /* 00528d40 */
        "cmp    $0x1000,%%eax\n\t"      /* 00528d41 */
        "lea    0x8(%%esp),%%ecx\n\t"   /* 00528d46: ECX = E+4 */
        "jc     1f\n\t"                 /* 00528d4a: EAX < 0x1000 -> skip the loop */
        "2:\n\t"                        /* 00528d4c */
        "sub    $0x1000,%%ecx\n\t"      /* 00528d4c */
        "sub    $0x1000,%%eax\n\t"      /* 00528d52 */
        "test   %%eax,(%%ecx)\n\t"      /* 00528d57: touch that page */
        "cmp    $0x1000,%%eax\n\t"      /* 00528d59 */
        "jnc    2b\n\t"                 /* 00528d5e: loop while EAX >= 0x1000 */
        "1:\n\t"                        /* 00528d60 */
        "sub    %%eax,%%ecx\n\t"        /* 00528d60: last partial page */
        "mov    %%esp,%%eax\n\t"        /* 00528d62 */
        "test   %%eax,(%%ecx)\n\t"      /* 00528d64 */
        "mov    %%ecx,%%esp\n\t"        /* 00528d66: allocate the frame */
        "mov    (%%eax),%%ecx\n\t"      /* 00528d68: restore the caller's ECX */
        "mov    0x4(%%eax),%%eax\n\t"   /* 00528d6a: the return address */
        "push   %%eax\n\t"              /* 00528d6d */
        "ret\n\t"                       /* 00528d6e */
        : : : "cc"
    );
}

// _beginthread 0x005287c0 (size 128, asm 005287c0..0x0052883f, read this
// session): __cdecl, three stack arguments, bare RET - the caller pops
// (msound.h:464 notes ADD ESP,0xc right after the site at 0x0051f284).
// arg1 (E+0x4) = the start routine -> stored at [rec+0x48], arg2 (E+0x8) = the
// dwStackSize, arg3 (E+0xc) = the thread argument -> [rec+0x4c]:
//   PUSH ESI; PUSH EDI; PUSH 0x74; PUSH 1; XOR EDI,EDI; CALL 0x00523160
//   (crt_calloc(num=0x74,size=1) - the 124c arg order); ESI = rec; ADD ESP,8;
//   TEST ESI,ESI; JZ fail                                        (005287c0-d4)
//   PUSH ESI; CALL 0x0052bdd0 (crt_calls.md:234 AI name `_initptd`, NOT
//   verified this session); ADD ESP,4, then the three arguments read through
//   [ESP+0x10/0x14/0x18] = E+0x4/0x8/0xc (005287dc-e8: the PUSH+CALL shift the
//   slots, counted from entry); MOV [ESI+0x48],arg1; MOV [ESI+0x4c],arg3.
//   PUSH ESI;PUSH 4;PUSH ESI;PUSH 0x528840;PUSH arg2;PUSH EDI(0);
//   CALL [0x00600664] = CreateThread(NULL, arg2, 0x00528840, rec,
//   CREATE_SUSPENDED, lpThreadId = rec) -> the thread id lands in [rec+0];
//   EDI = handle, stored at [rec+4] (00528802-06); handle == 0 -> fail;
//   else PUSH EDI; CALL [0x00600668] = ResumeThread; CMP EAX,-1; JNZ ok
//   -> 0052883b: return the handle.                                 (005287f1-00528815)
//   fail: 00528817 CALL [0x006005ac] = GetLastError -> EDI; then (also the
//   calloc-fail path, EDI = 0) PUSH ESI; CALL 0x00523220 (crt_free);
//   ADD ESP,4; TEST EDI,EDI; JZ 00528835; else PUSH EDI; CALL 0x0052d0f0
//   (crt_calls.md:248 AI name `crt_dosmaperr` - set errno from the Win32 code;
//   NOT verified this session); 00528835 OR EAX,0xffffffff -> returns -1.
// Callers (fnctx): 0x0040ff7a (net worker 0x00413c20, net_transport.cpp:579),
// 0x004187d7, 0x0041883c, 0x004e1e47 and 0x0051f284 (msound sound init
// 0x0051ef20); they keep the RETURN VALUE as a thread handle (RE_NOTES:1131:
// stored at [obj+0x134], then SetThreadPriority) and stop the thread through
// game-level flags, never through the record.
// SHIM over the host _beginthread: same prototype, same contract (thread
// handle in, (uintptr_t)-1 on failure, the CRT's own trampoline runs the
// routine and then ends the thread). The 0x74-byte record and its +0x48/+0x4c
// slots are internal to the original create + the original trampoline
// 0x00528840 (crt_calls.md:147: no game call sites - it is only a CreateThread
// address immediate), so no game code depends on that layout.
extern "C" uintptr_t crt_beginthread(void (*start)(void *), unsigned stack_size, void *arg)
{
#ifdef STRAT_STANDALONE
    // M127d-7: row 0x005287c0 "_beginthread" NEEDS_SHIM (docs/crt_calls.md
    // line 146): the shim is a host _beginthread call by contract (same
    // prototype, handle out / (uintptr_t)-1 + errno on failure). The 0x74-byte
    // record with its +0/+4/+0x48/+0x4c slots and the trampoline 0x00528840
    // are internal to the original CreateThread pair - no game code reads them.
    // Standalone calls the host directly and names no 1998 address.
    return _beginthread(start, stack_size, arg);
#else
    if (g_crt_lib_live)
        return RE_FUNC(uintptr_t (__cdecl *)(void (*)(void *), unsigned, void *), 0x005287c0)(start, stack_size, arg);
    return _beginthread(start, stack_size, arg);
#endif
}

// ---------------------------------------------------------------------------
// The table. One row per game-reached library function:
//     X(va, name, cls, convention, impl)
// Since M124c the impl column holds real functions, and a function-to-void*
// cast is NOT a constant expression in C++17, so the rows are instantiated
// twice:
//   * g_crt_compat_vas[] - constexpr uint32_t array feeding the
//     static_assert() tripwires at the bottom of this file (they only need the
//     VAs; a bad row must still fail the build, not the game);
//   * g_crt_compat[]     - the CrtCompatEntry table the standalone build reads;
//     plain `const`, its target slots are link-time relocations.
// crt_compat_lookup()'s binary search relies on ascending va order; the
// static_assert over g_crt_compat_vas enforces order AND range membership, and
// the count equality below keeps the two instantiations in step.
//
// WARNING for the 124d..124h sessions: inside this macro EVERY line must end
// with a backslash and NO line may carry a // comment (line splicing happens
// before comment removal: a // comment eats the macro body to the next
// newline). Use /* ... */ only, on one line.
// ---------------------------------------------------------------------------
#define CRT_COMPAT_ROWS(X) \
    /* ---- SmartHeap range 0x005230f0..0x00527de0: heap entry points, M124c DONE (session 206) ---- */ \
    X(0x005230f0, "crt_malloc",       CRT_CLS_SHIM, "__cdecl, RET 0", crt_malloc) \
    X(0x00523160, "crt_calloc",       CRT_CLS_SHIM, "__cdecl, RET 0", crt_calloc) \
    X(0x005231c0, "crt_realloc",      CRT_CLS_SHIM, "__cdecl, RET 0", crt_realloc) \
    X(0x00523220, "crt_free",         CRT_CLS_SHIM, "__cdecl, RET 0", crt_free) \
    X(0x00523420, "crt_operator_new", CRT_CLS_SHIM, "__cdecl, RET 0", crt_operator_new) \
    /* ---- CRT range 0x00527e80..0x00537720: M124d strings/memory DONE (session 207), M124e stdio/files DONE (session 208), M124f math/FPU DONE (session 209), M124g rand/qsort/strtok/time, M124h startup/SEH ---- */ \
    X(0x00527ee0, "crt_memmove",      CRT_CLS_MODERN, "__cdecl, RET 0", crt_memmove) \
    X(0x00528220, "crt_strncpy",      CRT_CLS_MODERN, "__cdecl, RET 0", crt_strncpy) \
    X(0x00528320, "sprintf",          CRT_CLS_MODERN, "cdecl variadic, RET 0 (caller pops)", crt_sprintf) \
    X(0x00528390, "srand",            CRT_CLS_REIMPL, "__cdecl, RET 0", crt_srand) \
    X(0x005283a0, "rand",             CRT_CLS_REIMPL, "__cdecl, RET 0", crt_rand) \
    X(0x005283d0, "_ftol",            CRT_CLS_REIMPL, "naked, ST(0) in, EDX:EAX out, RET 0", crt_ftol) \
    X(0x0052840a, "_CIfmod",          CRT_CLS_REIMPL, "naked, ST(0)/ST(1) in/out, RET 0", crt_CIfmod) \
    X(0x005284d0, "atexit",           CRT_CLS_MODERN, "cdecl, RET 0", crt_atexit) \
    X(0x00528530, "qsort",            CRT_CLS_REIMPL, "__cdecl, RET 0", crt_qsort) \
    X(0x00528780, "crt_unlink",       CRT_CLS_MODERN, "__cdecl, RET 0", crt_unlink) \
    X(0x005287b0, "crt_remove",       CRT_CLS_MODERN, "__cdecl, RET 0", crt_remove) \
    X(0x005287c0, "_beginthread",     CRT_CLS_SHIM,   "__cdecl, RET 0", crt_beginthread) \
    X(0x00528940, "strtok",           CRT_CLS_REIMPL, "__cdecl, RET 0", crt_strtok) \
    X(0x00528a30, "time",             CRT_CLS_SHIM,   "__cdecl, RET 0", crt_time) \
    X(0x00528b60, "_getcwd",          CRT_CLS_MODERN, "__cdecl, RET 0", crt_getcwd) \
    X(0x00528b90, "_getdcwd",         CRT_CLS_MODERN, "__cdecl, RET 0", crt_getdcwd) \
    X(0x00528d40, "crt_chkstk",       CRT_CLS_REIMPL, "register (EAX=bytes), RET 0", crt_chkstk) \
    X(0x00528d70, "sscanf",           CRT_CLS_MODERN, "__cdecl variadic, RET 0", crt_sscanf) \
    X(0x00528e60, "crt_atoi",         CRT_CLS_REIMPL, "__cdecl, RET 0", crt_atoi) \
    X(0x00528e70, "floor",            CRT_CLS_MODERN, "__cdecl, RET 0", crt_floor) \
    X(0x00528f70, "_splitpath",       CRT_CLS_REIMPL, "__cdecl, RET 0 (caller ADD ESP,0x14)", crt_splitpath) \
    X(0x005290f0, "_makepath",        CRT_CLS_REIMPL, "__cdecl, RET 0 (caller ADD ESP,0x14)", crt_makepath) \
    X(0x00529190, "crt_access",       CRT_CLS_MODERN, "__cdecl, RET 0", crt_access) \
    X(0x005291f0, "crt_strchr",       CRT_CLS_MODERN, "__cdecl, RET 0", crt_strchr) \
    X(0x005292b0, "vsprintf",         CRT_CLS_MODERN, "__cdecl, RET 0 (arg3 = va_list value)", crt_vsprintf) \
    X(0x00529320, "crt_strpbrk",      CRT_CLS_MODERN, "__cdecl, RET 0", crt_strpbrk) \
    X(0x00529390, "exit",             CRT_CLS_MODERN, "__cdecl, RET 0", crt_exit) \
    X(0x005294d0, "crt_vfprintf",     CRT_CLS_MODERN, "__cdecl, RET 0", crt_vfprintf) \
    X(0x00529580, "fputc",            CRT_CLS_MODERN, "__cdecl, RET 0", crt_fputc) \
    X(0x00529680, "fread",            CRT_CLS_MODERN, "__cdecl, RET 0", crt_fread) \
    X(0x00529800, "fseek",            CRT_CLS_MODERN, "__cdecl, RET 0", crt_fseek) \
    X(0x005298e0, "fclose",           CRT_CLS_MODERN, "__cdecl, RET 0", crt_fclose) \
    X(0x00529990, "crt_strstr",       CRT_CLS_MODERN, "__cdecl, RET 0", crt_strstr) \
    X(0x00529a10, "ftell",            CRT_CLS_MODERN, "__cdecl, RET 0", crt_ftell) \
    X(0x00529bf0, "crt_findfirst",    CRT_CLS_REIMPL, "__cdecl, RET 0", crt_findfirst) \
    X(0x00529d20, "crt_findnext",     CRT_CLS_REIMPL, "__cdecl, RET 0", crt_findnext) \
    X(0x00529e40, "crt_findclose",    CRT_CLS_SHIM,   "__cdecl, RET 0", crt_findclose) \
    X(0x00529f40, "fopen",            CRT_CLS_MODERN, "__cdecl, RET 0", crt_fopen) \
    X(0x00529f60, "getenv",           CRT_CLS_MODERN, "__cdecl, RET 0", crt_getenv) \
    X(0x0052a020, "clock",            CRT_CLS_MODERN, "__cdecl, RET 0", crt_clock) \
    X(0x0052a080, "crt_rmdir",        CRT_CLS_MODERN, "__cdecl, RET 0", crt_rmdir) \
    X(0x0052a0b0, "crt_mkdir",        CRT_CLS_MODERN, "__cdecl, RET 0", crt_mkdir) \
    X(0x0052a0e0, "crt_strlwr",       CRT_CLS_REIMPL, "__cdecl, RET 0", crt_strlwr) \
    X(0x0052a260, "crt_strrchr",      CRT_CLS_MODERN, "__cdecl, RET 0", crt_strrchr) \
    X(0x0052a290, "crt_getdrive",     CRT_CLS_MODERN, "__cdecl, RET 0", crt_getdrive) \
    X(0x0052a2e0, "crt_toupper",      CRT_CLS_REIMPL, "__cdecl, RET 0", crt_toupper) \
    X(0x0052a470, "crt_stricmp",      CRT_CLS_REIMPL, "__cdecl, RET 0", crt_stricmp) \
    X(0x0052a540, "_CIpow",           CRT_CLS_REIMPL, "naked, ST(0)/ST(1) in/out, RET 0", crt_CIpow) \
    X(0x0052fab0, "fflush",           CRT_CLS_MODERN, "__cdecl, RET 0", crt_fflush) \
    X(0x00535db0, "crt_strncmp",      CRT_CLS_SHIM,   "__cdecl, RET 0", crt_strncmp) \
    X(0x00536e60, "crt_strdup",       CRT_CLS_SHIM,   "__cdecl, RET 0", crt_strdup) \
    X(0x005373c0, "crt_itoa",         CRT_CLS_REIMPL, "__cdecl, RET 0", crt_itoa) \
    X(0x00537470, "crt_strnicmp",     CRT_CLS_SHIM,   "__cdecl, RET 0", crt_strnicmp) \
    /* ---- CRT range 0x0053ab30..0x0053ab90 ---- */ \
    X(0x0053ab30, "printf",           CRT_CLS_MODERN, "__cdecl variadic, RET 0 (caller pops)", crt_printf) \
    X(0x0053ab90, "crt_fprintf",      CRT_CLS_SHIM,   "__cdecl variadic, RET 0 (caller pops)", crt_fprintf)

static constexpr uint32_t g_crt_compat_vas[] = {
#define X(va_, name_, cls_, conv_, impl_) (uint32_t)(va_),
    CRT_COMPAT_ROWS(X)
#undef X
};

static const CrtCompatEntry g_crt_compat[] = {
#define X(va_, name_, cls_, conv_, impl_) { (uint32_t)(va_), (name_), (cls_), (conv_), (const void *)(impl_) },
    CRT_COMPAT_ROWS(X)
#undef X
};

#define CRT_COMPAT_COUNT (sizeof(g_crt_compat) / sizeof(g_crt_compat[0]))
static_assert(sizeof(g_crt_compat_vas) / sizeof(g_crt_compat_vas[0]) == CRT_COMPAT_COUNT,
              "CRT_COMPAT_ROWS instantiated twice must yield the same number of rows");

extern "C" const CrtCompatEntry *crt_compat_table(size_t *out_count)
{
    if (out_count)
        *out_count = CRT_COMPAT_COUNT;
    return g_crt_compat;
}

extern "C" const CrtCompatEntry *crt_compat_lookup(uint32_t va)
{
    // g_crt_compat is sorted by va; the static_assert(check()) at the bottom of this file
    // enforces ascending order and range membership at compile time, so the binary search
    // here cannot be invalidated by a later merge.
    size_t lo = 0, hi = CRT_COMPAT_COUNT;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (g_crt_compat[mid].va == va)
            return &g_crt_compat[mid];
        if (g_crt_compat[mid].va < va)
            lo = mid + 1;
        else
            hi = mid;
    }
    return 0;
}

extern "C" const void *crt_compat_target(uint32_t va)
{
    const CrtCompatEntry *e = crt_compat_lookup(va);
    return e ? e->target : 0;
}

// Compile-time tripwire: every va must be inside one of the three library ranges, and the
// table must be strictly ascending. A bad row fails the build, not the game.
static_assert(CRT_COMPAT_COUNT == 60, "M124a reports 60 game-reached library functions");
static constexpr uint32_t kRanges[3][2] = {
    { 0x005230f0u, 0x00527de0u },  // SmartHeap 3.x
    { 0x00527e80u, 0x00537720u },  // MSVC 6 LIBCMT (main)
    { 0x0053ab30u, 0x0053ab90u },  // MSVC 6 LIBCMT (tail: _fwprintf block)
};
namespace crt_compat_check_sorted_ns {
constexpr bool in_range(uint32_t v) {
    for (int i = 0; i < 3; ++i)
        if (v >= kRanges[i][0] && v <= kRanges[i][1])
            return true;
    return false;
}
constexpr bool check() {
    for (size_t i = 0; i < sizeof(g_crt_compat_vas) / sizeof(g_crt_compat_vas[0]); ++i) {
        if (!in_range(g_crt_compat_vas[i]))
            return false;
        if (i && g_crt_compat_vas[i - 1] >= g_crt_compat_vas[i])
            return false;
    }
    return true;
}
static_assert(check(), "crt_compat table: va out of a library range, or not sorted ascending");
}

// ---------------------------------------------------------------------------
// 128-fix-13a (session 327): 0x00528770 = the MSVC6 `__purecall` thunk:
//   PUSH 0x19; CALL 0x0052a910; ADD ESP,4; RET   (asm.py dump THIS session,
//   00528770..0052877a whole; Ghidra names 0x0052a910 __amsg_exit: its read
//   body ends PUSH 0xff; CALL [0x0056ffcc] -> process exit code 0xFF).
// Slots: +0x04 HandlePacket of the ABSTRACT handler base vftable 0x0053b120
// and entry 1 of 0x0053b5d8 - patched into .o_rdata ONLY in the standalone
// exe by Strat_ApplyExtraVtableFixups (src/core/standalone_init.cpp); the
// proxy build keeps the original thunk and registers nothing here.
// Rebuild: log + ExitProcess(0xFF). Like the original the thunk never returns
// (amsg_exit exits); a "pure virtual" call is a code bug, never a game path.
// ---------------------------------------------------------------------------
#ifdef STRAT_STANDALONE
extern "C" void CrtPurecall_00528770(void)
{
    re_log("crt: pure virtual call (0x00528770, __amsg_exit msg 0x19)");
    ExitProcess(0xFF);                               // 0x0052a92b PUSH 0xff / CALL [0x0056ffcc]
}

// ---------------------------------------------------------------------------
// 128-fix-13d (session 339): the fptr_0054121c CRT C-initializer list
// (slots 0x0054121c/0x00541220/0x00541224, gen_data --list-code-ptrs THIS
// session). The three 1998 SmartHeap/CRT initializers, asm read THIS session:
//   0x005284f0: PUSH 0x80; CALL 0x005230f0 (malloc) -> [0x005ff568], OOM path
//     PUSH 0x18 / CALL 0x0052a910 (__amsg_exit), [EAX]=0, [0x005ff564]=[0x005ff568], RET;
//   0x005295a0: handle-table sizing ([0x005ff560] -> >=0x14/0x200), CALL
//     0x00523160 twice + 0x0052a910 on OOM, then two fill loops over the
//     table at [0x005fe548] (and the free-list array at 0x0056fd40..0x0056ffc0);
//   0x0052a070: PUSH 0x005f0168; CALL 0x00530850; RET (one CRT object hook).
// In the standalone exe the CRT/heap init runs through MINGW startup (M124h);
// nothing walks this list, so these VAs must not stay raw (they would land in
// zeroed .o_resv). Like CrtPurecall_00528770: a loud stub - re_log + exit -
// wired into the slots by Strat_ApplyExtraVtableFixups. The proxy build keeps
// the original CRT startup and registers nothing here.
// ---------------------------------------------------------------------------
extern "C" void CrtInitSmartHeapCtlBlock_005284f0(void)
{
    re_log("crt: SmartHeap ctl-block initializer ran (0x005284f0) - "
           "standalone uses MinGW CRT startup, this slot must stay dead");
    ExitProcess(0xFF);
}
extern "C" void CrtInitSmartHeapHandleTable_005295a0(void)
{
    re_log("crt: SmartHeap handle-table initializer ran (0x005295a0) - "
           "standalone uses MinGW CRT startup, this slot must stay dead");
    ExitProcess(0xFF);
}
extern "C" void CrtInitObjectHook_0052a070(void)
{
    re_log("crt: CRT object-hook initializer ran (0x0052a070, CALL 0x00530850) - "
           "standalone uses MinGW CRT startup, this slot must stay dead");
    ExitProcess(0xFF);
}
#endif // STRAT_STANDALONE
