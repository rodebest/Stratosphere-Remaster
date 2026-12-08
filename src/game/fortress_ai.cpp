// FILE: src/game/fortress_ai.cpp
// Fortress AI maneuver rebuilds (milestone I41, chunk 6: 0x004bbe80, 0x004bc0f0).
// Bodies and every callee convention verified against decomp/strat_all.asm in
// session 166 (fnctx + asm slices 0x004bbe80..0x004bc0c6 and 0x004bc0f0..0x004bc2a0).

#include "component.h"       // CFortress: posX/posZ/heading, regBlock1b34, script* 0x1b3x fields
#include "scriptvm.h"        // CFortressRegBlock: fieldF8 (+0xf8) = target-fortress register
#include "projectile.h"      // rebuilt FastMath_Atan2/NormalizeAngleRadians/AngleDeltaRadians
#include "x87.h"             // x87_fsqrt: plain FSQRT (C sqrtl calls libm on the NaN path
                             // and returns a different NaN than the 1998 x87 did)
#include "../core/re.h"
#include "../data/globals.h" // g_DefaultWeatherCamY_589a84
#include <math.h>            // sqrtl (80-bit FSQRT of the distance arrays)
#include <string.h>          // memcpy (refHeading float bits)

uint32_t __attribute__((thiscall)) CFortress_UpdateObstacleAvoidanceWaypoint(
        CFortress *self, float targetX, float targetY, float targetZ);
    // rebuilt in this file (chunk 7); RET 0xc callers unchanged (0x004bbef8 / 0x004bc13e
    // call sites in the two ExecuteAIManeuver fns below).
long double __attribute__((thiscall)) CFortress_PredictAngularVelocityError(
        CFortress *self, uint32_t turnCmd);
    // rebuilt in this file (chunk 8, 0x004bcf30), RET 4 (PUSH turnCmd; CALL 0x004bcef4/
    // 004bcf06, no ADD ESP). Returns the ST0 angular-velocity error WITHOUT rounding to
    // float: the caller spills it with FSTP dword at 0x004bcf01 but compares the second
    // (thrust) call still raw in ST0 at 0x004bcf0b.

// ---- .rdata float constants of the steering fns; values read via Ghidra read_memory
// ---- FastMath callees at their ORIGINAL VAs with a long double return, for the
// sites where the caller keeps the callee's ST0 unrounded: Atan2's result flows
// into FADD [ESI+0x1b44] (0x004bc17f/0x004bbf4c/0x004bd1db) and AngleDeltaRadians'
// result into the FCOM/FCHS/FCOMP/FCOMPP blocks (0x004bc26f-83, 0x004bce54-6c,
// 0x004bd08d-a3, 0x004bd267-89). A direct call of the rebuilt C++ function rounds
// at its float return boundary (objdump session 131: call __Z26FastMath_...), and
// the selftest runs with NO hooks - the original body then consumes the machine-
// code float10 ST0 and the new 0x004bce30/0x004bd120 tests FAILed (session 131).
// Through the VA both sides run the SAME callee (original bytes in the selftest;
// the RE_REPLACE hook in game) and the raw ST0 survives into the FADD/FCOM sites
// exactly like the asm. sqrtl likewise left the FPU: build/selftest/dinput.dll
// shows call <_sqrtl> on the NaN path - use x87_fsqrt (a plain FSQRT) instead.
typedef long double (__attribute__((stdcall)) *Fn_Atan2_va)(float y, float x);      // RET 8
typedef long double (__attribute__((stdcall)) *Fn_AngleDelta_va)(float a, float b); // RET 8
typedef float (__attribute__((stdcall)) *Fn_Cos_va)(float a); // RET 4 at 0x004ada6b/83/96/aa7
// (Ghidra disasm this session): ST(0) is always an EXACT f32 table entry (+ optional FCHS),
// so the float return is value-identical to the old long double spelling at the sites below.
typedef void (__attribute__((thiscall)) *Fn_Normalize_va)(float *pAngle);           // RET 0
#define Atan2_raw(y, x)      ((RE_FUNC(Fn_Atan2_va, 0x004ad920))((y), (x)))
#define AngleDelta_raw(a, b) ((RE_FUNC(Fn_AngleDelta_va, 0x004adb20))((a), (b)))
#define FastMath_Cos         RE_FUNC(Fn_Cos_va, 0x004ada30)  // M143u: one name per VA
#define Normalize_addr(p)    ((RE_FUNC(Fn_Normalize_va, 0x004adac0))(p))
// A963d follow-up (this session): the 0x004bd880 self-test FAILed case 4 with an
// Atan2 SYMBOL call and NaN vxF/vZF - the rebuilt C quadrant walk returns garbage
// (0x1b84 = 0xdc0fc9bf) where the machine-code callee stores 0 (its __ftol of NaN
// at 0x005283d0 indexes the table differently). So for the steering functions ALL
// FastMath calls go through these VA macros, not just the raw-ST0 consumers.

// ---- .rdata float constants of the steering fns; values read via Ghidra read_memory
// 0x0053d0e8 len 80 THIS session: 53d0e8=3.14159274f, 53d0f4=0.5f, 53d0fc=-1.0f,
// 53d100=+1.0f, 53d104=0.0f, 53d128=-2.0f, 53d12c=-0.5f, 53d130=0.1f

// ---- waypoint/obstacle globals: canonical names first defined in scriptvm.cpp
// (session 165, lines 5254-5267); RE_GLOBAL #defines are per-TU by design ----
    // FCOMP [0x0053d120] at 0x004bcd22; same 50.0f the exe writes to CFortress+0x1b40
    // as 0x42480000 at 0x004bcda6.

// ---- not-yet-rebuilt AI helper callees (canonical reply names; conventions from THIS
// session's asm: every call is thiscall ECX = self, no caller ADD ESP) ----
uint32_t __attribute__((thiscall)) CFortress_ComputeAIPursuitVectorToFortress(
        CFortress *self, CFortress *pTarget);
    // REBUILT in this file (chunk 8, 0x004bd120): RET 0x4 (fnctx); PUSH pTarget;
    // CALL 0x004bbffa/004bc016/004bc04e/004bc082 - those sites now call the C fn.
uint32_t __attribute__((thiscall)) CFortress_ComputeAIFlankingVectorToFortress(
        CFortress *self, CFortress *pTarget);
    // REBUILT in this file (I42 chunk, 0x004bd500): RET 0x4 (fnctx); PUSH pTarget;
    // CALL sites 0x004bbfa6/0x004bbfc2/0x004bc066/0x004bc09a now call the C fn.
uint32_t __attribute__((thiscall)) CFortress_ComputeAIMatchVelocityWithFortress(
        CFortress *self, CFortress *pTarget);
    // REBUILT in this file (I42 chunk, 0x004bd410): RET 0x4 (fnctx); PUSH pTarget;
    // CALL 0x004bbfde/004bc032/004bc0b2 - those sites now call the C fn.
uint32_t __attribute__((thiscall)) CFortress_ComputeAIApproachVectorToPoint(
        CFortress *self, const void *pPoint);
    // REBUILT in this file (chunk 8, 0x004bd320): RET 0x4 (0x004bc1a0 CALL, no ADD
    // ESP; PUSH EDI = pPoint at 0x004bc19d) - the UpdateObstacle tail + the two
    // ExecuteAIManeuver sites now call the C fn.
uint32_t __attribute__((thiscall)) CFortress_ComputeAIFlankingVectorToPoint(
        CFortress *self, const void *pPoint, uint32_t refHeading);
    // REBUILT in this file (I42 chunk, 0x004bd880): RET 8 (0x004bc20e/0x004bc22d
    // CALL, no ADD ESP); PUSH refHeading THEN pPoint -> (self, pPoint, refHeading);
    // refHeading is the raw BITS of a float (script VM keeps it at CFortress+0x1bf4).

// [fort+0x1b34] -> +0xf8 register, re-read at EVERY use site (0x004bbe8d/9, 0x004bbf19/20,
// 0x004bbfb3/b9, ...): a fortress with regBlock1b34 == 0 faults in the original too.
static inline CFortress *AiManeuverTarget(CFortress *self)
{
    CFortressRegBlock *rb = (CFortressRegBlock *)(uintptr_t)self->regBlock1b34;
    return (CFortress *)(uintptr_t)rb->fieldF8;
}

// 0x004bbe80: __thiscall(self ECX, uint32_t maneuver), RET 0x4 (c20400 at
// 0x004bbf94/fb0/fe8/c004/c03c/c070/c0bc/c0c6). Steer pCurFortress toward the fortress
// register CFortressRegBlock::fieldF8 of its register block.
// REPLY CORRECTION (session 166, refined by A963a session 130): return 0 ONLY when
// |AngleDelta(desired,heading)| is STRICTLY > [self+0x1b48] ordered (FCOMP 0x004bbf79 +
// TEST AH,0x41; JZ return-0 when C3|C0 == 0). Equality sets C3 -> return 1; NaN sets
// C3|C0 -> return 1. The 130-fix removed the last ">=" form of the boundary error, and
// keeps ang/delta as long double: neither call's ST0 result is stored to a dword before
// the FADD/FCOM sites (0x004bbf47-54, 0x004bbf65-79).
uint32_t __attribute__((thiscall)) CFortress_ExecuteAIManeuverTowardFortress(
    CFortress *self, uint32_t maneuver)
{
    self->scriptTargetVel1b80 = 0.0f;                    // 0x004bbe99
    self->scriptManeuverGate1b74 = 1;                    // 0x004bbea3
    self->scriptManeuverMode1b78 = 1;                    // 0x004bbead
    self->scriptTargetHeading1b84 = self->heading;       // 0x004bbe87 MOV EAX,[ESI+0x20c]; 0x004bbeb7

    // point = (tgt->posX, g_DefaultWeatherCamY_589a84, tgt->posZ) (0x004bbec8-ef, ONE
    // tgt load at 0x004bbeb9); nonzero result -> the whole maneuver fails
    // (0x004bbefd TEST / JNZ case0).
    CFortress *tgt = AiManeuverTarget(self);
    if (CFortress_UpdateObstacleAvoidanceWaypoint(
            self, tgt->posX, g_DefaultWeatherCamY_589a84, tgt->posZ) != 0)
        return 0;

    switch (maneuver) {   // 0x004bbf05-12: CMP 0x7 / JA case0; table 0x004bc0cc (0..7)
    case 1: {
        CFortress *tgt = AiManeuverTarget(self);
        // Atan2(dx, dz) - exe pushes dz then dx (both rounded by FSTP dword at
        // 0x004bbf40/44 - float ABI params, OK), callee y=[ESP+4]=dx, x=[ESP+8]=dz
        // (0x004bbf26-47); the RETURN VALUE stays 80-bit: FADD dword [ESI+0x1b44] at
        // 0x004bbf4c happens before any float store, and the single round of case 1's
        // first half is the FSTP dword [EDI] into scriptTargetHeading1b84 (0x004bbf54).
        // Hence long double ang (A963a, session 130 asm read of 0x004bbf19..0x004bbf94).
        long double ang = FastMath_Atan2(tgt->posX - self->posX, tgt->posZ - self->posZ);
        self->scriptTargetHeading1b84 = (float)(ang + (long double)self->scriptF1b44);
        FastMath_NormalizeAngleRadians(&self->scriptTargetHeading1b84); // ECX=EDI=&+0x1b84, 0x004bbf52-56
        // AngleDelta(desired, heading): PUSH [ESI+0x20c] then [EDI] (0x004bbf61-65),
        // CALL 0x004adb20; its return also stays 80-bit into the fabs/FCOMP below.
        long double delta = FastMath_AngleDeltaRadians(
            self->scriptTargetHeading1b84, self->heading);
        // 0x004bbf6a-77: FCOM dword [0x0053d104] (= 0.0f, read via Ghidra this session)
        // + TEST AH,0x1 (C0 = LT-or-NaN) -> FCHS when delta < 0 OR unordered.
        if (!(delta >= 0.0L)) delta = -delta;
        // 0x004bbf79-84: FCOMP dword [ESI+0x1b48], TEST AH,0x41 (C3|C0), JZ -> return-0
        // (0x004bc0bf): return 0 ONLY for strictly delta > scriptF1b48 ordered; equality
        // AND NaN both fall through to MOV EAX,1 (0x004bbf8a). The old `>=` lost the
        // equality case (A963a 2nd finding).
        if (delta > (long double)self->scriptF1b48) return 0;
        return 1;
    }
    case 2:
        return CFortress_ComputeAIFlankingVectorToFortress(self, AiManeuverTarget(self)); // 0x004bbfa6
    case 3:
        if (CFortress_ComputeAIFlankingVectorToFortress(self, AiManeuverTarget(self)) == 0)
            return 0;                                    // 0x004bbfc7-0f84
        return CFortress_ComputeAIMatchVelocityWithFortress(self, AiManeuverTarget(self)); // 0x004bbfde
    case 4:
        return CFortress_ComputeAIPursuitVectorToFortress(self, AiManeuverTarget(self));   // 0x004bbffa
    case 5:
        if (CFortress_ComputeAIPursuitVectorToFortress(self, AiManeuverTarget(self)) == 0)
            return 0;                                    // 0x004bc01b-0f84
        return CFortress_ComputeAIMatchVelocityWithFortress(self, AiManeuverTarget(self)); // 0x004bc032
    case 6:
        if (CFortress_ComputeAIPursuitVectorToFortress(self, AiManeuverTarget(self)) == 0)
            return 0;                                    // 0x004bc053-74
        return CFortress_ComputeAIFlankingVectorToFortress(self, AiManeuverTarget(self));  // 0x004bc066
    case 7:
        if (CFortress_ComputeAIPursuitVectorToFortress(self, AiManeuverTarget(self)) == 0)
            return 0;                                    // 0x004bc087-74
        if (CFortress_ComputeAIFlankingVectorToFortress(self, AiManeuverTarget(self)) == 0)
            return 0;                                    // 0x004bc09f-74
        return CFortress_ComputeAIMatchVelocityWithFortress(self, AiManeuverTarget(self)); // 0x004bc0b2
    default:                                             // case 0 and > 7 (0x004bc0bf)
        return 0;
    }
}
RE_REPLACE_SIG(0x004bbe80, CFortress_ExecuteAIManeuverTowardFortress, "ai_steer", "83ec0c568b");
    // first 5 exe bytes 83 ec 0c 56 8b (0x004bbe80 SUB ESP,0xc; PUSH ESI; MOV ESI,ECX),
    // 5-byte rule (the reply's 6-byte "83ec0c568bf1" is rejected by check_hooks rule (b)).

// 0x004bc0f0: __thiscall(self ECX, uint32_t maneuver, const void *pPoint, uint32_t
// refHeading), RET 0xc (c20c00 at 0x004bc1a8/c216/c298/c2a0). Steer toward the world
// point pt = {float[3]} (the script VM passes pSpawnObj+0x14, pProj+0x16c or
// CFortress+0x1be8); refHeading is the raw dword at the operand (float bits).
// Same boundary quirk as 0x004bbe80 (A963a, asm read this session): return 0 ONLY when
// delta is STRICTLY > [self+0x1b48] ordered (FCOMP 0x004bc283 + TEST AH,0x41; JZ
// return-0 when C3|C0 == 0); equality (C3) AND NaN (C3|C0) both return 1. The old
// `>=` form lost the equality case. ang/delta stay long double: neither call's ST0 is
// stored to a dword before the FADD/FCOM sites (0x004bc17a-87, 0x004bc26f-83).
uint32_t __attribute__((thiscall)) CFortress_ExecuteAIManeuverTowardPoint(
    CFortress *self, uint32_t maneuver, const void *pPoint, uint32_t refHeading)
{
    const float *pt = (const float *)(uintptr_t)pPoint;  // EDI = [ESP+0x14] 0x004bc0f5
    long double ang, delta;

    self->scriptTargetVel1b80 = 0.0f;                    // 0x004bc10a
    self->scriptTargetHeading1b84 = self->heading;       // 0x004bc0fc MOV / 0x004bc114 FSTP-equivalent
    self->scriptManeuverGate1b74 = 1;                    // 0x004bc116
    self->scriptManeuverMode1b78 = 1;                    // 0x004bc120

    // the 3 point floats are COPIED to a stack scratch and passed by value
    // (0x004bc12a-39: [ESP],[ESP+4],[ESP+8] from [EDI],[EDI+4],[EDI+8]); RET 0xc callee.
    if (CFortress_UpdateObstacleAvoidanceWaypoint(self, pt[0], pt[1], pt[2]) != 0)
        return 0;                                        // 0x004bc143-0f85 case0

    switch (maneuver) {   // 0x004bc14b-58: CMP 0x7 / JA case0; table 0x004bc2a4 (0..7)
    case 1:
        goto heading_tail;
    case 2:
        return CFortress_ComputeAIFlankingVectorToPoint(self, pPoint, refHeading); // 0x004bc20e (fallthrough of 6)
    case 3:
        if (CFortress_ComputeAIFlankingVectorToPoint(self, pPoint, refHeading) == 0)
            return 0;                                    // 0x004bc232-74
        goto heading_tail;
    case 4:
        return CFortress_ComputeAIApproachVectorToPoint(self, pPoint);             // 0x004bc1a0
    case 5:
        if (CFortress_ComputeAIApproachVectorToPoint(self, pPoint) == 0)
            return 0;                                    // 0x004bc1b3-0f84
        goto heading_tail;
    case 6:
        if (CFortress_ComputeAIApproachVectorToPoint(self, pPoint) == 0)
            return 0;                                    // 0x004bc1fe-0f84
        return CFortress_ComputeAIFlankingVectorToPoint(self, pPoint, refHeading); // exe falls through case6 -> case2
    case 7:
        if (CFortress_ComputeAIApproachVectorToPoint(self, pPoint) == 0)
            return 0;                                    // 0x004bc221-74
        if (CFortress_ComputeAIFlankingVectorToPoint(self, pPoint, refHeading) == 0)
            return 0;                                    // 0x004bc232-74 (case7 falls into case3)
        goto heading_tail;
    default:                                             // case 0 and > 7 (0x004bc29b)
        return 0;
    }

heading_tail:
    // shared Atan2 block (0x004bc15f-98 / 0x004bc1bb-f4 / 0x004bc236-6e, all identical):
    // Atan2(pt[0]-posX, pt[2]-posZ) + offset, normalise, AngleDelta(desired, heading).
    ang = Atan2_raw(pt[0] - self->posX, pt[2] - self->posZ);
    self->scriptTargetHeading1b84 = (float)(ang + (long double)self->scriptF1b44);
        // FADD [ESI+0x1b44] on the raw ST0 (0x004bc17f); ONE round at FSTP [EBX] 0x004bc187
    Normalize_addr(&self->scriptTargetHeading1b84); // ECX = EBX = &+0x1b84
    delta = AngleDelta_raw(self->scriptTargetHeading1b84, self->heading); // PUSH heading; PUSH desired
    if (!(delta >= 0.0L)) delta = -delta;                // 0x004bc274-81: FCOM 0.0f on raw
                                                         // ST0, TEST AH,0x1 -> FCHS when
                                                         // delta < 0 OR NaN (NaN negated too)
    if (delta > (long double)self->scriptF1b48) return 0; // 0x004bc283-8e FCOMP + TEST
                                                         // AH,0x41 JZ: strict > ordered only;
                                                         // equality AND NaN fall to return 1
    return 1;                                            // 0x004bc290
}
RE_REPLACE_SIG(0x004bc0f0, CFortress_ExecuteAIManeuverTowardPoint, "ai_steer", "53568bf157");
    // exe bytes 53 56 8b f1 57 (PUSH EBX; PUSH ESI; MOV ESI,ECX; PUSH EDI) = 5B, as the reply.

// same exe-inlined obstacle-array slot idiom as scriptvm.cpp:5301 (session 165);
// here verified against THIS function's sites 0x004bc39a-3b6/0x004bce16-21 (LOS loop)
// and 0x004bc72d-752 / 0x004bc921-946 (visibility loops).
static inline uint8_t *ObstacleArray_Slot(uint8_t *pList, int32_t idx) {
    if (pList == NULL)
        return NULL;                                            // XOR EAX,EAX paths
    if (idx < 0)
        return *(uint8_t **)pList
             + (uintptr_t)*(int32_t *)(pList + 8) * (uint32_t)(*(int32_t *)(pList + 4) - 1);
    if (idx >= *(int32_t *)(pList + 4))
        return NULL;                                            // caller's load from 0 faults
    return *(uint8_t **)pList
         + (uintptr_t)*(int32_t *)(pList + 8) * (uint32_t)idx;  // MOV/IMUL/ADD
}

typedef int32_t (__attribute__((thiscall)) *WaypointObstacleRaycastFn)(
        void *self, const float *start, const float *end, float *outHit);
    // CALL dword [EAX+0x18] with ECX = mesh (0x004bc52d-2f, 0x004bc8b1-b3, 0x004bcad0-d0);
    // RET 0xc (no caller ADD ESP; caller pops via its own RET 0xc), same ABI as
    // WaypointObstacleRaycastFn in scriptvm.cpp:5317 / camera.cpp:915.

// 0x004bc2d0 (fnctx THIS session: size 2902, RET 0xc = c2 0c 00 at 0x004bce04 and
// 0x004bce13; ONLY direct callee 0x004bd320; callers = the two ExecuteAIManeuver fns).
// __thiscall(self ECX, float x,y,z target world point), RET 0xc (c20c00 pops the 3
// floats). If the segment fortress->target is blocked by an obstacle mesh, pick the
// best waypoint pair through the dist-matrix/next-hop tables, store it at
// CFortress+0x1b60, and steer toward it with 0x004bd320. The timer at +0x1b64 makes
// this run its selection once every 0x3c/tickInterval AI ticks (8 when tickInterval
// is 0); on other calls it just decrements and re-steers to the stored waypoint.
//
// REPLY CORRECTIONS (all seen in asm THIS session):
// (1) nearest-9 scans differ per side. Scan A (fortress side; 80-bit unrounded dist
//     vs float slot, 0x004bc5d1-e9): advance ONLY while new > slot (FCOM + TEST AH,1
//     + JNZ-insert), so slot==new AND NaN both INSERT. Scan B (target side; float
//     slot vs the float at [ESP+0x14], FLD/FCOMP/TEST AH,0x41 + JZ-insert,
//     0x004bc632-51): insert ONLY on strict slot > new; NaN and equal ADVANCE past.
//     The reply used "new < slot" for both (wrong for A at equality/NaN, for B at NaN).
// (2) EXE BUG kept faithfully: the target-side squared distance is dz*(float)dz + dx
//     -- the X delta is added WITHOUT its square (FMULs 0x004bc5ad/5b3/5c1 are the
//     only squares; r(dxt) stored [ESP+0x1c] at 0x004bc5a1 is never multiplied; the
//     FSTP [ESP+0x14] at 0x004bc5cd pops dzt^2+dxt). Fortress side is a normal
//     dz^2+dx^2 sum, left 80-bit for scan A.
// (3) next-hop advance gate 0x004bcd1e-2d: FLD bestStartDist; FCOMP [0x0053d120];
//     TEST AH,1; JZ skip = skip iff dist > 50.0f -> dist == 50.0f AND NaN PASS
//     (reply's strict < failed both).
// (4) best-total update (0x004bcbbe-c9, 0x004bcc20-2b, 0x004bccc2-cd): FLD bestTotal;
//     FCOMP ST(1); TEST AH,0x41; JNZ discard = update iff bestTotal > d STRICT,
//     NaN never updates (matches reply's "d < bestTotal").
uint32_t __attribute__((thiscall)) CFortress_UpdateObstacleAvoidanceWaypoint(
        CFortress *self, float targetX, float targetY, float targetZ)
{
    if (g_NavNextHop_58a018 == NULL)        // 0x004bc2d6/2e1/e7 -> 0x004bce07
        return 0;
    if (self->scriptDirty1b64 != 0) {                  // waypoint recalc timer
        self->scriptDirty1b64--;                       // 0x004bc2ed-f8, JMP 0x004bcd60
    } else {
        if (self->scriptAccelTime1b68 != 0)            // 0x004bc303-0b: 0x3c / interval
            self->scriptDirty1b64 = 0x3c / self->scriptAccelTime1b68; // IDIV 0x004bc30d-15
        else
            self->scriptDirty1b64 = 8;                 // 0x004bc31d
        // [ESP+0x98] and [ESP+0xe0] = the two index arrays, STOSD -1 x9 (0x004bc327-56);
        // +0x1b60 waypoint pointer cleared here (0x004bc34c).
        int32_t startIdx[9], endIdx[9];                // -1 sentinels (EBP=0xffffffff)
        for (int32_t k = 0; k < 9; k++) { startIdx[k] = -1; endIdx[k] = -1; }
        // 1998 never initialises these ([ESP+0x68] / [ESP+0xbc]): the scan/shift/FSQRT
        // loops touch slots past the inserted count (0x004bc60b/671/6bf/6e3) but every
        // value read is guarded by the -1 sentinel in startIdx/endIdx, and a sentinel
        // slot's distance is never used for a decision, so the garbage is unobservable.
        // M144-56: fixed named zero instead (AGENTS.md "never leave a local
        // uninitialised"); sqrt(0)=0 stays inside the sentinel guard.
        float startDist[9] = { 0.f,0.f,0.f,0.f,0.f,0.f,0.f,0.f,0.f };
        float endDist[9]   = { 0.f,0.f,0.f,0.f,0.f,0.f,0.f,0.f,0.f };
        self->scriptDirty1b60 = 0;                     // 0x004bc34c
        int32_t nWp = g_NavCount_58be1c;         // 0x004bc358 -> [ESP+0x20]
        float defY = g_DefaultWeatherCamY_589a84;      // 0x004bc35d -> [ESP+0x28] and
        float fortX = self->posX;                      // the fortress-Y slot [ESP+0x34]
        float fortZ = self->posZ;                      // 0x004bc33a/373, 0x004bc379/83
        uint8_t *pList = (uint8_t *)g_pObstacleList_5b7540;  // EDI 0x004bc363 (byte view of the contents; canonical type CDynArray *)
        int32_t nObs = (pList != NULL) ? *(int32_t *)(pList + 4) : 0; // EBX 0x004bc37d-8e

        // --- line-of-sight raycast fortress->target, 0x004bc390-547 ---
        int32_t i = 0;
        if (nObs > 0) {                                // TEST/JLE (nObs<0 skips, then
            for (; i < nObs; i++) {                    // 0 != nObs -> "blocked", kept)
                uint8_t *volatile slot = ObstacleArray_Slot(pList, i);
                uint8_t *pObj = *(uint8_t **)(uintptr_t)slot;      // 0x004bc3b8
                void *mesh = *(void **)(pObj + 0x28);              // 0x004bc3ba-bd
                if (mesh != NULL) {
                    const float *m = (const float *)(pObj + 0xb0);
                    float ls[3], le[3], hit[3];
                    // M144-56 (x87expr 0x004bc2d0 THIS session): the 80-bit ADD order
                    // per store, quoted:
                    // 004bc428 E-0x114 = ((([EAX+0xc0]*slot[E-0x130]) + ([EAX+0xd0]*slot[E-0x12c])) + (slot[E-0x134]*[EAX+0xb0])) + [EAX+0xe0]
                    // 004bc45c E-0x110 = ((([EAX+0xb4]*slot[E-0x134]) + ([EAX+0xc4]*slot[E-0x130])) + ([EAX+0xd4]*slot[E-0x12c])) + [EAX+0xe4]
                    // 004bc492 E-0x10c = ((([EAX+0xb8]*slot[E-0x134]) + ([EAX+0xc8]*slot[E-0x130])) + ([EAX+0xd8]*slot[E-0x12c])) + [EAX+0xe8]
                    // 004bc4cf E-0x120 = ((((slot[E+0x4]*[EAX+0xb0]) + ([EAX+0xd0]*slot[E+0xc])) + ([EAX+0xc0]*slot[E+0x8])) + [EAX+0xe0]
                    // 004bc525 E-0x11c = ((([EAX+0xd4]*slot[E+0xc]) + ([EAX+0xc4]*slot[E+0x8])) + ([EAX+0xb4]*slot[E+0x4])) + [EAX+0xe4]
                    // 004bc529 E-0x118 = ((([EAX+0xd8]*slot[E+0xc]) + ([EAX+0xc8]*slot[E+0x8])) + ([EAX+0xb8]*slot[E+0x4])) + [EAX+0xe8]
                    // slots: E-0x134=fortX [self+0x1fc], E-0x130=defY [0x00589a84],
                    // E-0x12c=fortZ [self+0x200]; E+4/8/c = target x,y,z. The old C++
                    // paired the terms in swapped order (Ghidra schedule, not asm).
                    ls[0] = (float)((long double)defY * m[4] + (long double)fortZ * m[8]
                                 + (long double)fortX * m[0] + m[12]);
                    ls[1] = (float)((long double)fortX * m[1] + (long double)defY * m[5]
                                 + (long double)fortZ * m[9] + m[13]);
                    ls[2] = (float)((long double)fortX * m[2] + (long double)defY * m[6]
                                 + (long double)fortZ * m[10] + m[14]);
                    le[0] = (float)((long double)targetX * m[0] + (long double)targetZ * m[8]
                                 + (long double)targetY * m[4] + m[12]);
                    le[1] = (float)((long double)targetZ * m[9] + (long double)targetY * m[5]
                                 + (long double)targetX * m[1] + m[13]);
                    le[2] = (float)((long double)targetZ * m[10] + (long double)targetY * m[6]
                                 + (long double)targetX * m[2] + m[14]);
                    WaypointObstacleRaycastFn raycast =
                            (WaypointObstacleRaycastFn)(*(uintptr_t **)mesh)[6]; // MOV EAX,[ECX]; CALL [EAX+0x18] (0x004bc52d-2f): vtable slot 6 (W11 s5: was read via mesh+0x18)
                    int32_t r = raycast(mesh, ls, le, hit);
                    pList = (uint8_t *)g_pObstacleList_5b7540;    // header re-read 0x004bc532
                    if (r != 0) break;                 // TEST EAX / JNZ 0x004bc538-3a
                }
            }
        }
        if (i == nObs)                                 // unobstructed -> 0x004bc545-47
            return 0;

        // --- nearest-9 waypoints to EACH endpoint, 0x004bc54d-6ab ---
        for (int32_t w = 0; w < nWp; w++) {            // bound from [ESP+0x20] re-read
            uint8_t *pWp = *(uint8_t **)((uint8_t *)g_NavWaypointObjs_58a028
                                         + (uintptr_t)w * 4);       // EBX step 0x004bc6a2
            float wpX = *(float *)(pWp + 0x14);        // 0x004bc565/568
            float wpZ = *(float *)(pWp + 0x1c);
            long double dxf = (long double)wpX - (long double)fortX;    // 80-bit deltas
            long double dxt = (long double)wpX - (long double)targetX;
            long double dzf = (long double)wpZ - (long double)fortZ;
            long double dzt = (long double)wpZ - (long double)targetZ;
            // squares = 80-bit delta x its float-rounded copy (FST 0x004bc595/59b/5a1/5a7
            // then FMUL mem); sum stays 80-bit and is what scan A compares unrounded.
            long double distA = (long double)(float)dxf * dxf
                              + (long double)(float)dzf * dzf;      // FMUL 0x004bc5ad/5b3
            // G0069 row 1 FIXED (session 443): the old "EXE quirk (NO dx^2)" was wrong.
            // 0x004bc5a1 FST [ESP+0x1c]=(float)dxt, 0x004bc5a7 FST [ESP+0x18]=(float)dzt,
            // FXCH ST3 + FMUL [ESP+0x1c] at 0x004bc5b9 SQUARED dxt; FMUL [ESP+0x18] (slot E-0x14c) at 0x004bc5c1
            // squared dzt; FADDP 0x004bc5cb, FSTP float -> [ESP+0x14] (slot E-0x150) 0x004bc5cd.
            volatile float distB = (float)((long double)(float)dxt * dxt
                                         + (long double)(float)dzt * dzt);
            int32_t slot;
            for (slot = 0; slot < 9; slot++) {         // 0x004bc5d1-e9 (EBP=-1 sentinel)
                if (startIdx[slot] == -1) break;       // CMP/JZ
                // G0069 row 2 FIXED: 0x004bc5da FCOM distA vs float slot, TEST AH,1,
                // JNZ 0x004bc5ef insert: C0=1 (distA < slot OR unordered NaN) inserts;
                // equality falls through to INC EDX -> advance PAST equal entries, so a
                // tie is inserted after existing equals, not before them.
                if (!((long double)distA >= (long double)startDist[slot])) break;
            }
            if (slot < 9) {                            // slot==9: FSTP ST0 discard 5eb
                for (int32_t mv = 8; mv > slot; mv--) {   // shift loop 0x004bc5fd-61d
                    startIdx[mv] = startIdx[mv - 1];
                    startDist[mv] = startDist[mv - 1];
                }
                startDist[slot] = (float)distA;        // FSTP 0x004bc625
                startIdx[slot] = w;                    // MOV 0x004bc629
            }
            for (slot = 0; slot < 9; slot++) {         // 0x004bc632-51
                if (endIdx[slot] == -1) break;         // CMP/JZ
                if ((long double)distB < (long double)endDist[slot])
                    break;
                // FLD slot; FCOMP distB; TEST AH,0x41; JZ insert -> insert only when
                // slot > distB STRICTLY (C's distB < slot, NaN = false -> advance).
            }
            if (slot < 9) {                            // slot==9 skip 0x004bc653
                for (int32_t mv = 8; mv > slot; mv--) {   // 0x004bc663-83
                    endIdx[mv] = endIdx[mv - 1];
                    endDist[mv] = endDist[mv - 1];
                }
                endDist[slot] = distB;                 // FLD/FSTP 0x004bc685-8f
                endIdx[slot] = w;                      // MOV 0x004bc696
            }
        }

        // --- SQRT both arrays, then visibility raycasts per slot (waypoint Y=defY),
        // 0x004bc6ad-cb00 (EBP byte-steps k*4; vis arrays [ESP+0x140]/[ESP+0x104]) ---
        int32_t startVis[9], endVis[9];
        int32_t bHasStart = 0, bAnyStart = 0, bHasEnd = 0, bAnyEnd = 0; // [ESP+0x10..0x1c]
        for (int32_t k = 0; k < 9; k++) {
            startDist[k] = (float)x87_fsqrt((long double)startDist[k]); // 0x004bc6bf-c3
            startVis[k] = 0;                         // 0x004bc6c5-c7
            endVis[k] = 0;                           // 0x004bc6ce
            endDist[k] = (float)x87_fsqrt((long double)endDist[k]);     // 0x004bc6e3-ec
            if (startIdx[k] != -1) {                 // 0x004bc6d5/6f3 (JZ -> end side)
                bHasStart = 1;                       // 0x004bc6ff
                uint8_t *pWp = *(uint8_t **)((uint8_t *)g_NavWaypointObjs_58a028
                                             + (uintptr_t)startIdx[k] * 4);
                float wpX = *(float *)(pWp + 0x14);  // 0x004bc70c-16
                float wpZ = *(float *)(pWp + 0x1c);
                int32_t n2 = (pList != NULL) ? *(int32_t *)(pList + 4) : 0; // 0x004bc707-21
                int32_t j = 0;
                if (n2 > 0) {                        // TEST/JLE 0x004bc725-27
                    for (; j < n2; j++) {
                        uint8_t *volatile slot2 = ObstacleArray_Slot(pList, j);
                        uint8_t *pObj = *(uint8_t **)(uintptr_t)slot2; // 0x004bc752
                        void *mesh = *(void **)(pObj + 0x28);
                        if (mesh != NULL) {
                            const float *m = (const float *)(pObj + 0xb0);
                            float ls[3], le[3], hit[3];
                            // M144-56 x87expr order (arg1 fortress slots E-0x134/130/12c,
                            // arg2 waypoint E-0x140/13c/138 = wpX,defY,wpZ):
                            // 004bc7c2 = ((m0*fortX + m4*defY) + m8*fortZ) + m12
                            // 004bc7f6 = ((m5*defY + m1*fortX) + m9*fortZ) + m13
                            // 004bc82c = ((m6*defY + m2*fortX) + m10*fortZ) + m14
                            // 004bc860 = ((m0*wpX + m4*defY) + m8*wpZ) + m12
                            // 004bc8a9 = ((m5*defY + m1*wpX) + m9*wpZ) + m13
                            // 004bc8ad = ((m6*defY + m2*wpX) + m10*wpZ) + m14
                            ls[0] = (float)((long double)fortX * m[0] + (long double)defY * m[4]
                                         + (long double)fortZ * m[8] + m[12]);
                            ls[1] = (float)((long double)defY * m[5] + (long double)fortX * m[1]
                                         + (long double)fortZ * m[9] + m[13]);
                            ls[2] = (float)((long double)defY * m[6] + (long double)fortX * m[2]
                                         + (long double)fortZ * m[10] + m[14]);
                            le[0] = (float)((long double)wpX * m[0] + (long double)defY * m[4]
                                         + (long double)wpZ * m[8] + m[12]);
                            le[1] = (float)((long double)defY * m[5] + (long double)wpX * m[1]
                                         + (long double)wpZ * m[9] + m[13]);
                            le[2] = (float)((long double)defY * m[6] + (long double)wpX * m[2]
                                         + (long double)wpZ * m[10] + m[14]);
                            WaypointObstacleRaycastFn raycast =
                                    (WaypointObstacleRaycastFn)(*(uintptr_t **)mesh)[6]; // MOV EAX,[ECX]; CALL [EAX+0x18] (0x004bc52d-2f): vtable slot 6 (W11 s5: was read via mesh+0x18)
                            int32_t r = raycast(mesh, ls, le, hit);
                            pList = (uint8_t *)g_pObstacleList_5b7540;          // 0x004bc8b6
                            if (r != 0) break;                       // 0x004bc8bc-be
                        }
                    }
                }
                if (j == n2) { startVis[k] = 1; bAnyStart = 1; }     // 0x004bc8c9-cd9
            }
            if (endIdx[k] != -1) {                   // 0x004bc8dd-e7
                bHasEnd = 1;                         // 0x004bc8f3
                uint8_t *pWp = *(uint8_t **)((uint8_t *)g_NavWaypointObjs_58a028
                                             + (uintptr_t)endIdx[k] * 4);
                float wpX = *(float *)(pWp + 0x14);  // 0x004bc8fd-0a
                float wpZ = *(float *)(pWp + 0x1c);
                int32_t n2 = (pList != NULL) ? *(int32_t *)(pList + 4) : 0; // 0x004bc8fb-15
                int32_t j = 0;
                if (n2 > 0) {                        // TEST/JLE 0x004bc919-1b
                    for (; j < n2; j++) {
                        uint8_t *volatile slot2 = ObstacleArray_Slot(pList, j);
                        uint8_t *pObj = *(uint8_t **)(uintptr_t)slot2; // 0x004bc946
                        void *mesh = *(void **)(pObj + 0x28);
                        if (mesh != NULL) {
                            const float *m = (const float *)(pObj + 0xb0);
                            float ls[3], le[3], hit[3];
                            // M144-56 x87expr order (target args in E+4/8/c, waypoint
                            // slots E-0x140/13c/138 = wpX,defY,wpZ):
                            // 004bc9c7 = ((m0*targetX + m4*targetY) + m8*targetZ) + m12
                            // 004bca07 = ((m5*targetY + m1*targetX) + m9*targetZ) + m13
                            // 004bca42 = ((m6*targetY + m2*targetX) + m10*targetZ) + m14
                            // 004bca7b = ((m8*wpZ + m4*defY) + m0*wpX) + m12
                            // 004bcac6 = ((m9*wpZ + m1*wpX) + m5*defY) + m13
                            // 004bcaca = ((m10*wpZ + m2*wpX) + m6*defY) + m14
                            ls[0] = (float)((long double)targetX * m[0]
                                         + (long double)targetY * m[4]
                                         + (long double)targetZ * m[8] + m[12]);
                            ls[1] = (float)((long double)targetY * m[5] + (long double)targetX * m[1]
                                         + (long double)targetZ * m[9] + m[13]);
                            ls[2] = (float)((long double)targetY * m[6] + (long double)targetX * m[2]
                                         + (long double)targetZ * m[10] + m[14]);
                            le[0] = (float)((long double)wpZ * m[8] + (long double)defY * m[4]
                                         + (long double)wpX * m[0] + m[12]);
                            le[1] = (float)((long double)wpZ * m[9] + (long double)wpX * m[1]
                                         + (long double)defY * m[5] + m[13]);
                            le[2] = (float)((long double)wpZ * m[10] + (long double)wpX * m[2]
                                         + (long double)defY * m[6] + m[14]);
                            WaypointObstacleRaycastFn raycast =
                                    (WaypointObstacleRaycastFn)(*(uintptr_t **)mesh)[6]; // MOV EAX,[ECX]; CALL [EAX+0x18] (0x004bc52d-2f): vtable slot 6 (W11 s5: was read via mesh+0x18)
                            int32_t r = raycast(mesh, ls, le, hit);
                            pList = (uint8_t *)g_pObstacleList_5b7540;          // 0x004bcad3
                            if (r != 0) break;                       // 0x004bcad9-db
                        }
                    }
                }
                if (j == n2) { endVis[k] = 1; bAnyEnd = 1; }         // 0x004bcae6-f6
            }
        }

        // --- best waypoint-pair combination (4 shapes), 0x004bcb06-cd56 ---
        if (!bHasStart)                              // CMP [ESP+0x10] JZ 0x004bcb06-0e
            return 0;
        if (!bHasEnd)                                // 0x004bcb14-18
            return 0;
        int32_t bestStartWp = -1, bestEndWp = 0, canAdv = 0; // ESI / [ESP+0x10] / [ESP+0x1c]
        volatile float bestStartDist = 0.0f, bestTotal = 0.0f; // [ESP+0x18] / [ESP+0x40]
        if (bAnyStart) {                             // 0x004bcb1e-2d
            for (int32_t ki = 0; ki < 9; ki++) {
                int32_t u = startIdx[ki];            // 0x004bcb3c-43
                if (u == -1 || startVis[ki] == 0)    // 0x004bcb46-55
                    continue;
                if (bAnyEnd) {                       // 0x004bcb5b-61
                    for (int32_t kj = 0; kj < 9; kj++) {
                        int32_t v = endIdx[kj];      // 0x004bcb69-70
                        if (v == -1 || endVis[kj] == 0)  // 0x004bcb73-7e
                            continue;
                        // accept unless u==v FAILS and the next hop already IS u:
                        if (u != v && (int32_t)g_NavNextHop_58a018[nWp * v + u] == u)
                            continue;                // 0x004bcb80-9a
                        long double d = (long double)g_NavDistMatrix_58a0cc[nWp * v + u]
                                      + (long double)endDist[kj]
                                      + (long double)startDist[ki];   // 0x004bcb9c-bb8
                        if (bestStartWp == -1 || (long double)bestTotal > d) { // 0x004bcbab/cbe-c9
                            bestTotal = (float)d;                      // FSTP 0x004bcbcb
                            bestEndWp = v;                             // 0x004bcbcf
                            bestStartDist = startDist[ki];             // 0x004bcbd3-bd9
                            bestStartWp = u;                           // MOV ESI,ECX 0x004bcbd7
                            canAdv = 1;                                // 0x004bcbdd
                        }
                    }
                } else {
                    int32_t v = endIdx[0];           // [ESP+0x98] 0x004bcbf5/bcfe
                    long double d = (long double)g_NavDistMatrix_58a0cc[nWp * v + u]
                                  + (long double)endDist[0]
                                  + (long double)startDist[ki];       // 0x004bcc00-04bcc1a
                    if (bestStartWp == -1 || (long double)bestTotal > d) {   // 0x004bcc0d-04bcc2b
                        bestTotal = (float)d;
                        bestEndWp = v;
                        bestStartDist = startDist[ki];
                        bestStartWp = u;
                        canAdv = 1;
                    }
                }
            }
        } else if (bAnyEnd) {                        // 0x004bcc62-66
            int32_t u = startIdx[0];                 // 0x004bcc6c
            for (int32_t kj = 0; kj < 9; kj++) {
                int32_t v = endIdx[kj];              // 0x004bcc73-7a
                if (v == -1 || endVis[kj] == 0)      // 0x004bcc7d-88
                    continue;
                if (u != v && (int32_t)g_NavNextHop_58a018[nWp * v + u] == u)
                    continue;                        // 0x004bcc8a-9c
                long double d = (long double)g_NavDistMatrix_58a0cc[nWp * v + u]
                              + (long double)endDist[kj]
                              + (long double)startDist[0];           // 0x004bccb2-cc
                if (bestStartWp == -1 || (long double)bestTotal > d) {   // 0x004bccaf-ccc
                    bestTotal = (float)d;
                    bestEndWp = v;
                    bestStartWp = u;                 // MOV ESI,EDX 0x004bccdb
                    bestStartDist = startDist[0];
                    canAdv = 0;                      // MOV [ESP+0x1c],0 0x004bcce1
                }
            }
        } else {                                     // simple shape 0x004bccfb
            bestEndWp = endIdx[0];
            bestStartDist = startDist[0];
            bestStartWp = startIdx[0];               // MOV ESI,[ESP+0xe0] 0x004bcd06
            canAdv = 0;                              // [ESP+0x1c]=EDI(0) 0x004bcd15
        }
        if (bestStartWp != -1) {                     // 0x004bcd19
            // G0069 row 3 FIXED: 0x004bcd1e FLD [ESP+0x18] (dist); 0x004bcd22 FCOMP
            // [0x0053d120] (50.0); TEST AH,1; JZ 0x004bcd49 skip. C0=1 needed: advance
            // only when bestStartDist < 50.0 STRICTLY (or NaN); == 50.0 does NOT advance.
            if (!(bestStartDist >= (float)k_fFifty_53d120) && canAdv != 0) { // 0x004bcd1e-35
                bestStartWp = (int32_t)(uint8_t)   // MOV CL,byte 0x004bcd44
                        g_NavNextHop_58a018[nWp * bestEndWp + bestStartWp];
            }
            // faithful: with startIdx[0] == -1 (simple shape) this indexes ONE SLOT
            // BEFORE the pointer array, exactly like MOV EAX,[EDX+ESI*4] 0x004bcd53.
            self->scriptDirty1b60 = (int32_t)(uintptr_t)
                    ((void **)g_NavWaypointObjs_58a028)[bestStartWp];    // 0x004bcd49-56
        }
    }

    // --- tail, common to both timer paths (join at 0x004bcd60) ---
    if (self->scriptDirty1b60 == 0)                  // 0x004bcd60-6a
        return 0;
    float saved38 = self->scriptF1b38;               // 0x004bcd70-90 (slots [ESP+0x3c],
    float saved44 = self->scriptF1b44;               // [ESP+0x14] BEFORE the PUSH EAX at
    float saved3c = self->scriptF1b3c;               // 0x004bcd8d shifts ESP, [ESP+0x10])
    self->scriptF1b38 = 0.0f;                        // 0x004bcd94-a0
    self->scriptF1b44 = 0.0f;
    self->scriptF1b3c = 0.0f;
    self->scriptF1b40 = 50.0f;                       // MOV 0x42480000 0x004bcda6
    void *wp = (void *)(uintptr_t)self->scriptDirty1b60;
    if (CFortress_ComputeAIApproachVectorToPoint(
            self, (void *)((uint8_t *)wp + 0x14)) != 0) {  // ECX=self 0x004bcd8e,
        self->scriptManeuverGate1b74 = 0;            // PUSH wp+0x14 0x004bcd86-8d,
        self->scriptManeuverMode1b78 = 0;            // CALL 0x004bcdb0, RET 4
        self->scriptAccelCmdSel1b6c = 0;             // TEST/JZ 0x004bcdb5-b7, stores
        self->scriptVelCmd1b70 = 0;                  // 0x004bcdb9-dd1
        self->scriptDirty1b64 = 0;
    }
    self->scriptF1b38 = saved38;                     // 0x004bcdd7-def
    self->scriptF1b44 = saved44;
    self->scriptF1b3c = saved3c;
    return 1;                                        // MOV EAX,1 0x004bcdf5
}
RE_REPLACE_SIG(0x004bc2d0, CFortress_UpdateObstacleAvoidanceWaypoint, "ai_path", "81ec540100");
    // first 5 exe bytes 81 ec 54 01 00 (SUB ESP,0x154, 0x004bc2d0); the reply's 6B
    // "81ec54010000" is trimmed per the 5-byte rule (memory rule + check_hooks (b)).

// ---------------------------------------------------------------------------
// 0x004bce30: __thiscall(self ECX->ESI), RET 0 (0x004bcf24). Script VM opcode 0x81
// calls it at 0x004b3608 (component.h:381-382) to compute the rotation thrust
// command scriptVelCmd1b70 that steers heading (0x20c) toward
// scriptTargetHeading1b84. Full asm read THIS session (fnctx size 245, RET,
// callees 0x004adb20 + 0x004bcf30 x2).
// x87 bookkeeping: angAccel is spilled to a FLOAT slot (FSTP dword [ESP+0x10]
// 0x004bce50) and the AngleDelta result to a float slot (FST 0x004bce5f), but
// from FMUL [ESP+0x8] to the FCOMP at 0x004bcecb the chain stays in 80-bit
// ST(0) (float operands only at FMUL/FSUB/FCOM dword sites) -> long double
// below; the coast prediction IS rounded to float (FSTP 0x004bcf01) before the
// final FCOMP [ESP+0x8] 0x004bcf0b.
// REPLY CORRECTION: reply computes in float (sqrt of float product) and tests
// `delta == 0.0f` for the sign - the exe takes sign = 0 for NaN delta too
// (FCOMP 0.0 / TEST AH,0x40 at 0x004bce93-98 jumps past the zero case only
// when C3 (equal OR unordered) is clear).
void __attribute__((thiscall)) CFortress_ComputeAISteeringTurnCommand(CFortress *self)
{
    volatile float angAccelF = (float)((long double)self->angAccel254
                                     * (long double)self->scriptF1b54);
        // FLD [ESI+0x254]; FMUL [ESI+0x1b54] (0x004bce36-3c), FSTP float 0x004bce50;
        // reloaded for FMUL at 0x004bce6c -> volatile forces the 24-bit round (A963b)
    long double absDelta = AngleDelta_raw(self->heading,
                                          self->scriptTargetHeading1b84);
        // MOV EAX,[+0x1b84]; MOV ECX,[+0x20c]; PUSH EAX; PUSH ECX; CALL 0x004adb20
        // RET 8 (0x004bce42-54) -> args (heading, desired): OPPOSITE order from the
        // two maneuver sites (fortress_ai.cpp:(desired, heading) at the maneuver
        // tails). The RETURN VALUE stays 80-bit into the fabs (FCOM 0x004bce59,
        // FCHS 0x004bce6a); only the spill is rounded (A963b: the old code took the
        // abs of the FLOAT-rounded value).
    volatile float delta = (float)absDelta;
        // FST dword [ESP+0x4] 0x004bce5f runs BEFORE the FCHS at 0x004bce6a, so the
        // slot holds the SIGNED delta (the audit's "(float)absDelta" is a slip);
        // reloaded at 0x004bce89/0x004bcea2 for the sign branch.
    if (!(absDelta >= 0.0L)) absDelta = -absDelta;
        // FCOM dword [0x0053d104] (0.0f); TEST AH,0x1 (C0: less than OR unordered);
        // FCHS 0x004bce59-6a -> NaN is negated too (still NaN)
    long double tv = x87_fsqrt(absDelta * (long double)angAccelF
                               + absDelta * (long double)angAccelF);
        // FMUL [ESP+0x8]; FADD ST0,ST0; FSQRT (0x004bce6c-72), all 80-bit
    if (tv > (long double)self->maxAngVel274)
        tv = (long double)self->maxAngVel274;
        // FCOM [ESI+0x274]; TEST AH,0x41; JNZ keep (less/equal/NaN); clamp only on
        // STRICTLY greater (0x004bce74-83)
    long double sign;                            // 3 x FLD dword constant branch:
    if (delta > 0.0f)      sign = 1.0L;          // 0x0053d100 = +1.0f (0x004bcebb)
    else if (delta < 0.0f) sign = -1.0L;         // 0x0053d0fc = -1.0f (0x004bceb3)
    else                   sign = 0.0L;          // 0x0053d104 = 0.0f (0x004bce9a):
        // taken for delta == 0.0f/-0.0f AND NaN (first FCOMP's C3, 0x004bce95-98)
    long double d = tv * sign - (long double)self->f244;
        // FXCH; FMUL ST1; FSUB dword [ESI+0x244] (0x004bcec1-c5)
    self->scriptVelCmd1b70 = (d > 0.0L) ? 2 : 1;
        // FCOMP [0.0]; TEST AH,0x41; JZ -> 2 only STRICTLY positive; NaN and 0 -> 1
        // (0x004bcecb-ee4; the FSTP ST0 at 0x004bced6 discards d before the branch)
    long double coast = CFortress_PredictAngularVelocityError(self, 0);
        // PUSH 0x0; MOV ECX,ESI; CALL 0x004bcf30 RET 4 (0x004bcef0-f4)
    volatile float coastF = (float)coast;        // FSTP dword [ESP+0x8] 0x004bcf01; the
                                                 // final FCOMP [ESP+0x8] uses the FLOAT
                                                 // value (A963b: volatile forces it)
    long double thrust = CFortress_PredictAngularVelocityError(
                             self, (uint32_t)self->scriptVelCmd1b70);
        // MOV EDX,[ESI+0x1b70]; MOV ECX,ESI; PUSH EDX; CALL 0x004bcf30 RET 4
        // (0x004bcef9-f06) - 1b70 is RE-READ after the first call
    if (thrust > (long double)coastF)
        self->scriptVelCmd1b70 = 0;
        // FCOMP [ESP+0x8]; TEST AH,0x41; JNZ skip (less/equal/NaN) -> zero only on
        // STRICTLY thrust > coast (0x004bcf0b-16)
}
RE_REPLACE_SIG(0x004bce30, CFortress_ComputeAISteeringTurnCommand, "ai_steer", "83ec08568b");
    // first 5 exe bytes 83 ec 08 56 8b (0x004bce30); reply's 6B "83ec08568bf1"
    // trimmed per the 5-byte rule.

    // FCOMP [0x005899a0] at 0x004bd018: below it the sim step zeroes angVel instead of
    // damping (dead-band; producer of the .data value not reversed).

// ---------------------------------------------------------------------------
// 0x004bcf30: __thiscall(self ECX->ESI, uint32_t turnCmd at [ESP+0x20] = the ARG
// slot itself), RET 0x4 (0x004bd11c). Simulates the angular motion over
// scriptAccelTime1b68 steps and returns |predicted turn-rate error| IN ST0 as an
// UNROUNDED 80-bit value (no FSTP before RET; caller rounds only the coast call
// at 0x004bce30). Full asm read THIS session (fnctx size 495; the dump above is
// complete). Callees: FastMath_NormalizeAngleRadians (ECX = &heading slot,
// 0x004bd04b/61) and FastMath_AngleDeltaRadians (0x004bd08d).
// turnCmd bit 0 = left thrust, bit 1 = right thrust (AND 1 -> EDI, AND 2 -> EBX,
// 0x004bcf75/78). Loop bound scriptAccelTime1b68 is RE-READ every iteration
// (0x004bd06e before CMP/JL).
// REPLY CORRECTIONS: (1) reply zeroes angVel when `absVel < threshold`, but the
// asm (FCOMP thr; TEST AH,0x1; JZ-damps, 0x004bd018-23) takes the zero path for
// absVel < thr OR NaN (unordered sets C0); (2) the negative-side clamp: asm
// re-tests C0 (0x004bcfd9 - NaN netAccel proceeds, net == 0.0 skips) and the
// FCOMPP of angVel vs -max zeroes on angVel < -max OR NaN (0x004bcff2-f7) -
// reply's plain `netAccel < 0 && angVel < -max` misses both NaN edges; (3) reply
// returns float - the exe returns the unrounded 80-bit ST0 (long double here).
long double __attribute__((thiscall)) CFortress_PredictAngularVelocityError(
        CFortress *self, uint32_t turnCmd)
{
    uint32_t bLeft  = turnCmd & 1;               // AND EDI,0x1 / AND EBX,0x2
    uint32_t bRight = turnCmd & 2;               // 0x004bcf6d-78
    volatile float angVel  = self->f244;         // MOV [ESP+0x10],EAX 0x004bcf41/53
                                                 // (A963c: volatile matches the dword
                                                 // slot - every use is an FLD of it)
    float heading = self->heading;               // MOV [ESP+0x14],ECX 0x004bcf47/5f
    volatile float angAccelF = self->angAccel254 * self->scriptF1b54;
                                                 // FSTP [ESP+0x18] float 0x004bcf3b-63
    if (self->scriptAccelTime1b68 > 0) {         // TEST/JLE 0x004bcf57-67
        for (int32_t i = 0; i < self->scriptAccelTime1b68; i++) {
            volatile float netAccel = self->extAngAccel258; // MOV EDX,[ESI+0x258]; MOV [ESP+0x20]
                                                   // 0x004bcf7b-83 (arg slot reused)
            if (bLeft)
                netAccel = netAccel - angAccelF; // FLD/FSUB/FSTP [ESP+0x20] 0x004bcf89-91
            if (bRight)
                netAccel = netAccel + angAccelF; // 0x004bcf99-a1
            if (netAccel > 0.0f) {               // FCOMP 0; TEST AH,0x41; JNZ -> else
                                                 // (equal/NaN in else) 0x004bcfa5-b4
                if (bRight && angVel > self->maxAngVel274)
                    netAccel = 0.0f;             // FCOMP+TEST 0x41: STRICTLY greater
                                                 // only (0x004bcfb6-c9)
            } else {
                // asm re-tests C0 at 0x004bcfd9: net == 0.0 skips (JZ), net < 0 OR NaN
                // proceeds; angVel-vs-(-max) uses FCOMPP -> zero on angVel < -max OR
                // NaN (0x004bcfe2-f7)
                if (!(netAccel >= 0.0f) && bLeft &&
                    !(angVel >= -self->maxAngVel274))
                    netAccel = 0.0f;             // MOV [ESP+0x20],0 0x004bcff9
            }
            long double absVel = (long double)angVel;
            if (!(absVel >= 0.0L)) absVel = -absVel;
                                                 // FLD/FCOMP 0/FCHS 0x004bd001-16: stays
                                                 // 80-bit in ST0 (no float store), NaN is
                                                 // negated too (A963c 2nd finding)
            if (!(absVel >= g_fMinAngVelThreshold_5899a0))
                angVel = 0.0f;                   // TEST AH,1 (less OR unordered) -> MOV 0
                                                 // 0x004bd018-2d
            else
                angVel = (float)((long double)angVel
                                 - (long double)self->angDamp270 * (long double)angVel);
                                                 // FLD 270; FMUL/FSUBR [ESP+0x10]; FSTP
                                                 // (80-bit chain) 0x004bd02f-3d
            heading = (float)((long double)heading
                              - ((long double)netAccel
                                 - (long double)angVel * -2.0L) * -0.5L);
                                                 // FMUL [0x0053d128]=-2.0f; FSUBR [20];
                                                 // FMUL [0x0053d12c]=-0.5f; FSUBR [14];
                                                 // FSTP 0x004bd041-5d
            Normalize_addr(&heading);            // LEA ECX,[ESP+0x14]; CALL
                                                 // 0x004adac0 0x004bd04b/61
            angVel = (float)((long double)netAccel + (long double)angVel);
                                                 // FLD [20]; FADD [10]; FSTP [10]
                                                 // 0x004bd066-77 (float again)
        }
    }
    long double absDelta2 = AngleDelta_raw(heading,
                                           self->scriptTargetHeading1b84);
        // PUSH [ESI+0x1b84]; PUSH [ESP+0x14]; CALL 0x004adb20 RET 8 (0x004bd081-8d);
        // (local heading, target) - same order as 0x004bce30. The RETURN VALUE stays
        // 80-bit into the fabs/FSQRT chain (FCOM 0x004bd092, FMUL [ESP+0x18] 0x004bd0a5).
    volatile float delta2 = (float)absDelta2;    // FST float slot [ESP+0x20] 0x004bd098
                                                 // runs BEFORE the FCHS at 0x004bd0a3:
                                                 // the slot (sign branch 0x004bd0c2/db)
                                                 // holds the SIGNED rounded value
    if (!(absDelta2 >= 0.0L)) absDelta2 = -absDelta2;   // FCOM 0; TEST AH,1; JZ/FCHS
                                                 // (NaN negated too) 0x004bd092-a3
    long double tv = x87_fsqrt(absDelta2 * (long double)angAccelF
                               + absDelta2 * (long double)angAccelF);
                                                 // FMUL [ESP+0x18]; FADD ST0,ST0; FSQRT
                                                 // 0x004bd0a5-ab
    if (tv > (long double)self->maxAngVel274)    // FCOM [ESI+0x274]; TEST AH,0x41; JNZ
        tv = (long double)self->maxAngVel274;    // keeps NaN/smaller (0x004bd0ad-bc)
    // SESSION 533 FIX (Predict selftest FAIL, case showed only the SIGN of the default
    // QNaN differing): with a plain `long double sign`, GCC strength-reduces tv*sign into
    // FCHS/FMUL-of-tv tricks that take the UNORDERED (NaN delta2) case down the -1 path;
    // the exe FLDs a dword constant and FMULs: NaN delta2 -> sign = +0.0 (C3 at
    // 0x004bd0ce) -> tv*0 = fresh DEFAULT NEGATIVE QNaN -> final FCHS makes it POSITIVE.
    // A volatile float slot reproduces the dword-constant FLD/FMUL (constants -1.0f/0.0f/
    // +1.0f at 0x0053d0fc/0x0053d104/0x0053d100 are exact, so no rounding difference).
    volatile float sign;                         // tests use the FLOAT-rounded delta2
    if (delta2 > 0.0f)      sign = 1.0f;         // FLD [0x0053d100] (0x004bd0f4)
    else if (delta2 < 0.0f) sign = -1.0f;        // FLD [0x0053d0fc] (0x004bd0ec)
    else                    sign = 0.0f;         // FLD [0x0053d104]: equal OR NaN (C3,
                                                 // TEST AH,0x40 0x004bd0ce-d3)
    long double res = tv * (long double)sign - (long double)angVel;  // FXCH/FMUL ST1;
                                                 // FSUB [ESP+0x10] 0x004bd0fa-fe;
                                                 // FXCH/FSTP drops sign const 0x004bd102-04
    if (!(res >= 0.0L)) res = -res;              // FCOM 0; TEST AH,1; FCHS (0x004bd106-13)
    return res;                                  // RET 0x4 with the 80-bit ST0 unrounded
}
RE_REPLACE_SIG(0x004bcf30, CFortress_PredictAngularVelocityError, "ai_steer", "83ec0c5355");
    // 83 ec 0c 53 55 = the first 5 exe bytes (SUB ESP,0xc; PUSH EBX; PUSH EBP) - the
    // reply's sig was already 5B.

// ---------------------------------------------------------------------------
// 0x004bd120: __thiscall(self ECX->ESI, CFortress *pTarget at entry [ESP+0x20],
// later its slot is REUSED for dist), RET 0x4 (0x004bd2e3/307/311). Pursuit:
// sets scriptTargetVel1b80 / scriptTargetHeading1b84 to intercept pTarget at the
// standoff scriptF1b38 and returns whether the range error is still inside the
// 1b3c/1b40 window. Full asm read THIS session (fnctx size 500; dump complete).
// Callees: FastMath_Atan2 0x004ad920 x2, FastMath_NormalizeAngleRadians 0x004adac0,
// FastMath_AngleDeltaRadians 0x004adb20.
// REPLY CORRECTIONS: (1) the speed/sqrt and vx/vz chains run UNROUNDED in 80-bit
// ST0 down to FADD [EDI+0x23c]/[0x240] and the squaring FMULs - and those FMULs
// multiply the raw value by the FLOAT slot of the OTHER order (raw(vx)*float(vx)
// + raw(vz)*float(vz)) - long double below, not the reply's float; (2) the
// rangeErr < 0 gate is FCOMP/C0 -> NaN rangeErr takes the NEGATIVE branch
// (reply's `rangeErr < 0.0f` sends NaN right); (3) positive return gate tests
// !(re >= max-desired) so a NaN window bound RETURNS 1 (reply's `re < max-des`
// returns 0 on NaN); the negative gate is the strict `re > min-desired` (NaN ->
// 0, 0x004bd2f8 TEST AH,0x41). Flip test |angleDiff| >= pi*0.5 skips on NaN
// (FCOMPP, 0x004bd289-f0).
uint32_t __attribute__((thiscall)) CFortress_ComputeAIPursuitVectorToFortress(
        CFortress *self, CFortress *pTarget)
{
    long double dxRaw = (long double)pTarget->posX - (long double)self->posX;
    long double dzRaw = (long double)pTarget->posZ - (long double)self->posZ;
                                             // FLD/FSUB at 0x004bd12b-45 keep BOTH
                                             // subtractions in 80-bit ST0 (A963c)
    volatile float dx = (float)dxRaw;        // FST float slot [ESP+0x14] 0x004bd151
    volatile float dz = (float)dzRaw;        // FST float slot [ESP+0x18] 0x004bd157
    volatile float dist = (float)x87_fsqrt(dxRaw * (long double)dx
                                           + dzRaw * (long double)dz);
        // EXE quirk: FMUL [ESP+0x14]/[ESP+0x18] multiply the RAW ST0 by the FLOAT slot
        // (not float*float); FADDP; FSQRT; FSTP into the pTarget ARG slot [ESP+0x20]
        // 0x004bd15d-6b (EDI already holds the pointer)
    if ((self->flags2e0 & 0x200000) == 0 && (pTarget->flags2e0 & 1) != 0 &&
        (pTarget->flags2e0 & 2) == 0)
        dist = dist * 0.1f;                  // TEST [ESI+2e0],0x200000 (0x004bd147,
                                             // JNZ d16f skips); TEST AL,0x1 d177;
                                             // TEST AL,0x2 d17b; FMUL [0x0053d130]
                                             // = 0.1f (read_memory this session)
    long double reRaw = (long double)dist - (long double)self->scriptF1b38;
                                             // FLD [ESP+0x20]; FSUB [ESI+0x1b38] d18d-91
    volatile float rangeErr = (float)reRaw;  // FST float slot [ESP+8] 0x004bd197
    long double prod = (long double)self->decelRate264 * (long double)self->scriptF1b58;
        // FLD [264]; FMUL [1b58] (exact 80-bit) 0x004bd1a1-a7; flags from the FCOMP
        // 0.0 at d19b are kept across the loads (FNSTSW d1ad)
    prod = prod * (long double)rangeErr;     // FMUL [ESP+8] FLOAT slot 0x004bd1af
    volatile float speed;
    if (!(reRaw >= 0.0L))                    // TEST AH,0x1 on the FCOMP of the RAW
                                             // reRaw at d19b (C0: neg OR NaN) d1b3
        speed = (float)-x87_fsqrt(prod * -2.0L); // FMUL [0x0053d128]=-2.0f; FSQRT; FCHS d1be-c6
    else
        speed = (float)x87_fsqrt(prod + prod);   // FADD ST0,ST0; FSQRT d1b8-ba
        // FSTP float slot [ESP+0x0c] at 0x004bd1d0
    float targetAngle = Atan2_raw(dx, dz) + self->scriptF1b44;
        // PUSH [dz slot 0x18]; PUSH [dx slot 0x14]; CALL 0x004ad920 RET 8 (0x004bd1c8-d6)
        // -> (y=dx, x=dz) north-referenced bearing; FADD [ESI+0x1b44] d1db on the RAW
        // float10 return; the single round is the FSTP float slot at 0x004bd1e5
    Normalize_addr(&targetAngle);
        // LEA ECX,[ESP+0x10]; FSTP float; CALL 0x004adac0 0x004bd1e1-e9
    long double vxRaw = (long double)dx / (long double)dist * (long double)speed
                        + (long double)pTarget->velX23c;
    long double vzRaw = (long double)dz / (long double)dist * (long double)speed
                        + (long double)pTarget->velZ240;
        // FLD dz; FLD dx; FDIV [ESP+0x20]; FDIV [ESP+0x20] (unrounded 80-bit
        // quotients); FMUL [ESP+0x0c] speed float x2; FADD [EDI+0x23c]/[EDI+0x240]
        // 0x004bd1ee-21c
    volatile float vx = (float)vxRaw, vz = (float)vzRaw; // FST float slots [0x14]/[0x18] d21e-24
    self->scriptTargetVel1b80 =
        (float)x87_fsqrt(vxRaw * (long double)vx + vzRaw * (long double)vz);
        // EXE quirk kept: each square is raw(slot) * float-of-slot (FMUL [ESP+0x14]
        // on the vz-raw side after FXCH ... d22a-30), then FADDP; FSQRT; FSTP
        // [ESI+0x1b80] d23e-42
    volatile float velAngle = Atan2_raw(vx, vz);      // PUSH EDX=[vz slot]; PUSH EAX=[vx
        // slot]; CALL 0x004ad920 RET 8 0x004bd234-48; the raw float10 return is rounded
        // ONCE by the FST dword slot at 0x004bd24d (velAngle float) and FSTP [ESI+0x1b84]
    self->scriptTargetHeading1b84 = velAngle;     // FST float [ESP+0x20] then FSTP
                                                  // [ESI+0x1b84] d24d-59
    long double absDiff = AngleDelta_raw(velAngle, targetAngle);
        // PUSH ECX=[ESP+0x10]=targetAngle; PUSH EDX=[ESP+0x20]=velAngle float;
        // CALL 0x004adb20 0x004bd25f-67; LEA EDI,[ESI+0x1b84] d25f pTarget dead now.
        // The RETURN VALUE stays 80-bit: no float store before the fabs/FCOMPP
        // (A963c 3rd finding; FCHS on NaN per TEST AH,1 at d274)
    if (!(absDiff >= 0.0L)) absDiff = -absDiff;   // FCOM 0.0; TEST AH,1; FCHS d26c-a3
    if (absDiff >= (long double)3.14159274f * 0.5L) { // FLD [0x0053d0e8]=pi; FMUL
                                                  // [0x0053d0f4]=0.5f; FCOMPP C0 test,
                                                  // JNZ skips -> flip iff >= ORDERED
                                                  // (NaN skips) d27b-90
        self->scriptTargetHeading1b84 =
            (float)((long double)self->scriptTargetHeading1b84 + 3.14159274f);
                                                  // FLD pi; FADD [EDI]; FSTP [EDI] d292-9c
        FastMath_NormalizeAngleRadians(&self->scriptTargetHeading1b84); // ECX=EDI d29e
        self->scriptTargetVel1b80 = -self->scriptTargetVel1b80;         // FCHS d2a3-ab
    }
    if (!(rangeErr >= 0.0f)) {                    // FCOM 0.0 on the FLOAT slot; TEST
                                                  // AH,1; JNZ -> neg branch (NaN re too)
                                                  // d2b1-c0
        long double window = (long double)self->scriptF1b3c
                             - (long double)self->scriptF1b38;
        return ((long double)rangeErr > window) ? 1u : 0u;
            // FCOMPP C0 re<mn -> 0; equal/NaN -> 0 (TEST AH,0x41 JNZ); STRICTLY
            // greater -> 1 (d2e6-fd)
    }
    long double window = (long double)self->scriptF1b40
                         - (long double)self->scriptF1b38;
    return (!(rangeErr >= window)) ? 1u : 0u;     // FCOMPP; TEST AH,1; JZ->0: re >=
                                                 // window ORDERED -> 0; re < window or
                                                 // NaN window -> 1 (d2c2-dd)
}
RE_REPLACE_SIG(0x004bd120, CFortress_ComputeAIPursuitVectorToFortress, "ai_steer", "83ec145657");
    // 83 ec 14 56 57 = first 5 exe bytes; reply's sig was already 5B.

// ---------------------------------------------------------------------------
// 0x004bd320: __thiscall(self ECX->ESI, const float *pPoint at entry [ESP+0xc],
// the slot is reused for the rangeErr float), RET 0x4 (0x004bd3dc/3ff/408).
// Approach: writes scriptTargetVel1b80 (signed approach speed) and
// scriptTargetHeading1b84 (bearing to pPoint) and returns whether |rangeErr| is
// still inside the 1b3c/1b40 window around scriptF1b38. Full asm read THIS
// session (fnctx size 235; dump complete). Only callee: FastMath_Atan2 0x004ad920.
// REPLY CORRECTIONS: (1) the square factors are the RAW 80-bit subtraction
// multiplied by the float slot of the same value (FMUL [ESP+4]/[ESP+8] after the
// FSTs, 0x004bd34b-57) and dist->rangeErr stays RAW: FSUB [ESI+0x1b38] right
// after FSQRT with NO float store of dist (0x004bd359) - the reply works from a
// float dist (double rounding); (2) the speed branch tests the RAW rangeErr
// (FCOMP 0.0 at 0x004bd363 before the value is popped) -> NaN rangeErr takes the
// negative sqrt branch, while the FINAL window gate re-tests the FLOAT copy
// (FLD [ESP+0x10] 0x004bd3ab); (3) FMUL prod uses the float rangeErr slot
// (0x004bd377) not the raw one.
uint32_t __attribute__((thiscall)) CFortress_ComputeAIApproachVectorToPoint(
        CFortress *self, const void *pPoint)
{
    const float *pt = (const float *)pPoint;     // MOV EAX,[ESP+0xc] 0x004bd323
    long double dxRaw = (long double)pt[0] - (long double)self->posX;
    long double dzRaw = (long double)pt[2] - (long double)self->posZ;
                                                 // FLD [EAX+8]; FLD [EAX]; FSUB
                                                 // [ESI+0x1fc]/[ESI+0x200] 0x004bd32a-3d
    float dxF = (float)dxRaw, dzF = (float)dzRaw;// FST float slots [ESP+4]/[ESP+8]
                                                 // 0x004bd33f-45
    long double distRaw = x87_fsqrt(dxRaw * (long double)dxF
                                    + dzRaw * (long double)dzF);
        // FMUL [ESP+0x4] with ST0 = dz-raw after FXCH dance -> raw x FLOAT slot of
        // the same component (0x004bd349-51); FADDP; FSQRT 0x004bd355-57 (opcode,
        // like every sibling: C sqrtl calls libm and hits the imp:errno thunk on
        // extreme args - diff_emulate 0x004bd320 repro faulted at _sqrtl+b4)
    long double reRaw = distRaw - (long double)self->scriptF1b38;
                                                 // FSUB [ESI+0x1b38] RAW 0x004bd359
    float reF = (float)reRaw;                    // FST [ESP+0x10] (pPoint slot) 0x004bd35f
    long double prod = (long double)self->decelRate264
                       * (long double)self->scriptF1b58;
                                                 // FLD [264]; FMUL [1b58] exact
                                                 // 0x004bd369-6f; FNSTSW keeps the
                                                 // raw-rangeErr flags (d363/d375)
    prod = prod * (long double)reF;              // FMUL [ESP+0x10] float slot d377
    float speed;
    if (!(reRaw >= 0.0L))                        // flags from the RAW FCOMP 0.0 d363:
                                                 // neg OR NaN -> negative branch d37b-c0
        speed = (float)-x87_fsqrt(prod * -2.0L); // FMUL [0x0053d128]; FSQRT; FCHS d386-8e
    else
        speed = (float)x87_fsqrt(prod + prod);   // FADD ST0,ST0; FSQRT d380-82
    self->scriptTargetVel1b80 = speed;           // FSTP [ESI+0x1b80] BEFORE the Atan2
                                                 // call (0x004bd398)
    self->scriptTargetHeading1b84 = FastMath_Atan2(dxF, dzF);
        // MOV EAX,[0x8]=dz; MOV ECX,[0x4]=dx; PUSH EAX; PUSH ECX; CALL 0x004ad920
        // RET 8 (0x004bd390-a0) -> (y=dx, x=dz) bearing; FSTP [ESI+0x1b84] d3a5
        // (NO NormalizeAngle here, unlike the pursuit fn)
    if (!(reF >= 0.0f)) {                        // FLD [ESP+0x10] FLOAT copy; FCOM 0.0
                                                 // (no pop); TEST AH,1; JNZ neg path
                                                 // 0x004bd3ab-c0 (NaN re -> neg path)
        long double window = (long double)self->scriptF1b3c
                             - (long double)self->scriptF1b38;
        return ((long double)reF > window) ? 1u : 0u;
            // FCOMPP re vs min-desired; TEST AH,0x41; JNZ -> 0 on less/equal/NaN;
            // 1 only STRICTLY greater (0x004bd3df-fd)
    }
    long double window = (long double)self->scriptF1b40
                         - (long double)self->scriptF1b38;
    return (!(reF >= window)) ? 1u : 0u;         // FCOMPP re vs max-desired; TEST AH,1;
                                                 // JZ -> 0 when re >= window ORDERED;
                                                 // re < window or NaN window -> 1
                                                 // (0x004bd3bc-dd)
}
RE_REPLACE_SIG(0x004bd320, CFortress_ComputeAIApproachVectorToPoint, "ai_steer", "83ec088b44");
    // first 5 exe bytes 83 ec 08 8b 44 (0x004bd320); reply's 6B "83ec088b44240c"
    // trimmed per the 5-byte rule.

// ---------------------------------------------------------------------------
// 0x004bd410: __thiscall(self ECX->ESI, CFortress *pTarget at entry [ESP+0x10]->EDI),
// RET 0x4 (c20400 at 0x004bd4ea/004bd4f2). I42 chunk 1 (M056). MatchVelocity:
// points scriptTargetHeading1b84 at the target fortress (Atan2 + scriptF1b44,
// normalised) and sets scriptTargetVel1b80 to |pTarget->f250| (optionally
// negated), then returns whether |AngleDelta(desired,heading)| <= scriptF1b48.
// Full asm read again this session (fnctx size 229; dump complete). Callees:
// FastMath_Atan2 0x004ad920, FastMath_NormalizeAngleRadians 0x004adac0,
// FastMath_AngleDeltaRadians 0x004adb20 x2.
// A963c (2nd check A763c OK, asm verified): h/d1/d2 are consumed RAW on the FPU
// stack (no float store between the CALLs and the FCOM/FADD/FCOMP), so they use
// the Atan2_raw/AngleDelta_raw VA calls (C symbols return float - session-131
// rule) and `long double` locals; the pi/2 gate compares against the float
// constants at 0x0053d0e8/0x0053d0f4, not the decimal literal 1.57079637L.
// REPLY notes: the reply's structure matches; corrections/precisions:
// (1) the fabs gates FLD/FCOM [0x0053d104]=0.0/TEST AH,1/FCHS negate on
// C0 = less-OR-UNORDERED, written as !(x >= 0) to keep the NaN negation;
// (2) the speed flip: FLD pi; FMUL .5; FXCH; FCOMPP; TEST AH,1; JNZ-skip
// (0x004bd492-a7) flips iff |d1| >= pi/2 ORDERED (NaN skips) - reply agrees;
// (3) the return gate is FCOMP [ESI+0x1b48]/TEST AH,0x41 JZ->0 (0x004bd4d5-e0):
// 0 only STRICTLY greater, equal OR NaN -> 1 (reply's `<= -> 1` agrees).
uint32_t __attribute__((thiscall)) CFortress_ComputeAIMatchVelocityWithFortress(
        CFortress *self, CFortress *pTarget)
{
    float dx = pTarget->posX - self->posX;   // FLD [EDI+0x1fc]; FSUB [ESI+0x1fc]
    float dz = pTarget->posZ - self->posZ;   // 0x004bd419-431 (both to float slots)
    long double h = Atan2_raw(dx, dz)                   // CALL 0x004ad920 returns float10;
                    + (long double)self->scriptF1b44;   // FADD [ESI+0x1b44] 0x004bd446
    self->scriptTargetHeading1b84 = (float)h;           // FSTP [EBX] 0x004bd44e,
                                                        // EBX = ESI+0x1b84 (LEA 434)
    Normalize_addr(&self->scriptTargetHeading1b84);   // MOV ECX,EBX 44c

    float spd = pTarget->f250;               // FLD [EDI+0x250] 0x004bd455
    if (!(spd >= 0.0f)) spd = -spd;          // FCOM 0.0; TEST AH,1; FCHS 0x004bd45b-68
    self->scriptTargetVel1b80 = spd;         // FSTP [ESI+0x1b80] 0x004bd46a

    long double d1 = AngleDelta_raw(self->heading, pTarget->f220);
        // PUSH [EDI+0x220]; PUSH [ESI+0x20c]; CALL 0x004adb20 0x004bd470-7e
        // -> arg1 = self->heading, arg2 = pTarget velocity heading; d1 stays RAW
        // in ST0 (fabs FCOM 0x004bd483, FCOMPP against halfPi 0x004bd4a0: no store)
    if (!(d1 >= 0.0L)) d1 = -d1;             // FCOM 0.0/FCHS fabs 0x004bd483-90
    if (d1 >= (long double)3.14159274f * 0.5L) // FLD [0x0053d0e8]=3.14159274f;
                                             // FMUL [0x0053d0f4]=0.5f; FXCH; FCOMPP
                                             // (ST0=d1 vs halfPi); TEST AH,1; JNZ-skip
                                             // 0x004bd492-a7: flip iff >=, NaN skips
        self->scriptTargetVel1b80 = -self->scriptTargetVel1b80;
                                             // FLD/FCHS/FSTP [ESI+0x1b80] 0x004bd4a9-b1

    long double d2 = AngleDelta_raw(self->scriptTargetHeading1b84,
                                    self->heading);
        // PUSH [ESI+0x20c]; PUSH [EBX=+0x1b84]; CALL 0x004adb20 0x004bd4b7-c1
        // RAW ST0 into the fabs and the FCOMP [ESI+0x1b48] (0x004bd4c6-d5)
    if (!(d2 >= 0.0L)) d2 = -d2;             // 0x004bd4c6-d3
    if (d2 > self->scriptF1b48) return 0;    // FCOMP [ESI+0x1b48]; TEST AH,0x41;
                                             // JZ -> 0-path 0x004bd4d5-e0 (equal/NaN -> 1)
    return 1;                                // MOV EAX,1 0x004bd4e2
}
RE_REPLACE_SIG(0x004bd410, CFortress_ComputeAIMatchVelocityWithFortress, "ai_steer", "5356578b7c");
    // first 5 exe bytes 53 56 57 8b 7c; reply's 8B sig trimmed per the 5-byte rule.

// ---------------------------------------------------------------------------
// 0x004bd500: __thiscall(self ECX->ESI, CFortress *pTarget at entry [ESP+0x24]->EDI),
// RET 0x4 (c20400 at 0x004bd867/004bd872, each after ADD ESP,0x14). I42 chunk 1
// (M056). Flanking-to-fortress: orbit angle tAng = pTarget->heading +
// scriptF1b4c (both normalised), orbit point (goalX,goalZ) = (Cos(tAng-pi/2),
// Cos(tAng)) * scriptF1b38 around pTarget; sets scriptTargetVel1b80 /
// scriptTargetHeading1b84 to an intercept of that orbit point (or, when the
// bearing error is >= pi/2 ordered, to a tangent slingshot around pTarget),
// then returns whether |AngleDelta(bearing,tAng)| < scriptF1b50 (NaN -> 1).
// Full asm read THIS session (fnctx size 885; dump complete). Callees:
// Normalize 0x004adac0 x3 (ECX = &scriptF1b4c 0x004bd508-10, &tAng slot
// 0x004bd519/529, &scriptTargetHeading1b84 0x004bd821-25), FastMath_Cos
// 0x004ada30 x2 (arg = FLOAT slot, stdcall RET 4), FastMath_Atan2 0x004ad920 x3,
// FastMath_AngleDeltaRadians 0x004adb20 x3 - all REBUILT -> direct C calls.
// REPLY CORRECTIONS (behavioural, NaN-only):
// (1) branch gate 0x004bd62a-31: FCOMPP / TEST AH,1 / JNZ jumps to the DIRECT
//     (dx/dz) branch, so a NaN |angleDiff| takes the DIRECT branch; the reply's
//     `absADf < halfPi` sends NaN to the tangent branch. Written !(absADf >= halfPi).
// (2) tangent pairing gate 0x004bd63b-4c: FCOMP 0.0 / TEST AH,1 / JNZ -> the
//     0x004bd668 pairing on NEGATIVE OR NaN angleDiff (reply's `< 0` misroutes
//     NaN). The pairing VALUES match the reply (velX-side = -/+ Dzt, velZ-side =
//     +/- Dxt; asm stacks (ST0,ST1) = (Dxt,-Dzt) at 0x004bd64e and (-Dxt,Dzt) at
//     0x004bd668; the ST1-side is what FADD [EDI+0x23c] at 0x004bd6c6 consumes).
// (3) tail return 0x004bd84f-5a: FCOMP [ESI+0x1b50] / TEST AH,1 / JZ -> the
//     return-0 path: 1 iff absADf < scriptF1b50 OR NaN; reply returns 0 on NaN.
// Precision (no NaN effect): velocity chains run unrounded in 80-bit (sqrtl).
// The TANGENT branch divides by the RAW tanDist (FDIV ST0,ST1 0x004bd6a6/6ae)
// and multiplies by the FLOAT speed slot (FSTP [ESP+0xc] 0x004bd6b4, FMUL
// [ESP+0xc] 0x004bd6ba/6c0); the DIRECT branch divides by the FLOAT dist slot
// (FDIV dword [ESP+0xc] 0x004bd773/77d) and multiplies by the RAW speed
// (FMUL ST1 0x004bd787/78b). Squares are raw x its own FLOAT slot (pursuit
// 0x004bd22a-30 quirk); dist = sqrtl(dx*dx + dzRaw*float(dzRaw)) (0x004bd597-a7).
uint32_t __attribute__((thiscall)) CFortress_ComputeAIFlankingVectorToFortress(
        CFortress *self, CFortress *pTarget)
{
    const long double halfPi = (long double)g_fPi_53d0e8 * (long double)g_fHalf_53d0f4; // FLD [0x0053d0e8]; FMUL [0x0053d0f4]
    Normalize_addr(&self->scriptF1b4c);                           // 0x004bd508-10
    float tAng = (float)((long double)pTarget->heading
                         + (long double)self->scriptF1b4c);       // 0x004bd51d-25
    Normalize_addr(&tAng);                                        // 0x004bd529

    volatile float goalX = (float)(FastMath_Cos((float)((long double)tAng - halfPi))
                                   * (long double)self->scriptF1b38 + (long double)pTarget->posX);
        // 0x004bd53a-58: FSUBR float arg, CALL 0x004ada30, FMUL [ESI+0x1b38],
        // FADD [EDI+0x1fc], FSTP float slot (dx below re-reads the FLOAT)
    long double goalZRaw = FastMath_Cos(tAng)
                           * (long double)self->scriptF1b38 + (long double)pTarget->posZ;
        // 0x004bd54d-6d: tAng FLOAT slot pushed as arg; stays RAW in ST0 (its float
        // FST at 0x004bd587 is dead - overwritten by the dz copy at 0x004bd59d)
    // G0071 row 1 FIXED (session 443): 0x004bd567 FLD [ESP+0x18] ((float)goalX,
    // stored by 0x004bd558 FSTP after the PUSH EAX at 0x004bd551 shifted ESP), then
    // 0x004bd575 FSUB [ESI+0x1fc] keeps the difference in an 80-bit REGISTER (float
    // subtraction is not exact in general), 0x004bd593 FST [ESP+0x18] writes its
    // float copy and 0x004bd597 FMUL [ESP+0x18] squares dxRaw x (float)dxRaw - same
    // form dz already used (0x004bd59d/5a1). The old float dx as the square base
    // (comment claimed "(exact)") was wrong.
    long double dxRaw = (long double)goalX - (long double)self->posX; // 0x004bd567-75
    volatile float dx = (float)dxRaw;                // FST [ESP+0x18] 0x004bd593
    long double dzRaw = goalZRaw - (long double)self->posZ;
    volatile float dzF = (float)dzRaw;               // FST [ESP+0x1c] 0x004bd59d
    volatile float dist = (float)x87_fsqrt(dxRaw * (long double)dx
                                           + dzRaw * (long double)dzF);
        // FADDP/FSQRT/FSTP [ESP+0xc] 0x004bd5a5-a9 (each raw x its own float slot)
    if ((self->flags2e0 & 0x200000) == 0 && (pTarget->flags2e0 & 1) != 0 &&
        (pTarget->flags2e0 & 2) == 0)
        dist = dist * 0.1f;                          // TEST [ESI+0x2e0],0x200000 at
                                                     // 0x004bd57d, JNZ 0x004bd5ad; TEST
                                                     // AL,1/AL,2 0x004bd5af-bb; FLD/
                                                     // FMUL [0x0053d130]/FSTP 0x004bd5bd-c7

    float bearing = Atan2_raw(self->posX - pTarget->posX,
                              self->posZ - pTarget->posZ);
        // 0x004bd5cb-ed (float arg slots, arg1 = x-diff); result FSTP'd into the
        // pTarget arg slot [ESP+0x24] 0x004bd5f2
    long double angleDiff87 = AngleDelta_raw(bearing, tAng);
        // PUSH tAng then bearing 0x004bd5fe-ff; FST float slot [ESP+0x24] 0x004bd605
    volatile float angleDiff = (float)angleDiff87;
    long double absAD = (long double)angleDiff;
    if (!(angleDiff87 >= 0.0L)) absAD = -absAD;      // flags from the RAW result
                                                     // (FCOMP 0.0 0x004bd609) applied to
                                                     // the float copy (0x004bd60f-1a)

    long double vXr, vZr;
    if (!(absAD >= halfPi)) {                        // FCOMPP/TEST AH,1/JNZ 0x004bd62a-31
        // ---- DIRECT branch 0x004bd757-7cd:
        long double prod = (long double)self->decelRate264
                           * (long double)self->scriptF1b58 * (long double)dist;
            // FMUL [ESI+0x1b58] 0x004bd75d; FMUL [ESP+0xc] (FLOAT dist) 0x004bd76d
        long double spRaw = x87_fsqrt(prod + prod);  // FADD ST0,ST0 0x004bd779; FSQRT 0x004bd783
        vXr = (long double)dx / (long double)dist * spRaw
              + (long double)pTarget->velX23c;       // FDIV [ESP+0xc] 0x004bd773; FMUL ST1
                                                     // (RAW sp) 0x004bd787; FADD [EDI+0x23c] 78f
        vZr = (long double)dzF / (long double)dist * spRaw
              + (long double)pTarget->velZ240;       // FDIV [ESP+0xc] 0x004bd77d (float dz);
                                                     // FMUL ST1 0x004bd78b; FADD [EDI+0x240] 797
    } else {
        // ---- TANGENT branch 0x004bd637-702: (velX-side tx, velZ-side tz) =
        // (-Dzt,+Dxt) for angleDiff >= 0 ORDERED (fallthrough 0x004bd64e),
        // (+Dzt,-Dxt) for angleDiff < 0 OR NaN (JNZ 0x004bd64c -> 0x004bd668).
        long double tx, tz;
        if (!(angleDiff >= 0.0f)) {
            tx =  (long double)pTarget->posZ - (long double)self->posZ;
            tz = -((long double)pTarget->posX - (long double)self->posX);
        } else {
            tx = -((long double)pTarget->posZ - (long double)self->posZ);
            tz =  (long double)pTarget->posX - (long double)self->posX;
        }
        long double tdrRaw = x87_fsqrt(tx * tx + tz * tz);
            // raw squares 0x004bd680-92 (FLD ST1 x2 / FMUL ST3), FADDP 0x004bd69c,
            // FSQRT 0x004bd69e
        long double prod = (long double)self->decelRate264
                           * (long double)self->scriptF1b58 * tdrRaw;   // FMUL ST1 RAW
        long double spRaw = x87_fsqrt(prod + prod);  // FADD ST0,ST0 0x004bd6aa; FSQRT 6b2
        volatile float spF = (float)spRaw;           // FSTP [ESP+0xc] 0x004bd6b4
        vXr = tx / tdrRaw * (long double)spF + (long double)pTarget->velX23c;
            // FDIV ST0,ST1 (raw quotients) 0x004bd6a6/6ae; FMUL [ESP+0xc] (FLOAT sp)
            // 0x004bd6ba/6c0; FADD [EDI+0x23c] 0x004bd6c6
        vZr = tz / tdrRaw * (long double)spF + (long double)pTarget->velZ240;
            // FADD [EDI+0x240] 0x004bd6ce
    }
    volatile float vxF = (float)vXr, vZF = (float)vZr; // FST slots [ESP+0xc]/[ESP+0x10]
                                                     // 0x004bd6d6-dc / 0x004bd79f-da5
    self->scriptTargetVel1b80 =
        (float)x87_fsqrt(vXr * (long double)vxF + vZr * (long double)vZF);
            // raw x float-slot squares 0x004bd6e2-e8 / 0x004bd7ab-b1; FADDP; FSQRT;
            // FSTP [ESI+0x1b80] 0x004bd6f6-fa / 0x004bd7bf-c5
    volatile float velAngle = (float)Atan2_raw(vxF, vZF);
        // PUSH vZF then vxF slot; CALL 0x004ad920 RET 8 (0x004bd6ec-702 /
        // 0x004bd7b5-7cd) -> (vxF, vZF)
    self->scriptTargetHeading1b84 = velAngle;        // FST slot + FSTP [ESI+0x1b84]
                                                     // 0x004bd707-15 / 0x004bd7d2-e0

    long double hDiff = AngleDelta_raw(velAngle, self->heading);
        // PUSH [ESI+0x20c] then velAngle float slot (0x004bd71b-23 / 0x004bd7e6-ee)
        // -> arg1 = velAngle, arg2 = heading
    long double absHd = hDiff;
    if (!(hDiff >= 0.0L)) absHd = -absHd;            // FCOM 0.0/FCHS fabs 0x004bd728-35 /
                                                     // 0x004bd7f3-800
    if (absHd >= halfPi) {                           // FLD pi; FMUL .5; FXCH; FCOMPP;
                                                     // TEST AH,1; JNZ skip 0x004bd737-4c /
                                                     // 0x004bd802-817: flip iff >= ORDERED
                                                     // (NaN skips) - exact with >=
        self->scriptTargetHeading1b84 =
            (float)((long double)self->scriptTargetHeading1b84 + (long double)g_fPi_53d0e8);
                                                     // FADD [EDI]/FSTP [EDI], EDI =
                                                     // ESI+0x1b84 (0x004bd819-23)
        Normalize_addr(&self->scriptTargetHeading1b84);
                                                     // MOV ECX,EDI 0x004bd821; CALL 825
        self->scriptTargetVel1b80 = -self->scriptTargetVel1b80;
                                                     // FLD/FCHS/FSTP [ESI+0x1b80] 82a-32
    }
    volatile float absTailAD = angleDiff;
    if (!(angleDiff >= 0.0f)) absTailAD = -absTailAD;
    if (!(absTailAD >= self->scriptF1b50)) return 1; // tail 0x004bd838-5a: re-FABs the
                                                     // FLOAT angleDiff slot, FCOMP
                                                     // [ESI+0x1b50]; TEST AH,1; JZ->0-path:
                                                     // 0 iff >= ORDERED, < OR NaN -> 1
    return 0;
}
RE_REPLACE_SIG(0x004bd500, CFortress_ComputeAIFlankingVectorToFortress, "ai_steer", "83ec145356");
    // first 5 exe bytes 83 ec 14 53 56 (0x004bd500 SUB ESP,0x14; PUSH EBX/ESI);
    // reply's sig "83ec145356" already 5B.

// ---------------------------------------------------------------------------
// 0x004bd880: __thiscall(self ECX->ESI, const void *pPoint at entry [ESP+0x18]->EDI,
// uint32 refHeading at entry [ESP+0x1c]), RET 0x8 (c20800 at 0x004bdb88/bdb92, each
// after ADD ESP,0xc). I42 chunk 1 (M056). Flanking-to-POINT: identical structure to
// 0x004bd500 around the static point pPoint = (pt[0], _, pt[2]) and the RAW float-bit
// refHeading (script VM keeps its bits at CFortress+0x1bf4) instead of pTarget->heading,
// but with NO stealth 0.1f dist scale and NO pTarget velocity blend (vXr/vZr are just
// quotient x speed). Sets scriptTargetVel1b80 / scriptTargetHeading1b84, returns
// |AngleDelta(bearing,tAng)| < scriptF1b50 (NaN -> 1).
// Full asm read again this session (fnctx size 789; dump complete). Callees: Normalize
// 0x004adac0 x3 (&scriptF1b4c 0x004bd887-8f, &tAng slot [ESP+0x8] 0x004bd89a-a2,
// &scriptTargetHeading1b84 0x004bdb43-47), FastMath_Cos 0x004ada30 x2, FastMath_Atan2
// 0x004ad920 x3, FastMath_AngleDeltaRadians 0x004adb20 x3.
// A963d (2nd check A763d OK, verified in asm this session): halfPi = the float
// constants (long double)0x0053d0e8 * 0x0053d0f4 at 0x004bd8a7/969/da69/db24 (the
// 3.14159274L literal was MISMATCH); goalX/dxF/dzF/dist/angleDiff/spF/vxF/vZF are
// float dword slots (volatile); dxRaw (FSUB [ESI+0x1fc] 0x004bd8eb) and hDiff/absHd
// (0x004bda55/0x004bdb10, no float store before FCOM 0x004bda5a/bdb15 and FCOMPP)
// stay RAW -> long double + AngleDelta_raw; sqrtl -> x87_fsqrt (FSQRT 0x004bd929/
// 9e0/9f4/dab5, NaN paths must not call MSVCRT sqrtl - session-131 rule).
// REPLY CORRECTIONS (behavioural, NaN-only; same three as 0x004bd500):
// (1) branch gate 0x004bd977-7e: FCOMPP / TEST AH,1 / JNZ -> DIRECT branch on NaN
//     absADf (reply's `< halfPi` misroutes NaN); written !(absADf >= halfPi).
// (2) tangent pairing gate 0x004bd988-96: FCOMP 0.0 / JNZ -> 0x004bd9ae pairing
//     (+Dzt, -Dxt for the velX/velZ sides) on NEGATIVE OR NaN angleDiff.
// (3) tail 0x004bdb71-7c: FCOMP [ESI+0x1b50] / TEST AH,1 / JZ->0: return 1 iff
//     absADf < scriptF1b50 OR NaN (reply returns 0 on NaN).
// Precision: like 0x004bd500 - tangent branch divides by the RAW tanDist
// (FDIV ST0,ST1 0x004bd9e8/9f0) and multiplies by the FLOAT speed slot (FSTP
// [ESP+0x18] 0x004bd9f6; FMUL [ESP+0x18] 0x004bd9fc/da02); direct branch divides
// by the FLOAT dist slot (FDIV dword [ESP+0x18] 0x004bdaa5/dAAF) and multiplies
// by the RAW speed (FMUL ST1 0x004bdab9/dabd); squares = raw x own FLOAT slot
// (0x004bda14/1a, 0x004bdacd/ad3); dist = sqrtl(dx*dx + dzRaw*float(dzRaw))
// (0x004bd908-18). goalZ stays RAW (0x004bd8e0-ed).
uint32_t __attribute__((thiscall)) CFortress_ComputeAIFlankingVectorToPoint(
        CFortress *self, const void *pPoint, uint32_t refHeading)
{
    const float *pt = (const float *)pPoint;   // pPoint = (x, y, z) float[3]; z = [8]
                                               // (FLD [EDI+0x8] at 0x004bd8e6)
    float fRef;
    memcpy(&fRef, &refHeading, sizeof fRef);   // FLD dword [ESP+0x1c] 0x004bd894
    const long double halfPi = (long double)3.14159274f * 0.5L; // FLD [0x0053d0e8]
    Normalize_addr(&self->scriptF1b4c);                           // 0x004bd887-8f
    float tAng = (float)((long double)fRef + (long double)self->scriptF1b4c);
                                                                 // 0x004bd894-9e
    Normalize_addr(&tAng);                                        // 0x004bd8a2

    volatile float goalX = (float)(FastMath_Cos((float)((long double)tAng - halfPi))
                                   * (long double)self->scriptF1b38 + (long double)pt[0]);
        // 0x004bd8a7-8d5 (FSUBR float arg; FMUL [ESI+0x1b38]; FADD [EDI];
        // FSTP dword slot E-0x8 -> volatile; Cos returns float10 - VA call)
    long double goalZRaw = FastMath_Cos(tAng)
                           * (long double)self->scriptF1b38 + (long double)pt[2];
        // 0x004bd8ca-ed (tAng FLOAT slot pushed as 2nd Cos arg; stays RAW in ST0)
    long double dxRaw = (long double)goalX - (long double)self->posX;
                                                      // FLD E-0x8; FSUB [ESI+0x1fc]
                                                      // 0x004bd8e0-eb (80-bit, NOT exact)
    long double dzRaw = goalZRaw - (long double)self->posZ;
                                                      // FSUB [ESI+0x200] 0x004bd900
    volatile float dxF = (float)dxRaw;                // FST [ESP+0xc] 0x004bd908
    volatile float dzF = (float)dzRaw;                // FST [ESP+0x10] 0x004bd912
    volatile float dist = (float)x87_fsqrt(dxRaw * (long double)dxF
                                           + dzRaw * (long double)dzF);
        // raw x own float slot: FMUL [ESP+0xc] 0x004bd90c / [ESP+0x10] 0x004bd916;
        // FADDP ST2,ST0 0x004bd924; FSQRT 929; FSTP [ESP+0x1c] 0x004bd932 (slot
        // E+0x4 in frame terms - read as FLOAT dist by the direct branch below)
        // dx float slot [ESP+0xc] 0x004bd908; FADDP ST2,ST0 0x004bd924; FSQRT 929;
        // FSTP [ESP+0x1c] 0x004bd932 (slot [ESP+0x18] in frame terms - read as
        // FLOAT dist by the direct branch below)
    float bearing = Atan2_raw(self->posX - pt[0], self->posZ - pt[2]);
        // FLD [ESI+0x1fc]/FSUB [EDI] and [ESI+0x200]/FSUB [EDI+0x8] 0x004bd91a-22;
        // raw sqrt value and the two float diffs pushed via placeholder slots
        // (0x004bd928-3a); arg1 = x-diff; FSTP [ESP+0x1c] 0x004bd93f (float slot)
    volatile float angleDiff = AngleDelta_raw(bearing, tAng);
        // PUSH tAng ([ESP+0x8]) then bearing (0x004bd94b-4d) -> arg1 = bearing;
        // FST float slot [ESP+0x1c] 0x004bd952
    float absADf = angleDiff;
    if (!(angleDiff >= 0.0f)) absADf = -absADf;       // raw flags (FCOMP 0.0 0x004bd956)
                                                      // on the float copy 0x004bd95c-67
    long double vXr, vZr;
    if (!(absADf >= halfPi)) {                        // FCOMPP/JNZ 0x004bd977-7e (NaN
                                                      // -> DIRECT branch)
        // ---- DIRECT branch 0x004bda89-bf:
        long double prod = (long double)self->decelRate264
                           * (long double)self->scriptF1b58 * (long double)dist;
            // FMUL [ESI+0x1b58] 0x004bda8f; FMUL [ESP+0x18] (FLOAT dist) 0x004bda9f
        long double spRaw = x87_fsqrt(prod + prod);   // FADD ST0,ST0 0x004bdaab; FSQRT dab5
        vXr = (long double)dxF / (long double)dist * spRaw;
                                                      // FDIV [ESP+0x18] 0x004bdaa5 (FLOAT
                                                      // dist slot); FMUL ST1 (RAW sp) dab9
        vZr = (long double)dzF / (long double)dist * spRaw;
                                                      // FDIV 0x004bdaaf; FMUL ST1 dabd
    } else {
        // ---- TANGENT branch 0x004bd984-9f6: (velX-side tx, velZ-side tz) =
        // (-Dzt,+Dxt) for angleDiff >= 0 ORDERED (0x004bd998-9ac),
        // (+Dzt,-Dxt) for angleDiff < 0 OR NaN (JNZ 0x004bd996 -> 0x004bd9ae).
        long double tx, tz;
        if (!(angleDiff >= 0.0f)) {
            tx =  (long double)pt[2] - (long double)self->posZ;
            tz = -((long double)pt[0] - (long double)self->posX);
        } else {
            tx = -((long double)pt[2] - (long double)self->posZ);
            tz =  (long double)pt[0] - (long double)self->posX;
        }
        long double tdrRaw = x87_fsqrt(tx * tx + tz * tz);
            // raw squares 0x004bd9c2-d4 (FLD ST1 x2 / FMUL ST3), FADDP 0x004bd9de,
            // FSQRT 0x004bd9e0
        long double prod = (long double)self->decelRate264
                           * (long double)self->scriptF1b58 * tdrRaw;  // FMUL ST1 RAW
        long double spRaw = x87_fsqrt(prod + prod);   // 0x004bd9ec/9f4
        volatile float spF = (float)spRaw;            // FSTP [ESP+0x18] 0x004bd9f6
        vXr = tx / tdrRaw * (long double)spF;         // FDIV ST0,ST1 raw 0x004bd9e8/9f0;
                                                      // FMUL [ESP+0x18] (FLOAT sp) 9fc/a02
        vZr = tz / tdrRaw * (long double)spF;         // (NO velocity FADDs: static point)
    }
    volatile float vxF = (float)vXr, vZF = (float)vZr; // FST slots 0x004bda08-0e /
                                                      // 0x004bdac1-ca
    self->scriptTargetVel1b80 =
        (float)x87_fsqrt(vXr * (long double)vxF + vZr * (long double)vZF);
            // raw x float-slot squares 0x004bda14-1a / 0x004bdacd-d3; FADDP; FSQRT;
            // FSTP [ESI+0x1b80] 0x004bda28-2c / 0x004bdae1-e7
    float velAngle = Atan2_raw(vxF, vZF);             // PUSH vZF then vxF slot; CALL
                                                      // 0x004ad920 RET 8 (0x004bda1e-34 /
                                                      // 0x004bdad7-daef)
    self->scriptTargetHeading1b84 = velAngle;         // FST slot + FSTP [ESI+0x1b84]
                                                      // 0x004bda39-47 / 0x004bdaf4-02
    long double hDiff = AngleDelta_raw(velAngle, self->heading);
        // PUSH [ESI+0x20c] then velAngle slot (0x004bda4d-55 / 0x004bdb08-10);
        // RAW ST0: fabs FCOM 0x004bda5a/bdb15 and FCOMPP halfPi 0x004bda77/bdb32
    long double absHd = hDiff;
    if (!(hDiff >= 0.0L)) absHd = -hDiff;             // 0x004bda5a-67 / 0x004bdb15-22
    if (absHd >= halfPi) {                            // FLD pi; FMUL .5; FXCH; FCOMPP;
                                                      // TEST AH,1; JNZ skip 0x004bda69-7e /
                                                      // 0x004bdb24-39: flip iff >= ORDERED
        self->scriptTargetHeading1b84 =
            (float)((long double)self->scriptTargetHeading1b84 + 3.14159274f);
                                                      // FADD/FSTP [EDI], EDI = ESI+0x1b84
                                                      // 0x004bdb3b-45
        Normalize_addr(&self->scriptTargetHeading1b84);           // MOV ECX,EDI
                                                      // 0x004bdb43; CALL 0x004bdb47
        self->scriptTargetVel1b80 = -self->scriptTargetVel1b80;
                                                      // FLD/FCHS/FSTP [ESI+0x1b80] b4c-54
    }
    if (!(absADf >= self->scriptF1b50)) return 1;     // tail 0x004bdb5a-7c: fabs of the
                                                      // float angleDiff slot, FCOMP
                                                      // [ESI+0x1b50]; TEST AH,1; JZ->0:
                                                      // 0 iff >= ORDERED, < OR NaN -> 1
    return 0;
}
RE_REPLACE_SIG(0x004bd880, CFortress_ComputeAIFlankingVectorToPoint, "ai_steer", "83ec0c568b");
    // first 5 exe bytes 83 ec 0c 56 8b (0x004bd880: SUB ESP,0xc; PUSH ESI; 8bf1
    // MOV ESI,ECX); reply's sig "83ec0c568bf1" (8B) trimmed per the 5-byte rule.

// ---- scoring globals/constants of 0x004bdba0 (values read via Ghidra read_memory
// 0x0053d134 len 12 THIS session: 53d134 = -0.01953125f (00 00 a0 bc),
// 53d138 = -15.0f (00 00 70 c1)) ----
    // float table indexed by (def->subType3e & 7) + nPriorityRow*8 (FADD
    // [ECX*4+0x005660d0] at 0x004bdc4d)
// Crt_Rand: the projectile.h:220 RE_FUNC define (this TU includes projectile.h);
// CALL 0x005283a0 at 0x004bdc0a.

// 0x004bdba0  CFortress_SelectBestEnemyComponentTarget
// __thiscall(CFortress *self in ECX, int32_t nPriorityRow at [ESP+4]), RET 4
// (c20400 at 0x004bdc8b), size 238. Returns the component of components3d90 with the
// MINIMUM score (ties prefer the LATER component - see the comparison below), or NULL
// when componentCount <= 0 or every candidate loses. Callers (still original):
// 0x004b4db1 (in 0x004b4cc0) and 0x004b842e (in 0x004b7920); the walk description of
// RE_NOTES 9826 ("PUSH EAX; MOV ECX,fort; CALL 0x004bdba0") is the second site.
CFortressComponent *__attribute__((thiscall)) CFortress_SelectBestEnemyComponentTarget(
        CFortress *self, int32_t nPriorityRow)
{
    int32_t nCount = self->componentCount;            // MOV EAX,[ECX+0x3d8c] 0x004bdba3;
                                                      // cached for the loop trip at
                                                      // 0x004bdbb3 (CMP EBX,EAX reloads
                                                      // that slot at 0x004bdc75-7a)
    CFortressComponent *pBest = 0;                    // EDI (XOR 0x004bdbab)
    int32_t i = 0;                                    // EBX (XOR 0x004bdbad)
    float fBestScore = 0.0f;                          // float slot [ESP+0x10]; never read
                                                      // before its first FSTP (JZ-first
                                                      // path 0x004bdc54)

    if (nCount > 0) {                                 // TEST EAX/JLE 0x004bdbb5-004bdbb9
        uintptr_t rowBase = (uintptr_t)nPriorityRow * 8; // LEA EBP,[EAX*8] 0x004bdbc5
                                                          // (arg slot read before it is
                                                          // reused as the dz scratch)
        do {
            CFortressComponent *pComp =               // slot guard RE-READS
                (i < self->componentCount)            // [ECX+0x3d8c] every iteration
                    ? self->components3d90[i] : 0;    // (0x004bdbd2 JGE->NULL); NO null
                                                      // guard on pComp (0x004bdbe7 derefs)
            float fX = pComp->localPos.x;             // FLD [ESI] 0x004bdbec
            float fZ = pComp->localPos.z;             // MOV EDX,[ESI+8]; FST slot
                                                      // [ESP+0x28] 0x004bdbe7-ec
            float fDist =                             // fZ*fZslot (FMUL mem 0x004bdbf8)
                (float)x87_fsqrt((long double)fX * fX +   // + fX*fX (FMUL ST2 0x004bdbfe);
                             (long double)fZ * fZ);   // FADDP; FSQRT 80-bit; FSTP to the
                                                      // FLOAT slot [ESP+0x1c] 0x004bdc04
            int32_t rnd = Crt_Rand() & 0xff;          // CALL 0x005283a0 0x004bdc0a; AND
                                                      // EAX,0xff 0x004bdc15; FILD (exact)
            CComponentDef *pDef = pComp->def;         // MOV ECX,[ESI+0x54c] 0x004bdc0f
            long double fRatio =                      // FLD [ESI+0x550]; FDIV
                (long double)pComp->curHealth550 /    // [ECX+0x28]: 80-bit quotient
                (long double)pDef->maxHealth28;       // 0x004bdc1a-20
            // the score stays in 80-bit registers end to end (never stored as a value):
            // FMUL [0x0053d138]=-15.0f on the ratio (FXCH 0x004bdc35, FMUL 0x004bdc37),
            // FMUL [0x0053d134]=-0.01953125f on the rand (FXCH 0x004bdc3d, 0x004bdc3f),
            // FSUBR the FLOAT dist slot (0x004bdc45), FSUBP (0x004bdc4b), FADD the
            // priority-table float (0x004bdc4d).
            long double fScore =
                ((long double)fDist - (long double)rnd * k_fRandScoreJitter_53d134) -
                fRatio * k_fHealthScoreWeight_53d138;
            fScore += g_afTargetPriority_5660d0[(pDef->subType3e & 7) + rowBase];
                                                      // ADD CL... MOV CL,[ECX+0x3e]; AND
                                                      // ECX,7; ADD ECX,EBP 0x004bdc27-2d
            // the replace test: FLD best-slot; FCOMP (ST0 = best, ST1 = new score);
            // TEST AH,0x41 = C0|C3 = (best < score)|(best == score)|(NaN sets all three);
            // JNZ keeps the OLD best (0x004bdc56-61). So the exe replaces iff
            // score < best STRICTLY (ties keep the FIRST component); NaN on either
            // side keeps the old best. The reply's strict `<` is exactly right (NOTE:
            // an earlier reading of this test as "C3 only" was wrong - x87 SW bit 8 =
            // C0 lives in AH bit 0, cf. the s172 0x004bd410 tail with the same mask).
            if (pBest == 0 || fScore < (long double)fBestScore) {
                fBestScore = (float)fScore;           // FSTP float round into the slot
                                                      // 0x004bdc63/0x004bdc6b (the kept
                                                      // best is the FLOAT-rounded score)
                pBest = pComp;                        // MOV EDI,ESI 0x004bdc67
            }
            ++i;                                      // INC EBX 0x004bdc79
        } while (i < nCount);                         // CMP EBX,EAX; JL 0x004bdc7a-7c
    }
    return pBest;                                     // MOV EAX,EDI 0x004bdc84
}
RE_REPLACE_SIG(0x004bdba0, CFortress_SelectBestEnemyComponentTarget, "ai_steer", "83ec148b81");
    // first 5 exe bytes 83 ec 14 8b 81 (0x004bdba0: SUB ESP,0x14; MOV EAX,[ECX+0x3d8c]
    // start); reply's sig "83ec148b818c3d0000" (9B) trimmed per the 5-byte rule.

// 0x004bdf40  CFortress_ClampAllComponentEnergyToMax
// __thiscall(CFortress *self in ECX), RET 0 (0x004bdf93), size 84. For every component
// compute cap = def->energyFactorFC * def->energyFactorF0 in 80-bit and store it into
// comp->energy (+0x558) when it is BELOW the current energy - or when the compare is
// UNORDERED, which overwrites a NaN energy with the (possibly NaN) product. Only
// caller 0x00432ac7 (inside 0x00432a90, not rebuilt).
void __attribute__((thiscall)) CFortress_ClampAllComponentEnergyToMax(CFortress *self)
{
    int32_t nCount = self->componentCount;          // MOV EDI,[ECX+0x3d8c] 0x004bdf42
    int32_t i = 0;                                  // XOR ESI 0x004bdf48
    if (nCount > 0) {                               // TEST EDI/JLE 0x004bdf4a-4c
        do {
            CFortressComponent *pComp =             // guard RE-READS [ECX+0x3d8c]
                (i < self->componentCount)          // per iteration (0x004bdf4e) and
                    ? self->components3d90[i] : 0;  // the NULL slot is DEREFERENCED
                                                      // (MOV EAX,[EDX+0x54c] 0x004bdf63)
            CComponentDef *pDef = pComp->def;       // 0x004bdf63
            long double fCap =                      // FLD [EAX+0xfc]; FMUL [EAX+0xf0]:
                (long double)pDef->energyFactorFC   // 80-bit product, ONE rounding
                * pDef->energyFactorF0;             // 0x004bdf69-6f
            // FCOM [EDX+0x558] (ST0 = cap vs energy; C0 = cap BELOW energy, all of
            // C0/C2/C3 on NaN); TEST AH,0x1; JZ skip 0x004bdf75-80: the exe stores iff
            // cap < energy ORDERED OR UNORDERED. REPLY CORRECTION: its strict `<` kept
            // a NaN energy unclamped; here it is replaced by the cap. cap == energy
            // stores the same value (not observable).
            if (!(fCap >= (long double)pComp->energy))
                pComp->energy = (float)fCap;        // FSTP dword [EDX+0x558] 0x004bdf82
                                                      // (rounding only on the store)
            ++i;                                    // INC ESI 0x004bdf8c; CMP ESI,EDI;
        } while (i < nCount);                       // JL 0x004bdf8f
    }
}
RE_REPLACE_SIG(0x004bdf40, CFortress_ClampAllComponentEnergyToMax, "component", "56578bb98c");
    // first 5 exe bytes 56 57 8b b9 8c (0x004bdf40: PUSH ESI; PUSH EDI;
    // MOV EDI,[ECX+0x3d8c] start); reply's sig "56578bb98c3d0000" (9B) trimmed per the
    // 5-byte rule.
