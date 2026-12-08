// Heightfield grids (terrain / floatstone height maps) - Milestone 81 rebuild.
// Layouts from the asm of 0x00495490 (base ctor), 0x004971c0..0x00497ef0.
// Class names follow the AI catalog (part_05-06-07); the offsets are asm-checked.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "../core/re.h"
#include "../data/globals.h"
#include "x87.h"
#include "mathtypes.h"   // Vec3f - CHeightfieldGrid_GetGridPointWorldPos out arg (I90 chunk 2)

#define HF_VTBL_BASE   0x0053cdf8 // CHeightfieldGrid (set by the base ctor 0x00495490)
#define HF_VTBL_TOP    0x0053ce28 // CTopHeightfieldGrid
#define HF_VTBL_BOTTOM 0x0053ce58 // CBottomHeightfieldGrid

struct CHeightfieldGrid {
    void *vtbl;           // +0x00
    int type;             // +0x04  1 base, 2 top, 3 bottom
    float minX;           // +0x08
    float minY;           // +0x0c  lowest height seen
    float minZ;           // +0x10
    float maxX;           // +0x14
    float maxY;           // +0x18  highest height seen
    float maxZ;           // +0x1c
    float offX;           // +0x20
    float offZ;           // +0x24
    float cellSize;       // +0x28
    float invCellSize;    // +0x2c
    float unk_30;         // +0x30
    float unk_34;         // +0x34
    int width;            // +0x38  cells in X
    int depth;            // +0x3c  cells in Z
    float *heights;       // +0x40  width*depth floats (uncompressed form)
    float unk_44[4];      // +0x44..+0x50
    uint32_t unk_54;      // +0x54
    uint32_t unk_58;      // +0x58
    uint8_t *packed;      // +0x5c  width*depth bytes (compressed form)
    float packScale;      // +0x60  height = byte * packScale + minY
    int isPacked;         // +0x64
};
static_assert(offsetof(CHeightfieldGrid, type) == 0x04, "hf");
static_assert(offsetof(CHeightfieldGrid, minY) == 0x0c, "hf");
static_assert(offsetof(CHeightfieldGrid, maxY) == 0x18, "hf");
static_assert(offsetof(CHeightfieldGrid, offX) == 0x20, "hf");
static_assert(offsetof(CHeightfieldGrid, invCellSize) == 0x2c, "hf");
static_assert(offsetof(CHeightfieldGrid, width) == 0x38, "hf");
static_assert(offsetof(CHeightfieldGrid, depth) == 0x3c, "hf");
static_assert(offsetof(CHeightfieldGrid, heights) == 0x40, "hf");
static_assert(offsetof(CHeightfieldGrid, unk_54) == 0x54, "hf");
static_assert(offsetof(CHeightfieldGrid, packed) == 0x5c, "hf");
static_assert(offsetof(CHeightfieldGrid, packScale) == 0x60, "hf");
static_assert(offsetof(CHeightfieldGrid, isPacked) == 0x64, "hf");

// Virtual slots (thiscall, called as CALL [vtbl+n] in the asm).
typedef void(__thiscall *HF_SetHeightFn)(CHeightfieldGrid *self, int x, int z, float h); // +0x08
typedef ld(__thiscall *HF_GetHeightFn)(CHeightfieldGrid *self, int x, int z);            // +0x10
static inline HF_SetHeightFn HF_VSetHeight(CHeightfieldGrid *g) { return ((HF_SetHeightFn *)g->vtbl)[0x08 / 4]; }
static inline HF_GetHeightFn HF_VGetHeight(CHeightfieldGrid *g) { return ((HF_GetHeightFn *)g->vtbl)[0x10 / 4]; }
// Slots +0x1c/+0x20/+0x24/+0x28 = WriteHeader/ReadHeader/WriteData/ReadData, used by
// CHeightfieldGrid_SaveToStream 0x00495620 (CALL [EAX+0x1c]/[EDX+0x24], RET 4) and
// ..._LoadFromStream 0x00495650 ([EAX+0x20]/[EDX+0x28]). Stream arg is the object the
// modelmgr.cpp vtable view passes (CVirtualFile *). (I92 chunk 3, P080e, asm read.)
typedef struct CHeightfieldGridVtable {
    void *slot_00;
    void *slot_04;
    void *slot_08;                    // HF_SetHeightFn
    void *slot_0c;
    void *slot_10;                    // HF_GetHeightFn
    void *slot_14;
    void *slot_18;
    int (__attribute__((thiscall)) *WriteHeader)(void *self, void *stream); // +0x1c RET 4
    int (__attribute__((thiscall)) *ReadHeader)(void *self, void *stream);  // +0x20 RET 4
    int (__attribute__((thiscall)) *WriteData)(void *self, void *stream);   // +0x24 RET 4
    int (__attribute__((thiscall)) *ReadData)(void *self, void *stream);    // +0x28 RET 4
} CHeightfieldGridVtable;
static_assert(offsetof(CHeightfieldGridVtable, WriteHeader) == 0x1c, "hfv");
static_assert(offsetof(CHeightfieldGridVtable, ReadHeader) == 0x20, "hfv");
static_assert(offsetof(CHeightfieldGridVtable, WriteData) == 0x24, "hfv");
static_assert(offsetof(CHeightfieldGridVtable, ReadData) == 0x28, "hfv");

// Grid ray iterator (Bresenham walk over cells), the same 0x38-byte object as
// scenevis.h's CVisRayIter: RayIter_Init 0x00495f50 writes +0x00..+0x34 and
// RayIter_NextCell 0x00496000 steps it (both rebuilt in world.cpp:21442/21486).
// Users: the heightfield vtable +0x18 bodies 0x00495840 (heightfield.cpp) and
// 0x00497700, and the SceneVis rasterizer.
struct CHeightfieldRayIter {
    int startX;           // +0x00
    int startZ;           // +0x04
    int unk_08[4];        // +0x08..+0x14
    int dx;               // +0x18  |cells| in X
    int dz;               // +0x1c  |cells| in Z
    int unk_20[2];        // +0x20..+0x24
    int err;              // +0x28  Bresenham error term
    int curX;             // +0x2c
    int curZ;             // +0x30
    int step;             // +0x34
};
static_assert(offsetof(CHeightfieldRayIter, dx) == 0x18, "ray");
static_assert(offsetof(CHeightfieldRayIter, err) == 0x28, "ray");
static_assert(offsetof(CHeightfieldRayIter, curX) == 0x2c, "ray");
static_assert(offsetof(CHeightfieldRayIter, step) == 0x34, "ray");

// Pure part of 0x00497ef0: Bresenham start error = minor - major/2 (signed /2: CDQ;SUB;SAR).
static inline int HF_RayInitErr(int dx, int dz) { return dx > dz ? dz - dx / 2 : dx - dz / 2; }

// ---- original functions called by this batch ----
// 0x00495490: thiscall(5 dwords: the bounds/cell-size floats, passed through), RET 0x14.
#define HF_BaseCtor RE_FUNC(CHeightfieldGrid *(__thiscall *)(CHeightfieldGrid *, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t), 0x00495490)
// 0x00523220: SmartHeap free (cdecl).
#define Mem_Free crt_free  // M124i bridge (was RE_FUNC at 0x00523220)
// 0x005230f0: CRT malloc (cdecl; used by the base ctor 0x00495490, I92 chunk 3).
#ifndef CRT_malloc
#define CRT_malloc crt_malloc  // M124i bridge (was RE_FUNC at 0x005230f0)
#endif
// 0x00528e70: CRT ceil (cdecl double, result in ST0).
#define CRT_ceil crt_floor  // M124i bridge (was RE_FUNC at 0x00528e70)
// HF_kZero (0x0053cde0, the 0.0f the height loops compare against) and HF_kCellBias
// (0x0053cde8, double before ceil() in the world->cell conversion) are in
// src/data/globals.h (D6).
// 0x0053cdd4 = 0.5f, 0x0053cddc = 1.0f (read via Ghidra read_memory 0x0053cdc0 THIS
// session; used by the base ctor 0x00495490, I92 chunk 3).
// Total bytes of heightfield float arrays malloc'ed by base ctors:
// MOV ECX,[0x005b73e0]; LEA EDX,[ECX + depth*width*4]; MOV [0x005b73e0],EDX
// (004955f8-00495603, I92 chunk 3 asm read).

// ---- rebuilt (Milestone 81) ----
__attribute__((thiscall)) void HF_OffsetNonZeroHeights(CHeightfieldGrid *self, float delta);
__attribute__((thiscall)) CHeightfieldGrid *HF_TopScalarDtor(CHeightfieldGrid *self, unsigned int flags);
__attribute__((thiscall)) CHeightfieldGrid *HF_TopCtor(CHeightfieldGrid *self, uint32_t a1, uint32_t a2, uint32_t a3, uint32_t a4, uint32_t a5);
__attribute__((thiscall)) CHeightfieldGrid *HF_BottomCtorDefault(CHeightfieldGrid *self);
__attribute__((thiscall)) CHeightfieldGrid *HF_BottomCtor(CHeightfieldGrid *self, uint32_t a1, uint32_t a2, uint32_t a3, uint32_t a4, uint32_t a5);
__attribute__((thiscall)) int HF_BottomContainsPoint(CHeightfieldGrid *self, const float *pt, int *outX, int *outZ);
// ---- rebuilt (I92 chunk 3 / M080b_reply P080e, P080f): base-class dtor/ctor/streams ----
__attribute__((thiscall)) CHeightfieldGrid *CHeightfieldGrid_scalar_deleting_dtor(CHeightfieldGrid *self, uint32_t flags);
__attribute__((thiscall)) CHeightfieldGrid *CHeightfieldGrid_Ctor(CHeightfieldGrid *self, float minX, float minZ, float maxX, float maxZ, float cellSize);
__attribute__((thiscall)) int CHeightfieldGrid_SaveToStream(CHeightfieldGrid *self, void *stream);
__attribute__((thiscall)) int CHeightfieldGrid_LoadFromStream(CHeightfieldGrid *self, void *stream);
__attribute__((thiscall)) int CHeightfieldGrid_IsPointBelowSurface(CHeightfieldGrid *self, const Vec3f *pt, int32_t *outGx, int32_t *outGz);
__attribute__((thiscall)) void HF_RayIterReset(CHeightfieldRayIter *self);

// ---- rebuilt (I90 chunk 2 / M078_reply): grid <-> world coordinate helpers ----
// The originals leave the UNROUNDED 80-bit x87 result in ST0 (no FSTP in the
// function), so these return long double; see heightfield.cpp for the asm.
__attribute__((thiscall)) ld CHeightfieldGrid_GridXToWorldX(CHeightfieldGrid *self, int32_t gridX);
__attribute__((thiscall)) ld CHeightfieldGrid_GridZToWorldZ(CHeightfieldGrid *self, int32_t gridZ);
__attribute__((thiscall)) void CHeightfieldGrid_GetGridPointWorldPos(CHeightfieldGrid *self, int32_t gridX, int32_t gridZ, Vec3f *outPos);
