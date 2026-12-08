// Stratosphere rebuild - differential self-tests for Milestone I44 chunk P061a
// (src/game/explore_render.cpp). Prepared by AI Studio (P061a_prep.txt STEP 3).
// 0x004d1ba0 IS testable since chunk P061d made 0x004d1c20 ClipRayToFortressPolygon
// a rebuilt, self-tested callee (T17a session 236 added its composition test below).
#include "../core/selftest.h"
#include <string.h>
#include <stdint.h>
#include "../data/globals.h"

struct StTerrainSub {
    uint8_t unk_0000[0x154];
    int32_t idx_154;
};

struct StTerrainObj {
    void **vtbl;
    uint8_t unk_04[0x2c];
    StTerrainSub *sub_30;
    float test_h;
};

struct StTerrainCell {
    int32_t key;
    int32_t count;
    StTerrainObj **objs;
};

struct StTerrainGridHdr {
    StTerrainCell *cells;
    int32_t count;
};

static float __attribute__((thiscall)) FakeTerrainObj_GetHeight(StTerrainObj *self, float x, float z)
{
    return self->test_h + x * 0.0f + z * 0.0f;
}

typedef float (__attribute__((stdcall)) *Terrain_HeightAtXZ_t)(float, float);
RE_SELFTEST(0x004d2320, "Terrain_HeightAtXZ", 300)
{
    float x = (float)((int32_t)st.range(0, 2000) - 1000) * 0.25f;
    float z = (float)((int32_t)st.range(0, 2000) - 1000) * 0.25f;

    int32_t packed = ((int32_t (__attribute__((stdcall)) *)(float, float))0x004e0150)(x, z);

    StTerrainGridHdr *hdr = (StTerrainGridHdr *)st.buf(0, sizeof(StTerrainGridHdr));
    StTerrainCell *cells = (StTerrainCell *)st.buf(1, 8 * sizeof(StTerrainCell));
    StTerrainObj **obj_ptrs = (StTerrainObj **)st.buf(2, 4 * sizeof(StTerrainObj *));
    StTerrainObj *objs = (StTerrainObj *)st.buf(3, 4 * sizeof(StTerrainObj));
    StTerrainSub *subs = (StTerrainSub *)st.buf(4, 4 * sizeof(StTerrainSub));
    void **vtbl = (void **)st.buf(5, 8 * sizeof(void *));

    vtbl[5] = (void *)&FakeTerrainObj_GetHeight;

    int32_t ncells = (int32_t)st.range(0, 6);
    int32_t match_idx = (ncells > 0 && st.range(0, 3) != 0) ? (int32_t)st.range(0, (uint32_t)(ncells - 1)) : -1;

    for (int32_t i = 0; i < ncells; i++) {
        if (match_idx >= 0) {
            cells[i].key = packed + (i - match_idx) * 10;
        } else {
            int32_t k = packed + (i - 3) * 10 + 5;
            if (k == packed)
                k++;
            cells[i].key = k;
        }
        cells[i].count = 0;
        cells[i].objs = NULL;
    }

    int32_t nobjs = (int32_t)st.range(0, 4);
    for (int32_t i = 0; i < nobjs; i++) {
        objs[i].vtbl = vtbl;
        objs[i].test_h = (float)((int32_t)st.range(0, 400) - 100) * 0.5f;
        if (st.range(0, 1)) {
            subs[i].idx_154 = (int32_t)st.range(0, 3);
            RE_GLOBAL(int32_t, 0x0058b194 + subs[i].idx_154 * 28) = (int32_t)st.range(1, 3);
            objs[i].sub_30 = &subs[i];
        } else {
            objs[i].sub_30 = NULL;
        }
        obj_ptrs[i] = &objs[i];
    }

    if (match_idx >= 0) {
        cells[match_idx].count = nobjs;
        cells[match_idx].objs = st.range(0, 4) == 0 ? NULL : obj_ptrs;
    }

    hdr->cells = (st.range(0, 7) == 0) ? NULL : cells;
    hdr->count = (hdr->cells == NULL) ? 0 : ncells;
    g_TerrainGrid = (st.range(0, 7) == 0) ? (CDynArray *)NULL : (CDynArray *)hdr;

    st.ret(st.call<Terrain_HeightAtXZ_t>(x, z));
}

struct FakeD3DObj {
    void **vtbl;
    int32_t create_ret;
    void *created_mat;
};

static int32_t __stdcall FakeD3D_CreateMaterial(void *self, void **out_mat, void *unk)
{
    (void)unk;
    FakeD3DObj *d = (FakeD3DObj *)self;
    if (d->create_ret == 0)
        *out_mat = d->created_mat;
    return d->create_ret;
}

static int32_t __stdcall FakeMat_SetMaterial(void *self, void *mat_desc)
{
    uint8_t *dst = (uint8_t *)self + 16;
    memcpy(dst, mat_desc, 0x50);
    return 0;
}

static int32_t __stdcall FakeMat_GetHandle(void *self, void *dev, uint32_t *out_handle)
{
    (void)self;
    *out_handle = (uint32_t)(uintptr_t)dev ^ 0x13572468u;
    return 0;
}

typedef int32_t (__attribute__((stdcall)) *Shadow_EnsureSharedMaterial_t)(void *, void *);
RE_SELFTEST(0x004d2410, "Shadow_EnsureSharedMaterial", 100)
{
    FakeD3DObj *d3d = (FakeD3DObj *)st.buf(0, sizeof(FakeD3DObj));
    void **d3d_vtbl = (void **)st.buf(1, 8 * sizeof(void *));
    uint8_t *mat_obj = (uint8_t *)st.buf(2, 128);
    void **mat_vtbl = (void **)st.buf(3, 8 * sizeof(void *));

    d3d_vtbl[6] = (void *)&FakeD3D_CreateMaterial;
    mat_vtbl[4] = (void *)&FakeMat_SetMaterial;
    mat_vtbl[6] = (void *)&FakeMat_GetHandle;

    *(void ***)mat_obj = mat_vtbl;
    d3d->vtbl = d3d_vtbl;
    d3d->created_mat = mat_obj;
    d3d->create_ret = (st.range(0, 2) == 0) ? -1 : 0;

    if (st.range(0, 2) == 0)
        g_ShadowMaterial = mat_obj;
    else
        g_ShadowMaterial = NULL;

    void *dev = (void *)(uintptr_t)st.rand();
    st.ret(st.call<Shadow_EnsureSharedMaterial_t>(d3d, dev));
}

typedef void (__attribute__((thiscall)) *Mat4_RotateYCosSin_t)(float *, float, float);
RE_SELFTEST(0x004d2940, "Mat4_RotateYCosSin", 400)
{
    float *m = (float *)st.buf(0, 16 * sizeof(float));
    for (int i = 0; i < 16; i++)
        m[i] = (float)((int32_t)st.range(0, 200000) - 100000) / 64.0f;
    float cs = (float)((int32_t)st.range(0, 20000) - 10000) / 10000.0f;
    float sn = (float)((int32_t)st.range(0, 20000) - 10000) / 10000.0f;
    st.call<Mat4_RotateYCosSin_t>(m, cs, sn);
}

typedef long double (__attribute__((stdcall)) *Vec3_Length_t)(float, float, float);
RE_SELFTEST(0x004d2bd0, "Vec3_Length", 400)
{
    float x = (float)((int32_t)st.range(0, 200000) - 100000) / 64.0f;
    float y = (float)((int32_t)st.range(0, 200000) - 100000) / 64.0f;
    float z = (float)((int32_t)st.range(0, 200000) - 100000) / 64.0f;
    st.ret_ld(st.call<Vec3_Length_t>(x, y, z));
}

// ---- P061b / P061c tests (prepared by AI Studio, STEP 3) ----
// Inputs are k/64 with k a signed 17-bit integer, so every float x87 FMUL result is
// exact in 80-bit and the only rounding is the final FSTP (float store) of the
// original. Aliasing modes exercise the out==a / out==b paths of the Mat4_* helpers.
static void fill_floats(re_st_ctx &st, float *dst, size_t count)
{
    for (size_t i = 0; i < count; ++i) {
        int32_t r = (int32_t)st.range(0, 200000) - 100000;
        dst[i] = (float)r / 64.0f;
    }
}

typedef void (__attribute__((fastcall)) *Mat4_Mul_t)(const float *, const float *, float *);

// 0x004d2c00: fastcall(ECX=a, EDX=b, stack=out), RET 4.
RE_SELFTEST(0x004d2c00, "Mat4_MulAffineSafe", 400)
{
    float *a = (float *)st.buf(0, 16 * sizeof(float));
    float *b = (float *)st.buf(1, 16 * sizeof(float));
    float *out = (float *)st.buf(2, 16 * sizeof(float));
    fill_floats(st, a, 16);
    fill_floats(st, b, 16);
    fill_floats(st, out, 16);

    uint32_t mode = st.range(0, 3);
    const float *pa = a;
    const float *pb = b;
    float *pout = out;
    if (mode == 1) {
        pout = a;
    } else if (mode == 2) {
        pout = b;
    } else if (mode == 3) {
        pb = a;
        pout = a;
    }
    st.call<Mat4_Mul_t>(pa, pb, pout);
}

// 0x004d2e10: fastcall(ECX=a, EDX=b, stack=out), RET 4.
RE_SELFTEST(0x004d2e10, "Mat4_MulAffine", 400)
{
    float *a = (float *)st.buf(0, 16 * sizeof(float));
    float *b = (float *)st.buf(1, 16 * sizeof(float));
    float *out = (float *)st.buf(2, 16 * sizeof(float));
    fill_floats(st, a, 16);
    fill_floats(st, b, 16);
    fill_floats(st, out, 16);

    uint32_t mode = st.range(0, 5);
    const float *pa = a;
    const float *pb = b;
    float *pout = out;
    if (mode == 1) {
        pout = a;
    } else if (mode == 2) {
        pout = b;
    } else if (mode >= 3) {
        // Q19 (work log 11.68): `out` overlaps a (mode 3) or b (mode 4) by a few floats
        // but is not equal, so the original does NOT take the Safe path and the order of
        // its loads and stores shows in the result.
        float *big = (float *)st.buf(3, 32 * sizeof(float));
        fill_floats(st, big, 32);
        int32_t k = (int32_t)st.range(1, 15);
        if (mode == 3) { pa = big + k; pout = big; }
        else           { pb = big; pout = big + k; }
    }
    st.call<Mat4_Mul_t>(pa, pb, pout);
}

// 0x004d2fe0: fastcall(ECX=a, EDX=b, stack=out), RET 4.
RE_SELFTEST(0x004d2fe0, "Mat4_MulDiagScale", 400)
{
    float *a = (float *)st.buf(0, 16 * sizeof(float));
    float *b = (float *)st.buf(1, 16 * sizeof(float));
    float *out = (float *)st.buf(2, 16 * sizeof(float));
    fill_floats(st, a, 16);
    fill_floats(st, b, 16);
    fill_floats(st, out, 16);

    uint32_t mode = st.range(0, 3);
    const float *pa = a;
    const float *pb = b;
    float *pout = out;
    if (mode == 1) {
        pout = a;
    } else if (mode == 2) {
        pout = b;
    }
    st.call<Mat4_Mul_t>(pa, pb, pout);
}

typedef float *(__attribute__((fastcall)) *Euler_ToMatrixZXY_t)(const float *, const float *, float *);

// 0x004d3070: fastcall(pos, ang, out), RET 4. Angles stay in the range where the
// original FastMath_Cos table indexing is well-defined (|a| < ~6.25).
RE_SELFTEST(0x004d3070, "Euler_ToMatrixZXY", 400)
{
    float *pos = (float *)st.buf(0, 3 * sizeof(float));
    float *ang = (float *)st.buf(1, 3 * sizeof(float));
    float *out = (float *)st.buf(2, 16 * sizeof(float));
    fill_floats(st, pos, 3);
    for (int i = 0; i < 3; ++i) {
        int32_t r = (int32_t)st.range(0, 12800) - 6400;
        ang[i] = (float)r / 1024.0f;
    }
    fill_floats(st, out, 16);

    st.ret(st.call<Euler_ToMatrixZXY_t>(pos, ang, out));
}

typedef float *(__attribute__((fastcall)) *Euler_ToMatrixYXZ_t)(const float *, const float *, float *);

// 0x004d31e0: fastcall(pos, ang, out), RET 4. Some cases pass out == g_EulerXY
// (0x00566cb8) to exercise the Mat4_MulAffine alias fallback on both sides.
RE_SELFTEST(0x004d31e0, "Euler_ToMatrixYXZ", 300)
{
    float *pos = (float *)st.buf(0, 3 * sizeof(float));
    float *ang = (float *)st.buf(1, 3 * sizeof(float));
    float *out = (float *)st.buf(2, 16 * sizeof(float));
    st.fill(pos, 3 * sizeof(float));
    st.fill(out, 16 * sizeof(float));

    for (int i = 0; i < 3; ++i) {
        ang[i] = ((float)(int32_t)st.range(0, 200000) - 100000.0f) * 0.0001f;
    }

    if (st.range(0, 7) == 0) {
        float *alias_out = g_EulerXY; // g_EulerXY
        st.ret(st.call<Euler_ToMatrixYXZ_t>(pos, ang, alias_out));
    } else {
        st.ret(st.call<Euler_ToMatrixYXZ_t>(pos, ang, out));
    }
}

// ---- chunk P061d (M061_reply_s1) ----
// 0x004d1c20: stdcall(v_in, fort, v_out), RET 0xc. v_in is a float triple read at +0/+8
// (+4 is only copied through in the miss path). The vin == vout alias exercises the
// element-wise fallback copy the original 0x004d1ba0 caller relies on. Polygon ring sizes
// -2..9 hit the n<=0 guard, the wrap-to-0 edge and the re-read of poly_count at the bottom.
struct StFortressObj {
    void **vtbl;
    uint8_t pad_04[0x1fc - 0x04];
    float pos_x_1fc;
    float pos_z_200;
    uint8_t pad_204[8];
    float yaw_20c;
    uint8_t pad_210[0x1c18 - 0x210];
    float radius_1c18;
    uint8_t pad_1c1c[0x3d98 - 0x1c1c];
    int32_t poly_count_3d98;
    float *poly_verts_3d9c;
};

typedef int32_t (__attribute__((stdcall)) *ClipRayToFortressPolygon_t)(float *, StFortressObj *, float *);

RE_SELFTEST(0x004d1c20, "ClipRayToFortressPolygon", 400)
{
    float *vin = (float *)st.buf(0, 3 * sizeof(float));
    float *vout = (float *)st.buf(1, 3 * sizeof(float));
    StFortressObj *fort = (StFortressObj *)st.buf(2, sizeof(StFortressObj));
    float *verts = (float *)st.buf(3, 16 * 2 * sizeof(float));

    st.fill(vin, 3 * sizeof(float));
    st.fill(vout, 3 * sizeof(float));
    st.fill(fort, sizeof(StFortressObj)); // keeps padding deterministic for the compare

    // ~6/7 bounded, the rest raw bit patterns (NaN/Inf/denormals exercise the unordered
    // branches of the |z| vs |x| FCOMPP and of the epsilon sign tests).
    for (int k = 0; k < 3; ++k) {
        if (st.range(0, 7) != 0)
            vin[k] = (float)((int32_t)st.range(0, 20000) - 10000) / 16.0f;
    }

    int32_t n = (int32_t)st.range(0, 12) - 2;
    fort->poly_count_3d98 = n;
    fort->poly_verts_3d9c = verts;

    for (int i = 0; i < 16 * 2; ++i)
        verts[i] = (float)((int32_t)st.range(0, 10000) - 5000) / 16.0f;

    // 140v (mutation sweep): exact ties. (a) |z| == |x| (both signs) is the tie of the
    // 004d1c3f FCOMPP: the 1998 code then scores along z (C0 clear). (b) A vertex exactly on
    // the ray (vin/2, vin/4 on the 1/16 grid: exact) or at the origin, and a vertex repeated
    // (zero-length edge), so the D1/D2 cross products hit 0.0 exactly and the epsilon sign
    // tests and the 3x3 table take their middle row/column. Two neighbouring edges then also
    // tie on the score (strict > keeps the first).
    switch (st.range(0, 5)) {
    case 0: vin[2] = vin[0]; break;
    case 1: vin[2] = -vin[0]; break;
    case 2: {
        const int k = (int)st.range(0, 9);
        const float div = st.range(0, 1) ? 2.0f : 4.0f;
        verts[2 * k] = vin[0] / div;
        verts[2 * k + 1] = vin[2] / div;
        break;
    }
    case 3: {
        const int k = (int)st.range(0, 9);
        verts[2 * k] = 0.0f;
        verts[2 * k + 1] = 0.0f;
        verts[2 * k + 2] = verts[2 * k + 4];
        verts[2 * k + 3] = verts[2 * k + 5];
        break;
    }
    default: break;
    }

    if (st.range(0, 4) == 0)
        st.ret(st.call<ClipRayToFortressPolygon_t>(vin, fort, vin));
    else
        st.ret(st.call<ClipRayToFortressPolygon_t>(vin, fort, vout));
}

// ---- chunk P061h (M061_reply_s3) ----
// The four scaled Euler matrix builders (0x004d3350/0x004d34f0/0x004d36b0/0x004d3870).
// All write the g_Euler* scratch block (0x00566bb8..0x00566cf8) and read the identity
// at 0x00558e48; the scratch is fully overwritten per call, so both implementations
// see identical state. Angles stay finite, |a| < ~10 (same range as 0x004d31e0).
static float st_euler_ang(re_st_ctx &st)
{
    return ((float)(int32_t)st.range(0, 200000) - 100000.0f) * 0.0001f;
}

typedef float *(__attribute__((fastcall)) *Euler_UniformScale_t)(
    const float *, const float *, float, float *);
RE_SELFTEST(0x004d3350, "Euler_UniformScale", 300)
{
    float *pos = (float *)st.buf(0, 3 * sizeof(float));
    float *rot = (float *)st.buf(1, 3 * sizeof(float));
    float *out = (float *)st.buf(2, 16 * sizeof(float));
    fill_floats(st, pos, 3);
    for (int i = 0; i < 3; ++i) rot[i] = st_euler_ang(st);
    fill_floats(st, out, 16);
    float scale = st_euler_ang(st) * 8.0f;
    st.ret(st.call<Euler_UniformScale_t>(pos, rot, scale, out));
}

typedef float *(__attribute__((fastcall)) *Euler_PivotScaleZXY_t)(
    const float *, const float *, const float *, const float *, float *);
RE_SELFTEST(0x004d34f0, "Euler_PivotScaleZXY", 300)
{
    float *pivot = (float *)st.buf(0, 3 * sizeof(float));
    float *offset = (float *)st.buf(1, 3 * sizeof(float));
    float *ang = (float *)st.buf(2, 3 * sizeof(float));
    float *scale = (float *)st.buf(3, 3 * sizeof(float));
    float *out = (float *)st.buf(4, 16 * sizeof(float));
    fill_floats(st, pivot, 3);
    fill_floats(st, offset, 3);
    for (int i = 0; i < 3; ++i) ang[i] = st_euler_ang(st);
    fill_floats(st, scale, 3);
    fill_floats(st, out, 16);
    st.ret(st.call<Euler_PivotScaleZXY_t>(pivot, offset, ang, scale, out));
}

typedef float *(__attribute__((fastcall)) *Euler_PivotScaleYXZ_t)(
    const float *, const float *, const float *, const float *, float *);
RE_SELFTEST(0x004d36b0, "Euler_PivotScaleYXZ", 300)
{
    float *pivot = (float *)st.buf(0, 3 * sizeof(float));
    float *offset = (float *)st.buf(1, 3 * sizeof(float));
    float *ang = (float *)st.buf(2, 3 * sizeof(float));
    float *scale = (float *)st.buf(3, 3 * sizeof(float));
    float *out = (float *)st.buf(4, 16 * sizeof(float));
    fill_floats(st, pivot, 3);
    fill_floats(st, offset, 3);
    for (int i = 0; i < 3; ++i) ang[i] = st_euler_ang(st);
    fill_floats(st, scale, 3);
    fill_floats(st, out, 16);
    st.ret(st.call<Euler_PivotScaleYXZ_t>(pivot, offset, ang, scale, out));
}

typedef float *(__attribute__((fastcall)) *Euler_NonUniformScaleZXY_t)(
    const float *, const float *, const float *, float *);
RE_SELFTEST(0x004d3870, "Euler_NonUniformScaleZXY", 300)
{
    float *pos = (float *)st.buf(0, 3 * sizeof(float));
    float *rot = (float *)st.buf(1, 3 * sizeof(float));
    float *scale = (float *)st.buf(2, 3 * sizeof(float));
    float *out = (float *)st.buf(3, 16 * sizeof(float));
    fill_floats(st, pos, 3);
    for (int i = 0; i < 3; ++i) rot[i] = st_euler_ang(st);
    fill_floats(st, scale, 3);
    fill_floats(st, out, 16);
    st.ret(st.call<Euler_NonUniformScaleZXY_t>(pos, rot, scale, out));
}

// ---- chunk P061i (M061_reply_s4) ----
typedef float *(__attribute__((fastcall)) *Euler_TranslatedScaleZXY_t)(
    const float *, const float *, const float *, float *);
RE_SELFTEST(0x004d3a10, "Euler_TranslatedScaleZXY", 300)
{
    float *pos = (float *)st.buf(0, 3 * sizeof(float));
    float *rot = (float *)st.buf(1, 3 * sizeof(float));
    float *scale = (float *)st.buf(2, 3 * sizeof(float));
    float *out = (float *)st.buf(3, 16 * sizeof(float));
    fill_floats(st, pos, 3);
    for (int i = 0; i < 3; ++i) rot[i] = st_euler_ang(st);
    fill_floats(st, scale, 3);
    fill_floats(st, out, 16);
    st.ret(st.call<Euler_TranslatedScaleZXY_t>(pos, rot, scale, out));
}

// 0x004d3bb0: thiscall(out; angle, ax, ay, az), RET 0x10. Axis kept in +-20 (the
// original normalises it; huge values would make both sides emit qNaN payloads that
// need not match bitwise). 1/8 of the cases keep the axis (0,0,0) to hit the
// len > 0.0f guard, 1/16 pass out == NULL to hit the guard after the trig.
typedef float *(__attribute__((thiscall)) *Mat4_FromAxisAngle_t)(
    float *, float, float, float, float);
RE_SELFTEST(0x004d3bb0, "Mat4_FromAxisAngle", 300)
{
    float *out = (float *)st.buf(0, 16 * sizeof(float));
    fill_floats(st, out, 16);

    float angle = st_euler_ang(st);
    float ax = 0.0f, ay = 0.0f, az = 0.0f;
    if (st.range(0, 7) != 0) {
        ax = (float)((int32_t)st.range(0, 2000) - 1000) * 0.01f;
        ay = (float)((int32_t)st.range(0, 2000) - 1000) * 0.01f;
        az = (float)((int32_t)st.range(0, 2000) - 1000) * 0.01f;
    }

    float *argOut = (st.range(0, 15) == 0) ? NULL : out;
    st.ret(st.call<Mat4_FromAxisAngle_t>(argOut, angle, ax, ay, az));
}

// ---- chunk P062a (I45 / M062): material/texture lookup + CLODThresholdTable ----
// NOT TESTABLE: 0x004d4480 Stream_ReadNullTerminatedString (Mem_Alloc 0x00523420
// needs the game CRT heap) and 0x004d48f0 CModelAsset_SetAllExecuteBuffersVertexAlpha
// (live D3D execute buffers + FatalErrorBox); both asm-checked in src/game/explore_render.cpp.

struct StMaterialAsset {
    const char *name;
    uint8_t unk_04[0x0c];
    StMaterialAsset *next;
};

struct StTextureAsset {
    const char *name;
    uint8_t unk_04[0x08];
    StTextureAsset *next;
};

struct StLODThresholdTable {
    int32_t quality_preset;
    float thr_dist_sq[4][3];
    float preset_dist[3][4][3];
    int32_t lod_count;
    float dist_mult;
    float unk_cc;
    float max_preset_dist;
    float unk_d4;
    int32_t cat3_lod_count;
};

typedef StMaterialAsset *(__attribute__((fastcall)) *CMaterialAsset_FindByName_t)(const char *, StMaterialAsset *);
RE_SELFTEST(0x004d43c0, "CMaterialAsset_FindByName", 300)
{
    StMaterialAsset *nodes = (StMaterialAsset *)st.buf(0, 6 * sizeof(StMaterialAsset));
    st.fill(nodes, 6 * sizeof(StMaterialAsset));
    char *names = (char *)st.buf(1, 6 * 32);
    st.fill(names, 6 * 32);
    char *target = (char *)st.buf(2, 32);
    st.fill(target, 32);
    target[st.range(0, 28)] = 0;

    int32_t count = (int32_t)st.range(0, 6);
    for (int32_t i = 0; i < count; i++) {
        char *nm = names + i * 32;
        nm[st.range(0, 28)] = 0;
        nodes[i].name = nm;
        nodes[i].next = (i + 1 < count) ? &nodes[i + 1] : NULL;
    }

    if (count > 0 && st.range(0, 1)) {
        int32_t match = (int32_t)st.range(0, (uint32_t)(count - 1));
        memcpy(names + match * 32, target, 32);
    }

    StMaterialAsset *head = (count > 0) ? &nodes[0] : NULL;
    st.ret(st.call<CMaterialAsset_FindByName_t>(target, head));
}

typedef StTextureAsset *(__attribute__((fastcall)) *CTextureAsset_FindByName_t)(const char *, StTextureAsset *);
RE_SELFTEST(0x004d4420, "CTextureAsset_FindByName", 300)
{
    StTextureAsset *nodes = (StTextureAsset *)st.buf(0, 6 * sizeof(StTextureAsset));
    st.fill(nodes, 6 * sizeof(StTextureAsset));
    char *names = (char *)st.buf(1, 6 * 32);
    st.fill(names, 6 * 32);
    char *target = (char *)st.buf(2, 32);
    st.fill(target, 32);
    target[st.range(0, 28)] = 0;

    int32_t count = (int32_t)st.range(0, 6);
    for (int32_t i = 0; i < count; i++) {
        char *nm = names + i * 32;
        nm[st.range(0, 28)] = 0;
        nodes[i].name = nm;
        nodes[i].next = (i + 1 < count) ? &nodes[i + 1] : NULL;
    }

    if (count > 0 && st.range(0, 1)) {
        int32_t match = (int32_t)st.range(0, (uint32_t)(count - 1));
        memcpy(names + match * 32, target, 32);
    }

    StTextureAsset *head = (count > 0) ? &nodes[0] : NULL;
    st.ret(st.call<CTextureAsset_FindByName_t>(target, head));
}

typedef StLODThresholdTable *(__attribute__((thiscall)) *CLODThresholdTable_Ctor_t)(StLODThresholdTable *);
RE_SELFTEST(0x004d46c0, "CLODThresholdTable_Ctor", 200)
{
    StLODThresholdTable *self = (StLODThresholdTable *)st.buf(0, sizeof(StLODThresholdTable));
    st.fill(self, sizeof(StLODThresholdTable));
    st.ret(st.call<CLODThresholdTable_Ctor_t>(self));
}

typedef int (__attribute__((thiscall)) *CLODThresholdTable_InitThresholds_t)(StLODThresholdTable *, const float *, float, float);
RE_SELFTEST(0x004d4720, "CLODThresholdTable_InitThresholds", 300)
{
    StLODThresholdTable *self = (StLODThresholdTable *)st.buf(0, sizeof(StLODThresholdTable));
    st.fill(self, sizeof(StLODThresholdTable));
    self->quality_preset = (int32_t)st.range(0, 2);

    float *high = (float *)st.buf(1, 12 * sizeof(float));
    for (int i = 0; i < 12; i++) {
        high[i] = (float)((int32_t)st.range(0, 5000) - 500) * 0.5f;
    }
    float mul_low = (float)st.range(1, 400) * 0.01f;
    float mul_medium = (float)st.range(1, 400) * 0.01f;

    st.ret(st.call<CLODThresholdTable_InitThresholds_t>(self, high, mul_low, mul_medium));
}

typedef int (__attribute__((thiscall)) *CLODThresholdTable_SetQualityPreset_t)(StLODThresholdTable *, int);
RE_SELFTEST(0x004d47d0, "CLODThresholdTable_SetQualityPreset", 300)
{
    StLODThresholdTable *self = (StLODThresholdTable *)st.buf(0, sizeof(StLODThresholdTable));
    st.fill(self, sizeof(StLODThresholdTable));
    for (int p = 0; p < 3; p++) {
        for (int c = 0; c < 4; c++) {
            for (int k = 0; k < 3; k++) {
                self->preset_dist[p][c][k] = (float)st.range(0, 4000) * 0.25f;
            }
        }
    }
    int preset = (int)st.range(0, 2);
    st.ret(st.call<CLODThresholdTable_SetQualityPreset_t>(self, preset));
}

typedef int (__attribute__((thiscall)) *CLODThresholdTable_SelectLODForDistanceSq_t)(StLODThresholdTable *, int, float);
RE_SELFTEST(0x004d47f0, "CLODThresholdTable_SelectLODForDistanceSq", 500)
{
    StLODThresholdTable *self = (StLODThresholdTable *)st.buf(0, sizeof(StLODThresholdTable));
    st.fill(self, sizeof(StLODThresholdTable));
    for (int c = 0; c < 4; c++) {
        float t0 = (float)st.range(0, 1000) * 0.5f;
        float t1 = t0 + (float)st.range(0, 1000) * 0.5f;
        float t2 = t1 + (float)st.range(0, 1000) * 0.5f;
        self->thr_dist_sq[c][0] = t0;
        self->thr_dist_sq[c][1] = t1;
        self->thr_dist_sq[c][2] = t2;
    }
    self->lod_count = (int32_t)st.range(0, 5) - 1;
    self->cat3_lod_count = st.range(0, 1) ? -1 : ((int32_t)st.range(0, 5) - 1);

    int cat = (int)st.range(0, 3);
    float dist_sq = (float)((int32_t)st.range(0, 4000) - 200) * 0.5f;
    st.ret(st.call<CLODThresholdTable_SelectLODForDistanceSq_t>(self, cat, dist_sq));
}

typedef void (__attribute__((thiscall)) *CLODThresholdTable_RecalculateSquaredThresholds_t)(StLODThresholdTable *, float);
RE_SELFTEST(0x004d4860, "CLODThresholdTable_RecalculateSquaredThresholds", 300)
{
    StLODThresholdTable *self = (StLODThresholdTable *)st.buf(0, sizeof(StLODThresholdTable));
    st.fill(self, sizeof(StLODThresholdTable));
    self->quality_preset = (int32_t)st.range(0, 2);
    for (int p = 0; p < 3; p++) {
        for (int c = 0; c < 4; c++) {
            for (int k = 0; k < 3; k++) {
                self->preset_dist[p][c][k] = (float)((int32_t)st.range(0, 5000) - 500) * 0.25f;
            }
        }
    }
    float mult = (float)st.range(0, 400) * 0.0125f;
    st.call<CLODThresholdTable_RecalculateSquaredThresholds_t>(self, mult);
}

// ---- chunk P062b (I45 2/2, session 230): fog table manager + exec alpha ----
// D3DEXECUTEBUFFERDESC layout pinned by d3dcaps.h:392-398 / scenevis.h:317-324:
// dwSize +0x00, dwFlags +0x04, dwCaps +0x08, dwBufferSize +0x0C, lpData +0x10.

struct StFakeExecBuf {
    void **vtbl;
    HRESULT get_exec_hr;
    HRESULT lock_hr;
    uint32_t vertex_offset;
    int32_t vertex_count;
    void *lpData;
    int32_t unlock_calls;
};

static HRESULT __stdcall FakeExecBuf_GetExecuteData(void *self, uint32_t *d)
{
    StFakeExecBuf *fb = (StFakeExecBuf *)self;
    d[1] = fb->vertex_offset;
    d[2] = (uint32_t)fb->vertex_count;
    return fb->get_exec_hr;
}

static HRESULT __stdcall FakeExecBuf_Lock(void *self, void *desc)
{
    StFakeExecBuf *fb = (StFakeExecBuf *)self;
    *(void **)((uint8_t *)desc + 0x10) = fb->lpData; // D3DEXECUTEBUFFERDESC::lpData
    return fb->lock_hr;
}

static HRESULT __stdcall FakeExecBuf_Unlock(void *self)
{
    StFakeExecBuf *fb = (StFakeExecBuf *)self;
    fb->unlock_calls++;
    return 0;
}

typedef int (__attribute__((thiscall)) *ExecBuffer_SetAllVertexAlpha_t)(void *, float);
RE_SELFTEST(0x004d4970, "ExecBuffer_SetAllVertexAlpha", 300)
{
    StFakeExecBuf *fb = (StFakeExecBuf *)st.buf(0, sizeof(StFakeExecBuf));
    void **vtbl = (void **)st.buf(1, 8 * sizeof(void *));
    uint8_t *vdata = (uint8_t *)st.buf(2, 0x200);
    st.fill(vdata, 0x200);

    vtbl[4] = (void *)&FakeExecBuf_Lock;
    vtbl[5] = (void *)&FakeExecBuf_Unlock;
    vtbl[7] = (void *)&FakeExecBuf_GetExecuteData;

    fb->vtbl = vtbl;
    fb->get_exec_hr = (st.range(0, 7) == 0) ? -1 : 0;
    fb->lock_hr = (st.range(0, 7) == 0) ? -1 : 0;
    fb->vertex_offset = st.range(0, 3) * 0x20;
    fb->vertex_count = (int32_t)st.range(0, 10) - 2;
    fb->lpData = (st.range(0, 7) == 0) ? (void *)(-(intptr_t)fb->vertex_offset) : (void *)vdata;
    fb->unlock_calls = 0;

    float alpha = (float)((int32_t)st.range(0, 600) - 100) / 400.0f;
    void *arg = (st.range(0, 9) == 0) ? NULL : (void *)fb;
    st.ret(st.call<ExecBuffer_SetAllVertexAlpha_t>(arg, alpha));
    // the locked vertex data is part of the compared buffers (slot 2)
}

// matches the CFogTableManager copy in explore_render.cpp (== game/sky.h)
struct StFogTableManager {
    int32_t fogMode;
    int32_t init_caps_p3_zero;
    int32_t unk_08;
    int32_t hw_fog_param4;
    int32_t hw_table_fog;
    int32_t isHardwareFog;
    int32_t hw_vertex_fog;
    int32_t table_fog_ok;
    int32_t vertex_fog_flag;
    float fogEnd;
    float fogStart;
    float start_sq;
    float range_term;
    void *execBufEnable;
    void *execBufDisable;
    uint32_t unk_3c;
    uint32_t table[96];
};

typedef void (__attribute__((thiscall)) *CFogTableManager_SetFogParametersIfChanged_t)(StFogTableManager *, int, float, float);
RE_SELFTEST(0x004d4e30, "CFogTableManager_SetFogParametersIfChanged", 300)
{
    StFogTableManager *mgr = (StFogTableManager *)st.buf(0, sizeof(StFogTableManager));
    st.fill(mgr, sizeof(StFogTableManager));
    mgr->fogMode = (int32_t)st.range(0, 3);
    mgr->hw_table_fog = (int32_t)st.range(0, 1);
    mgr->hw_vertex_fog = (int32_t)st.range(0, 1);
    mgr->vertex_fog_flag = (int32_t)st.range(0, 1);
    mgr->fogStart = (float)st.range(50, 800);
    mgr->fogEnd = mgr->fogStart + (float)st.range(50, 800);

    int mode = (st.range(0, 1) == 0) ? mgr->fogMode : (int)st.range(0, 3);
    float start = (st.range(0, 1) == 0) ? mgr->fogStart : (float)((int32_t)st.range(0, 1000) - 100);
    float end = (st.range(0, 1) == 0) ? mgr->fogEnd : (start + (float)st.range(50, 1000));
    if (st.range(0, 7) == 0) {
        end = -10.0f;
    }
    if (st.range(0, 7) == 0) {
        // NaN start: FCOMP sets C3 (unordered) -> the start test "passes" on both sides
        uint32_t nan_bits = 0x7fc00000u;
        memcpy(&start, &nan_bits, 4);
    }

    st.call<CFogTableManager_SetFogParametersIfChanged_t>(mgr, mode, start, end);
}

typedef void (__attribute__((thiscall)) *CFogTableManager_RebuildFogTable_t)(StFogTableManager *, int, float, float);
RE_SELFTEST(0x004d4e70, "CFogTableManager_RebuildFogTable", 300)
{
    StFogTableManager *mgr = (StFogTableManager *)st.buf(0, sizeof(StFogTableManager));
    st.fill(mgr, sizeof(StFogTableManager));
    mgr->hw_table_fog = (int32_t)st.range(0, 1);
    mgr->hw_vertex_fog = (int32_t)st.range(0, 1);
    mgr->vertex_fog_flag = (int32_t)st.range(0, 1);
    mgr->hw_fog_param4 = (int32_t)st.range(0, 2);

    int mode = (int)st.range(0, 3);
    float start = (st.range(0, 3) == 0) ? (float)((int32_t)st.range(0, 100) - 150) : (float)st.range(10, 600);
    float end = (st.range(0, 3) == 0) ? (float)((int32_t)st.range(0, 100) - 150) : (start + (float)st.range(50, 900));

    st.call<CFogTableManager_RebuildFogTable_t>(mgr, mode, start, end);
}

struct StFakeD3DDevice {
    void **vtbl;
    HRESULT hr;
    uint32_t flags;
    uint32_t raster_caps;
};

static HRESULT __stdcall FakeD3DDevice_GetCaps(void *self, void *hw, void *sw)
{
    StFakeD3DDevice *dev = (StFakeD3DDevice *)self;
    uint8_t *hw_bytes = (uint8_t *)hw;
    uint8_t *sw_bytes = (uint8_t *)sw;
    *(uint32_t *)(hw_bytes + 0x04) = dev->flags;   // D3DDEVICEDESC::dwFlags
    *(uint32_t *)(hw_bytes + 0x6c) = dev->raster_caps; // dpcTriCaps.dwRasterCaps
    *(uint32_t *)(sw_bytes + 0x04) = 0;
    return dev->hr;
}

typedef void (__attribute__((thiscall)) *CFogTableManager_InitDeviceFogCaps_t)(StFogTableManager *, int, void *, int, int);
RE_SELFTEST(0x004d4fe0, "CFogTableManager_InitDeviceFogCaps", 300)
{
    StFogTableManager *mgr = (StFogTableManager *)st.buf(0, sizeof(StFogTableManager));
    st.fill(mgr, sizeof(StFogTableManager));
    mgr->fogMode = (int32_t)st.range(0, 3);
    mgr->fogStart = (float)st.range(50, 500);
    mgr->fogEnd = mgr->fogStart + (float)st.range(50, 500);

    StFakeD3DDevice *dev = (StFakeD3DDevice *)st.buf(1, sizeof(StFakeD3DDevice));
    void **vtbl = (void **)st.buf(2, 8 * sizeof(void *));
    vtbl[4] = (void *)&FakeD3DDevice_GetCaps;

    dev->vtbl = vtbl;
    dev->hr = (st.range(0, 5) == 0) ? -1 : 0;
    dev->flags = (st.range(0, 3) == 0) ? 0u : 0x40u;
    dev->raster_caps = st.range(0, 3) << 7;

    int p1 = (int)st.rand();
    int p3 = (int)st.range(0, 2);
    int p4 = (int)st.range(0, 2);

    st.call<CFogTableManager_InitDeviceFogCaps_t>(mgr, p1, (void *)dev, p3, p4);
}

#include <stddef.h>
#include "../game/strat.h"      // Mem_Alloc / Mem_Free (M136ad: 0x004d51d0 test)
// History: this test failed from session 236 until 2026-11-11 (~1 ulp on clipped rays).
// Cause: the rebuilt caller stored v[0]/v[2] with a plain (float) cast and GCC inlined
// ClipRayToFortressPolygon, which then read the 80-bit register value instead of the
// rounded float in memory. Fixed with RoundF32 stores in the caller (review log 11.30).
// ---------------------------------------------------------------------------
// T17a chunk 4 (session 236): 0x004d1ba0 ShadowRenderer_ComputeBoundaryRays.
// thiscall ECX=self, plain RET (asm 004d1ba0..004d1c1d, read THIS session).
// self->fort = [EDI] (FortressObj* at +0x00); radiusSlot float = FSTP(FLD
// [fort+0x1c18]; FADD ST,ST) i.e. float(2r); center +0x08/0c/10 zeroed with
// INTEGER stores; 8 iterations over v = self->rays[i]: angle float slot starts
// 0.0f, x = float(FCOS(angle) * radiusSlot), y = int-0 store,
// z = float(FSIN(angle) * radiusSlot) (004d1bce..004d1bf6), then
// ClipRayToFortressPolygon(v, fort, v) REBUILT callee (v aliases in/out, the
// 004d1bd8/1fb/1fc pushes), then angle = float(angle - [0x0053d2ac]) with the
// slot re-FLD/FSTPed (004d1c02/1c10). FCOS/FSIN are the same x87 opcodes both
// sides. Polygon fixture identical to the 0x004d1c20 test above (n -2..9,
// bounded verts); radius random (all stores are FSTP float of 80-bit results).
// ---------------------------------------------------------------------------
typedef struct {
    struct StFortressObj *fort;   // +0x00 (MOV EDI,ECX; EAX=[EDI] 004d1bb4)
    void *exec_buf;               // +0x04 (not touched here)
    int32_t center[3];            // +0x08 int-0 stores
    float rays[8][3];             // +0x14
} StShadowRenderer;
static_assert(offsetof(StShadowRenderer, rays) == 0x14, "StShadowRenderer::rays");

typedef void (__attribute__((thiscall)) *ComputeBoundaryRays_t)(StShadowRenderer *);
RE_SELFTEST(0x004d1ba0, "ShadowRenderer_ComputeBoundaryRays", 150)
{
    StShadowRenderer *self = (StShadowRenderer *)st.buf(0, sizeof(StShadowRenderer));
    StFortressObj *fort = (StFortressObj *)st.buf(1, sizeof(StFortressObj));
    float *verts = (float *)st.buf(2, 16 * 2 * sizeof(float));
    st.fill(self, sizeof(StShadowRenderer));
    st.fill(fort, sizeof(StFortressObj));
    self->fort = fort;
    fort->radius_1c18 = (float)((int32_t)st.range(0, 20000) - 10000) / 64.0f;
    fort->poly_count_3d98 = (int32_t)st.range(0, 12) - 2;
    fort->poly_verts_3d9c = verts;
    for (int i = 0; i < 16 * 2; ++i)
        verts[i] = (float)((int32_t)st.range(0, 10000) - 5000) / 16.0f;
    st.call<ComputeBoundaryRays_t>(self);
}

// ===== M136ad (session 532): 5 more explore_render.cpp candidates armed, 6 skipped =====
// Device vtable stubs for the shadow matrix one-shot blocks (004d2697..0x004d26d0:
// dev vt[15] CreateMatrix + vt[16] SetMatrix; the BuildExecuteBuffer dev adds vt[6]
// CreateExecuteBuffer, and the exec-buffer object its own vt[2]/[4]/[5]/[6]).
// All are stdcall (this pushed with the args, callee pops), matching the raw
// CALL [EAX+0xNN] sites; every stub records into the dev/exec buffers, which the
// harness compares.

static void *s_execDataBuf;              // Lock stub hands this out (set per case)
static uint8_t *s_buildDev;              // dev buffer (failure flags + SetExecuteData copy)

static int32_t __attribute__((stdcall)) st_devCreateMatrixStub(void *dev, uint32_t *outHandle) {
    if (*(int32_t *)(s_buildDev + 0x20) != 0)
        return -1;                                   // 004d26c8 failure arm
    *outHandle = 0x2468aceu;
    *(uint32_t *)(s_buildDev + 0x40) = 0x4d415431u;  // record "MAT1"
    return 0;
}
static int32_t __attribute__((stdcall)) st_devSetMatrixStub(void *dev, uint32_t h, const void *m) {
    if (*(int32_t *)(s_buildDev + 0x24) != 0)
        return -1;
    *(uint32_t *)(s_buildDev + 0x44) = h;
    *(uint32_t *)(s_buildDev + 0x48) = (uint32_t)(uintptr_t)m;   // same st/exe addr both sides
    return 0;
}
static int32_t __attribute__((stdcall)) st_devCreateExecBufStub(void *dev, void *desc,
                                                                void **outEB, void *unk) {
    (void)unk;
    if (*(int32_t *)(s_buildDev + 0x28) != 0)
        return -1;                                   // 004d2550 arm
    (void)desc;                                      // NOT recorded: the desc lives on the
                                                     // callee stack, whose slot differs per build
    *outEB = *(void **)(s_buildDev + 0x30);          // the mock exec-buffer object
    return 0;
}
static void *const st_buildDevVtbl[17] = {
    0, 0, 0, 0, 0, 0, (void *)&st_devCreateExecBufStub,
    0, 0, 0, 0, 0, 0, 0, 0,
    (void *)&st_devCreateMatrixStub, (void *)&st_devSetMatrixStub,
};
static int32_t __attribute__((stdcall)) st_execReleaseStub(void *eb) {
    *(uint32_t *)((uint8_t *)eb + 0x10) = 0x524c5331u;   // "RLS1": old buffer released (004d24e8)
    return 0;
}
static int32_t __attribute__((stdcall)) st_execLockStub(void *eb, void *desc) {
    (void)eb;
    if (*(int32_t *)(s_buildDev + 0x2c) != 0)
        return -1;                                   // 004d256e arm
    *(void **)((uint8_t *)desc + 0x10) = s_execDataBuf;  // D3DEXECUTEBUFFERDESC.lpData
    return 0;
}
static int32_t __attribute__((stdcall)) st_execUnlockStub(void *eb) {
    *(uint32_t *)((uint8_t *)eb + 0x14) = 0x554c4b31u;   // "ULK1" (004d25f1, result ignored)
    return 0;
}
static int32_t __attribute__((stdcall)) st_execSetDataStub(void *eb, void *data) {
    (void)eb;
    memcpy(s_buildDev + 0x60, data, 0x30);           // copy the 48-byte D3DEXECUTEDATA block
    return 0;
}
static void *const st_execVtbl[7] = {
    0, 0, (void *)&st_execReleaseStub, 0,
    (void *)&st_execLockStub, (void *)&st_execUnlockStub, (void *)&st_execSetDataStub,
};

// CModelInstance_FreeCachedModelSpaceVertices (0x004d51d0, stdcall(self) RET 4;
// body read this session from the src listing: free +0xec if non-NULL then clear
// +0xec/+0xf0, 004d51d5..f2). The earlier "NOT TESTABLE (game CRT heap)" claim is
// obsolete: the 0x00519560 stats dtor test already allocates/frees real SmartHeap
// blocks with st.ignore(0x0056f920, 0x400). Offsets stay raw (+0xec verts, +0xf0
// count per the 004d518a/004d514e comments).
RE_SELFTEST(0x004d51d0, "CModelInstance_FreeCachedModelSpaceVertices", 60)
{
    st.ignore(0x0056f920, 0x400);
    uint8_t *self = (uint8_t *)st.buf(0, 0x100);
    if (st.rand() & 1) {
        *(void **)(self + 0xec) = Mem_Alloc(0x40);
        *(int32_t *)(self + 0xf0) = (int32_t)st.range(1, 9);
        st.call<void (__attribute__((stdcall)) *)(void *)>(self);
        st.ret((uint32_t)(*(uint32_t *)(self + 0xec) == 0 && *(int32_t *)(self + 0xf0) == 0) ? 0xAAu : 0u);
    } else {
        *(void **)(self + 0xec) = NULL;              // 004d51d5 skip: fields untouched
        *(int32_t *)(self + 0xf0) = (int32_t)st.rand();
        int32_t keep = *(int32_t *)(self + 0xf0);
        st.call<void (__attribute__((stdcall)) *)(void *)>(self);
        st.ret((*(uint32_t *)(self + 0xec) == 0 && *(int32_t *)(self + 0xf0) == keep) ? 0xBBu : 0u);
    }
}

// String_Duplicate (0x004d3f50, fastcall ECX=src, plain RET; body banner:
// strlen+1 -> 0x00523420 allocator, strcpy via REP MOVSD/MOVSB, result
// unchecked). Heap pointer differs per side, so only the CONTENT (+NUL) is
// compared via ret_bytes; the allocator block itself lives outside .data.
RE_SELFTEST(0x004d3f50, "String_Duplicate", 200)
{
    st.ignore(0x0056f920, 0x400);
    char *src = (char *)st.buf(0, 64);
    static const char alpha[] = "abcXYZ019 ._-";
    int n = (int)st.range(0, 40);
    for (int i = 0; i < n; i++)
        src[i] = alpha[(int)st.range(0, 13)];
    src[n] = 0;
    char *r = st.call<char *(__attribute__((fastcall)) *)(char *)>(src);
    if (r == NULL) {
        st.ret(0);                                   // allocator failed identically on both
    } else {
        st.ret(1);
        st.ret_bytes(r, (size_t)n + 1);
        // M136ad: return the block (crt_free = 0x00523220, same heap as the
        // 0x00523420 allocator both sides ran) so 200 cases do not leave 200
        // leaked dwords of SmartHeap churn per side - that churn was the
        // source of the 0x0056f974 residue FAILs in later tests of the chunk.
        crt_free(r);
    }
}

// EmitShadowVertices (0x004d2650, thiscall(self, dev, vbuf, outBytes) RET 0xc;
// body+callee evidence in the src banner read this session). Arms: scale-init
// 0/1 (004d2667..0x004d2691 one-shot with the volatile float reload), matrix
// handle 0/non-0 (004d2697 CreateMatrix/SetMatrix fail arms -> return 0),
// color flag (004d2710 color 0x60000000 vs 0xffffffff); the 9 vertex records
// and *outBytes=0x120 compare through st.buf. The 0x004d1ba0 callee runs as
// the ORIGINAL code on both sides (RE_FUNC, hook on the default-disable list),
// so the fortress polygon fixture is the same one the 0x004d1ba0 test uses.
RE_SELFTEST(0x004d2650, "EmitShadowVertices", 150)
{
    StShadowRenderer *self = (StShadowRenderer *)st.buf(0, sizeof(StShadowRenderer));
    StFortressObj *fort = (StFortressObj *)st.buf(1, sizeof(StFortressObj));
    float *verts = (float *)st.buf(2, 16 * 2 * sizeof(float));
    st.fill(self, sizeof(StShadowRenderer));
    st.fill(fort, sizeof(StFortressObj));
    self->fort = fort;
    fort->radius_1c18 = (float)((int32_t)st.range(0, 20000) - 10000) / 64.0f;
    fort->poly_count_3d98 = (int32_t)st.range(0, 12) - 2;
    fort->poly_verts_3d9c = verts;
    for (int i = 0; i < 16 * 2; ++i)
        verts[i] = (float)((int32_t)st.range(0, 10000) - 5000) / 16.0f;
    *(float *)((uint8_t *)fort + 0x294) = (float)((int32_t)st.range(0, 800)) * 0.01f + 2.0f;

    s_buildDev = (uint8_t *)st.buf(3, 0x90);
    *(void **)s_buildDev = (void *)st_buildDevVtbl;
    *(int32_t *)(s_buildDev + 0x20) = (st.range(0, 3) == 0) ? -1 : 0;   // CreateMatrix fail
    *(int32_t *)(s_buildDev + 0x24) = (st.range(0, 3) == 0) ? -1 : 0;   // SetMatrix fail

    uint8_t *vbuf = (uint8_t *)st.buf(4, 0x124);
    uint32_t *outBytes = (uint32_t *)st.buf(5, 4);
    g_ShadowScaleInit = (int32_t)(st.rand() & 1);
    g_ShadowMatrixHandle = (st.rand() & 1) ? 0 : (uint32_t)st.range(1, 999);
    g_ShadowColorFlag = (int32_t)(st.rand() & 1);
    g_ShadowAlphaFlag = (int32_t)(st.rand() & 1);
    st.ret(st.call<int32_t (__attribute__((thiscall)) *)(void *, void *, void *, uint32_t *)>(
        self, s_buildDev, vbuf, outBytes));
}

// EmitShadowInstructions (0x004d2740, stdcall(d3d, dev, out, outBytes, vertexBase)
// RET 0x14; single callee Shadow_EnsureSharedMaterial 0x004d2410 at 004d2753, whose
// FakeD3D/material mock above is reused). Arms: shared material present vs created
// (create_ret fail -> return 0 with *outBytes untouched), the alpha-blend vs stipple
// pair blocks (004d276f/0x004d28aa gates), g_ModulateBlendMode_5fe214 (004d27b9),
// seeded g_ShadowMatHandle/g_ShadowMatrixHandle, vertexBase incl. wrap > 0x7fff
// truncation to uint16 (only DX stored). The whole emitted stream (0xA0-ish bytes)
// and *outBytes compare through st.buf.
RE_SELFTEST(0x004d2740, "EmitShadowInstructions", 200)
{
    FakeD3DObj *d3d = (FakeD3DObj *)st.buf(0, sizeof(FakeD3DObj));
    void **d3d_vtbl = (void **)st.buf(1, 8 * sizeof(void *));
    uint8_t *mat_obj = (uint8_t *)st.buf(2, 128);
    void **mat_vtbl = (void **)st.buf(3, 8 * sizeof(void *));
    d3d_vtbl[6] = (void *)&FakeD3D_CreateMaterial;
    mat_vtbl[4] = (void *)&FakeMat_SetMaterial;
    mat_vtbl[6] = (void *)&FakeMat_GetHandle;
    *(void ***)mat_obj = mat_vtbl;
    d3d->vtbl = d3d_vtbl;
    d3d->created_mat = mat_obj;
    d3d->create_ret = (st.range(0, 3) == 0) ? -1 : 0;
    g_ShadowMaterial = (st.rand() & 1) ? mat_obj : NULL;

    uint8_t *out = (uint8_t *)st.buf(4, 0x120);
    uint32_t *outBytes = (uint32_t *)st.buf(5, 4);
    g_ShadowColorFlag = (int32_t)(st.rand() & 1);
    g_ShadowAlphaFlag = (int32_t)(st.rand() & 1);
    g_ModulateBlendMode_5fe214 = (int)st.rand();
    g_ShadowMatHandle = (uint32_t)st.range(0, 2);      // seed; ensure() overwrites on create
    g_ShadowMatrixHandle = (uint32_t)st.range(0, 3);
    void *dev = (void *)(uintptr_t)st.rand();          // XOR-fed into the material handle
    st.ret(st.call<int32_t (__attribute__((stdcall)) *)(void *, void *, void *, uint32_t *, uint32_t)>(
        d3d, dev, out, outBytes, (uint32_t)st.range(0, 0x1fffe)));
}

// BuildExecuteBuffer (0x004d24d0, thiscall(self, d3d, dev) RET 8). The dev mock
// above carries CreateExecuteBuffer(vt[6] at 004d2535) + the matrix pair; the
// exec-buffer object carries Release(vt[2] 004d24e8) / Lock(vt[4] 004d2567, hands
// out the data buffer) / Unlock(vt[5] 004d25f1) / SetExecuteData(vt[6] 004d2632,
// the 48-byte block copied into dev+0x60). Arms: pre-existing exec_buf (0/null),
// Create fail (004d2550), Lock fail (004d256e), CreateMatrix fail making
// EmitShadowVertices fail (004d25aa path), both shadow-flag combos, the two
// bufSize values (004d250e: 0x1e8/0x1d8) - all writes land in the compared
// buffers (the zeroed data buffer carries the 9 vertices, the instruction
// stream and the D3DOP_EXIT header at 004d25db).
RE_SELFTEST(0x004d24d0, "BuildExecuteBuffer", 120)
{
    StShadowRenderer *self = (StShadowRenderer *)st.buf(0, sizeof(StShadowRenderer));
    StFortressObj *fort = (StFortressObj *)st.buf(1, sizeof(StFortressObj));
    float *verts = (float *)st.buf(2, 16 * 2 * sizeof(float));
    st.fill(self, sizeof(StShadowRenderer));
    st.fill(fort, sizeof(StFortressObj));
    self->fort = fort;
    fort->radius_1c18 = (float)((int32_t)st.range(0, 20000) - 10000) / 64.0f;
    fort->poly_count_3d98 = (int32_t)st.range(0, 12) - 2;
    fort->poly_verts_3d9c = verts;
    for (int i = 0; i < 16 * 2; ++i)
        verts[i] = (float)((int32_t)st.range(0, 10000) - 5000) / 16.0f;
    *(float *)((uint8_t *)fort + 0x294) = (float)((int32_t)st.range(0, 800)) * 0.01f + 2.0f;

    s_buildDev = (uint8_t *)st.buf(3, 0x90);
    *(void **)s_buildDev = (void *)st_buildDevVtbl;
    *(int32_t *)(s_buildDev + 0x20) = (st.range(0, 4) == 0) ? -1 : 0;   // matrix create fail -> emit fail
    *(int32_t *)(s_buildDev + 0x24) = 0;
    *(int32_t *)(s_buildDev + 0x28) = (st.range(0, 4) == 0) ? -1 : 0;   // CreateExecuteBuffer fail
    *(int32_t *)(s_buildDev + 0x2c) = (st.range(0, 4) == 0) ? -1 : 0;   // Lock fail

    uint8_t *execObj = (uint8_t *)st.buf(4, 0x20);
    *(void **)execObj = (void *)st_execVtbl;
    *(void **)(s_buildDev + 0x30) = execObj;
    s_execDataBuf = st.buf(5, 0x200);

    uint8_t *oldObj = (uint8_t *)st.buf(6, 0x20);
    *(void **)oldObj = (void *)st_execVtbl;
    self->exec_buf = (st.rand() & 1) ? oldObj : NULL;    // +0x04 (Release vt[2] 004d24e8)

    // d3d + its material object share slot 7 (slots 0..7 are all in use): the
    // material sits inside the same buffer behind the FakeD3DObj header.
    uint8_t *d3dregion = (uint8_t *)st.buf(7, 0x140);
    FakeD3DObj *d3d = (FakeD3DObj *)d3dregion;
    uint8_t *mat_obj = d3dregion + 0x80;
    static void *s_d3dVtbl[8];                          // statics: same address both sides
    static void *s_matVtbl[8];
    s_d3dVtbl[6] = (void *)&FakeD3D_CreateMaterial;
    s_matVtbl[4] = (void *)&FakeMat_SetMaterial;
    s_matVtbl[6] = (void *)&FakeMat_GetHandle;
    d3d->vtbl = s_d3dVtbl;
    *(void **)mat_obj = s_matVtbl;
    d3d->created_mat = mat_obj;
    d3d->create_ret = (st.range(0, 4) == 0) ? -1 : 0;   // material create fail arm
    g_ShadowMaterial = NULL;                            // force the create path (deterministic handle)
    g_ShadowScaleInit = (int32_t)(st.rand() & 1);
    g_ShadowMatrixHandle = (st.rand() & 1) ? 0 : (uint32_t)st.range(1, 999);
    g_ShadowColorFlag = (int32_t)(st.rand() & 1);
    g_ShadowAlphaFlag = (int32_t)(st.rand() & 1);
    g_ModulateBlendMode_5fe214 = (int)st.rand();
    st.ret(st.call<int32_t (__attribute__((thiscall)) *)(void *, void *, void *)>(
        self, d3d, s_buildDev));
}

// Render_SetViewMatrixFromCameraPosAndAngles (0x004d3d70, fastcall(ECX=eye,
// EDX=angles), 0 stack args, plain RET - GCC's Windows fastcall puts both args
// in ECX/EDX exactly like the original (MOV ESI,EDX at 0x004d3d8a seen this
// session), and nothing is popped, so both sides balance). Writes the euler
// scratch matrices 0x00566b78.. and the view block 0x00558e08 (all compared
// .data), then SetMatrix on [0x005fd48c] vtable slot 16 (004d3e94 CALL
// [ECX+0x40], stdcall (dev, handle, mat)) - the stub above records
// handle/matrix into the dev buffer and returns the failure arm; EAX = that
// HRESULT is the return value the callers read.
RE_SELFTEST(0x004d3d70, "Render_SetViewMatrixFromCameraPosAndAngles", 300)
{
    float *eye = (float *)st.buf(0, 24);
    float *ang = (float *)st.buf(1, 24);
    for (int i = 0; i < 3; i++) {
        eye[i] = ((float)(int32_t)st.range(0, 200000) - 100000.0f) * 0.1f;
        ang[i] = ((float)(int32_t)st.range(0, 20000) - 10000.0f) * 0.01f;   // +-100 rad
    }
    ang[2] = 0.0f;                                    // the Z angle is never read (004d3d70..e9a)
    s_buildDev = (uint8_t *)st.buf(2, 0x90);
    *(void **)s_buildDev = (void *)st_buildDevVtbl;
    *(int32_t *)(s_buildDev + 0x24) = (st.rand() & 1) ? -1 : 0;   // SetMatrix result arm
    g_pD3DDevice_5fd48c = (IDirect3DDeviceRaw *)(uintptr_t)s_buildDev;   // 004d3e81
    g_hD3DViewMatrix_5b89b8 = (uint32_t)st.range(1, 999);
    st.ret(st.call<int32_t (__attribute__((fastcall)) *)(float *, float *)>(eye, ang));
}

// ---------------------------------------------------------------------------
// 0x004d3f90 File_ResolveAssetPath - fastcall(ECX = out path, EDX = name) plus
// two stack args (dirs, exts), RET 8 (exits 004d41e0/0x004d437e/0x004d43ba).
// The M136ad concrete skip below claimed "GCC's fastcall template would have
// the caller pop those 8 bytes as well (double pop)": objdump of the built hook
// THIS session (build/obj/game__explore_render.o, offsets 3708 and 3732) shows
// `ret $0x8` on every exit - MinGW's Windows fastcall puts the first two args
// in ECX/EDX and the CALLEE pops the stack args, exactly the 1998 contract, so
// st.call needs no shim. The rest is mockable: the CFileManager vtable +0x0c
// fileExists probe (004d3fb1..004d3fba) gets the same stub shape
// st_explore.cpp:1885 and st_tacmap.cpp:285 use, and the three CRT thunks are
// proven in this harness - _splitpath/_makepath (0x00528f70/0x005290f0) run in
// the passing 0x004d68f0 arms (st_sky.cpp:913) and 1998 _access (0x00529190) in
// the 0x004ddd90 test (st_vfs.cpp:2596).
//
// Case shapes follow the frame slots re-derived from decomp/strat_all.asm THIS
// session (the sizes are documented in explore_render.cpp now). With B = ESP
// right after `SUB ESP,0x3e0` (004d3f90) the ARCHIVE block puts fname at B+0x70
// (004d4017 `LEA ECX,[ESP + 0x80]` with ESP = B-0x10) and leaves 320 bytes
// before the candidate at B+0x1b0 (004d405b `LEA EAX,[ESP + 0x1cc]` with
// ESP = B-0x1c, probed by 004d4072 `LEA EAX,[ESP + 0x1c0]`), but the C++ had
// fname[64]: a name whose filename component is longer than 64 ran
// crt_splitpath past fname into other live locals. Filename lengths 1..120 are
// past that old array yet inside every 1998 slot on both sides (the filesystem
// block gives fname only 128: B+0x30..B+0xb0, from 004d4223/0x004d4261). The
// filesystem block's 664-byte candidate slot (B+0xb0..B+0x348) cannot be armed
// - a ~600-char name overflows a 1998 slot as well - so that size stays an
// asm-only fact.
static int32_t __attribute__((thiscall)) StRes_FileExists(void *, void *path)
{
    // HIT when the candidate carries the marker: the case plants "QZ9" in the
    // name, in dirs[0], in exts[0], or nowhere (then the whole archive ladder,
    // the CRT filesystem ladder and the "not found" tail all run).
    return strstr((const char *)path, "QZ9") != NULL;
}
static const char s_resDir0[] = "zqdir";
static const char s_resDir1[] = "zqdirQZ9";
static const char s_resDir2[] = "zqsub2";
static const char s_resExt0[] = ".zzq";
static const char s_resExt1[] = ".QZ9";
static const char *s_resDirs[4];
static const char *s_resExts[4];
static void *s_resMgrVtbl[4];
static uint8_t s_resMgrObj[8];

RE_SELFTEST(0x004d3f90, "File_ResolveAssetPath", 40)
{
    st.ignore(0x0056f920, 0x400);       // 1998 CRT bookkeeping (as in st_vfs.cpp:2598)
    s_resMgrVtbl[3] = (void *)&StRes_FileExists;    // vtable +0x0c fileExists (RET 4)
    *(void **)s_resMgrObj = s_resMgrVtbl;
    g_pFileManager_5eaec0 = (void *)s_resMgrObj;    // 004d3fb1 MOV ECX,[0x005eaec0]

    const uint32_t arm = st.range(0, 3);      // 1 name / 2 dirs / 3 exts / 0 = no hit
    const uint32_t fnlen = st.range(1, 120);  // the filename component length
    const uint32_t withExt = st.range(0, 1);
    const uint32_t nDirs = st.range(0, 3);
    const uint32_t nExts = st.range(0, 3);

    char *out = (char *)st.buf(0, 0x200);     // ECX: the resolved path (compared)
    char *name = (char *)st.buf(1, 0x200);    // EDX: the asset name to resolve
    char *p = name;
    *p++ = 'z'; *p++ = 'q'; *p++ = '\\';      // no drive part -> crt_splitpath drive ""
    if (arm == 1) { *p++ = 'Q'; *p++ = 'Z'; *p++ = '9'; }
    for (uint32_t i = 0; i < fnlen; ++i) *p++ = (char)('A' + (i % 26));
    if (withExt) { *p++ = '.'; *p++ = 'z'; *p++ = 'z'; *p++ = 'q'; }
    *p = '\0';

    for (uint32_t i = 0; i < nDirs; ++i)
        s_resDirs[i] = (arm == 2 && i == 0) ? s_resDir1 : (i == 1 ? s_resDir2 : s_resDir0);
    s_resDirs[nDirs] = NULL;                  // the do/while count loops stop on NULL
    for (uint32_t i = 0; i < nExts; ++i)
        s_resExts[i] = (arm == 3 && i == 0) ? s_resExt1 : s_resExt0;
    s_resExts[nExts] = NULL;

    // Nothing for st.ret(): no exit leaves a value a caller reads (sky.h:369), so
    // the observable is out[] (st.buf slot 0) after the ladder.
    st.call<void (__attribute__((fastcall)) *)(char *, const char *,
                                               const char *const *,
                                               const char *const *)>(
        out, name, s_resDirs, s_resExts);
}
// ---------------------------------------------------------------------------
// M136ad concrete skips (6 of the 12 blind explore_render.cpp hooks; 0x004d3f90 armed by session 585 - 5 left):
//
// RE_SELFTEST_SKIP(0x004d1f60): ProjectShadowVerticesToTerrain has two
// indirect COMPUTED_CALL sites (Ghidra get_function_calls THIS session: call
// sites 0x004d2118 and 0x004d22f5) whose targets are not identified statics -
// arming needs them resolved first; plus Mat4_Multiply 0x00427560 and the
// already-self-tested Terrain_HeightAtXZ/Mat4 helpers. asm-checked at rebuild.
//
// RE_SELFTEST_SKIP(0x004d4480): Stream_ReadNullTerminatedString reads through
// a stream-object vtable (COMPUTED_CALL at 0x004d44a0, Ghidra THIS session)
// and CRT_operator_new's the result (004d44da) after VFS_NotifyRead
// (004d44b1) - needs a live CFileManager stream.
//
// RE_SELFTEST_SKIP(0x004d48f0): CModelAsset_SetAllExecuteBuffersVertexAlpha
// walks the model asset's LOD/group pointer arrays (heap-built in Dave load)
// and calls Stratosphere_FatalErrorBox (CALL 0x00425cb0 at 004d4930, Ghidra
// THIS session) - a modal MessageBox - on a bad magic guard. The per-buffer
// worker 0x004d4970 is already self-tested.
//
// RE_SELFTEST_SKIP(0x004d5090): CModelInstance_CacheModelSpaceVertices frees
// the old array (004d50a8), needs the real model asset for
// ModelInst_TransformVerticesAtIdentity 0x004a28d0 (004d5128), constructs a
// CD3DExecuteBufferInspector over a live execute buffer, and both error paths
// hit Stratosphere_FatalErrorBox (004d5100/0x004d5144). The trivial free half
// IS covered by the new 0x004d51d0 test above.
//
// (0x004d3d70 and 0x004d51d0 were initially listed as skips too - both armed:
// the fastcall pair needs no shim (no stack args), and the "game CRT heap"
// objection is obsolete since the 0x00519560 dtor test allocates/frees real
// SmartHeap blocks with st.ignore(0x0056f920, 0x400).)
// ---------------------------------------------------------------------------
