// x87 helpers for bit-faithful rebuilds of MSVC 5/6 floating-point code.
//
// The original keeps intermediates on the x87 stack (80-bit) and rounds only where it
// stores (FSTP dword = float, FSTP qword = double). To get the same results:
//  - every .cpp that includes this header starts with
//        #pragma GCC optimize("excess-precision=standard")
//    (build.ps1 compiles with -std=gnu++17, whose default is excess-precision=fast: a
//    float variable may then stay unrounded in a register - checked with g++ 16.2 -S);
//  - values the original keeps on the FPU stack are `ld` (long double) locals;
//  - values the original stores to a float (local, field or pushed arg) are `float`.
//  - original functions that return in ST0 are declared as returning `ld`, so the caller
//    uses ST0 exactly as the original caller did (no extra rounding).
// The comparison helpers mirror the FCOM/FNSTSW/TEST AH patterns MSVC emits, including
// what happens for unordered (NaN) operands, where C's own operators differ:
//   TEST AH,0x01 (C0)  -> "a < b or unordered"   = !(a >= b)
//   TEST AH,0x40 (C3)  -> "a == b or unordered"  = !(a < b || a > b)
//   TEST AH,0x41 (C0|C3) -> "a <= b or unordered" = !(a > b)
#pragma once
#include <stdint.h>
#include <fenv.h>

typedef long double ld;

// C0 set: a < b, or unordered.
static inline bool x87_c0(ld a, ld b) { return !(a >= b); }
// C3 set: a == b, or unordered.
static inline bool x87_c3(ld a, ld b) { return !(a < b || a > b); }
// C0 or C3 set: a <= b, or unordered.
static inline bool x87_c0c3(ld a, ld b) { return !(a > b); }

// MSVC __ftol (0x005283d0; asm read at decomp line 384364 THIS session):
// FSTCW word, OR AH,0x0c (RC bits -> truncate toward zero), FLDCW, FISTP qword,
// FLDCW restore, return low dword (out of int64 range: x87 integer indefinite
// value, low dword 0). The bare cast (int32_t)(int64_t)v FISTs with the CURRENT
// control word (nearest-even) and differs whenever the value has a fraction;
// the self-test of 0x00444340 caught it.
// (The first attempt used inline fldcw/fistpq asm; the "t" input with a
// self-consuming asm left values on the FPU stack - the self-test flagged
// "rebuilt leaves 7 value(s)". fesetround/fesetenv do the same CW dance.)
static inline int32_t x87_ftol(ld v)
{
    fenv_t env;
    int64_t i64;
    fegetenv(&env);                       // the full current control word
    fesetround(FE_TOWARDZERO);            // 005283df OR AH,0x0c
    i64 = (int64_t)v;                     // 005283e9 FISTP qword (respects CW)
    fesetenv(&env);                       // 005283ec FLDCW [EBP-2]: exact restore
    return (int32_t)i64;                  // 005283ef/005283f2: low dword
}

// FSQRT on the 80-bit value (no libm call, no errno path).
static inline ld x87_fsqrt(ld v)
{
    __asm__("fsqrt" : "+t"(v));
    return v;
}

// FSIN / FCOS on the 80-bit value (opcodes d9fe/d9ff, seen in
// decomp/strat_all.asm e.g. at 0x0045c14c and 0x0045c15d). Used by the
// M029 SceneVis_Construct rebuild (0x004d8c00), which had them inline.
static inline ld x87_fsin(ld v)
{
    __asm__("fsin" : "+t"(v));
    return v;
}
static inline ld x87_fcos(ld v)
{
    __asm__("fcos" : "+t"(v));
    return v;
}

// FLDLN2: the hardware ln2 constant in the CURRENT control word's precision model
// (the push is exact 64-bit; only arithmetic rounds - same as 1998).
static inline ld x87_fldln2(void)
{
    ld r;
    __asm__("fldln2" : "=t"(r));
    return r;
}

// FYL2X (opcode F1): ST(1) = ST(1) * log2(ST(0)), then pop. x87_fyl2x(a, b) = a *
// log2(b) with the HARDWARE log2 (not libm log2f, which is correctly rounded).
// Seen in decomp/strat_all.asm at 0x004ca1a2/0x004ca1a6/0x004ca1c3 (8-bit texture pow2
// dims) and 0x004caf0f/0x004caf13/0x004caf2a (16-bit), where ln2/log2(2.0) is first
// folded to a CW-rounded ln2 (Lc) and the divisions FDIV by that Lc.
static inline ld x87_fyl2x(ld a, ld b)
{
    __asm__("fldt %1\n\tfyl2x" : "+t"(a) : "m"(b));
    return a;
}

// FPATAN (opcode DE) = ATAN2 of ST(1)/ST(0): x87_fpatan(y, x) pushes x over y and
// returns the 80-bit hardware result. Seen in decomp/strat_all.asm at 0x004d8c3b
// (FLD qword [0x0053d488] = 1.0, FLD1, FPATAN) inside SceneVis_Construct. The 1998
// build used the hardware FPATAN, which differs slightly from a libm atan2 -
// keep the opcode so downstream FSIN/FCOS inputs match.
static inline ld x87_fpatan(ld y, ld x)
{
    __asm__("fldt %1\n\tfpatan" : "+t"(y) : "m"(x));
    return y;
}

// Bit copies of a float through an integer register (the original's MOV of a float field).
static inline uint32_t f2u(float f)
{
    union { float f; uint32_t u; } c;
    c.f = f;
    return c.u;
}
static inline float u2f(uint32_t u)
{
    union { float f; uint32_t u; } c;
    c.u = u;
    return c.f;
}
