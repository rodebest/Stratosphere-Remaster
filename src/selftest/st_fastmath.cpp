// I37 chunk 2 (session 138): differential self-tests for the M051 fast-math rebuilds.
// src/game/explore.cpp:FastMath_Atan2 (0x004ad920, __stdcall RET 8).
//
// Since 11.65/11.66 the cases also draw +-0 (the divisor is always the larger of
// |y|,|x|, so nothing divides by zero) and NaN. Step-0.5 values over
// [-500,500] sweep both |y|<|x| and |y|>|x| branches and the sign quadrant
// tests (all four FCOMP operands sit at 0x0053d04c = 0.0f, file bytes verified;
// the multipliers 0.5f/0.25f are at 0x0053d044/0x0053d048); the x=y injection
// hits the f1==f2 (pi/4) branch; the tiny (0.01..1.00) injection sweeps the
// (f*-4096.0)/g ratio across the full -4096..0 table index range. The first
// run of this test caught a wrong hand-read of the constant bytes: with the
// (wrong) 0.5f threshold the rebuilt side disagreed with the original on
// case 2 (y=0.63, x=0.11) - with 0.0f all 500 cases match byte-exact.
#include "../core/selftest.h"
#include <string.h>  // memcpy (0x004adb70 bit-pattern case)

RE_SELFTEST(0x004ad920, "FastMath_Atan2", 500) {
    // Q12 (work log 11.65): the original returns the 80-bit ST0 unrounded; compare all of it.
    typedef long double (__attribute__((stdcall)) *Atan2T)(float, float);  // RET 8
    float y = (float)(int32_t)st.range(0, 2000) * 0.5f - 500.0f;
    float x = (float)(int32_t)st.range(0, 2000) * 0.5f - 500.0f;
    if ((st.rand() & 3) == 0)
        x = y;                                   // f1 == f2 -> pi/4 branch
    if ((st.rand() & 3) == 0) {                  // tiny |x|,|y| in [0.01, 1.00]
        y = (float)(int32_t)st.range(1, 100) * 0.01f;
        x = (float)(int32_t)st.range(1, 100) * 0.01f;
    }
    // Zero inputs: the divisor is always the larger of |y|,|x|, so only (0,0) reaches the
    // f1 == f2 branch and no case divides by zero. +-0 hits the "<= 0" abs tests.
    switch (st.rand() & 15) {
    case 0: y = 0.0f; break;
    case 1: x = 0.0f; break;
    case 2: y = 0.0f; x = 0.0f; break;
    case 3: y = -0.0f; break;
    case 4: x = -0.0f; break;
    default: break;
    }
    // NaN (work log 11.66): the unordered FCOMPs set C3|C2|C0; the AI steering tests feed it.
    switch (st.rand() & 15) {
    case 0: y = __builtin_nanf(""); break;
    case 1: x = __builtin_nanf(""); break;
    case 2: y = x = __builtin_nanf(""); break;
    case 3: y = -__builtin_nanf(""); break;
    default: break;
    }
    st.ret_ld(st.call<Atan2T>(y, x));
}

// FastMath_Tan (0x004ad9f0, __stdcall RET 4): sweep [-500,500] rad (crosses both
// table branches and every sign quadrant many times), tiny |a|, and exact-ish
// multiples of pi/8192 (k*0.00038349514f) where (8192/pi)*angle lands within an
// ulp of an integer index - catches a compile-folded (double) 8192/pi constant
// diverging from the original's 80-bit x87 divide.
RE_SELFTEST(0x004ad9f0, "FastMath_Tan", 300) {
    // M145-40 (row r2_s0129, ST0_80BIT_TRUNCATED_IN_TEST - TRUE): the return is
    // the raw x87 register - asm read THIS session: 004ada05 AND EAX,0x1fff /
    // 004ada0a CMP EAX,0x1000 / 004ada0f JLE 004ada22; the mirror arm 004ada11-1d
    // is `SHL EAX,2; MOV ECX,0x561dc0; SUB ECX,EAX; FLD dword [ECX]; FCHS`, the
    // forward arm 004ada22 is `FLD dword [EAX*4 + 0x559dc0]`, RET 0x4 at
    // 004ada1f/004ada29. Both FLD-dword values sit in ST(0) as 80-bit. The old
    // float-typed st.call truncated that in the harness (FSTP dword). Same fix as
    // the sibling Q12 rows above: long-double pointer type + st.ret_ld.
    // The 0x1000 gate (CMP/JLE, the signed boundary between the forward table and
    // the FCHS mirror) is now pinned: mode 3 lands idx at 0x0fff/0x1000/0x1001
    // (like the 0x004ada30 edge arm; the k*pi/8192 product keeps ftol within an
    // ulp of k), and the -a variant wraps through `ftol negative -> AND 0x1fff`.
    typedef long double (__attribute__((stdcall)) *TanT)(float);  // RET 4
    float a;
    int mode = (int)(st.rand() & 3);
    if (mode == 0)
        a = (float)(int32_t)st.range(0, 2000) * 0.5f - 500.0f;
    else if (mode == 1)
        a = (float)(int32_t)st.range(0, 20000) * 0.00038349514f;
    else if (mode == 2)
        a = ((float)(int32_t)st.range(0, 400) - 200.0f) * 0.001f;
    else {
        int32_t edge = 0x1000 + (int32_t)st.range(0, 2) - 1;      // 0xfff/0x1000/0x1001
        a = (float)edge * 0.00038349514f;
        if ((st.rand() & 1) == 0) a = -a;
    }
    st.ret_ld(st.call<TanT>(a));
}

// FastMath_Cos (0x004ada30, __stdcall RET 4): big sweep (both sign/abs paths and
// all four quadrant folds), k*pi/8192 multiples (idx near integer AND near the
// 0x1000/0x2000/0x3000 fold edges - edge-1..edge+1 injected separately), tiny |a|.
RE_SELFTEST(0x004ada30, "FastMath_Cos", 300) {
    typedef float (__attribute__((stdcall)) *CosT)(float);  // RET 4
    float a;
    int mode = (int)(st.rand() & 3);
    if (mode == 0)
        a = (float)(int32_t)st.range(0, 2000) * 0.5f - 500.0f;
    else if (mode == 1) {
        a = (float)(int32_t)st.range(0, 8192) * 0.00038349514f;
        if ((st.rand() & 1) == 0) a = -a;                 // the |angle| path
    } else if (mode == 2)
        a = ((float)(int32_t)st.range(0, 400) - 200.0f) * 0.001f;
    else {
        int32_t edge = 0x1000 * (1 + (int32_t)st.range(0, 2));   // 0x1000/2000/3000
        a = (float)(edge + (int32_t)st.range(0, 2) - 1) * 0.00038349514f;
        if ((st.rand() & 1) == 0) a = -a;
    }
    st.ret(st.call<CosT>(a));
}

// FastMath_RandomMod (0x004adab0) has NO test in THIS file: it is armed in
// st_explore.cpp (M136s chunk 5, session 533). The old blocker - rand()
// (0x005283a0) starts with a CALL to the CRT per-thread-data locator
// 0x0052bdf0, which could not complete under STRAT_RE_SELFTEST and HUNG the
// selftest process (twice on 2026-10-31, each time killed by the 10-minute
// watchdog) - was fixed by the Q51/M135c per-side CRT MT/PTD reset in
// selftest.cpp; see st_component.cpp:604-607, where caller tests now arm
// their random picks through 0x004adab0. The game always calls it with
// mod > 0 (count fields); the mod == 0 #DE arm is tested there as a paired
// fault.

// FastMath_NormalizeAngleRadians (0x004adac0, ECX = float* in/out, RET 0):
// fmodl(x, pi+pi from 0x0053d038) + float store/reload + one strict +-pi fold.
// Mode 1 sweeps |x| to ~3500 rad: that is the CRT-FPREM-vs-C99-fmodl check.
// Mode 3 straddles +-pi with k*(pi/1024) angles.
RE_SELFTEST(0x004adac0, "FastMath_NormalizeAngleRadians", 250) {
    typedef void (__attribute__((thiscall)) *NormT)(float *);  // ECX, RET 0
    float *p = (float *)st.buf(0, 4);
    float a;
    int mode = (int)(st.rand() & 3);
    if (mode == 0)
        a = (float)(int32_t)st.range(0, 2000) * 0.5f - 500.0f;
    else if (mode == 1)
        a = (float)(int32_t)st.range(0, 14000) * 0.5f - 3500.0f;
    else if (mode == 2)
        a = ((float)(int32_t)st.range(0, 400) - 200.0f) * 0.01f;
    else {
        int32_t k = (int32_t)st.range(1018, 1030);
        a = (float)k * 0.0030679616f;
        if ((st.rand() & 1) == 0) a = -a;
    }
    // +-0 and exact multiples of 2pi (work log 11.66): the CRT fmod returns +0 for a -0
    // dividend. NaN is NOT drawn: the original times out on it under the harness (the
    // CRT's error path), so NaN headings stay untested.
    switch (st.rand() & 15) {
    case 0: a = 6.28318548f * (float)((int32_t)st.range(1, 4)); break;   // 2pi_f * k, exact
    case 1: a = -6.28318548f * (float)((int32_t)st.range(1, 4)); break;
    case 2: a = 0.0f; break;
    case 3: a = -0.0f; break;
    default: break;
    }
    *p = a;
    st.call<NormT>(p);
    st.ret(*p);
}

// FastMath_AngleDeltaRadians (0x004adb20, __stdcall RET 8): b - a, ONE +-2pi
// wrap. mode 0/1 hit d == +-pi exactly (both inclusive edges fold); mode 2
// shows the single-wrap behaviour (|d| = 1401 stays > pi, no loop).
RE_SELFTEST(0x004adb20, "FastMath_AngleDeltaRadians", 250) {
    // Q12 (work log 11.65): 80-bit ST0 return, compared in full.
    typedef long double (__attribute__((stdcall)) *AdT)(float, float);  // RET 8
    float a = (float)(int32_t)st.range(0, 4000) * 0.001f - 2.0f;
    float b = (float)(int32_t)st.range(0, 4000) * 0.001f - 2.0f;
    int mode = (int)(st.rand() & 7);
    if (mode == 0) b = a + 3.14159274f;
    if (mode == 1) b = a - 3.14159274f;
    if (mode == 2) { a = -700.5f; b = 700.5f; }
    if (mode == 3) a = 0.0f;                     // zero inputs
    if (mode == 4) b = 0.0f;
    if (mode == 5) { a = 0.0f; b = -0.0f; }
    st.ret_ld(st.call<AdT>(a, b));
}

// FastMath_Vec2DotNormalized (0x004adb70, __fastcall ECX = v1, EDX = v2, RET 0).
// UNBLOCKED 2026-11-08: the session-139 model came from a misread FXCH (see the
// explore.cpp block). The result is compared as the full 80-bit ST(0) (ret_ld):
// the original returns it unrounded and caller 0x00433660 keeps it on the stack.
// Modes: 0/5-7 general vectors (signs, magnitudes 0.001..1000); 1 v2 = {0,0}
// (lenMf == 0 tail -> |v1|; 1 in 4 of these is the old failing pair
// 0x399bb6ab/0xb8841edf); 2 v1 = {0,0} (R == 0 tail); 3 tiny |v2| ~1e-22..1e-25
// (80-bit squares stay normal, the FLOAT lenM spill is still non-zero);
// 4 unit v2 = {1,0}.
static float st_vdn_val(re_st_ctx &st)
{
    float m = (float)(int32_t)st.range(1, 2000) * 0.5f;      // 0.5..1000
    float s = (float)(int32_t)st.range(1, 1000) * 0.001f;    // 0.001..1
    float v = ((st.rand() & 1) ? m : s);
    return (st.rand() & 1) ? -v : v;
}
RE_SELFTEST(0x004adb70, "FastMath_Vec2DotNormalized", 400) {
    typedef long double (__attribute__((fastcall)) *VdnT)(const float *, const float *);
    float *v1 = (float *)st.buf(0, 8);
    float *v2 = (float *)st.buf(1, 8);
    v1[0] = st_vdn_val(st); v1[1] = st_vdn_val(st);
    v2[0] = st_vdn_val(st); v2[1] = st_vdn_val(st);
    int mode = (int)(st.rand() & 7);
    if (mode == 1) {
        v2[0] = v2[1] = 0.0f;
        if ((st.rand() & 3) == 0) {                          // old failing case
            uint32_t a = 0x399bb6abu, b = 0xb8841edfu;
            memcpy(&v1[0], &a, 4); memcpy(&v1[1], &b, 4);
        }
    } else if (mode == 2) {
        v1[0] = v1[1] = 0.0f;
    } else if (mode == 3) {
        v2[0] *= 1e-22f; v2[1] *= 1e-22f;                    // tiny |M|, lenMf != 0
    } else if (mode == 4) {
        v2[0] = 1.0f; v2[1] = 0.0f;                          // unit M
    }
    st.ret_ld(st.call<VdnT>(v1, v2));
}
