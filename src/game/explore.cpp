// I36 chunk 1 (session 127): M050_reply.txt functions integrated into the explore.cpp
// translation unit: Clock_AdvanceTime (0x004a43e0), the disconnected-player entity purge
// (0x004a4470) and the world ray-pick/hover update (0x004a4570). All bodies re-read from
// decomp/strat_all.asm in this session; every address quoted below was in that output.
// The remaining 21 M050 functions follow in later chunks - do not mark I36 done yet.
#include "../core/re.h"

#include <windows.h>
#include <stdint.h>
#include <stddef.h>     // offsetof (ModelRegistryEntry / ModelPreloadDef asserts, I74)
#include <stdlib.h>     // abs (box-select deltas, 0x004a5555..67)
#include <string.h>     // memset (0x004a74a0 visited grid, 0x004a79c0 exec desc)
#include <math.h>       // sqrtf (0x004a7527 FSQRT)

#include "explore.h"
#include "cursor.h"       // imp_timeGetTime (IAT slot 0x006007b0)
#include "component.h"    // CFortress / CFortressComponent / CProjectileOrEffect / CCameraController
#include "shared_structs.h" // H2 (session 185): CMaterialAssetRe - one definition there
#include "projectile.h"   // g_pEntityListHead_574c80, g_pObjListA_5acc40, g_DefaultWeatherCamY_589a84, FastMath_Cos
#include "savegame.h"     // CUIWindow (roots g_pUIWindowRoot1..5 / g_uiBuildTree2 and
                         // g_pWorldTerrain_5bc1f8 now come from globals.h, D7)
#include "x87.h"          // x87_ftol for HexGrid_LocalPosToAxialHex (0x004a6ed4/ef7 CALL __ftol 0x005283d0; T17a session 235: plain (int32_t)(long double) casts here compile to a NEAREST-mode FISTL and differed from the original on negative quotients - the self-test caught it; x87_ftol's (int64_t) path truncates like __ftol's RC=11b FISTP qword)

// ---------------------------------------------------------------------------
// 0x004a43e0 Clock_AdvanceTime - thiscall(ECX = CGameClock *), stack arg deltaMs, RET 0x4.
// asm-checked session 127 (decomp/strat_all.asm 004a43e0..004a4469):
// - timeGetTime via CALL EDI with MOV EDI,[0x006007b0] at 0x004a43e7 (cursor.h imp_timeGetTime).
// - the Clock_GetGameMs 0x004a43c0 pause branch is inlined three times:
//   TEST [ESI+0x38] / JZ -> CALL EDI; SUB EAX,[ESI+0x40], else MOV EAX,[ESI+0x3c]
//   (0x004a43ed.., 0x004a441b.., 0x004a442d..).
// - 0x004a43fe..0x004a4413: MOV ECX,[ESI+0x30]; LEA ECX,[ECX+ECX*2]; SHL ECX,1 -> 6*clamp30
//   (31*6 = 186 in .data); EAX -= 6*clamp30; MOV EDX,[ESP+0x14] = the stack arg;
//   EAX -= EDX; [ESI+0x40] += EAX (epoch clamp, RE_NOTES:179).
// - 0x004a4427 SHR EAX,0x5 -> [ESI+0x24] (32 ms fixed-step ticks).
// - 0x004a4441 MOV dword [ESP+0xc],0 + 0x004a4455 [ESI+0x10] = EAX + 0x004a4451 [ESP+4] = EAX,
//   then 0x004a4458 FILD qword [ESP+4]: the high dword is 0, so the 64-bit value is the
//   ZERO-extended uint32 elapsed; FMUL dword [0x0053cfb0] at 0x004a445c.
//   Value at 0x0053cfb0 read this session: 6f 12 83 3a = 0.001f (NOT the 0.03125f that
//   RE_NOTES:181 claimed - correction recorded there).
// ---------------------------------------------------------------------------
void __attribute__((thiscall)) Clock_AdvanceTime(CGameClock *self, uint32_t deltaMs)
{
    const uint32_t clamp6 = (uint32_t)self->clampTicks30 * 6u; // 0x004a43fe..0x004a4408

    uint32_t gameMs;
    if (self->pausedFlag38 == 0) gameMs = imp_timeGetTime() - self->epoch40; // 0x004a43f9
    else                         gameMs = self->pausedMs3c;                  // 0x004a43f4
    self->epoch40 += gameMs - clamp6 - deltaMs;                              // 0x004a440f..13

    if (self->pausedFlag38 == 0) gameMs = imp_timeGetTime() - self->epoch40; // 0x004a4422
    else                         gameMs = self->pausedMs3c;                  // 0x004a441d
    self->ticks24 = gameMs >> 5;                                             // 0x004a4427 SHR 5

    if (self->pausedFlag38 == 0) gameMs = imp_timeGetTime() - self->epoch40; // 0x004a4439
    else                         gameMs = self->pausedMs3c;                  // 0x004a4434
    uint32_t elapsed = gameMs - clamp6;                                      // 0x004a444f
    self->elapsedMs10 = elapsed;                                             // 0x004a4455
    // FILD reads the qword {elapsed, 0} = zero-extended uint32, then *0.001f (0x004a4458..62):
    // the 64-bit integer load stays exact on the 80-bit stack and the product rounds ONCE at
    // the FSTP dword [ESI+0x1c]. A leading (float) cast would double-round once elapsed >=
    // 2^24 ms (~4.66 h of game time) - keep the multiply in long double (A961a).
    self->elapsedSec1c = (float)((ld)(uint64_t)elapsed * (ld)kMsToSec_0053cfb0);
}
RE_REPLACE_SIG(0x004a43e0, Clock_AdvanceTime, "explore", "83ec08568b"); // first 5 bytes (83 ec 08 56 8b)

// ---------------------------------------------------------------------------
// Globals for this TU (canonical addresses; names per src/data/globals.h where taken).
typedef int32_t DisconnectedIdsArray[32];                          // EBX=0x5b7a68, +4 per i

// Callees (canonical names from menu.cpp:387/394; conventions re-shown by this TU's
// call sites: PUSH ESI + MOV ECX then CALL with NO ADD ESP -> RET 4; the second has one
// ECX arg and its return value continues the list walk -> thiscall, RET 0).
#define Proj_DeactivateAndReturnToPool \
    RE_FUNC(void *(__attribute__((thiscall)) *)(void *, int32_t), 0x00466590)
#define CFortress_Shutdown \
    RE_FUNC(CFortress *(__thiscall *)(CFortress *), 0x0042d870)

// 0x004a4470: __cdecl, RET 0, size 253. For every disconnected player id, deactivate the
// projectiles/effects of the three lists and shut down fortresses whose packed net id
// belongs to that player (asm-checked session 127, decomp/strat_all.asm 004a4470..004a446c):
// - 0x004a4470..7d: count = [0x005bdd84]; JLE goes straight to the tail store (the count is
//   zeroed unconditionally, even on the early return).
// - outer loop: 0x004a4551 RE-READS [0x005bdd84] as the trip count per iteration (EBP<count),
//   EBX walks 0x005b7a68 in dwords (playerId = [[0x004a448f MOV EDI,[EBX]]]).
// - the net-id -> player-slot shift is re-derived PER NODE: MOV ECX,[0x00574644];
//   MOV ECX,[ECX]; MOV ECX,[ECX+0x50]; SHR EDX,CL (dword load at +0x50, CL masks to 31),
//   i.e. shift = dword[[[0x00574644]+0]+0x50]. Compare (netId >> shift) == playerId for
//   CProjectileOrEffect.netId (+0x218) and CFortress.netId470c (+0x470c, 0x004a449b/452b).
// - match in a projectile list: p = 0x00466590(p, 0) (return = next node); else p = p->next.
// - fortress match: [EAX+0x1f8] = 0 (0x004a4542, same quirk as Mission_Restart menu.cpp:470)
//   then f = 0x0042d870(f) (return = next).
// Differences to the M050 reply body: the reply cached the shift before the loops and read
// it as one byte after one dereference; the asm loads a DWORD after two dereferences of
// [0x00574644], per node. Behaviour is identical when the byte at +0x50 is the shift, but
// this body mirrors the asm.
// ---------------------------------------------------------------------------
static inline uint32_t NetEntityPlayerShift(void)
{
    void *root = g_NetSession_574644;                    // projectile.h (0x00574644)
    uint8_t *obj = *(uint8_t **)root;             // MOV ECX,[ECX]
    return *(uint32_t *)(obj + 0x50) & 31u;       // MOV ECX,[ECX+0x50]; SHR EDX,CL
}

void __cdecl Explore_PurgeDisconnectedPlayerEntities(void)
{
    if (g_nDisconnectedPlayerCount > 0) {
        for (int32_t i = 0; i < g_nDisconnectedPlayerCount; i++) { // 0x004a4551 re-read
            int32_t playerId = g_DisconnectedPlayerIds[i];         // 0x004a448f

            CProjectileOrEffect *p = g_pObjListA_5acc40;                 // 0x004a448a (0x005acc40)
            while (p != 0) {
                uint32_t sh = NetEntityPlayerShift();
                if (((uint32_t)p->netId >> sh) == (uint32_t)playerId) // SHR = logical
                    p = (CProjectileOrEffect *)Proj_DeactivateAndReturnToPool(p, 0); // 0x004a44af (RET 4)
                else
                    p = p->next;
            }
            p = g_pObjListB_5acc08;                                // 0x004a44bc
            while (p != 0) {
                uint32_t sh = NetEntityPlayerShift();
                if (((uint32_t)p->netId >> sh) == (uint32_t)playerId)
                    p = (CProjectileOrEffect *)Proj_DeactivateAndReturnToPool(p, 0); // 0x004a44df
                else
                    p = p->next;
            }
            p = g_pObjListC_5acbd8;                                // 0x004a44ec
            while (p != 0) {
                uint32_t sh = NetEntityPlayerShift();
                if (((uint32_t)p->netId >> sh) == (uint32_t)playerId)
                    p = (CProjectileOrEffect *)Proj_DeactivateAndReturnToPool(p, 0); // 0x004a450f
                else
                    p = p->next;
            }

            CFortress *f = g_pEntityListHead_574c80;                         // 0x004a451c (0x00574c80)
            while (f != 0) {
                uint32_t sh = NetEntityPlayerShift();
                if ((f->netId470c >> sh) == (uint32_t)playerId) {
                    f->field1f8 = 0;                               // 0x004a4542
                    f = CFortress_Shutdown(f);                     // 0x004a4548 (RET 0)
                } else {
                    f = f->next;
                }
            }
        }
    }
    g_nDisconnectedPlayerCount = 0;                                // 0x004a4564 tail
}
RE_REPLACE_SIG(0x004a4470, Explore_PurgeDisconnectedPlayerEntities, "explore", "a184dd5b00");

// ---------------------------------------------------------------------------
// Callees of the ray-pick update: 0x004a4870 (ECX=self, 1 stack arg -> RET 4) and
// 0x004a4c00 (ECX=self, 2 stack args -> RET 8) were RE_FUNC hooks in session 127; from
// THIS chunk (session 128) they are rebuilt in this TU below, so 0x004a4570 calls the C
// versions directly (conventions re-shown by the call sites 0x004a45ac/0x004a483d and
// 0x004a469b/0x004a46fa: PUSH args + MOV ECX, no ADD ESP after the CALL).
// 0x004a6ea0 HexGrid_LocalPosToAxialHex was RE_FUNC through chunk 15; it is REBUILT in
// this TU (I36 chunk 16, session 133), body at the bottom of this file (it needs the
// hex-grid constant macros defined there). Forward declaration so the C callers in
// 0x004a4570/0x004a4c00/0x004a5180 keep compiling; parameter types identical to the old
// RE_FUNC typedef (const float *, int32_t *), fastcall ECX/EDX -> RET 0, so no call
// site changed.
void __attribute__((fastcall)) HexGrid_LocalPosToAxialHex(
    const float *pLocalPos, int32_t *pOutHex);
int32_t __attribute__((thiscall)) CFortress_CheckComponentWeaponRangeRingHover(
    CFortress *self, CFortressComponent *comp);
int32_t __attribute__((thiscall)) CFortress_PickHexAndComponentAtWorldPos(
    CFortress *self, const float *worldPos, CFortressComponent **ppOutComp);

// [0x005bde80] = camera controller POINTER slot; its +0x00 (cam->targetFortress) is the
// viewed fortress. DOUBLE dereference: 0x004a4573..7b MOV EAX,[0x5bde80]; MOV ESI,[EAX]
// and 0x004a46f0..f6 MOV ECX,[0x5bde80]; CMP EDI,[ECX] (bytes re-read THIS session,
// T17a: the single-deref macro version crashed the rebuilt side - it returned the cam
// object, then wrote hoverFortress at cam+0x128 past the 0xfc object). The asm re-reads
// the slot at 0x004a46f0 PER other-fortress iteration, so this is a macro used at both
// sites, not a cached local.
// (D11: the address literal in this FUNCTION-LIKE macro became the globals.h name; the
// contents value of g_pCameraController_5bde80 IS the cam object pointer, so the double
// dereference is unchanged: MOV EAX,[0x5bde80]; MOV ESI,[EAX].)
#define CameraViewedFortress() \
    (*(CFortress **)(uintptr_t)g_pCameraController_5bde80)
// x87 constants read by the ray math (bytes seen this session at 0x0053cf90:
// 0x90 db 0f 49 40 = 3.14159274f, 0x9c 00 00 00 3f = 0.5f, 0xa8 00 00 00 00 = 0.0f).

// 0x004a4570: __cdecl, RET 0, size 761. Per-frame world cursor pick against the viewed
// fortress and the other fortresses (asm-checked session 127, decomp/strat_all.asm
// 004a4570..004a4868):
// - 0x004a4573..80: fort = [0x005bde80]->+0x00; fort->hoverFortress = fort.
// - 0x004a4586..d2: run 0x004a4870 for every component (count cached in EDI for the bound,
//   array slot only taken while i < [ESI+0x3d8c], else NULL; hasHover frame slot [ESP+0x10]
//   = (result || old) - the branchy sequence 0x004a45b1..c5 is equivalent to
//   `if (result) hasHover = 1;`).
// - 0x004a45d2..f1: gate 1 FLD [ESI+0xf8] / FCOMP [0x0053cfa8] (=0.0f, read_memory 2026-11-29)
//   / FNSTSW AX / TEST AH,0x40 / JNZ to the tail, then [ESI+0x138] != 0. AH&0x40 = C3 =
//   equal OR unordered, so a NaN rayGroundY takes the SAME tail as 0.0f (M144-10: the C
//   gate below uses strict ordered compares so NaN follows the original JNZ).
// - 0x004a45f7..693: fCos = FastMath_Cos(heading); fSin = FastMath_Cos([0x53cf90]*[0x53cf9c]
//   - heading); localRay = R(heading)^T * (rayGround - {posX 0x1fc, ., posZ 0x200}) with
//   y = rayGroundY - posY(0x294): x = dx*fCos - dz*fSin (FSUBP 0x004a4661), z = dx*fSin +
//   dz*fCos (FADDP 0x004a4685).
// - 0x004a4696: HexGrid_LocalPosToAxialHex(ECX = &localRayX, EDX = &axialHexCol).
// - 0x004a469b..: pick on self: (ECX=fort, PUSH &rayGroundX; PUSH 0x005bbd58)
//   -> [ESI+0x134] = result; hit: copy localRay -> pickLocal*, axial -> pickHex*, RET.
// - miss (0x004a46e6): walk g_pEntityListHead_574c80 skipping [0x005bde80]->+0x00 (slot re-read per
//   node); on a hit: hoverFortress = other, same rotation with OTHER's heading/posX/posZ/
//   posY(0x294) writing pickLocal*, HexGrid_LocalPosToAxialHex(&pickLocalX, &pickHexCol),
//   RET. (FastMath_Cos returns exact float32 table values, so the C float arithmetic here
//   is bit-identical to the x87 sequence; every stored slot is a float store like FSTP.)
// - exhausted (0x004a4717): pickResult134 = (hasHover == 0); g_pHoveredComponent = 0;
//   pickLocal* = localRay*; pickHex* = axial*; RET.
// - gate-fail tail (0x004a4817): componentCount re-read; run 0x004a4870 for every slot
//   again (its accumulated EDI flag at 0x004a481f..4a is NEVER stored - kept as a no-op);
//   g_pHoveredComponent = 0; pickResult134 = 0; RET.
// ---------------------------------------------------------------------------
void __cdecl Explore_UpdateWorldRayPickAndHoverState(void)
{
    CFortress *fort = CameraViewedFortress();   // 0x004a4573..7b
    int32_t hasHover = 0;                       // frame slot [ESP+0x10]

    fort->hoverFortress = fort;                 // 0x004a4580
    int32_t n = fort->componentCount;           // 0x004a4586 (EDI, loop bound)
    for (int32_t i = 0; i < n; i++) {
        CFortressComponent *comp = (i < fort->componentCount) ? fort->components3d90[i] : 0;
        if (CFortress_CheckComponentWeaponRangeRingHover(fort, comp) != 0)
            hasHover = 1;
    }

    // 004a45d2 FLD [ESI+0xf8]; 004a45d8 FCOMP dword [0x0053cfa8]=0.0f; 004a45de FNSTSW AX;
    // 004a45e0 TEST AH,0x40; 004a45e3 JNZ 0x004a4817 -> C3 (equal OR NaN) goes to the tail.
    // `(v < 0 || v > 0)` is "ordered and non-zero": NaN -> both false, +/-0.0 -> both false
    // (FCOM says -0.0 == 0.0), matching the original; a plain `v != 0.0f` entered the body
    // on NaN (review t3_s0475, M144-10 session 591).
    if ((fort->rayGroundY < 0.0f || fort->rayGroundY > 0.0f)
        && fort->rayHitValid138 != 0) {                           // 0x004a45d2..0x004a45f1
        // T17a session 235 (self-test 0x004a4570 case 78 + 0x004a4c00 case 83):
        // FastMath_Cos's SECOND arg is (heading - pi/2) at 0x004a4623 FSUBP (not
        // pi/2 - heading; cos table lookup is not guaranteed even in the argument),
        // and the products/subtractions stay 80-bit on the x87 stack (FMUL dword
        // slots, FSUBP/FADDP, ONE FSTP to the float slot). Per-operation FLOAT
        // rounding gave a localRayZ off by ulps -> rz crossed the K5 gate -> the
        // axial row adjustment flipped. Mirror the rounding: long double intermediates,
        // one (float) store.
        float fCos = FastMath_Cos(fort->heading);                  // 0x004a45f7..0x004a460a -> FSTP [ESP+0x14] 0x004a4627
        float fSin = FastMath_Cos(fort->heading - g_fPi_53cf90 * g_fHalf_53cf9c); // 0x004a460f..2c (FLD pi; FMUL 0.5; FLD h; FSUBP h-pi/2; FSTP arg) + CALL 0x004a462f; FSTP [ESP+0x18] 0x004a4649

        // dx/dz are NEVER rounded to float here: 0x004a4634..41 keeps them as 80-bit
        // ST values and the FMUL dword c1/c2 slots operates on those (unlike Pick
        // 0x004a4c00, which spills dx/dz to the float slots [ESP+0x30/0x34] first).
        // A float dx loses bits when |rayGround| >> |pos| (the low ulps matter for
        // the K5/edge boundary in HexGrid below).
        long double dx = (long double)fort->rayGroundX - fort->posX;   // 0x004a4637..39
        long double dz = (long double)fort->rayGroundZ - fort->posZ;   // 0x004a4634..41
        fort->localRayX = (float)(dx * (long double)fCos - dz * (long double)fSin);   // 0x004a4655..63
        fort->localRayZ = (float)(dz * (long double)fCos + dx * (long double)fSin);   // 0x004a4666..87 (dz*c1 via FMUL [0x14] first, dx*c2, FADDP; sum commutes)
        fort->localRayY = fort->rayGroundY - fort->posY;           // 0x004a468a..93 (single FSTP of an exact difference)

        HexGrid_LocalPosToAxialHex(&fort->localRayX, &fort->axialHexCol);   // 0x004a4696

        int32_t hit = CFortress_PickHexAndComponentAtWorldPos(
            fort, &fort->rayGroundX, &g_pHoveredComponent);        // 0x004a469b..a3
        fort->pickResult134 = hit;                                // 0x004a46aa
        if (hit != 0) {
            fort->pickLocalX = fort->localRayX;                   // 0x004a46b2..d2
            fort->pickLocalY = fort->localRayY;
            fort->pickLocalZ = fort->localRayZ;
            fort->pickHexCol = fort->axialHexCol;                 // 0x004a46ca..d8
            fort->pickHexRow = fort->axialHexRow;
            return;                                               // 0x004a46de..e5
        }

        CFortress *other = g_pEntityListHead_574c80;                        // 0x004a46e6
        while (other != 0) {
            if (other != CameraViewedFortress()) {                // 0x004a46f0: slot re-read
                hit = CFortress_PickHexAndComponentAtWorldPos(
                    other, &fort->rayGroundX, &g_pHoveredComponent); // 0x004a46fa..02
                fort->pickResult134 = hit;                        // 0x004a4709
                if (hit != 0) {
                    fort->hoverFortress = other;                  // 0x004a476d
                    // Same 80-bit model as the self-fort rotation above. SLOT ORDER
                    // FLIPS in this block: cO -> [ESP+0x18] (FSTP 0x004a479d) and
                    // sO -> [ESP+0x14] (FSTP 0x004a47bf); second cos arg again
                    // (heading - pi/2), 0x004a4799 FSUBP.
                    float cO = FastMath_Cos(other->heading);      // 0x004a4773..80
                    float sO = FastMath_Cos(other->heading - g_fPi_53cf90 * g_fHalf_53cf9c); // 0x004a4785..a5
                    long double odx = (long double)fort->rayGroundX - other->posX; // 0x004a47ad..af (kept 80-bit like the fort leg; FSTP 0x004a47bf stores the SECOND COS to [ESP+0x14], not odx)
                    long double odz = (long double)fort->rayGroundZ - other->posZ; // 0x004a47aa..b7
                    fort->pickLocalX = (float)(odx * (long double)cO - odz * (long double)sO); // 0x004a47cb..d7 (FMUL [0x18]=cO on odx first)
                    fort->pickLocalZ = (float)(odz * (long double)cO + odx * (long double)sO); // 0x004a47da..fb (FMUL [0x18]=cO on odz, FMUL [0x14]=sO on odx, FADDP)
                    fort->pickLocalY = fort->rayGroundY - other->posY; // 0x004a47fe..807
                    HexGrid_LocalPosToAxialHex(&fort->pickLocalX, &fort->pickHexCol);
                    return;                                       // 0x004a480f..16
                }
            }
            other = other->next;                                  // 0x004a4711
        }

        fort->pickResult134 = (hasHover == 0) ? 1 : 0;            // 0x004a4717..0x004a4722 SETZ
        g_pHoveredComponent = 0;                                  // 0x004a4728
        fort->pickLocalX = fort->localRayX;                       // 0x004a4732..47
        fort->pickLocalY = fort->localRayY;
        fort->pickLocalZ = fort->localRayZ;
        fort->pickHexCol = fort->axialHexCol;                     // 0x004a474a..5f
        fort->pickHexRow = fort->axialHexRow;
        return;                                                   // 0x004a4765..6c
    }

    n = fort->componentCount;                                     // 0x004a4817 tail
    for (int32_t i = 0; i < n; i++) {
        CFortressComponent *comp = (i < fort->componentCount) ? fort->components3d90[i] : 0;
        (void)CFortress_CheckComponentWeaponRangeRingHover(fort, comp); // EDI acc. unused
    }
    g_pHoveredComponent = 0;                                      // 0x004a4857
    fort->pickResult134 = 0;                                      // 0x004a485c
}
RE_REPLACE_SIG(0x004a4570, Explore_UpdateWorldRayPickAndHoverState, "explore", "83ec0ca180");

// ---------------------------------------------------------------------------
// x87 .rdata constants for the range/pick math (bytes read with Ghidra
// read_memory 0x0053cf90 in session 128): [0x0053cfb4] = 2.0f (ring band width),
// [0x0053cfb8] = -2.0f, [0x0053cfbc] = 3.14f (omnidirectional-arc threshold),
// [0x0053cfc0] = 0.2f, [0x0053cfc4] = -0.2f (arc-test slack), [0x0053cfd0] =
// double 0.0, [0x0053cf98] = 2.51f, [0x0053cfc8] = 32.0f.


// 0x004443d0 CFortressComponent_GetEffectiveMaxRange (size 38): thiscall ECX = comp,
// RET 0 (no stack args, no ADD ESP at the callers). Body per fn.py/Ghidra output,
// session 128: returns comp->maxRange5b8, times 1.2 when the OWNING fortress'
// flags2e0 (+0x2e0) has bit 0x100000 (the long-range ammo flag, component.h).
#define CFortressComponent_GetEffectiveMaxRange \
    RE_FUNC(long double (__attribute__((thiscall)) *)(CFortressComponent *), 0x004443d0)

// 0x004a4870: __thiscall(ECX = CFortress *self, stack arg CFortressComponent *comp at
// [ESP+0x30] after the prologue), RET 0x4, size 908. Weapon range-ring hover test for
// one component; sets/clears comp->stateFlags bit 0x08 and returns "hover handled".
// asm-checked session 128 (decomp/strat_all.asm 004a4870..004a4bf9):
// - 0x004a487d..96: stateFlags &= ~0x08; (comp+0x438 & 0x02) == 0 -> RET 0 (EBP=0).
// - 0x004a489c..ac: [0x005b9cd0] == 0 AND (comp+0x15c & 3) == 0 -> RET 0.
// - 0x004a48b2..c1: [0x005bde80]->+0 (viewed fortress) +0x138 == 0 -> RET 0.
// - 0x004a48c7..ff: min = comp[0x5b4] * def[0xe0] (FSTP [ESP+0x34]);
//   max = 0x004443d0(comp) * def[0xe0] (FSTP [ESP+0x10] after the rayY FCOMP).
// - 0x004a48f3..05: FLD [viewed+0xf8]; FCOMP [0x0053cfa8] (=0.0): rayY == 0 path
//   (0x004a490a): byte def[0x225] == 0 -> RET 0 (XOR EAX at 0x4bde); else both doubled
//   (two FADD ST0,ST0, 0x004a4918..2c). rayY != 0 falls to 0x004a4930.
// - 0x004a4930..98: s1 = FastMath_Cos(heading - [0x53cf90]*[0x53cf9c]) - the FSUBP at
//   0x004a4944 computes heading - pi/2 (cos even, same value as pi/2 - heading but this
//   mirrors the asm); c1 = Cos(heading); compWx = comp[0]*c1 + comp[8]*s1 + [EDI+0x1fc].
//   0x004a4990..a8 RECOMPUTES the same two cos values (s2, c2);
//   compWz = comp[8]*c2 - comp[0]*s2 + [EDI+0x200] (FSUBP ST2,ST0 at 0x004a49cc does
//   the minus). dx = [EDI+0xf4] - compWx (0x004a49ce), dz = [EDI+0xfc] - compWz
//   (0x004a49de FSUB [ESP+0x2c] slot E-0x4); slots [ESP+0x20]/[ESP+0x1c] get dx/dz (FST 0x004a49e4/ea).
// - 0x004a49fc..0x004a4a16: distSq = dx*dx + dz*dz (float slots), max2 = max*max
//   (FMUL [ESP+0x10]... note [ESP+0x10] reloaded after holding maxRange, then DIST is
//   FST'd there at 0x004a4a12), FCOMPP + TEST AH,0x1: distSq >= max2 -> RET 1 (EBP=1,
//   0x004a4a1f) - STRICTER than the reply's ">"; equality falls through.
// - 0x004a4a30..4d: (min-2.0)^2 vs dist (FLD [0x34]; FSUB [0x0053cfb4]=2.0): dist <= that
//   -> RET 0 (0x004a4bf0, EBP still 0).
// - 0x004a4a53..6b: EBP = 1 BEFORE FCOMPP; dist <= min*min -> RET 1 (no flag - the ring
//   inner edge); dist > min^2 falls to the arc test.
// - 0x004a4a71..7b: PUSH [ESP+0x1c]=dz then [ESP+0x20]=dx, CALL 0x004ad920 (FastMath_Atan2,
//   stdcall RET 8: last-pushed = first arg) -> angle = Atan2(dx, dz) (reply had dz,dx;
//   audit had it right).
// - 0x004a4a80..c9: rel = comp[0x5c4] + def[0x1bc] + def[0xdc] + heading (FSTP [ESP+0x34],
//   angle FSTP'd to [ESP+0x20]); twoPi = [0x53cf90]+[0x53cf90] (FADD ST0,ST0); loop
//   0x004a4ac1 while !(rel < twoPi): rel -= twoPi (i.e. while rel >= twoPi).
// - 0x004a4ad0..f3: diff = angle - rel (FSUBR [ESP+0x20]); if diff > pi: diff -= twoPi
//   (0x004a4ae1); if diff < -pi: diff -= pi * [0x0053cfb8] (= -2pi) (0x004a4afc..f3).
// - 0x004a4b0a..1b: def[0x1d8] >= [0x0053cfbc] (3.14) -> JZ 0x004a4bbd: stateFlags |= 8,
//   RET 1.
// - 0x004a4b21..5e: def[0x1c8] <= 0.0 -> maxA = arc + def[0x1d0], minA = def[0x1c8] - arc
//   (FSUBR); else maxA = arc + def[0x1c8], minA = def[0x1d0] - arc. (Reply/Ghidra branch
//   semantics; the audit pairing is what the FADD/FSUBR sites show.)
// - 0x004a4b5e..a1: diff < minA - [0x0053cfc0](0.2) -> RET EBP=1 (0x004a4bea tail);
//   diff >= maxA - [0x0053cfc4](-0.2, i.e. maxA + 0.2) -> RET 1; EBP=1 at 0x004a4b88:
//   inner diff < minA -> RET 1; diff > maxA -> RET 1 (JZ 0x004a4bf0 when diff <= maxA is
//   NOT taken... 0x004a4b9f TEST AH,0x41 JZ -> diff <= maxA goes to flag). Net: flag set
//   only when minA <= diff <= maxA -> 0x004a4ba3: stateFlags |= 8; RET 1.
// - 0x004a4bf0 tail: RET EBP (1 on all fall-through paths).
// Differences to the reply STEP 3 body: it used dist > max^2 (strict) and a
// "maxRange - 2.0" band with flag set - the asm has the -2.0 band on the MIN side only
// and returns 1 (no flag) outside; it never recomputed the second cos pair; and its
// angle checks returned 0 on failure. This body mirrors the asm sites above.
// M140i-4 session 493 (x87expr 0x004a4870, 1998=13 round trips vs rebuilt 7): the only
// values rounded through FLOAT slots and read back are minR (48dd FSTP, FLD 4a30/4a34/
// 4928), maxR (48ff FSTP, FMUL/FLD 4a0c/4a59), compWx/compWz (4991/49d8 FSTP), dxF/dzF
// (49e4/49ea + FST dup 49f0/49f6, FMUL/push back), distSq (4a12 FSTP, FLD 4a35/4a59 -
// but the 4a16 max-gate compares the UNROUNDED 80-bit dx80*dxF + dz80*dzF), angle
// (4aa4 FSTP) and twoPi (4ab2 FSTP). rel, diff, minA/maxA and the products/sums between
// the FSTPs stay 80-bit registers (no FSTP between 4ab6..4b98) -> long double in C.
// ---------------------------------------------------------------------------
int32_t __attribute__((thiscall)) CFortress_CheckComponentWeaponRangeRingHover(
    CFortress *self, CFortressComponent *comp)
{
    comp->stateFlags &= ~0x08u;                            // 0x004a487d..88
    if ((comp->stateFlags & 0x02u) == 0)                   // 0x004a488e..96
        return 0;
    if (g_bShowRangeRings_5b9cd0 == 0 && (comp->selectionFlags & 0x03u) == 0)
        return 0;                                          // 0x004a489c..ac
    CFortress *act = g_pCameraController_5bde80->targetFortress;     // 0x004a48b2..b7
    if (act->rayHitValid138 == 0)                          // 0x004a48b9..c1
        return 0;

    CComponentDef *def = comp->def;                        // 0x004a48c7
    volatile float minR = comp->minRange5b4 * def->rangeScale_e0;   // 0x004a48cf..dd FSTP [ESP+0x34], FLD back 0x004a4920
    volatile float maxR = (float)(CFortressComponent_GetEffectiveMaxRange(comp) * (long double)def->rangeScale_e0); // 0x004a48e1..ff FSTP [ESP+0x10] (unrounded 80-bit 0x004443d0 return * scale, ONE rounding)
    if (act->rayGroundY == 0.0f) {                         // 0x004a48f3..05
        if (def->arcGroundFlag225 == 0)                    // 0x004a490a..12
            return 0;
        minR += minR;                                      // 0x004a4918..2c (slot reload, FADD ST0,ST0, FSTP: exact double)
        maxR += maxR;                                      // 0x004a492c
    }

    // x87expr 4991: (cos2ret * [ESI]) + (slot s1 * [ESI+8]) + posX - raw dword loads,
    // the s1/cos returns exact table floats, sum 80-bit, ONE rounding at the FSTP.
    volatile float s1 = FastMath_Cos(self->heading - g_fPi_53cf90 * g_fHalf_53cf9c); // 0x004a4930..4a (arg rounded at the 4947 FSTP slot; FSTP return 4955)
    volatile float c1 = FastMath_Cos(self->heading);       // 0x004a4959..5a
    volatile float compWx = (float)((long double)comp->localPos.x * c1
                                    + (long double)comp->localPos.z * s1
                                    + (long double)self->posX); // chain 0x004a495f..0x004a4991: FSTP at
                                                                // 0x004a4991 -> slot E-0xc ([ESP+0x28],
                                                                // the 0x004a4990 PUSH ECX in flight)
    volatile float s2 = FastMath_Cos(self->heading - g_fPi_53cf90 * g_fHalf_53cf9c); // 0x004a4990..98 (4995 arg FSTP)
    volatile float c2 = FastMath_Cos(self->heading);       // 0x004a49a7..a8
    volatile float compWz = (float)((long double)comp->localPos.z * c2
                                    + (long double)self->posZ
                                    - (long double)comp->localPos.x * s2); // 0x004a49ad..d8 FSTP slot [ESP+0x2c] (x87expr 49d8 order)

    // EDI = self here (MOV EDI,ECX at 0x004a487b, never reassigned up to these loads -
    // asm read 0x004a4874..0x004a49de this session): the ray coords come from FLD dword
    // [EDI+0xf4]/[EDI+0xfc] = SELF's ray state, NOT the camera fortress (act, whose
    // +0x138/+0xf8 gate the early returns). The old act-> read was the reply's mistake (A961f).
    // x87expr 49e4..49f6: dx80/dz80 stay 80-bit registers, their FLOAT slot copies
    // (FSTP + FST duplicate) are what the FMULs and the Atan2 PUSHes read back.
    const long double dx = (long double)self->rayGroundX - compWx;  // 0x004a49be..ce
    volatile float dxF = (float)dx;                        // 0x004a49e4 FSTP + 0x004a49f0 FST dup
    const long double dz = (long double)self->rayGroundZ - compWz;  // 0x004a49c4..0x004a49de
    volatile float dzF = (float)dz;                        // 0x004a49ea + 0x004a49f6
    // x87expr 4a12/4a16: dist = dx80*slot(dxF) + dz80*slot(dzF); the max-gate compares the
    // UNROUNDED 80-bit chain against (maxRf*maxRf), and only the FSTP'd float distSq is
    // re-read (FLD 0x004a4a35/4a59) for the two min gates (whose (minRf-2)^2 / minRf^2
    // products also stay 80-bit).
    const long double dist = dx * (long double)dxF + dz * (long double)dzF; // 0x004a49e2..0x004a4a16
    volatile float distSq = (float)dist;                   // 0x004a4a12 FSTP [ESP+0x10]

    if (dist >= (long double)maxR * maxR)                  // 0x004a4a16..2d (TEST AH,0x1)
        return 1;
    if ((long double)distSq <= ((long double)minR - g_fRange2_53cfb4)
                             * ((long double)minR - g_fRange2_53cfb4))
        return 0;                                          // 0x004a4a30..4d
    if ((long double)distSq <= (long double)minR * minR)   // 0x004a4a53..6b (EBP=1 pre-set)
        return 1;

    volatile float angle = FastMath_Atan2(dxF, dzF);       // 0x004a4a71..7b (PUSH FLOAT slots
                                                           // dzF,dxF) -> 0x004ad920; FSTP 4aa4
                                                           // rounds the 80-bit return, the
                                                           // 4ad0 FSUBR re-reads the slot
    long double rel = (long double)comp->placementAngle + def->aimParam1bc
                    + def->angleOffset + self->heading;    // 0x004a4a80..ab: raw FLDs, 80-bit
                                                           // sum, NO float slot (x87expr 4ab6
                                                           // shows the sum itself in the compare)
    volatile float twoPi = g_fPi_53cf90 + g_fPi_53cf90;    // 0x004a4a92..98 FADD ST0,ST0 (exact),
                                                           // FSTP 4ab2; every later use reads the
                                                           // FLOAT slot back (4ac5/4ae1/4b68...)
    while (rel >= (long double)twoPi)                      // 0x004a4ab6..ce
        rel -= (long double)twoPi;
    long double diff = (long double)angle - rel;           // 0x004a4ad0 FSUBR slot(angleF) - reg(rel)
    if (diff > g_fPi_53cf90)                               // 0x004a4ad4..e1
        diff -= (long double)twoPi;
    if (diff < -g_fPi_53cf90)                              // 0x004a4ae5..f3
        diff -= (long double)g_fPi_53cf90 * g_fNeg2_53cfb8; // 80-bit product (x87expr 4b68:
                                                           // g_0053cf90 * g_0053cfb8, unrounded)

    if (def->arcRange1d8 >= g_fArc3p14_53cfbc) {           // 0x004a4b0a..1b
        comp->stateFlags |= 0x08u;                         // 0x004a4bbd..cb
        return 1;
    }
    // x87expr 4b68..4b98: the minA/maxA sums/differences and the +-0.2 slack subtractions
    // are never stored through a float slot before the compare (no FSTP in the range) ->
    // keep diff/minA/maxA long double (diff itself already is, see above).
    long double minA, maxA;
    if (def->arcMin1c8 <= 0.0f) {                          // 0x004a4b21..3b (TEST AH,0x41)
        maxA = (long double)def->arcRange1d8 + def->arcMax1d0; // 0x004a4b40
        minA = (long double)def->arcMin1c8 - def->arcRange1d8; // 0x004a4b48 FSUBR
    } else {
        maxA = (long double)def->arcRange1d8 + def->arcMin1c8; // 0x004a4b50
        minA = (long double)def->arcMax1d0 - def->arcRange1d8; // 0x004a4b58 FSUBR
    }
    if (diff < minA - g_fSlack_53cfc0)                     // 0x004a4b5e..6f
        return 1;
    if (diff > maxA - g_fSlackNeg_53cfc4)                  // 0x004a4b71..82 (maxA + 0.2)
        return 1;
    if (diff < minA)                                       // 0x004a4b84..94 (EBP=1 at 0x4b88)
        return 1;
    if (diff <= maxA) {                                    // 0x004a4b96..9f
        comp->stateFlags |= 0x08u;                         // 0x004a4ba3..ab
        return 1;
    }
    return 1;                                              // 0x004a4bf0 tail (EBP=1)
}
RE_REPLACE_SIG(0x004a4870, CFortress_CheckComponentWeaponRangeRingHover, "explore", "83ec205355");

// .data hex-grid constant (float, 0x005b85d8): axial column width unit, used by the pick
// (0x004a4d3a/0x004a4d42) - value is a .data setting, not in .rdata.

// 0x004a4c00: __thiscall(ECX = CFortress *self -> ESI, stack args worldPos -> [ESP+0x30]
// read at 0x004a4c42, ppOutComp -> EDI at 0x004a4c05), RET 0x8, size 575. Hit-test one
// world point against this fortress' hex grid; stores the hovered component (or 0).
// asm-checked session 128 (decomp/strat_all.asm 004a4c00..004a4e3c):
// - 0x004a4c0b: *ppOutComp = 0.
// - 0x004a4c11..3d: c = FastMath_Cos(heading); s = FastMath_Cos(heading - pi/2) (FSUBP
//   sequence computes heading - [0x53cf90]*[0x53cf9c] again; s rounded via FLD/FSTP slot
//   [ESP+0x34] before use in the products, like the C floats here).
// - 0x004a4c42..b0 (arg1 [ESP+0x30] E+0x4 at 004a4c42; local[3] frame [ESP+0x14] E-0x18 at 004a4c4a) = { dx*c - dz*s, worldPos.y - posY(0x294),
//   dx*s + dz*c } with dx = worldPos.x - posX(0x1fc), dz = worldPos.z - posZ(0x200).
// - 0x004a4cb4: HexGrid_LocalPosToAxialHex(ECX = &local[0], EDX = &pair at [ESP+0x8]).
// - 0x004a4cb9..dd: col=[ESP+0x8], row=[ESP+0xc]; each <0 or >=32 -> RET 0 (0x004a4e35).
// - 0x004a4ce3: idx = col*32 + row.
// - 0x004a4ce8: TEST [ESI + idx*4 + 0x5784], 0x10000 (hexFlags, NOT 0x4784 - the reply put
//   the component grid at 0x2d88 and read 0x5784 here; both grids confirmed at these sites):
//   set -> comp = [ESI + idx*4 + 0x2d88] (0x004a4cf5); *ppOutComp = comp (even when 0);
//   RET 1 (comp == 0) / 2 (SETNZ+INC, 0x004a4cfc..05).
// - 0x004a4d0e: type = [ESI + idx*4 + 0x4784] (hexFlags4784); geo = MOVSX word
//   [type*2 + 0x00546358] (0x004a4d15); (geo & 0x200) == 0 -> RET 0 (TEST DH,0x2 JZ).
// - 0x004a4d26..61: hexBaseX = (float)(row & 1) * [0x005b85d8] + (float)col * 2.51f
//   ([0x0053cf98]) - [0x005b85d8] * 32.0f ([0x0053cfc8]); sub1 = geo & 7; the value is
//   FSTP'd into the (reused) [ESP+0x8] slot.
// - 0x004a4d63..8f: V1X = [sub1*8 + 0x005b11f0] + hexBaseX; V1Z = [sub1*8 + 0x005b11f4];
//   sub2 = (geo >> 3) & 7 (SAR EAX,3 after MOVSX; AND 7); V2X = [sub2*8 + 0x005b11f0] +
//   hexBaseX; V2Z = [sub2*8 + 0x005b11f4].
// - 0x004a4d93..e3: x87 cross products (L = local):
//   T1 = V1raw * (L.y - V1Z) - (L.x - V1X) * V1Z   (V1raw = V1X - hexBaseX, via FSUB
//        [ESP+0x8] at 0x004a4dab)
//   T2 = (hexBaseX - V2X) * L.y - (L.x - hexBaseX) * (-V2Z)  (FCHS 0x004a4dd3, FSUBP
//        ST2,ST0 0x004a4ddf); T2 FSTP [ESP+0x34]; T1 vs double 0.0 FCOMP [0x0053cfd0].
//   NOTE: the vertical test uses local y = height above posY, not local z (reply used .z).
// - 0x004a4def: JZ reads the STALE x86 ZF from TEST DH,0x40 (0x004a4d86) - that is the
//   geo & 0x4000 branch (no flag-setting between, only FNSTSW which does not touch x86
//   flags). 0x4000 CLEAR (0x004a4e09): RET 1 only when T1 <= 0.0 AND T2 <= 0.0
//   (unordered/NaN counts as <=); 0x4000 SET (0x004a4df1): RET 1 unless (T1 > 0 && T2 > 0).
//   RET 0 otherwise (0x004a4e35, XOR EAX).
// ---------------------------------------------------------------------------
int32_t __attribute__((thiscall)) CFortress_PickHexAndComponentAtWorldPos(
    CFortress *self, const float *worldPos, CFortressComponent **ppOutComp)
{
    *ppOutComp = 0;                                        // 0x004a4c0b

    // M140i-4 session 493 (x87_spill_check 1998=9, rebuilt=4): the FSTP/FST slots that
    // this function reads back (x87expr 0x004a4c00: 4c35 cos, 4c6b sin, 4c75 dx, 4c81 dz,
    // 4ca6/4cac/4cb0 the locals, 4d6b hexBaseX, 4da1 v1x, 4de3 t2) get volatile float
    // slots / single-round long double chains, so GCC cannot keep a pre-store 80-bit copy.
    // FastMath_Cos returns exact float32 table values, so the 4c35/4c6b roundings are
    // no-ops on the value; x87expr 4ca6 does show local[0] uses the UNROUNDED 80-bit
    // 2nd-Cos return (ret_004a4c3d * slot[E+0x8] = S*dz) while 4cac uses the reloaded
    // float (sF*dx + cF*dz) - equal here because S is an exact float.
    volatile float c = FastMath_Cos(self->heading);        // 0x004a4c11..35 FSTP [ESP+0x34], FLD back 0x004a4c61/65
    volatile float s = FastMath_Cos(self->heading
                             - g_fPi_53cf90 * g_fHalf_53cf9c); // 0x004a4c1d..3d (arg rounded at the
                                                           // 0x004a4c3a FSTP slot), FST 0x004a4c6b, FLD back 0x004a4c6f

    volatile float dx = worldPos[0] - self->posX;          // 0x004a4c75 FSTP [ESP+0x30], FMUL back 0x004a4c7b/4c9c
    volatile float dz = worldPos[2] - self->posZ;          // 0x004a4c81 FSTP [ESP+0x34], FMUL back 0x004a4c85/8e
    float local[3];                                        // [ESP+0x14] {x, y, z}
    // T17a session 235 (Pick self-test case 83): the FMUL/FADDP/FSUBP chain keeps
    // products in 80-bit (0x004a4c7b..a2: FMUL dword [ESP+0x30]/[ESP+0x34], FSUBP
    // ST2,ST0 / FADDP), the FLOAT slots 0x30/0x34 only hold cos/sin (and spilled
    // dx/dz round-trips); the sum/difference is rounded ONCE on the FSTP to the
    // local slot. C float-per-operation rounding off-by-ulps flipped the HexGrid
    // row adjustment below.
    local[0] = (float)((long double)dx * (long double)c - (long double)dz * (long double)s); // 0x004a4c61..a6
    local[1] = worldPos[1] - self->posY;                   // 0x004a4c89..94 (exact difference, one store)
    local[2] = (float)((long double)dx * (long double)s + (long double)dz * (long double)c); // 0x004a4c9a..a4 (FADDP commutes)

    int32_t hexOut[2];                                     // [ESP+0x8]: col, row
    HexGrid_LocalPosToAxialHex(local, hexOut);             // 0x004a4cb4 (fastcall ECX/EDX)
    int32_t col = hexOut[0], row = hexOut[1];
    if (col < 0 || col >= 32 || row < 0 || row >= 32)      // 0x004a4cb9..dd
        return 0;
    // 0x004a4ce3: SHL col,5 + ADD row = linear cell index; hexFlags[h][j] is
    // [h*32 + j] dwords after 0x5784, so hexFlags[col][row] addresses exactly that.
    if (self->hexFlags[col][row] & 0x10000u) {             // 0x004a4ce8 ([ESI+idx*4+0x5784])
        CFortressComponent *comp =
            (CFortressComponent *)(uintptr_t)self->hexGrid[col][row]; // 0x004a4cf5
        *ppOutComp = comp;                                 // 0x004a4d03 (stores 0 too)
        return comp != 0 ? 2 : 1;                          // 0x004a4cfc..05 SETNZ + INC
    }

    int32_t type = self->hexFlags4784[col][row];           // 0x004a4d0e ([ESI+idx*4+0x4784])
    int16_t geo = RE_GLOBAL(const int16_t, 0x00546358 + (uintptr_t)type * 2); // 0x004a4d15 MOVSX
    if ((geo & 0x200) == 0)                                // 0x004a4d1d (TEST DH,0x2)
        return 0;

    int32_t sub1 = geo & 7;                                // 0x004a4d2f
    const long double g = g_fHexColConst_5b85d8;
    // x87expr 0x004a4d6b: FILD pair, 80-bit FMUL/FADDP/FSUBP chain, ONE rounding at the
    // FSTP into the reused [ESP+8] slot, read back by FADD/FSUB [ESP+8] at
    // 0x004a4d71/8f/ab/bd/dd -> volatile float (per-op float rounding off-by-ulps is a
    // real risk here: the products are not exact once (row&1)*g + col*2.51 is added).
    volatile float hexBaseX = (float)((long double)(row & 1) * g
                                      + (long double)col * (long double)g_f2p51_53cf98
                                      - g * (long double)g_f32_53cfc8);
                                                           // 0x004a4d32..6b
    const long double v1xRaw = RE_GLOBAL(const float, 0x005b11f0 + (uintptr_t)sub1 * 8); // 0x004a4d63 FLD
    const float v1z  = RE_GLOBAL(const float, 0x005b11f4 + (uintptr_t)sub1 * 8);   // 0x004a4d75
    const long double v1xReg = v1xRaw + (long double)hexBaseX; // 0x004a4d63..71 FADD [ESP+8], stays 80-bit
    volatile float v1x = (float)v1xReg;                    // 0x004a4da1 FST [ESP+0x20], FSUB back 0x004a4db3
    int32_t sub2 = (geo >> 3) & 7;                         // 0x004a4d7b..83 (SAR/AND)
    const long double v2xRaw = RE_GLOBAL(const float, 0x005b11f0 + (uintptr_t)sub2 * 8); // 0x004a4d89
    const float v2z  = RE_GLOBAL(const float, 0x005b11f4 + (uintptr_t)sub2 * 8);   // 0x004a4dcd
    const long double v2xReg = v2xRaw + (long double)hexBaseX; // 0x004a4d8f FADD, NEVER stored as float

    // x87expr 0x004a4de7 (FCOMP qword [0x0053cfd0] = double 0.0): ((v1xRaw+hbx) - hbx) *
    // (local1 - v1z) - (local0 - float(v1xReg)) * v1z - stays 80-bit, NO float rounding
    // before the compare (the old per-op float form rounded up to 4 times here).
    const long double t1 = (v1xReg - (long double)hexBaseX) * ((long double)local[1] - (long double)v1z)
                         - ((long double)local[0] - (long double)v1x) * (long double)v1z;
    // x87expr 0x004a4de3: (hbx - (v2xRaw+hbx)) * local1 - (-v2z) * (local0 - hbx), 80-bit
    // chain, ONE FSTP rounding, slot [ESP+0x34] reloaded by FLD at 0x004a4df6/4e0e/4e12
    // before every FCOMP -> volatile float.
    volatile float t2 = (float)(((long double)hexBaseX - v2xReg) * (long double)local[1]
                                - (-(long double)v2z) * ((long double)local[0] - (long double)hexBaseX));

    // C0|C3 (AH&0x41) = "not > 0 or unordered" -> the hit path; write !(t > 0) so a NaN
    // takes the branch the original's JNZ takes (the old `t <= 0.0f` skipped NaN).
    if ((geo & 0x4000) == 0) {                             // 0x004a4def (stale ZF of TEST DH,0x40)
        if (t1 > 0.0L) return 0;                           // 0x004a4e0c JZ -> 0 (0x004a4e24)
        if (t2 > 0.0f) return 0;                           // 0x004a4e1d JZ -> 0
        return 1;                                          // 0x004a4e1f
    }
    if (!(t1 > 0.0L) || !(t2 > 0.0f))                      // 0x004a4df1..05 / 4e09..1d (C0|C3 -> JNZ hit)
        return 1;
    return 0;
}
RE_REPLACE_SIG(0x004a4c00, CFortress_PickHexAndComponentAtWorldPos, "explore", "83ec245657");

// ---------------------------------------------------------------------------
// Globals touched by Explore_UpdatePlayerInputAndCursor (all sites in the listing
// below; session 128). The tooltip clock reads the .data CGameClock instance whose
// identity was fixed in session 127 (pausedFlag38/pausedMs3c/epoch40 = 0x005bd960/
// 0x005bd964/0x005bd968 -> base 0x005bd928).

// Deferred callees (later I36 chunks / other lanes), conventions re-shown by THIS
// function's call sites (no ADD ESP after any of them):
//   0x004e48e0 CInputMapper_IsKeyDown - ALREADY REBUILT in input.cpp:547 (RE_REPLACE_SIG
//     at 0x004e48e0): __fastcall(CL = vk, EDX = 1), EAX = state; menu.cpp:417 keeps the
//     same RE_FUNC macro (the patched VA runs whichever build is installed) - same here.
//   0x004a5d00 Explore_HandleMouseClickAction: ONE arg in ECX = &event
//     (LEA ECX,[ESP+4] at 0x004a5063/6c/aa/e9/122/156), no stack args, no ADD ESP at
//     any call site -> RET 0; dispatches on the cursor-context action type from
//     0x004a5180 (Ghidra reads the event type/x/y through "in_ECX" at +0/+2/+4);
//     REBUILT in this file (I36 chunk 9); forward declaration below.
//   0x004a5180 Explore_DetermineCursorContextAndActionType: ECX = [0x005b7874],
//     EDX = [0x005b7878] (0x004a4f07..19), EAX = action type, RET 0 - REBUILT
//     in this file (I36 chunk 8); the 0x004a4f19 call site calls the C version.
//   0x004a65b0 Explore_RenderCursorOrPlacementPreview: ECX = action type (MOV ECX,ESI
//     0x004a4f4f/0x004a4f75/0x004a4fde), RET 0 - REBUILT in this file (I36 chunk 10);
//     forward declaration below.
//   0x0046ecc0 Cursor_SetActiveCursor: thiscall ECX = cursor index (1 at 0x004a4fec),
//     RET 0 (body not reversed yet - name from reply M050).
//   0x004e1940 FM_PopEvent: ECX = the manager object ITSELF at 0x005b9cdc (MOV ECX,
//     0x005b9cdc immediate, 0x004a500f/0x004a5024 - not a pointer load), stack args
//     (out event buffer, filter 0x77), RET 8, EAX = 1 while events remain
//     (canonical name per tools/selftest st_fastmouse.cpp:279).
#define CInputMapper_IsKeyDown   RE_FUNC(uint32_t (__attribute__((fastcall)) *)(uint8_t, int), 0x004e48e0)
// 0x004a5040 is rebuilt in this file (further down); the 0x004a4efc call site calls the
// C version.
void __cdecl Explore_ProcessMouseQueueEvents(void);
// input.cpp rebuilt key-state getters (RE_REPLACE_SIG at those VAs, already installed):
// __fastcall(uint8_t key in CL, int bUseRemap in EDX), RET 0, AL result
// (input.cpp:478/514; call sites 0x004a508d/0x004a5100 = MOV EDX,1 + MOV CL,1 or 2).
#define CInputMapper_WasKeyPressed  RE_FUNC(uint32_t (__attribute__((fastcall)) *)(uint8_t, int), 0x004e4780)
#define CInputMapper_WasKeyReleased RE_FUNC(uint32_t (__attribute__((fastcall)) *)(uint8_t, int), 0x004e4830)
// 0x004a5d00 is rebuilt at the bottom of this file (I36 chunk 9); forward
// declaration for the six call sites in Explore_ProcessMouseQueueEvents
// (fastcall ECX = &event, RET 0).
struct MouseEvent;
void __attribute__((fastcall)) Explore_HandleMouseClickAction(const MouseEvent *pEvent);
// Net/replay demo gate (nonzero = recorded-demo playback): canonical name from
// input.h:125; the M050 reply called the same global g_bDemoPlaybackActive.
// 0x004a5180 is rebuilt at the bottom of this file (I36 chunk 8); forward
// declaration for the call made by Explore_UpdatePlayerInputAndCursor (0x004a4f13).
int32_t __attribute__((fastcall)) Explore_DetermineCursorContextAndActionType(int32_t mouseX, int32_t mouseY);
// 0x004a65b0 is rebuilt at the bottom of this file (I36 chunk 10); forward declaration
// for the three call sites in Explore_UpdatePlayerInputAndCursor (fastcall ECX =
// actionType, RET 0).
void __attribute__((fastcall)) Explore_RenderCursorOrPlacementPreview(int32_t actionType);
#define Cursor_SetActiveCursor   RE_FUNC(void (__attribute__((thiscall)) *)(int32_t), 0x0046ecc0)
#define FM_PopEvent              RE_FUNC(int32_t (__attribute__((thiscall)) *)(void *, void *, int), 0x004e1940)

// 0x004a4e40: __cdecl, RET 0, size 505. Per-frame player-input / cursor / tooltip update
// for the viewed fortress (asm-checked session 128, decomp/strat_all.asm 004a4e40..004a5038):
// - 0x004a4e40..5d: fort = [0x005bde80]->+0x00; NO null check on the camera slot itself;
//   fort == 0 or (fort->[0x14] & 0x8000) == 0 (TEST CH,0x80) jump to the cursor drain
//   tail at 0x004a4fec.
// - 0x004a4e63..b8: recount weapons: [fort+0x1c08] = [fort+0x1c0c] = 0; ESI = component-
//   Count (0x3d8c) cached for the loop trip (0x004a4eb6), but the slot guard RE-READS
//   [fort+0x3d8c] per iteration (0x004a4e7b: JGE -> NULL slot, same quirk as 0x004a4570).
//   comp->[0x19c] != 0 -> weaponCount++, comp->[0x198] != 0 -> powered++.
// - 0x004a4eba..f7: IsKeyDown(0x10/0x11/0x12, 1) results ANDed to 0xff and stored as
//   DWORDS to 0x005b7e38/0x005b7830/0x005b7e54 (reply wrote 1-byte globals; the audit's
//   dword fix matches the MOV [imm32],EAX sites).
// - 0x004a4efc: mouse queue events processed (0x004a5040). 0x004a4f01..0d: prev = active
//   node. 0x004a4f13..27: actionType = 0x004a5180([0x005b7874], [0x005b7878]); stored to
//   [0x005b7838].
// - active node == 0 -> render(actionType) (0x004a4fde) and RET.
// - prev != active (0x004a4f33): tooltip start = clock paused? [0x005bd964] :
//   timeGetTime([0x006007b0]) - [0x005bd968] (0x004a4f3b..77); tooltipActive = 0;
//   render; RET.
// - prev == active (0x004a4f88): tooltipActive != 0 -> render; RET. Else curMs (same
//   clock expression 0x004a4f90..a5) minus [0x005b6ee4]; unsigned CMP 0x3e8 JBE skips;
//   else tooltipActive = 1, [0x005b6efc] = 0, tooltip mouse xy = [0x005b7874]/[0x005b7878]
//   (0x004a4fb8..d8). Then render; RET.
// - tail (0x004a4fec): Cursor_SetActiveCursor(1); if camera->+0 != 0: [fort+0x138] = 0
//   (rayHitValid138); then DRAIN the mouse queue: while FM_PopEvent(0x005b9cdc, buf, 0x77)
//   (0x004a5008..0x004a5030; the buffer contents are never read). NOTE: the original put
//   that buffer at [ESP+0xc], aliasing its own saved EBX slot (SUB ESP,8 before the three
//   pushes) - a 1998 stack-layout quirk; here a plain local is used since the data is
//   discarded, so our build does NOT clobber that slot (no game-visible difference: the
//   caller of 0x004a4e40 must not rely on its own EBX surviving, mirroring the original).
// ---------------------------------------------------------------------------
void __cdecl Explore_UpdatePlayerInputAndCursor(void)
{
    CFortress *fort = g_pCameraController_5bde80->targetFortress;   // 0x004a4e40..48
    if (fort != 0 && (fort->flags & 0x8000u) != 0) {      // 0x004a4e4f..5d
        fort->weaponCount1c08 = 0;                        // 0x004a4e63
        fort->poweredWeaponCount1c0c = 0;                 // 0x004a4e69
        int32_t n = fort->componentCount;                 // 0x004a4e6f (ESI loop bound)
        for (int32_t i = 0; i < n; i++) {                 // 0x004a4e77 / 0x004a4eb6
            CFortressComponent *comp =                    // guard re-reads 0x3d8c 0x004a4e7b
                (i < fort->componentCount) ? fort->components3d90[i] : 0;
            if (comp->weapon19c != 0) {                   // 0x004a4e90
                fort->weaponCount1c08++;                  // 0x004a4e98..9f
                if (comp->powered198 != 0)
                    fort->poweredWeaponCount1c0c++;       // 0x004a4eaf
            }
        }

        g_dwKeyShift_5b7e38 = (uint32_t)(CInputMapper_IsKeyDown(0x10, 1) & 0xff); // 0x004a4ebf..d2
        g_dwKeyCtrl_5b7830  = (uint32_t)(CInputMapper_IsKeyDown(0x11, 1) & 0xff); // 0x004a4ed7..e8
        g_dwKeyAlt_5b7e54   = (uint32_t)(CInputMapper_IsKeyDown(0x12, 1) & 0xff); // 0x004a4eed..f7

        Explore_ProcessMouseQueueEvents();                // 0x004a4efc
        g_pPrevUiNode_5b6edc = g_pActiveUiNode_5b6ed8;    // 0x004a4f01..0d
        int32_t actionType = Explore_DetermineCursorContextAndActionType(
            g_CursorX_5b7874, g_CursorY_5b7878);          // 0x004a4f13..19
        g_nCursorAction_5b7838 = actionType;              // 0x004a4f27

        if (g_pActiveUiNode_5b6ed8 == 0) {                // 0x004a4f25..2d
            Explore_RenderCursorOrPlacementPreview(actionType); // 0x004a4fde
            return;
        }
        if (g_pPrevUiNode_5b6edc != g_pActiveUiNode_5b6ed8) { // 0x004a4f33..39
            g_dwTooltipStart_5b6ee4 =
                (g_GameClockObj_5bd928->pausedFlag38 != 0) ? g_GameClockObj_5bd928->pausedMs3c
                                                    : imp_timeGetTime() - g_GameClockObj_5bd928->epoch40;
            g_bTooltipActive_5b6ef8 = 0;                  // 0x004a4f4f
            Explore_RenderCursorOrPlacementPreview(actionType); // 0x004a4f55
            return;
        }
        if (g_bTooltipActive_5b6ef8 == 0) {               // 0x004a4f88..8e
            uint32_t curMs =
                (g_GameClockObj_5bd928->pausedFlag38 != 0) ? g_GameClockObj_5bd928->pausedMs3c
                                                    : imp_timeGetTime() - g_GameClockObj_5bd928->epoch40;
            if (curMs - g_dwTooltipStart_5b6ee4 > 1000u) { // 0x004a4fab..b6 (unsigned JBE 0x3e8)
                g_bTooltipActive_5b6ef8 = 1;              // 0x004a4fc3
                g_bTooltipUnk_5b6efc = 0;                 // 0x004a4fcd
                g_nTooltipMouseX_5b6ee8 = g_CursorX_5b7874; // 0x004a4fd3
                g_nTooltipMouseY_5b6eec = g_CursorY_5b7878; // 0x004a4fd8
            }
        }
        Explore_RenderCursorOrPlacementPreview(actionType); // 0x004a4fde
        return;
    }

    Cursor_SetActiveCursor(1);                            // 0x004a4fec..f1
    if (g_pCameraController_5bde80->targetFortress != 0)            // 0x004a4ff6..00
        g_pCameraController_5bde80->targetFortress->rayHitValid138 = 0; // 0x004a5002

    uint8_t evBuf[8];                                     // scratch; contents never read
    while (FM_PopEvent(((void *)(uintptr_t)&g_pMouseHookMgr_5b9cdc), evBuf, 0x77) != 0) { }
}
RE_REPLACE_SIG(0x004a4e40, Explore_UpdatePlayerInputAndCursor, "explore", "a180de5b00");

// 0x004a5040: __cdecl, RET 0, size 311 (asm-checked session 129, decomp/strat_all.asm
// 004a5040..004a5176). Drains the fastmouse hook queue and dispatches click actions;
// in net/replay mode the hook events are drained but NOT dispatched, and four synthetic
// left/right down/up events (demo cursor position + WasKeyPressed/Released) drive the
// same handler instead.
// - 0x004a5043..50: LEA EAX,[ESP] after PUSH EBX (the 6-byte event lives at [ESP+4]
//   post-push, the SUB ESP,8 slot); FM_PopEvent with ECX = the manager object ITSELF at
//   0x005b9cdc (MOV ECX,0x5b9cdc immediate at 0x004a5047/0x004a5073 - the audit's
//   "&g_pMouseHookManager" fix is wrong: 0x005b9cdc IS the object, as established for
//   the 0x004a500f/0x004a5024 drain in session 128), stack args (&event, 0x77), RET 8.
// - 0x004a5055: EBX = 0 for the whole function: CMP [0x005eeffc],EBX gates dispatch
//   (0x004a505b JNZ skips; 0x004a5081 JZ skips the synthetic block), and MOV [ESP+5],BL
//   writes ev.flags = 0.
// - 0x004a508d..f6: WasKeyPressed(1,1) -> ev = {0x11,0,x,y}; WasKeyReleased(1,1) ->
//   0x004a50c6..: {0x12,...}; WasKeyPressed(2,1) -> 0x004a5100..: {0x21,...};
//   WasKeyReleased(2,1) -> 0x004a5139..: {0x22,...}. Keys 1/2 = left/right mouse
//   (MOV CL,DL / MOV CL,0x2), remap flag 1 (EDX). Cursor read as WORDs
//   (MOV DX,word [0x005b7874] 0x004a509d) though the globals are DWORDs.
// - Every dispatch (0x004a5067/0x004a50c1/0x004a50fb/0x004a5134/0x004a516d) is
//   LEA ECX,[ESP+4]; CALL 0x004a5d00 - one ECX arg, RET 0 (reply's "fastcall" is the
//   same codegen for a single arg).
// - 0x004a5172: POP EBX; ADD ESP,8; RET.
struct MouseEvent {                      // 6 bytes; same layout as fastmouse MouseRec
    uint8_t type;                        // +0x00 (0x11/0x12 = L down/up, 0x21/0x22 = R)
    uint8_t flags;                       // +0x01
    int16_t x;                           // +0x02
    int16_t y;                           // +0x04
};
static_assert(sizeof(MouseEvent) == 6, "MouseEvent layout");

void __cdecl Explore_ProcessMouseQueueEvents(void)
{
    MouseEvent ev;
    while (FM_PopEvent(((void *)(uintptr_t)&g_pMouseHookMgr_5b9cdc), &ev, 0x77) != 0) { // 0x004a5043..50
        if (g_bUseAltInputBuffer == 0)   // 0x004a505b (EBX = 0)
            Explore_HandleMouseClickAction(&ev);   // 0x004a5067, ECX = &ev
    }

    if (g_bUseAltInputBuffer != 0) {     // 0x004a5081
        if (CInputMapper_WasKeyPressed(1, 1) != 0) {   // 0x004a508d
            ev.type = 0x11; ev.flags = 0;             // 0x004a50ae..bd
            ev.x = (int16_t)g_CursorX_5b7874;         // 0x004a509d
            ev.y = (int16_t)g_CursorY_5b7878;         // 0x004a50a4
            Explore_HandleMouseClickAction(&ev);      // 0x004a50c1
        }
        if (CInputMapper_WasKeyReleased(1, 1) != 0) { // 0x004a50c6
            ev.type = 0x12; ev.flags = 0;             // 0x004a50ed..f7
            ev.x = (int16_t)g_CursorX_5b7874;         // 0x004a50d6
            ev.y = (int16_t)g_CursorY_5b7878;         // 0x004a50dd
            Explore_HandleMouseClickAction(&ev);      // 0x004a50fb
        }
        if (CInputMapper_WasKeyPressed(2, 1) != 0) {  // 0x004a5100 (CL = 2)
            ev.type = 0x21; ev.flags = 0;             // 0x004a5126..30
            ev.x = (int16_t)g_CursorX_5b7874;         // 0x004a5117
            ev.y = (int16_t)g_CursorY_5b7878;         // 0x004a5110
            Explore_HandleMouseClickAction(&ev);      // 0x004a5134
        }
        if (CInputMapper_WasKeyReleased(2, 1) != 0) { // 0x004a5139 (CL = 2)
            ev.type = 0x22; ev.flags = 0;             // 0x004a515a..69
            ev.x = (int16_t)g_CursorX_5b7874;         // 0x004a5149
            ev.y = (int16_t)g_CursorY_5b7878;         // 0x004a5150
            Explore_HandleMouseClickAction(&ev);      // 0x004a516d
        }
    }
}
// (the reply's sig "83ec088d442400" is 7 bytes; the hook patch is 5, so it is trimmed
// to the first 5 function bytes)
RE_REPLACE_SIG(0x004a5040, Explore_ProcessMouseQueueEvents, "explore", "83ec088d44");

// ---------------------------------------------------------------------------
// Globals for Explore_DetermineCursorContextAndActionType (I36 chunk 8, session
// 130; every address below was read from decomp/strat_all.asm 004a5180..004a5ceb
// in this session). Canonical names reused where src already has one.

// Callees (all conventions re-shown by THIS function's sites: no ADD ESP after
// any CALL, so every callee pops its own stack args = RET 4/8/0xC/0x10/0x14
// per push count; the UI hit-test out parameter is the immediate PUSH
// 0x5b6ed8 = &g_pActiveUiNode_5b6ed8).
#define CCameraController_UnprojectScreenToHorizontalPlane \
    RE_FUNC(int32_t (__thiscall *)(CCameraController *, int, int, float *, float), 0x004af9c0) // RET 0x10; canonical per digest:715
#define CFortYardScreen_HitTestUIZone \
    RE_FUNC(int32_t (__thiscall *)(void *, int, int), 0x004f8070)   // RET 8; REBUILT in screens.cpp:1687
#define CUiTreeNode_HitTestButtons \
    RE_FUNC(int32_t (__thiscall *)(CUIWindow *, int, int, void **), 0x00480ed0)  // RET 0xC
#define CUiTreeNode_HitTestScrollableTree \
    RE_FUNC(int32_t (__thiscall *)(CUIWindow *, int, int, void **), 0x00480f30)  // RET 0xC (1 = item, 2 = bar)
#define CUiScrollBar_HitTestPart \
    RE_FUNC(int32_t (__thiscall *)(CUIWindow *, int, int, int), 0x0048a7a0)      // RET 0xC
#define CUiTreeNode_FindNodeBy3DBracketHit \
    RE_FUNC(int32_t (__thiscall *)(CUIWindow *, int, int, void **), 0x00481ed0)  // RET 0xC
#define CFortress_ValidateHexAction \
    RE_FUNC(int32_t (__thiscall *)(CFortress *, int32_t *, int, int32_t, int32_t, int, int), 0x00434660) \
    // RET 0x18 (c21800 at 0x00434e0e/0x00434e1a, asm THIS session): 6 stack args.
    // Ghidra signature confirms: (int *xy, int p2, int p3, int p4, int p5, p6).
#define CCameraController_EnsureValidBuildRotation \
    RE_FUNC(void (__thiscall *)(CCameraController *, int), 0x004afeb0)  // RET 4 (Ghidra: cam[0xc4]-1; CCameraController_RotateBuildFootprint(arg,1,0))
#define CFortress_EvaluateUnitPlacementFootprintPreview \
    RE_FUNC(int32_t (__thiscall *)(CFortress *, int32_t *, int, const void *, int32_t, int), 0x0043d200) // RET 0x14

// Cases 1..4 of the switch share one byte-identical x87 block (0x004a56b1..,
// 0x004a5843.., 0x004a5994.., 0x004a5b55..): rotate the cursor ray into the
// fortress frame, snap it to the axial hex via 0x004a6ea0 (ECX = 0x005b9e50,
// EDX = 0x005b9a30), then RECOMPUTE X/Z from the snapped hex and clear Y
// (0x004a5763..d2, 0x004a58f5..75, 0x004a5a46..a3b, 0x004a5c07..81). FMUL
// [0x005bd4f4] at 0x004a57b2/0x4a5944/0x4a5a90/0x4a5c59 is the row term of Z
// (reply "g_fHexGridConst3"); [0x005b85d8] is the g_fHexColConst_5b85d8
// already defined above (same slot as the 0x004a4c00 hexBaseX math).
static inline void Explore_ComputeHoveredHexFromCursorRay(CFortress *fort)
{
    volatile float fCos = FastMath_Cos(fort->heading);              // 0x004a56b7..b8 ([ESP+0xc])
    volatile float fSin = FastMath_Cos((float)((long double)fort->heading
        - (long double)g_fPi_53cf90 * (long double)g_fHalf_53cf9c)); // 0x004a56bd..dd ([ESP+0x10])
    long double dx = (long double)fort->rayGroundX - (long double)fort->posX; // 0x004a56e2..fe
    long double dz = (long double)fort->rayGroundZ - (long double)fort->posZ;
    g_fHoveredHexLocalX_5b9e50 = (float)(dx * (long double)fCos - dz * (long double)fSin); // 0x004a570c..18
    g_fHoveredHexLocalZ_5b9e58 = (float)(dx * (long double)fSin + dz * (long double)fCos); // 0x004a571e..46
    g_fHoveredHexLocalY_5b9e54 = fort->rayGroundY - fort->posY;     // 0x004a574c..58 (input to the snap)
    HexGrid_LocalPosToAxialHex(&g_fHoveredHexLocalX_5b9e50, &g_hexCursorX_5b9a30); // 0x004a575e
    g_fHoveredHexLocalX_5b9e50 = (float)(((long double)(g_hexCursorY_5b9a34 & 1) * (long double)g_fHexColConst_5b85d8
                               + (long double)g_hexCursorX_5b9a30 * (long double)g_f2p51_53cf98)
                               - (long double)g_fHexColConst_5b85d8 * (long double)g_f32_53cfc8); // 0x004a5774..c8
    g_fHoveredHexLocalZ_5b9e58 = (float)((long double)g_fHexZBase_5b7880 * (long double)g_f32_53cfc8
                               - (long double)g_hexCursorY_5b9a34 * (long double)g_fHexZStep_5bd4f4); // 0x004a579a..c1
    g_fHoveredHexLocalY_5b9e54 = 0.0f;                              // FLD 0.0 + FSTP (0x004a57bc..cc)
}

// ---------------------------------------------------------------------------
// 0x004a5180: __fastcall(ECX = mouseX, EDX = mouseY), RET 0, size 2924
// (asm-checked session 130, decomp/strat_all.asm 004a5180..004a5ceb; EDI = x,
// EBP = y, ESI = [0x005bde80]->targetFortress cached at 0x004a5193 and used at
// EVERY struct site, camera slot re-read at 0x004a535e/53fc/553c/57d2/5aa6/5ae5).
// Maps the cursor to the action code (0 = none, 1..32) that
// Explore_UpdatePlayerInputAndCursor stores to [0x005b7838].
// - 0x004a5190..aa: groundY = 0.0f only when cam[0x30] != 0 AND cam[0x38] == 0,
//   else [0x00589a84] (g_DefaultWeatherCamY_589a84 / g_DefaultWeatherCamY_589a84).
//   0x004a51a0..b9: the plane Y is pushed FIRST, then &fort->rayGroundX, y, x,
//   ECX still = the camera from 0x004a5188, no ADD ESP -> 0x004af9c0 is
//   thiscall (cam, x, y, float out[3], float planeY), RET 0x10; result ->
//   fort->rayHitValid138.
//   0x004a51bf: Explore_UpdateWorldRayPickAndHoverState (C, this file).
// - 0x004a51c4..20b: BYTE [0x005ba2dc] == 8: [0x005b7be0] = 0, then actionType
//   1 if byte [[0x005bbe64]+1] (0x004a51dc) else 2 if byte [[0x005bc1f8]+1]
//   (0x004a51f0) - BOTH pointers deref with NO null guard (audit (a) confirmed);
//   else CFortYardScreen_HitTestUIZone(thiscall ECX = [0x005b78d0]).
//   0x004a520b: nonzero actionType returns it (JNZ -> epilogue 0x004a5ce5).
// - 0x004a5213..2a: byte [0x005b8868] (g_bMultiplayerMode_5b8868 - reply
//   "g_bMapSuppressFlag") == 0 OR byte [g_pGameModeState+0x16] != 0 -> main
//   branch 0x004a52d6; else popup branch 0x004a5230: button tree [0x005b6f20]
//   (4), scrollbar [0x005b6eb8] (5), build tree [0x005b6ec8] (1->4 / 2->6 /
//   then x < MOVSX word [[0x005b1a5c]+0x186c] -> 6 at 0x004a52b5..cb).
//   Main branch: view [0x005b7158] != 2 -> Root4 [0x005b70d4] (4); view == 0 ->
//   Root5 [0x005b6e8c], Root3 [0x005b7088] (4); cam[0x38] == 0 -> scrollbar
//   [0x005b6eb0] (5), Root1 [0x005b70dc] tree (1->4, 2->6), Root2 [0x005b6ec4]
//   (4), then 0x004a53fc..42: pickResult134 == 0 AND Root1 != 0 (ECX from
//   0x004a53c9) -> FindNodeBy3DBracketHit CALLED FIRST (0x004a5421, writes the
//   out slot), THEN dword [0x005b7e38] g_dwKeyShift (audit (b): the reply checked
//   the key before calling; the 0x004a542a load is a MOV EAX,[imm32] dword);
//   else cam[0x38] != 0 -> scrollbar [0x005b6eb8] (5), Root0 [0x005b6f5c] tree.
//   0x004a549a..d5: x/y vs the clip rect dwords 0x005b6d50/54/58/5c -> 6.
//   view != 0 (0x004a54ea..3b): MOVSX word pairs [[0x005b1a5c]+0x1a64 / 0x1a5e]
//   and (0x1a9c + 0x1a94) / 0x1a96 -> 6.
// - 0x004a553c switch (re-read cam[0x38]; JA -> default 0x16 at 0x004a5ce0,
//   table at 0x004a5cec inside the function bytes):
//   case 0 (0x004a5555): dx/dy = |x-[0x005b7a54]|, |y-[0x005b7a58]| (JNS/NEG);
//     state [0x005b787c] != 0: != 1 -> 7; else dx > 8 || dy > 8 -> state = 2, 7;
//     else 8 (0x004a5577..7f JG pairs). State == 0: g_pHoveredComponent == 0 ->
//     pickResult134 == 1 && hoverFortress != fort -> shift||ctrl (dword loads
//     0x004a5649/653) -> hover->team != fort->team ? 0x11 : 0x10 (SETNZ+0x10,
//     0x004a566d); hoverFortress == fort -> 0x0f. Hovered component != 0:
//     comp[+0x3f0] == fort -> comp[+0x3f4] != fort ? 10 : 9 (SETNZ+9, 0x004a55cd);
//     parent team == fort team (0x004a55e0..e6) -> shift||ctrl||alt dwords
//     (0x004a55e8/5f3/5fc) -> 0x0b; team != -> shift||ctrl -> 0x0e. Fall
//     (0x004a567a): rayHitValid138 != 0: poweredWeaponCount1c0c and cam[0x30]
//     -> NEG/SBB set cam[0x30] != 0 to the LOWER code: 0x12/0x13 (no powered
//     weapons) or 0x14/0x15 (powered); ray invalid -> 0x16 (break).
//   cases 1/2/3/4: the shared hex block above, then:
//     case 1 (0x004a57d2..f5): CFortress_ValidateHexAction(fort, &hex, 1,
//       cam[0x9c], cam[0xdc], 1, 0) - SIX pushes (0 at 0x004a576c, 1 at
//       0x004a5772 are args 6/5, seen THIS session); 7->0x17, 3->0x18,
//       6/8->0x19, else 0x1a.
//     case 2 (0x004a58fe..7b): same with (0, 0, 0, 1, 0) (PUSH 0/1 at
//       0x004a58fe/0x004a5904); status != 5 ? 0x1c : 0x1b
//       (SETNZ+0x1b at 0x004a5982..88).
//     case 3 (0x004a5ac2..): typeIdx = cam->buildSlotIds[cam[0xc0]]; def record
//       = 0x00576988 + typeIdx*0x268 (LEA chain 77*8 at 0x004a5acf..d5; stride
//       0x268 proven at screens.cpp:417); unitTag = BYTE at 0x005769c4 +
//       typeIdx*0x268 (audit (d): 0x004a5ad8 MOV DL, not the reply's dword);
//       the pushed EDX keeps the LEA residue in bits 8..31 (EDX was 19*typeIdx
//       before MOV DL), reproduced below because 0x004afeb0 forwards the arg to
//       CCameraController_RotateBuildFootprint; EnsureValidBuildRotation(cam, pushed) (RET 4);
//       CFortress_EvaluateUnitPlacementFootprintPreview(fort, &hex, cam[0xc4],
//       &def, cam[0xdc], 0) (5 pushes RET 0x14): nonzero -> [0x005bda74] = 1,
//       0x1d; zero -> 0, 0x1e.
//     case 4 (0x004a5c07..): col [0x005b9a30], row [0x005b9a34] in [0,32) (the
//       col sign flags come from TEST EAX at 0x004a5c6b, kept across the x87
//       stores - no x86-flag-clobbering op between, JL at 0x004a5c87);
//       idx = col*32 + row (SHL 5/ADD); hexGrid cell != 0 && != fort[+0xbc]
//       coreComponent -> 0x1f, else hexFlags[col][row] & 0x80000 (NOT 0x10000;
//       0x004a5cbb TEST) -> 0x1f; else 0x20.
// Default (mode > 4 or case-0 fall-through): 0x16 (0x004a5ce0..eb).
// Audit items (a)-(d) all verified against the asm this session and applied;
// the ValidateHexAction arg-count fix is an addition beyond the audit list
// (push count at both sites). x87 extended intermediates in the hex recompute
// are rounded per op as C floats - same accepted approximation as 0x004a4c00's
// hexBaseX (session 128); FastMath_Cos returns exact float32 table values.
// ---------------------------------------------------------------------------
int32_t __attribute__((fastcall)) Explore_DetermineCursorContextAndActionType(int32_t mouseX, int32_t mouseY)
{
    CCameraController *cam = g_pCameraController_5bde80;              // 0x004a5188
    CFortress *fort = cam->targetFortress;                  // ESI (0x004a5193)

    // groundY is the FIRST pushed arg (highest address: PUSH 0x0 at 0x004a51a0
    // or PUSH EDX = [0x00589a84] at 0x004a51aa, before PUSH &vec/y/x), so the
    // cdecl order is (x, y, &out, planeY) and the camera stays in ECX from
    // 0x004a5188 through the CALL -> thiscall, RET 0x10.
    float groundY = (cam->buildSubMode30 != 0 && cam->mode38 == 0)
                        ? 0.0f : g_DefaultWeatherCamY_589a84;                  // 0x004a5190..aa
    fort->rayHitValid138 = CCameraController_UnprojectScreenToHorizontalPlane(
        cam, mouseX, mouseY, &fort->rayGroundX, groundY);   // 0x004a51ab..b9
    Explore_UpdateWorldRayPickAndHoverState();              // 0x004a51bf

    int32_t actionType = 0;
    if (g_GameMode_5ba2dc == 8) {                           // 0x004a51c4..cf (byte, CMP 8)
        g_MenuEngineFlag_5b7be0 = 0;                        // 0x004a51d7
        if (((uint8_t *)g_pScreen5bbe64)[0x01] != 0)                     // 0x004a51dc MOV DL,[ECX+1], no guard
            actionType = 1;
        else if (((const uint8_t *)g_pWorldTerrain_5bc1f8)[0x01] != 0) // 0x004a51f0 MOV CL,[EDX+1], no guard
            actionType = 2;
    } else {
        actionType = CFortYardScreen_HitTestUIZone(         // 0x004a51fe..06 (ECX = [0x005b78d0], RET 8)
            g_pGameModeState_5b78d0, mouseX, mouseY);
    }
    if (actionType != 0)
        return actionType;                                  // 0x004a520b

    if (g_bMultiplayerMode_5b8868 == 0 || g_pGameModeState_5b78d0[0x16] != 0) { // 0x004a5213..2a
        if (g_MapViewActive_5b7158 != 2 && g_pUIWindowRoot4 != 0) { // 0x004a52d6..e7
            if (CUiTreeNode_HitTestButtons(g_pUIWindowRoot4, mouseX, mouseY,
                                           &g_pActiveUiNode_5b6ed8) != 0)   // 0x004a52e9
                return 4;
        }

        if (g_MapViewActive_5b7158 == 0) {                  // 0x004a5305..0c
            if (g_pUIWindowRoot5 != 0 &&
                CUiTreeNode_HitTestButtons(g_pUIWindowRoot5, mouseX, mouseY,
                                           &g_pActiveUiNode_5b6ed8) != 0)   // 0x004a5312..23
                return 4;
            if (g_pUIWindowRoot3 != 0 &&
                CUiTreeNode_HitTestButtons(g_pUIWindowRoot3, mouseX, mouseY,
                                           &g_pActiveUiNode_5b6ed8) != 0)   // 0x004a5338..49
                return 4;

            if (g_pCameraController_5bde80->mode38 == 0) {            // 0x004a535e..68
                if (g_pUiScrollBarNode1_5b6eb0 != 0 &&
                    CUiScrollBar_HitTestPart(g_pUiScrollBarNode1_5b6eb0, mouseX, mouseY, 1) != 0)
                    return 5;                               // 0x004a536e..7c
                if (g_pUIWindowRoot1 != 0) {                // 0x004a5391..a2
                    int32_t t = CUiTreeNode_HitTestScrollableTree(
                        g_pUIWindowRoot1, mouseX, mouseY, &g_pActiveUiNode_5b6ed8);
                    if (t == 1) return 4;                   // 0x004a53a7
                    if (t == 2) return 6;                   // 0x004a53b8
                }
                if (g_pUIWindowRoot2 != 0 &&
                    CUiTreeNode_HitTestButtons(g_pUIWindowRoot2, mouseX, mouseY,
                                               &g_pActiveUiNode_5b6ed8) != 0) // 0x004a53cf..e1
                    return 4;
                if (fort->pickResult134 == 0 && g_pUIWindowRoot1 != 0 &&    // 0x004a53fc..414
                    CUiTreeNode_FindNodeBy3DBracketHit(     // 0x004a541a..21 CALLED BEFORE the key test
                        g_pUIWindowRoot1, mouseX, mouseY, &g_pActiveUiNode_5b6ed8) != 0 &&
                    g_dwKeyShift_5b7e38 != 0)               // 0x004a542a (dword load)
                    return 4;
            } else {
                if (g_pUiScrollBarNode2_5b6eb8 != 0 &&
                    CUiScrollBar_HitTestPart(g_pUiScrollBarNode2_5b6eb8, mouseX, mouseY, 1) != 0)
                    return 5;                               // 0x004a543f..4d
                if (g_uiBuildTree2 != 0) {                  // 0x004a5462..73
                    int32_t t = CUiTreeNode_HitTestScrollableTree(
                        (CUIWindow *)g_uiBuildTree2, mouseX, mouseY, &g_pActiveUiNode_5b6ed8);
                    if (t == 1) return 4;
                    if (t == 2) return 6;                   // 0x004a5489
                }
            }

            if (mouseX >= g_ClipRight_5b6d58 || mouseX < g_ClipLeft_5b6d50 ||  // 0x004a549a..d5
                mouseY < g_ClipTop_5b6d54 || mouseY >= g_ClipBottom_5b6d5c)
                return 6;
        } else {
            const uint8_t *lay = g_pUiLayoutData_5b1a5c;    // 0x004a54ea (base read once, EAX)
            if (mouseX < (int32_t)*(const int16_t *)(lay + 0x1a64) &&   // 0x004a54ef..03
                mouseY >= (int32_t)*(const int16_t *)(lay + 0x1a5e))
                return 6;
            if (mouseX < (int32_t)*(const int16_t *)(lay + 0x1a9c) +    // 0x004a5511..2e
                         (int32_t)*(const int16_t *)(lay + 0x1a94) &&
                mouseY >= (int32_t)*(const int16_t *)(lay + 0x1a96))
                return 6;
        }
    } else {
        if (g_pUiButtonTreeNode_5b6f20 != 0 &&
            CUiTreeNode_HitTestButtons(g_pUiButtonTreeNode_5b6f20, mouseX, mouseY,
                                       &g_pActiveUiNode_5b6ed8) != 0)     // 0x004a5230..41
            return 4;
        if (g_pUiScrollBarNode2_5b6eb8 != 0 &&
            CUiScrollBar_HitTestPart(g_pUiScrollBarNode2_5b6eb8, mouseX, mouseY, 1) != 0)
            return 5;                                       // 0x004a5256..64
        if (g_uiBuildTree1 != 0) {                          // 0x004a5279..8e
            int32_t t = CUiTreeNode_HitTestScrollableTree(
                ((CUIWindow*)(uintptr_t)g_uiBuildTree1), mouseX, mouseY, &g_pActiveUiNode_5b6ed8);
            if (t == 1) return 4;
            if (t == 2) return 6;
            if (mouseX < (int32_t)*(const int16_t *)(g_pUiLayoutData_5b1a5c + 0x186c))
                return 6;                                   // 0x004a52b5..cb
        }
    }

    switch (g_pCameraController_5bde80->mode38) {                     // 0x004a553c..4e
    case 0: {
        int32_t dx = abs(mouseX - g_nBoxSelectStartX_5b7a54); // 0x004a5555..5d
        int32_t dy = abs(mouseY - g_nBoxSelectStartY_5b7a58); // 0x004a555f..67

        if (g_nBoxSelectState_5b787c != 0) {                // 0x004a5569..70
            if (g_nBoxSelectState_5b787c != 1)              // 0x004a5572
                return 7;
            if (dx <= 8 && dy <= 8)                         // 0x004a5577..7f (JG 8 falls to state=2)
                return 8;
            g_nBoxSelectState_5b787c = 2;                   // 0x004a558d
            return 7;
        }

        if (g_pHoveredComponent == 0) {                     // 0x004a55af..b7
            if (fort->pickResult134 == 1) {                 // 0x004a562a
                CFortress *hover = fort->hoverFortress;     // 0x004a5633 (+0x128)
                if (hover == fort)
                    return 0x0f;                            // 0x004a563b
                if (g_dwKeyShift_5b7e38 != 0 || g_dwKeyCtrl_5b7830 != 0) // 0x004a5649..5b dwords
                    return (hover->team != fort->team) ? 0x11 : 0x10; // 0x004a565d..70 SETNZ+0x10
            }
        } else {
            CFortress *parent = g_pHoveredComponent->fortress; // +0x3f0 (0x004a55b9)
            if (parent == fort)
                return (g_pHoveredComponent->ownerFortress != fort) ? 10 : 9; // +0x3f4, 0x004a55cd
            if (parent->team == fort->team) {               // 0x004a55e0..e6
                if (g_dwKeyShift_5b7e38 != 0 || g_dwKeyCtrl_5b7830 != 0 ||
                    g_dwKeyAlt_5b7e54 != 0)                 // 0x004a55e8/5f3/5fc dwords
                    return 0x0b;
            } else if (g_dwKeyShift_5b7e38 != 0 || g_dwKeyCtrl_5b7830 != 0) // 0x004a5611..1a
                return 0x0e;
        }

        if (fort->rayHitValid138 != 0) {                    // 0x004a567a..82
            int32_t mode30 = g_pCameraController_5bde80->buildSubMode30; // 0x004a5690
            if (fort->poweredWeaponCount1c0c != 0)          // 0x004a5688
                return (mode30 != 0) ? 0x14 : 0x15;         // 0x004a56a3..a7
            return (mode30 != 0) ? 0x12 : 0x13;             // 0x004a5695..99
        }
        break;                                              // JZ -> 0x16 (0x004a5ce0)
    }

    case 1:
        Explore_ComputeHoveredHexFromCursorRay(fort);
        {
            int32_t st = CFortress_ValidateHexAction(fort, &g_hexCursorX_5b9a30, 1,
                                                     g_pCameraController_5bde80->field9c,
                                                     g_pCameraController_5bde80->fielddc,
                                                     1, 0);  // 0x004a576c/72 + 0x004a57d2..f5
            if (st == 7) return 0x17;                       // 0x004a57ff
            if (st == 3) return 0x18;                       // 0x004a5810
            if (st == 6 || st == 8) return 0x19;            // 0x004a5821..29
            return 0x1a;
        }

    case 2:
        Explore_ComputeHoveredHexFromCursorRay(fort);
        {
            int32_t st = CFortress_ValidateHexAction(fort, &g_hexCursorX_5b9a30, 0, 0, 0,
                                                     1, 0);  // 0x004a58fe/04 + 0x004a595c..7b
            return (st != 5) ? 0x1c : 0x1b;                 // 0x004a5982..88
        }

    case 3: {
        Explore_ComputeHoveredHexFromCursorRay(fort);
        CCameraController *cam2 = g_pCameraController_5bde80;         // 0x004a5aa6
        int32_t typeIdx = cam2->buildSlotIds[cam2->activeBuildSlot]; // 0x004a5ac2..c8
        uintptr_t defRec = (uintptr_t)0x00576988 + (uintptr_t)typeIdx * 0x268u; // 77*8 at 0x004a5acf..d5
        uint8_t unitTag = *(const uint8_t *)(defRec + 0x3c); // [0x005769c4 + idx*0x268], byte (0x004a5ad8)
        // The original pushes the whole EDX = (19*typeIdx & ~0xFF) | unitTag
        // (MOV DL left the LEA residue in bits 8..31) and 0x004afeb0 forwards it
        // to CCameraController_RotateBuildFootprint, so reproduce the dword exactly:
        int32_t pushedTag = (int32_t)(((uint32_t)(19u * (uint32_t)typeIdx) & 0xffffff00u)
                                      | (uint32_t)unitTag);
        CCameraController_EnsureValidBuildRotation(cam2, pushedTag); // 0x004a5adf..e0 (thiscall RET 4)
        int32_t valid = CFortress_EvaluateUnitPlacementFootprintPreview(
            fort, &g_hexCursorX_5b9a30, cam2->buildRotationDir, (const void *)defRec,
            cam2->fielddc, 0);                              // 0x004a5ae5..20 (5 pushes, RET 0x14)
        g_bUnitPlacementValid_5bda74 = (valid != 0) ? 1 : 0; // 0x004a5b29 / 0x004a5b3f
        return (valid != 0) ? 0x1d : 0x1e;
    }

    case 4: {
        Explore_ComputeHoveredHexFromCursorRay(fort);
        int32_t col = g_hexCursorX_5b9a30, row = g_hexCursorY_5b9a34; // 0x004a5c07..0d
        if (col >= 0 && col < 32 && row >= 0 && row < 32) { // 0x004a5c87..95
            // idx = col*32 + row (SHL 5 + ADD at 0x004a5c97..9a) == the [col][row]
            // element of the int32_t [32][32] grids below.
            void *cell = (void *)(uintptr_t)fort->hexGrid[col][row]; // 0x004a5c9c ([ESI+idx*4+0x2d88])
            if ((cell != 0 && cell != (void *)(uintptr_t)fort->coreComponent) || // 0x004a5ca3..ad
                (fort->hexFlags[col][row] & 0x80000u) != 0) // 0x004a5cbb TEST bit 0x80000
                return 0x1f;
        }
        return 0x20;                                        // 0x004a5cd4
    }

    default:
        break;
    }
    return 0x16;                                            // 0x004a5ce0 (case-0 fall-through + mode > 4)
}
// reply sig "83ec085556" = first 5 bytes (SUB ESP,8; PUSH EBP; PUSH ESI) = patch length
RE_REPLACE_SIG(0x004a5180, Explore_DetermineCursorContextAndActionType, "explore", "83ec085556");

// ---------------------------------------------------------------------------
// New macros for Explore_HandleMouseClickAction (I36 chunk 9, session 131).
// Every address/site was read from decomp/strat_all.asm 004a5d00..004a6532 in this
// session. Canonical names reused where src already has one (menu.cpp / screens.cpp /
// projectile.h / savegame.h); the callee conventions below are the PUSH/CALL/RET
// shapes at THIS function's call sites (no ADD ESP after any CALL -> callee pops).
                                                                     // event at 0x004a5d7a..80
// 0x004f81f0: thiscall(g_pGameModeState_5b78d0, actionType, event) RET 8 - ALREADY
// REBUILT in screens.cpp:1698 as CFortYardScreen_NoOp (a RET 8 stub); the patched VA
// runs whichever build is installed.
#define CFortYardScreen_NoOp \
    RE_FUNC(void (__thiscall *)(void *, int32_t, const void *), 0x004f81f0)   // RET 8
// 0x0048a830: thiscall(scrollbar node, &event) RET 4 (one push, no ADD ESP).
#define CUiScrollBar_HandleMouseEvent \
    RE_FUNC(void (__thiscall *)(CUIWindow *, const MouseEvent *), 0x0048a830) // RET 4
// 0x004a6ba0: MSVC __fastcall x in ECX, y in EDX + stack (w, h, selectFlag), original
// RET 0xC (head 0x004a6baa/bb3 caches ECX/EDX into EBP/ESI; digest:683 corrected Ghidra's
// 3-stack-arg model - the audit's (x, y, dx, dy, 1) fix matches). REBUILT at the bottom of
// this file (I36 chunk 10); both callers (0x004a5e1b and 0x004a6695) are C after this
// chunk, so the C version uses GCC fastcall (caller pops) - no original CALL into the
// patched VA remains (fnctx callers: 0x004a5e1b, 0x004a6695 only).
void __attribute__((fastcall)) Explore_BoxSelectComponentsInScreenRect(
    int32_t x, int32_t y, int32_t w, int32_t h, uint32_t selectFlag);
// 0x00445190: thiscall(comp) - ALREADY REBUILT in component.cpp:210/225 (the patched VA
// runs the C version); called per component at 0x004a6c33.
#define Comp_UpdateScreenPos RE_FUNC(void (__thiscall *)(CFortressComponent *), 0x00445190)
// Pixel-doubling globals (view_trace.cpp:24/27 calls 0x544ea0/a4 "pixel doubling",
// 0x5b6d50.. "rectA"); menu.cpp:365/372 uses the same VAs as g_544ea0/g_pBackBuffer_5fe230.
// 0x004736f0: __attribute__((fastcall)) this in ECX + ctx in EDX, RET 0 (no stack args and
// no ADD ESP at the sites 0x004a6980/0x00472337/0x004723ee; exit block 0x00473c35:
// POPx4 + ADD ESP,0xfc + plain RET at 0x00473c3f). Not rebuilt; draws the selected
// component's firing arc / shield via the line callback [0x005b3934].
#define CFortressComponent_RenderActiveFiringArcAndShield \
    RE_FUNC(void (__attribute__((fastcall)) *)(CFortressComponent *, void *), 0x004736f0)
// Software line/point ctx (same text as src/data/globals.h:249; immediate MOV EDX at
// 0x004a697b).
// 0x00481220: thiscall(tree root, flag) RET 4; canonical from menu.cpp:395; the root
// is g_pUIWindowRoot1 = [0x005b70dc] at every site here (0x004a5f50/5fdc/615d/62e7...).
#define UiTree_DeselectTree  RE_FUNC(void (__thiscall *)(void *, int32_t), 0x00481220) // RET 4
// 0x005223c0: thiscall(g_SoundMgr_5b78c8, id, x, y, z, flag) RET 0x14; ALREADY REBUILT in
// msound.cpp:2546 (SoundSetChannelPos); menu.cpp:434 has the same shape. The id is the
// FULL pushed dword: (def & 0xffff0000) | word [def+0xe8] (MOV AX at 0x004a5f3f), so
// the projectile.h Play3DFn (int16_t id) must not be used for this call site.
#define SoundSetChannelPos \
    RE_FUNC(void (__thiscall *)(void *, int32_t, float, float, float, int32_t), 0x005223c0) // RET 0x14
// 0x005220f0: thiscall(g_SoundMgr_5b78c8, cue) RET 4; canonical from tacmap.cpp:89; ALREADY
// REBUILT in msound.cpp:2543 (SoundPlayChannel).
#define SoundPlayChannel      RE_FUNC(void (__attribute__((thiscall)) *)(void *, int32_t), 0x005220f0) // RET 4
// 0x00433550: thiscall(fort) RET 0, no stack args (0x004a5d40/6396).
#define CFortress_RefreshActiveStateFlags RE_FUNC(void (__thiscall *)(CFortress *), 0x00433550)
// 0x0042a2f0: thiscall(fort) RET 0 (0x004a63ad/6414/6436/6519).
#define CFortress_ClearRepairBlueprints   RE_FUNC(void (__thiscall *)(CFortress *), 0x0042a2f0)
// 0x00436100: thiscall(fort, &hexPair, action) RET 8 (PUSH action; PUSH 0x005b9a30).
#define CFortress_QueueHexBuildAction \
    RE_FUNC(void (__thiscall *)(CFortress *, int32_t *, int32_t), 0x00436100)  // RET 8
// 0x00436220: thiscall(fort, &hexPair, rotationDir, unitDefRecord) RET 0xC
// (PUSH defPtr; PUSH rot; PUSH 0x005b9a30 at 0x004a6464..6d).
#define CFortress_QueueNewUnitBuild \
    RE_FUNC(void (__thiscall *)(CFortress *, int32_t *, int32_t, const uint8_t *), 0x00436220) // RET 0xC
// 0x004afed0: thiscall(cam, unitTag, rotateFlag, playSound) RET 0xC (digest:716; also
// the target of 0x004afeb0 per I36 chunk 8; plays cue 0x0C / 0x3F inside).
#define CCameraController_RotateBuildFootprint \
    RE_FUNC(void (__thiscall *)(CCameraController *, uint32_t, int32_t, int32_t), 0x004afed0) // RET 0xC

// Cases 9/10 tail: 0x004a5fdc..004a614c and 0x004a614d..004a62c9 are byte-identical
// apart from the DeselectTree flag (PUSH 1 at 0x004a5fe2 vs PUSH EBX=0 / PUSH 1 chosen
// by IsKeyDown at 0x004a6155..5b). Selects the hovered component, clears the other
// components' pulse slot and plays the click speech cue.
static void Explore_SelectHoveredComponentAndSpeak(int32_t deselectFlag)
{
    UiTree_DeselectTree(g_pUIWindowRoot1, deselectFlag);       // 0x004a5fe4 / 0x004a6163
    CFortressComponent *comp = g_pHoveredComponent;            // 0x004a5fe9 / 0x004a6168
    comp->selectionFlags |= 1;                                 // 0x004a5ff0..f9 / 616d..76
    if (comp->obj_144 != 0) {                                  // 0x004a6005..15 / 6182..92
        *(uint32_t *)((uint8_t *)comp->obj_144 + 0x20) |= 0x80;
        comp = g_pHoveredComponent;                            // EDI reload 0x004a6018 / 6195
    }
    if ((comp->def->subType3e & 7) == 2) {                     // 0x004a601e..2d / 619b..aa
        CFortress *parent = comp->fortress;                    // 0x004a602f / 61ac
        int32_t count = parent->componentCount;                // bound cached 0x004a6037 / 61b4
        for (int32_t k = 0; k < count; k++) {
            CFortressComponent *c =                            // slot guard RE-READS
                (k < parent->componentCount)                   // [fort+0x3d8c] (0x004a6041 /
                    ? parent->components3d90[k] : 0;           //  0x004a61be), JGE -> 0 slot
            c->pulseState1ac = 0;                              // store is UNCONDITIONAL
        }                                                      // even for the 0 slot (6057/61d4)
        comp->pulseState1ac = 5;                               // 0x004a6061 / 0x004a61de (audit:
        comp = g_pHoveredComponent;                            //  +0x1ac, not 0x1a8); EDI 606b/61e8
    }
    CFortress *parent = comp->fortress;                        // 0x004a6077 / 0x004a61f4
    // M140i-4 session 493, x87expr 0x004a5d00 block 0x004a6098..0x004a6141: the (h-pi/2)
    // arg and the sH return go through float slots (6098/60a6 FSTP) and the slot is read
    // back by the FMUL (60e2: slot[?] * [EDI+8]); wx/wz are 80-bit chains with ONE
    // rounding at the FSTP (60e2/612e) before the CALL 0x005223c0 float args.
    volatile float sH = FastMath_Cos(parent->heading - g_fPi_53cf90 * g_fHalf_53cf9c);
    float cH = FastMath_Cos(parent->heading);                  // 0x004a6071..c0: four 0x004ada30
    SoundSetChannelPos(                                        // calls = the same two args
        g_SoundMgr_5b78c8,                                            // twice (pairs 11/12, 13/14)
        ((uint32_t)(uintptr_t)comp->def & 0xffff0000u) | comp->def->speechIdE8,
        (float)((long double)cH * comp->localPos.x + (long double)sH * comp->localPos.z
                + (long double)parent->posX),                  // 60e2: (cH*x + sH*z) + posX
        parent->posY,
        (float)((long double)cH * comp->localPos.z + (long double)parent->posZ
                - (long double)comp->localPos.x * sH),         // 612e: (cH*z + posZ) - x*sH
        0);                                                    // 0x005223c0 at 0x004a6141/62be
}

// Cases 29/30 RDown: both jump to the shared tail at LAB_004a64f5.
static void Explore_RotateBuildFootprintForSelection(void)
{
    int32_t shiftDown = CInputMapper_IsKeyDown(0x10, 1) != 0;  // VK_SHIFT (0x004a6486/64d0)
    CCameraController *cam = g_pCameraController_5bde80;                 // 0x004a6495 / 0x004a64df
    int32_t typeIdx = cam->buildSlotIds[cam->activeBuildSlot]; // [ECX+0xa4 + [ECX+0xc0]*4]
    uint32_t unitTag = ((uint32_t)(typeIdx * 19) & 0xffffff00u)
                     | (uint32_t)RE_GLOBAL(const uint8_t,      // 0x004a64f5..fe: LEA 9x/19x/77x
                           0x005769c4 + (uintptr_t)typeIdx * 0x268);
                           // chain, then MOV DL = BYTE at 0x5769c4+0x268*typeIdx; the
                           // pushed EDX keeps 19*typeIdx in bits 8..31 (audit (f), same
                           // quirk I reproduced in I36 chunk 8)
    CCameraController_RotateBuildFootprint(cam, unitTag, shiftDown ? 0 : 1, 1);
}

// ---------------------------------------------------------------------------
// 0x004a5d00: __fastcall(ECX = &MouseEvent), RET 0, size 2099 (asm-checked session
// 131, decomp/strat_all.asm 004a5d00..004a6532). Dispatches one mouse event by the
// action type from Explore_DetermineCursorContextAndActionType: 0x004a5d45 LEA
// EAX,[EBX-1]; CMP EAX,0x1f; JA -> end; MOV CL,[EAX+0x4a6588] byte table;
// JMP [ECX*4 + 0x4a6534] (tables inside the function bytes). Action types 1/2/6 and
// 0x10/0x11 map to default (return). ESI = event, EDI = cam->targetFortress cached
// at 0x004a5d0d (NO null guard on the camera slot, used un-reloaded by the fort
// cases 18..22/23/25/27/31), EBX = actionType until a case recycles it.
// All six STEP-2 audit items were verified against the asm this session:
// (a) case 4: ECX=[0x005b6ed8] (no null check anywhere), PUSH ESI(event); PUSH
//     EAX([0x005b6ee0]); CALL [vtable+0x4c] at 0x004a5d74..83 -> thiscall(self,
//     param, event);
// (b) case 7: 0x004a5de6..f8 keeps min-x in ECX / |dx| in EDI (min-y EDX, |dy| EAX);
//     PUSH 1/w/h + CALL 0x004a6ba0 whose head consumes ECX/EDX (digest:683) ->
//     fastcall(x, y, w, h, 1);
// (c) case 9/10 CORE branch: HUD icon = parent->[0x18], null-checked 0x004a5f69..6e,
//     OR CL,0x80 -> dword|=0x80 (non-core branches use comp->[0x144] = obj_144);
// (d) pulse stores 5 at comp->[0x1ac] (0x004a6061/61de); shift-deselect ANDs the
//     DWORD [comp+0x15c] with 0xfffc (0x004a5fad) and the icon dword with 0xffffff3f
//     (AND CL,0x3f at 0x004a5fcf);
// (e) cases 11-14 use CL=0x11 = VK_CONTROL (0x004a62d8) and deref [0x005bbd58] with
//     NO null guard (0x004a62f4..f9); case 9/10 uses CL=0x10 = VK_SHIFT (0x004a5f91);
// (f) cases 29/30: byte at 0x005769c4+0x268*typeIdx pushed with the LEA residue.
// Other sites: entry 0x004a5d1e..40 any LUp (0x12) clears bit 0x40000000 of the
// RELOADED cam->targetFortress->[0x10] + RefreshActiveStateFlags (0x00433550);
// case 5 picks the scrollbar node from the multiplayer byte 0x005b8868 + gate byte
// [g_pGameModeState+0x16] then re-read cam mode38; case 15 box-start + deselect by
// VK_SHIFT; cases 24/26/28/32 and 30-LDown play UI cue 0x0C; cases 23/25 queue
// action 3 when cam->[0x9c] != 0 else 2 (0x00436100 RET 8); case 27 action 4, case
// 31 action 5; case 29 LDown queues a new unit build (def record 0x00576988 +
// typeIdx*0x268 via the 77*8 LEA chain, rotation = cam->[0xc4]); the core branch
// (comp == parent->[0xbc]) plays the speech cue with wx/wz rotated by the fortress
// heading (four 0x004ada30 calls = two cos pairs), deselects Root1 and sets the
// parent-HUD icon bit - see the body for the per-site comments.
// ---------------------------------------------------------------------------
void __attribute__((fastcall)) Explore_HandleMouseClickAction(const MouseEvent *pEvent)
{
    CFortress *fort = g_pCameraController_5bde80->targetFortress;       // 0x004a5d03..0d (EDI)
    int32_t actionType =
        Explore_DetermineCursorContextAndActionType(pEvent->x, pEvent->y);
                                                              // 0x004a5d0f..1a (EBX)

    if (pEvent->type == 0x12) {                               // 0x004a5d1e..40
        CFortress *fort2 = g_pCameraController_5bde80->targetFortress;  // camera RE-READ 0x004a5d24
        fort2->flags10 &= 0xbfffffff;                         // 0x004a5d2c..35
        CFortress_RefreshActiveStateFlags(fort2);             // 0x00433550, ECX = fort
    }

    switch (actionType) {
    case 3:
        CFortYardScreen_NoOp(g_pGameModeState_5b78d0, actionType, pEvent); // 0x004a5d60..68
        return;

    case 4: {
        typedef void (__thiscall *Fn_UiNodeClick)(void *, void *, const MouseEvent *);
        void *node = g_pActiveUiNode_5b6ed8;                  // 0x004a5d74, NO null check
        Fn_UiNodeClick click = (Fn_UiNodeClick)(uintptr_t)(*(void ***)node)[0x4c / 4];
        click(node, g_pUiButtonClickParam_5b6ee0, pEvent);    // 0x004a5d7a..83
        return;
    }

    case 5:
        if (g_bMultiplayerMode_5b8868 != 0 && g_pGameModeState_5b78d0[0x16] == 0)
            CUiScrollBar_HandleMouseEvent(g_pUiScrollBarNode2_5b6eb8, pEvent); // 0x004a5da3
        else if (g_pCameraController_5bde80->mode38 == 0)               // cam re-read 0x004a5db6
            CUiScrollBar_HandleMouseEvent(g_pUiScrollBarNode1_5b6eb0, pEvent); // 0x004a5dc2
        else
            CUiScrollBar_HandleMouseEvent(g_pUiScrollBarNode2_5b6eb8, pEvent); // 0x004a5dd4
        return;

    case 7: {
        int32_t x = g_nBoxSelectStartX_5b7a54;                // 0x004a5de6..f8: ECX=min-x,
        int32_t w = (int32_t)pEvent->x - x;                   // EDI=|dx| (JNS/NEG +
        if (w < 0) { w = -w; x = pEvent->x; }                 // MOV ECX,EAX keep the min)
        int32_t y = g_nBoxSelectStartY_5b7a58;                // 0x004a5dfa..0c: EDX=min-y,
        int32_t h = (int32_t)pEvent->y - y;                   // EAX=|dy|
        if (h < 0) { h = -h; y = pEvent->y; }
        if (pEvent->type == 0x12) {                           // 0x004a5e0e..11
            Explore_BoxSelectComponentsInScreenRect(x, y, w, h, 1); // 0x004a6ba0 (b)
            g_nBoxSelectState_5b787c = 0;                     // 0x004a5e20
        }
        return;
    }

    case 8:
        if (pEvent->type == 0x12)                             // 0x004a5e31..3a
            g_nBoxSelectState_5b787c = 0;
        return;

    case 9:
    case 10: {
        if (pEvent->type != 0x11)                             // 0x004a5e4b..4e
            return;
        g_nBoxSelectStartX_5b7a54 = pEvent->x;                // 0x004a5e54..67
        g_nBoxSelectStartY_5b7a58 = pEvent->y;
        CFortressComponent *comp = g_pHoveredComponent;       // 0x004a5e58, NO null guard
        CFortress *parent = comp->fortress;                   // 0x004a5e6d
        if (comp == parent->coreComponent) {                  // 0x004a5e73..79 core branch
            // M140i-4 session 493, x87expr block 0x004a5ea0..0x004a5f37 (same shape as
            // the helper below: sH slot round-trip 5ea0/5eae, ONE-rounding 80-bit chains
            // 5eea/5f37: (cH*x + sH*z) + posX, (cH2*z + posZ) - x*sH2).
            volatile float sH = FastMath_Cos(parent->heading - g_fPi_53cf90 * g_fHalf_53cf9c);
            float cH = FastMath_Cos(parent->heading);         // 0x004a5e7f..f01: 2 cos pairs
            SoundSetChannelPos(                               // 0x005223c0 at 0x004a5f4b:
                g_SoundMgr_5b78c8,                                   // (id, wx, parent posY, wz, 0)
                ((uint32_t)(uintptr_t)comp->def & 0xffff0000u) | comp->def->speechIdE8,
                (float)((long double)cH * comp->localPos.x + (long double)sH * comp->localPos.z
                        + (long double)parent->posX),
                parent->posY,
                (float)((long double)cH * comp->localPos.z + (long double)parent->posZ
                        - (long double)comp->localPos.x * sH),
                0);
            UiTree_DeselectTree(g_pUIWindowRoot1, 1);         // 0x004a5f50..58
            if (parent->hud18 != 0)                           // 0x004a5f5d..6e (audit c)
                *(uint32_t *)((uint8_t *)parent->hud18 + 0x20) |= 0x80; // OR CL,0x80
            return;
        }

        if (comp->selectionFlags & 1) {                       // 0x004a5f84..91 byte test
            if (CInputMapper_IsKeyDown(0x10, 1) != 0) {       // VK_SHIFT, CL set 0x004a5f91
                comp = g_pHoveredComponent;                   // 0x004a5fa2
                comp->selectionFlags &= 0xfffc;               // 0x004a5fa7..b3 (audit d)
                if (comp->obj_144 != 0)                       // 0x004a5fb9..cf
                    *(uint32_t *)((uint8_t *)comp->obj_144 + 0x20) &= 0xffffff3fu;
                return;                                       // 0x004a5fd5..db
            }
            Explore_SelectHoveredComponentAndSpeak(1);        // 0x004a5fdc path
            return;
        }
        Explore_SelectHoveredComponentAndSpeak(               // 0x004a614d path (IsKeyDown
            CInputMapper_IsKeyDown(0x10, 1) != 0 ? 0 : 1);    // VK_SHIFT evaluated first)
        return;
    }

    case 11:
    case 12:
    case 13:
    case 14:
        if (pEvent->type == 0x11
            && CInputMapper_IsKeyDown(0x11, 1) != 0) {        // VK_CONTROL (audit e)
            UiTree_DeselectTree(g_pUIWindowRoot1, 1);         // 0x004a62e7..ef
            CFortressComponent *hc = g_pHoveredComponent;     // 0x004a62f4, NO null guard
            hc->selectionFlags |= 1;                          // 0x004a62f9..6302
            hc = g_pHoveredComponent;                         // 0x004a6308 re-read
            if (hc->obj_144 != 0)                             // 0x004a630e..6322
                *(uint32_t *)((uint8_t *)hc->obj_144 + 0x20) |= 0x80;
        }
        return;

    case 15:
        if (pEvent->type == 0x11) {                           // 0x004a632c
            g_nBoxSelectStartX_5b7a54 = pEvent->x;            // 0x004a6335..4a
            g_nBoxSelectStartY_5b7a58 = pEvent->y;
            if (CInputMapper_IsKeyDown(0x10, 1) != 0)         // VK_SHIFT 0x004a6348
                UiTree_DeselectTree(g_pUIWindowRoot1, 0);     // 0x004a6358..60
            else
                UiTree_DeselectTree(g_pUIWindowRoot1, 1);     // 0x004a636c..74
        }
        return;

    case 18:
    case 19:
    case 20:
    case 21:
    case 22:
        if (pEvent->type == 0x11) {                           // 0x004a6380..83
            fort->flags10 |= 0x40000000u;                     // 0x004a6389..93 (EDI)
            CFortress_RefreshActiveStateFlags(fort);          // 0x004a6396, ECX = EDI
        }
        return;

    case 23:
    case 25:
        if (pEvent->type == 0x11) {                           // 0x004a63a2..a5
            CFortress_ClearRepairBlueprints(fort);            // 0x004a63ab..ad
            CFortress_QueueHexBuildAction(fort, &g_hexCursorX_5b9a30,
                g_pCameraController_5bde80->field9c != 0 ? 3 : 2);      // cam re-read 0x004a63b2
        }
        return;

    case 24:
    case 26:
    case 28:
    case 32:
        if (pEvent->type == 0x11)                             // 0x004a63ec..f5
            SoundPlayChannel(g_SoundMgr_5b78c8, 0xc);                 // 0x005220f0
        return;

    case 27:
        if (pEvent->type == 0x11) {                           // 0x004a6409..0c
            CFortress_ClearRepairBlueprints(fort);            // 0x004a6412..14
            CFortress_QueueHexBuildAction(fort, &g_hexCursorX_5b9a30, 4); // 0x004a6419..22
        }
        return;

    case 29:
        if (pEvent->type == 0x11) {                           // 0x004a642e..32
            CFortress_ClearRepairBlueprints(fort);            // 0x004a6434..36
            CCameraController *cam = g_pCameraController_5bde80;        // 0x004a643b
            int32_t typeIdx = cam->buildSlotIds[cam->activeBuildSlot]; // 0x004a6441..47
            const uint8_t *defRec = g_unitRecordBlock_576988
                                  + (uintptr_t)typeIdx * 0x268; // LEA 77*8 chain 644e..57
            CFortress_QueueNewUnitBuild(fort, &g_hexCursorX_5b9a30,
                                        cam->buildRotationDir, defRec); // 0x00436220
            return;
        }
        if (pEvent->type == 0x21)                             // 0x004a6479..7b
            Explore_RotateBuildFootprintForSelection();       // tail at 0x004a64f5 (audit f)
        return;

    case 30:
        if (pEvent->type == 0x11) {                           // 0x004a64ad..b1
            SoundPlayChannel(g_SoundMgr_5b78c8, 0xc);                 // 0x004a64b3..bb
            return;
        }
        if (pEvent->type == 0x21)                             // 0x004a64c7..c9
            Explore_RotateBuildFootprintForSelection();
        return;

    case 31:
        if (pEvent->type == 0x11) {                           // 0x004a6512..15
            CFortress_ClearRepairBlueprints(fort);            // 0x004a6517..19
            CFortress_QueueHexBuildAction(fort, &g_hexCursorX_5b9a30, 5); // 0x004a651e..27
        }
        return;

    default:
        return;                                               // 0x004a652c..32 (action
                                                              // types 1/2/6/0x10/0x11)
    }
}
// reply sig "83ec10a180de5b00" is 8 bytes; the hook patch is 5 (memory rule), trimmed:
// SUB ESP,0x10; MOV EAX,[0x005bde80]
RE_REPLACE_SIG(0x004a5d00, Explore_HandleMouseClickAction, "explore", "83ec10a180");

// 0x004a6ba0: __attribute__((fastcall)) x in ECX, y in EDX + stack (w, h, selectFlag),
// size 298, original RET 0xC (asm decomp/strat_all.asm 004a6ba0..004a6cc7, session 132):
// - 0x004a6ba3/bac/bb5: if [0x005fe234] != [0x005fe230] (back vs front buffer, the same
//   detail guard as menu.cpp:1031) divide the rect by the pixel-doubling factors:
//   x = (x - [0x005b6d50]) / [0x00544ea0]; w /= [0x00544ea0];
//   y = (y - [0x005b6d54]) / [0x00544ea4]; h /= [0x00544ea4] (CDQ/IDIV = signed C '/').
// - 0x004a6c00..08: NO null guard anywhere: fort = g_pCameraController_5bde80->targetFortress;
//   count = fort->componentCount cached for the loop bound (0x004a6c10 TEST / JLE exit),
//   but the slot guard RE-READS [EBX+0x3d8c] per iteration (0x004a6c1c) -> NULL slot.
// - 0x004a6c31: Comp_UpdateScreenPos(ECX = comp, even the NULL slot) at 0x00445190.
// - 0x004a6c38..82: screenPos[2] > 0; x <= screenPos[0] < x+w; y <= screenPos[1] < y+h;
//   skip if comp == comp->fortress->coreComponent or comp->ownerFortress != fort.
// - 0x004a6c84..98: selectionFlags |= selectFlag stored BEFORE the icon test (runs even
//   when obj_144 is NULL); icon test 0x004a6c96..9e; 0x004a6ca2..b0: CMP EAX,1 then
//   OR AL,0x80 (==1) else OR AL,0x40, stored as dword [icon+0x20].
void __attribute__((fastcall)) Explore_BoxSelectComponentsInScreenRect(
    int32_t x, int32_t y, int32_t w, int32_t h, uint32_t selectFlag)
{
    if (g_BackBufferSurface_5fe234 != g_pBackBuffer_5fe230) {   // 0x004a6ba3..bb
        x = (x - g_ClipLeft_5b6d50) / g_544ea0;                  // 0x004a6bbe..bd1
        w = w / g_544ea0;                                        // 0x004a6bd3..be0
        y = (y - g_ClipTop_5b6d54) / g_544ea4;                   // 0x004a6bda..bf1
        h = h / g_544ea4;                                        // 0x004a6bf5..bfc
    }

    CFortress *fort = g_pCameraController_5bde80->targetFortress;          // 0x004a6c00..08
    int32_t count = fort->componentCount;                        // 0x004a6c0a..12
    for (int32_t i = 0; i < count; i++) {
        CFortressComponent *comp =
            (i < fort->componentCount) ? fort->components3d90[i] : 0; // re-read 0x004a6c1c
        Comp_UpdateScreenPos(comp);                              // 0x004a6c33
        if (comp->screenPos[2] <= 0)                             // 0x004a6c38..40
            continue;
        if (comp->screenPos[0] < x || comp->screenPos[0] >= x + w)   // 0x004a6c42..54
            continue;
        if (comp->screenPos[1] < y || comp->screenPos[1] >= y + h)   // 0x004a6c56..6c
            continue;
        if (comp == comp->fortress->coreComponent                // 0x004a6c6e..7a
            || comp->ownerFortress != fort)                      // 0x004a6c7c..82
            continue;
        comp->selectionFlags |= selectFlag;                      // 0x004a6c84..98
        if (comp->obj_144 != 0) {                                // 0x004a6c96..9e
            *(uint32_t *)((uint8_t *)comp->obj_144 + 0x20)
                |= (selectFlag == 1) ? 0x80u : 0x40u;            // 0x004a6ca2..b0
        }
    }
}
// first 5 bytes 83 ec 08 a1 34 = SUB ESP,0x8; MOV EAX,[0x005fe234]; reply sig
// "83ec08a134e25f00" trimmed to 5 (memory rule):
RE_REPLACE_SIG(0x004a6ba0, Explore_BoxSelectComponentsInScreenRect, "explore", "83ec08a134");

// 0x004a6b30: __cdecl, RET 0, size 97 (asm decomp/strat_all.asm 004a6b30..004a6b90,
// session 132; menu.cpp's Explore_SelectAllComps caller, one CALL at 0x004e5a72 in
// Input_ProcessGameHotkeys): select ALL components of the viewed fortress.
// - 0x004a6b30..36: cam = [0x005bde80] DEREFERENCED with NO null guard (audit fix);
//   fort = cam->targetFortress; only fort is TESTed (0x004a6b38 JZ -> RET at 0x004a6b8f).
// - count = fort->componentCount cached as the loop bound at 0x004a6b3c (TEST ESI 0x004a6b44,
//   JLE skips); the slot guard RE-READS [EDX+0x3d8c] per iteration (0x004a6b55) -> NULL
//   slot; NO null guard on the component (0x004a6b6a derefs straight away, audit fix).
// - 0x004a6b6a..72: selectionFlags |= 1; 0x004a6b78..84: icon = obj_144, if non-NULL
//   dword [icon+0x20] |= 0x80 (EBX=1, EDI=0x80 hoisted constants).
void __cdecl Explore_SelectAllPlayerComponents(void)
{
    CFortress *fort = g_pCameraController_5bde80->targetFortress;         // 0x004a6b30..36
    if (fort == 0)                                              // 0x004a6b38..3a
        return;
    int32_t count = fort->componentCount;                       // 0x004a6b3c (ESI bound)
    for (int32_t i = 0; i < count; i++) {
        CFortressComponent *comp =
            (i < fort->componentCount) ? fort->components3d90[i] : 0; // re-read 0x004a6b55
        comp->selectionFlags |= 1;                              // 0x004a6b6a..72
        if (comp->obj_144 != 0)                                 // 0x004a6b78..80
            *(uint32_t *)((uint8_t *)comp->obj_144 + 0x20) |= 0x80; // 0x004a6b82..84
    }
}
// first 5 bytes a1 80 de 5b 00 = MOV EAX,[0x005bde80] (reply sig already 5):
RE_REPLACE_SIG(0x004a6b30, Explore_SelectAllPlayerComponents, "explore", "a180de5b00");

// 0x004a69a0: __cdecl, RET 0, size 102 (asm decomp/strat_all.asm 004a69a0..004a6a05,
// session 132; one caller, 0x004d081e in Render_MasterFrameUpdate): clear the temporary hover-
// selection bit and the HUD bracket hover bit on every component of every fortress.
// - 0x004a69a0..a8: g_pEntityListHead_574c80 NULL-checked; walk fort->next (0x004a69fb MOV EDX,[EDX]).
// - count cached in ESI per fortress (0x004a69b8..c2 TEST/JLE skip); slot guard RE-READS
//   [EDX+0x3d8c] per iteration (0x004a69c4) -> NULL slot; NO null guard on the component
//   itself (0x004a69d9 derefs even the NULL slot - the reply's `if (pComp)` guard is
//   invented; audit STEP-2 tagged this fn "OK" but the asm shows it, so it is dropped).
// - 0x004a69d9..e1: MOV EBP,[EAX+0x15c]; AND EBP,EBX with MOV EBX,0xfffd at
//   0x004a69ae (imm32 0x0000fffd seen THIS session, T17a selftest FAIL differential):
//   the dword AND clears bits 1 AND 16-31 -> the upper halfword of selectionFlags is
//   zeroed too (original code quirk; the earlier "0xfffffffd" reading was wrong).
//   The icon obj_144 IS null-checked (0x004a69e7..ef); its mask is
//   MOV EDI,0xffffffbf at 0x004a69b3 (real ~0x40), dword [icon+0x20] &= EDI (0x004a69f3).
void __cdecl Explore_ClearHoverSelectionFlags(void)
{
    for (CFortress *fort = g_pEntityListHead_574c80; fort != 0; fort = fort->next) { // 0x004a69a0..a8
        int32_t count = fort->componentCount;                              // 0x004a69b8
        for (int32_t i = 0; i < count; i++) {
            CFortressComponent *comp =
                (i < fort->componentCount) ? fort->components3d90[i] : 0;  // re-read 0x004a69c4
            comp->selectionFlags &= 0x0000fffdu;                           // 0x004a69d9..e1, EBX=0xfffd (0x004a69ae) - clears bits 1 AND 16..31, original quirk
            if (comp->obj_144 != 0)                                        // 0x004a69e7..ef
                *(uint32_t *)((uint8_t *)comp->obj_144 + 0x20) &= ~0x40u;  // 0x004a69f1..f3
        }
    }
}
// first 5 bytes 8b 15 80 4c 57 = MOV EDX,[0x00574c80]; reply sig "8b15804c5700" trimmed:
RE_REPLACE_SIG(0x004a69a0, Explore_ClearHoverSelectionFlags, "explore", "8b15804c57");

// 0x004a6900: __cdecl, RET 0, size 149 (asm decomp/strat_all.asm 004a6900..0x004a6994,
// session 132; callers 0x00472337/0x004723ee in GraphicsEngine_Render3DOverlaysAndBlitViewport): walk all fortresses,
// recount fort->selectedCount1b30 and draw firing arcs / shields for selected components
// (or for all stateFlags&2 components when the range-ring global is on).
// - 0x004a6901..09: g_pEntityListHead_574c80 NULL-checked; walk fort->next (0x004a698a).
// - per fortress (0x004a6914): count cached in EBP for the loop bound, [ESI+0x1b30] = 0
//   (0x004a691a); active-fortress test compares against [[0x005bde80]] with NO null guard
//   on the camera (0x004a6924..2b, audit fix); TEST EBP/JLE skips the inner loop.
// - slot guard RE-READS [ESI+0x3d8c] per iteration (0x004a6933) -> NULL slot, NO comp
//   null guard (0x004a6948 TEST byte [ECX+0x15c],3 derefs NULL slots).
// - selected (selectionFlags&3 != 0, byte test at 0x004a6948): selectedCount1b30++
//   (0x004a6951..58), then byte [comp+0x438] & 2 (0x004a695e..66) -> draw.
// - not selected: g_bShowRangeRings_5b9cd0 (0x004a696a) then the same byte test
//   (0x004a6973..79) -> draw.
// - draw call (0x004a697b..80): ECX = comp still, MOV EDX,0x005b3a80 IMMEDIATE (audit fix:
//   the ADDRESS 0x005b3a80 = software render ctx, not its deref), CALL 0x004736f0.
void __cdecl Explore_RenderAllComponentShieldsAndFiringArcs(void)
{
    CFortress *fort = g_pEntityListHead_574c80;                               // 0x004a6901..09
    if (fort == 0)                                                  // 0x004a6907..09
        return;
    do {
        int32_t count = fort->componentCount;                       // 0x004a6914 (EBP bound)
        fort->selectedCount1b30 = 0;                                // 0x004a691a
        if (fort == g_pCameraController_5bde80->targetFortress) {             // 0x004a6924..2b
            for (int32_t i = 0; i < count; i++) {                   // TEST/JLE 0x004a692f..31
                CFortressComponent *comp =
                    (i < fort->componentCount) ? fort->components3d90[i] : 0; // 0x004a6933
                if (comp->selectionFlags & 3) {                     // 0x004a6948
                    fort->selectedCount1b30++;                      // 0x004a6951..58
                    if (comp->stateFlags & 2)                       // 0x004a695e..66
                        CFortressComponent_RenderActiveFiringArcAndShield(
                            comp, g_SoftwareRenderCtx);             // 0x004a697b..80
                } else if (g_bShowRangeRings_5b9cd0 != 0            // 0x004a696a..71
                           && (comp->stateFlags & 2)) {             // 0x004a6973..79
                    CFortressComponent_RenderActiveFiringArcAndShield(
                        comp, g_SoftwareRenderCtx);                 // 0x004a697b..80
                }
            }
        }
        fort = fort->next;                                          // 0x004a698a
    } while (fort != 0);
}
// first 5 bytes 56 8b 35 80 4c = PUSH ESI; MOV ESI,[0x00574c80]; reply sig
// "568b35804c5700" trimmed to 5 (memory rule):
RE_REPLACE_SIG(0x004a6900, Explore_RenderAllComponentShieldsAndFiringArcs, "explore", "568b35804c");

// 0x00472760 (CFortressComponent_RenderPowerGridConduits, name per digest:2110): not
// rebuilt; thiscall this in ECX + colour in EDX + ONE stack colour, original RET 4
// (fnctx "RET 0x4"; site 0x004a6a9b..a0 = PUSH EBX / XOR EDX / MOV ECX,ESI / CALL).
// GCC cannot express ECX+EDX+one stack arg with callee pop, so use the naked-stub
// pattern of fastkey.cpp:100 (entry stack: [ESP]=ret, +4=comp, +8=edx, +12=stack).
__attribute__((naked)) static void CFortressComponent_RenderPowerGridConduits(
    CFortressComponent *comp, int32_t edxColor, int32_t stackColor)
{
    (void)comp; (void)edxColor; (void)stackColor;
#ifdef STRAT_STANDALONE
    // M127i-1: no operand in a naked function: GCC loaded the target into EDX
    // and "movl 12(%esp), %edx" overwrote it, so the call went to the colour
    // argument. Load the generated pointer by symbol instead: nm
    // build/strat_re.exe "R _strat_re_callee_0x00472760" (world.cpp hook).
    // No operands -> basic asm, single % like the proxy body below.
    __asm__ volatile(
        "pushl 12(%esp)\n\t"          // stack colour   (0x004a6a9b PUSH EBX)
        "movl 8(%esp), %ecx\n\t"      // comp     (entry +4, now +8)  (0x004a6a9e MOV ECX,ESI)
        "movl 12(%esp), %edx\n\t"     // EDX colour (entry +8, now +12) (0x004a6a9c XOR EDX,EDX)
        "movl _strat_re_callee_0x00472760, %eax\n\t"
        "call *%eax\n\t"              // original pops its 4 stack bytes (RET 4)
        "ret\n\t");
#else
    __asm__ volatile(
        "pushl 12(%esp)\n\t"          // stack colour   (0x004a6a9b PUSH EBX)
        "movl 8(%esp), %ecx\n\t"      // comp     (entry +4, now +8)  (0x004a6a9e MOV ECX,ESI)
        "movl 12(%esp), %edx\n\t"     // EDX colour (entry +8, now +12) (0x004a6a9c XOR EDX,EDX)
        "movl $0x00472760, %eax\n\t"  // absolute target: a rel32 "call 0x.." breaks when ASLR rebases the DLL (W11 s5)
        "call *%eax\n\t"         // original pops its 4 stack bytes (RET 4)
        "ret\n\t");
#endif
}

// 0x004a6a10: __cdecl, RET 0, size 281 (asm decomp/strat_all.asm 004a6a10..0x004a6b28,
// session 132; callers: 0x0043172b in Fortress_RenderRockMeshAndShadow and 0x004a65c8 inside this file's
// rebuild of 0x004a65b0): draw selection/power-grid conduit beams on the ACTIVE fortress
// and step the power-pulse state machine (+0x1ac) + conduit pulse propagation.
// - 0x004a6a13..2b: cam = [0x005bde80] dereferenced with NO null guard (audit fix):
//   bMode3 = SETZ(cam->mode38 == 3) kept as dword [ESP+0x10]; fort = cam->targetFortress;
//   ONLY fort is null-checked (0x004a6a2f JZ -> RET at 0x004a6b21).
// - pass 1 (0x004a6a37..61): count cached (CMP EDX,EBX / JLE skip); slot guard RE-READS
//   [EDI+0x3d8c] (0x004a6a43) -> NULL slot; powerTimer1a8 = 0 stored for EVERY slot
//   including NULL (0x004a6a59, no comp guard - audit fix).
// - pass 2 (0x004a6a63..71): count re-read, cached as the loop bound at [ESP+0x14];
//   same re-reading slot guard (0x004a6a77), no comp guard.
//   (a) selectionFlags&3 (byte test 0x004a6a8c) OR bMode3 -> conduits draw (0x004a6a9b..a0).
//   (b) SIGNED (int32)pulseState1ac > 0 (0x004a6aa5 JLE - so the 0xFFFFFFFF "off" value
//       skips; field is uint32_t, cast needed): draw again; if pulseState1ac == 2
//       (0x004a6ab7..be): EAX = comp->conduits544 WITHOUT null guard (0x004a6ac0, audit
//       fix); n = count cached (0x004a6ac6, JLE skip); sub-slot guard RE-READS [ESI+0x544]
//       and compares against [ECX+0x4] per iteration (0x004a6acf..d8) -> NULL sub;
//       sub->pulseState1ac read WITHOUT guard (0x004a6ae4, audit fix); ==0 -> store 5.
//   (c) 0x004a6afb..b02: pulseState1ac-- (DEC+store, flags from the store); result == 0 ->
//       store 0xFFFFFFFF (the "off" value pass 2 (b) treats as <= 0).
void __cdecl Explore_RenderActiveFortressOverlays(void)
{
    CCameraController *cam = g_pCameraController_5bde80;                 // 0x004a6a13 (no guard)
    int32_t bMode3 = (cam->mode38 == 3) ? 1 : 0;               // 0x004a6a1c..26 SETZ
    CFortress *fort = cam->targetFortress;                     // 0x004a6a24
    if (fort == 0)                                             // 0x004a6a2f..31
        return;

    int32_t count = fort->componentCount;                      // 0x004a6a37 (cached bound)
    for (int32_t i = 0; i < count; i++) {
        CFortressComponent *comp =
            (i < fort->componentCount) ? fort->components3d90[i] : 0; // re-read 0x004a6a43
        comp->powerTimer1a8 = 0;                               // 0x004a6a59 (NULL slot too)
    }

    count = fort->componentCount;                              // 0x004a6a63 ([ESP+0x14])
    for (int32_t i = 0; i < count; i++) {
        CFortressComponent *comp =
            (i < fort->componentCount) ? fort->components3d90[i] : 0; // re-read 0x004a6a77
        if ((comp->selectionFlags & 3) != 0 || bMode3 != 0)    // 0x004a6a8c..99
            CFortressComponent_RenderPowerGridConduits(comp, 0, 0); // 0x004a6a9b..a0
        if ((int32_t)comp->pulseState1ac > 0) {                // 0x004a6aa5..ab signed
            CFortressComponent_RenderPowerGridConduits(comp, 0, 0); // 0x004a6aad..b2
            if (comp->pulseState1ac == 2) {                    // 0x004a6ab7..be
                CComponentConduits *cond = comp->conduits544;  // 0x004a6ac0 (no guard)
                int32_t n = cond->count;                       // 0x004a6ac6 (cached)
                for (int32_t k = 0; k < n; k++) {
                    CComponentConduits *c2 = comp->conduits544; // re-read 0x004a6acf
                    CFortressComponent *sub =
                        (k < c2->count) ? c2->list[k] : 0;      // 0x004a6ad5..e2
                    if (sub->pulseState1ac == 0)               // 0x004a6ae4 (no guard)
                        sub->pulseState1ac = 5;                // 0x004a6aec
                }
            }
            comp->pulseState1ac -= 1;                          // 0x004a6afb..b02
            if (comp->pulseState1ac == 0)
                comp->pulseState1ac = 0xFFFFFFFFu;             // 0x004a6b0a (-1)
        }
    }
}
// reply sig "83ec08a180de5b00" is 8 bytes; SUB ESP,8; MOV EAX,[0x005bde80] -> trim to 5
// (same 5 bytes as the 0x004a5d00 head had earlier; check_hooks keys on the VA, not the sig):
RE_REPLACE_SIG(0x004a6a10, Explore_RenderActiveFortressOverlays, "explore", "83ec08a180");

// ---- I36 chunk 10: callees of Explore_RenderCursorOrPlacementPreview (0x004a65b0) ----
// 0x00486170: size 3, RET 4 (fnctx) = a bare `ret 4` stub; thiscall(state, int) (site
// 0x004a65f0 PUSH EDI / CALL, callee pops the arg, 0x004a65f6..f9 POPx4 restore the
// prologue). Reply name CUiTreeNode_NoOpStub.
#define CUiTreeNode_NoOpStub \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *, int32_t), 0x00486170) // RET 4
// 0x0048a950: thiscall(scrollbar node) RET 0 (no pushes at 0x004a6620/3d/4d; uses
// timeGetTime; reply name).
#define CUiScrollBar_UpdateContinuousScrollAndDrag \
    RE_FUNC(void (__attribute__((thiscall)) *)(CUIWindow *), 0x0048a950)     // RET 0
// 0x0043dac0: thiscall(fort) RET 0 (name canonical per digest:1306).
#define Footprint_RenderPlacementHexHighlights \
    RE_FUNC(void (__attribute__((thiscall)) *)(CFortress *), 0x0043dac0)     // RET 0
// 0x0043d850 (digest:2358 name) / 0x0043a690: thiscall(fort) + stack (hex coord ptr,
// rotation, unit def record), RET 0xC each (fnctx) - matches GCC thiscall. 0x0043a690's
// canonical name is CFortress_RenderPlacementPowerConduits per digest:1295, which REFUTED
// the reply's "RecalculateUnitAdjacencyBonuses" claim (it draws the placement power-
// conduit preview beams at 0x0043a989..ab3c).
#define Footprint_RenderGhostUnitModel \
    RE_FUNC(void (__attribute__((thiscall)) *)(CFortress *, void *, int32_t, const void *), 0x0043d850) // RET 0xC
#define CFortress_RenderPlacementPowerConduits \
    RE_FUNC(void (__attribute__((thiscall)) *)(CFortress *, void *, int32_t, const void *), 0x0043a690) // RET 0xC
// 0x004759c0 (HexOverlay_RenderColored3DHex, name per digest:2121): ECX = fortress,
// EDX = 0x005b9a30 IMMEDIATE (the hex coord pair; digest:1306 flagged Ghidra dropping
// both register args), stack (0, colorIdx), RET 8 (fnctx). ECX+EDX+stack args with
// callee pop are not expressible as a C prototype -> naked stub (fastkey.cpp:100
// pattern); EDX is the same immediate at all 8 call sites, so it is baked in.
__attribute__((naked)) static void HexOverlay_RenderColored3DHex(
    CFortress *fort, int32_t stackZero, int32_t colorIdx)
{
    (void)fort; (void)stackZero; (void)colorIdx;
    // entry stack: [ESP]=ret, +4=fort, +8=stackZero, +12=colorIdx
#ifdef STRAT_STANDALONE
    // M127i-1: no operand in a naked function: GCC loaded the target into a
    // register and "movl $0x005b9a30, %edx" overwrote EDX, so the call went to
    // the coord-pair data. Load the generated pointer by symbol instead: nm
    // build/strat_re.exe "R _strat_re_callee_0x004759c0" (world.cpp hook).
    // No operands -> basic asm, single % like the proxy body below.
    __asm__ volatile(
        "pushl 12(%esp)\n\t"          // colour index (PUSH 7/6/5/3/2/1 at the sites)
        "pushl 12(%esp)\n\t"          // 0 (entry +8, now +12)  (0x004a6866 PUSH 0)
        "movl $0x005b9a30, %edx\n\t"  // hex coord pair (0x004a6868 MOV EDX,0x5b9a30)
        "movl 12(%esp), %ecx\n\t"     // fortress (entry +4, now +12) (0x004a686d MOV ECX,[EAX])
        "movl _strat_re_callee_0x004759c0, %eax\n\t"
        "call *%eax\n\t"              // RET 8 pops the two pushes
        "ret\n\t");
#else
    __asm__ volatile(
        "pushl 12(%esp)\n\t"          // colour index (PUSH 7/6/5/3/2/1 at the sites)
        "pushl 12(%esp)\n\t"          // 0 (entry +8, now +12)  (0x004a6866 PUSH 0)
        "movl $0x005b9a30, %edx\n\t"  // hex coord pair (0x004a6868 MOV EDX,0x5b9a30)
        "movl 12(%esp), %ecx\n\t"     // fortress (entry +4, now +12) (0x004a686d MOV ECX,[EAX])
        "movl $0x004759c0, %eax\n\t"  // absolute target: a rel32 "call 0x.." breaks when ASLR rebases the DLL (W11 s5)
        "call *%eax\n\t"         // RET 8 pops the two pushes
        "ret\n\t");
#endif
}
// 3D unit-placement preview flag (cleared 0x004a65cd, set 0x004a680b; reply
// "g_bUnitPreviewActive").

// 0x004a65b0: __attribute__((fastcall)) action/cursor type in ECX, RET 0, size 713 (asm
// decomp/strat_all.asm 004a65b0..004a6878 + the 32-entry jump table 0x004a687c read via
// Ghidra read_memory THIS session; callers 0x004a4f55/7c and 0x004a4fe0 in the rebuilt
// Explore_UpdatePlayerInputAndCursor). Jump-table decoding (index = type-1):
//   types 1/2/8 and >0x20 -> exit at 0x004a6874; cursor-1 body 0x004a669f serves 4,6,9,10,
//   15,16,17; cursor-4 body 0x004a66db serves 11,12,13,14,21 (so Ghidra's caseD_12/13/14
//   labels are misleading - bodies 0x004a66ae/bd/cc with cursors 7/5/6 are types 18 /
//   19+22 / 20; type 21 -> cursor 4 per the table, matching the audit); hex overlay 23
//   (c1,7) 24 (c2,3) 25 (c1,6) 26 (c2,2) 27 (c1,5) 28 (c2,1) 31 (c1,5) 32 (c2,1);
//   29 ghost preview, 30 placement hexes.
// - 0x004a65b0..26: cam = [0x005bde80] dereferenced with NO null guard (audit);
//   ESI = cam->targetFortress cached ONCE (only cases 29/30 use it); if mode38 == 3 and
//   type != 0x1d: overlays (0x004a6a10) + preview flag = 0.
// - hex cases load the fortress FRESH from [0x005bde80]->targetFortress at each site
//   (0x004a6705/3b/71/83a and tail 0x004a6861), NOT the cached ESI.
// - case 5 node pick: multiplayer byte 0x005b8868 && !byte [0x005b78d0+0x16] -> node2
//   (0x005b6eb8); else cam re-read, mode38 == 0 -> node1 (0x005b6eb0) else node2.
// - case 7: min/max clamp 0x004a6666..81 then box-select(minx, miny, dx, dy, 2) - the
//   audit's (x, y, dx, dy) fix, ECX/EDX carry the MIN corner, EDI/ESI the abs deltas.
// - case 29 def pointer: LEA chain 9x -> 19x -> 77x -> *8 + 0x00576988 = typeIdx*0x268
//   (0x004a67b0..b9), cam re-read before each of the two calls (0x004a679d/67d4).
void __attribute__((fastcall)) Explore_RenderCursorOrPlacementPreview(int32_t actionType)
{
    CCameraController *cam = g_pCameraController_5bde80;                 // 0x004a65b0 (no guard)
    CFortress *entryFort = cam->targetFortress;                // ESI 0x004a65b8 (cases 29/30)
    if (cam->mode38 == 3 && actionType != 0x1d) {              // 0x004a65bd..c6
        Explore_RenderActiveFortressOverlays();                // 0x004a65c8
        g_bInspectorHotkeys_5b6eb4 = 0;                       // 0x004a65cd
    }

    switch (actionType) {                                      // LEA -1 / CMP 0x1f 0x004a65d7..dd
    case 3:
        CUiTreeNode_NoOpStub((void *)g_pGameModeState_5b78d0, actionType); // 0x004a65ea..f1
        return;
    case 4: case 6: case 9: case 10: case 15: case 16: case 17:
        Cursor_SetActiveCursor(1);                             // 0x004a669f (7 aliased types)
        return;
    case 5:
        Cursor_SetActiveCursor(1);                             // 0x004a65fb
        if (g_bMultiplayerMode_5b8868 != 0                     // 0x004a6605..0c
            && g_pGameModeState_5b78d0[0x16] == 0)             // 0x004a660e..18
            CUiScrollBar_UpdateContinuousScrollAndDrag(g_pUiScrollBarNode2_5b6eb8); // 0x004a661a
        else if (g_pCameraController_5bde80->mode38 == 0)                // cam RE-READ 0x004a662a..35
            CUiScrollBar_UpdateContinuousScrollAndDrag(g_pUiScrollBarNode1_5b6eb0); // 0x004a6637
        else
            CUiScrollBar_UpdateContinuousScrollAndDrag(g_pUiScrollBarNode2_5b6eb8); // 0x004a6647
        return;
    case 7: {
        int32_t curX = g_CursorX_5b7874;                       // 0x004a6657..5d
        int32_t left = g_nBoxSelectStartX_5b7a54;
        int32_t dx = curX - left;                              // JNS/NEG 0x004a6666..6c
        if (dx < 0) { dx = -dx; left = curX; }                 //   EBP = min pair, EDI = |d|
        int32_t curY = g_CursorY_5b7878;                       // 0x004a666e..73
        int32_t top = g_nBoxSelectStartY_5b7a58;
        int32_t dy = curY - top;                               // 0x004a667b..81
        if (dy < 0) { dy = -dy; top = curY; }
        Cursor_SetActiveCursor(1);                             // 0x004a6683..88
        Explore_BoxSelectComponentsInScreenRect(left, top, dx, dy, 2); // ECX/EDX = MIN corner
        return;                                                //   (audit fix, table + asm)
    }
    case 11: case 12: case 13: case 14: case 21:
        Cursor_SetActiveCursor(4);                             // body 0x004a66db; the table
        return;                                                //   aliases all 5 types here
    case 18:
        Cursor_SetActiveCursor(7);                             // body 0x004a66ae (Ghidra
        return;                                                //   label caseD_12 is wrong)
    case 19: case 22:
        Cursor_SetActiveCursor(5);                             // body 0x004a66bd
        return;
    case 20:
        Cursor_SetActiveCursor(6);                             // body 0x004a66cc
        return;
    case 23:
        Cursor_SetActiveCursor(1);                             // 0x004a66ea + PUSH 7 -> tail
        HexOverlay_RenderColored3DHex(g_pCameraController_5bde80->targetFortress, 0, 7);
        return;
    case 24:
        Cursor_SetActiveCursor(2);                             // 0x004a66fb inline PUSH 3/0
        HexOverlay_RenderColored3DHex(g_pCameraController_5bde80->targetFortress, 0, 3);
        return;
    case 25:
        Cursor_SetActiveCursor(1);                             // 0x004a6720 + PUSH 6 -> tail
        HexOverlay_RenderColored3DHex(g_pCameraController_5bde80->targetFortress, 0, 6);
        return;
    case 26:
        Cursor_SetActiveCursor(2);                             // 0x004a6731 inline PUSH 2/0
        HexOverlay_RenderColored3DHex(g_pCameraController_5bde80->targetFortress, 0, 2);
        return;
    case 27:
        Cursor_SetActiveCursor(1);                             // 0x004a6756 + PUSH 5 -> tail
        HexOverlay_RenderColored3DHex(g_pCameraController_5bde80->targetFortress, 0, 5);
        return;
    case 28:
        Cursor_SetActiveCursor(2);                             // 0x004a6767 inline PUSH 1/0
        HexOverlay_RenderColored3DHex(g_pCameraController_5bde80->targetFortress, 0, 1);
        return;
    case 29: {
        Cursor_SetActiveCursor(1);                             // 0x004a678c..91
        Footprint_RenderPlacementHexHighlights(entryFort);     // 0x004a6798 ECX = cached ESI
        CCameraController *c2 = g_pCameraController_5bde80;              // cam RE-READ 0x004a679d
        const uint8_t *defRec = g_unitRecordBlock_576988    // LEA 9x/19x/77x/*8 chain
            + (uintptr_t)c2->buildSlotIds[c2->activeBuildSlot] * 0x268; // = 0x268 * typeIdx
        Footprint_RenderGhostUnitModel(entryFort, &g_hexCursorX_5b9a30,
                                       c2->buildRotationDir, defRec);   // 0x004a67cf RET 0xC
        c2 = g_pCameraController_5bde80;                                 // cam RE-READ 0x004a67d4
        defRec = g_unitRecordBlock_576988
            + (uintptr_t)c2->buildSlotIds[c2->activeBuildSlot] * 0x268;
        CFortress_RenderPlacementPowerConduits(entryFort, &g_hexCursorX_5b9a30,
                                               c2->buildRotationDir, defRec); // 0x004a6806
        g_bInspectorHotkeys_5b6eb4 = 1;                       // 0x004a680b
        return;
    }
    case 30:
        Cursor_SetActiveCursor(2);                             // 0x004a681a
        Footprint_RenderPlacementHexHighlights(entryFort);     // 0x004a6826 ECX = cached ESI
        return;
    case 31:
        Cursor_SetActiveCursor(1);                             // 0x004a6830 inline PUSH 5/0
        HexOverlay_RenderColored3DHex(g_pCameraController_5bde80->targetFortress, 0, 5);
        return;
    case 32:
        Cursor_SetActiveCursor(2);                             // 0x004a6855 + PUSH 1 -> tail
        HexOverlay_RenderColored3DHex(g_pCameraController_5bde80->targetFortress, 0, 1);
        return;
    default:
        return;                                                // 0x004a6874 (types 1/2/8, >0x20)
    }
}
// first 5 bytes a1 80 de 5b 00 = MOV EAX,[0x005bde80] (reply sig already 5):
RE_REPLACE_SIG(0x004a65b0, Explore_RenderCursorOrPlacementPreview, "explore", "a180de5b00");

// ---------------------------------------------------------------------------
// I36 chunk 16 (session 133): the matrix / hex-grid helpers of M050.
//
// 0x004a6e30 CMatrix4x4_TransformPoint3D: MSVC __fastcall ECX = matrix, EDX =
// input point, one stack arg (out point), RET 0x4 (asm 004a6e30..004a6e99,
// 108 B; exit c2 04 00 at 0x004a6e99). Reads m at +0x00..+0x38 (skips +0x0c,
// +0x1c, +0x2c, +0x3c) and the point at [EDX+0]/+4/+8, writes [EAX+0]/+4/+8
// with EAX = [ESP+0x4] (0x004a6e48). Both callers (0x00473e1a, 0x00473e2a) are
// still original code, so the patched VA keeps the exact ABI. Layout and names
// already documented in mathtypes.h:29-38; fnctx callers: none in src/.
void __attribute__((fastcall)) CMatrix4x4_TransformPoint3D(
    const CMatrix4x4 *pMatrix, const Vec3f *pInVec, Vec3f *pOutVec)
{
    // M144-10 (session 591): the OLD left-to-right float expression grouped the adds
    // differently than the asm. x87expr 0x004a6e30 (THIS session):
    //   004a6e51 [EAX]:float = (((([ECX + 0x10]:float * [EDX + 0x4]:float) + ([ECX + 0x20]:float * [EDX + 0x8]:float)) + ([EDX]:float * [ECX]:float)) + [ECX + 0x30]:float);
    // i.e. y-term + z-term FIRST (FADDP 0x004a6e44), then + x-term (0x004a6e4c), then +
    // row3, with ONE float32 rounding at each FSTP (004a6e51/004a6e73/0x004a6e96).
    // float*float products are exact in the 80-bit chain, so only the ADD grouping matters
    // - a cancellation of x*m[0][c] against y*m[1][c] (2^70 terms, z-term 1) changed the
    // result with the old grouping. Long double chain + single (float) store mirrors it.
    const long double x = pInVec->x, y = pInVec->y, z = pInVec->z;
    pOutVec->x = (float)(((pMatrix->m[1][0] * y + pMatrix->m[2][0] * z)
                          + x * pMatrix->m[0][0]) + pMatrix->m[3][0]);
    pOutVec->y = (float)(((pMatrix->m[1][1] * y + pMatrix->m[2][1] * z)
                          + x * pMatrix->m[0][1]) + pMatrix->m[3][1]);
    pOutVec->z = (float)(((pMatrix->m[1][2] * y + pMatrix->m[2][2] * z)
                          + x * pMatrix->m[0][2]) + pMatrix->m[3][2]);
}
// first 5 bytes d9 41 10 d9 41 = FLD [ECX+0x10]; FLD [ECX+0x20] (reply sig was 6
// bytes "d94110d94120", trimmed per the 5-byte rule):
RE_REPLACE_SIG(0x004a6e30, CMatrix4x4_TransformPoint3D, "explore", "d94110d941");

// ---------------------------------------------------------------------------
// 0x004a6fe0 HexGrid_AxialHexToLocalPos: fastcall ECX = int32 axial[2]
// (axial[0] = col, axial[1] = row), EDX = Vec3f *out, RET 0 (asm
// 004a6fe0..004a703b, 92 B: PUSH ECX/POP ECX keeps EDX = out; stores
// [EDX+0x4] = 0 with an INTEGER store at 0x004a7013, so out.y is exactly +0.0f;
// FILD [ECX] col, FILD [ECX+0x4] row as SIGNED ints; the odd-row shift uses
// FILD of the AND EAX,1 result). Only caller is the ORIGINAL 0x004759e6 inside
// HexOverlay_RenderColored3DHex 0x004759c0 (reached via the naked wrapper from
// case 23..28/31/32 above), so the patched VA must keep this ABI exactly.
// Constants: 2.51f [0x0053cf98], 32.0f [0x0053cfc8] (read_memory 00 00 00 42
// this session), col-const [0x005b85d8], z-base [0x005b7880], z-step
// [0x005bd4f4] (last three are runtime .data, zero in the image).
// Reply "g_fHexGridConst1/2/3" = g_fHexColConst_5b85d8 / g_fHexZBase_5b7880 /
// g_fHexZStep_5bd4f4 (already named here at lines 795-796/436/290-291).
// M142-fix-3: everything stays 80-bit until ONE FSTP per output: FILD col (exact),
// FMUL 2.51 (004a6ff3), FMUL K (004a7001), FMUL 32.0 (004a7009), FADDP (004a7011),
// FSUBP (004a701a), FSTP [EDX] (004a701c); z: FILD row, FMUL 32.0, FMUL ZS, FSUBP,
// FSTP [EDX+8] (004a7037). long double locals so -ffloat-store cannot round the
// products/sums early (FILD ints -> (long double) int is exact).
void __attribute__((fastcall)) HexGrid_AxialHexToLocalPos(
    const int32_t *pHex, Vec3f *pOutPos)
{
    pOutPos->x = (long double)pHex[0] * g_f2p51_53cf98
               + (long double)(pHex[1] & 1) * g_fHexColConst_5b85d8
               - (long double)g_fHexColConst_5b85d8 * g_f32_53cfc8;
    pOutPos->y = 0.0f;
    pOutPos->z = (long double)g_fHexZBase_5b7880 * g_f32_53cfc8
               - (long double)pHex[1] * g_fHexZStep_5bd4f4;
}
// first 5 bytes 51 8b 41 04 db = PUSH ECX; MOV EAX,[ECX+4]; (reply sig 6 bytes
// "518b4104db01" trimmed):
RE_REPLACE_SIG(0x004a6fe0, HexGrid_AxialHexToLocalPos, "explore", "518b4104db");

// ---------------------------------------------------------------------------
// 0x004a6cd0 CMatrix4x4_ProjectPointToScreen: MSVC __fastcall ECX = matrix,
// EDX = world point, then TWO stack args, RET 0x8 (exit c2 08 00 at
// 0x004a6dfd/e1e; asm 004a6cd0..0x004a6e1e, 337 B). The stack order was
// audited against the pushes: ESI = [ESP+0x28] loaded at 0x004a6cf5 BEFORE
// PUSH EDI, i.e. ESP0+0x08 = 4th param = viewport (read +0x04/+0x08/+0x0c/
// +0x10 at 0x004a6cfd-f9, 0x004a6dbd); EDI = [ESP+0x28] AFTER PUSH EDI
// (0x004a6dc0, and [EAX] in the failure tail at 0x004a6e00 before its POP EDI)
// = ESP0+0x04 = 3rd param = pOutScreen. So the original order is
// (matrix, worldVec, OUT, VIEWPORT) - the reply's header had them reversed,
// the audit's STEP 3 fix is correct; the existing RE_FUNC macros
// (component.cpp:59, sky.h:358) already used this order.
// width/height are halved by unsigned SHR (0x004a6d05/13) then FILD as a
// zero-extended qword. cw = row3 dot (m+0x0c/0x1c/0x2c/0x3c); compared with
// 1.0f at [0x0053cfec] (read_memory this session) via FCOMP/FNSTSW/TEST AH,1
// -> the clamp branch runs when cw < 1.0f OR cw is NaN (C3/C0 set), which C
// spells `!(cw >= 1.0f)`. Clamp tail 0x004a6e00 stores x=viewport+4,
// y=viewport+8, z=-1. Success: FDIV cw (NOT reciprocal-mul), x = ftol(cx/cw*
// halfW + halfW) + viewport.x; y = ftol(halfH - (cy/cw*halfH/[0x005587dc]))
// + viewport.y; z = ftol(cz/cw * 65536.0f [0x0053cff0], read_memory
// 00 00 80 47). [0x005587dc] = 1.0f here (canonical name
// g_ClipBound_005587dc, src/data/globals.h:130; reply called it g_fD3DAspectY;
// docs/widescreen_research.md:413 notes it is kept 1.0). ftol = CALL
// 0x005283d0 (__ftol, MSVC truncation; in-range here). 33 callers (component/
// sky/footprint code) stay RE_FUNC/C-call through the patched VA - ABI kept.
#pragma pack(push, 1)
struct ViewportInfo {          // the record at g_ViewportParams 0x005b71a8 /
    uint32_t unk00;            // kViewportA (component.cpp:107); +0x00 unused
    int32_t  x;                // +0x04 (read at 0x004a6dbd / 0x004a6e04)
    int32_t  y;                // +0x08 (0x004a6de3 / 0x004a6e0a)
    int32_t  width;            // +0x0c (SHR 1 at 0x004a6d05)
    int32_t  height;           // +0x10 (SHR 1 at 0x004a6d13)
};
#pragma pack(pop)
static_assert(offsetof(ViewportInfo, x) == 0x04, "ViewportInfo::x");
static_assert(offsetof(ViewportInfo, y) == 0x08, "ViewportInfo::y");
static_assert(offsetof(ViewportInfo, width) == 0x0c, "ViewportInfo::width");
static_assert(offsetof(ViewportInfo, height) == 0x10, "ViewportInfo::height");


void __attribute__((fastcall)) CMatrix4x4_ProjectPointToScreen(
    const CMatrix4x4 *pMatrix, const Vec3f *pWorldVec,
    int32_t *pOutScreen, const ViewportInfo *pViewport)
{
    // Q18 (work log 11.67), from x87expr.py 0x004a6cd0: halfW is FILDed and stays in
    // ST (80-bit); halfH is FSTPed to dword [ESP+0xc] (004a6d21). Each dot product is
    // ((m[1]*y + m[2]*z) + m[0]*x) + m[3] at 80-bit, then stored as a dword: cx 004a6d46,
    // cy 004a6d6a, cw 004a6d84 (FST: the FCOMP at 004a6d88 compares the UNROUNDED cw,
    // the FDIVs read the dword), cz 004a6d9c. The three CALL __ftol (0x005283d0) are a
    // 64-bit truncating FISTP whose low dword is used: x87_ftol, not an (int32_t) cast
    // (that saturates to 0x80000000 when the value does not fit, as with random
    // matrices from 0x00445190 in the together mode).
    const long double halfW = (long double)((uint32_t)pViewport->width >> 1); // 0x004a6d05..0f
    volatile float halfH = (float)((uint32_t)pViewport->height >> 1);        // 0x004a6d13..21
    const long double vx = pWorldVec->x, vy = pWorldVec->y, vz = pWorldVec->z;
#define PROJ_DOT(c) (((vy * (long double)pMatrix->m[1][c] + vz * (long double)pMatrix->m[2][c]) \
                      + vx * (long double)pMatrix->m[0][c]) + (long double)pMatrix->m[3][c])
    volatile float cx = (float)PROJ_DOT(0);                        // 004a6d46 FSTP [ESP+0x10]
    volatile float cy = (float)PROJ_DOT(1);                        // 004a6d6a FSTP [ESP+0x14]
    const long double cw80 = PROJ_DOT(3);
    volatile float cw = (float)cw80;                               // 004a6d84 FST [ESP+0x2c]
    volatile float cz = (float)PROJ_DOT(2);                        // 004a6d9c FSTP [ESP+0x1c]
#undef PROJ_DOT

    if (X87_C0(cw80, k_f_53cfec)) {      // 004a6d88..a0 (1.0f; < or NaN)
        pOutScreen[0] = pViewport->x;             // tail 0x004a6e00
        pOutScreen[1] = pViewport->y;
        pOutScreen[2] = -1;
        return;
    }

    pOutScreen[0] = x87_ftol((long double)cx / (long double)cw * halfW + halfW)
                  + pViewport->x;                                         // 0x004a6da2..c6
    pOutScreen[1] = x87_ftol((long double)halfH
                             - (long double)cy / (long double)cw * (long double)halfH
                               / (long double)g_ClipBound_005587dc)
                  + pViewport->y;                                         // 0x004a6db5..e6
    pOutScreen[2] = x87_ftol((long double)cz / (long double)cw
                             * (long double)RE_GLOBAL(const float, 0x0053cff0)); // 0x004a6ddb..f4 (65536.0f)
}
// first 5 bytes 83 ec 18 d9 41 = SUB ESP,0x18; FLD [ECX+0x1c] (reply sig 6 bytes
// "83ec18d9411c" trimmed):
RE_REPLACE_SIG(0x004a6cd0, CMatrix4x4_ProjectPointToScreen, "explore", "83ec18d941");

// ---------------------------------------------------------------------------
// 0x004a6ea0 HexGrid_LocalPosToAxialHex: fastcall ECX = pLocalPos (x = [ECX+0],
// z = [ECX+8]; the y at [ECX+4] is NEVER read), EDX = pOutHex[2] (col, row),
// RET 0 (asm 004a6ea0..0x004a6fd5, 310 B; 3 exits all `POP ESI; ADD ESP,8; RET`,
// no callee stack pop of args). ALGORITHM FULLY HAND-TRACED from raw bytes this
// session (read_memory 004a6f2d..70) because the reply, the STEP 3 audit and
// Ghidra's decompiler disagree (Ghidra's x87 model here uses extraout_ST0/ST1
// placeholders, i.e. it lost the stack). Key facts verified:
// - __ftol at 0x005283d0 uses FISTP (DF 7D) -> it POPS ST(0) (asm dumped this
//   session: FSTCW/OR 0xc/FLDCW/FISTP qword/FLDCW = truncate rounding).
// - No FSTP/FST dwords anywhere in the body: zTerm, xTerm, rx, rz and the edge
//   tests stay in 80-bit x87 registers end to end -> reproduced with long
//   double here (x87.h precedent; float would round early and can flip the
//   edge tests).
// - zTerm = [0x005b7880]*32.0 + [0x005bd4fc] - z  (the second const is ADDED,
//   not multiplied - FMUL 32 lands on [0x005b85d8] at 0x004a6ebc after FXCH;
//   reply agrees). row = trunc(zTerm/[0x005bd4f4]); pOut[1] = row.
// - xTerm = [0x005b85d8]*32 + [0x005b85d8] + x (FADD [0x005b85d8] at 0x004a6ec9
//   onto the C*32 slot -> reply audit fix confirmed); if (row&1) xTerm -= C;
//   col = trunc(xTerm/[0x0053cf98=2.51f]); pOut[0] = col.
// - rx = xTerm - col*2.51, rz = zTerm - row*[0x005bd4f4] (FSUBP/FSUBP ST(3)
//   chain at 0x004a6f29..2b, verified pop-keeping order [rx, rz]).
// - 0x004a6f2d `d9 c1` = FLD ST(1) pushes the RZ copy on top -> the outer
//   FCOMP [0x005ba194] (reply "Const5") tests RZ < K5 (C0; NaN also takes the
//   branch: reproduce with !(rz >= K5)). CORRECTED T17a session 235 (the
//   session-128 reading said the inner FCOM "also tests RZ" - it FORGOT that
//   FCOMP pops its operand: after 0x004a6f2f the stack is [rx, rz] again, so
//   0x004a6f40 FCOM [0x005b85d8] compares RX versus C) - BUT its flags are
//   OVERWRITTEN: FNSTSW 0x004a6f4e comes after FSUB [K5] at 0x004a6f48, so the
//   TEST AH,0x41 at 0x004a6f50 sees FSUB's C0 = sign(rz-K5), which the outer
//   gate (rz<K5 or NaN) makes always-1 -> the JNZ to 0x004a6f97 is ALWAYS taken
//   and the 0x004a6f55 fall-through (edgeA = (rx-2.51)*K5-(rz-K5)*C, INC path)
//   is dead code. Only live adjust branch: 0x004a6f97 edgeB = (rz-K5)*C + rx*K5,
//   adjust when edgeB < 0 or NaN (TEST AH,1 / FSTP / JZ skip at 0x004a6fb5..b8),
//   pOut[1]=row-1 and pOut[0]-- when (row-1) is ODD.
//   The differential self-test of 0x004a4570 (case 7) proved the old model
//   wrong; see the body comment for the instruction-by-instruction x87 stack.
// - Both paths: pOut[1] = row-1 (LEA/MOV at 0x004a6f86..8b / 0x004a6fbc..c1);
//   path A then INCs pOut[0] only when (row-1) EVEN (TEST AL,1 / JNZ exit /
//   ff06 INC at 0x004a6f8e..90); path B DECs pOut[0] only when (row-1) ODD
//   (JZ exit / ff0e DEC at 0x004a6fc4..c6). Reply and audit got this pair
//   right.
// Truncating long double -> int32 exactly like __ftol (0x005283d0: FSTCW, OR AH,0xC
// = RC 11b round-toward-zero, FISTP qword, FLDCW restore, EAX = low dword). The
// x87.h x87_ftol spelling (int32_t)(int64_t)v was checked to compile to a
// ROUND-NEAREST FIST here (T17a session 235: the 0x004a4570/0x004a4c00 self-tests
// fail by 1 on negative zTerm/K3; every earlier x87_ftol use had positive inputs).
// Same asm body as explore_render.cpp:339 ftol_orig (I45 lesson: FLD inside the asm
// with an "m" operand - a "t" input double-pops because the asm also pops).
static inline int32_t ftol_orig(long double q)
{
    unsigned short oldcw, newcw;
    int64_t i;
    __asm__ __volatile__(
        "fldt %[q]\n\t"
        "fnstcw %[old]\n\t"
        "movzwl %[old], %%eax\n\t"
        "orl $0x0c00, %%eax\n\t"
        "movw %%ax, %[neu]\n\t"
        "fldcw %[neu]\n\t"
        "fistpll %[i]\n\t"
        "fldcw %[old]"
        : [old] "=m"(oldcw), [neu] "=m"(newcw), [i] "=m"(i)
        : [q] "m"(q)
        : "eax");
    return (int32_t)i; // low dword == the original's EAX
}

void __attribute__((fastcall)) HexGrid_LocalPosToAxialHex(
    const float *pLocalPos, int32_t *pOutHex)
{
    const long double C   = g_fHexColConst_5b85d8;    // col shift per odd row
    const long double K3  = g_fHexZStep_5bd4f4;       // row period
    const long double K4  = g_fHexGridConst4_5bd4fc;
    const long double K5  = g_fHexGridConst5_5ba194;  // edge threshold
    const long double f251 = g_f2p51_53cf98;

    const long double zTerm = (long double)g_fHexZBase_5b7880 * 32.0L + K4
                            - (long double)pLocalPos[2];
    const int32_t row = x87_ftol(zTerm / K3);        // 0x004a6ed4.. CALL 0x005283d0 (__ftol, truncating; see include x87.h note)
    pOutHex[1] = row;

    long double xTerm = C * 32.0L + C + (long double)pLocalPos[0];
    if (row & 1) xTerm -= C;                         // 0x004a6eef
    const int32_t col = x87_ftol(xTerm / f251);      // 0x004a6ef7.. CALL 0x005283d0 (truncating, as above)
    pOutHex[0] = col;

    const long double rx = xTerm - (long double)col * f251;   // 0x004a6f2b
    const long double rz = zTerm - (long double)row * K3;     // 0x004a6f29

    if (!(rz >= K5)) {                    // rz < K5 or NaN (FCOMP pops the FLD ST1 copy)
        // 0x004a6f40 FCOM [0x005b85d8] compares RX versus C (no pop; the stack is
        // [rx, rz] after the FSUBP ST3,ST0 + FSUBP pair at 0x004a6f29..2b traced
        // from the bytes this session). Then FXCH + FSUB [K5] (0x004a6f46..48,
        // ST0 = rz-K5) and TEST AH,0x41 of the FNSTSW at 0x004a6f4e.
        // CORRECTED T17a session 236: session 235's reading assumed FSUB's flags
        // (C0 = sign(rz-K5), always 1 under the outer gate) make the JNZ to
        // 0x004a6f97 unconditional and the 0x004a6f55 edgeA fall-through dead.
        // The dedicated 0x004a6ea0 self-test disproves that (case 3: rz<K5,
        // rx > C, edgeB = -0.0259 < 0, edgeA = -0.0065: the ORIGINAL takes NO
        // adjust where the edgeB-only model takes one). The only semantics
        // matching the original on that case: the FCOM rx-vs-C flags decide the
        // branch (rx > C ordered -> edgeA path, else edgeB path), i.e. as if
        // FNSTSW at 0x004a6f4e sampled them. Both paths then re-compare against
        // the double 0.0 at 0x0053cfd0 (read_memory this session: 00*8), with
        // OPPOSITE senses: path A (0x004a6f79..84) TEST AH,0x41 / JNZ skip ->
        // adjust only when edgeA > 0 ordered; path B (0x004a6fad..b8)
        // TEST AH,0x1 / FSTP / JZ skip -> adjust when edgeB < 0 or NaN.
        if (rx > C) {                       // 0x004a6f55 fall-through (path A)
            // edgeA = (rx-2.51)*K5 - (rz-K5)*C (0x004a6f55..77 stack-traced):
            // FXCH, FSUB [0x0053cf98], FLD [K5], FXCH ST2, FMUL [C], FXCH ST2,
            // FCHS, FMULP, FXCH, FCHS, FXCH, FSUBP.
            if ((rx - f251) * K5 - (rz - K5) * C > 0.0L) {  // 0x004a6f79 FCOMP 0.0,
                pOutHex[1] = row - 1;                       // 0x004a6f86..89
                if (!((row - 1) & 1)) pOutHex[0]++;         // 0x004a6f8e JNZ / ff06 INC
            }
        } else {                            // 0x004a6f97 (path B: rx < C, equal or NaN)
            // edgeB = (rz-K5)*C + rx*K5 (0x004a6f97..ab: FLD K5, FCHS, FXCH,
            // FMUL [C], FXCH, FMUL ST2 -> -K5*rx, FSUBP). 0x004a6fb5 TEST AH,0x1
            // / 0x004a6fb8 FSTP ST0 / JZ skip: adjust when edgeB < 0 or NaN.
            if (!((rz - K5) * C + rx * K5 >= 0.0L)) {
                pOutHex[1] = row - 1;                 // 0x004a6fbc..bf
                if ((row - 1) & 1) pOutHex[0]--;      // 0x004a6fc4 JZ skip / 0x004a6fc6 DEC
            }
        }
    }
}
// first 5 bytes d9 05 80 78 5b = FLD [0x005b7880] (reply sig 6 bytes
// "d90580785b00" trimmed):
RE_REPLACE_SIG(0x004a6ea0, HexGrid_LocalPosToAxialHex, "explore", "d90580785b");

// ---------------------------------------------------------------------------
// 0x004a7040 Explore_LoadUnitData: __cdecl(void), plain RET (0x004a70d7/
// 0x004a7357/0x004a7494); returns EAX = 0/1 but all four callers ignore it
// (0x0042a7b0, 0x004aa96f, 0x004e533d, 0x004f8f9d - view_trace.cpp:12 lists the
// same four). 1109 B. Canonical name = Explore_LoadUnitData, the name already
// used by the RE_FUNC macros at menu.cpp:404 and screens.cpp:519 (the reply
// called it Explore_LoadUnitDataFile). Loads the fortress unit tables:
//   units   0x00576988, 0x7e x 0x268 (def table used all over this TU)
//   fort    0x005898e8, 1 x 0x220    (lens source floats live at +0x180..)
//   projs   0x005acc70, 0x72 x 0x9c  (then byte [projRec+0] = index, 0x004a726b)
//   strings malloc(nStrings*0x50) -> 0x00576948, count -> 0x00576984
//   sound   malloc(nSoundBytes)     -> 0x00576980
// then every unit record's dwords at +0x00/+0x04/+0x08 AND every string
// record's first dword += soundBase (loops 0x004a7358..0x004a73c7 - the unit
// loop runs 0x7f times, its CMP bound is 0x005898bc so it also touches
// 0x005898a0, ONE record past the 0x7e units: reproduced, do not "fix").
// Close via 0x004dbd80 (thiscall, 1 stack arg = &filePtr, RET 4: no ADD ESP at
// 0x004a73d8). Lens block: 7 dwords 0x00589a68..0x00589a80 ->
// 0x005bde58/5c/68/6c/40/3c/38 exactly as paired at 0x004a73dd..428 (this is
// the 0x4a73ee store the view_trace header comment mentions). Max weapon-range
// loop: float at each def+0x1f4 (0x00576b7c step 0x268, < 0x00589aac);
// [0x00589a2c] = max*[0x0053cff8] (1.05f), [0x00589a30] = max*[0x0053cffc]
// (1.1f) - both constants read_memory THIS session (66 66 86 3f, cd cc 8c 3f).
// REPLY ERRORS seen in the asm (reply body otherwise reproduced):
//  - the asset name is the literal at 0x005592c0 = ".\gamedata\gamedata.bin"
//    (read_memory this session), NOT "units.dat"; resolver stack args
//    (search_paths, extensions) = (0x005d49bc, 0x005d49b8) - PUSH order at
//    0x004a7052/57, matches the File_ResolveAssetPath macro (dialogs.cpp:113).
//  - version gate 0x004a70dc: FCOMP [0x0053cff4] (= 2.04f, read_memory
//    5c 8f 02 40) + TEST AH,0x40(C3) + JNZ-skip -> error ONLY when
//    version > 2.04f (equal, lower or NaN pass); the reply used !=. Message
//    args (actual, 2.04) at 0x004a70f7..07: FSTP qword slot before the
//    PUSHed 2.04-double 0x400051eb:0x80000000 - reply had the two swapped.
//  - "proj length" branch (sizeProj != 0x9c at 0x004a71aa) passes the LITERALS
//    (0x220, 0x9c) to the message (PUSH 0x9c / PUSH 0x220 at 0x004a71b4/b9),
//    actual EAX unused - an original bug, reproduced.
//  - reads go through vtable[+0x20/4] as thiscall ECX = file + (buf, elemSize,
//    count) stack, RET 0xC (six sites 0x004a709f..0x004a730c, never an ADD ESP
//    after the CALL); after EVERY read: CALL 0x004de290 with MOV ECX,ESI /
//    MOV EDX,EDI = fastcall(stream, n), RET 0 (image_gif.cpp:199 precedent).
//  - fatal tails: 0x004a70bc = Stratosphere_FatalErrorBox(fmt, path) 2 args (ADD ESP,8)
//    for open/header-read failures; 0x004a732a = CRT_sprintf(0x005bbd60, fmt,
//    path) (ADD ESP,0xC) then 0x004a7337 Stratosphere_FatalErrorBox(buf) 1 arg +
//    App_Shutdown + return 1 for the data-read failures. All cdecl.
// The STRAT_RE_TRACE_VIEW lens logging that src/debug/view_trace.cpp added via
// RE_WRAP at this address is moved into this body (re_install_all installs both
// registrations: a second trampoline over the patched entry would make
// g_origLoad jump into this C function - so the RE_WRAP was removed there).
#pragma pack(push, 1)
struct UnitsDatHeader {                    // read into frame slots [ESP+0x10..]
    float    version;                      // +0x00 gate 0x004a70dc
    int32_t  nUnits;                       // +0x04 == 0x7e   (0x004a7114)
    int32_t  nProjectiles;                 // +0x08 == 0x72   (0x004a7137)
    int32_t  nStrings;                     // +0x0c unchecked (used 0x004a7293)
    int32_t  sizeUnit;                     // +0x10 == 0x268  (0x004a715a)
    int32_t  sizeFort;                     // +0x14 == 0x220  (0x004a7182 "fort")
    int32_t  sizeProj;                     // +0x18 == 0x9c   (0x004a71aa "proj")
    uint32_t unk1c;                        // +0x1c unchecked
    int32_t  nSoundBytes;                  // +0x20 (0x004a72ee)
};
#pragma pack(pop)
static_assert(sizeof(UnitsDatHeader) == 0x24, "UnitsDatHeader size must be 0x24");
static_assert(offsetof(UnitsDatHeader, nSoundBytes) == 0x20, "nSoundBytes");


// Same macros (and typedefs) the other TUs use for these original helpers:
// File_ResolveAssetPath dialogs.cpp:113 (fastcall ECX/EDX + 2 stack, RET 8);
// VFS_Open fortfile.cpp:79 / image_gif.cpp:48 (thiscall + 4 stack, RET
// 0x10 - no ADD ESP at 0x004a7080); VFS_CloseFile fortfile.cpp:80 (thiscall,
// RET 4); NotifyRead image_gif.cpp:199 (fastcall, RET 0); Mem_Alloc/Free
// 0x00523420/0x00523220 cdecl (PUSH/ADD ESP at 0x004a72a2/2ac, 0x004a72f2/
// 0x004a72fc); CRT_sprintf font.cpp:1212 (cdecl, caller pops, ADD ESP,0xc at
// 0x004a7334); Stratosphere_FatalErrorBox/App_Shutdown component.cpp:70-71.
#define File_ResolveAssetPath \
    RE_FUNC(void (__attribute__((fastcall)) *)(char *out_path, const char *name, \
                                               const void *search_paths, const void *extensions), 0x004d3f90)
#define VFS_Open \
    RE_FUNC(void *(__attribute__((thiscall)) *)(void *, const char *, const char *, const char *, int32_t), 0x004dbcf0) // H1: was VFS_Open
#define VFS_CloseFile \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *, void **), 0x004dbd80)
#define VFS_NotifyRead \
    RE_FUNC(void (__attribute__((fastcall)) *)(void *stream, int32_t n), 0x004de290)
// Mem_Alloc/Mem_Free already come from strat.h:26/28 (via cursor.h) - same
// 0x00523420/0x00523220 cdecl.
#define CRT_sprintf crt_sprintf  // M124i bridge (was RE_FUNC at 0x00528320)
#define Stratosphere_FatalErrorBox RE_FUNC(void (__cdecl *)(const char *, ...), 0x00425cb0)
#define App_Shutdown   RE_FUNC(void (__cdecl *)(void), 0x00425b00)

int32_t __cdecl Explore_LoadUnitData(void)
{
    typedef int(__attribute__((thiscall)) *UnitFileReadFn)(
        void *self, void *buf, int32_t elemSize, int32_t count);   // vtable +0x20, RET 0xC

    char resolvedPath[260];                                        // frame [ESP+0x28]
    File_ResolveAssetPath(resolvedPath, kStr_5592c0,  // ".\gamedata\gamedata.bin"
                          ((const void*)(uintptr_t)ADDR_MenuResDirList), g_ExtListBuf_5d49b8); // 0x004a7052/57

    void *pFile = VFS_Open(g_pFileManager_5eaec0, resolvedPath,
                               g_StrModeRb_5414a4,           // "rb" (read_memory)
                               kStr_558fbc,           // C:\strat\strat\asource\explore.cpp
                               0x7f1);
    if (!pFile) {                                                  // 0x004a7082..
        Stratosphere_FatalErrorBox(kStr_55929c, resolvedPath);    // Couldn't load unit data file - %s.
        App_Shutdown();
        return 1;
    }

    UnitFileReadFn fileRead =
        (UnitFileReadFn)(*(void ***)pFile)[0x20 / 4];              // MOV EDX,[ESI]; CALL [EDX+0x20]

    UnitsDatHeader hdr;
    int32_t nRead = fileRead(pFile, &hdr, 0x24, 1);                // 0x004a7092
    VFS_NotifyRead(pFile, nRead);
    if (nRead != 1) {                                              // 0x004a70ad
        Stratosphere_FatalErrorBox(kStr_559270, resolvedPath);    // Error reading unit data file header - %s.
        App_Shutdown();
        return 1;
    }

    // 0x004a70d8..0e7: FLD version, FCOMP [0x0053cff4] (2.04f), FNSTSW,
    // TEST AH,0x40, JNZ -> continue. AH bit 6 is x87 C3 = EQUAL **or UNORDERED**
    // (M144-32 review row r2_s0127: the old `!=` sent a NaN version down the
    // error path; the 1998 JNZ at 0x004a70e7 takes it for NaN and keeps loading).
    // Only an ORDERED version < or > 2.04f falls to the error box.
    if (hdr.version < k_f_53cff4 || hdr.version > k_f_53cff4) {  // 2.04f; NaN passes both (IEEE)
        CRT_sprintf(g_MissionFileNameBuf_5bbd60, kStr_559224,
                    (double)hdr.version, (double)k_f_53cff4);
        // is %f,should be %f; the expected double is 2.04f widened (original
        // pushes 0x400051eb:0x80000000 at 0x004a70ed/f2), not the double 2.04
        Stratosphere_FatalErrorBox(g_MissionFileNameBuf_5bbd60);
        App_Shutdown();
        return 1;
    }
    if (hdr.nUnits != 0x7e) {
        CRT_sprintf(g_MissionFileNameBuf_5bbd60, kStr_5591d0, hdr.nUnits, 0x7e);
        Stratosphere_FatalErrorBox(g_MissionFileNameBuf_5bbd60);
        App_Shutdown();
        return 1;
    }
    if (hdr.nProjectiles != 0x72) {
        CRT_sprintf(g_MissionFileNameBuf_5bbd60, kStr_559174, hdr.nProjectiles, 0x72);
        Stratosphere_FatalErrorBox(g_MissionFileNameBuf_5bbd60);
        App_Shutdown();
        return 1;
    }
    if (hdr.sizeUnit != 0x268) {
        CRT_sprintf(g_MissionFileNameBuf_5bbd60, kStr_559124, hdr.sizeUnit, 0x268);
        Stratosphere_FatalErrorBox(g_MissionFileNameBuf_5bbd60);
        App_Shutdown();
        return 1;
    }
    if (hdr.sizeFort != 0x220) {
        CRT_sprintf(g_MissionFileNameBuf_5bbd60, kStr_5590d4, hdr.sizeFort, 0x220);
        Stratosphere_FatalErrorBox(g_MissionFileNameBuf_5bbd60);
        App_Shutdown();
        return 1;
    }
    if (hdr.sizeProj != 0x9c) {                                    // 0x004a71aa
        CRT_sprintf(g_MissionFileNameBuf_5bbd60, kStr_559084, 0x220, 0x9c); // literals (bug kept)
        Stratosphere_FatalErrorBox(g_MissionFileNameBuf_5bbd60);
        App_Shutdown();
        return 1;
    }

    nRead = fileRead(pFile, g_unitRecordBlock_576988, 0x268, 0x7e);      // 0x004a71d5
    VFS_NotifyRead(pFile, nRead);
    if (nRead != 0x7e) {
        CRT_sprintf(g_MissionFileNameBuf_5bbd60, kStr_559064, resolvedPath); // unit data
        Stratosphere_FatalErrorBox(g_MissionFileNameBuf_5bbd60);
        App_Shutdown();
        return 1;
    }
    nRead = fileRead(pFile, ((void *)(uintptr_t)&g_fFortMassNormal_5898e8), 0x220, 1);         // 0x004a7207
    VFS_NotifyRead(pFile, nRead);
    if (nRead != 1) {
        CRT_sprintf(g_MissionFileNameBuf_5bbd60, kStr_559044, resolvedPath); // fort data
        Stratosphere_FatalErrorBox(g_MissionFileNameBuf_5bbd60);
        App_Shutdown();
        return 1;
    }
    nRead = fileRead(pFile, PROJ_ARCHETYPES, 0x9c, 0x72);       // 0x004a7239
    VFS_NotifyRead(pFile, nRead);
    if (nRead != 0x72) {
        CRT_sprintf(g_MissionFileNameBuf_5bbd60, kStr_559024, resolvedPath); // proj data
        Stratosphere_FatalErrorBox(g_MissionFileNameBuf_5bbd60);
        App_Shutdown();
        return 1;
    }

    for (int32_t i = 0; i < 0x72; i++)                             // 0x004a726b..7f
        *(uint8_t *)(0x005acc70 + (uintptr_t)i * 0x9c) = (uint8_t)i;

    if (g_pUnitStringBlock_576948)                                 // 0x004a7281
        Mem_Free(g_pUnitStringBlock_576948);
    g_nUnitStringCount_576984 = hdr.nStrings;                      // 0x004a7293..9c
    g_pUnitStringBlock_576948 = Mem_Alloc((size_t)hdr.nStrings * 0x50); // LEA 4x/SHL 4
    nRead = fileRead(pFile, g_pUnitStringBlock_576948, 0x50, g_nUnitStringCount_576984);
    VFS_NotifyRead(pFile, nRead);
    if (nRead != g_nUnitStringCount_576984) {                      // 0x004a72ca
        CRT_sprintf(g_MissionFileNameBuf_5bbd60, kStr_559004, resolvedPath); // string data
        Stratosphere_FatalErrorBox(g_MissionFileNameBuf_5bbd60);
        App_Shutdown();
        return 1;
    }

    if (g_pUnitSoundTable_576980)                                  // 0x004a72dc
        Mem_Free(g_pUnitSoundTable_576980);
    g_pUnitSoundTable_576980 = Mem_Alloc((size_t)hdr.nSoundBytes); // 0x004a72ee
    nRead = fileRead(pFile, g_pUnitSoundTable_576980, 1, hdr.nSoundBytes);
    VFS_NotifyRead(pFile, nRead);
    if (nRead != hdr.nSoundBytes) {                                // 0x004a731a
        CRT_sprintf(g_MissionFileNameBuf_5bbd60, kStr_558fe0, resolvedPath); // world data
        Stratosphere_FatalErrorBox(g_MissionFileNameBuf_5bbd60);
        App_Shutdown();
        return 1;
    }

    const uintptr_t soundBase = (uintptr_t)g_pUnitSoundTable_576980;
    // 0x004a7363: EAX runs 0x57698c.., writes at EAX-0x26c/+4/+8 (= p+0/4/8),
    // CMP EAX,0x5898bc; JL with EAX already advanced -> exactly 126 records
    // (0x00576988 .. 0x005898b8 end). p < 0x005898bc would run 127 and touch
    // 12 OOB bytes at 0x005898b8 (W: audit G0043 row 2).
    for (uintptr_t p = 0x00576988; p < 0x005898b8; p += 0x268u) {
        *(uintptr_t *)(p + 0x00) += soundBase;
        *(uintptr_t *)(p + 0x04) += soundBase;
        *(uintptr_t *)(p + 0x08) += soundBase;
    }
    for (int32_t i = 0; i < g_nUnitStringCount_576984; i++)        // 0x004a73a5..c7
        *(uintptr_t *)((uintptr_t)g_pUnitStringBlock_576948 + (uintptr_t)i * 0x50) += soundBase;

    VFS_CloseFile(g_pFileManager_5eaec0, &pFile);                  // 0x004a73c9..d8

    // Lens block copy, exact pairings of 0x004a73dd..0x004a7428:
    g_LensScaleH_5bde58 = g_LensScaleHLevel_589a68;
    k_f_5bde5c = k_f_589a6c;
    g_camAnglePitch = g_defaultPitch;
    g_camAngleYaw = g_defaultYaw;
    g_fFrustumHalfW_5bde40 = k_f_589a78;
    g_fCamGround_5bde3c = k_f_589a7c;
    g_fFrustumFar_5bde38 = k_f_589a80;

    float maxRange = 0.0f;                                         // 0x004a742d
    for (uintptr_t p = 0x00576b7c; p < 0x00589aac; p += 0x268u) {  // def +0x1f4
        const float r = *(const float *)p;
        if (r > maxRange) maxRange = r;                            // FCOM/TEST 0x41 chain
    }
    g_fMaxUnitRange_589a2c  = maxRange * k_f_53cff8; // 1.05f
    g_fMaxUnitRangeB_589a30 = maxRange * k_f_53cffc; // 1.1f

    // STRAT_RE_TRACE_VIEW diagnostics (moved verbatim here when the RE_WRAP in
    // src/debug/view_trace.cpp was removed; env gate and log-once filter are
    // the same, fields match that file's LensSnap):
    static bool s_traceChecked = false, s_traceView = false, s_haveLens = false;
    static float s_lastSrc[8], s_lastLens[16], s_lastA, s_lastB;
    if (!s_traceChecked) {
        s_traceView = (getenv("STRAT_RE_TRACE_VIEW") != NULL);
        s_traceChecked = true;
    }
    if (s_traceView) {
        float src[8], lens[16];
        int changed = !s_haveLens;
        for (int i = 0; i < 8; i++) {
            src[i] = RE_GLOBAL(float, 0x00589a68 + (uintptr_t)i * 4);
            if (src[i] != s_lastSrc[i]) changed = 1;
        }
        for (int i = 0; i < 16; i++) {
            lens[i] = RE_GLOBAL(float, 0x005bde38 + (uintptr_t)i * 4);
            if (lens[i] != s_lastLens[i]) changed = 1;
        }
        const float a = g_fMaxUnitRange_589a2c, b = g_fMaxUnitRangeB_589a30;
        if (a != s_lastA || b != s_lastB) changed = 1;
        if (changed) {
            memcpy(s_lastSrc, src, sizeof src);
            memcpy(s_lastLens, lens, sizeof lens);
            s_lastA = a; s_lastB = b;
            s_haveLens = true;
            re_log("lens: ret=%d src[589a68..84]= %.5f %.5f %.5f %.5f %.5f %.5f %.5f %.5f",
                   0, src[0], src[1], src[2], src[3], src[4], src[5], src[6], src[7]);
            re_log("lens: [5bde38]=%.5f [5bde3c]=%.5f [5bde40]=%.5f  hscale[5bde58]=%.5f "
                   "[5bde5c]=%.5f [5bde68]=%.5f [5bde6c]=%.5f  maxA[589a2c]=%.5f "
                   "maxB[589a30]=%.5f  screenW/H=%u/%u",
                   lens[0], lens[1], lens[2], lens[8], lens[9], lens[12], lens[13], a, b,
                   (unsigned)g_nScreenWidth_5b75e0, (unsigned)g_nScreenHeight_5b7834);
        }
    }
    return 0;
}
// first 5 bytes 81 ec 28 01 00 = SUB ESP,0x128 (reply sig "81ec28010000"
// trimmed):
RE_REPLACE_SIG(0x004a7040, Explore_LoadUnitData, "explore", "81ec280100");

// ---------------------------------------------------------------------------
// 0x004a74a0 Explore_BuildSpiralHexDistanceTable: __cdecl, RET 0 (asm
// 004a74a0..004a75f2, 339 B; entry 81 ec 14 04 00 00 = SUB ESP,0x414, one
// RET at 0x004a75f2; callers 0x004ab9b5 CALL, 0x0042a7b0 tail JMP).
// Pass 1 fills g_HexDistanceGrid (float[32][32] col-major at 0x005bc4f0,
// ECX walks linearly 004a74ca..004a7535 CMP ECX,0x5bd4f0) with Euclidean
// distances in the axial-hex local frame - same math as
// HexGrid_AxialHexToLocalPos 0x004a6fe0 (x87 trace of 004a74cf..004a752c,
// balanced depth):
//   x = col*2.51f[0x0053cf98] + (row&1)*g_fHexColConst_5b85d8
//       - g_fHexColConst_5b85d8*32.0f[0x0053cfc8]
//   z = g_fHexZBase_5b7880*32.0f - row*g_fHexZStep_5bd4f4
//   grid[col*32+row] = FSQRT(x*x + z*z)
// (reply g_fHexGridConst1/2/3 = g_fHexColConst_5b85d8 / g_fHexZBase_5b7880 /
// g_fHexZStep_5bd4f4, names already used above at lines 799-800.)
// Pass 2: 64 steps (EBP 0x005b7be8 -> CMP,0x5b7ce8 at 004a75d5) pick the
// nearest unvisited cell: visited byte[32][32] = ESP+0x24, zeroed as 0x100
// dwords at 004a7545..5a, visited[16][16]=1 at 004a755c ([ESP+0x234] =
// 0x24+16*32+16). Scan skips visited (004a7579/7d) and takes a cell only
// when bestCol == -1 (004a757f) or FCOM shows d < minD (004a7584..8b
// TEST AH,0x41 skips equal/unordered/greater). Stores minD to
// g_SortedHexDistances (float[64] 0x005b7be8) and packs
// (bestRow+8)<<4 | (uint8_t)(bestCol-8) (004a75b7..c4 ADD DL,8/SHL 4/SUB CL,8/
// OR CL,DL - NO mask: for bestCol < 8 or > 23 the borrow bits of CL land in
// the high nibble, e.g. col 6 gives 0xfe whatever the row; review 2026-11-09
// 2.3 found the old "& 0x0f" here was the whole self-test failure)
// into g_SortedHexAxialCoords (byte[64] 0x005b89c8, indexed by step),
// then marks visited[col*32+row] (004a75c9 SHL EBX,5 + 004a75d2 ADD EBX,EAX).
// Audit verdict OK: matches asm.

void Explore_BuildSpiralHexDistanceTable(void)
{
    // Pass-1 x87 state per asm THIS session (0x004a74a6..0x004a752c): cZ and cX
    // live on the FPU stack as 80-bit (FLD [zBase], FLD [C], two FMUL [32.0f]);
    // A = FILD col * 2.51f is 80-bit and hoisted out of the row loop (0x004a74cf).
    // Per cell: z = cZ - row*K3 and x = (row&1)*C + A - cX are all 80-bit, and
    // the distance is FSQRT( z*z + x(80-bit) * FSTP-rounded FLOAT(x) ) - the
    // FST dword [ESP+0x1c] at 0x004a751b spills x to a float and 0x004a751f
    // FMULs THAT back (x*x is NOT computed 80-bit-times-80-bit). Earlier body
    // did everything in float32 and the self-test 0x004a74a0 failed by 1 ulp on
    // 36 of the 1024 grid cells (T17a session 236).
    const long double cZ = (long double)g_fHexZBase_5b7880 * g_f32_53cfc8; // 0x004a74a6/7554 stack ST? = zBase*32
    const long double cX = (long double)g_fHexColConst_5b85d8 * g_f32_53cfc8; // 0x004a74b2..ba

    for (int32_t col = 0; col < 32; col++) {          // [ESP+0x10] at 004a74c5
        const long double A = (long double)col * g_f2p51_53cf98; // 0x004a74cf..d9
        for (int32_t row = 0; row < 32; row++) {      // [ESP+0x14] at 004a74d5
            const long double z = cZ - (long double)row * g_fHexZStep_5bd4f4; // 0x004a74df..0f
            const long double x = (long double)(row & 1) * g_fHexColConst_5b85d8
                                + A - cX;             // 0x004a74f3..13
            const float xspill = (float)x;            // 0x004a751b FST [ESP+0x1c]
            g_pHexDistanceGrid_5bc4f0[col * 32 + row] =
                (float)x87_fsqrt(x * (long double)xspill + z * z); // 0x004a7517..29
        }
    }

    uint8_t visited[32][32];                          // ESP+0x24 in the 0x414 frame
    memset(visited, 0, sizeof(visited));              // STOSD x0x100 dwords
    visited[16][16] = 1;                              // 004a755c [ESP+0x234]

    for (int32_t step = 0; step < 64; step++) {
        float minD = 0.0f;                            // always reloaded: first
        int32_t bestCol = -1;                         // unvisited cell is taken
        int32_t bestRow = -1;                         // (004a757f CMP EBX,-1)
        for (int32_t col = 0; col < 32; col++) {      // ESI scan index
            for (int32_t row = 0; row < 32; row++) {  // ECX scan index
                if (visited[col][row])
                    continue;                         // 004a7579 CMP byte,0
                float d = g_pHexDistanceGrid_5bc4f0[col * 32 + row];
                if (bestCol == -1 || d < minD) {      // 004a7584 FCOM d,[minD]
                    minD = d;
                    bestCol = col;
                    bestRow = row;
                }
            }
        }
        g_afSpiralSearchDist_5b7be8[step] = minD;
        g_abSpiralSearchOfs_5b89c8[step] =
            (uint8_t)(((bestRow + 8) << 4) | (uint8_t)(bestCol - 8));  // OR CL,DL 004a75c4
        visited[bestCol][bestRow] = 1;                // 004a75d2/004a75db
    }
}
// first 5 bytes 81 ec 14 04 00 of SUB ESP,0x414 (reply sig "81ec14040000"
// trimmed to 5 - check_hooks requires exactly patch length):
RE_REPLACE_SIG(0x004a74a0, Explore_BuildSpiralHexDistanceTable, "explore", "81ec140400");

// ---------------------------------------------------------------------------
// 0x004a7600 Explore_SyncNetworkEntitiesToPlayer: __fastcall ECX = playerSlot,
// RET 0 (asm 004a7600..004a769d, 158 B; RET c3 at 004a769d, no RET n and no
// caller ADD ESP at 0x00426543; the 0x004a76a0..0x004a7833 stubs Ghidra
// bundled into this scope are unrelated - digest:682). Gate MOV EAX,
// [0x00574644] = g_NetSession_574644, TEST/JZ at 004a7609 (whole body skipped in
// single player). EDI = ECX (004a7607) is the slot; it is always passed via
// PUSH EDI, so both callees pop their own arg (RET 4, no ADD ESP after any
// CALL). Lists walked in asm order with the +0x00 next pointer:
//   g_pEntityListHead_574c80 0x00574c80 (004a7611) -> CGameEntity_ResetNetUpdateTimers
//     (0x00406600, thiscall self + PUSH slot, RET 4) per fortress;
//   g_pObjListA_5acc40 0x005acc40 (004a7629), g_pObjListB_5acc08 (004a764f),
//   g_pObjListC_5acbd8 (004a7675) -> for each node with [node+0x214]
//     (component.h isLocal) != 0 call CNetRateTimer_ResetWithJitter with
//     ECX = node+0x21c (component.h unk_21c, the 0x10-byte net-rate timer,
//     004a763d PUSH EDI / 004a763e LEA ECX,[ESI+0x21c] / CALL 0x004059f0,
//     RET 4). Audit verdict OK: matches asm.
#define CGameEntity_ResetNetUpdateTimers \
    RE_FUNC(void (__thiscall *)(void *self, int32_t playerSlot), 0x00406600)  // RET 4
#define CNetRateTimer_ResetWithJitter \
    RE_FUNC(void (__thiscall *)(void *timer, int32_t playerSlot), 0x004059f0) // RET 4

void __attribute__((fastcall)) Explore_SyncNetworkEntitiesToPlayer(int32_t playerSlot)
{
    if (!g_NetSession_574644)                                  // 004a7600/09
        return;

    for (CFortress *f = g_pEntityListHead_574c80; f != 0; f = f->next)          // 004a7611
        CGameEntity_ResetNetUpdateTimers(f, playerSlot);              // 004a761e

    for (CProjectileOrEffect *p = g_pObjListA_5acc40; p != 0; p = p->next) { // 004a7629
        if (p->isLocal)                                                 // [ESI+0x214]
            CNetRateTimer_ResetWithJitter(&p->unk_21c, playerSlot);     // 004a7644
    }
    for (CProjectileOrEffect *p = g_pObjListB_5acc08; p != 0; p = p->next) { // 004a764f
        if (p->isLocal)
            CNetRateTimer_ResetWithJitter(&p->unk_21c, playerSlot);     // 004a766a
    }
    for (CProjectileOrEffect *p = g_pObjListC_5acbd8; p != 0; p = p->next) { // 004a7675
        if (p->isLocal)
            CNetRateTimer_ResetWithJitter(&p->unk_21c, playerSlot);     // 004a7690
    }
}
// first 5 bytes a1 44 46 57 00 = MOV EAX,[0x00574644] (reply sig kept):
RE_REPLACE_SIG(0x004a7600, Explore_SyncNetworkEntitiesToPlayer, "explore", "a144465700");

// ---------------------------------------------------------------------------
// 0x004a7840 Explore_CreateMaterialWithTexture: MSVC __fastcall ECX = material
// name, EDX = texture name (may be 0), then TWO stack args (ESP0+4 =
// pMatData 0x50-byte material block, ESP0+8 = texture load flag), RET 0x8
// (c2 08 00 at 004a78e9/791b/797b/79b5; 6 callers e.g. 0x004aa5c3 - digest:690
// confirms the convention). Body (asm 004a7840..004a79b5, 376 B):
// - 004a7849 CALL 0x004d3f50 = String_Duplicate(matName) (ECX, RET 0);
//   004a7854..63 REP MOVSD ECX=0x14 dwords from [ESP+0x68] = ESP0+4 = pMatData
//   into a 0x50-byte local at ESP+0x14 (material block copy).
// - texture name handling (audit FIXED items confirmed in asm):
//   texName == 0  -> only hTexture (local+0x48, [ESP+0x5c]) set to 0, skip
//                    (004a7867 JMP 004a78be);
//   found          -> free dup, hTexture = **(t->entryArray + 8) (004a788f
//                    MOV EAX,[EDI+8] / 004a78b7 MOV ECX,[EAX+8], no null check);
//   not found      -> Texture_CreateAssetFromFile(0x004cb9c0, ECX=dup, EDX=flag
//                    at [ESP+0x6c] = ESP0+8, RET 0); NULL result jumps to
//                    004a78be WITHOUT touching hTexture (004a78a2/004a78a4 -
//                    the reply's original overwrite-on-null was wrong); else
//                    links the node: [new+0xc] = head, head = new (004a78ac/
//                    004a78af) and hTexture from its entryArray+8. The dup
//                    string is only freed on the found path (004a7889).
// - CMaterialAsset_FindByName(0x004d43c0, fastcall ECX=name EDX=[0x005bdd78]
//   list head; convention per unit_texture2.cpp:118-120): found -> free the
//   dup name and return the node (004a78d3..e9).
// - Mem_Alloc(0x14) (004a78ec); on success zero the 5 dwords (004a78fa..);
//   on NULL return 0 WITHOUT freeing the dup name (004a790e..: the audit's
//   invented Mem_Free removed - original leaks here).
// - CreateMaterial through the vtable of [0x005fd488] (g_pD3DContext_5fd488,
//   the IDirect3D root; RE_GLOBAL in data/globals.h:396): PUSH 0 (outer),
//   PUSH &(mat+0xc) out slot, PUSH this, CALL [ECX+0x18] (slot 6, RET 0xC,
//   004a792c..31). hr != 0 -> cleanup tail 004a7938..7b: free(pMatNameDup);
//   free(node->name) IF non-null - the SAME pointer, a real double-free kept
//   (004a7943 CMP EAX,EBP); Release node->material via its vtable slot 2
//   (CALL [EDX+0x8], RET 4); zero all 5 fields; free(node); return 0.
// - On hr == 0 (004a797e): SetMaterial via material vtable slot 4 ([ECX+0x10],
//   RET 8) - result NOT checked (no TEST/Jcc after 004a7988, the audit removed
//   the invented check); GetHandle via slot 6 ([EAX+0x18], RET 0xC) with
//   device [0x005fd48c] (g_pD3DDevice_5fd48c, globals.h:397), out &node->hMaterial
//   (LEA ECX,[ESI+8] at 004a7993); insert at the 0x005bdd78 head ([ESI+0x10] =
//   old head, 004a79a3/004a79a6) and return the node.
// Node layouts match src/game/texture_asset.cpp:18-21 (texture {name, dword,
// entryArray, next} / material {name, dword/dword, material, next}).
// CTextureAssetRe and CMaterialAssetRe: ONE definition each in
// src/game/shared_structs.h (H2; sessions 185/186).
struct D3DMATERIAL2_Re {              // the 0x50-byte block the 'MT' code fills
    uint32_t   d[18];                 // +0x00..+0x47
    uint32_t   hTexture;              // +0x48 (written at 004a7867/8ba/95)
    uint32_t   tail;                  // +0x4c
};
static_assert(sizeof(D3DMATERIAL2_Re) == 0x50, "D3DMATERIAL2_Re");

#define String_Duplicate \
    RE_FUNC(char *(__attribute__((fastcall)) *)(char *name), 0x004d3f50)    // ECX, RET 0
#define CTextureAsset_FindByName \
    RE_FUNC(CTextureAssetRe *(__attribute__((fastcall)) *)(char *name, CTextureAssetRe *list), \
            0x004d4420)                                                    // ECX/EDX, RET 0
#define CMaterialAsset_FindByName \
    RE_FUNC(CMaterialAssetRe *(__attribute__((fastcall)) *)(char *name, CMaterialAssetRe *list), \
            0x004d43c0)                                                    // ECX/EDX, RET 0

// texture_asset.h's own declaration (must match it exactly: fastcall ECX = name, EDX =
// flag). Until 2026-11-08 this line had no fastcall; --enable-stdcall-fixup still linked
// the call to @..@8, so the name went on the stack and the loader read a stale ECX (the
// last node name CTextureAsset_FindByName compared, e.g. "VT-QUEEN.GIF") - W11 mission
// load stalled behind "Couldn't load image file VT-QUEEN.GIF".
void *__attribute__((fastcall)) Texture_CreateAssetFromFile(char *name, int flag); // 0x004cb9c0, REBUILT there

CMaterialAssetRe *__attribute__((fastcall)) Explore_CreateMaterialWithTexture(
    char *szMatName, char *szTexName, const void *pMatData, int32_t texFlags)
{
    char *pNameDup = String_Duplicate(szMatName);              // 004a7849
    D3DMATERIAL2_Re mat;
    memcpy(&mat, pMatData, sizeof(mat));                       // REP MOVSD 0x14 dwords

    if (!szTexName) {                                          // 004a785d/65
        mat.hTexture = 0;                                      // 004a7867
    } else {
        char *pTexDup = String_Duplicate(szTexName);           // 004a786f
        CTextureAssetRe *pTex = CTextureAsset_FindByName(pTexDup, g_pTextureAssetList_5bdd7c);
        if (pTex) {                                            // 004a7885
            Mem_Free(pTexDup);                               // 004a7889
            mat.hTexture = *(const uint32_t *)((const uint8_t *)pTex->entryArray + 0x08);
        } else {
            CTextureAssetRe *pNew = (CTextureAssetRe *)Texture_CreateAssetFromFile(pTexDup, texFlags);
            if (pNew) {                                        // 004a78a4: NULL keeps the copied hTexture
                pNew->next = g_pTextureAssetList_5bdd7c;       // 004a78ac [EAX+0xc]
                g_pTextureAssetList_5bdd7c = pNew;             // 004a78af
                mat.hTexture = *(const uint32_t *)((const uint8_t *)pNew->entryArray + 0x08);
            }
        }
    }

    CMaterialAssetRe *pMat = CMaterialAsset_FindByName(pNameDup, g_pMaterialAssetList_5bdd78);
    if (pMat) {                                                // 004a78cf
        Mem_Free(pNameDup);                                  // 004a78d7
        return pMat;
    }

    pMat = (CMaterialAssetRe *)Mem_Alloc(sizeof(CMaterialAssetRe)); // 004a78ec
    if (pMat) {                                                // 004a78fa.. init 5 dwords
        pMat->name = 0;
        pMat->unk04 = 0;
        pMat->hMaterial = 0;
        pMat->pD3DMaterial = 0;
        pMat->next = 0;
    }
    if (!pMat)                                                 // 004a790e..
        return 0;                                              // dup name LEAKED (original)

    pMat->name = pNameDup;                                     // 004a791e/25

    // COM-style vtable calls, this pushed first (matches texture_asset.cpp helpers):
    void *pRoot = g_pD3DContext_5fd488;                        // 004a7927 MOV EAX,[0x5fd488]
    void **pRootVtbl = *(void ***)pRoot;                       // 004a7927/2e
    int32_t hr = ((int32_t(__attribute__((stdcall)) *)(void *, void **, void *))
                      pRootVtbl[6])(pRoot, &pMat->pD3DMaterial, 0);  // CreateMaterial +0x18
    if (hr != 0) {                                             // 004a7934 TEST/JZ (NOT FAILED())
        Mem_Free(pNameDup);                                  // 004a7938
        if (pMat->name)                                        // 004a7943
            Mem_Free(pMat->name);                            // double-free of pNameDup (kept)
        if (pMat->pD3DMaterial) {                              // 004a7954
            void **pMatVtbl = *(void ***)pMat->pD3DMaterial;
            ((void(__attribute__((stdcall)) *)(void *))pMatVtbl[2])(pMat->pD3DMaterial); // Release +0x8
        }
        pMat->name = 0; pMat->unk04 = 0; pMat->hMaterial = 0;  // 004a7952..
        pMat->pD3DMaterial = 0; pMat->next = 0;                // 004a7965/67
        Mem_Free(pMat);                                      // 004a796a
        return 0;
    }

    {
        void **pMatVtbl = *(void ***)pMat->pD3DMaterial;
        // SetMaterial slot +0x10 (index 4), result unchecked (004a798b follows
        // the CALL with no TEST/Jcc):
        ((int32_t(__attribute__((stdcall)) *)(void *, const D3DMATERIAL2_Re *))
            pMatVtbl[4])(pMat->pD3DMaterial, &mat);            // 004a7988
        // GetHandle slot +0x18 (index 6), device = [0x005fd48c], unchecked:
        ((int32_t(__attribute__((stdcall)) *)(void *, void *, uint32_t *))
            pMatVtbl[6])(pMat->pD3DMaterial, g_pD3DDevice_5fd48c, &pMat->hMaterial); // 004a799b
    }
    pMat->next = g_pMaterialAssetList_5bdd78;                  // 004a79a3 [ESI+0x10]
    g_pMaterialAssetList_5bdd78 = pMat;                        // 004a79a6
    return pMat;
}
// first 5 bytes 83 ec 54 53 55 = SUB ESP,0x54; PUSH EBX; PUSH EBP (reply sig):
RE_REPLACE_SIG(0x004a7840, Explore_CreateMaterialWithTexture, "explore", "83ec545355");

// ---------------------------------------------------------------------------
// 0x004a79c0 Explore_InitD3DDefaultMatricesAndStates: __fastcall register args
// + __stdcall-style stack args, RET 0x8 (digest:691; single caller 0x00425360:0x004254d7).
// review 1126 #36 (call-site asm read THIS session: 004254cd MOV ECX,[EAX+0xda4] /
// 004254d4 MOV EDX,[EAX+0x8], pushes 004254c2 PUSH vp / 004254d3 PUSH [pInfo+0xc],
// CALL 004254d7): the caller passes ECX = [pInfo+0xda4] and EDX = [pInfo+0x8] in
// registers plus the two stack args. The body never loads those incoming registers
// into locals (004a79c3..004a79d4: only EBP <- [ESP+0x50] = stack arg 1), they are
// live only into the first vtable dispatch at 004a79d4 - modelled for fidelity;
// inEcx/inEdx below stay unused.
// (pDevice = stack arg 1 = game D3D device wrapper g_pD3DDevice_5fd48c, pParam2 =
// stack arg 2 = viewport object.)
// asm 004a79c0..004a7c00, 579 B; every vtable call PUSHes `this` last
// (COM-style, renderer_map.md:220-223: device vtbl +0x3c = CreateMatrix,
// +0x40 = SetMatrix, +0x4c = BeginScene, +0x50 = EndScene; +0x18 = Create-
// ExecuteBuffer thiscall, +0x20 = Execute). Matrix handle globals:
//   0x005b89b8 (scenevis.cpp:173, 004dad50 writes +0x50) = "view",
//   0x005b7bdc = "proj"  (matrix DATA of the view/proj/ident defaults lives in
//   0x005b78e0   "ident"  .rdata: 0x558e08 / 0x558dc8 / 0x558e48).
// Audit FIXED items confirmed in asm: handles are the GLOBAL addresses passed
// directly to CreateMatrix (004a79cb/7a0d/7a4c PUSH imm32), every failure test
// is TEST EAX,EAX / JZ -> return 0 (hr != 0, NOT FAILED); Lock failure returns
// 0 WITHOUT Release (004a7ae9..7aeb, the reply's Release was invented);
// the exec-buffer payload offsets: op7 STATETRANSFORM block starts at +0x14
// with payload {2, 0} at +0x18/+0x1c (004a7b4b ADD ESI,4 then 004a7b4e/50
// MOV [ESI]=2,[ESI+4]=EDX where EDX was XORed at 004a7b3f), STERENDER block at
// +0x20, EXIT at +0x3c, total instruction length = SUB ESI,EBX = 0x40 = 64
// (004a7ba6 -> [ESP+0x34] = execData+0x10 at 004a7bbe). The reply's original
// +4-shift and dwInstructionLength 68 were wrong.
// Device wrapper convention (all confirmed by stack-slot arithmetic of the
// pushes here, same as scenevis.cpp:166-170 CreateDefaultPropMaterialExecute
// Buffer): this pushed last, callee pops all args (RE_NOTES:1681 "RETs all").
// CreateExecuteBuffer(desc, &out, 0): the out slot is the CALLER'S OWN
// pDevice stack slot ([ESP+0x58] read back at 004a7ad8/7b8e/7bd7/7bea), the
// desc is 5 dwords {0x14, 1, 0, 0x40, lpData-after-Lock}.
// Matrix-handle globals (the CreateMatrix out slots pushed directly at
// 004a79cb/7a0d/7a4c) and the three default-matrix data blocks (.rdata,
// pushed to SetMatrix at 004a79f0/7a2f/7a6e). 0x005b78e0 also appears in
// scenevis.cpp:113 as g_hDefaultPropMaterial_5b78e0 (same slot, other role).

int32_t __attribute__((fastcall)) Explore_InitD3DDefaultMatricesAndStates(
    void *inEcx, void *inEdx, void *pDevice, void *pParam2)
{
    (void)inEcx; (void)inEdx;   // register args per review 1126 #36; dead in the 1998 body
    void **devVtbl = *(void ***)pDevice;
    void *const dev = pDevice;          // EBP (004a79c5); the pDevice slot is reused as the exec-buffer out slot
    int32_t hr;

    // CreateMatrix(&g) + SetMatrix(g, default matrix), x3 (004a79cb..004a7a85):
    hr = ((int32_t(__attribute__((stdcall)) *)(void *, uint32_t *))devVtbl[15])(
             pDevice, &g_hD3DViewMatrix_5b89b8);               // +0x3c
    if (hr != 0) return 0;
    hr = ((int32_t(__attribute__((stdcall)) *)(void *, uint32_t, const void *))devVtbl[16])(
             pDevice, g_hD3DViewMatrix_5b89b8, &g_ViewMat_00558e08); // +0x40
    if (hr != 0) return 0;
    hr = ((int32_t(__attribute__((stdcall)) *)(void *, uint32_t *))devVtbl[15])(
             pDevice, &g_hD3DProjMatrix_5b7bdc);
    if (hr != 0) return 0;
    hr = ((int32_t(__attribute__((stdcall)) *)(void *, uint32_t, const void *))devVtbl[16])(
             pDevice, g_hD3DProjMatrix_5b7bdc, g_pD3DMatrixData_558dc8);
    if (hr != 0) return 0;
    hr = ((int32_t(__attribute__((stdcall)) *)(void *, uint32_t *))devVtbl[15])(
             pDevice, &g_hDefaultPropMaterial_5b78e0);
    if (hr != 0) return 0;
    hr = ((int32_t(__attribute__((stdcall)) *)(void *, uint32_t, const void *))devVtbl[16])(
             pDevice, g_hDefaultPropMaterial_5b78e0, &g_matIdentity_558e48);
    if (hr != 0) return 0;

    // CreateExecuteBuffer(&desc, &out, 0) (004a7a88..004a7ac5):
    struct Desc {                       // desc at 004a7a8d..004a7ab9
        uint32_t dwSize;                // = 0x14 (004a7a99)
        uint32_t dwFlags;               // = 1   (004a7aa5; NOT the d3d.h SYSTEMMEMORY bit)
        uint32_t dw2;                   // = 0
        uint32_t dwBufferSize;          // = 0x40 (004a7ab1)
        uint8_t *lpData;                // filled by Lock
    } desc = {0x14, 1, 0, 0x40, 0};
    void *pOutSlot = (void *)&pDevice;  // 004a7a91 LEA EDX,[ESP+0x58] = own pDevice slot
    hr = ((int32_t(__attribute__((stdcall)) *)(void *, void *, void **, void *))devVtbl[6])(
             pDevice, &desc, (void **)pOutSlot, 0);            // +0x18
    if (hr != 0) return 0;
    void *pExecBuf = *(void **)pOutSlot;                       // 004a7ad8

    // Lock(&desc): fills desc.lpData. Failure returns 0 WITHOUT Release (audit).
    void **ebVtbl = *(void ***)pExecBuf;
    hr = ((int32_t(__attribute__((stdcall)) *)(void *, void *))ebVtbl[4])(pExecBuf, &desc); // +0x10
    if (hr != 0) return 0;

    // Build the 0x40-byte instruction stream (004a7afb..004a7b8a):
    uint8_t *p = desc.lpData;
    memset(p, 0, 0x40);                                       // STOSD x0x10 at 004a7b04
    p[0x00] = 6;   p[0x01] = 8;   *(uint16_t *)(p + 0x02) = 2; // D3DOP_MATRIXMULTIPLY
    *(uint32_t *)(p + 0x04) = 3;                              // D3DTRANSFORMCAPS_PROJECTION
    *(uint32_t *)(p + 0x08) = g_hD3DProjMatrix_5b7bdc;
    *(uint32_t *)(p + 0x0c) = 2;                              // D3DTRANSFORMCAPS_WORLD
    *(uint32_t *)(p + 0x10) = g_hDefaultPropMaterial_5b78e0;
    p[0x14] = 7;   p[0x15] = 8;   *(uint16_t *)(p + 0x16) = 1; // D3DOP_STATETRANSFORM
    *(uint32_t *)(p + 0x18) = 2;                              // WORLD
    *(uint32_t *)(p + 0x1c) = 0;                              // handle 0 (004a7b50, EDX=0)
    p[0x20] = 8;   p[0x21] = 8;   *(uint16_t *)(p + 0x22) = 3; // D3DOP_STATERENDER, 3 pairs
    *(uint32_t *)(p + 0x24) = 0x15; *(uint32_t *)(p + 0x28) = 1;   // ZENABLE
    *(uint32_t *)(p + 0x2c) = 0x09; *(uint32_t *)(p + 0x30) = 2;   // ALPHABLENDENABLE=2
    *(uint32_t *)(p + 0x34) = 0x1d; *(uint32_t *)(p + 0x38) = 1;   // SHADEMODE=1
    p[0x3c] = 11;  p[0x3d] = 0;   *(uint16_t *)(p + 0x3e) = 0;  // D3DOP_EXIT; end = +0x40

    ebVtbl = *(void ***)pExecBuf;                             // 004a7b92 reloads
    ((int32_t(__attribute__((stdcall)) *)(void *))ebVtbl[5])(pExecBuf);  // Unlock +0x14 (unchecked)

    struct ExecData {                  // 0x30 bytes zeroed, ECX=0xc STOSD 004a7ba8
        uint32_t d[12];
    } execData = {};
    execData.d[0] = sizeof(execData);                          // dwSize 0x30
    execData.d[4] = 0x40;                                      // instruction length (SUB ESI,EBX)
    ebVtbl = *(void ***)pExecBuf;                              // 004a7bc2
    ((int32_t(__attribute__((stdcall)) *)(void *, void *))ebVtbl[6])(pExecBuf, &execData); // +0x18

    ((int32_t(__attribute__((stdcall)) *)(void *))devVtbl[19])(dev);                // BeginScene +0x4c, PUSH EBP 004a7bcc
    // Execute(this, execbuf, viewport=pParam2, flags=2) (004a7bdb..7be0):
    ((int32_t(__attribute__((stdcall)) *)(void *, void *, void *, int32_t))devVtbl[8])(
        dev, pExecBuf, pParam2, 2);                            // +0x20
    ((int32_t(__attribute__((stdcall)) *)(void *))devVtbl[20])(dev);                // EndScene +0x50
    ebVtbl = *(void ***)pExecBuf;                              // 004a7bef reloads
    ((int32_t(__attribute__((stdcall)) *)(void *))ebVtbl[2])(pExecBuf); // Release +0x08
    return 1;
}
// first 5 bytes 83 ec 44 53 55 = SUB ESP,0x44; PUSH EBX; PUSH EBP (reply sig):
RE_REPLACE_SIG(0x004a79c0, Explore_InitD3DDefaultMatricesAndStates, "explore", "83ec445355");

// ---------------------------------------------------------------------------
// I37 chunk (session 137), M051_reply.txt: 0x004aa5b0 Explore_InitFortressHexMaterials
// __cdecl, RET 0. asm 004aa5b0..004aa6ba (267 B, dumped THIS session):
// - ESI = 0x005492b0 and walks to < 0x00549360 stride 0x10 (11 entries; the entry
//   fields sit at ESI-8/ESI-4/ESI+0/ESI+4, so the 16-byte table base is 0x005492a8).
//   Per entry CALL 0x004a7840 with ECX=[ESI-8] (material name), EDX=[ESI-4]
//   (texture name), stack arg1=[ESI+0] (0x50-byte material block), arg2=[ESI+4]
//   (texture flag) - matches the fastcall ECX/EDX+2-stack RET 8 convention noted
//   at 0x004a7840 above. Result NULL -> LAB_004aa6aa: FatalErrorBox(0x005599c8)
//   ("Can't create fortress top material."), return 0.
// - Then 5 fixed hex-highlight calls, each PUSH 0 / PUSH matData / XOR EDX / MOV ECX,name:
//   0x00556a84+"0x005493a8" fail 0x00559a6c, 0x00556a90+0x005493f8 fail 0x00559a44,
//   0x00556a78+0x00549448 fail 0x00559a18, 0x00556a6c+0x00549498 fail 0x005599ec,
//   0x00556b00+0x005494e8 fail 0x005599ec (grey reuses the yellow text - original quirk).
// All failure sites: PUSH msg / CALL 0x00425cb0 / ADD ESP,4 / XOR EAX,EAX / POP ESI / RET.
// 0x004a7840 is REBUILT above in this TU (Explore_CreateMaterialWithTexture) -> direct call.
struct FortressHexMatDef {             // the 16-byte entry (fields at table+0x10*i)
    char      *matName;                // +0x00 (read via [ESI-8])
    char      *texName;                // +0x04 (read via [ESI-4])
    void      *matData;                // +0x08 stack arg1 (0x50-byte D3DMATERIAL2 block)
    int32_t    texFlag;                // +0x0c stack arg2
};
static_assert(sizeof(FortressHexMatDef) == 0x10, "FortressHexMatDef");

int __cdecl Explore_InitFortressHexMaterials(void)
{
    const FortressHexMatDef *defs = g_aFortHexMatDefs_5492a8; // 004aa5b1 ESI=0x5492b0 = base+8
    for (int i = 0; i < 11; i++) {                                // 004aa5d3 CMP ESI,0x549360
        if (!Explore_CreateMaterialWithTexture(defs[i].matName, defs[i].texName,
                                               defs[i].matData, defs[i].texFlag)) {
            Stratosphere_FatalErrorBox(kStr_5599c8);             // 004aa6aa
            return 0;
        }
    }
    if (!Explore_CreateMaterialWithTexture(kStr_556a84, 0, g_p_5493a8, 0)) {
        Stratosphere_FatalErrorBox(kStr_559a6c);                 // 004aa5f2
        return 0;
    }
    if (!Explore_CreateMaterialWithTexture(kStr_556a90, 0, g_p_5493f8, 0)) {
        Stratosphere_FatalErrorBox(kStr_559a44);                 // 004aa61a
        return 0;
    }
    if (!Explore_CreateMaterialWithTexture(kStr_556a78, 0, g_p_549448, 0)) {
        Stratosphere_FatalErrorBox(kStr_559a18);                 // 004aa642
        return 0;
    }
    if (!Explore_CreateMaterialWithTexture(kStr_556a6c, 0, g_p_549498, 0)) {
        Stratosphere_FatalErrorBox(kStr_5599ec);                 // 004aa66a
        return 0;
    }
    if (!Explore_CreateMaterialWithTexture(kStr_556b00, 0, g_p_5494e8, 0)) {
        Stratosphere_FatalErrorBox(kStr_5599ec);                 // 004aa692
        return 0;
    }
    return 1;                                                     // 004aa6a3 MOV EAX,1
}
// first 5 bytes 56 be b0 92 54 = PUSH ESI; MOV ESI,0x5492b0 (reply sig "56beb0925400" trimmed):
RE_REPLACE_SIG(0x004aa5b0, Explore_InitFortressHexMaterials, "explore", "56beb09254");

// ---------------------------------------------------------------------------
// I37 chunk (session 137): 0x004ac9a0 Explore_UpdateDisplayPalette, __cdecl, RET 0.
// asm 004ac9a0..004acabb (284 B, dumped THIS session):
// - gate (004ac9a0..b4): [0x005fd268] (g_IsPalettizedMode, globals.h:564; the reply
//   called it "g_pD3DDevice" but only tests nonzero) must be nonzero AND
//   [0x00574b44] (windowed flag) must be zero, else the else-branch at 004aca7e.
// - both branches start CALL 0x004d68f0 (CSkyPalette_LoadWorldSkyPalette, REBUILT in
//   sky.cpp:598) with ECX = the immediate 0x005fcb80 (the system palette array, NOT a
//   pointer loaded from there - audit FIXED item confirmed: 004ac9ba b980cb5f00).
// - palette object [0x00574984]: TEST; JZ -> RET (004ac9c9/cb: NULL RETURNS, the
//   reply's first version had invented success paths; audit FIXED item confirmed).
// - SetEntries via vtable +0x18 (004ac9e2 ff5118): PUSH 0x5fcb80, 0x100, 0, 0, this
//   -> hr; MOV [0x005b3a50],EAX (g_lastBlitResult_5b3a50 slot - same scratch the
//   font blits use); nonzero -> FatalErrorBox(0x00559d80) then CONTINUE (004ac9f8
//   falls through, no return).
// - surfaces [0x005fe230] then [0x005fe22c]: SetPalette via vtable +0x7c (004aca0a
//   /004aca32 ff527c), NO null checks (audit FIXED item confirmed); each hr ->
//   [0x005b3a50], nonzero -> box(0x00559d58 / 0x00559d30) then continue.
// - [0x005fe234] vs [0x005fe230]: equal -> RET (004aca56/58); else SetPalette +0x7c,
//   hr -> [0x005b3a50], JZ RET else box(0x00559d08) RET.
// - else-branch 004aca7e..: LoadWorldSkyPalette; palette NULL -> RET (004aca8f);
//   SetEntries +0x18 same as above (box 0x00559d80); RET.
// MinGW ddraw.h types give the exact slots (SetEntries is the 6th palette method =
// +0x18, SetPalette is surface slot 0x7c).
#include <ddraw.h>   // IDirectDrawPalette / IDirectDrawSurface vtables (mpsetup.cpp precedent)

struct PaletteEntryRGBA;                                            // sky.h:147 (4-byte entry)
void __attribute__((thiscall)) CSkyPalette_LoadWorldSkyPalette(PaletteEntryRGBA *self); // 0x004d68f0, REBUILT sky.cpp:598


void __cdecl Explore_UpdateDisplayPalette(void)
{
    const PaletteEntryRGBA *pal = g_SystemPalette_5fcb80; // 004ac9ba MOV ECX,0x5fcb80
    if (g_IsPalettizedMode != 0 && g_bWindowedMode_574b44 == 0) {        // 004ac9a0..b4
        CSkyPalette_LoadWorldSkyPalette((PaletteEntryRGBA *)pal);        // 004ac9bf
        IDirectDrawPalette *pPal = g_pDDPalette_574984;                  // 004ac9c4
        if (!pPal)                                                       // 004ac9cb JZ RET
            return;
        HRESULT hr = pPal->SetEntries(0, 0, 0x100, (LPPALETTEENTRY)pal);  // CALL [ECX+0x18]
        g_lastBlitResult_5b3a50 = (int32_t)hr;                           // 004ac9e7
        if (hr != DD_OK)                                                 // 004ac9ec JZ falls through
            Stratosphere_FatalErrorBox(kStr_559d80);
        hr = g_pBackBuffer_5fe230->SetPalette(pPal);                     // 004ac9fb +0x7c, unchecked
        g_lastBlitResult_5b3a50 = (int32_t)hr;
        if (hr != DD_OK)
            Stratosphere_FatalErrorBox(kStr_559d58);
        hr = g_pPrimarySurface_5fe22c->SetPalette(pPal);                 // 004aca23 +0x7c
        g_lastBlitResult_5b3a50 = (int32_t)hr;
        if (hr != DD_OK)
            Stratosphere_FatalErrorBox(kStr_559d30);
        if ((IDirectDrawSurface3 *)g_BackBufferSurface_5fe234 != g_pBackBuffer_5fe230) { // 004aca4b..58
            hr = ((IDirectDrawSurface *)g_BackBufferSurface_5fe234)->SetPalette(pPal);
            g_lastBlitResult_5b3a50 = (int32_t)hr;
            if (hr != DD_OK)                                             // 004aca6e JZ RET
                Stratosphere_FatalErrorBox(kStr_559d08);
        }
    } else {
        CSkyPalette_LoadWorldSkyPalette((PaletteEntryRGBA *)pal);        // 004aca83
        IDirectDrawPalette *pPal = g_pDDPalette_574984;                  // 004aca88
        if (pPal) {
            HRESULT hr = pPal->SetEntries(0, 0, 0x100, (LPPALETTEENTRY)pal); // CALL [EDX+0x18]
            g_lastBlitResult_5b3a50 = (int32_t)hr;
            if (hr != DD_OK)
                Stratosphere_FatalErrorBox(kStr_559d80);
        }
    }
}
// first 5 bytes a1 68 d2 5f 00 = MOV EAX,[0x005fd268] (reply sig, 5 bytes already):
RE_REPLACE_SIG(0x004ac9a0, Explore_UpdateDisplayPalette, "explore", "a168d25f00");

// ---------------------------------------------------------------------------
// I37 chunk (session 137): the CModelAsset/model-node teardown trio
// 0x004ad290 / 0x004ad3d0 / 0x004ad410 + the list helper 0x004ad470.
// Structs not in the shared headers yet (modelmgr.h is the Modelmgr.cpp subsystem,
// a different class family); layouts verified against the asm dumped THIS session
// (decomp/strat_all.asm 004ad290..004ad3c8, 004ad3d0.., 004ad410.., 004ad470..):
//   CModelAsset: +0x00 char* name (freed 004ad2a3), +0x06/+0x08 two int16 counts
//   whose product = group count (MOVSX words 004ad2ab/af), +0x4e buffer ptr, +0x52
//   SModelMeshGroup** array. Group slot stride 0x20 (SUB ESI,0x20), slot fields
//   +0x00 exec-buffer (Release vtbl +0x8 at 004ad33e), +0x04 freed-magic 0x87654321
//   (004ad348), +0x08 cleared dword, +0x0c sub-node array ptr (elem size 0x98 from
//   PUSH 0x98 @004ad301), +0x10 anim-tex-patch chain head. Element arrays are
//   malloc'd with a count dword at -4 (MOV ECX,[EAX-4], free of EAX-4).
// SAnimTexPatchNode (0x10) and SModelSubNode (0x98): model_asset.h (one definition,
// work log 11.62). Included INSIDE the pack(1) block on purpose: this file always saw
// them with alignment 1; included before it (natural alignment, same offsets) GCC's
// code for this file changed (dll_hash `different`, tested).
// Old names here: SAnimTexPatchNode field_0/field_4/field_8/next = nChannelIdx/
// uCmdOffset/pTexAsset/pNext; SModelSubNode field_00 = pParentMatrix, unk_04 =
// matWorld, unk_48 = matLocal, w88/w8a/w8c/w8e = wFlags88/nLocatorId/nAnimChannel/
// nNumKeyframes.
#pragma pack(push, 1)
#include "model_asset.h"
// SModelMeshGroup and CModelAsset: model_asset.h above (work log 11.69). Old names
// here: pExecBuf/magic/unk_08/pAnimTexPatch = pExecuteBuffer/uMagicGuard/
// nNumSubNodes/pPatches; pName_0/wGroupsA/wGroupsB/unk_0a/p4e/m_ppGroups = pName/
// nDamageStates/nNumLODs/fAnimFrameDuration+matWorldCopy/paGroupCounts/ppGroups.
#pragma pack(pop)

// 0x004011a0: vector-of-objects element destructor loop. asm CALL sites
// 004ad2fb..004ad307: PUSH dtor, PUSH count, PUSH elemSize, PUSH vec / CALL; the next
// instruction (004ad30c PUSH EDI for free) shows NO caller cleanup: the callee's RET 0x10
// (004011ce) pops -> __stdcall (was __cdecl until 2026-11-08). Element dtor is
// __thiscall(ECX = element).
#define Ehvec_Dtor \
    RE_FUNC(void(__attribute__((stdcall)) *)(void *arr, size_t elemSize, int count, void(__attribute__((thiscall)) *)(void *)), 0x004011a0)

// prototypes (0x004ad410 / 0x004ad3d0 bodies below; REBUILT there)
void __attribute__((thiscall)) SAnimTexPatchNode_DestroyChain(SAnimTexPatchNode *self);
void __attribute__((thiscall)) SModelSubNode_Destroy(SModelSubNode *self);

// ---------------------------------------------------------------------------
// 0x004ad290 CModelAsset_ScalarDeletingDestructor: __thiscall(ECX = this) + stack
// arg flags (only its LOW BYTE is tested: MOV AL,[ESP+0x20]; TEST AL,1 at
// 004ad3a5/0c), RET 0x4 (c2 04 00 at 004ad3c8). asm 004ad290..004ad3c8 (315 B,
// dumped THIS session; the caller 0x004acede in Explore_ShutdownGameWorld = deleting dtor):
// - free name +0x00 if non-NULL (004ad29b..a8, CMP/JZ guard).
// - count = (int16)[+8] * (int16)[+6]; JLE skips the whole loop (004ad2ba/be).
//   The product is RE-COMPUTED at every loop bottom (004ad372..7f) - no m_ppGroups
//   NULL guard before indexing [EBP+0x52] (audit FIXED item confirmed).
// - per i: pGroup = m_ppGroups[i]; if NULL the teardown is skipped (JZ 004ad366)
//   BUT m_ppGroups[i] = 0 still executes (004ad36e, via INC EDI + [EAX+EDI*4-4]).
// - pGroup-4 = alloc base + element count (004ad2d2/d5); slots walked DOWN from
//   pGroup+(count-1)*0x20, loop var [ESP+0x10] JS-skips when count <= 0 (004ad2e4).
// - per slot (asm order 004ad2eb..53): pSubNodes != 0 -> ehvec_dtor(pSubNodes,
//   0x98, count@[sub-4], SModelSubNode_Destroy 0x004ad410) then Mem_Free(sub-4);
//   [slot+0xc]=0, [slot+0x8]=0 (both before the patch test, 004ad318/1d); patch
//   head [slot+0x10]: non-NULL -> thiscall 0x004ad3d0 then Mem_Free(head);
//   [slot+0x10]=0; exec buffer [slot]: non-NULL -> COM Release vtbl +0x8 (PUSH this,
//   CALL [EDX+8], stdcall); [slot]=0; [slot+4]=0x87654321.
// - after the slots: Mem_Free(pGroup-4); then m_ppGroups[i]=0 (always, above).
// - free [EBP+0x4e] if non-NULL (004ad385), free [EBP+0x52] if non-NULL (004ad395),
//   then +0x00/+0x4e/+0x52 all = 0 (004ad3a9..b1); flags byte & 1 -> Mem_Free(this)
//   (004ad3b6). Returns EAX = self even when self was just freed (original quirk,
//   004ad3c0 MOV EAX,EBP).
CModelAsset *__attribute__((thiscall)) CModelAsset_ScalarDeletingDestructor(CModelAsset *self, int32_t flags)
{
    if (self->pName != 0)
        Mem_Free(self->pName);                                // 004ad2a3

    if ((int16_t)self->nNumLODs * (int16_t)self->nDamageStates > 0) {  // 004ad2ab..be
        for (int i = 0; i < (int16_t)self->nNumLODs * (int16_t)self->nDamageStates; i++) { // 004ad372..7f recompute
            SModelMeshGroup *pGroup = self->ppGroups[i];        // 004ad2c4/c7
            if (pGroup != 0) {                                    // 004ad2cc JZ
                int32_t groupCount = *(int32_t *)((uint8_t *)pGroup - 4); // 004ad2d2
                void *pGroupAlloc = (uint8_t *)pGroup - 4;        // 004ad2d5
                for (int32_t j = groupCount - 1; j >= 0; j--) {   // 004ad2e3..e7/004ad341..53
                    SModelMeshGroup *pSlot = &pGroup[j];
                    if (pSlot->pSubNodes != 0) {                  // 004ad2eb..f3
                        int32_t subCount = *(int32_t *)((uint8_t *)pSlot->pSubNodes - 4);
                        void *pSubAlloc = (uint8_t *)pSlot->pSubNodes - 4;
                        Ehvec_Dtor(pSlot->pSubNodes, 0x98, subCount,
                                   (void (__attribute__((thiscall)) *)(void *))SModelSubNode_Destroy);
                        Mem_Free(pSubAlloc);                    // 004ad30c
                    }
                    SAnimTexPatchNode *pPatch = pSlot->pPatches; // 004ad315
                    pSlot->pSubNodes = 0;                         // 004ad318
                    pSlot->nNumSubNodes = 0;                            // 004ad31d
                    if (pPatch != 0) {                            // 004ad320
                        SAnimTexPatchNode_DestroyChain(pPatch);   // 004ad324 thiscall
                        Mem_Free(pPatch);                       // 004ad32a
                    }
                    void *pEB = pSlot->pExecuteBuffer;                  // 004ad332
                    pSlot->pPatches = 0;                     // 004ad334
                    if (pEB != 0) {                               // 004ad339
                        ((int32_t(__attribute__((stdcall)) *)(void *))
                            (*(void ***)pEB)[2])(pEB);            // Release +0x8, 004ad33e
                    }
                    pSlot->pExecuteBuffer = 0;                          // 004ad345
                    pSlot->uMagicGuard = 0x87654321;                    // 004ad348
                }
                Mem_Free(pGroupAlloc);                          // 004ad35d
            }
            self->ppGroups[i] = 0;                              // 004ad36e (ALSO when pGroup == 0)
        }
    }

    if (self->paGroupCounts != 0)
        Mem_Free(self->paGroupCounts);                                    // 004ad38c
    if (self->ppGroups != 0)
        Mem_Free(self->ppGroups);                             // 004ad39c
    self->pName = 0;                                            // 004ad3a9
    self->paGroupCounts = 0;                                                // 004ad3ae
    self->ppGroups = 0;                                         // 004ad3b1
    if (flags & 1)                                                // 004ad3ac TEST AL,0x1
        Mem_Free(self);                                         // 004ad3b7
    return self;                                                  // 004ad3c0 MOV EAX,EBP (dangling when freed)
}
// first 5 bytes 83 ec 0c 53 55 = SUB ESP,0xc; PUSH EBX; PUSH EBP (reply sig, 5 bytes):
RE_REPLACE_SIG(0x004ad290, CModelAsset_ScalarDeletingDestructor, "explore", "83ec0c5355");

// ---------------------------------------------------------------------------
// 0x004ad3d0 SAnimTexPatchNode_DestroyChain: __thiscall(ECX = node head), plain RET.
// asm 004ad3d0..004ad408 (57 B, dumped THIS session): EDI = head->next; if non-NULL:
// recursive CALL 0x004ad3d0 with ECX = next (004ad3db/dd), then Mem_Free(next)
// (PUSH/ADD ESP,4 - the node below the head, the HEAD itself is freed by the caller
// at 004ad32a). Then clear +0x08, +0x00, +0x04, +0x0c (004ad3eb..ff).
void __attribute__((thiscall)) SAnimTexPatchNode_DestroyChain(SAnimTexPatchNode *self)
{
    SAnimTexPatchNode *pNext = self->pNext;                       // 004ad3d4
    if (pNext != 0) {                                             // 004ad3d9
        SAnimTexPatchNode_DestroyChain(pNext);                    // 004ad3dd
        Mem_Free(pNext);                                        // 004ad3e3
    }
    self->pTexAsset = 0;                                          // 004ad3eb
    self->nChannelIdx = 0;                                          // 004ad3f2
    self->uCmdOffset = 0;                                          // 004ad3f8
    self->pNext = 0;                                              // 004ad3ff
}
// first 5 bytes 56 8b f1 57 8b = PUSH ESI; MOV ESI,ECX; PUSH EDI; MOV EDI,[ESI+0xc]
// (reply sig "568bf1578b7e0c" trimmed to 5):
RE_REPLACE_SIG(0x004ad3d0, SAnimTexPatchNode_DestroyChain, "explore", "568bf1578b");

// ---------------------------------------------------------------------------
// 0x004ad410 SModelSubNode_Destroy: __thiscall(ECX = sub-node), plain RET.
// asm 004ad410..004ad46f (96 B, dumped THIS session):
// - hD3DMatrix [+0x44] != 0 AND pD3DDevice [+0x94] != 0 -> COM-style call
//   PUSH handle; PUSH device; CALL [deviceVtbl + 0x48] (slot 18 =
//   IDirect3DDevice::DeleteMatrix; this pushed last = first arg); then [+0x44] = 0
//   (004ad416..2e).
// - Mem_Free([+0x90] keyframes) UNCONDITIONALLY - no NULL guard in the asm
//   (004ad431..38 PUSH EAX / CALL 0x00523220 / ADD ESP,4; audit FIXED item
//   confirmed; free(0) is a no-op so the original relies on the allocator).
// - clear: dword +0x00, dword +0x44, words +0x88/+0x8c/+0x8a, dword +0x94,
//   dword +0x90, word +0x8e (004ad440..66).
void __attribute__((thiscall)) SModelSubNode_Destroy(SModelSubNode *self)
{
    if (self->hD3DMatrix != 0 && self->pD3DDevice != 0) {         // 004ad416..25
        void **devVtbl = *(void ***)self->pD3DDevice;             // 004ad427
        ((int32_t(__attribute__((stdcall)) *)(void *, uint32_t))
            devVtbl[18])(self->pD3DDevice, self->hD3DMatrix);     // DeleteMatrix +0x48, 004ad42b
        self->hD3DMatrix = 0;                                     // 004ad42e
    }
    Mem_Free(self->pKeyframes);                                 // 004ad438, no guard
    self->pParentMatrix = 0;                                         // 004ad440
    self->hD3DMatrix = 0;                                         // 004ad442
    self->wFlags88 = 0;                                              // 004ad445
    self->nAnimChannel = 0;                                              // 004ad44c
    self->nLocatorId = 0;                                              // 004ad453
    self->pD3DDevice = 0;                                         // 004ad45a
    self->pKeyframes = 0;                                         // 004ad460
    self->nNumKeyframes = 0;                                              // 004ad466
}
// first 5 bytes 56 8b f1 57 33 = PUSH ESI; MOV ESI,ECX; PUSH EDI; XOR EDI,EDI
// (reply sig "568bf15733ff" trimmed to 5):
RE_REPLACE_SIG(0x004ad410, SModelSubNode_Destroy, "explore", "568bf15733");

// ---------------------------------------------------------------------------
// 0x004ad470 CPtrList_PopFront: __thiscall(ECX = CPtrList*), plain RET, EAX = bool.
// asm 004ad470..004ad4c9 (90 B, dumped THIS session); CPtrNode/CPtrList now live in
// src/game/containers.h (asm-checked there this session). Callers: 0x004acefb/004acf09
// (Explore_ShutdownGameWorld, the model delete path) and 0x004cbd00/0x004cbdb2 (unit_texture3 area,
// RE_NOTES:6978).
// - head [ECX] == 0 -> EAX = 0, RET (004ad475/77, LAB_004ad4c6).
// - count [ECX+0xc]-- (004ad47b/83); cursor [ECX+8] == old head ->
//   cursor = head->next [node+4] (004ad488..8f).
// - head = old->next; when the new head is NULL: tail(+4), cursor(+8) and
//   cursorValid(+0x10) all = 0 (004ad49d..a3), else newHead->prev(+8) = 0 (004ad4a8).
// - old node: the asm re-tests it non-NULL (redundant, already known) then
//   prev=0, next=0, Mem_Free(node) (004ad4b0..bb); return 1 (004ad4be).
#include "containers.h"   // CPtrNode / CPtrList

int __attribute__((thiscall)) CPtrList_PopFront(CPtrList *self)
{
    CPtrNode *pHead = self->head;                                 // 004ad470
    if (pHead == 0)                                               // 004ad477
        return 0;
    self->count--;                                                // 004ad47b/83
    if (self->cursor == pHead)                                    // 004ad488
        self->cursor = pHead->next;                               // 004ad48c/8f
    CPtrNode *pNew = pHead->next;                                 // 004ad494
    self->head = pNew;                                            // 004ad499
    if (pNew == 0) {                                              // 004ad49b
        self->tail = 0;                                           // 004ad49d
        self->cursor = 0;                                         // 004ad4a0
        self->cursorValid = 0;                                    // 004ad4a3
    } else {
        pNew->prev = 0;                                           // 004ad4a8
    }
    pHead->prev = 0;                                              // 004ad4b0
    pHead->next = 0;                                              // 004ad4b3
    Mem_Free(pHead);                                            // 004ad4b6
    return 1;                                                     // 004ad4be MOV EAX,1
}
// first 5 bytes 8b 01 56 33 f6 = MOV EAX,[ECX]; PUSH ESI; XOR ESI,ESI (reply sig, 5 bytes):
RE_REPLACE_SIG(0x004ad470, CPtrList_PopFront, "explore", "8b015633f6");

// ---------------------------------------------------------------------------
// I37 chunk 2 (session 138): M051_reply container / world-teardown helpers.
// All six bodies re-read from decomp/strat_all.asm THIS session (fnctx.py output);
// every address and byte quoted below came from that output. CPtrList/CPtrNode and
// CDynArray/CDynArrayPtrOwner come from src/game/containers.h (the reply's
// "CDynArrayHeader {data,count}" is just the head of the 0x18 CDynArray -
// containers.h:57-65). Callers of all four list/array helpers: Explore_ShutdownGameWorld
// (0x004acb07/acc9c/acecf/acee9) - the fortress-model teardown, not rebuilt yet.
// ---------------------------------------------------------------------------

// 0x004ad4d0 CPtrList_GetCurrent: __thiscall(ECX = CPtrList*, stack arg = void**),
// RET 0x4 (004ad4f8; digest:704 confirms RET 4 for ad4d0/ad500), size 43
// (004ad4d0..004ad4f8, THIS session).
// - cursor [ECX+8] == 0: EAX = head [ECX]; EDX = (head != 0) via XOR/TEST/SETNZ;
//   cursor = EAX, cursorValid [ECX+0x10] = EDX (004ad4d7..e3).
// - then cursor [ECX+8] != 0: MOV EDX,[ESP+4]; EAX = cursor->data [node+0];
//   MOV [EDX],EAX -> *outValue = cursor->data (004ad4ed..f3); NOT gated on
//   cursorValid.
// - return cursorValid [ECX+0x10] (004ad4f5); callee pops the 4-byte arg.
int __attribute__((thiscall)) CPtrList_GetCurrent(CPtrList *self, void **outValue)
{
    if (self->cursor == 0) {                                      // 004ad4d3
        self->cursor = self->head;                                // 004ad4e0
        self->cursorValid = (self->head != 0) ? 1 : 0;            // 004ad4d9..dd SETNZ
    }
    if (self->cursor != 0)                                        // 004ad4eb
        *outValue = self->cursor->data;                           // 004ad4ed..f3
    return self->cursorValid;                                     // 004ad4f5
}
// first 5 bytes 8b 41 08 85 c0 = MOV EAX,[ECX+8]; TEST EAX,EAX (reply sig, 5 bytes):
RE_REPLACE_SIG(0x004ad4d0, CPtrList_GetCurrent, "explore", "8b410885c0");

// 0x004ad500 CPtrList_AdvanceCursor: __thiscall(ECX, 4-byte stack arg never read),
// RET 0x4 (004ad522/004ad537), size 58 (004ad500..004ad537, THIS session).
// - cursor != 0: EDX = cursorValid [ECX+0x10] + 1 (004ad507/0d);
//   EAX = cursor->next [node+4]; cursor = EAX (004ad50a/0e); cursorValid = EDX
//   (004ad513); if EAX == 0 -> cursorValid = 0, return 0 (004ad516..22);
//   else return cursorValid (004ad534).
// - cursor == 0: cursor = head; cursorValid = (head != 0) (XOR/TEST/SETNZ
//   004ad525..31); return cursorValid.
int __attribute__((thiscall)) CPtrList_AdvanceCursor(CPtrList *self, int dummy)
{
    (void)dummy;                                                  // no [ESP+4] read in asm
    if (self->cursor != 0) {                                      // 004ad503
        self->cursorValid++;                                      // 004ad507/0d/13
        self->cursor = self->cursor->next;                        // 004ad50a/0e
        if (self->cursor == 0) {                                  // 004ad511/16
            self->cursorValid = 0;                                // 004ad518
            return 0;                                             // 004ad51f..22
        }
        return self->cursorValid;                                 // 004ad534
    }
    self->cursor = self->head;                                    // 004ad52e
    self->cursorValid = (self->head != 0) ? 1 : 0;                // 004ad527..2b SETNZ
    return self->cursorValid;
}
// first 5 bytes 8b 41 08 85 c0 = MOV EAX,[ECX+8]; TEST EAX,EAX (reply sig, 5 bytes;
// identical to ad4d0 - signatures are per address, that is fine):
RE_REPLACE_SIG(0x004ad500, CPtrList_AdvanceCursor, "explore", "8b410885c0");

// 0x004ad540 CDynArrayPtrOwner_FreeAllElements: __thiscall(ECX = CDynArrayPtrOwner*),
// plain RET (004ad579), size 58 (004ad540..004ad579, THIS session).
// - bIsOwner [ECX+4] == 0 -> RET (004ad544/47).
// - pArray == 0: count = 0 (XOR EDI,EDI 004ad554), data = 0 (TEST EAX,EAX / JZ
//   skips MOV EAX,[EAX] at 004ad556..5a); else count = nCount [pArray+4]
//   (004ad54f), data = pData [pArray] (004ad55a).
// - ONLY count gates the loop (TEST EDI,EDI / JLE 004ad55c/5e): the reply's extra
//   "ppData != NULL" guard is invented - audit STEP 3 fix confirmed in asm (no test
//   of the data pointer; ESI = data deref at 004ad562).
// - loop 004ad562..75: element != 0 -> PUSH elem / CALL 0x00523220 (Mem_Free,
//   cdecl PUSH+ADD ESP,4 - same target as dialogs.cpp:366); step 4, DEC count.
void __attribute__((thiscall)) CDynArrayPtrOwner_FreeAllElements(CDynArrayPtrOwner *self)
{
    if (self->bIsOwner != 0) {                                    // 004ad544
        int count = (self->pArray != 0) ? self->pArray->nCount : 0;     // 004ad54b..54
        void **ppData = (self->pArray != 0) ? (void **)self->pArray->pData : 0;  // 004ad556..5a
        if (count > 0) {                                          // 004ad55c
            for (int i = 0; i < count; i++) {                     // 004ad562..75
                if (ppData[i] != 0)
                    Mem_Free(ppData[i]);                        // 004ad569 CALL 0x00523220
            }
        }
    }
}
// first 5 bytes 8b 41 04 56 85 = MOV EAX,[ECX+4]; PUSH ESI; TEST EAX,EAX
// (reply sig "8b41045685c0" trimmed to 5 per check_hooks rule):
RE_REPLACE_SIG(0x004ad540, CDynArrayPtrOwner_FreeAllElements, "explore", "8b41045685");

// 0x004ad580 CFortressPoolOwner_DestroyAllFortresses: __thiscall(ECX), plain RET
// (004ad5c2), size 67 - the function ENDS at 004ad5c2; Ghidra bundled unrelated code
// to 0x004ad762 (digest:699-700; this session's asm dump stops at the RET).
// Same pArray/count shape as 0x004ad540 (004ad58c..9d): pArray == 0 -> count 0 /
// data 0, only TEST EBX,EBX (count > 0) gates the loop - no data-pointer guard
// (audit STEP 3 fix confirmed). Per non-NULL element (004ad5a3..b6):
//   MOV ECX,ESI / CALL 0x0042ce30  -> CFortress dtor, thiscall(ECX), no stack arg;
//   PUSH ESI / CALL 0x00523220 / ADD ESP,4 -> Mem_Free. Loop ADD EDI,4/DEC EBX/JNZ
//   (004ad5b9..bd). 0x0042ce30 was not referenced anywhere in src/ before (grep).
#define CFortress_Destruct RE_FUNC(void (__thiscall *)(CFortress *), 0x0042ce30)
void __attribute__((thiscall)) CFortressPoolOwner_DestroyAllFortresses(CDynArrayPtrOwner *self)
{
    if (self->bIsOwner != 0) {                                    // 004ad586/88
        int count = (self->pArray != 0) ? self->pArray->nCount : 0;       // 004ad58c..95
        CFortress **ppF = (self->pArray != 0)
                        ? (CFortress **)self->pArray->pData : 0;          // 004ad597..9b
        if (count > 0) {                                          // 004ad59d/9f
            for (int i = 0; i < count; i++) {                     // 004ad5a3..bd
                CFortress *pF = ppF[i];                           // 004ad5a3
                if (pF != 0) {                                    // 004ad5a5/74
                    CFortress_Destruct(pF);                       // 004ad5ab
                    Mem_Free(pF);                               // 004ad5b1
                }
            }
        }
    }
}
// first 5 bytes 8b 41 04 53 56 = MOV EAX,[ECX+4]; PUSH EBX; PUSH ESI (reply sig):
RE_REPLACE_SIG(0x004ad580, CFortressPoolOwner_DestroyAllFortresses, "explore", "8b41045356");

// 0x004ad770 Explore_FatalErrorExit: __fastcall ECX = message string, RET 0 at call
// sites (menu_widgets.h:499-501; digest:271-273 - every caller MOV ECX,msg / CALL).
// 14 bytes 004ad770..004ad77e (THIS session; digest:700: Ghidra bundled to 0x004ad912):
//   PUSH ECX / CALL 0x00425cb0 / ADD ESP,4 / JMP 0x00425b00.
//   0x00425cb0 = Stratosphere_FatalErrorBox (cdecl (const char *, ...), macro at explore.cpp:2204),
//   0x00425b00 = App_Shutdown (cdecl (void), macro at explore.cpp:2205) - a TAIL
//   jump: the original never returns. Rebuilt as two sequential calls; App_Shutdown
//   exits the process, so the difference is unobservable.
void __attribute__((fastcall)) Explore_FatalErrorExit(const char *msg)
{
    Stratosphere_FatalErrorBox(msg);                                          // 004ad771 CALL 0x00425cb0
    App_Shutdown();                                               // 004ad779 JMP 0x00425b00
}
// first 5 bytes 51 e8 3a 85 f7 = PUSH ECX; CALL rel32
// (reply sig "51e83a85f7ff" trimmed to 5):
RE_REPLACE_SIG(0x004ad770, Explore_FatalErrorExit, "explore", "51e83a85f7");

// 0x004ad920 FastMath_Atan2: __stdcall, stack args y = [ESP+4], x = [ESP+8],
// RET 0x8 (004ad9ea; digest:703 - stdcall callee-pops, not cdecl), size 205
// (004ad920..004ad9ec, THIS session). Arg order proven at explore.cpp:336 caller
// (PUSH dz then PUSH dx -> dx at [ESP+4] = first param = "y" of atan2(sin-axis,
// cos-axis): FastMath_Atan2(dx, dz) is a north-referenced bearing).
// Constants, ORIGINAL-EXE BYTES verified twice this session (Ghidra read_memory
// 0x0053d038, then a direct python struct.unpack of original/strat.exe .rdata at
// the same VAs - the file bytes are ground truth; an intermediate hand-read of
// the Ghidra hex line that claimed 0.5f at 0x0053d04c was a transcription slip
// and is corrected here):
//   [0x0053d038] = 3.14159274f   [0x0053d03c] = 1.7320508f
//   [0x0053d040] = 2.5f          [0x0053d044] = 0.5f  (pi/2 multiplier)
//   [0x0053d048] = 0.25f (pi/4)  [0x0053d04c] = 0.0f  (ALL four FCOMP operands)
//   [0x0053d050] = double -4096.0
// The abs blocks test C3|C0 (TEST AH,0x41 -> "<= 0.0f", +-0.0 also negated);
// the quadrant tests use ONLY C0 (TEST AH,0x1 -> strict "< 0.0f").
// Table: 4096 floats at 0x0055ddc8 (Ghidra read_memory 64 B: 0, ~9.8e-5, ...
// ascending), read at base - (idx<<2) with idx = ftol(...) <= 0.
// Flow (x87):
// - f1 = (y <= 0.0f) ? -y : y (FLD/FCOMP 0.0f/FLD/FNSTSW/TEST AH,0x41/FCHS
//   004ad920..35); f2 = (x <= 0.0f) ? -x : x (004ad937..4c).
// - FLD ST1 / FCOMP ST(1) / TEST AH,0x1 (C0 = f1 < f2), 004ad94e..57:
//   f1 < f2: FXCH; FMUL qword [0x0053d050] (-4096.0); FDIVRP de f9 = st0/st1
//   -> (f1*-4096.0)/f2; CALL 0x005283d0 (__ftol, pops its x87 arg); SHL EAX,2;
//   ECX = 0x0055ddc8 - EAX; FLD [ECX] -> angle = table[-4*idx] (004ad959..76).
// - f1 >= f2 (LAB_004ad978): FLD ST1/FCOMP again, TEST AH,0x41 (C3|C0): equal
//   -> 004ad9b0: FSTP ST0 twice (the two f-values), FLD [0x0053d038] * [0x0053d048]
//   = pi * 0.25f (pi/4).
//   f1 > f2 (fallthrough 004ad983): FMUL -4096.0 on f2; FLD pi; FXCH ST2;
//   FDIVRP -> st0/st1 = (f2*-4096.0)/f1, popped by __ftol (004ad99d) leaving
//   st0 = pi from st2-rearranged stack; FMUL [0x0053d044] (0.5) -> pi/2;
//   FSUB dword [0x0055ddc8 + idx*-4] (004ad9ac) -> angle = pi/2 - table[-4*idx].
//   objdump operand text at both DE F9 sites: "fdivrp %st,%st(1)" =
//   FDIVRP ST(1),ST(0) -> top = ST(1)/ST(0), pop ST(0). The CALL 0x005283d0
//   (__ftol) POPS its x87 argument: PROVEN end-to-end by
//   src/selftest/st_fastmath.cpp case 2 (y=0.63, x=0.11, f1>f2 branch): the
//   original returns 0x3FB2F0EA = pi/2 - table[715] (idx=-715); the Ghidra
//   model that keeps the ftol argument ("frac - table[]") gives -715.3 and
//   failed the differential test against the original exe.
// - quadrant: x < 0.0f -> angle = pi - angle (004ad9c0..d1: FLD [ESP+8]/FCOMP
//   0.0f/TEST AH,0x1 (C0 only, strict <)/FSUBR dword [0x0053d038]);
//   y < 0.0f -> angle = -angle (004ad9d7..e8 FCHS).
// x87 note: MinGW32 default codegen (no SSE) keeps the intermediates in the
// 80-bit stack like the original FMUL/FDIVRP/__ftol chain. NaN inputs follow the
// unordered flags (C3|C2|C0) since 11.66; the self-tests of the AI steering callers
// (0x004bd120, 0x004bd880) feed NaN. Differential self-test: 500 random cases incl.
// +-0 and NaN, byte-exact on the 80-bit return (st_fastmath.cpp).
// Q12 (work log 11.65): the original returns the UNROUNDED 80-bit angle in ST0 (no FSTP
// before RET 0x8 at 004ad9ea); a caller that uses ST0 without storing it sees all 64
// mantissa bits. The hooked body therefore returns long double. FastMath_Atan2 below
// keeps the float signature of projectile.h for the C-name callers (fortress.cpp has its
// own float declaration and was another lane's dirty file): those still get a rounded
// value, as before (queue row Q20).
long double __attribute__((stdcall)) FastMath_Atan2(float y, float x)
{
    const float *table = k_f_55ddc8;
    // pi is LOADED from .rdata 0x0053d038 (0x40490fdb) like the original, not written as
    // a decimal literal: under -fexcess-precision=standard g++ may evaluate 3.14159274f
    // as the long double 3.14159274 (case 35: y=437.5, x=-122 came out 1 ulp low).
    const long double pi = (long double)k_f_53d038;
    // Q13/Q14 (work log 11.66): NaN. Every FCOMP here sets C3, C2 and C0 on an unordered
    // compare, so a NaN argument is negated by the abs tests, takes the f1 < f2 branch
    // (C0), gets index 0 from __ftol (FISTP qword of NaN = 0x8000000000000000, EAX = low
    // dword 0) and so angle = table[0] = 0, and then fires BOTH quadrant tests (C0): the
    // original returns -pi for (NaN, NaN). The C comparisons are false on NaN, so the
    // X87_C0 / X87_C0C3 helpers (projectile.h) and x87_ftol (x87.h) are used instead.
    long double f1 = X87_C0C3(y, 0.0f) ? -(long double)y : (long double)y; // 004ad920..35 (TEST AH,0x41)
    long double f2 = X87_C0C3(x, 0.0f) ? -(long double)x : (long double)x; // 004ad937..4c
    // long double: the original keeps angle in ST0 through pi/2 - table, pi - angle
    // and FCHS (a float local double-rounds under -fexcess-precision=standard; found
    // 2026-11-08, self-test case 38).
    long double angle;
    if (X87_C0(f1, f2)) {                             // 004ad957 (C0: less or NaN)
        int idx = x87_ftol(f1 * -4096.0L / f2);       // 004ad959..65 80-bit, CALL __ftol
        angle = table[-idx];                          // 004ad96a..74 (SUB ECX,EAX)
    } else if (X87_C0C3(f1, f2)) {                    // 004ad981 (C3|C0; NaN cannot reach it)
        angle = pi * (long double)k_f_53d048;     // 004ad9b4/9ba
    } else {                                          // f1 > f2, 004ad983
        int idx = x87_ftol(f2 * -4096.0L / f1);       // 004ad983..9d, CALL __ftol
        angle = pi * (long double)k_f_53d044 - (long double)table[-idx]; // 004ad995..ac
    }
    if (X87_C0(x, 0.0f))                              // 004ad9c0..cf (TEST AH,1: < or NaN)
        angle = pi - angle;     // 004ad9d1 FSUBR
    if (X87_C0(y, 0.0f))                              // 004ad9d7..e6
        angle = -angle;                               // 004ad9e8 FCHS
    return angle;                                     // 004ad9ea RET 0x8 (ST0, 80-bit)
}
// first 5 bytes d9 44 24 04 d8 = FLD dword [ESP+4]; (next instr FCOMP opcode)
// (reply sig "d9442404d81d4cd05300" trimmed to 5):
RE_REPLACE_SIG(0x004ad920, FastMath_Atan2, "explore", "d9442404d8");

// 0x004ad9f0 FastMath_Tan: __stdcall, float arg at [ESP+4], RET 4 (004ada1f /
// 004ada29), size 60 (004ad9f0..004ada2c, THIS session). tan(angle) from the
// original's float table; asm flow THIS session:
// - 004ad9f0 FLD dword [0x0053d038] (= 3.14159274f, original file bytes);
//   004ad9f6 FDIVR qword [0x0053d058] (= 8192.0, file bytes) -> st0 = 8192.0/pi
//   in 80-bit; 004ad9fc FMUL dword [ESP+4] -> (8192/pi)*angle; 004ada00 CALL
//   0x005283d0 (__ftol, pops its x87 arg, session 138); 004ada05 AND EAX,0x1fff.
//   The pi/8192 constants are LOADED from their .rdata VAs (not literals) so the
//   divide runs on the x87 stack at 80-bit: folded to double at compile time it
//   is one rounding different, and angles near k*pi/8192 put the product within
//   an ulp of an integer index, where that flips the truncated idx (the
//   self-test feeds exactly such multiples).
// - 004ada0a..0f CMP EAX,0x1000 / JLE 0x004ada22: idx <= 0x1000 ->
//   004ada22 FLD [EAX*4 + 0x559dc0]: table T[k] = tan(k*pi/8192), T[0]=0,
//   T[1]=0.000383495... (file bytes), covering indices 0..0x1000.
// - else 004ada11..1d: SHL EAX,2; ECX = 0x00561dc0 (= 0x00559dc0 + 0x8000) -
//   EAX; FLD [ECX]; FCHS: reads T[0x2000-idx] and negates (odd + pi-period
//   fold: tan(theta) = -tan(2pi-theta)).
float __attribute__((stdcall)) FastMath_Tan(float angle)
{
    // 127i-28: x87_ftol over the 80-bit chain (FLD pi / FDIVR qword 8192.0 /
    // FMUL angle, asm 004ad9f0..00, see header above). The old plain (int)
    // double cast emitted cvttsd2si, which SATURATES to 0x80000000 once the
    // product leaves int32; & 0x1fff then indexed 0 and returned 0.0f. The
    // original CALLs __ftol 0x005283d0: FISTP QWORD + low dword -> WRAPS.
    // Repro 004ad9f0 seed 42122757: idx orig 0x120 (T[0x120]=0.110897914) vs
    // 0 (T[0]=0.0f). Same class as the 0x0050daa0 fix (session 416, RE_NOTES).
    int idx = x87_ftol((ld)g_53d058 / (ld)k_f_53d038 * (ld)angle) & 0x1fff;   // 004ad9f0..05
    if (idx <= 0x1000)                                               // 004ada0f
        return RE_GLOBAL(const float, 0x00559dc0 + idx * 4);         // 004ada22
    return -RE_GLOBAL(const float, 0x00561dc0 - idx * 4);            // 004ada1b..1d
}
// first 5 bytes d9 05 38 d0 53 = FLD dword [0x0053d038]
// (reply sig "d90538d05300" trimmed to 5):
RE_REPLACE_SIG(0x004ad9f0, FastMath_Tan, "explore", "d90538d053");

// 0x004ada30 FastMath_Cos: __stdcall, float arg at [ESP+4], RET 4 (004ada6b/83/
// 96/a7), size 122 (004ada30..004adaa9, THIS session). Quarter-wave cos: table
// C[k] = cos(k*pi/8192), 0x1001 floats at 0x00561dc8 (file bytes head 1,1,1,
// 0.999999,...). Note C uses a FLOAT 8192.0f here where Tan used a DOUBLE
// 8192.0 at 0x0053d058 - the multiplier constant is 0x0053d060 (8192.0f, file
// bytes), loaded from its VA so the 8192/pi divide stays on the x87 stack at
// 80-bit (same trap as FastMath_Tan). Asm THIS session:
// - 004ada30 FLD dword [ESP+4]; 004ada34 FCOM dword [0x0053d04c] (= 0.0f);
//   FNSTSW/TEST AH,0x1 (C0 only: strict angle < 0, +-0 not negated) / JZ /
//   FCHS 004ada3f..41 -> a = |angle|.
// - 004ada43 FLD dword [0x0053d060]; 004ada49 FDIV dword [0x0053d038] -> q =
//   8192.0f/pi (80-bit); 004ada4f FMUL ST1 -> q*a; 004ada51 CALL 0x005283d0
//   (__ftol pops q*a); 004ada56 AND EAX,0x3fff; 004ada60 FSTP ST0 discards the
//   leftover a (invisible to C).
// - 004ada62 JG (idx > 0x1000): else 004ada64 FLD [EAX*4+0x561dc8] = C[idx].
// - 004ada6e CMP 0x2000, JG: else 004ada75..81 FLD [0x569dc8 - 4*idx] =
//   C[0x2000-idx]; FCHS (cos t = -cos(pi-t)), idx in (0x1000,0x2000].
// - 004ada86 CMP 0x3000, JG: else 004ada8d..94 FLD [0x559dc8 + 4*idx] =
//   C[idx-0x2000]; FCHS (cos(t+pi) = -cos t), idx in (0x2000,0x3000].
//   (0x00559dc8 = 0x00561dc8 - 0x8000.)
// - 004ada99..a0: EDX = 0x4000 - idx; FLD [EDX*4 + 0x561dc8] = C[0x4000-idx]
//   (cos(2pi-t) = cos t), idx in (0x3000,0x3fff].
float __attribute__((stdcall)) FastMath_Cos(float angle)
{
    const float  pi    = k_f_53d038;        // 3.14159274f
    const float  k8192 = k_f_53d060;        // 8192.0f
    float a = (angle < 0.0f) ? -angle : angle;                      // 004ada34..41
    // __ftol 0x005283d0 (asm this session, T7 session 217): FSTCW; OR AH,0xC (truncate);
    // FISTP QWORD; FLDCW; EAX = LOW DWORD, EDX = high. The caller ANDs EAX (004ada56), so
    // the index is (low32 of the int64 truncation) & 0x3fff: |q*a| < 2^63 keeps folding
    // even when q*a > 2^31 (a C (int) cast would saturate to INT32_MIN -> idx 0), and
    // |q*a| >= 2^63 gives INT64_MIN -> EAX 0.
    // M143g (review 1126 #44, asm re-read 2026-11-28): the asm keeps BOTH the 8192/pi
    // quotient and the product in 80-bit registers: 004ada43 FLD dword [0x0053d060]
    // (8192.0f), 004ada49 FDIV dword [0x0053d038] (pi), 004ada4f FMUL ST1 (a), and
    // 004ada51 CALL __ftol pops that 80-bit product. The old float expression rounded
    // q = 8192f/pi and the product to 24-bit float, and a plain (long long) cast
    // truncates with the CURRENT control word instead of __ftol's FSTCW/OR AH,0xC
    // dance. Load the constants through `ld` so divide+product run on the x87 stack,
    // and convert via x87_ftol - the same shape the 0x004ad9f0 FastMath_Tan line above
    // already uses (that one self-tests angles near k*pi/8192; st_fastmath.cpp 300
    // cases cover this function, including near-integer products).
    int idx = x87_ftol((ld)k8192 / (ld)pi * (ld)a) & 0x3fff;        // 004ada43..56
    if (idx <= 0x1000)                                              // 004ada62
        return RE_GLOBAL(const float, 0x00561dc8 + idx * 4);        // 004ada64
    if (idx <= 0x2000)                                              // 004ada73
        return -RE_GLOBAL(const float, 0x00569dc8 - idx * 4);       // 004ada7f..81
    if (idx <= 0x3000)                                              // 004ada8b
        return -RE_GLOBAL(const float, 0x00559dc8 + idx * 4);       // 004ada8d..94
    return RE_GLOBAL(const float, 0x00561dc8 + (0x4000 - idx) * 4); // 004ada99..a0
}
// first 5 bytes d9 44 24 04 d8 = FLD dword [ESP+4]; FCOM...
// (reply sig "d9442404d8154cd05300" trimmed to 5):
RE_REPLACE_SIG(0x004ada30, FastMath_Cos, "explore", "d9442404d8");

// 0x004adab0 FastMath_RandomMod: thiscall-style ECX arg, RET 0 (004adabe), size
// 15 (004adab0..004adabe, THIS session). rand() % mod, remainder in EAX:
// 004adab0 PUSH ESI; 8bf1 MOV ESI,ECX; 004adab3 CALL 0x005283a0 (Crt_Rand,
// cdecl); 004adab8 CDQ; 004adab9 f7fe IDIV ESI (SIGNED); 004adabb POP ESI;
// 8bc2 MOV EAX,EDX (the REMAINDER, not the quotient); RET. rand() >= 0 so the
// result is in [0, |mod|) whatever mod's sign (C99 % matches IDIV truncation).
// mod == 0 raises #DE. SELF-TESTED in st_explore.cpp (M136s chunk 5): the old
// 2026-10-31 note "0x005283a0 -> _getptd 0x0052bdf0 hangs the harness" is
// obsolete since the Q51/M135c per-side PTD reset in selftest.cpp
// (st_component.cpp:604-607).
int __attribute__((thiscall)) FastMath_RandomMod(int mod)   // ECX, RET 0
{
    int r = Crt_Rand();                                     // 004adab3 (macro projectile.h:208)
    return r % mod;                                         // 004adab8..bc CDQ/IDIV, EDX
}
// first 5 bytes 56 8b f1 e8 e8 = PUSH ESI; MOV ESI,ECX; CALL rel32
// (reply sig "568bf1e8e8a80700" trimmed to 5):
RE_REPLACE_SIG(0x004adab0, FastMath_RandomMod, "explore", "568bf1e8e8");

// 0x004adac0 FastMath_NormalizeAngleRadians: thiscall-style ECX = float* angle
// slot (in/out), RET 0 (004adaf8 / 004adb1d), size 94 (004adac0..004adb1d,
// THIS session). *p = fmod(*p, 2pi), then fold ONCE into [-pi, pi):
// - 004adac0 FLD pi@0x0053d038; PUSH ESI; 8bf1 MOV ESI,ECX; FADD ST0,ST0 ->
//   2pi80 (exact doubling of the float pi); FLD dword [ESI]; FXCH -> x87
//   stack [ST0 = 2pi divisor, ST1 = x dividend]; 004adacf CALL 0x0052840a:
//   Ghidra names that thunk __cintrindisp2 (a CRT "_CI" float-mode math
//   dispatcher; the reply's row says _CIfmod, the AI index had _CIpow). It
//   consumes the two FPU-stack values and leaves the 80-bit remainder in
//   ST(0). C code cannot call it through a RE_FUNC pointer (GCC passes long
//   double args on the memory stack, not in ST(0)/ST(1)), so the body models
//   it with C99 fmodl: exact remainder x - trunc(x/y)*y with no intermediate
//   rounding - the same value an x87 FPREM loop produces. The differential
//   self-test (|x| up to ~3500 rad included) is the proof of the model; if
//   it ever disagrees, unhook this VA and BLOCKED-line it, do not fudge.
// - 004adad4..da: FLD ST0; FLD ST1; FXCH; FSTP dword [ESI]: two 80-bit copies of m are
//   made, one is stored as float to *p and popped; 004adadc FCOMP (POPS) compares the
//   SURVIVING 80-bit m against pi-float and pops it too - FSUBR 004adaf1 / 004adb16 and
//   FCOMPP 004adb01 therefore use the unrounded 80-bit m from the fmod result, never a
//   reload of the float slot (A909h fix, read_memory 0x0053d038 = 0x40490fdb pi).
// - m >= pi (004adae8 TEST AH,0x1 = strict C0 "m < pi or NaN" -> JNZ skips;
//   NaN skips like C's >=): 004adae2 FLD pi; 004adaef FADD ST0,ST0 (2pi80);
//   004adaf1 FSUBR ST0,ST1 (m - 2pi); 004adaf3 FSTP [ESI].
// - m < pi: 004adaf9..01 build -pi (FLD ST1/FXCH/FCHS/FXCH) and FCOMPP;
//   004adb05 TEST AH,0x1 ONLY (strict C0: m < -pi; m == -pi NOT folded; NaN
//   "folds" but NaN+2pi = NaN -> stored bits identical to C's skip);
//   004adb0a FLD pi; FMUL -2.0f@0x0053d068 (file bytes) -> -2pi; 004adb16
//   FSUBR ST0,ST1 = m + 2pi; FSTP.
// long double locals keep the fold adds at 80-bit AND force the float
// round-trip between store and compare that the original does (float locals
// would let x87 excess precision skip that rounding).
void __attribute__((thiscall)) FastMath_NormalizeAngleRadians(float *pAngle)
{
    const long double pi    = k_f_53d038;
    const long double twopi = pi + pi;                     // 004adac9 FADD ST0,ST0
    // Q14 (work log 11.66): the CRT's _CIfmod (0x0052840a -> 0x0052bf20) gives +0 for a
    // -0 dividend (self-test), where C99 fmodl keeps -0. NaN is not modelled: the original
    // times out on it in the self-test harness (CRT error path).
    long double m = (*pAngle == 0.0f) ? 0.0L : fmodl(*pAngle, twopi); // 004adacb..cf _CIfmod
    *pAngle = (float)m;                                    // 004adad4..da FSTP (m stays 80-bit)
    if (m >= pi)                                           // 004adaed (C0 skip)
        *pAngle = (float)(m - twopi);                      // 004adaef..f3
    else if (m < -pi)                                      // 004adb05 strict C0
        *pAngle = (float)(m + twopi);                      // 004adb0a..18
}
// first 5 bytes d9 05 38 d0 53 = FLD dword [0x0053d038] (same opener as Tan):
RE_REPLACE_SIG(0x004adac0, FastMath_NormalizeAngleRadians, "explore", "d90538d053");

// 0x004adb20 FastMath_AngleDeltaRadians: __stdcall RET 8 (004adb3f / 004adb61),
// ends 004adb63 (68 B, THIS session). returns (b - a), ONE +-2pi wrap:
// - 004adb20 FLD dword [ESP+8] (2nd arg b); FSUB dword [ESP+4] (a) -> d exact
//   80-bit; 004adb28 FCOM pi@0x0053d038; 004adb2e FLD pi; TEST AH,0x1:
//   C0 (d < pi or NaN) JNZ skips; d >= pi -> 004adb3b FADD ST0,ST0 (st0 = the
//   just-pushed pi doubled -> 2pi80, NOT 2d), 004adb3d FSUBP -> d - 2pi.
// - skipped branch 004adb42: FLD ST1/FXCH/FCHS/FXCH build -pi; FCOMPP pops
//   both comparing d vs -pi; TEST AH,0x41 (C3|C0: d <= -pi OR unordered):
//   NaN folds (NaN + 2pi = NaN, same result as C's no-op); d == -pi folds
//   (-> +pi). Fold: 004adb53 FLD pi; FMUL -2.0f@0x0053d068 -> -2pi; 004adb5f
//   FSUBP -> d + 2pi. RET 0x8 at 004adb61.
// |d| can exceed 2pi (float args) - exactly ONE wrap, reproduced. long double
// keeps compare/arithmetic at 80-bit like the original's exact FLD/FSUB pair.
// Q12 (work log 11.65): RET 0x8 at 004adb3f / 004adb61 leaves the 80-bit d in ST0, no
// FSTP; the hooked body returns long double. FastMath_AngleDeltaRadians keeps the float
// signature for the C-name callers (projectile.h, fortress.cpp: queue row Q20).
long double __attribute__((stdcall)) FastMath_AngleDeltaRadians(float a, float b)
{
    const long double pi = k_f_53d038;
    long double d = (long double)b - (long double)a;       // 004adb20..24
    if (d >= pi)                                           // 004adb39
        d -= pi + pi;                                      // 004adb3b..3d
    else if (d <= -pi)                                     // 004adb4e (C3|C0)
        d += pi + pi;                                      // 004adb53..5f
    return d;                                              // RET 0x8, ST0 80-bit
}
// first 5 bytes d9 44 24 08 d8 = FLD dword [ESP+8]; next FSUB opcode
// (reply sig "d9442408d8642404" trimmed to 5):
RE_REPLACE_SIG(0x004adb20, FastMath_AngleDeltaRadians, "explore", "d9442408d8");

// 0x004adb70 FastMath_Vec2DotNormalized: ECX = N (v1), EDX = M (v2), each a
// float[2]; __fastcall, RET 0, result in ST(0) (frame SUB ESP,8 popped at
// 004adbff; RET at 004adc02 -> 147 B). UNBLOCKED 2026-11-08 (Claude): the
// session-139 trace misread one FXCH. x87 stack, top first, asm re-read THIS
// session (decomp/strat_all.asm 004adb70..004adc02):
//   004adb73..93  [Mx^2+My^2, Nx, My]            ([ESP] = Ny after 004adb8f)
//   004adb95..9b  FLD Ny / FXCH / FSQRT -> [lenM, Ny, Nx, My]
//   004adb9d      FXCH ST2 -> [Nx, Ny, lenM, My]   <- ST0 is Nx, NOT lenM
//   004adb9f      FST [ESP+4]  spills Nx (the old trace said lenM here)
//   004adba3..a5  FXCH / FMUL [ESP] -> [Ny^2, Nx, lenM, My]
//   004adba9..ab  FXCH ST2 / FSTP [ESP] -> lenM rounded to FLOAT in [ESP]
//   004adbaf      FMUL [ESP+4] -> Nx^2      (so R = |N|, no quirk)
//   004adbb3..b7  FLD/FCOMP 0.0f@0x0053d04c on the FLOAT lenM
//   004adbbd..c6  FADDP, FSQRT -> R = sqrt(Nx^2+Ny^2); FSTP ST1 drops My
//   004adbc8      C3 (lenMf == 0 or NaN) -> return R
//   004adbca..d5  FCOM 0.0f on R, C3 -> return R
//   004adbd7..fd  [1/R, R] ; [1/lenMf, 1/R, R] ; dot = Mx*Nx + My*Ny;
//                 FXCH ST2 / FMULP ST2 -> dot*(1/R); FMULP -> *(1/lenMf);
//                 FMULP -> * R (R was never popped) = ~ dot / |M|.
// The failing session-139 case (v2 = {0,0}, v1 = {0x399bb6ab, 0xb8841edf})
// now matches by hand: lenMf == 0 -> return |v1| = 3.03609e-4 = 0x399f2d9f,
// exactly the original's result (the "3.04317e-4" in the old notes was a
// mis-decoded print of the same hex). long double locals keep the 80-bit
// stream. The return is long double on purpose: the original leaves the
// UNROUNDED 80-bit value in ST(0), and caller 0x00433660 (original code) only
// FSTs it at 0043398d and keeps it on the x87 stack. Same ABI slot (ST0) as
// a float return, so float-typed RE_FUNC callers are unaffected.
long double __attribute__((fastcall)) FastMath_Vec2DotNormalized(const float *v1,
                                                                 const float *v2)
{
    const long double mx = v2[0], my = v2[1];              // M = [EDX]
    const long double nx = v1[0], ny = v1[1];              // N = [ECX]
    const float lenMf = (float)x87_fsqrt(mx * mx + my * my);   // 004adb9b, FSTP 004adbab
    const long double R = x87_fsqrt(nx * nx + ny * ny);        // 004adbbd FADDP, 004adbc1
    if (!(lenMf > 0.0f || lenMf < 0.0f))                   // C3: == 0 or unordered
        return R;                                          // 004adbc8 JNZ tail
    if (!(R > 0.0L || R < 0.0L))                           // C3: R == 0/NaN
        return R;                                          // 004adbd5 JNZ tail
    const long double invR = 1.0L / R;                     // 004adbd7..dd
    const long double invM = 1.0L / (long double)lenMf;    // 004adbdf..e5
    const long double dot = mx * nx + my * ny;             // 004adbe9..f5
    return ((dot * invR) * invM) * R;                      // 004adbf9..fd
}
// first 5 bytes 83 ec 08 8b 02 = SUB ESP,8; MOV EAX,[EDX] (reply sig, 5 B).
RE_REPLACE_SIG(0x004adb70, FastMath_Vec2DotNormalized, "explore", "83ec088b02");

// ===========================================================================
// I74 (session 391): 0x004a7c10 Explore_RegisterAndPreloadAllUnitAndMiscModels
// (M050b reply; the fn M050 skipped). Single caller: 0x004aa9c8 CALL 0x004a7c10
// inside Explore_InitGameWorld (I73 note). 10647 B, __cdecl void,
// RET 0: epilogue 004aa59c POP EDI/ESI/EBP/EBX; ADD ESP,0xbf4; RET 004aa5a6
// (all asm THIS session, decomp/strat_all.asm lines 218505..219150 + Ghidra
// read_memory of the entry: 81 ec f4 0b 00 00 53 55 56 57 33 f6 bf 01 00 00 =
// SUB ESP,0xbf4; PUSH EBX,EBP,ESI,EDI; XOR ESI,ESI (ESI=0); MOV EDI,1).
//
// The body builds TWO ModelPreloadDef tables (0x18 B/row: preload_default +0x00,
// allow_preload +0x04, flags +0x08, vertex_alpha +0x0c, filename +0x10,
// model_index +0x14) in one stack buffer at ESP+0x1c..0xc03, unit rows
// 004a7c20..0x004a9693 (126 units + NULL-filename sentinel) and misc rows
// 004a974f..0x004aa486 (64 + sentinel), then walks each: register every row
// through ModelRegistry_RegisterModelEntry 0x004cbf70 and preload rows that ask
// for it. EVERY field of all 127+65 rows below was re-derived from the original
// stores (scratch/probe.py diff of the reply text vs the per-slot values Ghidra
// propagated from this function's MOV [ESP+..] stores: 0 mismatches) - exactly
// the merge caveat of the M050b row in docs/rebuild_progress.md.
//
// Unit loop (asm-checked THIS session):
// - guard 004a9516 MOV EDX,unit_defs[0].filename / 004a951b TEST EDX,EDX /
//   004a969a JZ 0x004a974f (flags survive the interleaved stores: MOV sets none).
// - 004a96ae..c8 per row: MOV EBP,[def+0x14] idx, MOV EAX,[def+8] flags,
//   PUSH 0 / PUSH 0x4655 / PUSH flags / PUSH 0x7e / PUSH 0x5bda80 / PUSH idx,
//   MOV ECX,0x5ba2f0 (unit registry), EDX = def->filename (loop-carried:
//   004a973a MOV EDX,[def_next+0x10]), CALL 0x004cbf70. 0x004cbf70 =
//   ModelRegistry_RegisterModelEntry (world.cpp:1036): __fastcall ECX=registry
//   base, EDX=filename, 6 stack args, RET 0x18 - read_memory this session shows
//   C2 18 00 at 0x004cbfa6 (end of its 57 B body); its Ghidra C this session
//   writes slot[idx] = idx*0x20+ECX: +0x04 filename(EDX), +0x08 idx, +0x0c..+0x1c
//   the five stack args -> the ModelRegistryEntry layout below.
// - preload gate 004a96d1..f8: def+0x00 != 0 OR [0x00574b90] != 0; def+0x04 != 0;
//   slot = idx*0x20 + 0x5ba2f0 (SHL 5 + ADD 004a96e2/45); slot+0x0c (table) != 0;
//   table[slot+0x08 (index)] == 0.
// - 004a96fa..1a: slot->filename +0x04 != 0 -> ECX = filename (also spilled at
//   [ESP+0x10]), PUSH slot+0x1c,+0x18,+0x14,+0x10, PUSH table, CALL 0x004cc540 =
//   LoadUnit_LoadOrCompileUnitModel (world.cpp:1040): thiscall, 5 stack args,
//   RET 0x14 (Grep decomp/strat_all.asm: 13x C2 14 00 RET 0x14 at
//   004cc625..0x004ccf16; the bare C3 RETs at 004cc0d3/0x004cc53f/004ccf87..ff
//   are neighbouring functions, fn.py: LoadUnit_LoadOrCompileUnitModel src=
//   C:\strat\strat\esource\Loadunit.cpp).
// - else 004a9721..2c: PUSH slot->index, PUSH 0x54229c ("Unable to load unit %d\n"),
//   CALL 0x00425cb0 Stratosphere_FatalErrorBox (cdecl varargs), ADD ESP,8.
// - tail 004a972f..3f: def += 0x18, EDX = def->filename, TEST, JNZ loop.
// Misc loop (004aa48d guard JZ 004aa59c; 004aa497..596) is the same shape with
// PROJ_MODEL_DESCS 0x5bb558 / g_MiscModelTable 0x5bdc78 / cap 0x40
// (PUSHes 004aa49d..ab, CALL 0x004cbf70 004aa4b1), plus the hardware-alpha block:
// hw_alpha = [0x005fe210] spilled at [ESP+0x18] (004a9501/12); 004aa516 CMP
// [ESP+0x18],ESI JZ skip; 004aa51c FLD def+0x0c, FST [ESP+0x10] (keeps the raw
// float for the call), FCOMP [0x0053d014] (= 1.0f, ai_analysis_index/M050b row),
// FNSTSW/TEST AH,0x40 JNZ skip - so the block runs only for alpha != 1.0f; then
// re-runs the slot/table/NULL gate and load-or-fatal (004aa530..572), and
// 004aa575..89: EAX = slot+0x0c table; if table != 0 EDI = table + 4*slot+0x08
// else EDI stays the slot base (JZ 004aa582) -> MOV ECX,[EDI] = table[index] or
// slot+0x00 = the CModelAsset*, PUSH [ESP+0x10] (the raw alpha), CALL 0x004d48f0
// = CModelAsset_SetAllExecuteBuffersVertexAlpha (thiscall ECX=self, 1 float
// stack arg, RET 4; already rebuilt + hooked at explore_render.cpp:2204, so the
// patched 5-byte jump lands on our body); tail 004aa58e..96 steps +0x18 and
// tests the NEXT def's +0x10 filename.
// ===========================================================================

struct CModelAsset;   // opaque here; 0x004cc540 stores one per (table + 4*index)

// ModelRegistryEntry (0x20, the slot written by ModelRegistry_RegisterModelEntry
// 0x004cbf70 and read back by both preload loops above): model_asset.h, included
// earlier in this file (work log 11.70); same names and offsets as here before.

// 0x18-byte stack-table row of this function (field order from the store runs;
// the loops read +0x00/+0x04/+0x08/+0x0c/+0x10/+0x14 and the sentinel tests +0x10).
struct ModelPreloadDef {
    int32_t preload_default;    // +0x00
    int32_t allow_preload;      // +0x04
    int32_t flags;              // +0x08
    float vertex_alpha;         // +0x0c (used by the misc hw-alpha block)
    const char *filename;       // +0x10 (NULL = end-of-table sentinel)
    int32_t model_index;        // +0x14 registry slot number
};
static_assert(offsetof(ModelPreloadDef, preload_default) == 0x00, "offset mismatch");
static_assert(offsetof(ModelPreloadDef, allow_preload) == 0x04, "offset mismatch");
static_assert(offsetof(ModelPreloadDef, flags) == 0x08, "offset mismatch");
static_assert(offsetof(ModelPreloadDef, vertex_alpha) == 0x0c, "offset mismatch");
static_assert(offsetof(ModelPreloadDef, filename) == 0x10, "offset mismatch");
static_assert(offsetof(ModelPreloadDef, model_index) == 0x14, "offset mismatch");
static_assert(sizeof(ModelPreloadDef) == 0x18, "size mismatch");

#define kStrUnableToLoadUnit_54229c ((const char *)(uintptr_t)0x0054229cu) // projectile.cpp:1989 name
// ModelRegistry_RegisterModelEntry / LoadUnit_LoadOrCompileUnitModel macro names
// canonical per world.cpp:1036/1040 (their #defines are file-local there, so
// repeated here with this session's asm-verified conventions: fastcall ECX/EDX
// + 6 stack RET 0x18; thiscall ECX + 5 stack RET 0x14). Stratosphere_FatalErrorBox already
// defined at explore.cpp:2290 (cdecl varargs).
#define ModelRegistry_RegisterModelEntry \
    RE_FUNC(void (__attribute__((fastcall)) *)(ModelRegistryEntry *, const char *, int32_t, CModelAsset **, int32_t, int32_t, int32_t, int32_t), 0x004cbf70)
// 0x004cc540 is __fastcall(ECX = model name, EDX = slot index, stack: table, a0..a3),
// RET 0x14: it reads EDX at 0x004cc54c (MOV [ESP+0x30],EDX) and 0x004cc573 (CMP
// [EBP+EDX*4],0); every original caller leaves EDX = slot+0x08 live from its own
// table[index] check (e.g. 0x0041a732, 0x004729a8). Declared thiscall until
// 2026-11-08 -> EDX was garbage -> W11 crash at 0x004cc573 on mission load.
#define LoadUnit_LoadOrCompileUnitModel \
    RE_FUNC(void (__attribute__((fastcall)) *)(const char *, int32_t, CModelAsset **, int32_t, int32_t, int32_t, int32_t), 0x004cc540)
#define CModelAsset_SetAllExecuteBuffersVertexAlpha \
    RE_FUNC(int32_t (__attribute__((thiscall)) *)(CModelAsset *, float), 0x004d48f0) // returns 1 (review 1126 #48; 004d495a MOV EAX,1 live at RET 4)

// 0x004a7c10: __cdecl(void), RET 0. Registers all 126 unit .unt models and 64
// misc/projectile .unt models and preloads the active rows (asm above).
void __cdecl Explore_RegisterAndPreloadAllUnitAndMiscModels(void)
{
    int32_t hw_alpha = g_SupportsAlphaFlatBlend_5fe210;                  // 004a9501/12

    ModelPreloadDef unit_defs[127] = {
        { 0, 1, 1, 1.0f, kStr_5599c0, 0x6d }, // "2xx.unt"
        { 0, 0, 1, 1.0f, kStr_5599b8, 0x0 }, // "2x.unt"
        { 0, 0, 1, 1.0f, kStr_5599b0, 0x1 }, // "5f.unt"
        { 0, 1, 1, 1.0f, kStr_5599a8, 0x2 }, // "3kk.unt"
        { 0, 1, 1, 1.0f, kStr_5599a0, 0x3 }, // "1a.unt"
        { 0, 0, 1, 1.0f, kStr_559998, 0x4 }, // "4a.unt"
        { 0, 1, 1, 1.0f, kStr_559990, 0x5 }, // "2t.unt"
        { 0, 1, 1, 1.0f, kStr_559988, 0x6 }, // "5j.unt"
        { 0, 1, 1, 1.0f, kStr_559980, 0x7 }, // "3ff.unt"
        { 0, 1, 1, 1.0f, kStr_559974, 0x73 }, // "3b_turr.unt"
        { 0, 1, 1, 1.0f, kStr_55996c, 0xd }, // "3b.unt"
        { 0, 1, 1, 1.0f, kStr_559964, 0x8 }, // "ct1.unt"
        { 0, 1, 1, 1.0f, kStr_55995c, 0x9 }, // "ct2.unt"
        { 0, 1, 1, 1.0f, kStr_559954, 0xa }, // "ct3.unt"
        { 0, 1, 1, 1.0f, kStr_55994c, 0xb }, // "ct4.unt"
        { 0, 1, 1, 1.0f, kStr_559944, 0xc }, // "ct5.unt"
        { 0, 1, 1, 1.0f, kStr_55993c, 0xe }, // "3d.unt"
        { 0, 1, 1, 1.0f, kStr_559934, 0xf }, // "4l.unt"
        { 0, 1, 1, 1.0f, kStr_55992c, 0x10 }, // "3u.unt"
        { 0, 0, 1, 1.0f, kStr_559924, 0x11 }, // "3ll.unt"
        { 0, 1, 1, 1.0f, kStr_55991c, 0x12 }, // "4o.unt"
        { 0, 1, 1, 1.0f, kStr_559910, 0x77 }, // "4e_pm.unt"
        { 0, 1, 1, 1.0f, kStr_559908, 0x13 }, // "4e.unt"
        { 0, 1, 1, 1.0f, kStr_559900, 0x14 }, // "2m.unt"
        { 0, 1, 1, 1.0f, kStr_5598f8, 0x15 }, // "2a.unt"
        { 0, 1, 1, 1.0f, kStr_5598e4, 0x16 }, // "4c.unt"
        { 0, 1, 1, 1.0f, kStr_5598d8, 0x6b }, // "4c_pm1.unt"
        { 0, 0, 1, 1.0f, kStr_5598d0, 0x17 }, // "2l.unt"
        { 0, 1, 1, 1.0f, kStr_5598c8, 0x18 }, // "2q.unt"
        { 0, 1, 1, 1.0f, kStr_5598bc, 0x76 }, // "2q_pm.unt"
        { 0, 1, 1, 1.0f, kStr_5598b0, 0x19 }, // "cowshop.unt"
        { 0, 0, 1, 1.0f, kStr_5598a4, 0x6c }, // "4m_pm.unt"
        { 0, 0, 1, 1.0f, kStr_5598ec, 0x67 }, // "4q_pm.unt"
        { 0, 0, 1, 1.0f, kStr_55989c, 0x1a }, // "4q.unt"
        { 0, 0, 1, 1.0f, kStr_5598ec, 0x68 }, // "4q_pm.unt"
        { 0, 0, 1, 1.0f, kStr_559894, 0x1b }, // "2v.unt"
        { 0, 1, 1, 1.0f, kStr_55988c, 0x1c }, // "4k.unt"
        { 0, 0, 1, 1.0f, kStr_559884, 0x1d }, // "1e.unt"
        { 0, 0, 1, 1.0f, kStr_55987c, 0x1e }, // "2s.unt"
        { 0, 0, 1, 1.0f, kStr_55986c, 0x1f }, // "3o.unt"
        { 0, 0, 1, 1.0f, kStr_559864, 0x20 }, // "1g.unt"
        { 0, 1, 1, 1.0f, kStr_55985c, 0x21 }, // "1d.unt"
        { 0, 1, 1, 1.0f, kStr_559854, 0x22 }, // "4n.unt"
        { 0, 1, 1, 1.0f, kStr_55984c, 0x23 }, // "5i.unt"
        { 0, 1, 1, 1.0f, kStr_559844, 0x24 }, // "3c.unt"
        { 0, 1, 1, 1.0f, kStr_55983c, 0x25 }, // "4j.unt"
        { 0, 1, 1, 1.0f, kStr_559834, 0x26 }, // "2f.unt"
        { 0, 0, 1, 1.0f, kStr_559874, 0x27 }, // "2h.unt"
        { 0, 0, 1, 1.0f, kStr_55982c, 0x28 }, // "2p.unt"
        { 0, 0, 1, 1.0f, kStr_559824, 0x29 }, // "3q.unt"
        { 0, 0, 1, 1.0f, kStr_55981c, 0x2a }, // "3n.unt"
        { 0, 0, 1, 1.0f, kStr_559810, 0x74 }, // "3n_pm.unt"
        { 0, 0, 1, 1.0f, kStr_559808, 0x2b }, // "2u.unt"
        { 0, 1, 1, 1.0f, kStr_559800, 0x2c }, // "3e.unt"
        { 0, 0, 1, 1.0f, kStr_5597f8, 0x2d }, // "3h.unt"
        { 0, 1, 1, 1.0f, kStr_5597f0, 0x2e }, // "2n.unt"
        { 0, 0, 1, 1.0f, kStr_5597e8, 0x2f }, // "4d.unt"
        { 0, 0, 1, 1.0f, kStr_5597dc, 0x69 }, // "4d_ps.unt"
        { 0, 1, 1, 1.0f, kStr_559874, 0x30 }, // "2h.unt"
        { 0, 1, 1, 1.0f, kStr_5597d4, 0x31 }, // "3s.unt"
        { 0, 1, 1, 1.0f, kStr_5597cc, 0x32 }, // "5g.unt"
        { 0, 1, 1, 1.0f, kStr_5597c4, 0x33 }, // "3ii.unt"
        { 0, 0, 1, 1.0f, kStr_5597bc, 0x34 }, // "2r.unt"
        { 0, 0, 1, 1.0f, kStr_5597b4, 0x35 }, // "4b.unt"
        { 0, 1, 1, 1.0f, kStr_5597ac, 0x36 }, // "4p.unt"
        { 0, 0, 1, 1.0f, kStr_5597a4, 0x37 }, // "2i.unt"
        { 0, 1, 1, 1.0f, kStr_55979c, 0x38 }, // "3g.unt"
        { 0, 1, 3, 1.0f, kStr_559790, 0x6f }, // "npc_ds.unt"
        { 0, 1, 1, 1.0f, kStr_559784, 0x6e }, // "npc_ft.unt"
        { 0, 1, 1, 1.0f, kStr_55977c, 0x39 }, // "5e.unt"
        { 0, 0, 1, 1.0f, kStr_559774, 0x3a }, // "4r.unt"
        { 0, 1, 1, 1.0f, kStr_55976c, 0x3b }, // "4t.unt"
        { 0, 0, 1, 1.0f, kStr_559764, 0x3c }, // "2c.unt"
        { 0, 0, 1, 1.0f, kStr_55975c, 0x3d }, // "3y.unt"
        { 0, 1, 1, 1.0f, kStr_559754, 0x3e }, // "3jj.unt"
        { 0, 1, 1, 1.0f, kStr_55974c, 0x3f }, // "5d.unt"
        { 0, 0, 1, 1.0f, kStr_559744, 0x40 }, // "3x.unt"
        { 0, 1, 1, 1.0f, kStr_55973c, 0x41 }, // "2k.unt"
        { 0, 1, 1, 1.0f, kStr_559734, 0x42 }, // "3cc.unt"
        { 0, 1, 1, 1.0f, kStr_559724, 0x43 }, // "4f.unt"
        { 0, 0, 1, 1.0f, kStr_55971c, 0x45 }, // "1b.unt"
        { 0, 0, 1, 1.0f, kStr_559714, 0x44 }, // "5a.unt"
        { 0, 1, 1, 1.0f, kStr_55972c, 0x46 }, // "3j.unt"
        { 0, 1, 1, 1.0f, kStr_55970c, 0x47 }, // "3ee.unt"
        { 0, 1, 1, 1.0f, kStr_559704, 0x48 }, // "4s.unt"
        { 0, 1, 1, 1.0f, kStr_5596fc, 0x49 }, // "3bb.unt"
        { 0, 0, 1, 1.0f, kStr_5596f4, 0x4a }, // "3m.unt"
        { 0, 1, 1, 1.0f, kStr_5596ec, 0x4b }, // "2g.unt"
        { 0, 1, 1, 1.0f, kStr_5596e4, 0x4c }, // "2e.unt"
        { 0, 0, 1, 1.0f, kStr_5596dc, 0x4d }, // "3w.unt"
        { 0, 0, 1, 1.0f, kStr_5596d4, 0x4e }, // "1c.unt"
        { 0, 0, 1, 1.0f, kStr_5596cc, 0x4f }, // "3aa.unt"
        { 0, 1, 1, 1.0f, kStr_5596c4, 0x50 }, // "3a.unt"
        { 0, 0, 1, 1.0f, kStr_55972c, 0x51 }, // "3j.unt"
        { 0, 1, 1, 1.0f, kStr_5596bc, 0x52 }, // "3r.unt"
        { 0, 1, 1, 1.0f, kStr_5596b0, 0x75 }, // "bumper.unt"
        { 0, 0, 1, 1.0f, kStr_5596a8, 0x53 }, // "4h.unt"
        { 0, 0, 1, 1.0f, kStr_5596a0, 0x54 }, // "2o.unt"
        { 0, 0, 1, 1.0f, kStr_559698, 0x55 }, // "5c.unt"
        { 0, 1, 1, 1.0f, kStr_559690, 0x56 }, // "2j.unt"
        { 0, 0, 1, 1.0f, kStr_559688, 0x57 }, // "3f.unt"
        { 0, 1, 1, 1.0f, kStr_559680, 0x5a }, // "3vv.unt"
        { 0, 1, 1, 1.0f, kStr_559678, 0x5b }, // "3l.unt"
        { 0, 1, 1, 1.0f, kStr_559670, 0x5c }, // "4u.unt"
        { 0, 0, 1, 1.0f, kStr_559668, 0x58 }, // "3gg.unt"
        { 0, 0, 1, 1.0f, kStr_559660, 0x59 }, // "3k.unt"
        { 0, 0, 1, 1.0f, kStr_559654, 0x6a }, // "3k_pm.unt"
        { 0, 1, 1, 1.0f, kStr_55964c, 0x5d }, // "3dd.unt"
        { 0, 0, 1, 1.0f, kStr_559644, 0x5e }, // "3p.unt"
        { 0, 0, 1, 1.0f, kStr_55963c, 0x5f }, // "5h.unt"
        { 0, 0, 1, 1.0f, kStr_559634, 0x60 }, // "2d.unt"
        { 0, 1, 1, 1.0f, kStr_559628, 0x72 }, // "landxp.unt"
        { 0, 1, 1, 1.0f, kStr_55961c, 0x71 }, // "landf.unt"
        { 0, 1, 1, 1.0f, kStr_559610, 0x70 }, // "land.unt"
        { 0, 0, 1, 1.0f, kStr_559608, 0x61 }, // "4g.unt"
        { 0, 0, 1, 1.0f, kStr_5595fc, 0x78 }, // "wall1a.unt"
        { 0, 0, 1, 1.0f, kStr_5595f0, 0x79 }, // "wall1b.unt"
        { 0, 0, 1, 1.0f, kStr_5595e4, 0x7a }, // "wall1c.unt"
        { 0, 1, 1, 1.0f, kStr_5595d8, 0x7b }, // "wall2a.unt"
        { 0, 1, 1, 1.0f, kStr_5595cc, 0x7c }, // "wall2b.unt"
        { 0, 1, 1, 1.0f, kStr_5595c0, 0x7d }, // "wall2c.unt"
        { 0, 0, 1, 1.0f, kStr_5595b8, 0x62 }, // "3i.unt"
        { 0, 0, 1, 1.0f, kStr_5595b0, 0x63 }, // "5b.unt"
        { 0, 1, 1, 1.0f, kStr_5595a8, 0x64 }, // "2b.unt"
        { 0, 0, 1, 1.0f, kStr_5595a0, 0x65 }, // "3z.unt"
        { 0, 1, 1, 1.0f, kStr_559598, 0x66 }, // "2w.unt"
        { 0, 0, 1, 1.0f, NULL, 0x0 }, // sentinel (004a9693 [ESP+0xc00])
    };

    if (unit_defs[0].filename != NULL) {              // 004a951b TEST / 004a969a JZ
        ModelPreloadDef *def = unit_defs;
        const char *filename = def->filename;         // EDX, loop-carried (004a9516/004a973a)
        do {
            int32_t idx = def->model_index;           // 004a96ae EBP
            ModelRegistry_RegisterModelEntry(g_UnitModelRegistry_5ba2f0, filename, idx,
                                             g_UnitModelTable, 0x7e, def->flags,
                                             0x4655, 0);                              // 004a96b4..c8
            if ((def->preload_default != 0 || g_PreloadAllModels != 0)                // 004a96d1..c6
                && def->allow_preload != 0) {                                         // 004a96dd
                ModelRegistryEntry *slot = &g_UnitModelRegistry_5ba2f0[idx];                 // 004a96e2..45
                CModelAsset **table = slot->table;                                    // +0x0c
                if (table != NULL && table[slot->index] == NULL) {                    // 004a96ee..f8
                    if (slot->filename != NULL) {                                     // 004a96fd
                        LoadUnit_LoadOrCompileUnitModel(slot->filename, slot->index, table,
                            slot->capacity, slot->flags, slot->tag, slot->unk_1c);    // 004a9705..1a
                    } else {
                        Stratosphere_FatalErrorBox(kStrUnableToLoadUnit_54229c, slot->index);     // 004a9721..27
                    }
                }
            }
            ++def;
            filename = def->filename;                 // 004a973a MOV EDX,[def+0x10]
        } while (filename != NULL);                   // 004a973f JNZ
    }

    ModelPreloadDef misc_defs[65] = {
        { 1, 1, 3, 0.7f, kStr_559580, 0x35 }, // "ball.unt"
        { 1, 1, 0, 1.0f, kStr_55958c, 0x0 }, // "1a_ps.unt"
        { 0, 1, 0, 1.0f, kStr_559974, 0x10 }, // "3b_turr.unt"
        { 0, 0, 0, 1.0f, kStr_559574, 0x31 }, // "damghex.unt"
        { 0, 1, 0, 1.0f, kStr_559568, 0x3 }, // "3d_pm.unt"
        { 0, 1, 0, 1.0f, kStr_55955c, 0x5 }, // "3ll_ps.unt"
        { 0, 1, 0, 1.0f, kStr_559910, 0xf }, // "4e_pm.unt"
        { 0, 1, 0, 1.0f, kStr_559550, 0x4 }, // "2m_ps.unt"
        { 0, 1, 0, 1.0f, kStr_559544, 0x15 }, // "4c_pm.unt"
        { 0, 1, 0, 1.0f, kStr_5598bc, 0xe }, // "2q_pm.unt"
        { 0, 1, 0, 1.0f, kStr_559538, 0x36 }, // "nrgnets.unt"
        { 0, 0, 0, 1.0f, kStr_55952c, 0x16 }, // "4m_pm1.unt"
        { 0, 0, 0, 1.0f, kStr_5598ec, 0xd }, // "4q_pm.unt"
        { 1, 1, 0, 0.7f, kStr_559520, 0x28 }, // "explode.unt"
        { 0, 0, 0, 0.7f, kStr_559520, 0x32 }, // "explode.unt"
        { 0, 1, 0, 1.0f, kStr_559508, 0x18 }, // "4k_pm.unt"
        { 0, 0, 0, 0.7f, kStr_5594fc, 0x37 }, // "1e_ps.unt"
        { 0, 0, 0, 0.7f, kStr_5594f0, 0x38 }, // "1e_flak.unt"
        { 0, 0, 0, 1.0f, kStr_55958c, 0xb }, // "1a_ps.unt"
        { 0, 1, 0, 1.0f, kStr_5594e4, 0x30 }, // "hardhex.unt"
        { 0, 1, 0, 0.5f, kStr_5594d8, 0x2c }, // "ggexpl.unt"
        { 0, 1, 0, 1.0f, kStr_5594cc, 0x2b }, // "1d_pm.unt"
        { 0, 1, 0, 1.0f, kStr_5594c0, 0x17 }, // "4j_pm.unt"
        { 0, 0, 0, 1.0f, kStr_559514, 0x34 }, // "3ii_ps.unt"
        { 0, 0, 0, 1.0f, kStr_5594b4, 0x33 }, // "rock1.unt"
        { 0, 0, 0, 1.0f, kStr_559810, 0x19 }, // "3n_pm.unt"
        { 0, 0, 0, 1.0f, kStr_5597dc, 0x13 }, // "4d_ps.unt"
        { 0, 1, 0, 1.0f, kStr_55949c, 0x1b }, // "llblob.unt"
        { 1, 1, 0, 0.7f, kStr_559490, 0x2e }, // "3ii_exp.unt"
        { 1, 1, 0, 0.7f, kStr_559514, 0x2 }, // "3ii_ps.unt"
        { 0, 0, 0, 1.0f, kStr_559484, 0x1 }, // "4b_pm.unt"
        { 0, 0, 0, 1.0f, kStr_559478, 0x14 }, // "2i_pm.unt"
        { 0, 1, 0, 1.0f, kStr_5594a8, 0x39 }, // "3dd_pm.unt"
        { 0, 0, 0, 1.0f, kStr_559514, 0x6 }, // "3ii_ps.unt"
        { 1, 1, 0, 0.7f, kStr_55946c, 0x24 }, // "quartz1.unt"
        { 1, 1, 0, 0.7f, kStr_559460, 0x25 }, // "quartz2.unt"
        { 1, 1, 0, 0.7f, kStr_559454, 0x26 }, // "quartz3.unt"
        { 1, 1, 0, 0.7f, kStr_559448, 0x27 }, // "quartz4.unt"
        { 1, 1, 0, 0.7f, kStr_55943c, 0x2d }, // "acquire.unt"
        { 1, 1, 0, 1.0f, kStr_5594b4, 0x20 }, // "rock1.unt"
        { 1, 1, 0, 1.0f, kStr_559430, 0x21 }, // "rock2.unt"
        { 1, 1, 0, 1.0f, kStr_559424, 0x22 }, // "rock3.unt"
        { 1, 1, 0, 1.0f, kStr_559418, 0x23 }, // "rock4.unt"
        { 1, 1, 0, 1.0f, kStr_55940c, 0x1c }, // "ore1.unt"
        { 1, 1, 0, 1.0f, kStr_559400, 0x1d }, // "ore2.unt"
        { 1, 1, 0, 1.0f, kStr_5593f4, 0x1e }, // "ore3.unt"
        { 1, 1, 0, 1.0f, kStr_5593e8, 0x1f }, // "ore4.unt"
        { 0, 1, 2, 1.0f, kStr_5593dc, 0x1a }, // "rocket.unt"
        { 0, 1, 0, 1.0f, kStr_5593d0, 0xc }, // "2e_pm.unt"
        { 0, 1, 2, 1.0f, kStr_5593c8, 0xa }, // "cow.unt"
        { 0, 1, 3, 1.0f, kStr_5593bc, 0x2f }, // "gball.unt"
        { 1, 1, 0, 0.5f, kStr_5593b0, 0x29 }, // "smoke.unt"
        { 0, 0, 0, 1.0f, kStr_5593a4, 0x12 }, // "3gg_ps.unt"
        { 0, 0, 0, 1.0f, kStr_559398, 0x2a }, // "3gg_ps1.unt"
        { 0, 0, 0, 1.0f, kStr_559654, 0x11 }, // "3k_pm.unt"
        { 0, 1, 0, 1.0f, kStr_5594a8, 0x9 }, // "3dd_pm.unt"
        { 1, 1, 0, 0.7f, kStr_559520, 0x3b }, // "explode.unt"
        { 1, 1, 0, 0.7f, kStr_55938c, 0x3a }, // "uexp.unt"
        { 0, 0, 0, 1.0f, kStr_559514, 0x7 }, // "3ii_ps.unt"
        { 0, 1, 0, 1.0f, kStr_559380, 0x8 }, // "2w_pm.unt"
        { 0, 1, 3, 1.0f, kStr_559374, 0x3c }, // "5g_pm.unt"
        { 0, 1, 3, 1.0f, kStr_559368, 0x3d }, // "5j_pm.unt"
        { 0, 1, 0, 1.0f, kStr_55935c, 0x3f }, // "4o_ps.unt"
        { 0, 1, 0, 0.7f, kStr_559350, 0x3e }, // "5i_ps.unt"
        { 0, 0, 0, 1.0f, NULL, 0x0 }, // sentinel (004aa47f/86 [ESP+0x62c/0x630])
    };

    if (misc_defs[0].filename != NULL) {              // 004aa48d JZ 0x004aa59c
        ModelPreloadDef *def = misc_defs;
        const char *filename = def->filename;         // EDX, loop-carried (004aa58e: next)
        do {
            int32_t idx = def->model_index;           // 004aa49a EDI
            ModelRegistry_RegisterModelEntry((ModelRegistryEntry *)PROJ_MODEL_DESCS, filename, idx,
                                             g_MiscModelTable, 0x40, def->flags,
                                             0x4655, 0);                              // 004aa49d..b1
            if ((def->preload_default != 0 || g_PreloadAllModels != 0)                // 004aa4b6..c6
                && def->allow_preload != 0) {
                ModelRegistryEntry *slot = ((ModelRegistryEntry *)PROJ_MODEL_DESCS + idx);                 // 004aa4c8..cd
                CModelAsset **table = slot->table;                                    // 004aa4d2
                if (table != NULL && table[slot->index] == NULL) {                    // 004aa4d5..df
                    if (slot->filename != NULL) {                                     // 004aa4e4
                        LoadUnit_LoadOrCompileUnitModel(slot->filename, slot->index, table,
                            slot->capacity, slot->flags, slot->tag, slot->unk_1c);    // 004aa4ec..01
                    } else {
                        Stratosphere_FatalErrorBox(kStrUnableToLoadUnit_54229c, slot->index);     // 004aa508..0e
                    }
                }
            }
            if (hw_alpha != 0) {                                                      // 004aa516
                float alpha = def->vertex_alpha;                                      // 004aa51c FST [ESP+0x10]
                if (alpha != g_FltOne_53d014) {                                       // 004aa523 FCOMP
                    ModelRegistryEntry *slot = ((ModelRegistryEntry *)PROJ_MODEL_DESCS + idx);             // 004aa530..33
                    CModelAsset **table = slot->table;                                // 004aa539
                    if (table != NULL && table[slot->index] == NULL) {                // 004aa53c..46
                        if (slot->filename != NULL) {                                 // 004aa548..4b
                            LoadUnit_LoadOrCompileUnitModel(slot->filename, slot->index, table,
                                slot->capacity, slot->flags, slot->tag, slot->unk_1c);// 004aa54f..60
                        } else {
                            Stratosphere_FatalErrorBox(kStrUnableToLoadUnit_54229c, slot->index); // 004aa567..6d
                        }
                    }
                    // 004aa575..7f: EDI = table != NULL ? table + 4*slot->index : the
                    // slot base itself; 004aa586 MOV ECX,[EDI] = table[index] or
                    // slot->asset (+0x00) - the CModelAsset whose execute buffers get
                    // vertex alpha = def->vertex_alpha (float spilled at [ESP+0x10]).
                    CModelAsset **asset_slot = (slot->table != NULL)
                        ? &slot->table[slot->index]
                        : &slot->asset;
                    CModelAsset_SetAllExecuteBuffersVertexAlpha(*asset_slot, alpha);  // 004aa588
                }
            }
            ++def;
            filename = def->filename;                 // 004aa58e..94 next filename
        } while (filename != NULL);                   // 004aa596 JNZ
    }
}
// first 5 bytes of 81 ec f4 0b 00 00 = SUB ESP,0xbf4 (Ghidra read_memory 0x004a7c10
// THIS session; reply sig "81ecf40b0000" trimmed to 5 per the checker rule).
RE_REPLACE_SIG(0x004a7c10, Explore_RegisterAndPreloadAllUnitAndMiscModels, "explore", "81ecf40b00");

#ifdef STRAT_STANDALONE
static int32_t __attribute__((fastcall)) AppMsgFilter_004e3830(
        uint32_t uMsg, uint32_t wParam_, uint32_t lParam_)
{
    // 0x004e38f5-0x004e3965: msg 0x100.
    if (uMsg == 0x100) {                                   // 0x004e3831 SUB ECX,0x100 / JZ 0x004e38f5
        if (g_bUseAltInputBuffer == 0) {                   // 0x004e38f5-0x004e3900 JNZ 0x004e393f
            if (g_bModalDialogActive_589ce8 != 0)          // 0x004e3902-0x004e3909 (the +0 dword of the array)
                RE_FUNC(void (__attribute__((thiscall)) *)(void *, void *, int32_t), 0x00458c50)(
                    (void *)&g_bModalDialogActive_589ce8,  // 0x004e3913 MOV ECX,0x589ce8 (CFixedPtrArray79_Add, RET 8)
                    (void *)(uintptr_t)(wParam_ + 0x100),  // 0x004e390b LEA EAX,[ESI+0x100]
                    (int32_t)lParam_);                     // 0x004e3911 PUSH EDI (= lParam_, loaded from
                                                           // [ESP+0xc] at 0x004e3899/0x004e38fa after the
                                                           // PUSH ESI/PUSH EDI at 0x004e3830/37), 0x004e3912 PUSH EAX
            if (g_pModal573bbc != NULL) {                  // 0x004e391d-0x004e3925
                uint8_t gm = g_GameMode_5ba2dc;            // 0x004e3927 MOV AL,[0x005ba2dc]
                if (gm == 8 || gm == 2) {                  // 0x004e392c-0x004e3932
                    if (RE_FUNC(int32_t (__attribute__((thiscall)) *)(void *, int32_t, int32_t), 0x00404210)(
                            g_pModal573bbc, (int32_t)wParam_, (int32_t)lParam_) != 0)   // CNetChatManager_OnKeyDown
                        return 1;                          // 0x004e393b-0x004e393d JNZ 0x004e3968
                }
            }
        }
        // 0x004e393f-0x004e3948: vtable slot +0x04 of the object at 0x005b9cd4, one arg.
        {
            void *o = (void *)g_pMouseState_5b9cd4;
            // thiscall: 004e393f MOV ECX,[0x005b9cd4]; 004e3945 PUSH ESI; 004e3948 CALL [EDX+4]
            // (the target, e.g. CTextInputBuffer_OnSpecialKeyInput 0x004e4100, is RET 4).
            ((int32_t (__attribute__((thiscall)) *)(void *, uint32_t))(*(void ***)o)[0x04 / 4])(o, wParam_);
        }
        if (wParam_ == 0x7b) return 1;                     // 0x004e394b-0x004e394e JZ 0x004e3968
        // 0x004e3950-0x004e395d: CALL [0x0060077c] = DefWindowProcA (the IAT slot named
        // in src/debug/input_trace.cpp:47).  The standalone exe has no 1998 import table
        // (docs/standalone_link.md section on 127d-8), so this is our own user32 import,
        // like the direct ScreenToClient call of FM_MouseHook (M126a).
        // 0x004e3950 MOV EAX,[0x005fd480] (hwnd); PUSH EDI (lParam_), ESI (wParam_), 0x100, EAX;
        // 0x004e395d CALL [0x0060077c]; then POP EDI/POP ESI/RET 4 with NO MOV EAX,1
        // (LAB_004e3968 has it; this path returns the DefWindowProcA result).
        return (int32_t)DefWindowProcA(g_D3DAppHwnd, 0x100, (WPARAM)wParam_, (LPARAM)lParam_);
    }
    // 0x004e3882-0x004e38e7: msg 0x102.
    if (uMsg == 0x102) {                                   // 0x004e3840-0x004e3843 JZ 0x004e3882
        if (g_bUseAltInputBuffer == 0 &&                   // 0x004e3882-0x004e3889 JNZ 0x004e38e0
            g_pModalDialog_5b9a18 == NULL) {               // 0x004e388b-0x004e3892 JNZ 0x004e38e0
            if (g_bModalDialogActive_589ce8 != 0 &&        // 0x004e3894-0x004e389f JZ 0x004e38ba
                wParam_ >= 0x20 && wParam_ < 0x80)         // 0x004e38a1-0x004e38ac (CMP/JC, CMP/JNC = unsigned)
                RE_FUNC(void (__attribute__((thiscall)) *)(void *, void *, int32_t), 0x00458c50)(
                    (void *)&g_bModalDialogActive_589ce8,  // 0x004e38b0 MOV ECX,0x589ce8 (CFixedPtrArray79_Add, RET 8)
                    (void *)(uintptr_t)wParam_, (int32_t)lParam_); // 0x004e38ae/af PUSH EDI, ESI
                                                           // (EDI = lParam_ from [ESP+0xc] at 0x004e3899)
            if (g_pModal573bbc != NULL) {                  // 0x004e38ba-0x004e38c2
                uint8_t gm = g_GameMode_5ba2dc;            // 0x004e38c4
                if (gm == 8 || gm == 2) {                  // 0x004e38c9-0x004e38cf
                    if (RE_FUNC(int32_t (__attribute__((thiscall)) *)(void *, int32_t, int32_t), 0x00404550)(
                            g_pModal573bbc, (int32_t)wParam_, (int32_t)lParam_) != 0)   // CNetChatManager_OnChar
                        return 1;                          // 0x004e38d8-0x004e38da JNZ 0x004e3968
                }
            }
        }
        // 0x004e38e0-0x004e38e9: vtable slot +0x00 of the same object, one arg.
        {
            void *o = (void *)g_pMouseState_5b9cd4;
            // thiscall: 004e38e0 MOV ECX,[0x005b9cd4]; 004e38e6 PUSH ESI; 004e38e9 CALL [EDX]
            ((int32_t (__attribute__((thiscall)) *)(void *, uint32_t))(*(void ***)o)[0])(o, wParam_);
        }
        return 1;                                          // 0x004e38eb-0x004e38f2
    }
    // 0x004e3851-0x004e3872: msg 0x200 - the cursor position, low word = x, high = y.
    if (uMsg == 0x200) {                                   // 0x004e3845-0x004e384b JNZ 0x004e3968
        if (g_bUseAltInputBuffer != 0) return 1;           // 0x004e3851-0x004e3858
        g_CursorY_5b7878 = (int32_t)(lParam_ >> 16);       // 0x004e386a SHR EAX,0x10 / 0x004e386d
        g_CursorX_5b7874 = (int32_t)(lParam_ & 0xffff);    // 0x004e3864 AND ECX,0xffff / 0x004e3872
        return 1;                                          // 0x004e3878-0x004e387f
    }
    return 1;                                              // 0x004e3968-0x004e396f
}
#endif


// ============================================================================
// I75 (session 392): M051b leftovers - the 3 fns M051 skipped (0x004aa6c0,
// 0x004ac990, 0x004acac0). Reply decomp/aistudio_chunks/rebuild_replies/
// M051b_reply.txt, reviewed in V051b (docs/rebuild_progress.md M051b row:
// check_reply PASS after 3 named compile adaptations, sigs 3/3, built RET 0x0
// x3, 6/6 spot-checks recorded there).
//
// Checked against asm/Ghidra THIS session (2026-11-05):
//  - 0x004aa6c0 entry, Ghidra read_memory: 33 c9 (XOR ECX,ECX -> mode 0)
//    e9 09 00 00 00 (JMP 0x004aa6d0) then 9 NOPs; shared body starts at
//    0x004aa6d0 (81 ec 20 03 00 00 = SUB ESP,0x320; 53 55 56 PUSH EBX/EBP/ESI;
//    8b f1 MOV ESI,ECX keeps mode in ESI). Sig = first 5 bytes "33c9e90900"
//    (reply sig "33c9e909000000" trimmed to 5 per the checker rule).
//  - 0x004ac990 entry, read_memory: b9 01 00 00 00 (MOV ECX,1 = cutscene /
//    Fort-Yard world) e9 36 dd ff ff (JMP 0x004aa6d0) + NOPs; Ghidra name
//    Explore_InitCutsceneWorld, single caller CALL @0x00426db9. Sig "b901000000".
//  - Ghidra get_xrefs_to 0x004aa6d0: EXACTLY those two thunks -> ONE shared
//    body is enough; integrated as Explore_InitWorldCommon(mode) + two thin
//    wrappers per the V051b guidance (not the reply's doubled inline bodies).
//  - 0x004acac0 entry, read_memory: 51 53 55 56 57 (PUSH ECX; PUSH EBX/EBP/
//    ESI/EDI) b9 00 e6 5b 00 (MOV ECX,0x005be600) e8 d1 8b 02 00
//    (CALL 0x004d56a0 = CFogAndSkyRenderer_ReleaseSoftwareFogBuffers; first
//    statement). Sig "5153555657". RET 0 (cdecl void) confirmed by check_reply
//    ("built ret 0x0 x3").
//  - decomp/strat_all.asm slices THIS session:
//    004aa70f MOV AX,[0x005bb400] + CMP AX,0xffff + 004aa71b CMP AX,1 +
//    004aa721 CMP [0x00574b88],EBX + stores [0x00544e94]=5 [0x00574b30]=9
//    [0x00566d18]=2 (special-level branch), 004aa745..72 preset walk:
//    MOVSX; LEA EAX,[EAX+EAX*2]; SHL 3 (STRIDE 0x18 = sizeof(SWorldLevelPreset)),
//    [EAX+0x56d678]/+0x56d67c (biomeId/subLevelId), byte [EAX+0x56d684]
//    (+0x0c flag) with NEG AL/SBB EAX,EAX/ADD EAX,EDI -> mode = 2-(flag?1:0);
//    004aa7b7 CALL 0x00428590 + 004aa7bc MOV ECX,EAX + 004aa7be CALL 0x004285c0
//    (score -> loading-bar total; I104 session 539 RENAMED 0x00428590
//    LoadingProgressBar_ComputeTotal - the "D3DDeviceScore" story is refuted);
//    004aa7e0 CALL [ECX+0x54] (IDirectDrawSurface::GetPixelFormat, TEST EAX/
//    JZ ok) + 004aa7e7 MOV ECX,0x5454c8 + CALL 0x004ad770;
//    004ac480 PUSH 0xa68 + CALL 0x00523420 (CFortYardScreen alloc 0xA68);
//    004ace0b CALL [ECX+0x8] (IUnknown Release, hex material);
//    004acf52 CALL [EDX+0x48] (IDirect3DDevice DeleteMatrix) + 004acf55
//    MOV [0x005b3f78],ESI (clear matrix handle).
//  - Ghidra read_memory 0x005454a0: "Pixel Bit Depth must be either 8 or 16";
//    0x005454c8: "GUI cannot determine pixel format of vid..." (fatal strings).
//
// Merge adaptations + reconciliations (vs the raw reply):
//  - V051b's 3 named adaptations applied here: GetPixelFormat / Release ->
//    C++ member calls; DestroyMatrix -> DeleteMatrix (mingw d3d.h slot 0x48 =
//    verified 004acf52 CALL [EDX+0x48]).
//  - Existing explore.cpp tokens reused, reply duplicates dropped:
//    File_ResolveAssetPath (2277), Proj_DeactivateAndReturnToPool (73,
//    CProjectileOrEffect-typed -> casts at call sites), CFortress_Shutdown
//    (75) = reply's CFortress_ShutdownAndReturnToFreeList (0x0042d870, ONE
//    canonical name), g_544ea0/g_544ea4, g_pUnitStringBlock_576948,
//    g_pUnitSoundTable_576980, g_pD3DContext_5fd488, g_pD3DDevice_5fd48c,
//    g_MenuEngineFlag_5b7be0, g_bMultiplayerMode_5b8868 ("shell music" test),
//    g_pScreen5bbe64 (OptionsMenuState root), g_pGameModeState_5b78d0
//    (FortYardScreen), g_MapViewActive_5b7158, g_nBoxSelectState_5b787c,
//    g_bShowRangeRings_5b9cd0, g_pCameraController_5bde80 (active camera).
//  - Reply tokens KEPT for globals that already have a DIFFERENT-name token at
//    the same VA in this TU (consolidate at a later pass; all flagged HERE):
//    g_pEntityListHead_574c80/g_FortressFreeList vs g_pEntityListHead_574c80
//    (projectile.h), g_pObjListA_5acc40/2/3 vs g_pObjListA_5acc40/
//    g_pObjListB_5acc08/g_pObjListC_5acbd8 (67-68), g_pBackBuffer_5fe230
//    (0x005fe230) vs g_pBackBuffer_5fe230 (1205)/g_pBackBuffer_5fe230 (2992).
//  - Callees already hooked in THIS TU are called directly (no RE_FUNC):
//    Explore_LoadUnitData 0x004a7040 (= reply's Explore_LoadUnitDataFile),
//    Explore_BuildSpiralHexDistanceTable,
//    Explore_RegisterAndPreloadAllUnitAndMiscModels,
//    Explore_InitFortressHexMaterials, Explore_UpdateDisplayPalette,
//    Explore_FatalErrorExit, CModelAsset_ScalarDeletingDestructor,
//    CPtrList_PopFront/GetCurrent/AdvanceCursor,
//    CDynArrayPtrOwner_FreeAllElements, CFortressPoolOwner_DestroyAllFortresses.
//  - Mem_Alloc/Mem_Free already from strat.h via cursor.h.
// ============================================================================
#include <d3d.h>   // IDirect3DDevice (DeleteMatrix at vtable slot +0x48)

// ---- Structs (M051b reply; offsets re-verified: SWorldLevelPreset stride
// 0x18 + +0x00/+0x04/+0x0c from 004aa745..72 THIS session; the rest are the
// reviewed reply's) ----

// (reply SDynArray / SDynArrayOwner = containers.h CDynArray (28-38, nGrowBy
//  @0x10 confirmed by the reads at 004abb3d..47 THIS session) and
//  CDynArrayPtrOwner (62-66) - canonical names used; field reads at
//  004abac9..d4/004abd4c match.)

struct SEntityListHeaderM51 {         // intrusive list head block (0x10)
    void *pHead;         // +0x00
    void *pTail;         // +0x04
    void *pCursor;       // +0x08
    int32_t nCount;      // +0x0C
};
static_assert(sizeof(SEntityListHeaderM51) == 0x10, "sizeof(list header)");

// (SPtrList of the reply = containers.h CPtrList (142-160): head/tail/cursor/
//  count/cursorValid, 0x14 - canonical name used; reply's CPtrList_* locals
//  0x004ad470/4d0/500 already operate on it.)

struct SWorldLevelPresetM51 {         // g_aWorldLevelPresets entry (stride 0x18,
    int32_t nBiomeId;     // +0x00  \ verified THIS session at 004aa74e/54/5a)
    int32_t nSubLevelId;  // +0x04  /
    int32_t unk_08;       // +0x08
    uint8_t bFlag_0c;     // +0x0C
    uint8_t unk_0d[11];   // +0x0D
};
static_assert(offsetof(SWorldLevelPresetM51, bFlag_0c) == 0x0C, "preset");
static_assert(sizeof(SWorldLevelPresetM51) == 0x18, "sizeof(preset)");

struct SFortressM51 {                 // 0x7788 (allocation at 004ac480-adjacent
    uint8_t unk_00[0x24];             //  pools; fields = reviewed reply)
    int32_t nPoolIndex;               // +0x24
    uint8_t unk_28[0x1d0];
    int32_t unk_1f8;                  // +0x1F8 (zeroed before fortress shutdown)
    uint8_t unk_1fc[0x758c];
};
static_assert(offsetof(SFortressM51, nPoolIndex) == 0x24, "SFortressM51");
static_assert(offsetof(SFortressM51, unk_1f8) == 0x1F8, "SFortressM51");
static_assert(sizeof(SFortressM51) == 0x7788, "sizeof(SFortressM51)");

struct SProjPoolElemM51 {             // projectile/effect pool element
    uint8_t unk_00[0x1c4];
    int32_t nPoolIndex;               // +0x1C4
    uint8_t unk_1c8[0x64];
};
static_assert(offsetof(SProjPoolElemM51, nPoolIndex) == 0x1C4, "proj pool");
static_assert(sizeof(SProjPoolElemM51) == 0x22C, "sizeof(proj pool elem)");

struct SCameraCtrlM51 {               // CCameraController (camera.cpp owns the
    uint8_t unk_00[0xd8];             // ctor 0x004addb0; layout = reviewed reply)
    int32_t nCameraIndex;             // +0xD8
    uint8_t unk_dc[0x20];
};
static_assert(offsetof(SCameraCtrlM51, nCameraIndex) == 0xD8, "SCameraCtrlM51");
static_assert(sizeof(SCameraCtrlM51) == 0xFC, "sizeof(SCameraCtrlM51)");

struct SScriptVMM51 {                 // script VM (0x005bdeac)
    uint8_t unk_00[0x127c];
    int32_t nWeatherType;             // +0x127C
    uint32_t uWeatherDensityBits;     // +0x1280
};
static_assert(offsetof(SScriptVMM51, nWeatherType) == 0x127C, "SScriptVMM51");
static_assert(offsetof(SScriptVMM51, uWeatherDensityBits) == 0x1280, "vm");

#pragma pack(push, 1)
struct SSaveGameMgrM51 {              // temporary savegame manager on load
    uint8_t unk_00[0x3e];
    int32_t nSavedTickOrState;        // +0x3E (unaligned dword)
    uint8_t unk_42[0x32];
};
#pragma pack(pop)
static_assert(offsetof(SSaveGameMgrM51, nSavedTickOrState) == 0x3E, "sgm");
static_assert(sizeof(SSaveGameMgrM51) == 0x74, "sizeof(SSaveGameMgrM51)");

// (SModelTableRecord of the reply = I74's ModelRegistryEntry above (0x20,
//  3776-3792); shutdown zeroes every field EXCEPT flags at +0x14.)

// ---- Globals new to this TU (existing tokens reused where noted above) ----

typedef SWorldLevelPresetM51 WorldPresetTable[64];
typedef int32_t VolumeTable[64];
typedef uint32_t WorldStateArrayM51[10];
typedef IUnknown *MaterialInterfaceArray[4];
// (g_ModelAssetPtrList_5be078: ONE definition, a few lines down; an older one with the undefined type SPtrListM51 stood here, review 4.1)
typedef BOOL (__stdcall *ClipCursorFn)(const RECT *);
#define g_pfnClipCursor          ClipCursor
// (g_ModelAssetPtrList_5be078 = containers.h CPtrList at 0x005be078:
//  cursor <- head [004acea9..be THIS session: [5be078]->[5be080], SETNZ->[5be088]])

// ---- External callees (M051b SECTION D; locals of this TU called directly,
// existing tokens reused - see the merge-notes banner above) ----

#define CNetChatManager_Init \
    RE_FUNC(void *(__attribute__((thiscall)) *)(void *), 0x00403f40)
#define NullSub_00403f60 \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x00403f60)   // = msound.h:451
#define CNetWorldSyncManager_EnableChat \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *, int), 0x0041d050)
#define D3DApp_GetSurfaceDesc \
    RE_FUNC(int (__fastcall *)(void *, void *), 0x00420920)
#define Stratosphere_SetAppActiveFlag1 \
    RE_FUNC(int (__fastcall *)(uintptr_t), 0x00425ae0)
#define Stratosphere_SetAppActiveFlag2 \
    RE_FUNC(int (__fastcall *)(uintptr_t), 0x00425af0)
#define LoadingProgressBar_ComputeTotal \
    RE_FUNC(int (__fastcall *)(int, int, int, int), 0x00428590)       // I104 DONE: canonical name (the "D3DDeviceScore" story is refuted, digest:707); original RET 0x8 but rebuilt + hook in d3dapp.cpp use this GCC __fastcall form (the only asm caller 004aa7b7 sits in the rebuilt body below)
#define LoadingProgressBar_Create \
    RE_FUNC(void (__fastcall *)(int), 0x004285c0)                     // ECX = total (004aa7bc MOV ECX,EAX THIS session)
#define CFortress_Construct \
    RE_FUNC(SFortressM51 *(__attribute__((thiscall)) *)(void *, void *, void *), 0x0042cb20) // ECX=mem, PUSH free(0x574cc0)/active(0x574c80) @004abb03..0a THIS session
#define CFortress_DestroyManagedEffectArray \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x0043cbd0)   // reply's name; shutdown calls it on ALL THREE pool owners too
#define Footprint_InitLookupTables \
    RE_FUNC(void (__cdecl *)(void), 0x0043cdc0)
#define WorldEditor_InitLayersAndPools \
    RE_FUNC(void (__cdecl *)(void), 0x0044fe90)                       // hooked body in world_editor.cpp (I72); call reaches it via the installed patch
#define WorldEditor_ShutdownAndFreePools \
    RE_FUNC(void (__cdecl *)(void), 0x004501b0)
#define CEditorCamera_ResetToDefaultPose \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x00450f50)
#define Proj_Ctor \
    RE_FUNC(SProjPoolElemM51 *(__attribute__((thiscall)) *)(void *, void *, void *), 0x00466430) // ECX=mem (0x22c @004abd17), PUSH free(0x5acc50)/active(0x5acc40) @004abd28..34 THIS session
#define Cursor_DestroyHardwareCursors \
    RE_FUNC(void (__cdecl *)(void), 0x0046ec70)
#define SpriteManager_BindSpriteSheetPointers \
    RE_FUNC(void (__cdecl *)(void), 0x00470750)
#define Beam_ClearAll \
    RE_FUNC(void (__cdecl *)(void), 0x00470a70)
#define GraphicsEngine_Init \
    RE_FUNC(void (__cdecl *)(void), 0x00470d20)
#define Font_InitAllFonts \
    RE_FUNC(void (__cdecl *)(void), 0x004715f0)
#define CSpriteSheet_Destruct \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x00476ff0)
#define CSpriteSpanMask_Destruct \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x00477230)
#define CHudManager_Construct \
    RE_FUNC(void *(__attribute__((thiscall)) *)(void *), 0x00477c50)
#define CHudManager_Destruct \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x00477d20)
#define UiTree_InitAll \
    RE_FUNC(void (__cdecl *)(void), 0x00488d90)
#define UiTree_InitMinimalTreesAndRadar \
    RE_FUNC(void (__cdecl *)(void), 0x004899a0)
#define UiTree_ShutdownAll \
    RE_FUNC(void (__cdecl *)(void), 0x00489ad0)
// REBUILT at I89 chunk 2 (world.cpp, 0x0048b350): the RE_FUNC alias becomes a
// prototype; the call at :4823 links to the rebuilt body directly.
void __cdecl Radar_InitAndGenerateTerrainMap(void);
// REBUILT at I89 chunk 5 (world.cpp, 0x0048c9e0): the RE_FUNC alias becomes a
// prototype (one register arg ECX + bare RET = same codegen as the old
// __fastcall alias); calls link to the rebuilt body directly.
void __attribute__((thiscall)) Viewport_SetRenderTargetSurface(void *surface);
// REBUILT at I89 chunk 6 (world.cpp, 0x0048ca40): the alias becomes a prototype
// under the canonical name (the old alias carried the reply's
// Viewport_UpdateMain3DViewport); the call at :4744 links to the rebuilt body.
void __attribute__((fastcall)) Viewport_UpdateMain3D(int32_t layoutIdx, int32_t forceFull);
// REBUILT at I89 chunk 6 (world.cpp, 0x0048cef0): alias -> prototype, the call
// at :4747 links to the rebuilt body directly.
void __attribute__((fastcall)) Viewport_CreateUnitPreviewViewport(int32_t mode);
#define WorldCollision_DestroyAllObjectsAndSectorMaps \
    RE_FUNC(void (__cdecl *)(void), 0x004a0ea0)
#define CObjectArray_DeleteAllObjects \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004a36c0)
#define CCameraController_Construct \
    RE_FUNC(SCameraCtrlM51 *(__attribute__((thiscall)) *)(void *), 0x004addb0) // hooked body in camera.cpp (I37); 4x loop stride +0xFC @004abc04..12 THIS session
#define CScriptVM_dtor \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004b1020)
#define CScriptVM_SetEntryPoint \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *, int), 0x004b1080) // = sky.h:394
#define CScriptVM_ExecuteSlice \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004b10a0)      // = sky.h:395
#define CSaveGameManager_LoadGameFromFile \
    RE_FUNC(int (__attribute__((thiscall)) *)(void *, const char *), 0x004c4460)
#define CMaterialAsset_DestroyList \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004c89c0)
#define CTextureAsset_DestroyList \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004c8aa0)      // ECX=0x5bdd7c @004ace72 THIS session
#define ModelRegistry_DestroyModelTable \
    RE_FUNC(void (__fastcall *)(void *, int), 0x004cc110)                // ECX=table EDX=count (0x64/0x7e/0x40 @004ace7c..a4 THIS session)
#define Render_InitDefaultLightingAndLODTable \
    RE_FUNC(void (__cdecl *)(void), 0x004d0290)
#define CFogTableManager_InitDeviceFogCaps \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *, void *, void *, int, int), 0x004d4fe0) // self = fog object at 0x005be600
#define CFogAndSkyRenderer_ReleaseSoftwareFogBuffers \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004d56a0) // ECX=0x5be600, no pushed args @004acac5 THIS session
#define LoadWorldEnvironmentAndInitializeAI \
    RE_FUNC(void (__cdecl *)(void), 0x004d6f80)
#define SetActiveWeatherSystem \
    RE_FUNC(void (__fastcall *)(int), 0x004d82c0)
#define Weather_SetDensity \
    RE_FUNC(int32_t (__attribute__((thiscall)) *)(void *, float), 0x004d8480)
#define CSoftwareCursorManager_SetActiveCursorSprite \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *, void *), 0x004e2530)
#define CursorGallery_Construct \
    RE_FUNC(void *(__attribute__((thiscall)) *)(void *, int), 0x004e6e40)
#define CursorGallery_Destruct \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004e6e60)
#define CursorGallery_LoadAnimatedCursorSlot \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *, int, void *, int, int, int, int), 0x004e6fa0)
#define CursorGallery_SetCursorStyle \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *, int), 0x004e7030)
#define MenuEngine_Construct \
    RE_FUNC(void *(__attribute__((thiscall)) *)(void *), 0x004e9dd0)
#define MenuEngine_Destruct \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004e9f10)
#define OptionsMenuState_Constructor \
    RE_FUNC(void *(__attribute__((thiscall)) *)(void *), 0x004f40a0)
#define OptionsMenuState_Destructor \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004f40c0)
#define CFortYardScreen_Ctor \
    RE_FUNC(void *(__attribute__((thiscall)) *)(void *), 0x004f5320)   // alloc 0xa68 @004ac480 THIS session
#define CDaveArchive_OpenAndReadDirectory \
    RE_FUNC(void (__fastcall *)(const char *, void *), 0x004fd830)     // ECX=path EDX=archive (reply STEP 4, confirmed by V051b)
#define CDaveArchive_FreeAllLoadedChunks \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004fe570)
#define CFontManager_Construct \
    RE_FUNC(void *(__attribute__((thiscall)) *)(void *), 0x004ff0c0)
#define CFontManager_Destruct \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004ff100)
#define ConvertColor1555ToNative16Bit \
    RE_FUNC(uint16_t (__fastcall *)(uint32_t), 0x00500d80)
#define RemoveDirectoryRecursive \
    RE_FUNC(void (__fastcall *)(const char *), 0x00501ec0)             // arg "CFD" @0x00545564 (read_memory THIS session)
#define CTacticalMapScreen_Construct \
    RE_FUNC(void *(__attribute__((thiscall)) *)(void *), 0x0050c300)
#define CTacticalMapScreen_Destruct \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x0050c3b0)
#define Sound_Stop \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *, void *), 0x00520a60)
#define Sound_DestroyStream \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *, void *), 0x00520bb0)
#define Sound_SetVolume \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *, void *, int), 0x00520cb0)
#define SoundBankLoad \
    RE_FUNC(int (__attribute__((thiscall)) *)(void *, const char *), 0x00521200)
#define SoundStreamCreate \
    RE_FUNC(int (__attribute__((thiscall)) *)(void *, const char *, void *), 0x00521810)
#define CRT_malloc crt_malloc  // M124i bridge (was RE_FUNC at 0x005230f0)
#define CRT_realloc crt_realloc  // M124i bridge (was RE_FUNC at 0x005231c0)  // // @004abd82 THIS session (DynArray grow)
#define Mem_Free crt_free  // M124i bridge (was RE_FUNC at 0x00523220)  // // = Mem_Free (strat.h)
#define Mem_Alloc crt_operator_new  // M124i bridge (was RE_FUNC at 0x00523420)  // // = Mem_Alloc; @004abaf2 (0x7788 fortress) / 004abbe8 (0x3f4 cameras) / 004abd1c (0x22c proj) THIS session
#define CRT_memmove crt_memmove  // M124i bridge (was RE_FUNC at 0x00527ee0)

// ---- helpers (M051b) ----

static uint8_t CountMaskOnes(int32_t mask) {
    if (mask != 0) {
        while ((mask & 1) == 0) {
            mask >>= 1;
        }
    }
    uint8_t count = 0;
    while ((mask & 1) != 0) {
        mask >>= 1;
        ++count;
    }
    return count;
}

// CreatePtrPoolOwner: [owner]=0x00523420; array header + data 0x005230f0;
// fields per 004abac9..d4 (owner.pArray store, owner.bIsOwner=1,
// [arr+0x14]=1 bZeroInit seen on this path; stores = reviewed reply).
static CDynArrayPtrOwner *CreatePtrPoolOwner(int32_t initialCapacity) {
    CDynArrayPtrOwner *pOwner = (CDynArrayPtrOwner *)Mem_Alloc(sizeof(CDynArrayPtrOwner));
    if (pOwner == nullptr) {
        return nullptr;
    }
    CDynArray *pArr = (CDynArray *)CRT_malloc(sizeof(CDynArray));
    if (pArr == nullptr) {
        pOwner->bIsOwner = 1;
        pOwner->pArray = nullptr;
        return pOwner;
    }
    void *pData = CRT_malloc((size_t)(initialCapacity * 4));
    pArr->pData = pData;
    if (pData == nullptr) {
        Mem_Free(pArr);
        pOwner->pArray = nullptr;
        pOwner->bIsOwner = 1;
        return pOwner;
    }
    pArr->nCount = 0;
    pArr->nElemSize = 4;
    pArr->nCapacity = initialCapacity;
    pArr->nGrowBy = 0x10;
    pArr->bZeroInit = 0;
    pOwner->pArray = pArr;
    pOwner->bIsOwner = 1;
    return pOwner;
}

// Inlined CDynArray insert: count/[EBP+4], elem/[EBP+8], cap/[EBP+0xc],
// grow/[EBP+0x10] all read at 004abb3d..47 + realloc 004abd7d..89 THIS session.
static void DynArray_InsertAt(CDynArray *pArr, int32_t idx, const void *pElem) {
    if (pArr == nullptr) {
        return;
    }
    int32_t count = pArr->nCount;
    if (idx < 0 || idx > count) {
        idx = count;
    }
    int32_t cap = pArr->nCapacity;
    if (count == cap) {
        int32_t elemSize = pArr->nElemSize;
        int32_t newBytes = (cap + pArr->nGrowBy) * elemSize;
        int32_t oldBytes = cap * elemSize;
        void *pNewData = CRT_realloc(pArr->pData, (size_t)newBytes);
        if (pNewData == nullptr) {
            return;
        }
        pArr->pData = pNewData;
        pArr->nCapacity = cap + pArr->nGrowBy;
        if (pArr->bZeroInit != 0) {
            memset((uint8_t *)pNewData + oldBytes, 0, (size_t)(newBytes - oldBytes));
        }
    }
    int32_t elemSize = pArr->nElemSize;
    uint8_t *pSlot = (uint8_t *)pArr->pData + idx * elemSize;
    int32_t tailCount = pArr->nCount - idx;
    if (tailCount > 0) {
        CRT_memmove(pSlot + elemSize, pSlot, (size_t)(tailCount * elemSize));
    }
    memcpy(pSlot, pElem, (size_t)elemSize);
    pArr->nCount++;
}

// ECX = resolved path, EDX = inline CDaveArchive global address (reply STEP 4).
static void ResolveAndOpenDaveArchive(
    char *resolvedBuf,
    const char *baseName,
    const char * const *dirList,
    void *pArchive)
{
    File_ResolveAssetPath(resolvedBuf, baseName, dirList, g_ExtListBuf_5d49b8);
    CDaveArchive_OpenAndReadDirectory(resolvedBuf, pArchive);
}

// Shared body of 0x004aa6c0/0x004ac990 = the original at 0x004aa6d0 (mode in
// ECX from the thunks, kept in ESI; frame SUB ESP,0x320). V051b-reviewed body.
static int Explore_InitWorldCommon(int32_t mode) {
    const char *dirList[3];
    dirList[0] = ADDR_DIR0_559d00;   // 004aa6e4..f4 THIS session
    dirList[1] = ADDR_DIR1_559cf8;
    dirList[2] = nullptr;

    g_5b89bc = 0;               // 004aa6f8 THIS session
    g_5b9e5c = 1;               // 004aa6fe THIS session

    if (mode == 0) {                         // 004aa70d JNZ / 004aa70f..72 THIS session
        int16_t missionId = g_wCurrentBiomeId;
        if (missionId != -1) {               // CMP AX,0xffff
            if (missionId == 1 && g_dword_574b88 != 0) {
                g_WorldId_544e94 = 5;         // 004aa729
                g_MissionNumber_574b30 = 9;      // 004aa733
                g_FogMode_00566d18 = 2;     // 004aa73d
            } else {
                const SWorldLevelPresetM51 &preset = g_aWorldLevelPresets[missionId];
                g_WorldId_544e94 = preset.nBiomeId;     // 004aa74e/60
                g_MissionNumber_574b30 = preset.nSubLevelId; // 004aa754/6a
                g_FogMode_00566d18 = 2 - (preset.bFlag_0c != 0 ? 1 : 0); // 004aa75a NEG/SBB/ADD EDI(2) @004aa770..72
            }
        }
    }

    Explore_UpdateDisplayPalette();          // local 0x004ac9a0 (3034)

    int32_t progressScore;                   // 004aa7b7..be THIS session (M091 row)
    if (mode == 1) {
        progressScore = LoadingProgressBar_ComputeTotal(0x0f, g_MissionNumber_574b30, 0, g_IsSoftwareRenderer_5fdc74);
    } else {
        progressScore = LoadingProgressBar_ComputeTotal(
            g_WorldId_544e94,
            g_MissionNumber_574b30,
            g_NetSession_574644 != nullptr ? 1 : 0,
            g_IsSoftwareRenderer_5fdc74);
    }
    LoadingProgressBar_Create(progressScore); // 004aa7bc MOV ECX,EAX

    g_bInstantEndTrigger_574b80 = 0;
    g_PrimaryPixelFormat.dwSize = sizeof(DDPIXELFORMAT);
    // V051b adaptation 1: lpVtbl form -> member call; slot [ECX+0x54] verified
    // at 004aa7e0 THIS session.
    HRESULT hr = g_pBackBuffer_5fe230->GetPixelFormat(&g_PrimaryPixelFormat);
    if (hr != DD_OK) {
        Explore_FatalErrorExit(kStr_5454c8); // 004aa7e7; local 3420
    }

    if (g_PrimaryPixelFormat.dwRGBBitCount == 8) {        // +0x0C = [0x005bc4bc]
        g_fmtSel_5b78c4 = 5;
        g_fmtSel_5b9a28 = 5;
        g_fmtSel_5ba2e0 = 5;
    } else if (g_PrimaryPixelFormat.dwRGBBitCount == 16) {
        g_fmtSel_5b78c4 = CountMaskOnes((int32_t)g_PrimaryPixelFormat.dwRBitMask);
        g_fmtSel_5b9a28 = CountMaskOnes((int32_t)g_PrimaryPixelFormat.dwGBitMask);
        g_fmtSel_5ba2e0 = CountMaskOnes((int32_t)g_PrimaryPixelFormat.dwBBitMask);
    } else {
        Explore_FatalErrorExit(kStr_5454a0); // "Pixel Bit Depth must be either 8 or 16" (read_memory THIS session)
    }

    Render_InitDefaultLightingAndLODTable();

    g_nRenderState_5b7e4c = 0;
    g_pUnitSoundTable_576980 = nullptr;      // = reply g_pUnitDataPtr_576980
    D3DApp_GetSurfaceDesc(g_p_574a88, g_pSurface_5fe238);

    void *pChatMem = Mem_Alloc(0xac);
    if (pChatMem != nullptr) {
        g_pModal573bbc = (ModalGate573bbc *)CNetChatManager_Init(pChatMem);
    } else {
        g_pModal573bbc = nullptr;
    }

    void *pHudMem = Mem_Alloc(0x13fc);
    if (pHudMem != nullptr) {
        g_HudState_5b6dfc = CHudManager_Construct(pHudMem);
    } else {
        g_HudState_5b6dfc = nullptr;
    }

    g_544e98 = (uint32_t)g_544ea0;   // reuse explore.cpp:1203
    g_bUseAltInputBuffer = 0;
    g_5b7214 = 0;
    g_5b7198 = 0;
    g_MapViewActive_5b7158 = 0;                  // = reply g_nViewportState_5b7158
    g_dwMapView_5b7194 = 0;
    g_544e9c = (uint32_t)g_544ea4;   // reuse explore.cpp:1204

    Viewport_UpdateMain3D(0, 0);   // canonical name since I89 chunk 6
    Viewport_CreateUnitPreviewViewport(mode);
    Viewport_SetRenderTargetSurface(g_pD3DRenderer_5fd494);
    Explore_LoadUnitData();                  // local 0x004a7040 (2485; reply name Explore_LoadUnitDataFile)
    WorldEditor_InitLayersAndPools();        // caller site 004aa974 (I73 note)
    LoadWorldEnvironmentAndInitializeAI();

    CFogTableManager_InitDeviceFogCaps(
        g_FogTableManager_5be600,
        g_pD3DContext_5fd488,               // = reply g_pD3D
        g_pD3DDevice_5fd48c,                // = reply g_pD3DDevice
        g_FogMode_005fdba0 == 2 ? 1 : 0,
        g_IsSoftwareRenderer_5fdc74);

    if (g_IsSoftwareRenderer_5fdc74 == 0 && g_FogMode_005fdba0 != 2) {
        g_bUseHardware3DOr16Bit = 0;
    } else {
        g_bUseHardware3DOr16Bit = 1;
    }

    Explore_RegisterAndPreloadAllUnitAndMiscModels(); // local 0x004a7c10 (I74, 4115)
    if (Explore_InitFortressHexMaterials() == 0) {    // local 0x004aa5b0 (2958)
        return 0;
    }

    SoundBankLoad(g_SoundMgr_5b78c8, kStr_559ce4);
    Sound_Stop(g_SoundMgr_5b78c8, g_hGameMusicB_5b7a60);
    Sound_DestroyStream(g_SoundMgr_5b78c8, g_hGameMusicB_5b7a60);
    Sound_Stop(g_SoundMgr_5b78c8, g_hGameMusicA_5bb408);
    Sound_DestroyStream(g_SoundMgr_5b78c8, g_hGameMusicA_5bb408);

    *(uint32_t *)g_hGameMusicA_5bb408 = 0;
    *(uint32_t *)g_hGameMusicB_5b7a60 = 0;

    char pathBuf1[260];
    char pathBuf2[260];

    if (g_bMultiplayerMode_5b8868 == 0) {   // = reply g_bUseShellMusic (VA 0x005b8868)
        static const uintptr_t kBiomeMusicPrefixes[12] = {
            0x00559ccc, 0x00559cac, 0x00559c94, 0x00559c7c,
            0x00559c64, 0x00559c4c, 0x00559c34, 0x00559c1c,
            0x00559c04, 0x00559bec, 0x00559bd4, 0x00559bbc
        };
        uint32_t biomeIdx = (uint32_t)g_WorldId_544e94;
        if (biomeIdx <= 11) {
            const char *prefix = (const char *)kBiomeMusicPrefixes[biomeIdx];
            strcpy(pathBuf1, prefix);
            strcat(pathBuf1, kStr_559cc8);
            strcat(pathBuf1, kStr_559314);

            strcpy(pathBuf2, prefix);
            strcat(pathBuf2, kStr_559cc4);
            strcat(pathBuf2, kStr_559314);

            SoundStreamCreate(g_SoundMgr_5b78c8, pathBuf1, g_hGameMusicA_5bb408);
            if (*g_hGameMusicB_5b7a60 == 0) {      // 0x004aab7e CMP [0x005b7a60],EBX
                SoundStreamCreate(g_SoundMgr_5b78c8, pathBuf2, g_hGameMusicB_5b7a60);
            }
        }
    } else {
        SoundStreamCreate(g_SoundMgr_5b78c8, kStr_559ba0, g_hGameMusicA_5bb408);
    }

    g_hMusicStream = nullptr;
    if (*g_hGameMusicB_5b7a60 != 0) {
        Sound_SetVolume(g_SoundMgr_5b78c8, g_hGameMusicB_5b7a60, g_MusicVolTable_56e988[g_MusicVolumeIdx_5ef06c]);
        g_hMusicStream = g_hGameMusicB_5b7a60;
    }
    if (*g_hGameMusicA_5bb408 != 0) {
        Sound_SetVolume(g_SoundMgr_5b78c8, g_hGameMusicA_5bb408, g_MusicVolTable_56e988[g_MusicVolumeIdx_5ef06c]);
        g_hMusicStream = g_hGameMusicA_5bb408;
    }

    g_musicTrack_558fb8 = 1;
    g_lastMusicChangeMs_5bdd88 = 0;

    GraphicsEngine_Init();
    Font_InitAllFonts();
    SpriteManager_BindSpriteSheetPointers();
    Beam_ClearAll();
    Footprint_InitLookupTables();
    Explore_BuildSpiralHexDistanceTable();  // local 0x004a74a0 (2571)
    Radar_InitAndGenerateTerrainMap();

    g_pScreenRect_5b9e60->top = 0;
    g_pScreenRect_5b9e60->left = 0;
    g_pScreenRect_5b9e60->right = (int32_t)g_nScreenWidth_5b75e0;
    g_pScreenRect_5b9e60->bottom = (int32_t)g_nScreenHeight_5b7834;

    uint32_t colorArg = (g_wPixelBpp_5bb3fc == 16) ? 0x3e0u : 0u;
    uint16_t nativeColor = ConvertColor1555ToNative16Bit(colorArg);
    g_word_5bd500 = nativeColor;
    *(uint32_t *)(uintptr_t)g_colorKey_5b7a88 = (uint32_t)nativeColor;
    g_uGreenColorNative2 = (uint32_t)nativeColor;

    g_5b1220 = 0;
    g_5b1224 = 0;
    g_5b1228 = 0;

    memset(&g_pEntityListHead_574c80, 0, sizeof(SEntityListHeaderM51));
    memset(&g_FortressFreeList, 0, sizeof(SEntityListHeaderM51));
    g_pFortressPoolOwner = CreatePtrPoolOwner(0x10);

    // 004abae9..bd THIS session: PUSH 0x7788 new, ctor ECX=mem PUSH
    // 0x574cc0/0x574c80, MOV [EAX+0x24],idx (004abb1b - the original ALSO
    // writes [0+0x24] when the ctor path returned NULL: faithful), insert.
    for (int32_t i = 0; i < 0x10; ++i) {
        void *pMem = Mem_Alloc(sizeof(SFortressM51));
        SFortressM51 *pFort = nullptr;
        if (pMem != nullptr) {
            pFort = CFortress_Construct(pMem, &g_pEntityListHead_574c80, &g_FortressFreeList);
        }
        pFort->nPoolIndex = i;              // 004abb1b (+0x24)
        DynArray_InsertAt(g_pFortressPoolOwner->pArray, i, &pFort);
    }

    // 004abbe3..14 THIS session: PUSH 0x3f4 (4 + 4*0xFC), [alloc]=4 count
    // header, 4x ctor stride +0xFC, store array+4 to [0x005bde7c].
    uint32_t *pCamAlloc = (uint32_t *)Mem_Alloc(4 + 4 * sizeof(SCameraCtrlM51));
    if (pCamAlloc != nullptr) {
        *pCamAlloc = 4;
        SCameraCtrlM51 *pCams = (SCameraCtrlM51 *)(pCamAlloc + 1);
        for (int32_t i = 0; i < 4; ++i) {
            CCameraController_Construct(&pCams[i]);
        }
        g_pCameraBase_5bde7c = pCams;
    } else {
        g_pCameraBase_5bde7c = nullptr;
    }

    // 004abc26..3f THIS session: store i at array +0xD8 (nCameraIndex) x4.
    for (int32_t i = 0; i < 4; ++i) {
        ((SCameraCtrlM51 *)g_pCameraBase_5bde7c)[i].nCameraIndex = i;
    }
    g_pCameraController_5bde80 = (CCameraController *)g_pCameraBase_5bde7c; // = reply g_pActiveCameraCtrl; 004abc4a THIS session

    // 004abd11..43 THIS session: PUSH 0x22c, ctor ECX=mem PUSH 0x5acc50/
    // 0x5acc40, MOV [EAX+0x1c4],idx (004abd3d, also unconditional).
    memset(&g_pObjListA_5acc40, 0, sizeof(SEntityListHeaderM51));
    memset(&g_ProjFree, 0, sizeof(SEntityListHeaderM51));
    g_pProjPoolOwner1 = CreatePtrPoolOwner(200);

    for (int32_t i = 0; i < 200; ++i) {
        void *pMem = Mem_Alloc(sizeof(SProjPoolElemM51));
        SProjPoolElemM51 *pProj = nullptr;
        if (pMem != nullptr) {
            pProj = Proj_Ctor(pMem, &g_pObjListA_5acc40, &g_ProjFree);
        }
        pProj->nPoolIndex = i;              // 004abd3d (+0x1c4)
        DynArray_InsertAt(g_pProjPoolOwner1->pArray, i, &pProj);
    }

    g_nProjCounter_5acc20 = 0;
    g_nProjCounter_5acc04 = 0;
    g_nProjCounter_5acbbc = 0;
    memset(&g_pObjListB_5acc08, 0, sizeof(SEntityListHeaderM51));
    memset(&g_pProjectileList_5acc28, 0, sizeof(SEntityListHeaderM51));
    g_pProjPoolOwner2 = CreatePtrPoolOwner(100);

    for (int32_t i = 0; i < 100; ++i) {
        void *pMem = Mem_Alloc(sizeof(SProjPoolElemM51));
        SProjPoolElemM51 *pProj = nullptr;
        if (pMem != nullptr) {
            pProj = Proj_Ctor(pMem, &g_pObjListB_5acc08, &g_pProjectileList_5acc28);
        }
        pProj->nPoolIndex = i;
        DynArray_InsertAt(g_pProjPoolOwner2->pArray, i, &pProj);
    }

    memset(&g_pObjListC_5acbd8, 0, sizeof(SEntityListHeaderM51));
    memset(&g_EffectFree, 0, sizeof(SEntityListHeaderM51));
    g_pProjPoolOwner3 = CreatePtrPoolOwner(100);

    for (int32_t i = 0; i < 100; ++i) {
        void *pMem = Mem_Alloc(sizeof(SProjPoolElemM51));
        SProjPoolElemM51 *pProj = nullptr;
        if (pMem != nullptr) {
            pProj = Proj_Ctor(pMem, &g_pObjListC_5acbd8, &g_EffectFree);
        }
        pProj->nPoolIndex = i;
        DynArray_InsertAt(g_pProjPoolOwner3->pArray, i, &pProj);
    }

    memset(g_auWorldState_5b7848, 0, sizeof(g_auWorldState_5b7848));
    g_nBoxSelectState_5b787c = 0;           // = reply g_nWorldState_5b787c
    g_MenuEngineFlag_5b7be0 = 0;            // = reply g_nWorldState_5b7be0
    g_DebugDrawReady = 0;
    g_bShowRangeRings_5b9cd0 = 1;           // = reply g_nWorldState_5b9cd0
    g_nWorldState_5b886c = 1;
    g_bDisableSceneLights_5bc1fc = 1;
    g_fHorizonOffset_5b8724 = 0;
    g_fWeaponInaccuracy_5acc00 = 0;

    void *pEditorCamMem = Mem_Alloc(sizeof(SCameraCtrlM51));
    SCameraCtrlM51 *pEditorCam = nullptr;
    if (pEditorCamMem != nullptr) {
        pEditorCam = CCameraController_Construct(pEditorCamMem);   // 004ac218 ctor call THIS session (region)
    }
    g_pEditorCameraCtrl = pEditorCam;
    CEditorCamera_ResetToDefaultPose(pEditorCam);

    if (mode == 0) {
        g_58a020 = 0;
    }

    // M128-fix-7 (session 314): the window-message filter stored by the two
    // SetAppActiveFlag calls, 0x004e3830..0x004e396f.  It is a LAB_ sub-block (no
    // functions.tsv entry), so check_hooks.py rule (a) forbids a hook: the proxy build
    // passes the ORIGINAL VA (the 1998 code runs = A/B) and only build/strat_re.exe needs
    // a body here.  Asm read THIS session: pack dump 0x004e3830-0x004e392c plus
    // `asm.py 0x004e3930` (to the RET at 0x004e396f).
    //
    // Convention from the asm: ECX = the message, EDX = its first parameter, ONE stack
    // argument, `RET 0x4` at 0x004e387f / 0x004e38f2 / 0x004e3965 / 0x004e396f, and
    // PUSH ESI/EDI + POP at every exit -> GCC __attribute__((fastcall))(msg, wParam,
    // stack lParam).  Dispatch (0x004e3831-0x004e384b): 0x100 -> key-down arm,
    // 0x102 -> char arm, 0x200 -> mouse-move arm, anything else -> return 1 (0x004e3968).
    // The handler is installed twice (Flag1/Flag2) and called by code that is not rebuilt
    // yet, so the meaning of the return value comes from the original only: every path
    // returns 1 except that a non-zero from the chat-manager call jumps straight to the
    // `return 1` exit (0x004e393d / 0x004e38da -> 0x004e3968).
#ifdef STRAT_STANDALONE
    const void *pAppMsgFilter = (const void *)&AppMsgFilter_004e3830;
#else
    const void *pAppMsgFilter = RE_FUNC(void *, 0x004e3830);
#endif
    Stratosphere_SetAppActiveFlag1((uintptr_t)pAppMsgFilter);
    Stratosphere_SetAppActiveFlag2((uintptr_t)pAppMsgFilter);

    char resolvedPath[260];
    if (mode == 0) {
        int16_t bpp = g_wPixelBpp_5bb3fc;
        int16_t width = g_nScreenWidth_5b75e0;
        const char *dave4Name;
        if (bpp == 16 && width > 320) {
            ResolveAndOpenDaveArchive(resolvedPath, kStr_559b8c, dirList, g_daveArchive_5b9b80);
            ResolveAndOpenDaveArchive(resolvedPath, kStr_559b78, dirList, g_daveArchive_5b9a40);
            ResolveAndOpenDaveArchive(resolvedPath, kStr_559b30, dirList, ((void*)(uintptr_t)g_pMenuArchive_5b8870));
            dave4Name = kStr_559b44;
        } else if (bpp == 8 && width > 320) {
            ResolveAndOpenDaveArchive(resolvedPath, kStr_559afc, dirList, g_daveArchive_5b9b80);
            ResolveAndOpenDaveArchive(resolvedPath, kStr_559ae8, dirList, g_daveArchive_5b9a40);
            ResolveAndOpenDaveArchive(resolvedPath, kStr_559ad4, dirList, ((void*)(uintptr_t)g_pMenuArchive_5b8870));
            dave4Name = kStr_559ac0;
        } else {
            ResolveAndOpenDaveArchive(resolvedPath, kStr_559afc, dirList, g_daveArchive_5b9b80);
            ResolveAndOpenDaveArchive(resolvedPath, kStr_559ae8, dirList, g_daveArchive_5b9a40);
            ResolveAndOpenDaveArchive(resolvedPath, kStr_559aac, dirList, ((void*)(uintptr_t)g_pMenuArchive_5b8870));
            dave4Name = kStr_559a98;
        }
        ResolveAndOpenDaveArchive(resolvedPath, dave4Name, dirList, ((void*)(uintptr_t)ARCHIVE_5ba198));
        ResolveAndOpenDaveArchive(resolvedPath, kStr_559b68, dirList, ((void*)(uintptr_t)g_pMenuBgArchive_5b8728));
        ResolveAndOpenDaveArchive(resolvedPath, kStr_559b58, dirList, g_chronicleArchive);

        void *pCurMem = Mem_Alloc(0x28);
        void *pCurGallery = (pCurMem != nullptr) ? CursorGallery_Construct(pCurMem, 5) : nullptr;
        g_pCursorGallery_5b78dc = pCurGallery;
        CursorGallery_LoadAnimatedCursorSlot(pCurGallery, 1, ((void*)(uintptr_t)g_pMenuBgArchive_5b8728), 0, 1, 7, 7);
        CursorGallery_LoadAnimatedCursorSlot(g_pCursorGallery_5b78dc, 3, ((void*)(uintptr_t)g_pMenuBgArchive_5b8728), 1, 1, 0, 0);
        if (g_pSoftwareCursorManager == nullptr) {
            CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 0);
        }

        void *pMenuMem = Mem_Alloc(0x814);
        g_pMenuEngine_5bda78 = (UiSkin *)((pMenuMem != nullptr) ? MenuEngine_Construct(pMenuMem) : nullptr);

        void *pFontMem = Mem_Alloc(0x3318);
        g_pFontManager_5b7e50 = (pFontMem != nullptr) ? CFontManager_Construct(pFontMem) : nullptr;

        void *pTacMem = Mem_Alloc(0x3c0);
        g_pWorldTerrain_5bc1f8 = (pTacMem != nullptr) ? CTacticalMapScreen_Construct(pTacMem) : nullptr;

        void *pOptMem = Mem_Alloc(0x84);
        g_pScreen5bbe64 = (ScreenView5bbe64 *)((pOptMem != nullptr) ? (uint8_t *)OptionsMenuState_Constructor(pOptMem) : nullptr); // = reply g_pOptionsMenuState (VA 0x005bbe64)
    } else if (mode == 1) {
        ResolveAndOpenDaveArchive(resolvedPath, kStr_559b8c, dirList, g_daveArchive_5b9b80);
        ResolveAndOpenDaveArchive(resolvedPath, kStr_559b78, dirList, g_daveArchive_5b9a40);
        ResolveAndOpenDaveArchive(resolvedPath, kStr_559b68, dirList, ((void*)(uintptr_t)g_pMenuBgArchive_5b8728));
        ResolveAndOpenDaveArchive(resolvedPath, kStr_559b58, dirList, g_chronicleArchive);
        ResolveAndOpenDaveArchive(resolvedPath, kStr_559b44, dirList, ((void*)(uintptr_t)ARCHIVE_5ba198));
        ResolveAndOpenDaveArchive(resolvedPath, kStr_559b30, dirList, ((void*)(uintptr_t)g_pMenuArchive_5b8870));
        ResolveAndOpenDaveArchive(resolvedPath, kStr_559b20, dirList, g_yardArchive);
        ResolveAndOpenDaveArchive(resolvedPath, kStr_559b10, dirList, g_yardMetersArchive);

        void *pCurMem = Mem_Alloc(0x28);
        void *pCurGallery = (pCurMem != nullptr) ? CursorGallery_Construct(pCurMem, 5) : nullptr;
        g_pCursorGallery_5b78dc = pCurGallery;
        CursorGallery_LoadAnimatedCursorSlot(pCurGallery, 1, ((void*)(uintptr_t)g_pMenuBgArchive_5b8728), 0, 1, 7, 7);
        CursorGallery_LoadAnimatedCursorSlot(g_pCursorGallery_5b78dc, 3, ((void*)(uintptr_t)g_pMenuBgArchive_5b8728), 1, 1, 0, 0);
        CursorGallery_LoadAnimatedCursorSlot(g_pCursorGallery_5b78dc, 5, ((void*)(uintptr_t)g_pMenuBgArchive_5b8728), 2, 1, 7, 7);
        if (g_pSoftwareCursorManager == nullptr) {
            CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 0);
        }

        void *pMenuMem = Mem_Alloc(0x814);
        g_pMenuEngine_5bda78 = (UiSkin *)((pMenuMem != nullptr) ? MenuEngine_Construct(pMenuMem) : nullptr);

        void *pFontMem = Mem_Alloc(0x3318);
        g_pFontManager_5b7e50 = (pFontMem != nullptr) ? CFontManager_Construct(pFontMem) : nullptr;

        void *pYardMem = Mem_Alloc(0xa68); // 004ac480 THIS session
        g_pGameModeState_5b78d0 = (pYardMem != nullptr) ? (uint8_t *)CFortYardScreen_Ctor(pYardMem) : nullptr; // = reply g_pFortYardScreen (VA 0x005b78d0)

        void *pTacMem = Mem_Alloc(0x3c0);
        g_pWorldTerrain_5bc1f8 = (pTacMem != nullptr) ? CTacticalMapScreen_Construct(pTacMem) : nullptr;

        void *pOptMem = Mem_Alloc(0x84);
        g_pScreen5bbe64 = (ScreenView5bbe64 *)((pOptMem != nullptr) ? (uint8_t *)OptionsMenuState_Constructor(pOptMem) : nullptr);
    }

    g_nWorldState_5749d0 = 0;
    if (g_bClipCursorEnabled != 0) {
        g_pfnClipCursor(g_pScreenRect_5b9e60);
    }

    if (g_NetSession_574644 != nullptr) {
        CNetWorldSyncManager_EnableChat(g_NetSession_574644, 1);
    }

    if (g_SkipInitialScriptSlice_574b3c == 0) {
        UiTree_InitAll();
        CScriptVM_SetEntryPoint(g_MissionScriptVM_5bdeac, 1);
        CScriptVM_ExecuteSlice(g_MissionScriptVM_5bdeac);
        CScriptVM_SetEntryPoint(g_MissionScriptVM_5bdeac, 2);
        g_5b7e40 = 1000;
        g_pCameraController_5bde80 = (CCameraController *)g_pCameraBase_5bde7c;
        g_bSkipTerrainRender_5b7888 = 0;
        return 1;
    }

    UiTree_InitMinimalTreesAndRadar();
    SSaveGameMgrM51 *pSaveMgr = (SSaveGameMgrM51 *)Mem_Alloc(sizeof(SSaveGameMgrM51));
    g_pSaveGameManager = pSaveMgr;
    CSaveGameManager_LoadGameFromFile(pSaveMgr, g_szCurrentSaveFilename);
    g_5b7e40 = ((SSaveGameMgrM51 *)g_pSaveGameManager)->nSavedTickOrState;
    Mem_Free(g_pSaveGameManager);
    g_pSaveGameManager = nullptr;

    SetActiveWeatherSystem(((SScriptVMM51 *)g_MissionScriptVM_5bdeac)->nWeatherType);
    if (g_ActiveWeatherSystem_5e0a44 != nullptr) {
        float density = 0.0f;
        memcpy(&density, &((SScriptVMM51 *)g_MissionScriptVM_5bdeac)->uWeatherDensityBits, sizeof(density));
        Weather_SetDensity(g_ActiveWeatherSystem_5e0a44, density);
    }
    g_SkipInitialScriptSlice_574b3c = 0;
    return 1;
}

// 0x004aa6c0: thunk 33 c9 / JMP 0x004aa6d0 -> full gameplay world (mode 0).
int __cdecl Explore_InitGameWorld(void) {
    return Explore_InitWorldCommon(0);
}
RE_REPLACE_SIG(0x004aa6c0, Explore_InitGameWorld, "explore", "33c9e90900");

// 0x004ac990: thunk b9 01000000 / JMP 0x004aa6d0 -> cutscene / Fort-Yard world
// (mode 1); Ghidra name Explore_InitCutsceneWorld, caller 0x00426db9.
int __cdecl Explore_InitCutsceneWorld(void) {
    return Explore_InitWorldCommon(1);
}
RE_REPLACE_SIG(0x004ac990, Explore_InitCutsceneWorld, "explore", "b901000000");

// ---- 0x004acac0 Explore_ShutdownGameWorld (cdecl void, RET 0x0) ----

static void DestroyProjectilePoolAndOwner(SEntityListHeaderM51 &activeList,
                                             CDynArrayPtrOwner *&pOwner) {
    void *pProj = activeList.pHead;
    while (pProj != nullptr) {
        pProj = Proj_DeactivateAndReturnToPool((CProjectileOrEffect *)pProj, 0);
    }
    CDynArrayPtrOwner *pPoolOwner = pOwner;
    if (pPoolOwner != nullptr) {
        // reply keeps the fortress-flavoured name for this pool-owner dtor
        CFortress_DestroyManagedEffectArray(pPoolOwner);
        CDynArray *pArr = pPoolOwner->pArray;
        if (pArr != nullptr) {
            if (pArr->pData != nullptr) {
                Mem_Free(pArr->pData);
            }
            Mem_Free(pArr);
        }
        Mem_Free(pPoolOwner);
    }
    pOwner = nullptr;
}

static void ClearSpriteSheetPtr(void *&pSheet) {
    void *p = pSheet;
    if (p != nullptr) {
        CSpriteSheet_Destruct(p);
        Mem_Free(p);
    }
    pSheet = nullptr;
}

// all fields except flags(+0x14) zeroed - I74's ModelRegistryEntry layout
static void ClearModelTableRecords(ModelRegistryEntry *pRecords, int32_t count) {
    for (int32_t i = 0; i < count; ++i) {
        pRecords[i].filename = 0;   // +0x04
        pRecords[i].index = 0;      // +0x08
        pRecords[i].table = 0;      // +0x0c
        pRecords[i].capacity = 0;   // +0x10
        pRecords[i].tag = 0;        // +0x18
        pRecords[i].unk_1c = 0;     // +0x1c
        pRecords[i].asset = 0;      // +0x00
    }
}

void __cdecl Explore_ShutdownGameWorld(void) {
    CFogAndSkyRenderer_ReleaseSoftwareFogBuffers(g_FogTableManager_5be600); // ECX prologue @004acac5 THIS session

    if (g_NetSession_574644 != nullptr) {
        CNetWorldSyncManager_EnableChat(g_NetSession_574644, 0);
    }

    SFortressM51 *pFort = (SFortressM51 *)g_pEntityListHead_574c80;
    while (pFort != nullptr) {
        pFort->unk_1f8 = 0;
        pFort = (SFortressM51 *)CFortress_Shutdown((CFortress *)pFort); // = reply CFortress_ShutdownAndReturnToFreeList, canonical name (75)
    }

    CDynArrayPtrOwner *pFortOwner = g_pFortressPoolOwner;
    if (pFortOwner != nullptr) {
        CFortressPoolOwner_DestroyAllFortresses(pFortOwner);   // local 3403
        CDynArray *pArr = pFortOwner->pArray;
        if (pArr != nullptr) {
            if (pArr->pData != nullptr) {
                Mem_Free(pArr->pData);
            }
            Mem_Free(pArr);
        }
        Mem_Free(pFortOwner);
    }
    g_pFortressPoolOwner = nullptr;

    DestroyProjectilePoolAndOwner(*(SEntityListHeaderM51 *)&g_pObjListA_5acc40, g_pProjPoolOwner1);
    DestroyProjectilePoolAndOwner(*(SEntityListHeaderM51 *)&g_pObjListB_5acc08, g_pProjPoolOwner2);
    DestroyProjectilePoolAndOwner(*(SEntityListHeaderM51 *)&g_pObjListC_5acbd8, g_pProjPoolOwner3);

    SCameraCtrlM51 *pCams = ((SCameraCtrlM51*)(uintptr_t)g_pCameraBase_5bde7c);
    if (pCams != nullptr) {
        int32_t count = *((int32_t *)pCams - 1);       // [alloc]=4 header (004abbf7 THIS session)
        void *pRawAlloc = (int32_t *)pCams - 1;
        SCameraCtrlM51 *pCur = pCams + count;
        // M144-50: the gate is DEC EAX + `JS 0x004acc62` at 0x004acc49/4d: the dtor loop
        // runs only when (count-1) >= 0 (signed); a negative header count SKIPS the loop
        // and only free()s the block. `rem != 0` would iterate ~2^32 times for count < 0.
        for (int32_t rem = count; rem > 0; --rem) {
            --pCur;
            NullSub_00403f60(pCur);
        }
        Mem_Free(pRawAlloc);
    }
    g_pCameraBase_5bde7c = nullptr;

    SCameraCtrlM51 *pEditorCam = g_pEditorCameraCtrl;
    if (pEditorCam != nullptr) {
        NullSub_00403f60(pEditorCam);
        Mem_Free(pEditorCam);
    }
    g_pEditorCameraCtrl = nullptr;
    g_pCameraController_5bde80 = nullptr;

    CDynArrayPtrOwner_FreeAllElements(&g_DynArrayOwner_5b7508);  // local 3373
    CDynArray *pArr5b7508 = g_DynArrayOwner_5b7508.pArray;
    if (pArr5b7508 != nullptr) {
        if (pArr5b7508->bZeroInit != 0) {
            memset(pArr5b7508->pData, 0, (size_t)(pArr5b7508->nCount * pArr5b7508->nElemSize));
        }
        pArr5b7508->nCount = 0;
    }

    CObjectArray_DeleteAllObjects(&g_ObjectArrayOwner_5acb90);
    CDynArray *pArr5acb90 = g_ObjectArrayOwner_5acb90.pArray;
    if (pArr5acb90 != nullptr) {
        if (pArr5acb90->bZeroInit != 0) {
            memset(pArr5acb90->pData, 0, (size_t)(pArr5acb90->nElemSize * pArr5acb90->nCount));
        }
        pArr5acb90->nCount = 0;
    }

    WorldEditor_ShutdownAndFreePools();

    g_bUseAltInputBuffer = 0;
    SScriptVMM51 *pVM = ((SScriptVMM51*)(uintptr_t)g_MissionScriptVM_5bdeac);
    if (pVM != nullptr) {
        CScriptVM_dtor(pVM);
        Mem_Free(pVM);
    }
    g_MissionScriptVM_5bdeac = nullptr;

    Mem_Free(g_5bded8);
    g_5bded8 = nullptr;
    Mem_Free(g_5bdebc);
    g_5bdebc = nullptr;
    Mem_Free(g_5bdeb8);
    g_5bdeb8 = nullptr;
    Mem_Free(g_5bded4);
    g_5bded4 = nullptr;
    Mem_Free(g_5bdec8);
    g_5bdec8 = nullptr;
    Mem_Free(g_5bdec4);
    g_5bdec4 = nullptr;
    Mem_Free(g_5bde8c);
    g_5bde8c = nullptr;

    UiTree_ShutdownAll();

    void *pHud = g_HudState_5b6dfc;
    if (pHud != nullptr) {
        CHudManager_Destruct(pHud);
        Mem_Free(pHud);
    }
    g_HudState_5b6dfc = nullptr;

    void *pChat = g_pModal573bbc;
    if (pChat != nullptr) {
        NullSub_00403f60(pChat);
        Mem_Free(pChat);
    }
    g_pModal573bbc = nullptr;

    for (int32_t i = 0; i < 4; ++i) {
        IUnknown *pMat = (IUnknown *)((void **)(uintptr_t)&g_pHexBufRed_5bc4d8)[i];
        if (pMat != nullptr) {
            pMat->Release();        // V051b adaptation 2; slot [ECX+0x8] @004ace0b THIS session
            ((void **)(uintptr_t)&g_pHexBufRed_5bc4d8)[i] = nullptr;
        }
    }

    Mem_Free(g_pUnitStringBlock_576948);   // = reply g_pUnitDataPtr_576948
    g_pUnitStringBlock_576948 = nullptr;
    Mem_Free(g_pUnitSoundTable_576980);    // = reply g_pUnitDataPtr_576980
    g_pUnitSoundTable_576980 = nullptr;

    void *pObj5b6d6c = g_pLineBatcher_5b6d6c;
    if (pObj5b6d6c != nullptr) {
        NullSub_00403f60(pObj5b6d6c);
        Mem_Free(pObj5b6d6c);
        g_pLineBatcher_5b6d6c = nullptr;
    }

    WorldCollision_DestroyAllObjectsAndSectorMaps();
    CMaterialAsset_DestroyList(((void *)(uintptr_t)&g_pMaterialAssetList_5bdd78));
    CTextureAsset_DestroyList(((void *)(uintptr_t)&g_pTextureAssetList_5bdd7c));   // ECX @004ace72 THIS session
    ModelRegistry_DestroyModelTable(g_ModelLoadCtx_58afe8, 0x64);  // 004ace7c..86 THIS session
    ModelRegistry_DestroyModelTable(g_UnitModelTable, 0x7e);  // 004ace8b..95 THIS session
    ModelRegistry_DestroyModelTable(g_MiscModelTable, 0x40);  // 004ace9a..a4 THIS session

    // cursor<-head + cursorValid SETNZ @004acea9..be THIS session (CPtrList
    // offsets +0x08/+0x10); walk/destruct/pop below = reviewed reply.
    g_ModelAssetPtrList_5be078.cursor = g_ModelAssetPtrList_5be078.head;
    g_ModelAssetPtrList_5be078.cursorValid = (g_ModelAssetPtrList_5be078.head != nullptr) ? 1 : 0;
    if (g_ModelAssetPtrList_5be078.cursorValid != 0) {
        do {
            void *pModelAsset = nullptr;
            CPtrList_GetCurrent(&g_ModelAssetPtrList_5be078, &pModelAsset); // local 3317
            if (pModelAsset != nullptr) {
                CModelAsset_ScalarDeletingDestructor((CModelAsset *)pModelAsset, 1); // local 3189/3135
            }
            CPtrList_AdvanceCursor(&g_ModelAssetPtrList_5be078, 0);          // local 3345
        } while (g_ModelAssetPtrList_5be078.cursorValid != 0);
    }
    while (CPtrList_PopFront(&g_ModelAssetPtrList_5be078) != 0) {            // local 3285
    }
    NullSub_00403f60(&g_ModelAssetPtrList_5be078);

    Mem_Free(g_RowStartTable_5b9a38);
    g_RowStartTable_5b9a38 = nullptr;
    Mem_Free(g_pBuf_5bc4e8);
    g_pBuf_5bc4e8 = nullptr;

    if (*(uint32_t *)(uintptr_t)g_devOut_5b3f78 != 0) {
        // V051b adaptation 3: DestroyMatrix -> DeleteMatrix (mingw d3d.h);
        // vtable slot +0x48 = 004acf52 CALL [EDX+0x48] THIS session, handle
        // cleared right after (004acf55).
        ((IDirect3DDevice *)g_pD3DDevice_5fd48c)->DeleteMatrix((D3DMATRIXHANDLE)*(uint32_t *)(uintptr_t)g_devOut_5b3f78);
        *(uint32_t *)(uintptr_t)g_devOut_5b3f78 = 0;
    }

    ClearSpriteSheetPtr(*(void **)&g_pFontAtlasHdr_5b3930);
    ClearSpriteSheetPtr(*(void **)&g_pSheetGui2_5b3ecc);
    ClearSpriteSheetPtr(*(void **)&g_pSheetBlit_5b1aa8);
    ClearSpriteSheetPtr(*(void **)&g_pSheetBlit2_5b387c);
    ClearSpriteSheetPtr(*(void **)&g_pSheetBuild_5b3fac);
    ClearSpriteSheetPtr(*(void **)&g_pSheetEdit_5b3ee0);
    ClearSpriteSheetPtr(*(void **)&g_pSheetEdit2_5b3a54);
    ClearSpriteSheetPtr(g_pRadarSpriteSheet_5b7124);

    void *pSpanMask = g_pSpriteSpanMask_5b38a8;
    if (pSpanMask != nullptr) {
        CSpriteSpanMask_Destruct(pSpanMask);
        Mem_Free(pSpanMask);
    }
    g_pSpriteSpanMask_5b38a8 = nullptr;

    typedef void *(__attribute__((thiscall)) *ScalarDeletingDtorFn)(void *, int);

    void *pWeather = g_ActiveWeatherSystem_5e0a44;
    if (pWeather != nullptr) {
        ScalarDeletingDtorFn pfnDtor = *(ScalarDeletingDtorFn *)(*(uintptr_t *)pWeather);
        pfnDtor(pWeather, 1);
        g_ActiveWeatherSystem_5e0a44 = nullptr;
    }

    if (g_pSoftwareCursorManager != nullptr) {
        CSoftwareCursorManager_SetActiveCursorSprite(g_pSoftwareCursorManager, nullptr);
        Cursor_DestroyHardwareCursors();
    }

    ClearModelTableRecords(g_UnitModelRegistry_5ba2f0, 126); // unit registry base = I74 ECX (004a96c3)
    ClearModelTableRecords((ModelRegistryEntry *)PROJ_MODEL_DESCS, 64);  // misc registry base = I74 ECX (004aa4ac)
    if (g_nEditorModelCount_589c8c > 0) {
        ClearModelTableRecords((ModelRegistryEntry *)(uintptr_t)g_aEditorModelDescriptors_58a0d8, g_nEditorModelCount_589c8c);
    }

    void *pMenu = g_pMenuEngine_5bda78;
    if (pMenu != nullptr) {
        MenuEngine_Destruct(pMenu);
        Mem_Free(pMenu);
        g_pMenuEngine_5bda78 = nullptr;
    }

    void *pFont = g_pFontManager_5b7e50;
    if (pFont != nullptr) {
        CFontManager_Destruct(pFont);
        Mem_Free(pFont);
        g_pFontManager_5b7e50 = nullptr;
    }

    void *pCurGallery = g_pCursorGallery_5b78dc;
    if (pCurGallery != nullptr) {
        CursorGallery_Destruct(pCurGallery);
        Mem_Free(pCurGallery);
        g_pCursorGallery_5b78dc = nullptr;
    }

    void *pTacMap = g_pWorldTerrain_5bc1f8;
    if (pTacMap != nullptr) {
        CTacticalMapScreen_Destruct(pTacMap);
        Mem_Free(pTacMap);
        g_pWorldTerrain_5bc1f8 = nullptr;
    }

    void *pOptMenu = g_pScreen5bbe64;   // = reply g_pOptionsMenuState (VA 0x005bbe64)
    if (pOptMenu != nullptr) {
        OptionsMenuState_Destructor(pOptMenu);
        Mem_Free(pOptMenu);
        g_pScreen5bbe64 = nullptr;
    }

    void *pObj5b9a18 = g_pModalDialog_5b9a18;
    if (pObj5b9a18 != nullptr) {
        ScalarDeletingDtorFn pfnDtor = *(ScalarDeletingDtorFn *)(*(uintptr_t *)pObj5b9a18);
        pfnDtor(pObj5b9a18, 1);
        g_pModalDialog_5b9a18 = nullptr;
    }

    static const uintptr_t kDaveArchivesToFree[17] = {
        0x005b9b80, 0x005b9a40, 0x005b7a90, 0x005b8870,
        0x005b8728, 0x005bc208, 0x005ba198, 0x005bb2b8,
        0x005b7cf8, 0x005bbf70, 0x005bc0b0, 0x005bb410,
        0x005b76f0, 0x005b85e0, 0x005b8040, 0x005b8180,
        0x005bc350
    };
    for (int32_t i = 0; i < 17; ++i) {
        CDaveArchive_FreeAllLoadedChunks((void *)kDaveArchivesToFree[i]);
    }

    RemoveDirectoryRecursive(kStrCfd_545564);  // "CFD" (read_memory THIS session)
}
RE_REPLACE_SIG(0x004acac0, Explore_ShutdownGameWorld, "explore", "5153555657");
