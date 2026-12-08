// src/core/crt_compat.h - M124b: CRT / SmartHeap replacement skeleton (Phase 3, TASKS.md M124).
//
// strat.exe statically links MicroQuill SmartHeap 3.x (0x005230f0..0x00527de0) and the
// MSVC 6 LIBCMT CRT (0x00527e80..0x00537720 and 0x0053ab30..0x0053ab90); 124a inventoried
// every call into them (docs/crt_calls.md). The standalone exe (M127) contains none of that
// machine code, so each library function the game actually calls needs a replacement C
// implementation ("compat function"). This header declares the VA -> compat-function table
// that resolves them; M124c..M124h fill in the `target` pointers one area at a time.
//
// Since M124i this file is the bridge: the game-reached entries declared below are what
// every rebuilt function in src/ calls INSTEAD of RE_FUNC() into the library ranges
// (the TASKS 124i gate `python tools/scripts/crt_calls.py --check` fails if any other
// file under src/ names a library VA). In the proxy build the original library code is
// live in the image: DllMain (loader/dinput_proxy.cpp) calls crt_compat_set_lib_live(1)
// and each game-reached entry then forwards to its ORIGINAL SmartHeap/CRT body, so the
// game's own heap, stdio/_iob state, [ptd] rand seed, MSVC6 printf output and CRT
// atexit/exit path keep byte-identical behaviour. unit_tests.exe and the M127 standalone
// build never set the flag and run the host compat bodies. Nothing here registers a
// hook (no RE_REPLACE lines) and nothing has static-init side effects.
#pragma once

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

// The four classification words used by the CRT packets (decomp/aistudio_chunks/
// CRT_WITH_AISTUDIO.txt): how a compat function must relate to the modern MinGW/UCRT one.
#define CRT_CLS_MODERN "MODERN_CRT_EQUIVALENT" // call the modern function as-is
#define CRT_CLS_SHIM   "NEEDS_SHIM"           // thin wrapper (signature/semantics differ)
#define CRT_CLS_REIMPL "NEEDS_REIMPL"         // bit-exact re-implementation required
#define CRT_CLS_UNUSED "UNUSED"               // game code never calls it once library code is dropped

typedef struct CrtCompatEntry {
    uint32_t    va;          // original library function start in strat.exe (docs/crt_calls.md, M124a)
    const char *name;        // label from docs/crt_calls.md ("AI name" column - UNVERIFIED until
                             // M124c-124h confirm it in asm; the final identifier follows the
                             // project naming rule crt_<c_name> / sh_<SmartHeapName>)
    const char *cls;         // one of CRT_CLS_* above (AI Studio classification - UNVERIFIED)
    const char *convention;  // convention / RET n as inventoried in docs/crt_calls.md (UNVERIFIED;
                             // re-verify against decomp/strat_all.asm before writing any target)
    const void  *target;     // the compat function, NULL until M124c-124h implement this row
} CrtCompatEntry;

// Table rows are written ONCE in crt_compat.cpp as X(va, name, cls, convention, impl)
// inside the CRT_COMPAT_ROWS(X) list, and instantiated twice there (constexpr VA array for
// the static_assert tripwires + this-entry table): since M124c the impl column holds real
// function addresses and a function-to-void* cast is not a constant expression in C++17,
// so the entry table cannot itself be constexpr. Until a row gets its implementation the
// impl is NULL; name/convention come from the 124a inventory until the owning milestone
// re-derives them from decomp/strat_all.asm. EVERY line inside that macro must end with a
// backslash and must not carry a // comment (phase-2 line splicing would eat the next
// row); use one-line /* ... */ comments only.

// The table, sorted by va (binary search relies on it; check_sorted() below).
const CrtCompatEntry *crt_compat_table(size_t *out_count);
// Entry for a library VA, or NULL if the standalone build must not see this VA
// (DLL import thunks and M110/M111 game blocks in the zone are NOT here - see
// docs/crt_calls.md table 2).
const CrtCompatEntry *crt_compat_lookup(uint32_t va);
// Compat function for a library VA: the target when implemented, NULL otherwise.
// The standalone build aborts through this NULL until the owning milestone fills it in.
const void *crt_compat_target(uint32_t va);

// M124f math/FPU compat entries (asm ranges and value contracts in
// crt_compat.cpp). crt_ftol/crt_CIfmod/crt_CIpow take their arguments on the
// x87 REGISTER stack (MSVC6 compiler-helper ABI: `fld` y, `fld` x, CALL;
// result in ST(0)), so they are declared with an empty parameter list and are
// only callable through an FPU-stack wrapper (the seam in crt_compat.cpp that
// tests/unit_tests.cpp uses; M127 dispatches them for machine-code callers).
// crt_floor is ordinary cdecl (double argument on the CPU stack).
long long crt_ftol(void);
double  crt_CIfmod(void);
double  crt_CIpow(void);
double  crt_floor(double x);
// Standalone startup requirement (TASKS 124f): FLDCW 0x027f, the MSVC 6 CRT
// default (PC = 53-bit "Windows standard precision", RC = nearest, all
// exceptions masked); the binary evidence is the pow-core check at
// 0x0052a569. MinGW leaves the x87 at 0x007f (64-bit PC), so the standalone
// exe must call this once before its first game float operation. The proxy
// build never calls it (the original strat.exe set it already).
void crt_compat_init_fpu(void);

// ---------------------------------------------------------------------------
// M124i bridge entries. Signatures match the crt_compat.cpp definitions; the
// MSVC6 FILE* is opaque to game code, so stream arguments are void* (src/game
// kept void* handles; standalone passes the host FILE* through unchanged).
// ---------------------------------------------------------------------------
typedef int (__cdecl *crt_qsort_cmp_t)(const void *, const void *);
void  *crt_malloc(size_t size);            // SmartHeap 0x005230f0
void  *crt_calloc(size_t num, size_t size);// 0x00523160
void  *crt_realloc(void *ptr, size_t n);   // 0x005231c0
void   crt_free(void *ptr);                // 0x00523220 (also operator delete)
void  *crt_operator_new(size_t size);      // 0x00523420
void  *crt_memmove(void *d, const void *s, size_t n);        // 0x00527ee0
char  *crt_strncpy(char *d, const char *s, size_t n);        // 0x00528220
int    crt_sprintf(char *buf, const char *fmt, ...);         // 0x00528320
void   crt_srand(unsigned int seed);       // 0x00528390
int    crt_rand(void);                     // 0x005283a0
unsigned crt_rand_seed_peek(void);         // M129a: current [ptd+0x14] mirror, does not advance
void   crt_qsort(void *base, size_t num, size_t width, crt_qsort_cmp_t cmp); // 0x00528530
int    crt_atexit(void (*fn)(void));       // 0x005284d0
int    crt_unlink(const char *path);       // 0x00528780
int    crt_remove(const char *path);       // 0x005287b0 (this build: == unlink)
uintptr_t crt_beginthread(void (*start)(void *), unsigned stack, void *arg); // 0x005287c0
char  *crt_strtok(char *s, const char *delim);               // 0x00528940
int32_t crt_time(int32_t *t);              // 0x00528a30
char  *crt_getcwd(char *buf, int count);   // 0x00528b60
char  *crt_getdcwd(int drive, char *buf, int count);         // 0x00528b90
int    crt_sscanf(const char *in, const char *fmt, ...);     // 0x00528d70
int    crt_atoi(const char *s);            // 0x00528e60
double crt_floor(double x);                // 0x00528e70 (heightfield's "CRT_ceil" macro
                                           // names it; 124f asm shows the body is floor)
void   crt_splitpath(const char *path, char *drv, char *dir, char *name, char *ext); // 0x00528f70
void   crt_makepath(char *out, const char *drv, const char *dir, const char *name, const char *ext); // 0x005290f0
int    crt_access(const char *path, int mode);               // 0x00529190
char  *crt_strchr(const char *s, int c);   // 0x005291f0
int    crt_vsprintf(char *buffer, const char *fmt, void *argptr); // 0x005292b0
char  *crt_strpbrk(const char *s, const char *set);          // 0x00529320
void   crt_exit(int32_t status);           // 0x00529390
int    crt_vfprintf(void *stream, const char *fmt, void *argptr); // 0x005294d0
int    crt_fputc(int ch, void *stream);    // 0x00529580
size_t crt_fread(void *p, size_t sz, size_t n, void *stream);// 0x00529680
int    crt_fseek(void *stream, long off, int origin);        // 0x00529800
int    crt_fclose(void *stream);           // 0x005298e0
char  *crt_strstr(const char *hay, const char *needle);      // 0x00529990
long   crt_ftell(void *stream);            // 0x00529a10
int    crt_findfirst(const char *spec, void *finddata);      // 0x00529bf0
int    crt_findnext(int handle, void *finddata);             // 0x00529d20
int    crt_findclose(int handle);          // 0x00529e40
void  *crt_fopen(const char *path, const char *mode);        // 0x00529f40 (opaque FILE*)
int32_t crt_clock(void);                   // 0x0052a020
// 140l-8: when non-NULL, crt_clock returns this instead (set only by the headless
// harness, src/debug/headless_sim.cpp, to its virtual time; NULL in normal play).
extern int32_t (*g_crt_clock_override)(void);
int    crt_rmdir(const char *path);        // 0x0052a080
int    crt_mkdir(const char *path);        // 0x0052a0b0
char  *crt_strlwr(char *s);                // 0x0052a0e0
char  *crt_strrchr(const char *s, int c);  // 0x0052a260
int    crt_getdrive(void);                 // 0x0052a290
int    crt_toupper(int c);                 // 0x0052a2e0
int    crt_stricmp(const char *a, const char *b);            // 0x0052a470 only -1/0/+1
int    crt_fflush(void *stream);           // 0x0052fab0
int    crt_strncmp(const char *a, const char *b, size_t n);  // 0x00535db0 only -1/0/+1
char  *crt_strdup(const char *s);          // 0x00536e60
char  *crt_itoa(int val, char *buf, int radix);              // 0x005373c0
int    crt_strnicmp(const char *a, const char *b, size_t n); // 0x00537470
int    crt_printf(const char *fmt, ...);   // 0x0053ab30
int    crt_fprintf(void *stream, const char *fmt, ...);      // 0x0053ab90
// Bridge flag control: called from DllMain only (see crt_compat.cpp).
void   crt_compat_set_lib_live(int on);

#ifdef __cplusplus
}
#endif
