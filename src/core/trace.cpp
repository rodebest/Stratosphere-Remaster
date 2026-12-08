// src/core/trace.cpp - Milestone 129a: one trace line per completed mission
// simulation tick (env switch STRAT_RE_TRACE, docs/ini_reference.md row).
//
// clock_fixes.cpp calls Strat_TickTrace() at the end of every iteration of the
// tick loop of the rebuilt Clock_MissionTick 0x004a3d40 (after g_TickInFrame++,
// 004a417e-86 - one sim tick body: script VM slice, fortress update, projectile
// updates, camera, hull/terrain physics). Line:
//
//   tick=<n> seed=<8hex> pfort=<x>,<z>,<y> hash=<8hex>
//
// tick : counts the traced ticks of THIS run (1, 2, 3, ...).
// seed : the game CRT rand seed. docs/crt_calls.md names rand at 0x005283a0
//        (row "rand", NEEDS_REIMPL); the Ghidra decompile read THIS session:
//        seed = [_getptd (0x0052bdf0) + 0x14], update seed * 0x343fd + 0x269ec3,
//        result (seed >> 16) & 0x7fff. _getptd is the CRT per-thread-data
//        locator ("_getptd", docs/crt_calls.md line 235):
//        TlsGetValue(g_crtTlsIndex_570008), the 0x74-byte block calloc'ed on first use
//        (Ghidra THIS session). The proxy build reads that live [ptd+0x14];
//        the standalone build has no 1998 CRT, so it reads crt_compat's mirror
//        of the same slot (crt_rand_seed_peek over g_crt_rand_seed, see the
//        "M124g: rand / srand" block in src/core/crt_compat.cpp).
// pfort: the player's (viewed) fortress position as IEEE-754 float bits, in
//        x, z, y order. [0x005bde80] (g_pCameraController_5bde80,
//        src/data/globals.h:3209) is the camera-controller object pointer and
//        its +0x000 is the viewed fortress (CCameraController.targetFortress,
//        component.h:1830 - the same two-load read component.cpp:3212 uses;
//        Clock_MissionTick itself derefs [0x005bde80]'s +0x000 at 004a416a).
//        CFortress floats posX +0x1fc, posZ +0x200, posY +0x294 (component.h).
//        Prints "-,-,-" when no fortress is viewed.
// hash : 32-bit FNV-1a-style mix (h ^= word; h *= 16777619u; start 2166136261u)
//        over, for every fortress of the list at g_pEntityListHead_574c80
//        (0x00574c80, walked through +0x000 exactly like the tick loop's
//        CFortress_UpdateTick walk, clock_fixes.cpp:376) whose isActive
//        (+0x4700, component.h:1352 - the gate Physics_CheckAllFortressesAgainst-
//        Terrain 0x00494790 uses at 004947a3) is non-zero: the float bits of
//        posX, posZ, posY and the summed component health (CFortressComponent
//        curHealth550 +0x550, component.h:515/2139, over components3d90
//        +0x3d90 / componentCount +0x3d8c, component.h:1240-1242).
//
// The file is opened in append mode on the first traced tick via
// re_exe_dir_file("strat_re_trace.txt") - next to strat.exe, i.e.
// game\strat_re_trace.txt for the test copy - and flushed every line so a
// crash keeps the tail. Mission thread only (Clock_MissionTick), no locking.
// Compiles with and without -DSTRAT_STANDALONE: the proxy branch reads 1998
// globals through RE_GLOBAL (the framework rule for those), the standalone
// branch names no 1998 address.
#include "trace.h"
#include "re.h"
#include "crt_compat.h"
#include "../data/globals.h"
#include "../game/component.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

// The game CRT's TLS index slot (its CRT startup stored the TlsAlloc index
// here). Seen THIS session in the Ghidra decompile of _getptd 0x0052bdf0:
// TlsGetValue(g_crtTlsIndex_570008). Proxy build only (standalone never reads it).
#define g_crtTlsIndex_570008 RE_GLOBAL(const uint32_t, 0x00570008)

int g_strat_tick_trace = 0;
static int g_strat_trace_forts = 0;   // PT10: STRAT_RE_TRACE=2
// 139c: headless menu mode (STRAT_RE_HEADLESS_MIS=menu) appends the main-menu state, so a
// trace diff sees which screen a click opened even when no rand call or fortress changes:
//   sel=<[0x005bd504] main-menu state> ch=<[0x005bc4d0] latched choice>
//   tour=<[0x005efd7c]> modal=<[0x005b9a18] != 0> eng=<menu engine state> page=<open page index>
static int g_strat_trace_menu = 0;

// Plan step 4 (trace.h): render/sound/net hashes filled by the null backend (headless_sim.cpp).
int g_strat_trace_av = 0;
uint32_t g_strat_trace_line = 1;
uint32_t g_strat_render_hash = 2166136261u, g_strat_render_calls = 0;
uint32_t g_strat_sound_hash = 2166136261u, g_strat_sound_calls = 0;
uint32_t g_strat_net_hash = 2166136261u, g_strat_net_calls = 0;
static CRITICAL_SECTION g_strat_net_cs;
static LONG g_strat_net_cs_init = 0;

static void EnsureNetAvCs(void)
{
    if (InterlockedCompareExchange(&g_strat_net_cs_init, 1, 0) == 0) {
        InitializeCriticalSection(&g_strat_net_cs);
        InterlockedExchange(&g_strat_net_cs_init, 2);
    } else {
        while (InterlockedCompareExchange(&g_strat_net_cs_init, 2, 2) != 2) {
            Sleep(0);
        }
    }
}

void Strat_NetAvMix(uint32_t tag, uint32_t hr, uint32_t norm_from, uint32_t norm_to,
                    uint32_t flags, const void *data, uint32_t size)
{
    EnsureNetAvCs();
    EnterCriticalSection(&g_strat_net_cs);
    g_strat_net_calls++;
    Strat_AvMix(&g_strat_net_hash, &tag, 4);
    Strat_AvMix(&g_strat_net_hash, &hr, 4);
    Strat_AvMix(&g_strat_net_hash, &norm_from, 4);
    Strat_AvMix(&g_strat_net_hash, &norm_to, 4);
    Strat_AvMix(&g_strat_net_hash, &flags, 4);
    Strat_AvMix(&g_strat_net_hash, &size, 4);
    if (data != NULL && size > 0) {
        Strat_AvMix(&g_strat_net_hash, data, size);
    }
    LeaveCriticalSection(&g_strat_net_cs);
}

void Strat_AvMix(uint32_t *h, const void *p, uint32_t n)
{
    const uint8_t *b = (const uint8_t *)p;
    uint32_t x = *h;
    if (b == NULL) {                              // a NULL pointer still counts, as one 0 byte
        x ^= 0u;
        x *= 16777619u;
    } else {
        for (uint32_t i = 0; i < n; i++) {
            x ^= b[i];
            x *= 16777619u;
        }
    }
    *h = x;
}

// Read the env once at DLL/image load (static ctors run in both builds - the
// hook registrations in re.h use the same mechanism).
static struct StratTraceEnv {
    StratTraceEnv()
    {
        // "variable set (any value) = enabled", like RE_WRAP_ENV (src/core/re.h).
        char tv[8];
        DWORD tn = GetEnvironmentVariableA("STRAT_RE_TRACE", tv, sizeof tv);
        if (tn != 0) {
            g_strat_tick_trace = 1;
            // PT10: STRAT_RE_TRACE=2 appends every active fortress's state to
            // each line (f<i>=x,z,y,heading,velX,velZ,f244,health float bits).
            if (tn < sizeof tv && tv[0] == '2')
                g_strat_trace_forts = 1;
        }
        char mv[8];
        DWORD mn = GetEnvironmentVariableA("STRAT_RE_HEADLESS_MIS", mv, sizeof mv);
        if (GetEnvironmentVariableA("STRAT_RE_TRACE_AV", 0, 0) != 0)
            g_strat_trace_av = 1;
        if ((mn == 4 && _stricmp(mv, "menu") == 0) || GetEnvironmentVariableA("STRAT_RE_TRACE_MENU", 0, 0) != 0)
            g_strat_trace_menu = 1;              // STRAT_RE_TRACE_MENU (any value): same fields in a mission run
        // PT10 (test aid, NOT in the original): STRAT_RE_SEED=<decimal or 0x hex>
        // reseeds the game's rand once, at the first mission sim tick, so an A/B
        // pair (rebuild vs STRAT_RE_DISABLE_SRC original) starts its mission
        // with the same seed instead of srand(time(NULL)) 0x00425036 plus the
        // menu's own rand calls. Unset = no effect.
        char buf[32];
        DWORD n = GetEnvironmentVariableA("STRAT_RE_SEED", buf, sizeof buf);
        if (n != 0 && n < sizeof buf) {
            g_strat_seed_value = (uint32_t)strtoul(buf, NULL, 0);
            g_strat_seed_pending = 1;
        }
    }
} g_stratTraceEnv;

int g_strat_seed_pending = 0;
uint32_t g_strat_seed_value = 0;

void Strat_SeedOnce(void)
{
    g_strat_seed_pending = 0;
    crt_srand(g_strat_seed_value);   // the game's srand 0x00528390 (main thread)
    re_log("STRAT_RE_SEED: rand seeded with 0x%08x at the first mission tick",
           (unsigned)g_strat_seed_value);
}

// Bit view of a float slot without type-punning the lvalue (memory rule:
// strict aliasing stays on in build.ps1).
static uint32_t float_bits(float f)
{
    uint32_t b;
    memcpy(&b, &f, sizeof b);
    return b;
}

static uint32_t strat_rand_seed_now(void)
{
#ifdef STRAT_STANDALONE
    return (uint32_t)crt_rand_seed_peek();
#else
    // _getptd 0x0052bdf0 body (Ghidra THIS session): the PTD block per thread;
    // rand keeps its seed at [ptd + 0x14] (0x005283a0 body). The mission tick
    // runs on the thread that called srand/rand, so this is the game's stream.
    void *ptd = TlsGetValue(g_crtTlsIndex_570008);
    return ptd ? *(const uint32_t *)((const char *)ptd + 0x14) : 0u;
#endif
}

static uint32_t strat_fortress_hash(void)
{
    uint32_t h = 2166136261u;                     // FNV-1a offset basis
    const CFortress *fort = g_pEntityListHead_574c80;
    for (; fort != NULL; fort = fort->next) {
        if (fort->isActive == 0)
            continue;
        float health = 0.0f;
        for (int32_t i = 0; i < fort->componentCount; i++) {
            const CFortressComponent *comp = fort->components3d90[i];
            if (comp != NULL)
                health += comp->curHealth550;
        }
        const uint32_t words[4] = { float_bits(fort->posX), float_bits(fort->posZ),
                                    float_bits(fort->posY), float_bits(health) };
        for (int k = 0; k < 4; k++) {
            h ^= words[k];
            h *= 16777619u;                       // FNV-32 prime
        }
    }
    return h;
}

void Strat_TickTrace(void)
{
    static uint32_t s_tickNo;
    static FILE *s_file;
    if (s_file == NULL) {
        char path[MAX_PATH];
        const char *p = re_exe_dir_file("strat_re_trace.txt", path, sizeof path);
        s_file = fopen(p, "a");                   // host FILE (precedent: re.cpp,
        if (s_file == NULL) {                     // crt_compat crt_fopen)
            re_log("tick trace: cannot open %s - trace disabled", p);
            g_strat_tick_trace = 0;
            return;
        }
    }

    s_tickNo++;
    g_strat_trace_line = s_tickNo + 1;            // the line the next null-backend calls belong to
    const CCameraController *cam = g_pCameraController_5bde80;
    const CFortress *pf = (cam != NULL) ? cam->targetFortress : NULL;
    if (pf != NULL)
        fprintf(s_file, "tick=%u seed=%08x pfort=%08x,%08x,%08x hash=%08x",
                (unsigned)s_tickNo, (unsigned)strat_rand_seed_now(),
                (unsigned)float_bits(pf->posX), (unsigned)float_bits(pf->posZ),
                (unsigned)float_bits(pf->posY), (unsigned)strat_fortress_hash());
    else
        fprintf(s_file, "tick=%u seed=%08x pfort=-,-,- hash=%08x",
                (unsigned)s_tickNo, (unsigned)strat_rand_seed_now(),
                (unsigned)strat_fortress_hash());
    if (g_strat_trace_menu) {
        // eng=<menu engine state +0x01> page=<index (+0x00) of the menu.bin page at +0x10c, -1 = none>
        // of the CMenuEngine at [0x005bda78] (layout: MenuEngine in src/game/menu.cpp).
        const uint8_t *eng = (const uint8_t *)g_pMenuEngine_5bda78;
        const uint8_t *pg = eng != NULL ? *(const uint8_t *const *)(eng + 0x10c) : NULL;
        fprintf(s_file, " sel=%d ch=%u tour=%u modal=%d eng=%d page=%d", (int)g_mainMenuSel_5bd504,
                (unsigned)g_bMainMenuChoice_5bc4d0, (unsigned)g_bSpeaking_5efd7c,
                g_pModalDialog_5b9a18 != NULL ? 1 : 0,
                // The state byte +0x01 is uninitialised until the first page opens (neither the
                // 1998 ctor 0x004e9dd0 nor the rebuild writes it; 0x004e9550 is not called before
                // that - 139-fix-2), so it is printed only once a page has been set.
                pg != NULL ? (int)(int8_t)eng[0x01] : -1,
                pg != NULL ? *(const int32_t *)pg : -1);
    }
    if (g_strat_trace_av) {
        uint32_t nh = 2166136261u, nc = 0;
        EnsureNetAvCs();
        EnterCriticalSection(&g_strat_net_cs);
        nh = g_strat_net_hash;
        nc = g_strat_net_calls;
        g_strat_net_hash = 2166136261u;
        g_strat_net_calls = 0;
        LeaveCriticalSection(&g_strat_net_cs);
        fprintf(s_file, " rh=%08x rc=%u sh=%08x sc=%u nh=%08x nc=%u", (unsigned)g_strat_render_hash,
                (unsigned)g_strat_render_calls, (unsigned)g_strat_sound_hash, (unsigned)g_strat_sound_calls,
                (unsigned)nh, (unsigned)nc);
        g_strat_render_hash = g_strat_sound_hash = 2166136261u;
        g_strat_render_calls = g_strat_sound_calls = 0;
    }
    if (g_strat_trace_forts) {
        // PT10: per-fortress fields on the same line, so trace_diff.py names
        // the first fortress/field that differs (list order, inactive skipped).
        int idx = 0;
        for (const CFortress *f = g_pEntityListHead_574c80; f != NULL; f = f->next, idx++) {
            if (f->isActive == 0)
                continue;
            float health = 0.0f;
            for (int32_t i = 0; i < f->componentCount; i++)
                if (f->components3d90[i] != NULL)
                    health += f->components3d90[i]->curHealth550;
            fprintf(s_file, " f%d=%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x", idx,
                    (unsigned)float_bits(f->posX), (unsigned)float_bits(f->posZ),
                    (unsigned)float_bits(f->posY), (unsigned)float_bits(f->heading),
                    (unsigned)float_bits(f->velX23c), (unsigned)float_bits(f->velZ240),
                    (unsigned)float_bits(f->f244), (unsigned)float_bits(health));
        }
    }
    fputc('\n', s_file);
    fflush(s_file);
}
