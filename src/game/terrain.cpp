// Stratosphere rebuild - src/game/terrain.cpp
//
// Milestone I48 (reply decomp/aistudio_chunks/rebuild_replies/M064_reply.txt +
// M064_reply_s1.txt): the M064 ground-fog / ground-tile-map / sector-list family.
//
// Chunk 1 (PREP P064a, this session): 0x0045eec0, 0x0045efd0, 0x0045f180,
// 0x0045f1a0, 0x0045f1c0.
//   - 0x0045eec0 / 0x0045efd0 / 0x0045f180 / 0x0045f1a0 carry a differential
//     self-test in src/selftest/st_terrain.cpp (label: self-tested once it passes).
//   - 0x0045f1c0 is NOT TESTABLE (it calls the Direct3D device through the render
//     context at 0x005fd490); its body was re-read against decomp/strat_all.asm.
//
// Shared types reused, NOT redefined: CGroundVisibleSet / CGroundTileCell and the
// 0x005ac054..0x005be600 render-state globals (world.h), CFogTableManager (sky.h,
// the fog object g_GroundFogObject = 0x005be600), the x87 helpers (x87.h:
// x87_ftol == the original CALL 0x005283d0 truncating __ftol, x87_c0/x87_c0c3 ==
// the FNSTSW/TEST AH patterns).
//
// The five VAs already have world.h RE_FUNC macros (world.cpp calls 0x0045f180/
// 0x0045f1a0 through them); the #undef lines below only stop those macros from
// expanding inside the definitions that follow, exactly like world.cpp:813 does
// for GroundTile_TransformSubTiles. Callers keep going through the VA (A/B
// switchable with STRAT_RE_DISABLE).

#include "world.h"
#include "sky.h"

#include <windows.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>

#include "../core/re.h"
#include "x87.h"
#include "scenevis.h"   // CGroundTileMap (chunk 2: ctor/dtor/grid fns live here)
#include "../data/globals.h"

// ---- chunk 2 (PREP P064b) preamble ----
// CRT heap helpers, cdecl (PUSH/CALL + ADD ESP,4 at these families' sites; same
// macros as world.cpp:1460 / font.cpp:23 / explore_render.cpp:2495-2496).
#define CRT_malloc crt_malloc  // M124i bridge (was RE_FUNC at 0x005230f0)
#define Mem_Free crt_free  // M124i bridge (was RE_FUNC at 0x00523220)

// 3-dword texture-handle / blend-flag tables written by 0x0045fbd0 (asm THIS
// session, decomp/strat_all.asm:123095..123103: reads [arg3+i]/[arg4+i] via the
// SUB-then-indexed form, stores [EAX+0x5ac8d0] then [EAX+0x5ac8b0], i = 0..2);
// read back at 0x0045ff03 / 0x0045ff14 (same file, THIS session).

// ---- this TU's own render-state globals (used only by 0x0045f1c0) ----
// FCOMP [0x0053c19c] + FNSTSW/TEST AH,0x41 in 0x0045f1c0 (asm THIS session): the
// viewport-z limit; TEST AH,0x41 (C0|C3) is true for z <= limit or unordered.
// The 6 uint16 indices of the sub-tile quad handed to the device draw
// (asm THIS session: PUSH of 0x0054a770 / count 6 in 0x0045f1c0).

// 0x20-byte vertex record of the visible-set vertex buffer (world.h:91 `vb`):
// D3DTLVERTEX-like. Field identities seen in the 0x0045efd0 stores (see below).
struct GroundVertex {
    float x, y, z, rhw;     // +0x00..+0x0c
    int32_t color;          // +0x10
    int32_t specular;       // +0x14
    int32_t frameStamp;     // +0x18 (per-frame stamp, INCed in 0x0045d4e0)
    float unk1c;            // +0x1c
};
static_assert(sizeof(GroundVertex) == 0x20, "GroundVertex size");
static_assert(offsetof(GroundVertex, x) == 0x00, "GroundVertex.x");
static_assert(offsetof(GroundVertex, y) == 0x04, "GroundVertex.y");
static_assert(offsetof(GroundVertex, z) == 0x08, "GroundVertex.z");
static_assert(offsetof(GroundVertex, rhw) == 0x0c, "GroundVertex.rhw");
static_assert(offsetof(GroundVertex, color) == 0x10, "GroundVertex.color");
static_assert(offsetof(GroundVertex, specular) == 0x14, "GroundVertex.specular");
static_assert(offsetof(GroundVertex, frameStamp) == 0x18, "GroundVertex.frameStamp");

// The device draw used by 0x0045f1c0; the slot comes from the asm call site
// (vtable +0x78 of the render context object, THIS session).
typedef int32_t (__attribute__((stdcall)) *DevDrawIndexedFn)(
    void *dev, int32_t primType, int32_t vtxType, const void *verts, uint32_t numVerts,
    const uint16_t *indices, uint32_t numIndices, uint32_t flags);

#undef GroundFog_ApplyVertexFogColor
#undef GroundTileCell_TransformSingleSubTileVertex
#undef GroundVisibleSet_GetSubVertexPtr
#undef GroundVisibleSet_GetTileBaseVertexIndex
#undef GroundVisibleSet_EnsureVertexBufferCapacity

// ============================================================================
// 0x0045eec0: thiscall(ECX = fog object 0x005be600; stack: pos float[3], camera
// matrix float[16], vertex dwords), RET 0xc; EAX always 1 (tail MOV EAX,1;
// POP ESI; RET 0xc at 0x0045efbe). Self-tested (st_terrain.cpp).
//
// Gate (world.h:129-133 / this session's PREP): fogMode != 0 && hw_table_fog
// (+0x10) == 0 && table_fog_ok (+0x1c) == 0. Depth s is the camera-space Z of
// pos (column 2 of the matrix: cam[2], cam[6], cam[10], cam[14]); the fog index
// is x87_ftol((s*s - start_sq) * range_term) clamped to 0..0x5f and looks the
// colour up in the manager's 96-entry table at +0x40. Mode 2 writes specular
// (vertex +0x14), mode 1 writes color (vertex +0x10); any other non-zero mode
// writes -1/0 (0x0045efa7..0x0045efb2).
// ============================================================================
int32_t __attribute__((thiscall)) GroundFog_ApplyVertexFogColor(
    CFogTableManager *self, const float *pos, const float *cam, int32_t *out)
{
    if (self->fogMode == 0) return 1;                                   // 0x0045eec6..
    if (self->hw_table_fog != 0 || self->table_fog_ok != 0) return 1;   // +0x10 / +0x1c

    if (self->fogMode == 2 || self->fogMode == 1) {
        // 0x0045eef0..0x0045ef17 (mode 2) / 0x0045ef52..0x0045ef79 (mode 1):
        // s = (cam[6]*pos[1] + cam[10]*pos[2]) + cam[2]*pos[0] + cam[14], kept
        // 80-bit on the FPU stack; t = (s*s - start_sq) * range_term.
        const ld p6  = (ld)cam[6]  * (ld)pos[1];
        const ld p10 = (ld)cam[10] * (ld)pos[2];
        const ld p2  = (ld)cam[2]  * (ld)pos[0];
        const ld s = (p6 + p10) + p2 + (ld)cam[14];
        const ld t = (s * s - (ld)self->start_sq) * (ld)self->range_term;

        // 0x0045ef1a..0x0045ef31 / 0x0045ef7c..0x0045ef93: CALL 0x005283d0
        // (__ftol, truncating) then CMP/JL 0, CMP/JG 0x5f clamp.
        int32_t idx = x87_ftol(t);
        if (idx < 0) idx = 0;
        if (idx > 0x5f) idx = 0x5f;

        // 0x0045ef31..0x0045ef39 / 0x0045ef93..0x0045ef9b: table[+0x40] -> vertex.
        if (self->fogMode == 2) out[5] = (int32_t)self->table[idx];
        else                    out[4] = (int32_t)self->table[idx];
    } else {
        out[4] = -1;   // 0x0045efa7
        out[5] = 0;    // 0x0045efac
    }
    return 1;                                                          // 0x0045efb9..0x0045efbf
}
RE_REPLACE_SIG(0x0045eec0, GroundFog_ApplyVertexFogColor, "src/game/terrain.cpp", "568bf18b06");

// ============================================================================
// 0x0045efd0: thiscall(ECX = tile cell (CGroundTileCell: x +0x00, z +0x04);
// stack: frame stamp, sub-vertex k, camera matrix float[16], projection matrix
// float[16], out vertex), RET 0x14. Self-tested (st_terrain.cpp).
//
// Same projection as the inline blocks of GroundTile_TransformSubTiles
// (world.cpp:837..906): world (x,z) = cell + the 0x005ac068 sub-vertex offsets;
// optional vertex fog from the fixed fog object 0x005be600 (the same gate and
// table lookup as 0x0045eec0, but with only cam[2]*x + cam[10]*y + cam[14]);
// then w = m[3]*x + m[11]*y + m[15], rhw = g_GroundRecipNumerator / w kept
// 80-bit for the x store, while y and z multiply the FLOAT reload at +0x0c.
// Screen mapping g_GroundXScale/XBias/YScale/YBias with the FST-rounded store,
// and the g_GroundClampFlag/g_GroundClampMinY clamp (FCOMP + FNSTSW/TEST AH,1
// = C0: clamp for yv < min AND for unordered - world.cpp:900-905 idiom).
// ============================================================================
void __attribute__((thiscall)) GroundTileCell_TransformSingleSubTileVertex(
    const CGroundTileCell *cell, uint32_t frame, int32_t sub, const float *cam,
    const float *m, GroundVertex *out)
{
    // 0x0045efd6..0x0045efe6: skip when this frame's stamp is already on the record.
    if (out->frameStamp == (int32_t)frame) return;
    out->frameStamp = (int32_t)frame;

    // 0x0045efe9..0x0045f004: sub-tile offset + cell position (FADD [0x005ac06c+8k],
    // FADD [0x005ac068+8k] - the world.h g_GroundSubVertOfs pairs).
    const CFogTableManager *fog = (const CFogTableManager *)g_GroundFogObject;
    const ld wy = (ld)g_GroundSubVertOfs[2 * sub + 1] + (ld)cell->z;
    const ld wx = (ld)g_GroundSubVertOfs[2 * sub]     + (ld)cell->x;

    // 0x0045f007..0x0045f0c8: optional vertex fog on the fixed fog object.
    const int32_t mode = fog->fogMode;
    if (mode != 0 && fog->hw_table_fog == 0 && fog->table_fog_ok == 0) {
        if (mode == 2 || mode == 1) {
            // 0x0045f02c..0x0045f051 (mode 2) / 0x0045f079..0x0045f09e (mode 1)
            const ld c2  = (ld)cam[2]  * wx;
            const ld c10 = (ld)cam[10] * wy;
            const ld z = (c10 + c2) + (ld)cam[14];
            const ld t = (z * z - (ld)fog->start_sq) * (ld)fog->range_term;
            int32_t idx = x87_ftol(t);
            if (idx < 0) idx = 0;
            if (idx > 0x5f) idx = 0x5f;
            if (mode == 2) out->specular = (int32_t)fog->table[idx];
            else           out->color    = (int32_t)fog->table[idx];
        } else {
            out->color    = -1;   // 0x0045f0c1
            out->specular = 0;    // 0x0045f0c8
        }
    }

    // 0x0045f0cf..0x0045f0ea: w and rhw = g_GroundRecipNumerator / w (FDIVR keeps
    // the quotient extended; the store rounds it to float at +0x0c).
    const ld m3   = (ld)m[3]  * wx;
    const ld m11  = (ld)m[11] * wy;
    const ld w    = (m11 + m3) + (ld)m[15];
    const ld inv  = (ld)g_GroundRecipNumerator / w;
    out->rhw = (float)inv;

    // 0x0045f0ed..0x0045f101: x uses the 80-bit inv still on the FPU stack.
    const ld m8  = (ld)m[8] * wy;
    const ld m0  = (ld)m[0] * wx;
    const ld sxn = (m0 + m8) + (ld)m[12];
    out->x = (float)(sxn * inv);

    // 0x0045f103..0x0045f119: y and z multiply the FLOAT reload at out+0x0c
    // (FMUL [ESI+0xc]).
    const ld m1  = (ld)m[1] * wx;
    const ld m9  = (ld)m[9] * wy;
    const ld syn = (m9 + m1) + (ld)m[13];
    out->y = (float)(syn * (ld)out->rhw);

    // 0x0045f11c..0x0045f130
    const ld m2  = (ld)m[2]  * wx;
    const ld m10 = (ld)m[10] * wy;
    const ld szn = (m10 + m2) + (ld)m[14];
    out->z = (float)(szn * (ld)out->rhw);

    // 0x0045f133..0x0045f13f: screen x. The extended value of the OLD out->x is
    // loaded before the store (the PREP keeps it in `ox_loaded`).
    const ld ox = (ld)out->x;
    out->x = (float)(ox * (ld)g_GroundXScale + (ld)g_GroundXBias);

    // 0x0045f145..0x0045f179: screen y with FST store, the extended value stays
    // in ST0 for the optional clamp.
    const ld oy = (ld)g_GroundYScale * (ld)out->y + (ld)g_GroundYBias;
    out->y = (float)oy;
    if (g_GroundClampFlag != 0 && !(oy >= (ld)g_GroundClampMinY)) {
        out->y = g_GroundClampMinY;   // 0x0045f160..0x0045f172 (dword copy)
    }
}
RE_REPLACE_SIG(0x0045efd0, GroundTileCell_TransformSingleSubTileVertex, "src/game/terrain.cpp", "8b54240456");

// ============================================================================
// 0x0045f180: thiscall(self; tile_vb, k), RET 8 -> tile_vb + sub_idx[k]*32
// (world.h:146-150; size 20). Self-tested.
// ============================================================================
int32_t __attribute__((thiscall)) GroundVisibleSet_GetSubVertexPtr(
    CGroundVisibleSet *self, int32_t base, int32_t sub)
{
    // 0x0045f180..0x0045f191
    return (int32_t)((uint32_t)self->sub_idx[sub] << 5) + base;
}
RE_REPLACE_SIG(0x0045f180, GroundVisibleSet_GetSubVertexPtr, "src/game/terrain.cpp", "8b4424088b");

// ============================================================================
// 0x0045f1a0: thiscall(self; x, y), RET 8 -> ((y - min_y) * tile_row_stride
// - min_x + x) * 2 (world.h:151-154; unsigned wrap faithful). Self-tested.
// ============================================================================
int32_t __attribute__((thiscall)) GroundVisibleSet_GetTileBaseVertexIndex(
    CGroundVisibleSet *self, int32_t x, int32_t y)
{
    // 0x0045f1a0..0x0045f1ba
    uint32_t v = (uint32_t)(y - self->min_y) * (uint32_t)self->tile_row_stride;
    v = v - (uint32_t)self->min_x;
    v = v + (uint32_t)x;
    return (int32_t)(v << 1);
}
RE_REPLACE_SIG(0x0045f1a0, GroundVisibleSet_GetTileBaseVertexIndex, "src/game/terrain.cpp", "8b4424088b");

// ============================================================================
// 0x0045f1c0: stdcall(visible set a1; base a2, four sub-vertex indices a3..a6,
// rot a7), RET 0x1c (0x0045f4ba ADD ESP,0x84 + RET 0x1c, asm THIS session).
// NOT TESTABLE: it ends in `CALL dword ptr [ECX + 0x78]` at 0x0045f4b3 with
// ECX = *(void **)g_pRenderContext_5fd490 (0x0045f490/0x0045f4a0). Body re-read
// against decomp/strat_all.asm THIS session (the whole 0x0045f1c0..0x0045f4c0
// range, plus Ghidra's C, which agrees block by block).
//
// Draws the sub-tile quad (corners a3,a4,a5,a6) when at least one corner has
// z <= g_GroundZClipLimit (or is unordered): FCOMP [0x0053c19c] + FNSTSW +
// TEST AH,0x41 (x87_c0c3), JNZ into the draw block at 0x0045f26e; the fourth
// test's JZ at 0x0045f268 exits to the RET (0x0045f4b6). That limit dword is
// 0.999999f: Ghidra prints the compare against 0.999999 and the clamp writes
// the immediate 0x3f7fffef (0x0045f2c2/0x0045f2db/0x0045f2f4/0x0045f30d).
// The four 0x20-byte records are copied with MOVSD x8 to [ESP+0x14/0x34/0x54/
// 0x74] (0x0045f26e..0x0045f2af), each z is clamped when the same FCOMP test
// is FALSE, the low 6 bits of rot pick the 0x005ac0b0 UV cell (EAX = uv<<5)
// and bits 6..7 rotate which corner gets which of its four (u,v) pairs: the
// four arms at 0x0045f32f / 0x0045f386 / 0x0045f3e2 / 0x0045f43e write the
// pairs 0,1,2,3 / 3,0,1,2 / 2,3,0,1 / 1,2,3,0 into the tu/tv slots (+0x18/
// +0x1c of each copy). The device call pushes (0x0045f495..0x0045f4b2, read
// right-to-left): dev, 4, 3, &buffer, 4, 0x0054a770, 6, 8.
// ============================================================================
void __attribute__((stdcall)) GroundVisibleSet_RenderSubTileQuad(
    CGroundVisibleSet *b, int32_t base, int32_t i3, int32_t i4, int32_t i5, int32_t i6,
    uint32_t rot)
{
    // 0x0045f1c6..0x0045f20c: resolve the four corner record indices.
    const int32_t iA = b->sub_idx[i3] + base;
    const int32_t iB = b->sub_idx[i4] + base;
    const int32_t iC = b->sub_idx[i5] + base;
    const int32_t iD = b->sub_idx[i6] + base;
    const GroundVertex *vb = (const GroundVertex *)b->vb;

    // 0x0045f216..0x0045f268: skip when NO corner is inside the z limit.
    if (!x87_c0c3((ld)vb[iA].z, (ld)g_GroundZClipLimit) &&
        !x87_c0c3((ld)vb[iB].z, (ld)g_GroundZClipLimit) &&
        !x87_c0c3((ld)vb[iC].z, (ld)g_GroundZClipLimit) &&
        !x87_c0c3((ld)vb[iD].z, (ld)g_GroundZClipLimit)) {
        return;
    }

    // 0x0045f26e..0x0045f2af: copy the four records onto the stack buffer.
    uint32_t lv[4][8];
    const int32_t idx[4] = { iA, iB, iC, iD };
    for (int j = 0; j < 4; j++) {
        const uint32_t *src = (const uint32_t *)(&vb[0] + (size_t)idx[j]);
        for (int k = 0; k < 8; k++) lv[j][k] = src[k];
    }

    // 0x0045f2b1..0x0045f315: clamp each z (dword +8) to the limit's bits when
    // the FCOMP test above was false (z > limit, ordered).
    for (int j = 0; j < 4; j++) {
        if (!x87_c0c3((ld)*(const float *)&lv[j][2], (ld)g_GroundZClipLimit)) {
            lv[j][2] = 0x3f7fffefu;   // 0.999999f bit pattern, from the asm
        }
    }

    // 0x0045f315..0x0045f490: UV cell = rot & 0x3f; rot & 0xc0 rotates which
    // corner takes which of the cell's four (u,v) pairs (0: none, 0x40: 3,
    // 0x80: 2, 0xc0: 1 - the jump table / chain in the asm).
    const uint32_t uv  = rot & 0x3fu;
    const uint32_t cls = rot & 0xc0u;
    const float *T = g_GroundTileUV + uv * 8;
    int shift;
    if (cls == 0)        shift = 0;
    else if (cls == 0x40) shift = 3;
    else if (cls == 0x80) shift = 2;
    else                  shift = 1;
    for (int j = 0; j < 4; j++) {
        const int c = (j + shift) & 3;
        lv[j][6] = f2u(T[c * 2]);        // tu
        lv[j][7] = f2u(T[c * 2 + 1]);    // tv
    }

    // 0x0045f490..0x0045f4b3: the device draw (vtable slot +0x78).
    void *dev = g_pRenderContext_5fd490;
    void **vt = *(void ***)dev;
    ((DevDrawIndexedFn)vt[0x78 / 4])(dev, 4, 3, lv, 4, g_GroundQuadIndices, 6, 8);
}
RE_REPLACE_SIG(0x0045f1c0, GroundVisibleSet_RenderSubTileQuad, "src/game/terrain.cpp", "81ec840000");

// ============================================================================
// Chunk 2 (PREP P064b): visible-set maintenance + tile-map lifecycle.
//   self-tested : 0x0045f4d0, 0x0045f5f0, 0x0045fbd0, 0x0045fe70
//   NOT TESTABLE (CRT heap via Mem_Free 0x00523220 / CRT_malloc 0x005230f0):
//   0x0045f510, 0x0045f620, 0x0045f6f0, 0x0045fb90, 0x0045fe10 - verified
//   against decomp/strat_all.asm THIS session (citations in each block).
// ============================================================================

// ============================================================================
// 0x0045f4d0: thiscall(self), RET 0 (terrain_map.md:151). With vb != NULL:
// color = -1 and specular = 0 for every record up to vb_count. Self-tested.
// ============================================================================
void __attribute__((thiscall)) GroundVisibleSet_ResetVertexColors(CGroundVisibleSet *self)
{
    if (self->vb == NULL)
        return;
    GroundVertex *rec = (GroundVertex *)self->vb;
    for (int32_t i = 0; i < self->vb_count; i++) {
        rec[i].color = -1;
        rec[i].specular = 0;
    }
}
RE_REPLACE_SIG(0x0045f4d0, GroundVisibleSet_ResetVertexColors, "src/game/terrain.cpp", "8b41305733");

// ============================================================================
// 0x0045f510: thiscall(self), RET 0 (replaces the world.h callee macro at
// world.cpp:747, which keeps calling through the VA -> A/B). NOT TESTABLE:
// heap. Grow when w = max_x-min_x+1 > cached_w OR h = max_y-min_y+1 >
// cached_h: store w/h, tile_row_stride = 2w+1, row_stride2 = 2*stride,
// row_count_h2 = 2h+1, vb_count = row_count_h2*stride; free the old vb and
// CRT_malloc vb_count<<5 bytes; fill color=-1/specular=0 (skipped when the
// alloc failed) but the frameStamp-clear loop runs EVEN with a NULL vb
// (terrain_map.md:152); reset frame_stamp; re-init sub_idx[3..8].
// ============================================================================
void __attribute__((thiscall)) GroundVisibleSet_EnsureVertexBufferCapacity(CGroundVisibleSet *self)
{
    int32_t w = self->max_x - self->min_x + 1;
    int32_t h = self->max_y - self->min_y + 1;
    if (!(w > self->cached_w || h > self->cached_h))
        return;

    self->cached_w = w;
    self->cached_h = h;
    self->tile_row_stride = w * 2 + 1;
    self->row_stride2 = self->tile_row_stride * 2;
    self->row_count_h2 = h * 2 + 1;
    self->vb_count = self->row_count_h2 * self->tile_row_stride;

    Mem_Free(self->vb);
    self->vb = (uint8_t *)CRT_malloc((size_t)self->vb_count << 5);

    GroundVertex *rec = (GroundVertex *)self->vb;
    if (rec != NULL) {
        for (int32_t i = 0; i < self->vb_count; i++) {
            rec[i].color = -1;
            rec[i].specular = 0;
        }
    }
    for (int32_t i = 0; i < self->vb_count; i++)   // unguarded, as in the asm
        rec[i].frameStamp = 0;

    self->frame_stamp = 0;
    const int32_t s  = self->tile_row_stride;
    const int32_t s2 = self->row_stride2;
    self->sub_idx[3] = s;
    self->sub_idx[4] = s + 1;
    self->sub_idx[5] = s + 2;
    self->sub_idx[6] = s2;
    self->sub_idx[7] = s2 + 1;
    self->sub_idx[8] = s2 + 2;
}
RE_REPLACE_SIG(0x0045f510, GroundVisibleSet_EnsureVertexBufferCapacity, "src/game/terrain.cpp", "53568bf157");

// ============================================================================
// 0x0045f5f0: thiscall(self), RET 0 (terrain_map.md:153). Zero the frameStamp
// (+0x18) of every record up to vb_count - NO NULL check on vb - then zero
// frame_stamp (+0x2c). Self-tested.
// ============================================================================
void __attribute__((thiscall)) GroundVisibleSet_ClearVertexFrameStamps(CGroundVisibleSet *self)
{
    GroundVertex *rec = (GroundVertex *)self->vb;
    for (int32_t i = 0; i < self->vb_count; i++)
        rec[i].frameStamp = 0;
    self->frame_stamp = 0;
}
RE_REPLACE_SIG(0x0045f5f0, GroundVisibleSet_ClearVertexFrameStamps, "src/game/terrain.cpp", "8b511c5633");

// ============================================================================
// 0x0045f620: thiscall(self CGroundTileMap), RET 0, EAX = self (scenevis.h:279:
// ECX = manager+0xd78 at the call 0x004d8c09; scenevis.cpp:657 VA macro keeps
// the call A/B-able). NOT TESTABLE: heap. Allocates the visible set's
// tile-coord list (world.h CGroundTileList: 4-byte records, 0x180 cap, grow
// 0x40) with a 0x18 header + 0x600 buffer, zeroes the list of visible-set and
// map fields and returns self.
// ============================================================================
void *__attribute__((thiscall)) GroundTileMap_Ctor(CGroundTileMap *self)
{
    CGroundVisibleSet *vis = (CGroundVisibleSet *)&self->m_visSet[0];

    CGroundTileList *list = (CGroundTileList *)CRT_malloc(0x18);
    if (list != NULL) {
        uint8_t *buf = (uint8_t *)CRT_malloc(0x600);
        list->data = buf;
        if (buf != NULL) {
            list->count    = 0;
            list->stride   = 4;      // (int16 x, int16 y) pairs
            list->cap      = 0x180;
            list->grow     = 0x40;
            list->zero_new = 0;
        } else {
            Mem_Free(list);
            list = NULL;
        }
    }
    vis->list            = list;
    vis->unk_034         = 0;
    vis->vb              = NULL;
    vis->cached_h        = 0;
    vis->cached_w        = 0;
    vis->vb_count        = 0;
    vis->tile_row_stride = 0;
    vis->row_count_h2    = 0;
    vis->sub_idx[0] = 0;
    vis->sub_idx[1] = 1;
    vis->sub_idx[2] = 2;

    self->m_nHeight    = 0;
    self->m_nWidth     = 0;
    self->m_pRows18 = NULL;      // row array, filled by GroundTileMap_Ctor
    self->m_nMarkMode  = 0;
    memset(self->m_unkC8, 0, sizeof(self->m_unkC8));   // +0xc8..+0xdf
    return self;
}
RE_REPLACE_SIG(0x0045f620, GroundTileMap_Ctor, "src/game/terrain.cpp", "5356578bf1");

// ============================================================================
// 0x0045f6f0: thiscall(self), RET 0. NOT TESTABLE: heap. Whole body verified
// against the 0x0045f6f0 listing THIS session: if rows (+0x18) != NULL, loop
// y < m_nHeight (+0x14) and free (row - 4) for every non-NULL row (the whole
// `new CGroundTileCell[]` block - the original does NOT read the cookie
// first, unlike the PREP draft); then free the rows array itself and NULL
// +0x18. Then the visible set: free coord-list buffer and header (if list
// non-NULL, buffer only when non-NULL), and an UNCONDITIONAL free of vis.vb
// (+0x94). vis.list / vis.vb are not nulled - faithful.
// ============================================================================
void __attribute__((thiscall)) GroundTileMap_Dtor(CGroundTileMap *self)
{
    CGroundTileCell **rows = self->m_pRows18;
    if (rows != NULL) {
        for (int32_t y = 0; y < self->m_nHeight; y++) {
            CGroundTileCell *row = rows[y];
            if (row != NULL)
                Mem_Free((uint8_t *)row - 4);
        }
        Mem_Free(rows);
        self->m_pRows18 = NULL;
    }
    CGroundVisibleSet *vis = (CGroundVisibleSet *)&self->m_visSet[0];
    CGroundTileList *list = vis->list;
    if (list != NULL) {
        if (list->data != NULL)
            Mem_Free(list->data);
        Mem_Free(list);
    }
    Mem_Free(vis->vb);
}
RE_REPLACE_SIG(0x0045f6f0, GroundTileMap_Dtor, "src/game/terrain.cpp", "568bf1578b");

// ============================================================================
// 0x0045fb90: thiscall(self = block, flags byte at [ESP+4]), RET 4, EAX = self
// (terrain_map.md:157, size 52; body verified against the 0x0045fb90 listing
// THIS session; cookie read re-checked M144-9): bit1 of flags -> free the WHOLE
// vector block at (self - 4) and return; else bit0 -> free(self).
// M144-9: the (flags&2) leg DOES read the vector-count cookie at [self-4]
// (0045fb9b MOV ECX,[ESI-0x4] / 0045fba1 DEC ECX). ECX is never used by the
// cdecl free, but the LOAD faults when self-4 is unmapped (the 1998 binary dies
// at 0x0045fb9b before calling free), so the C++ performs the same dead read.
// ============================================================================
void *__attribute__((thiscall)) GroundTileCell_OperatorDeleteArray(void *self, uint8_t flags)
{
    if (flags & 2) {
        uint8_t *pBlk = (uint8_t *)self - 4;
        volatile uint32_t uCookie = *(const uint32_t *)pBlk;   // 0045fb9b (result unused, DEC at 0045fba1)
        (void)uCookie;
        Mem_Free(pBlk);
        return self;
    }
    if (flags & 1)
        Mem_Free(self);
    return self;
}
RE_REPLACE_SIG(0x0045fb90, GroundTileCell_OperatorDeleteArray, "src/game/terrain.cpp", "8a44240456");

// ============================================================================
// 0x0045fbd0: stdcall(a1, a2 unused, tex3, blend3), RET 0x10 (terrain_map.md:
// 158; copy-loop bytes at decomp/strat_all.asm:123095..123103 seen THIS
// session: reads [arg3+i] and [arg4+i], stores to 0x005ac8d0 then 0x005ac8b0
// for i = 0..2). Self-tested.
// ============================================================================
void __attribute__((stdcall)) GroundTileMap_SetTextureAndBlendTables(
    int32_t unused0, int32_t unused1, const uint32_t *texHandles, const uint32_t *blendFlags)
{
    (void)unused0;
    (void)unused1;
    for (int32_t i = 0; i < 3; i++) {
        g_GroundTexHandles[i] = texHandles[i];
        g_GroundBlendFlags[i] = blendFlags[i];
    }
}
RE_REPLACE_SIG(0x0045fbd0, GroundTileMap_SetTextureAndBlendTables, "src/game/terrain.cpp", "8b4c240c8b");

// ============================================================================
// 0x0045fe10: thiscall(self; 1 unused stack arg), RET 4, EAX = 1
// (terrain_map.md:160; scenevis.cpp:660 VA macro keeps the SceneVis_Destroy
// call A/B-able). NOT TESTABLE: heap. Body verified against the 0x0045fe10
// listing THIS session: row teardown identical to the dtor's first half
// (free (row-4) per non-NULL row, y < +0x14; free + NULL the row array),
// without the coord-list / vb frees; EAX = 1.
// ============================================================================
int32_t __attribute__((thiscall)) GroundTileMap_FreeTileGrid(CGroundTileMap *self, int32_t unused)
{
    (void)unused;
    CGroundTileCell **rows = self->m_pRows18;
    if (rows != NULL) {
        for (int32_t y = 0; y < self->m_nHeight; y++) {
            CGroundTileCell *row = rows[y];
            if (row != NULL)
                Mem_Free((uint8_t *)row - 4);
        }
        Mem_Free(rows);
        self->m_pRows18 = NULL;
    }
    return 1;
}
RE_REPLACE_SIG(0x0045fe10, GroundTileMap_FreeTileGrid, "src/game/terrain.cpp", "578bf98b47");

// ============================================================================
// 0x0045fe70: thiscall(self; unused, unused, mode), RET 0xc, EAX = 1
// (terrain_map.md:161; options.cpp's VA macro now spells this canonical name).
// Self-tested: store mode at m_nMarkMode (+0xc4) when it differs from it.
// ============================================================================
int32_t __attribute__((thiscall)) GroundTileMap_SetRenderMode(
    CGroundTileMap *self, int32_t unused0, int32_t unused1, int32_t mode)
{
    (void)unused0;
    (void)unused1;
    if (mode != self->m_nMarkMode)
        self->m_nMarkMode = mode;
    return 1;
}
RE_REPLACE_SIG(0x0045fe70, GroundTileMap_SetRenderMode, "src/game/terrain.cpp", "8b44240c8b");

// ============================================================================
// ---- chunk 3 (PREP P064c): 0x0045fe90 / 0x004600a0 / 0x00460280 ----
// ============================================================================

// CDynArray_InsertAt (0x00409c40): ECX = array, EDX = element pointer, stack =
// index (-1 = append), RET 4 (same macro as scenevis.cpp:684 / mpsetup.cpp:1201;
// call site 0x00460134..0x00460146 THIS session).
#define CDynArray_InsertAt \
    RE_FUNC(int32_t (__attribute__((fastcall)) *)(void *arr, const void *elem, int32_t at), \
            0x00409c40)

// Device vtable calls of 0x0045fe90 (asm THIS session): `CALL dword ptr [reg+0x5c]`
// with stack (dev, state, value) at 0x0045fec4/0045fecf/0045feda/0045ff11..0045ff4e/
// 00460038..00460059/0046006f..00460085 = SetRenderState, and `[reg+0x64]` with
// (dev, 1, handle) at 0x0045ff11 = SetTexture. dev = first stack arg of 0x0045fe90.
typedef void (__attribute__((stdcall)) *DevCall3Fn)(void *dev, uint32_t a, uint32_t b);
static void DevCall3(void *dev, uint32_t vtOff, uint32_t a, uint32_t b) {
    void **vt = *(void ***)dev;
    ((DevCall3Fn)vt[vtOff / 4])(dev, a, b);
}

// ============================================================================
// 0x0045fe90: thiscall(self, dev, cam-unused), RET 8 (0x0046008f). Self-tested
// (st_terrain.cpp M136u chunk 2: mock dev 0x5c/0x64 recorder stubs + the
// 0x0045f1c0 sub-quad fixture). Whole body
// 0x0045fe90..0x0046008f re-read against decomp/strat_all.asm THIS session:
// early-out m_nMarkMode(+0xc4)==2; m_nFlag1C(+0x1c) != 0 -> SetRenderState(0x11,1)
// (0x0045febc/0x0045fec7) then fall-through sets (0x12,1); both arms end in
// (0x04, flag?1:0) (PUSH 0 at 0x0045feb8 / PUSH 1 at 0x0045fed5). Texture/blend
// from g_GroundTexHandles/g_GroundBlendFlags[markMode] (0x0045ff03/0x0045ff14)
// with states 0x17=1, 0x07=0, 0x0e=0, 0x29=0; coord-list count NULL-guarded
// (0x0045fee6..0x0045fefb), loop signed-count-guarded (0x0045ff59 JLE). Per
// coord entry (int16 pair): cell = rows[y]+16*x, mask byte +0xc; skip 0;
// base = ((y-vis.min_y)*vis.stride - vis.min_x + x) << 1 INLINE (0x0045ff8f..
// 0x0045ff9f, not the 0x0045f1a0 call); four mask bits call 0x0045f1c0 with
// (set, base, idx triples below, rot = byte active[k]-1 via DEC AL truncation).
// Restore 0x07/0x0e/0x29 = 1, 0x17 = 4 (0x00460030..); flag1C tail re-read
// (0x0046005c) -> (0x11,2), (0x12,2), (0x04,0).
// ============================================================================
void __attribute__((thiscall)) GroundTileMap_RenderVisibleTiles(
    CGroundTileMap *self, void *dev, int32_t cam)
{
    (void)cam;                                                      // [ESP+0x24]: never read
    if (self->m_nMarkMode == 2)                                     // 0x0045fe9d
        return;
    const uint32_t anyFlag = (self->m_nFlag1C != 0) ? 1u : 0u;      // 0x0045feaa
    if (anyFlag) {
        DevCall3(dev, 0x5c, 0x11, 1);                               // 0x0045fec4
        DevCall3(dev, 0x5c, 0x12, 1);                               // 0x0045fecf
    }
    DevCall3(dev, 0x5c, 0x04, anyFlag);                             // 0x0045feb8/0x0045fed5 PUSH 0/1

    const uint32_t mode = (uint32_t)self->m_nMarkMode;              // 0x0045fedd
    CGroundTileCell **rows = self->m_pRows18;                       // 0x0045fee3 -> [ESP+0x14]
    CGroundVisibleSet *B = (CGroundVisibleSet *)&self->m_visSet[0]; // 0x0045fee9 ADD EDI,0x64
    int32_t cnt = (B->list != NULL) ? B->list->count : 0;           // 0x0045fee6/0x0045feec..fefb
    if (cnt != 0) {
        DevCall3(dev, 0x64, 1, g_GroundTexHandles[mode]);           // 0x0045ff03/0x0045ff11
        DevCall3(dev, 0x5c, 0x01, g_GroundBlendFlags[mode]);        // 0x0045ff14/0x0045ff22
        DevCall3(dev, 0x5c, 0x17, 1);                               // 0x0045ff2d
        DevCall3(dev, 0x5c, 0x07, 0);                               // 0x0045ff38
        DevCall3(dev, 0x5c, 0x0e, 0);                               // 0x0045ff43
        DevCall3(dev, 0x5c, 0x29, 0);                               // 0x0045ff4e
        const int16_t *ent = (B->list != NULL) ? (const int16_t *)B->list->data : NULL; // 0x0045ff51..
        if (cnt > 0) {                                              // 0x0045ff59 JLE
            for (int32_t rem = cnt; rem != 0; rem--, ent += 2) {    // 0x00460016..0x0046002a
                const int32_t sx = ent[0];                          // 0x0045ff6f MOVSX word
                const int32_t sy = ent[1];                          // 0x0045ff72 MOVSX word+2
                CGroundTileCell *cell =
                    (CGroundTileCell *)((uint8_t *)rows[sy] + (sx << 4)); // 0x0045ff7c..0x0045ff82
                const uint8_t mask = cell->mask;                    // 0x0045ff84 [+0xc]
                if (mask == 0)                                      // 0x0045ff89
                    continue;
                uint32_t base = (uint32_t)(sy - B->min_y) * (uint32_t)B->tile_row_stride
                              - (uint32_t)B->min_x + (uint32_t)sx;  // 0x0045ff8f..0x0045ff9d
                base <<= 1;                                         // 0x0045ff9f SHL 1
                if (mask & 0x1)                                     // 0x0045ffa1
                    GroundVisibleSet_RenderSubTileQuad(B, (int32_t)base, 0, 3, 4, 1,
                                                       (uint8_t)(cell->active[0] - 1)); // 0x0045ffab DEC AL; CALL 0x0045f1c0
                if (mask & 0x2)                                     // 0x0045ffbf
                    GroundVisibleSet_RenderSubTileQuad(B, (int32_t)base, 1, 4, 5, 2,
                                                       (uint8_t)(cell->active[1] - 1)); // 0x0045ffc5
                if (mask & 0x4)                                     // 0x0045ffdc
                    GroundVisibleSet_RenderSubTileQuad(B, (int32_t)base, 3, 6, 7, 4,
                                                       (uint8_t)(cell->active[2] - 1)); // 0x0045ffe2
                if (mask & 0x8)                                     // 0x0045fff9
                    GroundVisibleSet_RenderSubTileQuad(B, (int32_t)base, 4, 7, 8, 5,
                                                       (uint8_t)(cell->active[3] - 1)); // 0x0045ffff
            }
        }
        DevCall3(dev, 0x5c, 0x07, 1);                               // 0x00460038
        DevCall3(dev, 0x5c, 0x0e, 1);                               // 0x00460043
        DevCall3(dev, 0x5c, 0x29, 1);                               // 0x0046004e
        DevCall3(dev, 0x5c, 0x17, 4);                               // 0x00460059
    }
    if (self->m_nFlag1C != 0) {                                     // 0x0046005c reload
        DevCall3(dev, 0x5c, 0x11, 2);                               // 0x0046006f
        DevCall3(dev, 0x5c, 0x12, 2);                               // 0x0046007a
        DevCall3(dev, 0x5c, 0x04, 0);                               // 0x00460085
    }
}
RE_REPLACE_SIG(0x0045fe90, GroundTileMap_RenderVisibleTiles, "src/game/terrain.cpp", "83ec0c5355");

// ============================================================================
// 0x004600a0: thiscall(self, arg1, arg2), RET 8 (0x00460204). Self-tested
// (st_terrain.cpp M136u chunk 2: heap list/st.skip-grow arms + the
// st_world.cpp:379 fog/screen fixture for the 0x0045d5a0 callee). Whole body 0x004600a0..0x00460204 re-read against the asm THIS
// session: clear the coord CGroundTileList (zero_new(+0x14)-guarded memset of
// count*stride bytes at 0x004600b7..0x004600d5, then count=0); vis bounds reset
// min_y/min_x(+0x08/+0x04)=0x7ffffff, max_y/max_x(+0x10/+0xc)=0x80000000
// (0x004600de); double loop over the map tile range [min,max) (0x004600f4/
// 0x00460106, signed) with per-cell markMode==2 skip and re-verified range gates
// (0x0046010f..0x0046012c); append local (int16 x, int16 z) pair through
// CDynArray_InsertAt -1 (0x00460134..0x00460146); vis min_x/max_x from LOCAL x,
// min_y/max_y from LOCAL z (0x0046014b..0x00460168). rows loaded BEFORE the
// capacity call (0x0046018b), count NULL-guarded (0x00460192..0x0046019f): if
// nonzero -> EnsureVertexBufferCapacity (0x0045f510), INC vis.frame_stamp +0x2c
// with clear-stamps call on wrap to 0 (0x004601aa/0x004601b5), g_GroundClampFlag
// [0x005ac958] = 0, then per entry cell = rows[z]+16*x with
// GroundTile_TransformSubTiles(cell, x, z, arg1, arg2, vis) through the world.h
// VA macro (A/B), signed-count guard (0x004601ce JLE).
// ============================================================================
void __attribute__((thiscall)) GroundTileMap_TransformAllTilesForOverview(
    CGroundTileMap *self, int32_t arg1, int32_t arg2)
{
    CGroundVisibleSet *B = (CGroundVisibleSet *)&self->m_visSet[0];
    CGroundTileList *S = B->list;                                   // 0x004600a8
    if (S != NULL) {
        if (S->zero_new != 0) {                                     // 0x004600b7 [+0x14]
            uint8_t *p = S->data;                                   // 0x004600c1
            uint32_t n = (uint32_t)(S->count * S->stride);          // 0x004600c3 IMUL
            memset(p, 0, n);                                        // 0x004600ce STOSD/STOSB
        }
        S->count = 0;                                               // 0x004600d7
    }
    B->min_y = 0x7ffffff;                                           // 0x004600de..0x004600e6
    B->min_x = 0x7ffffff;
    B->max_y = (int32_t)0x80000000u;                                // 0x004600e9..0x004600f1
    B->max_x = (int32_t)0x80000000u;

    for (int32_t z = self->m_nMinZ; z < self->m_nMaxZ; z++) {       // 0x004600f4 (EDI, +1 @0x0046017e)
        for (int32_t x = self->m_nMinX; x < self->m_nMaxX; x++) {   // 0x00460106 (EBP, +1 @0x00460176)
            if (self->m_nMarkMode == 2)                             // 0x0046010f
                continue;
            if (x < self->m_nMinX || x >= self->m_nMaxX ||          // 0x00460118..0x0046012c
                z < self->m_nMinZ || z >= self->m_nMaxZ)
                continue;
            const int32_t xl = x - self->m_nMinX;                   // 0x00460132 ESI
            const int32_t zl = z - self->m_nMinZ;                   // 0x00460130 EDI
            int16_t el[2];
            el[0] = (int16_t)xl;                                    // 0x0046013c word [ESP+0x18],SI
            el[1] = (int16_t)zl;                                    // 0x00460141 word [ESP+0x1a],DI
            CDynArray_InsertAt(B->list, el, -1);                    // 0x00460134 ECX=[EBX]; CALL 0x00409c40
            if (xl < B->min_x) B->min_x = xl;                       // 0x0046014b
            if (xl > B->max_x) B->max_x = xl;                       // 0x00460153
            if (zl < B->min_y) B->min_y = zl;                       // 0x0046015b
            if (zl > B->max_y) B->max_y = zl;                       // 0x00460163
        }
    }

    CGroundTileCell **rows = self->m_pRows18;                       // 0x0046018b BEFORE the grow call
    int32_t cnt = (B->list != NULL) ? B->list->count : 0;           // 0x00460192..0x0046019f
    if (cnt != 0) {
        GroundVisibleSet_EnsureVertexBufferCapacity(B);             // 0x004601a5 CALL 0x0045f510
        B->frame_stamp = (uint32_t)(B->frame_stamp + 1u);           // 0x004601aa INC [+0x2c]
        if (B->frame_stamp == 0)                                    // 0x004601b1 JNZ
            GroundVisibleSet_ClearVertexFrameStamps(B);             // 0x004601b5 CALL 0x0045f5f0
        g_GroundClampFlag = 0;                                      // 0x004601ba MOV [0x005ac958],0
        const int16_t *ent = (B->list != NULL) ? (const int16_t *)B->list->data : NULL; // 0x004601c4
        if (cnt > 0) {                                              // 0x004601ce JLE
            for (int32_t rem = cnt; rem != 0; rem--, ent += 2) {    // 0x004601f7 ADD ESI,4; DEC EDI
                const int32_t sx = ent[0];                          // 0x004601df MOVSX [ESI]
                const int32_t sz = ent[1];                          // 0x004601d6 MOVSX [ESI+2]
                CGroundTileCell *cell =
                    (CGroundTileCell *)((uint8_t *)rows[sz] + (sx << 4)); // 0x004601ea/0x004601ed
                GroundTile_TransformSubTiles(cell, sx, sz, arg1, arg2, B); // 0x004601f2 CALL 0x0045d5a0
            }
        }
    }
}
RE_REPLACE_SIG(0x004600a0, GroundTileMap_TransformAllTilesForOverview, "src/game/terrain.cpp", "83ec0c8bd1");

// ============================================================================
// 0x00460280: thiscall(self = SectorListSmall header dword*), plain RET. NOT
// TESTABLE (CRT_malloc needs the heap). Body 0x00460280..0x004602b5 re-read
// against the asm THIS session: CRT_malloc(0x14); when non-NULL zero the 5
// dwords; ALWAYS set the four key slots +0x04/+0x10/+0x0c/+0x08 to 0x80008000
// (the "invalid cell" sentinel, scenevis.h:81); EAX = the block (NULL on alloc
// failure - slots still set).
// ============================================================================
void *__attribute__((thiscall)) SectorListSmall_AllocCounterBlock(uint32_t *self)
{
    uint32_t *blk = (uint32_t *)CRT_malloc(0x14);                   // 0x00460283
    if (blk != NULL) {                                              // 0x0046028d
        blk[0] = blk[1] = blk[2] = blk[3] = blk[4] = 0;             // 0x00460291..0x004602a0
    }
    self[1] = self[4] = self[3] = self[2] = 0x80008000u;            // 0x004602a3..0x004602b1
    return blk;
}
RE_REPLACE_SIG(0x00460280, SectorListSmall_AllocCounterBlock, "src/game/terrain.cpp", "568bf16a14");

// ============================================================================
// ---- chunk 3 (PREP P064d): 0x004602c0 / 0x00460450 / 0x00460470 /
//      0x004604f0 / 0x00460620  sector-list family ----
// ============================================================================
#include "containers.h"   // CDynArray (0x18) - the temp key array of the builder

// Heap/runtime callees (all cdecl; ADD ESP sizes seen at the sites below THIS
// session: Realloc ADD ESP,8 at 0x0046057c; Memmove ADD ESP,0xc at 0x004605d3;
// QSort ADD ESP,0x10 at 0x00460697).
#define CRT_realloc crt_realloc  // M124i bridge (was RE_FUNC at 0x005231c0)
#define CRT_memmove crt_memmove  // M124i bridge (was RE_FUNC at 0x00527ee0)
#define Game_QSort crt_qsort  // M124i bridge (was RE_FUNC at 0x00528530) 
// Comparator used by 0x00460689 (PUSH 0x407850 for the qsort key compare).
// M127d-4: rebuilt as a C function in d3dapp.cpp; it cannot be hooked at that VA
// (check_hooks.py rule (a): LAB_00407850 has no functions.tsv/extra_entries.tsv row),
// so every src/ caller names it. Same SUB semantics; the stride-4 keys hold the key at
// +0x00, which is what the comparator dereferences. H1: was Game_SectorKeyCmp.
int __cdecl CNetHandlerEntry_Compare(const void *a, const void *b);

// Vtables written by SectorListDynamic_Dtor (asm THIS session 0x00460456/0x00460465:
// [self] = 0x0053c1d8 while freeing, then 0x0053c1c0 = the empty/base vtable).
#define VT_SECTOR_EMPTY    0x0053c1c0u
#define VT_SECTOR_DYNAMIC  0x0053c1d8u

// Builder object (the dword view used by the SectorList fns below). Field roles:
// +0x04 key = 0x004604d9 store / 0x004606d1 store / 0x004602d4.. match sites;
// +0x14 keys array / +0x18 key count (0x004604c3/0x00460682, THIS session).
#pragma pack(push, 1)
struct SectorListBuilder {
    uint32_t unk00;        // +0x00 (vtable in the SectorListDynamic view)
    uint32_t key;          // +0x04 (0x80008000 = invalid sentinel)
    uint32_t unk08[3];     // +0x08..+0x13
    uint32_t *keys;        // +0x14
    int32_t nKeys;         // +0x18
};
#pragma pack(pop)
static_assert(sizeof(SectorListBuilder) == 0x1c, "SectorListBuilder size");
static_assert(offsetof(SectorListBuilder, key) == 0x04, "SectorListBuilder::key");
static_assert(offsetof(SectorListBuilder, keys) == 0x14, "SectorListBuilder::keys");
static_assert(offsetof(SectorListBuilder, nKeys) == 0x18, "SectorListBuilder::nKeys");

// ============================================================================
// 0x004602c0: thiscall(self = uint32_t[5] key slots, int32_t cnt[5] counters,
// key), RET 8. Self-tested (st_terrain.cpp). Body 0x004602c0..0x0046035e re-read
// against the asm at the PREP step and exercised by the 500-case differential
// test: NULL cnt -> 0; key matches self[1..4] -> cnt[1..4]++ -> 1; else cnt[0]==0
// -> self[1]=key,cnt0++ -> 1; cnt0<4 -> self[1+cnt0]=key,cnt0++ -> 1; else 0.
// ============================================================================
int32_t __attribute__((thiscall)) SectorListSmall_AddOrIncrementSector(
    uint32_t *self, int32_t *cnt, int32_t key)
{
    if (cnt == NULL)                                          // 0x004602c5
        return 0;
    if (key == (int32_t)self[1]) { cnt[1]++; return 1; }      // 0x004602d4
    if (key == (int32_t)self[2]) { cnt[2]++; return 1; }      // 0x004602e8
    if (key == (int32_t)self[3]) { cnt[3]++; return 1; }      // 0x004602fd
    if (key == (int32_t)self[4]) { cnt[4]++; return 1; }      // 0x00460312
    const int32_t n = cnt[0];                                 // 0x00460327
    if (n == 0) {
        self[1] = (uint32_t)key;                              // 0x0046032e
        cnt[0]++;
        return 1;
    }
    if (n < 4) {
        self[1 + n] = (uint32_t)key;                          // 0x00460342
        cnt[0]++;
        return 1;
    }
    return 0;                                                 // 0x00460355
}
RE_REPLACE_SIG(0x004602c0, SectorListSmall_AddOrIncrementSector, "src/game/terrain.cpp", "568b742408");

// ============================================================================
// 0x00460450: thiscall(self), plain RET. NOT TESTABLE (frees the +0x14 key array
// through Mem_Free). Body 0x00460450..0x0046046c re-read against the asm THIS
// session: [self+0x00] = 0x0053c1d8, Mem_Free([self+0x14]) UNCONDITIONALLY (a
// NULL member is a no-op), [self+0x00] = 0x0053c1c0.
// ============================================================================
void __attribute__((thiscall)) SectorListDynamic_Dtor(uint32_t *self)
{
    self[0] = VT_SECTOR_DYNAMIC;                              // 0x00460456
    Mem_Free((void *)(uintptr_t)self[5]);                     // 0x0046045c PUSH [ESI+0x14]
    self[0] = VT_SECTOR_EMPTY;                                // 0x00460465
}
RE_REPLACE_SIG(0x00460450, SectorListDynamic_Dtor, "src/game/terrain.cpp", "568bf18b46");

// ============================================================================
// 0x00460470: thiscall(self), plain RET, EAX = the new temp CDynArray (8-byte
// {key,count} entries) or NULL. NOT TESTABLE (CRT heap). Body 0x00460470..
// 0x004604e5 re-read against the asm THIS session: CRT_malloc(0x18); when it
// succeeds CRT_malloc(0x80) and store tmp->data UNCONDITIONALLY (0x0046049a),
// buffer failure -> Mem_Free(tmp), tmp=NULL; success fields count=0, elemSize=8,
// cap=0x10, grow=8, zeroNew=0 (0x004604ab..); then old keys freed + NULLed
// (0x004604c3..), self->key = 0x80008000 (0x004604d9), return tmp.
// ============================================================================
CDynArray *__attribute__((thiscall)) SectorListBuilder_BeginBuild(SectorListBuilder *self)
{
    CDynArray *tmp = (CDynArray *)CRT_malloc(0x18);           // 0x00460477
    if (tmp == NULL) {
        tmp = NULL;                                           // 0x00460487
    } else {
        void *buf = (void *)CRT_malloc(0x80);                 // 0x00460490
        tmp->pData = buf;                                     // 0x0046049a store before the guard
        if (buf == NULL) {
            Mem_Free(tmp);                                    // 0x0046049f
            tmp = NULL;                                       // 0x004604a7
        } else {
            tmp->nCount = 0;                                  // 0x004604b0
            tmp->nElemSize = 8;                               // 0x004604b3
            tmp->nCapacity = 0x10;                            // 0x004604b6
            tmp->nGrowBy = 8;                                 // 0x004604bd
            tmp->bZeroInit = 0;                               // 0x004604c0
        }
    }
    if (self->keys != NULL) {                                 // 0x004604c3
        Mem_Free(self->keys);                                 // 0x004604cb
        self->keys = NULL;                                    // 0x004604d3
        self->nKeys = 0;                                      // 0x004604d6
    }
    self->key = 0x80008000u;                                  // 0x004604d9
    return tmp;                                               // 0x004604e0
}
RE_REPLACE_SIG(0x00460470, SectorListBuilder_BeginBuild, "src/game/terrain.cpp", "5356578bf9");

// ============================================================================
// 0x004604f0: stdcall(CDynArray *arr, int32_t key), RET 8, returns 1 on
// success. NOT TESTABLE (CRT_realloc on the grow path). Body 0x004604f0..
// 0x00460619 re-read against the asm THIS session: linear scan of count entries
// (guard 0x004604fa/0x00460505; signed count test 0x0046051a) - match:
// entry[1]++ (INC [EAX] 0x00460531), return 1 (also from the carried found-flag
// exits at 0x0046060d); no match: arr==NULL -> 0 (0x00460551); count==cap ->
// Realloc(elemSize*(cap+grow)) (0x00460561..0x00460577), NULL -> 0, store data
// + cap (0x0046058d/8f), zero tail iff zero_new (0x00460592..); shift the
// (count-oldCount) tail entries +elemSize through memmove 0x00527ee0 when > 0
// (0x004605c3..); copy the stack pair {key,1} elemSize bytes (0x004605d9);
// count = oldCount+1 (0x004605eb); return 1.
// ============================================================================
int32_t __attribute__((stdcall)) SectorListBuilder_AddSectorKey(CDynArray *arr, int32_t key)
{
    int32_t found = 0;                                        // ECX carried through the scan
    if (arr != NULL) {
        int32_t *ent = (int32_t *)arr->pData;                 // 0x00460503 (NULL-data fault kept)
        const int32_t cnt = arr->nCount;                      // 0x00460509
        for (int32_t i = 0; i < cnt && !found; i++) {         // 0x0046051f..0x00460539
            if (ent[i * 2] == key) {
                ent[i * 2 + 1]++;                             // 0x00460531 INC [EAX]
                found = 1;
            }
        }
    }
    if (found)
        return 1;                                             // 0x0046053b/0x0046060d
    if (arr == NULL)                                          // 0x00460543/0x00460551
        return 0;

    const int32_t oldCount = arr->nCount;                     // 0x00460557
    if (oldCount == arr->nCapacity) {                         // 0x0046055d/0x0046055f
        const int32_t oldBytes = arr->nElemSize * arr->nCapacity;   // 0x00460569
        const int32_t newBytes = (arr->nCapacity + arr->nGrowBy) * arr->nElemSize; // 0x0046056c/056e
        void *p = CRT_realloc(arr->pData, (size_t)newBytes); // 0x00460577
        if (p == NULL)                                        // 0x00460583
            return 0;                                         // 0x00460601
        arr->pData = p;                                       // 0x0046058d
        arr->nCapacity = arr->nCapacity + arr->nGrowBy;       // 0x0046058b/0x0046058f
        if (arr->bZeroInit != 0) {                            // 0x00460592
            uint8_t *q = (uint8_t *)p + oldBytes;             // 0x0046059b
            int32_t z = newBytes - oldBytes;                  // 0x0046059e
            for (int32_t i = 0; i < z; i++)
                q[i] = 0;                                     // 0x004605a7 STOSD/STOSB
        }
    }

    uint8_t *dst = (uint8_t *)arr->pData + oldCount * arr->nElemSize; // 0x004605b0..0x004605ba
    const int32_t tail = arr->nCount - oldCount;              // 0x004605bc/0x004605bf
    if (tail > 0)                                             // 0x004605c3
        CRT_memmove(dst + arr->nElemSize, dst, (size_t)(tail * arr->nElemSize)); // 0x004605ce
    uint32_t entry[2];                                        // stack pair (0x00460545/0x00460549)
    entry[0] = (uint32_t)key;
    entry[1] = 1u;
    const uint8_t *src = (const uint8_t *)entry;              // 0x004605d9 LEA ESI,[ESP+0x10]
    for (int32_t i = 0; i < arr->nElemSize; i++)              // 0x004605e2 MOVSD/MOVSB
        dst[i] = src[i];
    arr->nCount = oldCount + 1;                               // 0x004605eb
    return 1;                                                 // 0x004605f2
}
RE_REPLACE_SIG(0x004604f0, SectorListBuilder_AddSectorKey, "src/game/terrain.cpp", "83ec08538b");

// ============================================================================
// 0x00460620: thiscall(self, CDynArray *src), RET 4. NOT TESTABLE (heap: keys
// alloc, qsort, frees of src->data and src). Body 0x00460620..0x004606f3
// re-read against the asm THIS session: n = src ? src->count : 0, return when
// 0 (0x0046063c); self->keys = CRT_malloc(n*4) (0x0046064a), return when NULL
// (0x00460657); copy src->data entries[i*2] into keys[i] (0x0046066f, stride 8);
// self->nKeys = n (0x00460682); qsort(keys, n, 4, cmp 0x00407850) (0x00460692);
// best = argmax of entries[i*2+1] starting i=1, STRICT > (0x004606aa JLE keeps
// the first max); self->key = entries[best*2] (0x004606cb/06d1, stored even when
// ... src is non-NULL here since n>0); then src != NULL: free(data) if non-NULL,
// free(src) (0x004606d6..06eb).
// ============================================================================
void __attribute__((thiscall)) SectorListBuilder_FinalizeAndSort(
    SectorListBuilder *self, CDynArray *src)
{
    int32_t n = (src != NULL) ? src->nCount : 0;              // 0x0046062b..0x0046063a
    if (n == 0)                                               // 0x0046063c
        return;
    self->keys = (uint32_t *)CRT_malloc((size_t)n * 4);       // 0x00460642..0x00460652
    if (self->keys == NULL)                                   // 0x00460657
        return;
    const uint32_t *entries = (src != NULL) ? (const uint32_t *)src->pData : NULL; // 0x0046065d
    for (int32_t i = 0; i < n; i++)                           // 0x0046066b JLE
        self->keys[i] = entries[i * 2];                       // 0x00460672/0x00460677 stride 8
    self->nKeys = n;                                          // 0x00460682
    if (self->keys != NULL)                                   // 0x00460685 (always true here)
        Game_QSort(self->keys, (size_t)n, 4, CNetHandlerEntry_Compare); // 0x00460689..0x00460692

    int32_t best = 0;                                         // 0x0046069f EDI = best index
    if (n > 1) {                                              // 0x004606a3 JLE
        for (int32_t i = 1; i < n; i++) {                     // 0x004606bb..0x004606c1
            if ((int32_t)entries[i * 2 + 1] > (int32_t)entries[best * 2 + 1]) { // 0x004606aa JLE keeps first
                best = i;                                     // 0x004606b2/0x004606b4
            }
        }
    }
    self->key = entries[best * 2];                            // 0x004606cb/0x004606d1

    if (src != NULL) {                                        // 0x004606cf
        if (src->pData != NULL)                               // 0x004606d8
            Mem_Free(src->pData);                             // 0x004606dd
        Mem_Free(src);                                        // 0x004606e6
    }
}
RE_REPLACE_SIG(0x00460620, SectorListBuilder_FinalizeAndSort, "src/game/terrain.cpp", "5153555657");

// ============================================================================
// ---- chunk 4 (PREP P064e): 0x00460750 ----
// ============================================================================

// Game heap allocator, cdecl (PUSH size / ADD ESP,4 at 0x00460760, 0x00460791
// and 0x004607f5, read THIS session).
#define Mem_Alloc crt_operator_new  // M124i bridge (was RE_FUNC at 0x00523420)

// Vtable of the small (<= 4 key) sector list, stored by 0x00460750 at
// 0x004607a0 (read THIS session). Its slot +0x14 (dword at 0x0053c214 =
// 0x00460bb0, read_memory THIS session) is SectorListSmall_SetSectorAt
// (canonical name; asm 0x00460bb0..0x00460bcc THIS session):
//   thiscall(int32_t index, uint32_t value): if (index == 0) self[1] = value;
//   else self[index + 1] = value; RET 0x8 - the callee pops the two pushes of
//   0x004607de/0x004607df (the caller goes straight to MOV ECX,[EBX+0x18] at
//   0x004607e3, no ADD ESP).
#define VT_SECTOR_SMALL 0x0053c200u

// ============================================================================
// 0x00460750: thiscall(self = SectorListBuilder *), plain RET; Self-tested
// (st_terrain.cpp M136u chunk 2: heap object read back via st.ret + crt_free).
// Body
// 0x00460750..0x0046087f re-read against the asm THIS session. Builds the
// sector-list object that fits the builder's key count self->nKeys (+0x18):
//  nKeys < 1  -> "empty" list, 8 bytes (0x0046075e..0x00460789):
//               [0] = 0x0053c1c0, [1] = self->key.
//  nKeys <= 3 -> "small" list, 0x14 bytes (0x0046078f..0x004607f2):
//               [0] = 0x0053c200, [1] = self->key, [2..4] = 0x80008000,
//               then i = 0..nKeys-1 calls vtable slot +0x14 with (i + 1,
//               keys[i]), which writes keys[i] into [i + 2] (slot [1] keeps
//               the sentinel - the setter is never called with index 0 here).
//  nKeys >= 4 -> "dynamic" list, 0x1c bytes (0x004607f3..0x0046087f):
//               [0] = 0x0053c1d8, [2..4] = 0x80008000, [5] = 0 (key array),
//               [6] = 0 (count), [1] = self->key; then the original frees [5]
//               when non-NULL (0x00460831..0x00460847 - always 0 because of the
//               store above, the check is kept), and when nKeys * 4 != 0 it
//               CRT_mallocs that many bytes and stores them into [5]
//               UNCONDITIONALLY (0x00460859 before the NULL test); only on
//               success [6] = nKeys and the keys are copied (0x00460870 REP
//               MOVSD + 0x00460877 REP MOVSB = nKeys * 4 bytes = memcpy).
// Every allocation failure returns NULL. Callers 0x0049f0bd / 0x0049f308.
// ============================================================================
void *__attribute__((thiscall)) SectorListBuilder_CreateOptimalSectorList(
    SectorListBuilder *self)
{
    const int32_t n = self->nKeys;                            // 0x00460755

    if (n < 1) {                                              // 0x00460759/0x0046075c
        uint32_t *o = (uint32_t *)Mem_Alloc(8);               // 0x0046075e..0x00460760
        if (o == NULL)
            return NULL;                                      // 0x00460774..0x0046077e
        o[0] = VT_SECTOR_EMPTY;                               // 0x0046076c
        o[1] = self->key;                                     // 0x0046077f
        return o;
    }

    if (n >= 4) {                                             // 0x0046078a/0x0046078d
        uint32_t *o = (uint32_t *)Mem_Alloc(0x1c);            // 0x004607f3..0x004607f5
        if (o == NULL)
            return NULL;                                      // 0x00460821..0x0046082d
        o[0] = VT_SECTOR_DYNAMIC;                             // 0x00460808
        o[4] = 0x80008000u;                                   // 0x0046080e
        o[3] = 0x80008000u;                                   // 0x00460811
        o[2] = 0x80008000u;                                   // 0x00460814
        o[5] = 0;                                             // 0x00460817
        o[6] = 0;                                             // 0x0046081a
        o[1] = self->key;                                     // 0x0046083c
        if (o[5] != 0)                                        // 0x0046083a (dead: set to 0 above)
            Mem_Free((void *)(uintptr_t)o[5]);                // 0x00460841..0x00460842
        const size_t byteCount = (size_t)n * 4;               // 0x00460837 SHL ESI,0x2
        if (byteCount != 0) {                                 // 0x0046084a
            uint32_t *arr = (uint32_t *)CRT_malloc(byteCount);// 0x0046084e..0x0046084f
            o[5] = (uint32_t)(uintptr_t)arr;                  // 0x00460859 (before the test)
            if (arr != NULL) {
                o[6] = (uint32_t)n;                           // 0x00460867
                memcpy(arr, self->keys, byteCount);           // 0x00460870 f3a5 / 0x00460877 f3a4
            }
        }
        return o;
    }

    // 1 <= nKeys <= 3: the small list
    uint32_t *sm = (uint32_t *)Mem_Alloc(0x14);               // 0x0046078f..0x00460791
    if (sm == NULL)
        return NULL;                                          // 0x004607bb..0x004607c7
    sm[0] = VT_SECTOR_SMALL;                                  // 0x004607a0
    sm[1] = self->key;                                        // 0x004607a6
    sm[4] = 0x80008000u;                                      // 0x004607ae
    sm[3] = 0x80008000u;                                      // 0x004607b1
    sm[2] = 0x80008000u;                                      // 0x004607b4
    for (int32_t i = 0; i < n; i++) {                         // 0x004607cb..0x004607ea
        const uint32_t *vt = (const uint32_t *)sm[0];         // 0x004607d4 MOV EDX,[EDI]
        // SectorListSmall_SetSectorAt(i + 1, keys[i]) -> sm[i + 2] = keys[i]
        ((void (__attribute__((thiscall)) *)(uint32_t *, int32_t, uint32_t))
            vt[0x14 / 4])(sm, i + 1, self->keys[i]);          // 0x004607de..0x004607e0
    }
    return sm;
}
RE_REPLACE_SIG(0x00460750, SectorListBuilder_CreateOptimalSectorList,
               "src/game/terrain.cpp", "538bd95556");

// ============================================================================
// ---- chunk 5 (PREP P064f / P064g): 0x0045f770, 0x0045fc10 ----
// ============================================================================

// Tile-map image record used by the TileMapImage family at 0x00460cd0..0x00461030
// (docs/subsystems/terrain_map.md:179-185; the family itself is NOT rebuilt here).
// Layout verified against the TileMapImage_LoadFromFile 0x00460cd0 listing THIS
// session: the blockSize arg is stored at +0x00 (0x00460cdc), +0x14 is zeroed on
// entry (0x00460ce2), width/height come from the int16 header
// (0x00460d39/0x00460d46 MOVSX -> 0x00460d40/0x00460d4b), cols = width / blockSize
// and rows = height / blockSize (IDIV 0x00460d44 / 0x00460d54) and
// data = CRT_malloc(width * height) (0x00460d68 / 0x00460d74, stored +0x14 at
// 0x00460d80 before the NULL test).
struct TileMapImage {
    int32_t blockSize;   // +0x00
    int32_t width;       // +0x04 pixels
    int32_t height;      // +0x08 pixels
    int32_t cols;        // +0x0c = width / blockSize
    int32_t rows;        // +0x10 = height / blockSize
    uint8_t *data;       // +0x14 width * height bytes, NULL when not loaded
};
static_assert(sizeof(TileMapImage) == 0x18, "TileMapImage size");
static_assert(offsetof(TileMapImage, blockSize) == 0x00, "TileMapImage::blockSize");
static_assert(offsetof(TileMapImage, width) == 0x04, "TileMapImage::width");
static_assert(offsetof(TileMapImage, height) == 0x08, "TileMapImage::height");
static_assert(offsetof(TileMapImage, cols) == 0x0c, "TileMapImage::cols");
static_assert(offsetof(TileMapImage, rows) == 0x10, "TileMapImage::rows");
static_assert(offsetof(TileMapImage, data) == 0x14, "TileMapImage::data");

// The TileMapImage methods (family 0x00460cd0..0x00461130) are REBUILT below
// (I49/M065 chunk 1, session 255); the callers in 0x0045f770 / 0x0045fc10 keep
// the same call spellings (thiscall ECX = &image, RET 8/0xc/0/0/0xc/0xc/4 - all
// confirmed against the asm of the replaced functions THIS session).

// Stream I/O helpers for this batch (call shapes from the 0x00460900/0x00460cd0/
// 0x00461030 listings THIS session): CVirtualFile vtable slot +0x20 =
// read(buf,size,count) thiscall (0x00460d22 CALL dword [EDX+0x20], no caller ADD
// ESP), slot +0x2c = write (0x004610a6 CALL [EAX+0x2c]); VFS_Notify* are fastcall
// ECX=file, EDX=result-count, run after EVERY read/write (0x00460d27-0x00460d2b
// CALL 0x004de290 after reads, 0x004610ab-0x004610af CALL 0x004de2c0 after
// writes). OpenFileAuto 0x004dbcf0 / CloseAndDestroyFile 0x004dbd80 are
// thiscall(ECX = CFileManager singleton); Close takes the ADDRESS of the file
// slot (0x00460de0 LEA EAX,[ESP+0x1c]; PUSH EAX; MOV [ESP+0x20],EBP).
#include "../data/globals.h"   // g_pFileManager_5eaec0 (globals.h:1132)
#define VFS_Open RE_FUNC(void *(__attribute__((thiscall)) *)(void *, const char *, const char *, const char *, int32_t), 0x004dbcf0) // H1: was VFS_Open
#define VFS_CloseFile RE_FUNC(void (__attribute__((thiscall)) *)(void *, void **), 0x004dbd80)
#define VFS_NotifyRead RE_FUNC(void (__attribute__((fastcall)) *)(void *file, int32_t n), 0x004de290)
#define VFS_NotifyWrite RE_FUNC(void (__attribute__((fastcall)) *)(void *file, int32_t n), 0x004de2c0)

// Tilemap.cpp source/mode strings (0x0054a798 read via Ghidra read_memory THIS
// session = "C:\strat\strat\jsource\Tilemap.cpp"; the rb/wb mode globals are
// modelmgr.cpp's 0x005414a4/0x005414cc; pushed at 0x00460cfa/0x00460cff and
// 0x00461050/0x00461055).

static int32_t VFile_Read(void *file, void *buf, int32_t size, int32_t count)
{
    void **vt = (void **)*(void **)(uintptr_t)file;  // vtable ptr at file+0 (0x00460d14 MOV EDX,[EBP])
    return ((int32_t (__attribute__((thiscall)) *)(void *, void *, int32_t, int32_t))vt[8])(file, buf, size, count);
}

static int32_t VFile_Write(void *file, const void *buf, int32_t size, int32_t count)
{
    void **vt = (void **)*(void **)(uintptr_t)file;
    return ((int32_t (__attribute__((thiscall)) *)(void *, const void *, int32_t, int32_t))vt[11])(file, buf, size, count);
}

// 0x00460e40: thiscall(self, width, height, blockSize), RET 0xc. Stores the three
// dims, cols = width/blockSize (IDIV 0x00460e56) and rows = height/blockSize
// (IDIV 0x00460e6a) as signed truncating quotients, then the odd but real
// free(NULL) (PUSH 0x0 at 0x00460e53 -> CALL 0x00523220), data = malloc(w*h)
// stored at +0x14 BEFORE the NULL test (0x00460e92) and memset to 0 when
// non-NULL (STOSD/STOSB 0x00460ea5/0x00460eac). Returns self (0x00460eae).
// ORDER MATTERS on the blockSize == 0 path (M136u c3 self-test, session 535):
// the asm faults at the FIRST IDIV (0x00460e56) after only the +4 = width
// store at 0x00460e50 - +8/+0/+0x14/+0xc are NOT yet written - so the divide
// must precede those stores in the C (the self-test compares the pre-fault
// buffer; the mirror's original grouping of all stores first FAILED case 5).
TileMapImage *__attribute__((thiscall)) TileMapImage_Allocate(TileMapImage *self, int32_t width, int32_t height, int32_t blockSize)
{
    self->width = width;                          // 0x00460e50
    // The FIRST divide must be an observable instruction: SIGFPE is not an
    // event C++ can see, so g++ moved the constant +0x14 store AND the +8 =
    // height store across a plain `width / blockSize` (self-test 0x00460e40
    // case 5, session 535: 1998 faults at the IDIV 0x00460e56 with ONLY +4
    // written). This block reproduces 0x00460e55/56 (99 CDQ, F7FF IDIV EDI):
    // EAX = width in / quotient out, EDX = sign-extension/remainder (unused,
    // as in 1998), and volatile + "memory" pins every store below this side of
    // the trap (same tool class as the x87 asm blocks in d3dapp.cpp).
    int32_t cols = width;                         // EAX at 0x00460e55
    __asm__ volatile("cdq\n\tidivl %1" : "+a"(cols) : "rm"(blockSize) : "edx", "cc", "memory");
    self->height = height;                        // 0x00460e58
    self->blockSize = blockSize;                  // 0x00460e5b
    self->data = NULL;                            // 0x00460e5d
    self->cols = cols;                            // 0x00460e64
    int32_t rows = height / blockSize;            // 0x00460e67/6a (same divisor: cannot trap now)
    self->rows = rows;                            // 0x00460e6c
    Mem_Free(NULL);                               // 0x00460e53 PUSH / 0x00460e6f CALL, faithful
    self->data = (uint8_t *)CRT_malloc((size_t)(uint32_t)(self->width * self->height));
    if (self->data != NULL)
        memset(self->data, 0, (size_t)(uint32_t)(self->width * self->height));
    return self;
}
RE_REPLACE_SIG(0x00460e40, TileMapImage_Allocate, "src/game/terrain.cpp", "8b44240456");

// 0x00460ec0: thiscall(self), RET 0. Free +0x14 and clear it. EAX ends as the OLD
// data pointer (0x00460ec3 loads it and the free call leaves it); every caller
// ignores the return.
void __attribute__((thiscall)) TileMapImage_Free(TileMapImage *self)
{
    Mem_Free(self->data);                         // 0x00460ec7 CALL 0x00523220
    self->data = NULL;                            // 0x00460ecf
}
RE_REPLACE_SIG(0x00460ec0, TileMapImage_Free, "src/game/terrain.cpp", "568bf18b46");

// 0x00460ee0: thiscall(self), RET 0. No-op when data NULL (0x00460ee6) or when
// width*height <= 0 (0x00460ef3 JLE); re-reads self+0x14 every iteration
// (0x00460ef5) and maps each zero byte to 1 (0x00460efa-0x00460f01).
void __attribute__((thiscall)) TileMapImage_ReplaceZeroBytesWithOne(TileMapImage *self)
{
    if (self->data == NULL)
        return;
    int32_t n = self->width * self->height;       // IMUL 0x00460eed
    for (int32_t i = 0; i < n; i++) {
        uint8_t *p = self->data + i;
        if (*p == 0)
            *p = 1;
    }
}
RE_REPLACE_SIG(0x00460ee0, TileMapImage_ReplaceZeroBytesWithOne, "src/game/terrain.cpp", "8b41145685");

// 0x00460f10: thiscall(self, blockX, blockY, out), RET 0xc. data NULL ->
// memset(out, 0, B*B) (0x00460f1b-0x00460f32) and return. Else signed-IDIV wraps
// the block corner: start = (blockX % cols + (blockY % rows) * width) * blockSize
// (IDIV rows 0x00460f42, IDIV cols 0x00460f4e, LEA/IMUL 0x00460f51-0x00460f5c);
// remainder semantics match C++11 %. The outer loop is NOT a plain `r < B`
// (142-fix-7, twin of the 127i-26 WriteBlock fix): 0x00460f53 LEA EBP,[ESI+EBX]
// computes rowStart + blockSize WRAPPING, 0x00460f5f CMP ESI,EBP / JGE 0x00460f90
// skips the whole copy when rowStart >= that sum (B <= 0 OR a signed overflow of
// rowStart + B on a fuzzed struct - the c1_deep sweep repro 00460f10.json), and
// the row count (SUB EBP,ESI 0x00460f63, DEC/JNZ 0x00460f8d-8e) is
// (uint32_t)B iterations. The inner copy re-loads self->data per byte
// (MOV EBX,[ECX+0x14] 0x00460f71) and B per byte (MOV EBX,[ECX] 0x00460f7e);
// rows advance src by (width - B) between blocks (0x00460f84-0x00460f8b).
void __attribute__((thiscall)) TileMapImage_ReadBlock(TileMapImage *self, int32_t blockX, int32_t blockY, uint8_t *out)
{
    int32_t B = self->blockSize;
    if (self->data == NULL) {
        memset(out, 0, (size_t)(uint32_t)(B * B));
        return;
    }
    int32_t rowStart = blockY % self->rows;   // CDQ/IDIV 0x00460f41-0x00460f42
    int32_t colStart = blockX % self->cols;   // CDQ/IDIV 0x00460f4d-0x00460f4e
    const uint32_t Bw = (uint32_t)B;
    int32_t rowEnd = (int32_t)((uint32_t)rowStart + Bw);   // LEA 0x00460f53
    if (rowStart >= rowEnd)                                // CMP/JGE 0x00460f5f
        return;
    int32_t src = (colStart + rowStart * self->width) * B; // IMUL 0x00460f56-0x00460f5c
    uint32_t dst = 0;                                      // EDI: reset once, not per row (0x00460f49)
    for (uint32_t r = 0; r < Bw; r++) {                    // count = Bw, DEC/JNZ 0x00460f8d
        for (int32_t c = 0; c < B; c++) {                  // TEST EBX / JLE 0x00460f6f
            out[dst++] = self->data[src++];                // 0x00460f76 load, 0x00460f7a store
        }
        src += self->width - B;                            // 0x00460f86-0x00460f8b
    }
}
RE_REPLACE_SIG(0x00460f10, TileMapImage_ReadBlock, "src/game/terrain.cpp", "8b41145355");

// 0x00460fa0: thiscall(self, blockX, blockY, in), RET 0xc. Same index math
// (IDIV rows 0x00460fd2, IDIV cols 0x00460fde) but the copy goes in -> data;
// when data is NULL it zero-fills the INPUT buffer `in` with B*B bytes
// (0x00460fab-0x00460fc2) - the caller's array is clobbered, faithful quirk
// (also terrain_map.md:184). The outer loop is NOT a plain `r < B`: 0x00460fe3
// LEA EBP,[ESI+EBX] computes rowStart + blockSize WRAPPING, 0x00460ff1
// CMP ESI,EBP / JGE 0x00461029 skips the whole copy when rowStart >= that sum
// (B <= 0 OR a signed overflow of rowStart + B on a fuzzed struct), and the
// row count stored at [ESP+0x18] (SUB EBP,ESI 0x00460ff3, DEC/JNZ
// 0x00461022-0x00461027) is (uint32_t)B iterations. 127i-26 repro seed
// 1851030958: blockY % rows + blockSize overflows INT32_MAX and in = NULL;
// the original returns without touching `in`, our old `for (r < B)` faulted
// reading in[0] (objdump 0x006f7f54 movzbl (%eax,%ebp,1) = twin +64).
void __attribute__((thiscall)) TileMapImage_WriteBlock(TileMapImage *self, int32_t blockX, int32_t blockY, uint8_t *in)
{
    int32_t B = self->blockSize;
    if (self->data == NULL) {
        memset(in, 0, (size_t)(uint32_t)(B * B));
        return;
    }
    int32_t rowStart = blockY % self->rows;   // CDQ/IDIV 0x00460fd1-0x00460fd2
    int32_t colStart = blockX % self->cols;   // CDQ/IDIV 0x00460fdd-0x00460fde
    const uint32_t Bw = (uint32_t)B;
    int32_t rowEnd = (int32_t)((uint32_t)rowStart + Bw);   // LEA 0x00460fe3
    if (rowStart >= rowEnd)                                // CMP/JGE 0x00460ff1
        return;
    int32_t dst = (colStart + rowStart * self->width) * B; // IMUL 0x00460fe6-0x00460fec
    uint32_t src = 0;                                      // EDI: not reset per row (0x00461006)
    for (uint32_t r = 0; r < Bw; r++) {                    // count = Bw, DEC/JNZ 0x00461022
        for (int32_t c = 0; c < B; c++) {                  // TEST EBX / JLE 0x00461001
            self->data[dst++] = in[src++];                 // 0x00461006 MOV BL / 0x0046100b store
        }
        dst += self->width - B;                            // 0x00461015-0x0046101c
    }
}
RE_REPLACE_SIG(0x00460fa0, TileMapImage_WriteBlock, "src/game/terrain.cpp", "8b41145355");

// 0x00461130: thiscall(self), RET 0. tmp = malloc(width) (0x0046113b); NULL ->
// return 0 (EAX=0 through 0x0046114d-52). half = height/2 signed (CDQ/SAR trick
// 0x00461157-61 = C++11 truncation); swap rows i <-> height-1-i with three
// width-byte REP MOVSD/MOVSB block copies (0x00461187/0x004611a4/0x004611be):
// tmp <- top, top <- bottom, bottom <- tmp. Free tmp (0x004611df), return 1.
int32_t __attribute__((thiscall)) TileMapImage_FlipVertically(TileMapImage *self)
{
    uint8_t *tmp = (uint8_t *)CRT_malloc((size_t)(uint32_t)self->width);
    if (tmp == NULL)
        return 0;
    int32_t half = self->height / 2;
    for (int32_t i = 0; i < half; i++) {
        int32_t W = self->width;
        uint8_t *top = self->data + (intptr_t)i * W;
        uint8_t *bot = self->data + (intptr_t)(self->height - i - 1) * W;
        memcpy(tmp, top, (size_t)W);
        memcpy(top, bot, (size_t)W);
        memcpy(bot, tmp, (size_t)W);
    }
    Mem_Free(tmp);
    return 1;
}
RE_REPLACE_SIG(0x00461130, TileMapImage_FlipVertically, "src/game/terrain.cpp", "83ec08538b");

// 0x00460cd0: thiscall(self, filename, blockSize), RET 8. blockSize -> +0x00 and
// data -> NULL on entry (0x00460cdc/0x00460ce2); empty filename returns self
// (0x00460cec). Opens mode "rb" [0x005414a4], source [0x0054a798] = the
// Tilemap.cpp path, line 0x1e (0x00460cf8-0x00460d05). Reads a 7-byte
// header (vtable +0x20, notify 0x00460d2b); n != 1 -> close and return self
// (0x00460e2b path). width = int16 at hdr[1], height = int16 at hdr[3]
// (MOVSX 0x00460d39/0x00460d46); cols/rows = dim / blockSize (IDIV EDI where
// EDI = self+0x00 read at 0x00460d3e). Free the old data, malloc w*h stored
// before the test (0x00460d80), zero-fill, read w*h*1 bytes, notify
// (0x00460dc5). Read==1 && FlipVertically -> close, KEEP data (0x00460e0c);
// every other failure closes AND frees data back to NULL (0x00460dda-0x00460dfa).
// Always returns self.
TileMapImage *__attribute__((thiscall)) TileMapImage_LoadFromFile(TileMapImage *self, const char *filename, int32_t blockSize)
{
    self->blockSize = blockSize;
    self->data = NULL;
    if (*filename == '\0')
        return self;
    void *file = VFS_Open(g_pFileManager_5eaec0, filename, g_StrModeRb_5414a4, STR_TILEMAP_SOURCE, 0x1e);
    if (file == NULL)
        return self;
    uint8_t hdr[7];
    int32_t n = VFile_Read(file, hdr, 7, 1);
    VFS_NotifyRead(file, n);
    if (n != 1) {
        VFS_CloseFile(g_pFileManager_5eaec0, &file);
        return self;
    }
    int16_t w16, h16;
    memcpy(&w16, hdr + 1, 2);
    memcpy(&h16, hdr + 3, 2);
    self->width = (int32_t)w16;
    self->cols = self->width / self->blockSize;
    self->height = (int32_t)h16;
    self->rows = self->height / self->blockSize;
    Mem_Free(self->data);
    self->data = NULL;
    self->data = (uint8_t *)CRT_malloc((size_t)(uint32_t)(self->height * self->width));
    if (self->data == NULL) {
        VFS_CloseFile(g_pFileManager_5eaec0, &file);
        return self;
    }
    memset(self->data, 0, (size_t)(uint32_t)(self->height * self->width));
    int32_t n2 = VFile_Read(file, self->data, self->height * self->width, 1);
    VFS_NotifyRead(file, n2);
    if (n2 == 1 && TileMapImage_FlipVertically(self)) {
        VFS_CloseFile(g_pFileManager_5eaec0, &file);
        return self;
    }
    VFS_CloseFile(g_pFileManager_5eaec0, &file);
    Mem_Free(self->data);
    self->data = NULL;
    return self;
}
RE_REPLACE_SIG(0x00460cd0, TileMapImage_LoadFromFile, "src/game/terrain.cpp", "8b44240883");

// 0x00461030: thiscall(self, filename), RET 4. Empty filename -> 0. Opens mode
// "wb" [0x005414cc], source [0x0054a798], line 0xb5 (0x0046104b-0x0046105b);
// NULL -> 0. Header 7 bytes {1, width16, height16, 1, 0} (stores 0x00461097
// byte=1, 0x0046107d width at hdr+1, 0x0046109c height at hdr+3, 0x004610a1
// hdr+5=1, hdr[6]=0 via the zeroed frame), vtable +0x2c write 7*1 + notify
// 0x004de2c0 (0x004610af). n1 != 1 -> 0. Flip, write data w*h*1 + notify, n2
// != 1 -> 0, Flip again, fail -> 0; success result = 1 (MOV EDI,EBP at
// 0x004610f3, EBP==1). Close ALWAYS (0x004610f9, even on the early returns?
// no: empty-name and open-fail return before any file exists) via
// CFileManager 0x005eaec0. Returns EDI.
int32_t __attribute__((thiscall)) TileMapImage_SaveToFile(TileMapImage *self, const char *filename)
{
    if (*filename == '\0')
        return 0;
    void *file = VFS_Open(g_pFileManager_5eaec0, filename, g_StrModeWb_5414cc, STR_TILEMAP_SOURCE, 0xb5);
    if (file == NULL)
        return 0;
    uint8_t hdr[7];
    uint16_t w = (uint16_t)self->width;
    uint16_t h = (uint16_t)self->height;
    hdr[0] = 1;
    memcpy(&hdr[1], &w, 2);
    memcpy(&hdr[3], &h, 2);
    hdr[5] = 1;
    hdr[6] = 0;
    int32_t n1 = VFile_Write(file, hdr, 7, 1);
    VFS_NotifyWrite(file, n1);
    int32_t result = 0;
    if (n1 == 1 && TileMapImage_FlipVertically(self)) {
        int32_t n2 = VFile_Write(file, self->data, self->width * self->height, 1);
        VFS_NotifyWrite(file, n2);
        if (n2 == 1 && TileMapImage_FlipVertically(self)) {
            result = 1;
        }
    }
    VFS_CloseFile(g_pFileManager_5eaec0, &file);
    return result;
}
RE_REPLACE_SIG(0x00461030, TileMapImage_SaveToFile, "src/game/terrain.cpp", "8b44240483");

// world.cpp's rebuild (0x0045d240, __cdecl(void) RET 0, world.cpp:1489). The call
// at 0x0045f871 has no ADD ESP.
#define GroundTileMap_InitSubTileOffsetsAndUVTable RE_FUNC(void (__cdecl *)(void), 0x0045d240)

// CRT rand (component.cpp:70 canonical spelling); call sites 0x0045f9fc and
// 0x0045fa78 THIS session, cdecl with no ADD ESP (RET 0).
#define Crt_Rand crt_rand  // M124i bridge (was RE_FUNC at 0x005283a0)

// Ground tile-cell coordinate transform (asm THIS session: FMUL dword [0x0053c184]
// at 0x0045f8cc / 0x0045f8df, FSUB dword [0x0053c1a0] at 0x0045f8d2 / 0x0045f8e5,
// FSUB dword [0x0053c1a4] at 0x0045fb16 / 0x0045fb3b). 0x0053c184 is the same
// global world.cpp:1483 names g_fSubTileStepB_53c184.

// Mask-name strings (Ghidra read_memory 0x0054a77c THIS session: ".msk" at
// 0x0054a77c and "mask.msk" at 0x0054a784; pushed at 0x0045f906 / 0x0045f956).

// ============================================================================
// ---- M065 chunk 1 (I49, session 255): CSectorList + CTileMapImage families
//      0x00460900..0x00461130. Every body re-read against decomp/strat_all.asm
//      THIS session before landing; helpers right above the TileMapImage struct.
// ============================================================================

// CSectorList (reply M065; same 0x1c layout as the SectorListBuilder dword view at
// terrain.cpp:805-816 - keys +0x14 and count +0x18 static_asserted there too).
struct SectorList {
    void *vtable;      // +0x00 (0x0053c1c0 empty, 0x0053c200 small, 0x0053c1d8 dynamic)
    int inlineKey[4];  // +0x04..+0x13 (small variant inline keys)
    int *keys;         // +0x14 (dynamic variant key array)
    int count;         // +0x18
};
static_assert(offsetof(SectorList, inlineKey) == 0x04, "SectorList::inlineKey");
static_assert(offsetof(SectorList, keys) == 0x14, "SectorList::keys");
static_assert(offsetof(SectorList, count) == 0x18, "SectorList::count");
static_assert(sizeof(SectorList) == 0x1c, "SectorList size");

// 0x00460900: thiscall(self, stream), RET 4 (asm THIS session 0x00460900..0x0046097c).
// Read a 16-bit count (vtable+0x20 read of 2 bytes into a stack slot 0x0046090d,
// CALL 0x00460916), VFS_NotifyRead BEFORE the result check (0x0046091f), then
// CMP EBX,1 / JNC 0x00460931: only an exact 0 fails (negative n1 continues).
// count stored sign-extended at +0x18 (MOVSX 0x00460931), keys = malloc(count*4)
// (LEA EDX,[EAX*4] 0x00460939 + CALL 0x005230f0, NULL -> return 0), read
// keys with (4,count) at 0x00460961, Notify again (0x0046096a) and return
// (n2 >= count) signed (SETGE 0x00460979).
int __attribute__((thiscall)) SectorListBuilder_ReadFromStream(SectorList *self, void *stream)
{
    int16_t count16 = 0;
    int32_t n1 = VFile_Read(stream, &count16, 2, 1);
    VFS_NotifyRead(stream, n1);
    if (n1 == 0)
        return 0;
    self->count = (int)count16;
    self->keys = (int *)CRT_malloc((size_t)(uint32_t)self->count * 4u);
    if (self->keys == NULL)
        return 0;
    int32_t n2 = VFile_Read(stream, self->keys, 4, self->count);
    VFS_NotifyRead(stream, n2);
    return n2 >= self->count;
}
RE_REPLACE_SIG(0x00460900, SectorListBuilder_ReadFromStream, "src/game/terrain.cpp", "53568b7424");

// 0x00460bb0: thiscall(self, index, value), RET 8 (callee pops both stack args;
// no direct callers - reached via small-vtable slot +0x14 = 0x00460bb0). index 0
// has its own store to self+0x04 (0x00460bb8-0x00460bbc), index != 0 the generic
// self+0x04+index*4 (0x00460bc2-0x00460bc6). Same effect either way.
void __attribute__((thiscall)) SectorListSmall_SetSectorAt(SectorList *self, int32_t index, int32_t value)
{
    self->inlineKey[index] = value;
}
RE_REPLACE_SIG(0x00460bb0, SectorListSmall_SetSectorAt, "src/game/terrain.cpp", "8b44240485");

// 0x00460c90: thiscall(self, unsigned char flags in the low byte of a dword slot,
// RET 4, returns this) - scalar deleting dtor, dynamic vtable slot 0. Order per
// asm THIS session: load keys +0x14 (0x00460c93), set vtable = 0x0053c1d8
// (0x00460c96), Mem_Free(keys) (0x00460c9d), read flags (0x00460ca2 TEST AL,0x1),
// set vtable = 0x0053c1c0 (0x00460cab), then free self when bit0 (0x00460cb4);
// EAX = self (0x00460cbc).
SectorList *__attribute__((thiscall)) SectorListDynamic_ScalarDeletingDtor(SectorList *self, unsigned char flags)
{
    self->vtable = (void *)(uintptr_t)VT_SECTOR_DYNAMIC;
    Mem_Free(self->keys);
    self->vtable = (void *)(uintptr_t)VT_SECTOR_EMPTY;
    if (flags & 1)
        Mem_Free(self);
    return self;
}
RE_REPLACE_SIG(0x00460c90, SectorListDynamic_ScalarDeletingDtor, "src/game/terrain.cpp", "568bf18b46");

// ============================================================================
// M142l-3 batch B (session 567): the remaining SectorList vtable-family LABs.
// Vtable rows read THIS session with Ghidra read_memory 0x0053c1c0 length 112:
//   EMPTY   0x0053c1c0: +0x00 0x00460b50, +0x04 0x00485ff0, +0x08 0x00460b20,
//                       +0x0c 0x00460210, +0x10 0x00460b30, +0x14 0 (NULL)
//   DYNAMIC 0x0053c1d8: +0x00 0x00460c90 (hooked above), +0x04 0x00460c70,
//                       +0x08 0x00460c80, +0x0c 0x00460880, +0x10 0x00460700,
//                       +0x14 0x00460c50, +0x18 0x00460c30
//   SMALL   0x0053c200: +0x00 0x00460b50, +0x04 0x00460bd0, +0x08 0x00460be0,
//                       +0x0c 0x004603c0, +0x10 0x00460c00, +0x14 0x00460bb0
//                       (hooked above), +0x18 0x00460b70, +0x1c 0x00460280
//                       (hooked above), +0x20 0x004602c0 (hooked above),
//                       +0x24 0x00460360
// Every body below re-read from decomp/strat_all.asm THIS session (block
// 0x00460b20..0x00460c8d = lifted.tsv block 365 B; 0x00460210, 0x00460360/
// 0x004603c0 = blocks 101/230 B; 0x00460700/0x00460880 standalone blocks).
// NOT-ARMED per the 142l method (gap-LAB bodies mirrored straight from the
// asm; the vtable objects are heap/SmartHeap-tied where any free happens).
// ============================================================================
#define FK_PackPoint RE_FUNC(int32_t (__attribute__((stdcall)) *)(float, float), 0x004e0150)

// 0x00460b20: EMPTY +0x08. 6 B: MOV EAX,[ECX+4]; RET 4 - the index argument is
// never read (the empty list has exactly the one key at +0x04).
int32_t __attribute__((thiscall)) SectorListEmpty_GetSectorAt(SectorList *self, int32_t index)
{
    (void)index;
    return self->inlineKey[0];                                // 0x00460b20
}
RE_REPLACE_SIG(0x00460b20, SectorListEmpty_GetSectorAt, "terrain", "8b4104c204");

// 0x00460b30: EMPTY +0x10, 19 B: return ([this+4] == key) ? 1 : 0 (SETZ AL,
// 0x00460b38-3d; the PUSH/POP ESI pair keeps ESI - no effect in C).
int32_t __attribute__((thiscall)) SectorListEmpty_ContainsKey(SectorList *self, int32_t key)
{
    return self->inlineKey[0] == key ? 1 : 0;                 // 0x00460b3a-3d
}
RE_REPLACE_SIG(0x00460b30, SectorListEmpty_ContainsKey, "terrain", "8b54240456");

// 0x00460b50: EMPTY +0x00 AND SMALL +0x00, 32 B. Flag byte read at [E+4]
// (MOV AL 0x00460b50), vtable 0x0053c1c0 stored at 0x00460b59 BEFORE the
// branch, free-self iff bit0 (TEST AL,1 0x00460b57 / JZ 0x00460b5f; CALL
// 0x00523220 = operator delete via the M124i bridge), return this (0x00460b6a).
// No keys free: neither the empty nor the small list has a heap array.
SectorList *__attribute__((thiscall)) SectorListSmall_ScalarDeletingDtor(SectorList *self, int32_t flags)
{
    self->vtable = (void *)(uintptr_t)VT_SECTOR_EMPTY;        // 0x00460b59 (after the TEST, before the JZ)
    if (flags & 1)                                            // 0x00460b57 TEST AL,1 / 0x00460b5f JZ
        Mem_Free(self);                                       // 0x00460b61-67
    return self;                                              // 0x00460b6a
}
RE_REPLACE_SIG(0x00460b50, SectorListSmall_ScalarDeletingDtor, "terrain", "8a44240456");

// 0x00460b70: SMALL +0x18, 59 B: thiscall(self, int32_t index, float x, float z)
// RET 0xc. key = FK_PackPoint(x, z) (PUSH order 0x00460b84-85 = (x=[E+8],
// z=[E+0xc])); index 0 (TEST EDI,EDI / JZ 0x00460b7c) writes [this+4], other
// indices [this + index*4 + 4] (0x00460ba2) - same cell either way. EAX after
// the store is the key (returned).
int32_t __attribute__((thiscall)) SectorListSmall_SetSectorKeyAt(
    SectorList *self, int32_t index, float x, float z)
{
    int32_t key = FK_PackPoint(x, z);                         // 0x00460b86 / 0x00460b9d
    self->inlineKey[index] = key;                             // 0x00460b8b / 0x00460ba2
    return key;
}
RE_REPLACE_SIG(0x00460b70, SectorListSmall_SetSectorKeyAt, "terrain", "56578b7c24");

// 0x00460bd0: SMALL +0x04, 6 B: MOV EAX,4; RET - the small list's fixed
// capacity. The 5-byte patch covers the MOV imm; the c3 RET stays unreachable.
int32_t __attribute__((thiscall)) SectorListSmall_GetSectorCount(SectorList *self)
{
    (void)self;
    return 4;                                                 // 0x00460bd0
}
RE_REPLACE_SIG(0x00460bd0, SectorListSmall_GetSectorCount, "terrain", "b804000000");

// 0x00460be0: SMALL +0x08, 21 B: index 0 (TEST/JZ 0x00460be6) -> [this+4],
// else [this + index*4 + 4] (0x00460bee) - same cell either way.
int32_t __attribute__((thiscall)) SectorListSmall_GetSectorAt(SectorList *self, int32_t index)
{
    return self->inlineKey[index];                            // 0x00460be8 / 0x00460bee
}
RE_REPLACE_SIG(0x00460be0, SectorListSmall_GetSectorAt, "terrain", "8b44240485");

// 0x00460c00: SMALL +0x10, 39 B: key equal to ANY of the four inline slots.
int32_t __attribute__((thiscall)) SectorListSmall_ContainsKey(SectorList *self, int32_t key)
{
    return (key == self->inlineKey[0] || key == self->inlineKey[1] ||
            key == self->inlineKey[2] || key == self->inlineKey[3])
        ? 1 : 0;                                              // 0x00460c07-0x00460c24
}
RE_REPLACE_SIG(0x00460c00, SectorListSmall_ContainsKey, "terrain", "8b4424048b");

// 0x00460c30: DYNAMIC +0x18, 32 B: thiscall(self, int32_t index, float x, float z)
// RET 0xc (asm re-read THIS session, 140z-V5b; the old "third arg NEVER read"
// claim was wrong): MOV EAX,[E+0xc] = arg3 (0x00460c30); PUSH ESI (E-4); PUSH EAX
// (E-8); MOV ECX,[ESP+0x10] = [E+8] = arg2 (0x00460c38); PUSH ECX (E-12); CALL
// FK_PackPoint (0x004e0150): stdcall param1 = last push = [E+8] = x, param2 =
// [E+0xc] = z; store index from [ESP+0x8] after the stdcall pops = E+4 = arg1
// (0x00460c45); RET 0xc (0x00460c4d). Fix (140z-V5b): PackPoint takes BOTH
// floats and the prototype carries all three stack args, so the rebuilt RET
// width matches the original 0xc (no C++ callers - only the DYNAMIC vtable
// slot +0x18, so changing the signature is safe).
int32_t __attribute__((thiscall)) SectorListDynamic_SetGridCellKeyAt(
    SectorList *self, int32_t index, float x, float z)
{
    int32_t key = FK_PackPoint(x, z);                         // 0x00460c37-3d
    self->keys[index] = key;                                  // 0x00460c42-4a
    return key;
}
RE_REPLACE_SIG(0x00460c30, SectorListDynamic_SetGridCellKeyAt, "terrain", "8b44240c56");

// 0x00460c50: DYNAMIC +0x14, 17 B: keys[index] = value; RET 8.
void __attribute__((thiscall)) SectorListDynamic_SetSectorAt(
    SectorList *self, int32_t index, int32_t value)
{
    self->keys[index] = value;                                // 0x00460c50-5b
}
RE_REPLACE_SIG(0x00460c50, SectorListDynamic_SetSectorAt, "terrain", "8b41148b54");

// 0x00460c70: DYNAMIC +0x04, 4 B (8b 41 18 c3 + 0x90 pad to 0x00460c80):
// W7 rule (b) - the 5 patched bytes include one pad byte, no function entry
// inside them (next entry is the 0x00460c80 root at +16), and no jump targets
// the pad (grep of 0x00460c74..0x00460c7f jump targets in strat_all.asm
// empty this session).
int32_t __attribute__((thiscall)) SectorListDynamic_GetSectorCount(SectorList *self)
{
    return self->count;                                       // 0x00460c70 MOV EAX,[ECX+0x18]
}
RE_REPLACE_SIG(0x00460c70, SectorListDynamic_GetSectorCount, "terrain", "8b4118c390");

// 0x00460c80: DYNAMIC +0x08, 13 B: return keys[index].
int32_t __attribute__((thiscall)) SectorListDynamic_GetSectorAt(SectorList *self, int32_t index)
{
    return self->keys[index];                                 // 0x00460c80-87
}
RE_REPLACE_SIG(0x00460c80, SectorListDynamic_GetSectorAt, "terrain", "8b41148b4c");

// vtable+0x04 dispatch (CALL [EAX+4] at 0x004603c8 / 0x00460888 / 0x004608c0 /
// 0x004608e0): the per-variant GetCount slot.
typedef int32_t (__attribute__((thiscall)) *SectorList_GetCount_t)(SectorList *);
static int32_t SectorList_GetCount_virtual(SectorList *self)
{
    SectorList_GetCount_t *vt = (SectorList_GetCount_t *)(void **)(uintptr_t)self->vtable;
    return vt[0x04 / 4](self);
}

// 0x00460210: EMPTY +0x0c, 101 B: thiscall(self, stream) RET 4. The "count" cell
// is the slot created by PUSH ECX at 0x00460210 (initially the this pointer), but
// 0x00460227 MOV dword [ESP+0x18],1 OVERWRITES that same slot with 1 before the
// virtual write (pushes from entry: ECX,EBX,ESI,EDI,1 = E-20; LEA ECX,[ESP+0x10]
// at 0x0046021e = E-4; PUSH 2, PUSH ECX put ESP at E-28, so [ESP+0x18] at
// 0x00460227 = E-4). So the 2-byte value written is 1, NOT the this pointer
// (F11/A960l correction, asm re-read 2026-12-06; the old "quirk 1" was wrong).
// 1998 quirk (kept): success iff the SECOND write returned ZERO items
// (TEST EDI,EDI / JNZ to the fail path at 0x0046025e-60 - inverted vs the
// small/dynamic variants).
int32_t __attribute__((thiscall)) SectorListEmpty_WriteToStream(SectorList *self, void *stream)
{
    uint32_t countSlot = 1;                                   // 0x00460227 MOV [E-4],1
    int32_t n1 = VFile_Write(stream, &countSlot, 2, 1);       // 0x0046021a-2f
    VFS_NotifyWrite(stream, n1);                              // 0x00460238
    if ((uint32_t)n1 < 1u)                                    // 0x0046023d JC (unsigned)
        return 0;                                             // 0x0046026c-72
    int32_t n2 = VFile_Write(stream, &self->inlineKey[0], 4, 1); // ADD EBX,4 0x00460246 + 0x00460249-4e
    VFS_NotifyWrite(stream, n2);                              // 0x00460257
    return n2 == 0 ? 1 : 0;                                   // 0x0046025e-60 (quirk 2)
}
RE_REPLACE_SIG(0x00460210, SectorListEmpty_WriteToStream, "terrain", "5153568b74");

// 0x00460360: SMALL +0x24, 91 B: rec = 5 dwords (rec[1..4] = per-slot
// counters). Scan keeps the LAST strictly-greater index -> EAX = index (0..3)
// of the maximum of rec[1..4] (first slot wins on ties: CMP cur,next / JGE
// skips the update when cur >= next - 0x00460372-94). Then swap inlineKey[0]
// with inlineKey[EAX] when EAX != 0 (0x0046039b-a9), Mem_Free(rec) (CALL
// 0x00523220 with ADD ESP after - cdecl delete), return EAX.
// rec == NULL: the original JZ-retains at 0x004603b8 with EAX NEVER written
// inside the function (caller residue); the project rule forbids mirroring
// that, so return the fixed value kRecNullReturnEax = 0.
static const int32_t kRecNullReturnEax = 0;                   // 1998 leaves EAX unset at 0x004603b8
int32_t __attribute__((thiscall)) SectorListSmall_PromoteMaxSector(SectorList *self, int32_t *rec)
{
    if (rec == NULL)                                          // 0x00460364-66
        return kRecNullReturnEax;
    int32_t best = 0;                                         // 0x00460370 XOR EAX,EAX
    if (rec[1] < rec[2]) best = 1;                            // 0x00460372-76
    if (rec[best + 1] < rec[3]) best = 2;                     // 0x00460382-86
    if (rec[best + 1] < rec[4]) best = 3;                     // 0x00460392-96
    if (best != 0) {                                          // 0x0046039b-9d
        int32_t t = self->inlineKey[best];                    // 0x0046039f
        self->inlineKey[best] = self->inlineKey[0];           // 0x004603a6
        self->inlineKey[0] = t;                               // 0x004603a9
    }
    Mem_Free(rec);                                            // 0x004603ad-b3 (cdecl delete)
    return best;                                              // RET at 0x004603b8, EAX = best
}
RE_REPLACE_SIG(0x00460360, SectorListSmall_PromoteMaxSector, "terrain", "8b54240485");

// 0x004603c0: SMALL +0x0c, 134 B: write count (vtable+0x04 -> the constant 4)
// as u16, then inlineKey[0] (4 x 1) and inlineKey[1..3] (4 x 3, the ADD EDI,8
// at 0x00460416), VFS_NotifyWrite after each, gates (uint32)n < 1 / < 1 / < 3
// (CMP/JC at 0x004603ee/0x0046040d/0x0046042c) -> 0, else 1.
int32_t __attribute__((thiscall)) SectorListSmall_WriteToStream(SectorList *self, void *stream)
{
    int32_t n = SectorList_GetCount_virtual(self);            // 0x004603c6-cc, stored 0x004603cf
    int32_t n1 = VFile_Write(stream, &n, 2, 1);               // 0x004603d3-3e
    VFS_NotifyWrite(stream, n1);                              // 0x004603e9
    if ((uint32_t)n1 < 1u)                                    // 0x004603ee JC
        return 0;                                             // 0x0046043d-43
    int32_t n2 = VFile_Write(stream, &self->inlineKey[0], 4, 1); // 0x004603f3-ff
    VFS_NotifyWrite(stream, n2);                              // 0x00460408
    if ((uint32_t)n2 < 1u)                                    // 0x0046040d JC
        return 0;
    int32_t n3 = VFile_Write(stream, &self->inlineKey[1], 4, 3); // ADD EDI,8 0x00460416 + 0x00460414-1e
    VFS_NotifyWrite(stream, n3);                              // 0x00460427
    if ((uint32_t)n3 < 3u)                                    // 0x0046042c JC
        return 0;
    return 1;                                                 // 0x00460431
}
RE_REPLACE_SIG(0x004603c0, SectorListSmall_WriteToStream, "terrain", "515356578b");

// 0x00460700: DYNAMIC +0x10, 71 B: binary search of key in keys[0..count-1].
// lo = ESI 0x00460705, hi = [this+0x18]-1 0x00460700-07, JS on hi<0 -> 0
// (0x00460709); mid = (lo+hi) SAR 1 (0x00460712-15); EQ -> 1 (0x0046071a-c);
// v >= key (SIGNED JGE 0x0046071e) -> hi = mid-1 else lo = mid+1; loop back
// while hi >= lo (0x00460728 JGE), else return 0 (0x0046072c).
int32_t __attribute__((thiscall)) SectorListDynamic_ContainsKey(SectorList *self, int32_t key)
{
    int32_t lo = 0;                                           // 0x00460705 XOR ESI,ESI
    int32_t hi = self->count - 1;                             // 0x00460700-07
    if (hi < 0)                                               // 0x00460709 JS
        return 0;                                             // 0x0046073f-44
    int32_t *keys = self->keys;                               // 0x0046070b
    for (;;) {
        int32_t mid = (lo + hi) >> 1;                         // LEA + SAR 0x00460712-15
        int32_t v = keys[mid];                                // 0x00460717
        if (v == key)                                         // 0x0046071a JZ
            return 1;                                         // 0x00460734
        if (v >= key)                                         // 0x0046071e JGE (signed)
            hi = mid - 1;                                     // 0x00460725
        else
            lo = mid + 1;                                     // 0x00460720
        if (hi < lo)                                          // 0x00460728 JGE loops back
            return 0;                                         // 0x0046072c
    }
}
RE_REPLACE_SIG(0x00460700, SectorListDynamic_ContainsKey, "terrain", "8b51185356");

// 0x00460880: DYNAMIC +0x0c, 115 B: count written TWICE re-read through
// vtable+0x04 (0x00460888 for the u16, 0x004608c0 as the block count,
// 0x004608e0 as the compare operand); u16 gate return-0 if n1 < 1 (JNC at
// 0x004608b1, the fail path returns 0 at 0x004608b3); NO gate on n2; return
// (n2 >= count) SIGNED (SETGE 0x004608e3-ec).
int32_t __attribute__((thiscall)) SectorListDynamic_WriteToStream(SectorList *self, void *stream)
{
    int32_t n = SectorList_GetCount_virtual(self);            // 0x00460886-8a, stored 0x0046088f
    int32_t n1 = VFile_Write(stream, &n, 2, 1);               // 0x00460893-a0
    VFS_NotifyWrite(stream, n1);                              // 0x004608a9
    if ((uint32_t)n1 < 1u)                                    // 0x004608ae JNC keeps going
        return 0;                                             // 0x004608b3-b9
    int32_t n2 = VFile_Write(stream, self->keys, 4,
                             SectorList_GetCount_virtual(self)); // 0x004608bc-ce (count re-read)
    VFS_NotifyWrite(stream, n2);                              // 0x004608d7
    return n2 >= SectorList_GetCount_virtual(self) ? 1 : 0;   // 0x004608dc-ec SETGE
}
RE_REPLACE_SIG(0x00460880, SectorListDynamic_WriteToStream, "terrain", "5153568bf1");

// ============================================================================
// 0x0045f770: thiscall(self; tileMapFile, rect, ignoreMaskFile, unused, dev),
// RET 0x14 (five stack args; RET c21400 at 0x0045f80e/0x0045fb72/0x0045fb81,
// arg reads [ESP+0x1f8] = tileMapFile, [ESP+0x1fc] = rect, [ESP+0x200] =
// ignoreMaskFile, [ESP+0x208] = dev). NOT TESTABLE: needs a Direct3D device
// (GetCaps through the vtable), file loading (TileMapImage_LoadFromFile) and
// heap allocation. Whole body 0x0045f770..0x0045fb83 re-read against the asm
// THIS session:
//  * frees the old grid first (0x0045f77e..0x0045f7b1): OperatorDeleteArray(3)
//    per non-NULL row, then Mem_Free(rows) and rows = NULL.
//  * copies the 4-dword rectangle to +0x00..+0x0c, width = maxX-minX,
//    height = maxZ-minZ, and CRT_mallocs + stores the rows array BEFORE the
//    NULL test (0x0045f7fd); on NULL returns 0. The array is zero-filled
//    (height << 2 bytes, 0x0045f81e/0x0045f82d).
//  * D3D caps probe (0x0045f822..0x0045f86e): two UNINITIALISED 0xcc-byte
//    descriptors on the stack, only their dword +0 (dwSize) set to 0xcc;
//    CALL [ECX+0xc] with ECX = *dev (0x0045f84f/0x0045f851) - vtable slot 3,
//    called with (dev, desc1, desc2) on the stack and NO ADD ESP afterwards
//    (stdcall self+2 args, RET 0xc; the pushes at 0x0045f82c/0x0045f84d/
//    0x0045f84e). On hr == 0 and (desc1 BYTE +0 & 0x40) != 0
//    (TEST at 0x0045f858), m_nFlag1C = ((dword desc1 +0x84) & ~1) != 0
//    (0x0045f85f AND AL,0xfe / NEG / SBB / NEG / 0x0045f86e); else m_nFlag1C
//    stays 0 (0x0045f84a). desc1 = LEA [ESP+0x60] @0x0045f834 (pushed second,
//    the middle arg); desc2 = LEA [ESP+0x128] (pushed first at 0x0045f82c).
//  * calls GroundTileMap_InitSubTileOffsetsAndUVTable (0x0045f871).
//  * one Mem_Alloc((width << 4) + 4) block per row: dword [block] = width and
//    the cells start at block + 4 (0x0045f897/0x0045f89e); rows[y] is stored
//    BEFORE the NULL test (0x0045f8aa), on NULL returns 0 (0x0045f8ad).
//  * cell coordinates: fx = (float)((ld)minX * scale - origin) (FILD [EBP] /
//    FMUL / FSUB / FSTP float at 0x0045f8bb..0x0045f8d8, rounded ONCE at the
//    FSTP), fy the same from minZ (0x0045f8dc..0x0045f8eb); fx restarts from
//    its seed each row (0x0045f9c1 dword copy of the seed slot) and both get
//    `- step` with the result rounded back to float every iteration (FLD dword
//    /FSUB/FSTP dword through the stack slots at 0x0045fb0a..0x0045fb2d and
//    0x0045fb37..0x0045fb47) - volatile float locals since this body compiles
//    under excess-precision=fast (A960a, session 129).
//  * TileMapImage_LoadFromFile(&imgA, tileMapFile, 2) then
//    TileMapImage_ReplaceZeroBytesWithOne(&imgA) UNCONDITIONALLY (0x0045f8ef/
//    0x0045f8f8; the callee no-ops when data == NULL).
//  * mask name at +0x24: empty tileMapFile -> "mask.msk" (0x0045f906); else
//    copy tileMapFile, then scan back from strlen-1 for '.' (0x0045f946..
//    0x0045f951, i may reach -1) and overwrite from there with ".msk"
//    (0x0045f956/0x0045f953 LEA [EDX+ECX] - buf[-1] for a name without a dot,
//    faithful).
//  * TileMapImage_LoadFromFile(&imgB, maskName, 2); m_nFlag20 =
//    (imgB.data != 0 && ignoreMaskFile == 0) (0x0045f98a..0x0045f9a6).
//  * per cell (rows[y] + 0x10 * x): when imgA.data == NULL
//    (TEST/LOAD [imgA+0x14] at 0x0045f9d9/0x0045f9dd) store x/z and draw the
//    four quadrant bytes from rand() % 64 + 1 (0x0045f9fc..0x0045fa17, the
//    AND 0x3f / INC AL idiv-free signed-remainder form - C's % on the same
//    operands is identical); else TileMapImage_ReadBlock(&imgA, x, y, blk) and
//    store the four bytes with one dword MOV (0x0045fa71, the guard at
//    0x0045fa64 tests the LEA'd blk address and its rand() re-roll block at
//    0x0045fa76..0x0045fa93 is dead code in the original). In both paths the
//    quadrant mask byte is rebuilt bit i = (byte i != 0) (0x0045fa1b..
//    0x0045fa34). When m_nFlag20: TileMapImage_ReadBlock(&imgB, x, y, mk) then
//    quadrant i -> 0 where mk[i] == 0 and rebuild the mask (0x0045fae3).
//  * frees imgB then imgA (0x0045fb51/0x0045fb5e, also on the height <= 0
//    path 0x0045fb51) and returns 1; both allocation failures return 0.
// ============================================================================
int32_t __attribute__((thiscall)) GroundTileMap_InitAndLoadMask(
    CGroundTileMap *self, const char *tileMapFile, const int32_t *rect,
    int32_t ignoreMaskFile, int32_t unusedArg4, void *dev)
{
    (void)unusedArg4;                                        // [ESP+0x204], never read

    // ---- free the previous grid (0x0045f77e..0x0045f7b1) ----
    if (self->m_pRows18 != NULL) {                           // 0x0045f77e
        for (int32_t i = 0; i < self->m_nHeight; i++) {      // 0x0045f783..0x0045f7a3
            CGroundTileCell *row = self->m_pRows18[i];       // 0x0045f78f
            if (row != NULL)
                GroundTileCell_OperatorDeleteArray(row, 3);  // 0x0045f796 PUSH 3 / 0x0045f798
        }
        Mem_Free(self->m_pRows18);                           // 0x0045f7a5..0x0045f7ae
        self->m_pRows18 = NULL;                              // 0x0045f7b1
    }

    // ---- rectangle, size, row-pointer table (0x0045f7b4..0x0045f82d) ----
    self->m_nMinX = rect[0];                                 // 0x0045f7b4..0x0045f7d0
    self->m_nMinZ = rect[1];
    self->m_nMaxX = rect[2];
    self->m_nMaxZ = rect[3];
    self->m_nWidth = self->m_nMaxX - self->m_nMinX;          // 0x0045f7d3..0x0045f7de
    self->m_nHeight = self->m_nMaxZ - self->m_nMinZ;         // 0x0045f7e1..0x0045f7e6
    self->m_pRows18 = (CGroundTileCell **)
        CRT_malloc((size_t)(self->m_nHeight << 2));          // 0x0045f7e9..0x0045f7f1
    if (self->m_pRows18 == NULL)                             // stored at 0x0045f7fd first
        return 0;                                            // 0x0045f800..0x0045f80e
    memset(self->m_pRows18, 0, (size_t)(self->m_nHeight << 2)); // 0x0045f81e REP STOSD + 0x0045f82d STOSB

    // ---- D3D device capability probe (0x0045f822..0x0045f86e) ----
    uint8_t capsDesc1[0xcc];                                 // LEA 0x0045f834 (middle arg)
    uint8_t capsDesc2[0xcc];                                 // LEA 0x0045f822 (last arg)
    *(uint32_t *)&capsDesc2[0] = 0xcc;                       // 0x0045f838
    *(uint32_t *)&capsDesc1[0] = 0xcc;                       // 0x0045f83f
    self->m_nFlag1C = 0;                                     // 0x0045f84a
    {
        // ECX = *dev (0x0045f84f), CALL [ECX+0xc] (0x0045f851): vtable slot 3
        // called COM-C style with dev as the first stack argument; the callee
        // pops all three (no ADD ESP before the TEST at 0x0045f854).
        typedef int32_t (__attribute__((stdcall)) *DevGetCapsFn)(void *, void *, void *);
        void **vtable = *(void ***)dev;                        // 0x0045f84f MOV ECX,[EAX]
        int32_t hr = ((DevGetCapsFn)vtable[0x0c / 4])(dev, capsDesc1, capsDesc2);
        // M136u (session 533) FIX vs the asm: after RET 0xc pops the three
        // pushes (ESP = E-0x1f4 there), the TEST at 0x0045f858 (operand [ESP+0x60])
        // reads slot E-0x194 = capsDesc1 + 0x04 (NOT the size dword at +0 the
        // pre-fix body tested), and 0x0045f85f `MOV EAX,[ESP+0xe4]` reads slot
        // E-0x110 = capsDesc1 + 0x88 (NOT +0x84). Both fields are ones the
        // device GetCaps call FILLS (dwFlags / a caps dword); the pre-fix body
        // passed the self-test suite only because its own stack slots happened
        // to match the a5 call_stub fill on that arm.
        if (hr == 0 && (capsDesc1[4] & 0x40) != 0) {         // 0x0045f854/0x0045f858
            uint32_t v = *(const uint32_t *)&capsDesc1[0x88];// 0x0045f85f
            self->m_nFlag1C = (((v & ~1u) != 0) ? 1 : 0);    // 0x0045f866..0x0045f86e
        }
    }

    GroundTileMap_InitSubTileOffsetsAndUVTable();            // 0x0045f871

    // ---- one 0x10-byte-cell row block per tile row (0x0045f876..0x0045f8b9) ----
    for (int32_t y = 0; y < self->m_nHeight; y++) {          // 0x0045f876..0x0045f8b9
        const int32_t w = self->m_nWidth;                    // 0x0045f87f
        uint32_t *blk = (uint32_t *)Mem_Alloc((size_t)((w << 4) + 4)); // 0x0045f884..0x0045f88b
        CGroundTileCell *row;
        if (blk != NULL) {
            blk[0] = (uint32_t)w;                            // 0x0045f897 count header
            row = (CGroundTileCell *)&blk[1];                // 0x0045f89e ADD EAX,4
        } else {
            row = NULL;
        }
        self->m_pRows18[y] = row;                            // 0x0045f8aa (before the test)
        if (row == NULL)
            return 0;                                        // 0x0045f8ad -> 0x0045fb75
    }

    // ---- cell coordinate seeds (0x0045f8bb..0x0045f8eb) ----
    // FILD/FMUL/FSUB keep 80-bit intermediates and round ONCE at the FSTP float
    // store (0x0045f8d8 [ESP+0x30] slot E-0x1cc, 0x0045f8eb [ESP+0x18] slot
    // E-0x1e4). This body is ABOVE the excess-precision=standard pragma at the
    // end of this file, so it compiles with excess-precision=fast: volatile
    // float forces the 32-bit store + reload at each FSTP slot, which the
    // original does for every accumulator step below.
    volatile float fxSeed = (float)((ld)self->m_nMinX * (ld)g_fSubTileStepB_53c184
                                    - (ld)g_GroundCellOrigin);
    volatile float fy = (float)((ld)self->m_nMinZ * (ld)g_fSubTileStepB_53c184
                                - (ld)g_GroundCellOrigin);   // 0x0045f8dc..0x0045f8eb

    // ---- tile image (block size 2), both structs start uninitialised like the
    // original's stack slots (0x0045f8c8 LEA ECX,[ESP+0x34]) ----
    TileMapImage imgA, imgB;
    TileMapImage_LoadFromFile(&imgA, tileMapFile, 2);        // 0x0045f8c5..0x0045f8ef
    TileMapImage_ReplaceZeroBytesWithOne(&imgA);             // 0x0045f8f8

    // ---- build the mask file name at +0x24 (0x0045f8fd..0x0045f980) ----
    char *buf = self->m_maskName;                            // 0x0045f8ff LEA EDX,[EBP+0x24]
    if (tileMapFile[0] == '\0') {                            // 0x0045f8fd/0x0045f902
        strcpy(buf, STR_GROUND_MASK_DEFAULT);                // "mask.msk", 0x0045f906
    } else {
        strcpy(buf, tileMapFile);                            // 0x0045f91e..0x0045f93b
        int32_t n = (int32_t)strlen(buf);                    // 0x0045f93d..0x0045f944 SCASB
        int32_t i = n - 1;                                   // 0x0045f946/0x0045f947
        while (i >= 0 && buf[i] != '.')                      // 0x0045f94a..0x0045f951
            i--;
        strcpy(buf + i, STR_GROUND_MASK_EXT);                // 0x0045f953..0x0045f97f;
                                                             // i == -1 -> buf[-1], faithful
    }
    TileMapImage_LoadFromFile(&imgB, buf, 2);                // 0x0045f979..0x0045f985
    self->m_nFlag20 = (imgB.data != NULL && ignoreMaskFile == 0) ? 1 : 0; // 0x0045f98a..0x0045f9a6

    // ---- fill the cells (0x0045f9ad..0x0045fb4b) ----
    for (int32_t y = 0; y < self->m_nHeight; y++) {          // EBX loop, 0x0045fb44
        volatile float fx = fxSeed;                          // 0x0045f9c1/0x0045f9cb dword
                                                             // copy slot E-0x1cc -> E-0x1dc
        for (int32_t x = 0, off = 0; x < self->m_nWidth;     // 0x0045f9be..0x0045fb31
             x++, off += 0x10) {                             // 0x0045fb1f/0x0045fb20
            CGroundTileCell *cell =
                (CGroundTileCell *)((uint8_t *)self->m_pRows18[y] + off); // 0x0045f9e1/0x0045fa4c
            if (imgA.data == NULL) {                         // 0x0045f9d9 [imgA+0x14]
                cell->x = fx;                                // 0x0045f9f7
                cell->z = fy;                                // 0x0045f9f9
                for (int32_t q = 0; q < 4; q++)              // 0x0045f9fc..0x0045fa17
                    cell->active[q] = (uint8_t)(Crt_Rand() % 64 + 1); // AND 0x3f / INC AL
            } else {
                uint8_t blk[4];
                TileMapImage_ReadBlock(&imgA, x, y, blk);    // 0x0045fa38..0x0045fa47
                cell->x = fx;                                // 0x0045fa66
                cell->z = fy;                                // 0x0045fa68
                *(uint32_t *)&cell->active[0] = *(const uint32_t *)&blk[0]; // 0x0045fa71 one dword
                // The JZ at 0x0045fa6b tests the LEA'd blk ADDRESS (0x0045fa5a,
                // never NULL), not its contents: the rand() re-roll block at
                // 0x0045fa76..0x0045fa93 is dead code in the original.
            }
            // rebuild the quadrant mask byte (0x0045fa1b..0x0045fa34):
            // mask = 0; bit q set when active[q] != 0
            cell->mask = 0;
            for (uint8_t bit = 1, q = 0; q < 4; q++, bit <<= 1)
                if (cell->active[q] != 0)
                    cell->mask |= bit;

            if (self->m_nFlag20 != 0) {                      // 0x0045fab2/0x0045fab5
                uint8_t mk[4];
                TileMapImage_ReadBlock(&imgB, x, y, mk);     // 0x0045fab9..0x0045fac8
                for (int32_t q = 0; q < 4; q++)              // 0x0045fadb..0x0045faec
                    if (mk[q] == 0)
                        cell->active[q] = 0;                 // 0x0045fae3
                cell->mask = 0;                              // 0x0045faf5
                for (uint8_t bit = 1, q = 0; q < 4; q++, bit <<= 1) // 0x0045faf8..0x0045fb08
                    if (cell->active[q] != 0)
                        cell->mask |= bit;
            }

            fx = (float)((ld)fx - (ld)g_GroundCellStep);     // 0x0045fb0a..0x0045fb2d
        }                                                    // FLD [ESP+0x18]/FSUB/FSTP
        fy = (float)((ld)fy - (ld)g_GroundCellStep);         // 0x0045fb37..0x0045fb47
    }                                                        // FLD [ESP+0x10]/FSUB/FSTP

    TileMapImage_Free(&imgB);                                // 0x0045fb51
    TileMapImage_Free(&imgA);                                // 0x0045fb5e
    return 1;                                                // 0x0045fb63
}
RE_REPLACE_SIG(0x0045f770, GroundTileMap_InitAndLoadMask, "src/game/terrain.cpp", "81ece40100");

#include "containers.h"   // CDynArray header (cellMap of 0x0045fc10; pData +0x00,
                          // nCount +0x04 verified at 0x0045fc91/0x0045fc99 THIS session)

// The two already-rebuilt cell operations (world.cpp:2304/2372, canonical names
// there). Call sites 0x0045fcfc / 0x0045fd13 THIS session: ECX = cell, pushes
// nCount first and ppItems last (so (cell, ppItems, nCount)), no ADD ESP after
// the CALL -> thiscall, RET 8 (world.cpp:2294 "two dwords the caller pushes").
#define GroundTileCell_MaskSubTilesUnderTerrain \
    RE_FUNC(int (__attribute__((thiscall)) *)(CGroundTileCell *, void **, int32_t), 0x0045cf40)
#define GroundTileCell_ComputeSubTileTerrainShadowIndex \
    RE_FUNC(int (__attribute__((thiscall)) *)(CGroundTileCell *, void **, int32_t), 0x0045d100)

// ============================================================================
// 0x0045fc10: thiscall(self; cellMap, force, useShadowIndex), RET 0xc
// (arg reads [ESP+0x44]/0x48/0x4c, RET c20c00 at 0x0045fdfa). NOT TESTABLE:
// heap (TileMapImage_Allocate) and disk (TileMapImage_SaveToFile). Whole body
// 0x0045fc10..0x0045fe03 re-read against the asm THIS session:
//  * 0x0045fc19..0x0045fc2e guard: m_nFlag20 != 0 && force == 0 &&
//    useShadowIndex == 0 jumps straight to the epilogue (return 1, no image
//    written; 0x0045fc2e JZ 0x0045fdee).
//  * Caller SceneVis_Init 0x004d8d30: PUSH EAX/PUSH EBP/PUSH 0 at
//    0x004d8dec/eb/e9 with EAX = [ESP+0x34] NULL-checked, ECX = ESI = the
//    SceneVis manager whose +0xD78 is this map (scenevis.h:293). The asm
//    derefences arg1 TWICE (0x0045fc87 EAX=[EDX]; 0x0045fc91 EBX=[EAX];
//    0x0045fc99 count=[EAX+4]) - so arg1 is the ADDRESS of a slot holding the
//    CDynArray * (the static-prop cell map, scenevis.h:110-123), entries
//    12-byte CStaticPropCell.
//  * rows loop y = 0..m_nHeight-1 with curZ starting at m_nMinZ and ++ing
//    (0x0045fc3f/0x0045fd4c); x starts at m_nMinX and ++ing; key =
//    (x & 0xffff) | (curZ << 16) (0x0045fc6e SHL 0x10, 0x0045fc7f AND 0xffff,
//    0x0045fc85 OR). height <= 0 skips straight to the image build (JLE
//    0x0045fc48) - the save still runs.
//  * signed binary search (0x0045fca7..0x0045fcc6): mid = (lo + hi) SAR 1;
//    key at entries[mid].nKey; equal -> &entries[mid]; entries[mid] >= key ->
//    hi = mid - 1 else lo = mid + 1; loop while hi >= lo.
//  * when found && entries[mid].ppItems != 0 (0x0045fcd7/0x0045fcde): on the
//    cell rows[y] + 0x10*x call GroundTileCell_ComputeSubTileTerrainShadowIndex
//    (useShadowIndex != 0, 0x0045fce9 JNZ path -> CALL 0x0045d100) or
//    GroundTileCell_MaskSubTilesUnderTerrain (0x0045fd13) with (ppItems,
//    nCount) pushed last/first (PUSH ECX at 0x0045fce6 = nCount first,
//    PUSH EAX at 0x0045fce9 = ppItems last).
//  * TileMapImage_Allocate(&img, (maxX-minX) << 1, (maxZ-minZ) << 1, 2)
//    (0x0045fd5d..0x0045fd79, thiscall RET 0xc, no ADD ESP); then per cell one
//    dword = the four quadrant bytes at cell+8 (0x0045fd98), each byte clamped
//    non-zero -> 1 (0x0045fda2..0x0045fdaa), written with
//    TileMapImage_WriteBlock(&img, x, y, blk) (0x0045fdb5..0x0045fdc0; no data
//    NULL check - the callee zero-fills the buffer itself, terrain_map.md:184).
//  * TileMapImage_SaveToFile(&img, m_maskName) (0x0045fdd8 ADD EBP,0x24 /
//    PUSH EBP / CALL 0x00461030, RET 4, result IGNORED) then
//    TileMapImage_Free(&img) (0x0045fde5); returns 1 always.
// ============================================================================
int32_t __attribute__((thiscall)) GroundTileMap_GenerateAndSaveMaskFile(
    CGroundTileMap *self, CDynArray **cellMap, int32_t force, int32_t useShadowIndex)
{
    // 0x0045fc19..0x0045fc2e: mask already loaded and nothing forces a rebuild.
    if (self->m_nFlag20 != 0 && force == 0 && useShadowIndex == 0)
        return 1;

    // ---- apply the cell map to the grid (0x0045fc34..0x0045fd57) ----
    if (self->m_nHeight > 0) {                                   // 0x0045fc46 JLE -> image
        int32_t curZ = self->m_nMinZ;                            // [ESP+0x14]
        for (int32_t y = 0; y < self->m_nHeight; y++) {          // [ESP+0x10]
            const uint32_t keyZ = (uint32_t)curZ << 16;          // 0x0045fc6e
            if (self->m_nWidth > 0) {                            // 0x0045fc60
                int32_t curX = self->m_nMinX;                    // [ESP+0x1c]
                for (int32_t x = 0, off = 0; x < self->m_nWidth; // [ESP+0x18]/[ESP+0x48]
                     x++, off += 0x10) {                         // 0x0045fd18..0x0045fd3a
                    const int32_t key = (int32_t)(               // 0x0045fc7f/0x0045fc85
                        ((uint32_t)curX & 0xffffu) | keyZ);

                    // 0x0045fc87..0x0045fcc6: binary search in the sorted
                    // static-prop cell array (stride 0x0c = CStaticPropCell).
                    CStaticPropCell *entries = NULL;             // EBX
                    int32_t hi = -1;                             // ESI
                    CDynArray *arr = *cellMap;                   // 0x0045fc87
                    if (arr != NULL) {
                        entries = (CStaticPropCell *)arr->pData; // 0x0045fc91
                        hi = arr->nCount - 1;                    // 0x0045fc99
                    }
                    const CStaticPropCell *found = NULL;         // EAX at 0x0045fcca
                    if (hi >= 0) {                               // 0x0045fca3
                        int32_t lo = 0;                          // EDI (0x0045fc93)
                        for (;;) {
                            const int32_t mid = (lo + hi) >> 1;  // 0x0045fcaa SAR
                            const int32_t k = entries[mid].nKey; // 0x0045fcaf/0x0045fcb2
                            if (k == key) {                      // 0x0045fcb4 JZ
                                found = &entries[mid];           // 0x0045fdfd
                                break;
                            }
                            if (k < key)                         // JGE at 0x0045fcba
                                lo = mid + 1;                    // 0x0045fcbc
                            else
                                hi = mid - 1;                    // 0x0045fcc1
                            if (hi < lo)                         // 0x0045fcc4/0x0045fcc6
                                break;
                        }
                    }
                    if (found != NULL && found->ppItems != NULL) { // 0x0045fccc/0x0045fcd4..de
                        CGroundTileCell *cell = (CGroundTileCell *)
                            ((uint8_t *)self->m_pRows18[y] + off); // 0x0045fcec..0x0045fcfc
                        if (useShadowIndex != 0)
                            GroundTileCell_ComputeSubTileTerrainShadowIndex(
                                cell, found->ppItems, found->nCount);   // 0x0045fcfc
                        else
                            GroundTileCell_MaskSubTilesUnderTerrain(
                                cell, found->ppItems, found->nCount);   // 0x0045fd13
                    }
                    curX++;                                      // 0x0045fd2b
                }
            }
            curZ++;                                              // 0x0045fd4c
        }
    }

    // ---- rebuild the mask image from the grid (0x0045fd5d..0x0045fde9) ----
    TileMapImage img;                                            // uninitialised like 0x0045fd6f
    TileMapImage_Allocate(&img, (self->m_nMaxX - self->m_nMinX) << 1,   // 0x0045fd66/0x0045fd75
                          (self->m_nMaxZ - self->m_nMinZ) << 1, 2);     // 0x0045fd60/0x0045fd73
    if (self->m_nHeight > 0) {                                   // 0x0045fd81
        for (int32_t y = 0; y < self->m_nHeight; y++) {          // EBX, 0x0045fdd3
            if (self->m_nWidth > 0) {                            // 0x0045fd8e
                for (int32_t x = 0, off = 0; x < self->m_nWidth; // ESI / EDI
                     x++, off += 0x10) {                         // 0x0045fdc5..0x0045fdce
                    uint8_t blk[4];
                    *(uint32_t *)&blk[0] = *(const uint32_t *)(  // 0x0045fd92..0x0045fd9c
                        (const uint8_t *)self->m_pRows18[y] + off + 8);
                    for (int32_t q = 0; q < 4; q++)              // 0x0045fda2..0x0045fdb3
                        if (blk[q] != 0)
                            blk[q] = 1;
                    TileMapImage_WriteBlock(&img, x, y, blk);    // 0x0045fdb5..0x0045fdc0
                }
            }
        }
    }
    TileMapImage_SaveToFile(&img, self->m_maskName);             // 0x0045fdd8..0x0045fde0, result ignored
    TileMapImage_Free(&img);                                     // 0x0045fde5
    return 1;                                                    // 0x0045fdf1
}
RE_REPLACE_SIG(0x0045fc10, GroundTileMap_GenerateAndSaveMaskFile, "src/game/terrain.cpp", "83ec305355");

// ============================================================================
// chunk 3 (PREP P065c/P065d/P065e/P065f of M065_reply.txt): the mesh-slice
// sign table and the CMeshColliderBuilder ctor/dtor + contour helpers.
//
// Shared container reused, NOT redefined: CDynArray (containers.h:28, the 0x18
// growable-array header the replies of this chunk call "DynArray").
// ============================================================================

// The 3x3x3 sign table built once by 0x00461540 (ai index / PREP P065c: table
// dwords 0x005aca34, ready flag 0x005aca6c). The asm indexes it with a signed
// index c+3*b+9*a over a,b,c in -1..1, i.e. -13..+13 AROUND 0x005aca34 - the
// real table head is 0x005aca00 (0x005aca34 is the a=b=c=0 entry).

// ============================================================================
// 0x00461540: thiscall(ECX = mesh-slice object), RET 0; returns this.
// FAST PATH (Argon audit A065-family: no findings): body from the reply,
// gate is the differential self-test in st_terrain.cpp (the whole .data is
// compared, so the 27 table dwords and the flag are checked).
// ============================================================================
void *__attribute__((thiscall)) MeshSlice_InitSignLookupTable(void *self)
{
    if (g_SignTableReady == 0) {          // 0x00461541
        g_SignTableReady = 1;            // 0x00461556
        for (int a = -1; a <= 1; a++) {   // 0x00461560
            for (int b = -1; b <= 1; b++) {          // 0x00461563
                for (int c = -1; c <= 1; c++) {      // 0x0046156c
                    int on = 0;
                    // 0x00461572..0x004615a8
                    if ((a == b && a == c) || (a == 0 && b == c) ||
                        (b == 0 && a == c) || (c == 0 && a == b) ||
                        (a == 0 && (b == 0 || c == 0)) || (b == 0 && c == 0))
                        on = 1;
                    g_SignTableBase[c + 3 * b + 9 * a + 13] = on;   // 0x004615ba
                }
            }
        }
    }
    return self;                          // 0x004615d3
}
RE_REPLACE_SIG(0x00461540, MeshSlice_InitSignLookupTable, "src/game/terrain.cpp", "51a16cca5a");

// CMeshColliderBuilder (0x98 bytes). Layout asm-checked THIS session at the
// ctor 0x00461780 (writes +0x7c/+0x80, +0x84/+0x88, +0x8c/+0x90, +0x00 vtable
// 0x0053c290, +0x80, +0x94) and the dtor 0x00461a10 (reads those same fields).
// +0x00..+0x7b is the CMeshGeometryExtractor base (its ctor 0x00491f80 /
// dtor 0x00492110 are rebuilt just below; the single-inheritance base starts at
// +0x00, its vtable is overwritten by the derived one at 0x00461897).
struct MeshColliderBuilder {
    void     *vtable;                  // +0x00 (0x0053c290 after the ctor)
    unsigned char base_0x04[0x78];     // +0x04..+0x7b base object
    CDynArray  *arr7c;                 // +0x7c objects, vt[0](1) when flag80
    int32_t     flag80;                // +0x80
    CDynArray  *arr84;                 // +0x84 Vec3f* elements, free()d when flag88
    int32_t     flag88;                // +0x88
    CDynArray  *arr8c;                 // +0x8c MeshSliceEdge* elements
    int32_t     flag90;                // +0x90 elements destroyed with vt[0](1)
    void       *obj94;                 // +0x94 object destroyed with vt[0](3)
};
static_assert(sizeof(MeshColliderBuilder) == 0x98, "MeshColliderBuilder size");
static_assert(offsetof(MeshColliderBuilder, arr7c) == 0x7c, "arr7c");
static_assert(offsetof(MeshColliderBuilder, flag80) == 0x80, "flag80");
static_assert(offsetof(MeshColliderBuilder, arr84) == 0x84, "arr84");
static_assert(offsetof(MeshColliderBuilder, flag88) == 0x88, "flag88");
static_assert(offsetof(MeshColliderBuilder, arr8c) == 0x8c, "arr8c");
static_assert(offsetof(MeshColliderBuilder, flag90) == 0x90, "flag90");
static_assert(offsetof(MeshColliderBuilder, obj94) == 0x94, "obj94");


// ----------------------------------------------------------------------------
// CMeshGeometryExtractor (0x7c bytes) - the base part of MeshColliderBuilder
// above. Its ctor 0x00491f80 and dtor 0x00492110 are rebuilt here (I91/M079);
// the layout below was read off their stores/loads THIS session.
// Subobject callees are all REBUILT elsewhere: inspector 0x004c8030/0x004c8090
// (renderqueue.cpp:709/710), extractor 0x004c83a0/0x004c85a0
// (texture_asset.cpp:495/496). The macros mirror scenevis.cpp:29-36.
#define Stratosphere_FatalErrorBox                   \
    RE_FUNC(void (__cdecl *)(const char *, ...), 0x00425cb0) // PUSH 0x5588bc / CALL / ADD ESP,4 @0x00491f9e (component.cpp:71 name)
#define C3DModelInstance_TransformVerticesToWorld    \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *self), 0x004a2960) // ECX = pModelInst, no ADD ESP @0x0049203a (scenevis.cpp:29)
#define CD3DExecuteBufferInspector_Construct         \
    RE_FUNC(void *(__attribute__((thiscall)) *)(void *self, void *pExecBuf), 0x004c8030) // rebuilt (renderqueue.cpp:709); RET 4 (no ADD ESP @0x00491fb6)
#define CD3DExecuteBufferTriangleExtractor_Construct \
    RE_FUNC(void *(__attribute__((thiscall)) *)(void *self, void *pExecBuf), 0x004c83a0) // rebuilt (texture_asset.cpp:495); RET 4 (no ADD ESP @0x00491fdb)
#define CD3DExecuteBufferTriangleExtractor_Destruct  \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *self), 0x004c85a0) // rebuilt (texture_asset.cpp:496); @0x0049218a LEA ECX
#define CD3DExecuteBufferInspector_Destruct          \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *self), 0x004c8090) // rebuilt (renderqueue.cpp:710); @0x00492192 LEA ECX

struct CMeshGeometryExtractor {
    void           *vtable;                 // +0x00 = 0x0053cd20 (ctor 0x00492034, dtor 0x00492118)
    float           m_matrix[16];           // +0x04..+0x43 raw dword copy (0x00492050 REP MOVSD)
    int32_t         m_bVerticesExtracted;   // +0x44
    unsigned char   m_inspector[0x14];      // +0x48..+0x5b CD3DExecuteBufferInspector
    unsigned char   m_extractor[0x14];      // +0x5c..+0x6f CD3DExecuteBufferTriangleExtractor
    CDynArray      *m_pArray;               // +0x70
    int32_t         m_bFreeArrayElements;   // +0x74
    float          *m_pVertexPositions;     // +0x78
};
static_assert(sizeof(CMeshGeometryExtractor) == 0x7c, "extractor size");
static_assert(offsetof(CMeshGeometryExtractor, m_matrix) == 0x04, "m_matrix");
static_assert(offsetof(CMeshGeometryExtractor, m_bVerticesExtracted) == 0x44, "m_bVerticesExtracted");
static_assert(offsetof(CMeshGeometryExtractor, m_inspector) == 0x48, "m_inspector");
static_assert(offsetof(CMeshGeometryExtractor, m_extractor) == 0x5c, "m_extractor");
static_assert(offsetof(CMeshGeometryExtractor, m_pArray) == 0x70, "m_pArray");
static_assert(offsetof(CMeshGeometryExtractor, m_bFreeArrayElements) == 0x74, "m_bFreeArrayElements");
static_assert(offsetof(CMeshGeometryExtractor, m_pVertexPositions) == 0x78, "m_pVertexPositions");

// ============================================================================
// 0x00491f80: thiscall(ECX = this; stack: pModelInst, pBufferInfo), RET 8
// (0x00492061 `c20800`). Whole body 0x00491f80..0x00492061 read against the
// asm THIS session (fnctx.py). NOT TESTABLE (CRT heap + D3D subobjects).
// pBufferInfo is the {IDirect3DExecuteBuffer *, magic 0x12345678} pair the
// V079 STEP 4 digest note calls out (AI brief said ".3db reading"): a wrong
// magic with a non-NULL buffer pops "Attempted to access an invalid execute
// buffer pointer" (0x005588bc, PUSHed at 0x00491f9e/0x00491fc3) and yields a
// NULL buffer; the pair is inspected TWICE (0x00491f8d-98 and 0x00491fb6-bb,
// the same buffer/flag), once per subobject ctor. Note the ESI slot reload at
// 0x00492027: with 4 pushed registers live, [ESP+0x14] = arg1 = pModelInst
// (at 0x00491f83 only 3 pushes were live, so it was arg2 there).
// Quirk kept faithful: m_bFreeArrayElements is stored 1 at 0x0049202b and
// reset to 0 at 0x00492055 (dead store pair). The CDynArray header mirrors
// MeshColliderBuilder_NewDynArray above: {0, 4, 8, 8, 0} with pData written
// BEFORE its NULL test (0x00491ffb then 0x00491ffd).
// ============================================================================
CMeshGeometryExtractor *__attribute__((thiscall)) MeshGeomExtractor_Ctor(
    CMeshGeometryExtractor *self, void *pModelInst, uint32_t *pBufferInfo)
{
    uint32_t hExecBuf = pBufferInfo[0];                 // 0x00491f94 MOV EAX,[ESI]
    if (pBufferInfo[1] != 0x12345678) {                 // 0x00491f8d-98 CMP [ESI+4],EDI; JZ keeps buf
        if (hExecBuf != 0)                              // 0x00491f9a-9c
            Stratosphere_FatalErrorBox(kStrInvalidExecBufPtr); // 0x00491f9e..a3
        hExecBuf = 0;                                   // 0x00491fab XOR EAX,EAX
    }
    CD3DExecuteBufferInspector_Construct(&self->m_inspector, (void *)(uintptr_t)hExecBuf); // 0x00491fad-91b1 PUSH/LEA ECX,[EBX+0x48]/CALL

    hExecBuf = pBufferInfo[0];                          // 0x00491fbb MOV ESI,[ESI] (second inspection)
    if (pBufferInfo[1] != 0x12345678) {                 // 0x00491fb6-b9
        if (hExecBuf != 0)                              // 0x00491fbf-c1
            Stratosphere_FatalErrorBox(kStrInvalidExecBufPtr); // 0x00491fc3..cd
        hExecBuf = 0;                                   // 0x00491fd0 XOR ESI,ESI
    }
    CD3DExecuteBufferTriangleExtractor_Construct(&self->m_extractor, (void *)(uintptr_t)hExecBuf); // 0x00491fd2-91fd6

    CDynArray *arr = (CDynArray *)CRT_malloc(0x18);     // 0x00491fdb-91fe7
    if (arr != NULL) {
        void *buf = CRT_malloc(0x20);                   // 0x00491fef-91ff9
        arr->pData = buf;                               // 0x00491ffb (before the test)
        if (buf == NULL) {                              // 0x00491ffd
            Mem_Free(arr);                              // 0x00491fff..0005
            arr = NULL;                                 // 0x00492008
        } else {
            arr->nCount = 0;                            // 0x00492011
            arr->nElemSize = 4;                         // 0x00492014
            arr->nCapacity = 8;                         // 0x0049201b
            arr->nGrowBy = 8;                           // 0x0049201e
            arr->bZeroInit = 0;                         // 0x00492021
        }
    }
    self->m_pArray = arr;                               // 0x00492024
    self->m_bFreeArrayElements = 1;                     // 0x0049202b (dead: reset below)
    self->vtable = g_p_53cd20;       // 0x00492034
    C3DModelInstance_TransformVerticesToWorld(pModelInst); // 0x00492027 reload of [ESP+0x14] = arg1; 0x00492032-3a
    // raw dword copy of the model's world matrix: src = *(pModelInst+0x90) + 0x0e
    // (0x0049203f-92048), 16 dwords at 0x00492050 REP MOVSD -> keep as memcpy.
    memcpy(self->m_matrix, *(uint8_t **)((uint8_t *)pModelInst + 0x90) + 0x0e, 0x40);
    self->m_bVerticesExtracted = 0;                     // 0x00492052
    self->m_bFreeArrayElements = 0;                     // 0x00492055
    self->m_pVertexPositions = NULL;                    // 0x00492059
    return self;                                        // 0x0049205d MOV EAX,EBX
}
RE_REPLACE_SIG(0x00491f80, MeshGeomExtractor_Ctor, "src/game/terrain.cpp", "5355568b74");

// ============================================================================
// 0x00492110: thiscall(ECX = this), plain RET (0x0049219a `c3`, NON-deleting -
// no flags arg, no free(this)). Body 0x00492110..0x0049219a read against the
// asm THIS session. NOT TESTABLE (CRT heap + D3D subobjects). Order and
// forms exactly as in the asm:
//  * +0x78 is LOADED at 0x00492115 BEFORE the mid-destruction vtable store at
//    0x00492118 (same value either way).
//  * m_pVertexPositions: free(p - 4) at 0x00492125-2a. The original also does
//    MOV ECX,[p-4]; DEC ECX (0x00492122-28) - a dead read (ECX dies in the
//    cdecl call), mirrored by the volatile load below so no UB concern.
//  * element free (0x00492132-92166) guarded by m_bFreeArrayElements: nCount
//    and pData are loaded from the header under TWO separate TESTs of the SAME
//    header pointer (0x0049213c and 0x00492147), so arr == NULL leaves both 0;
//    count > 0 with pData == NULL faults in the loop (kept faithful - the
//    pointer advances with ADD ESI,4, no per-element re-read). Loop DEC/JNZ.
//  * header/data free at 0x00492168-9184 (data first, then the 0x18 header).
//  * subobjects destroyed LAST, extractor (+0x5c) BEFORE inspector (+0x48).
// ============================================================================
void __attribute__((thiscall)) MeshGeomExtractor_Dtor(CMeshGeometryExtractor *self)
{
    float *pVerts = self->m_pVertexPositions;           // 0x00492115 (load before vtable)
    self->vtable = g_p_53cd20;       // 0x00492118
    if (pVerts != NULL) {                               // 0x0049211e-20
        volatile int32_t dead = ((int32_t *)pVerts)[-1]; // 0x00492122 MOV ECX,[p-4]
        (void)(dead - 1);                               // 0x00492128 DEC ECX (unused)
        Mem_Free((char *)pVerts - 4);                   // 0x00492125-2a
    }
    if (self->m_bFreeArrayElements != 0) {              // 0x00492132-37
        CDynArray *arr = self->m_pArray;                // 0x00492139
        int32_t n = (arr != NULL) ? arr->nCount : 0;    // 0x0049213c-45
        void **data = (arr != NULL) ? (void **)arr->pData : NULL; // 0x00492147-4b
        if (n > 0) {                                    // 0x0049214d-4f JLE
            for (int32_t i = 0; i < n; ++i) {           // 0x00492153-92166
                if (data[i] != NULL)
                    Mem_Free(data[i]);                  // 0x00492159-5a
            }
        }
    }
    CDynArray *arr = self->m_pArray;                    // 0x00492168
    if (arr != NULL) {                                  // 0x0049216b-6d
        if (arr->pData != NULL)                         // 0x00492171-73
            Mem_Free(arr->pData);                       // 0x00492175-76
        Mem_Free(arr);                                  // 0x0049217e-7f
    }
    CD3DExecuteBufferTriangleExtractor_Destruct(&self->m_extractor); // 0x00492187-8a
    CD3DExecuteBufferInspector_Destruct(&self->m_inspector);         // 0x0049218f-92
}                                                       // 0x00492197-9a POP EDI/ESI/EBX, RET
RE_REPLACE_SIG(0x00492110, MeshGeomExtractor_Dtor, "src/game/terrain.cpp", "538bd95657");

// ============================================================================
// 128-fix-13c batch 3: the two UNRESOLVED vtable entries of the extractor
// table fptr_0053cd20 (gen_data slots 0x0053cd20/0x0053cd24). LAB_ VAs are not
// function entries, so check_hooks rule (a) forbids RE_REPLACE registration
// here; standalone-only bodies wired by name in Strat_ApplyExtraVtableFixups.
// ============================================================================
#ifdef STRAT_STANDALONE
// 0x00492070 extractor VIRTUAL (scalar deleting) dtor, vtable entry 0:
// thiscall(ECX = this, flags [E+4]) RET 4 (0049210f). Full body read THIS
// session (asm.py 0x00492070 + decomp/strat_all.asm sed 189319-189345):
// load +0x78 (00492075) BEFORE the vptr store MOV [EBX],0x0053cd20 (0049207b);
// free pVerts-4 with the dead [p-4]/DEC read (00492082-8f); element free under
// m_bFreeArrayElements with the two separate TESTs of the header (00492092-
// 004920c6); free pData then the header block (004920c8-004920e4); subobjects
// extractor[+0x5c] 0x004c85a0 THEN inspector[+0x48] 0x004c8090 (004920e7-0f2);
// TEST byte [E+4],1 -> free self (004920f7-104); MOV EAX,EBX (00492108).
// Byte-for-byte the SAME cleanup chain as the rebuilt MeshGeomExtractor_Dtor
// (0x00492110) above - compared line by line THIS session - plus the delete
// flag and the self return; reuse the existing body instead of duplicating it.
extern "C" CMeshGeometryExtractor *__attribute__((thiscall)) MeshGeomExtractor_VirtualDtor_00492070(CMeshGeometryExtractor *self, uint32_t flags)
{
    MeshGeomExtractor_Dtor(self); // == 00492070..004920f2 (vptr store included)
    if (flags & 1)                // 004920f7-0fc TEST byte [ESP+0x10],0x1
        Mem_Free(self);           // 004920fe-104
    return self;                  // 00492108 MOV EAX,EBX
}
// (the entry-1 thunk 0x004921a0 sits below the BuildHeightfieldFromMesh
// definition it forwards to, terrain.cpp after RE_REPLACE_SIG(0x004921c0))
#endif // STRAT_STANDALONE

// A scalar deleting destructor as the game calls them: thiscall(self, flags),
// flags & 1 = free(self) afterwards (dialogs.cpp:134 same shape).
typedef void (__attribute__((thiscall)) *ScalarDtorFn)(void *self, int32_t flags);

// ----------------------------------------------------------------------------
// 0x004921c0: thiscall(ECX = this; stack: float margin, param_2, param_3,
// param_4), RET 0x10 (0x004921e8/0x00492362/0x004923a9/0x00492991 `c21000`).
// CMeshGeometryExtractor_BuildHeightfieldFromMesh: rasterizes all extracted
// mesh triangles into a fresh CHeightfieldGrid (TOP class when param_4 == 0,
// BOTTOM when non-zero) and 8-bit-compresses the heights. Whole body
// 0x004921c0..0x004929d3 (2020 bytes) read against decomp/strat_all.asm THIS
// session via fnctx.py. (First marked NOT TESTABLE - execute-buffer vtable
// Lock/Unlock + heightfield vtable calls + CRT heap - but since 128-fix-5
// (2026-11-16) the RE_SELFTEST in st_terrain.cpp covers the whole path: mock
// execute-buffer vtable in st.buf whose Lock records all five DESC dwords,
// original .rdata heightfield vtables, original SmartHeap with the standing
// st.ignore(0x0056f920,0x400) for its control block. PASS 60 cases, also
// under -Together and -ControlWord 007f.)
// Callers 0x00461b5e / 0x00464d29 are un-rebuilt MeshColliderBuilder code, so
// the hook is what binds them.
// Frame slots (ESP after the four PUSHes = E0): margin +0x74, p2 +0x78,
// p3 +0x7c, p4 +0x80; bounds scratch +0x10..+0x1c; tri buffer +0x20, nTri
// +0x10, width +0x2c and depth +0x28; lastHitTri +0x24. Cell loop: outer = x
// over width (0x00492586), inner = z over depth (0x00492596); the height
// vcalls push (first = rightmost param) so they read (x=outer, z=inner)
// (0x0049280a-0x0b). All slot arithmetic in this body re-resolved against the
// live push count at each site (the PUSH 0x68 at 0x004922d6 is POPPED by the
// ADD ESP,4 at 0x004922f4 - ESP is back to E0 for the ctor arg loads at
// 0x004922fb, so nothing here reads an uninitialized slot).
// The extractor subobject (m_extractor, 0x14 bytes) - field offsets from the
// loads in THIS body: +0x00 IDirect3DExecuteBuffer *, +0x04 triangle count,
// +0x08 CDynArray * of {int triCount, int byteOffset} spans, +0x0c lockCount,
// +0x10 locked index base (D3DTRIANGLE records, 8 bytes: v0,v1,v2,options as
// WORDs). The reply's +0x00/+0x04/+0x08/+0x0c/+0x10 list is wrong.
// ctor args (0x004922fb-0x00492346 = (xmin-margin, minZ-margin, maxX+margin,
// maxZ+margin, margin), matching the reply; the margin FSTP/FXCH dance
// (0x004922a6-0x004922ed) rewrites the four bound slots in place; FSTPs at
// 0x004922dd/0x004922e3/0x004922e9 sit in the 4-byte window opened by PUSH
// 0x68 but that push is popped by the ADD ESP,4 after the operator-new call,
// so the arg loads at 0x004922fb.. see the frame-slot note. Base ctor
// 0x00495490 (fn.py this session): minX=a1, minZ=a2, maxX=a3, maxZ=a4,
// cellSize=a5, width = ceil((a3-a1)/a5)+1, depth = ceil((a4-a2)/a5)+1, then
// mallocs the height array and adds width*depth*4 to [0x005b73e0].
// Lock dance (0x004923ac-0x004923f1): D3DEXECUTEBUFFERDESC at ESP+0x5c with
// dwSize = 0x14 (MinGW d3d.h _D3DExecuteBufferDesc {dwSize,dwFlags,dwCaps,
// dwBufferSize,lpData}): ALL FIVE dwords are zeroed - 0x004923b9/0x004923bd
// write dwSize (dead 0-store, then 0x14), 0x004923c5 writes dwFlags, then the
// PUSH EDX at 0x004923c9 (the desc argument) shifts ESP by 4, so 0x004923ca
// [ESP+0x68], 0x004923ce [ESP+0x6c] and 0x004923d2 [ESP+0x70] land on base
// +8/0xc/0x10 = dwCaps, dwBufferSize, lpData. (The pre-fix note claimed dwCaps
// was "left UNINITIALIZED" and that a zero sat "one past the struct" - a PUSH
// miscount; fixed by 128-fix-5, 2026-11-16, with the mock-Lock differential
// self-test in st_terrain.cpp pinning all five dwords.)
// Lock = vtable slot +0x10, Unlock =
// +0x14 (IDirect3DExecuteBuffer order in d3d.h:886-892); on hr == 0 the code
// copies desc.lpData into extractor+0x10 (0x004923e3 reads [ESP+0x6c] = desc[4]
// after the callee RET 8 popped both pushed args and restored ESP), then bumps
// lockCount if that value is non-NULL.
// Sign table: the 80-bit first area feeds inline FCOMs against +-0x0053cd08/
// 0x0053cd0c (= +-1.63841e-4f, Ghidra read_memory this session), while the
// other two areas are FSTPed to float before the 0x004929e0 calls; index =
// 9*s0 + 3*s1 + s2 (LEA chain 0x004927e0-0x004927ef, matches c+3b+9a+13 of
// MeshSlice_InitSignLookupTable above) read at 0x005aca34 + idx*4.
// NaN semantics (x87 C0=LT-or-NaN, C3=EQ-or-NaN): bounds mins update on
// UNORDERED (0x00492245-24a JZ keeps); AABB rejects count NaN as "<" via the
// TEST AH,1 arms (0x004925f3-0x00492612, 0x00492646-0x00492665) but NOT as
// ">" (TEST AH,0x41 arms); plane guard skips ny == 0.0 OR NaN (0x0049271a
// FCOMP + TEST AH,0x40 JZ); height update: param_4 == 0 needs hit > cur
// STRICTLY ordered (0x00492837-0x00492844), param_4 != 0 updates when hit <
// cur OR NaN (0x00492824-0x00492831).
// Compression (0x004928b8-0x00492981): packScale = (grid+0x18 - grid+0x0c) *
// 0x0053cd10 (1/255f, Ghidra read_memory), one rounding; packed byte = ftol
// ((heights[i] - grid+0x0c) / packScale - 0x0053cd18), and 0x0053cd18 holds
// -0.5 (double, Ghidra read_memory) so the FSUB is + 0.5 (round-to-nearest
// via trunc); g [0x005b73e0] += -3 * nX * nZ (float->byte saves 3 bytes/cell).
// ============================================================================

#include "heightfield.h"   // CHeightfieldGrid + HF_TopCtor/HF_BottomCtor (rebuilt, 0x00497330/0x004975e0) + HF_VSet/HF_VGetHeight vtable accessors
// I91 chunk 5 (this session): these three become definitions below - the
// prototypes here let the BuildHeightfieldFromMesh call sites (0x004921d8 /
// 0x00492785 / 0x004927c4 / 0x004927db in the original) bind DIRECTLY, and the
// RE_REPLACE_SIG hooks cover the un-rebuilt callers (0x004921c0 body done in
// session 475; explore_render.cpp 0x004d1dd0 still calls through its own
// RE_FUNC typedef at the patched VA). ABIs pinned by asm THIS session:
//   0x00492a20 thiscall, RET 0 (no ADD ESP at 0x004921d8), result in EAX;
//   0x004929b0 fastcall ECX=pt EDX=edge-start, edge-END on stack, RET 4;
//   0x004929e0 stdcall one float, RET 4 (no ADD ESP at 0x004927c4/0x004927db).
int32_t __attribute__((thiscall)) CMeshGeometryExtractor_ExtractTransformedVertices(CMeshGeometryExtractor *self);
// 0x004c8360 CD3DExecuteBufferInspector_GetTransformedVertexPosition: NOT rebuilt;
// ABI pinned from the call site THIS session: 00492aa3-00492aae PUSH idx, PUSH
// float[3] buf, ECX = inspector subobject (self+0x48), CALL, and the very next
// MOV reads [ESP+0x28] again -> the callee popped both args, RET 8.
#define Inspector_GetTransformedVertexPosition \
    RE_FUNC(int32_t (__attribute__((thiscall)) *)(void *inspector, int32_t idx, float *outPos3), 0x004c8360)
ld __attribute__((fastcall)) Math2D_PointEdgeSignedArea(const float *pt, const float *start, const float *end);
int32_t __attribute__((stdcall)) Math_SignWithEpsilon(float val);

// 0x004929b0 Math2D_PointEdgeSignedArea: 43 bytes, asm read IN FULL this
// session (004929b0..004929d8, last bytes FLD [EAX]/FSUB pairs then
// FMULP/FMULP/FSUBP, RET 4 c20400 at 004929d8). ECX = point (x@0,z@8), EDX =
// edge start, stack arg = edge end. Loads end.x/pt.z/end.z/pt.x, forms
// (pt.z-end.z), (end.x-start.x), (end.z-start.z), (pt.x-end.x) ALL in 80-bit
// (no FSTP anywhere) and returns (pt.z-end.z)*(end.x-start.x)
//   - (end.z-start.z)*(pt.x-end.x)  in ST(0) - 80-bit, never rounded to float.
// Ghidra float10 decompile agrees. x,z plane only; the y components are never read.
ld __attribute__((fastcall)) Math2D_PointEdgeSignedArea(const float *pt, const float *start, const float *end)
{
    return ((ld)end[0] - (ld)start[0]) * ((ld)pt[2] - (ld)end[2])
         - ((ld)pt[0] - (ld)end[0]) * ((ld)end[2] - (ld)start[2]);
}
RE_REPLACE_SIG(0x004929b0, Math2D_PointEdgeSignedArea, "world", "8b442404d9"); // bytes 8b 44 24 04 d9 seen at the VA this session (reply sig 8b442404d900 trimmed to 5)

// 0x004929e0 Math_SignWithEpsilon: 53 bytes, asm read IN FULL this session
// (004929e0..00492a12, RET 4 c20400 at 004929f4/00492a0d/00492a12). stdcall,
// one float at [ESP+4].
// Arm 1 (004929e0-ef): FLD val; FCOMP [0x0053cd08]=-1.63841e-4f; FNSTSW;
// TEST AH,0x1 = C0 only = LT-or-UNORDERED -> JZ skips ONLY when val >= negEps
// ORDERED, so val < negEps OR NaN returns -1 (004929f1 OR EAX,0xffffffff makes
// EAX = -1 regardless of the incoming EAX). The reply's C test
// "val < negEps" misses the NaN arm - mirrored here with !(val >= eps).
// Arm 2 (004929f7-00492a06, only reached when val >= negEps ORDERED): FCOMP
// [0x0053cd0c]; TEST AH,0x41 = C3-or-C0 = EQ-or-LT-or-NaN -> JNZ returns 0;
// falls through ONLY for val STRICTLY > posEps -> 1. Equal-to-posEps -> 0.
int32_t __attribute__((stdcall)) Math_SignWithEpsilon(float val)
{
    if (!(val >= k_hfNegEps))       // C0 = LT-or-UNORDERED: -1 also for NaN
        return -1;                  // 004929f1
    if (val > k_hfPosEps)           // ordered here: C3|C0 clear iff strictly greater
        return 1;                   // 00492a08
    return 0;                       // 00492a10
}
RE_REPLACE_SIG(0x004929e0, Math_SignWithEpsilon, "world", "d9442404d8"); // bytes d9 44 24 04 d8 seen at the VA this session (reply sig d9442404d81d08cd5300 trimmed to 5)

static void *DynArr_ElementPtrInline(CDynArray *arr, int32_t idx);  // defined below (0x004352b0 mirror)

typedef void (__attribute__((thiscall)) *HF_V_Init)(CHeightfieldGrid *self);            // vtable +0x04 (TOP -> 0x004970d0, vtable read this session)
typedef void (__attribute__((thiscall)) *HF_V_PostProcess)(CHeightfieldGrid *self, void *arg); // vtable +0x0c (TOP -> 0x004971c0)

static uint32_t F2U(float f) { uint32_t u; memcpy(&u, &f, 4); return u; }

CHeightfieldGrid *__attribute__((thiscall)) CMeshGeometryExtractor_BuildHeightfieldFromMesh(
    CMeshGeometryExtractor *self, float margin, void *p2, int32_t p3, int32_t p4)
{
    uint32_t *pExt = (uint32_t *)&self->m_extractor;
    unsigned char signScratch[0x20];                       // 0x004921c9 LEA ECX,[E0+0x40]; the
    MeshSlice_InitSignLookupTable(signScratch);            // 0x00461540 body never touches "this"

    if (CMeshGeometryExtractor_ExtractTransformedVertices(self) == 0)  // 0x004921d6-1df
        return NULL;

    int32_t nVerts = (self->m_pArray != NULL) ? self->m_pArray->nCount : 0; // 0x004921eb-1f9
    float minX = 0.0f, maxX = 0.0f, minZ = 0.0f, maxZ = 0.0f;  // frame +0x1c/+0x14/+0x18/+0x10
    for (int32_t i = 0; i < nVerts; i++) {                 // 0x004921fd JLE, 0x0049229e-2a0 JL
        const float *v = *(const float **)DynArr_ElementPtrInline(self->m_pArray, i); // 0x00492203-20f
        float vx = v[0], vz = v[2];                        // v[1] also stored (+0x38), unused
        if (i == 0) {                                      // 0x00492225 JNZ
            minX = maxX = vx;
            minZ = maxZ = vz;                              // 0x00492227-237
        } else {
            if (!(minX <= vx)) minX = vx;                  // 0x0049223d-4a: TEST AH,1 - C0 = LT-or-NaN
            if (vx > maxX) maxX = vx;                      // 0x00492256-65: TEST AH,0x41 JNZ = strict >
            if (!(minZ <= vz)) minZ = vz;                  // 0x0049226d-7a
            if (vz > maxZ) maxZ = vz;                      // 0x00492286-95
        }
    }

    // margin (0x004922a6-0x004922d0: FSUB/FADD dword, single round on FSTP)
    minX = (float)((ld)minX - (ld)margin);
    minZ = (float)((ld)minZ - (ld)margin);
    maxX = (float)((ld)maxX + (ld)margin);
    maxZ = (float)((ld)maxZ + (ld)margin);
    CHeightfieldGrid *grid = NULL;
    void *mem = Mem_Alloc(0x68);                           // 0x004922d6 PUSH 0x68 / 0x004922ef|0x0049231f CALL 0x00523420 / 0x004922f4|0x00492324 ADD ESP,4
    if (mem != NULL) {                                     // 0x004922f7-2f9 / 0x00492327-329
        if (p4 != 0)                                       // 0x004922d4/0x004922e7-2e9 (p4 = [E0+0x80])
            grid = HF_BottomCtor((CHeightfieldGrid *)mem, F2U(minX), F2U(minZ),
                                 F2U(maxX), F2U(maxZ), F2U(margin));     // 0x004922fb-0x00492316
        else
            grid = HF_TopCtor((CHeightfieldGrid *)mem, F2U(minX), F2U(minZ),
                              F2U(maxX), F2U(maxZ), F2U(margin));        // 0x0049231f-0x00492346
    }
    if (grid == NULL)                                      // 0x0049234f XOR, 0x00492351-357
        return NULL;

    ((HF_V_Init)((void **)grid->vtbl)[0x04 / 4])(grid);    // 0x00492365-369 CALL [+0x04]

    int32_t nTri = (int32_t)pExt[0x04 / 4];                // 0x0049236c MOV EAX,[EBP+0x60]
    int32_t nX = grid->width;                              // 0x0049236f [+0x38] -> frame +0x2c
    int32_t nZ = grid->depth;                              // 0x00492372 [+0x3c] -> frame +0x28
    float *triBuf = (float *)CRT_malloc((uint32_t)(nTri * 36)); // 0x00492379 LEA *9 / SHL 2 / 0x00492388 malloc
    if (triBuf == NULL) {                                  // 0x00492394
        ((ScalarDtorFn)((void **)grid->vtbl)[0])(grid, 1); // 0x00492398-39e scalar dtor slot 0, PUSH 1
        return NULL;
    }

    // execute-buffer lock (0x004923ac-0x004923f1)
    if (pExt[0x0c / 4] == 0) {                             // 0x004923ac-3b1
        uint32_t desc[5];                                  // 0x004923b5 LEA EDX,[ESP+0x5c] = base,
                                                           // 5 dwords (D3DEXECUTEBUFFERDESC, 0x14)
        desc[0] = 0; desc[0] = 0x14;                       // 0x004923b9 dead 0-store, then dwSize
        desc[1] = 0;                                       // 0x004923c5 dwFlags
        // 0x004923c9 PUSH EDX (the Lock desc argument) shifts ESP by -4 BEFORE the last
        // three stores: [ESP+0x68]/[ESP+0x6c]/[ESP+0x70] from the new ESP are base+8/0xc/0x10,
        // i.e. dwCaps, dwBufferSize, lpData. The original zeroes ALL FIVE dwords; the old
        // "dwCaps never written" comment and the desc[5] store came from counting those
        // three stores without the PUSH (128-fix-5, 2026-11-16; pinned by the mock-Lock
        // self-test: pre-fix, the sink slot for dwCaps read back the call_stub's 0xa5 stack
        // fill - "buffer 0 differs at +0xe8: rebuilt a5a5a5a5", seen 2026-11-16). desc[4] =
        // lpData is read back at 0x004923e3 ([ESP+0x6c]) after the callee's RET 8 has
        // popped both PUSHed args and restored ESP to the pre-PUSH value.
        desc[2] = desc[3] = desc[4] = 0;                   // 0x004923ca/0x004923ce/0x004923d2
        void *pExec = *(void **)&self->m_extractor[0x00];  // 0x004923d6
        // Lock = vtable slot +0x10 (d3d.h IDirect3DExecuteBuffer: IUnknown 3 + Initialize, Lock)
        int32_t hr = (int32_t)((int32_t (__attribute__((stdcall)) *)(void *, void *))
                               (*(void ***)pExec)[0x10 / 4])(pExec, desc); // 0x004923da-3dc
        if (hr == 0)                                       // 0x004923df-3e1
            pExt[0x10 / 4] = desc[4];                      // 0x004923e3-3e7 desc.lpData -> +0x10
    }
    if (pExt[0x10 / 4] != 0)                               // 0x004923ea-3ef
        pExt[0x0c / 4]++;                                  // 0x004923f1 INC [EBP+0x68]

    // flattened triangle copy (0x004923f4-0x00492567)
    CDynArray *spans = *(CDynArray **)&self->m_extractor[0x08]; // 0x0049241a [EBP+0x64]
    float *dst = triBuf;                                   // frame +0x18 walk slot (starts +0x18, stores at -0x18)
    for (int32_t t = 0; t < nTri; t++) {                   // 0x004923fa-3fc / 0x0049255c-561
        int32_t rem = t;                                   // EBX
        uint32_t lo34 = 0, hi38 = 0;                       // frame +0x34/+0x38 stay 0 with no span match
        if (rem >= 0 && rem < nTri) {                      // 0x00492411-418 (both true in the loop)
            if (spans != NULL) {                           // 0x0049241f-428
                int32_t nSpan = spans->nCount;             // 0x00492423
                if (nSpan > 0) {                           // 0x0049242a-42c
                    for (int32_t s = 0; s < nSpan; s++) {  // 0x00492455-457
                        // 0x0049242e-0x0049244c: the s >= nCount arm (0x00492994-0x0049299f
                        // re-reads +0x04 then falls to the same count-1 slot) is DEAD: s is
                        // bounded by nSpan = the same +0x04 load; mirrored unreachable.
                        int32_t *elem = (int32_t *)((char *)spans->pData +
                                                    spans->nElemSize * s); // 0x00492444-44a IMUL
                        if (rem < elem[0]) {               // 0x0049244c-450
                            const uint8_t *triData = (const uint8_t *)pExt[0x10 / 4] +
                                                     elem[1] + (uint32_t)rem * 8; // 0x0049245b-468 LEA [ECX+rem*8]
                            lo34 = *(const uint16_t *)(triData + 0) |
                                   ((uint32_t)*(const uint16_t *)(triData + 2) << 16); // 0x0049246a [EDX]
                            hi38 = *(const uint16_t *)(triData + 4);       // 0x00492470 [EDX+4]
                            break;
                        }
                        rem -= elem[0];                    // 0x00492452
                    }
                }
            }
        }
        // three inlined 0x004352b0 lookups with AND 0xffff + bounds test
        // (0x00492477-0x00492537): out of range or NULL array -> NULL slot -> the
        // deref faults, exactly like the original (helper returns NULL).
        int32_t w0 = (int32_t)(lo34 & 0xffff);             // 0x0049247f AND [E0+0x34]
        int32_t w1 = (int32_t)((lo34 >> 16) & 0xffff);     // 0x004924c4/4cb AND [E0+0x36] (word at +0x36 = the UPPER word of the +0x34 dword)
        int32_t w2 = (int32_t)(hi38 & 0xffff);             // 0x0049250f AND [E0+0x38]
        const float *v0 = *(const float **)DynArr_ElementPtrInline(self->m_pArray, w0); // 0x004924aa-4c1
        const float *v1 = *(const float **)DynArr_ElementPtrInline(self->m_pArray, w1); // 0x004924eb-0x00492505
        const float *v2 = *(const float **)DynArr_ElementPtrInline(self->m_pArray, w2); // 0x0049252f-0x0049255e
        dst[0] = v0[0]; dst[1] = v0[1]; dst[2] = v0[2];
        dst[3] = v1[0]; dst[4] = v1[1]; dst[5] = v1[2];
        dst[6] = v2[0]; dst[7] = v2[1]; dst[8] = v2[2];    // raw dword copies, 0x004924b2-0x0049255e
        dst += 9;                                          // 0x00492542 ADD ESI,0x24
    }

    // unlock (0x00492567-0x00492579)
    pExt[0x0c / 4]--;                                      // 0x00492567 DEC [EBP+0x68]
    if (pExt[0x0c / 4] == 0) {                             // 0x0049256e JNZ
        void *pExec = *(void **)&self->m_extractor[0x00];  // 0x00492570
        ((int32_t (__attribute__((stdcall)) *)(void *))(*(void ***)pExec)[0x14 / 4])(pExec); // Unlock slot +0x14, 0x00492576
        pExt[0x10 / 4] = 0;                                // 0x00492579
    }

    // cell-centre rasterize, triangular-walk (0x00492580-0x00492899)
    int32_t lastHitTri = 0;                                // frame +0x24
    for (int32_t i1 = 0; i1 < nX; i1++) {                  // 0x00492586-2590 (limit +0x2c = width)
        for (int32_t i2 = 0; i2 < nZ; i2++) {              // 0x00492596-25a2 (limit +0x28 = depth)
            // cell coords 0x004925a8-0x004925dc: i1 via FILD/FSTP dword [ESP+0x30]
            // (0x004925a8-ac, integer < width: exact), cx chain = FLD [ESP+0x30], FMUL
            // cellSize ([EDI+0x28]), FADD minX ([EDI+8]), FADD offX ([EDI+0x20]), FSTP
            // dword [ESP+0x44] (0x004925cf); cz chain = FMUL cellSize, FADD minZ
            // ([EDI+0x10]), FADD offZ ([EDI+0x24]), FSTP [ESP+0x4c] (0x004925dc). The
            // AABB test RELOADS the rounded dwords (0x004925e7 FLD [ESP+0x44]), so both
            // must be rounded to float before use: this body sits ABOVE the
            // excess-precision=standard pragma (line 3027), so volatile float (A960c).
            volatile float cxV = (float)((ld)i1 * (ld)grid->cellSize + (ld)grid->minX + (ld)grid->offX);
            volatile float czV = (float)((ld)i2 * (ld)grid->cellSize + (ld)grid->minZ + (ld)grid->offZ);
            float cx = cxV;
            float cz = czV;
            int32_t triIdx = lastHitTri;                   // 0x004925c0-25c8
            int32_t startTri = triIdx;
            do {
                const float *tri = triBuf + (uint32_t)triIdx * 9; // 0x004925e4 LEA [EBX+EBX*8]
                // (C++: everything the gotos jump over is declared here; all without
                // initializers, so the forward gotos stay legal)
                ld e20x, e20y, e20z;
                volatile float e20xF, e20zF, e10xF, e10yF, e10zF;
                ld nx, ny, nz, a0;
                volatile float hitY, curF;
                float p2d[3];
                int32_t s0, s1, s2, inside;
                int update;
                // AABB reject (0x004925e7-0x0049268f): NaN counts as "<" in the all-below
                // arms but never as ">" in the all-above arms.
                int allBelowX = !(tri[0] <= cx) && !(tri[3] <= cx) && !(tri[6] <= cx);
                int allAboveX = (tri[0] < cx) && (tri[3] < cx) && (tri[6] < cx);
                int allBelowZ = !(tri[2] <= cz) && !(tri[5] <= cz) && !(tri[8] <= cz);
                int allAboveZ = (tri[2] < cz) && (tri[5] < cz) && (tri[8] < cz);
                if (allBelowX || allAboveX || allBelowZ || allAboveZ)
                    goto next_tri;                         // 0x00492691 XOR ECX
                // plane solve (0x00492698-0x00492735): MIXED rounding (A960c, stack
                // replayed symbolically this session). e20x/e20z also round via FST dword
                // [ESP+0x5c]/[ESP+0x64] (0x004926ba/0x004926c0) and stay 80-bit for ny;
                // e10x/e10z/e10y round via FSTP dword [ESP+0x50]/[ESP+0x58]/[ESP+0x54]
                // (0x004926c6/0x004926d2/0x004926fa) and every use below is that dword;
                // e20y never leaves the FPU stack. FSUBP at 0x004926ec builds ny, at
                // 0x00492726 nx, at 0x00492735 nz; after 0x00492735 the body enters with
                // [ST0]=ny, [1]=nx, [2]=nz (skip path pops all three, 0x0049273b-3f).
                e20x = (ld)tri[6] - (ld)tri[0];
                e20y = (ld)tri[7] - (ld)tri[1];
                e20z = (ld)tri[8] - (ld)tri[2];
                e20xF = (float)e20x;                       // 0x004926ba FST [ESP+0x5c]
                e20zF = (float)e20z;                       // 0x004926c0 FST [ESP+0x64]
                e10xF = (float)((ld)tri[3] - (ld)tri[0]);  // 0x004926c6 FSTP [ESP+0x50]
                e10zF = (float)((ld)tri[5] - (ld)tri[2]);  // 0x004926d2 FSTP [ESP+0x58]
                e10yF = (float)((ld)tri[4] - (ld)tri[1]);  // 0x004926fa FSTP [ESP+0x54]
                ny = e20x * (ld)e10zF - e20z * (ld)e10xF;       // 0x004926cc-2ec
                nx = (ld)e20zF * (ld)e10yF - e20y * (ld)e10zF;  // 0x00492700-726
                nz = e20y * (ld)e10xF - (ld)e20xF * (ld)e10yF;  // 0x00492714-735
                // 0x0049271a FCOMP 0.0f; TEST AH,0x40(C3); JZ taken -> body. With the
                // correct x87 table C3 = EQUAL-or-UNORDERED, so C3 clear (JZ, body)
                // iff ny != 0 AND not NaN. Skip path (0x0049273b XOR) runs when
                // ny == 0 OR NaN. (The reply's `ny != 0.0f` matches except that C
                // treats NaN!=0 as true -> body; original skips. NaN-safe mirror:)
                if (ny == (ld)0.0f || ny != ny)
                    goto next_tri;
                hitY = (float)((((ny * (ld)tri[7] + nx * (ld)tri[6]) + nz * (ld)tri[8])
                                      - nx * (ld)cx - nz * (ld)cz) / ny); // 0x0049273b-0x0049277f FSTP
                // p2d = { cx, hitY, cz } in 0x0049244..0x4c - the ORIGINAL keeps the
                // INTERSECTED height in p2d.y (0x0049277f FSTP lands on the p2d middle
                // dword once PUSH EBP shifts the slot), NOT 0.0f as the reply wrote.
                // Math2D only reads [0]/[2], so the value never matters for s0/s1/s2.
                p2d[0] = cx; p2d[1] = hitY; p2d[2] = cz;
                // s0 from the UNROUNDED 80-bit first area (0x0049278a-0x004927b2):
                a0 = Math2D_PointEdgeSignedArea(p2d, tri + 0, tri + 3);   // 0x00492774-0x00492785
                // 0x0049278a FCOM negEps; TEST AH,0x1(C0=LT-or-NaN): -1 iff a0<negEps OR NaN.
                // else 0x0049279e FCOMP posEps; TEST AH,0x41: 1 iff a0>posEps strict, else 0.
                s0 = (a0 < (ld)k_hfNegEps || a0 != a0) ? -1 : ((a0 > (ld)k_hfPosEps) ? 1 : 0);
                // s1/s2: a1/a2 FSTPed to FLOAT first (0x004927c1/0x004927d8), then the call.
                {
                    volatile float a1 = (float)Math2D_PointEdgeSignedArea(p2d, tri + 3, tri + 6); // 0x004927b4-0x004927c4
                    s1 = Math_SignWithEpsilon(a1);
                    volatile float a2 = (float)Math2D_PointEdgeSignedArea(p2d, tri + 6, tri + 0); // 0x004927c9-0x004927db
                    s2 = Math_SignWithEpsilon(a2);
                }
                inside = g_SignTableBase[9 * s0 + 3 * s1 + s2 + 13]; // 0x004927e0-0x004927f1 LEA chain + [ECX*4+0x5aca34]
                if (inside != 0) {                         // 0x00492800 JZ
                    lastHitTri = triIdx;                   // 0x0049280e MOV [E0+0x24] (slot reused by the build loop)
                    // slot +0x10; PUSH EBP=local_5c(outer,x) PUSH ESI=local_58(inner,z)
                    // (0x0049280a-0x0b) -> getheight(x=outer, z=inner), NOT swapped.
                    curF = (float)HF_VGetHeight(grid)(grid, i1, i2); // 0x00492812 CALL [+0x10];
                    // the return value rounds at 0x0049281c FSTP dword [ESP+0x74] and both
                    // branches below reload that dword (FLD [ESP+0x48]/FCOMP [ESP+0x74]).
                    // bottom (p4 != 0, 0x00492824-0x00492831 TEST AH,0x1 JNZ = C0):
                    //   update iff hitY < curF OR UNORDERED.
                    // top (p4 == 0, 0x00492837-0x00492844 TEST AH,0x41 JNZ -> NO update when
                    // C3|C0 set): update iff C3=0 AND C0=0, i.e. STRICT hitY > curF -
                    // equality AND NaN both mean no update (the old !(cur >= hitY) updated
                    // on NaN; asm re-read this session, A960c second finding).
                    if (p4 != 0)
                        update = !(hitY >= curF);
                    else
                        update = (hitY > curF);
                    if (update)                            // 0x00492846-0x00492851 slot +0x08
                        HF_VSetHeight(grid)(grid, i1, i2, hitY);
                    if (p3 != 0)                           // 0x00492854-0x0049285a
                        goto next_cell;                    // break the triangle scan
                }
next_tri:                                              // 0x00492691/0x004927f8 merge point
                triIdx++;                                  // 0x0049285c-0x0049286b (wrap to 0)
                if (triIdx == nTri) triIdx = 0;
                if (triIdx == startTri) goto next_cell;    // 0x0049286f-0x00492873 JNZ back
            } while (1);
        next_cell:;
        }
    }

    Mem_Free(triBuf);                                      // 0x0049289f-0x004928a8
    ((HF_V_PostProcess)((void **)grid->vtbl)[0x0c / 4])(grid, p2); // 0x004928b2-0x004928b5 slot +0x0c

    if (grid->isPacked == 0) {                             // 0x004928b8-0x004928bd JNZ -> done
        int32_t total = nZ * nX;                           // 0x004928c3-0x004928cd IMUL depth*width
        grid->packScale = (float)(((ld)grid->maxY - (ld)grid->minY) * (ld)k_hfInv255); // 0x004928c6-0x004928de
        uint8_t *packed = (uint8_t *)CRT_malloc((uint32_t)total); // 0x004928e1
        grid->packed = packed;                             // 0x004928e9 stored BEFORE the NULL test
        if (packed != NULL) {                              // 0x004928ec
            for (int32_t z = 0; z < nZ; z++) {             // 0x004928f4-0x004928ff JLE
                for (int32_t x = 0; x < nX; x++) {         // 0x00492901-0x00492908 JLE
                    // 0x00492911-0x00492933: FLD/FSUB dword/FDIV dword/FSUB qword -0.5
                    // (= + 0.5), CALL __ftol 0x00492923, AL stored at 0x00492933.
                    // __ftol (read this session, 0x005283d0..0x005283f6): FSTCW, OR AH,0xC
                    // (RC=11b truncate), FLDCW, FISTP QWORD, FLDCW restore, EAX = LOW dword
                    // of that qword - so out-of-int32 q keeps the low byte of (int64)q,
                    // while a C (int32_t)q saturates to 0x80000000 (low byte 0). Use
                    // x87_ftol (A960c 4th finding).
                    ld q = ((ld)grid->heights[(uint32_t)z * nX + x] - (ld)grid->minY)
                           / (ld)grid->packScale - (ld)k_hfNegHalf;
                    packed[(uint32_t)z * nX + x] = (uint8_t)x87_ftol(q);
                }
            }
            Mem_Free(grid->heights);                       // 0x00492952-0x00492956
            grid->heights = NULL;                          // 0x00492962
            g_nHeightfieldAllocBytes_5b73e0 += -3 * total;           // 0x0049295b-0x0049297c ECX = total*4 - total, NEG, [0x005b73e0]
            grid->isPacked = 1;                            // 0x00492981
        }
    }
    return grid;                                           // 0x00492988 MOV EAX,EDI
}
RE_REPLACE_SIG(0x004921c0, CMeshGeometryExtractor_BuildHeightfieldFromMesh, "src/game/terrain.cpp", "83ec605355");

#ifdef STRAT_STANDALONE
// 0x004921a0 extractor vtable entry 1 (+0x04, gen_data slot 0x0053cd24): a
// 12-byte THUNK (raw bytes from Ghidra read_memory 0x004921a0 THIS session):
// MOV EAX,[ESP+8] (arg2 bits); MOV EDX,[ESP+4] (arg1); PUSH 0; PUSH 0;
// PUSH EAX; PUSH EDX; CALL 0x004921c0; RET 8 (8b442408 8b542404 6a00 6a00 50
// 52 e80d000000 c20800). So entry1(self, arg1, arg2) =
// BuildHeightfieldFromMesh(self, margin = arg1, p2 = arg2 bits, p3 = 0,
// p4 = 0); the callee's CHeightfieldGrid* result is returned unchanged.
extern "C" CHeightfieldGrid *__attribute__((thiscall)) MeshGeomExtractor_VtBuildHeightfield_004921a0(CMeshGeometryExtractor *self, float cellSize, uint32_t p2Bits)
{
    return CMeshGeometryExtractor_BuildHeightfieldFromMesh(
        self, cellSize, (void *)(uintptr_t)p2Bits, 0, 0);
}
#endif // STRAT_STANDALONE

// 0x00492a20 CMeshGeometryExtractor_ExtractTransformedVertices: thiscall, RET
// (plain c3; no stack args, no ADD ESP at the call site 0x004921d8), size 415,
// body 00492a20..00492bbe read IN FULL via fnctx THIS session. Builds the flat
// vertex buffer at +0x78 and appends EACH vertex's ADDRESS (elemSize=4 slots)
// to the CDynArray at +0x70. Callees seen: 0x00523420 (Mem_Alloc here),
// 0x004c8360, 0x005231c0, 0x00527ee0.
// Frame (SUB ESP,0x24 + PUSH EBX/EBP/ESI/EDI, ESI=this, ESP=E-0x34, locals at
// E-0x24..E-0x11, 3-float scratch at E-0xc..E-0x4): E-0x24 = i; E-0x20 = off
// (byte offset, +0xc per done element); E-0x1c = this; E-0x18 = inspector
// (this+0x48, LEA once at 00492a8e); E-0x14 = curPos address; E-0x10 = nTri.
// Corrections vs the reply (ALL visible in the asm above):
//  * loop bound is the CACHED nTri (00492b81 CMP EAX,[ESP+0x24] JGE) - the
//    inspector nTri is re-read ONLY by the 00492a41 load before the loop;
//  * +0x50 is read as nTri here (reply agrees, as inspector+8);
//  * the CALL 0x004c8360 has NO ADD ESP after it (00492aa8-ae) -> callee pops
//    (idx,outBuf): thiscall RET 8;
//  * the MOVSD/MOVSB source is LEA ESI,[ESP+0x20] = the SLOT holding the
//    current vertex address (00492b61), so the array stores THAT pointer
//    value, not 12 vertex bytes;
//  * if the grow/append path was NOT taken this iteration (realloc FAIL, or
//    the initial capacity >= nTri so the 00492ae1 JNZ bypasses it), ESI at
//    00492b61 is still this (00492b96/00492bab restore it) and the MOVSD
//    copies dword[this+0x20] - faithful quirk, modelled by &self->m_bFreeArrayElements;
//  * the zero-init memset (00492b21-36: ECX=newBytes-oldBytes = growBy*
//    elemSize, EDI = newData + oldBytes) actually zeroes newData+oldBytes..
//    +growBy*elemSize - one element FEWER than the reply's "newBytes-oldBytes"
//    from newData (which overshoots the buffer when oldBytes = capacity*elemSize);
//  * nTri == 0 allocates 4 bytes, skips the loop (00492a80 JLE) and returns 1
//    with +0x44 set;
//  * count-1 (00492a67) is stored into the curPos slot but overwritten at
//    00492acd before every read - dead, kept in comments;
//  * +0x70 NULL -> return 0 (00492ad5 JZ 00492ba1 = XOR EAX,EAX + epilogue,
//    re-read 2026-11-08); realloc NULL -> 00492b07 JZ 00492ba1 -> return
//    0 with +0x44 left CLEAR (00492baf unreachable);
//  * the memmove at 00492b4d-56 shifts the tail (count-EBP)*(elemSize) bytes
//    at dest to dest+elemSize when count-EBP > 0 (can only fire when
//    capacity > count).
// Header count at buf[0] is written (00492a62) and never read again.
// M140u-2 (session 541): noinline in BOTH builds. In the standalone exe GCC otherwise
// inlines this body into the caller 0x00461b70 (same TU); diff_emulate then loses the
// direct call site (0x00492a20 drops out of nc), runs the 1998 Extract natively while
// the new-side lifted RE_FUNC site 004c8360 (Inspector_GetTransformedVertexPosition)
// lands in nnat, and the wrapper's own inlined TransformVertex clone escapes its stub
// and dereferences the fixture's random pExecBuf (end:ret/fault on seed 1874978067).
// With noinline both sides pair the callee stub-vs-stub - same fix class as the
// M140u-1 StepAnimChannel case (component.cpp:2734 GetPrimaryEnergyDemand pattern).
int32_t __attribute__((noinline)) __attribute__((thiscall)) CMeshGeometryExtractor_ExtractTransformedVertices(CMeshGeometryExtractor *self)
{
    if (self->m_bVerticesExtracted != 0)                  // 00492a2d-32
        return 1;                                         // 00492a34
    // 00492a41 MOV EDI,[ESI+0x50] = m_inspector+0x08 = the execute buffer's VERTEX count
    // (inspector ctor 0x004c8077 stores D3DEXECUTEDATA.dwVertexCount there). Until
    // 2026-11-08 this read m_extractor+0x08 (self+0x64) = the span CDynArray POINTER, so
    // a heap address became the loop count: a huge alloc plus endless grow-reallocs
    // (W11 mission-load "collider hang").
    int32_t nTri = *(int32_t *)((uint8_t *)&self->m_inspector + 0x08);
    uint32_t *hdr = (uint32_t *)Mem_Alloc((uint32_t)nTri * 12u + 4u); // 00492a48-58 (PUSH; CALL 00523420; ADD ESP,4)
    if (hdr != NULL) {                                    // 00492a5b
        hdr[0] = (uint32_t)nTri;                          // 00492a62 MOV [EAX],EDI (never read again)
        (void)(nTri - 1);                                 // 00492a5f LEA EDX,[EDI-1] -> dead stack
                                                          // slot write at 00492a67, overwritten per
                                                          // iteration before any read (slot E-0x14)
    }
    float *pPos = (float *)(hdr ? (void *)(hdr + 1) : NULL); // EAX after ADD EAX,4 / XOR at 00492a6d
    self->m_pVertexPositions = pPos;                      // 00492a71 stored BEFORE the NULL test
    if (pPos == NULL)
        return 0;                                         // 00492a76-7d
    int32_t i = 0;                                        // 00492a80
    if (nTri > 0) {                                       // 00492a7e/88 JLE -> 00492baf
        int32_t off = 0;                                  // 00492a97 (slot E-0x20)
        void *insp = &self->m_inspector;                  // 00492a8e/93 (slot E-0x18, LEA once)
        do {
            // Original stack window seen by the MOVSD source at 00492b61
            // (LEA ESI,[ESP+0x20] = E-0x14): {curPos(E-0x14), cached nTri
            // (E-0x10), buf[0..2](E-0xc..E-0x4)} - the 3-float scratch sits
            // right ABOVE those two slots, so mirror the order in one array.
            void *slotWin[5];
            float *buf = (float *)&slotWin[2];            // E-0xc..E-0x4
            Inspector_GetTransformedVertexPosition(insp, i, buf); // 00492a9f-aa8 PUSH buf,idx; CALL 0x004c8360; RET 8 (NO ADD ESP)
            *(float *)((uint8_t *)pPos + off + 0x0) = buf[0];  // 00492aae-b7 (EAX=[ESI+0x78]; ADD EAX,EDI)
            *(float *)((uint8_t *)pPos + off + 0x4) = buf[1];  // 00492ab9-bd
            *(float *)((uint8_t *)pPos + off + 0x8) = buf[2];  // 00492ac0-c4
            slotWin[0] = (uint8_t *)pPos + off;           // 00492ac7-cd MOV [E-0x14],(pPos+off)
            slotWin[1] = (void *)(uintptr_t)(uint32_t)nTri; // E-0x10 cached nTri (00492a44)
            CDynArray *arr = self->m_pArray;              // 00492aca (+0x70 re-read EVERY iteration)
            if (arr == NULL)                              // 00492acf TEST/JZ 00492ba1: XOR EAX,EAX + epilogue
                return 0;                                 // = return 0 with +0x44 CLEAR (was a loop-continue until 2026-11-08)
            {
                int32_t cnt = arr->nCount;                // 00492adb EBP=[EBX+4]
                int32_t cap = arr->nCapacity;             // 00492ade EAX=[EBX+c]
                if (cnt == cap) {                         // 00492ae1 CMP EBP,EAX; JNZ 00492b38
                    int32_t esz = arr->nElemSize;         // 00492ae5 [EBX+8]
                    int32_t oldBytes = esz * cap;         // 00492aed IMUL ESI,EAX (EAX=cap)
                    int32_t newBytes = esz * (cap + arr->nGrowBy); // 00492af0-af2 (re-reads +0x10)
                    void *nd = CRT_realloc(arr->pData, (size_t)(uint32_t)newBytes); // 00492af7-af9 PUSH newBytes,pData; CALL 005231c0; ADD ESP,8
                    if (nd == NULL)                       // 00492b05 TEST; JZ 00492ba1
                        return 0;                         // reaches tail 00492ba1 -> +0x44 stays CLEAR
                    arr->pData = nd;                      // 00492b15 MOV [EBX],EDX
                    arr->nCapacity = cap + arr->nGrowBy;  // 00492b10-17 (re-reads +0x10 AGAIN)
                    if (arr->bZeroInit != 0)              // 00492b1a TEST [EBX+0x14]; JZ 00492b38
                        // 00492b21-36: EDI = newData+oldBytes, length
                        // newBytes-oldBytes = growBy*elemSize -> STOSD/MOVSB
                        // zeroes the growBy NEW slots only. The reply's wording
                        // matches; with the ctor's cap8/grow8 this first growth
                        // writes 16*4 into a 0x20 buffer - the ORIGINAL's own
                        // overshoot quirk (kept, mirrors the asm exactly).
                        memset((uint8_t *)nd + (uint32_t)oldBytes, 0,
                               (size_t)(uint32_t)(newBytes - oldBytes));
                }
                // place the element (00492b38-90): ECX=[EBX+8], dest=pData+EBP*ECX
                int32_t esz = arr->nElemSize;             // 00492b38 (re-read)
                uint8_t *dest = (uint8_t *)arr->pData + (uint32_t)cnt * (uint32_t)esz; // 00492b3b-42
                if (arr->nCount - cnt > 0)                // 00492b44-4b: [EBX+4] re-read minus
                                                          // EBP (written 00492adb) == 0 ALWAYS ->
                                                          // the tail-shift memmove is DEAD in the
                                                          // original; kept visible, never taken
                    CRT_memmove(dest + esz, dest,           // 00492b50 PUSH n, 00492b54 PUSH EDI=dest, 00492b55 PUSH dest+esz
                                 (size_t)(uint32_t)((arr->nCount - cnt) * esz)); // 00492b56: memmove(dest+esz, dest, n)
                // 00492b61-7c: REP MOVSD (esz>>2) + MOVSB (esz&3), ESI = the
                // slot window at E-0x14: with elemSize=4 the stored value IS
                // the curPos POINTER (what +0x70 collects); elemSize=12 would
                // store {curPos, cached nTri, buf[0]} - modelled by slotWin.
                memcpy(dest, slotWin, (size_t)(uint32_t)esz);
                arr->nCount = cnt + 1;                    // 00492b7e/85/89 MOV EDI,[EBX+4]; INC; MOV [EBX+4]
            }
            i++;                                          // 00492b86
            off += 12;                                    // 00492b79/90 (ADD EDX,0xc; MOV [E-0x20],EDX)
        } while (i < nTri);                               // 00492b81-94 CMP EAX(i+1),[ESP+0x24] CACHED nTri; JGE exit
    }
    self->m_bVerticesExtracted = 1;                       // 00492bb5
    return 1;                                             // 00492baf
}
RE_REPLACE_SIG(0x00492a20, CMeshGeometryExtractor_ExtractTransformedVertices, "world", "83ec245355"); // first 5 bytes 83 ec 24 53 55 seen at the VA in the fnctx asm dump (reply sig already 5 bytes)

// 0x00461797..0x004617e2 (inlined three times in the ctor): malloc(0x18) header
// plus a malloc(0x20) element buffer, {0 count, 4 elemSize, 8 cap, 8 growBy, 0
// zeroInit}; the header is freed again when the buffer malloc fails.
static CDynArray *MeshColliderBuilder_NewDynArray(void)
{
    CDynArray *arr = (CDynArray *)CRT_malloc(0x18);   // 0x00461797
    if (arr == NULL)                                  // 0x004617a5
        return NULL;                                  // 0x004617ae
    void *buf = CRT_malloc(0x20);                     // 0x004617b2
    arr->pData = buf;                                 // 0x004617be (before the test)
    if (buf == NULL) {                                // 0x004617c0
        Mem_Free(arr);                                // 0x004617c3
        return NULL;                                  // 0x004617cb
    }
    arr->nCount = 0;                                  // 0x004617cf
    arr->nElemSize = 4;                               // 0x004617d2
    arr->nCapacity = 8;                               // 0x004617d9
    arr->nGrowBy = 8;                                 // 0x004617dc
    arr->bZeroInit = 0;                               // 0x004617df
    return arr;
}

// ============================================================================
// 0x00461780: thiscall(ECX = self; stack: arg1, arg2), RET 8 (0x004618af
// `c20800`). CMeshColliderBuilder ctor: base ctor 0x00491f80 forwards both
// args, then three CDynArrays at +0x7c/+0x84/+0x8c with their own "own the
// elements" flags at +0x80/+0x88/+0x90 set to 1, the derived vtable, and
// finally +0x80 = 0 and +0x94 = 0. NOT TESTABLE (CRT heap): whole body
// 0x00461780..0x004618af read against the asm THIS session (fnctx output).
// Note the asm interleaves the next header's PUSH 0x18 with the previous
// store/flag (0x004617e2-0x004617e7, 0x00461833-0x0046183b): no behavioural
// difference, so the C keeps the natural order. Returns this (0x004618a9).
// ============================================================================
MeshColliderBuilder *__attribute__((thiscall)) MeshColliderBuilder_Ctor(
    MeshColliderBuilder *self, uint32_t arg1, uint32_t arg2)
{
    MeshGeomExtractor_Ctor((CMeshGeometryExtractor *)self,
                           (void *)(uintptr_t)arg1, (uint32_t *)(uintptr_t)arg2); // 0x0046178a..0x00461792
    self->arr7c  = MeshColliderBuilder_NewDynArray();  // 0x004617e4
    self->flag80 = 1;                                     // 0x004617e7
    self->arr84  = MeshColliderBuilder_NewDynArray();     // 0x00461835
    self->flag88 = 1;                                     // 0x0046183b
    self->arr8c  = MeshColliderBuilder_NewDynArray();     // 0x00461887
    self->flag90 = 1;                                     // 0x0046188d
    self->vtable = VT_MESHCOLLIDERBUILDER;                // 0x00461897
    self->flag80 = 0;                                     // 0x0046189d
    self->obj94  = NULL;                                  // 0x004618a3
    return self;                                          // 0x004618a9
}
RE_REPLACE_SIG(0x00461780, MeshColliderBuilder_Ctor, "src/game/terrain.cpp", "8b44240853");

// ============================================================================
// 0x00461a10: thiscall(ECX = self), RET 0 (0x00461b47 `c3` - NON-deleting: no
// flags arg, no free(self)). Body 0x00461a10..0x00461b47 read against the asm
// THIS session. NOT TESTABLE (heap + vtable objects). Order and forms:
//  * +0x00 = 0x0053c290 at 0x00461a1b (mid-destruction vtable).
//  * +0x94 object: vt[0](obj94, 3) at 0x00461a25..29 (deleting dtor, ECX = obj).
//  * flag90 -> arr8c elements vt[0](e, 1) (0x00461a2b..0x00461a64): count and
//    data are loaded separately, each guarded by ITS OWN TEST of the header
//    (0x00461a3b and 0x00461a46) - a NULL data with count > 0 faults in the
//    loop, kept faithful; loop is DEC/JNZ over the count (0x00461a60..64).
//  * arr8c header + data freed with 0x00523220 (cdecl PUSH/ADD ESP,4), the
//    header pointer RE-READ from +0x8c at 0x00461a66 (not kept from the loop).
//  * flag88 -> arr84 elements freed with 0x00523220 (plain free, NOT a dtor).
//  * arr84 header/data freed (0x00461ac4).
//  * flag80 -> arr7c elements vt[0](e, 1) (0x00461ae6..0x00461b1c).
//  * arr7c header/data freed (0x00461b1e).
//  * base dtor CALL 0x00492110 with ECX = self at 0x00461b3f.
// ============================================================================
void __attribute__((thiscall)) MeshColliderBuilder_Dtor(MeshColliderBuilder *self)
{
    self->vtable = VT_MESHCOLLIDERBUILDER;         // 0x00461a1b

    if (self->obj94 != NULL) {                     // 0x00461a15..0x00461a23
        void **vt = *(void ***)self->obj94;
        ((ScalarDtorFn)vt[0])(self->obj94, 3);     // 0x00461a25..0x00461a29
    }

    if (self->flag90 != 0) {                       // 0x00461a2b
        CDynArray *a = self->arr8c;                // 0x00461a35
        int32_t n = (a != NULL) ? a->nCount : 0;   // 0x00461a3b..0x00461a44
        void **items = (a != NULL) ? (void **)a->pData : NULL;  // 0x00461a46..4a
        for (int32_t i = 0; i < n; i++) {          // 0x00461a4c..0x00461a64
            void *e = items[i];                    // 0x00461a54
            if (e != NULL) {
                void **vt = *(void ***)e;
                ((ScalarDtorFn)vt[0])(e, 1);       // 0x00461a5a..0x00461a5e
            }
        }
    }

    {   // free arr8c (0x00461a66..0x00461a85): header re-read from +0x8c
        CDynArray *a = self->arr8c;
        if (a != NULL) {
            if (a->pData != NULL) Mem_Free(a->pData);   // 0x00461a76
            Mem_Free(a);                                // 0x00461a80
        }
    }

    if (self->flag88 != 0) {                       // 0x00461a88
        CDynArray *a = self->arr84;                // 0x00461a92
        int32_t n = (a != NULL) ? a->nCount : 0;   // 0x00461a98..0x00461aa1
        void **items = (a != NULL) ? (void **)a->pData : NULL;  // 0x00461aa3..aa7
        for (int32_t i = 0; i < n; i++) {          // 0x00461aa9..0x00461ac2
            if (items[i] != NULL)
                Mem_Free(items[i]);                // 0x00461ab6 (plain free)
        }
    }

    {   // free arr84 (0x00461ac4..0x00461ae3)
        CDynArray *a = self->arr84;
        if (a != NULL) {
            if (a->pData != NULL) Mem_Free(a->pData);   // 0x00461ad5
            Mem_Free(a);                                // 0x00461ade
        }
    }

    if (self->flag80 != 0) {                       // 0x00461ae6
        CDynArray *a = self->arr7c;                // 0x00461af0
        int32_t n = (a != NULL) ? a->nCount : 0;   // 0x00461af5..0x00461afc
        void **items = (a != NULL) ? (void **)a->pData : NULL;  // 0x00461afe..b02
        for (int32_t i = 0; i < n; i++) {          // 0x00461b04..0x00461b1c
            void *e = items[i];                    // 0x00461b0c
            if (e != NULL) {
                void **vt = *(void ***)e;
                ((ScalarDtorFn)vt[0])(e, 1);       // 0x00461b12..0x00461b16
            }
        }
    }

    {   // free arr7c (0x00461b1e..0x00461b3a)
        CDynArray *a = self->arr7c;
        if (a != NULL) {
            if (a->pData != NULL) Mem_Free(a->pData);   // 0x00461b2c
            Mem_Free(a);                                // 0x00461b35
        }
    }

    MeshGeomExtractor_Dtor((CMeshGeometryExtractor *)self); // 0x00461b3d..0x00461b3f
}
RE_REPLACE_SIG(0x00461a10, MeshColliderBuilder_Dtor, "src/game/terrain.cpp", "538bd95657");

// ============================================================================
// M142l-3 batch C (session 567): the four remaining terrain.cpp lifted roots.
// Every body read THIS session from decomp/strat_all.asm (slices 125717..
// 125885 = 0x004618c0 full; 126031..12603d = 0x00461b50; 127343..127392 =
// 0x004627e0/0x00462800). 0x00461f10's body was already in entities.cpp
// (batch E) and is un-guarded + hooked THERE this session.
// Vtable rows (Ghidra get_xrefs_to THIS session): 0x004618c0 = the only ref
// 0x0053c290+0x00; 0x00461b50 = the only ref 0x0053c294 (+0x04 of the SAME
// table 0x0053c290 - the in-destruction table the dtors store at 0x004618cb /
// 0x00461a1b).
// ============================================================================

// 0x004618c0: scalar deleting dtor of the 0x0053c290 table, 332 B,
// thiscall(self, flags; bit0 read as a byte TEST at 0x004619f4) RET 4.
// Sequence (all sites from the slice above): vtable = 0x0053c290 (0x004618cb),
// obj94 vt[0](obj94, 3) (0x004618c5..d9), flag90 -> arr8c items vt[0](e,1)
// (0x004618db..0x00461914, count/data each TEST the header separately, a NULL
// data with count > 0 faults inside the loop - kept), free arr8c data+header
// (header re-read 0x00461916), flag88 -> arr84 items PLAIN free (0x00461965),
// free arr84 data+header (re-read 0x00461974), flag80 -> arr7c items vt[0](e,1)
// (0x00461996..0x004619cc), free arr7c (re-read 0x004619ce), base dtor
// 0x00492110 ECX = self (0x004619ed), free self iff flags&1 (0x004619f4..
// 0x00461a01), return this (0x00461a05). Same shape as 0x00461a10 (hooked
// above) plus the flag tail.
MeshColliderBuilder *__attribute__((thiscall)) MeshColliderBuilder_ScalarDeletingDtor(
    MeshColliderBuilder *self, int32_t flags)
{
    self->vtable = VT_MESHCOLLIDERBUILDER;         // 0x004618cb
    if (self->obj94 != NULL) {                     // 0x004618c5..d3
        void **vt = *(void ***)self->obj94;
        ((ScalarDtorFn)vt[0])(self->obj94, 3);     // 0x004618d5..d9
    }
    if (self->flag90 != 0) {                       // 0x004618db
        CDynArray *a = self->arr8c;                // 0x004618e5
        int32_t n = (a != NULL) ? a->nCount : 0;   // 0x004618eb..f4
        void **items = (a != NULL) ? (void **)a->pData : NULL;  // 0x004618f6..fa
        for (int32_t i = 0; i < n; i++) {          // 0x004618fc..0x00461914
            void *e = items[i];
            if (e != NULL) {
                void **vt = *(void ***)e;
                ((ScalarDtorFn)vt[0])(e, 1);       // 0x0046190a..0x0046190e
            }
        }
    }
    {   // free arr8c (0x00461916..35), header re-read at 0x00461916
        CDynArray *a = self->arr8c;
        if (a != NULL) {
            if (a->pData != NULL) Mem_Free(a->pData);   // 0x00461926
            Mem_Free(a);                                // 0x0046192f
        }
    }
    if (self->flag88 != 0) {                       // 0x00461938
        CDynArray *a = self->arr84;                // 0x00461942
        int32_t n = (a != NULL) ? a->nCount : 0;   // 0x00461948..51
        void **items = (a != NULL) ? (void **)a->pData : NULL;  // 0x00461953..57
        for (int32_t i = 0; i < n; i++) {          // 0x00461959..72
            if (items[i] != NULL)
                Mem_Free(items[i]);                // 0x00461965 (plain free, not a dtor)
        }
    }
    {   // free arr84 (0x00461974..93), header re-read at 0x00461974
        CDynArray *a = self->arr84;
        if (a != NULL) {
            if (a->pData != NULL) Mem_Free(a->pData);   // 0x00461984
            Mem_Free(a);                                // 0x0046198d
        }
    }
    if (self->flag80 != 0) {                       // 0x00461996
        CDynArray *a = self->arr7c;                // 0x004619a0
        int32_t n = (a != NULL) ? a->nCount : 0;   // 0x004619a3..ac
        void **items = (a != NULL) ? (void **)a->pData : NULL;  // 0x004619ae..b2
        for (int32_t i = 0; i < n; i++) {          // 0x004619b4..cc
            void *e = items[i];
            if (e != NULL) {
                void **vt = *(void ***)e;
                ((ScalarDtorFn)vt[0])(e, 1);       // 0x004619c2..c6
            }
        }
    }
    {   // free arr7c (0x004619ce..ea), header re-read at 0x004619ce
        CDynArray *a = self->arr7c;
        if (a != NULL) {
            if (a->pData != NULL) Mem_Free(a->pData);   // 0x004619db
            Mem_Free(a);                                // 0x004619e4
        }
    }
    MeshGeomExtractor_Dtor((CMeshGeometryExtractor *)self); // 0x004619ed..ef (0x00492110)
    if (flags & 1)                                   // 0x004619f4 TEST byte [ESP+0x10],1
        Mem_Free(self);                              // 0x004619fb..0x00461a01
    return self;                                     // 0x00461a05 MOV EAX,EBX; RET 4
}
RE_REPLACE_SIG(0x004618c0, MeshColliderBuilder_ScalarDeletingDtor, "terrain", "538bd95657");

// 0x00461b50: 22-B thunk = vtable 0x0053c290 slot +0x04 (Ghidra xrefs this
// session: only DATA ref 0x0053c294). Raw: 8b442408 8b542404 6a00 6a01 50 52
// e85d060300 c20800 -> PUSH 0; PUSH 1; PUSH [E+8]; PUSH [E+4]; CALL 0x004921c0
// (hooked above in this file); ECX passes through (thiscall forward); RET 8.
// = BuildHeightfieldFromMesh(self, margin = [E+4], p2 bits, p3 = 1, p4 = 0);
// the CHeightfieldGrid* result is returned unchanged.
CHeightfieldGrid *__attribute__((thiscall)) MeshColliderBuilder_VtBuildHeightfield_00461b50(
    CMeshGeometryExtractor *self, float margin, uint32_t p2Bits)
{
    return CMeshGeometryExtractor_BuildHeightfieldFromMesh(
        self, margin, (void *)(uintptr_t)p2Bits, 1, 0);
}
RE_REPLACE_SIG(0x00461b50, MeshColliderBuilder_VtBuildHeightfield_00461b50, "terrain", "8b4424088b");

// The two MeshSliceEdge dtors (0x004627e0 / 0x00462800) are further down,
// right after the MeshSliceEdge struct (M142l-3 batch C).

// A contour polygon list: count + an array of {count, float* xyz verts} pairs.
// Layout asm-checked THIS session at 0x004620d0 (entries[i] stride 8, verts at
// +4 - `MOV ECX,[EAX + EDI*0x8 + 0x4]` at 0x004620e3) and in 0x00462120 below.
struct ContourEntry {
    int32_t  count;    // +0x00
    float   *verts;    // +0x04 (3 floats per vertex)
};
static_assert(sizeof(ContourEntry) == 0x08, "ContourEntry size");
static_assert(offsetof(ContourEntry, count) == 0x00, "ContourEntry::count");
static_assert(offsetof(ContourEntry, verts) == 0x04, "ContourEntry::verts");

struct ContourList {
    int32_t       count;    // +0x00
    ContourEntry *entries;  // +0x04
};
static_assert(sizeof(ContourList) == 0x08, "ContourList size");
static_assert(offsetof(ContourList, count) == 0x00, "ContourList::count");
static_assert(offsetof(ContourList, entries) == 0x04, "ContourList::entries");

// ============================================================================
// 0x004620d0: fastcall(ECX = self, EDX = freeVerts), RET 0. NOT TESTABLE
// (0x00523220 frees the heap buffers). Body 0x004620d0..0x00462112 read
// against the asm THIS session:
//  * freeVerts == 0 OR count <= 0 skips the element loop (0x004620d2 TEST
//    EDX / JZ 0x004620f7, 0x004620de JLE 0x004620f7).
//  * per element: free(entries[i].verts) with NO NULL guard (0x004620e7..e8,
//    free(NULL) is a no-op); the count is RE-READ from [ESI] every iteration
//    (0x004620ed) and compared JL (signed), nothing changes it.
//  * then free(entries) unconditionally (0x004620f7..0x004620fb), entries = 0
//    (0x00462103) and count = 0 (0x0046210a) - the list object itself is kept.
// ============================================================================
void __attribute__((fastcall)) ContourList_Free(ContourList *self, int32_t freeVerts)
{
    if (freeVerts != 0) {                              // 0x004620d2
        for (int32_t i = 0; i < self->count; i++)      // 0x004620d8..0x004620f5
            Mem_Free(self->entries[i].verts);          // 0x004620e7..0x004620e8
    }
    Mem_Free(self->entries);                           // 0x004620f7..0x004620fb
    self->entries = NULL;                              // 0x00462103
    self->count = 0;                                   // 0x0046210a
}
RE_REPLACE_SIG(0x004620d0, ContourList_Free, "src/game/terrain.cpp", "565785d28b");

// One edge of a mesh-slice contour loop. Only +0x00 (vtable) and +0x04 are read
// here: 0x00462215 loads the object from the arr8c slot and 0x00462221 reads
// [obj+0x04] as the start-vertex index. The full 0x1c-byte layout is a reply
// claim (MeshSliceEdge_Ctor 0x00462e90 lands in a later chunk and pins it).
// Full 0x1c layout pinned by chunk 3 (this session, PREP P065g): the ctor
// 0x00462e90 sets vtable 0x0053c2ac and clears +0x0c; the base dtor
// 0x00462ea0 stores vtable 0x0053c2b0 (Ghidra read_memory THIS session: the
// dwords at 0x0053c2ac / 0x0053c2b0 hold 0x00462800 / 0x004627e0 - vtable
// slots). +0x10..+0x1b are not touched by these bodies.
struct MeshSliceEdge {
    void    *vtable;            // +0x00 (0x0053c2ac ctor / 0x0053c2b0 base dtor)
    int32_t  vStart;            // +0x04 (0x00462221)
    int32_t  vEnd;              // +0x08
    int32_t  unk_0x0c;          // +0x0c (cleared by the ctor 0x00462e90)
    unsigned char unk_0x10[0x0c]; // +0x10..+0x1b
};
static_assert(sizeof(MeshSliceEdge) == 0x1c, "MeshSliceEdge size");
static_assert(offsetof(MeshSliceEdge, vtable) == 0x00, "MeshSliceEdge::vtable");
static_assert(offsetof(MeshSliceEdge, vStart) == 0x04, "MeshSliceEdge::vStart");
static_assert(offsetof(MeshSliceEdge, vEnd) == 0x08, "MeshSliceEdge::vEnd");
static_assert(offsetof(MeshSliceEdge, unk_0x0c) == 0x0c, "MeshSliceEdge::unk_0x0c");

// M142l-3 batch C (session 567), two dtors over this struct - asm read THIS
// session from decomp/strat_all.asm 127343..127392.
// 0x004627e0: MeshSliceEdge scalar deleting dtor (single record), 32 B:
// TEST byte flag bit0 (0x004627e7), store vtable 0x0053c2b0 (0x004627e9,
// AFTER the TEST - flags survive the MOV), free self iff bit0 (0x004627f1..
// 0x004627f7), return self (0x004627fa) RET 4.
MeshSliceEdge *__attribute__((thiscall)) MeshSliceEdge_ScalarDeletingDtor(MeshSliceEdge *self, int32_t flags)
{
    self->vtable = (void *)(uintptr_t)0x0053c2b0u;  // 0x004627e9 (base dtor vtable)
    if (flags & 1)                                  // 0x004627e7 TEST AL,1 / 0x004627ef JZ
        Mem_Free(self);                             // 0x004627f1..f7
    return self;                                    // 0x004627fa; RET 4
}
RE_REPLACE_SIG(0x004627e0, MeshSliceEdge_ScalarDeletingDtor, "terrain", "8a44240456");

// 0x00462800: MeshSliceEdge ARRAY dtor, 83 B, thiscall(self, byte flags)
// RET 4, returns self. self = first element of a 0x1c-stride record array
// with the count header at [self-4] (same block shape the 0x004629b0 body
// built via 0x00462e90 ctors). flags bit1 path (0x00462809 JZ -> else):
// store the base vtable 0x0053c2b0 in EVERY element, descending (0x0046281f-
// 0x00462829, EAX starts at self + 7n*4 and SUB 0x1c per pass; the DEC/JS at
// 0x00462818/1c skips the stores when n <= 0), then Mem_Free(block = self-4)
// (0x0046282b-31). Bit0 is NOT consulted on this path. Else path
// (0x0046283a-50): vtable store on element 0, Mem_Free(self) iff bit0.
MeshSliceEdge *__attribute__((thiscall)) MeshSliceEdgeArray_ScalarDeletingDtor(MeshSliceEdge *self, int32_t flags)
{
    if (flags & 2) {
        const int32_t n = *(const int32_t *)((const uint8_t *)self - 4);  // 0x0046280b
        if (n >= 1)                                                       // 0x00462818 DEC / 0x0046281c JS
            for (int32_t k = 0; k < n; k++)                               // 0x0046281e-29 (descending)
                self[k].vtable = (void *)(uintptr_t)0x0053c2b0u;
        Mem_Free((void *)((uint8_t *)self - 4));                          // 0x0046282b-31
    } else {
        self->vtable = (void *)(uintptr_t)0x0053c2b0u;                    // 0x0046283c
        if (flags & 1)                                                    // 0x0046283a TEST / 0x00462842 JZ
            Mem_Free(self);                                               // 0x00462844-4a
    }
    return self;                                       // 0x00462834 / 0x0046284d; RET 4
}
RE_REPLACE_SIG(0x00462800, MeshSliceEdgeArray_ScalarDeletingDtor, "terrain", "8a44240456");


// The two winding constants used by the helper below (both zero, Ghidra
// read_memory THIS session: 0x0053c268 holds the 8 bytes 00*8 = double 0.0,
// 0x0053c270 the 4 bytes 00*4 = float 0.0f).

// Polygon simplifier 0x004631b0: stdcall, RET 8 - no ADD ESP at the call
// site 0x004622a1, and the callee XORs ECX at 0x004631b3 so it is not
// thiscall. Returns the new vertex count. Chunk 4 (PREP P065g, THIS
// session) replaced the RE_FUNC placeholder with a real body at the end of
// this file; the prototype lets BuildContourPolygons below call it. (The
// body compiles under excess-precision=standard; the chunk 1-3 bodies above
// keep the codegen they were self-tested with - world.cpp:1464 warns a
// TU-wide pragma would change that.)
int __attribute__((stdcall)) Polygon2D_RemoveColinearVertices(float *pts, int32_t count);

// The CDynArray element accessor INLINED at 0x004621ed..0x00462215 with its
// bound-check tail at 0x004624e6 (and again at 0x00462217..0x00462247 for the
// second array), asm-checked THIS session:
//   header NULL            -> NULL
//   idx < 0                -> uses nCount-1 with NO clamp (0x00462209..0d: a
//                            negative count gives a wild pointer - faithful)
//   idx >= nCount          -> NULL (0x004624e6 CMP / JL back, 0x004624ef XOR)
//   else                   -> pData + nElemSize*idx (32-bit IMUL 0x00462210)
static void *DynArr_ElementPtrInline(CDynArray *arr, int32_t idx)
{
    if (arr == NULL)
        return NULL;                                   // 0x004621f9..0x004621ff
    int32_t i;
    if (idx < 0) {
        i = arr->nCount - 1;                           // 0x00462209..0x0046220c
    } else if (idx >= arr->nCount) {                   // 0x004624e6
        return NULL;                                   // 0x004624ef
    } else {
        i = idx;
    }
    return (char *)arr->pData + arr->nElemSize * i;    // 0x0046220d..0x00462213
}

// The winding test inlined in this function at 0x00462322..0x00462419 (the
// reply's P065f helper; CMeshColliderBuilder_EnsureClockwiseWinding 0x00463470
// in a later chunk has the same block). With a = v0 - v1, b = v2 - v1:
//   c1 = by*az - bz*ay   0x00462399 FMUL [ESP+0x2c]=ay, 0x004623a5 FMUL [ESP+0x30]=az (slot E-0x28),
//                        FSUBP at 0x004623b9
//   c2 = bz*ax - bx*az   0x004623af FMUL [ESP+0x28]=ax, 0x004623bd FMUL [ESP+0x30]=az (slot E-0x28),
//                        FSUBP at 0x004623c7
//   c3 = bxF*ayF - byF*axF  (the 80-bit bx/by were FST-copy'ed to float temps
//                        [ESP+0x34]/[ESP+0x38] at 0x00462385/8b and FLD'ed back
//                        at 0x004623a9 FLD [ESP+0x34] (slot E-0x24)/0x004623b3 FLD [ESP+0x38] (slot E-0x20); FMUL [ESP+0x2c]/[ESP+0x28])
//   ax/ay/az are float (FSTP [ESP+0x28]/[ESP+0x2c]/[ESP+0x30] at 0x00462367..0x0046239f, slot E-0x28 at 0x0046239f),
//   bx/by/bz stay on the FPU stack (80-bit) for the c1/c2 products.
//   len = FSQRT(c1^2 + c2^2 + c3^2) - c1 and c3 are squared through float
//   temps (FSTP [ESP+0x40] 0x004623c3 + FLD/FMUL 0x004623c9/cd; FST [ESP+0x48]
//   0x004623eb + FMUL 0x004623ef), c2 is squared as 80-bit (FLD ST2 0x004623d7 +
//   FMUL ST3 0x004623d9), FADDP 0x004623e3 / 0x004623f3, FSQRT 0x004623f7.
//   0x004623f9 FCOM qword [0x0053c268] = 0.0 (Ghidra read_memory THIS session)
//   + FNSTSW / TEST AH,0x40 / JNZ: the FDIV is SKIPPED when C3 is set, i.e.
//   when len <= 0 or unordered -> divide only when len > 0.
//   0x0046240e FCOMP dword [0x0053c270] = 0.0f (same read_memory) + TEST AH,0x41
//   / JNZ: skip when c2/len <= 0 or unordered -> reverse only when > 0.
// The algebra (which three cross products, which one is normalised) is
// asm-checked as above; the exact float-vs-80-bit placement of each product
// follows the PREP's reading of the same instruction sequence.
static int Polygon_WindingNeedsReverse(const float *pts, int32_t count)
{
    const int32_t n3 = count / 3;                 // 0x00462335 IMUL 0x55555556
    const float *v0 = pts;                        // 0x0046233c
    const float *v1 = pts + 3 * n3;               // 0x00462364 LEA [ECX+EDI*4]
    const float *v2 = pts + 6 * n3;               // 0x00462361 LEA [ECX+EAX*8]

    // volatile float for every dword-slot temp: this helper is defined ABOVE
    // the excess-precision=standard pragma at the end of this file, so it
    // compiles with excess-precision=fast and a plain float local could keep
    // 80-bit values in ST(0) across the stores (A960b, session 129 - the asm
    // rounds at FSTP/FST dword 0x00462367/85/8b/93/9f and c3's temps at
    // 0x004623c3/eb).
    volatile float ax = (float)((ld)v0[0] - (ld)v1[0]); // FSTP [ESP+0x28] 0x00462367
    volatile float ay = (float)((ld)v0[1] - (ld)v1[1]); // FSTP [ESP+0x2c] 0x00462393
    volatile float az = (float)((ld)v0[2] - (ld)v1[2]); // FSTP [ESP+0x30] 0x0046239f
    const ld bx = (ld)v2[0] - v1[0];
    const ld by = (ld)v2[1] - v1[1];
    const ld bz = (ld)v2[2] - v1[2];
    volatile float bxF = (float)bx;                 // FST [ESP+0x34] 0x00462385
    volatile float byF = (float)by;                 // FST [ESP+0x38] 0x0046238b

    const ld c1 = by * (ld)az - bz * (ld)ay;
    ld c2 = bz * (ld)ax - bx * (ld)az;
    const ld c3 = (ld)bxF * (ld)ay - (ld)byF * (ld)ax;

    volatile float floatC1 = (float)c1;             // FSTP [ESP+0x40] 0x004623c3
    volatile float floatC3 = (float)c3;             // FST [ESP+0x48] 0x004623eb
    // c1 is squared FROM the float temp (FSTP + FLD + FMUL dword - the 80-bit
    // c1 is gone), but c3's FST keeps it on the stack: the product is
    // (80-bit c3) * (float temp), NOT c3F*c3F. Same in both asm copies
    // (BuildContourPolygons 0x004623eb/0x004623ef and the standalone
    // EnsureClockwiseWinding 0x0046353e FST [ESP+0x24] + 0x00463542 FMUL
    // [ESP+0x24], read THIS session) - the standalone version is
    // self-testable and its 500-case test caught the earlier floatC3*floatC3
    // spelling at the c2/len > 0 decision boundary.
    // c1 squared FROM the float temp (FLD dword [ESP+0x40] + FMUL dword
    // [ESP+0x40] at 0x004623c9/cd), c3 as (80-bit) * (float temp) (0x004623ef FMUL [ESP+0x48], slot E-0x10);
    // (ld) casts keep the FMUL-dword-operand semantics.
    ld len = x87_fsqrt((ld)floatC1 * (ld)floatC1 + c2 * c2 + c3 * (ld)floatC3);

    if (len > k_WindingZeroD)                     // 0x004623f9..0x00462404
        c2 = c2 / len;                            // 0x00462406..0x0046240a
    return c2 > k_WindingLimitF ? 1 : 0;          // 0x0046240e..0x00462419
}

// 0x00462426..0x0046247b: swap vertex i with vertex count-1-i, i < count/2
// (EAX = (count - (count>>31)) SAR 1 = trunc(count/2) for count > 0).
// The swap goes through RAW DWORDS (memcpy of each component, exactly like
// the original's six MOV ESI,[EBX]/MOV [EAX],ESI dword pairs at
// 0x00463594..0x004635c0): a C `float t = b[c]` swap gets compiled through
// x87 FLD/FSTP by GCC, and that QUIETS sNaN payloads in the buffer (bit 22
// set) where the original's MOVs copy them verbatim - EnsureClockwiseWinding's
// 500-case differential test caught exactly that (input 0xff89e0cd sNaN came
// back 0xffc9e0cd).
static void ReverseVerts(float *pts, int32_t count)
{
    int32_t half = (count - (count >> 31)) >> 1;   // 0x0046241b..0x00462420
    for (int32_t i = 0; i < half; i++) {
        float *a = pts + 3 * i;                    // EDX, +0xc per round
        float *b = pts + 3 * (count - 1 - i);      // [ECX+ESI-0xc]
        for (int32_t c = 0; c < 3; c++) {
            uint32_t t;                            // MOV ESI,[EBX]
            memcpy(&t, b + c, 4);                  // 0x0046243b..0x00462447
            memcpy(b + c, a + c, 4);               // 0x0046244d..0x0046245a
            memcpy(a + c, &t, 4);                  // 0x00462462..0x0046246f
        }
    }
}

// ============================================================================
// 0x00462120: thiscall(ECX = self; stack: out, nVerts, closeIdx, polyCountM1,
// simplify), RET 0x14 (0x004624e3 `c21400`; 5 stack args - the arg order comes
// from the frame reads at 0x00462123/0x0046212d/0x00462170/0x004621bb/0x00462278,
// all re-derived from this session's asm). NOT TESTABLE (CRT heap + the whole
// builder state). Body 0x00462120..0x004624f1 read against the asm THIS
// session; the notes in the code are the actual addresses:
//  * temp vertex buffer malloc(nVerts*12) (0x00462136 LEA/SHL, 0x00462147),
//    NULL -> return 0 (0x0046214f..0x00462160).
//  * entries malloc((polyCountM1+1)*8) (0x00462163/0x0046216b) stored into
//    out->entries BEFORE the NULL test (0x0046217b); on failure free(verts)
//    and return 0 (0x00462180..0x00462196).
//  * memset(entries, 0, size) as REP STOSD + REP STOSB (0x00462199..0x004621b3);
//    polyCountM1+1 <= 0 jumps to the epilogue (0x004621b5 JLE 0x004624c7).
//  * per polygon: collect edges from k0 while k < nVerts, breaking when
//    cnt < polyCountM1 && closeIdx[cnt] == k (0x004621d9..0x004621eb); the
//    arr8c slot is dereferenced for edge->vStart BEFORE arr84 is tested
//    (0x00462215/0x00462221 vs 0x00462224) - a NULL slot faults, kept;
//    3 dword copies per vertex (0x0046224f..0x0046225d), n++/k++/EBX += 0xc.
//  * k0 += n (0x0046227c), cnt++ (0x0046227e), closeIdx advanced in its own
//    arg slot by +4 (0x004621bf + 0x0046227f/0x0046228c - so index with cnt);
//    simplify != 0 && n > 3 -> Polygon2D_RemoveColinearVertices(verts, n)
//    (0x00462290..0x004622a6), result replaces n.
//  * n < 3: entries[pi].verts = 0 then entries[pi].count = 0 (0x004622ad..c2).
//  * else malloc(n*12) (0x004622d2..e0), store to entries[pi].verts
//    (0x004622eb), re-read the FIELD for the NULL test (0x004622f2): on
//    failure free(verts), free(out->entries re-read at 0x004624a5),
//    out->entries = 0, return 0 (0x0046249b..0x004624c4).
//  * entries[pi].count = n is stored at 0x00462303 BEFORE the copy, and the
//    copy (REP MOVSD + REP MOVSB of n*12 bytes, 0x00462307..0x00462320) is
//    skipped when n == 0 (0x00462305 JZ).
//  * winding: only when the stored count >= 3 (0x0046232c JL 0x00462481), i.e.
//    always on this path; reverse when the helper says so AND count/2 > 0
//    (0x00462422 JLE).
//  * epilogue 0x004624c7: free(verts), out->count = polyCountM1+1, return 1.
// ============================================================================
int32_t __attribute__((thiscall)) MeshColliderBuilder_BuildContourPolygons(
    MeshColliderBuilder *self, ContourList *out, int32_t nVerts,
    const int32_t *closeIdx, int32_t polyCountM1, int32_t simplify)
{
    const uint32_t nPolysU = (uint32_t)polyCountM1 + 1u;   // 0x0046212a LEA ESI,[EAX+1]
    float *verts = (float *)CRT_malloc((uint32_t)nVerts * 12u);  // 0x00462136..0x00462147
    if (verts == NULL)
        return 0;                                          // 0x00462151..0x00462160

    ContourEntry *entries = (ContourEntry *)CRT_malloc(nPolysU * 8u);  // 0x00462163..0x0046216b
    out->entries = entries;                                // 0x0046217b (before the test)
    if (entries == NULL) {
        Mem_Free(verts);                                   // 0x00462185
        return 0;                                          // 0x0046218d..0x00462196
    }
    memset(entries, 0, nPolysU * 8u);                      // 0x00462199..0x004621b3

    const int32_t nPolys = polyCountM1 + 1;                // signed count
    if (nPolys > 0) {                                      // 0x004621b5 JLE -> epilogue
        int32_t k0 = 0;                                    // [ESP+0x18]
        int32_t cnt = 0;                                   // [ESP+0x1c]
        for (int32_t pi = 0; pi < nPolys; pi++) {          // 0x00462481..0x00462493
            int32_t n = 0;                                 // EDI
            float *dst = verts;                            // EBX (+0xc per vertex)
            int32_t k = k0;                                // ESI
            if (k < nVerts) {                              // 0x004621cd JGE
                for (;;) {
                    if (cnt < polyCountM1 && closeIdx[cnt] == k)  // 0x004621d9..0x004621eb
                        break;
                    // arr8c[k] -> MeshSliceEdge*, then its +0x04 (vStart) is read
                    // BEFORE arr84 is tested (0x00462215/0x00462221/0x00462224).
                    void *edgeSlot = DynArr_ElementPtrInline(self->arr8c, k);
                    MeshSliceEdge *edge = *(MeshSliceEdge **)edgeSlot;
                    void *vtxSlot = DynArr_ElementPtrInline(self->arr84, edge->vStart);
                    const float *v = *(const float **)vtxSlot;   // 0x00462247
                    dst[0] = v[0]; dst[1] = v[1]; dst[2] = v[2]; // 0x0046224f..0x0046225d
                    n++; dst += 3; k++;                    // 0x0046224b/0x0046224c/0x00462251
                    if (k >= nVerts)                       // 0x00462264/0x00462266
                        break;
                }
            }
            k0 += n;                                       // 0x0046227c
            cnt++;                                         // 0x0046227e (closeIdx +4)

            if (simplify != 0 && n > 3)                    // 0x00462290 JZ / 0x00462295 JLE
                n = Polygon2D_RemoveColinearVertices(verts, n);   // 0x004622a1

            if (n < 3) {                                   // 0x004622a8 / 0x004622ab JGE
                entries[pi].verts = NULL;                  // 0x004622b7
                entries[pi].count = 0;                     // 0x004622c2
            } else {
                float *buf = (float *)CRT_malloc((uint32_t)n * 12u);  // 0x004622d2..0x004622e0
                entries[pi].verts = buf;                   // 0x004622eb
                if (entries[pi].verts == NULL) {           // 0x004622f2..0x004622fb (field re-read)
                    Mem_Free(verts);                       // 0x004624a0
                    Mem_Free(out->entries);                // 0x004624a5 (re-read)
                    out->entries = NULL;                   // 0x004624b4
                    return 0;                              // 0x004624bb..0x004624c4
                }
                entries[pi].count = n;                     // 0x00462303 (before the copy)
                if (n != 0)                                // 0x00462305 JZ
                    memcpy(buf, verts, (uint32_t)n * 12u); // 0x00462319 REP MOVSD + MOVSB
                if (Polygon_WindingNeedsReverse(buf, n) && n / 2 > 0)  // 0x0046232c/0x00462422
                    ReverseVerts(buf, n);                  // 0x00462426..0x0046247b
            }
        }
    }

    Mem_Free(verts);                                       // 0x004624c7..0x004624cc
    out->count = polyCountM1 + 1;                          // 0x004624d4
    return 1;                                              // 0x004624d7
}

// ============================================================================
// Chunk 4 (PREP P065g, session 257): the Vec3f / MeshSliceEdge record
// helpers, the slice-edge chaining pass and the polygon simplifier.
// ============================================================================

// The two FP bodies below need the x87 rounding points of the original (see
// x87.h); the pragma starts HERE so the chunk 1-3 code keeps its codegen.
#pragma GCC optimize("excess-precision=standard")

#include "mathtypes.h"   // Vec3f (x at +0x00, z at +0x08 - asm-checked there)

// The 2.0 colinearity limit: Ghidra read_memory THIS session - the 8 bytes at
// 0x0053c288 are 00 00 00 00 00 00 00 40 = double 2.0.

// CRT memmove: Ghidra decompile of 0x00527ee0 THIS session - the dword-
// aligned VC++ memmove (copies backwards when dst overlaps the tail of src,
// forwards otherwise; returns dst). cdecl, three args.
// (CRT_memmove 0x00527ee0 is defined once, near the top of this file; review 4.1)

// 0x00462e20: thiscall(this, other), RET 4. FCOMP + TEST AH,0x44 equality:
// "equal" also covers unordered operands (x87.h x87_c3).
int __attribute__((thiscall)) Vec3f_Equals(const Vec3f *self, const Vec3f *other)
{
    if (!x87_c3(self->x, other->x)) return 0;
    if (!x87_c3(self->y, other->y)) return 0;
    if (!x87_c3(self->z, other->z)) return 0;
    return 1;
}
RE_REPLACE_SIG(0x00462e20, Vec3f_Equals, "terrain", "8b542404d9");

// 0x00462e60: thiscall(this, other), RET 4. vStart AND vEnd must match.
int __attribute__((thiscall)) MeshSliceEdge_Equals(const MeshSliceEdge *self, const MeshSliceEdge *other)
{
    if (self->vStart != other->vStart) return 0;
    if (self->vEnd != other->vEnd) return 0;
    return 1;
}
RE_REPLACE_SIG(0x00462e60, MeshSliceEdge_Equals, "terrain", "8b4424048b");

// 0x00462e90: thiscall(this), RET 0; the signature byte 8b c1 (MOV EAX,ECX)
// shows it returns this. Stores the full-object vtable and clears +0x0c;
// +0x04/+0x08 are left to the caller.
MeshSliceEdge *__attribute__((thiscall)) MeshSliceEdge_Ctor(MeshSliceEdge *self)
{
    self->vtable = VT_MESHSLICEEDGE_CTOR;
    self->unk_0x0c = 0;
    return self;
}
RE_REPLACE_SIG(0x00462e90, MeshSliceEdge_Ctor, "terrain", "8bc1c700ac");

// 0x00462ea0: thiscall(this), RET 0. Base dtor: reverts the vtable to the
// base record 0x0053c2b0 (slot = 0x004627e0, Ghidra read_memory above);
// frees nothing.
void __attribute__((thiscall)) MeshSliceEdge_BaseDtor(MeshSliceEdge *self)
{
    self->vtable = VT_MESHSLICEEDGE_BASE;
}
RE_REPLACE_SIG(0x00462ea0, MeshSliceEdge_BaseDtor, "terrain", "c701b0c253");

// 0x00462eb0: fastcall(ECX = self, EDX = other, stack: float thr), RET 4.
// Reads x at +0x00 and z at +0x08 of both (mathtypes.h, asm-checked). The
// x-difference makes a float round-trip before its product; the z-product
// stays 80-bit; the compare is "unordered counts as below": !(s >= thr).
int __attribute__((fastcall)) Vec3f_IsDistanceXZSquaredLessThan(const Vec3f *self, const Vec3f *other, float thr)
{
    ld dx = (ld)self->x - (ld)other->x;
    ld dxF = (ld)(float)dx;                // the original's FSTP/FLD dword
    ld dz = (ld)self->z - (ld)other->z;    // stays extended
    ld s = dx * dxF + dz * dz;
    return !(s >= (ld)thr);
}
RE_REPLACE_SIG(0x00462eb0, Vec3f_IsDistanceXZSquaredLessThan, "terrain", "51d94208d9");

// 0x00462f00: thiscall(this, outList, outCount), RET 8. Greedy chaining of
// the MeshSliceEdge* array arr8c: for every slot i >= 1 scan slots j >= i
// for an edge that continues slot i-1: vEnd == vStart matches, and if only
// vEnd == vEnd matches the candidate is reversed in place; the matched edge
// is then swapped into slot i. Slots with no match push i onto
// outList[*outCount++]. Always returns 1. The lookups are the CDynArray
// accessor: 0x004352b0 (Ghidra "Container_GetAt", decompile THIS session -
// fastcall ECX = header, EDX = index, NULL header -> NULL, idx < 0 ->
// count-1, idx >= count -> NULL, else pData + nElemSize*idx) is exactly the
// DynArr_ElementPtrInline helper above, so this body reuses it.
int __attribute__((thiscall)) MeshColliderBuilder_ChainSliceEdgesIntoLoops(
    MeshColliderBuilder *self, int32_t *outList, int32_t *outCount)
{
    int32_t n = (self->arr8c != NULL) ? self->arr8c->nCount : 0;
    if (outCount != NULL)
        *outCount = 0;
    if (n - 1 < 1)
        return 1;
    for (int32_t i = 1; i < n; i++) {
        int32_t matched = 0;
        int32_t j = i;
        for (; j < n; j++) {
            MeshSliceEdge *prev = *(MeshSliceEdge **)DynArr_ElementPtrInline(self->arr8c, i - 1);
            MeshSliceEdge *cand = *(MeshSliceEdge **)DynArr_ElementPtrInline(self->arr8c, j);
            if (prev->vEnd == cand->vStart) { matched = 1; break; } // continues normally
            if (prev->vEnd == cand->vEnd)   { matched = 2; break; } // only ends match -> reverse
        }
        if (matched != 0) {
            MeshSliceEdge *prev = *(MeshSliceEdge **)DynArr_ElementPtrInline(self->arr8c, i - 1);
            MeshSliceEdge *cand = *(MeshSliceEdge **)DynArr_ElementPtrInline(self->arr8c, j);
            if (prev->vEnd == cand->vEnd) {           // the matched == 2 case
                int32_t t = cand->vStart;
                cand->vStart = cand->vEnd;
                cand->vEnd = t;
            }
            if (j != i) {
                void **slotI = (void **)DynArr_ElementPtrInline(self->arr8c, i);
                void **slotJ = (void **)DynArr_ElementPtrInline(self->arr8c, j);
                void *ti = *slotI;
                void *tj = *slotJ;
                if (ti != NULL && tj != NULL) {
                    *slotI = tj;
                    *slotJ = ti;
                }
            }
        } else if (outCount != NULL) {
            outList[*outCount] = i;
            (*outCount)++;
        }
    }
    return 1;
}
RE_REPLACE_SIG(0x00462f00, MeshColliderBuilder_ChainSliceEdgesIntoLoops, "terrain", "83ec188b81");

// 0x004631b0: stdcall(pts, count), RET 8 (prototype at the BuildContour-
// Polygons block above). Walk consecutive triples (i, i+1, i+2) modulo the
// CURRENT count; when the distance from vertex i+1 to the line through
// vertices i and i+2 falls below k_TwoD (2.0, Ghidra read_memory above),
// delete vertex i+1 (tail memmove'd down when the slots differ) and
// re-check the triple at the new count. Returns the new count. The length
// uses FSQRT (x87_fsqrt, like the winding block of BuildContourPolygons)
// so len == 0 gives a NaN distance, which is unordered -> remove.
int __attribute__((stdcall)) Polygon2D_RemoveColinearVertices(float *pts, int32_t count)
{
    int32_t n = count;
    if (n - 1 <= 0)
        return n;
    int32_t i = 0;
    do {
        int32_t i1 = i + 1;
        int32_t i2 = i + 2;
        int32_t idx1 = i1 % n;
        int32_t idx2 = i2 % n;
        const float *p2 = pts + 3 * i;
        int32_t bytes = n * 12;
        for (;;) {
            const float *p8 = pts + 3 * idx2;
            const float *p3 = pts + 3 * idx1;
            ld dx = (ld)p8[0] - (ld)p2[0];
            ld dz = (ld)p8[2] - (ld)p2[2];
            ld dxF = (ld)(float)dx;                    // float round-trip
            ld s  = dx * dxF + dz * dz;
            ld dz3 = (ld)p3[2] - (ld)p2[2];
            ld dx3 = (ld)p3[0] - (ld)p2[0];
            ld cr  = dz3 * dxF - dx3 * dz;             // 2D cross product
            ld len = x87_fsqrt(s);                     // FSQRT, not libm
            ld dist = ((cr < 0) ? -cr : cr) / len;     // FABS, then /len
            if (k_TwoD <= dist)                        // 2.0 <= dist: keep it
                break;
            if (idx1 < idx2)
                CRT_memmove((void *)p3, (const void *)p8,
                            (size_t)(bytes - 12 * idx2));
            n--;
            bytes -= 12;
            if (n == 0)
                break;
            idx1 = i1 % n;
            idx2 = i2 % n;
        }
        i = i1;
    } while (i < n - 1);
    return n;
}
RE_REPLACE_SIG(0x004631b0, Polygon2D_RemoveColinearVertices, "terrain", "83ec1033c9");
RE_REPLACE_SIG(0x00462120, MeshColliderBuilder_BuildContourPolygons, "src/game/terrain.cpp", "83ec488b44");

// ============================================================================
// Chunk 5 (PREP P065h, session 258): vertex de-duplication (NOT TESTABLE,
// body read against the asm THIS session) and the winding fix-up (self-tested).
// ============================================================================

// The XZ duplicate tolerance: Ghidra read_memory THIS session - the 4 bytes
// at 0x0053c260 are 00 00 80 3e = float 0.25f. It is compared against the
// SQUARED XZ distance (FCOMP dword at 0x00463363), i.e. a 0.5 radius - this
// closes digest M065 watchlist item 4 ("0.5 tolerance holds only if the const
// is 0.25").

// 0x004632d0: thiscall(this, Vec3f *v), RET 4 (c20400 at 0x00463389/0x00463442/
// 0x00463450). NOT TESTABLE (CRT heap: CRT_realloc 0x005231c0, Mem_Free
// 0x00523220, CRT_memmove 0x00527ee0). Body 0x004632d0..0x0046345e read
// against the asm THIS session:
//  * count = (arr84 ? arr84->nCount : 0) is saved at the start (0x004632e1/
//    0x004632ea -> [ESP+0x10]) and EVERY return except the duplicate hit hands
//    back that saved value (MOV EAX,EDX with EDX reloaded at 0x004633f1/
//    0x00463445).
//  * loop k = 0..count-1: the element lookup at 0x004632fc..0x00463318 + tail
//    0x00463453 is the inlined CDynArray accessor (NULL header -> NULL, k<0 ->
//    nCount-1, k>=nCount -> NULL) = DynArr_ElementPtrInline; the stored
//    POINTER is then dereferenced at 0x0046331a (NULL slot faults - kept).
//  * "equal" per coordinate is FLD/FCOMP dword + TEST AH,0x40 (JZ on C3=0):
//    equal-or-UNORDERED, the same rule as Vec3f_Equals 0x00462e20 (x87_c3).
//    The PREP's plain == is NOT faithful: a NaN coordinate would take the
//    tolerance path here where the asm keeps testing the next coordinate.
//  * otherwise the 80-bit XZ distance-squared with a float round-trip on dx
//    (FST [ESP+0x18] 0x00463351 + FMUL dword 0x00463359, dz stays extended,
//    FADDP 0x00463361 - the exact pattern of 0x00462eb0), and the duplicate
//    test is FCOMP dword [0x0053c260] + TEST AH,0x1 (C0) + JNZ: C0 is set when
//    s < thr OR unordered -> !(s >= thr). (0x0046338e stores EDI back into the
//    arg slot because that tolerance block's FST clobbers [ESP+0x18].)
//  * duplicate: Mem_Free(v) (0x0046337a CALL 0x00523220 PUSH/ADD ESP,4) and
//    return k (MOV EAX,ESI at 0x00463382) - the LOOP INDEX, not the count.
//  * grow when nCount == nCapacity: CRT_realloc(pData,(cap+growBy)*elemSize)
//    0x005231c0 cdecl (0x004633b8 PUSH/ADD ESP,8); NULL -> return saved; else
//    pData/nCapacity updated (0x004633ce/d0) and bZeroInit zeroes the grown
//    tail REP STOSD+STOSB (0x004633e8/ef).
//  * insert at slot cnt (nCount loaded at 0x00463398, BEFORE any growth):
//    shift the (nCount-cnt) tail elements up through CRT_memmove 0x00527ee0
//    when > 0 (0x00463408 JLE skips), then copy nElemSize BYTES OF THE POINTER
//    VALUE v into the slot (0x00463422 LEA ESI,[ESP+0x18] = the restored arg
//    slot, REP MOVSD/MOVSB 0x0046342b..32), nCount++ (0x00463434..38).
int32_t __attribute__((thiscall)) MeshColliderBuilder_FindOrAddUniqueVertex(
    MeshColliderBuilder *self, Vec3f *v)
{
    CDynArray *b = self->arr84;                        // 0x004632d2
    int32_t saved = (b != NULL) ? b->nCount : 0;       // 0x004632e1 / 0x004632ea
    if (saved > 0) {                                   // 0x004632f6 JLE
        for (int32_t k = 0; k < saved; k++) {          // 0x00463372..75
            Vec3f *p = *(Vec3f **)DynArr_ElementPtrInline(b, k); // 0x004632fc..1a
            if (x87_c3(p->x, v->x) && x87_c3(p->y, v->y) && x87_c3(p->z, v->z)) {
                Mem_Free(v);                           // 0x00463379..7f
                return k;                              // 0x00463382
            }
            ld dx = (ld)p->x - (ld)v->x;               // 0x00463341..4a
            ld dxF = (ld)(float)dx;                    // FST [ESP+0x18] 0x00463351
            ld dz = (ld)p->z - (ld)v->z;               // 0x00463345..4c
            ld s = dx * dxF + dz * dz;                 // 0x00463355..61
            if (!(s >= (ld)k_XZDupToleranceSqF)) {     // 0x00463363..70
                Mem_Free(v);
                return k;
            }
        }
    }
    if (b == NULL)
        return saved;                                  // 0x0046338c JZ
    int32_t cnt = b->nCount;                           // 0x00463398
    int32_t cap = b->nCapacity;                        // 0x0046339b
    if (cnt == cap) {                                  // 0x0046339e
        int32_t oldSize = b->nElemSize * cap;          // 0x004633aa
        int32_t newSize = (cap + b->nGrowBy) * b->nElemSize; // 0x004633ad..af
        void *nb = CRT_realloc(b->pData, (size_t)(uint32_t)newSize); // 0x004633b8
        if (nb == NULL)
            return saved;                              // 0x004633c4 JZ
        b->pData = nb;                                 // 0x004633ce
        b->nCapacity = cap + b->nGrowBy;               // 0x004633d0
        if (b->bZeroInit != 0)                         // 0x004633d3..d8
            memset((char *)nb + oldSize, 0,
                   (size_t)(uint32_t)(newSize - oldSize)); // 0x004633e8/ef
    }
    char *slot = (char *)b->pData + cnt * b->nElemSize; // 0x004633f5..ff
    int32_t extra = b->nCount - cnt;                    // 0x00463401..04
    if (extra > 0)                                      // 0x00463408 JLE
        CRT_memmove(slot + b->nElemSize, slot,
                    (size_t)(uint32_t)(extra * b->nElemSize)); // 0x00463413
    memcpy(slot, &v, (size_t)(uint32_t)b->nElemSize);   // 0x0046342b..32: the
                                                        // POINTER, not the pointee
    b->nCount = b->nCount + 1;                          // 0x00463434..38
    return saved;                                       // 0x0046343b
}
RE_REPLACE_SIG(0x004632d0, MeshColliderBuilder_FindOrAddUniqueVertex, "terrain", "51538b9984");

// 0x00463470: stdcall(pts, count), RET 8. Reverses the polygon in place when
// its normal's Y term is positive - the SAME winding test and reverse loop
// already asm-checked inside BuildContourPolygons (0x00462322..0x0046247b,
// session 256), so this body reuses Polygon_WindingNeedsReverse/ReverseVerts.
// Self-tested THIS session (500 random cases, count 0..24).
void __attribute__((stdcall)) Polygon2D_EnsureClockwiseWinding(float *pts, int32_t count)
{
    if (count < 3)                        // 0x0046347b (PREP)
        return;
    if (!Polygon_WindingNeedsReverse(pts, count))   // == 0x00462322..0x00462419
        return;
    if (count / 2 <= 0)                   // 0x00463575 (PREP)
        return;
    ReverseVerts(pts, count);             // == 0x00462426..0x0046247b
}
RE_REPLACE_SIG(0x00463470, Polygon2D_EnsureClockwiseWinding, "terrain", "83ec185355");

// ============================================================================
// 128-fix-13c batch 6 (session 332): standalone bodies for the unresolved
// fptr_0053cf60 vtable slots (gen_data slots 0x0053cf68..0x0053cf78 ->
// 0x00461b70, 0x00462500, 0x00462860, 0x004629b0). The class is
// MeshColliderBuilder (0x98, vtable 0x0053cf60; the world.cpp:25295 comment
// calls the same thing CJumpgateMeshBuilder). Vtable layout confirmed THIS
// session from the world.cpp:25313 comment + the virtual call sites in
// 0x00461b70 (CALL [vtbl+0x10] with NO push at 00461c02, [vtbl+0x14] with ONE
// float push at 00461c1a-1d, [vtbl+0x18] with no push at 00461c31-33):
//   +0x00 0x004a0c10 dtor (wired), +0x04 0x004a0c00 (wired),
//   +0x08 0x00461b70 (this chunk), +0x0c 0x0048d220 (RE_REPLACE'd, LIVE
//   through the slot - world.cpp comment 25314), +0x10 0x00462500 (gen_data
//   cf70, this chunk), +0x14 0x00462860 (cf74, body below),
//   +0x18 0x004629b0 (cf78, this chunk).
// ============================================================================
// M142l-3 batch A (session 567): the #ifdef STRAT_STANDALONE guard that used to
// wrap these four bodies is REMOVED - they are hooked in the proxy build too
// (RE_REPLACE_SIG below), which lifts them out of src/standalone/lifted_code.cpp
// (block 0x00461b50 also holds 0x00461b50/0x00461f10 and block 0x00462500 also
// holds 0x004627e0/0x00462800: those rows still need bodies).
// NOT-ARMED reason (targeted selftest prints "0 tests" for all four): every one
// is a CMeshColliderBuilder virtual method (vtable 0x0053cf60 slots +0x08/+0x10/
// +0x14/+0x18) whose body walks the base extractor's CDynArray chains (arr7c/
// arr84/arr8c + m_pArray float[3] vertex pointers) with heap node pointers; a
// random st.buf fixture faults identically before any observable state. These
// bodies were diff_emulate-swept as standalone-only in M142a (0/117 mismatch);
// after this commit they leave that set (hooked) and gain coverage only from
// in-game runs (W11 close-out line, runtime lane).
// ============================================================================
// 0x00462860 vtable +0x14 (gen_data slot 0x0053cf74): thiscall(ECX = builder,
// float planeY [E+4]) RET 0x4 (c20400 at 004629a8); ALWAYS returns 1 (single
// exit 0046299c MOV EAX,1). Body 0x00462860..0x004629a8 read IN FULL THIS
// session (asm.py dump, all 92 instructions incl. the loop tail 0046298f-96).
// For every MeshSliceEdge *rec in arr7c (count cell E-0x10 read once at
// 00462869-7b; the loop tail 0046298f reloads the same cell, nothing writes
// it - keep a local):
//   A = (*m_pArray)[rec->vStart], B = (*m_pArray)[rec->vEnd] - m_pArray is
//   the base extractor's +0x70 CDynArray of float[3] vertex pointers (same
//   element read as 0x00492203-20f above); ESI/A = vStart side 00462895-9b
//   (EDX=[EDI+4] = vStart), ECX/B = vEnd side 004628a0-ad (EDX=[EDI+8]).
//   dy = B.y - A.y in 80-bit (004628af-b2 FLD [ECX+4]; FSUB [ESI+4]).
//   Gate 004628b5-c2: FLD ST0, FCOMP qword [0x0053c268] = double 0.0 (Ghidra
//   read_memory THIS session), TEST AH,0x40 (C3 = equal-or-NaN), JZ taken
//   when C3 CLEAR -> interpolate iff dy != 0 AND ORDERED (NaN dy goes to the
//   horizontal branch below).
//   Horizontal/NaN branch 004628c4-da: FABS(A.y - planeY) vs qword
//   [0x0053c278] = bits 0x3f847ae140000000 = (double)0.01f (M140u-2
//   read_memory; the session-332 "1e-6" was a misread), TEST AH,1: C0
//   (less-or-NaN) SET -> MessageBoxA(NULL, "Line on the plane" @0x0054a804,
//   "MtnCollide" @0x0054a818, 0x40) (strings Ghidra read_memory THIS session;
//   IAT [0x006006c8] = MessageBoxA per d3dapp.cpp:749), PUSH order
//   0x40/0x54a818/0x54a804/0 at 004628e0-ee; both sub-cases then continue.
//   Interpolate branch 004628f9-00: t = (planeY - A.y)/dy, FSTP dword to the
//   E-0x14 cell at 00462902 = ROUNDED to float, re-FLD at 00462908 (every
//   later use is the rounded value promoted to 80-bit).
//   Gates 0046290c-28: FCOMP 0.0 skip iff C0 (t<0 or NaN); FCOMP qword
//   [0x0053c280] = double 1.0 skip iff TEST AH,0x41 CLEAR (t>1 ordered).
//   Proceed iff 0 <= t <= 1. Then the hit point (F-stack replayed line by
//   line 0046292a-8c): dx,dz kept 80-bit; x = (float)(t*dx + A.x) (FMUL mem
//   t / FADD dword [ESI]), z = (float)(t*dz + A.z) (FADDP 0046295b), y =
//   planeY through an x87 FLD/FSTP dword roundtrip (00462955 FLD, 0046297b
//   FSTP cell, 00462987 store) - a quieting roundtrip, kept as an ld pass.
//   Stores: rec+0x0c = 1 (00462960), then x,y,z at rec+0x10/0x14/0x18
//   (00462979/87/8c).
extern "C" int32_t __attribute__((thiscall)) MeshColliderBuilder_SliceEdgesByPlaneY_00462860(
    MeshColliderBuilder *self, float planeY)
{
    CMeshGeometryExtractor *base = (CMeshGeometryExtractor *)self; // single inheritance, base at +0
    int32_t count = self->arr7c ? self->arr7c->nCount : 0;         // 00462869-7b
    for (int32_t i = 0; i < count; i++)                            // 0046287f CMP, 00462996 JL
    {
        MeshSliceEdge *rec = (MeshSliceEdge *)*(void **)DynArr_ElementPtrInline(self->arr7c, i); // 00462889-93
        const float *A = *(const float **)DynArr_ElementPtrInline(base->m_pArray, rec->vStart); // 00462895-a6
        const float *B = *(const float **)DynArr_ElementPtrInline(base->m_pArray, rec->vEnd);   // 004628a0-ad
        const ld dy = (ld)B[1] - (ld)A[1];                         // 004628af-b2
        if (!(dy != 0.0L && dy == dy))                             // 004628b5-c2 C3 gate
        {
            const ld d = (ld)A[1] - (ld)planeY;                    // 004628c6-cc FLD A.y; FSUB plane
            const ld ad = (d < 0.0L) ? -d : d;                     // FABS 004628cd
            // 004628cf FCOMP qword [0x0053c278]: bits 0x3f847ae140000000 =
            // (double)0.01f = 0.009999999776482582 (Ghidra read_memory,
            // M140u-2 - NOT 1e-6); C0 (less-or-NaN) -> warn, C0 clear -> skip
            // M142c (session 538): (ld)(double)0.01f is NOT safe - GCC 16.2 folds
            // it to (double)0.01 = 0x3f847ae147ae147b (objdump -s of the standalone
            // exe, pre-fix), 1016 ULP (rel 2.24e-8) away from the 1998 threshold.
            // Load the qword itself; rdata.c:1335 holds the same bit-exact bytes
            // (as a 4-float run: 0x3f847ae1 = 0x1.08f5c2p+0f), verified via Ghidra
            // read_memory 0x0053c278 = 00 00 00 40 e1 7a 84 3f THIS session.
            if (!(ad >= (ld)RE_GLOBAL(const double, 0x0053c278)))
                MessageBoxA(NULL, "Line on the plane", "MtnCollide", 0x40); // 004628e0-ee
            continue;
        }
        const float t = (float)(((ld)planeY - (ld)A[1]) / dy);     // 004628f9-02 (FSTP rounds)
        if (!(t >= 0.0f && t <= 1.0f))                             // 0046290c-28 gates
            continue;
        const ld tr = (ld)t;                                       // re-FLD 00462908
        float *pos = (float *)&rec->unk_0x10[0];                   // LEA ECX,[EDI+0x10] 0046295d
        rec->unk_0x0c = 1;                                         // 00462960
        pos[0] = (float)(tr * ((ld)B[0] - (ld)A[0]) + (ld)A[0]);   // 0046292a-53
        pos[1] = (float)(ld)planeY;                                // quiet roundtrip 00462955-00462987
        pos[2] = (float)(tr * ((ld)B[2] - (ld)A[2]) + (ld)A[2]);   // 00462942-5b
    }
    return 1;                                                      // 0046299c-9f
}
RE_REPLACE_SIG(0x00462860, MeshColliderBuilder_SliceEdgesByPlaneY_00462860, "terrain", "83ec14538b");

// 0x00462500 vtable +0x10 (gen_data slot 0x0053cf70; caller 0x00461b70 at
// 00461c02 pushes NOTHING, RET is plain c3 at 0046256d/0x004627d5 -> RET 0).
// Body 0x00462500..0x004627d5 read IN FULL THIS session (three asm.py slices
// 00462500-6b, 004626b2-88, 0x0046278c-d5). thiscall(ECX = builder), no
// stack args; returns 0 only when the block allocation fails, else 1.
// Allocates the obj94 (+0x94) block via crt_operator_new (0x00523420 at
// 00462522) of 84*nTri+4 bytes (LEA chain 00462510-1a: EBX=3n, EAX=EBX*8-
// EBX=21n, ECX=EAX*4+4), nTri = [ESI+0x60] = the CD3DExecuteBuffer-
// TriangleExtractor sub-object's +0x04 field (sub-object at base+0x5c,
// 0x14 bytes: +0x00 pExec, +0x04 nTri, +0x08 spans CDynArray, +0x0c
// lockCount, +0x10 lpData - fields pinned by the 0x0049241a/423/2570 code
// above). Layout (F9d/A960j fixed): header dword **3*nTri** at +0 (00462510
// LEA EBX,[EDI+EDI*2], 00462536 MOV [EAX],EBX), then 3*nTri 28-byte
// MeshSliceEdge records at blk+4 (00462533 LEA EBP,[EAX+0x4]); the init loop
// runs 3*nTri times (00462530 LEA ECX,[EBX-1], 0046253e INC, 00462552 JNZ)
// with vft stores 0x0053c2b0 then 0x0053c2ac (first store DEAD, kept) and
// +0x0c = 0. self->obj94 = blk+4, NOT blk (0046255c MOV [ESI+0x94],EBP), and
// the record offsets K-0x38 / K-0x1c / K are added to [ESI+0x94]
// (0046262e/0x0046264d/0x0046265a/0x00462672) - so rA/rB/rC are relative to
// obj94.
// Per triangle: the outer loop is the do-while on the ENTRY nTri COPY cell
// E-0x20 (0046250c MOV [ESP+0x1c],EDI; tail 004627b1 MOV ECX,[ESP+0x1c] /
// 004627b9 CMP EAX,ECX / 004627c3 JL), K (cell E-0x2c = [ESP+0x10]) advances
// 0x54 per pass (004627b6). The head guard 0046258c-0x00462597 (t < 0 OR
// t >= LIVE [ESI+0x60], re-read) skips only the idx REFRESH (jump to
// 0x0046262a): the record writes always run, on the stale cells.
// The three inserts share ONE staging cell, the span-count cell E-0x28
// (004626d9/0x004626dd, 00462738/0x0046273c, 0046279c/0x004627a0:
// `LEA EDX,[ESP+0x18]` + `MOV [ESP+0x18],reg` with ESP = E-0x40 after the
// `PUSH -0x1`), and it is re-written at 004625a9 on every pass, so the sharing
// is invisible. The counter cell E-0x24 (00462572, read back at 004627a9) is a
// DIFFERENT slot - the aliasing this session first assumed was a PUSH miscount.
// find span s in spans (re-read at
// 0046259d-a4) with rem < elem[0] (rem starts = t, SUB elem[0] per miss
// 004625cb; walk identical to 0x00492430-52). On match: Lock desc
// {0x14,0,0,0,0} through the pExec COM vtable +0x10 (004625f9-0x00462601,
// stdcall RET 8 - identical to the Lock at 0x004923da); on hr==0 read the
// idx cells from triData = desc.lpData + elem[1] + rem*8: dword triData+0 ->
// cell E-0x1c (words idx0|idx1<<16), dword triData+4 -> cell E-0x18 (idx2
// in low word) at 00462608-1d; Unlock pExec via COM vtable +0x14 RET 4
// (00462621-27, = the Unlock at 0x00492576).
// Then ALWAYS (also on span-miss / failed Lock - then the idx cells keep the
// PREVIOUS triangle's values; the original leaves E-0x1c/E-0x18 uninitialised
// at entry, named zero-init here per the uninitialised rule) write three edge
// records from offset cell K (cell E-0x2c, 0x38 at 0046257c, += 0x54 at
// 004627b6): recA at blk+(K-0x38): vStart=idx0,vEnd=idx1 (00462652-55);
// recB at blk+(K-0x1c): idx1,idx2 (00462660-6d); recC at blk+K: idx2,idx0
// (00462678-7b) - the triangle's closed edge cycle. For each: scan arr7c
// (re-read [ESI+0x7c] per block; 4-byte slots, compare vStart AND vEnd,
// 00462694-ce / 6fb-2c / 5f-90); on miss (EDI = -1) append the record
// POINTER: CDynArray_InsertAt(arr7c, &ptrCell, -1) 0x00409c40 fastcall RET 4
// (004626d0-e6 / 72f-45 / 93-a9; fortress.cpp:6311 canonical type, hook
// exists so the standalone build binds by name).
extern "C" int32_t __attribute__((thiscall)) MeshColliderBuilder_BuildTriangleEdgeRecords_00462500(
    MeshColliderBuilder *self)
{
    CMeshGeometryExtractor *base = (CMeshGeometryExtractor *)self;
    uint32_t *sub = (uint32_t *)&base->m_extractor[0];    // sub-object view (builder+0x5c)
    int32_t nTri = (int32_t)sub[0x04 / 4];                // 00462509 [ESI+0x60]
    char *blk = (char *)crt_operator_new((size_t)(uint32_t)(nTri * 84 + 4)); // 00462510-22
    char *edges = NULL;                                   // EBP: 00462533 (blk+4) / 00462554
                                        // (blk+4, no records init'd) / 00462558 (0 on failure)
    if (blk) {                                            // 00462527-2e
        int32_t nEdge = 3 * nTri;                         // 00462510 LEA EBX,[EDI+EDI*2]
        *(int32_t *)blk = nEdge;                          // 00462536 MOV [EAX],EBX (F9d: the
                                        // cookie counts RECORDS, not triangles)
        edges = blk + 4;                                  // 00462533 LEA EBP,[EAX+0x4]
        char *r = edges;
        int32_t k = nEdge - 1;                            // 00462530 LEA ECX,[EBX-1]
        if (k >= 0) {                                     // 00462538 CMP ECX,EDX / JL 0x00462554
            ++k;                                          // 0046253e INC ECX
            do {                                          // 0046253f-52: 3*nTri passes
                *(uint32_t *)r = 0x0053c2b0;              // 0046253f (DEAD store, kept)
                *(uint32_t *)r = 0x0053c2ac;              // 00462545
                *(int32_t *)(r + 0x0c) = 0;               // 0046254b
                r += 0x1c;                                // 0046254e
                --k;                                      // 00462551
            } while (k != 0);                             // 00462552 JNZ
        }
    }
    self->obj94 = edges;                                  // 0046255c (F9d: blk+4, not blk - the
                                        // record offsets below are relative to this value)
    if (!blk) return 0;                                   // 0046255a-6d (obj94 == 0 -> return 0)
    if (nTri <= 0) return 1;                              // 00462570 JLE 004627c9
    uint32_t idxA = 0, idxB = 0;                          // cells E-0x1c / E-0x18 (uninit in orig)
    int32_t K = 0x38;                                     // cell E-0x2c (0046257c)
    for (int32_t t = 0; t < nTri; t++)                    // do-while: 00462570 JLE entry test,
                                        // tail 004627b1 MOV ECX,[ESP+0x1c] (the ENTRY nTri copy
                                        // saved at 0046250c) / 0x004627b9 CMP EAX,ECX / 0x004627c3
                                        // JL 0x00462586; K (cell E-0x2c) += 0x54 at 004627b6
    {
        if (t < (int32_t)sub[0x04 / 4]) {                 // 00462594 LIVE re-read (t < 0 at
                                        // 0046258c can never happen from the counter): skips only
                                        // the idx refresh, never the record writes below
        int32_t rem = t;
        CDynArray *spans = (CDynArray *)sub[0x08 / 4];    // 0046259d re-read
        int32_t nSpan = spans ? spans->nCount : 0;        // 004625a2-a4
        if (nSpan > 0) {                                  // 004625b3 JLE -> writes
            for (int32_t s = 0; s < nSpan; s++)           // 004625d2
            {
                int32_t *elem = (int32_t *)DynArr_ElementPtrInline(spans, s); // 004625b9-be
                if (rem < elem[0]) {                      // 004625c5-c7
                    void *pExec = (void *)sub[0x00 / 4];  // 004625da
                    uint32_t desc[5];
                    desc[0] = 0x14;                       // 004625dd-0x004625f5
                    desc[1] = desc[2] = desc[3] = desc[4] = 0;
                    if ((*(int (__attribute__((stdcall)) *)(void *, uint32_t *))
                            (*(void ***)pExec)[0x10 / 4])(pExec, desc) == 0) // Lock, 004625f9-0x00462606
                    {
                        const uint8_t *triData = (const uint8_t *)desc[4] +
                            (uint32_t)elem[1] + (uint32_t)rem * 8;           // 00462608-0f
                        idxA = *(const uint32_t *)triData;                   // 00462612-15
                        idxB = *(const uint32_t *)(triData + 4);             // 00462619-1d
                        (*(int (__attribute__((stdcall)) *)(void *))
                            (*(void ***)pExec)[0x14 / 4])(pExec);            // Unlock 00462621-27
                    }
                    break;
                }
                rem -= elem[0];                           // 004625cb
            }
        }
        }                                                 // end of the refresh guard (0x0046262a)
        int32_t i0 = (int32_t)(idxA & 0xffff);            // 0046263f
        int32_t i1 = (int32_t)((idxA >> 16) & 0xffff);    // 00462647 (AND of [E-0x1a])
        int32_t i2 = (int32_t)(idxB & 0xffff);            // 00462667
        MeshSliceEdge *rA = (MeshSliceEdge *)(edges + (K - 0x38)); // 0046263c/45 + [ESI+0x94] 0x4d
        MeshSliceEdge *rB = (MeshSliceEdge *)(edges + (K - 0x1c)); // 0046264f + 0x5a re-read
        MeshSliceEdge *rC = (MeshSliceEdge *)(edges + K);          // 00462670-72 (base 0x00462745)
        rA->vStart = i0; rA->vEnd = i1;                   // 00462652-55
        rB->vStart = i1; rB->vEnd = i2;                   // 00462660-6d
        rC->vStart = i2; rC->vEnd = i0;                   // 00462678-7b
        MeshSliceEdge *blockRec[3] = { rA, rB, rC };      // EBX (00462689) / EBP (004626ec) /
                                        // EBP (0046274f) - the search reads the REGISTER
        for (int32_t b = 0; b < 3; b++)                   // 00462684-ce / 6e6-2c / 45-90
        {
            MeshSliceEdge *rec = blockRec[b];             // compare fields +0x4 / +0x8
            int32_t found = -1;
            if (self->arr7c && self->arr7c->pData && self->arr7c->nCount > 0) {
                MeshSliceEdge **slots = (MeshSliceEdge **)self->arr7c->pData;
                for (int32_t e = 0; e < self->arr7c->nCount; e++) {
                    if (slots[e]->vStart == rec->vStart &&
                        slots[e]->vEnd   == rec->vEnd) { found = e; break; }
                }
            }
            if (found < 0) {                              // 004626d2/0x00462731/0x00462795 JGE skip
                void *stage = rec;                        // all three inserts stage in ONE cell,
                                        // E-0x28: 004626d9 / 0x00462738 / 0x0046279c do
                                        // `LEA EDX,[ESP+0x18]` AFTER the `PUSH -0x1` (ESP = E-0x40,
                                        // so the disp is E-0x28) and store the record pointer there
                                        // (004626dd / 0x0046273c / 0x004627a0). That is the span-
                                        // count cell (re-written at 004625a9 each pass), NOT the
                                        // counter cell E-0x24, which the tail reads with no push in
                                        // flight - my first reading of these three sites aliased
                                        // them with the counter and diff_emulate showed 26 missing
                                        // InsertAt calls.
                RE_FUNC(int32_t (__attribute__((fastcall)) *)(CDynArray *, const void *, int32_t),
                        0x00409c40)(self->arr7c, &stage, -1); // ECX = [ESI+0x7c] re-read 004626d4
            }
        }
        K += 0x54;                                        // 004627ad/0xb6/0xbf
    }
    return 1;                                             // 004627c9-0x004627d5
}
RE_REPLACE_SIG(0x00462500, MeshColliderBuilder_BuildTriangleEdgeRecords_00462500, "terrain", "83ec2c5355");

// 0x004629b0 vtable +0x18 (gen_data slot 0x0053cf78; caller 0x00461b70 at
// 00461c33 pushes NOTHING; RET plain c3 at 0x00462e04 -> RET 0, returns 1).
// Body 0x004629b0..0x00462e04 read IN FULL THIS session (asm.py slices
// 004629b0-b5d, 0x00462b5d-cd0, 0x00462cd0-e1f + the pack dump). Three stack
// MeshSliceEdge records (LEA ESI,[ESP+0x58] = E-0x54, 0x1c stride, ctor
// 0x00462e90 x3 at 004629c9-0x004629d4); per triangle t < snapshot nSnap
// ([ESI+0x60] copied at 004629e1, tail 00462dc7) - the head 004629f5 re-reads
// [ESI+0x60] LIVE and an out-of-range t skips ONLY the idx refresh (the
// record section 0x00462a93 still runs on the stale idx cells - same pattern
// as 0x00462500). Refresh = the span walk + COM Lock(desc {0x14,0,0,0,0})/
// Unlock pair above (00462a06-0x00462a8d, cells E-0x68..E-0x58; dwords at
// triData+0 -> cell E-0x80, triData+4 -> cell E-0x7c). 00462a93-bd fills the
// directed cycle edges[0]=i0->i1, [1]=i1->i2, [2]=i2->i0 (words of the cells).
// Three searches over arr7c (4-byte slots, count re-read) via
// MeshSliceEdge_Equals 0x00462e60 (RET 4, by name) -> found index else -1;
// then GetElementPtr(arr7c, idx) + [slot] deref (00462b17-0x00462bda) -
// -1/NULL faults exactly like the original (DynArr_ElementPtrInline precedent
// at 0x00492477-0x00492537). Skip whole triangle iff all three matched edges
// have +0x0c == 0 (00462bde-0x00462bf1 - the hit flag SliceEdgesByPlaneY
// wrote). Then walk the three slot ptrs (cells E-0x74/E-0x70/E-0x6c, walk
// cell E-0x88 starts at &E-0x74): per flag-set slot, pt = operator_new(12)
// (00462c1e-0x00462c25) + 3-dword copy of the hit point at slot+0x10, ALWAYS
// run - F9d/A960k: the 00462c2f JZ tests [EDI+0xc] = the same walk[c]->unk_0x0c
// flag 00462c18 already gated (dead branch), so a NULL alloc faults on the copy
// store 00462c38; the old "skip the copy, the first compare faults later" note
// misread that TEST as the alloc result. dedup pt against arr84 with
// Vec3f_Equals(0x00462e20) then Vec3f_IsDistanceXZSquaredLessThan(0x00462eb0,
// thr 0.25f = 0x3e800000 pushed at 00462c88) - on match free(pt) (0x00523220
// at 00462cc1-0x00462cc7) and use the index, else CDynArray_InsertAt
// (0x00409c40) appends pt and the index = old count (00462cb3-0x00462cb8).
// First flag-set slot's index -> cell E-0x98, later ones -> E-0x94.
// Counter cell E-0x8c counts flag-set slots; E-0x90 counts the walk (3).
// After the walk (00462d6b): counter != 2 -> MessageBoxA(NULL,
// "Intersections is messed up!" @0x0054a824, "MtnCollide", 0x40) (the plane
// should cross exactly 2 edges; 1 or 3 flags still continue); cells E-0x98/
// E-0x94 are NEVER re-initialised per triangle (walk init 00462bf7 writes only the
// counter/cursor, M144-56): with 1 flagged slot the other cell keeps the PREVIOUS
// triangle's index; named zero-init once here for the original's first-use garbage.
// ptA != ptB (00462d8c): ne = operator_new(12) (00462d90); if ne: ne[0] =
// 0x0053c2b0 (BASE vtable - MeshSliceEdge_BaseDtor's, NOT the ctor vtable),
// ne[1] = ptA, ne[2] = ptB (00462d9e-0x00462da7); InsertAt(arr8c, &ne, -1)
// (00462db2-0x00462dc2) appends the new edge POINTER into arr8c. Exit
// 00462ddc: three MeshSliceEdge_BaseDtor(0x00462ea0, by name) on the stack
// records (ESI = ESI-0x1c, EDI=3), EAX=1, RET.
extern "C" int32_t __attribute__((thiscall)) MeshColliderBuilder_LinkSliceEdgesAtHitPoints_004629b0(
    MeshColliderBuilder *self)
{
    MeshSliceEdge edges[3];
    for (int32_t c = 0; c < 3; c++) MeshSliceEdge_Ctor(&edges[c]); // 004629c9-0x004629d4
    CMeshGeometryExtractor *base = (CMeshGeometryExtractor *)self;
    uint32_t *sub = (uint32_t *)&base->m_extractor[0];
    int32_t nSnap = (int32_t)sub[0x04 / 4];          // 004629d6/0x004629e1 snapshot
    uint32_t idxA = 0, idxB = 0;                     // cells E-0x80 / E-0x7c (stale on miss)
    // M144-56: cells [ESP+0x14]/[ESP+0x18] (E-0x98/E-0x94 here) are ptA/ptB and are
    // NEVER re-initialised per triangle: the walk init at 00462bf7-00462c05 zeroes
    // only the flag counter ([ESP+0x20]) and sets the walk cursor/limit. A triangle
    // with exactly ONE flagged edge therefore compares the fresh index against the
    // PREVIOUS triangle's other cell (00462d84-8c reads both). Declared out here,
    // zero-initialised once as the named value for the original's first-use garbage.
    int32_t ptA = 0, ptB = 0;
    for (int32_t t = 0; t < nSnap; t++)              // 00462dc7-0x00462dd6
    {
        if (t < (int32_t)sub[0x04 / 4])              // 004629f5-0x00462a00 live gate
        {
            CDynArray *spans = (CDynArray *)sub[0x08 / 4];       // 00462a06
            int32_t nSpan = spans ? spans->nCount : 0;           // 00462a0f
            if (nSpan > 0) {                                     // 00462a16 JLE -> 0x00462a93
                int32_t rem = t;
                for (int32_t s = 0; s < nSpan; s++)  // 00462a1a-37
                {
                    int32_t *elem = (int32_t *)DynArr_ElementPtrInline(spans, s);
                    if (rem < elem[0]) {
                        void *pExec = (void *)sub[0x00 / 4];     // 00462a4b [ESI+0x5c]
                        uint32_t desc[5];
                        desc[0] = 0x14;                          // 00462a3f-0x00462a5f
                        desc[1] = desc[2] = desc[3] = desc[4] = 0;
                        if ((*(int (__attribute__((stdcall)) *)(void *, uint32_t *))
                                (*(void ***)pExec)[0x10 / 4])(pExec, desc) == 0) // Lock 00462a63-69
                        {
                            const uint8_t *triData = (const uint8_t *)desc[4] +
                                (uint32_t)elem[1] + (uint32_t)rem * 8;           // 00462a6d-73
                            idxA = *(const uint32_t *)triData;                   // 00462a77
                            idxB = *(const uint32_t *)(triData + 4);             // 00462a7e
                            (*(int (__attribute__((stdcall)) *)(void *))
                                (*(void ***)sub[0x00 / 4])[0x14 / 4])((void *)sub[0x00 / 4]); // Unlock 00462a85-8d
                        }
                        break;
                    }
                    rem -= elem[0];
                }
            }
        }
        int32_t i0 = (int32_t)(idxA & 0xffff);       // 00462a9b-0x00462aa0
        int32_t i1 = (int32_t)((idxA >> 16) & 0xffff); // [E-0x7e] 00462a97
        int32_t i2 = (int32_t)(idxB & 0xffff);       // 00462ac4
        edges[0].vStart = i0; edges[0].vEnd = i1;   // 00462aa6/0x00462ab9 -> E-0x50/E-0x4c
        edges[1].vStart = i1; edges[1].vEnd = i2;   // E-0x34/E-0x30
        edges[2].vStart = i2; edges[2].vEnd = i0;   // E-0x18/E-0x14
        int32_t mIdx[3];
        for (int32_t c = 0; c < 3; c++)             // searches 00462ad7-0x00462bc8
        {
            int32_t found = -1;
            CDynArray *arr = self->arr7c;
            if (arr && arr->pData) {
                MeshSliceEdge **slots = (MeshSliceEdge **)arr->pData;
                for (int32_t e = 0; e < arr->nCount; e++)
                    if (MeshSliceEdge_Equals(slots[e], &edges[c]) != 0) { found = e; break; }
            }
            mIdx[c] = found;
        }
        // slot deref 00462b17-0x00462bd4: -1/NULL -> helper returns NULL, the
        // [EAX] read faults, exactly like the original.
        MeshSliceEdge *slotA = *(MeshSliceEdge **)DynArr_ElementPtrInline(self->arr7c, mIdx[0]);
        MeshSliceEdge *slotB = *(MeshSliceEdge **)DynArr_ElementPtrInline(self->arr7c, mIdx[1]);
        MeshSliceEdge *slotC = *(MeshSliceEdge **)DynArr_ElementPtrInline(self->arr7c, mIdx[2]);
        if (!slotA->unk_0x0c && !slotB->unk_0x0c && !slotC->unk_0x0c) // 00462bde-0x00462bf1
            continue;
        MeshSliceEdge *walk[3] = { slotA, slotB, slotC };             // cells E-0x74/E-0x70/E-0x6c
        int32_t nFlag = 0;                                            // cell E-0x8c
        // ptA/ptB persist across triangles (M144-56; see the declaration above).
        for (int32_t c = 0; c < 3; c++)                // walk 00462c0d-0x00462d65
        {
            if (walk[c]->unk_0x0c == 0)               // 00462c13-18 JZ -> advance
                continue;
            float *pt = (float *)crt_operator_new(0xc); // 00462c1e-25 (PUSH 0xc, 0x00523420)
            // F9d/A960k: NO alloc guard - 00462c27 MOV EAX,[EDI+0xc] re-reads
            // walk[c]->unk_0x0c (EDI unchanged since 00462c11, the call cannot
            // alter it), so the 00462c2d TEST + 00462c2f JZ 0x00462c46 is a DEAD
            // branch and the copy always runs: if operator_new returned NULL,
            // 00462c38 MOV [ECX],EDX with ECX = ESI = 0 faults on that store.
            const uint32_t *srcp = (const uint32_t *)((char *)walk[c] + 0x10); // 00462c31 ADD EDI,0x10
            ((uint32_t *)pt)[0] = srcp[0];        // 3-dword copy 00462c34-0x00462c43
            ((uint32_t *)pt)[1] = srcp[1];        // ECX = ESI = pt, EDX/EAX/EDX loads
            ((uint32_t *)pt)[2] = srcp[2];
            CDynArray *arr84 = self->arr84;           // 00462c4e-52
            int32_t cnt84 = arr84 ? arr84->nCount : 0;
            int32_t found = -1;
            if (cnt84 > 0) {
                for (int32_t e = 0; e < cnt84; e++) { // 00462c69-0x00462c9d (arm1) / 0x00462ceb-0x00462d27 (arm2)
                    float *q = *(float **)DynArr_ElementPtrInline(arr84, e); // 00462c6f-7a
                    if (Vec3f_Equals((const Vec3f *)q, (const Vec3f *)pt) != 0 ||
                        Vec3f_IsDistanceXZSquaredLessThan((const Vec3f *)q, (const Vec3f *)pt, 0.25f) != 0) {
                        crt_free(pt);                 // 00462cc1-0x00462cc7
                        found = e;
                        break;
                    }
                }
            }
            if (found < 0) {
                RE_FUNC(int32_t (__attribute__((fastcall)) *)(CDynArray *, const void *, int32_t),
                        0x00409c40)(arr84, &pt, -1);  // 00462ca3-0x00462cb3 / 0x00462d29-3d
                found = cnt84;                        // 00462cb8 / 00462d42 cell = old count
            }
            if (nFlag == 0) ptA = found; else ptB = found;   // cells E-0x98 / E-0x94
            nFlag++;                                  // 00462d46
        }
        if (nFlag != 2)                               // 00462d6b-0x00462d7e
            MessageBoxA(NULL, "Intersections is messed up!", "MtnCollide", 0x40);
        if (ptA != ptB)                               // 00462d84-8c
        {
            uint32_t *ne = (uint32_t *)crt_operator_new(0xc);   // 00462d90-9c
            if (ne) { ne[0] = 0x0053c2b0; ne[1] = (uint32_t)ptA; ne[2] = (uint32_t)ptB; } // 00462d9e-a7
            void *neCell = ne;                        // cell E-0x80 00462dae
            RE_FUNC(int32_t (__attribute__((fastcall)) *)(CDynArray *, const void *, int32_t),
                    0x00409c40)(self->arr8c, &neCell, -1); // 00462db2-0x00462dc2
        }
    }
    for (int32_t c = 2; c >= 0; c--)                  // dtor 00462de8-0x00462df3 (descending)
        MeshSliceEdge_BaseDtor(&edges[c]);
    return 1;                                         // 00462df8
}
RE_REPLACE_SIG(0x004629b0, MeshColliderBuilder_LinkSliceEdgesAtHitPoints_004629b0, "terrain", "81ec9c0000");

// 0x00461b70 vtable +0x08 (gen_data slot 0x0053cf68): the slice orchestrator.
// Body 0x00461b70..0x00461efb read IN FULL THIS session (pack dump + three
// asm.py slices 00461c13-d5e, 0x00461d63-e5b, 0x00461e5b-f19).
// ABI (M140u-2 re-read of the raw asm THIS session): thiscall(ECX = self)
// RET 0x10 - FOUR stack args ([E+4] float a1 = planeY, [E+8] a2, [E+0xc] a3,
// [E+0x10] a4-flag); EVERY RET is c2 1000 (00461b9f/c10/c2b/c41/c5a/cc5/efb).
// The session-332 "READS a 5th slot at [E+0x14]" was a slot miscount: the
// gate at 00461d4a reads [ESP+0x38] with ESP = E-0x28 -> E+0x10 (arg4), and
// the flag-scan FCOMP at 00461bd9 reads [ESP+0x2c] with ESP = E-0x28 ->
// E+0x4 (planeY); the vtbl+0x14 call pushes planeY at 00461c1a for its RET 4.
// Q48's "5 args (thiscall pops 5)" deviation is RETRACTED - 4 stack args make
// thiscall emit RET 0x10, exactly as the original.
// Flow: *a2 = *a3 = 0 (00461b7b-87); CMeshGeometryExtractor_-
// ExtractTransformedVertices (0x00492a20, by name) - 0 -> return 0
// (00461b8f-0x00461b9f). Flag scan 00461ba2-0x00461bf3: over m_pArray (count
// read ONCE at entry) find the first vertex with (float)[vert+4] >= a1
// ordered (FCOMP a1 slot, TEST AH,1 JNZ skip = less-or-NaN skipped) -> EDI
// flag. If no vertex passes -> return 1 with *a2=*a3=0 (00461bf5 JZ 0x461eef).
// Else the virtual trio (all on this object, same bodies wired in this
// session - called BY NAME here, the vtable +0x10/+0x14/+0x18 slots at
// 0x0053cf70/74/78 get these pointers): BuildTriangleEdgeRecords,
// SliceEdgesByPlaneY(self, a1), LinkSliceEdgesAtHitPoints - any returning 0
// -> return 0 (00461c07/0x00461c22/0x00461c38).
// ChainSliceEdgesIntoLoops(self, NULL, NULL) (0x00462f00 by name, 00461c44-
// 0x00461c4a) - 0 -> return 0. nMin = min(arr84 ? nCount : 0, arr8c ? nCount
// : 0) (00461c5d-0x00461c95); *a3 = nMin (00461c97-9d, slot E+0xc - M140u-2:
// the old C wrote the E+0x10 slot); if nMin == 0 -> return 1 (00461c9f).
// buf = crt_malloc(12*nMin) (0x005230f0 at 00461cac); *a2 = buf (00461cb1:
// ECX = [ESP+0x34] with the malloc PUSH in flight, ESP = E-0x2c -> E+8;
// store 00461cba before the NULL test); buf == 0 -> return 0 (0x00461cbc).
// Copy/gather loop 00461cc8-0x00461d44 for e in 0..nMin-1: P = arr8C[e]
// (00461cd2 MOV ECX,[EBP+0x8c] - M140u-2: the old C used arr84; GetElementPtr
// inlined); qIdx = (int)P[1] (the +4 slot is a NEXT index - 00461d00 MOV
// EDX,[EDX+4]); Q = arr84[qIdx] via the same inline lookup (00461cf8 EAX =
// [EBP+0x84]: idx<0 -> slot count-1 00461d0d-11, idx>=count or arr84 NULL ->
// load 0 -> the [0] deref faults, exactly like 00461d05/0x00461d18);
// buf[3e..3e+2] = Q[0..2] dwords (00461d2c-0x00461d41 raw copies).
// If a4 != 0 (00461d4a-50, slot E+0x10): n2 = Polygon2D_RemoveColinearVertices(
// buf, *a3) (0x004631b0, stdcall RET 8, pushes 00461d58-5b); if n2 != *a3
// (00461d63 CMP EAX,[EDI], EDI = a3): *a3 = n2 (00461d69); if n2 == 0 ->
// crt_free(buf) (0x00523220 at 00461d74) else the GROWTH ARM (00461d7e-
// 0x00461d94): ESI = [ESP+0x30] = a2 (NOT buf - M140u-2 fixes the session-
// 332 "stores into buf[0] / use-after-free" misdecode), buf2 = crt_realloc(
// 0x005231c0)(buf, 12*n2), and 00461d94 MOV [ESI],EAX stores the result
// THROUGH a2: *a2 = buf2.
// nMin >= 3 gate (00461d9c JL 0x00461eef -> return 1); t = nMin/3 (magic
// 0x55555556 IMUL 00461da7-0x00461dac).
// x87 block 00461dae-0x00461e8b (F9d/A960j rewrote it from `x87expr.py
// 0x00461b70 --from 0x00461dae --to 0x00461e90`; the inline comment at the
// block carries the per-store expressions). Cells c0@E-0x18 c1@E-0x14
// c2@E-0x10 c3@E-0xc (written TWICE: 00461df7 = W0-V0, then 00461e35 =
// (W1-V1)*c2-(W2-V2)*c1) c4@E-0x8 c5@E-0x4, all float-rounded at the store;
// the differences dW0/dW1/dW2 also live 80-bit in the F-stack and feed the
// FMULs at 00461e21/0x00461e2f. r = FSQRT(c3f^2 + T^2 + Z*c5f); divide ONLY
// when r is ordered and non-zero, else 00461e7e FSTP ST0 leaves T; the final
// FCOMP dword 0.0f @0x0053c270 reverses iff that value is > 0 ordered.
// Tail 00461e8d-0x00461eed (M140u-2): k = (nMin - 3t)/2 = (nMin % 3)/2
// (MOV EAX,EDI; SUB EAX,EDX=3t; SAR 1; JLE skip), each pass swaps element i
// (ECX forward from 0) with element nMin-1-i (dst = buf+12nMin-12, -12/pass)
// -> exactly ONE swap, only when nMin % 3 == 2. The old "k = nMin/2 full
// reversal" description was wrong for every nMin.
// Exit 00461eef: return 1.
extern "C" int32_t __attribute__((thiscall)) MeshColliderBuilder_BuildSlicedContourLoop_00461b70(
    MeshColliderBuilder *self, float planeY, uint32_t *a2, uint32_t *a3, int32_t a4)
{
    *a2 = 0;                                          // 00461b7b
    *a3 = 0;                                          // 00461b87
    CMeshGeometryExtractor *base = (CMeshGeometryExtractor *)self;
    if (CMeshGeometryExtractor_ExtractTransformedVertices(base) == 0) // 00461b8f-0x00461b96
        return 0;
    int32_t flag = 0;
    if (base->m_pArray) {                             // 00461ba2-0x00461bb2
        int32_t cnt = base->m_pArray->nCount;         // read ONCE 00461bad
        for (int32_t i = 0; i < cnt; i++) {
            const float *v = *(const float **)DynArr_ElementPtrInline(base->m_pArray, i); // 00461bbc-0x00461bc8
            if ((ld)v[1] >= (ld)planeY) { flag = 1; break; } // 00461bd5-0x00461beb: skip iff C0 (less-or-NaN)
        }
    }
    if (flag == 0) return 1;                          // 00461bf5-0x00461bf7
    if (MeshColliderBuilder_BuildTriangleEdgeRecords_00462500(self) == 0) return 0; // vtbl+0x10 00461c02
    if (MeshColliderBuilder_SliceEdgesByPlaneY_00462860(self, planeY) == 0) return 0; // vtbl+0x14 00461c1d
    if (MeshColliderBuilder_LinkSliceEdgesAtHitPoints_004629b0(self) == 0) return 0;          // vtbl+0x18 00461c33
    if (MeshColliderBuilder_ChainSliceEdgesIntoLoops(self, NULL, NULL) == 0) return 0;        // 00461c4a
    int32_t n84 = self->arr84 ? self->arr84->nCount : 0;    // 00461c5d-7d
    int32_t n8c = self->arr8c ? self->arr8c->nCount : 0;
    int32_t nMin = (n84 < n8c) ? n84 : n8c;                 // 00461c7f-95
    *a3 = (uint32_t)nMin;                                   // 00461c97-9d EDI=[ESP+0x34]=E+0xc; [EDI]=EAX
    if (nMin == 0) return 1;                                // 00461c9f
    char *buf = (char *)crt_malloc((size_t)(uint32_t)(nMin * 12)); // 0x005230f0 at 00461cac
    *a2 = (uint32_t)(uintptr_t)buf;                         // 00461cb1-94 ECX=[ESP+0x34] (PUSH in
                                                            // flight, E+8) -> store [ECX]=EAX BEFORE
                                                            // the NULL test (pointer stored when NULL)
    if (!buf) return 0;                                     // 00461cbc
    for (int32_t e = 0; e < nMin; e++)                      // copy/gather 00461cc8-44
    {
        uint32_t *P = *(uint32_t **)DynArr_ElementPtrInline(self->arr8c, e); // 00461cd2 [EBP+0x8c] -
                                                            // M140u-2: arr8c, NOT arr84 (old C); e <
                                                            // nMin <= count8c so the guard never trips
        int32_t qIdx = (int32_t)P[1];                       // 00461cf6/0x00461d00 ([P+4] = NEXT index)
        uint32_t *Q = *(uint32_t **)DynArr_ElementPtrInline(self->arr84, qIdx); // 00461cf8-22 ([EBP+0x84]);
                                                            // idx<0 -> count-1, idx>=count/NULL ->
                                                            // the [0] deref faults (00461d28)
        memcpy(buf + 12 * e, Q, 12);                        // 00461d2c-0x00461d41 (raw dword copies)
    }
    if (a4 != 0) {                                          // 00461d4a-50 EAX=[ESP+0x38]=E+0x10
        int32_t nNow = (int32_t)*a3;                        // 00461d56 MOV EDX,[EDI], EDI = a3
        int32_t n2 = Polygon2D_RemoveColinearVertices((float *)buf, nNow); // 00461d58-db PUSH *a3, PUSH *a2
                                                            // (RET 8), CALL 0x004631b0
        if (n2 != nNow) {                                   // 00461d63 CMP EAX,[EDI]; JZ skip
            *a3 = (uint32_t)n2;                             // 00461d67-69 TEST EAX; [EDI]=EAX
            if (n2 == 0) crt_free(buf);                     // 00461d6d-79 free(*a2), *a2 left stale
            else {
                buf = (char *)crt_realloc(buf, (size_t)(uint32_t)(n2 * 12)); // 0x005231c0 at 00461d8c
                *a2 = (uint32_t)(uintptr_t)buf;             // 00461d94 MOV [ESI],EAX with ESI = a2
                                                            // ([ESP+0x30]=E+8) - NOT buf[0]: the
                                                            // session-332 "writes into the first
                                                            // float / use-after-free" claim was a
                                                            // PUSH-slot miscount; *a2 = NULL on a
                                                            // failed realloc faults at pf[0] below,
                                                            // exactly like the original
                nMin = n2;                                  // *a3 feeds the gate below
            }
        }
    }
    nMin = (int32_t)*a3;                                    // 00461d96 MOV EDI,[EDI] reload *a3 (also after free arm)
    buf = (char *)(uintptr_t)*a2;                           // 00461d98 reload *a2 (stale after the free arm - faithful)
    if (nMin < 3) return 1;                                 // 00461d9c JL 0x00461eef
    // ---- x87 block (00461dae-0x00461e8b), F9d/A960j REWRITE: the session-332
    // symbolic replay put the wrong values in three cells (it read c2/c3/c4 as
    // products and mixed up which differences were re-loaded from the dword
    // cells). Evidence: `x87expr.py 0x00461b70 --from 0x00461dae --to 0x00461e90`
    // (run THIS session) plus the F-stack walk of 126301-126385 below.
    //   00461dd9 slot[E-0x18] = ([ESI] - [ESI + EDX*0x4])                  = p0x - V0
    //   00461df7 slot[E-0xc]  = ([ESI + EAX*0x8] - [EAX])                  = W0  - V0
    //   00461dfd slot[E-0x8]  = ([ESI + EAX*0x8 + 0x4] - [EAX + 0x4])      = W1  - V1
    //   00461e05 slot[E-0x14] = ([ESI + 0x4] - [EAX + 0x4])                = p0y - V1
    //   00461e11 slot[E-0x10] = ([ESI + 0x8] - [EAX + 0x8])                = p0z - V2
    // ([EAX] is V after 00461dd6 `LEA EAX,[ESI+EDX*4]` (EDX = 3t) and
    //  [ESI+EAX*0x8] is W from the 00461dc3-0x00461dca FLDs (EAX = 3t then):
    //  elements t and 2t of the buffer, IN BOUNDS for nMin >= 3, 6t+2 <= 3nMin-1)
    // The five FST/FSTP cells hold ROUNDED floats; each difference also stays
    // in the F-stack (dW0/dW1/dW2 below) and the FMULs that use it there are
    // 80-bit - 00461e21/0x00461e2f multiply the REGISTER dW0/dW2, and the
    // 00461e4f FMUL uses the c3o cell value pushed at 00461e1b (the OLD E-0xc,
    // re-read before 00461e35 overwrote it), while 00461e3b FLDs the NEW one.
    const float *pf = (const float *)buf;                   // ESI = *a2 (00461d9f)
    int32_t t = nMin / 3;                                   // magic 0x55555556 IMUL 00461da7-0x00461dac
    const float *V = pf + 3 * t;                            // 00461dd6 EAX = ESI+12t
    const float *W = pf + 6 * t;                            // 00461dd3 ECX = ESI+24t
    const ld p0x = (ld)pf[0], p0y = (ld)pf[1], p0z = (ld)pf[2];   // 00461dae-0x00461db3
    const ld W0 = (ld)W[0], W1 = (ld)W[1], W2 = (ld)W[2];         // 00461dc3-0x00461dca
    const ld V0 = (ld)V[0], V1 = (ld)V[1], V2 = (ld)V[2];         // 00461dd0-0x00461df2 FSUBs
    const ld dW0 = W0 - V0, dW1 = W1 - V1, dW2 = W2 - V2;         // kept 80-bit in ST
    const float c0f  = (float)(p0x - V0);                   // FSTP 00461dd9 (slot E-0x18)
    const float c3of = (float)dW0;                          // FST 00461df7 (slot E-0xc, OLD)
    const float c4f  = (float)dW1;                          // FST 00461dfd (slot E-0x8)
    const float c1f  = (float)(p0y - V1);                   // FSTP 00461e05 (slot E-0x14)
    const float c2f  = (float)(p0z - V2);                   // FSTP 00461e11 (slot E-0x10)
    const ld T = dW2 * (ld)c0f - dW0 * (ld)c2f;             // FMUL 00461e21, FMUL 00461e2f,
                                        // FSUBP ST3,ST0 00461e39 (x87expr 00461e6b operand)
    const float c3f = (float)(dW1 * (ld)c2f - dW2 * (ld)c1f); // FMUL 00461e0b/0x00461e17,
                                        // FSUBP ST2,ST0 00461e2b, FSTP 00461e35 (new slot E-0xc)
    const ld Z = (ld)c3of * (ld)c1f - (ld)c4f * (ld)c0f;    // FMUL 00461e4f, FMUL 00461e57,
                                        // FSUBP 00461e5b = slot[E-0xc(old)]*slot[E-0x14]
                                        //          - slot[E-0x8]*slot[E-0x18]
    const float c5f = (float)Z;                             // FST 00461e5d (slot E-0x4)
    const ld sum = (ld)c3f * (ld)c3f + T * T + Z * (ld)c5f; // 00461e3f/0x00461e4b/0x00461e55/0x00461e61/0x00461e65
    const ld r = __builtin_sqrtl(sum);                      // FSQRT 00461e69
    ld L;
    if (r != 0.0L && r == r) L = T / r;                     // 00461e6b FCOM 0.0 (double @0x0053c268),
                                        // TEST AH,0x40 / JNZ 0x00461e76: FDIV only when ordered, != 0
    else L = T;                                             // 00461e7e FSTP ST0 pops r and LEAVES T in
                                        // ST0 - the old "+0.0 underflow push" note was wrong
    if (L > (ld)0.0f) {                                     // 00461e80-88 FCOMP dword 0.0f @0x0053c270; reverse iff L > 0 ordered (NaN/0/neg -> none, C3/C0 = JNZ)
        float *fb = (float *)buf;
        int32_t k = nMin / 2;                               // 00461e8d MOV EAX,EDI (EDI = nMin, reloaded
                                                            // 00461d96, >= 3 by the 00461d9c JL gate);
                                                            // 00461e8f CDQ OVERWRITES EDX with EAX>>31
                                                            // (review 1126 #6: the M140u-2 note thought
                                                            // the 00461dc0 LEA EDX,3t was still live),
                                                            // 00461e90 SUB EAX,EDX + 00461e92 SAR EAX,1 =
                                                            // MSVC signed nMin/2; 00461e94-96 TEST/JLE skip
        for (int32_t i = 0; i < k; i++) {                   // counter cell reuses E+0x8 00461ea0/ee4-94
            float *hi = fb + 3 * i;                         // ECX starts at buf, +0x0c per pass
            float *lo = fb + 3 * (nMin - 1 - i);            // dst = buf + 12nMin - 12, SUB 0x0c/pass
                                                            // (00461e98-0x00461ea8)
            for (int32_t c = 0; c < 3; c++) { float tmp = hi[c]; hi[c] = lo[c]; lo[c] = tmp; }
        }
    }
    return 1;                                               // 00461eef-0x00461efb
}
RE_REPLACE_SIG(0x00461b70, MeshColliderBuilder_BuildSlicedContourLoop_00461b70, "terrain", "8b44240883");
