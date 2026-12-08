// Differential self-test runner (see selftest.h). Runs inside strat.exe instead of the game when
// STRAT_RE_SELFTEST is set: original vs rebuilt function, same inputs, everything compared.
#include "selftest.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static re_selftest *g_tests = 0;

void re_selftest_register(re_selftest *t)
{
    t->next = g_tests;
    g_tests = t;
}

// ---------------------------------------------------------------------------------------------
// State. Everything the runner needs after a fault lives in globals: a fault longjmps back into
// run_side(), and locals of that frame are not trusted afterwards.
// ---------------------------------------------------------------------------------------------
enum { MAX_REGIONS = 8, SLOTS = 8, RET_MAX = 512, MAX_IGNORE = 32 };
static const size_t SLOT_MAX = 1u << 20;
static const DWORD EXC_TIMEOUT = 0xE0005E1F; // our own code for "ran longer than the time limit"
static const DWORD TIMEOUT_MS = 3000;

struct Region { uint8_t *p; size_t n; char name[9]; uint8_t *pristine; uint8_t *after0; };
static Region g_reg[MAX_REGIONS];
static int g_nreg;

struct Slot { uint8_t *base; uint8_t *p[2]; size_t n[2]; uint8_t *save; };
static Slot g_slot[SLOTS];

struct SideResult {
    uint8_t ret[RET_MAX];
    size_t retn;
    int ret_overflow;
    DWORD exc, exc_addr;
    uint16_t cw;
};
static SideResult g_res[2];

// ---------------------------------------------------------------------------------------------
// The call stub (review 5.1, 5.2). st.call() jumps here instead of to the function under test.
// It keeps every register and the stack arguments as the caller set them, so it works for any
// calling convention: it takes its own return address off the stack, fills STACK_FILL bytes below
// ESP with the pattern, pushes the address of its second half as the return address and jumps to
// the function. When the function returns, ESP shows how many argument bytes it popped.
// The offsets in the asm are the offsets of Thunk's fields: keep the two in step.
// ---------------------------------------------------------------------------------------------
enum { MAX_CALLS = 8, STACK_FILL = 48 * 1024 };
struct Thunk {
    uint32_t target;  //  0  function under test
    uint32_t ret;     //  4  return address into the test body
    uint32_t eax;     //  8  scratch
    uint32_t ecx;     // 12  scratch
    uint32_t pat;     // 16  fill pattern
    uint32_t fix;     // 20  bytes the function should pop (set on the second side), or 0xffffffff
    uint32_t pre[5];  // 24  ESP (after our return address is off), EBX, ESI, EDI, EBP
    uint32_t post[5]; // 44  the same after the call
    uint32_t sw0;     // 64  x87 status word before
    uint32_t sw1;     // 68  and after
    uint32_t fl1;     // 72  EFLAGS after
    uint32_t done;    // 76  1 = the function returned (0 = it faulted or timed out)
    uint32_t pending; // 80  1 = a call was started and is not in the call log yet
};
extern "C" {
Thunk re_st_tk;
void re_st_thunk(void);
}
static_assert(offsetof(Thunk, pre) == 24 && offsetof(Thunk, post) == 44 && offsetof(Thunk, sw0) == 64 &&
              offsetof(Thunk, fl1) == 72 && offsetof(Thunk, done) == 76, "re_st_thunk uses these offsets");
static_assert(STACK_FILL == 12 * 4096, "re_st_thunk probes 12 pages and stores 12288 dwords");
__asm__(".text\n"
        ".globl _re_st_thunk\n"
        "_re_st_thunk:\n"
        "    movl %eax, _re_st_tk+8\n"
        "    popl %eax\n"
        "    movl %eax, _re_st_tk+4\n"
        "    movl %ecx, _re_st_tk+12\n"
        "    movl %esp, _re_st_tk+24\n"
        "    movl %ebx, _re_st_tk+28\n"
        "    movl %esi, _re_st_tk+32\n"
        "    movl %edi, _re_st_tk+36\n"
        "    movl %ebp, _re_st_tk+40\n"
        "    fnstsw _re_st_tk+64\n"
        "    movl %esp, %edi\n" // touch the pages top-down (stack guard page), then fill upwards
        "    movl $12, %ecx\n"
        "1:  subl $4096, %edi\n"
        "    testl %eax, (%edi)\n"
        "    loop 1b\n"
        "    movl _re_st_tk+16, %eax\n"
        "    movl $12288, %ecx\n"
        "    cld\n"
        "    rep stosl\n"
        "    movl _re_st_tk+12, %ecx\n"
        "    movl _re_st_tk+36, %edi\n"
        "    movl _re_st_tk+8, %eax\n"
        "    pushl $2f\n"
        "    jmp *_re_st_tk\n"
        "2:  movl %esp, _re_st_tk+44\n"
        "    movl %ebx, _re_st_tk+48\n"
        "    movl %esi, _re_st_tk+52\n"
        "    movl %edi, _re_st_tk+56\n"
        "    movl %ebp, _re_st_tk+60\n"
        "    fnstsw _re_st_tk+68\n"
        "    pushfl\n"
        "    popl _re_st_tk+72\n"
        "    cld\n"
        "    movl $1, _re_st_tk+76\n"
        "    movl _re_st_tk+28, %ebx\n" // the test body goes on with its own registers
        "    movl _re_st_tk+32, %esi\n"
        "    movl _re_st_tk+36, %edi\n"
        "    movl _re_st_tk+40, %ebp\n"
        "    cmpl $-1, _re_st_tk+20\n"
        "    je 3f\n"
        "    movl _re_st_tk+24, %esp\n" // second side: leave ESP where the original left it, so a
        "    addl _re_st_tk+20, %esp\n" // wrong convention is reported instead of crashing the body
        "3:  jmp *_re_st_tk+4\n");

struct CallRec {
    int32_t popped;  // argument bytes the function took off the stack
    uint8_t changed; // bit 0 EBX, 1 ESI, 2 EDI, 3 EBP: differs from before the call
    uint8_t x87;     // values the function left on the x87 stack (TOP before - TOP after, mod 8)
    uint8_t df;      // direction flag after the call
    uint8_t done;    // 0 = faulted inside the call
};
struct CallLog { int n; CallRec c[MAX_CALLS]; };
static CallLog g_calls[2];
static uint32_t g_pat;
static const uint32_t PAT_A = 0xa5a5a5a5u, PAT_B = 0x5a5a5a5au;
static struct { uintptr_t a; size_t n; } g_ign[MAX_IGNORE];
static int g_nign;

// Preserved MSVC CRT MT ranges inside strat.exe's .data/.bss (Q51).
// Verified against decomp/strat_all.asm: zero references from game code (0x00401000..0x005230ef).
//   - 0x00570008..0x0057000c: MSVC CRT __tlsindex (set once via TlsAlloc, read by _getptd 0x0052bdf0).
//   - 0x005f0188..0x005f01e8: MSVC CRT _mtinitlocks (0x0052d4d0) four 24-byte CRITICAL_SECTIONs.
struct PreservedRange { uintptr_t a; size_t n; };
static const PreservedRange g_preserved[] = {
    { 0x00570008, 4 },
    { 0x005f0188, 0x005f01e8 - 0x005f0188 },
};
static const int g_npreserved = (int)(sizeof(g_preserved) / sizeof(g_preserved[0]));

// Static MSVC CRT per-thread data (0x74 bytes, _tiddata) hosted outside SmartHeap so
// per-side SmartHeap teardown never touches it, and restored from g_ptd_pristine before
// every side so Crt_Rand (_holdrand at +0x14) and errno (+0x08) are 100% deterministic (Q51).
static uint8_t g_ptd_buf[0x74] __attribute__((aligned(16)));
static uint8_t g_ptd_pristine[0x74];
static DWORD g_tls = TLS_OUT_OF_INDEXES;
static int g_ptd_ready;

// Q52/Q53: destroy any SmartHeap pools created during the previous side so their 256 KB
// VirtualAlloc arenas, event handle, and critical sections are released back to Windows
// BEFORE reset_region() wipes SmartHeap's .data/.bss control block back to pristine.
// Keeping the full .data/.bss reset preserves identical fresh-heap layout on both sides
// (so tests that hash relative SmartHeap pointer deltas like 0x00504340 stay deterministic).
static void smartheap_teardown(void)
{
    typedef int (__attribute__((fastcall)) *sh_pool_free_fn)(void *, int);
    for (int guard = 0; guard < 64; guard++) {
        void *p = *(void *volatile *)0x0056fbec;
        if (!p)
            break;
        ((sh_pool_free_fn)0x00527720)(p, 0);
        if (*(void *volatile *)0x0056fbec == p)
            break;
    }
    HANDLE hEv = *(HANDLE volatile *)0x0056f974;
    if (hEv) {
        CloseHandle(hEv);
        *(HANDLE volatile *)0x0056f974 = 0;
    }
    if (*(uint32_t volatile *)0x0056f968) {
        DeleteCriticalSection((CRITICAL_SECTION *)0x005fe3c0);
        *(uint32_t volatile *)0x0056f968 = 0;
    }
    if (*(int32_t volatile *)0x0056f970 != -1) {
        DeleteCriticalSection((CRITICAL_SECTION *)0x005fe3e0);
        *(int32_t volatile *)0x0056f970 = -1;
    }
    if (*(uint32_t volatile *)0x0056f964) {
        DeleteCriticalSection((CRITICAL_SECTION *)0x005fe400);
        *(uint32_t volatile *)0x0056f964 = 0;
    }
}

// Restore a writable PE section to its pristine entry-point contents while skipping g_preserved[]
// so MSVC CRT TLS/locks stay valid across sides (Q51).
static void reset_region(const Region &r)
{
    uintptr_t base = (uintptr_t)r.p;
    uintptr_t end = base + r.n;
    uintptr_t cur = base;
    for (int k = 0; k < g_npreserved; k++) {
        uintptr_t pa = g_preserved[k].a;
        uintptr_t pe = pa + g_preserved[k].n;
        if (pe <= cur)
            continue;
        if (pa >= end)
            break;
        if (pa > cur)
            memcpy((uint8_t *)cur, r.pristine + (cur - base), pa - cur);
        cur = pe < end ? pe : end;
    }
    if (cur < end)
        memcpy((uint8_t *)cur, r.pristine + (cur - base), end - cur);
}

static re_st_ctx g_ctx;
static uint32_t g_rng;
static void *g_jb[5];
static volatile LONG g_in_call;
static volatile DWORD g_call_start;
static volatile int g_side; // where the results of this run go: g_res[], g_slot[].p[], g_calls[]
static DWORD g_main_tid;
static HANDLE g_main_thread;
static uint16_t g_cw0;      // control word every body starts with
static uint16_t g_cw_entry; // the one the process had at the exe entry point
static uint32_t g_seh0; // head of the SEH chain (fs:[0]) when the body started (review 5.7)
static uint8_t g_landing_stack[64 * 1024] __attribute__((aligned(16)));

// ---------------------------------------------------------------------------------------------
// Context helpers used by the test bodies
// ---------------------------------------------------------------------------------------------
uint32_t re_st_ctx::rand()
{
    uint32_t x = g_rng; // xorshift32
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    return g_rng = x;
}

uint32_t re_st_ctx::range(uint32_t lo, uint32_t hi)
{
    uint32_t span = hi - lo + 1;
    return span ? lo + rand() % span : rand();
}

void re_st_ctx::fill(void *p, size_t n)
{
    uint8_t *b = (uint8_t *)p;
    for (size_t i = 0; i < n; i++)
        b[i] = (uint8_t)(rand() >> 7);
}

void *re_st_ctx::buf(int slot, size_t size)
{
    if (slot < 0 || slot >= SLOTS || size > SLOT_MAX)
        return 0; // the body faults on it, which the report shows
    size_t rounded = (size + 3) & ~(size_t)3;
    uint8_t *p = g_slot[slot].base + SLOT_MAX - rounded; // the guard page follows the buffer
    memset(p, 0, rounded);
    g_slot[slot].p[g_side] = p;
    g_slot[slot].n[g_side] = size;
    return p;
}

void re_st_ctx::ret_bytes(const void *p, size_t n)
{
    SideResult &r = g_res[g_side];
    if (r.retn + n > RET_MAX) {
        r.ret_overflow = 1;
        return;
    }
    memcpy(r.ret + r.retn, p, n);
    r.retn += n;
}

void re_st_ctx::ignore(uintptr_t addr, size_t len)
{
    for (int i = 0; i < g_nign; i++) // a case runs its body three or four times
        if (g_ign[i].a == addr && g_ign[i].n == len)
            return;
    if (g_nign < MAX_IGNORE) {
        g_ign[g_nign].a = addr;
        g_ign[g_nign].n = len;
        g_nign++;
    }
}

// Put the call the stub just made (if any) into the call log of this run.
static void finish_call(void)
{
    Thunk &k = re_st_tk;
    if (!k.pending)
        return;
    k.pending = 0;
    CallLog &l = g_calls[g_side];
    if (l.n < MAX_CALLS) {
        CallRec &c = l.c[l.n];
        memset(&c, 0, sizeof c);
        c.done = (uint8_t)k.done;
        if (k.done) {
            c.popped = (int32_t)(k.post[0] - k.pre[0]);
            for (int i = 1; i < 5; i++)
                if (k.pre[i] != k.post[i])
                    c.changed |= (uint8_t)(1 << (i - 1));
            c.x87 = (uint8_t)((((k.sw0 >> 11) & 7) - ((k.sw1 >> 11) & 7)) & 7);
            c.df = (uint8_t)((k.fl1 >> 10) & 1);
        }
    }
    l.n++;
}

void *re_st_ctx::call_stub()
{
    finish_call();
    Thunk &k = re_st_tk;
    k.target = (uint32_t)(uintptr_t)fn;
    k.pat = g_pat;
    k.done = 0;
    k.fix = 0xffffffffu;
    const CallLog &me = g_calls[g_side], &first = g_calls[0];
    if (g_side == 1 && me.n < MAX_CALLS && me.n < first.n && first.c[me.n].done)
        k.fix = (uint32_t)first.c[me.n].popped;
    k.pending = 1;
    return (void *)&re_st_thunk;
}

// Leaves STACK_FILL bytes below the caller's ESP holding the pattern (for a body that calls st.fn
// itself; st.call() fills again, right at the call).
static void __attribute__((noinline)) stack_prefill(uint32_t pat)
{
    uint32_t pad[STACK_FILL / 4];
    for (size_t i = 0; i < STACK_FILL / 4; i++)
        pad[i] = pat;
    __asm__ volatile("" : : "r"(pad) : "memory"); // the stores are the point: keep them
}

// ---------------------------------------------------------------------------------------------
// Faults and time-outs: redirect the test thread to st_landing on a private stack, which longjmps
// back into run_side().
// ---------------------------------------------------------------------------------------------
static void st_landing(void)
{
    __builtin_longjmp(g_jb, 1);
}

static void redirect_to_landing(CONTEXT *c)
{
    c->Eip = (DWORD)(uintptr_t)&st_landing;
    c->Esp = (DWORD)(uintptr_t)(g_landing_stack + sizeof g_landing_stack - 64);
}

// ---------------------------------------------------------------------------------------------
// Review 5.5 (HC1c): STRAT_RE_SELFTEST_BLOCKS=1 measures how much of the ORIGINAL function the
// cases reach. Before a test's first case an int3 goes on the first byte of every basic block of
// the original (starts from build\gen\block_starts.inc, tools/scripts/gen_block_starts.py); the
// vectored handler counts a hit, puts the byte back and re-runs the instruction. After the last
// case the bytes still armed are put back and the report says "blocks reached: N of M".
// ---------------------------------------------------------------------------------------------
#if __has_include("block_starts.inc")
#include "block_starts.inc"
#define RE_HAVE_BLOCK_STARTS 1
#endif
enum { MAX_BP = 4096 };
static int g_blocks;            // the mode is on
static int g_nbp, g_bp_hits;
static uint32_t g_bp_addr[MAX_BP];
static uint8_t g_bp_orig[MAX_BP], g_bp_armed[MAX_BP];
// M135h: addresses still armed (never int3-hit) when bp_disarm runs, so the report
// can name the blocks a test does not reach instead of only counting them.
static uint32_t g_bp_missed[MAX_BP];
static int g_nmissed;

static void bp_write(uint32_t a, uint8_t v)
{
    DWORD old;
    VirtualProtect((void *)(uintptr_t)a, 1, PAGE_EXECUTE_READWRITE, &old);
    *(volatile uint8_t *)(uintptr_t)a = v;
    VirtualProtect((void *)(uintptr_t)a, 1, old, &old);
    FlushInstructionCache(GetCurrentProcess(), (void *)(uintptr_t)a, 1);
}

// -> number of blocks armed (0 = no table row for this function)
static int bp_arm(uint32_t fn)
{
    g_nbp = g_bp_hits = 0;
    g_nmissed = 0;
#ifdef RE_HAVE_BLOCK_STARTS
    for (const uint32_t *p = re_block_starts; *p; p += 2 + p[1]) {
        if (p[0] != fn)
            continue;
        for (uint32_t i = 0; i < p[1] && g_nbp < MAX_BP; i++) {
            uint32_t a = p[2 + i];
            g_bp_addr[g_nbp] = a;
            g_bp_orig[g_nbp] = *(const uint8_t *)(uintptr_t)a;
            g_bp_armed[g_nbp] = 1;
            bp_write(a, 0xcc);
            g_nbp++;
        }
        break;
    }
#else
    (void)fn;
#endif
    return g_nbp;
}

static void bp_disarm(void)
{
    g_nmissed = 0;
    for (int i = 0; i < g_nbp; i++)
        if (g_bp_armed[i]) {
            if (g_nmissed < MAX_BP)
                g_bp_missed[g_nmissed++] = g_bp_addr[i];
            bp_write(g_bp_addr[i], g_bp_orig[i]);
            g_bp_armed[i] = 0;
        }
}

static LONG CALLBACK st_veh(EXCEPTION_POINTERS *e)
{
    if (g_nbp && e->ExceptionRecord->ExceptionCode == EXCEPTION_BREAKPOINT) {
        uint32_t a = (uint32_t)(uintptr_t)e->ExceptionRecord->ExceptionAddress;
        for (int i = 0; i < g_nbp; i++)
            if (g_bp_armed[i] && g_bp_addr[i] == a) { // one of ours: count, restore, run the instruction
                bp_write(a, g_bp_orig[i]);
                g_bp_armed[i] = 0;
                g_bp_hits++;
                e->ContextRecord->Eip = a;
                return EXCEPTION_CONTINUE_EXECUTION;
            }
    }
    if (!g_in_call || GetCurrentThreadId() != g_main_tid)
        return EXCEPTION_CONTINUE_SEARCH;
    switch (e->ExceptionRecord->ExceptionCode) {
    case EXCEPTION_ACCESS_VIOLATION:
    case EXCEPTION_INT_DIVIDE_BY_ZERO:
    case EXCEPTION_INT_OVERFLOW:
    case EXCEPTION_ILLEGAL_INSTRUCTION:
    case EXCEPTION_PRIV_INSTRUCTION:
    case EXCEPTION_ARRAY_BOUNDS_EXCEEDED:
    case EXCEPTION_DATATYPE_MISALIGNMENT:
    case EXCEPTION_BREAKPOINT:
    case EXCEPTION_STACK_OVERFLOW:
    case EXCEPTION_FLT_DIVIDE_BY_ZERO:
    case EXCEPTION_FLT_INVALID_OPERATION:
    case EXCEPTION_FLT_OVERFLOW:
    case EXCEPTION_FLT_UNDERFLOW:
    case EXCEPTION_FLT_INEXACT_RESULT:
    case EXCEPTION_FLT_DENORMAL_OPERAND:
    case EXCEPTION_FLT_STACK_CHECK:
        break;
    default:
        return EXCEPTION_CONTINUE_SEARCH;
    }
    g_res[g_side].exc = e->ExceptionRecord->ExceptionCode;
    g_res[g_side].exc_addr = (DWORD)(uintptr_t)e->ExceptionRecord->ExceptionAddress;
    g_in_call = 0;
    redirect_to_landing(e->ContextRecord);
    return EXCEPTION_CONTINUE_EXECUTION;
}

static DWORD WINAPI st_watchdog(LPVOID)
{
    for (;;) {
        Sleep(100);
        if (!g_in_call || GetTickCount() - g_call_start < TIMEOUT_MS)
            continue;
        if (SuspendThread(g_main_thread) == (DWORD)-1)
            continue;
        CONTEXT c;
        c.ContextFlags = CONTEXT_CONTROL;
        if (g_in_call && GetThreadContext(g_main_thread, &c)) {
            g_res[g_side].exc = EXC_TIMEOUT;
            g_res[g_side].exc_addr = c.Eip;
            g_in_call = 0;
            redirect_to_landing(&c);
            SetThreadContext(g_main_thread, &c);
        }
        ResumeThread(g_main_thread);
    }
    return 0;
}

// ---------------------------------------------------------------------------------------------
// Setup
// ---------------------------------------------------------------------------------------------
static int setup(void)
{
    IMAGE_DOS_HEADER *dos = (IMAGE_DOS_HEADER *)0x400000;
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)((uint8_t *)dos + dos->e_lfanew);
    IMAGE_SECTION_HEADER *s = IMAGE_FIRST_SECTION(nt);
    for (int i = 0; i < nt->FileHeader.NumberOfSections && g_nreg < MAX_REGIONS; i++, s++) {
        if (!(s->Characteristics & IMAGE_SCN_MEM_WRITE) || !memcmp(s->Name, ".idata", 6))
            continue; // the import table is not game state
        Region &r = g_reg[g_nreg++];
        r.p = (uint8_t *)0x400000 + s->VirtualAddress;
        r.n = s->Misc.VirtualSize;
        memcpy(r.name, s->Name, 8);
        r.name[8] = 0;
        r.pristine = (uint8_t *)malloc(r.n);
        r.after0 = (uint8_t *)malloc(r.n);
        if (!r.pristine || !r.after0)
            return -1;
        memcpy(r.pristine, r.p, r.n); // contents at the exe's entry point: file data + zeroed .bss
    }
    // Q51: minimal MSVC CRT MT/PTD startup (mirrors _mtinit 0x0052bd70, using static g_ptd_buf
    // outside SmartHeap so per-side SmartHeap teardown never frees the PTD).
    ((void (__cdecl *)(void))0x0052d4d0)(); // _mtinitlocks: 4 CRT CSes at 0x005f0188..0x005f01e8
    g_tls = TlsAlloc();
    if (g_tls == TLS_OUT_OF_INDEXES) {
        re_log("selftest: CRT TlsAlloc failed");
        return -1;
    }
    *(DWORD *)0x00570008 = g_tls;
    memset(g_ptd_buf, 0, sizeof g_ptd_buf);
    if (!TlsSetValue(g_tls, g_ptd_buf)) {
        re_log("selftest: CRT TlsSetValue failed");
        return -1;
    }
    ((void (__cdecl *)(void *))0x0052bdd0)(g_ptd_buf); // _initptd: +0x50=0x570308, +0x14=_holdrand=1
    *(DWORD *)(g_ptd_buf + 0x00) = GetCurrentThreadId();
    *(DWORD *)(g_ptd_buf + 0x04) = 0xffffffffu;
    memcpy(g_ptd_pristine, g_ptd_buf, sizeof g_ptd_pristine);
    g_ptd_ready = 1;
    for (int i = 0; i < SLOTS; i++) {
        uint8_t *b = (uint8_t *)VirtualAlloc(0, SLOT_MAX + 0x1000, MEM_RESERVE, PAGE_NOACCESS);
        if (!b || !VirtualAlloc(b, SLOT_MAX, MEM_COMMIT, PAGE_READWRITE))
            return -1;
        g_slot[i].base = b; // the last page stays reserved: touching it faults
        g_slot[i].save = (uint8_t *)malloc(SLOT_MAX);
        if (!g_slot[i].save)
            return -1;
    }
    g_main_tid = GetCurrentThreadId();
    DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &g_main_thread, 0, FALSE,
                    DUPLICATE_SAME_ACCESS);
    AddVectoredExceptionHandler(1, st_veh);
    CloseHandle(CreateThread(0, 0, st_watchdog, 0, 0, 0));
    __asm__ volatile("fnstcw %0" : "=m"(g_cw0));
    g_cw_entry = g_cw0;
    // Review 5.3: STRAT_RE_SELFTEST_CW=<hex> runs every body (both sides) under that x87 control
    // word instead of the one the process starts with, e.g. 007f = 24-bit precision, the value
    // Direct3D may leave the FPU in. Only the low 12 bits (masks, precision, rounding) are taken.
    char *cw = re_env_dup("STRAT_RE_SELFTEST_CW");
    if (cw && cw[0]) {
        char *end;
        unsigned long v = strtoul(cw, &end, 16);
        if (end != cw && !*end && v <= 0xfff)
            g_cw0 = (uint16_t)((g_cw_entry & 0xf000u) | v);
        else
            re_log("selftest: STRAT_RE_SELFTEST_CW=%s is not a hex control word (0..fff): ignored", cw);
    }
    free(cw);
    return 0;
}

// ---------------------------------------------------------------------------------------------
// Review 5.6 (HC1b): STRAT_RE_SELFTEST_TOGETHER=1 tests rebuilt functions together. Normally no
// hook is installed, so a rebuilt function that calls a callee through RE_FUNC(addr) runs the
// ORIGINAL callee in the test and the rebuilt one in the game. In this mode the runner installs
// every hook once (re_install_all, with STRAT_RE_FORCE_ENABLE=all unless that is set: the
// default-off lists included), keeps the clean and the patched bytes of .text, and puts the clean
// bytes in before the original side of a case and the patched bytes before the rebuilt side. Only
// the byte ranges that differ (the 5-byte JMPs) are copied on a switch.
// ---------------------------------------------------------------------------------------------
struct TextRange { uint32_t off, n; };
static int g_together;          // the mode is on
static uint8_t *g_text;         // .text in the image
static size_t g_text_n;
static uint8_t *g_text_clean, *g_text_patched;
static TextRange *g_tr;
static int g_ntr;
static int g_text_state;        // which bytes are in the image now: 0 clean, 1 patched
static int g_together_forced;   // STRAT_RE_FORCE_ENABLE=all was set by the runner

static void text_switch(int patched)
{
    if (!g_together || g_text_state == patched)
        return;
    const uint8_t *src = patched ? g_text_patched : g_text_clean;
    DWORD old;
    VirtualProtect(g_text, g_text_n, PAGE_EXECUTE_READWRITE, &old);
    for (int i = 0; i < g_ntr; i++)
        memcpy(g_text + g_tr[i].off, src + g_tr[i].off, g_tr[i].n);
    VirtualProtect(g_text, g_text_n, old, &old);
    FlushInstructionCache(GetCurrentProcess(), g_text, g_text_n);
    g_text_state = patched;
}

static int together_setup(void)
{
    char *v = re_env_dup("STRAT_RE_SELFTEST_TOGETHER");
    g_together = v && v[0] == '1';
    free(v);
    if (!g_together)
        return 0;
    IMAGE_DOS_HEADER *dos = (IMAGE_DOS_HEADER *)0x400000;
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)((uint8_t *)dos + dos->e_lfanew);
    IMAGE_SECTION_HEADER *s = IMAGE_FIRST_SECTION(nt);
    for (int i = 0; i < nt->FileHeader.NumberOfSections; i++, s++)
        if (!memcmp(s->Name, ".text", 6)) {
            g_text = (uint8_t *)0x400000 + s->VirtualAddress;
            g_text_n = s->Misc.VirtualSize;
        }
    if (!g_text)
        return -1;
    g_text_clean = (uint8_t *)malloc(g_text_n);
    g_text_patched = (uint8_t *)malloc(g_text_n);
    if (!g_text_clean || !g_text_patched)
        return -1;
    memcpy(g_text_clean, g_text, g_text_n); // as at the entry point (plus the runner's own entry JMP)
    char fe[4];
    if (!GetEnvironmentVariableA("STRAT_RE_FORCE_ENABLE", fe, sizeof fe)) {
        SetEnvironmentVariableA("STRAT_RE_FORCE_ENABLE", "all");
        g_together_forced = 1;
    }
    // re_install_all sets the game's crash filter; the runner works with its own vectored handler.
    LPTOP_LEVEL_EXCEPTION_FILTER prev = SetUnhandledExceptionFilter(0);
    re_install_all();
    SetUnhandledExceptionFilter(prev);
    if (g_together_forced)
        SetEnvironmentVariableA("STRAT_RE_FORCE_ENABLE", 0);
    memcpy(g_text_patched, g_text, g_text_n);
    // The differing ranges; gaps under 16 bytes are bridged (one copy instead of two).
    for (int pass = 0; pass < 2; pass++) {
        int n = 0;
        size_t i = 0;
        while (i < g_text_n) {
            if (g_text_clean[i] == g_text_patched[i]) {
                i++;
                continue;
            }
            size_t a = i, e = i + 1, gap = 0;
            for (size_t j = e; j < g_text_n && gap < 16; j++) {
                if (g_text_clean[j] != g_text_patched[j]) {
                    e = j + 1;
                    gap = 0;
                } else {
                    gap++;
                }
            }
            if (pass) {
                g_tr[n].off = (uint32_t)a;
                g_tr[n].n = (uint32_t)(e - a);
            }
            n++;
            i = e;
        }
        if (!pass) {
            g_tr = (TextRange *)malloc(sizeof(*g_tr) * (n ? n : 1));
            if (!g_tr)
                return -1;
        }
        g_ntr = n;
    }
    g_text_state = 1;
    text_switch(0);
    return 0;
}

// ---------------------------------------------------------------------------------------------
// One side of one case
// ---------------------------------------------------------------------------------------------
static re_selftest *volatile g_cur;

// side: what the body sees in st.side (0 = original, 1 = rebuilt). store: which result set this run
// fills (0 = the reference run, 1 = the run compared with it). pat: the stack fill pattern.
static void __attribute__((noinline)) run_side(const void *fn, int side, int index, int store, uint32_t pat)
{
    g_side = store;
    g_pat = pat;
    smartheap_teardown();
    for (int i = 0; i < g_nreg; i++)
        reset_region(g_reg[i]);
    if (g_ptd_ready) {
        *(DWORD *)0x00570008 = g_tls;
        TlsSetValue(g_tls, g_ptd_buf);
        memcpy(g_ptd_buf, g_ptd_pristine, sizeof g_ptd_pristine);
    }
    text_switch(side); // review 5.6: rebuilt callees on the rebuilt side (STRAT_RE_SELFTEST_TOGETHER=1 only)
    for (int i = 0; i < SLOTS; i++) {
        g_slot[i].p[store] = 0;
        g_slot[i].n[store] = 0;
    }
    memset(&g_res[store], 0, sizeof g_res[store]);
    memset(&g_calls[store], 0, sizeof g_calls[store]);
    re_st_tk.pending = 0;
    uint32_t seed = (uint32_t)g_cur->addr * 2654435761u ^ (uint32_t)(index + 1) * 0x9e3779b9u;
    g_rng = seed ? seed : 1;
    g_ctx.fn = fn;
    g_ctx.side = side;
    g_ctx.index = index;
    __asm__ volatile("fninit\n\tfldcw %0" : : "m"(g_cw0));
    stack_prefill(pat);
    __asm__ volatile("movl %%fs:0, %0" : "=r"(g_seh0));
    if (__builtin_setjmp(g_jb) == 0) {
        g_call_start = GetTickCount();
        g_in_call = 1;
        g_cur->body(g_ctx);
        g_in_call = 0;
    } else {
        // After a fault: the FPU and the direction flag are whatever the faulting code left
        // (a REP MOVS with DF set would make our own memcpy run backwards).
        __asm__ volatile("fninit\n\tcld");
    }
    // Review 5.7: the code under test may have pushed SEH frames (the 1998 CRT does). After a
    // fault or a time-out they are still linked at fs:[0] and point into stack we are about to
    // reuse; the next exception would walk them. Put the chain head back to what it was before
    // the body, on every path.
    __asm__ volatile("movl %0, %%fs:0" : : "r"(g_seh0));
    finish_call();
    __asm__ volatile("fnstcw %0" : "=m"(g_res[g_side].cw));
    __asm__ volatile("fninit\n\tfldcw %0" : : "m"(g_cw0));
}

static int ignored(uintptr_t a)
{
    for (int i = 0; i < g_npreserved; i++)
        if (a - g_preserved[i].a < g_preserved[i].n)
            return 1;
    for (int i = 0; i < g_nign; i++)
        if (a - g_ign[i].a < g_ign[i].n)
            return 1;
    return 0;
}

static void hex(char *out, const uint8_t *p, size_t n)
{
    for (size_t i = 0; i < n; i++)
        sprintf(out + i * 2, "%02x", p[i]);
    out[n * 2] = 0;
}

static const char *exc_name(DWORD c)
{
    switch (c) {
    case 0: return "no fault";
    case EXCEPTION_ACCESS_VIOLATION: return "access violation";
    case EXCEPTION_INT_DIVIDE_BY_ZERO: return "integer divide by zero";
    case EXCEPTION_INT_OVERFLOW: return "integer overflow";
    case EXCEPTION_ILLEGAL_INSTRUCTION: return "illegal instruction";
    case EXCEPTION_STACK_OVERFLOW: return "stack overflow";
    case EXC_TIMEOUT: return "time-out (3 s)";
    default: return "exception";
    }
}

// Compare what the call stub recorded for the two runs (review 5.2). Returns 0 if they match.
static int compare_calls(char *why, size_t cap, const char *la, const char *lb)
{
    static const char *const reg[4] = {"EBX", "ESI", "EDI", "EBP"};
    const CallLog &a = g_calls[0], &b = g_calls[1];
    if (a.n != b.n) {
        snprintf(why, cap, "st.call() ran %d times on the %s side, %d times on the %s side", a.n, la, b.n, lb);
        return 1;
    }
    for (int i = 0; i < a.n && i < MAX_CALLS; i++) {
        const CallRec &x = a.c[i], &y = b.c[i];
        if (!x.done || !y.done)
            continue;
        if (x.popped != y.popped) {
            snprintf(why, cap,
                     "stack off by %d bytes after call %d: %s pops %d bytes of arguments, %s pops %d "
                     "(calling convention or argument count)",
                     (int)(y.popped - x.popped), i, la, (int)x.popped, lb, (int)y.popped);
            return 1;
        }
        if (x.changed != y.changed) {
            int bit = 0;
            while (!(((x.changed ^ y.changed) >> bit) & 1))
                bit++;
            int in_b = (y.changed >> bit) & 1;
            snprintf(why, cap, "%s changed across call %d on the %s side, and is kept on the %s side", reg[bit], i,
                     in_b ? lb : la, in_b ? la : lb);
            return 1;
        }
        if (x.x87 != y.x87) {
            snprintf(why, cap, "x87 stack depth after call %d: %s leaves %d value(s) on it, %s leaves %d", i, la,
                     x.x87, lb, y.x87);
            return 1;
        }
        if (x.df != y.df) {
            snprintf(why, cap, "direction flag after call %d: %s %d, %s %d", i, la, x.df, lb, y.df);
            return 1;
        }
    }
    return 0;
}

// Compare the reference run (set 0) with the other run (set 1) of a case. Returns 0 if they match;
// otherwise writes why into `why`. la/lb name the two runs in that text. abi: also compare the
// call-stub records.
static int compare_state(char *why, size_t cap, int abi, const char *la, const char *lb);

static int compare_case(char *why, size_t cap, int *crashed_alike, int abi, const char *la, const char *lb)
{
    SideResult &a = g_res[0], &b = g_res[1];
    *crashed_alike = 0;
    if (a.exc != b.exc) {
        snprintf(why, cap, "%s: %s (%08lx at %08lx), %s: %s (%08lx at %08lx)", la, exc_name(a.exc),
                 (unsigned long)a.exc, (unsigned long)a.exc_addr, lb, exc_name(b.exc), (unsigned long)b.exc,
                 (unsigned long)b.exc_addr);
        return 1;
    }
    if (!a.exc)
        return compare_state(why, cap, abi, la, lb);
    // Same fault on both sides (e.g. an IDIV by zero kept on purpose). Review 5.4: that alone is
    // not "equal". Everything the two sides recorded and wrote BEFORE the fault is compared as
    // for a case that returns: st.ret() values, the buffers, the globals, the calls that did
    // return. The fault address is not compared (it lies in different code on the two sides).
    *crashed_alike = 1;
    char inner[400];
    if (!compare_state(inner, sizeof inner, abi, la, lb))
        return 0;
    snprintf(why, cap, "both sides fault (%s), but what they wrote before the fault differs: %s", exc_name(a.exc),
             inner);
    return 1;
}

static int compare_state(char *why, size_t cap, int abi, const char *la, const char *lb)
{
    SideResult &a = g_res[0], &b = g_res[1];
    if (abi && compare_calls(why, cap, la, lb))
        return 1;
    if (a.ret_overflow || b.ret_overflow) {
        snprintf(why, cap, "test records more than %d bytes with st.ret()", RET_MAX);
        return 1;
    }
    if (a.retn != b.retn || memcmp(a.ret, b.ret, a.retn)) {
        char ha[65], hb[65];
        hex(ha, a.ret, a.retn < 32 ? a.retn : 32);
        hex(hb, b.ret, b.retn < 32 ? b.retn : 32);
        size_t at = 0;
        while (at < a.retn && at < b.retn && a.ret[at] == b.ret[at])
            at++;
        snprintf(why, cap, "st.ret() values differ at byte %u: %s %s, %s %s", (unsigned)at, la, ha, lb, hb);
        return 1;
    }
    if (a.cw != b.cw) {
        snprintf(why, cap, "x87 control word after the call: %s %04x, %s %04x", la, a.cw, lb, b.cw);
        return 1;
    }
    for (int i = 0; i < SLOTS; i++) {
        Slot &s = g_slot[i];
        if (s.n[0] != s.n[1] || s.p[0] != s.p[1]) {
            snprintf(why, cap, "test asked for buffer %d differently on the two sides (%u vs %u bytes)", i,
                     (unsigned)s.n[0], (unsigned)s.n[1]);
            return 1;
        }
        if (s.n[0] && memcmp(s.save, s.p[1], s.n[0])) {
            size_t at = 0;
            while (s.save[at] == s.p[1][at])
                at++;
            size_t k = s.n[0] - at < 8 ? s.n[0] - at : 8;
            char ha[17], hb[17];
            hex(ha, s.save + at, k);
            hex(hb, s.p[1] + at, k);
            snprintf(why, cap, "buffer %d differs at +0x%x: %s %s, %s %s", i, (unsigned)at, la, ha, lb, hb);
            return 1;
        }
    }
    // .data/.bss: report the first differing global and how many bytes differ in total
    size_t ndiff = 0;
    uintptr_t first = 0;
    char ha[17] = "", hb[17] = "";
    for (int i = 0; i < g_nreg; i++) {
        Region &r = g_reg[i];
        for (size_t off = 0; off < r.n; off += 4096) {
            size_t len = r.n - off < 4096 ? r.n - off : 4096;
            if (!memcmp(r.after0 + off, r.p + off, len))
                continue;
            for (size_t j = off; j < off + len; j++) {
                if (r.after0[j] == r.p[j] || ignored((uintptr_t)(r.p + j)))
                    continue;
                if (!ndiff++) {
                    first = (uintptr_t)(r.p + j);
                    size_t k = r.n - j < 8 ? r.n - j : 8;
                    hex(ha, r.after0 + j, k);
                    hex(hb, r.p + j, k);
                }
            }
        }
    }
    if (ndiff) {
        snprintf(why, cap, "global data differs: first at %08lx (%s %s, %s %s), %u bytes differ in total",
                 (unsigned long)first, la, ha, lb, hb, (unsigned)ndiff);
        return 1;
    }
    return 0;
}

// ---------------------------------------------------------------------------------------------
// Test list, selection, report
// ---------------------------------------------------------------------------------------------
static int cmp_tests(const void *x, const void *y)
{
    uintptr_t a = (*(re_selftest *const *)x)->addr, b = (*(re_selftest *const *)y)->addr;
    return a < b ? -1 : a > b;
}

static int selected(const char *sel, uintptr_t addr)
{
    if (!strcmp(sel, "1") || !_stricmp(sel, "all"))
        return 1;
    for (const char *p = sel; *p;) {
        char *end;
        unsigned long a = strtoul(p, &end, 16);
        if (end == p) {
            p++;
            continue;
        }
        if (a == addr)
            return 1;
        p = end;
    }
    return 0;
}

static const char *base_name(const char *path)
{
    const char *b = path;
    for (const char *p = path; *p; p++)
        if (*p == '/' || *p == '\\')
            b = p + 1;
    return b;
}

static void __stdcall re_selftest_main(void)
{
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    // The selection, any length (review 4.3: it was cut at 1023 characters), and the
    // report next to strat.exe instead of the current directory.
    char *sel = re_env_dup("STRAT_RE_SELFTEST");
    if (!sel || !sel[0]) {
        free(sel);
        sel = (char *)malloc(2);
        if (sel)
            strcpy(sel, "1");
    }
    if (sel && strlen(sel) > 1023)
        re_log("selftest: STRAT_RE_SELFTEST has %u characters", (unsigned)strlen(sel));
    char reportPath[MAX_PATH];
    FILE *f = sel ? fopen(re_exe_dir_file("strat_re_selftest.txt", reportPath, sizeof reportPath), "w") : 0;
    if (!f || setup() != 0 || together_setup() != 0) {
        re_log("selftest: setup failed");
        ExitProcess(2);
    }
    {
        MEMORYSTATUSEX ms;
        ms.dwLength = sizeof ms;
        if (GlobalMemoryStatusEx(&ms))
            re_log("selftest: start VA used=%u MB avail=%u MB",
                   (unsigned)((ms.ullTotalVirtual - ms.ullAvailVirtual) >> 20),
                   (unsigned)(ms.ullAvailVirtual >> 20));
    }
    char *bl = re_env_dup("STRAT_RE_SELFTEST_BLOCKS");
    g_blocks = bl && bl[0] == '1';
    free(bl);
    int blocks_refused = 0;
    if (g_blocks && g_together) { // the .text switch could overwrite an armed byte: one mode at a time
        g_blocks = 0;
        blocks_refused = 1;
    }
    int blk_tests = 0, blk_none = 0, blk_hist[5] = {0, 0, 0, 0, 0}; // <25, <50, <75, <100, 100 percent
    long blk_sum = 0, blk_all = 0;
    int n = 0;
    for (re_selftest *t = g_tests; t; t = t->next)
        n++;
    re_selftest **list = (re_selftest **)malloc(sizeof(*list) * (n ? n : 1));
    n = 0;
    for (re_selftest *t = g_tests; t; t = t->next)
        list[n++] = t;
    qsort(list, n, sizeof(*list), cmp_tests);

    int pass = 0, fail = 0, bad = 0, skip = 0, run = 0, uninit = 0, nondet = 0, weak = 0;
    fprintf(f, "Differential self-test: original strat.exe code vs rebuilt functions (selection: %s)\n", sel);
    if (g_cw0 != g_cw_entry) {
        static const char *const pc[4] = {"24-bit", "reserved", "53-bit", "64-bit"};
        fprintf(f, "x87 control word for every body: %04x (precision %s), set by STRAT_RE_SELFTEST_CW; "
                   "the process default is %04x\n", (unsigned)g_cw0, pc[(g_cw0 >> 8) & 3], (unsigned)g_cw_entry);
    }
#ifdef RE_HAVE_BLOCK_STARTS
    const char *blk_note = "";
#else
    const char *blk_note = "; NO block table in this build (build/gen/block_starts.inc missing): nothing is counted";
#endif
    if (g_blocks)
        fprintf(f, "Block coverage (STRAT_RE_SELFTEST_BLOCKS=1): an int3 on every basic block of the original, "
                   "counted over all cases of a test%s\n", blk_note);
    if (blocks_refused)
        fprintf(f, "STRAT_RE_SELFTEST_BLOCKS=1 ignored: it does not run together with STRAT_RE_SELFTEST_TOGETHER=1\n");
    if (g_together)
        fprintf(f, "Together mode (STRAT_RE_SELFTEST_TOGETHER=1): the rebuilt side runs with every hook installed "
                   "(%s), the original side with none; %d byte ranges of .text switched per side\n",
                g_together_forced ? "STRAT_RE_FORCE_ENABLE=all, default-off lists included"
                                  : "STRAT_RE_FORCE_ENABLE as set by the caller",
                g_ntr);
    for (int i = 0; i < n; i++) {
        re_selftest *t = list[i];
        if (!selected(sel, t->addr))
            continue;
        run++;
        const re_replacement *r = re_find(t->addr);
        const char *file = base_name(t->file);
        if (!r || (r->orig_out && !t->sides_in_body)) {
            fprintf(f, "SKIP  %08x  %-44s %s  [%s]\n", (unsigned)t->addr, t->name,
                    r ? "is registered with RE_WRAP; only RE_REPLACE functions can be compared"
                      : "no RE_REPLACE at this address in src/", file);
            skip++;
            fflush(f);
            continue;
        }
        re_log("selftest: %08x %s", (unsigned)t->addr, t->name);
        g_cur = t;
        int alike = 0, failed = 0;
        DWORD alike_exc = 0; // the fault of the last case where both sides faulted
        DWORD alike_addr = 0; // ... and where the ORIGINAL side faulted (an address in strat.exe, or in a callee)
        char why[512];
        int blk_n = g_blocks ? bp_arm((uint32_t)t->addr) : 0; // review 5.5
        for (int c = 0; c < t->cases && !failed; c++) {
            g_nign = 0;
            run_side((const void *)t->addr, 0, c, 0, PAT_A);
            for (int k = 0; k < g_nreg; k++)
                memcpy(g_reg[k].after0, g_reg[k].p, g_reg[k].n);
            for (int k = 0; k < SLOTS; k++)
                if (g_slot[k].n[0])
                    memcpy(g_slot[k].save, g_slot[k].p[0], g_slot[k].n[0]);
            // Review 5.1: the original once more, with another stack pattern. A difference means it
            // reads stack it did not write; a third run (first pattern again) tells that apart from
            // an original that is not repeatable at all.
            char why2[512];
            int cr2 = 0, stackdep = 0, unstable = 0;
            run_side((const void *)t->addr, 0, c, 1, PAT_B);
            stackdep = compare_case(why2, sizeof why2, &cr2, 1, "stack filled with a5", "with 5a");
            if (stackdep) {
                char why3[512];
                run_side((const void *)t->addr, 0, c, 1, PAT_A);
                unstable = compare_case(why3, sizeof why3, &cr2, 1, "first run", "identical second run");
                if (unstable)
                    snprintf(why2, sizeof why2, "%s", why3);
            }
            run_side(t->sides_in_body ? (const void *)t->addr : r->fn, 1, c, 1, PAT_A);
            int crashed = 0;
            int differs = compare_case(why, sizeof why, &crashed, !t->sides_in_body, "original", "rebuilt");
            if (stackdep) {
                if (unstable) {
                    fprintf(f, "NONDET %08x  %-44s case %d of %d: the original gives different results on two "
                               "identical runs (%s); not a stack effect, the test must st.ignore() or pin what "
                               "changes  [%s]\n",
                            (unsigned)t->addr, t->name, c, t->cases, why2, file);
                    nondet++;
                } else {
                    fprintf(f, "UNINIT %08x  %-44s case %d of %d: the original reads uninitialised stack: %s%s%s  [%s]\n",
                            (unsigned)t->addr, t->name, c, t->cases, why2,
                            differs ? "; and under a5 the rebuilt code differs: " : "; the rebuilt code matches under a5",
                            differs ? why : "", file);
                    uninit++;
                }
                failed = 2;
            } else if (differs) {
                fprintf(f, "FAIL  %08x  %-44s case %d of %d: %s  [%s]\n", (unsigned)t->addr, t->name, c,
                        t->cases, why, file);
                // The small buffers of the failing case, after each side ran (inputs the function does not
                // write show up unchanged), so the case can be followed by hand against the asm.
                for (int k = 0; k < SLOTS; k++) {
                    size_t len = g_slot[k].n[0];
                    if (!len || len > 256 || len != g_slot[k].n[1])
                        continue;
                    char h[513];
                    hex(h, g_slot[k].save, len);
                    fprintf(f, "      buffer %d after original: %s\n", k, h);
                    if (memcmp(g_slot[k].save, g_slot[k].p[1], len)) {
                        hex(h, g_slot[k].p[1], len);
                        fprintf(f, "      buffer %d after rebuilt : %s\n", k, h);
                    }
                }
                if (g_res[0].retn && g_res[0].retn <= 64) {
                    char h[129];
                    hex(h, g_res[0].ret, g_res[0].retn);
                    fprintf(f, "      st.ret() original: %s\n", h);
                    hex(h, g_res[1].ret, g_res[1].retn < 64 ? g_res[1].retn : 64);
                    fprintf(f, "      st.ret() rebuilt : %s\n", h);
                }
                failed = 1;
            }
            alike += crashed;
            if (crashed) {
                alike_exc = g_res[0].exc;
                alike_addr = g_res[0].exc_addr;
            }
        }
        int blk_hit = g_bp_hits;
        bp_disarm();
        g_nbp = 0;
        if (failed) {
            fail += failed == 1;
        } else if (t->cases > 0 && alike == t->cases) {
            fprintf(f, "BAD   %08x  %-44s all %d cases faulted the same way on both sides (%s, the original at "
                       "%08lx in the last such case): the inputs never reach the end of the function, fix the "
                       "test  [%s]\n",
                    (unsigned)t->addr, t->name, t->cases, exc_name(alike_exc), (unsigned long)alike_addr, file);
            bad++;
        } else if (alike * 2 > t->cases) {
            // Review 5.4: more than half of the cases never reach the end of the function. What
            // they wrote before the fault matched, but the test says little about the rest.
            fprintf(f, "WEAK  %08x  %-44s %d of %d cases faulted the same way on both sides (%s, the original at "
                       "%08lx in the last such case; more than half): the state before the fault matched, the "
                       "rest of the function is hardly tested  [%s]\n",
                    (unsigned)t->addr, t->name, alike, t->cases, exc_name(alike_exc), (unsigned long)alike_addr,
                    file);
            weak++;
        } else {
            fprintf(f, "PASS  %08x  %-44s %d cases", (unsigned)t->addr, t->name, t->cases);
            if (alike)
                fprintf(f, " (%d of them faulted the same way on both sides, the original at %08lx in the last one)",
                        alike, (unsigned long)alike_addr);
            fprintf(f, "  [%s]\n", file);
            pass++;
        }
        if (g_blocks) {
            if (!blk_n) {
                fprintf(f, "      blocks reached: no block table for %08x\n", (unsigned)t->addr);
                blk_none++;
            } else {
                int pct = blk_hit * 100 / blk_n;
                fprintf(f, "      blocks reached: %d of %d (%d%%)%s\n", blk_hit, blk_n, pct,
                        failed ? ", counted up to the case that stopped the test" : "");
                if (blk_hit < blk_n) { // M135h: name the blocks the test does not reach
                    fprintf(f, "      not reached:");
                    for (int i = 0; i < g_nmissed; i++)
                        fprintf(f, " %08x", (unsigned)g_bp_missed[i]);
                    fprintf(f, "\n");
                }
                blk_tests++;
                blk_sum += blk_hit;
                blk_all += blk_n;
                blk_hist[blk_hit == blk_n ? 4 : pct / 25]++;
            }
        }
        fflush(f);
    }
    smartheap_teardown();
    for (int k = 0; k < g_nreg; k++) // leave the image as it was (preserving live CRT MT state)
        reset_region(g_reg[k]);
    text_switch(0);
    {
        MEMORYSTATUSEX ms;
        ms.dwLength = sizeof ms;
        if (GlobalMemoryStatusEx(&ms))
            re_log("selftest: end VA used=%u MB avail=%u MB",
                   (unsigned)((ms.ullTotalVirtual - ms.ullAvailVirtual) >> 20),
                   (unsigned)(ms.ullAvailVirtual >> 20));
    }
    if (g_blocks && blk_tests)
        fprintf(f, "blocks: %d tests measured (%d without a table): %ld of %ld blocks reached (%ld%%); tests by share "
                   "reached: under 25%% %d, 25-49%% %d, 50-74%% %d, 75-99%% %d, all %d\n",
                blk_tests, blk_none, blk_sum, blk_all, blk_all ? blk_sum * 100 / blk_all : 0L, blk_hist[0], blk_hist[1],
                blk_hist[2], blk_hist[3], blk_hist[4]);
    fprintf(f, "selftest: %d tests run: %d pass, %d fail, %d bad, %d skipped, %d uninit, %d nondet, %d weak\n", run,
            pass, fail, bad, skip, uninit, nondet, weak);
    fclose(f);
    re_log("selftest done: %d pass, %d fail, %d bad, %d skipped, %d uninit, %d nondet, %d weak", pass, fail, bad,
           skip, uninit, nondet, weak);
    ExitProcess(fail || bad || nondet ? 1 : 0);
}

int re_selftest_install(void)
{
    // strat.exe v1.00 entry point (AddressOfEntryPoint 0x12a760, checked by is_expected_build()).
    return re_patch_jump(0x0052a760, (const void *)&re_selftest_main, "selftest entry");
}
