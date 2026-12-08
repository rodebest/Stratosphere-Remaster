// Stratosphere rebuild - self-tests for src/game/renderqueue.cpp (Milestone I77, M059b
// chunks 1+2: PREP P059a/P059b/P059c + 0x004cbf70). Two rebuilt functions are testable;
// the rest need the filesystem/DirectX/CRT heap and are annotated:
// RE_SELFTEST_SKIP(0x004cae90): loads an image file (File_ResolveAssetPath via the VFS
//   file manager, Image_Load) and creates/queries DirectDraw + Direct3D objects.
// RE_SELFTEST_SKIP(0x004cbb80): crt_free's the cookie block + DeleteMatrix through the
//   Direct3D device COM vtable (+0x48) - CRT heap and COM.
// RE_SELFTEST_SKIP(0x004cbe30): destructor over a heap-built CModelAsset graph:
//   crt_free/Ehvec_Dtor + execute-buffer Release on live COM objects.
// RE_SELFTEST_SKIP(0x004cbfb0): Mem_Alloc/String_Duplicate + CreateMaterial/SetMaterial/
//   GetHandle on the live D3D objects 0x005fd488/0x005fd48c.
// RE_SELFTEST_SKIP(0x004cc110): frees heap-built model assets (crt_free + the deleting
//   destructors) and walks the 0x005be078 CPtrList.
// RE_SELFTEST_SKIP(0x004cc540): opens real .geo/.mat/.unt streams through the VFS file
//   manager (0x005eaec0), drives them through the stream vtable and pops
//   Stratosphere_FatalErrorBox on every error path - no headless differential input.
// M060b chunk (I78, PREP P060a/P060b) additions: two tests below (0x004d0290,
// 0x004d0990). Not testable (D3D/world state; asm-checked in renderqueue.cpp instead):
// RE_SELFTEST_SKIP(0x004d0b80): Clear on the live Direct3D viewport object [0x005fd494].
// RE_SELFTEST_SKIP(0x004d0bd0): walks the live editor layer lists (0x004578f0/0x00457930)
//   and the world/fog/terrain objects 0x005be600 / 0x005e236c.
// RE_SELFTEST_SKIP(0x004d0dd0): live D3D device/execute buffers/materials + unrebuilt
//   callees 0x004d1590 / 0x004d1560.
// M060b chunk (I78, PREP P060c/P060d) additions: two tests below (0x004d1560,
// 0x004d1590). Not testable (asm-checked or fast-path audit in renderqueue.cpp
// section 4 instead):
// RE_SELFTEST_SKIP(0x004d1740): calls the whole hierarchical renderer 0x004d0dd0
//   (live D3D device / execute buffers / materials).
// RE_SELFTEST_SKIP(0x004d19b0): IDirect3DDevice::GetCaps (vtable +0x10) on a live device.
// RE_SELFTEST_SKIP(0x004d1a50): execute-buffer + material Release (vtable +0x08) on live COM.
// RE_SELFTEST_SKIP(0x004d1ab0): BuildExecuteBuffer 0x004d24d0 needs a live D3D device.
// RE_SELFTEST_SKIP(0x004d1b00): IDirect3DDevice::DeleteMatrix (vtable +0x48) on live COM.
// RE_SELFTEST_SKIP(0x004d1b30): ProjectShadowVerticesToTerrain 0x004d1f60 + device
//   Execute (vtable +0x20) on live D3D.

#include "../core/selftest.h"
#include <stdint.h>
#include <stddef.h>
#include "../data/globals.h"

// Must match renderqueue.cpp's SAnimTexPatchNode (0x10; st files keep their own copies,
// st_explore_render.cpp precedent).
struct SAnimTexPatchNodeT {
    uint32_t            unk_00; // +0x00
    uint32_t            unk_04; // +0x04
    uint32_t            unk_08; // +0x08
    SAnimTexPatchNodeT *pNext;  // +0x0c
};
static_assert(sizeof(SAnimTexPatchNodeT) == 0x10, "SAnimTexPatchNodeT");

// 0x004cbc90 SAnimTexPatchNode_ScalarDeletingDestructor: thiscall(ECX = node), stack =
// flags (byte at [ESP+0x8] read, RET 4), returns this. Asm read THIS session
// (asm.py 0x004cbc90): 004cbc93 MOV ECX,[ESI+0xc] / 004cbc96 TEST / 004cbc98 JZ, else
// 004cbc9a PUSH 1; 004cbc9c CALL 0x004cbc90 (the recursion ALWAYS passes flag 1, so
// every chain node before the tail takes the free leg); 004cbca1 MOV AL,[ESP+0x8], the
// four zero stores 004cbca5-cbbc, 004cbca8 TEST AL,1 / 004cbcc2 JZ skip, else 004cbcc4
// PUSH ESI; 004cbcc5 CALL 0x00523220 (Mem_Free); 004cbccd MOV EAX,ESI; RET 4.
// M145-41 (row t3_s0818_renderqueue): claim TRUE - the old body forced pNext = 0 and
// flags & ~1, so BOTH the recursion (004cbc98-9c) and the free leg (004cbcc2-cc5)
// never ran. New (0x00427430 M145-3 recipe, st_d3dapp.cpp:1787): flags bit 0 random;
// self = crt_malloc block in the bit-0 cases (freed BY THE BODY, SmartHeap block
// ignored), st.buf block otherwise (EAX == self compared); chainArm 1 = heap chain
// node (legit Mem_Free through the recursion's flag-1), chainArm 2 = st.buf chain
// node: the 1998 SmartHeap free of a non-heap address faults INSIDE the recursion
// after that node's four zero stores ran, so the zeroed chain buffer is the
// observable and a rebuild that skips the recursion leaves the random fill -> FAIL.
RE_SELFTEST(0x004cbc90, "SAnimTexPatchNode_ScalarDeletingDestructor", 160)
{
    typedef void *(__attribute__((thiscall)) * Fn)(SAnimTexPatchNodeT *, uint32_t);
    st.ignore(0x0056f920, 0x400);              // SmartHeap control block (Q52)
    uint32_t flags = st.rand();                // bit 0 decides the free leg (004cbca8)
    int chainArm = (int)st.range(0, 2);        // 0 none / 1 heap node / 2 st.buf node
    SAnimTexPatchNodeT *chain = NULL;
    if (flags & 1u) {
        SAnimTexPatchNodeT *a =
            (SAnimTexPatchNodeT *)crt_malloc(sizeof(SAnimTexPatchNodeT));
        st.ret(a != NULL);                     // heap value only as bool
        if (a) {
            if (chainArm == 1) {
                chain = (SAnimTexPatchNodeT *)crt_malloc(sizeof(SAnimTexPatchNodeT));
                if (chain) chain->pNext = 0;
            } else if (chainArm == 2) {
                chain = (SAnimTexPatchNodeT *)st.buf(1, sizeof(SAnimTexPatchNodeT));
                st.fill(chain, sizeof(SAnimTexPatchNodeT));
                chain->pNext = 0;              // stop the recursion at this node
            }
            a->pNext = chain;
            st.call<Fn>(a, flags);
        }
    } else {
        SAnimTexPatchNodeT *a =
            (SAnimTexPatchNodeT *)st.buf(0, sizeof(SAnimTexPatchNodeT));
        st.fill(a, sizeof(SAnimTexPatchNodeT));
        if (chainArm == 1) {
            chain = (SAnimTexPatchNodeT *)crt_malloc(sizeof(SAnimTexPatchNodeT));
            if (chain) chain->pNext = 0;
        } else if (chainArm == 2) {
            chain = (SAnimTexPatchNodeT *)st.buf(1, sizeof(SAnimTexPatchNodeT));
            st.fill(chain, sizeof(SAnimTexPatchNodeT));
            chain->pNext = 0;
        }
        a->pNext = chain;
        st.ret(st.call<Fn>(a, flags) == (void *)a);   // EAX = thisPtr (004cbccd)
    }
}

// 0x004cbf70 ModelRegistry_RegisterModelEntry: fastcall(ECX = table base of the
// 0x20-byte rows, EDX = the +0x04 value, 6 stack args, RET 0x18). The body only
// writes +0x04..+0x1c of row [stack arg 1] of the table buffer (index range kept
// inside 8 random-filled rows; the +0x00 dword must stay untouched), so the two
// sides are compared fully by the st.buf table. No return value recorded: the
// original never sets EAX. Struct mirrors the canonical ModelRegistryEntry
// (renderqueue.cpp section 2 / explore.cpp:3776); st files keep their own copy.
struct ModelRegistryEntryT {
    uint32_t unk_00;  // +0x00 asset (not written here)
    uint32_t field04; // +0x04 (EDX)
    int32_t  index;   // +0x08 (stack arg 1, the row index)
    uint32_t field0c; // +0x0c (stack arg 2)
    uint32_t field10; // +0x10 (stack arg 3)
    uint32_t field14; // +0x14 (stack arg 4)
    uint32_t field18; // +0x18 (stack arg 5)
    uint32_t field1c; // +0x1c (stack arg 6)
};
static_assert(sizeof(ModelRegistryEntryT) == 0x20, "ModelRegistryEntryT");

RE_SELFTEST(0x004cbf70, "ModelRegistry_RegisterModelEntry", 200)
{
    typedef void (__attribute__((fastcall)) *Fn)(ModelRegistryEntryT *, uint32_t, int32_t,
                                                 uint32_t, uint32_t, uint32_t, uint32_t, uint32_t);
    ModelRegistryEntryT *tbl =
        (ModelRegistryEntryT *)st.buf(0, 8 * sizeof(ModelRegistryEntryT));
    st.fill(tbl, 8 * sizeof(ModelRegistryEntryT));
    int32_t idx = (int32_t)st.range(0, 7);
    uint32_t v04 = st.rand(), v0c = st.rand(), v10 = st.rand();
    uint32_t v14 = st.rand(), v18 = st.rand(), v1c = st.rand();
    st.call<Fn>(tbl, v04, idx, v0c, v10, v14, v18, v1c);
}

// M060b chunk (I78). Local struct copies mirror renderqueue.cpp's CModelAsset /
// CModelInstance (st files keep their own copies; layout per the 0x004d0990 asm).
#pragma pack(push, 2)
struct CModelAssetT {
    uint8_t  unk_00[4];               // +0x00
    int16_t  nLODCategory;            // +0x04
    int16_t  nDamageStates;           // +0x06
    int16_t  nNumLODs;                // +0x08
    float    fAnimFrameDuration;      // +0x0A
    float    matWorldCopy[16];        // +0x0E
    int32_t *paGroupCounts;           // +0x4E
    void   **ppGroups;                // +0x52
};
#pragma pack(pop)
static_assert(sizeof(CModelAssetT) == 0x56, "CModelAssetT");

struct CModelInstanceT {
    float       matLocal[16];         // +0x00
    float      *pParentMatrix;        // +0x40
    float       matWorld[16];         // +0x44
    int8_t      damageLevel;          // +0x84
    uint8_t     unk_85[11];           // +0x85
    CModelAssetT *model_asset;        // +0x90
    float       animTimes[17];        // +0x94
    uint32_t    unk_d8;               // +0xD8
    float       fRadius;              // +0xDC
    float       fRadiusSq;            // +0xE0
    uint32_t    unk_e4;               // +0xE4
    uint32_t    unk_e8;               // +0xE8
    float      *cached_model_verts;   // +0xEC
    int32_t     cached_vert_count;    // +0xF0
    uint32_t   *pCustomColors;        // +0xF4
    int32_t     nNumCustomColors;     // +0xF8
};
static_assert(sizeof(CModelInstanceT) == 0xFC, "CModelInstanceT");

// 0x004d0290 Render_InitDefaultLightingAndLODTable (__cdecl, RET 0): zeroes the
// default material block 0x005be298 (20 dwords, pre-filled with random here), writes
// the preset multipliers 0x00566aa4/a8 and shade mode 0x005be2e4, and calls the
// ORIGINAL 0x004d4720 (no hooks are installed in the self-test) with the LOD table
// 0x005be1b8 / base thresholds 0x00566ab0. The whole .data/.bss is compared.
RE_SELFTEST(0x004d0290, "Render_InitDefaultLightingAndLODTable", 200)
{
    typedef void (__cdecl *Fn)(void);
    g_uLODPresetLowMul = st.range(0, 400);
    g_uLODPresetMedMul = st.range(0, 400);
    g_HardwareTnL = (int32_t)st.range(0, 2) - 1; // -1/0/1 -> !=0 / ==0
    st.fill(g_DefaultMatRaw, 20 * sizeof(uint32_t));
    st.call<Fn>();
}

// 0x004d0990 CModelInstance_ComputeWorldMatrixAndSelectLOD (fastcall ECX/EDX + 2
// stack, RET 8): fills a random instance + asset + parent matrix + the view matrix
// at 0x00558e08, exercises auto-select (x87 distance chain incl. the fsqrt branch)
// and the forced LOD/damage path. Bounds keep the LOD remap table 0x00566ad4 read
// in range; the threshold table 0x005be1b8 gets deterministic values.
RE_SELFTEST(0x004d0990, "CModelInstance_ComputeWorldMatrixAndSelectLOD", 400)
{
    typedef void (__attribute__((fastcall)) *Fn)(
        CModelInstanceT *, int32_t *, int32_t *, float *);

    CModelInstanceT *self = (CModelInstanceT *)st.buf(0, sizeof(CModelInstanceT));
    CModelAssetT *asset = (CModelAssetT *)st.buf(1, sizeof(CModelAssetT));
    float *parentMat = (float *)st.buf(2, 16 * sizeof(float));
    int32_t *pOutLOD = (int32_t *)st.buf(3, sizeof(int32_t));
    int32_t *pOutDmg = (int32_t *)st.buf(4, sizeof(int32_t));
    float *pOutCamMat = (float *)st.buf(5, 16 * sizeof(float));

    st.fill(self, sizeof(CModelInstanceT));
    st.fill(asset, sizeof(CModelAssetT));
    st.fill(parentMat, 16 * sizeof(float));
    st.fill(pOutLOD, sizeof(int32_t));
    st.fill(pOutDmg, sizeof(int32_t));
    st.fill(pOutCamMat, 16 * sizeof(float));

    // Finite matrices most of the time to exercise the distance branches cleanly;
    // random float patterns for the rest (self->pParentMatrix NULL -> copy path).
    if (st.range(0, 3) != 0) {
        for (int i = 0; i < 16; ++i) {
            self->matLocal[i] = (float)((int32_t)st.range(0, 200) - 100) * 0.25f;
            parentMat[i] = (float)((int32_t)st.range(0, 200) - 100) * 0.25f;
            (((float *)(uintptr_t)&g_ViewMat_00558e08))[i] = (float)((int32_t)st.range(0, 200) - 100) * 0.25f;
        }
    } else {
        st.fill(((void *)(uintptr_t)&g_ViewMat_00558e08), 16 * sizeof(float));
    }

    self->pParentMatrix = st.range(0, 1) ? parentMat : NULL;
    self->model_asset = asset;
    self->damageLevel = (int8_t)((int32_t)st.range(0, 8) - 2);

    uint32_t radMode = st.range(0, 3);
    self->fRadius = 0.0f;
    self->fRadiusSq = 0.0f;
    if (radMode == 1) {
        float r = (float)st.range(1, 500);
        self->fRadius = r;
        self->fRadiusSq = r * r;
    } else if (radMode == 2) {
        float r = (float)st.range(1, 20);
        self->fRadius = r;
        self->fRadiusSq = r * r;
    }

    // Valid category (0..2) and counts so g_aLODRemapTable[numLODs*3 + lod] stays in
    // the startup table (both sides read the same .data).
    asset->nLODCategory = (int16_t)st.range(0, 2);
    asset->nDamageStates = (int16_t)st.range(1, 4);
    asset->nNumLODs = (int16_t)st.range(1, 3);

    float *thresh = (float *)g_LODTableInstance;
    for (int i = 0; i < 9; ++i)
        thresh[i] = (float)((i + 1) * 100);

    g_MeshDetailFlag_558e88 = (uint8_t)st.range(0, 1);
    g_dword_558e8c = (int32_t)st.range(0, 6) - 2;
    g_dword_5bdd80 = (int32_t)st.range(0, 6) - 2;

    st.call<Fn>(self, pOutLOD, pOutDmg, pOutCamMat);
}

// M060b chunk P060c (I78). Local copies mirror sky.h's CFogTableManager and
// renderqueue.cpp section 4's SModelSubNode / SModelKeyframe (st files keep their
// own copies).
struct CFogTableManagerT {
    uint8_t  unk_00[0x2c];            // +0x00 fogMode..fogStart per sky.h
    float    start_sq;                // +0x2c
    float    range_term;              // +0x30
    void    *execBufEnable;           // +0x34
    void    *execBufDisable;          // +0x38
    uint32_t unk_3c;                  // +0x3c
    uint32_t table[96];               // +0x40 grey-ARGB fog ramp
};
static_assert(offsetof(CFogTableManagerT, start_sq) == 0x2c &&
              offsetof(CFogTableManagerT, range_term) == 0x30 &&
              offsetof(CFogTableManagerT, table) == 0x40, "CFogTableManagerT offsets");

// 0x004d1560 CFogTableManager_LookupFogColorByDistSq: thiscall(ECX = fog manager,
// float fDistSq), RET 4. idx = CRT __ftol((fDistSq - start_sq) * range_term)
// clamped 0..0x5f (NaN/Inf via the raw-fill cases exercise the ftol and the
// clamps), return table[idx]. The table lives in the st buffer; no globals are
// written.
RE_SELFTEST(0x004d1560, "CFogTableManager_LookupFogColorByDistSq", 300)
{
    typedef uint32_t (__attribute__((thiscall)) *Fn)(CFogTableManagerT *, float);
    CFogTableManagerT *self = (CFogTableManagerT *)st.buf(0, sizeof(CFogTableManagerT));
    st.fill(self, sizeof(CFogTableManagerT));
    float fDistSq;
    st.fill(&fDistSq, sizeof(fDistSq));
    if (st.range(0, 1)) { // half the cases keep the raw (often-NaN) float patterns
        self->start_sq = (float)((int32_t)st.range(0, 2000) - 500);
        self->range_term = (float)st.range(1, 200) * 0.01f;
        fDistSq = (float)((int32_t)st.range(0, 15000) - 1000);
    }
    st.ret(st.call<Fn>(self, fDistSq));
}

struct SModelKeyframeT {
    float   fTime;            // +0x00
    float   matBase[16];      // +0x04
    float   vAxis[3];         // +0x44
    float   fAngVel;          // +0x50
    float   vScale[3];        // +0x54
    float   vScaleVel[3];     // +0x60
    float   vPos[3];          // +0x6c
    float   vPosVel[3];       // +0x78
    int32_t nHiddenFlag;      // +0x84
};
static_assert(sizeof(SModelKeyframeT) == 0x88, "SModelKeyframeT");
struct SModelSubNodeT {
    float    *pParentMatrix;  // +0x00 (not read by 0x004d1590)
    float     matWorld[16];   // +0x04 (output of Mat4_MulDiagScale)
    uint32_t  hD3DMatrix;     // +0x44
    float     matLocal[16];   // +0x48 (identity -> scale -> rotation -> translation)
    uint16_t  wFlags88;       // +0x88
    uint16_t  nLocatorId;     // +0x8a
    uint16_t  nAnimChannel;   // +0x8c (MOVSX: >= 0x8000 is negative -> guard return)
    uint16_t  nNumKeyframes;  // +0x8e (MOVSX shorts in the original)
    void     *pKeyframes;     // +0x90
    void     *pD3DDevice;     // +0x94
};
static_assert(sizeof(SModelSubNodeT) == 0x98, "SModelSubNodeT");

// 0x004d1590 SModelSubNode_EvaluateKeyframeAnimation: fastcall(ECX = node,
// EDX = animTimes[17], stack = pOutHidden), RET 4. Keyframe pick (x87 FCOMP/
// FNSTSW), the dt clamp, the scale/axis-angle/translation chain through the
// ORIGINAL callees 0x004d2fe0 / 0x004d3bb0 / 0x004d2e10 (no hooks installed in
// the self-test) and the hidden flag. Keyframe and anim-time floats are made
// finite most of the time so the trig stays well-defined; the guard paths (NULL
// pKeyframes, zero count, out-of-range signed channel) stay exercised by the
// remaining random fields. Both sides write the globals g_fKeyframeDt
// (0x005be314), g_MatKeyframeRot (0x005be430) and g_pCurKeyframe (0x005be470);
// the whole .data/.bss is compared.
RE_SELFTEST(0x004d1590, "SModelSubNode_EvaluateKeyframeAnimation", 300)
{
    typedef void (__attribute__((fastcall)) *Fn)(SModelSubNodeT *, const float *, int32_t *);
    SModelSubNodeT *self = (SModelSubNodeT *)st.buf(0, sizeof(SModelSubNodeT));
    SModelKeyframeT *kfs = (SModelKeyframeT *)st.buf(1, 4 * sizeof(SModelKeyframeT));
    float *animTimes = (float *)st.buf(2, 17 * sizeof(float));
    int32_t *outHidden = (int32_t *)st.buf(3, sizeof(int32_t));
    st.fill(self, sizeof(SModelSubNodeT));
    st.fill(kfs, 4 * sizeof(SModelKeyframeT));
    st.fill(animTimes, 17 * sizeof(float));
    st.fill(outHidden, sizeof(int32_t));

    for (int i = 0; i < 4; ++i) {
        kfs[i].fTime = (float)(i * 10);
        for (int j = 0; j < 16; ++j)
            kfs[i].matBase[j] = (float)((int32_t)st.range(0, 2000) - 1000) * 0.01f;
        for (int j = 0; j < 3; ++j) {
            kfs[i].vAxis[j] = (float)((int32_t)st.range(0, 2000) - 1000) * 0.001f;
            kfs[i].vScale[j] = (float)((int32_t)st.range(0, 2000) - 1000) * 0.01f;
            kfs[i].vScaleVel[j] = (float)((int32_t)st.range(0, 2000) - 1000) * 0.01f;
            kfs[i].vPos[j] = (float)((int32_t)st.range(0, 2000) - 1000) * 0.1f;
            kfs[i].vPosVel[j] = (float)((int32_t)st.range(0, 2000) - 1000) * 0.1f;
        }
        kfs[i].fAngVel = (float)((int32_t)st.range(0, 2000) - 1000) * 0.001f;
        kfs[i].nHiddenFlag = (int32_t)st.range(0, 2);
    }
    for (int i = 0; i < 17; ++i)
        animTimes[i] = (float)((int32_t)st.range(0, 500) - 50) * 0.1f;

    self->pKeyframes = (st.range(0, 7) == 0) ? NULL : kfs;
    self->nNumKeyframes = (uint16_t)st.range(0, 4);
    self->nAnimChannel = (st.range(0, 7) == 0)
        ? (uint16_t)((int32_t)st.range(0, 30) - 5)   // -5..-1 as two's-complement shorts
        : (uint16_t)st.range(0, 16);

    st.call<Fn>(self, animTimes, outHidden);
}

// 0x004c7f10 CSceneRenderQueue_SortTranslucentListByDepth: stdcall(buf, count, m),
// RET 0xc. Added with A964a (F5, session 132) because the depth chain became
// long double with the asm's FADDP grouping (den = ((m7*y+m11*z)+m3*x)+m15,
// num = ((m6*y+m10*z)+m2*x)+m14, single float store at pair[1]). Both sides call
// the same CRT qsort at 0x00528530 (the original body pushes its nested
// comparator 0x004c8000; our DepthCmpDesc replicates it) so the sorted pair
// buffer diff also checks the comparator. count 0..7. Each element points at a
// 0x80-byte instance block with BOUNDED floats (the matrix branch runs
// Mat4_MulAffine 0x004d2e10, whose own test seeds bounded inputs too); +0x40 is
// the extra-matrix ptr: NULL on half the elements, else the shared `extra` block.
static float rq_f(re_st_ctx &st, int scale)
{
    if ((st.rand() & 7) == 0) return 0.0f;   // exact zeros -> 0/0 and Inf depths
    return (float)((int32_t)st.range(0, 2 * scale) - scale) * 0.125f;
}
RE_SELFTEST(0x004c7f10, "CSceneRenderQueue_SortTranslucentListByDepth", 250)
{
    typedef void (__attribute__((stdcall)) *Fn)(void *, int, float *);
    uint32_t *pair = (uint32_t *)st.buf(0, 8 * 2 * sizeof(uint32_t));
    uint32_t *inst = (uint32_t *)st.buf(1, 8 * 0x80);
    uint32_t *extra = (uint32_t *)st.buf(2, 0x40);
    float *m = (float *)st.buf(3, 16 * sizeof(float));
    int count = (int)st.range(0, 8);
    for (int i = 0; i < 8 * 0x20; i++)
        *(float *)&inst[i] = rq_f(st, 100);
    for (int i = 0; i < 0x10; i++)
        *(float *)&extra[i] = rq_f(st, 100);
    for (int j = 0; j < 16; j++)
        m[j] = rq_f(st, 8);
    for (int i = 0; i < 8; i++) {
        pair[i * 2] = (uint32_t)(uintptr_t)&inst[i * 0x20];   // +0x00 = pInst
        pair[i * 2 + 1] = st.rand();                          // +0x04 depth, rewritten
        *(uint32_t *)&inst[i * 0x20 + 0x10] =                 // pInst+0x40
            (st.rand() & 1) ? (uint32_t)(uintptr_t)extra : 0;
    }
    if (st.index % 6 == 5) {
        // M144-20 (the 11-28 review row on this VA): the pInst+0x40 != 0 branch pairs the
        // x-term with the z-term FIRST (0x004c7f99 FADDP, then 0x004c7fa6 FADDP ST2,ST0
        // adds the y-term), while the == 0 branch pairs (y-term + z-term) first
        // (0x004c7f4b FADDP, 0x004c7f55 FADDP ST2,ST0). Random fills never drop a bit in
        // the 80-bit sum, so arm a cancelling y/z pair (den = +2^40 - 2^40) plus an
        // x-term far below the 80-bit ulp of 2^40 (ulp = 2^-23):
        //   asm grouping:   den = ((x + (-2^40)) + 2^40) + 0 = +0.0  (x is swallowed by
        //                   the first rounding)  ->  FDIVR 1.0f/0 -> depth = +Inf
        //   ==0 grouping:   den = ((2^40 - 2^40) + x) + 0 = x        -> finite depth
        // The two stored pair[1] floats are then far apart, so the arm is observable in
        // the buffer diff. PROVEN to bite: building the !=0 branch with the ==0 grouping
        // (a mutation, reverted) FAILed case 5 of 250 - "buffer 0 differs at +0x7:
        // original 7f80fcde..., rebuilt 5580fcde...", i.e. pair[1] = 0x7f800000 (+Inf,
        // the asm grouping) vs 0x55800000 (the finite depth of the wrong grouping).
        // a = the instance's local matrix (ECX) = pure identity, so Mat4_MulAffine
        // (0x004d2e10: out[12] = b[0]*a[12] + a[14]*b[8] + a[13]*b[4] + b[12], explore_
        // render.cpp:1195) returns b's translation cells in either multiplication order.
        count = 1;
        float *mi = (float *)inst;                        // element 0's 0x80-byte block
        for (int j = 0; j < 0x20; j++) mi[j] = 0.0f;
        mi[0] = mi[5] = mi[10] = mi[15] = 1.0f;           // identity incl. row3 (0,0,0,1)
        float *ex = (float *)extra;                       // the +0x40 extra matrix
        for (int j = 0; j < 0x10; j++) ex[j] = 0.0f;
        ex[0] = ex[5] = ex[10] = ex[15] = 1.0f;
        ex[12] = 5.684341886080802e-14f;                  // 2^-44
        ex[13] = 1048576.0f;                              // 2^20
        ex[14] = -1048576.0f;                             // -2^20
        *(uint32_t *)&inst[0x10] = (uint32_t)(uintptr_t)extra;   // pInst+0x40 != 0
        for (int j = 0; j < 16; j++) m[j] = 0.0f;
        m[0x0c / 4] = 1.0f;                               // den x-term = 2^-44
        m[0x1c / 4] = 1048576.0f;                         // den y-term = 2^40
        m[0x2c / 4] = 1048576.0f;                         // den z-term = -2^40
        m[0x18 / 4] = 9.5367431640625e-07f;               // num: y-term = 1.0 only
        pair[0] = (uint32_t)(uintptr_t)&inst[0];
        pair[1] = 0;
    }
    st.call<Fn>(pair, count, m);   // no return value: the original returns EAX junk
}

// ---------------------------------------------------------------- I122 (M060 leftovers)

// 0x004cc2f0 SModelMeshGroup_ReleaseExecuteBuffer: thiscall(ECX = group), RET.
// The buffer object is a st.buf block whose first dword points at this static
// vtable; slot +0x08 (index 2) is the DX5 Release (this pushed, callee RET 4 -
// the stub's stdcall(void*) pops exactly that dword). The stub marks the object
// (buf slot 1) so the CALL happening on both sides is visible in the compare;
// group+0x00 -> NULL and group+0x04 -> 0x87654321 are checked in buf slot 0.
static void __attribute__((stdcall)) st_execbuf_release(void *self)
{
    *(uint32_t *)((uint8_t *)self + 4) = 0xA5A5A5A5u;
}
static void *st_execbuf_vtbl[3] = {0, 0, (void *)&st_execbuf_release};

RE_SELFTEST(0x004cc2f0, "SModelMeshGroup_ReleaseExecuteBuffer", 200)
{
    typedef void (__attribute__((thiscall)) *Fn)(uint8_t *);
    uint8_t *grp = (uint8_t *)st.buf(0, 0x20);            // SModelMeshGroup (0x20)
    st.fill(grp, 0x20);
    uint8_t *eb = (uint8_t *)st.buf(1, 0x10);             // fake execute buffer
    st.fill(eb + 4, 12);
    *(void **)eb = st_execbuf_vtbl;
    *(uint32_t *)grp = (st.rand() & 1) ? (uint32_t)(uintptr_t)eb : 0u;
    st.call<Fn>(grp);
}

// 0x004cdf70 CPtrList_ResetCursorToHead: thiscall(ECX = list), RET. The list
// block (CPtrList 0x14, containers.h) lives in buf 0; head is either 0 or the
// buf-1 node block, both identical addresses on both sides. Everything the
// function writes (cursor = head, cursorValid = head != 0) shows in buf 0;
// tail/count keep the same random fill on both sides.
RE_SELFTEST(0x004cdf70, "CPtrList_ResetCursorToHead", 300)
{
    typedef int32_t (__attribute__((thiscall)) *Fn)(uint8_t *);  // EAX = flag (004cdf7c)
    uint8_t *lst = (uint8_t *)st.buf(0, 0x14);
    st.fill(lst, 0x14);
    uint8_t *node = (uint8_t *)st.buf(1, 0x0c);           // node block (zeroed)
    *(uint32_t *)lst = (st.rand() & 1) ? (uint32_t)(uintptr_t)node : 0u;
    st.ret(st.call<Fn>(lst));                             // A964s: the returned flag is
                                                          // part of the comparison now
}

// 0x004cdd20 CMatrix4x4_SetIdentity: thiscall(ECX = 0x40-byte matrix), RET.
// Random fill, then compare the block: diagonal 1.0f, all else 0.0f.
RE_SELFTEST(0x004cdd20, "CMatrix4x4_SetIdentity", 200)
{
    typedef void (__attribute__((thiscall)) *Fn)(uint8_t *);
    uint8_t *m = (uint8_t *)st.buf(0, 0x40);
    st.fill(m, 0x40);
    st.call<Fn>(m);
}

// 0x004cdf90 CPtrList_RemoveAtCursor: NO self-test - it crt_free's the removed
// node (0x00523220), so the nodes must be heap-owned and the harness cannot
// mirror the CRT heap between the two sides (st_entities.cpp:264 precedent).
// Body read IN FULL against decomp/strat_all.asm (renderqueue.cpp section 6).

// 0x004cc310 LoadUnit_SortTopThreeTerrainMaterialsByWidth: __cdecl void.
// Fake material chain per column (material -> +0x04 tex -> tex+0x08 frames ->
// frames[0] surface -> surface+0x00 = this static vtable): the +0x58 slot stub
// fills ONLY desc+0x0c (dwWidth) from surface+0x08, which is exactly what the
// asm reads back at 004cc3ed/41e/44f. All nine 0x005be0c8..0x005be0f0 globals
// are seeded before the call (a/b rows = distinct tag dwords) and compared
// through the .data diff; 135e column modes (every guard of the four-step
// chain mat / mat+0x04 / tex+0x08 / frames[0] gets its own JZ):
//   0 = full chain, 1 = NULL material, 2 = material with NULL +0x04,
//   3 = +0x04 set but the frames link ([tex+0x08]) NULL,
//   4 = frames set but frames[0] (the surface slot) NULL.
// Each column independently: half the draws force mode 0, else uniform 0..4,
// so ~60% of columns are valid; only then does the run pass 004cc31e at all
// (the two invalid-column fixup copies 004cc36b/004cc39a, the three width
// reads and the three swap blocks need column 0 valid), while invalid
// columns still drive both fixup paths every case.
static uint32_t __attribute__((stdcall)) st_surface_getsurfacedesc(void *self, uint32_t *desc)
{
    desc[0x0c / 4] = ((uint32_t *)self)[0x08 / 4];
    return 0;
}
static void *st_surface_vtbl58[23];   // +0x58 = index 22; built in the body
RE_SELFTEST(0x004cc310, "LoadUnit_SortTopThreeTerrainMaterialsByWidth", 250)
{
    st_surface_vtbl58[22] = (void *)&st_surface_getsurfacedesc;
    typedef void (*Fn)(void);
    uint8_t *ch = (uint8_t *)st.buf(0, 3 * 0x40);        // per column: mat/tex/frames/surf
    void *mat[3]; uint32_t w[3];
    // 135e FIX: the chain fields live at b+0x14 (mat+0x04), b+0x18 (tex+0x08),
    // b+0x20 (frames[0]) and b+0x30 (surf vtable) - so the MATERIAL pointer is
    // b+0x10 (mat+0x04 = b+0x14), not b. The pre-135e fixture stored
    // mat = b and never wrote mat+0x04 at b+0x04: the first guard 004cc324
    // read the zeroed buffer, EVERY case returned at 004cc329 and the test
    // measured 3/23 blocks without ever running a width read or swap.
    for (int k = 0; k < 3; k++) {
        uint8_t *b = ch + k * 0x40;
        uint32_t mode = st.range(0, 1) == 0 ? 0u : st.range(0, 4);
        w[k] = st.range(1, 0x100000);
        *(uint32_t *)(b + 0x14) = (uint32_t)(uintptr_t)(b + 0x10);  // mat+0x04 -> tex (= mat)
        *(uint32_t *)(b + 0x18) = (uint32_t)(uintptr_t)(b + 0x20);  // tex+0x08 -> frames
        *(uint32_t *)(b + 0x20) = (uint32_t)(uintptr_t)(b + 0x30);  // frames[0] -> surf
        *(void **)(b + 0x30) = st_surface_vtbl58;                   // surf vtable
        *(uint32_t *)(b + 0x38) = w[k];                             // surf+0x08 = width
        if (mode == 1)      { mat[k] = NULL;      *(uint32_t *)(b + 0x14) = 0; }
        else if (mode == 2) { mat[k] = b + 0x10;  *(uint32_t *)(b + 0x14) = 0; }
        else if (mode == 3) { mat[k] = b + 0x10;  *(uint32_t *)(b + 0x18) = 0; }
        else if (mode == 4) { mat[k] = b + 0x10;  *(uint32_t *)(b + 0x20) = 0; }
        else mat[k] = b + 0x10;
    }
    // a/b rows: unique tag dwords (never dereferenced, only carried with the swaps)
    g_CurMatTex0_5be0c8 = (void *)(uintptr_t)0xAA000000u;
    g_CurMatTex1_5be0cc = (void *)(uintptr_t)0xAA000001u;
    g_CurMatTex2_5be0d0 = (void *)(uintptr_t)0xAA000002u;
    g_CurMatHandle0_5be0d8 = (void *)(uintptr_t)0xBB000000u;
    g_CurMatHandle1_5be0dc = (void *)(uintptr_t)0xBB000001u;
    g_CurMatHandle2_5be0e0 = (void *)(uintptr_t)0xBB000002u;
    g_CurMatFlag0_5be0e8 = mat[0];
    g_CurMatFlag1_5be0ec = mat[1];
    g_CurMatFlag2_5be0f0 = mat[2];
    st.call<Fn>();
}

// 0x004ccf30 LoadUnit_EmitPreRenderStateInstructions + 0x004cd060
// LoadUnit_EmitPostRenderStateInstructions: __fastcall(ECX = &cursor dword
// slot, EDX = nModelTypeTag), plain RET. Pure execute-buffer writes: the
// stream block (buf 0, random-filled so untouched bytes are checked too) and
// the cursor slot (buf 1) plus the two [0x005fdc74]/[0x005fdc7c] globals are
// seeded per case; the tag cycles 0x4647 / 0x464D / 0x4654 / a miss value.
static int32_t st_emit_tag(re_st_ctx &st)
{
    switch (st.range(0, 3)) {
    case 0: return 0x4647;
    case 1: return 0x464D;
    case 2: return 0x4654;
    default: return 0x4640 + (int32_t)st.range(0, 0x30);   // mostly misses
    }
}
RE_SELFTEST(0x004ccf30, "LoadUnit_EmitPreRenderStateInstructions", 250)
{
    typedef void (__attribute__((fastcall)) *Fn)(uint32_t *, int32_t);
    uint8_t *stream = (uint8_t *)st.buf(0, 0x40);
    st.fill(stream, 0x40);
    uint32_t *pp = (uint32_t *)st.buf(1, 4);
    *pp = (uint32_t)(uintptr_t)stream;
    g_IsSoftwareRenderer_5fdc74 = (int32_t)st.range(0, 1);
    st.call<Fn>(pp, st_emit_tag(st));
}
RE_SELFTEST(0x004cd060, "LoadUnit_EmitPostRenderStateInstructions", 250)
{
    typedef void (__attribute__((fastcall)) *Fn)(uint32_t *, int32_t);
    uint8_t *stream = (uint8_t *)st.buf(0, 0x40);
    st.fill(stream, 0x40);
    uint32_t *pp = (uint32_t *)st.buf(1, 4);
    *pp = (uint32_t)(uintptr_t)stream;
    g_IsSoftwareRenderer_5fdc74 = (int32_t)st.range(0, 1);
    g_Flag5fdc7c = (int32_t)st.range(0, 2);
    st.call<Fn>(pp, st_emit_tag(st));
}

// 0x004c7b40 CSceneRenderQueue_FlushAndRenderAll (thiscall self; stack pDev, m; RET 8).
// F7/A964l arbitrates the bucket-walk gate: the JLE at 0x004c7b72/0x004c7bba/0x004c7c34/
// 0x004c7cad skips BOTH the render loop AND the clear when the bucket count is <= 0, so
// a negative nCount is never zeroed and pData is never memset, and the bucket slot is
// re-read from selfv[0]/[1]/[2..5] before the clear (0x004c7be3/0x004c7c5c/0x004c7cc8).
// All counts are forced <= 0 here (a positive count would enter the live renderer
// 0x00431660 / 0x004d0dd0 / 0x00431710), and the three pair-list counts (headers
// hdr[0..2]) sum < 0, so the function returns at the sum guard (0x004c7d2d..37) before
// any use of pDev or m.
RE_SELFTEST(0x004c7b40, "CSceneRenderQueue_FlushAndRenderAll", 150)
{
    typedef void (__attribute__((thiscall)) *Fn)(void *, void *, void *);
    uint32_t *self = (uint32_t *)st.buf(0, 9 * 4);
    uint32_t *unitSlots = (uint32_t *)st.buf(1, 0x1f8);
    uint32_t *miscSlots = (uint32_t *)st.buf(2, 0x100);
    uint32_t *hdr = (uint32_t *)st.buf(3, 16 * 0x18);     // 16 CDynArray headers
    uint8_t *data = (uint8_t *)st.buf(4, 0x40);           // pData target, never touched
    st.fill(self, 9 * 4);
    st.fill(unitSlots, 0x1f8);
    st.fill(miscSlots, 0x100);
    st.fill(hdr, 16 * 0x18);
    st.fill(data, 0x40);
    for (int k = 0; k < 16; k++) {
        uint32_t *h = hdr + k * 6;
        h[0] = (uint32_t)(uintptr_t)data;                 // +0x00 pData
        h[1] = (uint32_t)-(int32_t)st.range(0, 3);        // +0x04 nCount 0..-3, never > 0
        h[2] = (uint32_t)st.range(1, 8);                  // +0x08 nElemSize
        h[3] = (uint32_t)st.range(0, 4);                  // +0x0C nCapacity
        h[4] = 0;                                         // +0x10 nGrowBy
        h[5] = (uint32_t)st.range(0, 1);                  // +0x14 bZeroInit
    }
    for (int i = 0; i < 0x1f8 / 4; i++)                   // selfv[0]: 126 unit buckets
        unitSlots[i] = (i & 2) ? 0u : (uint32_t)(uintptr_t)(hdr + (i % 16) * 6);
    for (int i = 0; i < 0x100 / 4; i++)                   // selfv[1]: 64 misc buckets
        miscSlots[i] = (i & 1) ? 0u : (uint32_t)(uintptr_t)(hdr + (i % 16) * 6);
    self[0] = (uint32_t)(uintptr_t)unitSlots;
    self[1] = (uint32_t)(uintptr_t)miscSlots;
    for (int s = 2; s <= 5; s++)                          // fortress buckets selfv[2..5]
        self[s] = (s & 1) ? 0u : (uint32_t)(uintptr_t)(hdr + 12 * 6);
    for (int s = 6; s <= 8; s++)                          // pair lists (counts < 0)
        self[s] = (uint32_t)(uintptr_t)(hdr + (s - 6) * 6);
    st.call<Fn>(self, (void *)0, (void *)0);              // pDev/m never used
}

// ---- M136ac blind-function audit (session 531): the execute-buffer inspector ----
// 0x004c8030 CD3DExecuteBufferInspector_Construct / 0x004c8090 ..._Destruct:
// both are pure vtable plumbing over a mock execute-buffer object, armed here.
// RE_SELFTEST_SKIP(0x004c80a0): (asm read this session) the op-stream walk
// needs live D3D5: CALL [ECX+0x10] (AddRef on the buffer vtable) is fine, but
// case 6 (0x004c81ed) reads the device global [0x005fd48c] and CALLs
// [[dev]+0x44] (SetTransform) at 0x004c8208, and the tail (0x004c82e5-0x004c8306)
// copies transformed data and CALLs [[inspector]+0x14] (IDirect3DExecuteBuffer::
// ProcessVertices-style) whose mock would decide the very float math under
// test; the unknown-op arm (case >= 0x0e, 0x004c81e0 JA) ends in CALL
// 0x00425cb0 (Stratosphere error box). Jump table at 0x004c8324. No
// deterministic fixture covers the ProcessVertices contract -> skip.
// RE_SELFTEST_SKIP(0x004c8360): (asm read this session) a 7-line wrapper:
// CALL 0x004c80a0 (the SKIP above) at 0x004c836d, and on success copies the
// 0x14-byte transformed struct to the caller ([EAX]/[EAX+4]/[EAX+8] at
// 0x004c838c-0x004c8391). Nothing to test while 0x004c80a0 is skipped.
static uint32_t g_stRqAddRef = 0, g_stRqDtor = 0;
static void *g_stRqDescVals[4] = {(void *)0x11111111u, (void *)0x22222222u,
                                  (void *)0x33333333u, (void *)0x44444444u};
static uint32_t g_stRqDescRet = 0;
// [[buf]+0x04]: AddRef-style site (0x004c803a-0x004c8042): PUSH EAX(buf);
// CALL [ECX + 0x04] with NO ADD ESP - the callee must RET 4, so the stub is
// thiscall with TWO params: param 1 (ECX = the vtable itself) and the pushed
// buf on the stack (repo rule: a pushed site arg needs a real stack param).
static uint32_t __attribute__((thiscall)) st_rq_addref(void *, void *)
{ ++g_stRqAddRef; return 1; }
// [[buf]+0x1c]: stdcall(buf, desc*): fills desc+0x04..+0x10 (the four dwords
// the ctor copies into inspector +0x04/+0x08/+0x0c/+0x10 - see the reloads
// at 0x004c806b-0x004c8084) and returns g_stRqDescRet (0 = ok, != 0 takes
// the 0x004c805b early arm writing inspector+0x08 = 0 only).
static int32_t __attribute__((stdcall)) st_rq_getdesc(void *, void *desc)
{
    uint32_t *d = (uint32_t *)desc;
    for (int i = 1; i <= 4; ++i) d[i] = (uint32_t)(uintptr_t)g_stRqDescVals[i - 1];
    return (int32_t)g_stRqDescRet;
}
// [[obj]+0x08] deleting-dtor-style slot for 0x004c8090: PUSH EAX(obj); CALL
// [ECX+8] then a bare RET at 0x004c809c - the callee must pop the pushed obj
// (RET 4), so the stub is thiscall with ECX (= the vtable) plus the stack
// obj (same rule as st_rq_addref).
static uint32_t __attribute__((thiscall)) st_rq_slot8_dtor(void *, void *)
{ ++g_stRqDtor; return 1; }

RE_SELFTEST(0x004c8030, "CD3DExecuteBufferInspector_Construct", 200)
{
    typedef void *(__attribute__((thiscall)) *Fn)(void *, void *);
    uint32_t *insp = (uint32_t *)st.buf(0, 0x18);
    st.fill(insp, 0x18);
    uint32_t *bufObj = (uint32_t *)st.buf(1, 8);
    st.fill(bufObj, 8);
    void **vt = (void **)st.buf(2, 0x20);
    memset(vt, 0, 0x20);
    vt[0x04 / 4] = (void *)&st_rq_addref;
    vt[0x1c / 4] = (void *)&st_rq_getdesc;
    bufObj[0] = (uint32_t)(uintptr_t)vt;
    g_stRqAddRef = 0; g_stRqDescRet = st.range(0, 1) ? 0x123u : 0u;
    void *out = st.call<Fn>(insp, bufObj);
    st.ret(out == (void *)insp);                        // 0x004c8062/0x004c8087
    st.ret(g_stRqAddRef == 1);                          // CALL [ECX+0x04] 0x004c803f
}

RE_SELFTEST(0x004c8090, "CD3DExecuteBufferInspector_Destruct", 200)
{
    typedef void (__attribute__((thiscall)) *Fn)(void *);
    uint32_t *insp = (uint32_t *)st.buf(0, 0x18);
    st.fill(insp, 0x18);
    uint32_t *obj = (uint32_t *)st.buf(1, 8);
    void **vt = (void **)st.buf(2, 0x10);
    memset(vt, 0, 0x10);
    vt[0x08 / 4] = (void *)&st_rq_slot8_dtor;
    uint32_t arm = st.range(0, 1);
    if (arm == 0) { obj[0] = (uint32_t)(uintptr_t)vt; insp[0] = (uint32_t)(uintptr_t)obj; }
    else          { obj[0] = 0;                        insp[0] = 0; }
    g_stRqDtor = 0;
    st.call<Fn>(insp);
    st.ret(g_stRqDtor == (arm == 0 ? 1u : 0u));         // TEST/JZ 0x004c8092/94
}

// 0x004c74a0 CSceneRenderQueue_Destruct (asm dump this session): pure CRT
// free chain via CALL 0x00523220 (same thunk both sides). queue+0x00 = unit
// bucket array, 126 dwords (loop CMP EDI,0x1f8 at 0x004c74d0): each non-NULL
// slot node -> free(node[+0]) (0x004c74bc) then free(node) (0x004c74c5);
// then free(array) 0x004c74db. queue+0x04 = misc array, 64 dwords (CMP
// 0x100 at 0x004c7511), same node pattern, free(array) 0x004c751d. Then
// queue+0x08/+0x0c/+0x10/+0x14/+0x18/+0x1c and finally queue+0x20: single
// {inner,self} nodes freed inner-then-self (0x004c7533/0x004c753c, ...,
// 0x004c75ed/0x004c75f6). Every mock block is a real crt_malloc block
// (freeing an st.buf address would fault the pool); after the call ALL
// blocks are freed, so only "field == pinned value" bools + EAX survive.
RE_SELFTEST(0x004c74a0, "CSceneRenderQueue_Destruct", 100)
{
    st.ignore(0x0056f920u, 0x400);
    typedef void *(__attribute__((thiscall)) *Fn)(void *);
    uint32_t *q = (uint32_t *)st.buf(0, 0x24);
    memset(q, 0, 0x24);
    uint32_t *unitA = (uint32_t *)crt_malloc(0x1f8);      // freed at 0x004c74db
    uint32_t *miscA = (uint32_t *)crt_malloc(0x100);      // freed at 0x004c751d
    void *unitNodes[126], *miscNodes[64], *single[7];
    memset(unitA, 0, 0x1f8); memset(miscA, 0, 0x100);
    for (int i = 0; i < 126; ++i) {
        if (st.range(0, 3) == 0) { unitNodes[i] = NULL; continue; }
        void *nd = crt_malloc(8); *(uint32_t *)nd =
            (st.range(0, 2) == 0) ? 0u : (uint32_t)(uintptr_t)crt_malloc(0x10);
        unitNodes[i] = nd; unitA[i] = (uint32_t)(uintptr_t)nd;
    }
    for (int i = 0; i < 64; ++i) {
        if (st.range(0, 3) == 0) { miscNodes[i] = NULL; continue; }
        void *nd = crt_malloc(8); *(uint32_t *)nd =
            (st.range(0, 2) == 0) ? 0u : (uint32_t)(uintptr_t)crt_malloc(0x10);
        miscNodes[i] = nd; miscA[i] = (uint32_t)(uintptr_t)nd;
    }
    for (int k = 0; k < 7; ++k) {          // q[2..8] = +0x08,+0x0c,+0x10,
        if (st.range(0, 3) == 0) { single[k] = NULL; continue; }  // +0x14,+0x18,
        void *nd = crt_malloc(8); *(uint32_t *)nd =               // +0x1c,+0x20
            (st.range(0, 2) == 0) ? 0u : (uint32_t)(uintptr_t)crt_malloc(0x10);
        single[k] = nd; q[2 + k] = (uint32_t)(uintptr_t)nd;
    }
    q[0] = (uint32_t)(uintptr_t)unitA;
    q[1] = (uint32_t)(uintptr_t)miscA;
    st.call<Fn>(q);
    // the call frees every block but never stores to q (0x004c74a0 has no
    // writes): verify the pinned values are still in the fields, then null
    // them so the harness buffer comparison is side-stable.
    st.ret(q[0] == (uint32_t)(uintptr_t)unitA && q[1] == (uint32_t)(uintptr_t)miscA);
    for (int k = 0; k < 7; ++k)
        st.ret(q[2 + k] == (uint32_t)(uintptr_t)single[k]);
    for (int i = 0; i < 9; ++i) q[i] = 0;
}

// 0x004c71c0 CSceneRenderQueue_Construct (asm dump this session): nine CRT
// mallocs (CALL 0x005230f0) building the queue: q[0] = unit bucket array
// 0x1f8 zeroed (STOSD 0x7e, 0x004c71e4), q[1] = misc array 0x100 zeroed
// (0x004c71fc), then SEVEN {header 0x18, data} pairs into q[2..8]: data
// mallocs 0x40,0x40,0x40,0x40,0x100,0x200,0x80, each fully zeroed by STOSD
// (ECX 0x10,0x10,0x10,0x10,0x40,0x80,0x20 at 0x004c7250/.../0x004c7488),
// headers [+0]=data, +4=0, +8=elem 4/4/4/4/8/8/8, +0xc=cap 0x10 x4,0x20,
// 0x40,0x10, +0x10=GROW 4/4/4/4/8/8/4 (0x004c723e/0x004c739d/0x004c747a -
// NOT the capacity-class values an earlier note claimed), +0x14=1
// (zero-init flag); q[0x24] = 0 (0x004c748e/0x004c7428); EAX = q. Every
// data malloc failure frees the header and zeroes the field (0x004c7225) -
// not forceable headlessly. The ctor's own writes are all constants, so
// the fixture checks ALL-ZERO/constant bools instead of ret_bytes'ing
// kilobytes (a >512-byte st.ret() recording made the harness NONDET). All
// blocks are crt_malloc'ed by the ctor (the harness pairs them as heap);
// heap-valued q fields are zeroed before the buffer compare.
static bool st_rq_allzero(const void *p, uint32_t n)
{ const uint8_t *b = (const uint8_t *)p; for (uint32_t i = 0; i < n; ++i) if (b[i]) return false; return true; }
RE_SELFTEST(0x004c71c0, "CSceneRenderQueue_Construct", 30)
{
    st.ignore(0x0056f920u, 0x400);
    typedef void *(__attribute__((thiscall)) *Fn)(void *);
    uint32_t *q = (uint32_t *)st.buf(0, 0x28);
    memset(q, 0, 0x28);
    void *out = st.call<Fn>(q);
    st.ret(out == (void *)q);
    static const uint32_t kData[] = {0x40, 0x40, 0x40, 0x40, 0x100, 0x200, 0x80};
    static const uint32_t kElem[] = {4, 4, 4, 4, 8, 8, 8};
    static const uint32_t kCap[]  = {0x10, 0x10, 0x10, 0x10, 0x20, 0x40, 0x10};
    static const uint32_t kGrow[] = {4, 4, 4, 4, 8, 8, 4};
    for (int k = 0; k < 7; ++k) {                               // q[2..8]
        uint32_t *hdr = (uint32_t *)q[2 + k];
        st.ret(hdr != 0);
        if (!hdr) continue;
        void *data = (void *)hdr[0];
        st.ret(data != 0);
        if (data) st.ret(st_rq_allzero(data, kData[k]));        // fully zeroed
        hdr[0] = 0;                                             // heap value out
        st.ret(hdr[1] == 0 && hdr[2] == kElem[k] && hdr[3] == kCap[k] &&
               hdr[4] == kGrow[k] && hdr[5] == 1);              // header constants
        crt_free(data); crt_free(hdr);
        q[2 + k] = 0;
    }
    st.ret(q[0] != 0 && q[1] != 0);
    if (q[0]) { st.ret(st_rq_allzero((void *)q[0], 0x1f8)); crt_free((void *)q[0]); }
    if (q[1]) { st.ret(st_rq_allzero((void *)q[1], 0x100)); crt_free((void *)q[1]); }
    st.ret(*(uint32_t *)((uint8_t *)q + 0x24) == 0u);           // 0x004c748e
    q[0] = 0; q[1] = 0;                                        // heap vals out
}

// 0x004c7820 CSceneRenderQueue_EnqueueFortressMesh (full asm dump this
// session): ECX = queue, one stack arg (RET 4) = fortress record. Bucket
// index = [arg1+0x2a0] (0x004c7827), header = [ECX + idx*4 + 0x8]
// (0x004c782e; the ctor's 7 fortress containers live at queue+0x08..+0x20,
// so the fixture pins idx 0..6). NULL header -> return 0 (0x004c7834-
// 0x004c783c). When count(+4) == cap(+0xc) (0x004c7845): realloc CALL
// 0x005231c0 at 0x004c785d to (cap + grow(+0x10)) * elem(+8) bytes;
// realloc FAIL returns 0 (0x004c7867-0x004c786f, not forceable); on success
// data(+0) = new block, cap += grow (0x004c787a/0x004c787c); when flag
// (+0x14) != 0 the grow*elem fresh tail is zeroed STOSD/STOSB (0x004c7886-
// 0x004c789a). The tail-shift memmove CALL 0x00527ee0 at 0x004c78ba is
// DEAD: EAX at 0x004c78ab is [EBX+4] - EBP with EBP the same +4 slot read
// at 0x004c783f (+4 is not written until 0x004c78dd), so the JLE at
// 0x004c78af is always taken. The insert therefore appends at data +
// count*elem: elem bytes copied from arg1 (MOVSD/MOVSB 0x004c78c5-
// 0x004c78d5), count++ (0x004c78dd), return 1. A full container with
// grow == 0 appends elem bytes past the realloc'ed block (that is why the
// ctor always set grow > 0, see the 0x004c71c0 test); the fixture arms
// heap blocks only with grow > 0.
// Arms: mode 0 append to the st.buf data block (cnt < cap), mode 1 full
// heap block -> realloc+zero+append, mode 2 empty full (cap == cnt == 0)
// -> realloc from a 4-byte block, mode 3 NULL header (return 0).
RE_SELFTEST(0x004c7820, "CSceneRenderQueue_EnqueueFortressMesh", 150)
{
    // M136ad 2026-11-24: same 0x0056f974 residue class (see 0x004c7610 note).
    st.ignore(0x0056f920, 0x400);
    typedef int32_t (__attribute__((thiscall)) *Fn)(void *, void *);
    uint32_t *q = (uint32_t *)st.buf(0, 0x28);
    uint32_t *hdr = (uint32_t *)st.buf(1, 0x18);                // zeroed per request
    uint8_t *data = (uint8_t *)st.buf(2, 0x80);
    st.fill(data, 0x80);
    uint8_t *rec = (uint8_t *)st.buf(3, 0x2a4);
    st.fill(rec, 0x2a4);
    uint32_t mode = st.range(0, 3);
    uint32_t elem = (st.range(0, 1) ? 8u : 4u);                 // ctor uses both
    uint32_t cap = 4, cnt = st.range(0, 3), grow = 0;
    uint32_t idx = st.range(0, 6);
    if (mode == 1) { cnt = cap; grow = 4; }
    if (mode == 2) { cap = 0; cnt = 0; grow = 8; }
    if (mode <= 2) {
        if (mode == 1) {
            void *nd = crt_malloc(elem * cap);                  // full: realloc target
            memcpy(nd, data, elem * cap);
            hdr[0] = (uint32_t)(uintptr_t)nd;
        } else if (mode == 2) {
            hdr[0] = (uint32_t)(uintptr_t)crt_malloc(4);
        } else {
            hdr[0] = (uint32_t)(uintptr_t)data;
        }
        hdr[1] = cnt;                                          // +4 count
        hdr[2] = elem;                                         // +8 elem
        hdr[3] = cap;                                          // +c cap
        hdr[4] = grow;                                         // +0x10 grow
        hdr[5] = 1;                                            // +0x14 zero-init
        q[2 + idx] = (uint32_t)(uintptr_t)hdr;
    }
    *(uint32_t *)(rec + 0x2a0) = idx;
    int32_t r = st.call<Fn>(q, rec);
    if (mode == 3) {
        st.ret(r == 0);                                        // NULL header arm
    } else {
        st.ret(r == 1);
        st.ret(hdr[1] == cnt + 1);                             // count++
        st.ret(hdr[3] == cap + (mode == 0 ? 0u : grow));       // cap += grow
        if (mode == 0) {
            st.ret(hdr[0] == (uint32_t)(uintptr_t)data);       // not realloc'ed
            st.ret_bytes(data + elem * cnt, elem);             // entry = rec head bytes
        } else {
            void *np = (void *)hdr[0];
            st.ret_bytes((uint8_t *)np + elem * cnt, elem);    // the new entry
            st.ret_bytes((uint8_t *)np + elem * (cnt + 1),     // zeroed tail (flag=1)
                         elem * (cap + grow - cnt - 1));
            crt_free(np);                                      // block must not leak
        }
        st.ret_bytes(hdr + 1, 0x14);                           // fields pinned equal
        hdr[0] = 0;                                            // heap value out of st.buf
    }
}

// 0x004c7610 CSceneRenderQueue_EnqueueUnitModelInstance (full asm dump this
// session): ECX = queue, two stack args (RET 8): arg1 = model instance
// record, arg2 = unit-array index. Gate: [queue+0x24] flag AND
// [[arg1+0x90]+0x56] (0x004c7610-0x004c7631). If the SECOND is 0 (or the
// flag is 0 -> pure return 1 at 0x004c76f2/0x004c780d), the unit-array leg
// indexes queue[0] at arg2*4 (0x004c76e3-0x004c76ef): an empty slot gets a
// LAZY container, malloc 0x18 header (0x004c76fe) + malloc 0x40 data
// (0x004c7712) initialised {data,0,elem 4,cap 0x10,grow 8,zero 0} and
// stored into the slot; either malloc failure cleans up and returns 0 (not
// forceable). Then append (0x004c775a): the same CDynArray pattern as
// 0x004c7820 including the DEAD memmove at 0x004c76cf (EAX at 0x004c76c0
// is [EBX+4] - EBP = 0 always), 4-byte entry copied from arg1's first
// dword (LEA ESI,[ESP+0x1c] slot E+0x4 at 0x004c77f8), count++ (0x004c780a),
// return 1. When [[arg1+0x90]+0x56] != 0 the container is queue[+0x18]
// (q[6]); NULL -> return 0 (0x004c7642); the append copies `elem` bytes
// from the STACK SLOT holding arg1 (LEA ESI,[ESP+0x10] slot E-0x8,
// 0x004c763a/0x004c76da) - the fixture pins elem 4 so the entry is exactly
// the arg1 pointer (pool-stable across sides).
// Arms: 0 flag 0 -> return 1 untouched; 1 q[6] NULL -> 0; 2 q[6] append
// (st.buf data); 3 lazy create + append into queue[0][arg2] (heap hdr/data
// land in the st.buf array: read, check, free, zero the slot); 4 full
// heap header in queue[0][arg2] -> realloc leg (cap+grow, entry at the new
// tail, zeroInit flag 0 so the tail is NOT zeroed).
RE_SELFTEST(0x004c7610, "CSceneRenderQueue_EnqueueUnitModelInstance", 150)
{
    // M136ad 2026-11-24: 0x0056f974 SmartHeap residue class - the queue
    // records are st.buf-backed here; the control block is pure churn.
    st.ignore(0x0056f920, 0x400);
    typedef int32_t (__attribute__((thiscall)) *Fn)(void *, void *, uint32_t);
    uint32_t *q = (uint32_t *)st.buf(0, 0x28);
    uint32_t *q0 = (uint32_t *)st.buf(4, 0x1f8);                // unit array (126 slots)
    uint32_t *hdrS = (uint32_t *)st.buf(1, 0x18);               // st.buf header (mode 2)
    uint8_t *dataS = (uint8_t *)st.buf(2, 0x80);                // its data block
    st.fill(dataS, 0x80);
    uint8_t *rec = (uint8_t *)st.buf(3, 0x94);
    st.fill(rec, 0x94);
    uint8_t *sub = (uint8_t *)st.buf(5, 0x5a);                  // rec+0x90 target
    memset(sub, 0, 0x5a);
    uint32_t mode = st.range(0, 4);
    uint32_t flag = (mode == 0 ? 0u : 1u);
    uint32_t subflag = (mode <= 2 ? 1u : 0u);
    uint32_t slot = st.range(0, 125);
    q[0] = (uint32_t)(uintptr_t)q0;
    q[9] = flag;                                               // +0x24
    *(uint32_t *)(rec + 0x90) = (uint32_t)(uintptr_t)sub;
    *(uint32_t *)(sub + 0x56) = subflag;
    uint32_t cnt = st.range(0, 3);
    uint8_t *heapData = NULL; uint32_t *heapHdr = NULL;        // mode 4 pre-baked
    if (mode == 1) q[6] = 0;                                   // +0x18 NULL -> 0
    if (mode == 2) {
        memset(hdrS, 0, 0x18);
        hdrS[0] = (uint32_t)(uintptr_t)dataS; hdrS[1] = cnt; hdrS[2] = 4;
        hdrS[3] = 4; hdrS[4] = 0; hdrS[5] = 0;
        q[6] = (uint32_t)(uintptr_t)hdrS;
    }
    if (mode == 4) {                                           // full: realloc leg
        heapHdr = (uint32_t *)crt_malloc(0x18);
        heapData = (uint8_t *)crt_malloc(4 * 0x10);
        st.fill(heapData, 4 * 0x10);
        heapHdr[0] = (uint32_t)(uintptr_t)heapData; heapHdr[1] = 0x10;
        heapHdr[2] = 4; heapHdr[3] = 0x10; heapHdr[4] = 8; heapHdr[5] = 0;
        q0[slot] = (uint32_t)(uintptr_t)heapHdr;
    }
    int32_t r = st.call<Fn>(q, rec, slot);
    st.ret(r == (mode == 1 ? 0 : 1));
    if (mode == 0) {
        st.ret_bytes(q0, 0x1f8);                               // array untouched
    }
    if (mode == 2) {
        st.ret(hdrS[1] == cnt + 1);                            // count++
        st.ret_bytes(dataS + 4 * cnt, 4);                      // entry = rec (arg1) ptr
        st.ret(hdrS[0] == (uint32_t)(uintptr_t)dataS);
        st.ret_bytes(hdrS + 2, 0x10);                          // elem/cap/grow/zero same
        hdrS[0] = 0;
    }
    if (mode == 3) {                                           // lazy create leg
        uint32_t *h = (uint32_t *)q0[slot];
        st.ret(h != 0);
        if (h) {
            st.ret(h[1] == 1 && h[2] == 4 && h[3] == 0x10 && h[4] == 8 && h[5] == 0);
            void *d = (void *)h[0];
            st.ret(d != 0);
            if (d) st.ret_bytes((uint8_t *)d, 4);              // entry = arg1 dword
            crt_free(d); crt_free(h);
        }
        q0[slot] = 0;
    }
    if (mode == 4) {                                           // realloc leg
        uint32_t *h = (uint32_t *)q0[slot];
        st.ret(h == heapHdr);                                  // slot not replaced
        st.ret(h[1] == 0x11 && h[3] == 0x18);                  // count++, cap+=8
        void *np = (void *)h[0];
        st.ret(np != 0);
        if (np)
            st.ret_bytes((uint8_t *)np + 4 * 0x10, 4);         // entry at old cap
        crt_free(np); crt_free(h);
        q0[slot] = 0;
    }
    q[0] = 0; q[6] = 0;                                        // st.buf ptrs out
}

// 0x004c78f0 CSceneRenderQueue_EnqueueMiscModelInstance (full asm dump this
// session): ECX = queue, two stack args (RET 8). Same 0x004c78f0-0x004c7911
// gate as 0x004c7610 ([queue+0x24] flag, [[arg1+0x90]+0x56]).
// Primary legs (flag != 0 && sub != 0): arg2 == 0x3d (0x004c7917) selects
// queue[+0x20] (q[8]), else queue[+0x1c] (q[7]); NULL -> return 0
// (0x004c792d/0x004c79d9). Append pattern identical to 0x004c7820
// (realloc CALL 0x005231c0 at 0x004c7959/0x004ca05, dead memmove at
// 0x004c79ba/0x004c7a66: EAX at 0x004c79ab/0x004c7a57 is always 0), entry
// copied from the stack slot holding arg1 (slot E-0x8 at 0x004c79c5/
// 0x004c7a71) - fixture pins elem 4 so that is the arg1 pointer;
// count++ 0x004c7a87, return 1.
// Alt leg (sub == 0; flag == 0 returns 1 at 0x004c7aab): indexes queue[+4]
// (misc array) at arg2*4; empty slot -> lazy container (malloc 0x18 +
// malloc 0x40, {data,0,4,0x10,8,0}, 0x004c7abe-0x004c7b0c), then INSTEAD of
// the inline append it CALLs the shared dynarray-insert 0x00409c40 with
// (header, &stack-slot(arg1), pos -1) at 0x004c7b24 and returns its EAX.
// The fixture pre-arms slot-empty (create leg; heap hdr freed afterwards)
// and slot-full (hit leg: st.buf header with data st.buf, cnt < cap so the
// helper takes no realloc path).
// Arms: 0 flag 0 -> 1 untouched; 1 q[7] NULL -> 0; 2 q[7] append;
// 3 q[8] append (arg2 == 0x3d); 4 misc slot create + 0x00409c40 append;
// 5 misc slot hit + 0x00409c40 append.
RE_SELFTEST(0x004c78f0, "CSceneRenderQueue_EnqueueMiscModelInstance", 150)
{
    // M136ad 2026-11-24: same 0x0056f974 residue class (see 0x004c7610 note).
    st.ignore(0x0056f920, 0x400);
    typedef int32_t (__attribute__((thiscall)) *Fn)(void *, void *, uint32_t);
    uint32_t *q = (uint32_t *)st.buf(0, 0x28);
    uint32_t *q1 = (uint32_t *)st.buf(4, 0x100);                // misc array (64 slots)
    uint32_t *hdrS = (uint32_t *)st.buf(1, 0x18);
    uint8_t *dataS = (uint8_t *)st.buf(2, 0x80);
    st.fill(dataS, 0x80);
    uint8_t *rec = (uint8_t *)st.buf(3, 0x94);
    st.fill(rec, 0x94);
    uint8_t *sub = (uint8_t *)st.buf(5, 0x5a);
    memset(sub, 0, 0x5a);
    uint32_t mode = st.range(0, 5);
    uint32_t flag = (mode == 0 ? 0u : 1u);
    uint32_t subflag = (mode <= 3 ? 1u : 0u);
    uint32_t slot = (mode == 3 ? 0x3du : st.range(0, 60));     // never 0x3d elsewhere
    q[1] = (uint32_t)(uintptr_t)q1;                            // +0x04 misc array
    q[9] = flag;                                               // +0x24
    *(uint32_t *)(rec + 0x90) = (uint32_t)(uintptr_t)sub;
    *(uint32_t *)(sub + 0x56) = subflag;
    uint32_t cnt = st.range(0, 3);
    if (mode >= 1 && mode <= 3) {
        memset(hdrS, 0, 0x18);
        hdrS[0] = (uint32_t)(uintptr_t)dataS; hdrS[1] = cnt; hdrS[2] = 4;
        hdrS[3] = 4; hdrS[4] = 0; hdrS[5] = 0;
        if (mode == 1) { q[7] = 0; }                           // +0x1c NULL
        if (mode == 2) { q[7] = (uint32_t)(uintptr_t)hdrS; }
        if (mode == 3) { q[8] = (uint32_t)(uintptr_t)hdrS; }   // +0x20
    }
    if (mode == 5) {                                           // misc slot hit
        memset(hdrS, 0, 0x18);
        hdrS[0] = (uint32_t)(uintptr_t)dataS; hdrS[1] = cnt; hdrS[2] = 4;
        hdrS[3] = 4; hdrS[4] = 0; hdrS[5] = 0;
        q1[slot] = (uint32_t)(uintptr_t)hdrS;                  // st.buf hdr: cnt<cap
    }
    int32_t r = st.call<Fn>(q, rec, slot);
    st.ret(r == (mode == 1 ? 0 : 1));                          // 0x00409c40 returns 1
    if (mode == 0) st.ret_bytes(q1, 0x100);                    // array untouched
    if (mode == 2 || mode == 3) {
        st.ret(hdrS[1] == cnt + 1);
        st.ret_bytes(dataS + 4 * cnt, 4);                      // entry = arg1 ptr
        st.ret(hdrS[0] == (uint32_t)(uintptr_t)dataS);
        hdrS[0] = 0;
    }
    if (mode == 4) {                                           // lazy create + helper
        uint32_t *h = (uint32_t *)q1[slot];
        st.ret(h != 0);
        if (h) {
            st.ret(h[1] == 1 && h[2] == 4 && h[3] == 0x10 && h[4] == 8 && h[5] == 0);
            void *d = (void *)h[0];
            st.ret(d != 0);
            if (d) st.ret_bytes((uint8_t *)d, 4);              // entry = arg1 dword
            crt_free(d); crt_free(h);
        }
        q1[slot] = 0;
    }
    if (mode == 5) {
        st.ret(hdrS[1] == cnt + 1);                            // helper incremented
        st.ret_bytes(dataS + 4 * cnt, 4);
        hdrS[0] = 0;
    }
    q[1] = 0; q[7] = 0; q[8] = 0;
}
