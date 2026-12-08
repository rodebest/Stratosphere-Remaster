// Stratosphere rebuild - Milestone I10 chunk 1: scene visibility / sky (reply M030).
//
// 12 functions, 0x004daa10..0x004db790, verified line-by-line against
// decomp/strat_all.asm in session 27 (2026-10-28). Structs in src/game/scenevis.h.
// The remaining 9 functions of M030 (0x004db930..0x004dc0c0, CFileManager/CVirtualFile/
// CDiskFile) are a later chunk and go into src/game/vfs.cpp.
#include "strat.h"        // Mem_Alloc / Mem_Free
#include "scenevis.h"
#include "component.h"    // CProjectileOrEffect (the nodes binned by 0x004da3e0)
#include "../core/config.h" // Config_Bool
#include "../data/globals.h"
#include "x87.h"          // M142f: x87_fsqrt for 0x004db1d0 (FSQRT opcode, honours CW);
                          // the header is #pragma once - the later include at the scenevis
                          // section keeps working unchanged.
#include <math.h>
#include <string.h>

// ---- Globals of the visibility manager (all seen in this chunk's asm): now in
// ---- src/data/globals.h (D3 task). Two renames: g_bMultiplayerMode_5b8868 ->
// ---- g_bMultiplayerMode_5b8868, g_ppPlayerEntity_5bde80 -> g_pCameraController_5bde80. ----

// ---- Callees (conventions verified at the call sites in this chunk's asm;
// ---- several are already rebuilt elsewhere in src/ - canonical names kept) ----
#define Stratosphere_FatalErrorBox          RE_FUNC(void (__cdecl *)(const char *, ...), 0x00425cb0)              // PUSH s / CALL / ADD ESP,4 @0x004db063
#define Fortress_RenderAllComponentsAndEffects RE_FUNC(void (__attribute__((thiscall)) *)(void *self, void *pRenderQueue), 0x00431b30) // I109 hook at 0x00431b30; @0x004dab8a ECX=obj, PUSH queue, RET-cleaned
#define CDynArray_GetElementPtr             RE_FUNC(void *(__attribute__((fastcall)) *)(CDynArray *self, int32_t index), 0x004352b0)    // asm-checked this session: NULL array -> NULL, index<0 -> nCount-1, index>=nCount -> NULL, RET 0 stack args
// Canonical name (terrain.cpp defines the rebuild for this VA); the call keeps
// going through the RE_FUNC VA so STRAT_RE_DISABLE can restore the original (A/B).
#define GroundTileMap_RenderVisibleTiles    RE_FUNC(void (__attribute__((thiscall)) *)(void *self, void *pRenderCtx, void *pCamParam), 0x0045fe90) // @0x004dab2c ECX=this+0xd78, PUSH cam then ctx, RET 8
#define Triangle3D_ComputeUnitNormal        RE_FUNC(void (__attribute__((fastcall)) *)(const Vec3 *v1, const Vec3 *v2, const Vec3 *v3, Vec3 *outNormal), 0x004652f0) // @0x004db368 ECX/EDX + PUSH v3,out, no ADD ESP -> RET 8
#define Proj_SubmitRender                   RE_FUNC(void (__attribute__((thiscall)) *)(void *self, void *pRenderQueue), 0x00469cb0)     // already rebuilt (projectile.cpp:557); @0x004dab76 ECX=obj, PUSH queue
#define C3DModelInstance_TransformVerticesToWorld RE_FUNC(void (__attribute__((thiscall)) *)(void *self), 0x004a2960)                   // @0x004db0f4 ECX=model inst, no ADD ESP
#define CSceneRenderQueue_EnqueueFortressMesh RE_FUNC(void (__attribute__((thiscall)) *)(void *self, void *pFortress), 0x004c7820)      // already rebuilt (renderqueue.cpp:692); @0x004dab82 ECX=queue+0xe58, PUSH obj
#define CSceneRenderQueue_FlushAndRenderAll RE_FUNC(void (__attribute__((thiscall)) *)(void *self, void *pRenderCtx, void *pLightParam), 0x004c7b40) // already rebuilt (renderqueue.cpp:694); @0x004dac48
#define CD3DExecuteBufferInspector_Construct RE_FUNC(void *(__attribute__((thiscall)) *)(void *self, IDirect3DExecuteBufferRaw *pExecBuf), 0x004c8030) // rebuilt (renderqueue.cpp:696); @0x004db071
#define CD3DExecuteBufferInspector_Destruct RE_FUNC(void (__attribute__((thiscall)) *)(void *self), 0x004c8090)                          // rebuilt (renderqueue.cpp:697); @0x004db1bc
#define CD3DExecuteBufferInspector_GetTransformedVertexPosition RE_FUNC(int32_t (__attribute__((thiscall)) *)(void *self, int32_t vertexIdx, Vec3 *outPos), 0x004c8360) // rebuilt (renderqueue.cpp:699); @0x004db819
#define CD3DExecuteBufferTriangleExtractor_Construct RE_FUNC(void *(__attribute__((thiscall)) *)(void *self, IDirect3DExecuteBufferRaw *pExecBuf), 0x004c83a0) // rebuilt (texture_asset.cpp:492); @0x004db096
#define CD3DExecuteBufferTriangleExtractor_Destruct RE_FUNC(void (__attribute__((thiscall)) *)(void *self), 0x004c85a0)                 // rebuilt (texture_asset.cpp:493); @0x004db1b4
#define CModelInstance_RenderHierarchical   RE_FUNC(int (__attribute__((fastcall)) *)(void *self, int32_t edxFlag, int32_t stackArg), 0x004d0dd0) // canonical name (I78: rebuilt in renderqueue.cpp section 3); @0x004dab67 ECX=obj, EDX=1, PUSH 0, no ADD ESP -> RET 4
#ifndef CRT_malloc // (msound.h defines the same token for 0x5230f0)
#define CRT_malloc crt_malloc  // M124i bridge (was RE_FUNC at 0x005230f0)  // // PUSH n / CALL / ADD ESP,4 @0x004daca7
#endif
#define CRT_realloc crt_realloc  // M124i bridge (was RE_FUNC at 0x005231c0)  // // ADD ESP,8 @0x004db872
#define CRT_memmove crt_memmove  // M124i bridge (was RE_FUNC at 0x00527ee0)  // // ADD ESP,0xc @0x004db8cb

// 0x004daa10: thiscall(self, cellIdx) RET 4. Takes the next node from the pool at
// +0xAC (index +0x6AC, incremented) and prepends it to cell head +0x6B0+cellIdx*4.
CVisibilityRenderNode *__attribute__((thiscall)) CSceneVisibilityManager_AllocateRenderNodeInCell(CSceneVisibilityManager *self, int32_t cellIdx) {
    CVisibilityRenderNode *prevHead = self->m_apCellNodeHeads[cellIdx];
    CVisibilityRenderNode *newNode = &self->m_aNodePool[self->m_nNodePoolCount];
    self->m_apCellNodeHeads[cellIdx] = newNode;
    self->m_nNodePoolCount = self->m_nNodePoolCount + 1;
    self->m_apCellNodeHeads[cellIdx]->pNext = prevHead;
    return self->m_apCellNodeHeads[cellIdx];
}
RE_REPLACE_SIG(0x004daa10, CSceneVisibilityManager_AllocateRenderNodeInCell, "sky", "8b91ac0600");

// 0x004daa60: stdcall(v, scale, out) RET 0xc. out = v * scale (three FLD/FMUL/FSTP).
void __attribute__((stdcall)) Vec3_Scale(const Vec3 *v, float scale, Vec3 *out) {
    out->x = v->x * scale;
    out->y = v->y * scale;
    out->z = v->z * scale;
}
RE_REPLACE_SIG(0x004daa60, Vec3_Scale, "sky", "8b4424048b");

// 0x004daa90: stdcall(v, scale, out) RET 0xc. out = v * scale + out.
// 142-fix-4: asm 004daa98-ab9 read this session - FLD v.i, FMUL dword scale, FADD dword
// out.i, FSTP dword out.i: the product and the sum stay 80-bit in ST(0), ONE rounding at
// the FSTP. Under -ffloat-store a plain float expression would round the product first,
// so the chain is evaluated in long double (x87.h `ld`).
void __attribute__((stdcall)) Vec3_MultiplyAdd(const Vec3 *v, float scale, Vec3 *out) {
    out->x = (float)((ld)v->x * (ld)scale + (ld)out->x);
    out->y = (float)((ld)v->y * (ld)scale + (ld)out->y);
    out->z = (float)((ld)v->z * (ld)scale + (ld)out->z);
}
RE_REPLACE_SIG(0x004daa90, Vec3_MultiplyAdd, "sky", "8b4c24048b");

// 0x004daac0: thiscall(self) RET 0. Renders one frame of the visible scene:
// terrain init execute buffer (once), ground tiles, per-cell object lists
// (model instances via fastcall CModelInstance_RenderHierarchical with EDX=1, projectiles,
// fortress enqueue+render), visible lights, the default-prop material state,
// then the queue flush (light param = global block 0x005b7598).
void __attribute__((thiscall)) CSceneVisibilityManager_RenderVisibleScene(CSceneVisibilityManager *self) {
    if ((g_bMultiplayerMode_5b8868 == 0 || g_pGameModeState_5b78d0[0x16] != 0) && g_bSkipTerrainRender_5b7888 == 0) {
        IDirect3DDeviceRaw *pDevice = g_pD3DDevice_5fd48c;
        void *pViewport = g_pD3DViewport_5b719c;
        if (g_bTerrainInitExecBufRun_5be63c == 0 && g_pTerrainInitExecBuf_5be634 != nullptr) {
            pDevice->vtable->Execute(pDevice, g_pTerrainInitExecBuf_5be634, pViewport, 2);
            g_bTerrainInitExecBufRun_5be63c = 1;
        }
        GroundTileMap_RenderVisibleTiles(&self->m_groundTileMap, g_pRenderContext_5fd490, g_pRenderCameraParam_5b7150);
    }

    for (int32_t i = 0; i < self->m_nVisibleCellCount; ++i) {
        CVisibilityRenderNode *node = self->m_apCellNodeHeads[i];
        if (node != nullptr) {
            void *pRenderQueue = self->m_sceneRenderQueue;
            do {
                if (node->nType == 3) {
                    CModelInstance_RenderHierarchical(node->pObject, 1, 0);
                } else if (node->nType == 2) {
                    Proj_SubmitRender(node->pObject, pRenderQueue);
                } else {
                    CSceneRenderQueue_EnqueueFortressMesh(pRenderQueue, node->pObject);
                    Fortress_RenderAllComponentsAndEffects(node->pObject, pRenderQueue);
                }
                g_nRenderedVisibilityNodes_5e2444 = g_nRenderedVisibilityNodes_5e2444 + 1;
                node = node->pNext;
            } while (node != nullptr);
        }
    }

    if (g_bDisableSceneLights_5bc1fc == 0) {
        for (int32_t i = 0; i < self->m_nVisibleLightCount; ++i) {
            CVisibilityLightObject *pLight = self->m_apVisibleLights[i];
            pLight->vtable->RenderLight(pLight, g_pD3DDevice_5fd48c, g_pD3DViewport_5b719c, 1);
        }

        IDirect3DExecuteBufferRaw *pMatExecBuf = g_pDefaultPropMatExecBuf_5e2448;
        if (pMatExecBuf == nullptr) {
            CreateDefaultPropMaterialExecuteBuffer(g_pD3DContext_5fd488, g_pD3DDevice_5fd48c, g_hDefaultPropMaterial_5b78e0);
            pMatExecBuf = g_pDefaultPropMatExecBuf_5e2448;
        }
        if (pMatExecBuf != nullptr) {
            IDirect3DDeviceRaw *pDevice = g_pD3DDevice_5fd48c;
            pDevice->vtable->Execute(pDevice, pMatExecBuf, g_pD3DViewport_5b719c, 1);
        }
    }

    CSceneRenderQueue_FlushAndRenderAll(self->m_sceneRenderQueue, g_pRenderContext_5fd490, g_ViewProjMatrix);
}
RE_REPLACE_SIG(0x004daac0, CSceneVisibilityManager_RenderVisibleScene, "sky", "51a068885b");

// 0x004dac60: thiscall(self) RET 0. Frees the old grid at +0x28, then mallocs one
// block holding the row-pointer table ((maxZ-minZ)*4 bytes) followed by the
// zeroed rows*cols dwords of cells, and wires up the row pointers.
int32_t __attribute__((thiscall)) CSceneVisibilityManager_Allocate2DCellGrid(CSceneVisibilityManager *self) {
    if (self->m_ppCellGrid != nullptr) {
        Mem_Free(self->m_ppCellGrid);
        self->m_ppCellGrid = nullptr;
    }

    int32_t rows = self->m_nMaxZ - self->m_nMinZ;
    int32_t cols = self->m_nMaxX - self->m_nMinX;
    uint32_t rowPtrTableBytes = (uint32_t)(rows * 4);
    uint32_t totalBytes = rowPtrTableBytes + (uint32_t)(rows * cols * 4);

    CVisCell **pGrid = (CVisCell **)CRT_malloc(totalBytes);
    self->m_ppCellGrid = pGrid;
    if (pGrid == nullptr) {
        return 0;
    }

    memset(pGrid, 0, totalBytes);

    uint32_t rowStrideBytes = (uint32_t)(cols * 4);   // one 4-byte CVisCell per column
    uint32_t dataOffset = rowPtrTableBytes;
    for (int32_t r = 0; r < rows; ++r) {
        self->m_ppCellGrid[r] = (CVisCell *)((uint8_t *)self->m_ppCellGrid + dataOffset);
        dataOffset += rowStrideBytes;
    }

    return 1;
}
RE_REPLACE_SIG(0x004dac60, CSceneVisibilityManager_Allocate2DCellGrid, "sky", "51538bd955");

// 0x004dad00: cdecl RET 0. Lazily creates g_pDefaultPropMatExecBuf_5e2448 (via
// 0x004dad50) and executes it on the device with flags 1.
void __cdecl RenderDefaultPropMaterialState() {
    IDirect3DExecuteBufferRaw *pExecBuf = g_pDefaultPropMatExecBuf_5e2448;
    if (pExecBuf == nullptr) {
        CreateDefaultPropMaterialExecuteBuffer(g_pD3DContext_5fd488, g_pD3DDevice_5fd48c, g_hDefaultPropMaterial_5b78e0);
        pExecBuf = g_pDefaultPropMatExecBuf_5e2448;
        if (pExecBuf == nullptr) {
            return;
        }
    }

    IDirect3DDeviceRaw *pDevice = g_pD3DDevice_5fd48c;
    pDevice->vtable->Execute(pDevice, pExecBuf, g_pD3DViewport_5b719c, 1);
}
RE_REPLACE_SIG(0x004dad00, RenderDefaultPropMaterialState, "sky", "a148245e00");

// 0x004dad50: fastcall(ECX = 0x005fd488 context, unused; EDX = device; stack =
// material handle) RET 4. Creates the 16-byte buffer, writes
// D3DOP_STATELIGHT(6) count 1 {D3DLIGHTSTATE_MATERIAL(2), handle} + D3DOP_EXIT(11),
// then SetExecuteData (instruction length 12).
int32_t __attribute__((fastcall)) CreateDefaultPropMaterialExecuteBuffer(void *unusedEcx, IDirect3DDeviceRaw *pDevice, uint32_t matHandle) {
    (void)unusedEcx;
    D3DExecuteBufferDescRaw desc;
    desc.dwSize = sizeof(D3DExecuteBufferDescRaw);
    desc.dwFlags = 1; // D3DDEB_BUFSIZE
    desc.dwCaps = 0;
    desc.dwBufferSize = 0x10;
    desc.lpData = nullptr;

    if (pDevice->vtable->CreateExecuteBuffer(pDevice, &desc, &g_pDefaultPropMatExecBuf_5e2448, nullptr) != 0) {
        return 0;
    }

    IDirect3DExecuteBufferRaw *pExecBuf = g_pDefaultPropMatExecBuf_5e2448;
    if (pExecBuf->vtable->Lock(pExecBuf, &desc) != 0) {
        return 0;
    }

    uint8_t *pBase = (uint8_t *)desc.lpData;
    *(uint32_t *)(pBase + 0x00) = 0;
    *(uint32_t *)(pBase + 0x04) = 0;
    *(uint32_t *)(pBase + 0x08) = 0;
    *(uint32_t *)(pBase + 0x0C) = 0;

    // D3DINSTRUCTION: D3DOP_STATELIGHT (6), size = 8, count = 1
    pBase[0] = 6;
    pBase[1] = 8;
    *(uint16_t *)(pBase + 2) = 1;

    // D3DSTATE: D3DLIGHTSTATE_MATERIAL (2) = matHandle
    uint8_t *pCur = pBase + 4;
    *(uint32_t *)(pCur + 0) = 2;
    *(uint32_t *)(pCur + 4) = matHandle;
    pCur += 8;

    // D3DINSTRUCTION: D3DOP_EXIT (11), size = 0, count = 0
    pCur[0] = 11;
    pCur[1] = 0;
    *(uint16_t *)(pCur + 2) = 0;
    pCur += 4;

    pExecBuf = g_pDefaultPropMatExecBuf_5e2448;
    pExecBuf->vtable->Unlock(pExecBuf);

    D3DExecuteDataRaw execData;
    memset(&execData, 0, sizeof(execData));
    execData.dwSize = sizeof(D3DExecuteDataRaw);
    execData.dwInstructionOffset = 0;
    execData.dwInstructionLength = (uint32_t)(pCur - pBase);

    pExecBuf = g_pDefaultPropMatExecBuf_5e2448;
    pExecBuf->vtable->SetExecuteData(pExecBuf, &execData);
    return 1;
}
RE_REPLACE_SIG(0x004dad50, CreateDefaultPropMaterialExecuteBuffer, "sky", "83ec4433c0");

// 0x004dae50: thiscall(wrapper at manager+0x2C, key) RET 4. Binary searches
// 12-byte cell records of the CDynArray at [ECX] by the key dword at record +0x00;
// returns the record pointer or NULL.
void *__attribute__((thiscall)) CStaticPropCellMap_BinarySearchCell(CStaticPropCellMap *self, int32_t key) {
    CDynArray *pArr = self->m_pCellArray;
    uint8_t *pData = (pArr != nullptr) ? (uint8_t *)pArr->pData : nullptr;
    int32_t low = 0;
    int32_t count = (pArr != nullptr) ? pArr->nCount : 0;
    int32_t high = count - 1;
    if (high < 0) {
        return nullptr;
    }

    do {
        int32_t mid = (low + high) >> 1;
        int32_t midKey = *(int32_t *)(pData + mid * 12);
        if (midKey == key) {
            return pData + mid * 12;
        }
        if (midKey < key) {
            low = mid + 1;
        } else {
            high = mid - 1;
        }
    } while (low <= high);

    return nullptr;
}
RE_REPLACE_SIG(0x004dae50, CStaticPropCellMap_BinarySearchCell, "sky", "8b01535657");

// 0x004db040: thiscall(self, pModelInst [+4], pExecBufHandle [+8]) RET 8.
// Validates the handle magic 0x12345678 (fatal box "Attempted to access an invalid
// execute buffer pointer" @0x005588bc if the pointer is non-NULL and the magic is
// wrong, else NULL buffer), constructs the inspector at +0x44 and the extractor at
// +0x58, creates the Vec3*-array (elem 4, cap 8, grow 8), transforms the model's
// vertices to world, then copies the 16-dword world matrix at (*(+0x90)+0x0E).
CTerrainMeshNormalBuilder *__attribute__((thiscall)) CTerrainMeshNormalBuilder_ctor(CTerrainMeshNormalBuilder *self, void *pModelInst, ValidatedExecuteBufferHandle *pExecBufHandle) {
    IDirect3DExecuteBufferRaw *pBuf1 = pExecBufHandle->pExecBuf;
    if (pExecBufHandle->dwMagic != 0x12345678u) {
        if (pBuf1 != nullptr) {
            Stratosphere_FatalErrorBox(kStrInvalidExecBufPtr);
        }
        pBuf1 = nullptr;
    }
    CD3DExecuteBufferInspector_Construct(&self->m_pInspExecBuf, pBuf1);

    IDirect3DExecuteBufferRaw *pBuf2;
    if (pExecBufHandle->dwMagic == 0x12345678u) {
        pBuf2 = pExecBufHandle->pExecBuf;
    } else {
        if (pExecBufHandle->pExecBuf != nullptr) {
            Stratosphere_FatalErrorBox(kStrInvalidExecBufPtr);
        }
        pBuf2 = nullptr;
    }
    CD3DExecuteBufferTriangleExtractor_Construct(&self->m_pExtrExecBuf, pBuf2);

    CDynArray *pArr = (CDynArray *)CRT_malloc(sizeof(CDynArray));
    if (pArr != nullptr) {
        void *pBuf = CRT_malloc(0x20);
        pArr->pData = pBuf;
        if (pBuf == nullptr) {
            Mem_Free(pArr);
            pArr = nullptr;
        } else {
            pArr->nCount = 0;
            pArr->nElemSize = 4;
            pArr->nCapacity = 8;
            pArr->nGrowBy = 8;
            pArr->bZeroInit = 0;
        }
    }
    self->m_pVertexPtrArray = pArr;
    self->m_bOwnsElements = 1;

    C3DModelInstance_TransformVerticesToWorld(pModelInst);

    const void *pSrcMatrix = *(const uint8_t **)((const uint8_t *)pModelInst + 0x90) + 0x0E;
    memcpy(self->m_matWorld, pSrcMatrix, 0x40);

    self->m_bVerticesCached = 0;
    self->m_bOwnsElements = 0;
    self->m_pCachedVertices = nullptr;
    return self;
}
RE_REPLACE_SIG(0x004db040, CTerrainMeshNormalBuilder_ctor, "sky", "5355568b74");

// 0x004db140: thiscall(self) RET 0. Frees the new[]-header'd vertex cache at -4,
// optionally each owned element, the Vec3*-array, then the extractor (+0x58) and
// inspector (+0x44) sub-objects (this order as in 0x004db1b1/0x004db1b9).
void __attribute__((thiscall)) CTerrainMeshNormalBuilder_dtor(CTerrainMeshNormalBuilder *self) {
    if (self->m_pCachedVertices != nullptr) {
        Mem_Free((uint8_t *)self->m_pCachedVertices - 4);
    }

    if (self->m_bOwnsElements != 0) {
        CDynArray *pArr = self->m_pVertexPtrArray;
        int32_t count = (pArr != nullptr) ? pArr->nCount : 0;
        void **ppData = (pArr != nullptr) ? (void **)pArr->pData : nullptr;
        for (int32_t i = 0; i < count; ++i) {
            if (ppData[i] != nullptr) {
                Mem_Free(ppData[i]);
            }
        }
    }

    CDynArray *pArr = self->m_pVertexPtrArray;
    if (pArr != nullptr) {
        if (pArr->pData != nullptr) {
            Mem_Free(pArr->pData);
        }
        Mem_Free(pArr);
    }

    CD3DExecuteBufferTriangleExtractor_Destruct(&self->m_pExtrExecBuf);
    CD3DExecuteBufferInspector_Destruct(&self->m_pInspExecBuf);
}
RE_REPLACE_SIG(0x004db140, CTerrainMeshNormalBuilder_dtor, "sky", "538bd95657");

// Inline twin of CDynArray_GetElementPtr 0x004352b0 (asm-checked this session):
// NULL array -> NULL, index < 0 -> element nCount-1, index >= nCount -> NULL.
// Used exactly where the original inlined the bounds test (0x004db4d4..0x004db535,
// v2/v3 of the vertex loop); the original callers dereference the result WITHOUT a
// NULL check, so the rebuild dereferences it the same way.
static inline void *CDynArray_GetElementPtrInline(CDynArray *pArr, int32_t index) {
    if (pArr == nullptr) {
        return nullptr;
    }
    if (index < 0) {
        index = pArr->nCount - 1;
    } else if (index >= pArr->nCount) {
        return nullptr;
    }
    return (uint8_t *)pArr->pData + pArr->nElemSize * index;
}

// 0x004db1d0: thiscall(self, outVertexCount [+4], pDefaultNormal [+8]) RET 8.
// Caches the mesh vertices, computes one unit face normal per triangle
// (Triangle3D_ComputeUnitNormal), then per vertex accumulates the face normals of
// matching triangles, normalises (1.0 / sqrt(lenSq), double divide at 0x004db705)
// and returns a malloc'd Vec3 array (caller frees); *outVertexCount = m_nVertexCount.
//
// TWO original 1998 bugs are preserved on the default path (both confirmed in asm
// this session):
//  a) 0x004db537: the triangle-membership test is the residue of the source line
//     `tri.v1 = vIdx || tri.v2 == vIdx || tri.v3 == vIdx; if (...) {match}` - the
//     TEST EBP / TEST EBX / TEST EDI chain means "match" whenever vIdx != 0, and
//     the store to tri.v1 (0x004db648 MOV word [ESP+0x34],BP / 0x004db658 MOV word
//     [ESP+0x34],1) is reproduced below.
//  b) 0x004db663: the accumulation indexes pFaceNormals by the VERTEX index
//     (LEA EAX,[EBP+EBP*2]) instead of the triangle index.
// Config_Bool("graphics", "fix_smooth_vertex_normals", 0) selects the intended
// (fixed) behaviour instead.
Vec3 *__attribute__((thiscall)) CTerrainMeshNormalBuilder_ComputeSmoothVertexNormals(CTerrainMeshNormalBuilder *self, int32_t *outVertexCount, const Vec3 *pDefaultNormal) {
    *outVertexCount = 0;
    if (!CTerrainMeshNormalBuilder_CacheMeshVertices(self)) {
        return nullptr;
    }

    int32_t numTriangles = self->m_nTotalTriangles;
    Vec3 *pFaceNormals = (Vec3 *)CRT_malloc((size_t)(numTriangles * sizeof(Vec3)));
    if (pFaceNormals == nullptr) {
        return nullptr;
    }

    if (self->m_nLockCount == 0) {
        D3DExecuteBufferDescRaw desc;
        desc.dwSize = sizeof(D3DExecuteBufferDescRaw);
        desc.dwFlags = 0;
        desc.dwCaps = 0;
        desc.dwBufferSize = 0;
        desc.lpData = nullptr;
        IDirect3DExecuteBufferRaw *pExecBuf = self->m_pExtrExecBuf;
        if (pExecBuf->vtable->Lock(pExecBuf, &desc) == 0) {
            self->m_pLockedData = desc.lpData;
            if (self->m_pLockedData != nullptr) {
                self->m_nLockCount++;
            }
        }
    } else if (self->m_pLockedData != nullptr) {
        self->m_nLockCount++;
    }

    // Persistent triangle record (0x004db2c6/[ESP+0x34]): kept across iterations
    // exactly as the original keeps the stack slot; only refreshed on a successful
    // span lookup. Zero-init here deviates only where the original read uninitialised
    // stack (first iteration with a failing lookup - cannot happen with consistent
    // span data).
    D3DTriangleRaw tri = {0, 0, 0, 0};
    for (int32_t triIdx = 0; triIdx < numTriangles; ++triIdx) {
        if (triIdx >= 0 && triIdx < self->m_nTotalTriangles) {
            int32_t spanCount = (self->m_pSpanArray != nullptr) ? self->m_pSpanArray->nCount : 0;
            int32_t rem = triIdx;
            for (int32_t s = 0; s < spanCount; ++s) {
                TriangleSpanEntry *pSpan = (TriangleSpanEntry *)CDynArray_GetElementPtr(self->m_pSpanArray, s);
                if (rem < pSpan->nTriCount) {
                    const D3DTriangleRaw *pSrcTri = (const D3DTriangleRaw *)((const uint8_t *)self->m_pLockedData + pSpan->nByteOffset + rem * 8);
                    tri = *pSrcTri;
                    break;
                }
                rem -= pSpan->nTriCount;
            }
        }

        Vec3 pos1 = **(Vec3 **)CDynArray_GetElementPtr(self->m_pVertexPtrArray, (int32_t)tri.v1);
        Vec3 pos2 = **(Vec3 **)CDynArray_GetElementPtr(self->m_pVertexPtrArray, (int32_t)tri.v2);
        Vec3 pos3 = **(Vec3 **)CDynArray_GetElementPtr(self->m_pVertexPtrArray, (int32_t)tri.v3);
        Triangle3D_ComputeUnitNormal(&pos1, &pos2, &pos3, &pFaceNormals[triIdx]);
    }

    int32_t numVertices = self->m_nVertexCount;
    Vec3 *pVertexNormals = (Vec3 *)CRT_malloc((size_t)(numVertices * sizeof(Vec3)));
    if (pVertexNormals == nullptr) {
        self->m_nLockCount--;
        if (self->m_nLockCount == 0) {
            IDirect3DExecuteBufferRaw *pExecBuf = self->m_pExtrExecBuf;
            pExecBuf->vtable->Unlock(pExecBuf);
            self->m_pLockedData = nullptr;
        }
        Mem_Free(pFaceNormals);
        return nullptr;
    }

    if (pDefaultNormal == nullptr) {
        pDefaultNormal = &g_vDefaultNormal_567b30;
    }

    // 140-ini: strict-1998 keeps the 1998 normal builder even against an ini key.
    const int bFixSmoothNormals =
        Config_Strict1998() ? 0 : Config_Bool("graphics", "fix_smooth_vertex_normals", 0);
    const float weldThreshold = g_fWeldDistSqThreshold_53d4c0;

    for (int32_t vIdx = 0; vIdx < numVertices; ++vIdx) {
        Vec3 accumNormal = {0.0f, 0.0f, 0.0f};
        int32_t matchCount = 0;
        Vec3 targetPos = **(Vec3 **)CDynArray_GetElementPtr(self->m_pVertexPtrArray, vIdx);

        for (int32_t triIdx = 0; triIdx < numTriangles; ++triIdx) {
            if (triIdx >= 0 && triIdx < self->m_nTotalTriangles) {
                int32_t spanCount = (self->m_pSpanArray != nullptr) ? self->m_pSpanArray->nCount : 0;
                int32_t rem = triIdx;
                for (int32_t s = 0; s < spanCount; ++s) {
                    TriangleSpanEntry *pSpan = (TriangleSpanEntry *)CDynArray_GetElementPtr(self->m_pSpanArray, s);
                    if (rem < pSpan->nTriCount) {
                        const D3DTriangleRaw *pSrcTri = (const D3DTriangleRaw *)((const uint8_t *)self->m_pLockedData + pSpan->nByteOffset + rem * 8);
                        tri = *pSrcTri;
                        break;
                    }
                    rem -= pSpan->nTriCount;
                }
            }

            uint32_t v1 = tri.v1;
            uint32_t v2 = tri.v2;
            uint32_t v3 = tri.v3;

            Vec3 pos1 = **(Vec3 **)CDynArray_GetElementPtr(self->m_pVertexPtrArray, (int32_t)v1);
            Vec3 pos2 = **(Vec3 **)CDynArray_GetElementPtrInline(self->m_pVertexPtrArray, (int32_t)v2);
            Vec3 pos3 = **(Vec3 **)CDynArray_GetElementPtrInline(self->m_pVertexPtrArray, (int32_t)v3);

            bool bMatches = false;
            if (bFixSmoothNormals) {
                if ((int32_t)v1 == vIdx || (int32_t)v2 == vIdx || (int32_t)v3 == vIdx) {
                    bMatches = true;
                }
            } else {
                // Original 0x004db537..0x004db55d (residue of
                // `tri.v1 = vIdx || tri.v2 == vIdx || tri.v3 == vIdx`): when the
                // vertex index is not 0 every triangle "matches".
                if (vIdx != 0 || v2 == 0 || v3 == 0) {
                    bMatches = true;
                }
            }

            if (!bMatches) {
                // 0x004db563..0x004db5ac (clones 004db5b2, 004db5fd): the difference
                // is kept 80-bit after FSUB, dx/dy are spilled FST dword ([ESP+0x24]/
                // [ESP+0x28]) and reread by FMUL mem (second factor = rounded float),
                // dz is squared 80x80 (FLD ST2 @004db595 / FMUL ST3 @004db597, no
                // spill); the sum brackets ((dx2+dy2)+dz2) (FADDP ST2,ST0 + FADDP);
                // FCOMP dword [0x0053d4c0] then FNSTSW/TEST AH,1/JNZ takes the weld
                // branch when TOTAL < 0.01f OR unordered - the old C `<` missed NaN.
                long double dx1 = (long double)pos1.x - (long double)targetPos.x;
                long double dy1 = (long double)pos1.y - (long double)targetPos.y;
                long double dz1 = (long double)pos1.z - (long double)targetPos.z;
                volatile float dxs1 = (float)dx1, dys1 = (float)dy1; // FST dword @004db57f/585
                if (!((dx1 * (long double)dxs1 + dy1 * (long double)dys1) + dz1 * dz1
                      >= (long double)weldThreshold)) {
                    bMatches = true;
                } else {
                    long double dx2 = (long double)pos2.x - (long double)targetPos.x;
                    long double dy2 = (long double)pos2.y - (long double)targetPos.y;
                    long double dz2 = (long double)pos2.z - (long double)targetPos.z;
                    volatile float dxs2 = (float)dx2, dys2 = (float)dy2; // @004db5ce/d9542428, 004db5d4
                    if (!((dx2 * (long double)dxs2 + dy2 * (long double)dys2) + dz2 * dz2
                          >= (long double)weldThreshold)) {
                        bMatches = true;
                    } else {
                        long double dx3 = (long double)pos3.x - (long double)targetPos.x;
                        long double dy3 = (long double)pos3.y - (long double)targetPos.y;
                        long double dz3 = (long double)pos3.z - (long double)targetPos.z;
                        volatile float dxs3 = (float)dx3, dys3 = (float)dy3; // @004db619/61f
                        if (!((dx3 * (long double)dxs3 + dy3 * (long double)dys3) + dz3 * dz3
                              >= (long double)weldThreshold)) {
                            bMatches = true;
                        }
                    }
                }
            }

            if (!bFixSmoothNormals) {
                // 0x004db648 (no match: stores BP, which is 0 on this path) and
                // 0x004db658 (match: stores 1) into the tri record's v1 word.
                tri.v1 = bMatches ? 1 : 0;
            }

            if (bMatches) {
                matchCount++;
                // Original bug at 0x004db663: `LEA EAX,[EBP+EBP*2]` indexes
                // pFaceNormals by vIdx, not triIdx.
                int32_t normalIdx = bFixSmoothNormals ? triIdx : vIdx;
                accumNormal.x = pFaceNormals[normalIdx].x + accumNormal.x;
                accumNormal.y = pFaceNormals[normalIdx].y + accumNormal.y;
                accumNormal.z = pFaceNormals[normalIdx].z + accumNormal.z;
            }
        }

        if (matchCount == 0) {
            pVertexNormals[vIdx] = *pDefaultNormal;
        } else {
            // 0x004db6d8..0x004db72a: every square and the two FADDP stay 80-bit
            // (no FSTP of lenSq - the old C rounded it to float before sqrt),
            // FSQRT then FDIVR qword [0x0053d4c8] (1.0 as DOUBLE) keeps invLen
            // 80-bit (FLD ST0/FLD ST1 @004db70b/70d reuses it); each component
            // FMUL dword with the rounded accumulator and FSTP rounds to float
            // exactly once per store.
            long double lenSq = ((long double)accumNormal.x * (long double)accumNormal.x
                                 + (long double)accumNormal.y * (long double)accumNormal.y)
                                + (long double)accumNormal.z * (long double)accumNormal.z;
            long double invLen = (long double)g_dOne_53d4c8 / x87_fsqrt(lenSq);
            pVertexNormals[vIdx].x = (float)(invLen * (long double)accumNormal.x);
            pVertexNormals[vIdx].y = (float)(invLen * (long double)accumNormal.y);
            pVertexNormals[vIdx].z = (float)(invLen * (long double)accumNormal.z);
        }
    }

    self->m_nLockCount--;
    if (self->m_nLockCount == 0) {
        IDirect3DExecuteBufferRaw *pExecBuf = self->m_pExtrExecBuf;
        pExecBuf->vtable->Unlock(pExecBuf);
        self->m_pLockedData = nullptr;
    }

    Mem_Free(pFaceNormals);
    *outVertexCount = numVertices;
    return pVertexNormals;
}
RE_REPLACE_SIG(0x004db1d0, CTerrainMeshNormalBuilder_ComputeSmoothVertexNormals, "sky", "8b44240483");

// 0x004db790: thiscall(self) RET 0. One allocation (count*12+4) with the element
// count stored at [raw] and the array at raw+4 (matching the dtor's -4 free);
// per vertex: GetTransformedVertexPosition into a temp, store into the cache, and
// append the pointer to m_pVertexPtrArray (manual CDynArray push: grow via realloc
// 0x005231c0, optional zero tail, memmove 0x00527ee0 for middle inserts).
// M145-22 (2026-11-29, armed self-test caught it): the element is NOT the 3
// floats. asm 004db8ce-ec MOVSDs nElemSize bytes from ESI = local_14, whose
// dwords the function wrote itself: E-0x14 = cache+i (004db83f-41), E-0x10 =
// numVertices (004db7b4), E-0xc = tempPos.x -> element = {cache ptr,
// numVertices, x}.
int32_t __attribute__((thiscall)) CTerrainMeshNormalBuilder_CacheMeshVertices(CTerrainMeshNormalBuilder *self) {
    if (self->m_bVerticesCached != 0) {
        return 1;
    }

    int32_t numVertices = self->m_nVertexCount;
    uint32_t *pRawAlloc = (uint32_t *)Mem_Alloc((size_t)(numVertices * sizeof(Vec3) + 4));
    Vec3 *pVertices;
    if (pRawAlloc != nullptr) {
        *pRawAlloc = (uint32_t)numVertices;
        pVertices = (Vec3 *)(pRawAlloc + 1);
    } else {
        pVertices = nullptr;
    }

    self->m_pCachedVertices = pVertices;
    if (pVertices == nullptr) {
        return 0;
    }

    for (int32_t i = 0; i < numVertices; ++i) {
        Vec3 tempPos;
        CD3DExecuteBufferInspector_GetTransformedVertexPosition(&self->m_pInspExecBuf, i, &tempPos);
        self->m_pCachedVertices[i] = tempPos;

        Vec3 *pElemPtr = &self->m_pCachedVertices[i];
        CDynArray *pArr = self->m_pVertexPtrArray;
        if (pArr == nullptr) {
            return 0;
        }

        int32_t insertIdx = pArr->nCount;
        if (insertIdx == pArr->nCapacity) {
            int32_t oldBytes = pArr->nElemSize * pArr->nCapacity;
            int32_t newBytes = (pArr->nCapacity + pArr->nGrowBy) * pArr->nElemSize;
            void *pNewData = CRT_realloc(pArr->pData, (size_t)newBytes);
            if (pNewData == nullptr) {
                return 0;
            }
            pArr->pData = pNewData;
            pArr->nCapacity += pArr->nGrowBy;
            if (pArr->bZeroInit != 0) {
                memset((uint8_t *)pNewData + oldBytes, 0, (size_t)(newBytes - oldBytes));
            }
        }

        uint8_t *pDest = (uint8_t *)pArr->pData + insertIdx * pArr->nElemSize;
        int32_t tailCount = pArr->nCount - insertIdx;
        if (tailCount > 0) {
            CRT_memmove(pDest + pArr->nElemSize, pDest, (size_t)(tailCount * pArr->nElemSize));
        }
        // The 1998 loop MOVSDs pArr->nElemSize bytes from the frame block at
        // slot E-0x14 (004db8d1 LEA ESI,[ESP+0x20]; 004db8de REP MOVSD,
        // 004db8ec REP MOVSB tail), and that block was written by the
        // function itself: E-0x14 = &cache[i] (MOV [ESP+0x20],EDX at
        // 004db83f-41), E-0x10 = numVertices (004db7b4), E-0xc/E-0x8/E-0x4 =
        // GetPos out[0..2] (004c838c-91). So each array element =
        // {cache ptr, numVertices, x, y, z} dwords - NOT the 3-float record an
        // earlier read assumed; the armed self-test 0x004db790 (M145-22,
        // 2026-11-29) caught it: 1998 element dword 1 = 0x00000002 where the
        // old rebuild stored a float. aElem mirrors the whole source block
        // (elemSize > 0x14 would read deeper stack in 1998; no caller uses
        // that - the in-game CDynArray holds 4-byte vertex pointers).
        uint32_t aElem[5];
        aElem[0] = (uint32_t)(uintptr_t)pElemPtr;
        aElem[1] = (uint32_t)numVertices;
        aElem[2] = *(const uint32_t *)&tempPos.x;  // raw dword views (float-copy rule)
        aElem[3] = *(const uint32_t *)&tempPos.y;
        aElem[4] = *(const uint32_t *)&tempPos.z;
        memcpy(pDest, aElem, (size_t)pArr->nElemSize);
        pArr->nCount++;
    }

    self->m_bVerticesCached = 1;
    return 1;
}
RE_REPLACE_SIG(0x004db790, CTerrainMeshNormalBuilder_CacheMeshVertices, "sky", "83ec245355");

// ============================================================================
// I15 chunk 1 (reply M029): manager construct / world-grid+static-prop init /
// destroy, the pointer-array helper, and the per-frame frustum cull.
// All five bodies re-verified line-by-line against decomp/strat_all.asm in
// session 39 (2026-10-28). Global instance 0x005e1590 (constructed from static
// init 0x004d8b60 - the ctor is called there, not from rebuilt code).
// ============================================================================
#include "x87.h"
#pragma GCC optimize("excess-precision=standard")

// ---- Constants / vtable tags read directly by this chunk's asm: moved to
// ---- src/data/globals.h (D3 task; values were read with Ghidra
// ---- read_memory 0x0053d46c..0x0053d4a0, session 39) ----
#define k_CellKeySentinel           ((int32_t)0x80008000)  // invalid cell key / unset footprint corner

// ---- Globals read by this chunk's asm: now in src/data/globals.h (D3 task;
// ---- g_ppPlayerEntity_5bde80 became the (void *) view g_pCameraController_5bde80). ----

// ---- External callees; conventions pinned at the call sites in this session's
// ---- asm (no ADD ESP after the CALL => the callee RETs the pushed args) ----
#define GroundTileMap_Ctor            RE_FUNC(void (__attribute__((thiscall)) *)(void *self), 0x0045f620) // ECX=tileMap @0x004d8c18, no cleanup -> RET 0
#define GroundTileMap_InitAndLoadMask RE_FUNC(int32_t (__attribute__((thiscall)) *)(void *self, void *arg0, void *gridMin, void *arg2, void *pWorldParam, void *pRenderCtx), 0x0045f770) // 0x004d8db4..0x004d8dce, 5 PUSHes no ADD ESP -> RET 0x14
#define GroundTileMap_GenerateMaskFile RE_FUNC(int32_t (__attribute__((thiscall)) *)(void *self, uint32_t nMaskSource, void *arg2, int32_t nZero), 0x0045fc10) // 0x004d8de9..0x004d8def, RET 0xc
#define GroundTileMap_FreeTileGrid    RE_FUNC(void (__attribute__((thiscall)) *)(void *self, void *pRenderCtx), 0x0045fe10) // SceneVis_Destroy body, RET 4
#define GroundVisibleSet_Clear        RE_FUNC(void (__attribute__((thiscall)) *)(void *self), 0x0045d390) // ECX=EBP+0xddc @0x004d9635 -> RET 0
#define GroundVisibleSet_AddTileCoord     RE_FUNC(void (__attribute__((thiscall)) *)(void *self, int32_t x, int32_t z, int32_t flag), 0x0045d3e0) // 0x004da398 ADD ECX,0x64 + 3 PUSHes, no cleanup -> RET 0xc
#define GroundVisibleSet_TransformVisibleTiles   RE_FUNC(void (__attribute__((thiscall)) *)(void *self, void *a1, void *a2, void *a3, uint32_t a4, float a5), 0x0045d4e0) // called by GroundVisSet_UpdateLOD @0x004d9979 with 5 PUSHes, no cleanup -> RET 0x14
#define Ehvec_Dtor \
    RE_FUNC(void(__attribute__((stdcall)) *)(void *arr, size_t elemSize, int count, void(__attribute__((thiscall)) *)(void *)), 0x004011a0) // @0x004d986e RET 0x10 (4 stack args, no ADD ESP) - stdcall: was __cdecl until 2026-11-08, which left ESP 16 bytes high after every call (W11 crash after the first mission frame)
// SceneVis_AllocNodeForFootprint 0x004da930 is REBUILT at the end of this file
// (I15 chunk 3, session 41); the call at 0x004d9817 below resolves to it via the
// scenevis.h prototype.
// The ray iterator's own constructor / plain NextCell (still original; the two
// conventions were pinned at the call sites of 0x004d9f30 this session:
// 0x004d9f75..0x004d9f7c four PUSHes then CALL, no ADD ESP -> RET 0x10, and
// 0x004d9fb6..0x004d9fbf two PUSHes -> RET 8).
#define RayIter_Init                  RE_FUNC(void (__attribute__((thiscall)) *)(CVisRayIter *self, int32_t x0, int32_t z0, int32_t x1, int32_t z1), 0x00495f50)
#define RayIter_NextCell              RE_FUNC(int32_t (__attribute__((thiscall)) *)(CVisRayIter *self, int32_t *pX, int32_t *pZ), 0x00496000)
#define Fortress_BuildWorldTransform  RE_FUNC(void (__attribute__((thiscall)) *)(CSceneEntity *self), 0x00431660) // @0x004d9718 RET 0
// H1 (2026-11-13): renamed from WorldEditor_GetFirstObject / WorldEditor_GetNextObject
// to the canonical layer-walk names (0x004578f0/0x00457930, rebuilt in world_editor.cpp).
#define WorldEditor_GetFirstObjectInLayers RE_FUNC(CEditorObject *(__attribute__((fastcall)) *)(int32_t nLayerKind, int32_t *pLayerOut), 0x004578f0) // @0x004d8e73 ECX=5, EDX=&layer, no PUSHes -> RET 0 (digest's "RET 4" is wrong)
#define WorldEditor_GetNextObjectInLayers  RE_FUNC(CEditorObject *(__attribute__((fastcall)) *)(int32_t nLayerKind, int32_t *pLayer, CEditorObject *pCurrent), 0x00457930) // @0x004d8e9b -> RET 4
#define PropCellMap_FindOrInsertIndex RE_FUNC(CStaticPropCell *(__attribute__((thiscall)) *)(CStaticPropCellMap *self, int32_t nKey, int32_t *pOutInsertIdx), 0x004a3700) // @0x004d8f1f RET 8
#define CDynArray_Create              RE_FUNC(CDynArray *(__attribute__((fastcall)) *)(int32_t nElemSize, int32_t nCapacity, int32_t nGrowBy, int32_t bZeroInit), 0x0040f900) // @0x004d8eba RET 8
#define CDynArray_Destroy             RE_FUNC(void (__attribute__((thiscall)) *)(CDynArray *self), 0x0040fbd0) // @0x004d8d52 RET 0
#define CDynArray_InsertAt            RE_FUNC(int32_t (__attribute__((fastcall)) *)(CDynArray *self, const void *pElem, int32_t nInsertIdx), 0x00409c40) // @0x004d8e88/0x004d8f44 RET 4; H1: was DynArray_InsertAt
#define FK_PackPoint              RE_FUNC(int32_t (__attribute__((stdcall)) *)(float, float), 0x004e0150) // RET 8; @0x004d8d63/0x004d8d86 immediates; pack helper a1 = x-plane value, a2 = z-plane value (derived at 0x004d9304..0x004d9328)
#define CRT_qsort crt_qsort  // M124i bridge (was RE_FUNC at 0x00528530)  // // @0x004d8fa0 ADD ESP,0x10
// qsort comparator 0x004daeb0 (LAB_ sub-block, no functions.tsv entry): in the proxy DLL the
// call sites pass the ORIGINAL VA (no hook, so the 1998 code runs = A/B); the standalone exe
// has no code there, so it passes the rebuilt body below.  Both spellings come from scenevis.h
// (k_PropCellCmpFn_004daeb0 / k_SectorMapCmpFn_004daeb0).  M128-fix-7, session 314.
#ifdef STRAT_STANDALONE
// 0x004daeb0..0x004daebe (asm.py dump in the pack, read this session):
//   MOV EAX,[ESP+4] / MOV ECX,[ESP+8] / MOV EAX,[EAX] / MOV EDX,[ECX] / SUB EAX,EDX / RET
// -> __cdecl(const void *a, const void *b), RET 0 (the caller does ADD ESP,0x10: qsort),
// EAX = the first dword of *a minus the first dword of *b, i.e. the sort key
// (CStaticPropCell::nKey / SSectorMapEntry::m_sectorKey), computed with wrap-around.
int CompareSectorEntries(const void *a, const void *b)
{
    return (int)((uint32_t)*(const int32_t *)a - (uint32_t)*(const int32_t *)b);
}
#endif

// 0x004d9130: fastcall ECX=index, EDX=array, RET 0. Returns the POINTER stored in
// element `index` of an array-of-pointers (element size whatever the array says).
// Out-of-range +1 wraps to the last element, >=count yields NULL; a NULL pData
// with index 0 still hits the computed-pointer NULL test (0x004d9155 area).
void *__attribute__((fastcall)) DynArray_GetPointerAt(int32_t index, CDynArray *arr) {
    if (arr == nullptr) return nullptr;
    if (index < 0) {
        index = arr->nCount - 1;
    } else if (index >= arr->nCount) {
        return nullptr;
    }
    void *p = (char *)arr->pData + (size_t)arr->nElemSize * (size_t)index;
    if (p == nullptr) return nullptr;
    return *(void **)p;
}
RE_REPLACE_SIG(0x004d9130, DynArray_GetPointerAt, "sky", "85d2750433");

// 0x004d8c00: thiscall(ECX=self) RET 0, returns self. Fields and the x87 chain
// re-derived from the asm this session (stack trace of 0x004d8c28..0x004d8d00):
// a = FPATAN(1.0,1.0); sinA = FSIN(a); sq = FSQRT(double 2.0);
// cosA = FCOS(a*0.5f); D = 5000.0f/sinA; E = 0.5f/sq; Fv = 2.0f-cosA;
// the float-rounded D is reused as FMUL operand for +0x88; rowCount =
// __ftol((D - (-32.0f)) * 0.03125f) with D kept unrounded (80-bit) in that chain.
CSceneVisibilityManager *__attribute__((thiscall)) SceneVis_Construct(CSceneVisibilityManager *self) {
    self->m_pPropCellArray = nullptr;                    // 0x004d8c0f
    self->m_ppPropItems = nullptr;                       // 0x004d8c12
    self->m_nPropItemCount = 0;                          // 0x004d8c15
    GroundTileMap_Ctor(&self->m_groundTileMap);          // 0x004d8c09/0x004d8c18
    CSceneRenderQueue_Construct(self->m_sceneRenderQueue); // 0x004d8c1d (rebuilt in renderqueue.cpp)
    self->m_ppCellGrid = nullptr;                        // 0x004d8c5a (the reply omitted this store)
    self->m_nInvalidMinX = 0x7fff;                       // 0x004d8c35
    self->m_nInvalidMinZ = 0x7fff;                       // 0x004d8c48
    self->m_nInvalidMaxX = (int32_t)0xffff8000;          // 0x004d8c3d
    self->m_nInvalidMaxZ = (int32_t)0xffff8000;          // 0x004d8c40
    self->m_fUnk38 = 1.0f;                               // 0x004d8c4f (MOV EAX 0x3f800000)
    self->m_fUnk3C = 1.0f;                               // 0x004d8c52
    self->m_fUnk40 = 5000.0f;                            // 0x004d8c5d (MOV EAX 0x459c4000)
    self->m_fUnk80 = 5000.0f;                            // 0x004d8c60

    ld a    = x87_fpatan((ld)k_OneD_0053d488, 1.0L);     // 0x004d8c28 FLD qword [0x53d488]; FLD1; FPATAN 0x004d8c3b
    ld sinA = x87_fsin(a);                               // 0x004d8c6e
    ld sq   = x87_fsqrt(k_SqrtTwoArgD_0053d478);         // 0x004d8c72
    ld cosA = x87_fcos(a * (ld)k_HalfF_0053d46c);        // FMUL dword 0x004d8c76; FCOS 0x004d8c84
    ld D    = (ld)k_5000F_0053d490 / sinA;               // FDIVR dword 0x004d8c88
    ld E    = (ld)k_HalfF_0053d480 / sq;                 // FDIVR dword 0x004d8c94
    ld Fv   = (ld)k_TwoF_0053d494 - cosA;                // FSUBR dword 0x004d8c9c
    float fD = (float)D;                                 // FST dword [ESP+0xc] 0x004d8ca8 (reused m32 below)
    self->m_fScale44     = (float)E;                     // FSTP [ESI+0x44] 0x004d8cd0
    self->m_fScale48     = (float)E;                     // FSTP [ESI+0x48] 0x004d8ce7
    self->m_fScaleNeg4C  = -(float)E;                    // FCHS 0x004d8ce3; FSTP [ESI+0x4c] 0x004d8cec
    self->m_fFarDist     = fD;                           // FSTP [ESI+0x84] 0x004d8cef
    self->m_fUnk88       = (float)(Fv * (ld)fD);         // FMUL dword [ESP+0xc] 0x004d8cd5 (rounded D!); FSTP [ESI+0x88] 0x004d8cf5
    self->m_nRowCount    = x87_ftol((D - (ld)k_Neg32F_0053d498) * (ld)k_RowScaleF_0053d49c); // 0x004d8cac/0x004d8cdb; CALL __ftol 0x004d8cfb; [ESI+0x8c] 0x004d8d00

    self->m_nUnk94 = 0;                                  // 0x004d8d06
    self->m_fUnk98 = 0.0f;                               // 0x004d8d0c (bit-zero)
    self->m_nNodePoolCount = 0;                          // 0x004d8d12
    self->m_nVisibleCellCount = 0;                       // 0x004d8d18
    self->m_nVisibleLightCount = 0;                      // 0x004d8d1e
    return self;                                         // 0x004d8d24
}
RE_REPLACE_SIG(0x004d8c00, SceneVis_Construct, "sky", "83ec08568b");

// 0x004d8d30: thiscall(self, arg0, nMaskSource, arg2) RET 0xc.
// Full body re-read from decomp/strat_all.asm lines 280119..280458 this session.
// Quirks kept deliberately (marked Q): the +0x30 items array is freed before the
// old cell array is destroyed (0x004d8d39), the hand-built tmp CDynArray stores
// its possibly-NULL data pointer before testing it (0x004d8e23), and ESI served
// double duty as the key register, the GetPointerAt array operand and the value
// freed at 0x004d9077 - one local mirrors it, so the stale-key operand the
// original passes on the ps/nPts-skip paths (0x004d8ef2/0x004d8f03 branch
// straight to the loop step) is reproduced.
int32_t __attribute__((thiscall)) SceneVis_InitWorldGridAndStaticProps(
        CSceneVisibilityManager *self, void *arg0, uint32_t nMaskSource, void *arg2) {
    // EBX = &self->m_pPropCellArray: that slot IS the CStaticPropCellMap "this"
    // (0x004d8d3c LEA EBX,[ESI+0x2c]; FindOrInsertIndex and BinarySearchCell both
    // take it, and 0x004dae50 starts MOV EAX,[ECX]).
    CStaticPropCellMap *cellMap = (CStaticPropCellMap *)&self->m_pPropCellArray;
    CDynArray *tmp = nullptr;      // 0x004d8e09 tmp header / stack slot [ESP+0x38]
    CDynArray *pArr = nullptr;     // Q: mirrors ESI (key reg + GetPointerAt array + freed ptr)
    // Declared at function scope so the 0x004d8f8b JZ can jump to freeTmp (C++
    // would otherwise reject crossing these initializations):
    void *pCellsData = nullptr;
    void **items = nullptr;
    int32_t nOff = 0;

    Mem_Free(self->m_ppPropItems);                  // 0x004d8d39..0x004d8d49 (even when NULL)
    CDynArray *pOld = self->m_pPropCellArray;         // 0x004d8d45
    self->m_ppPropItems = nullptr;                    // 0x004d8d4c
    self->m_nPropItemCount = 0;                       // 0x004d8d4f
    CDynArray_Destroy(pOld);                          // 0x004d8d52 ECX=old (NULL is fine: 0x40fbd0 tests)
    self->m_pPropCellArray = nullptr;                 // 0x004d8d61 (cleared AFTER the destroy)

    // World bounds -> cell-index rectangle. Pack args -3000.0f/-3000.0f and
    // 3000.0f/3000.0f are immediates 0xc53b8000/0x453b8000 at 0x004d8d57..0x004d8d76;
    // low word = X (MOVSX), high word = Z (SAR 0x10). MAX gets +1, MIN not
    // (0x004d8d8e/0x004d8d95); +0x20/+0x24 are plain copies of the min (0x004d8d7b/0x004d8d80).
    int32_t nMinKey = FK_PackPoint(-3000.0f, -3000.0f);   // 0xc53b8000 twice, 0x004d8d57/0x004d8d5c
    self->m_nMinX2 = self->m_nMinX = (int32_t)(int16_t)(uint16_t)nMinKey;  // 0x004d8d68/0x004d8d7b/0x004d8d7e
    self->m_nMinZ2 = self->m_nMinZ = nMinKey >> 16;                        // 0x004d8d73/0x004d8d80/0x004d8d83
    int32_t nMaxKey = FK_PackPoint(3000.0f, 3000.0f);
    self->m_nMaxX = (int32_t)(int16_t)(uint16_t)nMaxKey + 1;               // 0x004d8d8b/0x004d8d8e/0x004d8d92
    self->m_nMaxZ = (nMaxKey >> 16) + 1;                                   // 0x004d8d8f/0x004d8d95/0x004d8d98

    if (CSceneVisibilityManager_Allocate2DCellGrid(self) == 0) return 0;   // 0x004d8d9b..0x004d8dab

    // Tile-map init; 0x004d8dc4 ADD ESI,0xd78 makes ESI the tile-map "this" from here.
    void *tileMap = &self->m_groundTileMap;
    if (GroundTileMap_InitAndLoadMask(tileMap, arg0, &self->m_nMinX, arg2,
                                      g_pWorldParam_5fd484, g_pRenderContext_5fd490) == 0)
        return 0;                                                          // 0x004d8dce/0x004d8dd5
    if (nMaskSource != 0) {                                                // 0x004d8de1..0x004d8de7
        if (GroundTileMap_GenerateMaskFile(tileMap, nMaskSource, arg2, 0) == 0)
            return 0;                                                      // 0x004d8def/0x004d8df4
    }

    // Hand-built tmp CDynArray of CEditorObject pointers (0x004d8e02..0x004d8e5e):
    // header malloc(0x18), data malloc(0x200), elemSize 4, capacity 0x80, grow 0x20,
    // zeroInit 1, buffer zeroed with REP STOSD.
    tmp = (CDynArray *)CRT_malloc(0x18);                                   // 0x004d8e02..0x004d8e09
    if (tmp != nullptr) {
        void *pBuf = CRT_malloc(0x200);                                    // 0x004d8e12..0x004d8e1c
        tmp->pData = pBuf;                                                 // 0x004d8e23 (Q: stored before the test)
        if (pBuf == nullptr) {
            Mem_Free(tmp);                                               // 0x004d8e27..0x004d8e2d
            tmp = nullptr;                                                 // 0x004d8e30
        } else {
            tmp->nCount = 0;    tmp->nElemSize = 4;  tmp->nCapacity = 0x80; // 0x004d8e3b..0x004d8e49
            tmp->nGrowBy = 0x20; tmp->bZeroInit = 1;                        // 0x004d8e50/0x004d8e57
            memset(pBuf, 0, 0x200);                                         // 0x004d8e5e REP STOSD ECX=0x80
        }
    }

    if (tmp != nullptr) {                                                  // 0x004d8e60..0x004d8e6a
        int32_t nLayer = 0;                                                // stack [ESP+0x14]
        CEditorObject *eo = WorldEditor_GetFirstObjectInLayers(5, &nLayer);        // 0x004d8e6a..0x004d8e73 (ECX=5)
        while (eo != nullptr) {
            CDynArray_InsertAt(tmp, &eo, -1);                               // 0x004d8e80..0x004d8e88 (append)
            eo = WorldEditor_GetNextObjectInLayers(5, &nLayer, eo);                // 0x004d8e8d..0x004d8e9b
        }
    }
    pArr = tmp;                                                            // 0x004d8e64/0x004d8ea8: ESI into the tmp slot

    // Build the sorted cell array (element 0x0c) via CDynArray_Create (0x004d8eac).
    CDynArray *cells = CDynArray_Create(0xc, 0x80, 0x20, 0);
    self->m_pPropCellArray = cells;                                        // 0x004d8ec1 MOV [EBX],EAX
    if (cells == nullptr) return 0;                                        // 0x004d8ec3 -> fail tail 0x004d90a2 (tmp leaks)

    // ---- pass 1: count items per cell ----
    int32_t nTotal = 0;                                                    // stack [ESP+0x10]
    for (int32_t nIdx = 0; ; ++nIdx) {
        CEditorObject *pEO = (CEditorObject *)DynArray_GetPointerAt(nIdx, pArr); // 0x004d8edd/0x004d8f6f
        if (pEO == nullptr) break;                                         // 0x004d8ee4
        void *pPS = pEO->m_pPointSet;                                      // 0x004d8eea
        if (pPS == nullptr) continue;                                      // Q: 0x004d8ef2 skips the pArr reload
        PointSet_GetCountFn pfnCount = (PointSet_GetCountFn)((void ***)pPS)[0][1];  // CALL [EDI+4] 0x004d8ef8
        int32_t nPts = pfnCount(pPS);
        if (nPts <= 0) continue;                                           // Q: 0x004d8f03 skips the pArr reload
        for (int32_t nPt = 0; nPt < nPts; ++nPt) {
            PointSet_GetKeyFn pfnKey = (PointSet_GetKeyFn)((void ***)pPS)[0][2];    // CALL [EDI+8] 0x004d8f0a
            int32_t nKey = pfnKey(pPS, nPt);
            pArr = (CDynArray *)(intptr_t)nKey;                            // Q: 0x004d8f0d MOV ESI,EAX (same reg!)
            if (nKey == k_CellKeySentinel) continue;                       // 0x004d8f0f/0x004d8f15 (no nTotal++)
            int32_t nInsertIdx = 0;                                        // stack [ESP+0x18]
            CStaticPropCell *pFound = PropCellMap_FindOrInsertIndex(cellMap, nKey, &nInsertIdx); // 0x004d8f17..0x004d8f1f
            if (pFound != nullptr) {
                pFound->nCount++;                                          // 0x004d8f28
            } else {
                CStaticPropCell stNew;                                     // stack [ESP+0x20]
                stNew.nKey = nKey;                                         // 0x004d8f38
                stNew.nCount = 1;                                          // 0x004d8f3c
                // ppItems (+8) left uninitialised by the original - filled in the slice loop below.
                if (CDynArray_InsertAt(cells, &stNew, nInsertIdx) == 0) return 0; // 0x004d8f44 -> 0x004d90a2 (tmp leaks)
            }
            nTotal++;                                                      // 0x004d8f51 (only non-sentinel keys)
        }
        pArr = tmp;                                                        // 0x004d8f5e (reload after the key loop)
    }

    // ---- sort + slice the single +0x30 items array across the cells ----
    int32_t nCellCount = (cells != nullptr) ? cells->nCount : 0;           // 0x004d8f7c..0x004d8f87
    if (nCellCount == 0) goto freeTmp;                                     // Q: 0x004d8f8b - pArr may still hold a stale key
    pCellsData = cells->pData;                                             // 0x004d8f91..0x004d8f95
    CRT_qsort(pCellsData, nCellCount, 0xc, k_PropCellCmpFn_004daeb0);      // 0x004d8f97..0x004d8fa9
    items = (void **)CRT_malloc((size_t)nTotal * 4u);                      // 0x004d8fac..0x004d8fb9 (LEA EDX,[ESI*4], total)
    self->m_ppPropItems = items;                                           // 0x004d8fbc (stored before the test)
    if (items == nullptr) return 0;                                        // 0x004d8fbf -> 0x004d90a2 (tmp leaks)
    self->m_nPropItemCount = nTotal;                                       // 0x004d8fc7
    nOff = 0;                                                              // 0x004d8fcc XOR ESI
    for (int32_t nCell = 0; nCell < nCellCount; ++nCell) {                 // 0x004d8fd2..0x004d8ff3
        CStaticPropCell *pCell = (CStaticPropCell *)CDynArray_GetElementPtr(cells, nCell); // CALL [0x4352b0]
        pCell->ppItems = items + nOff;                                     // 0x004d8fe1
        nOff += pCell->nCount;                                             // 0x004d8fe7
        pCell->nCount = 0;                                                 // 0x004d8fec (store after INC/CMP in asm)
    }

    // ---- pass 2: place each editor object into its cell slices ----
    for (int32_t nIdx = 0; ; ++nIdx) {
        CEditorObject *pEO = (CEditorObject *)DynArray_GetPointerAt(nIdx, tmp);  // 0x004d8ff5..0x004d9003/0x004d9059
        if (pEO == nullptr) break;                                         // 0x004d900c
        void *pPS = pEO->m_pPointSet;                                      // 0x004d900e
        if (pPS == nullptr) continue;                                      // 0x004d9016 (no pArr use here: EDX is re-loaded @0x004d905d)
        PointSet_GetCountFn pfnCount = (PointSet_GetCountFn)((void ***)pPS)[0][1];
        int32_t nPts = pfnCount(pPS);
        if (nPts <= 0) continue;
        for (int32_t nPt = 0; nPt < nPts; ++nPt) {
            PointSet_GetKeyFn pfnKey = (PointSet_GetKeyFn)((void ***)pPS)[0][2];
            int32_t nKey = pfnKey(pPS, nPt);
            if (nKey == k_CellKeySentinel) continue;                       // 0x004d9031/0x004d9036
            CStaticPropCell *pCell = (CStaticPropCell *)
                CStaticPropCellMap_BinarySearchCell(cellMap, nKey);        // 0x004d9038..0x004d903b RET 4 (rebuilt above)
            // No NULL check in the original (0x004d9040 reads [EAX+4] directly) - kept.
            pCell->ppItems[pCell->nCount++] = pEO;                         // 0x004d9040..0x004d904d
        }
    }
    pArr = tmp;                                                            // 0x004d9073 (reload before the free)
freeTmp:
    if (pArr != nullptr) {                                                 // 0x004d9077..0x004d9090
        if (pArr->pData != nullptr) Mem_Free(pArr->pData);
        Mem_Free(pArr);
    }
    return 1;                                                              // 0x004d9093
}
RE_REPLACE_SIG(0x004d8d30, SceneVis_InitWorldGridAndStaticProps, "sky", "83ec1c5355");

// 0x004d90b0: thiscall(ECX=self) RET 0, returns 1. Re-read lines 280459..280494
// this session. Items array freed first, then the cell array's data and header,
// THEN the +0x2c slot is cleared (0x004d90ed); the four bounds sentinels get the
// "invalid" pair again (0x004d9106..0x004d911b).
int32_t __attribute__((thiscall)) SceneVis_Destroy(CSceneVisibilityManager *self) {
    Mem_Free(self->m_ppPropItems);                       // 0x004d90b4..0x004d90b8
    CDynArray *pCells = self->m_pPropCellArray;            // 0x004d90bd
    self->m_ppPropItems = nullptr;                         // 0x004d90c5
    self->m_nPropItemCount = 0;                            // 0x004d90cc
    if (pCells != nullptr) {                               // 0x004d90d3
        if (pCells->pData != nullptr) Mem_Free(pCells->pData);   // 0x004d90d5..0x004d90e1
        Mem_Free(pCells);                                // 0x004d90e4..0x004d90ea
    }
    self->m_pPropCellArray = nullptr;                      // 0x004d90ed (after the frees)
    GroundTileMap_FreeTileGrid(&self->m_groundTileMap, g_pRenderContext_5fd490); // 0x004d90f4..0x004d9101
    self->m_nInvalidMinX = 0x7fff;                         // 0x004d910b
    self->m_nInvalidMaxX = (int32_t)0xffff8000;            // 0x004d9106/0x004d9111
    self->m_nInvalidMinZ = 0x7fff;                         // 0x004d9114
    self->m_nInvalidMaxZ = (int32_t)0xffff8000;            // 0x004d911b
    return 1;                                              // 0x004d911f
}
RE_REPLACE_SIG(0x004d90b0, SceneVis_Destroy, "sky", "568bf1578b");

// Helper for the eight 0x004e0150 calls in the cull: the original builds
// (float)(t*side.x + cam.x) and (float)(t*side.z + cam.z) on the FPU stack
// (FMUL m32, FADD m32, 80-bit intermediates, single FSTP rounding each) and
// passes them as the (a1, a2) stdcall pair of FK_PackPoint. The FXCH
// shuffle in the original decides only WHICH of the two lands in which push
// slot; the pairing below comes from the PUSH/FSTP order at 0x004d9304..0x004d9325
// (first FSTP = a2 = z-plane, second = a1 = x-plane).
static int32_t PackGroundRay(float t, const Vec3 *side, const Vec3 *cam) {
    return FK_PackPoint((float)((ld)t * (ld)side->x + (ld)cam->x),
                            (float)((ld)t * (ld)side->z + (ld)cam->z));
}

// 0x004d9160: thiscall(ECX=self) RET 0. Frame map (F = ESP after SUB ESP,0x84 +
// PUSH EBX/EBP/ESI/EDI): S1..S4 = F+0x20/0x2c/0x38/0x44; T slots
// t1/t2/t3/t4 = F+0x10/0x14/0x18/0x1c; fp = F+0x58; pts[4] = F+0x6c
// (tags at +0x6c/0x74/0x7c/0x84, packed values at +0x70/0x78/0x80/0x88);
// x+R/x-R = F+0x50/0x54; z-/z+ = F+0x8c/0x90. All bodies re-read from
// decomp/strat_all.asm lines 280525..281127 in session 39.
// The mode decision tree (stored at manager +0x90, 0x004d9585):
//   mode 1 = normal quad rasterize (PathA and PathB both end in the SHARED tail
//            0x004d942f..0x004d9456 which loads EAX=1 - PathA is dead code, its
//            branch test at 0x004d92f1 compares the two float-rounded copies of
//            the SAME value, which always compare equal);
//   mode 0 = degenerate fallbacks (camera point + two "far plane" points);
//   mode 2 = both Deg1 and Deg2 tests failed -> quad tags restored, return with
//            NO destructors (0x004d95a8, the 0x004d98d0/0x004011a0 pair is skipped).
void __attribute__((thiscall)) SceneVis_CullFrustumAndCollect(CSceneVisibilityManager *self) {
    CGridPoint pts[4];
    CQuadFootprint fp;
    Vec3 s1, s2, s3, s4;
    volatile float t1, t2, t3, t4;
    int32_t nMode;

    for (int i = 0; i < 4; ++i) pts[i].vtable = k_GridPointVtableTag;  // 0x004d9166..0x004d917f loop
    fp.vtable = k_FootprintVtableTag;                                  // 0x004d9195
    fp.aCorner[1] = fp.aCorner[2] = fp.aCorner[3] = k_CellKeySentinel; // 0x004d919d/0x004d91a1/0x004d91a5
                                                                       // (aCorner[0] left garbage - faithful)

    Vec3_Scale(&self->m_vCamBasis68, self->m_fScale48, &s1);           // 0x004d9181..0x004d91a9
    s2 = s3 = s4 = s1;                                                 // 0x004d91ae..0x004d91e6 (9 dword copies)
    Vec3_MultiplyAdd(&self->m_vCamBasis50, self->m_fScale44,    &s1);  // 0x004d91ed (ESI=basis50,EDI=basis5c)
    Vec3_MultiplyAdd(&self->m_vCamBasis5C, self->m_fScale44,    &s1);
    Vec3_MultiplyAdd(&self->m_vCamBasis50, self->m_fScale44,    &s2);
    Vec3_MultiplyAdd(&self->m_vCamBasis5C, self->m_fScaleNeg4C, &s2);  // 0x004d9223 (MOV ECX,[EBP+0x4c])
    Vec3_MultiplyAdd(&self->m_vCamBasis50, self->m_fScaleNeg4C, &s3);
    Vec3_MultiplyAdd(&self->m_vCamBasis5C, self->m_fScaleNeg4C, &s3);
    Vec3_MultiplyAdd(&self->m_vCamBasis50, self->m_fScaleNeg4C, &s4);  // 0x004d924a/0x004d9256
    Vec3_MultiplyAdd(&self->m_vCamBasis5C, self->m_fScale44,    &s4);  // 0x004d925b/0x004d9267

    // Ground-plane intersection distances t = (-cam.y) / side.y for each side
    // vector (0x004d926c..0x004d92a5; FLD/FCHS/FLD ST0 then four FDIVs at
    // [ESP+0x24]/[0x30]/[0x3c]/[0x48] = s1.y..s4.y with FLD ST(i)/FXCH shuffles).
    // Stack trace at 0x004d928d leaves (t1,t2,t4,t3), so the four stores are
    // t1->[ESP+0x10] (FST), t2->[ESP+0x14] (FSTP), FXCH, t3->[ESP+0x18] (FSTP),
    // t4->[ESP+0x1c] (FSTP). All four values ARE used; there is no duplicate t1.
    ld h = -(ld)self->m_vCamPos.y;
    ld t1_80 = h / (ld)s1.y;                                           // FDIV [ESP+0x24] 0x004d9273
    ld t2_80 = h / (ld)s2.y;                                           // FDIV [ESP+0x30] 0x004d927d
    ld t3_80 = h / (ld)s3.y;                                           // FDIV [ESP+0x3c] 0x004d9283
    ld t4_80 = h / (ld)s4.y;                                           // FDIV [ESP+0x48] 0x004d9289
    t1 = (float)t1_80;                                                 // FST  [ESP+0x10] 0x004d928f
    t2 = (float)t2_80;                                                 // FSTP [ESP+0x14] 0x004d9299
    t3 = (float)t3_80;                                                 // FSTP [ESP+0x18] 0x004d929f
    t4 = (float)t4_80;                                                 // FSTP [ESP+0x1c] 0x004d92a5

    if (x87_c0c3(t1_80, 0.0L)) goto degen;                             // 0x004d9293 FCOMP on the 80-bit reg
    if (x87_c0c3((ld)t2, 0.0L)) goto degen;                            // 0x004d92b6 [ESP+0x14]
    if (x87_c0c3((ld)t3, 0.0L)) goto degen;                            // 0x004d92cb [ESP+0x18]
    if (x87_c0c3((ld)t4, 0.0L)) goto degen;                            // 0x004d92e0 [ESP+0x1c]
    // 0x004d92f5: FCOMP [ESP+0x10](t1) vs [ESP+0x14](t2): falls through into PathA
    // when t1 > t2; JNZ to PathB otherwise. Both paths are reachable.
    if (x87_c0c3((ld)t1, (ld)t2)) goto pathB;                          // 0x004d92fe -> 0x004d939c

    // ---- PathA (0x004d9304, taken when t1 > t2) ----
    pts[0].nPackedXZ =
PackGroundRay(t2, &s2, &self->m_vCamPos);                              // 0x004d9304 ([0x34]/[0x2c] = s2)
    pts[1].nPackedXZ =
PackGroundRay(t1, &s1, &self->m_vCamPos);                              // 0x004d932d ([0x28]/[0x20] = s1); pts[0] stored late @0x004d934a
    pts[2].nPackedXZ =
PackGroundRay(t3, &s3, &self->m_vCamPos);                              // 0x004d935a ([0x40]/[0x38] = s3); pts[1] stored @0x004d9377
    pts[3].nPackedXZ =
PackGroundRay(t4, &s4, &self->m_vCamPos);                              // 0x004d9387 ([0x4c]/[0x44] = s4) -> shared tail
    goto haveModeShared;

pathB:
    // ---- PathB (0x004d939c) ----
    pts[0].nPackedXZ =
PackGroundRay(t1, &s1, &self->m_vCamPos);                              // 0x004d939c ([0x28]/[0x20] = s1)
    pts[1].nPackedXZ =
PackGroundRay(t2, &s2, &self->m_vCamPos);                              // 0x004d93c5 ([0x34]/[0x2c] = s2); pts[0] stored @0x004d93e2
    pts[2].nPackedXZ =
PackGroundRay(t4, &s4, &self->m_vCamPos);                              // 0x004d93f2 ([0x4c]/[0x44] = s4)
    pts[3].nPackedXZ =
PackGroundRay(t3, &s3, &self->m_vCamPos);                              // 0x004d941f ([0x40]/[0x38] = s3); pts[2] stored @0x004d940f

haveModeShared:
    // Shared tail: pts[3].nPacked stored 0x004d943c/0x004d944f (F+0x80 for
    // pts[2], F+0x88 for pts[3]), then MOV EAX,1 - BOTH paths get mode 1.
    nMode = 1;                                                         // 0x004d9456
    goto haveMode;

degen:
    // ---- Deg1 (0x004d9460): t2 > 0 and t3 > 0 -> camera + s1/s4 at far ----
    if (!x87_c0c3((ld)t2, 0.0L)) {                                     // 0x004d9460 [ESP+0x14]
        if (!x87_c0c3((ld)t3, 0.0L)) {                                 // 0x004d9471 [ESP+0x18]
            pts[0].nPackedXZ =
FK_PackPoint(self->m_vCamPos.x, self->m_vCamPos.z);   // 0x004d9482 raw FLD pair
            pts[1].nPackedXZ =
PackGroundRay(self->m_fFarDist, &s1, &self->m_vCamPos);   // 0x004d9495 ([0x28]/[0x20])
            pts[2].nPackedXZ =
PackGroundRay(self->m_fFarDist, &s4, &self->m_vCamPos);   // 0x004d94c6 ([0x4c]/[0x44])
            // pts[3].nPacked is NOT written on this path (0x004d9575 targets pts[2]'s
            // slot via [ESP+0x80]) - it stays stack garbage; faithful.
            nMode = 0;                                                 // 0x004d957c XOR EAX
            goto haveMode;
        }
    }
    // ---- Deg2 (0x004d94d6): t1 > 0 and t4 > 0 -> camera + s2/s3 at far ----
    if (!x87_c0c3((ld)t1, 0.0L) && !x87_c0c3((ld)t4, 0.0L)) {          // 0x004d94d6 [ESP+0x10], 0x004d94eb [ESP+0x1c]
        pts[0].nPackedXZ =
FK_PackPoint(self->m_vCamPos.x, self->m_vCamPos.z);       // 0x004d9500
        pts[1].nPackedXZ =
PackGroundRay(self->m_fFarDist, &s2, &self->m_vCamPos);       // 0x004d9513 ([0x34]/[0x2c])
        pts[2].nPackedXZ =
PackGroundRay(self->m_fFarDist, &s3, &self->m_vCamPos);       // 0x004d9544 ([0x40]/[0x38])
        nMode = 0;
    } else {
        nMode = 2;                                                     // 0x004d9580 MOV EAX,2
    }

haveMode:
    self->m_nFrustumMode = nMode;                                      // 0x004d9588 (CMP EAX,2 precedes it)
    if (nMode == 2) {
        // 0x004d9590 loop re-tags pts[3..0] (SUB EAX,8 before first store) then
        // returns WITHOUT the 0x004d98d0/0x004011a0 destructor pair.
        for (int j = 0; j < 4; ++j) pts[j].vtable = k_GridPointVtableTag;
        return;
    }
    if (self->m_nVisibleCellCount != 0) {                              // 0x004d95b3
        memset(self->m_apCellNodeHeads, 0, (size_t)self->m_nVisibleCellCount * 4u); // REP STOSD + STOSB tail
    }
    self->m_nNodePoolCount = 0;                                        // 0x004d95e6
    self->m_nVisibleCellCount = 0;                                     // 0x004d95ec
    self->m_nVisibleLightCount = 0;                                    // 0x004d95f2
    self->m_nActiveMinX = 0x7fff;                                      // 0x004d95f8
    self->m_nActiveMaxX = (int32_t)0xffff8000;                         // 0x004d95fe
    self->m_nActiveMinZ = 0x7fff;                                      // 0x004d9604
    self->m_nActiveMaxZ = (int32_t)0xffff8000;                         // 0x004d960a

    // Ground collect (0x004d9610): skipped when (check-game-mode flag set and
    // gamemode byte +0x16 == 0) or the skip-terrain flag is set.
    if (!((g_bMultiplayerMode_5b8868 != 0 && g_pGameModeState_5b78d0[0x16] == 0)
          || g_bSkipTerrainRender_5b7888 != 0)) {
        GroundVisibleSet_Clear(self->m_groundTileMap.m_visSet);        // 0x004d9635 ECX = mgr+0xddc
        if (self->m_nFrustumMode == 1) {
            SceneVis_RasterizeQuad(self, pts);                         // 0x004d963a/0x004d964a
        } else {
            SceneVis_RasterizeTriangle(self, pts);                     // 0x004d9651/0x004d9658
        }
        GroundVisSet_UpdateLOD(self->m_groundTileMap.m_visSet, self->m_groundTileMap.m_pRows18,
                               (void *)&g_ViewMat_00558e08, g_ViewProjMatrix,
                               self->m_nUnk94, self->m_fUnk98);        // 0x004d965d..0x004d9685 RET 0x14
    }

    // Entity collect (0x004d968a..0x004d9832). EBX holds the sentinel constant,
    // reloaded at 0x004d982b after every iteration (the footprint calls clobber it).
    CSceneEntity *ent = (CSceneEntity *)g_pEntityListHead_574c80;
    while (ent != nullptr) {
        if ((ent->m_nFlags14 & 1) == 0) { ent = ent->pNext; continue; } // 0x004d9698
        if ((g_bMultiplayerMode_5b8868 != 0 && g_pGameModeState_5b78d0[0x16] == 0)
            || g_bSkipTerrainRender_5b7888 != 0) {
            // Special collect mode: only the player entity, into cell 0.
            if (ent == (CSceneEntity *)g_pCameraController_5bde80->targetFortress) {     // 0x004d96c3..c9 CMP ESI,[[0x5bde80]]
                if (self->m_nVisibleCellCount == 0) self->m_nVisibleCellCount = 1; // 0x004d96d7
                CVisibilityRenderNode *node =
                    CSceneVisibilityManager_AllocateRenderNodeInCell(self, 0);     // 0x004d96e1..0x004d96e5
                if (node != nullptr) { node->pObject = ent; node->nType = 1; }     // 0x004d96ee/0x004d96f0
            }
            ent = ent->pNext;                                          // 0x004d971d
            continue;
        }
        uint32_t f2E0 = ent->m_nFlags2E0;                              // 0x004d96fe
        if ((f2E0 & 1) != 0 && (f2E0 & 2) == 0 &&
            ent != (CSceneEntity *)g_pCameraController_5bde80->targetFortress) {   // 0x004d970c..12 CMP ESI,[EDX]
            Fortress_BuildWorldTransform(ent);                         // 0x004d9718
        } else {
            // Axis-aligned footprint (0x004d9724): corners (x, z+/-r), (x+/-r, z),
            // (x+/-r, z+/-r) - eight AddWorldCorner calls, order per the PUSH
            // pairs traced at 0x004d978d..0x004d980b. x/z raw fields first, the
            // +/-r sums/differences as single-rounded floats ([0x50]/[0x54]/[0x8c]/[0x90]).
            float xr = ent->m_fRadius + ent->m_fX;                     // 0x004d9724 FLD r; FADD x
            float zp = ent->m_fZ + ent->m_fRadius;                     // 0x004d9738 -> [0x90]
            float xm = ent->m_fX - ent->m_fRadius;                     // 0x004d974b -> [0x54]
            fp.aCorner[0] = fp.aCorner[1] = fp.aCorner[2] = fp.aCorner[3] = k_CellKeySentinel; // 0x004d976f..
            float zm = ent->m_fZ - ent->m_fRadius;                     // 0x004d9763/0x004d9785 -> [0x8c]
            QuadFootprint_AddWorldCorner(&fp, ent->m_fX, zp);          // 0x004d978d
            QuadFootprint_AddWorldCorner(&fp, ent->m_fX, zm);          // 0x004d97a5
            QuadFootprint_AddWorldCorner(&fp, xr, ent->m_fZ);          // 0x004d97ba
            QuadFootprint_AddWorldCorner(&fp, xm, ent->m_fZ);          // 0x004d97cf
            QuadFootprint_AddWorldCorner(&fp, xr, zp);                 // 0x004d97de
            QuadFootprint_AddWorldCorner(&fp, xm, zm);                 // 0x004d97ed
            QuadFootprint_AddWorldCorner(&fp, xr, zm);                 // 0x004d97fc
            QuadFootprint_AddWorldCorner(&fp, xm, zp);                 // 0x004d980b
            CVisibilityRenderNode *node = SceneVis_AllocNodeForFootprint(self, &fp); // 0x004d9810..0x004d9817
            if (node != nullptr) { node->pObject = ent; node->nType = 1; }           // 0x004d9820/0x004d9822
        }
        ent = ent->pNext;
    }

    // Tail (0x004d9838): same skip condition as the ground block; when it does
    // NOT apply, bin the three object lists into the collected cells.
    if (!((g_bMultiplayerMode_5b8868 != 0 && g_pGameModeState_5b78d0[0x16] == 0)
          || g_bSkipTerrainRender_5b7888 != 0)) {
        SceneVis_BinListIntoCells(self, g_pObjListA_5acc40);           // 0x004d987e..0x004d9887
        SceneVis_BinListIntoCells(self, g_pObjListB_5acc08);           // 0x004d988c..0x004d9895
        SceneVis_BinListIntoCells(self, g_pObjListC_5acbd8);           // 0x004d989a..0x004d98a2
    }
    // 0x004d9857/0x004d98ab: LEA ECX,[ESP+0x58] (the footprint) then CALL 0x004d98d0 -
    // the original really does run the CGridPoint "destructor" on the footprint object,
    // which overwrites its vtable slot with the 0x0053c1c0 tag; kept as-is via a cast.
    GridPoint_Destruct((CGridPoint *)&fp);
    Ehvec_Dtor(pts, 8, 4, (void (__attribute__((thiscall)) *)(void *))GridPoint_Destruct);  // 0x004d9860..0x004d986e RET 0x10
}
RE_REPLACE_SIG(0x004d9160, SceneVis_CullFrustumAndCollect, "sky", "81ec840000");

// ============================================================================
// I15 chunk 2 (reply M029, the scenevis half of it): the twelve cell/footprint
// functions the cull body above calls. Every body was re-read from
// decomp/strat_all.asm in this session; the original stack-slot numbers quoted
// in the comments are the offsets as printed there at the loop/label they belong
// to (i.e. relative to the ESP the code reaches after SUB ESP,n plus the
// register saves), so each comment can be re-checked against the disassembly.
// ============================================================================

// 0x004d98d0 (thiscall ECX=self, RET 0): MOV [ECX],0x0053c1c0; RET. The
// "destructor" only restores the CGridPoint vtable tag; MSVC_VectorDestructElements
// (0x004011a0) runs it over the pts[] array from the cull body (0x004d9860..0x004d986e).
void __attribute__((thiscall)) GridPoint_Destruct(CGridPoint *self) {
    self->vtable = k_GridPointVtableTag;                      // 0x004d98d0 C7 01 C0 C1 53 00
}
RE_REPLACE_SIG(0x004d98d0, GridPoint_Destruct, "sky", "c701c0c153");

// 0x004d98e0 (thiscall ECX=self, RET 8): write the packed world corner into the
// first unset (0x80008000) footprint slot and return straight away; with all four
// slots set nothing is stored (fall-through 0x004d9950). Slot order +0x04 (0x004d98e8),
// +0x08 (0x004d9903), +0x0c (0x004d991e), +0x10 (0x004d9939). The PUSH order at
// 0x004d98f5/0x004d98f6 is [E+8] then [E+4], i.e. stdcall arg1 = fX, arg2 = fZ.
// EAX on exit (T4 self-test 0x004d98e0, fixed 2026-10-31): the packed value just
// written (004d98fc-ff: MOV [ESI+4],EAX then RET), or 0x80008000 from the
// `MOV EAX,0x80008000` at 0x004d98e3 when no slot is empty (never reassigned
// before the RET at 0x004d9951). All 8 in-src callers ignore EAX; the original
// leaves it, so the rebuild returns it.
int32_t __attribute__((thiscall)) QuadFootprint_AddWorldCorner(CQuadFootprint *self, float fX, float fZ) {
    for (int i = 0; i < 4; ++i) {
        int32_t packed;
        if (self->aCorner[i] == k_CellKeySentinel) {
            packed = FK_PackPoint(fX, fZ);                // 0x004d98f7 / 0x004d9912 / 0x004d992d / 0x004d9948
            self->aCorner[i] = packed;                        // 0x004d98fc / 0x004d9917 / 0x004d9932 / 0x004d994d
            return packed;                                    // RET 8 at 0x004d9900 / 0x004d991b / 0x004d9936
        }
    }
    return k_CellKeySentinel;                                 // EAX from 0x004d98e3 (fall-through 0x004d9950)
}
RE_REPLACE_SIG(0x004d98e0, QuadFootprint_AddWorldCorner, "sky", "568bf1b800");

// 0x004d9960 (thiscall, RET 0x14): a pure forwarder. Five PUSHes (0x004d9968..0x004d9978)
// hand the same five arguments to 0x0045d4e0 in the same order; MSVC re-reads each arg
// through a shifting [ESP+0x10] window, which works because every PUSH lands below the
// arg slots (no aliasing), and ECX is never reloaded, so `this` is unchanged.
void __attribute__((thiscall)) GroundVisSet_UpdateLOD(void *self, void *pTileArg, void *p558e08,
        void *p5b7598, uint32_t nArg94, float fArg98) {
    GroundVisibleSet_TransformVisibleTiles(self, pTileArg, p558e08, p5b7598, nArg94, fArg98);  // CALL 0x0045d4e0 @0x004d9979
}
RE_REPLACE_SIG(0x004d9960, GroundVisSet_UpdateLOD, "sky", "8b4424148b");

// vtable+0x04 and +0x08 of the CGridPoint tag 0x0053c1c0 are 0x00485ff0 and 0x00460b20
// (bytes read from the vtable this session). Called on a stack-built CGridPoint at
// 0x004da4e1 / 0x004da4f1: the first returns how many cell keys the point spans, the
// second returns span `i`'s packed key. Both still original, so the call is made
// through the vtable pointer exactly as the asm does.
typedef int32_t (__attribute__((thiscall)) *GridPoint_GetSpanCountFn)(CGridPoint *self);
typedef int32_t (__attribute__((thiscall)) *GridPoint_GetSpanKeyFn)(CGridPoint *self, int32_t i);

// 0x004d9e40 (thiscall ECX=self, RET 0x14; args arg1 = x-out, arg2 = z-out,
// arg3 = diag-flag, arg4/arg5 = the two diagonal-cell coordinates). Bresenham step of
// the ray iterator; the diagonal outputs are dual purpose: in the x-major branch arg5
// gets the OLD cz (before the z step) and arg4 the NEW cx, in the z-major branch arg4
// gets the OLD cx and arg5 the NEW cz. arg4/arg5 are written on every step, arg3 is
// cleared at entry, and the "already at the end" returns (0x004d9e70, 0x004d9ec4)
// leave all five output slots untouched.
int32_t __attribute__((thiscall)) RayIter_StepWithDiagonal(CVisRayIter *self, int32_t *pX, int32_t *pZ,
        int32_t *pDiag, int32_t *pDiagX, int32_t *pDiagZ)
{
    *pDiag = 0;                                       // 0x004d9e45 MOV [EAX(arg3)],0
    if (self->m_nStarted == 0) {                      // 0x004d9e4b
        self->m_nStarted = 1;                         // 0x004d9e52
    } else if (self->m_nAbs2DX > self->m_nAbs2DZ) {   // 0x004d9e64 CMP EDX,ESI; JLE -> z-major
        if (self->m_nCx == self->m_nEndX) return 0;   // 0x004d9e6e..0x004d9e70 (XOR EAX,EAX; RET 0x14)
        if (self->m_nErr >= 0) {                      // 0x004d9e7d JL 0x004d9ea4
            *pDiag = 1;                               // 0x004d9e83
            *pDiagZ = self->m_nCz;                    // 0x004d9e89/0x004d9e8c (arg5 [ESP+0x18])
            self->m_nCz += self->m_nSz;               // 0x004d9e8e..0x004d9e99
            self->m_nErr -= self->m_nAbs2DX;          // 0x004d9e9c..0x004d9ea1
        }
        self->m_nCx += self->m_nSx;                   // 0x004d9ea4..0x004d9eb2
        *pDiagX = self->m_nCx;                        // 0x004d9eb5 (arg4 [ESP+0x14]), also on non-diagonal steps
        self->m_nErr += self->m_nAbs2DZ;              // 0x004d9eb7 + 0x004d9f0e
    } else {
        if (self->m_nCz == self->m_nEndZ) return 0;   // 0x004d9ec2..0x004d9ec4
        if (self->m_nErr >= 0) {                      // 0x004d9ed1 JL 0x004d9ef8
            *pDiag = 1;                               // 0x004d9ed7
            *pDiagX = self->m_nCx;                    // 0x004d9edd/0x004d9ee0 (arg4)
            self->m_nCx += self->m_nSx;               // 0x004d9ee2..0x004d9eed
            self->m_nErr -= self->m_nAbs2DZ;          // 0x004d9ef0..0x004d9ef5
        }
        self->m_nCz += self->m_nSz;                   // 0x004d9ef8..0x004d9f06
        *pDiagZ = self->m_nCz;                        // 0x004d9f09 (arg5)
        self->m_nErr += self->m_nAbs2DX;              // 0x004d9f0b + 0x004d9f0e
    }
    *pX = self->m_nCx;                                // 0x004d9f11..0x004d9f19 (arg1 [ESP+0x8])
    *pZ = self->m_nCz;                                // 0x004d9f1b..0x004d9f27 ([ESP+0x8], slot E+0x8 arg2, after POP ESI)
    return 1;                                         // 0x004d9f22 MOV EAX,1 / RET 0x14
}
RE_REPLACE_SIG(0x004d9e40, RayIter_StepWithDiagonal, "sky", "8b44240c56");

// Shared walk body of the three span iterators in SceneVis_RasterizeQuad
// (0x004d9c69..0x004d9cbf, 0x004d9d0d..0x004d9d64, 0x004d9da5..0x004d9df3) and of the
// single span of SceneVis_RasterizeTriangle (0x004da03b..0x004da08b): activate the
// diagonal cell first (when the step flagged one), then the stepped-into cell.
// The five locals replace the original's disjoint frame slots; every walk site was
// decoded argument-by-argument against decomp/strat_all.asm this session, e.g. the
// RasterizeQuad walk-A block passes outX = [ESP+0x4c], outZ = [ESP+0x30],
// diag = [ESP+0x44], diagX = [ESP+0x40], diagZ = [ESP+0x48] (push order
// 0x004d9c48/0x004d9c4d/0x004d9c52/0x004d9c57/0x004d9c58) and the two ActivateCell
// calls push (diagZ,diagX) @0x004d9c79/0x004d9c7e and (outZ,outX) @0x004d9dcc/0x004d9dcd.
static void RayWalk_ActivateCells(CSceneVisibilityManager *self, CVisRayIter *pIter) {
    int32_t nX = 0, nZ = 0, nDiag = 0, nDiagX = 0, nDiagZ = 0;
    while (RayIter_StepWithDiagonal(pIter, &nX, &nZ, &nDiag, &nDiagX, &nDiagZ) != 0) {
        if (nDiag != 0)
            SceneVis_ActivateCell(self, nDiagX, nDiagZ);
        SceneVis_ActivateCell(self, nX, nZ);
    }
}

// 0x004d9990 (thiscall ECX=self, RET 4, SUB ESP,0x174 + PUSH EBX/EBP/ESI/EDI):
// rasterize a quadrilateral's four edges into the cell grid. Two edge iterators
// (0x004d99c3 Init @ESP+0x7c-ish = L+0x6c from pts[0]->pts[1], 0x004d99e7 the second
// at L+0xa4 from pts[2]->pts[3]) are advanced one cell per row; the row's span is then
// walked (0x004d9c3b Init of the L+0xdc iterator from the two current edge cells), and
// from the second row on two more spans close the strip between this row and the
// previous one (0x004d9cdf Init at L+0x114 from prev-B + cur-A, 0x004d9d77 Init at
// L+0x14c from cur-B + prev-A). The two edge steps are *inlined* copies of
// 0x00496000 (0x004d9a24..0x004d9b19 for edge B, 0x004d9b29..0x004d9c18 for edge A) -
// reproduced here as RE_FUNC calls, which is faithful because both inlined copies
// reach EBX/EBP (resp. ESI/EDI) from the iterator only on the success path
// (0x004d9aff..0x004d9b0d, skipped by the failure jumps 0x004d9a63/0x004d9ab9) and
// derive the done flag as SETZ of the step result (0x004d9b12..0x004d9b19 ->
// [ESP+0x20], 0x004d9c11..0x004d9c18 -> [ESP+0x18]).
void __attribute__((thiscall)) SceneVis_RasterizeQuad(CSceneVisibilityManager *self, const CGridPoint *pPts) {
    CVisRayIter edgeA, edgeB;
    RayIter_Init(&edgeA,                                                 // 0x004d99c3
                 (int32_t)(int16_t)pPts[0].nPackedXZ, pPts[0].nPackedXZ >> 16,
                 (int32_t)(int16_t)pPts[1].nPackedXZ, pPts[1].nPackedXZ >> 16);
    RayIter_Init(&edgeB,                                                 // 0x004d99e7
                 (int32_t)(int16_t)pPts[2].nPackedXZ, pPts[2].nPackedXZ >> 16,
                 (int32_t)(int16_t)pPts[3].nPackedXZ, pPts[3].nPackedXZ >> 16);

    // 0x004d99ec..0x004d9a02: MOV ECX,[self+0x8c] (rowCount), zero the loop state
    // (row counter [ESP+0x1c], done flags [ESP+0x20] edge B / [ESP+0x18] edge A), then
    // JLE 0x004d9e27 = POP EDI/ESI/EBP/EBX; ADD ESP,0x174; RET 4. With rowCount <= 0
    // the loop body NEVER runs - the entry gate is required (0x004d9a02).
    if (self->m_nRowCount <= 0) return;
    int32_t nRow = 0;
    int32_t nDoneB = 0, nDoneA = 0;
    // EBX/EBP = current edge-B cell, ESI/EDI = current edge-A cell; the original seeds
    // all four from the UNINITIALIZED slot [ESP+0x14] (0x004d9a08..0x004d9a14) before
    // any use, which is provably harmless: both first steps take the started==0 emit
    // path (0x004d9a2f, 0x004d9b34) so the registers are reloaded at 0x004d9aff /
    // 0x004d9bfe before the first Init at 0x004d9c30, and the walks that read the
    // carried slots (0x004d9cc0 tests [ESP+0x1c]) are skipped on row 0.
    int32_t nBx = 0, nBz = 0, nAx = 0, nAz = 0;
    int32_t nPrevBx = 0, nPrevBz = 0, nPrevAx = 0, nPrevAz = 0;   // [ESP+0x60]/[ESP+0x68]/[ESP+0x64]/[ESP+0x14]

    for (;;) {
        if (!nDoneB) nDoneB = (RayIter_NextCell(&edgeB, &nBx, &nBz) == 0);   // 0x004d9a18..0x004d9b19
        if (!nDoneA) nDoneA = (RayIter_NextCell(&edgeA, &nAx, &nAz) == 0);   // 0x004d9b1d..0x004d9c18
        if (nDoneB && nDoneA) break;                                         // 0x004d9c1c..0x004d9c2a

        CVisRayIter span0;
        RayIter_Init(&span0, nBx, nBz, nAx, nAz);                            // 0x004d9c30..0x004d9c3b
        RayWalk_ActivateCells(self, &span0);

        if (nRow != 0) {                                        // 0x004d9cc0..0x004d9cc6
            CVisRayIter span1;
            RayIter_Init(&span1, nPrevBx, nPrevBz, nAx, nAz);                  // 0x004d9cd4..0x004d9cdf
            RayWalk_ActivateCells(self, &span1);
            CVisRayIter span2;
            RayIter_Init(&span2, nBx, nBz, nPrevAx, nPrevAz);                  // 0x004d9d6c..0x004d9d77
            RayWalk_ActivateCells(self, &span2);
        }

        nPrevBx = nBx; nPrevBz = nBz; nPrevAx = nAx; nPrevAz = nAz;
        ++nRow;                                                    // INC/CMP vs [EDI+0x8c], then
        if (nRow >= self->m_nRowCount) break;                      // 0x004d9e21 JL 0x004d9a18 back to loop top
    }
}
RE_REPLACE_SIG(0x004d9990, SceneVis_RasterizeQuad, "sky", "81ec740100");

// 0x004d9f30 (thiscall ECX=self, RET 4, SUB ESP,0xdc + PUSH EBX/EBP/ESI/EDI): the
// triangle version. Two edge iterators from vertex 0 to vertices 1 and 2 (Init at
// 0x004d9f7c into the slot block at [ESP+0xb4] and 0x004d9f91 into [ESP+0x7c]); both
// edges are stepped with the real 0x00496000 here (0x004d9fbf, 0x004d9fe0) with the
// done flags derived as NEG/SBB/INC of the result (0x004d9fc4..0x004d9fca -> EDI for
// edge-to-v2, 0x004d9fe5..0x004d9feb -> ESI for edge-to-v1) - that idiom is exactly
// (result == 0). Per row the span between the two edge cells is walked (0x004da010),
// and from the second row on the two strip edges are closed by calling
// SceneVis_RasterizeSpan directly (0x004da0a5 = previous v2 cell -> current v1 cell,
// 0x004da0c0 = current v2 cell -> previous v1 cell; decoded argument-by-argument,
// the carried slots are [ESP+0x3c]/[ESP+0x40]/[ESP+0x34]/[ESP+0x38] written at
// 0x004da0c5..0x004da0ea from the current edge cells).
// The two 0x0053c1c0 tag loops (0x004d9f40..0x004d9f4f writing [ESP+0x44],[ESP+0x4c],
// [ESP+0x54],[ESP+0x5c], and the same at the exit) touch only span-iterator fields
// that RayIter_Init overwrites before every use: not reproduced (see RE_NOTES).
void __attribute__((thiscall)) SceneVis_RasterizeTriangle(CSceneVisibilityManager *self, const CGridPoint *pPts) {
    CVisRayIter edgeTo1, edgeTo2;
    RayIter_Init(&edgeTo1,                                                          // 0x004d9f71..0x004d9f7c
                 (int32_t)(int16_t)pPts[0].nPackedXZ, pPts[0].nPackedXZ >> 16,
                 (int32_t)(int16_t)pPts[1].nPackedXZ, pPts[1].nPackedXZ >> 16);
    RayIter_Init(&edgeTo2,                                                          // 0x004d9f8d..0x004d9f91
                 (int32_t)(int16_t)pPts[0].nPackedXZ, pPts[0].nPackedXZ >> 16,
                 (int32_t)(int16_t)pPts[2].nPackedXZ, pPts[2].nPackedXZ >> 16);

    // 0x004d9f96..0x004d9fa4: MOV EAX,[self+0x8c] (rowCount), zero the flags, then
    // JLE 0x004da0f4 - the exit tag loop (local iterator slots only, see above) and
    // epilogue. With rowCount <= 0 the loop body NEVER runs (entry gate required);
    // the loop bottom only re-tests after each row (INC EBP; CMP EBP,EAX;
    // 0x004da0ee JL 0x004d9faa).
    if (self->m_nRowCount <= 0) return;
    int32_t nDone2 = 0, nDone1 = 0, nRow = 0;      // EDI, ESI, EBP (XOR-ed @0x004d9f9c..0x004d9fa0)
    int32_t nC2x = 0, nC2z = 0;                    // [ESP+0x18], [ESP+0x10]
    int32_t nC1x = 0, nC1z = 0;                    // [ESP+0x14], [ESP+0x1c]
    int32_t nP1x = 0, nP2x = 0, nP2z = 0, nP1z = 0; // [ESP+0x3c], [ESP+0x40], [ESP+0x34], [ESP+0x38]

    for (;;) {
        if (!nDone2) nDone2 = (RayIter_NextCell(&edgeTo2, &nC2x, &nC2z) == 0);   // 0x004d9faa..0x004d9fca
        if (!nDone1) nDone1 = (RayIter_NextCell(&edgeTo1, &nC1x, &nC1z) == 0);   // 0x004d9fcb..0x004d9feb
        if (nDone2 && nDone1) break;                                             // 0x004d9fec..0x004d9ff2

        CVisRayIter span;
        RayIter_Init(&span, nC2x, nC2z, nC1x, nC1z);                             // 0x004da004..0x004da010
        RayWalk_ActivateCells(self, &span);

        if (nRow != 0) {                                        // 0x004da08b..0x004da08d
            SceneVis_RasterizeSpan(self, nP2x, nP2z, nC1x, nC1z);                // 0x004da09b..0x004da0a5
            SceneVis_RasterizeSpan(self, nC2x, nC2z, nP1x, nP1z);                // 0x004da0b6..0x004da0c0
        }
        nP1x = nC1x; nP2x = nC2x; nP2z = nC2z; nP1z = nC1z;                     // 0x004da0c5..0x004da0ea
        ++nRow;
        if (nRow >= self->m_nRowCount) break;                   // 0x004da0d5/0x004da0e3..0x004da0ee
    }
}
RE_REPLACE_SIG(0x004d9f30, SceneVis_RasterizeTriangle, "sky", "81ecdc0000");

// 0x004da120 (thiscall ECX=self, RET 0x10): Bresenham line between two cell
// coordinates. The whole iterator (frame slots [ESP+0x28]..[ESP+0x44] plus the
// [ESP+0x4c] slot that aliases arg1) is built inline here, and the diagonal cell is
// activated by an *inlined copy* of SceneVis_ActivateCell's core (0x004da260..0x004da323);
// that copy was compared against 0x004da5b0 instruction-by-instruction this session
// (same strict bounds vs +0x10/+0x18/+0x14/+0x1c, same stamp test on
// m_ppCellGrid[z-m_nMinZ][x-m_nMinX], same +0x9c/+0xa4/+0xa0/+0xa8 min/max update,
// same m_nVisibleCellCount < 0x190 gate, same CALL of the prop binning 0x004da7d0,
// same gate on g_bNoPropBinning_005e244c, same tile marking through +0xd78) so the
// diagonal cell is handled by calling the rebuilt function instead.
// Note the "already at the end" early returns (0x004da24f / 0x004da2b5 area) exit the
// function without activating the end cell.
void __attribute__((thiscall)) SceneVis_RasterizeSpan(CSceneVisibilityManager *self,
        int32_t x0, int32_t z0, int32_t x1, int32_t z1)
{
    const int32_t nDx = x1 - x0;
    const int32_t nDz = z1 - z0;
    const int32_t nAdX = (nDx < 0) ? -nDx : nDx;
    const int32_t nAdZ = (nDz < 0) ? -nDz : nDz;
    int32_t nStepX = (nDx < 0) ? -1 : 1;                       // 0x004da181..0x004da189 (CDQ/XOR/SUB)
    int32_t nStepZ = (nDz < 0) ? -1 : 1;
    const int32_t n2Dx = nAdX * 2;                             // [ESP+0x28]/[ESP+0x2c]
    const int32_t n2Dz = nAdZ * 2;
    int32_t nErr = (n2Dx > n2Dz) ? (n2Dz - nAdX) : (n2Dx - nAdZ);   // 0x004da148..0x004da167
    int32_t nCx = x0, nCz = z0, nStarted = 0;                  // [ESP+0x3c], [ESP+0x40], [ESP+0x44]

    for (;;) {
        // [+0x4c] (the arg1 slot, reused as a local from 0x004da1c7 on) = diag flag,
        // [+0x3c]/[+0x40] hold the current cell, [+0x44] the "started" flag.
        int32_t nDiag = 0, nDiagX = 0, nDiagZ = 0;
        if (nStarted == 0) {                                   // 0x004da1cf..0x004da1db
            nStarted = 1;
        } else if (n2Dx > n2Dz) {                              // 0x004da1e0 JLE -> z-major
            if (nCx == x1) return;                             // 0x004da1e6..0x004da1ee (against the arg3 slot)
            if (nErr >= 0) {
                nDiag = 1; nDiagX = nCx + nStepX; nDiagZ = nCz;   // NEW cx with the OLD cz
                nCz += nStepZ;
                nErr -= n2Dx;
            }
            nCx += nStepX;
            nErr += n2Dz;
        } else {
            if (nCz == z1) return;
            if (nErr >= 0) {
                nDiag = 1; nDiagX = nCx; nDiagZ = nCz + nStepZ;   // OLD cx with the NEW cz
                nCx += nStepX;
                nErr -= n2Dz;
            }
            nCz += nStepZ;
            nErr += n2Dx;
        }
        if (nDiag != 0)                                        // 0x004da260..0x004da323: the inlined
            SceneVis_ActivateCell(self, nDiagX, nDiagZ);       // ActivateCell core (see the note above)
        SceneVis_ActivateCell(self, nCx, nCz);                 // 0x004da337 CALL 0x004da5b0 (main cell)
    }
}
RE_REPLACE_SIG(0x004da120, SceneVis_RasterizeSpan, "sky", "83ec38538b");

// 0x004da360 (thiscall ECX=tileMap, RET 0xc): mark one tile of the ground visible
// set unless mode 2 is active ([ECX+0xc4] test @0x004da368) and the coordinate is
// inside [+0x00,+0x08) x [+0x04,+0x0c); the ground-set "this" is the tile map +0x64
// (ADD ECX,0x64 @0x004da398) and the coordinates are passed relative to the minima.
void __attribute__((thiscall)) GroundTileMap_MarkTileVisible(CGroundTileMap *self, int32_t x, int32_t z, int32_t flag) {
    if (self->m_nMarkMode == 2) return;                        // 0x004da36c JZ 0x004da3a0
    if (x < self->m_nMinX || x >= self->m_nMaxX) return;       // 0x004da374/0x004da37b
    if (z < self->m_nMinZ || z >= self->m_nMaxZ) return;       // 0x004da384/0x004da38b
    GroundVisibleSet_AddTileCoord(self->m_visSet, x - self->m_nMinX, z - self->m_nMinZ, flag);  // 0x004da393..0x004da39b
}
RE_REPLACE_SIG(0x004da360, GroundTileMap_MarkTileVisible, "sky", "8b81c40000");

// 0x004da3b0 (thiscall ECX=self, RET 8): m_ppCellGrid[z - m_nMinZ] + (x - m_nMinX).
// No bounds check at all - the callers (0x004da5b0, 0x004da3e0) test the grid bounds
// themselves before using the result.
CVisCell *__attribute__((thiscall)) SceneVis_GetCell(CSceneVisibilityManager *self, int32_t x, int32_t z) {
    return &self->m_ppCellGrid[z - self->m_nMinZ][x - self->m_nMinX];  // 0x004da3b8..0x004da3cb
}
RE_REPLACE_SIG(0x004da3b0, SceneVis_GetCell, "sky", "8b4424088b");

// 0x004da5b0 (thiscall ECX=self, RET 8): activate one cell of the view grid for the
// current frame stamp. Strict (exclusive on both sides) bounds against +0x10/+0x18 and
// +0x14/+0x1c, then the stamp test, the 400-cell cap, the stamp store, the
// +0x9c/+0xa4/+0xa0/+0xa8 bounds growth, cell->m_nIndex = m_nVisibleCellCount++, and
// (unless g_bNoPropBinning_005e244c) the static-prop binning for this cell - the body
// from 0x004da693 to 0x004da780 is an inlined copy of 0x004da7d0 (compared
// instruction-by-instruction this session: same key, same search, same
// flags/stamp/light/pool-node loop, and its "record found" path ends in the same tile
// marking), so the call below stands in for it. The tile marking at 0x004da786..0x004da7c1
// is likewise an inlined copy of GroundTileMap_MarkTileVisible (mode test + bounds +
// relative coordinates + flag 1).
void __attribute__((thiscall)) SceneVis_ActivateCell(CSceneVisibilityManager *self, int32_t x, int32_t z) {
    if (x <= self->m_nMinX || x >= self->m_nMaxX) return;      // 0x004da5ba..0x004da5c8
    if (z <= self->m_nMinZ || z >= self->m_nMaxZ) return;      // 0x004da5ce..0x004da5e0
    const int32_t nStamp = g_nVisFrameStamp_5bd92c;            // 0x004da5e6
    CVisCell *pCell = &self->m_ppCellGrid[z - self->m_nMinZ][x - self->m_nMinX];  // 0x004da5ee..0x004da5fc
    if (pCell->m_nStamp == (int16_t)nStamp) return;            // 0x004da602 JZ (CMP of the sign-extended word)
    if (self->m_nVisibleCellCount >= 400) return;              // 0x004da605 JGE (0x190)
    pCell->m_nStamp = (int16_t)nStamp;                         // 0x004da615
    if (x < self->m_nActiveMinX) self->m_nActiveMinX = x;      // 0x004da618..0x004da642 (+0xa0/+0xa4/+0xa8 too)
    if (x > self->m_nActiveMaxX) self->m_nActiveMaxX = x;
    if (z < self->m_nActiveMinZ) self->m_nActiveMinZ = z;
    if (z > self->m_nActiveMaxZ) self->m_nActiveMaxZ = z;
    pCell->m_nIndex = (uint16_t)self->m_nVisibleCellCount;     // 0x004da658/0x004da661
    const uint32_t nCellIndex = pCell->m_nIndex;               // 0x004da680 MOV DI,word ptr [EAX+0x2]
    self->m_nVisibleCellCount = self->m_nVisibleCellCount + 1; // 0x004da665..0x004da672
    if (g_bNoPropBinning_5e244c == 0)                          // 0x004da678/0x004da68d
        SceneVis_BinStaticPropsForCell(self, x, z, nCellIndex);
    GroundTileMap_MarkTileVisible(&self->m_groundTileMap, x, z, 1);   // 0x004da786..0x004da7c1 (inlined)
}
RE_REPLACE_SIG(0x004da5b0, SceneVis_ActivateCell, "sky", "53558b6c24");

// 0x004da7d0 (thiscall ECX=self, RET 0xc): queue the static props of one grid cell.
// key = (z << 16) | (x & 0xffff) (0x004da7d0..0x004da7e1); the search at
// 0x004da7f3..0x004da836 is an inlined copy of CStaticPropCellMap_BinarySearchCell
// (0x004dae50, rebuilt above) over 12-byte records of the CDynArray at +0x2c - same
// NULL guards, same mid = (low+high)>>1, same signed compare - so the call below
// replaces it. Items are walked DOWN from index nCount-1 (0x004da861 LEA EDI,[EAX+EDX*4]
// then 0x004da90a/0x004da90d SUB EDI,4 / DEC EBX), and there is NO pool-cap test in
// this loop (unlike the callers, which compare +0x6ac with 0x80).
void __attribute__((thiscall)) SceneVis_BinStaticPropsForCell(CSceneVisibilityManager *self,
        int32_t x, int32_t z, uint32_t nCellIndex)
{
    if (g_bNoPropBinning_5e244c != 0) return;                  // 0x004da7e3/0x004da7ed
    const int32_t nKey = (int32_t)(((uint32_t)z << 16) | ((uint32_t)x & 0xffffu));
    CStaticPropCell *pRec = (CStaticPropCell *)CStaticPropCellMap_BinarySearchCell(
        (CStaticPropCellMap *)&self->m_pPropCellArray, nKey);
    if (pRec == nullptr) return;                               // 0x004da838..0x004da83a (the [ESP+0x18] load at
                                                               // 0x004da83c feeds EDX only on this dead path)
    int32_t nCount = pRec->nCount - 1;                         // 0x004da842 + 0x004da856 DEC
    if (nCount < 0) return;                                    // 0x004da857 JS
    void **ppItems = pRec->ppItems;                            // 0x004da845
    if (ppItems == nullptr) return;                            // 0x004da848/0x004da84a JZ
    const int32_t nStamp = g_nVisFrameStamp_5bd92c;            // 0x004da850

    for (int32_t i = nCount; i >= 0; --i) {                    // 0x004da867..0x004da90e
        CStaticProp *pProp = (CStaticProp *)ppItems[i];
        if ((pProp->m_nFlags168 & 1) != 0) continue;           // 0x004da869/0x004da870
        if (pProp->m_nStamp138 == nStamp) continue;            // 0x004da876/0x004da87c
        pProp->m_nStamp138 = nStamp;                           // 0x004da882
        if (g_bDisableSceneLights_5bc1fc == 0) {               // 0x004da888..0x004da88f
            void *pLight = pProp->m_pLight1AC;                 // 0x004da893
            if (pLight != nullptr && self->m_nVisibleLightCount < 0x20) {   // 0x004da899..0x004da8a6
                self->m_apVisibleLights[self->m_nVisibleLightCount] =
                    (CVisibilityLightObject *)pLight;          // 0x004da8a8
                self->m_nVisibleLightCount = self->m_nVisibleLightCount + 1; // 0x004da8af..0x004da8b6
            }
        }
        // 0x004da8bc..0x004da8e7: inlined copy of CSceneVisibilityManager_AllocateRenderNodeInCell
        // (0x004daa10, rebuilt above) - same head/pool/count sequence. The re-read at
        // 0x004da8f1 can never be NULL, and nType 3 / pObject = prop + 0x50 are only
        // written behind that always-true test (0x004da8fa).
        CVisibilityRenderNode *pNode =
            CSceneVisibilityManager_AllocateRenderNodeInCell(self, (int32_t)nCellIndex);
        pNode->nType = 3;                                      // 0x004da8fe
        pNode->pObject = &pProp->m_inst50[0];                  // 0x004da8fc/0x004da905 ADD EDX,0x50
    }
}
RE_REPLACE_SIG(0x004da7d0, SceneVis_BinStaticPropsForCell, "sky", "8b44240453");

// 0x004da3e0 (thiscall ECX=self, RET 4): bin one linked list of projectiles/effects
// into the already-activated cells. For each node the position (+0x16c/+0x170/+0x174)
// is transformed by the parent matrix at +0x50 when there is one; the x87 sequence
// 0x004da41f..0x004da476 (ST0 stack walked this session) computes
//   X = ((x*m[0x00] + y*m[0x10]) + z*m[0x20]) + m[0x30]
//   Z = ((y*m[0x18] + x*m[0x08]) + z*m[0x28]) + m[0x38]
// with every product held exactly in the FP stack and only the two FSTPs rounding to
// float, so the intermediates are modelled as long double (same idiom as
// SceneVis_PackGroundRay above). The stack CGridPoint built at 0x004da3ed (vtable tag
// 0x0053c1c0, key at [ESP+0x18]) then drives the two virtuals: vtable+4 = "how many
// cell keys", vtable+8 = "key of span i"; at most ONE cell per list node is binned
// (the found path jumps straight to the 0x004da549 stores and then to the next node),
// the node gets nType 2, and the span count is re-fetched before every loop test
// (0x004da537..0x004da546).
void __attribute__((thiscall)) SceneVis_BinListIntoCells(CSceneVisibilityManager *self, CProjectileOrEffect *pListHead) {
    CGridPoint gp;
    gp.vtable = k_GridPointVtableTag;                          // 0x004da3ed

    for (CProjectileOrEffect *pNode = pListHead; pNode != nullptr; pNode = pNode->next) {  // 0x004da552
        float fX, fZ;
        const float *pM = pNode->parentMatrix;                 // 0x004da402 MOV EAX,[EBX+0x50]
        if (pM == nullptr) {
            fX = pNode->pos.x;                                 // 0x004da409 (raw dword copy of +0x16c)
            fZ = pNode->pos.z;                                 // 0x004da40f (+0x174)
        } else {
            const float fPx = pNode->pos.x, fPy = pNode->pos.y, fPz = pNode->pos.z;  // 0x004da428/0x004da435/0x004da454
            // pM is float*, so the matrix element index is the byte offset / 4:
            // X uses +0x00,+0x10,+0x20,+0x30 and Z uses +0x18,+0x08,+0x28,+0x38.
            const long double fXw = (long double)fPx * pM[0x00 / 4] + (long double)fPy * pM[0x10 / 4];
            const long double fXy = fXw + (long double)fPz * pM[0x20 / 4];
            fX = (float)(fXy + pM[0x30 / 4]);                   // the single rounding = the FSTP
            const long double fZw = (long double)fPy * pM[0x18 / 4] + (long double)fPx * pM[0x08 / 4];
            const long double fZy = fZw + (long double)fPz * pM[0x28 / 4];
            fZ = (float)(fZy + pM[0x38 / 4]);
        }
        const int32_t nKey = FK_PackPoint(fX, fZ);         // 0x004da485..0x004da48a
        gp.nPackedXZ = nKey;                                   // 0x004da495
        const int32_t nCx = (int32_t)(int16_t)nKey, nCz = nKey >> 16;   // 0x004da499/0x004da49c
        if (nCx < self->m_nActiveMinX || nCx > self->m_nActiveMaxX ||   // 0x004da49f..0x004da4c5
            nCz < self->m_nActiveMinZ || nCz > self->m_nActiveMaxZ) continue;
        if (self->m_nNodePoolCount == 0x80) continue;          // 0x004da4cb/0x004da4d5 - equality, not >=,
                                                               // so a count above 0x80 is NOT caught here

        CVisibilityRenderNode *pOutNode = nullptr;
        const GridPoint_GetSpanCountFn pfnCount =
            (GridPoint_GetSpanCountFn)((void ***)&gp)[0][1];    // CALL [EDX+0x4] @0x004da4e1
        const GridPoint_GetSpanKeyFn pfnKey =
            (GridPoint_GetSpanKeyFn)((void ***)&gp)[0][2];      // CALL [EDX+0x8] @0x004da4f1
        int32_t nSpans = pfnCount(&gp);
        if (nSpans > 0) {                                      // 0x004da4e6 JLE 0x004da547
            for (int32_t i = 0; ; ++i) {
                const int32_t nSpanKey = pfnKey(&gp, i);
                const int32_t nSx = (int32_t)(int16_t)nSpanKey, nSz = nSpanKey >> 16;  // 0x004da4fa/0x004da4fd
                if (nSx >= self->m_nActiveMinX && nSx <= self->m_nActiveMaxX &&
                    nSz >= self->m_nActiveMinZ && nSz <= self->m_nActiveMaxZ) {
                    CVisCell *pCell = &self->m_ppCellGrid[nSz - self->m_nMinZ][nSx - self->m_nMinX]; // 0x004da51c..0x004da52a
                    if (pCell->m_nStamp == (int16_t)g_nVisFrameStamp_5bd92c) {         // 0x004da52d..0x004da535
                        // 0x004da566..0x004da5a1: inlined copy of 0x004daa10 again,
                        // index taken from the matched cell's +0x02 word (0x004da568).
                        pOutNode = CSceneVisibilityManager_AllocateRenderNodeInCell(self, pCell->m_nIndex);
                        break;                                                     // straight to 0x004da549
                    }
                }
                nSpans = pfnCount(&gp);                        // 0x004da537..0x004da540 (re-fetched)
                if (i + 1 >= nSpans) break;                    // 0x004da543 INC EDI / CMP EDI,EAX / JL
            }
        }
        if (pOutNode != nullptr) {                             // 0x004da547..0x004da54f (EAX = 0 on the
            pOutNode->pObject = pNode;                         // no-bin paths, so the stores are skipped)
            pOutNode->nType = 2;
        }
    }
}
RE_REPLACE_SIG(0x004da3e0, SceneVis_BinListIntoCells, "sky", "83ec0c538b");

// ============================================================================
// I15 chunk 3 (reply M029, last function of M029). Body re-verified
// instruction-by-instruction against decomp/strat_all.asm in session 41
// (2026-10-28); the fnctx asm dump of 0x004da930 was read this session.
// ============================================================================

// 0x004da930 (thiscall ECX=self, stack arg = footprint pointer at [ESP+0x14] after
// the 4 register PUSHes, RET 4): give the entity's quad footprint a render node in
// the first already-active cell it touches. The footprint is used through its own
// vtable (0x0053c200 tag): slot +4 = "how many cell keys", slot +8 = "key of span i"
// (same pair as the CGridPoint virtuals in SceneVis_BinListIntoCells above).
// Walk spans from 0, re-fetching the span count before every loop test
// (0x004da9a9..0x004da9b3: INC EBX / CALL [EDX+4] / CMP EBX,EAX / JL). A span is
// taken when it lies inside the ACTIVE bounds +0x9c/+0xa4/+0xa0/+0xa8 (inclusive,
// JL/JG) and its cell (rows[z - m_nMinZ][x - m_nMinX], 0x004da98b..0x004da99b) has
// m_nStamp == (int16)g_nVisFrameStamp_5bd92c (CMP word / JZ 0x004da9be). The push at
// 0x004da9be..0x004da9ff is an inlined copy of
// CSceneVisibilityManager_AllocateRenderNodeInCell (0x004daa10, rebuilt at the top
// of this file) - identical head/pool/count/reload sequence, and like the other
// inlined copies it does NOT re-test the cap: the entry guard
// 0x004da936 CMP dword [ESI+0x6ac],0x80 / JZ 0x004daa07 (equality again, so a count
// already past 0x80 passes through) is the only check. Returns the new node pointer
// (caller at 0x004d9820/0x004d9822 fills pObject/nType) or 0.
CVisibilityRenderNode *__attribute__((thiscall)) SceneVis_AllocNodeForFootprint(
        CSceneVisibilityManager *self, CQuadFootprint *pFootprint)
{
    if (self->m_nNodePoolCount == 0x80) return nullptr;        // 0x004da936/0x004da940
    const GridPoint_GetSpanCountFn pfnCount =
        (GridPoint_GetSpanCountFn)((void ***)pFootprint)[0][1]; // 0x004da94e MOV EAX,[EDI] / 0x004da950 CALL [EAX+4]
    const GridPoint_GetSpanKeyFn pfnKey =
        (GridPoint_GetSpanKeyFn)((void ***)pFootprint)[0][2];   // 0x004da95b/0x004da95d PUSH i / 0x004da960 CALL [EDX+8]
    int32_t nSpans = pfnCount((CGridPoint *)pFootprint);
    if (nSpans <= 0) return nullptr;                           // 0x004da953 TEST EAX,EAX / 0x004da955 JLE 0x004daa07
    for (int32_t i = 0; ; ++i) {
        const int32_t nKey = pfnKey((CGridPoint *)pFootprint, i);
        const int32_t nX = (int32_t)(int16_t)nKey, nZ = nKey >> 16;    // 0x004da969 MOVSX ECX,AX / 0x004da96c SAR EAX,0x10
        if (nX >= self->m_nActiveMinX && nX <= self->m_nActiveMaxX &&  // 0x004da96f..0x004da989
            nZ >= self->m_nActiveMinZ && nZ <= self->m_nActiveMaxZ) {
            CVisCell *pCell =
                &self->m_ppCellGrid[nZ - self->m_nMinZ][nX - self->m_nMinX];  // 0x004da98b..0x004da99b
            if (pCell->m_nStamp == (int16_t)g_nVisFrameStamp_5bd92c)   // 0x004da99e MOV ECX,[0x5bd92c] / 0x004da9a4 / 0x004da9a7 JZ
                return CSceneVisibilityManager_AllocateRenderNodeInCell(self, pCell->m_nIndex); // 0x004da9be..0x004daa04
        }
        nSpans = pfnCount((CGridPoint *)pFootprint);           // 0x004da9a9..0x004da9b1 (re-fetched)
        if (i + 1 >= nSpans) return nullptr;                   // 0x004da9ad INC EBX / 0x004da9b1 CMP / 0x004da9b3 JL 0x004da95b
    }
}
RE_REPLACE_SIG(0x004da930, SceneVis_AllocNodeForFootprint, "sky", "5355568bf1");
