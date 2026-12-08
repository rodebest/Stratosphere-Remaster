// Differential self-tests for the Wireframe3D queue writers (src/game/wireframe3d.cpp).
// See src/core/selftest.h. I82 chunk 3 (session 406).
//
// The queue at 0x005b1ab0 (0x100 records of 0x1c) and the count at 0x005b3f74 are
// fixed .data, so each case seeds them directly with stream randoms first (the
// runner resets .data between sides); the whole .data compare covers every write.
// Counts are kept in 0..0x107: >= 0x100 exercises the skip gate, and idx < 0x100
// writes stay inside the seeded region.
//
// RE_SELFTEST_SKIP(0x00472d90): the flush projects through CMatrix4x4_ProjectPointToScreen
// and calls the un-rebuilt slot target at 0x005b3fa8 (0x004743e0 / 0x004747a0) whose exact
// pushed values deviate from the reply form (see wireframe3d.cpp DEVIATION note), and the
// hardware path needs a live CD3DLineBatcher object; whole body asm-read instead.
// RE_SELFTEST_SKIP(0x00472840): PowerGrid conduit render - live model table 0x005bbc24,
// live camera object at [[0x005bde80]] and the real hierarchical renderer 0x004d0dd0
// (already SKIPped in st_world.cpp for its caller 0x00472760; whole body asm-read too).
#include "../core/selftest.h"
#include "../game/wireframe3d.h"
#include "../data/globals.h"

#define W3D_QUEUE_END  (0x005b1ab0u + 0x100u * 0x1cu)

static void w3d_seed_queue(re_st_ctx &st)
{
    for (uintptr_t a = 0x005b1ab0u; a < W3D_QUEUE_END; a += 4)
        *(int32_t *)(uintptr_t)a = (int32_t)st.rand();
    g_QueuedLineCount = (int32_t)st.range(0, 0x107);
}

// ---------------------------------------------------------------------------
// 0x00472cb0 Wireframe3D_AddHorizontalLineSegment - pure queue writer, y forced
// to [0x00589a84]; float bits go in raw via fill() (NaN/Inf just get stored).
// ---------------------------------------------------------------------------
RE_SELFTEST(0x00472cb0, "Wireframe3D_AddHorizontalLineSegment", 200) {
    w3d_seed_queue(st);
    g_DefaultWeatherCamY_589a84 =(float)(double)((int32_t)st.range(0, 20000) - 10000) * 0.01f;
    float *p1 = (float *)st.buf(0, 2 * sizeof(float));
    float *p2 = (float *)st.buf(1, 2 * sizeof(float));
    st.fill(p1, 2 * sizeof(float));
    st.fill(p2, 2 * sizeof(float));
    st.call<void(__attribute__((fastcall)) *)(const float *, const float *, uint8_t)>(
        p1, p2, (uint8_t)st.range(0, 255));
}

// ---------------------------------------------------------------------------
// 0x00472d20 Wireframe3D_Add3DLineSegment - pure queue writer, x/y/z from the
// two float[3] arguments.
// ---------------------------------------------------------------------------
RE_SELFTEST(0x00472d20, "Wireframe3D_Add3DLineSegment", 200) {
    w3d_seed_queue(st);
    float *p1 = (float *)st.buf(0, 3 * sizeof(float));
    float *p2 = (float *)st.buf(1, 3 * sizeof(float));
    st.fill(p1, 3 * sizeof(float));
    st.fill(p2, 3 * sizeof(float));
    st.call<void(__attribute__((fastcall)) *)(const float *, const float *, uint8_t)>(
        p1, p2, (uint8_t)st.range(0, 255));
}

// ---------------------------------------------------------------------------
// 0x00472bb0 Wireframe3D_AddPolarLineSegment - queue writer via the ORIGINAL
// FastMath_Cos (0x004ada30, float table cos: callee identical on both sides -
// the selftest installs no hooks). Angles kept small (the degree table is fine
// anyway) and radii bounded so the queue floats stay ordinary values.
// ---------------------------------------------------------------------------
RE_SELFTEST(0x00472bb0, "Wireframe3D_AddPolarLineSegment", 200) {
    w3d_seed_queue(st);
    g_DefaultWeatherCamY_589a84 =(float)(double)((int32_t)st.range(0, 20000) - 10000) * 0.01f;
    float *ctr = (float *)st.buf(0, 2 * sizeof(float));
    ctr[0] = (float)(double)((int32_t)st.range(0, 2000) - 1000) * 0.5f;
    ctr[1] = (float)(double)((int32_t)st.range(0, 2000) - 1000) * 0.5f;
    float a1 = (float)(double)((int32_t)st.range(0, 5000) - 2500) * 0.01f;
    float a2 = (float)(double)((int32_t)st.range(0, 5000) - 2500) * 0.01f;
    float r1 = (float)(double)((int32_t)st.range(0, 4000) - 2000) * 0.1f;
    float r2 = (float)(double)((int32_t)st.range(0, 4000) - 2000) * 0.1f;
    st.call<void(__attribute__((fastcall)) *)(const float *, uint8_t, float, float, float, float)>(
        ctr, (uint8_t)st.range(0, 255), a1, r1, a2, r2);
}

// ---------------------------------------------------------------------------
// 0x00472ab0 Wireframe3D_AddPolarArcSector - subdivided arc; |a1-a2| <= 50
// keeps steps <= 190 (each step enqueues 2 records; the 0x100 gate then no-ops
// the writes - both sides count the same, the queue is compared regardless).
// ---------------------------------------------------------------------------
RE_SELFTEST(0x00472ab0, "Wireframe3D_AddPolarArcSector", 200) {
    w3d_seed_queue(st);
    g_DefaultWeatherCamY_589a84 =(float)(double)((int32_t)st.range(0, 20000) - 10000) * 0.01f;
    float *ctr = (float *)st.buf(0, 2 * sizeof(float));
    ctr[0] = (float)(double)((int32_t)st.range(0, 2000) - 1000) * 0.5f;
    ctr[1] = (float)(double)((int32_t)st.range(0, 2000) - 1000) * 0.5f;
    float a1 = (float)(double)((int32_t)st.range(0, 2500) - 1250) * 0.02f;   // +/-25
    float a2 = (float)(double)((int32_t)st.range(0, 2500) - 1250) * 0.02f;
    float r1 = (float)(double)((int32_t)st.range(0, 4000) - 2000) * 0.1f;
    float r2 = (float)(double)((int32_t)st.range(0, 4000) - 2000) * 0.1f;
    st.call<void(__attribute__((fastcall)) *)(const float *, uint8_t, float, float, float, float)>(
        ctr, (uint8_t)st.range(0, 255), a1, a2, r1, r2);
}
