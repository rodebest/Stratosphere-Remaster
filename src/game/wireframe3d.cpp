// Stratosphere rebuild - src/game/wireframe3d.cpp
//
// The Wireframe3D world-space line queue (I82 chunk 3, reply M070_reply.txt):
//   0x00472ab0 Wireframe3D_AddPolarArcSector      (250 B, 00472ab0..00472ba7)
//   0x00472bb0 Wireframe3D_AddPolarLineSegment    (245 B, 00472bb0..00472ca2)
//   0x00472cb0 Wireframe3D_AddHorizontalLineSegment (102 B, 00472cb0..00472d13)
//   0x00472d20 Wireframe3D_Add3DLineSegment       (102 B, 00472d20..00472d83)
//   0x00472d90 Wireframe3D_FlushQueuedLines       (232 B, 00472d90..00472e77)
// Every body was re-read IN FULL against decomp/strat_all.asm THIS session
// (session 406); the reply's semantics and stack-arg orders matched throughout,
// with the one slot-ABI deviation recorded at Wireframe3D_FlushQueuedLines below.
//
// ABI (all from the asm): the polar pair is fastcall(ECX = center float[2] (x,z),
// DL = color; four pushed floats; RET 0x10, c21000 at 00472b7a/00472ba7 and
// 00472ca2); the two adders are fastcall(ECX = pt1, EDX = pt2; one pushed byte
// arg = color, read at 00472cfb [ESP+0xc] / 00472d78 [ESP+0x8] after the pushes
// and POP EBX; RET 4 c20400 at 00472d13/00472d83); the flush is cdecl RET 0.
// Definitions use the house GCC-fastcall form for this shape (like
// CMatrix4x4_ProjectPointToScreen, explore.cpp:2033, and
// CModelInstance_RenderHierarchical, renderqueue.cpp) and every caller-side
// RE_FUNC macro uses the same type. The un-rebuilt ORIGINAL callers of the
// four adders (0x004387d0 x4 -> 0x00472cb0 + 0x00438cde -> 0x00472d20,
// 0x00439260 x2 -> 0x00472ab0) push args with no cleanup (the original callees
// popped them) and will leave those pushes down until the M097d/M097e replies
// merge them; noted in RE_NOTES 406 and the handoff.

#include "wireframe3d.h"

#include <stdint.h>
#include <stddef.h>
#include <math.h>

#include "../core/re.h"
#include "../data/globals.h"

// .rdata float constants, values read from the image THIS session
// (Ghidra read_memory 0x0053c4f0 len 96): 0x0053c4f4 = Pi (40490fdb),
// 0x0053c500 = 0.5 (3f000000), 0x0053c528 = 1/12 (3daaaaab). These are copies
// distinct from globals.h kF_Pi (0x0053c410) / kF_Half (0x0053c420).

// Callees (canonical names / conventions verified against src/ and the asm).
// FastMath_Cos (0x004ada30) loads an exact 32-bit float table entry into ST0 (RET 4).
#define FastMath_Cos \
    RE_FUNC(float(__attribute__((stdcall)) *)(float angle), 0x004ada30) // RET 4, rebuilt explore.cpp:3472
#define CMatrix4x4_ProjectPointToScreen \
    RE_FUNC(void(__attribute__((fastcall)) *)(const void *pMatrix, const void *pPoint, \
                                              int32_t *pOut, const void *pViewport), 0x004a6cd0) // rebuilt explore.cpp:2055
#define CD3DLineBatcher_AddLine3D \
    RE_FUNC(void(__attribute__((thiscall)) *)(void *batcher, const float *pt1, const float *pt2, \
                                              int32_t colorArg), 0x00477620) // 00472e4d-56: PUSH color,pt2,pt1 no ADD ESP -> RET 0xc
// Slot function pointers (same convention as world.cpp:2673-2678 for the H/V line
// slots). Target for 0x005b3fa8 per the init tables projectile.cpp:5053-5065:
// 8-bit set -> 0x004743e0, 16-bit set -> 0x004747a0 (NOT yet rebuilt, later I82
// chunk - see the FlushQueuedLines note).
typedef void(__attribute__((fastcall)) *DrawZLineFn)(int32_t x1, int32_t y1, int32_t z1,
                                                     int32_t x2, int32_t y2, int32_t z2,
                                                     uint8_t color, const void *clipRect);
// world.cpp:2690 same name/VA (explore.cpp:590 too); globals.h keeps it untyped.

// ===========================================================================
// 0x00472bb0 (245 B): fastcall(ECX = center float[2] (x,z), DL = color,
// stack angle1, radius1, angle2, radius2), RET 0x10.
// Appends one queued line at g_FortressAltitude (y = [0x00589a84],
// g_DefaultWeatherCamY_589a84): x = cos(angle - Pi/2) * rad + center[0],
// z = cos(angle) * rad + center[1] (the "sin" is spelled as cos(x - Pi/2)).
// cos args are rounded to FLOAT once (FSTP [ESP] at 00472bd8/00472c3d) after
// the extended-precision (angle - halfPi) subtraction; each result is FMUL'd
// by rad and FADD'd by center[0]/center[1] in extended, stored float (single
// rounding). Count re-reads at 00472be0/00472c12/00472c45/00472c81; INC +
// store at 00472c8e BEFORE the z2/color stores. Gate CMP EAX,0x100 JGE (signed)
// at 00472bb7: count >= 0x100 -> nothing.
// ===========================================================================
void __attribute__((fastcall)) Wireframe3D_AddPolarLineSegment(
    const float *center, uint8_t color, float angle1, float radius1, float angle2, float radius2)
{
    if (g_QueuedLineCount < 0x100) {                            // 00472bb0/00472bb7
        const uint32_t altBits = *(const uint32_t *)&g_DefaultWeatherCamY_589a84; // MOV ECX,[0x00589a84] 00472bf7/00472c4b (INTEGER read/store twice; BIT copy - the float name must not convert)
        const long double halfPi = (long double)kF_Pi_53c4f4
                                 * (long double)kF_Half_53c500; // FLD/FMUL, kept in ST0
        long double s1 = FastMath_Cos((float)((long double)angle1 - halfPi)); // 00472bd4 FSUBR [angle1], FSTP float, CALL 00472bdb
        int32_t idx = g_QueuedLineCount;                        // 00472be0 (after the call)
        g_QueuedLines[idx].x1 = (float)((long double)s1 * (long double)radius1
                                        + (long double)center[0]);  // FMUL radius1 00472be6, FADD [EDI] 00472bf3
        *(uint32_t *)&g_QueuedLines[idx].y1 = altBits;          // 00472c07 (integer MOV)
        long double c1 = FastMath_Cos(angle1);                  // PUSH angle1 00472c00, CALL 00472c0d
        idx = g_QueuedLineCount;                                // 00472c12
        g_QueuedLines[idx].z1 = (float)((long double)c1 * (long double)radius1
                                        + (long double)center[1]);  // FMUL 00472c17, FADD [EDI+4] 00472c20
        long double s2 = FastMath_Cos((float)((long double)angle2 - halfPi)); // 00472c2d-00472c40 (FSUBR [ESP+0x1c] = angle2)
        idx = g_QueuedLineCount;                                // 00472c45
        g_QueuedLines[idx].x2 = (float)((long double)s2 * (long double)radius2
                                        + (long double)center[0]);  // FMUL 00472c51, FADD 00472c5c
        *(uint32_t *)&g_QueuedLines[idx].y2 = altBits;          // 00472c6c (integer MOV of the 00472c4b read)
        long double c2 = FastMath_Cos(angle2);                  // PUSH 00472c78, CALL 00472c7c
        g_QueuedLineCount = idx + 1;                            // 00472c81/88/8e (INC)
        g_QueuedLines[idx].z2 = (float)((long double)c2 * (long double)radius2
                                        + (long double)center[1]);  // FMUL 00472c86, FADD 00472c8b
        g_QueuedLines[idx].color = color;                       // 00472c99 (BL = DL at 00472bbc)
    }
}
RE_REPLACE_SIG(0x00472bb0, Wireframe3D_AddPolarLineSegment, "src/game/wireframe3d.cpp", "a1743f5b00");

// ===========================================================================
// 0x00472ab0 (250 B): fastcall(ECX = center, DL = color,
// stack angle1, angle2, radius1, radius2), RET 0x10. Emits the two end spokes of the
// sector, then subdivides the arc: steps = ftol((angle1-angle2) / ext([0x53c4f4]
// * [0x53c528])) (00472ade-00472af9: FLD a1, FSUB a2, FLD Pi, FMUL 1/12, FDIVP,
// CALL 0x005283d0 __ftol), |steps| (NEG at 00472b01). steps == 0 -> single
// quad pair (00472b7d-00472b9e, pushes verified as (a1,r1,a2,r1) and
// (a1,r2,a2,r2)); else stepAngle = (angle2-angle1)/|steps| (FILD slot, FDIVP
// 00472b13/1d) and a do/while of |steps| iterations, each emitting
// (cur,radius1,next,radius1) + (cur,radius2,next,radius2) with cur advanced by one
// stepAngle (FADD ext + FSTP float at 00472b2d/3c). The `if (steps > 0)`
// guard (TEST/JLE 00472b1b/00472b27) is dead code here since steps != 0 and
// |steps| was stored; kept as in the original. The reply matched exactly.
// ===========================================================================
void __attribute__((fastcall)) Wireframe3D_AddPolarArcSector(
    const float *center, uint8_t color, float angle1, float angle2, float radius1, float radius2)
{
    // End spokes: 00472ac2-ac8 pushes (a4,a3,a1,a1) with ECX=center, DL=color
    // -> AddPolarLineSegment(angle1, radius1, angle1, radius2); 00472ad5-ad9 ->
    // (angle2, radius1, angle2, radius2). Direct C calls (same TU; the hook makes the
    // patched VA reach the same body).
    Wireframe3D_AddPolarLineSegment(center, color, angle1, radius1, angle1, radius2);
    Wireframe3D_AddPolarLineSegment(center, color, angle2, radius1, angle2, radius2);

    int32_t steps = (int32_t)(((long double)angle1 - (long double)angle2)
                              / ((long double)kF_Pi_53c4f4 * (long double)kF_1_12_53c528));
    if (steps < 0) {                                            // 00472aff JGE / 00472b01 NEG
        steps = -steps;
    }
    if (steps != 0) {                                           // 00472b07 TEST / 00472b09 JZ
        float stepAngle = (float)(((long double)angle2 - (long double)angle1) / (long double)steps);
        float curAngle = angle1;                                // slot ESP0+0x14 (00472b17/1f)
        if (steps > 0) {                                        // 00472b1b/00472b27 (dead: steps>0 here)
            int32_t rem = steps;                                // slot ESP0+0x20 (00472b29)
            do {
                float nextAngle = (float)((long double)curAngle + (long double)stepAngle);
                                                        // 00472b2d FADD ext, FSTP float 00472b3c
                Wireframe3D_AddPolarLineSegment(center, color, curAngle, radius1, nextAngle, radius1);   // 00472b49
                Wireframe3D_AddPolarLineSegment(center, color, curAngle, radius2, nextAngle, radius2);   // 00472b5e
                curAngle = nextAngle;                           // 00472b6c
                --rem;                                          // 00472b6b DEC / 00472b74 JNZ
            } while (rem != 0);
        }
    } else {
        // Degenerate arc (|angle1-angle2| < Pi/12): chord quad, 00472b81-00472b9e.
        Wireframe3D_AddPolarLineSegment(center, color, angle1, radius1, angle2, radius1);
        Wireframe3D_AddPolarLineSegment(center, color, angle1, radius2, angle2, radius2);
    }
}
RE_REPLACE_SIG(0x00472ab0, Wireframe3D_AddPolarArcSector, "src/game/wireframe3d.cpp", "8b44240453");

// ===========================================================================
// 0x00472cb0 (102 B): fastcall(ECX = pt1 float[2] (x,z), EDX = pt2 float[2],
// pushed byte color), RET 4. Plain horizontal (constant-y) line at
// g_DefaultWeatherCamY_589a84: x1=pt1[0], y1=alt, z1=pt1[1], x2=pt2[0],
// y2=alt (SAME single [0x00589a84] read reused, MOV EDI 00472cd3 -> store
// 00472cf0), z2=pt2[1], color; count = idx+1 (INC 00472ccc, store 00472d0b).
// Gate CMP ESI,0x100 JGE at 00472cb7. Reply matched exactly.
// ===========================================================================
void __attribute__((fastcall)) Wireframe3D_AddHorizontalLineSegment(
    const float *pt1, const float *pt2, uint8_t color)
{
    int32_t idx = g_QueuedLineCount;                            // 00472cb1
    if (idx < 0x100) {                                          // 00472cb7 JGE skips
        // Every move in the original is an INTEGER MOV (00472cc2-00472d05): the
        // altitude dword is read once (MOV EDI,[0x00589a84] 00472cd3) and stored
        // twice; float-to-float copies must stay integer so an input SNaN keeps
        // its bits (this build's flds/fstps would quiet it - caught by the
        // differential test).
        uint32_t *rec = (uint32_t *)&g_QueuedLines[idx];
        const uint32_t *a = (const uint32_t *)pt1;
        const uint32_t *b = (const uint32_t *)pt2;
        const uint32_t altBits = *(const uint32_t *)&g_DefaultWeatherCamY_589a84; // BIT copy of the float slot (MOV EDI,[0x00589a84])
        rec[0] = a[0];                                          // 00472cd: x1 = [ECX]
        rec[1] = altBits;                                       // 00472cd9: y1
        rec[2] = a[1];                                          // 00472ce2: z1 = [ECX+4]
        rec[3] = b[0];                                          // 00472cea: x2 = [EDX]
        rec[4] = altBits;                                       // 00472cf0: y2 (EDI copy)
        rec[5] = b[1];                                          // 00472cff: z2 = [EDX+4]
        g_QueuedLineCount = idx + 1;                            // 00472d0b (ESI was INC'd at 00472ccc)
        g_QueuedLines[idx].color = color;                       // 00472d05 (CL from [ESP+0xc] 00472cfb)
    }
}
RE_REPLACE_SIG(0x00472cb0, Wireframe3D_AddHorizontalLineSegment, "src/game/wireframe3d.cpp", "568b35743f");

// ===========================================================================
// 0x00472d20 (102 B): fastcall(ECX = pt1 float[3], EDX = pt2 float[3],
// pushed byte color), RET 4. Arbitrary 3D line into the queue; y comes from
// the records (no altitude forcing). count = idx+1 stored at 00472d6e
// (INC at 00472d3d), color byte last at 00472d7c (CL from [ESP+0x8] AFTER
// the POP EDX at 00472d53 - verified this session: ESP0-8+0x8+4 = the real
// pushed arg). Gate CMP ESI,0x100 JGE at 00472d27. Reply matched exactly.
// ===========================================================================
void __attribute__((fastcall)) Wireframe3D_Add3DLineSegment(
    const float *pt1, const float *pt2, uint8_t color)
{
    int32_t idx = g_QueuedLineCount;                            // 00472d21
    if (idx < 0x100) {                                          // 00472d27 JGE skips
        // INTEGER MOV copies again (00472d38-00472d7c, SNaN bits must survive -
        // see the AddHorizontalLineSegment note above).
        uint32_t *rec = (uint32_t *)&g_QueuedLines[idx];
        const uint32_t *a = (const uint32_t *)pt1;
        const uint32_t *b = (const uint32_t *)pt2;
        rec[0] = a[0];                                          // 00472d44: x1 = [ECX]
        rec[1] = a[1];                                          // 00472d4d: y1 = [ECX+4]
        rec[2] = a[2];                                          // 00472d54: z1 = [ECX+8]
        rec[3] = b[0];                                          // 00472d5f: x2 = [EDX]
        rec[4] = b[1];                                          // 00472d68: y2 = [EDX+4]
        rec[5] = b[2];                                          // 00472d75: z2 = [EDX+8]
        g_QueuedLineCount = idx + 1;                            // 00472d6e (ESI INC'd at 00472d3d)
        g_QueuedLines[idx].color = color;                       // 00472d7c (CL from [ESP+0x8])
    }
}
RE_REPLACE_SIG(0x00472d20, Wireframe3D_Add3DLineSegment, "src/game/wireframe3d.cpp", "568b35743f");

// ===========================================================================
// 0x00472d90 (232 B): cdecl, RET 0. Flushes the queue; count == 0 -> plain
// return (no store, 00472d98/00472d9a). g_DebugDraw ([0x00574a60], the
// software-render flag used by world.cpp:2712) != 0 -> per record project both
// endpoints with CMatrix4x4_ProjectPointToScreen (ECX = 0x005b7598 matrix,
// EDX = &x1 / &x2, PUSH out-slot + 0x005b71a8 viewport; RET 8 -> callee pops)
// and draw when BOTH scr z > 0 (00472df2/df JLE, strictly greater) through the
// 0x005b3fa8 slot with the software clip RECT immediate 0x005b3a80; count is
// re-read every iteration (00472e1f) and cleared at 00472e2d. Else (hardware)
// each record goes to CD3DLineBatcher_AddLine3D (thiscall ECX = [0x005b6d6c],
// PUSH color/pt2/pt1, RET 0xc, count re-read 00472e5b, clear 00472e69).
//
// DEVIATION (documented, RE_NOTES 406): at 00472e05..00472e19 the original
// pushes SIX dwords (last one the imm 0x005b3a80 clip, before it a color byte
// merged into a stale EDX) whose lower slots are re-loaded screen values -
// not exactly (x1,y1,...) - and the slot target pops all of them (no ADD ESP
// at 00472e1f). The slot targets (0x004743e0 8-bit / 0x004747a0 16-bit, from
// the init tables projectile.cpp:5053-5065) are NOT rebuilt yet. The call
// below uses the reply/house fastcall typedef (same form world.cpp:2673-2678
// uses for the H/V line slots): the exact pushed values must be re-audited
// when the Draw2D target chunk lands, and then this call and the typedef
// adjusted together. The hardware-path color PUSH also keeps the original
// quirk: EAX's high byte (the entry count snapshot, 00472d90/00472e47) stays
// above the color byte in the pushed dword.
// ===========================================================================
void __cdecl Wireframe3D_FlushQueuedLines(void)
{
    int32_t count = g_QueuedLineCount;                          // 00472d90
    if (count == 0) {                                           // 00472d98 TEST / JZ tail
        return;
    }
    if (g_DebugDraw != 0) {                                     // 00472da0 [0x00574a60]
        for (int32_t i = 0; i < g_QueuedLineCount; ++i) {       // count re-read 00472e1f/00472e28 JL
            int32_t sp1[3], sp2[3];
            CMatrix4x4_ProjectPointToScreen((const void *)g_ViewProjMatrix,
                                            (const void *)&g_QueuedLines[i].x1, sp1,
                                            (const void *)g_ViewportParams);      // 00472dd1
            CMatrix4x4_ProjectPointToScreen((const void *)g_ViewProjMatrix,
                                            (const void *)&g_QueuedLines[i].x2, sp2,
                                            (const void *)g_ViewportParams);      // 00472de7
            if (sp1[2] > 0 && sp2[2] > 0) {                   // 00472df2 / 00472dfa JLE
                g_pfnDrawZLine(sp1[0], sp1[1], sp1[2], sp2[0], sp2[1], sp2[2],
                               g_QueuedLines[i].color, (const void *)g_SoftwareRenderCtx);
                //                                   ^ PUSH 0x5b3a80 at 00472dff
            }
        }
    } else {
        for (int32_t i = 0; i < g_QueuedLineCount; ++i) {       // count re-read 00472e5b/64
            int32_t colorArg = (count & ~0xff) | g_QueuedLines[i].color;
            // 00472e47 MOV AL,[ESI+0xc] keeps EAX's high bits = the entry count
            CD3DLineBatcher_AddLine3D(g_pLineBatcher_5b6d6c,
                                      &g_QueuedLines[i].x1,     // LEA ECX,[ESI-0xc] 00472e4a
                                      &g_QueuedLines[i].x2,     // PUSH ESI 00472e4e
                                      colorArg);                // PUSH EAX 00472e4d
        }
        g_QueuedLineCount = 0;                                  // 00472e69
        return;                                                 // tail 00472e68-77
    }
    g_QueuedLineCount = 0;                                      // 00472e2d
}
RE_REPLACE_SIG(0x00472d90, Wireframe3D_FlushQueuedLines, "src/game/wireframe3d.cpp", "a1743f5b00");
