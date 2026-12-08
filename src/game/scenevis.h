// Stratosphere rebuild - Milestone I10 chunk 1: scene visibility manager, static-prop
// cell map and terrain-mesh normal builder (reply M030, original source file "sky").
//
// All layouts and offsets below were checked against decomp/strat_all.asm in session
// 27 (2026-10-28), via the function bodies 0x004daa10..0x004db790 (this chunk).
// Shared types Vec3 (mathtypes.h) and CDynArray (containers.h) are NOT redefined here.
//
// The file-manager / virtual-file classes of the SAME reply (0x004db930..0x004dc0c0)
// are a later I10 chunk and go into vfs.cpp/vfs.h.
#pragma once

#include <stddef.h>
#include <stdint.h>
#include "../core/re.h"
#include "mathtypes.h"  // Vec3
#include "containers.h" // CDynArray
#include "shared_structs.h" // H2 (session 186): D3DExecuteBufferDescRaw - one definition there

struct CGroundTileCell; // defined in world.h; only used through CGroundTileCell **
                        // below (member m_pRows18, tile-grid row array)

#pragma pack(push, 1)

// ----------------------------------------------------------------------------
// One object queued into a visibility cell (asm 0x004daa10: node pool element is
// 12 bytes - LEA EDX,[EDX+EDX*2] then *4; +0x04 dispatches on 2/3/else in
// 0x004daac0; +0x08 next pointer).
struct CVisibilityRenderNode {
    void *pObject;                  // +0x00
    int32_t nType;                  // +0x04 (2 = projectile/effect, 3 = model instance, else fortress)
    CVisibilityRenderNode *pNext;   // +0x08
};
static_assert(offsetof(CVisibilityRenderNode, pObject) == 0x00, "CVisibilityRenderNode::pObject");
static_assert(offsetof(CVisibilityRenderNode, nType) == 0x04, "CVisibilityRenderNode::nType");
static_assert(offsetof(CVisibilityRenderNode, pNext) == 0x08, "CVisibilityRenderNode::pNext");
static_assert(sizeof(CVisibilityRenderNode) == 0x0C, "CVisibilityRenderNode size mismatch");

// ----------------------------------------------------------------------------
// Light objects are only touched through vtable slot +0x1C here (asm 0x004dabde:
// `CALL dword ptr [EDX + 0x1c]` with ECX = light, stack = (device, viewport, 1)).
struct CVisibilityLightObjectVtable {
    void *unk_00[7];
    void (__attribute__((thiscall)) *RenderLight)(void *self, void *pD3DDevice, void *pD3DViewport, int32_t flags); // +0x1C
};
static_assert(offsetof(CVisibilityLightObjectVtable, RenderLight) == 0x1C, "CVisibilityLightObjectVtable::RenderLight");

struct CVisibilityLightObject {
    CVisibilityLightObjectVtable *vtable; // +0x00
};

// ----------------------------------------------------------------------------
// Ground tile map sub-object at manager +0xD78. I15 chunk 1 (session 39) verified
// only the fields its functions touch: 0x004d8c09 LEA ECX,[ESI+0xd78] + CALL
// 0x0045f620 (ctor), 0x004d8d30 re-derives ECX = tileMap self and calls
// 0x0045f770/0x0045fc10, and 0x004d9160's ground block uses +0xD78+0x18 as a stack
// arg and ECX = +0xD78+0x64 (= manager+0xDDC) for 0x0045d390/0x004d9960. The map's
// own methods (0x0045f620..0x0045fe10) are a later chunk, so everything else is
// opaque padding.
// I15 chunk 2 (session 40) named the tile range and the mode dword from
// GroundTileMap_MarkTileVisible 0x004da360: `CMP EAX,[ECX+0xc4],2` returns early;
// the range test is minX [ECX] <= x < [ECX+0x8] and minZ [ECX+0x4] <= z < [ECX+0xc]
// (JL / JGE => min inclusive, max exclusive), and the visible-set call is
// `ADD ECX,0x64; CALL 0x0045d3e0` with (x-minX, z-minZ, flag).
struct CGroundTileMap {
    int32_t  m_nMinX;         // +0x00 (0x004da36e MOV EDI,[ECX])
    int32_t  m_nMinZ;         // +0x04 (0x004da37d MOV ESI,[ECX+0x4])
    int32_t  m_nMaxX;         // +0x08 exclusive (0x004da378 CMP EDX,[ECX+0x8]; JGE)
    int32_t  m_nMaxZ;         // +0x0c exclusive (0x004da388 CMP EAX,[ECX+0xc]; JGE)
    int32_t  m_nWidth;        // +0x10 tile-grid width in cells (ctor 0x0045f620 zeroes it)
    int32_t  m_nHeight;       // +0x14 tile-grid height in rows (loop bound of the row frees
                              //   in 0x0045f6f0 / 0x0045fe10, asm THIS session)
    CGroundTileCell **m_pRows18; // +0x18 tile-cell row array (CGroundTileCell *rows[y],
                              //   filled by GroundTileMap_Ctor 0x0045f620; freed by
                              //   0x0045f6f0/0x0045fe10; indexed in 0x0045fe90/0x004600a0;
                              //   first stack arg to 0x004d9960: EBP+0xd90)
    int32_t  m_nFlag1C;     // +0x1C != 0 -> 0x0045fe90 forces render states 0x11/0x12
                              //   on and restores them to 2 at the end (asm THIS session
                              //   0x0045feaa/0x00460063). Written by
                              //   GroundTileMap_InitAndLoadMask 0x0045f770: 0x0045f84a zeroes
                              //   it, 0x0045f86e = (GetCaps hal-desc dword +0x84 & ~1) != 0
                              //   when the device caps test at 0x0045f858 passes (asm
                              //   THIS session).
    int32_t  m_nFlag20;     // +0x20 mask-loaded flag: 0x0045f770 stores (mask image data
                              //   != NULL && !ignoreMaskFile arg) at 0x0045f9a6; read at
                              //   0x0045fab2 (apply mask per cell) and at the
                              //   0x0045fc19 guard of GroundTileMap_GenerateAndSaveMaskFile
                              //   (asm THIS session)
    char     m_maskName[0x40]; // +0x24 mask file name: built by 0x0045f770 at
                              //   0x0045f8ff (LEA EDX,[EBP+0x24]) through the copy at
                              //   0x0045f97f, and saved as the mask image by 0x0045fdd8
                              //   (asm THIS session)
    uint8_t  m_visSet[0x60];  // +0x64 (GroundVisibleSet "this": 0x0045d390 Clear, 0x004d9960 UpdateLOD,
                              //        0x0045d3e0 AddTileCoord via `ADD ECX,0x64` @0x004da398)
    int32_t  m_nMarkMode;     // +0xC4 (2 = do not mark tiles; 0x004da360 CMP EAX,0x2 JZ)
    uint8_t  m_unkC8[0x18];   // +0xC8
};
static_assert(offsetof(CGroundTileMap, m_nMinX) == 0x00, "CGroundTileMap::m_nMinX");
static_assert(offsetof(CGroundTileMap, m_nMinZ) == 0x04, "CGroundTileMap::m_nMinZ");
static_assert(offsetof(CGroundTileMap, m_nMaxX) == 0x08, "CGroundTileMap::m_nMaxX");
static_assert(offsetof(CGroundTileMap, m_nMaxZ) == 0x0c, "CGroundTileMap::m_nMaxZ");
static_assert(offsetof(CGroundTileMap, m_pRows18) == 0x18, "CGroundTileMap::m_pRows18");
static_assert(offsetof(CGroundTileMap, m_nFlag1C) == 0x1c, "CGroundTileMap::m_nFlag1C");
static_assert(offsetof(CGroundTileMap, m_nWidth) == 0x10, "CGroundTileMap::m_nWidth");
static_assert(offsetof(CGroundTileMap, m_nHeight) == 0x14, "CGroundTileMap::m_nHeight");
static_assert(offsetof(CGroundTileMap, m_nFlag20) == 0x20, "CGroundTileMap::m_nFlag20");
static_assert(offsetof(CGroundTileMap, m_maskName) == 0x24, "CGroundTileMap::m_maskName");
static_assert(offsetof(CGroundTileMap, m_visSet) == 0x64, "CGroundTileMap::m_visSet");
static_assert(offsetof(CGroundTileMap, m_nMarkMode) == 0xc4, "CGroundTileMap::m_nMarkMode");
static_assert(sizeof(CGroundTileMap) == 0xE0, "CGroundTileMap size mismatch");

// ----------------------------------------------------------------------------
// Static-prop cell record in the sorted CDynArray at manager +0x2C (SceneVis_Init
// 0x004d8d30: element size 0x0C - MOV [ESI+8],0xc in the DynArray_Create args;
// +0x08 points into the +0x30 item array; sorted by qsort 0x00528530 with
// comparator 0x004daeb0; key 0x80008000 is the "invalid cell" sentinel).
struct CStaticPropCell {
    int32_t nKey;      // +0x00
    int32_t nCount;    // +0x04
    void  **ppItems;   // +0x08 (slice of manager+0x30; uninitialised on insert)
};
static_assert(offsetof(CStaticPropCell, nKey) == 0x00, "CStaticPropCell::nKey");
static_assert(offsetof(CStaticPropCell, nCount) == 0x04, "CStaticPropCell::nCount");
static_assert(offsetof(CStaticPropCell, ppItems) == 0x08, "CStaticPropCell::ppItems");
static_assert(sizeof(CStaticPropCell) == 0x0C, "CStaticPropCell size mismatch");

// M128-fix-7 (session 314): the qsort comparator at 0x004daeb0 (a LAB_ sub-block: no entry in
// functions.tsv, so check_hooks.py rule (a) forbids a hook and the VA is NOT rebuilt in the
// proxy - the original 5 instructions keep running there).  build/strat_re.exe has no 1998 code
// at that address, so the standalone build passes the rebuilt body (defined once in
// scenevis.cpp under STRAT_STANDALONE); the proxy build passes the raw VA, where the original
// code runs (A/B).  Sorts by the first dword of the 0xc-byte element (CStaticPropCell::nKey,
// SSectorMapEntry::m_sectorKey).
#ifdef STRAT_STANDALONE
int CompareSectorEntries(const void *a, const void *b);
#define k_PropCellCmpFn_004daeb0   ((int (__cdecl *)(const void *, const void *))&CompareSectorEntries)
#define k_SectorMapCmpFn_004daeb0  k_PropCellCmpFn_004daeb0
#else
#define k_PropCellCmpFn_004daeb0   RE_FUNC(int (__cdecl *)(const void *, const void *), 0x004daeb0)
#define k_SectorMapCmpFn_004daeb0  k_PropCellCmpFn_004daeb0
#endif

// Point-set accessors used by SceneVis_Init (asm 0x004d8ef8 CALL [EDI],+0x04 with
// no stack args -> RET 0, and 0x004d8f0a CALL +0x08 with one PUSHed arg, no ADD ESP
// -> RET 4; ECX = the point-set object at CEditorObject+0x128).
typedef int32_t (__attribute__((thiscall)) *PointSet_GetCountFn)(void *self);              // vtable +0x04
typedef int32_t (__attribute__((thiscall)) *PointSet_GetKeyFn)(void *self, int32_t index); // vtable +0x08

// Editor-layer object collected into the tmp pointer array by SceneVis_Init
// (0x004d8eea: MOV EDI,[EAX+0x128] = the point set whose keys feed the cell map).
struct CEditorObject {
    uint8_t m_unk00[0x128];
    void   *m_pPointSet;  // +0x128
};
static_assert(offsetof(CEditorObject, m_pPointSet) == 0x128, "CEditorObject::m_pPointSet");

// Scene entity from the linked list at [0x00574c80] (SceneVis_CullFrustumAndCollect
// 0x004d9160 entity loop, 0x004d9724 block; only fields read there are named).
struct CSceneEntity {
    struct CSceneEntity *pNext;  // +0x00 (loop step; 0x00574c80 = list head)
    uint8_t  m_unk04[0x10];      // +0x04
    uint8_t  m_nFlags14;         // +0x14 (bit0: entity is renderable; TEST byte 0x004d9698)
    uint8_t  m_unk15[0x1E7];     // +0x15
    float    m_fX;               // +0x1FC (0x004d972a/0x004d974b)
    float    m_fZ;               // +0x200 (0x004d9738/0x004d9763)
    uint8_t  m_unk204[0xDC];     // +0x204
    uint32_t m_nFlags2E0;        // +0x2E0 (MOV EAX,[ESI+0x2e0] 0x004d96fe; bit0 set + bit1 clear +
                                 //        not player -> 0x00431660 transform and skip footprint)
    uint8_t  m_unk2E4[0x1934];   // +0x2E4
    float    m_fRadius;          // +0x1C18 (FLD 0x004d9724; footprint corner offsets x+/-r, z+/-r)
    uint8_t  m_unk1C1C[0x4];     // +0x1C1C (rest of the object beyond the radius is unexplored)
};
static_assert(offsetof(CSceneEntity, pNext) == 0x00, "CSceneEntity::pNext");
static_assert(offsetof(CSceneEntity, m_nFlags14) == 0x14, "CSceneEntity::m_nFlags14");
static_assert(offsetof(CSceneEntity, m_fX) == 0x1FC, "CSceneEntity::m_fX");
static_assert(offsetof(CSceneEntity, m_fZ) == 0x200, "CSceneEntity::m_fZ");
static_assert(offsetof(CSceneEntity, m_fRadius) == 0x1C18, "CSceneEntity::m_fRadius");
static_assert(offsetof(CSceneEntity, m_nFlags2E0) == 0x2E0, "CSceneEntity::m_nFlags2E0");

// Stack objects of SceneVis_CullFrustumAndCollect (0x004d9160). The prologue tags the
// 4-point array's vtable fields with 0x0053c1c0 (also restored by GridPoint_Destruct
// 0x004d98d0); the footprint vtable is 0x0053c200 (0x004d9195 region). Packed XZ comes
// from FK_PackPoint 0x004e0150 (stdcall RET 8, low word X / high word Z).
struct CGridPoint {
    void   **vtable;    // +0x00
    int32_t  nPackedXZ; // +0x04
};
static_assert(offsetof(CGridPoint, vtable) == 0x00, "CGridPoint::vtable");
static_assert(sizeof(CGridPoint) == 0x08, "CGridPoint size mismatch");

struct CQuadFootprint {
    void   **vtable;      // +0x00
    int32_t  aCorner[4];  // +0x04 (0x80008000 = unset; added by 0x004d98e0 RET 8)
};
static_assert(offsetof(CQuadFootprint, aCorner) == 0x04, "CQuadFootprint::aCorner");
static_assert(sizeof(CQuadFootprint) == 0x14, "CQuadFootprint size mismatch");

// ----------------------------------------------------------------------------
// One cell of the ground grid. The row table at manager +0x28 is an array of
// row pointers, each row a CVisCell array (0x004dac60 allocates rows*cols dwords;
// 0x004da3b0 indexes it with [rows + (z-minZ)*4] then + (x-minX)*4). Fields from
// SceneVis_ActivateCell 0x004da5b0: `CMP BP,word ptr [EAX]` against the frame
// stamp [0x005bd92c], and `MOV word ptr [EAX + 0x2],CX` with CX = (word)[ESI+0xcf0].
struct CVisCell {
    int16_t  m_nStamp;    // +0x00 last frame this cell was activated
    uint16_t m_nIndex;    // +0x02 index into the +0x6b0 node-head table
};
static_assert(offsetof(CVisCell, m_nStamp) == 0x00, "CVisCell::m_nStamp");
static_assert(offsetof(CVisCell, m_nIndex) == 0x02, "CVisCell::m_nIndex");
static_assert(sizeof(CVisCell) == 0x04, "CVisCell size mismatch");

// 2D Bresenham cell iterator, 0x38 bytes. Layout pinned by the still-original
// constructor 0x00495f50 (RayIter_Init, read in full session 40), by
// RayIter_StepWithDiagonal 0x004d9e40 and RayIter_NextCell 0x00496000 (both read
// in full session 40) and by the inlined NextCell copies in SceneVis_RasterizeQuad
// 0x004d9990. Init(x0,z0,x1,z1) stores: +0x00 x0, +0x04 z0, +0x08 x1, +0x0c z1,
// +0x10 x1-x0, +0x14 z1-z0, +0x18 2*|x1-x0|, +0x1c 2*|z1-z0|, +0x20 sx (+/-1),
// +0x24 sz, +0x28 err = (2|dx| > 2|dz|) ? 2|dz| - |dx| : 2|dx| - |dz| (0x00495fc5
// JLE picks the second form; the halving is SAR of the doubled value, 0x00495fd3 /
// 0x00495fee), +0x2c cx = x0, +0x30 cz = z0, +0x34 started = 0. The steps compare
// +0x18 against +0x1c for the major axis (JLE => z-major when 2|dx| <= 2|dz|),
// test cx/+0x08 (x-major) or cz/+0x0c (z-major) for the end cell, and never read
// +0x00/+0x04/+0x10/+0x14 - those are write-only for these two walkers.
struct CVisRayIter {
    int32_t m_nStartX;     // +0x00 x0 from Init
    int32_t m_nStartZ;     // +0x04 z0 from Init
    int32_t m_nEndX;       // +0x08 x1 from Init (end test of the x-major branch)
    int32_t m_nEndZ;       // +0x0c z1 from Init (end test of the z-major branch)
    int32_t m_nDeltaX;     // +0x10 x1-x0 (signed; not read by 0x00496000/0x004d9e40)
    int32_t m_nDeltaZ;     // +0x14 z1-z0 (signed; not read by 0x00496000/0x004d9e40)
    int32_t m_nAbs2DX;     // +0x18 2*|x1-x0| (major-axis test, err term subtracted)
    int32_t m_nAbs2DZ;     // +0x1c 2*|z1-z0|
    int32_t m_nSx;         // +0x20 +1/-1
    int32_t m_nSz;         // +0x24 +1/-1
    int32_t m_nErr;        // +0x28 Bresenham error term
    int32_t m_nCx;         // +0x2c current cell x
    int32_t m_nCz;         // +0x30 current cell z
    int32_t m_nStarted;    // +0x34 "first step already taken" flag
};
static_assert(offsetof(CVisRayIter, m_nEndX) == 0x08, "CVisRayIter::m_nEndX");
static_assert(offsetof(CVisRayIter, m_nEndZ) == 0x0c, "CVisRayIter::m_nEndZ");
static_assert(offsetof(CVisRayIter, m_nAbs2DX) == 0x18, "CVisRayIter::m_nAbs2DX");
static_assert(offsetof(CVisRayIter, m_nAbs2DZ) == 0x1c, "CVisRayIter::m_nAbs2DZ");
static_assert(offsetof(CVisRayIter, m_nSx) == 0x20, "CVisRayIter::m_nSx");
static_assert(offsetof(CVisRayIter, m_nSz) == 0x24, "CVisRayIter::m_nSz");
static_assert(offsetof(CVisRayIter, m_nErr) == 0x28, "CVisRayIter::m_nErr");
static_assert(offsetof(CVisRayIter, m_nCx) == 0x2c, "CVisRayIter::m_nCx");
static_assert(offsetof(CVisRayIter, m_nCz) == 0x30, "CVisRayIter::m_nCz");
static_assert(offsetof(CVisRayIter, m_nStarted) == 0x34, "CVisRayIter::m_nStarted");
static_assert(sizeof(CVisRayIter) == 0x38, "CVisRayIter size mismatch");

// Static prop referenced from the sorted cell array at manager +0x2c and the
// pointer array at +0x30 (prop loops of 0x004da5b0 @0x004da6cd..0x004da780 and
// 0x004da7d0 @0x004da867..0x004da90e, both read this session): skip when +0x168
// bit0 is set; +0x138 holds the last frame stamp; +0x1ac is an optional light
// pointer collected into manager +0xcf4; the object queued into a type-3 render
// node is the embedded instance at prop +0x50 (`ADD ECX,0x50` @0x004da76f).
struct CStaticProp {
    uint8_t  m_unk00[0x50];   // +0x00
    uint8_t  m_inst50[4];     // +0x50 render object (node pObject = this prop + 0x50)
    uint8_t  m_unk54[0xE4];   // +0x54
    int32_t  m_nStamp138;     // +0x138 (CMP [EAX+0x138] @0x004da6e0 / 0x004da876)
    uint8_t  m_unk13C[0x2C];  // +0x13C
    uint8_t  m_nFlags168;     // +0x168 bit0 = skip (TEST byte ptr [EAX+0x168],0x1 @0x004da6cf)
    uint8_t  m_unk169[0x43];  // +0x169
    void    *m_pLight1AC;     // +0x1ac (MOV ECX,[EAX+0x1ac] @0x004da6fd / 0x004da893)
};
static_assert(offsetof(CStaticProp, m_inst50) == 0x50, "CStaticProp::m_inst50");
static_assert(offsetof(CStaticProp, m_nStamp138) == 0x138, "CStaticProp::m_nStamp138");
static_assert(offsetof(CStaticProp, m_nFlags168) == 0x168, "CStaticProp::m_nFlags168");
static_assert(offsetof(CStaticProp, m_pLight1AC) == 0x1ac, "CStaticProp::m_pLight1AC");

// ----------------------------------------------------------------------------
// CSceneVisibilityManager - the global scene-vis object. Offsets from the loads in
// 0x004daa10 (+0x6AC node-pool count, +0x6B0 cell heads, +0xAC 12-byte node pool),
// 0x004daac0 (+0x10/+0x14/+0x18/+0x1C bounds - read in 0x004dac60, +0x28 cell grid,
// +0xCF0 visible-cell count, +0xCF4 visible-light array, +0xD74 light count,
// +0xD78 ground-tile map "this", +0xE58 scene render queue "this").
struct CSceneVisibilityManager {
    // "bounds cleared" sentinels: SceneVis_Construct 0x004d8c35..4d8c48 and
    // SceneVis_Destroy write these four; the +0x10..+0x1C block gets real values.
    int32_t m_nInvalidMinX;                         // +0x00 (0x7fff)
    int32_t m_nInvalidMinZ;                         // +0x04 (0x7fff)
    int32_t m_nInvalidMaxX;                         // +0x08 (-0x8000 = 0xffff8000)
    int32_t m_nInvalidMaxZ;                         // +0x0C (-0x8000)
    int32_t m_nMinX;                                // +0x10
    int32_t m_nMinZ;                                // +0x14
    int32_t m_nMaxX;                                // +0x18
    int32_t m_nMaxZ;                                // +0x1C
    int32_t m_nMinX2;                               // +0x20 (0x004d8d7b: same packed min as +0x10)
    int32_t m_nMinZ2;                               // +0x24 (0x004d8d80: same packed min as +0x14)
    CVisCell **m_ppCellGrid;                        // +0x28 row table (0x004dac60); row z holds cells
                                                    //       (x - m_nMinX .. ), see SceneVis_GetCell 0x004da3b0
    CDynArray *m_pPropCellArray;                    // +0x2C sorted CStaticPropCell array; this dword IS the
                                                    //       CStaticPropCellMap wrapper used by 0x004a3700/0x004dae50
    void **m_ppPropItems;                           // +0x30 CRT_malloc'd editor-object pointer array (grouped runs)
    int32_t m_nPropItemCount;                       // +0x34 element count of the +0x30 array
    float m_fUnk38;                                 // +0x38 (1.0f; ctor MOV 0x3f800000 @0x004d8c4f)
    float m_fUnk3C;                                 // +0x3C (1.0f; 0x004d8c52)
    float m_fUnk40;                                 // +0x40 (5000.0f; ctor MOV 0x459c4000 @0x004d8c5d)
    float m_fScale44;                               // +0x44 = +E, E = 0.5f/sqrt(2.0) (0x004d8cd0; frustum side scales)
    float m_fScale48;                               // +0x48 = +E (0x004d8ce7; Vec3_Scale source at 0x004d9160)
    float m_fScaleNeg4C;                            // +0x4C = -E (0x004d8cec)
    Vec3 m_vCamBasis50;                             // +0x50 (camera basis vector; 0x004d9160 Vec3_MultiplyAdd sources)
    Vec3 m_vCamBasis5C;                             // +0x5C (second basis vector)
    Vec3 m_vCamBasis68;                             // +0x68 (Vec3_Scale source building S1)
    Vec3 m_vCamPos;                                 // +0x74 (camera position; .y negated for the ground-plane rays)
    float m_fUnk80;                                 // +0x80 (5000.0f; ctor 0x004d8c60)
    float m_fFarDist;                               // +0x84 = D = 5000.0f / FSIN(atan2(1,1)) (0x004d8cef)
    float m_fUnk88;                                 // +0x88 = (2.0f - FCOS(a*0.5f)) * (float)D (0x004d8cf5)
    int32_t m_nRowCount;                            // +0x8C __ftol((D - (-32.0f)) * 0.03125f) (0x004d8d00)
    int32_t m_nFrustumMode;                         // +0x90 (0/1/2; stored @0x004d9585, selects ground raster path)
    uint32_t m_nUnk94;                              // +0x94 (0 in ctor 0x004d8d06; first uint arg to 0x004d9960)
    float m_fUnk98;                                 // +0x98 (0 in ctor 0x004d8d0c; last arg to 0x004d9960)
    int32_t m_nActiveMinX;                          // +0x9C (this frame's touched-cell bounds, reset to the
    int32_t m_nActiveMinZ;                          // +0xA0  sentinels at 0x004d95b3 when cells were collected)
    int32_t m_nActiveMaxX;                          // +0xA4
    int32_t m_nActiveMaxZ;                          // +0xA8
    CVisibilityRenderNode m_aNodePool[128];         // +0xAC  (pool index +0x6AC caps growth; bound not seen in this chunk's asm)
    int32_t m_nNodePoolCount;                       // +0x6AC
    CVisibilityRenderNode *m_apCellNodeHeads[400];  // +0x6B0  (indexed by visible-cell index, count +0xCF0)
    int32_t m_nVisibleCellCount;                    // +0xCF0
    CVisibilityLightObject *m_apVisibleLights[32];  // +0xCF4
    int32_t m_nVisibleLightCount;                   // +0xD74
    CGroundTileMap m_groundTileMap;                 // +0xD78  (ECX "this" of 0x0045f620 ctor @0x004d8c09,
                                                    //          0x0045f770/0x0045fc10, and 0x0045fe90 renderer)
    uint8_t m_sceneRenderQueue[0x100];              // +0xE58  (passed as ECX "this" to 0x004c71c0 ctor @0x004d8c1d,
                                                    //          0x004c7820/0x004c7b40)
};
static_assert(offsetof(CSceneVisibilityManager, m_nMinX) == 0x10, "CSceneVisibilityManager::m_nMinX");
static_assert(offsetof(CSceneVisibilityManager, m_nMinZ) == 0x14, "CSceneVisibilityManager::m_nMinZ");
static_assert(offsetof(CSceneVisibilityManager, m_nMaxX) == 0x18, "CSceneVisibilityManager::m_nMaxX");
static_assert(offsetof(CSceneVisibilityManager, m_nMaxZ) == 0x1C, "CSceneVisibilityManager::m_nMaxZ");
static_assert(offsetof(CSceneVisibilityManager, m_nInvalidMinX) == 0x00, "CSceneVisibilityManager::m_nInvalidMinX");
static_assert(offsetof(CSceneVisibilityManager, m_nInvalidMaxX) == 0x08, "CSceneVisibilityManager::m_nInvalidMaxX");
static_assert(offsetof(CSceneVisibilityManager, m_ppCellGrid) == 0x28, "CSceneVisibilityManager::m_ppCellGrid");
static_assert(offsetof(CSceneVisibilityManager, m_nMinX2) == 0x20, "CSceneVisibilityManager::m_nMinX2");
static_assert(offsetof(CSceneVisibilityManager, m_pPropCellArray) == 0x2C, "CSceneVisibilityManager::m_pPropCellArray");
static_assert(offsetof(CSceneVisibilityManager, m_ppPropItems) == 0x30, "CSceneVisibilityManager::m_ppPropItems");
static_assert(offsetof(CSceneVisibilityManager, m_nPropItemCount) == 0x34, "CSceneVisibilityManager::m_nPropItemCount");
static_assert(offsetof(CSceneVisibilityManager, m_fScale44) == 0x44, "CSceneVisibilityManager::m_fScale44");
static_assert(offsetof(CSceneVisibilityManager, m_vCamBasis50) == 0x50, "CSceneVisibilityManager::m_vCamBasis50");
static_assert(offsetof(CSceneVisibilityManager, m_vCamBasis68) == 0x68, "CSceneVisibilityManager::m_vCamBasis68");
static_assert(offsetof(CSceneVisibilityManager, m_vCamPos) == 0x74, "CSceneVisibilityManager::m_vCamPos");
static_assert(offsetof(CSceneVisibilityManager, m_fFarDist) == 0x84, "CSceneVisibilityManager::m_fFarDist");
static_assert(offsetof(CSceneVisibilityManager, m_nRowCount) == 0x8C, "CSceneVisibilityManager::m_nRowCount");
static_assert(offsetof(CSceneVisibilityManager, m_nFrustumMode) == 0x90, "CSceneVisibilityManager::m_nFrustumMode");
static_assert(offsetof(CSceneVisibilityManager, m_nActiveMinX) == 0x9C, "CSceneVisibilityManager::m_nActiveMinX");
static_assert(offsetof(CSceneVisibilityManager, m_aNodePool) == 0xAC, "CSceneVisibilityManager::m_aNodePool");
static_assert(offsetof(CSceneVisibilityManager, m_nNodePoolCount) == 0x6AC, "CSceneVisibilityManager::m_nNodePoolCount");
static_assert(offsetof(CSceneVisibilityManager, m_apCellNodeHeads) == 0x6B0, "CSceneVisibilityManager::m_apCellNodeHeads");
static_assert(offsetof(CSceneVisibilityManager, m_nVisibleCellCount) == 0xCF0, "CSceneVisibilityManager::m_nVisibleCellCount");
static_assert(offsetof(CSceneVisibilityManager, m_apVisibleLights) == 0xCF4, "CSceneVisibilityManager::m_apVisibleLights");
static_assert(offsetof(CSceneVisibilityManager, m_nVisibleLightCount) == 0xD74, "CSceneVisibilityManager::m_nVisibleLightCount");
static_assert(offsetof(CSceneVisibilityManager, m_groundTileMap) == 0xD78, "CSceneVisibilityManager::m_groundTileMap");
static_assert(offsetof(CSceneVisibilityManager, m_sceneRenderQueue) == 0xE58, "CSceneVisibilityManager::m_sceneRenderQueue");

// ----------------------------------------------------------------------------
// Raw D3D2 execute-buffer plumbing, seen in 0x004dad50/0x004db1d0:
// device vtable +0x18 CreateExecuteBuffer(desc**, out**, outer), +0x20 Execute;
// buffer vtable +0x10 Lock (fills desc.lpData - confirmed by 0x004db257 reading
// [ESP+0x58] = desc+0x10 after CALL [ECX+0x10]), +0x14 Unlock, +0x18 SetExecuteData.
// D3DExecuteBufferDescRaw: ONE definition in src/game/shared_structs.h (H2,
// session 186; 4-byte members only, so the pack(1) region here gives it the
// same 0x14 layout the header asserts).

#include "dx_raw.h"   // D3DExecuteDataRaw: one definition (work log 11.53)
static_assert(sizeof(D3DExecuteDataRaw) == 0x30, "D3DExecuteDataRaw size mismatch");

struct IDirect3DExecuteBufferRaw;
struct IDirect3DExecuteBufferVtable {
    void *QueryInterface;   // +0x00
    void *AddRef;           // +0x04
    void *Release;          // +0x08
    void *Initialize;       // +0x0C
    int32_t (__stdcall *Lock)(IDirect3DExecuteBufferRaw *self, D3DExecuteBufferDescRaw *pDesc);     // +0x10
    int32_t (__stdcall *Unlock)(IDirect3DExecuteBufferRaw *self);                                   // +0x14
    int32_t (__stdcall *SetExecuteData)(IDirect3DExecuteBufferRaw *self, D3DExecuteDataRaw *pData); // +0x18
};
static_assert(offsetof(IDirect3DExecuteBufferVtable, Lock) == 0x10, "IDirect3DExecuteBufferVtable::Lock");
static_assert(offsetof(IDirect3DExecuteBufferVtable, Unlock) == 0x14, "IDirect3DExecuteBufferVtable::Unlock");
static_assert(offsetof(IDirect3DExecuteBufferVtable, SetExecuteData) == 0x18, "IDirect3DExecuteBufferVtable::SetExecuteData");

struct IDirect3DExecuteBufferRaw {
    IDirect3DExecuteBufferVtable *vtable;
};

struct IDirect3DDeviceRaw;
struct IDirect3DDeviceVtable {
    void *QueryInterface;       // +0x00
    void *AddRef;               // +0x04
    void *Release;              // +0x08
    void *Initialize;           // +0x0C
    void *GetCaps;              // +0x10
    void *SwapTextureHandles;   // +0x14
    int32_t (__stdcall *CreateExecuteBuffer)(IDirect3DDeviceRaw *self, D3DExecuteBufferDescRaw *pDesc, IDirect3DExecuteBufferRaw **ppBuf, void *pUnkOuter); // +0x18
    void *GetStats;             // +0x1C
    int32_t (__stdcall *Execute)(IDirect3DDeviceRaw *self, IDirect3DExecuteBufferRaw *pBuf, void *pViewport, uint32_t dwFlags); // +0x20
};
static_assert(offsetof(IDirect3DDeviceVtable, CreateExecuteBuffer) == 0x18, "IDirect3DDeviceVtable::CreateExecuteBuffer");
static_assert(offsetof(IDirect3DDeviceVtable, Execute) == 0x20, "IDirect3DDeviceVtable::Execute");

struct IDirect3DDeviceRaw {
    IDirect3DDeviceVtable *vtable;
};

// ----------------------------------------------------------------------------
// Prop-cell wrapper: 0x004dae50 starts with `MOV EAX,[ECX]` - ECX is NOT the
// CDynArray, it is a one-dword wrapper holding it (digest 12.4 confirmed here:
// call sites pass `LEA ECX,[ESI+0x2c]` inside the visibility manager).
struct CStaticPropCellMap {
    CDynArray *m_pCellArray; // +0x00
};
static_assert(sizeof(CStaticPropCellMap) == 0x04, "CStaticPropCellMap size mismatch");

// Execute-buffer handle validated by a magic value at +0x04 (0x004db048 MOV EDI,
// 0x12345678; mismatch + non-NULL pointer -> FatalErrorBox "Attempted to access an
// invalid execute buffer pointer" @0x005588bc and NULL).
struct ValidatedExecuteBufferHandle {
    IDirect3DExecuteBufferRaw *pExecBuf; // +0x00
    uint32_t dwMagic;                    // +0x04 (0x12345678)
};
static_assert(sizeof(ValidatedExecuteBufferHandle) == 0x08, "ValidatedExecuteBufferHandle size mismatch");

// Span record of the triangle extractor: 0x004db2c0 loads [EAX] (tri count) and
// [EAX+4] (byte offset); element stride is 12 via LEA [EAX+EAX*2]? no - GetElementPtr
// uses the CDynArray's own nElemSize; the record fields below are the two dwords read.
struct TriangleSpanEntry {
    int32_t nTriCount;      // +0x00
    int32_t nByteOffset;    // +0x04
};
static_assert(sizeof(TriangleSpanEntry) == 0x08, "TriangleSpanEntry size mismatch");

// Raw D3DTriangle: 8 bytes (0x004db2c0 reads two dwords per triangle, stride *8 at
// 0x004db2c3 LEA ECX,[EDX+EBX*0x8]); v1 = low word of first dword, v2 second word
// ([ESP+0x36]), v3 low word of second dword, +6 flags word.
struct D3DTriangleRaw {
    uint16_t v1;     // +0x00
    uint16_t v2;     // +0x02
    uint16_t v3;     // +0x04
    uint16_t wFlags; // +0x06
};
static_assert(sizeof(D3DTriangleRaw) == 0x08, "D3DTriangleRaw size mismatch");

// ----------------------------------------------------------------------------
// Terrain-mesh normal builder (0x004db040/0x004db140/0x004db1d0/0x004db790).
// +0x44 and +0x58 are the inlined CD3DExecuteBufferInspector and
// CD3DExecuteBufferTriangleExtractor sub-objects (constructed in place by
// 0x004c8030/0x004c83a0; the inspector 5-dword layout is documented in
// src/game/renderqueue.cpp:545+). The reply's field comments map them to the
// sub-object offsets: +0x44 inspector +0x00, +0x48 = insp+0x04 etc.
struct CTerrainMeshNormalBuilder {
    uint32_t m_matWorld[16];                    // +0x00 (model-inst +0x90 ptr +0x0E, 16 dwords)
    int32_t m_bVerticesCached;                  // +0x40
    IDirect3DExecuteBufferRaw *m_pInspExecBuf;  // +0x44 (inspector +0x00)
    uint32_t m_nVertexOffset;                   // +0x48 (inspector +0x04)
    int32_t m_nVertexCount;                     // +0x4C (inspector +0x08)
    uint32_t m_unk50;                           // +0x50 (inspector +0x0C)
    uint32_t m_unk54;                           // +0x54 (inspector +0x10)
    IDirect3DExecuteBufferRaw *m_pExtrExecBuf;  // +0x58 (extractor +0x00)
    int32_t m_nTotalTriangles;                  // +0x5C (extractor +0x04)
    CDynArray *m_pSpanArray;                    // +0x60 (extractor +0x08)
    int32_t m_nLockCount;                       // +0x64 (extractor +0x0C)
    void *m_pLockedData;                        // +0x68 (extractor +0x10)
    CDynArray *m_pVertexPtrArray;               // +0x6C array of Vec3* (elem size 4)
    int32_t m_bOwnsElements;                    // +0x70
    Vec3 *m_pCachedVertices;                    // +0x74 allocated at -4 header = count (new[])
};
static_assert(offsetof(CTerrainMeshNormalBuilder, m_matWorld) == 0x00, "CTerrainMeshNormalBuilder::m_matWorld");
static_assert(offsetof(CTerrainMeshNormalBuilder, m_bVerticesCached) == 0x40, "CTerrainMeshNormalBuilder::m_bVerticesCached");
static_assert(offsetof(CTerrainMeshNormalBuilder, m_pInspExecBuf) == 0x44, "CTerrainMeshNormalBuilder::m_pInspExecBuf");
static_assert(offsetof(CTerrainMeshNormalBuilder, m_nVertexCount) == 0x4C, "CTerrainMeshNormalBuilder::m_nVertexCount");
static_assert(offsetof(CTerrainMeshNormalBuilder, m_pExtrExecBuf) == 0x58, "CTerrainMeshNormalBuilder::m_pExtrExecBuf");
static_assert(offsetof(CTerrainMeshNormalBuilder, m_nTotalTriangles) == 0x5C, "CTerrainMeshNormalBuilder::m_nTotalTriangles");
static_assert(offsetof(CTerrainMeshNormalBuilder, m_pSpanArray) == 0x60, "CTerrainMeshNormalBuilder::m_pSpanArray");
static_assert(offsetof(CTerrainMeshNormalBuilder, m_nLockCount) == 0x64, "CTerrainMeshNormalBuilder::m_nLockCount");
static_assert(offsetof(CTerrainMeshNormalBuilder, m_pLockedData) == 0x68, "CTerrainMeshNormalBuilder::m_pLockedData");
static_assert(offsetof(CTerrainMeshNormalBuilder, m_pVertexPtrArray) == 0x6C, "CTerrainMeshNormalBuilder::m_pVertexPtrArray");
static_assert(offsetof(CTerrainMeshNormalBuilder, m_bOwnsElements) == 0x70, "CTerrainMeshNormalBuilder::m_bOwnsElements");
static_assert(offsetof(CTerrainMeshNormalBuilder, m_pCachedVertices) == 0x74, "CTerrainMeshNormalBuilder::m_pCachedVertices");
static_assert(sizeof(CTerrainMeshNormalBuilder) == 0x78, "CTerrainMeshNormalBuilder size mismatch");

#pragma pack(pop)

// ---- This chunk's rebuilt functions (conventions verified in asm, session 27) ----
CVisibilityRenderNode *__attribute__((thiscall)) CSceneVisibilityManager_AllocateRenderNodeInCell(CSceneVisibilityManager *self, int32_t cellIdx); // 0x004daa10, RET 4
void __attribute__((stdcall)) Vec3_Scale(const Vec3 *v, float scale, Vec3 *out);       // 0x004daa60, RET 0xc
void __attribute__((stdcall)) Vec3_MultiplyAdd(const Vec3 *v, float scale, Vec3 *out); // 0x004daa90, RET 0xc
void __attribute__((thiscall)) CSceneVisibilityManager_RenderVisibleScene(CSceneVisibilityManager *self);          // 0x004daac0, RET 0
int32_t __attribute__((thiscall)) CSceneVisibilityManager_Allocate2DCellGrid(CSceneVisibilityManager *self);       // 0x004dac60, RET 0
void __cdecl RenderDefaultPropMaterialState();                                                        // 0x004dad00, RET 0
int32_t __attribute__((fastcall)) CreateDefaultPropMaterialExecuteBuffer(void *unusedEcx, IDirect3DDeviceRaw *pDevice, uint32_t matHandle); // 0x004dad50, RET 4
void *__attribute__((thiscall)) CStaticPropCellMap_BinarySearchCell(CStaticPropCellMap *self, int32_t key);        // 0x004dae50, RET 4
CTerrainMeshNormalBuilder *__attribute__((thiscall)) CTerrainMeshNormalBuilder_ctor(CTerrainMeshNormalBuilder *self, void *pModelInst, ValidatedExecuteBufferHandle *pExecBufHandle); // 0x004db040, RET 8
void __attribute__((thiscall)) CTerrainMeshNormalBuilder_dtor(CTerrainMeshNormalBuilder *self);      // 0x004db140, RET 0
Vec3 *__attribute__((thiscall)) CTerrainMeshNormalBuilder_ComputeSmoothVertexNormals(CTerrainMeshNormalBuilder *self, int32_t *outVertexCount, const Vec3 *pDefaultNormal); // 0x004db1d0, RET 8
int32_t __attribute__((thiscall)) CTerrainMeshNormalBuilder_CacheMeshVertices(CTerrainMeshNormalBuilder *self);    // 0x004db790, RET 0

// CSceneRenderQueue_Construct lives in renderqueue.cpp:110 (0x004c71c0, thiscall
// RET 0, returns self) but has no header; declared here for SceneVis_Construct
// (0x004d8c1d calls it with ECX = manager+0xe58).
void *__attribute__((thiscall)) CSceneRenderQueue_Construct(void *self);  // 0x004c71c0, RET 0

// ---- I15 chunk 1 (reply M029, asm-verified session 39): manager construct / world
// ---- grid + static-prop init / destroy, the pointer-array helper, and the per-frame
// ---- frustum cull. Global instance 0x005e1590 (constructed from static init 0x004d8b60).
CSceneVisibilityManager *__attribute__((thiscall)) SceneVis_Construct(CSceneVisibilityManager *self);   // 0x004d8c00, RET 0, returns self
int32_t __attribute__((thiscall)) SceneVis_InitWorldGridAndStaticProps(
        CSceneVisibilityManager *self, void *arg0, uint32_t nMaskSource, void *arg2);                   // 0x004d8d30, RET 0xc
int32_t __attribute__((thiscall)) SceneVis_Destroy(CSceneVisibilityManager *self);                      // 0x004d90b0, RET 0
void *__attribute__((fastcall)) DynArray_GetPointerAt(int32_t index, CDynArray *arr);                   // 0x004d9130, RET 0 (ECX=index, EDX=array)
void __attribute__((thiscall)) SceneVis_CullFrustumAndCollect(CSceneVisibilityManager *self);           // 0x004d9160, RET 0

// ---- I15 chunk 2 (reply M029, asm-verified session 40): the ground-grid
// ---- rasterizers, the cell iterator step, and the per-cell activation/binning
// ---- helpers. Every body below was re-read from decomp/strat_all.asm in
// ---- session 40; the CProjectileOrEffect lists binned by 0x004da3e0 are the
// ---- three heads 0x005acc40 / 0x005acc08 / 0x005acbd8 (component.h:217 lists).
struct CProjectileOrEffect;   // defined in component.h (used by 0x004da3e0)

void __attribute__((thiscall)) GridPoint_Destruct(CGridPoint *self);                                   // 0x004d98d0, RET 0
int32_t __attribute__((thiscall)) QuadFootprint_AddWorldCorner(CQuadFootprint *self, float fX, float fZ); // 0x004d98e0, RET 8; EAX = packed corner written, or 0x80008000 untouched (T4 self-test)
CVisibilityRenderNode *__attribute__((thiscall)) SceneVis_AllocNodeForFootprint(
        CSceneVisibilityManager *self, CQuadFootprint *pFootprint);                                    // 0x004da930, RET 4
void __attribute__((thiscall)) GroundVisSet_UpdateLOD(void *self, void *pTileArg, void *p558e08,
        void *p5b7598, uint32_t nArg94, float fArg98);                                                 // 0x004d9960, RET 0x14 (forwarder to 0x0045d4e0)
void __attribute__((thiscall)) SceneVis_RasterizeQuad(CSceneVisibilityManager *self, const CGridPoint *pPts);      // 0x004d9990, RET 4
int32_t __attribute__((thiscall)) RayIter_StepWithDiagonal(CVisRayIter *self, int32_t *pX, int32_t *pZ,
        int32_t *pDiag, int32_t *pDiagX, int32_t *pDiagZ);                                             // 0x004d9e40, RET 0x14
void __attribute__((thiscall)) SceneVis_RasterizeTriangle(CSceneVisibilityManager *self, const CGridPoint *pPts);  // 0x004d9f30, RET 4
void __attribute__((thiscall)) SceneVis_RasterizeSpan(CSceneVisibilityManager *self,
        int32_t x0, int32_t z0, int32_t x1, int32_t z1);                                               // 0x004da120, RET 0x10
void __attribute__((thiscall)) GroundTileMap_MarkTileVisible(CGroundTileMap *self,
        int32_t x, int32_t z, int32_t flag);                                                           // 0x004da360, RET 0xc
CVisCell *__attribute__((thiscall)) SceneVis_GetCell(CSceneVisibilityManager *self, int32_t x, int32_t z);         // 0x004da3b0, RET 8
void __attribute__((thiscall)) SceneVis_BinListIntoCells(CSceneVisibilityManager *self, CProjectileOrEffect *pListHead); // 0x004da3e0, RET 4
void __attribute__((thiscall)) SceneVis_ActivateCell(CSceneVisibilityManager *self, int32_t x, int32_t z);         // 0x004da5b0, RET 8
void __attribute__((thiscall)) SceneVis_BinStaticPropsForCell(CSceneVisibilityManager *self,
        int32_t x, int32_t z, uint32_t nCellIndex);                                                    // 0x004da7d0, RET 0xc
