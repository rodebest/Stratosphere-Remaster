// Heightfield grids - Milestone 81 rebuild (0x004971c0..0x00497ef0).
// Every function here was mapped from decomp/strat_all.asm; see the one-line headers.
#pragma GCC optimize("excess-precision=standard")
#include "strat.h"
#include "heightfield.h"
#include "vfs.h"

// VFS write-notify (0x004de2c0, REBUILT vfs.cpp:35/42 - links by name in the
// standalone build); same site macro as fortfile.cpp:78.
#define VFS_NotifyWrite RE_FUNC(void (__attribute__((fastcall)) *)(void *stream, int32_t n), 0x004de2c0)
// VFS read-notify (0x004de290; named hook CVirtualFile_NotifyReadCallbacks,
// net_opcodes.cpp:607); same site macro as fortfile.cpp:86.
#define VFS_NotifyRead RE_FUNC(void (__attribute__((fastcall)) *)(void *stream, int32_t n), 0x004de290)

// 0x004971c0: thiscall(float delta), RET 4. Adds delta to every height that is not 0.0f
// and widens minY/maxY; for the packed form it goes through the GetHeight/SetHeight slots.
__attribute__((thiscall)) void HF_OffsetNonZeroHeights(CHeightfieldGrid *self, float delta)
{
    if (self->isPacked == 0) {
        int n = self->depth * self->width;
        for (int i = 0; i < n; i++) {
            if (x87_c3(self->heights[i], HF_kZero)) // FCOMP; TEST AH,0x40 (== or NaN): skip
                continue;
            self->heights[i] = (float)((ld)delta + self->heights[i]);
            float h = self->heights[i];
            if (x87_c0(h, self->minY))
                self->minY = h;
            else if (!x87_c0c3(h, self->maxY))
                self->maxY = h;
        }
        return;
    }
    for (int z = 0; z < self->depth; z++) {
        for (int x = 0; x < self->width; x++) {
            ld v = HF_VGetHeight(self)(self, x, z);
            if (x87_c3(v, HF_kZero))
                continue;
            HF_VSetHeight(self)(self, x, z, (float)(v + delta));
        }
    }
}
RE_REPLACE_SIG(0x004971c0, HF_OffsetNonZeroHeights, "heightfield", "53568bf157");

// 0x004972e0: thiscall(uint flags), RET 4. CTopHeightfieldGrid scalar deleting destructor:
// frees the packed bytes and the float heights (pointers are not cleared), then self if bit 0.
__attribute__((thiscall)) CHeightfieldGrid *HF_TopScalarDtor(CHeightfieldGrid *self, unsigned int flags)
{
    uint8_t *packed = self->packed;
    self->vtbl = (void *)HF_VTBL_TOP;
    if (packed)
        Mem_Free(packed);
    float *heights = self->heights;
    self->vtbl = (void *)HF_VTBL_BASE;
    if (heights)
        Mem_Free(heights);
    if (flags & 1)
        Mem_Free(self);
    return self;
}
RE_REPLACE_SIG(0x004972e0, HF_TopScalarDtor, "heightfield", "568bf18b46");

// 0x00497330: thiscall(5 dwords), RET 0x14. CTopHeightfieldGrid ctor: base ctor 0x00495490
// with the same 5 args, then vtable 0x0053ce28, packed=NULL, isPacked=0, type=2.
__attribute__((thiscall)) CHeightfieldGrid *HF_TopCtor(CHeightfieldGrid *self, uint32_t a1, uint32_t a2,
                                                       uint32_t a3, uint32_t a4, uint32_t a5)
{
    HF_BaseCtor(self, a1, a2, a3, a4, a5);
    self->vtbl = (void *)HF_VTBL_TOP;
    self->packed = 0;
    self->isPacked = 0;
    self->type = 2;
    return self;
}
RE_REPLACE_SIG(0x00497330, HF_TopCtor, "heightfield", "8b4424148b");

// 0x004975c0: thiscall(), RET. CBottomHeightfieldGrid default ctor: clears +0x40/+0x54/
// +0x58/+0x5c, vtable 0x0053ce58, type=3. Returns self.
__attribute__((thiscall)) CHeightfieldGrid *HF_BottomCtorDefault(CHeightfieldGrid *self)
{
    self->heights = 0;
    self->unk_54 = 0;
    self->unk_58 = 0;
    self->packed = 0;
    self->vtbl = (void *)HF_VTBL_BOTTOM;
    self->type = 3;
    return self;
}
RE_REPLACE_SIG(0x004975c0, HF_BottomCtorDefault, "heightfield", "8bc133c989");

// 0x004975e0: thiscall(5 dwords), RET 0x14. CBottomHeightfieldGrid ctor (as 0x00497330,
// vtable 0x0053ce58, type=3).
__attribute__((thiscall)) CHeightfieldGrid *HF_BottomCtor(CHeightfieldGrid *self, uint32_t a1, uint32_t a2,
                                                          uint32_t a3, uint32_t a4, uint32_t a5)
{
    HF_BaseCtor(self, a1, a2, a3, a4, a5);
    self->vtbl = (void *)HF_VTBL_BOTTOM;
    self->packed = 0;
    self->isPacked = 0;
    self->type = 3;
    return self;
}
RE_REPLACE_SIG(0x004975e0, HF_BottomCtor, "heightfield", "8b4424148b");

// 0x00497620: thiscall(const float *pt, int *outX, int *outZ), RET 0xc. Returns 1 when pt
// lies inside the X/Z bounds and GetHeight(cell) <= pt.y <= maxY. Writes the cell
// (ftol(ceil((p - min - off) * invCell - bias))) as soon as the X/Z bounds test passes.
__attribute__((thiscall)) int HF_BottomContainsPoint(CHeightfieldGrid *self, const float *pt, int *outX, int *outZ)
{
    if (x87_c0(pt[0], self->minX))
        return 0;
    if (!x87_c0c3(pt[0], self->maxX))
        return 0;
    if (x87_c0(pt[2], self->minZ))
        return 0;
    if (!x87_c0c3(pt[2], self->maxZ))
        return 0;
    *outX = x87_ftol(CRT_ceil((double)((((ld)pt[0] - self->minX) - self->offX) * self->invCellSize - (ld)HF_kCellBias)));
    int z = x87_ftol(CRT_ceil((double)((((ld)pt[2] - self->minZ) - self->offZ) * self->invCellSize - (ld)HF_kCellBias)));
    *outZ = z;
    int x = *outX; // reloaded after the *outZ store (MOV EBX,[EBX] at 0x004976c2)
    float y = pt[1];
    if (!x87_c0c3(y, self->maxY))
        return 0;
    ld h = HF_VGetHeight(self)(self, x, z);
    if (!x87_c0c3(h, y))
        return 0;
    return 1;
}
RE_REPLACE_SIG(0x00497620, HF_BottomContainsPoint, "heightfield", "5356578b7c");

// ================= I92 chunk 3 (M080b_reply, P080e/P080f): base-class functions =================
// All bodies read IN FULL vs decomp/strat_all.asm THIS session: 0x00495460 lines
// 193820-193840, 0x00495490 lines 193841-193969, 0x00495620 lines 193970-193994,
// 0x00495650 lines 193995-194017, 0x00495770 lines 194110-194185. Constant values
// k_fConst_53cdd4=0.5f / k_fConst_53cddc=1.0f from Ghidra read_memory 0x0053cdc0.

// 0x00495460: thiscall(uint32 flags), RET 4. Scalar deleting destructor: frees ONLY
// the float heights buffer (+0x40, read BEFORE the vtbl reset); the packed bytes are
// freed by the top dtor 0x004972e0. vtbl := HF_VTBL_BASE at 00495466; free(self) iff
// flags bit 0 (TEST byte [ESP+0x8],1 at 00495479); EAX = self. NOT TESTABLE: CRT heap.
__attribute__((thiscall)) CHeightfieldGrid *CHeightfieldGrid_scalar_deleting_dtor(
    CHeightfieldGrid *self, uint32_t flags)
{
    float *heights = self->heights;                 // 00495463 MOV EAX,[ESI+0x40]
    self->vtbl = (void *)HF_VTBL_BASE;              // 00495466 MOV [ESI],0x53cdf8
    if (heights != 0)
        Mem_Free(heights);                           // 00495471 CALL 0x00523220, ADD ESP,4
    if ((flags & 1u) != 0)
        Mem_Free(self);
    return self;                                    // 00495489 MOV EAX,ESI; RET 4
}
RE_REPLACE_SIG(0x00495460, CHeightfieldGrid_scalar_deleting_dtor, "heightfield", "568bf18b46");

// 0x00495490: thiscall(minX, minZ, maxX, maxZ, cellSize - 5 dwords), RET 0x14. Base
// grid ctor (slot mapping matches terrain.cpp:2097: minX=p1 ... cellSize=p5; Ghidra C
// cross-checked). NOT TESTABLE: CRT_malloc + g_nHeightfieldAllocBytes bookkeeping.
// Width/depth per the asm (whole FSTP/FLD/FXCH chain re-replayed 2026-11-12 for the
// A911c/A711c finding, F5): exactly TWO CRT_ceil calls (00495522, 00495537).
// ceil1X = ceil((double)(spanX80/cell)) (80-bit quotient, FSTP qword 0049551f);
// ceil1Z = ceil((double)((float)spanZ80 / self->cellSize)) - the Z span is stored as
// a FLOAT at 0049551b (overwrites arg3 slot E+0xc), re-FLDed at 00495527 and FDIVed
// by the struct cellSize at 0049552b. ceil1Xf = (float)ceil1X stored 00495530,
// ceil1Zf = (float)ceil1Z stored 00495542; width/depth are ftol of those floats + 1.
// The margins use ceil1Xf/ceil1Zf (0049555f reloads the ceil1Xf slot), NOT further
// ceils (the old body's four-ceil reading was an artefact of the slot shift after
// ADD ESP,0x8 at 00495546). marginX80/marginZ80 stay 80-bit: FLD ST1 duplicates at
// 00495587/0049558a are what get rounded by the offX/offZ FSTPs (00495591/00495594);
// the originals on the stack feed the unk_44 adds/subs (004955a5..004955b1).
CHeightfieldGrid *__attribute__((thiscall)) CHeightfieldGrid_Ctor(
    CHeightfieldGrid *self, float minX, float minZ, float maxX, float maxZ, float cellSize)
{
    const ld spanX80 = (ld)maxX - (ld)minX;               // 00495491-95
    const ld inv80 = (ld)k_fConst_53cddc / (ld)cellSize;  // 00495499-9f: 1.0f / p5
    const ld qX80 = spanX80 / (ld)cellSize;               // 004954c5 (FDIV p5 slot)
    const ld spanZ80 = (ld)maxZ - (ld)minZ;               // 004954d3-d7 (p4 - p2)
    const ld half80 = (ld)cellSize * (ld)k_fConst_53cdd4; // 004954c9-cd: 0.5f

    self->vtbl = (void *)HF_VTBL_BASE;                    // 004954ae
    self->type = 1;                                       // 004954b4
    self->maxY = 0.0f;                                    // 004954bb [ESI+0x18]=EDI
    self->minY = 0.0f;                                    // 004954be [ESI+0x0c]=EDI
    self->minX = minX;                                    // FSTP chain 004954e3-004954fe
    self->maxX = maxX;
    self->minZ = minZ;
    self->maxZ = maxZ;
    self->cellSize = cellSize;                            // 00495505
    self->invCellSize = (float)inv80;                     // 0049550c
    self->unk_30 = (float)half80;                         // 00495511
    self->unk_34 = (float)-half80;                        // FCHS 00495508, FSTP 00495516

    const float spanXf = (float)spanX80;                  // 004954c1 FST slot E-0x4
    const float spanZf = (float)spanZ80;                  // 0049551b FSTP slot E+0xc
    const ld ceil1X = CRT_ceil((double)qX80);             // 0049551f FSTP qword; CALL 0x00528e70
    const float ceil1Xf = (float)ceil1X;                  // 00495530 FSTP slot E+0x14
    // 00495527-2b: the Z quotient uses the FLOAT spanZ slot and the STRUCT cellSize,
    // ceil is CALLed at 00495537 on (double) of it (FSTP qword 00495534).
    const ld ceil1Z = CRT_ceil((double)((ld)spanZf / (ld)self->cellSize));
    const float ceil1Zf = (float)ceil1Z;                  // 00495542 FSTP slot E+0x4
    self->width = x87_ftol((ld)ceil1Xf) + 1;              // 00495549 ftol, INC 00495552, [0x38]
    self->depth = x87_ftol((ld)ceil1Zf) + 1;              // 00495556 ftol, INC 00495589, [0x3c]

    const ld marginX80 = ((ld)spanXf - (ld)ceil1Xf * (ld)self->cellSize)
                         * (ld)k_fConst_53cdd4;           // FSUBR 0049556d, FMUL .5 00495579
    const ld marginZ80 = ((ld)spanZf - (ld)ceil1Zf * (ld)self->cellSize)
                         * (ld)k_fConst_53cdd4;           // FSUBR 00495573, FMUL .5 00495581
    self->offX = (float)marginX80;                        // 00495591 [0x20] (FLD ST1 copy)
    self->offZ = (float)marginZ80;                        // 00495594 [0x24] (FLD ST1 copy)

    // 00495597-004955d6: grid bounding box from the 80-bit margin ORIGINALS left on
    // the stack (004955a5 FSUB ST0,ST4 and 004955a9 FSUB ST0,ST4 both use ST4 =
    // marginZ80: maxZ AND maxX get marginZ, kept faithfully per P080e; +0x50 =
    // maxZ - marginZ80 via 004955d4 FXCH/004955d6 FSTP).
    self->unk_44[0] = (float)((ld)self->minX + marginX80); // +0x44 (EAX route 004955c7/ce)
    self->unk_44[1] = (float)((ld)self->minZ + marginZ80); // +0x48 004955cb
    self->unk_44[2] = (float)((ld)self->maxX - marginZ80); // +0x4c 004955d1
    self->unk_44[3] = (float)((ld)self->maxZ - marginZ80); // +0x50 004955d6

    const uint32_t nCells = (uint32_t)self->depth * (uint32_t)self->width; // IMUL 004955dc
    self->heights = (float *)CRT_malloc(nCells << 2);     // SHL 2, 004955e5; CRT 0x005230f0
    g_nHeightfieldAllocBytes += (int32_t)(nCells * 4u);   // 004955f8-00495603 LEA/IMUL*4
    self->unk_54 = 0;                                     // 00495609
    self->unk_58 = 0;                                     // 0049560c
    return self;
}
RE_REPLACE_SIG(0x00495490, CHeightfieldGrid_Ctor, "heightfield", "51d9442410");

// 0x00495620: thiscall(stream), RET 4. WriteHeader vtable slot +0x1c (ECX = this kept
// from entry, 0049562b); on 0 return 0 (00495630); else WriteData slot +0x24 and the
// NEG/SBB/NEG at 0049563f-44 maps the slot result: 1 iff NONZERO. NOT TESTABLE
// (virtual stream dispatch); modelmgr.cpp already calls these VAs as vtable slots.
__attribute__((thiscall)) int CHeightfieldGrid_SaveToStream(CHeightfieldGrid *self, void *stream)
{
    const CHeightfieldGridVtable *vtbl = (const CHeightfieldGridVtable *)self->vtbl;
    if (vtbl->WriteHeader(self, stream) == 0)
        return 0;
    return vtbl->WriteData(self, stream) != 0 ? 1 : 0;
}
RE_REPLACE_SIG(0x00495620, CHeightfieldGrid_SaveToStream, "heightfield", "568bf1578b");

// 0x00495650: thiscall(stream), RET 4. Same shape: ReadHeader slot +0x20 (0049565b),
// ReadData slot +0x28 (0049566c), NEG/SBB/NEG (0049566f-74). Same first-5 bytes as
// 0x00495620 (56 8b f1 57 8b); check_hooks compares per-VA.
__attribute__((thiscall)) int CHeightfieldGrid_LoadFromStream(CHeightfieldGrid *self, void *stream)
{
    const CHeightfieldGridVtable *vtbl = (const CHeightfieldGridVtable *)self->vtbl;
    if (vtbl->ReadHeader(self, stream) == 0)
        return 0;
    return vtbl->ReadData(self, stream) != 0 ? 1 : 0;
}
RE_REPLACE_SIG(0x00495650, CHeightfieldGrid_LoadFromStream, "heightfield", "568bf1578b");

// 0x00495770: thiscall(const Vec3f *pt, int32 *outGx, int32 *outGz), RET 0xc.
// 1 iff pt is inside the X/Z bounds and AT/BELOW the surface height at the cell.
// Bound tests are exactly the x87 flag pattern of the sibling 0x00497620 (same first
// 5 bytes 53 56 57 8b 7c): pt<min (C0 incl. NaN) -> 0; NOT(pt<=max) (TEST AH,0x41,
// NaN passes through) -> 0; same on Z. Cell = ftol(ceil(double((fl(pt - min) - off)
// * invCell - HF_kCellBias))) with the FLOAT pt (004957b7 FLD [EDI]); gx is RELOADED
// from *outGx after the *outGz store (0049580d MOV EAX,[EBX]). Final test FCOMP
// pt->y (00495817): TEST AH,0x1 -> h < pt.y OR h NaN returns 0; h == pt.y -> 1.
__attribute__((thiscall)) int CHeightfieldGrid_IsPointBelowSurface(
    CHeightfieldGrid *self, const Vec3f *pt, int32_t *outGx, int32_t *outGz)
{
    if (x87_c0((ld)pt->x, (ld)self->minX))               // 0049577b FCOMP [+0x08]
        return 0;
    if (!x87_c0c3((ld)pt->x, (ld)self->maxX))            // 0049578b FCOMP [+0x14]; JZ -> 0
        return 0;
    if (x87_c0((ld)pt->z, (ld)self->minZ))               // 0049579c [+0x10]
        return 0;
    if (!x87_c0c3((ld)pt->z, (ld)self->maxZ))            // 004957ad [+0x1c]
        return 0;
    *outGx = x87_ftol(CRT_ceil((double)(((ld)pt->x - (ld)self->minX - (ld)self->offX)
                                        * (ld)self->invCellSize - (ld)HF_kCellBias)));
    const int gz = x87_ftol(CRT_ceil((double)(((ld)pt->z - (ld)self->minZ - (ld)self->offZ)
                                              * (ld)self->invCellSize - (ld)HF_kCellBias)));
    *outGz = gz;
    const int gx = *outGx;                               // reload 0049580d
    const ld h = HF_VGetHeight(self)(self, gx, gz);      // CALL [EDX+0x10], ECX = this
    if (x87_c0(h, (ld)pt->y))                            // h < pt->y or NaN -> 0
        return 0;
    return 1;
}
RE_REPLACE_SIG(0x00495770, CHeightfieldGrid_IsPointBelowSurface, "heightfield", "5356578b7c");

// 0x00497ef0: thiscall(), RET. Ray iterator reset: current cell = start cell, step = 0,
// Bresenham error = minor - major/2 (signed /2, CDQ;SUB;SAR).
__attribute__((thiscall)) void HF_RayIterReset(CHeightfieldRayIter *self)
{
    int dx = self->dx;
    int dz = self->dz;
    self->curX = self->startX;
    self->curZ = self->startZ;
    self->step = 0;
    self->err = HF_RayInitErr(dx, dz);
}
RE_REPLACE_SIG(0x00497ef0, HF_RayIterReset, "heightfield", "8b018b5104");

// ---- I90 chunk 2 (M078_reply): grid <-> world coordinate helpers ----
// 0x0048e9e0 CHeightfieldGrid_GridXToWorldX: thiscall(ECX=this) + int gridX at
// [ESP+4], RET 0x4 (c20400 at 0048e9ed). Body read IN FULL THIS session (fnctx:
// size 16, 0 callees; callers 0x0048e810 INSIDE 0x0048e610, 0x00495e88 and
// 0x00497e47 in UNDEFINED ranges). asm: db442404 FILD [ESP+4] / d84928 FMUL
// [ECX+0x28] cellSize / d84108 FADD [ECX+0x8] minX / d84120 FADD [ECX+0x20]
// offX / RET - the 80-bit sum is left UNROUNDED in ST0 and the caller rounds,
// so the C return type is `ld` (long double); the reply's `float` would round
// one level too early for callers that keep the register (0x0048e810 uses it in
// an x87 chain). heightfield.h field names: cellSize +0x28, minX +0x08,
// offX +0x20 (all confirmed by the asm displacements THIS session).
ld __attribute__((thiscall)) CHeightfieldGrid_GridXToWorldX(CHeightfieldGrid *self, int32_t gridX)
{
    return (ld)gridX * self->cellSize + self->minX + self->offX; // 0048e9e0-e9ed
}
RE_REPLACE_SIG(0x0048e9e0, CHeightfieldGrid_GridXToWorldX, "heightfield", "db442404d8"); // db 44 24 04 d8

// 0x0048e9f0 CHeightfieldGrid_GridZToWorldZ: thiscall + int gridZ [ESP+4], RET 0x4
// (c20400 at 0048e9fd). Body read IN FULL THIS session (fnctx: size 16, 0 callees;
// callers 0x0048e7c6/0x0048e82d INSIDE 0x0048e610, 0x00495a8b, 0x00495ea5,
// 0x00497b85 + more). asm identical to e9e0 except the FADD displacements: FMUL
// [ECX+0x28] cellSize / FADD [ECX+0x10] minZ / FADD [ECX+0x24] offZ, unrounded
// ST0 again. The reply's sigs for e9e0/e9f0 are the same long byte string - both
// functions really start with db 44 24 04 d8, so BOTH 5-byte sigs are identical
// (checker compares the bytes at each address separately).
ld __attribute__((thiscall)) CHeightfieldGrid_GridZToWorldZ(CHeightfieldGrid *self, int32_t gridZ)
{
    return (ld)gridZ * self->cellSize + self->minZ + self->offZ; // 0048e9f0-e9fd
}
RE_REPLACE_SIG(0x0048e9f0, CHeightfieldGrid_GridZToWorldZ, "heightfield", "db442404d8"); // db 44 24 04 d8

// 0x0048ea00 CHeightfieldGrid_GetGridPointWorldPos: thiscall + gridX [E+4],
// gridZ [E+8], Vec3f *outPos [E+0xc], RET 0xc (c20c00 at 0048ea3f). Body read
// IN FULL THIS session (fnctx: size 66; callers 0x0048e869 INSIDE 0x0048e610,
// 0x00495ecb, 0x00497e80). asm: ESI=this (0048ea05); out.x = FSTP of
// FILD gridX * [ESI+0x28] cellSize + [ESI+0x20] offX + [ESI+0x8] minX
// (FADD order offX THEN minX - different from e9e0's minX-then-offX, both kept
// per-function); then PUSH gridZ/gridX and CALL dword [vtbl+0x10] with
// ECX=this (0048ea1c-25) = the HF_GetHeightFn slot, height result 80-bit in
// ST0 -> FSTP float to out.y (0048ea2e, FXCH moves the fresh FILD [ESP+0x10]
// gridZ underneath first); out.z = FSTP of gridZ * cellSize + [ESI+0x24] offZ
// + [ESI+0x10] minZ (0048ea31-3a, z-fields read AFTER the virtual call).
// The reply matches the asm; out.y keeps the single float round of the slot's
// UNROUNDED return.
void __attribute__((thiscall)) CHeightfieldGrid_GetGridPointWorldPos(CHeightfieldGrid *self, int32_t gridX, int32_t gridZ, Vec3f *outPos)
{
    outPos->x = (float)((ld)gridX * self->cellSize + self->offX + self->minX); // 0048ea00-21
    ld h = HF_VGetHeight(self)(self, gridX, gridZ);                            // CALL [EDX+0x10] 0048ea17-25
    outPos->y = (float)h;                                                      // FSTP 0048ea2e
    outPos->z = (float)((ld)gridZ * self->cellSize + self->offZ + self->minZ); // 0048ea28-3a
}
RE_REPLACE_SIG(0x0048ea00, CHeightfieldGrid_GetGridPointWorldPos, "heightfield", "db44240456"); // db 44 24 04 56 (reply's sig already 5 bytes)

// ============================================================================
// 128-fix-13c (session 329): standalone-only bodies for the unresolved vtable
// slots in fptr_0053cdf8/0053ce28/0053ce58 (CHeightfieldGrid base/top/bottom,
// see HF_VTBL_* above) and fptr_0053ccc8/0053cd78/0053cda0. Wired by name in
// Strat_ApplyExtraVtableFixups (src/core/standalone_init.cpp). Asm read THIS
// session with tools/scripts/asm.py; labels/ABIs below are from that dump.
// ============================================================================
#ifdef STRAT_STANDALONE

// 0x00495440 CHeightfieldGrid (base) GetHeight, vtable +0x10: thiscall(ECX = grid,
// gx [E+4], gz [E+8]) RET 8 (c20800 00495454). EAX = width; IMUL [E+8]; ADD [E+4];
// FLD [heights + EAX*4]; RET - flat array index gz*width+gx, unrounded 80-bit ST0.
extern "C" ld __attribute__((thiscall)) HF_BaseGetHeight_00495440(
    CHeightfieldGrid *self, int32_t gx, int32_t gz)
{
    return (ld)self->heights[gz * self->width + gx]; // 00495440-454
}

// 0x004970d0 top/bottom ClearHeights, vtable +0x04 (shared by CTopHeightfieldGrid
// 0x0053ce28 and CBottomHeightfieldGrid 0x0053ce58): thiscall(ECX = grid) RET (c3
// 0049710f). isPacked==0 -> EDI = heights, byte-count depth*width*4 (IMUL;SHL 2);
// else EDI = packed, count depth*width. STOSD count/4 then STOSB count&3 -> exactly
// depth*width elements zeroed (dwords of heights, bytes of packed). Then
// [EDX+0x18] maxY = [EDX+0x0c] minY = 0 (00497106-09).
extern "C" void __attribute__((thiscall)) HF_ClearHeights_004970d0(
    CHeightfieldGrid *self)
{
    uint32_t count = (uint32_t)self->depth * (uint32_t)self->width; // 004970d9/0e1/0ef IMUL
    if (!self->isPacked)
        memset(self->heights, 0, count * 4u); // 004970e5 + SHL 2, STOSD/STOSB 004970fd-04
    else
        memset(self->packed, 0, count);       // 004970f3, STOSD/STOSB
    self->minY = 0.0f;                        // 00497109 MOV [EDX+0x0c],ESI(0)
    self->maxY = 0.0f;                        // 00497106 MOV [EDX+0x18],ESI(0)
}

// 0x00497290 top/bottom GetHeight, vtable +0x10 (shared): thiscall(ECX, gx [E+4],
// gz [E+8]) RET 8 (004972ab and 004972d4). Unpacked: identical to 0x00495440.
// Packed: AL = packed[gx + gz*width] (MOV AL zero-extends -> FILD of that dword),
// then FMUL packScale, FADD minY, all 80-bit, no FSTP (return unrounded).
extern "C" ld __attribute__((thiscall)) HF_TopBottomGetHeight_00497290(
    CHeightfieldGrid *self, int32_t gx, int32_t gz)
{
    if (!self->isPacked)
        return (ld)self->heights[gz * self->width + gx]; // 00497297-2a8
    int32_t b = (int32_t)self->packed[gz * self->width + gx]; // 004972ae-2c2
    return (ld)b * (ld)self->packScale + (ld)self->minY;       // 004972ca-2d1
}

// 0x00495700 base OffsetNonZeroHeights, vtable +0x0c: thiscall(ECX, float delta
// [E+4]) RET 4. Flat array only: for i in 0..depth*width-1 (JLE guard 0049570d),
// skip iff heights[i] == 0.0f (FCOMP [0x0053cde0] = HF_kZero; TEST AH,0x40 = EQ-or-
// NaN); else h = fl(delta)+h rounded once (FLD delta; FADD mem; FSTP 00495722-29),
// then widen minY if h < minY (FCOMP +0xc; TEST AH,0x1), else widen maxY only if
// NOT (h == or NaN) (FCOMP +0x18; TEST AH,0x41 JNZ skip).
extern "C" void __attribute__((thiscall)) HF_BaseOffsetNonZeroHeights_00495700(
    CHeightfieldGrid *self, float delta)
{
    int32_t n = self->depth * self->width;    // 00495702-07
    for (int32_t i = 0; i < n; i++) {         // JLE 0049570d; INC/CMP 00495757
        float *h = &self->heights[i];         // 0049570f reloads [ECX+0x40] each iter
        if (x87_c3(*h, HF_kZero))             // 00495712-20
            continue;
        *h = (float)((ld)delta + (ld)*h);     // 00495722-29 single FSTP round
        if (x87_c0(*h, self->minY))           // 0049572f-3a
            self->minY = *h;                  // 0049573c-3f
        else if (!x87_c0c3(*h, self->maxY))   // 00495744-4f
            self->maxY = *h;                  // 00495751-54
    }
}

// 0x00495680 CHeightfieldGrid (base) ClearHeights, vtable entry 1 at +0x04
// (gen_data slot 0x0053cdfc): thiscall(ECX = grid) plain RET (004956ab). NO
// isPacked branch (unlike the top/bottom 0x004970d0): EDI = heights [+0x40],
// n = depth[+0x3c] IMUL width[+0x38], byte count n<<2 (0049568c-e0);
// STOSD n>>2 (00495698) + STOSB n&3 (0049569f); then maxY[+0x18] =
// minY[+0x0c] = 0 (004956a4-a7, EAX = 0). Full body read THIS session (asm.py).
extern "C" void __attribute__((thiscall)) HF_BaseClearHeights_00495680(
    CHeightfieldGrid *self)
{
    uint32_t n = (uint32_t)self->depth * (uint32_t)self->width; // 00495686-8c
    memset(self->heights, 0, n * 4u);   // STOSD/STOSB over n<<2 bytes
    self->maxY = 0.0f;                  // 004956a4 MOV [EDX+0x18],EAX(0)
    self->minY = 0.0f;                  // 004956a7 MOV [EDX+0x0c],EAX(0)
}

// 0x004956b0 CHeightfieldGrid (base) SetHeight, vtable entry 2 at +0x08
// (gen_data slot 0x0053ce00): thiscall(ECX = grid, gx [E+4], gz [E+8],
// float v [E+0xc]) RET 0xc (c20c00 004956dd and 004956f5). heights[gz*width
// +gx] = v via FLD [E+0xc]; FSTP [heights+EAX*4] (004956bc/004956c5 - one
// round-trip, sNaN QUIETED in the array, as the original loads through ST0).
// Then widen, comparing v: FCOMP maxY[+0x18]; TEST AH,0x41 JNZ 004956e0 ->
// maxY = v only when v > maxY STRICTLY and ordered; else FCOMP minY[+0x0c];
// TEST AH,0x1 JZ 004956f5 -> minY = v iff v < minY OR NaN. The minY/maxY
// stores copy the RAW slot dword (MOV EAX,[ESP+0xc] / MOV EDX,[ESP+0xc]),
// NOT the FPU result - so they keep a signalling NaN bit pattern: mirror
// with dword copies. Full body read THIS session (asm.py 0x004956b0 40).
extern "C" void __attribute__((thiscall)) HF_BaseSetHeight_004956b0(
    CHeightfieldGrid *self, int32_t gx, int32_t gz, float v)
{
    self->heights[gz * self->width + gx] = v; // 004956bc-c5 (FLD+FSTP = quieted)
    uint32_t vb;
    memcpy(&vb, &v, 4);                       // the two stores use raw slot bits
    if (!x87_c0c3(v, self->maxY))             // 004956c8-d4
        memcpy(&self->maxY, &vb, 4);          // 004956d6-da
    else if (x87_c0(v, self->minY))           // 004956e0-ec
        memcpy(&self->minY, &vb, 4);          // 004956ee-f2
}

// 0x00496a80 CHeightfieldGrid (base) WriteData, vtable entry 9 at +0x24
// (gen_data slot 0x0053ce1c; the CHeightfieldGridVtable WriteData field).
// thiscall(ECX = grid, CVirtualFile *stream [E+4]) RET 4. Body 00496a80-
// 00496abf read IN FULL THIS session (asm.py): heights==NULL -> return 1
// (success on missing data, quirk kept); else stream->vtable->Write
// (+0x2c, typed CVirtualFileVtbl) with (heights, 4, depth*width), result
// count -> VFS_NotifyWrite (0x004de2c0, fastcall, REBUILT vfs.cpp:35 ->
// links by name) then return written == depth*width.
extern "C" int32_t __attribute__((thiscall)) HF_BaseWriteData_00496a80(
    CHeightfieldGrid *self, CVirtualFile *stream)
{
    int32_t n = self->depth * self->width;    // 00496a82-86 IMUL
    if (self->heights == NULL)                // 00496a8d-8f JZ success
        return 1;                             // 00496ab7-0abf
    int32_t written = ((CVirtualFileVtbl *)stream->vtable)->Write(
        stream, self->heights, 4, n);         // 00496a95-99 CALL [vtbl+0x2c]
    VFS_NotifyWrite(stream, written);         // 00496aa2-0aa6 (EBX=nWritten)
    return written == n ? 1 : 0;              // 00496aab-0abf
}

// 0x00496ad0 CHeightfieldGrid (base) ReadData, vtable entry 10 at +0x28
// (gen_data slot 0x0053ce20). thiscall(ECX = grid, CVirtualFile *stream
// [E+4]) RET 4. Body 00496ad0-00496b56 read IN FULL THIS session (asm.py):
// n = width*depth; REPLACE [EDI+0x40] heights with a fresh n*4-byte
// crt_malloc (SmartHeap 0x005230f0 - the exact callee at 00496aea) WITHOUT
// freeing the old array (the original leaks it - kept faithful); NULL alloc
// -> 0. stream->vtable->Read(+0x20, typed CVirtualFile Vtbl) into the new
// buffer, VFS_NotifyRead (0x004de290, fastcall, named hook), on got != n:
// crt_free (0x00523220) the new buffer, heights = NULL, return 0; on success
// bump the arena counter [0x005b73e0] += n*4 (heightfield.h:119 note) and
// return 1.
extern "C" int32_t __attribute__((thiscall)) HF_BaseReadData_00496ad0(
    CHeightfieldGrid *self, CVirtualFile *stream)
{
    int32_t n = self->width * self->depth;             // 00496ad7-ada
    self->heights = (float *)crt_malloc((uint32_t)n * 4u); // 00496ae5-eaf2 (old LEAKED)
    if (self->heights == NULL)                         // 00496af5-af7
        return 0;
    int32_t got = ((CVirtualFileVtbl *)stream->vtable)->Read(
        stream, self->heights, 4, n);                  // 00496b05-0b0d CALL [vtbl+0x20]
    VFS_NotifyRead(stream, got);                       // 00496b12-16
    if (got != n) {                                    // 00496b1b-1d
        crt_free(self->heights);                       // 00496b1f-28
        self->heights = NULL;                          // 00496b2b
        return 0;
    }
    RE_GLOBAL(uint32_t, 0x005b73e0u) += (uint32_t)n * 4u; // 00496b40-49 arena bump
    return 1;                                          // 00496b4f
}

// 0x00497370 top/bottom WriteHeader (CTop 0x0053ce28 entry 7 slot 0x0053ce44,
// CBottom 0x0053ce58 entry 7 slot 0x0053ce74): thiscall(ECX = grid,
// CVirtualFile *stream [E+4]) RET 4. Body 00497370-004973dc read IN FULL THIS
// session: call the REBUILT base CHeightfieldGrid_WriteHeaderToStream
// (0x004965f0, world.cpp:21791 - named hook) with the same (this, stream);
// fail -> 0. Then stream->Write(&packScale[+0x60],4,1) + VFS_NotifyWrite,
// require 1; then stream->Write(&isPacked[+0x64],4,1) + NotifyWrite, require
// 1; success returns 1. (The original writes the two dwords into the dead
// [E+4] arg slot as scratch; a local buffer is equivalent - nothing reads the
// slot back and the stream received the copied bits only.)
extern "C" int32_t __attribute__((thiscall)) HF_TopBottomWriteHeader_00497370(
    CHeightfieldGrid *self, CVirtualFile *stream)
{
    int32_t (__attribute__((thiscall)) *baseWriteHeader)(CHeightfieldGrid *, CVirtualFile *) =
        RE_FUNC(int32_t (__attribute__((thiscall)) *)(CHeightfieldGrid *, CVirtualFile *), 0x004965f0); // 0049737a CALL 0x004965f0 (REBUILT world.cpp:21791)
    if (baseWriteHeader(self, stream) == 0)     // 0049737f-81
        return 0;
    uint32_t bitsScale, bitsPacked;
    memcpy(&bitsScale, &self->packScale, 4);    // 00497383 dword at +0x60
    memcpy(&bitsPacked, &self->isPacked, 4);    // 004973aa dword at +0x64
    int32_t n1 = ((CVirtualFileVtbl *)stream->vtable)->Write(
        stream, &bitsScale, 4, 1);              // 0049738c-0997 Write(&slot,4,1)
    VFS_NotifyWrite(stream, n1);                // 0049739a-a0 (BEFORE the CMP)
    if (n1 != 1)                                // 004973a5-a8
        return 0;
    int32_t n2 = ((CVirtualFileVtbl *)stream->vtable)->Write(
        stream, &bitsPacked, 4, 1);             // 004973af-0bdc
    VFS_NotifyWrite(stream, n2);                // 004973c0-c6
    if (n2 != 1)                                // 004973cb-ce
        return 0;
    return 1;                                   // 004973d0-0d5 (EAX = EDI = 1)
}

// 0x004973e0 top/bottom ReadHeader (ce28 entry 8 slot 0x0053ce48, ce58 entry
// 8 slot 0x0053ce78): thiscall(ECX = grid, stream [E+4]) RET 4. Body
// 004973e0-0049743d read IN FULL THIS session: base
// CHeightfieldGrid_ReadHeaderFromStream (0x00496850, REBUILT world.cpp) with
// (this, stream); fail -> 0; stream->Read(&packScale[+0x60],4,1) +
// VFS_NotifyRead, require 1; stream->Read(&isPacked[+0x64],4,1) + NotifyRead
// (the original ADD EBX,0x64 then pushes that address - fields written
// IN-PLACE, mirrored), require 1; return 1.
extern "C" int32_t __attribute__((thiscall)) HF_TopBottomReadHeader_004973e0(
    CHeightfieldGrid *self, CVirtualFile *stream)
{
    int32_t (__attribute__((thiscall)) *baseReadHeader)(CHeightfieldGrid *, CVirtualFile *) =
        RE_FUNC(int32_t (__attribute__((thiscall)) *)(CHeightfieldGrid *, CVirtualFile *), 0x00496850); // 004973ea CALL 0x00496850 (REBUILT world.cpp:21793+)
    if (baseReadHeader(self, stream) == 0)      // 004973ef-f1
        return 0;
    int32_t n1 = ((CVirtualFileVtbl *)stream->vtable)->Read(
        stream, &self->packScale, 4, 1);        // 004973f5-0403 LEA ECX,[EBX+0x60]
    VFS_NotifyRead(stream, n1);                 // 00497402-08
    if (n1 != 1)                                // 0049740d-10
        return 0;
    int32_t n2 = ((CVirtualFileVtbl *)stream->vtable)->Read(
        stream, &self->isPacked, 4, 1);         // 00497412-0421 ADD EBX,0x64
    VFS_NotifyRead(stream, n2);                 // 00497420-26
    if (n2 != 1)                                // 0049742b-2e
        return 0;
    return 1;                                   // 00497430-35
}

// 0x00497440 top/bottom WriteData (ce28 entry 9 slot 0x0053ce4c, ce58 entry
// 9 slot 0x0053ce7c): thiscall(ECX = grid, stream [E+4]) RET 4. Body
// 00497440-004974b7 read IN FULL THIS session: n = width*depth both arms;
// isPacked==0 arm = the base 0x00496a80 exactly (heights[+0x40], elem size
// 4, NULL -> return 1); isPacked!=0 arm uses packed[+0x5c] with elem size 1
// (PUSH 0x1 at 0049748e), NULL -> return 1. Write + VFS_NotifyWrite (before
// the CMP, with the returned count) then written == n ? 1 : 0.
extern "C" int32_t __attribute__((thiscall)) HF_TopBottomWriteData_00497440(
    CHeightfieldGrid *self, CVirtualFile *stream)
{
    int32_t n = self->width * self->depth;      // 00497445/4d or 0049747e
    void *buf = self->isPacked ? (void *)self->packed : (void *)self->heights;
    uint32_t elem = self->isPacked ? 1u : 4u;   // PUSH 0x1 / PUSH 0x4
    if (buf == NULL)                            // 00497454-56 / 00497485-87
        return 1;                               // 004974af-b7 (quirk kept)
    int32_t written = ((CVirtualFileVtbl *)stream->vtable)->Write(
        stream, buf, elem, n);                  // 0049745c-67 / 0049748d-98
    VFS_NotifyWrite(stream, written);           // 00497469-6d / 0049749a-9e
    return written == n ? 1 : 0;                // 00497472-7b / 004974a3-ac
}

// 0x004974c0 top/bottom ReadData (ce28 entry 10 slot 0x0053ce50, ce58 entry
// 10 slot 0x0053ce80): thiscall(ECX = grid, stream [E+4]) RET 4. Body
// 004974c0-004975b9 read IN FULL THIS session (decomp/strat_all.asm sed
// 197005-197095). Unpacked arm = the base 0x00496ad0: crt_malloc(n*4) into
// heights WITHOUT freeing the old (leak kept); NULL -> 0; Read(buf,4,n) +
// VFS_NotifyRead; short read -> crt_free + heights=NULL + 0; success ->
// [0x005b73e0] += n*4 and 1. Packed arm identical with malloc(n) into
// packed[+0x5c], Read size 1 and the counter bumped by n (bytes).
extern "C" int32_t __attribute__((thiscall)) HF_TopBottomReadData_004974c0(
    CHeightfieldGrid *self, CVirtualFile *stream)
{
    int32_t n = self->width * self->depth;      // 004974ca-d1 / 0049754c
    if (!self->isPacked) {
        float *nb = (float *)crt_malloc((uint32_t)n * 4u); // 004974dc-e9
        self->heights = nb;                     // old array LEAKED (no free)
        if (nb == NULL)                         // 004974ec-4f4
            return 0;
        int32_t got = ((CVirtualFileVtbl *)stream->vtable)->Read(
            stream, nb, 4, n);                  // 004974fc-0f07
        VFS_NotifyRead(stream, got);            // 00497509-0d
        if (got != n) {                         // 00497512-14
            crt_free(nb);                       // 00497516-1f
            self->heights = NULL;               // 00497524
            return 0;
        }
        RE_GLOBAL(uint32_t, 0x005b73e0u) += (uint32_t)n * 4u; // 0049752f-3a
        return 1;                               // 0049753f
    }
    uint8_t *pb = (uint8_t *)crt_malloc((uint32_t)n); // 00497550-559 (n bytes)
    self->packed = pb;                          // old LEAKED
    if (pb == NULL)                             // 0049755c-565
        return 0;
    int32_t got = ((CVirtualFileVtbl *)stream->vtable)->Read(
        stream, pb, 1, n);                      // 0049756c-07774
    VFS_NotifyRead(stream, got);                // 00497579-7d
    if (got != n) {                             // 00497582-84
        crt_free(pb);                           // 00497586-8f
        self->packed = NULL;                    // 00497592
        return 0;
    }
    RE_GLOBAL(uint32_t, 0x005b73e0u) += (uint32_t)n; // 004975a3-aa (bytes=n)
    return 1;                                   // 004975b2
}

// ---------------------------------------------------------------------------
// 0x00495840 - heightfield vtable slot +0x18 of the BASE grid (gen_data slot
// 0x0053ce10, fptr_0053cdf8 entry 6) and of the TOP grid (slot 0x0053ce40,
// fptr_0053ce28 entry 6); the BOTTOM grid has 0x00497700 there. The call form
// is documented at world.cpp:16830 (0048e64d: PUSH outHit / PUSH p2 / PUSH p1,
// CALL [vtbl+0x18], "callee RET 0xc = pops 3").
// thiscall(ECX = grid, p1 [E+4], p2 [E+8], outHit [E+0xc]) RET 0xc (c2 0c 00 at
// 0049593f, 00495a5b, 0x00495d93, 0x00495e76, 0x00495f16, 0x00495f25).
// Body 0x00495840..0x00495f2f read IN FULL THIS session (decomp/strat_all.asm
// lines 194181..194824, five numeric sed slices). The FXCH-dense distance block
// 0x00495a90..0x00495af6 and both t[] slab blocks were replayed symbolically
// with scratch/tmp.py (trace printed THIS session) - hand traces of FXCH chains
// are not trustworthy (memory: x87-fxch-chains-need-symbolic-replay).
// Frame slots (base = ESP after SUB ESP,0x9c + the four PUSHes EBX/EBP/ESI/EDI;
// arg1 = [base+0xb0], arg2 = [base+0xb4], arg3 = [base+0xb8]):
//   base+0x50 / +0x5c  the two clipped endpoints (c1 follows p1, c2 follows p2)
//   base+0x14 / +0x10  cell1x / cell1z, later overwritten by the ray iterator
//   base+0x20          cell2z, then the "swapped" flag (same-cell path) / prevZ
//   base+0x34/38/3c    current cell grid-point world position (x, height, z)
//   base+0x44/48/4c    the neighbour grid-point (or the cellPos copy)
//   base+0x24..0x30    t[0..3] (same-cell path) / a Vec3f exit-point scratch
//                      (trace path) - the d1x/d1z spills of the distance block
//                      use +0x24/+0x2c and are dead before the t[] stores
//   base+0x18 fl(dz) -> dyPerCell;  base+0x1c fl(dx) -> curY;  base+0x40 gx
//   base+0x68/+0x70    fl(d2x)/fl(d2z) spills;  base+0x74 the 0x38-byte iterator
// p1 and p2 are MUTATED in place by the two three-dword swaps (0x00495b03-37 and
// 0x00495d41-68; raw MOV pairs, mirrored with memcpy - sNaN safe).
// ---------------------------------------------------------------------------

// The 9x9 region-pair clip-function table at 0x00558a50 (data.c:8183), the same
// table the rebuilt Draw2D_ClippedLine8Bit dispatches through (world.cpp:4041).
// ABI at THIS call site: ECX = the grid's own box (LEA ECX,[ESI+0x44] 0049587d,
// still live at both call sites), four stack args (p_low, p_high, out_low,
// out_high), and the HANDLER pops them: the table entry at index 12 (0x00498440,
// dumped THIS session) ends in ADD ESP,0xc / RET 0x10 at 004984cf-0x004984dc,
// and the caller here has no ADD ESP after CALL EBX (0049592f) while its return
// path 00495935-3f balances to base -> so the C type is __thiscall(box, ...).
// globals.h's g_LineClipFuncTable_558a50 macro is typed with world.cpp's LOCAL
// LineClipFn (fastcall, 6 args, caller pops) - not visible in this TU and not
// this ABI - hence the local table pointer below.
typedef int32_t (__attribute__((thiscall)) *HF_ClipPairFn)(
    const float *box, Vec3f *p1, Vec3f *p2, Vec3f *out1, Vec3f *out2);
#define HF_CLIP_TABLE_558a50 ((const HF_ClipPairFn *)(uintptr_t)0x00558a50)

// The three-x87-test cell conversion of 0049596c-0x00495a12:
//   FSUB minC; FSUB offC; FMUL invCellSize; FSUB <dword -0.5f at 0x0053cdf0>
//   (Ghidra read_memory 0x0053cdc0 THIS session: bf000000 = -0.5f, rdata.c:2173),
//   FSTP qword; CALL 0x00528e70 = crt_floor (crt_compat.h:114 "124f asm shows
//   the body is floor" - the heightfield.h CRT_ceil name is a misnomer);
//   ADD ESP,8; CALL 0x005283d0 = MSVC __ftol (x87.h:40 x87_ftol: truncate CW,
//   FISTP qword, low dword).
static inline int32_t HF_RaycastCell(const CHeightfieldGrid *g, float coord,
                                     float minC, float offC)
{
    const ld v = (((ld)coord - (ld)minC) - (ld)offC) * (ld)g->invCellSize + (ld)0.5;
    return x87_ftol((double)crt_floor((double)v));
}

// Region outcode of one endpoint against unk_44 = {minX, minZ, maxX, maxZ}
// (00495878-0x0049590b): x above maxX -> 2, else x above minX -> 1; z above
// maxZ -> +6, else z above minZ -> +3. Every test is FCOMP + FNSTSW +
// TEST AH,0x41, so a region needs STRICTLY greater AND ordered (NaN -> 0).
static inline int32_t HF_RaycastOutcode(const CHeightfieldGrid *g, const Vec3f *p)
{
    int32_t c = 0;
    if (!x87_c0c3((ld)p->x, (ld)g->unk_44[2]))      c = 2;   // 00495878-8e
    else if (!x87_c0c3((ld)p->x, (ld)g->unk_44[0])) c = 1;   // 00495890-9b
    if (!x87_c0c3((ld)p->z, (ld)g->unk_44[3]))      c += 6;  // 004958a0-ad
    else if (!x87_c0c3((ld)p->z, (ld)g->unk_44[1])) c += 3;  // 004958b2-bf
    return c;
}

// Along-face step sign of the switch arms (00495c66-87 and 00495ca1-0x00495ce1):
// +1 iff cross is STRICTLY greater than unk_30 and ordered, else -1 iff cross is
// less than unk_34 OR NaN, else 0. Same rule as world.cpp's HF_CrossStepSign
// (21570), which is static to that TU.
static inline int32_t HF_RaycastStepSign(const CHeightfieldGrid *g, ld cross)
{
    if (!x87_c0c3(cross, (ld)g->unk_30)) return 1;
    if (x87_c0(cross, (ld)g->unk_34)) return -1;
    return 0;
}

// Three-dword in-place swap of two points, as the MOV chains 00495b03-37 and
// 00495d41-68 do them (never float assignment: a stored sNaN must survive).
static inline void HF_RaycastSwapPoints(Vec3f *a, Vec3f *b)
{
    uint32_t s0, s1, s2;
    memcpy(&s0, &a->x, 4); memcpy(&s1, &a->y, 4); memcpy(&s2, &a->z, 4);
    memcpy(&a->x, &b->x, 4); memcpy(&a->y, &b->y, 4); memcpy(&a->z, &b->z, 4);
    memcpy(&b->x, &s0, 4); memcpy(&b->y, &s1, 4); memcpy(&b->z, &s2, 4);
}

// Callees (all RE_REPLACE'd in world.cpp, so RE_FUNC binds to them by name in
// the standalone build; src/core/rebuilt_callees.h lists every one):
#define HF_RayIterInit RE_FUNC(void (__attribute__((thiscall)) *)( \
        CHeightfieldRayIter *, int32_t, int32_t, int32_t, int32_t), 0x00495f50)
#define HF_RayIterNext RE_FUNC(int32_t (__attribute__((thiscall)) *)( \
        CHeightfieldRayIter *, int32_t *, int32_t *), 0x00496000)
#define HF_ClampedGridPos RE_FUNC(void (__attribute__((thiscall)) *)( \
        CHeightfieldGrid *, int32_t, int32_t, Vec3f *), 0x004960b0)
#define HF_SegHitPlane RE_FUNC(int32_t (__attribute__((stdcall)) *)( \
        const Vec3f *, const Vec3f *, float, Vec3f *), 0x00496120)
#define HF_CellExitPoint RE_FUNC(void (__attribute__((thiscall)) *)( \
        CHeightfieldGrid *, Vec3f *, Vec3f *, int32_t, int32_t, Vec3f *, Vec3f *), 0x004961d0)

extern "C" int32_t __attribute__((thiscall)) HF_RaycastSegmentToSurface_00495840(
    CHeightfieldGrid *self, Vec3f *p1, Vec3f *p2, Vec3f *outHit)
{
    // 1) 0049585a-72: both endpoints STRICTLY above maxY (and ordered) -> no hit.
    if (!x87_c0c3((ld)p1->y, (ld)self->maxY) &&
        !x87_c0c3((ld)p2->y, (ld)self->maxY))
        return 0;                                       // JZ 0x00495f19

    // 2) 00495878-0x00495966: outcodes + the 9x9 clip-table dispatch. The entry
    // is table[9*min + max]; a NULL entry (every diagonal index 10*code is NULL
    // per the read of 0x00558a50 THIS session - INCLUDING both endpoints inside
    // the box) returns 0, and so does a handler that returns 0. The mirrored
    // branch passes (p2, p1, out2, out1), exactly like world.cpp:4048.
    const int32_t code1 = HF_RaycastOutcode(self, p1);
    const int32_t code2 = HF_RaycastOutcode(self, p2);
    Vec3f c1, c2;                                       // base+0x50 / base+0x5c
    {
        const HF_ClipPairFn fn = HF_CLIP_TABLE_558a50[
            (code1 < code2) ? code1 * 9 + code2 : code2 * 9 + code1];
        if (!fn) return 0;                              // 0049591b-1d / 0x0049594e-50
        const int32_t ok = (code1 < code2)
            ? fn(self->unk_44, p1, p2, &c1, &c2)        // 00495923-2f
            : fn(self->unk_44, p2, p1, &c2, &c1);       // 00495956-62
        if (ok == 0) return 0;                          // 00495931-3f / 0x00495964-66
    }

    // 3) 0049596c-0x00495a12: the four cell indices of the clipped endpoints.
    const int32_t cell1x = HF_RaycastCell(self, c1.x, self->minX, self->offX); // +0x14
    const int32_t cell1z = HF_RaycastCell(self, c1.z, self->minZ, self->offZ); // +0x10
    const int32_t cell2x = HF_RaycastCell(self, c2.x, self->minX, self->offX); // EBX
    const int32_t cell2z = HF_RaycastCell(self, c2.z, self->minZ, self->offZ); // +0x20

    if (cell1x == cell2x && cell1z == cell2z) {
        // --- same cell (00495a2a-0x00495d84).
        // 00495a30: the FIRST virtual GetHeight; the comparisons use its
        // unrounded 80-bit return, not a float slot. Both clipped ys strictly
        // above the cell height -> the segment passes over it -> 0 (00495a4f).
        const ld h0 = HF_VGetHeight(self)(self, cell1x, cell1z);
        if (!x87_c0c3((ld)c2.y, h0) && !x87_c0c3((ld)c1.y, h0))
            return 0;

        // cellPos base+0x34/38/3c. The SECOND GetHeight (00495a81) is a separate
        // virtual call and is mirrored; worldX/worldZ are the 0x0048e9e0-style
        // chains with ONE round at the FSTP (00495a7d / 0x00495ab0).
        Vec3f pos;
        pos.x = (float)((ld)cell1x * self->cellSize + self->offX + self->minX);
        pos.y = (float)HF_VGetHeight(self)(self, cell1x, cell1z);
        pos.z = (float)CHeightfieldGrid_GridZToWorldZ(self, cell1z);

        // 00495a90-0x00495b08 (symbolic replay THIS session): the two squared
        // horizontal distances, each term 80-bit * its own float spill; when
        // dist1 < dist2 OR unordered (FCOMPP, TEST AH,1) the endpoints are swapped
        // in place and the flag slot base+0x20 = 1 (else 0 at 0x00495f28).
        const ld d1x = (ld)p1->x - pos.x, d2x = (ld)p2->x - pos.x;
        const ld d1z = (ld)p1->z - pos.z, d2z = (ld)p2->z - pos.z;
        const float d1xf = (float)d1x;                  // FST base+0x24 00495ac2
        const float d1zf = (float)d1z;                  // FST base+0x2c 00495ac8
        const float d2xf = (float)d2x;                  // FST base+0x68 00495ace
        const float d2zf = (float)d2z;                  // FST base+0x70 0x00495ad4
        const ld dist1 = d1x * (ld)d1xf + d1z * (ld)d1zf;
        const ld dist2 = d2x * (ld)d2xf + d2z * (ld)d2zf;
        int32_t swapped = 0;
        if (x87_c0(dist1, dist2)) {                     // LT or NaN -> swap
            swapped = 1;                                // 00495b08
            HF_RaycastSwapPoints(p1, p2);               // 00495b03-37
        }

        // 00495b3a-0x00495be5: the four slab parameters of the cell box. The
        // FCOMP 0 test runs on the 80-bit difference (dx == 0 OR NaN -> t = 1).
        const ld dx80 = (ld)p2->x - (ld)p1->x;
        const float dxF = (float)dx80;                  // FST base+0x1c 00495b3f
        const ld dz80 = (ld)p2->z - (ld)p1->z;
        const float dzF = (float)dz80;                  // FST base+0x18 00495b96
        float t[4];
        if (x87_c3(dx80, (ld)0.0)) {                    // 00495b43-58
            t[0] = 1.0f; t[1] = 1.0f;
        } else {
            t[0] = (float)(((ld)pos.x + self->unk_30 - (ld)p1->x) / (ld)dxF); // 00495b62-88
            t[1] = (float)(((ld)pos.x - self->unk_30 - (ld)p1->x) / (ld)dxF); // 0x00495b8c
        }
        if (x87_c3(dz80, (ld)0.0)) {                    // 00495b9a-0x00495bb7
            t[2] = 1.0f; t[3] = 1.0f;
        } else {
            t[2] = (float)(((ld)pos.z + self->unk_30 - (ld)p1->z) / (ld)dzF); // 00495bb9-0x00495be1
            t[3] = (float)(((ld)pos.z - self->unk_30 - (ld)p1->z) / (ld)dzF); // 0x00495be5
        }

        // 00495be9-0x00495c30: pick the exit parameter. Rule (flag-exact, the same
        // one world.cpp:21607 fixed for the sibling 0x004961d0): a best that is
        // NOT strictly positive is replaced unconditionally; otherwise the
        // candidate must be < 0 OR NaN AND strictly greater than the best.
        int32_t best = 0;                               // EBX (EDX = best*4)
        for (int32_t i = 1; i < 4; i++) {
            if (!x87_c0c3((ld)t[best], (ld)0.0))
                best = i;                               // 00495c23
            else if (x87_c0((ld)t[i], (ld)0.0) &&
                     !x87_c0c3((ld)t[i], (ld)t[best]))
                best = i;
        }

        // 00495c35-0x00495ce1: the crossed face gives the main step, the crossing
        // coordinate of the other axis (00495c5c-76 / 0x00495c96-0x00495ce1) its
        // sign. JMP [EBX*4 + 0x00495f38]; EBX < 4 always, so the default arm
        // (0x00495ce3, loading base+0x40 as both steps) is unreachable here too -
        // left out, as in the sibling 0x004961d0 (world.cpp:21617).
        int32_t stepX, stepZ;
        switch (best) {
        case 0:
            stepX = 1;                                  // 00495c4a MOV ECX,1
            stepZ = HF_RaycastStepSign(self,
                     (ld)t[0] * (ld)dzF + (ld)p1->z - (ld)pos.z);  // 00495c42-49
            break;
        case 1:
            stepX = -1;                                 // 00495c59 OR ECX,-1
            stepZ = HF_RaycastStepSign(self,
                     (ld)t[1] * (ld)dzF + (ld)p1->z - (ld)pos.z);  // 00495c51-55
            break;
        case 2:
            stepZ = 1;                                  // 00495c91 MOV EDX,1
            stepX = HF_RaycastStepSign(self,
                     (ld)t[2] * (ld)dxF + (ld)p1->x - (ld)pos.x);  // 00495c89-8d
            break;
        default:                                        // case 3 (00495cac-0x00495cb4)
            stepZ = -1;                                 // 00495cb4 OR EDX,-1
            stepX = HF_RaycastStepSign(self,
                     (ld)t[3] * (ld)dxF + (ld)p1->x - (ld)pos.x);
            break;
        }

        // 00495ceb-0x00495d68: the neighbour cell of the crossed face. Not
        // swapped: the clamped neighbour point goes to base+0x44 (0x004960b0).
        // Swapped: cellPos is first COPIED into base+0x44 (0x00495d0f-23, dword
        // MOVs), then 0x004960b0 writes the clamped neighbour OVER cellPos, and
        // finally p1/p2 are swapped back (00495d41-68).
        Vec3f nb;
        if (!swapped) {
            HF_ClampedGridPos(self, cell1x + stepX, cell1z + stepZ, &nb); // 00495cf3-0x00495d08
        } else {
            uint32_t s0, s1, s2;
            memcpy(&s0, &pos.x, 4); memcpy(&s1, &pos.y, 4); memcpy(&s2, &pos.z, 4);
            memcpy(&nb.x, &s0, 4); memcpy(&nb.y, &s1, 4); memcpy(&nb.z, &s2, 4);
            HF_ClampedGridPos(self, cell1x + stepX, cell1z + stepZ, &pos); // 00495d27-3c
            HF_RaycastSwapPoints(p1, p2);               // 00495d41-68
        }
        // 00495d6b-84: intersect the horizontal plane at the clipped p2->y with
        // the segment nb -> pos; the hit goes to the caller's outHit. The call's
        // return value IS this function's return (00495d89-93).
        return HF_SegHitPlane(&nb, &pos, c2.y, outHit);
    }

    // --- different cells (0x00495d96-0x00495f16): walk the grid and compare the
    // per-cell interpolated y against that cell's height.
    float curY = c1.y;                                  // base+0x1c (00495d9e)
    const int32_t dCellsX = cell2x - cell1x;
    const int32_t dCellsZ = cell2z - cell1z;
    // CDQ/XOR/SUB absolute value + 1 (00495da2-b7 and 0x00495db8-0x00495dc5).
    const int32_t nX = ((dCellsX ^ (dCellsX >> 31)) - (dCellsX >> 31)) + 1; // +0x18
    const int32_t nZ = ((dCellsZ ^ (dCellsZ >> 31)) - (dCellsZ >> 31)) + 1; // +0x40
    // 00495dc6-dcc: the divisor is the MAJOR axis count (JLE takes the z term
    // when nX <= nZ); dy is divided in 80-bit with one round at the FSTP.
    const int32_t major = (nX <= nZ) ? nZ : nX;
    const float dyPerCell = (float)(((ld)c2.y - (ld)c1.y) / (ld)major);
    CHeightfieldRayIter it;                             // base+0x74, 0x38 bytes:
                                                        // the CVisRayIter of
                                                        // scenevis.h:212, fully
                                                        // written by Init below
    HF_RayIterInit(&it, cell1x, cell1z, cell2x, cell2z);// 00495df1
    int32_t gx = cell1x, gz = cell1z;                   // base+0x14 / base+0x10
    int32_t prevX = cell1x, prevZ = cell1z;             // EBP 00495dfa / base+0x20
    while (HF_RayIterNext(&it, &gx, &gz) != 0) {        // 00495e10-17 / 0x00495e63-6a
        const ld h = HF_VGetHeight(self)(self, gx, gz); // 00495e2b
        if (x87_c0c3((ld)curY, h)) {                    // curY <= h or NaN: stop
            // 00495e79-0x00495eb2: this cell's grid point (x, height, z) with a
            // THIRD GetHeight; world x/z come from the rebuilt 0x0048e9e0 /
            // 0x0048e9f0 helpers (one round each, FSTP into base+0x44/+0x4c).
            Vec3f pos;
            pos.x = (float)CHeightfieldGrid_GridXToWorldX(self, gx);
            pos.y = (float)HF_VGetHeight(self)(self, gx, gz);
            pos.z = (float)CHeightfieldGrid_GridZToWorldZ(self, gz);
            Vec3f aux;
            if (prevX == gx || prevZ == gz) {           // 00495eb6-0x00495ec0
                // not a corner step: this cell's exit point (0x00495ee9 ->
                // 0x004961d0, which also mutates p1/p2 and may rewrite pos).
                HF_CellExitPoint(self, p1, p2, gx, gz, &pos, &aux);
            } else {
                // corner step: the PREVIOUS cell's grid point (00495ec2-0x00495ecb).
                CHeightfieldGrid_GetGridPointWorldPos(self, prevX, prevZ, &aux);
            }
            // 00495eee-0x00495f07: plane at curY over aux -> pos, hit to outHit.
            return HF_SegHitPlane(&aux, &pos, curY, outHit);
        }
        curY = (float)((ld)dyPerCell + (ld)curY);       // 00495e3d-57 (FSTP +0x1c)
        prevX = gx;                                     // 00495e49
        prevZ = gz;                                     // 00495e5f
    }
    return 0;                                           // 00495e6c-76 / 0x00495f19
}

// ---------------------------------------------------------------------------
// 0x00497700 - heightfield vtable slot +0x18 of the BOTTOM grid (gen_data slot
// 0x0053ce70, fptr_0053ce58 entry 6; the base/top grids use 0x00495840).
// thiscall(ECX = grid, arg1 [E+4] -> EBX = p1, arg2 [E+8] -> EBP = p2,
// arg3 [E+0xc] = outHit (used at 00497a40 MOV EDI,[ESP+0x9c])) RET 0xc
// (c2 0c 00 at 0049781d and at the common exit).
// Body 0x00497700..0x00497eef read THIS session in numeric sed slices of
// decomp/strat_all.asm (LAB at line 197208; next FUN marker HF_RayIterReset 0x00497ef0 at
// line 197898). The common exit 0x00497ed5 read with Ghidra read_memory THIS
// session: POP EDI / POP ESI / POP EBP / XOR EAX,EAX / POP EBX / ADD ESP,0x80 /
// RET 0xc -> every "Jcc 0x00497ed5" below is `return 0`.
// Frame map (F = ESP after SUB ESP,0x80 + the PUSH EBX/EBP/ESI/EDI; args at
// F+0x94/0x98/0x9c):
//   F+0x10 cellA_x  F+0x14 cellB_x  F+0x18 cellB_z  F+0x1c c1.y dword copy
//   F+0x28..0x33 c1 (clip OUT of p1)   F+0x34..0x3f c2 (clip OUT of p2)
// Differences from the base/top body: an extra minY gate (BOTH endpoints below
// minY OR NaN -> 0, TEST AH,1 = C0 only), validation of the clipped endpoints
// against the grid's own minX/maxX/minZ/maxZ, cell-bias constant qword
// 0x0053cde8 = -0.5 (read_memory THIS session; the base variant used dword
// 0x0053cdf0 = -0.5f - same value), and a pre-pass comparing BOTH endpoints
// against virtual GetHeight at cell A only (both calls PUSH EDI/EBX).
// ---------------------------------------------------------------------------
extern "C" int32_t __attribute__((thiscall)) HF_RaycastSegmentToSurface_00497700(
    CHeightfieldGrid *self, Vec3f *p1, Vec3f *p2, Vec3f *outHit)
{
    // 1) 00497710-32: both endpoints STRICTLY above maxY and ordered -> 0.
    if (!x87_c0c3((ld)p1->y, (ld)self->maxY) &&
        !x87_c0c3((ld)p2->y, (ld)self->maxY))
        return 0;                                       // JZ 0x00497ed5

    // 2) 00497738-50 (bottom grid only): (p1.y < minY OR NaN) AND
    // (p2.y < minY OR NaN) -> 0.
    if (x87_c0((ld)p1->y, (ld)self->minY) &&
        x87_c0((ld)p2->y, (ld)self->minY))
        return 0;                                       // JNZ 0x00497ed5

    // 3) 00497756-0x00497844: outcodes (identical rule to HF_RaycastOutcode;
    // asm uses EDI/EDX inline) + the 9x9 clip-table dispatch at 0x00558a50,
    // table[9*min + max], handler = __thiscall(box = [ESI+0x44], p1, p2,
    // &out1, &out2) popping its 4 args (no caller-side ADD ESP at 0049780f /
    // 0x00497842). NULL entry or handler result 0 -> 0. The branch passes
    // (p2, p1, &c2, &c1) when code1 >= code2 (00497834-40), exactly like the
    // base/top body.
    const int32_t code1 = HF_RaycastOutcode(self, p1);
    const int32_t code2 = HF_RaycastOutcode(self, p2);
    Vec3f c1, c2;                                       // F+0x28 / F+0x34
    {
        const HF_ClipPairFn fn = HF_CLIP_TABLE_558a50[
            (code1 < code2) ? code1 * 9 + code2 : code2 * 9 + code1];
        if (!fn) return 0;                              // 004977f9-0x004977fb / 0x0049782c-2e
        const int32_t ok = (code1 < code2)
            ? fn(self->unk_44, p1, p2, &c1, &c2)        // 00497801-0d
            : fn(self->unk_44, p2, p1, &c2, &c1);       // 00497834-40
        if (ok == 0) return 0;                          // 0049780f-1d / 0x00497842-44
    }

    // 4) 0049784a-0x00497892 and 0x004978e4-0x0049792e (bottom grid only):
    // every clipped endpoint must lie in [minX,maxX] x [minZ,maxZ] ORDERED:
    // C0-only tests reject below-min or NaN, AH,0x41 JZ tests reject strictly
    // above max. (c1.z tested before the c1 cell conversion, c2 only after it;
    // the conversions are pure, so the mirror keeps the asm order anyway.)
    if (x87_c0((ld)c1.x, (ld)self->minX) || !x87_c0c3((ld)c1.x, (ld)self->maxX))
        return 0;                                       // 0049784a-68
    if (x87_c0((ld)c1.z, (ld)self->minZ) || !x87_c0c3((ld)c1.z, (ld)self->maxZ))
        return 0;                                       // 0049786e-8c

    // 5) 00497892-0x0049798d: the four cell indices (same conversion as the
    // base variant; EBX = cellA_x, EDI = cellA_z in registers, cellB in
    // F+0x14/F+0x18).
    const int32_t cellA_x = HF_RaycastCell(self, c1.x, self->minX, self->offX); // EBX, F+0x10
    const int32_t cellA_z = HF_RaycastCell(self, c1.z, self->minZ, self->offZ); // EDI
    if (x87_c0((ld)c2.x, (ld)self->minX) || !x87_c0c3((ld)c2.x, (ld)self->maxX))
        return 0;                                       // 004978e4-0x00497904
    if (x87_c0((ld)c2.z, (ld)self->minZ) || !x87_c0c3((ld)c2.z, (ld)self->maxZ))
        return 0;                                       // 0049790a-28
    const int32_t cellB_x = HF_RaycastCell(self, c2.x, self->minX, self->offX); // F+0x14
    const int32_t cellB_z = HF_RaycastCell(self, c2.z, self->minZ, self->offZ); // F+0x18

    // 6) 0049797e-0x004979e8: the two maxY-gated virtual GetHeight calls. BOTH
    // push EDI/EBX = cellA_x/cellA_z (0049799a-9e and 0x004979cd-d1) - the
    // cell B indices are NEVER passed; each 80-bit return is compared against
    // the SLOTTED dword c1.y / c2.y (0049798d/0x004979c0 copy the float, the
    // FCOMP reads [ESP+0x1c]). The maxY gate (JZ) skips the CALL itself.
    //   flagA (EBP) = c0c3(h(cellA), c1.y)   flagB (ECX) = c0c3(h(cellA), c2.y)
    int32_t flagA, flagB;
    if (x87_c0c3((ld)c1.y, (ld)self->maxY))             // gate 00497991-96
        flagA = x87_c0c3(HF_VGetHeight(self)(self, cellA_x, cellA_z), (ld)c1.y);
    else
        flagA = 0;                                      // 004979b3 XOR EBP,EBP
    if (x87_c0c3((ld)c2.y, (ld)self->maxY))             // gate 004979c4-c9
        flagB = x87_c0c3(HF_VGetHeight(self)(self, cellA_x, cellA_z), (ld)c2.y);
    else
        flagB = 0;                                      // 004979e6 XOR ECX,ECX

    // 7) 004979e8-0x00497a21: the two-way decision. Reaching 0x00497a27 needs
    // "c1.y <> c2.y ordered" plus one of: flagA and c2.y strictly above maxY;
    // or flagB and c1.y strictly above maxY. Everything else -> 0x00497b44.
    if (flagA) {                                        // JZ 004979fa
        if (!x87_c0c3((ld)c2.y, (ld)self->maxY))        // JZ 0x00497a14 (c2.y > maxY)
            goto PathA14;
        goto TestFlagB;                                 // fall to 004979fa
    }
TestFlagB:
    if (!flagB) goto PathB44;                           // JZ 0x00497b44
    if (x87_c0c3((ld)c1.y, (ld)self->maxY)) goto PathB44;   // JNZ 0x00497b44
PathA14:
    if (x87_c3((ld)c1.y, (ld)c2.y)) goto PathB44;       // 00497a14-21 equal or NaN
    {   // braces keep the later gotos legal (they must not cross these inits)
    // ---- 0x00497a27-0x00497b41: hit against the plane y = maxY. The FXCH chain
    // 00497a27-0x00497a7f was replayed SYMBOLICALLY with scratch/tmp.py THIS
    // session (my first hand trace of it was wrong): t80 = (maxY - c1.y) /
    // (c2.y - c1.y) (00497a27-3e, denominator = c2.y - c1.y, never 0/NaN here -
    // the gate at 00497a14 only admits ORDERED c1.y <> c2.y), then the plane
    // parameter applies as a plain lerp: x80 = (c2.x - c1.x)*t + c1.x,
    // z80 = (c2.z - c1.z)*t + c1.z (00497a47-0x00497a67), each rounded ONCE by
    // the FST (slot F+0x10/F+0x14) and the FSTP into the caller's arg3
    // (00497a40 MOV EDI,[ESP+0x9c] = [E+0xc]; FSTP [EDI] at 00497a7d/0x00497a7f
    // store the SAME rounded bits - both from the 80-bit value, one round).
    // outHit->y is the RAW dword maxY (MOV EAX,[ESI+0x18]; MOV [EDI+4],EAX at
    // 00497a82-85 - a dword copy, not a float store: mirrored with memcpy).
    const ld t80 = ((ld)self->maxY - (ld)c1.y) / ((ld)c2.y - (ld)c1.y);
    const float xHit = (float)(((ld)c2.x - (ld)c1.x) * t80 + (ld)c1.x); // FST F+0x10 / outHit->x
    const float zHit = (float)(((ld)c2.z - (ld)c1.z) * t80 + (ld)c1.z); // FST F+0x14 / outHit->z
    outHit->x = xHit;
    outHit->z = zHit;
    uint32_t ybits;
    memcpy(&ybits, &self->maxY, 4);                     // MOV EAX,[ESI+0x18] raw
    memcpy(&outHit->y, &ybits, 4);                      // 00497a85 (sNaN-safe)
    // The hit point must be inside the grid box ORDERED (C0/NaN and strictly-
    // above tests, 00497a88-0x00497ac8, on the rounded slot values = xHit/zHit),
    // and GetHeight at the hit's cell must not equal maxY and not be NaN
    // (TEST AH,0x40 JNZ at 00497b24-2c). Then return 1 (00497b32-41).
    if (x87_c0((ld)xHit, (ld)self->minX) || !x87_c0c3((ld)xHit, (ld)self->maxX))
        return 0;                                       // 00497a88-0x00497aa4
    if (x87_c0((ld)zHit, (ld)self->minZ) || !x87_c0c3((ld)zHit, (ld)self->maxZ))
        return 0;                                       // 00497aaa-0x00497ac8
    const int32_t hitCX = HF_RaycastCell(self, xHit, self->minX, self->offX);       // EDI 00497ace-0x00497af9
    const int32_t hitCZ = HF_RaycastCell(self, outHit->z, self->minZ, self->offZ);  // 00497af4-0x00497b16 (FLD [EDI+8])
    if (x87_c3(HF_VGetHeight(self)(self, hitCX, hitCZ), (ld)self->maxY))
        return 0;                                       // 00497b1b-2c (== maxY or NaN)
    return 1;                                           // 00497b32-41
    }

PathB44:
    // ---- 0x00497b44: the main path. Different cell pair -> the walk section
    // at 0x00497c84 (CMP EBX,[F+0x14] / CMP EDI,[F+0x18]).
    if (cellA_x != cellB_x || cellA_z != cellB_z)
        goto DiffCell;                                  // 00497b44-52
    if (!flagA && !flagB) return 0;                     // 00497b58-5e (same cell)
    {   // braces keep the forward goto DiffCell legal
    // 0x00497b64-0x00497bac: build the cell-A grid point pos = {worldX,
    // (float)GetHeight, worldZ} at slots E-0x44/E-0x40/E-0x3c = F+0x4c/F+0x50/F+0x54
    // (F = E-0x90 after the prologue): worldX via the FILD/FMUL/FADD chain with ONE
    // FSTP round at 00497b77 ([ESP+0x54], stored while the two GetHeight args are
    // pushed); the height is rounded at 00497b7e ([ESP+0x50], the RET 8 of the vtable
    // call already popped those two pushes); z via
    // the rebuilt 0x0048e9f0 helper (FSTP [ESP+0x54] at 00497b95), aux = the F+0x40 block NEVER initialized
    // before the call (the callee writes it), and the push order at
    // 00497b9d-0x00497bac gives HF_CellExitPoint(self, p1, p2, cellA_x,
    // cellA_z, &pos, &aux) - exactly the sibling's call shape. It mutates
    // p1/p2 in place and may rewrite pos.
    Vec3f pos, aux;
    pos.x = (float)((ld)cellA_x * self->cellSize + self->offX + self->minX); // 00497b64-77
    pos.y = (float)HF_VGetHeight(self)(self, cellA_x, cellA_z);              // 00497b6a-7e
    pos.z = (float)CHeightfieldGrid_GridZToWorldZ(self, cellA_z);            // 00497b82-95
    HF_CellExitPoint(self, p1, p2, cellA_x, cellA_z, &pos, &aux);            // 00497b9d-0x00497bac
    // 0x00497bb1-0x00497bd1: reject iff BOTH pos.y and aux.y are 0 OR NaN
    // (TEST AH,0x40 = C3; first at the rounded hF slot F+0x50 = pos.y AFTER the
    // call may have rewritten it, then aux.y at F+0x44).
    if (x87_c3(pos.y, (ld)0.0f) && x87_c3(aux.y, (ld)0.0f))
        return 0;                                       // 00497bd1 JNZ 0x00497ed5
    // 00497bd7-0x00497c81 (replayed SYMBOLICALLY with scratch/tmp.py THIS
    // session): d80 = pos.y - aux.y (80-bit), dF = (float)d80 (FST F+0x1c at
    // 00497bdf). If d80 == 0 OR NaN (FCOMP 0.0f at 00497be5, TEST AH,0x40,
    // JZ 0x00497c21 NOT taken): outHit receives the THREE aux dwords copied
    // RAW (MOV chain 00497bf9-0x00497c0c: EAX/ECX loads + [EDX+n] stores - a
    // dword copy, not a float roundtrip; mirrored with memcpy) and the
    // function returns 1 (00497c0f-1e). Otherwise k = (c2.y - aux.y)/d80
    // (FDIVRP 00497c33) and outHit = lerp aux -> pos by k, EXCEPT y: the y
    // component is k * dF + aux.y - the ROUNDED slot float re-multiplied in
    // 80-bit (00497c48 FMUL m32 / FADD 00497c5c), not the 80-bit difference
    // again. Quirk kept exactly as the asm has it.
    const ld d80 = (ld)pos.y - (ld)aux.y;
    if (x87_c3(d80, (ld)0.0f)) {
        memcpy(outHit, &aux, sizeof aux);               // 00497bf9-0x00497c0c
        return 1;                                       // 00497c0f-1e
    }
    const ld dF = (float)d80;                           // FST/FSTP roundtrip
    const ld k = ((ld)c2.y - (ld)aux.y) / d80;          // 00497c21-33
    outHit->x = (float)(((ld)pos.x - (ld)aux.x) * k + (ld)aux.x); // 00497c3c-68
    outHit->y = (float)(k * dF + (ld)aux.y);            // 00497c46-48 / 00497c5a-5c
    outHit->z = (float)(((ld)pos.z - (ld)aux.z) * k + (ld)aux.z); // 00497c40-42 / 00497c52-62
    return 1;                                           // 00497c70-0x00497c81
    }

DiffCell:
    // ---- 0x00497c84-0x00497d3b: the walk path (cell A <> cell B). Absolute
    // values via the CDQ/XOR/SUB idiom; the 0x38-byte CHeightfieldRayIter at
    // F+0x58 is field-initialised by hand (00497cd4-0x00497d2c, doubled Bresenham
    // fields dx/dz = 2*|cells| like RayIter_Init 0x00495f50), then the rebuilt
    // HF_RayIterReset 0x00497ef0 (THIS TU, line 286) computes the start error
    // rel+0x28 and loads curX/curZ/step (00497d34). curY accumulator = F+0x10
    // (00497c88-8e copies c1.y over the cellA_x int).
    const int32_t dX = cellB_x - cellA_x;               // EBP 00497c84-8c
    const int32_t dZ = cellB_z - cellA_z;               // F+0x24 00497c9b-a5
    const int32_t absX = (dX ^ (dX >> 31)) - (dX >> 31);// CDQ/XOR/SUB 00497c92-b7
    const int32_t absZ = (dZ ^ (dZ >> 31)) - (dZ >> 31);// 00497c9b-0x00497cb7
    const int32_t nX = absX + 1;                        // F+0x1c (INC ECX 00497cb0)
    const int32_t nZ = absZ + 1;                        // F+0x20 (INC EAX 00497cb7)
    float curY = c1.y;
    // divisor = the MAJOR axis count (00497cb8-cbe: JLE 0x00497cc6 -> FILD nZ
    // when nX <= nZ, else FILD nX); dy in 80-bit with ONE round at the FSTP
    // (00497c95-0x00497d30).
    const int32_t major = (nX <= nZ) ? nZ : nX;
    const float dyPerCell = (float)(((ld)c2.y - (ld)c1.y) / (ld)major);
    CHeightfieldRayIter it;                             // F+0x58
    it.startX = cellA_x;                                // 00497ceb
    it.startZ = cellA_z;                                // 00497cf1
    it.unk_08[0] = cellB_x;                             // 00497cda (walk target x)
    it.unk_08[1] = cellB_z;                             // 00497cd4 (walk target z)
    it.unk_08[2] = dX;                                  // 00497ce4
    it.unk_08[3] = dZ;                                  // 00497d00
    it.dx = 2 * absX;                                   // SHL 1 at 00497cf5-cf7
    it.dz = 2 * absZ;                                   // 00497d08-0x00497d10
    // rel+0x20/+0x24: the SETL/DEC/AND/DEC idiom = (delta < 0) ? -1 : +1.
    it.unk_20[0] = (dX < 0) ? -1 : 1;                   // 00497d0a-0x00497d24
    it.unk_20[1] = (dZ < 0) ? -1 : 1;                   // 00497d17-0x00497d2c
    HF_RayIterReset(&it);                               // 00497d34
    int32_t prevX = cellA_x, prevZ = cellA_z;           // EBP/F+0x18 00497d39-3b
    for (;;) {
        int32_t gx, gz;
        if (it.step == 0) {                             // step flag rel+0x34
            gx = it.curX;                               // F+0x84 (00497d4a-51)
            gz = it.curZ;
            it.step = 1;                                // 00497d58
        } else if (it.dx > it.dz) {                     // x arm (00497d70-72 JLE)
            if (it.curX == it.unk_08[0]) return 0;      // 00497d7f-81 walk done
            gx = it.curX + it.unk_20[0];                // 00497da6-ac
            gz = it.curZ;
            int32_t err = it.err;
            if (err >= 0) { gz += it.unk_20[1]; err -= it.dx; }  // 00497d95-da2
            err += it.dz;                               // 00497dac
            it.curX = gx; it.curZ = gz; it.err = err;   // 00497dae/0xdb5/0xdf8
        } else {                                        // z arm 0x00497db7-0x00497df1
            if (it.curZ == it.unk_08[1]) return 0;      // 00497dc2-c4
            gz = it.curZ + it.unk_20[1];                // 00497de9-ef
            gx = it.curX;
            int32_t err = it.err;
            if (err >= 0) { gx += it.unk_20[0]; err -= it.dz; }  // 00497dd8-de2
            err += it.dx;                               // 00497def
            it.curX = gx; it.curZ = gz; it.err = err;   // 00497de2/df1/df8
        }
        // Body 0x00497dff: GetHeight(gx, gz), the 80-bit return kept on the FPU
        // stack. NOTE (quirk, documented per the "never fix" rule): in the
        // "curY < h OR NaN" continue path the asm pops the COMPARAND but NOT
        // the height (00497e25/00497e2b FSTP only run on the other paths), so
        // the original leaks one x87 register per walked-over cell and would
        // overflow the 8-deep FPU stack after ~8 non-hit cells; the float
        // arithmetic of the accumulate is unaffected by it. The C cannot model
        // an x87 register leak; the values/branches mirror the asm exactly.
        const ld h = HF_VGetHeight(self)(self, gx, gz); // 00497dff-0x00497e09
        if (x87_c0c3((ld)curY, (ld)self->maxY) &&       // gate 00497e10-18
            !x87_c0((ld)curY, h)) {                     // gate 00497e1e-27
            // Hit (curY <= maxY and curY >= h, both ORDERED). Build pos =
            // {worldX(gx), (float)h(gx,gz), worldZ(gz)} at F+0x4c: helpers
            // 0x0048e9e0 / 0x0048e9f0 and a SECOND GetHeight call (00497e4c-
            // 0x00497e59 - the tested h is NOT reused).
            Vec3f pos;
            pos.x = (float)CHeightfieldGrid_GridXToWorldX(self, gx); // 00497e44-4f
            pos.y = (float)HF_VGetHeight(self)(self, gx, gz);        // 00497e4c-59
            pos.z = (float)CHeightfieldGrid_GridZToWorldZ(self, gz); // 00497e5d-65
            Vec3f aux;                                  // F+0x40
            if (prevX == gx || prevZ == gz) {           // corner test 00497e69-73
                HF_CellExitPoint(self, p1, p2, gx, gz, &pos, &aux);  // 00497e87-05
            } else {
                // corner step: the PREVIOUS cell's grid point (0x0048ea00).
                CHeightfieldGrid_GetGridPointWorldPos(self, prevX, prevZ, &aux);
            }
            // Plane at curY over aux -> pos, hit to outHit (00497eaa-0xc3;
            // push order aux, pos, curY, outHit), and the call's value is the
            // function's return (RET 0xc epilogue 00497ec8-0x00497ed2).
            return HF_SegHitPlane(&aux, &pos, curY, outHit);
        }
        // continue: curY += dyPerCell in 80-bit, ONE FSTP round (00497e2d-3b,
        // FADD order = dy + curY), prev = cur (00497e35/0x00497e37), loop.
        curY = (float)((ld)dyPerCell + (ld)curY);
        prevX = gx;
        prevZ = gz;
    }
}
#endif // STRAT_STANDALONE

// ============================================================================
// M142l-3 (session 567): the 25 clip handlers of the 9x9 table at 0x00558a50
// (VAs 0x00497f40..0x00499810 = exactly the 25 non-NULL slots, mapped
// 1:1 by scratch/tmp.py over original/strat.exe THIS session).
// ABI (RE_NOTES 7687 "Clip-handler ABI", re-confirmed against every body):
//   thiscall(box = ECX -> the 4 floats {minX,minZ,maxX,maxZ},
//            p1 [E+4], p2 [E+8], out1 [E+0xc], out2 [E+0x10]) RET 0x10.
// Region code (HF_RaycastOutcode above): code = zx + 3*zz with
//   zx: 0 = x<minX, 1 = inside-x, 2 = x>maxX; zz: 0 = z<minZ, 1 = inside-z,
//   2 = z>maxZ; tests are STRICT-greater-and-ordered (NaN -> inside-low band).
// The dispatch uses table[9*min(code1,code2)+max]; this file's slot map (the
// (a,b) in each name): 00497f40=(0,4) 00498020=(0,5) 00498160=(0,7)
// 004982a0=(0,8) 00498440=(1,3) 00498520=(1,4) 004985a0=(1,5) 00498680=(1,6)
// 004987c0=(1,7) 00498870=(1,8) 004989b0=(2,3) 00498af0=(2,4) 00498bd0=(2,6)
// 00498d70=(2,7) 00498eb0=(3,4) 00498f40=(3,5) 00498ff0=(3,7) 00499110=(3,8)
// 004992b0=(4,4) 00499310=(4,5) 004993d0=(4,6) 00499500=(4,7) 004995c0=(4,8)
// 004996d0=(5,6) 00499810=(5,7).
// x87 store/compare expressions quoted from `python tools/scripts/x87expr.py`.
// ============================================================================

// (4,4) 0x004992b0, 56 B: both endpoints INSIDE -> no clipping, copy both
// points and return 1 (raw dword copies; no float read at all).
int32_t __attribute__((thiscall)) HF_LineClip_44(const float *box, Vec3f *p1, Vec3f *p2, Vec3f *out1, Vec3f *out2)
{
    (void)box;
    memcpy(out1, p1, 12);          // 0x004992b8-0x004992c9
    memcpy(out2, p2, 12);          // 0x004992d0-0x004992e2
    return 1;                      // 0x004992da
}
RE_REPLACE_SIG(0x004992b0, HF_LineClip_44, "heightfield", "8b4424048b");

// (4,5) 0x00499310, 125 B: inside -> right edge (crosses x=maxX only).
// x87expr: slot[E-0x8]=(p2.y-p1.y) FSTP-rounded, slot[E-0x4]=(p2.z-p1.z)
// FSTP-rounded, dx kept 80-bit; out1 = p1 copy (0x0049933b-52, STAYS); the
// FSTP target is OUT2: POP EDI at 0x00499355 lifts ESP to E-0x10, so the
// 0x0049935d MOV ECX,[ESP+0x20] = E+0x10 = out2 (an earlier reading said
// out1 - the RE_SELFTEST discriminated: original out2 == the clip point).
// The FLD at 0x00499356 still uses the box in ECX (reload is AFTER it):
// out2.x = box.maxX (0x00499377), out2.y = (((maxX-p1.x)/dx) * slotE-0x8) +
// p1.y (0x0049937e), out2.z = same with slot E-0x4 (0x00499384).
int32_t __attribute__((thiscall)) HF_LineClip_45(const float *box, Vec3f *p1, Vec3f *p2, Vec3f *out1, Vec3f *out2)
{
    const ld dx = (ld)p2->x - (ld)p1->x;                        // FPU-stack, no round
    const float dxy = (float)((ld)p2->y - (ld)p1->y);           // slot E-0x8 0049933d
    const float dxz = (float)((ld)p2->z - (ld)p1->z);           // slot E-0x4 00499348
    memcpy(out1, p1, 12);                                       // 0x0049933b-52 (stays)
    const ld t = ((ld)box[2] - (ld)p1->x) / dx;                 // FDIVRP chain 0x00499356-67
    out2->x = box[2];                                           // 0x00499377 FSTP [ECX] = out2 (ESP E-0x10!)
    out2->y = (float)(t * (ld)dxy + (ld)p1->y);                 // 0x0049937e
    out2->z = (float)(t * (ld)dxz + (ld)p1->z);                 // 0x00499384
    return 1;                                                   // 0x00499361 RET 0x10
}
RE_REPLACE_SIG(0x00499310, HF_LineClip_45, "heightfield", "83ec0c8b44");

// (4,6) 0x004993d0, 225 B: inside -> far corner region (crosses x=minX and
// z=maxZ; pick the FIRST plane hit). x87expr: slot[E-0xc]=(p2.x-p1.x) and
// slot[E-0x4]=(p2.z-p1.z) FSTP-rounded, dy 80-bit kept on the stack;
// tX=(minX-p1.x)/dx_float and tZ=(maxZ-p1.z)/dz_float in 80-bit, tZ also
// FSTP'd to a float slot and RE-READ rounded; gate 0x0049943b FCOMP tX,tZ +
// TEST AH,1 / JZ: tX < tZ OR unordered -> x-edge branch, else z-edge.
// out1 = copy of p1 (stays). x branch: out2 = {minX, tX*dy80+p1.y, tX*dz+p1.z};
// z branch: out2 = {tZf*dx+p1.x, tZf*dy80+p1.y, maxZ} (store order
// x 0x00499495, z 0x0049949e, y 0x004994a1). The originals stash maxZ into
// arg slot [E+4] and tZ into [E+8] (dead scratch here: pointers live in
// EDX/EAX); modelled with named locals.
int32_t __attribute__((thiscall)) HF_LineClip_46(const float *box, Vec3f *p1, Vec3f *p2, Vec3f *out1, Vec3f *out2)
{
    const float dxs = (float)((ld)p2->x - (ld)p1->x);           // slot E-0xc 004993f5
    const float dzs = (float)((ld)p2->z - (ld)p1->z);           // slot E-0x4 004993ff
    const ld dy = (ld)p2->y - (ld)p1->y;                        // 80-bit, never stored
    memcpy(out1, p1, 12);                                       // 0x00499403-10
    const ld tX = ((ld)box[0] - (ld)p1->x) / (ld)dxs;           // FDIV float slot 0x00499429
    const float tZ = (float)(((ld)box[3] - (ld)p1->z) / (ld)dzs); // FSTP 0x00499437 rounds
    if (!(tX >= (ld)tZ)) {                                      // 0x0049943b-44 C0 = LT-or-NaN
        out2->x = box[0];                                       // 0x00499456 [EAX] = minX
        out2->y = (float)(tX * dy + (ld)p1->y);                 // 0x0049945b
        out2->z = (float)(tX * (ld)dzs + (ld)p1->z);            // 0x00499461
        return 1;                                               // 0x00499464
    }
    out2->x = (float)((ld)tZ * (ld)dxs + (ld)p1->x);            // 0x00499495
    out2->z = box[3];                                           // 0x0049949e (stashed maxZ)
    out2->y = (float)((ld)tZ * dy + (ld)p1->y);                 // 0x004994a1 (dy 80-bit)
    return 1;                                                   // 0x004994a4
}
RE_REPLACE_SIG(0x004993d0, HF_LineClip_46, "heightfield", "83ec0c8b44");

// (4,7) 0x00499500, 127 B: inside -> top band (crosses z=maxZ only).
// x87expr: slot[E-0xc]=(p2.x-p1.x) and slot[E-0x8]=(p2.y-p1.y) FSTP-rounded,
// dz 80-bit; t=(maxZ-p1.z)/dz80; out1 = p1 copy (0x00499535-42, STAYS - the
// POP EDI at 0x00499545 lifts ESP to E-0x10 so the 0x0049954e reload
// ECX,[ESP+0x20] = E+0x10 = OUT2; the RE_SELFTEST shows the clip point in
// the original's out2); out2.x = t*dx+p1.x (0x0049956a), out2.z = maxZ
// (0x00499573), out2.y = t*dy+p1.y (0x00499576).
int32_t __attribute__((thiscall)) HF_LineClip_47(const float *box, Vec3f *p1, Vec3f *p2, Vec3f *out1, Vec3f *out2)
{
    const float dxs = (float)((ld)p2->x - (ld)p1->x);           // slot E-0xc 00499525
    const float dys = (float)((ld)p2->y - (ld)p1->y);           // slot E-0x8 00499531
    const ld dz = (ld)p2->z - (ld)p1->z;                        // 80-bit, never stored
    memcpy(out1, p1, 12);                                       // 0x00499535-42 (stays)
    const ld t = ((ld)box[3] - (ld)p1->z) / dz;                 // FDIVRP chain 0x00499546-58
    out2->x = (float)(t * (ld)dxs + (ld)p1->x);                 // 0x0049956a
    out2->z = box[3];                                           // 0x00499573
    out2->y = (float)(t * (ld)dys + (ld)p1->y);                 // 0x00499576
    return 1;
}
RE_REPLACE_SIG(0x00499500, HF_LineClip_47, "heightfield", "83ec0c8b44");

// (1,3) 0x00498440, 216 B: p1 below the band (z<minZ), p2 left of it
// (x<minX, z inside). First clip at z=minZ (box[1] stashed into the p1 arg
// slot [E+4] at 0x0049844a) -> OUT1 (0x0049848f MOV EAX,[ESP+0x18] = E+0xc;
// x 0x004984a1, z 0x004984b4, y 0x004984b7 - z stored before y). Gates on
// the rounded out1.x: FCOMP box[0] + TEST AH,1 (LT-or-NaN) -> return 0
// (0x004984ba-0x004984c1); then x1 > box[2] -> return 0 (0x004984c3-0x004984cd).
// Second clip at x=minX -> OUT2 (ECX = [ESP+0x1c] at 0x004984e5):
// {minX, t2*dy+p1.y, t2*dz+p1.z}, t2 = (minX-p1.x)/(float)dx RAW 80-bit
// (FDIV 0x004984ee; stores 0x00498502/0x00498509/0x0049850f). return 1
// preloaded at 0x004984e9. x87expr quotes: slot[E-0x4]=(p2.z-p1.z),
// E-0xc=(p2.x-p1.x), E-0x8=(p2.y-p1.y), all FSTP-rounded; the second arm's
// FLD at 0x004984df still reads ECX=box (reload is at 0x004984e5).
int32_t __attribute__((thiscall)) HF_LineClip_13(const float *box, Vec3f *p1, Vec3f *p2, Vec3f *out1, Vec3f *out2)
{
    const float dzs = (float)((ld)p2->z - (ld)p1->z);           // slot E-0x4 0x00498461
    const float dxs = (float)((ld)p2->x - (ld)p1->x);           // slot E-0xc 0x0049847f
    const float dys = (float)((ld)p2->y - (ld)p1->y);           // slot E-0x8 0x0049848b
    const ld t1 = ((ld)box[1] - (ld)p1->z) / (ld)dzs;           // FDIV float slot 0x00498469
    const float x1 = (float)(t1 * (ld)dxs + (ld)p1->x);         // 0x004984a1 (FLD [EAX] 0x004984a3 feeds gates)
    out1->x = x1;
    out1->z = box[1];                                           // 0x004984b4 (minZ stash)
    out1->y = (float)(t1 * (ld)dys + (ld)p1->y);                // 0x004984b7
    if (!(x1 >= box[0])) return 0;                              // 0x004984ba-0x004984c1 (C0: LT-or-NaN)
    if (x1 > box[2]) return 0;                                  // 0x004984c3-0x004984cb (C0|C3: GT falls to ret 0)
    const ld t2 = ((ld)box[0] - (ld)p1->x) / (ld)dxs;           // FDIV float slot 0x004984ee
    out2->x = box[0];                                           // 0x00498502 (minX through the stack)
    out2->y = (float)(t2 * (ld)dys + (ld)p1->y);                // 0x00498509
    out2->z = (float)(t2 * (ld)dzs + (ld)p1->z);                // 0x0049850f
    return 1;
}
RE_REPLACE_SIG(0x00498440, HF_LineClip_13, "heightfield", "83ec0c8b41");

// (1,4) 0x00498520, 125 B: p1 below the band (z<minZ), p2 fully INSIDE
// (regions 1 and 4). No gates: EAX=1 preloaded at 0x0049854f. ECX = p2 from
// 0x00498526 (box pointer consumed at 0x00498523: box[1]=minZ stashed into
// [E+4] at 0x0049852e); EDX = p1; ESI = p2 (0x00498548, after PUSH ESI/EDI).
// dz and dx stay 80-bit (FDIVP at 0x00498545, FMUL ST,ST(2) at 0x0049855e);
// only dy is FSTP-rounded to slot E-0x8 (0x00498562). out2 = RAW 12-byte
// copy of p2 (0x00498585-0x00498592, dword MOVs). out1 = clip at z=minZ
// (MOV ECX,[ESP+0x20] = E+0xc after the two pushes = out1): x 0x00498578,
// z = minZ 0x0049857f, y 0x00498582.
int32_t __attribute__((thiscall)) HF_LineClip_14(const float *box, Vec3f *p1, Vec3f *p2, Vec3f *out1, Vec3f *out2)
{
    const ld dz = (ld)p2->z - (ld)p1->z;                        // stack only (0x00498532-3e)
    const ld t = ((ld)box[1] - (ld)p1->z) / dz;                 // FDIVP 0x00498545, raw
    const ld dx = (ld)p2->x - (ld)p1->x;                        // stack (0x00498554)
    const float dys = (float)((ld)p2->y - (ld)p1->y);           // FSTP slot E-0x8 0x00498562
    memcpy(out2, p2, 12);                                       // 0x00498585-92 (ESI = p2)
    out1->x = (float)(t * dx + (ld)p1->x);                      // 0x00498578
    out1->z = box[1];                                           // 0x0049857f (minZ stash)
    out1->y = (float)(t * (ld)dys + (ld)p1->y);                 // 0x00498582
    return 1;
}
RE_REPLACE_SIG(0x00498520, HF_LineClip_14, "heightfield", "83ec0c8b41");

// (1,5) 0x004985a0, 217 B: same first arm as (1,3) - clip at z=minZ into
// OUT1 (MOV EAX,[ESP+0x18] 0x004985ef; x 0x00498601, z 0x00498614,
// y 0x00498617) - and the same two gates on out1.x (0x0049861a-0x0049862d:
// LT-or-NaN vs box[0] -> 0; x1 > box[2] -> 0). Second clip at x=maxX ->
// OUT2 (ECX = [ESP+0x1c] at 0x00498646): {maxX, t2*dy+p1.y, t2*dz+p1.z},
// t2 = (maxX-p1.x)/(float)dx raw (FDIV 0x0049864f; stores 0x00498663 /
// 0x0049866a / 0x00498670). return 1 preloaded at 0x0049864a.
int32_t __attribute__((thiscall)) HF_LineClip_15(const float *box, Vec3f *p1, Vec3f *p2, Vec3f *out1, Vec3f *out2)
{
    const float dzs = (float)((ld)p2->z - (ld)p1->z);           // slot E-0x4 0x004985c1
    const float dxs = (float)((ld)p2->x - (ld)p1->x);           // slot E-0xc 0x004985df
    const float dys = (float)((ld)p2->y - (ld)p1->y);           // slot E-0x8 0x004985eb
    const ld t1 = ((ld)box[1] - (ld)p1->z) / (ld)dzs;           // FDIV float slot 0x004985c9
    const float x1 = (float)(t1 * (ld)dxs + (ld)p1->x);         // 0x00498601 (FLD [EAX] 0x00498603)
    out1->x = x1;
    out1->z = box[1];                                           // 0x00498614 (minZ stash)
    out1->y = (float)(t1 * (ld)dys + (ld)p1->y);                // 0x00498617
    if (!(x1 >= box[0])) return 0;                              // 0x0049861a-0x00498621
    if (x1 > box[2]) return 0;                                  // 0x00498623-0x0049862b
    const ld t2 = ((ld)box[2] - (ld)p1->x) / (ld)dxs;           // FDIV float slot 0x0049864f
    out2->x = box[2];                                           // 0x00498663 (maxX through the stack)
    out2->y = (float)(t2 * (ld)dys + (ld)p1->y);                // 0x0049866a
    out2->z = (float)(t2 * (ld)dzs + (ld)p1->z);                // 0x00498670
    return 1;
}
RE_REPLACE_SIG(0x004985a0, HF_LineClip_15, "heightfield", "83ec0c8b41");

// (2,7) 0x00498d70, 314 B (listing gap in decomp/strat_all.asm;
// disassembled with tools/mingw32/bin/objdump.exe over original/strat.exe,
// x87 replayed with scratch/tmp.py -> tools/scripts/x87expr.py).
// p1 = region 2 (x>maxX, z<minZ), p2 = region 7 (x inside, z>maxZ).
// First clip at z=maxZ (box[3] stash at 0x00498d7a) -> OUT2 (MOV EAX,
// [ESP+0x1c] = E+0x10 at 0x00498dbf; x 0x00498dd1, z = maxZ 0x00498de4,
// y 0x00498de7; dz/dx/dy all FSTP-rounded slots E-0x4/E-0xc/E-0x8, t1 raw).
// Gates on rounded out2.x: LT-or-NaN vs box[0] -> return 0 (0x00498dea-0x00498df1);
// x1 > box[2] -> return 0 (0x00498df3-0x00498dfd). Then (0x00498e0f, box
// still in ECX, box[1]=minZ stashed over the p2 arg slot [E+8] at 0x00498e19):
// tX = (maxX-p1.x)/(float)dx raw, tZf = (float)((minZ-p1.z)/(float)dz)
// (FSTP 0x00498e34). Gate 0x00498e38-0x00498e41 TEST AH,41 (LT-or-EQ-or-NaN)
// -> else-arm; fall-through (tX > tZf) -> x-arm: out1 = {maxX, tX*dy+p1.y,
// tX*dz+p1.z} (MOV EAX,[ESP+0x18] 0x00498e43; stores 0x00498e55/e5a/e60).
// z-arm (0x00498e6e, re-dumped byte-exact): out1.x = tZf*dx+p1.x (0x00498e90),
// out1.z = (float)minZ from the stash reload at 0x00498e86 (FXCH chain, FSTP
// [EAX+8] 0x00498e99), out1.y = tZf*dy+p1.y (0x00498e9c) - same clip shape
// as the other z-plane arms, no component crossing (an earlier byte reading
// that claimed one was wrong; the z-arm bytes above are the record).
// return 1 both arms.
int32_t __attribute__((thiscall)) HF_LineClip_27(const float *box, Vec3f *p1, Vec3f *p2, Vec3f *out1, Vec3f *out2)
{
    const float dzs = (float)((ld)p2->z - (ld)p1->z);           // slot E-0x4 0x00498d91
    const float dxs = (float)((ld)p2->x - (ld)p1->x);           // slot E-0xc 0x00498daf
    const float dys = (float)((ld)p2->y - (ld)p1->y);           // slot E-0x8 0x00498dbb
    const ld t1 = ((ld)box[3] - (ld)p1->z) / (ld)dzs;           // FDIV float slot 0x00498d99
    const float x1 = (float)(t1 * (ld)dxs + (ld)p1->x);         // 0x00498dd1 (FLD [EAX] 0x00498dd3)
    out2->x = x1;
    out2->z = box[3];                                           // 0x00498de4 (maxZ stash)
    out2->y = (float)(t1 * (ld)dys + (ld)p1->y);                // 0x00498de7
    if (!(x1 >= box[0])) return 0;                              // 0x00498dea-0x00498df1
    if (x1 > box[2]) return 0;                                  // 0x00498df3-0x00498dfd
    const ld tX = ((ld)box[2] - (ld)p1->x) / (ld)dxs;           // FDIV 0x00498e26, raw
    const float tZf = (float)(((ld)box[1] - (ld)p1->z) / (ld)dzs); // FSTP 0x00498e34
    if (tX > (ld)tZf) {                                         // 0x00498e38-0x00498e41
        out1->x = box[2];                                       // 0x00498e55
        out1->y = (float)(tX * (ld)dys + (ld)p1->y);            // 0x00498e5a
        out1->z = (float)(tX * (ld)dzs + (ld)p1->z);            // 0x00498e60
    } else {
        out1->x = (float)((ld)tZf * (ld)dxs + (ld)p1->x);       // 0x00498e90
        out1->z = box[1];                                       // 0x00498e99 (the minZ stash at [E+8], loaded 0x00498e86; re-checked against the objdump of 0x00498e6e-0x00498ea7 this session - no p1.z term, the line below the body had it wrong)
        out1->y = (float)((ld)tZf * (ld)dys + (ld)p1->y);       // 0x00498e9c
    }
    return 1;
}
RE_REPLACE_SIG(0x00498d70, HF_LineClip_27, "heightfield", "83ec0c8b41");

// (1,6) 0x00498680, 313 B: first arm exactly like (1,3)/(1,5) (z=minZ clip
// into OUT1 at 0x004986cf MOV EAX,[ESP+0x18] + the same two gates). Second
// clip (0x0049871f): tX = (minX-p1.x)/(float)dx raw, tZf = (float)((maxZ-
// p1.z)/(float)dz) (FSTP [ESP+0x10] 0x00498743; maxZ stashed over arg slot
// [E+8] at 0x00498728). Gate 0x00498747-0x00498750 FCOMP tX,tZf + TEST AH,1
// + JE -> z-arm (taken when C0==0, tX>=tZf ordered); fall-through = tX<tZf
// OR NaN -> x-arm: out2 = {minX (0x00498764), tX*dy+p1.y (0x00498769),
// tX*dz+p1.z (0x0049876f)}; z-arm (0x0049877d): out2 = {tZf*dx+p1.x
// (0x0049879f), tZf*dy+p1.y (0x004987ab), maxZ (0x004987a8)}. All four
// multipliers use the FSTP-rounded dx/dy/dz slots (E-0xc/E-0x8/E-0x4).
int32_t __attribute__((thiscall)) HF_LineClip_16(const float *box, Vec3f *p1, Vec3f *p2, Vec3f *out1, Vec3f *out2)
{
    const float dzs = (float)((ld)p2->z - (ld)p1->z);           // slot E-0x4 0x004986a1
    const float dxs = (float)((ld)p2->x - (ld)p1->x);           // slot E-0xc 0x004986bf
    const float dys = (float)((ld)p2->y - (ld)p1->y);           // slot E-0x8 0x004986cb
    const ld t1 = ((ld)box[1] - (ld)p1->z) / (ld)dzs;           // FDIV float slot 0x004986a9
    const float x1 = (float)(t1 * (ld)dxs + (ld)p1->x);         // 0x004986e1 (FLD [EAX] 0x004986e3)
    out1->x = x1;
    out1->z = box[1];                                           // 0x004986f4 (minZ stash)
    out1->y = (float)(t1 * (ld)dys + (ld)p1->y);                // 0x004986f7
    if (!(x1 >= box[0])) return 0;                              // 0x004986fa-0x00498701
    if (x1 > box[2]) return 0;                                  // 0x00498703-0x0049870b
    const ld tX = ((ld)box[0] - (ld)p1->x) / (ld)dxs;           // FDIV 0x00498735, raw
    const float tZf = (float)(((ld)box[3] - (ld)p1->z) / (ld)dzs); // FSTP 0x00498743
    if (!(tX >= (ld)tZf)) {                                     // 0x00498747-0x00498750 (fall: C0 = LT-or-NaN)
        out2->x = box[0];                                       // 0x00498764
        out2->y = (float)(tX * (ld)dys + (ld)p1->y);             // 0x00498769
        out2->z = (float)(tX * (ld)dzs + (ld)p1->z);             // 0x0049876f
    } else {                                                    // 0x0049877d
        out2->x = (float)((ld)tZf * (ld)dxs + (ld)p1->x);        // 0x0049879f
        out2->z = box[3];                                       // 0x004987a8 (maxZ, FXCH chain)
        out2->y = (float)((ld)tZf * (ld)dys + (ld)p1->y);        // 0x004987ab
    }
    return 1;
}
RE_REPLACE_SIG(0x00498680, HF_LineClip_16, "heightfield", "83ec0c8b41");

// (1,7) 0x004987c0, 166 B: p1 z<minZ (x inside), p2 z>maxZ (x inside) - the
// whole line crosses only the two z planes; NO gates (MOV EAX,1 at 0x004987d3
// never overwritten). Frame SUB ESP,0x10 + PUSH ESI. dz and dx... note this
// body keeps dz RAW 80-bit (never stored): t1 = (minZ-p1.z)/dz_raw via FDIV
// ST,ST(2) 0x004987e9. dx (0x004987ff slot E-0xc) and dy (0x0049880f slot
// E-0x8) ARE float slots. t1 is FST-rounded into the dead p1 arg slot [E+4]
// (0x004987f4 FST [ESP+0x18], esp = E-0x14) and RE-LOADED for the y product
// (0x00498809): out1.x uses t1 RAW, out1.y uses t1 ROUNDED. out1 (ESI =
// [ESP+0x20] = E+0xc at 0x00498813): x 0x00498825, z = minZ 0x0049882c
// (local slot E-0x10), y 0x0049882f. Second: t2 = (maxZ-p1.z)/dz_raw
// (FDIVRP 0x0049883f), out2 (ECX = [ESP+0x24] = E+0x10 at 0x0049883a):
// x 0x00498851, z = maxZ 0x0049885a, y 0x0049885d.
int32_t __attribute__((thiscall)) HF_LineClip_17(const float *box, Vec3f *p1, Vec3f *p2, Vec3f *out1, Vec3f *out2)
{
    const ld dz = (ld)p2->z - (ld)p1->z;                        // 80-bit, never stored (0x004987d8-7db)
    const float dxs = (float)((ld)p2->x - (ld)p1->x);           // slot E-0xc 0x004987ff
    const float dys = (float)((ld)p2->y - (ld)p1->y);           // slot E-0x8 0x0049880f
    const ld t1 = ((ld)box[1] - (ld)p1->z) / dz;                // FDIV st,st(2) 0x004987e9 (raw/raw)
    const float t1f = (float)t1;                                // FST [E+4] 0x004987f4, reload 0x00498809
    out1->x = (float)(t1 * (ld)dxs + (ld)p1->x);                // 0x00498825 (t1 RAW)
    out1->z = box[1];                                           // 0x0049882c (local slot E-0x10)
    out1->y = (float)(t1f * (ld)dys + (ld)p1->y);               // 0x0049882f (t1 ROUNDED)
    const ld t2 = ((ld)box[3] - (ld)p1->z) / dz;                // FDIVRP 0x0049883f (raw/raw)
    out2->x = (float)(t2 * (ld)dxs + (ld)p1->x);                // 0x00498851
    out2->z = box[3];                                           // 0x0049885a
    out2->y = (float)(t2 * (ld)dys + (ld)p1->y);                // 0x0049885d
    return 1;
}
RE_REPLACE_SIG(0x004987c0, HF_LineClip_17, "heightfield", "83ec108b54");

// (1,8) 0x00498870, 314 B: (1,6) with the second clip on x=maxX instead of
// x=minX: first arm z=minZ into OUT1 (MOV EAX,[ESP+0x18] 0x004988bf) + same
// gates (0x004988ea-0x004988fb); 0x0049890f FLD box[2], maxZ stashed at
// [ESP+0x14] (E-0xc); tX = (maxX-p1.x)/(float)dx raw (FDIV 0x00498926),
// tZf = (float)((maxZ-p1.z)/(float)dz) (FSTP 0x00498934); gate 0x00498938
// FCOMP + TEST AH,1 + JZ -> z-arm when tX >= tZf (ordered); fall (LT or
// NaN) -> x-arm 0x00498943: out2 = {maxX (0x00498955), tX*dy+p1.y
// (0x0049895a), tX*dz+p1.z (0x00498960)}; z-arm 0x0049896e: out2 = {tZf*dx
// +p1.x (0x00498990), maxZ (0x00498999, FXCH chain), tZf*dy+p1.y
// (0x0049899c)}. Slots E-0x4 (dz), E-0xc (dx), E-0x8 (dy) FSTP-rounded.
int32_t __attribute__((thiscall)) HF_LineClip_18(const float *box, Vec3f *p1, Vec3f *p2, Vec3f *out1, Vec3f *out2)
{
    const float dzs = (float)((ld)p2->z - (ld)p1->z);           // slot E-0x4 0x00498891
    const float dxs = (float)((ld)p2->x - (ld)p1->x);           // slot E-0xc 0x004988af
    const float dys = (float)((ld)p2->y - (ld)p1->y);           // slot E-0x8 0x004988bb
    const ld t1 = ((ld)box[1] - (ld)p1->z) / (ld)dzs;           // FDIV float slot 0x00498899
    const float x1 = (float)(t1 * (ld)dxs + (ld)p1->x);         // 0x004988d1 (FLD [EAX] 0x004988d3)
    out1->x = x1;
    out1->z = box[1];                                           // 0x004988e4 (minZ stash)
    out1->y = (float)(t1 * (ld)dys + (ld)p1->y);                // 0x004988e7
    if (!(x1 >= box[0])) return 0;                              // 0x004988ea-0x004988f1
    if (x1 > box[2]) return 0;                                  // 0x004988f3-0x004988fb
    const ld tX = ((ld)box[2] - (ld)p1->x) / (ld)dxs;           // FDIV 0x00498926, raw
    const float tZf = (float)(((ld)box[3] - (ld)p1->z) / (ld)dzs); // FSTP 0x00498934
    if (!(tX >= (ld)tZf)) {                                     // 0x00498938-0x00498941 (fall: C0)
        out2->x = box[2];                                       // 0x00498955
        out2->y = (float)(tX * (ld)dys + (ld)p1->y);             // 0x0049895a
        out2->z = (float)(tX * (ld)dzs + (ld)p1->z);             // 0x00498960
    } else {                                                    // 0x0049896e
        out2->x = (float)((ld)tZf * (ld)dxs + (ld)p1->x);        // 0x00498990
        out2->z = box[3];                                       // 0x00498999 (maxZ, FXCH chain)
        out2->y = (float)((ld)tZf * (ld)dys + (ld)p1->y);        // 0x0049899c
    }
    return 1;
}
RE_REPLACE_SIG(0x00498870, HF_LineClip_18, "heightfield", "83ec0c8b41");

// (4,8) 0x004995c0, 226 B: p1 INSIDE, p2 = region 8 (x>maxX, z>maxZ) - one
// corner cut; no x-validation. Frame SUB ESP,0xc + PUSH ESI + PUSH EDI
// (esp = E-0x14; E-0xc and E-0x4 locals; stashes go into the DEAD p1/p2 arg
// slots: box[3]=maxZ over [E+4] at 0x0049960d ([ESP+0x18]), tZf over [E+8] at
// 0x00499628 ([ESP+0x1c]) - p1 lives in EDX, p2 in EAX). EDI = out1
// ([ESP+0x20] 0x004995e9), out2 via [ESP+0x24] (0x00499637 / 0x00499674).
// dx is the FSTP float slot E-0xc (0x004995e5 [ESP+0x8]) and dz the slot
// E-0x4 (0x004995ef [ESP+0x10]); dy stays RAW 80-bit ON THE STACK for the
// whole body (never stored; the products 0x0049963d FMUL ST3 and 0x00499679
// FMUL ST2 read it). out1 = RAW dword copy of p1 (0x004995f3-0x00499600).
// tX = (maxX-p1.x)/(float)dx raw (FDIV [ESP+0x8] 0x0049961a), tZf =
// (float)((maxZ-p1.z)/(float)dz) (FDIV [ESP+0x10] 0x00499620, FSTP 0x00499628).
// Gate 0x0049962c FCOMP + TEST AH,1 + JZ -> z-arm when tX >= tZf (ordered);
// fall (LT or NaN) -> x-arm 0x00499637: out2 = {maxX (0x00499647), tX*dyRAW
// +p1.y (0x0049964c), tX*dz+p1.z (0x00499652)}. z-arm 0x00499664: out2.x =
// tZf*dx+p1.x (0x00499686), out2.z = (float)maxZ - the 0x00499679 POP EDI
// lifts ESP to E-0x10, so the 0x0049967f FLD [ESP+0x14] = [E+4] reads the
// maxZ STASH (a first reading mistook it for the p1 pointer as real4; the
// RE_SELFTEST case 0 discriminated: original out2.z = box[3] = -41.0f),
// and 0x00499692 FSTP [EAX+4] out2.y = tZf*dyRAW+p1.y (0x0049968d FXCH
// puts maxZ under it). return 1 both arms (0x00499655 / 0x00499695).
int32_t __attribute__((thiscall)) HF_LineClip_48(const float *box, Vec3f *p1, Vec3f *p2, Vec3f *out1, Vec3f *out2)
{
    const float dxs = (float)((ld)p2->x - (ld)p1->x);           // slot E-0xc 0x004995e5
    const float dzs = (float)((ld)p2->z - (ld)p1->z);           // slot E-0x4 0x004995ef
    const ld dy = (ld)p2->y - (ld)p1->y;                        // 80-bit kept on the stack (0x004995db)
    memcpy(out1, p1, 12);                                       // 0x004995f3-0x00499600 (EDI = out1)
    const ld tX = ((ld)box[2] - (ld)p1->x) / (ld)dxs;           // FDIV float slot 0x0049961a
    const float tZf = (float)(((ld)box[3] - (ld)p1->z) / (ld)dzs); // FSTP [E+8] 0x00499628
    if (!(tX >= (ld)tZf)) {                                     // 0x0049962c-0x00499635 (fall: C0)
        out2->x = box[2];                                       // 0x00499647
        out2->y = (float)(tX * dy + (ld)p1->y);                  // 0x0049964c (dy RAW, FMUL ST3)
        out2->z = (float)(tX * (ld)dzs + (ld)p1->z);             // 0x00499652
        return 1;
    }
    out2->x = (float)((ld)tZf * (ld)dxs + (ld)p1->x);           // 0x00499686 (tZf reloaded rounded)
    out2->z = box[3];                                           // 0x0049968f (maxZ via the stash at [E+4])
    out2->y = (float)((ld)tZf * dy + (ld)p1->y);                // 0x00499692 (dy RAW, FMUL ST2)
    return 1;
}
RE_REPLACE_SIG(0x004995c0, HF_LineClip_48, "heightfield", "83ec0c8b44");

// (3,4) 0x00498eb0, 140 B: p1 = region 3 (x<minX, z inside), p2 = region 4
// (INSIDE) - ONE clip point, no gates: MOV EAX,1 at 0x00498edc is never
// overwritten, so the handler always returns 1. Evidence = objdump of
// original/strat.exe + x87expr replay.
// Frame SUB ESP,0xc (0x00498eb0) + PUSH ESI (0x00498ed4) + PUSH EDI (0x00498ed7),
// so esp = E-0x14 for the arg reloads: ESI = p2 (0x00498ed5), EDI = out2
// (0x00498ed8, [ESP+0x24] = E+0x10), ECX = out1 (0x00498f00, [ESP+0x20] =
// E+0xc); EDX = p1 (0x00498eb9). The minX stash goes over the DEAD p1 slot [E+4]
// (0x00498ebd) and the FST copy of t1 over the DEAD p2 slot [E+8] (0x00498ee9);
// dz lives in the float slot E-0x4 (0x00498f0b).
// x87expr: t1 = (minX-p1.x)/(p2.x-p1.x) RAW is FST'd (not FSTP'd) at 0x00498ee9,
// out1.x = the reloaded minX (0x00498f04), dz FSTP-rounded (0x00498f0b),
// out1.y = t1RAW * dyRAW + p1.y (0x00498f17), out1.z = t1FLOAT * dzFLOAT + p1.z
// (0x00498f1f), then out2 = the raw dword copy of p2 (0x00498f22-0x00498f2f).
// 0x00498f33 FSTP ST(0) discards the still-live t1.
int32_t __attribute__((thiscall)) HF_LineClip_34(const float *box, Vec3f *p1, Vec3f *p2, Vec3f *out1, Vec3f *out2)
{
    const ld dx = (ld)p2->x - (ld)p1->x;                        // 0x00498ec1-0x00498ecb (raw, FPU stack)
    const ld dy = (ld)p2->y - (ld)p1->y;                        // 0x00498ecd (raw, FPU stack)
    const ld t1 = ((ld)box[0] - (ld)p1->x) / dx;                // FDIVRP 0x00498ed2
    volatile float t1f = (float)t1;                             // FST [E+8] 0x00498ee9 (80-bit t1 stays live)
    out1->x = box[0];                                           // 0x00498f04 (minX reload 0x00498ef2)
    const float dz = (float)((ld)p2->z - (ld)p1->z);            // FSTP slot E-0x4 0x00498f0b
    out1->y = (float)(t1 * dy + (ld)p1->y);                     // 0x00498f17 (RAW t1, RAW dy)
    out1->z = (float)((ld)t1f * (ld)dz + (ld)p1->z);            // 0x00498f1f (t1f reload 0x00498efa, fmuls dz 0x00498f11)
    memcpy(out2, p2, 12);                                       // 0x00498f22-0x00498f2f (EDI = out2, ESI = p2)
    return 1;                                                   // 0x00498edc (no gate touches EAX)
}
RE_REPLACE_SIG(0x00498eb0, HF_LineClip_34, "heightfield", "83ec0c8b01");

// (3,5) 0x00498f40, 161 B: p1 = region 3 (x<minX, z inside), p2 = region 5
// (x>maxX, z inside): the line crosses the whole box, so BOTH clip points are
// returned, and again there is NO gate (MOV EAX,1 at 0x00498f52).
// Frame SUB ESP,0xc + PUSH ESI (0x00498f49) -> esp = E-0x10: ESI = p2
// (0x00498f4a, [ESP+0x18]), then ESI = out1 (0x00498f85, [ESP+0x1c] = E+0xc) and
// ECX = out2 (0x00498fb6, [ESP+0x20] = E+0x10); EDX = p1 (0x00498f43) and the
// minX stash again sits over the dead p1 slot [E+4] (0x00498f4e).
// Float slots: the t1 FST copy at E+8 (0x00498f72), dy at E-0x8 (0x00498f81),
// dz at E-0x4 (0x00498f9c). The POP ESI at 0x00498fba lifts ESP to E-0xc, so the
// 0x00498fbf / 0x00498fc5 FMULs read exactly E-0x8 and E-0x4 - those two slots,
// which is how the x87expr labels of this function (all 0xc lower than the true
// entry-relative slots; see scratch/hf_bodies.txt) were pinned down.
int32_t __attribute__((thiscall)) HF_LineClip_35(const float *box, Vec3f *p1, Vec3f *p2, Vec3f *out1, Vec3f *out2)
{
    const ld dx = (ld)p2->x - (ld)p1->x;                        // 0x00498f57-0x00498f59 (raw, kept on the FPU stack for both t's)
    const ld t1 = ((ld)box[0] - (ld)p1->x) / dx;                // FDIV 0x00498f66
    volatile float t1f = (float)t1;                             // FST [E+8] 0x00498f72
    const float dy = (float)((ld)p2->y - (ld)p1->y);            // FSTP slot E-0x8 0x00498f81
    out1->x = box[0];                                           // 0x00498f95 (minX reload 0x00498f7b)
    const float dz = (float)((ld)p2->z - (ld)p1->z);            // FSTP slot E-0x4 0x00498f9c
    out1->y = (float)(t1 * (ld)dy + (ld)p1->y);                 // 0x00498fa6 (fmuls [E-0x8] 0x00498f8b, t1 RAW)
    out1->z = (float)((ld)t1f * (ld)dz + (ld)p1->z);            // 0x00498fac (t1f reload 0x00498f8f, fmuls [E-0x4])
    const ld t2 = ((ld)box[2] - (ld)p1->x) / dx;                // 0x00498faf-0x00498fbb (maxX load, dup, FSUB, FDIVP on the live raw dx)
    out2->x = box[2];                                           // 0x00498fcb (maxX reload 0x00498fb2 fld ST0)
    out2->y = (float)(t2 * (ld)dy + (ld)p1->y);                 // 0x00498fd2 (fmuls [E-0x8] 0x00498fbf)
    out2->z = (float)(t2 * (ld)dz + (ld)p1->z);                 // 0x00498fd8 (fmuls [E-0x4] 0x00498fc5)
    return 1;                                                   // 0x00498f52
}
RE_REPLACE_SIG(0x00498f40, HF_LineClip_35, "heightfield", "83ec0c8b54");

// (0,4) 0x00497f40, 212 B: p1 = region 0 (x<minX AND z<minZ, the near corner),
// p2 = region 4 (INSIDE): one clip point, picked between the x=minX and the
// z=minZ plane by a float compare, then OUT2 = the raw dword copy of p2. No
// early return: MOV EAX,1 at 0x00498006.
// Frame SUB ESP,0x14 (0x00497f40): locals E-0x14 (the minX stash, 0x00497f50),
// E-0x10 (the minZ FST, 0x00497f68), E-0xc (dx float), E-0x4 (dz float), and the
// two dead arg slots E+4/E+8 hold the tX FST (0x00497f85) and the tZ FSTP
// (0x00497f8b). EDX = p1 (0x00497f45), ECX = p2 (0x00497f4c), EAX = out1
// (0x00497fa8 / 0x00497fd4, [ESP+0x20] = E+0xc), EDX reloaded = out2
// (0x00497ff3, [ESP+0x24] = E+0x10).
// x87expr: tX = (minX-p1.x)/dxFLOAT (0x00497f75), tZ = (minZ-p1.z)/dzFLOAT
// FSTP-rounded (0x00497f8b); compare 0x00497f8f = tX (live 80-bit) against the
// tZ FLOAT slot, then FNSTSW + TEST AH,0x41 + JNE 0x00497fc8 -> the z-plane arm
// also runs for EQUAL and UNORDERED, so the x-plane arm (out1.x = minX) only
// runs when tX > tZ strictly. x-arm: out1.y = tXfloat*dyRAW+p1.y (0x00497fbd),
// out1.z = tXfloat*dzFLOAT+p1.z (0x00497fc3). z-arm (0x00497fc8): out1.x =
// tZfloat*dxFLOAT+p1.x (0x00497fe4), out1.z = the minZ float slot (0x00497fed),
// out1.y = tZfloat*dyRAW+p1.y (0x00497ff0); store order x, z, y. dy is loaded at
// 0x00497f93-0x00497f96 and stays RAW on the FPU stack (0x00497ff9 FSTP drops it).
int32_t __attribute__((thiscall)) HF_LineClip_04(const float *box, Vec3f *p1, Vec3f *p2, Vec3f *out1, Vec3f *out2)
{
    const float dxf = (float)((ld)p2->x - (ld)p1->x);           // FSTP slot E-0xc 0x00497f71
    const float dzf = (float)((ld)p2->z - (ld)p1->z);           // FSTP slot E-0x4 0x00497f7b
    const ld dy = (ld)p2->y - (ld)p1->y;                        // 0x00497f93-0x00497f96, raw
    const ld tX = ((ld)box[0] - (ld)p1->x) / (ld)dxf;           // FDIV float slot 0x00497f75
    volatile float tXf = (float)tX;                             // FST [E+4] 0x00497f85 (reloaded at 0x00497fa4/0x00497fae)
    const float tZf = (float)(((ld)box[1] - (ld)p1->z) / (ld)dzf); // FSTP [E+8] 0x00497f8b (80-bit form never reused)
    if (tX > (ld)tZf) {                                         // 0x00497f8f FCOMPS + 0x00497f9b TEST AH,0x41 + JNE (equal/unordered -> else-arm)
        out1->x = box[0];                                       // 0x00497fb8 (minX from the E-0x14 stash)
        out1->y = (float)((ld)tXf * dy + (ld)p1->y);            // 0x00497fbd (tXfloat, dy RAW)
        out1->z = (float)((ld)tXf * (ld)dzf + (ld)p1->z);       // 0x00497fc3 (fmuls dz float)
    } else {                                                    // 0x00497fc8
        out1->x = (float)((ld)tZf * (ld)dxf + (ld)p1->x);       // 0x00497fe4 (fmuls dx float)
        out1->z = box[1];                                       // 0x00497fed (the minZ FST slot E-0x10, 0x00497f68)
        out1->y = (float)((ld)tZf * dy + (ld)p1->y);            // 0x00497ff0 (dy RAW)
    }
    memcpy(out2, p2, 12);                                       // 0x00497ff7-0x0049800b (ECX still = p2)
    return 1;                                                   // 0x00498006
}
RE_REPLACE_SIG(0x00497f40, HF_LineClip_04, "heightfield", "83ec148b01");

// (2,4) 0x00498af0, 213 B: p1 = region 2 (x>maxX AND z<minZ, the far corner),
// p2 = INSIDE. This body is byte-for-byte the (0,4) handler 0x00497f40 with the
// x plane replaced by x=maxX: the objdump (0x00498af3 MOV EAX,[ECX+8] = box[2]
// stashed at 0x00498b01) and the x87expr replay give line-for-line
// the (0,4) expression list at the new addresses.
// Frame SUB ESP,0x14: E-0x14 = the maxX stash, E-0x10 = the minZ FST
// (0x00498b19), E-0xc = the dx float (0x00498b22), E-0x4 = the dz float
// (0x00498b2c), and the dead arg slots E+4/E+8 hold the tX FST (0x00498b36) and
// the tZ FSTP (0x00498b3c). EDX = p1 (0x00498af6), ECX = p2 (0x00498afd),
// EAX = out1 (0x00498b59 / 0x00498b85, [ESP+0x20] = E+0xc), EDX = out2
// (0x00498ba4, [ESP+0x24] = E+0x10). Gate 0x00498b40 FCOMPS tX(80-bit) with the
// tZ FLOAT slot + FNSTSW + TEST AH,0x41 + JNE 0x00498b79: the x=maxX arm runs
// only when tX > tZf strictly (equal or unordered -> the z=minZ arm).
int32_t __attribute__((thiscall)) HF_LineClip_24(const float *box, Vec3f *p1, Vec3f *p2, Vec3f *out1, Vec3f *out2)
{
    const float dxf = (float)((ld)p2->x - (ld)p1->x);           // FSTP slot E-0xc 0x00498b22
    const float dzf = (float)((ld)p2->z - (ld)p1->z);           // FSTP slot E-0x4 0x00498b2c
    const ld dy = (ld)p2->y - (ld)p1->y;                        // 0x00498b44-0x00498b47, raw (0x00498baa FSTP drops it)
    const ld tX = ((ld)box[2] - (ld)p1->x) / (ld)dxf;           // FDIV float slot 0x00498b26 (maxX from the E-0x14 stash)
    volatile float tXf = (float)tX;                             // FST [E+4] 0x00498b36 (reloaded 0x00498b55/0x00498b5f)
    const float tZf = (float)(((ld)box[1] - (ld)p1->z) / (ld)dzf); // FSTP [E+8] 0x00498b3c
    if (tX > (ld)tZf) {                                         // 0x00498b40-0x00498b4f
        out1->x = box[2];                                       // 0x00498b69 (maxX from the E-0x14 stash)
        out1->y = (float)((ld)tXf * dy + (ld)p1->y);            // 0x00498b6e (tXfloat, dy RAW)
        out1->z = (float)((ld)tXf * (ld)dzf + (ld)p1->z);       // 0x00498b74 (fmuls dz float)
    } else {                                                    // 0x00498b79
        out1->x = (float)((ld)tZf * (ld)dxf + (ld)p1->x);       // 0x00498b95 (fmuls dx float 0x00498b7d)
        out1->z = box[1];                                       // 0x00498b9e (the minZ FST slot E-0x10, 0x00498b19)
        out1->y = (float)((ld)tZf * dy + (ld)p1->y);            // 0x00498ba1 (dy RAW)
    }
    memcpy(out2, p2, 12);                                       // 0x00498ba4-0x00498bbc (ECX still = p2)
    return 1;                                                   // 0x00498bb7
}
RE_REPLACE_SIG(0x00498af0, HF_LineClip_24, "heightfield", "83ec148b41");

// (3,7) 0x00498ff0, 215 B: p1 = region 3 (x<minX, z inside), p2 = region 7
// (x inside, z>maxZ). OUT1 is ALWAYS the x=minX clip point; two gates then test
// ITS z (the live 80-bit value, not the stored float). With the repo's FCOM flag
// rule (C0 = LT-or-NaN, C3 = EQ-or-NaN, GT = both clear): gate 1 (TEST AH,0x1 +
// JNE -> XOR EAX,EAX) returns 0 for LT *and* for NaN; gate 2 (TEST AH,0x41 +
// JNE -> the clip arm) returns 0 only on strict z1 > maxZ, which is its
// fall-through. So the entry point is accepted exactly when minZ <= z1 <= maxZ
// ordered, and then OUT2 = the z=maxZ clip point and the handler returns 1.
// Frame SUB ESP,0xc (0x00498ff0): float slots E-0xc = dx (0x0049900d), E-0x8 = dy
// (0x00499031), E-0x4 = dz (0x00499048); the minX stash again overwrites the dead
// p1 arg slot [E+4] (0x00498ff9). EDX = p1 (0x00498ff5), EAX = p2 (0x00498ffd)
// then EAX = out1 (0x00499035, [ESP+0x18] = E+0xc); ECX stays = box for the two
// gate loads ([ECX+4] = minZ at 0x00499065, [ECX+0xc] = maxZ at 0x0049906f and
// 0x0049908b) and becomes out2 at 0x00499093 ([ESP+0x1c] = E+0x10). Every product
// reads a FLOAT slot (fmuls), the quotients themselves stay 80-bit.
int32_t __attribute__((thiscall)) HF_LineClip_37(const float *box, Vec3f *p1, Vec3f *p2, Vec3f *out1, Vec3f *out2)
{
    const float dxf = (float)((ld)p2->x - (ld)p1->x);           // FSTP slot E-0xc 0x0049900d
    const float dyf = (float)((ld)p2->y - (ld)p1->y);           // FSTP slot E-0x8 0x00499031
    const float dzf = (float)((ld)p2->z - (ld)p1->z);           // FSTP slot E-0x4 0x00499048
    const ld t1 = ((ld)box[0] - (ld)p1->x) / (ld)dxf;           // x87expr slot[E+0x4] numerator / slot[E-0xc]
    out1->x = box[0];                                           // 0x00499041 (minX reload 0x0049902b)
    out1->y = (float)(t1 * (ld)dyf + (ld)p1->y);                // x87expr 0x00499054
    const ld z1 = t1 * (ld)dzf + (ld)p1->z;                     // x87expr 0x00499062: the 80-bit value the gates compare
    out1->z = (float)z1;                                        // FSTP 0x00499062
    if (!(z1 >= (ld)box[1])) return 0;                          // 0x00499065 compare with minZ + 0x0049906a TEST AH,0x1 + JNE 0x00499081 (C0 = LT-or-NaN -> return 0)
    if (z1 > (ld)box[3]) return 0;                              // 0x0049906f compare with maxZ + 0x00499074 TEST AH,0x41 + JNE 0x0049908b (LT/EQ/NaN reach the clip; strict GT falls through to 0x00499079 return 0)
    const ld t2 = ((ld)box[3] - (ld)p1->z) / (ld)dzf;           // x87expr 0x004990b2 (maxZ loaded at 0x0049908b, ECX still box)
    out2->x = (float)(t2 * (ld)dxf + (ld)p1->x);                // 0x004990b2
    out2->z = box[3];                                           // 0x004990bb (the maxZ value itself)
    out2->y = (float)(t2 * (ld)dyf + (ld)p1->y);                // 0x004990be (store order x, z, y)
    return 1;                                                   // 0x00499097
}
RE_REPLACE_SIG(0x00498ff0, HF_LineClip_37, "heightfield", "83ec0c8b01");

// (5,7) 0x00499810, 216 B: p1 = region 5 (x>maxX, z inside), p2 = region 7
// (x inside, z>maxZ). This is the (3,7) handler 0x00498ff0 with the x plane
// replaced by x=maxX: 0x00499813 MOV EAX,[ECX+8] (box[2]) stashed over the dead
// p1 arg slot at 0x0049981a; the x87expr replay is line-for-line
// the (3,7) expression list at the new addresses.
// EDX = p1 (0x00499816), EAX = p2 (0x0049981e) then EAX = out1 (0x00499856,
// [ESP+0x18] = E+0xc); ECX = box for the gate loads (0x00499886 FCOMP [ECX+4] =
// minZ, 0x00499890 FCOMP [ECX+0xc] = maxZ) and out2 from 0x004998b4
// ([ESP+0x1c] = E+0x10). Float slots: dx E-0xc (0x0049982e), dy E-0x8
// (0x00499852), dz E-0x4 (0x00499869); both quotients stay 80-bit.
int32_t __attribute__((thiscall)) HF_LineClip_57(const float *box, Vec3f *p1, Vec3f *p2, Vec3f *out1, Vec3f *out2)
{
    const float dxf = (float)((ld)p2->x - (ld)p1->x);           // FSTP slot E-0xc 0x0049982e
    const float dyf = (float)((ld)p2->y - (ld)p1->y);           // FSTP slot E-0x8 0x00499852
    const float dzf = (float)((ld)p2->z - (ld)p1->z);           // FSTP slot E-0x4 0x00499869
    const ld t1 = ((ld)box[2] - (ld)p1->x) / (ld)dxf;           // x87expr: slot[E+0x4] (the maxX stash) / slot[E-0xc]
    out1->x = box[2];                                           // 0x00499862 (maxX reload 0x0049984c)
    out1->y = (float)(t1 * (ld)dyf + (ld)p1->y);                // x87expr 0x00499875
    const ld z1 = t1 * (ld)dzf + (ld)p1->z;                     // the 80-bit value stored at 0x00499883 and compared
    out1->z = (float)z1;                                        // FSTP 0x00499883
    if (!(z1 >= (ld)box[1])) return 0;                          // 0x00499886 FCOMP minZ + 0x0049988b TEST AH,0x1 + JNE 0x004998a2 (C0 = LT-or-NaN -> return 0)
    if (z1 > (ld)box[3]) return 0;                              // 0x00499890 FCOMP maxZ + 0x00499895 TEST AH,0x41 + JNE 0x004998ac (LT/EQ/NaN reach the clip; strict GT falls through to 0x0049989a return 0)
    const ld t2 = ((ld)box[3] - (ld)p1->z) / (ld)dzf;           // x87expr 0x004998d3 (maxZ loaded 0x004998ac, ECX still box)
    out2->x = (float)(t2 * (ld)dxf + (ld)p1->x);                // 0x004998d3
    out2->z = box[3];                                           // 0x004998dc (the maxZ value itself)
    out2->y = (float)(t2 * (ld)dyf + (ld)p1->y);                // 0x004998df (store order x, z, y)
    return 1;                                                   // 0x004998b8
}
RE_REPLACE_SIG(0x00499810, HF_LineClip_57, "heightfield", "83ec0c8b41");

// (3,8) 0x00499110, 310 B: p1 = region 3 (x<minX, z inside), p2 = region 8
// (x>maxX AND z>maxZ, the far corner). OUT1 = the x=minX ENTRY point (written
// before any gate), validated by the same two compares as (3,7) 0x00498ff0;
// OUT2 = the EXIT point, picked between the x=maxX and the z=maxZ plane by a
// third compare.
// Frame SUB ESP,0xc (0x00499110): float slots E-0xc = dx (0x0049912d), E-0x8 =
// dy (0x00499151), E-0x4 = dz (0x00499168); the minX stash sits in the dead p1
// arg slot [E+4] (0x00499119) and is OVERWRITTEN there by the t2z FSTP at
// 0x004991d0; the maxZ VALUE goes into the dead p2 slot [E+8] (0x004991b5, after
// MOV ECX,[ECX+0xc] at 0x004991ae - ECX is no longer a pointer from there on).
// EDX = p1 (0x00499115), EAX = p2 (0x0049911d) then EAX = out1 (0x00499155,
// [ESP+0x18] = E+0xc) and EAX = out2 (0x004991df / 0x00499228, [ESP+0x1c] =
// E+0x10). Third compare 0x004991d4 (ST0 = t2x against the t2z FLOAT slot) +
// TEST AH,0x1 + JE 0x0049920a: JE runs when C0 = 0 = "t2x >= t2z ordered" (NaN
// sets C0), so the fall-through arm at 0x004991df (x=maxX clip, store order
// x, y, z, out2.x = the maxX value itself) also covers unordered, and the
// z=maxZ arm at 0x0049920a stores x, z, y with out2.z from the [E+8] stash
// (0x00499235). Both arms return 1 (0x004991ff / 0x0049923b).
int32_t __attribute__((thiscall)) HF_LineClip_38(const float *box, Vec3f *p1, Vec3f *p2, Vec3f *out1, Vec3f *out2)
{
    const float dxf = (float)((ld)p2->x - (ld)p1->x);           // FSTP slot E-0xc 0x0049912d
    const float dyf = (float)((ld)p2->y - (ld)p1->y);           // FSTP slot E-0x8 0x00499151
    const float dzf = (float)((ld)p2->z - (ld)p1->z);           // FSTP slot E-0x4 0x00499168
    const ld t1 = ((ld)box[0] - (ld)p1->x) / (ld)dxf;           // minX stash [E+4] / dx float
    out1->x = box[0];                                           // 0x00499161
    out1->y = (float)(t1 * (ld)dyf + (ld)p1->y);                // x87expr 0x00499174
    const ld z1 = t1 * (ld)dzf + (ld)p1->z;                     // the 80-bit value stored and compared
    out1->z = (float)z1;                                        // FSTP 0x00499182
    if (!(z1 >= (ld)box[1])) return 0;                          // 0x00499185 FCOMP minZ + 0x0049918a TEST AH,0x1 + JNE 0x004991a1 (LT-or-NaN -> return 0)
    if (z1 > (ld)box[3]) return 0;                              // 0x0049918f FCOMP maxZ + 0x00499194 TEST AH,0x41 + JNE 0x004991ab (LT/EQ/NaN reach the exit clip; strict GT falls to 0x00499199 return 0)
    const float t2z = (float)(((ld)box[3] - (ld)p1->z) / (ld)dzf); // 0x004991b9-0x004991c8, FSTP over [E+4] at 0x004991d0
    const ld t2x = ((ld)box[2] - (ld)p1->x) / (ld)dxf;          // 0x004991ab FLD box[2], 0x004991b3 FSUB, FDIV 0x004991c2
    if (!(t2x >= (ld)t2z)) {                                    // 0x004991d4 FCOMP + 0x004991da TEST AH,0x1 + JE 0x0049920a (C0 = LT-or-NaN falls through)
        out2->x = box[2];                                       // 0x004991f1 (the maxX value itself)
        out2->y = (float)(t2x * (ld)dyf + (ld)p1->y);           // 0x004991f6 (fmuls dy float)
        out2->z = (float)(t2x * (ld)dzf + (ld)p1->z);           // 0x004991fc (fmuls dz float)
    } else {                                                    // 0x0049920a
        out2->x = (float)((ld)t2z * (ld)dxf + (ld)p1->x);       // 0x0049922c (t2z reloaded from [E+4], fmuls dx float)
        out2->z = box[3];                                       // 0x00499235 (the [E+8] maxZ stash, 0x004991b5)
        out2->y = (float)((ld)t2z * (ld)dyf + (ld)p1->y);       // 0x00499238 (store order x, z, y)
    }
    return 1;                                                   // 0x004991ff (x-arm) / 0x0049923b (z-arm)
}
RE_REPLACE_SIG(0x00499110, HF_LineClip_38, "heightfield", "83ec0c8b01");

// (2,3) 0x004989b0, 310 B: p1 = region 2 (x>maxX AND z<minZ, the lower right
// corner), p2 = region 3 (x<minX, z inside). OUT2 = the x=minX EXIT point
// (written first, before any gate) and OUT1 = the ENTRY point, picked between
// the x=maxX and the z=minZ plane. Same float model as (3,8) 0x00499110 and the
// same two entry gates on the exit point's z.
// Frame SUB ESP,0xc (0x004989b0): float slots E-0xc = dx (0x004989cd), E-0x8 =
// dy (0x004989f1), E-0x4 = dz (0x00498a08); the minX stash sits over the dead p1
// slot [E+4] (0x004989b9) and is overwritten by the t2z FSTP (0x00498a70); the
// minZ VALUE goes to the dead p2 slot [E+8] (0x00498a55, after MOV ECX,[ECX+4]
// at 0x00498a4e - ECX is not a pointer after that). EDX = p1 (0x004989b5),
// EAX = p2 (0x004989bd) then EAX = out2 (0x004989f5, [ESP+0x1c] = E+0x10) and
// EAX = out1 (0x00498a7f / 0x00498ac8, [ESP+0x18] = E+0xc).
// Entry pick 0x00498a74 FCOMP (ST0 = t2x = (maxX-p1.x)/dxf) against the t2z
// FLOAT + TEST AH,0x41 + JNE 0x00498aaa: LT/EQ/NaN take the z=minZ arm (store
// order x, z, y, out1.z = the [E+8] minZ stash), and only strict t2x > t2z falls
// through to 0x00498a7f = the x=maxX arm (store order x, y, z, out1.x = the maxX
// value itself). Both arms return 1 (0x00498a9f / 0x00498adb).
int32_t __attribute__((thiscall)) HF_LineClip_23(const float *box, Vec3f *p1, Vec3f *p2, Vec3f *out1, Vec3f *out2)
{
    const float dxf = (float)((ld)p2->x - (ld)p1->x);           // FSTP slot E-0xc 0x004989cd
    const float dyf = (float)((ld)p2->y - (ld)p1->y);           // FSTP slot E-0x8 0x004989f1
    const float dzf = (float)((ld)p2->z - (ld)p1->z);           // FSTP slot E-0x4 0x00498a08
    const ld t1 = ((ld)box[0] - (ld)p1->x) / (ld)dxf;           // minX stash [E+4] / dx float
    out2->x = box[0];                                           // 0x00498a01 (EAX = out2 from 0x004989f5)
    out2->y = (float)(t1 * (ld)dyf + (ld)p1->y);                // 0x00498a14
    const ld z1 = t1 * (ld)dzf + (ld)p1->z;                     // the 80-bit value stored at 0x00498a22 and compared
    out2->z = (float)z1;                                        // FSTP 0x00498a22
    if (!(z1 >= (ld)box[1])) return 0;                          // 0x00498a25 FCOMP minZ + 0x00498a2a TEST AH,0x1 + JNE 0x00498a41 (LT-or-NaN -> return 0)
    if (z1 > (ld)box[3]) return 0;                              // 0x00498a2f FCOMP maxZ + 0x00498a34 TEST AH,0x41 + JNE 0x00498a4b (LT/EQ/NaN reach the entry clip; strict GT falls to 0x00498a39 return 0)
    const float t2z = (float)(((ld)box[1] - (ld)p1->z) / (ld)dzf); // 0x00498a59-0x00498a68, FSTP over [E+4] at 0x00498a70
    const ld t2x = ((ld)box[2] - (ld)p1->x) / (ld)dxf;          // 0x00498a4b FLD box[2], 0x00498a53 FSUB, FDIV 0x00498a62
    if (t2x > (ld)t2z) {                                        // 0x00498a74 FCOMP + 0x00498a7a TEST AH,0x41 + JNE 0x00498aaa (only strict GT falls through)
        out1->x = box[2];                                       // 0x00498a91 (the maxX value itself)
        out1->y = (float)(t2x * (ld)dyf + (ld)p1->y);           // 0x00498a96
        out1->z = (float)(t2x * (ld)dzf + (ld)p1->z);           // 0x00498a9c (store order x, y, z)
    } else {                                                    // 0x00498aaa
        out1->x = (float)((ld)t2z * (ld)dxf + (ld)p1->x);       // 0x00498acc (t2z reloaded from [E+4], fmuls dx float)
        out1->z = box[1];                                       // 0x00498ad5 (the [E+8] minZ stash, 0x00498a55)
        out1->y = (float)((ld)t2z * (ld)dyf + (ld)p1->y);       // 0x00498ad8 (store order x, z, y)
    }
    return 1;                                                   // 0x00498a9f (x-arm) / 0x00498adb (z-arm)
}
RE_REPLACE_SIG(0x004989b0, HF_LineClip_23, "heightfield", "83ec0c8b01");

// (5,6) 0x004996d0, 310 B: p1 = region 5 (x>maxX, z inside), p2 = region 6
// (x<minX AND z>maxZ, the upper left corner): the mirrored twin of (3,8)
// 0x00499110 - OUT1 = the x=maxX ENTRY point (written before any gate), OUT2 =
// the EXIT point picked between the x=minX and the z=maxZ plane. Here both clips
// go in natural order (entry into OUT1, exit into OUT2), unlike (2,3).
// Frame SUB ESP,0xc (0x004996d0): float slots E-0xc = dx (0x004996ee), E-0x8 =
// dy (0x00499712), E-0x4 = dz (0x00499729); the maxX stash sits over the dead p1
// slot [E+4] (0x004996da) and is overwritten by the t2z FSTP (0x00499790); the
// maxZ VALUE goes into the dead p2 slot [E+8] (0x00499775 after MOV ECX,
// [ECX+0xc] at 0x0049976e - ECX is not a pointer after that). EDX = p1
// (0x004996d6), EAX = p2 (0x004996de) then EAX = out1 (0x00499716, [ESP+0x18] =
// E+0xc) and EAX = out2 (0x0049979f / 0x004997e8, [ESP+0x1c] = E+0x10).
// Exit pick 0x00499794 FCOMP (ST0 = t2x = (minX-p1.x)/dxf) against the t2z FLOAT
// + TEST AH,0x1 + JE 0x004997ca: JE (= t2x >= t2z ordered) takes the z=maxZ arm
// (store order x, z, y, out2.z = the [E+8] maxZ stash), and LT-or-NaN falls
// through to 0x0049979f = the x=minX arm (store order x, y, z, out2.x = the minX
// value itself). Both arms return 1 (0x004997bf / 0x004997fb).
int32_t __attribute__((thiscall)) HF_LineClip_56(const float *box, Vec3f *p1, Vec3f *p2, Vec3f *out1, Vec3f *out2)
{
    const float dxf = (float)((ld)p2->x - (ld)p1->x);           // FSTP slot E-0xc 0x004996ee
    const float dyf = (float)((ld)p2->y - (ld)p1->y);           // FSTP slot E-0x8 0x00499712
    const float dzf = (float)((ld)p2->z - (ld)p1->z);           // FSTP slot E-0x4 0x00499729
    const ld t1 = ((ld)box[2] - (ld)p1->x) / (ld)dxf;           // maxX stash [E+4] / dx float
    out1->x = box[2];                                           // 0x00499722
    out1->y = (float)(t1 * (ld)dyf + (ld)p1->y);                // 0x00499735
    const ld z1 = t1 * (ld)dzf + (ld)p1->z;                     // the 80-bit value stored at 0x00499743 and compared
    out1->z = (float)z1;                                        // FSTP 0x00499743
    if (!(z1 >= (ld)box[1])) return 0;                          // 0x00499746 FCOMP minZ + 0x0049974b TEST AH,0x1 + JNE 0x00499762 (LT-or-NaN -> return 0)
    if (z1 > (ld)box[3]) return 0;                              // 0x00499750 FCOMP maxZ + 0x00499755 TEST AH,0x41 + JNE 0x0049976c (LT/EQ/NaN reach the exit clip; strict GT falls to 0x0049975a return 0)
    const float t2z = (float)(((ld)box[3] - (ld)p1->z) / (ld)dzf); // 0x00499779-0x00499788, FSTP over [E+4] at 0x00499790
    const ld t2x = ((ld)box[0] - (ld)p1->x) / (ld)dxf;          // 0x0049976c FLD box[0], 0x00499773 FSUB, FDIV 0x00499782
    if (!(t2x >= (ld)t2z)) {                                    // 0x00499794 FCOMP + 0x0049979a TEST AH,0x1 + JE 0x004997ca (JE = GE ordered; LT-or-NaN falls through)
        out2->x = box[0];                                       // 0x004997b1 (the minX value itself)
        out2->y = (float)(t2x * (ld)dyf + (ld)p1->y);           // 0x004997b6
        out2->z = (float)(t2x * (ld)dzf + (ld)p1->z);           // 0x004997bc (store order x, y, z)
    } else {                                                    // 0x004997ca
        out2->x = (float)((ld)t2z * (ld)dxf + (ld)p1->x);       // 0x004997ec (t2z reloaded from [E+4], fmuls dx float)
        out2->z = box[3];                                       // 0x004997f5 (the [E+8] maxZ stash, 0x00499775)
        out2->y = (float)((ld)t2z * (ld)dyf + (ld)p1->y);       // 0x004997f8 (store order x, z, y)
    }
    return 1;                                                   // 0x004997bf (x-arm) / 0x004997fb (z-arm)
}
RE_REPLACE_SIG(0x004996d0, HF_LineClip_56, "heightfield", "83ec0c8b41");

// (0,5) 0x00498020, 310 B: p1 = region 0 (x<minX AND z<minZ, the lower left
// corner), p2 = region 5 (x>maxX, z inside). Like (2,3) 0x004989b0 the EXIT clip
// is written first, into OUT2 (x=maxX here), and the ENTRY clip - picked between
// the x=minX and the z=minZ plane - goes into OUT1.
// Frame SUB ESP,0xc (0x00498020): float slots E-0xc = dx (0x0049803e), E-0x8 =
// dy (0x00498062), E-0x4 = dz (0x00498079); the maxX stash sits over the dead p1
// slot [E+4] (0x0049802a) and is overwritten by the t2z FSTP (0x004980e0); the
// minZ VALUE goes into the dead p2 slot [E+8] (0x004980c5, after MOV ECX,
// [ECX+4] at 0x004980be - ECX is not a pointer after that). EDX = p1
// (0x00498026), EAX = p2 (0x0049802e) then EAX = out2 (0x00498066, [ESP+0x1c] =
// E+0x10) and EAX = out1 (0x004980ef / 0x00498138, [ESP+0x18] = E+0xc).
// Entry pick 0x004980e4 FCOMP (ST0 = t2x = (minX-p1.x)/dxf) against the t2z
// FLOAT + TEST AH,0x41 + JNE 0x0049811a: LT/EQ/NaN take the z=minZ arm (store
// order x, z, y, out1.z = the [E+8] minZ stash), only strict t2x > t2z falls
// through to 0x004980ef = the x=minX arm (store order x, y, z, out1.x = the minX
// value itself). Both arms return 1 (0x0049810f / 0x0049814b).
int32_t __attribute__((thiscall)) HF_LineClip_05(const float *box, Vec3f *p1, Vec3f *p2, Vec3f *out1, Vec3f *out2)
{
    const float dxf = (float)((ld)p2->x - (ld)p1->x);           // FSTP slot E-0xc 0x0049803e
    const float dyf = (float)((ld)p2->y - (ld)p1->y);           // FSTP slot E-0x8 0x00498062
    const float dzf = (float)((ld)p2->z - (ld)p1->z);           // FSTP slot E-0x4 0x00498079
    const ld t1 = ((ld)box[2] - (ld)p1->x) / (ld)dxf;           // maxX stash [E+4] / dx float
    out2->x = box[2];                                           // 0x00498072 (EAX = out2 from 0x00498066)
    out2->y = (float)(t1 * (ld)dyf + (ld)p1->y);                // 0x00498085
    const ld z1 = t1 * (ld)dzf + (ld)p1->z;                     // the 80-bit value stored at 0x00498093 and compared
    out2->z = (float)z1;                                        // FSTP 0x00498093
    if (!(z1 >= (ld)box[1])) return 0;                          // 0x00498096 FCOMP minZ + 0x0049809b TEST AH,0x1 + JNE 0x004980b2 (LT-or-NaN -> return 0)
    if (z1 > (ld)box[3]) return 0;                              // 0x004980a0 FCOMP maxZ + 0x004980a5 TEST AH,0x41 + JNE 0x004980bc (LT/EQ/NaN reach the entry clip; strict GT falls to 0x004980aa return 0)
    const float t2z = (float)(((ld)box[1] - (ld)p1->z) / (ld)dzf); // 0x004980c9-0x004980d8, FSTP over [E+4] at 0x004980e0
    const ld t2x = ((ld)box[0] - (ld)p1->x) / (ld)dxf;          // 0x004980bc FLD box[0], 0x004980c3 FSUB, FDIV 0x004980d2
    if (t2x > (ld)t2z) {                                        // 0x004980e4 FCOMP + 0x004980ea TEST AH,0x41 + JNE 0x0049811a (only strict GT falls through)
        out1->x = box[0];                                       // 0x00498101 (the minX value itself)
        out1->y = (float)(t2x * (ld)dyf + (ld)p1->y);           // 0x00498106
        out1->z = (float)(t2x * (ld)dzf + (ld)p1->z);           // 0x0049810c (store order x, y, z)
    } else {                                                    // 0x0049811a
        out1->x = (float)((ld)t2z * (ld)dxf + (ld)p1->x);       // 0x0049813c (t2z reloaded from [E+4], fmuls dx float)
        out1->z = box[1];                                       // 0x00498145 (the [E+8] minZ stash, 0x004980c5)
        out1->y = (float)((ld)t2z * (ld)dyf + (ld)p1->y);       // 0x00498148 (store order x, z, y)
    }
    return 1;                                                   // 0x0049810f (x-arm) / 0x0049814b (z-arm)
}
RE_REPLACE_SIG(0x00498020, HF_LineClip_05, "heightfield", "83ec0c8b41");

// (0,7) 0x00498160, 313 B: p1 = region 0 (x<minX AND z<minZ, the lower left
// corner), p2 = region 7 (x inside, z>maxZ). OUT2 (written FIRST) = the z=maxZ
// exit clip, validated by two gates on its own x (reloaded from memory, so the
// rounded value): below minX or NaN -> return 0, strictly above maxX -> return 0.
// OUT1 = the entry clip, picked between the x=minX and the z=minZ plane.
// Frame SUB ESP,0xc (0x00498160): the maxZ VALUE sits in the dead p1 slot [E+4]
// (0x00498163 loads box[3], stored 0x0049816a) and is overwritten there by the
// t2z FSTP (0x00498223); the minZ VALUE then goes into the dead p2 slot [E+8]
// (0x00498208, after MOV ECX,[ECX+4] at 0x00498201 - ECX is not a pointer after
// that). Float slots: dz E-0x4 (0x00498181, the FIRST difference computed), dx
// E-0xc (0x0049819f), dy E-0x8 (0x004981ab). EDX = p1 (0x00498166), EAX = p2
// (0x0049816e) then EAX = out2 (0x004981af, [ESP+0x1c] = E+0x10) and EAX = out1
// (0x00498232 / 0x0049827b, [ESP+0x18] = E+0xc).
// Entry pick 0x00498227 FCOMP (ST0 = t2x = (minX-p1.x)/dxf) against the t2z
// FLOAT + TEST AH,0x41 + JNE 0x0049825d: LT/EQ/NaN take the z=minZ arm (store
// order x, z, y, out1.z = the [E+8] minZ stash), only strict t2x > t2z falls
// through to 0x00498232 = the x=minX arm (store order x, y, z, out1.x = the minX
// value loaded at 0x004981ff). Both arms return 1 (0x00498252 / 0x0049828e).
int32_t __attribute__((thiscall)) HF_LineClip_07(const float *box, Vec3f *p1, Vec3f *p2, Vec3f *out1, Vec3f *out2)
{
    const float dzf = (float)((ld)p2->z - (ld)p1->z);           // FSTP slot E-0x4 0x00498181
    const float dxf = (float)((ld)p2->x - (ld)p1->x);           // FSTP slot E-0xc 0x0049819f
    const float dyf = (float)((ld)p2->y - (ld)p1->y);           // FSTP slot E-0x8 0x004981ab
    const ld t1 = ((ld)box[3] - (ld)p1->z) / (ld)dzf;           // maxZ stash [E+4] / dz float
    const float x2 = (float)(t1 * (ld)dxf + (ld)p1->x);         // x87expr 0x004981c1 (EAX = out2 from 0x004981af)
    out2->x = x2;
    out2->z = box[3];                                           // 0x004981d4 (the maxZ stash reload 0x004981bb)
    out2->y = (float)(t1 * (ld)dyf + (ld)p1->y);                // 0x004981d7 (store order x, z, y)
    if (!(x2 >= (ld)box[0])) return 0;                          // 0x004981da FCOMP box[0] (the RELOADED out2.x: FLD [EAX] 0x004981c3) + TEST AH,0x1 + JNE 0x004981f5 (LT-or-NaN -> return 0)
    if (x2 > (ld)box[2]) return 0;                              // 0x004981e3 FCOMP box[2] + TEST AH,0x41 + JNE 0x004981ff (strict GT falls to 0x004981ed return 0)
    const float t2z = (float)(((ld)box[1] - (ld)p1->z) / (ld)dzf); // 0x0049820c-0x0049821b, FSTP over [E+4] at 0x00498223
    const ld t2x = ((ld)box[0] - (ld)p1->x) / (ld)dxf;          // 0x004981ff FLD box[0], 0x00498206 FSUB, FDIV 0x00498215
    if (t2x > (ld)t2z) {                                        // 0x00498227 FCOMP + 0x0049822d TEST AH,0x41 + JNE 0x0049825d (only strict GT falls through)
        out1->x = box[0];                                       // 0x00498244 (the minX value loaded at 0x004981ff)
        out1->y = (float)(t2x * (ld)dyf + (ld)p1->y);           // 0x00498249
        out1->z = (float)(t2x * (ld)dzf + (ld)p1->z);           // 0x0049824f (store order x, y, z)
    } else {                                                    // 0x0049825d
        out1->x = (float)((ld)t2z * (ld)dxf + (ld)p1->x);       // 0x0049827f (t2z reloaded from [E+4], fmuls dx float)
        out1->z = box[1];                                       // 0x00498288 (the [E+8] minZ stash, 0x00498208)
        out1->y = (float)((ld)t2z * (ld)dyf + (ld)p1->y);       // 0x0049828b (store order x, z, y)
    }
    return 1;                                                   // 0x00498252 (x-arm) / 0x0049828e (z-arm)
}
RE_REPLACE_SIG(0x00498160, HF_LineClip_07, "heightfield", "83ec0c8b41");

// (0,8) 0x004982a0, 404 B: p1 = region 0 (x<minX AND z<minZ, the lower left
// corner), p2 = region 8 (x>maxX AND z>maxZ, the upper right corner): the line
// crosses the whole box. OUT1 = the ENTRY clip, picked between the x=minX and
// the z=minZ plane by the first compare; the chosen point is then validated
// against the other axis (x=minX arm -> its z against [minZ,maxZ] with the live
// 80-bit value at 0x0049831e/0x00498328; z=minZ arm -> its x reloaded from
// memory against [minX,maxX] at 0x0049833b/0x00498344) and any failure returns
// 0 (0x00498357 XOR EAX,EAX, RET at 0x0049835d). OUT2 = the EXIT clip, picked
// between x=maxX and z=maxZ by the third compare.
// Frame SUB ESP,0xc (0x004982a0): float slots E-0xc = dx (0x004982cb), E-0x4 =
// dz (0x004982d5), E-0x8 = dy (0x004982f1); the minZ VALUE goes into the dead p2
// slot [E+8] (the FST at 0x004982c2) and the t_z FLOAT into the dead p1 slot
// [E+4] (the FSTP at 0x004982e1); later the maxZ VALUE replaces that [E+4] stash
// (0x00498366 MOV EAX,[ECX+0xc], stored 0x0049836d) and the t2z FLOAT is stored
// over the out1 arg slot [E+0xc] (0x00498388) - out1/out2 are fetched before
// that (0x004982fe / 0x0049841c = [ESP+0x18] = E+0xc, 0x00498397 / 0x004983e0 =
// [ESP+0x1c] = E+0x10). EDX = p1 (0x004982a9), EAX = p2 (0x004982a5), ECX = box.
// First compare 0x004982e5 (t_x against the t_z FLOAT) + TEST AH,0x41 +
// JNE 0x004983fe: LT/EQ/NaN take the z=minZ arm, only strict t_x > t_z falls
// through to 0x004982fe = the x=minX arm. Third compare 0x0049838c (t2x against
// the t2z FLOAT) + TEST AH,0x1 + JE 0x004983c2: GE ordered takes the z=maxZ arm
// (store order x, z, y, out2.z = the [E+4] maxZ stash), LT-or-NaN falls through
// to 0x00498397 = the x=maxX arm (store order x, y, z, out2.x = the maxX value
// itself). All four clip arms return 1 (0x00498332 / 0x0049834e / 0x004983b7 /
// 0x004983f3).
int32_t __attribute__((thiscall)) HF_LineClip_08(const float *box, Vec3f *p1, Vec3f *p2, Vec3f *out1, Vec3f *out2)
{
    const float dxf = (float)((ld)p2->x - (ld)p1->x);           // FSTP slot E-0xc 0x004982cb
    const float dzf = (float)((ld)p2->z - (ld)p1->z);           // FSTP slot E-0x4 0x004982d5
    const float dyf = (float)((ld)p2->y - (ld)p1->y);           // FSTP slot E-0x8 0x004982f1
    const ld t_x = ((ld)box[0] - (ld)p1->x) / (ld)dxf;          // FDIV 0x004982cf (minX loaded 0x004982a3), stays 80-bit
    const float t_zf = (float)(((ld)box[1] - (ld)p1->z) / (ld)dzf); // FDIV 0x004982d9, FSTP [E+4] 0x004982e1
    bool ok;
    if (t_x > (ld)t_zf) {                                       // 0x004982e5 FCOMP + 0x004982f5 TEST AH,0x41 + JNE 0x004983fe
        out1->x = box[0];                                       // 0x00498310 (the minX value loaded 0x004982a3)
        out1->y = (float)(t_x * (ld)dyf + (ld)p1->y);           // 0x00498315
        const ld z1 = t_x * (ld)dzf + (ld)p1->z;                // the live 80-bit value (FST does not pop)
        out1->z = (float)z1;                                    // FST 0x0049831b
        ok = (z1 >= (ld)box[1]) && !(z1 > (ld)box[3]);          // 0x0049831e FCOM minZ + TEST AH,1 + JNE / 0x00498328 FCOMP maxZ + TEST AH,0x41 + JE
    } else {                                                    // 0x004983fe
        const float x1 = (float)((ld)t_zf * (ld)dxf + (ld)p1->x); // x87expr 0x00498420 (t_z FLOAT reload * dx FLOAT)
        out1->x = x1;
        out1->z = box[1];                                       // 0x00498429 (the [E+8] minZ stash, 0x004982c2)
        out1->y = (float)((ld)t_zf * (ld)dyf + (ld)p1->y);      // 0x0049842c (store order x, z, y)
        ok = (x1 >= (ld)box[0]) && !(x1 > (ld)box[2]);          // 0x00498339 FLD [EAX] + 0x0049833b FCOM minX + TEST AH,1 + JNE / 0x00498344 FCOMP maxX + TEST AH,0x41 + JE
    }
    if (!ok) return 0;                                          // 0x00498355 FSTP ST0 / 0x00498357 XOR EAX,EAX / RET 0x0049835d-0x00498360
    const ld t2x = ((ld)box[2] - (ld)p1->x) / (ld)dxf;          // 0x00498363 FLD box[2], 0x0049836b FSUB, FDIV 0x0049837a
    const float t2z = (float)(((ld)box[3] - (ld)p1->z) / (ld)dzf); // 0x00498371-0x00498380 (maxZ from the [E+4] stash), FSTP [E+0xc] 0x00498388
    if (!(t2x >= (ld)t2z)) {                                    // 0x0049838c FCOMP + 0x00498392 TEST AH,0x1 + JE 0x004983c2 (GE ordered takes the z arm; LT-or-NaN falls through)
        out2->x = box[2];                                       // 0x004983a9 (the maxX value itself)
        out2->y = (float)(t2x * (ld)dyf + (ld)p1->y);           // 0x004983ae
        out2->z = (float)(t2x * (ld)dzf + (ld)p1->z);           // 0x004983b4 (store order x, y, z)
    } else {                                                    // 0x004983c2
        out2->x = (float)((ld)t2z * (ld)dxf + (ld)p1->x);       // 0x004983e4 (t2z reloaded from [E+0xc], fmuls dx float)
        out2->z = box[3];                                       // 0x004983ed (the [E+4] maxZ stash, 0x0049836d)
        out2->y = (float)((ld)t2z * (ld)dyf + (ld)p1->y);       // 0x004983f0 (store order x, z, y)
    }
    return 1;                                                   // 0x004983b7 (x-arm) / 0x004983f3 (z-arm)
}
RE_REPLACE_SIG(0x004982a0, HF_LineClip_08, "heightfield", "83ec0cd901");

// (2,6) 0x00498bd0, 404 B: p1 = region 2 (x>maxX AND z<minZ, the lower right
// corner), p2 = region 6 (x<minX AND z>maxZ, the upper left corner): the line
// crosses the whole box the other way, so this is the (0,8) handler 0x004982a0
// with the x planes swapped - OUT1 = the entry clip picked between x=maxX and
// z=minZ, validated on the other axis (its z against [minZ,maxZ] with the live
// 80-bit value at 0x00498c4f/0x00498c59, or its reloaded x against [minX,maxX]
// at 0x00498c6c/0x00498c75), failure -> return 0 (0x00498c86/0x00498c88, RET at
// 0x00498c8e). OUT2 = the exit clip picked between x=minX and z=maxZ by the
// third compare.
// Frame SUB ESP,0xc (0x00498bd0): float slots E-0xc = dx (0x00498bfc), E-0x4 =
// dz (0x00498c06), E-0x8 = dy (0x00498c22); the minZ VALUE goes into the dead p2
// slot [E+8] (the FST at 0x00498bf3), the t_z FLOAT into the dead p1 slot [E+4]
// (0x00498c12), then the maxZ VALUE replaces that [E+4] stash (0x00498c96 /
// 0x00498c9d) and the t2z FLOAT is stored over the out1 arg slot [E+0xc]
// (0x00498cb8). EDX = p1 (0x00498bda), EAX = p2 (0x00498bd6), ECX = box;
// EAX = out1 at 0x00498c2f / 0x00498d4c ([ESP+0x18] = E+0xc) and EAX = out2 at
// 0x00498cc7 / 0x00498d10 ([ESP+0x1c] = E+0x10).
// First compare 0x00498c16 (t_x = (maxX-p1.x)/dxf against the t_z FLOAT) +
// TEST AH,0x41 + JNE 0x00498d2e: LT/EQ/NaN take the z=minZ arm, only strict
// t_x > t_z falls through to 0x00498c2f = the x=maxX arm. Third compare
// 0x00498cbc (t2x = (minX-p1.x)/dxf against the t2z FLOAT) + TEST AH,0x1 +
// JE 0x00498cf2: GE ordered takes the z=maxZ arm (store order x, z, y, out2.z =
// the [E+4] maxZ stash), LT-or-NaN falls through to 0x00498cc7 = the x=minX arm
// (store order x, y, z, out2.x = the minX value itself). All arms return 1
// (0x00498c63 / 0x00498c7f / 0x00498ce7 / 0x00498d23).
int32_t __attribute__((thiscall)) HF_LineClip_26(const float *box, Vec3f *p1, Vec3f *p2, Vec3f *out1, Vec3f *out2)
{
    const float dxf = (float)((ld)p2->x - (ld)p1->x);           // FSTP slot E-0xc 0x00498bfc
    const float dzf = (float)((ld)p2->z - (ld)p1->z);           // FSTP slot E-0x4 0x00498c06
    const float dyf = (float)((ld)p2->y - (ld)p1->y);           // FSTP slot E-0x8 0x00498c22
    const ld t_x = ((ld)box[2] - (ld)p1->x) / (ld)dxf;          // FDIV 0x00498c00 (maxX loaded 0x00498bd3), stays 80-bit
    const float t_zf = (float)(((ld)box[1] - (ld)p1->z) / (ld)dzf); // FDIV 0x00498c0a, FSTP [E+4] 0x00498c12
    bool ok;
    if (t_x > (ld)t_zf) {                                       // 0x00498c16 FCOMP + 0x00498c26 TEST AH,0x41 + JNE 0x00498d2e
        out1->x = box[2];                                       // 0x00498c41 (the maxX value loaded 0x00498bd3)
        out1->y = (float)(t_x * (ld)dyf + (ld)p1->y);           // 0x00498c46
        const ld z1 = t_x * (ld)dzf + (ld)p1->z;                // the live 80-bit value (FST does not pop)
        out1->z = (float)z1;                                    // FST 0x00498c4c
        ok = (z1 >= (ld)box[1]) && !(z1 > (ld)box[3]);          // 0x00498c4f FCOM minZ + TEST AH,1 + JNE / 0x00498c59 FCOMP maxZ + TEST AH,0x41 + JE
    } else {                                                    // 0x00498d2e
        const float x1 = (float)((ld)t_zf * (ld)dxf + (ld)p1->x); // x87expr 0x00498d50 (t_z FLOAT reload * dx FLOAT)
        out1->x = x1;
        out1->z = box[1];                                       // 0x00498d59 (the [E+8] minZ stash, 0x00498bf3)
        out1->y = (float)((ld)t_zf * (ld)dyf + (ld)p1->y);      // 0x00498d5c (store order x, z, y)
        ok = (x1 >= (ld)box[0]) && !(x1 > (ld)box[2]);          // 0x00498c6a FLD [EAX] + 0x00498c6c FCOM minX + TEST AH,1 + JNE / 0x00498c75 FCOMP maxX + TEST AH,0x41 + JE
    }
    if (!ok) return 0;                                          // 0x00498c86 FSTP ST0 / 0x00498c88 XOR EAX,EAX / RET 0x00498c8e-0x00498c91
    const ld t2x = ((ld)box[0] - (ld)p1->x) / (ld)dxf;          // 0x00498c94 FLD box[0], 0x00498c9b FSUB, FDIV 0x00498caa
    const float t2z = (float)(((ld)box[3] - (ld)p1->z) / (ld)dzf); // 0x00498ca1-0x00498cb0 (maxZ from the [E+4] stash), FSTP [E+0xc] 0x00498cb8
    if (!(t2x >= (ld)t2z)) {                                    // 0x00498cbc FCOMP + 0x00498cc2 TEST AH,0x1 + JE 0x00498cf2 (GE ordered takes the z arm; LT-or-NaN falls through)
        out2->x = box[0];                                       // 0x00498cd9 (the minX value itself)
        out2->y = (float)(t2x * (ld)dyf + (ld)p1->y);           // 0x00498cde
        out2->z = (float)(t2x * (ld)dzf + (ld)p1->z);           // 0x00498ce4 (store order x, y, z)
    } else {                                                    // 0x00498cf2
        out2->x = (float)((ld)t2z * (ld)dxf + (ld)p1->x);       // 0x00498d14 (t2z reloaded from [E+0xc], fmuls dx float)
        out2->z = box[3];                                       // 0x00498d1d (the [E+4] maxZ stash, 0x00498c9d)
        out2->y = (float)((ld)t2z * (ld)dyf + (ld)p1->y);       // 0x00498d20 (store order x, z, y)
    }
    return 1;                                                   // 0x00498ce7 (x-arm) / 0x00498d23 (z-arm)
}
RE_REPLACE_SIG(0x00498bd0, HF_LineClip_26, "heightfield", "83ec0cd941");
