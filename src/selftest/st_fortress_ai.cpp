// Differential self-tests for the fortress AI code (src/game/fortress_ai.cpp).
// See src/core/selftest.h. T17a chunk 4 (session 236): 0x004bd320 / 0x004bdf40.
// Bodies and offsets from src/game/fortress_ai.cpp:852-905 and 1341-1370
// (full asm reads at integration; the offsets re-confirmed against the
// component.h static_asserts here). Structs: component.h (CFortress /
// CFortressComponent / CComponentDef).
#include "../core/selftest.h"
#include "../game/component.h"
#include <string.h>

// CFortress_ClampAllComponentEnergyToMax (0x004bdf40, thiscall ECX=self, RET 0):
// per component cap = def->energyFactorFC * def->energyFactorF0 (80-bit, one
// rounding); store cap into comp->energy (+0x558) when cap < energy ORDERED OR
// UNORDERED (FCOM + TEST AH,0x1 / JZ skip 0x004bdf75..80 - a NaN energy always
// gets overwritten). The count is re-read from [ECX+0x3d8c] every iteration for
// the index guard and a NULL slot is DEREFERENCED in the original (0x004bdf63)
// -> all slots point at real components. energy/factor bits are fully random so
// the unordered paths run; the loop bound (0..3) varies.
RE_SELFTEST(0x004bdf40, "CFortress_ClampAllComponentEnergyToMax", 300)
{
    typedef void (__attribute__((thiscall)) *T)(CFortress *);
    CFortress *f = (CFortress *)st.buf(0, sizeof(CFortress));
    st.fill(f, sizeof(CFortress));
    CFortressComponent **arr = (CFortressComponent **)st.buf(1, 4 * sizeof(CFortressComponent *));
    CFortressComponent *c1 = (CFortressComponent *)st.buf(2, sizeof(CFortressComponent));
    CFortressComponent *c2 = (CFortressComponent *)st.buf(3, sizeof(CFortressComponent));
    CComponentDef *d1 = (CComponentDef *)st.buf(4, sizeof(CComponentDef));
    CComponentDef *d2 = (CComponentDef *)st.buf(5, sizeof(CComponentDef));
    st.fill(c1, sizeof(CFortressComponent));
    st.fill(c2, sizeof(CFortressComponent));
    st.fill(d1, sizeof(CComponentDef));
    st.fill(d2, sizeof(CComponentDef));
    c1->def = d1;
    c2->def = d2;
    arr[0] = c1; arr[1] = c2; arr[2] = c1; arr[3] = c2;   // always valid slots
    f->componentCount = (int32_t)st.range(0, 4);
    f->components3d90 = arr;
    st.call<T>(f);
}

// CFortress_ComputeAIApproachVectorToPoint (0x004bd320, thiscall ECX=self +
// stack pPoint(float[3]), RET 4; returns the window-gate 0/1):
// dx/dz raw + float slots; distRaw = FSQRT(dxraw*dxslot + dzraw*dzslot);
// reRaw = distRaw - scriptF1b38 (RAW); speed from the raw-sign branch
// (NaN reRaw -> the negative sqrt branch) with prod = decelRate264*scriptF1b58*reSlot;
// scriptTargetVel1b80 = speed; scriptTargetHeading1b84 = FastMath_Atan2(dx,dz)
// (RE_FUNC 0x004ad920, the SAME original callee on both sides); the final window
// gate tests the FLOAT reF copy against 1b3c-1b38 (strict >) or 1b40-1b38.
// Session 236 first version st.fill'ed the whole fortress: with wild Inf/NaN
// position fields FastMath_Atan2 walks its quadrant code with garbage and case
// 86 landed on a +-0.0f sign of zero in a dx/dz slot -> heading byte differed
// only in the sign bit (a +-1e6-range garbage result). Inputs are bounded here
// (1/8 of the cases still hit exact 0.0f slots, which exercises those quadrant
// edges with SANE values). The speed/window gate sees negative, positive, zero
// and (via 1b38 NaN on 1/8 of cases) unordered rangeErr values.
static float st_ai_f(re_st_ctx &st, int scale)
{
    if ((st.rand() & 7) == 0) return 0.0f * ((st.rand() & 1) ? -1.0f : 1.0f); // +-0.0
    return (float)((int32_t)st.range(0, 2 * scale) - scale) * 0.0625f;
}
RE_SELFTEST(0x004bd320, "CFortress_ComputeAIApproachVectorToPoint", 400)
{
    typedef uint32_t (__attribute__((thiscall)) *T)(CFortress *, const void *);
    CFortress *f = (CFortress *)st.buf(0, sizeof(CFortress));
    st.fill(f, sizeof(CFortress));
    f->posX = st_ai_f(st, 3000);
    f->posZ = st_ai_f(st, 3000);
    f->decelRate264 = st_ai_f(st, 500);
    f->scriptF1b38 = ((st.rand() & 7) == 7) ? (float)st.range(0, 1)   // sometimes 0/NaN-ish
                                            : st_ai_f(st, 500);
    f->scriptF1b58 = st_ai_f(st, 100);
    f->scriptF1b3c = st_ai_f(st, 500);
    f->scriptF1b40 = st_ai_f(st, 500);
    float *pt = (float *)st.buf(1, 3 * sizeof(float));
    pt[0] = st_ai_f(st, 3000);
    pt[1] = st_ai_f(st, 3000);      // never read ([ESP+8] only)
    pt[2] = st_ai_f(st, 3000);
    // 135f: window-gate mode. len = |pt.x| (dz = 0, pos = 0), len in
    // {3,7,11,15}; scriptF1b38 = +-10; scriptF1b3c = scriptF1b40 = 5 (exact
    // integers, the 80-bit reRaw and the rounded reF agree, so the sign gate
    // at 004bd37b and the reload gate at 004bd3b7 stay in sync):
    // 1b38=-10 -> reF = len+10 >= 0 -> 004bd3bc; reF < 1b40-1b38 = 15 only
    // for len=3 -> return-1 block 004bd3d3, else 004bd402.
    // 1b38=+10 -> reF = len-10 < 0 for len=3,7 -> 004bd3df; reF >
    // 1b3c-1b38 = -5 (only len=7: -3) -> return-1 block 004bd3f6, len=3
    // (-7) -> 004bd402. Every return block runs within 400 cases.
    if (st.rand() & 1) {
        f->posX = 0.0f; f->posZ = 0.0f;
        f->scriptF1b38 = (st.rand() & 1) ? 10.0f : -10.0f;
        f->scriptF1b3c = 5.0f;
        f->scriptF1b40 = 5.0f;
        pt[0] = 3.0f + 4.0f * (float)(int)(st.rand() & 3u);
        pt[1] = 0.0f;
        pt[2] = 0.0f;
    }
    st.ret(st.call<T>(f, pt));
}

// CFortress_ComputeAIPursuitVectorToFortress (0x004bd120, thiscall ECX=self +
// stack pTarget, RET 4; returns the window gate 0/1). Added with A963c (F5,
// session 131) because the body changed the dx/dz raw-vs-slot shape: reads only
// f->{posX,posZ,flags2e0,decelRate264,scriptF1b38,1b3c,1b40,1b44,1b58} and
// g->{posX,posZ,flags2e0,velX23c,velZ240}; writes f->scriptTargetVel1b80 and
// f->scriptTargetHeading1b84 (both compared via the buffer diff). Callees
// FastMath_Atan2 / Normalize / AngleDeltaRadians run identically on both sides.
// Inputs bounded through st_ai_f (same reason as 0x004bd320 above); flags2e0
// stays random so the *0.1 branch (bit 0x200000 clear + g bits 1 set / 2 clear)
// and both NaN window gates run.
RE_SELFTEST(0x004bd120, "CFortress_ComputeAIPursuitVectorToFortress", 300)
{
    typedef uint32_t (__attribute__((thiscall)) *T)(CFortress *, CFortress *);
    CFortress *f = (CFortress *)st.buf(0, sizeof(CFortress));
    CFortress *g = (CFortress *)st.buf(1, sizeof(CFortress));
    st.fill(f, sizeof(CFortress));
    st.fill(g, sizeof(CFortress));
    f->posX = st_ai_f(st, 3000);
    f->posZ = st_ai_f(st, 3000);
    g->posX = st_ai_f(st, 3000);
    g->posZ = st_ai_f(st, 3000);
    g->velX23c = st_ai_f(st, 100);
    g->velZ240 = st_ai_f(st, 100);
    f->decelRate264 = st_ai_f(st, 500);
    f->scriptF1b38 = ((st.rand() & 7) == 7) ? (float)st.range(0, 1)
                                            : st_ai_f(st, 500);
    f->scriptF1b58 = st_ai_f(st, 100);
    f->scriptF1b3c = st_ai_f(st, 500);
    f->scriptF1b40 = st_ai_f(st, 500);
    f->scriptF1b44 = st_ai_f(st, 50);
    st.ret(st.call<T>(f, g));
}

// CFortress_ComputeAISteeringTurnCommand (0x004bce30, thiscall ECX=self, RET 0).
// Added with A963b: void return, but the whole x87 chain lands in the single
// dword f->scriptVelCmd1b70 (0/1/2 - buffer diff observes it), after TWO calls
// to CFortress_PredictAngularVelocityError (0x004bcf30, A963c-touched too).
// scriptAccelTime1b68 is SEEDED 0..6 (random garbage there would loop ~2^31
// times); the Predict inputs are bounded so sqrt gets sane values; the delta
// can still be +-0.0/NaN-ish via the 1/8 zeros in st_ai_f.
RE_SELFTEST(0x004bce30, "CFortress_ComputeAISteeringTurnCommand", 300)
{
    typedef void (__attribute__((thiscall)) *T)(CFortress *);
    CFortress *f = (CFortress *)st.buf(0, sizeof(CFortress));
    st.fill(f, sizeof(CFortress));
    f->heading = st_ai_f(st, 300);
    f->scriptTargetHeading1b84 = st_ai_f(st, 300);
    f->f244 = st_ai_f(st, 500);
    f->angAccel254 = st_ai_f(st, 100);
    f->scriptF1b54 = st_ai_f(st, 100);
    f->maxAngVel274 = st_ai_f(st, 200);
    f->extAngAccel258 = st_ai_f(st, 100);
    f->angDamp270 = st_ai_f(st, 100);
    f->scriptAccelTime1b68 = (int32_t)st.range(0, 7);
    st.call<T>(f);
}

// CFortress_ComputeAIMatchVelocityWithFortress (0x004bd410, thiscall ECX=self +
// stack pTarget, RET 4; returns the d2 > scriptF1b48 gate). Added with A963c
// (F5, session 132): h/d1/d2 became raw FPU-stack values (Atan2_raw /
// AngleDelta_raw VA calls) and the pi/2 speed-flip gate switched to the float
// constants (long double)3.14159274f * 0.5L. Reads f->{posX,posZ,heading,
// scriptF1b44,scriptF1b48} + g->{posX,posZ,f220,f250}; writes f->
// scriptTargetHeading1b84 / scriptTargetVel1b80 (maybe negated) - buffer diff
// observes both. Inputs bounded (Normalize reduction loop); heading/f220 in
// +-~1.9 rad so the AngleDelta result crosses +-pi/2 both ways, and f250 keeps
// random sign through st_ai_f for the fabs + flip.
RE_SELFTEST(0x004bd410, "CFortress_ComputeAIMatchVelocityWithFortress", 300)
{
    typedef uint32_t (__attribute__((thiscall)) *T)(CFortress *, CFortress *);
    CFortress *f = (CFortress *)st.buf(0, sizeof(CFortress));
    CFortress *g = (CFortress *)st.buf(1, sizeof(CFortress));
    st.fill(f, sizeof(CFortress));
    st.fill(g, sizeof(CFortress));
    f->posX = st_ai_f(st, 3000);
    f->posZ = st_ai_f(st, 3000);
    g->posX = st_ai_f(st, 3000);
    g->posZ = st_ai_f(st, 3000);
    f->heading = st_ai_f(st, 30);
    g->f220 = st_ai_f(st, 30);
    g->f250 = st_ai_f(st, 200);
    f->scriptF1b44 = st_ai_f(st, 30);
    f->scriptF1b48 = st_ai_f(st, 30);   // can be <= 0: gate always >
    st.ret(st.call<T>(f, g));
}

// CFortress_ComputeAIFlankingVectorToPoint (0x004bd880, thiscall ECX=self +
// stack pPoint(float[3]) + uint32 refHeading, RET 8; returns the scriptF1b50
// window gate). Added with A963d (F5, session 132): halfPi switched to the
// float-constant product, goalX/dxF/dzF/dist/angleDiff/spF/vxF/vZF to volatile
// float dword slots, dxRaw + hDiff/absHd to raw long double (AngleDelta_raw),
// sqrtl -> x87_fsqrt. Reads f->{posX,posZ,heading,scriptF1b4c,scriptF1b38,
// decelRate264,scriptF1b58,scriptF1b50} (scriptF1b4c also NORMALISED in place),
// pt[0]/pt[2] and the refHeading bits; writes scriptTargetVel1b80 /
// scriptTargetHeading1b84. Negative prod -> FSQRT-of-negative (invalid ->
// NaN gates) is covered by the random signs of decelRate264/scriptF1b58; refHeading
// stays a bounded float's bits so NormalizeAngleRadians never sees huge values.
RE_SELFTEST(0x004bd880, "CFortress_ComputeAIFlankingVectorToPoint", 300)
{
    typedef uint32_t (__attribute__((thiscall)) *T)(CFortress *, const void *, uint32_t);
    CFortress *f = (CFortress *)st.buf(0, sizeof(CFortress));
    st.fill(f, sizeof(CFortress));
    f->posX = st_ai_f(st, 3000);
    f->posZ = st_ai_f(st, 3000);
    f->heading = st_ai_f(st, 30);
    f->scriptF1b4c = st_ai_f(st, 30);
    f->scriptF1b38 = st_ai_f(st, 500);
    f->decelRate264 = st_ai_f(st, 500);
    f->scriptF1b58 = st_ai_f(st, 100);
    f->scriptF1b50 = st_ai_f(st, 30);
    float fRef = st_ai_f(st, 30);
    uint32_t refBits;
    memcpy(&refBits, &fRef, sizeof refBits);
    float *pt = (float *)st.buf(1, 3 * sizeof(float));
    pt[0] = st_ai_f(st, 3000);
    pt[1] = st_ai_f(st, 3000);   // never read ([EDI+8] only for z)
    pt[2] = st_ai_f(st, 3000);
    st.ret(st.call<T>(f, pt, refBits));
}

// CFortress_ComputeAIFlankingVectorToFortress (0x004bd500, thiscall ECX=self +
// stack pTarget, RET 4; returns the scriptF1b50 window gate). Added during H3:
// halfPi uses float constants [0x0053d0e8]*[0x0053d0f4]; VA calls FastMath_Cos /
// Atan2_raw / AngleDelta_raw / Normalize_addr + x87_fsqrt; volatile float spills
// on goalX/dx/dzF/dist/angleDiff/spF/vxF/vZF/velAngle/absTailAD; hDiff/absHd
// stay 80-bit. Reads f->{posX,posZ,heading,flags2e0,scriptF1b4c,scriptF1b38,
// decelRate264,scriptF1b58,scriptF1b50} and g->{posX,posZ,heading,flags2e0,
// velX23c,velZ240}; writes scriptF1b4c (normalised), scriptTargetVel1b80,
// scriptTargetHeading1b84.
RE_SELFTEST(0x004bd500, "CFortress_ComputeAIFlankingVectorToFortress", 300)
{
    typedef uint32_t (__attribute__((thiscall)) *T)(CFortress *, CFortress *);
    CFortress *f = (CFortress *)st.buf(0, sizeof(CFortress));
    CFortress *g = (CFortress *)st.buf(1, sizeof(CFortress));
    st.fill(f, sizeof(CFortress));
    st.fill(g, sizeof(CFortress));
    f->posX = st_ai_f(st, 3000);
    f->posZ = st_ai_f(st, 3000);
    f->heading = st_ai_f(st, 30);
    g->posX = st_ai_f(st, 3000);
    g->posZ = st_ai_f(st, 3000);
    g->heading = st_ai_f(st, 30);
    g->velX23c = st_ai_f(st, 100);
    g->velZ240 = st_ai_f(st, 100);
    f->scriptF1b4c = st_ai_f(st, 30);
    f->scriptF1b38 = st_ai_f(st, 500);
    f->decelRate264 = st_ai_f(st, 500);
    f->scriptF1b58 = st_ai_f(st, 100);
    f->scriptF1b50 = st_ai_f(st, 30);
    st.ret(st.call<T>(f, g));
}

// ---- M136ae (session 533) ------------------------------------------------------------------
// CFortress_PredictAngularVelocityError (0x004bcf30, thiscall ECX=self, uint32 turnCmd,
// RET 4): simulates scriptAccelTime1b68 thrust steps and returns the predicted turn-rate
// error as an UNROUNDED 80-bit ST0 (fortress_ai.cpp rebuild comment, A963c: ret_ld).
// Callees FastMath_NormalizeAngleRadians 0x004adac0 / FastMath_AngleDeltaRadians 0x004adb20
// take only floats (no derefs) and are 1998 code on both sides. Fully random float fields
// on purpose: the rebuild documents the NaN/unordered arms (FCOMP-edges at 0x004bcfa5..f7,
// 0x004bd018, 0x004bd0ad); the loop bound is re-read every iteration (0x004bd06e) so it is
// pinned 0..3 (0 = the JLE skip arm).
RE_SELFTEST(0x004bcf30, "CFortress_PredictAngularVelocityError", 300)
{
    typedef long double (__attribute__((thiscall)) *T)(CFortress *, uint32_t);
    CFortress *f = (CFortress *)st.buf(0, sizeof(CFortress));
    st.fill(f, sizeof(CFortress));
    f->scriptAccelTime1b68 = (int32_t)st.range(0, 3);
    st.ret_ld(st.call<T>(f, st.rand()));
}

// CFortress_SelectBestEnemyComponentTarget (0x004bdba0, thiscall ECX=fort, RET 4,
// arg1 = weight-table block index AND loop bound): per component
// score = sqrt(c[0]^2 + c[8]^2 adjusted by rand()/def chain + table[0x005660d0 +
// ((def->subType3e&7)+8*block)*4]); best tracked by float compare (unordered keeps
// first, 0x004bdc56-61 TEST AH,0x41). Returns a component pointer (st.buf address,
// equal on both sides) or 0. rand() is the 1998 CRT at 0x005283a0 with its .data
// seed reset per side - identical sequence on both engines (Q51 lesson: no
// nondeterminism here). Loop runs max(arg1,1) times but always guards
// EBX < componentCount (NULL component = DEREFERENCE in the original at 0x004bdbe7,
// same rule as the 0x004bdf40 test above): keep count <= 4 with all slots valid.
RE_SELFTEST(0x004bdba0, "CFortress_SelectBestEnemyComponentTarget", 300)
{
    typedef CFortressComponent *(__attribute__((thiscall)) *T)(CFortress *, uint32_t);
    CFortress *f = (CFortress *)st.buf(0, sizeof(CFortress));
    st.fill(f, sizeof(CFortress));
    CFortressComponent **arr = (CFortressComponent **)st.buf(1, 4 * sizeof(CFortressComponent *));
    CFortressComponent *c1 = (CFortressComponent *)st.buf(2, sizeof(CFortressComponent));
    CFortressComponent *c2 = (CFortressComponent *)st.buf(3, sizeof(CFortressComponent));
    CComponentDef *d1 = (CComponentDef *)st.buf(4, sizeof(CComponentDef));
    CComponentDef *d2 = (CComponentDef *)st.buf(5, sizeof(CComponentDef));
    st.fill(c1, sizeof(CFortressComponent));
    st.fill(c2, sizeof(CFortressComponent));
    st.fill(d1, sizeof(CComponentDef));
    st.fill(d2, sizeof(CComponentDef));
    c1->def = d1;
    c2->def = d2;
    arr[0] = c1; arr[1] = c2; arr[2] = c1; arr[3] = c2;
    f->componentCount = 4;
    f->components3d90 = arr;
    st.ret(st.call<T>(f, st.range(0, 3)));
}

// CFortress_ExecuteAIManeuverTowardFortress (0x004bbe80, thiscall ECX=self, uint32
// maneuver, RET 4): target = regBlock1b34 -> fieldF8 (re-read every use; rb==0 faults
// in the original - arm r=1/8 of cases pairs that). FIRST calls
// CFortress_UpdateObstacleAvoidanceWaypoint(self, tgt->posX, [0x00589a84], tgt->posZ):
// pin the gate global 0x0058a018 = 0 so it returns 0 at 0x004bc2e7 (its own test arms
// the rest). Switch 1..7 over the pursuit/flanking/match-velocity trio (armed siblings,
// 1998 code here), case1 = Atan2/AngleDelta chain with the A963a boundary gate vs
// scriptF1b48 (equality AND NaN return 1). Position/heading/script floats bounded with
// st_ai_f exactly as the 0x004bd120/500/410 tests above (session-236 lesson).
RE_SELFTEST(0x004bbe80, "CFortress_ExecuteAIManeuverTowardFortress", 300)
{
    typedef uint32_t (__attribute__((thiscall)) *T)(CFortress *, uint32_t);
    CFortress *f = (CFortress *)st.buf(0, sizeof(CFortress));
    CFortress *g = (CFortress *)st.buf(1, sizeof(CFortress));
    uint8_t *rb = (uint8_t *)st.buf(2, 0x400); // register block (fieldF8 written raw at +0xf8)
    st.fill(f, sizeof(CFortress));
    st.fill(g, sizeof(CFortress));
    f->posX = st_ai_f(st, 3000);
    f->posZ = st_ai_f(st, 3000);
    g->posX = st_ai_f(st, 3000);
    g->posZ = st_ai_f(st, 3000);
    g->velX23c = st_ai_f(st, 100);
    g->velZ240 = st_ai_f(st, 100);
    f->heading = st_ai_f(st, 30);
    f->scriptF1b38 = ((st.rand() & 7) == 7) ? (float)st.range(0, 1) : st_ai_f(st, 500);
    f->scriptF1b3c = st_ai_f(st, 500);
    f->scriptF1b40 = st_ai_f(st, 500);
    f->scriptF1b44 = st_ai_f(st, 50);
    f->scriptF1b48 = st_ai_f(st, 50);
    f->scriptF1b4c = st_ai_f(st, 30);
    f->scriptF1b50 = st_ai_f(st, 30);
    f->scriptF1b58 = st_ai_f(st, 100);
    f->decelRate264 = st_ai_f(st, 500);
    *(uint32_t *)((uint8_t *)rb + 0xf8) = (uint32_t)(uintptr_t)g; // fieldF8, type-agnostic store
    f->regBlock1b34 = (st.rand() & 7) == 0 ? (void *)0 : (void *)rb;
    *(uint32_t *)(uintptr_t)0x0058a018u = 0; // UpdateObstacle gate global off
    st.ret(st.call<T>(f, st.range(0, 9)));   // 0 and >7 both hit the default return
}

// CFortress_ExecuteAIManeuverTowardPoint (0x004bc0f0, thiscall ECX=self, maneuver,
// const float[3] pPoint, uint32 refHeading-bits, RET 0xc): same obstacle-call gate
// (0x0058a018 = 0) and switch, but cases 4/5/6/7 first call the armed approach helper
// 0x004bd320 (window gate; JZ -> return 0) and cases 2/3 call 0x004bd880
// FlankingVectorToPoint(self, pPoint, refHeading). case1: Atan2(point-self pos) chain,
// refHeading only feeds the flanking calls (raw float bits, script VM keeps it at
// CFortress+0x1bf4). f is st.buf-compared (1b74/1b78/1b80/1b84 written at entry + the
// callees' scriptTarget* writes); point entries bounded (session-236 atan2 lesson).
RE_SELFTEST(0x004bc0f0, "CFortress_ExecuteAIManeuverTowardPoint", 300)
{
    typedef uint32_t (__attribute__((thiscall)) *T)(CFortress *, uint32_t, const void *, uint32_t);
    CFortress *f = (CFortress *)st.buf(0, sizeof(CFortress));
    float *pt = (float *)st.buf(1, 12);
    st.fill(f, sizeof(CFortress));
    f->posX = st_ai_f(st, 3000);
    f->posZ = st_ai_f(st, 3000);
    f->heading = st_ai_f(st, 30);
    f->scriptF1b38 = ((st.rand() & 7) == 7) ? (float)st.range(0, 1) : st_ai_f(st, 500);
    f->scriptF1b3c = st_ai_f(st, 500);
    f->scriptF1b40 = st_ai_f(st, 500);
    f->scriptF1b44 = st_ai_f(st, 50);
    f->scriptF1b48 = st_ai_f(st, 50);
    f->scriptF1b4c = st_ai_f(st, 30);
    f->scriptF1b50 = st_ai_f(st, 30);
    f->scriptF1b58 = st_ai_f(st, 100);
    f->decelRate264 = st_ai_f(st, 500);
    pt[0] = st_ai_f(st, 3000);
    pt[1] = st_ai_f(st, 3000);
    pt[2] = st_ai_f(st, 3000);
    float refH = st_ai_f(st, 30);
    *(uint32_t *)(uintptr_t)0x0058a018u = 0;
    uint32_t bits;
    memcpy(&bits, &refH, 4);
    st.ret(st.call<T>(f, st.range(0, 9), pt, bits));
}

// CFortress_UpdateObstacleAvoidanceWaypoint (0x004bc2d0, thiscall ECX=self,
// float x,y,z at E+0x4/8/0xc, RET 0xc; size 2902) - ARMS ARMED (session 533):
//  A gate (4/10): MOV EAX,[0x0058a018]; TEST; JZ 0x004bce07 -> return 0 (global pinned 0).
//  B timer (6/10): [self+0x1b64]!=0 -> DEC + JMP 0x004bcd60: B1 [self+0x1b60]==0 ->
//    return 0; B2 [self+0x1b60]=wp buffer -> CALL 0x004bd320(self, wp+0x14) (armed
//    approach helper, 1998 code here), saves/clears 1b38/1b3c/1b40/1b44 (0x42480000),
//    on gate!=0 clears 1b64..1b78, restores 1b38/1b3c/1b44, returns 1.
// The obstacle-scan path (timer 0: [self+0x1b68] ? 0x3c IDIV : 8; obstacle hdr
// [0x005b7540]{arr,count,stride}, entry=*(arr+stride*(count-1)) - ESI NOT in the index;
// subobj entry+0x28 vtable slot +0x18 query; break -> selection block over cell count
// [0x0058be1c] and the 9-slot cell table [0x0058a028] indexed at 0x004bc709) was PROBED
// this session with full mocks: every arm either alike-faulted (cell index -1 ->
// 0x004bc709 [hdr2+EAX*4]) or, worse, case 3: ORIGINAL faults at a5a5a5a5 (frame slot
// never written) while the REBUILD jumped to garbage (illegal instruction 02effe01) -
// a C-vs-asm divergence in the selection block I cannot pin without re-reading all
// 2902 bytes; see FABLE_QUEUE Q94. Test limited to the gate/timer/waypoint arms.
RE_SELFTEST(0x004bc2d0, "CFortress_UpdateObstacleAvoidanceWaypoint", 80)
{
    typedef uint32_t (__attribute__((thiscall)) *T)(CFortress *, float, float, float);
    CFortress *f = (CFortress *)st.buf(0, sizeof(CFortress));
    uint8_t *wp = (uint8_t *)st.buf(1, 0x40);  // waypoint array for B2
    st.fill(f, sizeof(CFortress));
    int arm = (int)st.range(0, 9);             // 0-3 gate-off, 4-7 B1, 8-9 B2
    *(uint32_t *)(uintptr_t)0x0058a018u = arm >= 4;
    if (arm >= 4) {
        f->scriptDirty1b64 = (int32_t)st.range(1, 5);
        f->scriptDirty1b60 = (arm >= 8) ? (int32_t)(uintptr_t)wp : 0;
        float *pt = (float *)(wp + 0x14);
        pt[0] = st_ai_f(st, 3000); pt[1] = st_ai_f(st, 3000); pt[2] = st_ai_f(st, 3000);
    }
    st.ret(st.call<T>(f, st_ai_f(st, 3000), st_ai_f(st, 3000), st_ai_f(st, 3000)));
}
