// Self-tests for the weather-particle dt guard of src/game/clock_fixes.cpp
// (review 2.7, [camera] cameradtfix = snap). See src/core/selftest.h.
//
// Both weather updates are FULL rebuilds now (rain 0x004d5ba0 since M127d-1,
// snow/chase 0x004d79b0 since M127d-2, both RE_REPLACE_SIG), so both tests use
// the plain RE_SELFTEST: side 0 is the original code, side 1 the C body, with
// [camera] cameradtfix forced off so the rebuilt arithmetic must equal the
// original bit for bit. The runner then compares the object, the argument
// vectors and the whole .data/.bss. (The old RE_SELFTEST_SIDES form - side 1
// running CamFix_RunUpdate in snap mode around the original - is still
// supported through st_weather_case's `wrapped` parameter; no test uses it.)
//
// What the cases cover (asm read 2026-11-10, python tools/scripts/asm.py):
//   - entry: [ESI+4] != 0 (else plain return), gate FCOMP [ESI+0x40] vs 0.0
//     ([0x0053d3e4] / [0x0053d374] = 00000000); snap path vs interpolation block.
//   - [ESI+8] != 0: the particle loop that needs no Direct3D (chase
//     0x004d7b40..0x004d7cf2, rain 0x004d5d70..0x004d5f8f); it returns without
//     the render-state calls 0x004721b0/0x00472250, which need a device. The
//     [ESI+8] == 0 loop is not run here for that reason.
//   - particle count [ESI+0xc09c] 0..4; table flag (old [ESI+0x90] bit 1)
//     random. [ESI+8] and the respawn flag (bit 3 of [ESI+0x64]) now vary
//     (1 case in 3 each): see st_weather_case - the respawns are armable since
//     the runner restores the MSVC CRT per-thread data before every side
//     (Q51/f44a2659), and the render/software-draw leg faults identically on
//     both sides where the device is missing.
//   - dt == prevDt on a division frame in about a third of the cases. On those
//     frames the original's extrapolated point is INF/NaN; it only feeds the
//     wind lookup 0x0045cc30 (and 0x004d61a0 for rain) and the respawn
//     positions. So in those cases the wind table 0x0058c038 (128x128 cells of
//     8 bytes) is filled with one value; then everything the original stores
//     must match the fix bit for bit (the counter and the running average
//     included: CamFix_SnapState). In all other cases the wind table is random.
//   - side 1 also asserts that the fix never raises the x87 zero-divide flag:
//     a ZE after the call adds an extra st.ret value, so the case fails.
#include "../core/selftest.h"
#include "../core/timing_fix.h"
#include <string.h>
#include "../data/globals.h"

namespace {
typedef void(__attribute__((thiscall)) *WeatherFn)(void *, float, const void *, const void *,
                                                    void *);

unsigned short st_fpu_sw(void)
{
    unsigned short sw;
    __asm__ volatile("fnstsw %0" : "=m"(sw));
    return sw;
}

float st_f(re_st_ctx &st, float lo, float hi)
{
    return lo + (hi - lo) * (float)st.range(0, 1000000) / 1000000.0f;
}

float st_dt(re_st_ctx &st)
{
    // The game's dt moves in 30 ms steps (timeBeginPeriod(30)); mix in others.
    switch (st.range(0, 4)) {
    case 0: return 0.0f;
    case 1: return 0.03f;
    case 2: return 0.06f;
    case 3: return 0.09f;
    default: return st_f(st, 0.0f, 0.2f);
    }
}

int g_eqCases[2], g_eqZeOrig[2];

// M143r-7/-8 render-block mock. The [ESI+8] == 0 leg opens with
// GraphicsEngine_LockBackAndZBuffers 0x004721b0 (Ghidra this session: vtable
// +0x64 on the surfaces at 0x005fe234 and 0x005fe23c - the object is PUSHed,
// so the slot callee pops 5 dwords = RET 0x14 - then copies descriptor +0x24
// into 0x005b8a08 and 0x005b7fe8) and closes with GraphicsEngine_UnlockBackAndZBuffers
// 0x00472250 (vtable +0x80, PUSH obj + 1 arg = RET 8). Without the two surfaces
// the leg faults at 0x004721c3 on both sides, which proves only the dispatch.
// With them the Lock succeeds and the particle/draw block after it runs.
// The vtable lives in DLL .bss (NOT an st.buf): Q81/Q86 showed fault-window
// stores landing on pool bytes next to the CRT heap.
static void *g_wthrVtbl[0x90 / 4];
static uint32_t g_wthrPix[2];          // descriptor +0x24 per Lock call
static int g_wthrLockN;
static uint32_t __attribute__((stdcall)) wthrLock(void *obj, void *rect, void *desc,
                                                  uint32_t flags, uint32_t extra)
{
    (void)obj; (void)rect; (void)flags; (void)extra;
    memset(desc, 0, 0x6c);
    *(uint32_t *)((uint8_t *)desc + 0x00) = 0x6c;
    *(uint32_t *)((uint8_t *)desc + 0x08) = 64;              // height
    *(uint32_t *)((uint8_t *)desc + 0x0c) = 128;             // width
    *(uint32_t *)((uint8_t *)desc + 0x10) = 0x100;           // lPitch
    *(uint32_t *)((uint8_t *)desc + 0x24) = g_wthrLockN < 2 ? g_wthrPix[g_wthrLockN]
                                                            : g_wthrPix[0];
    g_wthrLockN++;
    return 0;
}
static uint32_t __attribute__((stdcall)) wthrUnlock(void *obj, uint32_t a)
{ (void)obj; (void)a; return 0; }

// rain = 0: chase/snow 0x004d79b0, particles at +0x9c stride 0x20 (the hard
//       loop's register EDI = particle+8, i.e. starts at +0xa4; one particle
//       per iteration);
// rain = 1: Cam2/rain 0x004d5ba0, particles at +0xa0, two per 0x40 block.
// wrapped = 1: RE_SELFTEST_SIDES body (side 1 = CamFix_RunUpdate in snap mode);
// wrapped = 0: RE_SELFTEST (both sides call st.fn, the rebuilt side has the
// full body with the guard off - set by the registration below).
void st_weather_case(re_st_ctx &st, int rain, int cases, int wrapped)
{
    uint8_t *cam = (uint8_t *)st.buf(0, 0xc0b0);
    float *p1 = (float *)st.buf(1, 12);
    float *p2 = (float *)st.buf(2, 12);
    float *p3 = (float *)st.buf(3, 12);
#define F(off) (*(float *)(cam + (off)))
#define D(off) (*(uint32_t *)(cam + (off)))
    D(0x04) = 1;            // active
    // M143r-7/-8 (review 1126 blind row): +0x08 used to be pinned 1 in every
    // case, which kept the whole rendering block (the render-state pair
    // 0x004721b0 / 0x00472250 plus the software rain/snow draw tail
    // 0x004d5f92..0x004d6190 / 0x004d7cf5..0x004d7dd0 and its callees
    // 0x004d61f0 / 0x004d6290 / 0x004d62d0 / 0x004d7de0 / 0x004d7eb0) out of
    // the test. 1 case in 3 now clears it: those callees run as 1998 code on
    // BOTH sides (the selftest installs no hooks), so where the unfurnished
    // device or a NULL draw-function pointer faults, both sides fault at the
    // same instruction - which is itself the check that the rebuilt dispatch
    // chose the same leg. What ran before the fault is still compared.
    D(0x08) = (st.range(0, 2) == 0) ? 0u : 1u;
    int respawnArm = (int)st.range(0, 2);       // 1 in 3 arms bit 3 of +0x64
    // Surfaces for the Lock/Unlock pair above (slots 4-7; 7 is the last slot the
    // harness allows). The pixel buffers are st.buf so the pixels the draw block
    // writes ARE part of the comparison; the vtable is the DLL static above.
    uint8_t *backSfc = (uint8_t *)st.buf(4, 8);
    uint8_t *zSfc = (uint8_t *)st.buf(5, 8);
    g_wthrPix[0] = (uint32_t)(uintptr_t)st.buf(6, 0x4000);
    g_wthrPix[1] = (uint32_t)(uintptr_t)st.buf(7, 0x4000);
    memset(g_wthrVtbl, 0, sizeof g_wthrVtbl);
    g_wthrVtbl[0x64 / 4] = (void *)&wthrLock;
    g_wthrVtbl[0x80 / 4] = (void *)&wthrUnlock;
    *(uint32_t *)backSfc = (uint32_t)(uintptr_t)g_wthrVtbl;
    *(uint32_t *)zSfc = (uint32_t)(uintptr_t)g_wthrVtbl;
    *(volatile uint32_t *)0x005fe234 = (uint32_t)(uintptr_t)backSfc;   // back buffer
    *(volatile uint32_t *)0x005fe23c = (uint32_t)(uintptr_t)zSfc;      // z buffer
    g_wthrLockN = 0;
    for (int i = 0; i < 3; i++) {
        F(0x2c + 4 * i) = st_f(st, -100.0f, 100.0f); // previous target
        p1[i] = st_f(st, -100.0f, 100.0f);
        p2[i] = st_f(st, -100.0f, 100.0f);
        p3[i] = st_f(st, -100.0f, 100.0f);           // new target
    }
    float prevDt = st_dt(st);
    int eq = st.range(0, 2) == 0;
    float dt = eq ? prevDt : st_dt(st);
    F(0x38) = prevDt;
    F(0x3c) = st_f(st, -0.1f, 0.1f);                 // running average of dt - prevDt
    uint32_t c = st.range(0, 19);
    F(0x40) = c < 4 ? 0.0f : c < 18 ? (float)st.range(1, 30) : st_f(st, 0.5f, 40.0f);
    if (c == 19 && st.range(0, 3) == 0)
        D(0x40) = 0x7fc00000;                        // NaN counter: FCOMP unordered -> snap path
    F(0x44) = st_f(st, -2.0f, 2.0f);                 // wind scale
    F(0x48) = st_f(st, 0.0f, 0.05f);
    F(0x4c) = st_f(st, 0.0f, 5000.0f);               // respawn distance^2
    F(0x50) = st_f(st, 0.0f, 2.0f);
    F(0x54) = st_f(st, -50.0f, 50.0f);
    F(0x58) = st_f(st, -60.0f, 60.0f);               // respawn height
    F(0x5c) = st_f(st, -5.0f, 5.0f);
    F(0x60) = st_f(st, -5.0f, 5.0f);
    // Bit 3 of +0x64 gates the respawn (Cam2_ShouldRespawn / Cam2_RespawnParticle
    // / Cam2_StoreCamSpace and the snow respawn 0x004d7de0). The old note said a
    // respawn calls Crt_Rand 0x005283a0 "whose CRT per-thread-data locator hangs
    // the self-test process" - that cap is stale: since f44a2659 the runner
    // restores the MSVC PTD image before EVERY side (selftest.cpp:144-146, 669-
    // 673) so _holdrand and errno are identical and deterministic on both sides.
    // 1 case in 3 sets the bit; the rand draws come from the same 1998 CRT on
    // both sides, so the respawned particle positions are compared.
    D(0x64) = st.rand() | (respawnArm == 0 ? 8u : 0u);
    F(0x68) = st_f(st, 0.0f, 20.0f);                 // fall speed
    F(0x6c) = st_f(st, 0.0f, 0.01f);                 // distance -> table index (0..7, 0x004d6290)
    for (int i = 0; i < 8; i++)
        D(0x70 + 4 * i) = st.rand();
    D(0x90) = st.rand();                             // bit 1: table update this frame
    st.fill(cam + 0x94, 8);
    int count = (int)st.range(0, 4);
    if (rain)
        count &= ~1;                                 // the rain loop steps by 2
    D(0xc09c) = (uint32_t)count;
    for (int off = 0xa0; off < 0x120; off += 4)
        F(off) = st_f(st, -60.0f, 60.0f);

    int snapFrame = !(F(0x40) < 0.0f || F(0x40) > 0.0f);
    // dt == prevDt also happens by chance when eq is 0 (two draws of 0.03).
    int bugFrame = !snapFrame && ((long double)dt - (long double)prevDt) == 0.0L;
    float *wind = (float *)g_WindGridBase_58c038;
    if (bugFrame) {
        float wx = st_f(st, -3.0f, 3.0f), wz = st_f(st, -3.0f, 3.0f);
        for (int i = 0; i < 128 * 128; i++) {
            wind[2 * i] = wx;
            wind[2 * i + 1] = wz;
        }
    } else {
        for (int i = 0; i < 128 * 128 * 2; i++)
            wind[i] = st_f(st, -3.0f, 3.0f);
    }

    __asm__ volatile("fnclex");
    if (wrapped && st.side == 1)
        CamFix_RunUpdate((CamFixUpdateFn)st.fn, CAMFIX_DT_SNAP, cam, dt, p1, p2, p3);
    else
        st.call<WeatherFn>((void *)cam, dt, (const void *)p1, (const void *)p2, (void *)p3);
    st.ret((uint32_t)g_wthrLockN);     // 2 = the render block ran and unlocked
    int ze = (st_fpu_sw() & 4) != 0;
    __asm__ volatile("fnclex");

    if (bugFrame) {
        g_eqCases[st.side]++;
        g_eqZeOrig[st.side] += ze;
    }
    if (wrapped && st.side == 1 && ze)
        st.ret(0xDEAD0001u); // the fix divided by zero: fail the case
    if (wrapped && st.side == 1 && st.index == cases - 1) {
        re_log("selftest %s: %d of %d cases were dt == prevDt division frames; zero-divide flag "
               "after the original: %d, after snap mode: %d",
               rain ? "0x004d5ba0" : "0x004d79b0", g_eqCases[1], cases, g_eqZeOrig[0],
               g_eqZeOrig[1]);
        g_eqCases[0] = g_eqCases[1] = g_eqZeOrig[0] = g_eqZeOrig[1] = 0;
    }
#undef F
#undef D
}
} // namespace

// M127d-2: the full rebuild of the snow update. Guard off = the original
// arithmetic on both sides (dt==prevDt frames divide in the original AND in
// the rebuilt body; the wind grid is then constant, so the INF/NaN chain
// still ends in bit-equal values).
RE_SELFTEST(0x004d79b0, "CamChase_UpdateFrame (snow) full rebuild, cameradtfix=off", 300)
{
    CamFix_ForceDtMode(CAMFIX_DT_OFF);
    st_weather_case(st, 0, 300, 0);
}

// M127d-1: the full rebuild of the rain update. Guard off = the original
// arithmetic (the dt==prevDt frames divide on BOTH sides; the wind grid is
// then constant so the INF/NaN chain still ends in matching values).
RE_SELFTEST(0x004d5ba0, "Cam2_Update (rain) full rebuild, cameradtfix=off", 300)
{
    CamFix_ForceDtMode(CAMFIX_DT_OFF);
    st_weather_case(st, 1, 300, 0);
}

// ---------------------------------------------------------------------------
// M138h (Tier A asmc branch-signedness audit): 0x004a4044 CMP EDI,EBX(0) +
// 0x004a404c JBE 004a4191 (pack asm dump) skip the tick loop ONLY when
// g_TicksThisFrame == 0 UNSIGNED; a negative value enters it (bottom test
// 004a4184 CMP EAX,EDI / JC unsigned). The C had a signed `numTicks > 0` -
// FIXED to `numTicks != 0` (behaviour changes only for negative
// g_TicksThisFrame). Not self-testable:
// ---------------------------------------------------------------------------
// RE_SELFTEST_SKIP(0x004a3d40): Clock_MissionTick calls timeGetTime through the IAT (004a3d6e MOV EBP,[0x006007b0], CALL EBP at 004a3dc3/004a3eeb/004a3f98 in the pack asm dump) -> wall-clock values -> NONDET on both sides, and it walks the whole live game graph: 004a4076..004a4162 CALL 0x00432a90/0x004675a0/0x00469840/0x0046b8f0/0x00466590 over the fortress list 0x00574c80 and the projectile pools 0x005acc40/0x005acc08/0x005acbd8, plus 0x004b10a0 (mission script VM), 0x004ae220 (camera) and 0x0049a120/0x00494790 (physics) - no mockable entry.
