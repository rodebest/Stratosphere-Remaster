// Differential self-tests for the heightfield code (src/game/heightfield.cpp). See src/core/selftest.h.
// T7 chunk 1 (session 217).
#include "../core/selftest.h"
#include "../game/heightfield.h"
#include "../data/globals.h"

typedef CHeightfieldGrid *(__attribute__((thiscall)) *BottomCtorDefault_t)(CHeightfieldGrid *);
// 0x004975c0 RET: heights(+0x40)/unk_54/unk_58/packed(+0x5c) = 0, vtbl = 0x0053ce58,
// type(+0x04) = 3, returns self in EAX.
RE_SELFTEST(0x004975c0, "HF_BottomCtorDefault", 100)
{
    CHeightfieldGrid *self = (CHeightfieldGrid *)st.buf(0, sizeof(CHeightfieldGrid));
    st.fill(self, sizeof(CHeightfieldGrid));
    st.ret(st.call<BottomCtorDefault_t>(self));
}

typedef void(__attribute__((thiscall)) *RayIterReset_t)(CHeightfieldRayIter *);
// 0x00497ef0 RET: curX = startX(+0x00), curZ = startZ(+0x04), step(+0x34) = 0,
// err(+0x28) = minor - major/2 of dx(+0x18)/dz(+0x1c), major = the LARGER (signed
// compare), /2 with CDQ;SUB;SAR (truncating toward zero). dx/dz are cell counts here
// (>= 0), so keep them non-negative; all other fields stay random.
RE_SELFTEST(0x00497ef0, "HF_RayIterReset", 500)
{
    CHeightfieldRayIter *self = (CHeightfieldRayIter *)st.buf(0, sizeof(CHeightfieldRayIter));
    st.fill(self, sizeof(CHeightfieldRayIter));
    self->dx = (int)st.range(0, 0x4000);
    self->dz = (int)st.range(0, 0x4000);
    st.call<RayIterReset_t>(self);
}

// ---- I90 chunk 2 (M078_reply): grid <-> world coordinate helpers ----
typedef ld(__attribute__((thiscall)) *GridXToWorld_t)(CHeightfieldGrid *, int);
// 0x0048e9e0: FILD gridX * cellSize(+0x28) + minX(+0x8) + offX(+0x20), RET 4 with
// the UNROUNDED 80-bit sum in ST0 - compare that raw value with st.ret_ld (the
// rebuilt side returns long double, so no rounding difference is possible; NaN
// bit patterns propagate identically through x87 FMUL/FADD on both sides).
RE_SELFTEST(0x0048e9e0, "CHeightfieldGrid_GridXToWorldX", 400)
{
    CHeightfieldGrid *g = (CHeightfieldGrid *)st.buf(0, sizeof(CHeightfieldGrid));
    st.fill(g, sizeof(CHeightfieldGrid));
    int32_t gx = (int32_t)st.rand();
    st.ret_ld(st.call<GridXToWorld_t>(g, gx));
}

typedef ld(__attribute__((thiscall)) *GridZToWorld_t)(CHeightfieldGrid *, int);
// 0x0048e9f0: same with cellSize(+0x28) * gridZ + minZ(+0x10) + offZ(+0x24).
RE_SELFTEST(0x0048e9f0, "CHeightfieldGrid_GridZToWorldZ", 400)
{
    CHeightfieldGrid *g = (CHeightfieldGrid *)st.buf(0, sizeof(CHeightfieldGrid));
    st.fill(g, sizeof(CHeightfieldGrid));
    int32_t gz = (int32_t)st.rand();
    st.ret_ld(st.call<GridZToWorld_t>(g, gz));
}

// 0x0048ea00 CHeightfieldGrid_GetGridPointWorldPos: the virtual slot 4 CALL is
// testable because the OBJECT is ours: vtbl := HF_VTBL_BASE (0x0053cdf8), whose
// +0x10 entry read_memory THIS session = 0x00495440 = the plain float-array
// GetHeight (MOV EAX,[ECX+0x38] width; IMUL [ESP+8] z; ADD [ESP+4] x;
// FLD [heights(EAX*4)], RET 8 - NO clamping). So width/depth/heights are set up
// with in-range indices and BOTH sides execute the same original 0x00495440
// (not hooked). out.y is the single float round of that 80-bit return; x/z use
// the per-function FADD orders documented in heightfield.cpp.
typedef void(__attribute__((thiscall)) *GetGridPointWorldPos_t)(CHeightfieldGrid *, int, int, Vec3f *);
RE_SELFTEST(0x0048ea00, "CHeightfieldGrid_GetGridPointWorldPos", 300)
{
    CHeightfieldGrid *g = (CHeightfieldGrid *)st.buf(0, sizeof(CHeightfieldGrid));
    st.fill(g, sizeof(CHeightfieldGrid));
    float *heights = (float *)st.buf(1, 0x40 * 0x40 * sizeof(float));
    st.fill(heights, 0x40 * 0x40 * sizeof(float));
    g->vtbl = (void *)HF_VTBL_BASE;   // base grid -> slot 4 = 0x00495440 (asm above)
    g->width = 0x40;
    g->depth = 0x40;
    g->heights = heights;
    int32_t gx = (int32_t)(st.rand() & 0x3f);
    int32_t gz = (int32_t)(st.rand() & 0x3f);
    Vec3f *o = (Vec3f *)st.buf(2, sizeof(Vec3f));
    st.fill(o, sizeof *o);
    st.call<GetGridPointWorldPos_t>(g, gx, gz, o);
}

// 0x00495770 (I92 chunk 3, P080f; definition in heightfield.cpp). vtbl :=
// HF_VTBL_BASE so slot +0x10 = the ORIGINAL 0x00495440 GetHeight (not hooked,
// runs identically on both sides). Bounds/off/invCellSize keep the computed cell
// inside the 0x40x0x40 array: gx = ceil(v + 1.75) with v in [-0.5, 20] for in-
// bounds pt. Random-bit heights may be NaN/Inf: h NaN -> FCOMP TEST AH,1 at
// 0049581c takes the return-1 path (kept by the x87_c0 model).
typedef int(__attribute__((thiscall)) *IsPointBelowSurface_t)(
    CHeightfieldGrid *, const Vec3f *, int32_t *, int32_t *);
RE_SELFTEST(0x00495770, "CHeightfieldGrid_IsPointBelowSurface", 300)
{
    CHeightfieldGrid *g = (CHeightfieldGrid *)st.buf(0, sizeof(CHeightfieldGrid));
    st.fill(g, sizeof(CHeightfieldGrid));
    float *heights = (float *)st.buf(1, 0x40 * 0x40 * sizeof(float));
    st.fill(heights, 0x40 * 0x40 * sizeof(float));
    g->vtbl = (void *)HF_VTBL_BASE;
    g->width = 0x40;
    g->depth = 0x40;
    g->heights = heights;
    g->minX = -100.0f; g->maxX = 100.0f;
    g->minZ = -100.0f; g->maxZ = 100.0f;
    g->offX = (float)(st.rand() % 6);
    g->offZ = (float)(st.rand() % 6);
    g->cellSize = 10.0f;
    g->invCellSize = 0.1f;
    Vec3f *pt = (Vec3f *)st.buf(2, sizeof(Vec3f));
    pt->x = (float)(int32_t)(st.rand() % 241) - 120.0f;   // often outside the bounds
    pt->y = (float)(int32_t)(st.rand() % 301) - 150.0f;
    pt->z = (float)(int32_t)(st.rand() % 241) - 120.0f;
    int32_t *outGx = (int32_t *)st.buf(3, sizeof(int32_t));
    int32_t *outGz = (int32_t *)st.buf(4, sizeof(int32_t));
    *outGx = -1;
    *outGz = -1;
    st.ret(st.call<IsPointBelowSurface_t>(g, pt, outGx, outGz));
    st.ret(*outGx);
    st.ret(*outGz);
}

// ---- M136ae (session 533): the nine blind heightfield functions --------------------------
// The isPacked/GetHeight/SetHeight slots run through the REAL HF vtables (.rdata
// constants, entries = 1998 code on both sides, same pattern as the
// IsPointBelowSurface test above) with self->heights pointing at an st.buf float
// array - no mocks needed there. Save/Load replace self->vtbl with the mock table
// below: the slot functions are each other's tests' subject, this pair tests only
// the dispatch + NEG/SBB/NEG return mapping (stream cells record the calls).
// Heap blocks use the 136d crt_malloc thunk 0x005230f0; heap-valued cells written
// into compared buffers are nulled after derived st.ret's; st.ignore covers the
// SmartHeap control block. g_nHeightfieldAllocBytes (0x?? in globals.h) changes by
// the same amount on both sides -> stays compared, a real check of the bookkeeping.
namespace {
void *hf_streamVt[12]; // mock CHeightfieldGrid vtable (slots +0x1c..+0x28)
int __attribute__((thiscall)) hf_Wh (CHeightfieldGrid *self, void *stream)
{ uint32_t *s = (uint32_t *)stream; s[2] = 0x5748; return (int)s[0]; }        // +0x1c
int __attribute__((thiscall)) hf_Rh (CHeightfieldGrid *self, void *stream)
{ uint32_t *s = (uint32_t *)stream; s[2] = 0x5248; return (int)s[0]; }        // +0x20
int __attribute__((thiscall)) hf_Wd (CHeightfieldGrid *self, void *stream)
{ uint32_t *s = (uint32_t *)stream; s[3] = 0x5744; return (int)s[1]; }        // +0x24
int __attribute__((thiscall)) hf_Rd (CHeightfieldGrid *self, void *stream)
{ uint32_t *s = (uint32_t *)stream; s[3] = 0x5244; return (int)s[1]; }        // +0x28
void hf_wireStreamVt(void)
{
    hf_streamVt[0x1c / 4] = (void *)&hf_Wh; hf_streamVt[0x20 / 4] = (void *)&hf_Rh;
    hf_streamVt[0x24 / 4] = (void *)&hf_Wd; hf_streamVt[0x28 / 4] = (void *)&hf_Rd;
}
void *hf_malloc(size_t n) { return ((void *(*)(size_t))(uintptr_t)0x005230f0u)(n); }
void hf_ctorArgs(CHeightfieldGrid *g, re_st_ctx &st, uint32_t arm)
{
    // bounded so width*depth stays small (no huge fixture mallocs)
    float mn = (float)(int32_t)(st.rand() % 200) - 100.0f;
    float span = (float)st.range(1, 400);
    g->minX = mn; g->maxX = mn + span;
    g->minZ = mn * 0.5f; g->maxZ = mn * 0.5f + (float)st.range(1, 400);
    g->cellSize = arm == 3 ? 0.0f : (float)st.range(1, 50); // 3: FDIV-0 inf arm (alike)
}
} // namespace

// ctors 0x00497330 / 0x004975e0 (thiscall, 5 dwords, RET 0x14): base ctor +
// vtable/packed/isPacked/type stores. heights is heap -> derived st.ret then null.
typedef CHeightfieldGrid *(__attribute__((thiscall)) *HF5_t)(
    CHeightfieldGrid *, float, float, float, float, float);
static void hf_ctor_body(re_st_ctx &st, int which)
{
    st.ignore(0x0056f920u, 0x400);
    CHeightfieldGrid *g = (CHeightfieldGrid *)st.buf(0, sizeof(CHeightfieldGrid));
    st.fill(g, sizeof(CHeightfieldGrid));
    uint32_t arm = st.range(0, 3);
    hf_ctorArgs(g, st, arm);
    // args are passed as dwords (raw float bits); cellSize 0 arm above uses the
    // STRUCT field only - pass consistent raw bits:
    float mnx = g->minX, mnz = g->minZ, mxx = g->maxX, mxz = g->maxZ, cs = g->cellSize;
    CHeightfieldGrid *r = which == 0
        ? st.call<HF5_t>(g, mnx, mnz, mxx, mxz, cs)   // 0x00497330 top
        : st.call<HF5_t>(g, mnx, mnz, mxx, mxz, cs);  // 0x004975e0 bottom
    st.ret(r == g);
    st.ret((uint32_t)(g->heights != 0));
    st.ret(g->width); st.ret(g->depth); st.ret(g->type);
    g->heights = 0;   // heap cell removed; vtbl/packed/isPacked cells compared raw
}
RE_SELFTEST(0x00497330, "HF_TopCtor", 150) { hf_ctor_body(st, 0); }
RE_SELFTEST(0x004975e0, "HF_BottomCtor", 150) { hf_ctor_body(st, 1); }

// base ctor 0x00495490 (thiscall(minX, minZ, maxX, maxZ, cellSize) RET 0x14): the
// A911c/A711c-replayed ceil chain: exactly TWO CRT_ceil calls, width/depth =
// ftol(ceil)+1, margins/offX/offZ/unk_44[4] from the 80-bit originals, heights =
// CRT_malloc(nCells<<2) (heap -> derived !=0 then nulled) and the
// g_nHeightfieldAllocBytes bookkeeping global stays compared (equal += on both
// sides). cellSize 0 (1/4 of cases): FDIV-0 -> inf chain, ftol via FIST qword
// INT_MIN on both engines (the rebuild uses x87_ftol, faithful).
typedef CHeightfieldGrid *(__attribute__((thiscall)) *HFBaseCtor_t)(
    CHeightfieldGrid *, float, float, float, float, float);
RE_SELFTEST(0x00495490, "CHeightfieldGrid_Ctor", 200)
{
    st.ignore(0x0056f920u, 0x400);
    CHeightfieldGrid *g = (CHeightfieldGrid *)st.buf(0, sizeof(CHeightfieldGrid));
    st.fill(g, sizeof(CHeightfieldGrid));
    uint32_t arm = st.range(0, 3);
    hf_ctorArgs(g, st, arm);
    CHeightfieldGrid *r = st.call<HFBaseCtor_t>(g, g->minX, g->minZ, g->maxX, g->maxZ, g->cellSize);
    st.ret(r == g);
    st.ret((uint32_t)(g->heights != 0));
    st.ret(g->width); st.ret(g->depth); st.ret(g->type);
    g->heights = 0;
}

// base scalar dtor 0x00495460 (flags RET 4): frees heights (+0x40 read BEFORE the
// vtbl store) and self iff flags&1. flags0 arm: st.buf self, heap heights (nulled
// after); flags1 arm: fully heap self built by the body (crt_malloc), no cells left.
typedef CHeightfieldGrid *(__attribute__((thiscall)) *HFDtor_t)(CHeightfieldGrid *, uint32_t);
RE_SELFTEST(0x00495460, "CHeightfieldGrid_scalar_deleting_dtor", 100)
{
    st.ignore(0x0056f920u, 0x400);
    int arm = (int)st.range(0, 2);          // 0: st.buf self flags0, 1: heap self flags1, 2: st.buf heights=NULL
    CHeightfieldGrid *g;
    if (arm == 1) {
        g = (CHeightfieldGrid *)hf_malloc(sizeof(CHeightfieldGrid));
        g->vtbl = (void *)HF_VTBL_BASE; g->type = 1;
        g->heights = (float *)hf_malloc(16 * sizeof(float));
        st.ret(st.call<HFDtor_t>(g, 1) == 0);   // heap self: pointer never compared
    } else {
        g = (CHeightfieldGrid *)st.buf(0, sizeof(CHeightfieldGrid));
        st.fill(g, sizeof(CHeightfieldGrid));
        g->heights = arm == 0 ? (float *)hf_malloc(16 * sizeof(float)) : 0;
        st.call<HFDtor_t>(g, 0);
        g->heights = 0;                        // vtbl reset to HF_VTBL_BASE is compared
    }
}

// top scalar dtor 0x004972e0 (flags RET 4): frees packed then heights (pointers NOT
// cleared), self iff flags&1, vtbl TOP then BASE stores observable. Same arm split.
RE_SELFTEST(0x004972e0, "HF_TopScalarDtor", 100)
{
    st.ignore(0x0056f920u, 0x400);
    int arm = (int)st.range(0, 2);
    CHeightfieldGrid *g;
    if (arm == 1) {
        g = (CHeightfieldGrid *)hf_malloc(sizeof(CHeightfieldGrid));
        g->vtbl = (void *)HF_VTBL_TOP;
        g->packed  = (uint8_t *)hf_malloc(32);
        g->heights = (float *)hf_malloc(32 * sizeof(float));
        st.ret(st.call<HFDtor_t>(g, 3) == 0);
    } else {
        g = (CHeightfieldGrid *)st.buf(0, sizeof(CHeightfieldGrid));
        st.fill(g, sizeof(CHeightfieldGrid));
        g->packed  = arm == 0 ? (uint8_t *)hf_malloc(32) : 0;
        g->heights = (float *)hf_malloc(8 * sizeof(float));
        st.call<HFDtor_t>(g, 0);
        g->packed = 0; g->heights = 0;         // vtbl TOP->BASE stores stay compared
    }
}

// 0x004971c0 OffsetNonZeroHeights(delta): unpacked path over self->heights (st.buf)
// with the C3-skip (==0 or NaN) and minY/maxY widening (C0 / !C0C3); packed path
// through the real GetHeight/SetHeight vtable slots (+0x10/+0x08, 1998 code both
// sides) over the same float array. width*depth <= 0x20.
typedef void (__attribute__((thiscall)) *HFOffset_t)(CHeightfieldGrid *, float);
RE_SELFTEST(0x004971c0, "HF_OffsetNonZeroHeights", 200)
{
    CHeightfieldGrid *g = (CHeightfieldGrid *)st.buf(0, sizeof(CHeightfieldGrid));
    float *heights = (float *)st.buf(1, 0x20 * sizeof(float));
    st.fill(g, sizeof(CHeightfieldGrid));
    st.fill(heights, 0x20 * sizeof(float));
    for (int i = 0; i < 8; i++) if (st.range(0, 2) == 0) heights[i * 2] = 0.0f; // zero skips
    g->vtbl = (void *)HF_VTBL_BASE;
    g->width = (int)st.range(1, 8); g->depth = (int)st.range(1, 4);
    g->heights = heights;
    g->minY = (float)(int32_t)(st.rand() % 41) - 20.0f;
    g->maxY = (float)(int32_t)(st.rand() % 41) - 20.0f;
    g->packScale = (float)st.range(1, 100) * 0.1f;
    g->isPacked = (int)st.range(0, 1);
    float delta = (float)(int32_t)(st.rand() % 101) - 50.0f;
    st.call<HFOffset_t>(g, delta);
}

// 0x00497620 HF_BottomContainsPoint(pt, outX, outZ) RET 0xc: bound gates then the
// cell stores then maxY gate then GetHeight <= y (real slot, heights st.buf).
typedef int (__attribute__((thiscall)) *HFContains_t)(CHeightfieldGrid *, const float *, int *, int *);
RE_SELFTEST(0x00497620, "HF_BottomContainsPoint", 300)
{
    CHeightfieldGrid *g = (CHeightfieldGrid *)st.buf(0, sizeof(CHeightfieldGrid));
    st.fill(g, sizeof(CHeightfieldGrid));
    float *heights = (float *)st.buf(1, 0x10 * 0x10 * sizeof(float));
    st.fill(heights, 0x10 * 0x10 * sizeof(float));
    g->vtbl = (void *)HF_VTBL_BASE;
    g->width = 0x10; g->depth = 0x10;
    g->heights = heights;
    g->minX = -80.0f; g->maxX = 80.0f; g->minZ = -80.0f; g->maxZ = 80.0f;
    g->offX = 0.25f; g->offZ = 0.25f;
    g->cellSize = 10.0f; g->invCellSize = 0.1f;
    g->maxY = (float)(int32_t)(st.rand() % 61) - 30.0f;
    g->isPacked = 0;
    float *pt = (float *)st.buf(2, 12);
    if (st.range(0, 4) == 0) {          // NaN y pass-through arm (alike flags)
        pt[0] = (float)((int32_t)st.range(0, 180) - 90);
        *(volatile uint32_t *)&pt[1] = 0x7fc00000u;   // quiet NaN bits
        pt[2] = (float)((int32_t)st.range(0, 180) - 90);
    } else {
        pt[0] = (float)(int32_t)(st.rand() % 201) - 100.0f;
        pt[1] = (float)(int32_t)(st.rand() % 121) - 60.0f;
        pt[2] = (float)(int32_t)(st.rand() % 201) - 100.0f;
    }
    int *outX = (int *)st.buf(3, 4);
    int *outZ = (int *)st.buf(4, 4);
    *outX = -1; *outZ = -1;
    st.ret(st.call<HFContains_t>(g, pt, outX, outZ));
    st.ret(*outX); st.ret(*outZ);
}

// 0x00495620 SaveToStream(stream): WriteHeader slot +0x1c ==0 -> 0; else
// WriteData != 0 -> 1 (NEG/SBB/NEG). Mock self->vtbl; stream st.buf drives returns
// and records the slot calls (s[2]/s[3] markers).
typedef int (__attribute__((thiscall)) *HFStream_t)(CHeightfieldGrid *, void *);
RE_SELFTEST(0x00495620, "CHeightfieldGrid_SaveToStream", 150)
{
    hf_wireStreamVt();
    CHeightfieldGrid *g = (CHeightfieldGrid *)st.buf(0, sizeof(CHeightfieldGrid));
    uint32_t *stream = (uint32_t *)st.buf(1, 0x20);
    st.fill(g, sizeof(CHeightfieldGrid));
    st.fill(stream, 0x20);
    g->vtbl = hf_streamVt;
    stream[0] = st.range(0, 1) ? 0 : st.range(1, 9);   // WriteHeader return
    stream[1] = st.range(0, 3);                        // WriteData return (0 -> 0 else 1)
    st.ret(st.call<HFStream_t>(g, stream));
}
RE_SELFTEST(0x00495650, "CHeightfieldGrid_LoadFromStream", 150)
{
    hf_wireStreamVt();
    CHeightfieldGrid *g = (CHeightfieldGrid *)st.buf(0, sizeof(CHeightfieldGrid));
    uint32_t *stream = (uint32_t *)st.buf(1, 0x20);
    st.fill(g, sizeof(CHeightfieldGrid));
    st.fill(stream, 0x20);
    g->vtbl = hf_streamVt;
    stream[0] = st.range(0, 1) ? 0 : st.range(1, 9);   // ReadHeader return
    stream[1] = st.range(0, 3);                        // ReadData return
    st.ret(st.call<HFStream_t>(g, stream));
}

// ---- M142l-3 (session 567): clip-table handlers (9x9 table 0x00558a50).
// ABI thiscall(box float[4] {minX,minZ,maxX,maxZ}, p1, p2, out1, out2) RET 0x10
// (RE_NOTES "Clip-handler ABI"). Pure arithmetic over st.buf data, so these
// gap-LAB bodies ARE armable (unlike the earlier 142l rows): random float bits
// include NaN/Inf and exercise the FCOMP/C0 gates; out1/out2 contents are
// compared after the call, and where the original never writes out2 both sides
// keep the same initial content.
typedef int32_t(__attribute__((thiscall)) *HFClipPair_t)(const float *, Vec3f *, Vec3f *, Vec3f *, Vec3f *);
// (st is only visible inside an RE_SELFTEST body, so the fixture is a macro.)
#define HF_CLIP_BODY()                                                        \
    do {                                                                      \
        float *box = (float *)st.buf(0, 16);   st.fill(box, 16);              \
        Vec3f *p1 = (Vec3f *)st.buf(1, 12);    st.fill(p1, 12);               \
        Vec3f *p2 = (Vec3f *)st.buf(2, 12);    st.fill(p2, 12);               \
        Vec3f *o1 = (Vec3f *)st.buf(3, 12);    st.fill(o1, 12);               \
        Vec3f *o2 = (Vec3f *)st.buf(4, 12);    st.fill(o2, 12);               \
        if (st.range(0, 1)) {                  /* half the cases plausible:  */\
            float mnX = (float)(-(int)st.range(1, 50));                       \
            float mxX = mnX + (float)st.range(1, 50);                         \
            float mnZ = (float)(-(int)st.range(1, 50));                       \
            float mxZ = mnZ + (float)st.range(1, 50);                         \
            box[0] = mnX; box[1] = mnZ; box[2] = mxX; box[3] = mxZ;           \
            p1->x = (float)((int)st.range(0, 120) - 60);                      \
            p1->y = (float)((int)st.range(0, 40) - 20);                       \
            p1->z = (float)((int)st.range(0, 120) - 60);                      \
            p2->x = (float)((int)st.range(0, 120) - 60);                      \
            p2->y = (float)((int)st.range(0, 40) - 20);                       \
            p2->z = (float)((int)st.range(0, 120) - 60);                      \
        }                                                                     \
        st.ret(st.call<HFClipPair_t>((const float *)box, p1, p2, o1, o2));    \
    } while (0)
RE_SELFTEST(0x004992b0, "HF_LineClip_44", 200) { HF_CLIP_BODY(); }
RE_SELFTEST(0x00499310, "HF_LineClip_45", 300) { HF_CLIP_BODY(); }
RE_SELFTEST(0x004993d0, "HF_LineClip_46", 300) { HF_CLIP_BODY(); }
RE_SELFTEST(0x00499500, "HF_LineClip_47", 300) { HF_CLIP_BODY(); }
RE_SELFTEST(0x00498440, "HF_LineClip_13", 300) { HF_CLIP_BODY(); }
RE_SELFTEST(0x00498520, "HF_LineClip_14", 300) { HF_CLIP_BODY(); }
RE_SELFTEST(0x004985a0, "HF_LineClip_15", 300) { HF_CLIP_BODY(); }
RE_SELFTEST(0x00498680, "HF_LineClip_16", 300) { HF_CLIP_BODY(); }
RE_SELFTEST(0x004987c0, "HF_LineClip_17", 300) { HF_CLIP_BODY(); }
RE_SELFTEST(0x00498870, "HF_LineClip_18", 300) { HF_CLIP_BODY(); }
RE_SELFTEST(0x004995c0, "HF_LineClip_48", 400) { HF_CLIP_BODY(); }
RE_SELFTEST(0x00497f40, "HF_LineClip_04", 300) { HF_CLIP_BODY(); }
RE_SELFTEST(0x00498020, "HF_LineClip_05", 300) { HF_CLIP_BODY(); }
RE_SELFTEST(0x00498160, "HF_LineClip_07", 300) { HF_CLIP_BODY(); }
RE_SELFTEST(0x004982a0, "HF_LineClip_08", 300) { HF_CLIP_BODY(); }
RE_SELFTEST(0x004989b0, "HF_LineClip_23", 300) { HF_CLIP_BODY(); }
RE_SELFTEST(0x00498af0, "HF_LineClip_24", 300) { HF_CLIP_BODY(); }
RE_SELFTEST(0x00498bd0, "HF_LineClip_26", 300) { HF_CLIP_BODY(); }
RE_SELFTEST(0x00498d70, "HF_LineClip_27", 300) { HF_CLIP_BODY(); }
RE_SELFTEST(0x00498eb0, "HF_LineClip_34", 300) { HF_CLIP_BODY(); }
RE_SELFTEST(0x00498f40, "HF_LineClip_35", 300) { HF_CLIP_BODY(); }
RE_SELFTEST(0x00498ff0, "HF_LineClip_37", 300) { HF_CLIP_BODY(); }
RE_SELFTEST(0x00499110, "HF_LineClip_38", 300) { HF_CLIP_BODY(); }
RE_SELFTEST(0x004996d0, "HF_LineClip_56", 300) { HF_CLIP_BODY(); }
RE_SELFTEST(0x00499810, "HF_LineClip_57", 300) { HF_CLIP_BODY(); }
