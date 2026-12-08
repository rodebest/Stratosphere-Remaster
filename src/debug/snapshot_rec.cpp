// Plan step 5 (docs/plans/headless_verification_plan.md, H3): record real call states of the
// 1998 functions in a headless 1998 pass, for `diff_emulate.py --replay`.
//
// Switches (read once, from re_install_all; meant for the hooks-off pass STRAT_RE_DISABLE=all):
//   STRAT_RE_RECORD_LIST=<file>  hex VAs (any separators, '#' comments): function entries to record
//   STRAT_RE_RECORD_DIR=<dir>    output directory (created), default "snaprec" in the game folder
//   STRAT_RE_RECORD_K=<n>        records per function (default 6, max 9), taken at the hits
//                                1, 2, 3, 5, 10, 30, 100, 300, 1000 of that entry
//
// How: each listed entry gets an int3. The vectored handler counts the hit; on a scheduled hit it
// writes one snapshot: the thread context at the entry (ESP points at the return address), the x87
// state (FSAVE image) and every committed writable page of the process that changed since the
// previous snapshot (delta against a shadow copy). Private pages and the strat.exe image count, and
// (140g) every readable page of this DLL's image, so the null DirectX backend's objects, vtables
// and code are in the snapshot, and the mapped file views (STRAT_RE_RECORD_VIEWS=0: not); other
// images (system DLLs) do not. Then the original byte goes back,
// the trap flag steps one instruction, and the single-step exception puts the int3 back while
// later hits are still scheduled.
//
// Output (all little-endian, see tools/scripts/diff_emulate.py --replay):
//   pages.bin   raw 4096-byte pages, appended
//   index.txt   header "# snaprec v=2 k=.. functions=..", then "M <base> <size>" (this DLL's image)
//               per snapshot:
//     S <id> <va> <hit> <tid> <eax> <ecx> <edx> <ebx> <esp> <ebp> <esi> <edi> <eflags> <stackbase> <stacklimit> <tick>
//     F <216 hex chars: 108-byte FSAVE image>
//     R <base> <size>            only when the region list changed: the full new list follows
//     P <page addr> <page index in pages.bin>   pages changed since the previous snapshot
//     E
//   A page that left the region list is simply not listed again; the replay keeps the latest
//   copy of each page and maps only the pages inside the current region list.
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../core/re.h"
#include "headless_sim.h"

#ifndef STRAT_STANDALONE

namespace {

struct RecFn {
    uint32_t va;
    uint8_t orig;
    uint8_t armed;
    uint8_t recorded;
    uint32_t hits;
};

const uint32_t kSchedule[9] = {1, 2, 3, 5, 10, 30, 100, 300, 1000};
const uint32_t kPage = 4096;

RecFn *g_fns;
int g_nfns;
int g_k = 6;
CRITICAL_SECTION g_lock;
HANDLE g_index = INVALID_HANDLE_VALUE, g_pages = INVALID_HANDLE_VALUE;
char g_recDir[MAX_PATH] = "snaprec";
bool g_cfdCopied = false;
uint32_t g_pageCount, g_snapId;
uint8_t **g_shadow;            // one pointer per 4 KB page of the 4 GB space
uint8_t *g_poolBase, *g_poolNext, *g_poolEnd, *g_poolCommitted;
const uint32_t kPoolReserve = 768u << 20;
struct SnapRegion { uint32_t base, size; };   // M143u: renamed (check_dup_defs "struct Region
                                              // different" - core/selftest.cpp keeps its own)
SnapRegion *g_regions, *g_prevRegions;
int g_nRegions, g_nPrevRegions;
const int kMaxRegions = 8192;
// 140g: the read buffer and the line buffer live in their own allocation (own_region), not in this
// DLL's .bss: the image of this DLL is recorded now, and a 64 KB buffer that changes on every
// snapshot would add 16 pages to each one
const uint32_t kChunk = 64 * 1024, kLine = 1024;
uint8_t *g_chunk;
char *g_line;
uint32_t g_selfBase, g_selfSize;     // this DLL (null DirectX backend, headless_sim.cpp)
int g_mapViews = 1;                  // STRAT_RE_RECORD_VIEWS=0: leave mapped file views out
uint32_t g_skipHits = 0;             // STRAT_RE_RECORD_SKIP=<n>: skip first n hits per function
int g_afterFrame = 0;                // STRAT_RE_RECORD_AFTER_FRAME=<n>: defer arming until frame >= n
bool g_armedLate = false;
static __thread uint32_t t_rearm;     // entry whose int3 this thread puts back after one step

void out(HANDLE h, const char *s, int n)
{
    DWORD w;
    WriteFile(h, s, (DWORD)n, &w, 0);
}

void line(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(g_line, kLine, fmt, ap);
    va_end(ap);
    if (n > 0)
        out(g_index, g_line, n < (int)kLine ? n : (int)kLine - 1);
}

RecFn *find_fn(uint32_t va)
{
    int lo = 0, hi = g_nfns - 1;
    while (lo <= hi) {
        int m = (lo + hi) / 2;
        if (g_fns[m].va == va)
            return &g_fns[m];
        if (g_fns[m].va < va)
            lo = m + 1;
        else
            hi = m - 1;
    }
    return 0;
}

void write_byte(uint32_t va, uint8_t b)
{
    DWORD old;
    VirtualProtect((void *)va, 1, PAGE_EXECUTE_READWRITE, &old);
    *(volatile uint8_t *)va = b;
    VirtualProtect((void *)va, 1, old, &old);
    FlushInstructionCache(GetCurrentProcess(), (void *)va, 1);
}

bool own_region(const MEMORY_BASIC_INFORMATION &m)
{
    uint8_t *ab = (uint8_t *)m.AllocationBase;
    return ab == g_poolBase || ab == (uint8_t *)g_shadow || ab == (uint8_t *)g_fns ||
           ab == (uint8_t *)g_regions || ab == (uint8_t *)g_prevRegions || ab == g_chunk;
}

uint8_t *shadow_page(uint32_t page)
{
    uint8_t *&s = g_shadow[page >> 12];
    if (s)
        return s;
    if (g_poolNext + kPage > g_poolEnd)
        return 0;
    if (g_poolNext + kPage > g_poolCommitted) {
        VirtualAlloc(g_poolCommitted, 1 << 20, MEM_COMMIT, PAGE_READWRITE);
        g_poolCommitted += 1 << 20;
    }
    s = g_poolNext;
    g_poolNext += kPage;
    return s;
}

void collect_regions()
{
    g_nRegions = 0;
    HMODULE exe = GetModuleHandleA(0);
    uint32_t a = 0x10000;
    MEMORY_BASIC_INFORMATION m;
    while (a < 0x7FFE0000u && VirtualQuery((void *)a, &m, sizeof m) == sizeof m) {
        uint32_t base = (uint32_t)m.BaseAddress, size = (uint32_t)m.RegionSize;
        DWORD p = m.Protect & 0xFF;
        bool rw = p == PAGE_READWRITE || p == PAGE_WRITECOPY || p == PAGE_EXECUTE_READWRITE ||
                  p == PAGE_EXECUTE_WRITECOPY;
        // 140g: every readable page of this DLL's image too (code, vtables, the static null COM
        // objects), so a COM call into the null backend runs its real code in the replay
        bool self = m.Type == MEM_IMAGE && (uint32_t)m.AllocationBase == g_selfBase && g_selfBase &&
                    p != PAGE_NOACCESS && p != 0;
        // ... and the file views the game maps (MapViewOfFile: archive / palette / model files the
        // VFS reads straight from the view), so a read from a view open at the snapshot replays
        bool view = m.Type == MEM_MAPPED && (rw || p == PAGE_READONLY) && g_mapViews;
        bool keep = m.State == MEM_COMMIT && (rw || self || view) && !(m.Protect & PAGE_GUARD) &&
                    (m.Type == MEM_PRIVATE || (m.Type == MEM_IMAGE && m.AllocationBase == exe) || self ||
                     view) &&
                    !own_region(m);
        if (keep && g_nRegions < kMaxRegions) {
            if (g_nRegions && g_regions[g_nRegions - 1].base + g_regions[g_nRegions - 1].size == base)
                g_regions[g_nRegions - 1].size += size;
            else
                g_regions[g_nRegions++] = SnapRegion{base, size};
        }
        if (base + size <= a)
            break;
        a = base + size;
    }
}

void copy_cfd_if_present()
{
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA("CFD\\*", &fd);
    if (h == INVALID_HANDLE_VALUE)
        return;
    char dstDir[MAX_PATH + 16];
    snprintf(dstDir, sizeof dstDir, "%s\\CFD", g_recDir);
    CreateDirectoryA(dstDir, 0);
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
            continue;
        char src[MAX_PATH + 16], dst[MAX_PATH + 16];
        snprintf(src, sizeof src, "CFD\\%s", fd.cFileName);
        snprintf(dst, sizeof dst, "%s\\CFD\\%s", g_recDir, fd.cFileName);
        CopyFileA(src, dst, FALSE);
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    g_cfdCopied = true;
}

void snapshot(RecFn *f, CONTEXT *c)
{
    NT_TIB *tib = (NT_TIB *)NtCurrentTeb();
    uint8_t fs[108];
    if ((c->ContextFlags & CONTEXT_FLOATING_POINT) == CONTEXT_FLOATING_POINT) {
        FLOATING_SAVE_AREA &a = c->FloatSave;
        memcpy(fs, &a, 28);                   // control/status/tag/offsets/selectors
        memcpy(fs + 28, a.RegisterArea, 80);
    } else {
        __asm__ __volatile__("fnsave %0\n\tfrstor %0" : "+m"(fs));
    }
    line("S %u %08x %u %lu %08lx %08lx %08lx %08lx %08lx %08lx %08lx %08lx %08lx %08x %08x %lu\n",
         g_snapId, f->va, f->hits, GetCurrentThreadId(), c->Eax, c->Ecx, c->Edx, c->Ebx, c->Esp, c->Ebp,
         c->Esi, c->Edi, c->EFlags, (uint32_t)tib->StackBase, (uint32_t)tib->StackLimit, GetTickCount());
    char hex[217];
    for (int i = 0; i < 108; i++)
        sprintf(hex + 2 * i, "%02x", fs[i]);
    line("F %s\n", hex);
    collect_regions();
    bool same = g_nRegions == g_nPrevRegions &&
                memcmp(g_regions, g_prevRegions, g_nRegions * sizeof(SnapRegion)) == 0;
    if (!same) {
        for (int i = 0; i < g_nRegions; i++)
            line("R %08x %08x\n", g_regions[i].base, g_regions[i].size);
        memcpy(g_prevRegions, g_regions, g_nRegions * sizeof(SnapRegion));
        g_nPrevRegions = g_nRegions;
    }
    HANDLE proc = GetCurrentProcess();
    for (int i = 0; i < g_nRegions; i++) {
        uint32_t lo = g_regions[i].base, hi = lo + g_regions[i].size;
        for (uint32_t a = lo; a < hi; a += kChunk) {
            uint32_t n = hi - a < kChunk ? hi - a : kChunk;
            SIZE_T got = 0;
            if (!ReadProcessMemory(proc, (void *)a, g_chunk, n, &got) || got != n)
                continue;
            for (uint32_t o = 0; o < n; o += kPage) {
                uint8_t *s = shadow_page(a + o);
                if (!s)
                    continue;            // pool full: the page keeps its last copy
                // a fresh shadow page is zero: an all-zero page is never written, and the
                // replay maps every page of the region list that has no copy as zeros
                if (memcmp(s, g_chunk + o, kPage) == 0)
                    continue;
                memcpy(s, g_chunk + o, kPage);
                out(g_pages, (const char *)g_chunk + o, kPage);
                line("P %08x %u\n", a + o, g_pageCount++);
            }
        }
    }
    line("E\n");
    if (!g_cfdCopied || f->va == 0x0042cf50 || f->va == 0x004babb0)
        copy_cfd_if_present();
    g_snapId++;
}

LONG CALLBACK veh(EXCEPTION_POINTERS *ep)
{
    DWORD code = ep->ExceptionRecord->ExceptionCode;
    CONTEXT *c = ep->ContextRecord;
    if (code == EXCEPTION_SINGLE_STEP) {
        if (!t_rearm)
            return EXCEPTION_CONTINUE_SEARCH;
        EnterCriticalSection(&g_lock);
        RecFn *f = find_fn(t_rearm);
        if (f && f->armed)
            write_byte(f->va, 0xCC);
        LeaveCriticalSection(&g_lock);
        t_rearm = 0;
        return EXCEPTION_CONTINUE_EXECUTION;
    }
    if (code != EXCEPTION_BREAKPOINT)
        return EXCEPTION_CONTINUE_SEARCH;
    uint32_t at = (uint32_t)ep->ExceptionRecord->ExceptionAddress;
    EnterCriticalSection(&g_lock);
    RecFn *f = find_fn(at);
    if (!f) {
        LeaveCriticalSection(&g_lock);
        return EXCEPTION_CONTINUE_SEARCH;
    }
    c->Eip = at;                              // run the entry instruction itself next
    if (g_afterFrame > 0 && HeadlessSim_GetFrameCount() < g_afterFrame) {
        write_byte(f->va, f->orig);
        t_rearm = f->va;
        c->EFlags |= 0x100;
        LeaveCriticalSection(&g_lock);
        return EXCEPTION_CONTINUE_EXECUTION;
    }
    f->hits++;
    if (f->hits > g_skipHits) {
        uint32_t h = f->hits - g_skipHits;
        if (f->recorded < g_k && h == kSchedule[f->recorded]) {
            snapshot(f, c);
            f->recorded++;
        }
    }
    write_byte(f->va, f->orig);
    if (f->recorded < g_k) {
        t_rearm = f->va;
        c->EFlags |= 0x100;                   // TF: one instruction, then EXCEPTION_SINGLE_STEP
    } else {
        f->armed = 0;
    }
    LeaveCriticalSection(&g_lock);
    return EXCEPTION_CONTINUE_EXECUTION;
}

int cmp_u32(const void *a, const void *b)
{
    uint32_t x = ((const RecFn *)a)->va, y = ((const RecFn *)b)->va;
    return x < y ? -1 : x > y;
}

} // namespace

extern "C" void snaprec_install(void)
{
    char path[MAX_PATH];
    DWORD n = GetEnvironmentVariableA("STRAT_RE_RECORD_LIST", path, sizeof path);
    if (!n || n >= sizeof path)
        return;
    g_chunk = (uint8_t *)VirtualAlloc(0, kChunk + kLine, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!g_chunk)
        return;
    g_line = (char *)g_chunk + kChunk;
    char vbuf[8];
    if (GetEnvironmentVariableA("STRAT_RE_RECORD_VIEWS", vbuf, sizeof vbuf))
        g_mapViews = atoi(vbuf) != 0;
    MEMORY_BASIC_INFORMATION self;
    if (VirtualQuery((void *)&snaprec_install, &self, sizeof self) == sizeof self) {
        const uint8_t *b = (const uint8_t *)self.AllocationBase;
        const IMAGE_DOS_HEADER *dos = (const IMAGE_DOS_HEADER *)b;
        const IMAGE_NT_HEADERS32 *nt = (const IMAGE_NT_HEADERS32 *)(b + dos->e_lfanew);
        if (dos->e_magic == IMAGE_DOS_SIGNATURE && nt->Signature == IMAGE_NT_SIGNATURE) {
            g_selfBase = (uint32_t)b;
            g_selfSize = nt->OptionalHeader.SizeOfImage;
        }
    }
    char kbuf[16];
    if (GetEnvironmentVariableA("STRAT_RE_RECORD_K", kbuf, sizeof kbuf)) {
        g_k = atoi(kbuf);
        if (g_k < 1)
            g_k = 1;
        if (g_k > 9)
            g_k = 9;
    }
    if (GetEnvironmentVariableA("STRAT_RE_RECORD_SKIP", kbuf, sizeof kbuf))
        g_skipHits = (uint32_t)strtoul(kbuf, 0, 10);
    if (GetEnvironmentVariableA("STRAT_RE_RECORD_AFTER_FRAME", kbuf, sizeof kbuf))
        g_afterFrame = atoi(kbuf);
    HANDLE h = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0);
    if (h == INVALID_HANDLE_VALUE) {
        re_log("snaprec: cannot open STRAT_RE_RECORD_LIST %s", path);
        return;
    }
    DWORD size = GetFileSize(h, 0), got = 0;
    char *text = (char *)VirtualAlloc(0, size + 1, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    ReadFile(h, text, size, &got, 0);
    CloseHandle(h);
    text[got] = 0;
    for (char *p = text; *p; p++)
        if (*p == '#')
            while (*p && *p != '\n')
                *p++ = ' ';
    g_fns = (RecFn *)VirtualAlloc(0, 8192 * sizeof(RecFn), MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    for (char *p = text; *p && g_nfns < 8192;) {
        char *end;
        unsigned long a = strtoul(p, &end, 16);
        if (end == p) {
            p++;
            continue;
        }
        p = end;
        if (a >= 0x00401000 && a < 0x0053B000)
            g_fns[g_nfns++].va = (uint32_t)a;
    }
    VirtualFree(text, 0, MEM_RELEASE);
    qsort(g_fns, g_nfns, sizeof(RecFn), cmp_u32);
    int w = 0;
    for (int i = 0; i < g_nfns; i++)
        if (!w || g_fns[w - 1].va != g_fns[i].va)
            g_fns[w++] = g_fns[i];
    g_nfns = w;

    DWORD dn = GetEnvironmentVariableA("STRAT_RE_RECORD_DIR", g_recDir, sizeof g_recDir);
    if (!dn || dn >= sizeof g_recDir)
        strcpy(g_recDir, "snaprec");
    CreateDirectoryA(g_recDir, 0);
    copy_cfd_if_present();
    char p1[MAX_PATH + 16], p2[MAX_PATH + 16];
    snprintf(p1, sizeof p1, "%s\\index.txt", g_recDir);
    snprintf(p2, sizeof p2, "%s\\pages.bin", g_recDir);
    g_index = CreateFileA(p1, GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    g_pages = CreateFileA(p2, GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    if (g_index == INVALID_HANDLE_VALUE || g_pages == INVALID_HANDLE_VALUE) {
        re_log("snaprec: cannot create %s / %s", p1, p2);
        return;
    }
    g_shadow = (uint8_t **)VirtualAlloc(0, (1u << 20) * sizeof(uint8_t *), MEM_COMMIT | MEM_RESERVE,
                                        PAGE_READWRITE);
    g_poolBase = (uint8_t *)VirtualAlloc(0, kPoolReserve, MEM_RESERVE, PAGE_READWRITE);
    if (!g_shadow || !g_poolBase) {
        re_log("snaprec: cannot reserve the shadow pool");
        return;
    }
    g_poolNext = g_poolCommitted = g_poolBase;
    g_poolEnd = g_poolBase + kPoolReserve;
    g_regions = (SnapRegion *)VirtualAlloc(0, kMaxRegions * sizeof(SnapRegion), MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    g_prevRegions = (SnapRegion *)VirtualAlloc(0, kMaxRegions * sizeof(SnapRegion), MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    InitializeCriticalSection(&g_lock);
    AddVectoredExceptionHandler(1, veh);
    int armed = 0;
    for (int i = 0; i < g_nfns; i++) {
        RecFn &f = g_fns[i];
        f.orig = *(volatile uint8_t *)f.va;
        if (f.orig == 0xCC)
            continue;
        f.armed = 1;
        if (g_afterFrame <= 0)
            write_byte(f.va, 0xCC);
        armed++;
    }
    // v=2 (140g): "M <base> <size>" names this DLL's image range; its pages are in the region list
    // and the replay maps them executable (older readers skip the line)
    line("# snaprec v=2 k=%d functions=%d\n", g_k, armed);
    if (g_selfBase)
        line("M %08x %08x\n", g_selfBase, g_selfSize);
    re_log("snaprec: %d function entries armed, k=%d, afterFrame=%d, output %s", armed, g_k, g_afterFrame, g_recDir);
}

extern "C" void Snaprec_OnFrame(int frame)
{
    if (g_afterFrame <= 0 || g_armedLate || frame < g_afterFrame || !g_fns)
        return;
    EnterCriticalSection(&g_lock);
    if (!g_armedLate) {
        g_armedLate = true;
        for (int i = 0; i < g_nfns; i++)
            if (g_fns[i].armed)
                write_byte(g_fns[i].va, 0xCC);
        re_log("snaprec: armed %d functions at frame %d", g_nfns, frame);
    }
    LeaveCriticalSection(&g_lock);
}

#else
extern "C" void snaprec_install(void) {}
extern "C" void Snaprec_OnFrame(int) {}
#endif
