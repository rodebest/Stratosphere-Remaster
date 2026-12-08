// Rebuilt from strat.exe v1.00: CSceneRenderQueue - the explore-mode per-frame render queue.
// Original source file unknown (asource/explore_world.cpp or similar).
//
// Functions rebuilt (this session):
//   - 0x004c71c0: CSceneRenderQueue_Construct (size 727)
//   - 0x004c74a0: CSceneRenderQueue_Destruct (size 354)
//   - 0x004c7610: CSceneRenderQueue_EnqueueUnitModelInstance (size 524)
//   - 0x004c7820: CSceneRenderQueue_EnqueueFortressMesh (size 202)
//   - 0x004c78f0: CSceneRenderQueue_EnqueueMiscModelInstance (size 579)
//   - 0x004c7b40: CSceneRenderQueue_FlushAndRenderAll (size 971)
//   - 0x004c7f10: CSceneRenderQueue_SortTranslucentListByDepth (size 237)
//   - 0x004c8030: CD3DExecuteBufferInspector_Construct (size 96)
//   - 0x004c8090: CD3DExecuteBufferInspector_Destruct (size 13)
//   - 0x004c80a0: CD3DExecuteBufferInspector_TransformVertex (size 641)
//   - 0x004c8360: CD3DExecuteBufferInspector_GetTransformedVertexPosition (size 63)
//
// Object layout (10 dwords, verified from 0x004c71c0):
//   +0x00  void   *apUnitBuckets[126];     // 0x1f8 bytes, one CDynArray of 4-byte CModelInstance* per unit type
//   +0x04  void   *apMiscBuckets[64];      // 0x100 bytes, one CDynArray of 4-byte CModelInstance* per misc type
//   +0x08  CDynArray *pFortressBucket[4];  // team buckets, elem 4, cap 0x10, grow 4, zero-init
//   +0x18  CDynArray *pUnitPairList;       // {CModelInstance*, int unit type} pairs, elem 8, cap 0x20, grow 8
//   +0x1C  CDynArray *pMiscPairList;       // misc pairs, elem 8, cap 0x40, grow 8
//   +0x20  CDynArray *pSpecialPairList;    // misc pairs with type == 0x3d, elem 8, cap 0x10, grow 4
//   +0x24  int      nTranslucentMode;      // 0 = queue per-bucket; nonzero = use pair lists
//
// CDynArray header (0x18): {pData, nCount, nElemSize, nCapacity, nGrowBy, bZeroInit} - see containers.h.
#include "../core/re.h"
#include "../data/globals.h"
#include "containers.h" // CDynArray (0x18-byte growable array header, Milestone I1)
#include "sky.h"        // CFogTableManager (0x005be600 object) for 0x004d0dd0's fog block;
                        // sky.h includes scenevis.h -> D3DExecuteBufferDescRaw (0x14) for the
                        // Lock desc (modelmgr.h has the same structs - NOT included together)
#include "hud_redraw.h" // Hud_ApplyPendingFullRedraw at the entry of 0x004d0350 (section 5)
#include "cursor.h"     // CSoftwareCursorManager (+0x54/+0x94 writes at 0x004d087e/0x004d0889)
#include <math.h>   // log()/log2() for the pow2 block of 0x004cae90 (004caefd..004caf42)
#include <string.h> // memset in LoadUnit_EnsureDefaultWhiteMaterial + the ddsd zero-fill
#include "x87.h"    // x87_ftol for the animated-texture frame index of 0x004d0dd0 (H3
                    // 2026-11-14); this TU deliberately stays WITHOUT the excess-precision
                    // pragma, like msound.cpp.

struct IDirect3DDeviceRaw; // only as the element type of g_pD3DDevice_5fd48c (scenevis.h defines it)

namespace {

// --- CRT helpers inside strat.exe (cdecl, RET 0) -----------------------------

// CDynArray_InsertAt (0x00409c40): ECX = array, EDX = element ptr, stack = index (-1 = append),
// asm RET 0x4 (verified in savegame.cpp; rebuilt reply M116 canonical).
typedef int(__attribute__((fastcall)) * CDynArray_InsertAtFn)(CDynArray *, const void *, int);
#define CDynArray_InsertAt RE_FUNC(CDynArray_InsertAtFn, 0x00409c40)

// External callees of CSceneRenderQueue (all verified against decomp/asm this session):
// 0x00431660 / 0x00431710: thiscall(CFortress* this), RET 0 - fortress world-transform build /
// rock-mesh render (canonical names Fortress_BuildWorldTransform / Fortress_RenderRockMeshAndShadow).
// 0x004d0dd0 CModelInstance_RenderHierarchical: fastcall(ECX = CModelInstance*, EDX = 1,
//   stack arg 0), RET 4 - render one instance (REBUILD lives in section 3 of this file; the
//   call below goes to the VA and the patched jmp lands on it).
// 0x004d2e10 Mat4_MulAffine: fastcall(ECX = a, EDX = b, stack = out), RET 4 (M061 canonical).
#define Fortress_BuildWorldTransform   RE_FUNC(void(__thiscall *)(void *), 0x00431660) // I109 hook at 0x00431660
#define Fortress_RenderRockMeshAndShadow RE_FUNC(void(__thiscall *)(void *), 0x00431710) // I109 hook at 0x00431710
#define CModelInstance_RenderHierarchical \
    RE_FUNC(int(__attribute__((fastcall)) *)(void *, int, int), 0x004d0dd0) // alias ModelInstance_Render (scenevis.cpp:37 renamed I78; used by CSceneRenderQueue_* below until section 3 loads)
#define Mat4_MulAffine                 RE_FUNC(void(__attribute__((fastcall)) *)(void *, void *, float *), 0x004d2e10)

// FLT_DEPTH_ONE (1.0f at 0x0053d16c, translucent depth divide) and g_RenderState15Value
// (0x005fe218, render state 0x15 argument) live in ../data/globals.h (D3 task).

// 0x00425cb0: fatal error box (cdecl, varargs; PUSH string / CALL / ADD ESP,4 at 0x004c82be).
// Same macro as component.cpp:70 - canonical name for that VA.
#define Stratosphere_FatalErrorBox RE_FUNC(void(__cdecl *)(const char *, ...), 0x00425cb0)
// kStrErrorInExecuteBuffer ("Error in execute buffer", 0x005666bc; PUSH at 0x004c82be) and
// g_pD3DDevice_5fd48c (the D3D device wrapper written by D3DApp_CreateWindowAndDevice /
// D3DApp_CreateD3DDevice, vtable+0x44 loads a 4x4 matrix, 0x004c80a0 case 6) live in
// ../data/globals.h (D3 task).

// Grow the CDynArray one capacity step (realloc + optional zero-fill of the grown tail).
// Mirrors the inlined grow sequence found in 0x004c7610/0x004c7820/0x004c78f0.
static bool DynArray_GrowTail(CDynArray *arr)
{
    if (arr->nCount != arr->nCapacity)
        return true;
    int oldBytes = arr->nElemSize * arr->nCapacity;
    int newBytes = (arr->nCapacity + arr->nGrowBy) * arr->nElemSize;
    void *buf = crt_realloc(arr->pData, newBytes);
    if (!buf)
        return false;
    arr->pData = buf;
    arr->nCapacity += arr->nGrowBy;
    if (arr->bZeroInit) {
        uint8_t *p = (uint8_t *)buf + oldBytes;
        int n = newBytes - oldBytes;
        for (; n >= 4; n -= 4, p += 4) *(uint32_t *)p = 0;
        for (; n; n--, p++) *p = 0;
    }
    return true;
}

// qsort comparator used by 0x004c7f10 (original nested fn at 0x004c8000, asm-checked):
// compares the float at element+4: a<b -> +1, a>b -> -1, equal/NaN -> 0 (descending by depth).
int __cdecl DepthCmpDesc(const void *a, const void *b)
{
    float fa = *(const float *)((const uint8_t *)a + 4);
    float fb = *(const float *)((const uint8_t *)b + 4);
    if (fa < fb) return 1;
    if (fa > fb) return -1;
    return 0;
}

} // anonymous namespace

// ============================================================================
// 0x004c71c0: CSceneRenderQueue_Construct - thiscall(ECX=this), RET 0, returns this.
// Allocates the two bucket-pointer arrays (126 unit + 64 misc, zeroed), four fortress
// team buckets (elem 4, cap 0x10, grow 4, zero-init) and the three pair lists
// (elem 8: cap 0x20 grow 8 / cap 0x40 grow 8 / cap 0x10 grow 4, all zero-init); [9]=0.
// On any allocation failure the slot is left NULL (buffer free'd back).
// ============================================================================
void *__thiscall CSceneRenderQueue_Construct(void *self)
{
    uint32_t *selfv = (uint32_t *)self;

    uint32_t *units = (uint32_t *)crt_malloc(0x1f8);
    selfv[0] = (uint32_t)units;
    for (int i = 0x7e; i; i--, units++) *units = 0;

    uint32_t *misc = (uint32_t *)crt_malloc(0x100);
    selfv[1] = (uint32_t)misc;
    for (int i = 0x40; i; i--, misc++) *misc = 0;

    // Four fortress team buckets: elem 4, cap 0x10, grow 4, zero-init.
    for (int slot = 2; slot <= 5; slot++) {
        CDynArray *h = (CDynArray *)crt_malloc(0x18);
        if (!h) {
            selfv[slot] = 0;
            continue;
        }
        void *buf = crt_malloc(0x40);
        h->pData = buf;
        if (!buf) {
            crt_free(h);
            selfv[slot] = 0;
            continue;
        }
        h->nCount = 0; h->nElemSize = 4; h->nCapacity = 0x10; h->nGrowBy = 4; h->bZeroInit = 1;
        uint32_t *p = (uint32_t *)buf;
        for (int i = 0x10; i; i--, p++) *p = 0;
        selfv[slot] = (uint32_t)h;
    }

    // Additive list: elem 8, cap 0x20, grow 8; translucent list: elem 8, cap 0x40, grow 8.
    struct { int cap; int grow; } listInit[2] = { {0x20, 8}, {0x40, 8} };
    for (int k = 0; k < 2; k++) {
        CDynArray *h = (CDynArray *)crt_malloc(0x18);
        if (!h) {
            selfv[6 + k] = 0;
            continue;
        }
        void *buf = crt_malloc(listInit[k].cap * 8);
        h->pData = buf;
        if (!buf) {
            crt_free(h);
            selfv[6 + k] = 0;
            continue;
        }
        h->nCount = 0; h->nElemSize = 8; h->nCapacity = listInit[k].cap; h->nGrowBy = listInit[k].grow;
        h->bZeroInit = 1;
        uint32_t *p = (uint32_t *)buf;
        for (int i = listInit[k].cap * 2; i; i--, p++) *p = 0;
        selfv[6 + k] = (uint32_t)h;
    }

    // Special list (type 0x3d): elem 8, cap 0x10, grow 4. [9] = 0.
    CDynArray *h = (CDynArray *)crt_malloc(0x18);
    if (!h) {
        selfv[8] = 0;
        selfv[9] = 0;
        return self;
    }
    void *buf = crt_malloc(0x80);
    h->pData = buf;
    if (!buf) {
        crt_free(h);
        selfv[8] = 0;
        selfv[9] = 0;
        return self;
    }
    h->nCount = 0; h->nElemSize = 8; h->nCapacity = 0x10; h->nGrowBy = 4; h->bZeroInit = 1;
    uint32_t *p = (uint32_t *)buf;
    for (int i = 0x20; i; i--, p++) *p = 0;
    selfv[8] = (uint32_t)h;
    selfv[9] = 0;
    return self;
}

// ============================================================================
// 0x004c74a0: CSceneRenderQueue_Destruct - thiscall(ECX=this), RET 0.
// Frees every created bucket's element array + header; the two bucket-pointer
// arrays are freed after their created entries. (Entries share the header shape.)
// Does not clear the slots.
// ============================================================================
void __thiscall CSceneRenderQueue_Destruct(void *self)
{
    uint32_t *selfv = (uint32_t *)self;

    if (selfv[0]) {
        uint32_t *slot = (uint32_t *)selfv[0];
        for (int i = 0; i < 0x1f8; i += 4, slot++) {
            uint32_t *entry = (uint32_t *)*slot;
            if (entry) {
                if (entry[0]) crt_free((void *)entry[0]);
                crt_free(entry);
            }
        }
        crt_free((void *)selfv[0]);
    }
    if (selfv[1]) {
        uint32_t *slot = (uint32_t *)selfv[1];
        for (int i = 0; i < 0x100; i += 4, slot++) {
            uint32_t *entry = (uint32_t *)*slot;
            if (entry) {
                if (entry[0]) crt_free((void *)entry[0]);
                crt_free(entry);
            }
        }
        crt_free((void *)selfv[1]);
    }
    for (int slot = 2; slot <= 8; slot++) {
        CDynArray *h = (CDynArray *)selfv[slot];
        if (h) {
            if (h->pData) crt_free(h->pData);
            crt_free(h);
        }
    }
}

// ============================================================================
// 0x004c7610: CSceneRenderQueue_EnqueueUnitModelInstance
//   - thiscall(ECX=this, stack: CModelInstance *pInst, int nUnitType), RET 8, returns 1/0.
// If nTranslucentMode == 0 OR the instance's "opaque" flag at (pInst+0x90)+0x56 is 0:
//   append the pInst dword to apUnitBuckets[nUnitType] (lazily creating the CDynArray:
//   elem 4, cap 0x10, grow 8, zero-init 0); pInst == NULL returns 1 (no-op).
// Else append the pair {pInst, nUnitType} (elem 8) to pUnitPairList (+0x18).
// ============================================================================
int __thiscall CSceneRenderQueue_EnqueueUnitModelInstance(void *self, void *pInst, int nUnitType)
{
    uint32_t *selfv = (uint32_t *)self;
    CDynArray *arr;
    uint32_t pairSrc[2] = {(uint32_t)pInst, (uint32_t)nUnitType};
    const void *pSrc;
    int nElem;

    if (selfv[9] == 0 || *(int *)(*(int *)((uint8_t *)pInst + 0x90) + 0x56) == 0) {
        uint32_t *slot = (uint32_t *)(selfv[0] + nUnitType * 4);
        if (!pInst)
            return 1;
        if (*slot == 0) {
            CDynArray *h = (CDynArray *)crt_malloc(0x18);
            if (!h)
                *slot = 0;
            else {
                void *buf = crt_malloc(0x40);
                h->pData = buf;
                if (!buf) {
                    crt_free(h);
                    *slot = 0;
                } else {
                    h->nCount = 0; h->nElemSize = 4; h->nCapacity = 0x10; h->nGrowBy = 8; h->bZeroInit = 0;
                    *slot = (uint32_t)h;
                }
            }
            if (*slot == 0)
                return 0;
        }
        arr = (CDynArray *)*slot; // asm re-reads the slot here; NULL header -> fail
        if (!arr)
            return 0;
        if (!DynArray_GrowTail(arr))
            return 0;
        pSrc = (const void *)&pInst; // copy elemSize (=4) bytes from the stack arg slot
        nElem = arr->nElemSize;
    } else {
        arr = (CDynArray *)selfv[6];
        if (!arr)
            return 0;
        if (!DynArray_GrowTail(arr))
            return 0;
        pSrc = pairSrc;
        nElem = arr->nElemSize;
    }

    // The original never shifts (count was just read), it appends at [nCount].
    uint8_t *dst = (uint8_t *)arr->pData + (size_t)arr->nCount * nElem;
    crt_memmove(dst, pSrc, nElem); // inline dword/byte loops in asm; memmove is equivalent
    arr->nCount++;
    return 1;
}

// ============================================================================
// 0x004c7820: CSceneRenderQueue_EnqueueFortressMesh
//   - thiscall(ECX=this, stack: CFortress *pFort), RET 4, returns 1/0.
// Appends pFort to pFortressBucket[pFort->+0x2a0] (must already exist). Grows with
// zero-fill of the tail (bZeroInit=1); copy source is the stack arg (the pointer).
// ============================================================================
int __thiscall CSceneRenderQueue_EnqueueFortressMesh(void *self, void *pFort)
{
    uint32_t *selfv = (uint32_t *)self;
    int nTeam = *(int *)((uint8_t *)pFort + 0x2a0);
    CDynArray *arr = (CDynArray *)selfv[2 + nTeam];
    if (!arr)
        return 0;
    if (!DynArray_GrowTail(arr))
        return 0;
    // append at [nCount]; the shift guard (count_new - count_old > 0) is always false here
    uint8_t *dst = (uint8_t *)arr->pData + (size_t)arr->nCount * arr->nElemSize;
    crt_memmove(dst, &pFort, arr->nElemSize);
    arr->nCount++;
    return 1;
}

// ============================================================================
// 0x004c78f0: CSceneRenderQueue_EnqueueMiscModelInstance
//   - thiscall(ECX=this, stack: CModelInstance *pInst, int nMiscType), RET 8, returns 1/0.
// If nTranslucentMode != 0 AND the instance "opaque" flag ((pInst+0x90)+0x56) != 0:
//   append the pair {pInst, nMiscType} to pSpecialPairList (+0x20) when nMiscType == 0x3d,
//   else to pMiscPairList (+0x1C) (bZeroInit honored).
// Else: the misc bucket path - apMiscBuckets[nMiscType], lazily created
//   (elem 4, cap 0x10, grow 8), then CDynArray_InsertAt(arr, &pInst, -1); NULL pInst
//   returns 1 (no-op).
// ============================================================================
int __thiscall CSceneRenderQueue_EnqueueMiscModelInstance(void *self, void *pInst, int nMiscType)
{
    uint32_t *selfv = (uint32_t *)self;

    if (selfv[9] != 0 && *(int *)(*(int *)((uint8_t *)pInst + 0x90) + 0x56) != 0) {
        CDynArray *arr = (CDynArray *)(nMiscType == 0x3d ? selfv[8] : selfv[7]);
        if (!arr)
            return 0;
        if (!DynArray_GrowTail(arr))
            return 0;
        uint32_t pair[2] = {(uint32_t)pInst, (uint32_t)nMiscType};
        uint8_t *dst = (uint8_t *)arr->pData + (size_t)arr->nCount * arr->nElemSize;
        crt_memmove(dst, pair, arr->nElemSize);
        arr->nCount++;
        return 1;
    }

    uint32_t *slot = (uint32_t *)(selfv[1] + nMiscType * 4);
    if (!pInst)
        return 1;
    if (*slot == 0) {
        CDynArray *h = (CDynArray *)crt_malloc(0x18);
        if (!h)
            *slot = 0;
        else {
            void *buf = crt_malloc(0x40);
            h->pData = buf;
            if (!buf) {
                crt_free(h);
                *slot = 0;
            } else {
                h->nCount = 0; h->nElemSize = 4; h->nCapacity = 0x10; h->nGrowBy = 8; h->bZeroInit = 0;
                *slot = (uint32_t)h;
            }
        }
        if (*slot == 0)
            return 0;
    }
    return CDynArray_InsertAt((CDynArray *)*slot, &pInst, -1);
}

// helper: number of entries in an optional CDynArray
static int DynArray_Count(const CDynArray *h) { return h ? h->nCount : 0; }

// helper: clear one CDynArray the way FlushAndRenderAll does (memset count*elem if
// bZeroInit, then count = 0; header re-read from the queue slot).
static void DynArray_ClearForFrame(CDynArray *h)
{
    if (!h)
        return;
    if (h->bZeroInit) {
        int n = h->nElemSize * h->nCount;
        uint8_t *p = (uint8_t *)h->pData;
        for (; n >= 4; n -= 4, p += 4) *(uint32_t *)p = 0;
        for (; n; n--, p++) *p = 0;
    }
    h->nCount = 0;
}

// ============================================================================
// 0x004c7b40: CSceneRenderQueue_FlushAndRenderAll
//   - thiscall(ECX=this, stack: device *pDev, float *m view-projection matrix), RET 8.
// 1. Per fortress team bucket: call Fortress_BuildWorldTransform (ECX=elem) per entry.
// 2. Per misc bucket (64): CModelInstance_RenderHierarchical(ECX=elem,EDX=1,0) per entry, then clear.
// 3. Per unit bucket (126): same.
// 4. Per fortress bucket again: Fortress_RenderRockMeshAndShadow per entry, then clear.
// 5. If any of the three pair lists is non-empty: for the misc pair list (+0x1C) sort it
//   (SortTranslucentListByDepth), toggle render states via pDev vtable slot +0x5c
//   (thiscall ECX = vtable, args dev, state, value), render entries, clear, then
//   restore the states. Unit pair list (+0x18) and special (0x3d) pair list (+0x20):
//   sort, render entries, clear.
// ============================================================================
// device SetRenderState: game-wrapper vtable slot 0x5c/4 = 23 (shape asm-verified:
// ECX = vtable ptr, stack args (dev, state, value)).
static void Dev_SetRenderState(void *pDev, int state, int value)
{
    void **vtbl = *(void ***)pDev;
    ((void(__attribute__((thiscall)) *)(void *, void *, int, int))vtbl[0x5c / 4])(vtbl, pDev, state, value);
}

// Sort helper at 0x004c7f10 (registered below): stdcall(buf, count, matrix), RET 0xc.
#define RenderQueue_SortHelper RE_FUNC(void(__attribute__((stdcall)) *)(void *, int, float *), 0x004c7f10)

void __thiscall CSceneRenderQueue_FlushAndRenderAll(void *self, void *pDev, float *m)
{
    uint32_t *selfv = (uint32_t *)self;

    // 1. fortress buckets: prepare world transform per entry
    // F7/A964l: TEST EBX / JLE 0x004c7b72 -> 0x004c7b93 also gates THIS loop on count > 0
    // (and skips the [ESP+0x14] += count accumulation), so a negative nCount is not iterated.
    for (int slot = 2; slot <= 5; slot++) {
        CDynArray *h = (CDynArray *)selfv[slot];
        int j = DynArray_Count(h);
        if (j > 0) {
            uint32_t *elem = h ? (uint32_t *)h->pData : 0;
            for (; j > 0; j--, elem++)
                Fortress_BuildWorldTransform((void *)*elem);
        }
    }

    // 2. misc buckets: render + clear (64 buckets, 0x100 bytes)
    // F7/A964l: NO guard on selfv[1] - 0x004c7ba7 MOV ECX,[EAX+4] dereferences it;
    // n <= 0 skips render AND clear (TEST EDI / JLE 0x004c7bb8 -> 0x004c7c11), and the
    // bucket pointer is RE-READ from the slot before the clear (0x004c7be3), which the
    // helper skips when it is NULL (0x004c7be8 TEST EDX / JZ 0x004c7c11).
    {
        uint32_t *slot = (uint32_t *)selfv[1];
        for (uint32_t i = 0; i < 0x100; i += 4, slot++) {
            CDynArray *h = (CDynArray *)*slot;
            int j = DynArray_Count(h);                      // EBX/EDI = h ? h->+4 : 0
            if (j > 0) {
                uint32_t *elem = h ? (uint32_t *)h->pData : 0;   // 0x004c7bbc JZ keeps 0
                for (; j > 0; j--, elem++)
                    CModelInstance_RenderHierarchical((void *)*elem, 1, 0);
                DynArray_ClearForFrame((CDynArray *)*slot); // 0x004c7be3 re-read
            }
        }
    }

    // 3. unit buckets: render + clear (126 buckets, 0x1f8 bytes) - same shape as 2
    // (0x004c7c22 MOV EDX,[ECX] = selfv[0] without guard; JLE 0x004c7c34 -> 0x004c7c8a
    // skips both; clear re-reads the slot at 0x004c7c5c).
    {
        uint32_t *slot = (uint32_t *)selfv[0];
        for (uint32_t i = 0; i < 0x1f8; i += 4, slot++) {
            CDynArray *h = (CDynArray *)*slot;
            int j = DynArray_Count(h);
            if (j > 0) {
                uint32_t *elem = h ? (uint32_t *)h->pData : 0;
                for (; j > 0; j--, elem++)
                    CModelInstance_RenderHierarchical((void *)*elem, 1, 0);
                DynArray_ClearForFrame((CDynArray *)*slot); // 0x004c7c5c re-read
            }
        }
    }

    // 4. fortress buckets: top hex render + clear (same gate: TEST EDI / JLE
    // 0x004c7cab -> 0x004c7cf5 skips render AND clear; slot re-read at 0x004c7cc8).
    for (int slot = 2; slot <= 5; slot++) {
        CDynArray *h = (CDynArray *)selfv[slot];
        int j = DynArray_Count(h);
        if (j > 0) {
            uint32_t *elem = h ? (uint32_t *)h->pData : 0;
            for (; j > 0; j--, elem++)
                Fortress_RenderRockMeshAndShadow((void *)*elem);
            DynArray_ClearForFrame((CDynArray *)selfv[slot]); // 0x004c7cc8 re-read
        }
    }

    // 5. the three {instance, type} pair lists
    int nUnitPairs = DynArray_Count((CDynArray *)selfv[6]);
    int nMiscPairs = DynArray_Count((CDynArray *)selfv[7]);
    int nSpecialPairs = DynArray_Count((CDynArray *)selfv[8]);
    if (nUnitPairs + nMiscPairs + nSpecialPairs <= 0)
        return;

    if (nMiscPairs > 0) {
        CDynArray *h = (CDynArray *)selfv[7];
        void *buf = h ? h->pData : 0;
        if (nMiscPairs > 1)
            RenderQueue_SortHelper(buf, nMiscPairs, m);
        Dev_SetRenderState(pDev, 0x1b, 1);
        Dev_SetRenderState(pDev, 0x13, 5);
        Dev_SetRenderState(pDev, 0x14, 6);
        Dev_SetRenderState(pDev, 0x15, g_RenderState15Value);
        Dev_SetRenderState(pDev, 0x0e, 0);
        h = (CDynArray *)selfv[7];
        uint8_t *elem = h ? (uint8_t *)h->pData : 0;
        for (int j = DynArray_Count(h); j; j--, elem += 8)
            CModelInstance_RenderHierarchical(*(void **)elem, 1, 0); // ECX=elem[0], EDX=1, push 0
        DynArray_ClearForFrame((CDynArray *)selfv[7]);
        Dev_SetRenderState(pDev, 0x15, 1);
        Dev_SetRenderState(pDev, 0x13, 2);
        Dev_SetRenderState(pDev, 0x14, 1);
        Dev_SetRenderState(pDev, 0x1b, 0);
        Dev_SetRenderState(pDev, 0x0e, 1);
    }

    if (nUnitPairs > 0) {
        CDynArray *h = (CDynArray *)selfv[6];
        void *buf = h ? h->pData : 0;
        if (nUnitPairs > 1)
            RenderQueue_SortHelper(buf, nUnitPairs, m);
        h = (CDynArray *)selfv[6];
        uint8_t *elem = h ? (uint8_t *)h->pData : 0;
        for (int j = DynArray_Count(h); j; j--, elem += 8)
            CModelInstance_RenderHierarchical(*(void **)elem, 1, 0);
        DynArray_ClearForFrame((CDynArray *)selfv[6]);
    }

    if (nSpecialPairs > 0) {
        CDynArray *h = (CDynArray *)selfv[8];
        void *buf = h ? h->pData : 0;
        if (nSpecialPairs > 1)
            RenderQueue_SortHelper(buf, nSpecialPairs, m);
        h = (CDynArray *)selfv[8];
        uint8_t *elem = h ? (uint8_t *)h->pData : 0;
        for (int j = DynArray_Count(h); j; j--, elem += 8)
            CModelInstance_RenderHierarchical(*(void **)elem, 1, 0);
        DynArray_ClearForFrame((CDynArray *)selfv[8]);
    }
}

// ============================================================================
// 0x004c7f10: CSceneRenderQueue_SortTranslucentListByDepth
//   - stdcall(stack: pair list buf, int count, float *m), RET 0xc (ECX unused).
// For each {CModelInstance*, float depth} pair: if pInst->+0x40 (extra matrix ptr) is
// 0, its position is pInst+0x30/0x34/0x38 (affine matrix at pInst+0x00); otherwise
// Mat4_MulAffine(pInst /*ECX*/, pInst->+0x40 /*EDX*/, pInst+0x44 /*out*/) and the
// position is pInst+0x74/0x78/0x7C. depth = (m row-dot) * (1.0f / m persp-dot),
// stored as a FLOAT at pair[1]; then qsort descending via the nested comparator
// (original at 0x004c8000; reproduced as DepthCmpDesc).
// A964a (2nd check A764a OK; asm re-read this session, fnctx size 237): the whole
// dot-product chain stays in 80-bit registers - the ONLY float store is FSTP dword
// [EDI-4] at 0x004c7fd8 - so x/y/z/den/num are long double. FADDP order of the
// pInst+0x40 == 0 branch: den = ((m[0x1c/4]*y + m[0x2c/4]*z) + m[0x0c/4]*x) + m[0x3c/4]
// (0x004c7f4b/55/5f), num = ((m[0x18/4]*y + m[0x28/4]*z) + m[0x08/4]*x) + m[0x38/4]
// (0x004c7fc7/cf/d3); FDIVR [0x0053d16c]=1.0f gives the reciprocal, then FMULP, one
// float rounding. The +0x40 != 0 branch groups (x+z)+y instead (M144-20, see the body).
// ============================================================================
void __attribute__((stdcall)) CSceneRenderQueue_SortTranslucentListByDepth(void *buf, int count, float *m)
{
    if (count > 0) {
        uint32_t *elem = (uint32_t *)buf;
        for (int i = count; i; i--, elem += 2) {
            uint8_t *pInst = (uint8_t *)elem[0];
            long double x, y, z;   // A964a: FMUL dword operands convert to real
                                   // registers; nothing spills to a float slot
            long double den, num;  // M144-20: the two branches add the three products
                                   // in DIFFERENT orders (see the FADDP notes below)
            if (*(int *)(pInst + 0x40) == 0) {
                x = *(float *)(pInst + 0x30);
                y = *(float *)(pInst + 0x34);
                z = *(float *)(pInst + 0x38);
                // 0x004c7f4b FADDP (y-term + z-term), 0x004c7f55 FADDP ST2,ST0 (+ x-term),
                // 0x004c7f5f FADD [ESI+0x3c] (+ w): den = ((m28*y + m44*z) + m12*x) + m60.
                den = (m[0x1c / 4] * y + m[0x2c / 4] * z) + m[0x0c / 4] * x + m[0x3c / 4];
                // merge block: 0x004c7fc5 FXCH ST3 puts the y-term in ST0, 0x004c7fc7
                // FADDP = (y-term + z-term), 0x004c7fcb/cf FADDP ST2,ST0 (+ x-term),
                // 0x004c7fd3 FADD [ESI+0x38] (+ w).
                num = (m[0x18 / 4] * y + m[0x28 / 4] * z) + m[0x08 / 4] * x + m[0x38 / 4];
            } else {
                Mat4_MulAffine(pInst, *(void **)(pInst + 0x40), (float *)(pInst + 0x44));
                x = *(float *)(pInst + 0x74);
                y = *(float *)(pInst + 0x78);
                z = *(float *)(pInst + 0x7C);
                // M144-20 (the 11-28 review row for this VA): THIS branch pairs the
                // x-term with the z-term first: 0x004c7f99 FADDP = (m12*x + m44*z),
                // 0x004c7fa6 FADDP ST2,ST0 (+ m28*y), 0x004c7fb0 FADD [ESI+0x3c] (+ w);
                // at the merge 0x004c7fc5 FXCH ST3 puts the x-term in ST0, so
                // 0x004c7fc7 FADDP = (m8*x + m40*z) and 0x004c7fcf FADDP ST2,ST0 adds
                // the y-term, then 0x004c7fd3 FADD [ESI+0x38]. 80-bit sums of three
                // float32 products are only associativity-sensitive when a product
                // sits at the half-ulp boundary of a cancelling pair, which the
                // 0x004c7f10 arm (st_renderqueue.cpp) constructs exactly.
                den = (m[0x0c / 4] * x + m[0x2c / 4] * z) + m[0x1c / 4] * y + m[0x3c / 4];
                num = (m[0x08 / 4] * x + m[0x28 / 4] * z) + m[0x18 / 4] * y + m[0x38 / 4];
            }
            *(float *)&elem[1] = num * (FLT_DEPTH_ONE / den);
        }
    }
    crt_qsort(buf, count, 8, DepthCmpDesc);
}

// ============================================================================
// CD3DExecuteBufferInspector - execute-buffer inspector group at the end of this
// chunk (0x004c8030..0x004c8360). NOT part of the queue object above: it wraps one
// D3D execute-buffer object and caches its data layout. All vtable calls use the
// game's own convention: ECX = the *vtable pointer* (not the object) for the object's
// slots; the object itself is passed as the last-pushed (= lowest) stack argument.
// Object layout (5 dwords, verified from 0x004c8030 asm):
//   +0x00  void   *pExecBuf;      // AddRef'd via vtbl+0x04 in ctor, Release'd via vtbl+0x08 in dtor
//   +0x04  uint32  vtxDataBase;   // desc[1] of the 0x30-byte GetExecuteData struct (vtbl+0x1C)
//   +0x08  uint32  vtxCount;      // desc[2]; index guard in 0x004c80a0; set to 0 if GetExecuteData fails
//   +0x0C  uint32  opStreamBase;  // desc[3]; execute-opcode stream start
//   +0x10  uint32  opStreamSize;  // desc[4]
// ============================================================================

// 0x004c8030: thiscall(this, pExecBuf), RET 4, returns this.
void *__thiscall CD3DExecuteBufferInspector_Construct(void *self, void *pExecBuf)
{
    uint32_t *selfv = (uint32_t *)self;
    selfv[0] = (uint32_t)(uintptr_t)pExecBuf;
    void **vtbl = *(void ***)pExecBuf;
    // vtbl+0x04 AddRef: PUSH obj; ECX = vtbl; CALL; callee RET 4 (frame offsets at
    // 0x004c8042.. prove the single pushed arg is popped by the callee).
    ((void(__attribute__((thiscall)) *)(void *, void *))vtbl[0x04 / 4])(vtbl, pExecBuf);
    // vtbl+0x1C GetExecuteData(this=ECX vtbl, obj, &desc): pushes &desc then obj
    // (0x004c8050/0x004c8053); callee RET 8. desc[0] = 0x30 (size) set at 0x004c8048.
    uint32_t desc[0x30 / 4];
    desc[0] = 0x30;
    if (((int(__attribute__((thiscall)) *)(void *, void *, uint32_t *))vtbl[0x1C / 4])(vtbl, pExecBuf, desc) != 0) {
        selfv[2] = 0; // failure: only vtxCount zeroed (0x004c805b); desc fields never stored
    } else {
        selfv[1] = desc[1];
        selfv[2] = desc[2];
        selfv[3] = desc[3];
        selfv[4] = desc[4];
    }
    return self;
}

// 0x004c8090: thiscall(this), RET 0. vtbl+0x08 Release, guarded by pExecBuf != 0.
void __thiscall CD3DExecuteBufferInspector_Destruct(void *self)
{
    void *pExecBuf = (void *)(uintptr_t)*((uint32_t *)self);
    if (!pExecBuf)
        return;
    void **vtbl = *(void ***)pExecBuf;
    ((void(__attribute__((thiscall)) *)(void *, void *))vtbl[0x08 / 4])(vtbl, pExecBuf);
}

// 0x004c80a0: thiscall(this, vertexIdx, vertexOut), RET 8.
// Locks the execute buffer (vtbl+0x10) with a 5-dword request struct {0x14,0,0,0,0};
// copies the 0x20-byte vertex record at vtxDataBase + idx*0x20 + lockOff to vertexOut,
// then walks the opcode stream at opStreamBase + lockOff (size opStreamSize):
//   op 0x0B        = end of stream (loop exits);
//   op 6           = matrix load if dword[op+4] == 1: device g_pD3DDevice_5fd48c vtbl+0x44
//                    (ECX = handle at op+8; stack: device, handle, &matrix), RET 0xC;
//   op 9           = vertex transform if byte[op+4] & 1 and u16[op+8] <= idx <
//                    u16[op+8] + dword[op+0xC]: position = (x,y,z,1) * matrix
//                    (row-major 16 floats, translation in m12/m13/m14) - x87 sequence
//                    decoded exactly; always multiplies the ORIGINAL copied vertex,
//                    results staged and written back to vertexOut[0..2] at loop exit;
//   op 0x01..0x0E  = dispatch by code-1 through the jump table 0x004c8324 (14 dwords:
//                    [5]=0x004c81ed op6, [8]=0x004c8210 op9, [10]=0x004c82ba (op 0x0B -
//                    DEAD: the JZ at 004c81d1 catches 0x0B first), all others 0x004c82cb
//                    = advance);
//   op 0x00 and op >= 0x0F = Stratosphere_FatalErrorBox then advance
//                    (004c81dc DEC EAX before 004c81dd CMP EAX,0xd / JA 004c82be: code-1
//                    > 0xd, so code 0 wraps to 0xffffffff; 0x0E = index 13 = advance);
//   next op = op + 4 + u16[op+2] * u8[op+1].
// Unlock via vtbl+0x14 (ECX = vtbl, stack: obj; RET 4). Returns 0 (no Unlock) when
// idx < 0, idx >= vtxCount, or Lock fails.
int __thiscall CD3DExecuteBufferInspector_TransformVertex(void *self, int vertexIdx, uint32_t *vertexOut)
{
    uint32_t *selfv = (uint32_t *)self;
    if (vertexIdx < 0 || vertexIdx >= (int)selfv[2])
        return 0;
    void *pExecBuf = (void *)(uintptr_t)selfv[0];
    void **vtbl = *(void ***)pExecBuf;

    uint32_t lock[5];
    lock[0] = 0x14; // struct size (0x004c815b)
    lock[1] = lock[2] = lock[3] = lock[4] = 0;
    if (((int(__attribute__((thiscall)) *)(void *, void *, uint32_t *))vtbl[0x10 / 4])(vtbl, pExecBuf, lock) != 0)
        return 0;

    const uint8_t *vtx = (const uint8_t *)(uintptr_t)selfv[1] + (unsigned)vertexIdx * 0x20 + lock[4];
    for (int i = 0; i < 8; i++)
        vertexOut[i] = ((const uint32_t *)vtx)[i]; // MOVSD.REP, 8 dwords (0x004c819e)

    const float rawX = *(const float *)&vertexOut[0];
    const float rawY = *(const float *)&vertexOut[1];
    const float rawZ = *(const float *)&vertexOut[2];
    float tx = rawX, ty = rawY, tz = rawZ;

    float m[16] = {1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f,
                   0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f}; // identity init (0x004c80ea..0x004c8152)

    uint8_t *op = (uint8_t *)(uintptr_t)selfv[3] + lock[4];
    uint8_t *end = op + selfv[4];
    while (op < end) {
        unsigned code = *op;
        if (code == 0x0B)
            break;
        // M144-21 (1128 review 0x004c80a0 row; asm + jump table read THIS session): the dispatch is
        // 004c81cd MOV AL,[ESI] / 004c81cf CMP AL,0xb / 004c81d1 JZ 0x004c82e5 / 004c81d7 AND EAX,0xff
        // / 004c81dc DEC EAX / 004c81dd CMP EAX,0xd / 004c81e0 JA 0x004c82be / 004c81e6 JMP [EAX*4+0x4c8324],
        // and read_memory 0x004c8324 = 14 dwords indexed by code-1. So the bounds test is
        // (code-1) > 0x0d: opcode 0x00 wraps to 0xffffffff and hits the error box, opcode 0x0E
        // (index 13 = 0x004c82cb) is a plain advance - the previous `code > 0x0D` swapped BOTH.
        // The row's index claims (index 11 -> 0x004c82ba `op = end`, index 13 = error default) missed
        // the DEC: 0x004c82ba is the opcode-0x0B entry, unreachable because of the JZ at 004c81d1;
        // there is no reachable op=end case beyond opcode 0x0B, which the loop already breaks on.
        if ((unsigned)(code - 1u) > 0x0Du) {
            Stratosphere_FatalErrorBox(kStrErrorInExecuteBuffer); // 0x004c82be-c3 (codes 0x00, 0x0F..FF), then the advance
        } else {
            switch (code) {
            case 6:
                if ((int)*(const uint32_t *)(op + 4) == 1) {
                    void *dev = g_pD3DDevice_5fd48c;
                    void **devTbl = *(void ***)dev;
                    void *matHandle = *(void **)(op + 8);
                    // pushes &matrix, handle, dev (0x004c8200/0x8206/0x8207); ECX = handle; RET 0xC.
                    ((void(__attribute__((thiscall)) *)(void *, void *, void *, float *))devTbl[0x44 / 4])(
                        matHandle, dev, matHandle, m);
                }
                break;
            case 9:
                // 0x004c821a-2f: XOR EAX,EAX / MOV AX,[ESI+8] (zero-extended 16-bit
                // word = range start) / CMP EAX,EBX JG skip; then MOV EDX,[ESI+0xC]
                // / ADD EDX,EAX (SAME word, not byte op[8]) / CMP EDX,EBX JLE skip.
                if ((op[4] & 1) != 0 &&
                    (int)*(const uint16_t *)(op + 8) <= vertexIdx &&
                    vertexIdx < (int)(*(const uint32_t *)(op + 0xC) + *(const uint16_t *)(op + 8))) {
                    tx = m[0] * rawX + m[4] * rawY + m[8] * rawZ + m[12];
                    ty = m[1] * rawX + m[5] * rawY + m[9] * rawZ + m[13];
                    tz = m[2] * rawX + m[6] * rawY + m[10] * rawZ + m[14];
                }
                break;
            default:
                break;
            }
        }
        op += 4 + (int)*(const uint16_t *)(op + 2) * (int)op[1];
    }

    *(float *)&vertexOut[0] = tx;
    *(float *)&vertexOut[1] = ty;
    *(float *)&vertexOut[2] = tz;
    // vtbl+0x14 Unlock: PUSH obj; ECX = vtbl; RET 4 (0x004c82fe..0x004c8303).
    ((void(__attribute__((thiscall)) *)(void *, void *))vtbl[0x14 / 4])(vtbl, pExecBuf);
    return 1;
}

// 0x004c8360: thiscall(this, vertexIdx, float out[3]), RET 8.
// Runs the walker into a 0x20-byte stack scratch and copies just the position out.
int __thiscall CD3DExecuteBufferInspector_GetTransformedVertexPosition(void *self, int vertexIdx, float *out3)
{
    float buf[8]; // the walker fills this as a 0x20-byte vertex record
    if (!CD3DExecuteBufferInspector_TransformVertex(self, vertexIdx, (uint32_t *)buf))
        return 0;
    out3[0] = buf[0];
    out3[1] = buf[1];
    out3[2] = buf[2];
    return 1;
}

// ============================================================================
// RE Hook Registrations (sigs verified by check_hooks.py against original/strat.exe)
// ============================================================================
RE_REPLACE_SIG(0x004c71c0, CSceneRenderQueue_Construct, "asource/explore_world.cpp", "535556578b");
RE_REPLACE_SIG(0x004c74a0, CSceneRenderQueue_Destruct, "asource/explore_world.cpp", "538bd95657");
RE_REPLACE_SIG(0x004c7610, CSceneRenderQueue_EnqueueUnitModelInstance, "asource/explore_world.cpp", "8b412483ec");
RE_REPLACE_SIG(0x004c7820, CSceneRenderQueue_EnqueueFortressMesh, "asource/explore_world.cpp", "8b44240453");
RE_REPLACE_SIG(0x004c78f0, CSceneRenderQueue_EnqueueMiscModelInstance, "asource/explore_world.cpp", "8b412483ec");
RE_REPLACE_SIG(0x004c7b40, CSceneRenderQueue_FlushAndRenderAll, "asource/explore_world.cpp", "83ec105355");
RE_REPLACE_SIG(0x004c7f10, CSceneRenderQueue_SortTranslucentListByDepth, "asource/explore_world.cpp", "558b6c240c");
RE_REPLACE_SIG(0x004c8030, CD3DExecuteBufferInspector_Construct, "asource/explore_world.cpp", "83ec308b44");
RE_REPLACE_SIG(0x004c8090, CD3DExecuteBufferInspector_Destruct, "asource/explore_world.cpp", "8b0185c074");
RE_REPLACE_SIG(0x004c80a0, CD3DExecuteBufferInspector_TransformVertex, "asource/explore_world.cpp", "83ec5c538b");
// RE_SELFTEST_SKIP(0x004c80a0): (M136ac s531, CALL sites from this session's
// strat_all.asm walk of 0x004c80a0-0x004c8360) live-D3D vertex transform:
// device-global read [0x005fd48c] plus the Execute-buffer COM leg CALL
// [[inspector]+0x14] at 0x004c8303 (ProcessVertices-style), the error-box
// CALL 0x00425cb0 at 0x004c82c3 and the per-format jump table at 0x004c8324
// - no headless fixture (same refusal class as the 0x004d0dd0/0x004d1740
// skips at the top of st_renderqueue.cpp).
RE_REPLACE_SIG(0x004c8360, CD3DExecuteBufferInspector_GetTransformedVertexPosition, "asource/explore_world.cpp", "8b54240483");
// RE_SELFTEST_SKIP(0x004c8360): (M136ac s531, asm dump this session) a
// 16-byte wrapper: CALL 0x004c80a0 (the live-D3D transform, skipped above)
// at 0x004c836d; on success it unpacks the 20-byte vertex out of the stack
// scratch (FLD [ESP] / two dword loads, 0x004c837c-0x004c8391) into arg2
// and returns 1, else returns 0 (0x004c8376). Its only meaningful arm is
// the skipped live-D3D leg.

// ============================================================================
// Section 2 (Milestone I77 / M059b reply; PREP P059a/P059b/P059c, FAST PATH:
// Argon audited 6 of these VAs against the whole asm; 0x004cbf70 (the 7th, chunk
// 2) was re-read from decomp/strat_all.asm in session 395). Rebuilt here:
//   0x004cbb80 SModelSubNode_VectorDeletingDestructor     thiscall(ECX), stack flags, RET 4
//   0x004cbc90 SAnimTexPatchNode_ScalarDeletingDestructor thiscall(ECX), stack flags, RET 4
//   0x004cbe30 CModelAsset_Dtor                           thiscall(ECX), RET 0
//   0x004cbf70 ModelRegistry_RegisterModelEntry           fastcall(ECX,EDX)+6 stack, RET 0x18
//   0x004cbfb0 LoadUnit_EnsureDefaultWhiteMaterial        cdecl, RET 0
//   0x004cc110 ModelRegistry_DestroyModelTable            fastcall(ECX,EDX), plain RET
//   0x004cae90 Texture_Load16BitTextureAssetFromFile      fastcall(ECX,EDX), plain RET
// texture_asset.cpp:469 already calls 0x004cae90 through its Texture_LoadAsset16
// RE_FUNC macro ("rebuilt in a later M059 chunk" - now true; after the sig-checked
// patch the macro lands in this rebuild).
//
// Canonical-name renames over the PREP aliases (one name per VA across src/):
//   Stratosphere_FatalErrorBox -> Stratosphere_FatalErrorBox (this file:62; explore.cpp/component.cpp)
//   D3DApp_ErrorToString -> ErrorMsg (unit_texture3.cpp:105)
//   CLbmImage_ScalarDeletingDtor -> Node_Dtor (image_dispatch.cpp:39 for 0x00476f70;
//     the reply's name is logged as an alias in RE_NOTES for a later rename pass)
//   SModelSubNode_Dtor -> SModelSubNode_Destroy (already hooked explore.cpp:3245)
//   g_DirectDraw -> g_pSfcFactory_5fe224, g_Direct3DDevice2 -> g_pD3DDevice_5fd48c,
//   g_Direct3D_5fd488 -> g_pD3DContext_5fd488, g_TexDirList/g_TexExtList ->
//   g_TexSearchPaths_566eb8/g_TexExtList_566ec0, g_pMaterialAssetList ->
//   g_pMaterialAssetList_5bdd78 (all ../data/globals.h)
//   g_ModelReg_FlagB8/BC/C0 -> g_MatR/g_MatG/g_MatB (globals.h:1139-1141; the same
//     three bytes are reset by CTextureAsset_DestroyList, texture_asset.cpp:74-79).
//
// The PREP used typed COM calls (mingw ddraw.h/d3d.h slots). The game links DX5-era
// interfaces whose vtable slots differ, so all COM calls here are raw vtable calls at
// the slots seen in decomp/strat_all.asm THIS session (0x004cae90 body):
//   [0x005fe224] object: CreateSurface +0x18 (004cb0f9/0106; hw copy 004cb251 PREP cite;
//     globals.h:1422 records the same slot)
//   surface: QI +0x00 (004cb125, 004cb2d2), Release +0x08 (004cb130, 004cb300/030d),
//     Lock +0x64 (004cb164; pushes outer=0, desc, flags=0, rect=0, this ->
//     stdcall(this, rect, desc, flags, outer)), Unlock +0x80 (004cb1f2; (this,0)),
//     SetColorKey +0x74 (004cb386; (this,8=DDCKEY_SRCBLT,&ddck)),
//     GetSurfaceDesc +0x58 (004cb352; (this,&desc) - matches texture_asset.cpp:442)
//   texture iface: QI +0x00 (004cb20f), Release +0x08, GetHandle +0x10 (004cb39e;
//     (this,[0x005fd48c] device,&handle)), Load +0x18 (004cb2eb; (this,srcTex))
//   IUnknown Release +0x08 everywhere (QI/AddRef/Release are layout-stable).
// IID pushes: 0x0053b7f0 = IID_IDirectDrawSurface2 (004cb11f), 0x0053b8c0 =
// IID_IDirect3DTexture2 (004cb209).
// DDSURFACEDESC is the game-era 0x6C-byte block (dwSize stores 0x6c at 004cb0dc /
// 004cb14b / 004cb33f), fields at the observed absolute offsets:
//   +0x00 dwSize, +0x04 dwFlags (0x1007 = CAPS|HEIGHT|WIDTH|PIXELFORMAT, 004cb0e4),
//   +0x08 dwHeight, +0x0C dwWidth (004cb0c3/c7 from the clamped pow2 locals [0x24]/[0x20]),
//   +0x10 lPitch (row stride read after Lock at 004cb1ae), +0x24 lpSurface (004cb1aa),
//   +0x48..+0x67 DDPIXELFORMAT: 8 dwords COPIED AT RUNTIME from 0x00574ad0
//   (004cb0d0 MOV ESI,0x574ad0 + MOVSD.REP ECX=8; that global is all-zero in the image
//   file (Ghidra read_memory this session) and is filled by D3D init - the PREP's
//   "g_TexPixelFormat16 struct copy" is the same 8 dwords),
//   +0x68 ddsCaps: sysmem desc 0x1800 = DDSCAPS_TEXTURE|DDSCAPS_SYSTEMMEMORY (004cb0ec);
//   hw desc 0x04001000 = TEXTURE|ALLOCONLOAD (004cb277); after GetSurfaceDesc the
//   VIDMEM gate is dword [ESP+0xa8] = desc+0x68 with TEST AH,0x40 -> caps bit 0x4000
//   (004cb35d..67), JZ -> "out of vidmem" path (0x0056671c).
// pow2 block 0x004caefd: FLD qword [0x0053d1d0], FILD width/height, FLDLN2/FYL2X/FDIV,
// CALL 0x005283d0 (ftol) -> exponent = log(dim)/log([0x0053d1d0]); 1<<e clamped to
// minimum 8, signed compare (004caf45-57).
// 0x004cb219: CMP dword [0x005fdc74],EDI (EDI=0 from 004cb1e8) / JZ 0x004cb36f: the
// NON-ZERO side runs the vidmem upload. ../data/globals.h names that slot
// g_IsSoftwareRenderer_5fdc74 - the name contradicts this site (logged as a WATCH in
// RE_NOTES); the test below is byte-exact.
// Load failure (004cb2f0): after the "Couldn't load hw texture" box (0x00566758) the
// original JUMPS ON into the interface swap (004cb309), it does not return - PREP's
// "return NULL" there is corrected below.
// ============================================================================

namespace {

// operator new 0x00523420 (PUSH size / CALL / ADD ESP,4 at 004caf71/76, 004cafd6/e0).
// H1: the old `void *(*const crt_new)(size_t)` variable is dropped; the call sites
// below use the Mem_Alloc macro (strat.h:30, 0x00523420) like every other file.

// Image file node (0x1c): ONE definition in src/game/shared_structs.h (HC3).

// Texture asset object + 12-byte frame entries (texture_asset.cpp:18-22 layout;
// stores verified THIS session: name 004cafc3, count 004cafd2, frames 004cb007;
// cookie block: count at [frames-4], 004cafe8).
struct TexFrameEntry {
    void    *pDDSurface; // +0x00 (IDirectDrawSurface2; the vidmem surface after a hw swap)
    void    *pD3DTex2;   // +0x04 (IDirect3DTexture2; the vidmem texture after a hw swap)
    uint32_t hTexture;   // +0x08 (handle from GetHandle, slot +0x10)
};
static_assert(sizeof(TexFrameEntry) == 0x0c, "TexFrameEntry");
struct TexAssetObj {
    char          *name;    // +0x00 = the pszName argument (not copied)
    uint32_t       nFrames; // +0x04
    TexFrameEntry *frames;  // +0x08 (cookie block)
    TexAssetObj   *pNext;   // +0x0c (NULL here; the 0x004cb9c0 caller links 0x005bdd7c)
};
static_assert(sizeof(TexAssetObj) == 0x10, "TexAssetObj");

// Model/material types (reply M059b, PREP P059b/P059c; the anim-texture chain and the
// model asset LOD fields were NAMED for the first time while integrating M060b
// 0x004d0dd0/0x004d0990, session 396 - offsets cited there; pack(2) on CModelAsset puts
// paGroupCounts at +0x4E and ppGroups at +0x52 (the only unaligned pair).
#include "model_asset.h" // SAnimTexPatchNode, SModelSubNode (one definition, work log 11.62;
                         //   included inside this unnamed namespace on purpose)
// Animated-texture asset behind the patch node (0x004d0dd0, sites 004d11d8..004d1224):
struct SAnimTexFrame {              // frameTable+0x08 array, stride 0x0c (004d121d/20)
    uint32_t  unk_00;               // +0x00
    uint32_t  unk_04;               // +0x04
    uint32_t  hTexture;             // +0x08 (texture handle stored into the buffer, 004d1224)
};
static_assert(sizeof(SAnimTexFrame) == 0x0C, "SAnimTexFrame");
static_assert(offsetof(SAnimTexFrame, hTexture) == 0x08, "SAnimTexFrame::hTexture");
struct SAnimTexFrameTable {         // SAnimTexAsset+0x04 (004d120f)
    uint32_t        unk_00;         // +0x00
    int32_t         nNumFrames;     // +0x04 (IDIV divisor for the frame modulo, 004d1217)
    SAnimTexFrame  *pFrames;        // +0x08 (004d121a)
};
static_assert(sizeof(SAnimTexFrameTable) == 0x0C, "SAnimTexFrameTable");
struct SAnimTexAsset {              // SAnimTexPatchNode+0x08 (004d11d8)
    uint32_t             unk_00;    // +0x00
    SAnimTexFrameTable  *pFrameTable; // +0x04 (004d120f)
    uint32_t             unk_08;    // +0x08
    void                *pMaterial; // +0x0C D3D5 material interface: GetMaterial vtable
                                    //   +0x14 (004d1200), SetMaterial vtable +0x10 (004d1230)
};
static_assert(sizeof(SAnimTexAsset) == 0x10, "SAnimTexAsset");
static_assert(offsetof(SAnimTexAsset, pFrameTable) == 0x04 &&
              offsetof(SAnimTexAsset, pMaterial) == 0x0C, "SAnimTexAsset offsets");
// SModelSubNode (0x98): model_asset.h, included above (work log 11.62).
// SModelMeshGroup and CModelAsset (pack(2) inside the header): model_asset.h, included
// above (work log 11.69).
struct CMaterialAsset {
    char           *pszName;   // +0x00 heap copy (String_Duplicate)
    uint32_t        unk_04;    // +0x04
    uint32_t        hMaterial; // +0x08 D3DMATERIALHANDLE (material GetHandle +0x18)
    void           *pMat2;     // +0x0C material interface (CreateMaterial +0x18)
    CMaterialAsset *pNext;     // +0x10
};
static_assert(sizeof(CMaterialAsset) == 0x14, "CMaterialAsset");
struct CPtrListNode { // registry CPtrList node (0x005be078 walk 004cc15a..004cc1c4);
    void         *pData;  // unlink helpers = CPtrList_ResetCursorToHead/CPtrList_RemoveAtCursor (bodies not read
    CPtrListNode *pNext;  //   this session; PREP names kept, no canonical repo name yet)
    CPtrListNode *pPrev;
};
static_assert(sizeof(CPtrListNode) == 0x0c, "CPtrListNode");

// ModelRegistryEntry (0x20): model_asset.h, included above (work log 11.70).

// Game-era D3DMATERIAL, 0x50 bytes with dwSize=0x50 - verified against the stores at
// 0x004cbfce..0x004cc04d THIS session (the build failure forced the re-read; the
// PREP's "diffuse/ambient/specular all 1.0, ramp=1, hTexture=0" mapping was
// approximate). The original zeroes the whole 0x50-byte block (the PUSH 0x14 /
// REP STOSD pair at 004cbfd9/db clears it via the pushed 0x14 count slot at [0x0c]??
// no: XOR EBX,EBX + MOV ECX,0x14 + LEA EDI,[ESP+0xc] + PUSH 0x14 + REP STOSD EAX=0
// zeroes 0x50 bytes at [0x0c], and the pushed 0x14 at [0x08] is the new(0x14) size),
// then stores 1.0f at [ESP+0x14..0x24] (desc +0x04..+0x14 from base [0x10]) and
// [ESP+0x34..0x40] (desc +0x24..+0x30), 1 at [ESP+0x5c] (+0x4c), 0 at [ESP+0x58]
// (+0x48). Field names are unknown (the layout matches no published D3DMATERIAL
// exactly); the raw bytes below are what SetMaterial (material vtable +0x10) gets.
struct D3DMaterial50 {
    uint32_t dwSize;     // +0x00 = 0x50
    float    c0a[8];     // +0x04..+0x20: 1.0 x 8 (004cbfe5..004cc01d; 8 MOV immediates,
                         // all [ESP+0x14..0x30] with the PUSH 0x14 at 004cbfd9 in flight)
    float    c1[4];      // +0x24..+0x30: 1.0 x 4 (004cc025..004cc03d)
    float    pad34[4];   // +0x34..+0x40: 0 (only zeroed)
    uint32_t pad44;      // +0x44: 0
    uint32_t u48;        // +0x48: 0 (004cc04d MOV [ESP+0x58],EBX)
    uint32_t u4c;        // +0x4c: 1 (004cc045 MOV [ESP+0x5c],1)
};
static_assert(sizeof(D3DMaterial50) == 0x50, "D3DMaterial50");

// --- message/IID constants (PUSH sites cited at the use; PREP names kept) ---
// 0x005fdc74: 004cb219 CMP dword [0x005fdc74],EDI (=0 from 004cb1e8) / JZ 0x004cb36f:
// NON-ZERO selects the vidmem upload block. ../data/globals.h:1413 names this slot
// g_IsSoftwareRenderer_5fdc74, which contradicts this site (logged as a WATCH in
// RE_NOTES); the byte-exact test is what matters, the name here follows the test.

// pow2 helper: mirrors FILD dim / FYL2X ln2 / FDIV log2([0x0053d1d0]) / ftol
// (trunc toward zero), then 1<<e (004caefd..004caf42).
// M142f: FYL2X#1 (004caf0f) folds the FLDLN2 constant with log2(2.0) into the
// control-word-rounded ln2 (Lc) that FDIV ST0,ST1 divides by; libm log()/log() here
// was correctly-rounded and ignored CW=0x007f - not equivalent on this exe.
inline int32_t TexPow2For(int32_t dim)
{
    ld Lc  = x87_fyl2x(x87_fldln2(), (ld)g_Double_2_0);  // FLD qword [0x0053d1d0] + FLDLN2 + FYL2X 004caefd..0f
    ld lnd = x87_fyl2x(x87_fldln2(), (ld)dim);           // FILD dim + FYL2X 004caf13
    int32_t e = x87_ftol(lnd / Lc);                      // FDIV ST0,ST1 004caf15, __ftol 004caf17
    return 1 << (e & 0x1f);
}

// --- registry list heads (stores 004cc152/158/171/18c/197) ---

} // anonymous namespace (section 2 part 1)

namespace {

// --- external callees (canonical repo names for each VA; the same addresses are
// --- RE_REPLACE_SIG-hooked in other TUs, so these calls jump to the rebuilds) ---
#define File_ResolveAssetPath \
    RE_FUNC(void(__attribute__((fastcall)) *)(char *outPath, const char *name, const void *dirs, const void *exts), 0x004d3f90) // RET 8 (explore_render.cpp:535)
#define Image_Load \
    RE_FUNC(ImgNode *(__attribute__((thiscall)) *)(void *selfOrNull, const char *path), 0x00537cd0) // RET 4 (image_dispatch.cpp:205)
#define Node_Dtor \
    RE_FUNC(void *(__attribute__((thiscall)) *)(void *node, uint32_t flags), 0x00476f70) // RET 4 (image_dispatch.cpp:39; bit0 = free)
#define CImageFrame_DestroyChain \
    RE_FUNC(void(__attribute__((thiscall)) *)(void *node), 0x004cae10) // texture_asset.cpp:499
#define STextureFrame_Destroy \
    RE_FUNC(void *(__attribute__((thiscall)) *)(void *entry, uint32_t flags), 0x004c8920) // texture_asset.cpp:493 (flags&2 = cookie vector)
#define STextureFrame_ReleaseInterfaces \
    RE_FUNC(void(__attribute__((thiscall)) *)(void *entry), 0x004cadd0) // texture_asset.cpp:498
#define Palette_Convert24To16 \
    RE_FUNC(void(__attribute__((fastcall)) *)(const uint8_t *rgb24, uint16_t *rgb16), 0x004c9a60) // texture_asset.cpp:497 (ECX=palette, EDX=out)
#define CBitmapImage_ScaleNearestNeighbor \
    RE_FUNC(void(__attribute__((thiscall)) *)(void *node, int32_t w, int32_t h), 0x00537be0) // RET 8 (smack_player.cpp:1285; stack order = PUSH height, PUSH width = (this, w, h) at 004cb0a4/a5)
#define DD_ErrorString \
    RE_FUNC(const char *(__fastcall *)(HRESULT), 0x00422d60) // ECX=hr (d3dapp.cpp:7154)
#define Ehvec_Dtor \
    RE_FUNC(void(__attribute__((stdcall)) *)(void *arr, size_t elemSize, int count, void(__attribute__((thiscall)) *)(void *)), 0x004011a0) // RET 0x10 (net_sync.cpp:225)
#define SModelSubNode_Destroy \
    RE_FUNC(void(__attribute__((thiscall)) *)(void *sub), 0x004ad410) // plain RET (explore.cpp:3245)
#define String_Duplicate \
    RE_FUNC(char *(__attribute__((fastcall)) *)(const char *src), 0x004d3f50) // ECX (explore_render.cpp:1758)
#define CMaterialAsset_FindByName \
    RE_FUNC(CMaterialAsset *(__attribute__((fastcall)) *)(const char *name, CMaterialAsset *head), 0x004d43c0) // ECX/EDX (explore_render.cpp:1964)
#define SModelMeshGroup_ReleaseExecuteBuffer \
    RE_FUNC(void(__attribute__((thiscall)) *)(SModelMeshGroup *group), 0x004cc2f0) // group exec-buffer release (PREP name)
#define CPtrList_ResetCursorToHead \
    RE_FUNC(int32_t(__attribute__((thiscall)) *)(CPtrListNode **ppHead), 0x004cdf70) // CPtrList helper; EAX = cursorValid (004cdf7c)
#define CPtrList_RemoveAtCursor \
    RE_FUNC(void(__attribute__((thiscall)) *)(CPtrListNode **ppHead), 0x004cdf90) // CPtrList helper (PREP name)

// --- raw DX5-era vtable slot types (game COM = stdcall, this pushed last, callee pops;
// --- slots from the section-2 header; see the asm cites there) ---
typedef uint32_t(__attribute__((stdcall)) *DsCreateSurfaceFn)(void *self, const uint32_t *desc, void **ppOut, void *outer);
typedef uint32_t(__attribute__((stdcall)) *ComQueryInterfaceFn)(void *self, const void *riid, void **ppv);
typedef uint32_t(__attribute__((stdcall)) *DsLockFn)(void *self, const void *rect, uint32_t *desc, uint32_t flags, void *outer);
typedef uint32_t(__attribute__((stdcall)) *DsUnlockFn)(void *self, void *surfbits);
typedef uint32_t(__attribute__((stdcall)) *DsSetColorKeyFn)(void *self, uint32_t keyKind, const uint32_t *ddck);
typedef uint32_t(__attribute__((stdcall)) *DsGetSurfaceDescFn)(void *self, uint32_t *desc);
typedef uint32_t(__attribute__((stdcall)) *Tex2GetHandleFn)(void *self, void *device, uint32_t *pHandle);
typedef uint32_t(__attribute__((stdcall)) *Tex2LoadFn)(void *self, void *srcTex);
typedef uint32_t(__attribute__((stdcall)) *Dev2DeleteMatrixFn)(void *self, uint32_t hMatrix);   // +0x48
typedef uint32_t(__attribute__((stdcall)) *D3D2CreateMaterialFn)(void *self, void **ppMat, void *outer); // +0x18
typedef uint32_t(__attribute__((stdcall)) *Mat2SetMaterialFn)(void *self, const D3DMaterial50 *mat);     // +0x10
typedef uint32_t(__attribute__((stdcall)) *Mat2GetHandleFn)(void *self, void *device, uint32_t *pHandle); // +0x18

// IUnknown Release (+0x08): the only layout-stable slot; used for execute buffers and
// material interfaces (game convention: this pushed, callee RET 4).
inline void ComRelease(void *p)
{
    ((uint32_t(__attribute__((stdcall)) *)(void *))(*(void ***)p)[0x08 / 4])(p);
}

// ReleaseInterfaces back-to-front + free the cookie base (004cb459..004cb493 and the
// sibling failure tails; 0x004cadd0 is STextureFrame_ReleaseInterfaces).
void TexFrames_ReleaseAllAndFree(TexFrameEntry *arr)
{
    if (arr == NULL)
        return;
    int32_t n = ((int32_t *)arr)[-1];
    if (n > 0)
        Ehvec_Dtor(arr, sizeof(TexFrameEntry), n, STextureFrame_ReleaseInterfaces);
    crt_free((int32_t *)arr - 1);
}

// Zero the 4 dwords of the asset object and free it (004cb501..004cb512-style tails).
void TexAsset_ClearAndFree(TexAssetObj *asset)
{
    asset->name = NULL;
    asset->nFrames = 0;
    asset->frames = NULL;
    asset->pNext = NULL;
    crt_free(asset);
}

// Open-coded head-image-node teardown (004cb3d2..004cb437, the success path and the
// QI-texture failure path): free pixels (+0x10) then palette (+0x0c), zero
// +10/+0c/+04/+00, unlink and Node_Dtor(1) each chain neighbour (double NULL guard
// as in the asm), free the node itself.
void ImgHead_ClearAndFree(ImgNode *head)
{
    if (head->pixels != NULL)
        crt_free(head->pixels);
    if (head->palette != NULL)
        crt_free(head->palette);
    head->pixels = NULL;
    head->palette = NULL;
    head->height = 0;
    head->width = 0;
    if (head->next != NULL) {
        head->next->prev = NULL;
        if (head->next != NULL)
            Node_Dtor(head->next, 1);
    }
    if (head->prev != NULL) {
        head->prev->next = NULL;
        if (head->prev != NULL)
            Node_Dtor(head->prev, 1);
    }
    crt_free(head);
}

} // anonymous namespace (section 2 part 2)

// ============================================================================
// 0x004cbb80: thiscall(ECX = single node or cookie vector), stack = flag byte
// [ESP+0x8] (0x004cbb8a MOV BL,[ESP+0x8]), RET 4, returns this.
// flag&2: cookie vector: n=[this-4], last-to-first: if handle+device set, DeleteMatrix
// (device vtable +0x48, slot verified in I75), zero handle, crt_free(keyframes), zero
// the eight listed fields, then free the cookie base and return.
// Else single: same teardown of one node, flag&1 additionally frees the node.
// ============================================================================
void *__attribute__((thiscall)) SModelSubNode_VectorDeletingDestructor(SModelSubNode *self, uint32_t flags)
{
    if (flags & 2) {
        int32_t n = ((int32_t *)self)[-1]; // cookie (004cbb93)
        SModelSubNode *p = self + n;
        for (int32_t i = n; i > 0; i--) {
            p--;
            if (p->hD3DMatrix != 0 && p->pD3DDevice != NULL)
                ((Dev2DeleteMatrixFn)(*(void ***)p->pD3DDevice)[0x48 / 4])(p->pD3DDevice, p->hD3DMatrix);
            p->hD3DMatrix = 0;
            crt_free(p->pKeyframes);
            p->pParentMatrix = NULL;
            p->hD3DMatrix = 0;
            p->wFlags88 = 0;
            p->nAnimChannel = 0;
            p->nLocatorId = 0;
            p->pD3DDevice = NULL;
            p->pKeyframes = NULL;
            p->nNumKeyframes = 0;
        }
        crt_free((int32_t *)self - 1); // cookie base (004cbc08)
        return self;
    }
    if (self->hD3DMatrix != 0 && self->pD3DDevice != NULL)
        ((Dev2DeleteMatrixFn)(*(void ***)self->pD3DDevice)[0x48 / 4])(self->pD3DDevice, self->hD3DMatrix);
    self->hD3DMatrix = 0;
    crt_free(self->pKeyframes);
    self->pParentMatrix = NULL;
    self->hD3DMatrix = 0;
    self->wFlags88 = 0;
    self->nAnimChannel = 0;
    self->nLocatorId = 0;
    self->pD3DDevice = NULL;
    self->pKeyframes = NULL;
    self->nNumKeyframes = 0;
    if (flags & 1)
        crt_free(self);
    return self;
}
RE_REPLACE_SIG(0x004cbb80, SModelSubNode_VectorDeletingDestructor, "asource/explore_world.cpp", "538a5c2408");

// ============================================================================
// 0x004cbc90: thiscall(ECX = patch node), stack = flag byte [ESP+0x8], RET 4, returns
// this. Recursively tears down the +0x0c chain, zeroes the node, flag&1 frees it.
// ============================================================================
void *__attribute__((thiscall)) SAnimTexPatchNode_ScalarDeletingDestructor(SAnimTexPatchNode *self, uint32_t flags)
{
    if (self->pNext != NULL)
        SAnimTexPatchNode_ScalarDeletingDestructor(self->pNext, 1); // 0x004cbc9a
    self->pTexAsset = NULL;
    self->nChannelIdx = 0;
    self->uCmdOffset = 0;
    self->pNext = NULL;
    if (flags & 1)
        crt_free(self);
    return self;
}
RE_REPLACE_SIG(0x004cbc90, SAnimTexPatchNode_ScalarDeletingDestructor, "asource/explore_world.cpp", "568bf18b4e");

// ============================================================================
// 0x004cbe30: thiscall(ECX = model asset), RET 0. Frees the name, then for every
// LOD*group slot of ppGroups the cookie vector of SModelMeshGroup (sub-node vector
// via Ehvec_Dtor(0x004ad410 dtor) + cookie free, patch chain teardown, exec-buffer
// Release + magic guard 0x87654321), clears the slot; finally frees paGroupCounts and
// ppGroups and NULLs pName/paGroupCounts/ppGroups. The group count product is re-read from
// the fields each loop iteration (as the original does).
// ============================================================================
void __attribute__((thiscall)) CModelAsset_Dtor(CModelAsset *self)
{
    if (self->pName != NULL)
        crt_free(self->pName);

    int32_t total = (int32_t)self->nDamageStates * (int32_t)self->nNumLODs; // 0x004cbe4b
    int32_t idx = 0;
    if (total > 0) {
        do {
            SModelMeshGroup *arr = self->ppGroups[idx];
            if (arr != NULL) {
                int32_t n = ((int32_t *)arr)[-1]; // cookie (0x004cbe73)
                for (int32_t i = n; i > 0; i--) {
                    SModelMeshGroup *g = arr + i - 1;
                    if (g->pSubNodes != NULL) { // 0x004cbe8f
                        int32_t ns = ((int32_t *)g->pSubNodes)[-1];
                        Ehvec_Dtor(g->pSubNodes, sizeof(SModelSubNode), ns, SModelSubNode_Destroy);
                        crt_free((int32_t *)g->pSubNodes - 1);
                    }
                    SAnimTexPatchNode *pa = g->pPatches;
                    g->pSubNodes = NULL;
                    g->nNumSubNodes = 0;
                    if (pa != NULL) { // 0x004cbeb9: open-coded chain teardown
                        if (pa->pNext != NULL)
                            SAnimTexPatchNode_ScalarDeletingDestructor(pa->pNext, 1);
                        pa->pTexAsset = NULL;
                        pa->nChannelIdx = 0;
                        pa->uCmdOffset = 0;
                        pa->pNext = NULL;
                        crt_free(pa);
                    }
                    void *eb = g->pExecuteBuffer; // 0x004cbee8
                    g->pPatches = NULL;
                    if (eb != NULL)
                        ComRelease(eb);
                    g->pExecuteBuffer = NULL;
                    g->uMagicGuard = 0x87654321; // 0x004cbf05
                }
                crt_free((int32_t *)arr - 1); // cookie base (0x004cbf16)
            }
            self->ppGroups[idx] = NULL; // 0x004cbf1c
            idx++;
        } while (idx < (int32_t)self->nDamageStates * (int32_t)self->nNumLODs);
    }

    if (self->paGroupCounts != NULL)
        crt_free(self->paGroupCounts);
    if (self->ppGroups != NULL)
        crt_free(self->ppGroups);
    self->pName = NULL;
    self->paGroupCounts = NULL;
    self->ppGroups = NULL;
}
RE_REPLACE_SIG(0x004cbe30, CModelAsset_Dtor, "asource/explore_world.cpp", "83ec0c5355");

// ============================================================================
// 0x004cbfb0: cdecl, RET 0. Registers the "default white" material unless
// CMaterialAsset_FindByName already finds it (0x004cbfb0 starts MOV EDX,[0x005bdd78]).
// Allocates a 0x14-byte node (Mem_Alloc 0x00523420), dups the name, CreateMaterial on
// g_pD3DContext_5fd488 (vtable +0x18), SetMaterial (material vtable +0x10) with the
// all-1.0 0x50-byte material, GetHandle (material vtable +0x18) on g_pD3DDevice_5fd48c,
// then links the node at the head of g_pMaterialAssetList_5bdd78. On CreateMaterial
// failure the node is cleaned and dropped (PREP/audit).
// ============================================================================
void __cdecl LoadUnit_EnsureDefaultWhiteMaterial(void)
{
    if (CMaterialAsset_FindByName(g_Str_DefaultWhiteMatName,
                                  (CMaterialAsset *)(void *)g_pMaterialAssetList_5bdd78) != NULL)
        return;

    D3DMaterial50 mat; // exact stores per 0x004cbfce..0x004cc04d (see struct comment)
    memset(&mat, 0, sizeof(mat));
    mat.dwSize = sizeof(mat); // 0x50 (004cbfdd)
    // 8 consecutive 1.0f stores at +0x04..+0x20: 004cbfe5,fe d,ffd,005,00d,015,01d all
    // write 0x3f800000 (F5/A964f: the reply had only 5, leaving ambient G/B/A at 0).
    mat.c0a[0] = mat.c0a[1] = mat.c0a[2] = mat.c0a[3] =
        mat.c0a[4] = mat.c0a[5] = mat.c0a[6] = mat.c0a[7] = 1.0f;
    mat.c1[0] = mat.c1[1] = mat.c1[2] = mat.c1[3] = 1.0f;                  // 004cc03d..25
    mat.u48 = 0;                                  // 004cc04d (EBX)
    mat.u4c = 1;                                  // 004cc045

    CMaterialAsset *node = (CMaterialAsset *)Mem_Alloc(sizeof(CMaterialAsset));
    if (node != NULL) {
        node->pszName = NULL;
        node->unk_04 = 0;
        node->hMaterial = 0;
        node->pMat2 = NULL;
        node->pNext = NULL;
    }
    if (node == NULL)
        return;

    node->pszName = String_Duplicate(g_Str_DefaultWhiteMatName);
    node->unk_04 = 0;

    void *ctx = (void *)g_pD3DContext_5fd488;
    uint32_t hr = ((D3D2CreateMaterialFn)(*(void ***)ctx)[0x18 / 4])(ctx, &node->pMat2, NULL);
    if (hr != 0) {
        if (node->pszName != NULL)
            crt_free(node->pszName);
        void *mt = node->pMat2;
        node->pszName = NULL;
        node->unk_04 = 0;
        node->hMaterial = 0;
        if (mt != NULL)
            ComRelease(mt);
        node->pMat2 = NULL;
        node->pNext = NULL;
        crt_free(node);
        return;
    }

    void *mt = node->pMat2;
    ((Mat2SetMaterialFn)(*(void ***)mt)[0x10 / 4])(mt, &mat);
    mt = node->pMat2;
    ((Mat2GetHandleFn)(*(void ***)mt)[0x18 / 4])(mt, (void *)g_pD3DDevice_5fd48c, &node->hMaterial);

    node->pNext = (CMaterialAsset *)(void *)g_pMaterialAssetList_5bdd78;
    g_pMaterialAssetList_5bdd78 = (CMaterialAssetRe *)(void *)node;
}
RE_REPLACE_SIG(0x004cbfb0, LoadUnit_EnsureDefaultWhiteMaterial, "asource/explore_world.cpp", "8b1578dd5b");

// ============================================================================
// 0x004cc110: fastcall(ECX = CModelAsset **ppTable, EDX = nCount), plain RET.
// Already referenced by name in explore.cpp:4476 (I75 shutdown path). For each
// non-NULL slot: unlink the asset from the CPtrList at 0x005be078 (cursor fields
// 0x005be080/0x005be088 maintained as in the asm; CPtrList_ResetCursorToHead/CPtrList_RemoveAtCursor helpers),
// then run the inlined CModelAsset scalar-deleting-dtor (sub-node vectors go through
// SModelSubNode_VectorDeletingDestructor(3), patch chains through the (1) dtor, group
// exec-buffer release through SModelMeshGroup_ReleaseExecuteBuffer), free +0x4E/+0x52 and the asset itself,
// clear the slot. Always zeroes the three current-material bytes g_MatR/g_MatG/g_MatB
// (0x005be0b8/bc/c0 - same reset as CTextureAsset_DestroyList in texture_asset.cpp).
// ============================================================================
void __attribute__((fastcall)) ModelRegistry_DestroyModelTable(CModelAsset **ppTable, int32_t nCount)
{
    if (nCount > 0) {
        int32_t i = 1;
        CModelAsset **ppCur = ppTable;
        do {
            if (*ppCur != NULL) {
                // 0x004cc13e: clear the remaining non-NULL slots (faithful: those
                // pointers are never destroyed; the original leaves them dangling).
                if (i < nCount) {
                    CModelAsset **ppScan = ppCur + 1;
                    for (int32_t j = nCount - i; j != 0; j--, ppScan++)
                        if (*ppScan != NULL)
                            *ppScan = NULL;
                }

                // 0x004cc15a: init the cursor at the head.
                CModelAsset *model = *ppCur;
                CPtrListNode *node = (CPtrListNode *)g_ModelAssetPtrList_5be078.head; // MOV EAX,[0x005be078] = head (old g_ModelList_Head)
                uint32_t uIdx = (node != NULL) ? 1u : 0u;
                g_ModelList_Cursor = node;
                g_ModelList_CursorIdx = uIdx;

                // 0x004cc178: search by data pointer; unlink if found.
                if (uIdx != 0) {
                    for (;;) {
                        if (model == (CModelAsset *)node->pData)
                            break;
                        if (node != NULL) {
                            node = node->pNext;
                            uIdx++;
                            g_ModelList_Cursor = node;
                            g_ModelList_CursorIdx = uIdx;
                            if (node == NULL) {
                                uIdx = 0;
                                g_ModelList_CursorIdx = 0;
                            }
                        } else {
                            // 0x004cc19d: cursor refresh (helper body not read this session)
                            CPtrList_ResetCursorToHead((CPtrListNode **)&g_ModelAssetPtrList_5be078);
                            node = g_ModelList_Cursor;
                            uIdx = g_ModelList_CursorIdx;
                        }
                        if (uIdx == 0)
                            break;
                    }
                    if (uIdx != 0)
                        CPtrList_RemoveAtCursor((CPtrListNode **)&g_ModelAssetPtrList_5be078); // 0x004cc1b6: unlink at cursor
                }

                // 0x004cc1c4: inlined scalar deleting destructor (same shape as
                // CModelAsset_Dtor above, with the group teardowns via helpers).
                if (model != NULL) {
                    if (model->pName != NULL)
                        crt_free(model->pName);

                    int32_t total = (int32_t)model->nDamageStates * (int32_t)model->nNumLODs;
                    int32_t gidx = 0;
                    if (total > 0) {
                        do {
                            SModelMeshGroup *arr = model->ppGroups[gidx];
                            if (arr != NULL) {
                                int32_t n = ((int32_t *)arr)[-1]; // 0x004cc1fa
                                for (int32_t j = n; j > 0; j--) {
                                    SModelMeshGroup *g = arr + j - 1;
                                    if (g->pSubNodes != NULL)
                                        SModelSubNode_VectorDeletingDestructor(g->pSubNodes, 3);
                                    SAnimTexPatchNode *pa = g->pPatches;
                                    g->pSubNodes = NULL;
                                    g->nNumSubNodes = 0;
                                    if (pa != NULL)
                                        SAnimTexPatchNode_ScalarDeletingDestructor(pa, 1);
                                    g->pPatches = NULL;
                                    SModelMeshGroup_ReleaseExecuteBuffer(g); // exec-buffer release + guard (0x004cc23e?)
                                }
                                crt_free((int32_t *)arr - 1);
                            }
                            model->ppGroups[gidx] = NULL; // 0x004cc25e
                            gidx++;
                        } while (gidx < (int32_t)model->nDamageStates * (int32_t)model->nNumLODs);
                    }

                    if (model->paGroupCounts != NULL)
                        crt_free(model->paGroupCounts);
                    if (model->ppGroups != NULL)
                        crt_free(model->ppGroups);
                    model->pName = NULL;
                    model->paGroupCounts = NULL;
                    model->ppGroups = NULL;
                    crt_free(model); // scalar free (0x004cc2ac)
                }

                *ppCur = NULL; // 0x004cc2b4
            }
            i++;
            ppCur++;
        } while (i - 1 < nCount);
    }

    // 0x004cc2d5..0x004cc2ee: reset the current-material bytes.
    g_MatR = 0;
    g_MatG = 0;
    g_MatB = 0;
}
RE_REPLACE_SIG(0x004cc110, ModelRegistry_DestroyModelTable, "asource/explore_world.cpp", "83ec10538b");

// ============================================================================
// 0x004cbf70: ModelRegistry_RegisterModelEntry - fastcall(ECX = table base of the
// 0x20-byte ModelRegistryEntry rows, EDX = the +0x04 filename, plus 6 stack args,
// RET 0x18). Body 57 bytes, decomp/strat_all.asm 004cbf70..004cbfa6 re-read in
// session 395: PUSH ESI + MOV ESI,[ESP+0x8] = row index arg; SHL EAX,0x5 +
// ADD EAX,ECX at 004cbf75..7a (i686 32-bit pTable[index] arithmetic wraps
// identically). Stores: 004cbf80 [EAX+0x04]=EDX; stack args 2..5 ->
// [EAX+0x0c]/[+0x10]/[+0x14] at 004cbf87/8e/95; 004cbf9c [EAX+0x08]=ESI; args
// 6..7 -> [EAX+0x18]/[EAX+0x1c] at 004cbf9f/a2. +0x00 (asset) is never written.
// POP ESI 004cbfa5; RET 0x18 (0x004cbfa6 c2 18 00, six stack args).
// Callers (fnctx session 395): 0x0045a624/0x0045a810 (LoadWorldModels, world
// editor) and 0x004a96c8/0x004aa4b1 (0x004a7c10, I74). explore.cpp:3827 and
// world.cpp:1036 call it through their RE_FUNC macros at this VA; after the
// sig-checked patch those calls land in this rebuild.
// ============================================================================
void __attribute__((fastcall)) ModelRegistry_RegisterModelEntry(
    ModelRegistryEntry *pTable, const char *filename, int32_t nIndex,
    CModelAsset **ppAssets, int32_t nCapacity, int32_t flags, int32_t tag,
    int32_t unk_1c)
{
    ModelRegistryEntry *pEntry = &pTable[nIndex]; // 004cbf75..7a SHL 0x5 + ADD ECX
    pEntry->filename = filename;  // 004cbf80 [EAX+0x04], EDX
    pEntry->table = ppAssets;     // 004cbf87 [EAX+0x0c]
    pEntry->capacity = nCapacity; // 004cbf8e [EAX+0x10]
    pEntry->flags = flags;        // 004cbf95 [EAX+0x14]
    pEntry->index = nIndex;       // 004cbf9c [EAX+0x08], ESI
    pEntry->tag = tag;            // 004cbf9f [EAX+0x18]
    pEntry->unk_1c = unk_1c;      // 004cbfa2 [EAX+0x1c]
}
RE_REPLACE_SIG(0x004cbf70, ModelRegistry_RegisterModelEntry, "asource/explore_world.cpp", "568b742408");

// ============================================================================
// 0x004cae90: fastcall(ECX = char *pszName, EDX = bColorKey), plain RET (the caller
// at 0x004a789d does no stack cleanup - texture_asset.cpp:466). Loads an image file,
// scales it to pow2, creates a sysmem 16-bpp DX surface per frame, converts the 8-bit
// index stream, QIs the DDraw/D3D texture pair, optionally uploads it to vidmem,
// colour-keys index 0 and gets the device texture handle. Returns the TexAssetObj;
// +0 is the caller's string (not copied, 004cafc3 MOV [EBX],EDI).
// Verified against decomp/strat_all.asm THIS session: prologue/pow2/count/allocs
// (004cae90..004cb097), the per-frame CreateSurface/QI/Lock/pixel/Unlock/QI block
// (004cb098..004cb21f) and the vidmem + SetColorKey + GetHandle + loop-advance +
// success-tail block (004cb225..004cb446). Failure tails follow the audited PREP
// (Ghidra-C expansion); a few share original tails I did not re-read.
// ============================================================================
TexAssetObj *__attribute__((fastcall)) Texture_Load16BitTextureAssetFromFile(char *pszName, int32_t bColorKey)
{
    char szResolvedPath[0x100]; // original [ESP+0xac] (File_ResolveAssetPath out at +0xb4)
    uint16_t pal16[256];        // original [ESP+0x1ac] (004cb173)
    uint32_t ddck[2] = {0, 0};  // original [ESP+0x38]/[0x3c] (never written in the
                                // prologue window read; PREP/audit: zero)
    void *pSysSurf1 = NULL, *pHwSurf1 = NULL, *pHwSurf2 = NULL, *pHwTex2 = NULL;
    uint32_t hr;
    const uint32_t *texPf = (const uint32_t *)g_SurfaceCapsBlock_574ad0; // dword view of the caps block (D11)

    // 0x004caea2: resolve through the default texture dirs/extensions
    File_ResolveAssetPath(szResolvedPath, pszName, g_TexSearchPaths_566eb8, g_TexExtList_566ec0);

    // 0x004caec9: Image_Load(NULL, path) - extension dispatcher (image_dispatch.cpp)
    ImgNode *pHead = Image_Load(NULL, szResolvedPath);
    if (pHead == NULL) {
        Stratosphere_FatalErrorBox(kStrCantLoadImageFmt, szResolvedPath); // 004caee2/ee8, ADD ESP,8
        return NULL;
    }

    // 0x004caefd: pow2 dims = 1<<ftol(log(dim)/log([0x0053d1d0])), clamped to >= 8
    int32_t nW = TexPow2For(pHead->width);
    if (nW < 8)
        nW = 8;
    int32_t nH = TexPow2For(pHead->height);
    if (nH < 8)
        nH = 8;

    // 0x004caf5b: count the chain nodes
    int32_t nFrames = 0;
    for (ImgNode *p = pHead; p != NULL; p = p->next)
        nFrames++;

    // 0x004caf6f: new(0x10), four-dword init or NULL
    TexAssetObj *asset = (TexAssetObj *)Mem_Alloc(sizeof(TexAssetObj));
    if (asset != NULL) {
        asset->name = NULL;
        asset->nFrames = 0;
        asset->frames = NULL;
        asset->pNext = NULL;
    }
    if (asset == NULL) {
        Stratosphere_FatalErrorBox(kStrOutOfMemory); // 004caf92
        CImageFrame_DestroyChain(pHead);   // 004cafa5
        crt_free(pHead);                   // 004cafab
        return NULL;
    }
    asset->name = pszName; // 004cafc3
    asset->frames = NULL;
    asset->pNext = NULL;
    asset->nFrames = (uint32_t)nFrames; // 004cafd2

    // 0x004cafd5: cookie block nFrames*12+4; [raw]=count; entries zeroed
    int32_t *raw = (int32_t *)Mem_Alloc((size_t)nFrames * sizeof(TexFrameEntry) + 4);
    TexFrameEntry *frames = NULL;
    if (raw != NULL) {
        *raw = (uint32_t)nFrames; // 004cafe8
        frames = (TexFrameEntry *)(raw + 1);
        for (int32_t i = 0; i < nFrames; i++) {
            frames[i].pDDSurface = NULL;
            frames[i].pD3DTex2 = NULL;
            frames[i].hTexture = 0;
        }
    }
    asset->frames = frames; // 004cb007

    if (frames == NULL) {
        Stratosphere_FatalErrorBox(kStrOutOfMemory); // 004cb00c
        if (asset->name != NULL)
            crt_free(asset->name); // 004cb01b - frees the CALLER's string: WATCH in RE_NOTES
        if (asset->frames != NULL)
            STextureFrame_Destroy(asset->frames, 3); // unreachable (frames==NULL); PREP
        TexAsset_ClearAndFree(asset);    // 004cb036..004cb042: zero 4 fields, free(EBX)
        CImageFrame_DestroyChain(pHead); // 004cb050
        crt_free(pHead);                 // 004cb056
        return NULL;
    }

    // 0x004cb06b: second explicit zeroing loop (faithful duplicate of the one above)
    for (int32_t i = 0; i < nFrames; i++) {
        asset->frames[i].pDDSurface = NULL;
        asset->frames[i].pD3DTex2 = NULL;
        asset->frames[i].hTexture = 0;
    }

    int32_t foff = 0;      // EBP = 12*frameIdx (ADD EBP,0xC at 004cb3be)
    ImgNode *node = pHead; // [ESP+0x1c]

    do {
        TexFrameEntry *fe = &frames[foff / 12];

        // 0x004cb098: scale the node in place (stack pushes h,w = (this, w, h), RET 8)
        CBitmapImage_ScaleNearestNeighbor(node, nW, nH);

        // ---- 0x004cb0ab: sysmem TEXTURE|SYSTEMMEMORY surface ----
        uint32_t ddsd[0x1C];
        memset(ddsd, 0, sizeof(ddsd));
        ddsd[0] = 0x6C;    // dwSize (004cb0dc)
        ddsd[1] = 0x1007;  // CAPS|HEIGHT|WIDTH|PIXELFORMAT (004cb0e4)
        ddsd[2] = (uint32_t)nH; // +0x08 dwHeight (004cb0c3, ESI = [0x24])
        ddsd[3] = (uint32_t)nW; // +0x0C dwWidth  (004cb0c7, ECX = [0x20])
        for (int i = 0; i < 8; i++)
            ddsd[0x48 / 4 + i] = texPf[i]; // runtime DDPIXELFORMAT block @0x00574ad0
        ddsd[0x68 / 4] = 0x1800;           // DDSCAPS_TEXTURE|SYSTEMMEMORY (004cb0ec)
        pSysSurf1 = NULL;
        void *pDD = g_pSfcFactory_5fe224;
        hr = ((DsCreateSurfaceFn)(*(void ***)pDD)[0x18 / 4])(pDD, ddsd, &pSysSurf1, NULL);
        if (hr != 0) {
            Stratosphere_FatalErrorBox(kStrCreateSurfFailedFmt, DD_ErrorString(hr)); // 004cb447..004cb459
            TexFrames_ReleaseAllAndFree(asset->frames);              // 004cb45c..004cb493
            if (asset->name != NULL)                                 // PREP extras (shared
                crt_free(asset->name);                               // tail 0x004cb965 not
            if (asset->frames != NULL)                               // re-read; PREP shape
                STextureFrame_Destroy(asset->frames, 3);
            TexAsset_ClearAndFree(asset);
            CImageFrame_DestroyChain(pHead);
            crt_free(pHead);
            return NULL;
        }

        // 0x004cb111: QI IDirectDrawSurface2 straight into entry+0x00, drop surf1 ref
        hr = ((ComQueryInterfaceFn)(*(void ***)pSysSurf1)[0])(pSysSurf1, g_iid_53b7f0,
                                                              (void **)&fe->pDDSurface);
        ComRelease(pSysSurf1); // 004cb130
        if (hr != 0) {
            CImageFrame_DestroyChain(pHead);        // 004cb498 (head FIRST here)
            crt_free(pHead);                        // 004cb4a4
            TexFrames_ReleaseAllAndFree(asset->frames); // 004cb4a9..004cb4d8
            if (asset->name != NULL)
                crt_free(asset->name);              // 004cb4dd
            if (asset->frames != NULL)
                STextureFrame_Destroy(asset->frames, 3); // 004cb4f3 (double-processes the
            TexAsset_ClearAndFree(asset);                // just-freed block: as the PREP
            return NULL;                                 // read it in the Ghidra C)
        }

        // ---- 0x004cb13d: Lock(rect=0, desc, flags=0, outer=0) slot +0x64 ----
        uint32_t lockDesc[0x1C];
        memset(lockDesc, 0, sizeof(lockDesc));
        lockDesc[0] = 0x6C; // only dwSize is stored (004cb14b)
        hr = ((DsLockFn)(*(void ***)fe->pDDSurface)[0x64 / 4])(fe->pDDSurface, NULL, lockDesc, 0, NULL);
        if (hr != 0) {
            ComRelease(fe->pDDSurface);                                   // PREP order
            Stratosphere_FatalErrorBox(kStrLockSurfFailedFmt, DD_ErrorString(0));         // PREP: hr 0
            TexFrames_ReleaseAllAndFree(asset->frames);
            if (asset->name != NULL)
                crt_free(asset->name);
            if (asset->frames != NULL)
                STextureFrame_Destroy(asset->frames, 3);
            TexAsset_ClearAndFree(asset);
            CImageFrame_DestroyChain(pHead);
            crt_free(pHead);
            return NULL;
        }

        // 0x004cb16f: palette -> 16 bpp (0x004c9a60), index 0 forced black on colour-key,
        // then byte*2 writes per row over lPitch (desc+0x10), lpSurface at desc+0x24.
        Palette_Convert24To16(node->palette, pal16);
        if (bColorKey != 0)
            pal16[0] = 0; // 004cb185..8f
        uint8_t *srcPix = node->pixels;
        uint8_t *base = (uint8_t *)(uintptr_t)lockDesc[0x24 / 4];
        int32_t pitch = (int32_t)lockDesc[0x10 / 4];
        for (int32_t y = 0; y < nH; y++) {
            uint16_t *dst = (uint16_t *)(base + (size_t)y * (size_t)pitch);
            for (int32_t x = 0; x < nW; x++)
                dst[x] = pal16[*srcPix++];
        }

        // 0x004cb1e5: Unlock(this, 0) slot +0x80
        ((DsUnlockFn)(*(void ***)fe->pDDSurface)[0x80 / 4])(fe->pDDSurface, NULL);

        // 0x004cb1f8: QI IDirect3DTexture2 into entry+0x04
        hr = ((ComQueryInterfaceFn)(*(void ***)fe->pDDSurface)[0])(fe->pDDSurface, g_iidTex2_53b8c0,
                                                                   (void **)&fe->pD3DTex2);
        if (hr != 0) {
            ComRelease(fe->pDDSurface); // PREP-guarded; the original tail 0x004cb5c6
            Stratosphere_FatalErrorBox(kStrCreateTexObjFailedFmt, DD_ErrorString(0)); // releases unguarded
            TexFrames_ReleaseAllAndFree(asset->frames);
            if (asset->name != NULL)
                crt_free(asset->name);
            if (asset->frames != NULL)
                Ehvec_Dtor(asset->frames, sizeof(TexFrameEntry), (int32_t)asset->nFrames,
                           STextureFrame_ReleaseInterfaces); // PREP variant of the loop
            if (asset->frames != NULL)
                crt_free((int32_t *)asset->frames - 1);
            TexAsset_ClearAndFree(asset);
            ImgHead_ClearAndFree(pHead); // 004cb5ef..004cb634 (open-coded, not DestroyChain)
            return NULL;
        }

        // ---- 0x004cb219: vidmem upload when [0x005fdc74] != 0 (see section header) ----
        if (g_IsSoftwareRenderer_5fdc74 != 0) {
            uint32_t ddsdHw[0x1C];
            memset(ddsdHw, 0, sizeof(ddsdHw));
            ddsdHw[0] = 0x6C;
            ddsdHw[1] = 0x1007;
            ddsdHw[2] = (uint32_t)nH;
            ddsdHw[3] = (uint32_t)nW;
            for (int i = 0; i < 8; i++)
                ddsdHw[0x48 / 4 + i] = texPf[i];
            ddsdHw[0x68 / 4] = 0x04001000; // DDSCAPS_TEXTURE|ALLOCONLOAD: 004cb277 MOV [ESP+0xac],0x4001000
                                           // at ESP=desc-0x44 -> desc+0x68 (was 0x808 until 2026-11-08:
                                           // DDERR_INVALIDCAPS, 'Create surface failed' on mission load)
            pHwSurf1 = NULL;
            pDD = g_pSfcFactory_5fe224;
            hr = ((DsCreateSurfaceFn)(*(void ***)pDD)[0x18 / 4])(pDD, ddsdHw, &pHwSurf1, NULL);
            if (hr != 0) {
                Stratosphere_FatalErrorBox(kStrCreateSurfFailedFmt, DD_ErrorString(hr));
                ComRelease(fe->pD3DTex2); // the original releases entry+4 then entry+0
                ComRelease(fe->pDDSurface); // (004cb5c6 head); PREP-guarded order kept
                TexFrames_ReleaseAllAndFree(asset->frames);
                if (asset->name != NULL)
                    crt_free(asset->name);
                if (asset->frames != NULL)
                    Ehvec_Dtor(asset->frames, sizeof(TexFrameEntry), (int32_t)asset->nFrames,
                               STextureFrame_ReleaseInterfaces);
                if (asset->frames != NULL)
                    crt_free((int32_t *)asset->frames - 1);
                TexAsset_ClearAndFree(asset);
                return NULL;
            }
            // QI IDirectDrawSurface2 on the ALLOCONLOAD surface, drop the +0 ref
            hr = ((ComQueryInterfaceFn)(*(void ***)pHwSurf1)[0])(pHwSurf1, g_iid_53b7f0,
                                                                 &pHwSurf2);
            ComRelease(pHwSurf1); // 004cb271 [EDX+0x08]
            pHwSurf1 = NULL;
            if (hr != 0) {
                Stratosphere_FatalErrorBox(kStrQISurfFailedFmt, DD_ErrorString(hr));
                ComRelease(fe->pD3DTex2);
                ComRelease(fe->pDDSurface);
                TexFrames_ReleaseAllAndFree(asset->frames);
                if (asset->name != NULL)
                    crt_free(asset->name);
                if (asset->frames != NULL)
                    STextureFrame_Destroy(asset->frames, 3); // PREP (tail 0x004cb7a0 area)
                TexAsset_ClearAndFree(asset);
                return NULL;
            }
            // QI IDirect3DTexture2 on the vidmem surface
            hr = ((ComQueryInterfaceFn)(*(void ***)pHwSurf2)[0])(pHwSurf2, g_iidTex2_53b8c0,
                                                                 &pHwTex2);
            if (hr != 0) {
                ComRelease(fe->pDDSurface);
                Stratosphere_FatalErrorBox(kStrCreateTexObjFailedFmt, DD_ErrorString(0));
                TexFrames_ReleaseAllAndFree(asset->frames);
                if (asset->name != NULL)
                    crt_free(asset->name);
                if (asset->frames != NULL)
                    STextureFrame_Destroy(asset->frames, 3);
                TexAsset_ClearAndFree(asset);
                return NULL;
            }
            // 0x004cb2eb: Load(this=pHwTex2, src=entry.d3DTex2) slot +0x18.
            // 004cb2f0 JNZ 0x004cb8ac (verified in asm this session): tail = box
            // (0x00566758), XOR EAX,EAX, POP regs, ADD ESP,0x39c, RET -> the original
            // RETURNS NULL with NO cleanup. Earlier "JUMPS ON into the swap" comment
            // was wrong; A964e (2nd check A764e FIXED) confirms. The missing frees
            // (asset, frames, sysmem pair) are the original's leak: kept as-is.
            hr = ((Tex2LoadFn)(*(void ***)pHwTex2)[0x18 / 4])(pHwTex2, fe->pD3DTex2);
            if (hr != 0) {
                Stratosphere_FatalErrorBox(kStrNoHwTextureLoad); // 0x004cb8ac
                return NULL;
            }
            // 0x004cb2f6..0x004cb32f: release the sysmem pair, store the vidmem pair,
            // clear the two locals (XOR ESI/EDI stores 0 at [0x28]/[0x30]).
            ComRelease(fe->pD3DTex2);
            ComRelease(fe->pDDSurface);
            fe->pD3DTex2 = pHwTex2;   // 004cb317
            fe->pDDSurface = pHwSurf2; // 004cb324
            pHwTex2 = NULL;
            pHwSurf2 = NULL;
            // 0x004cb330: GetSurfaceDesc(this, &desc) slot +0x58 on the vidmem surface;
            // 004cb357 JNZ 0x004cb8c6 and the VIDMEM gate 004cb367 JZ 0x004cb8e0 both
            // box, XOR EAX,EAX, POP regs, ADD ESP,0x39c and RET NULL with NO cleanup
            // (tails read in asm this session). A964e findings 2+3: returns were missing.
            uint32_t descHw[0x1C];
            memset(descHw, 0, sizeof(descHw));
            descHw[0] = 0x6C;
            hr = ((DsGetSurfaceDescFn)(*(void ***)fe->pDDSurface)[0x58 / 4])(fe->pDDSurface, descHw);
            if (hr != 0) {
                Stratosphere_FatalErrorBox(kStrNoSurfDescription); // 0x004cb8c6
                return NULL;
            }
            if ((descHw[0x68 / 4] & 0x4000) == 0) { // VIDMEM bit gate (004cb35d..67)
                Stratosphere_FatalErrorBox(kStrOutOfVideoMemory);   // 0x004cb8e0
                return NULL;
            }
        }

        // 0x004cb36f: source colour key on entry.pDDSurface (DDCKEY_SRCBLT=8, slot +0x74)
        if (bColorKey != 0)
            ((DsSetColorKeyFn)(*(void ***)fe->pDDSurface)[0x74 / 4])(fe->pDDSurface, 8, ddck);

        // 0x004cb389: GetHandle(device [0x005fd48c], &entry.hTexture) slot +0x10
        hr = ((Tex2GetHandleFn)(*(void ***)fe->pD3DTex2)[0x10 / 4])(fe->pD3DTex2,
                                                                    (void *)g_pD3DDevice_5fd48c,
                                                                    &fe->hTexture);
        if (hr != 0) {
            ComRelease(fe->pD3DTex2);   // 0x004cb6c0 tail head (PREP-guarded)
            fe->pD3DTex2 = NULL;
            ComRelease(fe->pDDSurface);
            fe->pDDSurface = NULL;
            Stratosphere_FatalErrorBox(kStrGetTexHandleFailedFmt, DD_ErrorString(hr));
            TexFrames_ReleaseAllAndFree(asset->frames);
            if (asset->name != NULL)
                crt_free(asset->name);
            if (asset->frames != NULL)
                STextureFrame_Destroy(asset->frames, 3); // 0x004cb6f5 PUSH 3 / CALL 0x4c8920
            TexAsset_ClearAndFree(asset);
            CImageFrame_DestroyChain(pHead); // 0x004cb701
            crt_free(pHead);                 // 0x004cb707
            return NULL;
        }

        node = node->next; // 0x004cb3ab (+0x14, NULL-guarded)
        foff += 12;        // ADD EBP,0xC
    } while (node != NULL); // 0x004cb3cc

    // 0x004cb3d2..0x004cb437: head-node teardown, open coded (verified this session).
    ImgHead_ClearAndFree(pHead);
    return asset; // 0x004cb43a MOV EAX,EBX
}
RE_REPLACE_SIG(0x004cae90, Texture_Load16BitTextureAssetFromFile, "asource/explore_world.cpp", "81ec9c0300");

// ============================================================================
// SECTION 3 - M060b chunk (Milestone I78, PREP P060a/P060b, session 396):
// default-lighting/LOD-table init, the model-instance world matrix / LOD
// selection, viewport Z-clear, the world lighting rebuild entry, and the
// hierarchical model renderer.
//   0x004d0290 Render_InitDefaultLightingAndLODTable          (__cdecl, RET 0)  self-tested
//   0x004d0990 CModelInstance_ComputeWorldMatrixAndSelectLOD  (fastcall ECX/EDX + 2 stack,
//                                                              RET 0x8)         self-tested
//   0x004d0b80 Render_ClearViewportZBuffer                    (__cdecl, RET 0)  asm-checked
//   0x004d0bd0 Render_RebuildAllFortressAndObjectLighting     (__cdecl, RET 0)  asm-checked
//   0x004d0dd0 CModelInstance_RenderHierarchical              (fastcall ECX = self,
//                                                              EDX = bExecute, stack =
//                                                              bForceLowestLOD, RET 0x4)
//                                                              asm-checked whole (four
//                                                              decomp/strat_all.asm slices
//                                                              004d0dd0..004d1542, session
//                                                              396; 1921 bytes, RET 0x4 at
//                                                              0x004d1533)
// ============================================================================

namespace {

// ---- CModelInstance (0xfc): ONE definition in model_asset.h (included above, HC3) ----

// ---- new .rdata constants / .data globals of this chunk (asm sites cited) ----
// 0x00558e88: menu.cpp names it g_MeshDetailFlag_558e88; 0x004d0990 uses it as the
// auto-LOD-select flag (TEST at 004d09db: != 0 -> threshold table, == 0 -> forced LOD).
#define g_bAutoSelectLOD_558e88 g_MeshDetailFlag_558e88
#define g_nForcedLOD_558e8c     g_dword_558e8c                     // forced LOD index when auto-select is OFF
#define g_nForcedDamage_5bdd80  g_dword_5bdd80                     // forced damage state when auto-select is OFF
#define g_HardwareTnL_574b10    g_HardwareTnL                      // shade mode source (004d02ba..c8 NEG/SBB/AND 3 /INC)
                                                                    //   REP STOSD 004d0297 / writes 004d02d3..)

// Render-state scratch block of CModelInstance_RenderHierarchical (all .data, the
// function communicates through them; every address from the 0x004d0dd0 asm slices
// and the 0x004d0990 C of THIS session):

// Fog manager (single instance at 0x005be600, sky.h CFogTableManager): the renderer
// reads fogMode/+0x10/+0x1c via the absolute globals (004d129b..0x004d12c3) and keeps
// the fog-exec-buffer toggle state at +0x3c (004d1462/0148b/014b3).

// ---- raw DX5 vtable slots used by 0x004d0dd0 / 0x004d0b80 (game COM = stdcall, this
// ---- pushed last, callee pops; Mat2SetMaterialFn already above) ----
typedef uint32_t(__attribute__((stdcall)) *VpClearFn)(void *self, uint32_t nRects,
                                                      const void *pRects, uint32_t dwFlags);
    // viewport vtable +0x30 = IDirect3DViewport::Clear, COM stdcall (callee pops 0x10).
    // The ADD ESP,0x10 at 004d0bc1 frees 0x004d0b80's OWN SUB ESP,0x10 rect local
    // (004d0b80), not the args: as cdecl, the RET at 004d0bc4 would read the rect.
    // (Was cdecl until 2026-11-08: ESP drifted +0x10 per call - W11 crash class.)
typedef int32_t(__attribute__((stdcall)) *ExecBufLock2Fn)(void *self, D3DExecuteBufferDescRaw *pDesc); // +0x10 (004d1166)
typedef int32_t(__attribute__((stdcall)) *ExecBufUnlock2Fn)(void *self);                               // +0x14 (004d144e)
typedef uint32_t(__attribute__((stdcall)) *Mat2GetMaterial2Fn)(void *self, D3DMaterial50 *pMat);       // +0x14 (004d1200)
typedef uint32_t(__attribute__((stdcall)) *DevExecute2Fn)(void *self, void *pExecBuf,
                                                          void *pViewport, uint32_t dwFlags);          // device +0x20 (004d1488/014b0/01506)
typedef uint32_t(__attribute__((stdcall)) *DevSetMatrix2Fn)(void *self, uint32_t hMatrix,
                                                            const void *pMatrix);                     // device +0x40 (004d109f)

// D3DRECT (4 LONGs = 16 bytes, SUB ESP,0x10): [ESP+0x00]=x1 [ESP+0x04]=y1 [ESP+0x08]=x2
// [ESP+0x0C]=y2 (x1/y1/x2 stores [ESP]/[ESP+0x4]/[ESP+0x8] slots E-0x10/E-0xc/E-0x8 at 004d0b94/0b9a/0b9e + the post-PUSH write [ESP+0x10] slot E-0x4 at 0x004d0bb4)
struct D3DRectRaw { int32_t x1, y1, x2, y2; };
static_assert(sizeof(D3DRectRaw) == 0x10, "D3DRectRaw");

// ---- external callees of this chunk (canonical repo names; VAs from the fnctx callee
// ---- lists THIS session) ----
#define Fortress_ResetAllRockVertexColors RE_FUNC(void(__attribute__((cdecl)) *)(void), 0x00431bb0) // fortress lighting rebuild;
        // plain CALL at 004d0bdf, no stack args (ECX value at the site unspecified - PREP keeps cdecl)
#define WorldEditor_GetFirstObjectInLayers \
    RE_FUNC(void *(__attribute__((fastcall)) *)(int32_t nLayerKind, int32_t *pLayerIo), 0x004578f0)
        // scriptvm.cpp:2210 canonical; site 004d0be8/0bed: MOV ECX,5 / LEA EDX,[ESP+4] / no cleanup -> RET 0
#define WorldEditor_GetNextObjectInLayers \
    RE_FUNC(void *(__attribute__((fastcall)) *)(int32_t nLayerKind, int32_t *pLayerIo, void *pCur), 0x00457930)
        // scriptvm.cpp:2212 canonical; 004d0c0f PUSH ESI then CALL -> callee RET 4 (savegame.cpp:114)
#define CFogAndSkyRenderer_UpdateTerrainTileSpecularFogVertices \
    RE_FUNC(int32_t(__attribute__((thiscall)) *)(void *pFogMgr, void *pTileObj), 0x004d56d0)
        // sky.cpp rebuilt (RE_REPLACE_SIG "sky"): site 004d0bfb/0c00 MOV ECX,0x5be600 + PUSH obj+0x50,
        // no caller cleanup -> RET 4. (sky.h declares the rebuild __stdcall(TerrainContainer*); the
        // thiscall form here also matches the original when the sky hook is disabled.)
#define GroundVisibleSet_ResetVertexColors \
    RE_FUNC(void(__attribute__((thiscall)) *)(void *self), 0x0045f4d0) // terrain.cpp rebuilt, plain RET
#define CLODThresholdTable_InitThresholds \
    RE_FUNC(void(__attribute__((thiscall)) *)(void *self, const void *pBaseThresholds, \
                                             uint32_t uLowMul, uint32_t uMedMul), 0x004d4720)
        // explore_render.cpp:2083 rebuilt; RET 0xc (site CALL 0x004d033c + 3 stack args)
#define CLODThresholdTable_SelectLODForDistanceSq \
    RE_FUNC(int32_t(__attribute__((thiscall)) *)(void *self, int32_t nCategory, float fDistSq), 0x004d47f0)
        // explore_render.cpp:2132 rebuilt; RET 8
#define CFogTableManager_LookupFogColorByDistSq \
    RE_FUNC(uint32_t(__attribute__((thiscall)) *)(CFogTableManager *self, float fDistSq), 0x004d1560)
        // NOT rebuilt yet; site 004d130c/01346: MOV ECX,0x5be600, float via FSTP into the pushed
        // arg slot, no caller cleanup -> RET 4
#define SModelSubNode_EvaluateKeyframeAnimation \
    RE_FUNC(void(__attribute__((fastcall)) *)(SModelSubNode *self, const float *pAnimTimes, \
                                              int32_t *pOutHidden), 0x004d1590)
        // NOT rebuilt yet; site 004d0f7c..0x004d0f8f: PUSH 0x5be338 / EDX=animTimes / ECX=node,
        // no caller cleanup -> RET 4
#define Vec3_Length \
    RE_FUNC(float(__attribute__((stdcall)) *)(float x, float y, float z), 0x004d2bd0)
        // explore_render.cpp:1059 rebuilt; RET 0xc (three float pushes at 004d1000..02, no ADD ESP)

} // anonymous namespace (section 3 part 1)

// ============================================================================
// 0x004d0290: __cdecl(void), RET 0. Zeroes the 20-dword default D3DMATERIAL50 block
// at 0x005be298, sets the default material constants (dwSize 0x50 and nine 1.0f
// floats), the default shade mode at 0x005be2e4 (4 when g_HardwareTnL != 0 else 1,
// NEG/SBB/AND 3 /INC) and re-inits the LOD threshold table (0x005be1b8) from the
// base thresholds 0x00566ab0 and the preset multipliers 0x00566aa4/a8.
// Self-tested (fast path: PREP P060a, Argon audit OK).
// ============================================================================
void __cdecl Render_InitDefaultLightingAndLODTable(void)
{
    for (int i = 0; i < 20; ++i)          // 0x004d0290..0x004d029d (REP STOSD)
        g_DefaultMatRaw[i] = 0;
    uint32_t uLowMul = g_uLODPresetLowMul; // 0x004d029f..0x004d02b5
    uint32_t uMedMul = g_uLODPresetMedMul;
    g_DefaultMatRaw[9] = 0;                // re-cleared by name at 0x004d02a8..b5
    g_DefaultMatRaw[10] = 0;
    g_DefaultMatRaw[11] = 0;

    int32_t shadeMode = (g_HardwareTnL_574b10 != 0) ? 4 : 1; // 0x004d02ba..0x004d02c8

    g_DefaultMatRaw[0] = 0x50;             // dwSize (0x004d02d3..)
    g_DefaultMatRaw[5] = 0x3f800000;       // 1.0f x 9 (positions per PREP; table compare in the
    g_DefaultMatRaw[6] = 0x3f800000;       //   self-test pins the exact dword offsets)
    g_DefaultMatRaw[7] = 0x3f800000;
    g_DefaultMatRaw[1] = 0x3f800000;
    g_DefaultMatRaw[2] = 0x3f800000;
    g_DefaultMatRaw[3] = 0x3f800000;
    g_DefaultMatRaw[8] = 0x3f800000;
    g_DefaultMatRaw[4] = 0x3f800000;
    g_DefaultMatRaw[12] = 0x3f800000;
    g_nDefaultShadeMode = shadeMode;       // 0x005be2e4

    CLODThresholdTable_InitThresholds(g_LODTableInstance, g_aLODBaseThresholds, uLowMul, uMedMul);
}                                    // 0x004d033c CALL / RET
RE_REPLACE_SIG(0x004d0290, Render_InitDefaultLightingAndLODTable, "asource/explore_world.cpp", "57b9140000");

// ============================================================================
// 0x004d0990: __attribute__((fastcall))(ECX = self, EDX = pOutLOD, stack =
// pOutDamageOffset, pOutCamMat), RET 0x8.
//   matWorld = matLocal * pParentMatrix (or a plain copy when there is no parent);
//   a copy goes into asset->matWorldCopy; camMat = matWorld * view (0x00558e08).
//   Auto-select (byte 0x00558e88 != 0): distSq = camX^2 + camZ^2 with the x87 chain
//   at 0x004d09e8..0x004d0a1a; FCOMP distSq vs fRadiusSq (0x004d0a3f) and vs 0
//   (0x004d0a61) decide between (distSq + camY^2), 0, and (sqrt(distSq) - fRadius)^2
//   (unordered compares via FCOMP/FNSTSW + TEST AH masks, per the 004d0a3f..0x004d0a9b
//   shapes). LOD = CLODThresholdTable_SelectLODForDistanceSq(category, effDistSq),
//   remapped through g_aLODRemapTable[numLODs*3 + lod] when > 0, then clamped to
//   nNumLODs-1; damage = (damageLevel >= 3) clamped to nDamageStates-1 and scaled by
//   nNumLODs. Forced mode: LOD = g_nForcedLOD_558e8c and damage = g_nForcedDamage_5bdd80
//   with the same clamps.
// Self-tested (fast path: PREP P060a, Argon audit OK; x87 semantics per the prep).
// ============================================================================
void __attribute__((fastcall)) CModelInstance_ComputeWorldMatrixAndSelectLOD(
    CModelInstance *self, int32_t *pOutLOD, int32_t *pOutDamageOffset, float *pOutCamMat)
{
    // 0x004d0998..0x004d09b4
    if (self->pParentMatrix != NULL)
        Mat4_MulAffine(self->matLocal, self->pParentMatrix, self->matWorld);
    else
        memcpy(self->matWorld, self->matLocal, sizeof(self->matWorld));

    // 0x004d09b6..0x004d09c7: asset->matWorldCopy = matWorld
    memcpy(self->model_asset->matWorldCopy, self->matWorld, sizeof(self->matWorld));

    // 0x004d09c9..0x004d09d6: camMat = matWorld * view
    Mat4_MulAffine(self->matWorld, (void *)&g_ViewMat_00558e08, pOutCamMat); // 16-float block view (D11)

    if (g_bAutoSelectLOD_558e88 != 0) {
        // 0x004d09e8..0x004d0a1a: x87 distSqXZ + fRadiusSq FCOMP flags (FNSTSW form).
        // The chain is modelled per instruction (80-bit intermediates, one FSTP).
        float distSqXZ;
        float effDistSq;
        int32_t category;
        uint16_t sw0;

        __asm__ volatile(
            "flds %[camZ]\n\t"
            "flds %[camX]\n\t"
            "fld %%st(1)\n\t"
            "fxch %%st(1)\n\t"
            "fmuls %[camX]\n\t"
            "flds %[radSq]\n\t"
            "fxch %%st(2)\n\t"
            "fmul %%st(3), %%st(0)\n\t"
            "fxch %%st(2)\n\t"
            "fcomps %[zero]\n\t"
            "fxch %%st(1)\n\t"
            "faddp %%st(0), %%st(1)\n\t"
            "fnstsw %[sw0]\n\t"
            "fstps %[distSqXZ]\n\t"
            "fstp %%st(0)\n\t"
            : [distSqXZ] "=m"(distSqXZ), [sw0] "=a"(sw0)
            : [camX] "m"(pOutCamMat[12]), [camZ] "m"(pOutCamMat[14]),
              [radSq] "m"(self->fRadiusSq), [zero] "m"(k_fZero_53d268)
            : "cc");

        // 0x004d0a1a..0x004d0a3d: TEST AH,0x40 / JZ 0x004d0a3f (distSq*0 vs 0 chain)
        if ((sw0 & 0x4000) != 0) {
            __asm__ volatile(
                "flds %[camY]\n\t"
                "fld %%st(0)\n\t"
                "fmul %%st(1), %%st(0)\n\t"
                "fadds %[distSqXZ]\n\t"
                "fstps %[effDistSq]\n\t"
                "fstp %%st(0)\n\t"
                : [effDistSq] "=m"(effDistSq)
                : [camY] "m"(pOutCamMat[13]), [distSqXZ] "m"(distSqXZ)
                : "cc");
            category = self->model_asset->nLODCategory;
        } else {
            // 0x004d0a3f..0x004d0a4e: FCOMP fRadiusSq / TEST AH,0x41
            uint16_t sw1;
            __asm__ volatile(
                "flds %[distSqXZ]\n\t"
                "fcomps %[radSq]\n\t"
                "fnstsw %[sw1]\n\t"
                : [sw1] "=a"(sw1)
                : [distSqXZ] "m"(distSqXZ), [radSq] "m"(self->fRadiusSq)
                : "cc");

            if ((sw1 & 0x4100) != 0) {
                // 0x004d0a89..0x004d0a95: effDistSq = 0
                effDistSq = 0.0f;
                category = self->model_asset->nLODCategory;
            } else {
                // 0x004d0a50..0x004d0a5f: FCOMP 0.0 / TEST AH,0x40
                uint16_t sw2;
                __asm__ volatile(
                    "flds %[distSqXZ]\n\t"
                    "fcomps %[zero]\n\t"
                    "fnstsw %[sw2]\n\t"
                    : [sw2] "=a"(sw2)
                    : [distSqXZ] "m"(distSqXZ), [zero] "m"(k_fZero_53d268)
                    : "cc");

                if ((sw2 & 0x4000) != 0) {
                    // 0x004d0a89..0x004d0a95
                    effDistSq = 0.0f;
                    category = self->model_asset->nLODCategory;
                } else {
                    // 0x004d0a61..0x004d0a85: effDistSq = (sqrt(distSqXZ) - fRadius)^2
                    category = self->model_asset->nLODCategory;
                    __asm__ volatile(
                        "flds %[distSqXZ]\n\t"
                        "fsqrt\n\t"
                        "fsubs %[rad]\n\t"
                        "fld %%st(0)\n\t"
                        "fmul %%st(1), %%st(0)\n\t"
                        "fstps %[effDistSq]\n\t"
                        "fstp %%st(0)\n\t"
                        : [effDistSq] "=m"(effDistSq)
                        : [distSqXZ] "m"(distSqXZ), [rad] "m"(self->fRadius)
                        : "cc");
                }
            }
        }

        // 0x004d0a9b..0x004d0abf: LOD select + remap when > 0
        int32_t lod = CLODThresholdTable_SelectLODForDistanceSq(
            g_LODTableInstance, category, effDistSq);
        *pOutLOD = lod;
        if (lod > 0)
            *pOutLOD = g_aLODRemapTable[(int32_t)self->model_asset->nNumLODs * 3 + lod];

        // 0x004d0ac2..0x004d0b09: damage state + LOD clamps (dmgOffset scaled by nNumLODs)
        int32_t dmg = (self->damageLevel >= 3) ? 1 : 0;
        *pOutDamageOffset = dmg;
        int32_t maxDmg = (int32_t)self->model_asset->nDamageStates - 1;
        if (dmg > maxDmg)
            *pOutDamageOffset = maxDmg;
        int32_t maxLOD = (int32_t)self->model_asset->nNumLODs - 1;
        if (*pOutLOD > maxLOD)
            *pOutLOD = maxLOD;
        *pOutDamageOffset *= (int32_t)self->model_asset->nNumLODs;
        return;
    }

    // 0x004d0b12..0x004d0b3a: forced LOD, clamped to [0, nNumLODs-1]
    int32_t forcedLOD = g_nForcedLOD_558e8c;
    *pOutLOD = forcedLOD;
    int32_t maxLOD = (int32_t)self->model_asset->nNumLODs - 1;
    if (forcedLOD > maxLOD)
        *pOutLOD = maxLOD;
    if (*pOutLOD < 0)
        *pOutLOD = 0;

    // 0x004d0b3a..0x004d0b74: forced damage, clamped to [0, nDamageStates-1], scaled
    *pOutDamageOffset = g_nForcedDamage_5bdd80;
    int32_t maxDmg = (int32_t)self->model_asset->nDamageStates - 1;
    if (*pOutDamageOffset > maxDmg)
        *pOutDamageOffset = maxDmg;
    if (*pOutDamageOffset < 0)
        *pOutDamageOffset = 0;
    *pOutDamageOffset *= (int32_t)self->model_asset->nNumLODs;
}
RE_REPLACE_SIG(0x004d0990, CModelInstance_ComputeWorldMatrixAndSelectLOD, "asource/explore_world.cpp", "53558bd98b");

// ============================================================================
// 0x004d0b80: __cdecl(void), RET 0. D3DRECT from the viewport globals (0x005b71ac/b0
// origin, + 0x005b71b4/b8 size; asm 004d0b83..0bba) and viewport object [0x005fd494]
// (renderer_map.md:310: vtable +0x30 Clear), Clear(1, &rect, 2 /* Z buffer */).
// NOT self-testable (live Direct3D viewport object); asm-checked THIS session (full
// body, decomp/strat_all.asm 004d0b80..0x004d0bc4, RET @0x004d0bc4, caller cleanup
// ADD ESP,0x10 at 004d0bc1 -> cdecl slot).
// ============================================================================
void __cdecl Render_ClearViewportZBuffer(void)
{
    D3DRectRaw rect;
    rect.x1 = g_ViewportX;                       // 004d0b83 / store 004d0b94
    rect.y1 = g_ViewportY;                       // 004d0b8e / store 004d0b9a
    rect.x2 = g_ViewportX + g_ViewportW;         // 004d0b88/0b98 / store 004d0b9e
    rect.y2 = g_ViewportY + g_ViewportH;         // 004d0ba2/0ba7 / store 004d0bb4

    void *pViewport = (void *)g_pD3DRenderer_5fd494;   // MOV EAX,[0x005fd494] 004d0ba9
    ((VpClearFn)(*(void ***)pViewport)[0x30 / 4])(pViewport, 1, &rect, 2); // 004d0bba..0bc1
}
RE_REPLACE_SIG(0x004d0b80, Render_ClearViewportZBuffer, "asource/explore_world.cpp", "83ec10a1ac");

// ============================================================================
// 0x004d0bd0: __cdecl(void), RET 0. Only in game modes 8 and 2 (MOV AL,[0x005ba2dc],
// CMP 8 / CMP 2 at 004d0bd1..0bdd): rebuild fortress lighting (0x00431bb0), then for
// every layer-5 world object (0x004578f0/0x00457930 walk) update the fog/specular
// tile-vertex data at obj+0x50 through the fog manager 0x005be600 (0x004d56d0), and
// finally reset the ground visible-set vertex colors (0x0045f4d0, self 0x005e236c).
// NOT self-testable (live editor layer lists + world state); asm-checked THIS session
// (full body 004d0bd0..0x004d0c27, RET @0x004d0c27).
// ============================================================================
void __cdecl Render_RebuildAllFortressAndObjectLighting(void)
{
    uint8_t nMode = g_GameMode_5ba2dc;          // 004d0bd1
    if (nMode == 8 || nMode == 2) {             // 004d0bd7/0bdb
        Fortress_ResetAllRockVertexColors();                         // 004d0bdf (fortress lighting)

        int32_t nLayerIo;                        // stack slot [ESP+0x4] (uninitialised like
                                                 //   the original's PUSH ECX; the walk sets it)
        for (void *pObj = WorldEditor_GetFirstObjectInLayers(5, &nLayerIo); // 004d0be4..0bed
             pObj != NULL;
             pObj = WorldEditor_GetNextObjectInLayers(5, &nLayerIo, pObj)) { // 004d0c06..0c19
            CFogAndSkyRenderer_UpdateTerrainTileSpecularFogVertices(
                g_FogTableManager_5be600, (uint8_t *)pObj + 0x50);      // 004d0bf8..0c01
        }

        GroundVisibleSet_ResetVertexColors(g_GroundVisibleSet);               // 004d0c1b..0c20
    }
}
RE_REPLACE_SIG(0x004d0bd0, Render_RebuildAllFortressAndObjectLighting, "asource/explore_world.cpp", "51a0dca25b");

// ============================================================================
// 0x004d0dd0: __attribute__((fastcall))(ECX = self, EDX = bExecute, stack =
// bForceLowestLOD), RET 0x4, returns 1 (0 only when the execute-buffer Lock fails).
// The hierarchical model renderer, verified against decomp/strat_all.asm
// 004d0dd0..0x004d1542 THIS session (4 slices; RET 0x4 c2 04 00 at 0x004d1533):
//   004d0ddb..0e00 guards (self, self->model_asset) -> g_pCurModelAsset;
//   004d0e06..0e15 ComputeWorldMatrixAndSelectLOD(self,&g_nCurLODOrGroupIdx,
//     &g_nCurDamageOrNodeIdx,g_MatModelCam) (PUSH 0x5be340 / PUSH 0x5be428 / EDX=
//     0x5be330, RET 8);
//   004d0e1a..0e36 LOD < 0 -> return 1 when bExecute && !bForceLowestLOD, else clamp;
//   004d0e3c..0f0a normal path: grpArr = asset->ppGroups[dmgOffset+lod] and count =
//     asset->paGroupCounts[same] (004d0e52..0e69); when grpArr NULL, damage index =
//     dmgOffset / (short)[asset+0x08] at 004d0e77..0e7e; then the fallback walk
//     (004d0e8e..0ef8) steps lodIdx and damage down storing the last non-NULL group
//     array / count; 004d0efa: still NULL -> return 1;
//   004d0f0d..0f36 bForceLowestLOD: take entry [nNumLODs-1] of both arrays, NULL ->
//     return 1;
//   004d0f3c..0f4b group loop init (g_nCurLODOrGroupIdx = 0, count check);
//   004d0f51..0x004d10c3 sub-node walk: EvaluateKeyframeAnimation(node, self->animTimes,
//     &g_bSubNodeHidden) (004d0f7c..0f8f), matWorld = matLocal * parent or copy
//     (004d0f94..0fb8, REP MOVSD), SetMatrix +0x40 after Mat4_MulAffine(matWorld,
//     view, g_MatSubNodeCam) when hD3DMatrix != 0 (004d0fba..0x004d10a2), billboard
//     variant (byte [node+0x89] & 0x80): column lengths via Vec3_Length stored to
//     g_MatSubNodeCam[0],[9],[6] and [1],[2],[4],[5],[8],[10] zeroed (004d0fef..0x004d107e);
//   004d10c9..0x004d10fb group magic: valid 0x12345678, else pExecuteBuffer != 0 ->
//     FatalError "Attempted to access an invalid execute buffer pointer" (0x005588bc);
//   004d10fd..0x004d1509 (only with buf != 0, g_bSubNodeHidden == 0, bExecute != 0):
//     skip Lock when nothing to patch (chain/verts/custom colors all off) else
//     desc {0x14,0} + Lock vtable +0x10 (hr != 0 -> return 0, 004d1536);
//     anim-texture chain (004d117b..0x004d127c): frame = ftol(animTimes[channel] *
//     (0x0053d284 / asset->fAnimFrameDuration)), material 0x50-byte block at 0x005be3d8
//     Get(vt +0x14)/Set(vt +0x10), handle = frames[frame % nNumFrames].+0x08 written as
//     command {1, handle} at lockedData + node->uCmdOffset;
//     per-vertex fog colours (004d1282..0x004d13f8) when locked && fogMode != 0 &&
//     fog+0x10 == 0 && fog+0x1c == 0 && cached_model_verts: z = dot(v, cam col2)+cam14
//     with ALL products/sums in 80-bit x87 and ONE float rounding of z*z (004d1311..0x004d1341);
//     mode 2 -> +0x14 specular, mode 1 -> +0x10 diffuse, other -> (+0x10 = 0xFFFFFFFF,
//     +0x14 = 0), vertex stride 0x20, source stride 0x0C;
//     custom colours (004d13fa..0x004d142f) into lockedData+0x10 stride 0x20;
//     Unlock vt +0x14 (004d1431..0x004d144e); fog exec toggle (004d1451..0x004d14bd):
//     verts && !active -> fog->execBufEnable (0x005be634) Execute flag 2, active=1;
//     !verts && active -> fog->execBufDisable (0x005be638) flag 2, active=0;
//     then Execute(self buf after re-checking the magic, g_pD3DViewport_5b719c, flag 1)
//     at 004d14f9..0x004d1506 (flag 1 = clipped, 2 = unclipped);
//   004d150d..0x004d1521 group advance (g_nCurLODOrGroupIdx + 1 vs count), return 1.
// NOT self-testable (live D3D device/viewport/execute buffers + unrebuilt callees
// 0x004d1590/0x004d1560). asm-checked whole THIS session.
// ============================================================================
// The CSceneRenderQueue_* callers above used the file-local RE_FUNC macro of this VA's
// canonical name (its patched jmp lands on this body); drop it so the definition
// compiles (scenevis.cpp keeps its own macro of the same canonical name).
#undef CModelInstance_RenderHierarchical
int32_t __attribute__((fastcall)) CModelInstance_RenderHierarchical(
    CModelInstance *self, int32_t bExecute, int32_t bForceLowestLOD)
{
    // 0x004d0ddb..0e00
    if (self == NULL || self->model_asset == NULL)
        return 1;
    g_pCurModelAsset = self->model_asset;   // 004d0dfb (the second TEST is against the
    if (g_pCurModelAsset == NULL)           // 004d0df9/0e00 double TEST, same value)
        return 1;

    // 0x004d0e06..0e15
    CModelInstance_ComputeWorldMatrixAndSelectLOD(
        self, &g_nCurLODOrGroupIdx, &g_nCurDamageOrNodeIdx, g_MatModelCam);

    // 0x004d0e1a..0e36
    int32_t lodIdx = g_nCurLODOrGroupIdx;
    if (lodIdx < 0) {
        if (bExecute != 0 && bForceLowestLOD == 0)
            return 1;
        lodIdx = 0;
        g_nCurLODOrGroupIdx = 0;
    }

    // 0x004d0e3c..0f36: resolve group array + count for (damage, LOD)
    if (bForceLowestLOD == 0) {
        int32_t dmgOffset = g_nCurDamageOrNodeIdx;   // 004d0e44
        CModelAsset *asset = g_pCurModelAsset;       // 004d0e49
        int32_t flatIdx = dmgOffset + lodIdx;        // 004d0e52..0e55 (LEA + SHL 2)
        SModelMeshGroup *grpArr = asset->ppGroups[flatIdx];   // 004d0e5b
        g_pCurMeshGroupArray = grpArr;
        g_nCurMeshGroupCount = asset->paGroupCounts[flatIdx]; // 004d0e61..0e69

        int32_t dmgIdx;
        if (grpArr == NULL) {                        // 004d0e6f
            dmgIdx = dmgOffset / (int32_t)self->model_asset->nNumLODs; // 004d0e71..0e7e
            g_nCurDamageIdx = dmgIdx;
        } else {
            dmgIdx = g_nCurDamageIdx;                // 004d0e85
        }

        if (lodIdx >= 0) {                           // 004d0e8a JL -> 0efa
            do {
                if (grpArr != NULL)                  // 004d0e90 JNZ -> f3c
                    goto render_groups;
                int32_t curDmg = dmgIdx;
                g_nCurDamageOrNodeIdx = curDmg;      // 004d0e9a
                if (curDmg >= 0) {                   // 004d0e9a JL -> eeb
                    do {
                        if (g_pCurMeshGroupArray != NULL)  // 004d0ea2..0eaa
                            break;
                        int32_t nLOD = (int32_t)self->model_asset->nNumLODs; // 004d0eb5
                        g_pCurMeshGroupArray = asset->ppGroups[nLOD * curDmg + lodIdx]; // 004d0ebe..0ec1
                        g_nCurMeshGroupCount = asset->paGroupCounts[nLOD * curDmg + lodIdx]; // 004d0ed0..0ee3
                        curDmg--;                    // DEC ECX 004d0ed9 (after both idx
                        g_nCurDamageOrNodeIdx = curDmg; //   loads; store 004d0edd)
                    } while (curDmg >= 0);           // JNS 004d0ee9
                }
                grpArr = g_pCurMeshGroupArray;       // 004d0eeb
                lodIdx--;                            // 004d0ef1
                g_nCurLODOrGroupIdx = lodIdx;        // 004d0ef2
            } while (lodIdx >= 0);                   // JNS 004d0ef8
        }
        if (grpArr == NULL)                          // 004d0efa
            return 1;
    } else {
        // 0x004d0f0d..0f36: forced lowest LOD = entry [nNumLODs - 1]
        CModelAsset *asset = g_pCurModelAsset;
        int32_t nLOD = (int32_t)asset->nNumLODs;     // MOVSX +0x08 twice (004d0f12/0f23)
        SModelMeshGroup *grpArr = asset->ppGroups[nLOD - 1]; // [EDX*4-4] 004d0f19
        g_pCurMeshGroupArray = grpArr;
        g_nCurMeshGroupCount = asset->paGroupCounts[nLOD - 1]; // 004d0f2c..0f30
        if (grpArr == NULL)
            return 1;                                // 004d0f36
    }

render_groups:
    // 0x004d0f3c..0f4b
    int32_t groupCount = g_nCurMeshGroupCount;
    g_nCurLODOrGroupIdx = 0;
    if (groupCount <= 0)
        return 1;

    int32_t groupIdx = 0;
    do {
        // 0x004d0f51..0x004d10c3: evaluate the sub-node tree of this mesh group
        SModelMeshGroup *grp = &g_pCurMeshGroupArray[groupIdx];
        g_nCurDamageOrNodeIdx = 0;                   // node counter lives in 0x005be428
        if (grp->nNumSubNodes > 0) {
            float *animTimes = self->animTimes;      // LEA EBX,[EBP+0x94] 004d0f70
            int32_t nodeIdx = 0;
            do {
                SModelSubNode *node = &grp->pSubNodes[nodeIdx]; // 004d0f76..0f86
                g_pCurSubNode = node;                // 004d0f89
                SModelSubNode_EvaluateKeyframeAnimation(node, animTimes, &g_bSubNodeHidden);

                node = g_pCurSubNode;                // 004d0f94
                if (node->pParentMatrix != NULL)     // 004d0f99..0f9d
                    Mat4_MulAffine(node->matLocal, node->pParentMatrix, node->matWorld);
                else
                    memcpy(node->matWorld, node->matLocal, 0x40); // REP MOVSD 004d0fad..0fb8

                node = g_pCurSubNode;                // 004d0fba
                if (node->hD3DMatrix != 0) {         // 004d0fbf..0fc4
                    Mat4_MulAffine(node->matWorld, (void *)&g_ViewMat_00558e08, g_MatSubNodeCam); // 16-float block view (D11)
                    node = g_pCurSubNode;            // 004d0fdc
                    if ((((const uint8_t *)&node->wFlags88)[1]) & 0x80) { // TEST [EDX+0x89],0x80
                        // 004d0fef..0x004d107e: normalize the view basis (column lengths).
                        // Reads always precede the store that touches the same slot.
                        float m0 = g_MatSubNodeCam[0], m4 = g_MatSubNodeCam[4], m8 = g_MatSubNodeCam[8];
                        float len0 = Vec3_Length(m0, m4, m8);   // PUSH z,y,x order 004d1000..02
                        float m1 = g_MatSubNodeCam[1], m5 = g_MatSubNodeCam[5], m9 = g_MatSubNodeCam[9];
                        g_MatSubNodeCam[0] = len0;              // FSTP 004d101a
                        float len1 = Vec3_Length(m1, m5, m9);
                        float m2 = g_MatSubNodeCam[2], m6 = g_MatSubNodeCam[6], m10 = g_MatSubNodeCam[10];
                        g_MatSubNodeCam[9] = len1;              // FSTP 004d1039
                        float len2 = Vec3_Length(m2, m6, m10);
                        g_MatSubNodeCam[6] = len2;              // FSTP 004d1046
                        g_MatSubNodeCam[4] = 0.0f;              // MOV 0x0 stores 004d104c..0x004d107e
                        g_MatSubNodeCam[8] = 0.0f;
                        g_MatSubNodeCam[1] = 0.0f;
                        g_MatSubNodeCam[5] = 0.0f;
                        g_MatSubNodeCam[2] = 0.0f;
                        g_MatSubNodeCam[10] = 0.0f;
                    }
                    node = g_pCurSubNode;            // 004d1088
                    void *pDev = (void *)g_pD3DDevice_5fd48c; // MOV EAX,[0x005fd48c]
                    ((DevSetMatrix2Fn)(*(void ***)pDev)[0x40 / 4])(
                        pDev, node->hD3DMatrix, g_MatSubNodeCam); // CALL [vt+0x40] 004d109f
                }

                // 004d10a2..0x004d10c3: node counter + 1, reload group (g_nCurLODOrGroupIdx)
                groupIdx = g_nCurLODOrGroupIdx;
                nodeIdx = g_nCurDamageOrNodeIdx + 1;
                grp = &g_pCurMeshGroupArray[groupIdx];
                g_nCurDamageOrNodeIdx = nodeIdx;
            } while (nodeIdx < grp->nNumSubNodes);
        }

        // 0x004d10c9..0x004d10fb: validate the execute-buffer handle by group magic
        grp = &g_pCurMeshGroupArray[groupIdx];
        void *execBuf;
        if (grp->uMagicGuard == 0x12345678) {
            execBuf = grp->pExecuteBuffer;
        } else {
            if (grp->pExecuteBuffer != NULL)
                Stratosphere_FatalErrorBox(kStrInvalidExecBufPtr);  // "Attempted to access an invalid
            execBuf = NULL;                          //   execute buffer pointer" 0x005588bc
            groupIdx = g_nCurLODOrGroupIdx;          // EDX reload 004d10f5 (after the box)
        }

        // 0x004d10fd..0x004d1509: patch + execute, only when the buffer is valid and
        // the sub-node is visible and bExecute != 0
        if (execBuf != NULL && g_bSubNodeHidden == 0 && bExecute != 0) {
            grp = &g_pCurMeshGroupArray[groupIdx];
            if (grp->pPatches == NULL &&
                self->cached_model_verts == NULL &&
                (g_bEnableCustomColors_5be4a8 == 0 || self->pCustomColors == NULL)) {
                g_bExecBufLocked = 0;                // nothing to patch: 004d1144
            } else {
                g_ExecBufDesc.dwSize = 0x14;         // 004d114c (only +0x00/+0x04 stored)
                g_ExecBufDesc.dwFlags = 0;
                void *buf = grp->pExecuteBuffer;     // 004d115c
                int32_t hr = ((ExecBufLock2Fn)(*(void ***)buf)[0x10 / 4])(buf, &g_ExecBufDesc);
                if (hr != 0)                         // 004d1169 -> 0x004d1536 return 0
                    return 0;
                g_bExecBufLocked = 1;                // 004d1171
            }

            // 0x004d117b..0x004d127c: animated texture chain -> material + buffer command
            SAnimTexPatchNode *node = g_pCurMeshGroupArray[g_nCurLODOrGroupIdx].pPatches;
            if (node != NULL) {
                volatile float fpsScale =
                    (float)(k_fAnimFps_53d284 / g_pCurModelAsset->fAnimFrameDuration);
                g_pCurAnimTexNode = node;            // 004d11aa
                if (node != NULL) {
                    do {
                        // 0x004d11c3 FLD dword [EBX+EAX*4+0x94] (animTimes[nChannelIdx],
                        // EBX = self = [ESP+0x10] reloaded at 0x004d11bf),
                        // 0x004d11ca FMUL dword [ESP+0x1c] (slot E+0x4, arg1; the FSTP-dword float fpsScale slot of
                        // 0x004d11b0), 0x004d11ce CALL 0x005283d0 = __ftol (FISTP with the
                        // control word forced to TRUNCATE), 0x004d11d3 MOV [0x005be310],EAX.
                        // H3 2026-11-14: the bare (int32_t) cast FISTs with the CURRENT CW
                        // (nearest-even) and differs on every fractional product.
                        g_nAnimFrameIdx = x87_ftol(
                            (ld)self->animTimes[g_pCurAnimTexNode->nChannelIdx] * (ld)fpsScale);
                        SAnimTexAsset *texAsset = (SAnimTexAsset *)g_pCurAnimTexNode->pTexAsset; // 004d11d8
                        g_pCurAnimTexAsset = texAsset;
                        uint32_t *pRaw = (uint32_t *)&g_CurAnimMaterial; // REP STOSD 004d11e7
                        for (int i = 0; i < 20; ++i)
                            *pRaw++ = 0;
                        g_CurAnimMaterial.dwSize = 0x50; // 004d11ef
                        void *pMat = texAsset->pMaterial;          // [texAsset+0x0c] 004d11f5
                        ((Mat2GetMaterial2Fn)(*(void ***)pMat)[0x14 / 4])(pMat, &g_CurAnimMaterial);
                        texAsset = g_pCurAnimTexAsset;             // reload 004d1203
                        int32_t frameMod = g_nAnimFrameIdx % texAsset->pFrameTable->nNumFrames; // IDIV 004d1209..0x004d1217
                        g_hAnimTexHandle = texAsset->pFrameTable->pFrames[frameMod].hTexture;   // 004d121a..0x004d1224
                        pMat = texAsset->pMaterial;                // 004d122a
                        ((Mat2SetMaterialFn)(*(void ***)pMat)[0x10 / 4])(pMat, &g_CurAnimMaterial);

                        uint32_t *cmdPtr = (uint32_t *)((uint8_t *)g_pLockedExecBufData +
                                                        g_pCurAnimTexNode->uCmdOffset); // 004d1233..0x004d1243
                        g_pCurExecCmd = cmdPtr;
                        *cmdPtr = 1;                 // 004d1248
                        g_pCurExecCmd[1] = g_hAnimTexHandle; // 004d125a
                        g_pCurExecCmd = g_pCurExecCmd + 2;    // 004d1263..0x004d126b
                        node = g_pCurAnimTexNode->pNext;       // 004d1271
                        g_pCurAnimTexNode = node;              // 004d1276
                    } while (node != NULL);          // JNZ 004d127c
                }
            }

            // 0x004d1282..0x004d13f8: per-vertex fog colours (only while locked)
            if (g_bExecBufLocked != 0) {
                grp = &g_pCurMeshGroupArray[g_nCurLODOrGroupIdx]; // reload 004d128f
                CFogTableManager *fog = (CFogTableManager *)g_FogTableManager_5be600;
                if (fog->fogMode != 0 &&
                    fog->hw_table_fog == 0 &&        // [0x005be610] == 0 (004d12ad)
                    fog->table_fog_ok == 0 &&        // [0x005be61c] == 0 (004d12bb)
                    self->cached_model_verts != NULL) { // 004d12cd
                    uint8_t *vtxBase = (uint8_t *)g_pLockedExecBufData + grp->uVertexOffset; // 004d12db
                    if (fog->fogMode == 2) {         // specular at vertex +0x14
                        if (grp->nNumVertices > 0) { // 004d12eb..0x004d12f2
                            uint32_t *pColor = (uint32_t *)(vtxBase + 0x14); // ADD 0x14 004d12f8
                            int32_t vtxOff = 0;
                            int32_t v = 0;
                            do {
                                float *pos = (float *)((uint8_t *)self->cached_model_verts + vtxOff);
                                // 80-bit x87 chain 004d1311..0x004d133d (products and sums in
                                // ST registers, ONE float rounding of z*z at 004d133f..0x004d1341):
                                long double camZ = (long double)pos[0] * g_MatModelCam[2] +
                                                   (long double)pos[1] * g_MatModelCam[6] +
                                                   (long double)pos[2] * g_MatModelCam[10] +
                                                   g_MatModelCam[14];
                                float distSq = (float)(camZ * camZ);
                                *pColor = CFogTableManager_LookupFogColorByDistSq(fog, distSq);
                                v++;                 // 004d1350 (count reload 004d134d)
                                vtxOff += 0x0c;
                                pColor += 8;         // vertex stride 0x20 (004d1354)
                            } while (v < grp->nNumVertices);
                        }
                    } else if (fog->fogMode == 1) {  // diffuse at vertex +0x10
                        if (grp->nNumVertices > 0) { // 004d1365..0x004d136c
                            uint32_t *pColor = (uint32_t *)(vtxBase + 0x10); // ADD 0x10 004d1372
                            int32_t vtxOff = 0;
                            int32_t v = 0;
                            do {
                                float *pos = (float *)((uint8_t *)self->cached_model_verts + vtxOff);
                                long double camZ = (long double)pos[0] * g_MatModelCam[2] +
                                                   (long double)pos[1] * g_MatModelCam[6] +
                                                   (long double)pos[2] * g_MatModelCam[10] +
                                                   g_MatModelCam[14];
                                float distSq = (float)(camZ * camZ);
                                *pColor = CFogTableManager_LookupFogColorByDistSq(fog, distSq);
                                v++;
                                vtxOff += 0x0c;
                                pColor += 8;
                            } while (v < grp->nNumVertices);
                        }
                    } else {                         // other modes: diffuse white, spec 0
                        if (grp->nNumVertices > 0) { // 004d13d7..0x004d13de
                            uint32_t *pSpec = (uint32_t *)(vtxBase + 0x14); // LEA 004d13e0
                            int32_t v = 0;
                            do {
                                pSpec[-1] = 0xFFFFFFFFu; // 004d13e6 (EDX = OR 0xffffffff)
                                pSpec[0] = 0;
                                v++;
                                pSpec += 8;
                            } while (v < grp->nNumVertices);
                        }
                    }
                }
            }

            // 0x004d13fa..0x004d142f: custom vertex colours (locked data + 0x10, not the
            // group vertex offset) - runs even when nothing was locked, then writes into
            // the stale locked pointer, exactly as the original does.
            if (g_bEnableCustomColors_5be4a8 != 0 &&
                self->pCustomColors != NULL &&
                self->nNumCustomColors > 0) {
                const uint32_t *pSrc = self->pCustomColors;
                uint32_t *pDst = (uint32_t *)((uint8_t *)g_pLockedExecBufData + 0x10); // 004d141b/01421
                int32_t n = self->nNumCustomColors;
                do {
                    *pDst = *pSrc;                   // 004d1424..0x004d142b
                    pSrc++;
                    pDst += 8;                       // stride 0x20
                    n--;
                } while (n != 0);                    // JNZ 004d142f
            }

            // 0x004d1431..0x004d144e: Unlock (vt +0x14) only when locked
            if (g_bExecBufLocked != 0) {
                void *buf = g_pCurMeshGroupArray[g_nCurLODOrGroupIdx].pExecuteBuffer;
                ((ExecBufUnlock2Fn)(*(void ***)buf)[0x14 / 4])(buf);
            }

            // 0x004d1451..0x004d14bd: software-fog execute-buffer state toggle
            bool bHasVerts = (self->cached_model_verts != NULL); // SETNZ 004d146c
            void *pViewport = g_pD3DViewport_5b719c;             // 004d1457
            CFogTableManager *fog = (CFogTableManager *)g_FogTableManager_5be600;
            void *pDev = (void *)g_pD3DDevice_5fd48c;            // 004d145d
            if (bHasVerts && fog->unk_3c == 0 && fog->execBufEnable != NULL) {
                ((DevExecute2Fn)(*(void ***)pDev)[0x20 / 4])(
                    pDev, fog->execBufEnable, pViewport, 2);     // 004d1488 flag 2 unclipped
                fog->unk_3c = 1;                                 // 004d148b
            } else if (!bHasVerts && fog->unk_3c != 0 && fog->execBufDisable != NULL) {
                ((DevExecute2Fn)(*(void ***)pDev)[0x20 / 4])(
                    pDev, fog->execBufDisable, pViewport, 2);    // 004d14b0
                fog->unk_3c = 0;                                 // 004d14b3
            }
            pDev = (void *)g_pD3DDevice_5fd48c;                  // reload 004d14bd

            // 0x004d14c2..0x004d1506: execute this mesh group (magic re-checked; a bad
            // magic with a non-NULL buffer shows the error box, then executes NULL)
            grp = &g_pCurMeshGroupArray[g_nCurLODOrGroupIdx];
            void *bufToExec;
            if (grp->uMagicGuard == 0x12345678) {
                bufToExec = grp->pExecuteBuffer;
            } else {
                if (grp->pExecuteBuffer != NULL) {
                    Stratosphere_FatalErrorBox(kStrInvalidExecBufPtr);
                    pDev = (void *)g_pD3DDevice_5fd48c;          // reload 004d14ef
                }
                bufToExec = NULL;
            }
            ((DevExecute2Fn)(*(void ***)pDev)[0x20 / 4])(
                pDev, bufToExec, g_pD3DViewport_5b719c, 1);      // 004d14f9..0x004d1506 flag 1 clipped
        }

        // 0x004d150d..0x004d1521: next mesh group
        groupIdx = g_nCurLODOrGroupIdx + 1;
        g_nCurLODOrGroupIdx = groupIdx;
        groupCount = g_nCurMeshGroupCount;
    } while (groupIdx < groupCount);

    return 1;                                        // 004d1527..0x004d1533 RET 0x4
}
RE_REPLACE_SIG(0x004d0dd0, CModelInstance_RenderHierarchical, "asource/explore_world.cpp", "83ec085355");

// ============================================================================
// SECTION 4 - M060b chunk (Milestone I78, PREP P060c/P060d, session 397):
// the fog-colour lookup and keyframe animation used by the renderer, the model
// locator-position query, and the shadow-renderer object lifecycle.
//   0x004d1560 CFogTableManager_LookupFogColorByDistSq     thiscall(ECX, float), RET 4   self-tested
//   0x004d1590 SModelSubNode_EvaluateKeyframeAnimation     fastcall(ECX=node, EDX=animTimes,
//                                                          stack=pOutHidden), RET 4      self-tested
//   0x004d1740 CModelInstance_GetSubNodeWorldPositionById  fastcall(ECX=self, EDX=locatorId,
//                                                          stack=pOutPos), RET 4
//                                                          asm-checked whole (207 B body,
//                                                          fnctx 0x004d1740 THIS session,
//                                                          every line re-read: 004d1740..0x004d180c,
//                                                          RET 4 at 004d17e0/0x004d1802/0x004d180c)
//   0x004d19b0 CFortressShadowRenderer_Construct           thiscall + 3 stack, RET 0xc    asm read 270949..270990
//   0x004d1a50 CFortressShadowRenderer_Destroy             thiscall, RET 0                asm read 270994..271028
//   0x004d1ab0 CFortressShadowRenderer_InitAndBuildExecuteBuffer thiscall + 2 stack, RET 8 asm read 271030..271048
//   0x004d1b00 CFortressShadowRenderer_ReleaseSharedMatrix stdcall(1 stack), RET 4        asm read 271050..271064
//   0x004d1b30 CFortressShadowRenderer_UpdateAndRender     thiscall + 6 stack, RET 0x18   asm read 271066..271129
// The five 0x004d19b0..0x004d1b30 bodies are NOT self-testable (live D3D device COM:
// GetCaps vt +0x10, Release vt +0x08, DeleteMatrix vt +0x48, Execute vt +0x20) and sit
// under the pack's FAST PATH (Argon audit); their short asm was re-read this session
// anyway for the vtable slots and RET n. 0x004d1b30 push trace (004d1b44..0x004d1b68):
// PUSH 0 first, THEN SUB ESP,0xc for the {a4,a5,a6} copy, then PUSH a3, a1, execBuf, so
// the CALL 0x004d1f60 stack args are (execBuf, a1=device, a3=matWorld, a4, a5, a6, 0):
// x/y/z in slots 4..6 and the zero LAST (= vtxBase, read at 0x004d2123 per
// explore_render.cpp:363). W11 session 4: an earlier "correction" put the zero in slot 4,
// so the projector got px=0, py=x, pz=y, vtxBase=z and the fortress shadow vanished.
// ============================================================================

namespace {

// ---- keyframe animation structures (offsets proven by the 0x004d1590 Ghidra C of
// ---- this session: kf stride 0x88 via pfVar4 += 0x22 floats, g_pCurKeyframe = kfBase +
// ---- idx*0x88, kf[0x11..0x14] floats = +0x44..+0x50 (axis, angVel), kf[0x15..0x1a]
// ---- = +0x54..+0x68 (scale, scaleVel), kf[0x1b..0x20] = +0x6c..+0x80 (pos, posVel),
// ---- kf[0x21] = +0x84 hidden flag) ----
struct SModelKeyframe {
    float    fTime;            // +0x00 (g_pCurKeyframe[0], FLD 004d161c)
    float    matBase[16];      // +0x04 (EDX of Mat4_MulDiagScale 0x004d2fe0, 004d1647)
    float    vAxis[3];         // +0x44 (args 2..4 of Mat4_FromAxisAngle 0x004d3bb0, 004d1697)
    float    fAngVel;          // +0x50 (angle = fAngVel * dt, g_pCurKeyframe[0x14])
    float    vScale[3];        // +0x54 (kf[0x15..0x17], 004d1660/1671/1683)
    float    vScaleVel[3];     // +0x60 (kf[0x18..0x1a]: scaleVel*dt + scale)
    float    vPos[3];          // +0x6c (kf[0x1b..0x1d])
    float    vPosVel[3];       // +0x78 (kf[0x1e..0x20]: posVel*dt + pos)
    int32_t  nHiddenFlag;      // +0x84 (kf[0x21], TEST != 0 -> *pOutHidden = 1)
};
static_assert(sizeof(SModelKeyframe) == 0x88, "SModelKeyframe");
static_assert(offsetof(SModelKeyframe, vAxis) == 0x44 &&
              offsetof(SModelKeyframe, fAngVel) == 0x50 &&
              offsetof(SModelKeyframe, vScale) == 0x54 &&
              offsetof(SModelKeyframe, vScaleVel) == 0x60 &&
              offsetof(SModelKeyframe, vPos) == 0x6c &&
              offsetof(SModelKeyframe, vPosVel) == 0x78 &&
              offsetof(SModelKeyframe, nHiddenFlag) == 0x84, "SModelKeyframe offsets");

// ---- new .rdata constants / .data globals of this chunk (sites cited inline) ----
// (g_matIdentity_558e48 comes from globals.h:379 - the 4x4 identity, REP MOVSD src 004d1636)

// ---- shadow-renderer object: shadow_renderer.h (one definition, work log 11.71; `fort`
// ---- is FortressObj * there, void * here before) ----
#include "shadow_renderer.h"

// Shadow-pass globals - canonical names of explore_render.cpp (same VAs); see
// explore_render.cpp:72/298-309/758-764 for the asm sites that named them.

// ---- raw DX5 vtable slots used by these bodies (game COM = stdcall, "this" last) ----
typedef int32_t(__attribute__((stdcall)) *DevGetCaps2Fn)(void *self, void *pDescHAL,
                                                         void *pDescHEL); // device +0x10 (004d19f9)
typedef int32_t(__attribute__((stdcall)) *ComRelease2Fn)(void *self);     // vt +0x08 (004d1a60/01a7f)
typedef int32_t(__attribute__((stdcall)) *DevDeleteMatrix2Fn)(void *self, uint32_t hMatrix); // device +0x48 (004d1b1b)

// ---- external callees (canonical repo names; Mat4_MulAffine/Vec3_Length macros live
// ---- in section 1/3 above). RET n verified from the trailing bytes with Ghidra
// ---- read_memory THIS session: 0x004d2fe0 "5e c2 04 00" @0x004d3055 and @0x004d3060,
// ---- 0x004d3bb0 "83 c4 14 c2 10 00" @0x004d3d60, 0x004d24d0 "5b 83 c4 50 c2 08 00"
// ---- @0x004d2641, 0x004d1f60 "81 c4 2c 01 00 00 c2 1c 00" @0x004d2307 and
// ---- @0x004d231b. ----
#define Mat4_MulDiagScale \
    RE_FUNC(void(__attribute__((fastcall)) *)(const void *, const void *, void *), 0x004d2fe0)
        // rebuilt explore_render.cpp:1232; fastcall(ECX=a, EDX=b, stack=out), RET 4
#define Mat4_FromAxisAngle \
    RE_FUNC(void(__attribute__((thiscall)) *)(void *, float, float, float, float), 0x004d3bb0)
        // rebuilt explore_render.cpp:1692; thiscall(ECX=out; stack: angle, ax, ay, az), RET 0x10
#define BuildExecuteBuffer \
    RE_FUNC(int32_t(__attribute__((thiscall)) *)(ShadowRenderer *, void *pD3D, void *pDev), 0x004d24d0)
        // rebuilt explore_render.cpp:859; RET 8 (call site PUSHes [ESP+8], [ESP+4] 004d1af1/0af2)
#define ProjectShadowVerticesToTerrain \
    RE_FUNC(int32_t(__attribute__((thiscall)) *)(ShadowRenderer *, void *p1, void *p2, \
                                                 void *p3, uint32_t p4, uint32_t p5, \
                                                 uint32_t p6, uint32_t p7), 0x004d1f60)
        // rebuilt explore_render.cpp:494; RET 0x1c (7 stack slots popped). Slots from the
        // 0x004d1b30 push trace: p1 = execBuf, p2 = device (a1), p3 = matWorld (a3),
        // p4..p6 = the {x,y,z} scratch dwords (SUB ESP,0xc block), p7 = 0 (PUSH 0x0
        // @004d1b44, pushed first = last arg = vtxBase).

} // anonymous namespace (section 4 part 1)

// ============================================================================
// 0x004d1560: __thiscall(CFogTableManager *self [ECX], float fDistSq), RET 4.
// idx = __ftol((fDistSq - self->start_sq) * self->range_term) in 80-bit x87, clamped
// to 0..0x5f, return self->table[idx] (the 96-entry grey-ARGB fog ramp).
// Self-tested (fast path: PREP P060c, Argon audit OK). Calls the ORIGINAL CRT __ftol
// at 0x005283d0 inline (same model as explore_render.cpp's ftol_orig; FLD inside the
// asm, no "t"/"u" register inputs - session 230 rule).
// ============================================================================
#undef CFogTableManager_LookupFogColorByDistSq
uint32_t __attribute__((thiscall)) CFogTableManager_LookupFogColorByDistSq(
    CFogTableManager *self, float fDistSq)
{
    int32_t idx;
    uintptr_t ftol_addr = (uintptr_t)(void *)&crt_ftol;  // M124i bridge (was 0x005283d0)
    __asm__ volatile(
        "flds %1\n\t"                       // FLD float [ESP+4] (0x004d1560 entry)
        "fsubs %2\n\t"                      // FSUB [ESI+0x2c] start_sq
        "fmuls %3\n\t"                      // FMUL [ESI+0x30] range_term
        "call *%4\n\t"                      // CRT __ftol -> EAX
        : "=a"(idx)
        : "m"(fDistSq), "m"(self->start_sq), "m"(self->range_term), "r"(ftol_addr)
        : "edx", "ecx", "cc", "memory", "st", "st(1)", "st(2)", "st(3)", "st(4)",
          "st(5)", "st(6)", "st(7)"
    );
    if (idx < 0)                          // 0x004d1572..0x004d1576
        idx = 0;
    if (idx > 0x5f)                       // 0x004d1578..0x004d1582
        idx = 0x5f;
    return self->table[idx];              // 0x004d1583 MOV EAX,[ESI+EAX*4+0x40]; RET 4
}
RE_REPLACE_SIG(0x004d1560, CFogTableManager_LookupFogColorByDistSq, "asource/explore_world.cpp", "d944240456");

// ============================================================================
// 0x004d1590: __fastcall(SModelSubNode *self [ECX], const float *pAnimTimes [EDX],
// int32_t *pOutHidden [stack]), RET 4. Evaluates the sub-node's keyframe animation
// at animTimes[animChannel]: picks the keyframe, computes scale/rotation/translation
// deltas (x87), writes matLocal = identity*scale .* keyframe matrix chain and the
// translated result, and sets *pOutHidden from the keyframe's hidden flag.
// Self-tested (fast path: PREP P060c, Argon audit OK).
// ============================================================================
#undef SModelSubNode_EvaluateKeyframeAnimation
void __attribute__((fastcall)) SModelSubNode_EvaluateKeyframeAnimation(
    SModelSubNode *self, const float *pAnimTimes, int32_t *pOutHidden)
{
    *pOutHidden = 0;                                   // 004d1590..0x004d1599
    SModelKeyframe *kfBase = (SModelKeyframe *)self->pKeyframes;
    if (kfBase == NULL || (int16_t)self->nNumKeyframes == 0)  // 004d159f..0x004d15b8 (MOVSX shorts)
        return;
    int32_t channelIdx = (int16_t)self->nAnimChannel;  // 004d15be..0x004d15d0: MOVSX + range 0..0x10
    if (channelIdx < 0 || channelIdx > 0x10)
        return;

    // 0x004d15d6..0x004d15fd: scan while animTimes[ch] >= keyframe[i+1]->fTime;
    // the original FCOMP+FNSTSW/TEST AH,0x1 breaks on LESS-OR-UNORDERED (C0), so NaN
    // also breaks - modelled inline, same convention as 0x004d0990 (session 396).
    int32_t kfIdx = 0;
    int32_t maxIdx = (int16_t)self->nNumKeyframes - 1;
    if (maxIdx > 0) {
        SModelKeyframe *nextKf = kfBase + 1;
        do {
            uint16_t sw;
            __asm__ volatile(
                "flds %1\n\t"
                "fcomps %2\n\t"
                "fnstsw %0\n\t"
                : "=a"(sw)
                : "m"(pAnimTimes[channelIdx]), "m"(nextKf->fTime)
                : "cc", "st"
            );
            if ((sw & 0x0100) != 0)       // C0: animTime < fTime (or unordered) -> break
                break;
            kfIdx++;
            nextKf++;
        } while (kfIdx < maxIdx);
    }

    g_pCurKeyframe = kfBase + kfIdx;                   // 0x004d15ff..0x004d160f (idx*0x88)

    // 0x004d1614..0x004d162c: dt = animTimes[ch] - kf->fTime (80-bit), stored float,
    // then clamped to 0 when < 0 (FCOMP 0 / TEST AH,0x1 -> C0 = less OR unordered).
    {
        uint16_t sw;
        float dt;
        __asm__ volatile(
            "flds %2\n\t"
            "fsubs %3\n\t"
            "fsts %1\n\t"
            "fcomps %4\n\t"
            "fnstsw %0\n\t"
            : "=a"(sw), "=m"(dt)
            : "m"(pAnimTimes[channelIdx]), "m"(g_pCurKeyframe->fTime), "m"(k_fConstZero_53d280)
            : "cc", "st"
        );
        g_fKeyframeDt = dt;
        if ((sw & 0x0100) != 0)
            g_fKeyframeDt = 0.0f;
    }

    // 0x004d1636..0x004d1645: matLocal = identity (REP MOVSD 16 dwords - keep the
    // dword move so SNaN bit patterns survive).
    {
        uint32_t *dst = (uint32_t *)self->matLocal;
        const uint32_t *src = (const uint32_t *)&g_matIdentity_558e48;
        for (int i = 0; i < 16; ++i)
            dst[i] = src[i];
    }

    // 0x004d1647..0x004d1686: diagonal scale terms = scaleVel*dt + scale, x87 80-bit
    // intermediates (kf re-loaded at every use, as the original re-reads g_pCurKeyframe).
    SModelKeyframe *kf = g_pCurKeyframe;
    self->matLocal[0]  = (float)((long double)kf->vScaleVel[0] * (long double)g_fKeyframeDt + (long double)kf->vScale[0]);
    kf = g_pCurKeyframe;
    self->matLocal[5]  = (float)((long double)kf->vScaleVel[1] * (long double)g_fKeyframeDt + (long double)kf->vScale[1]);
    kf = g_pCurKeyframe;
    self->matLocal[10] = (float)((long double)kf->vScaleVel[2] * (long double)g_fKeyframeDt + (long double)kf->vScale[2]);

    // 0x004d1689..0x004d1692: matWorld = matBase x diag(matLocal) (0x004d2fe0)
    Mat4_MulDiagScale(self->matLocal, g_pCurKeyframe->matBase, self->matWorld);

    // 0x004d1697..0x004d16ba: rot = axis-angle(angVel*dt, axis) at 0x005be430 (0x004d3bb0)
    kf = g_pCurKeyframe;
    float angle = (float)((long double)kf->fAngVel * (long double)g_fKeyframeDt);
    Mat4_FromAxisAngle(g_MatKeyframeRot, angle, kf->vAxis[0], kf->vAxis[1], kf->vAxis[2]);

    // 0x004d16bf..0x004d16c7: matLocal = matWorld x rot (0x004d2e10, out = 3rd slot)
    Mat4_MulAffine(self->matWorld, g_MatKeyframeRot, self->matLocal);

    // 0x004d16cc..0x004d1714: translation terms (posVel*dt + pos) added onto the
    // rotation result's 12..14 (80-bit chain, kf re-loaded per term).
    kf = g_pCurKeyframe;
    self->matLocal[12] = (float)(((long double)kf->vPosVel[0] * (long double)g_fKeyframeDt + (long double)kf->vPos[0]) + (long double)self->matLocal[12]);
    kf = g_pCurKeyframe;
    self->matLocal[13] = (float)(((long double)kf->vPosVel[1] * (long double)g_fKeyframeDt + (long double)kf->vPos[1]) + (long double)self->matLocal[13]);
    kf = g_pCurKeyframe;
    self->matLocal[14] = (float)(((long double)kf->vPosVel[2] * (long double)g_fKeyframeDt + (long double)kf->vPos[2]) + (long double)self->matLocal[14]);

    // 0x004d171a..0x004d1737: hidden flag at kf+0x84 (int TEST, keep int semantics)
    if (g_pCurKeyframe->nHiddenFlag != 0)
        *pOutHidden = 1;
}
RE_REPLACE_SIG(0x004d1590, SModelSubNode_EvaluateKeyframeAnimation, "asource/explore_world.cpp", "8b44240453");

// ============================================================================
// 0x004d1740: __fastcall(CModelInstance *self [ECX], int32_t nLocatorId [EDX],
// float *pOutPos [stack]), RET 4. Recomputes matWorld, runs the hierarchical
// renderer with no execute, then scans the LAST LOD's mesh groups' sub-nodes for
// nLocatorId and copies matWorld[12..14] to pOutPos. Returns 1 when found.
// asm-checked whole this session (fnctx 0x004d1740, 207-byte body): Mat4_MulAffine
// site 004d1768..0x004d176c (PUSH out=matWorld, ECX=matLocal [EBX], EDX=parent
// [EBX+0x40]); REP MOVSD copy when parent NULL (004d1773..0x004d177d);
// CModelInstance_RenderHierarchical(self, 0, 1) at 0x004d177f..0x004d1785
// (PUSH 1, XOR EDX, MOV ECX,EBX); lastLOD = (short)[asset+8]-1 with SHL 2 indexing
// of paGroupCounts/ppGroups at 004d178a..0x004d17a3 (MOVSX [ECX+8], [ECX+0x4e],
// [ECX+0x52]); group stride 0x20, node stride 0x98, locator compare MOVSX word
// [node+0x8a] at 004d17b9..0x004d17cf; output = 3 dwords at node+0x34..+0x3c =
// matWorld[12..14] (004d17e7..0x004d17f5); caller CFortressComponent_GetMuzzleWorldPosition (world editor,
// unhooked).
// ============================================================================
int32_t __attribute__((fastcall)) CModelInstance_GetSubNodeWorldPositionById(
    CModelInstance *self, int32_t nLocatorId, float *pOutPos)
{
    CModelAsset *asset = self->model_asset;            // 004d1746
    if (asset == NULL || nLocatorId == 0)              // 004d174d..0x004d175b
        return 0;

    if (self->pParentMatrix != NULL)                   // 004d1761..0x004d1771
        Mat4_MulAffine(self->matLocal, self->pParentMatrix, self->matWorld);
    else {                                             // 0x004d1773..0x004d177d REP MOVSD
        uint32_t *dst = (uint32_t *)self->matWorld;
        const uint32_t *src = (const uint32_t *)self->matLocal;
        for (int i = 0; i < 16; ++i)
            dst[i] = src[i];
    }

    CModelInstance_RenderHierarchical(self, 0, 1);     // 0x004d177f..0x004d1785 (EDX=0, stack=1)

    // 0x004d178a..0x004d17a3: lowest-LOD group block: index = (short)[asset+8]-1,
    // counts/group-array both [base + idx*4] with the pack(2) fields at +0x4e/+0x52.
    asset = self->model_asset;                         // reload 004d178a
    int32_t lastLOD = (int32_t)asset->nNumLODs - 1;
    int32_t numGroups = asset->paGroupCounts[lastLOD];
    SModelMeshGroup *groups = asset->ppGroups[lastLOD];

    if (numGroups > 0) {                               // 004d17a7..0x004d17a9 JLE -> not found
        for (int32_t g = 0; g < numGroups; ++g) {      // 0x004d17ae..0x004d17d7
            SModelSubNode *nodes = groups[g].pSubNodes;
            int32_t numNodes = groups[g].nNumSubNodes;
            for (int32_t n = 0; n < numNodes; ++n) {
                if ((int32_t)(int16_t)nodes[n].nLocatorId == nLocatorId) {  // MOVSX [node+0x8a]
                    // 0x004d17e3..0x004d1802: dword copy of matWorld[12..14]
                    uint32_t *outWords = (uint32_t *)pOutPos;
                    const uint32_t *matWords = (const uint32_t *)nodes[n].matWorld;
                    outWords[0] = matWords[12];
                    outWords[1] = matWords[13];
                    outWords[2] = matWords[14];
                    return 1;
                }
            }
        }
    }
    return 0;                                          // 004d17d9 / 0x004d1805 XOR EAX
}
RE_REPLACE_SIG(0x004d1740, CModelInstance_GetSubNodeWorldPositionById, "asource/explore_world.cpp", "51538bd955");

// ============================================================================
// 0x004d19b0: __thiscall(ShadowRenderer *self [ECX], void *pFortress,
// int32_t bEnableShadows, IDirect3DDevice *pDev [3 stack args]), RET 0xc.
// asm re-read this session (decomp/strat_all.asm 270949..270990; not self-testable,
// live D3D GetCaps): self->fort = arg1 (004d19bd), g_ShadowColorFlag = arg2
// (004d19c8); when enabled: two 204-byte device-desc buffers on the frame with
// dwSize 0xcc (004d19d4..0x004d19e3), device->GetCaps(vt +0x10, pushed HEL first =
// desc1 at frame+0xd0, HAL second = desc2 at frame+4, 004d19ee..0x004d19f9); on
// hr == 0 and desc2's dpcTriCaps.dwDevCaps byte0 & 0x40 (004d1a00) the result is
// dword desc2+0x80 & 0x4000 (004d1a07..0x004d1a0e), else 0; g_ShadowAlphaFlag =
// that. self->exec_buf = 0 (004d1a27), ++g_nShadowRendererCount (004d1a2e..0x004d1a34),
// return self.
// ============================================================================
ShadowRenderer *__attribute__((thiscall)) CFortressShadowRenderer_Construct(
    ShadowRenderer *self, void *pFortress, int32_t bEnableShadows, void *pDev)
{
    self->fort = (FortressObj *)pFortress;             // 004d19bd
    g_ShadowColorFlag = bEnableShadows;                // 004d19c8
    if (bEnableShadows != 0) {
        // 004d19cf..0x004d1a14: raw 204-byte descs; only dwSize is initialized by the
        // original (uninitialized frame), zero-fill here to keep the call well-defined.
        uint8_t halDesc[0xcc], helDesc[0xcc];
        memset(halDesc, 0, sizeof(halDesc));
        memset(helDesc, 0, sizeof(helDesc));
        *(uint32_t *)halDesc = 0xcc;                   // desc2 (004d19e3 MOV [ESP+8],0xcc)
        *(uint32_t *)helDesc = 0xcc;                   // desc1 (004d19dc MOV [ESP+0xd4],0xcc)
        uint32_t alphaCap = 0;
        void **vt = *(void ***)pDev;
        if (((DevGetCaps2Fn)vt[0x10 / 4])(pDev, halDesc, helDesc) == 0 &&  // PUSH HEL,HAL,this (004d19ee..0x004d19f6)
            (halDesc[0x04] & 0x40) != 0)               // 004d1a00 TEST byte [ESP+0xc],0x40
            alphaCap = *(uint32_t *)(halDesc + 0x80) & 0x4000; // 004d1a07/0x004d1a0e
        g_ShadowAlphaFlag = alphaCap;                  // 004d1a14
    } else {
        g_ShadowAlphaFlag = 0;                         // 004d1a1d
    }
    self->exec_buf = NULL;                             // 004d1a27
    g_nShadowRendererCount++;                          // 004d1a2e..0x004d1a34
    return self;                                       // 004d1a39 MOV EAX,ESI; RET 0xc
}
RE_REPLACE_SIG(0x004d19b0, CFortressShadowRenderer_Construct, "explore_render", "8b44240481");

// ============================================================================
// 0x004d1a50: __thiscall(ShadowRenderer *self [ECX]), RET 0.
// asm re-read this session (270994..271028): Release(exec_buf vt +0x08) and clear
// +0x04 (004d1a56..0x004d1a63); --g_nShadowRendererCount (004d1a66..0x004d1a6c);
// when it hits 0 and g_ShadowMaterial != NULL: Release(vt +0x08), zero
// g_ShadowMaterial and g_ShadowMatHandle (004d1a71..0x004d1a88); when count == 0
// (re-checked) and g_ShadowMatrixHandle != 0: zero the handle (004d1a8e..0x004d1a9e).
// ============================================================================
void __attribute__((thiscall)) CFortressShadowRenderer_Destroy(ShadowRenderer *self)
{
    void *buf = self->exec_buf;                        // 004d1a56
    if (buf != NULL) {
        ((ComRelease2Fn)(*(void ***)buf)[0x08 / 4])(buf); // 004d1a60 CALL [ECX+8]
        self->exec_buf = NULL;                         // 004d1a63
    }
    g_nShadowRendererCount--;                          // 004d1a66..0x004d1a6c DEC
    if (g_nShadowRendererCount == 0) {                 // 004d1a71 JNZ -> 0x004d1a8e
        void *mat = g_ShadowMaterial;                  // 004d1a73
        if (mat != NULL) {
            ((ComRelease2Fn)(*(void ***)mat)[0x08 / 4])(mat); // 004d1a7f CALL [EDX+8]
            g_ShadowMaterial = NULL;                   // 004d1a82
            g_ShadowMatHandle = 0;                     // 004d1a88
        }
    }
    if (g_nShadowRendererCount == 0 && g_ShadowMatrixHandle != 0)
        g_ShadowMatrixHandle = 0;                      // 004d1a8e..0x004d1a9e
}
RE_REPLACE_SIG(0x004d1a50, CFortressShadowRenderer_Destroy, "explore_render", "568bf15733");

// ============================================================================
// 0x004d1ab0: __thiscall(ShadowRenderer *self [ECX], void *pD3D, void *pDev
// [stack]), RET 8.
// asm re-read this session (271030..271047): one-shot (g_ShadowScaleInit == 0):
// FLD k_LiftAdj_53d2a0 (-2.0); FLD [fort + 0x294] (FortressObj::scale_0294,
// explore_render.cpp:92); FSUB k_ScaleSub_53d29c (1.5); set g_ShadowScaleInit = 1
// BEFORE the stores; FSTP g_ShadowHMax; FDIV [g_ShadowHMax]; FSTP g_ShadowHScale
// (the division re-reads the just-stored ROUNDED float - H3 session 189: via a volatile
// float local; a plain reread of the global was register-forwarded by -O2).
// Then PUSH a2, a1 (004d1af1/0x004d1af2) and CALL 0x004d24d0 = BuildExecuteBuffer
// (thiscall(self, pD3D, pDev), RET 8).
// ============================================================================
int32_t __attribute__((thiscall)) CFortressShadowRenderer_InitAndBuildExecuteBuffer(
    ShadowRenderer *self, void *pD3D, void *pDev)
{
    if (g_ShadowScaleInit == 0) {                      // 004d1ab0..0x004d1ab7
        float fortressHeight = *(const float *)((const uint8_t *)self->fort + 0x294); // 004d1ab9/0x004d1ac1
        g_ShadowScaleInit = 1;                         // 004d1acd (set BEFORE the FSTPs)
        // 004d1ac7..0x004d1ad7: FLD k_LiftAdj, FLD [fort+0x294], FSUB k_ScaleSub stay
        // 80-bit until the FSTP dword [0x005be4ec]; 004d1add FDIV dword [0x005be4ec]
        // reloads that ROUNDED float. A plain `(ld)k / (ld)g_ShadowHMax` gets folded:
        // this build emitted `fsts 0x5be4ec` + `fdivrs 0x53d2a0` (objdump, H3 session
        // 189), dividing by the live unrounded ST(0). The volatile local forces the
        // one rounding at the store and the reload before FDIV.
        volatile float hMax = (float)((long double)fortressHeight - (long double)k_ScaleSub_53d29c);
        g_ShadowHMax = hMax;                           // 004d1ad7 store (same rounded value)
        g_ShadowHScale = (float)((long double)k_LiftAdj_53d2a0 / (long double)hMax); // 004d1add/0x004d1ae3, FSTP rounds
    }
    return BuildExecuteBuffer(self, pD3D, pDev);       // 0x004d1ae9..0x004d1af8
}
RE_REPLACE_SIG(0x004d1ab0, CFortressShadowRenderer_InitAndBuildExecuteBuffer, "explore_render", "a1e4e45b00");

// ============================================================================
// 0x004d1b00: __stdcall(IDirect3DDevice *pDev [stack]), RET 4.
// asm re-read this session (271050..271064): only when g_nShadowRendererCount == 1
// (004d1b00) and g_ShadowMatrixHandle != 0 (004d1b0f):
// device->DeleteMatrix(vt +0x48, PUSH handle, PUSH dev at 004d1b17..0x004d1b1b),
// then zero the handle (004d1b1e). Always returns 1.
// ============================================================================
int32_t __stdcall CFortressShadowRenderer_ReleaseSharedMatrix(void *pDev)
{
    if (g_nShadowRendererCount == 1 && g_ShadowMatrixHandle != 0) {
        uint32_t hMatrix = g_ShadowMatrixHandle;
        ((DevDeleteMatrix2Fn)(*(void ***)pDev)[0x48 / 4])(pDev, hMatrix); // 004d1b19..0x004d1b1b
        g_ShadowMatrixHandle = 0;                      // 004d1b1e
    }
    return 1;                                          // 004d1b28 MOV EAX,1; RET 4
}
RE_REPLACE_SIG(0x004d1b00, CFortressShadowRenderer_ReleaseSharedMatrix, "explore_render", "833d00e55b");

// ============================================================================
// 0x004d1b30: __thiscall(ShadowRenderer *self [ECX], void *pDev, void *pViewport,
// void *pMatWorld, uint32_t uPosX, uPosY, uPosZ [6 stack args]), RET 0x18.
// asm re-read this session (271066..271129): exec_buf NULL -> return 0 (004d1b34..
// 0x004d1b3d). ProjectShadowVerticesToTerrain call slots verified from the PUSH
// trace (004d1b44..0x004d1b68): PUSH 0 first (arg7 = vtxBase), then SUB ESP,0xc
// with {uPosX,uPosY,uPosZ} (arg4..6), PUSH pMatWorld (arg3), pDev (arg2),
// exec_buf (arg1). On success: device->Execute(vt +0x20) with
// (exec_buf re-read, pViewport = arg2 of THIS function [ESP+0x10], flags 1 =
// clipped) at 004d1b71..0x004d1b7f; result NEG/SBB/INC -> hr == 0 ? 1 : 0
// (004d1b82..0x004d1b86). Projector failure -> return 1 (004d1b8c).
// ============================================================================
int32_t __attribute__((thiscall)) CFortressShadowRenderer_UpdateAndRender(
    ShadowRenderer *self, void *pDev, void *pViewport, void *pMatWorld,
    uint32_t uPosX, uint32_t uPosY, uint32_t uPosZ)
{
    if (self->exec_buf == NULL)                        // 004d1b34..0x004d1b39
        return 0;
    // 0x004d1b40..0x004d1b6f: slot order per the PUSH trace above: x/y/z in arg4..6,
    // the PUSH 0 (pushed first) is arg7.
    if (ProjectShadowVerticesToTerrain(self, self->exec_buf, pDev, pMatWorld,
                                       uPosX, uPosY, uPosZ, 0) != 0) {
        void *buf = self->exec_buf;                    // 004d1b75 re-read
        void **vt = *(void ***)pDev;
        int32_t hr = ((DevExecute2Fn)vt[0x20 / 4])(pDev, buf, pViewport, 1); // 004d1b7a..0x004d1b7f
        return (hr == 0) ? 1 : 0;                      // 004d1b82..0x004d1b86 NEG/SBB/INC
    }
    return 1;                                          // 004d1b8c..0x004d1b93
}
RE_REPLACE_SIG(0x004d1b30, CFortressShadowRenderer_UpdateAndRender, "explore_render", "568bf1578b");

// ============================================================================
// Section 5 (I78 chunk 14/14, LAST of M060b): 0x004d0350 Render_MasterFrameUpdate.
//
// __attribute__((stdcall))(uint32_t arg1 [never read]), RET 0x4 (c2 04 00 at
// 0x004d0980 - Ghidra's "undefined4 Render_MasterFrameUpdate(void)" missed the popped argument,
// as the reply table row says), size 1587 (0x004d0350..0x004d0983, fnctx THIS
// session). Single caller 0x0042660f (the mission frame handler 0x004260a0 body,
// framepacing_map.md sections 2 and 3.1). The whole body was re-read against
// decomp/strat_all.asm lines 269311..269760 THIS session (this chunk was NOT pack-
// marked fast path). The RE_WRAP at this VA (hud_redraw.cpp:32 Hook_MissionFrame,
// 7-byte prologue) is retired by this commit; its entire behaviour - take
// g_hudRedrawPending, and if one was pending call CHudManager_InvalidateAll (thiscall ECX=hud) -
// runs at the entry below through Hud_ApplyPendingFullRedraw().
//
// Deviations from M060b_reply.txt's version, each proven in the asm this session
// (V060 STEP-4 already had items 2 and 8):
//  (1) 0x0041cf80 / 0x0041d030 are thiscall on [0x00574644] (MOV ECX 0x004d0371 /
//      0x004d08ce; CALL then MOV [0x005be2f0],EAX at 0x004d038a) - the reply
//      passed the manager pointer on the stack.
//  (2) every CALL 0x004a3d40 is fastcall ECX=[0x005be2f0] (0x004d0439/04bc/052d/
//      05cf) - the reply pushed the value as an int arg. EDX stays stale (the
//      clock_fixes.cpp:127 RE_WRAP forwards it into the trampoline; the body does
//      not read it).
//  (3) the BeginScene/EndScene-ish pair on the render context [0x005fd490] PUSHes
//      the context itself as one stack arg AND sets ECX (PUSH EAX; MOV ECX,[EAX];
//      CALL [ECX+0x28] / [ECX+0x2c], e.g. 0x004d03da..03dd / 0x004d040e..0411),
//      nobody cleans up -> callee RET 4. The reply called BeginScene()/EndScene()
//      with no argument. Slot identity is still open (renderer_map.md 5.1 and
//      open question 7.3 - viewport Get/SetBackgroundDepth vs internal class);
//      reproduced byte-faithfully as raw vtable calls, no invented name.
//  (4) viewport Clear at this function: 0x004d0638..064c pushes (2, &rect, 1,
//      this) and has NO caller cleanup -> the callee pops (RETN 0x10). The other
//      Clear site in the binary (inside 0x004d0b80: 0x004d0bbd CALL [ECX+0x30],
//      0x004d0bc1 ADD ESP,0x10) is NOT caller cleanup: that ADD frees 0x004d0b80's
//      own SUB ESP,0x10 rect local. Both sites are the same stdcall COM method
//      (corrected 2026-11-08; the "two conventions" reading of RE_NOTES session
//      398 was wrong). VpClearFn is now stdcall too.
//  (5) the Blt colour-fill clears (0x004d0674..06c3 and 0x004d091b..096a, byte-
//      identical) push 6 dwords (surface, &rect, 0, 0, 0x1000400, &fx) with no
//      caller cleanup -> stdcall RET 0x18; the DDBLTFX gets ONLY dwSize=100
//      ([ESP+0x2c]=0x64 at 0x004d06ae/0x004d0955) and dwFillColor=0 ([ESP+0x7c]
//      =ESI at 0x004d06b6/0x004d095d) - the rest stays stack garbage as in the
//      original. Only the FIRST clear zeroes g_IsHorizonVisible (0x004d06c6 MOV
//      [0x005e1624],ESI); the yard-state tail clear does not.
//  (6) CursorGallery_RestoreCursorBackground / RenderSoftwareCursorAt take the
//      surface [0x005fe230] (globals.h g_pBackBuffer_5fe230; tacmap.cpp:1246 names
//      the same slot g_pFrontBuffer_5fe230), NOT the [0x005fe234] surface the two
//      Blt clears use (0x004d069e/0x004d0945).
//  (7) weather: vtable +0x0c gets (float dt from [0x005bd940] via FLD/FSTP
//      0x004d075a/078a, 0x00558e08, 0x005b7598, &0x005be300) with ECX=[0x005e0a44]
//      (0x004d0713) - the PUSH ECX at 0x004d0789 is scratch overwritten by the
//      FSTP; vtable +0x10 gets ([0x005fd490], 0x00558e08, 0x005b7598) and runs
//      even when the fortress focus stores were skipped (the JZs at 0x004d0747/
//      074d land ON the render block at 0x004d0796).
//  (8) 0x004e4780 gets EDX=1 from EBP (0x004d0850 MOV EDX,EBP; MOV EBP,1 at
//      0x004d03ca) and CL=0x4d. The two stores after OpenInGameMapOverlay go to
//      [0x00574be0] = the cursor manager (globals.h g_pSoftwareCursorManager;
//      cursor.h: +0x94 bSaveUnder1Valid = 0, +0x54 bSaveUnderBothBuffers = 1),
//      NOT a camera controller as the reply assumed. [0x005bde80] is the camera
//      controller (globals.h g_pCameraController_5bde80, its +0x00 = targetFortress
//      per explore.cpp:675), so the reveal/weather focus source is the camera's
//      target fortress, fields +0x1fc/+0x200 = posX/posZ (component.h; the
//      camera.cpp:141 comment cites the same offsets). The reply's
//      g_ppPlayerFortress naming is not carried into code.
// Return value: 1 via the original's MOV EBP,1 (0x004d03ca) + tail MOV EAX,EBP
// (0x004d0979), or EAX of WorldEditor_MainFrameLoop on the world-editor early exit (0x004d0365
// ..0x004d036e). NOT self-testable (a whole live game frame: D3D contexts,
// surfaces, sound, input, net, weather); NOT run in game. asm-checked whole.
// ============================================================================
// --- file-local globals of 0x004d0350 (every site cited in the body) --------

// --- RE_FUNC macros: unhooked callees (convention proven at THIS site) and
// patched-jmp targets for already-rebuilt ones (the jmp lands on the rebuild). --
#define WorldEditor_MainFrameLoop  RE_FUNC(uint32_t (__attribute__((cdecl)) *)(void), 0x00450360) // options/pause frame (hud_redraw.cpp:10); EAX returned
#define CNetWorldSyncManager_TickWorldSync  RE_FUNC(uint32_t (__attribute__((thiscall)) *)(void *pNet), 0x0041cf80) // RET 0; EAX -> g_nNetSyncResult_5be2f0
#define CNetWorldSyncManager_PurgeStaleObjects  RE_FUNC(void (__attribute__((thiscall)) *)(void *pNet), 0x0041d030)     // RET 0
#define Clock_MissionTick RE_FUNC(void (__attribute__((fastcall)) *)(int32_t state, void *edx), 0x004a3d40) // RE_REPLACE_SIG clock_fixes.cpp (I95 full rebuild, MaxFPS limiter inside) keeps the ABI (EDX arg is unused by the body)
#define CHudManager_CheckResolutionOrModeChange  RE_FUNC(void (__attribute__((thiscall)) *)(void *hud), 0x00477d30) // ECX=[0x005b6dfc] 0x004d0474/0x004d0579/0x004d0607
#define CHudManager_UpdateAllPanelStates  RE_FUNC(void (__attribute__((thiscall)) *)(void *hud), 0x00477e00) // 0x004d0703 (scriptvm.cpp:5822: not rebuilt)
#define CHudManager_BlitDirtyRectsToScreen  RE_FUNC(void (__attribute__((thiscall)) *)(void *hud), 0x00479a10) // 0x004d07b6
// canonical name (I85 chunk 1: REbuilt in world.cpp as a definition, the patch
// jump reaches it; one-name rule - no FUN_ alias):
#define CHudManager_Render3DUnitPreviewViewport \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *hud), 0x0047af70) // 0x004d07c1
#define CHudManager_RenderDirectToScreenOverlays  RE_FUNC(void (__attribute__((thiscall)) *)(void *hud), 0x004798b0) // 0x004d07f8
#define CHudManager_EndFrameAndSwapDirtyBuffers  RE_FUNC(void (__attribute__((thiscall)) *)(void *hud), 0x00479b50) // 0x004d0813
#define UiTree_UpdateAllTreesAndScrollbars  RE_FUNC(void (__attribute__((cdecl)) *)(void), 0x0048a130) // no pushes, no ECX reload before 0x004d047f/0x004d06f0 -> no args
// canonical names (I82 chunk 2, rebuilt in world.cpp - the patch jump reaches them):
#define GraphicsEngine_Render3DOverlaysAndBlitViewport \
    RE_FUNC(void (__attribute__((cdecl)) *)(void), 0x00472280) // 0x004d070e
#define GraphicsEngine_RenderSelectionBoxAndConsole \
    RE_FUNC(void (__attribute__((cdecl)) *)(void), 0x004724f0) // 0x004d07ac
#define HudManager_LockAndRenderToCacheSurface \
    RE_FUNC(void (__attribute__((cdecl)) *)(void), 0x004726a0) // 0x004d07b1
#define UpdateAndRenderActiveModalDialog  RE_FUNC(void (__attribute__((cdecl)) *)(void), 0x004fd490) // rebuilt dialogs.cpp:497 (cdecl, plain RET)
#define UpdateMenuEngineWrapper           RE_FUNC(void (__attribute__((cdecl)) *)(void), 0x004f40e0)  // rebuilt menu.cpp:4909; its own body re-loads ECX (sig 8b0d78da5b)
#define FortYardScreen_UpdateAndRender    RE_FUNC(void (__attribute__((thiscall)) *)(void *self), 0x004f5220) // rebuilt menu.cpp:4956, RET 0
#define CFileDialogScreen_UpdateAndRender RE_FUNC(void (__attribute__((thiscall)) *)(void *self), 0x005059a0) // unhooked; menu.cpp:2122 same macro
#define CTacticalMapScreen_RevealRadarCircleInFogOfWar RE_FUNC(void (__attribute__((thiscall)) *)(void *self, uint32_t worldX, uint32_t worldZ), 0x0050e110) // rebuilt tacmap.cpp:1928, RET 8 (tacmap.cpp:1843)
#define CTacticalMapScreen_UpdateAndRenderInGameMap    RE_FUNC(void (__attribute__((thiscall)) *)(void *self), 0x0050ce20) // rebuilt tacmap.cpp:1453
#define CTacticalMapScreen_OpenInGameMapOverlay        RE_FUNC(void (__attribute__((thiscall)) *)(void *self), 0x0050da80) // rebuilt tacmap.cpp:1474
#define CursorGallery_RestoreCursorBackground RE_FUNC(void (__attribute__((thiscall)) *)(void *gallery, void *surface), 0x004e7310) // rebuilt menu.cpp:1663, RET 4 (tacmap.cpp:193 macro)
#define CursorGallery_RenderSoftwareCursorAt  RE_FUNC(void (__attribute__((thiscall)) *)(void *gallery, void *surface, int16_t x, int16_t y), 0x004e7130) // rebuilt menu.cpp:1639, RET 0xc (menu.cpp:1561)
#define CInputMapper_WasKeyPressed RE_FUNC(uint8_t (__attribute__((fastcall)) *)(uint8_t key, int32_t bUseRemap), 0x004e4780) // rebuilt input.cpp:526 (same macro as camera.cpp:458)
#define SoundPlayChannel            RE_FUNC(void (__attribute__((thiscall)) *)(void *, int32_t), 0x005220f0) // rebuilt msound.cpp:2564 (tacmap.cpp:90 name)
#define SoundFlushQueues           RE_FUNC(void (__attribute__((thiscall)) *)(void *snd), 0x005227b0) // rebuilt msound.cpp:2569, RET 0
#define SoundAccumFlush            RE_FUNC(void (__attribute__((thiscall)) *)(void *snd), 0x00522a30) // rebuilt msound.cpp:2571, RET 0
#define FK_FrameStep    RE_FUNC(void (__attribute__((fastcall)) *)(uint32_t *counter), 0x004e0980) // rebuilt fastkey.cpp:147 (st_fastkey.cpp:62: ECX=counter)
#define FM_FrameSnapshot RE_FUNC(void (__attribute__((fastcall)) *)(uint32_t *stamp, void *unused), 0x004e1580) // rebuilt fastmouse.cpp:232 (EDX made inside; st_fastmouse.cpp:197)
#define Explore_UpdatePlayerInputAndCursor RE_FUNC(void (__attribute__((cdecl)) *)(void), 0x004a4e40) // rebuilt explore.cpp:734
#define Explore_ClearHoverSelectionFlags   RE_FUNC(void (__attribute__((cdecl)) *)(void), 0x004a69a0) // rebuilt explore.cpp:1633

// --- raw-vtable slots of the frame body --------------------------------------
typedef void (__attribute__((thiscall)) *RenderCtxSlotFn)(void *self, void *sameSelf); // [0x005fd490] +0x28/+0x2c: ECX = push = the context itself, callee RET 4 (deviation 3)
typedef uint32_t (__attribute__((stdcall)) *VpClearStdFn)(void *self, uint32_t nRects, const D3DRectRaw *pRect, uint32_t dwFlags); // [0x005fd494] +0x30 AS USED HERE: 4 pushes, no caller cleanup (deviation 4)
typedef void (__attribute__((stdcall)) *SurfBltStdFn)(void *self, const D3DRectRaw *pDst, void *pSrcSurf, const D3DRectRaw *pSrcRc, uint32_t dwFlags, void *pFx); // [0x005fe234] +0x14, 6 pushes, RET 0x18 (deviation 5)
typedef void (__attribute__((thiscall)) *WeatherUpdateFn)(CWeatherParticleSystem *self, float dt, const float *pMat, const void *pProj, const void *pFocus); // weather vtbl +0x0c, RET 0x10 (deviation 7)
typedef void (__attribute__((thiscall)) *WeatherRenderFn)(CWeatherParticleSystem *self, void *pCtx, const float *pMat, const void *pProj); // weather vtbl +0x10, RET 0xc

// DDBLTFX as this function uses it: only dwSize (=100, DX5 size; dialogs.cpp:716
// DDBLTFX_Min has the identical layout) and dwFillColor (+0x50) are written.
struct RQDDBLTFX {
    uint32_t dwSize;        // +0x00 written 0x64
    uint32_t dwDDFX;        // +0x04 never written at these sites (stack garbage kept)
    uint8_t  pad_08[0x48];
    uint32_t dwFillColor;   // +0x50
    uint8_t  pad_54[0x10];  // DX5 DDBLTFX tail (same 0x64 total as dialogs.cpp:716)
};
static_assert(offsetof(RQDDBLTFX, dwFillColor) == 0x50, "RQDDBLTFX::dwFillColor");
static_assert(sizeof(RQDDBLTFX) == 0x64, "RQDDBLTFX size");

static inline void RenderCtx_SceneSlot(void *ctx, int32_t off)
{
    ((RenderCtxSlotFn)(*(void ***)ctx)[off / 4])(ctx, ctx);
}

// The viewport-sized colour-fill, built twice byte-identically (0x004d0674..06c3
// and 0x004d091b..096a). g_IsHorizonVisible is zeroed only after the FIRST one
// (0x004d06c6), so it stays out of this helper.
static void Surf_FillViewportBlack(void)
{
    D3DRectRaw rect;                       // frame [ESP+0x10..0x1c] (0x004d0674..0698/06ba)
    rect.x1 = g_ViewportX;
    rect.y1 = g_ViewportY;
    rect.x2 = g_ViewportX + g_ViewportW;
    rect.y2 = g_ViewportY + g_ViewportH;
    RQDDBLTFX fx;
    fx.dwSize = 100;                       // 0x004d06ae MOV [ESP+0x2c],0x64
    fx.dwFillColor = 0;                    // 0x004d06b6 MOV [ESP+0x7c],ESI (+0x50 below the base)
    void *pSurf = (void *)g_BackBufferSurface_5fe234; // MOV EAX,[0x005fe234] 0x004d069e/0x004d0945
    ((SurfBltStdFn)(*(void ***)pSurf)[0x14 / 4])(pSurf, &rect, NULL, NULL,
        0x1000400, &fx);                   // DDBLT_WAIT|DDBLT_COLORFILL per menu.cpp:4735
}

// The tactical-map fog reveal at the camera's target fortress, written 4 times
// (0x004d0444/04c7/0538/05e3): EAX=[0x005bde80] (camera controller - NOT null-
// checked by the original at these sites, cf. explore.cpp:644), fort=[EAX]
// (targetFortress @+0x00, explore.cpp:675), skip if null; x/z = fort+0x1fc/+0x200;
// ECX=[0x005bc1f8] loaded between the two PUSHes (0x004d045c/0x004d0463).
static inline void RevealTacmapAtCameraFocus(void)
{
    void *fort = *(void **)g_pCameraController_5bde80;
    if (fort == NULL)
        return;
    CTacticalMapScreen_RevealRadarCircleInFogOfWar(
        g_pWorldTerrain_5bc1f8,
        *(const uint32_t *)((const uint8_t *)fort + 0x1fc),
        *(const uint32_t *)((const uint8_t *)fort + 0x200));
}
uint32_t __attribute__((stdcall)) Render_MasterFrameUpdate(uint32_t arg1)
{
    (void)arg1;                                  // [ESP+0x80] never read; RET 0x4 pops it
    Hud_ApplyPendingFullRedraw();                // retired hud_redraw.cpp:32 RE_WRAP entry check

    SetCursor(NULL);                             // 0x004d0356 PUSH ESI / 0x004d0357 CALL [0x006006dc] (SetCursor import, fnctx APIs)
    if (g_bWorldEditorMode_58a0d4 != 0)          // 0x004d035d
        return WorldEditor_MainFrameLoop();                   // 0x004d0365; early epilogue 0x004d036a..06e returns EAX of 0x00450360

    void *pNet = g_NetSession_574644;            // 0x004d0371 (reply name g_pNetWorldSyncManager)
    if (pNet == NULL)
        g_nNetSyncResult_5be2f0 = 0;             // 0x004d037d
    else
        g_nNetSyncResult_5be2f0 = CNetWorldSyncManager_TickWorldSync(pNet); // 0x004d0385/0x004d038a (deviation 1)

    if (g_bFogStateDirty_5be608 != 0) {          // 0x004d038f..0x004d03a8
        CFogAndSkyRenderer_BuildAndExecuteFogStateBuffer(  // 0x004d03aa..0x004d03b2 (sky.h:421 thiscall RET 0xc; g_FogTableManager_5be600=0x005be600 at file:1895)
            (CFogTableManager *)g_FogTableManager_5be600,        //   MOV ECX,0x5be600 0x004d03ad
            (void *)g_pD3DContext_5fd488,        //   PUSH EDX arg0 [0x005fd488] 0x004d03a0/03ac
            (void *)g_pD3DDevice_5fd48c,         //   PUSH ECX device [0x005fd48c] 0x004d039a/03ab
            (void *)g_pD3DViewport_5b719c);      //   PUSH EAX viewport [0x005b719c] 0x004d0395/03aa
        g_bFogStateDirty_5be608 = 0;             // 0x004d03b7
    }

    uint8_t bMulti = g_bMultiplayerMode_5b8868;  // 0x004d03bd MOV AL (the reply's "FortYard" gate; canonical globals.h:946)
    void *pFileDlg = g_pFileDialog;              // 0x004d03c2 (the original keeps it in ECX for the 0x004d0512 test)

    if (bMulti != 0 && pFileDlg != NULL) {       // 0x004d03c8..0x004d03d3 (multi/yard + load-save dialog open)
        RenderCtx_SceneSlot(g_pRenderContext_5fd490, 0x28);              // 0x004d03d5..0x004d03dd (deviation 3)
        FortYardScreen_UpdateAndRender(g_pGameModeState_5b78d0);         // 0x004d03e0 ECX / 0x004d03e6 CALL
        if (g_pModalDialog_5b9a18 != NULL) {                             // 0x004d03eb
            *(uint16_t *)((uint8_t *)g_HudState_5b6dfc + 0x13e4) = 1;    // 0x004d03f7/03fd MOV word,BP (EBP=1 set 0x004d03ca)
            UpdateAndRenderActiveModalDialog();                          // 0x004d0404
            RenderCtx_SceneSlot(g_pRenderContext_5fd490, 0x2c);          // 0x004d0409..0x004d0411
        } else {
            RenderCtx_SceneSlot(g_pRenderContext_5fd490, 0x2c);          // LAB_0x004d0484 (shared with the tacmap branch)
        }
        goto after_scene;                                              // 0x004d0414 / 0x004d048f
    }

    if (bMulti != 0)
        goto standard;                         // 0x004d041b JNZ LAB_0x004d05cf (yard with no dialog -> standard 3D frame)

    if (((uint8_t *)g_pWorldTerrain_5bc1f8)[0x01] != 0) {  // 0x004d0421..0x004d042c in-game tactical map open (CTacticalMapScreen::isOpen, tacmap.h)
        RenderCtx_SceneSlot(g_pRenderContext_5fd490, 0x28);              // 0x004d042e..0x004d0436
        Clock_MissionTick(g_nNetSyncResult_5be2f0, NULL);                // 0x004d0439/0x004d043f (deviation 2)
        RevealTacmapAtCameraFocus();                                     // 0x004d0444..0x004d0464
        CTacticalMapScreen_UpdateAndRenderInGameMap(g_pWorldTerrain_5bc1f8); // 0x004d0469/0x004d046f
        CHudManager_CheckResolutionOrModeChange(g_HudState_5b6dfc);                                 // 0x004d0474/0x004d047a
        UiTree_UpdateAllTreesAndScrollbars();                                                  // 0x004d047f
        RenderCtx_SceneSlot(g_pRenderContext_5fd490, 0x2c);              // 0x004d0484..0x004d048c
        goto after_scene;                                                // 0x004d048f
    }

    if (((uint8_t *)g_pScreen5bbe64)[0x01] != 0) { // 0x004d049c..0x004d04a7 Esc/pause screen open (menu.cpp:249 b01)
        RenderCtx_SceneSlot(g_pRenderContext_5fd490, 0x28);              // 0x004d04a9..0x004d04b1
        if (g_NetSession_574644 != NULL) {                               // 0x004d04b4
            Clock_MissionTick(g_nNetSyncResult_5be2f0, NULL);            // 0x004d04bc/0x004d04c2
            RevealTacmapAtCameraFocus();                                 // 0x004d04c7..0x004d04e7
        }
        CursorGallery_RestoreCursorBackground(g_pCursorGallery_5b78dc,
            g_pBackBuffer_5fe230);                                       // 0x004d04ec..0x004d04f8 (deviation 6: [0x005fe230])
        UpdateMenuEngineWrapper();                                       // 0x004d04fd/0x004d0503
        goto tail_0579;                                                  // 0x004d0508
    }

    if (pFileDlg != NULL) {                      // 0x004d0512 (original tests the ECX cached at 0x004d03c2)
        RenderCtx_SceneSlot(g_pRenderContext_5fd490, 0x28);              // 0x004d051a..0x004d0522
        if (g_NetSession_574644 != NULL) {                               // 0x004d0525
            Clock_MissionTick(g_nNetSyncResult_5be2f0, NULL);            // 0x004d052d/0x004d0533
            RevealTacmapAtCameraFocus();                                 // 0x004d0538..0x004d0558
        }
        CursorGallery_RestoreCursorBackground(g_pCursorGallery_5b78dc,
            g_pBackBuffer_5fe230);                                       // 0x004d055d..0x004d0569 (deviation 6)
        CFileDialogScreen_UpdateAndRender(pFileDlg);                     // 0x004d056e/0x004d0574
        goto tail_0579;                                                  // falls into LAB_0x004d0579
    }
    goto standard;                               // 0x004d0514 JZ LAB_0x004d05cf

tail_0579: // LAB_0x004d0579 (menu + file-dialog branches share this draw tail)
    CHudManager_CheckResolutionOrModeChange(g_HudState_5b6dfc);                                    // 0x004d0579/0x004d057f
    if (g_pModalDialog_5b9a18 != NULL) {                                // 0x004d0584
        *(uint16_t *)((uint8_t *)g_HudState_5b6dfc + 0x13e4) = 1;       // 0x004d058c..0x004d0592
        UpdateAndRenderActiveModalDialog();                             // 0x004d0599
    }
    CursorGallery_RenderSoftwareCursorAt(g_pCursorGallery_5b78dc,
        g_pBackBuffer_5fe230,                                           // 0x004d05ab (deviation 6)
        (int16_t)g_CursorX_5b7874, (int16_t)g_CursorY_5b7878);          // 0x004d059e..0x004d05ba (16-bit loads into dirty dwords; menu.cpp:1570 reads shorts)
    RenderCtx_SceneSlot(g_pRenderContext_5fd490, 0x2c);                 // 0x004d05bf..0x004d05c7
    goto after_scene;                                                   // 0x004d05ca

standard: // LAB_0x004d05cf - the standard 3D mission/yard frame
    Clock_MissionTick(g_nNetSyncResult_5be2f0, NULL);                   // 0x004d05cf/0x004d05d5 unconditional
    if (g_bMultiplayerMode_5b8868 == 0)                                 // 0x004d05da re-reads AL after the CALL
        RevealTacmapAtCameraFocus();                                    // 0x004d05e3..0x004d0602
    CHudManager_CheckResolutionOrModeChange(g_HudState_5b6dfc);                                    // 0x004d0607/0x004d060d
    {
        D3DRectRaw rect;                                                // frame [ESP+0x10..0x1c] (0x004d0623..0643)
        rect.x1 = g_ViewportX;
        rect.y1 = g_ViewportY;
        rect.x2 = g_ViewportX + g_ViewportW;
        rect.y2 = g_ViewportY + g_ViewportH;
        void *pVp = (void *)g_pD3DRenderer_5fd494;                      // MOV EAX,[0x005fd494] 0x004d0638
        ((VpClearStdFn)(*(void ***)pVp)[0x30 / 4])(pVp, 1, &rect, 2);   // 0x004d0641..0x004d064c Z-buffer clear, this site pops nothing (deviation 4)
    }
    if ((g_bMultiplayerMode_5b8868 == 0 || g_pGameModeState_5b78d0[0x16] != 0)
        && g_bSkipTerrainRender_5b7888 == 0) {                          // 0x004d064f..0x004d066b
        CSkyAndHorizonRenderer_RenderSkyAndHorizonFill();               // 0x004d066d (sky.h:440, cdecl plain RET)
    } else {
        Surf_FillViewportBlack();                                       // 0x004d0674..0x004d06c3 (deviation 5)
        g_IsHorizonVisible = 0;                                         // 0x004d06c6 MOV [0x005e1624],ESI (globals.h:1177)
    }
    SceneVis_CullFrustumAndCollect(g_pSceneVisInstance);                // 0x004d06cc/0x004d06d1 (scenevis.h:512, RET 0)
    RenderCtx_SceneSlot(g_pRenderContext_5fd490, 0x28);                 // 0x004d06d6..0x004d06de
    CSceneVisibilityManager_RenderVisibleScene(g_pSceneVisInstance);    // 0x004d06e1/0x004d06e6 (scenevis.h:489)
    Explore_UpdatePlayerInputAndCursor();                               // 0x004d06eb (explore.cpp:734 rebuild)
    UiTree_UpdateAllTreesAndScrollbars();                                                     // 0x004d06f0
    if (g_pModalDialog_5b9a18 != NULL)
        g_MenuEngineFlag_5b7be0 = 1;                                    // 0x004d06fd MOV [0x005b7be0],EBP(1) (globals.h:908; the reply's "draw software cursor")
    CHudManager_UpdateAllPanelStates(g_HudState_5b6dfc);                                    // 0x004d0703/0x004d0709
    GraphicsEngine_Render3DOverlaysAndBlitViewport();                   // 0x004d070e

    {
        CWeatherParticleSystem *pWpt = g_ActiveWeatherSystem_5e0a44;    // 0x004d0713 (RE_NOTES:184/367 the per-frame weather block)
        if (pWpt != NULL
            && (g_bMultiplayerMode_5b8868 == 0 || g_pGameModeState_5b78d0[0x16] != 0)
            && g_bSkipTerrainRender_5b7888 == 0) {                      // 0x004d0719..0x004d073e (same gate as the sky fill)
            void *pCtrl = g_pCameraController_5bde80;                   // 0x004d0740 (NULL-checked HERE, unlike the reveal sites)
            if (pCtrl != NULL && *(void **)pCtrl != NULL) {             // 0x004d0745..0x004d074d
                void *fort = *(void **)pCtrl;
                g_WeatherFocusX_5be300 = *(const uint32_t *)((const uint8_t *)fort + 0x1fc); // 0x004d074f/0x004d0760
                g_WeatherFocusY_5be304 = g_DefaultWeatherCamY_589a84;   // 0x004d0766/0x004d076c (globals.h:740 float)
                g_WeatherFocusZ_5be308 = *(const uint32_t *)((const uint8_t *)fort + 0x200); // 0x004d0772/0x004d0782
                void **wtbl = *(void ***)pWpt;                          // MOV EDX,[ECX] 0x004d0787
                ((WeatherUpdateFn)wtbl[0x0c / 4])(pWpt, g_fFrameDt_5bd940,
                    (const float *)&g_ViewMat_00558e08, g_ViewProjMatrix, // block view (D11)
                    &g_WeatherFocusX_5be300);                           // 0x004d0755/0778/077d PUSH imm + 0x004d075a FLD / 0x004d078a FSTP [ESP] (the PUSH ECX at 0x004d0789 is scratch, overwritten - deviation 7)
            }
            void **wtbl = *(void ***)pWpt;                              // 0x004d0790/0x004d079c reload
            ((WeatherRenderFn)wtbl[0x10 / 4])(pWpt, (void *)g_pRenderContext_5fd490,
                (const float *)&g_ViewMat_00558e08, g_ViewProjMatrix); // 0x004d0796..0x004d07a9 (runs even when the focus stores were skipped)
        }
    }
    GraphicsEngine_RenderSelectionBoxAndConsole();                      // 0x004d07ac
    HudManager_LockAndRenderToCacheSurface();                           // 0x004d07b1
    CHudManager_BlitDirtyRectsToScreen(g_HudState_5b6dfc);                                    // 0x004d07b6/0x004d07bc
    CHudManager_Render3DUnitPreviewViewport(g_HudState_5b6dfc);         // 0x004d07c1/0x004d07c7
    RenderCtx_SceneSlot(g_pRenderContext_5fd490, 0x2c);                 // 0x004d07cc..0x004d07d4

    {   // yard-flag save/restore 0x004d07d7..0x004d0810. The braced block is the
        // V060 jump-across-init fix (RE_NOTES session 110, kept in M060b_reply.txt).
        uint8_t savedYard16 = 0;                                        // stack byte [ESP+0xf] (0x004d07f4 store / 0x004d080c load)
        if (g_pGameModeState_5b78d0 != NULL) {                          // 0x004d07d7..0x004d07df
            uint8_t orig16 = g_pGameModeState_5b78d0[0x16];             // MOV BL,[ECX+0x16] 0x004d07e1
            FortYardScreen_UpdateAndRender(g_pGameModeState_5b78d0);    // 0x004d07e4 (ECX still [0x005b78d0] from 0x004d07d7)
            savedYard16 = g_pGameModeState_5b78d0[0x16];                // MOV DL,[EAX+0x16] 0x004d07ee
            g_pGameModeState_5b78d0[0x16] = orig16;                     // MOV [EAX+0x16],BL 0x004d07f1
        }
        CHudManager_RenderDirectToScreenOverlays(g_HudState_5b6dfc);                                // 0x004d07f8/0x004d07fe
        if (g_pGameModeState_5b78d0 != NULL)
            g_pGameModeState_5b78d0[0x16] = savedYard16;                // 0x004d080c/0x004d0810
    }
    CHudManager_EndFrameAndSwapDirtyBuffers(g_HudState_5b6dfc);                                    // 0x004d0813/0x004d0819
    Explore_ClearHoverSelectionFlags();                                 // 0x004d081e (explore.cpp:1633 rebuild)

    if (g_bMultiplayerMode_5b8868 == 0                                  // 0x004d0823..0x004d0854 M-key map toggle
        && *(void **)g_pCameraController_5bde80 != NULL                 // 0x004d082c/0x004d0832 (no pCtrl null check, like the original)
        && (g_pModal573bbc == NULL
            || *(const int32_t *)((const uint8_t *)g_pModal573bbc + 0xa0) == 0) // 0x004d0836..0x004d0845 (menu.cpp:271 ModalGate573bbc::active0a0)
        && g_bSkipTerrainRender_5b7888 == 0                             // 0x004d0847
        && CInputMapper_WasKeyPressed(0x4d, 1) != 0) {                  // 0x004d0850 MOV EDX,EBP / 0x004d0852 MOV CL,0x4d / CALL (deviation 8)
        SoundPlayChannel(g_SoundMgr_5b78c8, 0x4d);                          // 0x004d085d..0x004d0865 PUSH 0x4d, ECX=[0x005b78c8]
        CTacticalMapScreen_OpenInGameMapOverlay(g_pWorldTerrain_5bc1f8);// 0x004d086a/0x004d0870
        if (g_pSoftwareCursorManager != NULL) {                         // 0x004d0875 [0x00574be0] (deviation 8: cursor manager)
            g_pSoftwareCursorManager->bSaveUnder1Valid = 0;             // 0x004d087e MOV [EAX+0x94],ESI
            g_pSoftwareCursorManager->bSaveUnderBothBuffers = 1;        // 0x004d0884..0x004d0889 MOV [EAX+0x54],EBP
        }
    }

    if (g_pModalDialog_5b9a18 != NULL) {                                // 0x004d088c
        *(uint16_t *)((uint8_t *)g_HudState_5b6dfc + 0x13e4) = 1;       // 0x004d0894..0x004d0899
        UpdateAndRenderActiveModalDialog();                             // 0x004d08a0
    }

after_scene: // LAB_0x004d08a5
    if (g_MenuEngineFlag_5b7be0 != 0)                                   // 0x004d08a5
        CursorGallery_RenderSoftwareCursorAt(g_pCursorGallery_5b78dc,
            g_pBackBuffer_5fe230,                                       // 0x004d08bb (deviation 6)
            (int16_t)g_CursorX_5b7874, (int16_t)g_CursorY_5b7878);      // 0x004d08ad..0x004d08c9 (CX=y, DX=x 16-bit loads)
    if (g_NetSession_574644 != NULL)
        CNetWorldSyncManager_PurgeStaleObjects(g_NetSession_574644);                              // 0x004d08ce..0x004d08d8 (deviation 1)
    FK_FrameStep(g_pKeyMgrBlock_5b9a20);                                // 0x004d08dd/0x004d08e2 (fastkey.cpp rebuild)
    FM_FrameSnapshot((uint32_t *)&g_pMouseHookMgr_5b9cdc, NULL);       // 0x004d08e7/0x004d08ec (EDX made inside - st_fastmouse.cpp:197)
    SoundFlushQueues(g_SoundMgr_5b78c8);                                   // 0x004d08f1/0x004d08f7 (msound.cpp rebuild)
    SoundAccumFlush(g_SoundMgr_5b78c8);                                    // 0x004d08fc/0x004d0902

    if (g_pGameModeState_5b78d0 != NULL) {                              // 0x004d0907..0x004d0919
        uint8_t st14 = g_pGameModeState_5b78d0[0x14];                   // MOV AL,[EAX+0x14]
        if (st14 == 3 || st14 == 0)                                     // CMP AL,3 / TEST AL,AL
            Surf_FillViewportBlack();                                   // 0x004d091b..0x004d096a (deviation 5; NO g_IsHorizonVisible store here)
    }
    g_5b89bc++;                                                         // 0x004d096d..0x004d0974 (rendered-frame counter)
    return 1;                                                           // 0x004d0979 MOV EAX,EBP(1); epilogue RET 0x4 0x004d097b..0x004d0983
}
RE_REPLACE_SIG(0x004d0350, Render_MasterFrameUpdate, "asource/explore_world.cpp", "83ec785633");
// RE_SELFTEST_SKIP(0x004d0350): (M136ac s531, CALL sites grepped this
// session from strat_all.asm) whole-frame orchestrator over live game and
// D3D state: SetCursor import CALL [0x006006dc] at 0x004d0357, editor/world
// legs CALL 0x00450360 at 0x004d0365 and CALL 0x0041cf80 at 0x004d0385,
// queue build CALL 0x004d5200 at 0x004d03b2, COM-style indirect CALL
// [ECX+0x28] at 0x004d03dd, CALL 0x004f5220 at 0x004d03e6, preceded by
// CALL 0x004d4720 at 0x004d033c - no headless fixture (same class as the
// 0x004d0bd0/0x004d0dd0 skips in st_renderqueue.cpp).

// ===========================================================================
// Section 6 (I122, M060 leftovers - M060_PARTIAL_11of25_truncated.txt): the
// loadunit helper cluster 0x004cc2f0..0x004cdf90. ASM read IN FULL THIS
// session (tools/scripts/asm.py against decomp/strat_all.asm). The PREP
// names below follow docs/subsystems/renderer_map.md and containers.h.
// ===========================================================================

#include "mathtypes.h" // CMatrix4x4 m[4][4] row-major (0x004cdd20)

namespace {

// 0x004cc2f0 SModelMeshGroup_ReleaseExecuteBuffer: thiscall(ECX = group), plain
// RET (30 B). 004cc2f0..0fc: PUSH ESI; MOV ESI,ECX; EAX=[ESI] (group+0x00 =
// pExecuteBuffer); TEST EAX,EAX; JZ 004cc2ff; MOV ECX,[EAX] (buffer vtable);
// PUSH EAX; CALL dword [ECX+0x8] = DX5 COM Release (game convention: this
// pushed, callee RET 4 - same slot as the ComRelease helper in section 2);
// 004cc2ff: MOV [ESI],0 (buffer released); MOV [ESI+4],0x87654321 (the
// destroyed magic of SModelMeshGroup::uMagicGuard, model_asset.h:53..56);
// POP ESI; RET 004cc30c/0d.
#undef SModelMeshGroup_ReleaseExecuteBuffer
void __attribute__((thiscall)) SModelMeshGroup_ReleaseExecuteBuffer(SModelMeshGroup *self)
{
    if (self->pExecuteBuffer != NULL)       // 004cc2f5 TEST EAX,EAX
        ComRelease(self->pExecuteBuffer);   // 004cc2f9..0fc CALL [ECX+0x8]
    self->pExecuteBuffer = NULL;            // 004cc2ff
    self->uMagicGuard = 0x87654321u;        // 004cc305
}
RE_REPLACE_SIG(0x004cc2f0, SModelMeshGroup_ReleaseExecuteBuffer, "loadunit", "568bf18b06");

// 0x004cdf70 CPtrList_ResetCursorToHead: thiscall(ECX = CPtrList), plain RET
// (18 B). 004cdf70: MOV EAX,[ECX] (head); XOR EDX,EDX; TEST EAX,EAX;
// SETNZ DL (1 when the list is non-empty); MOV [ECX+8],EAX (cursor = head);
// MOV EAX,EDX; MOV [ECX+0x10],EAX (cursorValid flag); RET. List layout =
// containers.h CPtrList (head/tail/cursor/count/cursorValid), nodes = CPtrNode.
#undef CPtrList_ResetCursorToHead
int32_t __attribute__((thiscall)) CPtrList_ResetCursorToHead(CPtrList *self)
{
    self->cursor = self->head;                            // 004cdf79
    self->cursorValid = (self->head != NULL) ? 1 : 0;     // 004cdf76 SETNZ DL
    // A964s (asm-checked 483): 004cdf7c MOV EAX,EDX then 004cdf81 RET - the flag IS
    // the return value, so the hook must not leave EAX undefined. The only call in
    // the binary is 004cc1a2 (inside 0x004cc110), which overwrites EAX at 004cc1a7
    // without reading it: ABI fidelity, no visible change today.
    return self->cursorValid;                             // 004cdf7c
}
RE_REPLACE_SIG(0x004cdf70, CPtrList_ResetCursorToHead, "containers", "8b0133d285");

// 0x004cdf90 CPtrList_RemoveAtCursor: thiscall(ECX = CPtrList), plain RET,
// EAX = 1 removed / 0 empty (200 B). Node disposal at 004cdff0..ff7 and
// 004ce03e..45: PUSH node; node+8 = node+4 = 0; CALL 0x00523220 (crt_free);
// ADD ESP,4. Cursor path 004cdf90..005: count-- (004cdf9a..9e); if the cursor
// node IS head, head = [old head +4] (004cdfa7 reads [EDX+4] with EDX = the
// OLD head at [ECX], not the node); same for tail/+8 (004cdfb3). Cursor step
// 004cdfb9..cf: cursor = node->next, or cursor = node->prev AND cursorValid--
// (DEC with no TEST) when node->next == 0. Splice 004cdfd2..ef:
// node->prev -> +4 = node->next; node->next -> +8 = node->prev (each guarded
// only on the neighbour itself). Head path 004ce006..4d (cursor == 0): node =
// head (0-count guard at 004ce00a returns 0); count--; newhead = head->next
// stored at 004ce028; when newhead == 0 clear tail/cursor/cursorValid
// (004ce02c..32), else newhead->prev = 0 (004ce037); the dead node != 0 test
// at 004ce017 can never branch (node came from a non-null head).
#undef CPtrList_RemoveAtCursor
uint32_t __attribute__((thiscall)) CPtrList_RemoveAtCursor(CPtrList *self)
{
    CPtrNode *node = self->cursor;                    // 004cdf90
    if (node != NULL) {
        self->count--;                                // 004cdf9a..9e
        if (node == self->head)                       // 004cdfa1..a5
            self->head = self->head->next;            // 004cdfa7/aa
        if (node == self->tail)                       // 004cdfac..b1
            self->tail = self->tail->prev;            // 004cdfb3/b6
        if (node->next != NULL) {                     // 004cdfb9..be
            self->cursor = node->next;                // 004cdfc0
        } else {
            self->cursor = node->prev;                // 004cdfc5/c8
            self->cursorValid--;                      // 004cdfcb..cf DEC EDX
        }
        if (node->prev != NULL)                       // 004cdfd2..d7
            node->prev->next = node->next;            // 004cdfd9/dc
        if (node->next != NULL)                       // 004cdfdf..e4
            node->next->prev = node->prev;            // 004cdfe6/e9
        node->prev = NULL;                            // 004cdff1
        node->next = NULL;                            // 004cdff4
        crt_free(node);                               // 004cdff7 CALL 0x00523220
        return 1;                                     // 004cdfff
    }
    node = self->head;                                // 004ce006
    if (node == NULL)                                 // 004ce008/0a
        return 0;                                     // 004ce054
    self->count--;                                    // 004ce00e..12
    CPtrNode *newhead = self->head->next;             // 004ce021/23
    self->head = newhead;                             // 004ce028
    if (newhead == NULL) {                            // 004ce02a
        self->tail = NULL;                            // 004ce02c
        self->cursor = NULL;                          // 004ce02f
        self->cursorValid = 0;                        // 004ce032
    } else {
        newhead->prev = NULL;                         // 004ce037
    }
    node->prev = NULL;                                // 004ce03f
    node->next = NULL;                                // 004ce042
    crt_free(node);                                   // 004ce045 CALL 0x00523220
    return 1;                                         // 004ce04d
}
// RE_SELFTEST_SKIP(0x004cdf90): the removed node must be CRT-heap owned
// (crt_free = 0x00523220 on the node); the harness cannot mirror the heap
// (st_entities.cpp:264 precedent). Body read IN FULL against the asm.
RE_REPLACE_SIG(0x004cdf90, CPtrList_RemoveAtCursor, "containers", "8b41085633");

// 0x004cdd20 CMatrix4x4_SetIdentity: thiscall(ECX = matrix), plain RET (54 B).
// 004cdd20: MOV EDX,0x3f800000; XOR EAX,EAX; then sixteen dword stores -
// EDX at +0x00/+0x14/+0x28/+0x3c (the m[row][row] diagonal of the row-major
// CMatrix4x4, mathtypes.h:100) and EAX (0) at every other offset.
void __attribute__((thiscall)) CMatrix4x4_SetIdentity(CMatrix4x4 *self)
{
    for (int r = 0; r < 4; r++)
        for (int c = 0; c < 4; c++)
            self->m[r][c] = (r == c) ? 1.0f : 0.0f;   // 004cdd27..004cdd53
}
RE_REPLACE_SIG(0x004cdd20, CMatrix4x4_SetIdentity, "math", "ba0000803f");

// 0x004cc310 LoadUnit_SortTopThreeTerrainMaterialsByWidth: __cdecl void, RET
// (560 B, 004cc310..004cc53f read IN FULL). The 0x005be0c8..0x005be0f0 block is
// THREE parallel 3-element columns (globals.h's g_CurMatTex0/Handle0/Flag0 names
// are the columns' D11 auto-names: column 0 = (c8,d8,e8), column 1 = (cc,dc,ec),
// column 2 = (d0,e0,f0)); only the e8-row entries are dereferenced. Validity
// chain (three guards at 004cc324.., 004cc387.., 004cc3ae..):
// mat, [mat+0x04], [[mat+0x04]+0x08], [[[mat+0x04]+0x08]+0x00] all != 0
// (CMaterialAsset+0x04 tex asset -> +0x08 frame array -> frames[0].m_pDDSurface).
// 004cc319..: column-0 entry invalid -> return unchanged; invalid column-1 entry
// is replaced by the column-0 triple (004cc36b..77), invalid column-2 likewise
// (004cc39a..a8). Width 004cc3d2..44f (three open-coded blocks): stack desc
// buffer 27 dwords zeroed, desc[0] = 0x6c, CALL [surface vtable + 0x58] with
// (this = surface pushed last, &desc) - game COM convention (stdcall pops both),
// so the readback MOV EBX/ESI/ECX,[ESP+0x18] = desc+0x0c = DDSURFACEDESC dwWidth.
// Sort (CMP/JLE SIGNED): pass1 004cc453 swaps col0<->col1 when w1 > w0 (the
// 004cc45f..9b XOR dance ends ESI = w0, EAX = w1); pass2 004cc4a9 swaps
// col0<->col2 when w2 > that max (004cc4b9/4bb XOR EBX,EAX + MOV EBX,EAX leaves
// EBX = EAX); pass3 004cc4f3 swaps col1<->col2 when EBX > ESI. A full descending
// 3-element network; the register juggling is replicated literally.
// RE_SELFTEST below builds the object chain in st.buf with a static fake
// vtable; here it needs only the same memory reads as the original.
static bool LoadUnit_MatChainOk(void *mat)
{
    if (mat == NULL) return false;                        // 004cc319 / 004cc356...
    void *tex = *(void **)((uint8_t *)mat + 0x04);        // CMaterialAsset::unk_04
    if (tex == NULL) return false;                        // 004cc327
    void *frames = *(void **)((uint8_t *)tex + 0x08);     // +0x08 frame array
    if (frames == NULL) return false;                     // 004cc332
    return *(void **)((uint8_t *)frames + 0x00) != NULL;  // frames[0].m_pDDSurface
}
static uint32_t LoadUnit_MatSurfaceWidth(void *mat)       // 004cc3da..004cc3ed pattern
{
    void *tex = *(void **)((uint8_t *)mat + 0x04);
    void *frames = *(void **)((uint8_t *)tex + 0x08);
    void *surf = *(void **)((uint8_t *)frames + 0x00);
    uint32_t desc[27];
    memset(desc, 0, sizeof desc);                         // 004cc3c5..004cc3d0
    desc[0] = 0x6c;                                       // 004cc3d2
    typedef uint32_t(__attribute__((stdcall)) *GetSurfaceDescFn)(void *self, uint32_t *desc);
    ((GetSurfaceDescFn *)(*(void ***)surf))[0x58 / 4](surf, desc);   // 004cc3e8/e9 + CALL
    return desc[0x0c / 4];                                // MOV EBX/ESI/ECX,[ESP+0x18]
}
static void LoadUnit_SwapMaterialColumn(int i, int j)
{
    void *t;
    switch (i * 3 + j)
    {
    case 0 * 3 + 1:                                       // 004cc459..004cc4a3
        t = g_CurMatTex0_5be0c8;    g_CurMatTex0_5be0c8 = g_CurMatTex1_5be0cc;    g_CurMatTex1_5be0cc = t;
        t = g_CurMatHandle0_5be0d8; g_CurMatHandle0_5be0d8 = g_CurMatHandle1_5be0dc; g_CurMatHandle1_5be0dc = t;
        t = g_CurMatFlag0_5be0e8;   g_CurMatFlag0_5be0e8 = g_CurMatFlag1_5be0ec;   g_CurMatFlag1_5be0ec = t;
        break;
    case 0 * 3 + 2:                                       // 004cc4ad..004cc4ee
        t = g_CurMatTex0_5be0c8;    g_CurMatTex0_5be0c8 = g_CurMatTex2_5be0d0;    g_CurMatTex2_5be0d0 = t;
        t = g_CurMatHandle0_5be0d8; g_CurMatHandle0_5be0d8 = g_CurMatHandle2_5be0e0; g_CurMatHandle2_5be0e0 = t;
        t = g_CurMatFlag0_5be0e8;   g_CurMatFlag0_5be0e8 = g_CurMatFlag2_5be0f0;   g_CurMatFlag2_5be0f0 = t;
        break;
    default:                                              // 1,2 -> 004cc4f7..004cc534
        t = g_CurMatTex1_5be0cc;    g_CurMatTex1_5be0cc = g_CurMatTex2_5be0d0;    g_CurMatTex2_5be0d0 = t;
        t = g_CurMatHandle1_5be0dc; g_CurMatHandle1_5be0dc = g_CurMatHandle2_5be0e0; g_CurMatHandle2_5be0e0 = t;
        t = g_CurMatFlag1_5be0ec;   g_CurMatFlag1_5be0ec = g_CurMatFlag2_5be0f0;   g_CurMatFlag2_5be0f0 = t;
        break;
    }
}
void LoadUnit_SortTopThreeTerrainMaterialsByWidth(void)
{
    if (!LoadUnit_MatChainOk(g_CurMatFlag0_5be0e8))       // 004cc319..004cc33d
        return;                                           // JZ 004cc539
    if (!LoadUnit_MatChainOk(g_CurMatFlag1_5be0ec))       // 004cc343..004cc369
    {
        g_CurMatTex1_5be0cc    = g_CurMatTex0_5be0c8;     // 004cc36b..004cc377
        g_CurMatHandle1_5be0dc = g_CurMatHandle0_5be0d8;
        g_CurMatFlag1_5be0ec   = g_CurMatFlag0_5be0e8;
    }
    if (!LoadUnit_MatChainOk(g_CurMatFlag2_5be0f0))       // 004cc37d..004cc398
    {
        g_CurMatTex2_5be0d0    = g_CurMatTex0_5be0c8;     // 004cc39a..004cc3a8
        g_CurMatHandle2_5be0e0 = g_CurMatHandle0_5be0d8;
        g_CurMatFlag2_5be0f0   = g_CurMatFlag0_5be0e8;
    }
    if (!LoadUnit_MatChainOk(g_CurMatFlag0_5be0e8))       // 004cc3ae..004cc3bf
        return;                                           // JZ 004cc539
    uint32_t ebx = LoadUnit_MatSurfaceWidth(g_CurMatFlag2_5be0f0);  // 004cc3d2..004cc3ed
    uint32_t esi = LoadUnit_MatSurfaceWidth(g_CurMatFlag1_5be0ec);  // 004cc3fe..004cc41e
    uint32_t ecx = LoadUnit_MatSurfaceWidth(g_CurMatFlag0_5be0e8);  // 004cc42f..004cc44f
    uint32_t eax = ecx;                                   // 004cc455 MOV EAX,ECX
    if ((int32_t)esi > (int32_t)ecx)                      // 004cc453 CMP / JLE 004cc4a9
    {
        LoadUnit_SwapMaterialColumn(0, 1);
        eax = esi; esi = ecx;                             // 004cc45f..004cc49b XOR dance
    }
    if ((int32_t)ebx > (int32_t)eax)                      // 004cc4a9 CMP / JLE 004cc4f3
    {
        LoadUnit_SwapMaterialColumn(0, 2);
        ebx = eax;                                        // 004cc4b9/4bb XOR + MOV EBX,EAX
    }
    if ((int32_t)ebx > (int32_t)esi)                      // 004cc4f3 CMP / JLE 004cc539
        LoadUnit_SwapMaterialColumn(1, 2);
}
RE_REPLACE_SIG(0x004cc310, LoadUnit_SortTopThreeTerrainMaterialsByWidth, "loadunit", "8b0de8e05b");

} // anonymous namespace (section 6 part 1)

// 0x004ccf30 LoadUnit_EmitPreRenderStateInstructions: __fastcall(ECX = ppCur,
// EDX = nModelTypeTag), plain RET (304 B; 004ccf30..0x004cd052 read IN FULL).
// Dispatch 004ccf32..45: t = tag - 0x4647; t==0 -> A (004ccffa); t-=6, t==0
// (tag 0x464D) -> B (004ccf88); t-=7, t!=0 -> do nothing (004cd052 RET);
// tag 0x4654 -> C, gated by [0x005fdc74] != 0 (004ccf4b..52 - the D11 name
// g_IsSoftwareRenderer_5fdc74; the WATCH note at section 2 applies: nonzero
// here ENABLES the block). Every branch is open-coded dword/byte stores at
// the cursor p = *ppCur with *ppCur advanced 4 at a time (the compiler reloads
// [ECX] at every store; the writes and the final cursor are reproduced 1:1).
namespace {

void __attribute__((fastcall)) LoadUnit_EmitPreRenderStateInstructions(uint8_t **ppCur, int32_t nModelTypeTag)
{
    uint32_t t = (uint32_t)nModelTypeTag - 0x4647u;          // 004ccf32 SUB EAX,0x4647
    if (t == 0)                                              // 004ccf37 JZ 004ccffa (tag 0x4647)
    {
        uint8_t *p = *ppCur;
        p[0] = 8; p[1] = 8;                                  // 004ccffa..004cd005
        *(uint16_t *)(p + 2) = 3;
        *ppCur = p + 4;                                      // 004cd00d..012
        *(uint32_t *)(p + 0x04) = 4;                         // 004cd014
        *(uint32_t *)(p + 0x08) = 1;                         // 004cd01c
        *ppCur = p + 0x0c;                                   // 004cd023..02a
        *(uint32_t *)(p + 0x0c) = 7;                         // 004cd02e
        *(uint32_t *)(p + 0x10) = 0;                         // 004cd036 (EDX = XOR 0)
        *ppCur = p + 0x14;                                   // 004cd039..03e
        *(uint32_t *)(p + 0x14) = 0xe;                       // 004cd040
        *(uint32_t *)(p + 0x18) = 0;                         // 004cd048
        *ppCur = p + 0x1c;                                   // 004cd04b..050
        return;                                              // 004cd052 RET
    }
    t -= 6;
    if (t == 0)                                              // 004ccf40 JZ 004ccf88 (tag 0x464D)
    {
        uint8_t *p = *ppCur;
        p[0] = 8;                                            // 004ccf8f..96 (BEFORE the gate JZ)
        p[1] = 8;
        if (g_IsSoftwareRenderer_5fdc74 != 0)                // 004ccf88..8d, JZ taken at 004ccf9a
        {
            *(uint16_t *)(p + 2) = 1;                        // 004ccf9c..004ccfa3
            *ppCur = p + 4;                                  // 004ccfa7..04ccfac
            *(uint32_t *)(p + 0x04) = 4;                     // 004ccfae
            *(uint32_t *)(p + 0x08) = 1;                     // 004ccfb6
            *ppCur = p + 0x0c;                               // 004ccfb9..0fbe
            return;                                          // 004ccfc0 RET
        }
        *(uint16_t *)(p + 2) = 2;                            // 004ccfc1..0xc3
        *ppCur = p + 4;                                      // 004ccfc9..0xce
        *(uint32_t *)(p + 0x04) = 0x1d;                      // 004ccfd0
        *(uint32_t *)(p + 0x08) = 1;                         // 004ccfdd
        *ppCur = p + 0x0c;                                   // 004ccfe0..0xe5
        *(uint32_t *)(p + 0x0c) = 4;                         // 004ccfe7
        *(uint32_t *)(p + 0x10) = 1;                         // 004ccfef
        *ppCur = p + 0x14;                                   // 004ccff2..0ff7
        return;                                              // 004cd052 RET
    }
    t -= 7;
    if (t != 0) return;                                      // 004ccf45 JNZ 0x004cd052
    if (g_IsSoftwareRenderer_5fdc74 == 0) return;            // 004ccf4b..52 (tag 0x4654: HW only)
    uint8_t *p = *ppCur;
    p[0] = 8; p[1] = 8;                                      // 004ccf58..0cf64
    *(uint16_t *)(p + 2) = 1;
    *ppCur = p + 4;                                          // 004ccf6e..73
    *(uint32_t *)(p + 0x04) = 4;                             // 004ccf75
    *(uint32_t *)(p + 0x08) = 1;                             // 004ccf7d (EAX = 1 from 004ccf5f)
    *ppCur = p + 0x0c;                                       // 004ccf80..85
}
RE_REPLACE_SIG(0x004ccf30, LoadUnit_EmitPreRenderStateInstructions, "loadunit", "8bc22d4746");

} // anonymous namespace (section 6 part 2)

// 0x004cd060 LoadUnit_EmitPostRenderStateInstructions: __fastcall(ECX = ppCur,
// EDX = nModelTypeTag), plain RET (272 B; 004cd060..0x004cd16e read IN FULL).
// Same tag dispatch as 0x004ccf30 (t = tag-0x4647: 0 -> A 004cd106; 6 -> B
// 004cd09a; 13 -> C gated on [0x005fdc74]; else nothing). A writes the
// terminator trio plus the g_Flag5fdc7c != 0 dword (SETNZ at 004cd144..4b).
namespace {

void __attribute__((fastcall)) LoadUnit_EmitPostRenderStateInstructions(uint8_t **ppCur, int32_t nModelTypeTag)
{
    uint32_t t = (uint32_t)nModelTypeTag - 0x4647u;          // 004cd063
    if (t == 0)                                              // 004cd068 JZ 004cd106 (tag 0x4647)
    {
        uint8_t *p = *ppCur;
        p[0] = 8; p[1] = 8;                                  // 004cd106..0113
        *(uint16_t *)(p + 2) = 3;
        *ppCur = p + 4;                                      // 004cd119..0120
        *(uint32_t *)(p + 0x04) = 4;                         // 004cd124
        *(uint32_t *)(p + 0x08) = 0;                         // 004cd12c (XOR EDX at 004cd122)
        *ppCur = p + 0x0c;                                   // 004cd12f..0134
        *(uint32_t *)(p + 0x0c) = 7;                         // 004cd136
        *(uint32_t *)(p + 0x10) = (g_Flag5fdc7c != 0) ? 1u : 0u; // 004cd13c..014b SETNZ
        *ppCur = p + 0x14;                                   // 004cd14e..0155
        *(uint32_t *)(p + 0x14) = 0xe;                       // 004cd157
        *(uint32_t *)(p + 0x18) = 1;                         // 004cd15d..015f
        *ppCur = p + 0x1c;                                   // 004cd166..016b
        return;                                              // 004cd16d POP ESI / RET
    }
    t -= 6;
    if (t == 0)                                              // 004cd071 JZ 004cd09a (tag 0x464D)
    {
        uint8_t *p = *ppCur;
        p[0] = 8; p[1] = 8;                                  // 004cd0a3..0aac (written before the gate JZ)
        if (g_IsSoftwareRenderer_5fdc74 != 0)                // 004cd09a..0a1, JZ taken at 004cd0b0
        {
            *(uint16_t *)(p + 2) = 1;                        // 004cd0b2
            *ppCur = p + 4;                                  // 004cd0b8..0bd
            *(uint32_t *)(p + 0x04) = 4;                     // 004cd0bf
            *(uint32_t *)(p + 0x08) = 0;                     // 004cd0c7
            *ppCur = p + 0x0c;                               // 004cd0ca..0cf
            return;
        }
        *(uint16_t *)(p + 2) = 2;                            // 004cd0d3
        *ppCur = p + 4;                                      // 004cd0d9..0de
        *(uint32_t *)(p + 0x04) = 0x1d;                      // 004cd0e0
        *(uint32_t *)(p + 0x08) = 0;                         // 004cd0e8
        *ppCur = p + 0x0c;                                   // 004cd0eb..0f0
        *(uint32_t *)(p + 0x0c) = 4;                         // 004cd0f2
        *(uint32_t *)(p + 0x10) = 0;                         // 004cd0fa
        *ppCur = p + 0x14;                                   // 004cd0fd..0102
        return;                                              // 004cd105 RET
    }
    t -= 7;
    if (t != 0) return;                                      // 004cd076 JNZ 0x004cd16d
    if (g_IsSoftwareRenderer_5fdc74 == 0) return;            // 004cd07c..085 (tag 0x4654)
    uint8_t *p = *ppCur;
    p[0] = 8; p[1] = 8;                                      // 004cd08b..098
    *(uint16_t *)(p + 2) = 1;                                // 004cd0b2 (shared with the HW path)
    *ppCur = p + 4;
    *(uint32_t *)(p + 0x04) = 4;
    *(uint32_t *)(p + 0x08) = 0;
    *ppCur = p + 0x0c;
}
RE_REPLACE_SIG(0x004cd060, LoadUnit_EmitPostRenderStateInstructions, "loadunit", "8bc2562d47");

// 0x004cdd60 LoadUnit_ReadModelAssetHierarchy: ECX = pFile (open model stream),
// EDX = szModelName, stack = nModelTypeTag, RET 4; returns the new CModelAsset
// (0x5a = the PUSH 0x5a at 004cdd69) appended to the global model asset CPtrList
// g_ModelAssetPtrList_5be078 (head 0x005be078, tail 0x005be07c, count
// 0x005be084; 0x0c-byte CPtrNode). ASM read IN FULL THIS session
// (004cdd60..004cdf63). Game-heap allocs via 0x00523420 (cdecl, PUSH/ADD ESP,4).
// 004cdd69..93: alloc 0x5a; init +0x00 NULL, +0x04 w=1, +0x06/+0x08 w=0,
// +0x0A dword 0x3f800000, +0x52/+0x56 NULL; NULL -> return 0 (004cdd9c..a7).
// 004cddaa..: vtable +0x20 Read(pFile, asset+0x04, 0xa, 1) then
// CVirtualFile_NotifyReadCallbacks(pFile, <Read result EAX>) (004cddba..be);
// String_Duplicate (004cddc3) -> asset+0x00; matWorldCopy asset+0x0E = 16
// dwords from g_matIdentity_558e48 (MOVSD at 004cdddf..e7); two allocs of
// (int16 w+0x06)*(int16 w+0x08)*4 bytes -> asset+0x4E paGroupCounts (004cdde9)
// and asset+0x52 ppGroups (004cde04), each zeroed (STOSD/STOSB pairs
// 004cde10..2e / 004cde30..4f). Group loop 004cde51..004cdf00: for
// i=0..w+0x06, j=0..w+0x08 (both MOVSX, JL): tag slot (the PUSH ECX at
// 004cdd60) zeroed 004cde77, Read(pFile, &tag, 2, 1) (004cde7f) + notify, and
// on tag == 0x424f ('OB') call 0x004cd670 fastcall(ECX = pFile, EDX =
// &paGroupCounts[i*w08 + j], stack = (asset+0x0E, nModelTypeTag), RET 8 -
// 004cde95..b1), store result at ppGroups[i*w08+j] (004cdec4) and set
// asset+0x56 = 1 when the group's +0x1C != 0 (004cded5..df, no NULL guard -
// like the original). Tail 004cdf00..5c: node = alloc 0x0c; on NULL skip and
// return the asset; else node = {asset,0,0}; count++ happens BEFORE the link
// (004cdf20..2d); node->prev = old tail; old tail ? tail->next = node &
// tail = node : head = tail = node. The cursor +0x08 is untouched. Return the
// asset on every path.
// RE_SELFTEST_SKIP: VFS stream reads + the 0x00523420 game heap (st_entities
// precedent); body read IN FULL against the asm.
void *__attribute__((fastcall)) LoadUnit_ReadModelAssetHierarchy(
        void *pFile, const char *szModelName, int32_t nModelTypeTag)
{
    typedef int32_t(__attribute__((thiscall)) *VfsReadFn)(void *self, void *buf,
                                                          int32_t elemSize, int32_t count);
    CModelAsset *a = (CModelAsset *)crt_operator_new(0x5a);
    if (a != NULL) {
        a->pName = NULL;                                // 004cdd79
        a->nLODCategory = 1;                            // 004cdd7b
        a->nDamageStates = 0;                           // 004cdd81
        a->nNumLODs = 0;                                // 004cdd85
        a->fAnimFrameDuration = 1.0f;                   // 004cdd89 MOV [EAX+0xa],0x3f800000
        a->ppGroups = NULL;                             // 004cdd90
        a->vertex_alpha_set_56 = 0;                     // 004cdd93
    } else {
        return NULL;                                    // 004cdd9a..a7
    }
    const VfsReadFn readFn = (VfsReadFn)((void **)(*(void **)pFile))[0x20 / 4]; // 004cddaa/b7
    int32_t nRead = readFn(pFile, (uint8_t *)a + 0x04, 0xa, 1); // 10-byte header (004cddb2..b7)
    RE_FUNC(void(__attribute__((fastcall)) *)(void *, int32_t), 0x004de290)(pFile, nRead); // 004cddba..be
    a->pName = String_Duplicate(szModelName);           // 004cddc3..ce
    memcpy(a->matWorldCopy, (const void *)&g_matIdentity_558e48, 0x40); // 004cddd7..e7 (ECX=0x10 MOVSD)
    size_t nBytes = (size_t)((int32_t)a->nDamageStates * (int32_t)a->nNumLODs) * 4u; // 004cddca..e4/4cdfa..e00
    a->paGroupCounts = (int32_t *)crt_operator_new(nBytes); // 004cdde9/4cddfd
    a->ppGroups = (SModelMeshGroup **)crt_operator_new(nBytes); // 004cde04/4cde0d
    memset(a->paGroupCounts, 0, nBytes);                // 004cde10..2e
    memset(a->ppGroups, 0, nBytes);                     // 004cde30..4f
    for (int32_t i = 0; i < (int32_t)a->nDamageStates; i++)        // 004cde51..57 (MOVSX/JLE)
    {
        for (int32_t j = 0; j < (int32_t)a->nNumLODs; j++)         // 004cde5f..63 (MOVSX/JLE)
        {
            int32_t tagSlot = 0;                        // 004cdd60 PUSH ECX slot; zeroed 004cde77
            int32_t n2 = readFn(pFile, &tagSlot, 2, 1); // 004cde69..7f (2-byte tag read)
            RE_FUNC(void(__attribute__((fastcall)) *)(void *, int32_t), 0x004de290)(pFile, n2); // 004cde82..86
            if (tagSlot == 0x424f)                      // 004cde8b CMP,0x424f 'OB'
            {
                const int32_t flat = i * (int32_t)a->nNumLODs + j; // 004cdea7/4cdeaa
                SModelMeshGroup *grp = (SModelMeshGroup *)RE_FUNC(
                    void *(__attribute__((fastcall)) *)(void *, int32_t *, void *, int32_t),
                    0x004cd670)(pFile, &a->paGroupCounts[flat], a->matWorldCopy,
                                nModelTypeTag);         // 004cdeaf..b1 (RET 8)
                a->ppGroups[flat] = grp;                // 004cdeb6..c4
                if (grp->unk_1c != 0)                   // 004cdec7..df (no NULL guard)
                    a->vertex_alpha_set_56 = 1;
            }
            // inner/outer loop tails: 004cdee6..ed (INC ESI/JL), 004cdef3..fa (INC EDI/JL)
        }
    }
    CPtrNode *node = (CPtrNode *)crt_operator_new(0x0c); // 004cdf00..02
    if (node != NULL)                                   // 004cdf0c JZ 004cdf1a
    {
        node->data = a;                                 // 004cdf10
        node->prev = NULL;                              // 004cdf12
        node->next = NULL;                              // 004cdf15
        CPtrList *lst = &g_ModelAssetPtrList_5be078;
        lst->count++;                                   // 004cdf20..2d (INC before the link)
        node->prev = lst->tail;                         // 004cdf33
        if (lst->tail != NULL)                          // 004cdf36..3e
        {
            lst->tail->next = node;                     // 004cdf40
            lst->tail = node;                           // 004cdf43
            return a;                                   // 004cdf48..4f
        }
        lst->head = node;                               // 004cdf52
        lst->tail = node;                               // 004cdf57
    }
    return a;                                           // 004cdf5c..63
}
RE_REPLACE_SIG(0x004cdd60, LoadUnit_ReadModelAssetHierarchy, "loadunit", "5153555657");
// RE_SELFTEST_SKIP(0x004cdd60): (M136ac s531, CALL sites grepped this
// session from strat_all.asm) asset-hierarchy parse over the live loadunit
// stream: stream reads through the file vtable CALL [EAX+0x20] at
// 0x004cddb7/0x004cde7f with VFS_NotifyRead CALL 0x004de290 at 0x004cddbe/
// 0x004cde86 (the Q77 archive-stream gap), Mem_Alloc CALL 0x00523420 at
// 0x004cdd6b/0x004cddea/0x004cde04/0x004cdf02, asset ctor CALL 0x004d3f50
// at 0x004cddc5, the mesh-group leg CALL 0x004cd670 (skipped below) at
// 0x004cdeb1 and cleanup free CALL 0x00523220 at 0x004cdff7.

} // anonymous namespace (section 6 part 4)

// ===========================================================================
// 0x004cd170 LoadUnit_ReadModelSubNodeAndMaterials (I122, 1274 B,
// 004cd170..0x004cd669 read IN FULL this session against decomp/strat_all.asm).
// __fastcall: ECX = self (SModelSubNode), EDX = pFile, six stack args, RET 0x18
// (004cd656 c21800). s0 = SModelMeshGroup array: when nGroup/nNode >= 0 the
// parent pointer is pGroups[nGroup].pSubNodes[nNode].matWorld (004cd1e6..f2:
// [s0+A*0x20+0xc] + B*0x98 + 4; 0x20 = sizeof(SModelMeshGroup), +0x0c
// pSubNodes, sub-node element 0x98, matWorld +0x04). s2 = uint8_t** stream
// cursor; s3 = pParentMatrix fallback when nGroup/nNode < 0 (004cd1f6 reads
// [ESP+0x84] = slot s3); s5 = keyframe COLOR TABLE (0x20-byte elements, packed
// RGBA dword at +0x10 patched at 004cd4c9). The ORIGINAL reuses stack slot s3
// (frame ESP+0x84) as scratch at 004cd344/0x4cd4e9 - nothing reads incoming
// s3 after 004cd1f6, so named locals are faithful here.
// SLOT DEPTH (session 163 lesson, asm.py says 381/400 "partial"): frame base
// E-0x74 (SUB ESP,0x64 then PUSH EBX/EBP/ESI/EDI). At 0x4cd308 the LEA runs
// with PUSH 0x1 in flight, so [ESP+0x18] = frame slot 0x14 = ONE 8-byte
// keyframe header ([+0]=base elem u32, [+4]=count i32 - 0x4cd4b3/0x4cd5a5 read
// slot 0x18). At 0x4cd602 [ESP+0x1a] with TWO pushes in flight (PUSH EDI /
// PUSH 0x2 at 0x4cd5b8/b9) = slot 0x12: the loop re-reads the NEXT tag into
// the same slot every iteration (0x4cd618 MOV AX,[ESP+0x12]) - not a stale
// read, no infinite loop.
// VFS: readFn = vtable+0x20 (pFile thiscall, buf, elemSize, count) + fastcall
// 0x004de290 notify (pattern = 0x004cdd60 above). 0x004d4480 = ReadNullTermString
// -> Mem_Alloc string (crt_free at 0x4cd34c). 0x004d43c0 CMaterialAsset_FindByName
// (name ECX, list g_pMaterialAssetList_5bdd78 EDX, macro line 947). Device
// 0x005fd48c COM convention = this on the stack, ECX = vtbl scratch
// (0x4cd29c MOV EDX,[EAX]; CALL [EDX+0x3c] = CreateMatrix, RET 8;
// [vtbl+0x40] = SetMatrix(dev,h,&identity), RET 0xc - 0x4cd2ae..b1).
// ============================================================================
namespace {

// 0x004cd4d5/0x4cd50b/0x4cd541/0x4cd572: FLD desc-float, FMUL g_fScale255_53d1f8,
// CALL 0x005283d0 (__ftol). Inline asm like CFogTableManager_LookupFogColorByDistSq
// (session 230 rule: no "t"/"u" float outputs across a call).
int32_t cd170_ftol255(const float *pSrc)
{
    int32_t r;
    uintptr_t ftol_addr = (uintptr_t)(void *)&crt_ftol;  // M124i bridge (was 0x005283d0)
    __asm__ volatile(
        "flds %1\n\t"                       // 0x4cd4d5 FLD dword [ESP+0x28]
        "fmuls %2\n\t"                      // 0x4cd4d9 FMUL [0x0053d1f8]
        "call *%3\n\t"                      // 0x4cd4f0 CALL 0x005283d0
        : "=a"(r)
        : "m"(*pSrc), "m"(g_fScale255_53d1f8), "r"(ftol_addr)
        : "edx", "ecx", "cc", "memory", "st", "st(1)", "st(2)", "st(3)", "st(4)",
          "st(5)", "st(6)", "st(7)"
    );
    return r;
}

// 0x004cd647 CALL 0x00425cb0 (cdecl printf-style logger) with 0x14 cleanup
// (0x4cd64c ADD ESP,0x14): "Data file may be corrupt.\nDetails: expected token
// %c%c, received %c,%c" (g_szDataCorruptToken_5669bc).
// Uses Stratosphere_FatalErrorBox defined at line 70.
// ReadNullTerminatedString: thiscall(pFile) -> Mem_Alloc char* (freed 0x4cd34c).
#define cd170_ReadName RE_FUNC(char *(__attribute__((fastcall)) *)(void *), 0x004d4480)

// The body. fastcall(self ECX, pFile EDX) + stack args per the header above.
void __attribute__((fastcall)) LoadUnit_ReadModelSubNodeAndMaterials(
        SModelSubNode *self, void *pFile, SModelMeshGroup *pGroups, uint32_t uArg01,
        uint8_t **ppStream, void *pParentMatrixFallback, uint32_t uArg04,
        void *pKeyframeColorTable)
{
    (void)uArg01; (void)uArg04;
    typedef int32_t(__attribute__((thiscall)) *VfsReadFn)(void *self, void *buf,
                                                          int32_t elemSize, int32_t count);
    const VfsReadFn readFn = (VfsReadFn)((void **)(*(void **)pFile))[0x20 / 4];
    int16_t nGroup = -1, nNode = -1;                    // 004cd176 OR EAX,-1; slot+0x1c/+0x20
    self->pD3DDevice = (void *)g_pD3DDevice_5fd48c;     // 004cd184..8b
    int32_t nB;                                         // Read's EAX (bytes) - always the
    nB = readFn(pFile, &nGroup, 2, 1);                  // notify EDX (MOV EDX,EAX after
    RE_FUNC(void(__attribute__((fastcall)) *)(void *, int32_t), 0x004de290)(pFile, nB); // every Read, e.g. 004cd1a2/1a4)
    nB = readFn(pFile, &nNode, 2, 1);                   // 004cd1ab..b9 (slot+0x20)
    RE_FUNC(void(__attribute__((fastcall)) *)(void *, int32_t), 0x004de290)(pFile, nB);
    if ((int16_t)nGroup >= 0 && (int16_t)nNode >= 0) {  // 004cd1c5..d5 (TEST AX/CX, JL)
        SModelSubNode *arr = pGroups[nGroup].pSubNodes; // 004cd1ea MOV [EDX+ECX+0xc]
        self->pParentMatrix = arr[nNode].matWorld;      // 004cd1ee LEA +B*0x98+0x4; 004cd1f2
    } else {
        self->pParentMatrix = (float *)pParentMatrixFallback; // 004cd1f6..fd [ESP+0x84]
    }
    // 004cd202..13: Read(self+0x48, 0x48, 1) = matLocal[16] + wFlags88..
    // nNumKeyframes (the 72 bytes end at +0x8f, so +0x8e is stream data here).
    nB = readFn(pFile, self->matLocal, 0x48, 1);        // 004cd202..0f
    RE_FUNC(void(__attribute__((fastcall)) *)(void *, int32_t), 0x004de290)(pFile, nB); // 004cd211..13
    if (self->nNumKeyframes != 0) {                     // 004cd218..22
        size_t n = (size_t)(int16_t)self->nNumKeyframes;// 004cd224 MOVSX
        void *kf = crt_operator_new(n * 0x88); // 004cd231..32
        self->pKeyframes = kf;                          // 004cd248
        nB = readFn(pFile, kf, (int32_t)(n * 0x88), 1); // 004cd24e..5d
        RE_FUNC(void(__attribute__((fastcall)) *)(void *, int32_t), 0x004de290)(pFile, nB); // 004cd25f..61
    }
    uint16_t tag = 0;                                   // slot+0x12
    nB = readFn(pFile, &tag, 2, 1);                     // 004cd266..77
    RE_FUNC(void(__attribute__((fastcall)) *)(void *, int32_t), 0x004de290)(pFile, nB); // 004cd279..7b
    if (tag == 0x4c4d) {                                // 'ML' 004cd28c..90
        void *dev = (void *)g_pD3DDevice_5fd48c;        // 004cd292
        void **vtbl = *(void ***)dev;                   // 004cd29c MOV EDX,[EAX]
        ((int32_t(__attribute__((stdcall)) *)(void *, uint32_t *))vtbl[0x3c / 4])
            (dev, &self->hD3DMatrix);                   // 004cd29e CreateMatrix(&self+0x44)
        vtbl = *(void ***)dev;                          // 004cd2a1 reload
        ((int32_t(__attribute__((stdcall)) *)(void *, uint32_t, const void *))vtbl[0x40 / 4])
            (dev, self->hD3DMatrix, &g_matIdentity_558e48); // 004cd2a6..b1 SetMatrix
        uint8_t *p = *ppStream;                         // 004cd2b4..2e2 emit (6,8,1){1,h}
        p[0] = 6; p[1] = 8; *(uint16_t *)(p + 2) = 1;
        *(uint32_t *)(p + 0x04) = 1;
        *(uint32_t *)(p + 0x08) = self->hD3DMatrix;
        *ppStream = p + 0x0c;
        // 004cd2e4 MOV AX,[ESP+0x12]: re-loads the same slot, value unchanged.
    }
    if (tag != 0x4c4d) goto tail_check;                 // 004cd2ed JNZ 0x004cd627
    for (;;) {                                          // LAB_004cd2fa loop head
        char *name = cd170_ReadName(pFile);             // 004cd2fc..01
        // PT2: the two 4-byte reads fill frame slots 0x14 and 0x18 = the vertex
        // START and COUNT of this material's range. 0x4cd308 LEA [ESP+0x18] runs
        // with PUSH 1 in flight (slot 0x14), but 0x4cd320 LEA [ESP+0x18] runs
        // BEFORE its PUSH 1 (0x4cd324) = slot 0x18. I122 read both into 0x14.
        uint32_t vtxStart = 0;                          // frame slot 0x14
        uint32_t vtxCount = 0;                          // frame slot 0x18
        nB = readFn(pFile, &vtxStart, 4, 1);            // 0x4cd306..18
        RE_FUNC(void(__attribute__((fastcall)) *)(void *, int32_t), 0x004de290)(pFile, nB);
        nB = readFn(pFile, &vtxCount, 4, 1);            // 0x4cd31d..32
        RE_FUNC(void(__attribute__((fastcall)) *)(void *, int32_t), 0x004de290)(pFile, nB);
        CMaterialAsset *mat = (CMaterialAsset *)        // 004cd337..44
            CMaterialAsset_FindByName(name, (CMaterialAsset *)(void *)g_pMaterialAssetList_5bdd78);
        crt_free(name);                                 // 004cd34b..58 CALL 0x00523220
        uint8_t *p = *ppStream;                         // 004cd351..8f emit (7,8,1){1,X}
        p[0] = 7; p[1] = 8; *(uint16_t *)(p + 2) = 1;
        *(uint32_t *)(p + 0x04) = 1;                    // 004cd37a MOV [EAX],EDI (EDI=1)
        *(uint32_t *)(p + 0x08) = (mat != NULL)         // 004cd387 [mat+0x08] / 004cd659 0
                ? *(const uint32_t *)((const uint8_t *)mat + 0x08) : 0u;
        *ppStream = p + 0x0c;
        if (mat != NULL) {                              // 004cd378 TEST/JZ -> 0x4cd659
            g_AlphaTexBlendActive_5be0f4 = 0;           // 004cd398
            if (g_IsSoftwareRenderer_5fdc74 != 0) {     // 004cd3a2 JZ -> final emit
                uint8_t desc[0x50];
                *(uint32_t *)desc = 0x50;               // 004cd3af
                void *tex = *(void **)((uint8_t *)mat + 0x0c); // 004cd3a8 [mat+0xc]
                void **tv = *(void ***)tex;             // 004cd3b8 MOV EDX,[ECX]
                ((int32_t(__attribute__((stdcall)) *)(void *, void *))tv[0x14 / 4])
                    (tex, desc);                        // 004cd3bb CALL [EDX+0x14]
                const float *df = (const float *)desc;  // 004cd3be..cd FLD desc+0x10, FCOMP
                if (!(df[4] < (float)g_fOne_53d1f4      // g_fOne_53d1f4, FNSTSW, TEST AH,0x40
                    || df[4] > (float)g_fOne_53d1f4))   // (C3), JNZ: skip when EQUAL or
                    goto emit_final;                    // UNORDERED; run only ordered !=
                g_AlphaTexBlendActive_5be0f4 = 1;       // 004cd3d7
                pGroups[0].unk_1c = 1;                  // 004cd3df MOV [ECX+0x1c],EDI:
                                                        // ECX = s0 BASE (no group index)
                if (g_SupportsAlphaFlatBlend_5fe210 != 0) { // 004cd3e7 CMP/JZ
                    p = *ppStream;                      // 004cd3ef..0x4cd46f
                    p[0] = 8; p[1] = 8; *(uint16_t *)(p + 2) = 5;
                    *(uint32_t *)(p + 0x04) = 0x1b; *(uint32_t *)(p + 0x08) = 1;
                    *(uint32_t *)(p + 0x0c) = 0x13; *(uint32_t *)(p + 0x10) = 5;
                    *(uint32_t *)(p + 0x14) = 0x14; *(uint32_t *)(p + 0x18) = 6;
                    *(uint32_t *)(p + 0x1c) = 0x15;
                    *(uint32_t *)(p + 0x20) = (uint32_t)g_ModulateBlendMode_5fe214;
                    *(uint32_t *)(p + 0x24) = 0x0e; *(uint32_t *)(p + 0x28) = 0;
                    *ppStream = p + 0x2c;               // 004cd4aa ADVANCE 8 past the pair
                } else {
                    p = *ppStream;                      // 004cd471..a7
                    p[0] = 8; p[1] = 8; *(uint16_t *)(p + 2) = 2;
                    *(uint32_t *)(p + 0x04) = 0x21; *(uint32_t *)(p + 0x08) = 1;
                    *(uint32_t *)(p + 0x0c) = 0x0e; *(uint32_t *)(p + 0x10) = 0;
                    *ppStream = p + 0x14;
                }
                // Vertex colour pack 004cd4b3..0x4cd5b1 over [vtxStart, vtxStart+vtxCount)
                // of the 0x20-byte vertex table s5 (colour dword at +0x10).
                for (int32_t i = 0; i < (int32_t)vtxCount; i++) { // 004cd4b3 JLE / 0x4cd5a5
                    uint32_t *pc = (uint32_t *)((uint8_t *)pKeyframeColorTable
                        + ((uint32_t)i + vtxStart) * 0x20 + 0x10); // 004cd4c9 [EAX+EBX+0x10]
                    *pc = 0;                            // 004cd4c9
                    *pc |= (uint32_t)cd170_ftol255(df + 1) << 16; // +0x28 (desc+4) << 0x10
                    *pc |= (uint32_t)cd170_ftol255(df + 2) << 8;  // +0x2c
                    *pc |= (uint32_t)cd170_ftol255(df + 3);       // +0x30
                    *pc |= (uint32_t)cd170_ftol255(df + 4) << 24; // +0x34 << 0x18
                }
            }
        }
    emit_final:                                         // LAB_004cd5b6: EDI = 1 on EVERY
        p = *ppStream;                                  // path here (0x4cd353 sets 1; the
        p[0] = 9; p[1] = 0x10;                          // 0x4cd4ac XOR EDI path ends at
        *(uint16_t *)(p + 2) = 1;                       // 0x4cd5b1 MOV EDI,1)
        *(uint32_t *)(p + 0x04) = 1;                    // 004cd5d1 MOV [EAX],EDI (dwFlags)
        // PT2: [ESP+0x1c]/[ESP+0x20] are read with PUSH EDI / PUSH 2 in flight
        // (0x4cd5b8/b9) = frame slots 0x14/0x18 = vtxStart/vtxCount (I122 used
        // nGroup/nNode, slots 0x1c/0x20 -> wrong PROCESSVERTICES ranges).
        *(uint16_t *)(p + 0x08) = (uint16_t)vtxStart;   // 004cd5d5..da wStart  (+0x08 of op)
        *(uint16_t *)(p + 0x0a) = (uint16_t)vtxStart;   // 004cd5e0..e5 wDest
        *(uint32_t *)(p + 0x0c) = vtxCount;             // 004cd5eb..ef dwCount
        *(uint32_t *)(p + 0x10) = 0;                    // 004cd5f6 dwReserved
        *ppStream = p + 0x14;                           // 004cd5fd..06 (p_new = q0+4, +0x10)
        nB = readFn(pFile, &tag, 2, 1);                 // 0x4cd602 LEA [ESP+0x1a] WITH TWO
        RE_FUNC(void(__attribute__((fastcall)) *)(void *, int32_t), 0x004de290)(pFile, nB); // pushes in flight (0x4cd5b8/b9)
                                                        // = tag slot 0x12; count = EDI = 1
        if (tag == 0x4c4d) continue;                    // 004cd618..21 JZ 0x004cd2fa
        break;                                          // fall to 0x004cd627
    }
tail_check:
    if (tag != 0x4445) {                                // 'ED' 004cd627..2b
        Stratosphere_FatalErrorBox(g_szDataCorruptToken_5669bc, // 004cd62d..4c: pushes ECX(=AX&0xff),
                     0x44, 0x45, (uint8_t)(tag >> 8),   // EDX(=AH) then 0x45,0x44,fmt -> C
                     (uint8_t)(tag & 0xff));            // order (0x44,0x45,AH,AL); ADD ESP,0x14
                     // A964r (asm-checked 483): 004cd634 AND ECX,0xff and 004cd632/3a
                     // XOR EDX,EDX;MOV DL,AH ZERO-extend both bytes, so a tag with the
                     // high bit set passes 0x80..0xff, not the sign-extended (char).
    }
    return;                                             // 004cd64f..56 epilogue RET 0x18
}
RE_REPLACE_SIG(0x004cd170, LoadUnit_ReadModelSubNodeAndMaterials, "loadunit", "83ec645355");
// RE_SELFTEST_SKIP(0x004cd170): (M136ac s531, CALL sites grepped this
// session from strat_all.asm) pure archive-stream parse: every arm reads
// through the loadunit file vtable CALL [EDX+0x20]/[EAX+0x20] at
// 0x004cd19f/0x004cd1b9/0x004cd20c/0x004cd25a/0x004cd274/0x004cd311/
// 0x004cd32b plus the stream-vtable legs CALL [EDX+0x3c] at 0x004cd29e,
// CALL [ECX+0x40] at 0x004cd2b1 and CALL [EDX+0x14] at 0x004cd3bb - the
// Q77 stream gap (same refusal as Modelmgr_CacheLoadMesh).
// RE_SELFTEST_SKIP: VFS stream + live device CreateMatrix/SetMatrix + the global
// material list (0x004cdd60 precedent); body read IN FULL against the asm.

} // anonymous namespace (section 6 part 5)

// ===========================================================================
// 0x004cd670 LoadUnit_ReadMeshGroupsAndBuildExecuteBuffers (I122, 1697 B,
// 004cd670..0x004cdd0f read IN FULL this session; every [ESP+disp] depth was
// recomputed with the pushes-in-flight rule and cross-checked with a linear
// walk (scratch/tmp.py)). fastcall(ECX = pFile, EDX = pOutCount) + stack
// (E+4)=pRootMatrix, (E+8)=nModelTypeTag, RET 0x8 (004cdd05 c20800) - exactly
// as the 0x004cdd60 call site assumed.
// Frame base E-0x8c (SUB ESP,0x7c + PUSH EBX/EBP/ESI/EDI). The compiler keeps
// ALL live values in frame slots and reloads them after every call; the named
// locals here map 1:1:
//   L+0x1c grpVec; L+0x10 cursor (+4/+8 walks); L+0x18 grpWalk (+0x20 per
//   GROUP, +0x08 per MATERIAL slot: patch chain at grpWalk+0x10, magic at
//   grpWalk+0x04 - 8-byte records INSIDE the group); L+0x14 tag word +
//   anim-channel word (zeroed 0x4cd977, re-read per material); L+0x20 outer
//   group index i; L+0x24 material index; L+0x28 pOutCount copy; L+0x30
//   exec-buffer handle out; L+0x34..0x47 group header {nVertices, nSubNodes,
//   vertex base elem, subnode base elem, nMaterials}; L+0x48..0x5f lock
//   {0x14,1,0,computed,0 -> Lock fills data base,0}; L+0x5c..0x8b AddDrawList
//   desc (0x30 = 12 dwords).
// Per group: header read; subs = Mem_Alloc(nSub*0x98+4) cookie vector (init:
// matWorld/matLocal identity via the HOOKED 0x004cdd20, hD3DMatrix/pKeyframes/
// pD3DDevice 0, nAnimChannel 0x10, nLocatorId 0); device CreateExecuteBuffer
// (vtbl+0x18, RET 0x10 with the PUSH EBX spill as 4th arg; NEG/SBB/NOT/AND at
// 0x4cd850..5a = handle only when hr == 0 -> grp magic 0x12345678); Lock
// (vtbl+0x10,(buf,&lock)) RET 8 - fail jumps straight to the 0x4cdcaa cleanup;
// memset(dataBase, 0, gi) (gi = group index - an original quirk, literal);
// Read vertices (nVtx*0x20 bytes) into the locked block; cursor = block +
// nVtx*0x20; 0x004ccf30(&cursor, tag); per sub-node call 0x004cd170
// (self=subs[k], file, s0=grpVec, s1=*pOutCount, s2=&cursor, s3=pRootMatrix,
// s4=tag, s5=block); then per material (hdr[3] of them): name 0x4d4480 +
// 0x4d43c0 + crt_free, Read(&channel word,2,1), (3,8,1) + hdr[4]*8 op bytes
// raw into the stream, and if the material's texture chain [mat+4]->frames
// ([[mat+4]+8]) has >1 frame and frames[0]+0x08 != 0: an SAnimTexPatchNode
// (channel, cursor-block offset, frames[0], chain) is PREPENDED at
// grpWalk+0x10, then (8,8,1){1}, grpWalk+0x04 = chain value, grpWalk += 8.
// Group tail: if g_AlphaTexBlendActive_5be0f4 != 0 emit the (8,8,5)/(8,8,2)
// pair block (values from the asm verbatim); 0x004cd060(&cursor, tag);
// (0xb,0,0) terminator; Unlock (vtbl+0x14,(buf)); AddDrawList (vtbl+0x18,
// (buf,&desc) with desc[2]=nVtx, desc[3]=nVtx*0x20, desc[4]=stream bytes).
// hdr[3] <= 0 ENDS the whole outer loop (0x4cd941 JLE 0x4cdd08).
// Failure/cleanup 0x4cdc6c/0x4cdcaa (read literally): subs vector destroyed
// via Ehvec_Dtor 0x004011a0(0x98, cookie count, dtor 0x004ad410) + crt_free
// (cookie base); grp+0x8/+0xc zeroed; patch chain: plain destroy 0x004ad3d0
// (Lock-fail path frees the node itself) or flag-1 deleting dtor 0x004cbc90;
// 0x004cc2f0 (ReleaseExecuteBuffer) then crt_free(GROUP ELEMENT ptr) - the
// original frees an interior pointer of grpVec here, mirrored, note in
// RE_NOTES. Return = [L+0x1c] grpVec (or 0 on the two pre-loop OOM exits).
// ============================================================================
namespace {

void *__attribute__((fastcall)) LoadUnit_ReadMeshGroupsAndBuildExecuteBuffers(
        void *pFile, uint32_t *pOutCount, void *pRootMatrix, int32_t nModelTypeTag)
{
    typedef int32_t(__attribute__((thiscall)) *VfsReadFn2)(void *self, void *buf,
                                                           int32_t elemSize, int32_t count);
    const VfsReadFn2 readFn = (VfsReadFn2)((void **)(*(void **)pFile))[0x20 / 4];
    int32_t nB;
    uint8_t *cursor = NULL;            // L+0x10
    uint8_t *grpWalk = NULL;           // L+0x18
    uint32_t chanWord = 0;             // L+0x14 (word-wide)
    int32_t gi = 0;                    // L+0x20 outer group index (0x4cd709=0,
                                       // 0x4cdc43..52 ++; also the memset COUNT at
                                       // 0x4cd880 - a byte count equal to the group
                                       // index, i.e. 0 in the first group: literal,
                                       // almost certainly an original quirk)
    int32_t mi = 0;                    // L+0x24
    int failMode = 0;                  // 0 = subs-alloc fail (0x4cdc6c),
                                       // 1 = Lock fail (0x4cdcaa)
    uint32_t handleOut = 0;            // L+0x30
    uint32_t hdr[5];                   // L+0x34
    uint32_t lock[6];                  // L+0x48
    uint32_t desc[12];                 // L+0x5c
    void *grpVec = NULL;               // L+0x1c
    SModelSubNode *nodes = NULL;       // L+0x2c (elements)
    uint8_t *dataBase = NULL;          // L+0x58 (lock[4], filled by Lock)
    int32_t nGroups;
    *pOutCount = 0;                    // 004cd67d
    nB = readFn(pFile, pOutCount, 2, 1);                    // 004cd680..92
    RE_FUNC(void(__attribute__((fastcall)) *)(void *, int32_t), 0x004de290)(pFile, nB);
    nGroups = (int32_t)*pOutCount;
    uint32_t *vec = (uint32_t *)crt_operator_new(
        (size_t)nGroups * 0x20 + 4);   // 004cd6a2 cookie vector
    if (vec != NULL) {                 // 004cd6ab
        vec[0] = (uint32_t)nGroups;    // 004cd6b5
        uint32_t *e = vec + 1;         // 004cd6b2 LEA EDX,[EAX+4]
        for (int32_t k = nGroups; k > 0; k--)   // 004cd6b7..d9
            for (int j = 0; j < 8; j++) e[(k - 1) * 8 + j] = 0; // 8 stores/element
        grpVec = e;                    // 004cd6dd
    }
    if (grpVec == NULL) {              // 004cd6e9 JZ fallthrough
        Stratosphere_FatalErrorBox(g_szOutOfMemAlloc_566a20);   // 004cd6ed PUSH fmt
        return NULL;                   // 004cd6fa..03 XOR EAX; RET 8
    }
    // review 1126 #27: NO early NULL return for nGroups <= 0. 004cd70d CMP ECX,EBX /
    // 004cd70f JLE 0x004cdcfe lands in the epilogue TAIL (POP EDI/ESI/EBP/EBX, RET 8),
    // skipping the normal exit's `MOV EAX,[ESP+0x1c]` at 0x004cdc5e - MSVC's tail-merge:
    // EAX is still grpVec (live from 004cd6db MOV EAX,EDX), so a 0-group file RETURNS
    // the allocated count-0 vector. The XOR EAX,EAX at 0x004cdcfc belongs to the
    // failure blocks that fall through it, not to this jump. The loop below runs
    // 0 iterations for nGroups <= 0 and falls through to `return grpVec` (0x004cdc5e).
    for (gi = 0; gi < nGroups; gi++) { // outer group loop (0x4cdc40..58)
        SModelMeshGroup *grp = (SModelMeshGroup *)((uint8_t *)grpVec + (size_t)gi * 0x20);
        grpWalk = (uint8_t *)grp;      // 004cd717
        nB = readFn(pFile, hdr, 0x14, 1);        // 004cd721..35 20-byte header
        RE_FUNC(void(__attribute__((fastcall)) *)(void *, int32_t), 0x004de290)(pFile, nB);
        grp->nNumSubNodes = (int32_t)hdr[1];     // 004cd73e ([ESP+0x38] d=0 -> hdr[1])
        void **sv = (void **)crt_operator_new( // 004cd754
            (size_t)hdr[1] * 0x98 + 4);
        if (sv != NULL) {                        // 004cd75f
            sv[0] = (void *)(uintptr_t)hdr[1];   // 004cd761 cookie
            nodes = (SModelSubNode *)(sv + 1);   // 004cd763
            for (int32_t s = 0; s < (int32_t)hdr[1]; s++) {    // 004cd76d..0x4cd7cd
                SModelSubNode *nd = &nodes[s];
                CMatrix4x4_SetIdentity((CMatrix4x4 *)&nd->matLocal[0]); // 004cd77c (EDI+0x44)
                CMatrix4x4_SetIdentity((CMatrix4x4 *)&nd->matWorld[0]); // 004cd783 (EDI+0)
                nd->hD3DMatrix = 0;              // 004cd78c (EDI+0x40)
                nd->pParentMatrix = NULL;        // 004cd78f ([EBP] walk)
                nd->nLocatorId = 0;              // 004cd799 (EDI+0x86 -> node+0x8a)
                nd->wFlags88 = 0;                // 004cd792 (EDI+0x84 -> node+0x88)
                nd->nAnimChannel = 0x10;         // 004cd7a6 word (EDI+0x88 -> node+0x8c;
                                                 // 0x10 = "no animation channel", cf
                                                 // EvaluateKeyframeAnimation's 0..0x10 range)
                nd->nNumKeyframes = 0;           // 004cd7af (EDI+0x8a -> node+0x8e)
                nd->pKeyframes = NULL;           // 004cd7b6 (EDI+0x8c -> node+0x90)
                nd->pD3DDevice = NULL;           // 004cd7a0 (EDI+0x90 -> node+0x94) (EDI+0x8c -> node+0x90)
            }
        } else {
            nodes = NULL;                        // 004cd7db XOR EAX
        }
        grp->pSubNodes = nodes;                  // 004cd7cf/df
        if (nodes == NULL) {                     // 004cd7e2 JZ 0x004cdc6c
            Stratosphere_FatalErrorBox(g_szOOMInLoadunit_566a04);   // 004cdc6c
            failMode = 0;
            goto fail_enter;                     // 0x4cdc6c: [grp+0xc] was just
        }                                        // stored (NULL) -> vector branch dead
        // ---- execute buffer (004cd7e8..0x004cd87a) ----
        lock[0] = 0; lock[1] = 0; lock[2] = 0; lock[3] = 0; lock[5] = 0; // 004cd7f2..0x4cd809
        uint32_t t2 = hdr[3] + 2 * (hdr[0] + hdr[2]);                    // 004cd7ea..0x4cd821
        t2 = hdr[4] + 2 * t2;   // 004cd800 ECX = [ESP+0x44] read BEFORE the PUSH EBX at
                                // 0x4cd808 = L+0x44 = hdr[4] (PT1: I122 used hdr[2] ->
                                // undersized buffer, stream overflowed the driver heap)
        lock[3] = 8u * t2 + 12u * (hdr[1] + 0xfu);                      // 004cd827..0x4cd839
        lock[4] = 0; lock[1] = 1; lock[0] = 0x14;                        // 004cd83c store /
                                                                        // 0x4cd811,0x4cd819
        handleOut = 0;
        {
            void *dev = (void *)g_pD3DDevice_5fd48c;                    // 004cd831
            void **dvt = *(void ***)dev;                                // 004cd840
            int32_t hr = ((int32_t(__attribute__((stdcall)) *)(void *, const uint32_t *,
                    uint32_t *, uint32_t))dvt[0x18 / 4])                // 004cd84d CALL
                (dev, lock, &handleOut, 0);                             //   [ECX+0x18] RET 0x10
            uint32_t h = (uint32_t)(uintptr_t)handleOut;                // 004cd852 [L+0x30]
            h = (hr == 0) ? h : 0u;   // 004cd850..5a NEG/SBB EAX,EAX/NOT/AND EAX,EDX
            if (h != 0) {             // 004cd85c..5e
                grp->pExecuteBuffer = (void *)(uintptr_t)h;             // 004cd860
                grp->uMagicGuard = 0x12345678u;                         // 004cd863
            }
        }
        {
            void *buf = grp->pExecuteBuffer;                            // 004cd86a
            void **bvt = *(void ***)buf;                                // 004cd873
            int32_t lockRc = ((int32_t(__attribute__((stdcall)) *)(void *, uint32_t *))
                    bvt[0x10 / 4])(buf, lock);                          // 004cd875 +0x10 RET 8
            if (lockRc != 0) {                        // 004cd87a JNZ 0x004cdcaa
                failMode = 1;                         // the Lock-fail variant (0x4cdcaa):
                goto fail_enter;                      // vector dtor + flag-1 chain dtor
            }
            dataBase = (uint8_t *)(uintptr_t)lock[4]; // 004cd884 [L+0x58] = lock[4]
            {                                         // 004cd880..96: count = the OUTER
                uint32_t *w = (uint32_t *)dataBase;   // GROUP INDEX gi (0 in group 0 -
                for (uint32_t q = (uint32_t)gi >> 2; q; q--) *w++ = 0;  // literal, likely
                uint8_t *pb = (uint8_t *)w;           // an original quirk: the intent was
                for (uint32_t b = (uint32_t)gi & 3; b; b--) *pb++ = 0;  // surely the
            }                                         // locked byte count)
            nB = readFn(pFile, dataBase, (int32_t)hdr[0] * 0x20, 1);    // 004cd898..a9
            RE_FUNC(void(__attribute__((fastcall)) *)(void *, int32_t), 0x004de290)(pFile, nB);
        }
        grp->nNumVertices = (int32_t)hdr[0];            // 004cd8b5..c0
        grp->uVertexOffset = 0;                         // 004cd8c0
        cursor = dataBase + (size_t)hdr[0] * 0x20;      // 004cd8c3..d7
        LoadUnit_EmitPreRenderStateInstructions(&cursor, nModelTypeTag); // 004cd8db..df
        for (int32_t s = 0; s < (int32_t)hdr[1]; s++) { // 004cd8e8..0x4cd931
            // CALL 0x004cd170: ECX = subs element s, EDX = pFile; stack s0 = grpVec,
            // s1 = *pOutCount, s2 = &cursor, s3 = pRootMatrix, s4 = tag, s5 = dataBase.
            LoadUnit_ReadModelSubNodeAndMaterials(
                &nodes[s], pFile, (SModelMeshGroup *)grpVec, (uint32_t)*pOutCount,
                &cursor, pRootMatrix, (uint32_t)nModelTypeTag, dataBase); // RET 0x18
        }
        // ---- materials (0x4cd937..0x4cdad0) ----
        // 0x4cd937..41: hdr[3] <= 0 -> JLE 0x004cdd08, which is MOV ECX,[L+0x10];
        // JMP 0x004cdad4 = the group tail below (PT1: I122 left the whole outer
        // loop here, so no group after a material-less one was ever loaded).
        for (mi = 0; mi < (int32_t)hdr[3]; mi++) {
            char *name = cd170_ReadName(pFile);     // 004cd949
            CMaterialAsset *mat = CMaterialAsset_FindByName(  // 004cd94e..58
                name, (CMaterialAsset *)(void *)g_pMaterialAssetList_5bdd78);
            crt_free(name);                         // 004cd95f..67
            chanWord = 0;                           // 004cd977 [L+0x14] pre-zero
            nB = readFn(pFile, &chanWord, 2, 1);    // 004cd96a..7b channel word
            RE_FUNC(void(__attribute__((fastcall)) *)(void *, int32_t), 0x004de290)(pFile, nB);
            uint32_t chain = 0;                     // EDI 004cd987..99
            if (mat != NULL) {
                void *tex = *(void **)((uint8_t *)mat + 0x04);
                if (tex != NULL) {
                    void *frames = *(void **)((uint8_t *)tex + 0x08);
                    if (frames != NULL)
                        chain = *(uint32_t *)((uint8_t *)frames + 0x08);
                }
            }
            *cursor = 8; cursor[1] = 8;             // 004cd99c..0x4cd9b4 (8,8,1)
            *(uint16_t *)(cursor + 2) = 1;
            cursor += 4;                            // 004cd9b8..c1
            if (chain != 0                          // 004cd9c5 JZ; 004cd9c7-cd:
                && *(const int32_t *)(*(const uint8_t *const *)((const uint8_t *)mat + 0x04)
                                      + 0x04) > 1) {
                // EDX = [mat+4] (tex), CMP [EDX+4],1 / JLE: frame count [tex+0x04] > 1
                SAnimTexPatchNode *nd = (SAnimTexPatchNode *)
                    crt_operator_new(0x10); // 004cd9cf
                if (nd != NULL) {                   // 004cd9db JZ 0x004cd9ee
                    *(uint32_t *)nd = 0x10;         // 004cd9dd [nd+0] (overwritten below)
                    nd->pTexAsset = NULL;           // 004cd9e3 [nd+8]
                    nd->uCmdOffset = 0;             // 004cd9e6 [nd+4]
                    nd->pNext = NULL;               // 004cd9e9 [nd+0xc]
                } else {                            // A964s (asm-checked 483): 004cd9ec
                    Strat_Fault(0x004cd9f4);        // JMP and 004cd9ee XOR EAX,EAX both
                }                                   // join LAB_004cd9f0, so the five
                    // stores and the list link below run for the FAILED node as well:
                    // 004cd9f4 MOV [EAX],ECX with EAX=0 faults on address 0 in the
                    // original. AGENTS.md: mirror such an original crash with
                    // Strat_Fault, never a write through a constant address.
                nd->nChannelIdx = (int32_t)chanWord;   // 004cd9f0/0x4cd9f4 [L+0x14]
                nd->pTexAsset = (void *)mat;    // 004cd9fe [nd+8] = EBP = mat
                nd->uCmdOffset = (uint32_t)(cursor - dataBase); // 004cd9f6..0x4cda07
                nd->pNext = (SAnimTexPatchNode *)       // 004cda0a..0d
                    *(void **)(grpWalk + 0x10);
                *(void **)(grpWalk + 0x10) = nd;        // 004cda10 (outside the gate)
            }
            // 004cda13..40 with PUSH 1 / PUSH 2 in flight, so [ESP+0x18] = L+0x10
            // (cursor) and [ESP+0x1c]/[ESP+0x20] = L+0x14 (chanWord). PT1: I122
            // read them as grpWalk / an unused slot (handle stored into the group
            // record, grpWalk advanced, Unlock through garbage -> crash).
            *(uint32_t *)cursor = 1;                // 004cda1b state 1 (TEXTUREHANDLE)
            *(uint32_t *)(cursor + 4) = chain;      // 004cda21..29 value = texture handle
            cursor += 8;                            // 004cda2c..35
            chanWord = 0;                           // 004cda3c pre-zero (word read)
            nB = readFn(pFile, &chanWord, 2, 1);    // 004cda25..40 count word
            RE_FUNC(void(__attribute__((fastcall)) *)(void *, int32_t), 0x004de290)(pFile, nB);
            *cursor = 3; cursor[1] = 8;             // 004cda4c..66 (3,8,chanWord)
            *(uint16_t *)(cursor + 2) = (uint16_t)chanWord;
            nB = readFn(pFile, cursor + 4, (int32_t)chanWord * 8, 1); // 004cda6a..89
            RE_FUNC(void(__attribute__((fastcall)) *)(void *, int32_t), 0x004de290)(pFile, nB);
            cursor += 4;                            // 004cda77..82 slot = old + 4
            for (uint32_t k = 0; k < (uint32_t)chanWord; k++)  // 004cda8e..aa
                *(uint16_t *)(cursor + 6 + k * 8) = 0x700;     // word [slot+6+k*8]
            cursor += (size_t)chanWord * 8;         // 004cdab0..c0
        }
        // ---- group tail (0x4cdad0..0x4cdc3d) ----
        // EBP = [L+0x18] = grpWalk = grp (0x4cdad0; nothing in the material loop
        // advances it), so *grpWalk at 0x4cdbf5 / 0x4cdc26 is grp->pExecuteBuffer.
        if (g_AlphaTexBlendActive_5be0f4 != 0) {    // 004cdad4 JZ 0x4cdbc4
            *cursor = 8; cursor[1] = 8;             // 004cdae5..ee header (written
                                                    // BEFORE the 5fe210 branch)
            if ((int32_t)g_SupportsAlphaFlatBlend_5fe210 != 0) { // 004cdae0/0x4cdaec
                *(uint16_t *)(cursor + 2) = 5;      // 004cdafc
                *(uint32_t *)(cursor + 0x04) = 0x1b;// 004cdafc..0x4cdb83: pairs
                *(uint32_t *)(cursor + 0x08) = 0;
                *(uint32_t *)(cursor + 0x0c) = 0x15;
                *(uint32_t *)(cursor + 0x10) = 1;
                *(uint32_t *)(cursor + 0x14) = 0x13;
                *(uint32_t *)(cursor + 0x18) = 2;
                *(uint32_t *)(cursor + 0x1c) = 0x14;
                *(uint32_t *)(cursor + 0x20) = 1;
                *(uint32_t *)(cursor + 0x24) = 0x0e;
                *(uint32_t *)(cursor + 0x28) = 1;
                cursor += 0x2c;                     // 4+8+8+8+8 then +8 (0x4cdbbf)
            } else {
                *(uint16_t *)(cursor + 2) = 2;      // 004cdb85..bb
                *(uint32_t *)(cursor + 0x04) = 0x21;
                *(uint32_t *)(cursor + 0x08) = 0;
                *(uint32_t *)(cursor + 0x0c) = 0x0e;
                *(uint32_t *)(cursor + 0x10) = 1;
                cursor += 0x14;                     // 4 then +8 (0x4cdbbf)
            }
        }
        LoadUnit_EmitPostRenderStateInstructions(&cursor, nModelTypeTag); // 0x4cdbeb
        {
            uint8_t *q = *(&cursor);                // ECX held the live cursor since
            *q = 0xb; q[1] = 0;                     // 0x4cdbd4..e6 (BL = EBX = 0)
            *(uint16_t *)(q + 2) = 0;               // 0x4cdbea
            cursor = q + 4;                         // 0x4cdbec..f1
            void *buf = *(void **)grpWalk;          // 0x4cdbf5 [EBP] (see NOTE)
            void **bvt = *(void ***)buf;            // 0x4cdbf9
            ((void(__attribute__((stdcall)) *)(void *))bvt[0x14 / 4])(buf); // Unlock
            memset(desc, 0, sizeof desc);           // 0x4cdc05..09 STOSD 12 dwords
            desc[2] = hdr[0];                       // 0x4cdc0b..1b
            desc[3] = hdr[0] * 0x20;                // 0x4cdc1c..20
            desc[4] = (uint32_t)(cursor - dataBase) - hdr[0] * 0x20; // 0x4cdc1e..29
            desc[0] = 0x30;                         // 0x4cdc31 dwSize (PT2: was missing ->
                                                    // SetExecuteData failed, every unit mesh
                                                    // had no instructions, collider crash)
            buf = *(void **)grpWalk;                // 0x4cdc26 reload
            bvt = *(void ***)buf;                   // 0x4cdc39
            ((int32_t(__attribute__((stdcall)) *)(void *, uint32_t *))bvt[0x18 / 4])
                (buf, desc);                        // 0x4cdc3d CALL +0x18 (buf,&desc)
                                                    // RET 8 = AddDrawList
        }
        grpWalk = (uint8_t *)grp + 0x20;            // 0x4cdc40/4c [L+0x18] = EBP+0x20
    }                                               // 0x4cdc43..58: ++i vs *pOutCount

    return grpVec;                                  // 0x4cdc5e..69 MOV EAX,[L+0x1c]
fail_enter:                                         // 0x4cdc6c / 0x4cdcaa (EBP = grp)
    {
        SModelMeshGroup *g = (SModelMeshGroup *)grpWalk;  // EBP slot = grp on entry
        if (g != NULL) {                            // 0x4cdc79 / 0x4cdcaa JZ -> 0x4cdcfc
            if (failMode == 1) {                    // 0x4cdcae..d2 (Lock fail):
                void **sv2 = (void **)g->pSubNodes; // subs vector still linked
                if (sv2 != NULL) {
                    int32_t n = ((int32_t *)sv2)[-1];          // MOV ECX,[EAX-4]
                    Ehvec_Dtor(sv2, 0x98, n, SModelSubNode_Destroy); // 4 args, RET 0x10
                    crt_free((int32_t *)sv2 - 1);              // 0x4cdccd..d2
                }
            }
            // 0x4cdc8b / 0x4cdcd5 (shared shape):
            void *chain = (void *)g->pPatches;      // [grp+0x10]
            g->pSubNodes = NULL;                    // 0x4cdc8e/0x4cdcd8
            g->nNumSubNodes = 0;                    // 0x4cdc93/0x4cdcde
            if (chain != NULL) {
                if (failMode == 0) {                // 0x4cdc98..a5 (subs-alloc fail):
                    RE_FUNC(void(__attribute__((thiscall)) *)(void *),
                            0x004ad3d0)(chain);     // plain node dtor, then:
                    crt_free(chain);                // 0x4cdca0 CALL 0x00523220
                } else {                            // 0x4cdce2..e4 (Lock fail):
                    RE_FUNC(void(__attribute__((thiscall)) *)(void *, uint32_t),
                            0x004cbc90)(chain, 1);  // PUSH 1 flag (deleting dtor)
                }
            }
            g->pPatches = NULL;                     // 0x4cdceb
            SModelMeshGroup_ReleaseExecuteBuffer(g); // 0x4cdcee CALL 0x004cc2f0
            crt_free(g);                            // 0x4cdcf3: the ORIGINAL frees the
                                                    // ELEMENT pointer inside grpVec
        }
    }
    return NULL;                                    // 0x4cdcfc XOR EAX; epilogue
}
RE_REPLACE_SIG(0x004cd670, LoadUnit_ReadMeshGroupsAndBuildExecuteBuffers, "loadunit", "83ec7c5355");
// RE_SELFTEST_SKIP(0x004cd670): (M136ac s531, CALL sites grepped this
// session from strat_all.asm) mixed archive + live-D3D builder: stream
// reads CALL [EAX+0x20] at 0x004cd68b / CALL [EDX+0x20] at 0x004cd72e/
// 0x004cd97b/0x004cda40/0x004cda82 with VFS_NotifyRead CALL 0x004de290 at
// 0x004cd692/0x004cd735/0x004cd8b0/0x004cd982, execute-buffer COM legs
// CALL [ECX+0x18] at 0x004cd84d / CALL [ECX+0x10] at 0x004cd875, render-
// state emitter CALL 0x004ccf30 at 0x004cd8df, subnode recursion CALL
// 0x004cd170 at 0x004cd921, Mem_Alloc CALL 0x00523420 at 0x004cd6a3/
// 0x004cd755/0x004cd9d1 and the Stratosphere error box CALL 0x00425cb0 at
// 0x004cd6f2 on the parse-fail arms.
// RE_SELFTEST_SKIP: live VFS + device execute buffer + heap teardown
// (0x004cdd60 precedent); body read IN FULL against the asm.

} // anonymous namespace (section 6 part 6)

// ===========================================================================
// section 6 part 7 - 0x004cc540 LoadUnit_LoadOrCompileUnitModel (I122 last
// chunk, session 165). 2530 B, fastcall(ECX = path string, EDX = slot index)
// + 5 stack args, RET 0x14 (d3dapp.cpp:2682 calling-convention note - keep
// exactly: ECX/EDX + 5 stack; "thiscall" broke mission loads, W11-era fix).
// Original source file: C:\strat\strat\esource\Loadunit.cpp (functions.tsv).
//
// What it does (all verified against decomp/strat_all.asm 004cc540..004ccf21
// THIS session; ESP slots from the scratch/cc540_asm.txt resolver run - one
// unambiguous esp per address, 0 conflicts):
//   * dedupe: table[slot] already set -> return; splitpath(path) twice and
//     stricmp the filename part against every loaded model's name; on match
//     copy the found CModelAsset* into table[slot] and return.
//   * probe "<dir><name>_<ext>.unt" (g_574b48 = "use compiled .unt" switch);
//     build "<dir><name>_<ext>.geo", File_ResolveAssetPath over the units dir
//     list 0x00566d40 + g_ExtListBuf_5d49b8, open it "rb" (ESI = model file).
//   * if the .geo is missing, or g_574b48 is set and the .unt probe said
//     "compile needed", ALSO open the resolved .geo path "wb" (stream slot
//     P+0x28) and write the token stream through it (compile-on-load).
//   * per nModelTypeTag: 'FG' clears the 3-column material globals
//     (g_CurMat*0..2 at 0x005be0c8..0x005be0f0) and forces the alpha write
//     flag = 1; 'FM'/'FT'/else take (g_574b6c / g_574b68 / g_FilteringEnabled
//     0x00574b70) == 0 as the flag (P+0x14).
//   * then the chunk loop: tokens 'ML' (0x4c4d) and 'UC'/'CU' (0x5543) read
//     2-byte tokens, material loads (0x004c8c20) and the 'UC' branch calls
//     LoadUnit_ReadModelAssetHierarchy 0x004cdd60; the found model pointer is
//     stored through the frame slot P+0x14 (see part-4 caller notes); tail
//     calls LoadUnit_SortTopThreeTerrainMaterialsByWidth +
//     GroundTileMap_SetTextureAndBlendTables for 'FG'.
// Frame slots below are original-ESP-relative at P = ESP after PUSH EBX/EBP/
// ESI/EDI (P = entry-ESP - 0x35c), exactly the scratch-resolver slots
// (P+X == [E-0x35c+X] in the dump).
// ===========================================================================

namespace {

#define FR(p)  (fr + (p))                                  // char-buffer address at P+X
#define FD(p)  (*reinterpret_cast<uint32_t *>(fr + (p)))   // dword slot at P+X
#define FB(p)  fr[(p)]                                     // byte slot at P+X

#ifndef CRT_stricmp
#define CRT_stricmp crt_stricmp  // M124i bridge (was RE_FUNC at 0x0052a470) // dialogs.cpp:746
#endif
#ifndef CRT_sprintf
#define CRT_sprintf crt_sprintf  // M124i bridge (was RE_FUNC at 0x00528320) // dialogs.cpp:806
#endif
#ifndef CRT_splitpath
#define CRT_splitpath crt_splitpath  // M124i bridge (was RE_FUNC at 0x00528f70) // explore_render.cpp:504
#endif
#ifndef CRT_makepath
#define CRT_makepath crt_makepath  // M124i bridge (was RE_FUNC at 0x005290f0) // explore_render.cpp:505
#endif
#ifndef VFS_Open
#define VFS_Open RE_FUNC(void *(__attribute__((thiscall)) *)(void *, const char *, const char *, const char *, int32_t), 0x004dbcf0) // H1: was VFS_Open; net_opcodes.cpp:590, RET 0x10
#endif
#ifndef VFS_CloseFile
#define VFS_CloseFile RE_FUNC(void (__attribute__((thiscall)) *)(void *, void **), 0x004dbd80) // net_opcodes.cpp:591, RET 4
#endif
#ifndef VFS_NotifyRead
#define VFS_NotifyRead RE_FUNC(void (__attribute__((fastcall)) *)(void *stream, int32_t n), 0x004de290) // mpsetup.cpp:2686
#endif
#ifndef UnitFile_LoadMaterial
#define UnitFile_LoadMaterial RE_FUNC(int32_t (__attribute__((fastcall)) *)(void *stream, void *pOutSlot, uint32_t nSize, uint32_t bIsFM, uint32_t uClearRGB), 0x004c8c20) // RET 0xc: 3 stack args (004cca0b..63: size, tag==FM, [0x5e23c8])
#endif
#ifndef Mem_Alloc
#define Mem_Alloc crt_operator_new  // M124i bridge (was RE_FUNC at 0x00523420) // PUSH size; CALL; ADD ESP,4 (004ccb6f/0x4ccd2f)
#endif
#ifndef GroundTileMap_SetTextureAndBlendTables
#define GroundTileMap_SetTextureAndBlendTables RE_FUNC(void (__attribute__((stdcall)) *)(int32_t, int32_t, const uint32_t *, const uint32_t *), 0x0045fbd0) // RET 0x10 (terrain.cpp:518)
#endif


void __attribute__((fastcall)) LoadUnit_LoadOrCompileUnitModel(
        const char *szPath, int32_t nSlot, CModelAsset **pTable, int32_t nScan,
        uint32_t uArg3, int32_t nModelTypeTag, uint32_t uArg5)
{
    // uArg3 ([E+C]) is stored as CModelAsset.nLODCategory at 004cccf3/0x4ccd02
    // (MOV CX,[E+C]; MOV WORD [EAX+4],CX); uArg5 ([E+14]) is the 'FM' quality
    // selector read every loop iteration at 004cc928 (CMP ECX,1/2/3).
    alignas(8) uint8_t fr[0x364];        // FD(p) casts to uint32_t* - base must be aligned
    memset(fr, 0, sizeof fr);             // the ORIGINAL reads [P+0x28] and [P+0x14]
                                          // before writing them on the rb-direct path
                                          // (004cc739 / loop tail) - keep them pinned
                                          // to a fixed 0 (repo rule, FABLE note)

    typedef int32_t(__attribute__((thiscall)) *VfsRead7C_t)(void *self, void *buf,
                                                            int32_t size, int32_t count);
    typedef int32_t(__attribute__((thiscall)) *VfsWrite7C_t)(void *self, const void *buf,
                                                             int32_t size, int32_t count);

    // --- prologue guards (004cc54a..578) -> JZ/JNZ 0x004ccf0c = plain epilogue ---
    if (szPath == NULL)                   // 004cc54a TEST ECX,ECX / JZ
        return;
    if (szPath[0] == '\0')                // 004cc55a..565 strlen()==0 (SCASB/NOT/DEC) / JZ
        return;
    if (pTable[nSlot] != NULL)            // 004cc56c MOV EBP,[E+4]; 573 CMP [EBP+EDX*4],0 / JNZ
        return;

    // 004cc57e..5a2: _splitpath(szPath, drive=P+0xbc, dir=P+0xfc, fname=P+0x7c, ext=P+0x34)
    CRT_splitpath(szPath, (char *)FR(0xbc), (char *)FR(0xfc), (char *)FR(0x7c), (char *)FR(0x34));
    // 004cc5a5..5d9: _splitpath(fname(P+0x7c), drive=P+0x25c, dir=P+0x25c,
    //   fname=P+0x17c, ext=P+0x25c) - same buffer for 3 outputs (original passes
    //   the LEA of the SAME slot three times); compare key = name without ext at P+0x17c.
    CRT_splitpath((char *)FR(0x7c), (char *)FR(0x25c), (char *)FR(0x25c),
                  (char *)FR(0x17c), (char *)FR(0x25c));

    // 004cc5dc..617 + 004ccf19: scan table[0..nScan) for an already-loaded model
    // whose stored name equals the file name; copy the POINTER into table[slot].
    CModelAsset *pFound = NULL;
    for (int32_t i = 0; i < nScan; ++i) {              // EBX=nScan=[E+8] (004cc5d2)
        if (pTable[i] != NULL                          // 004cc5e4..e8
            && CRT_stricmp((const char *)pTable[i]->pName, (const char *)FR(0x17c)) == 0) {
            pFound = pTable[i];                        // 004ccf19 MOV ESI,[EBP+ESI*4]
            break;                                     // 004cc5ff JZ 0x4ccf19
        }
    }
    if (pFound != NULL) {                              // 004cc60f TEST ESI / JZ 628
        pTable[nSlot] = pFound;                        // 004cc613..17 MOV [EBP+EAX*4],ESI
        return;                                        // 004cc61b..25 epilogue RET 0x14
    }

    // 004cc628..693: .unt existence probe (BL).
    int32_t bUntExists;                                // BL
    if (g_574b48 == 0) {                               // 004cc628 MOV EAX,[0x574b48]; JZ 693
        bUntExists = 1;                                // 004cc693 MOV BL,1 (no probe -> "exists")
    } else {
        CRT_sprintf((char *)FR(0x3c), kFmtUntName_5669b0,         // 004cc631..650 "%s%s%s.unt"
                    (const char *)FR(0xbc), (const char *)FR(0xfc), (const char *)FR(0x7c));
        void *pProbe = VFS_Open(g_pFileManager_5eaec0, (const char *)FR(0x3c),
                                    (const char *)g_StrModeRb_5414a4, kSrcLoadunitCpp_56698c, 0x11c); // 004cc65e..672
        if (pProbe == NULL) {                          // 004cc677..679
            bUntExists = 0;                            // 004cc67b XOR BL,BL
        } else {
            FD(0x14) = (uint32_t)(uintptr_t)pProbe;     // 004cc685 MOV [E-348],EAX
            VFS_CloseFile(g_pFileManager_5eaec0, (void **)&FD(0x14)); // 004cc689..68e
            bUntExists = 1;                            // 004cc693 MOV BL,1
        }
    }

    // 004cc695..6fc: "<drive><dir><fname>.geo" -> resolve -> open rb (ESI = model file).
    CRT_sprintf((char *)FR(0x21c), kFmtGeoName_566980,            // 004cc695..6b7
                (const char *)FR(0xbc), (const char *)FR(0xfc), (const char *)FR(0x7c));
    File_ResolveAssetPath((char *)FR(0x3c), (const char *)FR(0x21c),
                          kUnitsDirList_566d40, g_ExtListBuf_5d49b8); // 004cc6bf..6d4 (out=P+0x3c)
    void *pGeoFile = VFS_Open(g_pFileManager_5eaec0, (const char *)FR(0x3c),
                                  (const char *)g_StrModeRb_5414a4, kSrcLoadunitCpp_56698c, 0x12b); // 004cc6df..6f3
    FD(0x1c) = 0;                                      // mirror ESI slot for the shared
                                                       // close tail (004ccef8 [P+0x1c])
    if (pGeoFile == NULL || (g_574b48 != 0 && bUntExists != 0)) {
        // 004cc745..820: .geo missing OR (compile-mode AND .unt probe OK... see note):
        // second resolve attempt, then open "wb" = COMPILE this .geo into the
        // Loadunit.cpp-relative .unt output.
        void *pOutStream;                              // EBP
        FD(0x24) = (uint32_t)(uintptr_t)szPath;         // (name spill, read at 004cc745?
                                                       //  no - 004cc745 reads EDX=[P+0x24]
                                                       //  only as File_ResolveAssetPath EDX
                                                       //  input? NO: 004cc745 MOV EDX,[E-338]
                                                       //  IS the spill reload - keep the slot.)
        File_ResolveAssetPath((char *)FR(0x3c), szPath, // 004cc745..75c (EDX=[P+0x24]=name,
                              kUnitsDirList_566d40, g_ExtListBuf_5d49b8); // ECX=P+0x3c; byte P+0x1b=0
        FB(0x1b) = 0;                                  // 004cc757 MOV byte [E-341],0
        pGeoFile = VFS_Open(g_pFileManager_5eaec0, (const char *)FR(0x3c),
                                (const char *)g_StrModeRb_5414a4, kSrcLoadunitCpp_56698c, 0x136); // 004cc767..77b
        if (pGeoFile == NULL) {                        // 004cc780..784 JNZ 7a5
            Stratosphere_FatalErrorBox(kStrUnableOpenModel_566968, (const char *)FR(0x3c)); // 004cc786..790
            return;                                    // 004cc798..7a2 epilogue RET 0x14
        }
        // 004cc7a5..7c9: splitpath(P+0x3c resolved, ..., out P+0xbc/0xfc/0x7c/0x34) again
        CRT_splitpath((const char *)FR(0x3c), (char *)FR(0xbc), (char *)FR(0xfc),
                      (char *)FR(0x7c), (char *)FR(0x34));
        // 004cc7cc..7f3: _makepath(P+0x13c, P+0xbc, P+0xfc, P+0x7c, 0x00566960)
        CRT_makepath((char *)FR(0x13c), (const char *)FR(0xbc), (const char *)FR(0xfc),
                     (const char *)FR(0x7c), kStrExtGeo_566960);
        // 004cc7f6..813: open the makepath output "wb" -> compiled-unit output stream
        pOutStream = VFS_Open(g_pFileManager_5eaec0, (const char *)FR(0x13c),
                                  (const char *)g_StrModeWb_5414cc, kSrcLoadunitCpp_56698c, 0x13f);
        FD(0x28) = (uint32_t)(uintptr_t)pOutStream;     // 004cc81c MOV [E-334],EBP
        FB(0x13) = (pOutStream != NULL) ? 1 : 0;        // 004cc820 SETNZ byte [E-349]
    } else {
        // 004cc70b..739: rb direct: splitpath(P+0x3c resolved -> P+0xbc/0xfc/0x7c/0x34),
        // flag bytes [P+0x13]=0 (no wb stream), [P+0x1b]=1; EBP = [P+0x28] UNWRITTEN
        // (original quirk - pinned 0 by the memset above).
        CRT_splitpath((const char *)FR(0x3c), (char *)FR(0xbc), (char *)FR(0xfc),
                      (char *)FR(0x7c), (char *)FR(0x34));
        FB(0x13) = 0;                                  // 004cc72a
        FB(0x1b) = 1;                                  // 004cc72f
                                                       // 004cc739 MOV EBP,[E-334]: the
                                                       // original reads that slot UNWRITTEN;
                                                       // in C EBP-out-stream is pinned to 0
                                                       // by the frame memset above.
    }

    // ---- 004cc825 head: alpha-write flag from the model-type tag ----
    uint32_t uTag = (uint32_t)nModelTypeTag;
    if (uTag == 0x4647u) {                             // 'FG' (004cc82e/833)
        FD(0x14) = 1;                                  // 004cc878
        g_CurMatTex0_5be0c8 = NULL;                    // 004cc880..8a8: clear the three
        g_CurMatTex1_5be0cc = NULL;                    //   material columns
        g_CurMatTex2_5be0d0 = NULL;
        g_CurMatHandle0_5be0d8 = NULL;
        g_CurMatHandle1_5be0dc = NULL;
        g_CurMatHandle2_5be0e0 = NULL;
        g_CurMatFlag0_5be0e8 = NULL;
        g_CurMatFlag1_5be0ec = NULL;
        g_CurMatFlag2_5be0f0 = NULL;
    } else if ((uTag - 0x4647u) == 6u) {               // 'FM' 0x464d (004cc835/838)
        FD(0x14) = (g_574b6c == 0) ? 1u : 0u;          // 004cc864..870
    } else if ((uTag - 0x464Du) == 7u) {               // 'FT' 0x4654 (004cc83a/83d)
        FD(0x14) = (g_574b68 == 0) ? 1u : 0u;          // 004cc851..85e
    } else {                                           // any other tag
        FD(0x14) = (g_FilteringEnabled == 0) ? 1u : 0u; // 004cc83f..84b
    }

    LoadUnit_EnsureDefaultWhiteMaterial();             // 004cc8ad CALL 0x004cbfb0

    // 004cc8b2..8d0: first token = Read(pGeoFile, &P+0x20, 2, 1); notify; !=1 -> 0
    {
        VfsRead7C_t pfnRead = (VfsRead7C_t)((void ***)pGeoFile)[0][0x20 / 4]; // 004cc8ba/c7
        int32_t n = pfnRead(pGeoFile, FR(0x20), 2, 1);
        VFS_NotifyRead(pGeoFile, n);                   // 004cc8cc..d0 CALL 0x004de290
        if (n != 1)                                    // 004cc8d5..d8
            FD(0x20) = 0;                              // 004cc8da..dc
    }

    // 004cc8e6..913: when a "wb" (compile) stream exists, echo the token into it.
    if (FB(0x13) != 0) {
        void *pOut = (void *)(uintptr_t)FD(0x28);
        VfsWrite7C_t pfnWrite = (VfsWrite7C_t)((void ***)pOut)[0][0x2c / 4]; // 004cc8ee..fc
        int32_t n = pfnWrite(pOut, FR(0x20), 2, 1);
        // VFS_NotifyWrite 0x004de2c0 (ECX=pOut, EDX=n)  004cc901..905
        RE_FUNC(void (__attribute__((fastcall)) *)(void *, int32_t), 0x004de2c0)(pOut, n);
        if (n != 1) {                                  // 004cc90a..90d JNZ 0x4cced6
            Stratosphere_FatalErrorBox(kStrErrWriteToModel_566884, (const char *)FR(0x13c));
            return;                                    // 004ccee8..7a2 epilogue
        }
    }
    uint32_t uToken = FD(0x20);                        // EAX at 004cc913
    if (uToken == 0)                                   // 004cc917/919 JZ 0x4ccef8
        goto close_ret;                                //   token 0 -> close geo & return

    // ---- chunk loop (004cc921..004cccae) ----
    // Tokens read 2 bytes at a time from the .geo stream: 'ML' = 0x4c4d
    // (material chunk, size by tag/quality), 'CU' = 0x5543 (model hierarchy ->
    // 0x004cdd60; ALWAYS closes and returns), anything else = fatal log +
    // close-return. Echo every token into the "wb" compile stream when byte
    // [P+0x13] marks it open.
    typedef int32_t(__attribute__((thiscall)) *VfsTell_t)(void *self);                  // vtbl +0x0c, RET 0 (vfs.h:13)
    typedef void    (__attribute__((thiscall)) *VfsSeek_t)(void *self, int32_t off,
                                                           int32_t origin);             // +0x10, RET 8 (vfs.h:72)
    for (;;) {
        int32_t nTag    = nModelTypeTag;               // EBX 004cc921 MOV EBX,[E+10]
        int32_t nQuality = (int32_t)uArg5;             // ECX 004cc928 MOV ECX,[E+14]
        VfsTell_t pfnTell = (VfsTell_t)((void ***)pGeoFile)[0][0x0c / 4];
        if (uToken == 0x4c4du) {                       // 'ML' 004cc92f/934
            int32_t nSize;                             // EDI
            if (nTag == 0x4647)                        // 'FG' 004cc93a..947
                nSize = 0x20;
            else if (nTag == 0x464d && nQuality == 1)  // 'FM' q1 004cc949..95b
                nSize = 0x20;
            else if (nTag == 0x464d && (nQuality == 2 || nQuality == 3)) // 004cc95d..983
                nSize = 0x10;
            else
                nSize = 0;                             // 004cc985 XOR EDI,EDI
            if (FB(0x1b) != 0) {                       // 004cc987..8d: rb-direct
                char *pName = cd170_ReadName(pGeoFile);// 004cc993..9a (0x004d4480)
                CRT_makepath((char *)FR(0x19c), (const char *)FR(0xbc),
                             (const char *)FR(0xfc), pName, kStrExtMat_566958); // 004cc99c..9ba
                crt_free(pName);                       // 004cc9c2..c8 (PUSH/CALL/ADD 4)
                void *pMat = VFS_Open(g_pFileManager_5eaec0, (const char *)FR(0x19c),
                                          (const char *)g_StrModeRb_5414a4, kSrcLoadunitCpp_56698c, 0x192); // 004cc9d1..e8
                if (pMat == NULL)                      // 004cc9ef..9f1 JZ 0x4cce2a
                    goto err_open_mat_for_model;
                UnitFile_LoadMaterial(pMat, (void *)(uintptr_t)FD(0x14), nSize,
                                      (nTag == 0x464d) ? 1u : 0u,
                                      (uint32_t)g_GroundClearColorRGB); // 004cc9f7..a10
                FD(0x24) = (uint32_t)(uintptr_t)pMat;  // 004cca15..20
                VFS_CloseFile(g_pFileManager_5eaec0, (void **)&FD(0x24)); // 004cca24
                goto ml_merge;                         // 004cca29 JMP 0x4ccc07
            }
            if (FB(0x13) != 0) {                       // 004cca2e..34: wb echo path
                int bDoWriteback = 1;                  // 0x004ccb2f..36: JZ 0x004ccbd9 skips
                                                       // the .mat writeback, lands on the seek
                int32_t nPos0 = pfnTell(pGeoFile);     // 004cca3a..3e vtbl+0x0c
                nTag = nModelTypeTag;                  // 004cca41 MOV ECX,[E+10]
                UnitFile_LoadMaterial(pGeoFile, (void *)(uintptr_t)FD(0x14), nSize,
                                      (nTag == 0x464d) ? 1u : 0u,
                                      (uint32_t)g_GroundClearColorRGB); // 004cca4a..63
                FD(0x24) = (uint32_t)(uint32_t)pfnTell(pGeoFile); // 004cca68..6f pos-after
                VfsSeek_t pfnSeek = (VfsSeek_t)((void ***)pGeoFile)[0][0x10 / 4];
                pfnSeek(pGeoFile, nPos0, 0);           // 004cca73..7a rewind
                char *pName = cd170_ReadName(pGeoFile);// 004cca7f..84
                size_t nLen = strlen(pName) + 1;       // 004cca86..95 SCASB/NOT (incl NUL)
                void *pOut = (void *)(uintptr_t)FD(0x28);
                VfsWrite7C_t pfnW = (VfsWrite7C_t)((void ***)pOut)[0][0x2c / 4];
                int32_t nw = pfnW(pOut, pName, (int32_t)nLen, 1); // 004cca97..9d
                RE_FUNC(void (__attribute__((fastcall)) *)(void *, int32_t), 0x004de2c0)(pOut, nw); // 004ccaa8
                if (nw != 1)                           // 004ccaad..b0 JNZ 0x4cce51
                    goto err_write_model;
                pfnSeek(pGeoFile, nPos0, 0);           // 004ccab6..bd
                CRT_makepath((char *)FR(0x19c), (const char *)FR(0xbc),
                             (const char *)FR(0xfc), pName, kStrExtMat_566958); // 004ccac0..ade
                crt_free(pName);                       // 004ccae6..ec
                void *pMat = VFS_Open(g_pFileManager_5eaec0, (const char *)FR(0x19c),
                                          (const char *)g_StrModeRb_5414a4, kSrcLoadunitCpp_56698c, 0x1ab); // 004ccaef..b0c
                if (pMat != NULL) {                    // 004ccb13..15
                    FD(0x2c) = (uint32_t)(uintptr_t)pMat; // 004ccb17..26 close it
                    VFS_CloseFile(g_pFileManager_5eaec0, (void **)&FD(0x2c));
                    if (g_574b48 == 0)                 // 004ccb2f..36 JZ 0x004ccbd9
                        bDoWriteback = 0;              //   no editor mode -> no .mat writeback,
                                                       //   but the seek at 0x004ccbd9 still runs
                }
                if (bDoWriteback) {
                    void *pMatWb = VFS_Open(g_pFileManager_5eaec0, (const char *)FR(0x19c),
                                                (const char *)g_StrModeWb_5414cc, kSrcLoadunitCpp_56698c, 0x1b0); // 004ccb3c..59
                    if (pMatWb == NULL)                // 004ccb60..62 JZ 0x4cce73
                        goto err_open_material;
                    int32_t nSpan = (int32_t)(FD(0x24) - (uint32_t)nPos0); // 004ccb68..6e
                    void *pBuf = Mem_Alloc((size_t)nSpan);   // 004ccb6f CALL 0x00523420
                    VfsRead7C_t pfnR = (VfsRead7C_t)((void ***)pGeoFile)[0][0x20 / 4];
                    int32_t nr = pfnR(pGeoFile, pBuf, nSpan, 1);   // 004ccb73..81
                    VFS_NotifyRead(pGeoFile, nr);      // 004ccb8c
                    if (nr != 1)                       // 004ccb91..96 JNZ 0x4cce95
                        goto err_read_model;
                    VfsWrite7C_t pfnMW = (VfsWrite7C_t)((void ***)pMatWb)[0][0x2c / 4];
                    nw = pfnMW(pMatWb, pBuf, nSpan, 1); // 004ccb9c..a5
                    RE_FUNC(void (__attribute__((fastcall)) *)(void *, int32_t), 0x004de2c0)(pMatWb, nw); // 004ccbae
                    if (nw != 1)                       // 004ccbb3..b6 JNZ 0x4cceb4
                        goto err_write_material;
                    crt_free(pBuf);                    // 004ccbbc..c2
                    FD(0x2c) = (uint32_t)(uintptr_t)pMatWb; // 004ccbc5..d4
                    VFS_CloseFile(g_pFileManager_5eaec0, (void **)&FD(0x2c));
                }
                // 004ccbd9..be4: Seek(geo, pos-after-material, 0)
                ((VfsSeek_t)((void ***)pGeoFile)[0][0x10 / 4])(pGeoFile, (int32_t)FD(0x24), 0);
            } else {
                // F7/A964q: 0x004cca34 JZ 0x004ccbe9 (NOT the merge): with both FB(0x1b)
                // and FB(0x13) 0 (compile mode whose "wb" open failed), the material chunk
                // is read from the geo stream - 0x004ccbe9..0x004ccc02 is
                // UnitFile_LoadMaterial(pGeoFile, EDX=[ESP+0x14]=FD(0x14), EDI=nSize,
                // SETZ EBX==0x464d, EAX=[0x005e23c8]=g_GroundClearColorRGB), RET 0xc.
                UnitFile_LoadMaterial(pGeoFile, (void *)(uintptr_t)FD(0x14), nSize,
                                      (nTag == 0x464d) ? 1u : 0u,
                                      (uint32_t)g_GroundClearColorRGB);
            }
ml_merge:                                              // 004ccc07                                              // 004ccc07
            if (nTag == 0x4647) {                      // 'FG': repack g_MatR/G/B -> clear-rgb
                g_GroundClearColorRGB =                // 004ccc14..3d
                    ((uint32_t)g_MatR << 16) | ((uint32_t)g_MatG << 8) | (uint32_t)g_MatB;
            }
            // next token (004ccc43..6d + echo 004ccc77..a8)
            {
                VfsRead7C_t pfnR2 = (VfsRead7C_t)((void ***)pGeoFile)[0][0x20 / 4];
                FD(0x20) = 0;                          // 004ccc43
                int32_t n = pfnR2(pGeoFile, FR(0x20), 2, 1); // 004ccc4b..58
                VFS_NotifyRead(pGeoFile, n);           // 004ccc61
                if (n != 1)                            // 004ccc66..69
                    FD(0x20) = 0;                      // 004ccc6b..6d
                uToken = FD(0x20);
                if (FB(0x13) != 0) {                   // 004ccc77..7d
                    void *pOut = (void *)(uintptr_t)FD(0x28); // 004ccc7f
                    VfsWrite7C_t pfnW2 = (VfsWrite7C_t)((void ***)pOut)[0][0x2c / 4];
                    int32_t n2 = pfnW2(pOut, FR(0x20), 2, 1); // 004ccc83..91
                    RE_FUNC(void (__attribute__((fastcall)) *)(void *, int32_t), 0x004de2c0)(pOut, n2); // 004ccc9a
                    if (n2 != 1) {                     // 004ccc9f..a2 JNZ 0x4cced6
                        Stratosphere_FatalErrorBox(kStrErrWriteToModel_566884, (const char *)FR(0x13c));
                        return;                        // 004ccee8..f5
                    }
                    uToken = FD(0x20);                 // 004ccca8
                }
            }
            if (uToken != 0)                           // 004cccac..ae JNZ 0x4cc921
                continue;
            goto close_ret;                            // 004cccb4
        }
        if (uToken == 0x5543u) {                       // 'CU' 004cccb9..cbe
            int32_t nPosStart = pfnTell(pGeoFile);     // 004ccce0
            FD(0x14) = (uint32_t)nPosStart;            // 004ccce9
            CModelAsset *pAsset =                      // 004ccce3..ee fastcall(ESI, P+0x7c, tag)
                (CModelAsset *)LoadUnit_ReadModelAssetHierarchy(pGeoFile, (const char *)FR(0x7c), nTag);
            pAsset->nLODCategory = (int16_t)uArg3;     // 004cccf3/0x4ccd02 MOV WORD [EAX+4],CX
            pTable[nSlot] = pAsset;                    // 004ccd06..0a
            FD(0x24) = (uint32_t)(uint32_t)pfnTell(pGeoFile); // 004ccd0d..14
            if (FB(0x13) != 0) {                       // 004ccd18..1e
                int32_t nSpan = (int32_t)(FD(0x24) - (uint32_t)nPosStart); // 004ccd24..2c
                void *pBuf = Mem_Alloc((size_t)nSpan);   // 004ccd2f
                VfsSeek_t pfnSeek2 = (VfsSeek_t)((void ***)pGeoFile)[0][0x10 / 4];
                pfnSeek2(pGeoFile, nPosStart, 0);      // 004ccd3d..44
                VfsRead7C_t pfnR3 = (VfsRead7C_t)((void ***)pGeoFile)[0][0x20 / 4];
                int32_t nr = pfnR3(pGeoFile, pBuf, nSpan, 1); // 004ccd47..4f
                VFS_NotifyRead(pGeoFile, nr);          // 004ccd5a
                if (nr != 1) {                         // 004ccd5f..64 (JZ 85 = success)
                    Stratosphere_FatalErrorBox(kStrErrReadModel_566918, (const char *)FR(0x3c));
                    return;                            // 004ccd78..82 read-model error
                }
                // F7/A964q: 0x004ccd85..0x004ccd90 re-seeks the GEO stream to the
                // pos-after slot ([ESP+0x24] = FD(0x24), pushed 0 = origin SET) before
                // echoing the CU span into the wb stream.
                pfnSeek2(pGeoFile, (int32_t)FD(0x24), 0); // 0x004ccd85..0x004ccd90
                void *pOut = (void *)(uintptr_t)FD(0x28);
                VfsWrite7C_t pfnW3 = (VfsWrite7C_t)((void ***)pOut)[0][0x2c / 4];
                int32_t nw = pfnW3(pOut, pBuf, nSpan, 1); // 004ccd93..9d
                RE_FUNC(void (__attribute__((fastcall)) *)(void *, int32_t), 0x004de2c0)(pOut, nw); // 004ccda8
                if (nw != 1)                           // 004ccdad..b0 JNZ 0x4cce51
                    goto err_write_model;
                crt_free(pBuf);                        // 004ccdb6..bc
                FD(0x1c) = (uint32_t)(uintptr_t)pOut;  // 004ccdbc..d7
                VFS_CloseFile(g_pFileManager_5eaec0, (void **)&FD(0x1c)); // close wb (004ccdd2)
            }
            // 004ccdd7..e6: close the .geo stream, then the 'FG' tail
            FD(0x1c) = (uint32_t)(uintptr_t)pGeoFile;
            VFS_CloseFile(g_pFileManager_5eaec0, (void **)&FD(0x1c));
            if (nTag == 0x4647) {                      // 004ccdeb/df1 JNZ 0x4ccf0c (return)
                LoadUnit_SortTopThreeTerrainMaterialsByWidth(); // 004ccdf7
                GroundTileMap_SetTextureAndBlendTables(// 004ccdfc..e18
                    (int32_t)(uintptr_t)g_pWorldParam_5fd484,
                    (int32_t)(uintptr_t)g_pRenderContext_5fd490,
                    (const uint32_t *)&g_CurMatTex0_5be0c8,
                    (const uint32_t *)&g_CurMatHandle0_5be0d8);
            }
            return;                                    // 004cce1d..27
        }
        // unknown token (004cccc0..cd7)
        Stratosphere_FatalErrorBox(kStrErrUnitToken_566930, uToken);
        goto close_ret;                                // 004cccd7 JMP 0x4ccf01
    }

close_ret:
    // 004ccef8..004ccf07: VFS_CloseFile(mgr, &ESI-slot [P+0x1c]) then epilogue
    FD(0x1c) = (uint32_t)(uintptr_t)pGeoFile;
    VFS_CloseFile(g_pFileManager_5eaec0, (void **)&FD(0x1c));
    return;
err_open_mat_for_model:                                // 004cce2a "Error opening material %s for model %s"
    Stratosphere_FatalErrorBox(kStrErrOpenMatFor_5668f0,
                               (const char *)FR(0x19c), (const char *)FR(0x7c));
    return;                                            // 004cce44..4e (NO close)
err_write_model:                                       // 004cce51 "Error writing model %s"
    Stratosphere_FatalErrorBox(kStrErrWriteModel_5668d8, (const char *)FR(0x13c));
    return;                                            // 004cce66..70
err_open_material:                                     // 004cce73 "Error opening material %s"
    Stratosphere_FatalErrorBox(kStrErrOpenMat_5668bc, (const char *)FR(0x19c));
    return;                                            // 004cce88..92
err_read_model:                                        // 004cce95 "Error reading model %s"
    Stratosphere_FatalErrorBox(kStrErrReadModel_566918, (const char *)FR(0x3c));
    return;                                            // 004ccea7..b1
err_write_material:                                    // 004cceb4 "Error writing material %s"
    Stratosphere_FatalErrorBox(kStrErrWriteMat_5668a0, (const char *)FR(0x19c));
    return;                                            // 004ccec9..d3
}
RE_REPLACE_SIG(0x004cc540, LoadUnit_LoadOrCompileUnitModel, "loadunit", "81ec4c0300");
// RE_SELFTEST_SKIP: live VFS streams + game-heap alloc/free (0x00523420/
// 0x00523220) + 0x004cdd60 hierarchy + global model tables; 0x004cdd60/
// 0x004cd670 precedent. Body read IN FULL against the asm THIS session
// (761/761 lines, scratch resolver: one unambiguous esp per address).

} // anonymous namespace (section 6 part 7)

#undef FR
#undef FD
#undef FB
