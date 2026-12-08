// Stratosphere rebuild - Milestone I44 (M061): explore / renderer matrices / terrain height.
// Chunk P061a (prepared by AI Studio, decomp/aistudio_chunks/prep_packets/P061a_prep.txt):
//   0x004d1ba0 ShadowRenderer_ComputeBoundaryRays  (self-tested st_explore_render.cpp since
//          2026-11-11, with the rebuilt callee 0x004d1c20; body verified against
//          decomp/strat_all.asm THIS session, 2026-11-02: thiscall ECX->EDI 004d1ba7,
//          angle float slot [ESP+0x10]=0, EBX=8 loop, radius = FLD [fort+0x1c18];
//          FADD ST,ST; FSTP float (004d1bb9-1bca), center +0x08/0c/10 zeroed pre-loop
//          (004d1bc1-c7), rays at +0x14 stride 0x0c, FCOS/FSIN on FLD [ESP+0x10] twice
//          (004d1bce-1bdd), FMUL by the float radius (004d1be1/1beb), FSTP v[0]/v[2],
//          v[1]=0 int store, CALL 0x004d1c20 with pushes ESI(004d1bd8), EDX(004d1bfb),
//          ESI(004d1bfc) = (v, fort, v) + ECX=EDI, angle FSUB [0x0053d2ac] (=-pi/4)
//          rounded back to the float slot (004d1c02-1c10), DEC EBX / JNZ 004d1c14,
//          plain RET: 004d1c20 must RET 0xc since the caller reads [ESP+0x10] again
//          at 004d1c02 with no ADD ESP.)
//   0x004d2320 Terrain_HeightAtXZ                  (self-tested st_explore_render.cpp;
//          grid global 0x005b7510 and the flag-2 skip in the 28-byte records at
//          0x0058b194 independently confirmed by camera.cpp:977-1016)
//   0x004d2410 Shadow_EnsureSharedMaterial          (self-tested)
//   0x004d2940 Mat4_RotateYCosSin                   (self-tested; layout already
//          asm-checked in mathtypes.h:32-34: thiscall RET 8, full 16-dword REP MOVSD
//          copy to a stack local before write-back)
//   0x004d2bd0 Vec3_Length                          (self-tested; returns the 80-bit
//          x87 result in ST0, RET 0xc)
// Chunk P061g (this session, 2026-11-02):
//   0x004d3ea0 Render_SetProjectionMatrixFromFrustum (NOT TESTABLE: needs the live D3D
//          device object at [0x005fd48c] and writes the game's projection matrix block at
//          0x00558dc8; body asm-checked). This hook REPLACES the 7-byte trampoline wrap
//          of the same VA that lived in game/resolution.cpp (label "resolution:
//          projection Hor+"): its Hor+ prelude is now the exported Res_ProjPrep in
//          resolution.cpp, called from the rebuilt body, and its ViewTrace post-call is
//          kept here. Do not add a second hook for 0x004d3ea0 anywhere.
//          (Never quote a hook macro call in a comment: check_hooks.py regex-scans the
//          raw text and counts it as a second registration at that VA -> overlap FAIL.)
// Chunk P061d (M061_reply_s1, 2026-11-02):
//   0x004d1c20 ClipRayToFortressPolygon    (self-tested st_explore_render.cpp; stdcall
//          (v_in, fort, v_out) RET 0xc - the ECX=ShadowRenderer that the 0x004d1ba0 caller
//          sets is NEVER used: 004d1c2b reloads fort from the 2nd stack slot [ESP+0x6c].
//          Body verified instruction-for-instruction against decomp/strat_all.asm
//          004d1c20..004d1f52 THIS session, incl. the x87 stack traces of D1/D2, the
//          DEN/NUM intersection and the extended-t vs float-tf X/Z asymmetry.)
//   0x004d1f60 ProjectShadowVerticesToTerrain (NOT TESTABLE: live D3D execute buffer +
//          terrain state; asm-checked, body below. The P061e prep was corrected in two
//          places against the asm: the vertex slot is (vtxBase-1)<<5 and the xform arg is
//          stack arg 2; do not "restore" the prep text.)
//   0x004d3f90 File_ResolveAssetPath (NOT TESTABLE: CFileManager 0x005eaec0 vtable +0x0c +
//          _access; asm-checked; every existing RE_FUNC macro of this VA in other TUs now
//          calls through the 5-byte jump into this body - keep the fastcall/RET 8 ABI.)
//   0x004d24d0 BuildExecuteBuffer, 0x004d2650 EmitShadowVertices, 0x004d2740
//          EmitShadowInstructions (chunk P061g, all NOT TESTABLE: live D3D device +
//          execute-buffer COM calls; bodies verified instruction-for-instruction against
//          decomp/strat_all.asm in the session that landed them).
// NOT ran in game. W11 (3D start) OPEN unchanged (owner-runtime).
#include <windows.h>
#include <d3d.h>
#include <string.h>
#include <stdint.h>
#include "../core/re.h"
#include "mathtypes.h" // g_Mat4AffineTmp (0x005be528), g_matIdentity_558e48 (0x00558e48)
#include "../data/globals.h"
#include "shared_structs.h" // H2 (session 185): CFogTableManager + CMaterialAssetRe - one definition each

#define FK_PackPoint RE_FUNC(int32_t (__attribute__((stdcall)) *)(float, float), 0x004e0150)

struct FortressObj;
struct ShadowRenderer;

// 0x004d1c20 ClipRayToFortressPolygon is rebuilt below (chunk P061d). The 0x004d1ba0 caller
// pushes 3 args (v, fort, v) and RET 0xc cleans them (caller reads its own [ESP+0x10] right
// after the CALL, decomp/strat_all.asm 004d1bfd/004d1c02); the ECX=EDI "this" the caller sets
// is irrelevant - the callee overwrites ECX from the stack at 004d1c2b before using it.


struct FortressObj {             // owner object (vtable at +0). Only the fields used here are named.
    void **vtbl;                 // +0x00
    uint8_t pad_04[0x1fc - 0x04];
    float pos_x_1fc;             // +0x1fc object x (0x004d1f60 shadow distance origin)
    float pos_z_200;             // +0x200 object z (0x004d1f60)
    uint8_t pad_204[8];
    float yaw_20c;               // +0x20c heading fed to FastMath_Cos (004d1f79 FLD [EAX+0x20c])
    uint8_t pad_210[0x294 - 0x210];
    float scale_0294;            // +0x294 shadow scale source (004d266f FLD [EAX+0x294])
    uint8_t pad_298[0x1c18 - 0x298];
    float radius_1c18;           // +0x1c18 (ray length = 2 * this; 004d1bb9 FLD [EAX+0x1c18])
    uint8_t pad_1c1c[0x3d98 - 0x1c1c];
    int32_t poly_count_3d98;     // +0x3d98 perimeter vertex count (004d1cb0/004d1eec MOV EAX,[ECX+0x3d98])
    float *poly_verts_3d9c;      // +0x3d9c perimeter vertices, 8 bytes each (x, z) (004d1c6c MOV EDX,[ECX+0x3d9c])
};
static_assert(offsetof(FortressObj, pos_x_1fc) == 0x1fc, "FortressObj::pos_x_1fc");
static_assert(offsetof(FortressObj, pos_z_200) == 0x200, "FortressObj::pos_z_200");
static_assert(offsetof(FortressObj, yaw_20c) == 0x20c, "FortressObj::yaw_20c");
static_assert(offsetof(FortressObj, scale_0294) == 0x294, "FortressObj::scale_0294");
static_assert(offsetof(FortressObj, radius_1c18) == 0x1c18, "FortressObj::radius_1c18");
static_assert(offsetof(FortressObj, poly_count_3d98) == 0x3d98, "FortressObj::poly_count_3d98");
static_assert(offsetof(FortressObj, poly_verts_3d9c) == 0x3d9c, "FortressObj::poly_verts_3d9c");

#include "shadow_renderer.h" // ShadowRenderer, one definition (work log 11.71)

struct TerrainSub {              // object+0x30 sub-object
    uint8_t unk_0000[0x154];
    int32_t idx_154;             // +0x154 index into g_TerrainFlagTab (stride 7)
};

struct TerrainObj {              // list entry of a grid cell
    void **vtbl;                 // +0x00; slot +0x14 = height query (thiscall x, z)
    uint8_t unk_04[0x2c];
    TerrainSub *sub_30;          // +0x30
};

struct TerrainCell {             // 12-byte sorted cell, binary searched by key
    int32_t key;                 // +0
    int32_t count;               // +4
    TerrainObj **objs;           // +8
};

struct TerrainGridHdr {          // global at 0x5b7510
    TerrainCell *cells;          // +0
    int32_t count;               // +4
};

// Forward declarations: the rebuilt callees used by the chunk P061d/P061e bodies, defined
// below in this file (their RE_REPLACE_SIG hooks patch the original VAs, so a direct call
// runs identical code on both sides of the differential test; session 220 precedent).
float __stdcall Terrain_HeightAtXZ(float x, float z);
void __attribute__((thiscall)) Mat4_RotateYCosSin(float *m, float cs, float sn);
void __attribute__((fastcall)) Mat4_MulAffine(const float *a, const float *b, float *out);
// Same text as the later definition in the Euler section (identical macro redefinition).
#define FastMath_Cos    RE_FUNC(float (__attribute__((stdcall)) *)(float), 0x004ada30)

// ---- chunk P061d helpers (prepared by AI Studio P061d_prep.txt, verified against the asm) ----

typedef int32_t (__attribute__((stdcall)) *Math_SignWithEpsilonFn)(float);
#define Math_SignWithEpsilon RE_FUNC(Math_SignWithEpsilonFn, 0x004929e0) // RET 4 (004d1dc4: no ADD ESP)

typedef float (__attribute__((fastcall)) *Math2D_PointEdgeSignedAreaFn)(const float *, const float *, const float *);
#define Math2D_PointEdgeSignedArea RE_FUNC(Math2D_PointEdgeSignedAreaFn, 0x004929b0) // ECX/EDX + 1 stack, RET 4

// One FSTP round-trip through a float slot, like every FSTP/FST+reload in this body.
static inline float RoundF32(long double x)
{
    volatile float f = (float)x;
    return f;
}

// The inline sign-with-epsilon tests at 004d1d1a..004d1d4a and 004d1d66..004d1d90
// (FCOM [0x0053d2b4] then FCOMP [0x0053d2b8], FNSTSW/TEST AH):
// -1 iff x < -eps or unordered, +1 iff x > +eps (ordered), else 0.
static inline int32_t SignEpsInline(long double x)
{
    if (!(x >= (long double)k_NegEps_53d2b4))
        return -1;
    if (x > (long double)k_PosEps_53d2b8)
        return 1;
    return 0;
}

// 3x3 table lookup TABLE[(s1+1)*3 + (s2+1)]; the asm folds the row index:
// 004d1d90..004d1d95 LEA/ADD -> [ECX*4 + 0x54a7d4], 004d1de8..004d1ded -> [ESI*4 + 0x54a7d0].
static inline int32_t ClipTab(int32_t s1, int32_t s2)
{
    return g_ClipTab_54a7d0[(s1 + 1) * 3 + (s2 + 1)];
}

// 0x004d1c20: stdcall(v_in, fort, v_out), RET 0xc. Clips the ray (0,0)->(vin.x, vin.z)
// (a float triple, stride 0x0c: .x at [EDI], .z at [EDI+8]) against the fortress perimeter
// polygon at fort+0x3d9c (count at +0x3d98), edge by edge; for each crossing it scores the
// hit coordinate along the dominant axis by inv = 1/(dominant component) and keeps the
// largest. On a hit writes v_out = (X, 0.0f, Z) and returns 1, else copies v_in through and
// returns 0. All x87 products stay in 80-bit registers; the noted FSTP slots round to float.
int32_t __attribute__((stdcall)) ClipRayToFortressPolygon(float *vin, FortressObj *fort, float *vout)
{
    // 004d1c27..004d1c2b: EDI = v_in, ECX(from stack) = fort. The four [0x28]/[0x2c]/[0x30]/
    // [0x38] frame slots all hold the 0.0f constant (004d1c4e..004d1c85 FLD/FSTP x4).
    const float c0 = k_ClipZero_53d2a8;
    const float *const verts = fort->poly_verts_3d9c; // EDX, saved at [ESP+0x20] (004d1c7a)
    const float px = vin[0];
    const float pz = vin[2];
    float best = 0.0f;                    // [ESP+0x10], integer-zero store at 004d1c2f
    float hit[3] = {0.0f, 0.0f, 0.0f};    // [ESP+0x58..0x60], only read when best > 0

    // 004d1c3f..004d1c8b: FCOMPP |z| vs |x|; the flag at [ESP+0x68] (arg1 slot) stays 1 iff
    // C0 set (|z| < |x| or unordered), else cleared to 0.
    const long double ax = __builtin_fabsl((long double)px);
    const long double az = __builtin_fabsl((long double)pz);
    const int32_t useX = !(az >= ax);
    // 004d1c93..004d1cac: FLD [0x0053d2b0] (=1.0f); FDIV [EDI] or FDIV [EDI+8]; FSTP float.
    const float inv = RoundF32((long double)k_ClipOne_53d2b0 / (long double)(useX ? px : pz));

    // 004d1cb0..004d1cb8: loop guard on poly_count_3d98 (re-read at the bottom each round).
    int32_t n = fort->poly_count_3d98;
    if (n > 0) {
        int32_t i = 1;                    // EBX
        const float *A = verts;           // EBP, +8 bytes per edge
        for (;;) {
            // 004d1cc5..004d1ccf: next index j = (i == n) ? 0 : i (wrap to close the ring).
            const int32_t j = (i == n) ? 0 : i;
            const float Ax = A[0];        // FSTP [0x40] at 004d1cec
            const float Ay = A[1];        // FSTP [0x48] at 004d1cf6
            const float Bx = verts[j * 2];      // FSTP [0x34] at 004d1cda
            const float By = verts[j * 2 + 1];  // FST  [0x3c] at 004d1cfa

            // 004d1d04..004d1d16: D1 = (0-By)*(Bx-Ax) - (0-Bx)*(By-Ay), extended precision.
            const long double ex = (long double)Bx - (long double)Ax;
            const long double ey = (long double)By - (long double)Ay;
            const long double D1 = ((long double)c0 - (long double)By) * ex
                                 - ((long double)c0 - (long double)Bx) * ey;
            const int32_t s1 = SignEpsInline(D1);
            // 004d1d4a..004d1d62: D2 = ex*(pz-By) - (px-Bx)*ey.
            const long double D2 = ex * ((long double)pz - (long double)By)
                                 - ((long double)px - (long double)Bx) * ey;
            const int32_t s2 = SignEpsInline(D2);

            int32_t sel = 0; // ESI
            if (ClipTab(s1, s2) != 0) {
                // 004d1da0..004d1dc4: E = (Ay-pz)*(px-0) - (pz-0)*(Ax-px) in x87, FSTPed to a
                // float slot before the CALL 0x004929e0 (PUSH placeholder + FSTP [ESP]).
                const long double E = ((long double)Ay - (long double)pz) * ((long double)px - (long double)c0)
                                    - ((long double)pz - (long double)c0) * ((long double)Ax - (long double)px);
                const int32_t s3 = Math_SignWithEpsilon(RoundF32(E));
                // 004d1dcb..004d1dd5: CALL 0x004929b0: ECX = &[Bx,0,By] ([0x34..0x3c]),
                // EDX = &[0,0,0] ([0x28..0x30]), PUSH EDI = v_in; FSTP [ESP] rounds the
                // float result before the second Math_SignWithEpsilon (004d1dda/004d1dde).
                float origin[3] = {c0, c0, c0};
                float bvec[3]   = {Bx, c0, By};
                const int32_t s4 = Math_SignWithEpsilon(Math2D_PointEdgeSignedArea(bvec, origin, vin));
                sel = ClipTab(s3, s4);
            }
            if (sel != 0) {
                // 004d1e00..004d1e6f: line intersection parameter t = NUM/DEN with
                // DEN = px*ey - pz*exf, NUM = Ax*ey - Ay*exf. exf is the FLOAT-rounded edge
                // dx: 004d1e2f FSTP [0x14], re-read as m32 by the two FMULs at 004d1e4d/004d1e57
                // (so px*ey and Ax*ey use the extended ey register, but the ex factor is the
                // rounded float). dxf/dzf are float copies of the ray components (004d1e43/1e49
                // FST), only used by the final products below.
                const float exf = RoundF32(ex);
                const float dxf = RoundF32((long double)px - (long double)c0); // [ESP+0x18]
                const float dzf = RoundF32((long double)pz - (long double)c0); // [ESP+0x1c]
                const long double DEN = (long double)px * ey - (long double)pz * (long double)exf;
                const long double NUM = (long double)Ax * ey - (long double)Ay * (long double)exf;
                const long double t = NUM / DEN;                 // 004d1e6f FDIVP, stays extended
                const float tf = RoundF32(t);                    // 004d1e75 FST [0x14]
                // 004d1e79..004d1e9b: X = float(t * dxf + 0) uses the UNROUNDED register t
                // (FLD [0x14] reloads it only to swap; the FMUL [0x18] runs on the register).
                const float X = RoundF32(t * (long double)dxf + (long double)c0);
                // 004d1e89..004d1e9f: Z = float(tf * dzf + 0) uses the FLOAT-rounded tf.
                const float Z = RoundF32((long double)tf * (long double)dzf + (long double)c0);
                // 004d1ea5..004d1eb5: score = (useX ? [0x4c]=X : [0x54]=Z) * [0x24]=inv.
                const long double score = (useX ? (long double)X : (long double)Z) * (long double)inv;
                // 004d1eb9..004d1ec2: FCOM [best]; TEST AH,0x41 (C0|C3) -> keep only if score
                // > best strictly (equal/less/unordered all skip). best = FSTP float (004d1ecc).
                if (score > (long double)best) {
                    best = RoundF32(score);
                    hit[0] = X;              // [0x58] <- [0x4c]
                    hit[1] = c0;             // [0x5c] <- [0x50] (raw 0.0f, FSTP at 004d1e85)
                    hit[2] = Z;              // [0x60] <- [0x54]
                }
            }
            // 004d1ee4..004d1ef7: EBX++, EBP += 8, poly_count RE-READ from the object,
            // continue while (i-1) < n.
            i++;
            A += 2;
            n = fort->poly_count_3d98;
            if (!((i - 1) < n))
                break;
        }
    }
    // 004d1efd..004d1f32: FCOMP [0.0f]; TEST AH,0x41; store hit -> v_out and return 1 only
    // when best > 0.0f strictly (NaN skips via C3).
    if (best > c0) {
        vout[0] = hit[0];
        vout[1] = hit[1];
        vout[2] = hit[2];
        return 1;
    }
    // 004d1f35..004d1f49: raw dword copy vin -> vout, one load before its store (safe on
    // the vout == vin aliasing the 0x004d1ba0 caller creates).
    const uint32_t w0 = ((const uint32_t *)vin)[0];
    const uint32_t w1 = ((const uint32_t *)vin)[1];
    const uint32_t w2 = ((const uint32_t *)vin)[2];
    ((uint32_t *)vout)[0] = w0;
    ((uint32_t *)vout)[1] = w1;
    ((uint32_t *)vout)[2] = w2;
    return 0;
}
RE_REPLACE_SIG(0x004d1c20, ClipRayToFortressPolygon, "explore_render", "83ec545355");

// ---- chunk P061e helpers (M061_reply_s1, prepared by AI Studio P061e_prep.txt) ----
// Shadow-pass globals, all seen as m32 operands in the 0x004d1f60 asm (THIS session:
// decomp/strat_all.asm lines 271456..271726).

typedef void (__attribute__((fastcall)) *Mat4_MultiplyFn)(float *out, const float *a, const float *b);
#define Mat4_Multiply RE_FUNC(Mat4_MultiplyFn, 0x00427560) // Ghidra __fastcall; RET 4 (004d20e6/2234: no ADD ESP)

typedef int32_t (__attribute__((stdcall)) *ExecBuf_LockFn)(void *self, D3DEXECUTEBUFFERDESC *desc);
typedef void (__attribute__((stdcall)) *ExecBuf_UnlockFn)(void *self); // result ignored (004d22f8 hardcodes 1)

// 0x004d1f60: thiscall(ECX = ShadowRenderer self) + 7 stack args, RET 0x1c at both exits
// (004d2307 / 0x004d230a+0x004d2318). NOT TESTABLE: needs a live D3D execute buffer
// (vtable +0x10 = Lock, +0x14 = Unlock, "this" pushed last) and Terrain_HeightAtXZ.
// Body verified instruction-for-instruction against decomp/strat_all.asm THIS session; the
// two prep deviations FIXED during that check: (a) the vertex output base is
// (uint8_t*)desc.lpData + ((vtxBase - 1) << 5), not (vtxBase << 5) - the loop inits
// EBP = (arg7 << 5) + lpData + 8 (004d2123..0x004d213b) and stores x,y,z at EBP-0x28/-0x24/-0x20
// (004d22dc..0x004d22e2) with EBP += 0x20 per round; (b) the stack-arg order is
// (execBuf, xform, p0, p1[unread], py, pz, vtxBase) - xform is arg2 (004d2239 MOV EDX,[ESP+0x148]
// = entry [ESP+0x148]), p1 is the never-read dword, not xform.
// The ftol at 004d201a is the original CRT 0x005283d0 (the same __ftol analyzed in session
// 217: FSTCW / OR AH,0xC / FLDCW / FISTP QWORD / FLDCW, EAX = LOW QWORD DWORD, no overflow
// fixup). A plain C (int) cast differs for q >= 2^31, so reproduce it with inline asm.
// NOTE (session 230, I45 P062b): do NOT pass q with a "t"/"u" 387-register input - GCC
// pushes the value itself AND emits an FSTP after the asm (its model is that the asm
// leaves inputs on the stack). The asm here pops (fistpll), so "t" would double-pop:
// harmless at one isolated call, but inside a loop it drains the x87 stack and every
// later FST/FSTP stores register junk (the 0x004d4e70 fog-table self-test failed with
// fogEnd = 0xFFC00000, an underflow default QNaN). The FLD is therefore inside the asm
// (same convention as fastkey.cpp:62-70).
static inline int32_t ftol_orig(long double q)
{
    unsigned short oldcw, newcw;
    int64_t i;
    __asm__ __volatile__(
        "fldt %[q]\n\t"            // the value to convert (ST0), net effect: one pop
        "fnstcw %[old]\n\t"
        "movzwl %[old], %%eax\n\t"
        "orl $0x0c00, %%eax\n\t"   // RC = 11b: round toward zero (the original's OR AH,0xC)
        "movw %%ax, %[neu]\n\t"
        "fldcw %[neu]\n\t"
        "fistpll %[i]\n\t"         // FISTP qword: stores AND pops (the original FSTP QWORD)
        "fldcw %[old]"
        : [old] "=m"(oldcw), [neu] "=m"(newcw), [i] "=m"(i)
        : [q] "m"(q)
        : "eax");
    return (int32_t)i; // low dword == the original's EAX
}

// Stack args (entry ESP_0, thiscall ECX=self; the two FastMath_Cos calls RET 4, so from
// 0x004d1fad on ESP = ESP_0 - 0x13c - frame):
//   [ESP_0+0x04] execBuf (Lock vt+0x10 @004d20eb, Unlock vt+0x14 @004d22eb PUSH EAX)
//   [ESP_0+0x08] pDev: pushed at caller 0x004d1b64, NEVER read in the body (audit G0052)
//   [ESP_0+0x0c] xform: FLD/MOV [ESP+0x148] at 0x004d2239 (pointer to caller local)
//   [ESP_0+0x10] px float: FLD [ESP+0x14c] at 0x004d1fb5
//   [ESP_0+0x14] py float: FLD [ESP+0x150] at 0x004d1fcf / FMUL [0x004d1fe8]
//   [ESP_0+0x18] pz float: FLD [ESP+0x154] at 0x004d1fc2
//   [ESP_0+0x1c] vtxBase: MOV [ESP+0x158] at 0x004d2123 (caller PUSH 0x0 @004d1b44)
int32_t __attribute__((thiscall)) ProjectShadowVerticesToTerrain(
        ShadowRenderer *self, void *execBuf, void *pDev,
        const float *xform, float px, float py, float pz, uint32_t vtxBase)
{
    (void)pDev; // [ESP_0+0x08]: no stack read resolves to this slot (asm scan this session)
    FortressObj *const fort = self->fort;

    // 004d1f66..0x004d1fa8 (x87 trace verified THIS session):
    //   FLD [0x0053d288]; FLD [fort+0x20c]; FSUB [0x0053d2bc] -> fa (extended); FXCH;
    //   FMUL [0x0053d294] (prod*K1 on the other register); FXCH; FSTP [0x14] -> fa_f FLOAT;
    //   FSUBR [0x14] -> fa_f - prod; FSTP [ESP] -> float arg; CALL 0x004ada30 -> cos1;
    //   MOV ECX,[0x10] = fa_f bits; FSTP [0x14] -> cos1_f FLOAT; PUSH ECX; CALL 0x004ada30
    //   -> cos2 (ST0 lives through the distance block; popped by the FSTP [0x10] at 004d1ffd).
    // Mat4_RotateYCosSin gets (004d208a ECX=[0x10]=cos2_f, 004d2080 EDX=[0x14]=cos1_f pushed
    // last = arg1): cs = cos1 = cos(fa_f - prod), sn = cos2 = cos(fa_f) - the sin term is the
    // cosine of (yaw + ~pi/2), which is why no separate FastMath_Sin exists here.
    // volatile: 004d1f8f FSTP [0x14] + 004d1f93 FSUBR [0x14] subtract from the ROUNDED fa.
    // A plain float local stayed 80-bit in g++ (fsubr %st(1) on the unrounded value), so
    // cos1's argument came out one ulp off and FastMath_Cos picked the neighbour table
    // entry (139d-fix-3: single:0:1 frame 766, yaw 0x402f95e9: 1998 arg 0x402f95e8).
    volatile float fa = (float)((long double)fort->yaw_20c - (long double)k_Shift_53d2bc); // 004d1f8f FSTP
    const long double prod = (long double)k_Shift_53d288 * (long double)k_Shift_53d294;
    const float cos1 = FastMath_Cos((float)((long double)fa - prod)); // 004d1f97 FSTP float arg
    const float cos2 = FastMath_Cos(fa);                              // 004d1fa7 PUSH fa_f

    // 004d1fb5..0x004d2003: stack [cos2]; FLD [0x14c]; FSUB [fort+0x1fc] -> A = px - pos_x;
    // FLD [0x154]; FSUB [fort+0x200] -> B = pz - pos_z; FLD [0x150] -> C = py (float arg);
    // FXCH ST2 -> [A,B,C,cos2]; FST [0x10] (A_f); FMUL [0x10] (A*A_f = A2); FXCH;
    // FSTP [0x10] (B_f); FXCH; FMUL [0x150] (C*C_f = C2); FLD [0x10]; FMUL [0x10]
    // (B_f*B_f = B2); FXCH -> [C2,B2,A2,cos2]; FADDP ST(2),ST(0) adds ST0=C2 INTO the
    // ST2 slot holding A2 -> [B2,(A2+C2),cos2]; FXCH ST2; FSTP [0x10] (cos2_f, popped);
    // FXCH; FADDP -> d2 = (A2 + C2) + B2 (raw asm re-read H3 session 189 at 271481..
    // 271499; the earlier "(A2+B2)+C2" reading was wrong). All in 80-bit except the noted
    // float (FST/FSTP) operand copies.
    const long double A = (long double)px - (long double)fort->pos_x_1fc;
    const long double B = (long double)pz - (long double)fort->pos_z_200;
    volatile float Af = (float)A;                     // 004d1fd8 FST [0x10] (volatile: g++ kept A)
    const long double A2 = A * (long double)Af;       // FMUL [0x10]: the slot re-read as m32
    volatile float Bf = (float)B;                     // FSTP [0x10]
    const long double B2 = (long double)Bf * (long double)Bf;
    const long double C2 = (long double)py * (long double)py; // both factors = the FLOAT arg
    const long double d2 = (A2 + C2) + B2;            // 004d1ff9: A2+C2 first, then +B2

    const int32_t mode = *(const int32_t *)g_FogTableManager_5be600; // 004d1faf MOV EDI,[0x5be600]: CONTENTS of the fog object's first dword (was local g_ShadowMode; g_FogTableManager_5be600 is the object ADDRESS, so the contents view casts it)
    if (mode == 1)
        return 0; // 004d2005/004d2008: mode 1 drops d2 and returns 0 (004d230a)

    // 004d200e..0x004d2036: idx = ftol((d2 - [0x005be62c]) * [0x005be630]) clamped to 0..0x5f.
    long double q = (d2 - (long double)g_ShadowDistBase) * (long double)g_ShadowDistScale;
    int32_t idx = ftol_orig(q);
    if (idx < 0) idx = 0;
    if (idx > 0x5f) idx = 0x5f;
    int32_t ramp = (int32_t)(g_ShadowRamp[idx] & 0xff);

    // 004d203b..0x004d205c: gate per mode; mode 2 can invert; other modes use 0 -> never skip.
    int32_t gate;
    if (mode == 2)
        gate = (g_ShadowInvert != 0) ? (0xff - ramp) : ramp;
    else
        gate = 0;
    if (gate >= 0x40)
        return 0; // 004d2059/205c JGE -> 0x004d230c

    // 004d2062..0x004d20e6: m1 = RotY unit block * Translate(fort pos_x, 0, fort pos_z):
    // unit copy from 0x00566b28 (REP MOVSD 16), Mat4_RotateYCosSin(m1, cos1, cos2)
    // (004d2097 CALL 0x004d2940, thiscall RET 8), m2 = unit + raw pos_x at m2[12], m2[13] = 0,
    // raw pos_z at m2[14], Mat4_Multiply(m1, m1, m2).
    uint32_t oxBits, ozBits;
    memcpy(&oxBits, &fort->pos_x_1fc, 4);
    memcpy(&ozBits, &fort->pos_z_200, 4);

    float m1[16], m2[16], m3[16], m4[16];
    memcpy(m1, g_UnitMatrix_566b28, 64);
    Mat4_RotateYCosSin(m1, cos1, cos2);
    memcpy(m2, g_UnitMatrix_566b28, 64);
    memcpy(&m2[12], &oxBits, 4);
    m2[13] = 0.0f; // integer 0 store 004d20db (same bit pattern)
    memcpy(&m2[14], &ozBits, 4);
    Mat4_Multiply(m1, m1, m2);

    // 004d20eb..0x004d211d: Lock the execute buffer (this pushed last), desc dwSize 0x14,
    // other 4 dwords zeroed; a nonzero result returns 0 (004d211b TEST / JNZ 0x004d230c).
    D3DEXECUTEBUFFERDESC desc;
    memset(&desc, 0, sizeof(desc));
    desc.dwSize = 0x14;
    void **vt = *(void ***)execBuf;
    if (((ExecBuf_LockFn)vt[4])(execBuf, &desc) != 0)
        return 0;

    // 004d2123..0x004d22e5: 9 vertices (center at this+0x08, then the 8 rays at +0x14, 0x0c
    // stride) transformed by m1 -> world x/z -> Terrain height -> lift, then m3 = m1 *
    // Translate(0, lift, 0), m4 = m3 * xform, vertex * m4 stored at
    // lpData + (vtxBase << 5) + 0x20*i: EBP = lpData + (vtxBase<<5) + 8 (004d2123..3b), and
    // ADD EBP,0x20 (004d2289) runs BEFORE the FSTP [EBP-0x28..] stores at every iteration,
    // so iteration 0 writes at base + 8 + 0x20 - 0x28 = base (audit G0052 #2, no -1 shift).
    uint8_t *dst = (uint8_t *)desc.lpData + ((uint32_t)vtxBase << 5);
    const float *v = (const float *)&self->center[0];
    for (uint32_t cnt = 9; cnt != 0; --cnt, v += 3, dst += 0x20) {
        const float vx = v[0], vy = v[1], vz = v[2];

        // 004d2141..0x004d21c2: wx/wz rows of m1 (row-major [0,4,8,12] / [2,6,10,14]), all
        // products extended, each FSTPed to float before the height query.
        const long double wzE = (((long double)m1[2] * (long double)vx + (long double)m1[6] * (long double)vy)
                                + (long double)m1[10] * (long double)vz) + (long double)m1[14];
        const long double wxE = (((long double)m1[0] * (long double)vx + (long double)m1[4] * (long double)vy)
                                + (long double)m1[8] * (long double)vz) + (long double)m1[12];
        volatile float wz = (float)wzE;
        volatile float wx = (float)wxE;
        const float h = Terrain_HeightAtXZ(wx, wz);

        // 004d21c3..0x004d21e7: lift = h + (h * scale - adj); if lift >= max, lift = max.
        long double lift = (long double)h + ((long double)h * (long double)g_ShadowHScale - (long double)k_LiftAdj_53d2a0);
        const long double hMax = (long double)g_ShadowHMax;
        if (lift >= hMax)
            lift = hMax;

        // 004d21e8..0x004d2234: m3 = m1; m2' = unit; m2'[12] = m2'[14] = 0.0f float stores of
        // [0x0053d2a8], m2'[13] = float(lift); m3 = m3 * m2'.
        memcpy(m3, m1, 64);
        memcpy(m2, g_UnitMatrix_566b28, 64);
        m2[12] = (float)0.0; // 004d220e FSTP float from [0x0053d2a8]
        m2[13] = (float)lift;
        m2[14] = (float)0.0;
        Mat4_Multiply(m3, m3, m2);
        // 004d2239..0x004d224c: m4 = m3 * xform (0x004d2e10 fastcall RET 4, direct call).
        Mat4_MulAffine(m3, xform, m4);

        // 004d2251..0x004d22e2: final vertex = v * m4 (rows of m4; x,y extended single-round
        // stores; z = FSTPed to [0x24] then re-FLDed (004d22ca/004d22d2) -> rounded once more).
        const long double X3 = (((long double)m4[0] * (long double)vx + (long double)m4[4] * (long double)vy)
                               + (long double)m4[8] * (long double)vz) + (long double)m4[12];
        const long double Y3 = (((long double)m4[1] * (long double)vx + (long double)m4[5] * (long double)vy)
                               + (long double)m4[9] * (long double)vz) + (long double)m4[13];
        const long double Z3 = (((long double)m4[2] * (long double)vx + (long double)m4[6] * (long double)vy)
                               + (long double)m4[10] * (long double)vz) + (long double)m4[14];
        float *o = (float *)dst;
        o[0] = (float)X3;
        o[1] = (float)Y3;
        o[2] = (float)(float)Z3; // double round-trip via float mirrors FSTP [0x24] + FLD
    }

    // 004d22eb..0x004d2307: Unlock (vt[5], result ignored) and return 1.
    void **vt2 = *(void ***)execBuf;
    ((ExecBuf_UnlockFn)vt2[5])(execBuf);
    return 1;
}
RE_REPLACE_SIG(0x004d1f60, ProjectShadowVerticesToTerrain, "explore_render", "81ec2c0100");

// ---- chunk P061f (M061_reply_s1): 0x004d3f90 File_ResolveAssetPath ----
// NOT TESTABLE: virtual call on the live CFileManager singleton g_pFileManager_5eaec0
// (vtable +0x0c, thiscall ECX=manager + 1 stack arg, RET 4: PUSH + CALL [EDX+0xc] with no
// ADD ESP at 004d3fba/004d407c) and the CRT file checks. Structure verified against
// decomp/strat_all.asm 004d3f90..0x004d43bd THIS session (prologue, both list-count loops,
// the splitpath/makepath/access call sites and the vtable hits) + the Ghidra decompile
// (its own comment flags the fastcall model as unreliable; the repo macros
// dialogs.cpp:101 / tacmap.cpp:105 / msound.h:454 all agree on the ABI).

typedef int (__attribute__((thiscall)) *FileManager_IsPathInArchiveFn)(void *self, const char *path);

static inline int Archive_IsPathInArchive(const char *path)
{
    // 004d3fb1/0x004d4069: MOV ECX,[0x005eaec0]; PUSH path; CALL [[ECX]+0x0c]; nonzero = exists
    void *mgr = g_pFileManager_5eaec0;
    return (*(FileManager_IsPathInArchiveFn *)((char *)(*(void **)mgr) + 0x0c))(mgr, path);
}

typedef void (__cdecl *CRT_splitpathFn)(const char *path, char *drive, char *dir, char *fname, char *ext);
typedef void (__cdecl *CRT_makepathFn)(char *path, const char *drive, const char *dir, const char *fname, const char *ext);
typedef int (__cdecl *CRT_accessFn)(const char *path, int mode);
#define CRT_splitpath crt_splitpath  // M124i bridge (was RE_FUNC at 0x00528f70)  // // image_dispatch.cpp:43 same cdecl layout
#define CRT_makepath crt_makepath  // M124i bridge (was RE_FUNC at 0x005290f0)  // // cdecl (out,drive,dir,fname,ext), 004d4064 ADD ESP,0x14
#define CRT_access crt_access  // M124i bridge (was RE_FUNC at 0x00529190)  // // vfs.cpp:1176; mode 4 = readable

// Count a NULL-terminated string-pointer list the way the asm do/while loops do
// (004d3fd7..0x004d3fef for dirs in EBX, 004d3ff0..0x004d400f for exts in EBP).
static inline int CountNullTermList(const char *const *list)
{
    int n = 0;
    if (list[0] != NULL) {
        do {
            ++n;
        } while (list[n] != NULL);
    }
    return n;
}

// 0x004d3f90: __fastcall(ECX = out, EDX = name) + stack (dirs, exts), RET 8.
// Clears out, then searches the archive (CFileManager vtbl +0x0c) for: name as-is, then
// drive+dir[i]+fname+ext for every search dir, then drive+dir+fname+ext[e] for every
// alternative extension (re-searching every dir with that extension after each miss); if
// nothing was found, repeats the whole ladder against the real filesystem with _access
// (mode 4 = readable), and finally copies the original name.
void __attribute__((fastcall)) File_ResolveAssetPath(char *out, const char *name,
                                                     const char *const *dirs, const char *const *exts)
{
    out[0] = '\0'; // 004d3fa8
    if (name == NULL) { // 004d3f9e TEST EDI; JZ 0x004d4374
        return;
    }

    // 004d3fb1..0x004d3fd2: direct archive hit on the name itself (the SCASB/NOT/SUB +
    // dword/byte copy at 004d418f = CRT strcpy semantics).
    if (Archive_IsPathInArchive(name)) {
        strcpy(out, name);
    } else {
        // 004d3fd7..0x004d4011: count dirs (EBX) and exts (EBP).
        const int dirCount = CountNullTermList(dirs);
        const int extCount = CountNullTermList(exts);

        // 004d4013: _splitpath(name, drive, dir, fname, ext) - the 1998 slot layout,
        // frame slots re-derived from decomp/strat_all.asm THIS session: B = ESP right after
        // `SUB ESP,0x3e0` (004d3f90; the 4 PUSHes that follow mean the locals read at [ESP+0x10],
        // confirmed by 004d3fd7 `MOV EAX,[ESP+0x3f4]` = the dirs stack arg at B+0x3e4). The
        // _splitpath pushes 004d401e/26/2f/30/31 (cdecl, `ADD ESP,0x14` at 004d4037) hand out
        // drive [ESP+0x28] (ESP=B-0x18) = B+0x10, dir [ESP+0x2c4] (ESP=B-0x14) = B+0x2b0,
        // fname [ESP+0x80] = B+0x70 and ext [ESP+0x30] = B+0x20; the _makepath pushes
        // 004d4054/5a/62/63 write the candidate at [ESP+0x1cc] (ESP=B-0x1c) = B+0x1b0, which
        // 004d4072 `LEA EAX,[ESP+0x1c0]` feeds to the archive probe. Gaps = the 1998 buffer
        // extent: drive 0x10..0x20 = 16, ext 0x20..0x70 = 80, fname 0x70..0x1b0 = 0x140 = 320,
        // cand 0x1b0..0x2b0 = 0x100 = 256, dir 0x2b0..0x3e0 (frame end) = 0x130 = 304. The C++
        // arrays are now AT LEAST those sizes (they were fname[64], cand[248], dir[256],
        // drive[8]): crt_splitpath of a name with a >64-char filename ran past fname into other
        // live locals, where the original spilled only inside its own frame. ext stays 256 -
        // bigger than the original 80-byte slot, so safer, with no in-bounds behaviour change.
        char drive[16], dir[304], fname[320], ext[256], cand[256];
        CRT_splitpath(name, drive, dir, fname, ext);

        // 004d403a..0x004d408f: every search dir with the ORIGINAL extension (004d4047
        // makepath(cand, drive, dirs[i], fname, ext); hit -> copy cand, skip the ext ladder).
        int found = 0;
        for (int i = 0; i < dirCount; ++i) {
            CRT_makepath(cand, drive, dirs[i], fname, ext);
            if (Archive_IsPathInArchive(cand)) {
                strcpy(out, cand);
                found = 1;
                break;
            }
        }

        // 004d4096..0x004d4199: then every alternative extension: first with the ORIGINAL
        // dir, and after a miss through every search dir; any hit copies and leaves both loops.
        if (!found) {
            for (int e = 0; e < extCount; ++e) {
                CRT_makepath(cand, drive, dir, fname, exts[e]);
                if (Archive_IsPathInArchive(cand)) {
                    strcpy(out, cand);
                    break;
                }
                int hitDir = 0;
                for (int i = 0; i < dirCount; ++i) {
                    CRT_makepath(cand, drive, dirs[i], fname, exts[e]);
                    if (Archive_IsPathInArchive(cand)) {
                        strcpy(out, cand);
                        hitDir = 1;
                        break;
                    }
                }
                if (hitDir)
                    break;
            }
        }
    }

    // 004d419b: anything found in the archive? done.
    if (out[0] != '\0')
        return;

    // 004d41a8..0x004d41e0: the same ladder against the real filesystem, starting with a
    // direct _access(name, 4) on the original name.
    if (CRT_access(name, 4) == 0) {
        strcpy(out, name);
        return;
    }

    // 004d41e3..0x004d421e: recount both lists; 004d421f: _splitpath again into a SECOND
    // set of frame slots, re-derived from the asm THIS session: the pushes at
    // 004d4227/2f/38/39/3a give drive [ESP+0x30] = B+0x20 (8 bytes before ext), ext
    // [ESP+0x38] = B+0x28 (8 before fname), fname [ESP+0x40] = B+0x30 (0x30..0xb0 = 128),
    // dir [ESP+0x35c] (ESP=B-0x14) = B+0x348 (0x348..0x3e0 = 152), and 004d4261
    // `LEA ECX,[ESP+0xcc]` (ESP=B-0x1c) puts the candidate at B+0xb0 - probed by 004d4272
    // `LEA EDX,[ESP+0xc0]` - with 0xb0..0x348 = 0x298 = 664 bytes. cand was 256 (< 664): a
    // candidate path longer than 255 chars ran past the C++ array. dir/fname/ext keep their
    // larger C++ sizes (160/152/240 against the original 152/128/8 slots): never smaller than
    // the 1998 slot, so no in-bounds behaviour change, and shrinking ext to the original 8
    // bytes would only turn the original's in-frame spill into undefined C++.
    const int dirCount = CountNullTermList(dirs);
    const int extCount = CountNullTermList(exts);
    char drive[8], dir[160], fname[152], ext[240], cand[664];
    CRT_splitpath(name, drive, dir, fname, ext);

    // 004d4243..0x004d4294: every search dir with the original extension.
    for (int i = 0; i < dirCount; ++i) {
        CRT_makepath(cand, drive, dirs[i], fname, ext);
        if (CRT_access(cand, 4) == 0) {
            strcpy(out, cand); // 004d438a..0x004d43bd dword+byte copy
            return;
        }
    }

    // 004d429b..0x004d434b: alternative extensions with the original dir, then every dir.
    for (int e = 0; e < extCount; ++e) {
        CRT_makepath(cand, drive, dir, fname, exts[e]);
        if (CRT_access(cand, 4) == 0) {
            strcpy(out, cand); // 004d4381..0x004d4388 -> 0x004d4355
            return;
        }
        for (int i = 0; i < dirCount; ++i) {
            CRT_makepath(cand, drive, dirs[i], fname, exts[e]);
            if (CRT_access(cand, 4) == 0) {
                strcpy(out, cand); // 004d438a..0x004d43bd
                return;
            }
        }
    }

    // 004d4351..0x004d437e: nothing found -> the original name through unchanged.
    strcpy(out, name);
}
RE_REPLACE_SIG(0x004d3f90, File_ResolveAssetPath, "explore_render", "81ece00300");

// 0x004d1ba0: thiscall(ECX=this), plain RET. Casts 8 rays at 45 degree steps from the origin, each clipped by
// ClipRayToFortressPolygon (0x004d1c20, rebuilt above in this file since chunk P061d). Center (0,0,0) is written.
void __attribute__((thiscall)) ShadowRenderer_ComputeBoundaryRays(ShadowRenderer *self)
{
    // 0x004d1ba0..0x004d1bca
    FortressObj *fort = self->fort;
    float angle = 0.0f;
    // Every float slot below goes through RoundF32 (volatile store): with the plain (float)
    // casts GCC kept the 80-bit product in the register and the inlined callee read THAT as
    // px/pz instead of the rounded m32 the original reloads from [ESI]/[ESI+8] (review 2.3).
    const float radius = RoundF32((long double)fort->radius_1c18 + (long double)fort->radius_1c18);
    self->center[0] = 0;
    self->center[1] = 0;
    self->center[2] = 0;
    float *v = &self->rays[0][0];
    for (int i = 8; i != 0; --i) {
        // 0x004d1bce..0x004d1bf6: x87 FCOS/FSIN on float angle; products in 80-bit, stored as float.
        long double c, sn;
        __asm__ volatile("fcos" : "=t"(c) : "0"((long double)angle));
        __asm__ volatile("fsin" : "=t"(sn) : "0"((long double)angle));
        v[0] = RoundF32(c * (long double)radius);
        v[1] = 0.0f;
        v[2] = RoundF32(sn * (long double)radius);
        // 0x004d1bd8..0x004d1bfd: PUSH ESI; MOV ECX,EDI; ... PUSH EDX([EDI]); PUSH ESI; CALL 0x004d1c20
        // (ECX is dead in the callee; 3 stack args == direct stdcall call)
        ClipRayToFortressPolygon(v, self->fort, v);
        // 0x004d1c02..0x004d1c14
        angle = RoundF32((long double)angle - (long double)k_f_53d2ac);
        v += 3;
    }
}
RE_REPLACE_SIG(0x004d1ba0, ShadowRenderer_ComputeBoundaryRays, "explore_render", "83ec0c5355");

// 0x004d2320: stdcall(x, z), RET 8, returns float in ST0. Looks up the terrain cell for the packed (x,z) key by
// binary search, then returns the max height over its objects (vtable slot +0x14), skipping flagged ones.
float __stdcall Terrain_HeightAtXZ(float x, float z)
{
    // 0x004d2320..0x004d2355
    int32_t key = FK_PackPoint(x, z);
    TerrainGridHdr *grid = (TerrainGridHdr *)g_TerrainGrid;  // D11 s160: globals.h body is CDynArray* now
    TerrainCell *cells = grid ? grid->cells : NULL;
    int32_t ncell = grid ? grid->count : 0;
    int32_t lo = 0;
    int32_t hi = ncell - 1;
    TerrainCell *hit = NULL;
    if (hi >= 0) {
        // 0x004d2357..0x004d2376, 0x004d2400..0x004d2406
        for (;;) {
            int32_t mid = (lo + hi) >> 1;
            int32_t k = cells[mid].key;
            if (k == key) {
                hit = &cells[mid];
                break;
            }
            if (k >= key)
                hi = mid - 1;
            else
                lo = mid + 1;
            if (hi < lo)
                break;
        }
    }
    // 0x004d237a..0x004d238c, 0x004d23f3..0x004d23fd: missing cell / null objs -> the
    // float at 0x0053d2a8 (004d23f3 FLD dword [0x0053d2a8]), NOT 0.0f.
    if (!hit || !hit->objs)
        return k_ClipZero_53d2a8;
    // 0x004d238e..0x004d23f0
    float best = 0.0f;
    int32_t n = hit->count;
    for (int32_t i = 0; i < n; i++) {
        TerrainObj *obj = hit->objs[i];
        TerrainSub *sub = obj->sub_30;
        if (sub && g_TerrainFlagTab[sub->idx_154 * 7] == 2)   // int32 view of the 0x0058b194 table (globals.h; struct view is g_aWorldObjectDef_58b194)
            continue;
        typedef float(__attribute__((thiscall)) * HeightFn)(void *, float, float);
        float h = ((HeightFn)obj->vtbl[5])(obj, x, z);
        if (h > best)
            best = h;
    }
    return best;
}
RE_REPLACE_SIG(0x004d2320, Terrain_HeightAtXZ, "explore_render", "8b44240453");

// 0x004d2410: stdcall(d3d, dev), RET 8. Creates the shared black shadow material once (vtable slot +0x18 = create,
// +0x10 = set material, +0x18 on the material = handle). Returns 1 if it exists or was created, 0 on create failure.
int32_t __stdcall Shadow_EnsureSharedMaterial(void *d3d, void *dev)
{
    // 0x004d2410..0x004d243e
    if (g_ShadowMaterial != NULL)
        return 1;
    void **vt = *(void ***)d3d;
    typedef int32_t(__stdcall * Fn3)(void *, void *, void *);
    typedef int32_t(__stdcall * Fn2)(void *, void *);
    if (((Fn3)vt[6])(d3d, ((void *)(uintptr_t)&g_ShadowMaterial), NULL) != 0)
        return 0;
    // 0x004d243f..0x004d24ca
    D3DMATERIAL mat;
    memset(&mat, 0, sizeof(mat));
    mat.dwSize = 0x50;
    mat.diffuse.a = 0.5f;   // [ESP+0x14]
    mat.ambient.a = 0.5f;   // [ESP+0x24]
    mat.power = 1.0f;       // [ESP+0x48]
    mat.dwRampSize = 1;     // [ESP+0x50]
    void *m = g_ShadowMaterial;
    ((Fn2)(*(void ***)m)[4])(m, &mat);
    m = g_ShadowMaterial;
    ((Fn3)(*(void ***)m)[6])(m, dev, ((void *)(uintptr_t)&g_ShadowMatHandle));
    return 1;
}
RE_REPLACE_SIG(0x004d2410, Shadow_EnsureSharedMaterial, "explore_render", "a1f8e45b00");

// ---- chunk P061g (prepared by AI Studio P061g_prep.txt; verified instruction-for-instruction
// against decomp/strat_all.asm 004d24d0..0x004d293d this session; sigs are the first 5 bytes
// of the Ghidra image bytes read this session). ----
// k_LiftAdj_53d2a0 (0x0053d2a0 = -2.0f, bytes 00 00 00 c0 read this session) is the numerator;
// the two result stores are g_ShadowHScale (0x005be4e8) and g_ShadowHMax (0x005be4ec) above.

static inline void PutU8(void *p, size_t off, uint8_t v)  { *(uint8_t  *)((uint8_t *)(p) + off) = v; }
static inline void PutU16(void *p, size_t off, uint16_t v){ *(uint16_t *)((uint8_t *)(p) + off) = v; }
static inline void PutU32(void *p, size_t off, uint32_t v){ *(uint32_t *)((uint8_t *)(p) + off) = v; }

// Forward declarations of the two emitters below (BuildExecuteBuffer calls both; the
// original 0x004d24d0 body CALLs their VAs directly, 004d25a1 / 004d25d2).
int32_t __attribute__((thiscall)) EmitShadowVertices(ShadowRenderer *self, void *dev, void *vbuf, uint32_t *outBytes);
int32_t __stdcall EmitShadowInstructions(void *d3d, void *dev, void *out, uint32_t *outBytes, uint32_t vertexBase);

// 0x004d24d0: thiscall(ECX = ShadowRenderer self, d3d, dev), RET 0x8 at all four exits
// (004d2556/2574/25ae/263e + the MOV EAX,1 at 004d2638). NOT TESTABLE (live device).
// Rebuilds this->exec_buf: Release(vt[2]) the old one, CreateExecuteBuffer(dev vt[6],
// desc{0x14, D3DDEB_BUFSIZE, 0, (0x1e4/0x1d4)+4, 0}), Lock(vt[4]) it, zero the whole
// buffer (REP STOSD + STOSB, 004d258d/2594), emit vertices then instructions at
// buf+vertexBytes, append the D3DOP_EXIT header (opcode 0x0b + 3 zero bytes),
// Unlock(vt[5], ignored) and SetExecuteData(vt[6]) with the 48-byte data block
// (dwSize 0x30, vertexCount 9, instruction offset/length). Returns 1, or 0 on a
// Create/Lock/vertices failure.
int32_t __attribute__((thiscall)) BuildExecuteBuffer(ShadowRenderer *self, void *d3d, void *dev)
{
    // 004d24d3..0x004d24f1: Release the old buffer (PUSH EAX; CALL [ECX+8] = vt[2]) and clear it.
    if (self->exec_buf != NULL) {
        void **vt0 = *(void ***)self->exec_buf;
        ((int32_t(__stdcall *)(void *))vt0[2])(self->exec_buf);
        self->exec_buf = NULL;
    }

    // 004d24f2..0x004d2522: 0x1e4 iff BOTH flags nonzero, else 0x1d4; LEA EDI,[EAX+4].
    uint32_t bufSize = (g_ShadowColorFlag != 0 && g_ShadowAlphaFlag != 0) ? 0x1e8u : 0x1d8u;

    // 004d250e..0x004d2548: D3DEXECUTEBUFFERDESC on the frame, then 004d2535-38 push
    // (0, &self->exec_buf, &desc, dev) so CreateExecuteBuffer is dev vt index 6 (+0x18).
    D3DEXECUTEBUFFERDESC desc;
    desc.dwSize = 0x14;
    desc.dwFlags = 1;            // D3DDEB_BUFSIZE (004d253d)
    desc.dwCaps = 0;
    desc.dwBufferSize = bufSize; // [ESP+0x38] post-push = desc + 0x28
    desc.lpData = NULL;
    void **vtD = *(void ***)dev;
    typedef int32_t(__stdcall *CreateExecBufFn)(void *, D3DEXECUTEBUFFERDESC *, void **, void *);
    if (((CreateExecBufFn)vtD[6])(dev, &desc, &self->exec_buf, NULL) != 0)
        return 0; // 004d2550: return 0

    // 004d255c..0x004d256a: Lock (exec_buf vt index 4, +0x10) fills desc.lpData.
    void *eb = self->exec_buf;
    if (((ExecBuf_LockFn)(*(void ***)eb)[4])(eb, &desc) != 0)
        return 0; // 004d256e

    // 004d257a..0x004d2595: zero bufSize bytes (REP STOSD bufSize/4, REP STOSB bufSize&3).
    uint8_t *buf = (uint8_t *)desc.lpData;
    memset(buf, 0, bufSize);

    // 004d2596..0x004d25a8: EmitShadowVertices(this, dev, buf, &size); 0 -> return 0.
    // (PUSH EAX=&size; PUSH ESI=buf; PUSH EBX=dev + ECX=this; callee RET 0xc.)
    uint32_t size = 0; // [ESP+0x10]; the callee writes it before the caller ever reads it
    if (EmitShadowVertices(self, dev, buf, &size) == 0)
        return 0; // 004d25aa

    // 004d25b4..0x004d25d6: EmitShadowInstructions(d3d, dev, buf+size, &size, 0); the
    // original ignores the return and reuses the SAME [ESP+0x10] slot, so on failure it
    // keeps the vertex byte count - replicated by passing &size again.
    uint8_t *ins = buf + size;
    EmitShadowInstructions(d3d, dev, ins, &size, 0);
    uint8_t *end = ins + size; // ins[size]=0x0b at 004d25db uses the pre-ADD ESI (ins+size)

    // 004d25d7..0x004d25e5: D3DOP_EXIT header: opcode 0x0b, bSize 0, bCount 0 (4 bytes).
    PutU8(end, 0, 0x0b);
    PutU8(end, 1, 0);
    PutU16(end, 2, 0);

    // 004d25eb..0x004d25f3: Unlock (vt[5]); result never tested.
    eb = self->exec_buf;
    ((ExecBuf_UnlockFn)(*(void ***)eb)[5])(eb);

    // 004d25f7..0x004d2629: 12 zero dwords at [ESP+0x30] (REP STOSD ECX=0xc), then
    // +0 = 0x30, +8 = 9, +0xc = ins-buf, +0x10 = (end-ins)+4. The MinGW D3DEXECUTEDATA is
    // only 0x24, so write the raw block: d3dtypes.h:1209 field order makes +8 =
    // dwVertexCount, +0xc = dwInstructionOffset, +0x10 = dwInstructionLength.
    uint32_t data[12];
    memset(data, 0, sizeof(data));
    data[0] = 0x30;
    data[2] = 9;
    data[3] = (uint32_t)(ins - buf);
    data[4] = (uint32_t)(end - ins) + 4;

    // 004d262d..0x004d2632: SetExecuteData (vt index 6, +0x18); result ignored, return 1.
    eb = self->exec_buf;
    typedef int32_t(__stdcall *SetExecDataFn)(void *, void *);
    ((SetExecDataFn)(*(void ***)eb)[6])(eb, data);
    return 1;
}
RE_REPLACE_SIG(0x004d24d0, BuildExecuteBuffer, "explore_render", "83ec508b41");

// 0x004d2650: thiscall(ECX = ShadowRenderer self, dev, vbuf, outBytes), RET 0xc at both
// exits (004d26ce / 0x004d2733). NOT TESTABLE (live device). One-shot init of the shadow
// scale globals (= g_ShadowHScale/g_ShadowHMax: den = fort->[0x294] - 1.5f, inv = -2.0f/den),
// one-shot CreateMatrix (dev vt[15], +0x3c) + SetMatrix (vt[16], +0x40) of the unit matrix
// 0x00566b28, then ShadowRenderer_ComputeBoundaryRays (004d26d3 CALL 0x004d1ba0) and 9
// D3DLVERTEX records (32 B: x,y,z copied bit-for-bit from this+8 dword triples, rhw/color..
// zeroed, color 0xffffffff or 0x60000000 per g_ShadowColorFlag). *outBytes = 9*32 = 0x120
// on success; 0 on a Create/SetMatrix failure (that global stays 0, retried next frame).
int32_t __attribute__((thiscall)) EmitShadowVertices(ShadowRenderer *self, void *dev, void *vbuf, uint32_t *outBytes)
{
    // 004d2667..0x004d2691: FLD [0x53d2a0]; FLD [fort+0x294]; FSUB [0x53d29c]; flag=1;
    // FSTP [0x5be4ec]; FDIV [0x5be4ec] (the stored float); FSTP [0x5be4e8].
    if (g_ShadowScaleInit == 0) {
        // The FDIV operand must be the ROUNDED float from the FSTP. A plain reread of
        // g_ShadowHMax gets folded by -O2 into `fsts 0x5be4ec` + `fdivrs 0x53d2a0` over
        // the live unrounded ST(0) (objdump of build\dinput.dll, H3 session 189); the
        // volatile local forces the one rounding at the store and the reload.
        volatile float den = (float)((long double)self->fort->scale_0294 - (long double)k_ScaleSub_53d29c);
        g_ShadowScaleInit = 1;                         // 004d267d: BEFORE the two stores
        g_ShadowHMax = den;                            // 004d2685 store (same rounded value)
        g_ShadowHScale = (float)((long double)k_LiftAdj_53d2a0 / (long double)den); // 004d268b..0x004d2691
    }

    // 004d2697..0x004d26d0: one-shot matrix handle + upload of the unit matrix 0x566b28.
    if (g_ShadowMatrixHandle == 0) {
        void **vtD = *(void ***)dev;
        typedef int32_t(__stdcall *CreateMatrixFn)(void *, uint32_t *);
        if (((CreateMatrixFn)vtD[15])(dev, &g_ShadowMatrixHandle) != 0)
            return 0; // 004d26c8
        // SetMatrix re-reads [0x5be4e0] (PUSH EAX at 004d26bf) - g_ShadowMatrixHandle.
        typedef int32_t(__stdcall *SetMatrixFn)(void *, uint32_t, void *);
        if (((SetMatrixFn)vtD[16])(dev, g_ShadowMatrixHandle, (void *)(uintptr_t)g_UnitMatrix_566b28) != 0)
            return 0; // 004d26c8
    }

    // 004d26d1..0x004d26d7: rebuild the 9 shadow points (center + 8 clipped rays).
    // Called through the original address 0x004d1ba0, not the C function: the hook
    // is on the default-disable list (src/core/default_disabled.h, review 2.3), so
    // the game runs the original until the rebuilt body passes its self-test.
    RE_FUNC(void (__attribute__((thiscall)) *)(ShadowRenderer *), 0x004d1ba0)(self);

    // 004d26d8..0x004d271d: 9 vertices. EDX = this+0xc with the first source read at
    // [EDX-4] (004d26f0) = this+8: the center triple then the 8 ray triples, raw dwords.
    const uint32_t *src = (const uint32_t *)&self->center[0];
    uint32_t *dst = (uint32_t *)vbuf;
    for (int i = 9; i != 0; --i) {
        memset(dst, 0, 8 * sizeof(uint32_t)); // 004d26e5..0x004d26ee REP STOSD 8
        dst[0] = src[0];
        dst[1] = src[1];
        dst[2] = src[2];
        dst[4] = (g_ShadowColorFlag == 0) ? 0xffffffffu : 0x60000000u; // +0x10 D3DLVERTEX.color
        dst += 8;
        src += 3;
    }

    // 004d271e..0x004d2733: *outBytes = dst - vbuf; return 1.
    *outBytes = (uint32_t)((uint8_t *)dst - (uint8_t *)vbuf);
    return 1;
}
RE_REPLACE_SIG(0x004d2650, EmitShadowVertices, "explore_render", "a1e4e45b00");

// 0x004d2740: stdcall(d3d, dev, out, outBytes, vertexBase), RET 0x14 at both exits
// (004d275d / 0x004d293b). ECX=this is pushed in by BuildExecuteBuffer (004d25cc reloads it
// from the saved slot) but the body NEVER reads ECX (004d2760 overwrites it) - plain
// stdcall is correct. NOT TESTABLE (needs the shared material + live render-state stream).
// Writes the execute-buffer instruction stream: STATERENDER setup (alpha-blend pair set iff
// both shadow flags, else stipple), STATELIGHT material = g_ShadowMatHandle, TEXTUREHANDLE
// = 0, STATETRANSFORM WORLD = g_ShadowMatrixHandle, PROCESSVERTICES (TRANSFORM, start =
// dest = vertexBase, count 9), 8 edge-enabled TRIANGLEs around vertex 0 (the i == 0 ray
// wraps to vertexBase + 8), then the matching state restore. *outBytes = bytes written
// (the D3DOP_EXIT header is the caller's); 0 without touching outBytes if the material fails.
// Render-state ids: 0x13 SRCBLEND (5=SRCALPHA/2=ONE), 0x14 DESTBLEND (6=INVSRCALPHA/1=ZERO),
// 0x15 TEXTUREMAPBLEND, 0x1b ALPHABLENDENABLE, 0x21 STIPPLEDALPHA, 0x0f ALPHATESTENABLE,
// 1 TEXTUREHANDLE / WORLD transform; 0x700 = D3DTRIFLAG_EDGEENABLETRIANGLE.
int32_t __stdcall EmitShadowInstructions(void *d3d, void *dev, void *out, uint32_t *outBytes, uint32_t vertexBase)
{
    // 004d2740..0x004d275d: ensure the shared material (004d2753 CALL 0x004d2410, the
    // args forwarded in the same (d3d, dev) order); failure -> RET 0x14, outBytes untouched.
    if (Shadow_EnsureSharedMaterial(d3d, dev) == 0)
        return 0;

    uint8_t *p = (uint8_t *)out;
    const uint16_t vb = (uint16_t)vertexBase; // the asm stores only DX (the low word) everywhere

    // 004d2760..0x004d27fd: D3DOP_STATERENDER header + 4 or 3 state pairs (bSize 8).
    // The pair pointer (ESI) advances +8 PER PAIR (ADD ESI,EBX at 004d279c/27ab/27bc/27e7/
    // 27f2/27fd, audit G0053 #1): the common tail at 004d27fa stores the LAST pair's value
    // at the current [ESI+4], then advances again.
    if (g_ShadowColorFlag != 0 && g_ShadowAlphaFlag != 0) {
        PutU8(p, 0, 8); PutU8(p, 1, 8); PutU16(p, 2, 4);
        p += 4;
        PutU32(p, 0, 0x13); PutU32(p, 4, 5);                               // SRCBLEND = SRCALPHA
        p += 8;                                                           // 004d279c
        PutU32(p, 0, 0x14); PutU32(p, 4, 6);                               // DESTBLEND = INVSRCALPHA
        p += 8;                                                           // 004d27ab
        PutU32(p, 0, 0x15); PutU32(p, 4, (uint32_t)g_ModulateBlendMode_5fe214);     // TEXTUREMAPBLEND 004d27b3/27b9
        p += 8;                                                           // 004d27bc
        PutU32(p, 0, 0x1b);                                               // ALPHABLENDENABLE id (004d27be)
    } else {
        PutU8(p, 0, 8); PutU8(p, 1, 8); PutU16(p, 2, 3);
        p += 4;
        PutU32(p, 0, 0x21); PutU32(p, 4, 1); p += 8; // STIPPLEDALPHA on, EDI=1 (004d27de/27e4/27e7)
        PutU32(p, 0, 0x1b); PutU32(p, 4, 1); p += 8; // ALPHABLENDENABLE on, EDI=1 (004d27e9/27ef/27f2)
        PutU32(p, 0, 0x0f);                          // ALPHATESTENABLE id (004d27f4)
    }
    PutU32(p, 4, 1); // 004d27fa: value 1 (EDI) of the LAST pair (0x1b / 0x0f), at the advanced p
    p += 8;          // 004d27fd -> p = out + 0x24 (if) / 0x1c (else)

    // 004d27ff..0x004d2817: D3DOP_STATELIGHT: D3DLIGHTSTATE_MATERIAL (1) = g_ShadowMatHandle.
    PutU8(p, 0, 7); PutU8(p, 1, 8); PutU16(p, 2, 1);
    p += 4;
    PutU32(p, 0, 1);
    PutU32(p, 4, (uint32_t)g_ShadowMatHandle);
    p += 8;

    // 004d2819..0x004d282e: D3DOP_STATERENDER: TEXTUREHANDLE = 0 (EAX is 0 from 004d2766).
    PutU8(p, 0, 8); PutU8(p, 1, 8); PutU16(p, 2, 1);
    p += 4;
    PutU32(p, 0, 1);
    PutU32(p, 4, 0);
    p += 8;

    // 004d2830..0x004d2848: D3DOP_STATETRANSFORM: WORLD (1) = g_ShadowMatrixHandle.
    PutU8(p, 0, 6); PutU8(p, 1, 8); PutU16(p, 2, 1);
    p += 4;
    PutU32(p, 0, 1);
    PutU32(p, 4, (uint32_t)g_ShadowMatrixHandle);
    p += 8;

    // 004d284a..0x004d286c: D3DOP_PROCESSVERTICES (bSize 0x10): TRANSFORM (1),
    // start = dest = vertexBase, count 9, +0xc = 0 (EAX).
    PutU8(p, 0, 9); PutU8(p, 1, 0x10); PutU16(p, 2, 1);
    p += 4;
    PutU32(p, 0, 1);
    PutU16(p, 4, vb);
    PutU16(p, 6, vb);
    PutU32(p, 8, 9);
    PutU32(p, 0xc, 0);
    p += 0x10;

    // 004d286f..0x004d28a8: D3DOP_TRIANGLE, 8 records of (v1, v2, v3, flags) 8 bytes each.
    // v1 = vertexBase; v2 = i + vertexBase + 1; v3 = vertexBase + 8 for i == 0 (wrap,
    // 004d288d), else i + vertexBase (004d2896); flag 0x700.
    PutU8(p, 0, 3); PutU8(p, 1, 8); PutU16(p, 2, 8);
    for (int i = 0; i < 8; i++) {
        PutU16(p, (size_t)i * 8 + 4, vb);
        PutU16(p, (size_t)i * 8 + 6, (uint16_t)(i + vertexBase + 1));
        if (i == 0)
            PutU16(p, 8, (uint16_t)(vertexBase + 8));
        else
            PutU16(p, (size_t)i * 8 + 8, (uint16_t)(i + vertexBase));
        PutU16(p, (size_t)i * 8 + 0xa, 0x700);
    }

    // 004d28aa..0x004d292f: restore, at triangle-start + 0x44 (LEA ECX,[ESI+0x44]); the
    // flags are read AGAIN at 004d28aa/004d28b7. ECX advances +8 per pair here as well
    // (004d28d6/28e5/28f0/2911/291c/292f, audit G0053 #2); the tail at 004d2928 stores the
    // EAX=0 value of the LAST pair at the advanced [ECX+4].
    uint8_t *q = p + 0x44;
    if (g_ShadowColorFlag != 0 && g_ShadowAlphaFlag != 0) {
        PutU8(q, 0, 8); PutU8(q, 1, 8); PutU16(q, 2, 4);
        q += 4;
        PutU32(q, 0, 0x15); PutU32(q, 4, 1); q += 8; // TEXTUREMAPBLEND = 1 (EDI, 004d28cd/28d3)
        PutU32(q, 0, 0x13); PutU32(q, 4, 2); q += 8; // SRCBLEND = ONE (004d28d8/28de)
        PutU32(q, 0, 0x14); PutU32(q, 4, 1); q += 8; // DESTBLEND = ZERO (EDI, 004d28e7/28ed)
        PutU32(q, 0, 0x1b);                          // ALPHABLENDENABLE id (004d28f2)
    } else {
        PutU8(q, 0, 8); PutU8(q, 1, 8); PutU16(q, 2, 3);
        q += 4;
        PutU32(q, 0, 0x21); PutU32(q, 4, 0); q += 8; // STIPPLEDALPHA off, EAX=0 (004d2908/290e)
        PutU32(q, 0, 0x1b); PutU32(q, 4, 0); q += 8; // ALPHABLENDENABLE off (004d2913/2919)
        PutU32(q, 0, 0x0f);                          // ALPHATESTENABLE off (004d291e)
    }
    PutU32(q, 4, 0); // 004d2928: value 0 (EAX) of the LAST pair (0x1b / 0x0f)
    q += 8;          // 004d292f

    // 004d2924..0x004d293b: *outBytes = q - out; return 1.
    *outBytes = (uint32_t)(q - (uint8_t *)out);
    return 1;
}
RE_REPLACE_SIG(0x004d2740, EmitShadowInstructions, "explore_render", "8b4424088b");

// 0x004d2940: thiscall(ECX=m, cos, sin), RET 8. Post-multiplies the 4x4 matrix by a Y rotation (cos, sin).
void __attribute__((thiscall)) Mat4_RotateYCosSin(float *m, float cs, float sn)
{
    // 0x004d2940..0x004d2952: SUB ESP,0x40 + REP MOVSD copies the whole 16-float matrix
    // to a stack local first (mathtypes.h:32); writes back at +0x00..0x38 only.
    float l[16];
    for (int i = 0; i < 16; i++)
        l[i] = m[i];
    // 0x004d2954..0x004d2a22: x87 FMUL dword / FSUBP / FADDP in 80-bit precision, then FSTP dword.
    long double c = (long double)cs;
    long double s = (long double)sn;
    m[0]  = (float)((long double)l[0]  * c - (long double)l[2]  * s);
    m[4]  = (float)((long double)l[4]  * c - (long double)l[6]  * s);
    m[8]  = (float)((long double)l[8]  * c - (long double)l[10] * s);
    m[12] = (float)((long double)l[12] * c - (long double)l[14] * s);
    m[2]  = (float)((long double)l[0]  * s + (long double)l[2]  * c);
    m[6]  = (float)((long double)l[4]  * s + (long double)l[6]  * c);
    m[10] = (float)((long double)l[8]  * s + (long double)l[10] * c);
    m[14] = (float)((long double)l[12] * s + (long double)l[14] * c);
}
RE_REPLACE_SIG(0x004d2940, Mat4_RotateYCosSin, "explore_render", "83ec408bc1");

// 0x004d2bd0: stdcall(x, y, z), RET 0xc. Returns sqrt(x*x + y*y + z*z) in ST0 (80-bit x87, no FSTP rounding).
long double __stdcall Vec3_Length(float x, float y, float z)
{
    // 0x004d2bd0..0x004d2bf6
    long double xx = (long double)x * (long double)x;
    long double yy = (long double)y * (long double)y;
    long double zz = (long double)z * (long double)z;
    return __builtin_sqrtl((xx + yy) + zz);
}
RE_REPLACE_SIG(0x004d2bd0, Vec3_Length, "explore_render", "d9442408d9");

// ============================================================================
// Chunk P061b / P061c (M061, prepared by AI Studio: P061b_prep.txt, P061c_prep.txt).
// The 4x4 affine matrix products, the two Euler-angle -> matrix builders, and the
// string duplicate. Each Mat4_* term is evaluated in long double and rounded only
// at the store, matching the original x87 FMUL/FADD/FADDP sequence; the constant
// terms come from the original float globals 0x0053d2d4 (+0.0f) and 0x0053d2d8
// (+1.0f). Mat4_MulAffineSafe 0x004d2c00's semantics (scratch block 0x005be528,
// affine shortcut) are already documented asm-checked in mathtypes.h:39-52.
// ============================================================================

// Rotation-scratch globals written by the Euler_* helpers (M061 reply addresses).
// sin(a) is obtained as cos(a - [0x0053d2c0]*[0x0053d2cc]) (004d3095 FLD dword
// [0x0053d2c0]; 004d309b FMUL dword [0x0053d2cc]; see the AI audit of this chunk).
#define FastMath_Cos    RE_FUNC(float (__attribute__((stdcall)) *)(float), 0x004ada30)
#define Mem_Alloc crt_operator_new  // M124i bridge (was RE_FUNC at 0x00523420)  // // game heap (fortfile.cpp:73)

// 0x004d2c00: fastcall(ECX=a, EDX=b, stack=out), RET 4. Alias-safe 4x4 affine product:
// the 16 results go to the scratch block 0x005be528 first, then REP MOVSD to `out`.
void __attribute__((fastcall)) Mat4_MulAffineSafe(const float *a, const float *b, float *out)
{
    float *t = g_Mat4AffineTmp;

    // Every sum below is ((P1 + P2) + P3) in the order the original adds its three products
    // (taken from the FXCH / FADDP chains with tools/scripts/x87expr.py). The order matters when
    // the x87 runs at 24-bit precision, where every FMUL and FADD rounds (review work log 11.44).
    t[0] = (float)((((long double)a[1] * (long double)b[4]) +
        ((long double)b[8] * (long double)a[2])) +
        ((long double)a[0] * (long double)b[0]));  // 004d2c27
    t[1] = (float)((((long double)a[0] * (long double)b[1]) +
        ((long double)b[9] * (long double)a[2])) +
        ((long double)b[5] * (long double)a[1]));  // 004d2c50
    t[3] = k_f_53d2d4;  // 004d2c71
    t[2] = (float)((((long double)a[0] * (long double)b[2]) +
        ((long double)a[1] * (long double)b[6])) +
        ((long double)a[2] * (long double)b[10]));  // 004d2c7b
    t[4] = (float)((((long double)b[0] * (long double)a[4]) +
        ((long double)b[8] * (long double)a[6])) +
        ((long double)b[4] * (long double)a[5]));  // 004d2c9e
    t[5] = (float)((((long double)b[5] * (long double)a[5]) +
        ((long double)b[9] * (long double)a[6])) +
        ((long double)b[1] * (long double)a[4]));  // 004d2cc2
    t[7] = k_f_53d2d4;  // 004d2ce4
    t[6] = (float)((((long double)a[4] * (long double)b[2]) +
        ((long double)a[6] * (long double)b[10])) +
        ((long double)a[5] * (long double)b[6]));  // 004d2cfc
    t[8] = (float)((((long double)b[0] * (long double)a[8]) +
        ((long double)a[10] * (long double)b[8])) +
        ((long double)a[9] * (long double)b[4]));  // 004d2d1f
    t[9] = (float)((((long double)a[10] * (long double)b[9]) +
        ((long double)a[9] * (long double)b[5])) +
        ((long double)a[8] * (long double)b[1]));  // 004d2d4f
    t[11] = k_f_53d2d4;  // 004d2d71
    t[10] = (float)((((long double)a[8] * (long double)b[2]) +
        ((long double)a[9] * (long double)b[6])) +
        ((long double)a[10] * (long double)b[10]));  // 004d2d7b
    t[12] = (float)(((((long double)b[0] * (long double)a[12]) +
        ((long double)a[14] * (long double)b[8])) +
        ((long double)a[13] * (long double)b[4])) +
        (long double)b[12]);  // 004d2da1
    t[13] = (float)(((((long double)a[13] * (long double)b[5]) +
        ((long double)a[12] * (long double)b[1])) +
        ((long double)a[14] * (long double)b[9])) +
        (long double)b[13]);  // 004d2dc8
    t[15] = k_f_53d2d8;  // 004d2df1
    t[14] = (float)(((((long double)a[12] * (long double)b[2]) +
        ((long double)a[13] * (long double)b[6])) +
        ((long double)a[14] * (long double)b[10])) +
        (long double)b[14]);  // 004d2df7

    // 0x004d2dfd: REP MOVSD, 16 dwords
    memcpy(out, t, 16 * sizeof(float));
}
RE_REPLACE_SIG(0x004d2c00, Mat4_MulAffineSafe, "explore_render", "538bd95657");

// 0x004d2e10: fastcall(ECX=a, EDX=b, stack=out), RET 4. Direct product; falls back to
// Mat4_MulAffineSafe (0x004d2c00) when `out` aliases a or b (0x004d2e10..1e CMP,
// 0x004d2fd0..d6 second check).
void __attribute__((fastcall)) Mat4_MulAffine(const float *a, const float *b, float *out)
{
    if (out == a || out == b) {
        Mat4_MulAffineSafe(a, b, out);
        return;
    }

    // Sums in the original order, see Mat4_MulAffineSafe above. The four constant cells are
    // raw dword stores (MOV dword ptr [out+0x0c/0x1c/0x2c],0 and [out+0x3c],0x3f800000).
    // Q19 (work log 11.68): the stores go through volatile pointers so GCC keeps the
    // original order: GCC had moved [out+0x0c]=0 before the out[1] store and
    // [out+0x3c]=1.0f before out[13], which is visible when `out` overlaps a or b or a
    // store faults (0x004c7f10 together-mode case 10: the original faults at 004d2fc3
    // with out[13] written, the rebuild before it). Each constant store comes after the
    // loads of the element that follows it in the asm (004d2e7d, 004d2ee6, 004d2f4f,
    // 004d2fc3), hence the long double temporaries t2, t6, t10, t14.
    volatile float *const o = out;
    volatile uint32_t *const ou = (volatile uint32_t *)out;
    o[0] = (float)((((long double)b[8] * (long double)a[2]) +
        ((long double)b[4] * (long double)a[1])) +
        ((long double)a[0] * (long double)b[0]));  // 004d2e40
    o[1] = (float)((((long double)a[0] * (long double)b[1]) +
        ((long double)b[9] * (long double)a[2])) +
        ((long double)b[5] * (long double)a[1]));  // 004d2e5f
    const long double t2 = ((((long double)a[0] * (long double)b[2]) +
        ((long double)b[10] * (long double)a[2])) +
        ((long double)b[6] * (long double)a[1]));  // 004d2e86
    ou[3] = 0;
    o[2] = (float)t2;  // 004d2e86
    o[4] = (float)((((long double)b[0] * (long double)a[4]) +
        ((long double)a[6] * (long double)b[8])) +
        ((long double)a[5] * (long double)b[4]));  // 004d2ea6
    o[5] = (float)((((long double)a[6] * (long double)b[9]) +
        ((long double)a[5] * (long double)b[5])) +
        ((long double)b[1] * (long double)a[4]));  // 004d2ec7
    const long double t6 = ((((long double)b[2] * (long double)a[4]) +
        ((long double)a[6] * (long double)b[10])) +
        ((long double)a[5] * (long double)b[6]));  // 004d2eef
    ou[7] = 0;
    o[6] = (float)t6;  // 004d2eef
    o[8] = (float)((((long double)b[0] * (long double)a[8]) +
        ((long double)a[10] * (long double)b[8])) +
        ((long double)a[9] * (long double)b[4]));  // 004d2f0f
    o[9] = (float)((((long double)a[9] * (long double)b[5]) +
        ((long double)a[10] * (long double)b[9])) +
        ((long double)a[8] * (long double)b[1]));  // 004d2f30
    const long double t10 = ((((long double)b[6] * (long double)a[9]) +
        ((long double)b[10] * (long double)a[10])) +
        ((long double)a[8] * (long double)b[2]));  // 004d2f58
    ou[11] = 0;
    o[10] = (float)t10;  // 004d2f58
    o[12] = (float)(((((long double)b[0] * (long double)a[12]) +
        ((long double)a[14] * (long double)b[8])) +
        ((long double)a[13] * (long double)b[4])) +
        (long double)b[12]);  // 004d2f7b
    o[13] = (float)(((((long double)a[13] * (long double)b[5]) +
        ((long double)a[14] * (long double)b[9])) +
        ((long double)a[12] * (long double)b[1])) +
        (long double)b[13]);  // 004d2f9f
    const long double t14 = (((((long double)a[12] * (long double)b[2]) +
        ((long double)a[13] * (long double)b[6])) +
        ((long double)a[14] * (long double)b[10])) +
        (long double)b[14]);  // 004d2fca
    ou[15] = 0x3f800000u;
    o[14] = (float)t14;  // 004d2fca
}
RE_REPLACE_SIG(0x004d2e10, Mat4_MulAffine, "explore_render", "8b4424043b");

// 0x004d2fe0: fastcall(ECX=a, EDX=b, stack=out), RET 4. Scales the rows of b by the
// diagonal a[0], a[5], a[10]; delegates to Mat4_MulAffineSafe on aliasing.
void __attribute__((fastcall)) Mat4_MulDiagScale(const float *a, const float *b, float *out)
{
    if (out == a || out == b) {
        Mat4_MulAffineSafe(a, b, out);
        return;
    }

    // 0x004d2fed..0x004d3005
    out[0] = (float)((long double)b[0] * (long double)a[0]);
    out[1] = (float)((long double)b[1] * (long double)a[0]);
    *(uint32_t *)&out[3] = 0;
    out[2] = (float)((long double)b[2] * (long double)a[0]);

    // 0x004d3008..0x004d3023
    out[4] = (float)((long double)b[4] * (long double)a[5]);
    out[5] = (float)((long double)b[5] * (long double)a[5]);
    *(uint32_t *)&out[7] = 0;
    out[6] = (float)((long double)b[6] * (long double)a[5]);

    // 0x004d3026..0x004d3054
    out[8] = (float)((long double)b[8] * (long double)a[10]);
    out[9] = (float)((long double)b[9] * (long double)a[10]);
    *(uint32_t *)&out[11] = 0;
    *(uint32_t *)&out[12] = 0;
    *(uint32_t *)&out[13] = 0;
    *(uint32_t *)&out[14] = 0;
    *(uint32_t *)&out[15] = 0x3f800000u;
    out[10] = (float)((long double)b[10] * (long double)a[10]);
}
RE_REPLACE_SIG(0x004d2fe0, Mat4_MulDiagScale, "explore_render", "8b44240456");

// 0x004d3070: fastcall(ECX=pos, EDX=ang, stack=out), RET 4.
// Builds Rx(ang[0]) * Ry(ang[1]) * Rz(ang[2]) and returns out with pos as translation.
float *__attribute__((fastcall)) Euler_ToMatrixZXY(const float *pos, const float *ang, float *out)
{
    // 0x004d307f..0x004d308b: REP MOVSD 16 dwords from the identity at 0x00558e48
    memcpy(out, (const float *)&g_matIdentity_558e48, 16 * sizeof(float));

    const float qa = k_EulerQuarterA, qb = k_EulerQuarterB;

    // 0x004d308d..0x004d30de: X rotation into g_EulerX (0x00566bb8)
    float cx = FastMath_Cos(ang[0]);
    float sx = FastMath_Cos((float)((long double)ang[0] - (long double)qa * (long double)qb));
    g_EulerX[5]  = cx;   // 0x00566bcc
    g_EulerX[6]  = sx;   // 0x00566bd0
    g_EulerX[9]  = -sx;  // 0x00566bdc (FCHS)
    g_EulerX[10] = cx;   // 0x00566be0

    // 0x004d30e4..0x004d3136: Y rotation into g_EulerY (0x00566bf8)
    float cy = FastMath_Cos(ang[1]);
    float sy = FastMath_Cos((float)((long double)ang[1] - (long double)qa * (long double)qb));
    g_EulerY[0]  = cy;   // 0x00566bf8
    g_EulerY[8]  = sy;   // 0x00566c18
    g_EulerY[2]  = -sy;  // 0x00566c00
    g_EulerY[10] = cy;   // 0x00566c20

    // 0x004d313c..0x004d319e: Z rotation into g_EulerZ (0x00566c38)
    float cz = FastMath_Cos(ang[2]);
    float sz = FastMath_Cos((float)((long double)ang[2] - (long double)qa * (long double)qb));
    g_EulerZ[0] = cz;    // 0x00566c38
    g_EulerZ[4] = sz;    // 0x00566c48
    g_EulerZ[1] = -sz;   // 0x00566c3c
    g_EulerZ[5] = cz;    // 0x00566c4c

    // 0x004d31a4..0x004d31b4: two Mat4_MulAffine calls (0x004d2e10)
    Mat4_MulAffine(g_EulerX, g_EulerY, g_EulerXY);
    Mat4_MulAffine(g_EulerXY, g_EulerZ, out);

    // 0x004d31b9..0x004d31d0: pos[0..2] copied as raw dwords into out[12..14]
    *(uint32_t *)&out[12] = *(const uint32_t *)&pos[0];
    *(uint32_t *)&out[13] = *(const uint32_t *)&pos[1];
    *(uint32_t *)&out[14] = *(const uint32_t *)&pos[2];
    return out;
}
RE_REPLACE_SIG(0x004d3070, Euler_ToMatrixZXY, "explore_render", "5153558b6c");

// 0x004d31e0: fastcall(ECX=pos, EDX=ang, stack=out), RET 4.
// Same three axis matrices, multiplied as (Rx * Rz) * Ry; returns out.
float *__attribute__((fastcall)) Euler_ToMatrixYXZ(const float *pos, const float *ang, float *out)
{
    // 0x004d31ef..0x004d31fb: REP MOVSD 16 dwords from the identity at 0x00558e48
    memcpy(out, (const float *)&g_matIdentity_558e48, 16 * sizeof(float));

    const float qa = k_EulerQuarterA, qb = k_EulerQuarterB;

    // 0x004d31fd..0x004d3253: X rotation into g_EulerX (0x00566bb8)
    float cx = FastMath_Cos(ang[0]);
    float sx = FastMath_Cos((float)((long double)ang[0] - (long double)qa * (long double)qb));
    g_EulerX[5]  = cx;   // 0x00566bcc
    g_EulerX[6]  = sx;   // 0x00566bd0
    g_EulerX[9]  = -sx;  // 0x00566bdc
    g_EulerX[10] = cx;   // 0x00566be0

    // 0x004d3254..0x004d32ab: Y rotation into g_EulerY (0x00566bf8)
    float cy = FastMath_Cos(ang[1]);
    float sy = FastMath_Cos((float)((long double)ang[1] - (long double)qa * (long double)qb));
    g_EulerY[0]  = cy;   // 0x00566bf8
    g_EulerY[8]  = sy;   // 0x00566c18
    g_EulerY[2]  = -sy;  // 0x00566c00
    g_EulerY[10] = cy;   // 0x00566c20

    // 0x004d32ac..0x004d3313: Z rotation into g_EulerZ (0x00566c38)
    float cz = FastMath_Cos(ang[2]);
    float sz = FastMath_Cos((float)((long double)ang[2] - (long double)qa * (long double)qb));
    g_EulerZ[0] = cz;    // 0x00566c38
    g_EulerZ[4] = sz;    // 0x00566c48
    g_EulerZ[1] = -sz;   // 0x00566c3c
    g_EulerZ[5] = cz;    // 0x00566c4c

    // 004d3319..004d3328: g_EulerXY = g_EulerX * g_EulerZ; out = g_EulerXY * g_EulerY
    Mat4_MulAffine(g_EulerX, g_EulerZ, g_EulerXY);
    Mat4_MulAffine(g_EulerXY, g_EulerY, out);

    // 0x004d3329..0x004d3345: pos[0..2] into out[12..14]; out[15] keeps 1.0f
    *(uint32_t *)&out[12] = *(const uint32_t *)&pos[0];
    *(uint32_t *)&out[13] = *(const uint32_t *)&pos[1];
    *(uint32_t *)&out[14] = *(const uint32_t *)&pos[2];
    return out;
}
RE_REPLACE_SIG(0x004d31e0, Euler_ToMatrixYXZ, "explore_render", "5153558b6c");

// 0x004d3350: fastcall(ECX=pos, EDX=rot, stack: scale float, out), RET 8.
// out = S(scale) * Rx * Rz * Ry with the uniform scale in g_EulerScale[0]/[5]/[10]
// (three FSTP of the argument, 004d337b/004d3381/004d3387); translation = raw
// dwords of *pos (004d34c6..004d34e2); returns out. P061h prep, self-tested.
float *__attribute__((fastcall)) Euler_UniformScale(
    const float *pos, const float *rot, float scale, float *out)
{
    // 004d3351..004d3387
    memcpy(out, (const float *)&g_matIdentity_558e48, 16 * sizeof(float));
    g_EulerScale[10] = scale;
    g_EulerScale[5]  = scale;
    g_EulerScale[0]  = scale;

    const float qa = k_EulerQuarterA, qb = k_EulerQuarterB;

    // 004d338d..004d33de: X rotation into g_EulerX
    float cx = FastMath_Cos(rot[0]);
    float sx = FastMath_Cos((float)((long double)rot[0] - (long double)qa * (long double)qb));
    g_EulerX[5]  = cx;   // 0x00566bcc
    g_EulerX[6]  = sx;   // 0x00566bd0
    g_EulerX[9]  = -sx;  // 0x00566bdc
    g_EulerX[10] = cx;   // 0x00566be0

    // 004d33e3..004d3436: Y rotation into g_EulerY
    float cy = FastMath_Cos(rot[1]);
    float sy = FastMath_Cos((float)((long double)rot[1] - (long double)qa * (long double)qb));
    g_EulerY[0]  = cy;   // 0x00566bf8
    g_EulerY[8]  = sy;   // 0x00566c18
    g_EulerY[2]  = -sy;  // 0x00566c00
    g_EulerY[10] = cy;   // 0x00566c20

    // 004d343c..004d3498: Z rotation into g_EulerZ (the original stores these four
    // from stack slots via MOV; same bits as the float stores of the computed value)
    float cz = FastMath_Cos(rot[2]);
    float sz = FastMath_Cos((float)((long double)rot[2] - (long double)qa * (long double)qb));
    g_EulerZ[0] = cz;    // 0x00566c38
    g_EulerZ[4] = sz;    // 0x00566c48
    g_EulerZ[1] = -sz;   // 0x00566c3c
    g_EulerZ[5] = cz;    // 0x00566c4c

    // 004d349d..004d34c1: tmp = S * X, tmp = tmp * Z, out = tmp * Y
    Mat4_MulAffine(g_EulerScale, g_EulerX, g_EulerXY);
    Mat4_MulAffine(g_EulerXY, g_EulerZ, g_EulerXY);
    Mat4_MulAffine(g_EulerXY, g_EulerY, out);

    // 004d34c6..004d34e2: pos as raw dwords into out[12..14]
    *(uint32_t *)&out[12] = *(const uint32_t *)&pos[0];
    *(uint32_t *)&out[13] = *(const uint32_t *)&pos[1];
    *(uint32_t *)&out[14] = *(const uint32_t *)&pos[2];
    return out;
}
RE_REPLACE_SIG(0x004d3350, Euler_UniformScale, "explore_render", "51d9442408");

// 0x004d34f0: fastcall(ECX=pivot, EDX=offset, stack: ang, scale, out), RET 0xc.
// out = T(pivot) * S * Ry * Rx * Rz (scale raw-copied to g_EulerScale, 004d3519..0x37),
// then out[12..14] += *offset via x87 FADD (004d368a..004d36a7); returns out.
// P061h prep, self-tested.
// M140i-5 (2026-11-22): x87-ok - x87expr 0x004d34f0: every m32 round trip is the
// cos-callee's FSTP of its float return (slot[E+0xc], already rounded) re-read for
// the g_Euler* stores, or an exact FCHS/float+float FADD; the second-cos argument
// chain (004d355d FSTP slot[E-0x14]) rounds once, as the (float) cast below does.
float *__attribute__((fastcall)) Euler_PivotScaleZXY(
    const float *pivot, const float *offset, const float *ang, const float *scale, float *out)
{
    // 004d34fa..004d3518: identity to out, pivot raw to out[12..14]
    memcpy(out, (const float *)&g_matIdentity_558e48, 16 * sizeof(float));
    *(uint32_t *)&out[12] = *(const uint32_t *)&pivot[0];
    *(uint32_t *)&out[13] = *(const uint32_t *)&pivot[1];
    *(uint32_t *)&out[14] = *(const uint32_t *)&pivot[2];
    // 004d3519..004d3537: scale as raw dwords into g_EulerScale (0x00566c78/c8c/ca0)
    *(uint32_t *)&g_EulerScale[0]  = *(const uint32_t *)&scale[0];
    *(uint32_t *)&g_EulerScale[5]  = *(const uint32_t *)&scale[1];
    *(uint32_t *)&g_EulerScale[10] = *(const uint32_t *)&scale[2];

    const float qa = k_EulerQuarterA, qb = k_EulerQuarterB;

    // 004d353c..004d3594: X rotation into g_EulerX
    float cx = FastMath_Cos(ang[0]);
    float sx = FastMath_Cos((float)((long double)ang[0] - (long double)qa * (long double)qb));
    g_EulerX[5]  = cx;   // 0x00566bcc
    g_EulerX[6]  = sx;   // 0x00566bd0
    g_EulerX[9]  = -sx;  // 0x00566bdc
    g_EulerX[10] = cx;   // 0x00566be0

    // 004d3599..004d35ec: Y rotation into g_EulerY
    float cy = FastMath_Cos(ang[1]);
    float sy = FastMath_Cos((float)((long double)ang[1] - (long double)qa * (long double)qb));
    g_EulerY[0]  = cy;   // 0x00566bf8
    g_EulerY[8]  = sy;   // 0x00566c18
    g_EulerY[2]  = -sy;  // 0x00566c00
    g_EulerY[10] = cy;   // 0x00566c20

    // 004d35f1..004d364f: Z rotation into g_EulerZ (FLD/FSTP stores per the prep)
    float cz = FastMath_Cos(ang[2]);
    float sz = FastMath_Cos((float)((long double)ang[2] - (long double)qa * (long double)qb));
    g_EulerZ[0] = cz;    // 0x00566c38
    g_EulerZ[4] = sz;    // 0x00566c48
    g_EulerZ[1] = -sz;   // 0x00566c3c
    g_EulerZ[5] = cz;    // 0x00566c4c

    // 004d3655..004d3685: tmp = out * S, tmp = tmp * Y, tmp = tmp * X, out = tmp * Z
    Mat4_MulAffine(out, g_EulerScale, g_EulerXY);
    Mat4_MulAffine(g_EulerXY, g_EulerY, g_EulerXY);
    Mat4_MulAffine(g_EulerXY, g_EulerX, g_EulerXY);
    Mat4_MulAffine(g_EulerXY, g_EulerZ, out);

    // 004d368a..004d36ab: x87 FADD of *offset into the translation row
    out[12] = (float)((long double)offset[0] + (long double)out[12]);
    out[13] = (float)((long double)offset[1] + (long double)out[13]);
    out[14] = (float)((long double)offset[2] + (long double)out[14]);
    return out;
}
RE_REPLACE_SIG(0x004d34f0, Euler_PivotScaleZXY, "explore_render", "538b5c2410");

// 0x004d36b0: fastcall(ECX=pivot, EDX=offset, stack: ang, scale, out), RET 0xc.
// Same shape as Euler_PivotScaleZXY but multiplied T * S * Rx * Ry * Rz.
// P061h prep, self-tested.
// M140i-5 (2026-11-22): x87-ok (x87expr 0x004d36b0) - same cos-slot/FCHS pattern as
// 0x004d34f0; no missing rounding.
float *__attribute__((fastcall)) Euler_PivotScaleYXZ(
    const float *pivot, const float *offset, const float *ang, const float *scale, float *out)
{
    // 004d36ba..004d36f7
    memcpy(out, (const float *)&g_matIdentity_558e48, 16 * sizeof(float));
    *(uint32_t *)&out[12] = *(const uint32_t *)&pivot[0];
    *(uint32_t *)&out[13] = *(const uint32_t *)&pivot[1];
    *(uint32_t *)&out[14] = *(const uint32_t *)&pivot[2];
    *(uint32_t *)&g_EulerScale[0]  = *(const uint32_t *)&scale[0];
    *(uint32_t *)&g_EulerScale[5]  = *(const uint32_t *)&scale[1];
    *(uint32_t *)&g_EulerScale[10] = *(const uint32_t *)&scale[2];

    const float qa = k_EulerQuarterA, qb = k_EulerQuarterB;

    // 004d36fc..004d3754: X rotation into g_EulerX
    float cx = FastMath_Cos(ang[0]);
    float sx = FastMath_Cos((float)((long double)ang[0] - (long double)qa * (long double)qb));
    g_EulerX[5]  = cx;   // 0x00566bcc
    g_EulerX[6]  = sx;   // 0x00566bd0
    g_EulerX[9]  = -sx;  // 0x00566bdc
    g_EulerX[10] = cx;   // 0x00566be0

    // 004d3759..004d37ac: Y rotation into g_EulerY
    float cy = FastMath_Cos(ang[1]);
    float sy = FastMath_Cos((float)((long double)ang[1] - (long double)qa * (long double)qb));
    g_EulerY[0]  = cy;   // 0x00566bf8
    g_EulerY[8]  = sy;   // 0x00566c18
    g_EulerY[2]  = -sy;  // 0x00566c00
    g_EulerY[10] = cy;   // 0x00566c20

    // 004d37b1..004d380f: Z rotation into g_EulerZ (FLD/FSTP stores per the prep)
    float cz = FastMath_Cos(ang[2]);
    float sz = FastMath_Cos((float)((long double)ang[2] - (long double)qa * (long double)qb));
    g_EulerZ[0] = cz;    // 0x00566c38
    g_EulerZ[4] = sz;    // 0x00566c48
    g_EulerZ[1] = -sz;   // 0x00566c3c
    g_EulerZ[5] = cz;    // 0x00566c4c

    // 004d3815..004d3845: tmp = out * S, tmp = tmp * X, tmp = tmp * Y, out = tmp * Z
    Mat4_MulAffine(out, g_EulerScale, g_EulerXY);
    Mat4_MulAffine(g_EulerXY, g_EulerX, g_EulerXY);
    Mat4_MulAffine(g_EulerXY, g_EulerY, g_EulerXY);
    Mat4_MulAffine(g_EulerXY, g_EulerZ, out);

    // 004d384a..004d386b: x87 FADD of *offset into the translation row
    out[12] = (float)((long double)offset[0] + (long double)out[12]);
    out[13] = (float)((long double)offset[1] + (long double)out[13]);
    out[14] = (float)((long double)offset[2] + (long double)out[14]);
    return out;
}
RE_REPLACE_SIG(0x004d36b0, Euler_PivotScaleYXZ, "explore_render", "538b5c2410");

// 0x004d3870: fastcall(ECX=pos, EDX=rot, stack: scale ptr, out), RET 8.
// out = S(*scale) * Rx * Ry * Rz (scale raw-copied to g_EulerScale, 004d3891..0x004d38a5),
// translation = raw dwords of *pos (004d39e4..004d3a00); returns out.
// P061h prep, self-tested.
float *__attribute__((fastcall)) Euler_NonUniformScaleZXY(
    const float *pos, const float *rot, const float *scale, float *out)
{
    // 004d3881..004d38a5
    memcpy(out, (const float *)&g_matIdentity_558e48, 16 * sizeof(float));
    *(uint32_t *)&g_EulerScale[0]  = *(const uint32_t *)&scale[0];
    *(uint32_t *)&g_EulerScale[5]  = *(const uint32_t *)&scale[1];
    *(uint32_t *)&g_EulerScale[10] = *(const uint32_t *)&scale[2];

    const float qa = k_EulerQuarterA, qb = k_EulerQuarterB;

    // 004d38aa..004d3900: X rotation into g_EulerX
    float cx = FastMath_Cos(rot[0]);
    float sx = FastMath_Cos((float)((long double)rot[0] - (long double)qa * (long double)qb));
    g_EulerX[5]  = cx;   // 0x00566bcc
    g_EulerX[6]  = sx;   // 0x00566bd0
    g_EulerX[9]  = -sx;  // 0x00566bdc
    g_EulerX[10] = cx;   // 0x00566be0

    // 004d3905..004d3959: Y rotation into g_EulerY
    float cy = FastMath_Cos(rot[1]);
    float sy = FastMath_Cos((float)((long double)rot[1] - (long double)qa * (long double)qb));
    g_EulerY[0]  = cy;   // 0x00566bf8
    g_EulerY[8]  = sy;   // 0x00566c18
    g_EulerY[2]  = -sy;  // 0x00566c00
    g_EulerY[10] = cy;   // 0x00566c20

    // 004d395e..004d39b6: Z rotation into g_EulerZ (MOV stores from slots per the prep)
    float cz = FastMath_Cos(rot[2]);
    float sz = FastMath_Cos((float)((long double)rot[2] - (long double)qa * (long double)qb));
    g_EulerZ[0] = cz;    // 0x00566c38
    g_EulerZ[4] = sz;    // 0x00566c48
    g_EulerZ[1] = -sz;   // 0x00566c3c
    g_EulerZ[5] = cz;    // 0x00566c4c

    // 004d39bb..004d39df: tmp = S * X, tmp = tmp * Y, out = tmp * Z
    Mat4_MulAffine(g_EulerScale, g_EulerX, g_EulerXY);
    Mat4_MulAffine(g_EulerXY, g_EulerY, g_EulerXY);
    Mat4_MulAffine(g_EulerXY, g_EulerZ, out);

    // 004d39e4..004d3a00: pos as raw dwords into out[12..14]
    *(uint32_t *)&out[12] = *(const uint32_t *)&pos[0];
    *(uint32_t *)&out[13] = *(const uint32_t *)&pos[1];
    *(uint32_t *)&out[14] = *(const uint32_t *)&pos[2];
    return out;
}
RE_REPLACE_SIG(0x004d3870, Euler_NonUniformScaleZXY, "explore_render", "518b442408");

// ---- chunk P061i (M061_reply_s4): Euler_TranslatedScaleZXY, Mat4_FromAxisAngle,
//      Render_SetViewMatrixFromCameraPosAndAngles ----
// Translation scratch of the Euler family at 0x00566b78; Render_SetViewMatrix...
// writes the negated eye into its translation row (+0x30 = 0x00566ba8/bac/bb0).
// View matrix block and its device handle (names from data/globals.h:275 and
// explore.cpp:2710; this TU does not include globals.h, so they are defined locally).
// Moved above the 0x004d3ea0 block, which uses them too (the view function below calls
// the same device vtable slot).

// FSQRT on the x87 stack (the 004d3c30 sequence); spelling of src/game/x87.h's
// x87_fsqrt, which this TU deliberately does not include (no excess-precision pragma).
static inline long double sqrt_orig(long double v)
{
    __asm__("fsqrt" : "+t"(v));
    return v;
}

// 0x004d3a10: fastcall(ECX=pos, EDX=rot, stack: scale ptr, out), RET 8.
// out = T(*pos) * S(*scale) * Rx * Ry * Rz: identity copy 004d3a1a..28, pos raw dword
// copies to out[12..14] (004d3a2a..38), scale raw to g_EulerScale (004d3a3b..53),
// X/Y/Z scratch per the Euler_* family, product chain at 004d3b60/74/88/98.
// P061i prep, self-tested (300 cases).
float *__attribute__((fastcall)) Euler_TranslatedScaleZXY(
    const float *pos, const float *rot, const float *scale, float *out)
{
    memcpy(out, (const float *)&g_matIdentity_558e48, 16 * sizeof(float));
    *(uint32_t *)&out[12] = *(const uint32_t *)&pos[0];
    *(uint32_t *)&out[13] = *(const uint32_t *)&pos[1];
    *(uint32_t *)&out[14] = *(const uint32_t *)&pos[2];
    *(uint32_t *)&g_EulerScale[0]  = *(const uint32_t *)&scale[0];
    *(uint32_t *)&g_EulerScale[5]  = *(const uint32_t *)&scale[1];
    *(uint32_t *)&g_EulerScale[10] = *(const uint32_t *)&scale[2];

    const float qa = k_EulerQuarterA, qb = k_EulerQuarterB;

    // 004d3a58..004d3aa9: X rotation into g_EulerX
    float cx = FastMath_Cos(rot[0]);
    float sx = FastMath_Cos((float)((long double)rot[0] - (long double)qa * (long double)qb));
    g_EulerX[5]  = cx;   // 0x00566bcc
    g_EulerX[6]  = sx;   // 0x00566bd0
    g_EulerX[9]  = -sx;  // 0x00566bdc
    g_EulerX[10] = cx;   // 0x00566be0

    // 004d3aaf..004d3b02: Y rotation into g_EulerY
    float cy = FastMath_Cos(rot[1]);
    float sy = FastMath_Cos((float)((long double)rot[1] - (long double)qa * (long double)qb));
    g_EulerY[0]  = cy;   // 0x00566bf8
    g_EulerY[8]  = sy;   // 0x00566c18
    g_EulerY[2]  = -sy;  // 0x00566c00
    g_EulerY[10] = cy;   // 0x00566c20

    // 004d3b08..004d3b5b: Z rotation into g_EulerZ
    float cz = FastMath_Cos(rot[2]);
    float sz = FastMath_Cos((float)((long double)rot[2] - (long double)qa * (long double)qb));
    g_EulerZ[0] = cz;    // 0x00566c38
    g_EulerZ[4] = sz;    // 0x00566c48
    g_EulerZ[1] = -sz;   // 0x00566c3c
    g_EulerZ[5] = cz;    // 0x00566c4c

    // 004d3b60..004d3b98: tmp = out * S, tmp = tmp * X, tmp = tmp * Y, out = tmp * Z
    Mat4_MulAffine(out, g_EulerScale, g_EulerXY);
    Mat4_MulAffine(g_EulerXY, g_EulerX, g_EulerXY);
    Mat4_MulAffine(g_EulerXY, g_EulerY, g_EulerXY);
    Mat4_MulAffine(g_EulerXY, g_EulerZ, out);
    return out;
}
RE_REPLACE_SIG(0x004d3a10, Euler_TranslatedScaleZXY, "explore_render", "53558b6c24");

// 0x004d3bb0: thiscall(ECX=out; stack: angle, ax, ay, az), RET 0x10.
// Axis-angle rotation matrix. sin = cos(angle - qa*qb) and cos(angle) through
// FastMath_Cos (004d3bb5..0x004d3be5), omc = 1.0f[0x0053d2d8] - cos (004d3bf1); the
// out-NULL guard at 004d3bef..0x004d3bfd runs AFTER the trig; axis length in extended
// precision with FSQRT (004d3c00..0x004d3c30) is compared against 0.0f[0x0053d2d4]
// (FCOM / TEST AH,0x41 / JNZ: normalise only when strictly greater) and each component
// then divides by it, y staying an 80-bit register value. Products per the 004d3c59..
// 0x004d3d48 comment addresses; zeroed m[3]/m[7]/m[11]/m[12..14], m[15] = 0x3f800000.
// P061i prep, self-tested (300 cases incl. zero axis and out == NULL).
float *__attribute__((thiscall)) Mat4_FromAxisAngle(float *out, float angle, float ax, float ay, float az)
{
    // This TU is compiled WITHOUT #pragma GCC optimize("excess-precision=standard"), so a
    // plain float local may stay unrounded (80-bit) in an x87 register under -O2. Every
    // value the ORIGINAL round-trips through an FSTP/FST dword slot is made 'volatile float'
    // here to force the same rounding (same device as the volatile copy in
    // Render_SetProjectionMatrixFromFrustum above; x87.h preamble).
    const float qa = k_EulerQuarterA, qb = k_EulerQuarterB;
    volatile float S = FastMath_Cos((float)((long double)angle - (long double)qa * (long double)qb)); // 004d3bb5..0x004d3bd3 slot [ESP+0xc]
    volatile float C = FastMath_Cos(angle);                                 // 004d3bd8..0x004d3be5 slot [ESP+4]
    volatile float omc = (float)((long double)k_f_53d2d8 - (long double)C); // 004d3bf1 slot [ESP+8]

    if (out == NULL)                                                      // 004d3bef..0x004d3bfd
        return NULL;

    long double len = sqrt_orig(((long double)ax * (long double)ax + (long double)ay * (long double)ay)
                                + (long double)az * (long double)az);     // 004d3c00..0x004d3c30
    long double Y = (long double)ay;                                      // kept in the FPU register; its slot is not rewritten
    volatile float axn = ax, azn = az;                                    // the [ESP+0x20]/[ESP+0x28] slots
    if (len > (long double)k_f_53d2d4) {          // 004d3c32..0x004d3c55
        axn = (float)((long double)ax / len);                             // FSTP [ESP+0x20]
        Y   = (long double)ay / len;
        azn = (float)((long double)az / len);                             // FSTP [ESP+0x28]
    }

    long double Af = (long double)omc * Y;                                // 004d3c63
    long double B  = (long double)omc * (long double)azn;                 // 004d3c6b
    long double D  = (long double)omc * (long double)axn;                 // 004d3c7f
    volatile float Af32 = (float)Af;                                      // FSTP [ESP+8] 004d3c85
    long double E0 = D * (long double)axn;                                // 004d3c8b

    out[12] = 0.0f;                                                       // 004d3c8f MOV [ESI+0x30]
    out[13] = 0.0f;                                                       // 004d3c92
    out[14] = 0.0f;                                                       // 004d3c95
    out[3]  = 0.0f;                                                       // 004d3c98
    out[0]  = (float)(E0 + (long double)C);                               // 004d3c9b..0x004d3c9f

    long double F = (long double)axn * (long double)Af32;                 // 004d3ca5
    volatile float F32 = (float)F;                                        // FST [ESP+0x1c] 004d3ca9
    long double G = (long double)S * (long double)azn;                    // 004d3caf
    volatile float G32 = (float)G;                                        // FST [ESP+0x24] 004d3cb3
    out[1] = (float)(G + (long double)F32);                               // 004d3cb7..0x004d3cbb

    volatile float B32 = (float)B;                                        // FSTP [ESP+0x1c] 004d3cc4
    long double H = (long double)axn * (long double)B32;                  // 004d3cc8
    long double I1 = F - (long double)G32;                                // 004d3cce FSUB [ESP+0x24]
    long double J = Y * (long double)B32;                                 // 004d3cd4
    volatile float H32 = (float)H;                                        // FST [ESP+0x24] 004d3cdc
    long double YS = Y * (long double)S;                                  // 004d3ce2
    long double K1 = H - YS;                                              // 004d3ce8
    out[2] = (float)K1;                                                   // 004d3cea

    long double L = (long double)S * (long double)axn;                    // 004d3cef FMUL [ESP+0x20]
    out[4] = (float)I1;                                                   // 004d3cf9
    long double M = Y * (long double)Af32;                                // 004d3cfe FMUL [ESP+8]
    volatile float J32 = (float)J;                                        // FSTP [ESP+0x20] 004d3d04
    long double N = (long double)azn * (long double)B32;                  // 004d3d0a FMUL [ESP+0x1c]
    volatile float L32 = (float)L;                                        // FST [ESP+0x28] 004d3d14

    out[5]  = (float)(M + (long double)C);                                // 004d3d1a/0x004d3d38 FADD [ESP+4]
    out[6]  = (float)(L + (long double)J32);                              // 004d3d20/0x004d3d3d FADD [ESP+0x20]
    out[8]  = (float)(YS + (long double)H32);                             // 004d3d26/0x004d3d42 FADD [ESP+0x24]
    out[9]  = (float)((long double)J32 - (long double)L32);               // 004d3d2c/0x004d3d45 FSUB [ESP+0x28]
    out[10] = (float)(N + (long double)C);                                // 004d3d32/0x004d3d48 FADD [ESP+4]
    out[7]  = 0.0f;                                                       // 004d3d4d MOV [ESI+0x1c]
    out[11] = 0.0f;                                                       // 004d3d50 MOV [ESI+0x2c]
    out[15] = 1.0f;                                                       // 004d3d53 MOV [ESI+0x3c],0x3f800000
    return out;
}
RE_REPLACE_SIG(0x004d3bb0, Mat4_FromAxisAngle, "explore_render", "83ec14d905");

// 0x004d3d70: fastcall(ECX=eye, EDX=angles), 0 stack args, plain RET. Builds
// view = T(-eye) * Ry(-angles[1]) * Rx(-angles[0]) into the game view matrix block
// 0x00558e08 and hands it to the device vtable +0x40 (SetMatrix). NOT self-tested
// (live device object at [0x005fd48c] + writes the view matrix), so it was checked
// instruction-for-instruction against decomp/strat_all.asm 004d3d70..0x004d3e9a THIS
// session (asm line 273836): 004d3d71..0x004d3d8e FLD [ECX+n]/FCHS/FSTP into
// 0x00566ba8/bac/bb0 = g_EulerTrans[12..14]; the X/Y second cos arguments are built as
// (-a) - qa*qb (004d3daf..0x004d3db5 / 004d3e10..0x004d3e16 FXCH/FCHS/FXCH/FSUBP on the
// FCHSed angle; float negation is bit-exact); stores per Ghidra C 004d3ddd..0x004d3e62
// (m5=cos, m6=cos(-a-K), m9=-that, m10=cos; Y m0/m8/m2/m10); 004d3e27/2c MOV
// EDX=0x566bf8, ECX=0x566b78 + 004d3e57 PUSH 0x566cb8 -> Mat4_MulAffine(T, Y, tmp);
// 004d3e6d/72 EDX=0x566bb8, ECX=0x566cb8 + PUSH 0x00558e08 -> (tmp, X, view);
// 004d3e81..0x004d3e95 MOV EAX,[0x005fd48c]; MOV EDX,[0x005b89b8]; PUSH 0x00558e08;
// PUSH EDX; MOV ECX,[EAX]; PUSH EAX; CALL [ECX+0x40] - same vtable slot and this-pushed-
// last convention as the audited Render_SetProjectionMatrixFromFrustum (its device/handle
// defines moved here); 004d3e98..0x004d3e9a POP ESI/POP ECX/RET leaves the HRESULT in EAX,
// which the callers read, so the call result is returned. asm-checked.
// M140i-5 (2026-11-22): x87-ok (x87expr 0x004d3d70) - the cos-call arguments are
// FSTP'd once through slot[E-0xc] (rounded, as the (float) casts do); the negations
// at 004d3d75..0x004d3e51 are exact FCHS on rounded floats.
int32_t __attribute__((fastcall)) Render_SetViewMatrixFromCameraPosAndAngles(
    const float *eye, const float *angles)
{
    g_EulerTrans[12] = -eye[0];   // 004d3d71..0x004d3d75 FLD [ECX]/FCHS/FSTP 0x00566ba8
    g_EulerTrans[13] = -eye[1];   // 004d3d7b..0x004d3d80
    g_EulerTrans[14] = -eye[2];   // 004d3d86..0x004d3d8e

    const float qa = k_EulerQuarterA, qb = k_EulerQuarterB;

    // 004d3d94..0x004d3dee: X rotation of -angles[0] into g_EulerX
    float cx = FastMath_Cos(-angles[0]);
    float sx = FastMath_Cos((float)((long double)-angles[0] - (long double)qa * (long double)qb));
    g_EulerX[5]  = cx;   // 0x00566bcc
    g_EulerX[6]  = sx;   // 0x00566bd0 (MOV slot store at 004d3de3)
    g_EulerX[9]  = -sx;  // 0x00566bdc
    g_EulerX[10] = cx;   // 0x00566be0

    // 004d3df4..0x004d3e62: Y rotation of -angles[1] into g_EulerY (no Z angle used)
    float cy = FastMath_Cos(-angles[1]);
    float sy = FastMath_Cos((float)((long double)-angles[1] - (long double)qa * (long double)qb));
    g_EulerY[0]  = cy;   // 0x00566bf8
    g_EulerY[8]  = sy;   // 0x00566c18
    g_EulerY[2]  = -sy;  // 0x00566c00
    g_EulerY[10] = cy;   // 0x00566c20

    // 004d3e68 / 004d3e7c: the two Mat4_MulAffine products (fastcall ECX=a, EDX=b, stack out)
    Mat4_MulAffine(g_EulerTrans, g_EulerY, g_EulerXY);
    Mat4_MulAffine(g_EulerXY, g_EulerX, &g_ViewMat_00558e08);

    void *dev = g_pD3DDevice_5fd48c;   // 004d3e81
    return ((int32_t(__attribute__((stdcall)) *)(void *, uint32_t, const void *))
        (*(void ***)dev)[16])(dev, g_hD3DViewMatrix_5b89b8, (const void *)&g_ViewMat_00558e08);
}
RE_REPLACE_SIG(0x004d3d70, Render_SetViewMatrixFromCameraPosAndAngles, "explore_render", "51d901d9e0");

// 0x004d3f50: fastcall(ECX=src), plain RET. Heap copy of a NUL-terminated string:
// strlen(src)+1 (004d3f56 OR ECX,-1 / 004d3f5b REPNE SCASB / 004d3f5d NOT ECX) is
// passed to the game allocator 0x00523420 (cdecl, ADD ESP,4 at 004d3f6e, result
// unchecked), then strlen(src)+1 is recomputed (004d3f67..004d3f73) and copied with
// REP MOVSD + REP MOVSB (004d3f80/004d3f89). asm-checked THIS session (fnctx).
// NOT self-tested: needs the game heap to be initialised.
char *__attribute__((fastcall)) String_Duplicate(const char *src)
{
    char *dst = (char *)Mem_Alloc(strlen(src) + 1);
    memcpy(dst, src, strlen(src) + 1);
    return dst;
}
RE_REPLACE_SIG(0x004d3f50, String_Duplicate, "explore_render", "568bf1578b");

// ---- chunk P061g (this session): the projection builder ----
// The resolution/Hor+ fix entry and the optional view trace (src/game/resolution.cpp and
// src/debug/view_trace.cpp). Res_ProjPrep = parse(); apply_horplus(); it is the prelude of
// the trampoline wrap of this same VA that resolution.cpp held until this commit removed it
// (same consolidation as the old 0x4f43a0 wrap, resolution.cpp:76-78). The reply's duplicate
// ProjHorPlus_Apply / IsStockSize / s_last* copies were NOT taken: one copy of the fix stays
// in resolution.cpp.
void Res_ProjPrep();
bool ViewTrace_Enabled();
void ViewTrace_OnProj(const float *ecx, const float *edx, float a1, float a2, float a3);

// Matrix data block + handles (the same globals explore.cpp:2710-2714 names). The projection
// matrix that sky.cpp:904-905 reads back is the 16 floats at 0x00558dd4..0x00558e04, i.e. the
// block 0x00558dc8 whose first dword is the lens value copied in below.
// (g_pD3DDevice_5fd48c / g_hD3DProjMatrix_5b7bdc defined above the P061i block,
//  which also uses them)

// 0x004d3ea0 Render_SetProjectionMatrixFromFrustum (RE_NOTES:586 called it ProjMatrix_Build):
// fastcall(ECX = float pair ptr, EDX = float pair ptr), 3 float stack args, RET 0xc, 162 B,
// no callees (fnctx THIS session). Builds the perspective terms into the matrix data block at
// 0x00558dc8 and hands it to the device's SetMatrix (vtable +0x40 = index 16, same convention
// as explore.cpp:2733). Body verified instruction-for-instruction against
// decomp/strat_all.asm 004d3ea0..004d3f3f THIS session:
//   004d3ea0 MOV EAX,[EDX] / 004d3eab MOV [0x00558dc8],EAX -> [0x558dc8] = edx[0] (the Hor+
//     lens constant: at the caller 0x0047b0f2 site EDX = 0x005bde58, RE_NOTES:10055 - that is
//     why the fix has to run BEFORE this body),
//   004d3ea7 FLD [ESP+8](a1); 004d3eb5 FMUL [ECX]; 004d3ec1 FDIV [ESP+0xc](a2);
//     004d3eda FSTP [0x00558de8]                       -> (a1 * ecx[0]) / a2
//   004d3ee4 FLD [EDX+4]; FCHS; 004d3ee9 FSTP [0x00558ddc] -> -edx[1]
//   004d3eef FLD [ECX+4]; 004d3ef2 FMUL [ESP+0x10](a1); 004d3f0a FDIV [ESP+0x14](a2);
//     004d3f1c FSTP [0x00558dec]                       -> (ecx[1] * a1) / a2
//   004d3ed4 FSUB [ESP+0x14] then 004d3efe FMUL ST2 = a2*(a3-a2) (x87-extended);
//     004d3ef8 FST dword [ESP+0x18] stores the product a3*a1 as a FLOAT over the slot that
//     held a3, and 004d3f10 FDIVR [ESP+0x18] re-reads it -> 004d3f24 FSTP [0x00558df0]
//     has the ROUNDED numerator;
//   004d3f14 FXCH ST2 picks up the UNROUNDED a3*a1 register copy; FCHS; 004d3f18 FDIV
//     ST0,ST3 (ST3 = the same unrounded a3-a2) -> 004d3f2a FSTP [0x00558e00],
//   004d3f00 FLD [ESP+0x10](a1, slot E+0x4 arg1); 004d3f04 FDIV [ESP+0x14](a2);
//     004d3f32 FSTP [0x00558df4] = a1 / a2,
//   004d3f38 MOV ECX,[EAX] (EAX = [0x005fd48c] set at 004d3ec8); 004d3f3a FSTP ST0 (drops
//     the leftover a3-a2); 004d3f3c CALL [ECX+0x40] with the pushes of 0x00558dc8 (004d3ea2),
//     [0x005b7bdc] (004d3eb0/004d3ec7) and the device (004d3ecd); 004d3f3f RET 0xc.
//   004d3f3c CALL [ECX+0x40] then 004d3f3f RET 0xc with NOTHING between: the original
//     returns the SetMatrix result in EAX. None of the 4 original call sites
//     (00450eda/0047b0fe/0047b157/004af3fe, seen this session) tests it, but the hook must
//     still hand it over before ViewTrace clobbers EAX (A910d fix).
// NOT self-tested: it needs the live D3D device object at [0x005fd48c] and writes the game's
// projection matrix block. Label: asm-checked.
int32_t __attribute__((fastcall)) Render_SetProjectionMatrixFromFrustum(
    const float *ecx, const float *edx, float a1, float a2, float a3)
{
    Res_ProjPrep(); // was the RE_WRAP prelude: parse(); apply_horplus(); -> writes [0x005bde58]
    *(uint32_t *)g_pD3DMatrixData_558dc8 = *(const uint32_t *)edx; // 004d3ea0 / 004d3eab; block base g_pD3DMatrixData_558dc8, first dword written (was local g_ProjData_00558dc8)
    g_ProjMat_00558de8 = (a1 * ecx[0]) / a2;      // 004d3ea7..004d3eda
    g_ProjMat_00558ddc = -edx[1];                 // 004d3ee4..004d3ee9
    g_ProjMat_00558dec = (ecx[1] * a1) / a2;      // 004d3eef..004d3f1c
    // The FST at 004d3ef8 puts a3*a1 through a float store before FDIVR re-reads it, while
    // 0x00558e00 divides the unrounded x87 register value: the volatile copy is that store,
    // the second expression re-computes it in the register (as the original did).
    volatile float a3a1_rounded = a3 * a1;
    g_ProjMat_00558df0 = a3a1_rounded / (a2 * (a3 - a2)); // 004d3ed4/ef8/f10 -> FSTP 004d3f24
    g_ProjMat_00558e00 = -(a3 * a1) / (a3 - a2);          // 004d3f14..004d3f18 -> FSTP 004d3f2a
    g_ProjMat_00558df4 = a1 / a2;                         // 004d3f00/04 -> FSTP 004d3f32
    void *dev = g_pD3DDevice_5fd48c;                      // 004d3ec8
    int32_t ret = ((int32_t(__attribute__((stdcall)) *)(void *, uint32_t, const void *))
        (*(void ***)dev)[16])(dev, g_hD3DProjMatrix_5b7bdc, g_pD3DMatrixData_558dc8);
    if (ViewTrace_Enabled()) // resolution.cpp's wrap post-call, kept here
        ViewTrace_OnProj(ecx, edx, a1, a2, a3);
    return ret;                                           // 004d3f3f RET 0xc passes the call's EAX
}
RE_REPLACE_SIG(0x004d3ea0, Render_SetProjectionMatrixFromFrustum, "explore_render", "8b0268c88d");

// ---------------------------------------------------------------------------
// Chunk P062a (I45: M062 material/texture asset lookup + CLODThresholdTable +
// model execute-buffer alpha; prepared by AI Studio, P062a_prep.txt, landed
// session 229 2026-11-02). Prep names fixed toward the repo:
//  - prep M062_MSG_INVALID_EXEC -> kStrInvalidExecBufPtr (data/globals.h:270;
//    this TU does not include globals.h -> byte-identical local copy);
//  - prep CMaterialAsset/CTextureAsset -> CMaterialAssetRe/CTextureAssetRe
//    (forward-declared data/globals.h:32-33; full layout is the per-TU copy
//    explore.cpp:2563-2575 already uses - repo convention, layouts must agree);
//  - prep ModelExecSlot -> SModelMeshGroup (explore.cpp:2969: +0x00 exec buf,
//    +0x04 magic; 0x12345678u = valid (data/globals.h:269, scenevis.cpp:274),
//    0x87654321u = freed (explore.cpp:3070));
//  - prep CModelAsset keeps explore.cpp:2977 field names, adds +0x56;
//  - prep Mem_Alloc define: already at line 1074 of this file, not re-added;
//  - M062_EXEC_TAG macro dropped: the literal 0x12345678u matches the
//    scenevis.cpp precedent and no milestone-prefixed macro names are allowed.
// Self-tests (7 testable): src/selftest/st_explore_render.cpp. 0x004d4480 and
// 0x004d48f0 are NOT TESTABLE (game heap / live D3D execute buffers) and are
// asm-checked instead: bodies verified instruction-for-instruction against
// decomp/strat_all.asm THIS session (addresses cited in each comment).
#include <math.h> // isgreater: unordered FCOMP/TEST AH,0x41 semantics (0x004d4720/0x004d47f0)

// same callee + convention as explore.cpp:2199-2200 (ECX=stream, EDX=count, RET 0)
#define CVirtualFile_NotifyReadCallbacks \
    RE_FUNC(void (__attribute__((fastcall)) *)(void *stream, int32_t n), 0x004de290)
#define Stratosphere_FatalErrorBox RE_FUNC(void (__cdecl *)(const char *, ...), 0x00425cb0) // scenevis.cpp:21 same
// 0x004d4970 landed in chunk P062b below (session 230): the RE_FUNC macro is
// gone, the single call site at 004d493b (ECX = buffer, PUSH alpha, callee
// RET 4) now calls the rebuilt function directly; external callers that still
// call the VA run through the 5-byte hook jump.
int __attribute__((thiscall)) ExecBuffer_SetAllVertexAlpha(void *execBuf, float alpha);

// CMaterialAssetRe: ONE definition in src/game/shared_structs.h (H2, session 185).

// CTextureAssetRe: ONE definition in src/game/shared_structs.h (H2, session 186).

// SAnimTexPatchNode, SModelSubNode, SModelMeshGroup, CModelAsset: one definition in
// model_asset.h (work log 11.69), included inside pack(1) as this file always saw them.
// Old names here: pExecBuf/magic/pAnimTexPatch = pExecuteBuffer/uMagicGuard/pPatches;
// wGroupsB/p4e/m_ppGroups = nNumLODs/paGroupCounts/ppGroups.
#pragma pack(push, 1)
#include "model_asset.h"
#pragma pack(pop)

// the LOD-distance threshold table (single instance at 0x005be1b8, options.cpp:357)
struct CLODThresholdTable {
    int32_t quality_preset;      // +0x00 (0 High, 1 Medium, 2 Low)
    float thr_dist_sq[4][3];     // +0x04 [category][k]; [category][2] is the cutoff
    float preset_dist[3][4][3];  // +0x34 [preset][category][k] distances (High, Medium, Low)
    int32_t lod_count;           // +0xc4 (2 by default)
    float dist_mult;             // +0xc8 (multiplier used for the last recalc)
    float unk_cc;                // +0xcc (1.0f in the ctor)
    float max_preset_dist;       // +0xd0 (max of the High table)
    float unk_d4;                // +0xd4 (2000.0f in the ctor)
    int32_t cat3_lod_count;      // +0xd8 (-1 = not used)
};
static_assert(sizeof(CLODThresholdTable) == 0xdc, "CLODThresholdTable size");
static_assert(offsetof(CLODThresholdTable, quality_preset) == 0x00, "CLODThresholdTable::quality_preset");
static_assert(offsetof(CLODThresholdTable, thr_dist_sq) == 0x04, "CLODThresholdTable::thr_dist_sq");
static_assert(offsetof(CLODThresholdTable, preset_dist) == 0x34, "CLODThresholdTable::preset_dist");
static_assert(offsetof(CLODThresholdTable, lod_count) == 0xc4, "CLODThresholdTable::lod_count");
static_assert(offsetof(CLODThresholdTable, dist_mult) == 0xc8, "CLODThresholdTable::dist_mult");
static_assert(offsetof(CLODThresholdTable, unk_cc) == 0xcc, "CLODThresholdTable::unk_cc");
static_assert(offsetof(CLODThresholdTable, max_preset_dist) == 0xd0, "CLODThresholdTable::max_preset_dist");
static_assert(offsetof(CLODThresholdTable, unk_d4) == 0xd4, "CLODThresholdTable::unk_d4");
static_assert(offsetof(CLODThresholdTable, cat3_lod_count) == 0xd8, "CLODThresholdTable::cat3_lod_count");

void __attribute__((thiscall)) CLODThresholdTable_RecalculateSquaredThresholds(CLODThresholdTable *self, float mult);

// 0x004d43c0 CMaterialAsset_FindByName: fastcall(ECX = name, EDX = list head), RET 0
// (explore.cpp:2592). Walks the +0x10 next chain strcmp-ing each node->name.
CMaterialAssetRe *__attribute__((fastcall)) CMaterialAsset_FindByName(const char *name, CMaterialAssetRe *head)
{
    // 004d43c0..004d43ca: prologue and NULL head check
    CMaterialAssetRe *node = head;
    if (node == NULL) {
        return NULL; // 004d4416..004d441c
    }
    // 004d43cc..004d4406: walk the singly-linked list at +0x10 comparing name with node->name
    do {
        if (strcmp(name, node->name) == 0) {
            return node; // 004d440f..004d4415
        }
        node = node->next;
    } while (node != NULL);
    // 004d4408..004d440e
    return NULL;
}
RE_REPLACE_SIG(0x004d43c0, CMaterialAsset_FindByName, "explore_render", "5355565785");

// 0x004d4420 CTextureAsset_FindByName: fastcall(ECX = name, EDX = list head), RET 0
// (explore.cpp:2589). Same as above over the +0x0c next chain.
CTextureAssetRe *__attribute__((fastcall)) CTextureAsset_FindByName(const char *name, CTextureAssetRe *head)
{
    // 004d4420..004d442a: prologue and NULL head check
    CTextureAssetRe *node = head;
    if (node == NULL) {
        return NULL; // 004d4476..004d447c
    }
    // 004d442c..004d4466: walk the singly-linked list at +0x0c comparing name with node->name
    do {
        if (strcmp(name, node->name) == 0) {
            return node; // 004d446f..004d4475
        }
        node = node->next;
    } while (node != NULL);
    // 004d4468..004d446e
    return NULL;
}
RE_REPLACE_SIG(0x004d4420, CTextureAsset_FindByName, "explore_render", "5355565785");

// 0x004d4480 Stream_ReadNullTerminatedString: thiscall(ECX = stream), RET 0.
// Reads chars through vtable +0x1c (index 7, 004d449b MOV EAX,[EBP] / 004d44a0
// CALL [EAX+0x1c]) into a 0x200-byte zeroed stack buffer (004d448e MOV ECX,0x80
// + 004d4499 REP STOSD), up to 0x1fe chars, notifying the read-observer array
// 0x004de290 after every non-(-1) char (004d44aa MOV EDX,1 / 004d44af MOV
// ECX,EBP / 004d44b1 CALL -> fastcall, like explore.cpp:2199). NOT TESTABLE:
// the strdup tail calls Mem_Alloc (0x00523420, 004d44da; caller ADD ESP,4 at
// 004d44ea), which needs the game CRT heap. RET (004d4511) after ADD ESP,0x200
// -> plain thiscall, no stack args.
char *__attribute__((thiscall)) Stream_ReadNullTerminatedString(void *stream)
{
    // 004d4480..004d4499: 0x200-byte stack buffer zeroed via REP STOSD (0x80 dwords)
    char buf[0x200];
    memset(buf, 0, sizeof(buf));
    int count = 0;

    // 004d449b..004d44ca: read up to 0x1fe chars via vtable +0x1c
    for (;;) {
        void **vtbl = *(void ***)stream;
        int c = ((int (__attribute__((thiscall)) *)(void *))vtbl[7])(stream);
        if (c == -1) {
            break;
        }
        CVirtualFile_NotifyReadCallbacks(stream, 1);
        if (c == -1 || c == 0) { // the c == -1 re-test IS in the asm (004d44b6 CMP EBX,-0x1 again after the notify, then 004d44bb TEST EBX,EBX)
            break;
        }
        buf[count] = (char)c;
        count++;
        if (count >= 0x1fe) {
            break;
        }
    }

    // 004d44cc..004d4511: allocate strlen(buf)+1 via Mem_Alloc and copy the string
    size_t alloc_len = strlen(buf) + 1;
    char *dst = (char *)Mem_Alloc(alloc_len);
    size_t copy_len = strlen(buf) + 1;
    memcpy(dst, buf, copy_len);
    return dst;
}
RE_REPLACE_SIG(0x004d4480, Stream_ReadNullTerminatedString, "explore_render", "81ec000200");

// 0x004d46c0 CLODThresholdTable_Ctor: thiscall(ECX = self), RET 0.
CLODThresholdTable *__attribute__((thiscall)) CLODThresholdTable_Ctor(CLODThresholdTable *self)
{
    // 004d46c0..004d46d1: fill the 0x24 floats at +0x34 with 2000.0f (0x44fa0000)
    float *tab = &self->preset_dist[0][0][0];
    for (int i = 0; i < 0x24; i++) {
        tab[i] = 2000.0f;
    }
    // 004d46d3..004d470a: initialize default fields and recalculate thresholds at 1.0f
    self->quality_preset = 0;
    self->max_preset_dist = 2000.0f;
    self->unk_d4 = 2000.0f;
    self->lod_count = 2;
    self->cat3_lod_count = -1;
    self->unk_cc = 1.0f;
    CLODThresholdTable_RecalculateSquaredThresholds(self, 1.0f);
    // 004d470f..004d4713
    return self;
}
RE_REPLACE_SIG(0x004d46c0, CLODThresholdTable_Ctor, "explore_render", "568bf157b9");

// 0x004d4720 CLODThresholdTable_InitThresholds: thiscall(ECX = self; stack:
// high[12] float*, mul_low float, mul_medium float), RET 0xc.
int __attribute__((thiscall)) CLODThresholdTable_InitThresholds(CLODThresholdTable *self, const float *high, float mul_low, float mul_medium)
{
    // 004d4720..004d4733: copy 12 floats into the High preset table at +0x34
    float *hi = &self->preset_dist[0][0][0];
    memcpy(hi, high, 12 * sizeof(float));

    // 004d4735..004d4769: find max across the 4x3 High preset table (isgreater =
    // the unordered FCOMP/TEST AH,0x41 at 004d474b..004d4758: NaN never replaces)
    self->max_preset_dist = 0.0f;
    for (int i = 0; i < 12; i++) {
        if (isgreater(hi[i], self->max_preset_dist)) {
            self->max_preset_dist = hi[i];
        }
    }

    // 004d476b..004d4789: Medium preset (+0x64) = High * mul_medium (x87 FMUL/FSTP,
    // 004d4778..004d4786: keep the product in extended precision, store once)
    for (int i = 0; i < 12; i++) {
        hi[12 + i] = (float)((long double)hi[i] * (long double)mul_medium);
    }

    // 004d478b..004d47ac: Low preset (+0x94) = High * mul_low (004d479b..004d47a9)
    for (int i = 0; i < 12; i++) {
        hi[24 + i] = (float)((long double)hi[i] * (long double)mul_low);
    }

    // 004d47ae..004d47c2: recalculate squared thresholds at 1.0f and return 1
    CLODThresholdTable_RecalculateSquaredThresholds(self, 1.0f);
    return 1;
}
RE_REPLACE_SIG(0x004d4720, CLODThresholdTable_InitThresholds, "explore_render", "538bd9568b");

// 0x004d47d0 CLODThresholdTable_SetQualityPreset: thiscall(ECX = self; stack:
// preset int), RET 4 (options.cpp:357: sites PUSH one arg, no ADD ESP).
int __attribute__((thiscall)) CLODThresholdTable_SetQualityPreset(CLODThresholdTable *self, int preset)
{
    // 004d47d0..004d47e5: store quality_preset, recalculate squared thresholds at 1.0f, return 1
    self->quality_preset = preset;
    CLODThresholdTable_RecalculateSquaredThresholds(self, 1.0f);
    return 1;
}
RE_REPLACE_SIG(0x004d47d0, CLODThresholdTable_SetQualityPreset, "explore_render", "8b44240468");

// 0x004d47f0 CLODThresholdTable_SelectLODForDistanceSq: thiscall(ECX = self;
// stack: cat int, dist_sq float), RET 8.
int __attribute__((thiscall)) CLODThresholdTable_SelectLODForDistanceSq(CLODThresholdTable *self, int cat, float dist_sq)
{
    // 004d47f0..004d480d: dist_sq beyond the cutoff thr_dist_sq[cat][2] -> -1
    // (isgreater = the unordered FLD/FCOMP/FNSTSW/TEST AH,0x41 at 004d47f5..004d4807:
    // a NaN dist_sq does NOT exceed the cutoff, it keeps walking)
    const float *thr = &self->thr_dist_sq[0][0] + 3 * cat;
    if (isgreater(dist_sq, thr[2])) {
        return -1;
    }

    // 004d4810..004d4827: pick initial LOD count (cat == 3 uses cat3_lod_count when != -1)
    int32_t left;
    if (cat == 3 && self->cat3_lod_count != -1) {
        left = self->cat3_lod_count;
    } else {
        left = self->lod_count;
    }

    // 004d4827..004d484f: step through thr_dist_sq[cat][0..1], decrementing the level
    int k = 0;
    for (;;) {
        if (!isgreater(dist_sq, thr[k])) {
            return left;
        }
        if (left <= 0) {
            return left;
        }
        k++;
        left--;
        if (k >= 2) {
            return left;
        }
    }
}
RE_REPLACE_SIG(0x004d47f0, CLODThresholdTable_SelectLODForDistanceSq, "explore_render", "578b7c2408");

// 0x004d4860 CLODThresholdTable_RecalculateSquaredThresholds: thiscall(ECX = self;
// stack: mult float), RET 4.
void __attribute__((thiscall)) CLODThresholdTable_RecalculateSquaredThresholds(CLODThresholdTable *self, float mult)
{
    // 004d4860..004d48b0: categories 0..2: cols 0..1 = (d * mult)^2, col 2 = d^2,
    // all from the ACTIVE preset row (+0x34 + 12*preset). The x87 chain FMUL, then
    // a second FMUL/FMUL for the square: keep it in (long double) so every product
    // and the FIST/FSTP rounding match the original.
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 2; j++) {
            int32_t preset = self->quality_preset;
            const float *src = &self->preset_dist[0][0][0] + 12 * preset;
            long double t = (long double)src[3 * i + j] * (long double)mult;
            self->thr_dist_sq[i][j] = (float)(t * t);
        }
        int32_t preset = self->quality_preset;
        const float *src = &self->preset_dist[0][0][0] + 12 * preset;
        long double d = (long double)src[3 * i + 2];
        self->thr_dist_sq[i][2] = (float)(d * d);
    }

    // 004d48b2..004d48d3: category 3: cols 0..2 = d^2 (never scaled by mult)
    for (int j = 0; j < 3; j++) {
        int32_t preset = self->quality_preset;
        const float *src = &self->preset_dist[0][0][0] + 12 * preset;
        long double d = (long double)src[9 + j];
        self->thr_dist_sq[3][j] = (float)(d * d);
    }

    // 004d48d5..004d48e3: store the multiplier at +0xc8
    self->dist_mult = mult;
}
RE_REPLACE_SIG(0x004d4860, CLODThresholdTable_RecalculateSquaredThresholds, "explore_render", "5355565733");

// 0x004d48f0 CModelAsset_SetAllExecuteBuffersVertexAlpha: thiscall(ECX = self;
// stack: alpha float), RET 4. NOT TESTABLE: calls ExecBuffer_SetAllVertexAlpha
// (0x004d4970, still original, COM execute-buffer work) and can show
// Stratosphere_FatalErrorBox(kStrInvalidExecBufPtr) (0x00425cb0).
// review 1126 #48 (epilogue read THIS session: 004d495a LAB: MOV EAX,1;
// 004d495f MOV [EBX+0x56],EAX; POP EBX; POP ECX; RET 4): the function RETURNS 1
// on every path (EAX set before the +0x56 store, no other RET).
int32_t __attribute__((thiscall)) CModelAsset_SetAllExecuteBuffersVertexAlpha(CModelAsset *self, float alpha)
{
    // 004d48f6: CMP word ptr [EBX + 0x8],0 / JLE 004d495a (signed > 0)
    int32_t i = 0;
    if (self->nNumLODs > 0) {
        // 004d4907..004d4955: iterate each LOD group and its slots
        do {
            SModelMeshGroup *slot = self->ppGroups[i];
            int32_t count = self->paGroupCounts[i];
            if (count > 0) {
                for (int32_t k = count; k != 0; k--, slot++) {
                    void *buf;
                    if (slot->uMagicGuard == 0x12345678u) { // valid exec-buffer handle
                        buf = slot->pExecuteBuffer;
                    } else {
                        if (slot->pExecuteBuffer != NULL) {
                            Stratosphere_FatalErrorBox(kStrInvalidExecBufPtr); // 004d492b PUSH 0x5588bc / CALL 0x00425cb0 / ADD ESP,4
                        }
                        buf = NULL;
                    }
                    // 004d493a PUSH EBP (alpha) / CALL 0x004d4970: ONE call site,
                    // both magic paths join there; ECX = buffer (thiscall), the
                    // callee RETs 4 (no caller cleanup at 004d4940).
                    ExecBuffer_SetAllVertexAlpha(buf, alpha);
                }
            }
            i++;
        } while (i < (int32_t)self->nNumLODs); // 004d494a MOVSX EAX, word [EBX+0x8] re-read every iteration
    }
    // 004d495a..0x004d4964: MOV EAX,1 doubles as the +0x56 store VALUE (004d495f)
    // and the RETURN value (004d4963 POP ECX / RET 4) - review 1126 #48.
    self->vertex_alpha_set_56 = 1;
    return 1;
}
RE_REPLACE_SIG(0x004d48f0, CModelAsset_SetAllExecuteBuffersVertexAlpha, "explore_render", "51538bd933");

// ---------------------------------------------------------------------------
// Chunk P062b (I45 2/2 first half: CFogTableManager trio + ExecBuffer alpha;
// prepared by AI Studio P062b_prep.txt, landed session 230, 2026-11-02).
// Prep names fixed toward the repo:
//  - prep CFogTableManager_SetParametersIfChanged -> the canonical
//    CFogTableManager_SetFogParametersIfChanged (that is the established name
//    of 0x004d4e30: screens.cpp:340, options.cpp:409, scriptvm.cpp:2651,
//    sky.h:373 - their RE_FUNC calls now run through the 5-byte hook jump);
//  - prep "NEW TYPE CFogTableManager" -> the struct already exists in
//    game/sky.h (global object 0x005be600 = g_FogTableManager_5be600,
//    globals.h:954). sky.h was extended with this chunk's fields; the per-TU
//    copy below is the repo convention (layouts must agree);
//  - prep g_FogLastStart / g_FogLastEnd / g_FogModeBuilt -> the canonical
//    data/globals.h:342-344 names; g_FogModeLast -> g_nFogMode_566d14
//    (scriptvm.cpp:2582). This TU does not include globals.h -> byte-identical
//    local copies (P062a convention);
//  - prep inline "call *0x005283d0" ftol asm -> ftol_orig() (line 332, the
//    same __ftol model already used by ProjectShadowVerticesToTerrain here);
//  - prep inline FCOMP/FCOM + FNSTSW blocks -> the equivalent C compares:
//    TEST AH,0x4000 tests C3 (equal OR unordered; any ORDERED difference
//      rebuilds) == C !(a < b) && !(a > b);
//    TEST AH,0x0100 tests C0 (less OR unordered; NaN clamps too)
//      == C !(a >= b).
//    (session 230 correction: an earlier translation used !(a > b) for the C3
//    test, which wrongly skipped when start/end were SMALLER than stored;
//    the 0x004d4e30 self-test caught it, asm 004d4e3a..004d4e54 re-read.)
// All four are self-tested in src/selftest/st_explore_render.cpp.

// fog globals the table build writes (canonical names, local copies)

// fog-table float constants (.rdata; read by CFogTableManager_RebuildFogTable
// / ExecBuffer_SetAllVertexAlpha)

// CFogTableManager: ONE definition in src/game/shared_structs.h (H2, session 185),
// included near the top of this file (this TU must not include sky.h - see the
// shared_structs.h header note).

void __attribute__((thiscall)) CFogTableManager_RebuildFogTable(CFogTableManager *self, int mode, float start, float end);

// 0x004d4970 ExecBuffer_SetAllVertexAlpha: thiscall(ECX = exec buffer; stack:
// alpha float), RET 4. Self-tested (fake GetExecuteData/Lock/Unlock vtable).
int __attribute__((thiscall)) ExecBuffer_SetAllVertexAlpha(void *self, float alpha)
{
    if (self == NULL) {
        return 0; // 004d4977..004d4984
    }

    // 004d4987..004d49b3: zeroed 0x30-byte D3DEXECUTEDATA with dwSize = 0x30
    // (12 dwords, the D3DExecuteDataRaw layout of scenevis.h:326), then
    // vtbl[7] GetExecuteData (CALL [EAX+0x1c])
    uint32_t exec_data[12];
    for (int i = 0; i < 12; i++) {
        exec_data[i] = 0;
    }
    exec_data[0] = 0x30;
    void **vtbl = *(void ***)self;
    HRESULT hr = ((HRESULT(__attribute__((stdcall)) *)(void *, void *))vtbl[7])(self, exec_data);
    if (hr != 0) {
        return 0;
    }

    // 004d49b6..004d49f3: vertex offset (data +0x04) and count (data +0x08);
    // D3DEXECUTEBUFFERDESC {0x14,0,0,0,NULL} (d3dcaps.h:392), vtbl[4] Lock
    uint32_t vertex_offset = exec_data[1];
    int32_t vertex_count = (int32_t)exec_data[2];
    D3DEXECUTEBUFFERDESC desc;
    desc.dwSize = 0x14;
    desc.dwFlags = 0;
    desc.dwCaps = 0;
    desc.dwBufferSize = 0;
    desc.lpData = NULL;
    hr = ((HRESULT(__attribute__((stdcall)) *)(void *, D3DEXECUTEBUFFERDESC *))vtbl[4])(self, &desc);
    if (hr != 0) {
        return 0;
    }

    // 004d49f6..004d4a08: base = lpData + vertex_offset; NULL -> return 0
    // WITHOUT calling Unlock (the branch jumps past it)
    uint8_t *base = (uint8_t *)desc.lpData + vertex_offset;
    if (base == NULL) {
        return 0;
    }

    // 004d4a0b..004d4a1c: FLD alpha; FMUL [0x0053d30c]; CALL __ftol 0x005283d0;
    // only the low byte of the result is ever stored (overflow/NaN chop =
    // ftol_orig's low qword dword, then the (uint8_t) cast below)
    int32_t ival = ftol_orig((long double)alpha * (long double)k_ExecAlphaScale);

    // 004d4a1a..004d4a45: if vertex_count > 0, overwrite the top byte of the
    // diffuse colour at +0x10 of every vertex (stride 0x20)
    if (vertex_count > 0) {
        uint32_t alpha_bits = ((uint32_t)(uint8_t)ival) << 24;
        uint32_t *col = (uint32_t *)(base + 0x10);
        for (int32_t n = vertex_count; n > 0; n--, col += 8) {
            *col = (*col & 0x00ffffffu) | alpha_bits;
        }
    }

    // 004d4a47..004d4a58: vtbl[5] Unlock (no argument), return 1
    vtbl = *(void ***)self;
    ((HRESULT(__attribute__((stdcall)) *)(void *))vtbl[5])(self);
    return 1;
}
RE_REPLACE_SIG(0x004d4970, ExecBuffer_SetAllVertexAlpha, "explore_render", "83ec44538b");

// 0x004d4e30 CFogTableManager_SetFogParametersIfChanged: thiscall(ECX = self;
// stack: mode int, start float, end float), RET 0xc (004d4e66). Canonical repo
// name of this VA (see the block comment above). Self-tested.
void __attribute__((thiscall)) CFogTableManager_SetFogParametersIfChanged(CFogTableManager *self, int mode, float start, float end)
{
    // 004d4e30..004d4e66: CMP mode (JNZ -> rebuild), then FLD/FCOMP [self+0x28]
    // and FLD/FCOMP [self+0x24], each FNSTSW/TEST AH,0x40/JZ-rebuild. TEST AH,
    // 0x40 tests C3: C3=1 means equal OR unordered -> the check continues; any
    // ORDERED difference in EITHER direction (start != fogStart, end != fogEnd)
    // rebuilds. C: skip iff !(a<b) && !(a>b) (NaN -> both false -> skip too).
    if (self->fogMode == mode && !(start < self->fogStart) && !(start > self->fogStart)
        && !(end < self->fogEnd) && !(end > self->fogEnd)) {
        return;
    }
    CFogTableManager_RebuildFogTable(self, mode, start, end); // 004d4e60 CALL 0x004d4e70
}
RE_REPLACE_SIG(0x004d4e30, CFogTableManager_SetFogParametersIfChanged, "explore_render", "8b5424048b");

// 0x004d4e70 CFogTableManager_RebuildFogTable: thiscall(ECX = self; stack:
// mode int, start float, end float), RET 0xc. Self-tested.
void __attribute__((thiscall)) CFogTableManager_RebuildFogTable(CFogTableManager *self, int mode, float start, float end)
{
    // 004d4e75..004d4e9a: store mode; table_fog_ok = (mode == 2 && +0x10 == 0 && +0x18 == 0)
    self->fogMode = mode;
    self->table_fog_ok = (mode == 2 && self->hw_table_fog == 0 && self->hw_vertex_fog == 0) ? 1 : 0;

    // 004d4e97..004d4ea2: only modes 1 and 2 rebuild the table / refresh globals
    if (mode == 1 || mode == 2) {
        // 004d4ea8..004d4ece: FLD start; FCOMP [0x0053d32c]; FNSTSW; TEST
        // AH,0x1 -> C0=1 means less OR unordered (NaN clamps too); C
        // !(a >= b) reproduces it.
        if (!(start >= k_FogFloor)) {
            start = (mode == 2) ? 680.0f : 200.0f; // 0x442a0000 / 0x43480000
        }
        // 004d4ece..004d4ef4: same C0 test on end (FCOM + FSTP ST(0))
        if (!(end >= k_FogFloor)) {
            end = (mode == 2) ? k_FogEndMode2 : k_FogEndMode1;
        }

        // 004d4ef4..004d4f13: store start, start*start, t = k_FogFloor
        self->fogStart = start;
        self->start_sq = (float)((long double)start * (long double)start);
        long double t = (long double)k_FogFloor;

        // 004d4f16..004d4f74: the 96-entry grey-ARGB walk (t walks DOWN; the
        // mode/flag re-read and the ftol are per entry)
        for (int k = 0; k < 96; k++) {
            int32_t e = ftol_orig(t * (long double)k_FogTableScale);
            if (e >= 0xff) {
                e = 0xff;
            }
            int32_t cur_mode = self->fogMode; // re-read every iteration
            if (cur_mode == 1) {
                e = 0xff - e;
            } else if (cur_mode == 2 && self->vertex_fog_flag != 0) {
                e = 0xff - e;
            }
            uint32_t a = (uint32_t)e;
            uint32_t x = (a << 8) | a;
            x = (x << 8) | a;
            t = t - (long double)k_FogTableStep;
            x = (x << 8) | a;
            self->table[k] = x;
        }

        // 004d4f78..004d4f9b: fogEnd and range_term = K / (end^2 - start^2)
        float saved_start = self->fogStart;
        self->fogEnd = end;
        long double e2 = (long double)end * (long double)end;
        long double s2 = (long double)saved_start * (long double)saved_start;
        self->range_term = (float)((long double)k_FogRangeNumer / (e2 - s2));
    }

    // 004d4fa3..004d4fdd: copy hw_fog_param4 to +0x08; fog mode/end/start globals
    self->unk_08 = self->hw_fog_param4;
    int32_t final_mode = self->fogMode;
    g_nFogMode_566d14 = final_mode;
    if (final_mode == 1 || final_mode == 2) {
        g_FogMode_00566d18 = final_mode;
        g_FogEnd_00566d10 = end;
        g_FogStart_00566d0c = start;
    }
}
RE_REPLACE_SIG(0x004d4e70, CFogTableManager_RebuildFogTable, "explore_render", "53568bf157");

// 0x004d4fe0 CFogTableManager_InitDeviceFogCaps: thiscall(ECX = self; stack:
// p1 int, device void*, p3 int, p4 int), RET 0x10. p1 never read. Self-tested
// (fake device with a vtbl[4] GetCaps).
void __attribute__((thiscall)) CFogTableManager_InitDeviceFogCaps(CFogTableManager *self, int p1, void *device, int p3, int p4)
{
    (void)p1;
    // 004d4fef..004d500e: init the flags from p3/p4 (note: hw_vertex_fog is
    // NOT cleared here, only inside the caps branch)
    self->vertex_fog_flag = 0;
    self->init_caps_p3_zero = (p3 == 0) ? 1 : 0;
    self->hw_fog_param4 = p4;
    self->hw_table_fog = 0;
    self->isHardwareFog = 0;

    if (p4 != 0) {
        // 004d5010..004d503c: device vtbl[4] GetCaps with two 0xcc-byte
        // D3DDEVICEDESC buffers (only dwSize = 0xcc pre-set)
        uint8_t desc_hw[0xcc];
        uint8_t desc_sw[0xcc];
        *(uint32_t *)desc_hw = 0xcc;
        *(uint32_t *)desc_sw = 0xcc;
        void **vtbl = *(void ***)device;
        HRESULT hr = ((HRESULT(__attribute__((stdcall)) *)(void *, void *, void *))vtbl[4])(device, (void *)desc_hw, (void *)desc_sw);
        // 004d503a..004d5067: hr == 0 and desc_hw.dwFlags (+0x04) bit 0x40
        // (D3DDD_RASTERCAPS); then dpcTriCaps.dwRasterCaps (+0x6c) bits 7/8
        if (hr == 0 && (*(uint32_t *)(desc_hw + 0x04) & 0x40u) != 0) {
            uint32_t raster = *(uint32_t *)(desc_hw + 0x6c) & 0x180u;
            uint32_t bit8 = (raster >> 8) & 1u;
            uint32_t bit7 = (raster >> 7) & 1u;
            self->isHardwareFog = (int32_t)bit8;
            self->hw_table_fog = (int32_t)bit8;
            self->hw_vertex_fog = (int32_t)bit7;
            if (bit7 != 0) {
                self->vertex_fog_flag = 1;
            }
        }
    }

    // 004d506e..004d508d: copy hw_fog_param4 and rebuild with the STORED parameters
    self->unk_08 = self->hw_fog_param4;
    CFogTableManager_RebuildFogTable(self, self->fogMode, self->fogStart, self->fogEnd);
}
RE_REPLACE_SIG(0x004d4fe0, CFogTableManager_InitDeviceFogCaps, "explore_render", "8b54240c81");

// ---------------------------------------------------------------------------
// Chunk P062c (I45 2/2 tail: model-space vertex cache; prepared by AI Studio
// P062c_prep.txt, landed session 230, 2026-11-02). Prep names fixed toward the
// repo: ModelExecSlot -> SModelMeshGroup and prep CModelAsset -> the CModelAsset
// above (P062a block), M062_EXEC_TAG -> 0x12345678u literal, M062_MSG_
// INVALID_EXEC -> kStrInvalidExecBufPtr, prep Inspector_* macros -> the
// canonical CD3DExecuteBufferInspector_* names (already rebuilt in
// renderqueue.cpp:699-702; these RE_FUNC CALLs run through the 5-byte hook
// jumps into that code), CRT_malloc/Mem_Free defines text-identical to the
// font.cpp:23 / fortfile.cpp:74 precedents. Both functions are NOT TESTABLE
// (CRT_malloc/Mem_Free on the game heap, live execute buffers): bodies verified
// instruction-for-instruction against decomp/strat_all.asm THIS session
// (004d5090..004d51c8 and 004d51d0..004d51fd dumped via asm.py; the digest
// 825 corrections - last group [count-1], old-cache free, 0x004a28d0 call -
// are in the bodies).

#define CD3DExecuteBufferInspector_Construct RE_FUNC(void (__attribute__((thiscall)) *)(void *self, void *pExecBuf), 0x004c8030)          // rebuilt (renderqueue.cpp:699); single site 004d514e PUSH buf/LEA ECX, callee RET 4
#define CD3DExecuteBufferInspector_Destruct RE_FUNC(void (__attribute__((thiscall)) *)(void *self), 0x004c8090)                          // rebuilt (renderqueue.cpp:700); sites 004d5179 and 004d51b7 (ECX = &inspector, no cleanup)
#define CD3DExecuteBufferInspector_GetTransformedVertexPosition RE_FUNC(int32_t (__attribute__((thiscall)) *)(void *self, int32_t idx, float *out3), 0x004c8360) // rebuilt (renderqueue.cpp:702); loop site 004d51a6 (PUSH out, PUSH idx, RET 8)
#define ModelInst_TransformVerticesAtIdentity RE_FUNC(void (__attribute__((thiscall)) *)(void *self), 0x004a28d0) // MOV ECX,EBP / CALL 004d5126-28: ECX-only, no cleanup -> RET 0. AI index (unverified): C3DModelInstance::TransformVerticesAtIdentity
#define CRT_malloc crt_malloc  // M124i bridge (was RE_FUNC at 0x005230f0)  // // CRT heap, PUSH/CALL + ADD ESP,4 (004d5162..68); font.cpp:23 precedent
#define Mem_Free crt_free  // M124i bridge (was RE_FUNC at 0x00523220)  // // 004d50a8 (004d51e0); accepts NULL? NO - only called when != 0 here; fortfile.cpp:74 precedent

// CModelInstance (0xFC): ONE definition in model_asset.h (included above, HC3).

// 0x004d5090 CModelInstance_CacheModelSpaceVertices: __stdcall(self), RET 4
// (004d50cf/004d5123/004d5187/004d51c8 all c20400; self at [ESP+0x20] after
// SUB ESP,0x14 + PUSH EBX/EBP). NOT TESTABLE: heap + live execute buffer.
int __stdcall CModelInstance_CacheModelSpaceVertices(CModelInstance *self)
{
    // 004d509d..004d50b6: free any prior cached array, clear +0xec/+0xf0
    if (self->cached_model_verts != NULL) {
        Mem_Free(self->cached_model_verts); // 004d50a7 PUSH / CALL 0x00523220 / ADD ESP,4
        self->cached_model_verts = NULL;
        self->cached_vert_count = 0;
    }

    // 004d50bc..004d50c4: bail out with 0 if no model asset bound
    CModelAsset *asset = self->model_asset;
    if (asset == NULL) {
        return 0;
    }

    // 004d50d2..004d50e9: LAST LOD group: count = group_slot_counts[n-1],
    // slots = group_slots[n-1] (MOVSX word +0x8, index (n<<2)-0x4)
    int32_t n = (int32_t)asset->nNumLODs; // MOVSX EAX,word ptr [ECX+0x8]
    int32_t last_count = asset->paGroupCounts[n - 1];
    SModelMeshGroup *slot = asset->ppGroups[n - 1];

    // 004d50e7..004d5114: find the first slot with a valid non-NULL execute
    // buffer (magic == 0x12345678; bad magic + non-NULL ptr -> FatalErrorBox
    // and treat as NULL). The exit test at 004d5116 is CMP EBX,ESI/JNZ with
    // EBX = slots consumed: last_count == 0 returns 0, a NEGATIVE last_count
    // falls through scanning nothing and keeps using slot[0] (EDI unchanged)
    // - reproduce with the exact i == last_count test.
    int32_t i = 0;
    void *buf = NULL;
    if (last_count > 0) {
        for (; i < last_count; i++, slot++) {
            if (slot->uMagicGuard == 0x12345678u) {
                buf = slot->pExecuteBuffer;
            } else {
                if (slot->pExecuteBuffer != NULL) {
                    Stratosphere_FatalErrorBox(kStrInvalidExecBufPtr); // 004d50fb..0x004d5105
                }
                buf = NULL;
            }
            if (buf != NULL) {
                break;
            }
        }
    }
    if (i == last_count) {
        return 0; // 004d5116 CMP EBX,ESI / 004d511a..004d5123
    }

    // 004d5126..004d5128: temporarily identity-transform the model's vertices
    ModelInst_TransformVerticesAtIdentity(self);

    // 004d512d..004d514c: re-fetch the execute buffer from the SAME slot
    // (the transform may have replaced the buffers)
    if (slot->uMagicGuard == 0x12345678u) {
        buf = slot->pExecuteBuffer;
    } else {
        if (slot->pExecuteBuffer != NULL) {
            Stratosphere_FatalErrorBox(kStrInvalidExecBufPtr); // 004d513f..004d5149
        }
        buf = NULL;
    }

    // 004d514e..004d5173: inspector over the buffer (5-dword object on the
    // frame, renderqueue.cpp:545); vertex count = insp[2]; 12 bytes per vertex
    uint32_t insp[5];
    CD3DExecuteBufferInspector_Construct(insp, buf); // ECX = insp (LEA ECX,[ESP+0x14])
    int32_t vcount = (int32_t)insp[2];               // 004d5158 MOV EBX,[ESP+0x18]
    float *verts = (float *)CRT_malloc((size_t)vcount * 12u); // LEA EDX,[EBX+EBX*2]; SHL EDX,2
    self->cached_model_verts = verts;
    if (verts == NULL) {
        CD3DExecuteBufferInspector_Destruct(insp); // 004d5175..79
        return 0;
    }

    // 004d518a..004d51b1: copy each transformed position (re-reads +0xec each
    // iteration; stride 0x0c), then destroy the inspector and return 1
    self->cached_vert_count = vcount;
    for (int32_t j = 0; j < vcount; j++) {
        CD3DExecuteBufferInspector_GetTransformedVertexPosition(
            insp, j, (float *)((uint8_t *)self->cached_model_verts + 12 * j));
    }
    CD3DExecuteBufferInspector_Destruct(insp); // 004d51b3..0x004d51b7
    return 1;
}
RE_REPLACE_SIG(0x004d5090, CModelInstance_CacheModelSpaceVertices, "explore_render", "83ec145355");

// 0x004d51d0 CModelInstance_FreeCachedModelSpaceVertices: __stdcall(self),
// RET 4 (c20400 at 004d51fd; self at [ESP+8] after PUSH ESI). NOT TESTABLE:
// calls Mem_Free on the game CRT heap.
void __stdcall CModelInstance_FreeCachedModelSpaceVertices(CModelInstance *self)
{
    // 004d51d5..004d51f2: free the cached array if present, clear +0xec/+0xf0
    if (self->cached_model_verts != NULL) {
        Mem_Free(self->cached_model_verts); // 004d51df PUSH EAX / CALL 0x00523220 / ADD ESP,4
        self->cached_model_verts = NULL;
        self->cached_vert_count = 0;
    }
}
RE_REPLACE_SIG(0x004d51d0, CModelInstance_FreeCachedModelSpaceVertices, "explore_render", "568b742408");
