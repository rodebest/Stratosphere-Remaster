// Stratosphere rebuild - src/selftest/st_terrain.cpp
//
// Differential self-tests for the I48 chunk-1 hooks of src/game/terrain.cpp
// (PREP P064a, reply M064_reply.txt): 0x0045eec0, 0x0045efd0, 0x0045f180,
// 0x0045f1a0. 0x0045f1c0 is NOT TESTABLE (Direct3D device draw through the
// render context at 0x005fd490) and is checked against the asm instead.
//
// Structs reused from the game headers: CGroundVisibleSet / CGroundTileCell
// (world.h), CFogTableManager (sky.h). The 0x20-byte vertex record struct is
// local to terrain.cpp, so this TU keeps its own matching view (StGroundVertex).
#include "../core/selftest.h"
#include "../game/world.h"
#include "../game/sky.h"
#include "../game/scenevis.h"
#include "../game/mathtypes.h"    // Vec3f (chunk 4 tests)
#include "../game/containers.h"   // CDynArray (chaining test)
#include "../game/heightfield.h"  // CHeightfieldGrid (BuildHeightfieldFromMesh test, 128-fix-5)
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include "../data/globals.h"

struct StGroundVertex {
    float x, y, z, rhw;     // +0x00..+0x0c
    int32_t color;          // +0x10
    int32_t specular;       // +0x14
    int32_t frameStamp;     // +0x18
    float unk1c;            // +0x1c
};
static_assert(sizeof(StGroundVertex) == 0x20, "StGroundVertex size");
static_assert(offsetof(StGroundVertex, color) == 0x10, "StGroundVertex color");
static_assert(offsetof(StGroundVertex, specular) == 0x14, "StGroundVertex specular");
static_assert(offsetof(StGroundVertex, frameStamp) == 0x18, "StGroundVertex frameStamp");

static float st_terrain_float(re_st_ctx &st)
{
    return (float)((int32_t)st.range(0, 200000) - 100000) / 64.0f;
}

// 0x0045eec0 GroundFog_ApplyVertexFogColor (terrain.cpp). All values come from
// the ECX fog-manager buffer (filled randomly, gate fields then forced), pos is
// a float[3], cam a float[16]; out is a dword[8] vertex view (+0x10 = index 4,
// +0x14 = index 5). EAX (always 1) is compared too.
typedef int32_t (__attribute__((thiscall)) *GroundFog_ApplyVertexFogColor_t)(
    CFogTableManager *self, const float *pos, const float *cam, int32_t *out);
RE_SELFTEST(0x0045eec0, "GroundFog_ApplyVertexFogColor", 400)
{
    CFogTableManager *ctx = (CFogTableManager *)st.buf(0, sizeof(CFogTableManager));
    float *pos = (float *)st.buf(1, 3 * sizeof(float));
    float *cam = (float *)st.buf(2, 16 * sizeof(float));
    int32_t *out = (int32_t *)st.buf(3, 8 * sizeof(int32_t));

    st.fill(ctx, sizeof(CFogTableManager));
    st.fill(out, 8 * sizeof(int32_t));

    uint32_t modePick = st.range(0, 4);
    ctx->fogMode = (modePick <= 3) ? (int32_t)modePick : (int32_t)st.rand();
    ctx->hw_table_fog = (st.range(0, 4) == 0) ? (int32_t)st.rand() : 0;
    ctx->table_fog_ok = (st.range(0, 4) == 0) ? (int32_t)st.rand() : 0;
    ctx->start_sq = st_terrain_float(st);
    ctx->range_term = (float)((int32_t)st.range(0, 2000) - 1000) / 1024.0f;

    for (int i = 0; i < 3; ++i) pos[i] = st_terrain_float(st);
    for (int i = 0; i < 16; ++i) cam[i] = st_terrain_float(st);

    st.ret(st.call<GroundFog_ApplyVertexFogColor_t>(ctx, pos, cam, out));
}

// 0x0045efd0 GroundTileCell_TransformSingleSubTileVertex (terrain.cpp). The
// whole output record is compared (x/y/z/rhw/color/specular/stamp/+0x1c), so
// every projection and clamp global is seeded randomly: the fog object at
// 0x005be600, the screen globals 0x005ac8c0..0x005ac958, the recip numerator
// 0x0053c198 and the 0x005ac068 sub-vertex offset pairs.
typedef void (__attribute__((thiscall)) *GroundTileCell_TransformSingleSubTileVertex_t)(
    const float *cell, uint32_t frame, int32_t sub, const float *cam, const float *m,
    StGroundVertex *out);
RE_SELFTEST(0x0045efd0, "GroundTileCell_TransformSingleSubTileVertex", 400)
{
    float *cell = (float *)st.buf(0, 3 * sizeof(float));
    float *cam = (float *)st.buf(1, 16 * sizeof(float));
    float *m = (float *)st.buf(2, 16 * sizeof(float));
    StGroundVertex *out = (StGroundVertex *)st.buf(3, sizeof(StGroundVertex));

    st.fill(out, sizeof(StGroundVertex));
    for (int i = 0; i < 3; ++i) cell[i] = st_terrain_float(st);
    for (int i = 0; i < 16; ++i) cam[i] = st_terrain_float(st);
    for (int i = 0; i < 16; ++i) m[i] = st_terrain_float(st);
    if (m[15] == 0.0f) m[15] = 1.0f;

    uint32_t frame = st.rand();
    if (st.range(0, 7) == 0) {
        out->frameStamp = (int32_t)frame;          // early-return path
    } else if (out->frameStamp == (int32_t)frame) {
        out->frameStamp = (int32_t)frame ^ 1;      // force the transform path
    }
    int32_t sub = (int32_t)st.range(0, 8);

    // g_GroundRecipNumerator 0x0053c198 is NOT seeded: it is a .rdata constant
    // (world.h:162 `const float`, the FDIVR operand at 0x0045f0e4), writing it
    // access-violates - the first version of this test did exactly that and the
    // runner reported "all cases faulted the same way on both sides".
    g_GroundXBias = st_terrain_float(st);      // g_GroundXBias
    g_GroundXScale = st_terrain_float(st);      // g_GroundXScale
    g_GroundClampMinY = st_terrain_float(st);      // g_GroundClampMinY
    g_GroundYBias = st_terrain_float(st);      // g_GroundYBias
    g_GroundYScale = st_terrain_float(st);      // g_GroundYScale
    g_GroundClampFlag = (int32_t)st.range(0, 1); // g_GroundClampFlag

    // the fixed fog object 0x005be600 = CFogTableManager (fogMode / +0x10 / +0x1c
    // gate, start_sq +0x2c, range_term +0x30, the 96-entry table at +0x40)
    uint32_t modePick = st.range(0, 4);
    *(int32_t *)g_FogTableManager_5be600 = (modePick <= 3) ? (int32_t)modePick : (int32_t)st.rand();
    g_n_5be610 = (st.range(0, 4) == 0) ? (int32_t)st.rand() : 0;
    g_n_5be61c = (st.range(0, 4) == 0) ? (int32_t)st.rand() : 0;
    g_ShadowDistBase = st_terrain_float(st);
    g_ShadowDistScale = (float)((int32_t)st.range(0, 2000) - 1000) / 1024.0f;
    st.fill(g_ShadowRamp, 0x60 * sizeof(int32_t));
    for (int i = 0; i < 18; ++i) {
        (g_GroundSubVertOfs)[i] = st_terrain_float(st);   // 9 (X,Z) pairs
    }

    st.call<GroundTileCell_TransformSingleSubTileVertex_t>(cell, frame, sub, cam, m, out);
}

// 0x0045f180 GroundVisibleSet_GetSubVertexPtr (terrain.cpp): base + sub_idx[k]<<5.
typedef int32_t (__attribute__((thiscall)) *GroundVisibleSet_GetSubVertexPtr_t)(
    CGroundVisibleSet *self, int32_t base, int32_t sub);
RE_SELFTEST(0x0045f180, "GroundVisibleSet_GetSubVertexPtr", 300)
{
    CGroundVisibleSet *self = (CGroundVisibleSet *)st.buf(0, sizeof(CGroundVisibleSet));
    st.fill(self, sizeof(CGroundVisibleSet));
    int32_t base = (int32_t)st.rand();
    int32_t sub = (int32_t)st.range(0, 8);
    st.ret(st.call<GroundVisibleSet_GetSubVertexPtr_t>(self, base, sub));
}

// 0x0045f1a0 GroundVisibleSet_GetTileBaseVertexIndex (terrain.cpp):
// ((y - min_y) * tile_row_stride - min_x + x) << 1, unsigned wrap included.
typedef int32_t (__attribute__((thiscall)) *GroundVisibleSet_GetTileBaseVertexIndex_t)(
    CGroundVisibleSet *self, int32_t x, int32_t y);
RE_SELFTEST(0x0045f1a0, "GroundVisibleSet_GetTileBaseVertexIndex", 300)
{
    CGroundVisibleSet *self = (CGroundVisibleSet *)st.buf(0, sizeof(CGroundVisibleSet));
    st.fill(self, sizeof(CGroundVisibleSet));
    int32_t x = (int32_t)st.rand();
    int32_t y = (int32_t)st.rand();
    st.ret(st.call<GroundVisibleSet_GetTileBaseVertexIndex_t>(self, x, y));
}

// ===================== chunk 2 (PREP P064b, session 248) =====================

// 0x0045f4d0 GroundVisibleSet_ResetVertexColors (terrain.cpp): color = -1 and
// specular = 0 over vb_count; early return when vb is NULL (20% of cases).
typedef void (__attribute__((thiscall)) *GroundVisibleSet_ResetVertexColors_t)(CGroundVisibleSet *);
RE_SELFTEST(0x0045f4d0, "GroundVisibleSet_ResetVertexColors", 200)
{
    CGroundVisibleSet *self = (CGroundVisibleSet *)st.buf(0, sizeof(CGroundVisibleSet));
    StGroundVertex *vb = (StGroundVertex *)st.buf(1, 32 * sizeof(StGroundVertex));
    st.fill(self, sizeof(CGroundVisibleSet));
    st.fill(vb, 32 * sizeof(StGroundVertex));

    self->vb_count = (int32_t)st.range(0, 35) - 3;
    self->vb = st.range(0, 4) == 0 ? NULL : (uint8_t *)vb;

    st.call<GroundVisibleSet_ResetVertexColors_t>(self);
}

// 0x0045f5f0 GroundVisibleSet_ClearVertexFrameStamps (terrain.cpp): zeroes
// +0x18 of every record and frame_stamp (+0x2c). No NULL check on vb in the
// original, so vb is only NULL when vb_count <= 0.
typedef void (__attribute__((thiscall)) *GroundVisibleSet_ClearVertexFrameStamps_t)(CGroundVisibleSet *);
RE_SELFTEST(0x0045f5f0, "GroundVisibleSet_ClearVertexFrameStamps", 200)
{
    CGroundVisibleSet *self = (CGroundVisibleSet *)st.buf(0, sizeof(CGroundVisibleSet));
    StGroundVertex *vb = (StGroundVertex *)st.buf(1, 32 * sizeof(StGroundVertex));
    st.fill(self, sizeof(CGroundVisibleSet));
    st.fill(vb, 32 * sizeof(StGroundVertex));

    self->vb_count = (int32_t)st.range(0, 35) - 3;
    self->vb = (self->vb_count <= 0 && st.range(0, 1) == 0) ? NULL : (uint8_t *)vb;

    st.call<GroundVisibleSet_ClearVertexFrameStamps_t>(self);
}

// 0x0045fbd0 GroundTileMap_SetTextureAndBlendTables (terrain.cpp): copies the
// three dwords at arg3/arg4 into the globals at 0x005ac8d0 / 0x005ac8b0 (same
// writes on both sides; only the call ABI and the source reads are compared).
typedef void (__attribute__((stdcall)) *GroundTileMap_SetTextureAndBlendTables_t)(
    int32_t, int32_t, const uint32_t *, const uint32_t *);
RE_SELFTEST(0x0045fbd0, "GroundTileMap_SetTextureAndBlendTables", 200)
{
    uint32_t *tex = (uint32_t *)st.buf(0, 3 * sizeof(uint32_t));
    uint32_t *blend = (uint32_t *)st.buf(1, 3 * sizeof(uint32_t));
    st.fill(tex, 3 * sizeof(uint32_t));
    st.fill(blend, 3 * sizeof(uint32_t));

    int32_t u0 = (int32_t)st.rand();
    int32_t u1 = (int32_t)st.rand();
    st.call<GroundTileMap_SetTextureAndBlendTables_t>(u0, u1, tex, blend);
}

// 0x0045fe70 GroundTileMap_SetRenderMode (terrain.cpp): stores mode at
// m_nMarkMode (+0xc4) and returns 1 (all of CGroundTileMap is compared).
typedef int32_t (__attribute__((thiscall)) *GroundTileMap_SetRenderMode_t)(
    CGroundTileMap *, int32_t, int32_t, int32_t);
RE_SELFTEST(0x0045fe70, "GroundTileMap_SetRenderMode", 200)
{
    CGroundTileMap *self = (CGroundTileMap *)st.buf(0, sizeof(CGroundTileMap));
    st.fill(self, sizeof(CGroundTileMap));

    int32_t u0 = (int32_t)st.rand();
    int32_t u1 = (int32_t)st.rand();
    int32_t mode = st.range(0, 1) ? self->m_nMarkMode : (int32_t)st.rand();
    st.ret(st.call<GroundTileMap_SetRenderMode_t>(self, u0, u1, mode));
}

// 0x004602c0: thiscall(uint32_t *self, int32_t *cnt, int32_t key) -> int32_t, RET 8
typedef int32_t (__attribute__((thiscall)) *SectorListSmall_AddOrIncrementSectorFn)(
    uint32_t *self, int32_t *cnt, int32_t key);

RE_SELFTEST(0x004602c0, "SectorListSmall_AddOrIncrementSector", 500)
{
    uint32_t *self = (uint32_t *)st.buf(0, 0x20);
    st.fill(self, 0x20);
    int32_t *cnt = (int32_t *)st.buf(1, 0x20);
    st.fill(cnt, 0x20);

    int32_t key;
    // 25% chance cnt is NULL to verify NULL-pointer guard
    if (st.range(0, 3) == 0) {
        cnt = NULL;
        key = (int32_t)st.rand();
    } else {
        // Range cnt[0] across empty (0), partial (1..3), and full (>=4) states
        cnt[0] = (int32_t)st.range(0, 5);

        // 50% chance key matches one of self[1..4], 50% chance random
        if (st.range(0, 1) == 0) {
            uint32_t slot = st.range(1, 4);
            key = (int32_t)self[slot];
        } else {
            key = (int32_t)st.rand();
        }
    }

    st.ret(st.call<SectorListSmall_AddOrIncrementSectorFn>(self, cnt, key));
}

// ---------------------------------------------------------------------------
// I49 chunk 2 (PREP P065c, reply M065_reply.txt): 0x00461540.
// The rebuilt body lives in src/game/terrain.cpp (MeshSlice_InitSignLookupTable).
// The differential check is strong here without naming the fields: the runner
// compares strat.exe's whole .data/.bss after each side, so all 27 table dwords
// (0x005aca00..0x005aca68) and the ready flag at 0x005aca6c are covered.
// ---------------------------------------------------------------------------

typedef void *(__attribute__((thiscall)) *MeshSlice_InitSignLookupTableFn)(void *self);

RE_SELFTEST(0x00461540, "MeshSlice_InitSignLookupTable", 100)
{
    void *dummy = st.buf(0, 16);
    st.fill(dummy, 16);
    // half the cases take the build path, half the "already built" early out
    g_SignTableReady = (int32_t)st.range(0, 1);
    st.ret(st.call<MeshSlice_InitSignLookupTableFn>(dummy));
}

// ===================== chunk 4 (PREP P065g, session 257) =====================

// TU-local record copies (layouts pinned in src/game/terrain.cpp).
struct StMeshSliceEdge {
    void    *vtable;
    int32_t  vStart;
    int32_t  vEnd;
    int32_t  unk_0x0c;
    unsigned char unk_0x10[0x0c];
};
static_assert(sizeof(StMeshSliceEdge) == 0x1c, "StMeshSliceEdge size");

struct StMeshColliderBuilder {
    void      *vtable;
    unsigned char base_0x04[0x78];
    CDynArray *arr7c;
    int32_t     flag80;
    CDynArray  *arr84;
    int32_t     flag88;
    CDynArray  *arr8c;
    int32_t     flag90;
    void       *obj94;
};
static_assert(offsetof(StMeshColliderBuilder, arr8c) == 0x8c, "arr8c offset");

// 0x00462e20 Vec3f_Equals: equal-or-unordered on x/y/z (x87 FCOMP +
// TEST AH,0x44). Random bit patterns (incl. NaN/inf) plus forced-equal cases.
typedef int (__attribute__((thiscall)) *Vec3f_EqualsFn)(const Vec3f *self, const Vec3f *other);
RE_SELFTEST(0x00462e20, "Vec3f_Equals", 400)
{
    Vec3f *self = (Vec3f *)st.buf(0, sizeof(Vec3f));
    Vec3f *other = (Vec3f *)st.buf(1, sizeof(Vec3f));
    st.fill(self, sizeof(Vec3f));
    if (st.range(0, 1)) {
        *other = *self;
    } else {
        st.fill(other, sizeof(Vec3f));
        if (st.range(0, 1)) other->x = self->x;
        if (st.range(0, 1)) other->y = self->y;
        if (st.range(0, 1)) other->z = self->z;
    }
    st.ret(st.call<Vec3f_EqualsFn>(self, other));
}

// 0x00462e60 MeshSliceEdge_Equals: vStart and vEnd must match.
typedef int (__attribute__((thiscall)) *MeshSliceEdge_EqualsFn)(const StMeshSliceEdge *self, const StMeshSliceEdge *other);
RE_SELFTEST(0x00462e60, "MeshSliceEdge_Equals", 400)
{
    StMeshSliceEdge *self = (StMeshSliceEdge *)st.buf(0, sizeof(StMeshSliceEdge));
    StMeshSliceEdge *other = (StMeshSliceEdge *)st.buf(1, sizeof(StMeshSliceEdge));
    st.fill(self, sizeof(StMeshSliceEdge));
    if (st.range(0, 1)) {
        *other = *self;
    } else {
        st.fill(other, sizeof(StMeshSliceEdge));
        if (st.range(0, 1)) other->vStart = self->vStart;
        if (st.range(0, 1)) other->vEnd = self->vEnd;
    }
    st.ret(st.call<MeshSliceEdge_EqualsFn>(self, other));
}

// 0x00462e90 MeshSliceEdge_Ctor: vtable 0x0053c2ac, +0x0c cleared, EAX = this
// (buffer diffs cover the stores).
typedef StMeshSliceEdge *(__attribute__((thiscall)) *MeshSliceEdge_CtorFn)(StMeshSliceEdge *self);
RE_SELFTEST(0x00462e90, "MeshSliceEdge_Ctor", 300)
{
    StMeshSliceEdge *edge = (StMeshSliceEdge *)st.buf(0, sizeof(StMeshSliceEdge));
    st.fill(edge, sizeof(StMeshSliceEdge));
    st.ret(st.call<MeshSliceEdge_CtorFn>(edge));
}

// 0x00462ea0 MeshSliceEdge_BaseDtor: only the vtable changes to 0x0053c2b0.
typedef void (__attribute__((thiscall)) *MeshSliceEdge_BaseDtorFn)(StMeshSliceEdge *self);
RE_SELFTEST(0x00462ea0, "MeshSliceEdge_BaseDtor", 300)
{
    StMeshSliceEdge *edge = (StMeshSliceEdge *)st.buf(0, sizeof(StMeshSliceEdge));
    st.fill(edge, sizeof(StMeshSliceEdge));
    st.call<MeshSliceEdge_BaseDtorFn>(edge);
}

// 0x00462eb0 Vec3f_IsDistanceXZSquaredLessThan: dx makes a float round-trip,
// dz stays extended, unordered counts as below. Random bits incl. NaN thr in
// a quarter of the cases.
typedef int (__attribute__((fastcall)) *Vec3f_IsDistanceXZFn)(const Vec3f *self, const Vec3f *other, float thr);
RE_SELFTEST(0x00462eb0, "Vec3f_IsDistanceXZSquaredLessThan", 400)
{
    Vec3f *self = (Vec3f *)st.buf(0, sizeof(Vec3f));
    Vec3f *other = (Vec3f *)st.buf(1, sizeof(Vec3f));
    st.fill(self, sizeof(Vec3f));
    st.fill(other, sizeof(Vec3f));
    float thr;
    if (st.range(0, 3) == 0) {
        uint32_t bits = st.rand();
        memcpy(&thr, &bits, 4);
    } else {
        thr = (float)((int32_t)st.range(0, 10000)) / 10.0f;
    }
    st.ret(st.call<Vec3f_IsDistanceXZFn>(self, other, thr));
}

// 0x00462f00 MeshColliderBuilder_ChainSliceEdgesIntoLoops: the greedy
// chaining over arr8c (reversal + slot swaps + unmatched list). The edge
// buffers, pointer slots and outList/outCount are all st.buf memory and
// get compared after the call.
typedef int (__attribute__((thiscall)) *ChainSliceEdgesFn)(StMeshColliderBuilder *self, int32_t *outList, int32_t *outCount);
RE_SELFTEST(0x00462f00, "MeshColliderBuilder_ChainSliceEdgesIntoLoops", 300)
{
    StMeshColliderBuilder *builder = (StMeshColliderBuilder *)st.buf(0, sizeof(StMeshColliderBuilder));
    st.fill(builder, sizeof(StMeshColliderBuilder));

    CDynArray *arr = (CDynArray *)st.buf(1, sizeof(CDynArray));
    st.fill(arr, sizeof(CDynArray));

    const int kMaxEdges = 8;
    int32_t count = (int32_t)st.range(0, kMaxEdges);
    arr->nCount = count;
    arr->nElemSize = (int32_t)sizeof(StMeshSliceEdge *);

    StMeshSliceEdge **edgePtrs = (StMeshSliceEdge **)st.buf(2, kMaxEdges * sizeof(StMeshSliceEdge *));
    arr->pData = edgePtrs;
    // M135l (session 513): the arr8c == NULL arm (00462f0c TEST/JZ -> the
    // 00462f1e store-zero block -> n = 0 -> 00462f3f JLE return). All the OTHER
    // unreached blocks of this function are provably dead: once n > 1 every
    // inline element-pointer access keeps arr8c != NULL (it is never reloaded
    // from elsewhere), uses index i-1/j/i in 0..n-1 (j < n by the loop bound,
    // i >= 1), so the arr-NULL (XOR ECX), index<0 (count-1 clamp) and
    // index>=count (NULL) arms of the 00462fb1..00463157 access idiom are
    // unreachable; the exhaustion path (00462fde JL) never enters them with
    // j == n. 58/79 + this arm is the ceiling.
    builder->arr8c = (st.range(0, 3) == 0) ? NULL : arr;

    StMeshSliceEdge *edges = (StMeshSliceEdge *)st.buf(3, kMaxEdges * sizeof(StMeshSliceEdge));
    for (int i = 0; i < kMaxEdges; i++) {
        edgePtrs[i] = &edges[i];
        edges[i].vtable = VT_MESHSLICEEDGE_CTOR;
        edges[i].unk_0x0c = 0;
        edges[i].vStart = (int32_t)st.range(0, 6);
        edges[i].vEnd = (int32_t)st.range(0, 6);
    }

    int32_t *outList = (int32_t *)st.buf(4, (kMaxEdges + 1) * sizeof(int32_t));
    int32_t *outCount = (int32_t *)st.buf(5, sizeof(int32_t));
    *outCount = -1;

    st.ret(st.call<ChainSliceEdgesFn>(builder, outList, outCount));
}

// 0x004631b0 Polygon2D_RemoveColinearVertices: count 0..9 random vertices,
// with a midpoint inserted on the line through its neighbours in half the
// count >= 3 cases to force removals. The pts buffer and the new count are
// compared.
typedef int (__attribute__((stdcall)) *RemoveColinearFn)(float *pts, int32_t count);
RE_SELFTEST(0x004631b0, "Polygon2D_RemoveColinearVertices", 300)
{
    const int kMaxVerts = 10;
    int32_t count = (int32_t)st.range(0, kMaxVerts);
    float *pts = (float *)st.buf(0, kMaxVerts * 3 * sizeof(float));
    st.fill(pts, kMaxVerts * 3 * sizeof(float));

    if (count >= 3 && st.range(0, 1)) {
        int32_t idx = (int32_t)st.range(0, count - 3);
        pts[3 * (idx + 1) + 0] = (pts[3 * idx + 0] + pts[3 * (idx + 2) + 0]) * 0.5f;
        pts[3 * (idx + 1) + 1] = (pts[3 * idx + 1] + pts[3 * (idx + 2) + 1]) * 0.5f;
        pts[3 * (idx + 1) + 2] = (pts[3 * idx + 2] + pts[3 * (idx + 2) + 2]) * 0.5f;
    }

    st.ret(st.call<RemoveColinearFn>(pts, count));
}

// 0x00463470 Polygon2D_EnsureClockwiseWinding: count 0..24, up to 32 vertices.
// Quarter raw-bit floats (NaN/Inf winding decisions), rest small finite floats.
// The pts buffer is compared after the call.
typedef void (__attribute__((stdcall)) *EnsureClockwiseWindingFn)(float *pts, int count);
RE_SELFTEST(0x00463470, "Polygon2D_EnsureClockwiseWinding", 500)
{
    int count = (int)st.range(0, 24);
    size_t maxVerts = 32;
    float *pts = (float *)st.buf(0, maxVerts * 3 * sizeof(float));
    if (st.range(0, 3) == 0) {
        st.fill(pts, maxVerts * 3 * sizeof(float));
    } else {
        for (size_t i = 0; i < maxVerts * 3; ++i) {
            pts[i] = (float)((int32_t)st.range(0, 10000) - 5000) * 0.1f;
        }
    }
    st.call<EnsureClockwiseWindingFn>(pts, count);
}

// ---------------------------------------------------------------------------
// T18 (session 279): the last four terrain.cpp candidates. Local view of
// TileMapImage (terrain.cpp:1123-1137: +0x00 blockSize, +0x04 width,
// +0x08 height, +0x0c cols, +0x10 rows, +0x14 data).
// ---------------------------------------------------------------------------

struct StTileMapImage {
    int32_t blockSize;   // +0x00
    int32_t width;       // +0x04
    int32_t height;      // +0x08
    int32_t cols;        // +0x0c
    int32_t rows;        // +0x10
    uint8_t *data;       // +0x14
};
static_assert(sizeof(StTileMapImage) == 0x18, "StTileMapImage size");
static_assert(offsetof(StTileMapImage, cols) == 0x0c, "StTileMapImage cols");
static_assert(offsetof(StTileMapImage, rows) == 0x10, "StTileMapImage rows");
static_assert(offsetof(StTileMapImage, data) == 0x14, "StTileMapImage data");

// 0x00460bb0 SectorListSmall_SetSectorAt: thiscall(self, index, value), RET 8
// (callee pops, 0x00460bbf/0x00460bca; reached only through small-vtable slot
// +0x14 = 0x00460bb0 at 0x0053c214). index 0 stores [ECX+4] (0x00460bbc),
// index != 0 stores [ECX+EAX*4+4] (0x00460bc6) - the same effective store at
// this+4+4*index, no bounds check. self sits at +0x80 of the compared buffer
// so index -30..30 still lands inside it (byte offsets 4..252).
typedef void (__attribute__((thiscall)) *SetSectorAt_t)(uint32_t *, int32_t, int32_t);
RE_SELFTEST(0x00460bb0, "SectorListSmall_SetSectorAt", 400)
{
    uint32_t *buf = (uint32_t *)st.buf(0, 0x100);
    st.fill(buf, 0x100);
    uint32_t *self = buf + 0x20;
    int32_t index = (int32_t)st.range(0, 60) - 30;
    int32_t value = (int32_t)st.rand();
    st.call<SetSectorAt_t>(self, index, value);
}

// 0x00460ee0 TileMapImage_ReplaceZeroBytesWithOne: thiscall(self), plain RET.
// data NULL skips (0x00460ee6 JZ); n = width*height by IMUL (0x00460eed) and
// JLE skips (0x00460ef3); the loop re-reads self+0x14 per iteration
// (0x00460ef5) and maps each 0 byte to 1 (0x00460efa-0x00460f01). w,h in
// 0..19 keep n <= 361 inside the 0x400-byte data buffer; one quarter of the
// cases make each factor negative (skip arm), one quarter leave data NULL.
typedef void (__attribute__((thiscall)) *ReplaceZeros_t)(StTileMapImage *);
RE_SELFTEST(0x00460ee0, "TileMapImage_ReplaceZeroBytesWithOne", 300)
{
    StTileMapImage *img = (StTileMapImage *)st.buf(0, sizeof(StTileMapImage));
    st.fill(img, sizeof(StTileMapImage));
    uint8_t *data = (uint8_t *)st.buf(1, 0x400);
    st.fill(data, 0x400);

    img->width  = st.range(0, 3) == 0 ? -(int32_t)st.range(1, 5) : (int32_t)st.range(0, 19);
    img->height = st.range(0, 3) == 0 ? -(int32_t)st.range(1, 5) : (int32_t)st.range(0, 19);
    img->data   = st.range(0, 3) == 0 ? NULL : data;
    st.call<ReplaceZeros_t>(img);
}

// 0x00460f10 TileMapImage_ReadBlock: thiscall(self, blockX, blockY, out),
// RET 0xc. data NULL -> memset(out, 0, B*B) (0x00460f1b-0x00460f32: IMUL,
// STOSD/STOSB). Else signed IDIV wrap: blockY % rows (0x00460f42), blockX %
// cols (0x00460f4e); start = (xrem + yrem*width)*B (0x00460f51-0x00460f5c);
// the wrapping row guard 0x00460f53/0x00460f5f (142-fix-7, twin of
// WriteBlock's 127i-26 fix) skips the copy when rowStart >= (uint32)(rowStart+B):
// B <= 0 OR rowStart + B overflows INT32_MAX; row count (uint32)B
// (SUB 0x00460f63, DEC/JNZ 0x00460f8d); the byte copy is 0x00460f71-0x00460f82
// and rows advance src by width-B (0x00460f84-0x00460f8b).
// cols/rows >= 1 (no #DE), blockX/blockY >= 0 (remainders can't go negative),
// B -4..4: max source byte read = (4 + 4*9)*4 + 3*9 + 3 = 190 < 0x400.
// Overflow arm (draws unchanged): width == 9 && B >= 2 forces rows =
// 0x7fffffff, blockY = 0x7ffffffe -> rowStart = 0x7ffffffe, LEA wraps to
// <= INT32_MIN, guard skips, `out` must stay untouched (the c1_deep sweep
// case: old `for (r < B)` read data[] and faulted new-side-only).
typedef void (__attribute__((thiscall)) *ReadBlock_t)(StTileMapImage *, int32_t, int32_t, uint8_t *);
RE_SELFTEST(0x00460f10, "TileMapImage_ReadBlock", 300)
{
    StTileMapImage *img = (StTileMapImage *)st.buf(0, sizeof(StTileMapImage));
    st.fill(img, sizeof(StTileMapImage));
    uint8_t *data = (uint8_t *)st.buf(1, 0x400);
    st.fill(data, 0x400);
    uint8_t *out = (uint8_t *)st.buf(2, 0x400);
    st.fill(out, 0x400);

    int32_t B = st.range(0, 7) == 0 ? -(int32_t)st.range(1, 4) : (int32_t)st.range(0, 4);
    int32_t width = (int32_t)st.range(1, 9);
    int32_t cols  = (int32_t)st.range(1, 5);
    int32_t rows  = (int32_t)st.range(1, 5);
    if (width == 9 && B >= 2) {          // rowStart + B > INT32_MAX arm (no new draw)
        rows = 0x7fffffff;
    }
    img->blockSize = B;
    img->width  = width;
    img->cols   = cols;
    img->rows   = rows;
    img->data   = st.range(0, 3) == 0 ? NULL : data;
    int32_t bx = (int32_t)st.range(0, 2000);
    int32_t by = (int32_t)st.range(0, 2000);
    if (width == 9 && B >= 2)
        by = 0x7ffffffe;                 // (draw count unchanged; value overridden)
    st.call<ReadBlock_t>(img, bx, by, out);
}

// 0x00460fa0 TileMapImage_WriteBlock: thiscall(self, blockX, blockY, in),
// RET 0xc. Same index math (IDIV rows 0x00460fd2, IDIV cols 0x00460fde) with
// the copy reversed (in -> data, 0x00461003-0x00461013, row advance
// 0x00461015-0x0046101c); when data is NULL it zero-fills the INPUT buffer
// with B*B bytes (0x00460fab-0x00460fc2) - the quirk the rebuild keeps. Same
// bounds as the ReadBlock test: max data byte written 190 < 0x400.
// 142-fix-7: the same wrapping-guard arm as ReadBlock (width == 9 && B >= 2 ->
// rows = 0x7fffffff, blockY = 0x7ffffffe; guard 0x00460ff1 skips, `in` and
// data must stay untouched).
typedef void (__attribute__((thiscall)) *WriteBlock_t)(StTileMapImage *, int32_t, int32_t, uint8_t *);
RE_SELFTEST(0x00460fa0, "TileMapImage_WriteBlock", 300)
{
    StTileMapImage *img = (StTileMapImage *)st.buf(0, sizeof(StTileMapImage));
    st.fill(img, sizeof(StTileMapImage));
    uint8_t *data = (uint8_t *)st.buf(1, 0x400);
    st.fill(data, 0x400);
    uint8_t *in = (uint8_t *)st.buf(2, 0x400);
    st.fill(in, 0x400);

    int32_t B = st.range(0, 7) == 0 ? -(int32_t)st.range(1, 4) : (int32_t)st.range(0, 4);
    int32_t width = (int32_t)st.range(1, 9);
    int32_t cols  = (int32_t)st.range(1, 5);
    int32_t rows  = (int32_t)st.range(1, 5);
    if (width == 9 && B >= 2)
        rows = 0x7fffffff;
    img->blockSize = B;
    img->width  = width;
    img->cols   = cols;
    img->rows   = rows;
    img->data   = st.range(0, 3) == 0 ? NULL : data;
    int32_t bx = (int32_t)st.range(0, 2000);
    int32_t by = (int32_t)st.range(0, 2000);
    if (width == 9 && B >= 2)
        by = 0x7ffffffe;
    st.call<WriteBlock_t>(img, bx, by, in);
}

// ---- I91 chunk 5 (M079): the two pure-FP helpers of src/game/terrain.cpp ----

static float st_bits_f(re_st_ctx &st, uint32_t bits) { (void)st; float f; memcpy(&f, &bits, 4); return f; }

// 0x004929b0 Math2D_PointEdgeSignedArea (terrain.cpp definition, I91 c5):
// fastcall(pt ECX, start EDX, end stack) RET 4, result 80-bit in ST(0), NEVER
// rounded to float. Inputs are dyadic integers/halves (k/2, |k| <= 20000 ->
// EXACT products and diffs in 80-bit) so the differential compares pure sign
// and magnitude logic, PLUS the non-numeric modes:
//   m0 end NaN (diffs go NaN)      m1 end +INF x and -INF z (INF*INF arms)
//   m2 degenerate end==start       m3 all-equal edges (result 0 EXACT)
//   m4 random halves                m5 start x = +INF (second factor INF)
// Compared: the long double return (ret_ld = the 10 x87 bytes) via a
// long-double-typed call so BOTH sides FSTP the same way.
RE_SELFTEST(0x004929b0, "Math2D_PointEdgeSignedArea", 400)
{
    float *pt  = (float *)st.buf(0, 3 * sizeof(float));
    float *st_ = (float *)st.buf(1, 3 * sizeof(float));
    float *en  = (float *)st.buf(2, 3 * sizeof(float));
    st.fill(pt, 3 * sizeof(float));
    st.fill(st_, 3 * sizeof(float));
    st.fill(en, 3 * sizeof(float));
    int sgn = st.range(0, 1) ? 1 : -1;
    (void)st.range(0, 40000);   // was kx, never used; the draw stays so later inputs do not shift
    int64_t kz = (int32_t)st.range(0, 40000) - 20000;
    int64_t ex = (int32_t)st.range(0, 40000) - 20000, ez = (int32_t)st.range(0, 40000) - 20000;
    for (int c = 0; c < 3; c++) {
        pt[c]  = (float)((int32_t)st.range(0, 1000) - 500) * 0.5f;
        st_[c] = (float)((int32_t)st.range(0, 1000) - 500) * 0.5f;
        en[c]  = (float)((int32_t)st.range(0, 1000) - 500) * 0.5f;
    }
    uint32_t m = st.rand() & 7u;
    if (m == 0) {                       // end.x NaN -> (pt.z-end.z) NaN
        en[0] = st_bits_f(st, 0x7fc00000u);
    } else if (m == 1) {                // end.x +INF, end.z -INF
        en[0] = st_bits_f(st, 0x7f800000u);
        en[2] = st_bits_f(st, 0xff800000u);
    } else if (m == 2) {                // start == end -> both diffs feed 0s
        st_[0] = en[0]; st_[2] = en[2];
    } else if (m == 3) {                // degenerate: pt == end == start -> 0
        en[0] = st_[0]; en[2] = st_[2];
        pt[0] = st_[0]; pt[2] = st_[2];
    } else if (m == 5) {                // start.x +INF, start.z -INF
        st_[0] = st_bits_f(st, 0x7f800000u);
        st_[2] = st_bits_f(st, 0xff800000u);
    } else if (m == 4 || m == 6) {      // exact dyadic halves (default fill)
    } else {                            // m7: force one factor pair huge-exact
        pt[2]  = (float)kz * 0.5f * (float)sgn;
        en[0]  = (float)ex * 0.5f;
        st_[2] = (float)ez * 0.5f;
    }
    long double r = st.call<long double (__attribute__((fastcall)) *)(
        const float *, const float *, const float *)>(pt, st_, en);
    st.ret_ld(r);
}

// 0x004929e0 Math_SignWithEpsilon (terrain.cpp definition, I91 c5): stdcall
// one float RET 4, int in EAX. eps magnitudes are EXACTLY 2^-14 (bytes
// 17 b7 d1 b8 / 17 b7 d1 38 read from 0x0053cd08/0x0053cd0c via Ghidra THIS
// session), so dyadic values pin every arm (arm1 C0 = LT-or-NaN, arm2 fires
// only on STRICT >):
//   m0 NaN        -> -1   (the arm the REPLY got wrong)
//   m1 val == -eps exactly -> 0 (arm1 C0 clear; arm2 not >)
//   m2 val == +eps exactly -> 0 (strict > required)
//   m3 -2*eps -> -1  m4 +2*eps -> 1   (eps/2 -> 0)
//   m5/6 random ints / 2 scaled (covers 0, +-1, ...)   m7 +-0 -> 0
RE_SELFTEST(0x004929e0, "Math_SignWithEpsilon", 400)
{
    uint32_t m = st.rand() & 7u;
    float val;
    if (m == 0)      val = st_bits_f(st, (st.rand() & 1) ? 0x7fc00000u : 0xffc00000u);
    else if (m == 1) val = -0.00006103515625f;                    // -2^-14 EXACT == negEps
    else if (m == 2) val =  0.00006103515625f;                    // +2^-14 EXACT == posEps
    else if (m == 3) val = -0.0001220703125f;                     // -2^-13 < negEps -> -1
    else if (m == 4) val = (st.rand() & 1) ? 0.0001220703125f
                                           : 0.000030517578125f;  // -1 or 0
    else if (m == 5 || m == 6) val = (float)((int32_t)st.range(0, 600000) - 300000) / 4096.0f;
    else val = (st.rand() & 1) ? 0.0f : -0.0f;
    st.ret(st.call<int32_t (__attribute__((stdcall)) *)(float)>(val));
}

// ============================================================================
// 0x004921c0 CMeshGeometryExtractor_BuildHeightfieldFromMesh (128-fix-5,
// 2026-11-16). The integration comment called this "NOT TESTABLE (D3D execute-
// buffer vtable Lock/Unlock + heightfield vtable calls + CRT heap)". The two
// vtable sets are testable because we own the OBJECTS (the extractor, the fake
// execute buffer and its vtable all sit in st.buf; the fake Lock/Unlock run in
// dinput.dll and both sides call them through the same pushed-arg convention
// the asm uses: 0x004923da CALL [ECX+0x10] with desc and this PUSHed -> the
// callee pops both, RET 8; 0x00492576 CALL [EDX+0x14] with this PUSHed -> RET
// 4). The grid/height vtables come from the original .rdata (0x0053ce28/58):
// in self-test mode NO hooks are installed, so both sides run the ORIGINAL
// HF ctor/Init/Get/SetHeight/PostProcess. The heap comes from the original
// SmartHeap 0x00523420/0x005230f0/0x00523220 (side 0 calls them directly,
// side 1 through the live-forwarding crt_compat bridge) - the CRT heap is not
// part of .data/.bss, so different blocks per side are fine as long as we
// never st.ret a raw heap pointer (grid contents are followed through the
// pointer and logged by value).
//
// This is also the regression lock for the 128-fix-5 Lock-descriptor fix:
// StEB_Lock copies the five D3DEXECUTEBUFFERDESC dwords the function filled on
// ITS stack into st.buf (compared byte for byte). The original zeroes ALL FIVE
// (0x004923b9-0x004923d2; the stores at +0x68/+0x6c/+0x70 sit after the PUSH
// EDX at 0x004923c9, i.e. ESP shifted by 4); the pre-fix rebuild left desc[2]
// (dwCaps) as the call_stub's 0xa5 stack fill and wrote desc[5] past the
// struct - sink[2] = 0xa5a5a5a5 pins that.
typedef CHeightfieldGrid *(__attribute__((thiscall)) *BuildHF_t)(
    void *self, float margin, void *p2, int32_t p3, int32_t p4);

static uint32_t *st_eb_sink;   // where StEB_Lock records desc[0..4] (inside st.buf)
static void *st_eb_lpd;        // value StEB_Lock stores into desc[4] (lpData)

static int32_t __attribute__((stdcall)) StEB_Lock(void *self, uint32_t *desc)
{
    (void)self;
    if (st_eb_sink != NULL && desc != NULL)
        for (int i = 0; i < 5; i++) st_eb_sink[i] = desc[i];
    if (desc != NULL) desc[4] = (uint32_t)(uintptr_t)st_eb_lpd;  // hr = S_OK
    return 0;
}
static int32_t __attribute__((stdcall)) StEB_Unlock(void *self)
{
    (void)self;
    return 0;
}

RE_SELFTEST(0x004921c0, "CMeshGeometryExtractor_BuildHeightfieldFromMesh", 60)
{
    // One 0x1000 buffer; all cross-pointers stay at the SAME addresses on both
    // sides because st.buf(slot) is at the same address per side.
    enum {
        kThis    = 0x000,  // extractor (fields +0x44/+0x5c..+0x70 used)
        kVerts   = 0x090,  // CDynArray of float *  (extractor +0x70)
        kSpans   = 0x0a8,  // CDynArray of {triCount, byteOffset} (+0x64)
        kEbObj   = 0x0c0,  // fake IDirect3DExecuteBuffer: just a vtbl dword
        kVtbl    = 0x0c4,  // fake vtable, 7 slots (+0x10=Lock, +0x14=Unlock)
        kSink    = 0x0e0,  // StEB_Lock records the 5 desc dwords here
        kTri     = 0x0f4,  // fake lpData: D3DTRIANGLE {v0,v1,v2,opts WORDs}
        kPtrs    = 0x110,  // 8 vertex pointers
        kVFloats = 0x180,  // 8 float[3] vertices
        kSpanD   = 0x200,  // span element {count, offset}
        kP2      = 0x300   // PostProcess argument block (zeros)
    };
    uint8_t *b = (uint8_t *)st.buf(0, 0x1000);
    st_eb_sink = (uint32_t *)(b + kSink);
    st_eb_lpd = b + kTri;

    uint32_t nVerts = 3u + st.range(0, 5);   // 3..8 (vertex array +0x70)
    uint32_t nTri   = 1u + st.range(0, 2);   // 1..3 (extractor +0x60)
    static const float kCell[4] = { 4.0f, 8.0f, 16.0f, 32.0f };
    float margin = kCell[st.range(0, 3)];    // ctor cellSize (F2U(margin))
    for (uint32_t v = 0; v < nVerts; v++) {  // finite values only: no NaN/Inf
        float *f = (float *)(b + kVFloats + v * 12u);
        f[0] = (float)((int32_t)st.range(0, 1023) - 512) / 8.0f;   // x in [-64,64)
        f[1] = (float)((int32_t)st.range(0, 511) - 256) / 8.0f;    // y (height)
        f[2] = (float)((int32_t)st.range(0, 1023) - 512) / 8.0f;   // z
    }
    for (uint32_t t = 0; t < nTri; t++) {   // indices always in range: no fault
        uint16_t *w = (uint16_t *)(b + kTri + t * 8u);
        w[0] = (uint16_t)st.range(0, nVerts - 1u);
        w[1] = (uint16_t)st.range(0, nVerts - 1u);
        w[2] = (uint16_t)st.range(0, nVerts - 1u);
        w[3] = 0;                           // options WORD: 0x00492470 keeps low only
    }
    for (uint32_t v = 0; v < 8; v++)
        *(uint32_t *)(b + kPtrs + v * 4u) = (uint32_t)(uintptr_t)(b + kVFloats + v * 12u);
    uint32_t *va = (uint32_t *)(b + kVerts);
    va[0] = (uint32_t)(uintptr_t)(b + kPtrs);   // CDynArray pData
    va[1] = nVerts;                             // nCount
    va[2] = 4;                                  // nElemSize (element = float *)
    va[3] = 8; va[4] = 8; va[5] = 0;            // capacity, growBy, zeroInit
    *(uint32_t *)(b + kSpanD)     = nTri;       // span elem[0]: rem < elem[0] ALWAYS true
    *(uint32_t *)(b + kSpanD + 4) = 0;          // elem[1]: byte offset into lpData
    uint32_t *sa = (uint32_t *)(b + kSpans);
    sa[0] = (uint32_t)(uintptr_t)(b + kSpanD);
    sa[1] = 1; sa[2] = 8; sa[3] = 1; sa[4] = 1; sa[5] = 0;
    *(uint32_t *)(b + kEbObj) = (uint32_t)(uintptr_t)(b + kVtbl);
    uint32_t *vt = (uint32_t *)(b + kVtbl);
    for (int i = 0; i < 7; i++) vt[i] = (uint32_t)(uintptr_t)&StEB_Unlock;
    vt[0x10 / 4] = (uint32_t)(uintptr_t)&StEB_Lock;    // Lock   (CALL [ECX+0x10])
    vt[0x14 / 4] = (uint32_t)(uintptr_t)&StEB_Unlock;  // Unlock (CALL [EDX+0x14])
    uint32_t *th = (uint32_t *)(b + kThis);
    th[0x44 / 4] = 1;   // m_bVerticesExtracted: extract (0x00492a2d-34) returns 1 at once
    th[0x5c / 4] = (uint32_t)(uintptr_t)(b + kEbObj);  // execute buffer
    th[0x60 / 4] = nTri;
    th[0x64 / 4] = (uint32_t)(uintptr_t)(b + kSpans);
    th[0x68 / 4] = 0;   // lockCount = 0 -> the Lock block (0x004923ac) runs
    th[0x6c / 4] = 0;   // locked lpData
    th[0x70 / 4] = (uint32_t)(uintptr_t)(b + kVerts);
    th[0x74 / 4] = 0; th[0x78 / 4] = 0; th[0x7c / 4] = 0; th[0x80 / 4] = 0;

    // SmartHeap control block (free list, handle, cursors - changes by itself when
    // the heap is used; the standing pattern of st_stats.cpp/st_world.cpp):
    st.ignore(0x0056f920, 0x400);

    // staging for the heap arrays: st.ret() records cap at 512 bytes, st.buf is
    // compared in place (zeroed before each side, so untouched padding matches)
    uint8_t *stg = (uint8_t *)st.buf(1, 0x2000);

    int32_t p3 = (int32_t)st.range(0, 1);   // 1 = stop the triangle scan per cell at
    int32_t p4 = (int32_t)st.range(0, 1);   // the first hit; 1 = BOTTOM ctor else TOP
    CHeightfieldGrid *g = st.call<BuildHF_t>(b + kThis, margin, b + kP2, p3, p4);
    st.ret(g != NULL);                      // the raw heap pointer is never ret'ed
    if (g != NULL) {
        st.ret(g->vtbl);                    // .rdata constants 0x0053ce28 / 0x0053ce58
        st.ret(g->type); st.ret(g->minX); st.ret(g->minY); st.ret(g->minZ);
        st.ret(g->maxX); st.ret(g->maxY); st.ret(g->maxZ); st.ret(g->offX);
        st.ret(g->offZ); st.ret(g->cellSize); st.ret(g->invCellSize);
        st.ret(g->unk_30); st.ret(g->unk_34);
        st.ret(g->width); st.ret(g->depth);
        uint32_t n = 0;
        if (g->width > 0 && g->depth > 0) {
            n = (uint32_t)g->width * (uint32_t)g->depth;
            // bounds/cellSize keep n <= 35*35 = 1225; guard anyway
            if (n < 0x600u) {
                if (g->heights) memcpy(stg, g->heights, n * sizeof(float));
                if (g->packed)  memcpy(stg + 0x1400, g->packed, n);
            }
        }
        st.ret(n);
        st.ret(g->packScale); st.ret(g->isPacked);
        // the extractor bookkeeping is compared through st.buf itself
        // (lockCount back to 0 at 0x00492567-6b, lpData cleared at 0x00492579).
    }
}

// --- 0x00461b50 MeshColliderBuilder_VtBuildHeightfield_00461b50 (M140z-V5b,
// session 540). The 22-B thunk, asm read THIS session (fnctx listing
// 00461b50..00461b63): MOV EAX,[ESP+8]; MOV EDX,[ESP+4]; PUSH 0; PUSH 1;
// PUSH EAX; PUSH EDX; CALL 0x004921c0; RET 8, ECX passes through (thiscall
// forward). It pins p3=1 and p4=0 and forwards [E+4] as the float margin and
// [E+8] as the p2 argument - so [E+8] must be the PostProcess block pointer
// (a small int would fault inside 0x004921c0; the real callers pass the bits
// block). Same fixture as the 0x004921c0 test above, same compared grid.
typedef CHeightfieldGrid *(__attribute__((thiscall)) *ThunkBuildHF_t)(
    void *self, float margin, uint32_t p2);
RE_SELFTEST(0x00461b50, "MeshColliderBuilder_VtBuildHeightfield_00461b50", 30)
{
    enum {
        kThis    = 0x000,
        kVerts   = 0x090,
        kSpans   = 0x0a8,
        kEbObj   = 0x0c0,
        kVtbl    = 0x0c4,
        kSink    = 0x0e0,
        kTri     = 0x0f4,
        kPtrs    = 0x110,
        kVFloats = 0x180,
        kSpanD   = 0x200,
        kP2      = 0x300
    };
    uint8_t *b = (uint8_t *)st.buf(0, 0x1000);
    st_eb_sink = (uint32_t *)(b + kSink);
    st_eb_lpd = b + kTri;

    uint32_t nVerts = 3u + st.range(0, 5);
    uint32_t nTri   = 1u + st.range(0, 2);
    static const float kCell[4] = { 4.0f, 8.0f, 16.0f, 32.0f };
    float margin = kCell[st.range(0, 3)];
    for (uint32_t v = 0; v < nVerts; v++) {
        float *f = (float *)(b + kVFloats + v * 12u);
        f[0] = (float)((int32_t)st.range(0, 1023) - 512) / 8.0f;
        f[1] = (float)((int32_t)st.range(0, 511) - 256) / 8.0f;
        f[2] = (float)((int32_t)st.range(0, 1023) - 512) / 8.0f;
    }
    for (uint32_t t = 0; t < nTri; t++) {
        uint16_t *w = (uint16_t *)(b + kTri + t * 8u);
        w[0] = (uint16_t)st.range(0, nVerts - 1u);
        w[1] = (uint16_t)st.range(0, nVerts - 1u);
        w[2] = (uint16_t)st.range(0, nVerts - 1u);
        w[3] = 0;
    }
    for (uint32_t v = 0; v < 8; v++)
        *(uint32_t *)(b + kPtrs + v * 4u) = (uint32_t)(uintptr_t)(b + kVFloats + v * 12u);
    uint32_t *va = (uint32_t *)(b + kVerts);
    va[0] = (uint32_t)(uintptr_t)(b + kPtrs);
    va[1] = nVerts;
    va[2] = 4;
    va[3] = 8; va[4] = 8; va[5] = 0;
    *(uint32_t *)(b + kSpanD)     = nTri;
    *(uint32_t *)(b + kSpanD + 4) = 0;
    uint32_t *sa = (uint32_t *)(b + kSpans);
    sa[0] = (uint32_t)(uintptr_t)(b + kSpanD);
    sa[1] = 1; sa[2] = 8; sa[3] = 1; sa[4] = 1; sa[5] = 0;
    *(uint32_t *)(b + kEbObj) = (uint32_t)(uintptr_t)(b + kVtbl);
    uint32_t *vt = (uint32_t *)(b + kVtbl);
    for (int i = 0; i < 7; i++) vt[i] = (uint32_t)(uintptr_t)&StEB_Unlock;
    vt[0x10 / 4] = (uint32_t)(uintptr_t)&StEB_Lock;
    vt[0x14 / 4] = (uint32_t)(uintptr_t)&StEB_Unlock;
    uint32_t *th = (uint32_t *)(b + kThis);
    th[0x44 / 4] = 1;
    th[0x5c / 4] = (uint32_t)(uintptr_t)(b + kEbObj);
    th[0x60 / 4] = nTri;
    th[0x64 / 4] = (uint32_t)(uintptr_t)(b + kSpans);
    th[0x68 / 4] = 0;
    th[0x6c / 4] = 0;
    th[0x70 / 4] = (uint32_t)(uintptr_t)(b + kVerts);
    th[0x74 / 4] = 0; th[0x78 / 4] = 0; th[0x7c / 4] = 0; th[0x80 / 4] = 0;

    st.ignore(0x0056f920, 0x400);
    uint8_t *stg = (uint8_t *)st.buf(1, 0x2000);

    CHeightfieldGrid *g = st.call<ThunkBuildHF_t>(b + kThis, margin,
                                                  (uint32_t)(uintptr_t)(b + kP2));
    st.ret(g != NULL);
    if (g != NULL) {
        st.ret(g->vtbl);
        st.ret(g->type); st.ret(g->minX); st.ret(g->minY); st.ret(g->minZ);
        st.ret(g->maxX); st.ret(g->maxY); st.ret(g->maxZ); st.ret(g->offX);
        st.ret(g->offZ); st.ret(g->cellSize); st.ret(g->invCellSize);
        st.ret(g->unk_30); st.ret(g->unk_34);
        st.ret(g->width); st.ret(g->depth);
        uint32_t n = 0;
        if (g->width > 0 && g->depth > 0) {
            n = (uint32_t)g->width * (uint32_t)g->depth;
            if (n < 0x600u) {
                if (g->heights) memcpy(stg, g->heights, n * sizeof(float));
                if (g->packed)  memcpy(stg + 0x1400, g->packed, n);
            }
        }
        st.ret(n);
        st.ret(g->packScale); st.ret(g->isPacked);
    }
}

// --- 0x00462860 MeshColliderBuilder_SliceEdgesByPlaneY_0x00462860 (M140z-V5b,
// session 540). thiscall(self, float planeY), RET 4, always returns 1
// (terrain.cpp:3895-3970 comment + body, and the fnctx RET bytes). The session
// 567 "NOT-ARMED" claim (random st.buf fixture faults) does NOT hold for a
// pinned fixture: everything the walk reads (arr7c CDynArray, its slot table,
// the MeshSliceEdge records, the extractor +0x70 vertex array and float[3]
// verts) sits in st.buf at identical addresses on both sides, and the record
// STORES (+0x0c=1, x/y/z at +0x10/0x14/0x18) are then compared in place.
// No heap at all in this function -> no st.ignore needed. The MessageBoxA
// "Line on the plane" arm (horizontal/NaN edge with |A.y-planeY| < 0.01, and
// ANY NaN y) is never armed: all y values are finite and horizontal pairs get
// an integer distance >= 1 from the plane.
typedef int32_t (__attribute__((thiscall)) *SlicePlaneY_t)(void *self, float planeY);
RE_SELFTEST(0x00462860, "MeshColliderBuilder_SliceEdgesByPlaneY_0x00462860", 200)
{
    enum {
        kThis    = 0x000,   // builder dwords (+0x70 m_pArray, +0x7c arr7c)
        kArr7c   = 0x100,   // CDynArray of record pointers
        kRecPtrs = 0x180,   // 8 slot dwords
        kRecs    = 0x200,   // 8 MeshSliceEdge records, 0x1c apart
        kVerts   = 0x400,   // CDynArray of float* (extractor +0x70)
        kPtrs    = 0x480,   // 8 vertex pointers
        kVFloats = 0x500    // 8 float[3] vertices
    };
    uint8_t *b = (uint8_t *)st.buf(0, 0x800);

    float planeY = (float)((int32_t)st.range(0, 31) - 16);   // integer plane
    uint32_t nRec = 1u + st.range(0, 3);                     // 1..4 edges
    uint32_t *va = (uint32_t *)(b + kVerts);                 // vertex array
    uint32_t *pp = (uint32_t *)(b + kPtrs);
    uint32_t *ra = (uint32_t *)(b + kArr7c);
    uint32_t *rp = (uint32_t *)(b + kRecPtrs);
    va[0] = (uint32_t)(uintptr_t)pp; va[1] = 2u * nRec; va[2] = 4;
    va[3] = 8; va[4] = 8; va[5] = 0;
    for (uint32_t v = 0; v < 8; v++)
        pp[v] = (uint32_t)(uintptr_t)(b + kVFloats + v * 12u);
    ra[0] = (uint32_t)(uintptr_t)rp; ra[1] = nRec; ra[2] = 4;
    ra[3] = 8; ra[4] = 8; ra[5] = 0;
    *(uint32_t *)(b + 0x70) = (uint32_t)(uintptr_t)(b + kVerts);
    *(uint32_t *)(b + 0x7c) = (uint32_t)(uintptr_t)(b + kArr7c);

    for (uint32_t r = 0; r < nRec; r++) {
        rp[r] = (uint32_t)(uintptr_t)(b + kRecs + r * 0x1cu);
        uint32_t *rec = (uint32_t *)(b + kRecs + r * 0x1cu);
        rec[0x04 / 4] = 2u * r;          // vStart
        rec[0x08 / 4] = 2u * r + 1u;     // vEnd
        rec[0x0c / 4] = 0;               // hit flag clear
        float *A = (float *)(b + kVFloats + (2u * r) * 12u);
        float *B = (float *)(b + kVFloats + (2u * r + 1u) * 12u);
        A[0] = (float)((int32_t)st.range(0, 1023) - 512) / 8.0f;
        A[2] = (float)((int32_t)st.range(0, 1023) - 512) / 8.0f;
        B[0] = (float)((int32_t)st.range(0, 1023) - 512) / 8.0f;
        B[2] = (float)((int32_t)st.range(0, 1023) - 512) / 8.0f;
        float dy = (float)(1 + st.range(0, 15)) * 0.125f;    // > 0
        uint32_t kind = st.range(0, 3);
        if (kind == 0) {          // crossing: t = k/4, k 1..3 -> (0,1)
            float k4 = (float)(1 + st.range(0, 2)) / 4.0f;
            A[1] = planeY - dy * k4;
            B[1] = A[1] + dy;
        } else if (kind == 1) {   // outside: whole edge above or below
            if (st.rand() & 1) { A[1] = planeY + 1.0f; B[1] = A[1] + dy; }
            else               { A[1] = planeY - 1.0f - dy; B[1] = A[1] + dy; }
        } else if (kind == 2) {   // horizontal, integer distance >= 1
            A[1] = planeY + (float)(1 + st.range(0, 7));
            B[1] = A[1];
        } else {                  // kind 3: t == 0 exactly (planeY == A.y)
            A[1] = planeY;
            B[1] = planeY + dy;
        }
    }

    st.call<SlicePlaneY_t>(b + kThis, planeY);
    st.ret(1);   // the body always returns 1 (0046299c MOV EAX,1)
    // every observable store lives in st.buf slot 0 and is compared in place
}

// --- 0x00462500 MeshColliderBuilder_BuildTriangleEdgeRecords_0x00462500
// (M140z-V5b, session 540). thiscall(self), RET 0; returns 1 unless the block
// allocation fails (terrain.cpp:3972-4135). Fixture: the extractor sub-object
// at builder+0x5c (pExec fake COM object + StEB vtable, nTri, spans,
// lockCount/lpData), the span array, the arr7c CDynArray and its slot table
// all pinned in st.buf; triangle lpData in st.buf. The only heap is the
// obj94 block (crt_operator_new) and the record pointers it inserts into the
// st.buf slot table: per-side pointers are NEVER compared - the record fields
// are derived through st.ret (header, vtbl, vStart, vEnd, +0x0c per record;
// (slot-edges)/0x1c = record index per arr7c slot), then self+0x94 and the
// arr7c slots are zeroed before the buffers are compared. arr7c capacity 32 >
// max 9 inserts so 0x00409c40 never reallocates the st.buf table (a realloc
// would leave a heap pData in the compared buffer). nSpan=1 with elem[0]=nTri
// arms ONLY the refresh hit: on a span-miss the first triangle would read the
// never-written E-0x1c/E-0x18 cells (original garbage, unpairable).
typedef int32_t (__attribute__((thiscall)) *BuildEdges_t)(void *self);
RE_SELFTEST(0x00462500, "MeshColliderBuilder_BuildTriangleEdgeRecords_0x00462500", 120)
{
    enum {
        kThis    = 0x000,
        kEbObj   = 0x0c0,
        kVtbl    = 0x0c4,   // 7 slots, +0x10 Lock, +0x14 Unlock
        kSink    = 0x0e0,   // StEB_Lock desc copy (compared in place)
        kSpans   = 0x100,   // CDynArray {elemCount, byteOffset}
        kSpanD   = 0x180,
        kArr7c   = 0x1c0,   // CDynArray of record pointers
        kSlots   = 0x240,   // 32 slot dwords
        kTri     = 0x300    // lpData: D3DTRIANGLE per triangle (8 B each)
    };
    uint8_t *b = (uint8_t *)st.buf(0, 0x1000);
    st_eb_sink = (uint32_t *)(b + kSink);
    st_eb_lpd = b + kTri;

    uint32_t nTri = st.range(0, 3);                 // 0..3 (nEdge = 3*nTri)
    uint32_t nVerts = nTri ? 3u + st.range(0, 3u) : 3u;   // index pool
    uint32_t *sub = (uint32_t *)(b + 0x5c);
    sub[0x00 / 4] = (uint32_t)(uintptr_t)(b + kEbObj);
    sub[0x04 / 4] = nTri;
    sub[0x08 / 4] = (uint32_t)(uintptr_t)(b + kSpans);
    sub[0x0c / 4] = 0;                              // lockCount
    sub[0x10 / 4] = 0;                              // lpData
    uint32_t *sa = (uint32_t *)(b + kSpans);
    sa[0] = (uint32_t)(uintptr_t)(b + kSpanD);
    sa[1] = nTri > 0 ? 1u : 0u; sa[2] = 8; sa[3] = 4; sa[4] = 4; sa[5] = 0;
    *(uint32_t *)(b + kSpanD)     = nTri;           // rem < elem[0] on the first span
    *(uint32_t *)(b + kSpanD + 4) = 0;
    uint32_t *ra = (uint32_t *)(b + kArr7c);
    ra[0] = (uint32_t)(uintptr_t)(b + kSlots);
    ra[1] = 0; ra[2] = 4; ra[3] = 32; ra[4] = 8; ra[5] = 0;
    *(uint32_t *)(b + 0x7c) = (uint32_t)(uintptr_t)(b + kArr7c);
    *(uint32_t *)(b + kEbObj) = (uint32_t)(uintptr_t)(b + kVtbl);
    uint32_t *vt = (uint32_t *)(b + kVtbl);
    for (int i = 0; i < 7; i++) vt[i] = (uint32_t)(uintptr_t)&StEB_Unlock;
    vt[0x10 / 4] = (uint32_t)(uintptr_t)&StEB_Lock;
    vt[0x14 / 4] = (uint32_t)(uintptr_t)&StEB_Unlock;
    for (uint32_t t = 0; t < nTri; t++) {
        uint16_t *w = (uint16_t *)(b + kTri + t * 8u);
        w[0] = (uint16_t)st.range(0, nVerts - 1u);
        w[1] = (uint16_t)st.range(0, nVerts - 1u);
        w[2] = (uint16_t)st.range(0, nVerts - 1u);
        w[3] = 0;
    }

    st.ignore(0x0056f920, 0x400);
    int32_t r = st.call<BuildEdges_t>(b + kThis);
    st.ret(r);

    uint32_t edges = *(uint32_t *)(b + 0x94);
    st.ret(edges != 0);
    if (edges != 0) {
        uint32_t nEdge = *(uint32_t *)(uintptr_t)(edges - 4);
        st.ret(nEdge);
        for (uint32_t i = 0; i < nEdge; i++) {
            uint32_t *rec = (uint32_t *)(uintptr_t)(edges + i * 0x1cu);
            st.ret(rec[0x00 / 4]);   // 0x0053c2ac (the dead 0x53c2b0 store)
            st.ret(rec[0x04 / 4]);   // vStart
            st.ret(rec[0x08 / 4]);   // vEnd
            st.ret(rec[0x0c / 4]);   // hit flag, zeroed by the init loop
        }
        uint32_t *slots = (uint32_t *)(b + kSlots);
        uint32_t n = ra[1];
        for (uint32_t j = 0; j < n; j++)
            st.ret((slots[j] - edges) / 0x1cu);   // record index per inserted pointer
        // scrub per-side heap values from the compared buffer
        for (uint32_t j = 0; j < 32; j++) slots[j] = 0;
        *(uint32_t *)(b + 0x94) = 0;
    }
}

// --- 0x004629b0 MeshColliderBuilder_LinkSliceEdgesAtHitPoints_0x004629b0
// (M140z-V5b, session 540). thiscall(self), RET 0, returns 1
// (terrain.cpp:4137-4331). Fixture: the sub-object/spans/Lock-Unlock pair as in
// the 0x00462500 test; arr7c holds 3 records per triangle whose vStart/vEnd
// EXACTLY match the directed cycle (every edge is found - an unfound edge
// makes -1 slot derefs fault on both sides before anything is observable),
// and the records themselves sit in st.buf, so their +0x0c hit flags and
// +0x10/0x14/0x18 hit points are pinned. Per triangle exactly 0 or 2 of the 3
// flags are set (1 or 3 would arm MessageBoxA "Intersections is messed up!"
// and 0 flags hits the all-clear `continue`). The arr84/arr8c CDynArrays and
// their slot tables are st.buf (caps 32 -> 0x00409c40 never reallocates);
// arr84 can be pre-seeded with a st.buf point (exact Vec3f_Equals match ->
// dedup). Only the hit pt blocks and the ne link records are heap: per-slot
// seed-vs-heap flags and ne[0..2] (vtbl const + ptA/ptB INDICES) go through
// st.ret, then every heap pointer is zeroed in the compared buffer.
typedef int32_t (__attribute__((thiscall)) *LinkSlice_t)(void *self);
RE_SELFTEST(0x004629b0, "MeshColliderBuilder_LinkSliceEdgesAtHitPoints_0x004629b0", 120)
{
    enum {
        kThis    = 0x000,
        kEbObj   = 0x0c0,
        kVtbl    = 0x0c4,
        kSink    = 0x0e0,
        kSpans   = 0x100,
        kSpanD   = 0x180,
        kArr7c   = 0x1c0,
        kSlots7c = 0x240,   // 16 slot dwords
        kRecs    = 0x300,   // up to 9 MeshSliceEdge records
        kTri     = 0x440,   // lpData: 3 D3DTRIANGLEs
        kArr84   = 0x480,
        kSlots84 = 0x500,   // 32 slots
        kArr8c   = 0x580,
        kSlots8c = 0x600,   // 32 slots
        kSeedPt  = 0x700    // float[3] pre-seed point
    };
    uint8_t *b = (uint8_t *)st.buf(0, 0x1000);
    st_eb_sink = (uint32_t *)(b + kSink);
    st_eb_lpd = b + kTri;

    uint32_t nTri = st.range(0, 3);                 // 0..3
    uint32_t arm  = st.range(0, 3);                 // 0 far pts, 1 near (dedup),
                                                    // 2 no flags, 3 seed-match
    uint32_t pf   = st.range(0, 2);                 // unflagged record per tri
    uint32_t *sub = (uint32_t *)(b + 0x5c);
    sub[0x00 / 4] = (uint32_t)(uintptr_t)(b + kEbObj);
    sub[0x04 / 4] = nTri;
    sub[0x08 / 4] = (uint32_t)(uintptr_t)(b + kSpans);
    uint32_t *sa = (uint32_t *)(b + kSpans);
    sa[0] = (uint32_t)(uintptr_t)(b + kSpanD);
    sa[1] = nTri > 0 ? 1u : 0u; sa[2] = 8; sa[3] = 4; sa[4] = 4; sa[5] = 0;
    *(uint32_t *)(b + kSpanD)     = nTri;
    *(uint32_t *)(b + kSpanD + 4) = 0;
    *(uint32_t *)(b + kEbObj) = (uint32_t)(uintptr_t)(b + kVtbl);
    uint32_t *vt = (uint32_t *)(b + kVtbl);
    for (int i = 0; i < 7; i++) vt[i] = (uint32_t)(uintptr_t)&StEB_Unlock;
    vt[0x10 / 4] = (uint32_t)(uintptr_t)&StEB_Lock;
    vt[0x14 / 4] = (uint32_t)(uintptr_t)&StEB_Unlock;
    uint32_t *ra7 = (uint32_t *)(b + kArr7c);
    uint32_t *sl7 = (uint32_t *)(b + kSlots7c);
    ra7[0] = (uint32_t)(uintptr_t)sl7;
    ra7[1] = 3u * nTri; ra7[2] = 4; ra7[3] = 16; ra7[4] = 8; ra7[5] = 0;
    *(uint32_t *)(b + 0x7c) = (uint32_t)(uintptr_t)(b + kArr7c);
    uint32_t *ra84 = (uint32_t *)(b + kArr84);
    uint32_t *sl84 = (uint32_t *)(b + kSlots84);
    ra84[0] = (uint32_t)(uintptr_t)sl84;
    ra84[1] = arm == 3 ? 1u : 0u;
    ra84[2] = 4; ra84[3] = 32; ra84[4] = 8; ra84[5] = 0;
    if (arm == 3)
        sl84[0] = (uint32_t)(uintptr_t)(b + kSeedPt);
    *(uint32_t *)(b + 0x84) = (uint32_t)(uintptr_t)(b + kArr84);
    uint32_t *ra8c = (uint32_t *)(b + kArr8c);
    uint32_t *sl8c = (uint32_t *)(b + kSlots8c);
    ra8c[0] = (uint32_t)(uintptr_t)sl8c;
    ra8c[1] = 0; ra8c[2] = 4; ra8c[3] = 32; ra8c[4] = 8; ra8c[5] = 0;
    *(uint32_t *)(b + 0x8c) = (uint32_t)(uintptr_t)(b + kArr8c);

    for (uint32_t t = 0; t < nTri; t++) {
        uint16_t *w = (uint16_t *)(b + kTri + t * 8u);
        w[0] = (uint16_t)(3u * t);                   // cycle 0->1->2->0
        w[1] = (uint16_t)(3u * t + 1u);
        w[2] = (uint16_t)(3u * t + 2u);
        w[3] = 0;
        uint32_t iv[3] = { w[0], w[1], w[2] };
        float hx = (float)((int32_t)st.range(0, 255) - 128) / 8.0f;
        float hy = (float)((int32_t)st.range(0, 255) - 128) / 8.0f;
        float hz = (float)((int32_t)st.range(0, 255) - 128) / 8.0f;
        for (uint32_t c = 0; c < 3; c++) {
            uint32_t *rec = (uint32_t *)(b + kRecs + (3u * t + c) * 0x1cu);
            sl7[3u * t + c] = (uint32_t)(uintptr_t)rec;
            rec[0x04 / 4] = iv[c];
            rec[0x08 / 4] = iv[(c + 1u) % 3u];
            uint32_t fl = (arm == 2 || c == pf) ? 0u : 1u;
            rec[0x0c / 4] = fl;
            float *p = (float *)(rec + 0x10 / 4);
            p[0] = hx + (float)(3u * t + c);         // records of one tri: distinct pts
            p[1] = hy;
            p[2] = hz;
        }
    }
    // Make the SECOND flagged record of each triangle a dedup candidate in
    // arms 1 (XZ dist 0.1 -> <0.25) and 3 (exact seed match on the FIRST one):
    for (uint32_t t = 0; t < nTri; t++) {
        uint32_t f0 = 0, f1 = 0, n = 0;
        for (uint32_t c = 0; c < 3; c++)
            if (((uint32_t *)(b + kRecs + (3u * t + c) * 0x1cu))[0x0c / 4]) {
                if (n == 0) f0 = c; else f1 = c;
                n++;
            }
        if (n == 2) {
            float *p0 = (float *)((uint8_t *)(b + kRecs + (3u * t + f0) * 0x1cu) + 0x10);
            float *p1 = (float *)((uint8_t *)(b + kRecs + (3u * t + f1) * 0x1cu) + 0x10);
            if (arm == 1) { p1[0] = p0[0] + 0.1f; p1[1] = p0[1]; p1[2] = p0[2]; }
            if (arm == 3) {
                float *sp = (float *)(b + kSeedPt);
                sp[0] = p0[0]; sp[1] = p0[1]; sp[2] = p0[2];
            }
        }
    }

    st.ignore(0x0056f920, 0x400);
    int32_t r = st.call<LinkSlice_t>(b + kThis);
    st.ret(r);

    uint8_t *lo = b, *hi = b + 0x1000;
    for (uint32_t j = 0; j < ra84[1]; j++) {
        uint32_t v = sl84[j];
        st.ret(v >= (uint32_t)(uintptr_t)lo && v < (uint32_t)(uintptr_t)hi);
        sl84[j] = 0;
    }
    for (uint32_t j = 0; j < ra8c[1]; j++) {
        uint32_t *ne = (uint32_t *)(uintptr_t)sl8c[j];
        st.ret(ne[0]);                    // 0x0053c2b0 (base vtable const)
        st.ret(ne[1]);                    // ptA index into arr84
        st.ret(ne[2]);                    // ptB index
        sl8c[j] = 0;
    }
    st.ret(ra84[1]);                      // final counts (st.buf-compared too)
    st.ret(ra8c[1]);
}

// Heap recipe from st_vfs.cpp:381 / st_net_transport.cpp:5135: blocks come from
// the crt_malloc thunk 0x005230f0 (NOT a hook, so both sides run identical 1998
// code); frees at 0x00523220 - the rebuilt bodies' crt_compat Mem_Free forwards
// to the same engine (crt_compat_set_lib_live(1), loader/dinput_proxy.cpp:96).
// st.ignore covers the SmartHeap control block; raw heap pointers are never
// st.ret'ed nor left in a compared buffer (they differ per side); case counts
// stay small (the control block resets per side-case -> arena churn, Q52 diet).
// ============================================================================

#define ST_TRT_MALLOC ((void *(*)(uint32_t))(uintptr_t)0x005230f0) // crt_malloc thunk

// 0x0045fb90 GroundTileCell_OperatorDeleteArray (thiscall ECX=self, byte flags
// at [ESP+0x4], RET 0x4, EAX = self always - asm THIS session, pack listing):
// bit 2 -> DEC the (unused) block-count header at [self-4] (0x0045fb9b..a1; the
// DEC result is never used) and free(self-4) (0x0045fba3); the bit-1 test at
// 0x0045fbb1 is only reached when bit 2 is clear (flags 3 therefore frees ONE
// block, not two - the "delete[] with flag" operator form). free(st.buf) would
// fault the harness pool, so every freed pointer is real heap.
typedef void *(__attribute__((thiscall)) *TileCellDelArrayFn)(void *self, uint8_t flags);
RE_SELFTEST(0x0045fb90, "GroundTileCell_OperatorDeleteArray", 30)
{
    st.ignore(0x0056f920, 0x400);
    uint32_t arm = st.range(0, 3);   // 0 = bit2 (row form), 1 = bit1, 2 = no free,
                                     // 3 = cookie-read FAULT arm (M144-9)
    if (arm == 3) {
        // M144-9: 0045fb9b MOV ECX,[ESI-0x4] faults BEFORE the CALL when self-4
        // is unmapped: self = 4 makes the 1998 code (and the fixed C++, which now
        // mirrors the dead load) read address 0. Both sides must fault alike;
        // the old C++ called Mem_Free(NULL) and RETURNED - one-sided divergence.
        st.call<TileCellDelArrayFn>((void *)4, 2);
        st.ret(0);                                    // not reached if both fault alike
        return;
    }
    void *p = ST_TRT_MALLOC(0x28);
    st.ret(p != 0);
    void *self;
    uint8_t flags;
    if (arm == 0) {                  // game spelling: row pointer = block + 4
        self = (uint8_t *)p + 4;
        *(uint32_t *)p = st.range(1, 4);          // count header (DEC'd at 0x0045fba1)
        flags = (uint8_t)(2u | (st.range(0, 1) ? 1u : 0u));  // bit1 arm of flags=3 is dead
    } else if (arm == 1) {
        self = p;
        flags = 1;      // bit2 clear -> free(self) at 0x0045fbb6 (flags 3 would
                        // free(p-4), an interior pointer -> not armable here)
    } else {
        self = p;
        flags = 0;                                    // no free at all (leak; control block ignored)
    }
    void *r = st.call<TileCellDelArrayFn>(self, flags);
    st.ret(r == self);
}

// 0x0045fe10 GroundTileMap_FreeTileGrid (thiscall(self, unused), RET 0x4, EAX=1
// always - asm THIS session): rows(+0x18) != 0 -> for y < m_nHeight (re-read per
// loop at 0x0045fe3e) free(rows[y]-4) when non-NULL (0x0045fe2e..0x0045fe36,
// header DEC unused again); then free(rows) and clear +0x18 (0x0045fe52).
// m_nHeight <= 0 skips the row loop but STILL frees rows (0x0045fe46).
typedef int32_t (__attribute__((thiscall)) *FreeTileGridFn)(CGroundTileMap *, int32_t);
RE_SELFTEST(0x0045fe10, "GroundTileMap_FreeTileGrid", 30)
{
    st.ignore(0x0056f920, 0x400);
    CGroundTileMap *m = (CGroundTileMap *)st.buf(0, sizeof(CGroundTileMap));
    st.fill(m, sizeof(CGroundTileMap));
    int32_t h = (int32_t)st.range(0, 5) - 1;         // -1..4 (h<=0: rows freed, no rows[y])
    m->m_nHeight = h;
    if (st.range(0, 3) == 0) {
        m->m_pRows18 = NULL;                        // 0x0045fe18 JZ -> return 1
    } else {
        CGroundTileCell **rows = (CGroundTileCell **)ST_TRT_MALLOC(0x18);
        st.ret(rows != 0);
        int32_t n = h > 0 ? h : 0;
        for (int32_t i = 0; i < 6; i++) {
            if (i < n && st.range(0, 2) != 0) {
                uint8_t *blk = (uint8_t *)ST_TRT_MALLOC(0x44);
                *(uint32_t *)blk = (uint32_t)st.range(1, 3);
                rows[i] = (CGroundTileCell *)(blk + 4);   // free(rows[y]-4) = free(blk)
            } else {
                rows[i] = NULL;                     // 0x0045fe2c JZ arm
            }
        }
        m->m_pRows18 = rows;
    }
    st.ret(st.call<FreeTileGridFn>(m, (int32_t)st.rand()));
    st.ret(m->m_pRows18 == NULL);                   // the +0x18 clear (0x0045fe52)
    m->m_pRows18 = NULL;                            // raw heap ptr never compared
}

// 0x0045f6f0 GroundTileMap_Dtor (thiscall(self), plain RET - asm THIS session):
// the rows block 0x0045f6f4..0x0045f732 is the SAME shape as 0x0045fe10 (header
// DEC 0x0045f714 unused, free + clear +0x18 at 0x0045f732); then list at +0x64
// (= vis.list): free(list->data) when non-NULL (0x0045f740..0x0045f74c),
// free(list) (0x0045f750) - +0x64 is NOT cleared (faithful); and finally
// free(vis.vb at +0x94) UNCONDITIONALLY (0x0045f758-5f; free(NULL) is a shape
// the original itself uses at 0x00460e53).
typedef void (__attribute__((thiscall)) *TileMapDtorFn)(CGroundTileMap *);
RE_SELFTEST(0x0045f6f0, "GroundTileMap_Dtor", 30)
{
    st.ignore(0x0056f920, 0x400);
    CGroundTileMap *m = (CGroundTileMap *)st.buf(0, sizeof(CGroundTileMap));
    st.fill(m, sizeof(CGroundTileMap));
    int32_t h = (int32_t)st.range(0, 5) - 1;
    m->m_nHeight = h;
    if (st.range(0, 3) == 0) {
        m->m_pRows18 = NULL;
    } else {
        CGroundTileCell **rows = (CGroundTileCell **)ST_TRT_MALLOC(0x18);
        st.ret(rows != 0);
        int32_t n = h > 0 ? h : 0;
        for (int32_t i = 0; i < 6; i++) {
            if (i < n && st.range(0, 2) != 0) {
                uint8_t *blk = (uint8_t *)ST_TRT_MALLOC(0x44);
                *(uint32_t *)blk = (uint32_t)st.range(1, 3);
                rows[i] = (CGroundTileCell *)(blk + 4);
            } else {
                rows[i] = NULL;
            }
        }
        m->m_pRows18 = rows;
    }
    CGroundTileList **listp = (CGroundTileList **)&m->m_visSet[0];   // self+0x64
    if (st.range(0, 2) == 0) {
        *listp = NULL;                               // 0x0045f73e JZ
    } else {
        CGroundTileList *L = (CGroundTileList *)ST_TRT_MALLOC(0x18);
        st.ret(L != 0);
        L->data = (st.range(0, 1) == 0) ? NULL
                : (uint8_t *)ST_TRT_MALLOC(8);       // the conditional free at 0x0045f746
        *listp = L;
    }
    *(void **)&m->m_visSet[0x30] = (st.range(0, 1) == 0) ? NULL
            : ST_TRT_MALLOC(0x20);                   // vis.vb = self+0x94, freed unconditionally
    st.call<TileMapDtorFn>(m);
    st.ret(m->m_pRows18 == NULL);
    // list and vb stay DANGLING in self (faithful): zero the raw heap addresses so
    // the buffer comparison sees the rest of the struct (never re-read through them).
    *(uint32_t *)&m->m_visSet[0x00] = 0;
    *(uint32_t *)&m->m_visSet[0x30] = 0;
}

// 0x0045f620 GroundTileMap_Ctor (thiscall(self), RET, EAX = self - asm THIS
// session): vis.list (+0x64) = malloc(0x18) (0x0045f627); its data =
// malloc(0x600) (0x0045f640), fields count 0 / stride 4 / cap 0x180 / grow 0x40
// / zero_new 0 (0x0045f65b..0x0045f673); if the 0x600 block fails the list
// block is freed and vis.list becomes 0 (0x0045f64e) - unarmable here (no fault
// injection), noted. Then +0x64=EDI, zeros at +0x78..+0x9c except +0xa0=1,
// +0xa4=2 (vis.sub_idx[0..2]), +0x10/0x14/0x18 (width/height/rows), +0xc4, and
// the two 3-dword zero blocks +0xc8..0xd0 / +0xd4..0xdc (0x0045f6ce..0x0045f6e8;
// the C++ memset(m_unkC8, 0, 0x18) covers exactly those 6 dwords). The ctor
// stores NO vtable into self.
typedef CGroundTileMap *(__attribute__((thiscall)) *TileMapCtorFn)(CGroundTileMap *);
RE_SELFTEST(0x0045f620, "GroundTileMap_Ctor", 20)
{
    st.ignore(0x0056f920, 0x400);
    CGroundTileMap *m = (CGroundTileMap *)st.buf(0, sizeof(CGroundTileMap));
    st.fill(m, sizeof(CGroundTileMap));
    CGroundTileMap *r = st.call<TileMapCtorFn>(m);
    st.ret(r == m);                                   // 0x0045f6eb MOV EAX,ESI
    CGroundTileList *L = *(CGroundTileList **)&m->m_visSet[0];
    st.ret(L != NULL);
    if (L != NULL) {
        st.ret(L->data != NULL);
        st.ret(L->count); st.ret(L->stride); st.ret(L->cap);
        st.ret(L->grow); st.ret(L->zero_new);
    }
    *(uint32_t *)&m->m_visSet[0] = 0;   // raw heap pointer never compared
}

// 0x0045f510 GroundVisibleSet_EnsureVertexBufferCapacity (thiscall(self), RET -
// asm THIS session): w = +0x0c - +0x04 + 1, h = +0x10 - +0x08 + 1; grow only
// when w > cached_w (+0x14, 0x0045f52a JG) OR h > cached_h (+0x18, JLE -> the
// 0x0045f5e9 return). Grow block: +0x20 = 2w+1, +0x14/+0x18 updated,
// +0x28 = 2*(2w+1), +0x24 = 2h+1, +0x1c = (2h+1)*(2w+1) (IMUL 0x0045f551);
// free(+0x30) (0x0045f55b), malloc(+0x1c << 5) stored at +0x30 (0x0045f576);
// colour = -1 / specular = 0 loop ONLY when vb != 0 && count > 0
// (0x0045f579/0x0045f582), the frameStamp = 0 loop when count > 0 ALONE
// (0x0045f5a7 - an unguarded store through a failed malloc, not armable);
// +0x2c = 0; sub_idx[3..8] = s, s+1, s+2, s2, s2+1, s2+2 at +0x44..0x58
// (s = +0x20, s2 = +0x28). Negative w/h arms keep count <= 0 so the huge
// malloc never succeeds and the unguarded loop is skipped.
typedef void (__attribute__((thiscall)) *EnsureVbFn)(CGroundVisibleSet *);
RE_SELFTEST(0x0045f510, "GroundVisibleSet_EnsureVertexBufferCapacity", 60)
{
    st.ignore(0x0056f920, 0x400);
    CGroundVisibleSet *v = (CGroundVisibleSet *)st.buf(0, sizeof(CGroundVisibleSet));
    st.fill(v, sizeof(CGroundVisibleSet));
    // pre-existing vb: heap block (free at 0x0045f55b) or NULL (free(NULL) arm)
    v->vb = (st.range(0, 2) == 0) ? NULL : (uint8_t *)ST_TRT_MALLOC(0x80);
    int32_t minx = (int32_t)st.range(0, 5);
    int32_t w = (int32_t)st.range(0, 9);
    int32_t miny = (int32_t)st.range(0, 5);
    int32_t h = (int32_t)st.range(0, 9);
    v->min_x = minx; v->max_x = minx + w - 1;
    v->min_y = miny; v->max_y = miny + h - 1;
    // Extent arms (asm THIS session: count = (2w+1)*(2h+1) at 0x0045f551, malloc
    // size count<<5 at 0x0045f566). A NEGATIVE count turns <<5 into a ~4 GB
    // malloc request that thrashes the arena recreator (the first version of this
    // test hung the runner for > 5 min on it). So w,h <= 0 is armed ONLY with BOTH
    // axes degenerate (product stays >= 0) or both negative with |count| <= 9:
    int32_t extArm = (int32_t)st.range(0, 2);   // 0 normal, 1 w=h=0, 2 w,h <= -1
    if (extArm == 1) {
        v->max_x = minx - 1; v->max_y = miny - 1;             // 2w+1 = 2h+1 = 1
    } else if (extArm == 2) {
        v->max_x = minx - 2 - (int32_t)st.range(0, 1);        // w,h in {-1,-2}
        v->max_y = miny - 2 - (int32_t)st.range(0, 1);        // product >= 1, <= 9
    }
    w = v->max_x - v->min_x + 1; h = v->max_y - v->min_y + 1;
    int32_t arm = (int32_t)st.range(0, 2);   // 0 early, 1 grow-on-w, 2 grow-on-h
    v->cached_w = (arm == 1) ? w - 1 : w;
    v->cached_h = (arm == 2) ? h - 1 : h;
    bool didGrow = !(w > v->cached_w || h > v->cached_h) ? false : true;

    uint8_t *stg = (uint8_t *)st.buf(1, 0x800);
    st.call<EnsureVbFn>(v);

    int32_t count = v->vb_count;
    st.ret(didGrow);
    st.ret(count);
    st.ret(v->vb != NULL);
    if (didGrow && v->vb != NULL && count > 0) {  // copy the initialised words of
        int32_t n = count < 40 ? count : 40;      // min(count,40) records (+0x10/14/18)
        const uint32_t *rec = (const uint32_t *)v->vb;
        for (int32_t i = 0, o = 0; i < n; i++, o += 3) {
            *(uint32_t *)(stg + 4 * o)       = rec[i * 8 + 4];
            *(uint32_t *)(stg + 4 * (o + 1)) = rec[i * 8 + 5];
            *(uint32_t *)(stg + 4 * (o + 2)) = rec[i * 8 + 6];
        }
    }
    v->vb = NULL;                     // raw heap pointer never compared
}

// 0x0045f1c0 GroundVisibleSet_RenderSubTileQuad (stdcall 7 args + RET 0x1c -
// asm THIS session): corner record indices b->sub_idx[i3..i6] + base (+0x38
// table, records 0x20 bytes, z at +8). Inside test = FCOMP g_GroundZClipLimit
// (0x0053c19c, .rdata -> READ only, never written) with TEST AH,0x41 = C0|C3
// ("z < limit OR unordered"; z == limit has C3 -> inside): all four outside ->
// return at 0x0045f4b6. Else 4 records copied to the frame (8 dwords each),
// z clamped to 0x3f7fffef where the SAME test is false, UV pair = table
// g_GroundTileUV (0x005ac0b0, (rot & 0x3f) * 8 floats) rotated by rot & 0xc0
// into record dwords +6/+7, then the device draw g_pRenderContext_5fd490
// (.data, mock device here) CALL [vt + 0x78] with (dev,4,3,&lv,4,0x0054a770,
// 6,8) - callee pops all eight (no caller ADD ESP).
static uint32_t *st_quad_sink;        // draw recorder (inside an st.buf slot)
static int st_quad_hit;
static void st_quad_trap(void)       // any other vtable slot: record a marker
{
    if (st_quad_sink) st_quad_sink[0] = 0xDEAD0000u;
}
static void __attribute__((stdcall)) st_quad_draw(void *dev, uint32_t a, uint32_t b,
                                                   uint32_t *lv, uint32_t c,
                                                   uint32_t *idx, uint32_t d, uint32_t e)
{
    st_quad_hit = 1;
    uint32_t *w = st_quad_sink;
    if (w == NULL) return;
    w[0] = 0x49445231u;               // "1DRI" marker
    w[1] = (uint32_t)(uintptr_t)dev;  // the mock device (st.buf: same per side)
    w[2] = a; w[3] = b; w[4] = (lv != 0); w[5] = c;
    w[6] = (uint32_t)(uintptr_t)idx;  // 0x0054a770 constant (g_GroundQuadIndices)
    w[7] = d; w[8] = e;
    if (lv) for (int i = 0; i < 32; i++) w[9 + i] = lv[i];   // the 4 stack records
}
typedef void (__attribute__((stdcall)) *RenderSubTileQuadFn)(
    CGroundVisibleSet *b, int32_t base, int32_t i3, int32_t i4, int32_t i5,
    int32_t i6, uint32_t rot);
RE_SELFTEST(0x0045f1c0, "GroundVisibleSet_RenderSubTileQuad", 60)
{
    CGroundVisibleSet *b = (CGroundVisibleSet *)st.buf(0, 0x100);
    st.fill(b, 0x100);
    uint32_t *vb = (uint32_t *)st.buf(1, 24 * 0x20);      // 24 vertex records
    st.fill(vb, 24 * 0x20);
    uint32_t *dev = (uint32_t *)st.buf(2, 4);             // mock render context
    uint32_t *vtbl = (uint32_t *)st.buf(3, 0x7c + 4);     // 32 slots (+0x78 = draw)
    st_quad_sink = (uint32_t *)st.buf(4, 9 * 4 + 32 * 4);
    st.fill(st_quad_sink, 9 * 4 + 32 * 4);
    st_quad_hit = 0;

    b->vb = (uint8_t *)vb;                                // read at 0x0045f20c
    // g_GroundZClipLimit 0x0053c19c = bytes ef ff 7f 3f = 0x3f7fffef (~1.0f),
    // Ghidra read_memory THIS session - the SAME bits the clamp stores at
    // 0x0045f2c2. Read-only .rdata: the body reads it, never writes it.
    float lim = g_GroundZClipLimit;
    uint32_t lb; memcpy(&lb, &lim, 4);
    float step = 0.25f;                                   // lim +- 0.25 orders z
    for (int i = 0; i < 9; i++) b->sub_idx[i] = (int32_t)st.range(0, 8);
    int32_t base = (int32_t)st.range(0, 15);               // base+idx <= 23
    // z per corner (record dword +8, one dword store, no float aliasing):
    // arms - outside (z > lim), inside (z < lim), equal (lim -> C3 inside),
    // random bits (NaN/Inf = unordered -> inside per TEST AH,0x41)
    for (int c = 0; c < 4; c++) {
        int32_t si = (int32_t)b->sub_idx[c] + base;
        uint32_t mode = st.range(0, 3);
        uint32_t bits;
        if (mode == 0)      { float z = lim + step; memcpy(&bits, &z, 4); }
        else if (mode == 1) { float z = lim - step; memcpy(&bits, &z, 4); }
        else if (mode == 2) bits = lb;
        else                bits = st.rand();
        vb[si * 8 + 2] = bits;
    }
    if (st.range(0, 3) == 0) {                            // all-outside early return
        float z = lim + step;
        uint32_t bits; memcpy(&bits, &z, 4);
        for (int s = 0; s < 9; s++)
            vb[((int32_t)b->sub_idx[s] + base) * 8 + 2] = bits;
    }
    // UV table: .data at 0x005ac0b0 (64 * 8 floats), reset/filled per side alike
    for (int i = 0; i < 64 * 8; i++) g_GroundTileUV[i] = st_terrain_float(st);

    dev[0] = (uint32_t)(uintptr_t)vtbl;
    for (int s = 0; s <= 0x78 / 4; s++) vtbl[s] = (uint32_t)(uintptr_t)&st_quad_trap;
    vtbl[0x78 / 4] = (uint32_t)(uintptr_t)&st_quad_draw;
    g_pRenderContext_5fd490 = dev;

    uint32_t rot = st.rand();                             // AND 0xff at 0x0045f31c
    st.call<RenderSubTileQuadFn>(b, base, (int32_t)st.range(0, 8), (int32_t)st.range(0, 8),
                                 (int32_t)st.range(0, 8), (int32_t)st.range(0, 8), rot);
    st.ret(st_quad_hit);
    // sink contents (args + the 4 lv records incl. clamped z and UV) compare
    // through the st.buf(4) buffer itself.
}

// ---- M136u chunk 1 continued: the mask-file pair (session 533) ----

// 0x0045fc10 GroundTileMap_GenerateAndSaveMaskFile (thiscall(self, cellMap,
// force, useShadow) RET 0xc - asm THIS session): early return 1 when
// flag20(+0x20) != 0 && force == 0 && useShadow == 0 (0x0045fc19..0x0045fc2e).
// Cell pass: key = (curX & 0xffff) | (curZ << 16) (0x0045fc6e/0x0045fc7f);
// binary search (0x0045fca7..0x0045fcc6, mid=(lo+hi)>>1, JGE -> hi=mid-1)
// over *cellMap (a CDynArray*; NULL *cellMap -> hi=-1 at 0x0045fc8d/0x0045fca0);
// entry {key, nCount(+4), ppItems(+8)}: ppItems NULL-tested at 0x0045fcde ->
// callee 0x0045d100 when useShadow != 0 else 0x0045cf40, called (cell,
// ppItems, nCount) with cell = rows[y] + x*0x10 (the x offset counter reuses
// arg2's slot, 0x0045fc6a/0x0045fd32 - force was already read at 0x0045fc20).
// Image pass: Allocate(self,+0x08-+0x00 << 1, +0x0c-+0x04 << 1, 2)
// (0x0045fd5d..0x0045fd79); per cell the dword at cell+8 is copied, every
// non-zero byte mapped to 1 (0x0045fda2..0x0045fdb3), WriteBlock;
// SaveToFile(self, maskName) result ignored (empty maskName -> early 0 at
// 0x00461030, no VFS), Free, return 1. nCount is armed at 0 only: the item
// array layout of the two cell callees is a different milestone's test.
typedef int32_t (__attribute__((thiscall)) *GenMaskFn)(
    CGroundTileMap *, CDynArray **, int32_t force, int32_t useShadow);
RE_SELFTEST(0x0045fc10, "GroundTileMap_GenerateAndSaveMaskFile", 60)
{
    st.ignore(0x0056f920, 0x400);
    CGroundTileMap *m = (CGroundTileMap *)st.buf(0, 0xE0);
    st.fill(m, 0xE0);
    int32_t minx = (int32_t)st.range(0, 3), dx = 1 + (int32_t)st.range(0, 4);
    int32_t minz = (int32_t)st.range(0, 3), dz = 1 + (int32_t)st.range(0, 2);
    m->m_nMinX = minx; m->m_nMinZ = minz;
    m->m_nMaxX = minx + dx; m->m_nMaxZ = minz + dz;
    m->m_nWidth = dx; m->m_nHeight = dz;       // positive: the image malloc never goes
    m->m_nFlag20 = (int32_t)st.range(0, 1);    // huge (see the 0x0045f510 hang note)
    m->m_maskName[0] = 0;                      // SaveToFile early return, no VFS
    uint8_t *cells = (uint8_t *)st.buf(1, 0x400);
    st.fill(cells, 0x400);
    CGroundTileCell **rows = (CGroundTileCell **)st.buf(2, 8 * 4);
    for (int i = 0; i < 8; i++)
        rows[i] = (CGroundTileCell *)(cells + (size_t)i * (size_t)dx * 0x10u);
    m->m_pRows18 = rows;                       // never freed by this function
    CStaticPropCell *ents = (CStaticPropCell *)st.buf(3, 8 * 0x0C);
    int32_t nEnt = (int32_t)st.range(0, 8);
    int32_t fx = minx + (int32_t)st.range(0, dx - 1);
    int32_t fz = minz + (int32_t)st.range(0, dz - 1);
    int32_t hitKey = (fx & 0xffff) | (fz << 16);   // a key the loops will visit
    int32_t pos = nEnt > 0 ? (int32_t)st.range(0, nEnt - 1) : 0;
    for (int i = 0; i < nEnt; i++) {
        ents[i].nKey = hitKey + (i - pos) * 4;     // sorted, unique, ent[pos] hits
        ents[i].nCount = 0;
        ents[i].ppItems = (st.range(0, 1) ? (void **)st.buf(4, 0x10) : NULL);
    }
    for (int i = nEnt; i < 8; i++) { ents[i].nKey = 0; ents[i].nCount = 0; ents[i].ppItems = NULL; }
    CDynArray *arr = (CDynArray *)st.buf(5, 0x18);
    arr->pData = ents; arr->nCount = nEnt; arr->nElemSize = 0x0C;
    CDynArray **cellMap = (CDynArray **)st.buf(6, 4);
    *cellMap = (st.range(0, 3) == 0) ? NULL : arr;   // the 0x0045fc8b JZ arm
    int32_t force = (int32_t)st.range(0, 1);
    int32_t useShadow = (int32_t)st.range(0, 1);
    st.ret(st.call<GenMaskFn>(m, cellMap, force, useShadow));
    // rows/cells all live in compared st.buf buffers: callee effects on the cell
    // bytes show up in the buffer diff. m_pRows18 is st.buf memory -> comparable.
}

// Mock CFileManager: 0x004dbcf0 OpenFileAuto is a thiscall on the manager and
// dispatches vtable slot +0x14 (0x004dbd0b CALL [EAX+0x14]); the mock returns
// NULL, so TileMapImage_LoadFromFile (0x00460cd0) takes its open-fail arm
// (data stays NULL, no read/notify/close at all - the mgr+0x4 block at
// 0x004dbd16 is skipped by the JZ at 0x004dbd14). VFS success (imgA data path,
// flag20 = 1, the 0x0045fab2 mask-apply block) is NOT armable without a real
// CVirtualFile; recorded as a coverage gap.
static void *st_dummy_ret;   // unused marker to keep the trap distinct
static void * __attribute__((thiscall)) st_openfile_mock(
    void *self, void *a, void *b, void *c, uint32_t line)
{
    (void)self; (void)a; (void)b; (void)c; (void)line;
    st_dummy_ret = (void *)1;
    return NULL;
}

// Mock device GetCaps: the asm calls vtable slot +0xc (0x0045f851) COM-style as
// (dev, descA, descB) RET 0xc. After RET 0xc the caller ESP is E-0x1f4, so the
// byte test at 0x0045f858 (`TEST byte [ESP+0x60],0x40`, slot E-0x194) reads
// descA (base E-0x198, the PUSH at 0x0045f84d) + 0x04, and 0x0045f85f
// (`MOV EAX,[ESP+0xe4]`, slot E-0x110) reads descA + 0x88. Only the +0 size
// dword is pre-stored by the caller (0xcc at 0x0045f83f); +4/+0x88 are fields
// the real GetCaps FILLS - the mock supplies them, which also removes the
// original's dependence on the call_stub stack fill (UNINIT finding, session
// 533: the pre-fix rebuild read +0/+0x84 and was corrected to +4/+0x88).
// flag1C = (dword & ~1) != 0 (AND AL,0xFE / NEG / SBB / NEG at
// 0x0045f866..0x0045f86e), and only when hr == EAX == 0.
static uint32_t st_caps_hr, st_caps_d88;
static int st_caps_clear40;
static uint32_t __attribute__((stdcall)) st_getcaps_mock(void *dev, uint32_t *dA, uint32_t *dB)
{
    (void)dev; (void)dB;
    dA[0x04 / 4] = st_caps_clear40 ? 0x8cu : 0xccu;   // byte +4: bit 0x40 arms
    dA[0x88 / 4] = st_caps_d88;                      // dword +0x88
    return st_caps_hr;
}

// 0x0045f770 GroundTileMap_InitAndLoadMask (thiscall(self, tileMapFile, rect,
// ignoreMaskFile, unusedArg4, dev), RET 0x14 - asm THIS session):
// old grid free (0x0045f77e..0x0045f7b1: rows[y] != 0 -> OperatorDeleteArray
// with flags 3 = free(row-4); free(rows); +0x18 cleared); rect copied from
// arg2 (0x0045f7b4), width/height = differences (NOT +1), rows array =
// malloc(height << 2) with the NULL test at 0x0045f800 (height = 0 -> the
// malloc(0) arm; negative height would make << 2 a huge request - see the
// 0x0045f510 hang note, not armed), zeroed 0x0045f811..0x0045f82d;
// GetCaps probe arms above; CALL 0x0045d240 (sub-tile offsets + UV table);
// per row Mem_Alloc(w*0x10+4), header dword = w, row = blk+4 (0x0045f897..9e,
// stored BEFORE the NULL test at 0x0045f8aa); seeds fx/fy = FILD(minX/minZ) *
// g_fSubTileStepB_53c184 - g_GroundCellOrigin with one rounding at the FSTP
// (0x0045f8bb..0x0045f8eb); LoadFromFile(imgA, name, 2) -> open-fail arm via
// the mock manager; ReplaceZeroBytesWithOne; mask name at +0x24: "" ->
// "mask.msk" (0x0054a784), else copy name, scan back for '.', strcpy(0x0054a77c
// ".msk") from it - no '.' -> i = -1 -> write at +0x23 (faithful quirk,
// comparable in the self buffer); LoadFromFile(imgB) -> data NULL ->
// flag20 = 0 (0x0045f9a6); fill loop: imgA.data NULL (0x0045f9df) -> cell.x/z
// = fx/fy slots and active[q] = Crt_Rand()%64+1 (AND 0x3f/INC AL at
// 0x0045f9fc..0x0045fa17), mask byte rebuilt 0x0045fa19..0x0045fa34; the
// ReadBlock arm (0x0045fa38) and the flag20 mask-apply block (0x0045fab2)
// need VFS success - gap; fx -= g_GroundCellStep per cell (0x0045fb0a..0x0045fb31),
// fy per row; TileMapImage_Free x2, return 1.
typedef int32_t (__attribute__((thiscall)) *InitLoadMaskFn)(
    CGroundTileMap *, const char *name, const int32_t *rect, int32_t ignoreMask,
    int32_t unusedArg4, void *dev);
RE_SELFTEST(0x0045f770, "GroundTileMap_InitAndLoadMask", 40)
{
    st.ignore(0x0056f920, 0x400);
    CGroundTileMap *m = (CGroundTileMap *)st.buf(0, 0xE0);
    st.fill(m, 0xE0);
    // old grid (heap: freed by the 0x0045f77e block)
    int32_t preH = (int32_t)st.range(0, 2);
    if (st.range(0, 2) == 0) {
        m->m_pRows18 = NULL;
    } else {
        CGroundTileCell **rows = (CGroundTileCell **)ST_TRT_MALLOC(0x18);
        st.ret(rows != 0);
        for (int32_t i = 0; i < 6; i++) {
            if (i < preH && st.range(0, 2) != 0) {
                uint8_t *blk = (uint8_t *)ST_TRT_MALLOC(0x44);
                *(uint32_t *)blk = (uint32_t)st.range(1, 3);
                rows[i] = (CGroundTileCell *)(blk + 4);
            } else rows[i] = NULL;
        }
        m->m_pRows18 = rows;
        m->m_nHeight = preH;
    }
    // rect
    int32_t *rect = (int32_t *)st.buf(1, 0x10);
    rect[0] = (int32_t)st.range(0, 6);  rect[1] = (int32_t)st.range(0, 6);
    rect[2] = rect[0] + (int32_t)st.range(0, 4);   // width 0..4 (dx >= 0)
    rect[3] = rect[1] + (int32_t)st.range(0, 3);   // height 0..3 (dz >= 0)
    // mock device (arg5): vtable slot +0xc
    uint32_t *devObj = (uint32_t *)st.buf(2, 4);
    uint32_t *devVt = (uint32_t *)st.buf(3, 0x10 + 4);
    for (int s = 0; s <= 3; s++) devVt[s] = (uint32_t)(uintptr_t)&st_quad_trap;
    devVt[3] = (uint32_t)(uintptr_t)&st_getcaps_mock;
    devObj[0] = (uint32_t)(uintptr_t)devVt;
    st_caps_hr = (st.range(0, 2) == 0) ? (uint32_t)st.range(1, 5) : 0u;
    st_caps_clear40 = (st_caps_hr == 0 && st.range(0, 3) == 0);
    st_caps_d88 = (st.range(0, 2) == 0) ? 0x10000001u     // flag1C = 1 arm
                : (st.range(0, 1) ? 0u : (uint32_t)st.rand());
    // mock CFileManager for the VFS opens
    uint32_t *mgr = (uint32_t *)st.buf(4, 8);
    uint32_t *mgrVt = (uint32_t *)st.buf(5, 0x18 + 4);
    for (int s = 0; s <= 5; s++) mgrVt[s] = (uint32_t)(uintptr_t)&st_quad_trap;
    mgrVt[0x14 / 4] = (uint32_t)(uintptr_t)&st_openfile_mock;
    mgr[0] = (uint32_t)(uintptr_t)mgrVt;
    g_pFileManager_5eaec0 = mgr;
    // tile map file name arms: empty ("mask.msk"), with '.', without '.'
    char *name = (char *)st.buf(6, 0x40);
    int32_t nameArm = (int32_t)st.range(0, 2);
    if (nameArm == 0)      name[0] = 0;
    else if (nameArm == 1) strcpy(name, "st_tm_test.tmi");
    else                   strcpy(name, "st_tm_test_tmi");
    uint8_t *stg = (uint8_t *)st.buf(7, 0x400);   // copy of the new cells

    int32_t r = st.call<InitLoadMaskFn>(m, name, rect, (int32_t)st.range(0, 1),
                                        (int32_t)st.rand(), devObj);
    st.ret(r);
    st.ret(m->m_nFlag1C);
    st.ret(m->m_nFlag20);
    int32_t w = m->m_nWidth, h = m->m_nHeight;
    st.ret(w); st.ret(h);
    if (r == 1 && m->m_pRows18 != NULL && w > 0 && h > 0) {
        size_t rowBytes = (size_t)w * 0x10u;             // <= 64 bytes
        if (rowBytes * (size_t)h <= 0x400u)
            for (int32_t y = 0; y < h; y++)              // cells (fx/fy floats,
                memcpy(stg + (size_t)y * rowBytes, m->m_pRows18[y], rowBytes);  // rand bytes, mask)
    }
    m->m_pRows18 = NULL;   // raw heap pointer never compared
}

// ===========================================================================
// ---- M136u chunk 2 (session 534): the SectorList family (6 functions) ----
// Heap rule (st_font.cpp:773-776): ST_TRT_MALLOC == the 1998 CRT malloc thunk
// 0x005230f0 and crt_free == the 0x00523220 free (also operator delete for the
// Mem_Alloc 0x00523420 objects): one SmartHeap, both body-allocations and the
// 1998 code's frees/mallocs/reallocs agree on it, per side.
// ===========================================================================

// 0x00460280 SectorListSmall_AllocCounterBlock (thiscall(self = uint32_t[5]),
// plain RET - asm pack THIS session): blk = malloc(0x14) (0x00460285); on
// success blk[0..4] = 0 (0x00460291..0x004602a0); ALWAYS then
// self[1]=self[4]=self[3]=self[2]=0x80008000 (0x004602a3..0x004602b1, also on
// malloc failure - slots stay set). The blk is heap: content via st.ret, the
// pointer never compared; the block is left to leak (ignore 0x0056f920).
typedef void *(__attribute__((thiscall)) *AllocCounterBlockFn)(uint32_t *self);
RE_SELFTEST(0x00460280, "SectorListSmall_AllocCounterBlock", 24)
{
    st.ignore(0x0056f920, 0x400);
    uint32_t *self = (uint32_t *)st.buf(0, 0x20);
    st.fill(self, 0x20);
    void *r = st.call<AllocCounterBlockFn>(self);
    st.ret(r != NULL);
    if (r) {
        const uint32_t *blk = (const uint32_t *)r;
        for (int i = 0; i < 5; i++) st.ret(blk[i]);   // all zero on both sides
    }
}

// 0x00460450 SectorListDynamic_Dtor (thiscall(self), plain RET - asm pack THIS
// session): [self] = 0x0053c1d8 (0x00460456), Mem_Free(self[+0x14] = self[5])
// through 0x00523220 (0x00460453/0x0046045c-0x00460462), then
// [self] = 0x0053c1c0 (0x00460465). The array block is body-allocated heap so
// the 1998 free succeeds on both sides; free(NULL) arm included. self[5] ends
// as a freed heap pointer -> zeroed before the buffer compare.
typedef void (__attribute__((thiscall)) *SectorDynDtorFn)(uint32_t *self);
RE_SELFTEST(0x00460450, "SectorListDynamic_Dtor", 24)
{
    st.ignore(0x0056f920, 0x400);   // SmartHeap control block churn (Q52 class)
    uint32_t *self = (uint32_t *)st.buf(0, 0x20);
    st.fill(self, 0x20);
    self[5] = (st.range(0, 1) == 0) ? 0u
            : (uint32_t)(uintptr_t)ST_TRT_MALLOC(0x20);   // freed by the dtor
    st.call<SectorDynDtorFn>(self);
    self[5] = 0;               // raw heap pointer never compared
}

// 0x00460470 SectorListBuilder_BeginBuild (thiscall(self), plain RET - asm pack
// THIS session): tmp = malloc(0x18) (0x00460477); non-NULL: buf = malloc(0x80)
// stored at tmp[0] BEFORE the NULL guard (0x00460498-0x0046049a), failure ->
// Mem_Free(tmp), tmp = NULL (0x0046049f/0x004604a7); success: tmp[1..5] =
// 0,8,0x10,8,0 (0x004604b0..0x004604c0). self[5] (+0x14 keys) non-NULL ->
// Mem_Free + keys = 0 + self[6] (+0x18 nKeys) = 0 (0x004604c3..0x004604d6);
// self[1] (+0x04 key) = 0x80008000 (0x004604d9). tmp and its buffer are freed
// by the body after the field reads (no leak).
typedef void *(__attribute__((thiscall)) *BeginBuildFn)(uint32_t *self);
RE_SELFTEST(0x00460470, "SectorListBuilder_BeginBuild", 32)
{
    st.ignore(0x0056f920, 0x400);   // SmartHeap control block churn (Q52 class)
    uint32_t *self = (uint32_t *)st.buf(0, 0x20);
    st.fill(self, 0x20);
    self[5] = (st.range(0, 1) == 0) ? 0u
            : (uint32_t)(uintptr_t)ST_TRT_MALLOC(0x40);   // freed by BeginBuild
    void *r = st.call<BeginBuildFn>(self);
    st.ret(r != NULL);
    if (r) {
        uint32_t *t = (uint32_t *)r;
        for (int i = 1; i < 6; i++) st.ret(t[i]);   // 0, 8, 0x10, 8, 0
        crt_free((void *)(uintptr_t)t[0]);           // the 0x80 element buffer
        crt_free(t);
    }
}

// 0x004604f0 SectorListBuilder_AddSectorKey (stdcall(arr, key) RET 8 - asm pack
// THIS session): scan entries [i*2] for key, hit -> [i*2+1]++ return 1
// (0x0046051f..0x00460539, the ECX flag short-circuits the loop at
// 0x0046051f/0x00460521 JNZ). arr NULL -> return 0, no fault (0x004604fa ->
// 0x00460543 JZ 0x00460601). Miss: realloc(pData, (nCapacity+nGrowBy)*
// nElemSize) when nCount(+4) == nCapacity(+0xc) (0x0046055d..0x00460577), NULL
// -> 0 (0x00460601); pData/capacity updated, bZeroInit(+0x14) zeroes the fresh
// tail STOSD/STOSB (0x004605a7/0x004605ae). dst = pData + nCount*elemSize; the
// tail-shift memmove at 0x004605c5 is DEAD here: 0x004605bc re-reads nCount,
// which equals the EBP saved at 0x00460557 -> SUB == 0 -> JLE skips (asm THIS
// session). The {key,1} stack pair at [ESP+0x10] (0x00460545/0x00460549) is
// copied nElemSize bytes (0x004605e2-0x004605e9), nCount++ (0x004605ef), 1.
// nElemSize pinned to 8: the source pair is 8 bytes. The entry buffer must be
// heap (realloc at 0x00460577).
typedef int32_t (__attribute__((stdcall)) *AddSectorKeyFn)(void *arr, int32_t key);
RE_SELFTEST(0x004604f0, "SectorListBuilder_AddSectorKey", 80)
{
    st.ignore(0x0056f920, 0x400);   // SmartHeap control block churn (Q52 class)
    CDynArray *a = (CDynArray *)st.buf(0, sizeof(CDynArray));
    st.fill(a, sizeof(CDynArray));
    int32_t cnt = (int32_t)st.range(0, 4);
    int32_t cap = (st.range(0, 1) == 0) ? cnt : cnt + (int32_t)st.range(1, 3);
    int32_t grow = (int32_t)st.range(1, 4);
    a->nCount = cnt; a->nElemSize = 8; a->nCapacity = cap;
    a->nGrowBy = grow; a->bZeroInit = (int32_t)st.range(0, 1);
    size_t allocBytes = (size_t)(cap + grow) * 8u + 8u;
    uint32_t keyVals[4];
    for (int i = 0; i < 4; i++)
        keyVals[i] = (uint32_t)(i * 0x100 + (int)st.range(1, 255));  // distinct
    int32_t key;
    void *arg;
    if (st.range(0, 7) == 0) {
        arg = NULL;                                  // arr NULL -> 0 arm
        key = (int32_t)st.rand();
    } else {
        uint32_t *e = (uint32_t *)ST_TRT_MALLOC((uint32_t)allocBytes);
        st.fill(e, allocBytes);
        for (int i = 0; i < cnt; i++) {
            e[i * 2] = keyVals[i];
            e[i * 2 + 1] = (uint32_t)st.range(1, 9);
        }
        a->pData = e;
        // found arm hits entry 0..cnt-1; miss arm uses a key outside keyVals
        if (cnt > 0 && st.range(0, 1) == 0) key = (int32_t)keyVals[st.range(0, (uint32_t)cnt - 1)];
        else key = (int32_t)(0x7F000000u + st.range(0, 3));
        arg = a;
    }
    int32_t r = st.call<AddSectorKeyFn>(arg, key);
    st.ret(r);
    if (arg != NULL) {
        st.ret(a->nCount);
        st.ret(a->nCapacity);
        const uint32_t *e2 = (const uint32_t *)a->pData;
        for (int i = 0; i < cap + grow; i++) {
            st.ret(e2[i * 2]);
            st.ret(e2[i * 2 + 1]);
        }
        crt_free((void *)a->pData);
        a->pData = NULL;         // raw heap pointer never compared
    }
}

// 0x00460620 SectorListBuilder_FinalizeAndSort (thiscall(self, src) RET 4 - asm
// pack THIS session): n = src ? src->nCount : 0 (0x00460633); n == 0 -> return
// (0x0046063c). keys = malloc(n*4) stored at self[5] (0x00460642-0x00460652),
// NULL -> straight return (0x00460657; malloc(n*4) never fails for the small
// n armed here, so that branch is not covered). keys[i] = entries[i*2]
// stride 8 (0x0046066f);
// self[6] = n (0x00460682); qsort(keys, n, 4, cmp 0x00407850) (0x00460689..
// 0x00460692). side 0 runs the 1998 qsort 0x00528530 + 1998 comparator
// 0x00407850, side 1 crt_qsort + the rebuilt CNetHandlerEntry_Compare (no hook
// at 0x00407850, terrain.cpp:788-793): DISTINCT unsigned keys give both a
// unique total order, so an implementation difference cannot show. best =
// first argmax over src entries [i*2+1], i = 1..n-1 (0x004606aa JLE keeps the
// earlier); self[1] = entries[best*2] (0x004606cb/0x004606d1, stored even when
// src == NULL at 0x004606cf - EBP was loaded from the entry walk). Finally
// Mem_Free(src->pData) + Mem_Free(src) (0x004606d8..0x004606e6): both are
// body-allocated heap, each side frees its own. self[5] ends heap -> read,
// freed and zeroed. n > 0 with pData NULL faults the copy loop at
// 0x00460672 on both sides (paired-fault arm).
typedef void (__attribute__((thiscall)) *FinalizeSortFn)(uint32_t *self, void *src);
RE_SELFTEST(0x00460620, "SectorListBuilder_FinalizeAndSort", 60)
{
    // -Together only: side 1's crt_qsort scratch leaves the SmartHeap control
    // block at 0x0056f920..0x0056fd1f in another state than side 0's 1998
    // qsort 0x00528530 (heap-churn class, Q52/st_font.cpp:773-776 rule).
    st.ignore(0x0056f920, 0x400);
    uint32_t *self = (uint32_t *)st.buf(0, 0x20);
    st.fill(self, 0x20);
    CDynArray *src = (CDynArray *)ST_TRT_MALLOC(0x18);   // freed by the fn
    st.fill(src, sizeof(CDynArray));
    // n = -1 was armed first: the n*4 = 0xFFFFFFF4 request faults inside the
    // 1998 allocator (paired, but proves nothing about the keys-NULL return at
    // 0x00460657), so it is left out; the n == 0 early return (0x0046063c) and
    // the pData-NULL copy fault (0x00460672) arms remain.
    int32_t n = (int32_t)st.range(0, 5);
    src->nCount = n;
    if (st.range(0, 7) != 0 && n > 0) {
        uint32_t *e = (uint32_t *)ST_TRT_MALLOC(5 * 8u);
        st.fill(e, 40);
        for (int i = 0; i < 5; i++) {
            e[i * 2] = (uint32_t)(0x100 * i + (int)st.range(1, 255)); // distinct
            e[i * 2 + 1] = (uint32_t)st.range(1, 9);
        }
        src->pData = e;
    } else {
        src->pData = NULL;             // n <= 0 skips it; n>0 -> paired fault
    }
    st.call<FinalizeSortFn>(self, src);
    if (n > 0 && src->pData != NULL) {
        uint32_t *keys = (uint32_t *)(uintptr_t)self[5];  // heap if malloc won
        st.ret(keys != 0);
        if (keys) {
            for (int i = 0; i < n; i++) st.ret(keys[i]);   // sorted keys
            crt_free(keys);
            self[5] = 0;               // raw heap pointer never compared
        }
        st.ret(self[6]);               // = n (0x00460682)
        st.ret(self[1]);               // = entries[best*2] (0x004606d1)
    }
}

// 0x00460750 SectorListBuilder_CreateOptimalSectorList (thiscall(self), plain
// RET - asm pack THIS session). n = self[6] (+0x18):
//  n < 1  -> Mem_Alloc(8) (0x00460760): vtable 0x0053c1c0 (0x0046076c),
//           o[1] = self key (+0x04) (0x0046077f); NULL -> return NULL (the
//           0x0046076a guard is a plain TEST/JZ, not armable).
//  1..3   -> Mem_Alloc(0x14) (0x00460791): vtable 0x0053c200 (0x004607a0),
//           o[1] = key (0x004607a6), o[2..4] = 0x80008000 (0x004607ae-0x004607b4),
//           then for i = 0..n-1 the small-vtable call [sm[0] + 0x14](sm, i+1,
//           self->keys[i]) (0x004607d1..0x004607e0). Ghidra read_memory THIS
//           session: 0x0053c214 holds 0x00460bb0 = SectorListSmall_SetSectorAt
//           (index != 0 stores [ECX+4+4*index], st_terrain.cpp:475-479), so
//           o[2+i] = keys[i]; n <= 3 keeps it inside the object.
//  n >= 4 -> Mem_Alloc(0x1c) (0x004607f5): vtable 0x0053c1d8 (0x00460808),
//           o[2..4] = 0x80008000, o[5] = o[6] = 0 (0x0046080e..0x0046081a);
//           o[1] = key (0x0046083c); free(o[5]) only when non-zero - DEAD, it
//           was just stored 0 (0x00460817 vs 0x0046083a); malloc(n*4) stored
//           at o[5] BEFORE the NULL test (0x00460859), success: o[6] = n and
//           the n keys copied REP MOVSD/MOVSB (0x00460870/0x00460877).
// Objects come from 0x00523420 (operator new); the body frees them plus the
// key array through crt_free (0x00523220 = the same SmartHeap's delete).
typedef void *(__attribute__((thiscall)) *CreateOptimalFn)(uint32_t *self);
RE_SELFTEST(0x00460750, "SectorListBuilder_CreateOptimalSectorList", 48)
{
    st.ignore(0x0056f920, 0x400);   // heap control block (same churn class)
    uint32_t *self = (uint32_t *)st.buf(0, 0x20);
    st.fill(self, 0x20);
    int32_t n = ((int32_t)st.range(0, 9) - 2);
    self[6] = (uint32_t)n;
    self[1] = st.rand();                       // key (+0x04)
    uint32_t *kv = (uint32_t *)st.buf(1, 8 * 4);
    for (int i = 0; i < 8; i++)
        kv[i] = (uint32_t)(0x2000 * i + (int)st.range(1, 4095));
    self[5] = (uint32_t)(uintptr_t)kv;         // keys array (only read)
    void *r = st.call<CreateOptimalFn>(self);
    st.ret(r != NULL);
    if (r) {
        uint32_t *o = (uint32_t *)r;
        int words = (n < 1) ? 2 : (n <= 3) ? 5 : 5;
        for (int i = 0; i < words; i++) st.ret(o[i]);
        if (n >= 4) {
            st.ret(o[6]);                      // = n
            if (o[5] != 0) {
                const uint32_t *arr = (const uint32_t *)(uintptr_t)o[5];
                for (int i = 0; i < n; i++) st.ret(arr[i]);   // the copied keys
                crt_free((void *)(uintptr_t)o[5]);
            }
        }
        crt_free(o);
    }
}

// ===========================================================================
// ---- M136u chunk 2 batch 2: the two heavy CGroundTileMap functions -------
// st.buf slots are 0..7 (selftest.h:72), so the small objects live carved out
// of one arena buffer at fixed offsets (addresses equal on both sides).
// ===========================================================================

// 0x0045fe90 GroundTileMap_RenderVisibleTiles (thiscall(self, dev, cam-unused)
// RET 8 - asm pack THIS session): markMode(+0xc4) == 2 -> straight return
// (0x0045fe9d/0x0045fea4). flag1C(+0x1c) != 0 -> dev calls (0x5c)(0x11,1) +
// (0x5c)(0x12,1) (0x0045fec4/0x0045fecf), then always (0x5c)(0x04, flag?1:0)
// (PUSH 0/JMP at 0x0045feb5, PUSH 1 fall-through at 0x0045fed5 -> 0x0045feda).
// cnt = vis.list ? list->nCount : 0 (0x0045fee6..0x0045fefb); cnt == 0 skips
// the whole middle block (JZ 0x0046005c). Per DevCall3 (terrain.cpp:591-595):
// vt = *dev, stdcall vt[off/4](dev, a, b), callee pops (no ADD ESP at the
// sites): slots 0x5c (states) and 0x64 (SetTexture(1, g_GroundTexHandles
// [markMode]), 0x5ac8d0) / 0x5c (blend state 1 = g_GroundBlendFlags
// [markMode], 0x5ac8b0), then 0x17=1, 0x07=0, 0x0e=0, 0x29=0 (0x0045ff03..
// 0x0045ff4e); loop over the int16 pairs: cell = rows[ent1] + ent0*16, mask
// byte +0xc, skip 0 (0x0045ff87), base = ((ent1-min_y)*stride - min_x + ent0)*2
// (0x0045ff8f..0x0045ff9f), mask bits 1/2/4/8 -> RenderSubTileQuad(B, base,
// 0,3,4,1 / 1,4,5,2 / 3,6,7,4 / 4,7,8,5, cell->active[k]-1 DEC AL) (0x0045ffba..);
// tail states 0x07=1, 0x0e=1, 0x29=1, 0x17=4 (0x00460038..0x00460059); flag1C
// reload (0x00460060) -> (0x11,2),(0x12,2),(0x04,0) (0x0046006f..0x00460085).
// The dev calls are recorded into a sink by two stdcall stubs; the sub-quad
// draws reuse the 0x0045f1c0 fixture (z vs g_GroundZClipLimit, UV table, the
// [0x78] draw stub st_quad_draw through the mock g_pRenderContext).
static uint32_t *st_rv_sink;                       // dev-call recorder buffer
static void rv_rec(uint32_t tag, uint32_t a, uint32_t b)
{
    uint32_t *w = st_rv_sink;
    if (w == NULL) return;
    uint32_t n = w[0];
    if (n < 21) { w[1 + n * 3] = tag; w[2 + n * 3] = a; w[3 + n * 3] = b; }
    w[0] = n + 1;
}
static void __attribute__((stdcall)) st_rv_state(void *dev, uint32_t a, uint32_t b)
{ rv_rec(0x5cu, a, b); }
static void __attribute__((stdcall)) st_rv_tex(void *dev, uint32_t a, uint32_t b)
{ rv_rec(0x64u, a, b); }
typedef void (__attribute__((thiscall)) *RenderVisibleTilesFn)(
    CGroundTileMap *self, void *dev, int32_t cam);
RE_SELFTEST(0x0045fe90, "GroundTileMap_RenderVisibleTiles", 48)
{
    CGroundTileMap *m = (CGroundTileMap *)st.buf(0, sizeof(CGroundTileMap));
    st.fill(m, sizeof(CGroundTileMap));
    uint8_t *ar = (uint8_t *)st.buf(1, 0x300);      // arena (layout below)
    uint8_t *vb = (uint8_t *)st.buf(2, 48 * 0x20);  // 48 vertex records
    uint32_t *devRec = (uint32_t *)st.buf(3, 64 * 4);
    uint32_t *quadRec = (uint32_t *)st.buf(4, 9 * 4 + 32 * 4);
    st.fill(vb, 48 * 0x20);
    st.fill(devRec, 64 * 4); devRec[0] = 0;
    st.fill(quadRec, 9 * 4 + 32 * 4);
    st_rv_sink = devRec;
    st_quad_sink = quadRec;
    st_quad_hit = 0;

    uint32_t **rows      = (uint32_t **)ar;                     // +0x000
    CGroundTileCell *cells = (CGroundTileCell *)(ar + 0x040);   // 4x4 cells
    CGroundTileList *lst = (CGroundTileList *)(ar + 0x140);     // +0x140
    int16_t *ents        = (int16_t *)(ar + 0x160);             // +0x160
    uint32_t *devObj     = (uint32_t *)(ar + 0x1A0);            // +0x1A0
    uint32_t *devVt      = (uint32_t *)(ar + 0x1A8);            // +0x1A8 (0x68)
    uint32_t *dev2Obj    = (uint32_t *)(ar + 0x210);            // +0x210
    uint32_t *dev2Vt     = (uint32_t *)(ar + 0x218);            // +0x218 (0x80)
    for (int y = 0; y < 4; y++) rows[y] = (uint32_t *)(void *)&cells[y * 4];
    for (int i = 0; i < 16; i++) st.fill(&cells[i], sizeof(CGroundTileCell));

    CGroundVisibleSet *B = (CGroundVisibleSet *)&m->m_visSet[0];
    int32_t cntArm = (int32_t)st.range(0, 4);       // 0 list NULL, 1 cnt 0,
    if (cntArm == 0) {                              // 2 cnt 1..6, 3 cnt -2,
        B->list = NULL;                             // 4 cnt < wild-loop arm
        m->m_pRows18 = NULL;                        // never deref'd (cnt 0)
    } else {
        lst->data = (uint8_t *)ents; lst->stride = 4; lst->cap = 8; lst->grow = 4;
        lst->zero_new = 0;
        lst->count = (cntArm == 1) ? 0 : (cntArm == 2) ? (int32_t)st.range(1, 6)
                                                      : -(int32_t)st.range(1, 3);
        B->list = lst;
        m->m_pRows18 = (CGroundTileCell **)rows;
        int n = (cntArm == 2) ? lst->count : 0;
        for (int i = 0; i < n; i++) {
            ents[i * 2] = (int16_t)st.range(0, 3);
            ents[i * 2 + 1] = (int16_t)st.range(0, 3);
        }
    }
    B->min_x = 0; B->min_y = 0; B->tile_row_stride = 4;
    B->vb = vb; B->vb_count = 48;
    for (int k = 0; k < 9; k++) B->sub_idx[k] = (int32_t)st.range(0, 8);

    // z arms (record dword +2 = +0x08): all-inside -> draw path, all-outside
    // -> the 0x0045f4b6 early return, mixed. (Same gate as the 0x0045f1c0
    // test: TEST AH,0x41, z at/under g_GroundZClipLimit = 0x3f7fffef inside.)
    float lim = g_GroundZClipLimit;
    int zArm = (int32_t)st.range(0, 2);
    for (int i = 0; i < 48; i++) {
        uint32_t bits;
        if (zArm == 0)      { float z = lim - 0.25f; memcpy(&bits, &z, 4); }
        else if (zArm == 1) { float z = lim + 0.25f; memcpy(&bits, &z, 4); }
        else                bits = st.rand();
        ((uint32_t *)vb)[i * 8 + 2] = bits;
    }
    for (int i = 0; i < 64 * 8; i++) g_GroundTileUV[i] = st_terrain_float(st);

    // mock device (0x5c/0x64 recorders) + mock render context ([0x78] draw)
    devObj[0] = (uint32_t)(uintptr_t)devVt;
    for (int s = 0; s <= 0x64 / 4; s++) devVt[s] = (uint32_t)(uintptr_t)&st_quad_trap;
    devVt[0x5c / 4] = (uint32_t)(uintptr_t)&st_rv_state;
    devVt[0x64 / 4] = (uint32_t)(uintptr_t)&st_rv_tex;
    dev2Obj[0] = (uint32_t)(uintptr_t)dev2Vt;
    for (int s = 0; s <= 0x78 / 4; s++) dev2Vt[s] = (uint32_t)(uintptr_t)&st_quad_trap;
    dev2Vt[0x78 / 4] = (uint32_t)(uintptr_t)&st_quad_draw;
    g_pRenderContext_5fd490 = dev2Obj;
    for (int mm = 0; mm < 8; mm++) {          // the two [markMode]-indexed tables
        g_GroundTexHandles[mm] = st.rand();
        g_GroundBlendFlags[mm] = st.rand();
    }

    // markMode: 2 -> whole-function early return, else 0..7 (table index)
    m->m_nMarkMode = (st.range(0, 4) == 0) ? 2 : (int32_t)st.range(0, 7);
    m->m_nFlag1C = (st.range(0, 2) == 0) ? 0 : (int32_t)st.rand();
    int32_t wild = (st.range(0, 5) == 0) ? 1 : 0;   // 1/6: entry coords outside
    if (cntArm == 2 && wild) {                      // the rows[0x1234] read
        lst->count = 1;                             // faults -> paired (both
        ents[0] = 0x1234; ents[1] = 0x1234;         // sides at 0x0045ff7f)
    }
    st.call<RenderVisibleTilesFn>(m, devObj, (int32_t)st.rand());
    st.ret(st_quad_hit);
}

// 0x004600a0 GroundTileMap_TransformAllTilesForOverview (thiscall(self, p2,
// p3-float* matrix) RET 8 - asm pack THIS session): clear list:
// S->count(*4,0x004600d7) and, when zero_new(+0x14) != 0, memset(data, 0,
// count*stride) STOSD/STOSB (0x004600b7..0x004600d5); vis +0x04/+0x08 =
// 0x07ffffff, +0x0c/+0x10 = 0x80000000 (0x004600de..0x004600f1); z/x loop over
// the map bbox (0x004600f4/0x00460106), per cell: markMode == 2 continue
// (0x0046010f; the range re-gates at 0x00460118..0x0046012c can never trip,
// the loop bounds are the same fields), append (int16 xl, zl) local pair via
// CDynArray_InsertAt(list, &pair, -1) fastcall RET 4 (0x00460134..0x00460146),
// vis min_x/max_x <- xl, min_y/max_y <- zl (0x0046014b..0x00460168); rows
// (+0x18) read BEFORE the capacity call (0x0046018b); cnt NULL-guarded
// (0x00460192..0x0046019f): cnt == 0 -> return (0x004601a1 JZ). Else
// EnsureVertexBufferCapacity (0x004601a5), INC frame_stamp(+0x2c), wrap ->
// ClearVertexFrameStamps (0x004601b1..0x004601b5), g_GroundClampFlag = 0
// (0x004601ba), then per entry cell = rows[ent1] + ent0*16 (0x004601d6..
// 0x004601f0) with thiscall(cell; sx, sz, p2, matrix, vis) RET 0x14
// GroundTile_TransformSubTiles (0x004601f2; st_world.cpp:379 is that
// function's own test - the fog/screen fixture below mirrors it).
// EnsureVb arms: grow (cached_w/h = 0 -> free(+0x30), malloc((2h+1)*(2w+1)<<5),
// +0x20 = 2w+1, +0x28 = 2*(2w+1), sub_idx[3..8] = s..s2+2, per the 0x0045f510
// test) or skip (cached big: +0x30 stays the body's pre-heap block, tile_row_
// stride and sub_idx[0..8] pinned so the transform indexes stay inside it).
typedef void (__attribute__((thiscall)) *TransformAllTilesFn)(
    CGroundTileMap *self, int32_t p2, int32_t matrix);
RE_SELFTEST(0x004600a0, "GroundTileMap_TransformAllTilesForOverview", 40)
{
    st.ignore(0x0056f920, 0x400);            // the grown vb leaks (0x0045f576)
    CGroundTileMap *m = (CGroundTileMap *)st.buf(0, sizeof(CGroundTileMap));
    st.fill(m, sizeof(CGroundTileMap));
    uint8_t *ar = (uint8_t *)st.buf(1, 0x300);      // arena (layout below)
    uint8_t *stg = (uint8_t *)st.buf(2, 48 * 0x20); // vb record copy (40 recs)
    st.fill(stg, 48 * 0x20);

    uint32_t **rows   = (uint32_t **)ar;                     // +0x000
    CGroundTileCell *cells = (CGroundTileCell *)(ar + 0x040); // 4x4 cells
    CGroundTileList *lst = (CGroundTileList *)(ar + 0x140);   // +0x140
    uint8_t *lstData = ar + 0x160;                           // +0x160 (0x100)
    float *mtx = (float *)(ar + 0x260);                      // +0x260 (64B)
    for (int y = 0; y < 4; y++) rows[y] = (uint32_t *)(void *)&cells[y * 4];
    for (int i = 0; i < 16; i++) st.fill(&cells[i], sizeof(CGroundTileCell));
    for (int i = 0; i < 16; i++) mtx[i] = st_terrain_float(st);

    // map bbox: 1/6 empty (minZ >= maxZ -> the 0x00460100 JGE), else w,h in
    // 1..3 (insert pairs stay inside the 4x4 cell grid)
    int32_t wX = (int32_t)st.range(1, 3), wZ = (int32_t)st.range(1, 3);
    m->m_nMinX = 0; m->m_nMinZ = 0;
    if (st.range(0, 5) == 0) m->m_nMaxX = 0, m->m_nMaxZ = 0;
    else { m->m_nMaxX = wX; m->m_nMaxZ = wZ; }
    m->m_nMarkMode = (st.range(0, 3) == 0) ? 2 : (int32_t)st.range(0, 1);
    m->m_pRows18 = (CGroundTileCell **)rows;

    CGroundVisibleSet *B = (CGroundVisibleSet *)&m->m_visSet[0];
    int32_t listArm = (st.range(0, 5) == 0 && m->m_nMaxX <= m->m_nMinX) ? 0 : 1;
    if (listArm == 0) {
        B->list = NULL;                        // loops empty -> InsertAt not run
    } else {
        lst->data = lstData; lst->stride = 4; lst->cap = 32; lst->grow = 8;
        lst->zero_new = (int32_t)st.range(0, 1);
        lst->count = (int32_t)st.range(0, 9);   // cleared at 0x004600d7
        B->list = lst;
    }

    // EnsureVbCapacity arm: 0 = grow path (pre-vb heap or NULL, freed at
    // 0x0045f55b), 1 = skip path (cached big; pre-vb stays and must be big)
    int32_t growArm = (int32_t)st.range(0, 1);
    B->cached_w = (growArm == 0) ? 0 : 0x1000;
    B->cached_h = (growArm == 0) ? 0 : 0x1000;
    B->vb = (st.range(0, 2) == 0) ? NULL : (uint8_t *)ST_TRT_MALLOC(0x800);
    B->vb_count = 48;
    B->frame_stamp = (st.range(0, 3) == 0) ? 0xffffffffu      // INC wrap arm
                                           : (uint32_t)st.range(0, 0x10000);
    B->tile_row_stride = 2 * wX + 1;           // what the grow path re-stores
    for (int k = 0; k < 9; k++) B->sub_idx[k] = (int32_t)st.range(0, 7);

    // mask arms: 1/3 all-zero (0x0045ee7a early return of 0x0045d5a0), rest
    // random 0..15 (jump-table cases 1..15 transform)
    if (st.range(0, 2) == 0)
        for (int i = 0; i < 16; i++) cells[i].mask = 0;

    // fog object + screen mapping (mirror of the st_world.cpp:379 fixture):
    // gate +0x10/+0x1c = 0, mode 0..3, colour table random
    int *fog = (int *)g_FogTableManager_5be600;
    fog[0] = (int)st.range(0, 3); fog[4] = 0; fog[7] = 0;
    for (int i = 16; i < 112; i++) fog[i] = (int)st.rand();
    g_GroundXScale = st_terrain_float(st);
    g_GroundXBias = st_terrain_float(st);
    g_GroundYScale = st_terrain_float(st);
    g_GroundYBias = st_terrain_float(st);
    g_GroundClampMinY = st_terrain_float(st);
    g_GroundClampFlag = (int32_t)st.range(0, 1);   // overwritten at 0x004601ba
    float *ofs = g_GroundSubVertOfs;
    for (int i = 0; i < 18; i++) ofs[i] = st_terrain_float(st);

    st.call<TransformAllTilesFn>(m, (int32_t)st.range(0, 4),
                                 (int32_t)(uintptr_t)mtx);

    int32_t n = B->vb_count < 40 ? B->vb_count : 40;
    if (n > 0 && B->vb != NULL)                  // the transform wrote here
        memcpy(stg, B->vb, (size_t)n * 0x20u);
    if (growArm == 1 && B->vb != NULL)
        crt_free((void *)B->vb);                 // skip-arm block (freed here)
    B->vb = NULL;                                // raw heap pointer never
}

// ===========================================================================
// ---- M136u chunk 3 (session 535): TileMapImage VFS pair, TileMap heap
// helpers, the SectorList stream/dtor pair (8 blind fns; 0x00461780 skipped).
// Mocks follow the st_vfs.cpp VFS_Open / VFS_Close fixtures (session 528).
// VFS_NotifyRead 0x004de290 / VFS_NotifyWrite 0x004de2c0 walk the 3 listener
// slots at 0x005e94d8/0x005e94dc/0x005e94e0 - all zero in the startup image
// (Ghidra read_memory THIS session) -> pure no-op here; those two have their
// own self-tests in st_vfs.cpp (session 530).
// The mock manager keeps its openFiles vtable = g_OpenFilesListVftable_53d4f0
// EXCEPT slot +0x0c (add, called by VFS_Open 0x004dbcf0 at 0x004dbd25 after a
// successful open): that slot is MY no-op recorder, so no heap node enters
// the compared mgr buffer and the fault arms stay comparable. Close
// (0x004dbd80) gates everything else on openFiles.unk_04 = 0 (isRegistered):
// no iterator node alloc, the RewindToHead/Next walk reads list fields only
// (head = 0 -> atEol, no RemoveCurrent), the file vtable slot +0x00 is my
// no-op dtor stub (the real one would Mem_Free the st.buf file), and Close
// stores 0 through pp on the FUT stack (invisible). Together mode: the
// rebuilt VFS_Open/Close/Notify mirror the same asm, same fixture behaviour.
// ===========================================================================

// recorder slots (fixed; rec buffer 0x180 bytes zeroed by the harness):
//   +0x00.. read#1 {tag 'RD', self, size, count}, +0x10 read#2
//   +0x20.. write#1 {tag 'WR', self, size, count}, +0x30 write#2
//   +0x40 open {tag 'OP', name, mode, source, line, mgr}
//   +0x58 add  {tag 'AD', list, *ppr}
//   +0x64 close-dtor {tag 0xD700|flags, file self}
static uint32_t *s_tmi_rec;
static uint8_t  *s_tmi_cap;          // write payloads captured at cap+0 / cap+0x100
static void     *s_tmi_openRet;      // mock open return (NULL = open-fail arm)
static uint32_t  s_tmi_rdN, s_tmi_wrN;
static int32_t   s_tmi_rdRet1, s_tmi_rdRet2, s_tmi_wrRet1, s_tmi_wrRet2;
static uint32_t  s_tmi_seed;         // read-fill pattern seed
static void     *s_tmi_lastDst;      // dst of the most recent mock read
static uint8_t   s_tmi_hdr[8];       // pinned payload for a (7,1) or (2,1) read

static void __attribute__((thiscall)) st_tmi_filedtor_mock(void *self, uint32_t flags)
{
    s_tmi_rec[0x64 / 4] = 0xD700u | (flags & 0xffu);   // VFS_Close CALL [obj+0] PUSH 1
    s_tmi_rec[0x68 / 4] = (uint32_t)(uintptr_t)self;
}
static int32_t __attribute__((thiscall)) st_tmi_read_mock(
    void *self, void *dst, uint32_t size, uint32_t count)
{
    uint32_t idx = s_tmi_rdN++;
    uint32_t b = idx * 0x10;
    s_tmi_rec[b / 4] = 0x5244u;                       // 'RD'
    s_tmi_rec[b / 4 + 1] = (uint32_t)(uintptr_t)self;
    s_tmi_rec[b / 4 + 2] = size;
    s_tmi_rec[b / 4 + 3] = count;
    uint32_t n = size * count;
    s_tmi_lastDst = dst;
    if ((size == 7 || size == 2) && count == 1)
        memcpy(dst, s_tmi_hdr, size);                 // pinned header / int16 read
    else
        for (uint32_t i = 0; i < n && i < 0x100; i++)
            ((uint8_t *)dst)[i] = (uint8_t)(0xA5u ^ (s_tmi_seed + i * 3u));
    return idx == 0 ? s_tmi_rdRet1 : s_tmi_rdRet2;
}
static int32_t __attribute__((thiscall)) st_tmi_write_mock(
    void *self, void *src, uint32_t size, uint32_t count)
{
    uint32_t idx = s_tmi_wrN++;
    uint32_t b = 0x20 + idx * 0x10;
    s_tmi_rec[b / 4] = 0x5752u;                       // 'WR'
    s_tmi_rec[b / 4 + 1] = (uint32_t)(uintptr_t)self;
    s_tmi_rec[b / 4 + 2] = size;
    s_tmi_rec[b / 4 + 3] = count;
    uint32_t n = size * count;
    if (n != 0)
        memcpy(s_tmi_cap + idx * 0x100u, src, n < 0x100u ? n : 0x100u);
    return idx == 0 ? s_tmi_wrRet1 : s_tmi_wrRet2;
}
static void * __attribute__((thiscall)) st_tmi_open_mock(
    void *self, void *name, void *mode, void *source, uint32_t line)
{
    s_tmi_rec[0x40 / 4] = 0x4F50u;                    // 'OP'
    s_tmi_rec[0x44 / 4] = (uint32_t)(uintptr_t)name;
    s_tmi_rec[0x48 / 4] = (uint32_t)(uintptr_t)mode;
    s_tmi_rec[0x4c / 4] = (uint32_t)(uintptr_t)source;
    s_tmi_rec[0x50 / 4] = line;
    s_tmi_rec[0x54 / 4] = (uint32_t)(uintptr_t)self;
    return s_tmi_openRet;
}
// VFS_Open's post-open registry add ([mgr->openFiles.vt +0x0c], ECX=list + 1
// stack RET 4): records, writes NOTHING (no heap node, *ppr untouched).
static void __attribute__((fastcall)) st_tmi_addfile_mock(void *listSelf, void *edx_unused, void **ppr)
{
    (void)edx_unused;   // side 0 leaves &slot in EDX too, side 1 passes 0
    s_tmi_rec[0x58 / 4] = 0x4144u;                    // 'AD'
    s_tmi_rec[0x5c / 4] = (uint32_t)(uintptr_t)listSelf;
    s_tmi_rec[0x60 / 4] = (uint32_t)(uintptr_t)*ppr;
}

// shared mock VFS fixture: mgr in slot `mgrSlot` (0x2c bytes), mgr vtable +
// openFiles vtable in `mgrVtSlot` (0x30), file object in `fileSlot` (8), file
// vtable in `fileVtSlot` (0x34: +0x00 dtor, +0x20 read, +0x2c write, rest trap).
static uint32_t *st_tmi_vfs_setup(re_st_ctx &st, int mgrSlot, int mgrVtSlot,
                                  int fileSlot, int fileVtSlot)
{
    uint32_t *mgr = (uint32_t *)st.buf(mgrSlot, 0x2c);
    st.fill(mgr, 0x2c);
    // one 0x30 buffer: mgr vtable (6 slots at +0x00) and the openFiles vtable
    // (6 slots at +0x18) - slot +0x0c of THAT list is my no-op add mock
    uint32_t *mgrVt = (uint32_t *)st.buf(mgrVtSlot, 0x30);
    for (int s = 0; s <= 0x2c / 4; s++) mgrVt[s] = (uint32_t)(uintptr_t)&st_quad_trap;
    mgrVt[0x14 / 4] = (uint32_t)(uintptr_t)&st_tmi_open_mock;   // OpenFile4
    uint32_t *ovt = mgrVt + 0x18 / 4;
    ovt[0x0c / 4] = (uint32_t)(uintptr_t)&st_tmi_addfile_mock;  //  add = no-op recorder
    mgr[0] = (uint32_t)(uintptr_t)mgrVt;
    mgr[1] = (uint32_t)(uintptr_t)ovt;        // openFiles.vtable (+0x04)
    mgr[2] = 0;                               // openFiles.unk_04 (isRegistered gate)
    mgr[3] = (uint32_t)st.range(0, 2);        // openFiles.count (+0x0c)
    mgr[4] = 0;                               // iteratorsHead (+0x10)
    mgr[5] = 0;                               // head (+0x14)
    mgr[6] = 0;                               // tail (+0x18)
    g_pFileManager_5eaec0 = mgr;

    uint32_t *file = (uint32_t *)st.buf(fileSlot, 8);
    st.fill(file, 8);
    uint32_t *fvt = (uint32_t *)st.buf(fileVtSlot, 0x34);
    for (int s = 0; s <= 0x30 / 4; s++) fvt[s] = (uint32_t)(uintptr_t)&st_quad_trap;
    fvt[0x00 / 4] = (uint32_t)(uintptr_t)&st_tmi_filedtor_mock; // VFS_Close 0x004dbe59
    fvt[0x20 / 4] = (uint32_t)(uintptr_t)&st_tmi_read_mock;     // VFile read slot
    fvt[0x2c / 4] = (uint32_t)(uintptr_t)&st_tmi_write_mock;    // VFile write slot
    file[0] = (uint32_t)(uintptr_t)fvt;
    file[1] = 0;                       // +0x04: Notify's payload slot, unread (no listener)
    return file;
}

// --- 0x00460ec0 TileMapImage_Free (thiscall(self), plain RET - asm pack THIS
// session 0x00460ec0..0x00460ed7): PUSH self->data (+0x14), CALL 0x00523220
// (1998 free, callee pops 4), MOV [ESI+0x14],0 at 0x00460ecf. data MUST be a
// heap block (free of an st.buf address faults the harness pool - chunk-2
// rule); the free(NULL) arm is the 0x00460ec3 read of a 0 slot.
typedef void (__attribute__((thiscall)) *TileMapFree_t)(StTileMapImage *);
RE_SELFTEST(0x00460ec0, "TileMapImage_Free", 24)
{
    st.ignore(0x0056f920, 0x400);
    StTileMapImage *img = (StTileMapImage *)st.buf(0, sizeof(StTileMapImage));
    st.fill(img, sizeof(StTileMapImage));
    if (st.range(0, 2) == 0)
        img->data = NULL;
    else {
        uint8_t *d = (uint8_t *)ST_TRT_MALLOC(0x40);
        st.ret(d != 0);
        img->data = d;                    // transient heap value: the function
    }                                     // zeroes +0x14, so the compare is clean
    st.call<TileMapFree_t>(img);
    st.ret(img->data == 0);
}

// --- 0x00460e40 TileMapImage_Allocate (thiscall(self, w, h, blockSize), RET
// 0xc - asm pack THIS session 0x00460e40..0x00460eb2): field stores +0=bs
// (MOV [ESI],ECX 0x00460e5b), +4=w, +8=h, +0xc=w/bs (IDIV 0x00460e56),
// +0x10=h/bs (IDIV 0x00460e6a), +0x14=0 twice (0x00460e5d/0x00460e7f);
// Mem_Free(NULL) at 0x00460e6f (PUSH 0 - faithful quirk); malloc(w*h)
// (0x00460e86) stored to +0x14 BEFORE the NULL test (0x00460e92); memset by
// STOSD/STOSB (0x00460ea5/0x00460eac). Returns self. w,h 0..11 (w*h <= 121;
// negative factors would make a huge malloc - the 0x0045f510 hang lesson).
// bs == 0 arms the paired IDIV fault (0xC0000094) after the +4=w store; bs
// negative arms signed truncation. data is heap: +0x14 nulled at body end.
typedef StTileMapImage *(__attribute__((thiscall)) *TileMapAlloc_t)(
    StTileMapImage *, int32_t, int32_t, int32_t);
RE_SELFTEST(0x00460e40, "TileMapImage_Allocate", 48)
{
    st.ignore(0x0056f920, 0x400);
    StTileMapImage *img = (StTileMapImage *)st.buf(0, sizeof(StTileMapImage));
    st.fill(img, sizeof(StTileMapImage));
    int32_t w = (int32_t)st.range(0, 11), h = (int32_t)st.range(0, 11);
    int32_t bs;
    int32_t bsArm = (int32_t)st.range(0, 7);
    if (bsArm == 0)      bs = 0;                       // paired #DE
    else if (bsArm == 1) bs = -(int32_t)st.range(1, 3); // negative IDIV
    else                 bs = (int32_t)st.range(1, 5);
    StTileMapImage *r = st.call<TileMapAlloc_t>(img, w, h, bs);
    st.ret(r == img);
    st.ret(img->blockSize); st.ret(img->width); st.ret(img->height);
    st.ret(img->cols);      st.ret(img->rows);
    st.ret(img->data != 0);
    if (img->data != NULL && w > 0 && h > 0)            // STOSD/STOSB zero fill
        st.ret((uint32_t)(img->data[0] | img->data[w * h - 1]) == 0);
    img->data = NULL;                                   // heap ptr never compared
}

// --- 0x00461130 TileMapImage_FlipVertically (thiscall(self), plain RET - asm
// pack THIS session 0x00461130..0x004611f3): tmp = malloc(width) (0x0046113b),
// NULL -> return 0 (0x00461145; NOT armable); half = (h - sign(h))/2 SAR
// (0x00461157-0x0046115f) -> h/2 trunc (h negative -> JLE 0x004611de skip,
// STILL frees tmp and returns 1); loop i<half: tmp<-top, top<-bot, bot<-tmp by
// REP MOVSD/MOVSB (0x00461187/0x004611a4/0x004611be); Mem_Free(tmp) (0x004611df);
// return 1. data is an st.buf block (never freed -> the flipped content is
// compared directly); data NULL with h >= 2 faults on both sides at the first
// MOVSD read (paired arm, minority 1/6); w,h bounded so all copies stay
// inside the 0x400 buffer.
typedef int32_t (__attribute__((thiscall)) *FlipVertically_t)(StTileMapImage *);
RE_SELFTEST(0x00461130, "TileMapImage_FlipVertically", 48)
{
    st.ignore(0x0056f920, 0x400);
    StTileMapImage *img = (StTileMapImage *)st.buf(0, sizeof(StTileMapImage));
    st.fill(img, sizeof(StTileMapImage));
    uint8_t *data = (uint8_t *)st.buf(1, 0x400);
    st.fill(data, 0x400);
    img->width  = (int32_t)st.range(0, 39);             // w=0: malloc(0), 0-byte copies
    img->height = st.range(0, 5) == 0 ? -(int32_t)st.range(1, 3) : (int32_t)st.range(0, 9);
    img->data   = st.range(0, 5) == 0 ? NULL : data;    // NULL && half>0 -> paired fault
    st.ret(st.call<FlipVertically_t>(img));
}

// --- 0x00460c90 SectorListDynamic_ScalarDeletingDtor (thiscall(self, flags),
// RET 0x4 - asm M145-16 THIS session 0x00460c90..0x00460cbf): +0 = 0x0053c1d8
// (dynamic vt, 0x00460c96), Mem_Free([ESI+0x14]) UNCONDITIONAL (MOV EAX,[ESI+0x14]
// 0x00460c93, PUSH EAX / CALL 0x00523220 0x00460c9c-9d - free(NULL) fine),
// MOV AL,[E+0x4] (0x00460ca2) reads the LOW byte of the pushed flags, TEST AL,0x1
// (0x00460ca9), +0 = 0x0053c1c0 (empty vt, 0x00460cab, stored BEFORE the JZ),
// flags&1 -> PUSH ESI / CALL 0x00523220 frees SELF (0x00460cb3-b4), then
// MOV EAX,ESI / POP ESI / RET 4 (0x00460cbc).
// M145-16: the review row was TRUE (bit 0 never set). Armed with the chunk-2
// heap-dtor recipe (st_vfs.cpp 0x004dc570): a HEAP self lets the flags&1 arm run
// (Mem_Free of an st.buf address would fault the harness pool); the st.buf arm
// forces bit 0 clear. After the free the heap self is unreadable, so that arm
// records only the boolean relations around the call (r == self). keys stays a
// dangling heap value in st.buf +0x14 -> nulled at body end after the !=0 record.
typedef void *(__attribute__((thiscall)) *SectorDynDtor_t)(void *, unsigned char);
RE_SELFTEST(0x00460c90, "SectorListDynamic_ScalarDeletingDtor", 32)
{
    st.ignore(0x0056f920, 0x400);
    bool heapSelf = (st.range(0, 2) == 0);              // heap self <=> bit-0 arm
    uint32_t *self;
    if (heapSelf) {
        self = (uint32_t *)ST_TRT_MALLOC(0x1c);
        st.ret(self != 0);
    } else {
        self = (uint32_t *)st.buf(0, 0x1c);
        st.fill(self, 0x1c);
    }
    if (st.range(0, 2) == 0)
        self[0x14 / 4] = 0;
    else {
        uint32_t *k = (uint32_t *)ST_TRT_MALLOC(0x20);
        st.ret(k != 0);
        self[0x14 / 4] = (uint32_t)(uintptr_t)k;
    }
    unsigned char flags =
        (unsigned char)(heapSelf ? (1 + 2 * (int)st.range(0, 1)) : (2 * (int)st.range(0, 1)));
    void *r = st.call<SectorDynDtor_t>(self, flags);
    st.ret(r == (void *)self);
    if (!heapSelf) {
        st.ret(self[0x14 / 4] != 0);                    // +0x14 kept (NOT zeroed)
        self[0x14 / 4] = 0;                             // dangling heap ptr
    }
}

// --- 0x00460900 SectorListBuilder_ReadFromStream (thiscall(self, stream),
// RET 4 - asm pack THIS session 0x00460900..0x0046097c): stream vtable slot
// +0x20 read(&stackSlot, 2, 1) at 0x00460916, VFS_NotifyRead(stream,n1)
// BEFORE the check (0x0046091f), CMP EBX,1 / JNC (0x00460924-27): ONLY an
// exact 0 fails - n1 negative (0xFFFFFFFF) CONTINUES (unsigned). +0x18 count =
// MOVSX word (0x00460931) of the read slot (the mock writes it);
// malloc(count*4 LEA 0x00460939) stored +0x14 BEFORE the test (0x00460949);
// NULL -> return 0 (not armable: count 0..6 only, a negative int16 would make
// a huge malloc - 0x0045f510 lesson); read#2 (keys,4,count) 0x00460961,
// Notify (0x0046096a), return n2 >= count SIGNED (CMP/JNZ-free SETGE
// 0x00460974-79). The mock stream: fake vtable slot +0x20 = st_tmi_read_mock
// (+0x00 trap); keys heap -> recorded != 0, content copied to cap, then nulled.
typedef int32_t (__attribute__((thiscall)) *SectorListRead_t)(void *, void *);
RE_SELFTEST(0x00460900, "SectorListBuilder_ReadFromStream", 48)
{
    st.ignore(0x0056f920, 0x400);
    uint32_t *rec = (uint32_t *)st.buf(0, 0x180);
    st.fill(rec, 0x180);
    s_tmi_rec = rec;
    s_tmi_cap = (uint8_t *)st.buf(1, 0x40);
    s_tmi_rdN = 0; s_tmi_wrN = 0;
    s_tmi_seed = st.rand();

    uint32_t *self = (uint32_t *)st.buf(2, 0x1c);
    st.fill(self, 0x1c);
    uint32_t *stream = (uint32_t *)st.buf(3, 8);
    st.fill(stream, 8);
    uint32_t *svt = (uint32_t *)st.buf(4, 0x34);
    for (int s = 0; s <= 0x30 / 4; s++) svt[s] = (uint32_t)(uintptr_t)&st_quad_trap;
    svt[0x20 / 4] = (uint32_t)(uintptr_t)&st_tmi_read_mock;
    stream[0] = (uint32_t)(uintptr_t)svt;

    uint32_t k = st.range(0, 6);                        // count16 via the pinned (2,1)
    s_tmi_hdr[0] = (uint8_t)k;
    s_tmi_hdr[1] = 0;                                   // high byte 0 -> MOVSX = k
    uint32_t n1arm = st.range(0, 3);
    s_tmi_rdRet1 = (n1arm == 0) ? 0 : (n1arm == 1) ? (int32_t)0xFFFFFFFFu : 1;
    uint32_t n2arm = st.range(0, 2);
    s_tmi_rdRet2 = (n2arm == 0) ? (k > 0 ? (int32_t)k - 1 : 0) : (int32_t)k;
    int32_t r = st.call<SectorListRead_t>(self, stream);
    st.ret(r);                                          // 0 / 0 / SETGE both ways
    st.ret(self[0x18 / 4]);                             // count = k (n1!=0) or the fill
    st.ret(self[0x14 / 4] != 0);                        // keys array (heap) when n1 != 0
    if (self[0x14 / 4] != 0 && n1arm != 0) {
        const uint8_t *kk = (const uint8_t *)(uintptr_t)self[0x14 / 4];
        for (uint32_t i = 0; i < 4 * k; i++)            // mock-written formula bytes
            s_tmi_cap[i] = kk[i];
    }
    self[0x14 / 4] = 0;                                 // raw heap pointer never compared
}

// --- 0x00460cd0 TileMapImage_LoadFromFile (thiscall(self, name, blockSize),
// RET 8 - asm pack THIS session 0x00460cd0..0x00460e34): +0=bs (0x00460cdc),
// +0x14=0 (0x00460ce2), name[0]==0 -> return self (0x00460ce9); VFS_Open
// (mgr vt +0x14, args name/mode 0x005414a4/source 0x0054a798/line 0x1e -
// open mock RECORDS all four, constants verified against globals.h 743/1248)
// NULL -> return; read(hdr,7,1) + Notify (0x00460d22/2b), n != 1 -> CLOSE,
// return (0x00460e2b); w=MOVSX[hdr+1], h=MOVSX[hdr+3] -> +4/+8, IDIV bs ->
// +0xc/+0x10 (bs==0 -> paired #DE after the +4 store); Mem_Free(old data=NULL)
// 0x00460d5d; malloc(w*h) -> +0x14 before test (0x00460d83), NULL -> CLOSE
// (0x00460d9e, not armable with small w,h); STOSD/STOSB zero-fill; read#2
// (data, w*h, 1) + Notify; n2==1 && FlipVertically(0x00461130, real 1998 on
// both sides) -> CLOSE, keep data (0x00460e0c); else CLOSE + Mem_Free(data) +
// +0x14=0 (0x00460dda-0x00460dfa). Always returns self. w,h 1..6 in the hdr
// (malloc <= 36; negative MOVSX would make the size huge - not armed).
typedef StTileMapImage *(__attribute__((thiscall)) *TmiLoad_t)(
    StTileMapImage *, const char *, int32_t);
RE_SELFTEST(0x00460cd0, "TileMapImage_LoadFromFile", 48)
{
    st.ignore(0x0056f920, 0x400);
    uint32_t *rec = (uint32_t *)st.buf(0, 0x180);
    st.fill(rec, 0x180);
    s_tmi_rec = rec;
    s_tmi_cap = (uint8_t *)st.buf(1, 0x200);
    s_tmi_rdN = 0; s_tmi_wrN = 0;
    s_tmi_seed = st.rand();

    StTileMapImage *img = (StTileMapImage *)st.buf(2, sizeof(StTileMapImage));
    st.fill(img, sizeof(StTileMapImage));
    uint32_t *file = st_tmi_vfs_setup(st, 3, 4, 5, 6);
    s_tmi_openRet = (st.range(0, 2) == 0) ? NULL : (void *)file;

    char *name = (char *)st.buf(7, 0x20);
    if (st.range(0, 3) == 0) name[0] = 0; else strcpy(name, "st_tmi_img.tmi");

    uint32_t w = st.range(1, 6), h = st.range(1, 6);
    s_tmi_hdr[0] = 1; s_tmi_hdr[1] = (uint8_t)w; s_tmi_hdr[2] = 0;
    s_tmi_hdr[3] = (uint8_t)h; s_tmi_hdr[4] = 0; s_tmi_hdr[5] = 7; s_tmi_hdr[6] = 0;
    s_tmi_rdRet1 = (st.range(0, 3) == 0) ? 0 : 1;       // header read arm
    s_tmi_rdRet2 = (st.range(0, 3) == 0) ? 0 : 1;       // data read arm
    uint32_t bsArm = st.range(0, 9);
    int32_t bs = (bsArm == 0) ? 0 : (bsArm == 1) ? -(int32_t)st.range(1, 2)
                                                 : (int32_t)st.range(1, 4);
    StTileMapImage *r = st.call<TmiLoad_t>(img, name, bs);
    st.ret(r == img);
    st.ret(img->blockSize);                             // +0 always written (0x00460cdc)
    st.ret(img->width); st.ret(img->height);            // raw: fill value when not loaded
    st.ret(img->cols);  st.ret(img->rows);
    st.ret(img->data != 0);
    if (s_tmi_openRet != NULL && s_tmi_rdRet1 == 1 && s_tmi_rdRet2 == 1
        && img->data != NULL) {                         // data KEPT (flipped by 0x00461130)
        for (uint32_t i = 0; i < w * h; i++)
            s_tmi_cap[0x100 + i] = img->data[i];        // flipped content compare
    }
    img->data = NULL;                                   // heap pointer never compared
    s_tmi_openRet = NULL;                               // leave the static clean
}

// --- 0x00461030 TileMapImage_SaveToFile (thiscall(self, name), RET 4 - asm
// pack THIS session 0x00461030..0x00461120): name[0]==0 -> return 0
// (0x0046103c); VFS_Open (mode 0x005414cc, source 0x0054a798, line 0xb5)
// NULL -> 0; stack hdr from self+0x04/+0x08 dwords (MOV CX/DX = the LOW
// words: hdr[0]=1, hdr[1..2]=w16, hdr[3..4]=h16, hdr[5]=1, hdr[6]=0),
// write(hdr,7,1) (vt +0x2c) + NotifyWrite, CMP 1; FlipVertically; write
// (data, w*h, 1) + Notify, CMP 1; FlipVertically back; result = 1 only when
// everything holds (0x004610f3 MOV EDI,EBP), VFS_Close ALWAYS after a
// successful open (0x004610f9), returns 0 from the early arms (0x0046111a).
// data NULL + half>0 faults in the first flip (0x00461187 read) - paired;
// data NULL + h<=1 passes the flip and faults in MY write mock only when
// w*h > 0 (memcpy from NULL, paired); w*h == 0 copies nothing (clean arm).
// The data buffer is heap (the flip mutates it; the two write payloads land
// in cap[0..6] and cap[0x100..] from the mock).
typedef int32_t (__attribute__((thiscall)) *TmiSave_t)(StTileMapImage *, const char *);
RE_SELFTEST(0x00461030, "TileMapImage_SaveToFile", 48)
{
    st.ignore(0x0056f920, 0x400);
    uint32_t *rec = (uint32_t *)st.buf(0, 0x180);
    st.fill(rec, 0x180);
    s_tmi_rec = rec;
    s_tmi_cap = (uint8_t *)st.buf(1, 0x400);
    st.fill(s_tmi_cap, 0x400);
    s_tmi_rdN = 0; s_tmi_wrN = 0;
    s_tmi_seed = st.rand();

    StTileMapImage *img = (StTileMapImage *)st.buf(2, sizeof(StTileMapImage));
    st.fill(img, sizeof(StTileMapImage));
    uint32_t *file = st_tmi_vfs_setup(st, 3, 4, 5, 6);
    s_tmi_openRet = (st.range(0, 2) == 0) ? NULL : (void *)file;

    char *name = (char *)st.buf(7, 0x20);
    if (st.range(0, 3) == 0) name[0] = 0; else strcpy(name, "st_tmi_save.tmi");

    img->width  = (int32_t)st.range(0, 5);
    img->height = (int32_t)st.range(0, 5);
    uint32_t n = (uint32_t)img->width * (uint32_t)img->height;   // <= 25
    if (st.range(0, 3) == 0)
        img->data = NULL;
    else {
        uint8_t *d = (uint8_t *)ST_TRT_MALLOC(n ? n : 1);
        st.ret(d != 0);
        for (uint32_t i = 0; i < n; i++)
            d[i] = (uint8_t)(0x5Au ^ (s_tmi_seed + i * 5u));
        img->data = d;
    }
    s_tmi_wrRet1 = (st.range(0, 3) == 0) ? 0 : 1;
    s_tmi_wrRet2 = (st.range(0, 3) == 0) ? 0 : 1;
    st.ret(st.call<TmiSave_t>(img, name));              // 0/1 (fault arms pair)
    st.ret(img->data != 0);
    st.ret(img->width); st.ret(img->height); st.ret(img->cols); st.ret(img->rows);
    img->data = NULL;                                   // heap pointer never compared
    s_tmi_openRet = NULL;
}

// RE_SELFTEST_SKIP(0x00461780): MeshColliderBuilder_Ctor - every path calls
// MeshGeomExtractor_Ctor 0x00491f80 first: C3DModelInstance_TransformVerticesToWorld
// 0x004a2960 is an accepted NOT TESTABLE (st_world.cpp:6530 - it runs
// CModelInstance_RenderHierarchical 0x004d0dd0 against the uninitialised D3D
// device), the matrix copy at 0x00492050 dereferences *(pModelInst+0x90), and
// the execute-buffer arms fault at 0x004c8040 (CD3DExecuteBufferInspector_Construct
// dereferences pEB; the invalid-magic arm reaches Stratosphere_FatalErrorBox,
// whose CRT exit killed the process for the 0x004dc750 skip, session 529).
// With every mockable path faulting, the case set would be all-faults = BAD.
// RE_SELFTEST_SKIP(0x00461b70): hooked (terrain.cpp:4467) but not drivable from the harness: every arm first runs the front half, which allocates through the 1998 allocator callees 0x005230f0 / 0x005231c0 / 0x00523220 and calls the extractor cluster 0x00492a20 / 0x00462f00 / 0x004631b0 whose ctor 0x00461780 is NOT TESTABLE in this very file (block above), and the review-1126 #6 line (00461e8d-92, k = nMin/2) sits behind the 00461e88 `L > 0` x87 gate that needs a buffer geometry the heap arms never reach. Verified in asm THIS session (decomp/strat_all.asm 126383-126386).

// ===========================================================================
// ---- M136u chunk 4 (session 536): the LAST 7 blind fns - the collider/
// extractor cluster (asm from the context pack, sub-callees via asm.py/Ghidra
// THIS session). All heap frees go through the 1998 free 0x00523220, so every
// freed block MUST be ST_TRT_MALLOC'd (st.buf pool address -> harness fault).
// ===========================================================================

// --- 0x004620d0 ContourList_Free (fastcall(self ECX, freeVerts EDX), plain
// RET - asm pack THIS session 0x004620d0..0x00462112): freeVerts != 0 -> loop
// i<self[0] freeing entries[i].verts = [entries + i*8 + 4] (0x004620e3);
// Mem_Free(entries) at 0x004620fb UNCONDITIONALLY; entries=0 (0x00462103),
// count=0 (0x0046210a). Entry = {count +0, verts +4} (the BuildContour-
// Polygons stores at +0/+4 confirm, see 0x004622b7/0x004622c2). entries NULL
// with count>0 && freeVerts arms the paired deref at 0x004620e3 (minority).
// entries + every verts block heap (freed by the FUT; free(NULL) fine).
struct StContourEntry { int32_t n; float *verts; };
struct StContourList { int32_t count; StContourEntry *entries; };
static_assert(sizeof(StContourEntry) == 8, "StContourEntry size");

typedef void (__attribute__((fastcall)) *ContourListFree_t)(StContourList *, int32_t);
RE_SELFTEST(0x004620d0, "ContourList_Free", 32)
{
    st.ignore(0x0056f920, 0x400);
    StContourList *L = (StContourList *)st.buf(0, sizeof(StContourList));
    st.fill(L, sizeof(StContourList));
    int32_t n = (int32_t)st.range(0, 4);
    L->count = n;
    if (st.range(0, 4) == 0) {
        L->entries = NULL;                    // count>0 & freeVerts -> paired
    } else {
        StContourEntry *e = (StContourEntry *)
            ST_TRT_MALLOC((uint32_t)(n ? n : 1) * 8u);
        st.ret(e != 0);
        for (int32_t i = 0; i < n; i++)
            e[i].n = (int32_t)st.range(0, 6);
            // verts heap (freed by FUT) or NULL (free(NULL) arm)
        for (int32_t i = 0; i < n; i++)
            e[i].verts = (st.range(0, 2) == 0) ? NULL
                          : (float *)ST_TRT_MALLOC(0x10);
        L->entries = e;
    }
    int32_t freeVerts = (int32_t)st.range(0, 1);
    st.call<ContourListFree_t>(L, freeVerts);
    st.ret(L->entries == 0);
    st.ret(L->count == 0);
}

// --- 0x004632d0 MeshColliderBuilder_FindOrAddUniqueVertex (thiscall(self,
// v), RET 4 - asm pack THIS session 0x004632d0..0x0046345e): arr84 scan;
// per element p = *slot: x87 FCOMP equality on x/y/z (TEST AH,0x40 chains,
// all equal -> free(v), return k at 0x00463379), else s = dx*(float)dx +
// dz*dz (dx FST-rounded through the ARG SLOT at 0x00463351 - the restore at
// 0x0046338e puts v back before the 0x0046342b copy, so the stored value is
// always the pointer) and FCOMP [0x0053c260] k_XZDupToleranceSqF with
// TEST AH,1 (s < tol OR unordered -> free(v), return k). No dup: cap==count
// -> realloc(pData,(cap+growBy)*esz) (0x005231c0), bZeroInit memsets the new
// bytes; slot = pData + cnt*esz; nCount++; return saved (= nCount at entry).
// v MUST be heap (freed on every dup arm). pData heap (realloc). Header +
// element triples in st.buf (never freed here, fully compared via relations).
// elemSize pinned to 4 (the ctor's value at 0x00492014); NULL element slot ->
// paired fault at 0x0046331a (minority arm).
typedef int32_t (__attribute__((thiscall)) *FindOrAdd_t)(StMeshColliderBuilder *, float *);
RE_SELFTEST(0x004632d0, "MeshColliderBuilder_FindOrAddUniqueVertex", 48)
{
    st.ignore(0x0056f920, 0x400);
    StMeshColliderBuilder *b = (StMeshColliderBuilder *)st.buf(0, sizeof(StMeshColliderBuilder));
    st.fill(b, sizeof(StMeshColliderBuilder));

    const int kMaxE = 4;
    CDynArray *arr = (CDynArray *)st.buf(1, sizeof(CDynArray));
    st.fill(arr, sizeof(CDynArray));
    b->arr84 = (st.range(0, 5) == 0) ? NULL : arr;    // NULL -> return saved=0

    int32_t cnt = (int32_t)st.range(0, kMaxE);
    int32_t growBy = (int32_t)st.range(1, 3);
    int32_t cap = (st.range(0, 1) == 0) ? cnt : cnt + 2;   // grow arm / direct arm
    arr->nCount = cnt;
    arr->nElemSize = 4;
    arr->nCapacity = cap;
    arr->nGrowBy = growBy;
    arr->bZeroInit = (int32_t)st.range(0, 1);

    float *tri = (float *)st.buf(2, (size_t)kMaxE * 3 * sizeof(float));
    st.fill(tri, (size_t)kMaxE * 3 * sizeof(float));
    // force one exact-equal element in a third of the cases
    int dupIdx = (st.range(0, 2) == 0) ? (int)st.range(0, (uint32_t)(cnt ? cnt - 1 : 0)) : -1;

    void **slots = (void **)ST_TRT_MALLOC((uint32_t)((cap > 0 ? cap : 0) + growBy + 2) * 4u);
    st.ret(slots != 0);
    arr->pData = slots;
    for (int i = 0; i < kMaxE; i++) {
        tri[i * 3 + 0] = (float)((int32_t)st.range(0, 4000) - 2000) * 0.25f;
        tri[i * 3 + 1] = (float)((int32_t)st.range(0, 4000) - 2000) * 0.25f;
        tri[i * 3 + 2] = (float)((int32_t)st.range(0, 4000) - 2000) * 0.25f;
    }
    if (dupIdx >= 0) { tri[dupIdx * 3 + 0] = 7.5f; tri[dupIdx * 3 + 1] = 2.5f; tri[dupIdx * 3 + 2] = 9.5f; }
    void *want[kMaxE];
    for (int i = 0; i < cnt; i++)
        want[i] = slots[i] = (st.range(0, 7) == 0) ? NULL : &tri[i * 3]; // NULL -> paired fault

    float *v = (float *)ST_TRT_MALLOC(12);
    st.ret(v != 0);
    if (dupIdx >= 0) {                       // exact-equal arm
        v[0] = 7.5f; v[1] = 2.5f; v[2] = 9.5f;
    } else {
        int nearArm = (int)st.range(0, 3);
        v[0] = nearArm == 0 ? (tri[0] + 0.5f) : (float)((int32_t)st.range(0, 9000) - 4500) * 0.5f;
        v[1] = (float)((int32_t)st.range(0, 9000) - 4500) * 0.5f;
        v[2] = nearArm == 1 ? tri[2] : (float)((int32_t)st.range(0, 9000) - 4500) * 0.5f;
        if (st.range(0, 9) == 0) { uint32_t bits = st.rand(); memcpy(&v[1], &bits, 4); } // NaN/inf tol arm
    }

    int32_t r = st.call<FindOrAdd_t>(b, v);
    st.ret(r);
    if (b->arr84 != NULL) {
        st.ret(arr->nCount);                                // cnt or cnt+1
        st.ret(arr->nCapacity == cap + growBy);             // realloc happened
        if (arr->nCount == cnt + 1) {                       // add arm: v stored
            st.ret(*(void **)((char *)arr->pData + (size_t)cnt * 4u) == v);
            for (int i = 0; i < cnt; i++)                   // earlier slots kept
                st.ret(*(void **)((char *)arr->pData + (size_t)i * 4u) == want[i]);
        }
        crt_free(arr->pData);                               // slots or realloc'd
        arr->pData = NULL;                                  // side-local heap ptr
    }
}

// --- The extractor view + mock-object helpers shared by 0x00492110,
// 0x00461a10 and 0x00492a20. Offsets pinned by the asm pack THIS session
// (ctor 0x00491fd2/0x00492024/0x00492059 store +0x5c/+0x70/+0x78; dtor
// 0x00492115-0x00492192 reads +0x78/+0x74/+0x70/+0x5c/+0x48; Extract
// 0x00492a41 reads inspector+0x08 = self+0x50, 0x00492a71 stores +0x78).
// Sub-destructors (asm THIS session): Inspector_Destruct 0x004c8090 is
// "obj = [ECX]; if (obj) CALL [[obj]]'s slot +0x08 with PUSH obj, callee
// pops (RET at 0x004c809c, no ADD ESP)"; TriangleExtractor_Destruct
// 0x004c85a0 first frees [[+8]] and [+8] (heap!) when +8 != 0, then the
// same slot +0x08 Release. NOTE the this-pointer of those slot calls is
// the VTABLE ([obj] loaded into ECX at 0x004c8096/0x004c8099), the object
// travels as the pushed argument.
struct StMeshGeomExtractor {
    void    *vtable;        // +0x00
    uint8_t  matrix[0x40];  // +0x04..+0x43
    int32_t  extracted;     // +0x44
    uint32_t insp[5];       // +0x48 {pEB, vtxData, count, cmd, cmdEnd}
    uint32_t ext[5];        // +0x5c {pEB, -, heapBlock, -, -}
    CDynArray *arr;         // +0x70 m_pArray
    int32_t   freeElems;    // +0x74 m_bFreeArrayElements
    float    *pVerts;       // +0x78 m_pVertexPositions
};
static_assert(offsetof(StMeshGeomExtractor, extracted) == 0x44, "extracted");
static_assert(offsetof(StMeshGeomExtractor, insp) == 0x48, "insp");
static_assert(offsetof(StMeshGeomExtractor, ext) == 0x5c, "ext");
static_assert(offsetof(StMeshGeomExtractor, arr) == 0x70, "arr");
static_assert(offsetof(StMeshGeomExtractor, pVerts) == 0x78, "pVerts");

static void __attribute__((thiscall)) st_mg_release_stub(void *vt, void *obj)
{
    (void)vt;                                   // this = the vtable (see above)
    ((uint32_t *)obj)[1] = 0x52454C35u;         // object+4 marker (st.buf)
}
// slot-0 scalar-deleting-dtor stand-in (this = object, PUSH flags, RET 4 -
// the dtor loops at 0x00461a29/0x00461a5e/0x00461b16 never ADD ESP): writes
// a marker at object+4; deliberately does NOT free (items live in st.buf).
static void __attribute__((thiscall)) st_mcb_slot0_stub(void *self, uint32_t flags)
{
    ((uint32_t *)self)[1] = 0x44543000u | (flags & 0xffu);
}
// 0xA0 mock blob: +0x00 inspector-pEB obj(+4), +0x10 its vt(6 slots, +0x08
// Release); +0x30 extractor-pEB obj, +0x40 its vt; +0x60 slot0 vt(+0x00 =
// slot0 stub); +0x78..+0x9F five 2-dword mock objects sharing that vt
// (obj94, arr8c items 0-1, arr7c items 0-1; the 0x00492a20 test re-uses the
// tail for its pEB-object + vtable fixture (0x00492a20 test, slots +0x00/+0x10).
static uint32_t *st_mc_blob(re_st_ctx &st, int slot)
{
    uint32_t *mb = (uint32_t *)st.buf(slot, 0xA0);
    st.fill(mb, 0xA0);
    uint32_t *piOb = mb + 0x00 / 4, *piVt = mb + 0x10 / 4;
    uint32_t *peOb = mb + 0x30 / 4, *peVt = mb + 0x40 / 4;
    uint32_t *soVt = mb + 0x60 / 4;
    for (int s = 0; s < 6; s++) {
        piVt[s] = (uint32_t)(uintptr_t)&st_quad_trap;
        peVt[s] = (uint32_t)(uintptr_t)&st_quad_trap;
        soVt[s] = (uint32_t)(uintptr_t)&st_quad_trap;
    }
    piVt[0x08 / 4] = peVt[0x08 / 4] = (uint32_t)(uintptr_t)&st_mg_release_stub;
    soVt[0] = (uint32_t)(uintptr_t)&st_mcb_slot0_stub;
    piOb[0] = (uint32_t)(uintptr_t)piVt;
    peOb[0] = (uint32_t)(uintptr_t)peVt;
    for (int o = 0; o < 5; o++)
        mb[0x78 / 4 + o * 2] = (uint32_t)(uintptr_t)soVt;
    return mb;
}
// pEB GetInfo-style slot +0x10 (0x004c8167 PUSH desc, 0x004c8177 PUSH pEB,
// CALL [[pEB]+0x10], NO ADD ESP at 0x004c8185 -> RET 8): desc[4] = the
// vertex-array offset read back at 0x004c8198; MUST return 0 (non-zero makes
// GetVertex 0x004c80a0 fail at 0x004c8315 -> GetPos leaves the scratch
// window untouched -> the FUT copies stale stack -> UNINIT).
static int32_t __attribute__((thiscall)) st_mge_getinfo_stub(void *vt, void *pEB, uint32_t *desc)
{
    (void)vt;                                   // this = the pEB vtable
    desc[1] = 0;                                // E-0x50: read at 0x004c82e9
    desc[2] = 0;                                // E-0x4c: transform arm only
    desc[3] = 0;                                // E-0x48: the walk base pair
    desc[4] = 0;                                // E-0x44 -> vertex-array offset
    ((uint32_t *)pEB)[1] = 0x47455430u;         // 'GET0' marker, st.buf
    return 0;
}

// --- 0x00492110 MeshGeomExtractor_Dtor (thiscall(self), plain RET - asm pack
// THIS session 0x00492110..0x0049219a): +0 = 0x53cd20 (0x00492118); pVerts
// (+0x78, loaded BEFORE the vtable store) -> reads [pVerts-4], DEC (dead),
// Mem_Free(pVerts-4) at 0x0049212a: pVerts must be (heap block)+4; freeElems
// (+0x74) -> free each NON-NULL element of m_pArray (+0x70) (0x0049215a);
// then free pData and the header (0x00492176/0x0049217f - header MUST be
// heap); then the two sub-Destructs (mock arms above; all-zero = no-ops).
typedef void (__attribute__((thiscall)) *GeomDtor_t)(StMeshGeomExtractor *);
RE_SELFTEST(0x00492110, "MeshGeomExtractor_Dtor", 32)
{
    st.ignore(0x0056f920, 0x400);
    StMeshGeomExtractor *e = (StMeshGeomExtractor *)st.buf(0, sizeof(StMeshGeomExtractor));
    st.fill(e, sizeof(StMeshGeomExtractor));
    uint32_t *mb = st_mc_blob(st, 1);

    int pArm = (int)st.range(0, 2);             // 0 none, 1 Release, 2 Release + ext[2] free
    e->insp[0] = pArm >= 1 ? (uint32_t)(uintptr_t)(mb + 0x00 / 4) : 0;
    e->ext[0]  = pArm == 2 ? (uint32_t)(uintptr_t)(mb + 0x30 / 4) : 0;
    if (pArm == 2) {
        uint32_t *outer = (uint32_t *)ST_TRT_MALLOC(0x10);   // freed by FUT
        st.ret(outer != 0);
        outer[0] = (uint32_t)(uintptr_t)ST_TRT_MALLOC(0x10); // inner, freed too
        e->ext[2] = (uint32_t)(uintptr_t)outer;
    } else {
        e->ext[2] = 0;
    }

    if (st.range(0, 3) == 0)
        e->pVerts = NULL;
    else {
        uint8_t *blk = (uint8_t *)ST_TRT_MALLOC(0x20);       // free(blk) via pVerts-4
        st.ret(blk != 0);
        e->pVerts = (float *)(blk + 4);
    }

    e->freeElems = (int32_t)st.range(0, 1);
    if (st.range(0, 3) == 0) {
        e->arr = NULL;
    } else {
        CDynArray *a = (CDynArray *)ST_TRT_MALLOC(0x18);     // header freed by FUT
        st.ret(a != 0);
        int32_t n = (int32_t)st.range(0, 3);
        a->nCount = n; a->nElemSize = 4; a->nCapacity = n; a->nGrowBy = 0; a->bZeroInit = 0;
        void **sl = (void **)ST_TRT_MALLOC((uint32_t)(n ? n : 1) * 4u);   // freed by FUT
        st.ret(sl != 0);
        for (int32_t i = 0; i < n; i++)
            sl[i] = (st.range(0, 2) == 0) ? NULL : ST_TRT_MALLOC(0x10);   // freed by FUT
        a->pData = sl;
        e->arr = a;
    }

    st.call<GeomDtor_t>(e);
    st.ret(e->arr != 0);       st.ret(e->pVerts != 0);
    st.ret(mb[0x00 / 4 + 1] == 0x52454C35u);      // inspector Release ran?
    st.ret(mb[0x30 / 4 + 1] == 0x52454C35u);      // extractor Release ran?
    e->arr = NULL; e->pVerts = NULL;              // dangling heap values
}

// --- 0x00461a10 MeshColliderBuilder_Dtor (thiscall(self), plain RET - asm
// pack THIS session 0x00461a10..0x00461b47): +0 = 0x53c290; obj94 -> slot0
// with flags 3; flag90 -> slot0(1) per arr8c item; arr8c header+pData freed
// ALWAYS (0x00461a76/0x00461a80, header re-read); flag88 -> plain free of
// each arr84 item; arr84 freed always; flag80 -> slot0(1) per arr7c item;
// arr7c freed always; then MeshGeomExtractor_Dtor on the base (0x00461b3f
// CALL 0x00492110 - default mode runs the 1998 body there, Together mine).
// Array headers + pData heap (freed); arr8c/arr7c items are MOCK objects in
// the st.buf blob (slot0 stub marks, never frees); arr84 items heap (freed).
// Dangling header pointers are recorded != 0 then nulled.
typedef void (__attribute__((thiscall)) *McbDtor_t)(StMeshColliderBuilder *);
RE_SELFTEST(0x00461a10, "MeshColliderBuilder_Dtor", 40)
{
    st.ignore(0x0056f920, 0x400);
    StMeshColliderBuilder *b = (StMeshColliderBuilder *)st.buf(0, sizeof(StMeshColliderBuilder));
    st.fill(b, sizeof(StMeshColliderBuilder));
    uint32_t *mb = st_mc_blob(st, 1);
    StMeshGeomExtractor *base = (StMeshGeomExtractor *)b;   // +0x00..0x7b

    // obj94 + per-array fixtures. Item objects: blob +0x78 (c8), +0x80, +0x88 (c7).
    b->obj94 = st.range(0, 2) == 0 ? NULL : (void *)(mb + 0x78 / 4);
    b->flag90 = (int32_t)st.range(0, 1);
    CDynArray *a8c = NULL, *a84 = NULL, *a7c = NULL;
    if (st.range(0, 3) == 0) b->arr8c = NULL;
    else { a8c = (CDynArray *)ST_TRT_MALLOC(0x18); b->arr8c = a8c;
        a8c->nCount = (int32_t)st.range(0, 2); a8c->nElemSize = 4;
        a8c->nCapacity = a8c->nCount; a8c->nGrowBy = 0; a8c->bZeroInit = 0;
        void **sl = (void **)ST_TRT_MALLOC((uint32_t)(a8c->nCount ? a8c->nCount : 1) * 4u);
        for (int i = 0; i < a8c->nCount; i++) sl[i] = mb + 0x78 / 4 + i * 2;  // blob items
        a8c->pData = sl; }
    if (st.range(0, 3) == 0) b->arr84 = NULL;
    else { a84 = (CDynArray *)ST_TRT_MALLOC(0x18); b->arr84 = a84;
        a84->nCount = (int32_t)st.range(0, 2); a84->nElemSize = 4;
        a84->nCapacity = a84->nCount; a84->nGrowBy = 0; a84->bZeroInit = 0;
        void **sl = (void **)ST_TRT_MALLOC((uint32_t)(a84->nCount ? a84->nCount : 1) * 4u);
        for (int i = 0; i < a84->nCount; i++)
            sl[i] = st.range(0, 2) == 0 ? NULL : ST_TRT_MALLOC(0x10);  // freed by FUT
        a84->pData = sl; }
    if (st.range(0, 3) == 0) b->arr7c = NULL;
    else { a7c = (CDynArray *)ST_TRT_MALLOC(0x18); b->arr7c = a7c;
        a7c->nCount = (int32_t)st.range(0, 2); a7c->nElemSize = 4;
        a7c->nCapacity = a7c->nCount; a7c->nGrowBy = 0; a7c->bZeroInit = 0;
        void **sl = (void **)ST_TRT_MALLOC((uint32_t)(a7c->nCount ? a7c->nCount : 1) * 4u);
        for (int i = 0; i < a7c->nCount; i++) sl[i] = mb + 0x90 / 4 + i * 2;  // blob items
        a7c->pData = sl; }
    b->flag88 = (int32_t)st.range(0, 1);
    b->flag80 = (int32_t)st.range(0, 1);

    // extractor-base tail (same arms as the 0x00492110 test above)
    base->insp[0] = 0; base->ext[0] = 0; base->ext[2] = 0;
    if (st.range(0, 3) == 0) base->pVerts = NULL;
    else {
        uint8_t *blk = (uint8_t *)ST_TRT_MALLOC(0x20);
        base->pVerts = (float *)(blk + 4);            // freed via pVerts-4
    }
    base->freeElems = (int32_t)st.range(0, 1);
    base->arr = st.range(0, 2) == 0 ? NULL
              : (CDynArray *)ST_TRT_MALLOC(0x18);     // empty header, freed
    if (base->arr) { base->arr->nCount = 0; base->arr->nElemSize = 4;
                     base->arr->nCapacity = 0; base->arr->nGrowBy = 0;
                     base->arr->bZeroInit = 0; base->arr->pData = NULL; }

    st.call<McbDtor_t>(b);
    st.ret(b->arr7c != 0); st.ret(b->arr84 != 0); st.ret(b->arr8c != 0);
    st.ret(base->arr != 0); st.ret(base->pVerts != 0);
    st.ret(mb[0x78 / 4 + 1]);          // obj94 slot0 marker (flags 3 -> 0x44543003)
    st.ret(mb[0x80 / 4 + 1]);          // arr8c item#0 marker (0x44543001 if walked)
    st.ret(mb[0x90 / 4 + 1]);          // arr7c item#0 marker
    b->arr7c = NULL; b->arr84 = NULL; b->arr8c = NULL;
    base->arr = NULL; base->pVerts = NULL;            // dangling heap values
}

// --- 0x004618c0 MeshColliderBuilder_ScalarDeletingDtor (thiscall(self, flags),
// RET 4 - asm THIS session 0x004618c0..0x00461a09): identical walk to the
// 0x00461a10 test above (vtable = 0x53c290 at 0x004618cb, obj94 vt[0](3),
// flag90 -> arr8c items vt[0](1), free arr8c data+header re-read at 0x00461916,
// flag88 -> plain free of each arr84 item, free arr84, flag80 -> arr7c items
// vt[0](1), free arr7c, base dtor CALL 0x00492110 at 0x004619ed) PLUS the
// deleting tail: TEST byte [E+0x4],1 (0x004619f4) -> PUSH self; CALL 0x00523220,
// then MOV EAX,EBX; RET 4. Same chunk-2 heap recipe: heap self allows bit0,
// st.buf self forces it clear (Mem_Free of an st.buf address faults the pool).
typedef StMeshColliderBuilder *(__attribute__((thiscall)) *McbScalarDtor_t)(
    StMeshColliderBuilder *, uint32_t);
RE_SELFTEST(0x004618c0, "MeshColliderBuilder_ScalarDeletingDtor", 30)
{
    st.ignore(0x0056f920, 0x400);
    bool heapSelf = (st.range(0, 2) == 0);
    StMeshColliderBuilder *b;
    if (heapSelf) {
        b = (StMeshColliderBuilder *)ST_TRT_MALLOC(sizeof(StMeshColliderBuilder));
        st.ret(b != 0);
        st.fill(b, sizeof(StMeshColliderBuilder));
    } else {
        b = (StMeshColliderBuilder *)st.buf(0, sizeof(StMeshColliderBuilder));
        st.fill(b, sizeof(StMeshColliderBuilder));
    }
    uint32_t *mb = st_mc_blob(st, 1);
    StMeshGeomExtractor *base = (StMeshGeomExtractor *)b;

    b->vtable = (void *)0xA5A5A5A5u;                 // overwritten at 0x004618cb
    b->obj94 = st.range(0, 2) == 0 ? NULL : (void *)(mb + 0x78 / 4);
    b->flag90 = (int32_t)st.range(0, 1);
    if (st.range(0, 3) == 0) b->arr8c = NULL;
    else { CDynArray *a8c = (CDynArray *)ST_TRT_MALLOC(0x18); b->arr8c = a8c;
        a8c->nCount = (int32_t)st.range(0, 2); a8c->nElemSize = 4;
        a8c->nCapacity = a8c->nCount; a8c->nGrowBy = 0; a8c->bZeroInit = 0;
        void **sl = (void **)ST_TRT_MALLOC((uint32_t)(a8c->nCount ? a8c->nCount : 1) * 4u);
        for (int i = 0; i < a8c->nCount; i++) sl[i] = mb + 0x78 / 4 + i * 2;  // blob items
        a8c->pData = sl; }
    if (st.range(0, 3) == 0) b->arr84 = NULL;
    else { CDynArray *a84 = (CDynArray *)ST_TRT_MALLOC(0x18); b->arr84 = a84;
        a84->nCount = (int32_t)st.range(0, 2); a84->nElemSize = 4;
        a84->nCapacity = a84->nCount; a84->nGrowBy = 0; a84->bZeroInit = 0;
        void **sl = (void **)ST_TRT_MALLOC((uint32_t)(a84->nCount ? a84->nCount : 1) * 4u);
        for (int i = 0; i < a84->nCount; i++)
            sl[i] = st.range(0, 2) == 0 ? NULL : ST_TRT_MALLOC(0x10);  // freed
        a84->pData = sl; }
    if (st.range(0, 3) == 0) b->arr7c = NULL;
    else { CDynArray *a7c = (CDynArray *)ST_TRT_MALLOC(0x18); b->arr7c = a7c;
        a7c->nCount = (int32_t)st.range(0, 2); a7c->nElemSize = 4;
        a7c->nCapacity = a7c->nCount; a7c->nGrowBy = 0; a7c->bZeroInit = 0;
        void **sl = (void **)ST_TRT_MALLOC((uint32_t)(a7c->nCount ? a7c->nCount : 1) * 4u);
        for (int i = 0; i < a7c->nCount; i++) sl[i] = mb + 0x90 / 4 + i * 2;  // blob items
        a7c->pData = sl; }
    b->flag88 = (int32_t)st.range(0, 1);
    b->flag80 = (int32_t)st.range(0, 1);

    // extractor-base tail (same arms as the 0x00492110 test above)
    base->insp[0] = 0; base->ext[0] = 0; base->ext[2] = 0;
    if (st.range(0, 3) == 0) base->pVerts = NULL;
    else {
        uint8_t *blk = (uint8_t *)ST_TRT_MALLOC(0x20);
        base->pVerts = (float *)(blk + 4);            // freed via pVerts-4
    }
    base->freeElems = (int32_t)st.range(0, 1);
    base->arr = st.range(0, 2) == 0 ? NULL
              : (CDynArray *)ST_TRT_MALLOC(0x18);     // empty header, freed
    if (base->arr) { base->arr->nCount = 0; base->arr->nElemSize = 4;
                     base->arr->nCapacity = 0; base->arr->nGrowBy = 0;
                     base->arr->bZeroInit = 0; base->arr->pData = NULL; }

    uint32_t flags = heapSelf ? (1u + 2u * st.range(0, 1)) : (2u * st.range(0, 1));
    StMeshColliderBuilder *r = st.call<McbScalarDtor_t>(b, flags);
    st.ret(r == b);                                   // MOV EAX,EBX 0x00461a05
    st.ret(mb[0x78 / 4 + 1]);          // obj94 slot0 marker (flags 3)
    st.ret(mb[0x80 / 4 + 1]);          // arr8c item#0 marker
    st.ret(mb[0x90 / 4 + 1]);          // arr7c item#0 marker
    if (!heapSelf) {
        // base dtor store at +0: 0x53c290 at 0x004618cb then 0x53cd20 at 0x00492118
        st.ret((uint32_t)(uintptr_t)b->vtable == 0x0053cd20u);
        st.ret(b->arr7c != 0); st.ret(b->arr84 != 0); st.ret(b->arr8c != 0);
        st.ret(base->arr != 0); st.ret(base->pVerts != 0);
        b->arr7c = NULL; b->arr84 = NULL; b->arr8c = NULL;
        base->arr = NULL; base->pVerts = NULL;        // dangling heap values
    }
}

// --- 0x00492a20 CMeshGeometryExtractor_ExtractTransformedVertices (thiscall
// (self), plain RET - asm pack THIS session 0x00492a20..0x00492bbe): +0x44
// set -> return 1 (0x00492a34). nTri = inspector+0x08 = self+0x50 (0x00492a41
// - the 2026-11-08 W11 fix; span-pointer misread before). Mem_Alloc(nTri*12+4)
// (0x00492a53 CALL 0x00523420), hdr[0] = nTri (never re-read), pPos = hdr+4
// stored to +0x78 BEFORE the NULL test (0x00492a71); NULL -> return 0 with
// +0x44 CLEAR. Per i: CALL 0x004c8360 (ECX = &inspector, RET 8, no ADD ESP
// at 0x00492aae). GetPos -> GetVertex 0x004c80a0 (asm THIS session): the
// record = insp+4 + (i<<5) + desc[4] via the pEB slot +0x10 stub above; the
// command walk [insp+0xC, +0x10) is EMPTY (both zero -> JNC 0x004c82e5, no
// transform opcodes - the 0x09 matrix arm and the 0x06 D3D arm are left to
// the renderqueue lane); then scratch[0..2] = record[0,4,8] and the tail
// CALL at 0x004c82fe-0x004c8303 goes through the INSPECTOR's pEB object
// (EMPIRICAL via tagged vtables THIS session: EAX = pushed pEB, ECX =
// [pEB], CALL [ECX+0x14] - record[0] itself is only ever a VALUE, never a
// chain head). pVt[+0x14] = my Release stand-in (RET 4, no ADD ESP site).
// Back in GetPos: FLD/FSTP rounds scratch[0] through float (0x004c837c/8c),
// scratch[1]/[2] raw. FUT stores the 3 floats at pPos+12i (0x00492aaf-c4)
// and pushes (pPos+12i) as the element via the stack window (0x00492ad1 ->
// 0x00492b61 MOVSD, elemSize 4); m_pArray re-read from +0x70 EVERY iteration:
// NULL -> return 0, +0x44 STAYS CLEAR (0x00492ba1 - the 2026-11-08 fix).
// grow arms: cap==count -> realloc + bZeroInit memset (the ctor's cap8/grow8
// here: cap 2/4, growBy 2, nTri up to 4). The alloc-FAIL return-0 arm is not
// armed (a wrapped 4 GB size thrashes the 1998 allocator - huge-malloc hang).
// pVerts[0] = record[0] = the constant 0x3dcccccd (FLD/FSTP round-trips it
// exactly; no heap/st.buf bits in the compared floats).
typedef int32_t (__attribute__((thiscall)) *ExtractVtx_t)(StMeshGeomExtractor *);
RE_SELFTEST(0x00492a20, "CMeshGeometryExtractor_ExtractTransformedVertices", 40)
{
    st.ignore(0x0056f920, 0x400);
    StMeshGeomExtractor *e = (StMeshGeomExtractor *)st.buf(0, sizeof(StMeshGeomExtractor));
    st.fill(e, sizeof(StMeshGeomExtractor));
    e->pVerts = NULL;   // early-return arms never write +0x78: a garbage
                        // st.buf fill value would make the body free junk
                        // (heap corruption -> the spin seen 2026-11-23)
    uint32_t *mb = st_mc_blob(st, 1);

    // pEB for the inspector: vtable slots +0x10 GetInfo, +0x14 Release
    // (the tail CALL of GetVertex, see the model note above the test).
    uint32_t *pEB  = mb + 0x00 / 4, *pVt = mb + 0x10 / 4;
    pVt[0x10 / 4] = (uint32_t)(uintptr_t)&st_mge_getinfo_stub;
    pVt[0x14 / 4] = (uint32_t)(uintptr_t)&st_mg_release_stub;

    e->extracted = st.range(0, 3) == 0 ? 1 : 0;       // early-return-1 arm
    // nTri 0..4: the alloc-FAIL arm (nTri*12+4 wraps huge) is NOT armed - a
    // 4 GB request makes the 1998 allocator thrash/hang the run (huge-malloc
    // hang lesson, session 534).
    int32_t nTri = (int32_t)st.range(0, 4);
    e->insp[0] = (uint32_t)(uintptr_t)pEB;
    e->insp[3] = e->insp[4] = 0;                      // empty command window

    float *recs = (float *)st.buf(2, 8 * 0x20);
    st.fill(recs, 8 * 0x20);
    uint32_t cbits = 0x3dcccccd;                      // ~0.1f: record[0] VALUE
    for (int i = 0; i < 8; i++) {
        memcpy(&recs[i * 8 + 0], &cbits, 4);          // stored through FLD/FSTP
        recs[i * 8 + 1] = st_terrain_float(st);
        recs[i * 8 + 2] = st_terrain_float(st);
    }
    e->insp[1] = (uint32_t)(uintptr_t)recs;
    e->insp[2] = (uint32_t)nTri;

    CDynArray *a = (CDynArray *)st.buf(3, sizeof(CDynArray));
    st.fill(a, sizeof(CDynArray));
    e->pVerts = NULL;    // the FUT always stores +0x78 (0x00492a71) - pin the
                         // fill junk to 0 so the early-return arm leaves a 0
                         // the body can read (garbage -> crt_free of junk hung
                         // the heap on 2026-11-23)
    e->arr = st.range(0, 4) == 0 ? NULL : a;          // return-0 arm
    if (e->arr) {
        a->nCount = 0; a->nElemSize = 4;
        a->nCapacity = (int32_t)st.range(0, 1) == 0 ? 2 : 4;
        a->nGrowBy = 2;
        a->bZeroInit = (int32_t)st.range(0, 1);
        a->pData = ST_TRT_MALLOC((uint32_t)a->nCapacity * 4u);   // realloc'd/freed by FUT
        st.ret(a->pData != 0);
    }

    int32_t r = st.call<ExtractVtx_t>(e);
    st.ret(r);
    st.ret(e->extracted);
    float *p = e->pVerts;                              // side-local heap view
    st.ret(p != NULL);
    if (p != NULL && r == 1)
        for (int32_t i = 0; i < nTri; i++)
            for (int j = 0; j < 3; j++) {
                int32_t bits; float f = p[i * 3 + j];
                memcpy(&bits, &f, 4);
                st.ret(bits);
            }
    if (e->arr) {
        st.ret(a->nCount);
        for (int32_t i = 0; i < a->nCount; i++)        // element == pPos+12i
            st.ret(*(uint32_t *)((char *)a->pData + (size_t)i * 4u) ==
                   (uint32_t)(uintptr_t)((uint8_t *)p + 12u * (uint32_t)i));
        crt_free(a->pData);
        a->pData = NULL;
    }
    if (p != NULL) crt_free((uint8_t *)p - 4);         // the Mem_Alloc block
    e->pVerts = NULL;                                  // dangling heap value
}

// --- 0x00462120 MeshColliderBuilder_BuildContourPolygons (thiscall(self,
// out, nVerts, closeIdx, polyCountM1, simplify), RET 0x14 - asm pack THIS
// session 0x00462120..0x004624f1): malloc nVerts*12 scratch (fail arm not
// armable), malloc (polyCountM1+1)*8 entries stored to out+4 BEFORE the
// NULL test (0x0046217b), memset; per poly gather while k < nVerts, break
// when cnt < polyCountM1 && closeIdx[cnt] == k (0x004621e1-eb); edge =
// arr8c[k], vStart = [edge + 4] (0x00462221), arr84 inline access (vStart <
// 0 clamps to count-1 at 0x00462230; >= count -> NULL slot -> paired fault
// at 0x00462247); copy 3 floats; simplify && n > 3 -> Polygon2D_Remove-
// ColinearVertices 0x004631b0 (1998 both sides, mine Together); n < 3 ->
// entry {0, NULL}; else malloc n*12, copy, then the inlined winding block
// (0x0046233c-0x00462419: x87 cross products, FSQRT, FCOM qword [0x0053c268],
// FCOMP [0x0053c270]) and the pair-swap reverse at 0x00462432-0x0046247b.
// Epilogue frees the scratch (0x004624cc), out[0] = polyCountM1+1, return 1.
// Entries + per-poly vertex buffers are heap: read + recorded (float bits),
// freed by the body; out->entries nulled after. st.buf fixtures everywhere
// else (nothing here frees arr8c/arr84/edges).
typedef int32_t (__attribute__((thiscall)) *BuildContours_t)(
    StMeshColliderBuilder *, StContourList *, int32_t, const int32_t *, int32_t, int32_t);
RE_SELFTEST(0x00462120, "MeshColliderBuilder_BuildContourPolygons", 48)
{
    st.ignore(0x0056f920, 0x400);
    StMeshColliderBuilder *b = (StMeshColliderBuilder *)st.buf(0, sizeof(StMeshColliderBuilder));
    st.fill(b, sizeof(StMeshColliderBuilder));
    StContourList *out = (StContourList *)st.buf(1, sizeof(StContourList));
    st.fill(out, sizeof(StContourList));
    out->entries = NULL;    // pinned: the body frees it - a garbage value on
    out->count = 0;         // the verts-malloc-fail arm would free junk

    const int kSlots = 8;
    CDynArray *a8c = (CDynArray *)st.buf(2, sizeof(CDynArray));
    st.fill(a8c, sizeof(CDynArray));
    StMeshSliceEdge *edges = (StMeshSliceEdge *)st.buf(3, kSlots * sizeof(StMeshSliceEdge));
    st.fill(edges, kSlots * sizeof(StMeshSliceEdge));
    StMeshSliceEdge **esl = (StMeshSliceEdge **)st.buf(4, kSlots * sizeof(void *));
    a8c->pData = esl; a8c->nCount = kSlots; a8c->nElemSize = 4; a8c->nCapacity = kSlots;
    // AT MOST one edge per case carries the out-of-range vStart (the
    // arr84-inline NULL-return arm, fault at 0x00462247) - bounded arms so
    // the paired-fault share stays a minority (the 25/48 WEAK of the first
    // arm design this session).
    int badEdge = (int)st.range(0, 47);
    for (int i = 0; i < kSlots; i++) {
        esl[i] = &edges[i];
        if (badEdge < 2 && i == badEdge)
            edges[i].vStart = (int32_t)st.range(6, 7);        // >= count -> fault
        else if (st.range(0, 11) == 0)
            edges[i].vStart = -(int32_t)st.range(1, 3);       // count-1 clamp arm
        else
            edges[i].vStart = (int32_t)st.range(0, 5);        // normal
    }

    CDynArray *a84 = (CDynArray *)st.buf(5, sizeof(CDynArray));
    st.fill(a84, sizeof(CDynArray));
    float *tri = (float *)st.buf(6, 6 * 3 * sizeof(float) + kSlots * sizeof(int32_t));
    for (int i = 0; i < 18; i++) tri[i] = st_terrain_float(st);
    int32_t *ci = (int32_t *)(tri + 18);
    for (int i = 0; i < kSlots; i++)
        ci[i] = st.range(0, 3) == 0 ? (int32_t)st.range(0, 7) : (int32_t)st.range(8, 20);
    float **tsl = (float **)st.buf(7, 6 * sizeof(void *));
    a84->pData = tsl; a84->nCount = 6; a84->nElemSize = 4; a84->nCapacity = 6;
    int badSlot = (int)st.range(0, 47);         // ONE NULL vertex slot in 2/48
    for (int i = 0; i < 6; i++)                 // cases (paired-fault arm)
        tsl[i] = (badSlot < 2 && i == badSlot) ? NULL : &tri[i * 3];

    b->arr8c = a8c; b->arr84 = a84;
    int32_t nVerts = (int32_t)st.range(0, 7);
    int32_t polyM1 = st.range(0, 6) == 0 ? -1 : (int32_t)st.range(0, 2);
    int32_t simp   = (int32_t)st.range(0, 1);

    int32_t r = st.call<BuildContours_t>(b, out, nVerts, ci, polyM1, simp);
    st.ret(r);
    st.ret(out->count);
    st.ret(out->entries != NULL);
    int32_t np = polyM1 + 1;    // bound NEVER from out->count: a paired-fault
    if (out->entries != NULL) { // arm leaves it at the random st.buf fill
        if (r == 1 && out->count == np)
            for (int32_t pi = 0; pi < np; pi++) {
                StContourEntry *en = &out->entries[pi];
                st.ret(en->n);
                if (en->verts) {
                    for (int32_t j = 0; j < en->n * 3 && en->n <= 16; j++) {
                        int32_t bits; float f = en->verts[j]; memcpy(&bits, &f, 4);
                        st.ret(bits);
                    }
                    crt_free((void *)en->verts);
                }
            }
        crt_free((void *)out->entries);
    }
    out->entries = NULL;
}

// RE_SELFTEST_SKIP(0x00491f80): MeshGeomExtractor_Ctor - the pEB arms ARE
// mockable (GetInfo slot +0x10 + Release slot +0x08 stubs, see the
// 0x00492a20 fixture), but the ctor calls C3DModelInstance_TransformVertices-
// World 0x004a2960 UNCONDITIONALLY at 0x0049203a: Ghidra decompile THIS
// session shows the guard `pModelInst != 0 && *(pModelInst+0x90) != 0` ->
// with +0x90 == 0 the callee no-ops, but the ctor's own matrix copy then
// dereferences it (0x0049203f MOV ESI,[ESI+0x90]; ADD ESI,0xE; REP MOVSD
// 0x00492050) -> that arm faults; with +0x90 != 0 the callee runs
// CModelInstance_RenderHierarchical against the uninitialised D3D device
// (accepted NOT TESTABLE, st_world.cpp:6530) -> it faults too -> the whole
// case set faults on both sides = BAD. The invalid-magic-with-nonzero-buffer
// arms additionally reach Stratosphere_FatalErrorBox 0x00425cb0 (0x00491f9e /
// 0x00491fc3, string 0x5588bc), whose CRT exit kills the self-test process
// (session-529 0x004dc750 lesson). This is the same blocker that made the
// 0x00461780 MeshColliderBuilder_Ctor skip above accepted.

// ============================================================================
// 140z-V5b (session 532): the SectorList vtable-family accessors and the small
// MeshSliceEdge dtors (M142l-3 batch B/C bodies, terrain.cpp:1550-1770, 3292-
// 3329; the struct layout is the one at terrain.cpp:1466, mirrored below). All
// fixtures are st.buf-only except the two heap arms (136d recipe:
// ST_T_MALLOC = crt_malloc thunk 0x005230f0, st.ignore on the SmartHeap
// control block, derived values only through st.ret).
// ============================================================================

struct StSectorList {
    void *vtable;      // +0x00
    int inlineKey[4];  // +0x04..+0x13
    int *keys;         // +0x14
    int count;         // +0x18
};
static_assert(sizeof(StSectorList) == 0x1c, "StSectorList size");
static_assert(offsetof(StSectorList, keys) == 0x14, "StSectorList::keys");
static_assert(offsetof(StSectorList, count) == 0x18, "StSectorList::count");

// StMeshSliceEdge is already defined above (chunk 4, line 271); reuse it.

#define ST_T_MALLOC ((void *(*)(uint32_t))(uintptr_t)0x005230f0)   // crt_malloc thunk (st_vfs.cpp:404)

// --- 0x00460b20 SectorListEmpty_GetSectorAt: MOV EAX,[ECX+4]; RET 4 (index unread)
typedef int32_t (__attribute__((thiscall)) *SlGetAt_t)(StSectorList *, int32_t);
RE_SELFTEST(0x00460b20, "SectorListEmpty_GetSectorAt", 200)
{
    StSectorList *self = (StSectorList *)st.buf(0, 0x40);
    st.fill(self, 0x40);
    st.ret(st.call<SlGetAt_t>(self, (int32_t)st.range(0, 7)));
}

// --- 0x00460b30 SectorListEmpty_ContainsKey: ([this+4] == key) ? 1 : 0
typedef int32_t (__attribute__((thiscall)) *SlHas_t)(StSectorList *, int32_t);
RE_SELFTEST(0x00460b30, "SectorListEmpty_ContainsKey", 200)
{
    StSectorList *self = (StSectorList *)st.buf(0, 0x1c);
    st.fill(self, sizeof(*self));
    int32_t key = (st.range(0, 2) == 0) ? self->inlineKey[0] : (int32_t)st.rand();
    st.ret(st.call<SlHas_t>(self, key));
}

// --- 0x00460b50 SectorListSmall/Empty_ScalarDeletingDtor (RET 4): vtable store
// 0x0053c1c0 then Mem_Free(self) iff flags bit0 (terrain.cpp:1572-1578).
typedef StSectorList *(__attribute__((thiscall)) *SlDtor_t)(StSectorList *, uint32_t);
RE_SELFTEST(0x00460b50, "SectorListSmall_ScalarDeletingDtor", 24)
{
    st.ignore(0x0056f920, 0x400);
    bool heapSelf = (st.range(0, 2) == 0);
    StSectorList *self;
    if (heapSelf) {
        self = (StSectorList *)ST_T_MALLOC(0x1c);
        st.ret(self != 0);
    } else {
        self = (StSectorList *)st.buf(0, 0x1c);
        st.fill(self, sizeof(*self));
    }
    uint32_t flags = heapSelf ? (1u + 2u * st.range(0, 1)) : (2u * st.range(0, 1));
    StSectorList *r = st.call<SlDtor_t>(self, flags);
    st.ret(r == self);                    // MOV EAX,self at 0x00460b6a
}

// --- 0x00460b70 SectorListSmall_SetSectorKeyAt: key = FK_PackPoint(x, z),
// inlineKey[index] = key, RET 0xc (terrain.cpp:1586-1592)
typedef int32_t (__attribute__((thiscall)) *SlSetKey_t)(StSectorList *, int32_t, float, float);
RE_SELFTEST(0x00460b70, "SectorListSmall_SetSectorKeyAt", 200)
{
    StSectorList *self = (StSectorList *)st.buf(0, 0x40);
    st.fill(self, 0x40);
    float x = st_terrain_float(st), z = st_terrain_float(st);
    st.ret(st.call<SlSetKey_t>(self, (int32_t)st.range(0, 7), x, z));
}

// --- 0x00460bd0 SectorListSmall_GetSectorCount: MOV EAX,4; RET
typedef int32_t (__attribute__((thiscall)) *SlCount_t)(StSectorList *);
RE_SELFTEST(0x00460bd0, "SectorListSmall_GetSectorCount", 10)
{
    StSectorList *self = (StSectorList *)st.buf(0, 0x1c);
    st.fill(self, sizeof(*self));
    st.ret(st.call<SlCount_t>(self));     // always 4 (0x00460bd0)
}

// --- 0x00460be0 SectorListSmall_GetSectorAt: inlineKey[index], RET 4
RE_SELFTEST(0x00460be0, "SectorListSmall_GetSectorAt", 200)
{
    StSectorList *self = (StSectorList *)st.buf(0, 0x40);
    st.fill(self, 0x40);
    int32_t idx = (int32_t)st.range(0, 10) - 1;   // self+0x00 .. self+0x28: inside the 0x40 buf
    st.ret(st.call<SlGetAt_t>(self, idx));
}

// --- 0x00460c00 SectorListSmall_ContainsKey: key vs the four inline slots
RE_SELFTEST(0x00460c00, "SectorListSmall_ContainsKey", 200)
{
    StSectorList *self = (StSectorList *)st.buf(0, 0x1c);
    st.fill(self, sizeof(*self));
    int32_t key = (st.range(0, 1) == 0)
        ? self->inlineKey[st.range(0, 3)] : (int32_t)st.rand();
    st.ret(st.call<SlHas_t>(self, key));
}

// --- 0x00460c30 SectorListDynamic_SetGridCellKeyAt (RET 0xc, FIXED this session:
// PackPoint([E+8], [E+0xc]) - both floats; see terrain.cpp:1627-1640)
typedef int32_t (__attribute__((thiscall)) *SlDynSetKey_t)(StSectorList *, int32_t, float, float);
RE_SELFTEST(0x00460c30, "SectorListDynamic_SetGridCellKeyAt", 200)
{
    StSectorList *self = (StSectorList *)st.buf(0, 0x1c);
    int *keys = (int *)st.buf(1, 0x40);
    st.fill(self, sizeof(*self));
    st.fill(keys, 0x40);
    self->keys = keys;
    float x = st_terrain_float(st), z = st_terrain_float(st);
    st.ret(st.call<SlDynSetKey_t>(self, (int32_t)st.range(0, 14), x, z));
}

// --- 0x00460c50 SectorListDynamic_SetSectorAt: keys[index] = value; RET 8
typedef void (__attribute__((thiscall)) *SlDynSet_t)(StSectorList *, int32_t, int32_t);
RE_SELFTEST(0x00460c50, "SectorListDynamic_SetSectorAt", 200)
{
    StSectorList *self = (StSectorList *)st.buf(0, 0x1c);
    int *keys = (int *)st.buf(1, 0x40);
    st.fill(self, sizeof(*self));
    st.fill(keys, 0x40);
    self->keys = keys;
    st.call<SlDynSet_t>(self, (int32_t)st.range(0, 14), (int32_t)st.rand());
}

// --- 0x00460c70 SectorListDynamic_GetSectorCount: MOV EAX,[ECX+0x18]; RET
RE_SELFTEST(0x00460c70, "SectorListDynamic_GetSectorCount", 10)
{
    StSectorList *self = (StSectorList *)st.buf(0, 0x1c);
    st.fill(self, sizeof(*self));
    st.ret(st.call<SlCount_t>(self));
}

// --- 0x00460c80 SectorListDynamic_GetSectorAt: keys[index]; RET 4
RE_SELFTEST(0x00460c80, "SectorListDynamic_GetSectorAt", 200)
{
    StSectorList *self = (StSectorList *)st.buf(0, 0x1c);
    int *keys = (int *)st.buf(1, 0x40);
    st.fill(self, sizeof(*self));
    st.fill(keys, 0x40);
    self->keys = keys;
    st.ret(st.call<SlGetAt_t>(self, (int32_t)st.range(0, 14)));
}

// --- 0x00460700 SectorListDynamic_ContainsKey: binary search keys[0..count-1]
// (signed JGE branch; count<0 -> 0 at once). terrain.cpp:1750-1769.
RE_SELFTEST(0x00460700, "SectorListDynamic_ContainsKey", 300)
{
    StSectorList *self = (StSectorList *)st.buf(0, 0x1c);
    int *keys = (int *)st.buf(1, 0x40);
    st.fill(self, sizeof(*self));
    st.fill(keys, 0x40);
    self->keys = keys;
    uint32_t n = st.range(0, 8);
    if (st.range(0, 4) == 0) n = st.range(0, 1) + 0xFFFFFFF0u;   // negative-count arm (JS at 0x00460709)
    self->count = (int32_t)n;
    int32_t key = (st.range(0, 2) == 0 && n <= 8) ? keys[st.range(0, 7)] : (int32_t)st.rand();
    st.ret(st.call<SlHas_t>(self, key));
}

// --- 0x00460360 SectorListSmall_PromoteMaxSector (RET 4): max of rec[1..4]
// (first wins ties), swap inlineKey[0] with inlineKey[best] when best != 0,
// Mem_Free(rec); rec == NULL -> kRecNullReturnEax = 0 (terrain.cpp:1704-1719).
typedef int32_t (__attribute__((thiscall)) *SlPromote_t)(StSectorList *, int32_t *);
RE_SELFTEST(0x00460360, "SectorListSmall_PromoteMaxSector", 40)
{
    st.ignore(0x0056f920, 0x400);
    StSectorList *self = (StSectorList *)st.buf(0, 0x1c);
    st.fill(self, sizeof(*self));
    // Neither return arm is comparable (asm THIS session, 0x00460360): the
    // original never writes EAX for the return - at 0x004603b8 it RETs whatever
    // CALL 0x00523220 (operator delete, 0x004603ae) left in EAX, and with
    // rec == NULL it retains the caller's EAX. The rebuild returns the named
    // kRecNullReturnEax / best by project rule (terrain.cpp:1700-1719); the
    // diagnostic run proved it: rec = 94,93,77,16 (strictly decreasing, best
    // must be 0) still returned 1 on the original side - the free's residue.
    // The SWAP (the observable effect) is compared through buffer 0.
    int32_t *rec = (int32_t *)ST_T_MALLOC(0x14);
    st.ret(rec != 0);
    rec[0] = (int32_t)st.rand();
    bool tie = (st.range(0, 2) == 0);
    for (int i = 1; i <= 4; i++)
        rec[i] = tie ? (int32_t)st.range(0, 1) : (int32_t)st.range(0, 100);
    st.call<SlPromote_t>(self, rec);            // return value is EAX residue: not recorded
}

// --- 0x004627e0 MeshSliceEdge_ScalarDeletingDtor (RET 4): store base vtable
// 0x0053c2b0, Mem_Free(self) iff flags bit0 (terrain.cpp:3296-3301).
typedef StMeshSliceEdge *(__attribute__((thiscall)) *MseDtor_t)(StMeshSliceEdge *, uint32_t);
RE_SELFTEST(0x004627e0, "MeshSliceEdge_ScalarDeletingDtor", 24)
{
    st.ignore(0x0056f920, 0x400);
    bool heapSelf = (st.range(0, 2) == 0);
    StMeshSliceEdge *self;
    if (heapSelf) {
        self = (StMeshSliceEdge *)ST_T_MALLOC(0x1c);
        st.ret(self != 0);
    } else {
        self = (StMeshSliceEdge *)st.buf(0, 0x1c);
        st.fill(self, sizeof(*self));
    }
    uint32_t flags = heapSelf ? (1u + 2u * st.range(0, 1)) : (2u * st.range(0, 1));
    StMeshSliceEdge *r = st.call<MseDtor_t>(self, flags);
    st.ret(r == self);
}

// --- 0x00462800 MeshSliceEdgeArray_ScalarDeletingDtor (RET 4): flags bit1 ->
// vtable store in EVERY element of the n-record array (count header at
// [self-4], skipped when n <= 0) then Mem_Free(block = self-4); else element-0
// store + Mem_Free(self) iff bit0 (terrain.cpp:3314-3327).
RE_SELFTEST(0x00462800, "MeshSliceEdgeArray_ScalarDeletingDtor", 40)
{
    st.ignore(0x0056f920, 0x400);
    if (st.range(0, 1) == 0) {
        // bit1 arm: whole block must be heap (Mem_Free(self-4)).
        uint32_t n = st.range(0, 3);
        if (st.range(0, 3) == 0) n = 0xFFFFFFF0u + st.range(0, 4);   // n <= 0 arm
        int32_t *block = (int32_t *)ST_T_MALLOC(4 + 0x1cu * 4);
        st.ret(block != 0);
        block[0] = (int32_t)n;
        StMeshSliceEdge *self = (StMeshSliceEdge *)((uint8_t *)block + 4);
        StMeshSliceEdge *r = st.call<MseDtor_t>(self, 2u + 1u * st.range(0, 1));
        st.ret(r == self);                       // bit1 path ignores bit0
    } else if (st.range(0, 1) == 0) {
        // else arm, st.buf self (bit1 CLEAR - Mem_Free(self-4) cannot run on
        // harness memory): element-0 vtable store compares, bit0 stays 0.
        StMeshSliceEdge *self = (StMeshSliceEdge *)st.buf(0, 0x1c);
        st.fill(self, sizeof(*self));
        StMeshSliceEdge *r = st.call<MseDtor_t>(self, 4u * st.range(0, 1));  // 0 or bit2 (ignored)
        st.ret(r == self);
    } else {
        // else arm, standalone heap self: Mem_Free(self) (block 0x00462844).
        StMeshSliceEdge *self = (StMeshSliceEdge *)ST_T_MALLOC(0x1c);
        st.ret(self != 0);
        StMeshSliceEdge *r = st.call<MseDtor_t>(self, 1u + 4u * st.range(0, 1));
        st.ret(r == self);
    }
}

// ===========================================================================
// 140z-V5b (session 542): 0x00461f10 LedgeBuilder_ExtractFilteredPoints_00461f10
// (thiscall(self, float minRecY, StContourList *outPair, uint32_t arg3),
// RET 0xc - mirror entities.cpp:2136; asm read THIS session from
// decomp/strat_all.asm 126485..126700: the head 00461f10..fbd, the slot calls
// 00461fb2/00461fcd/00461fe3, the tail 00462014..af and the inline
// element-walk helper 004620b2..bd).
// Chain (every callee is rebuilt with its own PASSing test, so the fixtures
// below are copies of those tests' pins):
//  1. ExtractTransformedVertices 0x00492a20 (test at :3090): +0x44 set -> 1
//     with no append; else a Mem_Alloc(nTri*12+4) vertex block stored to +0x78
//     and nTri element pointers appended to the CDynArray at +0x70.
//  2. Pre-filter 00461f37..98 over that +0x70 array: element = pointer to a
//     12-byte record; FLD rec[+4]; FCOMP [E+4] (00461f7a-8b, C0 gate -> skip
//     when < or NaN); the FIRST hit breaks at 00461f49 (TEST EDI,EDI) with
//     rec[0]/[4]/[8] carried into frame slots E-0xc/-8/-4; no hit -> RET 1.
//  3. DYNAMIC vtable slots +0x10/+0x14/+0x18 (real 0x00464f20/0x004653f0/
//     0x004656e0 - not hooked, no selftest, another lane's line). Mocked to
//     marker stubs here; conventions read off the call sites: 00461fb2 and
//     00461fe3 CALL [reg+0x10]/[reg+0x18] with NO pushes and no ADD ESP after
//     (plain RET), 00461fcd PUSH [E+4] + CALL [reg+0x14] with no ADD ESP
//     (RET 4). A zero return takes the RET 0xc arms at 00461fb9/00461fd4/
//     00461fea with outPair still {0,0}.
//  4. count = min(nCount[+0x84], nCount[+0x8c]) (00461ff4..38, tie -> +0x8c,
//     NULL array counts as 0); count == 0 -> RET 1 (00462038).
//  5. idx = crt_malloc(count*4), 0046204b..58. THE Q133 HEAP CLAIM IS FALSE:
//     the SmartHeap engine answers in this process (chunk-2 heap-dtor recipe
//     st_fortress.cpp:3053-3055 + every st_d3dapp heap arm), so this row does
//     not need a heap-init decision - it arms normally.
//  6. ChainSliceEdgesIntoLoops(self, idx, &scratch[0]) 0x00462f00 (its 300-case
//     test at :373): ALWAYS returns 1, so the free(idx)/RET-0 arm at
//     0046206e..80 is dead in the original. It writes the unmatched slot
//     indices into idx and their count into scratch[0] (= the polyCountM1 the
//     next call gets).
//     Bounds: n8c = 8 edges, n84 = 6 -> count = 6 (24-byte idx); edges[0].vEnd
//     == edges[1].vStart is pinned, and i = 1 is the FIRST chaining iteration
//     (nothing swapped yet), so i = 1 always matches -> at most 6 pushes into
//     the 6-int buffer. (All-chain-broken would push 7 - a 1998 heap overflow
//     we deliberately do not arm; noted here rather than in code.)
//  7. BuildContourPolygons 0x00462120(self, outPair, count, idx, scratch[0],
//     arg3), RET 0x14 at 00462096 (test at :3184, same tri/edge fixture;
//     vStart kept in 0..5 so the paired fault at 00462247 is NOT armed), then
//     free(idx) at 0046209e and RET result (EDI save/restore 0046209c/a6).
// x87: the pre-filter compare and Build's winding block (0046233c-00462419);
// every float is a pinned st.buf value, and the run is re-checked at
// -ControlWord 007f.
// ===========================================================================

struct StLedgeBuilder {          // one object: extractor + collider-builder fields
    void     *vtable;            // +0x00 (mocked: slots 4/5/6 -> marker stubs)
    uint8_t   matrix[0x40];      // +0x04..+0x43
    int32_t   extracted;         // +0x44
    uint32_t  insp[5];           // +0x48 {pEB, vtxData, count, cmd, cmdEnd}
    uint32_t  ext[5];            // +0x5c
    CDynArray *arr70;            // +0x70 m_pArray (the extractor appends here)
    int32_t   freeElems74;       // +0x74
    float    *pVerts78;          // +0x78 m_pVertexPositions
    CDynArray *arr7c;            // +0x7c
    int32_t   flag80;            // +0x80
    CDynArray *arr84;            // +0x84
    int32_t   flag88;            // +0x88
    CDynArray *arr8c;            // +0x8c
    int32_t   flag90;            // +0x90
    void     *obj94;             // +0x94
    uint32_t  mark98;            // +0x98 slot-4 stub marker (unused on this path)
    uint32_t  mark9c;            // +0x9c slot-5 stub marker
    uint32_t  markA0;            // +0xa0 slot-6 stub marker
};
static_assert(offsetof(StLedgeBuilder, arr70) == 0x70, "lb arr70");
static_assert(offsetof(StLedgeBuilder, pVerts78) == 0x78, "lb pVerts78");
static_assert(offsetof(StLedgeBuilder, arr84) == 0x84, "lb arr84");
static_assert(offsetof(StLedgeBuilder, arr8c) == 0x8c, "lb arr8c");
static_assert(offsetof(StLedgeBuilder, markA0) == 0xa0, "lb markA0");

// slot 4/5/6 stand-ins, RET bytes per the call sites above (0/4/0 - the
// st_mcb_slot0_stub precedent for the 1-float-arg form). g_stLbSlotRet is set
// per case by the body, so both sides see the same return value.
static uint32_t g_stLbSlotRet[3];
static uint32_t __attribute__((thiscall)) st_lb_slot4_stub(void *self)
{
    ((uint32_t *)self)[0x98 / 4] = 0x534c3400u | (g_stLbSlotRet[0] & 0xffu);
    return g_stLbSlotRet[0];
}
static uint32_t __attribute__((thiscall)) st_lb_slot5_stub(void *self, float thr)
{
    (void)thr;
    ((uint32_t *)self)[0x9c / 4] = 0x534c3500u | (g_stLbSlotRet[1] & 0xffu);
    return g_stLbSlotRet[1];
}
static uint32_t __attribute__((thiscall)) st_lb_slot6_stub(void *self)
{
    ((uint32_t *)self)[0xa0 / 4] = 0x534c3600u | (g_stLbSlotRet[2] & 0xffu);
    return g_stLbSlotRet[2];
}

typedef uint32_t (__attribute__((thiscall)) *LedgeEfp_t)(
    StLedgeBuilder *, float, StContourList *, uint32_t);
RE_SELFTEST(0x00461f10, "LedgeBuilder_ExtractFilteredPoints_00461f10", 200)
{
    st.ignore(0x0056f920, 0x400);
    // Deep arm (extractor walks, threshold hits, all three slot stubs non-zero,
    // both count arrays pinned, so crt_malloc + ChainSliceEdgesIntoLoops +
    // BuildContourPolygons + free(idx) all run) in 3 of 4 cases; the 4th draws
    // every gate randomly (early-return arms: RET-0 slot gates, RET-1 no-hit
    // and count-0 arms).
    const int s_lbDeep = (st.range(0, 3) != 0);
    StLedgeBuilder *b = (StLedgeBuilder *)st.buf(0, sizeof(StLedgeBuilder));
    st.fill(b, sizeof(StLedgeBuilder));
    b->pVerts78 = NULL;                 // early-return arms leave +0x78 alone:
                                        // fill junk there would make the
                                        // cleanup free garbage (spin lesson)
    uint32_t *mb = st_mc_blob(st, 1);
    uint32_t *pEB = mb + 0x00 / 4, *pVt = mb + 0x10 / 4;
    pVt[0x10 / 4] = (uint32_t)(uintptr_t)&st_mge_getinfo_stub;
    pVt[0x14 / 4] = (uint32_t)(uintptr_t)&st_mg_release_stub;

    uint32_t *lbVt = (uint32_t *)st.buf(2, 0x20);
    st.fill(lbVt, 0x20);
    for (int s = 0; s < 8; s++) lbVt[s] = (uint32_t)(uintptr_t)&st_quad_trap;
    lbVt[4] = (uint32_t)(uintptr_t)&st_lb_slot4_stub;
    lbVt[5] = (uint32_t)(uintptr_t)&st_lb_slot5_stub;
    lbVt[6] = (uint32_t)(uintptr_t)&st_lb_slot6_stub;
    b->vtable = lbVt;
    // One carved st.buf holds everything below +0x90 (the harness has eight
    // st.buf slots, 0..7): tri +0x000, arr84 header +0x048, its slots +0x060,
    // arr8c header +0x078, its slots +0x090, edges +0x0b0, seed records +0x190.
    uint8_t *blob = (uint8_t *)st.buf(6, 0x400);
    st.fill(blob, 0x400);
    float   *tri      = (float   *)(blob + 0x000);
    CDynArray *a84h   = (CDynArray *)(blob + 0x048);
    float  **tsl      = (float **)  (blob + 0x060);
    CDynArray *a8ch   = (CDynArray *)(blob + 0x078);
    StMeshSliceEdge **esl = (StMeshSliceEdge **)(blob + 0x090);
    StMeshSliceEdge *edges = (StMeshSliceEdge *)(blob + 0x0b0);
    float   *seedRecs = (float   *)(blob + 0x190);
    g_stLbSlotRet[0] = s_lbDeep ? 1u : (st.range(0, 7) == 0 ? 0u : (uint32_t)st.range(1, 3));
    g_stLbSlotRet[1] = s_lbDeep ? 1u : (st.range(0, 7) == 0 ? 0u : (uint32_t)st.range(1, 3));
    g_stLbSlotRet[2] = s_lbDeep ? 1u : (st.range(0, 7) == 0 ? 0u : (uint32_t)st.range(1, 3));

    // ---- 1. extractor fixture (copy of the 0x00492a20 test)
    b->extracted = s_lbDeep ? 0 : (st.range(0, 3) == 0 ? 1 : 0);  // 1 -> return 1, no append
    b->insp[0] = (uint32_t)(uintptr_t)pEB;
    b->insp[3] = b->insp[4] = 0;                    // empty command window
    float *recs = (float *)st.buf(3, 8 * 0x20);
    st.fill(recs, 8 * 0x20);
    uint32_t cbits = 0x3dcccccd;                    // record[0] round-trips
    for (int i = 0; i < 8; i++) {
        memcpy(&recs[i * 8 + 0], &cbits, 4);
        recs[i * 8 + 1] = st_terrain_float(st);
        recs[i * 8 + 2] = st_terrain_float(st);
    }
    b->insp[1] = (uint32_t)(uintptr_t)recs;
    int32_t nTri = (int32_t)(s_lbDeep ? st.range(1, 4) : st.range(0, 4)); // huge-malloc arm NOT armed
    b->insp[2] = (uint32_t)nTri;

    CDynArray *a70 = (s_lbDeep || st.range(0, 5) != 0)
                   ? (CDynArray *)st.buf(4, sizeof(CDynArray)) : NULL;
    b->arr70 = a70;
    int32_t seed = 0;                               // pre-seeded st.buf records
    if (a70) {
        st.fill(a70, sizeof(CDynArray));
        a70->nElemSize = 4;
        a70->nGrowBy = 2;
        a70->nCapacity = (int32_t)st.range(0, 1) == 0 ? 2 : 4;
        a70->bZeroInit = (int32_t)st.range(0, 1);
        seed = (int32_t)(s_lbDeep ? st.range(1, 2) : st.range(0, 2));
        a70->nCount = seed;
        a70->pData = ST_TRT_MALLOC((uint32_t)a70->nCapacity * 4u);
        st.ret(a70->pData != 0);
        for (int i = 0; i < 2; i++) {
            memcpy(&seedRecs[i * 3 + 0], &cbits, 4);
            seedRecs[i * 3 + 1] = st_terrain_float(st);
            seedRecs[i * 3 + 2] = st_terrain_float(st);
        }
        uint32_t *sl0 = (uint32_t *)a70->pData;
        for (int32_t i = 0; i < seed; i++)
            sl0[i] = (uint32_t)(uintptr_t)(seedRecs + i * 3);
    }

    // ---- 2. the threshold
    float minRecY = 0.0f;
    int thrArm = s_lbDeep ? 1 : (int)st.range(0, 3);
    if (thrArm == 0) minRecY = 1e30f;               // no record passes -> RET 1
    else if (thrArm == 1) minRecY = -1e30f;         // first element hits
    else if (thrArm == 2) minRecY = st_terrain_float(st);
    else { uint32_t nb = 0x7fc00000u; memcpy(&minRecY, &nb, 4); }  // NaN gate

    // ---- 4. the two count arrays (fixture of the 0x00462120 test, in the blob)
    const int kEdges = 8, kTri = 6;
    for (int i = 0; i < kTri * 3; i++) tri[i] = st_terrain_float(st);
    CDynArray *a84 = (s_lbDeep || st.range(0, 5) != 0) ? a84h : NULL;
    b->arr84 = a84;
    if (a84) {
        for (int i = 0; i < kTri; i++) tsl[i] = &tri[i * 3];
        a84->pData = tsl; a84->nCount = kTri;
        a84->nCapacity = kTri; a84->nElemSize = 4;
        a84->nGrowBy = 0; a84->bZeroInit = 0;
    }
    CDynArray *a8c = (s_lbDeep || st.range(0, 5) != 0) ? a8ch : NULL;
    b->arr8c = a8c;
    if (a8c) {
        for (int i = 0; i < kEdges; i++) {
            esl[i] = &edges[i];
            edges[i].vStart = (int32_t)st.range(0, kTri - 1);  // in range: the
            edges[i].vEnd   = (int32_t)st.range(0, kTri - 1);  // 00462247 fault stays off
        }
        edges[0].vEnd = edges[1].vStart;            // the idx-overflow bound above
        a8c->pData = esl; a8c->nCount = kEdges;     // fixed: keeps count = 6
        a8c->nCapacity = kEdges; a8c->nElemSize = 4;
        a8c->nGrowBy = 0; a8c->bZeroInit = 0;
    }

    uint32_t simp = (uint32_t)st.range(0, 1);
    StContourList *out = (StContourList *)st.buf(7, 0x10);
    st.fill(out, sizeof(StContourList));
    out->entries = NULL;                            // Build stores then the body
    out->count = 0;                                 // frees: no junk free

    uint32_t r = st.call<LedgeEfp_t>(b, minRecY, out, simp);
    st.ret(r);
    st.ret(out->count);
    st.ret(out->entries != NULL);
    if (out->entries != NULL) {                     // heap view: record + free
        for (int32_t pi = 0; pi < out->count && pi < 8; pi++) {
            StContourEntry *en = &out->entries[pi];
            st.ret(en->n);
            if (en->verts) {
                for (int32_t j = 0; j < en->n * 3 && en->n <= 16; j++) {
                    int32_t bits; float f = en->verts[j]; memcpy(&bits, &f, 4);
                    st.ret(bits);
                }
                crt_free((void *)en->verts);
            }
        }
        crt_free((void *)out->entries);
    }
    out->entries = NULL;

    // derived views of the extractor/append side-effects
    float *p = b->pVerts78;
    st.ret(p != NULL);
    if (a70) {
        st.ret(a70->nCount);
        if (a70->pData != 0) {
            uint32_t *sl = (uint32_t *)a70->pData;
            for (int32_t i = seed; i < a70->nCount; i++)
                st.ret(p != 0 &&
                       sl[i] == (uint32_t)(uintptr_t)((uint8_t *)p + 12u * (uint32_t)i));
            crt_free(a70->pData);
            a70->pData = NULL;
        }
    }
    if (p != NULL) crt_free((uint8_t *)p - 4);      // the Mem_Alloc block
    b->pVerts78 = NULL;
}
