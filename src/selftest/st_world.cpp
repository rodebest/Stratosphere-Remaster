// Stratosphere rebuild - self-tests for src/game/world.cpp (Milestone I47, chunk 1 of
// the M063 reply files, PREP P063a + P063b).
// 0x00459e20 EditorObject_LinkSelectedSameTypeObjects
// 0x0045bf30 Math2D_EdgeCrossProduct
// 0x0045bf70 Math2D_MinOf4Points
// 0x0045c020 Math2D_MaxOf4Points
// NOT TESTABLE (verified against the asm instead): 0x00459f40 (calls 0x0044f5a0, needs
// live world/collision state), 0x0045b5c0 (renderer function pointers 0x005b3ec4/
// 0x005b3fb0 are NULL outside the game, and the LOS test dispatches blocker vtables).
// I82 chunk 2 (M070): 0x004721b0/0x00472250 self-tested (mock surface vtables);
// RE_SELFTEST_SKIP(0x00472280): every arm calls UNBUILT original callees that render:
//   Beam_UpdateTimers/Explore_RenderAll... touch the live fortress list (0x00574c80),
//   Wireframe3D_FlushQueuedLines 0x00472d90 draws queued lines through the batcher
//   0x00472840-family into the LOCKED back buffer (real surfaces), and CFortress_
//   RenderHUDOverlays 0x0043ab60 / RenderBuildBoundary 0x00472e80 are un-rebuilt.
//   Whole body read IN FULL vs decomp/strat_all.asm lines 147521..147717 this session.
// RE_SELFTEST_SKIP(0x004724f0): draws through the [0x005b3a40]/[0x005b3898] slots
//   (un-rebuilt Draw2D fns) onto a real front surface and CScriptVM_RenderConsoleLines
//   0x004ba290 walks the fortress script VM at +0x1b34 (live console buffer). Body
//   re-read IN FULL vs decomp/strat_all.asm lines 147718..147860 this session.
// RE_SELFTEST_SKIP(0x004726a0): CHudManager_RenderDirtyPanels 0x004795f0 is the
//   un-rebuilt HUD renderer over the live g_HudState_5b6dfc panels into the locked
//   cache surface. Body re-read IN FULL vs decomp/strat_all.asm lines 147861..147905.
// RE_SELFTEST_SKIP(0x00472760): PowerGrid_RenderConduitModelBetweenPoints 0x00472840
//   (next chunk) loads/builds model instances (heap) and writes the camera matrix
//   block; needs a live component conduit list (0x00544) graph. Body re-read IN FULL
//   vs decomp/strat_all.asm lines 147906..147985; the supply/doubling fix (reply had
//   demand doubled) is proven there by the x87 stack trace 004727a9..cf.

#include "../core/selftest.h"
#include "../game/component.h"   // CFortressComponent/CCameraController for the 0x004736f0 test
#include "../game/world.h"       // CSpriteSheet for the 0x00475a60 / 0x004769a0 tests (I83 chunk 2)
#include "../game/mathtypes.h"   // CMatrix4x4/Vec3f for the I90 chunk 1 tests
#include "../game/scenevis.h"    // CVisRayIter for the I92 chunk-4 ray-iterator tests
#include "../game/heightfield.h" // CHeightfieldGrid for the I92 chunk-5 grid tests
#include <d3d.h>                 // D3DEXECUTEBUFFERDESC / D3DEXECUTEDATA for the 0x004763e0 mock
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include "../data/globals.h"
// Slot function-pointer / array typedefs that the globals.h macros name inside their
// RE_GLOBAL expansions (g_DrawLine/g_DrawSprite/g_pfnDrawHLine/g_pfnDrawVLine/
// g_pfnTileSprite/g_apSpecialPlacedObjs_5b6f28); same types as component.cpp:75/77,
// world.cpp:2679/2681/7458 and savegame.h:200 (separate TU, no clash). The call/assign
// sites below cast to these types; the original slot semantics are unchanged (D11 s161).
typedef void(__fastcall *DrawLineFn)(int x0, int y0, int x1, int y1, uint32_t color,
                                     const void *clip);
typedef void(__fastcall *DrawSpriteFn)(int x, int y, const void *sprite, const void *clip,
                                       int flag);
typedef void(__attribute__((fastcall)) *DrawHLineFn)(int32_t x, int32_t width, int32_t y,
                                                     uint8_t color, const void *clip);
typedef void(__attribute__((fastcall)) *DrawVLineFn)(int32_t x, int32_t y, int32_t height,
                                                     uint8_t color, const void *clip);
typedef void(__attribute__((fastcall)) *TileSpriteFn)(
    int32_t x, int32_t y, int32_t w, int32_t h, int32_t offX, int32_t offY,
    int32_t tileW, int32_t tileH, const void *desc, const void *surf, int32_t flag);
typedef CEditorPlacedObject *SpecialPlacedObjArray8[8];
typedef void (__attribute__((fastcall)) *RadarTerrainBlitFn)(
    void *maskDesc, void *circularMask, float yaw, float scale, float cx, float cy);

// I83 chunk 2 NOT TESTABLE (P071e/P071h; the bodies carry the asm evidence):
// RE_SELFTEST_SKIP(0x00476790): calls the unit model loader 0x004cc540 (needs the
//   renderer, st_world_editor.cpp:18) and CModelInstance_RenderHierarchical
//   0x004d0dd0 on a live D3D device at [0x005fd48c]; body read IN FULL against
//   decomp/strat_all.asm 00476790..0047699b THIS session (session 410) - the
//   P071h prep's team-lighting copy destination modelInst+0x98 was WRONG
//   (004768c6 PUSH EDX shifts ESP; 004768d0 LEA EDI,[ESP+0xac] = +0x94, as the
//   Gemini audit said) and the freed field is modelInst+0xfc (prep said +0xf8).
// (0x00476f70 ARMED by 140z-V5b session 544 - the heap-dtor test sits next to the
//  0x004930a0/0x00493130 pair below; the old "no CRT heap in this process" reason
//  is stale, SmartHeap works (0x004dc570 row, Q52 diet).)
// RE_SELFTEST_SKIP(0x00476ff0): frees the six buffers / COM Release - same heap
//   reason; body re-read against the asm 00476ff0..00477050 THIS session.

// Self-test view of CEditorPlacedObject (component.h) - only the slots the link walk of
// 0x00459e20 touches.
struct StEditorObject {
    StEditorObject *next;      // +0x000
    uint8_t pad_004[0x44];     // +0x04..+0x47
    uint8_t flags48;           // +0x048 bit0 = selected
    uint8_t pad_049[0x107];    // +0x049..+0x14f
    int32_t value150;          // +0x150 compared between objects
    int32_t record154;         // +0x154
    StEditorObject *link158;   // +0x158 written
    uint8_t pad_15c[0x20];     // +0x15c..+0x17b
};
static_assert(sizeof(StEditorObject) == 0x17c, "StEditorObject size");
static_assert(offsetof(StEditorObject, flags48) == 0x48, "st flags48");
static_assert(offsetof(StEditorObject, value150) == 0x150, "st value150");
static_assert(offsetof(StEditorObject, record154) == 0x154, "st record154");
static_assert(offsetof(StEditorObject, link158) == 0x158, "st link158");

// Layer heads at 0x0058ad74 + layer*0x50 (world.h); the DoesLayerMatchFilter record also
// gets dwords seeded at record+0x20/+0x24 (its tested flag slots per M105c) and at
// record-0x04/+0x04 (as P063a seeded).
#define ST_LAYER_HEAD(layer) RE_GLOBAL(StEditorObject *, 0x0058ad74 + (layer) * 0x50)

typedef void(__attribute__((thiscall)) *EditorObject_LinkSelectedSameTypeObjects_t)(
    StEditorObject *);
RE_SELFTEST(0x00459e20, "EditorObject_LinkSelectedSameTypeObjects", 300)
{
    StEditorObject *objs =
        (StEditorObject *)st.buf(0, 12 * sizeof(StEditorObject));   // slots: st.buf 0..7 only
    st.fill(objs, 12 * sizeof(StEditorObject));

    int32_t baseGroup = (int32_t)st.range(0, 3);
    for (int i = 0; i < 12; ++i) {
        objs[i].next = NULL;
        objs[i].value150 = (int32_t)st.range(0, 3);
    }

    int idx = 0;
    for (int layer = 0; layer < 6; ++layer) {
        // exercise both DoesLayerMatchFilter branches (layer stride 0x50)
        RE_GLOBAL(uint32_t, 0x0058ad70 + layer * 0x50) = st.rand();  // record - 0x04
        RE_GLOBAL(uint32_t, 0x0058ad78 + layer * 0x50) = st.rand();  // record + 0x04
        RE_GLOBAL(uint32_t, 0x0058ad94 + layer * 0x50) = st.rand();  // record + 0x20
        RE_GLOBAL(uint32_t, 0x0058ad98 + layer * 0x50) = st.rand();  // record + 0x24
        int count = (int)st.range(0, 2);
        if (count == 0) {
            ST_LAYER_HEAD(layer) = NULL;   // a matching empty layer stops the walk
        } else {
            ST_LAYER_HEAD(layer) = &objs[idx];
            for (int j = 0; j < count - 1; ++j)
                objs[idx + j].next = &objs[idx + j + 1];
            objs[idx + count - 1].next = NULL;
            idx += count;
        }
    }

    StEditorObject *self = NULL;
    if (st.range(0, 3) != 0) {             // 1/4 of the cases: clear-all-links mode
        self = &objs[st.range(0, 11)];
        self->value150 = baseGroup;
    }

    st.call<EditorObject_LinkSelectedSameTypeObjects_t>(self);
    // the harness diffs the st.buf object array and the layer-head globals
}

// ---- Math2D helpers: draw mostly "sane" coordinates, 1/8 raw random bit patterns so
// NaN/Inf/-0 payloads exercise the FCOMP C0/C3 semantics of 0x0045bf70/0x0045c020 ----
static float st_world_draw_float(re_st_ctx &st)
{
    float v;
    if (st.range(0, 7) == 0) {
        uint32_t bits = st.rand();
        memcpy(&v, &bits, 4);
    } else {
        v = (float)((int32_t)st.range(0, 200000) - 100000) / 16.0f;
    }
    return v;
}

typedef long double(__attribute__((stdcall)) *Math2D_EdgeCrossProduct_t)(
    float, float, float, float, float, float);
RE_SELFTEST(0x0045bf30, "Math2D_EdgeCrossProduct", 400)
{
    float p1 = st_world_draw_float(st);
    float p2 = st_world_draw_float(st);
    float p3 = st_world_draw_float(st);
    float p4 = st_world_draw_float(st);
    float p5 = st_world_draw_float(st);
    float p6 = st_world_draw_float(st);
    st.ret_ld(st.call<Math2D_EdgeCrossProduct_t>(p1, p2, p3, p4, p5, p6));
}

typedef uint64_t(__attribute__((stdcall)) *Math2D_MinOf4Points_t)(
    float, float, float, float, float, float, float, float);
RE_SELFTEST(0x0045bf70, "Math2D_MinOf4Points", 400)
{
    float a[8];
    for (int i = 0; i < 8; i++)
        a[i] = st_world_draw_float(st);
    if (st.range(0, 3) == 0)               // tie cases exercise FCOMP equality paths
        a[st.range(0, 7)] = a[st.range(0, 7)];
    st.ret(st.call<Math2D_MinOf4Points_t>(a[0], a[1], a[2], a[3], a[4], a[5], a[6], a[7]));
}

typedef uint64_t(__attribute__((stdcall)) *Math2D_MaxOf4Points_t)(
    float, float, float, float, float, float, float, float);
RE_SELFTEST(0x0045c020, "Math2D_MaxOf4Points", 400)
{
    float a[8];
    for (int i = 0; i < 8; i++)
        a[i] = st_world_draw_float(st);
    if (st.range(0, 3) == 0)
        a[st.range(0, 7)] = a[st.range(0, 7)];
    st.ret(st.call<Math2D_MaxOf4Points_t>(a[0], a[1], a[2], a[3], a[4], a[5], a[6], a[7]));
}

// ============================================================================
// Chunk 2 (PREP P063c): 0x0045c0d0, 0x0045cc30, 0x0045d390, 0x0045d3e0.
// NOT TESTABLE: 0x0045d4e0 (calls GroundVisibleSet_EnsureVertexBufferCapacity 0x0045f510,
// which allocates the vertex buffer, and GroundTile_TransformSubTiles 0x0045d5a0, which
// needs live terrain tile cells and render state) - checked against the asm instead.
// ============================================================================

// Self-test view of the slots 0x0045c0d0 reads from CEditorPlacedObject (component.h):
// world position +0x14/+0x1c, yaw +0x24, scale +0x2c/+0x34.
struct StWindObject {
    uint8_t pad_00[0x14];
    float x;             // +0x14 posWorldX14
    float altitude;      // +0x18
    float z;             // +0x1c posWorldZ1c
    float rot20;         // +0x20
    float yaw24;         // +0x24 the rotation angle
    float rot28;         // +0x28
    float scale2c[3];    // +0x2c..+0x37
    uint8_t pad_38[4];   // +0x38
};
static_assert(sizeof(StWindObject) == 0x3c, "StWindObject size");
static_assert(offsetof(StWindObject, x) == 0x14, "st wind x");
static_assert(offsetof(StWindObject, yaw24) == 0x24, "st wind yaw24");
static_assert(offsetof(StWindObject, scale2c) == 0x2c, "st wind scale2c");

typedef void(__attribute__((fastcall)) *WindObject_GetRotatedCorners_t)(
    StWindObject *obj, float *out0, float *p1, float *p2, float *p3);
RE_SELFTEST(0x0045c0d0, "WindObject_GetRotatedCorners", 300)
{
    StWindObject *obj = (StWindObject *)st.buf(0, sizeof(StWindObject));
    float *corners = (float *)st.buf(1, 8 * sizeof(float));
    st.fill(obj, sizeof(StWindObject));
    st.fill(corners, 8 * sizeof(float));

    // mostly sane world/rotation/scale values so fsin/fcos stay in the ordinary range
    obj->x = ((float)(int32_t)st.range(0, 200000) - 100000.0f) * 0.25f;
    obj->z = ((float)(int32_t)st.range(0, 200000) - 100000.0f) * 0.25f;
    obj->yaw24 = ((float)(int32_t)st.range(0, 628318) - 314159.0f) * 0.00001f;
    obj->scale2c[0] = ((float)(int32_t)st.range(0, 40000) - 20000.0f) * 0.125f;
    obj->scale2c[2] = ((float)(int32_t)st.range(0, 40000) - 20000.0f) * 0.125f;

    st.call<WindObject_GetRotatedCorners_t>(obj, &corners[0], &corners[2], &corners[4],
                                            &corners[6]);
}

typedef void(__attribute__((fastcall)) *WindGrid_SampleAtWorldXZ_t)(float *out, float x, float z);
RE_SELFTEST(0x0045cc30, "WindGrid_SampleAtWorldXZ", 300)
{
    float *out = (float *)st.buf(0, 2 * sizeof(float));
    st.fill(out, 2 * sizeof(float));

    // seed random cells in the wind table (exe .data, reset before each side, so both
    // sides get the same 16 cells - same approach as st_sky.cpp's 0x004d61a0 test)
    uint32_t *grid = (uint32_t *)g_WindGridBase_58c038;
    for (int i = 0; i < 16; ++i) {
        uint32_t cell = st.range(0, 128 * 128 - 1);
        grid[cell * 2] = st.rand();
        grid[cell * 2 + 1] = st.rand();
    }

    // coordinates that land inside the grid and far outside it (both clamp paths)
    float x = ((float)(int32_t)st.range(0, 400000) - 200000.0f) * 0.5f;
    float z = ((float)(int32_t)st.range(0, 400000) - 200000.0f) * 0.5f;

    st.call<WindGrid_SampleAtWorldXZ_t>(out, x, z);
}

// Self-test view of world.h's CGroundTileList / CGroundVisibleSet (chunk 2).
struct StTileList {
    uint8_t *data;      // +0x00
    int32_t count;      // +0x04
    int32_t stride;     // +0x08
    int32_t cap;        // +0x0c
    int32_t grow;       // +0x10
    int32_t zero_new;   // +0x14
};

struct StGroundVisibleSet {
    StTileList *list;   // +0x00
    int32_t min_x;      // +0x04
    int32_t min_y;      // +0x08
    int32_t max_x;      // +0x0c
    int32_t max_y;      // +0x10
    uint8_t pad_14[8];  // +0x14..+0x1b
    int32_t vb_count;   // +0x1c
    uint8_t pad_20[0x34 - 0x20];
};
static_assert(sizeof(StGroundVisibleSet) == 0x34, "StGroundVisibleSet size");
static_assert(offsetof(StGroundVisibleSet, vb_count) == 0x1c, "st vb_count");

typedef void(__attribute__((thiscall)) *GroundVisibleSet_Clear_t)(StGroundVisibleSet *self);
RE_SELFTEST(0x0045d390, "GroundVisibleSet_Clear", 300)
{
    StGroundVisibleSet *self = (StGroundVisibleSet *)st.buf(0, sizeof(StGroundVisibleSet));
    st.fill(self, sizeof(StGroundVisibleSet));

    if (st.range(0, 3) == 0) {
        self->list = NULL;
    } else {
        StTileList *list = (StTileList *)st.buf(1, sizeof(StTileList));
        uint8_t *data = (uint8_t *)st.buf(2, 256);
        st.fill(list, sizeof(StTileList));
        st.fill(data, 256);
        list->data = data;
        list->stride = (int32_t)st.range(1, 16);
        list->count = (int32_t)st.range(0, 15);      // stride*count <= 240 fits the buffer
        list->cap = 16;
        list->grow = 8;
        list->zero_new = (int32_t)st.range(0, 2);
        self->list = list;
    }

    st.call<GroundVisibleSet_Clear_t>(self);
}

typedef void(__attribute__((thiscall)) *GroundVisibleSet_AddTileCoord_t)(
    StGroundVisibleSet *self, int x, int y, int unused);
RE_SELFTEST(0x0045d3e0, "GroundVisibleSet_AddTileCoord", 300)
{
    StGroundVisibleSet *self = (StGroundVisibleSet *)st.buf(0, sizeof(StGroundVisibleSet));
    st.fill(self, sizeof(StGroundVisibleSet));

    if (st.range(0, 3) == 0) {
        self->list = NULL;
    } else {
        StTileList *list = (StTileList *)st.buf(1, sizeof(StTileList));
        uint8_t *data = (uint8_t *)st.buf(2, 256);
        st.fill(list, sizeof(StTileList));
        st.fill(data, 256);
        list->data = data;
        list->stride = (int32_t)st.range(1, 4);
        list->count = (int32_t)st.range(0, 30);
        list->cap = 32;      // count < cap: keeps CRT_realloc (0x005231c0) out, the
                             // selftest process has no CRT heap
        list->grow = 8;
        list->zero_new = (int32_t)st.range(0, 1);
        self->list = list;
    }

    int x = (int)st.rand();
    int y = (int)st.rand();
    int unused = (int)st.rand();

    st.call<GroundVisibleSet_AddTileCoord_t>(self, x, y, unused);
}

// ============================================================================
// Chunk 3 (reply M063_reply_s1): 0x0045d5a0 GroundTile_TransformSubTiles. The fixture
// gives it a live set (min_x/min_y/tile_row_stride drive 0x0045f1a0; sub_idx[9] and an
// 8 KB vertex buffer), one tile cell, a float[16] matrix, the fog object at 0x005be600
// and the screen/clamp floats at 0x005ac054..0x005ac958 - all seeded from st.rand() so
// both sides see the same values; .data is reset and compared by the harness.
// ============================================================================

struct StGroundTileCell3 {
    float x;               // +0x00
    float z;               // +0x04
    uint8_t unk_008[4];    // +0x08
    uint8_t mask;          // +0x0c
    uint8_t unk_00d[3];    // +0x0d
};
static_assert(sizeof(StGroundTileCell3) == 0x10, "st cell size");
static_assert(offsetof(StGroundTileCell3, mask) == 0x0c, "st cell mask");

struct StVisSet3 {
    uint8_t ptr_000[4];        // +0x00 list (not read by 0x0045d5a0/0x0045f1a0)
    int32_t min_x;             // +0x04 (0x0045f1a0)
    int32_t min_y;             // +0x08
    uint8_t mid_00c[0x10];     // +0x0c..+0x1b (bbox max, unk)
    uint8_t cnt_01c[4];        // +0x1c vb_count (not read)
    int32_t tile_row_stride;   // +0x20 (0x0045f1a0)
    uint8_t pad_024[8];        // +0x24..+0x2b
    uint32_t frame_stamp;      // +0x2c
    uint8_t *vb;               // +0x30
    uint8_t pad_034[4];        // +0x34
    int32_t sub_idx[9];        // +0x38..+0x58
};
static_assert(sizeof(StVisSet3) == 0x5c, "st visset size");
static_assert(offsetof(StVisSet3, min_x) == 0x04, "st visset min_x");
static_assert(offsetof(StVisSet3, min_y) == 0x08, "st visset min_y");
static_assert(offsetof(StVisSet3, tile_row_stride) == 0x20, "st visset stride");
static_assert(offsetof(StVisSet3, frame_stamp) == 0x2c, "st visset stamp");
static_assert(offsetof(StVisSet3, vb) == 0x30, "st visset vb");
static_assert(offsetof(StVisSet3, sub_idx) == 0x38, "st visset sub_idx");

typedef void(__attribute__((thiscall)) *GroundTile_TransformSubTiles_t)(
    StGroundTileCell3 *cell, int x, int y, int p2, const float *m, StVisSet3 *set);
RE_SELFTEST(0x0045d5a0, "GroundTile_TransformSubTiles", 300)
{
    StGroundTileCell3 *cell = (StGroundTileCell3 *)st.buf(0, sizeof(StGroundTileCell3));
    StVisSet3 *set = (StVisSet3 *)st.buf(1, sizeof(StVisSet3));
    uint8_t *vb = (uint8_t *)st.buf(2, 0x2000);
    float *m = (float *)st.buf(3, 16 * sizeof(float));

    st.fill(cell, sizeof(*cell));
    st.fill(set, sizeof(*set));
    st.fill(vb, 0x2000);
    for (int i = 0; i < 16; i++)
        m[i] = st_world_draw_float(st);

    cell->x = ((float)(int32_t)st.range(0, 200000) - 100000.0f) * 0.25f;
    cell->z = ((float)(int32_t)st.range(0, 200000) - 100000.0f) * 0.25f;
    // 2/6 out-of-range (mask 0 and 16..255 -> JA 0x0045ee7a), 4/6 in-range 1..15
    uint32_t mr = st.range(0, 5);
    cell->mask = (uint8_t)(mr == 4 ? 0 : mr == 5 ? st.range(16, 255) : st.range(1, 15));

    // tile coords inside the bbox: t = (y-min_y)*stride + (x-min_x) <= 7*8+7 = 63,
    // 0x0045f1a0 doubles it, sub_idx < 20 -> highest record (126+19) << 5 < 0x2000.
    int mx = (int)((int32_t)st.range(0, 16) - 16);
    int my = (int)((int32_t)st.range(0, 16) - 16);
    int stride = (int)st.range(1, 8);
    int x = mx + (int)st.range(0, (uint32_t)stride - 1);
    int y = my + (int)st.range(0, 7);
    set->min_x = mx;
    set->min_y = my;
    set->tile_row_stride = stride;
    set->frame_stamp = (uint32_t)st.range(1, 0x7ffffff);
    set->vb = vb;
    for (int k = 0; k < 9; k++)
        set->sub_idx[k] = (int32_t)st.range(0, 19);

    // stamps on the records this tile reaches: half "already this frame" (skip path of
    // both the inline blocks and 0x0045efd0), half not
    int t = (y - my) * stride + (x - mx);
    for (int k = 0; k < 9; k++) {
        uint8_t *v = vb + ((uint32_t)(2 * t) << 5) + ((uint32_t)set->sub_idx[k] << 5);
        *(uint32_t *)(v + 0x18) = st.range(0, 1) ? set->frame_stamp : (uint32_t)st.rand();
    }

    // fog object (CFogTableManager, sky.h): gate +0x10/+0x1c = 0, mode 0..3, color
    // table fog+0x40..fog+0x1bc (the 0..0x5f clamp in 0x0045eec0/0x0045efd0 stays inside)
    int *fog = (int *)g_FogTableManager_5be600;
    fog[0] = (int)st.range(0, 3);
    fog[4] = 0;
    fog[7] = 0;
    for (int i = 16; i < 112; i++)
        fog[i] = (int)st.rand();

    // screen mapping + clamp state (.data globals, seeded identically on both sides)
    g_GroundXScale = st_world_draw_float(st);   // X scale
    g_GroundXBias = st_world_draw_float(st);   // X bias
    g_GroundYScale = st_world_draw_float(st);   // Y scale
    g_GroundYBias = st_world_draw_float(st);   // Y bias
    g_GroundClampMinY = st_world_draw_float(st);   // clamp min Y
    g_GroundClampFlag = (int32_t)st.range(0, 1); // clamp flag
    float *ofs = g_GroundSubVertOfs;              // 9 (X,Z) offset pairs
    for (int i = 0; i < 18; i++)
        ofs[i] = st_world_draw_float(st);

    st.call<GroundTile_TransformSubTiles_t>(cell, x, y, (int)st.range(0, 4), m, set);
}

// ---- chunk 5 (PREP P063g..P063j, reply M063_reply_s3) ----

// 0x0045d240 GroundTileMap_InitSubTileOffsetsAndUVTable: the six constants at
// 0x0053c168..0x0053c194 are READ-ONLY .rdata (a fill faults), so they keep their real
// values; the two result tables (0x005ac068 9 pairs, 0x005ac0b0 64 cells of 8 floats)
// are pre-filled with garbage and compared through .data.
typedef void(__attribute__((cdecl)) *GroundTileMap_InitSubTileOffsetsAndUVTable_t)(void);
RE_SELFTEST(0x0045d240, "GroundTileMap_InitSubTileOffsetsAndUVTable", 10)
{
    st.fill(g_GroundSubVertOfs, 9 * 8);
    st.fill(g_GroundTileUV, 0x800);
    st.call<GroundTileMap_InitSubTileOffsetsAndUVTable_t>();
}

// 0x0045b350 WorldEditor_RenderWaypointNavGraph: nav-object view of CEditorPlacedObject
// (component.h) limited to the slots this renderer touches.
struct StNavObject {
    uint8_t pad_00[0x38];
    int32_t draw_x;              // +0x38 drawPos38[0]
    int32_t draw_z;              // +0x3c drawPos38[1]
    uint8_t pad_40[8];
    uint8_t flags;               // +0x48 bit0 = selected
    uint8_t pad_49[0xa7];        // ..+0x14f (struct ends at 0x1f0? no: 0x49+0xa7 = 0x150)
};
static_assert(offsetof(StNavObject, draw_x) == 0x38, "st nav draw_x");
static_assert(offsetof(StNavObject, draw_z) == 0x3c, "st nav draw_z");
static_assert(offsetof(StNavObject, flags) == 0x48, "st nav flags");

typedef void(__attribute__((fastcall)) *StDrawLineFn)(int x0, int z0, int x1, int z1,
                                                      int color, const void *tag);
typedef void(__attribute__((fastcall)) *StRenderTextFn)(int one, int edxColor, int x, int z,
                                                        const char *text, const void *tag);

static uint32_t *g_st5b350_log;
static uint32_t g_st5b350_count;

static void __attribute__((fastcall)) St5b350_DrawLine(
    int x0, int z0, int x1, int z1, int color, const void *tag)
{
    if (g_st5b350_log && g_st5b350_count + 6 <= 256) {
        g_st5b350_log[g_st5b350_count++] = (uint32_t)x0;
        g_st5b350_log[g_st5b350_count++] = (uint32_t)z0;
        g_st5b350_log[g_st5b350_count++] = (uint32_t)x1;
        g_st5b350_log[g_st5b350_count++] = (uint32_t)z1;
        g_st5b350_log[g_st5b350_count++] = (uint32_t)color;
        g_st5b350_log[g_st5b350_count++] = (uint32_t)(uintptr_t)tag;
    }
}

static void __attribute__((fastcall)) St5b350_RenderText(
    int one, int edxColor, int x, int z, const char *text, const void *tag)
{
    if (g_st5b350_log && g_st5b350_count + 6 <= 256) {
        uint32_t textHash = 0;
        if (text) {
            while (*text)
                textHash = textHash * 33u + (uint8_t)*text++;
        }
        g_st5b350_log[g_st5b350_count++] = (uint32_t)one;
        g_st5b350_log[g_st5b350_count++] = (uint32_t)edxColor;
        g_st5b350_log[g_st5b350_count++] = (uint32_t)x;
        g_st5b350_log[g_st5b350_count++] = (uint32_t)z;
        g_st5b350_log[g_st5b350_count++] = textHash;
        g_st5b350_log[g_st5b350_count++] = (uint32_t)(uintptr_t)tag;
    }
}

typedef void(__cdecl *WorldEditor_RenderWaypointNavGraph_t)(void);
RE_SELFTEST(0x0045b350, "WorldEditor_RenderWaypointNavGraph", 200)
{
    int32_t n = (int32_t)st.range(0, 6);
    uint8_t *hopTable = (uint8_t *)st.buf(0, 64);            // n <= 6 -> n*n <= 36
    StNavObject **ptrs = (StNavObject **)st.buf(1, 8 * sizeof(StNavObject *));
    StNavObject *objs = (StNavObject *)st.buf(2, 8 * sizeof(StNavObject));
    g_st5b350_log = (uint32_t *)st.buf(3, 256 * sizeof(uint32_t));
    g_st5b350_count = 0;

    st.fill(objs, 8 * sizeof(StNavObject));
    for (int32_t i = 0; i < 8; ++i) {
        ptrs[i] = &objs[i];
        if (st.range(0, 2) == 0)          // half selected / half not (phases 1 and 2)
            objs[i].flags &= (uint8_t)~1u;
    }

    // Acyclic hop table so every phase-1 route walk terminates: row dst, column src;
    // value == src means "no route", value == dst means a direct hop, otherwise an
    // intermediate strictly between src and dst.
    for (int32_t dst = 0; dst < n; ++dst) {
        for (int32_t src = 0; src < n; ++src) {
            if (src == dst) {
                hopTable[dst * n + src] = (uint8_t)src;
            } else if (src < dst) {
                uint32_t mode = st.range(0, 2);
                if (mode == 0)
                    hopTable[dst * n + src] = (uint8_t)src;
                else if (mode == 1)
                    hopTable[dst * n + src] = (uint8_t)dst;
                else
                    hopTable[dst * n + src] = (uint8_t)st.range((uint32_t)(src + 1),
                                                                (uint32_t)dst);
            } else {
                hopTable[dst * n + src] = (uint8_t)dst;
            }
        }
    }

    g_NavNextHop_58a018 = (st.range(0, 7) == 0) ? NULL : hopTable;
    g_NavWaypointObjs_58a028 = (CEditorPlacedObject **)ptrs;
    g_NavCount_58be1c = (st.range(0, 9) == 0) ? -1 : n;
    g_NavFlag = (st.range(0, 7) == 0) ? 0 : (int32_t)st.range(1, 3);
    g_nWaypointDisplayMode_58a030 = (st.range(0, 7) == 0) ? (int32_t)st.range(0, 3) : 2;
    g_uColor6_57695d = (uint8_t)st.range(0, 255);
    g_DrawLine = (DrawLineFn)St5b350_DrawLine;
    g_pfnDrawText_5b3fb0 = (DrawText2DFn)St5b350_RenderText;

    st.call<WorldEditor_RenderWaypointNavGraph_t>();
    st.ret(g_st5b350_count);
}

// 0x0045b960 WorldEditor_RenderCursorPathToSelectedWaypoint: the draw stubs hash every
// argument into 0x0058be24 (compared through .data). The blocker array stays NULL, so the
// LOS test always reports "clear"; the transform/vtable path is verified with the asm of
// the twin block in 0x0045ac50 instead.
static void __attribute__((fastcall)) St5b960_DrawLine(
    int x0, int z0, int x1, int z1, int color, const void *tag)
{
    uint32_t h = g_n_58be24;
    h = (h * 1664525u + (uint32_t)x0) ^ (uint32_t)z0;
    h = (h * 1664525u + (uint32_t)x1) ^ (uint32_t)z1;
    h = (h * 1664525u + (uint32_t)color) ^ (uint32_t)(uintptr_t)tag;
    g_n_58be24 = h;
}

static void __attribute__((fastcall)) St5b960_RenderText(
    int one, int color, int x, int z, const char *text, const void *tag)
{
    uint32_t h = g_n_58be24;
    h = (h * 1664525u + (uint32_t)one) ^ (uint32_t)color;
    h = (h * 1664525u + (uint32_t)x) ^ (uint32_t)z;
    h = (h * 1664525u + (uint32_t)(uint8_t)text[0]) ^ (uint32_t)(uintptr_t)tag;
    g_n_58be24 = h;
}

typedef void(__cdecl *WorldEditor_RenderCursorPathToSelectedWaypoint_t)(void);
RE_SELFTEST(0x0045b960, "WorldEditor_RenderCursorPathToSelectedWaypoint", 200)
{
    if (st.range(0, 7) == 0) {                  // gate: hop table NULL
        g_NavNextHop_58a018 = NULL;
        st.call<WorldEditor_RenderCursorPathToSelectedWaypoint_t>();
        return;
    }

    int32_t n = (int32_t)st.range(0, 12);
    uint8_t *hop = (uint8_t *)st.buf(0, 16 * 16);
    float *dist = (float *)st.buf(1, 16 * 16 * sizeof(float));
    void **wp_ptrs = (void **)st.buf(2, 16 * sizeof(void *));
    uint8_t *wp_objs = (uint8_t *)st.buf(3, 16 * 0xf0);
    st.fill(wp_objs, (size_t)n * 0xf0);

    for (int32_t i = 0; i < n; i++) {
        uint8_t *o = wp_objs + i * 0xf0;
        wp_ptrs[i] = o;
        *(float *)(o + 0x14) = (float)((int32_t)st.range(0, 2000) - 1000) * 0.5f;
        *(float *)(o + 0x1c) = (float)((int32_t)st.range(0, 2000) - 1000) * 0.5f;
        *(void **)(o + 0x28) = NULL;
        *(int32_t *)(o + 0x38) = (int32_t)st.range(0, 640);
        *(int32_t *)(o + 0x3c) = (int32_t)st.range(0, 480);
        *(uint8_t *)(o + 0x48) = (uint8_t)st.range(0, 3);
    }

    // hop[dst*n + src] == src means "no route"; walking a row whose value is dst then
    // reads the diagonal (== itself) and terminates.
    for (int32_t dst = 0; dst < n; dst++) {
        for (int32_t src = 0; src < n; src++) {
            dist[dst * n + src] = (float)st.range(0, 1000) * 0.25f;
            if (src == dst || st.range(0, 3) == 0)
                hop[dst * n + src] = (uint8_t)src;
            else
                hop[dst * n + src] = (uint8_t)dst;
        }
    }

    g_NavNextHop_58a018 = hop;
    g_NavWaypointObjs_58a028 = (CEditorPlacedObject **)wp_ptrs;
    g_NavDistMatrix_58a0cc = dist;
    g_NavCount_58be1c = n;
    g_WE_CursorWorld_58be20[0] = (float)((int32_t)st.range(0, 2000) - 1000) * 0.5f;
    g_CursorZ = (float)((int32_t)st.range(0, 2000) - 1000) * 0.5f;
    g_DefaultWeatherCamY_589a84 = (float)((int32_t)st.range(0, 400) - 200) * 0.5f;
    g_uColor4_576959 = (uint8_t)st.range(1, 250);
    g_uColor7_57695b = (uint8_t)st.range(1, 250);
    g_uColor6_57695d = (uint8_t)st.range(1, 250);
    g_uColor5_57695f = (uint8_t)st.range(1, 250);
    g_CursorX_5b7874 = (int32_t)st.range(0, 640);
    g_CursorY_5b7878 = (int32_t)st.range(0, 480);
    g_pObstacleList_5b7540 = NULL;
    g_DrawLine = (DrawLineFn)St5b960_DrawLine;
    g_pfnDrawText_5b3fb0 = (DrawText2DFn)St5b960_RenderText;
    g_n_58be24 = 0;

    st.call<WorldEditor_RenderCursorPathToSelectedWaypoint_t>();
}

// ---- chunk 6 (PREP P063k + P063l, reply M063_reply_s4) ----
// 0x0045ce50 / 0x0045cf40 / 0x0045d100. 0x0045c4e0 is NOT TESTABLE: it walks the
// live editor layer lists (0x004578f0/0x00457930) over CEditorPlacedObject records,
// so its body was re-read against decomp/strat_all.asm instead (see RE_NOTES).

struct StWorld_ViewportDesc {
    uint32_t unk_00;
    uint32_t org_x;
    uint32_t org_y;
    uint32_t size_x;
    uint32_t size_y;
    uint32_t unk_14[6];
};
static_assert(sizeof(StWorld_ViewportDesc) == 0x2c, "st viewport 11 dwords");

struct StWorld_GroundCell {
    float x;                  // +0x00
    float z;                  // +0x04
    uint8_t active[4];        // +0x08..+0x0b
    uint8_t mask;             // +0x0c
    uint8_t unk_00d[3];       // +0x0d
};
static_assert(sizeof(StWorld_GroundCell) == 0x10, "st ground cell 0x10");
static_assert(offsetof(StWorld_GroundCell, active) == 0x08, "st cell active");
static_assert(offsetof(StWorld_GroundCell, mask) == 0x0c, "st cell mask");

struct StWorld_ColModel {                 // the object at collider+0x30
    uint8_t unk_000[0x154];
    int32_t categoryIdx;                  // +0x154: indexes the 28-byte records at 0x0058b194
};
static_assert(offsetof(StWorld_ColModel, categoryIdx) == 0x154, "st model categoryIdx");

struct StWorld_Collider {                 // array element (a pointer target)
    void **vtable;                        // +0x00, slot 5 (+0x14) = height query
    float bias;                           // +0x04 test-only payload for the mock
    uint8_t unk_008[0x28];                // +0x08..+0x2f
    StWorld_ColModel *model;              // +0x30
};
static_assert(sizeof(StWorld_Collider) == 0x34, "st collider 0x34");
static_assert(offsetof(StWorld_Collider, model) == 0x30, "st collider model");

struct StWorld_DynArray {                 // head of the array at 0x005b7540
    uint8_t *data;                        // +0x00
    int32_t count;                        // +0x04
    int32_t stride;                       // +0x08
};


static long double __attribute__((thiscall)) StWorld_MockHeight(
    StWorld_Collider *self, float x, float z)
{
    return (long double)(self->bias + x * 0.25f - z * 0.125f);
}

// 0x0045ce50: writes the two viewport copies 0x005ac8e0/0x005ac910 and the four
// projection globals 0x005ac8c0/0x005ac054/0x005ac948/0x005ac8c8, all compared
// through .data by the runner.
typedef void(__attribute__((thiscall)) *GroundTileMap_SetViewportTransform_t)(
    const StWorld_ViewportDesc *);
RE_SELFTEST(0x0045ce50, "GroundTileMap_SetViewportTransform", 300)
{
    StWorld_ViewportDesc *src = (StWorld_ViewportDesc *)st.buf(0, sizeof(StWorld_ViewportDesc));
    st.fill(src, sizeof(StWorld_ViewportDesc));
    if (st.range(0, 1)) {
        // the half that keeps the raw random dwords exercises the zero-extended
        // FILD path with values far outside a screen (up to 0xFFFFFFFF)
        src->org_x = (uint32_t)st.range(0, 1920);
        src->org_y = (uint32_t)st.range(0, 1080);
        src->size_x = (uint32_t)st.range(1, 1920);
        src->size_y = (uint32_t)st.range(1, 1080);
    }
    st.call<GroundTileMap_SetViewportTransform_t>(src);
}

// 0x0045cf40: nine sample heights per blocker; a quadrant byte is cleared when all
// four of its samples pass, then mask is rebuilt from the four bytes. The array is
// sometimes NULL (the count snapshot is 0 then) and a model with record type 2 is
// skipped; both sides share the mock, so the test pins the FCOMP polarity and the
// quadrant index sets against the original code.
typedef int(__attribute__((thiscall)) *GroundTileCell_MaskSubTilesUnderTerrain_t)(
    StWorld_GroundCell *, int, int);
RE_SELFTEST(0x0045cf40, "GroundTileCell_MaskSubTilesUnderTerrain", 300)
{
    StWorld_GroundCell *cell = (StWorld_GroundCell *)st.buf(0, sizeof(StWorld_GroundCell));
    st.fill(cell, sizeof(StWorld_GroundCell));
    cell->x = (float)((int32_t)st.range(0, 2000) - 1000) * 0.5f;
    cell->z = (float)((int32_t)st.range(0, 2000) - 1000) * 0.5f;
    for (int i = 0; i < 4; i++)
        cell->active[i] = (uint8_t)st.range(0, 2);

    void **vtbl = (void **)st.buf(1, 6 * sizeof(void *));
    vtbl[5] = (void *)&StWorld_MockHeight;

    StWorld_ColModel *models = (StWorld_ColModel *)st.buf(2, 4 * sizeof(StWorld_ColModel));
    StWorld_Collider *colliders = (StWorld_Collider *)st.buf(3, 4 * sizeof(StWorld_Collider));
    StWorld_Collider **ptrs = (StWorld_Collider **)st.buf(4, 4 * sizeof(StWorld_Collider *));
    StWorld_DynArray *arr = (StWorld_DynArray *)st.buf(5, sizeof(StWorld_DynArray));

    int32_t count = (int32_t)st.range(0, 4);
    for (int32_t i = 0; i < count; i++) {
        colliders[i].vtable = vtbl;
        colliders[i].bias = (float)((int32_t)st.range(0, 100) - 40) * 0.25f;
        if (st.range(0, 2) == 0) {
            colliders[i].model = NULL;
        } else {
            models[i].categoryIdx = i;
            g_TerrainFlagTab[i * 7] = (int32_t)st.range(0, 3);   // record[i].type
            colliders[i].model = &models[i];
        }
        ptrs[i] = &colliders[i];
    }

    arr->data = (uint8_t *)ptrs;
    arr->count = count;
    arr->stride = sizeof(StWorld_Collider *);
    g_pObstacleList_5b7540 = (st.range(0, 7) == 0) ? (CDynArray *)NULL : (CDynArray *)arr;

    st.ret(st.call<GroundTileCell_MaskSubTilesUnderTerrain_t>(cell, (int)st.rand(), (int)st.rand()));
}

// 0x0045d100: same fixture, but per sample it stops at the first blocker that
// passes and writes '?' + count into the quadrant bytes when the count is non-zero.
typedef int(__attribute__((thiscall)) *GroundTileCell_ComputeSubTileTerrainShadowIndex_t)(
    StWorld_GroundCell *, int, int);
RE_SELFTEST(0x0045d100, "GroundTileCell_ComputeSubTileTerrainShadowIndex", 300)
{
    StWorld_GroundCell *cell = (StWorld_GroundCell *)st.buf(0, sizeof(StWorld_GroundCell));
    st.fill(cell, sizeof(StWorld_GroundCell));
    cell->x = (float)((int32_t)st.range(0, 2000) - 1000) * 0.5f;
    cell->z = (float)((int32_t)st.range(0, 2000) - 1000) * 0.5f;

    void **vtbl = (void **)st.buf(1, 6 * sizeof(void *));
    vtbl[5] = (void *)&StWorld_MockHeight;

    StWorld_ColModel *models = (StWorld_ColModel *)st.buf(2, 4 * sizeof(StWorld_ColModel));
    StWorld_Collider *colliders = (StWorld_Collider *)st.buf(3, 4 * sizeof(StWorld_Collider));
    StWorld_Collider **ptrs = (StWorld_Collider **)st.buf(4, 4 * sizeof(StWorld_Collider *));
    StWorld_DynArray *arr = (StWorld_DynArray *)st.buf(5, sizeof(StWorld_DynArray));

    int32_t count = (int32_t)st.range(0, 4);
    for (int32_t i = 0; i < count; i++) {
        colliders[i].vtable = vtbl;
        colliders[i].bias = (float)((int32_t)st.range(0, 100) - 40) * 0.25f;
        if (st.range(0, 2) == 0) {
            colliders[i].model = NULL;
        } else {
            models[i].categoryIdx = i;
            g_TerrainFlagTab[i * 7] = (int32_t)st.range(0, 3);
            colliders[i].model = &models[i];
        }
        ptrs[i] = &colliders[i];
    }

    arr->data = (uint8_t *)ptrs;
    arr->count = count;
    arr->stride = sizeof(StWorld_Collider *);
    g_pObstacleList_5b7540 = (st.range(0, 7) == 0) ? (CDynArray *)NULL : (CDynArray *)arr;

    st.ret(st.call<GroundTileCell_ComputeSubTileTerrainShadowIndex_t>(cell, (int)st.rand(), (int)st.rand()));
}

// ===========================================================================
// I82 chunk 2 (reply M070): GraphicsEngine_LockBackAndZBuffers 0x004721b0 and
// GraphicsEngine_UnlockBackAndZBuffers 0x00472250.  The COM calls go to mock
// surfaces (st_mpsetup.cpp:212 pattern): buffer[0] -> "vtable" = buffer+1,
// Lock slot +0x64, Unlock slot +0x80 (asm 004721cd/0047225a).  The stubs log
// every observed argument into a compared st.buf() and write a random magic as
// lpSurface at desc+0x24 (globals.h:796 - the exe's own lock-desc block is the
// desc, so the g_BackBufferBits/g_ZBufferBits stores land in compared .data).
// NOT exercised: the hr != 0 paths (Fatal_ErrorBox + App_Shutdown would end
// the test process); the stubs always return DD_OK.

static uint32_t *st_gfx_log;
static uint32_t st_gfx_n;
static void *st_gfx_bb, *st_gfx_zb;
static uint32_t st_gfx_magic;
static uint32_t st_gfx_put(uint32_t v) { if (st_gfx_n < 64) st_gfx_log[st_gfx_n] = v; st_gfx_n++; return 0; }
static HRESULT __stdcall StGfx_Lock(void *surf, void *rect, void *desc, DWORD flags, void *resv)
{
    st_gfx_put(0x4c000000u | (surf == st_gfx_bb ? 0x11u : surf == st_gfx_zb ? 0x22u : 0x33u));
    st_gfx_put(flags);
    st_gfx_put(desc ? *(uint32_t *)desc : 0);          // dwSize at call time
    st_gfx_put(rect != 0 ? 1u : 0u);
    st_gfx_put(resv != 0 ? 1u : 0u);
    if (desc) *(uint32_t *)((uint8_t *)desc + 0x24) = st_gfx_magic;
    return 0;
}
static HRESULT __stdcall StGfx_Unlock(void *surf, void *p)
{
    st_gfx_put(0x55000000u | (surf == st_gfx_bb ? 0x11u : surf == st_gfx_zb ? 0x22u : 0x33u));
    st_gfx_put(p != 0 ? 1u : 0u);
    return 0;
}
static void st_gfx_surface(void **s, int unlockSlot)
{
    s[0] = (void *)(s + 1);                            // vtable right behind the object
    if (unlockSlot == 0) s[1 + 0x64 / 4] = (void *)&StGfx_Lock;
    else                 s[1 + 0x80 / 4] = (void *)&StGfx_Unlock;
}

RE_SELFTEST(0x004721b0, "GraphicsEngine_LockBackAndZBuffers", 200) {
    void **bb = (void **)st.buf(0, 0x100);             // [0x005fe234] back buffer
    void **zb = (void **)st.buf(1, 0x100);             // [0x005fe23c] z buffer
    st_gfx_log = (uint32_t *)st.buf(2, 64 * 4);
    st_gfx_n = 0;
    st_gfx_bb = bb; st_gfx_zb = zb;
    st_gfx_magic = st.rand();
    st_gfx_surface(bb, 0);
    st_gfx_surface(zb, 0);
    g_BackBufferSurface_5fe234 = (IDirectDrawSurface3 *)bb;
    g_ZBuffer = zb;
    st.ret(st.call<int (__cdecl *)()>());
    st.ret(st_gfx_n);
}

RE_SELFTEST(0x00472250, "GraphicsEngine_UnlockBackAndZBuffers", 200) {
    void **bb = (void **)st.buf(0, 0x100);
    void **zb = (void **)st.buf(1, 0x100);
    st_gfx_log = (uint32_t *)st.buf(2, 64 * 4);
    st_gfx_n = 0;
    st_gfx_bb = bb; st_gfx_zb = zb;
    st_gfx_surface(bb, 1);
    st_gfx_surface(zb, 1);
    g_BackBufferSurface_5fe234 = (IDirectDrawSurface3 *)bb;
    g_ZBuffer = zb;
    st.call<void (__cdecl *)()>();
    st.ret(st_gfx_n);
}

// ---- I82 chunk 4 (session 407): 0x00472e80 / 0x00473150 both draw every segment
// through CALL [0x005b3934] (targets 0x00473c80 / 0x00473d80, M071, un-rebuilt).
// The slot is pointed at a recording stub; the log records per call:
// the 16 matrix and 3 center CONTENT dwords (their addresses live on the function's
// stack, which differs between the two sides), the four angle/radius float bits,
// the colour BYTE only (the original stores a byte into a dword slot and pushes the
// dword: the upper 3 bytes are stale stack, not comparable) and the clip pointer
// (an st.buf address, identical on both sides).
static uint32_t *st_polar_log;
static uint32_t st_polar_n;
static const uint32_t ST_POLAR_CAP = 48000;
static void st_polar_put(uint32_t v)
{
    if (st_polar_n < ST_POLAR_CAP) st_polar_log[st_polar_n] = v;
    st_polar_n++;
}
static void st_polar_putf(float f)
{
    uint32_t b;
    memcpy(&b, &f, 4);
    st_polar_put(b);
}
static void __attribute__((fastcall)) StPolar_Line(
    const void *mat, const float *center, float a1, float r1, float a2, float r2,
    uint32_t color, const void *clip)
{
    const float *m = (const float *)mat;                        // 16 matrix floats
    const float *c = center;                                    // 3 centre floats
    for (int i = 0; i < 16; ++i) st_polar_putf(m[i]);
    for (int i = 0; i < 3; ++i) st_polar_putf(c[i]);
    st_polar_putf(a1); st_polar_putf(r1); st_polar_putf(a2); st_polar_putf(r2);
    st_polar_put(color & 0xFFu);                                // byte only: the
                                                                // original stores a byte
                                                                // into a dword slot and
                                                                // pushes the stale dword
    st_polar_put((uint32_t)(uintptr_t)clip);                    // an st.buf address
}
static void st_polar_globals(void)   // identical values on both sides
{
    g_pfnDrawHook_5b3934 = (uint32_t)(uintptr_t)&StPolar_Line;
}

RE_SELFTEST(0x00472e80, "CFortress_RenderBuildBoundaryAndHeadingArrow", 200) {
    uint8_t *fort = (uint8_t *)st.buf(0, 0x200);
    float *rad = (float *)st.buf(1, 0x40);
    void *clip = st.buf(2, 0x40);
    st_polar_log = (uint32_t *)st.buf(3, ST_POLAR_CAP * 4);
    st_polar_n = 0;
    for (int i = 0; i < 16; ++i) *(float *)(fort + 0x2c + i * 4) = st_world_draw_float(st);
    *rad = st_world_draw_float(st);                       // *[fort+0xc4] = base radius
    *(float **)(fort + 0xc4) = rad;
    for (int i = 0; i < 16; ++i)
        RE_GLOBAL(float, 0x005b7598 + (unsigned)i * 4u) = st_world_draw_float(st); // g_ViewProjMatrix
    g_BuildBoundaryPadding_5b6d70 = st_world_draw_float(st);   // build-boundary padding
    g_DebugDraw = (int32_t)st.range(0, 1); // software / D3D matrix path
    g_uColor_57697a = (uint8_t)st.range(1, 250);
    g_uColor7_57695b = (uint8_t)st.range(1, 250);
    st_polar_globals();
    st.call<void (__attribute__((fastcall)) *)(void *, const void *)>(fort, clip);
    st.ret(st_polar_n);   // exact call count: 15 when the stub is reached
}

// M144-47 (row 0x00473150): the four step-count conversions go through
// __ftol (0x005283d0: 64-bit FISTP, low dword 0 for NaN/Inf/out-of-int32);
// the C side now uses x87_ftol at ALL four sites (the solid-path site
// 0x0047339d was a raw (int) cast -> INT_MIN: rows 10/11 drive +Inf/NaN
// totals through it and would diverge). Rows 10/11 pin
// g_bUnitPlacementValid = 1; the recorded draw angles may carry Inf/NaN
// bits - both engines compute them with the same x87 chains.
RE_SELFTEST(0x00473150, "UnitDef_RenderFiringArcPreview", 200) {
    float *def = (float *)st.buf(0, 0x400);
    float *mat = (float *)st.buf(1, 0x40);
    void *clip = st.buf(2, 0x10);
    st_polar_log = (uint32_t *)st.buf(3, ST_POLAR_CAP * 4);
    st_polar_n = 0;
    for (int i = 0; i < 0x400 / 4; ++i)
        def[i] = (float)((int32_t)st.range(0, 40000) - 20000) / 100.0f;
    // Scenario table (tl1, tl2, base, halfArc, minR, maxR, def1fc) cycling over
    // the case index: the arc-preview gates decide wide/narrow, solid/dashed and
    // the three ftol step counts, so random def dwords would hit the same few
    // paths again and again. Rows 0..9 stay finite (the ftol conversions cannot
    // overflow); rows 10/11 drive +Inf/NaN through the solid-path ftol.
    int sc = 0;
    {
        static const float S[12][7] = {
            { 1, 2, 0.5f, 4.0f, 1, 10, 0.5f },    // 0 wide + dashed
            { 1, 2, 0.5f, 4.0f, 1, 10, 2.0f },    // 1 wide + solid
            { 2.f, 1.f, 0.5f, 1.0f, 1, 10, 0.5f },        // 2 narrow, end>start
            { 0.0f, 2.f, 0.5f, 1.0f, 1, 30, 0.5f },       // 3 narrow tl1 == 0
            { 23.f, 132.27f, -163.94f, 1.0f, -135.51f, -183.03f, 164.96f },
                                                          // 4 end<start: the
                                                          // original draws nothing
            { 5.f, 1.f, 0.5f, -0.25f, 1, 30, 2.0f },      // 5 NEG halfArc, solid
            { 1, 2, 0.f, 0.0f, 1, 10, 0.5f },             // 6 halfArc == 0 return
            { 1, 2, 0.f, 3.14f, 1, 10, 0.5f },            // 7 halfArc == 3.14 wide
            { 2.f, 1.f, 0.5f, 0.25f, 1, 30, 0.5f },       // 8 radSteps ftol -> 0
            { 2.f, 1.f, 0.5f, 0.25f, 1, 120, 0.5f },      // 9 radSteps == 3 loop
            { __builtin_inff(), 0.f, 0.f, 1.0f, 1.f, 10.f, 2.0f },
                                                          // 10 M144-47: total = +Inf:
                                                          // 0047339d ftol -> 0
            { __builtin_inff(), __builtin_inff(), 0.f, 1.0f, 1.f, 10.f, 2.0f },
                                                          // 11 M144-47: end-start =
                                                          // Inf-Inf = NaN
        };
        sc = (int)st.range(0, 11);
        *(float *)((uint8_t *)def + 0x1c8) = S[sc][0];
        *(float *)((uint8_t *)def + 0x1d0) = S[sc][1];
        *(float *)((uint8_t *)def + 0x1bc) = S[sc][2];
        *(float *)((uint8_t *)def + 0x1d8) = S[sc][3];
        *(float *)((uint8_t *)def + 0x1e8) = S[sc][4];
        *(float *)((uint8_t *)def + 0x1f4) = S[sc][5];
        *(float *)((uint8_t *)def + 0x1fc) = S[sc][6];
    }
    for (int i = 0; i < 16; ++i) mat[i] = st_world_draw_float(st);
    g_bUnitPlacementValid_5bda74 = (sc >= 10) ? 1 : (int32_t)st.range(0, 1);
    g_uColor6_57695d = (uint8_t)st.range(1, 250);
    st_polar_globals();
    st.call<void (__attribute__((fastcall)) *)(const void *, const void *, const void *)>(
        mat, def, clip);
    st.ret(st_polar_n);
}

// ===========================================================================
// ---- I82 chunk 5 (session 408) ----

// 0x004735e0: three fixed polar segments; the footprint tables (int16 offsets at
// 0x00576740, hex-pair records at 0x00548679) are real exe .rdata read identically
// by both sides; shapeIdx kept in [0,24] so the offsets stay inside the table.
// g_HexGridScale finite (the baseRad -> outer chain has no ftol, but keep it sane).
RE_SELFTEST(0x004735e0, "UnitDef_RenderFootprintOrientationArrow", 200) {
    float *mat = (float *)st.buf(0, 0x40);
    uint8_t *def = (uint8_t *)st.buf(1, 0x40);
    void *clip = st.buf(2, 0x10);
    st_polar_log = (uint32_t *)st.buf(3, ST_POLAR_CAP * 4);
    st_polar_n = 0;
    for (int i = 0; i < 16; ++i) mat[i] = st_world_draw_float(st);
    st.fill(def, 0x40);
    *(int16_t *)(def + 0x34) = (int16_t)st.range(0, 24);
    // M144-7 (row 0x004735e0): half the cases add a 2^-16 fraction so
    // minOffset*scale is NOT exact in 24 bits - the arm that makes the 1998
    // "FMUL 0.25 of the UNROUNDED 80-bit baseRad" (00473675) observable in the
    // recorded tipRad bits (an integer scale kept it exact on both sides).
    float scale = (float)st.range(1, 500);
    if (st.range(0, 1) == 1)
        scale += (float)st.range(1, 65535) * 0.0000152587890625f;
    g_HexGridScale_5b6d68 = scale;                          // g_HexGridScale
    g_uColor7_57695b = (uint8_t)st.range(1, 250);    // arrow colour byte
    st_polar_globals();
    st.call<void (__attribute__((fastcall)) *)(const void *, const void *, const void *)>(
        mat, def, clip);
    st.ret(st_polar_n);   // exactly 3 when nothing early-returns
}

// Draw2D_OutlineRect 0x00473e60 / Draw2D_FillRect 0x004740c0 go through the
// [0x005b3a40]/[0x005b3898] slots; recording stubs installed there. The original
// forwards the FULL caller colour dword (upper 3 bytes stale stack) - the stub
// records the BYTE only (407 rule).
static uint32_t *st_d2_log;
static uint32_t st_d2_n;
static void st_d2_put(uint32_t v) { if (st_d2_n < 512) st_d2_log[st_d2_n] = v; st_d2_n++; }
static void __attribute__((fastcall)) St2D_HLine(int32_t x, int32_t width, int32_t y,
                                                 uint32_t color, const void *clip)
{
    st_d2_put(0x484c0001u);
    st_d2_put((uint32_t)x); st_d2_put((uint32_t)width); st_d2_put((uint32_t)y);
    st_d2_put(color & 0xFFu); st_d2_put((uint32_t)(uintptr_t)clip);
}
static void __attribute__((fastcall)) St2D_VLine(int32_t x, int32_t y, int32_t height,
                                                 uint32_t color, const void *clip)
{
    st_d2_put(0x564c0001u);
    st_d2_put((uint32_t)x); st_d2_put((uint32_t)y); st_d2_put((uint32_t)height);
    st_d2_put(color & 0xFFu); st_d2_put((uint32_t)(uintptr_t)clip);
}
static void st_d2_globals(void)
{
    g_pfnDrawHLine = (DrawHLineFn)&St2D_HLine;
    g_pfnDrawVLine = (DrawVLineFn)&St2D_VLine;
    st_d2_n = 0;
}

RE_SELFTEST(0x00473e60, "Draw2D_OutlineRect", 200) {
    RECT *clip = (RECT *)st.buf(0, 0x20);
    st_d2_log = (uint32_t *)st.buf(1, 512 * 4);
    clip->left = (int32_t)((int32_t)st.range(0, 200) - 100); clip->top = (int32_t)((int32_t)st.range(0, 200) - 100);
    clip->right = clip->left + (int32_t)st.range(0, 200);
    clip->bottom = clip->top + (int32_t)st.range(0, 200);
    int32_t x = (int32_t)((int32_t)st.range(0, 2000) - 1000), y = (int32_t)((int32_t)st.range(0, 2000) - 1000);
    int32_t w = (int32_t)((int32_t)st.range(0, 15) - 3), h = (int32_t)((int32_t)st.range(0, 11) - 3);
    uint8_t color = (uint8_t)st.rand();
    st_d2_globals();
    st.call<void (__attribute__((fastcall)) *)(int32_t, int32_t, int32_t, int32_t,
                                               uint8_t, const RECT *)>(x, y, w, h, color, clip);
    st.ret(st_d2_n);
}

// 0x00473ee0 Draw2D_HLine8Bit (M142l-1 gap-LAB): solid 8-bit H fill into the
// pinned back-buffer view + row table; x/w/y straddle the clip in all dirs.
RE_SELFTEST(0x00473ee0, "Draw2D_HLine8Bit", 300) {
    const int SW = 256, SH = 64;
    uint8_t *surf = (uint8_t *)st.buf(0, SW * SH);
    st.fill(surf, SW * SH);
    int32_t *rowTab = (int32_t *)st.buf(1, SH * 4);
    for (int i = 0; i < SH; ++i) rowTab[i] = i * SW;
    RECT *clip = (RECT *)st.buf(2, 0x20);
    clip->left = (int32_t)st.range(10, 50);
    clip->right = (int32_t)st.range(150, 240);
    clip->top = (int32_t)st.range(5, 20);
    clip->bottom = (int32_t)st.range(30, 60);
    g_BackBufferBits = (uint32_t)(uintptr_t)surf;
    g_RowStartTable_5b9a38 = rowTab;
    int32_t x = (int32_t)st.range(0, SW) - 10;
    int32_t w = (int32_t)((int32_t)st.range(0, (SW + 20) + 5) - 5);
    int32_t y = (st.range(0, 3) == 0) ? (int32_t)st.range(0, SH - 1)
                                      : (int32_t)st.range((uint32_t)clip->top,
                                                          (uint32_t)clip->bottom - 1u);
    st.call<void (__attribute__((fastcall)) *)(int32_t, int32_t, int32_t, uint32_t,
                                               const RECT *)>(x, w, y, st.rand(), clip);
}

// 0x00473f50 Draw2D_HLine16Bit (M142l-1): same frame, 16-bit surface
// (dst = 2*(rowTab[y]+x)); colour index reaches 0x1ff to arm the AND 0xff.
RE_SELFTEST(0x00473f50, "Draw2D_HLine16Bit", 300) {
    const int KW = 256, KH = 64;
    uint16_t *surf = (uint16_t *)st.buf(0, KW * KH * 2);
    st.fill(surf, KW * KH * 2);
    int32_t *rowTab = (int32_t *)st.buf(1, KH * 4);
    for (int i = 0; i < KH; ++i) rowTab[i] = i * KW;
    RECT *clip = (RECT *)st.buf(2, 0x20);
    clip->left = (int32_t)st.range(10, 50);
    clip->right = (int32_t)st.range(150, 240);
    clip->top = (int32_t)st.range(5, 20);
    clip->bottom = (int32_t)st.range(30, 60);
    g_BackBufferBits = (uint32_t)(uintptr_t)surf;
    g_RowStartTable_5b9a38 = rowTab;
    int32_t x = (int32_t)st.range(0, KW) - 10;
    int32_t w = (int32_t)((int32_t)st.range(0, (KW + 20) + 5) - 5);
    int32_t y = (st.range(0, 3) == 0) ? (int32_t)st.range(0, KH - 1)
                                      : (int32_t)st.range((uint32_t)clip->top,
                                                          (uint32_t)clip->bottom - 1u);
    st.call<void (__attribute__((fastcall)) *)(int32_t, int32_t, int32_t, uint32_t,
                                               const RECT *)>(x, w, y, st.range(0, 0x1ff), clip);
}

// 0x00474040 Draw2D_VLine16Bit (M142l-1): 16-bit V line, palette WORD from
// the original 0x005b3fb8 table (read-only for both sides); row advance uses
// g_FrameWidth_5b3f90 RE-READ each row - randomised, surface kept taller so
// the stride walk stays inside st.buf(0).
RE_SELFTEST(0x00474040, "Draw2D_VLine16Bit", 300) {
    const int KW = 192, KH = 96;
    uint16_t *surf = (uint16_t *)st.buf(0, KW * 192 * 2);
    st.fill(surf, KW * 192 * 2);
    int32_t *rowTab = (int32_t *)st.buf(1, KH * 4);
    for (int i = 0; i < KH; ++i) rowTab[i] = i * KW;
    RECT *clip = (RECT *)st.buf(2, 0x20);
    clip->left = (int32_t)st.range(10, 50);
    clip->right = (int32_t)st.range(120, 180);
    clip->top = (int32_t)st.range(5, 20);
    clip->bottom = (int32_t)st.range(30, 90);
    g_BackBufferBits = (uint32_t)(uintptr_t)surf;
    g_RowStartTable_5b9a38 = rowTab;
    g_FrameWidth_5b3f90 = (int32_t)st.range(1, 30);
    int32_t x = (int32_t)st.range(0, KW) - 10;
    int32_t y = (st.range(0, 3) == 0) ? (int32_t)st.range(0, KH - 1)
                                      : (int32_t)st.range((uint32_t)clip->top,
                                                          (uint32_t)clip->bottom - 1u);
    int32_t h = (int32_t)((int32_t)st.range(0, (KH + 20) + 5) - 5);
    st.call<void (__attribute__((fastcall)) *)(int32_t, int32_t, int32_t, uint32_t,
                                               const RECT *)>(x, y, h, st.range(0, 0x1ff), clip);
}

RE_SELFTEST(0x004740c0, "Draw2D_FillRect", 200) {
    RECT *clip = (RECT *)st.buf(0, 0x20);
    st_d2_log = (uint32_t *)st.buf(1, 512 * 4);
    clip->left = (int32_t)((int32_t)st.range(0, 200) - 100); clip->top = (int32_t)((int32_t)st.range(0, 200) - 100);
    clip->right = clip->left + (int32_t)st.range(0, 200);
    clip->bottom = clip->top + (int32_t)st.range(0, 200);
    int32_t x = (int32_t)((int32_t)st.range(0, 2000) - 1000), y = (int32_t)((int32_t)st.range(0, 2000) - 1000);
    int32_t w = (int32_t)((int32_t)st.range(0, 15) - 3), h = (int32_t)((int32_t)st.range(0, 11) - 3);
    uint8_t color = (uint8_t)st.rand();
    st_d2_globals();
    st.call<void (__attribute__((fastcall)) *)(int32_t, int32_t, int32_t, int32_t,
                                               uint8_t, const RECT *)>(x, y, w, h, color, clip);
    st.ret(st_d2_n);
}

// 0x00473fd0 paints into a seeded back buffer (same globals the bitmap_font and
// projectile tests seed: g_BackBufferBits 0x005b8a08, g_RowStartTable 0x005b9a38,
// g_SurfacePitch 0x005b3f90). clip/coords chosen so every painted byte stays inside
// the st.buf frame; the painted bytes are compared as memory diff.
RE_SELFTEST(0x00473fd0, "Draw2D_VLine8Bit", 200) {
    uint8_t *fb = (uint8_t *)st.buf(0, 0x8000);
    st.fill(fb, 0x8000);
    int32_t *rowTab = (int32_t *)st.buf(1, 128 * 4);
    RECT *clip = (RECT *)st.buf(2, 0x20);
    int32_t pitch = (int32_t)st.range(1, 60);
    for (int i = 0; i < 128; ++i) rowTab[i] = i * pitch;
    clip->left = (int32_t)st.range(0, 60);
    clip->right = clip->left + (int32_t)st.range(0, 40);
    clip->top = (int32_t)st.range(0, 90);
    clip->bottom = clip->top + (int32_t)st.range(0, 30);
    g_FrameWidth_5b3f90 = pitch;
    g_RowStartTable_5b9a38 = rowTab;
    g_BackBufferBits = (uint32_t)(uintptr_t)fb;
    int32_t x = (int32_t)((int32_t)st.range(0, 140) - 20);
    int32_t y = (int32_t)((int32_t)st.range(0, 170) - 20);
    int32_t h = (int32_t)((int32_t)st.range(0, 60) - 20);
    uint8_t color = (uint8_t)st.rand();
    st.call<void (__attribute__((fastcall)) *)(int32_t, int32_t, int32_t, uint8_t,
                                               const RECT *)>(x, y, h, color, clip);
}

// 0x004736f0 runs on a synthetic component (0x00445190 Comp_UpdateScreenPos is
// neutralised by screenPosValid(+0x51c)=1 -> early return, st_component.cpp:34).
// All FTOL-driving values (angles, ranges) are finite and small: total <= ~70
// keeps arcSteps/dashedSteps/minSteps under ~500 and radSteps under 40; only
// gate-only slots (def+0x1fc) may be NaN. colourType forced 0..3 (the original
// default case leaves the byte slot uninitialised - not comparable). M144-47
// adds row 8: halfArc = NaN (004738ac C3 test returns; the old C guard let it
// through).
RE_SELFTEST(0x004736f0, "CFortressComponent_RenderActiveFiringArcAndShield", 200) {
    CFortressComponent *comp = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    uint8_t *def = (uint8_t *)st.buf(1, 0x240);
    uint8_t *obj144 = (uint8_t *)st.buf(2, 0x40);
    uint8_t *fort = (uint8_t *)st.buf(3, 0x300);
    uint8_t *cam = (uint8_t *)st.buf(4, 0x40);
    float *parent = (float *)st.buf(5, 0x40);
    st_polar_log = (uint32_t *)st.buf(6, ST_POLAR_CAP * 4);
    void *clip = st.buf(7, 0x10);
    st_polar_n = 0;
    st.fill(comp, sizeof(CFortressComponent));
    st.fill(def, 0x240);
    st.fill(fort, 0x300);
    st.fill(cam, 0x40);
    for (int i = 0; i < 16; ++i) parent[i] = st_world_draw_float(st);

    comp->screenPosValid = 1;                       // neutralise 0x00445190
    comp->i154 = (int32_t)st.range(0, 1);           // Euler+Mat4 vs matWorld/matScreen
    comp->def = (CComponentDef *)def;
    comp->obj_144 = obj144;
    comp->fortress = (CFortress *)fort;
    comp->parentMatrix = parent;
    obj144[0x34] = (uint8_t)st.range(0, 3);         // colourType 0..3
    *(uint32_t *)(fort + 0x2e0) = st.range(0, 1) ? 0x00100000u : 0u; // 0x4443d0 x1.2 flag

    // scenario table cycles the interesting gates
    static const float S[9][5] = {                  // halfArc, tl1, tl2, min, max
        { 4.0f,  1.0f, 2.0f, 1.0f, 10.0f },         // 0 wide
        { 1.0f,  2.0f, 1.0f, 1.0f, 10.0f },         // 1 narrow tl1 > 0
        { 1.0f,  0.0f, 2.0f, 1.0f, 30.0f },         // 2 narrow tl1 == 0
        { 1.0f, -2.0f, 1.0f, 1.0f, 30.0f },         // 3 narrow tl1 < 0
        { 0.0f,  1.0f, 1.0f, 1.0f, 10.0f },         // 4 halfArc == 0 -> return
        { 3.14f, 1.0f, 2.0f, 5.0f, 10.0f },         // 5 wide edge + radSteps ftol 0..
        { 0.25f, 2.0f, 1.0f, 7.0f, 7.0f },          // 6 radDiff == 0 -> radSteps 0
        { 2.0f,  3.0f, 1.0f, 1.0f, 120.0f },        // 7 long radial loop
        { __builtin_nanf(""), 1.0f, 1.0f, 1.0f, 10.0f },
                                                   // 8 M144-47: NaN halfArc ->
                                                   // 004738ac TEST AH,0x40 return
    };
    static const uint32_t F1FC[9] = { 0x3f000000u, 0x40000000u, 0x3f800000u, 0x7fc00000u,
                                      0x3f000000u, 0x40800000u, 0x00000000u, 0x40000000u,
                                      0x3f000000u };
    const int sc = (int)st.range(0, 8);
    *(float *)((uint8_t *)comp + 0x5a8) = S[sc][0]; // halfArc
    *(float *)((uint8_t *)comp + 0x5a0) = S[sc][1]; // turnLimit1
    *(float *)((uint8_t *)comp + 0x5a4) = S[sc][2]; // turnLimit2
    comp->minRange5b4 = S[sc][3];
    comp->maxRange5b8 = S[sc][4];                   // 0x004443d0 result
    memcpy(def + 0x1fc, &F1FC[sc], 4);              // dashed/solid + outerRad gate
    *(float *)(def + 0x44) = (float)st.range(1, 900) / 100.0f;   // nonzero divisor
    *(float *)(def + 0x1bc) = (float)((int32_t)st.range(0, 40) - 20) / 2.0f; // baseYaw +-10
    *(float *)((uint8_t *)comp + 0x158) = (float)st.range(1, 400) / 10.0f; // Euler scale num
    def[0x225] = (uint8_t)st.range(0, 1);           // sub-mode shield gate
    *(int32_t *)(cam + 0x30) = (int32_t)st.range(0, 1);          // buildSubMode30
    g_uColor6_57695d = (uint8_t)st.range(1, 250);
    g_uColor5_57695f = (uint8_t)st.range(1, 250);
    g_uColor7_57695b = (uint8_t)st.range(1, 250);
    g_uColor_57697a = (uint8_t)st.range(1, 250);
    g_DebugDraw = (int32_t)st.range(0, 2);   // g_DebugDraw
    g_pCameraController_5bde80 = (CCameraController *)cam;                        // g_pCamera_5bde80
    g_DefaultWeatherCamY_589a84 = (float)st.range(0, 400) / 4.0f; // weather cam Y
    for (int i = 0; i < 16; ++i)
        RE_GLOBAL(float, 0x005b7598 + (unsigned)i * 4u) = st_world_draw_float(st);
    st_polar_globals();
    st.call<void (__attribute__((fastcall)) *)(CFortressComponent *, const void *)>(
        comp, clip);
    st.ret(st_polar_n);
    // NOTE (408): the first run of this test caught two real C bugs - a
    // numeric (float)(uint32_t) cast at the def+0x1fc gates instead of a float
    // load, and reading "FSTP dword ptr" as the 8-byte form (maxRange is
    // SINGLE at S+0x18, not double). Keep the content checksum below: it
    // catches wrong ARG values, not just call counts.
    uint32_t ck = 0;
    for (uint32_t i = 0; i < st_polar_n && i < ST_POLAR_CAP; ++i)
        ck = ck * 31u + st_polar_log[i];
    st.ret(ck);                                    // polar log content checksum
}

// ===== I83 chunk 1 (M071 Draw2D, P071a-d prepared) =====

// 0x00474100 Draw2D_ProgressBar: draws ONLY through the [0x005b3a40] H-line
// slot -> the st_d2 recording stubs above make it testable (the prep's "NOT
// TESTABLE: callback NULL" does not hold with this pattern). HUD layout
// pointer [0x005b6e10] seeded so its first int is 0x140 (320 mode, table
// 0x00556638 indexed by fillAmount - entries 0..12 verified with Ghidra
// read_memory this session) or something else (12-wide bar, raw fill).
// colourScheme restricted to 0..3 (the jump table's default path is not
// established; 408 pattern). Colour recorded as BYTE (407 rule).
RE_SELFTEST(0x00474100, "Draw2D_ProgressBar", 200) {
    RECT *clip = (RECT *)st.buf(0, 0x20);
    st_d2_log = (uint32_t *)st.buf(1, 512 * 4);
    uint32_t *layout = (uint32_t *)st.buf(3, 0x10);
    const int is320 = (int)st.range(0, 1);
    layout[0] = is320 ? 0x140u : 0x280u;
    g_pHudLayout_5b6e10 = (uint8_t *)layout;         // g_pHudLayout_5b6e10
    clip->left = (int32_t)((int32_t)st.range(0, 200) - 100); clip->top = (int32_t)((int32_t)st.range(0, 200) - 100);
    clip->right = clip->left + (int32_t)st.range(0, 200);
    clip->bottom = clip->top + (int32_t)st.range(0, 200);
    int32_t x = (int32_t)((int32_t)st.range(0, 1000) - 500), y = (int32_t)((int32_t)st.range(0, 1000) - 500);
    int32_t fill = is320 ? (int32_t)st.range(0, 12) : (int32_t)((int32_t)st.range(0, 18) - 3);
    uint32_t scheme = st.range(0, 3);
    int32_t h = (int32_t)((int32_t)st.range(0, 8) - 2);
    st_d2_globals();
    st.call<void (__attribute__((fastcall)) *)(int32_t, int32_t, int32_t, uint32_t,
                                               int32_t, const RECT *)>(x, y, fill, scheme, h, clip);
    st.ret(st_d2_n);
}

// 0x00474230 Draw2D_DarkenHLine8Bit: 8-bit surface (g_BackBufferBits
// 0x005b8a08 + g_RowStartTable 0x005b9a38 byte offsets), darken via the
// g_ShadowDarkenLUT8 bytes at 0x005b3938 (NOT seeded: both sides read the same
// .data). clip/coords chosen so every byte stays inside the st.buf surface.
RE_SELFTEST(0x00474230, "Draw2D_DarkenHLine8Bit", 300) {
    const int SW = 256, SH = 64;
    uint8_t *surf = (uint8_t *)st.buf(0, SW * SH);
    st.fill(surf, SW * SH);
    int32_t *rowTab = (int32_t *)st.buf(1, SH * 4);
    for (int i = 0; i < SH; ++i) rowTab[i] = i * SW;
    RECT *clip = (RECT *)st.buf(2, 0x20);
    clip->left = (int32_t)st.range(10, 50);
    clip->right = (int32_t)st.range(150, 240);
    clip->top = (int32_t)st.range(5, 20);
    clip->bottom = (int32_t)st.range(30, 60);
    g_BackBufferBits = (uint32_t)(uintptr_t)surf;
    g_RowStartTable_5b9a38 = rowTab;
    int32_t x = (int32_t)st.range(0, SW) - 10;
    int32_t w = (int32_t)st.range(0, SW);
    int32_t y = (int32_t)st.range(0, SH) - 5;
    st.call<void (__attribute__((fastcall)) *)(int32_t, int32_t, int32_t,
                                               const RECT *)>(x, w, y, clip);
}

// 0x00474290 Draw2D_DarkenHLine16Bit: same clip frame, 16-bit surface, row
// offsets scaled by 2, mask global 0x005b3a38 randomised.
RE_SELFTEST(0x00474290, "Draw2D_DarkenHLine16Bit", 300) {
    const int KW = 128, KH = 128;
    RECT *clip = (RECT *)st.buf(0, 0x20);
    int32_t *rowTab = (int32_t *)st.buf(1, KH * 4);
    uint16_t *surf = (uint16_t *)st.buf(2, KW * KH * 2);
    st.fill(surf, KW * KH * 2);
    for (int i = 0; i < KH; ++i) rowTab[i] = i * KW;
    g_BackBufferBits = (uint32_t)(uintptr_t)surf;
    g_RowStartTable_5b9a38 = rowTab;
    g_Pal16Mask_5b3a38 = (uint16_t)st.rand();
    clip->left = (int32_t)st.range(0, 30);
    clip->right = clip->left + (int32_t)st.range(8, KW - 30);
    clip->top = (int32_t)st.range(0, 20);
    clip->bottom = clip->top + (int32_t)st.range(8, KH - 20);
    int32_t y = (st.range(0, 3) == 0) ? (int32_t)st.range(0, KH - 1)
                                      : (int32_t)st.range((uint32_t)clip->top,
                                                          (uint32_t)clip->bottom - 1u);
    int32_t x = (int32_t)st.range(0, KW + 20) - 10;
    int32_t w = (int32_t)st.range(0, KW + 20) - 10;
    st.call<void (__attribute__((fastcall)) *)(int32_t, int32_t, int32_t,
                                               const RECT *)>(x, w, y, clip);
}

// 0x00474300 Draw2D_DarkenVLine8Bit (M142l-1): *dst = g_ShadowDarkenLUT8[*dst]
// walking DOWN one column (stride g_FrameWidth_5b3f90 re-read, randomised);
// LUT 0x005b3938 is original bss read identically by both sides.
RE_SELFTEST(0x00474300, "Draw2D_DarkenVLine8Bit", 300) {
    const int SW = 256, SH = 64;
    uint8_t *surf = (uint8_t *)st.buf(0, SW * 160);
    st.fill(surf, SW * 160);
    int32_t *rowTab = (int32_t *)st.buf(1, SH * 4);
    for (int i = 0; i < SH; ++i) rowTab[i] = i * SW;
    RECT *clip = (RECT *)st.buf(2, 0x20);
    clip->left = (int32_t)st.range(10, 50);
    clip->right = (int32_t)st.range(150, 240);
    clip->top = (int32_t)st.range(5, 20);
    clip->bottom = (int32_t)st.range(30, 60);
    g_BackBufferBits = (uint32_t)(uintptr_t)surf;
    g_RowStartTable_5b9a38 = rowTab;
    g_FrameWidth_5b3f90 = (int32_t)st.range(1, 40);
    int32_t x = (int32_t)st.range(0, SW) - 10;
    int32_t y = (st.range(0, 3) == 0) ? (int32_t)st.range(0, SH - 1)
                                      : (int32_t)st.range((uint32_t)clip->top,
                                                          (uint32_t)clip->bottom - 1u);
    int32_t h = (int32_t)((int32_t)st.range(0, (SH + 20) + 5) - 5);
    st.call<void (__attribute__((fastcall)) *)(int32_t, int32_t, int32_t,
                                               const RECT *)>(x, y, h, clip);
}

// 0x00474370 Draw2D_DarkenVLine16Bit (M142l-1): the 16-bit-mode slot body,
// byte-wise (v>>1) & (mask>>1) with BYTE stride walk; mask randomised.
RE_SELFTEST(0x00474370, "Draw2D_DarkenVLine16Bit", 300) {
    const int SW = 256, SH = 64;
    uint8_t *surf = (uint8_t *)st.buf(0, SW * 160);
    st.fill(surf, SW * 160);
    int32_t *rowTab = (int32_t *)st.buf(1, SH * 4);
    for (int i = 0; i < SH; ++i) rowTab[i] = i * SW;
    RECT *clip = (RECT *)st.buf(2, 0x20);
    clip->left = (int32_t)st.range(10, 50);
    clip->right = (int32_t)st.range(150, 240);
    clip->top = (int32_t)st.range(5, 20);
    clip->bottom = (int32_t)st.range(30, 60);
    g_BackBufferBits = (uint32_t)(uintptr_t)surf;
    g_RowStartTable_5b9a38 = rowTab;
    g_FrameWidth_5b3f90 = (int32_t)st.range(1, 40);
    g_Pal16Mask_5b3a38 = (uint16_t)st.rand();
    int32_t x = (int32_t)st.range(0, SW) - 10;
    int32_t y = (st.range(0, 3) == 0) ? (int32_t)st.range(0, SH - 1)
                                      : (int32_t)st.range((uint32_t)clip->top,
                                                          (uint32_t)clip->bottom - 1u);
    int32_t h = (int32_t)((int32_t)st.range(0, (SH + 20) + 5) - 5);
    st.call<void (__attribute__((fastcall)) *)(int32_t, int32_t, int32_t,
                                               const RECT *)>(x, y, h, clip);
}

// 0x00474b50 Draw2D_ClippedLine8Bit: seeds the 8-bit surface + row table; the
// clip box floats at 0x005b3a70 and the 9x9 clip-function table at 0x00558a50
// are original code, unchanged by both sides. Endpoints cover inside/outside
// the box in all directions -> all 3x3 outcode combos reachable.
RE_SELFTEST(0x00474b50, "Draw2D_ClippedLine8Bit", 300) {
    const int W = 48, H = 48;
    uint8_t *surf = (uint8_t *)st.buf(0, W * H);
    st.fill(surf, W * H);
    int32_t *rowTab = (int32_t *)st.buf(1, H * 4);
    for (int i = 0; i < H; ++i) rowTab[i] = i * W;
    RECT *clip = (RECT *)st.buf(2, 0x20);
    clip->left = (int32_t)st.range(5, 12);
    clip->top = (int32_t)st.range(5, 12);
    clip->right = (int32_t)st.range(30, 42);
    clip->bottom = (int32_t)st.range(30, 42);
    g_BackBufferBits = (uint32_t)(uintptr_t)surf;
    g_RowStartTable_5b9a38 = rowTab;
    int32_t x1 = (int32_t)st.range(0, 50) - 5, y1 = (int32_t)st.range(0, 50) - 5;
    int32_t x2 = (int32_t)st.range(0, 50) - 5, y2 = (int32_t)st.range(0, 50) - 5;
    uint32_t color = st.rand();
    st.call<void (__attribute__((fastcall)) *)(int32_t, int32_t, int32_t, int32_t,
                                               uint32_t, const RECT *)>(x1, y1, x2, y2, color, clip);
}

// 0x004750c0 Draw2D_ZBufferedHLine8Bit: 8-bit surface + 16-bit Z buffer
// (g_ZBufferBits 0x005b7fe8 + row tab B 0x005bc4e8, word-scaled *2).
RE_SELFTEST(0x004750c0, "Draw2D_ZBufferedHLine8Bit", 300) {
    const int W = 32, H = 32;
    uint8_t *surf = (uint8_t *)st.buf(0, W * H);
    uint16_t *zbuf = (uint16_t *)st.buf(1, W * H * 2);
    int32_t *rowA = (int32_t *)st.buf(2, H * 4);
    int32_t *rowB = (int32_t *)st.buf(3, H * 4);
    st.fill(surf, W * H);
    st.fill(zbuf, W * H * 2);
    for (int i = 0; i < H; ++i) { rowA[i] = i * W; rowB[i] = i * W; }
    RECT *clip = (RECT *)st.buf(4, 0x20);
    clip->left = (int32_t)st.range(0, 8);
    clip->top = (int32_t)st.range(0, 8);
    clip->right = (int32_t)st.range(24, 32);
    clip->bottom = (int32_t)st.range(24, 32);
    g_BackBufferBits = (uint32_t)(uintptr_t)surf;
    g_RowStartTable_5b9a38 = rowA;
    g_ZBufferBits = (uint32_t)(uintptr_t)zbuf;
    g_pBuf_5bc4e8 = rowB;
    int32_t x = (int32_t)st.range(0, 36) - 5, w = (int32_t)st.range(0, 42) - 5;
    int32_t y = (int32_t)st.range(0, 36) - 2;
    uint16_t z = (uint16_t)st.rand();
    uint8_t color = (uint8_t)st.rand();
    st.call<void (__attribute__((fastcall)) *)(int32_t, int32_t, int32_t, uint16_t,
                                               uint8_t, const RECT *)>(x, w, y, z, color, clip);
}

// 0x004755b0 Draw2D_PutPixel8Bit (M142l-1): single byte store when x/y inside
// the clip; surface + row table pinned (same frame as ZBufferedHLine8Bit).
RE_SELFTEST(0x004755b0, "Draw2D_PutPixel8Bit", 300) {
    const int W = 32, H = 32;
    uint8_t *surf = (uint8_t *)st.buf(0, W * H);
    int32_t *rowA = (int32_t *)st.buf(1, H * 4);
    st.fill(surf, W * H);
    for (int i = 0; i < H; ++i) rowA[i] = i * W;
    RECT *clip = (RECT *)st.buf(2, 0x20);
    clip->left = (int32_t)st.range(0, 8);
    clip->top = (int32_t)st.range(0, 8);
    clip->right = (int32_t)st.range(24, 32);
    clip->bottom = (int32_t)st.range(24, 32);
    g_BackBufferBits = (uint32_t)(uintptr_t)surf;
    g_RowStartTable_5b9a38 = rowA;
    int32_t x = (int32_t)st.range(0, 36) - 5, y = (int32_t)st.range(0, 36) - 5;
    st.call<void (__attribute__((fastcall)) *)(int32_t, int32_t, uint32_t,
                                               const RECT *)>(x, y, st.rand(), clip);
}

// M145-36 palette helper for the 16-bit draw tests. g_Pal16Table_5b3fb8 is an ORIGINAL
// .bss array (globals.h:2673 "256 words; fonts start 0x5b41bc"), and the 1998 code reads
// it as a WORD index: asm.py of 0x004755f0 THIS session gives 00475612 `AND EAX,0xff`
// then 0047561a `MOV AX,word ptr [EAX*0x2 + 0x5b3fb8]`. In the harness that table reads
// as zeros, so every colour INDEX test stores the same constant 0 and the mask, the *2
// word stride and the lookup itself cannot be caught. Seed it per case (both sides draw
// the same random stream) and put the saved words back afterwards.
static uint16_t s_pal16_save[256];
static void st_pal16_save(void)
{
    memcpy(s_pal16_save, g_Pal16Table_5b3fb8, sizeof(s_pal16_save));
}
static void st_pal16_restore(void)
{
    memcpy(g_Pal16Table_5b3fb8, s_pal16_save, sizeof(s_pal16_save));
}
// 0x004755f0 Draw2D_PutPixel16Bit (M142l-1): palette WORD at 2*(row+x);
// index reaches 0x1ff to arm the AND 0xff. M145-36: the palette is randomised, so
// a wrong mask or a wrong stride changes the STORED WORD, not just its address.
RE_SELFTEST(0x004755f0, "Draw2D_PutPixel16Bit", 300) {
    const int W = 32, H = 32;
    uint16_t *surf = (uint16_t *)st.buf(0, W * H * 2);
    int32_t *rowA = (int32_t *)st.buf(1, H * 4);
    st.fill(surf, W * H * 2);
    for (int i = 0; i < H; ++i) rowA[i] = i * W;
    RECT *clip = (RECT *)st.buf(2, 0x20);
    clip->left = (int32_t)st.range(0, 8);
    clip->top = (int32_t)st.range(0, 8);
    clip->right = (int32_t)st.range(24, 32);
    clip->bottom = (int32_t)st.range(24, 32);
    g_BackBufferBits = (uint32_t)(uintptr_t)surf;
    g_RowStartTable_5b9a38 = rowA;
    int32_t x = (int32_t)st.range(0, 36) - 5, y = (int32_t)st.range(0, 36) - 5;
    uint32_t idx = st.range(0, 0x1ff);
    st_pal16_save();
    for (int i = 0; i < 256; ++i) g_Pal16Table_5b3fb8[i] = (uint16_t)st.rand();
    st.call<void (__attribute__((fastcall)) *)(int32_t, int32_t, uint32_t,
                                               const RECT *)>(x, y, idx, clip);
    st_pal16_restore();
}

// 0x00475640 Draw2D_ZBufferedPoint8Bit (M142l-1): paints colour byte only
// when the z-buffer WORD >= zVal; NO write-back (verified 0047567b-90).
RE_SELFTEST(0x00475640, "Draw2D_ZBufferedPoint8Bit", 300) {
    const int W = 32, H = 32;
    uint8_t *surf = (uint8_t *)st.buf(0, W * H);
    uint16_t *zbuf = (uint16_t *)st.buf(1, W * H * 2);
    int32_t *rowA = (int32_t *)st.buf(2, H * 4);
    int32_t *rowB = (int32_t *)st.buf(3, H * 4);
    st.fill(surf, W * H);
    st.fill(zbuf, W * H * 2);
    for (int i = 0; i < H; ++i) { rowA[i] = i * W; rowB[i] = i * W; }
    RECT *clip = (RECT *)st.buf(4, 0x20);
    clip->left = (int32_t)st.range(0, 8);
    clip->top = (int32_t)st.range(0, 8);
    clip->right = (int32_t)st.range(24, 32);
    clip->bottom = (int32_t)st.range(24, 32);
    g_BackBufferBits = (uint32_t)(uintptr_t)surf;
    g_RowStartTable_5b9a38 = rowA;
    g_ZBufferBits = (uint32_t)(uintptr_t)zbuf;
    g_pBuf_5bc4e8 = rowB;
    int32_t x = (int32_t)st.range(0, 36) - 5, y = (int32_t)st.range(0, 36) - 5;
    st.call<void (__attribute__((fastcall)) *)(int32_t, int32_t, uint16_t, uint32_t,
                                               const RECT *)>(x, y, (uint16_t)st.rand(),
                                                              st.rand(), clip);
}

// 0x004756a0 Draw2D_ZBufferedPoint16Bit (M142l-1): same gate, palette WORD
// store; index reaches 0x1ff.
RE_SELFTEST(0x004756a0, "Draw2D_ZBufferedPoint16Bit", 300) {
    const int W = 32, H = 32;
    uint16_t *surf = (uint16_t *)st.buf(0, W * H * 2);
    uint16_t *zbuf = (uint16_t *)st.buf(1, W * H * 2);
    int32_t *rowA = (int32_t *)st.buf(2, H * 4);
    int32_t *rowB = (int32_t *)st.buf(3, H * 4);
    st.fill(surf, W * H * 2);
    st.fill(zbuf, W * H * 2);
    for (int i = 0; i < H; ++i) { rowA[i] = i * W; rowB[i] = i * W; }
    RECT *clip = (RECT *)st.buf(4, 0x20);
    clip->left = (int32_t)st.range(0, 8);
    clip->top = (int32_t)st.range(0, 8);
    clip->right = (int32_t)st.range(24, 32);
    clip->bottom = (int32_t)st.range(24, 32);
    g_BackBufferBits = (uint32_t)(uintptr_t)surf;
    g_RowStartTable_5b9a38 = rowA;
    g_ZBufferBits = (uint32_t)(uintptr_t)zbuf;
    g_pBuf_5bc4e8 = rowB;
    int32_t x = (int32_t)st.range(0, 36) - 5, y = (int32_t)st.range(0, 36) - 5;
    st.call<void (__attribute__((fastcall)) *)(int32_t, int32_t, uint16_t, uint32_t,
                                               const RECT *)>(x, y, (uint16_t)st.rand(),
                                                              st.range(0, 0x1ff), clip);
}

// 0x00475710 Draw2D_ZBufferedLine8Bit (M142l-1): endpoints inside the clip
// (mix of inside/outside arms), z gate = first endpoint only, 16.16 axis-major
// DDA paints colour bytes (NO z write-back). Surface/z/rows same frame as the
// ZBufferedHLine8Bit test above.
RE_SELFTEST(0x00475710, "Draw2D_ZBufferedLine8Bit", 300) {
    const int W = 32, H = 32, PAD = 16;
    uint8_t *surf = (uint8_t *)st.buf(0, W * H);
    uint16_t *zbuf = (uint16_t *)st.buf(1, W * H * 2);
    // M143b (CHECK 0x00475710): the row-start / row-offset tables are pointed PAD
    // entries INTO their buffer so the 1998 signed-index path (004757bd SHL ESI,0x10,
    // 004757da SAR EDI,0x10: y1 < 0 -> negative row index) stays inside our memory.
    // A uint32_t accumulator there yields row index 65531+ and faults the rebuild side.
    int32_t *rowA = (int32_t *)st.buf(2, (PAD + H) * 4);
    int32_t *rowB = (int32_t *)st.buf(3, (PAD + H) * 4);
    st.fill(surf, W * H);
    st.fill(zbuf, W * H * 2);
    int32_t *rowT = rowA + PAD, *rowZ = rowB + PAD;
    for (int i = -PAD; i < H; ++i) {
        rowT[i] = (i >= 0) ? i * W : 8;                    // negative rows -> surf+8
        rowZ[i] = (i >= 0) ? i * W : 8;                    // z gate at zbuf[8+x]
    }
    RECT *clip = (RECT *)st.buf(4, 0x20);
    int32_t x1, y1, x2, y2;
    const int arm = (int32_t)st.range(0, 4);
    if (arm == 3) {
        // M143b CHECK arm: y1 is ALWAYS negative, so yacc = y1<<16 is negative and the
        // row index comes from the 1998 arithmetic shift (004757da SAR EDI,0x10 /
        // 0047593d SAR EDI,0x10 and the steep 0047582a/00475990 SAR EBX,0x10).
        // With a uint32_t accumulator the index is 65532+ and leaves the fixture
        // (fault or a different surface byte), so this arm discriminates the fix.
        clip->left = -4; clip->top = -4; clip->right = 8; clip->bottom = 8;
        y1 = -(int32_t)st.range(1, 4);
        y2 = y1 + (int32_t)st.range(0, 5);
        x1 = (int32_t)st.range(0, 4) - 4;
        x2 = x1 + (int32_t)st.range(0, 6);
    } else {
        clip->left   = (int32_t)st.range(0, 4);
        clip->top    = (int32_t)st.range(0, 4);
        clip->right  = (int32_t)st.range(28, 32);
        clip->bottom = (int32_t)st.range(28, 32);
        if (st.range(0, 3) != 0) {                        // inside the clip
            x1 = (int32_t)st.range((uint32_t)clip->left, (uint32_t)(clip->right - 1));
            y1 = (int32_t)st.range((uint32_t)clip->top, (uint32_t)(clip->bottom - 1));
            x2 = (int32_t)st.range((uint32_t)clip->left, (uint32_t)(clip->right - 1));
            y2 = (int32_t)st.range((uint32_t)clip->top, (uint32_t)(clip->bottom - 1));
        } else {                                          // early-return arms
            x1 = (int32_t)st.range(0, 40); y1 = (int32_t)st.range(0, 40);
            x2 = (int32_t)st.range(0, 40); y2 = (int32_t)st.range(0, 40);
        }
    }
    if (arm == 4) {
        // M144-27 CHECK arm 0x00475710 (asm THIS session 0047578b-00475842): the
        // major-axis test is CMP [ESP+0x28],EBX / JL 0x004757f9 -> SIGNED adx < ady.
        // x1 = 0x80000000, x2 = 0 give dx = 0x80000000, whose NEG stays 0x80000000
        // (00475793-99), so 1998 sees adx = INT_MIN < ady and runs the STEEP loop
        // (dy+1 stores at 00475822-42). An UNSIGNED adx >= ady instead runs the
        // x-major loop, whose exit test (004757ea-7f0: INC ECX; CMP ECX,EBP; JLE with
        // x2 = INT_MIN) stops after ONE store -> a different surface byte count.
        // Z gate stays in the fixture: 0047577a ADD EDX,ECX gives 128 + 0x80000000
        // and 0047577c MOV DX,[EAX+EDX*2] wraps the *2 to 0x100 (32-bit EA).
        clip->left = INT32_MIN; clip->top = -8; clip->right = 8; clip->bottom = 8;
        x1 = INT32_MIN; x2 = 0;
        y1 = 4; y2 = 4 + (int32_t)st.range(1, 4);
    }
    g_BackBufferBits = (uint32_t)(uintptr_t)surf;
    g_RowStartTable_5b9a38 = rowT;
    g_ZBufferBits = (uint32_t)(uintptr_t)zbuf;
    g_pBuf_5bc4e8 = rowZ;
    st.call<void (__attribute__((fastcall)) *)(int32_t, int32_t, uint16_t, int32_t,
                                               int32_t, int32_t, uint32_t, const RECT *)>(
        x1, y1, (uint16_t)st.rand(), x2, y2, (int32_t)st.rand(), st.rand(), clip);
}

// 0x00475850 Draw2D_ZBufferedLine16Bit (M142l-1): same DDA, palette WORD
// stores (index reaches 0x1ff).
RE_SELFTEST(0x00475850, "Draw2D_ZBufferedLine16Bit", 300) {
    const int W = 32, H = 32, PAD = 16;
    uint16_t *surf = (uint16_t *)st.buf(0, W * H * 2);
    uint16_t *zbuf = (uint16_t *)st.buf(1, W * H * 2);
    // M143b (CHECK 0x00475850): PAD-padded row tables so the signed accumulator
    // (00475920 SHL / 0047593d SAR, and 0047596f SHL / 00475990 SAR) can index
    // NEGATIVE rows - the negative-coordinate arm below reaches it.
    int32_t *rowA = (int32_t *)st.buf(2, (PAD + H) * 4);
    int32_t *rowB = (int32_t *)st.buf(3, (PAD + H) * 4);
    st.fill(surf, W * H * 2);
    st.fill(zbuf, W * H * 2);
    int32_t *rowT = rowA + PAD, *rowZ = rowB + PAD;
    for (int i = -PAD; i < H; ++i) {
        rowT[i] = (i >= 0) ? i * W : 8;
        rowZ[i] = (i >= 0) ? i * W : 8;
    }
    RECT *clip = (RECT *)st.buf(4, 0x20);
    int32_t x1, y1, x2, y2;
    const int arm = (int32_t)st.range(0, 4);
    if (arm == 3) {
        // M143b CHECK arm: y1 is ALWAYS negative, so yacc = y1<<16 is negative and the
        // row index comes from the 1998 arithmetic shift (004757da SAR EDI,0x10 /
        // 0047593d SAR EDI,0x10 and the steep 0047582a/00475990 SAR EBX,0x10).
        // With a uint32_t accumulator the index is 65532+ and leaves the fixture
        // (fault or a different surface byte), so this arm discriminates the fix.
        clip->left = -4; clip->top = -4; clip->right = 8; clip->bottom = 8;
        y1 = -(int32_t)st.range(1, 4);
        y2 = y1 + (int32_t)st.range(0, 5);
        x1 = (int32_t)st.range(0, 4) - 4;
        x2 = x1 + (int32_t)st.range(0, 6);
    } else {
        clip->left   = (int32_t)st.range(0, 4);
        clip->top    = (int32_t)st.range(0, 4);
        clip->right  = (int32_t)st.range(28, 32);
        clip->bottom = (int32_t)st.range(28, 32);
        if (st.range(0, 3) != 0) {                        // inside the clip
            x1 = (int32_t)st.range((uint32_t)clip->left, (uint32_t)(clip->right - 1));
            y1 = (int32_t)st.range((uint32_t)clip->top, (uint32_t)(clip->bottom - 1));
            x2 = (int32_t)st.range((uint32_t)clip->left, (uint32_t)(clip->right - 1));
            y2 = (int32_t)st.range((uint32_t)clip->top, (uint32_t)(clip->bottom - 1));
        } else {                                          // early-return arms
            x1 = (int32_t)st.range(0, 40); y1 = (int32_t)st.range(0, 40);
            x2 = (int32_t)st.range(0, 40); y2 = (int32_t)st.range(0, 40);
        }
    }
    if (arm == 4) {
        // M144-27 CHECK arm 0x00475850 (asm THIS session 004758cb-004759a8): the
        // major-axis test is CMP [ESP+0x18],EBP / JL 0x0047595f -> SIGNED adx < ady.
        // x1 = 0x80000000, x2 = 0 give dx = 0x80000000, whose absolute value keeps the
        // sign bit (004758d3-d9), so 1998 takes the STEEP loop (dy+1 WORD stores at
        // 00475988-a8); an UNSIGNED adx >= ady takes the x-major loop, whose exit test
        // (0047594e-756: INC ECX; CMP ECX,EBP; JLE with x2 = INT_MIN) stops after ONE
        // store. The palette read 004758ef-f9 stays in the static table (index & 0xff).
        clip->left = INT32_MIN; clip->top = -8; clip->right = 8; clip->bottom = 8;
        x1 = INT32_MIN; x2 = 0;
        y1 = 4; y2 = 4 + (int32_t)st.range(1, 4);
    }
    g_BackBufferBits = (uint32_t)(uintptr_t)surf;
    g_RowStartTable_5b9a38 = rowT;
    g_ZBufferBits = (uint32_t)(uintptr_t)zbuf;
    g_pBuf_5bc4e8 = rowZ;
    st.call<void (__attribute__((fastcall)) *)(int32_t, int32_t, uint16_t, int32_t,
                                               int32_t, int32_t, uint32_t, const RECT *)>(
        x1, y1, (uint16_t)st.rand(), x2, y2, (int32_t)st.rand(), st.range(0, 0x1ff), clip);
}

// 0x004751e0 Draw2D_ZBufferedVLine8Bit: pitch-stepped (g_SurfacePitch
// 0x005b3f90 = 32 bytes, g_FramePitch2_5b3f88 = 32 words).
RE_SELFTEST(0x004751e0, "Draw2D_ZBufferedVLine8Bit", 300) {
    const int W = 32, H = 32;
    uint8_t *surf = (uint8_t *)st.buf(0, W * H);
    uint16_t *zbuf = (uint16_t *)st.buf(1, W * H * 2);
    int32_t *rowA = (int32_t *)st.buf(2, H * 4);
    int32_t *rowB = (int32_t *)st.buf(3, H * 4);
    st.fill(surf, W * H);
    st.fill(zbuf, W * H * 2);
    for (int i = 0; i < H; ++i) { rowA[i] = i * W; rowB[i] = i * W; }
    RECT *clip = (RECT *)st.buf(4, 0x20);
    clip->left = (int32_t)st.range(2, 6);
    clip->top = (int32_t)st.range(2, 6);
    clip->right = (int32_t)st.range(20, 30);
    clip->bottom = (int32_t)st.range(20, 30);
    g_BackBufferBits = (uint32_t)(uintptr_t)surf;
    g_RowStartTable_5b9a38 = rowA;
    g_ZBufferBits = (uint32_t)(uintptr_t)zbuf;
    g_pBuf_5bc4e8 = rowB;
    g_FrameWidth_5b3f90 = W;
    g_FramePitch2_5b3f88 = W;
    int32_t x = (int32_t)st.range(0, 35) - 2, y = (int32_t)st.range(0, 35) - 2;
    int32_t h = (int32_t)st.range(0, 40) - 5;
    uint16_t z = (uint16_t)st.rand();
    uint8_t color = (uint8_t)st.rand();
    st.call<void (__attribute__((fastcall)) *)(int32_t, int32_t, int32_t, uint16_t,
                                               uint8_t, const RECT *)>(x, y, h, z, color, clip);
}

// 0x00475330 Draw2D_ZBufferedDarkenHLine8Bit: Z test + LUT darken (0x005b3938
// .data, unseeded, identical for both sides).
RE_SELFTEST(0x00475330, "Draw2D_ZBufferedDarkenHLine8Bit", 300) {
    const int W = 32, H = 32;
    uint8_t *surf = (uint8_t *)st.buf(0, W * H);
    uint16_t *zbuf = (uint16_t *)st.buf(1, W * H * 2);
    int32_t *rowA = (int32_t *)st.buf(2, H * 4);
    int32_t *rowB = (int32_t *)st.buf(3, H * 4);
    st.fill(surf, W * H);
    st.fill(zbuf, W * H * 2);
    for (int i = 0; i < H; ++i) { rowA[i] = i * W; rowB[i] = i * W; }
    RECT *clip = (RECT *)st.buf(4, 0x20);
    clip->left = (int32_t)st.range(2, 6);
    clip->top = (int32_t)st.range(2, 6);
    clip->right = (int32_t)st.range(20, 30);
    clip->bottom = (int32_t)st.range(20, 30);
    g_BackBufferBits = (uint32_t)(uintptr_t)surf;
    g_RowStartTable_5b9a38 = rowA;
    g_ZBufferBits = (uint32_t)(uintptr_t)zbuf;
    g_pBuf_5bc4e8 = rowB;
    int32_t x = (int32_t)st.range(0, 35) - 2, w = (int32_t)st.range(0, 40) - 5;
    int32_t y = (int32_t)st.range(0, 35) - 2;
    uint16_t z = (uint16_t)st.rand();
    st.call<void (__attribute__((fastcall)) *)(int32_t, int32_t, int32_t, uint16_t,
                                               const RECT *)>(x, w, y, z, clip);
}

// ===========================================================================
// I83 chunk 2 (PREP P071e/P071f/P071g, session 410). FAST PATH: the bodies are
// the Argon-audited prep code adapted to house names; the gate is these tests.
// The harness installs no hooks (selftest.h header), so callees reached through
// their VA (HexGrid_AxialHexToLocalPos 0x004a6fe0, Euler_ToMatrixZXY 0x004d3070,
// Mat4_Multiply 0x00427560, CMaterialAsset_FindByName 0x004d43c0, the heap 0x00523420)
// run as ORIGINAL code identically on both sides - these tests pin the hooked
// body's own logic, globals and vtable protocol only.

// ---- 0x00475500 Draw2D_ZBufferedDarkenVLine16Bit ----
// 16-bit twin of the 0x004751e0 test: seeded 16-bit surface (row tab A *2) and
// Z buffer (row tab B *2), both pitches W words, darken mask g_Pal16Mask_5b3a38
// written identically on both sides.
RE_SELFTEST(0x00475500, "Draw2D_ZBufferedDarkenVLine16Bit", 300) {
    const int W = 32, H = 32;
    uint16_t *surf = (uint16_t *)st.buf(0, W * H * 2);
    uint16_t *zbuf = (uint16_t *)st.buf(1, W * H * 2);
    int32_t *rowA = (int32_t *)st.buf(2, H * 4);
    int32_t *rowB = (int32_t *)st.buf(3, H * 4);
    st.fill(surf, W * H * 2);
    st.fill(zbuf, W * H * 2);
    for (int i = 0; i < H; ++i) { rowA[i] = i * W; rowB[i] = i * W; }
    RECT *clip = (RECT *)st.buf(4, 0x20);
    clip->left = (int32_t)st.range(2, 6);
    clip->top = (int32_t)st.range(2, 6);
    clip->right = (int32_t)st.range(20, 30);
    clip->bottom = (int32_t)st.range(20, 30);
    g_BackBufferBits = (uint32_t)(uintptr_t)surf;
    g_RowStartTable_5b9a38 = rowA;
    g_ZBufferBits = (uint32_t)(uintptr_t)zbuf;
    g_pBuf_5bc4e8 = rowB;
    g_FrameWidth_5b3f90 = W;
    g_FramePitch2_5b3f88 = W;
    g_Pal16Mask_5b3a38 = (uint16_t)st.rand();
    int32_t x = (int32_t)st.range(0, 35) - 2, y = (int32_t)st.range(0, 35) - 2;
    int32_t h = (int32_t)st.range(0, 40) - 5;
    uint16_t z = (uint16_t)st.rand();
    st.call<void (__attribute__((fastcall)) *)(int32_t, int32_t, int32_t, uint16_t,
                                               const RECT *)>(x, y, h, z, clip);
}

// ---- M142l-1 16-bit/8-bit ZBuffered twins (0x00475140/0x00475280/
// 0x004753c0/0x00475460): mirror of the four tests above with the other
// pixel width; all four DO write back zVal (verified in asm this session).
RE_SELFTEST(0x00475140, "Draw2D_ZBufferedHLine16Bit", 300) {
    const int W = 32, H = 32;
    uint16_t *surf = (uint16_t *)st.buf(0, W * H * 2);
    uint16_t *zbuf = (uint16_t *)st.buf(1, W * H * 2);
    int32_t *rowA = (int32_t *)st.buf(2, H * 4);
    int32_t *rowB = (int32_t *)st.buf(3, H * 4);
    st.fill(surf, W * H * 2);
    st.fill(zbuf, W * H * 2);
    for (int i = 0; i < H; ++i) { rowA[i] = i * W; rowB[i] = i * W; }
    RECT *clip = (RECT *)st.buf(4, 0x20);
    clip->left = (int32_t)st.range(2, 6);
    clip->top = (int32_t)st.range(2, 6);
    clip->right = (int32_t)st.range(20, 30);
    clip->bottom = (int32_t)st.range(20, 30);
    g_BackBufferBits = (uint32_t)(uintptr_t)surf;
    g_RowStartTable_5b9a38 = rowA;
    g_ZBufferBits = (uint32_t)(uintptr_t)zbuf;
    g_pBuf_5bc4e8 = rowB;
    int32_t x = (int32_t)st.range(0, 35) - 2, w = (int32_t)st.range(0, 40) - 5;
    int32_t y = (int32_t)st.range(0, 35) - 2;
    st.call<void (__attribute__((fastcall)) *)(int32_t, int32_t, int32_t, uint16_t,
                                               uint32_t, const RECT *)>(
        x, w, y, (uint16_t)st.rand(), st.range(0, 0x1ff), clip);
}

RE_SELFTEST(0x00475280, "Draw2D_ZBufferedVLine16Bit", 300) {
    const int W = 32, H = 32;
    uint16_t *surf = (uint16_t *)st.buf(0, W * H * 2);
    uint16_t *zbuf = (uint16_t *)st.buf(1, W * H * 2);
    int32_t *rowA = (int32_t *)st.buf(2, H * 4);
    int32_t *rowB = (int32_t *)st.buf(3, H * 4);
    st.fill(surf, W * H * 2);
    st.fill(zbuf, W * H * 2);
    for (int i = 0; i < H; ++i) { rowA[i] = i * W; rowB[i] = i * W; }
    RECT *clip = (RECT *)st.buf(4, 0x20);
    clip->left = (int32_t)st.range(2, 6);
    clip->top = (int32_t)st.range(2, 6);
    clip->right = (int32_t)st.range(20, 30);
    clip->bottom = (int32_t)st.range(20, 30);
    g_BackBufferBits = (uint32_t)(uintptr_t)surf;
    g_RowStartTable_5b9a38 = rowA;
    g_ZBufferBits = (uint32_t)(uintptr_t)zbuf;
    g_pBuf_5bc4e8 = rowB;
    g_FrameWidth_5b3f90 = W;
    g_FramePitch2_5b3f88 = W;
    int32_t x = (int32_t)st.range(0, 35) - 2, y = (int32_t)st.range(0, 35) - 2;
    int32_t h = (int32_t)st.range(0, 40) - 5;
    st.call<void (__attribute__((fastcall)) *)(int32_t, int32_t, int32_t, uint16_t,
                                               uint32_t, const RECT *)>(
        x, y, h, (uint16_t)st.rand(), st.range(0, 0x1ff), clip);
}

RE_SELFTEST(0x004753c0, "Draw2D_ZBufferedDarkenHLine16Bit", 300) {
    const int W = 32, H = 32;
    uint16_t *surf = (uint16_t *)st.buf(0, W * H * 2);
    uint16_t *zbuf = (uint16_t *)st.buf(1, W * H * 2);
    int32_t *rowA = (int32_t *)st.buf(2, H * 4);
    int32_t *rowB = (int32_t *)st.buf(3, H * 4);
    st.fill(surf, W * H * 2);
    st.fill(zbuf, W * H * 2);
    for (int i = 0; i < H; ++i) { rowA[i] = i * W; rowB[i] = i * W; }
    RECT *clip = (RECT *)st.buf(4, 0x20);
    clip->left = (int32_t)st.range(2, 6);
    clip->top = (int32_t)st.range(2, 6);
    clip->right = (int32_t)st.range(20, 30);
    clip->bottom = (int32_t)st.range(20, 30);
    g_BackBufferBits = (uint32_t)(uintptr_t)surf;
    g_RowStartTable_5b9a38 = rowA;
    g_ZBufferBits = (uint32_t)(uintptr_t)zbuf;
    g_pBuf_5bc4e8 = rowB;
    g_Pal16Mask_5b3a38 = (uint16_t)st.rand();
    int32_t x = (int32_t)st.range(0, 35) - 2, w = (int32_t)st.range(0, 40) - 5;
    int32_t y = (int32_t)st.range(0, 35) - 2;
    st.call<void (__attribute__((fastcall)) *)(int32_t, int32_t, int32_t, uint16_t,
                                               const RECT *)>(x, w, y, (uint16_t)st.rand(), clip);
}

RE_SELFTEST(0x00475460, "Draw2D_ZBufferedDarkenVLine8Bit", 300) {
    const int W = 32, H = 32;
    uint8_t *surf = (uint8_t *)st.buf(0, W * H);
    uint16_t *zbuf = (uint16_t *)st.buf(1, W * H * 2);
    int32_t *rowA = (int32_t *)st.buf(2, H * 4);
    int32_t *rowB = (int32_t *)st.buf(3, H * 4);
    st.fill(surf, W * H);
    st.fill(zbuf, W * H * 2);
    for (int i = 0; i < H; ++i) { rowA[i] = i * W; rowB[i] = i * W; }
    RECT *clip = (RECT *)st.buf(4, 0x20);
    clip->left = (int32_t)st.range(2, 6);
    clip->top = (int32_t)st.range(2, 6);
    clip->right = (int32_t)st.range(20, 30);
    clip->bottom = (int32_t)st.range(20, 30);
    g_BackBufferBits = (uint32_t)(uintptr_t)surf;
    g_RowStartTable_5b9a38 = rowA;
    g_ZBufferBits = (uint32_t)(uintptr_t)zbuf;
    g_pBuf_5bc4e8 = rowB;
    g_FrameWidth_5b3f90 = W;
    g_FramePitch2_5b3f88 = W;
    int32_t x = (int32_t)st.range(0, 35) - 2, y = (int32_t)st.range(0, 35) - 2;
    int32_t h = (int32_t)st.range(0, 40) - 5;
    st.call<void (__attribute__((fastcall)) *)(int32_t, int32_t, int32_t, uint16_t,
                                               const RECT *)>(x, y, h, (uint16_t)st.rand(), clip);
}

// ---- 0x004759c0 HexOverlay_RenderColored3DHex ----
// Mock device (session-405 vtable pattern): recording stubs at SetMatrix
// (+0x40, logs the matrix handle and the 16 float CONTENT bits it points to)
// and Execute (+0x20, logs buffer/viewport dwords and flags - never
// dereferenced). g_apFortressHexMaterials 0x005bc4d8 (16 dwords seeded with
// constants here) and g_pD3DViewport_5b719c hold identical values both sides;
// the g_HexColorRemapTable (.rdata) values are 0..3 for idx 0..11 (Ghidra
// read_memory 0x00558f78 THIS session: 0,0,0,0,0,1,1,1,1,2,3,0).
// g_HexTransformMatrix 0x005b3830 is .data -> compared automatically.
static void __attribute__((stdcall)) StHex_SetMatrix(void *dev, uint32_t h, const float *m)
{
    (void)dev;
    st_polar_put(h);
    for (int i = 0; i < 16; ++i) st_polar_putf(m[i]);
}
static void __attribute__((stdcall)) StHex_Execute(void *dev, void *buf, void *vp, uint32_t flags)
{
    (void)dev;
    st_polar_put((uint32_t)(uintptr_t)buf);
    st_polar_put((uint32_t)(uintptr_t)vp);
    st_polar_put(flags);
}
RE_SELFTEST(0x004759c0, "HexOverlay_RenderColored3DHex", 200) {
    st_polar_log = (uint32_t *)st.buf(2, ST_POLAR_CAP * 4);
    st_polar_n = 0;
    void **devVtbl = (void **)st.buf(0, 0x44);
    devVtbl[0x20 / 4] = (void *)&StHex_Execute;
    devVtbl[0x40 / 4] = (void *)&StHex_SetMatrix;
    void **devObj = (void **)st.buf(1, 8);
    devObj[0] = devVtbl;
    uint8_t *fort = (uint8_t *)st.buf(4, 0x200);
    for (int i = 0; i < 16; ++i) *(float *)(fort + 0x2c + i * 4) = st_world_draw_float(st);
    int32_t *hexPair = (int32_t *)st.buf(5, 0x10);
    hexPair[0] = (int32_t)((int32_t)st.range(0, 80) - 40);
    hexPair[1] = (int32_t)((int32_t)st.range(0, 80) - 40);
    for (int i = 0; i < 16; ++i)               // g_apFortressHexMaterials window (.data)
        *(uint32_t *)(0x005bc4d8u + (unsigned)i * 4u) = 0x11000000u + (uint32_t)i * 0x10u;
    g_pD3DViewport_5b719c = (void *)0x12000000u;         // viewport (logged, not used)
    g_pD3DDevice_5fd48c = (IDirect3DDeviceRaw *)(uintptr_t)devObj;
    int32_t colorIdx = (int32_t)st.range(0, 11);
    float yPos = st_world_draw_float(st);
    st.call<void (__attribute__((fastcall)) *)(void *, const int32_t *, float, int32_t)>(
        fort, hexPair, yPos, colorIdx);
    st.ret(st_polar_n);                       // 19 dwords: 1+16 (SetMatrix) + 3 (Execute)
}

// ---- 0x00475a60 Palette_FindClosestColorIndex ----
// g_ActivePaletteSheet -> a CSpriteSheet (world.h) whose palette24 points at a
// random 768-byte st buffer. Only AL is written at 00475af6 (P071f note), so
// the return is recorded truncated to uint8_t.
RE_SELFTEST(0x00475a60, "Palette_FindClosestColorIndex", 300) {
    CSpriteSheet *sheet = (CSpriteSheet *)st.buf(0, 0x100);
    st.fill(sheet, 0x100);
    uint8_t *pal = (uint8_t *)st.buf(1, 0x300);
    st.fill(pal, 0x300);
    sheet->palette24 = pal;
    g_pFontAtlasHdr_5b3930 = (uint8_t *)(uintptr_t)sheet;
    uint32_t r = st.range(0, 255), g = st.range(0, 255), b = st.rand();  // b exercises the &0xff mask
    st.ret((uint8_t)st.call<uint32_t (__attribute__((fastcall)) *)(uint32_t, uint32_t, uint32_t)>(r, g, b));
}

// ---- 0x004763e0 D3DHelper_BuildHexExecuteBuffer ----
// Mock device CreateExecuteBuffer (+0x18, logs the 5 desc dwords {0x14,1,caps,
// size,lpData}, returns the mock buffer) and mock execute buffer Lock (+0x10,
// hands desc.lpData = a fixed st-buffer window)/Unlock (+0x14)/SetExecData
// (+0x18, logs the 4 named fields). The built bytes live inside st.buf(3) ->
// compared byte for byte. The material node is one CMaterialAssetRe record in
// st.buf(4) whose name matches the arg (st.buf(5)); FindByName (0x004d43c0,
// original on both sides) returns it; its +0x08 handle is written by the test
// identically on both sides.
static uint32_t st_eb_lpData;
static void *st_eb_mockBuf;
static int32_t __attribute__((stdcall)) StEb_CreateExecBuf(void *dev, D3DEXECUTEBUFFERDESC *d,
                                                           void **out, void *outer)
{
    (void)dev; (void)outer;
    const uint32_t *raw = (const uint32_t *)d;
    for (int i = 0; i < 5; ++i) st_polar_put(raw[i]);
    *out = st_eb_mockBuf;
    return 0;
}
static int32_t __attribute__((stdcall)) StEb_Lock(void *buf, D3DEXECUTEBUFFERDESC *d)
{
    (void)buf;
    st_polar_put(d->dwSize);
    d->lpData = (void *)(uintptr_t)st_eb_lpData;
    st_polar_put(1);
    return 0;
}
static int32_t __attribute__((stdcall)) StEb_Unlock(void *buf) { (void)buf; st_polar_put(2); return 0; }
static int32_t __attribute__((stdcall)) StEb_SetExecData(void *buf, D3DEXECUTEDATA *e)
{
    (void)buf;
    st_polar_put(e->dwSize);
    st_polar_put(e->dwVertexCount);
    st_polar_put(e->dwInstructionOffset);
    st_polar_put(e->dwInstructionLength);
    return 0;
}
RE_SELFTEST(0x004763e0, "D3DHelper_BuildHexExecuteBuffer", 200) {
    st_polar_log = (uint32_t *)st.buf(7, ST_POLAR_CAP * 4);
    st_polar_n = 0;
    void **devVtbl = (void **)st.buf(0, 0x28);
    devVtbl[0x18 / 4] = (void *)&StEb_CreateExecBuf;
    void **devObj = (void **)st.buf(1, 8);
    devObj[0] = devVtbl;
    void **bufVtbl = (void **)st.buf(2, 0x20);
    bufVtbl[0x10 / 4] = (void *)&StEb_Lock;
    bufVtbl[0x14 / 4] = (void *)&StEb_Unlock;
    bufVtbl[0x18 / 4] = (void *)&StEb_SetExecData;
    void **mockBuf = (void **)st.buf(6, 0x10);
    mockBuf[0] = bufVtbl;
    st_eb_mockBuf = (void *)mockBuf;
    uint8_t *data = (uint8_t *)st.buf(3, 0x1000);
    uint32_t *verts = (uint32_t *)data;                 // inputs at fixed st addresses
    uint16_t *idx = (uint16_t *)(data + 0x100);
    st_eb_lpData = (uint32_t)(uintptr_t)(data + 0x400); // the built buffer window (<= 0x400)
    st.fill(verts, 0x80);
    st.fill(idx, 0x40);
    uint8_t *node = (uint8_t *)st.buf(4, 0x14);
    char *name = (char *)st.buf(5, 0x20);
    name[0] = 'h'; name[1] = 'e'; name[2] = 'x'; name[3] = 0;
    *(uint32_t *)(node + 0x00) = (uint32_t)(uintptr_t)name; // CMaterialAssetRe::name
    *(uint32_t *)(node + 0x08) = st.rand();                 // hMaterial (both sides)
    *(uint32_t *)(node + 0x10) = 0;                         // next = NULL
    g_pMaterialAssetList_5bdd78 = (CMaterialAssetRe *)(uintptr_t)node;  // g_pMaterialAssetList
    g_pD3DDevice_5fd48c = (IDirect3DDeviceRaw *)(uintptr_t)devObj;
    g_IsSoftwareRenderer_5fdc74 = (int32_t)st.range(0, 1);     // g_bIsHardware3D
    int32_t nV = (int32_t)st.range(0, 6), nT = (int32_t)st.range(0, 6);
    uint8_t alpha = (uint8_t)st.range(0, 255);
    void *ret = st.call<void *(__attribute__((fastcall)) *)(int32_t, int32_t, const uint32_t *,
                                                            const uint16_t *, const char *, uint8_t)>(
        nV, nT, verts, idx, name, alpha);
    st.ret((uint32_t)(uintptr_t)ret);     // == mockBuf address, identical both sides
    st.ret(st_polar_n);
}

// ---- 0x004769a0 CSpriteSheet_AllocateBlank ----
// Fresh game-heap allocations (Mem_Alloc 0x00523420 creates its arena on
// first use - st_stats.cpp header): st.ignore the heap control block, record
// heap CONTENT as checksums/pointer deltas via st.ret, then NULL the fresh
// pointers in the st-buffer sheet so the buffer compare is side-independent.
RE_SELFTEST(0x004769a0, "CSpriteSheet_AllocateBlank", 300) {
    st.ignore(0x0056f920, 0x400);     // SmartHeap control block (st_stats.cpp:156 idiom - it spans past 0x0056f95c: the FAIL was at 0x0056f974)
    CSpriteSheet *sheet = (CSpriteSheet *)st.buf(0, 0x80);
    st.fill(sheet, 0x80);
    uint8_t *pal = (uint8_t *)st.buf(1, 0x300);
    st.fill(pal, 0x300);
    int32_t w = (int32_t)st.range(1, 40), h = (int32_t)st.range(1, 30);
    g_IsPalettizedMode = (int32_t)st.range(0, 1);            // g_IsPalettizedMode
    g_GreenBitMask_574ae4 = st.range(0, 1) ? 0x7e0u : 0xf81fu; // both pack arms
    st.call<CSpriteSheet *(__attribute__((thiscall)) *)(CSpriteSheet *, int16_t, int16_t, const uint8_t *)>(
        sheet, (int16_t)w, (int16_t)h, pal);
    st.ret((uint32_t)(sheet->pixels8 != 0));
    st.ret((uint32_t)(sheet->pixels16 == 0));
    st.ret((uint32_t)(sheet->palette24 != 0));
    st.ret((uint32_t)(sheet->palette16 != 0));
    st.ret((uint32_t)(sheet->rows8 != 0));
    st.ret((uint32_t)(sheet->rows16 == 0));
    st.ret((uint32_t)(sheet->surface == 0));
    st.ret((uint32_t)sheet->isHardwareSurface);
    uint32_t sum24 = 0;
    for (int i = 0; i < 0x300; ++i) sum24 += sheet->palette24[i];
    st.ret(sum24);
    uint32_t sum16 = 0;
    if (sheet->palette16 != 0)
        for (int j = 0; j < 256; ++j) sum16 += sheet->palette16[j];
    st.ret(sum16);
    uint32_t rowsSum = 0;
    for (int y = 0; y < h; ++y) rowsSum += (uint32_t)(uintptr_t)(sheet->rows8[y] - sheet->pixels8);
    st.ret(rowsSum);                    // y*width deltas: side-independent
    sheet->pixels8 = 0; sheet->pixels16 = 0; sheet->palette24 = 0; sheet->palette16 = 0;
    sheet->rows8 = 0; sheet->rows16 = 0; sheet->surface = 0;   // sentinel (st_stats.cpp pattern)
}

// ============================================================================
// I83 chunk 3 (PREP P071i): 0x00477050/0x00477150/0x00477230 use the game
// heap (Mem_Alloc 0x00523420 / Mem_Free 0x00523220) - the 0x004769a0
// game-heap pattern above applies (st.ignore the SmartHeap control block,
// heap CONTENT checked via st.ret checksums, heap pointers NULLed in st
// buffers). 0x00477410 mocks the material list (0x004763e0 node pattern),
// 0x004774a0 a mock render-context vtable (0x004763e0/0x004759c0 pattern).
// ============================================================================

// st view of the world.cpp file-local P071i types.
struct StSpanMask {
    int16_t *leftMargin;   // +0x00
    int16_t *activeSpan;   // +0x04
    int16_t *rightMargin;  // +0x08
};
static_assert(sizeof(StSpanMask) == 0x0c, "StSpanMask size");
struct StSubRect {
    uint8_t  unk_00[4];    // +0x00
    int16_t  offsetX;      // +0x04
    int16_t  offsetY;      // +0x06
    int16_t  width;        // +0x08
    int16_t  height;       // +0x0a
    uint8_t  unk_0c[4];    // +0x0c
    void     *sheet;       // +0x10 CSpriteSheet*
};
static_assert(sizeof(StSubRect) == 0x14, "StSubRect size");
static_assert(offsetof(StSubRect, sheet) == 0x10, "StSubRect sheet");

// Real heap blocks, so the keep8Bit==0 / dtor Mem_Free chains free valid
// pointers (Mem_Alloc 0x00523420 creates its arena on first use).
static void *st_heap_alloc(size_t n) {
    return crt_operator_new(n);
}

// ---- 0x00477050 CSpriteSheet_Convert8BitTo16Bit ----
// Fresh heap inputs (pixels8/rows8/palette16); both g_GreenBitMask_574ae4
// arms; keep8Bit 0/1. pixels16 CONTENT and the rows16 deltas are heap-side,
// so they go through st.ret; pointer fields end as 0/1 sentinels.
RE_SELFTEST(0x00477050, "CSpriteSheet_Convert8BitTo16Bit", 300) {
    st.ignore(0x0056f920, 0x400);     // SmartHeap control block (69a0 idiom)
    CSpriteSheet *sheet = (CSpriteSheet *)st.buf(0, 0x80);
    memset(sheet, 0, 0x80);
    int32_t w = (int32_t)st.range(1, 40), h = (int32_t)st.range(1, 30);
    uint32_t keep = (uint32_t)st.range(0, 1);
    uint8_t *pix8 = (uint8_t *)st_heap_alloc((size_t)w * h);
    for (int i = 0; i < w * h; ++i)
        pix8[i] = (st.range(0, 3) == 0) ? 0 : (uint8_t)st.range(1, 255);
    uint8_t **rows8 = (uint8_t **)st_heap_alloc((size_t)h * 4);
    for (int y = 0; y < h; ++y) rows8[y] = pix8 + (size_t)y * w;
    uint16_t *pal16 = (uint16_t *)st_heap_alloc(512);
    for (int c = 0; c < 256; ++c) pal16[c] = (c % 7 == 0) ? 0 : (uint16_t)st.rand();
    sheet->width = (int16_t)w; sheet->height = (int16_t)h;
    sheet->pixels8 = pix8; sheet->rows8 = rows8; sheet->palette16 = pal16;
    g_GreenBitMask_574ae4 = st.range(0, 1) ? 0x7e0u : 0xf81fu; // both nonZeroBlack arms
    st.call<void (__attribute__((thiscall)) *)(CSpriteSheet *, char)>(sheet, (char)keep);
    st.ret((uint32_t)(sheet->pixels16 != 0));
    st.ret((uint32_t)(sheet->rows16 != 0));
    st.ret((uint32_t)(sheet->pixels8 != 0) == keep);
    st.ret((uint32_t)(sheet->rows8 != 0) == keep);
    st.ret((uint32_t)(sheet->palette16 != 0) == keep);
    uint32_t sum = 0;
    for (int i = 0; i < w * h; ++i) sum = sum * 31u + sheet->pixels16[i];
    st.ret(sum);
    uint32_t rowsSum = 0;
    for (int y = 0; y < h; ++y)
        rowsSum += (uint32_t)(uintptr_t)(sheet->rows16[y] - sheet->pixels16);
    st.ret(rowsSum);                  // y*width deltas: side-independent
    sheet->pixels8 = 0; sheet->pixels16 = 0; sheet->rows8 = 0;
    sheet->rows16 = 0; sheet->palette16 = 0;   // sentinel (69a0 pattern)
}

// ---- 0x00477150 CSpriteSpanMask_Ctor ----
// rows8 points at one heap bitmap; the scan loops re-read *rowPtr AFTER
// advancing, so a row fully covered by the sub-rect reads the byte past the
// sub-rect (heap-adjacent on the last row) - allocate +1 and zero it so both
// sides see the same byte.
RE_SELFTEST(0x00477150, "CSpriteSpanMask_Ctor", 200) {
    st.ignore(0x0056f920, 0x400);
    StSpanMask *mask = (StSpanMask *)st.buf(0, 0x10);
    memset(mask, 0, 0x10);
    CSpriteSheet *sheet = (CSpriteSheet *)st.buf(1, 0x80);
    memset(sheet, 0, 0x80);
    StSubRect *sub = (StSubRect *)st.buf(2, 0x14);
    memset(sub, 0, 0x14);
    const int32_t sw = 12, sh = 12;
    uint8_t *pix = (uint8_t *)st_heap_alloc((size_t)sw * sh + 1);
    for (int i = 0; i < sw * sh; ++i)
        pix[i] = (st.range(0, 2) == 0) ? 0 : (uint8_t)st.range(1, 255);
    pix[sw * sh] = 0;
    uint8_t **rows = (uint8_t **)st_heap_alloc((size_t)sh * 4);
    for (int y = 0; y < sh; ++y) rows[y] = pix + (size_t)y * sw;
    sheet->rows8 = rows;
    int32_t w = (int32_t)st.range(1, 10), h = (int32_t)st.range(1, 10);
    sub->width = (int16_t)w; sub->height = (int16_t)h;
    sub->offsetX = (int16_t)st.range(0, sw - w);
    sub->offsetY = (int16_t)st.range(0, sh - h);
    sub->sheet = sheet;
    StSpanMask *r = st.call<StSpanMask *(__attribute__((thiscall)) *)(
        StSpanMask *, const StSubRect *)>(mask, sub);
    st.ret((uint32_t)(r == mask));    // the ctor returns this
    st.ret((uint32_t)(mask->leftMargin != 0));
    st.ret((uint32_t)(mask->activeSpan != 0));
    st.ret((uint32_t)(mask->rightMargin != 0));
    uint32_t s1 = 0, s2 = 0, s3 = 0;
    for (int y = 0; y < h; ++y) {
        s1 = s1 * 31u + (uint16_t)mask->leftMargin[y];
        s2 = s2 * 37u + (uint16_t)mask->activeSpan[y];
        s3 = s3 * 41u + (uint16_t)mask->rightMargin[y];
    }
    st.ret(s1); st.ret(s2); st.ret(s3);
    mask->leftMargin = 0; mask->activeSpan = 0; mask->rightMargin = 0;
    sheet->rows8 = 0;
}

// ---- 0x00477230 CSpriteSpanMask_Dtor ----
// Smoke test: frees three heap blocks the test itself Mem_Alloc'ed (same
// free order both sides). The body frees without zeroing (P071i), so the
// sentinels still read non-NULL afterwards; freed CONTENT is undefined and
// not read back.
RE_SELFTEST(0x00477230, "CSpriteSpanMask_Dtor", 200) {
    st.ignore(0x0056f920, 0x400);
    StSpanMask *mask = (StSpanMask *)st.buf(0, 0x10);
    int32_t h = (int32_t)st.range(1, 20);
    mask->leftMargin = (int16_t *)st_heap_alloc((size_t)h * 2);
    mask->activeSpan = (int16_t *)st_heap_alloc((size_t)h * 2);
    mask->rightMargin = (int16_t *)st_heap_alloc((size_t)h * 2);
    st.call<void (__attribute__((thiscall)) *)(StSpanMask *)>(mask);
    st.ret((uint32_t)(mask->leftMargin != 0));   // freed but NOT zeroed
    st.ret((uint32_t)(mask->activeSpan != 0));
    st.ret((uint32_t)(mask->rightMargin != 0));
    mask->leftMargin = 0; mask->activeSpan = 0; mask->rightMargin = 0;
}

// ---- 0x00477400 LineBatcherCtor ---- (P071i prep test; the zeroed
// activeBucketCount +0x88280 shows up in the st-buffer compare)
RE_SELFTEST(0x00477400, "LineBatcherCtor", 100) {
    uint8_t *batcher = (uint8_t *)st.buf(0, 0x883a4);
    st.fill(batcher + 0x88270, 0x20);
    st.ret((uint32_t)(uintptr_t)st.call<void *(__attribute__((thiscall)) *)(void *)>(batcher));
}

// ---- 0x00477410 CD3DLineBatcher_InitMaterialsAndColorMap ----
// Four CMaterialAssetRe nodes (name +0x00, hMaterial +0x08, next +0x10, like
// the 0x004763e0 test) named with the very strings the function asks for
// (table 0x00556af0, Ghidra read_memory this session); FindByName 0x004d43c0
// walks the chain on both sides. materialHandles and paletteToColorIndex
// (+0x88294) live in the compared batcher buffer; the colour bytes at
// 0x0057695d/5f/5b/7a are seeded to random so the map write indices vary.
RE_SELFTEST(0x00477410, "CD3DLineBatcher_InitMaterialsAndColorMap", 200) {
    uint8_t *b = (uint8_t *)st.buf(0, 0x883a4);
    memset(b, 0, 0x883a4);
    const char *const *mats = (const char *const *)(uintptr_t)0x00556af0;
    uint8_t *nodes = (uint8_t *)st.buf(1, 4 * 0x14);
    memset(nodes, 0, 4 * 0x14);
    for (int i = 0; i < 4; ++i) {
        *(uint32_t *)(nodes + 0x14 * i + 0x00) = (uint32_t)(uintptr_t)mats[i]; // name
        *(uint32_t *)(nodes + 0x14 * i + 0x08) = st.rand();                    // hMaterial
        *(uint32_t *)(nodes + 0x14 * i + 0x10) = (i == 3) ? 0u
            : (uint32_t)(uintptr_t)(nodes + 0x14 * (i + 1));                   // next
    }
    g_pMaterialAssetList_5bdd78 = (CMaterialAssetRe *)(uintptr_t)nodes;  // g_pMaterialAssetList
    g_uColor6_57695d = (uint8_t)st.range(0, 255);
    g_uColor5_57695f = (uint8_t)st.range(0, 255);
    g_uColor7_57695b = (uint8_t)st.range(0, 255);
    g_uColor_57697a = (uint8_t)st.range(0, 255);
    st.call<void (__attribute__((thiscall)) *)(void *, int)>(b, 0);   // RET 4, arg unused
    uint32_t hsum = 0;
    for (int i = 0; i < 4; ++i) hsum += *(uint32_t *)(b + 0x88394 + 4 * i);
    st.ret(hsum);   // = the four seeded handles iff every lookup hit
}

// ---- 0x004774a0 CD3DLineBatcher_FlushAllBuckets ----
// Mock render context at [0x005fd490] (device2): stdcall vtable stubs at
// +0x5c/+0x64/+0x68/+0x78 log every call into the compared st_polar buffer
// (arg pointers are fixed st-buffer addresses). Inputs constrained so neither
// side faults: activeBucketCount <= 8, bucketColorIndex in 0..3
// (materialHandles is 4 deep), some lineCount == 0 buckets.
static int32_t __attribute__((stdcall)) StLb_SetRenderState(void *dev, int32_t state, uint32_t val)
{
    (void)dev; st_polar_put(0x005c0000u | (uint32_t)state); st_polar_put(val); return 0;
}
static int32_t __attribute__((stdcall)) StLb_SetLightState(void *dev, int32_t idx, uint32_t val)
{
    (void)dev; st_polar_put(0x00640000u | (uint32_t)idx); st_polar_put(val); return 0;
}
static int32_t __attribute__((stdcall)) StLb_SetTransform(void *dev, int32_t xform, void *mat)
{
    (void)dev; st_polar_put(0x00680000u | (uint32_t)xform);
    st_polar_put((uint32_t)(uintptr_t)mat); return 0;
}
static int32_t __attribute__((stdcall)) StLb_DrawIndexed(void *dev, int32_t prim, int32_t vtype,
                                                         void *verts, uint32_t vcount,
                                                         void *idxs, uint32_t icount, uint32_t flags)
{
    (void)dev;
    st_polar_put(0x00780000u | (uint32_t)prim); st_polar_put((uint32_t)vtype);
    st_polar_put((uint32_t)(uintptr_t)verts);   st_polar_put(vcount);
    st_polar_put((uint32_t)(uintptr_t)idxs);    st_polar_put(icount);
    st_polar_put(flags);
    return 0;
}
RE_SELFTEST(0x004774a0, "CD3DLineBatcher_FlushAllBuckets", 200) {
    st_polar_log = (uint32_t *)st.buf(7, ST_POLAR_CAP * 4);
    st_polar_n = 0;
    void **devVtbl = (void **)st.buf(0, 0x80);
    memset(devVtbl, 0, 0x80);
    devVtbl[0x5c / 4] = (void *)&StLb_SetRenderState;
    devVtbl[0x64 / 4] = (void *)&StLb_SetLightState;
    devVtbl[0x68 / 4] = (void *)&StLb_SetTransform;
    devVtbl[0x78 / 4] = (void *)&StLb_DrawIndexed;
    void **devObj = (void **)st.buf(1, 4);
    devObj[0] = devVtbl;
    g_pRenderContext_5fd490 = (void *)(uintptr_t)devObj; // g_pRenderContext_5fd490
    g_IsSoftwareRenderer_5fdc74 = (int32_t)st.range(0, 1);      // g_bIsHardware3D (0x0e vs 0x0b arm)
    uint8_t *b = (uint8_t *)st.buf(2, 0x883a4);
    st.fill(b + 0x80000, 0x3a4);          // every counter/table field after the vertex store
    int32_t ab = (int32_t)st.range(0, 8);
    *(int32_t *)(b + 0x88280) = ab;       // activeBucketCount
    for (int i = 0; i < ab; ++i) {
        *(int32_t *)(b + 0x88180 + 4 * i) = (int32_t)st.range(0, 3);                    // bucketColorIndex
        *(int32_t *)(b + 0x88080 + 4 * i) = (i % 3 == 2) ? 0 : (int32_t)st.range(1, 40); // lineCount
        *(uint16_t *)(b + 0x80000 + 2 * i) = (uint16_t)st.range(0, 200);                // vertexCount
    }
    st.call<void (__attribute__((thiscall)) *)(void *)>(b);
    st.ret((uint32_t)st_polar_n);         // call count; args live in the compared log
}

// ---- 0x004775e0 CD3DLineBatcher_ResetBuckets ----
// Every field the body touches (and their seeds) lives in the compared
// 0x883a4 batcher buffer: vertexCount[64] @0x80000, lineCount/bucketColorIndex
// @0x88080/0x88180, activeBucketCount/currentBucket @0x88280/0x88284.
RE_SELFTEST(0x004775e0, "CD3DLineBatcher_ResetBuckets", 200) {
    uint8_t *b = (uint8_t *)st.buf(0, 0x883a4);
    st.fill(b + 0x80000, 0x80);           // vertexCount[64]
    st.fill(b + 0x88080, 0x214);          // lineCount..currentBucket (to 0x88294)
    st.call<void (__attribute__((thiscall)) *)(void *)>(b);
}

// ---- 0x00477620 CD3DLineBatcher_AddLine3D ----
// One line appended into the seeded bucket tables; inputs constrained so
// neither side faults: the read paletteToColorIndex byte is set to group 0..3,
// currentBucket[group] = a real bucket 0..63 or an exhausted >= 64, counts
// keep vertexCount <= 0x100 and (append path) lineCount < 0x80, and a new
// bucket index is always < 64 when one is opened. g_bIsHardware3D seeds both
// sides; the color table 0x00556ae0 and the strings are read-only.
RE_SELFTEST(0x00477620, "CD3DLineBatcher_AddLine3D", 300) {
    uint8_t *b = (uint8_t *)st.buf(0, 0x883a4);
    uint32_t *pts = (uint32_t *)st.buf(1, 6 * sizeof(uint32_t));
    st.fill(b + 0x80000, 0x80);           // vertexCount[64]
    st.fill(b + 0x88080, 0x214);          // lineCount..currentBucket
    st.fill(b + 0x88294, 0x100);          // paletteToColorIndex[256]
    st.fill(pts, 6 * sizeof(uint32_t));

    uint32_t colorIdx = st.rand();
    int32_t colorGroup = (int32_t)st.range(0, 3);
    *(int8_t *)(b + 0x88294 + (colorIdx & 0xff)) = (int8_t)colorGroup;
    int32_t bucketIdx = (st.range(0, 7) == 0)
        ? (int32_t)st.range(64, 70) : (int32_t)st.range(0, 63);
    *(int32_t *)(b + 0x88284 + 4 * colorGroup) = bucketIdx;
    *(int32_t *)(b + 0x88280) = (st.range(0, 3) == 0)
        ? 64 : (int32_t)st.range(4, 63);  // activeBucketCount
    if (bucketIdx < 64) {
        // cover the append path and both overflow gates (vertex > 0xfe, line >= 0x80)
        *(uint16_t *)(b + 0x80000 + 2 * bucketIdx) = (st.range(0, 2) == 0)
            ? (uint16_t)st.range(0xfe, 0x100) : (uint16_t)st.range(0, 0xfd);
        *(int32_t *)(b + 0x88080 + 4 * bucketIdx) = (st.range(0, 2) == 0)
            ? (int32_t)st.range(0x7f, 0x81) : (int32_t)st.range(0, 0x7e);
    }
    g_IsSoftwareRenderer_5fdc74 = (int32_t)st.range(0, 1);   // g_bIsHardware3D
    st.call<void (__attribute__((thiscall)) *)(
        void *, const uint32_t *, const uint32_t *, uint32_t)>(b, &pts[0], &pts[3], colorIdx);
}

// ---- 0x00477980 UnitDef_FormatStatLineByIndex (I84 chunk 1, session 414) ----
// Pure sprintf formatter: UnitDef fields at the offsets proven from the asm (no
// struct needed here), fmtTable passed in (the REAL 0x005570f8 table holds
// localized "%s"-style formats whose string args would be the int values -
// fault risk), so the test builds its own 22-entry "%d" table in st buffers.
// Cases 0..4 use float values that are multiples of 1/8 with |v| <= 100: the
// original's 80-bit FSUB g_Flt53c588 + __ftol (0x005283d0) and the rebuilt
// (int) cast under excess-precision=standard then agree (the fractional parts
// k/8 - float32(0.35) mod 1 are >= 0.025 - 6e-8 away from an integer, far more
// than the float32 rounding's 4e-6). weaponOrExtraId stays random (byte at
// +0x228): ids -128..127 index g_WeaponStatTable_5accb4 (0x005accb4) at
// +/- 0x4e00 bytes, still mapped .data, READ-ONLY for both runs. statIdx covers
// 0..21 plus >21 and negative arms (switch default / JA arm = return 1).
// No global is written by either side; the sprintf output buffer and EAX are
// compared.
RE_SELFTEST(0x00477980, "UnitDef_FormatStatLineByIndex", 400) {
    uint8_t *def = (uint8_t *)st.buf(0, 0x268);
    st.fill(def, 0x268);
    *(float *)(def + 0x0c) = (float)(int32_t)((int32_t)st.range(0, 1600) - 800) / 8.0f; // techLevelRaw
    *(float *)(def + 0x10) = (float)(int32_t)((int32_t)st.range(0, 1600) - 800) / 8.0f; // oreCost
    *(float *)(def + 0x14) = (float)(int32_t)((int32_t)st.range(0, 1600) - 800) / 8.0f; // rockCost
    *(float *)(def + 0x18) = (float)(int32_t)((int32_t)st.range(0, 1600) - 800) / 8.0f; // crystalCost
    *(float *)(def + 0x28) = (float)(int32_t)((int32_t)st.range(0, 1600) - 800) / 8.0f; // maxHp
    char *outBuf = (char *)st.buf(1, 0x40);
    st.fill(outBuf, 0x40);
    // M145-8 (review row, TRUE part): with all 22 fmts "%d" the case-0x10 leg
    // (00477a88-00477ab3: sprintf with TWO int args, def+0x25c AND def+0x260)
    // formatted/compared only the first. fmtTbl[16] now holds "%d %d" so the
    // second arg ([def+0x260]) reaches the compared output buffer. Both
    // conversions are %d (the 0x0045b5c0 precedent; Q117 caps only %f/%.1f).
    char *fmts = (char *)st.buf(2, 66 + 8);
    const char **fmtTbl = (const char **)st.buf(3, 22 * sizeof(const char *));
    for (int i = 0; i < 22; ++i) {
        fmts[i * 3 + 0] = '%';
        fmts[i * 3 + 1] = 'd';
        fmts[i * 3 + 2] = 0;
        fmtTbl[i] = &fmts[i * 3];
    }
    char *f16 = &fmts[22 * 3];                    // slot 16 gets the two-arg format
    f16[0] = '%'; f16[1] = 'd'; f16[2] = ' '; f16[3] = '%'; f16[4] = 'd'; f16[5] = 0;
    fmtTbl[16] = f16;
    int statIdx;
    int arm = (int)st.range(0, 9);
    if (arm == 0) {
        statIdx = (int)st.range(22, 40);                 // JA/default -> 1
    } else if (arm == 1) {
        statIdx = -(int)st.range(1, 100);                // negative -> default -> 1
    } else {
        statIdx = (int)st.range(0, 21);                  // proven selector groups
    }
    int r = st.call<int (__attribute__((fastcall)) *)(
        const void *, int, char *, const char *const *)>(def, statIdx, outBuf, fmtTbl);
    st.ret((uint32_t)r);
}

// ---- 0x00477fe0 CHudManager_CheckModalDialogStateChange (I84 chunk 2) ----
// Pure state diff: mask globals g_005b8868 (MP byte), g_pGameModeState_5b78d0
// byte +0x16 (st buffer), g_pWorldTerrain_5bc1f8 / g_pScreen5bbe64 (st buffers,
// byte +0x01 read), g_bSkipTerrainRender_5b7888 byte, camera [0x005bde80] = st
// buffer (mode38 +0x38, targetFortress +0x00) and its fortress st buffer
// (flags dword +0x14). All outputs land in the compared 0x13fc CHudManager
// buffer (mask +0x8c, word +0x13e4/13e6, dwords +0x11c4/11c8).
RE_SELFTEST(0x00477fe0, "CHudManager_CheckModalDialogStateChange", 300) {
    uint8_t *h = (uint8_t *)st.buf(0, 0x13fc);
    st.fill(h, 0x13fc);
    g_bMultiplayerMode_5b8868 = (uint8_t)st.range(0, 1);      // MP / pregame-build phase
    uint8_t *ms = (uint8_t *)st.buf(1, 0x20);
    st.fill(ms, 0x20);
    g_pGameModeState_5b78d0 = ms;                          // byte +0x16
    uint8_t *terr = (uint8_t *)st.buf(2, 8);
    st.fill(terr, 8);
    g_pWorldTerrain_5bc1f8 = terr;                           // byte +0x01
    uint8_t *scr = (uint8_t *)st.buf(3, 8);
    st.fill(scr, 8);
    g_pScreen5bbe64 = (ScreenView5bbe64 *)scr;                         // byte +0x01
    g_bSkipTerrainRender_5b7888 = (uint8_t)st.range(0, 1);
    uint8_t *cam = (uint8_t *)st.buf(4, 0x84);
    st.fill(cam, 0x84);
    uint8_t *fort = (uint8_t *)st.buf(5, 0x1c);
    st.fill(fort, 0x1c);                                            // flags +0x14 incl. 0x20000 bit
    if (st.range(0, 3) == 0) fort = NULL;                           // NULL-fortress arm
    *(uint32_t *)(cam + 0x38) = (uint32_t)st.range(0, 1);           // mode38 == 0 arm
    *(uintptr_t *)(cam + 0x00) = (uintptr_t)fort;                   // targetFortress
    g_pCameraController_5bde80 = (CCameraController *)(uintptr_t)cam;
    st.call<void (__attribute__((thiscall)) *)(void *)>(h);
}

// ---- 0x004780a0 CHudManager_UpdateResourceCountersState (I84 chunk 2) ----
// Gates: view g_005b7158 dword, MP g_005b8868 byte, mode-state byte +0x16 (st),
// cam st buffer + fortress st buffer. Clean seeds: +0x1d68/+0x1d6c/+0x1d70 as
// integer + k/1000 (no ULP ambiguity). M145-8 (review row, TRUE part): an arm
// now replaces ONE of the three floats by an extreme bit pattern (NaN, +INF,
// -INF, 2^31, 2^63) to exercise the __ftol out-of-int32 legs at 00478128/
// 00478152: the 1998 __ftol (0x005283d0) FISTP qword + return LOW DWORD, so
// |v| in [2^31,2^63) wraps to the low dword and NaN/|v|>=2^63 gives the
// integer-indeterminate 0x8000000000000000 -> low dword 0. The rebuilt legs
// (world.cpp) use x87_ftol, which mirrors exactly that (x87.h:31-48); the old
// bare (int32_t) casts returned 0x80000000 for the same inputs.
// Every write is inside the compared CHudManager buffer.
RE_SELFTEST(0x004780a0, "CHudManager_UpdateResourceCountersState", 300) {
    uint8_t *h = (uint8_t *)st.buf(0, 0x13fc);
    st.fill(h, 0x13fc);
    g_MapViewActive_5b7158 = (st.range(0, 2) == 0)
        ? (uint32_t)st.range(1, 4) : 0u;                            // view gate
    g_bMultiplayerMode_5b8868 = (uint8_t)st.range(0, 1);
    uint8_t *ms = (uint8_t *)st.buf(1, 0x20);
    st.fill(ms, 0x20);
    g_pGameModeState_5b78d0 = ms;
    uint8_t *cam = (uint8_t *)st.buf(2, 8);
    uint8_t *fort = (uint8_t *)st.buf(3, 0x1d74);
    st.fill(fort, 0x1d74);
    *(float *)(fort + 0x1d68) = (float)(int32_t)((int32_t)st.range(0, 1000000) - 500000)
                                + (float)st.range(0, 999) / 1000.0f;
    *(float *)(fort + 0x1d6c) = (float)(int32_t)((int32_t)st.range(0, 1000000) - 500000)
                                + (float)st.range(0, 999) / 1000.0f;
    *(float *)(fort + 0x1d70) = (float)(int32_t)((int32_t)st.range(0, 1000000) - 500000)
                                + (float)st.range(0, 999) / 1000.0f;
    if (st.range(0, 2) == 0) {          // M145-8: replace ONE leg's float by an extreme
        static const uint32_t kExtreme[5] = { 0x7FC00000u, 0x7F800000u, 0xFF800000u,
                                              0x4F000000u, 0x5F000000u };  // NaN +INF -INF 2^31 2^63
        uint32_t sel = (uint32_t)st.range(0, 2);
        uint32_t pat = (uint32_t)st.range(0, 4);
        *(uint32_t *)(fort + 0x1d68u + 4u * sel) = kExtreme[pat];
    }
    if (st.range(0, 3) == 0) fort = NULL;                           // first-arm NULL return
    *(uintptr_t *)(cam + 0x00) = (uintptr_t)fort;
    g_pCameraController_5bde80 = (CCameraController *)(uintptr_t)cam;
    st.call<void (__attribute__((thiscall)) *)(void *)>(h);
}

// ---- 0x00478410 CHudManager_UpdateSpeedIndicatorState (I84 chunk 2) ----
// f250 x 30.0f: float x float is EXACT in the x87 80-bit register (24+24 bit
// mantissa), so the original FMUL+__ftol and the rebuilt (int32_t) cast truncate
// the identical extended value. |f250| < 2e7 keeps the product inside int range
// (no __ftol out-of-range fixup path). tick/view/MP gates from the globals.
RE_SELFTEST(0x00478410, "CHudManager_UpdateSpeedIndicatorState", 300) {
    uint8_t *h = (uint8_t *)st.buf(0, 0x13fc);
    st.fill(h, 0x13fc);                                             // +0x40 speedTickHalf random
    g_5b89bc = (int32_t)((int32_t)st.range(0, 200000) - 100000); // (x+1)>>1 SAR
    g_MapViewActive_5b7158 = (st.range(0, 2) == 0)
        ? (uint32_t)st.range(1, 4) : 0u;
    g_bMultiplayerMode_5b8868 = (uint8_t)st.range(0, 1);
    uint8_t *ms = (uint8_t *)st.buf(1, 0x20);
    st.fill(ms, 0x20);
    g_pGameModeState_5b78d0 = ms;
    uint8_t *cam = (uint8_t *)st.buf(2, 8);
    uint8_t *fort = (uint8_t *)st.buf(3, 0x254);
    st.fill(fort, 0x254);
    *(float *)(fort + 0x250) = (float)(int32_t)((int32_t)st.range(0, 4000000) - 2000000)
                               + (float)st.range(0, 999) / 1000.0f;
    if (st.range(0, 3) == 0) fort = NULL;                           // 00478498 arm
    *(uintptr_t *)(cam + 0x00) = (uintptr_t)fort;
    g_pCameraController_5bde80 = (CCameraController *)(uintptr_t)cam;
    st.call<void (__attribute__((thiscall)) *)(void *)>(h);
}

// ---- 0x00478670 CHudManager_UpdateUnitPreviewState (I84 chunk 3) ----
// Every read is a seeded st buffer or a writable .data global; every write is
// inside the compared CHudManager buffer (+0x13e8 dirtyFlags, +0x13f0 preview
// ptr, +0x13f4 pitch). Def indices stay small so both sides compute the same
// 0x00576988 + idx*0x268 POINTER (never dereferenced). The vtable+0x68 virtual
// call (0047870b) lands on our own thiscall stub returning s_stUpuRepairDefIdx
// (same value on both runs), mock-vtable pattern of 0x004774a0. Pitch values
// are ONE product float32*float32 -> one rounding (x87 or SSE alike), so the
// +0x13f4 bits agree exactly. hexGrid cells are only ever 0 / coreComponent /
// our cell-unit buffer: the original derefs [cell+0x5d4] UNGUARDED, so random
// junk there would fault. cam/fort derefs: targetFortress is always the st
// fort buffer (component.h says CFortress >= 0x6784; grid ends 0x3d88,
// hexFlags ends 0x6784 - buffer sized accordingly).
static int32_t s_stUpuRepairDefIdx;   // seeded per case, read by the stub
static int32_t __attribute__((thiscall)) st_UpuGetDefIdxStub(void *)
{
    return s_stUpuRepairDefIdx;
}

RE_SELFTEST(0x00478670, "CHudManager_UpdateUnitPreviewState", 300) {
    uint8_t *h = (uint8_t *)st.buf(0, 0x13fc);
    st.fill(h, 0x13fc);                                   // dirtyFlags/previewPtr/pitch random
    g_bMultiplayerMode_5b8868 = (uint8_t)st.range(0, 1);
    uint8_t *ms = (uint8_t *)st.buf(1, 0x20);
    st.fill(ms, 0x20);
    g_pGameModeState_5b78d0 = ms;
    g_MapViewActive_5b7158 = (st.range(0, 2) == 0)
        ? (uint32_t)st.range(1, 4) : 0u;                  // early-return gate
    uint8_t *cam = (uint8_t *)st.buf(2, 0x100);
    memset(cam, 0, 0x100);
    *(int32_t *)(cam + 0x38) = st.range(0, 7);            // mode38: arms 0..4 + default JA
    if (st.range(0, 5) == 0) *(int32_t *)(cam + 0x38) = -1;  // negative -> JA (unsigned cmp)
    *(int32_t *)(cam + 0x9c) = st.range(0, 1);            // field9c (case-1 submode)
    for (int i = 0; i < 7; i++)
        *(int32_t *)(cam + 0xa4 + i * 4) = st.range(0, 200); // buildSlotIds
    if (st.range(0, 3) == 0) *(int32_t *)(cam + 0xac) = 0x7d; // reset-fill "empty" value
    *(int32_t *)(cam + 0xc0) = st.range(0, 6);            // activeBuildSlot in [0,6]
    uint8_t *fort = (uint8_t *)st.buf(3, 0x6784);
    memset(fort, 0, 0x6784);
    *(uintptr_t *)(cam + 0x00) = (uintptr_t)fort;         // targetFortress (case 4 derefs)
    g_pCameraController_5bde80 = (CCameraController *)(uintptr_t)cam;
    g_5b70a0 = st.range(0, 3);      // selection count (== 1 arms)
    uint8_t *unode = (uint8_t *)st.buf(4, 0x118);
    st.fill(unode, 0x118);
    *(int32_t *)(unode + 0x114) = ((int32_t)st.range(0, 201) - 1);      // selected node def index
    if (st.range(0, 3) == 0) unode = NULL;
    g_pSelUnitNode_5b70a8 = unode;
    uint8_t *rnode = (uint8_t *)st.buf(5, 8);
    uint32_t *vt = (uint32_t *)st.buf(6, 0x70);           // mock vtable, slot 0x68 only
    for (int i = 0; i < 28; i++) vt[i] = 0u;
    vt[0x68 / 4] = (uint32_t)(uintptr_t)(void (__attribute__((thiscall)) *)(void *))
                   &st_UpuGetDefIdxStub;                  // 0047870b CALL [EDX+0x68]
    *(uintptr_t *)(rnode + 0x00) = (uintptr_t)vt;
    if (st.range(0, 3) == 0) rnode = NULL;
    g_pSelRepairNode_5b70b0 = rnode;
    s_stUpuRepairDefIdx = ((int32_t)st.range(0, 201) - 1);
    int gx = ((int32_t)st.range(0, 35) - 2), gz = ((int32_t)st.range(0, 35) - 2);     // hex cursor bounds arms
    g_hexCursorX_5b9a30 = gx;
    g_hexCursorY_5b9a34 = gz;
    // SLOTS = 8 only: no 9th buffer. fort+0xbc coreComponent is never
    // dereferenced (pointer compare), so reuse the unode buffer as its stand-in.
    *(uintptr_t *)(fort + 0xbc) = unode ? (uintptr_t)unode : 0u; // coreComponent (+0xbc)
    uint8_t *cell = (uint8_t *)st.buf(7, 0x5d8);
    st.fill(cell, 0x5d8);
    *(int32_t *)(cell + 0x5d4) = ((int32_t)st.range(0, 201) - 1);       // cell unit def index
    if (gx >= 0 && gx < 32 && gz >= 0 && gz < 32) {
        int pick = st.range(0, 2);                        // 0 empty, 1 core, 2 real unit
        *(uint32_t *)(fort + 0x2d88 + (uint32_t)(gx * 32 + gz) * 4u) =
            (pick == 0) ? 0u : (pick == 1) ? (uint32_t)(uintptr_t)unode
                                           : (uint32_t)(uintptr_t)cell;
    }
    st.fill(fort + 0x5784, 0x1000);                       // random hexFlags (0x80000 arm)
    st.call<void (__attribute__((thiscall)) *)(void *)>(h);
}

// ---- 0x00478810 CHudManager_UpdateInspectorState (I84 chunk 4) ----
// Every write is inside the compared h buffer (+0x4c mode, +0x50..5c vals,
// +0x70..84 hover/canAfford, +0x88 untouched, +0x13e8 dirtyFlags, +0x13ec
// submode). SLOTS = 8: buffer 7 is one 0x600-byte pool carved into fnode
// (0x000: +0x31 state byte, +0xfc -> fort mock, +0x100/104 floats), snode
// (0x110: +0xfc slotIdx, +0x100 -> fort), onode (0x220, content never read),
// defm (0x230: def costs +0x10/14/18) and core (0x400: hud18 floats +0x100/104).
// FLOATS ARE SEEDED, NEVER st.fill'd: __ftol (0x005283d0) vs the C (int) cast
// agree only in range, and NaN/out-of-range would diverge. All pointer reads
// the original performs UNGUARDED (fortNode+0xfc, slot+0x100, cam->target
// Fortress, hexGrid cell) point at mocks. g_ClockPauseCount_5bd960 != 0 forces
// the static g_ClockPausedAt_5bd964 branch everywhere (timeGetTime would give
// the two runs different ms). g_bInspectorTechSpecs_5b6e90 = 0 skips the spec
// scan: it PUSHes the REAL localized fmt table 0x005570f8 with %s forms and
// real record pointers - fault risk, covered by the 0x00477980 test instead.
// Callees 0x00429f10/0x0043aec0 stay ORIGINAL on both sides (unhooked); their
// reads (fort+0x4700, fort+0x14/0x2e0 bits, ms[0x16]/[0x164], def costs) are
// all inside the seeded mocks.
RE_SELFTEST(0x00478810, "CHudManager_UpdateInspectorState", 300) {
    uint8_t *h = (uint8_t *)st.buf(0, 0x13fc);
    st.fill(h, 0x13fc);
    g_bMultiplayerMode_5b8868 = (uint8_t)st.range(0, 1);
    uint8_t *ms = (uint8_t *)st.buf(1, 0x170);            // 0x0043aec0 reads [0x164]
    st.fill(ms, 0x170);
    g_pGameModeState_5b78d0 = ms;
    g_MapViewActive_5b7158 = (st.range(0, 2) == 0)
        ? (uint32_t)st.range(1, 4) : 0u;                  // early-return gate
    uint8_t *cam = (uint8_t *)st.buf(2, 0x100);
    memset(cam, 0, 0x100);
    *(int32_t *)(cam + 0x38) = st.range(0, 7);            // mode38
    if (st.range(0, 5) == 0) *(int32_t *)(cam + 0x38) = -1;
    *(int32_t *)(cam + 0x9c) = st.range(0, 1);
    for (int i = 0; i < 7; i++)
        *(int32_t *)(cam + 0xa4 + i * 4) = st.range(0, 200); // REAL record idx (0x00429f10 derefs costs)
    *(int32_t *)(cam + 0xc0) = st.range(0, 6);
    uint8_t *fort = (uint8_t *)st.buf(3, 0x6784);
    memset(fort, 0, 0x6784);
    *(uintptr_t *)(cam + 0x00) = (uintptr_t)fort;         // targetFortress (never NULL: unguarded derefs)
    g_pCameraController_5bde80 = (CCameraController *)(uintptr_t)cam;
    g_5b70a0 = st.range(0, 4);      // hover kind
    uint8_t *f1 = (uint8_t *)st.buf(7, 0x600);
    memset(f1, 0, 0x600);
    uint8_t *fnode = f1;                                  // fortress hover node
    uint8_t *snode = f1 + 0x110;                          // build-slot hover node
    uint8_t *onode = f1 + 0x220;                          // object hover node (never read)
    uint8_t *defm = f1 + 0x230;                           // slot unitDef mock
    uint8_t *core = f1 + 0x400;                           // fort->hud18 component mock
    *(uintptr_t *)(fnode + 0xfc) = (uintptr_t)fort;       // 004788cd unguarded
    fnode[0x31] = (uint8_t)st.range(0, 1);                // 004788c2 byte state flag
    *(float *)(fnode + 0x100) = (float)(int)((int32_t)st.range(0, 6000) - 3000) + 0.5f; // half-int in ftol range
    *(float *)(fnode + 0x104) = (float)(int)((int32_t)st.range(0, 6000) - 3000) + 0.5f;
    *(int32_t *)(snode + 0xfc) = st.range(0, 15);         // slot idx
    *(uintptr_t *)(snode + 0x100) = (uintptr_t)fort;      // 00478c54 unguarded
    for (int i = 0; i < 16; i++) {                        // queue530 slots: def ptr + flags + ready
        uint8_t *slot = fort + 0x530 + i * 0x58;
        *(uintptr_t *)(slot + 0x00) = (uintptr_t)defm;
        *(uint32_t *)(slot + 0x04) = (uint32_t)((int32_t)st.range(0, 8) - 1);
        *(int32_t *)(slot + 0x14) = ((int32_t)st.range(0, 80000) - 20000);
    }
    *(float *)(defm + 0x10) = (float)st.range(0, 500);    // oreCost
    *(float *)(defm + 0x14) = (float)st.range(0, 500);    // rockCost
    *(float *)(defm + 0x18) = (float)st.range(0, 500);    // crystalCost
    *(float *)(core + 0x100) = (float)(int)((int32_t)st.range(0, 6000) - 3000) + 0.5f;
    *(float *)(core + 0x104) = (float)(int)((int32_t)st.range(0, 6000) - 3000) + 0.5f;
    *(uintptr_t *)(fort + 0x18) = (st.range(0, 4) == 0) ? 0u : (uintptr_t)core; // hud18 (mode 5/6 gate)
    // M144-46: 0047904c MOVSX [g_pHudLayout_5b6e10+0xf4] (statLinesPerPage) ran
    // faulted at 00479052 in the specArm cases; pin a layout (carved from slot
    // 7 BEFORE core+0x100/0x104 are seeded below, at f1+0x480..0x580) so the
    // SETLE completes and the clobber arm reaches CFortress_CanAffordComponent.
    uint8_t *hudLay = f1 + 0x480;
    memset(hudLay, 0, 0x100);
    *(int16_t *)(hudLay + 0xf4) = (int16_t)st.range(3, 30);                // world.cpp:8327 +0xF4
    g_pHudLayout_5b6e10 = hudLay;
    // floats/ints read across arms:
    g_nFortInspectSubmode_5b70ec = ((int32_t)st.range(0, 5) - 2);     // fort inspect submode
    *(float *)(fort + 0x1d68) = (float)(int)((int32_t)st.range(0, 6000) - 2000) + 0.5f;  // ore reserve (43aec0 ftols)
    *(float *)(fort + 0x1d6c) = (float)(int)((int32_t)st.range(0, 6000) - 2000) + 0.5f;  // crystal reserve
    *(float *)(fort + 0x1d70) = (float)(int)((int32_t)st.range(0, 6000) - 2000) + 0.5f;  // rock reserve
    *(float *)(fort + 0x0250) = (float)(int)((int32_t)st.range(0, 80) - 40);             // f250 speed (exact *30.0f)
    *(float *)(fort + 0x020c) = (float)(int)((int32_t)st.range(0, 12000) - 6000) / 1000.0f; // heading (small, bounded arm)
    *(uint32_t *)(fort + 0x02e0) = (uint32_t)((int32_t)st.range(0, 540929) - 1);   // flags2e0 (0x800 countdown, 0x20000 in 43aec0)
    *(uint32_t *)(fort + 0x0014) = (uint32_t)((int32_t)st.range(0, 8388610) - 1);  // flags (0x800000 in 43aec0)
    *(int32_t *)(fort + 0x0310) = ((int32_t)st.range(0, 4000000) - 2000000);        // timer310
    *(int32_t *)(fort + 0x0514) = st.range(0, 0xff);                  // i514 (packed byte: DIAG seed small)
    *(int32_t *)(fort + 0x0528) = st.range(0, 0xff);                  // queueCount528
    *(int32_t *)(fort + 0x3d8c) = st.range(0, 0xff);                  // componentCount
    g_bInspectorLastSpecPage_5b710c = (uint32_t)((int32_t)st.range(0, 4) - 1);      // LastSpecPage (written 0 in change arms)
    g_InspectorSpecPageIdx_5b70d8 = ((int32_t)st.range(0, 7) - 2);                 // spec page idx (mode 9 tail only)
    // M144-46: 1/8 of the cases enable the spec scan so the ECX clobber at
    // 00479043 (MOV ECX,EBX) runs: 0047907e then pushes &UnitDefs[specLineCount]
    // (not &UnitDefs[defIdx]) into CFortress_CanAffordComponent -> observable
    // at h+0x84. 0x00477980 runs ORIGINAL bytes on both sides (selftest
    // installs no hooks), so the walk is deterministic across sides. The old
    // blanket 0 (real %s fmt table fault risk) is kept for the other 7/8.
    int specArm = (st.range(0, 7) == 0);
    g_bInspectorTechSpecs_5b6e90 = (uint8_t)specArm;
    g_bInspectorHotkeys_5b6eb4 = specArm ? 0u : (uint32_t)st.range(0, 2);   // hotkey flag
    g_InspectorHotkeyVal1_5b6f08 = ((int32_t)st.range(0, 10) - 5);
    g_InspectorHotkeyVal2_5b70f0 = ((int32_t)st.range(0, 10) - 5);
    g_ClockPauseCount_5bd960 = st.range(1, 4);                  // pause count != 0 -> static nowMs
    g_ClockPausedAt_5bd964 = (uint32_t)((int32_t)st.range(0, 3100000) - 100000);
    g_ClockBaseTick_5bd968 = (uint32_t)((int32_t)st.range(0, 200000) - 100000);
    g_fHexCostFortified0_5898fc = (float)st.range(0, 1000) + 0.5f;   // land costs (43aec0 ftols reserves)
    g_fHexCostFortified1_589900 = (float)st.range(0, 1000) + 0.5f;
    g_fHexCostFortified2_589904 = (float)st.range(0, 1000) + 0.5f;
    // M144-46 NaN arms for the twelve FCOMP+TEST AH,0x1 (C0 = LT-or-NaN) guards
    // (00478c83-8cb3, 00479372-3a3, 004793e1-3ec, 00479420-42b, 0047945f-46a,
    // 00479160-220): on NaN the bit/flag follows canAfford, NOT !(a < b).
    // NaN in costs/reserves also reaches callees 0x00429f10/0x0043aec0 - both
    // sides run the SAME 1998 bytes (their ftol gives the x87 indefinite
    // pattern identically), so the result stays deterministic.
    if (st.range(0, 3) == 0)
        *(uint32_t *)(defm + 0x10 + (uint32_t)st.range(0, 2) * 4u) = 0x7fc00000u;
    if (st.range(0, 3) == 0) {
        static const uint32_t k_resOff[3] = { 0x1d68, 0x1d6c, 0x1d70 };
        *(uint32_t *)(fort + k_resOff[st.range(0, 2)]) = 0x7fc00000u;
    }
    if (st.range(0, 3) == 0) {
        int c = (int)st.range(0, 2);
        float *pc = (c == 0) ? &g_fHexCostFortified0_5898fc
                  : (c == 1) ? &g_fHexCostFortified1_589900
                             : &g_fHexCostFortified2_589904;
        *(uint32_t *)pc = 0x7fc00000u;
    }
    int gx = ((int32_t)st.range(0, 35) - 2), gz = ((int32_t)st.range(0, 35) - 2);
    g_hexCursorX_5b9a30 = gx;
    g_hexCursorY_5b9a34 = gz;
    uint8_t *unode = (uint8_t *)st.buf(4, 0x118);
    st.fill(unode, 0x118);                              // +0x20 flags, +0x104..110 floats re-seeded
    *(float *)(unode + 0x104) = (float)(int)((int32_t)st.range(0, 6000) - 3000) + 0.5f;
    *(float *)(unode + 0x108) = (float)(int)((int32_t)st.range(0, 6000) - 3000) + 0.5f;
    *(float *)(unode + 0x10c) = (float)(int)((int32_t)st.range(0, 6000) - 3000) + 0.5f;
    *(float *)(unode + 0x110) = (float)(int)((int32_t)st.range(0, 6000) - 3000) + 0.5f;
    if (st.range(0, 3) == 0) unode = NULL;
    g_pSelUnitNode_5b70a8 = unode;           // unit hover node
    g_pSelRepairNode_5b70b0 = (st.range(0, 3) == 0) ? NULL : snode;
    g_pInspectFortNode_5b70ac = (st.range(0, 2) == 0) ? NULL : fnode;
    g_pInspectObjNode_5b70b4 = (st.range(0, 3) == 0) ? NULL : onode;
    *(uintptr_t *)(fort + 0xbc) = (uintptr_t)(unode ? unode : f1); // coreComponent stand-in (compare only)
    if (gx >= 0 && gx < 32 && gz >= 0 && gz < 32) {     // hexGrid cell: compare-only values (8810 never derefs)
        int pick = st.range(0, 2);
        *(uint32_t *)(fort + 0x2d88 + (uint32_t)(gx * 32 + gz) * 4u) =
            (pick == 0) ? 0u : (pick == 1) ? (uint32_t)(uintptr_t)(unode ? unode : f1)
                                           : (uint32_t)(uintptr_t)f1;
    }
    st.fill(fort + 0x5784, 0x1000);                     // random hexFlags (0x80000 arm)
    st.call<void (__attribute__((thiscall)) *)(void *)>(h);
}

// ---- 0x00479a10 CHudManager_BlitDirtyRectsToScreen (I84 chunk 5) ----
// The only surface effects are SetRect (REAL user32 via [0x00600730], deterministic) and
// the vtable+0x14 "Blt" (6 stack args, callee pops -> stdcall RET 0x18, 00479ab7-b8):
// captured through a FAKE surface -> fake vtable in st buffers calling stBltStub, which
// records every call (count + RECT + params) into h at +0x0000/+0x010.. (9a10 never
// touches 0x000..0x511 of the hud mock). Loop order IS the point: pre-decrement TEST
// (count==1 runs once with idx 0), list1 (0x3c4, 12 max) then list2 (0xcc4, 8 max),
// destRect == srcRect == the same stack slot (values only, address not recorded).
// The g_nDrawPage_5b7bd4 == 2 merge arm runs the ORIGINAL 0x0047e410 (REbuilt and
// self-tested since I85 chunk 3): armed in 1/3 of the cases since M145-9 (session
// 592) with that test's small-coord seed rule - see the gate note in the body.
static uint8_t *s_bltSink;
static void __attribute__((stdcall)) stBltStub(void *self, const int32_t *dst, void *src,
                                               const int32_t *srcRect, uint32_t flags, void *fx)
{
    if (s_bltSink == NULL) return;
    uint32_t n = *(uint32_t *)(s_bltSink + 0x00);
    if (n < 40) {
        uint32_t *p = (uint32_t *)(s_bltSink + 0x010 + n * 0x20);
        p[0] = (uint32_t)dst[0]; p[1] = (uint32_t)dst[1];
        p[2] = (uint32_t)dst[2]; p[3] = (uint32_t)dst[3];
        p[4] = (uint32_t)(uintptr_t)self;    // fake surface (st buffer, stable)
        p[5] = (uint32_t)(uintptr_t)src;     // fake HUD cache surface
        p[6] = flags; p[7] = (uint32_t)(uintptr_t)fx;
    }
    *(uint32_t *)(s_bltSink + 0x00) = n + 1;
}
RE_SELFTEST(0x00479a10, "CHudManager_BlitDirtyRectsToScreen", 300) {
    uint8_t *h = (uint8_t *)st.buf(0, 0x13fc);
    st.fill(h, 0x13fc);
    s_bltSink = h;
    *(uint32_t *)(h + 0x0000) = 0;                      // sink count
    // M145-9 (session 592): I84 kept the g_nDrawPage_5b7bd4 == 2 merge arm out
    // ("calls ORIGINAL 0x0047e410 with unseen internals"); e410 is REbuilt and
    // self-tested since I85 chunk 3, so gate 2 now runs in 1/3 of the cases.
    // Asm THIS session (00479a10-0x00479a52): MOV AL,[0x005b7bd4] / CMP AL,0x2 /
    // JNZ 0x00479a54, then the PUSH order 00479a2f-0x00479a46 gives
    // (currList [EDI+0x13d4], currCount [EDI+0x13dc], prevList [EDI+0x11cc],
    // prevCount [EDI+0x11c4], &outList E-0x14, &outCount E-0x18) with
    // 00479a47 MOV ECX,EDI = the manager, so e410's scratch is h + 0xdc4 - inside
    // the compared 0x13fc buffer, and the merged pair is read back at 00479a4e
    // (MOV EAX,[ESP+0xc] = count) / 00479a75 (MOV EDX,[ESP+0x10] = list).
    // Seed rule of the direct e410 test (st_world.cpp:3371): coords in
    // [-100..500] x [-100..400], w/h 1..120, forced overlap -> every union bbox
    // stays < 0x01000000, so the FIRST greedy round improves; that is the only
    // path where the original writes its never-written candidate slot before
    // reading it. Counts <= 4 per side (instead of the direct test's 6) because
    // this body ITERATES the merged list: <= ~10 blits, sink cap 40.
    // ARM EVIDENCE (probe run THIS session, probe then removed): poisoning the
    // scratch h + 0xdc4 with 0xA5A5A5A5 and faulting while it stayed untouched
    // reported 21 paired faults out of the ~100 gate-2 cases - the greedy merge
    // wrote output rects there in ~79 of them (the rest take the pass-through,
    // no overlapping pair); the same seed WITHOUT the probe faults 0 times, so
    // original e410 stays clean on these inputs.
    int mergeArm = (st.range(0, 2) == 0);
    g_nDrawPage_5b7bd4 = mergeArm ? (uint8_t)2 : (uint8_t)st.range(0, 1);
    uint8_t *vt = (uint8_t *)st.buf(1, 0x18);
    *(void **)(vt + 0x14) = (void *)&stBltStub;         // vtable slot +0x14
    uint8_t *surf = (uint8_t *)st.buf(2, 8);
    *(uint8_t **)surf = vt;                             // [surf+0] = vtable (00479a98/00479aa8)
    g_pBackBuffer_5fe230 = (IDirectDrawSurface3 *)surf;               // back buffer [0x005fe230] RE-READ per iter
    g_pSurface_5fe238 = (IDirectDrawSurface3 *)st.buf(3, 8);       // HUD cache: only ever an argument
    int n1 = mergeArm ? (int)st.range(1, 4) : (int)st.range(0, 12);
    int np = mergeArm ? (int)st.range(0, 4) : (int)st.range(0, 10);
    int n2 = st.range(0, 8);
    for (int i = 0; i < 64; i++) {                      // rect lists (0x10 stride)
        int32_t *r = (int32_t *)(h + 0x0bc4 + i * 0x10);
        r[0] = (int32_t)((int32_t)st.range(0, 10000) - 5000); r[1] = (int32_t)((int32_t)st.range(0, 10000) - 5000);
        r[2] = (int32_t)((int32_t)st.range(0, 6000) - 3000); r[3] = (int32_t)((int32_t)st.range(0, 6000) - 3000);
    }
    for (int i = 0; i < 48; i++) {
        int32_t *r = (int32_t *)(h + 0x0cc4 + i * 0x10);
        r[0] = (int32_t)((int32_t)st.range(0, 10000) - 5000); r[1] = (int32_t)((int32_t)st.range(0, 10000) - 5000);
        r[2] = (int32_t)((int32_t)st.range(0, 6000) - 3000); r[3] = (int32_t)((int32_t)st.range(0, 6000) - 3000);
    }
    if (mergeArm) {   // re-seed the two MERGED lists (curr 0xbc4, prev 0x3c4) with
                      // the e410 test's small overlapping rects (see the gate note
                      // above); list2 at 0xcc4 is never merged, its wide coords stay
        for (int i = 0; i < n1; i++) {
            int32_t *r = (int32_t *)(h + 0x0bc4 + i * 0x10);
            r[0] = (int32_t)((int32_t)st.range(0, 600) - 100);
            r[1] = (int32_t)((int32_t)st.range(0, 500) - 100);
            r[2] = (int32_t)st.range(1, 120);
            r[3] = (int32_t)st.range(1, 120);
        }
        for (int i = 0; i < np; i++) {
            int32_t *r = (int32_t *)(h + 0x03c4 + i * 0x10);
            if (n1 != 0 && st.range(0, 2) == 0) {      // force an overlap: the
                int ref = (int)st.range(0, n1 - 1);    // e410 candidate path
                const int32_t *b = (const int32_t *)(h + 0x0bc4 + ref * 0x10);
                r[0] = b[0] + (int32_t)((int32_t)st.range(0, 20) - 10);
                r[1] = b[1] + (int32_t)((int32_t)st.range(0, 20) - 10);
            } else {
                r[0] = (int32_t)((int32_t)st.range(0, 600) - 100);
                r[1] = (int32_t)((int32_t)st.range(0, 500) - 100);
            }
            r[2] = (int32_t)st.range(1, 120);
            r[3] = (int32_t)st.range(1, 120);
        }
        // prev rects (0x3c4 + np*0x10 <= 0x404) are read by the merge BEFORE any
        // blit record lands in the sink area (h+0x010 + n*0x20, n <= ~18 -> 0x250).
    }
    *(void **)(h + 0x13d4) = h + 0x0bc4;                // currDirtyList1
    *(int32_t *)(h + 0x13dc) = n1;                      // currDirtyCount1
    *(void **)(h + 0x13d8) = h + 0x0cc4;                // currDirtyList2
    *(int32_t *)(h + 0x13e0) = n2;                      // currDirtyCount2
    *(void **)(h + 0x11cc) = h + 0x03c4;                // prev lists (the first pair
    *(void **)(h + 0x11d0) = h + 0x07c4;                //  merges at gate == 2)
    *(int32_t *)(h + 0x11c4) = np;                      // prevDirtyCount1
    *(int32_t *)(h + 0x11c8) = st.range(0, 10);         // prevDirtyCount2
    st.call<void (__attribute__((thiscall)) *)(void *)>(h);
}

// ---- 0x00479b50 CHudManager_EndFrameAndSwapDirtyBuffers (I84 chunk 5) ----
// Swap + SubtractRectFromDirtyList(self, 2, &vpRect). EVERY write (e160 ORIGINAL on both
// sides included: same fn, same inputs, so its output is common to both runs) lands in
// the compared h: list pointers/counts and the two WORD flags; the rect LIST2 buffer
// (h+0xcc4, 48 entries) absorbs any split rects e160 appends (seeded count <= 3).
// Viewport RECT comes from the four g_Clip* globals. The swap gate byte is 2 in ~1/3
// of the cases (else the JNZ path); list1 SWAPS, count1 is a COPY, count2 pair SWAPS.
RE_SELFTEST(0x00479b50, "CHudManager_EndFrameAndSwapDirtyBuffers", 300) {
    uint8_t *h = (uint8_t *)st.buf(0, 0x13fc);
    st.fill(h, 0x13fc);
    g_nDrawPage_5b7bd4 = (st.range(0, 2) == 0) ? (uint8_t)2 : (uint8_t)st.range(0, 1);
    g_ClipLeft_5b6d50 = (int32_t)((int32_t)st.range(0, 2000) - 800);   // g_ClipLeft
    g_ClipTop_5b6d54 = (int32_t)((int32_t)st.range(0, 2000) - 800);   // g_ClipTop
    g_ClipRight_5b6d58 = (int32_t)((int32_t)st.range(0, 2000) - 800);   // g_ClipRight
    g_ClipBottom_5b6d5c = (int32_t)((int32_t)st.range(0, 2000) - 800);   // g_ClipBottom
    for (int i = 0; i < 48; i++) {                      // list2 (target of the subtraction)
        int32_t *r = (int32_t *)(h + 0x0cc4 + i * 0x10);
        r[0] = (int32_t)((int32_t)st.range(0, 4000) - 2000); r[1] = (int32_t)((int32_t)st.range(0, 4000) - 2000);
        r[2] = (int32_t)st.range(0, 2500);    r[3] = (int32_t)st.range(0, 2500);
    }
    for (int i = 0; i < 16; i++) {                      // list1 (only swapped, never touched)
        int32_t *r = (int32_t *)(h + 0x0bc4 + i * 0x10);
        r[0] = (int32_t)((int32_t)st.range(0, 4000) - 2000); r[1] = (int32_t)((int32_t)st.range(0, 4000) - 2000);
        r[2] = (int32_t)st.range(0, 2500);    r[3] = (int32_t)st.range(0, 2500);
    }
    *(void **)(h + 0x13d4) = h + 0x0bc4;                // currDirtyList1
    *(int32_t *)(h + 0x13dc) = st.range(0, 12);         // currDirtyCount1
    *(void **)(h + 0x13d8) = h + 0x0cc4;                // currDirtyList2
    *(int32_t *)(h + 0x13e0) = st.range(0, 3);          // currDirtyCount2 (small: splits fit)
    *(void **)(h + 0x11cc) = h + 0x07c4;                // prevDirtyList1
    *(void **)(h + 0x11d0) = h + 0x03c4;                // prevDirtyList2
    *(int32_t *)(h + 0x11c4) = st.range(0, 10);         // prevDirtyCount1
    *(int32_t *)(h + 0x11c8) = st.range(0, 10);         // prevDirtyCount2
    st.call<void (__attribute__((thiscall)) *)(void *)>(h);
}

// ============================================================================
// I84 chunk 6 (M072b PREP fast path): 0x00479c00 / 0x0047a300 / 0x0047a6e0 /
// 0x0047a7e0 (0x0047a0e0 / 0x0047a9a0 come with their asm re-reads).
// The prep called these NOT TESTABLE "because 0x005b3a4c/0x005b3898/0x005b3fb0
// are NULL outside the game" - the harness seeds slots since session 418, so the
// same recording stubs used by the Draw2D tests make all six sides observable:
//   - [0x005b3a4c] blit and [0x005b3898] V-line stubs record every call;
//   - Font_DrawCenteredAtXY (ORIGINAL 0x00489f10 both sides; disassembled in
//     full this session) measures through the startup font-record .data at
//     0x005b41c8/0x005b4348 (fontIdx 0..7, read-only on both sides) and lands
//     in the [0x005b3fb0] text stub - ECX=fontIdx, EDX=color int (full 32 bits,
//     the (int8_t) sign extension of the reply is verified by the recording),
//     stack x, y, str;
//   - the dirty-rect helpers 0x0047de30/df20/df70/dfb0 are original on both sides.
//     KEY FACT, corrected in I85 chunk 3: e410's scratch is `out = ECX +
//     0xdc4` (Ghidra: local_54 = param_1_00 + 0xdc4) and BOTH callers pass
//     ECX = the MANAGER (disasm 0047e0c9/0047e014 MOV ECX,ESI in dfb0;
//     00479a47 MOV ECX,EDI in 9a10), so the scratch base is self + 0xdc4 -
//     the same base as e160's, aliasing the dirtyBufD tail. (The old reading
//     "list + 0xdc4 -> self + 0x1588" came from Ghidra's pseudo-C rendering
//     the CALL with the pushed list value in the register-arg position; the
//     0x0047dfb0 case-9 st FAIL disproved it.) So the mock h must be
//     0x1c00 bytes with the list pointers kept at h+0x7c4/h+0xbc4; the
//     scratch output lands in compared .buf memory, identical on both sides.
//     e410 output count <= countIn+2 with count seeded <= 2 -> fits 220B*? fine.
//   - st6_blit cannot record the DESC POINTER when the fn blits a stack copy (the
//     a300 tape-split tempSprite: LEA points into the function frame, which
//     legitimately differs between the original frame and ours): record a content
//     checksum for descs outside the seeded table instead (the temp content is
//     fully derived from table + h fields).
//   - st6_text masks the slot EDX to the color BYTE: the AtXY/AtPoint wrappers
//     (00489f17/00489ed7 MOV BL,DL ... 00489f36/00489ef9 MOV DL,BL) keep the
//     CALLER's stale upper 24 EDX bits, which the C rebuild cannot reproduce
//     (original leaves e.g. layout->speedLabelY there); the game renderer only
//     uses the byte (bitmap_font.cpp).
//   - CRT_sprintf writes g_MissionFileNameBuf_5bbd60 (.data, compared).
// ============================================================================
static uint8_t *s_rec6;
static uint8_t *s_tab6, *s_tab6End;
static void st6_rec(uint32_t tag, uint32_t a0, uint32_t a1,
                    uint32_t a2, uint32_t a3, uint32_t a4, uint32_t a5 = 0)
{
    uint32_t n = *(uint32_t *)s_rec6;
    if (n < 96) {
        uint32_t *p = (uint32_t *)(s_rec6 + 4 + n * 0x1c);
        p[0] = tag; p[1] = a0; p[2] = a1; p[3] = a2; p[4] = a3; p[5] = a4; p[6] = a5;
    }
    *(uint32_t *)s_rec6 = n + 1;
}
static uint32_t st6_descKey(const void *desc)
{   // pointer identity when it is a table entry; content hash when stack-local
    const uint16_t *u = (const uint16_t *)desc;
    if ((const uint8_t *)desc >= s_tab6 && (const uint8_t *)desc < s_tab6End)
        return (uint32_t)(uintptr_t)desc;
    uint32_t h = 0x9e3779b9u;
    for (int i = 0; i < 14; i++) h = h * 1664525u + u[i];
    return h;
}
static void __attribute__((fastcall)) st6_blit(int x, int y, const void *desc,
                                               const void *clip, int flag)
{   // CALL [0x005b3a4c] fastcall(x, y, desc, clip, flag) RET 0xc
    st6_rec(1, (uint32_t)x, (uint32_t)y, st6_descKey(desc),
            (uint32_t)(uintptr_t)clip, (uint32_t)flag);
}
static void __attribute__((fastcall)) st6_vline(int x, int y, int height,
                                                uint8_t color, const void *clip)
{   // CALL [0x005b3898] fastcall(x, y, h, color, clip) RET 0xc (DrawVLineFn)
    st6_rec(2, (uint32_t)x, (uint32_t)y, (uint32_t)height,
            (uint32_t)(uint8_t)color, (uint32_t)(uintptr_t)clip);
}
static void __attribute__((fastcall)) st6_text(int fontIdx, int color, int x, int y,
                                               const char *str, const void *tag)
{   // CALL [0x005b3fb0] fastcall(fontIdx, color, x, y, str, tag) RET 0x10 - SIX
    // args: the AtXY/AtPoint wrappers push FOUR (00489ee6 PUSH ECX=surf FIRST, then
    // str, y, x; 00489f2a same) and a9a0 pushes x, y, str, tag (0047aaad-ab1). A
    // 5-arg/RET-0xc stub leaves one dword on the stack and smashes the caller
    // (that is what made 0047a6e0/0x0047a7e0 crash in the first attempt).
    st6_rec(3, (uint32_t)fontIdx, (uint32_t)(uint8_t)color, (uint32_t)x, (uint32_t)y,
            (uint32_t)(uintptr_t)str, (uint32_t)(uintptr_t)tag);
}
// KEY e410 FACT proved by the disassembly THIS session (fault site 0047e8a4): the
// merge candidate loop only reaches the `MOV EDX,[ESI+8]; NEG; MOV [ESI+8]` block
// (0047e872/0047e8a4, Ghidra LAB_0047e88a) when a rect-overlap CANDIDATE is found,
// and that path consumes a frame slot Ghidra shows as never-written (local_70) -
// the ORIGINAL relies on leftover caller-frame garbage there (every original HUD
// render fn leaves table/clip pointers at that depth). No C rebuild can reproduce
// 1998 stack residue, so the CANDIDATE (rect-overlap) path of dfb0(...,1,1) is
// NOT differentially testable until 0x0047e410 itself is rebuilt (M073/I85).
// st6_spreadTab keeps every rect these fns build x-disjoint (table entry i gets
// screenX = 10000+40*i, width = 4, hotspotX = 0; the 9c00 bevel rect x=0..2 and
// top rect x = entry178..entry178+44 stay disjoint from all of them) so only the
// deterministic no-candidate append path of e410 runs. The wire's pre-existing
// entries at +-100000 never overlap either.
static void st6_spreadTab(uint8_t *tab)
{
    for (int i = 0; i < 0x3000 / 0x1c; i++) {
        *(int16_t *)(tab + i * 0x1c + 0x00) = (int16_t)(10000 + 40 * i); // screenX
        *(int16_t *)(tab + i * 0x1c + 0x08) = 4;                        // width
        *(int16_t *)(tab + i * 0x1c + 0x0C) = 0;                        // hotspotX
    }
}
static void st6_wire(uint8_t *h, re_st_ctx &st)
{
    *(void **)(h + 0x13d4) = h + 0x7c4;                // currDirtyList1
    *(int32_t *)(h + 0x13dc) = (int32_t)st.range(0, 2);
    *(void **)(h + 0x13d8) = h + 0xbc4;                // currDirtyList2
    *(int32_t *)(h + 0x13e0) = (int32_t)st.range(0, 2);
    for (int i = 0; i < 4; i++) {                      // far-away pre-existing rects
        int32_t *r1 = (int32_t *)(h + 0x7c4 + i * 0x10);
        r1[0] = 100000 + i; r1[1] = 100000; r1[2] = 100050 + i; r1[3] = 100050;
        int32_t *r2 = (int32_t *)(h + 0xbc4 + i * 0x10);
        r2[0] = -100000 - i; r2[1] = -100000; r2[2] = -100050 - i; r2[3] = -100050;
    }
}

// RE_SELFTEST_SKIP(0x00479c00): body IN FULL vs decomp/strat_all.asm THIS session
// (lines 157298..157622 read; P072a PREP was 1:1 correct). NOT differential-testable:
// EVERY arm ends in CHudManager_AddDirtyRect/df20/df70/de30 with flag2 = 1, and the
// ORIGINAL merge 0x0047e410 consumes never-written frame slots (disasm 0047e872/
// 0047e8a4: NEG [ESI+8] with ESI from an uninitialized candidate; the no-candidate
// decision 0047e8b8 reads local_58 never written on that path) - it works only on
// stale caller-frame garbage. A first harness attempt (spread-tab seeds, 0x1c00 mock
// so e410's +0xdc4 scratch is in-bounds) still diverged (original no-fault,
// rebuilt AV at 0047e8a4) for exactly that reason. UPDATE I85 chunk 3: e410 IS
// rebuilt now and its merge path passes 300 cases in the DIRECT 0x0047dfb0
// test (small coords: the first round then always improves, so the original
// side writes its slots before reading them). Tests whose ORIGINAL side runs
// original e410 over large/wrapping coords must still pin the counts to 0
// (a300 switched to st8_wireZero this chunk - its st6_wire seeds AV'd inside
// original e410 at case 53). Re-adding the SKIPped blocks (9c00/a0e0/a7e0/
// a9a0/cd00/cf00) with st8_wireZero wiring is the next chunk's job.
static void st8_wireZero(uint8_t *h);   // defined below (st8 block) - fwd decl
RE_SELFTEST(0x0047a300, "CHudManager_RenderCompassStrip", 300) {
    uint8_t *h = (uint8_t *)st.buf(0, 0x1c00);   st.fill(h, 0x1c00);
    uint8_t *tab = (uint8_t *)st.buf(1, 0x3000); st.fill(tab, 0x3000);
    s_tab6 = tab; s_tab6End = tab + 0x3000;
    uint8_t *lay = (uint8_t *)st.buf(2, 0x120);   st.fill(lay, 0x120);
    s_rec6 = (uint8_t *)st.buf(4, 96 * 0x1c + 4); *(uint32_t *)s_rec6 = 0;

    g_pUiLayoutData_5b1a5c = tab;
    g_pHudLayout_5b6e10 = lay;
    g_DrawSprite = (DrawSpriteFn)&st6_blit;
    g_MapViewActive_5b7158 = (int32_t)st.range(0, 2);     // full vs compact
    g_nHudScriptIndex_5b6f58 = (int32_t)st.range(0, 3) - 1; // wp idx >=0 arm
    *(uint32_t *)(h + 0x13e8) = (st.range(0, 3) == 0) ? 0u : 0x10u;   // dirtyFlags
    *(int32_t *)(h + 0x14) = (int32_t)st.range(0, 400);           // compassTapeOffset
    *(int32_t *)(h + 0x20) = (int32_t)st.range(0, 150);           // waypointType
    *(int32_t *)(h + 0x28) = (int32_t)st.range(0, 170);           // targetSpriteIdx
    *(int16_t *)(h + 0x13e4) = (int16_t)st.range(0, 1);           // bFullHudRedraw
    // st8_wireZero replaces st6_wire here (I85 chunk 3, e410 now REbuilt):
    // on the ORIGINAL side the chain a300 -> original dfb0 -> original e410
    // with st6_wire's 0..2 counts and +-100000 far seeds makes some round
    // skip its first improvement (a bbox of ~1.1e5 spans wraps 32-bit, the
    // waste test at 0x01000000 fails) and the decision then NEGates a
    // never-written candidate slot - case 53 AV'd at 0047e8a4. Our rebuilt
    // e410 is deterministic, so the pair no longer "faults the same way".
    // Counts pinned 0 keep the original side on the early-return append
    // path. The candidate/merge path is now covered DIRECTLY by the
    // 0x0047dfb0 test at the end of this file (small coords, counts <= 6).
    st8_wireZero(h);
    st.call<void (__attribute__((thiscall)) *)(void *)>(h);
}

// 0x0047a6e0: differential test (M145-9, session 592: BOTH bFullHudRedraw arms
// now; the partial-redraw leg adds the [0x005b3a4c] sprite blit + AddDirtyRect ->
// ORIGINAL e410, kept stable by the st8_wireZero counts-0 seed - see the note in
// the body).
// Body asm-checked IN FULL this session (decomp/strat_all.asm 158051..158126):
// dirtyFlags bit 0x20 gate; colour pick (sign of [this+0x30] -> [0x0057695d] or
// [0x0057695f]); both Font_DrawCenteredAtXY calls (measure .data + recorded slot
// args from layout +0x1C/+0x20 and +0x24/+0x28, MOVSX byte fontIdx [+0x09],
// colour (int8_t) sign extension verified) and CRT_sprintf("%d Tps" @0x005578c0)
// into 0x005bbd60.
// NOTE: the first attempt of this whole block used a 5-arg st6_text - the
// [0x005b3fb0] slot takes FOUR stack args (surf/str/y/x pushed by the AtXY/
// AtPoint wrappers, RET 0x10); the wrong stub popped short and smashed the
// caller's frame (the "illegal instruction at st-heap" faults). Fixed above;
// the earlier "226 of them faulted the same way" pass was that stub's doing.
RE_SELFTEST(0x0047a6e0, "CHudManager_RenderSpeedIndicator", 300) {
    uint8_t *h = (uint8_t *)st.buf(0, 0x1c00);   st.fill(h, 0x1c00);
    uint8_t *tab = (uint8_t *)st.buf(1, 0x3000); st.fill(tab, 0x3000);
    s_tab6 = tab; s_tab6End = tab + 0x3000;
    uint8_t *lay = (uint8_t *)st.buf(2, 0x120);   st.fill(lay, 0x120);
    s_rec6 = (uint8_t *)st.buf(4, 96 * 0x1c + 4); *(uint32_t *)s_rec6 = 0;

    g_pUiLayoutData_5b1a5c = tab;
    g_pHudLayout_5b6e10 = lay;
    g_DrawSprite = (DrawSpriteFn)&st6_blit;
    g_pfnDrawText_5b3fb0 = (DrawText2DFn)&st6_text;
    g_uColor6_57695d = (uint8_t)st.range(0, 255);   // active colour
    g_uColor5_57695f = (uint8_t)st.range(0, 255);   // dimmed colour
    lay[0x09] = (uint8_t)st.range(0, 7);                          // speedFontIdx
    *(uint32_t *)(h + 0x13e8) = (st.range(0, 3) == 0) ? 0u : 0x20u;   // dirtyFlags
    *(int32_t *)(h + 0x30) = (st.range(0, 1) ? (int32_t)st.range(0, 5000)
                                             : -(int32_t)st.range(0, 5000));
    // M145-9 (session 592): the bFullHudRedraw leg is armed BOTH ways now. Asm
    // THIS session (0047a6e0..0x0047a75c): 0047a6f3 CMP word ptr [EDI+0x13e4],0x0 /
    // 0047a6fd JNZ 0x0047a761, and the partial-redraw block is
    //   0047a6ff MOV EAX,[0x005b1a5c]; 0047a70b/12 MOVSX EDX,[EAX+0x1ab2] (y) and
    //   MOVSX ECX,[EAX+0x1ab0] (x); 0047a719 LEA ESI,[EAX+0x1ab0]; PUSH 0x0,
    //   PUSH 0x005b3f98, PUSH ESI; 0047a720 CALL [0x005b3a4c] = fastcall(x, y,
    //   desc, clip, flag) RET 0xc -> the g_DrawSprite slot the test already stubs
    //   (st6_blit, desc inside [s_tab6,s_tab6End) so the pointer is recorded);
    //   rect = x [ESI+0x0]-[ESI+0xc], y [ESI+0x2]-[ESI+0xe], w [ESI+0x8],
    //   h [ESI+0xa] (MOVSX+SUB chain 0047a726-0x0047a747, four dwords E-0x10..E-0x4);
    //   0047a752 MOV ECX,EDI + PUSH &rect,1,1 + 0047a75c CALL 0x0047dfb0
    //   = CHudManager_AddDirtyRect(self, &rect, 1, 1) -> the ORIGINAL e410 chain.
    // That chain is exactly why I84 pinned bFullHudRedraw = 1: e410 was not
    // rebuilt yet and its candidate path consumed stale frame slots (the "AV at
    // 0047e8a4" note kept below as history). e410 is REbuilt and self-tested now
    // (st_world.cpp direct test), and the 0x0047a300 precedent is reused here:
    // st8_wireZero pins the dirty-list COUNTS to 0, which keeps the original side
    // on the early-return append path, and the six desc shorts are pinned so the
    // rect is small (x/y +-400, w/h 1..120) - the e410 test's seed rule.
    *(int16_t *)(h + 0x13e4) = (int16_t)st.range(0, 1);
    if (*(int16_t *)(h + 0x13e4) == 0) {              // partial-redraw arm
        *(int16_t *)(tab + 0x1ab0) = (int16_t)((int32_t)st.range(0, 600) - 100);
        *(int16_t *)(tab + 0x1ab2) = (int16_t)((int32_t)st.range(0, 500) - 100);
        *(int16_t *)(tab + 0x1ab8) = (int16_t)st.range(1, 120);
        *(int16_t *)(tab + 0x1aba) = (int16_t)st.range(1, 120);
        *(int16_t *)(tab + 0x1abc) = (int16_t)((int32_t)st.range(0, 200) - 100);
        *(int16_t *)(tab + 0x1abe) = (int16_t)((int32_t)st.range(0, 200) - 100);
        st8_wireZero(h);
    }
    // bFullHudRedraw != 0: the bg blit + AddDirtyRect(1,1) is skipped, so e410 is
    // never reached. It had to stay out: even the SINGLE-rect append here crashed
    // the rebuilt side inside e410 (AV at 0047e8a4, original no-fault) - e410's
    // candidate path consumes stale frame slots, unstable per caller-frame layout
    // (0x0047a300 passed 300 cases with its own adds; luck of frame contents).
    // I85 history note: BOTH add-arms were to be re-checked once 0x0047e410 is
    // rebuilt - done for this function in M145-9 (the 0x00479c00/a7e0 skips stay).
    // ARM EVIDENCE (probe run THIS session, then removed): a probe that faulted
    // unless (a) exactly one kind of draw happened - the [0x005b3a4c] record tag 1
    // appears ONLY in the partial leg - and (b) list 1's count (pinned 0 by
    // st8_wireZero) became non-zero, reported 0 paired faults over 300 cases: the
    // leg and its dfb0 -> e410 chain run in every seeded case.
    st.call<void (__attribute__((thiscall)) *)(void *)>(h);
}

// RE_SELFTEST_SKIP(0x0047a7e0): body IN FULL vs decomp/strat_all.asm THIS session
// (158127..158256; P072c PREP 1:1: bit 0x40 gate; bg +0x1acc + rect only on partial
// redraw; CRT_sprintf(0x005bbd60, layout->windFmtStr [+0xB4], windSpeed [+0x34]);
// AtXY at +0x2C/+0x30, colour MOV DL,[0x0057695f] (EDX upper bits stale = windValY,
// fontIdx MOVSX byte [+0x0A]); bit 0x80: windSpeed != 0 -> rose desc (sector+0xBA)
// *0x1c blit + rect + EARLY RET (0047a91f-24), else empty compass +0x1ae8 + rect
// when partial). A no-dirty-rect seed (bFullHudRedraw != 0, windSpeed == 0 whenever
// bit 0x80 set) still diverged on case 5 in ORIGINAL-only code (AtXY/sprintf chain
// or stale-stack consumption in the 0x00489ed0/0x00471e10 area): original jumped
// into st heap garbage (AV at 0x7215xxxx) vs rebuilt PRIV_ILLEGAL in our DLL -
// same class of uninitialised-stack dependency as 0x00479c00. Revisit in I85 once
// e410 and the font stack are rebuilt; 0x0047a6e0 passes the identical chain.

// ============================================================================
// I85 chunk 1 (M073, PREP P073a/c/d/e): 0x0047aeb0 / 0047d010 / 0047d370 /
// 0x0047d590 differential tests. The PREP STEP-1 marked these NOT TESTABLE
// ("needs loaded fonts / renderer") - that is WRONG: 0x00471fa0/0x00472050 are
// REbuilt in bitmap_font.cpp (their st_bitmap_font.cpp seed is copied here),
// 0x00473e60/0x004740c0 are REbuilt Draw2D_* (world.cpp) reaching only the
// stubbed [0x005b3a40]/[0x005b3898] line slots, and [0x005b3fb0] is a writable
// .data slot. st7_text = st6_text plus a str CONTENT hash: these fns pass a
// STACK lineBuf/promptBuf whose address legitimately differs between the
// original frame and ours (same rule as the st6_descKey content hash), so the
// pointer cannot be recorded - the bytes must match. Font records 0..4 seeded
// with dwords 0..100 (height at rec+0x00, glyph widths at rec+0x08+..), and
// every layout box width is seeded >= 510 so WrapLineToWidth always advances
// (st_bitmap_font.cpp header: a first char wider than maxWidth makes the
// original CountWrappedLines hang - the seed prevents that, not the code).
// ============================================================================
static uint32_t st7_strHash(const char *s)
{   uint32_t h = 0x811c9dc5u;
    for (int i = 0; i < 512 && s[i]; ++i) h = (h ^ (uint8_t)s[i]) * 16777619u;
    return h; }
static void __attribute__((fastcall)) st7_text(int fontIdx, int color, int x, int y,
                                               const char *str, const void *tag)
{   st6_rec(4, (uint32_t)fontIdx, (uint32_t)(uint8_t)color, (uint32_t)x, (uint32_t)y,
            st7_strHash(str), (uint32_t)(uintptr_t)tag); }
static void st7_fonts(re_st_ctx &st)
{   for (uintptr_t a = 0x005b3bb8u; a < 0x005b41b8u + 5u * 0x608u; a += 4)
    *(int32_t *)(uintptr_t)a = (int32_t)st.range(0, 100); }
static void st7_layout(re_st_ctx &st, uint8_t *lay)
{   st.fill(lay, 0x120);
    *(int16_t *)(lay + 0x102) = (int16_t)(510 + st.range(0, 400));   // bannerWidthNormal
    *(int16_t *)(lay + 0x104) = (int16_t)(510 + st.range(0, 400));   // bannerWidthAlt
    *(int16_t *)(lay + 0x116) = (int16_t)(510 + st.range(0, 400));   // statusWidth (wrap)
    lay[0x0b] = (uint8_t)st.range(0, 4);   // status/objective font idx
    lay[0x0e] = (uint8_t)st.range(0, 4);   // chatFontIdx
    lay[0x0f] = (uint8_t)st.range(0, 4);   // bannerFontIdx
    lay[0x3f] = (uint8_t)st.range(0, 8); } // statusMaxLines (aeb0 clamp)
static void st7_str(re_st_ctx &st, char *p, int cap)
{   // the no-hang alphabet of st_bitmap_font.cpp (0x20..0x7e + tab + newline):
    // a segment-start control char reuses the pointer-primed charWidth, makes
    // WrapLineToWidth return 0 and CountWrappedLines spin forever (a real
    // original hang - faithful in the rebuild, not a testable input).
    int32_t len = (int32_t)st.range(0, cap);
    for (int32_t i = 0; i < len; ++i) {
        int32_t r = (int32_t)st.range(0, 96);
        p[i] = (char)(r < 95 ? 0x20 + r : (r == 95 ? 0x09 : 0x0a));
    }
    p[len] = '\0'; }

// 0x0047aeb0: FAST-PATH-audited body + differential gate. ECX = self is set by
// the a9a0 call form and never dereferenced; the EAX return (next line index)
// and the recorded [0x005b3fb0] slot draws (str by content hash) are compared.
RE_SELFTEST(0x0047aeb0, "CHudManager_RenderWrappedObjectiveText", 300) {
    uint8_t *lay = (uint8_t *)st.buf(2, 0x120); st7_layout(st, lay);
    char *text = (char *)st.buf(3, 96); st7_str(st, text, 40);
    s_rec6 = (uint8_t *)st.buf(4, 96 * 0x1c + 4); *(uint32_t *)s_rec6 = 0;
    st7_fonts(st);
    g_pHudLayout_5b6e10 = lay;
    g_pfnDrawText_5b3fb0 = (DrawText2DFn)&st7_text;
    st.call<int32_t (__attribute__((thiscall)) *)(void *, const char *,
                                                  int32_t, int32_t)>(
        (void *)NULL, text, (int32_t)st.range(0, 6), (int32_t)st.range(1, 255));
    st.ret(st_d2_n);        // (unused here; keeps the compared-log count sane)
}

// 0x0047d010: chat box. chatMgr = g_pModal573bbc slot; input string AT the
// object; +0xa0 active flag, +0xa8 recipient mode. 0x004045a0 is ORIGINAL on
// both sides (reads +0xa8, writes the stack promptBuf; st_net_chat.cpp proves
// the bounded behaviour). g_NetSession_574644 != 0 selects the header arm.
RE_SELFTEST(0x0047d010, "CHudManager_RenderChatInputBox", 300) {
    uint8_t *h = (uint8_t *)st.buf(0, 0x1c00); st.fill(h, 0x1c00);
    uint8_t *lay = (uint8_t *)st.buf(2, 0x120); st7_layout(st, lay);
    uint8_t *chat = (uint8_t *)st.buf(3, 0x110); st.fill(chat, 0x110);
    st7_str(st, (char *)chat, 60);
    *(int32_t *)(chat + 0xa0) = (st.range(0, 3) == 0) ? 0 : (int32_t)st.range(1, 5);
    *(int32_t *)(chat + 0xa8) = (int32_t)st.range(0, 7);
    st7_str(st, (char *)(h + 0x0090), 60);            // chatCachedText cache
    if (st.range(0, 1))                               // half the cases: cache match arm
        strcpy((char *)(h + 0x0090), (const char *)chat);
    *(int8_t *)(h + 0x390) =
        (st.range(0, 1)) ? (int8_t)*(int32_t *)(chat + 0xa8) : (int8_t)st.rand();
    *(int16_t *)(h + 0x13e4) = (int16_t)st.range(0, 1);   // bFullHudRedraw
    st_d2_log = (uint32_t *)st.buf(5, 512 * 4); st_d2_globals();
    s_rec6 = (uint8_t *)st.buf(6, 96 * 0x1c + 4); *(uint32_t *)s_rec6 = 0;
    st7_fonts(st);
    g_pHudLayout_5b6e10 = lay;
    g_pfnDrawText_5b3fb0 = (DrawText2DFn)&st7_text;
    *(int32_t *)g_SoftwareRenderCtx = (int32_t)((int32_t)st.range(0, 80) - 40);   // HUD cache origin
    g_HudCacheY = (int32_t)((int32_t)st.range(0, 80) - 40);
    g_NetSession_574644 = (st.range(0, 2) == 0) ? (CNetWorldSyncManager *)chat : NULL;
    g_pModal573bbc = (st.range(0, 4) == 0) ? NULL : (ModalGate573bbc *)chat;
    g_MapViewActive_5b7158 = (int32_t)st.range(0, 2);
    g_uAlertColorLo_576958 = (uint8_t)st.rand();
    g_uColor6_57695d = (uint8_t)st.rand();
    st.call<void (__attribute__((thiscall)) *)(void *)>(h);
    st.ret(st_d2_n);
}

// 0x0047d370 / 0x0047d590: banner boxes (h+0x11d4 / +0x12d4 source text,
// h+0x0190 / +0x0290 cache). d590's 1998 bug keys the empty test on the TOP
// banner source byte (0047d618), so both strings are seeded every case.
RE_SELFTEST(0x0047d370, "CHudManager_RenderTopMessageBanner", 300) {
    uint8_t *h = (uint8_t *)st.buf(0, 0x1c00); st.fill(h, 0x1c00);
    uint8_t *lay = (uint8_t *)st.buf(2, 0x120); st7_layout(st, lay);
    st7_str(st, (char *)(h + 0x11d4), 40);
    st7_str(st, (char *)(h + 0x0190), 40);
    if (st.range(0, 1)) strcpy((char *)(h + 0x0190), (const char *)(h + 0x11d4));
    *(int16_t *)(h + 0x13e4) = (int16_t)st.range(0, 1);
    st_d2_log = (uint32_t *)st.buf(5, 512 * 4); st_d2_globals();
    s_rec6 = (uint8_t *)st.buf(6, 96 * 0x1c + 4); *(uint32_t *)s_rec6 = 0;
    st7_fonts(st);
    g_pHudLayout_5b6e10 = lay;
    g_pfnDrawText_5b3fb0 = (DrawText2DFn)&st7_text;
    *(int32_t *)g_SoftwareRenderCtx = (int32_t)((int32_t)st.range(0, 80) - 40);
    g_HudCacheY = (int32_t)((int32_t)st.range(0, 80) - 40);
    g_MapViewActive_5b7158 = (int32_t)st.range(0, 2);
    g_uAlertColorLo_576958 = (uint8_t)st.rand();
    g_uColor5_57695f = (uint8_t)st.rand();
    st.call<void (__attribute__((thiscall)) *)(void *)>(h);
    st.ret(st_d2_n);
}

RE_SELFTEST(0x0047d590, "CHudManager_RenderBottomMessageBanner", 300) {
    uint8_t *h = (uint8_t *)st.buf(0, 0x1c00); st.fill(h, 0x1c00);
    uint8_t *lay = (uint8_t *)st.buf(2, 0x120); st7_layout(st, lay);
    st7_str(st, (char *)(h + 0x12d4), 40);
    st7_str(st, (char *)(h + 0x0290), 40);
    st7_str(st, (char *)(h + 0x11d4), 40);              // the d590 empty-check source
    if (st.range(0, 1)) strcpy((char *)(h + 0x0290), (const char *)(h + 0x12d4));
    *(int16_t *)(h + 0x13e4) = (int16_t)st.range(0, 1);
    st_d2_log = (uint32_t *)st.buf(5, 512 * 4); st_d2_globals();
    s_rec6 = (uint8_t *)st.buf(6, 96 * 0x1c + 4); *(uint32_t *)s_rec6 = 0;
    st7_fonts(st);
    g_pHudLayout_5b6e10 = lay;
    g_pfnDrawText_5b3fb0 = (DrawText2DFn)&st7_text;
    *(int32_t *)g_SoftwareRenderCtx = (int32_t)((int32_t)st.range(0, 80) - 40);
    g_HudCacheY = (int32_t)((int32_t)st.range(0, 80) - 40);
    g_MapViewActive_5b7158 = (int32_t)st.range(0, 2);
    g_uAlertColorLo_576958 = (uint8_t)st.rand();
    g_uColor5_57695f = (uint8_t)st.rand();
    st.call<void (__attribute__((thiscall)) *)(void *)>(h);
    st.ret(st_d2_n);
}

// RE_SELFTEST_SKIP(0x0047cd00): body IN FULL vs decomp/strat_all.asm 160901..
// 161072 THIS session (P073c PREP + Argon audit WRONG about the dirty rect:
// asm 0047ce19-52 uses WORD desc+0x10 as the x-subtrahend and desc+0x0c/0x0e as
// w/h, not hotX/hotY/w/h; the C follows the asm). NOT differentially testable:
// BOTH sprite arms end in CHudManager_AddDirtyRect(self,&rect,1,flag2!=0) and
// the flag2 path runs the ORIGINAL 0x0047e410 merge (its candidate/decision
// branch consumes never-written caller-frame slots - see the 0x00479c00 block
// above). Re-add with the st6_spreadTab disjoint seeds once 0x0047e410 is
// REbuilt (I85 chunk with e410).
// RE_SELFTEST_SKIP(0x0047cf00): body IN FULL vs decomp/strat_all.asm 161057..
// 161135 THIS session (P073c PREP 1:1; "TARGET UNAVAILABLE" at 0x00557a30 and
// the 0x00556fa0 string table proved by Ghidra read_memory). Same blocker: the
// partial-redraw bg arm ends in dfb0(self,&rect,1,1) -> e410 merge path.
// Re-test once e410 is REbuilt (seed the +0x604 table entry + dirtyFlags bit
// 0x8000 + bFullHudRedraw; the text arms need only the seeded font table).
// RE_SELFTEST_SKIP(0x0047af70): body IN FULL vs decomp/strat_all.asm 158726..
// 158927 THIS session (P073a PREP 1:1 after name mapping; repo keeps
// previewModelPtr [+0x13f0]/previewCameraPitch [+0x13f4] names - 00478670
// stores the PREVIEW POINTER, af70 just gates != 0 and forwards both dwords).
// NOT testable: it renders the LIVE 3D world through 0x0043d780 (this = *
// [0x005bde80], the camera vtable) and COM-Blt/DDBLTFX-fills the real surfaces
// [0x005fe230/234/238]; no fake can stand in for 0x0043d780.

// ============================================================================
// I85 chunk 2 (M073 PREP P073f/P073g): 0x0047d7b0/d8b0/d9a0 (chat box and the
// two message banners: SetRect + fake-surface Blt + AddDirtyRect([0x005b6dfc],
// rect, 2, 1)), 0x0047da90 (viewport border tiles + bevel lines + up to 4
// AddDirtyRect(list 1, 1) with ECX from the RE-READ global 0x005b6dfc), and
// the dirty-rect wrappers 0x0047de30/dea0/df20/df70. All bodies re-read IN
// FULL vs decomp/strat_all.asm 161765..162396 THIS session.
// The dfb0(flag2=1) chain runs the ORIGINAL 0x0047e410 merge; the st6_wire
// recipe (lists INSIDE the 0x1c00 h at +0x7c4/+0xbc4, counts 0..2, pre-seeded
// rects at +-100000) plus NEW rects seeded inside [-1000..7000] keep e410 on
// its deterministic no-candidate append path (0x0047a300 precedent above).
// da90 seed matrix: full-view = a fixed 1000x1000 frame + jitter, and exactly
// the arms of the case fire (the other viewport coord EQUALS its full coord,
// so the JLE/JGE skips hold) - strips that would touch at x=viewLeft/viewRight
// are never combined. [0x005b6dfc] must be wired to h: d7b0/d8b0/d9a0/da90
// re-read that global for the dfb0 ECX instead of using self.
// ============================================================================
static void __attribute__((fastcall)) st8_tile(int x, int y, int w, int h, int offX,
                                               int offY, int tileW, int tileH,
                                               const void *desc, const void *surf,
                                               int flag)
{   // CALL [0x005b3ec0]: fastcall ECX=x EDX=y + 9 stack args, callee pops (0x24)
    // (proved at 0047dae6-03/0047dbbd-ed/0047dcb3-d0/0047dd8d-aa: no ADD ESP).
    st6_rec(5, (uint32_t)x, (uint32_t)y, (uint32_t)w, (uint32_t)h, (uint32_t)offX,
            (uint32_t)offY);
    st6_rec(6, (uint32_t)tileW, (uint32_t)tileH, st6_descKey(desc),
            (uint32_t)(uintptr_t)surf, (uint32_t)flag);
}
static void __attribute__((fastcall)) st8_hline(int x, int width, int y,
                                                uint8_t color, const void *clip)
{   // CALL [0x005b3a40] DrawHLineFn form (0047dcf8-dfb): ECX=x EDX=width + y,color,clip
    st6_rec(7, (uint32_t)x, (uint32_t)width, (uint32_t)y, (uint32_t)color,
            (uint32_t)(uintptr_t)clip);
}
static HRESULT __stdcall st8_blt(void *self, RECT *dst, void *src, RECT *srcRect,
                                 DWORD flags, void *fx)
{   // fake back-buffer vtable slot +0x14: the RECTs live on the CALLEE frame (the
    // original frame vs ours differ in address) -> DEREF and record the values.
    st6_rec(8, (uint32_t)dst->left, (uint32_t)dst->top, (uint32_t)dst->right,
            (uint32_t)dst->bottom, (uint32_t)(uintptr_t)src, (uint32_t)flags);
    st6_rec(9, (uint32_t)srcRect->left, (uint32_t)srcRect->top,
            (uint32_t)srcRect->right, (uint32_t)srcRect->bottom,
            (uint32_t)(uintptr_t)fx, (uint32_t)(uintptr_t)self);
    return 0;
}
// common wiring for the three cache-surface blit fns (d7b0 gate added per test)
static uint8_t *s_st8Surf;
static void st8_boxSetup(re_st_ctx &st, uint8_t *h, uint8_t *lay)
{
    uint8_t *vt = (uint8_t *)st.buf(2, 0x18);
    *(void **)(vt + 0x14) = (void *)&st8_blt;
    s_st8Surf = (uint8_t *)st.buf(3, 8);
    *(uint8_t **)s_st8Surf = vt;
    s_rec6 = (uint8_t *)st.buf(4, 96 * 0x1c + 4); *(uint32_t *)s_rec6 = 0;
    g_pHudLayout_5b6e10 = lay;
    g_HudState_5b6dfc = h;              // d7b0/d8b0/d9a0 re-read this
    g_pBackBuffer_5fe230 = (IDirectDrawSurface3 *)s_st8Surf;
    g_pSurface_5fe238 = (IDirectDrawSurface3 *)st.buf(6, 8);   // source: arg only
    *(int32_t *)g_SoftwareRenderCtx = (int32_t)((int32_t)st.range(0, 680) - 40);   // g_HudCacheX
    g_HudCacheY = (int32_t)((int32_t)st.range(0, 520) - 40);   // g_HudCacheY
    // Counts pinned 0 (was st6_wire): with st6_wire's 0..2 counts the ORIGINAL
    // e410 merge reads never-written frame slots, so these three tests passed
    // or failed on stack residue. Adding -fno-strict-aliasing & co. to the
    // build (review 2026-11-09, 3.1) changed the residue and all three hit
    // the AV at 0047e8a4 on the original side. See st8_wireZero below.
    st8_wireZero(h);
}
static void st8_boxFields(re_st_ctx &st, uint8_t *h, int offX, int offY,
                          int offW, int offH)
{   // screen box fields constrained so the new rect can never reach the
    // +-100000 far seeds of st6_wire (no e410 candidate path)
    *(int32_t *)(h + offX) = (int32_t)((int32_t)st.range(0, 2500) - 500);
    *(int32_t *)(h + offY) = (int32_t)((int32_t)st.range(0, 2500) - 500);
    *(int32_t *)(h + offW) = (int32_t)st.range(10, 600);
    *(int32_t *)(h + offH) = (int32_t)st.range(10, 400);
}

// Count-pinned-0 variant of st6_wire: with currDirtyCount1/2 = 0 the e410 merge
// scan iterates over NOTHING, so its never-written candidate/decision slots
// (local_70 NEG at 0047e872/e8a4, local_58 test at 0047e8b8) can only be fed by
// the frame residue of THIS call chain, identical on both sides. The first
// targeted run proved st6_wire's 0..2 counts flip outcomes per caller-frame
// layout (da90 case 1: original wrote garbage into list1 entry 0, dea0 case 12:
// original AV at 0047e8a4, rebuilt no fault; while d7b0/d8b0/d9a0/de30/df20/df70
// passed the same wiring - luck). Appends still land in the compared h.
static void st8_wireZero(uint8_t *h)
{
    *(void **)(h + 0x13d4) = h + 0x7c4;      // currDirtyList1
    *(int32_t *)(h + 0x13dc) = 0;
    *(void **)(h + 0x13d8) = h + 0xbc4;      // currDirtyList2
    *(int32_t *)(h + 0x13e0) = 0;
}

// 0x0047d7b0: chat-manager gate (NULL / +0xa0==0 / active), then the full
// SetRect+Blt+AddDirtyRect(2,1) chain compared via s_rec6 + h.
RE_SELFTEST(0x0047d7b0, "CHudManager_BlitChatBoxToScreen", 200) {
    uint8_t *h = (uint8_t *)st.buf(0, 0x1c00); st.fill(h, 0x1c00);
    uint8_t *lay = (uint8_t *)st.buf(1, 0x120); st.fill(lay, 0x120);
    st8_boxSetup(st, h, lay);
    st8_boxFields(st, h, 0x394, 0x398, 0x39c, 0x3a0);
    uint8_t *chat = (uint8_t *)st.buf(5, 0x110); st.fill(chat, 0x110);
    *(int32_t *)(chat + 0xa0) = (st.range(0, 3) == 0) ? 0 : (int32_t)st.range(1, 9);
    g_pModal573bbc = (st.range(0, 3) == 0) ? NULL : (ModalGate573bbc *)chat;
    st.call<void (__attribute__((thiscall)) *)(void *)>(h);
}

// 0x0047d8b0 / 0x0047d9a0: banner blits; gate = source TEXT[0] (h+0x11d4 /
// h+0x12d4), box fields +0x3a4..0x3b0 / +0x3b4..0x3c0, cache offset +0xfa/+0xfc.
RE_SELFTEST(0x0047d8b0, "CHudManager_BlitTopMessageBannerToScreen", 200) {
    uint8_t *h = (uint8_t *)st.buf(0, 0x1c00); st.fill(h, 0x1c00);
    uint8_t *lay = (uint8_t *)st.buf(1, 0x120); st.fill(lay, 0x120);
    st8_boxSetup(st, h, lay);
    st8_boxFields(st, h, 0x3a4, 0x3a8, 0x3ac, 0x3b0);
    if (st.range(0, 3) == 0) h[0x11d4] = 0;
    else if (h[0x11d4] == 0) h[0x11d4] = 'T';
    st.call<void (__attribute__((thiscall)) *)(void *)>(h);
}

RE_SELFTEST(0x0047d9a0, "CHudManager_BlitBottomMessageBannerToScreen", 200) {
    uint8_t *h = (uint8_t *)st.buf(0, 0x1c00); st.fill(h, 0x1c00);
    uint8_t *lay = (uint8_t *)st.buf(1, 0x120); st.fill(lay, 0x120);
    st8_boxSetup(st, h, lay);
    st8_boxFields(st, h, 0x3b4, 0x3b8, 0x3bc, 0x3c0);
    if (st.range(0, 3) == 0) h[0x12d4] = 0;
    else if (h[0x12d4] == 0) h[0x12d4] = 'B';
    st.call<void (__attribute__((thiscall)) *)(void *)>(h);
}

// 0x0047da90: bFullHudRedraw(+0x13e4) gate; full view a jittered 1000x1000
// frame, viewport coords EQUAL the full coord unless the case shrinks them
// (so exactly the intended strips fire and stay mutually disjoint with a gap).
RE_SELFTEST(0x0047da90, "CHudManager_RenderViewportBorderFill", 300) {
    uint8_t *h = (uint8_t *)st.buf(0, 0x1c00); st.fill(h, 0x1c00);
    uint8_t *tab = (uint8_t *)st.buf(1, 0x3000); st.fill(tab, 0x3000);
    s_tab6 = tab; s_tab6End = tab + 0x3000;
    s_rec6 = (uint8_t *)st.buf(4, 96 * 0x1c + 4); *(uint32_t *)s_rec6 = 0;
    g_pUiLayoutData_5b1a5c = tab;
    g_HudState_5b6dfc = h;
    g_pfnTileSprite = (TileSpriteFn)&st8_tile;
    g_pfnDrawVLine = (DrawVLineFn)&st6_vline;
    g_pfnDrawHLine = (DrawHLineFn)&st8_hline;
    g_uColorBevel_576974 = (uint8_t)st.rand();      // bevel colour byte
    *(int16_t *)(h + 0x13e4) = (int16_t)(st.range(0, 3) == 0 ? 0 : 1);
    int32_t fullL = (int32_t)((int32_t)st.range(0, 120) - 60);
    int32_t fullT = (int32_t)((int32_t)st.range(0, 120) - 60);
    int32_t fullR = (int32_t)st.range(940, 1060);
    int32_t fullB = (int32_t)st.range(940, 1060);
    int32_t vl = fullL, vt = fullT, vr = fullR, vb = fullB;
    switch (st.range(0, 6)) {
        case 0: break;                                        // no strip
        case 1: vl += (int32_t)st.range(100, 400); break;      // left
        case 2: vr -= (int32_t)st.range(100, 400); break;      // right
        case 3: vt += (int32_t)st.range(100, 400); break;      // top
        case 4: vb -= (int32_t)st.range(100, 400); break;      // bottom
        case 5: vl += (int32_t)st.range(100, 400);
                vr -= (int32_t)st.range(100, 400); break;      // left+right
        default: vt += (int32_t)st.range(100, 400);            // top+bottom
                vb -= (int32_t)st.range(100, 400); break;
    }
    g_ClipLeft_5b6d50 = vl;   // g_ClipLeft
    g_ClipTop_5b6d54 = vt;   // g_ClipTop
    g_ClipRight_5b6d58 = vr;   // g_ClipRight
    g_ClipBottom_5b6d5c = vb;   // g_ClipBottom
    g_FullViewLeft_5b6d78 = fullL;
    g_FullViewTop_5b6d7c = fullT;
    g_FullViewRight_5b6d80 = fullR;
    g_FullViewBottom_5b6d84 = fullB;
    st8_wireZero(h);                        // counts pinned 0 - see st8_wireZero
    st.call<void (__attribute__((thiscall)) *)(void *)>(h);
}

// 0x0047de30 / 0x0047dea0: blit-desc wrappers; the st6_blit stub records the
// fastcall form, listId 0 exercises the guard (no AddDirtyRect at all).
RE_SELFTEST(0x0047de30, "CHudManager_BlitSpriteAndAddDirtyRect", 300) {
    uint8_t *h = (uint8_t *)st.buf(0, 0x1c00); st.fill(h, 0x1c00);
    uint8_t *desc = (uint8_t *)st.buf(1, 0x1c); st.fill(desc, 0x1c);
    *(int16_t *)(desc + 0x00) = (int16_t)((int32_t)st.range(0, 6000) - 1000);   // screenX
    *(int16_t *)(desc + 0x02) = (int16_t)((int32_t)st.range(0, 6000) - 1000);   // screenY
    *(int16_t *)(desc + 0x08) = (int16_t)st.range(0, 2000);       // width
    *(int16_t *)(desc + 0x0a) = (int16_t)st.range(0, 2000);       // height
    *(int16_t *)(desc + 0x0c) = (int16_t)st.range(0, 100);        // hotspotX
    *(int16_t *)(desc + 0x0e) = (int16_t)st.range(0, 100);        // hotspotY
    s_rec6 = (uint8_t *)st.buf(4, 96 * 0x1c + 4); *(uint32_t *)s_rec6 = 0;
    g_DrawSprite = (DrawSpriteFn)&st6_blit;
    st8_wireZero(h);
    st.call<void (__attribute__((thiscall)) *)(void *, const void *, const void *,
        int, int, int)>(h, desc, (const void *)st.buf(2, 8),
        (int)st.range(0, 3), (int)st.range(0, 2), (int)st.range(0, 1));
}

RE_SELFTEST(0x0047dea0, "CHudManager_BlitSpriteAtPosAndAddDirtyRect", 300) {
    uint8_t *h = (uint8_t *)st.buf(0, 0x1c00); st.fill(h, 0x1c00);
    uint8_t *desc = (uint8_t *)st.buf(1, 0x1c); st.fill(desc, 0x1c);
    *(int16_t *)(desc + 0x08) = (int16_t)st.range(0, 2000);       // width
    *(int16_t *)(desc + 0x0a) = (int16_t)st.range(0, 2000);       // height
    *(int16_t *)(desc + 0x0c) = (int16_t)st.range(0, 100);        // hotspotX
    *(int16_t *)(desc + 0x0e) = (int16_t)st.range(0, 100);        // hotspotY
    s_rec6 = (uint8_t *)st.buf(4, 96 * 0x1c + 4); *(uint32_t *)s_rec6 = 0;
    g_DrawSprite = (DrawSpriteFn)&st6_blit;
    st8_wireZero(h);
    st.call<void (__attribute__((thiscall)) *)(void *, int, int, const void *,
        const void *, int, int, int)>(h, (int)((int32_t)st.range(0, 6000) - 1000),
        (int)((int32_t)st.range(0, 6000) - 1000), desc, (const void *)st.buf(2, 8),
        (int)st.range(0, 3), (int)st.range(0, 2), (int)st.range(0, 1));
}

// 0x0047df20 / 0x0047df70: pure dirty-rect wrappers (no blit). listId seeded
// 1..2 (df20/df70 pass it straight to the original dfb0, which expects 1/2).
RE_SELFTEST(0x0047df20, "CHudManager_AddSpriteDirtyRect", 300) {
    uint8_t *h = (uint8_t *)st.buf(0, 0x1c00); st.fill(h, 0x1c00);
    uint8_t *desc = (uint8_t *)st.buf(1, 0x1c); st.fill(desc, 0x1c);
    *(int16_t *)(desc + 0x00) = (int16_t)((int32_t)st.range(0, 6000) - 1000);
    *(int16_t *)(desc + 0x02) = (int16_t)((int32_t)st.range(0, 6000) - 1000);
    *(int16_t *)(desc + 0x08) = (int16_t)st.range(0, 2000);
    *(int16_t *)(desc + 0x0a) = (int16_t)st.range(0, 2000);
    *(int16_t *)(desc + 0x0c) = (int16_t)st.range(0, 100);
    *(int16_t *)(desc + 0x0e) = (int16_t)st.range(0, 100);
    s_rec6 = (uint8_t *)st.buf(4, 96 * 0x1c + 4); *(uint32_t *)s_rec6 = 0;
    st8_wireZero(h);
    st.call<void (__attribute__((thiscall)) *)(void *, const void *, int, int)>(
        h, desc, (int)st.range(1, 2), (int)st.range(0, 1));
}

RE_SELFTEST(0x0047df70, "CHudManager_AddDirtyRectXYWH", 300) {
    uint8_t *h = (uint8_t *)st.buf(0, 0x1c00); st.fill(h, 0x1c00);
    s_rec6 = (uint8_t *)st.buf(4, 96 * 0x1c + 4); *(uint32_t *)s_rec6 = 0;
    st8_wireZero(h);
    st.call<void (__attribute__((thiscall)) *)(void *, int, int, int, int, int, int)>(
        h, (int)((int32_t)st.range(0, 6000) - 1000), (int)((int32_t)st.range(0, 6000) - 1000),
        (int)st.range(0, 2000), (int)st.range(0, 2000),
        (int)st.range(1, 2), (int)st.range(0, 1));
}

// ============================================================================
// I85 chunk 3: the dirty-list core itself - 0x0047e410 merge, 0x0047e160
// subtract, 0x0047dfb0 add - now REbuilt, so the candidate/merge path of
// e410 the ORIGINAL could only run on never-written frame slots (see the
// st6_wire comment above) is deterministic on our side. Wiring mirrors the
// game: the lists live INSIDE the 0x1c00 mock h at +0x7c4 / +0xbc4 (ctor
// 00477c9e / 00477ca4). PROVEN this session from the CALL-SITE DISASM:
// e410's ECX register arg is the manager itself (dfb0 0047e014/0047e0c9
// MOV ECX,ESI; 9a10 00479a47 MOV ECX,EDI), so its merge scratch lands at
// this + 0xdc4 (h + 0xdc4) - the SAME base as e160's scratch (Ghidra
// CHudManager_SubtractRectFromDirtyList body param_1_00 + 0xdc4), aliasing
// the dirtyBufD tail. The
// dfb0 case-9 FAIL pinned this down: original wrote the merged rect at
// h+0xdc4, the first build (ECX = list ptr) wrote it at h+0x1588. Seeds keep coords in
// [-100..620] so every union bbox stays < 0x01000000: then the FIRST e410
// round always improves, which is the only path where the original still
// reads its own never-written slot before it has been set.
// ============================================================================

// 0x0047e410: both early-return arms (count 0) plus the greedy merge over
// overlapping + disjoint seeds; outList/outCount go to their own bufs.
RE_SELFTEST(0x0047e410, "CHudManager_MergeDirtyRectLists", 300) {
    uint8_t *h = (uint8_t *)st.buf(0, 0x1c00); st.fill(h, 0x1c00);
    int32_t *list1 = (int32_t *)(h + 0x7c4);
    int32_t *list2 = (int32_t *)(h + 0xbc4);
    int32_t **outp = (int32_t **)st.buf(3, 8);
    uint32_t *countp = (uint32_t *)st.buf(4, 8);
    *outp = 0; *countp = 0;

    uint32_t count1 = st.range(0, 6);
    uint32_t count2 = st.range(0, 6);
    for (uint32_t i = 0; i < count1; ++i) {
        list1[i * 4 + 0] = (int32_t)((int32_t)st.range(0, 600) - 100);
        list1[i * 4 + 1] = (int32_t)((int32_t)st.range(0, 500) - 100);
        list1[i * 4 + 2] = (int32_t)st.range(1, 120);
        list1[i * 4 + 3] = (int32_t)st.range(1, 120);
    }
    for (uint32_t i = 0; i < count2; ++i) {
        if (count1 != 0 && st.range(0, 2) == 0) {       // force overlap w/ list1
            uint32_t ref = st.range(0, count1 - 1);
            list2[i * 4 + 0] = list1[ref * 4 + 0] + (int32_t)((int32_t)st.range(0, 20) - 10);
            list2[i * 4 + 1] = list1[ref * 4 + 1] + (int32_t)((int32_t)st.range(0, 20) - 10);
        } else {
            list2[i * 4 + 0] = (int32_t)((int32_t)st.range(0, 600) - 100);
            list2[i * 4 + 1] = (int32_t)((int32_t)st.range(0, 500) - 100);
        }
        list2[i * 4 + 2] = (int32_t)st.range(1, 120);
        list2[i * 4 + 3] = (int32_t)st.range(1, 120);
    }

    st.call<void (__attribute__((thiscall)) *)(void *, int32_t *, uint32_t,
        int32_t *, uint32_t, int32_t **, uint32_t *)>(
        h, list1, count1, list2, count2, outp, countp);       // ECX = manager,
        // scratch h + 0xdc4 (the game base; e410's body only ever uses
        // ECX + 0xdc4, so any base in compared memory is a valid wiring)
}

// 0x0047e160: keep/split a list against a random subRect (idx 1 or 2, like
// the 00479b89 call site); scratch h + 0xdc4, list back-copy and counts all
// inside the compared h.
RE_SELFTEST(0x0047e160, "CHudManager_SubtractRectFromDirtyList", 300) {
    uint8_t *h = (uint8_t *)st.buf(0, 0x1c00); st.fill(h, 0x1c00);
    *(void **)(h + 0x13d4) = h + 0x7c4;
    *(void **)(h + 0x13d8) = h + 0xbc4;
    *(int32_t *)(h + 0x13dc) = (int32_t)st.range(0, 6);
    *(int32_t *)(h + 0x13e0) = (int32_t)st.range(0, 6);
    int32_t *lists[2] = { (int32_t *)(h + 0x7c4), (int32_t *)(h + 0xbc4) };
    uint32_t counts[2] = { (uint32_t)*(int32_t *)(h + 0x13dc),
                           (uint32_t)*(int32_t *)(h + 0x13e0) };
    for (int li = 0; li < 2; li++)
        for (uint32_t i = 0; i < counts[li]; ++i) {
            lists[li][i * 4 + 0] = (int32_t)((int32_t)st.range(0, 600) - 100);
            lists[li][i * 4 + 1] = (int32_t)((int32_t)st.range(0, 500) - 100);
            lists[li][i * 4 + 2] = (int32_t)st.range(1, 120);
            lists[li][i * 4 + 3] = (int32_t)st.range(1, 120);
        }
    int32_t *sub = (int32_t *)st.buf(3, 0x10);
    sub[0] = (int32_t)((int32_t)st.range(0, 600) - 100);
    sub[1] = (int32_t)((int32_t)st.range(0, 500) - 100);
    sub[2] = (int32_t)st.range(1, 120);
    sub[3] = (int32_t)st.range(1, 120);
    int listIdx = (int)st.range(1, 2);

    st.call<void (__attribute__((thiscall)) *)(void *, int, const int32_t *)>(
        h, listIdx, sub);
}

// 0x0047dfb0: interlace gate 0x00574afc (saved/restored, projectile.cpp's
// g_ClipEnabled_574afc), listIdx 0..3 (0/3 = the no-op dispatch arms),
// mergeFlag 0/1. On merge the rebuild runs OUR e410 (ECX = h, scratch
// h + 0xdc4) where the original chain runs the original pair; counts up to
// 6 with overlapping seeds hit the candidate path (blocked pre-rebuild).
RE_SELFTEST(0x0047dfb0, "CHudManager_AddDirtyRect", 300) {
    uint8_t *h = (uint8_t *)st.buf(0, 0x1c00); st.fill(h, 0x1c00);
    *(void **)(h + 0x13d4) = h + 0x7c4;
    *(void **)(h + 0x13d8) = h + 0xbc4;
    *(int32_t *)(h + 0x13dc) = (int32_t)st.range(0, 6);
    *(int32_t *)(h + 0x13e0) = (int32_t)st.range(0, 6);
    int32_t *lists[2] = { (int32_t *)(h + 0x7c4), (int32_t *)(h + 0xbc4) };
    uint32_t counts[2] = { (uint32_t)*(int32_t *)(h + 0x13dc),
                           (uint32_t)*(int32_t *)(h + 0x13e0) };
    for (int li = 0; li < 2; li++)
        for (uint32_t i = 0; i < counts[li]; ++i) {
            lists[li][i * 4 + 0] = (int32_t)((int32_t)st.range(0, 600) - 100);
            lists[li][i * 4 + 1] = (int32_t)((int32_t)st.range(0, 500) - 100);
            lists[li][i * 4 + 2] = (int32_t)st.range(1, 120);
            lists[li][i * 4 + 3] = (int32_t)st.range(1, 120);
        }
    int32_t *rect = (int32_t *)st.buf(3, 0x10);
    if (st.range(0, 1) && counts[0] != 0) {            // overlap list1[0]
        rect[0] = lists[0][0] + (int32_t)((int32_t)st.range(0, 20) - 10);
        rect[1] = lists[0][1] + (int32_t)((int32_t)st.range(0, 20) - 10);
    } else {
        rect[0] = (int32_t)((int32_t)st.range(0, 600) - 100);
        rect[1] = (int32_t)((int32_t)st.range(0, 500) - 100);
    }
    rect[2] = (int32_t)st.range(1, 120);
    rect[3] = (int32_t)st.range(1, 120);

    int32_t oldGate = g_ClipEnabled_574afc;
    g_ClipEnabled_574afc = (int32_t)st.range(0, 1);
    int listIdx = (int)st.range(0, 3);
    int mergeFlag = (int)st.range(0, 1);

    st.call<void (__attribute__((thiscall)) *)(void *, int32_t *, int, int)>(
        h, rect, listIdx, mergeFlag);

    g_ClipEnabled_574afc = oldGate;
}

// ===========================================================================
// I86 chunk 1 (M074, PREP P074a/P074b/P074c). The [0x005bde80] slot is read as a
// PLAIN pointer (asm MOV EAX,[0x005bde80]; single deref, see world.cpp Cheat_
// ExecuteByIndex comment) - the slot value itself is the fortress/camera object.
// RE_SELFTEST_SKIP-style notes for the two heap-bound functions:
//   0x0047f700 (flags&1 -> Mem_Free 0x00523220) and
//   0x0047f7d0 (Mem_Alloc 0x00523420 + live CUiBuildListRootNode_ctor 0x00483aa0)
//   - harness cannot mirror game-heap alloc/free (st_projectile.cpp:331,
//   st_net_transport.cpp:112 precedents); bodies re-read against
//   decomp/strat_all.asm THIS session instead (world.cpp per-function comments).
// ===========================================================================

// 0x0047e960: dirty statusPanelModeChanged (+0x48) iff [0x005b6f50] == arg mode.
typedef void (__attribute__((thiscall)) *StHudInvIfMode_t)(void *, int32_t);
RE_SELFTEST(0x0047e960, "CHudManager_InvalidateStatusPanelIfMode", 300)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x4c);
    st.fill(self, 0x4c);

    int32_t oldMode = g_nCurHudTab_5b6f50;
    int32_t globalMode = (int32_t)st.rand();
    g_nCurHudTab_5b6f50 = globalMode;
    int32_t argMode = st.range(0, 1) ? globalMode : (int32_t)st.rand();

    st.call<StHudInvIfMode_t>(self, argMode);

    g_nCurHudTab_5b6f50 = oldMode;
}

// 0x0047e980: unconditional store of 1 at self+0x48.
typedef void (__attribute__((thiscall)) *StHudInv_t)(void *);
RE_SELFTEST(0x0047e980, "CHudManager_InvalidateStatusPanel", 300)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x4c);
    st.fill(self, 0x4c);
    st.call<StHudInv_t>(self);
}

// 0x0047e990: cheat dispatcher. Gates: index 5 forces design/mode=1 (skips the
// live CFortress_UpgradeFloatstone), 8/9 NULL the radar slot (skips ZoomIn/Out),
// 10/11 NULL the stats slot (skips the four REbuilt 0x0051b4xx setters); tech is
// seeded >= 8 so case 6 early-outs BEFORE RebuildFortBuildTree (0x0047f7d0, heap).
// Resource floats sanitized so x87 FSUB never traps on NaN/denormal residue.
typedef char *(__attribute__((fastcall)) *StCheatExec_t)(uint32_t);
RE_SELFTEST(0x0047e990, "Cheat_ExecuteByIndex", 500)
{
    uint8_t *fort = (uint8_t *)st.buf(0, 0x1d80);
    st.fill(fort, 0x1d80);
    uint8_t *worldSim = (uint8_t *)st.buf(2, 0x20);
    st.fill(worldSim, 0x20);
    uint8_t *radar = (uint8_t *)st.buf(3, 0x10);
    st.fill(radar, 0x10);
    uint8_t *statsScreen = (uint8_t *)st.buf(4, 0x30);
    st.fill(statsScreen, 0x30);
    uint8_t *playerStats = (uint8_t *)st.buf(5, 8 * 0xb4);
    st.fill(playerStats, 8 * 0xb4);
    statsScreen[0x02] = (uint8_t)st.range(0, 7);
    *(uint8_t **)(statsScreen + 0x28) = playerStats;

    *(float *)(fort + 0x1d68) = (float)((int32_t)st.range(0, 200000) - 50000);
    *(float *)(fort + 0x1d6c) = (float)((int32_t)st.range(0, 200000) - 50000);
    *(float *)(fort + 0x1d70) = (float)((int32_t)st.range(0, 200000) - 50000);
    *(float *)(fort + 0x1d74) = (float)st.range(8, 12);

    uint32_t cheatIndex = st.range(0, 32);
    // M144-47 (row 0x0047e990): 1 in 6 cases runs case 6 with tech = NaN.
    // 0047ebd3-de (FCOMP [0x0053c5c0]=8.0; TEST AH,0x1; JZ 0x0047ec7b): the
    // "already maxed" return needs C0 == 0, i.e. ORDERED tech >= 8.0, so NaN
    // falls through to the double-increment + RebuildFortBuildTree chain (the
    // old `!(*tech < 8)` C guard returned early). The chain runs IDENTICAL
    // 1998 bytes on both sides (0x0047f7d0 un-rebuilt) and 0x00483aa0 stores
    // a fresh HEAP node pointer into fort+0x1c - nulled after the call,
    // identically on both sides (st.buf slots are memcmp'd raw).
    int armCase6Nan = (int)st.range(0, 5);
    if (armCase6Nan == 0) {
        cheatIndex = 6;
        *(float *)(fort + 0x1d74) = __builtin_nanf("");
    }

    // TWO-LEVEL slot (asm 0047ea22-2a): [0x005bde80] itself must point at a
    // readable slot whose +0 holds the fortress; the original faults (MOV EAX,
    // [reg]) if the slot value is NULL, so the controller pointer is always
    // valid and only the fort pointer inside it is NULLed half the time.
    uint8_t *controller = (uint8_t *)st.buf(6, 0x10);
    st.fill(controller, 0x10);
    *(uint8_t **)(controller + 0x00) =
        (armCase6Nan == 0 || st.range(0, 4) != 0) ? fort : NULL;

    void *oSlot5bde80 = g_pCameraController_5bde80;
    uint8_t *oWorldSim = g_pGameModeState_5b78d0;
    uint8_t oMode5b8868 = g_bMultiplayerMode_5b8868;
    int32_t oHalted = g_bAIDisabled_574b50;
    int32_t oInstant = g_bInstantEndTrigger_574b80;
    void *oRadar = g_pFocusObj_5b6ed0;
    void *oStats = g_GameStats_5bc4a8;

    g_pCameraController_5bde80 = (CCameraController *)controller;
    g_pGameModeState_5b78d0 = worldSim;
    g_bMultiplayerMode_5b8868 =
        (armCase6Nan == 0) ? 0 : (uint8_t)st.range(0, 1);
    g_bAIDisabled_574b50 = (int32_t)st.range(0, 1);
    g_bInstantEndTrigger_574b80 = 0;
    if (cheatIndex == 5) g_bMultiplayerMode_5b8868 = 1;
    g_pFocusObj_5b6ed0 =
        (cheatIndex == 8 || cheatIndex == 9) ? NULL
                                             : (st.range(0, 3) ? (void *)radar : NULL);
    g_GameStats_5bc4a8 =
        (cheatIndex == 10 || cheatIndex == 11) ? NULL
                                               : (st.range(0, 3) ? (void *)statsScreen : NULL);

    char *retStr = st.call<StCheatExec_t>(cheatIndex);
    if (armCase6Nan == 0)
        *(uint32_t *)(fort + 0x1c) = 0;   // heap node pointer from 0x00483aa0
    st.ret(retStr);

    g_pCameraController_5bde80 = (CCameraController *)oSlot5bde80;
    g_pGameModeState_5b78d0 = oWorldSim;
    g_bMultiplayerMode_5b8868 = oMode5b8868;
    g_bAIDisabled_574b50 = oHalted;
    g_bInstantEndTrigger_574b80 = oInstant;
    g_pFocusObj_5b6ed0 = oRadar;
    g_GameStats_5bc4a8 = oStats;
}

// 0x0047f3e0: XOR-0xBA cheat-word table walk + stricmp. Input prefixed '#' so no
// seed matches one of the 30 English words (that would run Cheat_ExecuteByIndex
// on this fixture's half-live globals); the full 30-entry decode loop still runs.
typedef const char *(__attribute__((fastcall)) *StCheatDecode_t)(const char *);
RE_SELFTEST(0x0047f3e0, "Cheat_DecodeAndExecuteString", 200)
{
    char *input = (char *)st.buf(0, 48);
    st.fill(input, 48);
    input[0] = '#';
    input[st.range(1, 46)] = '\0';

    int32_t oldSession = (int32_t)(uintptr_t)g_NetSession_574644;
    g_NetSession_574644 =
        (st.range(0, 3) == 0) ? (CNetWorldSyncManager *)(uintptr_t)st.rand() : NULL;

    st.ret(st.call<StCheatDecode_t>(input));

    g_NetSession_574644 = (CNetWorldSyncManager *)(uintptr_t)oldSession;
}

// 0x0047f600: base ctor - sibling/parent linking, defaults, panel-id slot
// [0x005b70f4] + window table [0x005b6e98][panelId], HUD word dirty at
// hud+0x13e6 (fake hud buffer).
typedef void *(__attribute__((thiscall)) *StUiNodeCtor_t)(void *, void *, void *);
RE_SELFTEST(0x0047f600, "CUiTreeNode_ctor", 300)
{
    uint8_t *nodes = (uint8_t *)st.buf(0, 4 * 0xfc);
    st.fill(nodes, 4 * 0xfc);
    uint8_t *hud = (uint8_t *)st.buf(1, 0x13e8);
    st.fill(hud, 0x13e8);

    uint8_t *self = nodes;
    uint8_t *parent = (st.range(0, 1) != 0) ? (nodes + 0xfc) : NULL;
    uint8_t *insertAfter = (st.range(0, 1) != 0) ? (nodes + 2 * 0xfc) : NULL;
    uint8_t *otherNode = (st.range(0, 1) != 0) ? (nodes + 3 * 0xfc) : NULL;

    if (parent != NULL) *(void **)(parent + 0x0c) = otherNode;        // m_pFirstChild
    if (insertAfter != NULL) *(void **)(insertAfter + 0x08) = otherNode; // m_pNextSibling

    int32_t panelId = (int32_t)st.range(0, 3);
    int32_t oPanelId = g_nCurTreePanelId_5b70f4;
    void *oHud = g_HudState_5b6dfc;
    uint32_t oSlot = RE_GLOBAL(uint32_t, 0x005b6e98 + panelId * 4);
    g_nCurTreePanelId_5b70f4 = panelId;
    RE_GLOBAL(uint32_t, 0x005b6e98 + panelId * 4) = st.rand();
    g_HudState_5b6dfc = hud;

    st.ret(st.call<StUiNodeCtor_t>(self, parent, insertAfter));

    g_nCurTreePanelId_5b70f4 = oPanelId;
    g_HudState_5b6dfc = oHud;
    RE_GLOBAL(uint32_t, 0x005b6e98 + panelId * 4) = oSlot;
}

// 0x0047f720: base dtor - vtable restore, five global slot clears, sibling/parent
// unlink, child loop (child seeded NULL: the virtual ScalarDeletingDtor would free
// on the game heap), hud word store at +0x13e6.
typedef void (__attribute__((thiscall)) *StUiNodeDtor_t)(void *);
RE_SELFTEST(0x0047f720, "CUiTreeNode_dtor", 300)
{
    uint8_t *nodes = (uint8_t *)st.buf(0, 4 * 0xfc);
    st.fill(nodes, 4 * 0xfc);
    uint8_t *hud = (uint8_t *)st.buf(1, 0x13e8);
    st.fill(hud, 0x13e8);

    uint8_t *self = nodes;
    void *prev = (st.range(0, 1) != 0) ? (void *)(nodes + 0xfc) : NULL;
    void *next = (st.range(0, 1) != 0) ? (void *)(nodes + 2 * 0xfc) : NULL;
    void *parent = (st.range(0, 1) != 0) ? (void *)(nodes + 3 * 0xfc) : NULL;

    *(void **)(self + 0x04) = prev;      // m_pPrevSibling
    *(void **)(self + 0x08) = next;      // m_pNextSibling
    *(void **)(self + 0x0c) = NULL;      // m_pFirstChild
    *(void **)(self + 0x10) = parent;    // m_pParent

    void *o0 = g_HudState_5b6dfc, *o1 = g_pActiveUiNode_5b6ed8;
    void *o2 = g_pSelUnitNode_5b70a8, *o3 = g_pInspectFortNode_5b70ac;
    void *o4 = g_pSelRepairNode_5b70b0, *o5 = g_pInspectObjNode_5b70b4;
    void *alt = (st.range(0, 1) != 0) ? (void *)self : prev;
    g_HudState_5b6dfc = hud;
    g_pActiveUiNode_5b6ed8 = alt;
    g_pSelUnitNode_5b70a8 = (uint8_t *)alt;
    g_pInspectFortNode_5b70ac = (uint8_t *)alt;
    g_pSelRepairNode_5b70b0 = (uint8_t *)alt;
    g_pInspectObjNode_5b70b4 = (uint8_t *)alt;

    st.call<StUiNodeDtor_t>(self);

    g_HudState_5b6dfc = o0; g_pActiveUiNode_5b6ed8 = o1;
    g_pSelUnitNode_5b70a8 = (uint8_t *)o2; g_pInspectFortNode_5b70ac = (uint8_t *)o3;
    g_pSelRepairNode_5b70b0 = (uint8_t *)o4; g_pInspectObjNode_5b70b4 = (uint8_t *)o5;
}

// ---- I86 chunk 2 (M074 P074d/P074f): CUiTreeNode layout/render/hit-test/deselect ----
// Shared fixtures below: StUiTreeNode mirrors the world.cpp CUiTreeNode layout
// (+0x04/+0x08/+0x0c/+0x10 list pointers, +0x14 flatIndex, +0x18/+0x1c are the mock
// logging slots, +0x20 stateFlags, +0x30 nodeType, +0x31 leaf-selectable);
// StUiTreeNodeVtable keeps the slots this chunk calls through the vtable
// (Layout +0x0c, Render +0x10, HitTest +0x18, OnSelectionChanged +0x38,
// ClearSelectionState +0x3c, DeselectAllRecursive +0x48).
// NOT self-tested: 0x0047f820/0x0047f900 (Mem_Alloc game heap + real
// CUiFortressNode_ctor 0x00482300 / virtual ScalarDeletingDtor free) - bodies are
// asm-checked IN FULL (session 424 f700/f7d0 precedent).

struct StUiTreeNode2;
struct StUiTreeNodeVtable2 {
    void *unk_00[3];   // +0x00 ScalarDeletingDtor, +0x04, +0x08
    int32_t (__attribute__((thiscall)) *LayoutNode)(StUiTreeNode2 *self, int32_t y);            // +0x0c
    int32_t (__attribute__((thiscall)) *RenderNode)(StUiTreeNode2 *self, int32_t x, int32_t y); // +0x10
    void *unk_14;      // +0x14
    int32_t (__attribute__((thiscall)) *HitTestNode)(StUiTreeNode2 *self, int32_t baseX, int32_t baseY, int32_t mouseX, int32_t mouseY, StUiTreeNode2 **outHit); // +0x18
    int32_t (__attribute__((thiscall)) *BoxSelectNode)(StUiTreeNode2 *self, int32_t baseX, int32_t baseY, int32_t *pCount, int32_t arg4, int32_t arg5); // +0x1c (chunk 3)
    void *unk_20[3];   // +0x20..+0x27
    int32_t (__attribute__((thiscall)) *HitTest3DBracket)(StUiTreeNode2 *self, int32_t x, int32_t y, int32_t *pOutFlag); // +0x2c (base table 0x0053c610+0x2c = 0x00481e80, Ghidra read_memory THIS session)
    void *unk_30[2];   // +0x30..+0x37
    void (__attribute__((thiscall)) *OnSelectionChanged)(StUiTreeNode2 *self);      // +0x38
    void (__attribute__((thiscall)) *ClearSelectionState)(StUiTreeNode2 *self);     // +0x3c
    void *unk_40[2];   // +0x40..+0x47
    void (__attribute__((thiscall)) *DeselectAllRecursive)(StUiTreeNode2 *self, int32_t bForce); // +0x48
};
static_assert(sizeof(StUiTreeNodeVtable2) == 0x4c, "st vtable size");
static_assert(offsetof(StUiTreeNodeVtable2, LayoutNode) == 0x0c, "");
static_assert(offsetof(StUiTreeNodeVtable2, RenderNode) == 0x10, "");
static_assert(offsetof(StUiTreeNodeVtable2, HitTestNode) == 0x18, "");
static_assert(offsetof(StUiTreeNodeVtable2, BoxSelectNode) == 0x1c, "");
static_assert(offsetof(StUiTreeNodeVtable2, HitTest3DBracket) == 0x2c, "");
static_assert(offsetof(StUiTreeNodeVtable2, OnSelectionChanged) == 0x38, "");
static_assert(offsetof(StUiTreeNodeVtable2, ClearSelectionState) == 0x3c, "");
static_assert(offsetof(StUiTreeNodeVtable2, DeselectAllRecursive) == 0x48, "");

#pragma pack(push, 1)
struct StUiTreeNode2 {
    StUiTreeNodeVtable2 *vftable;    // +0x00
    StUiTreeNode2 *m_pPrevSibling;   // +0x04
    StUiTreeNode2 *m_pNextSibling;   // +0x08
    StUiTreeNode2 *m_pFirstChild;    // +0x0c
    StUiTreeNode2 *m_pParent;        // +0x10
    int32_t      m_nFlatIndex;       // +0x14
    int32_t      m_nLoggedX;         // +0x18 mock records
    int32_t      m_nLoggedY;         // +0x1c mock records
    uint32_t     m_uStateFlags;      // +0x20
    uint8_t      unk_24[0x0c];       // +0x24..+0x2f
    int8_t       m_nNodeType;        // +0x30
    uint8_t      m_bIsLeafSelectable;// +0x31
    uint8_t      unk_32[0xa6];       // +0x32..+0xd7
    void        *m_pClipRect;        // +0xd8 (chunk 3 fields)
    int32_t      m_nTreePanelId;     // +0xdc
    int32_t      m_bHas3DBracket;    // +0xe0
    int32_t      m_nBracketBounds[4];// +0xe4..+0xf0
    int32_t      m_nBracketDepth;    // +0xf4
    int32_t      m_nFieldF8;         // +0xf8
};
#pragma pack(pop)
static_assert(sizeof(StUiTreeNode2) == 0xfc, "st node size");
static_assert(offsetof(StUiTreeNode2, m_pNextSibling) == 0x08, "");
static_assert(offsetof(StUiTreeNode2, m_pFirstChild) == 0x0c, "");
static_assert(offsetof(StUiTreeNode2, m_pParent) == 0x10, "");
static_assert(offsetof(StUiTreeNode2, m_uStateFlags) == 0x20, "");
static_assert(offsetof(StUiTreeNode2, m_nNodeType) == 0x30, "");
static_assert(offsetof(StUiTreeNode2, m_bIsLeafSelectable) == 0x31, "");
static_assert(offsetof(StUiTreeNode2, m_pClipRect) == 0xd8, "");
static_assert(offsetof(StUiTreeNode2, m_bHas3DBracket) == 0xe0, "");
static_assert(offsetof(StUiTreeNode2, m_nBracketDepth) == 0xf4, "");

// Mock vtable handlers: both sides call these SAME static stubs through the node's
// vftable; they log the (baseX, baseY) they were passed (buffer compare catches any
// difference in how the walk threads y) and return y +/- m_nFlatIndex so a wrongly
// ignored vs threaded return shows up on the next sibling's logged Y.
static int32_t __attribute__((thiscall)) StMock2_LayoutNode(StUiTreeNode2 *self, int32_t y)
{
    self->m_nLoggedY = y;
    return y + self->m_nFlatIndex;
}
static int32_t __attribute__((thiscall)) StMock2_RenderNode(StUiTreeNode2 *self, int32_t x, int32_t y)
{
    self->m_nLoggedX = x;
    self->m_nLoggedY = y;
    return y + self->m_nFlatIndex;
}
static int32_t __attribute__((thiscall)) StMock2_HitTestNode(StUiTreeNode2 *self, int32_t baseX, int32_t baseY, int32_t mouseX, int32_t mouseY, StUiTreeNode2 **outHit)
{
    (void)mouseX; (void)mouseY;
    self->m_nLoggedX = baseX;
    self->m_nLoggedY = baseY;
    if (self->m_nFlatIndex == 7)          // the "hit" marker node
        *outHit = self;
    return baseY - self->m_nFlatIndex;
}

// 0x0047f9f0: layout walk over up to 6 children, mock threads y; logged y values
// and the return (y-startY)+8 compared. P074d.
typedef int32_t (__attribute__((thiscall)) *StLayoutChildren_t)(StUiTreeNode2 *, int32_t);
RE_SELFTEST(0x0047f9f0, "CUiTreeNode_LayoutChildrenRecursive", 300)
{
    StUiTreeNodeVtable2 *vtbl = (StUiTreeNodeVtable2 *)st.buf(0, sizeof(StUiTreeNodeVtable2));
    memset(vtbl, 0, sizeof(StUiTreeNodeVtable2));
    vtbl->LayoutNode = &StMock2_LayoutNode;

    StUiTreeNode2 *nodes = (StUiTreeNode2 *)st.buf(1, 8 * sizeof(StUiTreeNode2));
    st.fill(nodes, 8 * sizeof(StUiTreeNode2));

    int count = (int)st.range(0, 6);
    nodes[0].vftable = vtbl;
    nodes[0].m_pFirstChild = (count > 0) ? &nodes[1] : NULL;
    for (int i = 1; i <= count; ++i) {
        nodes[i].vftable = vtbl;
        nodes[i].m_nFlatIndex = (int32_t)st.range(0, 50) - 10;
        nodes[i].m_pNextSibling = (i < count) ? &nodes[i + 1] : NULL;
    }

    int32_t startY = (int32_t)st.range(0, 2000) - 500;
    st.ret(st.call<StLayoutChildren_t>(&nodes[0], startY));
}

// 0x0047fa20: render walk over up to 6 children, mock logs (x, y). P074d.
typedef int32_t (__attribute__((thiscall)) *StRenderChildren_t)(StUiTreeNode2 *, int32_t, int32_t);
RE_SELFTEST(0x0047fa20, "CUiTreeNode_RenderChildrenRecursive", 300)
{
    StUiTreeNodeVtable2 *vtbl = (StUiTreeNodeVtable2 *)st.buf(0, sizeof(StUiTreeNodeVtable2));
    memset(vtbl, 0, sizeof(StUiTreeNodeVtable2));
    vtbl->RenderNode = &StMock2_RenderNode;

    StUiTreeNode2 *nodes = (StUiTreeNode2 *)st.buf(1, 8 * sizeof(StUiTreeNode2));
    st.fill(nodes, 8 * sizeof(StUiTreeNode2));

    int count = (int)st.range(0, 6);
    nodes[0].vftable = vtbl;
    nodes[0].m_pFirstChild = (count > 0) ? &nodes[1] : NULL;
    for (int i = 1; i <= count; ++i) {
        nodes[i].vftable = vtbl;
        nodes[i].m_nFlatIndex = (int32_t)st.range(0, 50) - 10;
        nodes[i].m_pNextSibling = (i < count) ? &nodes[i + 1] : NULL;
    }

    int32_t x = (int32_t)st.range(0, 1000) - 200;
    int32_t startY = (int32_t)st.range(0, 2000) - 500;
    st.ret(st.call<StRenderChildren_t>(&nodes[0], x, startY));
}

// ---- M142l-1: base CUiTreeNode vtable getters/locals (0x0047f6c0..0x0047fa80) ----
// 0x0047f6c0: vtable tail slot, thiscall(self, arg) RET 4 -> always 0.
typedef int32_t (__attribute__((thiscall)) *StTreeNodeRet0_t)(StUiTreeNode2 *, int32_t);
RE_SELFTEST(0x0047f6c0, "CUiTreeNode_Return0", 16)
{
    StUiTreeNode2 *n = (StUiTreeNode2 *)st.buf(0, sizeof(StUiTreeNode2));
    st.fill(n, sizeof(StUiTreeNode2));
    st.ret(st.call<StTreeNodeRet0_t>(n, (int32_t)st.range(0, 10000) - 5000));
}

// 0x0047f6d0 / 0x0047f6e0: MOVSX getters for m_nNodeType (+0x30) and the +0x2f colour
// byte; sign extension arm (range covers negative int8).
typedef int32_t (__attribute__((thiscall)) *StTreeNodeGetByte_t)(StUiTreeNode2 *);
RE_SELFTEST(0x0047f6d0, "CUiTreeNode_GetNodeType", 16)
{
    StUiTreeNode2 *n = (StUiTreeNode2 *)st.buf(0, sizeof(StUiTreeNode2));
    st.fill(n, sizeof(StUiTreeNode2));
    n->m_nNodeType = (int8_t)((int32_t)st.range(0, 255) - 128);
    st.ret(st.call<StTreeNodeGetByte_t>(n));
}
RE_SELFTEST(0x0047f6e0, "CUiTreeNode_GetColorScheme", 16)
{
    StUiTreeNode2 *n = (StUiTreeNode2 *)st.buf(0, sizeof(StUiTreeNode2));
    st.fill(n, sizeof(StUiTreeNode2));
    *(int8_t *)((uint8_t *)n + 0x2f) = (int8_t)((int32_t)st.range(0, 255) - 128);
    st.ret(st.call<StTreeNodeGetByte_t>(n));
}
// 0x0047f6f0: LEA getter -> self+0x36 (m_szLabel); compare the raw pointer value
// (st.buf pool addresses are identical for both sides in one process).
typedef uint32_t (__attribute__((thiscall)) *StTreeNodeGetLabel_t)(StUiTreeNode2 *);
RE_SELFTEST(0x0047f6f0, "CUiTreeNode_GetLabelPtr", 16)
{
    StUiTreeNode2 *n = (StUiTreeNode2 *)st.buf(0, sizeof(StUiTreeNode2));
    st.fill(n, sizeof(StUiTreeNode2));
    st.ret(st.call<StTreeNodeGetLabel_t>(n));
}

// 0x0047fa80: base virtual LayoutNode. Arms: flags bit0/0x40000 cleared (return y),
// no child / bit4 / bit8 cleared (return y + (int8)g_pHudLayout_5b6e10[0x17]), and the
// walk with bit 0x10 set/cleared (first child y / y+byte, results threaded per sibling
// - the mock returns y+flatIndex and logs y, so threading vs ignoring shows per node).
// The HUD-layout pointer global is bss-NULL in the harness: pinned to a static block.
// M144-27 (review 1126 row "f should be 0x4000d"): the old f = 0x40001 lacked bits 4
// and 8, so EVERY arm took the 0047fa94/0047fa98 JZ to 0047face and the child-walk
// loop 0047fab7-fac8 (the mock calls, the threading, 0047fac4 XOR) never ran. f is
// 0x4000d now; arm 6 adds the M144-27 load-order arm (bit 0x10 set AND a NULL HUD
// layout: 0047faa2/0047faa4 skip the [0x005b6e10] load, the hoisted read faulted).
typedef int32_t (__attribute__((thiscall)) *StLayoutNode_t)(StUiTreeNode2 *, int32_t);
RE_SELFTEST(0x0047fa80, "CUiTreeNode_LayoutNode", 200)
{
    static uint8_t kLayoutBlock[0x200];
    *(void **)(uintptr_t)0x005b6e10 = kLayoutBlock;
    kLayoutBlock[0x17] = (uint8_t)st.range(0, 255);
    StUiTreeNodeVtable2 *vtbl = (StUiTreeNodeVtable2 *)st.buf(0, sizeof(StUiTreeNodeVtable2));
    memset(vtbl, 0, sizeof(StUiTreeNodeVtable2));
    vtbl->LayoutNode = &StMock2_LayoutNode;
    StUiTreeNode2 *nodes = (StUiTreeNode2 *)st.buf(1, 8 * sizeof(StUiTreeNode2));
    st.fill(nodes, 8 * sizeof(StUiTreeNode2));
    int arm = (int)st.range(0, 7);
    int count = (int)st.range(0, 4);
    uint32_t f = 0x4000d;                            // bits 0,2,3,18: the walk arms
    switch (arm) {
        case 0: f &= ~1u;      break;   // invisible -> return startY
        case 1: f &= ~0x40000u; break;  // not-shown -> return startY
        case 2: count = 0;      break;  // no children -> startY + byte
        case 3: f &= ~4u;       break;  // -> startY + byte
        case 4: f &= ~8u;       break;  // -> startY + byte
        case 5: f |= 0x10u;     break;  // walk, first child at startY
        case 6:                                      // walk, bit 0x10 set, NO HUD layout
            *(void **)(uintptr_t)0x005b6e10 = 0; f |= 0x10u; count |= 1; break;
        default:                break;  // walk, first child at startY + byte
    }
    nodes[0].m_uStateFlags = f;
    nodes[0].vftable = vtbl;
    nodes[0].m_pFirstChild = (count > 0) ? &nodes[1] : NULL;
    for (int i = 1; i <= count; ++i) {
        nodes[i].vftable = vtbl;
        nodes[i].m_nFlatIndex = (int32_t)st.range(0, 50) - 10;
        nodes[i].m_pNextSibling = (i < count) ? &nodes[i + 1] : NULL;
    }
    int32_t startY = (int32_t)st.range(0, 2000) - 500;
    st.ret(st.call<StLayoutNode_t>(&nodes[0], startY));
}

// 0x00484ca0: virtual +0x34 base no-op (XOR EAX,EAX; RET 8).
typedef int32_t (__attribute__((thiscall)) *StComputeBracketStub_t)(StUiTreeNode2 *, void *, void *);
RE_SELFTEST(0x00484ca0, "CUiTreeNode_Compute3DBracketStub", 16)
{
    StUiTreeNode2 *n = (StUiTreeNode2 *)st.buf(0, sizeof(StUiTreeNode2));
    st.fill(n, sizeof(StUiTreeNode2));
    uint8_t *o1 = (uint8_t *)st.buf(1, 0x20);
    uint8_t *o2 = (uint8_t *)st.buf(2, 8);
    st.ret(st.call<StComputeBracketStub_t>(n, o1, o2));
}

// 0x00481170: virtual +0x28 parent-chain visibility gate. Mock fills the PARENT's
// slot +0x28 (vtbl+0x28, the StUiTreeNodeVtable2 unk_20[3] hole) and returns a
// node-derived value so the tail-call arm is visible. Arms: no parent -> 1; self
// flags missing bit0/0x40000 -> 0; parent without grandparent -> 1; parent flags
// missing 4/8 -> 0; full chain -> mock(parent).
static int32_t __attribute__((thiscall)) StMock_VisChain(StUiTreeNode2 *self)
{
    self->m_nLoggedX = 0x5a5a;
    return 7 + self->m_nFlatIndex;
}
typedef int32_t (__attribute__((thiscall)) *StVisChain_t)(StUiTreeNode2 *);
RE_SELFTEST(0x00481170, "CUiTreeNode_CheckVisibilityChain", 100)
{
    StUiTreeNodeVtable2 *vtbl = (StUiTreeNodeVtable2 *)st.buf(0, sizeof(StUiTreeNodeVtable2));
    memset(vtbl, 0, sizeof(StUiTreeNodeVtable2));
    *(int32_t (__attribute__((thiscall)) **)(StUiTreeNode2 *))((char *)vtbl + 0x28) = &StMock_VisChain;
    StUiTreeNode2 *n = (StUiTreeNode2 *)st.buf(1, 3 * sizeof(StUiTreeNode2));
    st.fill(n, 3 * sizeof(StUiTreeNode2));
    int arm = (int)st.range(0, 4);
    n[0].vftable = vtbl;
    n[0].m_uStateFlags = 0x40001;
    n[0].m_pParent = (arm == 0) ? NULL : &n[1];
    n[1].vftable = vtbl;
    n[1].m_uStateFlags = 0x4000c;
    n[1].m_nFlatIndex = (int32_t)st.range(0, 100);
    n[1].m_pParent = (arm == 2) ? NULL : &n[2];
    if (arm == 1) n[0].m_uStateFlags = (uint32_t)st.range(0, 40000);   // self invisible-ish
    if (arm == 3) n[1].m_uStateFlags = (uint32_t)st.range(0, 3);       // parent flags miss 4/8
    st.ret(st.call<StVisChain_t>(&n[0]));
    st.ret(n[1].m_nLoggedX);             // mock's log write (full-buffer record would exceed 512 B)
}

// stBracket_setup / the mock Blt live later in this file (st_world.cpp ~10310,
// the 2026-11-25 Render3DBracket fixture); forward-declared so the bracket
// sprite test below can reuse them.
static void stBracket_setup(re_st_ctx &st, uint8_t *buf, size_t size, uint8_t *tbl,
                            uint8_t *clip, int logSlot, int mockSlot);

// 0x00480b30: virtual +0x14 bracket-sprite blits (mode 1: one blit of desc
// +0x17d8 at (x-3,y-3); mode 0: three blits desc +0x17f4/+0x1810 with
// EDI = x + ((flags&4) ? int8[g_pHudLayout_5b6e10[0x18]]-1 : 0); other
// modes: none). Both sides run the SAME original 0x0046f0d0 (no hooks in the
// harness). M143q-4 (review 1126 blind row): the old body kept the table
// ZEROED (w/h = 0) and clip all-zero, so 0x0046f0d0's (0<h)&&(0<w) gate
// (iVar3/iVar4 after the clip clamps) never reached the vtable Blt - the
// test could not catch a wrong x, y or desc. Now stBracket_setup arms every
// 0x1c desc entry (srcX/srcY/w/h/hotspot + sheet pointers), the clip covers
// the bracket range, and [0x005fe230] is a mock back buffer whose Blt logs
// dest RECT, source surface, source RECT and flags into a compared st.buf.
// The rebuild pushes dirty = 2, so 0x0047df70 (AddDirtyRect, 1998 code both
// sides) also runs: [0x005b6dfc] is pinned to a zeroed HUD block whose
// list slots +0x13d4/+0x13d8 point at the block itself (counts 0 = the
// proven st_projectile.cpp:2717 shortcut). g_ClipEnabled_574afc is
// randomised for the odd-x sheet-swap arm (0046f10d..115).
typedef void (__attribute__((thiscall)) *StBracketSprites_t)(StUiTreeNode2 *, int32_t);
RE_SELFTEST(0x00480b30, "CUiTreeNode_DrawBracketSprites", 48)
{
    static uint8_t kUiTableA[0x1900];                  // desc slots +0x17d8/+0x17f4/+0x1810
    static uint8_t kLayoutB[0x40];
    *(void **)(uintptr_t)0x005b1a5c = kUiTableA;
    *(void **)(uintptr_t)0x005b6e10 = kLayoutB;
    memset(kUiTableA, 0, sizeof kUiTableA);            // statics are NOT re-zeroed per side
    kLayoutB[0x18] = (uint8_t)st.range(0, 200);        // int8 EDI/y offset byte
    StUiTreeNode2 *n = (StUiTreeNode2 *)st.buf(0, sizeof(StUiTreeNode2));
    memset(n, 0, sizeof(StUiTreeNode2));
    uint8_t *clip = (uint8_t *)st.buf(1, 0x40);
    stBracket_setup(st, kUiTableA + 0x17d8, 3 * 0x1c, kUiTableA, clip, 2, 3);
    uint8_t *hud = (uint8_t *)st.buf(4, 0x1400);       // AddDirtyRect host (dirty = 2)
    memset(hud, 0, 0x1400);
    *(uint32_t *)(hud + 0x13d4) = (uint32_t)(uintptr_t)(hud + 0x13f0);
    *(uint32_t *)(hud + 0x13d8) = (uint32_t)(uintptr_t)(hud + 0x13f0);
    *(uint32_t *)(uintptr_t)0x005b6dfcu = (uint32_t)(uintptr_t)hud;
    *(uint32_t *)(uintptr_t)0x00574afcu = (uint32_t)st.range(0, 1);
    n->m_pClipRect = clip;
    n->m_uStateFlags = (uint32_t)st.range(0, 8);       // bit 4 arms the EDI += ebx rule
    *(int16_t *)((uint8_t *)n + 0xd0) = (int16_t)st.range(0, 1000) - 300;
    *(int16_t *)((uint8_t *)n + 0xd2) = (int16_t)st.range(0, 1000) - 300;
    int32_t mode = (int32_t)st.range(0, 2);            // 2 = the no-blit JNZ leg
    st.call<StBracketSprites_t>(n, mode);
    st.ret_bytes(clip, 0x40);
    st.ret_bytes((uint8_t *)n + 0xd0, 8);
}

// 0x00481090: virtual +0x24 select/activate. Mocks: ClearSelectionState (+0x3c, on the
// g_pUIWindowRoot5 list - one window node parked at kRoot5+0xc), the +0x24 recursion
// (child arm), DeselectAllRecursive (+0x48, clears 0x80 + logs bForce) and
// OnSelectionChanged (+0x38). Arms: leaf/mode toggling, top-ancestor deselect (parent
// and grandparent depth), child recursion with/without flags&4 and the
// byte-0x31/child-has-kids skip rule.
static void __attribute__((thiscall)) StMock_OnSel24(StUiTreeNode2 *self)
{ self->m_nLoggedX = (self->m_nLoggedX ^ 0x1111) + 1; }
static void __attribute__((thiscall)) StMock_ClearSel24(StUiTreeNode2 *self)
{ self->m_nLoggedY = (self->m_nLoggedY ^ 0x222) + 5; }
static void __attribute__((thiscall)) StMock_Deselect24(StUiTreeNode2 *self, int32_t bForce)
{ self->m_nLoggedY = bForce + 0x77; self->m_uStateFlags &= ~0x80u; }
static void __attribute__((thiscall)) StMock_Slot24(StUiTreeNode2 *self, int32_t mode)
{ self->m_nLoggedX = mode ^ 0x3333; self->m_uStateFlags ^= 1u; }
typedef void (__attribute__((thiscall)) *StSelectActivate_t)(StUiTreeNode2 *, int32_t);
RE_SELFTEST(0x00481090, "CUiTreeNode_SelectActivateNode", 120)
{
    static uint8_t kRoot5[0x200];
    *(void **)(uintptr_t)0x005b6e8c = kRoot5;
    // pin the CHudManager pointer global so the bTreePanelRedraw store at +0x13e6
    // lands in a compared buffer (else the flags&4 child-recursion arm faults there
    // in pairs and the child loop never runs)
    uint8_t *hud = (uint8_t *)st.buf(2, 0x1400);
    memset(hud, 0, 0x1400);
    *(void **)(uintptr_t)0x005b6dfc = hud;
    StUiTreeNodeVtable2 *vtbl = (StUiTreeNodeVtable2 *)st.buf(0, sizeof(StUiTreeNodeVtable2));
    memset(vtbl, 0, sizeof(StUiTreeNodeVtable2));
    vtbl->OnSelectionChanged = &StMock_OnSel24;
    vtbl->ClearSelectionState = &StMock_ClearSel24;
    vtbl->DeselectAllRecursive = &StMock_Deselect24;
    *(void (__attribute__((thiscall)) **)(StUiTreeNode2 *, int32_t))((char *)vtbl + 0x24)
        = &StMock_Slot24;
    StUiTreeNode2 *n = (StUiTreeNode2 *)st.buf(1, 6 * sizeof(StUiTreeNode2));
    st.fill(n, 6 * sizeof(StUiTreeNode2));
    for (int i = 0; i < 6; ++i) n[i].vftable = vtbl;
    int arm = (int)st.range(0, 6);
    int mode = (int32_t)st.range(0, 2);
    // one window under the root5 header at +0xc (walked + cleared every arm)
    *(void **)(kRoot5 + 0x0c) = &n[5];
    n[5].m_pNextSibling = NULL;
    StUiTreeNode2 *self = &n[0];
    self->m_uStateFlags = 0x40000u | (uint32_t)(st.range(0, 3) << 2); // bits 4/8 randomised
    self->m_bIsLeafSelectable = (uint8_t)st.range(0, 1);
    self->m_pParent = NULL;
    self->m_pFirstChild = NULL;
    if (arm >= 2) { self->m_pParent = &n[1]; n[1].m_pParent = NULL; }        // parent exists
    if (arm >= 3) { n[1].m_pParent = &n[2]; n[2].m_pParent = NULL; }         // + grandparent (top)
    if (arm >= 4) {
        self->m_pFirstChild = &n[3];
        n[3].m_pNextSibling = &n[4];
        n[3].m_pFirstChild = (st.range(0, 1) != 0) ? &n[5] : NULL;
        n[4].m_pNextSibling = NULL;
        n[4].m_pFirstChild = NULL;
    }
    if (arm == 5) self->m_uStateFlags &= ~4u;          // has children, flags bit4 cleared
    st.call<StSelectActivate_t>(self, mode);
    st.ret(self->m_uStateFlags);
    st.ret(self->m_nLoggedX);
    st.ret(n[1].m_nLoggedY);
    st.ret(n[2].m_nLoggedY);
    st.ret(n[3].m_nLoggedX);
    st.ret(n[4].m_nLoggedX);
    st.ret(n[5].m_nLoggedY);
    st.ret(*(int32_t *)(uintptr_t)0x005b70ec);
}

// 0x00481c10: virtual +0x20 label glyph + 4 VLines. The two pfn slots are .bss
// globals -> PINNED to static fastcall mocks (same C code both sides; the callee-pop
// shape is the mocks' own RET). UI table A pinned to a zeroed static block; the mock
// log (args + desc offset) is compared as a record.
static uint8_t kGlyphTableA[0x1000];
static int32_t kDrawLog[80];
static int kDrawN;
static void __attribute__((fastcall)) StMock_GlyphRun(int32_t cx, int32_t dx,
                                                      const uint8_t *colors,
                                                      const void *desc, const void *clip)
{
    (void)colors; (void)clip;
    if (kDrawN < 19) {
        kDrawLog[kDrawN * 4 + 0] = cx;
        kDrawLog[kDrawN * 4 + 1] = dx;
        kDrawLog[kDrawN * 4 + 2] = (int32_t)((const uint8_t *)desc - kGlyphTableA);
        kDrawLog[kDrawN * 4 + 3] = 0x674C;
        ++kDrawN;
    }
}
static void __attribute__((fastcall)) StMock_VLine5(int32_t x, int32_t y, int32_t h,
                                                    uint8_t c, const void *clip)
{
    (void)clip;
    if (kDrawN < 19) {
        kDrawLog[kDrawN * 4 + 0] = x;
        kDrawLog[kDrawN * 4 + 1] = y;
        kDrawLog[kDrawN * 4 + 2] = h;
        kDrawLog[kDrawN * 4 + 3] = c;
        ++kDrawN;
    }
}
typedef void (__attribute__((thiscall)) *StLabelGlyphs_t)(StUiTreeNode2 *, int32_t, int32_t,
                                                          int32_t, const uint8_t *, int32_t);
RE_SELFTEST(0x00481c10, "CUiTreeNode_DrawLabelGlyphs", 150)
{
    *(void **)(uintptr_t)0x005b1a5c = kGlyphTableA;
    *(void **)(uintptr_t)0x005b38a0 = (void *)&StMock_GlyphRun;
    *(void **)(uintptr_t)0x005b3898 = (void *)&StMock_VLine5;
    kDrawN = 0;
    StUiTreeNode2 *n = (StUiTreeNode2 *)st.buf(0, 3 * sizeof(StUiTreeNode2));
    st.fill(n, 3 * sizeof(StUiTreeNode2));
    StUiTreeNode2 *self = &n[0];
    int sibArm = (int)st.range(0, 2);                   // 0 none, 1 invalid, 2 valid-last
    self->m_pNextSibling = (sibArm == 0) ? NULL : &n[1];
    n[1].m_pNextSibling = (sibArm == 2) ? &n[2] : NULL;
    n[1].m_uStateFlags = (sibArm == 1) ? (uint32_t)st.range(0, 3) : 0x40001u;
    n[2].m_uStateFlags = 0x40001u;
    self->m_pClipRect = (void *)st.buf(1, 0x20);
    uint8_t *colors = (uint8_t *)st.buf(2, 8);
    st.fill(colors, 8);
    int32_t x = (int32_t)st.range(0, 400) - 100;
    int32_t yTop = (int32_t)st.range(0, 200) - 60;
    if (st.range(0, 3) == 0) yTop = 0;                  // yTop==0 arm (desc 0x8c/0xc4)
    int32_t xOther = (int32_t)st.range(0, 300) - 60;    // may be < yTop (VLine skip)
    st.call<StLabelGlyphs_t>(self, x, yTop, xOther, colors, (int32_t)st.range(0, 2));
    st.ret(kDrawN);
    st.ret_bytes(kDrawLog, (size_t)kDrawN * 16u);
}

// 0x00480ed0: button-list hit test. Mock seeds one child node (flatIndex 7) as the
// hit marker; tests the *outHit clear, the sibling walk with base (0,0) and the
// 0/1 return. (PREP only seeded m_pFirstChild NULL; upgraded here so the walk arm
// is covered.)
typedef int32_t (__attribute__((thiscall)) *StHitTestButtons_t)(StUiTreeNode2 *, int32_t, int32_t, StUiTreeNode2 **);
RE_SELFTEST(0x00480ed0, "CUiTreeNode_HitTestButtons", 300)
{
    StUiTreeNodeVtable2 *vtbl = (StUiTreeNodeVtable2 *)st.buf(0, sizeof(StUiTreeNodeVtable2));
    memset(vtbl, 0, sizeof(StUiTreeNodeVtable2));
    vtbl->HitTestNode = &StMock2_HitTestNode;

    StUiTreeNode2 *nodes = (StUiTreeNode2 *)st.buf(1, 8 * sizeof(StUiTreeNode2));
    st.fill(nodes, 8 * sizeof(StUiTreeNode2));

    int count = (int)st.range(0, 6);
    int hitIdx = (int)st.range(1, 7);           // hit marker position (0 = none)
    nodes[0].vftable = vtbl;
    nodes[0].m_pFirstChild = (count > 0) ? &nodes[1] : NULL;
    for (int i = 1; i <= count; ++i) {
        nodes[i].vftable = vtbl;
        nodes[i].m_nFlatIndex = (i == hitIdx && count > 0) ? 7 : (int32_t)st.range(0, 5);
        nodes[i].m_pNextSibling = (i < count) ? &nodes[i + 1] : NULL;
    }

    StUiTreeNode2 **outHit = (StUiTreeNode2 **)st.buf(2, sizeof(StUiTreeNode2 *));
    *outHit = (StUiTreeNode2 *)(uintptr_t)st.rand();

    int32_t mouseX = (int32_t)st.rand();
    int32_t mouseY = (int32_t)st.rand();
    st.ret(st.call<StHitTestButtons_t>(&nodes[0], mouseX, mouseY, outHit));
}

// 0x00480f30: scrollable-tree hit test. Layout/scrollbar/clip globals pointed at st
// buffers (mode gate + camera +0x38 + scrollbar +0x10 randomized); mouse seeds span
// outside/inside the clip; one child chain covered by the mock HitTestNode.
typedef int32_t (__attribute__((thiscall)) *StHitTestTree_t)(StUiTreeNode2 *, int32_t, int32_t, StUiTreeNode2 **);
RE_SELFTEST(0x00480f30, "CUiTreeNode_HitTestScrollableTree", 300)
{
    StUiTreeNodeVtable2 *vtbl = (StUiTreeNodeVtable2 *)st.buf(0, sizeof(StUiTreeNodeVtable2));
    memset(vtbl, 0, sizeof(StUiTreeNodeVtable2));
    vtbl->HitTestNode = &StMock2_HitTestNode;

    StUiTreeNode2 *nodes = (StUiTreeNode2 *)st.buf(1, 8 * sizeof(StUiTreeNode2));
    st.fill(nodes, 8 * sizeof(StUiTreeNode2));
    int count = (int)st.range(0, 6);
    nodes[0].vftable = vtbl;
    nodes[0].m_pFirstChild = (count > 0) ? &nodes[1] : NULL;
    for (int i = 1; i <= count; ++i) {
        nodes[i].vftable = vtbl;
        nodes[i].m_nFlatIndex = (i == 2) ? 7 : (int32_t)st.range(0, 5);
        nodes[i].m_pNextSibling = (i < count) ? &nodes[i + 1] : NULL;
    }

    StUiTreeNode2 **outHit = (StUiTreeNode2 **)st.buf(2, sizeof(StUiTreeNode2 *));
    *outHit = (StUiTreeNode2 *)(uintptr_t)st.rand();

    uint8_t *metrics = (uint8_t *)st.buf(3, 0x80);
    st.fill(metrics, 0x80);
    uint8_t *scrollMain = (uint8_t *)st.buf(4, 0x20);
    st.fill(scrollMain, 0x20);
    uint8_t *scrollAlt = (uint8_t *)st.buf(5, 0x20);
    st.fill(scrollAlt, 0x20);
    uint8_t *worldSim = (uint8_t *)st.buf(6, 0x20);
    st.fill(worldSim, 0x20);
    uint8_t *camCtl = (uint8_t *)st.buf(7, 0x40);   // the [0x005bde80] controller object
    st.fill(camCtl, 0x40);

    *(int32_t *)(metrics + 0x48) = 10;              // main tree X / topY / Yclip
    *(int32_t *)(metrics + 0x4c) = 100;
    *(int32_t *)(metrics + 0x54) = 20;
    *(int32_t *)(metrics + 0x58) = 15;              // alt X / topY / Yclip
    *(int32_t *)(metrics + 0x5c) = 120;
    *(int32_t *)(metrics + 0x64) = 25;
    *(int32_t *)(scrollMain + 0x10) = (int32_t)st.range(0, 50);
    *(int32_t *)(scrollAlt + 0x10) = (int32_t)st.range(0, 50);
    *(int32_t *)(camCtl + 0x38) = (int32_t)st.range(0, 1);    // camera mode38
    worldSim[0x16] = (uint8_t)st.range(0, 1);

    g_bMultiplayerMode_5b8868 = (uint8_t)st.range(0, 1);      // g_bMultiplayerMode
    g_pGameModeState_5b78d0 = worldSim;                   // g_pGameModeState
    g_pHudLayout_5b6e10 = metrics;                    // g_pHudLayout
    g_pUiScrollBarNode1_5b6eb0 = (CUIWindow *)scrollMain;                    // g_pUiScrollBarNode1
    g_pUiScrollBarNode2_5b6eb8 = (CUIWindow *)scrollAlt;                     // g_pUiScrollBarNode2
    g_pCameraController_5bde80 = (CCameraController *)camCtl;                        // g_pCamera (mode38 arm)
    g_uiMetric_5b3ed8 = 200;                          // alt clip right
    g_uiMetric_5b3edc = 300;                          // alt clip bottom
    g_uiMetric_5b3ef0 = 210;                          // main clip right
    g_uiMetric_5b3ef4 = 310;                          // main clip bottom

    int32_t mouseX = (int32_t)st.range(0, 250);
    int32_t mouseY = (int32_t)st.range(0, 350);
    st.ret(st.call<StHitTestTree_t>(&nodes[0], mouseX, mouseY, outHit));
}

// 0x004811b0: deselect walk. The recursion and selection vtable slots point at
// ORIGINAL code (hooks are not installed in selftest): +0x48 slot = the function
// itself 0x004811b0, +0x38/+0x3c slots = 0x004811a2 (XOR EAX,EAX; RET, proven by
// Ghidra read_memory this session). root5 [0x005b6e8c] button list + [0x005b70ec]
// flag covered.
typedef void (__attribute__((thiscall)) *StDeselectAll_t)(StUiTreeNode2 *, int32_t);
RE_SELFTEST(0x004811b0, "CUiTreeNode_DeselectAllRecursive", 300)
{
    StUiTreeNodeVtable2 *vt = (StUiTreeNodeVtable2 *)st.buf(0, sizeof(StUiTreeNodeVtable2));
    memset(vt, 0, sizeof(StUiTreeNodeVtable2));
    vt->OnSelectionChanged = RE_FUNC(void (__attribute__((thiscall)) *)(StUiTreeNode2 *), 0x004811a2);
    vt->ClearSelectionState = RE_FUNC(void (__attribute__((thiscall)) *)(StUiTreeNode2 *), 0x004811a2);
    vt->DeselectAllRecursive = RE_FUNC(void (__attribute__((thiscall)) *)(StUiTreeNode2 *, int32_t), 0x004811b0);

    StUiTreeNode2 *nodes = (StUiTreeNode2 *)st.buf(1, 6 * sizeof(StUiTreeNode2));
    st.fill(nodes, 6 * sizeof(StUiTreeNode2));
    for (int i = 0; i < 6; ++i) {
        nodes[i].vftable = vt;
        nodes[i].m_pPrevSibling = NULL;
        nodes[i].m_pNextSibling = NULL;
        nodes[i].m_pFirstChild = NULL;
        nodes[i].m_pParent = NULL;
        nodes[i].m_nNodeType = (st.range(0, 1) != 0) ? 8 : (int8_t)st.range(0, 10);
        nodes[i].m_bIsLeafSelectable = (uint8_t)st.range(0, 1);
    }
    // nodes[0] under test: children nodes[1], nodes[2]; grandchild nodes[3]
    nodes[0].m_pFirstChild = &nodes[1];
    nodes[1].m_pNextSibling = &nodes[2];
    nodes[1].m_pFirstChild = &nodes[3];
    // nodes[4] = g_pUIWindowRoot5 with optional button child nodes[5]
    nodes[4].m_pFirstChild = (st.range(0, 1) != 0) ? &nodes[5] : NULL;
    g_pUIWindowRoot5 = (CUIWindow *)&nodes[4];                    // g_pUIWindowRoot5
    g_nFortInspectSubmode_5b70ec = (int32_t)st.rand();          // g_nFortInspectSubmode

    int32_t bForce = (int32_t)st.range(0, 1);
    st.call<StDeselectAll_t>(&nodes[0], bForce);
}

// 0x00481240: collapse-entire-tree. Walks m_pParent up from a random node, mutates
// root +0x20 (bit 2 -> clear bit 3) and collapses each child branch through the
// ORIGINAL 0x00481280 (un-rebuilt, same code both sides).
typedef void (__attribute__((thiscall)) *StCollapseTree_t)(StUiTreeNode2 *);
RE_SELFTEST(0x00481240, "CUiTreeNode_CollapseEntireTree", 300)
{
    StUiTreeNode2 *nodes = (StUiTreeNode2 *)st.buf(0, 5 * sizeof(StUiTreeNode2));
    st.fill(nodes, 5 * sizeof(StUiTreeNode2));
    for (int i = 0; i < 5; ++i) {
        nodes[i].m_pPrevSibling = NULL;
        nodes[i].m_pNextSibling = NULL;
        nodes[i].m_pFirstChild = NULL;
        nodes[i].m_pParent = NULL;
    }
    nodes[0].m_pFirstChild = &nodes[1];
    nodes[1].m_pParent = &nodes[0];
    nodes[1].m_pNextSibling = &nodes[2];
    nodes[2].m_pParent = &nodes[0];
    nodes[1].m_pFirstChild = &nodes[3];
    nodes[3].m_pParent = &nodes[1];
    nodes[3].m_pNextSibling = &nodes[4];
    nodes[4].m_pParent = &nodes[1];

    int startIdx = (int)st.range(0, 4);
    st.call<StCollapseTree_t>(&nodes[startIdx]);
}

// 0x00481220: deselect-entire-tree. Walks m_pParent up to the root of a random
// forest (0x00481280 test's attach idiom, parents lower-index only = acyclic),
// then virtual +0x48 = the ORIGINAL 0x004811b0 (same code both sides; +0x38/
// +0x3c = 0x004811a2 stub). root5 [0x005b6e8c] = a DEDICATED unwired node r5
// (slot 2) whose optional button child nodes[0] has nextSibling NULL: wiring
// root5 into the forest first creates a down-cycle 0->...->root5->0 (the 11b0
// recursion overflows the stack - seen as a real AV in this test). A wrong
// root walk reaches a different node -> different buffer/global writes.
typedef void (__attribute__((thiscall)) *StDeselectTree_t)(StUiTreeNode2 *, int32_t);
RE_SELFTEST(0x00481220, "CUiTreeNode_DeselectEntireTree", 300)
{
    const int kMaxNodes = 16;
    StUiTreeNode2 *nodes = (StUiTreeNode2 *)st.buf(0, kMaxNodes * sizeof(StUiTreeNode2));
    st.fill(nodes, kMaxNodes * sizeof(StUiTreeNode2));
    StUiTreeNodeVtable2 *vt = (StUiTreeNodeVtable2 *)st.buf(1, sizeof(StUiTreeNodeVtable2));
    memset(vt, 0, sizeof(StUiTreeNodeVtable2));
    vt->OnSelectionChanged = RE_FUNC(void (__attribute__((thiscall)) *)(StUiTreeNode2 *), 0x004811a2);
    vt->ClearSelectionState = RE_FUNC(void (__attribute__((thiscall)) *)(StUiTreeNode2 *), 0x004811a2);
    vt->DeselectAllRecursive = RE_FUNC(void (__attribute__((thiscall)) *)(StUiTreeNode2 *, int32_t), 0x004811b0);
    StUiTreeNode2 *r5 = (StUiTreeNode2 *)st.buf(2, sizeof(StUiTreeNode2));
    memset(r5, 0, sizeof(StUiTreeNode2));

    int count = (int)st.range(1, kMaxNodes);
    for (int i = 0; i < kMaxNodes; ++i) {
        nodes[i].vftable = vt;
        nodes[i].m_pPrevSibling = NULL;
        nodes[i].m_pNextSibling = NULL;
        nodes[i].m_pFirstChild = NULL;
        nodes[i].m_pParent = NULL;
        nodes[i].m_nNodeType = (st.range(0, 1) != 0) ? 8 : (int8_t)st.range(0, 10);
        nodes[i].m_bIsLeafSelectable = (uint8_t)st.range(0, 1);
    }
    for (int i = 1; i < count; ++i) {
        if (st.range(0, 4) != 0) {
            int p = (int)st.range(0, (uint32_t)(i - 1));
            if (nodes[p].m_pFirstChild == NULL) {
                nodes[p].m_pFirstChild = &nodes[i];
            } else {
                StUiTreeNode2 *cur = nodes[p].m_pFirstChild;
                while (cur->m_pNextSibling != NULL)
                    cur = cur->m_pNextSibling;
                cur->m_pNextSibling = &nodes[i];
            }
            nodes[i].m_pParent = &nodes[p];
        }
    }
    r5->vftable = vt;
    r5->m_pFirstChild = (st.range(0, 1) != 0) ? &nodes[0] : NULL;   // node0 is never attached: nextSibling NULL
    g_pUIWindowRoot5 = (CUIWindow *)r5;                            // g_pUIWindowRoot5
    g_nFortInspectSubmode_5b70ec = (int32_t)st.rand();           // g_nFortInspectSubmode

    int startIdx = (int)st.range(0, (uint32_t)(count - 1));
    st.call<StDeselectTree_t>(&nodes[startIdx], (int32_t)st.range(0, 1));
}

// ---- I86 chunk 3 (P074g + P074h) self-tests ----

// 0x00481280: collapse walk over a random forest of up to 16 nodes (stateFlags bit
// 2 -> clear bit 3, recurse firstChild/nextSibling). No vtable use. P074g.
typedef void (__attribute__((thiscall)) *StCollapseBranch_t)(StUiTreeNode2 *);
RE_SELFTEST(0x00481280, "CUiTreeNode_CollapseBranchRecursive", 300)
{
    const int kMaxNodes = 16;
    StUiTreeNode2 *nodes = (StUiTreeNode2 *)st.buf(0, kMaxNodes * sizeof(StUiTreeNode2));
    st.fill(nodes, kMaxNodes * sizeof(StUiTreeNode2));

    int count = (int)st.range(1, kMaxNodes);
    for (int i = 0; i < kMaxNodes; ++i) {
        nodes[i].m_pPrevSibling = NULL;
        nodes[i].m_pNextSibling = NULL;
        nodes[i].m_pFirstChild = NULL;
    }
    for (int i = 1; i < count; ++i) {
        if (st.range(0, 4) != 0) {
            int p = (int)st.range(0, (uint32_t)(i - 1));
            if (nodes[p].m_pFirstChild == NULL) {
                nodes[p].m_pFirstChild = &nodes[i];
            } else {
                StUiTreeNode2 *cur = nodes[p].m_pFirstChild;
                while (cur->m_pNextSibling != NULL)
                    cur = cur->m_pNextSibling;
                cur->m_pNextSibling = &nodes[i];
            }
        }
    }
    st.call<StCollapseBranch_t>(&nodes[0]);
}

// 0x0047fa50: pre-order flat-index assignment over the same 1..16-node random forest
// as the 1280 test (extra unwired nodes stay unreachable roots of the walk). Every
// m_nFlatIndex write and the counter are inside st.buf slots, so the buffer compare
// captures all output; the vftable is never dereferenced here. FAST PATH P074.
typedef void (__attribute__((thiscall)) *StAssignFlat_t)(StUiTreeNode2 *, int32_t *);
RE_SELFTEST(0x0047fa50, "CUiTreeNode_AssignSequentialFlatIndices", 300)
{
    const int kMaxNodes = 16;
    StUiTreeNode2 *nodes = (StUiTreeNode2 *)st.buf(0, kMaxNodes * sizeof(StUiTreeNode2));
    st.fill(nodes, kMaxNodes * sizeof(StUiTreeNode2));

    int count = (int)st.range(1, kMaxNodes);
    for (int i = 0; i < kMaxNodes; ++i) {
        nodes[i].m_pPrevSibling = NULL;
        nodes[i].m_pNextSibling = NULL;
        nodes[i].m_pFirstChild = NULL;
    }
    for (int i = 1; i < count; ++i) {
        if (st.range(0, 4) != 0) {
            int p = (int)st.range(0, (uint32_t)(i - 1));
            if (nodes[p].m_pFirstChild == NULL) {
                nodes[p].m_pFirstChild = &nodes[i];
            } else {
                StUiTreeNode2 *cur = nodes[p].m_pFirstChild;
                while (cur->m_pNextSibling != NULL)
                    cur = cur->m_pNextSibling;
                cur->m_pNextSibling = &nodes[i];
            }
        }
    }

    int32_t *pCounter = (int32_t *)st.buf(1, sizeof(int32_t));
    *pCounter = (int32_t)st.range(0, 2000) - 500;

    st.call<StAssignFlat_t>(&nodes[0], pCounter);
}

// 0x004818f0: box-select walk over up to 4 children of nodes[0], dispatching through
// the ORIGINAL base CUiTreeNode::BoxSelectNode at 0x00481980 (RET 0x14, both sides
// run the same original code); it threads baseY (st.ret), mutates *pCount and the
// pOutXY array, so a wrong base pair or the >1000 early-out shows up. Layout/
// scrollbar/camera globals are wired to st buffers. P074h.
typedef int32_t (__attribute__((thiscall)) *StBoxSelectTree_t)(
    StUiTreeNode2 *, int32_t *, int32_t, int32_t);
RE_SELFTEST(0x004818f0, "CUiTreeNode_BoxSelectTreeNodes", 300)
{
    StUiTreeNodeVtable2 *vtbl = (StUiTreeNodeVtable2 *)st.buf(0, sizeof(StUiTreeNodeVtable2));
    memset(vtbl, 0, sizeof(StUiTreeNodeVtable2));
    // 0x00481980 = vtable 0x0053c610 +0x1c (Ghidra read_memory 0x0053c62c THIS session)
    vtbl->BoxSelectNode = RE_FUNC(
        int32_t (__attribute__((thiscall)) *)(StUiTreeNode2 *, int32_t, int32_t, int32_t *, int32_t, int32_t),
        0x00481980);

    StUiTreeNode2 *nodes = (StUiTreeNode2 *)st.buf(1, 6 * sizeof(StUiTreeNode2));
    st.fill(nodes, 6 * sizeof(StUiTreeNode2));

    uint8_t *metrics = (uint8_t *)st.buf(2, 0x100);      // g_pHudLayout_5b6e10
    st.fill(metrics, 0x100);
    g_pHudLayout_5b6e10 = metrics;

    uint8_t *camCtl = (uint8_t *)st.buf(3, 0x50);        // g_pCamera_5bde80 (mode38 +0x38)
    st.fill(camCtl, 0x50);
    *(int32_t *)(camCtl + 0x38) = (int32_t)st.range(0, 1);
    g_pCameraController_5bde80 = (CCameraController *)camCtl;

    uint8_t *scrollMain = (uint8_t *)st.buf(4, 0x20);    // g_pUiScrollBarNode1_5b6eb0
    st.fill(scrollMain, 0x20);
    g_pUiScrollBarNode1_5b6eb0 = (CUIWindow *)scrollMain;

    uint8_t *scrollAlt = (uint8_t *)st.buf(5, 0x20);     // g_pUiScrollBarNode2_5b6eb8
    st.fill(scrollAlt, 0x20);
    g_pUiScrollBarNode2_5b6eb8 = (CUIWindow *)scrollAlt;

    int32_t *clipRect = (int32_t *)st.buf(6, 0x40);      // node m_pClipRect target
    st.fill(clipRect, 0x40);

    // pOutXY array (scriptvm.cpp:5085 alias names arg3 pOutXY); *pCount can reach
    // 1000+, so give it room for >1000 (x,y) pairs.
    int32_t *ioBuf = (int32_t *)st.buf(7, 0x2400);
    st.fill(ioBuf, 0x2400);
    ioBuf[0] = (int32_t)st.range(0, 4);
    if (st.range(0, 3) == 0)
        ioBuf[0] = (int32_t)st.range(999, 1005);

    for (int i = 0; i < 6; ++i) {
        nodes[i].vftable = vtbl;
        nodes[i].m_pPrevSibling = NULL;
        nodes[i].m_pNextSibling = NULL;
        nodes[i].m_pFirstChild = NULL;
        nodes[i].m_pParent = NULL;
        nodes[i].m_pClipRect = clipRect;
    }
    int childCount = (int)st.range(0, 4);
    if (childCount > 0) {
        nodes[0].m_pFirstChild = &nodes[1];
        for (int i = 1; i < childCount; ++i)
            nodes[i].m_pNextSibling = &nodes[i + 1];
    }

    int32_t arg2 = (int32_t)st.range(0, 2);
    int32_t arg3 = (int32_t)(uintptr_t)&ioBuf[1];
    st.ret(st.call<StBoxSelectTree_t>(&nodes[0], &ioBuf[0], arg2, arg3));
}

// 0x00481d30: flag RMW over a seeded 3-level tree, bRecursive 0/1, random mask/value.
// P074h.
typedef void (__attribute__((thiscall)) *StModifyFlags_t)(StUiTreeNode2 *, int32_t, uint32_t, uint32_t);
RE_SELFTEST(0x00481d30, "CUiTreeNode_ModifyStateFlagsRecursive", 300)
{
    StUiTreeNode2 *nodes = (StUiTreeNode2 *)st.buf(0, 8 * sizeof(StUiTreeNode2));
    st.fill(nodes, 8 * sizeof(StUiTreeNode2));
    for (int i = 0; i < 8; ++i) {
        nodes[i].m_pPrevSibling = NULL;
        nodes[i].m_pNextSibling = NULL;
        nodes[i].m_pFirstChild = NULL;
        nodes[i].m_pParent = NULL;
    }
    if (st.range(0, 3) != 0) {
        nodes[0].m_pFirstChild = &nodes[1];
        if (st.range(0, 1)) {
            nodes[1].m_pNextSibling = &nodes[2];
            if (st.range(0, 1))
                nodes[2].m_pNextSibling = &nodes[3];
        }
        if (st.range(0, 1)) {
            nodes[1].m_pFirstChild = &nodes[4];
            nodes[4].m_pNextSibling = st.range(0, 1) ? &nodes[5] : NULL;
            if (st.range(0, 1))
                nodes[4].m_pFirstChild = &nodes[6];
        }
        if (nodes[1].m_pNextSibling != NULL && st.range(0, 1))
            nodes[2].m_pFirstChild = &nodes[7];
    }
    int32_t bRecursive = (int32_t)st.range(0, 1);
    uint32_t mask = st.rand();
    uint32_t value = st.rand();
    st.call<StModifyFlags_t>(&nodes[0], bRecursive, mask, value);
}

// 0x00481ed0: random chain of up to 4 children under nodes[0]; every child calls the
// SAME static mock through vtable +0x2c - the mock logs x/y, and when the child's
// m_bHas3DBracket == 1 sets *pOutFlag to flatIndex+1 (never 0). The loop under test
// must clear the (random-seeded) flag FIRST, walk sibling order, stop at the first
// setter (return 1) else return 0. M075 chunk 1.
static int32_t __attribute__((thiscall)) StMock2_HitTest3DBracket(
    StUiTreeNode2 *self, int32_t x, int32_t y, int32_t *pOutFlag)
{
    self->m_nLoggedX = x;                                    // threading check via buffer compare
    self->m_nLoggedY = y;
    if (self->m_bHas3DBracket == 1)
        *pOutFlag = (int32_t)self->m_nFlatIndex + 1;          // non-zero hit marker
    return 0;                                                // return value ignored (asm: CMP [EDI],0)
}
typedef int32_t (__attribute__((thiscall)) *StFindBracketHit_t)(
    StUiTreeNode2 *, int32_t, int32_t, int32_t *);
RE_SELFTEST(0x00481ed0, "CUiTreeNode_FindNodeBy3DBracketHit", 300)
{
    StUiTreeNodeVtable2 *vtbl = (StUiTreeNodeVtable2 *)st.buf(0, sizeof(StUiTreeNodeVtable2));
    memset(vtbl, 0, sizeof(StUiTreeNodeVtable2));
    vtbl->HitTest3DBracket = StMock2_HitTest3DBracket;

    StUiTreeNode2 *nodes = (StUiTreeNode2 *)st.buf(1, 6 * sizeof(StUiTreeNode2));
    st.fill(nodes, 6 * sizeof(StUiTreeNode2));
    for (int i = 0; i < 6; ++i) {
        nodes[i].vftable = vtbl;
        nodes[i].m_pPrevSibling = NULL;
        nodes[i].m_pNextSibling = NULL;
        nodes[i].m_pFirstChild = NULL;
        nodes[i].m_pParent = NULL;                           // no climb in this fn
        nodes[i].m_nFlatIndex = i + 1;
        nodes[i].m_bHas3DBracket = (st.range(0, 2) == 0) ? 1 : 0;
    }
    int childCount = (int)st.range(0, 4);                    // nodes[1..childCount] under nodes[0]
    if (childCount > 0) {
        nodes[0].m_pFirstChild = &nodes[1];
        for (int i = 1; i < childCount; ++i)
            nodes[i].m_pNextSibling = &nodes[i + 1];
    }

    int32_t *pFlag = (int32_t *)st.buf(2, 4);
    st.fill(pFlag, 4);                                       // random start: catch the early clear
    st.ret(st.call<StFindBracketHit_t>(&nodes[0], (int32_t)st.rand(), (int32_t)st.rand(), pFlag));
}

// 0x00482290: random flash bytes +0x18..+0x1b over an acyclic parent chain (parent =
// strictly lower index only), random (priority, timer, colour1, colour2, bPropagate)
// args; the node buffer compare catches all stores of the three branches AND which
// nodes of the climb were touched. M075 chunk 1.
// M145-10 (this session, asm.py 0x00482290 read IN FULL): the old all-random body
// almost never reached two legs - the colour-match test 004822a5 3a5918 CMP BL,[ECX
// +0x18] / 004822aa MOV BL,[ESP+0x18] / 004822ae 3a5919 CMP BL,[ECX+0x19] has ~1/65536
// chance per node, and the fresh-store jump 004822a3 JZ 0x004822d3 (+0x1a == 0) ~1/256.
// arms 1..3 pin the START node so the legs run deterministically:
//   arm 1: +0x1a = 2 (non-zero) and colour args equal [+0x18]/[+0x19] -> the
//          timer-refresh stores 004822b7 AND AL,0x1 / 004822b9 OR AL,BL /
//          004822bf [+0x1b]=DL / 004822c2 [+0x1a]=AL;
//   arm 2: +0x1a = 0 -> fresh store (004822d3: [+0x18]=c1, [+0x19]=c2,
//          [+0x1b]=DL, [+0x1a]=timer);
//   arm 3: +0x1a = 2, c1 = [+0x18], c2 = [+0x19]+1 (never equal) -> falls via
//          004822ae JNZ / LAB_004822c7 to the 004822cb MOVSX [+0x1b], 004822cf
//          CMP EDX,EAX priority leg (nPriority -16..16 vs the random signed byte:
//          both 004822d1 JLE no-change and the fresh-store fallthrough fire).
// arm 0 keeps the old all-random distribution. Parent chain + bPropagate 0/1 arms
// the 004822eb MOV ECX,[ECX+0x10] climb unchanged.
typedef void (__attribute__((thiscall)) *StAlertFlash_t)(
    StUiTreeNode2 *, int32_t, uint8_t, uint8_t, uint8_t, int32_t);
RE_SELFTEST(0x00482290, "CUiTreeNode_TriggerAlertFlash", 300)
{
    StUiTreeNode2 *nodes = (StUiTreeNode2 *)st.buf(0, 8 * sizeof(StUiTreeNode2));
    st.fill(nodes, 8 * sizeof(StUiTreeNode2));
    for (int i = 0; i < 8; ++i) {
        nodes[i].m_pPrevSibling = NULL;
        nodes[i].m_pNextSibling = NULL;
        nodes[i].m_pFirstChild = NULL;
        nodes[i].m_pParent = (i == 0 || st.range(0, 2) == 0)
            ? NULL : &nodes[(int)st.range(0, i - 1)];        // acyclic (lower index only)
    }
    StUiTreeNode2 *start = &nodes[(int)st.range(0, 7)];
    uint8_t *s = (uint8_t *)start;        // raw bytes: +0x18 c1, +0x19 c2, +0x1a timer, +0x1b prio
    int arm = (int)st.range(0, 3);
    uint8_t c1 = (uint8_t)st.range(0, 255);
    uint8_t c2 = (uint8_t)st.range(0, 255);
    if (arm == 1) {                       // timer-refresh leg on the start node
        s[0x1a] = 2;
        c1 = s[0x18];
        c2 = s[0x19];
    } else if (arm == 2) {                // fresh store through +0x1a == 0
        s[0x1a] = 0;
    } else if (arm == 3) {                // c1 match, c2 mismatch -> priority compare
        s[0x1a] = 2;
        c1 = s[0x18];
        c2 = (uint8_t)(s[0x19] + 1);
    }
    st.call<StAlertFlash_t>(start, (int32_t)st.range(0, 32) - 16,
                            (uint8_t)st.range(0, 255), c1, c2, (int32_t)st.range(0, 1));
}

// ---- I87 chunk 6 (PREP P075a): 0x004844b0 CUiComponentNode_UpdateState ----
// One node buffer (0x114) plus component/def/fort/res mocks; the mock chain the body
// follows: node+0x100 -> comp, comp+0x54c -> def, comp+0x3f0 -> fort,
// fort+0x3d94 -> res, res+0x0c/+0x14 -> two 8-float arrays indexed by comp+0x1b0.
// pChild is NULL so the tail UpdateState walk never virtual-calls; pNextSibling of
// the node is NULL too. ALL floats the bar math reads are SEEDED small and finite
// (never st.fill'd floats): the (int)(x + 0.5) truncations after __ftol only agree
// in range. def+0xe4 (branch bits 2/4/0x40/8/0x800000), comp+0x438/+0x150/+0x43c,
// the node +0x20 flags (bit 1/0x400/0x800/0x80), +0x1a timer, +0x1c and node+0x33/34
// stay random from st.fill so every arm is exercised; the node, comp, def, res and
// win buffers plus the touched globals (g_5b70a0/g_pSelUnitNode_5b70a8/
// g_AutoTargetMode_5b7098/[0x005b709c]/g_pCamera_5bde80/g_HudState_5b6dfc words)
// are compared .data-wide. g_pCamera_5bde80 and g_HudState_5b6dfc both point into
// the worldAndHud buffer (mode38 at +0x38, bTreePanelRedraw WORD at +0x13e6).
// The node buffer's m_pFortress/+0x114 fields are never read by this body.
typedef void (__attribute__((thiscall)) *CUiComponentNode_UpdateState_t)(void *);
RE_SELFTEST(0x004844b0, "CUiComponentNode_UpdateState", 500)
{
    uint8_t *node = (uint8_t *)st.buf(0, 0x114);
    uint8_t *comp = (uint8_t *)st.buf(1, 0x600);
    uint8_t *def  = (uint8_t *)st.buf(2, 0x200);
    uint8_t *fort = (uint8_t *)st.buf(3, 0x3da0);
    uint8_t *res  = (uint8_t *)st.buf(4, 0x40);
    float *curArr = (float *)st.buf(5, 8 * sizeof(float));
    float *maxArr = (float *)st.buf(6, 8 * sizeof(float));
    uint8_t *worldAndHud = (uint8_t *)st.buf(7, 0x1500);

    st.fill(node, 0x114);
    st.fill(comp, 0x600);
    st.fill(def, 0x200);
    st.fill(res, 0x40);
    st.fill(worldAndHud, 0x1500);

    *(void **)(node + 0x0c) = NULL;                  // m_pFirstChild (tail loop off)
    *(int8_t *)(node + 0x2c) = (int8_t)st.range(0, 12);   // m_nBarVal1
    *(int8_t *)(node + 0x2d) = (int8_t)st.range(0, 12);   // m_nBarVal2
    *(void **)(node + 0x100) =
        (st.range(0, 7) == 0) ? (void *)NULL : (void *)comp;

    *(void **)(comp + 0x54c) = def;
    *(void **)(comp + 0x3f0) = fort;
    *(int32_t *)(comp + 0x1b0) = (int32_t)st.range(0, 7);     // powerGridIdx1b0
    *(int32_t *)(comp + 0x150) = (st.range(0, 3) == 0) ? 1 : 0;
    *(int32_t *)(comp + 0x43c) = (st.range(0, 3) == 0) ? 1 : 0;
    *(int16_t *)(comp + 0x524) = (st.range(0, 1) == 0) ? 0 : (int16_t)st.range(1, 5);

    *(float *)(comp + 0x550) = (float)st.range(0, 200) * 0.5f;   // curHealth550
    *(float *)(comp + 0x5f4) = 0.01f * (float)st.range(1, 20);   // barScale5f4
    *(float *)(comp + 0x578) = (float)st.range(0, 100) * 0.25f;  // energySum578
    *(float *)(comp + 0x558) = (float)st.range(0, 100) * 0.5f;   // energy
    *(float *)(comp + 0x554) = (float)st.range(0, 100) * 0.5f;   // unk554
    *(float *)(comp + 0x598) = (float)st.range(0, 60) * 0.5f;    // shotEnergy
    *(float *)(comp + 0x590) = (float)st.range(0, 60) * 0.5f;    // unk590
    *(float *)(comp + 0x58c) = (float)st.range(0, 60) * 0.5f;    // unk58c
    *(float *)(comp + 0x5f8) = 0.01f * (float)st.range(1, 20);   // barScale5f8

    *(float *)(def + 0xf0)  = (float)st.range(1, 150) * 0.5f;    // energyFactorF0
    *(float *)(def + 0x1b4) = (st.range(0, 1) == 0) ? 0.0f : (float)st.range(1, 50);

    *(void **)(fort + 0x3d94) = res;                 // powerGridMgr3d94
    *(float **)(res + 0x0c) = curArr;
    *(float **)(res + 0x14) = maxArr;
    for (int i = 0; i < 8; ++i) {
        curArr[i] = (float)st.range(0, 200);
        maxArr[i] = (st.range(0, 5) == 0) ? 0.0f : (float)st.range(1, 200);
    }

    *(int32_t *)(worldAndHud + 0x38) = (st.range(0, 1) == 0) ? 0 : 1;  // cam mode38
    g_pCameraController_5bde80 = (CCameraController *)worldAndHud;  // g_pCamera_5bde80
    g_HudState_5b6dfc = worldAndHud;  // g_HudState_5b6dfc

    g_AutoTargetMode_5b7098 = (st.range(0, 1) == 0) ? -1 : (int32_t)st.range(0, 9);
    g_bGroupMixed_5b709c = (int32_t)st.range(0, 1);
    g_5b70a0 = (int32_t)st.range(0, 5);
    g_pSelUnitNode_5b70a8 = (st.range(0, 1) == 0) ? (uint8_t *)NULL : (uint8_t *)comp;

    // M144-47 (row 0x004844b0): 6 in 10 cases drive the three ftol operands
    // out of int32 range (the 1998 CALL 0x005283d0 sites 00484530/004845fc/
    // 00484819 give the low dword of 0x8000000000000000 = 0 / a mod-2^32 wrap;
    // a C cast gave INT_MIN, and 0048456c-72 indexes the colour table with
    // MOVSX of the stored BYTE). Arm 0: curHealth550 = NaN (pre-fix rebuilt
    // read g_abUiBarColorMap_5582a0[INT_MIN] out of bounds). Arm 1:
    // curHealth550 = -1e30 (overflow). Arms 2/3: grid branch with
    // curArr=200, maxArr=1e-6 -> 12*2000/1e-5 = 2.4e9 wraps to -1894967296;
    // arms 4/5: grid demand = NaN (the 00484831 TEST AH,0x41 colour-0 leg on
    // UNORDERED, which the old `fMax2 <= cur` guard sent to the else-if).
    int ftolArm = (int)st.range(0, 9);
    if (ftolArm == 0) *(float *)(comp + 0x550) = __builtin_nanf("");
    else if (ftolArm == 1) *(float *)(comp + 0x550) = -1e30f;
    else if (ftolArm < 6) {
        *(uint32_t *)(def + 0xe4) =
            (*(uint32_t *)(def + 0xe4) & ~0x00000002u) | 0x00000008u;
        for (int i = 0; i < 8; ++i) {
            curArr[i] = 200.0f;
            maxArr[i] = (ftolArm < 4) ? 0.000001f : __builtin_nanf("");
        }
    }

    st.call<CUiComponentNode_UpdateState_t>(node);
}

// ---- I87 chunk 6 (PREP P075b): 0x00484cb0 CUiRepairSlotNode_SelectNode ----
// Only base-node fields are read/written (+0x08/+0x10 walk, +0x20 |= 0x80), so the
// mock uses the StUiTreeNode2 layout of chunk 1; the +0xfc/+0x100 tail is not
// touched by this body. nodes[0..9] is one pool: nodes[9] = self, a depth 0..4
// parent chain nodes[9]->nodes[8]->...; win[0..4] is the g_pUIWindowRoot5 window
// node with a 0..4 child sibling chain. ONE shared mock vtable answers +0x48
// DeselectAllRecursive (XORs (arg + 0x13579bdf) into m_uStateFlags) and +0x3c
// ClearSelectionState (m_nLoggedX += 0x11), so the compared buffers show exactly
// which nodes were virtual-called. g_nFortInspectSubmode_5b70ec and the
// g_pUIWindowRoot5 global are covered by the .data compare. The stack arg is
// consumed by RET 4 but never read (P075b).
static void __attribute__((thiscall)) StWorld_ClearSel48Stub(
    StUiTreeNode2 *self, int32_t bForce)
{
    self->m_uStateFlags ^= (uint32_t)bForce + 0x13579bdfu;
}
static void __attribute__((thiscall)) StWorld_ClearSel3cStub(StUiTreeNode2 *self)
{
    self->m_nLoggedX += 0x11;
}
typedef void (__attribute__((thiscall)) *CUiRepairSlotNode_SelectNode_t)(
    StUiTreeNode2 *, uint32_t);
RE_SELFTEST(0x00484cb0, "CUiRepairSlotNode_SelectNode", 300)
{
    StUiTreeNode2 *nodes = (StUiTreeNode2 *)st.buf(0, 10 * sizeof(StUiTreeNode2));
    st.fill(nodes, 10 * sizeof(StUiTreeNode2));
    void **vtbl = (void **)st.buf(1, 20 * sizeof(void *));
    memset(vtbl, 0, 20 * sizeof(void *));
    vtbl[0x3c / 4] = (void *)&StWorld_ClearSel3cStub;
    vtbl[0x48 / 4] = (void *)&StWorld_ClearSel48Stub;

    StUiTreeNode2 *win = (StUiTreeNode2 *)st.buf(2, 5 * sizeof(StUiTreeNode2));
    st.fill(win, 5 * sizeof(StUiTreeNode2));

    for (int i = 0; i < 10; ++i) {
        nodes[i].vftable = (StUiTreeNodeVtable2 *)vtbl;
        nodes[i].m_pParent = NULL;
    }
    StUiTreeNode2 *self = &nodes[9];
    int depth = (int)st.range(0, 4);                 // 9 -> 9-depth, root's parent NULL
    for (int i = 9; i > 9 - depth; --i)
        nodes[i].m_pParent = &nodes[i - 1];

    for (int i = 0; i < 5; ++i) {
        win[i].vftable = (StUiTreeNodeVtable2 *)vtbl;
        win[i].m_pFirstChild = NULL;
        win[i].m_pNextSibling = NULL;
    }
    int nKids = (int)st.range(0, 4);
    win[0].m_pFirstChild = (nKids > 0) ? &win[1] : NULL;
    for (int i = 1; i < nKids; ++i)                  // chain win[1]->win[2]->...
        win[i].m_pNextSibling = &win[i + 1];

    g_pUIWindowRoot5 = (CUIWindow *)win;             // g_pUIWindowRoot5
    g_nFortInspectSubmode_5b70ec = st.rand();     // g_nFortInspectSubmode_5b70ec

    st.call<CUiRepairSlotNode_SelectNode_t>(self, st.rand());
}

// I88 chunk 1 (P076a): CUiSeparatorNode_RenderNode 0x00485e60 draws through the
// [0x005b3a40] H-line slot only - a recording stub there logs up to 3 calls; the
// log lives in a compared buffer so wrong colour/order/width/clip shows up. The
// HUD gate is the word +0x13e6 (bTreePanelRedraw, CHudManager world.cpp:5677);
// both arms forced. Bevel/highlight/shadow colour bytes 0x00576974/576971/57696b.
struct StUiSeparatorHLineLog {
    uint32_t count;
    int32_t x[3];
    int32_t width[3];
    int32_t y[3];
    uint8_t color[3];
    void *clip[3];
};

static StUiSeparatorHLineLog *s_stHLineLog;

static void __attribute__((fastcall)) StDrawHLineStub(int x, int width, int y, uint32_t color, void *pClipRect)
{
    if (s_stHLineLog && s_stHLineLog->count < 3) {
        uint32_t i = s_stHLineLog->count++;
        s_stHLineLog->x[i] = x;
        s_stHLineLog->width[i] = width;
        s_stHLineLog->y[i] = y;
        s_stHLineLog->color[i] = (uint8_t)color;
        s_stHLineLog->clip[i] = pClipRect;
    }
}

typedef int32_t (__attribute__((thiscall)) *CUiSeparatorNode_RenderNode_t)(void *thisPtr, int32_t x, int32_t y);
RE_SELFTEST(0x00485e60, "CUiSeparatorNode_RenderNode", 300)
{
    uint8_t *node = (uint8_t *)st.buf(0, 0xFC);
    st.fill(node, 0xFC);
    uint8_t *hud = (uint8_t *)st.buf(1, 0x1400);
    st.fill(hud, 0x1400);
    StUiSeparatorHLineLog *log = (StUiSeparatorHLineLog *)st.buf(2, sizeof(StUiSeparatorHLineLog));
    memset(log, 0, sizeof(*log));
    s_stHLineLog = log;

    if (st.range(0, 1)) {
        *(int16_t *)(hud + 0x13E6) = 0;
    } else if (*(int16_t *)(hud + 0x13E6) == 0) {
        *(int16_t *)(hud + 0x13E6) = 1;
    }

    g_HudState_5b6dfc = hud;             // CHudManager (world.cpp:5610)
    g_pfnDrawHLine = (DrawHLineFn)&StDrawHLineStub;
    g_uColorBevel_576974 = (uint8_t)st.rand();   // bevel   (5e98 y)
    g_uColorHighlight_576971 = (uint8_t)st.rand();   // highlight (y+1)
    g_uColorShadow_57696b = (uint8_t)st.rand();   // shadow  (y+2)

    int32_t x = (int32_t)st.rand();
    int32_t y = (int32_t)st.rand();
    st.ret(st.call<CUiSeparatorNode_RenderNode_t>(node, x, y));
}

// 0x00485ff0: 5-byte virtual stub MOV EAX,1 / RET; compared on the return value.
typedef int32_t (__attribute__((thiscall)) *CUiTreeNode_ReturnOneStub_t)(void *thisPtr);
RE_SELFTEST(0x00485ff0, "CUiTreeNode_ReturnOneStub", 100)
{
    void *node = st.buf(0, 0xFC);
    st.fill(node, 0xFC);
    st.ret(st.call<CUiTreeNode_ReturnOneStub_t>(node));
}

// ============================================================================
// I88 chunk 2 (M076 PREP P076b/P076d/P076e/P076f): the 5 testable functions
// 0x004860b0, 0x00486170, 0x00486340, 0x00488aa0, 0x00488af0. The three scalar
// deleting dtors (0x00486000/0x00487a10, Mem_Free + live tree dtor) and
// 0x00487a40 (child vtable dispatch, heap dtor, timeGetTime in case 3) are NOT
// self-testable; their bodies were re-read against the fnctx asm instead.
// Button-node fixture on top of the shared StUiTreeNode2 (:3228).
#pragma pack(push, 1)
struct StUiButtonNode2 {
    StUiTreeNode2 base;         // +0x00
    int32_t       m_nButtonId;  // +0xfc
};
#pragma pack(pop)
static_assert(sizeof(StUiButtonNode2) == 0x100, "st button node size");
static_assert(offsetof(StUiButtonNode2, m_nButtonId) == 0xfc, "");

// 0x004860b0: jewel button render. M145-11 (this session) ARMED the blit branch the
// review row named: a pick 0/1/2 ladder runs the no-blit arm (gate word 0 + cached
// +0xf8 == idx, the old all-cases behaviour), the index-change arm, and the
// bFullHudRedraw (+0x13e4) != 0 arm; 2/3 of the cases reach CALL 0x00486155 ->
// 0x0047de30. That callee is rebuilt (world.cpp:8403-8417: blit CALL [0x005b3a4c]
// fastcall, then AddDirtyRect iff listId != 0) so BOTH engines end in the same C;
// the indirect blit is the st6_blit record stub (tape s_rec6, desc-pointer identity
// via s_tab6), and the dirty-list core (listId 1, lists INSIDE the 0x1c00 hud mock
// at +0x7c4/+0xbc4) is fed exactly like the 0x0047de30 test at :3386: st8_wireZero
// pins the counts and every desc word is seeded bounded so the original dfb0/e410
// legs stay in range. The compare covers the index arithmetic (stateFlags 0x20/0x80
// arms, hover global 0x005b6ed8), the four +0xd0..0xd6 sprite-desc stores, the
// blit tape and the resulting dirty-list state inside hudMgr.
typedef int32_t (__attribute__((thiscall)) *StTargetJewelRender_t)(StUiButtonNode2 *, int32_t, int32_t);
RE_SELFTEST(0x004860b0, "CUiTargetJewelNode_RenderNode", 300)
{
    StUiButtonNode2 *node = (StUiButtonNode2 *)st.buf(0, sizeof(StUiButtonNode2));
    st.fill(node, sizeof(StUiButtonNode2));
    uint8_t *sprites = (uint8_t *)st.buf(1, 64 * 0x1C);   // desc table, stride 0x1c
    st.fill(sprites, 64 * 0x1C);
    uint8_t *hudMgr = (uint8_t *)st.buf(2, 0x1c00);       // 0x1c00: wire lists inside
    st.fill(hudMgr, 0x1c00);
    st8_wireZero(hudMgr);                                 // list counts pinned at entry
    for (int i = 0; i < 64; ++i) {                        // bounded desc words (de30
        uint8_t *d = sprites + i * 0x1C;                  // -> AddDirtyRect inputs)
        *(int16_t *)(d + 0x00) = (int16_t)((int32_t)st.range(0, 6000) - 1000);
        *(int16_t *)(d + 0x02) = (int16_t)((int32_t)st.range(0, 6000) - 1000);
        *(int16_t *)(d + 0x08) = (int16_t)st.range(0, 2000);
        *(int16_t *)(d + 0x0a) = (int16_t)st.range(0, 2000);
        *(int16_t *)(d + 0x0c) = (int16_t)st.range(0, 100);
        *(int16_t *)(d + 0x0e) = (int16_t)st.range(0, 100);
    }
    s_rec6 = (uint8_t *)st.buf(4, 96 * 0x1c + 4); *(uint32_t *)s_rec6 = 0;
    s_tab6 = sprites; s_tab6End = sprites + 64 * 0x1C;    // record the desc pointer
    g_DrawSprite = (DrawSpriteFn)&st6_blit;

    node->m_nButtonId = (int32_t)st.range(0, 8);
    int32_t expected = node->m_nButtonId + 0x13;
    g_pActiveUiNode_5b6ed8 = (st.range(0, 1) != 0) ? &node->base : NULL;
    if ((node->base.m_uStateFlags & 0x20u) != 0) {
        if ((node->base.m_uStateFlags & 0x80u) != 0) expected += 9;
        if (g_pActiveUiNode_5b6ed8 == (void *)&node->base) expected += 0x12;
    }
    int32_t pick = st.range(0, 2);                        // M145-11 blit-branch ladder
    if (pick == 0) {                                      // no blit (old behaviour)
        *(int16_t *)(hudMgr + 0x13E4) = 0;
        node->base.m_nFieldF8 = expected;
    } else if (pick == 1) {                               // cached index differs
        *(int16_t *)(hudMgr + 0x13E4) = 0;
        node->base.m_nFieldF8 = expected + 1;
    } else {                                              // bFullHudRedraw set
        *(int16_t *)(hudMgr + 0x13E4) = 1;
        node->base.m_nFieldF8 = expected;
    }

    g_pUiLayoutData_5b1a5c = sprites;
    g_HudState_5b6dfc = hudMgr;

    int32_t x = (int32_t)st.rand();
    int32_t y = (int32_t)st.rand();
    st.ret(st.call<StTargetJewelRender_t>(node, x, y));
}

// 0x00486170: 3-byte RET 0x4 stub (0x90 pad after, sig c204009090); the compare
// is the untouched node buffer.
typedef void (__attribute__((thiscall)) *StNoOpStub_t)(StUiTreeNode2 *, int32_t);
RE_SELFTEST(0x00486170, "CUiTreeNode_NoOpStub", 100)
{
    StUiTreeNode2 *node = (StUiTreeNode2 *)st.buf(0, sizeof(StUiTreeNode2));
    st.fill(node, sizeof(StUiTreeNode2));
    st.call<StNoOpStub_t>(node, (int32_t)st.rand());
}

// 0x00486340: HUD button ctor. btnId -2..23 covers id 17 and the out-of-range
// default arm (no tooltip copy). The base ctor is the REBUILT 0x0047f600 on the
// rebuilt side and the original bytes on the original side; selftested earlier.
typedef StUiButtonNode2 *(__attribute__((thiscall)) *StHudButtonCtor_t)(
    StUiButtonNode2 *, int32_t, StUiTreeNode2 *, StUiTreeNode2 *);
RE_SELFTEST(0x00486340, "CUiHudButtonNode_ctor", 300)
{
    StUiButtonNode2 *self = (StUiButtonNode2 *)st.buf(0, sizeof(StUiButtonNode2));
    st.fill(self, sizeof(StUiButtonNode2));
    StUiTreeNode2 *parent = (StUiTreeNode2 *)st.buf(1, sizeof(StUiTreeNode2));
    memset(parent, 0, sizeof(StUiTreeNode2));
    uint8_t *hud = (uint8_t *)st.buf(2, 0x13E8);   // base ctor writes word [hud+0x13e6]
    st.fill(hud, 0x13E8);

    // same global wiring as the CUiTreeNode_ctor test itself (:3136-48)
    int32_t panelId = (int32_t)st.range(0, 3);
    int32_t oPanelId = g_nCurTreePanelId_5b70f4;
    void *oHud = g_HudState_5b6dfc;
    uint32_t oSlot = RE_GLOBAL(uint32_t, 0x005b6e98 + panelId * 4);
    g_nCurTreePanelId_5b70f4 = panelId;
    RE_GLOBAL(uint32_t, 0x005b6e98 + panelId * 4) = st.rand();
    g_HudState_5b6dfc = hud;

    g_bMultiplayerMode_5b8868 = (uint8_t)st.range(0, 1);   // case-0 string arm
    int32_t btnId = (int32_t)st.range(0, 25) - 2;               // -2..23 (incl. 17)
    StUiTreeNode2 *pParent = (st.range(0, 1) != 0) ? parent : NULL;
    st.ret(st.call<StHudButtonCtor_t>(self, btnId, pParent, (StUiTreeNode2 *)NULL));

    g_nCurTreePanelId_5b70f4 = oPanelId;
    g_HudState_5b6dfc = oHud;
    RE_GLOBAL(uint32_t, 0x005b6e98 + panelId * 4) = oSlot;
}

// 0x00488aa0: every write is a selection global; the harness compares the whole
// .data/.bss. Seed them randomly first so the resets are observed.
typedef void (__cdecl *StResetSelGlobals_t)(void);
RE_SELFTEST(0x00488aa0, "UiTree_ResetSelGlobals", 300)
{
    g_AutoTargetMode_5b7098 = (int32_t)st.rand();
    g_bGroupMixed_5b709c = (int32_t)st.rand();
    g_5b70a0 = (int32_t)st.rand();
    g_uContextButtonMask_5b70a4 = st.rand();
    g_pSelUnitNode_5b70a8 = (uint8_t *)(uintptr_t)st.rand();
    g_pInspectFortNode_5b70ac = (uint8_t *)(uintptr_t)st.rand();
    g_pSelRepairNode_5b70b0 = (uint8_t *)(uintptr_t)st.rand();
    g_pInspectObjNode_5b70b4 = (uint8_t *)(uintptr_t)st.rand();
    g_nCompassTargetSpriteIdx_5b70b8 = (int32_t)st.rand();
    g_fltCompassTargetX_5b70bc = st.rand();
    g_fltCompassTargetZ_5b70c0 = st.rand();
    g_bSelObjFlag_5b70c4 = (uint8_t)st.range(0, 255);

    st.call<StResetSelGlobals_t>();
}

// 0x00488af0: mask evaluation from the camera mode + selection globals. All
// objects the function walks are st buffers wired into the globals; the mask
// and the refreshed info-panel stat globals are compared in .data.
typedef void (__cdecl *StEvalContextMask_t)(void);
RE_SELFTEST(0x00488af0, "UiTree_EvaluateContextButtonMask", 500)
{
    uint8_t *pCamBuf = (uint8_t *)st.buf(0, 0x40);          // camera controller
    st.fill(pCamBuf, 0x40);
    uint8_t *pFortBuf = (uint8_t *)st.buf(1, 0x3E00);       // fort / fortress node target
    st.fill(pFortBuf, 0x3E00);
    uint8_t *pDiploBuf = (uint8_t *)st.buf(2, 0x1200);      // diplomacy table
    st.fill(pDiploBuf, 0x1200);
    uint8_t *pNodesBuf = (uint8_t *)st.buf(3, 0x400);       // 4 node fixtures
    st.fill(pNodesBuf, 0x400);
    uint8_t *pFortNode  = pNodesBuf;
    uint8_t *pUnitNode  = pNodesBuf + 0x100;
    uint8_t *pCatNode   = pNodesBuf + 0x220;
    uint8_t *pWorldNode = pNodesBuf + 0x240;
    uint8_t *pCompBuf = (uint8_t *)st.buf(4, 0x560);        // component
    st.fill(pCompBuf, 0x560);
    uint8_t *pDefBuf = (uint8_t *)st.buf(5, 0x240);         // component def
    st.fill(pDefBuf, 0x240);
    uint8_t *pWorldObjBuf = (uint8_t *)st.buf(6, 0x40);     // world object
    st.fill(pWorldObjBuf, 0x40);

    *(uint8_t **)(pCompBuf + 0x54C) = pDefBuf;
    *(uint8_t *)(pDefBuf + 0x226) = (uint8_t)st.range(0, 2);
    if (st.range(0, 1) == 0)
        *(uint32_t *)(pDefBuf + 0xE4) = 0x00C00000u | (st.rand() & ~0x00C00000u);
    else
        *(uint32_t *)(pDefBuf + 0xE4) = st.rand() & ~0x00C00000u;

    *(uint8_t **)(pFortBuf + 0x1B34) = pDiploBuf;
    *(uint32_t *)(pFortBuf + 0x1E4) = st.rand();
    *(uint32_t *)(pFortBuf + 0x1E8) = st.rand();
    *(int32_t *)(pFortBuf + 0x3D8C) = (int32_t)st.range(0x30, 0x50);

    if (st.range(0, 3) == 0) {                              // all-zero diplomacy arm
        pDiploBuf[0x1131] = 0;
        pDiploBuf[0x1132] = 0;
        pDiploBuf[0x1133] = 0;
        pDiploBuf[0x1134] = 0;
    } else {
        pDiploBuf[0x1131] = (uint8_t)st.range(0, 2);
        pDiploBuf[0x1132] = (uint8_t)st.range(0, 2);
        pDiploBuf[0x1133] = (uint8_t)st.range(0, 2);
        pDiploBuf[0x1134] = (uint8_t)st.range(0, 2);
    }
    pDiploBuf[0x1130] = (uint8_t)st.range(0, 1);

    *(int8_t  *)(pFortNode + 0x2F) = (int8_t)st.range(0, 50);
    *(uint8_t *)(pFortNode + 0x31) = (uint8_t)st.range(0, 1);
    *(uint8_t **)(pFortNode + 0xFC) = pFortBuf;

    *(int8_t  *)(pUnitNode + 0x2F) = (int8_t)st.range(0, 50);
    *(uint8_t *)(pUnitNode + 0x31) = (uint8_t)st.range(0, 1);
    *(uint8_t **)(pUnitNode + 0xFC) = pFortBuf;
    *(uint8_t **)(pUnitNode + 0x100) = (st.range(0, 3) == 0) ? NULL : pCompBuf;

    *(int8_t  *)(pWorldNode + 0x2F) = (int8_t)st.range(0, 50);
    *(uint8_t **)(pWorldNode + 0xFC) = pWorldObjBuf;
    *(uint32_t *)(pWorldObjBuf + 0x14) = st.rand();
    *(uint32_t *)(pWorldObjBuf + 0x1C) = st.rand();

    uint32_t mode = st.range(0, 5);
    *(uint32_t *)(pCamBuf + 0x38) = mode;                   // CCameraController::mode38
    if (mode == 0 && st.range(0, 3) == 0)
        *(void **)pCamBuf = NULL;                           // targetFortress NULL arm
    else
        *(void **)pCamBuf = pFortBuf;
    g_pCameraController_5bde80 = (CCameraController *)pCamBuf;

    g_nFortInspectSubmode_5b70ec = (int32_t)st.range(0, 1);
    g_bInspectorHotkeys_5b6eb4 = (int32_t)st.range(0, 1);

    g_pInspectFortNode_5b70ac = (st.range(0, 1) == 0) ? pFortNode : NULL;
    g_5b70a0 = (int32_t)st.range(0, 3);
    g_pSelUnitNode_5b70a8 = (st.range(0, 1) == 0) ? pUnitNode : NULL;
    g_pSelRepairNode_5b70b0 = (st.range(0, 1) == 0) ? pCatNode : NULL;
    g_pInspectObjNode_5b70b4 = (st.range(0, 1) == 0) ? pWorldNode : NULL;

    st.call<StEvalContextMask_t>();
}

// ---- I89 chunk 1 (M077_reply): scrollbar node + waypoint finder (session 455) ----
// UiTree_InsertWorldObjectSorted 0x0048ac20 is NOT self-tested: Mem_Alloc(0xfc/0x100)
// game heap, CUiWorldObjectNode_ctor -> font metrics + tree ctor, and the category
// folder ctor writes vtables - same exclusion as the M075 chunk 5/7 node ctors.

// 0x0048a7a0 CUiScrollBar_HitTestPart: PURE (reads only the 0x3c-byte node buffer +
// the 3 args, writes nothing). Layout fields drawn like the init blocks do it.
typedef int32_t (__attribute__((thiscall)) *StSbHit_t)(uint8_t *, int32_t, int32_t,
                                                        int32_t);
RE_SELFTEST(0x0048a7a0, "CUiScrollBar_HitTestPart", 300)
{
    uint8_t *sb = (uint8_t *)st.buf(0, 0x3c);
    st.fill(sb, 0x3c);
    *(int32_t *)(sb + 0x00) = (int32_t)st.range(0, 100);    // m_nX
    *(int32_t *)(sb + 0x04) = (int32_t)st.range(0, 100);    // m_nY
    *(int32_t *)(sb + 0x08) = (int32_t)st.range(1, 120);    // m_nHeight
    *(int32_t *)(sb + 0x1c) = (int32_t)st.range(0, 6);      // m_nDragMode
    *(int32_t *)(sb + 0x20) = (int32_t)st.range(0, 220);    // m_nThumbY
    *(int32_t *)(sb + 0x24) = (int32_t)st.range(0, 60);     // m_nThumbHeight
    *(int32_t *)(sb + 0x34) = (int32_t)st.range(1, 24);     // m_nTrackWidth
    int32_t x = (int32_t)st.range(0, 140);
    int32_t y = (int32_t)st.range(0, 240);
    int32_t flag = (int32_t)st.range(0, 2);
    // 135f: half the cases aim INSIDE the bar so the thumb-return arms
    // (return 1 / 2 / 3 / 4 / 5 at 0048a7e0..) run: dragMode +0x1c = 0 opens
    // the hit test, x = m_nX + 5 is in the track, and the y sweep hits
    // y < m_nY+thumbH (1), y >= m_nY+m_nHeight-thumbH (2), y < thumbY (3)
    // and the thumbY/thumbY+thumbH pair (4 / 5) (field roles per the
    // decompiled chain, all dwords pinned above).
    if (st.rand() & 1u) {
        *(int32_t *)(sb + 0x00) = 100;   // m_nX
        *(int32_t *)(sb + 0x04) = 10;    // m_nY
        *(int32_t *)(sb + 0x08) = 120;   // m_nHeight
        *(int32_t *)(sb + 0x1c) = 0;     // m_nDragMode -> hit test runs
        *(int32_t *)(sb + 0x20) = 40;    // m_nThumbY
        *(int32_t *)(sb + 0x24) = 20;    // m_nThumbHeight
        *(int32_t *)(sb + 0x34) = 30;    // m_nTrackWidth
        x = 110;
        y = 5 + 10 * (int32_t)st.range(0, 12);
        flag = 1;
    }
    st.ret(st.call<StSbHit_t>(sb, x, y, flag));
}

// 0x0048ab60 CUiScrollBar_ClampAndRecalcThumb: writes only the node itself plus the
// HUD word at [g_HudState_5b6dfc + 0x13e6] - HUD global aimed at an st buffer so the
// dirty-flag store is compared. height >= 1 keeps every IDIV divisor nonzero.
typedef void (__attribute__((thiscall)) *StSbClamp_t)(uint8_t *);
RE_SELFTEST(0x0048ab60, "CUiScrollBar_ClampAndRecalcThumb", 300)
{
    uint8_t *sb = (uint8_t *)st.buf(0, 0x3c);
    st.fill(sb, 0x3c);
    *(int32_t *)(sb + 0x04) = (int32_t)st.range(0, 100);    // m_nY
    *(int32_t *)(sb + 0x08) = (int32_t)st.range(1, 200);    // m_nHeight
    *(int32_t *)(sb + 0x0c) = (int32_t)((int32_t)st.range(0, 405) - 5);   // m_nContentHeight
    *(int32_t *)(sb + 0x10) = (int32_t)((int32_t)st.range(0, 550) - 50);  // m_nScrollOffset
    *(int32_t *)(sb + 0x34) = (int32_t)st.range(1, 20);     // m_nTrackWidth
    uint8_t *hud = (uint8_t *)st.buf(1, 0x13e8);
    st.fill(hud, 0x13e8);
    g_HudState_5b6dfc = hud;                 // g_HudState_5b6dfc
    st.call<StSbClamp_t>(sb);
}

// 0x0048a830 CUiScrollBar_HandleMouseEvent: types 0x11/0x12/0x13 and x,y from a
// 6-byte packed event; clock globals forced to the cached branch so the 500 ms
// deadline is deterministic; the cue player at 0x005220f0 (ORIGINAL code in the
// selftest, same both sides) is short-circuited by g_SoundSfxVolIdx = 0
// (0x005ef064) AFTER its
// deref chain, which needs a fake manager [mgr+0x394] -> cue array (cue 0x9c).
typedef void (__attribute__((thiscall)) *StSbEvt_t)(uint8_t *, const uint8_t *);
RE_SELFTEST(0x0048a830, "CUiScrollBar_HandleMouseEvent", 300)
{
    uint8_t *sb = (uint8_t *)st.buf(0, 0x3c);
    st.fill(sb, 0x3c);
    *(int32_t *)(sb + 0x00) = (int32_t)st.range(0, 60);     // m_nX
    *(int32_t *)(sb + 0x04) = (int32_t)st.range(0, 60);     // m_nY
    *(int32_t *)(sb + 0x08) = (int32_t)st.range(25, 200);   // height (IDIV safe)
    *(int32_t *)(sb + 0x0c) = (int32_t)st.range(1, 400);    // content
    *(int32_t *)(sb + 0x10) = (int32_t)((int32_t)st.range(0, 430) - 30);  // offset
    *(int32_t *)(sb + 0x1c) = (int32_t)st.range(0, 6);      // drag mode
    *(int32_t *)(sb + 0x20) = (int32_t)st.range(0, 240);    // thumbY
    *(int32_t *)(sb + 0x24) = (int32_t)st.range(1, 60);     // thumbHeight
    *(int32_t *)(sb + 0x34) = (int32_t)st.range(1, 20);     // width
    *(uint32_t *)(sb + 0x38) = st.range(0, 0x7fffffff);     // next repeat

    uint8_t *evt = (uint8_t *)st.buf(2, 6);
    uint32_t t = st.range(0, 2);
    evt[0] = (t == 0) ? 0x11 : (t == 1 ? 0x12 : 0x13);
    evt[1] = (uint8_t)st.range(1, 255);   // M145-11: type is ONE byte (0048a84e MOV
                                          // AL,[EDI]); a nonzero pad byte diverges if
                                          // the C site ever reads a word/sign-extends
    *(int16_t *)(evt + 2) = (int16_t)((int32_t)st.range(0, 500) - 250);  // M145-11:
    *(int16_t *)(evt + 4) = (int16_t)((int32_t)st.range(0, 500) - 250);  // signed:
                                          // arms the MOVSX loads 0048a83b/0048a83f
                                          // and the case-5 [+0x28] store 0048a8e0

    uint8_t *hud = (uint8_t *)st.buf(1, 0x13e8);
    st.fill(hud, 0x13e8);
    g_HudState_5b6dfc = hud;                 // g_HudState_5b6dfc

    g_ClockPauseCount_5bd960 = 1;                     // g_ClockPauseCount
    g_ClockPausedAt_5bd964 = st.range(0, 0x7ffffff0); // g_ClockPausedAt
    g_ClockBaseTick_5bd968 = st.range(0, 0x7ffffff0); // g_ClockBaseTick

    uint8_t *mgr = (uint8_t *)st.buf(3, 0x398);             // fake g_SoundMgr_5b78c8
    uint8_t *cues = (uint8_t *)st.buf(4, 0x9d * 0x1c);      // cue record array
    *(uint32_t *)(mgr + 0x394) = (uint32_t)(uintptr_t)cues; // [mgr+0x394]
    *(uint32_t *)(mgr + 0x390) = (uint32_t)(uintptr_t)cues;
    *(int16_t *)(cues + 0x9c * 0x1c) = 0;                   // cue 0x9c: id != -1
    g_SoundMgr_5b78c8 = (SoundManager *)mgr;
    g_SoundSfxVolIdx = 0;                    // 0x005ef064 gate
    st.call<StSbEvt_t>(sb, evt);
}

// 0x0048a950 CUiScrollBar_UpdateContinuousScrollAndDrag: drag-mode switch + the
// cursor/clock globals pinned (cached-clock branch -> no timeGetTime); the inner
// HitTestPart/ClampAndRecalc run ORIGINAL on that side, static-rebuilt on this one.
typedef void (__attribute__((thiscall)) *StSbUpd_t)(uint8_t *);
RE_SELFTEST(0x0048a950, "CUiScrollBar_UpdateContinuousScrollAndDrag", 300)
{
    uint8_t *sb = (uint8_t *)st.buf(0, 0x3c);
    st.fill(sb, 0x3c);
    *(int32_t *)(sb + 0x00) = (int32_t)st.range(0, 60);
    *(int32_t *)(sb + 0x04) = (int32_t)st.range(0, 60);
    *(int32_t *)(sb + 0x08) = (int32_t)st.range(25, 200);   // height - 24 > 0
    *(int32_t *)(sb + 0x0c) = (int32_t)st.range(1, 400);
    *(int32_t *)(sb + 0x10) = (int32_t)((int32_t)st.range(0, 430) - 30);
    *(int32_t *)(sb + 0x1c) = (int32_t)st.range(0, 6);      // 0..6 incl. default
    *(int32_t *)(sb + 0x20) = (int32_t)st.range(0, 240);
    *(int32_t *)(sb + 0x24) = (int32_t)st.range(1, 60);
    *(int32_t *)(sb + 0x28) = (int32_t)((int32_t)st.range(0, 80) - 40);   // dragStartMouseY
    *(int32_t *)(sb + 0x2c) = (int32_t)((int32_t)st.range(0, 80) - 40);   // dragStartOffset
    *(int32_t *)(sb + 0x34) = (int32_t)st.range(1, 20);
    *(uint32_t *)(sb + 0x38) = st.range(0, 0x7fffffff);     // next repeat

    g_ClockPauseCount_5bd960 = 1;
    g_ClockPausedAt_5bd964 = st.range(0, 0x7ffffff0);
    g_ClockBaseTick_5bd968 = st.range(0, 0x7ffffff0);
    g_CursorX_5b7874 = (int32_t)st.range(0, 120);  // g_CursorX_5b7874
    g_CursorY_5b7878 = (int32_t)st.range(0, 240);  // g_CursorY_5b7878
    uint8_t *hud = (uint8_t *)st.buf(1, 0x13e8);
    st.fill(hud, 0x13e8);
    g_HudState_5b6dfc = hud;
    st.call<StSbUpd_t>(sb);
}

// 0x0048aec0 Waypoint_FindNextActiveIndex: reads the real global arrays at
// 0x005b6f28 (8 object slots - pointed into an st buffer) / 0x005b6ea8 (state
// bytes) / 0x005b6f58 (current index, -1..8) and returns the chosen index.
typedef int32_t (__attribute__((fastcall)) *StWpNext_t)(int32_t);
RE_SELFTEST(0x0048aec0, "Waypoint_FindNextActiveIndex", 300)
{
    uint8_t *marks = (uint8_t *)st.buf(0, 8 * 8);
    st.fill(marks, 8 * 8);
    void **wp = ((void **)(uintptr_t)&g_apSpecialPlacedObjs_5b6f28);
    for (int i = 0; i < 8; ++i)
        wp[i] = (st.range(0, 2) == 0) ? NULL : (void *)(marks + i * 8);
    int8_t *state = g_abSlotStates_5b6ea8;
    for (int i = 0; i < 8; ++i)
        state[i] = (int8_t)st.range(0, 1);
    g_nHudScriptIndex_5b6f58 = (int32_t)st.range(0, 9) - 1;  // cur -1..8
    int32_t cyc = (int32_t)st.range(0, 1);
    st.ret(st.call<StWpNext_t>(cyc));
}

// ---- I89 chunk 2 (M077): 0x0048af40 CFortress_IsPointOccludedByTerrain ----
// Everything the body touches is seeded: gate byte [[0x005b6ed0]+8] (CRadarDisplay
// flag), fortress record (posX 0x1fc / posZ 0x200 finite floats, flags2e0 0x2e0
// with/without 0x200000), waypoint Y 0x00589a84, terrain-chunk array 0x005b7538
// (count 0..4, stride 4, slot = chunk ptr). Chunk +0x30 owner NULL or
// StWorld_ColModel (categoryIdx 0..5 into g_TerrainFlagTab 0x0058b194, first
// dword seeded 1..3 - value 2 takes the skip arm); chunk +0x28 collider NULL or
// a mock object whose vtable slot +0x18 returns a per-collider tag bit (same in
// both runs, no st.rand inside). Transform floats +0xb0..+0xe8 kept small so the
// local-space ray segments stay finite. No Mem_Alloc, no global writes -> fully
// diffable. (Radar_InitAndGenerateTerrainMap 0x0048b350 is NOT self-testable:
// Mem_Alloc game heap, VFS file probe, LBM_Save -> same exclusion as the M075
// node ctors.)
static int32_t __attribute__((thiscall)) StWorld_MockTerrainRaycast(
    uint8_t *self, const float *start, const float *end, float *hitOut)
{
    (void)hitOut;
    // M144-6: echo the transformed ray into the chunk record (self+0x0c = the
    // chunk st.buf pointer the fixture pins; +0x40..0x57 are never read by the
    // body) so the x87 FADD/FSTP order of the 0xb0..0xe8 chain is observable.
    if (start && end) {
        uint8_t *ch = (uint8_t *)(uintptr_t)*(uint32_t *)(self + 0x0c);
        for (int j = 0; j < 3; j++) {
            *(float *)(ch + 0x40 + j * 4) = start[j];
            *(float *)(ch + 0x4c + j * 4) = end[j];
        }
    }
    return (int32_t)(self[0x08] & 1);              // deterministic per collider
}
typedef int32_t (__attribute__((thiscall)) *StOccl_t)(uint8_t *, float, float, float);
RE_SELFTEST(0x0048af40, "CFortress_IsPointOccludedByTerrain", 300)
{
    uint8_t *gate = (uint8_t *)st.buf(0, 0x40);
    st.fill(gate, 0x40);
    g_pFocusObj_5b6ed0 = gate;

    uint8_t *fort = (uint8_t *)st.buf(1, 0x300);
    st.fill(fort, 0x300);
    *(float *)(fort + 0x1fc) = (float)((int32_t)st.range(0, 200) - 100);
    *(float *)(fort + 0x200) = (float)((int32_t)st.range(0, 200) - 100);
    *(uint32_t *)(fort + 0x2e0) = st.range(0, 1) ? 0x00200000u : 0u;
    g_DefaultWeatherCamY_589a84 = (float)((int32_t)st.range(0, 100) - 50);

    // st.buf has slots 0..7 only: chunk/owner/collider records are sub-blocks.
    int32_t n = (int32_t)st.range(0, 4);
    uint8_t *arr = (uint8_t *)st.buf(2, 12);            // {data, count, stride}
    uint32_t *slots = (uint32_t *)st.buf(3, 16);
    *(int32_t *)(arr + 0x00) = (int32_t)(uintptr_t)slots;
    *(int32_t *)(arr + 0x04) = n;
    *(int32_t *)(arr + 0x08) = 4;
    g_TerrainChunkArray_5b7538 = (CDynArray *)arr;

    uint8_t *chunkBase = (uint8_t *)st.buf(4, 4 * 0x100);   // 0x100 per chunk (reads <= +0xe8)
    uint8_t *ownBase   = (uint8_t *)st.buf(5, 4 * 0x160);   // owner records (read +0x154)
    uint8_t *colBase   = (uint8_t *)st.buf(6, 4 * 0x20);    // colliders (vtable +0x00, tag +0x08)
    void **vtbl = (void **)st.buf(7, 32);
    vtbl[6] = (void *)&StWorld_MockTerrainRaycast;          // CALL [EAX+0x18]

    int32_t oddArm = (int32_t)st.range(0, 1);      // M144-6: non-dyadic transform
    for (int32_t i = 0; i < n; ++i) {              // elements -> addition order matters
        uint8_t *ch = chunkBase + i * 0x100;
        st.fill(ch, 0xf0);
        for (int j = 0x00; j <= 0x38; j += 4) {              // 3x4 world->chunk transform
            float t = (float)((int32_t)st.range(0, 16) - 8) * 0.25f;
            if (oddArm)
                t += (float)((int32_t)st.range(0, 16) - 8) * 0.1f;  // non-exact products
            *(float *)(ch + 0xb0 + j) = t;
        }
        slots[i] = (uint32_t)(uintptr_t)ch;
        if (st.range(0, 1)) {
            uint8_t *own = ownBase + i * 0x160;
            st.fill(own, 0x158);
            int32_t ti = (int32_t)st.range(0, 5);
            *(int32_t *)(own + 0x154) = ti;
            g_TerrainFlagTab[ti * 7] = (int32_t)st.range(1, 3);
            *(uint32_t *)(ch + 0x30) = (uint32_t)(uintptr_t)own;
        } else {
            *(uint32_t *)(ch + 0x30) = 0;
        }
        if (st.range(0, 1)) {
            uint8_t *col = colBase + i * 0x20;
            col[0x08] = (uint8_t)st.range(0, 1);            // mock return tag
            *(uint32_t *)(col + 0x0c) = (uint32_t)(uintptr_t)ch;  // mock echo target (M144-6)
            *(void **)(col + 0x00) = vtbl;
            *(uint32_t *)(ch + 0x28) = (uint32_t)(uintptr_t)col;
        } else {
            *(uint32_t *)(ch + 0x28) = 0;
        }
    }

    float x = (float)((int32_t)st.range(0, 120) - 60) * 0.5f;
    float y = (float)((int32_t)st.range(0, 120) - 60) * 0.5f;
    float z = (float)((int32_t)st.range(0, 120) - 60) * 0.5f;
    st.ret(st.call<StOccl_t>(fort, x, y, z));
}

// ---- I89 chunk 3 (M077): CRadarDisplay core 0x0048b890/b900/b930/b960 ----
// Init: table slot [0x005b1a5c] = st.buf with random int16 at +0x1928/192a/1930/
// 1932 (negatives exercise MOVSX+SAR vs SHR); object buffer +0..+0x2f diffed,
// return = self pointer.
// ZoomOut/ZoomIn: pure signed int16 math on +0x04 incl. >1600/<=200/
// negative/wrap cases; [0x005bde80] = NULL so the Update callee early-outs
// identically in both runs.
// Update: fake 2-level [0x005bde80] -> ctrl st.buf, ctrl[0] = fort st.buf with
// dword +0x188 in {0, pos, neg} x flag byte_09 x force byte; base != 0 (avoids
// the eff/base divide-by-zero NaN payload). Both paths FILD+FIDIV vs the C
// int->float division (x87 both sides).
typedef uint8_t *(__attribute__((thiscall)) *StRadarInit_t)(uint8_t *);
typedef char (__attribute__((thiscall)) *StRadarZoom_t)(uint8_t *);
typedef void (__attribute__((thiscall)) *StRadarUpd_t)(uint8_t *, uint8_t);

RE_SELFTEST(0x0048b890, "CRadarDisplay_Init", 200)
{
    uint8_t *tab = (uint8_t *)st.buf(0, 0x1938);
    st.fill(tab, 0x1938);
    *(int16_t *)(tab + 0x1930) = (int16_t)((int32_t)st.range(0, 600) - 300);
    *(int16_t *)(tab + 0x1932) = (int16_t)((int32_t)st.range(0, 600) - 300);
    g_pUiLayoutData_5b1a5c = tab;

    uint8_t *radar = (uint8_t *)st.buf(1, 0x30);
    st.fill(radar, 0x30);
    st.ret((uint32_t)(uintptr_t)st.call<StRadarInit_t>(radar));
}

RE_SELFTEST(0x0048b900, "CRadarDisplay_ZoomOut", 300)
{
    g_pCameraController_5bde80 = NULL;          // Update callee early-out
    uint8_t *radar = (uint8_t *)st.buf(0, 0x30);
    st.fill(radar, 0x30);
    int32_t pick = st.range(0, 3);
    int16_t base = pick == 0 ? (int16_t)st.range(1600, 32767)
               : pick == 1 ? (int16_t)((int32_t)st.range(0, 32768) - 32768)
               : pick == 2 ? (int16_t)st.range(1, 1600)
               : (int16_t)st.range(600, 12000);    // doubling wrap cases
    *(int16_t *)(radar + 0x04) = base;
    st.ret(st.call<StRadarZoom_t>(radar));
}

RE_SELFTEST(0x0048b930, "CRadarDisplay_ZoomIn", 300)
{
    g_pCameraController_5bde80 = NULL;
    uint8_t *radar = (uint8_t *)st.buf(0, 0x30);
    st.fill(radar, 0x30);
    int32_t pick = st.range(0, 3);
    int16_t base = pick == 0 ? (int16_t)((int32_t)st.range(0, 32968) - 32768)
               : pick == 1 ? (int16_t)st.range(201, 400)     // half-clamp band
               : pick == 2 ? (int16_t)st.range(401, 32767)
               : (int16_t)st.range(300, 3000);
    *(int16_t *)(radar + 0x04) = base;
    st.ret(st.call<StRadarZoom_t>(radar));
}

RE_SELFTEST(0x0048b960, "CRadarDisplay_UpdateEffectiveRangeAndScale", 300)
{
    uint8_t *radar = (uint8_t *)st.buf(0, 0x30);
    st.fill(radar, 0x30);
    int32_t base = (int32_t)((int32_t)st.range(0, 65535) - 32768);
    if (base == 0) base = 1;                                    // avoid /0 NaN
    *(int16_t *)(radar + 0x04) = (int16_t)base;
    *(int32_t *)(radar + 0x10) = (int32_t)((int32_t)st.range(0, 128) - 64);    // halfWidth FILD
    radar[0x09] = (uint8_t)st.range(0, 1);                      // observatory flag

    uint8_t *ctrl = (uint8_t *)st.buf(1, 8);
    uint8_t *fort = (uint8_t *)st.buf(2, 0x190);
    st.fill(fort, 0x190);
    *(int32_t *)(fort + 0x188) = st.range(0, 2) == 0 ? 0
                               : (int32_t)((int32_t)st.range(0, 10) - 5);
    int32_t shape = st.range(0, 2);
    if (shape == 0) g_pCameraController_5bde80 = NULL;       // gate arm 1
    else {
        *(uint32_t *)ctrl = shape == 1 ? 0u : (uint32_t)(uintptr_t)fort;
        g_pCameraController_5bde80 = (CCameraController *)ctrl;                   // gate arm 2/3
    }
    st.call<StRadarUpd_t>(radar, (uint8_t)st.range(0, 1));
}

// ---- I89 chunk 4 (M077): CRadarDisplay_Render 0x0048b9e0 ----
// pick 0/1: the two entry gates ([0x005bde80] NULL / ctrl[+0] NULL).
// pick 2/3: full pass through ALL five sections: header bounds + map-blit
// (terrain blit = no-op stub at [0x005b3f80]; its float args are NOT hashed,
// the mapScale chain keeps a rare-ulp risk and is invisible downstream),
// world objects / projectiles / deposits / waypoint / fortress list.
// Pixels are FORCED outside the circular mask: word [maskDesc+0x08] = 0 with
// py = halfHeight > 0 hits the first guard (0048c7d4-48c7e2) -> IsPixel false,
// so 0x005b3f6c is never reached. ppm = 0 -> rx = ry = 0 everywhere.
// g_5b89bc = 0 skips SoundAccumChannel (rebuilt, needs a live sound system);
// radar[8] = 1 and targetFortress->flags2e0 |= 0x200000 make the REBUILT
// CFortress_IsPointOccludedByTerrain early-return 0 (0048af48/48af57).
// UpdateEffectiveRangeAndScale early-outs (byte_09=0, [fort+0x188]=0,
// force=0), so eff/ppm/halfW/H stay as seeded.
// st.ret hashes g_fRadarRelX/Yaw/RelZ ([0x005b9cc0/c4/c8]) - written by the
// ORIGINAL helper 0x0048c650 and by our inline chains; must be bit-equal.
typedef void (__attribute__((thiscall)) *StRender_t)(uint8_t *);
static void __attribute__((fastcall)) st_radarBlitNoop(
    void *a, void *b, float c, float d, float e, float f)
{ (void)a; (void)b; (void)c; (void)d; (void)e; (void)f; }

RE_SELFTEST(0x0048b9e0, "CRadarDisplay_Render", 300)
{
    int32_t pick = st.range(0, 3);

    // ctrl = the object at [0x005bde80]: +0x00 the fortress, +0x80 a float that
    // goes to the terrain blit (`FLD [EDI+0x80]` 0048bb07, EDI = [0x005bde80]
    // 0048ba6c). HC4: the buffer was 8 bytes, so that read hit the guard page.
    uint8_t *ctrl = (uint8_t *)st.buf(0, 0x84);
    *(float *)(ctrl + 0x80) = (float)st.range(0, 64) * 0.125f;
    uint8_t *fort = (uint8_t *)st.buf(1, 0x2e4);                 // CFortress fields
    st.fill(fort, 0x2e4);
    float fx = (float)((int32_t)st.range(0, 80) - 40) * 0.25f, fz = (float)((int32_t)st.range(0, 80) - 40) * 0.25f;
    *(float *)(fort + 0x1fc) = fx;                               // posX
    *(float *)(fort + 0x200) = fz;                               // posZ
    *(int32_t *)(fort + 0x188) = 0;                              // Update: no observatory
    *(uint32_t *)(fort + 0x2e0) = 0x200000u;                     // occlusion early-out
    g_pCameraController_5bde80 =
        pick == 0 ? (CCameraController *)NULL : (CCameraController *)(pick == 1 ? NULL : ctrl);    // gate 1 / gate 2
    *(uint32_t *)ctrl = (pick == 1) ? 0u : (uint32_t)(uintptr_t)fort;

    uint8_t *radar = (uint8_t *)st.buf(2, 0x30);
    st.fill(radar, 0x30);
    radar[0x08] = 1; radar[0x09] = 0;                            // LOS gate / obs flag
    *(int16_t *)(radar + 0x04) = (int16_t)st.range(100, 900);    // base (unused)
    // M138i: eff reaches the fMin/fMax stores signed (MOVSX word [ESI+6]
    // 0048ba08; C (int32_t)self->nEffectiveRange_06 with the int16_t field).
    int16_t effR = (int16_t)st.range(10, 900);                 // eff (nonzero)
    *(int16_t *)(radar + 0x06) = (int16_t)(st.range(0, 1) ? effR : -effR);
    *(int32_t *)(radar + 0x0c) = 0xe6;                           // mask sprite idx
    *(int32_t *)(radar + 0x10) = st.range(1, 64);                // halfWidth
    *(int32_t *)(radar + 0x14) = st.range(1, 64);                // halfHeight
    *(float *)(radar + 0x28) = (pick >= 2) ? 0.0f                // ppm: rx=ry=0
                                           : (float)((int32_t)st.range(0, 16) - 8) * 0.125f;
    g_pFocusObj_5b6ed0 = radar;                       // self alias ([+6] read)

    uint8_t *tab = (uint8_t *)st.buf(3, 0x1938);                 // g_pUiLayoutData_5b1a5c
    st.fill(tab, 0x1938);
    *(int16_t *)(tab + 0xe6 * 0x1c + 0x08) = 0;                  // mask width guard -> false
    g_pUiLayoutData_5b1a5c = tab;

    uint8_t *sheet = (uint8_t *)st.buf(4, 0x24);                 // CSpriteSheet
    st.fill(sheet, 0x24);
    // M138i: signed width/height (MOVSX [EBX]/[EBX+2] 0048ba76/0048ba9f then the
    // CDQ/SUB/SAR truncating /2 idiom 0048ba7b,88,8a = C (int32_t)width / 2).
    *(int16_t *)(sheet + 0x00) = (int16_t)((int32_t)st.range(0, 600) - 300);  // width
    *(int16_t *)(sheet + 0x02) = (int16_t)((int32_t)st.range(0, 600) - 300);  // height
    g_pRadarSpriteSheet_5b7124 = sheet;
    g_nRadarCenterX = (int16_t)((int32_t)st.range(0, 100) - 50); // g_nRadarCenterX
    g_nRadarCenterZ = (int16_t)((int32_t)st.range(0, 100) - 50); // g_nRadarCenterZ
    g_pSpriteSpanMask_5b38a8 = st.buf(5, 0x10);             // circular mask (opaque)
    typedef void (__attribute__((fastcall)) *StBlitT)(void *, void *, float, float,
                                                      float, float);
    g_pfnRadarBlitTerrain = st_radarBlitNoop;           // CALL [0x005b3f80]

    // five section heads/gates
    // HC4 (2026-11-12): every object of the full pass was asked from st.buf()
    // slots 10..56. The harness has 8 slots (0..7) and returns NULL for any
    // other, so the test body itself faulted on its first store in every
    // pick >= 2 case (152 of 300, the same on both sides): the five sections
    // were NEVER run by this test. They are carved from one arena in slot 6
    // now (zeroed by st.buf like a slot; no guard page between the objects).
    uint8_t *sel = NULL;
    uint8_t *arena = (uint8_t *)st.buf(6, 0x3000);
    size_t arenaUsed = 0;
    auto carve = [&](size_t n) -> uint8_t * {
        uint8_t *q = arena + arenaUsed;
        arenaUsed += (n + 3) & ~(size_t)3;
        if (arenaUsed > 0x3000) return (uint8_t *)0;             // faults: shows in the report
        return q;
    };
    if (pick >= 2) {
        // world objects [0x005acb90]: elem -> wObj (+4 -> inner -> +0x10 placed,
        // +0x14/+0x1c x/z floats)
        uint8_t *woArr = carve(0x0c);
        uint8_t *woData = carve(16);
        *(int32_t *)(woArr + 0x04) = st.range(0, 3);
        *(int32_t *)(woArr + 0x08) = 4;
        *(void **)woArr = woData;
        for (int32_t k = 0; k < 4; ++k) {
            uint8_t *wObj = carve(0x08);
            uint8_t *inner = carve(0x20);
            uint8_t *placed = st.range(0, 3) == 0 ? NULL
                            : carve(0x38);
            *(void **)wObj = (void *)wObj;                       // slot0 unused
            *(void **)(wObj + 0x04) = inner;
            *(void **)(inner + 0x10) = placed;
            *(float *)(inner + 0x14) = (float)((int32_t)st.range(0, 100) - 50) * 0.5f;
            *(float *)(inner + 0x1c) = (float)((int32_t)st.range(0, 100) - 50) * 0.5f;
            if (placed) {
                *(uint32_t *)(placed + 0x20) =
                    (uint32_t)(st.range(0, 1) ? 0x10000 : 0) | (uint32_t)st.range(0, 0xff);
                *(uint8_t *)(placed + 0x32) = (uint8_t)st.range(0, 1);
                if (st.range(0, 3) == 0) sel = placed;
            }
            *(void **)(woData + k * 4) = wObj;
        }
        *(void **)&g_ObjectArrayOwner_5acb90 = woArr;   // first dword of the in-place owner block

        // projectiles [0x005b74e0]: elem -> proj (0x54d, +0x70 -> body x/y/z)
        uint8_t *pjArr = carve(0x0c);
        uint8_t *pjData = carve(8);
        *(int32_t *)(pjArr + 0x04) = st.range(1, 2);
        *(int32_t *)(pjArr + 0x08) = 4;
        *(void **)pjArr = pjData;
        for (int32_t k = 0; k < 2; ++k) {
            uint8_t *proj = carve(0x54d);
            uint8_t *body = carve(0x20);
            proj[0x54c] = (uint8_t)st.range(0, 1);
            *(void **)(proj + 0x70) = body;
            float off = k == 0 ? 2.0f : 2000.0f;                 // in / far out of range
            *(float *)(body + 0x14) = fx + off;
            *(float *)(body + 0x18) = 0.0f;
            *(float *)(body + 0x1c) = fz + off;
            *(void **)(pjData + k * 4) = proj;
        }
        g_pJumpgateArr_5b74e0 = pjArr;
        g_5b89bc = 0;                      // voice disabled

        // deposits [0x005b7508]: elem -> depObj (+0 -> inner -> +0x10 placed,
        // +0x14/+0x1c floats)
        uint8_t *dpArr = carve(0x0c);
        uint8_t *dpData = carve(8);
        *(int32_t *)(dpArr + 0x04) = st.range(1, 2);
        *(int32_t *)(dpArr + 0x08) = 4;
        *(void **)dpArr = dpData;
        for (int32_t k = 0; k < 2; ++k) {
            uint8_t *depObj = carve(0x08);
            uint8_t *inner = carve(0x20);
            uint8_t *placed = st.range(0, 3) == 0 ? NULL
                            : carve(0x38);
            *(void **)depObj = inner;
            *(void **)(inner + 0x10) = placed;
            *(float *)(inner + 0x14) = (float)((int32_t)st.range(0, 100) - 50) * 0.5f;
            *(float *)(inner + 0x1c) = (float)((int32_t)st.range(0, 100) - 50) * 0.5f;
            if (placed) {
                *(uint32_t *)(placed + 0x20) =
                    (uint32_t)(st.range(0, 1) ? 0x10000 : 0) | (uint32_t)st.range(0, 0xff);
                if (st.range(0, 3) == 0) sel = placed;
            }
            *(void **)(dpData + k * 4) = depObj;
        }
        *(void **)&g_DynArrayOwner_5b7508 = dpArr;   // first dword of the in-place owner block

        // waypoint
        int32_t wpIdx = st.range(0, 7);
        g_nHudScriptIndex_5b6f58 = wpIdx;
        uint8_t *wpObj = carve(0x20);
        *(float *)(wpObj + 0x14) = (float)((int32_t)st.range(0, 100) - 50) * 0.5f;
        *(float *)(wpObj + 0x1c) = (float)((int32_t)st.range(0, 100) - 50) * 0.5f;
        (((CEditorPlacedObject **)(uintptr_t)&g_apSpecialPlacedObjs_5b6f28))[wpIdx] = (CEditorPlacedObject *)wpObj;
        *(uint8_t *)(0x005b6ea8 + (uintptr_t)wpIdx) = (uint8_t)st.range(0, 1);

        // fortress list [0x00574c80]: fortA (+0x18 placed, +0x1d4/+0x1b4/+0x1d8/
        // +0x1d9 subs, posX/posZ) -> fortB
        uint8_t *fortA = carve(0x208);
        uint8_t *fortB = carve(0x208);
        st.fill(fortA, 0x208); st.fill(fortB, 0x208);
        *(void **)fortA = fortB;                                 // +0x00 next
        *(void **)fortB = NULL;
        *(float *)(fortA + 0x1fc) = (float)((int32_t)st.range(0, 80) - 40) * 0.25f;
        *(float *)(fortA + 0x200) = (float)((int32_t)st.range(0, 80) - 40) * 0.25f;
        *(float *)(fortB + 0x1fc) = (float)((int32_t)st.range(0, 80) - 40) * 0.25f;
        *(float *)(fortB + 0x200) = (float)((int32_t)st.range(0, 80) - 40) * 0.25f;
        for (uint8_t *ftx = fortA; ftx != NULL; ftx = *(uint8_t **)ftx) {
            uint8_t *placed = st.range(0, 3) == 0 ? NULL
                            : carve(0x38);
            *(void **)(ftx + 0x18) = placed;
            if (placed) {
                *(uint32_t *)(placed + 0x20) =
                    (uint32_t)(st.range(0, 1) ? 0x10000 : 0) | (uint32_t)st.range(0, 0xff);
                *(uint8_t *)(placed + 0x32) = (uint8_t)st.range(0, 1);
                if (st.range(0, 3) == 0) sel = placed;
            }
            *(int32_t *)(ftx + 0x1d4) = (ftx == fortA) ? st.range(0, 4) : 0;
            *(uint8_t *)(ftx + 0x1d8) = (uint8_t)st.range(0, 1);
            for (int32_t j = 0; j < 4; ++j) {
                *(uint8_t *)(ftx + 0x1d9 + j) = (uint8_t)st.range(0, 1);
                {   // HC4: all four (was j < 3): the count at +0x1d4 goes to 4 and
                    // the j == 3 pointer was random fill (fault at 0048c53e).
                    uint8_t *sub = carve(0x178);
                    *(float *)(sub + 0x16c) = (float)((int32_t)st.range(0, 100) - 50) * 0.5f;
                    *(float *)(sub + 0x174) = (float)((int32_t)st.range(0, 100) - 50) * 0.5f;
                    *(void **)(ftx + 0x1b4 + j * 4) = sub;
                }
            }
        }
        g_pEntityListHead_574c80 = (CFortress *)fortA;
        g_pActiveUiNode_5b6ed8 = sel;                     // selected (CMP arms)
    } else {
        *(void **)&g_ObjectArrayOwner_5acb90 = NULL;
        g_pJumpgateArr_5b74e0 = NULL;
        *(void **)&g_DynArrayOwner_5b7508 = NULL;
        g_nHudScriptIndex_5b6f58 = -1;
        g_pEntityListHead_574c80 = NULL;
    }

    st.call<StRender_t>(radar);

    uint32_t a = *((uint32_t *)(uintptr_t)&g_fRadarRelX);             // relX bits
    uint32_t b = *((uint32_t *)(uintptr_t)&g_fRadarYaw);             // yaw bits
    uint32_t c = *((uint32_t *)(uintptr_t)&g_fRadarRelZ);             // relZ bits
    st.ret(a * 0x01000193u + b * 0x3b9aca07u + c);
}

// ---- I89 chunk 5 (M077): 0x0048c610/0x0048c650/0x0048c790/0x0048c7c0/
// 0x0048c9e0/0x0048c9f0 (radar helpers + viewport setters, session 459) ----
// LESSON (run 1 of these tests): st.range with a negative lo returns a uint32_t
// whose wraparound is the right SIGNED value, but a direct (float) cast of it
// gives ~4.29e9 - huge floats flow into the function and the original (FISTP
// QWORD -> low dword) vs our (int32 cast) truncation diverge. ALWAYS cast the
// value signed before scaling (M143t form: st.range(0, A + B) - A). Every
// generator below keeps values far inside int32.

// Rounding model is PUNCHED by this test: the ±0.5 branch mapping of the
// FCOMP/FNSTSW/TEST AH,0x41 pattern (see world.cpp def) either matches the
// original on all 300 inputs or the test fails. Inputs stay inside
// |v| < 2^31 and non-NaN: the original FISTPs a QWORD via 0x005283d0 and
// returns the low dword, a C int32 cast saturates to INT_MIN beyond that.
RE_SELFTEST(0x0048c610, "Math_RoundFloatToInt", 300)
{
    float v;
    if (st.range(0, 2) == 0) {
        v = (float)(int32_t)((int32_t)st.range(0, 8191) - 4096) * 0.5f;        // exact .5 ties
    } else if (st.range(0, 1) == 0) {
        // A988t guard: ODD ints in [2^23,2^24): there float(v±0.5) rounds away
        // from the exact half the x87 arm keeps, so an SSE build must fail.
        v = (float)(int32_t)(st.range(4194304, 8388607) * 2 + 1);
        if (st.range(0, 1)) v = -v;
    } else {
        v = 0.0f;
        for (int k = 0; k < 40; ++k) {
            uint32_t bits = st.rand();
            float cand;
            memcpy(&cand, &bits, 4);
            if (cand > -65536.0f && cand < 65536.0f) { v = cand; break; }
        }
    }
    st.ret(st.call<int32_t (__attribute__((stdcall)) *)(float)>(v));
}

// camera [0x005bde80]: [0] = targetFortress (posX +0x1fc / posZ +0x200),
// +0x80 = yaw; radar object: fPixelsPerMeter_28, nHalfWidth_10/_14. The
// g_fRadarRel*/Yaw globals and the out words are compared (globals via the
// whole-.data compare; outs via st.ret).
RE_SELFTEST(0x0048c650, "CRadarDisplay_WorldXZToRadarPixel", 300)
{
    uint8_t *ctrl = (uint8_t *)st.buf(0, 0x88);
    uint8_t *fort = (uint8_t *)st.buf(1, 0x204);
    float fx = (float)(int32_t)((int32_t)st.range(0, 800) - 400) * 0.25f;
    float fz = (float)(int32_t)((int32_t)st.range(0, 800) - 400) * 0.25f;
    *(float *)(fort + 0x1fc) = fx;
    *(float *)(fort + 0x200) = fz;
    *(void **)ctrl = fort;
    *(float *)(ctrl + 0x80) = (float)(int32_t)((int32_t)st.range(0, 100) - 50) * 0.125f; // yaw ~[-6.25,6.25]
    g_pCameraController_5bde80 = (CCameraController *)ctrl;

    uint8_t *radar = (uint8_t *)st.buf(2, 0x30);
    st.fill(radar, 0x30);
    *(float *)(radar + 0x28) = (float)(int32_t)((int32_t)st.range(0, 32) - 16) * 0.0625f;
    *(int32_t *)(radar + 0x10) = (int32_t)((int32_t)st.range(0, 200) - 100);
    *(int32_t *)(radar + 0x14) = (int32_t)((int32_t)st.range(0, 200) - 100);
    float x = fx + (float)(int32_t)((int32_t)st.range(0, 8000) - 4000) * 0.125f;
    float z = fz + (float)(int32_t)((int32_t)st.range(0, 8000) - 4000) * 0.125f;
    int16_t *out = (int16_t *)st.buf(3, 8);
    st.call<void (__attribute__((thiscall)) *)(uint8_t *, float, float, int16_t *, int16_t *)>(
        radar, x, z, out, out + 1);
    st.ret(out[0]);
    st.ret(out[1]);
}

RE_SELFTEST(0x0048c790, "CRadarDisplay_RadarPixelToScreenPixel", 300)
{
    uint8_t *radar = (uint8_t *)st.buf(0, 0x30);
    st.fill(radar, 0x30);
    int16_t px = (int16_t)((int32_t)st.range(0, 6000) - 3000), py = (int16_t)((int32_t)st.range(0, 6000) - 3000);
    int16_t *out = (int16_t *)st.buf(1, 8);
    st.call<void (__attribute__((thiscall)) *)(uint8_t *, int16_t, int16_t, int16_t *, int16_t *)>(
        radar, px, py, out, out + 1);
    st.ret(out[0]);
    st.ret(out[1]);
}

// desc = [0x005b1a5c] + 0xe6*0x1c; guards are SIGNED WORD compares of each
// arg; row = srcY + py indexes an 8-entry row table, col = srcX + px a
// 0x10-byte scanline (width<=8, height<=3, srcX<=3, srcY<=1, px in [-4,12],
// py in [-3,7] -> every non-guarded access lands inside its buffer).
RE_SELFTEST(0x0048c7c0, "CRadarDisplay_IsPixelInsideCircularMask", 300)
{
    uint8_t *tab = (uint8_t *)st.buf(0, 0x1950);
    st.fill(tab, 0x1950);
    uint8_t *desc = tab + 0xe6 * 0x1c;
    *(int16_t *)(desc + 0x04) = (int16_t)st.range(0, 3);         // srcX
    *(int16_t *)(desc + 0x06) = (int16_t)st.range(0, 1);         // srcY
    *(int16_t *)(desc + 0x08) = (int16_t)st.range(0, 8);         // width
    *(int16_t *)(desc + 0x0a) = (int16_t)st.range(0, 3);         // height
    uint8_t **rowTab = (uint8_t **)st.buf(1, 0x20);
    uint8_t *rows = (uint8_t *)st.buf(2, 0x100);
    st.fill(rows, 0x100);
    for (int r = 0; r < 8; ++r) rowTab[r] = rows + r * 0x20;   // 0x10 used + 0x10 spare
    uint8_t *sheet = (uint8_t *)st.buf(3, 0x18);
    *(void **)(sheet + 0x14) = rowTab;
    *(void **)(desc + 0x10) = sheet;
    g_pUiLayoutData_5b1a5c = tab;
    uint8_t *radar = (uint8_t *)st.buf(4, 0x30);
    *(int32_t *)(radar + 0x0c) = 0xe6;
    int16_t px = (int16_t)((int32_t)st.range(0, 16) - 4), py = (int16_t)((int32_t)st.range(0, 10) - 3);
    // pointer/field rets: the run that caught the missing [sheet+0x14] load
    // (rebuilt faulted on a garbage row pointer while the original read a
    // real scanline byte); keeping them pins the chain for regressions.
    st.ret((uintptr_t)tab);
    st.ret((uintptr_t)desc);
    st.ret((uintptr_t)sheet);
    st.ret((uintptr_t)rowTab);
    st.ret((uintptr_t)rows);
    st.ret((uintptr_t)radar);
    st.ret((int32_t)px);
    st.ret((int32_t)py);
    st.ret((int32_t)*(const int16_t *)(desc + 0x04));   // srcX
    st.ret((int32_t)*(const int16_t *)(desc + 0x06));   // srcY
    st.ret((int32_t)*(const int16_t *)(desc + 0x08));   // width
    st.ret((int32_t)*(const int16_t *)(desc + 0x0a));   // height
    st.ret(*(const void *const *)(desc + 0x10));        // sheet ptr
    st.ret(st.call<signed char (__attribute__((thiscall)) *)(uint8_t *, int16_t, int16_t)>(
        radar, px, py));
}

RE_SELFTEST(0x0048c9e0, "Viewport_SetRenderTargetSurface", 100)
{
    void *surf = st.range(0, 2) == 0 ? (void *)0
                 : (st.range(0, 1) ? (void *)st.buf(0, 4)
                                   : (void *)(uintptr_t)st.rand());
    st.call<void (__attribute__((thiscall)) *)(void *)>(surf);
    st.ret(g_pD3DViewport_5b719c);
    st.ret(g_pRenderCameraParam_5b7150);
}

// RE_SELFTEST_SKIP(0x0048c9f0): Viewport_ClearUnitPreviewZBuffer - NOT
// self-tested. Body read IN FULL vs decomp/strat_all.asm 0048c9f0..0048ca34
// THIS session (world.cpp def carries the evidence). Every attempt to mock
// the virtual Clear failed on the ORIGINAL side only: run 1 (vtable in an
// st buffer) ran CALL [ECX+0x30] into garbage (c0000005 at ffffff71), run 2
// (static vtable object in this TU's .bss, obj[0]=vt set in the body before
// the call) faulted at 00000030 - as if [obj] read 0 - while the rebuilt
// side called the stub fine both times. The NULL object arm faults
// IDENTICALLY on both sides (their first vtable deref) but all-faulting
// tests are reported BAD by the harness ("inputs never reach the end").
// A/B in game: the af70 render path (world.cpp call sites 0047b04e/0047b103)
// exercises it behind the existing hooks.

// RE_SELFTEST_SKIP(0x0048ca40): Viewport_UpdateMain3D (I89 chunk 6, session 461)
// - NOT self-tested, asm-checked only. Body read IN FULL vs decomp/strat_all.asm
// 182095..182391 (world.cpp def carries the evidence). Every path ends with the
// virtual CALL [IDirect3DViewport2-vtable+0x44] on g_pD3DRenderer_5fd494
// (0048ceb7) - a junk pointer in the st buffer faults the original side exactly
// like 0x0048c9f0's Clear above (the chunk-5 mock trials); the x87/DIV math that
// comes before it cannot be reached without the vtable. The call sites
// (CHudManager_CheckResolutionOrModeChange 00477d6a/00477dd7, menu.cpp:468,
// explore.cpp:4744) and the removed resolution.cpp RE_WRAP are A/B in game.

// RE_SELFTEST_SKIP(0x0048cef0): Viewport_CreateUnitPreviewViewport (I89 chunk 6)
// - NOT self-tested, asm-checked only: both success arms end in COM vtable
// calls (CreateViewport [0x005fd484]+0x18, AddViewport [0x005fd48c]+0x24) whose
// callees are not mocked by this harness (chunk-5 vtable-mock lesson); error
// arms run App_Shutdown (0x00425b00) which tears the process down.
// RE_SELFTEST_SKIP(0x0048cf80): Viewport_ConfigureUnitPreviewViewport (I89
// chunk 6) - NOT self-tested, asm-checked only: every path calls through
// g_PreviewRenderer_5fd498's vtable+0x14 (junk pointer in the st buffer). The
// pure layout math it leaves behind (X/Y/W/H + Scale/Max floats) is verified
// in game by the screens.cpp CASE 7 arm (RE_NOTES:5104) and the create path.

// RE_SELFTEST_SKIP(0x0048d220): Jumpgate_BuildBothFootprintContours (I89 chunk
// 6) - NOT self-tested. NO caller exists in strat.exe (decomp/strat_all.asm +
// xrefs.tsv: zero CALL sites), so no A/B in game either; the hook is dead-code
// fidelity for the M077 list. Its heap pair (0x005230f0/0x00523220) is also
// harness-hostile (same reason as the frees at :46 above). asm-checked body
// only; callee 0x0048d2b0 (Jumpgate_BuildBasePillarQuad2D, RET 0x14) is now
// HOOKED (I89 chunk 7): the rebuilt caller binds to the C definition directly.

// RE_SELFTEST_SKIP(0x0048d2b0): Jumpgate_BuildBasePillarQuad2D (I89 chunk 7) -
// NOT self-tested, asm-checked only: it mallocs 0x30 through the CRT heap pair
// (0x005230f0) and hands the buffer back via outVertsSlot; the st harness
// compares return values, not heap CONTENTS, so the two sides would each see a
// different (both valid) pointer -> BAD by construction. Its only callers are
// inside 0x0048d220, itself dead code (zero CALL sites in strat.exe).

// RE_SELFTEST_SKIP(0x0048d540): Jumpgate_BuildTeleportTriggerZoneQuad2D (I89
// chunk 8) - NOT self-tested (P077a_prep STEP 1 "NOT TESTABLE" accepted after
// the asm check): same shape as 0x0048d2b0 - mallocs 0x30 via the CRT heap pair
// 0x005230f0 and returns the buffer through outVerts (0048d54d-56), so the
// harness comparing return values would be BAD by construction. Its caller
// 0x004a09a6 (in 0x004a0840) is LIVE, so in-game A/B after this hook installs
// is the real check; x87 fidelity (unrounded *3.5 products, float-rounded
// *31.25 products, float-rounded sqrt divisors) was decoded from
// decomp/strat_all.asm 0048d540..0048d72f with the scratch/tmp.py symbolic
// emulator this session.

// RE_SELFTEST_SKIP(0x00482cc0): CUiFortressNode_EvaluatePointRadarVisibility
// (M143d #41 re-read, this session) - NOT self-tested: the node-type 2/4 arms
// all walk live camera state (0x005bde80 -> targetFortress posX/posZ/flags2e0),
// the radar focus table 0x005b6ed0, the terrain-occlusion callee 0x0048af40
// (heightfield globals) and, past the changed compares, the alert-flash chain
// 0x00482290 + SoundAccumChannel 0x005221c0 + the HUD global 0x005b6dfc and the
// component insert 0x00483170 (heap nodes -> BAD by construction, same class as
// 0x0048d2b0 above). The #41 change (wide FILD/FMUL thresholds at 00482dca/
// 00482e12 and 00482ffc/00483049, all four re-read THIS session) is a
// precision-only change on the two >= / > gates before that chain; in-game
// A/B (radar visibility of a fortress node at the range/horizon edges) is the
// real check.

// RE_SELFTEST_SKIP(0x00476b10): CSpriteSheet_LoadFromLbmFile (M143d #57 re-read,
// this session) - NOT self-tested: it opens a real .lbm through 0x00537cd0, and
// the non-paletted arm builds a DirectDraw surface through 0x005fe224's vtable
// (+0x18 CreateSurface / +0x64 Lock / +0x80 Unlock / +0x74 SetColorKey) - none
// of that exists in the headless harness (RE_NOTES:2336 A954p recorded the
// surface-restore deviation). The #57 change is one integer line (00476e16-1f
// CDQ/SUB/SAR = C truncating pitch/2, verified in asm THIS session); in-game
// sprite/HUD sheet loads are the real check.

// RE_SELFTEST_SKIP(0x00483440): CUiFortressNode_InsertRepairSlotNodeSorted (M143p
// re-read, this session) - NOT self-tested: the walk calls the child vtable slots
// +0x5c/+0x60/+0x64/+0x68 over a live UI-node tree and every insert arm ends in
// Mem_Alloc(0xfc/0x104) + ctor 0x00484a70 building heap nodes - compared buffers
// full of fresh pointers = BAD by construction (same class as 0x00482cc0/
// 0x0048d2b0 above; sibling 0x00483170 has no test either). The M143p change is
// one compare polarity (0048356b FCOMP / 00483574 TEST AH,0x40 re-read THIS
// session: the GetDisplayName strcmp block also runs when fSize0c is unordered);
// the C0 gate at 0048354f was verified already-mirrored.
// RE_SELFTEST_SKIP(0x00486550): CUiHudButtonNode_UpdateState (M143p re-read, this
// session) - NOT self-tested: case 0x12 derefs the live camera targetFortress and
// g_apSpecialPlacedObjs_5b6f28 unguarded, calls 0x0047e960/0x0048aec0/0x005221c0
// and the tail child-walk deletes nodes through vtable slot +0x00; every other
// case reads g_pCameraController_5bde80 (0x004874e0's skip note above, live HUD
// singletons). The M143p changes are two x87 gates in case 0x12 re-read THIS
// session: FILD-of-nWhole precision vs [0x005b70c8] at 00486978-8d and the
// proceed-on-C0 5.0f gate at 004869c7-17d2 (0x0053c600 = 5.0f verified via
// Ghidra read_memory); tooltip/flag cases are untouched.

// ---- I90 chunk 1 (M078_reply): jumpgate arch + local-Z rotation ----

RE_SELFTEST(0x0048dad0, "Matrix4x4_RotateLocalZDeg", 300)
{
    // __stdcall(CMatrix4x4*, float) RET 8 - writes 8 floats of the buffer IN PLACE
    // (columns 0/1), returns nothing; the harness compares buf 0 after both sides.
    // Random bit patterns are safe: the body is linear (FSIN/FCOS of the deg term,
    // 80-bit products/sums, one FSTP round each); NaN/Inf propagate identically on
    // both sides, and the rebuilt side uses the same x87 FSIN/FCOS (x87.h).
    CMatrix4x4 *m = (CMatrix4x4 *)st.buf(0, sizeof(CMatrix4x4));
    st.fill(m, sizeof *m);
    float deg = (float)(int32_t)st.rand() / 1000.0f;   // +-2.1e6 deg, always finite
    st.call<void (__attribute__((stdcall)) *)(CMatrix4x4 *, float)>(m, deg);
}

// RE_SELFTEST_SKIP(0x0048d740): Jumpgate_Build4ArchPillarOBBs (I90 chunk 1) -
// NOT self-testable: mallocs 0x100 + 0x30 + 0x30 through the CRT heap pair
// (0x005230f0) and hands the buffers back through the three out slots (stored
// BEFORE the NULL tests, 0048d782-ae), so comparing the int return (4 vs 0) and
// the slot POINTERS would be BAD by construction (each side mallocs its own).
// Its sole caller 0x004a09c5 (in 0x004a0840) is LIVE (same live jumpgate setup
// as the 0x0048d540 skip above), so the in-game A/B is the real check. Body read
// IN FULL vs decomp/strat_all.asm 0048d740..0048dac0 this session (sign table
// for m[3][0..1] per i confirmed; the reply's free-then-NULL fail arm refuted -
// the asm frees the slot values only, 0048da93-ab4).

RE_SELFTEST(0x0048e410, "Segment2D_DoSegmentsIntersectXZ", 400)
{
    // __fastcall ECX/EDX + 2 stack ptr args RET 8. Reads ONLY +0x00/+0x08 of the
    // four vectors (y never touched), writes nothing; return compared via st.ret,
    // buffers compared too. Random float bit patterns are fine: the whole chain
    // stays 80-bit on both sides (the rebuilt side uses x87 FMUL/FSUB via long
    // double, no float rounding of f1..f4), and x87 FCOM-unordered semantics
    // (NaN -> class -1 via C0) are mirrored with f != f in Seg2D_SignClass.
    Vec3f *a = (Vec3f *)st.buf(0, sizeof(Vec3f));
    Vec3f *b = (Vec3f *)st.buf(1, sizeof(Vec3f));
    Vec3f *c = (Vec3f *)st.buf(2, sizeof(Vec3f));
    Vec3f *d = (Vec3f *)st.buf(3, sizeof(Vec3f));
    st.fill(a, sizeof *a); st.fill(b, sizeof *b);
    st.fill(c, sizeof *c); st.fill(d, sizeof *d);
    st.ret(st.call<int32_t (__attribute__((fastcall)) *)(const Vec3f *, const Vec3f *,
            const Vec3f *, const Vec3f *)>(a, b, c, d));
}

RE_SELFTEST(0x0048e580, "Segment2D_ComputeIntersectionPointXZ", 400)
{
    // __fastcall ECX/EDX + 3 stack ptr args RET 0xc. Inputs read x/z only, out
    // buffer (buf 4) written: x/z one float round each, y = 0 exact. THIS TEST
    // CAUGHT a mirror bug case 1 (2026-11-07): dx2/dz2 and t cross memory as
    // FLOAT (FSTP [ESP+4]/[ESP+8] 0048e5a6/ba, FST 0048e5e6) and every later
    // FMUL uses the rounded copies, while dx1/dz1/out.x's t stay unrounded
    // registers; with catastrophic cancellation (t near 1, vectors near 1e26)
    // the difference is visible. Mirror now rounds those three explicitly
    // ((float) inside the long double expressions + the tf float local).
    Vec3f *a = (Vec3f *)st.buf(0, sizeof(Vec3f));
    Vec3f *b = (Vec3f *)st.buf(1, sizeof(Vec3f));
    Vec3f *c = (Vec3f *)st.buf(2, sizeof(Vec3f));
    Vec3f *d = (Vec3f *)st.buf(3, sizeof(Vec3f));
    Vec3f *o = (Vec3f *)st.buf(4, sizeof(Vec3f));
    st.fill(a, sizeof *a); st.fill(b, sizeof *b);
    st.fill(c, sizeof *c); st.fill(d, sizeof *d);
    st.fill(o, sizeof *o);
    st.call<void (__attribute__((fastcall)) *)(const Vec3f *, const Vec3f *,
            const Vec3f *, const Vec3f *, Vec3f *)>(a, b, c, d, o);
}

// RE_SELFTEST_SKIP(0x0048e610): CCollisionObject_RaycastHeightfieldAndNormal
// (I90 chunk 2) - NOT self-tested, asm-checked IN FULL only (0048e610..0048e9df
// this session). It dispatches through TWO virtual slots of the heightfield
// object (+0x18 raycast 0x00495840 for the base grid, +0x10 GetHeight
// 0x00495440); driving the slot-6 ray walk safely for every random
// origin/direction pair cannot be guaranteed without reading that walker's
// memory access pattern (the harness kills the whole run on one access
// violation). Body mirrors the asm exactly: x87_c0 NaN routing on the three
// FCOMP arms (the reply's plain < / > let NaN reach the normal math - wrong),
// the 80-bit minus-(-0.5-at-0x0053cc98)-then-ONE-double-round ceil chain, six
// HF_ClampIdx pairs, the double zMidWorld computations (bz = +0.0) and the
// UNROUNDED len2/len x87_fsqrt with FCOMP [0x0053cc94]. Its callers
// 0x0048e3cf/0x00493fd1 are in UNDEFINED ranges (contour/segment code), so no
// rebuilt caller exercises it yet either; in-game A/B after the contour family
// lands is the real check.

RE_SELFTEST(0x0048ea50, "Vector3_Distance", 400)
{
    // __fastcall ECX/EDX, plain RET, UNROUNDED 80-bit sqrt in ST0 -> compare via
    // st.ret_ld. Random bit patterns incl inf/huge: the dx^2/dy^2 terms mix the
    // exact register with its FLOAT-rounded copy (FST scratch + FMUL mem), dz^2
    // is reg*reg, both mirrored exactly (dx * (ld)(float)dx etc.).
    Vec3f *a = (Vec3f *)st.buf(0, sizeof(Vec3f));
    Vec3f *b = (Vec3f *)st.buf(1, sizeof(Vec3f));
    st.fill(a, sizeof *a); st.fill(b, sizeof *b);
    st.ret_ld(st.call<ld (__attribute__((fastcall)) *)(const Vec3f *, const Vec3f *)>(a, b));
}

// RE_SELFTEST_SKIP(0x0048dd80): CJumpgateObject_Ctor (I90 chunk 1) - a real
// RE_SELFTEST was WRITTEN and TRIED this session and made the selftest process
// HANG, exactly as documented for rand in st_fastmath.cpp:69-76: the ctor calls
// Crt_Rand 0x005283a0 unconditionally (m_timer = rand % 3000 BEFORE the net-arm
// branch, so no input avoids it), and 0x005283a0 starts with a CALL to the CRT
// per-thread-data locator 0x0052bdf0 which cannot complete when the entry point
// is patched to re_selftest_main(). The test body was removed after the hang
// (task killed); the body itself is asm-checked IN FULL (0048dd80..0048df63)
// and its caller 0x004a0a3d (in 0x004a0840) is LIVE, so the in-game A/B is the
// real check. Reply bug corrected during the read: the node-insert pool/hash
// `this` pointers are sessionGlobal(0x00574644)+0x38/+0x44, NOT *(0x00574644)
// +0x38 as the reply had them (0048df05/0f reload the GLOBAL into EDI, only the
// NULL test at df07 dereferences it).

RE_SELFTEST(0x0048ea90, "Projectile_ReflectVelocityOffNormal", 400)
{
    // I90 chunk 3. __stdcall(void *proj, const Vec3f *hitPos, const Vec3f *normal),
    // RET 0xc. Everything the function produces lives in the projectile record
    // (velocity +0x154, copied hit +0x160, moved prev +0x16c), and every st.buf()
    // slot is compared byte for byte, so the body only has to fill the inputs; the
    // two arg buffers are read-only. Random bit patterns cover the FCOMP arm
    // (speed = 0.0 / -0.0 / NaN -> the copy-and-return path) and the NaN/inf
    // propagation through both x87 sqrt chains (both roots are used ROUNDED to
    // float, and the mixed reg-vs-slot squarings are mirrored exactly).
    char *proj = (char *)st.buf(0, 0x180);
    Vec3f *hit = (Vec3f *)st.buf(1, sizeof(Vec3f));
    Vec3f *nrm = (Vec3f *)st.buf(2, sizeof(Vec3f));
    st.fill(proj + 0x154, 0x24);            // the three float triples the body touches
    st.fill(hit, sizeof *hit);
    st.fill(nrm, sizeof *nrm);
    st.call<void (__attribute__((stdcall)) *)(void *, const Vec3f *, const Vec3f *)>(
        proj, hit, nrm);
}

RE_SELFTEST(0x0048ed20, "CJumpgateObject_AddPillarOBB", 200)
{
    // I90 chunk 3. thiscall(ECX=this) + mat/minBounds/maxBounds, RET 0xc. Every
    // result lands inside the object buffer (slot 0), which the harness compares
    // byte for byte. The four helpers the body calls: 0x0048f060 matrix invert is
    // REBUILT since I90 chunk 4, so the original side runs the 1998 code and the
    // rebuilt side my C mirror of it (a second, indirect differential for
    // Mat4x4_Invert through random pillar matrices); 0x0048fb40 transform point,
    // 0x0048fbe0 normalize-in-place and 0x0048fbc0 negate XZ are REBUILT since
    // I90 chunk 6 (same canonical names, bound at these call sites), so this
    // test is also an end-to-end differential for all three through the pillar
    // matrices - an ABI slip in any of them corrupts the stack and shows up
    // here as a mismatch/fault.
    // Random bit patterns cover the >=4 guard arm and all four pillar slots, plus
    // singular/NaN matrices flowing into the unrounded sqrt + float-rounded
    // divides of the inline face-normal normalize (0048ef46-efaa).
    CJumpgateObject *o = (CJumpgateObject *)st.buf(0, sizeof(CJumpgateObject));
    CMatrix4x4 *m = (CMatrix4x4 *)st.buf(1, sizeof(CMatrix4x4));
    Vec3f *mn = (Vec3f *)st.buf(2, sizeof(Vec3f));
    Vec3f *mx = (Vec3f *)st.buf(3, sizeof(Vec3f));
    st.fill(o, sizeof *o);
    st.fill(m, sizeof *m);
    st.fill(mn, sizeof *mn);
    st.fill(mx, sizeof *mx);
    o->m_numPillars = (int)st.range(0, 4);
    st.call<void (__attribute__((thiscall)) *)(
        CJumpgateObject *, const CMatrix4x4 *, const Vec3f *, const Vec3f *)>(o, m, mn, mx);
}

RE_SELFTEST(0x0048f060, "Mat4x4_Invert", 400)
{
    // I90 chunk 4. __attribute__((fastcall))(ECX = in matrix, EDX = out matrix),
    // 0 stack args, plain RET. The int return and BOTH buffers are compared: the
    // guard arm (det = +/-0 or NaN, compared UNROUNDED at 0048f272) writes
    // nothing, so the zeroed out buffer distinguishes it from the inverse arm.
    // Random bit patterns incl NaN/inf cover det overflow ((float)det -> inf ->
    // 1/inf = 0 outputs) and the 80-bit-vs-float rounding of the det slot used
    // by the FDIV (the reply lost that by rounding invDet to float). The
    // adjoint 0x0048f380 is REBUILT since I90 chunk 5 (below), so the rebuilt
    // side runs my C mirror of that too: an end-to-end differential through
    // random matrices for both matrix helpers at once.
    CMatrix4x4 *in = (CMatrix4x4 *)st.buf(0, sizeof(CMatrix4x4));
    CMatrix4x4 *out = (CMatrix4x4 *)st.buf(1, sizeof(CMatrix4x4));
    st.fill(in, sizeof *in);
    st.ret(st.call<int (__attribute__((fastcall)) *)(const CMatrix4x4 *, CMatrix4x4 *)>(in, out));
}

RE_SELFTEST(0x0048f380, "Mat4x4_ComputeAdjoint", 400)
{
    // I90 chunk 5. __attribute__((fastcall))(ECX = in matrix, EDX = out matrix),
    // 0 stack args, plain RET (ADD ESP,0x14 at 0048fb3b, c3 at 0048fb3e). The
    // body is a leaf with NO branch and NO return value, so the check is the
    // whole 0x40 out buffer (st.buf(1) starts zeroed and is compared byte for
    // byte). Random bit patterns incl NaN/inf cover the fidelity points: the
    // chain lives in the 80-bit registers and rounds ONCE per output at its
    // FSTP, so an overflow to inf only appears at that store; the 8 FCHS
    // negations apply to the unrounded value; the many [ESP+..] slot copies only
    // re-stage input floats, so hoisting the 18 shared 2x2 minors into long
    // double locals must be bit-identical to the original's recomputation.
    CMatrix4x4 *in = (CMatrix4x4 *)st.buf(0, sizeof(CMatrix4x4));
    CMatrix4x4 *out = (CMatrix4x4 *)st.buf(1, sizeof(CMatrix4x4));
    st.fill(in, sizeof *in);
    st.call<void (__attribute__((fastcall)) *)(const CMatrix4x4 *, CMatrix4x4 *)>(in, out);
}

RE_SELFTEST(0x0048fb40, "Mat4x4_TransformPoint", 400)
{
    // I90 chunk 6. __attribute__((stdcall))(inPt, mat, outPt), RET 0xc (c20c00
    // at 0048fbb3). inPt and mat are read-only random bit patterns (st.fill
    // covers NaN/inf), outPt starts zeroed and its 12 bytes are compared byte
    // for byte. The chain lives entirely in the 80-bit registers with exactly
    // ONE float round per output at its FSTP, and the FIRST FADDP pairs the y
    // and z products - sum order ((m[4+i]*y + m[8+i]*z) + m[i]*x) + m[12+i]) -
    // so an overflow to inf only appears at the store; the long double mirror
    // expression must reproduce that rounding sequence exactly.
    Vec3f *in = (Vec3f *)st.buf(0, sizeof(Vec3f));
    CMatrix4x4 *m = (CMatrix4x4 *)st.buf(1, sizeof(CMatrix4x4));
    Vec3f *out = (Vec3f *)st.buf(2, sizeof(Vec3f));
    st.fill(in, sizeof *in);
    st.fill(m, sizeof *m);
    st.call<void (__attribute__((stdcall)) *)(const Vec3f *, const CMatrix4x4 *, Vec3f *)>(in, m, out);
}

RE_SELFTEST(0x0048fbc0, "Vector3_NegateXZ", 400)
{
    // I90 chunk 6. __attribute__((stdcall))(src=[ESP+4], dst=[ESP+8]), RET 0x8.
    // src random bit patterns (st.fill covers sNaN/qNaN/inf and +/-0), dst is
    // the zeroed 12-byte buffer compared in FULL - +0x4 (y) must stay zero, the
    // original never touches it ("negate XZ" really is X and Z only). The two
    // FLD/FCHS/FSTP pairs quiet an sNaN on the load; the C unary minus mirror
    // goes through x87 the same way, so the stored bytes must match.
    Vec3f *src = (Vec3f *)st.buf(0, sizeof(Vec3f));
    Vec3f *dst = (Vec3f *)st.buf(1, sizeof(Vec3f));
    st.fill(src, sizeof *src);
    st.call<void (__attribute__((stdcall)) *)(const Vec3f *, Vec3f *)>(src, dst);
}

RE_SELFTEST(0x0048fbe0, "Vector3_NormalizeInPlace", 400)
{
    // I90 chunk 6. __attribute__((stdcall))(Vec3f *v), RET 4 (c20400 at
    // 0048fc42; the head PUSH ECX is scratch, ECX on entry is DEAD). The
    // single buffer is in/out and compared byte for byte. Random bit patterns
    // cover the fidelity points: s = (y^2+z^2)+x^2 stays 80-bit, FSQRT keeps
    // len UNROUNDED but it is rounded to float ONCE at 0048fc1f and all three
    // FDIVs use that rounded lenf, then one more float round per quotient at
    // its FSTP; there is NO length guard, so len = 0/NaN divides straight
    // through to inf/NaN which must land byte-identically.
    Vec3f *v = (Vec3f *)st.buf(0, sizeof(Vec3f));
    st.fill(v, sizeof *v);
    st.call<void (__attribute__((stdcall)) *)(Vec3f *)>(v);
}

RE_SELFTEST(0x00490180, "CCollisionObject_ClipContourEdgesToAABB", 400)
{
    // I90 chunk 6. thiscall(ECX=thisObj, contour, minX, minZ, maxX, maxZ
    // four float args), RET 0x14 (c21400 at 00490241). The int return
    // (= m_numActiveEdges) and ALL buffers are compared. 4 vertices with
    // arrays sized 4 -> at most 4 edge writes, no overrun. Vertices and the
    // FOUR ARGS are random bit patterns (the args are taken from the
    // random-filled contour AABB fields - 0x00490180 never reads those):
    // covers every FCOM arm (>= with NaN false, strict > with NaN/EQ false),
    // the NEG/SBB/AND next==numVertices wrap and table hits/misses in the
    // original's 0x00558908 outcode table (indexed c1 + 9*c2, codes 0..8).
    CCollisionObject *o = (CCollisionObject *)st.buf(0, sizeof(CCollisionObject));
    CContourPolygon *c = (CContourPolygon *)st.buf(1, sizeof(CContourPolygon));
    Vec3f *vtx = (Vec3f *)st.buf(2, 4 * sizeof(Vec3f));
    int32_t *codes = (int32_t *)st.buf(3, 4 * sizeof(int32_t));
    int32_t *edges = (int32_t *)st.buf(4, 4 * sizeof(int32_t));
    st.fill(c, sizeof *c);
    st.fill(vtx, 4 * sizeof(Vec3f));
    c->vertices = vtx;
    c->numVertices = 4;
    o->m_pContourOutcodes = codes;
    o->m_pActiveEdges = edges;
    st.ret(st.call<int (__attribute__((thiscall)) *)(
        CCollisionObject *, CContourPolygon *, float, float, float, float)>(
        o, c, c->minX, c->minZ, c->maxX, c->maxZ));
}

RE_SELFTEST(0x0048ff00, "CCollisionObject_TestFortressPolygonAgainstContour", 400)
{
    // I90 chunk 6. thiscall(thisObj, fortress, contour) RET 8; the int
    // return and ALL slots (incl. the 0x4684-byte fortress buffer) are
    // compared. fort+0x4680 = 1 skips 0x0049a390; the fixed fortress
    // rect (-50,50) inside the fixed contour rect (-100,100) forces
    // clipMin = -50 / clipMax = 50 by the original's min/max-style
    // selection (see the shape block at the end: shape 0 keeps the fenced
    // -FLT_MAX shape with all outcodes 0, table[0] = 0 and the early
    // return at 0049012b; shapes 1/2 activate edges and run the two
    // callees 0x0049a500 / 0x00490250 with a pinned hull). Everything else
    // IS differential: the gate
    // bit, the split-square dist arm dx*(float)dx + dz*dz against a RANDOM
    // radiusSq/centerX/centerZ (NaN centers -> unordered -> falls through,
    // exactly the arm the reply got right), the four AABB reject arms +
    // four clip blocks (fort values fixed, contour values... also fixed
    // here to keep the fence; the random fort+0x294/heights cover the
    // height FCOMPP), and the vtable slot +0x14 call: thisObj's vtable
    // points at the ORIGINAL GetHeight 0x00495440 (FLD heights[int1 +
    // width*int2], RET 8; asm read THIS session), which consumes the two
    // PUSHed RAW dwords as int indices - fort +0x1fc/+0x200 hold 4/5 and
    // [ECX+0x38] = 8 give index 44 inside the 256-float random table.
    // The store arm ([fort+0x294] - -2.0f vs the UNROUNDED ST0 height,
    // C0=1 incl. NaN) flips with random fort+0x294 and heights, and the
    // fort buffer comparison catches the +0x198 write.
    CCollisionObject *o = (CCollisionObject *)st.buf(0, sizeof(CCollisionObject));
    char *fort = (char *)st.buf(1, 0x4684);
    CContourPolygon *c = (CContourPolygon *)st.buf(2, sizeof(CContourPolygon));
    Vec3f *vtx = (Vec3f *)st.buf(3, 4 * sizeof(Vec3f));
    int32_t *codes = (int32_t *)st.buf(4, 4 * sizeof(int32_t));
    int32_t *edges = (int32_t *)st.buf(5, 4 * sizeof(int32_t));
    float *heights = (float *)st.buf(6, 0x100 * sizeof(float));
    void **vtbl = (void **)st.buf(7, 0x20);
    st.fill(fort, 0x4684);
    st.fill(c, sizeof *c);
    st.fill(heights, 0x100 * sizeof(float));
    *(uint32_t *)(fort + 0x14) |= 0x02000000u;     // always past the gate (0048ff0d)
    *(int32_t *)(fort + 0x1fc) = 4;                // GetHeight col index (raw bits)
    *(int32_t *)(fort + 0x200) = 5;                // GetHeight row index
    *(int32_t *)(fort + 0x4680) = 1;               // skip 0x0049a390
    *(float *)(fort + 0x3dc0) = -50.0f;            // fortMinX
    *(float *)(fort + 0x3dc4) = -50.0f;            // fortMinZ
    *(float *)(fort + 0x3dc8) = 50.0f;             // fortMaxX
    *(float *)(fort + 0x3dcc) = 50.0f;             // fortMaxZ
    c->vertices = vtx;
    c->numVertices = 4;
    c->minX = -100.0f; c->minZ = -100.0f;
    c->maxX = 100.0f;  c->maxZ = 100.0f;
    for (int i = 0; i < 4; i++) { vtx[i].x = -3.40282347e+38f; vtx[i].z = -3.40282347e+38f; }
    o->m_bIgnoreHeightfieldCheck = 0;              // height arm ON
    o->vtable = (void *)vtbl;                      // vtable = slot +0x14 -> GetHeight
    vtbl[5] = (void *)0x00495440;
    *(int32_t *)(((char *)o) + 0x38) = 8;          // GetHeight "width"
    *(float **)(((char *)o) + 0x40) = heights;     // GetHeight heights ptr (0049544c MOV ECX,[ECX+0x40])
    o->m_pContourOutcodes = codes;
    o->m_pActiveEdges = edges;
    // 135f: shape != 0 runs the ACTIVE-EDGE tail (blocks 0049010d..00490163).
    // Vertex code c = [x>=clipMin]+[x>clipMax] + 3*([z>=clipMin]+[z>clipMax])
    // (loop1 arms at 0049009c..); clip rect here is (-50,-50,50,50) (fort
    // pinned inside contour, max/min selection). shape 1: all vertices
    // x in-rect, z = -1000 below -> code 1 -> table[1 + 9*1 = 10] = 1
    // (0x00558908 bytes, read_memory THIS session) -> 4 active edges ->
    // 0049010d stores, 00490126 falls through, CALL 0x0049a500 (pinned
    // hull: hullVertsCount +0x3d98 = 8, pHullWorldVerts/pHullLocalVerts
    // +0x3da0/+0x3d9c = the square below, all inside the clip rect ->
    // writes clipped edge pairs at +0x3de0 and count != 0 at +0x45b0),
    // CALL 0x00490250 (reads the same hull + edges; its own RE_SELFTEST at
    // st_world.cpp:5278 shows it is heap-free; hit-array writes go to
    // .data and match on both sides). shape 2: z alternates -1000/0 ->
    // codes {1,4} -> table[4 + 9*1 = 13] = 1. shape 0 keeps the fenced
    // -FLT_MAX shape (all codes 0, table[0] = 0, early return at
    // 0049012b). Dist gate: radiusSq +0x0c = 1e30f, centerX/Z +0x20/0x24
    // = 0 -> dx,dz ~ 0 -> the split-square arm always passes.
    int shape = (int)(st.rand() & 3u);
    if (shape) {
        for (int i = 0; i < 4; i++) {
            vtx[i].x = (float)(int)(st.range(0, 97u)) - 48.0f;
            vtx[i].y = 0.0f;
            vtx[i].z = (shape == 2 && (i & 1)) ? 0.0f : -1000.0f;
        }
        *(float *)((char *)c + 0x0c) = 1.0e30f;
        *(int32_t *)((char *)c + 0x20) = 0;
        *(int32_t *)((char *)c + 0x24) = 0;
        *(int32_t *)(fort + 0x3d98) = 8;               // hullVertsCount
        *(float **)(fort + 0x3d9c) = heights;          // pHullLocalVerts (kept valid)
        *(float **)(fort + 0x3da0) = heights;          // pHullWorldVerts
        *(int32_t *)(fort + 0x4680) = 0;               // run CALL 0x0049a390
                                                       // (block 0048ff69): the
                                                       // transform recomputes the
                                                       // hull world pts + AABB from
                                                       // the pinned (in-place, same
                                                       // on both sides) buffers
        static const float sq8[16] = {
            -40.f,-40.f,  40.f,-40.f,  40.f,-40.f,  40.f, 40.f,
            -40.f, 40.f, -40.f, 40.f, -40.f,-40.f, -40.f,-40.f };
        for (int i = 0; i < 16; i++) heights[i] = sq8[i];   // 8 pts, inside (50,50)
    }
    st.ret(st.call<int (__attribute__((thiscall)) *)(
        CCollisionObject *, void *, CContourPolygon *)>(o, fort, c));
}

// RE_SELFTEST_SKIP(0x0048fc50): CJumpgateObject_InitTriggerZoneContour (I90
// chunk 6) - the body is asm-checked IN FULL (0048fc50..0048fc63, 22 bytes:
// MOV EDX,[ESP+8]; LEA EAX,[ECX+0x74]; PUSH EAX; MOV EAX,[ESP+8] (= the
// caller's vertices slot, shifted by that PUSH); PUSH EDX; PUSH EAX;
// CALL 0x004933c0; RET 8) but it cannot be driven here: its ONE callee
// CCollisionObject_ComputeContourBounds 0x004933c0 CALLs CRT_malloc 0x005230f0
// and Mem_Free 0x00523220 (fnctx callee list THIS session), and the self-test
// process has no CRT heap - the same blocker as the dtor skip below. The live
// caller 0x004a0a73 (inside WorldCollision_RegisterJumpgate) is the real
// check; the wrapper
// reproduces the asm's PUSH order exactly (vertices, numVertices, &+0x74).
// (0x0048ec80 ARMED by 140z-V5b session 544 - heap-dtor test next to the
//  0x004930a0/0x00493130 pair below. The old note below is STALE: this process
//  DOES have a working CRT/SmartHeap heap (the 0x004dc570 and 0x00493130 rows
//  free heap blocks today). Old text kept for the record:
//  "the body is asm-checked IN FULL (0048ec80..0048ecaf, 50 bytes) but it cannot
//  be driven here: BOTH arms call Mem_Free 0x00523220 (the trigger-zone vertex
//  pointer and, with flags&1, the object itself), and the self-test process has
//  no CRT heap... The rebuild returns `this` like the original.")
// RE_SELFTEST_SKIP(0x0048ecc0): CJumpgateObject_ResetStateAndTimers (I90 chunk 3)
// - calls Crt_Rand 0x005283a0 UNCONDITIONALLY, which hangs the self-test process
// exactly like the ctor 0x0048dd80 above (documented at st_fastmath.cpp:69-76:
// 0x005283a0 starts with a CALL to the CRT per-thread-data locator 0x0052bdf0,
// which cannot complete with the game's start-up skipped). Its 8 field stores
// (0x4f4/4f8/4fc/500/548/54c/504 + the %3000 via CDQ/IDIV 0xbb8) are asm-checked
// and the live caller 0x004a3e8c (inside Clock_MissionTick 0x004a3d40) is
// the real check.

RE_SELFTEST(0x00490250, "CCollisionObject_IntersectActiveEdgesWithFortress", 400)
{
    // I90 chunk 7. thiscall(thisObj, fortress, contour) RET 8. The int return
    // (hitRecorded) is compared; the st buffers are read-only here. The
    // function's OUTPUTS are the three game-data hit arrays
    // (float2 0x005b7348/0x005b734c, contour ptrs 0x005b7308, cIdx
    // 0x005b72e0) and g_NumHits at 0x005b72d8 - the < 10 guard (signed CMP
    // 00490471) also flips hitRecorded, so the body RESETS g_NumHits to a
    // deterministic 0..9 (the body runs with the same random sequence on
    // both sides, and only the return value can show the difference).
    // Everything the function reads is initialized, so contour/hull
    // coordinates are FULLY random bit patterns: the NaN arms (a NaN on the
    // FIRST cross of a pair behaves like < 0 and enters - the reply's
    // symmetric plain-float test missed it), the +-0 equalities (cross == 0
    // always skips), and inf/inf -> NaN t are all pure functions of the
    // inputs. cIdx/fIdx are masked into their arrays (no faults); 4 contour
    // vertices, 6 hull float2 points, 0..6 fortress active edges.
    CCollisionObject *o = (CCollisionObject *)st.buf(0, sizeof(CCollisionObject));
    char *fort = (char *)st.buf(1, 0x4600);
    CContourPolygon *c = (CContourPolygon *)st.buf(2, sizeof(CContourPolygon));
    Vec3f *vtx = (Vec3f *)st.buf(3, 4 * sizeof(Vec3f));
    int32_t *cEdges = (int32_t *)st.buf(4, 5 * sizeof(int32_t));
    float *hull = (float *)st.buf(5, 12 * sizeof(float));
    st.fill(vtx, 4 * sizeof(Vec3f));
    st.fill(hull, 12 * sizeof(float));
    st.fill(c, sizeof *c);
    st.fill(fort, 0x4600);
    for (int i = 0; i < 5; i++) cEdges[i] = (int32_t)(st.rand() % 4u);
    // HC4 (2026-11-12): the fortress edge indices are an INLINE int array at
    // fort+0x3de0 (`LEA EDX,[EAX+0x3de0]` 004902b1, `MOV EBX,[EDX]` 004902d1,
    // `ADD EDI,4` 004904e3), not a pointer to one. The test stored a pointer
    // there, so fIdx was that pointer value and then random fill, and 280 of 400
    // cases faulted on `FLD [EDI+EDX*8]` (004902fd), the hull read.
    int32_t *fEdges = (int32_t *)(fort + 0x3de0);
    for (int i = 0; i < 6; i++) fEdges[i] = (int32_t)(st.rand() % 6u);
    c->vertices = vtx;
    c->numVertices = 4;
    o->m_pActiveEdges = cEdges;
    o->m_numActiveEdges = (int32_t)(st.rand() % 5u);   // 5 max -> cEdges sized 5
    *(int *)(fort + 0x3d98) = 6;                       // hull float2 point count
    *(float **)(fort + 0x3da0) = hull;
    *(int *)(fort + 0x45b0) = (int)(st.rand() % 7u);   // 0 -> inner loop skipped
    // g_NumHits 0..9 keeps the guard arm LIVE: a recorded hit also sets
    // hitRecorded (004904a0) so the return value distinguishes the arms.
    g_nTerrainIntersectionCount = (int32_t)(st.rand() % 10u);  // g_NumHits
    st.ret(st.call<int (__attribute__((thiscall)) *)(
        CCollisionObject *, void *, CContourPolygon *)>(o, fort, c));
}

RE_SELFTEST(0x004908d0, "COrientedBoundingBox_RaycastSegment", 400)
{
    // I90 chunk 7. thiscall(self, startPt [E+4], endPt [E+8], outHitPt
    // [E+0xc], outNormal [E+0x10]) RET 0x10; the int return, the out buffer
    // and the (read-only) obb buffer are compared. The helpers
    // 0x00491250/0x004912a0 and (original side) 0x0048fb40 run as ORIGINAL
    // on both sides of every case. The original's six t slots
    // (E0-0x18..E0-4) are NEVER initialized and the fallback reads all of
    // them; an arm whose slab guard fired (dir axis +-0 or NaN) leaves its
    // slots unwritten, and stack leftovers cannot match the rebuilt C
    // frame - so this is a CRAFTED scenario: inv float slots 0/5/10 = 1.0f
    // and the rest 0 (localEnd.x = end.x, .y = end.y, .z = end.z exactly,
    // identity in the asm's coefficient layout), minBounds = -1,
    // maxBounds = +1, worldAabb = +-4 (reject arms pass), and end =
    // start + dir[i] with PER-AXIS dyadic dir = (0.25, 0.5, 0.125)
    // (M144-46: distinct components pin the caller's natural dirX/dirY/dirZ
    // push order to both helpers; the old equal-dir fixture was blind to a
    // y/z swap). dir is never 0/NaN, so ALL SIX t slots are
    // written in every case. Per-case flag: mode A start in [0,0.25)
    // -> every slab t is <=-4 or >=3, all six arms fail, the fallback
    // (00490ca8) runs with valid slots including its NaN-hijack arms; mode
    // B start in [0.6,1.0) -> face0 slab t = (1-sx)/0.25 in (0,1] and
    // face2 t = (1-sy)/0.5 also pass, so IsPointAtTInsideBox runs - P.y =
    // sy + t*dirY > 1 fails it for some cases (fallback) and succeeds for
    // others (TransformPoint of the helper-written P + the raw-dword
    // faceNormals[0] copy, which preserves sNaN). outHit/outNormal
    // NULLness is random per case (the both-NULL -> return 1 arm, the
    // single-NULL arms). m[] and faceNormals[] stay FULLY random bits, so
    // the TransformPoint chain is a real differential against our rebuilt
    // Mat4x4_TransformPoint and the faceNormals copy against the dword
    // copies at 00490d34-54.
    // v2: ALL point/bound values are dyadic multiples of 1/16 (exactly
    // representable in every x87 step - dir, every slab t, every P term),
    // so the differential compares LOGIC (face arms, the fallback's
    // max-negative-t pick with its NaN/EQ arms, NULL arms, the inside-test
    // P writes) with zero rounding freedom. m is random bits in half the
    // cases (the TransformPoint chain on the exact P), identity in the
    // other half (outHit == P exactly).
    COrientedBoundingBox *ob = (COrientedBoundingBox *)st.buf(0, sizeof(COrientedBoundingBox));
    float *pts = (float *)st.buf(1, 0x30);              // start +0x00, end +0x20
    float *outs = (float *)st.buf(2, 0x40);             // outHit +0x00, outNormal +0x20
    st.fill(ob, sizeof *ob);
    ob->minX = ob->minY = ob->minZ = -1.0f;             // +0x00
    ob->maxX = ob->maxY = ob->maxZ = 1.0f;              // +0x0c
    ob->worldAabbMin.x = ob->worldAabbMin.y = ob->worldAabbMin.z = -4.0f;
    ob->worldAabbMax.x = ob->worldAabbMax.y = ob->worldAabbMax.z = 4.0f;
    float *iv = &ob->inv[0][0];                         // +0x70
    for (int i = 0; i < 15; i++) iv[i] = (i == 0 || i == 5 || i == 10) ? 1.0f : 0.0f;
    if ((st.rand() & 4u) == 0) {                        // half: m = identity -> outHit == P
        float *mm = &ob->m[0][0];
        for (int i = 0; i < 16; i++) mm[i] = (i % 5 == 0) ? 1.0f : 0.0f;
    }
    int mode = (int)(st.rand() & 1u);
    static const float k_dir[3] = { 0.25f, 0.5f, 0.125f };  // M144-46: distinct axes
    for (int i = 0; i < 3; i++) {
        // mode A: 0..3/16 (all six slabs t out of [0,1] -> fallback runs,
        //   every t slot written); mode B: 8/16..15/16 (face0 slab passes
        //   for start >= 0.75 -> inside test runs, P.y = sy + 2*(1-sx)
        //   decides pass/fail -> TransformPoint OR fallback mix per axis).
        float base = (float)(int)(mode ? 8 + (st.rand() % 8u) : (st.rand() % 4u)) * (1.0f / 16.0f);
        pts[i] = base;
        pts[8 + i] = base + k_dir[i];
    }
    Vec3f *hit = (st.rand() & 2u) ? (Vec3f *)outs : NULL;
    Vec3f *nrm = (st.rand() & 4u) ? (Vec3f *)(outs + 8) : NULL;
    st.ret(st.call<int (__attribute__((thiscall)) *)(
        COrientedBoundingBox *, const Vec3f *, const Vec3f *, Vec3f *, Vec3f *)>(
        ob, (const Vec3f *)pts, (const Vec3f *)(pts + 8), hit, nrm));
}

RE_SELFTEST(0x00490d80, "COrientedBoundingBox_ClipSegmentToLocalBox", 400)
{
    // I90 chunk 8 (last of I90). thiscall(self, startPt [E+4], endPt [E+8],
    // param3 [E+0xc] NEVER READ -> pass NULL, outHitPt [E+0x10],
    // outFaceIndex [E+0x14]) RET 0x14, void return: everything compared is
    // the outHit xyz + outFaceIndex buffer, the face 4/5 inside-test writes
    // into outHitPt, and the obb buffer (must stay byte-identical - only
    // its six box fields at +0x00..+0x17 are read). The helper
    // 0x004912a0 Obb_IsPointAtTInsideBox runs as ORIGINAL on BOTH sides
    // (selftest installs no hooks). CRAFTED scenario like the 08d0 test:
    // the original's six t slots are NEVER initialized and the fallback
    // reads all of them, so every guard must PASS: dir > 0 on all three
    // axes (dx,dy,dz > 0 strictly) => all six slots written in every case,
    // no stack-leftover reads on either side. All point coords are dyadic
    // multiples of 1/16 and dir 1/4, so every slab t, every P term and the
    // fallback P are EXACT in x87 - the differential compares pure logic:
    // the six face arms (maxX,minX,maxY,minY then the two helper arms),
    // the face-0 Z arm (P.z = t*dz_f + sz at 00490e60; it was once read as
    // t*dx_f, which the old dz == dx inputs could not tell apart), the strict
    // inside compares (fail <min-or-NaN, fail only >max), the fallback
    // maxT loop with its slot-index outFaceIndex numbering, and the mode-3
    // NaN arms (NaN in one box field -> NaN t slot -> the loop's NaN
    // hijack arms, deterministic because all slots are written).
    // Mode A base 0..3/16: all slab t out of [0,1] or negative -> the
    //   fallback runs over real negative/positive t. Mode B 8..15/16:
    //   face0/2/4 t in range -> the inline arms + the helper arms mix.
    // Mode C: per-axis random 0..15/16. Mode D: mode B + one box field
    //   (random of the six) = float NaN (0x7fc00000).
    // Modes E-H (135f): the slab BODIES. The asm gates each arm on
    //   dir > 0 (arm0/2/4: FCOMP 0.0 + TEST AH,0x40 JNZ at 00490dd0/00490f70/
    //   00491117) and computes t = (start_axis - PLANE)/dir (00490ddb FSUB
    //   ST0,ST1: [sx,maxX] leftover -> sx-maxX; same pattern at 00490ea9,
    //   00490f79, 00491049, 0049111e, 00491192), so with dir > 0 the maxX
    //   slab needs start.x >= maxX and the minX slab start.x <= minX + dir,
    //   and the written P = start + t*dir must pass the per-axis FCOMP
    //   ranges (00490e21.., 00490eef.., 00490fbf.., 0049108f..) or, for the
    //   two z arms, CALL 0x004912a0 (P at t inside test, pushes t,dx,dy,dz,
    //   start,out at 00491158-60) returning nonzero -> tail 00491240.
    //   E: x-axis hits (sx=maxX -> arm0 t=0 full pass; sx=1.25,sy=20/16 ->
    //   arm0 P.y>maxY skip arm; sx=-1 -> arm1 t=0 full pass; sx=-1.5,dx=0.5
    //   -> arm1 t=1 with P.y/P.z straddling maxY/maxZ). F: y-axis mirrors
    //   (sy=maxY -> arm2; sy=-1 -> arm3 t=0 full pass; sy=-1.5,dy=0.5 ->
    //   arm3 t=1; arm3 P.x-fail arm via sx=20/16). G: start ON maxZ/minZ
    //   (dz=0.5) -> arms 4/5 CALL the helper with t=0, P = start inside ->
    //   returns 1 -> tail 00491240. H: sz=-1.25,dz=0.5 -> minZ arm t=0.5:
    //   P.x = 1.25 (helper 0) / 0.75 (helper 1); sub 2: maxZ arm t=1
    //   (sz=0.75,dz=0.25) P.x = 2 -> helper 0; sub 3: minZ arm t=1
    //   (dz=0.25). dir stays STRICTLY POSITIVE: a zero dir skips both that
    //   axis's arms (C3 guards) and leaves their two t slots unwritten -
    //   the fallback would read stack leftovers (UNINIT). All values stay
    //   dyadic multiples of 1/16 so t, P and the fallback P are EXACT.
    COrientedBoundingBox *ob = (COrientedBoundingBox *)st.buf(0, sizeof(COrientedBoundingBox));
    float *pts = (float *)st.buf(1, 0x20);              // start +0x00, end +0x10
    float *outs = (float *)st.buf(2, 0x20);             // outHit +0x00..0x0b, faceIdx +0x10
    st.fill(ob, sizeof *ob);
    ob->minX = ob->minY = ob->minZ = -1.0f;             // +0x00
    ob->maxX = ob->maxY = ob->maxZ = 1.0f;              // +0x0c
    int mode = (int)(st.rand() & 7u);
    for (int i = 0; i < 3; i++) {
        int k;
        if (mode == 0)      k = (int)(st.rand() % 4u);          // 0..3/16
        else if (mode == 1 || mode == 3) k = 8 + (int)(st.rand() % 8u); // 8..15/16
        else if (mode < 4)  k = (int)(st.rand() % 16u);         // any
        else                k = (int)(st.rand() % 16u);         // E-H: inside grid
        pts[i] = (float)k * (1.0f / 16.0f);
        pts[4 + i] = pts[i] + (i == 2 ? 0.5f : 0.25f);  // dir = +0.25 (x, y), +0.5 (z): exact,
                                                        // and dz != dx so a wrong slot shows
    }
    if (mode >= 4) {                                    // E-H: craft the hit axis
        int sub = (int)(st.rand() & 3u);
        if (mode == 4) {                                // x-axis slab bodies
            if (sub == 0) {                             // sx = maxX: arm0 t=0 full pass
                pts[0] = 1.0f; pts[4] = 1.25f;
            } else if (sub == 1) {                      // arm0 t=0, P.y = 20/16 > maxY
                pts[0] = 1.0f; pts[4] = 1.25f; pts[1] = 20.0f / 16.0f; pts[5] = 21.0f / 16.0f;
            } else if (sub == 2) {                      // sx = minX: arm1 t=0 full pass
                pts[0] = -1.0f; pts[4] = -0.75f;
            } else {                                    // arm1 t=1, P.x = minX, y/z straddle
                pts[0] = -1.5f; pts[4] = -1.0f;
            }
        } else if (mode == 5) {                         // y-axis slab bodies
            if (sub == 0) {                             // sy = maxY: arm2 t=0 full pass
                pts[1] = 1.0f; pts[5] = 1.25f;
            } else if (sub == 1) {                      // arm3 body, P.x = 20/16+ -> >maxX
                pts[1] = -1.0f; pts[5] = -0.75f; pts[0] = 20.0f / 16.0f; pts[4] = 21.0f / 16.0f;
            } else if (sub == 2) {                      // sy = minY: arm3 t=0 full pass
                pts[1] = -1.0f; pts[5] = -0.75f;
            } else {                                    // arm3 t=1, P.y = minY, x/z straddle
                pts[1] = -1.5f; pts[5] = -1.0f;
            }
        } else if (mode == 6) {                         // z slabs -> helper returns 1
            if (sub & 1) { pts[2] = 1.0f; pts[6] = 1.5f; }   // ON maxZ, t=0
            else         { pts[2] = -1.0f; pts[6] = -0.5f; } // ON minZ, t=0
        } else {                                        // H: helper return arms + dir==0
            if (sub == 0) {                             // minZ arm t=0.5, P.x = 1.25 -> 0
                pts[2] = -1.25f; pts[6] = -0.75f; pts[0] = 0.75f; pts[4] = 1.75f;
            } else if (sub == 1) {                      // same, P.x = 0.75 -> helper 1
                pts[2] = -1.25f; pts[6] = -0.75f; pts[0] = 0.25f; pts[4] = 0.75f;
            } else if (sub == 2) {                      // maxZ arm t=1, P.x = 2 -> helper 0
                pts[2] = 0.75f; pts[6] = 1.0f; pts[0] = 0.0f; pts[4] = 2.0f;
            } else {                                    // minZ arm t=1 (dz=0.25), P.z =
                pts[2] = -1.25f; pts[6] = -1.0f;       // minY hit, P.x/P.y straddle ends
            }
        }
    }
    if (mode == 3) {                                    // NaN in one box field
        static const uint32_t nanBits = 0x7fc00000u;
        float nanF; memcpy(&nanF, &nanBits, 4);
        int f = (int)(st.rand() % 6u);
        float *box = &ob->minX;                         // +0x00: minX..Z, then maxX..Z
        box[f] = nanF;
    }
    st.call<void (__attribute__((thiscall)) *)(
        COrientedBoundingBox *, const Vec3f *, const Vec3f *, void *, Vec3f *, int *)>(
        ob, (const Vec3f *)pts, (const Vec3f *)(pts + 4), (void *)NULL,
        (Vec3f *)outs, (int *)(outs + 4));
}

RE_SELFTEST(0x00491250, "Ray1D_ComputeSlabIntersectionT", 500)
{
    // I91 chunk 1 (P079a prepared; the prep's logic was corrected against
    // the asm read THIS SESSION - world.cpp definition comment):
    // thiscall(this ECX NEVER READ -> pass NULL, dir [E+4], start [E+8],
    // plane [E+0xc], float *outT [E+0x10]) RET 0x10. Compared: the int
    // return and the outT buffer (st.fill seeds junk, so the store at
    // 00491279 and the no-write guard arms are both caught). All values
    // are dyadic integers/halves so the 80-bit t is EXACT - the
    // differential compares pure logic (arms per the flag table C3 =
    // EQ-or-NaN, C0 = LT-or-NaN):
    //   m0 dir NaN           -> 0, outT untouched;
    //   m1 dir < 0 FALLS THROUGH: t = 3d/-d = -3 -> stored, return 0;
    //   m2 dir +0, m3 dir -0 -> guard C3: return 0, outT UNTOUCHED;
    //   m4 dir > 0, t == 1.0f EXACTLY -> C3 at 00491282 -> return 1;
    //   m5 dir > 0, t = 3 (> 1)       -> stored, return 0;
    //   m6 dir > 0, t = -1            -> stored, return 0;
    //   m7 dir > 0, t = 0 or 0.5      -> 1.
    float *outT = (float *)st.buf(0, sizeof(float));
    st.fill(outT, sizeof(float));
    uint32_t m = st.rand() & 7u;
    float dir = 0.0f, start = (float)(int)st.range(0, 127) * 0.5f, plane = start;
    int d = (int)st.range(1, 64);
    if (m == 0) {                                     // dir NaN
        uint32_t nb = 0x7fc00000u; float nf; memcpy(&nf, &nb, 4);
        dir = nf; plane = start + 1.0f;
    } else if (m == 1) {                              // dir < 0
        dir = -(float)d; plane = start + 3.0f * (float)d;
    } else if (m <= 3) {                              // dir exactly +0 / -0
        dir = (m == 2) ? 0.0f : -0.0f;
        uint32_t q = st.range(0, 2);                  // num +1 / -1 / 0
        plane = start + (q == 0 ? 1.0f : q == 1 ? -1.0f : 0.0f);
    } else if (m == 4) {                              // t == 1.0 exactly
        dir = (float)d; plane = start + dir;
    } else if (m == 5) {                              // t == 3 (> 1) -> 1
        dir = (float)d; plane = start + 3.0f * dir;
    } else if (m == 6) {                              // t == -1 -> 0, store
        dir = (float)d; plane = start - dir;
    } else {                                          // t == 0 or 0.5 -> 1
        dir = (float)d;
        plane = start + (st.range(0, 1) ? dir * 0.5f : 0.0f);
    }
    st.ret(st.call<int (__attribute__((thiscall)) *)(
        COrientedBoundingBox *, float, float, float, float *)>(
        (COrientedBoundingBox *)NULL, dir, start, plane, outT));
}

RE_SELFTEST(0x004912a0, "Obb_IsPointAtTInsideBox", 400)
{
    // I91 chunk 2 (world.cpp definition; body seen in asm THIS session):
    // thiscall(this = OBB with local box minX..maxZ at +0x00/+0x0c, t [E+4],
    // a [E+8], b [E+0xc], c [E+0x10], start[3] [E+0x14], end[3] [E+0x18])
    // RET 0x18. All inputs dyadic -> the 80-bit P = mult*t + start[i] is
    // EXACT; per component end[i] is stored BEFORE the two compares
    // (min check fires on LT-or-NaN, max check only on STRICT >). Compared:
    // return + whole end buffer (junk-filled: catches the store-before-fail
    // arms and the not-computed-later-slots) + whole start + box region.
    //   m0 all inside                    -> 1, end all written
    //   m1 px < minX (start[0] - 5)      -> 0, only end[0] written
    //   m2 px == maxX EXACTLY            -> X passes
    //   m3 px == maxX + 0.25             -> 0 (strict >)
    //   m4 py > maxY                     -> 0, end[0..1] written
    //   m5 pz < minZ                     -> 0, end[0..2] written (pz fails)
    //   m6 a = NaN                       -> end[0] = NaN, 0
    //   m7 t = NaN                       -> end[0] = NaN, 0
    float *ob = (float *)st.buf(0, 0x114);
    st.fill(ob, 0x114);
    ob[0] = -4.0f; ob[1] = -2.0f; ob[2] = -8.0f;      // minX/Y/Z
    ob[3] = 4.0f;  ob[4] = 2.0f;  ob[5] = 8.0f;       // maxX/Y/Z
    float *start = (float *)st.buf(1, 12);
    float *end = (float *)st.buf(2, 12);
    st.fill(start, 12);
    st.fill(end, 12);
    uint32_t m = st.rand() & 7u;
    float t = (float)(int)st.range(0, 16) * 0.25f;
    float a = (float)(int)((int32_t)st.range(0, 32) - 16) * 0.25f;
    float b = (float)(int)((int32_t)st.range(0, 32) - 16) * 0.25f;
    float c = (float)(int)((int32_t)st.range(0, 32) - 16) * 0.25f;
    // start inside the box so a*t + start stays inside by default
    for (int i = 0; i < 3; i++) {
        start[i] = (float)(int)((int32_t)st.range(0, 8) - 4) * 0.25f;
        a = (float)(int)((int32_t)st.range(0, 8) - 4) * 0.25f;   // keep |a*t| small
    }
    t = (float)(int)st.range(0, 8) * 0.25f;
    a = 0.5f; b = 0.5f; c = 0.5f;
    start[0] = 1.0f; start[1] = 0.5f; start[2] = 2.0f;   // px=1+..., all inside
    if (m == 1) {                       // px < minX = -4: a*t + start = -4-?
        a = -1.0f; t = 8.0f; start[0] = 3.0f;            // px = -5 < -4
    } else if (m == 2) {                // px == maxX = 4 exactly
        a = 0.5f; t = 8.0f; start[0] = 0.0f;             // px = 4 == max
    } else if (m == 3) {                // px strictly > maxX
        a = 0.5f; t = 8.0f; start[0] = 0.25f;            // px = 4.25
    } else if (m == 4) {                // py > maxY = 2
        b = 1.0f; t = 4.0f; start[1] = -1.0f;            // py = 3 > 2 (px=2 ok)
    } else if (m == 5) {                // pz < minZ = -8
        c = -1.0f; t = 12.0f; start[2] = 3.0f;           // pz = -9 < -8
    }
    if (m == 6 || m == 7) {
        uint32_t nb = 0x7fc00000u; float nf;
        memcpy(&nf, &nb, 4);
        if (m == 6) a = nf; else t = nf;
    }
    st.ret(st.call<int (__attribute__((thiscall)) *)(
        COrientedBoundingBox *, float, float, float, float,
        const float *, float *)>(
        (COrientedBoundingBox *)ob, t, a, b, c, start, end));
}

RE_SELFTEST(0x00491c00, "CJumpgateObject_ApplyNetStatePacket", 300)
{
    // I91 chunk 2: thiscall(CJumpgateObject *this, const uint8_t *packet)
    // RET 4. If (unsigned)packet[+4] >= (unsigned)this[+0x4f4] (EQUAL updates)
    // write +0x4f4 = seq, +0x4f8 = UNALIGNED dword packet+9, +0x4fc =
    // zero-extended byte packet+8. Compared: whole thisObj buffer (0x558,
    // junk-filled; only +0x4f4..+0x4ff read/written) + whole packet buffer.
    //   m0 seq = cur-1 (below, incl. unsigned wrap from cur=0x80000000) -> no
    //   change; m1 seq == cur -> update; m2 seq = cur+1 -> update;
    //   m3 random seq; the byte/int payload is st.fill junk always.
    uint8_t *obj = (uint8_t *)st.buf(0, 0x558);
    st.fill(obj, 0x558);
    uint8_t *pk = (uint8_t *)st.buf(1, 16);
    st.fill(pk, 16);
    uint32_t cur = (uint32_t)st.rand();
    *(uint32_t *)(obj + 0x4f4) = cur;
    uint32_t m = st.rand() & 3u;
    uint32_t seq = st.rand();
    if (m == 0) seq = cur - 1u;
    else if (m == 1) seq = cur;
    else if (m == 2) seq = cur + 1u;
    *(uint32_t *)(pk + 4) = seq;
    st.call<void (__attribute__((thiscall)) *)(void *, const uint8_t *)>(
        obj, pk);
}

RE_SELFTEST(0x00491da0, "CHashTable_InsertNode", 300)
{
    // I91 chunk 2: thiscall(table {count +0x00, buckets +0x04, mask +0x08},
    // node {key +0x00, value +0x04, next +0x08}) RET 4, ALWAYS returns 1.
    // bucket = mask ? key & mask : key % count (UNSIGNED, count never 0 here
    // to avoid a fault-by-design). node->next = buckets[b]; buckets[b] = node.
    // Compared: return + whole table + whole buckets array + whole node
    // (junk chains are copied as data only, never dereferenced).
    uint8_t *tab = (uint8_t *)st.buf(0, 12);
    uint32_t *bkt = (uint32_t *)st.buf(1, 8 * 4);
    uint8_t *node = (uint8_t *)st.buf(2, 12);
    st.fill((uint8_t *)bkt, 8 * 4);
    st.fill(node, 12);
    uint32_t mode = st.rand() & 1u;
    uint32_t mask = mode ? ((1u << (1u + (st.rand() % 3u))) - 1u) : 0u;
    uint32_t count = mode ? 0u : (1u + st.rand() % 8u);   // 1..8, never 0
    *(uint32_t *)(tab + 0x00) = count;
    *(uintptr_t *)(tab + 0x04) = (uintptr_t)bkt;
    *(uint32_t *)(tab + 0x08) = mask;
    *(uint32_t *)(node + 0x00) = st.rand();
    *(uint32_t *)(node + 0x04) = st.rand();
    *(uint32_t *)(node + 0x08) = st.rand();
    st.ret(st.call<int (__attribute__((thiscall)) *)(void *, void *)>(
        tab, node));
}

RE_SELFTEST(0x004931b0, "CCollisionObject_SetModelInstance", 300)
{
    // I91 chunk 6: thiscall(this, pModelInst [E+4]) RET 4. Stores the pointer
    // arg at this+0x08, then THREE RAW DWORD copies from pModelInst+0x30/0x34/
    // 0x38 into this+0x0c/0x10/0x14 (004931b7-004931c6, MOV/MOV pairs - the
    // rebuild must NOT use float assignment, which could quiet an sNaN;
    // RE_NOTES float-copy rule). Compared: whole this buffer (0x70, junk-
    // filled; only +0x08..+0x14 written) + whole model buffer (0x3c, only
    // +0x30..+0x38 read). Modes:
    //   m0 dyadic finite x/y/z;  m1 x = sNaN RAW bits 0x7f800001 (must arrive
    //   unchanged at +0x0c - a quieted copy shows as a buffer diff);
    //   m2 y = -INF 0xff800000, z = -0.0 0x80000000;  m3 all three random raw
    //   dwords (arbitrary bit patterns).
    uint8_t *obj = (uint8_t *)st.buf(0, 0x70);
    st.fill(obj, 0x70);
    uint8_t *mi = (uint8_t *)st.buf(1, 0x3c);
    st.fill(mi, 0x3c);
    float dx = (float)((int)st.range(0, 1000u) - 500) * 0.25f;
    float dy = (float)((int)st.range(0, 1000u) - 500) * 0.25f;
    float dz = (float)((int)st.range(0, 1000u) - 500) * 0.25f;
    *(float *)(mi + 0x30) = dx;
    *(float *)(mi + 0x34) = dy;
    *(float *)(mi + 0x38) = dz;
    uint32_t m = st.rand() & 3u;
    if (m == 1) *(uint32_t *)(mi + 0x30) = 0x7f800001u;
    else if (m == 2) {
        *(uint32_t *)(mi + 0x34) = 0xff800000u;
        *(uint32_t *)(mi + 0x38) = 0x80000000u;
    } else if (m == 3) {
        *(uint32_t *)(mi + 0x30) = st.rand();
        *(uint32_t *)(mi + 0x34) = st.rand();
        *(uint32_t *)(mi + 0x38) = st.rand();
    }
    st.call<void (__attribute__((thiscall)) *)(void *, void *)>(obj, mi);
}

// ---- I92 chunk 2 (M080; PREP P080b + P080c) ----
// RE_SELFTEST_SKIP(0x00494790) Physics_CheckAllFortressesAgainstTerrain: NOT TESTABLE
// (P080c STEP 1): live spatial cell maps, the global projectile/fortress object graph
// and vtable slot +0x08 dispatch into not-yet-rebuilt originals (0x00494b80 chain).
// Body instead read IN FULL vs decomp/strat_all.asm this session; see the evidence
// comments on the definition at world.cpp.

RE_SELFTEST(0x00494080, "Matrix4x4_TransformPoint_Duplicate", 300)
{
    // I92 chunk 2 (P080b). __stdcall(pSrc, pMat, pDst) RET 0xc (world.cpp). Inputs are
    // FULLY random float bit patterns (NaN/INF arms included: the rebuild keeps the
    // original FSTP chain's SUM ORDER and its 80-bit intermediates - the prep's all-float
    // expression was corrected before building). Compared: the dst buffer; src/mat are
    // read-only (x87 loads never write them).
    float *src = (float *)st.buf(0, 3 * sizeof(float));
    float *mat = (float *)st.buf(1, 16 * sizeof(float));
    float *dst = (float *)st.buf(2, 3 * sizeof(float));
    st.fill(src, 3 * sizeof(float));
    st.fill(mat, 16 * sizeof(float));
    st.fill(dst, 3 * sizeof(float));
    st.call<void (__attribute__((stdcall)) *)(const float *, const float *, float *)>(src, mat, dst);
}

RE_SELFTEST(0x00494910, "CFortress_ComputeTerrainCollisionNormal", 300)
{
    // I92 chunk 2 (P080c). thiscall(this) RET 0 (world.cpp). Reads the terrain hit log
    // globals (g_NumHits 0x005b72d8, edge indices 0x005b72e0, contour ptrs 0x005b7308,
    // hit float2s 0x005b7348) and writes this->+0x4630..+0x463c, +0x4650/+0x4654
    // (+0x1fc/+0x200 read on the fallback arm). nHits is 2..7 with hitPts[0] !=
    // hitPts[1]: the pair (0,1) then beats maxDistSq = 0.0f and WRITES the original's
    // four chord-endpoint frame slots [ESP+0x1c..0x28] (SUB ESP,0x1c never zeroes them;
    // an all-equal-points case reads stack garbage and is unmatchable - same rule as
    // the t slots of the 0x004908d0 test above). ALL point/vertex values are dyadic
    // multiples of 1/4: every dx/dz and the mixed-precision squares (dx^2 + dz*dz32)
    // are EXACT in 80-bit, so the differential compares the arm logic (chord pick,
    // cross-product vote + flip, first normalize, centre fallback, second normalize,
    // degenerate (0,1)) with zero rounding freedom. Contours i = 0..nHits-1 use 8
    // Vec3f each (numVertices 3..7); edgeIdx in [0, nv-1] is always a valid vertex,
    // the nextIdx == nv -> 0 wrap happens exactly when edgeIdx == nv-1.
    CFortress *fort = (CFortress *)st.buf(0, sizeof(CFortress));
    st.fill(fort, sizeof(CFortress));
    fort->posX = (float)((int)st.range(0, 4000u) - 2000) * 0.25f;
    fort->posZ = (float)((int)st.range(0, 4000u) - 2000) * 0.25f;
    fort->collSegWorldX0 = fort->collSegWorldZ0 = 0.0f;
    fort->collSegWorldX1 = fort->collSegWorldZ1 = 0.0f;
    fort->collNormalX = fort->collNormalZ = 0.0f;

    int32_t nHits = (int32_t)st.range(2, 8u);            // 2..7 (< the 10-slot arrays)
    g_nTerrainIntersectionCount = nHits;              // g_NumHits

    CContourPolygon *contours = (CContourPolygon *)st.buf(1, 8 * sizeof(CContourPolygon));
    st.fill(contours, 8 * sizeof(CContourPolygon));
    Vec3f *verts = (Vec3f *)st.buf(2, 8 * 8 * sizeof(Vec3f));
    for (int i = 0; i < 64; i++) {
        verts[i].x = (float)((int)st.range(0, 4000u) - 2000) * 0.25f;
        verts[i].y = (float)((int)st.range(0, 4000u) - 2000) * 0.25f;
        verts[i].z = (float)((int)st.range(0, 4000u) - 2000) * 0.25f;
    }
    float *hitXY = k_f_5b7348;                  // float2 {x,z} stride 8
    int32_t *edgeIdx = g_anContourEdgeIdx_5b72e0;
    CContourPolygon **contourPtrs = g_apContourPolygons_5b7308;
    for (int32_t i = 0; i < nHits; i++) {
        hitXY[2 * i] = (float)((int)st.range(0, 4000u) - 2000) * 0.25f;
        hitXY[2 * i + 1] = (float)((int)st.range(0, 4000u) - 2000) * 0.25f;
        int32_t nv = (int32_t)st.range(3, 8u);           // 3..7
        contours[i].vertices = &verts[i * 8];
        contours[i].numVertices = nv;
        contourPtrs[i] = &contours[i];
        edgeIdx[i] = (int32_t)st.range(0, (uint32_t)nv); // 0..nv-1
    }
    if (hitXY[0] == hitXY[2] && hitXY[1] == hitXY[3]) hitXY[2] += 1.5f;

    // Harness report 2026-11-07: 2 of 300 cases "faulted the same way on both
    // sides" (identical fault address per the harness) - same unpinned-fault
    // situation as the 0x00490250 case above; a same-address fault counts as
    // differential agreement and the other 298 cases passed by value compare.
    st.call<void (__attribute__((thiscall)) *)(CFortress *)>(fort);
}

// ---- I92 chunk 4 (M080b_reply, PREP P080g): the grid ray iterator + the segment/plane
// helper. The struct is the repo's canonical CVisRayIter (scenevis.h:206), NOT the
// prep's new CHeightfieldRayIterator (duplicate view of the same 0x38 object).

typedef void (__attribute__((thiscall)) *RayIter_Init_t)(
    CVisRayIter *, int32_t, int32_t, int32_t, int32_t);
RE_SELFTEST(0x00495f50, "RayIter_Init", 300)
{
    CVisRayIter *it = (CVisRayIter *)st.buf(0, sizeof(CVisRayIter));
    st.fill(it, sizeof(CVisRayIter));

    int32_t x0 = (int32_t)st.range(0, 200) - 100;
    int32_t z0 = (int32_t)st.range(0, 200) - 100;
    int32_t x1 = (int32_t)st.range(0, 200) - 100;
    int32_t z1 = (int32_t)st.range(0, 200) - 100;

    st.call<RayIter_Init_t>(it, x0, z0, x1, z1);
}

typedef int (__attribute__((thiscall)) *RayIter_NextCell_t)(
    CVisRayIter *, int32_t *, int32_t *);
RE_SELFTEST(0x00496000, "RayIter_NextCell", 300)
{
    CVisRayIter *it = (CVisRayIter *)st.buf(0, sizeof(CVisRayIter));
    st.fill(it, sizeof(CVisRayIter));

    int32_t *outX = (int32_t *)st.buf(1, sizeof(int32_t));
    int32_t *outZ = (int32_t *)st.buf(2, sizeof(int32_t));
    *outX = 0;
    *outZ = 0;

    // The harness fills the whole object with random bytes; only the fields the
    // original READS are re-pinned to sane values (scenevis.h:204: +0x00/+0x04/
    // +0x10/+0x14 are write-only for these walkers, so they stay random on both
    // sides and must simply be copied through).
    it->m_nStarted = (int32_t)st.range(0, 1);
    it->m_nAbs2DX = (int32_t)st.range(0, 100);
    it->m_nAbs2DZ = (int32_t)st.range(0, 100);
    it->m_nSx = st.range(0, 1) ? 1 : -1;
    it->m_nSz = st.range(0, 1) ? 1 : -1;
    it->m_nCx = (int32_t)st.range(0, 20);
    it->m_nCz = (int32_t)st.range(0, 20);
    it->m_nEndX = (int32_t)st.range(0, 20);
    it->m_nEndZ = (int32_t)st.range(0, 20);
    it->m_nErr = (int32_t)st.range(0, 200) - 100;

    int res = st.call<RayIter_NextCell_t>(it, outX, outZ);
    st.ret(res);
}

typedef int (__stdcall *Segment3D_IntersectHorizontalPlane_t)(
    const Vec3f *, const Vec3f *, float, Vec3f *);
RE_SELFTEST(0x00496120, "Segment3D_IntersectHorizontalPlane", 300)
{
    Vec3f *p1 = (Vec3f *)st.buf(0, sizeof(Vec3f));
    Vec3f *p2 = (Vec3f *)st.buf(1, sizeof(Vec3f));
    Vec3f *outPt = (Vec3f *)st.buf(2, sizeof(Vec3f));
    st.fill(p1, sizeof(Vec3f));
    st.fill(p2, sizeof(Vec3f));
    st.fill(outPt, sizeof(Vec3f));

    float planeY = 0.0f;
    uint32_t mode = st.range(0, 3);
    if (mode == 0) {                      // both endpoints on y = 0 -> return 0
        p1->y = 0.0f;
        p2->y = 0.0f;
    } else if (mode == 1) {               // parallel, plane elsewhere -> copy p1
        float y = (float)(int32_t)st.range(1, 100);
        p1->y = y;
        p2->y = y;
        planeY = (float)(int32_t)st.range(0, 100);
    } else {                              // general crossing
        p1->y = (float)(int32_t)st.range(0, 50) - 25.0f;
        p2->y = (float)(int32_t)st.range(0, 50) - 25.0f;
        planeY = (float)(int32_t)st.range(0, 50) - 25.0f;
    }
    p1->x = (float)(int32_t)st.range(0, 100) - 50.0f;
    p1->z = (float)(int32_t)st.range(0, 100) - 50.0f;
    p2->x = (float)(int32_t)st.range(0, 100) - 50.0f;
    p2->z = (float)(int32_t)st.range(0, 100) - 50.0f;

    int res = st.call<Segment3D_IntersectHorizontalPlane_t>(p1, p2, planeY, outPt);
    st.ret(res);
}

// NOT TESTABLE, verified against the asm instead (this session, fnctx.py):
// 0x004960b0 CHeightfieldGrid_GetClampedGridPointWorldPos (virtual GetHeight, slot
//   +0x10, needs a live CHeightfieldGrid with heights),
// 0x004961d0 CHeightfieldGrid_ComputeCellExitPoint3D (same virtual + it MUTATES p1/p2),
// 0x004965f0 / 0x00496850 the header stream pair (CVirtualFile vtable + VFS_Notify*),
// 0x00496b60 CHeightfieldGrid_CreateMatrixAndBuildDebugBuffer (IDirect3DDevice COM).

// ---- I92 chunk 5 (PREP P080k): CTopHeightfieldGrid ctor + SetCellHeight ----
typedef CHeightfieldGrid CTopHeightfieldGrid;   // same alias as in world.cpp

typedef CHeightfieldGrid *(__attribute__((thiscall)) *ModelType2_Ctor_t)(CHeightfieldGrid *);
RE_SELFTEST(0x004970b0, "ModelType2_Ctor", 300)
{
    CHeightfieldGrid *grid = (CHeightfieldGrid *)st.buf(0, sizeof(CHeightfieldGrid));
    st.fill(grid, sizeof(CHeightfieldGrid));
    CHeightfieldGrid *ret = st.call<ModelType2_Ctor_t>(grid);
    st.ret(ret);
}

typedef void (__attribute__((thiscall)) *CTopHeightfieldGrid_SetCellHeight_t)(
    CHeightfieldGrid *, int32_t, int32_t, float);
RE_SELFTEST(0x00497110, "CTopHeightfieldGrid_SetCellHeight", 300)
{
    CHeightfieldGrid *grid = (CHeightfieldGrid *)st.buf(0, sizeof(CHeightfieldGrid));
    st.fill(grid, sizeof(CHeightfieldGrid));

    const int width = 8, depth = 8;
    grid->width = width;
    grid->depth = depth;
    float *heights = (float *)st.buf(1, width * depth * sizeof(float));
    st.fill(heights, width * depth * sizeof(float));
    grid->heights = heights;
    uint8_t *packed = (uint8_t *)st.buf(2, width * depth);
    st.fill(packed, width * depth);
    grid->packed = packed;

    grid->isPacked = (int32_t)st.range(0, 1);
    grid->minY = (float)(int32_t)st.range(10, 50);
    grid->maxY = grid->minY + (float)(int32_t)st.range(10, 50);
    grid->packScale = (float)(int32_t)st.range(1, 10);

    int32_t gx = (int32_t)st.range(0, width - 1);
    int32_t gz = (int32_t)st.range(0, depth - 1);
    // F7 (A988z38, session 486): the minY arms are FCOMP + TEST AH,0x1 (C0 = LT
    // OR NaN, 00497154-57 / 00497184-87) - the original STORES a NaN height into
    // minY, which a plain C `<` missed; the q-chain goes through 80-bit to
    // __ftol (NaN -> x87 indefinite -> low dword 0 -> packed byte 0 both sides).
    // Height is passed as raw bits (only quiet NaNs: an sNaN would quiet in the
    // FLD of the FSTP heights[] store, which the raw MOV minY copy does not).
    uint32_t hbits;
    uint32_t pick = st.range(0, 3);
    if (pick == 0)      { float v = (float)(int32_t)st.range(0, 120);         memcpy(&hbits, &v, 4); }
    else if (pick == 1) { float v = (float)(int32_t)st.range(0, 120) + 0.25f; memcpy(&hbits, &v, 4); }
    else if (pick == 2) hbits = 0x7fc00000u;   // quiet NaN
    else                hbits = 0xffc00000u;   // -quiet NaN
    float height; memcpy(&height, &hbits, 4);

    st.call<CTopHeightfieldGrid_SetCellHeight_t>(grid, gx, gz, height);
}

// ---- I93 chunk 1 (M081_reply): the fortress hull-transform + edge-filter +
// pair-test family. All inputs pinned to EXACT dyadic floats: the 80-bit chains
// (long double differences/products of dyadics, FastMath_Cos of the same bits on
// both sides) then compare bit-exactly with no rounding freedom; NaN arms are
// probed only where the function does its own float compares (a500/a5f0/a6d0
// box fields keep random bits -> NaN reaches the FCOMP arms, which the rebuild
// maps to plain C compares).
typedef void (__attribute__((thiscall)) *CFortress_TransformBoundaryToWorld_t)(CFortress *);
RE_SELFTEST(0x0049a390, "CFortress_TransformBoundaryToWorld", 300)
{
    CFortress *fort = (CFortress *)st.buf(0, sizeof(CFortress));
    st.fill(fort, sizeof(CFortress));
    fort->heading = (float)((int32_t)st.range(0, 1200u) - 600) * 0.01f;   // finite +-6 rad
    fort->posX = (float)((int32_t)st.range(0, 4000u) - 2000) * 0.25f;
    fort->posZ = (float)((int32_t)st.range(0, 4000u) - 2000) * 0.25f;
    int n = (int32_t)st.range(0, 20u);                                    // 0..20 (0-vert arm too)
    fort->hullVertsCount = n;
    float *lv = (float *)st.buf(1, 20 * 2 * sizeof(float));
    float *wv = (float *)st.buf(2, 20 * 2 * sizeof(float));
    st.fill(lv, 20 * 2 * sizeof(float));
    st.fill(wv, 20 * 2 * sizeof(float));
    for (int i = 0; i < 2 * n; i++)                                       // local verts dyadic
        lv[i] = (float)((int32_t)st.range(0, 4000u) - 2000) * 0.25f;
    if (n > 0 && st.range(0, 2) == 1)          // M144-6: qNaN local vertex -> wv NaN, arms
        lv[(int32_t)st.range(0, (uint32_t)(2 * n - 1))] = __builtin_nanf("");  // the 0049a456/0049a4b3 x87_c0 stores
    fort->pHullLocalVerts = lv;
    fort->pHullWorldVerts = wv;
    st.call<CFortress_TransformBoundaryToWorld_t>(fort);
    // compared: whole struct (bounds, +0x4680) + the world vertex buffer
}

typedef void (__attribute__((thiscall)) *CFortress_ClipWorldBoundaryEdgesToAABB_t)(
    CFortress *, float, float, float, float);
RE_SELFTEST(0x0049a500, "CFortress_ClipWorldBoundaryEdgesToAABB", 300)
{
    CFortress *fort = (CFortress *)st.buf(0, sizeof(CFortress));
    st.fill(fort, sizeof(CFortress));
    int n = (int32_t)st.range(0, 20u);
    fort->hullVertsCount = n;                       // also drives the 2nd loop's reload
    float *wv = (float *)st.buf(1, 20 * 2 * sizeof(float));
    st.fill(wv, 20 * 2 * sizeof(float));            // random bits incl. NaN vs the FCOMP arms
    for (int i = 0; i < 2 * n; i++)
        wv[i] = (float)((int32_t)st.range(0, 2000u) - 1000) * 0.25f;   // most cases dyadic inside
    if (n > 0 && st.range(0, 2) == 1)              // M144-6: NaN in a READ vertex so the
        wv[(int32_t)st.range(0, (uint32_t)(2 * n - 1))] = __builtin_nanf("");  // four FCOMP arms see it (was vacuous)
    fort->pHullWorldVerts = wv;
    fort->pHullLocalVerts = wv;                     // not read here, keep it a valid pointer
    float xmin = (float)((int32_t)st.range(0, 1000u) - 500) * 0.25f;
    float zmin = (float)((int32_t)st.range(0, 1000u) - 500) * 0.25f;
    float xmax = xmin + (float)((int32_t)st.range(0, 1000)) * 0.25f;
    float zmax = zmin + (float)((int32_t)st.range(0, 1000)) * 0.25f;
    st.call<CFortress_ClipWorldBoundaryEdgesToAABB_t>(fort, xmin, zmin, xmax, zmax);
}

RE_SELFTEST(0x0049a6d0, "Fortress_ClipHullEdgesToAABB", 300)
{
    CFortress *fort = (CFortress *)st.buf(0, sizeof(CFortress));
    st.fill(fort, sizeof(CFortress));
    int n = (int32_t)st.range(0, 20u);
    fort->hullVertsCount = n;
    float *lv = (float *)st.buf(1, 20 * 2 * sizeof(float));
    st.fill(lv, 20 * 2 * sizeof(float));
    for (int i = 0; i < 2 * n; i++)
        lv[i] = (float)((int32_t)st.range(0, 2000u) - 1000) * 0.25f;
    if (n > 0 && st.range(0, 2) == 1)              // M144-6: NaN in a READ vertex (arms
        lv[(int32_t)st.range(0, (uint32_t)(2 * n - 1))] = __builtin_nanf("");  // 0049a6fc/713/725/739)
    fort->pHullLocalVerts = lv;
    fort->pHullWorldVerts = lv;
    float xmin = (float)((int32_t)st.range(0, 1000u) - 500) * 0.25f;
    float zmin = (float)((int32_t)st.range(0, 1000u) - 500) * 0.25f;
    float xmax = xmin + (float)((int32_t)st.range(0, 1000)) * 0.25f;
    float zmax = zmin + (float)((int32_t)st.range(0, 1000)) * 0.25f;
    st.call<CFortress_ClipWorldBoundaryEdgesToAABB_t>(fort, xmin, zmin, xmax, zmax);
}

typedef void (__attribute__((thiscall)) *ClipQuadEdgesToAABB_t)(
    CFortress *, float, float, float, float, const float *);
RE_SELFTEST(0x0049a5f0, "ClipQuadEdgesToAABB", 300)
{
    CFortress *fort = (CFortress *)st.buf(0, sizeof(CFortress));
    st.fill(fort, sizeof(CFortress));
    fort->hullVertsCount = (int32_t)st.range(0, 20u);      // NEVER read by this function
    float *quad = (float *)st.buf(1, 8 * sizeof(float));
    st.fill(quad, 8 * sizeof(float));
    for (int i = 0; i < 8; i++)
        quad[i] = (float)((int32_t)st.range(0, 2000u) - 1000) * 0.25f;
    float xmin = (float)((int32_t)st.range(0, 1000u) - 500) * 0.25f;
    float zmin = (float)((int32_t)st.range(0, 1000u) - 500) * 0.25f;
    float xmax = xmin + (float)((int32_t)st.range(0, 1000)) * 0.25f;
    float zmax = zmin + (float)((int32_t)st.range(0, 1000)) * 0.25f;
    st.call<ClipQuadEdgesToAABB_t>(fort, xmin, zmin, xmax, zmax, quad);
}

typedef int (__attribute__((fastcall)) *Fortress_TestHullPairCollision_t)(
    CFortress *, CFortress *);
RE_SELFTEST(0x0049a1a0, "Fortress_TestHullPairCollision", 300)
{
    // fastcall ECX=f1, EDX=f2 (V081 correction #1, re-read in the asm above).
    // Pointer/count fields pinned so the a390/a500 sub-calls stay in-bounds;
    // pairs that pass BOTH hull filters reach Fortress_IntersectHullEdgePairs
    // 0x0049a7c0 (writes the
    // 0x00574ca8.. target block - same on both sides, compared via .data).
    CFortress *f1 = (CFortress *)st.buf(0, sizeof(CFortress));
    CFortress *f2 = (CFortress *)st.buf(1, sizeof(CFortress));
    st.fill(f1, sizeof(CFortress));
    st.fill(f2, sizeof(CFortress));
    float *v1 = (float *)st.buf(2, 20 * 2 * sizeof(float));
    float *w1 = (float *)st.buf(3, 20 * 2 * sizeof(float));
    float *v2 = (float *)st.buf(4, 20 * 2 * sizeof(float));
    float *w2 = (float *)st.buf(5, 20 * 2 * sizeof(float));
    st.fill(v1, 20 * 2 * sizeof(float));
    st.fill(w1, 20 * 2 * sizeof(float));
    st.fill(v2, 20 * 2 * sizeof(float));
    st.fill(w2, 20 * 2 * sizeof(float));
    CFortress *fs[2] = { f1, f2 };
    float *vs[2] = { v1, v2 };
    float *ws[2] = { w1, w2 };
    // 135d (session 351): mode 0 keeps the old random arm (entry/dist/first-AABB
    // blocks). mode 1 skips the transform (hullTransformed4680=1 at 0049a205/216
    // JNZ) and arms the WHOLE rest: radiusSq 100000..400000 >> dist^2 (pos 0),
    // bounds pinned around the +-A octagon so all four >= gates
    // (0049a21f-0049a275) pass, the +-1 x delta covers the non-EQ merge arms of
    // 0049a289/0049a2b2/0049a2db/0049a304 (EQ on z), 0x0049a500 keeps all 8
    // edges (the clip box contains the octagon) -> hullEdgeCount != 0 -> the
    // 0x0049a7c0 call and both return arms run. Two convex octagons (same A,
    // B per fort) cross in an EVEN number of points, so the numPoints==1 arm of
    // 0x0049a7c0 that reads never-written stack slots (st_world.cpp:6036 note)
    // cannot fire -> no UNINIT.
    // mode 2 arms the two CFortress_TransformBoundaryToWorld 0x0049a390 CALL
    // blocks (0049a207/0049a218): identical pos (dist 0 -> the JNZ 0049a1f9
    // continue arm), identical heading and the SAME octagon for both forts, so
    // a390 recomputes equal tight AABBs (EQ merge arms; the AABB >= gates pass
    // at equality) and 0x0049a500 clips against that same box.
    int mode = (int)st.range(0, 2);
    if (mode == 0) {
        for (int k = 0; k < 2; k++) {
            CFortress *f = fs[k];
            f->hullVertsCount = (int32_t)st.range(0, 20u);
            f->pHullLocalVerts = vs[k];
            f->pHullWorldVerts = ws[k];
            f->posX = (float)((int32_t)st.range(0, 1000u) - 500) * 0.5f;
            f->posZ = (float)((int32_t)st.range(0, 1000u) - 500) * 0.5f;
            // 0.5: 80-bit dx*dx/dz*dz of dyadics stay exact, so the dist gate is clean
            f->heading = (float)((int32_t)st.range(0, 1200u) - 600) * 0.01f;
            f->boundingRadiusSq_1c24 = (float)((int32_t)st.range(0, 3000u)) * 0.5f;
            // dyadic bounds make the >= / > rejects exact; the four AABB arms incl.
            // EQ are covered by the +-500 spread
            f->boundsMinX = (float)((int32_t)st.range(0, 600u) - 300) * 0.5f;
            f->boundsMinZ = (float)((int32_t)st.range(0, 600u) - 300) * 0.5f;
            f->boundsMaxX = f->boundsMinX + (float)((int32_t)st.range(0, 600u)) * 0.5f;
            f->boundsMaxZ = f->boundsMinZ + (float)((int32_t)st.range(0, 600u)) * 0.5f;
            for (int i = 0; i < 2 * (int)f->hullVertsCount; i++) {
                vs[k][i] = (float)((int32_t)st.range(0, 600u) - 300) * 0.5f;
                ws[k][i] = (float)((int32_t)st.range(0, 600u) - 300) * 0.5f;
            }
        }
        // hullTransformed4680 / isActive stay RANDOM: both the skip-transform and
        // the force-transform arms run, and the dist/bounding gates fire early in
        // ~half the cases (radiusSq +- spread vs the +-250 position spread).
    } else {
        int A = (int)st.range(20, 40);
        int B[2] = { (int)st.range(5, 19), (int)st.range(5, 19) };
        if (mode == 2) B[1] = B[0];                       // identical hulls (note above)
        float hd = (float)((int32_t)st.range(0, 1200u) - 600) * 0.01f;
        for (int k = 0; k < 2; k++) {
            CFortress *f = fs[k];
            int oct[8][2] = { { A,  B[k]}, { B[k],  A}, {-B[k],  A}, {-A,  B[k]},
                              {-A, -B[k]}, {-B[k], -A}, { B[k], -A}, { A, -B[k]} };
            f->hullVertsCount = 8;
            f->pHullLocalVerts = vs[k];
            f->pHullWorldVerts = ws[k];
            f->posX = 0.0f;
            f->posZ = 0.0f;
            f->heading = (mode == 2) ? hd : 0.0f;
            f->boundingRadiusSq_1c24 = (float)st.range(100, 400) * 1000.0f;
            f->hullTransformed4680 = (mode == 1) ? 1 : 0;
            int d = (mode == 1) ? k : 0;                  // +-1 x bounds: non-EQ merge arms
            f->boundsMinX = (float)(-(A + 2 + d));
            f->boundsMinZ = (float)(-(A + 2));
            f->boundsMaxX = (float)(A + 2 + (1 - d));
            f->boundsMaxZ = (float)(A + 2);
            for (int i = 0; i < 8; ++i) {
                vs[k][2 * i]     = (float)oct[i][0];      // integer coords = exact floats
                vs[k][2 * i + 1] = (float)oct[i][1];
                ws[k][2 * i]     = (float)oct[i][0];
                ws[k][2 * i + 1] = (float)oct[i][1];
            }
        }
    }
    int r = st.call<Fortress_TestHullPairCollision_t>(f1, f2);
    st.ret(r);
}

// NOT TESTABLE (I93 chunk 1, asm-checked only THIS session): 0x0049a120
// Physics_CheckAllFortressHullPairCollisions - it walks the LIVE fortress list
// [0x00574c80] and calls CFortress_ResolveRammingCollision (net/damage
// resolution) on
// every hit pair; same reason as 0x00494790 (chunk 2). Body read IN FULL vs the
// asm above (size 127: clear-+0x4680 loop, flag bit 0x04000000 gates, the
// [+0x4700] pair gate + arg-order selection).
// NOT TESTABLE, verified against the asm instead THIS session (fnctx.py for
// 0x00496bc0/0x00496bf0; three sed slices for the 944-byte 0x00496c40 and one for
// 0x00496ff0): the heightfield debug-wireframe family 0x00496bc0 EnsureDebugBufferBuilt,
// 0x00496bf0 RenderDebugWireframe, 0x00496c40 BuildDebugExecuteBuffer,
// 0x00496ff0 CreateDebugMaterial - the whole Direct3D execute-buffer/material COM
// chain, same reason as the 0x004935e0/0x004938d0 contour twins (I91).

typedef int (__attribute__((thiscall)) *Fortress_IntersectHullEdgePairs_t)(
    CFortress *, CFortress *);
RE_SELFTEST(0x0049a7c0, "Fortress_IntersectHullEdgePairs", 300)
{
    // thiscall f1 (ECX), f2 [E+4], RET 4. Pure hull math: the two hull vertex
    // arrays (dyadic +-250 steps so the 80-bit cross/sqrt chains stay exact on
    // both sides), bounded edge counts + in-range edge indices. Both sides
    // write the 4 chord floats to f1+0x4630.. and f2+0x4630.. - compared via
    // the fortress buffers - and return 0 iff no crossing was collected.
    CFortress *f1 = (CFortress *)st.buf(0, sizeof(CFortress));
    CFortress *f2 = (CFortress *)st.buf(1, sizeof(CFortress));
    st.fill(f1, sizeof(CFortress));
    st.fill(f2, sizeof(CFortress));
    float *w1 = (float *)st.buf(2, 20 * 2 * sizeof(float));
    float *w2 = (float *)st.buf(3, 20 * 2 * sizeof(float));
    st.fill(w1, 20 * 2 * sizeof(float));
    st.fill(w2, 20 * 2 * sizeof(float));
    CFortress *fs[2] = { f1, f2 };
    float *ws[2] = { w1, w2 };
    // RANDOM hulls (dyadic +-250): the two axis-aligned-square calibration case
    // (crossings (5,10)/(0,5), chord compared) PASSED first and pinned the
    // numerator form (v1[i] CURRENT vertex, not Ghidra's v1[i1] - that reading
    // reflected every point through v1[i]) and the pair-loop start (pair (0,1)
    // is compared: outer EBX = 1 indexes pts[EBX-1], 0049aa8c-aa9c).
    // CONVEX integer-grid hulls (Andrew monotone chain, no trig) with ALL edges
    // active: two closed convex polygons cross in an EVEN number of points, so
    // the numPoints == 1 arm (where the original reads never-updated UNINITIALIZED
    // pair slots [ESP+0x1c..0x28 into 0049ab08) is never reached - same forced
    // shape trick as the 0x00494910 test. Integer coords = exact floats.
    for (int k = 0; k < 2; k++) {
        CFortress *f = fs[k];
        int32_t pts2[16][2];
        int np = (int32_t)st.range(4, 12u);
        int32_t ox = (int32_t)st.range(0, 300u) - 150, oz = (int32_t)st.range(0, 300u) - 150;
        for (int i = 0; i < np; i++) {
            pts2[i][0] = ox + (int32_t)st.range(0, 160u) - 80;
            pts2[i][1] = oz + (int32_t)st.range(0, 160u) - 80;
        }
        for (int i = 0; i < np; i++)      // insertion sort by x then z
            for (int j = i + 1; j < np; j++)
                if (pts2[j][0] < pts2[i][0] || (pts2[j][0] == pts2[i][0] && pts2[j][1] < pts2[i][1])) {
                    int32_t t0 = pts2[i][0], t1 = pts2[i][1];
                    pts2[i][0] = pts2[j][0]; pts2[i][1] = pts2[j][1];
                    pts2[j][0] = t0; pts2[j][1] = t1;
                }
        int32_t hx[16], hz[16]; int hn = 0;
        for (int i = 0; i < np; i++) {    // lower chain
            while (hn >= 2 &&
                   (long long)(hx[hn-1]-hx[hn-2])*(pts2[i][1]-hz[hn-2]) -
                   (long long)(hz[hn-1]-hz[hn-2])*(pts2[i][0]-hx[hn-2]) <= 0) hn--;
            hx[hn] = pts2[i][0]; hz[hn] = pts2[i][1]; hn++;
        }
        for (int i = np - 2, t = hn + 1; i >= 0; i--) {   // upper chain
            while (hn >= t &&
                   (long long)(hx[hn-1]-hx[hn-2])*(pts2[i][1]-hz[hn-2]) -
                   (long long)(hz[hn-1]-hz[hn-2])*(pts2[i][0]-hx[hn-2]) <= 0) hn--;
            hx[hn] = pts2[i][0]; hz[hn] = pts2[i][1]; hn++;
        }
        if (hn > 1) hn--;                 // last point duplicates the first
        int n = hn > 12 ? 12 : hn;        // st.buf verts area holds 20 pairs anyway
        f->hullVertsCount = n;
        f->pHullWorldVerts = ws[k];
        for (int i = 0; i < n; i++) { ws[k][2*i] = (float)hx[i]; ws[k][2*i+1] = (float)hz[i]; }
        f->hullEdgeCount = n;
        for (int i = 0; i < n; i++) f->hullActiveEdges[i] = i;
        f->collSegWorldX0 = 0; f->collSegWorldZ0 = 0; f->collSegWorldX1 = 0; f->collSegWorldZ1 = 0;
    }
    int r = st.call<Fortress_IntersectHullEdgePairs_t>(f1, f2);
    st.ret(r);
}

typedef int (__attribute__((thiscall)) *Fortress_IntersectSegmentWithHull_t)(
    CFortress *, float, float, float, float, int32_t *, float *);
RE_SELFTEST(0x0049ab70, "Fortress_IntersectSegmentWithHull", 300)
{
    // thiscall fort (ECX), 4 floats, hexOut, pointOut, RET 0x18. The five
    // hex-grid globals at 0x005b745c/6c/74/88/8c are ZERO in the image (runtime
    // written), so this test SETS them (dyadic values: the [0x0053cedc]=32.0f
    // and [0x0053cec4]=2.51f chain terms stay representable and the ftol
    // truncations match exactly); [0x0053cec4]/[0x0053cedc] hold their image
    // constants already. Hull local verts dyadic too.
    CFortress *fort = (CFortress *)st.buf(0, sizeof(CFortress));
    st.fill(fort, sizeof(CFortress));
    // RANDOM integer convex hull (monotone chain, as in the a7c0 test above) +
    // random integer segment, after the fixed-square calibration passed
    // (original hexOut (29,123) == hand-checked chain + corner arms). The
    // single-point arm is fine here: the farthest search writes the CALLER's
    // pointOut buffer, never uninitialized frame slots.
    float *lv = (float *)st.buf(1, 20 * 2 * sizeof(float));
    st.fill(lv, 20 * 2 * sizeof(float));
    int32_t pts2[16][2];
    int np = (int32_t)st.range(4, 12u);
    int32_t ox = (int32_t)st.range(0, 200u) - 100, oz = (int32_t)st.range(0, 200u) - 100;
    for (int i = 0; i < np; i++) {
        pts2[i][0] = ox + (int32_t)st.range(0, 160u) - 80;
        pts2[i][1] = oz + (int32_t)st.range(0, 160u) - 80;
    }
    for (int i = 0; i < np; i++)
        for (int j = i + 1; j < np; j++)
            if (pts2[j][0] < pts2[i][0] || (pts2[j][0] == pts2[i][0] && pts2[j][1] < pts2[i][1])) {
                int32_t t0 = pts2[i][0], t1 = pts2[i][1];
                pts2[i][0] = pts2[j][0]; pts2[i][1] = pts2[j][1];
                pts2[j][0] = t0; pts2[j][1] = t1;
            }
    int32_t hx[16], hz[16]; int hn = 0;
    for (int i = 0; i < np; i++) {
        while (hn >= 2 &&
               (long long)(hx[hn-1]-hx[hn-2])*(pts2[i][1]-hz[hn-2]) -
               (long long)(hz[hn-1]-hz[hn-2])*(pts2[i][0]-hx[hn-2]) <= 0) hn--;
        hx[hn] = pts2[i][0]; hz[hn] = pts2[i][1]; hn++;
    }
    for (int i = np - 2, t = hn + 1; i >= 0; i--) {
        while (hn >= t &&
               (long long)(hx[hn-1]-hx[hn-2])*(pts2[i][1]-hz[hn-2]) -
               (long long)(hz[hn-1]-hz[hn-2])*(pts2[i][0]-hx[hn-2]) <= 0) hn--;
        hx[hn] = pts2[i][0]; hz[hn] = pts2[i][1]; hn++;
    }
    if (hn > 1) hn--;
    int n = hn > 12 ? 12 : hn;
    fort->hullVertsCount = n;
    fort->pHullLocalVerts = lv;
    for (int i = 0; i < n; i++) { lv[2*i] = (float)hx[i]; lv[2*i+1] = (float)hz[i]; }
    fort->hullEdgeCount = n;
    for (int i = 0; i < n; i++) fort->hullActiveEdges[i] = i;

    RE_GLOBAL(float, 0x005b745cu) = (float)((int32_t)st.range(0, 40u)) * 0.5f;   // cell span
    RE_GLOBAL(float, 0x005b746cu) = (float)((int32_t)st.range(1, 20u)) * 0.25f;  // x odd-row shift
    RE_GLOBAL(float, 0x005b7474u) = (float)((int32_t)st.range(1, 8u)) * 0.125f;  // corner threshold
    RE_GLOBAL(float, 0x005b7488u) = (float)((int32_t)st.range(1, 16u)) * 0.25f;  // hex row size
    RE_GLOBAL(float, 0x005b748cu) = (float)((int32_t)st.range(0, 60u) - 30) * 0.5f;

    int32_t *hexOut = (int32_t *)st.buf(2, 2 * sizeof(int32_t));
    float *pointOut = (float *)st.buf(3, 2 * sizeof(float));
    hexOut[0] = 0x5a5a5a5a; hexOut[1] = 0x5a5a5a5a;
    pointOut[0] = 0.0f; pointOut[1] = 0.0f;
    float ax = (float)((int32_t)st.range(0, 400u) - 200);
    float az = (float)((int32_t)st.range(0, 400u) - 200);
    float bx = ax + (float)((int32_t)st.range(1, 300u));
    float bz = az + (float)((int32_t)st.range(1, 300u));
    int r = st.call<Fortress_IntersectSegmentWithHull_t>(fort, ax, az, bx, bz, hexOut, pointOut);
    st.ret(r);
}

// 0x004a0ea0 WorldCollision_DestroyAllObjectsAndSectorMaps (I94 chunk 1,
// P082a_prep): NOT TESTABLE. It calls Mem_Free (0x00523220) 16x and
// CDynArray_Destroy (0x0040fbd0) on game-heap allocations, plus
// CObjectArray_DeleteAllObjects 0x004a36c0 and the REBUILT SceneVis_Destroy
// (scenevis.cpp:937) on uninitialised world globals. No test registered; the
// body was checked against decomp/strat_all.asm in full instead.
// 0x0049d3c0 CFortress_ApplyDamageToHexRecursive (I94 chunk 2, M082_reply):
// NOT TESTABLE. It calls CFortressComponent_ApplyDamage 0x00442e30,
// DestroyHexAndCheckCalving 0x0042e340 and DamageAttribution 0x0043ca70 on game
// state, recurses over the live hexFlags/hexGrid arrays and reaches the sound
// manager through the REBUILT callees. Body verified vs asm instead (see
// world.cpp section header). The two tilt functions below ARE self-testable.

// 0x0049d980 / 0x0049db60 are PURE arithmetic: no CALL at all, .rdata constants
// and the .data hex params 0x005b745c/6c/88 only (image 0.0f, so the harness
// seeds them to make the sqrt/divide arms real). The differential compare over
// NaN/Inf-able random bits catches the x87 pairings pinned by the machine replay
// (db60's scaled-arm store pairing - the first replay pass got it CROSSED and this
// test caught it; u80-raw vs v32-rounded dir pair in d980; the f32 maxTilt SLOT in
// d980 vs the 80-bit recompute in db60).
typedef void (__attribute__((thiscall)) *CFortress_ApplyImpactTiltImpulse_t)(
    CFortress *, const int32_t *, float, void *);
RE_SELFTEST(0x0049d980, "CFortress_ApplyImpactTiltImpulse", 400)
{
    CFortress *fort = (CFortress *)st.buf(0, sizeof(CFortress));
    st.fill(fort, sizeof(CFortress));        // flags/tilt224..230/field1c30 random (NaN/Inf arms too)
    int32_t *hex = (int32_t *)st.buf(1, 2 * sizeof(int32_t));
    hex[0] = (int32_t)st.range(0, 4000u) - 2000;   // never used as an index here, only arithmetic
    hex[1] = (int32_t)st.range(0, 4000u) - 2000;
    uint8_t *proj = (uint8_t *)st.buf(2, 0x300);
    st.fill(proj, 0x300);                          // +0x148 gate bits random
    void *pProj = (st.range(0, 2) == 0) ? (void *)NULL : (void *)proj;
    float dmg;
    uint32_t rawd = st.rand();
    if (st.range(0, 3) == 0) memcpy(&dmg, &rawd, 4);   // raw bits: NaN/Inf/huge damage arms
    else dmg = (float)((int32_t)st.range(0, 900u) - 250) * 0.5f;  // +-125..200: both sides of the 200.0f gate
    k_f_5b745c = (float)((int32_t)st.range(0, 40u) - 20) * 0.5f + 0.25f;
    k_f_5b746c = (float)((int32_t)st.range(0, 40u) - 20) * 0.5f + 0.25f;
    k_f_5b7488 = (float)((int32_t)st.range(0, 40u) - 20) * 0.5f + 0.25f;
    st.call<CFortress_ApplyImpactTiltImpulse_t>(fort, hex, dmg, pProj);
    // compared: whole fortress struct (the tilt writes), the hex buffer and the proj buffer
}

typedef void (__attribute__((thiscall)) *CFortress_DampImpactTilt_t)(CFortress *);
RE_SELFTEST(0x0049db60, "CFortress_DampImpactTilt", 500)
{
    CFortress *fort = (CFortress *)st.buf(0, sizeof(CFortress));
    st.fill(fort, sizeof(CFortress));        // tilt pair random: both arms + NaN
    st.call<CFortress_DampImpactTilt_t>(fort);
    // compared: whole fortress struct
}

// ============================================================================
// I94 chunk 3 (session 493): 0x0049dbf0 / 0x0049de60 / 0x0049dfa0 / 0x0049e130
// (src/game/world.cpp). All four SELF-TESTED with mock arenas:
//   comps: 4 x 0x640-byte CFortressComponent images (energy 0x558, hitFlag5e4,
//          shieldCapMult5e8, absorbing5e0, def 0x54c);
//   defs:  4 x 0x240-byte component-def images (WORD +0x48 type, BYTE +0x229
//          shield index 0..4 - the 0x0054921a table read_memory THIS session has
//          values 0,0,0,0,1 at stride 4, so idx 4 takes the type-1 arm);
//   pool:  holder dword -> CDynArray at +0x40 -> 8-byte entries at +0x60
//          {comp ptr, float minHeight};
//   MP / stats arms are inert (g_NetSession_574644 / g_GameStats_5bc4a8 are NULL
//   in the selftest process; the bodies guard on them exactly like the asm).
// ============================================================================

#include "../game/containers.h"   // CDynArray for the 0x0049dbf0 mock (I94 chunk 3)

static float st_float(re_st_ctx &st)
{   // mixed generator: 1/5 raw bit patterns (NaN/Inf/huge), else small signed value
    if (st.range(0, 4) == 0) { uint32_t r = st.rand(); float f; memcpy(&f, &r, 4); return f; }
    float v = (float)((int32_t)st.range(0, 1600u) - 800) * 0.125f;   // -100..+100
    return st.range(0, 1) ? v : -v;
}

typedef long double (__attribute__((thiscall)) *Fortress_AbsorbHitWithShieldProjectors_t)(
    CFortress *, const int32_t *, float, float, CProjectileOrEffect *, uint32_t *);
RE_SELFTEST(0x0049dbf0, "Fortress_AbsorbHitWithShieldProjectors", 500)
{
    CFortress *fort = (CFortress *)st.buf(0, sizeof(CFortress));     // zeroed: other cells NULL
    int32_t *hex = (int32_t *)st.buf(1, 8);
    uint8_t *pool = (uint8_t *)st.buf(2, 0x100);
    uint8_t *comps = (uint8_t *)st.buf(3, 4 * 0x640);
    uint8_t *defs = (uint8_t *)st.buf(4, 4 * 0x240);
    uint32_t *out = (uint32_t *)st.buf(5, 4);
    *out = 0xAAAAAAAAu;
    hex[0] = (int32_t)st.range(0, 31); hex[1] = (int32_t)st.range(0, 31);
    CDynArray *arr = (CDynArray *)(pool + 0x40);
    uint8_t *ents = pool + 0x60;
    *(void **)pool = (st.range(0, 5) == 0) ? (void *)NULL : (void *)arr;
    int32_t k = (int32_t)st.range(0, 4);
    if (st.range(0, 7) == 0) k = -(int32_t)st.range(1, 3);            // negative count (JLE) arm
    arr->pData = (st.range(0, 9) == 0) ? (void *)NULL : (void *)ents; // NULL-data arm (with k>0 this faults on both sides)
    arr->nCount = k;
    arr->nElemSize = 8;
    for (int i = 0; i < 4; ++i) {
        CFortressComponent *c = (CFortressComponent *)(comps + i * 0x640);
        c->def = (CComponentDef *)(defs + i * 0x240);
        *(int8_t *)(defs + i * 0x240 + 0x229) = (int8_t)st.range(0, 4);   // shield type 0..4 (4 -> table value 1)
        *(int16_t *)(defs + i * 0x240 + 0x48) = (int16_t)st.range(0, 9);
        c->hitFlag5e4 = (int32_t)st.range(0, 2);
        c->absorbing5e0 = 0x5E0A5E0;
        c->shieldCapMult5e8 = st_float(st);
        c->energy = st_float(st);
        *(void **)(ents + i * 8) = (st.range(0, 9) == 0) ? (void *)NULL : (void *)c; // NULL-entry fault arm
        *(float *)(ents + i * 8 + 4) = st_float(st);                // minHeight vs curZ
    }
    fort->flags1d7c = (st.range(0, 2) == 0) ? (uint32_t)st.rand()
                                            : (uint32_t)((st.range(0, 1) ? 0x400u : 0u) | (st.rand() & 0x000F0000u));
    fort->isActive = (int32_t)st.range(0, 1);
    fort->localizedShields1d88[hex[0]][hex[1]] = (st.range(0, 3) == 0) ? (void *)NULL : (void *)pool;
    const float dmg = st_float(st), curZ = st_float(st);
    long double r = st.call<Fortress_AbsorbHitWithShieldProjectors_t>(
        fort, hex, dmg, curZ, (CProjectileOrEffect *)NULL, out);
    st.ret_ld(r);
    // compared: fort buffer (shield writes + alert timer), pool, comps, defs, out, return
}

typedef void (__attribute__((thiscall)) *Fortress_AbsorbDamageWithDomeShields_t)(
    CFortress *, uint32_t, CProjectileOrEffect *, uint32_t *);
RE_SELFTEST(0x0049de60, "Fortress_AbsorbDamageWithDomeShields", 400)
{
    CFortress *fort = (CFortress *)st.buf(0, sizeof(CFortress));
    uint8_t *comps = (uint8_t *)st.buf(1, 4 * 0x640);
    uint8_t *defs = (uint8_t *)st.buf(2, 4 * 0x240);
    uint32_t *arr = (uint32_t *)st.buf(3, 4 * 4);
    uint32_t *out = (uint32_t *)st.buf(4, 4);
    *out = 0xDEADBEEFu;
    fort->isActive = (int32_t)st.range(0, 2);                        // 0 = remote arm (MP NULL -> no-op)
    fort->componentCount = (int32_t)st.range(0, 4);                  // incl. 0
    for (int i = 0; i < 4; ++i) {
        CFortressComponent *c = (CFortressComponent *)(comps + i * 0x640);
        arr[i] = (uint32_t)(uintptr_t)c;
        c->def = (CComponentDef *)(defs + i * 0x240);
        *(int16_t *)(defs + i * 0x240 + 0x48) = (int16_t)((st.range(0, 2) == 0) ? 6 : st.range(0, 9)); // type-6 hits
        c->energy = st_float(st);
    }
    fort->components3d90 = (CFortressComponent **)(uintptr_t)arr;
    g_NetEnergyScale_577928 = st_float(st);                     // per-generator drain scale (runtime global)
    g_NetEnergyTimerInit_57792c = st_float(st);                     // statusTimer source (x87_ftol incl. NaN arm)
    uint32_t dmgBits = st.rand();                                    // raw: NaN/Inf damage
    if (st.range(0, 2) != 0) { float d = (float)st.range(0, 400); memcpy(&dmgBits, &d, 4); }
    st.call<Fortress_AbsorbDamageWithDomeShields_t>(
        fort, dmgBits, (CProjectileOrEffect *)NULL, out);            // proj NEVER derefed (stats NULL-gated)
    // compared: fort (energy/field178/alert 0x170), comps, defs, arr, out
}

typedef int (__attribute__((fastcall)) *Math3D_IntersectLineWithSphereOrigin_t)(
    const float *, const float *, float, float *, float *);
RE_SELFTEST(0x0049dfa0, "Math3D_IntersectLineWithSphereOrigin", 600)
{
    float *a = (float *)st.buf(0, 12);
    float *b = (float *)st.buf(1, 12);
    float *o1 = (float *)st.buf(2, 12);
    float *o2 = (float *)st.buf(3, 12);
    for (int i = 0; i < 3; ++i) { a[i] = st_float(st); b[i] = st_float(st); }
    if (st.range(0, 3) == 0) { b[0] = a[0]; b[1] = a[1]; b[2] = a[2]; } // degenerate d=0 (a==0 arm)
    const float r = (st.range(0, 4) == 0) ? st_float(st) : (float)st.range(0, 400) * 0.25f;
    st.ret(st.call<Math3D_IntersectLineWithSphereOrigin_t>(a, b, r, o1, o2));
    // compared: the two out triples + the input buffers (unchanged) + return
}

typedef void (__attribute__((thiscall)) *Fortress_ClampProjectileHitToDomeShield_t)(
    CFortress *, CProjectileOrEffect *);
RE_SELFTEST(0x0049e130, "Fortress_ClampProjectileHitToDomeShield", 400)
{
    CFortress *fort = (CFortress *)st.buf(0, sizeof(CFortress));     // only posX/posZ/radius read
    uint8_t *proj = (uint8_t *)st.buf(1, 0x300);
    st.fill(proj, 0x300);
    for (int i = 0; i < 3; ++i) {
        *(float *)(proj + 0x16c + 4 * i) = st_float(st);
        *(float *)(proj + 0x1ec + 4 * i) = st_float(st);
    }
    fort->posX = st_float(st);
    fort->posZ = st_float(st);
    fort->radius = (st.range(0, 3) == 0) ? st_float(st) : (float)st.range(1, 500) * 0.25f;
    g_DefaultWeatherCamY_589a84 = st_float(st);                     // dome centre Y (weather cam)
    st.call<Fortress_ClampProjectileHitToDomeShield_t>(fort, (CProjectileOrEffect *)proj);
    // compared: proj (0x16c..0x174 clamp writes), fort buffer, g 0x00589a84
}

// 0x004a0690 WorldModel_PrecomputeLedgeCollision (I94 chunk 23, P082b_prep):
// NOT TESTABLE (STEP 1 accepted): it calls CModelInstance_RenderHierarchical
// 0x004d0dd0 (needs the live D3D device at 0x005fd48c), Modelmgr_AddRecord
// 0x004ce3b0 (live model-manager record state), releases dummy+0xd8 through a
// live vtable and Mem_Free's (0x00523220) two CRT-heap slots. No test
// registered; the body was verified against decomp/strat_all.asm IN FULL
// instead (see the world.cpp section header - incl. the second Mem_Free that
// reads dummy+0xf4, NOT +0xf8, because the 004a080d PUSH EAX is still on the
// stack when 004a0813 resolves its [ESP+0x110]).

// ---- I95 chunk 1 (M083_reply): differential tests for the 4 V083 candidates ----
// 0x004a28b0 CTerrainMeshNormalBuilder_ScalarDeletingDtor: NOT TESTABLE (frees
//   on the CRT heap via 0x00523220 - the harness cannot mirror heap frees, cf.
//   the 0x00476f70 note above; body verified vs asm IN FULL in world.cpp).
// RE_SELFTEST_SKIP(0x004a2200): calls the REBUILT hierarchical renderer
//   0x004d0dd0 on a live execute buffer / D3D device (the same reason
//   st_renderqueue.cpp:19 skips 0x004d0dd0 itself) and scribbles the shared
//   .data matrices 0x00558e08/0x00558e48; with vertexCount <= 0 the ORIGINAL
//   computes from uninitialised stack residue (SUB ESP,0x114, no init), which
//   the harness cannot seed identically. Body verified against the asm IN
//   FULL this session (see the world.cpp 0x004a2200 section: inspector
//   vtxCount is at +0x08 not +0x04 (004a2246 [ESP+0x58] = object+8), the
//   local "size" divisors are RAW maxes - min never subtracted, and the
//   WZ>WX gate compares the extended difference against WX ROUNDED to
//   float32 (FSTP/FCOMP [S+0x20] 004a24a7-0x004a24ad)).
// WorldPath pair: the world dir is the .bss global buffer g_ActiveWorldDirBuf
// (0x00589c40) - the whole .data/.bss is compared, so seeding it in the body is
// checked for free. out deliberately points 8 bytes INTO st.buf(0): the empty-
// dir gate reads out[-1] (004a1ec3/0x004a1f6d quirk, mirrored in both arms) -
// the guard page is after the buffer, so out[-1] stays mapped and zero-filled.
typedef void (__attribute__((fastcall)) *WorldPath_BuildWorldFilePath_t)(
    const char *, char *);
RE_SELFTEST(0x004a1e90, "WorldPath_BuildWorldFilePath", 400)
{
    char *dir = g_ActiveWorldDirBuf;                    // g_ActiveWorldDirBuf (world.cpp:1017)
    int dlen = (int)st.range(0, 5);
    for (int i = 0; i < dlen; ++i)
        dir[i] = (char)('a' + st.range(0, 2));
    dir[dlen] = '\0';
    if (dlen > 0 && st.range(0, 3) == 0) dir[dlen - 1] = '\\';    // gate taken / not taken
    char *mem = (char *)st.buf(0, 0x200);
    char *out = mem + 8;
    char *name = mem + 0x100;
    int nlen = (int)st.range(0, 8);
    for (int i = 0; i < nlen; ++i) name[i] = (char)('A' + st.range(0, 2));
    name[nlen] = '\0';
    st.call<WorldPath_BuildWorldFilePath_t>(name, out);
}

typedef void (__attribute__((fastcall)) *WorldPath_BuildMissionSpecificFilePath_t)(
    const char *, const char *, char *);
RE_SELFTEST(0x004a1f30, "WorldPath_BuildMissionSpecificFilePath", 400)
{
    char *dir = g_ActiveWorldDirBuf;
    int dlen = (int)st.range(0, 5);
    for (int i = 0; i < dlen; ++i)
        dir[i] = (char)('a' + st.range(0, 2));
    dir[dlen] = '\0';
    if (dlen > 0 && st.range(0, 3) == 0) dir[dlen - 1] = '\\';
    g_MissionNumber_574b30 = (int32_t)st.range(0, 99999); // g_MissionNumber_574b30 (itoa 004a2022)
    g_IsSinglePlayerCustom_574b34 = (int32_t)st.range(0, 1);     // g_IsSinglePlayerCustom_574b34
    g_IsMultiplayer_574b38 = (int32_t)st.range(0, 1);     // g_IsMultiplayer_574b38
    char *mem = (char *)st.buf(0, 0x200);
    char *out = mem + 8;
    char *prefix = mem + 0x100;
    int plen = (int)st.range(0, 6);
    for (int i = 0; i < plen; ++i) prefix[i] = (char)('A' + st.range(0, 2));
    prefix[plen] = '\0';
    prefix[plen + 1] = '\0';                                      // empty ext arm in the byte after
    const char *ext = (st.range(0, 1) == 0)
                          ? kStr_558d64   // ".sxm" (.rdata, same for both sides)
                          : prefix + plen + 1;
    st.call<WorldPath_BuildMissionSpecificFilePath_t>(prefix, ext, out);
}

typedef void *(__attribute__((fastcall)) *CDynArray_GetElementPtrOrNull_t)(
    int32_t, CDynArray *const *);
RE_SELFTEST(0x004a2060, "CDynArray_GetElementPtrOrNull", 600)
{
    uint8_t *mem = (uint8_t *)st.buf(0, 0x400);
    st.fill(mem, 0x400);
    CDynArray *hdr = (CDynArray *)(mem + 0x40);
    hdr->pData = (void *)(mem + 0x100);
    hdr->nCount = (int32_t)st.range(0, 8);
    hdr->nElemSize = (st.range(0, 1) == 0) ? 4 : 8;               // element still read as a DWORD
    CDynArray *slot = (st.range(0, 7) == 0) ? (CDynArray *)NULL : hdr;
    int32_t index;
    if (slot == NULL)
        index = (st.range(0, 3) == 0) ? -(int32_t)st.range(1, 5)  // NULL array + negative -> load-from-0 AV (004a207a)
                                      : (int32_t)st.range(0, 9);  // NULL array + index >= 0 -> NULL arm
    else if (st.range(0, 3) == 0)
        index = -(int32_t)st.range(1, 5);                         // element [count-1] arm (004a2083)
    else
        index = (int32_t)st.range(0, hdr->nCount + 1);            // in-range or NULL return (004a2071)
    st.ret(st.call<CDynArray_GetElementPtrOrNull_t>(index, &slot));
}

typedef void *(__attribute__((fastcall)) *CDynArray_GetElementPtrClamped_t)(
    int32_t, CDynArray *const *);
RE_SELFTEST(0x004a20b0, "CDynArray_GetElementPtrClamped", 600)
{
    uint8_t *mem = (uint8_t *)st.buf(0, 0x400);
    st.fill(mem, 0x400);
    CDynArray *hdr = (CDynArray *)(mem + 0x40);
    hdr->pData = (void *)(mem + 0x100);
    hdr->nCount = (int32_t)st.range(0, 8);
    hdr->nElemSize = (st.range(0, 1) == 0) ? 4 : 8;
    CDynArray *slot = (st.range(0, 9) == 0) ? (CDynArray *)NULL : hdr; // NULL -> load-from-0 AV (004a20b6)
    int32_t index = (st.range(0, 3) == 0) ? -(int32_t)st.range(0, 5)   // element [count-1] (004a20bf)
                                          : (int32_t)st.range(0, hdr->nCount); // in-range, or index==count -> AV (004a20d3)
    st.ret(st.call<CDynArray_GetElementPtrClamped_t>(index, &slot));
}

// 0x004a3700 CSectorMap_FindEntryOrInsertIndex (I95 chunk 3, M083_reply):
// PURE search - CDynArray* slot + 12-B entries are all st.buf memory at the
// same addresses on both sides (the returned entry pointer compares as the
// same value). Keys sorted by SIGNED order (CMP/JGE 004a3748), NULL-slot arm
// (004a3705-0x004a371a) and nCount==0 -> *pOut=0 included.
typedef void *(__attribute__((thiscall)) *CSectorMap_FindEntryOrInsertIndex_t)(
    CDynArray *const *, uint32_t, int32_t *);
RE_SELFTEST(0x004a3700, "CSectorMap_FindEntryOrInsertIndex", 400)
{
    uint8_t *mem = (uint8_t *)st.buf(0, 0x800);
    st.fill(mem, 0x800);
    CDynArray **slot = (CDynArray **)mem;               // 004a3700 MOV EAX,[ECX]
    CDynArray *hdr   = (CDynArray *)(mem + 0x10);
    uint32_t *keys   = (uint32_t *)(mem + 0x40);        // 12-B entries, key at +0
    int32_t n = (int32_t)st.range(0, 40);
    hdr->pData     = keys;                              // XOR-idiom arms below keep pData sane
    hdr->nCount    = n;
    hdr->nElemSize = 12;
    for (int32_t i = 0; i < n; i++)
        keys[i * 3] = st.rand();
    for (int32_t i = 1; i < n; i++) {                   // insertion sort, SIGNED keys
        uint32_t kv = keys[i * 3];
        int32_t j = i - 1;
        while (j >= 0 && (int32_t)keys[j * 3] > (int32_t)kv) {
            keys[(j + 1) * 3] = keys[j * 3];
            j--;
        }
        keys[(j + 1) * 3] = kv;
    }
    *slot = (st.range(0, 9) == 0) ? (CDynArray *)NULL : hdr;
    uint32_t key = (n != 0 && st.range(0, 1) == 0)
                       ? keys[st.range(0, n - 1) * 3]   // guaranteed hit
                       : st.rand();                     // random, usually miss
    int32_t outIdx = (int32_t)st.rand();                // poisoned; every path writes it
    void *r = st.call<CSectorMap_FindEntryOrInsertIndex_t>(slot, key, &outIdx);
    st.ret(r);
    st.ret(outIdx);
}

// ---------------------------------------------------------------------------
// T12 (session 507): the last 5 world.cpp candidates.
// ---------------------------------------------------------------------------

// 0x00477fb0 CHudManager_InvalidateAll: thiscall ECX=self, RET 0, size 34
// (asm 00477fb0..00477fd1 THIS session): exactly four stores, no reads -
// WORD +0x13e4=1, WORD +0x13e6=1, DWORD +0x11c4=0, DWORD +0x11c8=0. EAX
// ends 0 (XOR); return value not compared, the buffer carries the result.
typedef void (__attribute__((thiscall)) *StHudInvalidate_t)(void *);
RE_SELFTEST(0x00477fb0, "CHudManager_InvalidateAll", 200)
{
    uint8_t *hud = (uint8_t *)st.buf(0, 0x13e8);   // last written byte +0x13e7
    st.fill(hud, 0x13e8);
    st.call<StHudInvalidate_t>(hud);
}

// The three UI-tree node ctors share the pattern: base CUiTreeNode_ctor
// 0x0047f600 (already tested above: panel id [0x005b70f4], window slot
// [0x005b6e98+4*panelId], HUD dirty word via [0x005b6dfc]+0x13e6), then label
// strncpy 20 B, self+0x49=0, and label width via CBitmapFont_MeasureStringWidth
// 0x00471e10 with font idx MOVSX [[0x005b6e10]+0x16] (0..4: st_bitmap_font
// precedent, all table reads stay mapped at idx<=4 and any char).

// 0x00484d80 CUiWorldObjectNode_ctor: thiscall ECX=node(0x100 B) + stack
// (pObj, pParent, pInsertAfter), RET 0xc, returns self (asm THIS session):
// base ctor (push A3/A2), vtable 0x0053c920, self+0xfc = pObj (00484d9f) and
// pObj+0x10 = node back (00484da5), +0x2f=7; type dword [idx*0x1c + 0x58b194]
// == 3 (idx = pObj+0x154) -> +0x30=0xf, else team branch pObj+0x174 vs
// g_LocalTeam [0x005b9e70] -> +0x30=0xd/+0x32=1 or 0xe/+0x32=0 (+0x20=0 both,
// 00484dc9 before / 00484de4 unconditional-with-JNZ-path); label strncpy
// pObj+0x17c (20 B), empty first byte -> strncpy [idx*4 + 0x0058bc80] (both
// .data table slots seeded below); +0x49=0; width -> +0x35.
typedef void *(__attribute__((thiscall)) *StWorldObjNodeCtor_t)(void *, void *, void *, void *);
RE_SELFTEST(0x00484d80, "CUiWorldObjectNode_ctor", 300)
{
    uint8_t *node = (uint8_t *)st.buf(0, 0x100);
    st.fill(node, 0x100);
    uint8_t *obj = (uint8_t *)st.buf(1, 0x200);      // CEditorPlacedObject fake
    st.fill(obj, 0x200);
    uint8_t *nodes = (uint8_t *)st.buf(2, 3 * 0x100);
    st.fill(nodes, 3 * 0x100);
    uint8_t *hud = (uint8_t *)st.buf(3, 0x13e8);
    st.fill(hud, 0x13e8);
    uint8_t *layout = (uint8_t *)st.buf(4, 0x20);    // HudLayoutConfig fake
    st.fill(layout, 0x20);
    // M144-5 (review row): half the cases use 0x80..0x84, i.e. a NEGATIVE (int8_t)
    // index - 00484e45 is `MOVSX ECX,byte ptr [ECX+0x16]` (strat_all.asm 172053),
    // so a wrong (unsigned) read at the C site passes a different ECX to
    // 0x00471e10 and the width differs. The callee's slot arithmetic
    // (00471e2d-3c, EDI*8+0x5b4348, no deref of the loaded value) stays mapped
    // and deterministic for these small negatives.
    layout[0x16] = (uint8_t)(st.range(0, 1) ? st.range(0, 4) : st.range(0x80, 0x84));
    if (st.range(0, 1) == 0) obj[0x17c] = 0;         // arm the empty-label fallback
    char *nameBuf = (char *)st.buf(5, 0x28);         // fallback type-name string
    st.fill(nameBuf, 0x28);
    nameBuf[0x10] = '\0';

    int32_t idx = (int32_t)st.range(0, 7);           // pObj->record154 (seeded)
    *(uint32_t *)(obj + 0x154) = (uint32_t)idx;      // type/name table indices
    *(uint32_t *)(obj + 0x174) = st.rand();
    RE_GLOBAL(uint32_t, 0x0058b194 + (uintptr_t)idx * 0x1c) =
        st.range(0, 1) ? 3u : st.range(4, 0xffu);    // g_WorldModelEntries[].type
    RE_GLOBAL(uint32_t, 0x0058bc80 + (uintptr_t)idx * 4) =
        (uint32_t)(uintptr_t)nameBuf;                // g_apszWorldObjectTypeNames
    uint32_t localTeam = st.range(0, 1) ? *(uint32_t *)(obj + 0x174) : st.range(0x100, 0xffff);
    g_LocalTeam = localTeam;     // g_LocalTeam

    int32_t panelId = (int32_t)st.range(0, 3);
    g_nCurTreePanelId_5b70f4 = panelId;
    RE_GLOBAL(uint32_t, 0x005b6e98 + panelId * 4) = st.rand();
    g_HudState_5b6dfc = hud;             // CHudManager
    g_pHudLayout_5b6e10 = layout;          // g_pHudLayout

    // Seed the slots CUiTreeNode_ctor dereferences when linking: parent+0x0c
    // (m_pFirstChild, 0047f636) and insertAfter+0x08 (m_pNextSibling, 0047f61d)
    // - random bytes there faulted (st_world CUiTreeNode_ctor test precedent).
    void *other = (void *)nodes;
    *(void **)(nodes + 0x100 + 0x0c) = (st.range(0, 1) != 0) ? other : NULL;
    *(void **)(nodes + 2 * 0x100 + 0x08) = (st.range(0, 1) != 0) ? other : NULL;
    void *parent = (st.range(0, 2) != 0) ? (void *)(nodes + 0x100) : NULL;
    void *insAfter = (st.range(0, 2) != 0) ? (void *)(nodes + 2 * 0x100) : NULL;
    st.ret(st.call<StWorldObjNodeCtor_t>(node, obj, parent, insAfter));
}

// 0x004856e0 CUiCategoryFolderNode_ctor: thiscall ECX=node + 5 stack args
// (A1 bPlayerFort, A2 category BYTE, A3 team DWORD, A4 parent, A5 insertAfter),
// RET 0x14, returns self (asm THIS session): base ctor 004856ec-ed (A4 parent,
// A5 insertAfter); AL=A2 low (004856f5 [ESP+0x10] at ESP=entry-8 -> entry+8)
// -> +0x2f, first label = strncpy [[MOVSX A2]*4 + 0x00549288] (slot seeded);
// +0x2f==7: +0x20=0x37, discriminator is entry+0xc = A3 team ([ESP+0x14] at
// ESP=entry-8, 00485722 - NOT A5): team 6 -> FLOATSTONE 0x005582e4, team 5 ->
// FRIENDLY GROUND 0x005583c0, else ENEMY GROUND 0x005583b0 + +0x30=3.
// cat!=7: A1!=0 -> +0x20=0x3f, +0x31=1 else +0x20=0x37 (00485777-8c);
// +0x30=0xa; +0x49=0; width -> +0x35; vtable 0x0053c990.
typedef void *(__attribute__((thiscall)) *StFolderNodeCtor_t)(void *, void *, void *, void *, void *, void *);
RE_SELFTEST(0x004856e0, "CUiCategoryFolderNode_ctor", 300)
{
    uint8_t *node = (uint8_t *)st.buf(0, 0x100);
    st.fill(node, 0x100);
    uint8_t *nodes = (uint8_t *)st.buf(1, 3 * 0x100);
    st.fill(nodes, 3 * 0x100);
    uint8_t *hud = (uint8_t *)st.buf(2, 0x13e8);
    st.fill(hud, 0x13e8);
    uint8_t *layout = (uint8_t *)st.buf(3, 0x20);
    st.fill(layout, 0x20);
    layout[0x16] = (uint8_t)st.range(0, 4);
    char *catName = (char *)st.buf(4, 0x28);
    st.fill(catName, 0x28);
    catName[0x10] = '\0';

    int32_t cat = (st.range(0, 3) == 0) ? 7 : (int32_t)st.range(0, 9);
    RE_GLOBAL(uint32_t, 0x00549288 + (uintptr_t)cat * 4) =
        (uint32_t)(uintptr_t)catName;                // category-name table slot
    int32_t panelId = (int32_t)st.range(0, 3);
    g_nCurTreePanelId_5b70f4 = panelId;
    RE_GLOBAL(uint32_t, 0x005b6e98 + panelId * 4) = st.rand();
    g_HudState_5b6dfc = hud;
    g_pHudLayout_5b6e10 = layout;

    // Link slots the base ctor dereferences (see the other two node tests).
    void *other = (void *)nodes;
    *(void **)(nodes + 0x100 + 0x0c) = (st.range(0, 1) != 0) ? other : NULL;
    *(void **)(nodes + 2 * 0x100 + 0x08) = (st.range(0, 1) != 0) ? other : NULL;

    void *flag = (st.range(0, 2) != 0) ? (void *)(nodes) : NULL;          // A1
    int32_t team = (int32_t)st.range(5, 7);                               // A3
    void *parent = (st.range(0, 2) != 0) ? (void *)(nodes + 0x100) : NULL;// A4
    void *insAfter = (st.range(0, 2) != 0) ? (void *)(nodes + 2 * 0x100) : NULL; // A5
    st.ret(st.call<StFolderNodeCtor_t>(node, flag, (void *)(uintptr_t)cat,
                                       (void *)(uintptr_t)team, parent, insAfter));
}

// 0x004858c0 CUiBuildUnitNode_ctor: thiscall ECX=node + (iDef, parent,
// insertAfter), RET 0xc, returns self (asm THIS session): base ctor
// 004858cc-cd (parent A2, insertAfter A3); self+0xfc = iDef (004858e4);
// entry stride 0x268: byte [iDef*0x268 + 0x005769c6] & 7 -> +0x2f,
// dword [iDef*0x268 + 0x00576988] -> label strncpy (slot seeded); +0x20=0x23,
// +0x30=0xb, +0x31=+0x32=1, +0x49=0; width -> +0x35; vtable 0x0053ca00.
typedef void *(__attribute__((thiscall)) *StBuildUnitNodeCtor_t)(void *, void *, void *, void *);
RE_SELFTEST(0x004858c0, "CUiBuildUnitNode_ctor", 300)
{
    uint8_t *node = (uint8_t *)st.buf(0, 0x100);
    st.fill(node, 0x100);
    uint8_t *nodes = (uint8_t *)st.buf(1, 3 * 0x100);
    st.fill(nodes, 3 * 0x100);
    uint8_t *hud = (uint8_t *)st.buf(2, 0x13e8);
    st.fill(hud, 0x13e8);
    uint8_t *layout = (uint8_t *)st.buf(3, 0x20);
    st.fill(layout, 0x20);
    layout[0x16] = (uint8_t)st.range(0, 4);
    char *unitName = (char *)st.buf(4, 0x28);
    st.fill(unitName, 0x28);
    unitName[0x10] = '\0';

    uint32_t iDef = st.range(0, 9);
    RE_GLOBAL(uint8_t, 0x005769c6 + (uintptr_t)iDef * 0x268) = (uint8_t)st.rand();
    RE_GLOBAL(uint32_t, 0x00576988 + (uintptr_t)iDef * 0x268) =
        (uint32_t)(uintptr_t)unitName;
    int32_t panelId = (int32_t)st.range(0, 3);
    g_nCurTreePanelId_5b70f4 = panelId;
    RE_GLOBAL(uint32_t, 0x005b6e98 + panelId * 4) = st.rand();
    g_HudState_5b6dfc = hud;
    g_pHudLayout_5b6e10 = layout;

    // Seed the slots CUiTreeNode_ctor dereferences when linking: parent+0x0c
    // (m_pFirstChild, 0047f636) and insertAfter+0x08 (m_pNextSibling, 0047f61d)
    // - random bytes there faulted (st_world CUiTreeNode_ctor test precedent).
    void *other = (void *)nodes;
    *(void **)(nodes + 0x100 + 0x0c) = (st.range(0, 1) != 0) ? other : NULL;
    *(void **)(nodes + 2 * 0x100 + 0x08) = (st.range(0, 1) != 0) ? other : NULL;
    void *parent = (st.range(0, 2) != 0) ? (void *)(nodes + 0x100) : NULL;
    void *insAfter = (st.range(0, 2) != 0) ? (void *)(nodes + 2 * 0x100) : NULL;
    st.ret(st.call<StBuildUnitNodeCtor_t>(node, (void *)(uintptr_t)iDef, parent, insAfter));
}

// 0x004a1130 CDynArray_Clear: thiscall ECX=self, plain RET (asm THIS session
// 004a1130..004a1161): NULL self -> return (004a1134 JZ); if [+0x14] bZeroInit:
// zero [+0x00] for u32([+0x08] nElemSize * [+0x04] nCount) bytes (004a113d-41
// IMUL, REP STOSD 004a114f + STOSB 004a1157); then [+0x04]=0 (004a115a).
// pData kept inside buf(1) (elem,count <= 8 -> <= 64 B) or NULL
// only when the product is 0 (0-length memset of NULL does not fault).
typedef void (__attribute__((thiscall)) *StDynArrayClear_t)(void *);
RE_SELFTEST(0x004a1130, "CDynArray_Clear", 400)
{
    uint8_t *arr = (uint8_t *)st.buf(0, 0x18);       // CDynArray head used here
    st.fill(arr, 0x18);
    uint8_t *data = (uint8_t *)st.buf(1, 128);
    st.fill(data, 128);
    uint32_t elem = st.range(0, 8), count = st.range(0, 8);
    *(uint32_t *)(arr + 0x04) = count;
    *(uint32_t *)(arr + 0x08) = elem;
    *(uint32_t *)(arr + 0x14) = st.range(0, 1);
    *(uint32_t *)(arr + 0x00) =
        (elem * count == 0 && st.range(0, 1) == 0) ? 0u : (uint32_t)(uintptr_t)data;
    if (st.range(0, 7) == 0)
        st.call<StDynArrayClear_t>((void *)NULL);
    else
        st.call<StDynArrayClear_t>(arr);
}

// ============================================================================
// Session 380 - 136h chunk 1/2: 0x0045ac50, 0x0045b5c0, 0x00477910.
// (Chunk 2 adds 0x004837a0/0x00483db0 + the SKIP notes for 0x00459f40,
//  0x00477d20 and 0x0047f7d0.)
// ============================================================================

// 0x0045ac50 WorldNav_BuildAllPairsShortestPaths: __cdecl(void) (SUB ESP,0xa4 +
// 4 pushes + RET; the tail at 0x0045ad37 restores and c3 - body in the 136h
// pack). Phase A counts the layer-1 list from [0x0058adc4] (0045ac50 MOV
// EAX,[0x0058adc4], walk 0045ac67 MOV EAX,[EAX]); frees the three nav globals
// via 0x00523220 and NULLs them (0045ac88..0045acbb); n==0 returns (0045acbb
// JZ 0x0045b32d); n==1 zeroes hop[0]/dist[0] and returns (0045ad22..41).
// ARMING (M145-45 updated): the obstacle list g_pObstacleList_5b7540 is a
// CDynArray {+0 ptr array, +4 count, +8 stride} (0045ae7c MOV EDX,[0x5b7540],
// 0045aeb2 MOV ECX,[EDX+4], 0045aedf MOV EAX,[EDX+8]); elements are POINTERS
// (0045aee7 MOV EAX,[EAX]) to obstacle objects: +0x28 collision obj (0045aeed
// TEST ECX,ECX / JZ 0045b05b = pass-through leg), +0xb0..+0xe8 the 4x3 world-
// to-obstacle transform (0045aef4..0045b044, x87-verified in the review row).
// Slot call 0045b048-4a: MOV EAX,[ECX]; CALL [EAX+0x18] with 3 pushed args
// (&local_64, &local_58, local_c) and NO caller ADD ESP -> callee pops (stdcall
// stub). A non-zero return breaks the scan -> bVar18 false -> candidate gets no
// edge (0045b059 JNZ 0045b068); all-zero -> edge with SQRT weight.
// Fixture below: half the cases install the list (count 0..2: coll-mock object
// with vtable slot 6 = StObs_Los stub logging the transformed points, and a
// +0x28=NULL pass-through); the other half keep it NULL (count 0 -> every
// candidate accepted, the 136h behaviour). Layer-1 objects need only
// +0x00 next, +0x14 x, +0x1c z (0045ad87/8b, 0045adcf..de).
// M145-45: the StObs_Los stub logs pA/pB (the 0045aef4-0x45b044 transform, the
// block the review row says is only asm-verified) and returns a pinned 0/1.
// OUTPUTS live in three FRESH heap blocks (0045accf/ace2/acf7 CALL 0x00523420)
// and each side re-creates the SmartHeap engine (Q52: the per-side .data reset
// wipes it), so the raw pointer globals are ignored and the body COPIES the
// n*n hop bytes / n*n dist floats / n obj pointers into a comparable st.buf
// after the call - that is what catches phase B/C/D differences.
// Case count 16 (Q52/Q53 heap diet): every n>=2 case allocates 3 blocks and
// leaks one engine arena per side.
// M145-45: mock collision-object LOS stub for the obstacle slot
// CALL [*(obs+0x28) + 0x18] (0045b048-4a): MSVC thiscall (ECX = collision obj,
// 3 stack args, callee pops RET 0xC). Logs the two transformed points built by
// 0045aef4..0045b044 so a transform divergence in the body under test shows up,
// and returns a pinned 0 (all clear -> edge) / non-zero (blocked -> no edge).
static uint32_t *g_stObs_log;
static uint32_t  g_stObs_cnt;
static uint32_t  g_stObs_ret;
static int32_t __attribute__((thiscall)) StObs_Los(void *self, const float *pA,
                                                   const float *pB, uint32_t *out)
{
    (void)self;
    if (g_stObs_log && g_stObs_cnt + 8 <= 0x800 / 4) {
        float f;
        for (int i = 0; i < 3; ++i) {
            f = pA[i];
            memcpy(&g_stObs_log[g_stObs_cnt++], &f, 4);
        }
        for (int i = 0; i < 3; ++i) {
            f = pB[i];
            memcpy(&g_stObs_log[g_stObs_cnt++], &f, 4);
        }
        // the out slot is a stack address INSIDE the tested function's frame:
        // the two sides build different prologue frames, so the pointer value
        // is not comparable (first FAIL: 001af71c vs 001af6cc). Log 0 instead.
        g_stObs_log[g_stObs_cnt++] = 0;
        g_stObs_log[g_stObs_cnt++] = (uint32_t)g_stObs_ret;
    }
    if (out) { out[0] = 0; out[1] = 0; out[2] = 0; }
    return (int32_t)g_stObs_ret;
}

typedef void (__cdecl *StNavBuildAllPairs_t)(void);
RE_SELFTEST(0x0045ac50, "WorldNav_BuildAllPairsShortestPaths", 16)
{
    uint8_t *objs = (uint8_t *)st.buf(0, 12 * 0x20);      // stride 0x20 is OURS
    int32_t n = (int32_t)st.range(0, 10);
    for (int32_t i = 0; i < n; i++) {
        *(uint32_t *)(objs + i * 0x20) =
            (i + 1 < n) ? (uint32_t)(uintptr_t)(objs + (i + 1) * 0x20) : 0u;
        *(float *)(objs + i * 0x20 + 0x14) =
            (float)(int32_t)st.range(0, 4000) / 8.0f;     // [EAX+0x14]
        *(float *)(objs + i * 0x20 + 0x1c) =
            (float)(int32_t)st.range(0, 4000) / 8.0f;     // [EAX+0x1c]
    }
    g_EditorLayer1Head = (CEditorPlacedObject *)objs;     // 0x0058adc4

    // M145-45: obstacle-list fixture (was pinned NULL, so the blocker loop and
    // the 0045aef4..0045b044 x87 transform never ran). ob = st.buf(2):
    //   +0x000 CDynArray {+0 data=+0x100, +4 count, +8 stride=4}
    //   +0x100 element POINTERS [0]=+0x200, [1]=+0x400
    //   +0x200 obstacle A: +0x28 = collision obj +0x800, matrix +0xb0..+0xec
    //   +0x400 obstacle B: +0x28 = 0 (the 0045aeee JZ pass-through leg)
    //   +0x800 collision: [0] = vtable +0x900; +0x918 = StObs_Los (slot +0x18)
    uint8_t *ob = (uint8_t *)st.buf(2, 0x1000);           // zeroed fixture
    int32_t obsLeg = (int32_t)st.range(0, 3);             // 0 = NULL list (old)
    int32_t obsCount = (obsLeg == 0) ? 0 : (obsLeg == 2 ? 2 : 1);
    g_stObs_ret = st.range(0, 1);
    g_stObs_log = (uint32_t *)st.buf(3, 0x800);
    g_stObs_cnt = 0;
    if (obsLeg != 0) {
        *(uint32_t *)(ob + 0x000) = (uint32_t)(uintptr_t)(ob + 0x100);
        *(int32_t *)(ob + 0x004) = obsCount;
        *(int32_t *)(ob + 0x008) = 4;
        *(uint32_t *)(ob + 0x100) = (uint32_t)(uintptr_t)(ob + 0x200);
        *(uint32_t *)(ob + 0x104) = (uint32_t)(uintptr_t)(ob + 0x400);
        if (obsLeg == 1 || obsLeg == 2) {                 // obstacle A (stub LOS)
            *(uint32_t *)(ob + 0x228) = (uint32_t)(uintptr_t)(ob + 0x800);
            for (int i = 0; i < 12; ++i)                  // obs+0xb0..+0xdc matrix
                *(float *)(ob + 0x2b0 + i * 4) = (float)(int32_t)st.range(1, 16) / 8.0f;
            for (int i = 0; i < 3; ++i)                   // obs+0xe0..+0xec translate
                *(float *)(ob + 0x2e0 + i * 4) = (float)(int32_t)st.range(0, 64) / 4.0f;
        }
        if (obsLeg >= 2) *(uint32_t *)(ob + 0x428) = 0;   // B: pass-through
        *(uint32_t *)(ob + 0x800) = (uint32_t)(uintptr_t)(ob + 0x900);
        *(void **)(ob + 0x900 + 0x18) = (void *)&StObs_Los;
        g_pObstacleList_5b7540 = (CDynArray *)ob;
    } else {
        g_pObstacleList_5b7540 = NULL;
    }
    g_NavWaypointObjs_58a028 = NULL;                      // free(NULL) x3 path
    g_NavNextHop_58a018 = NULL;
    g_NavDistMatrix_58a0cc = NULL;
    g_DefaultWeatherCamY_589a84 =
        (float)(int32_t)((int32_t)st.range(0, 800) - 400) / 8.0f;       // 0045ac6e [0x00589a84]
    st.ignore(0x0056f920, 0x400);                         // SmartHeap engine (Q52)
    st.ignore(0x0058a018, 0x2e8);                         // the three fresh ptrs

    st.call<StNavBuildAllPairs_t>();

    int32_t got = g_NavCount_58be1c;                      // 0045ac73 = list len
    st.ret(got);
    uint8_t *log = (uint8_t *)st.buf(1, 4096);
    memset(log, 0, 4096);
    if (got >= 1 && got <= 12 && g_NavNextHop_58a018 && g_NavDistMatrix_58a0cc
        && g_NavWaypointObjs_58a028) {
        for (int32_t k = 0; k < got * got; k++)
            log[k] = g_NavNextHop_58a018[k];              // 0045b08b stores
        for (int32_t k = 0; k < got * got; k++)
            *(float *)(log + 256 + k * 4) = g_NavDistMatrix_58a0cc[k];
        for (int32_t k = 0; k < got; k++)                 // collection loop 0045ad0f
            *(uint32_t *)(log + 1280 + k * 4) =
                (uint32_t)(uintptr_t)g_NavWaypointObjs_58a028[k];
    }
}

// 0x0045b5c0 WorldEditor_RenderCursorNearestWaypoints: __cdecl(void). NULL
// g_NavNextHop gate (0045b5c0..cd); 9-slot insertion list of the nearest
// waypoints (0045b5fb MOV ECX,9 / 0045b60f STOSD -1; scan break test at
// 0045b658 FCOM + FNSTSW + TEST AH,0x1 = C0 set: break when d < near_d[pos] OR
// unordered, else pos++ until 9); shift-insert 0045b66d..97. Draw loop k=0..8:
// blocker array [0x005b7540] NULL -> count 0 (0045b6f2 XOR EBX) -> LOS loop
// skipped, "clear" arm 0045b89d (raw dword 1 into near_d slot, BL =
// g_uColor6_57695d); DrawLine slot [0x005b3ec4] is MSVC fastcall (ECX/EDX regs
// + 4 stack args, callee pops - CALL at 0045b8ea has no ADD ESP) with color =
// [E-0x88] (the LAST fdz dword from the insertion FST at 0045b63f) with BL
// patched in (0045b8c5/8c9); sprintf 0x00528320 "%d" into 0x005bbd60 (caller
// pops ADD ESP,0xc at 0045b909); DrawText slot [0x005b3fb0] fastcall with
// EDX = (draw_z+4) low byte patched (MOV DL,BL at 0x0045b92c AFTER the pushes:
// the stack copy keeps the unpatched y - St5b350 precedent logs it anyway).
// Stubs log every argument into a st.buf; same precedent as 0x0045b350/0x0045b960.
static uint32_t *g_st5bc0_log;
static uint32_t g_st5bc0_count;

static void __attribute__((fastcall)) St5bc0_DrawLine(
    int x0, int z0, int x1, int z1, int color, const void *tag)
{
    if (g_st5bc0_log && g_st5bc0_count + 6 <= 256) {
        g_st5bc0_log[g_st5bc0_count++] = (uint32_t)x0;
        g_st5bc0_log[g_st5bc0_count++] = (uint32_t)z0;
        g_st5bc0_log[g_st5bc0_count++] = (uint32_t)x1;
        g_st5bc0_log[g_st5bc0_count++] = (uint32_t)z1;
        g_st5bc0_log[g_st5bc0_count++] = (uint32_t)color;   // fdz bits + color byte
        g_st5bc0_log[g_st5bc0_count++] = (uint32_t)(uintptr_t)tag;
    }
}

static void __attribute__((fastcall)) St5bc0_RenderText(
    int one, int edxColor, int x, int z, const char *text, const void *tag)
{
    if (g_st5bc0_log && g_st5bc0_count + 6 <= 256) {
        uint32_t textHash = 0;
        if (text) {
            while (*text)
                textHash = textHash * 33u + (uint8_t)*text++;
        }
        g_st5bc0_log[g_st5bc0_count++] = (uint32_t)one;
        g_st5bc0_log[g_st5bc0_count++] = (uint32_t)edxColor;  // reg: patched byte
        g_st5bc0_log[g_st5bc0_count++] = (uint32_t)x;
        g_st5bc0_log[g_st5bc0_count++] = (uint32_t)z;         // stack: UNpatched
        g_st5bc0_log[g_st5bc0_count++] = textHash;
        g_st5bc0_log[g_st5bc0_count++] = (uint32_t)(uintptr_t)tag;
    }
}

// M145-35 (review 1126 blind row, TRUE: the old body kept [0x005b7540] NULL, so
// the blocker LOS loop 0045b6fe..0045b897 and its x87 transform 0045b729-0045b877
// had no coverage). Mock for collision-vtable slot 6: CALL [EAX+0x18] at 0045b87d
// with ECX = the collision object and stack {float a[3] = [E-0x6c], float b[3] =
// [E-0x60], void c[12] = [E-0xc]}, callee pops 3 (RET 0xc; no ADD ESP at the site).
// The stub logs the six FSTP-rounded transform dwords - that IS the x87 check.
static void *g_st5bc0_hitVtbl[7];
static uint32_t g_st5bc0_hitRet;
static uint32_t __attribute__((thiscall)) St5bc0_HitTest(
    void *self, float *a, float *b, void *c)
{
    (void)c;
    if (g_st5bc0_log && g_st5bc0_count + 8 <= 256) {
        g_st5bc0_log[g_st5bc0_count++] = 0x48495431u;  // "HIT1" marker
        g_st5bc0_log[g_st5bc0_count++] = (uint32_t)(uintptr_t)self;
        for (int i = 0; i < 3; i++) {
            uint32_t w; __builtin_memcpy(&w, &a[i], 4);
            g_st5bc0_log[g_st5bc0_count++] = w;
        }
        for (int i = 0; i < 3; i++) {
            uint32_t w; __builtin_memcpy(&w, &b[i], 4);
            g_st5bc0_log[g_st5bc0_count++] = w;
        }
    }
    return g_st5bc0_hitRet;                            // != 0 -> blocked (0045b882)
}

typedef void (__cdecl *StRenderCursorNearest_t)(void);
RE_SELFTEST(0x0045b5c0, "WorldEditor_RenderCursorNearestWaypoints", 200)
{
    if (st.range(0, 7) == 0) {            // gate arm: hop-table global NULL (0045b5cd)
        g_NavNextHop_58a018 = NULL;
        st.call<StRenderCursorNearest_t>();
        return;
    }
    uint8_t *hop = (uint8_t *)st.buf(0, 16 * 16);   // only the NULL test reads it
    StNavObject **ptrs = (StNavObject **)st.buf(1, 16 * sizeof(StNavObject *));
    uint8_t *objs = (uint8_t *)st.buf(2, 16 * sizeof(StNavObject));
    g_st5bc0_log = (uint32_t *)st.buf(3, 256 * sizeof(uint32_t));
    g_st5bc0_count = 0;
    st.fill(objs, 16 * sizeof(StNavObject));
    int32_t n = (int32_t)st.range(0, 14);            // > 9 exercises overflow/drop
    for (int32_t i = 0; i < 16; i++)
        ptrs[i] = (StNavObject *)(objs + i * sizeof(StNavObject));
    for (int32_t i = 0; i < n; i++) {
        uint8_t *o = objs + i * sizeof(StNavObject);
        *(float *)(o + 0x14) = (float)(int32_t)st.range(0, 2000) / 8.0f;  // [EAX+0x14]
        *(float *)(o + 0x1c) = (float)(int32_t)st.range(0, 2000) / 8.0f;  // [EAX+0x1c]
        *(int32_t *)(o + 0x38) = (int32_t)st.range(0, 640);               // draw x
        *(int32_t *)(o + 0x3c) = (int32_t)st.range(0, 480);               // draw z
    }
    // n may exceed the pointer table only up to 16: ptrs beyond n are never read
    // (loop bound EBX = g_NavCount).
    g_NavNextHop_58a018 = hop;                       // non-NULL only
    g_NavWaypointObjs_58a028 = (CEditorPlacedObject **)ptrs;
    g_NavCount_58be1c = (st.range(0, 9) == 0) ? -(int32_t)st.range(1, 5) : n;
    g_WE_CursorWorld_58be20[0] = (float)(int32_t)st.range(0, 2000) / 8.0f; // [0x0058be20]
    g_CursorZ = (float)(int32_t)st.range(0, 2000) / 8.0f;                  // [0x0058be28]
    g_DefaultWeatherCamY_589a84 = (float)(int32_t)((int32_t)st.range(0, 800) - 400) / 8.0f;
    g_uColor6_57695d = (uint8_t)st.range(1, 250);     // clear-LOS color byte
    g_uColor5_57695f = (uint8_t)st.range(1, 250);     // blocked color (not reached)
    g_CursorX_5b7874 = (int32_t)st.range(0, 640);
    g_CursorY_5b7878 = (int32_t)st.range(0, 480);
    // M145-35: arm the blocker array. CDynArray view: [hdr+0]=data (element =
    // obstacle POINTER, 0045b71c MOV EAX,[EAX]), [hdr+4]=count, [hdr+8]=stride.
    // obsArm 0 keeps the old NULL "clear" arm; 1 = count 0 (0045b6f8 JLE, ESI==EBX
    // -> clear); 2 = 1..2 obstacles (obstacle 0 has [obj+0x28]==NULL -> skip,
    // obstacle 1 goes through the vtable stub); 3 = NEGATIVE count: JLE skips the
    // loop but CMP ESI,EBX is NOT equal at 0045b89d -> BLOCKED tail 0045b8b1/b17
    // (color5, dword 0) without any slot-6 call.
    int obsArm = (int)st.range(0, 3);
    uint8_t *obArr = (uint8_t *)st.buf(4, 0x18);
    uint32_t *obPtrs = (uint32_t *)st.buf(5, 3 * 4);
    uint8_t *obObjs = (uint8_t *)st.buf(6, 3 * 0x100);
    uint8_t *obCol = (uint8_t *)st.buf(7, 3 * 0x10);
    st.fill(obArr, 0x18);
    st.fill(obObjs, 3 * 0x100);
    for (int i = 0; i < 7; i++) g_st5bc0_hitVtbl[i] = (void *)&St5bc0_HitTest;
    for (int i = 0; i < 3; i++) {
        uint8_t *o = obObjs + i * 0x100;
        *(uint32_t *)(o + 0x28) = (obsArm == 2 && i == 0)
                                ? 0u : (uint32_t)(uintptr_t)(obCol + i * 0x10);
        *(uint32_t *)(obCol + i * 0x10) = (uint32_t)(uintptr_t)g_st5bc0_hitVtbl;
        for (int j = 0; j < 16; j++)   // +0xb0..0xef; only b0..e8 are read by x87
            *(float *)(o + 0xb0 + j * 4) = (float)(int32_t)st.range(0, 2000) / 8.0f;
        obPtrs[i] = (uint32_t)(uintptr_t)o;
    }
    g_st5bc0_hitRet = (st.index & 1) ? 1u : 0u;       // blocked / all-clear per case
    if (obsArm == 0) {
        g_pObstacleList_5b7540 = NULL;
    } else {
        *(uint32_t *)(obArr + 0x00) = (uint32_t)(uintptr_t)obPtrs;
        *(int32_t  *)(obArr + 0x04) = (obsArm == 1) ? 0
                                 : (obsArm == 3) ? -(int32_t)st.range(1, 2)
                                                 : (int32_t)st.range(1, 2);
        *(uint32_t *)(obArr + 0x08) = 4u;
        g_pObstacleList_5b7540 = (CDynArray *)obArr;
    }
    g_DrawLine = (DrawLineFn)St5bc0_DrawLine;
    g_pfnDrawText_5b3fb0 = (DrawText2DFn)St5bc0_RenderText;

    st.call<StRenderCursorNearest_t>();
    st.ret(g_st5bc0_count);
}

// 0x00477910 UnitDef_CountValidStatLines: __attribute__((fastcall)) ECX=unitDef,
// EDX=startIdx, plain RET (0047793a/00477974 c3). BL = 0xff terminator constant
// (OR BL,0xff at 00477916); listLen = bytes before 0xff in [0x00557150]
// (00477919..0047792e); startIdx >= listLen -> 0 (00477930 JL 3b); scan from
// [EDX+0x557150] calls 0x00477980 with (ECX=unitDef, EDX=MOVSX byte, stack
// 0x005bbd60, 0x005570f8 - RET 8) and counts non-zero returns (00477961 TEST
// EAX / JZ / INC EBP).
// The REAL fmt table at 0x005570f8 (22 dwords, ends exactly at 0x00557150)
// holds localized "%s" formats whose string args would be int values (fault
// risk, see the 0x00477980 test note), so the body OVERWRITES that .data
// region with its own "%d" table (same trick the 0x00477980 test used for the
// passed-in table, here it must patch the hardcoded global). statOrder bytes:
// ids 0..21 (the switch arms), 0x81..0xfe (MOVSX negative -> unsigned JA arm
// 00477982 -> return 1, no sprintf), 0x00..0x20 safe too; 0xff = terminator.
// Negative startIdx scans .data before the table (deterministic, both sides
// see the same reset bytes). Callee 0x00477980 + sprintf 0x00528320 are
// harness-safe (self-tested at :1868 / st_d3dapp.cpp:1680 precedents).
RE_SELFTEST(0x00477910, "UnitDef_CountValidStatLines", 200)
{
    uint8_t *def = (uint8_t *)st.buf(0, 0x268);
    st.fill(def, 0x268);
    // __ftol vs (int) agree only on clean magnitudes: /8 seeds (0x00477980 test)
    *(float *)(def + 0x0c) = (float)(int32_t)((int32_t)st.range(0, 1600) - 800) / 8.0f;
    *(float *)(def + 0x10) = (float)(int32_t)((int32_t)st.range(0, 1600) - 800) / 8.0f;
    *(float *)(def + 0x14) = (float)(int32_t)((int32_t)st.range(0, 1600) - 800) / 8.0f;
    *(float *)(def + 0x18) = (float)(int32_t)((int32_t)st.range(0, 1600) - 800) / 8.0f;
    *(float *)(def + 0x28) = (float)(int32_t)((int32_t)st.range(0, 1600) - 800) / 8.0f;
    char *fmts = (char *)st.buf(1, 0x48);   // 22 x 3 bytes -> 66 > 64 (guard page!)
    for (int i = 0; i < 22; ++i) {
        fmts[i * 3 + 0] = '%';
        fmts[i * 3 + 1] = 'd';
        fmts[i * 3 + 2] = 0;
    }
    // fmt table 0x005570f8 (22 dwords incl. the +0x40/+0x44 slots caseD_10/11
    // read at 00477ab0/00477ad6) -> all "%d".
    for (int i = 0; i < 22; ++i)
        RE_GLOBAL(uint32_t, 0x005570f8 + i * 4) = (uint32_t)(uintptr_t)&fmts[i * 3];
    // statOrder at 0x00557150: write the list + terminator. A negative
    // startIdx scans the fmt-table bytes before it (dwords of st.buf pointers,
    // deterministic after the per-side .data reset) and stops at so[len]=0xff.
    uint8_t *so = (uint8_t *)(uintptr_t)&g_unitStatOrder_557150;
    int32_t len = (int32_t)st.range(0, 16);
    for (int32_t i = 0; i < len; i++) {
        int32_t kind = (int32_t)st.range(0, 3);
        so[i] = (kind == 0) ? (uint8_t)st.range(0x81, 0xfe)
                            : (uint8_t)st.range(0, 21);
    }
    so[len] = 0xff;
    int32_t arm = (int32_t)st.range(0, 7);
    int32_t startIdx;
    if (arm == 0)
        startIdx = len + (int32_t)st.range(0, 4);      // >= listLen -> return 0
    else if (arm == 1)
        startIdx = -(int32_t)st.range(1, 3);           // negative (.data -1 stop)
    else
        startIdx = (len > 0) ? (int32_t)st.range(0, (uint32_t)(len - 1)) : 0;
    st.ret(st.call<int (__attribute__((fastcall)) *)(void *, int)>(def, startIdx));
}

// ---- 136h chunk 2/2: 0x004837a0, 0x00483db0 (tests) + SKIP notes ----

// 0x004837a0 CUiFortressNode_SelectNode: __attribute__((thiscall)) self + one
// stack arg RET 0x4 (c20400 at 0048380a); the arg is NEVER read (no [ESP]
// operand - 136h pack asm). Parent walk 004837a3..b1 ([+0x10] until NULL),
// root CALL [vftbl+0x48] with PUSH 1 (004837b5-b7; StUiTreeNode2 layout
// fixture from :3254 with its +0x48 DeselectAllRecursive slot), state OR
// 0x80 on [ESI+0x20] (004837ba-c0), fortress [+0xfc] -> coreComponent
// [fort+0xbc] -> selectionFlags OR AL,1 at [core+0x15c] (004837c3-df), then
// the button loop over g_pUIWindowRoot5 [+0x0c] stepping +0x08, each
// CALL [EDX+0x3c] ClearSelectionState (004837e5-fd), and
// g_nFortInspectSubmode_5b70ec = 0 (004837ff). All mocks; the vtable stubs
// log into the node buffers (StMock2 precedent).
static void __attribute__((thiscall)) St537a0_DeselectAll(StUiTreeNode2 *self, int32_t bForce)
{
    self->m_nLoggedX = (int32_t)(0x48480000u | (uint32_t)bForce); // +0x48 slot, PUSH 1
}
static void __attribute__((thiscall)) St537a0_ClearSel(StUiTreeNode2 *self)
{
    self->m_nLoggedX = (int32_t)0x3C3C0000u;                      // +0x3c slot
}

typedef void (__attribute__((thiscall)) *StFortNodeSelect_t)(void *, int32_t);
RE_SELFTEST(0x004837a0, "CUiFortressNode_SelectNode", 200)
{
    StUiTreeNodeVtable2 *vtbl =
        (StUiTreeNodeVtable2 *)st.buf(0, sizeof(StUiTreeNodeVtable2));
    memset(vtbl, 0, sizeof(StUiTreeNodeVtable2));
    vtbl->DeselectAllRecursive = &St537a0_DeselectAll;   // +0x48
    vtbl->ClearSelectionState = &St537a0_ClearSel;       // +0x3c

    // CUiFortressNode element = 0xfc base + the +0xfc fortress dword = stride
    // 0x100; StUiTreeNode2 itself is only 0xfc, so ALL fields are written by
    // byte offset (a typed nodes[i] would index 0xfc and miss the target).
    uint8_t *nb = (uint8_t *)st.buf(1, 4 * 0x100);
    st.fill(nb, 4 * 0x100);
    int32_t chain = (int32_t)st.range(0, 3);             // parent hops above self
    for (int32_t i = 0; i < 4; i++) {
        *(uint32_t *)(nb + i * 0x100 + 0x00) = (uint32_t)(uintptr_t)vtbl;   // vftable
        *(uint32_t *)(nb + i * 0x100 + 0x10) =                            // m_pParent
            (i < chain) ? (uint32_t)(uintptr_t)(nb + (i + 1) * 0x100) : 0u;
    }
    *(uint32_t *)(nb + 0x20) = st.rand();               // OR 0x80 at 004837bd
    // CUiFortressNode +0xfc fortress (004837c3 MOV ESI,[ESI+0xfc]);
    // fort must reach +0xbc (coreComponent, 004837cd MOV ESI,[ESI+0xbc]).
    uint8_t *fort = (uint8_t *)st.buf(2, 0x100);
    st.fill(fort, 0x100);
    uint8_t *core = (uint8_t *)st.buf(3, 0x164);
    st.fill(core, 0x164);
    *(uint32_t *)(nb + 0xfc) =
        (st.range(0, 3) == 0) ? 0u : (uint32_t)(uintptr_t)fort;
    *(uint32_t *)(fort + 0xbc) =
        (st.range(0, 3) == 0) ? 0u : (uint32_t)(uintptr_t)core;

    uint8_t *rootBtn = (uint8_t *)st.buf(4, 0x14);      // window root: +0x0c read
    memset(rootBtn, 0, 0x14);
    uint8_t *btns = (uint8_t *)st.buf(5, 4 * 0x14);     // +0x00 vtbl, +0x08 next
    memset(btns, 0, 4 * 0x14);
    int32_t nbtn = (int32_t)st.range(0, 3);
    *(uint32_t *)(rootBtn + 0x0c) = (nbtn > 0) ? (uint32_t)(uintptr_t)btns : 0u;
    for (int32_t i = 0; i < nbtn; i++) {
        *(uint32_t *)(btns + i * 0x14 + 0x00) = (uint32_t)(uintptr_t)vtbl;
        *(uint32_t *)(btns + i * 0x14 + 0x08) =
            (i + 1 < nbtn) ? (uint32_t)(uintptr_t)(btns + (i + 1) * 0x14) : 0u;
    }
    RE_GLOBAL(uint32_t, 0x005b6e8c) = (uint32_t)(uintptr_t)rootBtn;  // g_pUIWindowRoot5
    g_nFortInspectSubmode_5b70ec = (int32_t)st.rand();  // written 0 at 004837ff

    st.call<StFortNodeSelect_t>((void *)nb, (int32_t)st.range(0, 2));
}

// 0x00483db0 CUiBuildListRootNode_scalar_deleting_destructor: thiscall + flag
// RET 0x4 (c20400 at 00483df5). Body (136h pack asm 00483db0..00483df5): read
// fort = [ESI+0xfc]; store vftable 0x0053c7d0 at [ESI]; if fort: store NULL at
// fort+0x20 when [ESI+0x100] != 0 else fort+0x1c (00483dcd/00483dd2), and
// [ESI+0xfc]=0; CALL 0x0047f720 CUiTreeNode_dtor (asm THIS session: stores
// base vtable 0x0053c610, clears g_pActiveUiNode_5b6ed8 + the four 0x005b70a8
// .. selection globals when == self, unlinks +0x04/+0x08/+0x10, then the
// child loop CALL [child vtbl +0x00] PUSH 1 reloading [ESI+0x0c] - mock child
// dtors unlink themselves, StUiNodeDtor_t test :3181 arms g_HudState_5b6dfc
// for the final word store [+0x13e6]=1); TEST byte [ESP+4],1 -> free(self) via
// 0x00523220 -> heap-self arm uses the ST_MQ_MALLOC spelling 0x005230f0
// (st_d3dapp.cpp:3172), ~half the 16 cases (Q52/Q53 heap diet). Return EAX =
// self differs on the heap arm, so nothing is st.ret'ed.
// The children's +0x10 stays 0: on the heap-self arm the parent is this side's
// fresh malloc address, and writing it into the compared kids buffer would be
// NONDET (the runner caught exactly that on the first try). The stub unlinks
// through the pinned static instead.
static void *s_st5db0_self;
static void __attribute__((thiscall)) St5db0_ChildDtor(void *child, int32_t flag)
{
    uint8_t *c = (uint8_t *)child;
    *(uint32_t *)(c + 0x18) = 0xD7C00000u | (uint32_t)flag;      // log PUSH 1
    if (s_st5db0_self)
        *(uint32_t *)((uint8_t *)s_st5db0_self + 0x0c) = *(uint32_t *)(c + 0x08);
}

// Same spellings as st_d3dapp.cpp:3172 (separate TU; the names do not clash).
#define ST_MQ_MALLOC ((void *(*)(uint32_t))(uintptr_t)0x005230f0)
#define ST_MQ_FREE   ((void (*)(void *))(uintptr_t)0x00523220)

typedef void (__attribute__((thiscall)) *StBlrDelDtor_t)(void *, uint32_t);
RE_SELFTEST(0x00483db0, "CUiBuildListRootNode_scalar_deleting_destructor", 16)
{
    uint32_t flags = st.range(0, 1) | (st.range(0, 1) << 8);     // bit0 frees; noise byte
    uint8_t *self = NULL;
    if (flags & 1) {
        self = (uint8_t *)ST_MQ_MALLOC(0x104);                   // 0x005230f0 (s3172)
        if (self == NULL) { st.ret(0xABCDu); return; }
        st.ignore(0x0056f920, 0x400);                            // SmartHeap (Q52)
    } else {
        self = (uint8_t *)st.buf(0, 0x104);
    }
    st.fill(self, 0x104);
    s_st5db0_self = self;

    uint8_t *rel = (uint8_t *)st.buf(1, 3 * 0x14);               // prev/next/parent mocks
    memset(rel, 0, 3 * 0x14);
    *(uint32_t *)(self + 0x04) = (st.range(0, 2) == 0) ? 0u : (uint32_t)(uintptr_t)rel;
    *(uint32_t *)(self + 0x08) =
        (st.range(0, 2) == 0) ? 0u : (uint32_t)(uintptr_t)(rel + 0x14);
    *(uint32_t *)(self + 0x10) =
        (st.range(0, 2) == 0) ? 0u : (uint32_t)(uintptr_t)(rel + 0x28);

    StUiTreeNodeVtable2 *chvtbl =
        (StUiTreeNodeVtable2 *)st.buf(2, sizeof(StUiTreeNodeVtable2));
    memset(chvtbl, 0, sizeof(StUiTreeNodeVtable2));
    chvtbl->unk_00[0] = (void *)&St5db0_ChildDtor;              // +0x00 ScalarDeletingDtor
    uint8_t *kids = (uint8_t *)st.buf(3, 3 * 0x104);
    memset(kids, 0, 3 * 0x104);
    int32_t nk = (int32_t)st.range(0, 3);
    for (int32_t i = 0; i < nk; i++) {
        *(uint32_t *)(kids + i * 0x104 + 0x00) = (uint32_t)(uintptr_t)chvtbl;
        *(uint32_t *)(kids + i * 0x104 + 0x08) =
            (i + 1 < nk) ? (uint32_t)(uintptr_t)(kids + (i + 1) * 0x104) : 0u;
        // +0x10 stays 0 (memset): the stub unlinks via s_st5db0_self.
    }
    *(uint32_t *)(self + 0x0c) = (nk > 0) ? (uint32_t)(uintptr_t)kids : 0u;

    uint8_t *fort = (uint8_t *)st.buf(4, 0x24);
    st.fill(fort, 0x24);                                        // +0x1c/+0x20 cleared
    *(uint32_t *)(self + 0xfc) = (st.range(0, 3) == 0) ? 0u : (uint32_t)(uintptr_t)fort;
    *(uint32_t *)(self + 0x100) = st.range(0, 2);               // 00483dc5 CMP [+0x100],0

    uint8_t *hud = (uint8_t *)st.buf(5, 0x13e8);
    st.fill(hud, 0x13e8);
    g_HudState_5b6dfc = (void *)hud;                            // 0047f7b0 deref
    void *alt = (st.range(0, 2) == 0) ? (void *)self : (st.range(0, 1) ? (void *)rel : NULL);
    g_pActiveUiNode_5b6ed8 = (CUIWindow *)alt;                  // alt==self -> cleared
    g_pSelUnitNode_5b70a8 = (uint8_t *)alt;
    g_pInspectFortNode_5b70ac = (uint8_t *)alt;
    g_pSelRepairNode_5b70b0 = (uint8_t *)alt;
    g_pInspectObjNode_5b70b4 = (uint8_t *)alt;

    st.call<StBlrDelDtor_t>((void *)self, flags);
}

// ---- 136h chunk 3: the five UI scalar deleting destructors (pack asm read) ----
// All five have ONE shape; the differences are the .rdata vtable constant stored at
// [self+0] and the +0xfc m_pObject unlink of CUiWorldObjectNode:
//   0x00484e60 CUiWorldObjectNode: EAX=[ESI+0xfc] (00484e65); MOV dword [ESI],0x0053c920
//     (c7 06 20c95300 at 00484e6b); CMP EAX,0 (00484e71) -> MOV [EAX+0x10],0 and
//     MOV [ESI+0xfc],0 (00484e75/00484e78); CALL 0x0047f720 (00484e80);
//     TEST byte [ESP+0x8],1 (00484e85) -> PUSH ESI / CALL 0x00523220 / ADD ESP,4
//     (00484e8c..92); MOV EAX,ESI; POP ESI; RET 0x4 (c20400 at 00484e98).
//   0x00485960 CUiBuildUnitNode:  MOV [ESI],0x0053ca00 (00485963), dtor 00485969,
//     TEST 0048596e, free 00485975-76, RET 0x4 at 00485981.
//   0x00485b20 CUiLandToolNode:   MOV [ESI],0x0053c760 (00485b23), dtor 00485b29,
//     TEST 00485b2e, free 00485b35-36, RET 0x4 at 00485b41.
//   0x00486000 CUiTargetJewelNode: MOV [ESI],0x0053ca70 (00486003), dtor 00486009,
//     TEST 0048600e, free 00486015-16, RET 0x4 at 00486021.
//   0x00486520 CUiHudButtonNode:  MOV [ESI],0x0053cae0 (00486523), dtor 00486529,
//     TEST 0048652e, free 00486535-36, RET 0x4 at 00486541.
// CUiTreeNode_dtor 0x0047f720 runs ORIGINAL on both sides (the test child installs
// no hooks): the session-380 fixture of the 0x00483db0 test above (child stub
// St5db0_ChildDtor + pinned s_st5db0_self) covers its vtable-store, the
// g_pActiveUiNode_5b6ed8/0x005b70a8..b4 "== self" clears, the +0x04/+0x08/+0x10
// unlink, the child loop CALL [child vtbl+0x00] PUSH 1 with the reload of
// [ESI+0x0c], and the g_HudState_5b6dfc +0x13e6 tail store. Nothing st.ret's EAX:
// on the heap arm it is this side's fresh malloc address (NONDET). ~4 of 16 cases
// take the flag&1 heap arm (Q52/Q53 heap diet).
static void StUiDelDtorBody(re_st_ctx &st, int32_t bWorldObj)
{
    int32_t heapArm = (st.range(0, 3) == 0);
    uint32_t flags = (uint32_t)heapArm | ((uint32_t)st.range(0, 1) << 8); // bit0 frees
    uint8_t *self = NULL;
    if (heapArm) {
        self = (uint8_t *)ST_MQ_MALLOC(0x104);                   // 0x005230f0
        if (self == NULL) { st.ret(0xABCDu); return; }
        st.ignore(0x0056f920, 0x400);                            // SmartHeap (Q52)
    } else {
        self = (uint8_t *)st.buf(0, 0x104);
    }
    st.fill(self, 0x104);
    s_st5db0_self = self;

    uint8_t *rel = (uint8_t *)st.buf(1, 3 * 0x14);               // prev/next/parent mocks
    memset(rel, 0, 3 * 0x14);
    *(uint32_t *)(self + 0x04) = (st.range(0, 2) == 0) ? 0u : (uint32_t)(uintptr_t)rel;
    *(uint32_t *)(self + 0x08) =
        (st.range(0, 2) == 0) ? 0u : (uint32_t)(uintptr_t)(rel + 0x14);
    *(uint32_t *)(self + 0x10) =
        (st.range(0, 2) == 0) ? 0u : (uint32_t)(uintptr_t)(rel + 0x28);

    StUiTreeNodeVtable2 *chvtbl =
        (StUiTreeNodeVtable2 *)st.buf(2, sizeof(StUiTreeNodeVtable2));
    memset(chvtbl, 0, sizeof(StUiTreeNodeVtable2));
    chvtbl->unk_00[0] = (void *)&St5db0_ChildDtor;              // +0x00 ScalarDeletingDtor
    uint8_t *kids = (uint8_t *)st.buf(3, 3 * 0x104);
    memset(kids, 0, 3 * 0x104);
    int32_t nk = (int32_t)st.range(0, 3);
    for (int32_t i = 0; i < nk; i++) {
        *(uint32_t *)(kids + i * 0x104 + 0x00) = (uint32_t)(uintptr_t)chvtbl;
        *(uint32_t *)(kids + i * 0x104 + 0x08) =
            (i + 1 < nk) ? (uint32_t)(uintptr_t)(kids + (i + 1) * 0x104) : 0u;
        // +0x10 stays 0 (memset): the stub unlinks via s_st5db0_self.
    }
    *(uint32_t *)(self + 0x0c) = (nk > 0) ? (uint32_t)(uintptr_t)kids : 0u;

    uint8_t *obj = (uint8_t *)st.buf(4, 0x14);                  // CEditorPlacedObject mock
    st.fill(obj, 0x14);                                         // +0x10 cleared at 00484e75
    *(uint32_t *)(self + 0xfc) =
        (bWorldObj && st.range(0, 3) != 0) ? (uint32_t)(uintptr_t)obj : 0u;

    uint8_t *hud = (uint8_t *)st.buf(5, 0x13e8);
    st.fill(hud, 0x13e8);
    g_HudState_5b6dfc = (void *)hud;                            // 0047f7b0 deref
    void *alt = (st.range(0, 2) == 0) ? (void *)self : (st.range(0, 1) ? (void *)rel : NULL);
    g_pActiveUiNode_5b6ed8 = (CUIWindow *)alt;                  // alt==self -> cleared
    g_pSelUnitNode_5b70a8 = (uint8_t *)alt;
    g_pInspectFortNode_5b70ac = (uint8_t *)alt;
    g_pSelRepairNode_5b70b0 = (uint8_t *)alt;
    g_pInspectObjNode_5b70b4 = (uint8_t *)alt;

    st.call<StBlrDelDtor_t>((void *)self, flags);
}

RE_SELFTEST(0x00484e60, "CUiWorldObjectNode_scalar_deleting_destructor", 16)
{
    StUiDelDtorBody(st, 1);   // the +0xfc m_pObject unlink (00484e65..78)
}

RE_SELFTEST(0x00485960, "CUiBuildUnitNode_scalar_deleting_destructor", 16)
{
    StUiDelDtorBody(st, 0);   // +0xfc stays random: this dtor never reads it
}

RE_SELFTEST(0x00485b20, "CUiLandToolNode_scalar_deleting_destructor", 16)
{
    StUiDelDtorBody(st, 0);
}

RE_SELFTEST(0x00486000, "CUiTargetJewelNode_scalar_deleting_destructor", 16)
{
    StUiDelDtorBody(st, 0);
}

RE_SELFTEST(0x00486520, "CUiHudButtonNode_scalar_deleting_destructor", 16)
{
    StUiDelDtorBody(st, 0);
}

// ---- 136h chunk 5 (session 382): 0x00487a10 + the UiTree teardown trio ----
// 0x00487a10 CUiInfoPanelButtonNode_scalar_deleting_destructor: same shape as the
// five above (pack asm read this session): PUSH ESI / MOV ESI,ECX /
// MOV dword [ESI],0x0053cb50 (c70650cb5300 at 00487a13) / CALL 0x0047f720
// (00487a19) / TEST byte [ESP+0x8],1 (00487a1e) -> PUSH ESI / CALL 0x00523220 /
// ADD ESP,4 (00487a25-2b) / MOV EAX,ESI / POP ESI / RET 0x4 (00487a2e-31).
// No +0xfc unlink (bWorldObj=0).
RE_SELFTEST(0x00487a10, "CUiInfoPanelButtonNode_scalar_deleting_destructor", 16)
{
    StUiDelDtorBody(st, 0);
}

// Vtable slot-0 stand-in for the indirect `MOV EAX,[obj]; PUSH 1; CALL [EAX]`
// teardown calls in UiTree_ShutdownAll/DestroyWorldAndBuildTrees: writes a marker
// into the node's own st.buf (compared). Compiled into the self-test DLL, so both
// sides run identical code (the harness installs no hooks). thiscall + one int
// arg = RET 4, matching the PUSH 1 / CALL [vtable+0x00] site.
static void __attribute__((thiscall)) StNodeDelStub(void *child, int32_t flag)
{
    *(uint32_t *)((uint8_t *)child + 0x10) = 0xD7E00000u | (uint32_t)flag;
}

// 0x004899a0 UiTree_InitMinimalTreesAndRadar (pack asm read). __cdecl, bare RET
// (00489ac4/00489acd). Side effects: g_apUIFonts[0]=0x005b3f98 and [1]=0x005b3ee8
// (004899a4/ae constants); TWO 0x3c-byte scrollbars via 0x00523420 (004899b8/
// 00489a13) initialized from g_pHudLayout_5b6e10 words +0x6a/+0x68/+0x6c and
// g_pUiLayoutData_5b1a5c word +0xe8, then CUiScrollBar_ClampAndRecalcThumb
// 0x0048ab60 (pure on self + the [g_HudState+0x13e6]=1 dirty store, decomp read
// this session - its two DIVs by [self+0xc] = the +0x6c copy, so +0x6c is pinned
// nonzero below); g_nCurHudTab/g_nPrevHudTab = (g_nHudScriptIndex<0) (00489a6a-
// 87 with the XOR/CMPEQ/JGE/MOV-EAX pair); five zero stores (00489a8c-aa4); the
// 0x30-byte radar via 0x00523420 + CRadarDisplay_Init 0x0048b890 (pure: writes
// self only, reads g_pUiLayoutData +0x1928/2a/30/32, decomp THIS session).
// The three node globals hold FRESH-ARENA heap addresses (NONDET across the Q52
// re-inits), so the three globals are st.ignore'd - what stays compared is the
// .data store set, which is the observable half of this function. 8 cases
// (every case allocs - Q52/Q53 heap diet).
RE_SELFTEST(0x004899a0, "UiTree_InitMinimalTreesAndRadar", 8)
{
    uint8_t *layout = (uint8_t *)st.buf(0, 0x80);        // HudLayoutConfig view
    st.fill(layout, 0x80);
    *(int16_t *)(layout + 0x6c) = (int16_t)st.range(1, 400);   // 0 => DIV 0 in 0x0048ab60
    g_pHudLayout_5b6e10 = layout;                        // 004899c8 MOV EAX,[0x5b6e10]
    uint8_t *ldata = (uint8_t *)st.buf(1, 0x1934);
    st.fill(ldata, 0x1934);
    g_pUiLayoutData_5b1a5c = ldata;                      // 004899dc +0xe8; 0x48b890 +0x1928..
    uint8_t *hud = (uint8_t *)st.buf(2, 0x13e8);
    st.fill(hud, 0x13e8);
    g_HudState_5b6dfc = hud;                             // 0x48ab60 [hud+0x13e6]=1
    g_nHudScriptIndex_5b6f58 =
        (st.range(0, 1) ? 1 : -1) * (int32_t)st.range(0, 0x7ffffffe);   // 00489a72 CMP
    st.ignore(0x005b6eb0, 4);                            // [00489a03] fresh heap ptr
    st.ignore(0x005b6eb8, 4);                            // [00489a5c]
    st.ignore(0x005b6ed0, 4);                            // [00489abd]
    st.ignore(0x0056f920, 0x400);                        // SmartHeap (Q52)
    st.call<void (*)()>();
}

// 0x00489ad0 UiTree_ShutdownAll (pack asm read). __cdecl, RET 00489c03.
// Free pair: 00489ad0-00489ae3 (scrollbar1 via 0x00523220) and 00489ae6-fb
// (scrollbar2), THEN each global NULLed interleaved with the NEXT root load
// (00489aeb/00489b04/...); eight vtable teardowns PUSH 1 / CALL [obj+0]:
// 00489b0e (g_uiBuildTree2), 00489b24 (g_uiBuildTree1), 00489b3a (root1),
// 00489b50 (root2), 00489b66 (root3), 00489b7c (root5), 00489b92
// (g_pUiButtonTreeNode_5b6f20), 00489ba8 (root4); radar 00489bae:
// CALL 0x00403f60 (bare RET, size 1) + Mem_Free; hud 00489bdd BYTE
// [g_HudState+0x11d4]=0; modal 00489bec/00489bf7 [+0xa0]=0, [+0xa4]=1.
// Scrollbar/radar pointers must be real heap (they are freed) or NULL (the arm
// skips the CALL entirely - 00489adb JZ); after the body they are NULL again,
// so those globals ARE comparable. The eight roots live in st.buf and take the
// StNodeDelStub vtable. Heap on ~half the cases (Q52 diet).
RE_SELFTEST(0x00489ad0, "UiTree_ShutdownAll", 12)
{
    uint8_t *nodes = (uint8_t *)st.buf(0, 8 * 0x40);
    memset(nodes, 0, 8 * 0x40);
    StUiTreeNodeVtable2 *vt =
        (StUiTreeNodeVtable2 *)st.buf(1, sizeof(StUiTreeNodeVtable2));
    memset(vt, 0, sizeof(StUiTreeNodeVtable2));
    vt->unk_00[0] = (void *)&StNodeDelStub;
    int32_t npick = (int32_t)st.range(0, 7);             // at least one root non-NULL
    for (int32_t i = 0; i < 8; i++) {
        *(uint32_t *)(nodes + i * 0x40) = (uint32_t)(uintptr_t)vt;
        *(uint32_t *)(nodes + i * 0x40 + 0x14) = st.range(0, 0xffffffff);
    }
    g_uiBuildTree2 = (npick == 0) ? (void *)(nodes + 0 * 0x40) : NULL;
    g_uiBuildTree1 = (npick == 1 || npick >= 6) ? (void *)(nodes + 1 * 0x40) : NULL;
    g_pUIWindowRoot1 = (CUIWindow *)((npick == 2) ? nodes + 2 * 0x40 : NULL);
    g_pUIWindowRoot2 = (CUIWindow *)((npick == 3) ? nodes + 3 * 0x40 : NULL);
    g_pUIWindowRoot3 = (CUIWindow *)((npick == 4) ? nodes + 4 * 0x40 : NULL);
    g_pUIWindowRoot5 = (CUIWindow *)((npick == 5) ? nodes + 5 * 0x40 : NULL);
    g_pUiButtonTreeNode_5b6f20 =
        (CUIWindow *)((npick == 6) ? nodes + 6 * 0x40 : NULL);
    g_pUIWindowRoot4 = (CUIWindow *)((npick == 7) ? nodes + 7 * 0x40 : NULL);

    uint8_t *sb1 = (st.range(0, 1)) ? (uint8_t *)ST_MQ_MALLOC(0x3c) : NULL;
    uint8_t *sb2 = (st.range(0, 1)) ? (uint8_t *)ST_MQ_MALLOC(0x3c) : NULL;
    uint8_t *radar = (st.range(0, 1)) ? (uint8_t *)ST_MQ_MALLOC(0x30) : NULL;
    if (sb1 || sb2 || radar) st.ignore(0x0056f920, 0x400);
    g_pUiScrollBarNode1_5b6eb0 = (CUIWindow *)sb1;
    g_pUiScrollBarNode2_5b6eb8 = (CUIWindow *)sb2;
    g_pFocusObj_5b6ed0 = radar;

    uint8_t *hud = (uint8_t *)st.buf(2, 0x13e8);
    st.fill(hud, 0x13e8);
    g_HudState_5b6dfc = hud;                             // 00489bdd [hud+0x11d4]=0
    uint8_t *mod = (uint8_t *)st.buf(3, 0xa8);
    st.fill(mod, 0xa8);
    g_pModal573bbc = (st.range(0, 1) ? (ModalGate573bbc *)mod : (ModalGate573bbc *)NULL);
    st.call<void (*)()>();
}

// 0x00489c10 UiTree_DestroyWorldAndBuildTrees (pack asm read): the same trio as
// the first three roots of 0x00489ad0, no frees at all (the dtors are stubs) -
// 00489c10-1e buildTree2, 00489c34-38 buildTree1, 00489c4e-52 root1, each
// PUSH 1 / CALL [obj+0], globals NULLed interleaved (00489c26/40/54), RET at
// 00489c5e. Zero heap: 12 cases.
RE_SELFTEST(0x00489c10, "UiTree_DestroyWorldAndBuildTrees", 12)
{
    uint8_t *nodes = (uint8_t *)st.buf(0, 3 * 0x40);
    memset(nodes, 0, 3 * 0x40);
    StUiTreeNodeVtable2 *vt =
        (StUiTreeNodeVtable2 *)st.buf(1, sizeof(StUiTreeNodeVtable2));
    memset(vt, 0, sizeof(StUiTreeNodeVtable2));
    vt->unk_00[0] = (void *)&StNodeDelStub;
    int32_t npick = (int32_t)st.range(0, 3);             // 3 = all NULL
    for (int32_t i = 0; i < 3; i++) {
        *(uint32_t *)(nodes + i * 0x40) = (uint32_t)(uintptr_t)vt;
        *(uint32_t *)(nodes + i * 0x40 + 0x14) = st.range(0, 0xffffffff);
    }
    g_uiBuildTree2 = (npick == 0 || npick == 3) ? (void *)(nodes + 0 * 0x40) : NULL;
    g_uiBuildTree1 = (npick == 1 || npick == 3) ? (void *)(nodes + 1 * 0x40) : NULL;
    g_pUIWindowRoot1 = (CUIWindow *)((npick == 2 || npick == 3) ? nodes + 2 * 0x40 : NULL);
    st.call<void (*)()>();
}

// 0x00491c30 CJumpgateObject_BuildDebugExecuteBuffers (pack asm read):
// thiscall ECX=this + 4 stack args, RET 0x10 (c21000 at 00491c8f). Loop
// 00491c4c-72: pillar i at this+0xa0 + i*0x114, count RE-READ from
// [this+0x4f0] at 00491c63, CALL 0x00499aa0 (Obb_EnsureDebugBuffer) with
// ECX=pillar - its fnctx decomp THIS session: if [pillar+0x110] != 0 it
// returns 1 WITHOUT reaching the D3D execute-buffer builder 0x00499b10, so
// the loop is mockable by pre-building the flag; pillars at/after the count
// keep +0x110 = 0 as an overshoot canary (a wrong bound would reach the D3D
// builder and fault on one side only). Tail 00491c75-87: same 4 args,
// ECX=this, CALL 0x00493530 (asm dump THIS session): it builds only when
// [self+0x68]==0 (guarded at 00493545 - set nonzero here) and then calls
// 0x00496bc0 only when [self+0x28] != 0 (00493564 - set 0 here), so both
// D3D sites are skipped; its RET 0x10/args match 0x00491c87.
RE_SELFTEST(0x00491c30, "CJumpgateObject_BuildDebugExecuteBuffers", 12)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x500);
    st.fill(self, 0x500);
    *(uint32_t *)(self + 0x68) = 0x1111u;                // 00493542 guard: nonzero -> no build
    *(uint32_t *)(self + 0x28) = 0u;                     // 00493564 guard: no 0x00496bc0
    uint32_t n = st.range(0, 3);
    *(uint32_t *)(self + 0x4f0) = n;
    for (uint32_t i = 0; i < 4; i++)                     // pillars +0xa0, stride 0x114
        *(uint32_t *)(self + 0xa0 + i * 0x114 + 0x110) =
            (i < n) ? 0x11223344u : 0u;                  // prebuilt / canary
    st.call<void (__attribute__((thiscall)) *)(void *, void *, void *, uint32_t, uint32_t)>(
        self, (void *)(uintptr_t)st.range(0, 3) ? (void *)st.buf(1, 0x10) : NULL,
        (void *)(uintptr_t)st.range(0, 3) ? (void *)st.buf(2, 0x10) : NULL,
        st.range(0, 0xffffffff), st.range(0, 0xffffffff));
}

// 0x00491d00 CJumpgateObject_RegisterNetEntityId (pack asm read): thiscall,
// RET 0x8 (c20800 at 0x00491d92). Early-out: EAX=[self+0x70] (game object,
// 00491d03), CMP [[EAX]+0x160], arg1 (00491d0c-12) -> XOR EAX / RET 0x8 on
// mismatch. Else [self+0x554] = netEntityId (00491d1f); g_NetSession_574644
// dereferenced at its FIRST dword (00491d2b - pin st.buf nonzero); pool =
// sess+0x38 (00491d30). Free-list pop 00491d51-55 when [pool]!=0 (pre-fill a
// st.buf node), else chunkSize 0 here -> JZ 0x00491d4d -> node NULL (the
// 0x0041ed20 grow path stays uncovered on purpose: it heap-allocates);
// node writes 00491d5b-5d: [node]=key, [node+4]=self; bucket = key & [pool+0x14]
// (00491d67) OR key % [pool+0xc] (DIV 00491d71, pinned nonzero); buckets array
// [pool+0x10] into st.buf (00491d74-87). Return value 1/0 st.ret'ed - all
// pointers are st.buf, so EAX is comparable.
RE_SELFTEST(0x00491d00, "CJumpgateObject_RegisterNetEntityId", 24)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x558);
    st.fill(self, 0x558);
    uint8_t *gameObj = (uint8_t *)st.buf(1, 0x164);
    st.fill(gameObj, 0x164);
    *(uint32_t *)(self + 0x70) = (uint32_t)(uintptr_t)gameObj;
    uint8_t *sess = (uint8_t *)st.buf(2, 0x60);          // CNetWorldSyncManager view
    memset(sess, 0, 0x60);
    sess[0] = (st.range(0, 2) == 0) ? 0 : 1;             // 00491d2b CMP [EAX],0
    *(uint32_t *)(sess + 0x3c) = 0;                      // chunkSize 0 -> never grow
    uint8_t *nodeBuf = (uint8_t *)st.buf(3, 0x10);
    memset(nodeBuf, 0, 0x10);
    *(uint32_t *)(sess + 0x38) =                        // pool freeHead (00491d36)
        (st.range(0, 2) == 0) ? 0u : (uint32_t)(uintptr_t)nodeBuf;
    *(uint32_t *)(sess + 0x38 + 0x14) = (st.range(0, 1)) ? 3u : 0u;  // bucket mask
    *(uint32_t *)(sess + 0x38 + 0x0c) = st.range(1, 8);              // DIV divisor (00491d71)
    uint8_t *buckets = (uint8_t *)st.buf(4, 8 * 4);
    memset(buckets, 0, 8 * 4);
    *(uint32_t *)(sess + 0x38 + 0x10) = (uint32_t)(uintptr_t)buckets;
    g_NetSession_574644 = (CNetWorldSyncManager *)sess;

    uint32_t target = st.range(0, 0x3ff);
    *(uint32_t *)(gameObj + 0x160) = (st.range(0, 2) == 0) ? target + 1u : target;
    uint32_t netId = st.range(0, 0x7fffffff);
    st.ret((uint32_t)st.call<int (__attribute__((thiscall)) *)(void *, int32_t, uint32_t)>(
        self, (int32_t)target, netId));
}

// 0x004930a0 CCollisionObject_ScalarDtor / 0x00493130 CCollisionObject_Dtor
// (pack asm read): the same body; 0x004930a0 adds TEST byte [E+4],1 ->
// Mem_Free(self) (00493117-1d) and MOV EAX,ESI / RET 0x4 (00493120-25),
// 0x00493130 ends bare RET at 004931a2. Both: hf = [self+0x28] read BEFORE
// MOV dword [self],0x0053cd78 (004930a8/00493138); hf != 0 ->
// PUSH 1 / CALL [[hf]+0x00] (RET 4) - StHfDtorStub marker makes the call
// observable; contour loop 004930c3-db / 00493153-6b frees the FIRST dword
// ([+0x00]) of each 0x28-byte contour, count RE-READ from [+0x40]; then
// unconditional Mem_Free([+0x3c]) (004930e1), [+0x3c]=0 / [+0x40]=0 AFTER
// the free (004930ec/004930f3 - the quirk), then free [+0x44] and [+0x48]
// (004930fb/0x00493107). Non-NULL [+0x3c/0x44/0x48] are heap so Mem_Free
// matches SmartHeap headers; NULL arms exercise free(NULL) (both sides, so
// a fault would be symmetric - the suite shows they do not). flag&1 self
// free takes an ST_MQ_MALLOC self (~1/4 cases, Q52 diet).
static void __attribute__((thiscall)) StHfDtorStub(void *hf, uint32_t flag)
{
    *(uint32_t *)((uint8_t *)hf + 0x08) = 0xD7F10000u | (flag & 0xffu);
}

static void StCollObjDtorBody(re_st_ctx &st, int32_t bFlagDtor)
{
    uint8_t *self;
    uint32_t flags = 0;
    if (bFlagDtor) {
        int32_t heapSelf = (st.range(0, 3) == 0);
        flags = (uint32_t)heapSelf | ((uint32_t)st.range(0, 1) << 8);
        if (heapSelf) {
            self = (uint8_t *)ST_MQ_MALLOC(0x60);
            if (self == NULL) { st.ret(0xABCDu); return; }
        } else {
            self = (uint8_t *)st.buf(0, 0x60);
        }
    } else {
        self = (uint8_t *)st.buf(0, 0x60);
    }
    st.fill(self, 0x60);
    *(uint32_t *)(self + 0x28) = 0u;
    uint8_t *hf = NULL;
    if (st.range(0, 1)) {
        hf = (uint8_t *)st.buf(1, 0x10);
        StUiTreeNodeVtable2 *vt =
            (StUiTreeNodeVtable2 *)st.buf(2, sizeof(StUiTreeNodeVtable2));
        memset(vt, 0, sizeof(StUiTreeNodeVtable2));
        vt->unk_00[0] = (void *)&StHfDtorStub;
        *(uint32_t *)(hf + 0x00) = (uint32_t)(uintptr_t)vt;   // CALL [[hf]+0] at 004930b2
        *(uint32_t *)(self + 0x28) = (uint32_t)(uintptr_t)hf;
    }
    uint32_t n = st.range(0, 3);
    *(uint32_t *)(self + 0x40) = n;
    if (n > 0) {
        uint8_t *arr = (uint8_t *)ST_MQ_MALLOC(n * 0x28);
        if (arr == NULL) { st.ret(0xABCDu); return; }
        *(uint32_t *)(self + 0x3c) = (uint32_t)(uintptr_t)arr;
        for (uint32_t k = 0; k < n; k++)
            *(uint32_t *)(arr + k * 0x28) =
                (k == 0) ? (uint32_t)(uintptr_t)ST_MQ_MALLOC(0x10) : 0u;
    } else {
        *(uint32_t *)(self + 0x3c) = 0u;                 // free(NULL) arm at 004930e1
    }
    // [+0x44]/[+0x48] stay NULL on purpose: the dtor only READS them into
    // ECX/EDX and frees them (004930e6/00493100, no null store - contrast
    // [+0x3c] at 004930ec), so a heap value here SURVIVES into the compared
    // self buffer: fresh-arena addresses differ between the Q52 re-inits and
    // the case flags NONDET (the runner caught exactly that). The
    // CALL 0x00523220 sites run on both sides with the NULL argument.
    *(uint32_t *)(self + 0x44) = 0u;
    *(uint32_t *)(self + 0x48) = 0u;
    st.ignore(0x0056f920, 0x400);                        // SmartHeap (Q52)
    if (bFlagDtor) {
        st.call<void (__attribute__((thiscall)) *)(void *, uint32_t)>(self, flags);
    } else {
        st.call<void (__attribute__((thiscall)) *)(void *)>(self);
    }
    // st.buf self keeps its final state comparable; heap-self returns a fresh
    // address (NONDET) so nothing is st.ret'ed, as in the StUiDelDtorBody family.
}

RE_SELFTEST(0x004930a0, "CCollisionObject_ScalarDtor", 16)
{
    StCollObjDtorBody(st, 1);
}

RE_SELFTEST(0x00493130, "CCollisionObject_Dtor", 16)
{
    StCollObjDtorBody(st, 0);
}

// 140z-V5b (session 544) --- 0x00476f70 CLbmImage_ScalarDeletingDtor (thiscall,
// RET 0x4 at 00476fe5; body re-read THIS session 00476f70..00476fe5). Mem_Free
// 0x00523220 of [+0x10] then [+0x0c]; zero [self]/[+0x04]/[+0x0c]/[+0x10];
// [+0x14] != 0 -> store 0 to [node+0x18] and RECURSE on self (00476fb4), same
// shape for [+0x18] (00476fcc). The body NEVER clears [ESI+0x14]/[ESI+0x18]
// itself, so a non-zero link recurses FOREVER in the 1998 code (latent bug;
// (in-game the links are 0 when this dtor runs). Those four blocks are ONLY
// reachable by ENTERING the recursion, so ~1/3 of the cases pin a heap node at
// +0x14 or +0x18: the recursion runs until the stack guard page faults, the same
// instruction on both sides (paired-fault arm, like the 1998-fseek arms in
// st_vfs.cpp), and every case that faults still COUNTS the entered blocks.
// flags&1 -> Mem_Free(self) (00476fd8): the heap-self recipe above (ST_MQ_MALLOC)
// arms it; the old "harness cannot mirror heap frees" skip is stale (the
// 0x00493130/0x004dc570 rows prove SmartHeap works in this process).
RE_SELFTEST(0x00476f70, "CLbmImage_ScalarDeletingDtor", 24)
{
    st.ignore(0x0056f920, 0x400);                    // SmartHeap records (Q52 diet)
    uint8_t *self = (uint8_t *)ST_MQ_MALLOC(0x20);
    st.ret(self != 0);
    if (self == NULL) return;
    memset(self, 0, 0x20);
    *(uint32_t *)(self + 0x0c) =
        (st.range(0, 1)) ? (uint32_t)(uintptr_t)ST_MQ_MALLOC(8) : 0u;   // freed
    *(uint32_t *)(self + 0x10) =
        (st.range(0, 1)) ? (uint32_t)(uintptr_t)ST_MQ_MALLOC(8) : 0u;   // freed
    switch ((int)(st.index % 3)) {                   // recursion arms (fault paired)
    case 0: *(uint32_t *)(self + 0x14) = (uint32_t)(uintptr_t)ST_MQ_MALLOC(0x20);
            break;
    case 1: *(uint32_t *)(self + 0x18) = (uint32_t)(uintptr_t)ST_MQ_MALLOC(0x20);
            break;
    default: break;
    }
    uint32_t flags = (uint32_t)st.range(0, 1);       // bit 0: delete self
    st.call<void (__attribute__((thiscall)) *)(void *, uint32_t)>(self, flags);
}

// 140z-V5b (session 544) --- 0x0048ec80 CJumpgateObject_ScalarDeletingDestructor
// (thiscall(self, flags), RET 0x4; asm 0048ec80..0048ecaf re-read THIS session):
// Mem_Free([self+0x74]) (heap block or free(NULL)), store vtable 0x0053ccc8,
// CALL base CCollisionObject_Dtor 0x00493130 (its own row is self-tested; the
// zeroed [+0x28]/[+0x3c]/[+0x40]/[+0x44]/[+0x48] keep that walk a no-op -
// hf = [+0x28] read BEFORE the vtable store), then flags&1 -> Mem_Free(self)
// (heap-self) and MOV EAX,ESI / RET 4. 3 blocks, both arms armed.
RE_SELFTEST(0x0048ec80, "CJumpgateObject_ScalarDeletingDestructor", 24)
{
    st.ignore(0x0056f920, 0x400);
    uint8_t *self = (uint8_t *)ST_MQ_MALLOC(0x80);
    st.ret(self != 0);
    if (self == NULL) return;
    memset(self, 0, 0x80);
    *(uint32_t *)(self + 0x74) =
        (st.range(0, 1)) ? (uint32_t)(uintptr_t)ST_MQ_MALLOC(0x10) : 0u;
    uint32_t flags = (uint32_t)st.range(0, 1);
    st.call<void (__attribute__((thiscall)) *)(void *, uint32_t)>(self, flags);
}

// NOT self-tested in this 136h chunk (bodies are in the chunk pack; callees
// probed THIS session). The three notes below keep the session-380 evidence;
// re-formatted to the `RE_SELFTEST_SKIP(0x<VA>):` shape headless_audit.py
// SKIP_RE (line 53) matches, so the audit counts them and they leave the blind set:
// RE_SELFTEST_SKIP(0x00459f40): EditorObject_CopyPropertyToSelectedObjects -
//   every mode 1..4 arm reaches CEditorPlacedObject_RebuildWorldCollisionAndTerrain
//   every mode 1..4 arm reaches CEditorPlacedObject_RebuildWorldCollisionAndTerrain
//   0x0044f5a0 (CALL 0045a016-18, ECX=ESI) - it rebuilds the placed object's
//   collision/terrain entries over the live world (I47 chunk-1 asm-verified
//   verdict, this file's header); mode 0 alone (the +0x44 dword copy at
//   00459f9b) cannot cover the switch, and the layer walk needs
//   WorldEditor_DoesLayerMatchFilter 0x00457980 state on top. No arm that
//   reaches modes 1..4 can avoid the collision rebuild.
// RE_SELFTEST_SKIP(0x00477d20): CHudManager_Destruct - 7-byte tail JMP =
//   MOV ECX,[ECX+0x13f8]; JMP 0x004f2370 (00477d20/26). Ghidra decomp of
//   FreeStringTableResource THIS session: it dereferences the argument at its
//   FIRST instruction (a NULL stringTablePtr faults on both sides = all-cases
//   BAD) and otherwise performs ONLY SmartHeap frees of the row/string chain
//   through 0x00523220 - no write lands in .data/.bss or an st.buf, so no
//   self-test of this body can produce a difference.
// RE_SELFTEST_SKIP(0x0047f7d0): CUiTreeNode_RebuildFortBuildTree - the child
//   loop is mockable and the g_nCurTreePanelId_5b70f4 store is visible, but
//   the function ALWAYS calls 0x00523420(0x104) and CUiBuildListRootNode_ctor
//   0x00483aa0 (0047f7f9..0047f815): the Ghidra decomp THIS session shows the
//   ctor derefs fortress +0x2a0/+0x1d74/+0x1d78 into global unit tables, scans
//   0x005769c5..0x005898f5 (stride 0x268) calling CUiBuildListRootNode_
//   InsertBuildableUnitSorted + CBitmapFont_MeasureStringWidth, and creates
//   four more heap nodes - the same "game heap alloc + real CUiXxxNode_ctor"
//   SKIP family as 0x0047f820/0x0047f900 (:3223).

// ============================================================================
// 136h chunk 6 (session 383): the CCollisionObject debug-D3D family,
// CTerrainCollisionObject_ScalarDeletingDtor and CHeightfieldGrid_
// CHeightfieldGrid_WriteHeaderToStream. All eight bodies sit in the pack's asm
// dumps (read THIS session); 0x00496bc0/0x00496bf0 were dumped with asm.py
// THIS session for the arms that call them.
// ============================================================================

// ---- 0x00493250 CCollisionObject_ForwardDamageToWorldEntity ----
// thiscall ECX=this, RET 0x8 (c20800 at 00493266): ECX=[this+0x38] (00493250),
// TEST/JZ (00493253-55); else EAX=[[worldEntity]] (0049325b), PUSH arg2
// (00493257 MOV EDX,[ESP+0x8] = slot E+0x8), PUSH arg1 (0049325e MOV EDX,
// [ESP+0x8] with the PUSH live = slot E+0x4), CALL [EAX+0xc] -> world-entity
// vtable SLOT INDEX 3. StCt_DamageStub (thiscall, 2 stack args = RET 8, like
// the site) writes a marker into the entity's st.buf and logs (hit,damage);
// [this+0x38]==0 covers the JZ arm. EAX after the call is the stub's (void)
// garbage - not recorded, same code runs on both sides.
static void __attribute__((thiscall)) StCt_DamageStub(void *ent, void *hit, uint32_t dmg)
{
    *(uint32_t *)((uint8_t *)ent + 0x10) = 0xD8D00000u | (dmg & 0xffffu);
    st_polar_put((uint32_t)(uintptr_t)hit);
    st_polar_put(dmg);
}
RE_SELFTEST(0x00493250, "CCollisionObject_ForwardDamageToWorldEntity", 240)
{
    st_polar_log = (uint32_t *)st.buf(3, ST_POLAR_CAP * 4);
    st_polar_n = 0;
    uint8_t *self = (uint8_t *)st.buf(0, 0x70);
    st.fill(self, 0x70);
    uint8_t *ent = (uint8_t *)st.buf(1, 0x20);
    st.fill(ent, 0x20);
    void **evt = (void **)st.buf(2, 0x100);
    memset(evt, 0, 0x100);
    evt[0x0c / 4] = (void *)&StCt_DamageStub;              // CALL [EAX+0xc]
    *(uint32_t *)ent = (uint32_t)(uintptr_t)evt;
    *(uint32_t *)(self + 0x38) =
        (st.range(0, 2) == 0) ? 0u : (uint32_t)(uintptr_t)ent;   // 00493255 JZ arm
    void *hitBuf = st.buf(4, 8);
    st.call<void (__attribute__((thiscall)) *)(void *, void *, uint32_t)>(
        self, (st.range(0, 3) == 0) ? (void *)NULL : hitBuf, st.rand());
    st.ret(st_polar_n);
}

// ---- 0x004965f0 CHeightfieldGrid_WriteHeaderToStream ----
// (pack asm read): thiscall ECX=hf + stream, RET 0x4 (0049683c; fail tail
// XOR EAX at 00496841). The 14 header dwords go out in asm offset order
// +0x08,0x10,0x14,0x0c,0x18,0x1c,0x20,0x24,0x28,0x2c,0x30,0x34,0x38,+0x3c;
// each value is copied to a frame slot (MOV [ESP+0x14]/[ESP+0x18]); the Write
// site is THISCALL: ECX=stream (00496603/00496636 MOV ECX,ESI) with only
// (&slot, 4, prev) pushed -> CALL [[stream]+0x2c], RET 0xc. prev = 1 for the first
// (004965fa PUSH 0x1) and the PREVIOUS Write result for writes 2..14
// (0049662a PUSH EBX etc); after every Write the original calls
// VFS_NotifyWrite 0x004de2c0 (fastcall ECX=stream, EDX=result, no RET bytes:
// 004de2c0 walks the 4 listener slots at 0x005e5d18..0x005e5d28 - NULLed here,
// so it is a pure no-op on both sides; the stream's filename is only read for
// a listener). Writes 1..13 are gated by CMP result,1 + JNZ (0049661c,
// 00496646, ..., 0049680f); the LAST (00496827 EAX->EDI) is instead checked
// CMP EDI,EBX at 00496832 - it must EQUAL the previous result, and the
// success return is MOV EAX,EBX (00496836) = 1.
// Note the count-arg quirk: the rebuild passes literal 1 while the asm pushes
// EBX; on every path that reaches the next Write EBX == 1 (its CMP just
// passed), so the two are observably equal - the mock logs `prev` anyway.
static int32_t st_ct_wFailAt, st_ct_wFailVal, st_ct_wCall;
static int32_t __attribute__((thiscall)) StCt_WriteStub(void *stream, const void *src,
                                                        uint32_t size, uint32_t prev)
{
    (void)stream;
    st_polar_put(size);
    st_polar_put(prev);
    st_polar_put(*(const uint32_t *)src);
    return (st_ct_wCall++ == st_ct_wFailAt) ? st_ct_wFailVal : 1;
}
RE_SELFTEST(0x004965f0, "CHeightfieldGrid_WriteHeaderToStream", 200)
{
    st_polar_log = (uint32_t *)st.buf(3, ST_POLAR_CAP * 4);
    st_polar_n = 0;
    st_ct_wCall = 0;                                   // DLL statics: reset per side
    st_ct_wFailAt = (int32_t)st.range(0, 15) - 1;      // -1/14 = never fail
    st_ct_wFailVal = (st_ct_wFailAt == 13 && st.range(0, 1)) ? 2 : 0;  // 2 = last-CMP arm
    uint8_t *hf = (uint8_t *)st.buf(0, 0x80);
    st.fill(hf, 0x80);
    uint8_t *stream = (uint8_t *)st.buf(1, 0x40);
    st.fill(stream, 0x40);
    void **svt = (void **)st.buf(2, 0x100);
    memset(svt, 0, 0x100);
    svt[0x2c / 4] = (void *)&StCt_WriteStub;           // CALL [[stream]+0x2c]
    *(uint32_t *)stream = (uint32_t)(uintptr_t)svt;
    for (int i = 0; i < 4; ++i)
        g_VFSWriteListeners_5e5d18[i] = NULL;          // 004de2c0 listener walk
    st.ret((uint32_t)st.call<int (__attribute__((thiscall)) *)(void *, void *)>(
        hf, stream));
    st.ret(st_polar_n);
}

// ---- 0x00493a80 CTerrainCollisionObject_ScalarDeletingDtor ----
// (pack asm read): thiscall ECX=self, flag BYTE read at E+4 (00493aec MOV AL,
// [ESP+0x14]; 00493af3 TEST AL,1 -> PUSH ESI / CALL 0x00523220 at 00493af8),
// RET 0x4 (00493b05; MOV EAX,ESI at 00493b00). Entry stores: MOV [self],
// 0x0053cda0 (00493a8a) BEFORE TEST [+0x40], [+0x28]=0 (00493a92), MOV [self],
// 0x0053cd78 (00493a99). Contour loop 00493aa3-ab: frees element +0x00
// (stride 0x28), count RE-READ from [+0x40] at 00493aaf; then Mem_Free([+0x3c])
// (00493ac1) with [+0x3c]=0 / [+0x40]=0 AFTER the free (00493acc/00493ad3),
// then free [+0x44] (load 00493ac6, CALL 00493adb) and [+0x48] (load
// 00493ae0, CALL 00493ae7) with NO null store - the same NONDET trap as
// StCollObjDtorBody (a fresh-arena address would SURVIVE in the compared self
// buffer), so [+0x44]/[+0x48] stay NULL and free(NULL) runs on both sides.
// Heap rules as in StCollObjDtorBody: the contour array and its element-0
// vertices are real game heap (they are freed), heap-self only with flag&1.
static void StTerrCollDtorBody(re_st_ctx &st, int32_t bFlagDtor)
{
    uint8_t *self;
    uint32_t flags = 0;
    if (bFlagDtor) {
        int32_t heapSelf = (st.range(0, 3) == 0);
        flags = (uint32_t)heapSelf | ((uint32_t)st.range(0, 1) << 8);
        if (heapSelf) {
            self = (uint8_t *)ST_MQ_MALLOC(0x70);
            if (self == NULL) { st.ret(0xABCDu); return; }
        } else {
            self = (uint8_t *)st.buf(0, 0x70);
        }
    } else {
        self = (uint8_t *)st.buf(0, 0x70);
    }
    st.fill(self, 0x70);
    uint32_t n = st.range(0, 3);
    *(uint32_t *)(self + 0x40) = n;
    if (n > 0) {
        uint8_t *arr = (uint8_t *)ST_MQ_MALLOC(n * 0x28);
        if (arr == NULL) { st.ret(0xABCDu); return; }
        *(uint32_t *)(self + 0x3c) = (uint32_t)(uintptr_t)arr;
        for (uint32_t k = 0; k < n; k++)
            *(uint32_t *)(arr + k * 0x28) =
                (k == 0) ? (uint32_t)(uintptr_t)ST_MQ_MALLOC(0x10) : 0u;
    } else {
        *(uint32_t *)(self + 0x3c) = 0u;               // free(NULL) arm 00493abd
    }
    *(uint32_t *)(self + 0x44) = 0u;                   // NONDEF trap: never freed-and-surviving
    *(uint32_t *)(self + 0x48) = 0u;
    *(uint32_t *)(self + 0x28) = 0u;                   // overwritten at 00493a92 anyway
    st.ignore(0x0056f920, 0x400);                      // SmartHeap (Q52)
    st.call<void (__attribute__((thiscall)) *)(void *, uint32_t)>(self, flags);
}

RE_SELFTEST(0x00493a80, "CTerrainCollisionObject_ScalarDeletingDtor", 16)
{
    StTerrCollDtorBody(st, 1);
}

// ============================================================================
// The contour-debug D3D family 0x004938d0 / 0x004939a0 / 0x004935e0 /
// 0x00493530 / 0x00493590 (pack asm read THIS session).
// Mock objects live in ONE arena buffer (slot 0) so every pointer stored into
// them is a fixed st address; the call log (tag + the exact dwords each site
// pushed/each struct the site built) lives in slot 1 and is compared.
// Sites: D3D device Execute [dev+0x20] (004935ab: PUSH 1,EBX,EAX,EDI ->
// stdcall RET 0x10), CreateExecuteBuffer [dev+0x18] (00493684: PUSH
// 0,&[self+0x68],&desc,pDev -> RET 0x10, result TESTed at 00493687);
// execute-buffer Lock [buf+0x10] (004936a1, RET 8, TESTed 004936a4),
// Unlock [buf+0x14] (00493875, RET 4, result IGNORED), SetExecData
// [buf+0x18] (004938b5, RET 8, result IGNORED); IDirect3D CreateMaterial
// [d3d+0x18] (004938e1: PUSH 0,0x5b73a4,pD3D -> RET 0xc, TESTed 004938e4);
// material SetMaterial [mat+0x10] (00493977/00493a56, RET 8, IGNORED) and
// GetHandle [mat+0x18] (0049398c: PUSH 0x5b73a8,pDev,mat -> RET 0xc,
// IGNORED). 0x00496bf0 (asm.py dump THIS session) adds [dev+0x40] (00496c15,
// RET 0xc, only when its arg3 != 0 - which 0x00493590 never passes: 004935bd
// PUSH 0x0) and calls [dev+0x20] again at 00496c26.
// ============================================================================
#define CT_ARENA 0x4000
#define CT_SELF 0x0000            // CCollisionObject view (fields +0x28,0x38,0x3c,0x40,0x68,0x6c)
#define CT_CONTOURS 0x100         // 4 CContourPolygon records, stride 0x28 (+0x00 verts, +0x04 nv)
#define CT_VERTS 0x200            // vertex floats (12 dwords)
#define CT_HF 0x400               // CHeightfieldGrid view (+0x54 buffer slot)
#define CT_OBJ_DEV 0x500
#define CT_OBJ_D3D 0x508
#define CT_OBJ_MAT 0x510
#define CT_OBJ_BUF 0x518
#define CT_VT_DEV 0x600
#define CT_VT_D3D 0x680
#define CT_VT_MAT 0x700
#define CT_VT_BUF 0x780
#define CT_DATA 0x1000            // the built execute-buffer window (0x1000 bytes)

// DLL statics read by the stubs: reset at the top of every body so both sides
// see the same values (the harness resets strat.exe's .data, not the DLL's).
static int32_t st_cm_matRet, st_cm_execBufRet, st_cm_lockRet, st_cm_execRet;
static uint32_t st_cm_handleVal;
static void *st_cm_mockBuf, *st_cm_mockMat;
static uint32_t st_cm_lpData;

// The mock vtable stubs. Each logs a tag plus the exact parameters the site
// passed, so a wrong slot, argument order or value shows as a log difference.
static int32_t __attribute__((stdcall)) StCm_CreateMaterial(void *d3d, void **matPP, uint32_t hints)
{
    st_polar_put(0xC0A01u); st_polar_put((uint32_t)(uintptr_t)d3d);
    st_polar_put((uint32_t)(uintptr_t)matPP); st_polar_put(hints);
    st_polar_put(*matPP ? 1u : 0u);
    *matPP = (void *)st_cm_mockMat;
    return st_cm_matRet;
}
static int32_t __attribute__((stdcall)) StCm_SetMaterial(void *mat, const uint32_t *pS)
{
    st_polar_put(0xC0A02u); st_polar_put((uint32_t)(uintptr_t)mat);
    for (int i = 0; i < 20; ++i) st_polar_put(pS[i]);   // the whole 0x50-byte record
    return 0;
}
static int32_t __attribute__((stdcall)) StCm_GetHandle(void *mat, void *dev, uint32_t *out)
{
    st_polar_put(0xC0A03u); st_polar_put((uint32_t)(uintptr_t)mat);
    st_polar_put((uint32_t)(uintptr_t)dev); st_polar_put((uint32_t)(uintptr_t)out);
    st_polar_put(*out);
    *out = st_cm_handleVal;
    return 0;
}
static int32_t __attribute__((stdcall)) StCm_CreateExecBuf(void *dev, D3DEXECUTEBUFFERDESC *d,
                                                           void **out, void *outer)
{
    st_polar_put(0xC0A04u); st_polar_put((uint32_t)(uintptr_t)dev);
    const uint32_t *raw = (const uint32_t *)d;
    for (int i = 0; i < 5; ++i) st_polar_put(raw[i]);   // dwSize, dwFlags, dwCaps, dwBufferSize, lpData
    st_polar_put((uint32_t)(uintptr_t)out);             // = &self+0x68
    st_polar_put((uint32_t)(uintptr_t)outer);
    *out = st_cm_mockBuf;
    return st_cm_execBufRet;
}
static int32_t __attribute__((stdcall)) StCm_Lock(void *buf, D3DEXECUTEBUFFERDESC *d)
{
    st_polar_put(0xC0A05u); st_polar_put((uint32_t)(uintptr_t)buf);
    const uint32_t *raw = (const uint32_t *)d;
    for (int i = 0; i < 5; ++i) st_polar_put(raw[i]);
    d->lpData = (void *)(uintptr_t)st_cm_lpData;
    return st_cm_lockRet;
}
static int32_t __attribute__((stdcall)) StCm_Unlock(void *buf)
{
    st_polar_put(0xC0A06u); st_polar_put((uint32_t)(uintptr_t)buf);
    return 0;
}
static int32_t __attribute__((stdcall)) StCm_SetExecData(void *buf, const uint32_t *e)
{
    st_polar_put(0xC0A07u); st_polar_put((uint32_t)(uintptr_t)buf);
    // The original zeroes 0x30 bytes of the record (00493878-83, 12 STOSDs) and
    // writes +0x00=0x30, +0x08=total, +0x0c=ins-data, +0x10=p+4-ins (00493896-
    // ad1); the rebuild's D3DEXECUTEDATA (d3dtypes.h:1209, dwSize, dwVertexOffset,
    // dwVertexCount, dwInstructionOffset, dwInstructionLength, dwHVertexOffset,
    // D3DSTATUS) is memset over its own sizeof - so only that many dwords are
    // defined on BOTH sides, and dwords above it (the original's extra zero
    // padding) are not logged.
    for (int i = 0; i < (int)sizeof(D3DEXECUTEDATA) / 4; ++i) st_polar_put(e[i]);
    return 0;
}
static int32_t __attribute__((stdcall)) StCm_Execute(void *dev, void *buf, uint32_t m, uint32_t flag)
{
    st_polar_put(0xC0A08u); st_polar_put((uint32_t)(uintptr_t)dev);
    st_polar_put((uint32_t)(uintptr_t)buf); st_polar_put(m); st_polar_put(flag);
    return st_cm_execRet;
}
static int32_t __attribute__((stdcall)) StCm_ExecuteStyle(void *dev, uint32_t x, uint32_t y)
{
    st_polar_put(0xC0A09u); st_polar_put((uint32_t)(uintptr_t)dev);
    st_polar_put(x); st_polar_put(y);
    return 0;
}

static void StCm_Init(re_st_ctx &st, uint8_t *A)
{
    st_polar_log = (uint32_t *)st.buf(1, ST_POLAR_CAP * 4);
    st_polar_n = 0;
    st_cm_matRet = st_cm_execBufRet = st_cm_lockRet = st_cm_execRet = 0;
    st_cm_handleVal = 0;
    memset(A, 0, CT_ARENA);
    void **vt;
    vt = (void **)(A + CT_VT_DEV);
    vt[0x18 / 4] = (void *)&StCm_CreateExecBuf;
    vt[0x20 / 4] = (void *)&StCm_Execute;
    vt[0x40 / 4] = (void *)&StCm_ExecuteStyle;
    vt = (void **)(A + CT_VT_D3D);
    vt[0x18 / 4] = (void *)&StCm_CreateMaterial;
    vt = (void **)(A + CT_VT_MAT);
    vt[0x10 / 4] = (void *)&StCm_SetMaterial;
    vt[0x18 / 4] = (void *)&StCm_GetHandle;
    vt = (void **)(A + CT_VT_BUF);
    vt[0x10 / 4] = (void *)&StCm_Lock;
    vt[0x14 / 4] = (void *)&StCm_Unlock;
    vt[0x18 / 4] = (void *)&StCm_SetExecData;
    *(void **)(A + CT_OBJ_DEV) = (void *)(A + CT_VT_DEV);
    *(void **)(A + CT_OBJ_D3D) = (void *)(A + CT_VT_D3D);
    *(void **)(A + CT_OBJ_MAT) = (void *)(A + CT_VT_MAT);
    *(void **)(A + CT_OBJ_BUF) = (void *)(A + CT_VT_BUF);
    st_cm_mockBuf = (void *)(A + CT_OBJ_BUF);
    st_cm_mockMat = (void *)(A + CT_OBJ_MAT);
    st_cm_lpData = (uint32_t)(uintptr_t)(A + CT_DATA);
}

// ---- 0x004938d0 CCollisionObject_CreateContourDebugMaterial ----
// thiscall ECX=self but ECX is NEVER used (004938d0-00493998: only [E+4] is
// read); RET 0x8 (004938ed fail / 00493998 ok). CreateMaterial writes the new
// material pointer INTO the global at 0x005b73a4, and the function reloads
// that global twice (0049390a, 0049397a) - the mock hands back the arena
// material object. The 0x50-byte material struct is zeroed with 20 STOSDs
// (004938f1-fc) then written: +0x00 = 0x50, +0x04..+0x10 = 0x3f800000
// (diffuse rgba), +0x14..+0x20 = 0x3f800000 (ambient rgba), +0x24..+0x2c = 0
// (004938fe-06, specular rgb), +0x30 = 1.0 (specular.a), +0x44 = 1.0 (power),
// +0x4c = 1 (ramp size); everything else stays 0. SetMaterial/GetHandle
// results are ignored; GetHandle's out pointer is the GLOBAL
// g_ContourDebugMaterialHandle (0x005b73a8, PUSH 0x5b73a8 at 00493983) ->
// .data, compared.
RE_SELFTEST(0x004938d0, "CCollisionObject_CreateContourDebugMaterial", 200)
{
    uint8_t *A = (uint8_t *)st.buf(0, CT_ARENA);
    StCm_Init(st, A);
    // matRet != 0 -> the function returns 0 at 004938e8 without touching the
    // material (the global stays 0).
    st_cm_matRet = (st.range(0, 2) == 0) ? -1 : 0;
    st_cm_handleVal = st.range(0, 0xffffffff);
    st.ret((uint32_t)st.call<int (__attribute__((thiscall)) *)(void *, void *, void *)>(
        (void *)(A + CT_SELF), (void *)(A + CT_OBJ_D3D), (void *)(A + CT_OBJ_DEV)));
    st.ret(st_polar_n);
}

// ---- 0x004939a0 CCollisionObject_ToggleDebugHighlightColor ----
// (pack asm read): thiscall ECX=self + 1 stack arg (RET 0x4 at 00493a70).
// EDX = g_ContourDebugMaterial (004939a0) and NULL -> XOR EAX / RET (004939b0).
// v = [0x0053cd44] only when [self+0x6c] != 0 (004939b9/004939bf) AND the
// byte-dword arg at E+4 != 0 (004939c1 MOV EAX,[ESP+0x5c] with ESI+EDI pushed
// = slot E+0x4, TEST/JZ 004939c7); otherwise [0x0053cd3c]. Both constants are
// FLD-ed TWICE (004939c9+cf / 004939d7+dd) and the four FST/FSTP stores land
// at struct +0x18 (FST), +0x1c, +0x08, +0x0c (x87expr-style replay of the
// pack dump: FLD v,v; FST +0x18; FLD ST1; FSTP +0x1c; FSTP +0x08; FSTP +0x0c
// - all four get the same value v, ST(1) is the duplicate FLD).
// The record is zeroed by 20 STOSDs then: +0x00=0x50, 1.0f at +0x04 (00493a1e),
// +0x10 (00493a26), +0x14 (00493a0c), +0x20 (00493a16), +0x30 (00493a3a),
// +0x44 (00493a42); 0 at +0x24/+0x28/+0x2c (00493a2e-36, MOV from the EAX that
// STOSD left at 0); +0x4c=1 (00493a4a). Slot math: struct base = E-0x50 =
// [ESP+0x8] (SUB 0x50 + PUSH ESI + PUSH EDI).
// SetMaterial [mat+0x10] result ignored; then self+0x6c = (old==0)
// (00493a59-63 XOR/SETZ) and MOV EAX,1 (00493a67).
RE_SELFTEST(0x004939a0, "CCollisionObject_ToggleDebugHighlightColor", 300)
{
    uint8_t *A = (uint8_t *)st.buf(0, CT_ARENA);
    StCm_Init(st, A);
    uint8_t *self = A + CT_SELF;
    *(uint32_t *)(self + 0x6c) = (st.range(0, 1)) ? st.range(1, 0xffffffff) : 0u;
    int32_t hi = (st.range(0, 3) == 0) ? 0 : (int32_t)st.range(1, 0xffffffff);
    g_ContourDebugMaterial =
        (st.range(0, 3) == 0) ? (void *)0 : (void *)(uintptr_t)(A + CT_OBJ_MAT);
    st.ret((uint32_t)st.call<int (__attribute__((thiscall)) *)(void *, int32_t)>(self, hi));
    st.ret(st_polar_n);
}

// Contour fixture for 0x004935e0 and 0x00493530 (pack asm read). Self layout:
// +0x3c = contour array (stride 0x28: +0x00 vertex float3 *, +0x04 numVertices,
// 0049361e/00493624 sum loop; the vertex pointer is RE-READ per component at
// 004936e2/004936f2/00493701/0049370e/0049371e), +0x40 = numContours (RE-READ
// at 0049372c and 00493aaf-style loops), +0x68 = the execute-buffer pointer.
// arms: 0 numContours<=0 (JLE 0049361c), 1 all numVertices 0 -> total 0 ->
// MOV EAX,1 at 004938b8 with NO D3D call, 2 handle 0 + CreateMaterial fails
// (RET 0 at 0049360b), 3 handle 0 + material created then a normal build,
// 4 CreateExecuteBuffer fails (00493694), 5 Lock fails (004936b1), 6 normal,
// 7 normal with contour 0 numVertices = -1 (the 00493844-52 baseVert += the
// RE-READ numVertices happens even for numVertices <= 0, where both fill/index
// loops are skipped by the JLE at 004936ec/00493808).
static void StCm_SetContours(re_st_ctx &st, uint8_t *A, int32_t arm)
{
    uint8_t *self = A + CT_SELF;
    g_ContourDebugMaterialHandle =
        (arm == 2 || arm == 3) ? 0u : (uint32_t)st.range(1, 0xffffffff);
    st_cm_matRet = (arm == 2) ? -1 : 0;
    st_cm_execBufRet = (arm == 4) ? -1 : 0;
    st_cm_lockRet = (arm == 5) ? -1 : 0;
    st_cm_handleVal = st.range(0, 0xffffffff);
    g_hDefaultPropMaterial_5b78e0 = st.range(0, 0xffffffff);   // 004937e1 into the stream
    int32_t nc = (int32_t)st.range(1, 4);
    if (arm == 0 && st.range(0, 1) == 0) nc = -(int32_t)st.range(1, 3);
    *(int32_t *)(self + 0x40) = nc;
    *(uint32_t *)(self + 0x3c) = (uint32_t)(uintptr_t)(A + CT_CONTOURS);
    *(uint32_t *)(self + 0x68) = 0u;                 // set by CreateExecBuf (00493680)
    st.fill(A + CT_VERTS, 0x180);                    // raw bits: dword copies only
    for (int32_t i = 0; i < 4; ++i) {
        int32_t nv = (arm == 1) ? 0
                   : (arm == 7) ? (int32_t)(i == 0 ? -1 : st.range(2, 8))
                                : (int32_t)st.range(1, 8);
        *(uint32_t *)(A + CT_CONTOURS + i * 0x28 + 0x00) =
            (uint32_t)(uintptr_t)(A + CT_VERTS + i * 0xc0);
        *(int32_t *)(A + CT_CONTOURS + i * 0x28 + 0x04) = nv;
    }
}

// ---- 0x004935e0 CCollisionObject_BuildContourExecuteBuffer ----
// (pack asm read): thiscall ECX=self + 4 stack args (arg1 pD3D, arg2 pDev,
// arg3 hView, arg4 hWorld), RET 0x10. Entry: if [0x005b73a8]==0 -> CALL
// 0x004938d0(self, arg1, arg2) (004935fe), fail -> RET 0 (0049360b). Sum
// 00493611-2e over [EBP+0x3c] stride 0x28 +0x04 into the +0x04 slot; total 0
// -> MOV EAX,1 (004938b8). bufSize = total*36 + 0x54 (0049363c LEA EDX,[EBX+
// EBX*8], 0049364a LEA ESI,[EDX*4+0x54]); desc = {0x14, 1, 0, bufSize, 0}
// built at E-0x44..E-0x34 (0049363f-0049367c) and CreateExecuteBuffer
// [dev+0x18](pDev, &desc, &[self+0x68], 0). Lock [buf+0x10](buf, &desc) hands
// back desc.lpData = the window; the window is zeroed with STOSD/STOSB over
// ESI bytes (004936b8-ce), then per contour/vertex: three raw dwords at +0x00,
// +0x04, +0x08 and 1.0f (MOV EBX,0x3f800000 at 004936dd) at +0x10, walk += 0x20
// (004936f4) - so +0x14..+0x1c stay 0. Instruction stream (00493748-004937f3):
// 6/8/2 STATETRANSFORM x2 with {1,hWorld} and {2,hView}; 8/8/1 STATERENDER
// {1,0}; 7/8/1 STATELIGHT {1,[0x005b73a8]}; 9/0x10/1 PROCESSVERTICES
// {flags 0, wStart 0, wDest 0, dwCount total, reserved 0}; 6/8/1
// STATETRANSFORM {2,[0x005b78e0]}; 2/4/total D3DOP_LINE. Index pairs
// 00493803-58: word [ESI] = base+v (the accumulated EDX), ADD ESI,4, word
// [ESI-2] = base + ((v+1) mod nv) (CDQ at 0049381e wipes the accumulated EDX
// before the IDIV at 0049381f, so the dividend is v+1), base += nv re-read.
// D3DOP_EXIT 11/0/0 (00493862-69, no advance), Unlock [buf+0x14] (ignored),
// then the 0x30-byte exec record (see StCm_SetExecData) and SetExecData
// [buf+0x18] (ignored) -> MOV EAX,1.
static void StCm_BuildContourBody(re_st_ctx &st, int32_t arm)
{
    uint8_t *A = (uint8_t *)st.buf(0, CT_ARENA);
    StCm_Init(st, A);
    StCm_SetContours(st, A, arm);
    st.ret((uint32_t)st.call<int (__attribute__((thiscall)) *)(
        void *, void *, void *, uint32_t, uint32_t)>(
        (void *)(A + CT_SELF), (void *)(A + CT_OBJ_D3D), (void *)(A + CT_OBJ_DEV),
        st.range(0, 0xffffffff), st.range(0, 0xffffffff)));
    st.ret(st_polar_n);
}
RE_SELFTEST(0x004935e0, "CCollisionObject_BuildContourExecuteBuffer", 140)
{
    StCm_BuildContourBody(st, (int32_t)st.range(0, 7));
}

// ---- 0x00493530 CCollisionObject_BuildDebugExecuteBuffers ----
// (pack asm read): thiscall ECX=self + (arg1 pD3D, arg2 pDev, arg3 hView,
// arg4 hWorld), RET 0x10 (0049355e/0049357d/00493589). If [self+0x68]==0
// (00493545 JNZ skips) CALL 0x004935e0(self, E+0x4, E+0x8, E+0xc, E+0x10)
// with the four arena args pushed in order 0049354d-50; result 0 -> RET 0x10
// with EAX=0 (0049355e). Then if [self+0x28]!=0 CALL 0x00496bc0 (asm.py THIS
// session: MOV EAX,[ECX+0x54]; TEST; JNZ -> MOV EAX,1 / RET 0x10 at 00496be7,
// only the [hf+0x54]==0 arm reaches the D3D builder 0x00496c40 - kept out of
// reach by pinning hf+0x54 nonzero); result 0 -> RET 0 (0049357d). Else
// MOV EAX,1 (00493583).
RE_SELFTEST(0x00493530, "CCollisionObject_BuildDebugExecuteBuffers", 120)
{
    uint8_t *A = (uint8_t *)st.buf(0, CT_ARENA);
    StCm_Init(st, A);
    StCm_SetContours(st, A, (int32_t)st.range(0, 7));
    uint8_t *self = A + CT_SELF;
    // +0x68: the contour build is skipped when nonzero; the 0x004935e0 arms
    // above already set it to 0 in the fixture.
    if (st.range(0, 1)) *(uint32_t *)(self + 0x68) = (uint32_t)(uintptr_t)(A + CT_OBJ_BUF);
    // hf (+0x28) arm with hf+0x54 prebuilt (the 0x00496bc0 fast return).
    if (st.range(0, 1)) {
        *(uint32_t *)(A + CT_HF + 0x54) = (uint32_t)(uintptr_t)(A + CT_OBJ_BUF);
        *(uint32_t *)(self + 0x28) = (uint32_t)(uintptr_t)(A + CT_HF);
    } else {
        *(uint32_t *)(self + 0x28) = 0u;
    }
    st.ret((uint32_t)st.call<int (__attribute__((thiscall)) *)(
        void *, void *, void *, uint32_t, uint32_t)>(
        (void *)self, (void *)(A + CT_OBJ_D3D), (void *)(A + CT_OBJ_DEV),
        st.range(0, 0xffffffff), st.range(0, 0xffffffff)));
    st.ret(st_polar_n);
}

// ---- 0x00493590 CCollisionObject_RenderDebugWireframe ----
// (pack asm read): thiscall ECX=self + (arg1 pDev, arg2 hMatrix, arg3
// bRenderHeightfield), RET 0xc: c20c00 at 004935c9 (hf arm) and 004935d4.
// [self+0x68] != 0 -> CALL [[pDev]+0x20] Execute(pDev, buf, hMatrix, 1)
// (004935a4-ab, result IGNORED - it falls through to 004935ae).
// arg3 != 0 (004935b4) and [self+0x28] != 0 (004935bb) -> CALL 0x00496bf0
// with (ECX=hf, PUSH 0x0, hMatrix, pDev): asm.py THIS session - [hf+0x54]==0
// -> XOR EAX / RET 0xc (00496bfa); else arg3==0 skips the [dev+0x40] call
// (00496c0b JZ), then Execute [dev+0x20](pDev, [hf+0x54], hMatrix, 1) at
// 00496c26 and NEG EAX/SBB EAX,EAX/INC EAX (00496c29-2e) = 1 when Execute
// returned 0, else 0. That EAX is 0x00493590's own return (004935c6 pops and
// RETs without touching EAX); the fall-through arms return MOV EAX,1
// (004935ce).
RE_SELFTEST(0x00493590, "CCollisionObject_RenderDebugWireframe", 200)
{
    uint8_t *A = (uint8_t *)st.buf(0, CT_ARENA);
    StCm_Init(st, A);
    uint8_t *self = A + CT_SELF;
    *(uint32_t *)(self + 0x68) =
        (st.range(0, 1)) ? (uint32_t)(uintptr_t)(A + CT_OBJ_BUF) : 0u;
    *(uint32_t *)(self + 0x28) =
        (st.range(0, 1)) ? (uint32_t)(uintptr_t)(A + CT_HF) : 0u;
    // hf+0x54: nonzero reaches the Execute call, 0 the early XOR EAX.
    *(uint32_t *)(A + CT_HF + 0x54) =
        (st.range(0, 1)) ? (uint32_t)(uintptr_t)(A + CT_OBJ_BUF) : 0u;
    *(uint32_t *)(A + CT_HF + 0x58) = (uint32_t)(uintptr_t)(A + CT_DATA);  // never read (arg3 = 0)
    st_cm_execRet = (st.range(0, 1)) ? (int32_t)st.range(1, 0xffffffff) : 0;
    st.ret((uint32_t)st.call<int (__attribute__((thiscall)) *)(
        void *, void *, uint32_t, int32_t)>(
        (void *)self, (void *)(A + CT_OBJ_DEV), st.range(0, 0xffffffff),
        (st.range(0, 1)) ? (int32_t)st.range(1, 0xffffffff) : 0));
    st.ret(st_polar_n);
}

// ============================================================================
// 136h chunk 7 (session 384): the two stream helpers of this batch. The four
// D3D debug-render functions follow in the next block (they share a grid
// fixture), and 0x0049f4b0 is the SKIP at the end of the file.
// ============================================================================

// ---- 0x00496850 CHeightfieldGrid_ReadHeaderFromStream ----
// (pack asm read): thiscall ECX = grid -> EDI, arg1 = stream -> ESI, RET 0x4
// (c20400 at 00496a71 and at the failure tail 00496a74-a7a). FOURTEEN field
// reads in this order: +0x08, +0x10, +0x14, +0x0c, +0x18, +0x1c, +0x20, +0x24,
// +0x28, +0x2c, +0x30, +0x34, +0x38, +0x3c. Every site is PUSH 1; PUSH 4;
// PUSH LEA(grid + off); MOV ECX,stream; CALL [streamVtbl + 0x20] - the game's
// own CVirtualFile Read, THISCALL with the stream in ECX and RET 0xc (NOT the
// COM "object as first stack arg" form of the D3D slots) - then MOV ECX,stream,
// MOV EDX,result, CALL 0x004de290 VFS_NotifyRead, then CMP result,1 +
// JNZ 0x00496a74 (XOR EAX -> return 0). On full success the four floats at
// +0x44..+0x4f come from the x87 block 00496a30-00496a6a and the return is
// MOV EAX,EBP = 1 (00496a5a).
// The mock supplies ONE DISTINCT dword per successful read and logs dst/size/
// count, so a wrong field offset, a swapped (size,count) pair or a dropped
// CMP check all show; the grid buffer itself is compared by the harness, which
// covers the 14 stores and the 4 derived floats.
static int32_t st_hr_call, st_hr_failAt, st_hr_failVal, st_hr_idx;
static const uint32_t *st_hr_src;
static int32_t __attribute__((thiscall)) StHf_ReadStub(void *stream, void *dst,
                                                       uint32_t size, uint32_t count)
{
    (void)stream;
    st_polar_put((uint32_t)(uintptr_t)dst);
    st_polar_put(size);
    st_polar_put(count);
    if (st_hr_call++ == st_hr_failAt) { st_polar_put(0xDEAD0000u); return st_hr_failVal; }
    const uint32_t v = st_hr_src[st_hr_idx++];
    if (size == 4) *(uint32_t *)dst = v;      // all 14 sites push 0x4
    st_polar_put(v);
    return 1;
}
RE_SELFTEST(0x00496850, "CHeightfieldGrid_ReadHeaderFromStream", 200)
{
    st_polar_log = (uint32_t *)st.buf(3, ST_POLAR_CAP * 4);
    st_polar_n = 0;
    st_hr_call = 0; st_hr_idx = 0;                          // DLL statics per side
    st_hr_failAt = (int32_t)st.range(0, 15) - 1;            // -1 = all 14 succeed
    st_hr_failVal = (st.range(0, 1)) ? 0 : (int32_t)st.range(2, 0xffffffff);
    uint8_t *hf = (uint8_t *)st.buf(0, 0x100);
    uint8_t *stream = (uint8_t *)st.buf(1, 0x40);
    void **svt = (void **)st.buf(2, 0x100);
    uint32_t *src = (uint32_t *)st.buf(4, 0x100);
    memset(svt, 0, 0x100);
    st.fill(hf, 0x100);                                     // non-zero start state
    st.fill(stream, 0x40);
    for (int i = 0; i < 0x100 / 4; ++i) src[i] = st.range(0, 0xffffffff);
    st_hr_src = src;
    svt[0x20 / 4] = (void *)&StHf_ReadStub;                 // CALL [[stream]+0x20]
    *(uint32_t *)stream = (uint32_t)(uintptr_t)svt;
    for (int i = 0; i < 4; ++i) g_VFSReadListeners_5e94d8[i] = NULL;  // 004de290 walk
    st.ret((uint32_t)st.call<int (__attribute__((thiscall)) *)(void *, void *)>(
        hf, stream));
    st.ret(st_polar_n);
}

// ---- 0x0049f6e0 FileStream_WriteBlocks ----
// (pack asm read): ECX = pBuf, EDX = elemSize, [E+4] = count, [E+8] = stream.
// 0049f6e0 PUSH ESI; MOV ESI,[E+8]; PUSH EDI; MOV EDI,[E+4]; CALL [[stream]+0x2c]
// with PUSH EDI(count), PUSH EDX(elemSize), PUSH ECX(pBuf) (thiscall CVirtualFile
// Write, RET 0xc); MOV EDI,EAX; MOV ECX,stream; MOV EDX,EDI; CALL 0x004de2c0
// VFS_NotifyWrite; MOV EAX,EDI; POP EDI; POP ESI; RET 8. The return value is
// EXACTLY the Write result (no gate, no clamp) and the notify sees the same
// value in EDX, so the scripted result plus the logged (elemSize, count,
// *pBuf) triple pins the whole body.
// M145-12 (session 591): the row (t3_s0132_world) is TRUE - the old body left all
// four g_VFSWriteListeners_5e5d18 slots NULL, so the CALL 0x004de2c0 (VFS_NotifyWrite)
// leg of _FileStream_WriteBlocks_impl (MOV ECX,stream / MOV EDX,EAX / CALL) never met
// a listener and an ECX/EDX mix-up was invisible. Now armed with the st_vfs.cpp:1748
// fixture: 0..4 mock listeners, each a DWORD pointing at a mock vft whose slot 0 is
// the native recording stub (same code on both sides; thiscall RET 0xc - the walk
// pushes count/name/flag, and 004de2d9 PUSHes flag 0 for the WRITE notify). The
// record pins self = listener address, name = [stream+4], count = the Write result:
// exactly the values the impl must hand to 0x004de2c0 in ECX/EDX.
static void __attribute__((thiscall)) st_wb_notifyMock(void *self, int32_t flag,
                                                       char *name, int32_t count)
{
    st_polar_put(0x4DE2C0u);                       // write-notify stub reached
    st_polar_put((uint32_t)flag);                  // must be 0 (004de2d9 PUSH 0)
    st_polar_put((uint32_t)(uintptr_t)name);       // EDX <- [EBX+4] = stream+4
    st_polar_put((uint32_t)count);                 // EDI = Write result (impl's EAX)
    st_polar_put((uint32_t)(uintptr_t)self);       // ECX = stream (impl hands it)
}

RE_SELFTEST(0x0049f6e0, "FileStream_WriteBlocks", 160)
{
    st_polar_log = (uint32_t *)st.buf(3, ST_POLAR_CAP * 4);
    st_polar_n = 0;
    st_ct_wCall = 0;                                        // DLL statics per side
    st_ct_wFailAt = 0;                                      // the single Write
    st_ct_wFailVal = (st.range(0, 3) == 0) ? 1 : (int32_t)st.range(0, 0xffffffff);
    uint8_t *pb = (uint8_t *)st.buf(0, 0x40);
    uint8_t *stream = (uint8_t *)st.buf(1, 0x40);
    void **svt = (void **)st.buf(2, 0x100);
    memset(svt, 0, 0x100);
    st.fill(pb, 0x40);
    st.fill(stream, 0x40);
    svt[0x2c / 4] = (void *)&StCt_WriteStub;                // CALL [[stream]+0x2c]
    *(uint32_t *)stream = (uint32_t)(uintptr_t)svt;
    uint32_t *vft = (uint32_t *)st.buf(4, 0x40);
    st.fill(vft, 0x40);
    vft[0] = (uint32_t)(uintptr_t)&st_wb_notifyMock;        // slot +0x00
    uint8_t *lbase = (uint8_t *)st.buf(5, 16);
    for (int i = 0; i < 4; i++)
        *(uint32_t *)(lbase + 4 * i) = (uint32_t)(uintptr_t)vft;
    int npick = (int)st.range(0, 4);            // 0 keeps the old all-NULL arm
    void **slots = g_VFSWriteListeners_5e5d18;  // .data, reset per side (004de2d3)
    for (int i = 0; i < 4; ++i)
        slots[i] = (i < npick) ? (void *)(lbase + 4 * i) : (void *)0;
    st.ret(st.call<uint32_t (__attribute__((fastcall)) *)(
        void *, uint32_t, uint32_t, void *)>(
        pb, st.range(0, 8), st.range(0, 6), stream));
    st.ret(st_polar_n);
}

// ============================================================================
// 136h chunk 7 part 2 (session 384): the heightfield debug-render group
// 0x00496bc0 / 0x00496b60 / 0x00496bf0 / 0x00496c40 / 0x00496ff0.
// The CT_* arena of chunk 6 already carries the mock D3D device ([0x18]
// CreateExecuteBuffer, [0x20] Execute, [0x40] SetMatrix-as-3-arg-slot), the mock
// execute buffer ([0x10] Lock, [0x14] Unlock, [0x18] SetExecuteData), the mock
// IDirect3D ([0x18] CreateMaterial) and the mock material ([0x10] SetMaterial
// with its full 0x50-byte record, [0x18] GetHandle). This block adds only
// 0x00496b77's device slot [0x3c] CreateMatrix and the grid's own vtable slot
// [0x10] HF_GetHeightFn (heightfield.h:56-58: ld return, thiscall(self, x, z),
// the sites push z then x and the callee RETs 8).
// ============================================================================

#define CT_VT_HF 0x800            // grid vtable (slot [0x10] = the height stub)

// device slot [0x3c] CreateMatrix: 00496b75-77 PUSH ESI(&self+0x58), PUSH EBX(dev)
// -> stdcall (dev, DWORD *out), RET 8; TEST EAX,EAX + JNZ at 00496b7c gates the
// SetMatrix call, and the result is NOT stored when it fails (the out slot keeps
// its old value - logged here).
static int32_t st_hf_createMatRet;
static uint32_t st_hf_matrixVal;
static int32_t __attribute__((stdcall)) StCm_CreateMatrix(void *dev, uint32_t *out)
{
    st_polar_put(0xC0A0Au); st_polar_put((uint32_t)(uintptr_t)dev);
    st_polar_put((uint32_t)(uintptr_t)out);
    st_polar_put(*out);                       // the value the slot held on entry
    *out = st_hf_matrixVal;
    return st_hf_createMatRet;
}

// The grid's own HF_GetHeightFn mock: the vertex loop (00496e3f-4b) re-reads
// [self+0x00] per iteration, CALLs slot [0x10] with (ECX = self, PUSH gz,
// PUSH gx) and FSTPs the 80-bit ST0 to vertex +0x04 (one rounding, and the
// rebuild's (float) cast of the same ld rounds that same value once). The value
// is asymmetric in (x,z) so a swapped push order cannot pass.
static ld __attribute__((thiscall)) StHf_HeightStub(void *g, int32_t x, int32_t z)
{
    (void)g;
    st_polar_put((uint32_t)x); st_polar_put((uint32_t)z);
    return (ld)x * (ld)3.25 + (ld)z * (ld)7.5 + (ld)0.125;
}

// Grid fixture: the fields the debug body reads (+0x08 minX, +0x10 minZ,
// +0x20 offX, +0x24 offZ, +0x28 cellSize as FLOATS; +0x38 width, +0x3c depth as
// ints), its vtable with the height stub, and a zeroed buffer/matrix slot.
static void StHf_InitFixture(re_st_ctx &st, uint8_t *A, int32_t w, int32_t d)
{
    uint8_t *g = A + CT_HF;
    void **vt = (void **)(A + CT_VT_HF);
    memset(vt, 0, 0x28);
    vt[0x10 / 4] = (void *)&StHf_HeightStub;
    *(uint32_t *)(g + 0x00) = (uint32_t)(uintptr_t)vt;
    *(float *)(g + 0x08) = st_world_draw_float(st);    // minX
    *(float *)(g + 0x10) = st_world_draw_float(st);    // minZ
    *(float *)(g + 0x20) = st_world_draw_float(st);    // offX
    *(float *)(g + 0x24) = st_world_draw_float(st);    // offZ
    *(float *)(g + 0x28) = st_world_draw_float(st);    // cellSize
    *(int32_t *)(g + 0x38) = w;                        // width
    *(int32_t *)(g + 0x3c) = d;                        // depth
    *(uint32_t *)(g + 0x54) = 0;                       // debug exec buffer
    *(uint32_t *)(g + 0x58) = 0;                       // matrix handle
}

// One grid size per LOD branch of 0x00496c40 (cells = width*depth vs 14400 /
// 7200 / 3600 / 1800 -> stride 16 / 8 / 4 / 2 / 1), including the exact
// boundary products, the degenerate and negative dims, and the trunc-toward-
// zero CDQ/AND/SAR divide at 00496c8a-9d (a negative product lands in the
// stride-1 branch and its bufSize wraps: both sides then fault identically in
// the STOSD, which the harness counts as an equal exception).
static const int32_t st_hf_dimArms[][2] = {
    {121, 120}, {120, 120}, {200, 200}, {85, 85}, {60, 120}, {61, 61},
    {13, 139}, {60, 40}, {44, 40}, {45, 40}, {16, 16}, {7, 3}, {3, 0},
    {0, 5}, {1, 1}, {0, 0}, {-200, -100}, {127, 113},
};
#define ST_HF_NARMS ((int)(sizeof(st_hf_dimArms) / sizeof(st_hf_dimArms[0])))

// ---- 0x00496ff0 CHeightfieldGrid_CreateDebugMaterial ----
// (pack asm read): stdcall(pD3D [E+4], pDev [E+8]) RET 0x8. ID3D slot [0x18]
// CreateMaterial(pD3D, &g_pDebugMaterial 0x005b73e4, 0) (00496ff7-00497004):
// non-zero -> XOR EAX and return 0 (00497008-0d). Else a 0x50-byte frame is
// zeroed (19 STOSDs at 0049701c) and eight dwords written - +0x00 = 0x50,
// +0x4c = 1 and 0x3f800000 at +0x0c, +0x10, +0x1c, +0x20, +0x30, +0x44 - then
// material slot [0x10] SetMaterial(mat, frame) (00497087) and slot [0x18]
// GetHandle(mat, pDev, &g_hDebugMaterial 0x005b73e8) (0049709c); BOTH results
// are ignored (no Jcc) and the return is MOV EAX,1 (0049709f). StCm_SetMaterial
// logs all 20 dwords, so the record itself is pinned, and the two globals are
// in the compared .data.
RE_SELFTEST(0x00496ff0, "CHeightfieldGrid_CreateDebugMaterial", 200)
{
    uint8_t *A = (uint8_t *)st.buf(0, CT_ARENA);
    StCm_Init(st, A);
    st_cm_matRet = (st.range(0, 3) == 0) ? (int32_t)st.range(1, 0xffffffff) : 0;
    st_cm_handleVal = st.range(0, 0xffffffff);
    g_pDebugMaterial = (st.range(0, 1))
                           ? (void *)(uintptr_t)(A + CT_OBJ_MAT) : NULL;
    g_hDebugMaterial = (D3DMATERIALHANDLE)st.range(0, 0xffffffff);
    st.ret((uint32_t)st.call<int (__attribute__((stdcall)) *)(void *, void *)>(
        A + CT_OBJ_D3D, A + CT_OBJ_DEV));
    st.ret(st_polar_n);
}

// ---- 0x00496bf0 CHeightfieldGrid_RenderDebugWireframe ----
// (pack asm read): thiscall ECX = grid -> EDI, pDev [E+4] -> ESI, pViewport
// [E+8], pMatrix [E+0xc], RET 0xc. [+0x54] == 0 -> XOR EAX / RET 0 (00496bf3-
// bfd). Otherwise the [dev+0x40] SetMatrix(dev, [self+0x58], pMatrix) call is
// made ONLY when pMatrix != 0 (00496c09-0b JZ 00496c18) and its result is
// ignored; then Execute [dev+0x20](dev, (void)[self+0x54], pViewport, 1) at
// 00496c26 and NEG EAX / SBB EAX,EAX / INC EAX (00496c29-2e) = 1 iff the
// HRESULT was 0. The mock Execute returns the scripted st_cm_execRet, so both
// truth values are covered; the hMatrix handle in +0x58 and the buffer pointer
// in +0x54 go into the call log.
RE_SELFTEST(0x00496bf0, "CHeightfieldGrid_RenderDebugWireframe", 200)
{
    uint8_t *A = (uint8_t *)st.buf(0, CT_ARENA);
    StCm_Init(st, A);
    StHf_InitFixture(st, A, (int32_t)st.range(0, 20), (int32_t)st.range(0, 20));
    *(uint32_t *)(A + CT_HF + 0x54) =
        (st.range(0, 1)) ? (uint32_t)(uintptr_t)(A + CT_OBJ_BUF) : 0u;
    *(uint32_t *)(A + CT_HF + 0x58) = st.range(0, 0xffffffff);
    st_cm_execRet = (st.range(0, 1)) ? (int32_t)st.range(1, 0xffffffff) : 0;
    st.ret((uint32_t)st.call<int (__attribute__((thiscall)) *)(
        void *, void *, void *, void *)>(
        A + CT_HF, A + CT_OBJ_DEV,
        (st.range(0, 1)) ? (void *)(uintptr_t)(A + CT_OBJ_BUF) : NULL,
        (st.range(0, 1)) ? (void *)(uintptr_t)(A + CT_DATA) : NULL));
    st.ret(st_polar_n);
}

// ---- 0x00496bc0 CHeightfieldGrid_EnsureDebugBufferBuilt ----
// (pack asm read): no frame; MOV EAX,[ECX+0x54] / TEST / JNZ 0x00496be7 -> the
// buffer-present arm returns MOV EAX,1 (00496be7-bec). Otherwise the push
// sequence 00496bc7-00496bdb re-reads its own slots and pushes arg4, arg3,
// arg2, arg1 (ECX untouched) -> CALL 0x00496c40 thiscall RET 0x10; TEST EAX,EAX
// + JNZ -> non-zero returns 1, zero returns 0 (00496be4 c21000).
RE_SELFTEST(0x00496bc0, "CHeightfieldGrid_EnsureDebugBufferBuilt", 60)
{
    uint8_t *A = (uint8_t *)st.buf(0, CT_ARENA);
    uint8_t *WIN = (uint8_t *)st.buf(4, 0x14000);
    StCm_Init(st, A);
    st_cm_lpData = (uint32_t)(uintptr_t)WIN;
    const int arm = (int)st.range(0, ST_HF_NARMS - 1);
    StHf_InitFixture(st, A, st_hf_dimArms[arm][0], st_hf_dimArms[arm][1]);
    if (st.range(0, 3) == 0)                        // buffer already present arm
        *(uint32_t *)(A + CT_HF + 0x54) = (uint32_t)(uintptr_t)(A + CT_OBJ_BUF);
    g_hDebugMaterial = (st.range(0, 1)) ? (D3DMATERIALHANDLE)st.range(1, 0xffffffff)
                                        : (D3DMATERIALHANDLE)0;
    st_cm_matRet = (st.range(0, 3) == 0) ? -1 : 0;         // material build fails
    st_cm_execBufRet = (st.range(0, 4) == 0) ? -1 : 0;     // CreateExecBuf fails
    st_cm_lockRet = (st.range(0, 4) == 0) ? -1 : 0;        // Lock fails
    st_cm_handleVal = st.range(0, 0xffffffff);
    st.ret((uint32_t)st.call<int (__attribute__((thiscall)) *)(
        void *, void *, void *, void *, uint32_t)>(
        A + CT_HF, A + CT_OBJ_D3D, A + CT_OBJ_DEV,
        (void *)(uintptr_t)(A + CT_DATA), st.range(0, 0xffffffff)));
    st.ret(st_polar_n);
}

// ---- 0x00496b60 CHeightfieldGrid_CreateMatrixAndBuildDebugBuffer ----
// (pack asm read): thiscall ECX = grid -> EDI, pD3D [E+4], pDev [E+8] -> EBX,
// pViewport [E+0xc], pMatrix [E+0x10], RET 0x10. If [EDI+0x58] == 0 (00496b69-
// 71) call device slot [0x3c] CreateMatrix(pDev, &EDI+0x58) (00496b75-77): on a
// ZERO result (00496b7a-7c) also call [dev+0x40] SetMatrix(pDev, [EDI+0x58],
// pMatrix) (00496b86-89, result ignored); a non-zero CreateMatrix skips the
// SetMatrix and leaves the handle slot as the mock left it. Then ESI := re-read
// [[EDI+0x58]] (00496b8f) - the handle also when the first branch was skipped -
// and if [EDI+0x54] != 0 return 1 (00496b93 -> 00496bb2); else CALL 0x00496c40
// with (ECX = grid, pD3D, pDev, pViewport, ESI): zero -> return 0, non-zero ->
// return 1.
RE_SELFTEST(0x00496b60, "CHeightfieldGrid_CreateMatrixAndBuildDebugBuffer", 60)
{
    uint8_t *A = (uint8_t *)st.buf(0, CT_ARENA);
    uint8_t *WIN = (uint8_t *)st.buf(4, 0x14000);
    StCm_Init(st, A);
    st_cm_lpData = (uint32_t)(uintptr_t)WIN;
    ((void **)(A + CT_VT_DEV))[0x3c / 4] = (void *)&StCm_CreateMatrix;
    const int arm = (int)st.range(0, ST_HF_NARMS - 1);
    StHf_InitFixture(st, A, st_hf_dimArms[arm][0], st_hf_dimArms[arm][1]);
    if (st.range(0, 1))                                // handle already present
        *(uint32_t *)(A + CT_HF + 0x58) = st.range(1, 0xffffffff);
    st_hf_createMatRet = (st.range(0, 3) == 0) ? (int32_t)st.range(1, 0xffffffff) : 0;
    st_hf_matrixVal = st.range(0, 0xffffffff);
    if (st.range(0, 3) == 0)                           // buffer already present
        *(uint32_t *)(A + CT_HF + 0x54) = (uint32_t)(uintptr_t)(A + CT_OBJ_BUF);
    g_hDebugMaterial = (st.range(0, 1)) ? (D3DMATERIALHANDLE)st.range(1, 0xffffffff)
                                        : (D3DMATERIALHANDLE)0;
    st_cm_matRet = (st.range(0, 3) == 0) ? -1 : 0;
    st_cm_execBufRet = (st.range(0, 4) == 0) ? -1 : 0;
    st_cm_lockRet = (st.range(0, 4) == 0) ? -1 : 0;
    st_cm_handleVal = st.range(0, 0xffffffff);
    st.ret((uint32_t)st.call<int (__attribute__((thiscall)) *)(
        void *, void *, void *, void *, void *)>(
        A + CT_HF, A + CT_OBJ_D3D, A + CT_OBJ_DEV,
        (void *)(uintptr_t)(A + CT_DATA),
        (st.range(0, 1)) ? (void *)(uintptr_t)(A + CT_VERTS) : NULL));
    st.ret(st_polar_n);
}

// ---- 0x00496c40 CHeightfieldGrid_BuildDebugExecuteBuffer ----
// (pack asm read, body also read in src/game/world.cpp:21938-21960 THIS
// session): thiscall ECX = grid -> EBP, pD3D [E+4], pDev [E+8], pViewport
// [E+0xc], hMatrix [E+0x10], RET 0x10, SUB ESP,0x78 frame.
//  * g_hDebugMaterial 0x005b73e8 == 0 -> CALL 0x00496ff0 CreateDebugMaterial
//    (pD3D, pDev) (00496c52-64); zero result -> return 0 (00496c6d-74).
//  * LOD from width*depth (00496c77-d3c): >14400 -> /16 (step 16, both dims
//    via the CDQ bias divide), >7200 -> /8, >3600 -> /4, >1800 -> /2, else /1.
//  * numLines = w'*(d'-1) + d'*(w'-1), numVerts = w'*d', bufSize =
//    (numLines + 8*numVerts)*4 + 0x48 (00496d40-72).
//  * device slot [0x18] CreateExecuteBuffer(pDev, desc{0x14, 1, 0, bufSize, 0},
//    &grid+0x54, 0) (00496d87-dae); non-zero -> return 0.
//  * buffer slot [0x10] Lock(buf, same desc frame) (00496dc3-dcb): the mock
//    fills desc.lpData (frame+0x10, the DESC layout the site reads at 00496dde)
//    with the big window; non-zero -> return 0 with the buffer LEFT in +0x54.
//  * memset(window, 0, bufSize) (00496de2-f8), then the vertex loop
//    00496e06-00496e92: x = FSTP(FILD gx * cellSize + minX + offX) at [ESI],
//    height = FSTP of the vtable slot [0x10] result at [ESI+4], z = FSTP of
//    (float)gz * cellSize + minZ + offZ at [ESI+8], [ESI+0x10] = 0x3f800000,
//    stride 0x20; gx += stepX / gz += stepZ.
//  * instruction stream 00496e9d-00496f83 (STATETRANSFORM WORLD = arg4 and VIEW
//    = the pViewport POINTER value, STATERENDER, STATELIGHT with the RE-READ
//    g_hDebugMaterial, PROCESSVERTICES with numVerts, LINE with numLines, the
//    (v,v+1) / (v,v+w') index pairs skipping the last column/row, EXIT).
//  * buffer slot [0x14] Unlock (00496f99, ignored), then the 0x30-byte
//    D3DEXECUTEDATA record through slot [0x18] SetExecuteData (00496fdc,
//    ignored), return 1.
// Everything the body produces lives in the compared window/arena buffers and
// in the polar log (the desc, Lock, SetExecuteData records, the CreateMaterial
// chain and every height call's (x,z)), so the arms below cover all five LOD
// branches plus the three failure gates.
RE_SELFTEST(0x00496c40, "CHeightfieldGrid_BuildDebugExecuteBuffer", 48)
{
    uint8_t *A = (uint8_t *)st.buf(0, CT_ARENA);
    uint8_t *WIN = (uint8_t *)st.buf(4, 0x14000);
    StCm_Init(st, A);
    st_cm_lpData = (uint32_t)(uintptr_t)WIN;
    const int arm = (int)st.range(0, ST_HF_NARMS - 1);
    StHf_InitFixture(st, A, st_hf_dimArms[arm][0], st_hf_dimArms[arm][1]);
    g_hDebugMaterial = (st.range(0, 1)) ? (D3DMATERIALHANDLE)st.range(1, 0xffffffff)
                                        : (D3DMATERIALHANDLE)0;
    st_cm_matRet = (st.range(0, 3) == 0) ? -1 : 0;
    st_cm_execBufRet = (st.range(0, 4) == 0) ? -1 : 0;
    st_cm_lockRet = (st.range(0, 4) == 0) ? -1 : 0;
    st_cm_handleVal = st.range(0, 0xffffffff);
    st_cm_mockBuf = (void *)(A + CT_OBJ_BUF);
    st.ret((uint32_t)st.call<int (__attribute__((thiscall)) *)(
        void *, void *, void *, void *, uint32_t)>(
        A + CT_HF, A + CT_OBJ_D3D, A + CT_OBJ_DEV,
        (void *)(uintptr_t)(A + CT_CONTOURS), st.range(0, 0xffffffff)));
    st.ret(st_polar_n);
    st.ret(*(const uint32_t *)(A + CT_HF + 0x54));   // buffer slot after the call
}

// RE_SELFTEST_SKIP(0x0049f4b0): C3DModelInstance_SaveCollisionCacheFile cannot be
//   lifted in the differential harness - EVERY path goes through the file layer,
//   and the pack asm read of the whole body THIS session shows it: 0049f542
//   `MOV ECX,[0x005eaec0]` (g_pFileManager_5eaec0, the single game-wide
//   CFileManager that start-up creates and the per-side .data reset therefore
//   leaves at its start-up contents = NULL) followed by CALL 0x004dbcf0 VFS_Open
//   with path / "wb" (0x005414cc) / "Collide.cpp" (0x00558d0c) / 0x159; VFS_Open
//   (src/game/vfs.cpp:50-60, read THIS session) immediately does
//   `self->vtable->openFile4` = CFileManager 0x004dba70, which builds a real
//   CArchiveFile (ctor 0x004dc3c0) through the CRT - the Q51 wall (the harness
//   never runs CRT start-up: a case reaching Crt_Rand/malloc already hung a
//   0x00442bf0 run for 10 min), and it would create a real .col file in the
//   world directory. Both sides would fault identically on the NULL file
//   manager (= BAD), and the success path cannot be reached without that chain.
//   The same holds for the tail: 0049f697-0x0049f6ca both call VFS_CloseFile
//   0x004dbd80 (vfs.cpp, the openFiles list plus observer-iterator walk) with the
//   same file manager. Coverage that this chunk does give the shared pieces:
//   0x0049f6e0 FileStream_WriteBlocks (called twice by this body, 0049f60e /
//   0049f625) and 0x00496850-style CVirtualFile Read/Write mock coverage of the
//   vtable slots this body uses ([+0x2c] Write with VFS_NotifyWrite 0x004de2c0).
//   0x0049f710 CollisionCache_FormatHexCoordinateFilename (the name-building
//   call at 0049f504-0x0049f51b, args ECX = pInst+0x44, EDX = path+len, PUSH
//   [[pInst+0x90]] and PUSH 0x00558d30) is self-tested below (136h chunk 8).
//   Body read IN FULL against decomp/strat_all.asm via the pack's asm.py dump of
//   0x0049f4b0 (0049f4b0-0x0049f6db, both RET tails) THIS session.

// ============================================================================
// M136h chunk 8 (last 4 of the 41): 0x0049f710 / 0x004a28b0 / 0x004a3320 /
// 0x004a3670. All bodies from the pack's asm.py dumps; callee identities from
// Ghidra reads THIS session.
// ============================================================================

// 0x0049f710 CollisionCache_FormatHexCoordinateFilename (world.cpp:23897 naked
// wrapper + impl 23850). ABI (call sites 0049f229 / 0049f51b): ECX = matrix
// object (floats +0x30/+0x38), EDX = path out, [E+4] = model name, [E+8] =
// ext; RET 8 (0049f832) -> driven as __attribute__((fastcall)) (the ECX/EDX
// precedent 0x0048e410). Chain (pack asm 0049f710-0x0049f832; callees
// identified by Ghidra THIS session): FLD +0x30/+0x38; CALL __ftol 0x005283d0
// (ROUND-to-nearest, not truncate); AND 0xffff when the result is negative
// (0049f731-43); _itoa radix 16 0x005373c0 into stack slots E-0x20/E-0x40
// (radix 16 = UNSIGNED format: _itoa prefixes '-' only for radix 10); per
// string with ECX = strlen (after REPNE SCASB the NOT/DEC pair 0049f770-72
// leaves strlen: NOT of -(strlen+2) = strlen+1, one DEC):
//   ECX > 3   -> store 0 from len-1 down to index 3: keep the TOP 3 hex
//                chars - a 4-char string is TRUNCATED too ("4b80" -> "4b8");
//   ECX == 3  -> NEITHER loop runs (JLE 0049f776 then JGE 0049f782);
//   ECX < 3   -> pad loop 0049f784-a4: store 0 at [ECX+1], shift
//                [ECX-1..0] up one, write '0' at [0], advance ECX while
//                ECX < 3 (0049f7a1) -> RIGHT-ALIGNED to 3, all chars KEPT:
//                "A" -> "00A", "AB" -> "0AB".
// tag[0..2] = name[0], name[strlen-1] (an EMPTY name reads name[-1], the byte
// just before the name pointer - set to '@' here), 0 (0049f81f stores BL=0 at
// E-0x42, right after the two tag chars at E-0x44/E-0x43). CRT_sprintf
// 0x00528320 with format 0x00558d34 = "%s%s%s.%s" (0x00558d30 = "sec"; Ghidra
// read_memory 0x00558d20 THIS session) -> "<hexX><hexZ><tag>.<ext>". EAX =
// the sprintf char count, returned through RET 8.
// Session-385 note: an initial asm reading THIS session took ECX = strlen-1
// after the NOT/DEC pair and a "fix" to the impl was written; this test's
// first FAIL (case 3: original "4b8..." vs rebuilt "4b80...") REFUTED it -
// the impl was already correct and is unchanged. __ftol (asm 005283d0-3f6,
// read THIS session) forces chop rounding, converts to QWORD and returns the
// LOW DWORD only: a huge negative float WRAPS (e.g. -1.38e9 -> 0x4b80 after
// the AND), it does not saturate at 0x80000000.
RE_SELFTEST(0x0049f710, "CollisionCache_FormatHexCoordinateFilename", 150)
{
    typedef int (__attribute__((fastcall)) *Fn)(void *matrix, char *path,
                                                const char *name, const char *ext);
    float   *mat  = (float *)st.buf(0, 0x40);
    char    *path = (char *)st.buf(1, 0x100);
    uint8_t *nameBlk = (uint8_t *)st.buf(2, 0x20);
    uint8_t *extBlk  = (uint8_t *)st.buf(3, 0x10);
    st.fill(mat, 0x40); st.fill(path, 0x100);
    st.fill(nameBlk, 0x20); st.fill(extBlk, 0x10);
    nameBlk[0] = '@';                     // name[-1] when the name is empty
    if (st.index & 1) {                   // finite ints -> itoa len 1..8
        mat[12] = (float)(int32_t)st.rand();
        mat[14] = (float)(int32_t)st.rand();
    }                                     // else the random bit pattern stands:
                                          // NaN/Inf -> __ftol INT_MIN -> AND
                                          // 0xffff -> 0 -> itoa "0" -> "000"
    uint8_t *name = nameBlk + 1 + st.range(0, 10);
    int32_t nl = (int32_t)st.range(0, 4);
    for (int32_t i = 0; i < nl; ++i)
        name[i] = (uint8_t)('a' + (int32_t)st.range(0, 25));
    name[nl] = 0;
    int32_t el = (int32_t)st.range(0, 3);
    for (int32_t i = 0; i < el; ++i)
        extBlk[i] = (uint8_t)('A' + (int32_t)st.range(0, 25));
    extBlk[el] = 0;
    st.ret(st.call<Fn>(mat, path, (const char *)name, (const char *)extBlk));
}

// 0x004a28b0 CTerrainMeshNormalBuilder_ScalarDeletingDtor (world.cpp:27338;
// thiscall ECX = self, stack {flags}, RET 4; pack asm 004a28b0-cb THIS
// session): CALL CTerrainMeshNormalBuilder_dtor 0x004db140 (the rebuilt
// scenevis.cpp:326 chain runs on side 1, the original machine code on side 0 -
// the harness installs no hooks); TEST byte [E+4],1 -> JZ skip;
// Mem_Free(self) 0x00523220; MOV EAX,ESI (= self); RET 4.
// Dtor chain (Ghidra disasm 0x004db140 / 0x004c85a0 / 0x004c8090 THIS
// session; every free/release site NULL-guarded): free([self+0x74]-4) (reads
// and DECs the dword at p-4 first, value unused); if [self+0x70] != 0 walk the
// descriptor [self+0x6c] {items, count at desc+4}: free each non-NULL
// items[i]; then free(items) and free(desc) unconditionally when desc != 0;
// Destruct at the embedded sub-object self+0x58 (frees the {ptr,...} at
// self+0x60 and COM-Releases slot+8 of [self+0x58]) and at self+0x44
// (COM-Releases slot+8 of [self+0x44]).
// Arms (%3): 0 = arena self, all free targets NULL (dtor is a no-op);
// 1 = arena self + heap descriptor/items/some entries + the [p-4] block for
// +0x74 (freed inside the call; the heap addresses left in the compared
// buffer are normalized after it); 2 = HEAP self with flags&1 = 1 (the
// 0x00417390 pattern: self freed inside, return normalised - freeing an
// st.buf pointer would poison SmartHeap, the 0x0040f9d0 precedent). The
// COM-Release arms (non-NULL +0x44/+0x58/+0x60) are not driven: they need a
// live ExecuteBuffer object, not this function's semantics.
RE_SELFTEST(0x004a28b0, "CTerrainMeshNormalBuilder_ScalarDeletingDtor", 12)
{
    typedef void *(__attribute__((thiscall)) *Fn)(void *self, uint32_t flags);
    st.ignore(0x0056f920, 0x400);
    int32_t arm = (int32_t)(st.index % 3);
    if (arm == 2) {
        uint8_t *self = (uint8_t *)crt_malloc(0x80);
        memset(self, 0, 0x80);
        void *r = st.call<Fn>(self, st.range(0, 1) * 2u + 1u);
        st.ret((uint32_t)(r != NULL));    // heap address: normalize
        st.ret((uint32_t)(r == (void *)self));
        return;
    }
    uint8_t *obj = (uint8_t *)st.buf(0, 0x80);
    st.fill(obj, 0x80);
    *(uint32_t *)(obj + 0x44) = 0;        // Inspector sub-object ptr
    *(uint32_t *)(obj + 0x58) = 0;        // extractor sub-object ptr
    *(uint32_t *)(obj + 0x60) = 0;        // extractor descriptor
    *(uint32_t *)(obj + 0x6c) = 0;
    *(uint32_t *)(obj + 0x70) = 0;
    *(uint32_t *)(obj + 0x74) = 0;
    if (arm == 1) {
        uint8_t *items = (uint8_t *)crt_malloc(12);
        memset(items, 0, 12);
        int32_t n = (int32_t)st.range(0, 3);
        for (int32_t i = 0; i < n; ++i)
            if (st.range(0, 1) != 0)
                *(uint32_t *)(items + i * 4) =
                    (uint32_t)(uintptr_t)crt_malloc(8);
        uint8_t *desc = (uint8_t *)crt_malloc(8);
        *(uint32_t *)(desc + 0) = (uint32_t)(uintptr_t)items;
        *(uint32_t *)(desc + 4) = (uint32_t)n;
        uint8_t *hb = (uint8_t *)crt_malloc(0x20);
        *(uint32_t *)hb = st.range(1, 8); // [p-4]: read + DEC, value unused
        *(uint32_t *)(obj + 0x6c) = (uint32_t)(uintptr_t)desc;
        *(uint32_t *)(obj + 0x70) = (uint32_t)n;  // 004db15c gate: the count
                                                  // mirrors desc+4 on the object
        *(uint32_t *)(obj + 0x74) = (uint32_t)(uintptr_t)(hb + 4);
    }
    void *r = st.call<Fn>(obj, 0);        // flags&1 = 0 (arena self)
    st.ret((uint32_t)(r == (void *)obj));
    *(uint32_t *)(obj + 0x6c) = 0;        // normalize the freed heap ptrs
    *(uint32_t *)(obj + 0x70) = 0;
    *(uint32_t *)(obj + 0x74) = 0;
}

// 0x004a3670 CSectorMap_Destroy (world.cpp:28453; thiscall ECX = slot address
// {CDynArray hdr*, flat pool, pool count}, plain RET; pack asm
// 004a3670-b4 THIS session): Mem_Free([slot+4]) UNCONDITIONALLY (0x00523220,
// free(NULL) is the no-op arm); hdr = [slot]; store 0 at [slot+4]/[slot+8];
// if hdr: if [hdr] Mem_Free([hdr]) (the entry array), Mem_Free(hdr); store 0
// at [slot].
// Arms (%3): 0 = all-NULL slot (all frees hit NULL); 1 = heap header with a
// heap entry array + heap pool (all three freed inside the call); 2 = heap
// header, entry array NULL. The slot always ends {0,0,0}, so the compared
// buffer is identical by construction; the initial junk (count) is drawn per
// case and must simply be untouched or zeroed the same way on both sides.
// st.ignore the SmartHeap block (Q52) for the heap arms.
RE_SELFTEST(0x004a3670, "CSectorMap_Destroy", 9)
{
    typedef void (__attribute__((thiscall)) *Fn)(void *slot);
    st.ignore(0x0056f920, 0x400);
    uint8_t *slot = (uint8_t *)st.buf(0, 0x10);
    st.fill(slot, 0x10);
    *(uint32_t *)(slot + 0) = 0;
    *(uint32_t *)(slot + 4) = 0;          // pool must be freeable
    *(uint32_t *)(slot + 8) = st.range(0, 0x7fffffff);
    int32_t arm = (int32_t)(st.index % 3);
    if (arm != 0) {
        uint8_t *hdr = (uint8_t *)crt_malloc(0x18);   // CDynArray header
        memset(hdr, 0, 0x18);
        if (arm == 1) {
            *(uint32_t *)hdr = (uint32_t)(uintptr_t)crt_malloc(0x30);
            *(uint32_t *)(slot + 4) = (uint32_t)(uintptr_t)crt_malloc(0x20);
        }
        *(uint32_t *)slot = (uint32_t)(uintptr_t)hdr;
    }
    st.call<Fn>(slot);
    st.ret((uint32_t)(*(uint32_t *)(slot + 0) == 0));
    st.ret((uint32_t)(*(uint32_t *)(slot + 4) == 0));
    st.ret((uint32_t)(*(uint32_t *)(slot + 8) == 0));
}

// 0x004a3320 CSectorMap_ExpandByNeighborhoodRadius (world.cpp:28304; thiscall
// ECX = slot address {CDynArray hdr*, flat pool, pool count}, stack {radius},
// RET 4; pack asm 004a3320-004a3667 THIS session). Header = {pData, nCount,
// elem, cap, grow, bZeroInit} (004a3372-8d stores elem 12 / cap 0x100 / grow
// 0x40). Chain: [slot] NULL or hdr nCount 0 -> return 1 BEFORE any heap work
// (004a333c); else new header malloc(0x18) + buffer malloc(0xc00)
// (004a3344-8d; the allocator-fail tails 004a3367-70 and the return-0 at
// 004a338f cannot be forced from the harness and are not driven). Per old
// entry: x = key >> 16 (SAR 004a33c6), z = (int16)key (MOVSX 004a33c3);
// x-r > x+r skips the entry (004a33d9 JG - NEGATIVE radius kills every
// entry); for (xi,zi) in [x-r..x+r] x [z-r..z+r] (inclusive double loop) call
// CStaticPropCellMap_BinarySearchCell 0x004dae50 (thiscall ECX = SLOT
// address, RET 4; Ghidra THIS session: exact-key binary search over *slot's
// header, SIGNED int key comparison) with key ((uint32)xi << 16) |
// ((uint32)zi & 0xffff). On a hit: if no newHdr entry carries the OLD entry's
// key, malloc(fc*4) and copy found->pObjects with an UNCONDITIONAL REP
// MOVSD/MOVSB (004a3479/0x004a3486 - found->pObjects NULL && fc>0 faults in
// the original too), then CDynArray_InsertAt 0x00409c40 (thiscall newHdr,
// &tri, pos -1 = append; its result is IGNORED - quirk kept). Else merge:
// CRT_realloc 0x005231c0 the dest array to (dest->count + fc)*4, skip on
// failure, then append each found id not already present - fc and
// dest->count are RE-READ per source item (004a3509/004a34c8). Then free the
// old hdr->pData and hdr (004a3565-7b), [slot] = newHdr (004a3583),
// CRT_qsort 0x00528530 (nCount, 0xc, comparator 0x004daeb0 - the ORIGINAL VA
// in both builds); sum the counts; Mem_Free([slot+4]) (old flat pool, NULL
// here), [slot+8] = 0, malloc(total*4) stored UNCONDITIONALLY at [slot+4]
// (004a35ef; its failure tail 004a364f not forceable), [slot+8] = total;
// flatten: per entry copy pObjects into the pool cursor (UNCONDITIONAL
// copies again), Mem_Free(e->m_ppObjects), point it at its slice; return 1
// (004a3640).
// Arms (%4): 0 = header NULL (early return 1, slot bytes untouched);
// 1 = ARENA header with nCount 0 (same early return; the header is never
// freed on that path, so an arena header is safe); 2 = heap header, 1..4
// entries, radius -1/-2 (the 004a33d9 skip arm) or 0 (self-cell lookup;
// counts 0..2, so malloc(0) cbufs and their per-entry free ARE driven);
// 3 = heap header, 1..7 entries with distinct sorted x (0..7) and z (0..7),
// counts 1..2, radius 0..4: dense neighborhoods -> cross-cell inserts (the
// copy comes from ANOTHER entry's array), merge with CRT_realloc, and the
// dedupe. Entry pObjects point into an ARENA ids block (read-only: the
// arrays the function frees are all ones it malloc-ed itself; the old
// header and old entry array are heap). [slot+4] starts NULL (freed
// unconditionally on the full path).
// NOT driven (why): a count-0 old entry whose cell is found inside ANOTHER
// entry's window - insert malloc(0) followed by merge-realloc of that
// size-0 block - made the ORIGINAL side NONDET in session 385: two identical
// original passes ended with different pool content (a recycled-heap pointer
// where the copy should have been). arm 3 therefore draws counts 1..2 and
// arm 2 never searches cross-cell; see docs/reviews/FABLE_QUEUE.md Q54.
// Comparison after the call: EAX; the new header's nCount; per entry key,
// count and DEREFERENCED object ids; [slot+8] and the dereferenced flat
// pool; then the two fresh heap pointers in the compared slot buffer are
// scrubbed to 0 (heap addresses differ per side - the st_d3dapp.cpp:421
// normalize pattern). Nothing heap-derived (raw pointers, arena-relative
// offsets) may enter a compared value: those wobble between runs (385).
// st.ignore the SmartHeap block (Q52).
RE_SELFTEST(0x004a3320, "CSectorMap_ExpandByNeighborhoodRadius", 24)
{
    typedef int32_t (__attribute__((thiscall)) *Fn)(void *slot, int32_t radius);
    st.ignore(0x0056f920, 0x400);
    uint8_t *slot = (uint8_t *)st.buf(0, 0x10);
    st.fill(slot, 0x10);
    *(uint32_t *)(slot + 0) = 0;
    *(uint32_t *)(slot + 4) = 0;          // old flat pool: freed -> NULL
    *(uint32_t *)(slot + 8) = st.range(0, 0xffff);
    int32_t arm = (int32_t)(st.index % 4);
    int32_t radius = 0;
    if (arm == 1) {
        uint8_t *hdr = (uint8_t *)st.buf(1, 0x18);   // nCount 0: the header is
        memset(hdr, 0, 0x18);                       // NEVER freed on this arm
        *(uint32_t *)(hdr + 0) = (uint32_t)(uintptr_t)st.buf(2, 0x80);
        *(uint32_t *)(hdr + 8) = 12;
        *(uint32_t *)slot = (uint32_t)(uintptr_t)hdr;
    } else if (arm >= 2) {
        int32_t n = (arm == 2) ? (int32_t)st.range(1, 4) : (int32_t)st.range(1, 7);
        int32_t rsel = (int32_t)st.range(0, 6);
        radius = (arm == 2) ? ((rsel < 2) ? -(rsel + 1) : 0)
                            : (int32_t)st.range(0, 4);
        uint8_t *ents = (uint8_t *)crt_malloc((size_t)n * 12);
        uint32_t *ids = (uint32_t *)st.buf(3, 8 * 4 * 8);
        st.fill(ids, 8 * 4 * 8);
        // Pinned id blocks (session 385): object ids are then stable known
        // constants, so a stray/uninitialized copy shows up as a non-AA77
        // dword in the FAIL dump instead of hiding among random values.
        for (int32_t q = 0; q < 8; ++q)
            for (int32_t j = 0; j < 3; ++j)
                ids[q * 8 + j] = 0xAA770000u ^ (uint32_t)(q * 0x100 + j);
        int32_t px = -1;
        for (int32_t i = 0; i < n; ++i) {
            int32_t x = (int32_t)st.range(0, 7);
            if (x <= px) x = px + 1;      // distinct sorted x -> keys ascend
            px = x;
            int32_t z = (int32_t)st.range(0, 7);
            uint32_t key = ((uint32_t)(uint32_t)x << 16) | ((uint32_t)z & 0xffffu);
            int32_t fc = (arm == 3) ? (int32_t)st.range(1, 2)
                                    : (int32_t)st.range(0, 2);
            *(uint32_t *)(ents + i * 12 + 0) = key;
            *(uint32_t *)(ents + i * 12 + 4) = (uint32_t)fc;
            *(uint32_t *)(ents + i * 12 + 8) =
                (uint32_t)(uintptr_t)(ids + i * 8);   // arena ids, read only
        }
        uint8_t *hdr = (uint8_t *)crt_malloc(0x18);   // freed by the call
        memset(hdr, 0, 0x18);
        *(uint32_t *)(hdr + 0)  = (uint32_t)(uintptr_t)ents; // freed too
        *(uint32_t *)(hdr + 4)  = (uint32_t)n;
        *(uint32_t *)(hdr + 8)  = 12;
        *(uint32_t *)(hdr + 12) = (uint32_t)n;
        *(uint32_t *)slot = (uint32_t)(uintptr_t)hdr;
    }
    st.ret(st.call<Fn>(slot, radius));
    if (arm <= 1) { st.ret(*(uint32_t *)(slot + 8)); return; }
    uint32_t h2 = *(uint32_t *)(slot + 0);
    st.ret((uint32_t)(h2 != 0));
    // Content snapshot (kept from the session-385 hunt): the harness prints
    // compared buffers on any difference, which localizes the bad dword.
    uint8_t *blob = (uint8_t *)st.buf(4, 0x100);
    uint32_t nEnt = h2 ? *(uint32_t *)(h2 + 4) : 0;
    uint32_t earr = h2 ? *(uint32_t *)(h2 + 0) : 0;
    uint32_t poolp = *(uint32_t *)(slot + 4);
    uint32_t poolCnt = *(uint32_t *)(slot + 8);
    st.ret((uint32_t)nEnt);
    st.ret((uint32_t)(earr != 0));
    if (nEnt > 6) nEnt = 6;
    for (uint32_t i = 0; i < nEnt; ++i) {
        uint32_t e = earr + i * 12;
        uint32_t po = *(uint32_t *)(e + 8);
        *(uint32_t *)(blob + i * 24 + 0)  = *(uint32_t *)(e + 0);  // key
        *(uint32_t *)(blob + i * 24 + 4)  = *(uint32_t *)(e + 4);  // count
        uint32_t c = *(uint32_t *)(e + 4);
        for (uint32_t j = 0; j < c && j < 4; ++j)
            *(uint32_t *)(blob + i * 24 + 16 + j * 4) =
                po ? *(uint32_t *)(po + j * 4) : 0x55555555u;
        st.ret(*(uint32_t *)(e + 0));
        st.ret(*(uint32_t *)(e + 4));
    }
    st.ret(poolCnt);
    for (uint32_t i = 0; i < poolCnt && i < 24; ++i)
        *(uint32_t *)(blob + 0x90 + i * 4) =
            poolp ? *(uint32_t *)(poolp + i * 4) : 0x66666666u;
    if (poolp != 0 && poolCnt <= 24)
        st.ret_bytes((const void *)(uintptr_t)poolp, (size_t)poolCnt * 4);
    *(uint32_t *)(slot + 0) = 0;          // scrub the fresh heap pointers
    *(uint32_t *)(slot + 4) = 0;
    *(uint32_t *)(slot + 8) = 0;
}

// ===========================================================================
// M142l-1 chunk 2d: CUi tree-node micro-methods (fixtures are raw st.buf
// byte blocks; the +0x100 read of the WorldObjectNode tests is made
// in-bounds by sizing the node buffer 0x104 and pinning the dword).

RE_SELFTEST(0x00484420, "CUiComponentNode_GetTypeIndex", 100) {
    uint8_t *self = (uint8_t *)st.buf(0, 0x118);
    st.fill(self, 0x118);
    st.call<int32_t (__attribute__((thiscall)) *)(void *)>(self);
}

RE_SELFTEST(0x00484470, "CUiComponentNode_DetachComponent", 200) {
    uint8_t *self = (uint8_t *)st.buf(0, 0x118);
    st.fill(self, 0x118);
    uint8_t *comp = (uint8_t *)st.buf(1, 0x150);
    st.fill(comp, 0x150);
    *(uint32_t *)(self + 0x100) = (st.range(0, 2) == 0)
                                      ? 0u : (uint32_t)(uintptr_t)comp;
    st.call<void (__attribute__((thiscall)) *)(void *)>(self);
}

RE_SELFTEST(0x00484490, "CUiComponentNode_ComponentIs", 200) {
    uint8_t *self = (uint8_t *)st.buf(0, 0x118);
    st.fill(self, 0x118);
    uint8_t *comp = (uint8_t *)st.buf(1, 0x10);
    uint8_t *other = (uint8_t *)st.buf(2, 4);
    if (st.range(0, 1)) *(uint32_t *)(self + 0x100) = (uint32_t)(uintptr_t)comp;
    st.call<int32_t (__attribute__((thiscall)) *)(void *, void *)>(
        self, st.range(0, 1) ? (void *)comp : (void *)other);
}

RE_SELFTEST(0x00484ea0, "CUiWorldObjectNode_DetachObject", 200) {
    uint8_t *self = (uint8_t *)st.buf(0, 0x100);
    st.fill(self, 0x100);
    uint8_t *obj = (uint8_t *)st.buf(1, 0x20);
    st.fill(obj, 0x20);
    *(uint32_t *)(self + 0xfc) = (st.range(0, 2) == 0)
                                     ? 0u : (uint32_t)(uintptr_t)obj;
    st.call<void (__attribute__((thiscall)) *)(void *)>(self);
}

// 0x00484d00: pin the out-of-alloc +0x100 dword to a 0x900-byte table and
// m_pObject to 0..2 so the 11*idx*8 walk stays in bounds (max ~0x6F4); the
// record POINTERS the walk loads are pinned at 0x530+88*i to a filled block
// (else every case faults reading rec+0x48 - the WEAK first run showed that).
RE_SELFTEST(0x00484d00, "CUiWorldObjectNode_GetIndexedShort", 100) {
    uint8_t *self = (uint8_t *)st.buf(0, 0x104);
    st.fill(self, 0x104);
    uint8_t *tab = (uint8_t *)st.buf(1, 0x900);
    st.fill(tab, 0x900);
    uint8_t *rec = (uint8_t *)st.buf(2, 0x80);
    st.fill(rec, 0x80);
    for (int i = 0; i < 3; ++i)
        *(uint32_t *)(tab + 0x530 + i * 88) = (uint32_t)(uintptr_t)(rec + 0x10 * i);
    *(uint32_t *)(self + 0xfc) = (uint32_t)st.range(0, 2);
    *(uint32_t *)(self + 0x100) = (uint32_t)(uintptr_t)tab;
    // M143r-1 (review 1126 blind row): the return was DROPPED, so the MOVSX of
    // the WORD at rec+0x48 (0x00484d19, sign-extend into EAX) and the whole
    // 11v-stride-0x58 walk were unobservable: a wrong index or an unsigned
    // half-word load passed. st.ret now compares the int32 result.
    st.ret(st.call<int32_t (__attribute__((thiscall)) *)(void *)>(self));
}

// 0x00484d20: cmd mix 0x14 (store arm + random stateFlags bit 0x100000),
// 0x11 (SoundPlayChannel 0x9c + vtable +0x24 call - both run 1998 code on
// BOTH sides, the harness installs no hooks), other/no-op. g_SoundMgr raw
// -store pinned to a zeroed mock; vftable = real 0x0053c920.
// M144-29: the bit 0x100000 arm (00484d55 JZ taken -> SoundPlayChannel(...,
// 0xc) at 00484d57-5f, NO store to base+0x518) was unreachable: the test
// cleared the bit in every case. Now 1/3 of the 0x14 cases SET the bit.
RE_SELFTEST(0x00484d20, "CUiWorldObjectNode_OnControlChar", 200) {
    uint8_t *self = (uint8_t *)st.buf(0, 0x104);
    st.fill(self, 0x104);
    *(uint32_t *)(self + 0x00) = 0x0053c920u;
    uint8_t *base = (uint8_t *)st.buf(1, 0x520);
    st.fill(base, 0x520);
    *(uint32_t *)(self + 0x100) = (uint32_t)(uintptr_t)base;
    uint8_t *cmd = (uint8_t *)st.buf(2, 4);
    uint32_t pick = st.range(0, 5);
    cmd[0] = (uint8_t)((pick == 0) ? 0x11u : (pick <= 4u ? 0x14u : 0x00u));
    if (st.range(0, 2) == 0) *(uint32_t *)(self + 0x20) |= 0x00100000u;
    else *(uint32_t *)(self + 0x20) &= ~0x00100000u;   // OFF: store arm to base+0x518
    *(uint32_t *)(uintptr_t)0x005b78c8u = (uint32_t)(uintptr_t)st.buf(3, 0x900);
    st.call<void (__attribute__((thiscall)) *)(void *, uint32_t, const void *)>(
        self, st.rand(), cmd);
}

// 0x00481d80 (33 B, world.cpp:31168): walk self+0x0c firstChild -> child
// +0x08 nextSibling chain, CALL [child vtable +0x08](child, arg1), RET 4.
// M143q-5 (review 1126 blind row): children used the REAL base vtable
// 0x0053c610 (slot +0x08 = the 1998 0x00481d80 itself) with child+0x0c == 0,
// so every virtual call was an immediate no-op - a wrong chain step or a
// dropped arg could not fail. Now children carry a MOCK vtable whose +0x08
// is a recording stub that marks the child and stores the forwarded arg
// pointer (child buffers are st.buf -> compared), so the walk (which child,
// how often, which arg) is fully observable. arm 3 keeps the real-vtable
// child so the 1998 no-op-recursion leg still runs on both sides.
static void __attribute__((thiscall)) stApply_rec(uint8_t *self, void *arg)
{
    *(uint32_t *)(self + 0x10) = 0x5A7A11CEu;                    // "visited by slot +0x08"
    *(uint32_t *)(self + 0x14) = (uint32_t)(uintptr_t)arg;       // forwarded arg1
}
RE_SELFTEST(0x00481d80, "CUiTreeNode_ApplyToChildren", 200) {
    uint8_t *self = (uint8_t *)st.buf(0, 0x100);
    st.fill(self, 0x100);
    uint8_t *vtbl = (uint8_t *)st.buf(4, 0x60);                  // mock vtable, slot +0x08
    memset(vtbl, 0, 0x60);
    *(void **)(vtbl + 0x08) = (void *)&stApply_rec;
    uint8_t *c1 = (uint8_t *)st.buf(1, 0x100);                   // zeroed, then pinned chain
    uint8_t *c2 = (uint8_t *)st.buf(2, 0x100);
    int arm = (int)st.range(0, 3);      // 0 no child, 1 one child, 2 chain x2, 3 real vtable
    uint32_t kidVt = (arm == 3) ? 0x0053c610u : (uint32_t)(uintptr_t)vtbl;
    *(uint32_t *)(c1 + 0x00) = kidVt;
    *(uint32_t *)(c1 + 0x08) = (arm == 2) ? (uint32_t)(uintptr_t)c2 : 0u;
    *(uint32_t *)(c1 + 0x0c) = 0;
    *(uint32_t *)(c2 + 0x00) = kidVt;
    *(uint32_t *)(c2 + 0x08) = 0;
    *(uint32_t *)(c2 + 0x0c) = 0;
    *(uint32_t *)(self + 0x0c) = (arm == 0) ? 0u : (uint32_t)(uintptr_t)c1;
    void *arg = st.buf(3, 8);
    st.call<void (__attribute__((thiscall)) *)(void *, void *)>(self, arg);
    st.ret(*(uint32_t *)(c1 + 0x14) == (arm <= 2 ? (uint32_t)(uintptr_t)arg : 0u));
    st.ret(*(uint32_t *)(c2 + 0x14) == (arm == 2 ? (uint32_t)(uintptr_t)arg : 0u));
}

RE_SELFTEST(0x00482490, "CUiFortressNode_DetachFortress", 200) {
    uint8_t *self = (uint8_t *)st.buf(0, 0x108);
    st.fill(self, 0x108);
    uint8_t *fort = (uint8_t *)st.buf(1, 0x40);
    st.fill(fort, 0x40);
    *(uint32_t *)(self + 0xfc) = (st.range(0, 2) == 0) ? 0u : (uint32_t)(uintptr_t)fort;
    st.call<void (__attribute__((thiscall)) *)(void *)>(self);
}

RE_SELFTEST(0x00485950, "CUiBuildUnitNode_GetDefIndex", 100) {
    uint8_t *self = (uint8_t *)st.buf(0, 0x100);
    st.fill(self, 0x100);
    st.call<int32_t (__attribute__((thiscall)) *)(void *)>(self);
}

// 0x004854b0 tail-calls CEditorPlacedObject_ComputeScreenBoundingBox (1998
// code both sides); zeroed mock object -> def index 0, real .data def table
// read identically. g_pCameraController_0x5bde80 pinned to a zeroed mock so
// the projection path enters (first WEAK run faulted at 0044f88c in >half
// the cases); the NULL-object arm stays the MAJORITY (2/3) so total faults
// remain a minority even where the mock camera is not enough.
// M145-38 (blind row 615, "indistinguishable from returning 0" half): the
// obj NULL arm returns 0 via 004854cc XOR EAX/RET 8 (asm verified in
// M144-29) and the delegation returns the 1998 tail call's EAX; st.ret now
// compares it, so a body that drops the tail call (or its EAX) fails.
RE_SELFTEST(0x004854b0, "CUiWorldObjectNode_Compute3DBracket", 200) {
    uint8_t *self = (uint8_t *)st.buf(0, 0x100);
    st.fill(self, 0x100);
    uint8_t *obj = (uint8_t *)st.buf(1, 0x200);
    *(uint32_t *)(self + 0xfc) = (st.range(0, 2) == 0) ? (uint32_t)(uintptr_t)obj : 0u;
    int32_t *rect = (int32_t *)st.buf(2, 0x10);
    int32_t *mn = (int32_t *)st.buf(3, 0x10);
    *(uint32_t *)(uintptr_t)0x005bde80u = (uint32_t)(uintptr_t)st.buf(4, 0x400);
    st.ret(st.call<int32_t (__attribute__((thiscall)) *)(void *, int32_t *, int32_t *)>(self, rect, mn));
}

// 0x004854e0: gates pinned ON, rect +0xe4..0xf0 built around the pick so
// both hit and miss stores run; out buffer compared.
// M144-29: earlier every case forced all three entry gates ON and used only
// non-negative coordinates, so the gate-fail returns at 004854e5/ec/f6 and
// the SIGNED JL/JG bound tests never saw negative values. arm (st.range(0,6))
// 0-3 ON, 4 clear bit 0 (004854e3 TEST AL,1), 5 clear 0x40000 (004854e7),
// 6 zero [self+0xe0]; the rect now straddles 0 (-30..+40) so all four
// comparisons run on negatives too. M145-38: st.ret compares EAX as well
// (1 = hit with the out stores, 0 = gate-fail or miss epilogue 00485539),
// so a wrong return value with right stores now fails.
RE_SELFTEST(0x004854e0, "CUiWorldObjectNode_HitTest3DBracket", 300) {
    uint8_t *self = (uint8_t *)st.buf(0, 0x100);
    st.fill(self, 0x100);
    *(uint32_t *)(self + 0x20) |= 0x00040001u;
    *(uint32_t *)(self + 0xe0) = 1;
    uint32_t arm = st.range(0, 6);
    if (arm == 4) *(uint32_t *)(self + 0x20) &= ~0x1u;
    else if (arm == 5) *(uint32_t *)(self + 0x20) &= ~0x40000u;
    else if (arm == 6) *(uint32_t *)(self + 0xe0) = 0;
    int32_t x0 = (int32_t)st.range(0, 20) - 30, x1 = x0 + (int32_t)st.range(1, 70);
    int32_t y0 = (int32_t)st.range(0, 20) - 30, y1 = y0 + (int32_t)st.range(1, 70);
    *(int32_t *)(self + 0xe4) = x0; *(int32_t *)(self + 0xec) = x1;
    *(int32_t *)(self + 0xe8) = y0; *(int32_t *)(self + 0xf0) = y1;
    // (st.range bounds are uint32: shift a 0-based range by x0/y1 instead)
    int32_t mx = st.range(0, 1) ? (int32_t)st.range(0, x1 - x0) + x0
                                : (int32_t)st.range(0, 60) - 30;
    int32_t my = st.range(0, 1) ? (int32_t)st.range(0, y1 - y0) + y0
                                : (int32_t)st.range(0, 60) - 30;
    uint8_t *out = (uint8_t *)st.buf(1, 0x10);
    st.ret(st.call<int32_t (__attribute__((thiscall)) *)(void *, int32_t, int32_t, void **)>(
        self, mx, my, (void **)out));
}

// M145-39 (review row 621): the row's "missing st.ret" half was REAL - the call
// result was dropped, so a rebuild that ignored the visible gate returned an
// unchecked EAX. asm read THIS session: 00485e50 TEST byte [ECX+0x20],0x1 /
// 00485e54 MOV EAX,[ESP+0x4] (arg1) / 00485e58 JZ / 00485e5a ADD EAX,0x4 /
// 00485e5d RET 0x4, i.e. EAX = y + (visible ? 4 : 0). The visible byte bit 0 is
// now pinned by an arm (st.fill gave it only ~50%) and the return is st.ret'd.
// The row's "st.range(-1000,1000) negative bound" half is STALE: the draw is the
// signed pattern st.range(0,2000)-1000.
RE_SELFTEST(0x00485e50, "CUiSeparatorNode_LayoutNode", 100) {
    uint8_t *self = (uint8_t *)st.buf(0, 0x100);
    st.fill(self, 0x100);
    if (st.range(0, 1)) *(uint8_t *)(self + 0x20) |= 1u;        // 00485e50 leg ON
    else                *(uint8_t *)(self + 0x20) &= (uint8_t)~1u;
    int32_t y = (int32_t)st.range(0, 2000) - 1000;
    st.ret(st.call<int32_t (__attribute__((thiscall)) *)(void *, int32_t)>(self, y));
}

// M145-39 (review row 622): "does not wrap st.call in st.ret" was REAL. asm read
// THIS session: 00485ef0 TEST byte [ECX+0x20],0x1 / 00485ef4 MOV EAX,[ESP+0x8]
// (= E+0x4, the SECOND argument baseY) / 00485ef8 JZ / 00485efa ADD EAX,0x4 /
// 00485efd RET 0x14; no argument is stored, so the returned baseY(+4) is the
// whole observable. Now the visible bit is pinned by an arm and EAX is st.ret'd.
// The negative-bound half is STALE (signed pattern draw).
RE_SELFTEST(0x00485ef0, "CUiSeparatorNode_HitTestNode", 100) {
    uint8_t *self = (uint8_t *)st.buf(0, 0x100);
    st.fill(self, 0x100);
    if (st.range(0, 1)) *(uint8_t *)(self + 0x20) |= 1u;        // 00485ef0 leg ON
    else                *(uint8_t *)(self + 0x20) &= (uint8_t)~1u;
    st.ret(st.call<int32_t (__attribute__((thiscall)) *)(void *, int32_t, int32_t, int32_t, int32_t, void **)>(
        self, (int32_t)((int32_t)st.range(0, 1000) - 500), (int32_t)((int32_t)st.range(0, 1000) - 500),
        (int32_t)((int32_t)st.range(0, 1000) - 500), (int32_t)((int32_t)st.range(0, 1000) - 500), (void **)st.buf(1, 4)));
}

// ---- M142l-1 chunk 3 (session 554) ----
RE_SELFTEST(0x00488a60, "CUiInfoPanelButtonNode_CheckVisibilityChain", 100) {
    uint8_t *self = (uint8_t *)st.buf(0, 0x108);
    st.fill(self, 0x108);
    st.call<int32_t (__attribute__((thiscall)) *)(void *)>(self);
}

// vtable 0x0053cb50 +0x3c: the child chain calls each node's OWN +0x3c; with
// the children pinned to the same vtable the recursion re-enters the 1998
// 0x00488a70 on BOTH sides (harness installs no hooks) - chain depth 0/1/2.
// M145-39 (review row 626): the row is TRUE. asm read THIS session: 00488a71
// ESI = [ECX+0xc] (firstChild), 00488a76 MOV [ECX+0x100],0, then the sibling loop
// 00488a82 MOV EAX,[ESI] / 00488a86 CALL [EAX+0x3c] / 00488a89 MOV ESI,[ESI+0x8]
// (m_pNextSibling) / 00488a8c TEST / 00488a8e JNZ 0x00488a82. Every earlier body
// pinned c1+0x08 and c2+0x08 to 0, so the back-edge never ran and a missing loop
// or a wrong sibling offset was invisible. Arms now: 0 no child, 1 one child,
// 2 the two-child sibling chain c1 -> c2 (back-edge taken once: c2+0x100 cleared
// and c2's +0x3c called), 3 that chain PLUS one level of depth (c1 firstChild =
// c3, whose own clear/loop runs). Nodes keep the real vtable 0x0053cb50 so the
// +0x3c call re-enters the 1998 0x00488a70 on BOTH sides (harness = no hooks).
RE_SELFTEST(0x00488a70, "CUiInfoPanelButtonNode_ClearSelectionState", 200) {
    uint8_t *self = (uint8_t *)st.buf(0, 0x110);
    st.fill(self, 0x110);
    *(uint32_t *)(self + 0x00) = 0x0053cb50u;
    uint8_t *c1 = (uint8_t *)st.buf(1, 0x110);
    uint8_t *c2 = (uint8_t *)st.buf(2, 0x110);
    uint8_t *c3 = (uint8_t *)st.buf(3, 0x110);
    *(uint32_t *)(c1 + 0x00) = 0x0053cb50u;
    *(uint32_t *)(c2 + 0x00) = 0x0053cb50u;
    *(uint32_t *)(c3 + 0x00) = 0x0053cb50u;
    *(uint32_t *)(c1 + 0x08) = 0; *(uint32_t *)(c2 + 0x08) = 0; *(uint32_t *)(c3 + 0x08) = 0;
    *(uint32_t *)(c1 + 0x0c) = 0; *(uint32_t *)(c2 + 0x0c) = 0; *(uint32_t *)(c3 + 0x0c) = 0;
    *(uint32_t *)(c1 + 0x100) = st.range(1, 0xffff);              // cleared by the walk
    *(uint32_t *)(c2 + 0x100) = st.range(1, 0xffff);
    *(uint32_t *)(c3 + 0x100) = st.range(1, 0xffff);
    uint32_t arm = st.range(0, 3);
    if (arm >= 2) *(uint32_t *)(c1 + 0x08) = (uint32_t)(uintptr_t)c2;   // 00488a89 leg
    if (arm == 3) *(uint32_t *)(c1 + 0x0c) = (uint32_t)(uintptr_t)c3;   // depth 2
    *(uint32_t *)(self + 0x0c) = (arm == 0) ? 0u : (uint32_t)(uintptr_t)c1;
    st.call<void (__attribute__((thiscall)) *)(void *)>(self);
}

RE_SELFTEST(0x00484a00, "CUiComponentNode_OnSelectionChanged", 200) {
    uint8_t *self = (uint8_t *)st.buf(0, 0x118);
    st.fill(self, 0x118);
    uint8_t *comp = (uint8_t *)st.buf(1, 0x180);
    st.fill(comp, 0x180);
    *(uint32_t *)(self + 0x100) = (st.range(0, 3) == 0) ? 0u : (uint32_t)(uintptr_t)comp;
    st.call<void (__attribute__((thiscall)) *)(void *)>(self);
}

// 0x00484a30: mode ladder over the three gates + the NULL-component arm
// (first WEAK run: zeroing 0x005bde80 made the callee fault at 00445307 in
// 131/200 - the CALL arms now keep a non-NULL controller block; its [+0]
// targetFortress dword is the one 00445302-21 NULL-checks, 0 = clean return).
// The CALL arms run the 1998 Comp_ComputeScreenBounds 0x00445230 on both
// sides (harness installs no hooks). M143q-8 (review 1126 blind row): the
// body dropped the int32_t return value (no st.ret), and cam[+0] was only
// pinned for nMode 4, so in modes 2/3/5 the callee hit its JZ early return
// at 0044586e without writing rect/pSize - return-value regressions in the
// gate OR-chain (world.cpp:31500-502) were invisible. Now the controller
// dword cam[+0] and comp+0x3f0 carry the fortress block in EVERY mode (the
// mode-4 pinning recipe, zeroed matrices = deterministic), so the
// horizon+projection block runs and WRITES rect/pSize in modes 2,3,4,5, and
// the return value is st.ret'd.
RE_SELFTEST(0x00484a30, "CUiComponentNode_Compute3DBracket", 240) {
    uint8_t *self = (uint8_t *)st.buf(0, 0x118);
    st.fill(self, 0x118);
    uint8_t *comp = (uint8_t *)st.buf(1, 0x800);                  // zeroed
    uint8_t *def  = (uint8_t *)st.buf(2, 0x100);                  // zeroed def
    uint8_t *pm   = (uint8_t *)st.buf(3, 0x40);                   // parentMatrix, zeroed
    uint8_t *cam  = (uint8_t *)st.buf(4, 0x10);                   // controller block
    uint8_t *fort = (uint8_t *)st.buf(5, 0x1000);                 // zeroed fortress stand-in
    int32_t *rect = (int32_t *)st.buf(6, 0x10);
    int32_t *pSize = (int32_t *)st.buf(7, 4);
    int nMode = (int)st.range(0, 5);
    *(uint32_t *)(comp + 0x54c) = (uint32_t)(uintptr_t)def;       // def (00445302-21 path)
    *(uint32_t *)(comp + 0x088) = (uint32_t)(uintptr_t)pm;        // parentMatrix
    *(uint32_t *)(uintptr_t)0x005bde80u = (uint32_t)(uintptr_t)cam;
    *(uint32_t *)cam = (uint32_t)(uintptr_t)fort;                 // no JZ 0044586e in CALL modes
    *(uint32_t *)(comp + 0x3f0) = (uint32_t)(uintptr_t)fort;      // fortress back-ref for the block
    *(uint32_t *)(self + 0x100) = (nMode == 0) ? 0u : (uint32_t)(uintptr_t)comp;
    g_pActiveUiNode_5b6ed8 = (nMode == 3) ? (void *)(uintptr_t)self : (void *)0;
    g_pHoveredComponent = (nMode == 4)
        ? (CFortressComponent *)(uintptr_t)comp : (CFortressComponent *)0;
    if (nMode == 2) *(uint32_t *)(self + 0x20) |= 0x40u;          // flags gate via bit 6
    else if (nMode == 5) *(uint32_t *)(self + 0x20) |= 0x80u;     // bit 7
    else *(uint32_t *)(self + 0x20) &= ~0xc0u;                    // modes 0/1/3/4: flags gate off
    st.ret(st.call<int32_t (__attribute__((thiscall)) *)(void *, int32_t *, int32_t *)>(
        self, rect, pSize));
}

// vtable 0x0053c840 +0x08: gate legs (flags bits 7+11) are random from the
// fill; the child walk always runs - child pinned to the BASE vtable
// 0x0053c610 so its +0x08 is the 1998 0x00481d80 on both sides (depth 1).
RE_SELFTEST(0x004849b0, "CUiComponentNode_ApplyArgToComponentAndChildren", 200) {
    uint8_t *self = (uint8_t *)st.buf(0, 0x118);
    st.fill(self, 0x118);
    uint8_t *comp = (uint8_t *)st.buf(1, 0x200);
    st.fill(comp, 0x200);
    *(uint32_t *)(self + 0x100) = (st.range(0, 3) == 0) ? 0u : (uint32_t)(uintptr_t)comp;
    uint8_t *c1 = (uint8_t *)st.buf(2, 0x100);
    *(uint32_t *)(c1 + 0x00) = 0x0053c610u; *(uint32_t *)(c1 + 0x08) = 0; *(uint32_t *)(c1 + 0x0c) = 0;
    *(uint32_t *)(self + 0x0c) = (st.range(0, 2) == 0) ? 0u : (uint32_t)(uintptr_t)c1;
    st.call<void (__attribute__((thiscall)) *)(void *, int32_t)>(
        self, (int32_t)((int32_t)st.range(0, 131072) - 65536));
}

// 0x004836e0: mode ladder 0..7 (NULL fort; all gates off; flags-bit6 call;
// ui-node call; hovered==[fort+0xbc] call; hovered-mismatch no-call;
// flags-bit7 call; two no-call repeats keep the CALL arms a minority). The
// call target CFortress_GetScreenSpaceBoundingRect 0x0043c480 runs as 1998
// code on both sides (harness installs no hooks).
// M143q-6 (review 1126 blind row): the old fort block was 0x1000 bytes and
// fort+0x18 was left 0, so every gate-passing mode (nMode 2/3/4/6, 50% of
// cases) faulted at 0043c490 TEST byte [[fort+0x18]+0x20],2 - paired faults,
// nothing observed. The callee's 7-step loop reads floats at fort+0x3dd0,
// +0x3dd4, +0x3dd8, +0x3ddc (0043c55e-0043c59e, asm THIS session), so the
// block is now 0x4000 bytes and fort+0x18 points at a mock block whose +0x20
// byte carries bit 0x02 (1/4 of the cases leave it clear = the early-return
// leg at 0043c494 JZ -> 0). With the gate armed the callee projects through
// the zeroed static matrices (0x005b71d8 / 0x004a6cd0, deterministic) and
// WRITES rect/pSize in st.buf + returns 1 (0043c668) - now st.ret'd.
RE_SELFTEST(0x004836e0, "CUiFortressNode_Compute3DBracket", 240) {
    uint8_t *self = (uint8_t *)st.buf(0, 0x100);
    st.fill(self, 0x100);
    uint8_t *fort = (uint8_t *)st.buf(1, 0x4000);                 // +0x3dd0 floats must be inside
    memset(fort, 0, 0x4000);
    int32_t *rect = (int32_t *)st.buf(2, 0x10);
    int32_t *pSize = (int32_t *)st.buf(3, 4);
    uint8_t *hov = (uint8_t *)st.buf(4, 0x40);                    // zeroed hovered comp
    *(uint32_t *)(uintptr_t)0x005bde80u = (uint32_t)(uintptr_t)st.buf(5, 8);
    uint8_t *f18 = (uint8_t *)st.buf(6, 0x40);                    // [fort+0x18] block
    memset(f18, 0, 0x40);
    f18[0x20] = (uint8_t)(st.range(0, 3) == 0 ? 0x00 : 0x02);     // 1/4 leg: JZ -> return 0
    int nMode = (int)st.range(0, 7);
    *(uint32_t *)(self + 0xfc) = (nMode == 0) ? 0u : (uint32_t)(uintptr_t)fort;
    g_pActiveUiNode_5b6ed8 = (nMode == 3) ? (void *)(uintptr_t)self : (void *)0;
    g_pHoveredComponent = (nMode == 4 || nMode == 5)
        ? (CFortressComponent *)(uintptr_t)hov : (CFortressComponent *)0;
    *(uint32_t *)(fort + 0xbc) = (nMode == 4) ? (uint32_t)(uintptr_t)hov : 0u;
    *(uint32_t *)(fort + 0x18) = (uint32_t)(uintptr_t)f18;        // 0043c48d MOV EAX,[EDI+0x18]
    if (nMode == 2) *(uint32_t *)(self + 0x20) |= 0x40u;
    else if (nMode == 6) *(uint32_t *)(self + 0x20) |= 0x80u;
    else *(uint32_t *)(self + 0x20) &= ~0xc0u;
    st.ret(st.call<int32_t (__attribute__((thiscall)) *)(void *, int32_t *, int32_t *)>(
        self, rect, pSize));
}

// 0x00483730: mode ladder over (arg1, cmd byte, flags bit2); +0x24 =
// 0x00481090 SelectActivateNode runs as 1998 code on both sides ONLY in
// mode 0 (1/8 of the cases). g_SoundMgr_5b78c8/g_HudState_5b6dfc pinned
// to zeroed mock blocks; the real sound slot is RESTORED after the call so
// the mock never reaches a later free.
// M143q-7 (review 1126 blind row): the old body forced cmd[0] == 0x11 for
// every a1 in {0,1}, so the NOT-equal legs at 00483743 (a1==1) and 0048377c
// (a1==0) were never taken, and self+0x10 was left as st.fill garbage -
// the SelectActivateNode parent deref faulted in pairs. Now modes 0/1 cover
// a1==0 with cmd 0x11 / 0x14, modes 2/3 a1==1 with cmd 0x11 / 0x00 (bit2
// half-random in mode 2: the XOR-8 + g_HudState+0x13e6 WORD store vs the
// !bit2 jump-to-RET), modes 4-7 other a1 (2, 3, 4 and a negative) with both
// cmd bytes represented, and self+0x10 (parent link) is pinned 0.
RE_SELFTEST(0x00483730, "CUiFortressNode_OnCtrlKeyCommand", 160) {
    uint8_t *self = (uint8_t *)st.buf(0, 0x108);
    st.fill(self, 0x108);
    *(uint32_t *)(self + 0x00) = 0x0053c6f0u;
    *(uint32_t *)(self + 0x10) = 0u;                              // parent link (0x00481090 walk)
    uint8_t *cmd = (uint8_t *)st.buf(1, 8);
    uint8_t *snd = (uint8_t *)st.buf(2, 0x400);                   // zeroed manager
    uint8_t *hud = (uint8_t *)st.buf(3, 0x1408);
    uint8_t *chan = (uint8_t *)st.buf(4, 0x2000);
    memset(chan, 0xff, 0x2000);                                   // soundIdx -1 = no-op cue
    *(uint32_t *)(snd + 0x394) = (uint32_t)(uintptr_t)chan;       // channelTable (st_camera 289-292)
    uint32_t realSnd = *(uint32_t *)(uintptr_t)0x005b78c8u;
    uint32_t realHud = *(uint32_t *)(uintptr_t)0x005b6dfcu;
    int nMode = (int)st.range(0, 7);
    static const int32_t kA1[8] = { 0, 0, 1, 1, 2, 3, 4, -3 };
    cmd[0] = (uint8_t)((nMode & 1) == 0 ? 0x11u : (uint8_t)st.range(0x12, 0x20));
    if (nMode == 2) { if (st.range(0, 1)) *(uint32_t *)(self + 0x20) |= 4u;
                      else *(uint32_t *)(self + 0x20) &= ~4u; }
    *(uint32_t *)(uintptr_t)0x005b78c8u = (uint32_t)(uintptr_t)snd;
    *(uint32_t *)(uintptr_t)0x005b6dfcu = (uint32_t)(uintptr_t)hud;
    st.call<void (__attribute__((thiscall)) *)(void *, int32_t, const uint8_t *)>(
        self, kA1[nMode], cmd);
    st.ret(*(uint16_t *)(hud + 0x13e6));                          // the 00483765-6b WORD store
    st.ret(*(uint32_t *)(self + 0x20));                           // bit2 XOR-8 leg or untouched
    *(uint32_t *)(uintptr_t)0x005b78c8u = realSnd;
    *(uint32_t *)(uintptr_t)0x005b6dfcu = realHud;
}

// 0x00486180: buttonId picks a 28-byte rect row in a pinned mock layout
// table A; x0/y0/w and hud height byte 0xE0 are randomised, then the mouse
// is placed inside or outside. Bit 0x20 stays ON in 3/4 of the cases.
// M145-39 (review row 625): the negative-st.range half is STALE - the body draws
// x0/y0/w/mx/my with the signed pattern st.range(0,N)-k. asm read THIS session
// shows what IS observable: the hit stores 004861d9 MOV [EAX],ECX and
// 004861db MOV [EAX+0x8],0 (EAX = arg5 = the out buffer, compared as st.buf 3),
// and EVERY path - hit fall-through and all five early exits 004861e2 - ends in
// 004861e3 XOR EAX,EAX / 004861e6 RET 0x14, so the int32 return is constant 0.
// It is now st.ret'd anyway: a rebuild that returned the hit flag instead of 0
// (the usual transcription slip) fails here.
RE_SELFTEST(0x00486180, "CUiTargetJewelNode_HitTestNode", 300) {
    uint8_t *self = (uint8_t *)st.buf(0, 0x108);
    st.fill(self, 0x108);
    if (st.range(0, 3) == 0) *(uint32_t *)(self + 0x20) &= ~0x20u;
    else *(uint32_t *)(self + 0x20) |= 0x20u;
    int32_t id = (int32_t)st.range(0, 19);
    *(uint32_t *)(self + 0xfc) = (uint32_t)id;
    uint8_t *lay = (uint8_t *)st.buf(1, 0x800);
    st.fill(lay, 0x800);
    uint8_t *rec = lay + 28 * (id + 0x13);
    int32_t x0 = (int32_t)(int16_t)((int32_t)st.range(0, 100) - 40);
    int32_t y0 = (int32_t)(int16_t)((int32_t)st.range(0, 100) - 40);
    int32_t w  = (int32_t)(int16_t)st.range(0, 40);
    *(int16_t *)(void *)(rec + 0) = (int16_t)x0;
    *(int16_t *)(void *)(rec + 2) = (int16_t)y0;
    *(int16_t *)(void *)(rec + 8) = (int16_t)w;
    uint8_t *hudl = (uint8_t *)st.buf(2, 0x100);                  // zeroed
    hudl[0xe0] = (uint8_t)st.range(1, 64);
    *(uint32_t *)(uintptr_t)0x005b1a5cu = (uint32_t)(uintptr_t)lay;
    *(uint32_t *)(uintptr_t)0x005b6e10u = (uint32_t)(uintptr_t)hudl;
    int32_t h = (int32_t)(int8_t)hudl[0xe0];
    int32_t mx = st.range(0, 1) ? x0 + (int32_t)st.range(0, 60) : (int32_t)((int32_t)st.range(0, 220) - 80);
    int32_t my = st.range(0, 1) ? y0 + (int32_t)st.range(0, h + 10) : (int32_t)((int32_t)st.range(0, 220) - 80);
    uint8_t *out = (uint8_t *)st.buf(3, 0x10);
    st.ret(st.call<int32_t (__attribute__((thiscall)) *)(void *, int32_t, int32_t, int32_t, int32_t, void **)>(
        self, (int32_t)((int32_t)st.range(0, 1000) - 500), (int32_t)((int32_t)st.range(0, 1000) - 500), mx, my, (void **)out));
}

// M145-39: child-vtable stand-ins for the UpdateState walks of 0x00486030,
// 0x004857f0 and 0x00485990 (asm read THIS session, same shape in all three:
// CALL [child vtbl+0x50]; then TEST [child+0x20],0x10000000 -> MOV ESI,[child+0x8]
// (sibling read BEFORE the teardown) and PUSH 1; CALL [child vtbl+0x00]).
// A real vtable's slot +0x00 is the scalar-deleting dtor: it Mem_Frees the node,
// so it must not run on an st.buf child (harness pool corruption - session-530
// rule). A mock vtable (an st.buf of pointers) makes those two slot calls land on
// code compiled into THIS DLL, identical on both sides (the harness installs no
// hooks), and the markers land in the compared node buffer.
static void __attribute__((thiscall)) stUi_updAskDel(uint8_t *self)
{
    *(uint32_t *)(self + 0xf8) = 0x05500550u;              // +0x50 really called
    *(uint32_t *)(self + 0x20) |= 0x10000000u;             // now the parent deletes it
}

// 0x00486030: the three globals randomised over the gate table; child pinned
// ZEROED (flags 0) with vtable 0x0053ca70 so its 1998 UpdateState 0x00486030
// runs on both sides and its own +0xc = 0 ends the walk; (the delete arm used to
// be impossible for that reason - the mock vtable above makes it armable without
// ever calling the real Mem_Free-taking dtor).
// M145-39 (review row 623): the row is TRUE. (1) The equality leg 00486059-69
// (MOV EDX,[0x005b7098]; MOV ESI,[ECX+0xfc]; CMP EDX,ESI; JNZ; OR AL,0x80) could
// only fire by luck: self+0xfc came from st.fill while the mode was -1..20. Now
// 1/3 of the cases pin self+0xfc EXACTLY to g_AutoTargetMode with all three gates
// ON (00486036 TEST EAX,EAX / 0048603b CMP -1 / 00486053 TEST EDX,EDX), and 1/3
// pin a mismatching id plus g_bGroupMixed != 0 to take the AND AL,0x7f leg at
// 0048606d. (2) "multi-child traversal and child deletion (0x0048608c-0x004860a0)
// unexercised" was also real: kid+0x08 was always 0 and no child ever gained bit
// 0x10000000. Now 1/2 of the cases chain kid -> kid2 through +0x08 (the loop
// back-edge 004860a7) and 1/3 run the delete branch with the mock-vtable child
// (marker +0x10 = 0xD7E00001 from StNodeDelStub at :8476, and the walk continues
// to kid2 because the sibling was read at 00486093 before the teardown call).
RE_SELFTEST(0x00486030, "CUiTargetJewelNode_UpdateState", 300) {
    uint8_t *self = (uint8_t *)st.buf(0, 0x108);
    st.fill(self, 0x108);
    uint8_t *kid = (uint8_t *)st.buf(1, 0x108);                   // zeroed
    uint8_t *kid2 = (uint8_t *)st.buf(2, 0x108);                  // zeroed
    uint8_t *kvt = (uint8_t *)st.buf(3, 0x100);                   // mock child vtable
    *(uint32_t *)(kvt + 0x00) = (uint32_t)(uintptr_t)&StNodeDelStub;
    *(uint32_t *)(kvt + 0x50) = (uint32_t)(uintptr_t)&stUi_updAskDel;
    uint32_t delArm = (st.range(0, 2) == 0);                      // 1/3: mock child
    *(uint32_t *)(kid + 0x00) = delArm ? (uint32_t)(uintptr_t)kvt : 0x0053ca70u;
    *(uint32_t *)(kid2 + 0x00) = 0x0053ca70u;
    *(uint32_t *)(self + 0x0c) = (st.range(0, 2) == 0) ? 0u : (uint32_t)(uintptr_t)kid;
    *(uint32_t *)(kid + 0x08) = (st.range(0, 1) == 0) ? 0u : (uint32_t)(uintptr_t)kid2;
    int32_t mode = (int32_t)st.range(0, 21) - 1;                  // -1..20
    uint32_t eqArm = st.range(0, 2);                              // 0 = equality hit
    if (eqArm == 0) {
        if (mode < 0) mode = 0;
        *(uint32_t *)(self + 0xfc) = (uint32_t)mode;              // 00486065 CMP equal
        g_5b70a0 = (int32_t)st.range(1, 2);                       // gate ON
        g_bGroupMixed_5b709c = 0;                                 // 00486055 JNZ off
    } else if (eqArm == 1) {
        *(uint32_t *)(self + 0xfc) = (uint32_t)mode + 0x100u;     // miss -> 0048606d
        g_5b70a0 = (int32_t)st.range(1, 2);
        g_bGroupMixed_5b709c = (int32_t)st.range(1, 2);
    } else {
        *(uint32_t *)(self + 0xfc) = st.range(0, 0xffff);
        g_5b70a0 = (int32_t)st.range(0, 2);
        g_bGroupMixed_5b709c = (int32_t)st.range(0, 2);
    }
    g_AutoTargetMode_5b7098 = mode;
    st.call<void (__attribute__((thiscall)) *)(void *)>(self);
}

// 0x00485a90: defIndex straddles the [0,0x7e) bounds; the controller block
// is an st.buf (both sides run our store pattern: orig 1998 bytes vs the
// rebuild); sound cue no-ops via the 0xFF-filled channel table. arg1==1
// arm = clean early return.
RE_SELFTEST(0x00485a90, "CUiBuildUnitNode_OnCtrlKeyCommand", 240) {
    uint8_t *self = (uint8_t *)st.buf(0, 0x100);
    st.fill(self, 0x100);
    *(int32_t *)(self + 0xfc) = (int32_t)st.range(0, 0x85) - 5;   // -5..0x80
    uint8_t *cmd = (uint8_t *)st.buf(1, 8);
    cmd[0] = (st.range(0, 3) == 0) ? (uint8_t)st.range(0, 32) : 0x11u;
    uint8_t *snd = (uint8_t *)st.buf(2, 0x400);
    uint8_t *chan = (uint8_t *)st.buf(3, 0x2000);
    memset(chan, 0xff, 0x2000);
    *(uint32_t *)(snd + 0x394) = (uint32_t)(uintptr_t)chan;
    uint8_t *cam = (uint8_t *)st.buf(4, 0x200);                   // zeroed controller
    *(uint32_t *)(cam + 0xc0) = st.range(0, 10);
    uint32_t realSnd = *(uint32_t *)(uintptr_t)0x005b78c8u;
    uint32_t realCam = *(uint32_t *)(uintptr_t)0x005bde80u;
    *(uint32_t *)(uintptr_t)0x005b78c8u = (uint32_t)(uintptr_t)snd;
    *(uint32_t *)(uintptr_t)0x005bde80u = (uint32_t)(uintptr_t)cam;
    int32_t a1 = (st.range(0, 3) == 0) ? (int32_t)st.range(1, 3) : 0;
    st.call<void (__attribute__((thiscall)) *)(void *, int32_t, const uint8_t *)>(self, a1, cmd);
    *(uint32_t *)(uintptr_t)0x005b78c8u = realSnd;
    *(uint32_t *)(uintptr_t)0x005bde80u = realCam;
}

// 0x00487450: WORD layout-row table (0x00558198, .data - writable), mock
// layout table A row + mock bitmap column chain all pinned; the byte under
// the cursor is randomised so hit and transparent-miss arms both run.
// Inside/outside rect arms chosen explicitly; the out-of-rect path never
// touches the pixel chain.
RE_SELFTEST(0x00487450, "CUiHudButtonNode_HitTestNode", 300) {
    uint8_t *self = (uint8_t *)st.buf(0, 0x108);
    st.fill(self, 0x108);
    int32_t id = (int32_t)st.range(0, 0x20);
    if (st.range(0, 5) == 0) id = 0x12;
    *(int32_t *)(self + 0xfc) = id;
    g_nHudScriptIndex_5b6f58 = (id == 0x12 && st.range(0, 1) == 0)
        ? -1 : (int32_t)st.range(0, 3);
    int32_t row = (int32_t)st.range(0, 12);
    *(int16_t *)(void *)(uintptr_t)(0x00558198u + 2u * (uint32_t)id) = (int16_t)row;
    uint8_t *lay = (uint8_t *)st.buf(1, 0x400);
    st.fill(lay, 0x400);
    *(uint32_t *)(uintptr_t)0x005b1a5cu = (uint32_t)(uintptr_t)lay; // layout table A (was WEAK unpinned)
    uint8_t *rec = lay + 28 * row;
    int32_t x0 = (int32_t)st.range(0, 60), y0 = (int32_t)st.range(0, 60);
    int32_t w  = (int32_t)st.range(1, 40), hgt = (int32_t)st.range(1, 18);
    int32_t xoff = (int32_t)st.range(0, 8) - 4;
    *(int16_t *)(void *)(rec + 0x0) = (int16_t)x0;
    *(int16_t *)(void *)(rec + 0x2) = (int16_t)y0;
    *(int16_t *)(void *)(rec + 0x4) = (int16_t)xoff;
    *(int16_t *)(void *)(rec + 0x6) = 0;                          // column stride
    *(int16_t *)(void *)(rec + 0x8) = (int16_t)w;
    *(int16_t *)(void *)(rec + 0xa) = (int16_t)hgt;
    uint8_t *cb   = (uint8_t *)st.buf(2, 0x18);                   // zeroed
    uint32_t *cols = (uint32_t *)st.buf(3, 0x100);
    uint8_t *pix  = (uint8_t *)st.buf(4, 0x400);
    st.fill(pix, 0x400);
    for (int i = 0; i < 64; ++i) cols[i] = (uint32_t)(uintptr_t)(pix + 0x80);
    *(uint32_t *)(cb + 0x14) = (uint32_t)(uintptr_t)cols;
    *(uint32_t *)(void *)(rec + 0x10) = (uint32_t)(uintptr_t)cb;
    int32_t mx, my;
    if (st.range(0, 3) == 0) { mx = (int32_t)st.range(0, 200) - 40; my = y0 + (int32_t)st.range(0, hgt); }
    else { mx = x0 + (int32_t)st.range(0, (uint32_t)w); my = (st.range(0, 1) ? (int32_t)st.range(0, 200) - 40
                                                : y0 + (int32_t)st.range(0, (uint32_t)hgt)); }
    uint32_t off = (uint32_t)(xoff + (mx - x0));
    pix[0x80 + (off & 0x3f)] = (uint8_t)st.range(0, 1);           // byte under the cursor
    uint8_t *out = (uint8_t *)st.buf(5, 0x10);
    st.call<int32_t (__attribute__((thiscall)) *)(void *, int32_t, int32_t, int32_t, int32_t, void **)>(
        self, (int32_t)((int32_t)st.range(0, 1000) - 500), (int32_t)((int32_t)st.range(0, 1000) - 500), mx, my, (void **)out);
}

// 0x00485d70: tool type 0..4 straddles the JA guard; sound cue no-ops via
// the 0xFF channel table; camera controller is an st.buf block.
// M144-29: cam is now st.fill'ed (the case-0 store cam+0x9c = 0 at 00485dbb
// wrote 0 over an already-zeroed dword and was unobservable) and toolType
// samples negative values (bit 31 / -1) against the UNSIGNED JA guard at
// 00485da1 (both sides must take the 00485e01 exit, C default arm).
RE_SELFTEST(0x00485d70, "CUiLandToolNode_OnCtrlKeyCommand", 240) {
    uint8_t *self = (uint8_t *)st.buf(0, 0x100);
    st.fill(self, 0x100);
    uint32_t tt = st.range(0, 7);
    *(int32_t *)(self + 0xfc) = (tt <= 5u) ? (int32_t)tt
                                           : ((tt == 6u) ? (int32_t)0x80000000 : (int32_t)-1);
    uint8_t *cmd = (uint8_t *)st.buf(1, 8);
    cmd[0] = (st.range(0, 3) == 0) ? (uint8_t)st.range(0, 32) : 0x11u;
    uint8_t *snd = (uint8_t *)st.buf(2, 0x400);
    uint8_t *chan = (uint8_t *)st.buf(3, 0x2000);
    memset(chan, 0xff, 0x2000);
    *(uint32_t *)(snd + 0x394) = (uint32_t)(uintptr_t)chan;
    uint8_t *cam = (uint8_t *)st.buf(4, 0x200);                   // filled controller
    st.fill(cam, 0x200);
    uint32_t realSnd = *(uint32_t *)(uintptr_t)0x005b78c8u;
    uint32_t realCam = *(uint32_t *)(uintptr_t)0x005bde80u;
    *(uint32_t *)(uintptr_t)0x005b78c8u = (uint32_t)(uintptr_t)snd;
    *(uint32_t *)(uintptr_t)0x005bde80u = (uint32_t)(uintptr_t)cam;
    int32_t a1 = (st.range(0, 3) == 0) ? (int32_t)st.range(1, 3) : 0;
    st.call<void (__attribute__((thiscall)) *)(void *, int32_t, const uint8_t *)>(self, a1, cmd);
    *(uint32_t *)(uintptr_t)0x005b78c8u = realSnd;
    *(uint32_t *)(uintptr_t)0x005bde80u = realCam;
}

// 0x004857f0: empty-folder arm vs scanned children; Camera block +0x38 set in
// mode 1 skips the xor block; prevStateFlags is armed to vary the 0x1875e4 /
// 0x40009 dirty+hud tests.
// M145-39 (review row 618): the row is TRUE on all four counts. asm read THIS
// session: the scan loop 00485814 reads EDX = [child+0x20] and needs BOTH
// 00485817 TEST DL,0x1 AND 0048581c TEST EDX,0x40000 to reach the hit block
// 0048582d (self+0x20 = (old & ~0x40021) | 0x40001); the partial combinations
// (0x1-only, 0x40000-only) fall to the sibling leg 00485824-0x00485829
// (MOV EAX,[EAX+0x8]; TEST; JNZ 00485814), which the old body could never take
// because kid+0x08 was always 0. Inside the hit block 00485838-0x00485843 re-reads
// the child's LOW BYTE and ORs 0x20 into self+0x20 - unexercised while the kid
// flags were only 0x40001/0. And the teardown branch 00485892-0x004858a6
// (TEST [child+0x20],0x10000000 -> MOV ESI,[ESI+0x8] BEFORE PUSH 1; CALL [EAX])
// never ran. New arms: the six child-flag rows below cover both gates and the
// 0x20 donor; linkArm chains kid -> kid2 through +0x08 (scan traversal AND the
// UpdateState walk back-edge 004858ab/ad); the mock-vtable child (stUi_updAskDel
// sets 0x10000000, StNodeDelStub is the slot-0 stand-in) runs the teardown and
// shows the walk continuing on the sibling. The real base vtable 0x0053c610 stays
// in 2/3 of the cases, so the recursion leg of 0048588f keeps running too.
RE_SELFTEST(0x004857f0, "CUiCategoryFolderNode_UpdateState", 300) {
    uint8_t *self = (uint8_t *)st.buf(0, 0xfc);
    st.fill(self, 0xfc);
    int nMode = (int)st.range(0, 5);
    uint8_t *kid = (uint8_t *)st.buf(1, 0x100);                   // zeroed
    uint8_t *kid2 = (uint8_t *)st.buf(2, 0x100);                  // zeroed
    uint8_t *kvt = (uint8_t *)st.buf(3, 0x100);                   // mock child vtable
    *(uint32_t *)(kvt + 0x00) = (uint32_t)(uintptr_t)&StNodeDelStub;
    *(uint32_t *)(kvt + 0x50) = (uint32_t)(uintptr_t)&stUi_updAskDel;
    static const uint32_t kKidFlags[6] = {0x40001u, 0x40021u, 0x1u, 0x40000u, 0x20u, 0x40020u};
    *(uint32_t *)(kid + 0x20) = kKidFlags[(int)st.range(0, 5)];
    *(uint32_t *)(kid2 + 0x20) = 0x40021u;                        // hit + 0x20 donor
    uint32_t linkArm = st.range(0, 3);       // 0 no child, 1 kid, 2 kid->kid2, 3 kid2
    *(uint32_t *)(self + 0x0c) = (linkArm == 0) ? 0u
                             : (linkArm == 3) ? (uint32_t)(uintptr_t)kid2
                                              : (uint32_t)(uintptr_t)kid;
    *(uint32_t *)(kid + 0x08) = (linkArm == 2) ? (uint32_t)(uintptr_t)kid2 : 0u;
    uint32_t delArm = (st.range(0, 2) == 0);                      // 1/3 mock (teardown)
    uint32_t kidVt = delArm ? (uint32_t)(uintptr_t)kvt : 0x0053c610u;
    *(uint32_t *)(kid + 0x00) = kidVt;
    *(uint32_t *)(kid2 + 0x00) = kidVt;
    uint8_t *cam = (uint8_t *)st.buf(4, 0x200);                   // zeroed controller
    if (nMode == 1) *(uint32_t *)(cam + 0x38) = 1;
    uint8_t *hud = (uint8_t *)st.buf(5, 0x1408);                  // zeroed hud state
    uint32_t realCam = *(uint32_t *)(uintptr_t)0x005bde80u;
    uint32_t realHud = *(uint32_t *)(uintptr_t)0x005b6dfcu;
    *(uint32_t *)(uintptr_t)0x005bde80u = (uint32_t)(uintptr_t)cam;
    *(uint32_t *)(uintptr_t)0x005b6dfcu = (uint32_t)(uintptr_t)hud;
    uint32_t diff = (nMode == 2) ? 0u : (nMode == 3) ? 0x4u
                  : (nMode == 4) ? 0x100000u : 0x100024u;
    *(uint32_t *)(self + 0x24) = *(uint32_t *)(self + 0x20) ^ diff;
    st.call<void (__attribute__((thiscall)) *)(void *)>(self);
    *(uint32_t *)(uintptr_t)0x005bde80u = realCam;
    *(uint32_t *)(uintptr_t)0x005b6dfcu = realHud;
}

// 0x00485990: modes 0-4 = controller targetFortress NULL (bit blocks and
// the CanAfford call skipped, exactly like the original's JZ at 004859bf);
// modes 5-7 run the [camF] path with a mock fortress. mode 5 arms the
// "selected item" bit-0x80 store (004859c6 CMP [cam+0x38],3 / 004859d2 read
// cam[0xa4+4*cam[0xc0]] / 004859df CMP with self+0xfc / 004859e6 OR AL,0x80;
// the ctrl+0xc0 index stays 0..8, inside the 0x200 controller block).
// M145-39 (review row 619): the row is TRUE. (1) `self+0x0c = 0` skipped the whole
// child walk 00485a5c-0x00485a8a: the CALL [child vtbl+0x50] (00485a6c), the
// 0x10000000 test (00485a6f), the m_pNextSibling pre-read (00485a76) and the
// PUSH 1; CALL [child vtbl+0x00] teardown (00485a7d-81) never ran. Now linkArm
// chains kid -> kid2 through +0x08 (loop back-edge 00485a88/8a) and 1/3 of the
// cases use the mock-vtable child (stUi_updAskDel sets 0x10000000, StNodeDelStub
// is the slot-0 stand-in) so the teardown branch runs and the walk still reaches
// kid2. (2) The aff!=0 leg 00485a15 (OR AL,0x20) was unreachable with a zeroed
// fortress: asm of CFortress_CanAffordComponent 0x00429f10 read THIS session
// returns 1 at 0x00429f67 only when fort[0x3d8c] < 0x40 (0x00429f1a JGE sends the
// big values to the cost path) AND fort[0x1d68] >= def[+0x10], fort[0x1d70] >=
// def[+0x14], fort[0x1d6c] >= def[+0x18] (three FCOMP / TEST AH,0x1 legs, JZ at
// 0x00429f4d). So the fort is now 0x4000 bytes (00429f10's +0x3d8c read was
// already past the old 0x1000 block) and 1/3 of the [camF] cases pin those three
// dwords to FLT_MAX, which decides affordable for any real component cost.
RE_SELFTEST(0x00485990, "CUiBuildUnitNode_UpdateState", 240) {
    uint8_t *self = (uint8_t *)st.buf(0, 0x100);
    st.fill(self, 0x100);
    uint8_t *kid = (uint8_t *)st.buf(4, 0x100);                    // zeroed child
    uint8_t *kid2 = (uint8_t *)st.buf(5, 0x100);                   // zeroed sibling
    uint8_t *kvt = (uint8_t *)st.buf(6, 0x100);                    // mock child vtable
    *(uint32_t *)(kvt + 0x00) = (uint32_t)(uintptr_t)&StNodeDelStub;
    *(uint32_t *)(kvt + 0x50) = (uint32_t)(uintptr_t)&stUi_updAskDel;
    uint32_t linkArm = st.range(0, 3);      // 0 none, 1 kid, 2 kid->kid2, 3 kid2
    *(uint32_t *)(self + 0x0c) = (linkArm == 0) ? 0u
                             : (linkArm == 3) ? (uint32_t)(uintptr_t)kid2
                                              : (uint32_t)(uintptr_t)kid;
    *(uint32_t *)(kid + 0x08) = (linkArm == 2) ? (uint32_t)(uintptr_t)kid2 : 0u;
    uint32_t kidVt = (st.range(0, 2) == 0) ? (uint32_t)(uintptr_t)kvt : 0x0053c610u;
    *(uint32_t *)(kid + 0x00) = kidVt;
    *(uint32_t *)(kid2 + 0x00) = kidVt;
    int32_t id = (int32_t)st.range(0, 0x30);
    *(int32_t *)(self + 0xfc) = id;
    int nMode = (int)st.range(0, 7);
    uint8_t *ctrl = (uint8_t *)st.buf(1, 0x200);                   // zeroed controller
    uint8_t *fort = (uint8_t *)st.buf(2, 0x4000);                  // mock fortress
    if (nMode >= 5 && st.range(0, 2) == 0) {                       // affordable arm
        *(uint32_t *)(fort + 0x3d8c) = 0;                          // 00429f1a not >= 0x40
        *(uint32_t *)(fort + 0x1d68) = 0x7f7fffffu;                // FLT_MAX >= any cost
        *(uint32_t *)(fort + 0x1d6c) = 0x7f7fffffu;
        *(uint32_t *)(fort + 0x1d70) = 0x7f7fffffu;
    }
    uint8_t *hud = (uint8_t *)st.buf(3, 0x1408);
    *(uint32_t *)(ctrl + 0x00) = (nMode >= 5) ? (uint32_t)(uintptr_t)fort : 0u;
    *(uint32_t *)(ctrl + 0x38) = (nMode == 5) ? 3u : (nMode >= 2 ? 1u : 0u);
    *(uint32_t *)(ctrl + 0xc0) = st.range(0, 8);
    *(uint32_t *)(ctrl + 0xa4 + 4u * (uint32_t)*(int32_t *)(ctrl + 0xc0)) =
        (nMode == 5) ? (uint32_t)id : st.range(0x40, 0x7f);
    g_nBuildTreeSortMode_5b70e4 = (int32_t)st.range(0, 2);
    uint32_t realCam = *(uint32_t *)(uintptr_t)0x005bde80u;
    uint32_t realHud = *(uint32_t *)(uintptr_t)0x005b6dfcu;
    *(uint32_t *)(uintptr_t)0x005bde80u = (uint32_t)(uintptr_t)ctrl;
    *(uint32_t *)(uintptr_t)0x005b6dfcu = (uint32_t)(uintptr_t)hud;
    *(uint32_t *)(self + 0x24) = *(uint32_t *)(self + 0x20) ^ (uint32_t)(nMode & 1 ? 0x4 : 0);
    st.call<void (__attribute__((thiscall)) *)(void *)>(self);
    *(uint32_t *)(uintptr_t)0x005bde80u = realCam;
    *(uint32_t *)(uintptr_t)0x005b6dfcu = realHud;
}

// 0x00485f00: sibling-chain arms. mode 0: both chains NULL (only the
// flags &= ~1 store). mode 1: prev sibling m_nNodeType(+0x30)==0 ->
// self |= 0x10000000, scans AND the xor/hud block skipped. mode 2: prev
// 0x40001 (hit) AND next 0x40001 (hit) -> bit 0 stays set. mode 3: prev
// hit, next node type 0 -> second scan re-clears bit 0 (the AND rule).
// mode 4: prev flags 0x1 (no 0x40000) -> no hit. mode 5: chains 0 and
// cam+0x38 != 0 -> xor/hud block skipped, prevStateFlags NOT updated.
// Kid pinned to the base vtable 0x0053c610 with zeroed links/flags (the
// 0x004857f0 arm): the child walk always runs and its self-delete arm
// never fires. prev/next nodes are only READ (byte +0x30, flags +0x20),
// never called.
RE_SELFTEST(0x00485f00, "CUiSeparatorNode_UpdateState", 300) {
    uint8_t *self = (uint8_t *)st.buf(0, 0x100);
    st.fill(self, 0x100);
    int nMode = (int)st.range(0, 5);
    uint8_t *prevN = (uint8_t *)st.buf(1, 0x100);                 // zeroed
    uint8_t *nextN = (uint8_t *)st.buf(2, 0x100);                 // zeroed
    uint8_t *kid = (uint8_t *)st.buf(3, 0x100);                   // zeroed
    *(uint32_t *)(kid + 0x00) = 0x0053c610u;
    *(uint32_t *)(self + 0x0c) = (uint32_t)(uintptr_t)kid;
    switch (nMode) {
    case 0:  *(uint32_t *)(self + 0x04) = 0;
             *(uint32_t *)(self + 0x08) = 0; break;
    case 1:  *(uint32_t *)(self + 0x04) = (uint32_t)(uintptr_t)prevN;
             *(uint32_t *)(self + 0x08) = 0; break;              // type 0
    case 2:  *(uint32_t *)(self + 0x04) = (uint32_t)(uintptr_t)prevN;
             *(uint32_t *)(self + 0x08) = (uint32_t)(uintptr_t)nextN;
             prevN[0x30] = 1; *(uint32_t *)(prevN + 0x20) = 0x40001u;
             nextN[0x30] = 1; *(uint32_t *)(nextN + 0x20) = 0x40001u; break;
    case 3:  *(uint32_t *)(self + 0x04) = (uint32_t)(uintptr_t)prevN;
             *(uint32_t *)(self + 0x08) = (uint32_t)(uintptr_t)nextN;
             prevN[0x30] = 1; *(uint32_t *)(prevN + 0x20) = 0x40001u;
             nextN[0x30] = 0; break;                             // stop at once
    case 4:  *(uint32_t *)(self + 0x04) = (uint32_t)(uintptr_t)prevN;
             *(uint32_t *)(self + 0x08) = 0;
             prevN[0x30] = 1; *(uint32_t *)(prevN + 0x20) = 0x1u; break;
    default: *(uint32_t *)(self + 0x04) = 0;
             *(uint32_t *)(self + 0x08) = 0; break;              // mode 5
    }
    uint8_t *cam = (uint8_t *)st.buf(4, 0x200);                   // zeroed controller
    if (nMode == 5) *(uint32_t *)(cam + 0x38) = 1;
    uint8_t *hud = (uint8_t *)st.buf(5, 0x1408);                  // zeroed hud state
    uint32_t realCam = *(uint32_t *)(uintptr_t)0x005bde80u;
    uint32_t realHud = *(uint32_t *)(uintptr_t)0x005b6dfcu;
    *(uint32_t *)(uintptr_t)0x005bde80u = (uint32_t)(uintptr_t)cam;
    *(uint32_t *)(uintptr_t)0x005b6dfcu = (uint32_t)(uintptr_t)hud;
    uint32_t diff = (uint32_t)((nMode & 1) ? 1 : 0);
    *(uint32_t *)(self + 0x24) = *(uint32_t *)(self + 0x20) ^ diff;
    st.call<void (__attribute__((thiscall)) *)(void *)>(self);
    *(uint32_t *)(uintptr_t)0x005bde80u = realCam;
    *(uint32_t *)(uintptr_t)0x005b6dfcu = realHud;
}

// 0x00488170: button row id pinned 0..0x30 and the parallel .data tables
// (variant 0x00558238, layout-sel 0x0055823c, precomputed pair
// 0x00558288/0x0055828c, row byte 0x00558290) written for that id (writable
// .data, precedent 0x00487450 above). Mock hud block (words +0xe2..+0xf0)
// at [0x005b6e10] and a 28-B layout row inside st.buf at [0x005b1a5c].
// force==0: EVERY posX/posY source (table pair, all five sel words, all
// three variant words, baseX/baseY) = 5 and w/h = 5, cursor inside [5,10)
// -> guaranteed hit, both confirmState halves; skirmish flag and flags
// bit 0 stay random. Other cases random -> mostly miss, invisible path
// returns the raw posY, and both stores/returns vary.
RE_SELFTEST(0x00488170, "CUiInfoPanelButtonNode_HitTestNode", 300) {
    uint8_t *self = (uint8_t *)st.buf(0, 0x108);
    st.fill(self, 0x108);
    int32_t id = (int32_t)st.range(0, 0x30);
    *(int32_t *)(self + 0xfc) = id;
    *(int32_t *)(self + 0x100) = (int32_t)st.range(0, 1);
    *(int32_t *)(self + 0x104) = (int32_t)st.range(0, 1);
    *(uint32_t *)(self + 0x20) = (*(uint32_t *)(self + 0x20) & ~1u)
                                | (uint32_t)st.range(0, 1);
    *(uint32_t *)(uintptr_t)(0x00558238u + 8u * (uint32_t)id) = (uint32_t)st.range(0, 3);
    *(uint32_t *)(uintptr_t)(0x0055823cu + 8u * (uint32_t)id) = (uint32_t)st.range(0, 5);
    *(uint32_t *)(uintptr_t)(0x00558288u + 8u * (uint32_t)id)
        = (uint32_t)(int32_t)((int32_t)st.range(0, 110) - 20);
    *(uint32_t *)(uintptr_t)(0x0055828cu + 8u * (uint32_t)id)
        = (uint32_t)(int32_t)((int32_t)st.range(0, 110) - 20);
    int32_t row = (int32_t)st.range(0, 30);
    *(uint8_t *)(uintptr_t)(0x00558290u + (uint32_t)id) = (uint8_t)row;
    uint8_t *hud = (uint8_t *)st.buf(1, 0x110);
    st.fill(hud, 0x110);
    uint8_t *lay = (uint8_t *)st.buf(2, 0x400);
    st.fill(lay, 0x400);
    uint8_t *rec = lay + 28u * (uint32_t)row;
    int32_t w = (int32_t)st.range(1, 40), hgt = (int32_t)st.range(1, 20);
    *(int16_t *)(void *)(rec + 0x8) = (int16_t)w;
    *(int16_t *)(void *)(rec + 0xa) = (int16_t)hgt;
    int32_t baseX, baseY, mx, my;
    if (st.range(0, 2) == 0) {                    // force-hit arm
        static const int wOff[8] = { 0xe2, 0xe4, 0xe6, 0xe8, 0xea, 0xec, 0xee, 0xf0 };
        for (int i = 0; i < 8; ++i) *(int16_t *)(hud + wOff[i]) = 5;
        *(uint32_t *)(uintptr_t)(0x00558288u + 8u * (uint32_t)id) = 5u;
        *(uint32_t *)(uintptr_t)(0x0055828cu + 8u * (uint32_t)id) = 5u;
        w = 5; hgt = 5;
        *(int16_t *)(void *)(rec + 0x8) = 5;
        *(int16_t *)(void *)(rec + 0xa) = 5;
        baseX = 5; baseY = 5;
        mx = 5 + (int32_t)st.range(0, 4);
        my = 5 + (int32_t)st.range(0, 4);
    } else {
        baseX = (int32_t)((int32_t)st.range(0, 200) - 50); baseY = (int32_t)((int32_t)st.range(0, 200) - 50);
        mx = (int32_t)((int32_t)st.range(0, 400) - 100);   my = (int32_t)((int32_t)st.range(0, 400) - 100);
    }
    uint32_t realHud = *(uint32_t *)(uintptr_t)0x005b6e10u;
    uint32_t realLay = *(uint32_t *)(uintptr_t)0x005b1a5cu;
    *(uint32_t *)(uintptr_t)0x005b6e10u = (uint32_t)(uintptr_t)hud;
    *(uint32_t *)(uintptr_t)0x005b1a5cu = (uint32_t)(uintptr_t)lay;
    uint8_t *out = (uint8_t *)st.buf(3, 0x10);
    st.call<int32_t (__attribute__((thiscall)) *)(void *, int32_t, int32_t,
        int32_t, int32_t, void **)>(self, baseX, baseY, mx, my, (void **)out);
    *(uint32_t *)(uintptr_t)0x005b6e10u = realHud;
    *(uint32_t *)(uintptr_t)0x005b1a5cu = realLay;
}

// 0x004861f0: command gate modes 0/1 (arg1 != 0 / cmd[0] != 0x11 -> early
// return) vs full pass modes 2/3. mode 3 empties all three root +0xc chains;
// mode 2 gives each pinned root window (g_pUIWindowRoot1/-5/-2 st.buf block)
// a two-child chain of base-vtable 0x0053c610 nodes (slot +0x08
// ApplyToChildren and +0x50 UpdateState run the hooked/rebuilt base bodies
// on the new side, 1998 bytes on the old; links zeroed beyond the chain and
// stateFlags kept < 0x10000 so the 0x10000000 self-delete arm never fires).
// Autotarget block globals are written by the function on BOTH sides. Sound
// cue 0x9c no-ops via the 0xFF channel table; cam controller st.buf for
// UiTree_EvaluateContextButtonMask 0x00488af0 (pattern 0x00485d70).
RE_SELFTEST(0x004861f0, "CUiTargetJewelNode_OnCtrlKeyCommand", 240) {
    uint8_t *self = (uint8_t *)st.buf(0, 0x108);
    st.fill(self, 0x108);
    int nMode = (int)st.range(0, 3);
    int32_t arg1 = (nMode == 0) ? (int32_t)st.range(1, 3) : 0;
    uint8_t *cmd = (uint8_t *)st.buf(1, 8);
    cmd[0] = (nMode == 1) ? (uint8_t)st.range(0, 0x10) : 0x11u;
    uint8_t *snd = (uint8_t *)st.buf(2, 0x400);
    uint8_t *chan = (uint8_t *)st.buf(3, 0x2000);
    memset(chan, 0xff, 0x2000);
    *(uint32_t *)(snd + 0x394) = (uint32_t)(uintptr_t)chan;
    uint8_t *cam = (uint8_t *)st.buf(4, 0x200);                   // zeroed controller
    uint8_t *tb = (uint8_t *)st.buf(5, 0x800);                    // roots + mock kids
    static const uint32_t rootOff[3] = { 0x000, 0x280, 0x500 };
    uint32_t roots[3] = { 0x005b70dcu, 0x005b6e8cu, 0x005b6ec4u };
    for (int i = 0; i < 3; ++i) {
        if (nMode == 3) continue;                                 // empty chains
        uint32_t rb = rootOff[i];
        *(uint32_t *)(tb + rb + 0x0c) = (uint32_t)(uintptr_t)(tb + rb + 0x80);
        uint8_t *ka = tb + rb + 0x80, *kb = tb + rb + 0x180;
        *(uint32_t *)(ka + 0x00) = 0x0053c610u;
        *(uint32_t *)(ka + 0x08) = (uint32_t)(uintptr_t)kb;
        *(uint32_t *)(ka + 0x20) = (uint32_t)st.range(0, 0xffff);
        *(uint32_t *)(kb + 0x00) = 0x0053c610u;
        *(uint32_t *)(kb + 0x08) = 0;
        *(uint32_t *)(kb + 0x20) = (uint32_t)st.range(0, 0xffff);
    }
    uint32_t realSnd = *(uint32_t *)(uintptr_t)0x005b78c8u;
    uint32_t realCam = *(uint32_t *)(uintptr_t)0x005bde80u;
    uint32_t realR[3];
    for (int i = 0; i < 3; ++i) {
        realR[i] = *(uint32_t *)(uintptr_t)roots[i];
        *(uint32_t *)(uintptr_t)roots[i] = (uint32_t)(uintptr_t)(tb + rootOff[i]);
    }
    *(uint32_t *)(uintptr_t)0x005b78c8u = (uint32_t)(uintptr_t)snd;
    *(uint32_t *)(uintptr_t)0x005bde80u = (uint32_t)(uintptr_t)cam;
    st.call<void (__attribute__((thiscall)) *)(void *, int32_t, const uint8_t *)>(
        self, arg1, cmd);
    *(uint32_t *)(uintptr_t)0x005b78c8u = realSnd;
    *(uint32_t *)(uintptr_t)0x005bde80u = realCam;
    for (int i = 0; i < 3; ++i)
        *(uint32_t *)(uintptr_t)roots[i] = realR[i];
}

// Render3DBracket blit fixture (code review 2026-11-25), shared by the 0x00485540,
// 0x004838a0 and 0x00481f30 tests. The old fixtures zeroed every anchor desc and the
// clip RECT, so each blit clipped to nothing and a wrong x, y or desc could not fail.
// Now: every whole 0x1c entry of the pinned anchor table gets a drawable desc (+0x04
// srcX, +0x06 srcY, +0x08 w, +0x0a h, +0x0c hotX, +0x0e hotY, +0x10/+0x14 sheet), the
// clip RECT covers most of the bracket range, and [0x005fe230] (the back buffer the
// blitter 0x0046f0d0 calls Blt on: vtable +0x14, 6 stdcall args at 0046f1e2-08) is a
// mock whose Blt appends dest RECT, source surface, source RECT and flags to a log in
// an st.buf. Both sides run the same 1998 blitter (RE_FUNC 0x0046f0d0, no hooks in the
// harness), so the compared log holds exactly what each body passed to it. All bracket
// blits pass dirty = 0, so the AddDirtyRect arm (0046f18f) never runs.
struct StBracketBlt { int32_t dst[4]; uint32_t surf; int32_t src[4]; uint32_t flags; };
static const uint32_t kStBracketBltMax = 16;
static uint8_t *s_stBracketBltLog;          // [0] = blit count, then StBracketBlt records
static uint32_t __attribute__((stdcall)) stBracket_blt_rec(void *self, const int32_t *dstRc,
    void *srcSurf, const int32_t *srcRc, uint32_t flags, void *fx)
{
    (void)self; (void)fx;
    uint32_t *n = (uint32_t *)s_stBracketBltLog;
    if (*n < kStBracketBltMax) {
        StBracketBlt *r = (StBracketBlt *)(s_stBracketBltLog + 4) + *n;
        memcpy(r->dst, dstRc, 16);
        r->surf = (uint32_t)(uintptr_t)srcSurf;
        memcpy(r->src, srcRc, 16);
        r->flags = flags;
    }
    ++*n;
    return 0;
}
static void stBracket_setup(re_st_ctx &st, uint8_t *buf, size_t size, uint8_t *tbl,
                            uint8_t *clip, int logSlot, int mockSlot)
{
    uint8_t *mock = (uint8_t *)st.buf(mockSlot, 0x100);  // +0 surface, +0x40 vtable, +0x80 sheet
    *(uint32_t *)mock = (uint32_t)(uintptr_t)(mock + 0x40);
    *(uint32_t *)(mock + 0x40 + 0x14) = (uint32_t)(uintptr_t)&stBracket_blt_rec;
    *(uint32_t *)(mock + 0x80 + 0x1c) = 0x0046f001u;     // marker; the blitter only passes it on
    *(uint32_t *)(uintptr_t)0x005fe230u = (uint32_t)(uintptr_t)mock;
    s_stBracketBltLog = (uint8_t *)st.buf(logSlot, 4 + kStBracketBltMax * sizeof(StBracketBlt));
    const ptrdiff_t lo = buf - tbl, hi = (buf + size) - tbl;
    ptrdiff_t k = (lo >= 0) ? (lo + 0x1b) / 0x1c : -((-lo) / 0x1c);
    for (; k * 0x1c + 0x1c <= hi; ++k) {
        uint8_t *e = tbl + k * 0x1c;
        *(int16_t *)(e + 0x04) = (int16_t)st.range(0, 255);
        *(int16_t *)(e + 0x06) = (int16_t)st.range(0, 255);
        *(int16_t *)(e + 0x08) = (int16_t)st.range(0, 48);   // 0 keeps the clipped arm
        *(int16_t *)(e + 0x0a) = (int16_t)st.range(0, 48);
        *(int16_t *)(e + 0x0c) = (int16_t)((int32_t)st.range(0, 16) - 8);
        *(int16_t *)(e + 0x0e) = (int16_t)((int32_t)st.range(0, 16) - 8);
        *(uint32_t *)(e + 0x10) = (uint32_t)(uintptr_t)(mock + 0x80);
        *(uint32_t *)(e + 0x14) = (uint32_t)(uintptr_t)(mock + 0x80);
    }
    int32_t *rc = (int32_t *)clip;                        // left, top, right, bottom
    rc[0] = -(int32_t)st.range(100, 600);
    rc[1] = -(int32_t)st.range(100, 600);
    rc[2] = (int32_t)st.range(100, 900);
    rc[3] = (int32_t)st.range(100, 900);
}

// 0x00485540: mode 0 m_bHas3DBracket(+0xe0) 0 + bMode 0 -> immediate
// return; mode 1 no bracket + bMode != 0 -> child walk only; mode 2
// bracket + bMode != 0 + stateFlags 0xc0 CLEAR -> blit skipped, walk;
// mode 3 bracket + bMode != 0 + 0xc0 SET -> 4 corner blits (+0x100
// arms the stack-copy fifth) and walk; mode 4 bracket + bMode == 0 ->
// blit, no walk. Kids carry the vtable 0x0053c920 we are testing, with
// their own +0xe0/+0x0c zeroed -> depth-2 pass-through, RET 8 matches.
// g_pHudAnchors_5b1a50 pinned 0x800 into a 0x2000 st.buf so negative SAR
// rows stay mapped; stBracket_setup (above) makes every blit draw and logs it.
RE_SELFTEST(0x00485540, "CUiWorldObjectNode_Render3DBracket", 240) {
    uint8_t *self = (uint8_t *)st.buf(0, 0x100);
    st.fill(self, 0x100);
    int nMode = (int)st.range(0, 4);
    *(uint32_t *)(self + 0xe0) = (nMode >= 2) ? 1u : 0u;
    *(int32_t *)(self + 0xf4) = (int32_t)((int32_t)st.range(0, 440) - 40);
    for (int i = 0; i < 4; ++i)
        *(int32_t *)(self + 0xe4 + 4u * (uint32_t)i) = (int32_t)((int32_t)st.range(0, 1000) - 500);
    uint32_t fl = *(uint32_t *)(self + 0x20) & ~0x100u;
    if (st.range(0, 1) == 0) fl |= 0x100u;
    if (nMode == 3) fl |= 0xc0u;
    if (nMode == 2) fl &= ~0xc0u;
    *(uint32_t *)(self + 0x20) = fl;
    int32_t bMode = (nMode == 0 || nMode == 4) ? 0 : (int32_t)st.range(1, 3);
    uint8_t *kids = (uint8_t *)st.buf(1, 0x200);                 // zeroed
    *(uint32_t *)(kids + 0x00) = 0x0053c920u;
    *(uint32_t *)(kids + 0x08) = (uint32_t)(uintptr_t)(kids + 0x100);
    *(uint32_t *)(kids + 0x100) = 0x0053c920u;
    *(uint32_t *)(self + 0x0c) = (uint32_t)(uintptr_t)kids;
    uint8_t *clip = (uint8_t *)st.buf(2, 0x10);
    uint8_t *tblBig = (uint8_t *)st.buf(3, 0x2000);
    uint8_t *tbl = tblBig + 0x800;
    stBracket_setup(st, tblBig, 0x2000, tbl, clip, 4, 5);
    uint32_t realTbl = *(uint32_t *)(uintptr_t)0x005b1a50u;
    *(uint32_t *)(uintptr_t)0x005b1a50u = (uint32_t)(uintptr_t)tbl;
    st.call<void (__attribute__((thiscall)) *)(void *, int32_t, void *)>(
        self, bMode, clip);
    *(uint32_t *)(uintptr_t)0x005b1a50u = realTbl;
}

// 0x004838a0: same 5-mode structure as the 0x00485540 test (mode 0 no
// bracket + bMode 0 -> immediate return; mode 1 walk only; mode 2 bracket
// + bMode != 0 + 0xc0 clear -> blits skipped + walk; mode 3 blits + walk;
// mode 4 blits, no walk) plus independent flags bits 0x100 (stack-copy
// fifth blit) and 0x1000 (sixth blit, inside the fifth block). Bracket
// depth st.range(0, 440) - 40 exercises BOTH i5 >= 2 / < 2 arms of the sixth
// blit and negative SAR rows; g_pHudAnchors_5b1a50 is pinned 0x800 into a
// zeroed 0x2000 st.buf so the negative row offsets stay mapped and fault
// free. Kids carry vtable 0x0053c6f0 with +0xe0/+0x0c zero -> depth-2
// pass-through.
RE_SELFTEST(0x004838a0, "CUiFortressNode_Render3DBracket", 240) {
    uint8_t *self = (uint8_t *)st.buf(0, 0x100);
    st.fill(self, 0x100);
    int nMode = (int)st.range(0, 4);
    *(uint32_t *)(self + 0xe0) = (nMode >= 2) ? 1u : 0u;
    *(int32_t *)(self + 0xf4) = (int32_t)((int32_t)st.range(0, 440) - 40);
    for (int i = 0; i < 4; ++i)
        *(int32_t *)(self + 0xe4 + 4u * (uint32_t)i) = (int32_t)((int32_t)st.range(0, 1000) - 500);
    uint32_t fl = *(uint32_t *)(self + 0x20) & ~0x1100u;
    if (st.range(0, 1) == 0) fl |= 0x100u;
    if (st.range(0, 1) == 0) fl |= 0x1000u;
    if (nMode == 3) fl |= 0xc0u;
    if (nMode == 2) fl &= ~0xc0u;
    *(uint32_t *)(self + 0x20) = fl;
    int32_t bMode = (nMode == 0 || nMode == 4) ? 0 : (int32_t)st.range(1, 3);
    uint8_t *kids = (uint8_t *)st.buf(1, 0x200);                  // zeroed
    *(uint32_t *)(kids + 0x00) = 0x0053c6f0u;
    *(uint32_t *)(kids + 0x08) = (uint32_t)(uintptr_t)(kids + 0x100);
    *(uint32_t *)(kids + 0x100) = 0x0053c6f0u;
    *(uint32_t *)(self + 0x0c) = (uint32_t)(uintptr_t)kids;
    uint8_t *clip = (uint8_t *)st.buf(2, 0x10);
    uint8_t *tblBig = (uint8_t *)st.buf(3, 0x2000);
    uint8_t *tbl = tblBig + 0x800;
    stBracket_setup(st, tblBig, 0x2000, tbl, clip, 4, 5);   // drawable descs + Blt log
    uint32_t realTbl = *(uint32_t *)(uintptr_t)0x005b1a50u;
    *(uint32_t *)(uintptr_t)0x005b1a50u = (uint32_t)(uintptr_t)tbl;
    st.call<void (__attribute__((thiscall)) *)(void *, int32_t, void *)>(
        self, bMode, clip);
    *(uint32_t *)(uintptr_t)0x005b1a50u = realTbl;
}

// 0x00485b50: tool 0..5 (5 hits the JA default), cam+0x38/+0x9c 0..4
// straddles the ==1/==2/==4 arms and the cam-gated xor block, sortMode
// 0..2 arms the 0x40000 store. The fortress block (st.buf 0x4800, fully
// filled) makes the stock/cost floats random INCLUDING NaN patterns -
// all three !(>=) arms, the ordered->0x20 arm and both
// CFortress_CanAffordResourceCost 0x0043aec0 calls (hooked rebuilt vs
// 1998 bytes, its own self-test proves agreement; fort is always
// non-NULL so the unguarded [ECX+0x1d68] load never faults). Kids are
// the zeroed base-vtable chain (UpdateState +0x50 = 0x00481db0 runs on
// both sides; 0x10000000 stays clear -> no self-delete on st.buf).
RE_SELFTEST(0x00485b50, "CUiLandToolNode_UpdateState", 300) {
    uint8_t *self = (uint8_t *)st.buf(0, 0x100);
    st.fill(self, 0x100);
    *(int32_t *)(self + 0xfc) = (int32_t)st.range(0, 5);
    uint8_t *kids = (uint8_t *)st.buf(1, 0x200);                  // zeroed
    *(uint32_t *)(kids + 0x00) = 0x0053c610u;
    *(uint32_t *)(kids + 0x08) = (uint32_t)(uintptr_t)(kids + 0x100);
    *(uint32_t *)(kids + 0x100) = 0x0053c610u;
    *(uint32_t *)(self + 0x0c) = (st.range(0, 3) == 0)
        ? 0u : (uint32_t)(uintptr_t)kids;
    uint8_t *fort = (uint8_t *)st.buf(2, 0x4800);
    st.fill(fort, 0x4800);
    uint8_t *cam = (uint8_t *)st.buf(3, 0x200);                   // zeroed controller
    *(uint32_t *)(cam + 0x00) = (uint32_t)(uintptr_t)fort;
    *(uint32_t *)(cam + 0x38) = (uint32_t)st.range(0, 4);
    *(uint32_t *)(cam + 0x9c) = (uint32_t)st.range(0, 4);
    uint8_t *hud = (uint8_t *)st.buf(4, 0x1408);                  // zeroed hud state
    g_nBuildTreeSortMode_5b70e4 = (int32_t)st.range(0, 2);
    uint32_t realCam = *(uint32_t *)(uintptr_t)0x005bde80u;
    uint32_t realHud = *(uint32_t *)(uintptr_t)0x005b6dfcu;
    *(uint32_t *)(uintptr_t)0x005bde80u = (uint32_t)(uintptr_t)cam;
    *(uint32_t *)(uintptr_t)0x005b6dfcu = (uint32_t)(uintptr_t)hud;
    st.call<void (__attribute__((thiscall)) *)(void *)>(self);
    *(uint32_t *)(uintptr_t)0x005bde80u = realCam;
    *(uint32_t *)(uintptr_t)0x005b6dfcu = realHud;
}

// 0x00480c20 CUiTreeNode_ShowInfoTip: base vtable +0x40. The tip string lives
// AT self+0x4a (len 0..140 of the st7 no-hang alphabet -> the empty-string
// skip arm AND the multi-line wraps come free). Font records re-seeded with
// dwords 1..5 (st7_fonts uses 0..100 and CountWrappedLines HANGS when the
// first char is wider than the wrap width - st_bitmap_font.cpp header): with
// widths <= 5 and wrap st.range(6,200) the wrap loop always advances and
// lineCount reaches 1..23 (the count==1 boxH special case included).
// Recording stubs on ALL three draw slots (st8_hline / st6_vline / st7_text):
// the fill/outline rects and every line draw are compared as recorded dwords
// (the [0x005b3fb0] str by content hash - outBuf is the compared global
// g_MissionFileNameBuf_5bbd60, same address both sides). Geometry globals
// 0x005b6ef0..0x005b6f08 and the pinned 0x005b3a80/84 + tooltip mouse pair
// are compared as dirty .data. lay[0x0d] font idx; lay dwords +0/+4 and the
// mouse pair straddle the clamp arms.
RE_SELFTEST(0x00480c20, "CUiTreeNode_ShowInfoTip", 300) {
    uint8_t *self = (uint8_t *)st.buf(0, 0x200);
    st.fill(self, 0x200);
    st7_str(st, (char *)(self + 0x4a), 140);
    uint8_t *lay = (uint8_t *)st.buf(1, 0x120); st7_layout(st, lay);
    lay[0x0d] = (uint8_t)st.range(0, 4);                       // infoTip font idx
    *(int16_t *)(lay + 0x100) = (int16_t)st.range(6, 200);     // wrap width (-4 in fn)
    *(int32_t *)(lay + 0x00) = (int32_t)st.range(0, 1200);     // clamp dwords
    *(int32_t *)(lay + 0x04) = (int32_t)st.range(0, 1000);
    for (uintptr_t a = 0x005b41b8u; a < 0x005b41b8u + 5u * 0x608u; a += 4)
        *(int32_t *)(uintptr_t)a = (int32_t)st.range(1, 5);    // font recs (1..5)
    s_rec6 = (uint8_t *)st.buf(2, 256 * 0x1c + 4); *(uint32_t *)s_rec6 = 0;
    g_pHudLayout_5b6e10 = lay;
    g_pfnDrawText_5b3fb0 = (DrawText2DFn)&st7_text;
    g_pfnDrawHLine = (DrawHLineFn)&st8_hline;
    g_pfnDrawVLine = (DrawVLineFn)&st6_vline;
    g_SoftwareCtxX_5b3a80 = (int32_t)st.range(0, 1000);
    g_HudCacheY           = (int32_t)st.range(0, 800);
    g_nTooltipMouseX_5b6ee8 = (int32_t)st.range(0, 1200);
    g_nTooltipMouseY_5b6eec = (int32_t)st.range(0, 1000);
    st.call<void (__attribute__((thiscall)) *)(void *)>(self);
}

// 0x004840b0 CUiBuildListRootNode_UpdateState: root-node component bar.
// Fort region st.buf 0x3e00 (only +0x3d8c count / +0x3d90 comp-pointer ARRAY
// POINTER + the self +0xfc slot are read); 8 component records (each 0x560:
// +0x54c def ptr
// pinned, +0x550 cur float, +0x438 flag byte) and def records (0x40, only
// +0x28 max float read) - floats from st.fill = arbitrary bit patterns incl
// NaN/inf, which is FINE for x87 (both sides compute identically; __ftol's
// INT64_MIN path: EAX=LOW dword=0, promotion still reached). cur pinned
// 1-in-4 to small/0/negative to reach the level==0 promotion arm (FCOMP
// C3=EQ-or-NaN: fires iff accCur nonzero AND ordered, RE_NOTES 557-fn2) and the ratio
// window; max pinned 1-in-4 to 0 (accMax=0 -> +-inf/NaN ratio -> __ftol
// INT64_MIN -> EAX=0 -> promotion decides: level 1 if accCur nonzero and
// ordered, else 0; index 0/1 of the color map either way). flags: bit1 (bar gate),
// bit10 (0x1000 arm) and prev(+0x24) xor arms random; timer +0x1a 0..3;
// fort==0 arm 1-in-4 (self gets 0x10000000 - NOT freed here, only CHILDREN
// with bit28 are deleted, kids keep +0x20 = 0). Kids = zeroed base-vtable
// 0x0053c610 chain (ModifyStateFlagsRecursive walk + children's 1998
// UpdateState at both sides, cam+0x38 gated).
RE_SELFTEST(0x004840b0, "CUiBuildListRootNode_UpdateState", 300) {
    uint8_t *self = (uint8_t *)st.buf(0, 0x100);          // 256 B: the FAIL dump shows it
    st.fill(self, 0x100);
    uint32_t fl = (uint32_t)st.range(0, 0x7fffffff);
    if (st.range(0, 3) != 0) fl |= 2u;                        // bar gate mostly ON
    *(uint32_t *)(self + 0x20) = fl;
    *(uint32_t *)(self + 0x24) = (uint32_t)st.range(0, 0x7fffffff);
    self[0x1a] = (uint8_t)st.range(0, 3);
    self[0x2c] = (uint8_t)st.range(0, 13);
    self[0x33] = (uint8_t)st.range(0, 3);
    uint8_t *fort = (uint8_t *)st.buf(1, 0x3e00);
    st.fill(fort, 0x3e00);
    uint8_t *comps = (uint8_t *)st.buf(2, 8 * 0x560);         // 8 records + slack
    st.fill(comps, 8 * 0x560);
    uint8_t *defs = (uint8_t *)st.buf(3, 0x300);            // +0x200: the
    st.fill(defs, 0x300);                                   // comp-pointer array
    int32_t nComp = (int32_t)st.range(0, 7);
    *(int32_t *)(fort + 0x3d8c) = nComp;
    // POINTER-to-array model (proved THIS session by a Unicorn trace of the
    // 1998 bytes: MOV EAX,[EDX+0x3d90]; MOV EAX,[EAX+ECX*4]): [fort+0x3d90]
    // holds a pointer to the dword array of component pointers.
    *(uint32_t *)(fort + 0x3d90) = (uint32_t)(uintptr_t)(defs + 0x200);
    for (int32_t i = 0; i < 8; ++i) {
        *(uint32_t *)(defs + 0x200 + 4u * (uint32_t)i) =
            (uint32_t)(uintptr_t)(comps + 0x560u * (uint32_t)i);
        *(uint32_t *)(comps + 0x560u * (uint32_t)i + 0x54c) =
            (uint32_t)(uintptr_t)(defs + 0x40u * (uint32_t)i);
    }
    if (st.range(0, 3) == 0) {                                // cur: 0/small/neg arm
        for (int32_t i = 0; i < 8; ++i)
            *(uint32_t *)(comps + 0x560u * (uint32_t)i + 0x550) =
                (uint32_t)(int32_t)((int32_t)st.range(0, 4) - 2) * 0x3c000000u | (uint32_t)st.range(0, 0x3fffff);
    }
    if (st.range(0, 3) == 0) {                                // max = 0 arm
        for (int32_t i = 0; i < 8; ++i) *(uint32_t *)(defs + 0x40u * (uint32_t)i + 0x28) = 0;
    }
    if (st.range(0, 1) == 0) *(uint32_t *)(self + 0xfc) = 0;  // self-delete-flag arm
    else *(uint32_t *)(self + 0xfc) = (uint32_t)(uintptr_t)fort;
    uint8_t *kids = (uint8_t *)st.buf(4, 0x200);              // zeroed
    *(uint32_t *)(kids + 0x00) = 0x0053c610u;
    *(uint32_t *)(kids + 0x08) = (uint32_t)(uintptr_t)(kids + 0x100);
    *(uint32_t *)(kids + 0x100) = 0x0053c610u;
    *(uint32_t *)(self + 0x0c) = (st.range(0, 3) == 0) ? 0u
                                                       : (uint32_t)(uintptr_t)kids;
    uint8_t *cam = (uint8_t *)st.buf(5, 0x200);
    *(uint32_t *)(cam + 0x38) = (uint32_t)st.range(0, 2);
    uint8_t *hud = (uint8_t *)st.buf(6, 0x1408);
    uint32_t realCam = *(uint32_t *)(uintptr_t)0x005bde80u;
    uint32_t realHud = *(uint32_t *)(uintptr_t)0x005b6dfcu;
    *(uint32_t *)(uintptr_t)0x005bde80u = (uint32_t)(uintptr_t)cam;
    *(uint32_t *)(uintptr_t)0x005b6dfcu = (uint32_t)(uintptr_t)hud;
    st.call<void (__attribute__((thiscall)) *)(void *)>(self);
    *(uint32_t *)(uintptr_t)0x005bde80u = realCam;
    *(uint32_t *)(uintptr_t)0x005b6dfcu = realHud;
}

// 0x004816c0 CUiTreeNode_HitTestNode: mouse hit-test walk over a child/sibling
// chain. Fixture: self flags gate bits 1|0x40000 mostly ON; bits 4/8/0x10/0x100/
// 0x1000 random (width chain + direct-to-child-loop arm + label-box arm);
// [self+0x35] small labelWidth; [self+0xd8] = clip block (UNGUARDED read of
// [clip+8] in the width clamp - keep it a live st.buf); lay block pinned (bytes
// 0x17/0x18 arbitrary int8, dword [+0] = 0x140 arm 1-in-6).
// Two children (chain via +0x08) share one st.buf vtable block whose slot +0x18 is
// either the REAL 1998 bytes at 0x004816c0 (selftest runs no hooks: both sides get
// the original there -> a valid, equal arm; child flags +0x20 = 0 keeps the child
// at its first gate, EAX = its baseY arg feeds the sibling-arg2 ADD ECX,EAX chain)
// or st9_hit_stub below (deterministic 0/1 + optional outHit write -> walks the
// "child found" and "next sibling" arms). [child+0xc] = 0 (no recursion).
static int32_t s_st9_ret;
static int32_t s_st9_setout;
static int32_t __attribute__((thiscall)) st9_hit_stub(void *self, int32_t a1,
    int32_t a2, int32_t a3, int32_t a4, void **out)
{
    (void)self; (void)a1; (void)a2; (void)a3; (void)a4;
    if (s_st9_setout != 0 && out != NULL) out[0] = (void *)(uintptr_t)0x00480001u;
    return s_st9_ret;
}
RE_SELFTEST(0x004816c0, "CUiTreeNode_HitTestNode", 300) {
    uint8_t *self = (uint8_t *)st.buf(0, 0x200);
    st.fill(self, 0x200);
    uint32_t fl = 1u | 0x40000u;                              // gate mostly ON
    fl |= (uint32_t)st.range(0, 1) << 2;                      // bit4 (icon box/width)
    fl |= (uint32_t)st.range(0, 1) << 3;                      // bit8
    fl |= (uint32_t)st.range(0, 1) << 4;                      // bit0x10 (child-loop arm)
    fl |= (uint32_t)st.range(0, 1) << 8;                      // bit0x100 (width 0xd/0x11)
    fl |= (uint32_t)st.range(0, 1) << 12;                     // bit0x1000 (+6/+a)
    if (st.range(0, 7) == 0) fl &= ~3u;                       // early-return arm
    if (st.range(0, 9) == 0) fl &= ~0x40000u;
    *(uint32_t *)(self + 0x20) = fl;
    *(uint32_t *)(self + 0x24) = fl;
    self[0x35] = (uint8_t)st.range(0, 200);                   // labelWidth
    uint8_t *clip = (uint8_t *)st.buf(1, 0x40);
    st.fill(clip, 0x40);
    *(uint32_t *)(self + 0xd8) = (uint32_t)(uintptr_t)clip;
    uint8_t *kids = (uint8_t *)st.buf(2, 0x200);              // 2 x 0x100 nodes
    *(uint32_t *)(kids + 0x08) = (uint32_t)(uintptr_t)(kids + 0x100);
    *(uint32_t *)(kids + 0x0c) = 0;                          // no recursion
    *(uint32_t *)(kids + 0x20) = 0;                          // child gate OFF
    *(uint32_t *)(kids + 0xd8) = (uint32_t)(uintptr_t)clip;
    *(uint32_t *)(kids + 0x100 + 0x08) = 0;                  // kid2 ends the chain
    *(uint32_t *)(kids + 0x100 + 0x0c) = 0;
    *(uint32_t *)(kids + 0x100 + 0x20) = 0;
    *(uint32_t *)(kids + 0x100 + 0xd8) = (uint32_t)(uintptr_t)clip;
    s_st9_ret = (int32_t)st.range(0, 1);
    s_st9_setout = (st.range(0, 1) == 0);
    uint8_t *vt = (uint8_t *)st.buf(3, 0x60);
    *(uint32_t *)(vt + 0x18) = (st.range(0, 1) == 0)
        ? 0x004816c0u : (uint32_t)(uintptr_t)&st9_hit_stub;
    *(uint32_t *)(kids + 0x00) = (uint32_t)(uintptr_t)vt;
    *(uint32_t *)(kids + 0x100 + 0x00) = (uint32_t)(uintptr_t)vt;
    *(uint32_t *)(self + 0x0c) = (st.range(0, 2) == 0) ? 0u
                                                       : (uint32_t)(uintptr_t)kids;
    uint8_t *lay = (uint8_t *)st.buf(4, 0x110);
    st.fill(lay, 0x110);
    if (st.range(0, 5) == 0) *(int32_t *)(lay + 0x00) = 0x140;
    g_pHudLayout_5b6e10 = lay;
    uint8_t *outb = (uint8_t *)st.buf(5, 0x20);  // zeroed: no pre-set hit; the
    // found-arm comes from st9_hit_stub (s_st9_setout), the sibling-walk arm from
    // setout=0 or from the real-1998-child slot which never writes the record.
    int32_t bx = (int32_t)((int32_t)st.range(0, 1400) - 500);
    int32_t by = (int32_t)((int32_t)st.range(0, 1200) - 500);
    int32_t mx = bx + (int32_t)((int32_t)st.range(0, 100) - 40);
    int32_t my = by + (int32_t)((int32_t)st.range(0, 100) - 40);
    st.ret(st.call<int32_t (__attribute__((thiscall)) *)(void *, int32_t, int32_t,
        int32_t, int32_t, void **)>(self, bx, by, mx, my, (void **)outb));
}

// 0x00483e00 CUiBuildListRootNode_ClearFortressLink: release the +0xfc held link.
// Session-559 decode (exe bytes, see the world.cpp header): ALL arms are normal paths,
// no fault anywhere. Arms: (a) held==0 -> 00483e0a JZ 00483e2c plain RET, no stores;
// (b) held!=0 + [self+0x100] != 0 -> store [held+0x20]=0, [self+0xfc]=0 (the pointer is
// never CALLED); (c) held!=0 + [self+0x100]==0 -> JZ 00483e22 alternate store block
// [held+0x1c]=0, [self+0xfc]=0. EAX at RET = held (a harness buffer address, differs per
// side) so the return is NOT st-ret'ed; the memory diff of self/held covers every write.
RE_SELFTEST(0x00483e00, "CUiBuildListRootNode_ClearFortressLink", 240) {
    uint8_t *self = (uint8_t *)st.buf(0, 0x110);
    st.fill(self, 0x110);
    uint8_t *held = (uint8_t *)st.buf(1, 0x40);
    st.fill(held, 0x40);
    *(uint32_t *)(self + 0xfc) = (st.range(0, 3) == 0)
        ? 0u : (uint32_t)(uintptr_t)held;                     // arm (a) 1-in-4
    *(uint32_t *)(self + 0x100) = (st.range(0, 3) == 0)
        ? 0u : (uint32_t)(uintptr_t)&st9_hit_stub;            // arm (b)/(c)
    st.call<void (__attribute__((thiscall)) *)(void *)>(self);
}

// 0x00480e20 CUiTreeNode_BlitInfoTipToBackBuffer (vtable +0x44): arms = visibility byte
// [self+0x4a] == 0 (early RET: 00480e28 JZ 00480ebf, nothing touched) and != 0 with the
// full path. Mock surfaces: [0x005fe230] = an st.buf object whose vtable (another
// st.buf) has slot +0x14 = st10_blt_stub (__stdcall, 6 stack args = the 6 pushes of
// 00480e80-9a, callee pops 0x18 because 00480e9e has no ADD ESP); the stub runs on BOTH
// sides from the same fixture value, so no Blt is ever issued to a real surface.
// [0x005fe238] is only a pointer argument (never dereferenced by the mock) -> a fixed
// marker. The tail 0047df70 AddDirtyRect runs as the 1998 bytes on the original side
// (no hooks in the harness) and as the same-TU C rebuild on the rebuilt side; both get
// the st8_wireZero CHudManager mock + s_rec6 scratch exactly like the passing
// RE_SELFTEST(0x0047df70) fixture, with small coords. SetRect goes to the real user32
// import in both processes and writes only the two stack RECTs (not part of the diff);
// the return value is undefined in the original (the tail call's EAX) -> no st.ret.
static uint32_t __attribute__((stdcall)) st10_blt_stub(void *self, void *dstRc,
    void *srcSurf, void *srcRc, uint32_t flags, void *fx)
{
    (void)self; (void)dstRc; (void)srcSurf; (void)srcRc; (void)flags; (void)fx;
    return 0;
}
RE_SELFTEST(0x00480e20, "CUiTreeNode_BlitInfoTipToBackBuffer", 240) {
    uint8_t *self = (uint8_t *)st.buf(0, 0x100);
    st.fill(self, 0x100);
    self[0x4a] = (uint8_t)(st.range(0, 2) == 0 ? 0 : st.range(1, 255));
    if (self[0x4a] != 0) {
        uint8_t *hud = (uint8_t *)st.buf(1, 0x1c00); st.fill(hud, 0x1c00);
        s_rec6 = (uint8_t *)st.buf(4, 96 * 0x1c + 4); *(uint32_t *)s_rec6 = 0;
        st8_wireZero(hud);
        *(uint32_t *)(uintptr_t)0x005b6dfcu = (uint32_t)(uintptr_t)hud;
        *(int32_t *)(uintptr_t)0x005b6ef0u = (int32_t)((int32_t)st.range(0, 720) - 100);
        *(int32_t *)(uintptr_t)0x005b6ef4u = (int32_t)((int32_t)st.range(0, 500) - 100);
        *(int32_t *)(uintptr_t)0x005b6f00u = (int32_t)st.range(1, 120);
        *(int32_t *)(uintptr_t)0x005b6f04u = (int32_t)st.range(1, 120);
        *(int32_t *)(uintptr_t)0x005b3a80u = (int32_t)((int32_t)st.range(0, 350) - 50);
        *(int32_t *)(uintptr_t)0x005b3a84u = (int32_t)((int32_t)st.range(0, 350) - 50);
        uint8_t *vt = (uint8_t *)st.buf(2, 0x60);
        *(uint32_t *)(vt + 0x14) = (uint32_t)(uintptr_t)&st10_blt_stub;
        uint8_t *surf = (uint8_t *)st.buf(3, 0x10);
        *(uint32_t *)surf = (uint32_t)(uintptr_t)vt;
        *(uint32_t *)(uintptr_t)0x005fe230u = (uint32_t)(uintptr_t)surf;
        *(uint32_t *)(uintptr_t)0x005fe238u = 0x00480001u;
    }
    st.call<void (__attribute__((thiscall)) *)(void *)>(self);
}

// 0x00481980 CUiTreeNode_BoxSelectNode (vtable +0x1c, 5-arg RET 0x14): the countdown
// walker. Fixture: self flags bits 1|0x40000 mostly ON (early-RET arms 1-in-8 each),
// bits 4/8/0x10/0x100/0x1000 random; +0x35 labelWidth; +0xd8 = clip (UNGUARDED
// [clip+8] read, like the HitTestNode test); +0xe0 pinned non-NULL 2/3 (the region-
// centre arm's guard) with +0xe4..+0xf0 from st.fill; 2 children chained through +0x08
// sharing one st.buf vtable whose slot +0x18 is unused and +0x1c is either the REAL
// 1998 bytes (child flags 0 -> the child just returns its threaded baseY and never
// touches the counter: an equal arm on both sides) or st11_box_stub (returns
// baseY + s_st11_ret and optionally bumps *pCount -> walks the >0x3e8 stop arm).
// *pCount input 0..3 (cnt = input-1 walks the == 0 exhaustion and the == 0 walk/region
// branches); arg4 in {0, 1, 2, 300}; out POINT in its own zeroed st.buf. The returned
// EAX (the threaded baseY) IS st-ret'ed: it is the value the 1998 caller 0x004818f0
// feeds to the next sibling, and no RET path here returns a pointer.
static int32_t s_st11_ret;
static int32_t s_st11_bump;
static int32_t __attribute__((thiscall)) st11_box_stub(void *self, int32_t baseX,
    int32_t baseY, int32_t *pCount, int32_t arg4, int32_t arg5)
{
    (void)self; (void)baseX; (void)arg4; (void)arg5;
    if (s_st11_bump != 0) *pCount += s_st11_bump;
    return baseY + s_st11_ret;
}
RE_SELFTEST(0x00481980, "CUiTreeNode_BoxSelectNode", 300) {
    uint8_t *self = (uint8_t *)st.buf(0, 0x200);
    st.fill(self, 0x200);
    uint32_t fl = 1u | 0x40000u;
    fl |= (uint32_t)st.range(0, 1) << 2;                       // bit4 (f4)
    fl |= (uint32_t)st.range(0, 1) << 3;                       // bit8
    fl |= (uint32_t)st.range(0, 1) << 4;                       // bit0x10
    fl |= (uint32_t)st.range(0, 1) << 8;                       // bit0x100 (width 0xd/0x11)
    fl |= (uint32_t)st.range(0, 1) << 12;                      // bit0x1000 (+6/+a)
    if (st.range(0, 7) == 0) fl &= ~3u;                        // both visibility gates off
    if (st.range(0, 7) == 0) fl &= ~0x40000u;
    *(uint32_t *)(self + 0x20) = fl;
    self[0x35] = (uint8_t)st.range(0, 200);
    uint8_t *clip = (uint8_t *)st.buf(1, 0x40);
    st.fill(clip, 0x40);
    *(uint32_t *)(self + 0xd8) = (uint32_t)(uintptr_t)clip;
    *(uint32_t *)(self + 0xe0) = (st.range(0, 2) == 0) ? 0u
                                                       : (uint32_t)(uintptr_t)clip;
    uint8_t *kids = (uint8_t *)st.buf(2, 0x200);               // 2 x 0x100 nodes
    *(uint32_t *)(kids + 0x08) = (uint32_t)(uintptr_t)(kids + 0x100);
    *(uint32_t *)(kids + 0x0c) = 0;
    *(uint32_t *)(kids + 0x20) = 0;                           // child gate OFF
    *(uint32_t *)(kids + 0xd8) = (uint32_t)(uintptr_t)clip;
    *(uint32_t *)(kids + 0x100 + 0x08) = 0;
    *(uint32_t *)(kids + 0x100 + 0x0c) = 0;
    *(uint32_t *)(kids + 0x100 + 0x20) = 0;
    *(uint32_t *)(kids + 0x100 + 0xd8) = (uint32_t)(uintptr_t)clip;
    uint8_t *vt = (uint8_t *)st.buf(3, 0x60);
    *(uint32_t *)(vt + 0x1c) = (st.range(0, 1) == 0)
        ? 0x00481980u : (uint32_t)(uintptr_t)&st11_box_stub;
    *(uint32_t *)(kids + 0x00) = (uint32_t)(uintptr_t)vt;
    *(uint32_t *)(kids + 0x100 + 0x00) = (uint32_t)(uintptr_t)vt;
    *(uint32_t *)(self + 0x0c) = (st.range(0, 2) == 0) ? 0u
                                                       : (uint32_t)(uintptr_t)kids;
    s_st11_ret = (int32_t)st.range(0, 1);
    s_st11_bump = (st.range(0, 3) == 0) ? (int32_t)st.range(1, 1200) : 0;
    uint8_t *lay = (uint8_t *)st.buf(6, 0x110);          // g_pHudLayout_5b6e10 (00481998)
    st.fill(lay, 0x110);                                 // [lay+0x17]/[lay+0x18]/[lay]
    if (st.range(0, 3) == 0) *(int32_t *)lay = 0x140;    // the width-chain 0x140 arm
    g_pHudLayout_5b6e10 = lay;
    int32_t *cnt = (int32_t *)st.buf(4, 8);
    *cnt = (int32_t)st.range(0, 3);
    uint8_t *out = (uint8_t *)st.buf(5, 8);                    // out POINT (zeroed)
    int32_t bx = (int32_t)((int32_t)st.range(0, 1000) - 400);
    int32_t by = (int32_t)((int32_t)st.range(0, 900) - 400);
    int32_t a4tab[4] = { 0, 1, 2, 300 };
    int32_t a4 = a4tab[st.range(0, 3)];
    st.ret(st.call<int32_t (__attribute__((thiscall)) *)(void *, int32_t, int32_t,
        int32_t *, int32_t, int32_t)>(self, bx, by, cnt, a4, (int32_t)(uintptr_t)out));
}

// 0x00481f30 CUiTreeNode_Render3DBracket (the BASE vtable +0x30 body): the same 5-mode
// structure as the 0x00485540 / 0x004838a0 tests (mode 0 no bracket + bMode 0 -> nothing;
// mode 1 bracket 0 + bMode != 0 -> walk only; mode 2 bracket + bMode != 0 + 0xc0 CLEAR ->
// no drawing but walk; mode 3 draw + walk; mode 4 draw, no walk) plus the base body's own
// arms: flag 0x100 (bar block), 0x200 (variant A vs B), 0x1000 (bar-tail blit) and the
// rowA >= 2 / < 2 pair inside it. bracketDepth st.range(0, 440) - 40 crosses both clamps
// ((dep-0xe)>>3 vs 0xc and (dep-6)>>3 vs 4) and gives negative SAR rows (most negative
// corner index 4*((-40-0xe)>>3)+3 = -25, 28*-25 = -700; largest 0xc*4+6 = 54 -> 0x5d8, and
// the +0x60a table word at rowA <= 4 -> 0x67a): g_pHudAnchors_5b1a50 is pinned 0x800 into a
// 0x2000 st.buf so every entry read stays mapped. stBracket_setup (above the 0x00485540
// test) gives every entry a drawable desc and logs each Blt, so the two bar patches of
// variant A (00482080..00482158) and the tail blit are compared. Kids carry the base vtable
// 0x0053c610 (+0x30 = 0x00481f30) with their +0xe0/+0x0c zeroed -> depth-2 pass-through,
// RET 8 matches.
RE_SELFTEST(0x00481f30, "CUiTreeNode_Render3DBracket", 240) {
    uint8_t *self = (uint8_t *)st.buf(0, 0x100);
    st.fill(self, 0x100);                            // +0x2c..+0x34 bar bytes stay random
    int nMode = (int)st.range(0, 4);
    *(uint32_t *)(self + 0xe0) = (nMode >= 2) ? 1u : 0u;
    *(int32_t *)(self + 0xf4) = (int32_t)((int32_t)st.range(0, 440) - 40);
    for (int i = 0; i < 4; ++i)
        *(int32_t *)(self + 0xe4 + 4u * (uint32_t)i) = (int32_t)((int32_t)st.range(0, 1000) - 500);
    uint32_t fl = *(uint32_t *)(self + 0x20) & ~0x13c0u;
    if (st.range(0, 1) == 0) fl |= 0x100u;
    if (st.range(0, 1) == 0) fl |= 0x200u;
    if (st.range(0, 1) == 0) fl |= 0x1000u;
    if (nMode == 3) fl |= 0xc0u;
    if (nMode == 2) fl &= ~0xc0u;
    *(uint32_t *)(self + 0x20) = fl;
    int32_t bMode = (nMode == 0 || nMode == 4) ? 0 : (int32_t)st.range(1, 3);
    uint8_t *kids = (uint8_t *)st.buf(1, 0x200);                  // zeroed
    *(uint32_t *)(kids + 0x00) = 0x0053c610u;
    *(uint32_t *)(kids + 0x08) = (uint32_t)(uintptr_t)(kids + 0x100);
    *(uint32_t *)(kids + 0x100) = 0x0053c610u;
    *(uint32_t *)(self + 0x0c) = (uint32_t)(uintptr_t)kids;
    uint8_t *clip = (uint8_t *)st.buf(2, 0x10);
    uint8_t *tblBig = (uint8_t *)st.buf(3, 0x2000);
    uint8_t *tbl = tblBig + 0x800;
    stBracket_setup(st, tblBig, 0x2000, tbl, clip, 4, 5);   // drawable descs + Blt log
    uint32_t realTbl = *(uint32_t *)(uintptr_t)0x005b1a50u;
    *(uint32_t *)(uintptr_t)0x005b1a50u = (uint32_t)(uintptr_t)tbl;
    st.call<void (__attribute__((thiscall)) *)(void *, int32_t, void *)>(
        self, bMode, clip);
    *(uint32_t *)(uintptr_t)0x005b1a50u = realTbl;
}

// 0x004747a0 Draw2D_ZBufferedClippedLine16Bit: the clip dispatch runs the REAL
// g_LineClipFuncTable_558a50 routines (1998 code, never rebuilt -> identical on both
// sides), so the arm only varies the box and the two endpoints and keeps the DDA writes
// mapped. M145-36: the two row tables are NO LONGER zeroed. The body indexes both of
// them by the painted row (world.cpp:33843-44: `colBase + (rowsA[rowIdx] + x)` /
// `zBase + (rowsB[rowIdx] + x)`, asm cites 00474a40-4b / 00474a54-5f), so with the old
// all-zero tables every row mapped to offset 0 and a wrong row start (x instead of y,
// a missing indirection, a wrong scale) stored at the same address and passed.
// rowTab[i] = i*64 with 64 entries; the surfaces are 0x2800 bytes with the frame pinned
// 0x400 inside, which bounds every write: the DDA rows stay within the endpoints/box
// (clipped x,y <= box[2]-1 <= 45; an unclipped same-region pair keeps y <= 56, plus the
// fixed-point overshoot) -> worst WORD index 57*64 + 58 = 3706 -> 0x400 + 7412 < 0x2800,
// and the most negative is -8 words = -16 B, inside the 0x400 slack.
// Box right/bottom are EXCLUSIVE (the body stores box[2]-1 / box[3]-1 into the clip
// globals at 0x004747e9 / 0x00474812); y stays >= 0 so a row index never goes negative.
// M145-36 also randomises g_Pal16Table_5b3fb8 (the pen WORD is read once per call:
// world.cpp:33808 `g_Pal16Table_5b3fb8[(uint32_t)colorIdx & 0xffu]`, cites 004749af-b7),
// so the STORED WORD, not only its address, is compared.
RE_SELFTEST(0x004747a0, "Draw2D_ZBufferedClippedLine16Bit", 240) {
    const int W = 64, NROW = 64;
    uint8_t *surfBig = (uint8_t *)st.buf(0, 0x2800);
    uint8_t *zBig = (uint8_t *)st.buf(1, 0x2800);
    st.fill(surfBig, 0x2800);
    st.fill(zBig, 0x2800);
    uint16_t *surf = (uint16_t *)(surfBig + 0x400);
    uint16_t *zbuf = (uint16_t *)(zBig + 0x400);
    int32_t *rowA = (int32_t *)st.buf(2, NROW * 4);   // M145-36: real row starts
    int32_t *rowB = (int32_t *)st.buf(3, NROW * 4);
    for (int i = 0; i < NROW; ++i) { rowA[i] = i * W; rowB[i] = i * W; }
    g_BackBufferBits = (uint32_t)(uintptr_t)surf;
    g_RowStartTable_5b9a38 = rowA;
    g_ZBufferBits = (uint32_t)(uintptr_t)zbuf;
    g_pBuf_5bc4e8 = rowB;
    int32_t *box = (int32_t *)st.buf(4, 0x10);
    box[0] = (int32_t)st.range(0, 6);                 // left
    box[1] = (int32_t)st.range(0, 6);                 // top
    box[2] = (int32_t)st.range(34, 46);               // right (exclusive)
    box[3] = (int32_t)st.range(34, 46);               // bottom (exclusive)
    int32_t x1 = (int32_t)((int32_t)st.range(0, 64) - 8);           // ECX
    int32_t y1 = (int32_t)st.range(0, 56);            // EDX
    int32_t z1 = (int32_t)((int32_t)st.range(0, 40000) - 20000);
    int32_t x2 = (int32_t)((int32_t)st.range(0, 64) - 8);           // both DDA arms occur
    int32_t y2 = (int32_t)st.range(0, 56);
    int32_t z2 = (int32_t)((int32_t)st.range(0, 40000) - 20000);
    int32_t colorIdx = (int32_t)st.rand();            // low byte only indexes 0x005b3fb8
    st_pal16_save();
    for (int i = 0; i < 256; ++i) g_Pal16Table_5b3fb8[i] = (uint16_t)st.rand();
    st.call<void (__attribute__((fastcall)) *)(int32_t, int32_t, int32_t, int32_t,
                                               int32_t, int32_t, int32_t, const int32_t *)>(
        x1, y1, z1, x2, y2, z2, colorIdx, box);
    st_pal16_restore();
}

// 0x00474e00 Draw2D_ClippedLine16Bit: the same arm shape as the 0x004747a0 test above -
// the clip dispatch runs the REAL 1998 g_LineClipFuncTable_558a50 routines (never
// rebuilt, so identical on both sides) and only the box and the two endpoints vary. No z
// buffer here. M145-36: the row table is no longer zeroed - the body writes
// `colBase[rowsA[row] + x]` (X-major world.cpp:34018, cites 0047504e-0x0047505b; Y-major
// :34044, cites 0047509b-0x004750ac, where the row index is the loop counter), so an
// all-zero table made every row map to offset 0 and a wrong row start passed.
// rowTab[i] = i*64, surface 0x2800 bytes pinned 0x400 inside: worst WORD index
// 57*64 + 58 = 3706 -> 0x400 + 7412 < 0x2800; the most negative store is -8 words
// (an unclipped same-region pair with x >= -8), inside the 0x400 slack. Clipped x/y are
// within box[0]..box[2]-1 = 0..45 and the fixed-point overshoot is under two pixels.
// The pen WORD (00474fe0-e9, `g_Pal16Table_5b3fb8[colorIdx & 0xffu]` at world.cpp:33983)
// is armed by the randomised palette too.
RE_SELFTEST(0x00474e00, "Draw2D_ClippedLine16Bit", 240) {
    const int W = 64, NROW = 64;
    uint8_t *surfBig = (uint8_t *)st.buf(0, 0x2800);
    st.fill(surfBig, 0x2800);
    uint16_t *surf = (uint16_t *)(surfBig + 0x400);
    int32_t *rowA = (int32_t *)st.buf(1, NROW * 4);   // M145-36: real row starts
    for (int i = 0; i < NROW; ++i) rowA[i] = i * W;
    g_BackBufferBits = (uint32_t)(uintptr_t)surf;
    g_RowStartTable_5b9a38 = rowA;
    int32_t *box = (int32_t *)st.buf(2, 0x10);
    box[0] = (int32_t)st.range(0, 6);                 // left
    box[1] = (int32_t)st.range(0, 6);                 // top
    box[2] = (int32_t)st.range(34, 46);               // right (exclusive)
    box[3] = (int32_t)st.range(34, 46);               // bottom (exclusive)
    int32_t x1 = (int32_t)((int32_t)st.range(0, 64) - 8);           // ECX
    int32_t y1 = (int32_t)st.range(0, 56);            // EDX
    int32_t x2 = (int32_t)((int32_t)st.range(0, 64) - 8);           // both DDA arms occur
    int32_t y2 = (int32_t)st.range(0, 56);
    uint32_t colorIdx = st.rand();                    // low byte only indexes 0x005b3fb8
    st_pal16_save();
    for (int i = 0; i < 256; ++i) g_Pal16Table_5b3fb8[i] = (uint16_t)st.rand();
    st.call<void (__attribute__((fastcall)) *)(int32_t, int32_t, int32_t, int32_t,
                                               uint32_t, const int32_t *)>(
        x1, y1, x2, y2, colorIdx, box);
    st_pal16_restore();
}

// 0x004743e0 Draw2D_ZBufferedClippedLine8Bit: same arms as the 0x004747a0 test (the clip
// dispatch runs the REAL 1998 g_LineClipFuncTable_558a50 routines). Here the colour goes
// to the BYTE-addressed 8-bit surface and the depth to the word z buffer. M145-36: both
// row tables are real now (rowTab[i] = i*64) - the body indexes them per pixel
// (`colBase + (rowsA[rowIdx] + x)` BYTE at world.cpp:34176, cites 00474688-0x00474698,
// and `zBase + (rowsB[rowIdx] + x)` WORD at :34177, cites 0047468b-0x0047469a; the
// Y-major legs are :34217-18, cites 0047473e-0x00474750 / 0047474c-0x0047475a), so the
// old all-zero tables hid the row indirection for BOTH surfaces.
// Bounds: colour max 0x400 + (57*64 + 58) = 4730 B < 0x1800; depth max
// 0x400 + 2*3706 = 8436 B < 0x2800; most negative is -8 (colour) / -16 B (depth), inside
// the 0x400 slack. Colour is the raw byte of arg5 (no palette lookup, world.cpp:34130
// `pen = (uint8_t)color`, cites 004746ac), y stays >= 0.
RE_SELFTEST(0x004743e0, "Draw2D_ZBufferedClippedLine8Bit", 240) {
    const int W = 64, NROW = 64;
    uint8_t *surfBig = (uint8_t *)st.buf(0, 0x1800);
    uint8_t *zBig = (uint8_t *)st.buf(1, 0x2800);
    st.fill(surfBig, 0x1800);
    st.fill(zBig, 0x2800);
    uint8_t *surf = surfBig + 0x400;
    uint16_t *zbuf = (uint16_t *)(zBig + 0x400);
    int32_t *rowA = (int32_t *)st.buf(2, NROW * 4);   // M145-36: real row starts
    int32_t *rowB = (int32_t *)st.buf(3, NROW * 4);
    for (int i = 0; i < NROW; ++i) { rowA[i] = i * W; rowB[i] = i * W; }
    g_BackBufferBits = (uint32_t)(uintptr_t)surf;
    g_RowStartTable_5b9a38 = rowA;
    g_ZBufferBits = (uint32_t)(uintptr_t)zbuf;
    g_pBuf_5bc4e8 = rowB;
    int32_t *box = (int32_t *)st.buf(4, 0x10);
    box[0] = (int32_t)st.range(0, 6);                 // left
    box[1] = (int32_t)st.range(0, 6);                 // top
    box[2] = (int32_t)st.range(34, 46);               // right (exclusive)
    box[3] = (int32_t)st.range(34, 46);               // bottom (exclusive)
    int32_t x1 = (int32_t)((int32_t)st.range(0, 64) - 8);           // ECX
    int32_t y1 = (int32_t)st.range(0, 56);            // EDX
    int32_t z1 = (int32_t)((int32_t)st.range(0, 40000) - 20000);
    int32_t x2 = (int32_t)((int32_t)st.range(0, 64) - 8);           // both DDA arms occur
    int32_t y2 = (int32_t)st.range(0, 56);
    int32_t z2 = (int32_t)((int32_t)st.range(0, 40000) - 20000);
    uint32_t color = st.rand();                       // only its low byte is painted
    st.call<void (__attribute__((fastcall)) *)(int32_t, int32_t, int32_t, int32_t,
                                               int32_t, int32_t, uint32_t,
                                               const int32_t *)>(
        x1, y1, z1, x2, y2, z2, color, box);
}

// ---------------------------------------------------------------------------
// M143-C1 (review 1126 #4): 0x004882c0 CUiInfoPanelButtonNode_OnCtrlKeyCommand,
// cmdCode 0 cases 0..3 (the four paths M143-C1 changed). thiscall(self, cmdCode,
// cmdBuf), RET 0x8 (c20800 at 00488322).
// RECORDING MOCKS: a 5-byte JMP is patched over the ORIGINAL entries of
// SoundPlayChannel 0x005220f0 (RET 4) and SoundSetChannelPos 0x005223c0 (RET 0x14);
// both builds reach them through RE_FUNC = the raw VA (re.h proxy build), so both
// sides call the recorders, which log every argument (floats as raw bits) into
// st.buf(7). The fire handler of case 2 is a recorder written into the .data table
// g_ComponentFireFnTable_546a88 (thiscall, 3 stack args, RET 0xc - a 2-arg call
// would leave ESP off by 4 and shows as a stack FAIL). The .text patches are
// undone at the end of every case; inputs never fault (all pointers are buffers).
//  - case 0: UnitDef_CountValidStatLines 0x00477910 runs for real with EDX = 4
//    (0048835d); statOrder 0x00557150 = len x 0x90 + 0xff, so every id takes the
//    MOVSX-negative early return 1 of 0x00477980 (st_world.cpp 0x00477910 note) and
//    nLines = max(len - start, 0) - a wrong start index changes the page flags.
//  - case 1: n components; FastMath_Cos 0x004ada30 runs for real on a seeded
//    table 0x00559dc8..0x00569dc8 (.data, reset per side); the recorder sees
//    (id, s1, posY, s2, 0) then (0, s1, posY, s2, 0).
//  - case 2: fire recorder logs (comp, fireFnArg, def+0x214, 0).
//  - case 3: g_ClockPauseCount_5bd960 = 1 so no timeGetTime; the recorder sees
//    (0xd4, posX, [0x00589a84], posZ, 0).
// ---------------------------------------------------------------------------
static uint32_t *s_ip_log;
static uint32_t s_ip_n;
static void st_ip_log(uint32_t v)
{
    if (s_ip_n < 0xf0u) s_ip_log[s_ip_n] = v;
    s_ip_n++;
}
static uint32_t st_ip_fbits(float f)
{
    uint32_t u;
    memcpy(&u, &f, 4);
    return u;
}
static void __attribute__((thiscall)) st_ip_RecPlay(void *mgr, int32_t cue)
{
    st_ip_log(0xA0000001u);
    st_ip_log((uint32_t)(uintptr_t)mgr);
    st_ip_log((uint32_t)cue);
}
static void __attribute__((thiscall)) st_ip_RecSetPos(void *mgr, int32_t id, float x,
                                                      float y, float z, int32_t flag)
{
    st_ip_log(0xA0000002u);
    st_ip_log((uint32_t)(uintptr_t)mgr);
    st_ip_log((uint32_t)id);
    st_ip_log(st_ip_fbits(x));
    st_ip_log(st_ip_fbits(y));
    st_ip_log(st_ip_fbits(z));
    st_ip_log((uint32_t)flag);
}
static void __attribute__((thiscall)) st_ip_RecFire(void *comp, int32_t a1,
                                                    const uint8_t *a2, int32_t a3)
{
    st_ip_log(0xA0000003u);
    st_ip_log((uint32_t)(uintptr_t)comp);
    st_ip_log((uint32_t)a1);
    st_ip_log((uint32_t)(uintptr_t)a2);
    st_ip_log((uint32_t)a3);
}
static uint8_t s_ip_saved[2][5];
static int s_ip_have;
static void st_ip_write5(uintptr_t va, const uint8_t *b)
{
    DWORD old, tmp;
    VirtualProtect((void *)va, 5, PAGE_EXECUTE_READWRITE, &old);
    memcpy((void *)va, b, 5);
    VirtualProtect((void *)va, 5, old, &tmp);
    FlushInstructionCache(GetCurrentProcess(), (void *)va, 5);
}
static void st_ip_jmp(int k, uintptr_t va, void *to)
{
    if (!(s_ip_have & (1 << k))) {           // first use: keep the 1998 bytes
        memcpy(s_ip_saved[k], (const void *)va, 5);
        s_ip_have |= 1 << k;
    }
    uint8_t j[5];
    int32_t rel = (int32_t)((uintptr_t)to - (va + 5));
    j[0] = 0xE9;
    memcpy(j + 1, &rel, 4);
    st_ip_write5(va, j);
}

RE_SELFTEST(0x004882c0, "CUiInfoPanelButtonNode_OnCtrlKeyCommand", 400)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x200);
    uint8_t *cmd = (uint8_t *)st.buf(1, 0x10);
    uint8_t *cam = (uint8_t *)st.buf(2, 0x100);
    uint8_t *fort = (uint8_t *)st.buf(3, 0x4000);
    uint8_t *comps = (uint8_t *)st.buf(4, 0x1400);   // 3 x 0x600 + pointer array
    uint8_t *defs = (uint8_t *)st.buf(5, 0x800);     // 3 x 0x240
    uint8_t *misc = (uint8_t *)st.buf(6, 0x400);     // mgr / hud / sel node
    s_ip_log = (uint32_t *)st.buf(7, 0x400);
    s_ip_n = 0;
    uint8_t *mgr = misc, *hud = misc + 0x100, *selNode = misc + 0x200;

    uint32_t nId = st.range(0, 3);
    cmd[0] = 0x11;
    *(int32_t *)(self + 0xfc) = (int32_t)nId;              // m_nButtonId (00488342)
    *(int32_t *)(self + 0x100) = (int32_t)st.range(0, 1);  // m_nConfirmState_100
    *(uint32_t *)(self + 0x20) = st.rand();                // m_uStateFlags (case 2)
    RE_GLOBAL(uint32_t, 0x005b78c8) = (uint32_t)(uintptr_t)mgr;   // g_SoundMgr
    RE_GLOBAL(uint32_t, 0x005bde80) = (uint32_t)(uintptr_t)cam;   // camera controller
    *(uint32_t *)cam = (uint32_t)(uintptr_t)fort;          // ->targetFortress

    // case 0 inputs
    uint32_t slot = st.range(0, 3);
    *(int32_t *)(cam + 0xc0) = (int32_t)slot;              // activeBuildSlot
    *(int32_t *)(cam + 0xa4 + slot * 4) = (int32_t)st.range(0, 7); // def index
    uint8_t *so = (uint8_t *)(uintptr_t)0x00557150;        // statOrder (.data)
    uint32_t len = st.range(0, 12);
    for (uint32_t i = 0; i < len; i++) so[i] = 0x90;
    so[len] = 0xff;
    *(int16_t *)(hud + 0xf4) = (int16_t)st.range(1, 4);    // rows (004883a2)
    RE_GLOBAL(uint32_t, 0x005b6e10) = (uint32_t)(uintptr_t)hud;
    RE_GLOBAL(uint32_t, 0x005b6e90) = st.range(0, 1);      // g_bInspectorTechSpecs
    RE_GLOBAL(uint32_t, 0x005b70d8) = st.range(0, 3);      // spec page idx

    // case 1 inputs
    float *cosTbl = (float *)(uintptr_t)0x00559dc8;        // FastMath_Cos tables
    for (int i = 0; i < 0x4000; i++)
        cosTbl[i] = (float)((int)((i * 37u) & 63u) - 32) / 16.0f;
    uint32_t n = st.range(1, 3);
    uint32_t *arr = (uint32_t *)(comps + 0x1200);
    *(int32_t *)(fort + 0x3d8c) = (int32_t)n;
    *(uint32_t *)(fort + 0x3d90) = (uint32_t)(uintptr_t)arr;
    *(float *)(fort + 0x20c) = (float)(int32_t)((int32_t)st.range(0, 128) - 64) / 8.0f;  // heading
    *(float *)(fort + 0x1fc) = (float)(int32_t)((int32_t)st.range(0, 8000) - 4000) / 4.0f; // posX
    *(float *)(fort + 0x200) = (float)(int32_t)((int32_t)st.range(0, 8000) - 4000) / 4.0f; // posZ
    *(float *)(fort + 0x294) = (float)(int32_t)((int32_t)st.range(0, 800) - 400) / 4.0f;   // posY
    static const float kSize[5] = { 2.0f, 3.0f, 4.5f, 6.0f, 7.5f };
    for (uint32_t i = 0; i < 3; i++) {
        uint8_t *c = comps + i * 0x600, *d = defs + i * 0x240;
        arr[i] = (uint32_t)(uintptr_t)c;
        c[0x15c] = (uint8_t)st.range(0, 3);
        uint32_t of = st.range(0, 1);
        *(uint32_t *)(c + 0x3f0) = of;
        *(uint32_t *)(c + 0x3f4) = st.range(0, 3) ? of : of + 1;
        *(uint32_t *)(c + 0x54c) = (uint32_t)(uintptr_t)d;
        *(float *)(c + 0x00) = (float)(int32_t)((int32_t)st.range(0, 400) - 200) / 4.0f;  // localPos.x
        *(float *)(c + 0x08) = (float)(int32_t)((int32_t)st.range(0, 400) - 200) / 4.0f;  // localPos.z
        *(float *)(d + 0x0c) = kSize[st.range(0, 4)];                       // fSize0c
    }

    // case 2 inputs (component of the selected unit node = comps[0])
    *(uint32_t *)(selNode + 0x100) = (uint32_t)(uintptr_t)comps;
    RE_GLOBAL(uint32_t, 0x005b70a8) = (uint32_t)(uintptr_t)selNode;
    uint32_t fi = st.range(0, 3);
    defs[0x226] = (uint8_t)fi;
    defs[0x227] = (uint8_t)st.range(0, 255);                // MOVSX: negative too
    ((void **)(uintptr_t)0x00546a88)[fi] = (void *)&st_ip_RecFire;
    *(float *)(comps + 0x590) = (float)(int32_t)((int32_t)st.range(0, 1600) - 800) / 8.0f;
    *(float *)(comps + 0x58c) = (float)(int32_t)((int32_t)st.range(0, 1600) - 800) / 8.0f;

    // case 3 inputs
    *(uint32_t *)(fort + 0x2e0) = st.rand();
    RE_GLOBAL(float, 0x00589a84) = (float)(int32_t)((int32_t)st.range(0, 800) - 400) / 4.0f;
    RE_GLOBAL(uint32_t, 0x005bd960) = 1;                    // clock paused
    RE_GLOBAL(uint32_t, 0x005bd964) = st.rand();

    st_ip_jmp(0, 0x005220f0, (void *)&st_ip_RecPlay);
    st_ip_jmp(1, 0x005223c0, (void *)&st_ip_RecSetPos);
    st.call<void (__attribute__((thiscall)) *)(void *, int32_t, const uint8_t *)>(
        self, 0, cmd);
    st_ip_write5(0x005220f0, s_ip_saved[0]);
    st_ip_write5(0x005223c0, s_ip_saved[1]);
    st.ret(s_ip_n);
}

// ===========================================================================
// M143a (session 577, review 1126 rows #2 #3 #10): the three HUD button bodies of
// world.cpp that M143a fixed. Shared recorder stubs (hb_*). The self-test loader
// installs NO hooks (selftest.h:5), so RE_FUNC and the 1998 body both reach the raw
// VAs: the six 1998 .text entries used only by 0x004874e0 (SoundPlayChannel
// 0x005220f0 thiscall+1 RET 4, SoundAccumChannel 0x005221c0 same, and the thiscall
// RET 0 sinks 0x004b0140 / 0x00429d20 / 0x0043c690 / 0x0050da80) get 5-byte
// recorder JMPs for the duration of every call and are restored right after.
// The draw slots g_DrawSprite [0x005b3a4c] (fastcall x,y,desc,surf,flag; the 1998
// blits CALL it exactly like the rebuilt CHudManager_BlitSprite* helpers call it)
// and g_pfnDrawText_5b3fb0 [0x005b3fb0] (fastcall fontIdx, colour byte, x, y, str,
// tag) are set to hb_blit / hb_text, which log every argument into st.buf(7).
// AddDirtyRect (0x0047dfb0 original / rebuilt) stays real over the pinned hud
// buffer: list pointers h+0x13d4/h+0x13d8 -> h+0x1800/h+0x1a00, counts 0, merge
// scratch self+0xdc4 inside the buffer (the layout documented by the 0x0047dfb0
// test above; buffer 0x2000). .data/.bss globals are pinned with raw RE_GLOBAL
// stores so the pointer globals hold buffer addresses (both sides identical).
//   * 0x00487c60: flags bit 0x80 -> edxOperand += 2 (00487d4c MOV EAX,[EBX+0x20],
//     00487dd1 TEST AL,0x80 -> the desc pointer recorded by hb_blit shifts by 28;
//     gate 00487f53-6e: hud[0x13e4]==0 && key==self[0xf8] && TEST AH,0x4 of
//     hud[0x13e8] -> arms 0x400 / 0x4000 / 0 discriminate the fixed mask).
//   * 0x004874e0: the five pointer stores 0048753a (byte [vm+0x1135]), 00487561
//     (byte [gs+0x17]), 00487836-3e (dwords [gallery+0x20]/[+0x24], ONE load),
//     00487841-4f (bytes [scr+2]/[scr+1], re-read), 004878a3-ae (dwords
//     [curMan+0x94]/[curMan+0x54], re-read) - the vm/scr/gallery/curMan/
//     gameModeState buffers are compared; an addr+off write would hit static
//     memory and show in the .data/.bss diff instead.
//   * 0x00486af0: the id ladder hits every table entry 15..20 (table 0x004873f4:
//     [15]=[16]=0x00486f19, [17]=0x00486fce, [18]=0x00487168, [19]=0x00486be6,
//     [20]=0x00487255); each body has a distinct recorder footprint (tail blit vs
//     tab-text blit+hb_text vs slot-state blit+hb_text vs radar/sort text), and
//     case 18's two arms pin g_abSlotStates_5b6ea8[sidx] == 0 / != 0: the == 0
//     arm reaches the SHARED CALL [0x005b3fb0] at 0048723d through the HOISTED
//     PUSH 0x5b3f98 at 004871d2, so hb_text logs clip + colour [0x0057695f].
// ===========================================================================
static uint32_t *s_hb_log;
static uint32_t s_hb_n;
static void st_hb_log(uint32_t v)
{
    if (s_hb_n < 0x280u) s_hb_log[s_hb_n] = v;
    s_hb_n++;
}
static void __attribute__((fastcall)) hb_blit(int x, int y, const void *desc,
                                              const void *surf, int flag)
{   // g_DrawSprite [0x005b3a4c] fastcall(x, y, desc, surf, flag)
    st_hb_log(0x424c0001u);
    st_hb_log((uint32_t)x); st_hb_log((uint32_t)y);
    st_hb_log((uint32_t)(uintptr_t)desc); st_hb_log((uint32_t)(uintptr_t)surf);
    st_hb_log((uint32_t)flag);
}
static void __attribute__((fastcall)) hb_text(int fontIdx, uint8_t color, int x, int y,
                                              const char *str, const void *tag)
{   // g_pfnDrawText_5b3fb0 [0x005b3fb0] fastcall(fontIdx, colour, x, y, str, clip)
    st_hb_log(0x54580001u);
    st_hb_log((uint32_t)fontIdx); st_hb_log((uint32_t)(uint8_t)color);
    st_hb_log((uint32_t)x); st_hb_log((uint32_t)y);
    st_hb_log((uint32_t)(uintptr_t)str); st_hb_log((uint32_t)(uintptr_t)tag);
}
static void __attribute__((thiscall)) hb_play(void *mgr, int32_t cue)
{ st_hb_log(0x504c0001u); st_hb_log((uint32_t)(uintptr_t)mgr); st_hb_log((uint32_t)cue); }
static void __attribute__((thiscall)) hb_accum(void *mgr, int32_t cue)
{ st_hb_log(0x41430001u); st_hb_log((uint32_t)(uintptr_t)mgr); st_hb_log((uint32_t)cue); }
static void __attribute__((thiscall)) hb_self(void *self)
{ st_hb_log(0x53450001u); st_hb_log((uint32_t)(uintptr_t)self); }
static void st_hb_write5(uintptr_t va, const uint8_t *b)
{
    DWORD old, tmp;
    VirtualProtect((void *)va, 5, PAGE_EXECUTE_READWRITE, &old);
    memcpy((void *)va, b, 5);
    VirtualProtect((void *)va, 5, old, &tmp);
    FlushInstructionCache(GetCurrentProcess(), (void *)va, 5);
}
static void st_hb_jmp(uintptr_t va, void *to)
{
    uint8_t j[5];
    int32_t rel = (int32_t)((uintptr_t)to - (va + 5));
    j[0] = 0xE9;
    memcpy(j + 1, &rel, 4);
    st_hb_write5(va, j);
}

// ---- 0x00487c60 CUiInfoPanelButtonNode_RenderNode (review 1126 #10) ----------
RE_SELFTEST(0x00487c60, "CUiInfoPanelButtonNode_RenderNode", 300)
{
    uint8_t *n = (uint8_t *)st.buf(0, 0x200);        // node (self)
    uint8_t *layA = (uint8_t *)st.buf(1, 0x1500);    // g_pUiLayoutData_5b1a5c records
    uint8_t *hud = (uint8_t *)st.buf(2, 0x2000);     // g_HudState_5b6dfc block
    uint8_t *L = (uint8_t *)st.buf(3, 0x200);        // g_pHudLayout_5b6e10 block
    uint8_t *misc = (uint8_t *)st.buf(4, 0x2000);    // str/sbase/fnode/cam/sel/comp/fort
    s_hb_log = (uint32_t *)st.buf(7, 0xA00);
    s_hb_n = 0;
    uint8_t *strbuf = misc, *sbase = misc + 0x100, *fnode = misc + 0x1500,
            *cam = misc + 0x1700, *selNode = misc + 0x1800, *comps = misc + 0x1900;

    uint32_t id = st.range(0, 9);                    // id > 9 would cast slotY to a
    *(int32_t *)(n + 0xfc) = (int32_t)id;            //   char* (00487f2c) - excluded
    uint32_t confirmArm = st.range(0, 3);            // 0 = confirm==0 (fix1 arm)
    uint32_t act = st.range(0, 1);
    uint32_t fbits;
    if (confirmArm == 0)
        fbits = st.rand() | 1u;                      // bit0 set: pass 00487d67
    else
        fbits = (uint32_t)((uintptr_t)strbuf + 1u);  // str2 = (char*)flags is read
    *(uint32_t *)(n + 0x20) = fbits;                 // m_uStateFlags
    *(uint32_t *)(n + 0x100) = confirmArm == 0 ? 0u : st.range(1, 2);
    *(uint32_t *)(n + 0xd8) = (uint32_t)(uintptr_t)(misc + 0x1D00); // surf (rec arg)

    RE_GLOBAL(uint32_t, 0x005b1a5c) = (uint32_t)(uintptr_t)layA;
    RE_GLOBAL(uint32_t, 0x005b6e10) = (uint32_t)(uintptr_t)L;
    for (uint32_t i = 0; i < 0x14; i++)              // L+0xe2..0xf0 words, small
        *(uint16_t *)(L + 0xe2 + i * 2) = (uint16_t)st.range(0, 300);
    L[0x14] = (uint8_t)st.range(0, 4);               // font idx (< 5 records)
    L[0x15] = (uint8_t)st.range(0, 4);
    *(uint32_t *)(L + 0x40) = st.range(0, 400);
    *(uint32_t *)(L + 0x44) = st.range(0, 400);

    uint8_t *other = (uint8_t *)st.buf(5, 0x40);
    RE_GLOBAL(uint32_t, 0x005b6ed8) = act ? (uint32_t)(uintptr_t)n
                                          : (uint32_t)(uintptr_t)other;
    RE_GLOBAL(uint32_t, 0x005b6ee0) = st.range(0, 2); // click param 0/1/other
    RE_GLOBAL(uint32_t, 0x005b6e90) = st.range(0, 2); // g_bInspectorTechSpecs
    RE_GLOBAL(uint32_t, 0x005b710c) = st.range(0, 1); // last spec page
    RE_GLOBAL(uint8_t, 0x0057695f) = (uint8_t)st.rand();
    RE_GLOBAL(uint8_t, 0x00576979) = (uint8_t)st.rand();

    // case 2 / 3 / 5..8 inputs (unguarded reads in the original - pin everything)
    *(uint32_t *)(selNode + 0x100) = (uint32_t)(uintptr_t)comps;
    comps[0x438] = (uint8_t)st.range(0, 1);
    *(uint32_t *)(comps + 0x1d0) = st.range(0, 1);
    RE_GLOBAL(uint32_t, 0x005b70a8) = (uint32_t)(uintptr_t)selNode;
    // 00487ef3-fe: ESI = SB = *(*(fnode+0xfc) + 0x1b34) - TWO derefs. Cell C at
    // sbase+0x1340 holds the SB pointer; the fnode cell holds C - 0x1b34.
    uint8_t *cCell = sbase + 0x1340;                    // clear of the string zone
    *(uint32_t *)cCell = (uint32_t)(uintptr_t)sbase;
    *(uint32_t *)(fnode + 0xfc) = (uint32_t)(uintptr_t)cCell - 0x1b34u;
    for (uint32_t i = 0; i < 10; i++) sbase[0x112c + i] = (int8_t)st.range(0, 8);
    RE_GLOBAL(uint32_t, 0x005b70ac) = (uint32_t)(uintptr_t)fnode;
    *(uint32_t *)(cam + 0x00) = (uint32_t)(uintptr_t)(misc + 0x1C00); // targetFortress
    *(uint32_t *)(misc + 0x1C00 + 0x2e0) = st.rand();
    RE_GLOBAL(uint32_t, 0x005bde80) = (uint32_t)(uintptr_t)cam;

    RE_GLOBAL(uint32_t, 0x005b6dfc) = (uint32_t)(uintptr_t)hud;
    *(uint16_t *)(hud + 0x13e4) = (uint16_t)(st.range(0, 1) ? 0 : 1); // bFullHudRedraw
    static const uint32_t k13e8[7] = { 0x0u, 0x400u, 0x4000u, 0x4400u,
                                       0x1000u, 0x80u, 0x100u };
    *(uint32_t *)(hud + 0x13e8) = k13e8[st.range(0, 6)];
    *(uint32_t *)(hud + 0x13f0) = st.range(1, 2);    // != 0 -> listId 0 (SETZ 00487f7e):
    // the confirm path blits TWICE; a second AddDirtyRect merge over a 1-entry list
    // walks the 1998 merge's UNINITIALISED best-slot (LAB_0047e88a at 0047e88a writes
    // through it - the fault the harness reports at 0047e8a4, original side only).
    // CHudManager_MergeDirtyRectLists 0x0047e410 has its own test (the st6 note above);
    // listId 0 keeps this test on its own ground.
    *(uint32_t *)(hud + 0x13d4) = (uint32_t)(uintptr_t)(hud + 0x1800);
    *(uint32_t *)(hud + 0x13d8) = (uint32_t)(uintptr_t)(hud + 0x1A00);
    *(int32_t *)(hud + 0x13dc) = 0;
    *(int32_t *)(hud + 0x13e0) = 0;

    // edxOperand exactly as the asm computes it on the confirm==0 path
    int32_t edx = (int32_t)(int8_t) * (const uint8_t *)(const void *)(0x00558290u + id);
    if (act) edx += 1;                               // 00487dcc-d0
    if (fbits & 0x80u) edx += 2;                     // 00487dd1-dd5 (the fixed test)
    uint32_t cflag = 0;
    if (id == 0) {
        uint32_t specs = RE_GLOBAL(uint32_t, 0x005b6e90);
        cflag = specs == 0 ? 0u : (RE_GLOBAL(uint32_t, 0x005b710c) != 0 ? 1u : 2u);
    }
    uint32_t col = (fbits & 0x20u) ? (uint32_t)RE_GLOBAL(uint8_t, 0x0057695f)
                                   : (uint32_t)RE_GLOBAL(uint8_t, 0x00576979);
    uint32_t key = ((((cflag << 8) + 0u) << 8) + (uint32_t)edx) << 8 | col; // 00487f30-47
    bool gateArm = (confirmArm == 0 && (id == 0 || id == 1 || id == 4));
    *(int32_t *)(n + 0xf8) = gateArm ? (int32_t)key : (int32_t)st.rand();

    g_DrawSprite = (DrawSpriteFn)&hb_blit;           // slot [0x005b3a4c]
    g_pfnDrawText_5b3fb0 = (DrawText2DFn)&hb_text;   // slot [0x005b3fb0]
    int32_t ret = st.call<int (__attribute__((thiscall)) *)(void *, int32_t, int32_t)>(
        n, (int32_t)st.rand(), (int32_t)st.rand());
    st.ret(ret);
    st.ret(s_hb_n);
}

// ---- 0x004874e0 CUiHudButtonNode_OnCtrlKeyCommand (review 1126 #3) -----------
RE_SELFTEST(0x004874e0, "CUiHudButtonNode_OnCtrlKeyCommand", 300)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x200);
    uint8_t *cmd = (uint8_t *)st.buf(1, 0x20);
    uint8_t *cam = (uint8_t *)st.buf(2, 0x100);
    uint8_t *fort = (uint8_t *)st.buf(3, 0x800);
    uint8_t *misc = (uint8_t *)st.buf(4, 0x1400);    // mgr/skin/scr/gallery/curMan/modal
    uint8_t *vm = (uint8_t *)st.buf(5, 0x1200);      // script VM (byte +0x1135)
    uint8_t *hudb = (uint8_t *)st.buf(6, 0x1500);    // hud state for Invalidate (0x11);
    // 0x1500 because the +0x13d4/+0x13dc dirty-list pins must stay inside the buffer
    s_hb_log = (uint32_t *)st.buf(7, 0xA00);
    s_hb_n = 0;
    uint8_t *mgr = misc, *skin = misc + 0x100, *scr = misc + 0x400,
            *gallery = misc + 0x800, *curMan = misc + 0xA00, *modal = misc + 0xC00;

    static const int32_t kId[9] = { 0, 1, 2, 0xe, 0xf, 0x10, 0x11, 0x12, 0x13 };
    uint32_t pick = st.range(0, 8);
    cmd[0] = 0x11;
    *(int32_t *)(self + 0xfc) = kId[pick];
    RE_GLOBAL(uint32_t, 0x005b78c8) = (uint32_t)(uintptr_t)mgr;   // g_SoundMgr
    RE_GLOBAL(uint32_t, 0x005bde80) = (uint32_t)(uintptr_t)cam;   // camera ctrl
    // targetFortress NULL only when id cannot reach the UNGUARDED +0x2a4 stores
    bool fortNull = (pick >= 3 && pick != 3);
    *(uint32_t *)(cam + 0x00) = fortNull ? 0u : (uint32_t)(uintptr_t)fort;
    *(uint32_t *)(cam + 0x2c) = st.rand();          // field2c
    *(uint32_t *)(cam + 0x30) = st.range(0, 1);     // buildSubMode30
    *(uint32_t *)(cam + 0x34) = st.range(0, 1);     // field34
    *(int32_t *)(cam + 0x38) = (int32_t)st.range(0, 5) - 1;   // mode38
    *(uint32_t *)(cam + 0x3c) = st.rand();          // field3c (int32 view)
    *(uint32_t *)(cam + 0x40) = st.rand();
    *(uint32_t *)(cam + 0x44) = st.rand();
    *(uint32_t *)(cam + 0x48) = st.rand();
    *(uint32_t *)(cam + 0xec) = st.rand();          // fieldec
    *(uint32_t *)(cam + 0xe4) = st.range(0, 1);     // fielde4
    RE_GLOBAL(uint8_t, 0x005b7888) = (uint8_t)st.range(0, 1);    // skip terrain
    RE_GLOBAL(uint8_t, 0x005b8868) = (uint8_t)st.range(0, 1);    // multiplayer
    RE_GLOBAL(uint32_t, 0x005b78d0) = (uint32_t)(uintptr_t)scr;  // game-mode state
    RE_GLOBAL(uint32_t, 0x005bdeac) = (uint32_t)(uintptr_t)vm;   // script VM
    RE_GLOBAL(uint32_t, 0x005b78dc) = (uint32_t)(uintptr_t)gallery;
    RE_GLOBAL(uint32_t, 0x005bbe64) = (uint32_t)(uintptr_t)scr;  // screen view
    RE_GLOBAL(uint32_t, 0x00574be0) = (uint32_t)(uintptr_t)curMan;
    RE_GLOBAL(uint32_t, 0x005bda78) = (uint32_t)(uintptr_t)skin;
    RE_GLOBAL(uint32_t, 0x00573bbc) =
        st.range(0, 1) ? (uint32_t)(uintptr_t)modal : 0u;        // g_pModal573bbc
    RE_GLOBAL(uint32_t, 0x005bc1f8) = (uint32_t)(uintptr_t)fort; // world terrain
    RE_GLOBAL(uint32_t, 0x005b6dfc) = (uint32_t)(uintptr_t)hudb; // hud state (0x11)
    *(uint32_t *)(hudb + 0x13d4) = (uint32_t)(uintptr_t)(hudb + 0x100); // (never used:
    *(int32_t *)(hudb + 0x13dc) = 0;                            //  0x11 only invalidates)
    RE_GLOBAL(int32_t, 0x005b6f50) = (int32_t)st.range(0, 2);   // curHudTab
    RE_GLOBAL(int32_t, 0x005b6f58) = (int32_t)st.range(0, 7) - 1; // scriptIndex
    RE_GLOBAL(int32_t, 0x005b6f60) = (int32_t)st.rand();        // prevHudTab
    RE_GLOBAL(uint32_t, 0x005b7158) = st.range(0, 1);           // mapViewActive
    RE_GLOBAL(uint32_t, 0x005b7194) = st.rand();                // g_dwMapView
    RE_GLOBAL(uint32_t, 0x005b9cd0) = st.rand();                // range rings
    RE_GLOBAL(uint32_t, 0x005b6e88) = st.range(0, 4);           // radar filter mode
    RE_GLOBAL(uint32_t, 0x005b70e4) = st.range(0, 2);           // build-tree sort
    for (int i = 0; i < 16; i++)
        g_abSlotStates_5b6ea8[i] = (int8_t)st.rand();           // waypoint state

    static const uintptr_t kVas[6] = { 0x005220f0, 0x005221c0, 0x004b0140,
                                       0x00429d20, 0x0043c690, 0x0050da80 };
    void *kFns[6] = { (void *)&hb_play, (void *)&hb_accum, (void *)&hb_self,
                      (void *)&hb_self, (void *)&hb_self, (void *)&hb_self };
    uint8_t saved[6][5];
    for (int i = 0; i < 6; i++) {
        memcpy(saved[i], (const void *)kVas[i], 5);
        st_hb_jmp(kVas[i], kFns[i]);
    }
    st.call<void (__attribute__((thiscall)) *)(void *, int32_t, const uint8_t *)>(
        self, 0, cmd);
    for (int i = 0; i < 6; i++)
        st_hb_write5(kVas[i], saved[i]);
    st.ret(s_hb_n);
}

// ---- 0x00486af0 CUiHudButtonNode_RenderNode (review 1126 #2) -----------------
RE_SELFTEST(0x00486af0, "CUiHudButtonNode_RenderNode", 300)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x200);
    uint8_t *layA = (uint8_t *)st.buf(1, 0x1500);    // layout A records (28 B each)
    uint8_t *hud = (uint8_t *)st.buf(2, 0x2000);     // CHudManager block
    uint8_t *L = (uint8_t *)st.buf(3, 0x200);        // g_pHudLayout_5b6e10 block
    uint8_t *misc = (uint8_t *)st.buf(4, 0x1000);    // strbuf/other/cam/fort
    s_hb_log = (uint32_t *)st.buf(7, 0xA00);
    s_hb_n = 0;
    uint8_t *strbuf = misc, *other = misc + 0x100, *cam = misc + 0x400,
            *fort = misc + 0x500;

    static const int32_t kId[15] = { 0, 1, 2, 9, 10, 11, 12, 13, 14,
                                     15, 16, 17, 18, 19, 20 };
    uint32_t pick = st.range(0, 14);                 // ids 3..8 (IsKeyDown arms) and
    *(int32_t *)(self + 0xfc) = kId[pick];           //   id > 20 are not driven
    *(uint32_t *)(self + 0x20) = st.rand();          // m_uStateFlags
    *(uint32_t *)(self + 0xd8) = (uint32_t)(uintptr_t)strbuf;   // clip/surf arg value
    *(int32_t *)(self + 0xf8) = (int32_t)st.rand();  // m_nFieldF8 (key cache)
    st.fill(layA, 0x1500);                           // desc words (never deref'd)

    RE_GLOBAL(uint32_t, 0x005b1a5c) = (uint32_t)(uintptr_t)layA;
    RE_GLOBAL(uint32_t, 0x005b6e10) = (uint32_t)(uintptr_t)L;
    *(uint32_t *)(L + 0x40) = st.range(0, 400);
    *(uint32_t *)(L + 0x44) = st.range(0, 400);
    *(uint16_t *)(L + 0xf2) = (uint16_t)st.range(0, 200);
    *(uint32_t *)(L + 0xa0) = st.range(0, 400);
    *(uint32_t *)(L + 0xa4) = st.range(0, 400);
    *(uint32_t *)(L + 0xa8) = (uint32_t)(uintptr_t)strbuf;      // tab-1/2 strings
    *(uint32_t *)(L + 0xac) = (uint32_t)(uintptr_t)strbuf;      // tab-0 string
    *(uint32_t *)(L + 0xb0) = (uint32_t)(uintptr_t)strbuf;      // tab-2 string
    L[0x0c] = (uint8_t)st.range(0, 4);
    L[0x14] = (uint8_t)st.range(0, 4);
    L[0x15] = (uint8_t)st.range(0, 4);

    uint32_t act = st.range(0, 1);
    RE_GLOBAL(uint32_t, 0x005b6ed8) = act ? (uint32_t)(uintptr_t)self
                                          : (uint32_t)(uintptr_t)other;
    RE_GLOBAL(uint8_t, 0x005b7888) = (uint8_t)st.range(0, 1);   // skip terrain
    RE_GLOBAL(uint8_t, 0x005b8868) = (uint8_t)st.range(0, 1);   // multiplayer
    RE_GLOBAL(int32_t, 0x005b6f50) = (int32_t)st.range(0, 2);   // curHudTab
    RE_GLOBAL(int32_t, 0x005b6f58) = (int32_t)st.range(0, 3);   // scriptIndex >= 0
    for (int i = 0; i < 8; i++)
        g_abSlotStates_5b6ea8[i] = (int8_t)(st.range(0, 1) ? 1 : 0); // state arms
    RE_GLOBAL(uint32_t, 0x005b6e88) = st.range(0, 4);           // radar filter
    RE_GLOBAL(uint32_t, 0x005b70e4) = st.range(0, 2);           // build-tree sort
    RE_GLOBAL(uint32_t, 0x005bde80) = (uint32_t)(uintptr_t)cam;
    *(uint32_t *)(cam + 0x00) = (uint32_t)(uintptr_t)fort;
    *(int32_t *)(cam + 0x38) = (int32_t)st.range(0, 1);         // mode38 (id 20 arm)
    *(uint32_t *)(cam + 0x44) = st.range(0, 0x40);              // field44
    *(uint32_t *)(cam + 0x48) = st.rand();                      // inputHoldFlags48
    RE_GLOBAL(uint32_t, 0x005b6dfc) = (uint32_t)(uintptr_t)hud;
    *(uint16_t *)(hud + 0x13e4) = (uint16_t)(st.range(0, 1) ? 0 : 1); // bFullHudRedraw
    *(uint32_t *)(hud + 0x13d4) = (uint32_t)(uintptr_t)(hud + 0x1800); // dirty list 1
    *(uint32_t *)(hud + 0x13d8) = (uint32_t)(uintptr_t)(hud + 0x1A00); // dirty list 2
    *(int32_t *)(hud + 0x13dc) = 0;
    *(int32_t *)(hud + 0x13e0) = 0;
    RE_GLOBAL(uint32_t, 0x00574afc) = st.range(0, 1);           // g_ClipEnabled

    g_DrawSprite = (DrawSpriteFn)&hb_blit;
    g_pfnDrawText_5b3fb0 = (DrawText2DFn)&hb_text;
    // EAX is compared too: every exit of the original is XOR EAX,EAX, and the caller
    // CUiTreeNode_RenderChildrenRecursive (0x0047fa20, PUSH EAX at 0047fa36) passes it
    // on as the next sibling's y (the 143-R1 mission-start crash: a void rebuild).
    int32_t r = st.call<int32_t (__attribute__((thiscall)) *)(void *, int32_t, int32_t)>(
        self, (int32_t)st.rand(), (int32_t)st.rand());
    st.ret(r);
    st.ret(s_hb_n);
}
