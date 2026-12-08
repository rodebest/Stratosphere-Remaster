// Stratosphere rebuild - self-tests for src/game/world_editor.cpp (Milestone I72, M105).
// 0x00457930 WorldEditor_GetNextObjectInLayers      0x00457980 WorldEditor_DoesLayerMatchFilter
// 0x00457a80 WorldEditor_MoveOrCopySelectedToLayer  0x00457c80 WorldEditor_CloneSelectedObjectsWithOffset
// 0x00457fb0 WorldEditor_PurgePendingDeleteObjects  0x004580a0 WorldEditor_RenderActiveToolReadout (gates)
// 0x00458560 CEditorTextInputModal_Render (draw mocks) 0x00458680 CEditorTextInputModal_UpdateInput
// 0x00458900 CEditorTextInputModal_ExecuteConfirmedCommand (commands 0/3/4/default)
// 0x00458b40 CEditorTextInputModal_Open               0x00458c50 CFixedPtrArray79_Add
// The layer commands run the ORIGINAL callees 0x0044f3b0/0x0044f5a0/0x0044fc70 on both sides
// (no hooks in self-test mode), so the object lists are built the way those callees walk them
// (prev +0x04, active/free head slots +0x08/+0x0c), +0x150 is kept in {1,3,5} (0x0044f5a0
// returns early at 0x0044f5ca..0x0044f5df), +0x1ac/+0x128/+0x13c stay NULL and the template
// table pointer 0x00576948 points at a test buffer (0x0044f3b0 reads meta +0x04..+0x1c).
// RE_SELFTEST_SKIP(0x00458c70): writes a .lyr file through the VFS (file manager 0x005eaec0).
// RE_SELFTEST_SKIP(0x00459150): reads a .lyr file through the VFS and destroys/creates live objects.
// RE_SELFTEST_SKIP(0x00459a30): drives 0x00459b90 three times (VFS reads).
// RE_SELFTEST_SKIP(0x00459b90): reads a .lyr file through the VFS (file manager 0x005eaec0).
// 0x004599d0 CEditorModelDescriptor_GetOrLoadModelPtr: already-loaded/table-NULL arms PLUS the
//   M145-8 load-leg arm (table entry 0 + a name whose _splitpath piece _stricmp-matches a table
//   entry -> the original 0x004cc540 clean path, no file I/O). The slot->loader == 0 leg ends in
//   Stratosphere_FatalErrorBox 0x00425cb0 (modal box, Q116) and stays unarmed.
// 0x004580a0 format paths: RE_SELFTEST_SKIP(0x004580a0): the tools 0/1/2..11 sprintf+DrawText
//   bodies cannot run headlessly - the 1998 _output 0x0052b2b0 (reached identically by the
//   original CALL 0x00528320 sites and by crt_sprintf's live bridge) spins in the %f path in
//   the self-test child, which runs the suite at DLL attach BEFORE strat.exe's own CRT start-up
//   (_cinit) has set the character/locale tables. Re-tested M145-7 (Q51 rule): the full format
//   arm hung the child twice (killed at 1800 s; and at 150 s with st.ignore(0x0056f920,0x400)
//   for the Q52 SmartHeap window) while all sprintf-free gates pass. Q117 asks the owner.

#include "../core/selftest.h"
#include "../game/world_editor.h"
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include "../data/globals.h"
// Typedef names the globals.h slot macros g_pfnDrawHLine/g_pfnDrawVLine expand to
// (same types as world.cpp:2679-2682; separate TU, no clash; D11 s161).
typedef void(__attribute__((fastcall)) *DrawHLineFn)(int32_t x, int32_t width, int32_t y,
                                                     uint8_t color, const void *clip);
typedef void(__attribute__((fastcall)) *DrawVLineFn)(int32_t x, int32_t y, int32_t height,
                                                     uint8_t color, const void *clip);

#define ST_LAYER(l) (g_EditorLayers[l])

// Mock log shared by the draw mocks (pointer set per side in the test body).
static uint32_t *st_we_log;
static uint32_t st_we_logn;
static void st_we_put(uint32_t v)
{
    if (st_we_logn < 1024)
        st_we_log[st_we_logn] = v;
    st_we_logn++;
}
static void __attribute__((fastcall)) st_we_text(int32_t font, uint8_t color, int32_t x, int32_t y,
                                                 const char *text, void *clip)
{
    st_we_put(0x7e570000u);
    st_we_put((uint32_t)font); st_we_put(color); st_we_put((uint32_t)x); st_we_put((uint32_t)y);
    st_we_put((uint32_t)(uintptr_t)clip);
    for (int i = 0; i < 0x50 && text && text[i]; ++i)
        st_we_put((uint8_t)text[i]);
}
static void __attribute__((fastcall)) st_we_line(int32_t a, int32_t b, int32_t c, int32_t d, int32_t e)
{
    st_we_put(0x11e00000u);
    st_we_put((uint32_t)a); st_we_put((uint32_t)b); st_we_put((uint32_t)c); st_we_put((uint32_t)d & 0xff);
    st_we_put((uint32_t)e);
}
static void st_we_mocks(re_st_ctx &st)
{
    st_we_log = (uint32_t *)st.buf(7, 1025 * 4);
    st_we_logn = 0;
    g_pfnDrawText_5b3fb0 = (DrawText2DFn)&st_we_text;   // text renderer slot
    g_pfnDrawHLine = (DrawHLineFn)&st_we_line;   // h-line (Draw2D_FillRect/Outline)
    g_pfnDrawVLine = (DrawVLineFn)&st_we_line;   // v-line (Draw2D_OutlineRect)
}

// Layers with random lists from `objs` (n objects); links laid out as 0x0044f3b0/0x0044fc70
// expect. Returns the number of objects used.
static int st_we_layers(re_st_ctx &st, CEditorPlacedObject *objs, int n, int maxPerList, bool withFree)
{
    int used = 0;
    for (int l = 0; l < 6; ++l) {
        CEditorLayer *L = &ST_LAYER(l);
        L->visible = st.range(0, 3) ? 1 : 0;
        L->editable = st.range(0, 3) ? 1 : 0;
        for (int which = 0; which < (withFree ? 2 : 1); ++which) {
            CEditorPlacedObject **slot = which ? &L->freeHead : &L->head;
            *slot = NULL;
            int cnt = (int)st.range(0, (uint32_t)maxPerList);
            void *prev = (void *)slot;
            CEditorPlacedObject *last = NULL;
            for (int k = 0; k < cnt && used < n; ++k) {
                CEditorPlacedObject *o = &objs[used++];
                o->next = NULL;
                o->prev004 = prev;
                o->activeHead008 = &L->head;
                o->freeHead00c = &L->freeHead;
                if (last) last->next = o; else *slot = o;
                last = o;
                prev = o;
            }
        }
    }
    return used;
}

static void st_we_objects(re_st_ctx &st, CEditorPlacedObject *objs, int n)
{
    st.fill(objs, n * sizeof(CEditorPlacedObject));
    static const int32_t safeLayer[3] = { 1, 3, 5 };
    for (int i = 0; i < n; ++i) {
        CEditorPlacedObject *o = &objs[i];
        o->next = NULL;
        o->posWorldX14 = (float)(int32_t)st.range(0, 2000) - 1000.0f;
        o->posWorldY18 = (float)(int32_t)st.range(0, 200);
        o->posWorldZ1c = (float)(int32_t)st.range(0, 2000) - 1000.0f;
        o->rot20 = (float)(int32_t)st.range(0, 628) / 100.0f;
        o->yaw24 = (float)(int32_t)st.range(0, 628) / 100.0f;
        o->rot28 = (float)(int32_t)st.range(0, 628) / 100.0f;
        for (int k = 0; k < 3; ++k)
            o->scale2c[k] = (float)(int32_t)st.range(1, 40) / 10.0f;
        o->flags48 = st.rand() & 0x1fffu;
        o->value150 = safeLayer[st.range(0, 2)];
        o->record154 = 0;
        o->linkedObject = st.range(0, 2) ? NULL : &objs[st.range(0, (uint32_t)n - 1)];
        o->clone15c = NULL;
        o->pendingDelete14c = (int32_t)st.range(0, 2) == 0;
        o->subObj128 = NULL;
        o->heap13c = NULL;
        o->heap148 = NULL;
        o->collision1ac = NULL;
        o->szName17c[0x1f] = 0;
    }
    // template block read by 0x0044f3b0 (meta + 0x04 float, +0x08 byte, +0x0c..+0x1b)
    uint8_t *meta = (uint8_t *)st.buf(6, 0x100);
    st.fill(meta, 0x100);
    float f = (float)(int32_t)st.range(0, 100);
    memcpy(meta + 4, &f, 4);
    g_pUnitStringBlock_576948 = meta;
}

typedef int(__attribute__((fastcall)) *StMatchFn)(int, int);
RE_SELFTEST(0x00457980, "WorldEditor_DoesLayerMatchFilter", 400)
{
    for (int l = 0; l < 6; ++l) {
        ST_LAYER(l).head = st.range(0, 3) ? (CEditorPlacedObject *)(uintptr_t)(0x1000 + l) : NULL;
        ST_LAYER(l).visible = st.range(0, 2) ? (int32_t)st.range(0, 1) : (int32_t)st.rand();
        ST_LAYER(l).editable = st.range(0, 2) ? (int32_t)st.range(0, 1) : (int32_t)st.rand();
    }
    int layer = (int)st.range(0, 5);
    int filter = st.range(0, 7) ? (int)st.range(0, 12) : (int)st.rand();
    st.ret(st.call<StMatchFn>(layer, filter));
}

typedef CEditorPlacedObject *(__attribute__((fastcall)) *StNextFn)(int32_t, int32_t *, CEditorPlacedObject *);
RE_SELFTEST(0x00457930, "WorldEditor_GetNextObjectInLayers", 400)
{
    CEditorPlacedObject *objs = (CEditorPlacedObject *)st.buf(0, 24 * sizeof(CEditorPlacedObject));
    st_we_objects(st, objs, 24);
    int used = st_we_layers(st, objs, 24, 3, false);
    CEditorPlacedObject *cur = &objs[st.range(0, used ? (uint32_t)used - 1 : 0)];
    if (st.range(0, 1)) cur->next = NULL;          // force the layer advance often
    int32_t *layer = (int32_t *)st.buf(1, 4);
    *layer = (int32_t)st.range(0, 7) - 1;          // -1..6
    int32_t filter = (int32_t)st.range(0, 11);
    CEditorPlacedObject *r = st.call<StNextFn>(filter, layer, cur);
    st.ret(r);
}

typedef void(__attribute__((fastcall)) *StMoveFn)(int32_t, int32_t);
RE_SELFTEST(0x00457a80, "WorldEditor_MoveOrCopySelectedToLayer", 300)
{
    CEditorPlacedObject *objs = (CEditorPlacedObject *)st.buf(0, 40 * sizeof(CEditorPlacedObject));
    st_we_objects(st, objs, 40);
    st_we_layers(st, objs, 40, 3, true);
    int32_t target = (int32_t)st.range(0, 5);
    if (st.range(0, 3)) { ST_LAYER(target).visible = 1; ST_LAYER(target).editable = 1; }
    st.call<StMoveFn>(target, (int32_t)st.range(0, 1));
}

// M145-7 (review TRUE): with tools {0,1,12,13,0x80000000} the drag switch never ran -
// 00457d77 JZ (no drag) or 00457d81 JA (tool > 0xb) skipped it, and tools 0/1 mapped
// through the byte table 0x00457f98 (MOV DL,[EAX+0x457f98] 00457d85) + jump table
// 0x00457f84 (JMP [EDX*4+0x457f84] 00457d8b) onto caseD_0 (asm THIS session). Arm 3 now
// picks tools 2..11 with [0x0058ad58] != 0: caseD_2 CALL 0x00456100 (00457d9c), caseD_4
// CALL 0x00456280 (00457dad), caseD_7 CALL 0x004565b0 (00457dbe) - originals both sides,
// fixture pins per the trio's own tests (1353-58: EDX=1 commit + obj+0x150 == 1 would
// raise the trio's nav flag and run the real 0x0045ac50, so the drag arm remaps 1 -> 3;
// layers 3/5 keep the clone arm, whose freeHead is read at 00457d0b from layer +0x10).
// The drag!=0 pass-4 leg 00457e63-0x00457e6a (re-read per object, JNZ skips the offset/
// Euler/0x0044f5a0 block) arms with it.
typedef void(__cdecl *StVoidFn)(void);
RE_SELFTEST(0x00457c80, "WorldEditor_CloneSelectedObjectsWithOffset", 300)
{
    CEditorPlacedObject *objs = (CEditorPlacedObject *)st.buf(0, 40 * sizeof(CEditorPlacedObject));
    st_we_objects(st, objs, 40);
    st_we_layers(st, objs, 40, 3, true);
    bool dragArm = st.range(0, 2) == 0;             // ~1/2 of the cases take the switch
    if (dragArm) {
        g_nActiveEditorTool_589c98 = (int32_t)st.range(2, 11);
        g_bTransformDragActive_58ad58 = 1;
        for (int i = 0; i < 40; ++i) {
            if (objs[i].value150 == 1)
                objs[i].value150 = 3;              // trio commit leg: never raise the nav flag
            objs[i].m_matTranslationX = (float)((int32_t)st.range(0, 200) - 100);
            objs[i].m_matTranslationY = (float)((int32_t)st.range(0, 200) - 100);
            objs[i].m_matTranslationZ = (float)((int32_t)st.range(0, 200) - 100);
        }
    } else {
        static const uint32_t tools[5] = { 0, 1, 12, 13, 0x80000000u };   // gates as before
        g_nActiveEditorTool_589c98 = tools[st.range(0, 4)];
        g_bTransformDragActive_58ad58 = (int32_t)st.range(0, 1);
    }
    // The trio reads these unconditionally when the gates open (st_we_snapval is defined
    // below this test, so use fixed moderate snap values instead of its 5-arm ladder).
    g_vTransformDragDelta_58a0a0[0] = (float)((int32_t)st.range(0, 100) - 50) * 0.1f;
    g_vTransformDragDelta_58a0a0[1] = (float)((int32_t)st.range(0, 100) - 50) * 0.1f;
    g_vTransformDragDelta_58a0a0[2] = (float)((int32_t)st.range(0, 100) - 50) * 0.1f;
    g_bGridSnapEnabled_58a08c = (int32_t)st.range(0, 1);
    g_fGridSnapX_58af68 = (float)st.range(2, 8);   // never 0: the snap divides by it
    g_fGridSnapZ_58af6c = (float)st.range(2, 8);
    g_bAngleSnapEnabled_58be3c = (int32_t)st.range(0, 1);
    g_fAngleSnapRadians_58a064 = (float)st.range(2, 8) * 0.25f;
    g_bTransformInPlace_58be18 = (int32_t)st.range(0, 1);
    g_WE_Centroid_58a058[0] = (float)((int32_t)st.range(0, 200) - 100);
    g_fSelectionCentroidY_58a05c = (float)((int32_t)st.range(0, 200) - 100);
    g_fSelectionCentroidZ_58a060 = (float)((int32_t)st.range(0, 200) - 100);
    g_fMapOffsetX_58beb8 = (float)(int32_t)st.range(0, 100) - 50.0f;
    g_fMapOffsetZ_58bebc = (float)(int32_t)st.range(0, 100) - 50.0f;
    st.call<StVoidFn>();
}

// M145-7 (review TRUE): the old loop rewrote value150 for EVERY pendingDelete object, so
// the navDirty leg (00457fe8 CMP dword ptr [EDI+0x150],EBX(=1) / 00457ff0 MOV EBP,EBX,
// asm THIS session) and both trailing CALL 0x0045ac50 tails (0045806b, 00458079) never
// ran. Arm 1 (~1/25 of the cases, the 0x0045ac50 heap-diet rule: 3 fresh blocks + one
// leaked SmartHeap arena per side per nav run, st_world.cpp:7711-7733) uses a
// deterministic layer layout: layer 0 = objs[0] (pendingDelete14c=1, value150=1, so the
// walk at 00457fde visits and destroys it) and layer 1 = objs[1..3] - the nav builder's
// phase A counts the layer-1 head at [0x0058adc4] and needs only next +0x00, x +0x14,
// z +0x1c (st_we_objects pins those finite). filter-1 = visible && editable &&
// non-NULL head (world_editor.cpp:1131), so all layers are pinned 1.
RE_SELFTEST(0x00457fb0, "WorldEditor_PurgePendingDeleteObjects", 300)
{
    CEditorPlacedObject *objs = (CEditorPlacedObject *)st.buf(0, 40 * sizeof(CEditorPlacedObject));
    st_we_objects(st, objs, 40);
    bool armNav = st.range(0, 24) == 3;
    if (armNav) {
        for (int l = 0; l < 6; ++l) {
            ST_LAYER(l).head = NULL;
            ST_LAYER(l).freeHead = NULL;
            ST_LAYER(l).visible = 1;
            ST_LAYER(l).editable = 1;
        }
        objs[0].next = NULL;
        objs[0].prev004 = &ST_LAYER(0).head;
        objs[0].activeHead008 = &ST_LAYER(0).head;
        objs[0].freeHead00c = &ST_LAYER(0).freeHead;
        ST_LAYER(0).head = &objs[0];
        for (int k = 1; k <= 3; ++k) {
            objs[k].next = (k < 3) ? &objs[k + 1] : NULL;
            objs[k].prev004 = (k == 1) ? (void **)&ST_LAYER(1).head : (void *)&objs[k - 1];
            objs[k].activeHead008 = &ST_LAYER(1).head;
            objs[k].freeHead00c = &ST_LAYER(1).freeHead;
            objs[k].pendingDelete14c = 0;
            objs[k].value150 = 1;
        }
        ST_LAYER(1).head = &objs[1];
        objs[0].pendingDelete14c = 1;
        objs[0].value150 = 1;
    } else {
        st_we_layers(st, objs, 40, 3, true);
        for (int i = 0; i < 40; ++i)               // no-nav cases keep the old remap
            if (objs[i].pendingDelete14c && objs[i].value150 == 1)
                objs[i].value150 = st.range(0, 1) ? 3 : 5;
    }
    // The nav path (0x0045ac50, original code both sides): obstacle array NULL so the
    // blocker loop is empty, and the three nav result globals start NULL (0045ac88..acbb
    // frees them via 0x00523220 first). Distance/FST phase input pinned finite.
    g_pObstacleList_5b7540 = NULL;
    g_NavWaypointObjs_58a028 = NULL;
    g_NavNextHop_58a018 = NULL;
    g_NavDistMatrix_58a0cc = NULL;
    g_DefaultWeatherCamY_589a84 = (float)((int32_t)st.range(0, 800) - 400) / 8.0f;
    st.ignore(0x0056f920, 0x400);                  // SmartHeap engine (Q52)
    st.ignore(0x0058a018, 4);                      // the three fresh heap pointers, slotwise
    st.ignore(0x0058a028, 4);
    st.ignore(0x0058a0cc, 4);
    st.call<StVoidFn>();
    if (armNav) {                                  // content copy like st_world.cpp:7740-51
        uint8_t *log = (uint8_t *)st.buf(1, 4096);
        memset(log, 0, 4096);
        int32_t got = g_NavCount_58be1c;
        if (got >= 1 && got <= 12 && g_NavNextHop_58a018 && g_NavDistMatrix_58a0cc
            && g_NavWaypointObjs_58a028) {
            for (int32_t k = 0; k < got * got; k++)
                log[k] = g_NavNextHop_58a018[k];
            for (int32_t k = 0; k < got * got; k++)
                *(float *)(log + 256 + k * 4) = g_NavDistMatrix_58a0cc[k];
            for (int32_t k = 0; k < got; k++)
                *(uint32_t *)(log + 1280 + k * 4) =
                    (uint32_t)(uintptr_t)g_NavWaypointObjs_58a028[k];
        }
    }
}

// 0x004580a0 (M145-7): review TRUE - caseD_0 and the case 1/2..11 sprintf+DrawText paths
// (asm THIS session: sprintf sites 00458151/0x004581a5/0x00458222/0x0045836f/0x004583ab/
// 0x004584ff; mode tables [EAX*4+0x0054a010] vs [58bc7c*4+0x0054a020] at 004580c8-0x004580db;
// normal-mode [58af50*4+0x0054a030] 00458107; deg chains 004581ce-0x00458215 FLD / FMUL
// [0x0053c104] / FDIV [0x0053c070] / FSTP qword; tail DrawText 0x00458507) were BUILT and
// RUN twice: the child HANGS on the first %f through the 1998 _output 0x0052b2b0 (the
// original CALL 0x00528320 side and the crt_sprintf live bridge are the same code) -
// killed at 1800 s, and again at 150 s with st.ignore(0x0056f920,0x400) for the Q52 heap
// window. The suite runs at DLL attach, BEFORE strat.exe's own CRT start-up fills the
// tables the 'f' conversion uses (evidence in the RE_SELFTEST_SKIP(0x004580a0) header
// note; Q117 asks the owner about a harness fix). Only the sprintf-free gate ladder stays
// armed: tool > 0xb (JA 004580b1), tools 2..11 with [0x0058ad58] == 0 (the per-case JZ at
// 00458381..0x004584e5), tool 1 with [0x00589e38] == 0 (00458244), and a huge tool.
RE_SELFTEST(0x004580a0, "WorldEditor_RenderActiveToolReadout (gates)", 200)
{
    st_we_mocks(st);
    uint32_t pick = st.range(0, 3);
    if (pick == 0) {
        g_nActiveEditorTool_589c98 = 12 + st.range(0, 5);
    } else if (pick == 1) {
        g_nActiveEditorTool_589c98 = 2 + st.range(0, 9);
        g_bTransformDragActive_58ad58 = 0;
    } else if (pick == 2) {
        g_nActiveEditorTool_589c98 = 1;
        g_bSingleObjectInspected_589e38 = 0;
    } else {
        g_nActiveEditorTool_589c98 = 0x80000000u | st.rand();
    }
    st.call<StVoidFn>();
    st.ret(st_we_logn);
}

static void st_we_fonts(re_st_ctx &st)
{
    for (int ch = 0; ch < 128; ++ch)               // font 4 width column (0x5b41c8 + font*0x608 + ch*12)
        RE_GLOBAL(int32_t, 0x005b41c8 + 4 * 0x608 + ch * 12) = (int32_t)st.range(0, 9);
}
static void st_we_text_fill(re_st_ctx &st, char *t, int maxlen)
{
    int len = (int)st.range(0, (uint32_t)maxlen);
    for (int i = 0; i < len; ++i)
        t[i] = (char)st.range(0x20, 0x7e);
    t[len] = 0;
}

typedef void(__attribute__((thiscall)) *StModalFn)(CEditorTextInputModal *);
RE_SELFTEST(0x00458560, "CEditorTextInputModal_Render", 300)
{
    st_we_mocks(st);
    st_we_fonts(st);
    CEditorTextInputModal *m = (CEditorTextInputModal *)st.buf(0, sizeof(CEditorTextInputModal));
    char *title = (char *)st.buf(1, 0x40);
    st.fill(m, sizeof *m);
    st_we_text_fill(st, m->text, 0x40);
    st_we_text_fill(st, title, 0x30);
    m->title = title;
    m->x = (int32_t)st.range(0, 600);
    m->y = (int32_t)st.range(0, 400);
    m->width = (int32_t)st.range(0, 300) - 10;
    m->height = (int32_t)st.range(0, 40) - 5;
    m->caret = (int32_t)st.range(0, (uint32_t)strlen(m->text));
    g_uAlertColorLo_576958 = (uint8_t)st.rand();
    g_uColor4_576959 = (uint8_t)st.rand();
    g_uColor5_57695f = (uint8_t)st.rand();
    st.call<StModalFn>(m);
    st.ret(st_we_logn);
}

// Commands that need no file I/O: 0, 3, 4 and out-of-range ones.
// 140z-V5b (session 544): the strtol group 5..9 (asm 00458a8f..00458b11: sscanf 0x00528d70
// into the .bss editor floats 0x0058beb8/bebc/a064/af68/af6c; case 7 adds the pi/180
// FMUL/FSTP) WAS tried - it reaches all six case blocks but the child then DIED (exit 255)
// at the sscanf leg: the original runs the 1998 CRT 0x00528d70 wrapper while the rebuilt
// side goes through crt_compat's crt_sscanf shim, and the two do not pair in this
// harness. Reverted; 0x00458900 stays E2 (22/30 blocks, emulator equal). Cases 1/2 are the
// .lyr writer 0x00458c70 / reader 0x00459150 (real file I/O).
static int32_t st_we_command(re_st_ctx &st)
{
    static const int32_t cmds[6] = { 0, 3, 4, 10, 11, -1 };
    return cmds[st.range(0, 5)];
}

RE_SELFTEST(0x00458900, "CEditorTextInputModal_ExecuteConfirmedCommand", 300)
{
    CEditorPlacedObject *objs = (CEditorPlacedObject *)st.buf(0, 24 * sizeof(CEditorPlacedObject));
    st_we_objects(st, objs, 24);
    st_we_layers(st, objs, 24, 3, false);
    CEditorTextInputModal *m = (CEditorTextInputModal *)st.buf(1, sizeof(CEditorTextInputModal));
    st.fill(m, sizeof *m);
    st_we_text_fill(st, m->text, 0x1e);            // fits the layer name (0x24) and world dir
    m->command = st_we_command(st);
    g_nActiveLayer_58a02c = (int32_t)st.range(0, 5);
    g_bModalDialogActive_589ce8 = 1;
    st.call<StModalFn>(m);
}

RE_SELFTEST(0x00458680, "CEditorTextInputModal_UpdateInput", 400)
{
    st_we_fonts(st);
    CEditorPlacedObject *objs = (CEditorPlacedObject *)st.buf(0, 24 * sizeof(CEditorPlacedObject));
    st_we_objects(st, objs, 24);
    st_we_layers(st, objs, 24, 3, false);
    CEditorTextInputModal *m = (CEditorTextInputModal *)st.buf(1, sizeof(CEditorTextInputModal));
    st.fill(m, sizeof *m);
    st_we_text_fill(st, m->text, 0x1e);
    m->maxLen = (int32_t)st.range(0, 0x22);
    m->caret = (int32_t)st.range(0, (uint32_t)strlen(m->text));
    m->x = (int32_t)st.range(0, 300);
    m->y = (int32_t)st.range(0, 300);
    m->width = (int32_t)st.range(0, 200);
    m->command = st_we_command(st);
    // typed-key queue
    static const int32_t special[8] = { 0x108, 0x123, 0x124, 0x125, 0x126, 0x127, 0x12e, 0x80 };
    int32_t n = (int32_t)st.range(0, 10);
    g_nBufferedKeysCount_589cec = n;
    for (int i = 0; i < n; ++i)
        (g_anBufferedKeys_589cf0)[i] = st.range(0, 1) ? special[st.range(0, 7)]
                                                               : (int32_t)st.range(0x10, 0x90);
    // key state: remap table identity for the four keys tested, raw "down" bits random
    static const uint8_t keys[4] = { 0x0d, 0x1b, 0x02, 0x01 };
    for (int i = 0; i < 4; ++i) {
        RE_GLOBAL(uint8_t, 0x005eeeb0 + keys[i]) = keys[i];
        RE_GLOBAL(uint8_t, 0x005ee1a0 + keys[i]) = (uint8_t)(st.range(0, 2) == 0);
    }
    // Cursor_SetActiveCursor(1) returns at once when cursor 1 is current and 0x005b1230 == 0
    g_nCursorActive_5b1a84 = 1;
    g_bManagerSpriteSet_5b1230 = 0;
    g_CursorX_5b7874 = m->x + (int32_t)st.range(0, 220) - 10;
    g_CursorY_5b7878 = m->y + (int32_t)st.range(0, 40) - 5;
    st.call<StModalFn>(m);
}

typedef void(__attribute__((thiscall)) *StOpenFn)(CEditorTextInputModal *, const char *, const char *,
                                                 int32_t, int32_t, int32_t, int32_t);
RE_SELFTEST(0x00458b40, "CEditorTextInputModal_Open", 300)
{
    CEditorPlacedObject *objs = (CEditorPlacedObject *)st.buf(0, 24 * sizeof(CEditorPlacedObject));
    st_we_objects(st, objs, 24);
    st_we_layers(st, objs, 24, 3, false);
    CEditorTextInputModal *m = (CEditorTextInputModal *)st.buf(1, sizeof(CEditorTextInputModal));
    st.fill(m, sizeof *m);
    char *text = (char *)st.buf(2, 0x50);
    st_we_text_fill(st, text, 0x4f);
    g_bIsRubberBandSelecting_589c60 = (int32_t)st.rand();
    g_bSingleObjectInspected_589e38 = (int32_t)st.rand();
    *(int32_t *)&g_pLastClickedObject_58a078 = (int32_t)st.rand();
    g_nBufferedKeysCount_589cec = (int32_t)st.rand();
    st.call<StOpenFn>(m, text, (const char *)(uintptr_t)st.rand(), (int32_t)st.rand(), (int32_t)st.rand(),
                      (int32_t)st.range(0, 80) - 5, (int32_t)st.rand());
}

typedef void(__attribute__((thiscall)) *StAddFn)(CFixedPtrArray79 *, void *, int32_t);
RE_SELFTEST(0x00458c50, "CFixedPtrArray79_Add", 300)
{
    CFixedPtrArray79 *a = (CFixedPtrArray79 *)st.buf(0, sizeof(CFixedPtrArray79) + 0x40);
    st.fill(a, sizeof(CFixedPtrArray79));
    a->count = (int32_t)st.range(0, 0x50);
    st.call<StAddFn>(a, (void *)(uintptr_t)st.rand(), (int32_t)st.rand());
}

typedef int32_t *(__attribute__((thiscall)) *StSlotFn)(CWorldModelSlot *);
// M145-8 (review row, TRUE part): the lazy-load leg 004599e4-00459a01 (a table
// entry == 0 -> CALL 0x004cc540 with ECX = slot->loader, EDX = index, stack
// {table, arg0..arg3}) never ran: every entry was st.rand()|1. Ghidra decompile
// of LoadUnit_LoadOrCompileUnitModel THIS session: with a NON-empty name and one
// of the first (param_2 = arg0) entries whose first dword is a char* whose
// _splitpath fname/ext piece _stricmp-matches the name's piece, the loader takes
// the clean path: table[index] = table[jMatch]; RET - NO file I/O, no error box.
// (The slot->loader == 0 arm goes to Stratosphere_FatalErrorBox 0x00425cb0, a
// modal box that hangs the self-test child - Q116, stays unarmed.) The loader is
// the ORIGINAL 0x004cc540 on both sides (self-test installs no hooks; the
// rebuilt 0x004599d0 body calls it through RE_FUNC, the original via CALL).
RE_SELFTEST(0x004599d0, "CEditorModelDescriptor_GetOrLoadModelPtr", 300)
{
    CWorldModelSlot *slot = (CWorldModelSlot *)st.buf(0, sizeof(CWorldModelSlot));
    int32_t *table = (int32_t *)st.buf(1, 16 * 4);
    uint8_t *aux = (uint8_t *)st.buf(2, 0x40);
    st.fill(slot, sizeof *slot);
    for (int i = 0; i < 16; ++i)
        table[i] = (int32_t)(st.rand() | 1u);          // entry already loaded
    slot->index = (int32_t)st.range(0, 15);
    slot->table = st.range(0, 1) ? table : NULL;
    if (st.range(0, 2) == 0) {                        // 1/3 of the cases: load arm
        char *name = (char *)aux;                     // "mdl"
        name[0] = 'm'; name[1] = 'd'; name[2] = 'l'; name[3] = 0;
        char *e0 = (char *)(aux + 0x10), *e1 = (char *)(aux + 0x18);
        e0[0] = 'm'; e0[1] = 'd'; e0[2] = 'l'; e0[3] = 0;   // matches a "fname" piece
        e1[0] = 0;                                          // matches an "ext" piece
        *(uint32_t *)(aux + 0x04) = (uint32_t)(uintptr_t)e0; // table[j]'s first dword
        *(uint32_t *)(aux + 0x08) = (uint32_t)(uintptr_t)e1;
        table[0] = (int32_t)(uintptr_t)(aux + 0x04);
        table[1] = (int32_t)(uintptr_t)(aux + 0x08);
        slot->index = 15;
        table[15] = 0;                                // the load-leg trigger
        slot->table = table;
        slot->loader = name;                          // != 0: loader, not the fatal box
        slot->arg0 = 2;                               // param_2: loop bound 004cc5de
        slot->arg1 = slot->arg2 = slot->arg3 = 0;
    }
    st.ret(st.call<StSlotFn>(slot));
}

// ---------------------------------------------------------------------------
// T15 chunk 1 (session 152): M103 editor-object functions.
// ---------------------------------------------------------------------------

typedef void(__attribute__((thiscall)) *InitTpl_t)(CEditorPlacedObject *,
                                                   const CEditorPlacedObject *);
// 0x0044f3b0 RET 4 (asm THIS session 152): unlink dst from its list (+0/+0x4) and
// re-link at the head of the list whose slot address is in dst+0x8 (0044f3d0-d9
// derefs [dst+0x8] WITHOUT a guard, so dst must sit in a real list); copies from
// src: 0x14/0x20/0x2c (3 dwords each), 0x44/0x48/0x150/0xe0/0x154/0x160/0x158,
// 0x17c +0x1b0 loops = 32 BYTES + 8 DWORDS (0044f4b6-4d9; EBP wraps to the byte
// count, CMP 0x20/counter 8). Zeroes +0x10, +0x90, +0x14c, +0x15c, +0x1ac,
// +0x178. Template ptr +0x1d0 = [0x00576948] + 80 * pModelTable[record154].metaIdx
// (0044f3ef-414; derefs +0x4 float -> +0x16c/+0x170, +0x8 byte sign-extend ->
// +0x174, +0xc..+0x18 dwords -> +0x19c, 5 dwords via 0044f565 loop). +0x168 =
// table dword from 0x0058bec8/0x00549f78 selected by [0x00574b48] (no deref).
// Tail CALL 0x004d3870 Euler_NonUniformScaleZXY (rebuilt + self-tested in
// st_explore_render.cpp) writes the mat50 matrix. Helpers st_we_objects/
// st_we_layers already build exactly these lists and the meta buffer at
// 0x00576948; objs[0] is force-pinned into the layer-0 active list so the
// +0x8 deref is always valid.
RE_SELFTEST(0x0044f3b0, "CEditorPlacedObject_InitFromTemplate", 300)
{
    CEditorPlacedObject *objs =
        (CEditorPlacedObject *)st.buf(0, 24 * sizeof(CEditorPlacedObject));
    st_we_objects(st, objs, 24);
    st_we_layers(st, objs, 24, 6, true);
    CEditorLayer *L = &ST_LAYER(0);
    CEditorPlacedObject *dst = &objs[0], *src = &objs[1];
    dst->activeHead008 = &L->head;                     // 0044f3d3 derefs [dst+8]
    dst->prev004 = &L->head;
    dst->next = L->head;
    if (L->head) L->head->prev004 = dst;
    L->head = dst;
    st.call<InitTpl_t>(dst, src);
}

typedef void(__attribute__((thiscall)) *UpdMat_t)(CEditorPlacedObject *);
// 0x0044f850 RET 0 (asm THIS session 152): tail CALL 0x004d3870
// Euler_NonUniformScaleZXY(self+0x14 pos, self+0x20 rot, self+0x2c scale,
// self+0x50 out matrix) - the callee is rebuilt + self-tested in
// st_explore_render.cpp. st_we_objects normalises the input floats.
RE_SELFTEST(0x0044f850, "CEditorPlacedObject_UpdateTransformMatrix", 300)
{
    CEditorPlacedObject *o = (CEditorPlacedObject *)st.buf(0, sizeof(CEditorPlacedObject));
    st_we_objects(st, o, 1);
    st.call<UpdMat_t>(o);
}

typedef CEditorPlacedObject *(__attribute__((thiscall)) *FindLink_t)(CEditorPlacedObject *);
// 0x0044fd70 RET 0, result in EAX (asm THIS session 152): for layers 0..5 call
// filter 0x00457980(EDX=2) (rebuilt + self-tested; layer size 0x50: 0044fdd5
// LEA ESI*5 SHL 4 + 0x58ad74); on the first passing layer take its head, walk
// +0 next links comparing [obj+0x158] with self (0044fd90-9c); at list end
// continue with the next layers' heads (0044fda4-dcc); return the match or 0.
// st_we_layers/st_we_objects give the exact list shape; one random object is
// forced to link to the target so the hit path also runs.
RE_SELFTEST(0x0044fd70, "CEditorPlacedObject_FindObjectLinkingToThis", 300)
{
    CEditorPlacedObject *objs =
        (CEditorPlacedObject *)st.buf(0, 24 * sizeof(CEditorPlacedObject));
    st_we_objects(st, objs, 24);
    st_we_layers(st, objs, 24, 6, true);
    uint32_t k = st.range(0, 23);
    objs[k].linkedObject = &objs[0];          // forced candidate link (0044fd90 CMP +0x158)
    st.ret(st.call<FindLink_t>(&objs[0]));
}

typedef void(__cdecl *EnterEd_t)(void);
// 0x0044fdf0 RET 0 (asm THIS session 152): __cdecl, no args, no dereference:
// copies [0x00589a84]->[0x0058a074], [0x00574a94]->[0x0058beb4] and
// [0x00574a90]->[0x0058af54]; stores 1 to 0x0058a0d4, 0x005b7194, 0x005b7214,
// 0x0058bf10; zeroes byte 0x00558e88 and dwords 0x0058a0b0, 0x00589c94,
// 0x0058a014, 0x0058a078, 0x00589b38, 0x0058a09c, 0x0058ad6c, 0x005b7158,
// 0x005b7198; camera start floats 0x41f00000, 0x41f00000, 0x469c4000
// (300.0f, 300.0f, 20000.0f) to 0x005bde40/3c/38. Every write is .data, which
// the runner compares whole; the startup contents differ only per run seed.
// M145-6 (review row 158): the old body made 10 BARE calls, so the three copies and
// the 20 constant stores were compared only against untouched startup values (many
// are 0 in .data at startup, which makes a swapped copy, an omitted zero-clear or an
// oversized store invisible). Now: randomize the 3 source globals, pre-dirty every
// destination, and pre-dirty the bytes around the ONE-BYTE store at 0x00558e88
// (0044fe1b MOV [0x00558e88],AL): a 4-byte zero store there would also clear
// 0x00558e89 (high byte of the group-selection mask, globals.h:1484) and
// 0x00558e8c (g_dword_558e8c, globals.h:1489) - the sentinels below make that show.
RE_SELFTEST(0x0044fdf0, "WorldEditor_EnterEditorMode", 60)
{
    const uint32_t kSent = 0x5A5A5A5Au;
    uint32_t s1 = st.rand(), s2 = st.rand(), s3 = st.rand();
    *(uint32_t *)(uintptr_t)0x00589a84u = s1;   // read at 0044fdf0 -> 0x0058a074 (0044fdfb)
    *(uint32_t *)(uintptr_t)0x00574a94u = s2;   // read at 0044fe01 -> 0x0058beb4 (0044fe07)
    *(uint32_t *)(uintptr_t)0x00574a90u = s3;   // read at 0044fe0d -> 0x0058af54 (0044fe61)
    const uint32_t kDirts[] = {
        0x0058a074u, 0x0058beb4u, 0x0058a0d4u, 0x0058a0b0u, 0x00589c94u, 0x0058a014u,
        0x0058a078u, 0x00589b38u, 0x0058a09cu, 0x0058ad6cu, 0x005bde40u, 0x005bde3cu,
        0x005bde38u, 0x0058af54u, 0x005b7194u, 0x005b7158u, 0x005b7198u, 0x005b7214u,
        0x0058bf10u,
    };
    for (uint32_t d : kDirts)
        *(uint32_t *)(uintptr_t)d = st.rand() ? st.rand() : kSent;   // never the imm values
    *(uint32_t *)(uintptr_t)0x005bde40u = kSent;      // must land on 0x41f00000
    *(uint32_t *)(uintptr_t)0x005bde3cu = kSent;      // must land on 0x41f00000
    *(uint32_t *)(uintptr_t)0x005bde38u = kSent;      // must land on 0x469c4000
    *(uint8_t  *)(uintptr_t)0x00558e85u = 0xBB;       // neighbours of the 1-byte store
    *(uint8_t  *)(uintptr_t)0x00558e86u = 0xCC;
    *(uint8_t  *)(uintptr_t)0x00558e87u = 0xDD;
    *(uint8_t  *)(uintptr_t)0x00558e88u = 0xEE;       // the store clears this byte only
    *(uint8_t  *)(uintptr_t)0x00558e89u = 0xFF;
    *(uint8_t  *)(uintptr_t)0x00558e8au = 0x11;
    *(uint8_t  *)(uintptr_t)0x00558e8bu = 0x22;
    st.call<EnterEd_t>();
}

typedef void(__attribute__((thiscall)) *ResetCam_t)(CEditorCamera *);
// 0x00450f50 RET 0 (asm THIS session 152): thiscall only: dword imm
// 0x45c67000 (6350.0f) -> +0x0c and +0x88; FLD [0x0053c070] FMUL [0x0053c07c]
// (both .rdata, unpatched on both sides) stored to +0x10 and +0x8c from the
// same x87 register; zeroes +0x08, +0x90, +0x94.
RE_SELFTEST(0x00450f50, "CEditorCamera_ResetToDefaultPose", 200)
{
    CEditorCamera *cam = (CEditorCamera *)st.buf(0, sizeof(CEditorCamera));
    st.fill(cam, sizeof(CEditorCamera));
    st.call<ResetCam_t>(cam);
}

typedef void(__attribute__((thiscall)) *ListBoxOpen_t)(
        CEditorListBoxModal *, const char **, int, const char *, int, int, int, int, int);
// 0x00457540 RET 0x20 (asm THIS session 152): stores the 8 stack args into
// self +0x04..+0x2c (arg6 -> +0x10 = arg6*8+4 and +0x18; arg7 -> +0x14 =
// 10*arg7+0x16 and the centering math 0045757a-004575b0 with the OLD +0x30
// value: +0x24 = arg2 - ((arg7 + (arg7<0)) >>1), replaced by (old30 - arg7)
// when arg2-that+arg7 >= old30; clamp negative to 0); +0x28 = 1. Counts the
// NULL-terminated ppItems (004575c2-d4: string contents are NEVER read, only
// the pointer entries vs 0) into +0x30. Writes globals 0x00589cec, 0x00589ce8
// (=1), 0x00589c60, 0x00589e38, 0x0058a078. Then filters layers 0..5 through
// 0x00457980 (EDX=2, rebuilt + self-tested) and ANDs every object's +0x48
// with 0xfffd along both list walks (00457619-25/655).
RE_SELFTEST(0x00457540, "CEditorListBoxModal_Open", 200)
{
    CEditorListBoxModal *m = (CEditorListBoxModal *)st.buf(0, sizeof(CEditorListBoxModal));
    st.fill(m, sizeof(CEditorListBoxModal));
    CEditorPlacedObject *objs =
        (CEditorPlacedObject *)st.buf(1, 16 * sizeof(CEditorPlacedObject));
    st_we_objects(st, objs, 16);
    st_we_layers(st, objs, 16, 4, true);
    uint32_t *items = (uint32_t *)st.buf(2, 9 * 4);
    int k = (int)st.range(0, 8);
    for (int i = 0; i < 9; ++i)
        items[i] = (i < k) ? (uint32_t)(uintptr_t)((char *)objs + i * 4) : 0u;
    st.call<ListBoxOpen_t>(m, (const char **)items, (int)st.range(0, 12),
                           (const char *)objs, (int)st.rand(), (int)st.rand(),
                           (int)st.range(0, 100), (int)st.range(0, 50), (int)st.rand());
}

// T15 chunk 2 (session 153): the three layer-walk candidates.
typedef CEditorPlacedObject *(__attribute__((fastcall)) *StFirstFn)(int32_t filter, int32_t *layer);
// 0x004578f0 asm (session 153): PUSH ESI/EDI; ESI=EDX (&layerIo), EDI=ECX (filter);
// MOV dword [ESI],0 (004578f6). Loop 004578fc: CALL 0x00457980 (ECX=[ESI]=layer,
// EDX=EDI=filter); TEST EAX / JNZ 0045791a: EAX = *(0x58ad74 + layer*0x50) = the
// layer's head (+0x00). Else ++[ESI]; CMP 6 / JL loops; fallthrough XOR EAX (NULL)
// at 00457915. RET 0 at both exits (POP EDI, POP ESI).
RE_SELFTEST(0x004578f0, "WorldEditor_GetFirstObjectInLayers", 400)
{
    CEditorPlacedObject *objs = (CEditorPlacedObject *)st.buf(0, 24 * sizeof(CEditorPlacedObject));
    st_we_objects(st, objs, 24);
    st_we_layers(st, objs, 24, 3, false);
    int32_t *layer = (int32_t *)st.buf(1, 4);
    *layer = (int32_t)st.range(0, 7) - 1;      // overwritten with 0 at 004578f6
    int32_t filter = (int32_t)st.range(0, 11); // same range as the 0x00457930 test
    st.ret(st.call<StFirstFn>(filter, layer));
    // *layer ends 0..6 (last tried) and is compared via buffer 1.
}

typedef void(__attribute__((fastcall)) *StMaskFn)(uint32_t andMask, int32_t filter);
// 0x00457670 asm (session 153): PUSH EBX/ESI/EDI; EDI=EDX=filter, EBX=ECX=andMask,
// ESI=0. Scan layers 0..5 with CALL 0x00457980 (ECX=layer, EDX=filter); first match
// EAX = ST_LAYER(ESI).head (004576d1: [ESI*0x50+0x58ad74]); none -> EAX=0 and RET.
// 00457690: every node of that head list: [node+0x48] &= EBX; EAX=[node+0x00] while
// non-NULL. Then ESI++ and the layer scan resumes (004576a4): next matching layer's
// head, else XOR EAX (004576c7) -> RET. Only head lists (never freeHead). RET 0.
RE_SELFTEST(0x00457670, "WorldEditor_MaskFlagsOnAllObjects", 300)
{
    CEditorPlacedObject *objs = (CEditorPlacedObject *)st.buf(0, 24 * sizeof(CEditorPlacedObject));
    st_we_objects(st, objs, 24);
    st_we_layers(st, objs, 24, 3, true);
    uint32_t mask = st.rand();                    // AND mask (caller passes 0xfffd etc.)
    int32_t filter = (int32_t)st.range(0, 11);
    st.call<StMaskFn>(mask, filter);              // effect seen in objs +0x48 (buffer 0)
}

typedef void(__attribute__((fastcall)) *StBoxFn)(int32_t commit);
// 0x004576e0 asm (session 153): SUB ESP,0x14 + PUSH EBX/EBP/ESI/EDI, RET 0.
// EBX = commit ? 1 : 2 (NEG/SBB/ADD 2, 004576f6-004576fb); the ECX argument is
// saved for the 00457846 gate. Box X = min/max([0x0058a0c0],[0x005b7874]), box Y =
// min/max([0x0058a0c4],[0x005b7878]) (004576e3..00457738). If [0x005fe234] !=
// [0x005fe230] (0045773a) all four edges become (edge - [0x005b6d50]/[0x005b6d54])
// IDIV [0x00544e98]/[0x00544e9c] (00457759..0045778b). Walk the layers matching
// filter 1 (CALL 0x00457980 with EDX=1); every head-list node: [obj+0x48] &= 0xfffd
// (004577bb), skip unless [obj+0x4c] (onScreen4c), box-test drawPos38[0] against
// the X pair and drawPos38[1] against the Y pair (004577cb..004577e4), inside ->
// [obj+0x48] |= EBX and ++count([E-0x8]), EDI = obj. count==1 && commit != 0
// (00457831-00457848): copy from EDI: +0x154->[0x0058a024], +0x44 (team44)->
// [0x0058a0b8], +0x150->[0x0058a02c], +0x14..+0x1c->[0x0058a080/84/88], +0x20..
// +0x28->[0x0058a048/4c/50], +0x2c..+0x34->[0x0058a038/3c/40], [0x0058a044]=EDI+0x17c,
// [0x00589e38]=1.
// M145-7 (review row half-stale): the cited st.range(-4000,4000) wraps are gone since
// M143t, but the walk was still blind: drawPos38[2] (+0x38/+0x3c) and onScreen4c (+0x4c)
// are int32 (component.h:1987/2009); with st_we_objects' random fill bytes the box test
// 004577cb-004577e4 (CMP [EAX+0x38]/[EAX+0x3c] against the four int32 edges, asm THIS
// session) was "inside" essentially never, so the inside-store 004577e6-0x004577f5
// (OR EBX, count++, EDI = obj) and the count==1 && commit!=0 inspector copy
// 00457831-0x00457848 (+0x154->[58a024], +0x44->[58a0b8], +0x150->[58a02c], +0x14..1c->
// [58a080/84/88], +0x20..28->[58a048/4c/50], +0x2c..34->[58a038/3c/40], [58a044]=obj+0x17c,
// [589e38]=1) never ran. Arms: 0 / exactly 1 / all objects inside the final box.
RE_SELFTEST(0x004576e0, "WorldEditor_SelectObjectsInScreenBox", 300)
{
    CEditorPlacedObject *objs = (CEditorPlacedObject *)st.buf(0, 24 * sizeof(CEditorPlacedObject));
    st_we_objects(st, objs, 24);
    int used = st_we_layers(st, objs, 24, 3, false);
    // Box corners: small values so the four IDIVs (0045775c..0045778b) cannot
    // overflow, and the divisors 0x00544e98/0x00544e9c are never 0 (both must
    // fault the same way, but a #DE every case makes the test WEAK).
    g_WE_DragX0_58a0c0 = ((int32_t)st.range(0, 8000) - 4000);
    g_CursorX_5b7874 = ((int32_t)st.range(0, 8000) - 4000);
    g_WE_DragY0_58a0c4 = ((int32_t)st.range(0, 8000) - 4000);
    g_CursorY_5b7878 = ((int32_t)st.range(0, 8000) - 4000);
    *(int32_t *)&g_pBackBuffer_5fe230 = (int32_t)st.range(0, 2);
    *(int32_t *)&g_BackBufferSurface_5fe234 =
        st.range(0, 1) ? *(int32_t *)&g_pBackBuffer_5fe230 : (int32_t)st.range(3, 5);
    g_ClipLeft_5b6d50 = ((int32_t)st.range(0, 200) - 100);
    g_ClipTop_5b6d54 = ((int32_t)st.range(0, 200) - 100);
    g_544e98 = (int32_t)st.range(1, 64);
    g_544e9c = (int32_t)st.range(1, 64);
    // The final box, as the asm computes it: min/max pairs 004576fe-0x00457738, then the
    // four IDIV rescalings when [0x005fe234] != [0x005fe230] (0045773a; C's / truncates
    // toward zero exactly like IDIV).
    int32_t xa = g_WE_DragX0_58a0c0, xb = g_CursorX_5b7874;
    int32_t bx0 = xa < xb ? xa : xb, bx1 = xa < xb ? xb : xa;
    int32_t ya = g_WE_DragY0_58a0c4, yb = g_CursorY_5b7878;
    int32_t by0 = ya < yb ? ya : yb, by1 = ya < yb ? yb : ya;
    if (*(int32_t *)&g_BackBufferSurface_5fe234 != *(int32_t *)&g_pBackBuffer_5fe230) {
        bx0 = (bx0 - g_ClipLeft_5b6d50) / g_544e98;
        bx1 = (bx1 - g_ClipLeft_5b6d50) / g_544e98;
        by0 = (by0 - g_ClipTop_5b6d54) / g_544e9c;
        by1 = (by1 - g_ClipTop_5b6d54) / g_544e9c;
    }
    if (bx1 < bx0) bx1 = bx0;                        // divisors/clip may reorder not: keep >=
    if (by1 < by0) by1 = by0;
    uint32_t insideMode = st.range(0, 2);            // 0 none, 1 exactly objs[0], 2 all inside
    for (int i = 0; i < 24; ++i) {
        objs[i].onScreen4c = (int32_t)st.range(0, 1);   // keeps 004577c6 JZ (skip) armed
        if (insideMode == 2 || (insideMode == 1 && i == 0)) {
            objs[i].onScreen4c = 1;
            objs[i].drawPos38[0] = bx0 + (int32_t)st.range(0, (uint32_t)(bx1 - bx0));
            objs[i].drawPos38[1] = by0 + (int32_t)st.range(0, (uint32_t)(by1 - by0));
        } else {
            objs[i].drawPos38[0] = bx1 + 1 + (int32_t)st.range(0, 1000);
            objs[i].drawPos38[1] = by1 + 1 + (int32_t)st.range(0, 1000);
        }
    }
    if (insideMode == 1) {
        // exactly one visited inside -> count==1; filter-1 means visible && editable with a
        // non-NULL head (0x00457980 case 1, world_editor.cpp:1131), so pin the layers and
        // make sure objs[0] actually heads a list (used==0 is possible).
        for (int l = 0; l < 6; ++l) { ST_LAYER(l).visible = 1; ST_LAYER(l).editable = 1; }
        if (used == 0) {
            objs[0].next = NULL;
            objs[0].prev004 = &ST_LAYER(0).head;
            objs[0].activeHead008 = &ST_LAYER(0).head;
            objs[0].freeHead00c = &ST_LAYER(0).freeHead;
            ST_LAYER(0).head = &objs[0];
        }
        st.call<StBoxFn>(1 + (int32_t)st.range(0, 1));   // commit != 0 -> inspector copy
    } else {
        st.call<StBoxFn>((int32_t)st.range(0, 2));       // commit 0/1/2; mask 1 vs 2 both hit
    }
}

// ---------------------------------------------------------------------------
// M136n chunk 1 (session 443): 0x0044fc70, 0x004501b0, 0x00450800 tested;
// 0x00450360, 0x00450f90, 0x00454590, 0x00454800, 0x00454c50 skipped.
// ---------------------------------------------------------------------------

// 0x0044fc70: __thiscall(ECX=this), RET 0. Walks the head lists of every layer
// whose filter-2 matches (CALL 0x00457980 with EDX=2 at 0044fc81/0044fcf9); for
// EVERY visited node: clears +0x158 when it equals this (0044fc9e-0044fca6),
// calls CModelInstance_FreeCachedModelSpaceVertices(thiscall fog base 0x005be600,
// &obj+0x50; CALL 0x004d51d0 at 0044fcb5), vtable[0](1) dtor of +0x1ac/+0x128
// (0044fcc8/0044fcde, kept NULL by st_we_objects), then advances +0x00. Finally
// unlinks this (prev slot +0x04, next +0x00: 0044fd1e-0044fd32) and pushes it on
// the free list addressed by +0x0c (0044fd35-0044fd4a); returns the old +0x00.
typedef CEditorPlacedObject *(__attribute__((thiscall)) *StDestroyFn)(CEditorPlacedObject *);
RE_SELFTEST(0x0044fc70, "CEditorPlacedObject_DestroyAndReturnToFreeList", 300)
{
    CEditorPlacedObject *objs = (CEditorPlacedObject *)st.buf(0, 24 * sizeof(CEditorPlacedObject));
    st_we_objects(st, objs, 24);
    int used = st_we_layers(st, objs, 24, 3, true);   // withFree: +0x0c = &L->freeHead
    CEditorPlacedObject *cur;
    if (used != 0) {
        cur = &objs[(int)st.range(0, (uint32_t)used - 1)];
    } else {
        // no list node: exercise only the unlink/push tail; +0x0c is dereferenced
        // unconditionally at 0044fd35, prev/next must not hold st.fill garbage.
        cur = &objs[0];
        cur->prev004 = NULL;
        cur->next = NULL;
        cur->freeHead00c = &ST_LAYER(0).freeHead;
    }
    st.ret(st.call<StDestroyFn>(cur));
}

// 0x004501b0: __cdecl(void), RET 0. Destroys every object of the filter-2 layer
// head lists through 0x0044fc70 (CALL at 004501da, loop on its return value), then
// per layer frees the object pool stored at (layer base - 4) = 0x0058ad70 + i*0x50
// (count dword [pool-1], ModelProto_Dtor 0x00450320 at 00450241, zero each object's
// +0x00..+0x0c, Mem_Free at 00450257), then the three gizmo globals
// 0x0058bf04/08/0c (Modelmgr_Destroy 0x004ce270 at 0045027a/0x0045029a/0x004502ba +
// crt_free 0x00523220), then crt_free's 0x0058a028/0x0058a018/0x0058a0cc
// UNCONDITIONALLY (004502d4/004502e8/004502fc) and clears them. crt_free(NULL)
// is a no-op (Ghidra 0x00523220: if != 0 FUN_00524550), so the fixture keeps every
// pool/heap slot NULL and the test covers the walk/unlink/clear structure without
// SmartHeap ever seeing a fixture pointer.
// M145-6 (review row 159, TRUE): the old fixture forced every pool/modelmgr/nav slot
// NULL, so the pool loop 00450220-0045025f and the three Modelmgr legs 00450278-0x004502c5
// never ran. The heap arms below use the 1998 SmartHeap (crt_malloc thunk 0x005230f0, same
// recipe as st_fortress.cpp:2983) because the function FREES everything it finds:
//  * pool slot [0x0058ad70+i*0x50] = blk+4 with blk[0] = count (read at 00450220), count
//    objects of 0x1d4 B (00450226-00450230 computes blk+4+count*0x1d4); ModelProto dtor
//    0x00450320 (asm THIS session) only touches obj+0x50+0xd8/+0xec/+0xf4 -> zeroed objects
//    make it inert (no vtable CALL, free(NULL)); then obj+0x00..+0x0c are zeroed and the
//    block itself is freed at 00450257 (PUSH blk, CALL 0x00523220).
//  * modelmgr A gets the full Modelmgr dtor 0x004ce270 body: [obj] != 0 and obj+0x90 = a
//    descriptor D{rows,count,stride} (asm THIS session: 004ce282-004ce295 read [D+4] as the
//    loop bound, 004ce349-004ce2c5 picks base+stride*(count-1), the row's +0x30 vtable and
//    +0x24 sub-object are NULL so the CALL/free legs inside the loop are skipped, and the
//    tail frees D[0] then D at 004ce32b-004ce340). B/C get a plain zeroed object (the
//    [obj] == 0 early-out at 004ce279).
//  * the three nav pointers are freed UNCONDITIONALLY (004502d4/004502e8/004502fc), so they
//    are either NULL or real heap blocks.
#define ST_WE_MALLOC ((void *(*)(uint32_t))(uintptr_t)0x005230f0)
typedef void (__cdecl *StShutdownFn)(void);
RE_SELFTEST(0x004501b0, "WorldEditor_ShutdownAndFreePools", 250)
{
    // The heap arms malloc/free fixture blocks through the 1998 SmartHeap; its engine
    // window 0x0056f920..0x0056fd1f holds bookkeeping (chain/counter at 0x0056f974) that
    // differs between the two runs (pack FAIL case 236: f8.. vs 5c03.., 2 bytes). Same
    // treatment as st_explore.cpp/st_explore_render.cpp: ignore the window, compare all
    // game globals and the fixture bytes themselves.
    st.ignore(0x0056f920u, 0x400);
    CEditorPlacedObject *objs = (CEditorPlacedObject *)st.buf(0, 40 * sizeof(CEditorPlacedObject));
    st_we_objects(st, objs, 40);
    st_we_layers(st, objs, 40, 3, true);
    for (int i = 0; i < 6; ++i)
        RE_GLOBAL(uint32_t, 0x0058ad70 + i * 0x50) = 0;   // pool slot (layer -4) NULL
    g_ModelmgrA_58bf04 = NULL;
    g_ModelmgrB_58bf08 = NULL;
    g_ModelmgrC_58bf0c = NULL;
    g_NavWaypointObjs_58a028 = NULL;
    g_NavNextHop_58a018 = NULL;
    g_NavDistMatrix_58a0cc = NULL;
    if (st.range(0, 2)) {                                    // 1 case in 3 keeps all NULL
        for (int i = 0; i < 6; ++i) {                        // pool loop 0045021a-0x45026c
            if (st.range(0, 3)) continue;
            uint32_t n = (uint32_t)st.range(1, 3);
            uint32_t *blk = (uint32_t *)ST_WE_MALLOC(4u + n * 0x1d4u);
            if (!blk) continue;                              // NULL both sides if OOM
            blk[0] = n;                                      // count at blk+0 (= pool-4)
            memset(blk + 1, 0, (size_t)n * 0x1d4u);
            RE_GLOBAL(uint32_t, 0x0058ad70 + i * 0x50) = (uint32_t)(uintptr_t)(blk + 1);
        }
        uint8_t *a = st.range(0, 1) ? (uint8_t *)ST_WE_MALLOC(0xa0) : NULL;   // 00450274 leg
        if (a) {
            memset(a, 0, 0xa0);
            uint32_t n = (uint32_t)st.range(1, 2);
            uint8_t *d = (uint8_t *)ST_WE_MALLOC(0x10);       // descriptor D
            uint8_t *rows = (uint8_t *)ST_WE_MALLOC(n * 0x40u);
            if (d && rows) {
                memset(rows, 0, (size_t)n * 0x40u);           // +0x24/+0x30 clear -> legs skip
                *(uint32_t *)(d + 0x00) = (uint32_t)(uintptr_t)rows;
                *(uint32_t *)(d + 0x04) = n;                  // loop bound 004ce28c
                *(uint32_t *)(d + 0x08) = 0x40;               // stride 004ce2bf
                *(uint32_t *)(a + 0x00) = 1;                  // 004ce279 not taken
                *(uint32_t *)(a + 0x90) = (uint32_t)(uintptr_t)d;
            } else {                                         // keep the callee inert
                *(uint32_t *)(a + 0x90) = 0;
            }
            g_ModelmgrA_58bf04 = (void *)a;
        }
        uint8_t *bc[2] = { (uint8_t *)g_ModelmgrB_58bf08, (uint8_t *)g_ModelmgrC_58bf0c };
        for (int k = 0; k < 2; ++k) {                        // 00450294 / 004502b6 legs
            if (!st.range(0, 2)) continue;
            uint8_t *o = (uint8_t *)ST_WE_MALLOC(0xa0);
            if (!o) continue;
            memset(o, 0, 0xa0);                              // [obj] == 0 -> 004ce279 early-out
            bc[k] = o;
        }
        g_ModelmgrB_58bf08 = bc[0];
        g_ModelmgrC_58bf0c = bc[1];
        uint32_t nwp = (uint32_t)st.range(1, 4);             // nav frees 004502d4/2e8/2fc
        void *nav0 = st.range(0, 3) ? ST_WE_MALLOC(nwp * 4u) : NULL;
        void *nav1 = st.range(0, 3) ? ST_WE_MALLOC(nwp * nwp) : NULL;
        void *nav2 = st.range(0, 3) ? ST_WE_MALLOC(nwp * nwp * 4u) : NULL;
        g_NavWaypointObjs_58a028 = (CEditorPlacedObject **)nav0;
        g_NavNextHop_58a018 = (uint8_t *)nav1;
        g_NavDistMatrix_58a0cc = (float *)nav2;
    }
    st.call<StShutdownFn>();
}

// Key-state driver for the CInputMapper callees (Ghidra 0x004e48e0/0x004e4780,
// session 443): with the game-list flag 0x005eeffc == 0, IsKeyDown(vk,1) returns
// raw bit 0x005b75e8[vk]; WasKeyPressed(vk,1) maps vk through 0x005eeeb0[vk]
// (identity here), wants 0x005ee5c0[k] == 0 (or 0x005ee4b8[k] != 0) AND
// 0x005ee1a0[k] != 0. So down- and edge-state are separate arrays, both .data.
static void st_we_keydown(re_st_ctx &st, uint32_t vk)
{
    RE_GLOBAL(uint8_t, 0x005b75e8 + vk) = (uint8_t)st.range(0, 1);
}
static void st_we_keypressed(re_st_ctx &st, uint32_t vk)
{
    RE_GLOBAL(uint8_t, 0x005eeeb0 + vk) = (uint8_t)vk;
    RE_GLOBAL(uint8_t, 0x005ee5c0 + vk) = 0;
    RE_GLOBAL(uint8_t, 0x005ee1a0 + vk) = (uint8_t)st.range(0, 1);
}

// 0x004d3d70/0x004d3ea0 (the camera's matrix callees) both end with the D3D device
// call (**(code **)(*0x005fd48c + 0x40))(dev, type, matrix) (Ghidra, session 443) -
// the device global is NULL at self-test time, so every case would fault. A fake
// device: pointer -> vtable array, slot +0x40 = index 16 = a stdcall no-op (RET 0xC).
static int32_t __attribute__((stdcall)) st_we_settransform_stub(void *dev, uint32_t type, void *mat)
{
    (void)dev; (void)type; (void)mat;
    return 0;
}

// 0x00450800: __thiscall(ECX=CEditorCamera*), RET 0. Speed mode 0/1/2 -> multiplier
// 1.0/10.0/0.1 (0045082f-0045085a; Alt 0xdc was-pressed cycles it, 0045080e-00450829);
// the 13 key handlers move targetX/Z, camY (k_f_58a074), pitch, distance, gizmo
// length; the wheel while-loops consume g_nWorldState_5749d0 (00450bb1-00450c98).
// The tail always runs: copies pitch/distance/yaw to +0x88/+0x8c/+0x80, builds
// eyePos (+0x70) from eyeAngles (+0x7c) with the FastMath_Cos chain (x87expr-verified
// by the differential), writes g_fHorizonOffset_5b8724, then calls the view-matrix,
// projection and Mat4_Multiply callees (00450df7..tail). All randoms below stay
// finite; 0x0053c0xx constants are .rdata (never written).
typedef void (__attribute__((thiscall)) *StCamFn)(CEditorCamera *);
RE_SELFTEST(0x00450800, "CEditorCamera_UpdateInputAndMatrices", 250)
{
    CEditorCamera *cam = (CEditorCamera *)st.buf(0, sizeof(CEditorCamera));
    st.fill(cam, sizeof *cam);
    cam->m_fYaw = (float)(int32_t)st.range(0, 628) / 100.0f;
    cam->m_fPitch = (float)(int32_t)st.range(0, 150) / 100.0f;
    cam->m_fDistance = (float)(int32_t)st.range(0, 7000);
    cam->m_targetX = (float)((int32_t)st.range(0, 2000) - 1000);
    cam->m_targetZ = (float)((int32_t)st.range(0, 2000) - 1000);

    RE_GLOBAL(uint32_t, 0x005eeffc) = 0;   // gamepad/alt key-list flag off
    g_nCameraSpeedMode_589e3c = (int32_t)st.range(0, 2);
    static const uint32_t kDownKeys[14] = { 0x27, 0x25, 0x26, 0x28, 0x2d, 0x2e,
                                            0x22, 0x21, 0x23, 0x24, 0xbc, 0xbe,
                                            0x10, 0x04 };
    for (int i = 0; i < 14; ++i)
        st_we_keydown(st, kDownKeys[i]);
    st_we_keypressed(st, 0xdc);            // Alt: cycle speed mode
    st_we_keypressed(st, 0x0d);            // Enter: camY = g_DefaultWeatherCamY_589a84
    g_nWorldState_5749d0 = (int32_t)st.range(0, 8) - 4;   // wheel delta, both loops

    k_f_58a074 = (float)((int32_t)st.range(0, 200) - 100);
    g_DefaultWeatherCamY_589a84 = (float)((int32_t)st.range(0, 200) - 100);
    g_fPitchStep_589a48 = (float)st.range(0, 50) / 100.0f;
    g_fDistStep_589a3c = (float)st.range(1, 100) / 100.0f;
    g_fGizmoAxisLength_589ca0 = (float)st.range(0, 100);
    g_fCamGround_5bde3c = (float)st.range(1, 400) / 10.0f;
    g_fFrustumHalfW_5bde40 = (float)st.range(1, 400) / 10.0f;   // div pair, keep != 0
    g_fFrustumFar_5bde38 = (float)st.range(100, 10000);
    k_f_5bde5c = (float)st.range(1, 40) / 10.0f;
    g_camAngleYaw = (float)(int32_t)st.range(0, 600) / 100.0f - 3.0f;
    g_LensScaleH_5bde58 = (float)st.range(1, 100) / 100.0f;
    g_camAnglePitch = (float)((int32_t)st.range(0, 300) - 150) / 100.0f;

    // M144-48 NaN arm (1 in 4): the Delete/PgDn/Comma clamp gates test the FPU
    // flags (00450a58 TEST AH,0x41 JZ-skip, 00450a9c-aa FCOM-before-FSTP + TEST
    // AH,0x1, 00450b82 TEST AH,0x1 JZ-skip) and clamp NaN to 0; the plain C
    // comparisons the src had before the fix left NaN. All three keys are forced
    // down here so the clamps consume the NaN before the cos tail runs.
    if (st.range(0, 3) == 0) {
        const uint32_t nanb = 0x7fc00000u;
        float nf;
        memcpy(&nf, &nanb, 4);
        k_f_58a074 = nf;
        cam->m_fPitch = nf;
        g_fGizmoAxisLength_589ca0 = nf;
        RE_GLOBAL(uint8_t, 0x005b75e8 + 0x2e) = 1;    // Delete down
        RE_GLOBAL(uint8_t, 0x005b75e8 + 0x22) = 1;    // Page Down down
        RE_GLOBAL(uint8_t, 0x005b75e8 + 0xbc) = 1;    // Comma down
        // Enter (0x0d, later in the body) must NOT press: it would overwrite
        // k_f_58a074 with the finite default and hide the Delete clamp.
        RE_GLOBAL(uint8_t, 0x005ee1a0 + 0x0d) = 0;
    }

    void **fakeDev = (void **)st.buf(1, 4);
    void **fakeVtbl = (void **)st.buf(2, 17 * sizeof(void *));
    fakeVtbl[16] = (void *)&st_we_settransform_stub;   // +0x40 SetTransform
    fakeDev[0] = fakeVtbl;
    g_pD3DDevice_5fd48c = (IDirect3DDeviceRaw *)fakeDev;
    st.call<StCamFn>(cam);
}

// RE_SELFTEST_SKIP(0x00450360): frame loop drives live device objects: ShowCursor
//   CALL [0x00600734] at 00450411, SetRect [0x00600730] 0045049d/004504c0, DDraw Blt
//   vtable slot 5 (CALL [ECX+0x14] at 004504e1) on 0x005fe234/0x005fe230, D3D
//   BeginScene/EndScene (004504ec/00450563) on g_pD3DDevice_5fd48c - NULL here.
// RE_SELFTEST_SKIP(0x00450f90): 12-case tool dispatcher (0045114b JMP
//   [EAX*4+0x454454], table 0x00454454..); every case cascades into editor tool
//   handlers (0x00455ce0/0x00455450/0x004576e0/0x00456c60/0x00456930...) and case 0
//   places an object: InitFromTemplate 0x0044f3b0 at 004511e8,
//   RebuildWorldCollisionAndTerrain 0x0044f5a0 at 004511ef, WorldNav 0x0045ac50 at
//   00451201 - not fixtureable in one body.
// RE_SELFTEST_SKIP(0x00454590): DirectDraw Lock on the live surface globals
//   (CALL [ECX+0x64] at 004545b5/004545df via 0x005fe234/0x005fe23c); on failure
//   DD_ErrorString 0x00422d60 + FatalErrorBox 0x00425cb0 + App_Shutdown 0x00425b00
//   (004545e8..004545fb), then a 13-callee render cascade with Blt 004546c6 and
//   Unlock vtable slots (00454660/004547ba/004547d7).
// RE_SELFTEST_SKIP(0x00454800): unconditional CRT_sprintf 0x00528320 at 00454a4f
//   with "Offset %.1f,%.1f" (0x0054a420 read this session; doubles FSTP qword at
//   00454a3b/00454a47) - the %.1f conversion needs the CRT start-up the self-test
//   skips (same blocker as the 0x004580a0 format-path skip); 00454b61 also calls
//   that skip-marked 0x004580a0.
// RE_SELFTEST_SKIP(0x00454c50): locks the Z-buffer through 0x00455360 (CALL at
//   00454c77/00454d51) and renders through the live D3D device: collision vtable
//   slot 7 (CALL [EAX+0x1c] at 00454d26 on 0x005fd48c/0x005b719c),
//   CModelInstance_RenderHierarchical 0x004d0dd0 at 00454cf5/00454d4c/00454dde and
//   RenderDefaultPropMaterialState 0x004dad00 at 00454d2b.

// ---------------------------------------------------------------------------
// M136n chunk 2 (session 444): 0x00454e00, 0x00454f40, 0x00455180, 0x00455280,
// 0x00455360, 0x00455450, 0x00455c40, 0x00455ce0 all tested.
// Draw-slot calling shapes (asm THIS session):
//   g_DrawLine [0x005b3ec4]: __fastcall ECX=x0, EDX=y0, stack x1,y1,color,clip
//     (0045507f-0045508f gizmo axis, 004552c5-004552fe link line);
//   g_DrawSprite [0x005b3a4c]: __fastcall ECX=x, EDX=y, stack sprite,clip,1
//     (004550f8-00455105: PUSH 1 / PUSH clip / PUSH sprite);
//   g_pfnBlitSpriteZ [0x005b3ebc]: __fastcall ECX=x, EDX=y, stack z,sprite,clip
//     (00455212-0045521c: PUSH 0x5b3a80 / PUSH sprite / PUSH z; EDX=y loaded at
//     00455208/00455241/0045526a).
// Typedefs mirror world_editor.cpp:56/58 and 2952 (same types, separate TU).
typedef void(__attribute__((fastcall)) *DrawLineFn)(int32_t x0, int32_t y0, int32_t x1, int32_t y1,
                                                    uint32_t color, const void *clip);
typedef void(__attribute__((fastcall)) *DrawSpriteFn)(int32_t x, int32_t y, const void *sprite,
                                                      const void *clip, int32_t flag);
typedef void(__attribute__((fastcall)) *BlitSpriteZFn)(int32_t x, int32_t y, int32_t z,
                                                       const void *sprite, const void *clip);

static void __attribute__((fastcall)) st_we_gl(int32_t x0, int32_t y0, int32_t x1, int32_t y1,
                                               uint32_t color, const void *clip)
{
    st_we_put(0x004c494eu);                        // "LIN"
    st_we_put((uint32_t)x0); st_we_put((uint32_t)y0);
    st_we_put((uint32_t)x1); st_we_put((uint32_t)y1);
    st_we_put(color & 0xffu); st_we_put((uint32_t)(uintptr_t)clip);
}
static void __attribute__((fastcall)) st_we_gs(int32_t x, int32_t y, const void *sprite,
                                               const void *clip, int32_t flag)
{
    st_we_put(0x00535052u);                        // "SPR"
    st_we_put((uint32_t)x); st_we_put((uint32_t)y);
    st_we_put((uint32_t)(uintptr_t)sprite);        // g_SpriteBase + off (same addr both sides)
    st_we_put((uint32_t)(uintptr_t)clip); st_we_put((uint32_t)flag);
}
static void __attribute__((fastcall)) st_we_gz(int32_t x, int32_t y, int32_t z, const void *sprite,
                                               const void *clip)
{
    st_we_put(0x00424c5au);                        // "BLZ"
    st_we_put((uint32_t)x); st_we_put((uint32_t)y); st_we_put((uint32_t)z);
    st_we_put((uint32_t)(uintptr_t)sprite); st_we_put((uint32_t)(uintptr_t)clip);
}
static void st_we_drawmock(re_st_ctx &st)
{
    st_we_log = (uint32_t *)st.buf(7, 1025 * 4);
    st_we_logn = 0;
    g_DrawLine = (DrawLineFn)&st_we_gl;
    g_DrawSprite = (DrawSpriteFn)&st_we_gs;
    g_pfnBlitSpriteZ_5b3ebc = (BlitSpriteZFn)&st_we_gz;
}

// g_ViewProjMatrix (0x005b7598) and the viewport block g_ViewportParams
// (0x005b71a8: unk00,x,y,width,height - STViewport of st_explore.cpp:465) feed
// CMatrix4x4_ProjectPointToScreen 0x004a6cd0 (RE_FUNC original on BOTH sides,
// self-tested there). Moderate values keep every ftol argument inside int32.
static void st_we_viewproj(re_st_ctx &st)
{
    float *m = (float *)(uintptr_t)g_ViewProjMatrix;
    for (int i = 0; i < 16; ++i)
        m[i] = (float)((int32_t)st.range(0, 200) - 100) * 0.01f;
    int32_t *vw = (int32_t *)(uintptr_t)g_ViewportParams;
    vw[0] = 0;
    vw[1] = ((int32_t)st.range(0, 40) - 20);            // x
    vw[2] = ((int32_t)st.range(0, 40) - 20);            // y
    vw[3] = (int32_t)st.range(1, 64);              // width (halfW <= 32)
    vw[4] = (int32_t)st.range(1, 48);              // height
}

typedef int(__attribute__((thiscall)) *BBox_t)(CEditorPlacedObject *, int32_t *, int32_t *);
// 0x0044f870: __thiscall(CEditorPlacedObject *, int32_t *pOutRect, int32_t
// *pOutMinSize), RET 8 (M144-8 rows 1-4; asm THIS session). Fixture: uiNode010 = NULL
// so the horizon gate runs (0044f87f TEST / 0044f887 MOV EAX,[0x005bde80] / 0044f88c
// MOV EAX,[EAX] -> the mock camera's first dword is the fort, posX +0x1fc, posZ
// +0x200 read at 0044f896-44f8a7). record154 = 0 (st_we_objects) and the metadata index
// dword [0x0058b198] (model record 0, +0x18) pinned to 0, so pMeta is the slot-6 buffer
// st_we_objects puts at g_pUnitStringBlock_576948: radius +0x1c (0044fa6a FLD
// [meta+EAX*0x50+0x1c]) and m_afBoundingPts[4][3] +0x20. g_DebugDrawReady = 0 skips the
// probe projects (0044f915) and the sprite markers (0044fb74), so the only callees are
// Mat4_Multiply 0x00427560 and CMatrix4x4_ProjectPointToScreen 0x004a6cd0 - 1998 bytes
// on BOTH sides (the harness installs no hooks). mat50 and g_ViewProjMatrix are identity
// so mat[15] = 1.0f: projW = pt.z*0 + 1 and the loop reaches i = 1..3.
// Arms (index % 8): 0 finite; 1 qNaN g_HorizonDist_5be624 and 2 qNaN fort posX - the
// 0044f8d0 FCOMPP + 0044f8d4 TEST AH,0x1 gate returns 0 on NaN where the old C `>` fell
// through; 3 pts[1..3] all 0.0f (skip on both sides); 4 {qNaN,0,qNaN} - 1998 skips the
// project (0044fae8/faf9/fb0a TEST AH,0x40 = equal-or-NaN, 0044fb15 JNZ 0x0044fb70)
// where the old C `!=` entered; 5 {qNaN,0,5.0f} - one ordered non-zero enters on both;
// 6 {0,qNaN,0} - skip; 7 g_ClipLeft/Right 0/0x1000002 with radius 1000.0f ->
// halfVpWidth = 8388609 (0044fa7b-44fa7e CDQ/SUB/SAR = trunc /2, 0044fa84 FILD dword):
// not representable as float, so the old (ld)(float) operand made projNum off by 0.2
// (k_fConst_0053c08c = 0x3e4ccccd = 0.2f) and the 0044fab2 __ftol low dword differs.
RE_SELFTEST(0x0044f870, "CEditorPlacedObject_ComputeScreenBoundingBox", 300)
{
    const int32_t arm = (int32_t)(st.index % 8);
    float qnan;
    uint32_t qbits = 0x7fc00000u;
    memcpy(&qnan, &qbits, 4);

    CEditorPlacedObject *o = (CEditorPlacedObject *)st.buf(0, sizeof(CEditorPlacedObject));
    st_we_objects(st, o, 1);                      // record154 = 0, meta buffer slot 6
    // the metadata entry the function reads (0044fa5d-44fa6a: base [0x00576948] +
    // 0x50 * idx, radius +0x1c, the four bounding pts at +0x20 as 12 floats) -
    // SEditorTypeMetadata lives in world_editor.cpp, so this side uses raw offsets.
    uint8_t *meta = (uint8_t *)(uintptr_t)g_pUnitStringBlock_576948;
    float *radius = (float *)(meta + 0x1c);
    float *pts = (float *)(meta + 0x20);
    *(uint32_t *)(uintptr_t)0x0058b198u = 0;      // record 0 m_nMetadataIdx -> meta[0]
    o->uiNode010 = NULL;                          // 0044f881 JNZ else
    float *m50 = (float *)(void *)o->mat50;       // +0x50: identity world matrix
    for (int i = 0; i < 16; ++i)
        m50[i] = (i % 5 == 0) ? 1.0f : 0.0f;
    st_we_viewproj(st);                           // viewport block for 0x004a6cd0
    float *vp = (float *)(uintptr_t)g_ViewProjMatrix;
    for (int i = 0; i < 16; ++i)
        vp[i] = (i % 5 == 0) ? 1.0f : 0.0f;
    g_DebugDrawReady = 0;
    uint8_t *cam = (uint8_t *)st.buf(3, 0x10);
    uint8_t *fort = (uint8_t *)st.buf(4, 0x410);
    *(uint32_t *)(uintptr_t)0x005bde80u = (uint32_t)(uintptr_t)cam;
    *(uint32_t *)cam = (uint32_t)(uintptr_t)fort;
    memset(fort, 0, 0x410);
    *(float *)(fort + 0x1fc) = (float)((int32_t)st.range(0, 400) - 200);
    *(float *)(fort + 0x200) = (float)((int32_t)st.range(0, 400) - 200);
    g_HorizonDist_5be624 = (float)st.range(100, 4000);
    g_ClipLeft_5b6d50 = 0;
    g_ClipRight_5b6d58 = 200;
    static const float kPts[4][3] = {
        { 0.0f, 0.0f, 0.0f }, { 8.0f, 4.0f, 6.0f },
        { -6.0f, 4.0f, 6.0f }, { 0.0f, -8.0f, 6.0f }
    };
    for (int i = 0; i < 4; ++i)
        for (int k = 0; k < 3; ++k)
            pts[i * 3 + k] = kPts[i][k];
    *radius = (float)st.range(1, 40);
    if (arm == 1) {
        g_HorizonDist_5be624 = qnan;
    } else if (arm == 2) {
        *(float *)(fort + 0x1fc) = qnan;
    } else if (arm == 3) {
        for (int i = 1; i < 4; ++i)
            for (int k = 0; k < 3; ++k)
                pts[i * 3 + k] = 0.0f;
    } else if (arm == 4) {
        for (int i = 1; i < 4; ++i) {
            pts[i * 3 + 0] = qnan;
            pts[i * 3 + 1] = 0.0f;
            pts[i * 3 + 2] = qnan;
        }
    } else if (arm == 5) {
        for (int i = 1; i < 4; ++i) {
            pts[i * 3 + 0] = qnan;
            pts[i * 3 + 1] = 0.0f;
            pts[i * 3 + 2] = 5.0f;
        }
    } else if (arm == 6) {
        for (int i = 1; i < 4; ++i) {
            pts[i * 3 + 0] = 0.0f;
            pts[i * 3 + 1] = qnan;
            pts[i * 3 + 2] = 0.0f;
        }
    } else if (arm == 7) {
        *radius = 1000.0f;
        g_ClipLeft_5b6d50 = 0;
        g_ClipRight_5b6d58 = 0x1000002;           // halfVpWidth = 0x800001
    }
    int32_t *rect = (int32_t *)st.buf(1, 0x10);
    int32_t *mn = (int32_t *)st.buf(2, 0x10);
    st.call<BBox_t>(o, rect, mn);
}

// 0x00454e00: __cdecl(void), RET 0 (asm THIS session). Walks the filter-0 layer
// head lists (CALL 0x00457980 EDX=0 at 00454e09, head = [0x0058ad74 + i*0x50] at
// 00454f30): every node with [obj+0x48] & 3 (00454e24 MOV BL,3 / TEST byte) gets
// CEditorPlacedObject_Render3DAxisGizmo (00454e36, fastcall ECX=obj+0x50,
// EDX=[obj+0x44], stack float [0x00589ca0]) and its EAX stored to [obj+0x4c]
// (00454e3b). Then the tool gate 00454e73: tool 0 + flag set/abort/modal-open
// checks -> gizmo on the placement ghost 0x00589e90 with colour [0x0058a0b8]
// (00454f05), tool 1 -> waypoint path; both only reach the world.cpp callees
// 0x0045b5c0/0x0045b960 when [0x0058a02c]==1 AND [0x0058a030]==1 (00454eb6-
// 00454ec5, 00454f10-00454f1f), so the fixture pins the waypoint mode != 1.
RE_SELFTEST(0x00454e00, "WorldEditor_RenderSelectionGizmos", 250)
{
    st_we_drawmock(st);
    CEditorPlacedObject *objs = (CEditorPlacedObject *)st.buf(0, 24 * sizeof(CEditorPlacedObject));
    st_we_objects(st, objs, 24);                   // meta buffer slot 6 too
    st_we_layers(st, objs, 24, 3, false);
    st_we_viewproj(st);
    g_SpriteBase = (uint8_t *)st.buf(2, 0x1000);   // pointer arithmetic only, never read
    g_fGizmoAxisLength_589ca0 = (float)st.range(0, 300);
    g_nActiveEditorTool_589c98 = (int32_t)st.range(0, 3);
    g_WE_Flag_589cdc = (int32_t)st.range(0, 1);
    g_WE_Abort_58a014 = (int32_t)st.range(0, 1);
    g_bListBoxModalOpen_589cd0 = (int32_t)st.range(0, 1);
    g_bTextInputModalOpen_58beac = (int32_t)st.range(0, 1);
    g_WE_SelTeam_58a0b8 = (int32_t)st.range(0, 60);
    g_nActiveLayer_58a02c = (int32_t)st.range(0, 5);
    g_nWaypointDisplayMode_58a030 = (int32_t)st.range(2, 9);  // never 1: no 0x0045b5c0/60
    // M145-6 (review row 160, TRUE): that pin left both waypoint legs dead - the tool-0
    // CALL WorldEditor_RenderCursorNearestWaypoints 0x0045b5c0 at 00454f21 and the whole
    // tool-1 branch 00454e84-00454ecf (every gate JZ/JNZ to the RET at 00454f26) with its
    // CALL WorldEditor_RenderCursorPathToSelectedWaypoint 0x0045b960 at 00454ec7. Arms 1/2
    // open every gate (00454ed7/ed9/ee2/eeb for tool 0, 00454e8b/e98/ea5/eaeb for tool 1)
    // with [0x0058a02c] == 1 and [0x0058a030] == 1. The two callees are rebuilt and
    // separately self-tested; the fixture here only keeps them fault-free and finite:
    // gate [0x0058a018] != 0, count [0x0058be1c] 1..4, [0x0058a028] = a pointer array into
    // objs[20..23] with +0x14/+0x1c floats and +0x38/+0x3c ints pinned moderate, obstacle
    // list 0x005b7540 = 0 (the LOS loop stays empty -> the "visible" colour leg
    // 0x0057695d), and +0x48 bit0 CLEARED on every waypoint so part 3 of 0x0045b960 never
    // follows the hop matrix (that walk is 0x0045b960's own test's, and a random hop table
    // could cycle the route loop forever). st_we_mocks adds the text slot 0x005b3fb0 that
    // both callees use for the number labels.
    int wpArm = (int)st.range(0, 2);
    if (wpArm) {
        st_we_mocks(st);
        g_nWaypointDisplayMode_58a030 = 1;
        g_nActiveLayer_58a02c = 1;
        g_WE_Flag_589cdc = 1;
        g_WE_Abort_58a014 = 0;
        g_bListBoxModalOpen_589cd0 = 0;
        g_bTextInputModalOpen_58beac = 0;
        g_nActiveEditorTool_589c98 = (wpArm == 1) ? 0 : 1;     // 00454e73/00454e7d
        int n = (int)st.range(1, 4);
        uint32_t *wp = (uint32_t *)st.buf(3, 9 * 4);
        for (int i = 0; i < 9; ++i) {
            CEditorPlacedObject *o = &objs[20 + (i % 4)];
            wp[i] = (uint32_t)(uintptr_t)o;
            uint8_t *b = (uint8_t *)o;
            *(float *)(b + 0x14) = (float)((int32_t)st.range(0, 200) - 100);
            *(float *)(b + 0x1c) = (float)((int32_t)st.range(0, 200) - 100);
            *(int32_t *)(b + 0x38) = (int32_t)st.range(0, 100);
            *(int32_t *)(b + 0x3c) = (int32_t)st.range(0, 100);
            b[0x48] = (uint8_t)(st.rand() & 2u);               // bit0 clear: no hop walk
        }
        g_NavWaypointObjs_58a028 = (CEditorPlacedObject **)wp;
        g_NavCount_58be1c = n;
        g_NavNextHop_58a018 = (uint8_t *)wp;                   // gate: != 0 (never read here)
        g_NavDistMatrix_58a0cc = (float *)wp;                  // part 3 only (not entered)
        g_pObstacleList_5b7540 = (CDynArray *)0;
    }
    g_bHideAxisLines_58a0c8 = (int32_t)st.range(0, 1);
    g_uAxisColorX_58be11 = (uint8_t)st.rand();
    g_uAxisColorY_58be12 = (uint8_t)st.rand();
    g_uAxisColorZ_58be13 = (uint8_t)st.rand();
    float *ghost = (float *)(uintptr_t)g_PlacementGhostModel_589e90;   // .data matrix
    for (int i = 0; i < 16; ++i)
        ghost[i] = (float)((int32_t)st.range(0, 200) - 100) * 0.01f;
    st.call<StVoidFn>();
    // Evidence the wpArm 1/2 legs really run (checked THIS session, probe then removed):
    // the text slot 0x005b3fb0 is written ONLY by the two waypoint callees here, and a
    // probe asserting one 0x7e570000 log tag per armed case reported 0 paired faults over
    // 250 cases - so 00454f21 and 00454ec7 are reached. For 0x004501b0 the same kind of
    // proof is the heap itself: with st.ignore(0x0056f920) removed, an unfreed block shows
    // up as NONDET in the SmartHeap control block; the run is clean, so every pool,
    // modelmgr and nav block allocated above was freed by the code under test.
    st.ret(st_we_logn);                            // obj+0x4c via buffer 0
}

// 0x00454f40: __fastcall(ECX=model matrix, EDX=colour index, stack float axis
// length), RET 0x4 (00455162 c20400; the float pushed at 00454e32). Mat4_Multiply
// (RE_FUNC 0x00427560) with g_ViewProjMatrix, then six CMatrix4x4_ProjectPoint-
// ToScreen calls (00454f86..0045504c; ground/sea use the VIEW-PROJ matrix and the
// matrix floats [ESI+0x30]/[ESI+0x38] = mat[12]/mat[14]); [out.z] <= 0 of the
// ORIGIN point (00455051 slot E-0x80, JLE) returns 0. Then (unless
// [0x0058a0c8], 0045505d) the three axis lines each behind their own out.z > 0
// (0045506a/00455095/004550c0), then THREE unconditional DrawSprite blits of
// g_SpriteBase + 0x578 (sea), +0x594 (ground) and +(idx+0x2e)*0x1c (origin,
// LEA 0x0045512d / SHL-SUB 0x1c multiply) and returns 1 (00455155).
typedef int(__attribute__((fastcall)) *StGizmoFn)(void *pMatrix, int32_t nColorIndex, float fAxis);
RE_SELFTEST(0x00454f40, "CEditorPlacedObject_Render3DAxisGizmo", 250)
{
    st_we_drawmock(st);
    float *mat = (float *)st.buf(0, 0x40);
    if (st.range(0, 1))
        st.fill(mat, 0x40);                        // garbage floats -> clamp tail, z=-1,
        //                                          // the 00455057 JLE early-out
    else {
        for (int i = 0; i < 16; ++i)
            mat[i] = (float)((int32_t)st.range(0, 200) - 100) * 0.01f;
        mat[12] = (float)((int32_t)st.range(0, 400) - 200);
        mat[13] = (float)((int32_t)st.range(0, 200) - 100);
        mat[14] = (float)((int32_t)st.range(0, 200) - 100);
    }
    st_we_viewproj(st);
    g_SpriteBase = (uint8_t *)st.buf(2, 0x1000);
    g_bHideAxisLines_58a0c8 = (int32_t)st.range(0, 1);
    g_DefaultWeatherCamY_589a84 = (float)((int32_t)st.range(0, 200) - 100);
    g_uAxisColorX_58be11 = (uint8_t)st.rand();
    g_uAxisColorY_58be12 = (uint8_t)st.rand();
    g_uAxisColorZ_58be13 = (uint8_t)st.rand();
    float axis = (float)((int32_t)st.range(0, 400) - 200);
    st.ret(st.call<StGizmoFn>(mat, (int32_t)st.range(0, 80), axis));
    st.ret(st_we_logn);
}

// 0x00455180: __cdecl(void), RET 0 (asm THIS session). Three point projects of
// g_fCameraTargetX/Y/Z (0x0058a090..98) with the same pt3D scratch: first the
// target as-is (00455183-004551b3), then +0 at y (004551cb writes [E-0x2c]=0),
// then y = g_DefaultWeatherCamY_589a84 (004551d8); each out.z > 0 gate
// (004551fe/00455227/00455252 JLE) blits g_SpriteBase + 0x508 / +0x594 / +0x578
// through g_pfnBlitSpriteZ (shape above).
RE_SELFTEST(0x00455180, "WorldEditor_RenderCameraTargetCrosshair", 250)
{
    st_we_drawmock(st);
    st_we_viewproj(st);
    g_SpriteBase = (uint8_t *)st.buf(2, 0x1000);
    g_fCameraTargetX_58a090 = (float)((int32_t)st.range(0, 400) - 200) * 0.25f;
    g_fCameraTargetY_58a094 = (float)((int32_t)st.range(0, 200) - 100) * 0.25f;
    g_fCameraTargetZ_58a098 = (float)((int32_t)st.range(0, 400) - 200) * 0.25f;
    g_DefaultWeatherCamY_589a84 = (float)((int32_t)st.range(0, 200) - 100);
    st.call<StVoidFn>();
    st.ret(st_we_logn);
}

// 0x00455280: __cdecl(void), RET 0 (asm THIS session). Filter-0 layer walk like
// 0x00454e00 (head 00455343-0045534a); per node (004552a7): skip unless
// [obj+0x158] (link), [obj+0x4c] and [link+0x4c] are all non-NULL/non-zero;
// then x1=[obj+0x38], y1=[obj+0x3c], colour byte = [team44(obj+0x44) +
// 0x0058be10] (004552cd MOV AL,[EDX+0x58be10] - the index must stay inside the
// .data palette, so team44 is pinned 0..40 below), and
// x2 = x1 + trunc((3*(linkX-x1))/4) via CDQ/AND 3/SAR 2 (004552e8-004552fb,
// the MSVC signed-div-by-4 idiom = C truncation), same for y2
// (004552d4-004552e5); CALL [0x005b3ec4] with ECX=x1, EDX=y1.
RE_SELFTEST(0x00455280, "WorldEditor_RenderObjectLinkLines", 250)
{
    st_we_drawmock(st);
    CEditorPlacedObject *objs = (CEditorPlacedObject *)st.buf(0, 24 * sizeof(CEditorPlacedObject));
    st_we_objects(st, objs, 24);                   // linkedObject (+0x158) already random
    st_we_layers(st, objs, 24, 3, false);
    for (int i = 0; i < 24; ++i)
        objs[i].team44 = (int32_t)st.range(0, 40); // palette byte index bound
    st.call<StVoidFn>();
    st.ret(st_we_logn);
}

// Fake DDraw surface for 0x00455360: the Lock call is CALL [ECX+0x64] with
// ECX = [self] and self pushed as the FIRST stack arg (004553e8-004553e9),
// args (self, rect=NULL, desc=0x005b3f00, flags=1, event=NULL); the stub
// returns DD_OK - it must NEVER fail, the failure tail runs DD_ErrorString
// 0x00422d60 + Stratosphere_FatalErrorBox 0x00425cb0 (MessageBox) +
// App_Shutdown (004553f2-00455405). Unlock is CALL [EDX+0x80] with TWO stack
// args: PUSH 0 (rect, 0045541c) then PUSH self (0045542c) - Unlock(self, NULL),
// callee pops 8 (the component.cpp:435 (zb, 0) idiom). Both sites then read the
// pixel ptr
// from desc+0x24 = 0x005b3f24 (g_LockDescSurface, exe .data).
// IMPORTANT: the runner zeroes and RE-SETS the exe .data before every side
// (selftest.cpp:583-590: "zeroing all exe .data/.bss... re-setting the
// startup contents"), so the descriptor slot 0x005b3f24 goes 0 BEFORE each
// side and is only restored by THIS stub -> every buffer it hands out and
// the row table must live in st.buf memory (stable addresses for both
// sides and both pattern runs).
static void *st_we_zpixels;                        // st.buf address, valid both sides
static int32_t st_we_zlock_calls;
static int32_t st_we_zunlock_calls;
static int32_t *st_we_ztrace;                      // vtbl[12..]: what the stubs received
static int32_t __attribute__((stdcall)) st_we_zlock(void *self, void *rect, void *desc,
                                                    uint32_t flags, void *evt)
{
    if (st_we_ztrace) {                            // fixture-derived values only:
        st_we_ztrace[0] = (int32_t)(uintptr_t)self;// side-dependent ones (return
        st_we_ztrace[1] = (int32_t)(uintptr_t)rect;// addresses) must NOT go into a
        st_we_ztrace[2] = (int32_t)(uintptr_t)desc;// compared buffer
        st_we_ztrace[3] = (int32_t)flags;
        st_we_ztrace[4] = (int32_t)(uintptr_t)evt;
    }
    st_we_zlock_calls++;
    *(void **)((uint8_t *)desc + 0x24) = st_we_zpixels;
    return 0;
}
static int32_t __attribute__((stdcall)) st_we_zunlock(void *self, void *rect)
{
    if (st_we_ztrace) {
        st_we_ztrace[6] = (int32_t)(uintptr_t)self;
        st_we_ztrace[7] = (int32_t)(uintptr_t)rect;
    }
    st_we_zunlock_calls++;
    return 0;
}

// 0x00455360: __cdecl(void), RET 0, uint16 in AX (00455435 MOV AX,SI; XOR AX
// on the early paths). Bounds: cursor (0x005b7874/78) must be inside
// [0x005b6d50,0x005b6d58) x [0x005b6d54,0x005b6d5c) (00455375-0045539d) or the
// function returns 0. When g_BackBufferSurface_5fe234 != g_pBackBuffer_5fe230
// (004553a3-004553b0) the coords become (coord - clipL/T) IDIV g_544ea0/ea4
// (004553b6/004553c4 - divisors pinned non-zero). Then Lock above, pixel =
// *(uint16*)(g_LockDescSurface + (g_pBuf_5bc4e8[row] + col)*2) (00455411-
// 00455423, row table int32 per row in WORD units) and Unlock; returns the word.
typedef uint16_t(__cdecl *StReadZFn)(void);
RE_SELFTEST(0x00455360, "WorldEditor_ReadZBufferUnderCursor", 250)
{
    uint16_t *zbuf = (uint16_t *)st.buf(0, 4352 * 2);   // headroom over rows[63]+X
    st.fill(zbuf, 4352 * 2);
    int32_t *rows = (int32_t *)st.buf(1, 80 * 4);
    for (int y = 0; y < 64; ++y)
        rows[y] = y * 64;
    // (diagnostic: the function only indexes rows[0..63]; rows[64..] carry the
    // inputs so a FAIL dump names them; mouseY <= g_ClipBottom-1 <= 63 always)
    void **zobj = (void **)st.buf(2, 4);
    void **vtbl = (void **)st.buf(3, 0x90);
    int32_t *mk = (int32_t *)vtbl;                 // diagnostic: vtbl[0..13] unused
    vtbl[0x64 / 4] = (void *)&st_we_zlock;         // slot 25 Lock
    vtbl[0x80 / 4] = (void *)&st_we_zunlock;       // slot 32 Unlock
    zobj[0] = (void *)vtbl;
    st_we_zpixels = zbuf;

    g_ZBuffer = zobj;
    g_pBuf_5bc4e8 = rows;
    g_ClipLeft_5b6d50 = (int32_t)st.range(0, 2);
    g_ClipTop_5b6d54 = (int32_t)st.range(0, 2);
    g_ClipRight_5b6d58 = (int32_t)st.range(62, 64);
    g_ClipBottom_5b6d5c = (int32_t)st.range(62, 64);
    g_CursorX_5b7874 = ((int32_t)st.range(0, 74) - 4);
    g_CursorY_5b7878 = ((int32_t)st.range(0, 74) - 4);
    int scaled = (int)st.range(0, 1);
    *(int32_t *)&g_BackBufferSurface_5fe234 = scaled ? (int32_t)st.range(3, 5)
                                                    : *(int32_t *)&g_pBackBuffer_5fe230;
    g_544ea0 = (int32_t)st.range(1, 8);
    g_544ea4 = (int32_t)st.range(1, 8);
    mk[0] = g_CursorX_5b7874; mk[1] = g_CursorY_5b7878;
    mk[2] = g_ClipLeft_5b6d50; mk[3] = g_ClipTop_5b6d54;
    mk[4] = g_ClipRight_5b6d58; mk[5] = g_ClipBottom_5b6d5c;
    mk[6] = scaled;
    mk[7] = g_544ea0; mk[8] = g_544ea4;
    st_we_zlock_calls = 0;                         // per-side (DLL .bss is not reset)
    st_we_zunlock_calls = 0;
    st_we_ztrace = mk + 12;                        // vtbl[12..18]: stub-arg log
    st.ret(st.call<StReadZFn>());
    mk[9] = (int32_t)g_LockDescSurface;            // pixel ptr seen after the call
    mk[10] = (int32_t)(uintptr_t)zbuf;             // expected pixel ptr
    mk[11] = st_we_zlock_calls;                    // did the fake Lock run?
    mk[12] = st_we_zunlock_calls;                  // and the Unlock?
}

// 0x00455450: __cdecl(void), RET 0. Ctrl(0x11)/Shift(0x10) IsKeyDown early-out
// (0045545a-00455475); 45/43/44 WasKeyPressed set transform mode 0/2 (43
// cycles sub-mode 0x0058bc7c when already 2, 004554bf-004554e4), BF cycles the
// step speed 0x0058af50 +1, ==3 -> 0 (004554fe-0045550c). Speed selects three
// stack steps: E-0xc scale (Pi*0.01/1/0.5 imm 0x3dcccccd..), E-0x8 rot
// (FLD [0x0053c070] Pi FMUL [0x0053c110/53c0a0/53c108], FSTP 00455580),
// E-0x4 pos (imm). Speed 3+ would read the steps UNWRITTEN (00455526 JNZ
// 00455584) - the fixture keeps both cycled globals 0..2 so that never happens.
// Mode 0 = position keys (R/Y X, F/H Y, V/N Z, T/G/B zero, plain FADD/FSUB of
// the E-0x4 step), mode 1 = rotation keys with FastMath_NormalizeAngleRadians
// per adjust (ECX = float address, 00455a00 etc.), mode 2 = scale sub-modes:
// FST [global] then FCOMP [0x0053c084] + TEST AH,1 -> clamp to 0 when the
// x87 compare says less-OR-UNORDERED. M144-48: src now mirrors that at all
// nine clamps (`!(x >= 0.0f)`), so the NaN arm below is exercised; the old
// plain `<` form left NaN and this test avoided NaN inputs.
RE_SELFTEST(0x00455450, "WorldEditor_UpdatePlacementTransformKeys", 300)
{
    RE_GLOBAL(uint32_t, 0x005eeffc) = 0;           // IsKeyDown reads raw 0x005b75e8
    RE_GLOBAL(uint8_t, 0x005b75e8 + 0x11) = 0;     // no early-out
    RE_GLOBAL(uint8_t, 0x005b75e8 + 0x10) = 0;
    static const uint32_t downKeys[9] = { 0x52, 0x59, 0x46, 0x48, 0x56, 0x4e, 0x54, 0x47, 0x42 };
    for (int i = 0; i < 9; ++i)
        st_we_keydown(st, downKeys[i]);
    static const uint32_t pressKeys[4] = { 0x45, 0x44, 0x43, 0xbf };
    for (int i = 0; i < 4; ++i)
        st_we_keypressed(st, pressKeys[i]);
    g_nPlacementTransformMode_58a06c = (int32_t)st.range(0, 2);
    g_nPlacementScaleSubMode_58bc7c = (int32_t)st.range(0, 2);
    g_nPlacementStepSpeed_58af50 = (int32_t)st.range(0, 2);
    g_fPlacementOffsetX_58afd8 = (float)((int32_t)st.range(0, 200) - 100);
    g_fPlacementOffsetY_58afdc = (float)((int32_t)st.range(0, 200) - 100);
    g_fPlacementOffsetZ_58afe0 = (float)((int32_t)st.range(0, 200) - 100);
    g_fPlacementRotX_58a048 = (float)((int32_t)st.range(0, 600) - 300) * 0.01f;
    g_fPlacementRotY_58a04c = (float)((int32_t)st.range(0, 600) - 300) * 0.01f;
    g_fPlacementRotZ_58a050 = (float)((int32_t)st.range(0, 600) - 300) * 0.01f;
    g_fPlacementScaleX_58a038 = (float)st.range(0, 200) * 0.05f;   // finite, >= 0
    g_fPlacementScaleY_58a03c = (float)st.range(0, 200) * 0.05f;
    g_fPlacementScaleZ_58a040 = (float)st.range(0, 200) * 0.05f;

    // M144-48 NaN arm (1 in 4): all nine scale clamps are FCOMP [0x0053c084] +
    // TEST AH,0x1; JZ skip (004555dc-004555e9 and the eight twins) -> the 1998
    // code clamps NaN to 0. Force mode 2 and the three DECREMENT keys (R/F/V,
    // present in every sub-mode) so a NaN scale is consumed by the first block.
    if (st.range(0, 3) == 0) {
        const uint32_t nanb = 0x7fc00000u;
        float nf;
        memcpy(&nf, &nanb, 4);
        g_fPlacementScaleX_58a038 = nf;
        g_fPlacementScaleY_58a03c = nf;
        g_fPlacementScaleZ_58a040 = nf;
        g_nPlacementTransformMode_58a06c = 2;
        RE_GLOBAL(uint8_t, 0x005b75e8 + 0x52) = 1;   // 'R'
        RE_GLOBAL(uint8_t, 0x005b75e8 + 0x46) = 1;   // 'F'
        RE_GLOBAL(uint8_t, 0x005b75e8 + 0x56) = 1;   // 'V'
    }
    st.call<StVoidFn>();
}

// 0x00455c40: __cdecl(void), RET 0 (asm THIS session). min/max pair per axis:
// [0x0058a0c0]/g_CursorX_5b7874 -> EBX=min, ECX=max (00455c4e-00455c59 JGE),
// [0x0058a0c4]/cursorY -> EDI=min, ESI=max (00455c66-00455c70); when the two
// back-buffer globals differ (00455c7d) every edge gets (edge - clipL/T)
// IDIV g_544ea0/ea4 (00455c8b-00455cb9, divisors pinned non-zero); tail
// CALL 0x00473e60 Draw2D_OutlineRect(minX, minY, width=maxX-minX, height=
// maxY-minY, byte [0x00576959], 0x005b3a80) at 00455cd5 - OutlineRect draws
// through the h/v line slots, mocked by st_we_mocks (log = buffer 7).
RE_SELFTEST(0x00455c40, "WorldEditor_RenderRubberBandSelectionBox", 250)
{
    st_we_mocks(st);
    g_WE_DragX0_58a0c0 = ((int32_t)st.range(0, 2000) - 1000);
    g_CursorX_5b7874 = ((int32_t)st.range(0, 2000) - 1000);
    g_WE_DragY0_58a0c4 = ((int32_t)st.range(0, 2000) - 1000);
    g_CursorY_5b7878 = ((int32_t)st.range(0, 2000) - 1000);
    g_uColor4_576959 = (uint8_t)st.rand();
    g_ClipLeft_5b6d50 = ((int32_t)st.range(0, 200) - 100);
    g_ClipTop_5b6d54 = ((int32_t)st.range(0, 200) - 100);
    *(int32_t *)&g_pBackBuffer_5fe230 = (int32_t)st.range(0, 2);
    *(int32_t *)&g_BackBufferSurface_5fe234 =
        st.range(0, 1) ? *(int32_t *)&g_pBackBuffer_5fe230 : (int32_t)st.range(3, 5);
    g_544ea0 = (int32_t)st.range(1, 64);
    g_544ea4 = (int32_t)st.range(1, 64);
    st.call<StVoidFn>();
    st.ret(st_we_logn);
}

// 0x00455ce0: __cdecl(void), RET 0 (asm THIS session). Key loop 00455cf3-
// 00455e54 over 0x30..0x39 (EBX, CMP 0x39 JLE): per pressed key the Ctrl
// IsKeyDown branch (00455d0d) picks one of two flag walks over the filter-1
// layer head lists: Ctrl down: [obj+0x48] &= ~MOVSX(g_GroupSelectionMasks
// 0x00558e80 + key*2); if the result's bit0 -> |= mask (00455d45-00455d68);
// Ctrl up: &= 0xfffc (ESI), then if (flags & mask) |= 1 (00455df0-00455e06).
// 00455e5a: 0x48 pressed AND Ctrl -> walk via 0x004578f0/0x00457930 (filter 1),
// flags &= 0xfffe, and [obj+0x154] == g_WE_SelRecord_58a024 -> |= 1
// (00455e88-00455ea4). 00455eb7: 0x1b pressed -> every flags &= 0xfffe.
// 00455eeb: IsKeyDown(Ctrl) == 0 (up) -> 0x57 pressed -> every node |= 1
// (00455f46), then 0x59 pressed -> Y-snap walk over SELECTED nodes: +0x18 = 0
// or g_DefaultWeatherCamY_589a84 (00455fd7), Euler(+0x2c -> +0x50)
// 0x004d3870 + thiscall Rebuild 0x0044f5a0. Ctrl down (else) -> 0x49 pressed
// -> reset-tilt walk: +0x20/+0x28 zeroed, same Euler + Rebuild pair
// (004560a1-004560c3). M145-45 ARMS both (review row 719 half 2; half 1, the
// grp[0x30..0x39] mask range, was fixed by M144-48 below) with the two
// st_we_keypressed pins added; the Ctrl gate draw picks the leg. The old cap
// claimed 0x0044f5a0 "MessageBoxes and heap-builds" - TRUE only for category
// 1/2/3 with value150 != 0 (world_editor.cpp:1339-1381); st_we_objects
// already pins value150 in {1,3,5} (early return at world_editor.cpp:1311,
// before the category read) and collision1ac NULL (dtor slot 0 skipped), so
// the rebuild returns at once and Euler 0x004d3870 (pure obj-buffer math,
// also run by the 0x00456100 commit arms) plus the selected-node writes at
// +0x18/+0x20/+0x28/+0x50.. are compared. flags48 bit0 comes from
// st_we_objects' draw, and the W leg above sets it for every node on the same
// Ctrl-up case -> the Y walk always has selected nodes.
RE_SELFTEST(0x00455ce0, "WorldEditor_UpdateSelectionHotkeys", 250)
{
    CEditorPlacedObject *objs = (CEditorPlacedObject *)st.buf(0, 24 * sizeof(CEditorPlacedObject));
    st_we_objects(st, objs, 24);
    st_we_layers(st, objs, 24, 3, false);
    for (int i = 0; i < 24; ++i)
        objs[i].record154 = (int32_t)st.range(0, 1);
    g_WE_SelRecord_58a024 = (int32_t)st.range(0, 1);
    int16_t *grp = g_GroupSelectionMasks_558e80;
    // M144-48: the body indexes [EBX*2 + 0x558e80] with EBX = key value 0x30..0x39
    // (mask words 0x00558ee0..0x00558ef2, read at 00455d45/00455d5e/00455df8), so the
    // drawn masks are grp[0x30..0x39] - grp[0..9] (0x00558e80..) is never read here
    // (data.c's 2-byte row covers the word AT 0x558e80). Negative int16 masks exercise
    // the MOVSX sign-extension both sides.
    for (int k = 0x30; k <= 0x39; ++k)
        grp[k] = (int16_t)st.rand();

    RE_GLOBAL(uint32_t, 0x005eeffc) = 0;
    st_we_keydown(st, 0x11);                       // Ctrl gate (shared by all branches)
    for (int k = 0x30; k <= 0x39; ++k)
        st_we_keypressed(st, (uint32_t)k);
    st_we_keypressed(st, 0x48);                    // Ctrl+H select-same-model
    st_we_keypressed(st, 0x1b);                    // Esc deselect
    st_we_keypressed(st, 0x57);                    // W select all (Ctrl up branch)
    st_we_keypressed(st, 0x49);                    // M145-45: Ctrl-down reset-tilt leg
    st_we_keypressed(st, 0x59);                    // M145-45: Ctrl-up Y-snap leg
    st.call<StVoidFn>();
}

// ---------------------------------------------------------------------------
// M136n chunk 3 (session 445): the transform trio 0x00456100/0x00456280/
// 0x004565b0, the layer panel pair 0x00456840/0x00456930, 0x00456b60,
// 0x00456c60 and 0x00456fb0.
// The apply functions are __fastcall(ECX = float delta[3], EDX = bCommit),
// RET 0 (00456110/00456114 MOV [ESP+0x18],EDX + MOV EBP,ECX; same shape at
// 00456293-97 and 004565bc-c0). bCommit != 0 calls
// CEditorPlacedObject_RebuildWorldCollisionAndTerrain (same-TU twin, early
// return while obj+0x150 is in {1,3,5}) and raises the nav flag when
// obj+0x150 == 1, which would run WorldNav_BuildAllPairsShortestPaths
// 0x0045ac50 (real nav builder, no fixture) - so every apply test remaps
// value150 1 -> 3 first (the 0x00457fb0 test does the same).
// The snap gate + __ftol chains (grid 0045611c-17d, angle 004562a5-310)
// match the 127i-28 / this-session body fixes; st_we_snapval drives them.
typedef void(__attribute__((fastcall)) *StApplyFn)(float *, int32_t);

static float st_we_snapval(re_st_ctx &st)
{
    switch (st.range(0, 4)) {
    case 0: return 0.0f;                                   // FCOMP C3 -> gate skips
    case 1: return (float)st.range(1, 64) * 0.25f;          // plain snap
    case 2: return (float)((int32_t)st.range(0, 20) - 10);  // 0 or negative
    case 3: {                                              // NaN: unordered -> C3 -> skips
        uint32_t nanb = 0x7fc00000u; float f; memcpy(&f, &nanb, 4); return f;
    }
    default: return 0.000000001f;      // quotient leaves int32: ftol FISTP low dword
    }
}

// 0x00456100: grid-snap gate on x and z only (0045611c/0045614e touch [EBP] and
// [EBP+8], never [EBP+4]), filter-1 layer walk, per selected node (TEST byte
// [ESI+0x48],BL EBX=1 at 004561b0) the sums are FLD/FADD/FSTP into stack dwords
// (004561b5-1d8) and the commit path MOV-copies them to +0x14..0x1c
// (004561de-1f1), else Euler gets the stack temps (00456219-228).
RE_SELFTEST(0x00456100, "WorldEditor_ApplyTranslationToSelected", 300)
{
    float *d = (float *)st.buf(0, 12);
    for (int i = 0; i < 3; ++i)
        d[i] = (float)((int32_t)st.range(0, 4096) - 2048);
    CEditorPlacedObject *objs = (CEditorPlacedObject *)st.buf(1, 24 * sizeof(CEditorPlacedObject));
    st_we_objects(st, objs, 24);
    st_we_layers(st, objs, 24, 3, false);
    for (int i = 0; i < 24; ++i)
        if (objs[i].value150 == 1)
            objs[i].value150 = 3;
    g_bGridSnapEnabled_58a08c = (int32_t)st.range(0, 1);
    g_fGridSnapX_58af68 = st_we_snapval(st);
    g_fGridSnapZ_58af6c = st_we_snapval(st);
    st.call<StApplyFn>(d, (int32_t)st.range(0, 1));
}

// 0x00456280: angle snap (body x87-fixed THIS session). In-place (0x0058be18):
// sums to stack, commit MOV-copies them to +0x20.. (0045637e-91) + Euler +
// 0x0044f5a0, else Euler gets the stack temp (004563b0-3bf). Group mode
// (004563c9-0045652d): zero/unit temps, relPos = +0x14.. minus the centroid
// (00456419/2c/39), Euler local mat (00456443), Euler_TranslatedScaleZXY
// (relPos, delta, unit) 00456458, Mat4_MulAffine into +0x50 (0045646c),
// then +0x80..88 += centroid (FADD/FSTP 00456471-4a7); commit-only: +0x80..
// to +0x14.. (MOV), delta added to the rot in place + three
// FastMath_NormalizeAngleRadians (004564ce-4fe) + Euler + 0x0044f5a0. The
// translation floats are seeded finite (st_we_objects leaves +0x80 fill junk).
RE_SELFTEST(0x00456280, "WorldEditor_ApplyRotationToSelected", 300)
{
    float *d = (float *)st.buf(0, 12);
    for (int i = 0; i < 3; ++i)
        d[i] = (float)((int32_t)st.range(0, 1256) - 628) * 0.01f;   // rad-scale
    CEditorPlacedObject *objs = (CEditorPlacedObject *)st.buf(1, 24 * sizeof(CEditorPlacedObject));
    st_we_objects(st, objs, 24);
    st_we_layers(st, objs, 24, 3, false);
    for (int i = 0; i < 24; ++i) {
        if (objs[i].value150 == 1)
            objs[i].value150 = 3;
        objs[i].m_matTranslationX = (float)((int32_t)st.range(0, 200) - 100);
        objs[i].m_matTranslationY = (float)((int32_t)st.range(0, 200) - 100);
        objs[i].m_matTranslationZ = (float)((int32_t)st.range(0, 200) - 100);
    }
    g_bAngleSnapEnabled_58be3c = (int32_t)st.range(0, 1);
    g_fAngleSnapRadians_58a064 = st_we_snapval(st);
    g_bTransformInPlace_58be18 = (int32_t)st.range(0, 1);
    g_WE_Centroid_58a058[0] = (float)((int32_t)st.range(0, 200) - 100);
    g_fSelectionCentroidY_58a05c = (float)((int32_t)st.range(0, 200) - 100);
    g_fSelectionCentroidZ_58a060 = (float)((int32_t)st.range(0, 200) - 100);
    st.call<StApplyFn>(d, (int32_t)st.range(0, 1));
}

// 0x004565b0: no snap. In-place: FMULs to stack dwords (00456609-2b; x =
// factor*scale, y/z scale*factor - FMUL commutes), commit MOV-copies to
// +0x2c.. (00456631-44) + Euler + 0x0044f5a0, else Euler gets the temps
// (00456663-672). Group mode (0045667c-004567b9): zero temps,
// Euler_TranslatedScaleZXY(relPos, 0, factor) 0045670a, Mat4_MulAffine
// (0045671e), +0x80.. += centroid, commit-only: +0x14 = +0x80 copies,
// scale *= factor in place (0045677c-9b), Euler + 0x0044f5a0 + layer-1 flag.
RE_SELFTEST(0x004565b0, "WorldEditor_ApplyScaleToSelected", 300)
{
    float *d = (float *)st.buf(0, 12);
    for (int i = 0; i < 3; ++i)
        d[i] = (float)((int32_t)st.range(0, 60) - 15) * 0.2f;   // -3.0..9.0, incl 0
    CEditorPlacedObject *objs = (CEditorPlacedObject *)st.buf(1, 24 * sizeof(CEditorPlacedObject));
    st_we_objects(st, objs, 24);
    st_we_layers(st, objs, 24, 3, false);
    for (int i = 0; i < 24; ++i) {
        if (objs[i].value150 == 0 || objs[i].value150 == 1)
            objs[i].value150 = 3;
        objs[i].m_matTranslationX = (float)((int32_t)st.range(0, 200) - 100);
        objs[i].m_matTranslationY = (float)((int32_t)st.range(0, 200) - 100);
        objs[i].m_matTranslationZ = (float)((int32_t)st.range(0, 200) - 100);
    }
    g_bTransformInPlace_58be18 = (int32_t)st.range(0, 1);
    g_WE_Centroid_58a058[0] = (float)((int32_t)st.range(0, 200) - 100);
    g_fSelectionCentroidY_58a05c = (float)((int32_t)st.range(0, 200) - 100);
    g_fSelectionCentroidZ_58a060 = (float)((int32_t)st.range(0, 200) - 100);
    st.call<StApplyFn>(d, (int32_t)st.range(0, 1));
}

// 0x00456840: __cdecl, RET 0. Per layer row THREE g_DrawSprite blits,
// fastcall ECX=x, EDX=y, stack sprite, clip=0x005b3f98, 1 (PUSH 0x1 / PUSH
// 0x5b3f98 / PUSH sprite then CALL [0x005b3a4c], 0045688d-004568a6/004568c1-
// 004568d7/004568f1-00456907). Icons: [0x0054a098] + (g_nActiveLayer != row,
// SETNZ 00456886), 0x54 + !(visible dword at 0x0058ad94/row) and 0x56 +
// !(editable at 0x0058ad98); sprite = g_SpriteBase + idx*0x1c (SHL 3/SUB,
// LEA *4). x = W-0x31 / +0x10 / +0x20 (00456850-0045685b), y = H-0x60 +
// row*0x10. The icon table 0x0054a098 is real .rdata (EBI loop, CMP 0x54a0b0).
RE_SELFTEST(0x00456840, "WorldEditor_RenderLayerControlPanel", 150)
{
    st_we_drawmock(st);                             // st_we_gs logs into buf 7
    g_SpriteBase = (uint8_t *)st.buf(2, 0x1000);    // pointer arithmetic only
    g_WE_ScreenW_58beb4 = (int32_t)st.range(320, 1200);
    g_nScreenHeight_58af54 = (int32_t)st.range(240, 900);
    g_nActiveLayer_58a02c = (int32_t)st.range(0, 7);
    // M145-7 (review TRUE): the icon-index SETZ arms read the whole layer dwords -
    // 004568ac MOV ECX,[EBX-0x4] (layer+0x20 visible) + 004568b3 SETZ AL -> sprite
    // 0x54 + !visible, and 004568dd MOV ECX,[EBX] (layer+0x24 editable) + 004568e3
    // SETZ AL -> 0x56 + !editable (asm THIS session; EBX walks 0x0058ad98 + l*0x50).
    // With (int32_t)st.rand() draws the == 0 test only ever succeeded 1 in 2^32 cases.
    // 0/1 draws arm both SETZ legs and the nonzero legs (1200 cases over 6 rows).
    for (int l = 0; l < 6; ++l) {
        ST_LAYER(l).visible = (int32_t)st.range(0, 1);
        ST_LAYER(l).editable = (int32_t)st.range(0, 1);
    }
    st.call<StVoidFn>();
    st.ret(st_we_logn);                             // 18 sprite blits logged
}

// 0x00456930: __cdecl, RET 0. Panel hit box (00456948-00456962): x >= W-0x31,
// H-0x60 <= y < H; else RET at once. Hit: Cursor_SetActiveCursor(1) (0045696d)
// + [0x0058a014]=1 + WasKeyPressed(1,1) gate (00456983). row=(y-top+15)>>4,
// col=(x-left+15)>>4 (CDQ/AND 0xf/SAR 4, 00456990-004569af). col 0
// (00456ae7): IsKeyDown 0x11 -> MoveOrCopySelectedToLayer(row,0) (00456afb),
// else 0x10 -> (row,1) (00456b24), else g_nActiveLayer = row (00456b36);
// col 1 (00456a51): ^=1 visible (0x0058ad94) then filter-4 walk, every node
// +0x48 &= 0xfffe (00456a9f); col 2 (004569c9): ^=1 editable (0x0058ad98),
// filter-3 walk (00456a09); every exit sets [0x0058a078] = NULL.
// MoveOrCopy (0x00457a80) is self-tested above; the free lists it needs come
// from st_we_layers(withFree = true). Cursor_SetActiveCursor(1) takes the
// fast path (session 443 note: cursor already current + 0x005b1230 == 0).
RE_SELFTEST(0x00456930, "WorldEditor_HandleLayerControlPanelClick", 300)
{
    CEditorPlacedObject *objs = (CEditorPlacedObject *)st.buf(0, 24 * sizeof(CEditorPlacedObject));
    st_we_objects(st, objs, 24);
    st_we_layers(st, objs, 24, 3, true);
    RE_GLOBAL(uint32_t, 0x005eeffc) = 0;
    st_we_keydown(st, 0x11);                        // Ctrl (IsKeyDown raw bit)
    st_we_keydown(st, 0x10);                        // Shift
    st_we_keypressed(st, 1);                        // left click edge
    g_nCursorActive_5b1a84 = 1;
    g_bManagerSpriteSet_5b1230 = 0;
    g_WE_ScreenW_58beb4 = (int32_t)st.range(320, 1200);
    g_nScreenHeight_58af54 = (int32_t)st.range(240, 900);
    int left = g_WE_ScreenW_58beb4 - 0x31;
    int top = g_nScreenHeight_58af54 - 0x60;
    g_CursorX_5b7874 = left + ((int32_t)st.range(0, 88) - 8);    // col 0..5 and a miss
    g_CursorY_5b7878 = top + ((int32_t)st.range(0, 120) - 8);   // row 0..5 and a miss
    g_WE_Abort_58a014 = (int32_t)st.rand();
    g_pLastClickedObject_58a078 = (CEditorPlacedObject *)(uintptr_t)st.rand();
    g_nActiveLayer_58a02c = (int32_t)st.range(0, 7);
    st.call<StVoidFn>();
}

// 0x00456b60: __cdecl, RET 0. Gate [0x0058ad58] (00456b65); CMP tool,0xb /
// JA tail (00456b72); byte table 0x00456c48 + jump table 0x00456c34:
// tools 2/3 -> delta floats 0x0058a0a0..a8 = 0 then ApplyTranslation(ECX =
// 0x0058a0a0, EDX = 1) and clear+RET (00456bb7-c1); 4/5/6 -> 0 + Apply-
// Rotation (00456bea); 7..11 -> 1.0f (0x3f800000 MOVs) + ApplyScale and fall
// through to the flag clear (caseD_0, 00456c27); tools 0/1/>11 skip straight
// to the clear. The trio's commit path hits 0x0044f5a0 (early return, +0x150
// pinned) and NEVER 0x0045ac50.
RE_SELFTEST(0x00456b60, "WorldEditor_CancelActiveTransformDrag", 250)
{
    CEditorPlacedObject *objs = (CEditorPlacedObject *)st.buf(0, 24 * sizeof(CEditorPlacedObject));
    st_we_objects(st, objs, 24);
    st_we_layers(st, objs, 24, 3, false);
    for (int i = 0; i < 24; ++i) {
        if (objs[i].value150 == 1)
            objs[i].value150 = 3;
        objs[i].m_matTranslationX = (float)((int32_t)st.range(0, 200) - 100);
        objs[i].m_matTranslationY = (float)((int32_t)st.range(0, 200) - 100);
        objs[i].m_matTranslationZ = (float)((int32_t)st.range(0, 200) - 100);
    }
    g_bTransformDragActive_58ad58 = (int32_t)st.range(0, 1);
    g_nActiveEditorTool_589c98 = (int32_t)st.range(0, 13);
    g_bGridSnapEnabled_58a08c = (int32_t)st.range(0, 1);
    g_fGridSnapX_58af68 = st_we_snapval(st);
    g_fGridSnapZ_58af6c = st_we_snapval(st);
    g_bAngleSnapEnabled_58be3c = (int32_t)st.range(0, 1);
    g_fAngleSnapRadians_58a064 = st_we_snapval(st);
    g_bTransformInPlace_58be18 = (int32_t)st.range(0, 1);
    g_WE_Centroid_58a058[0] = (float)((int32_t)st.range(0, 200) - 100);
    g_fSelectionCentroidY_58a05c = (float)((int32_t)st.range(0, 200) - 100);
    g_fSelectionCentroidZ_58a060 = (float)((int32_t)st.range(0, 200) - 100);
    st.call<StVoidFn>();
}

// 0x00456c60: __cdecl, RET 0. Three hit regions (EDX=cursorX from 00456c60,
// EAX=cursorY): tool strip x < 0x10 && 0 <= y < 0xc0 (00456c6f-00456c86) ->
// Cursor_SetActiveCursor(1) + [0x0058a014]=1 + WasKeyPressed(1,1) (00456ca7);
// newTool=(y+15)>>4 (00456cb4-00456cc6); if newTool != [0x00589c98]: drag-
// active switch SAME shape as 0x00456b60 but with break (tables 0x00456f88/
// 0x00456f9c), then [0x00589c98]=newTool, [0x00589c60]=0, filter-2 deselect
// walks AND 0xfffd (00456db7), [0x00589e38]=0, [0x0058a078]=0; new tool 0 ->
// a second filter-2 walk AND 0xfffe (00456e47). Color button x < 0x40 &&
// H-0x1d <= y < H-0x0e (00456e97-00456ea8) -> CEditorListBoxModal_Open with
// g_apszColorNames_549fe8, [0x0058a0b8] team, 0x54a4a4, H-0x78 (00456ed2-
// 00456ef9); Model button x < 0x7c && H-0x0e <= y < H (00456f08-00456f17) ->
// Open with g_apszModelNames_58bc80, [0x0058a024], 0x54a494, H-0xd8. Open is
// self-tested (0x00457540): it counts the pointer table against NULL without
// reading any string, so the zeroed .data name table is safe.
RE_SELFTEST(0x00456c60, "WorldEditor_HandleToolbarAndButtonClicks", 300)
{
    CEditorPlacedObject *objs = (CEditorPlacedObject *)st.buf(0, 24 * sizeof(CEditorPlacedObject));
    st_we_objects(st, objs, 24);
    st_we_layers(st, objs, 24, 3, false);
    for (int i = 0; i < 24; ++i) {
        if (objs[i].value150 == 1)
            objs[i].value150 = 3;
        objs[i].m_matTranslationX = (float)((int32_t)st.range(0, 200) - 100);
        objs[i].m_matTranslationY = (float)((int32_t)st.range(0, 200) - 100);
        objs[i].m_matTranslationZ = (float)((int32_t)st.range(0, 200) - 100);
    }
    RE_GLOBAL(uint32_t, 0x005eeffc) = 0;
    st_we_keypressed(st, 1);                        // left click (no IsKeyDown here)
    g_nCursorActive_5b1a84 = 1;
    g_bManagerSpriteSet_5b1230 = 0;
    g_nScreenHeight_58af54 = (int32_t)st.range(240, 900);
    int H = g_nScreenHeight_58af54;
    uint32_t region = st.range(0, 3);
    if (region == 0) {                              // tool strip (misses too)
        g_CursorX_5b7874 = (int32_t)st.range(0, 16);
        g_CursorY_5b7878 = ((int32_t)st.range(0, 208) - 8);
    } else if (region == 1) {                       // Color button band
        g_CursorX_5b7874 = (int32_t)st.range(0, 70);
        g_CursorY_5b7878 = H - 0x1d + ((int32_t)st.range(0, 24) - 4);
    } else if (region == 2) {                       // Model button band
        g_CursorX_5b7874 = (int32_t)st.range(0, 0x80);
        g_CursorY_5b7878 = H - 0x0e + ((int32_t)st.range(0, 10) - 4);
    } else {                                        // full miss
        g_CursorX_5b7874 = (int32_t)st.range(0, 1200);
        g_CursorY_5b7878 = (int32_t)st.range(0, 900);
    }
    g_nActiveEditorTool_589c98 = (int32_t)st.range(0, 13);
    g_bTransformDragActive_58ad58 = (int32_t)st.range(0, 1);
    g_bGridSnapEnabled_58a08c = (int32_t)st.range(0, 1);
    g_fGridSnapX_58af68 = st_we_snapval(st);
    g_fGridSnapZ_58af6c = st_we_snapval(st);
    g_bAngleSnapEnabled_58be3c = (int32_t)st.range(0, 1);
    g_fAngleSnapRadians_58a064 = st_we_snapval(st);
    g_bTransformInPlace_58be18 = (int32_t)st.range(0, 1);
    g_WE_Centroid_58a058[0] = (float)((int32_t)st.range(0, 200) - 100);
    g_fSelectionCentroidY_58a05c = (float)((int32_t)st.range(0, 200) - 100);
    g_fSelectionCentroidZ_58a060 = (float)((int32_t)st.range(0, 200) - 100);
    g_WE_SelTeam_58a0b8 = (uint32_t)st.range(0, 40);
    g_WE_SelRecord_58a024 = (int32_t)st.range(0, 20);
    g_bIsRubberBandSelecting_589c60 = (int32_t)st.rand();
    g_bSingleObjectInspected_589e38 = (int32_t)st.rand();
    g_WE_Abort_58a014 = (int32_t)st.rand();
    g_pLastClickedObject_58a078 = (CEditorPlacedObject *)(uintptr_t)st.rand();
    st.call<StVoidFn>();
}

// 0x00456fb0: __fastcall(ECX=self), RET 0. Draw2D_FillRect(x+1, y+1, w-2,
// h-2, byte [0x00576958], 0x005b3f98) at 00456fba-00456fd6 and Draw2D_Outline-
// Rect(x, y, w, h, byte [0x00576959], 0x005b3f98) at 00456fe0-00456ff4 - both
// sink into the mocked h/v line slots (st_we_mocks, see 0x00455c40); then
// CBitmapFont_MeasureStringWidth(4, +0x04) (00456ff9-00457001, st_we_fonts
// seeds the font 4 widths; the string bytes come from the st.buf pool) and
// the title at x + trunc(w/2) - trunc(tw/2), y+2 through the mocked text slot
// (00457011-00457038, CDQ/SAR 1 truncation = C /). Row loop 00457049-00457096
// while row < [ESI+0x1c]: idx = [ESI+0x24] + row, break at CMP [ESI+0x30]
// (JGE), colour = idx == [ESI+0x20] ? [0x0057695f] : [0x0057695c], text =
// [[ESI]+idx*4] at (x+2, y + row*0xa + 0x10). scrollTop stays <= items so
// the table read is in-bounds.
typedef void(__attribute__((fastcall)) *StLbRenderFn)(CEditorListBoxModal *);
RE_SELFTEST(0x00456fb0, "CEditorListBoxModal_Render", 250)
{
    st_we_mocks(st);
    st_we_fonts(st);
    CEditorListBoxModal *m = (CEditorListBoxModal *)st.buf(0, sizeof(CEditorListBoxModal));
    st.fill(m, sizeof *m);
    char *pool = (char *)st.buf(3, 13 * 0x40);
    const char **items = (const char **)st.buf(2, 16 * 4);
    int k = (int)st.range(0, 12);
    for (int i = 0; i < 16; ++i) {
        if (i < k) {
            items[i] = pool + i * 0x40;
            st_we_text_fill(st, (char *)items[i], 0x3f);
        } else {
            items[i] = NULL;
        }
    }
    char *title = pool + 12 * 0x40;
    st_we_text_fill(st, title, 0x3f);
    m->m_ppItems = items;
    m->m_pszTitle = title;
    m->m_nX = (int32_t)st.range(0, 800);
    m->m_nY = (int32_t)st.range(0, 600);
    m->m_nWidth = (int32_t)st.range(0, 120) - 20;
    m->m_nHeight = (int32_t)st.range(0, 60) - 20;
    m->m_nVisibleRows = ((int32_t)st.range(0, 8) - 1);
    m->m_nSelectedIndex = ((int32_t)st.range(0, 14) - 1);
    m->m_nTotalItems = k;    // break at 00457053 bounds the table read
    m->m_nScrollTopIndex = (int32_t)st.range(0, (uint32_t)k + 2);
    g_uAlertColorLo_576958 = (uint8_t)st.rand();
    g_uColor4_576959 = (uint8_t)st.rand();
    g_uColor5_57695f = (uint8_t)st.rand();
    g_uColor_57695c = (uint8_t)st.rand();
    st.call<StLbRenderFn>(m);
    st.ret(st_we_logn);
}

// Descriptors 0..16 (g_aEditorModelDescriptors_58a0d8, stride 0x20) pinned with a NULL
// m_ppLoadedModelTable (+0x0c) so the 0x00457390 arm TEST EAX,[ESI+0xc] / JZ 004574aa
// skips both the LoadModel 0x004cc540 call (00457495) and the FatalErrorBox 0x00425cb0
// call (004574a2) - then ppModelPtr = &desc->m_pDefaultModel ([ESI] at 004574b7).
static void st_we_descs(void)
{
    for (int i = 0; i <= 16; ++i) {
        CEditorModelDescriptor *d = &g_aEditorModelDescriptors_58a0d8[i];
        d->m_ppLoadedModelTable = NULL;
        d->m_pDefaultModel = (void *)(uintptr_t)(0x00330000u + (uint32_t)i * 4u);
    }
}

// 0x00457390: __fastcall(CEditorListBoxModal *self), RET 0. type (+0x2c) == 0:
// g_WE_SelRecord_58a024 = sel (+0x20, 00457426), filter-1 layer walk through
// 0x00457980, each object with TEST byte [obj+0x48],1 gets obj+0xe0 = the desc model
// pointer and obj+0x154 = SelRecord (004574b7-004574c9). type == 1: SelTeam + obj+0x44
// (004573de-004573e4). Any type ends with +0x28 = 0, 0x00589ce8 = 0, 0x0058a078 = 0
// (00457511-0045751f); other types skip the walks (004573a5 JNZ).
typedef void(__attribute__((fastcall)) *StLbConfirmFn)(CEditorListBoxModal *);
RE_SELFTEST(0x00457390, "CEditorListBoxModal_ConfirmSelection", 250)
{
    CEditorListBoxModal *m = (CEditorListBoxModal *)st.buf(0, sizeof(CEditorListBoxModal));
    st.fill(m, sizeof *m);
    CEditorPlacedObject *objs = (CEditorPlacedObject *)st.buf(1, 24 * sizeof(CEditorPlacedObject));
    st_we_objects(st, objs, 24);
    st_we_layers(st, objs, 24, 3, false);           // heads + visible/editable + next chains
    st_we_descs();
    m->m_nDialogType = (int32_t)st.range(0, 2);
    m->m_nSelectedIndex = (int32_t)st.range(0, 15); // desc index <= 15 (SHL 5 at 00457464)
    int32_t saveRec = g_WE_SelRecord_58a024;
    uint32_t saveTeam = g_WE_SelTeam_58a0b8;
    int32_t saveModal = g_bModalDialogActive_589ce8;
    CEditorPlacedObject *saveClicked = g_pLastClickedObject_58a078;
    st.call<StLbConfirmFn>(m);
    g_WE_SelRecord_58a024 = saveRec;
    g_WE_SelTeam_58a0b8 = saveTeam;
    g_bModalDialogActive_589ce8 = saveModal;
    g_pLastClickedObject_58a078 = saveClicked;
}

// 0x004570a0: __fastcall(CEditorListBoxModal *self), RET 0. Buffered-key nav loop
// (count 0x00589cec reloaded at 00457238, array 0x00589cf0, switch ADD key,-0x121 /
// CMP 7 / JA default at 004570d4-004570e2: keys 0x121..0x128, 0x125/0x127 no-op),
// then the count is zeroed (00457259); WasKeyPressed(0x0d,1) -> 0x00457390 (0045726a),
// 0x1b/0x02 close (0045727f-004572ab); mouse list-area walk 004572ad-00457359
// (x in [X,X+W), y in [Y+0x10,Y+0x10+10*vis), relRow = (y-Y-0x10)/10 via the 0x66666667
// signed-10 idiom, scroll +-1 every 8th frame (TEST AL,7 at 00457309) at first/last
// row, sel = scrollTop+relRow clamped to total-1, LMB -> 0x00457390). The nested
// ConfirmSelection runs the ORIGINAL 0x00457390 on both sides (no hooks in self-test
// mode), so layers/objects/descriptors are fixture-pinned for it too. Down (0x128)
// gates on items[sel+1] != NULL (00457132): entries >= total are NULL and the initial
// sel <= total, so table index <= 16 < 17. Cursor_SetActiveCursor(1) (004570ae) takes
// the fast path (g_nCursorActive_5b1a84 = 1 + g_bManagerSpriteSet_5b1230 = 0).
typedef void(__attribute__((fastcall)) *StLbUpdateFn)(CEditorListBoxModal *);
RE_SELFTEST(0x004570a0, "CEditorListBoxModal_UpdateInput", 300)
{
    CEditorListBoxModal *m = (CEditorListBoxModal *)st.buf(0, sizeof(CEditorListBoxModal));
    st.fill(m, sizeof *m);
    CEditorPlacedObject *objs = (CEditorPlacedObject *)st.buf(1, 24 * sizeof(CEditorPlacedObject));
    st_we_objects(st, objs, 24);
    st_we_layers(st, objs, 24, 3, false);
    st_we_descs();
    int total = (int)st.range(1, 15);              // End (0x123) writes total-1 >= 0
    const char **items = (const char **)st.buf(2, 17 * 4);
    for (int i = 0; i < 17; ++i)
        items[i] = i < total ? (const char *)(uintptr_t)(0x00340000u + (uint32_t)i) : NULL;
    m->m_ppItems = items;
    m->m_nX = (int32_t)st.range(0, 500);
    m->m_nY = (int32_t)st.range(0, 400);
    m->m_nWidth = (int32_t)st.range(0, 200) + 4;
    m->m_nVisibleRows = (int32_t)st.range(0, 8);
    m->m_nSelectedIndex = (int32_t)st.range(0, (uint32_t)total);
    m->m_nScrollTopIndex = (int32_t)st.range(0, (uint32_t)total + 3);
    m->m_nTotalItems = total;
    m->m_nDialogType = (int32_t)st.range(0, 2);
    int cnt = (int)st.range(0, 4);
    static const int32_t keyPool[9] = { 0x121, 0x122, 0x123, 0x124, 0x125,
                                        0x126, 0x127, 0x128, 0x41 };
    int32_t saveKeys = g_nBufferedKeysCount_589cec;
    g_nBufferedKeysCount_589cec = cnt;
    for (int i = 0; i < cnt; ++i)
        g_anBufferedKeys_589cf0[i] = keyPool[st.range(0, 8)];
    RE_GLOBAL(uint32_t, 0x005eeffc) = 0;
    st_we_keypressed(st, 0x0d);                    // Enter -> ConfirmSelection
    st_we_keypressed(st, 0x1b);                    // Esc -> close
    st_we_keypressed(st, 0x02);                    // right button -> close
    st_we_keypressed(st, 0x01);                    // LMB in area -> ConfirmSelection
    g_nCursorActive_5b1a84 = 1;
    g_bManagerSpriteSet_5b1230 = 0;
    g_uEditorFrameCounter_589c88 = (uint8_t)st.rand();
    int32_t mx, my;
    if (st.range(0, 1)) {                          // half the cases inside the list area
        mx = m->m_nX + (int32_t)st.range(0, (uint32_t)m->m_nWidth + 2u) - 1;
        my = m->m_nY + 0x10 + (int32_t)st.range(0, (uint32_t)m->m_nVisibleRows * 10u + 4u) - 2;
    } else {
        mx = m->m_nX - (int32_t)st.range(0, 20) - 1;
        my = m->m_nY + (int32_t)st.range(0, 40);
    }
    int32_t saveX = g_CursorX_5b7874, saveY = g_CursorY_5b7878;
    int32_t saveRec = g_WE_SelRecord_58a024;
    uint32_t saveTeam = g_WE_SelTeam_58a0b8;
    int32_t saveModal = g_bModalDialogActive_589ce8;
    CEditorPlacedObject *saveClicked = g_pLastClickedObject_58a078;
    g_CursorX_5b7874 = mx;
    g_CursorY_5b7878 = my;
    st.call<StLbUpdateFn>(m);
    g_CursorX_5b7874 = saveX;
    g_CursorY_5b7878 = saveY;
    g_nBufferedKeysCount_589cec = saveKeys;
    g_WE_SelRecord_58a024 = saveRec;
    g_WE_SelTeam_58a0b8 = saveTeam;
    g_bModalDialogActive_589ce8 = saveModal;
    g_pLastClickedObject_58a078 = saveClicked;
}
