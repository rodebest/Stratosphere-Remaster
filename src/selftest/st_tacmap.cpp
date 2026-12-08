// Differential self-tests for the tactical map screen / sub-menu popup
// (src/game/tacmap.cpp). See src/core/selftest.h. T10 chunk 3 (session 125).
#include "../core/selftest.h"
#include "../data/globals.h"   // session 534: the SubMenuPopup cluster pins
                               // g_pBackBuffer_5fe230 etc.

typedef void (__attribute__((thiscall)) *SubMenuMap_t)(void *);
// 0x0050bdf0: thiscall(self), RET 0 (c3 at 0x0050be42). EAX = [self+0x08]
// (0x0050bdf0); SUB 0x12 / JZ 0x0050be16 -> the 0x12 switch; else SUB 2 /
// JNZ 0x0050be42 -> i.e. [self+0x08] == 0x14 runs the 0x14 switch, any other
// mode returns with NO write. 0x14 switch (0x0050bdfd-0x0050be05):
// sel = [self+0x10], JA (unsigned) for sel > 3 skips; JMP [sel*4 + 0x0050be44],
// table bytes read this session: 0->0x0050be39 (exitCode 1), 1->0x0050be0c
// (2), 2->0x0050be3e (0), 3->0x0050be11 (3). 0x12 switch (0x0050be16-
// 0x0050be1e): sel > 6 JA skips; JMP [sel*4 + 0x0050be54]: 0->5 (0x0050be25),
// 1->4, 2->7, 3->6, 4->1 (0x0050be39), 5->0 and 6->0 (0x0050be3e). Negative
// sel are huge unsigned -> JA skips both tables. exitCode is BYTE [self+0x22]
// (tacmap.h:47); reads up to [self+0x13], buffer 0x28.
RE_SELFTEST(0x0050bdf0, "CSubMenuPopup_MapSelectionToActionID", 300)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x28);
    st.fill(self, 0x28);
    int m = (int)st.range(0, 2);            // 1/3 each: 0x12, 0x14, other mode
    *(int32_t *)(self + 0x08) = m == 0 ? 0x12 : m == 1 ? 0x14 : (int32_t)st.rand();
    int s = (int)st.range(0, 2);            // in-table sel or wild value
    *(int32_t *)(self + 0x10) = s == 0 ? (int32_t)st.range(0, 8) : (int32_t)st.rand();
    st.call<SubMenuMap_t>(self);
}

// RE_SELFTEST_SKIP(0x0050cae0): CTacticalMapScreen_LoadWorldMapBackground - loads
// the world bitmap via SpriteSheet_Load3 0x00502f80 (archive 0x005ba198, heap +
// DDRAW surface), frees/allocates spawnPoints (0x00523220 / 0x00523420 PUSH 0x320,
// NO NULL check, pointer lands in compared self+0x1a0/0x1a4 - heap Q63 class) and
// calls SpawnPoints_Fill 0x00459a30 over the live LEVEL_TBL_56d670 entry. M138i
// audited the signedness sites against this session's asm.py dump instead:
// g_nScreenWidth_5b75e0 / g_nScreenHeight_5b7834 are int16_t (globals.h:2880/
// 2885), matching MOVSX 0x0050cc12 / 0x0050cc34 -> FILD (C (int32_t) cast), and
// the camera seeds at 0x0050cce1/0x0050ccf2 are 16-bit SAR CX,0x1 ==
// (int16_t)(g_nScreenWidth_5b75e0 >> 1) (promoted-int shift truncates the same)
// - asmc-ok.

// ---------------------------------------------------------------------------
// T10 chunk 4 (session 126): 0x0050daa0 / 0x0050df00 / 0x0050e040.
// ---------------------------------------------------------------------------

typedef void (__attribute__((thiscall)) *WorldToMap_t)(
    void *, float, float, int32_t *, int32_t *);
// 0x0050daa0 (asm this session): thiscall ECX=self; stack args float worldX
// [ESP+0x10], worldZ [ESP+0x14], int32 outX [ESP+0x18], int32 outY [ESP+0x1c]
// after PUSH ECX/ESI/EDI (0x0050daa0/daa4), RET 0x10 (0x0050db32).
// EAX = [ESI+0x50] worldId (0x0050daa5); SHL 3/SUB (0x0050daaa-ad) + SHL2 in
// the MOVSX operands: WORD [0x00558648] (x, 0x0050daaf) and [0x0055864a]
// (y, 0x0050daf4) at worldId*28 - a table inside the exe image, identical
// bytes on both sides. x (0x0050dabb..0x0050dae8): iOriginX = __ftol (CALL
// 0x005283d0 at 0x0050dac5) of FILD word FMUL [ESI+0x9c]; iWorldX = __ftol
// (0x0050dad3) of FLD [ESI+0x5c] * [ESP+0x10]; *outX = iWorldX - iOriginX
// (SUB EAX,EDI 0x0050dae2) + [ESI+0x338] SAR 1 (0x0050dae4).
// y (0x0050db00..0x0050db2d): word [0x0055864a] FMUL [ESI+0xa0] -> ftol
// (EDI 0x0050db16); FLD [ESI+0x60] * [ESP+0x14] -> ftol; *outY = iOriginZ -
// iWorldZ (SUB EDI,EAX 0x0050db21) + [ESI+0x33c] SAR 1.
// worldId 0..255 keeps worldId*28 inside the table region; |floats| < 4096
// keeps every |product| < 2^31, so neither side hits __ftol out-of-range UB.
RE_SELFTEST(0x0050daa0, "CTacticalMapScreen_WorldToMapPixelCoords", 300)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x340);   // last read [ESI+0x33c/0x33f]
    st.fill(self, 0x340);
    *(int32_t *)(self + 0x50) = (int32_t)st.range(0, 255);       // worldId
    float r1 = (float)(int32_t)((int32_t)st.range(0, 8191) - 4096)
             + (float)(st.rand() & 0xffffu) * (1.0f / 65536.0f);
    float r2 = (float)(int32_t)((int32_t)st.range(0, 8191) - 4096)
             + (float)(st.rand() & 0xffffu) * (1.0f / 65536.0f);
    float r3 = (float)(int32_t)((int32_t)st.range(0, 8191) - 4096)
             + (float)(st.rand() & 0xffffu) * (1.0f / 65536.0f);
    float r4 = (float)(int32_t)((int32_t)st.range(0, 8191) - 4096)
             + (float)(st.rand() & 0xffffu) * (1.0f / 65536.0f);
    float wx = (float)(int32_t)((int32_t)st.range(0, 8191) - 4096)
             + (float)(st.rand() & 0xffffu) * (1.0f / 65536.0f);
    float wz = (float)(int32_t)((int32_t)st.range(0, 8191) - 4096)
             + (float)(st.rand() & 0xffffu) * (1.0f / 65536.0f);
    *(float *)(self + 0x5c) = r1;    // FLD 0x0050daca
    *(float *)(self + 0x60) = r2;    // FLD 0x0050db0f
    *(float *)(self + 0x9c) = r3;    // FMUL 0x0050dabf
    *(float *)(self + 0xa0) = r4;    // FMUL 0x0050db04
    int32_t outX = 0, outY = 0;
    st.call<WorldToMap_t>(self, wx, wz, &outX, &outY);
    st.ret(outX);                    // local vars live in both sides' frames
    st.ret(outY);
}

typedef void (__attribute__((stdcall)) *CircleOutline_t)(
    uint8_t *, int32_t, int32_t, int32_t, int32_t);
// 0x0050df00: __stdcall(buffer, pitch, cx, cy, radius), RET 0x14 (0x0050e037).
// After SUB ESP,0x18 + PUSH EBX/EBP/ESI (0x0050df00..df05) the args sit at
// [ESP+0x28]=buffer +0x2c=pitch +0x30=cx +0x34=cy +0x38=radius; after the
// PUSH EDI at 0x0050df2c every ESP-relative arg shifts +4. 0x0050df06 loads
// [ESP+0x38]=radius into ESI (= y), 0x0050df0c [ESP+0x2c]=pitch into EBX;
// 0x0050df28 loads [ESP+0x34] BEFORE the PUSH EDI, so EAX = cy: EDI =
// (cy+r)*pitch (0x0050df2f/df3b), rowY2 slot = (cy-r)*pitch (0x0050df34..
// df43/df5d), and 0x0050df45 loads the same spelling AFTER the push, so the
// loop's EAX = cx (columns). rowDown [ESP+0x14] and rowUp [ESP+0x3c] (arg5
// slot) start at cy*pitch (ECX = IMUL(cy,pitch) at 0x0050df38, stored
// 0x0050df49/df4d). Eight writes per iteration at (rowY2, rowY1, rowUp,
// rowDown) x (cx +/- x | y) (0x0050df6c..dfbd), then INC EDX (x), rowDown +=
// pitch, rowUp += -pitch (slot [ESP+0x20]), e += 1 - 2x (slots [ESP+0x1c]/
// [ESP+0x18]), branch on CMP EBX,EBP / JA 0x0050e028 (UNSIGNED (uint32_t)e <=
// (uint32_t)k, A946e; the buffer + exit flags are identical either way at the
// radius-0 e=-1 iteration, so this test does not discriminate that flip):
// EDI -= pitch (0x0050e006), rowY2 += pitch (SUB EBP,EBX with EBX=[+0x20]
// = -pitch, 0x0050e00c), twoY -= 2, DEC ESI, k -= twoY (0x0050e01e). Back
// edge JLE 0x0050df63 (x <= y). All integer; no globals written.
// Inputs: cx >= radius keeps the cx-y column terms >= 0; cy >= radius keeps
// the (cy-r)*pitch rows >= 0; max index (cy+r)*pitch + cx + y <=
// (2r+1)*pitch + 2r = 312 < 512.
RE_SELFTEST(0x0050df00, "RasterizeCircleOutlineMask", 300)
{
    uint8_t *buf = (uint8_t *)st.buf(0, 512);
    st.fill(buf, 512);
    int32_t radius = (int32_t)st.range(0, 16);
    int32_t pitch = (int32_t)st.range(1, 8);
    int32_t cx = radius + (int32_t)st.range(0, 4);
    int32_t cy = radius + (int32_t)st.range(0, 4);
    st.call<CircleOutline_t>(buf, pitch, cx, cy, radius);
}

typedef void (__attribute__((stdcall)) *CircleFill_t)(
    uint8_t *, int32_t, int32_t, int32_t, int32_t, int32_t);
// 0x0050e040: __stdcall(buffer, width, height, cx, cy, radius), RET 0x18
// (0x0050e107). No SUB ESP; after the four PUSHes 0x0050e048..e04f the args
// sit at [ESP+0x14]=buffer +0x18=width +0x1c=height +0x20=cx +0x24=cy
// +0x28=radius; the prologue loads at [ESP+0x10]/[ESP+0x18] BEFORE the
// pushes = cx and radius. Clamps straight from the asm: minX =
// max(cx-radius,0): the SUB EBP,ECX at 0x0050e04d sets SF, the PUSH EDI at
// e04f does not touch flags, JNS e050/XOR e052 clamp it (the Session-126
// note that JNS tests SF AT ENTRY was a misread of this prologue; fixed
// with A946e in session 529), maxX = min(cx+radius, width) (0x0050e058..
// e05f), maxY = min(cy+radius, height) (0x0050e069..e070), minY =
// max(cy-radius, 0) (0x0050e072..e076), return when minY > maxY (0x0050e078/7a).
// Per row (counter maxY-minY+1 at [ESP+0x20], loop 0x0050e0f2..e101): left
// scan from minX for first nonzero (0x0050e0a6..e0bd), right scan from maxX
// for last nonzero (0x0050e0c3..e0d3), then fill [left,right) with 1 via
// REP STOSD 0x01010101 + REP STOSB tail (0x0050e0df..e0f0) - exact byte
// count, no overshoot. NOTE the first scan reads row[minX] unconditionally
// (0x0050e0a6), even when minX >= maxX.
// Bounds: cx in 0..width so minX = max(cx-radius,0) <= width; the right scan
// reads row[maxX] with maxX == width (one past the row) and the left scan
// starts at row[minX] (0x0050e0a6), max read index = height*width + width;
// buffer = (height+1)*width + 1 = 625 <= 1024 bytes. Writes stay in
// [minX, maxX) per row. cy in -4..height+4 exercises minY/maxY clamping and
// the minY > maxY early return (negative products only ever go through
// CMP/branch, never an address).
RE_SELFTEST(0x0050e040, "FillRasterizedCircleInteriorMask", 300)
{
    uint8_t *buf = (uint8_t *)st.buf(0, 1024);
    int32_t width = (int32_t)st.range(1, 24);
    int32_t height = (int32_t)st.range(1, 24);
    st.fill(buf, (size_t)((height + 1) * width + 1));
    int32_t radius = (int32_t)st.range(0, 12);
    int32_t cy = (int32_t)((int32_t)st.range(0, ((uint32_t)height + 4u) + 4u) - 4);
    // cx was pinned to 0 in session 126 (both a clamped cx-radius and the
    // buggy minX = cx gave 0); now random 0..width so the clamp discriminates.
    int32_t cx = (int32_t)st.range(0, (uint32_t)width);
    st.call<CircleFill_t>(buf, width, height, cx, cy, radius);
}

// ---------------------------------------------------------------------------
// M136v chunk (session 534): the three scalar-deleting dtors at 0x0050b320/
// 0x0050b340/0x0050b360 and the CSubMenuPopup cluster (Construct 0x0050b520,
// UpdateAndRender 0x0050b6a0, DimScreenAndInitTransition 0x0050b800,
// StepOpenTransition 0x0050bad0, RenderMenuItems 0x0050bd50).
// ---------------------------------------------------------------------------

// The three dtors are the same 10-instruction shape (pack asm THIS session,
// 0050b320..b33b / 0050b340..b35b / 0050b360..b37b): PUSH ESI / MOV ESI,ECX;
// CALL <class>_Destruct (0x00509650 / 0x004e9f10 / 0x00508f60); TEST byte
// [E+0x4],1 -> PUSH ESI; CALL 0x00523220 (Mem_Free); ADD ESP,4; MOV EAX,ESI
// (0050b338/b358/b378); POP ESI; RET 4. Ladder from CFontManager_
// ScalarDeletingDtor (st_d3dapp.cpp:6762, pattern followed verbatim): arm 1
// frees a real SmartHeap block (flag &1) and proves the free with a
// same-size realloc probe; arms 0/2/3 keep flag bit 0 clear (flag 0/0x100/2)
// on a zeroed st.buf so the Destruct writes stay in the compared buffer.
// A ZEROED object must survive the wrapped Destruct - the wrappers only run
// whatever the Destruct of their class does; CMainMenuButton_Destruct
// 0x00509650 (fn.py THIS session: zeroes +0x01..+0x04/+0x14, conditional free
// of [this+0x1c], then CALL 0x005038f0/0x00502f30 sub-object dtors),
// MenuEngine_Destruct 0x004e9f10 (CALL 0x004ea400, 12x 0x005038f0 thunks,
// 10x 0x00502f30) and CMainMenuBackground_Destruct 0x00508f60 (2x 0x00503500,
// 2x 0x005038f0, 2x 0x00502f30) - all safe on zeroed memory only insofar as
// those sub-dtors NULL-guard; the PASS of all 16 cases (no fault, no
// uninit) on all three rungs IS that evidence.
#define ST_TCM_MALLOC ((void *(*)(uint32_t))(uintptr_t)0x005230f0) // crt_malloc thunk (st_vfs.cpp:393)
#define ST_TCM_FREE   ((void (*)(void *))(uintptr_t)0x00523220)    // Mem_Free

typedef void *(__attribute__((thiscall)) *DtorWrapperFn_t)(void *, uint32_t);
static void scalar_dtor_ladder(re_st_ctx &st, uint32_t objSize)
{
    uint32_t arm = st.range(0, 3);
    st.ignore(0x0056f920, 0x400);                     // SmartHeap control block (Q52)
    void *obj;
    uint32_t flag;
    if (arm == 1) {
        obj = ST_TCM_MALLOC(objSize);
        if (!obj) { st.ret(0); return; }              // harness VA exhaustion (Q52)
        memset(obj, 0, objSize);
        flag = 1u;                                    // TEST byte &1 -> Mem_Free
    } else {
        obj = st.buf(0, objSize);
        flag = (arm == 2) ? 0x100u : (arm == 0 ? 0u : 2u);   // &1 == 0 -> no free
    }
    void *r = st.call<DtorWrapperFn_t>(obj, flag);
    st.ret(r == obj);                                 // MOV EAX,ESI before RET 4
    if (arm == 1) {
        void *p = ST_TCM_MALLOC(objSize);
        st.ret(p == obj);                             // free + same-size realloc reuse
        ST_TCM_FREE(p);
    }
}

// CMainMenuButton: Destruct reads up to [this+0x1c] + sub-object dtors;
// over-allocate (0x400) so any member-object walk stays in the buffer.
RE_SELFTEST(0x0050b320, "CMainMenuButton_ScalarDeletingDestructor", 16)
{
    scalar_dtor_ladder(st, 0x400);
}

// CMenuEngine: Destruct walks 12 sub-object dtor thunks + 10 CSpriteSurface
// dtors (0x00502f30) over the object; over-allocate to 0x1000.
RE_SELFTEST(0x0050b340, "CMenuEngine_ScalarDeletingDestructor", 16)
{
    scalar_dtor_ladder(st, 0x1000);
}

// CMainMenuBackground: 2x 0x00503500, 2x 0x005038f0, 2x 0x00502f30.
RE_SELFTEST(0x0050b360, "CMainMenuBackground_ScalarDeletingDestructor", 16)
{
    scalar_dtor_ladder(st, 0x400);
}

// --- mock COM surface (twins of st_font.cpp:922-977, Unlock slot is +0x80
// per image_util.cpp:97 "slot +0x80"; GetDesc also writes pitch +0x10, which
// DimSurfaceRect50Percent reads as lPitch10 (image_util.cpp:947)). ---
namespace {
void *g_stLockBuf = nullptr;        // Lock writes this into desc+0x24
int32_t g_stPitch = 1280;           // bytes; GetDesc/Lock desc +0x10
uint32_t g_stBltArgs[6];            // last recorded [vtbl+0x14] Blt call

int32_t __attribute__((stdcall)) StSfc_QueryInterface(void *self, const void *, void **out)
{ (void)self; (void)out; return 0; }
uint32_t __attribute__((stdcall)) StSfc_Release(void *self) { (void)self; return 0; }
int32_t __attribute__((stdcall)) StSfc_BltRec(void *self, void *dst, void *src,
        void *srcRect, uint32_t flags, void *clip)
{
    g_stBltArgs[0] = (uint32_t)(uintptr_t)self;
    g_stBltArgs[1] = (uint32_t)(uintptr_t)dst;
    g_stBltArgs[2] = (uint32_t)(uintptr_t)src;
    g_stBltArgs[3] = (uint32_t)(uintptr_t)srcRect;
    g_stBltArgs[4] = flags;
    g_stBltArgs[5] = (uint32_t)(uintptr_t)clip;
    return 0;
}
int32_t __attribute__((stdcall)) StSfc_GetDesc(void *self, void *desc)
{
    (void)self;
    *(uint32_t *)((uint8_t *)desc + 0x08) = 480;
    *(uint32_t *)((uint8_t *)desc + 0x0c) = 640;
    *(int32_t *)((uint8_t *)desc + 0x10) = g_stPitch;
    return 0;
}
int32_t __attribute__((stdcall)) StSfc_Lock(void *self, void *, void *desc,
        uint32_t, void *)
{
    (void)self;
    *(uint32_t *)((uint8_t *)desc + 0x24) = (uint32_t)(uintptr_t)g_stLockBuf;
    *(int32_t *)((uint8_t *)desc + 0x10) = g_stPitch;
    return 0;
}
int32_t __attribute__((stdcall)) StSfc_Unlock(void *self, void *reserved)
{ (void)self; (void)reserved; return 0; }   // 2 args, RET 8 (image_util.cpp:87)
int32_t __attribute__((stdcall)) StSfc_BltFast(void *self, int32_t, int32_t,
        void *, void *, uint32_t) { (void)self; return 0; }

// CFileManager mock for File_ResolveAssetPath 0x004d3f90, which opens with
// MOV ECX,[0x005eaec0]; CALL [ECX+0x0c] fileExists (004d3fb1.. - the fault
// site 004d3fb8 with the boot-0 manager): st_explore.cpp:1824 pattern,
// fileExists -> 1 ("name is already a full path", keeps the dir x extension
// CRT walk cold) and openFile4 (+0x14) -> 0 (the open always fails, no CRT
// file I/O). Thiscall, 1 stack arg, RET 4 (vfs.h:387).
int32_t __attribute__((thiscall)) StMgr_FileExists(void *, void *) { return 1; }
void *__attribute__((thiscall)) StMgr_OpenFile4(void *, void *) { return 0; }
// A file-static vtable for the mock manager: identical address on both sides, so
// a heap object may point at it (st_explore.cpp:1833 pattern).
static void *s_tcmMgrVtbl[6];

void **st_sfc_vtbl(re_st_ctx &st, int slot)
{
    void **vt = (void **)st.buf(slot, 0x90);
    memset(vt, 0, 0x90);
    vt[0x00 / 4] = (void *)&StSfc_QueryInterface;
    vt[0x08 / 4] = (void *)&StSfc_Release;
    vt[0x14 / 4] = (void *)&StSfc_BltRec;
    vt[0x1c / 4] = (void *)&StSfc_BltFast;
    vt[0x58 / 4] = (void *)&StSfc_GetDesc;
    vt[0x64 / 4] = (void *)&StSfc_Lock;
    vt[0x80 / 4] = (void *)&StSfc_Unlock;
    return vt;
}

// Font-manager + tooltip-table + mock-backbuffer fixture for the popup
// draw/input tests (mgr layout from st_font.cpp:902-1008, which passed real
// 1998 draws): 24 records of 0x220 at mgr, cache flag byte +0x0c=1 for all
// (the SelectAndLoadFont cached arm 0x004ffb06; the remap ids 0->5, 1->6,
// 4->0x16 are <0x18), metrics ptr at record+0x10, glyph surface at
// record+0x14, count WORD at record+0x24, and per-record bytes 0x226..0x22a
// = first 32, tracking, space width 4, line height 8-14, tracking (the
// draw-visible rec = record+0x0c, so those bytes land at record+0x226,
// inside the NEXT record - all 24 records get the same values). mgr+0x08 is
// preset to record0+0x0c so any [mgr+8]+0x21d read is valid. g_stLockBuf
// points into the metrics buffer in case a dst Lock happens (the st_font
// draws used it through slot +0x64).
// st.buf slot map for these tests (slots are 0..7 ONLY): 0 = popup self,
// 1 = freed-popup mirror (UpdateAndRender state-0 heap arm), 2 = mgr,
// 3 = metrics/lock scratch (0x4000), 4 = tooltip tables, 5 = mock vtable,
// 6 = backbuffer object, 7 = glyph-surface object.
void st_popup_font_fixture(re_st_ctx &st)
{
    uint8_t *mgr = (uint8_t *)st.buf(2, 0x3600);
    memset(mgr, 0, 0x3600);
    uint8_t *metrics = (uint8_t *)st.buf(3, 0x4000);
    st.fill(metrics, 0x4000);
    g_stLockBuf = metrics;
    g_stPitch = 1280;
    void **vt = st_sfc_vtbl(st, 5);
    uint8_t *gsfc = (uint8_t *)st.buf(7, 8);
    *(void **)gsfc = vt;
    for (int i = 0; i < 24; ++i) {
        uint8_t *r = mgr + i * 0x220;
        r[0x0c] = 1;                                     // cached
        *(void **)(r + 0x10) = metrics;
        *(void **)(r + 0x14) = gsfc;
        *(uint16_t *)(r + 0x24) = (uint16_t)st.range(1, 90);
        r[0x226] = 32;
        r[0x227] = (uint8_t)(int8_t)((int32_t)st.range(0, 4) - 1);
        r[0x228] = 4;
        r[0x229] = (uint8_t)(int8_t)st.range(8, 14);     // line height (+0x21d family)
        r[0x22a] = (uint8_t)(int8_t)((int32_t)st.range(0, 4) - 1);
    }
    *(void **)(mgr + 0x08) = mgr + 0x0c;
    *(void **)(uintptr_t)0x005b7e50 = mgr;               // g_pFontManager_5b7e50
    g_GameMode_5ba2dc = (uint8_t)st.range(0, 5);
    *(int32_t *)(uintptr_t)0x005fe364 = (int32_t)st.range(0, 700);
    *(int32_t *)(uintptr_t)0x005fe354 = (int32_t)st.range(0, 700);
    *(int32_t *)(uintptr_t)0x005749a8 = (int32_t)st.range(0, 700);
    uint8_t *tab = (uint8_t *)st.buf(4, 0x80);
    memset(tab, 0, 0x80);
    char **tbl21 = (char **)tab;                         // [menuId] -> ttbl
    char **ttbl = (char **)(tab + 0x60);                 // [row] -> string
    static const char *const kStrs[8] = { "x", "yz", "q", "", "w", "abcd", "", "z" };
    for (int i = 0; i < 8; ++i) ttbl[i] = (char *)kStrs[i];
    for (int i = 0; i <= 20; ++i) tbl21[i] = (char *)ttbl;   // entries are char** values
    *(void **)(uintptr_t)0x005ba2e8 = tbl21;             // g_pMenuTooltipStrings
    void *bb = (uint8_t *)st.buf(6, 8);
    *(void **)bb = vt;
    g_pBackBuffer_5fe230 = (IDirectDrawSurface3 *)(void *)bb;
    g_cdRomDriveReady_5f00bc = (uint8_t)st.range(0, 1);
    g_hasCdCheck = (int32_t)st.range(0, 1);
    g_bSoftwareBlit_5b7fe4 = 0;
}
} // namespace

typedef uint8_t (__attribute__((thiscall)) *StepOpen_t)(void *);
// 0x0050bad0 (pack asm THIS session): four FLD [ESI+0x2c/0x34/0x3c/0x44] +
// CALL 0x005283d0 (__ftol, truncating) then store-then-clamp into the
// transitionRect +0x4c (left = max(ftol, rcDest+0x70)), +0x54 (right = min
// vs +0x78), +0x50 (top = max vs +0x74), +0x58 (bottom = min vs +0x7c);
// INC [ESI] (stepCount) then CMP EAX,0xa JL -> both paths do ONE blit
// g_pBackBuffer_5fe230 vtbl +0x14 (0050bb60 / 0050bb90) with (bb,
// &self+0x4c, [ESI+0x6c], &self+0x80, 0x01000000, 0). Done arm (>=10):
// transitionRect := rcDest (0050bb47..4f), state byte [ESI+0x20]=3,
// [ESI+0x04]=0, AL=1; else AL=0 and the four float expands
// unk_2c-=unk_28, unk_34+=unk_30, unk_3c-=unk_38, unk_44+=unk_40 (0050bb93..
// bbb7, all FLD/dword-mem FADD-FSUB/FSTP dword: no intermediate rounding
// surprises; x87expr not needed for single-op chains).
// Inputs: iris floats pinned to k/8 in +-2000 (exact in binary, x.5 halves
// keep ftol truncation observable vs rounding); rcDest/rcSrc small ints;
// stepCount 0..11 arms both paths; the Blt recorder compares the six pushed
// values between the sides (identical st.buf addresses => arg-shape check).
RE_SELFTEST(0x0050bad0, "CSubMenuPopup_StepOpenTransition", 300)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x100);
    st.fill(self, 0x100);
    for (int i = 0; i < 4; ++i)
        *(int32_t *)(self + 0x70 + i * 4) = (int32_t)((int32_t)st.range(0, 500) - 100);
    for (int i = 0; i < 4; ++i)
        *(int32_t *)(self + 0x80 + i * 4) = (int32_t)st.range(0, 400);
    for (int i = 0; i < 8; ++i) {
        int32_t q = (int32_t)((int32_t)st.range(0, 32000) - 16000);
        *(float *)(self + 0x28 + i * 4) = (float)q * 0.125f;
    }
    *(int32_t *)(self + 0x00) = (int32_t)st.range(0, 11);   // stepCount
    self[0x20] = (uint8_t)st.range(0, 4);                   // state
    void *surf2 = st.buf(1, 0x40);
    *(uint32_t *)(self + 0x6c) = (uint32_t)(uintptr_t)surf2; // blit src surface
    void **vt = st_sfc_vtbl(st, 2);
    void *bb = st.buf(3, 8);
    *(void **)bb = vt;
    g_pBackBuffer_5fe230 = (IDirectDrawSurface3 *)(void *)bb; // unguarded 0050bb52/bb75
    memset(g_stBltArgs, 0, sizeof g_stBltArgs);
    st.ret(st.call<StepOpen_t>(self));
    for (int i = 0; i < 6; ++i) st.ret(g_stBltArgs[i]);
}

typedef void (__attribute__((thiscall)) *DimScreen_t)(void *);
// 0x0050b800 (pack asm THIS session): both cursor blocks gate on
// g_pSoftwareCursorManager_574be0 == 0 at boot -> skipped (the hidden/shown
// cursor arms incl. the 0x00428220/0x00428470/0x00427e10 calls and the
// timeGetTime frame loop are NOT covered - they need the real
// CSoftwareCursorManager incl. its csLock at +0x140 and IAT calls).
// M145-22 (2026-11-29, review row checked against this body + the pack asm):
// the row's st.range claims are STALE (the body already draws signed:
// st.range(0,500)-100, st.range(0,60000)-30000). The cursor legs stay a
// HARD headless cap, not an un-armed fixture: both blocks lock the manager
// CRITICAL_SECTION at mgr+0x140 via the IAT EnterCriticalSection, and a real
// kernel CS inside a selftest body is banned (Q90, seen 2026-11-24: zeroed
// CS faults ALIKE in kernel32 0x76ed8f56 making every arm weak, and a
// hand-initialized LockCount=-1 HANGS the child and leaves an orphan holding
// the lane dinput.dll); the second block additionally calls timeGetTime
// directly (Q115(a): the tick differs run-to-run -> NONDET). Runtime lane
// evidence item: open a tacmap sub-menu popup with the software cursor
// active (menu click path through 0x0050b6a0 -> 0x0050b800).
// DimSurfaceRect50Percent (CALL 0x00501dd0, ECX = g_pBackBuffer_5fe230
// unguarded at image_util.cpp:938-965, EDX = &g_pScreenRect_5b9e60 =
// MOV EDX,0x5b9e60): mock vtable slots +0x58 GetDesc (desc+0x10 pitch),
// +0x64 Lock (desc+0x24 pixels), +0x80 Unlock; mask from g_fmtSel_5b9a28
// (==6 -> 0x7bef else 0x3def); screen rect pinned in .data.
// CMP byte [0x005b7bd4],2 arms the primary blit (g_pPrimarySurface_5fe22c
// vtbl +0x14, unguarded) - g_pPrimarySurface pinned to a second mock with
// the SAME recorder vtable; else skipped. Then the iris init: [ESI+0x04]=0,
// [ESI]=0, midX = (int16)g_nScreenWidth_5b75e0 SAR 1 (0050b8e7), midY from
// 0x005b7834, four /10 via IMUL 0x66666667 magic (C (a-b)/10: same
// truncate-toward-zero after the SHR 0x1f/ADD fixup), then the FILD/FST/
// FSTP dword chain into +0x28..+0x44 (dL keeps its 80-bit copy for the
// FSUB at 0050b997 -> unk_2c = (float)((long double)midX - ld_dL); the
// others re-load the 32-bit slots; mirror untouched in tacmap.cpp).
// max |midX| 16383, rc +-400 -> dL +-1700, all exact; mouseZone byte
// [ESI+0x48] = 2 at 0050babb.
RE_SELFTEST(0x0050b800, "CSubMenuPopup_DimScreenAndInitTransition", 300)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x100);
    st.fill(self, 0x100);
    for (int i = 0; i < 4; ++i)
        *(int32_t *)(self + 0x70 + i * 4) = (int32_t)((int32_t)st.range(0, 500) - 100);
    // g_pScreenRect_5b9e60 RECT in .data (EDX=imm 0x5b9e60 at 0050b8a4):
    int32_t L = (int32_t)st.range(0, 4), T = (int32_t)st.range(0, 4);
    *(int32_t *)(uintptr_t)0x005b9e60          = L;
    *(int32_t *)(uintptr_t)(0x005b9e60 + 0x04) = T;
    *(int32_t *)(uintptr_t)(0x005b9e60 + 0x08) = L + (int32_t)st.range(0, 24);
    *(int32_t *)(uintptr_t)(0x005b9e60 + 0x0c) = T + (int32_t)st.range(0, 16);
    g_fmtSel_5b9a28 = (uint8_t)st.range(0, 7);          // mask gate
    uint8_t *pix = (uint8_t *)st.buf(4, 0x8000);
    st.fill(pix, 0x8000);
    g_stLockBuf = pix;
    g_stPitch = 1280;                                    // pitchWords 640 words/row:
    // max row = (T + height) <= 4+16 = 20 -> max byte 20*1280 + 28*2 < 0x8000
    // (the first fixture overrun AV'd both sides at the 00501e84 loop tail).
    void **vt = st_sfc_vtbl(st, 2);
    void *bb = st.buf(3, 8);
    *(void **)bb = vt;
    g_pBackBuffer_5fe230 = (IDirectDrawSurface3 *)(void *)bb;
    g_nDrawPage_5b7bd4 = (uint8_t)st.range(1, 3);        // ==2 arms the primary blit
    void *prim = st.buf(5, 8);
    *(void **)prim = vt;
    *(void **)(uintptr_t)0x005fe22c = prim;             // raw store: type in globals.h varies
    g_nScreenWidth_5b75e0 = (int16_t)((int32_t)st.range(0, 60000) - 30000);
    g_nScreenHeight_5b7834 = (int16_t)((int32_t)st.range(0, 60000) - 30000);
    st.call<DimScreen_t>(self);
}

typedef void (__attribute__((thiscall)) *RenderItems_t)(void *);
// 0x0050bd50 (pack asm THIS session): loop i=0..itemCount-1 over
// [ESI+0x0c]; per row the greyed gate 0050bd67..0050bd87:
// byte [0x005f00bc]==0 AND dword [0x00574b24]!=0 AND i in {0,1,2} AND
// [ESI+0x08]==0x12 -> font 4, else font = (i == [ESI+0x10]) ? 1 : 0
// (0050bd90); SelectAndLoadFont 0x004ff140 (cached via fixture), then
// DrawTextLine 0x004ffc10 with text [[0x005ba2e8]+menuId*4]+[i*4] (NOT the
// heap copies), dst g_pBackBuffer_5fe230, x [ESI+0x14], y running
// [ESI+0x18] += [ESI+0x1c]. itemCount 0..4 keeps the font-id and string
// table reads in the fixture.
RE_SELFTEST(0x0050bd50, "CSubMenuPopup_RenderMenuItems", 300)
{
    st_popup_font_fixture(st);
    uint8_t *self = (uint8_t *)st.buf(0, 0x100);
    memset(self, 0, 0x100);
    *(int32_t *)(self + 0x08) = st.range(0, 1) ? 0x12 : 0x14;
    int32_t n = (int32_t)st.range(0, 4);
    *(int32_t *)(self + 0x0c) = n;
    *(int32_t *)(self + 0x10) = (int32_t)((int32_t)st.range(0, ((uint32_t)n + 1u) + 1u) - 1);
    *(int32_t *)(self + 0x14) = (int32_t)st.range(0, 600);
    *(int32_t *)(self + 0x18) = (int32_t)st.range(0, 400);
    *(int32_t *)(self + 0x1c) = (int32_t)st.range(1, 20);
    st.call<RenderItems_t>(self);
}

typedef void (__attribute__((thiscall)) *UpdateRender_t)(void *);
// 0x0050b6a0 (pack asm THIS session): MOVSX [ESI+0x20]; CMP 4 / JA default;
// switch table 0x0050b7e8 order 1,2,3,4,0.
//  state1: DimScreen (covered by its own test; drawPage pinned !=2 here)
//          then [ESI+0x20]=2.
//  state2: StepOpenTransition; TEST AL / JZ return; else state=3.
//  state3: [ESI+0x49]=[ESI+0x48] (0050b6df..e2); mouseZone from
//          g_CursorX/Y_5b7874/78 vs rcDest +0x70.. (strict inside) and
//          itemsRect +0x5c.. (non-strict) -> 0/1/2 (0050b6e5..0050b72a);
//          blit gate 0050b735 [ESI+0x04] >= CL=byte [0x005b7bd4] -> CSprite
//          Surface_BlitTransparentTo 0x00503550 ARM KEPT OFF (drawPage=0:
//          that sprite blit needs the loaded sheet surfaces); frameCount++
//          unconditional; ProcessInput 0x0050bbc0 (already SKIP'd at
//          tacmap.cpp:605): with g_pCursorGallery_5b78dc=0 the tail
//          SetCursorStyle 0x004e7030 is NULL-guarded (st_dialogs.cpp:716),
//          the FM_GetLeftPress 0x0050bd10 gate reads the .data struct at
//          0x5b9cdc (boot 0 -> false, click arms stay off), the Enter combo
//          reads pin-able key flags 0x005ee5db/0x005ee4d3/0x005ee1bb;
//          RenderMenuItems (fixture).
//  state4: [ESI+0x20]=0 only.
//  state0: ExecuteSelectedAction 0x0050be70 on self with exitCode pinned
//          out of 0..7 (the 0x0050be75 CMP 7/JA guard returns; the live
//          action cases are NOT covered), then FREE FRESH READ of
//          g_pSubMenuPopup_5b7590 (0050b770): NULL arm and heap arm -
//          strings + itemTexts array + the popup all ST_TCM_MALLOC'd,
//          freed by the 1998 code (0050b791/b7af/b7d1); afterwards the
//          heap dwords in the (already-freed) popup block are read via the
//          stale EDI mirror and nulled in both st.buf(13) mirrors so the
//          compared bytes match; CDaveArchive_FreeAllLoadedChunks 0x004fe570
//          no-ops on the zeroed global archive (st_d3dapp.cpp:6742: returns
//          on [this+0xe0]==0; region st.ignore'd because a foreign case can
//          leave heap there), CSpriteSurface_Dtor 0x00502f30 on +0x6c is
//          zero-safe, Mem_Free(popup), [0x005b7590]=0.
RE_SELFTEST(0x0050b6a0, "CSubMenuPopup_UpdateAndRender", 240)
{
    st_popup_font_fixture(st);
    st.ignore(0x0056f920, 0x400);                    // SmartHeap control block
    st.ignore(0x005bb2b8, 0x4000);                   // global archive (Q63 class)
    g_nDrawPage_5b7bd4 = 0;                          // keeps both blit gates off
    g_nScreenWidth_5b75e0 = (int16_t)((int32_t)st.range(0, 60000) - 30000);
    g_nScreenHeight_5b7834 = (int16_t)((int32_t)st.range(0, 60000) - 30000);
    g_pPrimarySurface_5fe22c = 0;                    // drawPage!=2 -> blit skipped
    g_bSoftwareBlit_5b7fe4 = 0;
    g_pCursorGallery_5b78dc = 0;                     // SetCursorStyle NULL-guard
    g_CursorX_5b7874 = (int32_t)((int32_t)st.range(0, 550) - 50);
    g_CursorY_5b7878 = (int32_t)((int32_t)st.range(0, 550) - 50);
    *(uint8_t *)(uintptr_t)0x005ee5db = (uint8_t)st.range(0, 1);
    *(uint8_t *)(uintptr_t)0x005ee4d3 = (uint8_t)st.range(0, 1);
    *(uint8_t *)(uintptr_t)0x005ee1bb = (uint8_t)st.range(0, 1);
    uint8_t *self = (uint8_t *)st.buf(0, 0x100);
    st.fill(self, 0x100);
    *(int32_t *)(self + 0x08) = st.range(0, 1) ? 0x12 : 0x14;
    *(int32_t *)(self + 0x0c) = (int32_t)st.range(0, 4);
    *(int32_t *)(self + 0x10) = (int32_t)((int32_t)st.range(0, 6) - 1);
    *(int32_t *)(self + 0x14) = (int32_t)st.range(0, 600);
    *(int32_t *)(self + 0x18) = (int32_t)st.range(0, 400);
    *(int32_t *)(self + 0x1c) = (int32_t)st.range(1, 20);
    for (int i = 0; i < 8; ++i)
        *(float *)(self + 0x28 + i * 4) = (float)(int32_t)((int32_t)st.range(0, 32000) - 16000) * 0.125f;
    self[0x20] = (uint8_t)st.range(0, 6);            // 0..4 + 6 -> default arm
    self[0x22] = (uint8_t)st.range(0, 1) ? 0x18 : 0xff;  // out of 0..7
    self[0x48] = (uint8_t)st.range(0, 3);
    for (int i = 0; i < 4; ++i)
        *(int32_t *)(self + 0x5c + i * 4) = (int32_t)st.range(0, 300);
    for (int i = 0; i < 4; ++i)
        *(int32_t *)(self + 0x70 + i * 4) = (int32_t)st.range(0, 400);
    *(int32_t *)(self + 0x04) = 0;
    *(int32_t *)(self + 0x00) = (int32_t)st.range(0, 9);
    *(uint32_t *)(self + 0x6c) = 0;                  // sprite surface ptr (dtor guard)
    bool heapArm = false;
    uint8_t *m = (uint8_t *)st.buf(1, 0x100);        // freed-popup mirror
    if (self[0x20] == 0) {
        *(uint32_t *)(uintptr_t)0x005b7590 = 0;      // g_pSubMenuPopup_5b7590
        if (st.range(0, 1)) {                        // heap teardown arm
            heapArm = true;
            uint8_t *pp = (uint8_t *)ST_TCM_MALLOC(0x100);
            st.ret(pp != 0);
            if (pp) {
                memset(pp, 0, 0x100);
                pp[0x22] = 0x28;                     // exitCode: ExecuteSelectedAction returns
                int32_t n = (int32_t)st.range(0, 3);
                *(int32_t *)(pp + 0x0c) = n;         // itemCount
                char **arr = (char **)ST_TCM_MALLOC(0x20);
                st.ret(arr != 0);
                if (arr) {
                    for (int i = 0; i < 8; ++i) {
                        if (i < n && st.range(0, 1)) {
                            char *s = (char *)ST_TCM_MALLOC(4);
                            st.ret(s != 0);
                            if (s) { s[0] = (char)st.range(1, 0x7f); s[1] = 0; s[2] = 0; s[3] = 0; }
                            arr[i] = s;
                        } else arr[i] = 0;
                    }
                    *(char ***)(pp + 0x24) = arr;    // itemTexts
                }
                *(uint32_t *)(uintptr_t)0x005b7590 = (uint32_t)(uintptr_t)pp;
                memcpy(m, pp, 0x100);                // mirror the setup
            }
        }
    }
    st.call<UpdateRender_t>(self);
    if (heapArm) {
        // The teardown freed popup/arr/strings (0050b791/b7af/b7d1). The
        // real popup block now holds [pp+0x24] = 0 (0050b7b7); the arr
        // slots were zeroed at 0050b799 INSIDE the freed array (never
        // compared). Fix the mirror's one differing dword; the .data
        // compare already covers the [0x005b7590] = 0 store at 0050b7d9.
        st.ret(m[0x22] == 0x28);                     // sanity: mirror intact
        *(uint32_t *)(m + 0x24) = 0;
    }
}

// RE_SELFTEST_SKIP(0x0050b520): CSubMenuPopup_Construct - the ctor's own
// first call chain is a REAL file open: File_ResolveAssetPath 0x004d3f90
// starts `MOV ECX,[0x005eaec0]; CALL [ECX+0x0c]` (fileExists, boot-0 -> the
// probe's first BAD at 004d3fb8; mock manager per st_explore.cpp:1824 gets
// past it) but then CDaveArchive_OpenAndReadDirectory 0x004fd830 itself is
// skipped in st_font.cpp:891 (VFS_Open + calloc'd directory table into the
// 0x005bb2b8 archive), and the probe run THIS session ended in a hard
// DIVERGENCE inside the 1998 CRT file-open internals: original
// c0000096 (privileged instruction) at 0x0056e2cf vs rebuilt
// access violation at 0x0056e251 - a CRT state the harness cannot make
// equal across the two sequential runs. SpriteSheet_Load3 0x00502f80 on top
// keeps heap + DD state in self+0x6c. Deterministic arms of the ctor's own
// body (the 0x12/0x14 itemCount switch 0050b592..b5af, the tooltip deep
// copies 0050b5bd..b629, the font-metric row layout 0050b62b..b685) would
// need the whole archive/VFS graph neutralized, which is what in-game A/B
// (tactical map sub-menu, W11 I-block) covers.
// The probe body (mock manager + ignored archive 0x005bb2b8..+0x4000 + VFS
// registry 0x005efa34 + heap string sanitization) is kept commented below for
// a future CRT bring-up:
/*
typedef void *(__attribute__((thiscall)) *Construct_t)(void *, int32_t);
RE_SELFTEST(0x0050b520, "CSubMenuPopup_Construct", 96)
{
    st_popup_font_fixture(st);
    st.ignore(0x0056f920, 0x400);
    st.ignore(0x005bb2b8, 0x4000);                   // global dave archive state
    st.ignore(0x005efa34, 0x400);                    // VFS file registry
    memset((void *)(uintptr_t)0x005bb2b8, 0, 0x4000);
    uint8_t *fmgr = (uint8_t *)st.buf(1, 0x90);      // mock CFileManager
    void **mvt = (void **)(fmgr + 8);
    mvt[0x0c / 4] = (void *)&StMgr_FileExists;       // 1 = "already a full path"
    mvt[0x14 / 4] = (void *)&StMgr_OpenFile4;        // 0 = open always fails
    *(void **)fmgr = mvt;
    *(void **)(uintptr_t)0x005eaec0 = fmgr;          // g_pFileManager_5eaec0
    uint8_t *self = (uint8_t *)st.buf(0, 0x100);
    memset(self, 0, 0x100);                          // +0x0c itemCount pinned 0
    int32_t a = (int32_t)st.range(0, 2);
    int32_t menuId = a == 0 ? 0x12 : (a == 1 ? 0x14 : (int32_t)st.range(0, 19));
    st.ret(st.call<Construct_t>(self, menuId) == self);   // MOV EAX,EBP; RET 4
    st.ret(*(int32_t *)(self + 0x0c));               // 7 / 4 / pinned 0
    for (int i = 0; i < 8; ++i)
        st.ret(*(int32_t *)(self + 0x14 + i * 4));   // itemX +0x14, rects..
    char **arr = *(char ***)(self + 0x24);
    st.ret(arr != 0);
    if (arr) {
        int32_t n = *(int32_t *)(self + 0x0c);
        for (int32_t i = 0; i < n && i < 8; ++i) {
            st.ret(arr[i] != 0);
            if (arr[i]) { st.ret((uint8_t)arr[i][0]); st.ret((uint8_t)arr[i][1]); }
        }
        *(char ***)(self + 0x24) = 0;                // sanitize heap dword
    }
    memset(self + 0x6c, 0, 0x60);                    // sprite/surface graph
}
*/

// ---------------------------------------------------------------------------
// M136v chunk 3 (session 538): the CTacticalMapScreen cluster (0x0050be70/
// 0x0050c300/0x0050c3b0/0x0050c510/0x0050ca80/0x0050ce20/0x0050d7b0/0x0050da80).
// The map-screen object is 0x400 bytes (Destruct walks +0x0174..+0x3bc; the
// ctor puts 7 CSpriteSurface sub-objects at 0x1ac..0x34c + a CAnimatedSprite at
// +0x350). Fixture facts, all read from the asm THIS session (probe runs in
// logs/maya_progress.md session 538):
//  * Tooltip_DestroyHover 0x004e90a0 (full disasm: 12 instructions) works on the
//    global 0x005ef324 - NOT 0x005b7bfc: nonzero -> CTooltipBox_Destruct
//    0x00504b20 + Mem_Free + clear. Pinned 0 in every map test.
//  * SoundPlayChannel 0x005220f0 is 1998 code (the probe faults at its
//    0x00522108 `MOV EDX,[ESI+0x394]`, ESI = g_SoundMgr_5b78c8): DI = the
//    pushed id, table entry = [mgr+0x394] + id*7*4; both map call sites push
//    0x9c -> +0x1130. The entry WORD must be 0xFFFF for the JZ 0x005221b4
//    return; the id != -1 test is 0x005220fb.
//  * Sound_DestroyStream 0x00520bb0 head: LEA EBP,[ECX+0x88c]; PUSH EBP;
//    CALL [0x0060058c] (an IAT CRT critical-section call, faults INSIDE the
//    system DLL with a short buffer: probe fault 76ec2700) -> the pinned
//    manager buffer must reach +0x890.
// ---------------------------------------------------------------------------

// Mock vtable for the three +0x3b0/+0x3b4/+0x3bc releases (0x0050c476:
// MOV ECX,[EAX]; PUSH EAX; CALL [ECX+8] with no ADD ESP -> the callee pops the
// object arg, so the stub must be STDCALL with one 4-byte arg: objdump of
// build/obj/selftest__st_tacmap.o shows the old `thiscall` form emitting
// `31 c0 / c3` (xor eax,eax; RET, no cleanup - MinGW passes a thiscall pointer
// arg in ECX), which left the pushed object on the stack on BOTH sides: the
// following CALL/RET sequence then popped a shifted return address (gate FAIL
// 2026-11-28: original AV at 00000000, rebuilt c000001d executing a pool
// buffer). stdcall emits RET $4, which is what the 1998 call site expects.
static uint32_t __attribute__((stdcall)) st_tacmap_slot8_stub(void *obj)
{
    (void)obj;
    return 0;
}

// MenuEngine stub (the 1998 alloc at 0x004ea508 is 0x340 bytes) inside a
// caller-owned buffer: byte[0] != 0 makes the 0x0050c51e gate skip
// MenuEngine_LoadBorderSpritesAndCreateSurfaces 0x004ea5b0, and +0x334/+0x338
// (the border sizes read at 0x0050c954 / 0x0050c979) stay 0.
static uint8_t *st_tacmap_engine_stub(re_st_ctx &st, uint8_t *buf)
{
    (void)st;
    memset(buf, 0, 0x340);
    buf[0x00] = 1;
    *(void **)(uintptr_t)0x005bda78 = buf;          // g_pMenuEngine_5bda78
    return buf;
}

// One st.buf holds the manager (0x1600 bytes: +0x394 channel-table slot,
// +0x400 the table itself, +0x88c the CRT lock the sound destroy calls touch).
// A heap table (ST_TCM_MALLOC 0x2000) did NOT stay mapped across the harness's
// per-side SmartHeap teardown - use st.buf.
// NOTE: re_st_ctx::buf() ZEROES the slot on every request (selftest.cpp:253) -
// the caller must take the pointer from here and must NOT call st.buf(1, ...)
// again afterwards (that is what wiped these pins in the first live run).
static uint8_t *st_tacmap_soundpin(re_st_ctx &st)
{
    uint8_t *mgr = (uint8_t *)st.buf(1, 0x1600);
    memset(mgr, 0, 0x1600);
    *(uint16_t *)(mgr + 0x400 + 0x9c * 28) = 0xFFFF;   // id 0x9c entry = "free"
    *(uint16_t *)(mgr + 0x400) = 0xFFFF;               // id 0 (ebf0 pair, S539)
    *(void **)(mgr + 0x394) = mgr + 0x400;
    // Sound_DestroyStream 0x00520bb0: PUSH EBP(=mgr+0x88c); CALL [0x0060058c]
    // (the CRT's critical-section entry through the import table). A zeroed
    // CRITICAL_SECTION faults INSIDE the system function (probe/live fault
    // 76ed8f56), so hand it a real one; the 1998 CRT's lock object is a Win32
    // CRITICAL_SECTION, so InitializeCriticalSection matches the layout.
    InitializeCriticalSection((CRITICAL_SECTION *)(void *)(mgr + 0x88c));
    *(void **)(uintptr_t)0x005b78c8 = mgr;             // g_SoundMgr_5b78c8
    return mgr;
}

// 0x0050da80: XOR EAX,EAX / isOpen=1 / unk_40=0 / isClosing=AL(0) / then
// SoundPlayChannel(g_SoundMgr_5b78c8, 0x9c) / bare RET (c3 at 0x0050da9c - the
// frame's "55 5b 83c410 c3" claim was wrong; the pack asm is truth).
RE_SELFTEST(0x0050da80, "CTacticalMapScreen_OpenInGameMapOverlay", 24)
{
    st_tacmap_soundpin(st);
    uint8_t *self = (uint8_t *)st.buf(0, 0x60);
    st.fill(self, 0x60);
    typedef void (__attribute__((thiscall)) *Open_t)(void *);
    st.call<Open_t>(self);
    st.ret_bytes(self, 0x60);       // +0x01=1, +0x40=0, +0x04=0, rest random
}

// 0x0050ca80: free+rebuild the fog-of-war span map. +0x19c old map (0 or a
// constructed CFogOfWarSpanMap), then Mem_Alloc(0x1c) 0x0050ca9e +
// CFogOfWarSpanMap_Construct 0x00504010. Arg order read from the asm:
// 0x0050caac MOV CX,[ESI+0x338] (mapW), 0x0050cab3 MOV DX,[ESI+0x33c] (mapH),
// pushes PUSH ECX(w), PUSH 0, PUSH EDX(h) -> cdecl args (h, 0, w), matching the
// mirror's (surf_314.height, 0, surf_314.width). +0x338/+0x33c are the
// CSpriteSurface width/height fields (base +0x314 + 0x24/0x28).
RE_SELFTEST(0x0050ca80, "CTacticalMapScreen_ResetFogOfWarSpanMap", 48)
{
    st.ignore(0x0056f920, 0x400);
    uint8_t *self = (uint8_t *)st.buf(0, 0x400);
    memset(self, 0, 0x400);
    int h = (int)st.range(0, 2), w = (int)st.range(0, 2);
    *(int32_t *)(self + 0x338) = w == 0 ? 8 : w == 1 ? 64 : 0;    // mapW (ctor argA)
    *(int32_t *)(self + 0x33c) = h == 0 ? 8 : h == 1 ? 16 : 0;    // mapH (ctor argC)
    if (st.range(0, 1)) {                       // old-map free arm
        void *fog = ST_TCM_MALLOC(0x1c); memset(fog, 0, 0x1c);
        typedef void *(__attribute__((thiscall)) *FogCtor_t)(void *, int, int, int);
        ((FogCtor_t)(uintptr_t)0x00504010)(fog, 16, 0, 64);   // rebuilt ctor, both sides
        *(void **)(self + 0x19c) = fog;
    }
    typedef void (__attribute__((thiscall)) *ResetFog_t)(void *);
    st.call<ResetFog_t>(self);
    void *out = *(void **)(self + 0x19c);
    st.ret(out != 0);                            // 0x0050cac5 stores the ctor result
    if (out) {
        st.ret_bytes((const uint8_t *)out, 0x18); // ctor field writes (heap contents)
        *(void **)(self + 0x19c) = 0;            // sanitize the heap pointer
        ST_TCM_FREE(out);
    }
    st.ret_bytes(self + 0x338, 8);
}

// 0x0050c3b0: the dtor. Tooltip_DestroyHover 0x004e90a0 first (hover global
// 0x005ef324 pinned 0), then the +0x19c/+0x1c/+0x30/+0x34/+0x178/+0x174/+0x1a0
// free-or-skip blocks, the three vtable-slot-8 releases (0x0050c476-4aa:
// MOV ECX,[EAX]; PUSH EAX; CALL [ECX+8] -> callee pops the object arg),
// CAnimatedSprite_ReleaseAllFrames 0x00503610 on +0x350 and 7x
// CSpriteSurface_Dtor 0x00502f30 high-to-low. Heap-arm fixtures keep their
// internals ZEROED; the rebuilt dtors then null-call on both sides at
// 00000000 - the harness counts that as "faulted the same way" (crash points
// match), which is the honest label for this arm (a full non-crashing
// teardown needs constructed tracker/tooltip objects).
RE_SELFTEST(0x0050c3b0, "CTacticalMapScreen_Destruct", 48)
{
    st_popup_font_fixture(st);
    st.ignore(0x0056f920, 0x400);
    st.ignore(0x005bf078, 0x4000);
    st.ignore(0x005bb2b8, 0x4000);
    st.ignore(0x005efa34, 0x400);
    *(void **)(uintptr_t)0x005ef324 = 0;         // Tooltip_DestroyHover target
    *(uint32_t *)(uintptr_t)0x005b7a78 = 0;      // menu hover object (LoadWorldMap frees)
    *(uint32_t *)(uintptr_t)0x005c0b10 = 0;      // menu font: keep draw paths off
    uint8_t *self = (uint8_t *)st.buf(0, 0x400);
    memset(self, 0, 0x400);
    int heapArm = (int)st.range(0, 1);
    if (heapArm) {
        void *fog = ST_TCM_MALLOC(0x1c);  memset(fog, 0, 0x1c);
        typedef void *(__attribute__((thiscall)) *FogCtor_t)(void *, int, int, int);
        ((FogCtor_t)(uintptr_t)0x00504010)(fog, 16, 0, 64);
        void *trk = ST_TCM_MALLOC(0x10);  memset(trk, 0, 0x10);
        void *tip = ST_TCM_MALLOC(0x40);  memset(tip, 0, 0x40);
        void *spa = ST_TCM_MALLOC(0x320); memset(spa, 0, 0x320);
        uint8_t *cp1 = (uint8_t *)ST_TCM_MALLOC(0x10); memset(cp1, 0, 0x10);
        uint8_t *cp2 = (uint8_t *)ST_TCM_MALLOC(0x10); memset(cp2, 0, 0x10);
        uint8_t *sfb = (uint8_t *)ST_TCM_MALLOC(0x10); memset(sfb, 0, 0x10);
        uint8_t *sfb2 = (uint8_t *)ST_TCM_MALLOC(0x10); memset(sfb2, 0, 0x10);
        uint8_t *sfb3 = (uint8_t *)ST_TCM_MALLOC(0x10); memset(sfb3, 0, 0x10);
        // Q81/Q86 flake fix: the mock vtable (slot 8 pops obj) must NOT live in the
        // compared st.buf pool. In this heap arm the fault-window chain/metadata
        // writes land on pool slot-region ends when the CRT heap and the st.buf pool
        // happen to be adjacent under that process's ASLR (observed as "buffer 7
        // differs at +0x0: original 0, rebuilt 0xbc" in Q86, "0x3c" in the 2026-11-28
        // loop run; the targeted re-run on the identical DLL PASSES - Q81 verified the
        // 0x0050c3b0 body faithful). The stub never reads or writes the table beyond
        // [vt+8], so a body-local table is equivalent; the stray store then lands in
        // unclaimed pool bytes and is not compared (st.ignore cannot exempt bytes
        // inside a requested st.buf buffer - Q107).
        static uint8_t vt[0x24];
        memset(vt, 0, 0x24);
        *(void **)(vt + 0x08) = (void *)&st_tacmap_slot8_stub;
        *(void **)(sfb + 0x00) = vt; *(void **)(sfb2 + 0x00) = vt; *(void **)(sfb3 + 0x00) = vt;
        *(void **)(self + 0x19c) = fog;  *(void **)(self + 0x0178) = trk;
        *(void **)(self + 0x0174) = tip; *(void **)(self + 0x1a0) = spa;
        *(void **)(self + 0x001c) = cp1; *(void **)(self + 0x0030) = cp2;
        *(void **)(self + 0x3b0) = sfb;  *(void **)(self + 0x3b4) = sfb2;
        *(void **)(self + 0x3bc) = sfb3;
    }
    self[0x00] = (uint8_t)st.range(0, 1);
    self[0x04] = (uint8_t)st.range(0, 1);
    self[0x09] = (uint8_t)st.range(0, 1);
    self[0x0a] = (uint8_t)st.range(0, 1);
    typedef void (__attribute__((thiscall)) *Destruct_t)(void *);
    st.call<Destruct_t>(self);
    static const int kOffs[] = {0x001c, 0x0030, 0x0034, 0x0174, 0x0178, 0x19c,
                                0x1a0, 0x3b0, 0x3b4, 0x3bc};
    for (int k = 0; k < 10; ++k)
        st.ret(*(uint32_t *)(self + kOffs[k]) == 0);      // 0x0050c3d6..4aa null every field
    st.ret_bytes(self + 0x00, 0x0c);                      // flags untouched (XOR/clear only)
    st.ret(*(uint32_t *)(uintptr_t)0x005ef324 == 0);      // hover global cleared
    st.ret(*(uint32_t *)(uintptr_t)0x005b7a78);
}

// 0x0050be70: the sub-menu popup action switch (MOVSX byte [ECX+0x22]; CMP 7 /
// JA 0x0050c131). Arms shipped: exitCode 0x80 (-1) and 8 (both -> JA -> RET),
// 0 (main-menu tail), 1 (game-stats ctor), 2 (speech stop -> falls into 0), and
// (M145-23, this session) the four screen-allocation cases the 11-28 review row
// named as untested: 4 = mission briefing/chronicle 0x0050beed, 5 = multiplayer
// setup 0x0050bf66, 6 = net-lobby wizard 0x0050bff4, 7 = ".sav" file dialog
// 0x0050c074. Each runs the 1998 Mem_Alloc 0x00523420 + ctor pair (CChronicle-
// Screen_Ctor 0x004fadb0, CMultiplayerSetupScreen_Construct 0x0050ff50 RET 8,
// CNetLobbyStateMachine_ResetState 0x0041ae00, CFileDialogScreen_Construct
// 0x00504ed0 RET 0x10) as 1998 code on BOTH sides (default selftest installs no
// hooks), and the "screen object already exists" legs - case 4 no-alloc write
// 0x0050bf56, case 5 dtor 0x00510970 + Mem_Free 0x00523220 at 0x0050bf9a/bfa0,
// case 6 Mem_Free at 0x0050c026 - are armed by pre-filling the target global
// with a block from the 1998 crt_malloc thunk (ST_TCM_MALLOC 0x005230f0, same
// allocator the 1998 Mem_Free releases: the 0x0050e6c0 old-mask pattern).
// Cases 4/5/6/7 leave a FRESH heap address in g_pChronicle_5bb3f8 (already in an
// ignored window), 0x005b7cec, 0x005ba2e4 and 0x005b7a80 (own 4-byte ignores
// added here); the value is compared as st.ret relations instead (non-null, and
// the byte 0x0050bf56 writes at [block+0x22]).
// Case 3 (the ShowTutMenu registry clear, 0x0050be8b falling through 2 -> 0)
// stays deliberately NOT armed: its three callees are rebuilt (Hook_RegCreateKey
// 0x0041ab20 / CRegistryKey_SetValue 0x0041ab80 / Close 0x0041ab60) and would
// write the user's HKCU "Software\Kodiak Interactive\Stratosphere\1.00.000"
// during every self-test run - same refusal class as image_util.cpp:1049.
// The paired faults at 004fee8c (CDirtyRectTracker_RestoreDirtyRectsFromSurface
// 0x004fee80 head, called by the rebuilt RenderMainMenuScreen 0x00509350) come
// from the menu-render path on the zeroed mock - same crash point on both sides.
RE_SELFTEST(0x0050be70, "CSubMenuPopup_ExecuteSelectedAction", 90)
{
    st_popup_font_fixture(st);
    st.ignore(0x0056f920, 0x400);
    st.ignore(0x005bf078, 0x4000);
    st.ignore(0x005bb2b8, 0x4000);
    st.ignore(0x005efa34, 0x400);
    st.ignore(0x005bd504, 4);
    st.ignore(0x005efd7c, 1);
    // M145-23: cases 4/6/7 store the address of a freshly Mem_Alloc'ed + ctor'd
    // screen object here; that cell differs per side by nature, so it is taken
    // out of the raw compare and recorded as a st.ret relation below.
    st.ignore(0x005b7cec, 4);                       // case 5 g_pObj_5b7cec
    st.ignore(0x005ba2e4, 4);                       // case 6 g_NetLobbyWizard
    st.ignore(0x005b7a80, 4);                       // case 7 g_pFileDialog
    *(void **)(uintptr_t)0x005ef324 = 0;
    uint8_t *mbg = (uint8_t *)st.buf(1, 0x900);
    memset(mbg, 0, 0x900);
    st_tacmap_engine_stub(st, mbg + 0x500);         // MenuEngine stub (the rebuilt
                                                    // RenderMainMenuScreen reads it)
    *(void **)(uintptr_t)0x005bc4ac = mbg;          // g_pMenuBg_5bc4ac (0050bed4 [+4]=0,
                                                    // no NULL guard - faithful)
    g_bSpeaking_5efd7c = (uint8_t)st.range(0, 2);
    g_mainMenuSel_5bd504 = (int32_t)st.range(0, 12);
    uint8_t *self = (uint8_t *)st.buf(0, 0x28);
    st.fill(self, 0x28);
    static const uint8_t kCodes[9] = { 0x80, 8, 0, 1, 2, 4, 5, 6, 7 };
    int a = (int)st.range(0, 8);
    self[0x22] = kCodes[a];                         // case 3 (registry) never appears
    // The "already allocated" legs of 0x0050bf38 (case 4: no alloc, straight to the
    // [block+0x22]=1 write), 0x0050bf93 (case 5: dtor + Mem_Free + store 0) and
    // 0x0050c020 (case 6: Mem_Free + store 0). Blocks come from the exe's own
    // crt_malloc thunk 0x005230f0 so the 1998 Mem_Free 0x00523220 inside the case
    // body releases an allocator-owned block (a st.buf address would corrupt the
    // SmartHeap pool - session-529 rule).
    int exist = (int)st.range(0, 1);
    if (exist) {
        uint8_t *mc = (uint8_t *)ST_TCM_MALLOC(0x3e4);   // chronicle screen size (0x0050bf27)
        uint8_t *mm = (uint8_t *)ST_TCM_MALLOC(0x2dc8);  // multiplayer setup (0x0050bfb3)
        uint8_t *ml = (uint8_t *)ST_TCM_MALLOC(8);       // net-lobby state (0x0050c036)
        if (mc) memset(mc, 0, 0x3e4);
        if (mm) memset(mm, 0, 0x2dc8);
        if (ml) memset(ml, 0, 8);
        *(void **)(uintptr_t)0x005bb3f8 = mc;            // g_pChronicle_5bb3f8
        *(void **)(uintptr_t)0x005b7cec = mm;            // g_pObj_5b7cec
        *(void **)(uintptr_t)0x005ba2e4 = ml;            // g_NetLobbyWizard
    }
    // The "old screen exists" globals for the OTHER exitCodes stay at their .data
    // boot value (0) unless `exist` pinned them; g_pFileDialog is never a pin
    // target - case 7 always allocates.
    *(void **)(uintptr_t)0x005b7a80 = 0;                 // g_pFileDialog
    // The case 4/5/6/7 ctors reach File_ResolveAssetPath 0x004d3f90, whose first
    // pair `MOV ECX,[0x005eaec0]; CALL [ECX+0x0c]` faulted 45 of the 90 cases at
    // 004d3fb8 with the boot-0 manager. Mock CFileManager = a heap block whose
    // first dword is a FILE-STATIC vtable (the same address on both sides),
    // fileExists -> 1 / openFile4 -> 0 (the st_explore.cpp:1824 and 0x0050b520
    // note pattern; the heap block itself is not a compared cell).
    s_tcmMgrVtbl[0x0c / 4] = (void *)&StMgr_FileExists;
    s_tcmMgrVtbl[0x14 / 4] = (void *)&StMgr_OpenFile4;
    uint8_t *fmgr = (uint8_t *)ST_TCM_MALLOC(8);
    if (fmgr) *(void **)fmgr = (void *)s_tcmMgrVtbl;
    *(void **)(uintptr_t)0x005eaec0 = fmgr;              // g_pFileManager_5eaec0
    typedef void (__attribute__((thiscall)) *Exec_t)(void *);
    st.call<Exec_t>(self);
    if (fmgr) ST_TCM_FREE(fmgr);
    *(void **)(uintptr_t)0x005eaec0 = 0;
    st.ret(g_mainMenuSel_5bd504);                   // 0 / 1 / 0xb / 0xa / 5 / pinned-random
    st.ret(g_bSpeaking_5efd7c);                     // case 2/1 clear it
    st.ret(*(int32_t *)(mbg + 0x04));               // 0x0050bed4 store
    st.ret_bytes(self, 0x28);                       // unchanged (MOVSX only reads)
    uint8_t *scr = (uint8_t *)*(void **)(uintptr_t)0x005bb3f8;
    st.ret(scr != 0);                               // case 4 alloc/ctor result
    if (scr) st.ret(scr[0x22]);                     // 0x0050bf56 MOV byte [EAX+0x22],1
    st.ret((*(void **)(uintptr_t)0x005b7cec) != 0); // case 5: 0 after free, block after ctor
    st.ret((*(void **)(uintptr_t)0x005ba2e4) != 0); // case 6
    st.ret((*(void **)(uintptr_t)0x005b7a80) != 0); // case 7
}

// 0x0050ce20: only the ENTRY GUARD and its shared cleanup tail at 0x0050d743 is
// armed. 0x0050ce23 MOV EAX,[0x005bde80] (the slot holds the camera OBJECT,
// no NULL guard on the slot value itself: 0x0050ce2f MOV ECX,[EAX] derefs it,
// so the slot always points at a mock whose +0 = 0 takes the JZ at 0x0050ce38);
// self[0x04] (isClosing) is the second entry (JNZ 0x0050ce43). The tail:
// isOpen=0 (0x0050d743), SoundPlayChannel(g_SoundMgr_5b78c8, 0x9c) at 0x0050d752,
// CursorGallery_SetCursorStyle 0x004e7030 (pinned gallery 0 -> NULL-guard),
// the software-cursor stores at 0x0050d768-7c (+0x94 = 0, then +0x54 = 1 with
// the global RE-READ at 0x0050d777), FM_ClearMouse 0x0050d784 (ECX = imm
// 0x5b9cdc), and the modal +0xa4 = 1 store at 0x0050d789.
// The render body is NOT armed: with isClosing = 0 the probe (round 5) faulted
// at 0x00522115 in a SECOND SoundPlayChannel call reached through ProcessInput -
// its channel-table writes defeat the pinned "free" entry; the render body's
// dirty-rect/fog/object-list graph needs the whole tactical-map boot state
// (covered in-game by the W11 I35 A/B).
RE_SELFTEST(0x0050ce20, "CTacticalMapScreen_UpdateAndRenderInGameMap", 48)
{
    st_popup_font_fixture(st);
    st_tacmap_soundpin(st);
    st.ignore(0x0056f920, 0x400);
    st.ignore(0x005bf078, 0x4000);
    st.ignore(0x005bb2b8, 0x4000);
    st.ignore(0x005efa34, 0x400);
    *(void **)(uintptr_t)0x005ef324 = 0;
    g_pCursorGallery_5b78dc = 0;                     // SetCursorStyle NULL-guard
    uint8_t *mgr = st_tacmap_soundpin(st);           // do NOT re-request st.buf(1)
    uint8_t *cam = mgr + 0x100;                      // camera object mock (+0 = 0)
    memset(cam, 0, 0x100);                           // inside the zeroed mgr block
    *(uint32_t *)(uintptr_t)0x005bde80 = (uint32_t)(uintptr_t)cam;
    uint8_t *cur = mgr + 0x200;                      // g_pSoftwareCursorManager
    memset(cur, 0, 0x100);
    *(void **)(uintptr_t)0x00574be0 = cur;
    int hasModal = (int)st.range(0, 1);
    *(void **)(uintptr_t)0x00573bbc = hasModal ? (void *)(mgr + 0x300) : 0;
    uint8_t *self = (uint8_t *)st.buf(0, 0x400);
    memset(self, 0, 0x400);
    self[0x01] = (uint8_t)st.range(0, 1);            // isOpen (the tail clears it)
    self[0x04] = 1;                                  // isClosing -> always the guard
    typedef void (__attribute__((thiscall)) *Upd_t)(void *);
    st.call<Upd_t>(self);
    st.ret(self[0x01] == 0);                         // 0x0050d743 isOpen = 0
    st.ret(*(int32_t *)(cur + 0x94));                // 0x0050d770 = 0
    st.ret(*(int32_t *)(cur + 0x54));                // 0x0050d77c = 1
    st.ret(hasModal ? *(int32_t *)(mgr + 0x300 + 0xa4) : 0);   // 0x0050d795 = 1
    st.ret(g_bSoftwareBlit_5b7fe4);
}

// 0x0050d7b0: the briefing screen's entry paths. g_pModalDialog_5b9a18 pinned
// non-zero skips ProcessBriefingInput 0x0050ebf0 (round-3 fault 76ec2700 was a
// CALL through sound-layer state that fixture cannot neutralize - with the
// 0x1600 manager pin the SOUND pair is clean: Sound_Stop 0x00520a60 returns
// early on [arg]==0, DestroyStream 0x00520bb0 takes its lock at mgr+0x88c).
// Arms: (a) g_mainMenuSel_5bd504 != 6 -> the Sound_Stop/Sound_DestroyStream
// early return at 0x0050d7d3; (b) == 6 with +0x09 (transition-done) = 0 ->
// StepBriefingOpenTransition 0x0050f430 (RE_REPLACE: the rebuilt body runs on
// both sides) and the JZ 0x0050da6e exit (or the briefingFrameCount clear +
// RET at 0x0050d81a when the step flips +0x09).
// M145-23 (this session) added the third arm the review row asked for: +0x09 = 1
// up front, the transition-done body 0x0050d824..0x0050da67. It runs with the
// 1998 callees kept clean by mocks: dirtyRectTracker self+0x178 = one crt_malloc
// (0x005230f0) block laid out {cap +0x00 = 4, per-page counts +0x04, pool-B bases
// +0x08, pool-A bases +0x0c} (CDirtyRectTracker_RestoreDirtyRectsFromSurface
// 0x004fee80 then sees counts[0] = 0 and stores 0 back; CDirtyRectTracker_Add-
// DirtyRect 0x004fed10 writes the statusBoxRect quad into both pools and takes
// counts[0] 0 -> 1 - its Explore_FatalErrorExit guards need counts[page] !=
// cap-1 AND g_nDrawPage_5b7bd4 > the page argument, so g_nBlitPage_5bc4d4 is
// pinned 0 and g_nDrawPage_5b7bd4 >= 1); self+0x1a0 (callout records) = a zeroed
// block so CTacticalMapScreen_RenderMapCalloutLabels 0x0050f890 returns on record
// byte 0 before any font call; g_pUiSkin_5bda78 = a zeroed 0x400 block so
// CTacticalMapScreen_RenderBriefingScrollArrows 0x0050f780 reads [+0x310]/
// [+0x34c] safely and hands those dwords to the recorded +0x14 stub; and
// g_pBackBuffer_5fe230 = the st.buf(6) object on the st.buf(5) surface vtable
// (the slot +0x1c BltFast at 0x0050d907 is unconditional; the stub records only).
// The heap addresses in self+0x178 / self+0x1a0 are re-zeroed after the call
// (Q63: a per-side heap address inside a compared st.buf cell).
// KEPT OFF in that arm: CSpriteSurface_BlitTransparentTo 0x00503550 (needs the
// loaded sheet surfaces - the same cap as the 0x0050b6a0 test), reached by
// self+0x40 < g_nDrawPage_5b7bd4 (so unk_40 starts >= it) and by the hover
// branches (self+0x58 bits pinned 0, hoverActionId drawn 2..10, never 1/0xb);
// that also keeps the tooltipText argument of Tooltip_UpdateHover 0x004e90d0 NULL,
// which is what keeps its GetTickCount legs (NONDET, Q115(a)) cold.
// The transition-step arm still shows the 0x0050f002 fault (the unhooked 1998
// CTacticalMapScreen_RenderMissionObjectivesList 0x0050efd0 through StepBriefing-
// OpenTransition's draw), paired on both sides. The scroll block (0x0050d850 FSUB
// dword [0x0053db9c] = -0.2f: FST 0x0050d85c keeps the 80-bit copy for the top
// ftol, the rounded FST'd [ESP+0x10] copy feeds the bottom at 0x0050d87d) is now
// driven by BOTH arms of +0x0a.
RE_SELFTEST(0x0050d7b0, "CTacticalMapScreen_UpdateAndRenderMissionBriefing", 72)
{
    st_popup_font_fixture(st);
    uint8_t *mgr = st_tacmap_soundpin(st);           // no second st.buf(1) request!
    st.ignore(0x0056f920, 0x400);
    st.ignore(0x005bf078, 0x4000);
    st.ignore(0x005bb2b8, 0x4000);
    st.ignore(0x005efa34, 0x400);
    *(void **)(uintptr_t)0x005ef324 = 0;
    *(void **)(uintptr_t)0x005b9a18 = (void *)(mgr + 0x200);   // modal -> no input call
    g_pCursorGallery_5b78dc = 0;                     // SetCursorStyle NULL-guard
    int arm = (int)st.range(0, 2);                   // 0 = sound pair, 1 = transition, 2 = body
    g_mainMenuSel_5bd504 = arm == 0 ? (int32_t)st.range(0, 5) : 6;
    g_bCursorStyleTouched_5bb404 = (uint8_t)st.range(0, 1);
    uint8_t *self = (uint8_t *)st.buf(0, 0x400);
    memset(self, 0, 0x400);
    self[0x09] = (uint8_t)(arm == 2);                // M145-23: arm 2 = transition done
    self[0x0a] = (uint8_t)st.range(0, 1);            // briefingScrollDone
    self[0x10] = arm == 2 ? (uint8_t)st.range(2, 10) // keep the 0x00503550 hover legs cold
                          : (uint8_t)st.range(0, 12);// hoverActionId
    *(uint32_t *)(self + 0x58) = arm == 2 ? 0u : (uint32_t)st.range(0, 3);
    uint8_t *trk = 0, *recs = 0, *skin = 0;
    if (arm == 2) {
        // Mock back buffer on the surface vtable (the fixture already owns slots
        // 5/6; re-requesting them re-zeroes them, so the vt pointer is written
        // back before any object points at it again). Only arm 2 needs it: arms
        // 0/1 return before the first surface call, and pinning it there would
        // change what the transition-step draw reaches.
        void **vt = st_sfc_vtbl(st, 5);
        uint8_t *bb = (uint8_t *)st.buf(6, 8);
        *(void **)bb = vt;
        g_pBackBuffer_5fe230 = (IDirectDrawSurface3 *)(void *)bb;
        // CDirtyRectTracker mock + its counts/base arrays + the two 64-byte rect
        // pools in one block (all heap: only self+0x178 is a compared cell).
        trk = (uint8_t *)ST_TCM_MALLOC(0x100);
        recs = (uint8_t *)ST_TCM_MALLOC(0x28);       // callout records (byte 0 -> return)
        skin = (uint8_t *)ST_TCM_MALLOC(0x400);      // g_pUiSkin_5bda78 reads +0x310..+0x360
        if (trk) {
            memset(trk, 0, 0x100);
            *(int32_t *)(trk + 0x00) = 4;            // capacity (AddDirtyRect guard)
            *(void **)(trk + 0x04) = trk + 0x10;     // per-page counts
            *(void **)(trk + 0x08) = trk + 0x20;     // per-page pool-B bases
            *(void **)(trk + 0x0c) = trk + 0x30;     // per-page pool-A bases
            *(void **)(trk + 0x20) = trk + 0x90;     // page 0 pool B
            *(void **)(trk + 0x30) = trk + 0x50;     // page 0 pool A
        }
        if (recs) memset(recs, 0, 0x28);
        if (skin) memset(skin, 0, 0x400);
        *(void **)(self + 0x178) = trk;              // dirtyRectTracker
        *(void **)(self + 0x1a0) = recs;             // callout records
        *(void **)(uintptr_t)0x005bda78 = skin;      // ignored window anyway
        g_nBlitPage_5bc4d4 = 0;                      // page index of both tracker calls
        g_nDrawPage_5b7bd4 = (uint8_t)st.range(1, 3);// must be > blitPage (FatalError guard)
        *(int32_t *)(self + 0x40) =                  // >= it: skips 0x00503550 + 0x0050efd0
            (int32_t)g_nDrawPage_5b7bd4 + (int32_t)st.range(0, 2);
    } else {
        *(int32_t *)(self + 0x40) = (int32_t)st.range(0, 4);   // unk_40 vs g_nDrawPage
        g_nDrawPage_5b7bd4 = (uint8_t)st.range(0, 3);
    }
    typedef void (__attribute__((thiscall)) *Upd_t)(void *);
    st.call<Upd_t>(self);
    *(void **)(self + 0x178) = 0;                    // Q63: per-side heap address
    *(void **)(self + 0x1a0) = 0;
    if (trk) ST_TCM_FREE(trk);
    if (recs) ST_TCM_FREE(recs);
    if (skin) ST_TCM_FREE(skin);
    st.ret(*(float *)(self + 0x94));                 // the FSUB result (rounded slot)
    st.ret(*(float *)(self + 0x98));
    st.ret(*(int32_t *)(self + 0xd8));               // briefingTextRect.top
    st.ret(*(int32_t *)(self + 0xe0));               // .bottom
    st.ret(self[0x0a]);                              // scroll-done store 0x0050d8a8
    st.ret(*(int32_t *)(self + 0x40));               // unk_40++ / reset 0x0050da67
    st.ret(self[0x0b]);                              // 0x0050f780 up-arrow flag
    st.ret(self[0x0c]);                              // .down-arrow flag
    st.ret(g_bCursorStyleTouched_5bb404);
}

// RE_SELFTEST_SKIP(0x0050c300): CTacticalMapScreen_Construct - the ctor ALWAYS
// tail-calls CTacticalMapScreen_InitializeAssetsAndLayout 0x0050c510 (0x0050c3a4),
// and every arm of that function reaches the DaveArchive 0x005bf078 chunk path:
// the six SpriteSheet_Load3 0x00502f80 calls (ids 1,5,3,7,0xb,9 at 0x0050c54f..
// 0x0050c5b3) and LoadWorldMapBackground 0x0050cae0 (also in the isInitialized
// != 0 early-return arm at 0x0050c52f). With the archive zeroed (st.ignore) the
// 1998 CDaveArchive_GetOrLoadChunkData 0x004fe480 faults at 0x004fe4a1
// (`MOV ECX,[EAX+0x12]`, entry = [this+0xe0] + idx*24 = 0; head disasm this
// session) on BOTH sides - all 12 probe cases faulted identically in every
// round (logs/maya_progress.md 538). A synthetic chunk table ([0x005bf078+0xe0]
// -> 24-byte entries with +0x12 = 1 / +0x16 = zeroed data) still faults there:
// the world-map chunk index runs past the pinned table, and a real one needs
// the whole LZH/directory graph (the M136r pieces). Layout arithmetic stays
// untested by the self-test; it is covered in-game by the W11 I35 A/B (the
// tactical map screen). The C mirrors of BOTH functions were re-read against
// the asm this session (rect offsets +0xb4..+0x120, the 80-bit kx vs the
// 32-bit ky [ESP+0xc] slot, briefingPanel.bottom = (([+0x100]-[+0xf8])*3)<<1,
// the fog ctor args from the map-surface +0x338/+0x33c words, the QuickSurface
// trio at +0x3b0/3b4/3b8) - no discrepancy found (asm-read).
// RE_SELFTEST_SKIP(0x0050c510): CTacticalMapScreen_InitializeAssetsAndLayout -
// same blocker as 0x0050c300 (the DaveArchive chunk path above): the function
// is only callable through that path, so no arm of the layout/scale block can
// complete headless; the probe evidence and in-game plan are in the row
// above.

// ---------------------------------------------------------------------------
// M136v chunk 4 (session 539): the radar/fog blit half (0x0050e6c0 /
// 0x0050e110 / 0x0050e760 / 0x0050db40). The surface trio uses the existing
// mock-vtable machinery (st_sfc_vtbl + g_stLockBuf/g_stPitch); Lock = slot
// +0x64, Unlock = +0x80, Blt = +0x14 (all stubs above, SAME native code for
// both engines - the selftest installs no hooks on the side-0 run, so the
// 1998 body calls the mock vtable exactly like the rebuild does).
// ---------------------------------------------------------------------------

// Backbuffer + lock buffer pinned small: g_stPitch 64 bytes keeps every blit
// write of these tests inside the 0x8000 metrics buffer (worst case for
// 0x0050db40: arrow py 62 * 64 + px 60 * 2 ~= 4100). Returns the mock vtable
// so callers can point more surface objects at it (slot 7 stays free).
static void **st_tacmap_surfpin(re_st_ctx &st)
{
    void **vt = st_sfc_vtbl(st, 5);
    uint8_t *m = (uint8_t *)st.buf(3, 0x8000);
    st.fill(m, 0x8000);
    g_stLockBuf = m;
    g_stPitch = 64;
    uint8_t *bb = (uint8_t *)st.buf(6, 8);
    *(void **)bb = vt;
    g_pBackBuffer_5fe230 = (IDirectDrawSurface3 *)(void *)bb;
    return vt;
}

// 0x0050e6c0 (pack asm THIS session): thiscall(self, float radius), RET 4.
// +0x5c scaleX_5c * radius -> CALL 0x005283d0 (__ftol) -> +0x3c
// radarRadiusMaskUnits; +0x64 = the arg dword verbatim (0x0050e6cf EAX is
// the raw arg1 load, NOT the ftol result - the mirror is right). +0x20
// radarMaskPitch = (int16)(((uint16)units + 1) << 1) (MOV CX,[+0x3c]; INC CX;
// SHL ECX,1 stores the WORD but ECX's high bits came from the zero-extended
// MOV CX read - value = ((units+1)*2) mod 65536). Old mask (TEST [+0x1c]) is
// Mem_Free'd (0x0050e6ee, ADD ESP,4); the new size is MOVSX([+0x20]) ^ 2
// (IMUL at 0x0050e6fc), Mem_Alloc'd, zeroed with REP STOSD+STOSB and drawn
// by RasterizeCircleOutlineMask(self,+0x1c,+0x20 r,r,r at 0x0050e735) then
// FillRasterizedCircleInteriorMask(...,pitch,pitch,r,r,r at 0x0050e74c) -
// both already armed above. Inputs keep units in 0..~21: scale >= 0
// (a NEGATIVE units makes pitch negative, the MOVSX IMUL size positive, and
// the r=pitch^2 buffer then receives writes at (r +- k)*pitch with cx=cy=r
// >= 0 - in-bounds but only because pitch>0; scale < 0 would also make the
// cx/cy arguments negative and the outline writes unbounded. The shipped
// arms keep scale >= 0; that is a documented coverage gap, not a crash.)
// mask+0x1c is heap -> st.ret(mask!=0) then zero it in self (Q63).
RE_SELFTEST(0x0050e6c0, "CTacticalMapScreen_BuildRadarCircleMask", 48)
{
    st.ignore(0x0056f920, 0x400);
    uint8_t *self = (uint8_t *)st.buf(0, 0x400);
    memset(self, 0, 0x400);
    if (st.range(0, 1)) {                    // old-mask free arm
        void *old = ST_TCM_MALLOC(0x20);
        memset(old, 0, 0x20);
        *(void **)(self + 0x1c) = old;
    }
    // scale >= 0 and (negative rad only with scale == 0) keep units >= 0:
    // units < 0 -> pitch = ((int16)(units+1))*2 < 0, and RasterizeCircle-
    // OutlineMask would write its 8-per-iteration pattern through negative
    // row bases of the (pitch^2) block - heap corruption outside the guard
    // (the documented uncaught-crash class). Gap noted in the header.
    int sarm = (int)st.range(0, 2);
    float scale = sarm == 0 ? 0.0f
                : (float)st.range(1, 2) + (float)(st.rand() & 0xffu) * (1.0f / 256.0f);
    float rad = (float)(int32_t)st.range(0, 7)
              + (float)(st.rand() & 0xffffu) * (1.0f / 65536.0f);
    if (scale == 0.0f && st.range(0, 1)) rad = -rad;   // ftol(0*-x) = 0
    *(float *)(self + 0x5c) = scale;
    typedef void (__attribute__((thiscall)) *BuildMask_t)(void *, float);
    st.call<BuildMask_t>(self, rad);
    void *mask = *(void **)(self + 0x1c);
    st.ret(mask != 0);
    st.ret(*(int32_t *)(self + 0x3c));       // radarRadiusMaskUnits
    st.ret(*(int16_t *)(self + 0x20));       // radarMaskPitch
    st.ret_bytes(self + 0x64, 4);            // raw arg bits (float-free copy)
    *(void **)(self + 0x1c) = 0;             // sanitize the heap pointer
    if (mask) ST_TCM_FREE(mask);
}

// 0x0050e110 (pack asm THIS session): thiscall(self, float worldX, float
// worldZ), RET 8 (0x0050e2d2). Projection: iOriginX = ftol((float)ORIGIN_X
// [worldId*36 + 0x558648] * [+0x9c]) (0x0050e12b FILD / 0x0050e133 FMUL),
// iWorldX = ftol([+0x5c] * arg1) (0x0050e13e FLD [+0x5c] / 0x0050e141 FMUL
// [E+0x4]); px = iWorldX - iOriginX + ([+0x338] SAR 1) (0x0050e16b); the
// Z side mirrors it at 0x0050e15d..0x0050e192 (px/py are the .data origin
// words 0x00558648/0x0055864a for biome 0, writable - the test pins them).
// Radar block 0x0050e19c..0x0050e1cb (M144-11, session 592): fArm 0..2 keep
// g_pFocusObj_5b6ed0 NULL (CRadarDisplay_UpdateEffectiveRangeAndScale 0x0048b960
// head 0048b960 `MOV EAX,[0x005bde80]` / TEST / JZ RET 0x4 with the camera chain
// NULL, so the callee never touches the object). fArm 3..5 pin it to an st.buf(5)
// mock with int16 [+6] = 0..8 (MOVSX at 0x0050e1a9); the FILD/FST (0x0050e1b1/
// 0x0050e1b5) -> FCOMP [+0x64] gate is then driven three ways: +0x64 = quiet NaN
// (unordered -> C3=1 -> JNZ skips the mask rebuild: THIS is the arm the fix of
// tacmap.cpp:1892 makes sides agree), +0x64 == float(fr) (equal -> skip), +0x64
// == float(fr)+3 (ordered unequal -> CTacticalMapScreen_BuildRadarCircleMask
// 0x0050e6c0 runs as 1998 code on both sides; old mask pinned 0 so the Mem_Free
// 0x0050e6ee is skipped, new heap mask derived st.ret(m!=0) and zeroed+freed in
// self+0x1c after the call, and [+0x5c] pinned >= 0 for fArm 5 - negative units
// corrupt the pitch^2 mask block, same cap as RE_SELFTEST(0x0050e6c0)).
// EARLY RETURN 0x0050e1cf..0x0050e1e4: CMP ESI,[+0x6c] / CMP EDI,[+0x70] then
// FLD [+0x64]; FCOMP [+0x68]; TEST AH,0x40; JNZ 0x0050e2cd - 0x0050e2cd is
// the POP/RET 8 epilogue, and C3 (AH bit6) is set on EQUAL *OR UNORDERED*
// (memory: x87-fcom-flags-cmp-style). The mirror said "JNZ->work" and tested
// float == -> NaN CONTINUED on the rebuilt side while 1998 returns: session
// 539 fixed the mirror to (px== && py== && !((a<b)||(b<a))). Arms: fArm 0
// pins [+0x64] = quiet NaN / [+0x68] = 1.0f with px==stored && py==stored -
// 1998 returns (no writes), so the fix is what makes the sides agree; fArm 1
// equal bits; fArm 2 [+0x64] = sNaN 0xFF800001 with the centers forced
// UNEQUAL (first CMP jumps to 0x0050e1ea) -> the +0x64 -> +0x68 store runs
// (0x0050e1ea MOV ECX,[+0x64] / 0x0050e1f0 MOV [+0x68],ECX = RAW dword copy,
// the sNaN payload must survive - memory: float-assignment-can-quiet-snan;
// mirror switched to memcpy for that reason).
// The span loop 0x0050e248..0x0050e2cb walks the mask (st.buf, never written
// here); maskDim = MOVSX [+0x20] = 16, units = [+0x3c]; every deref index is
// (startY + k)*maskDim + startX with startY < endY <= maskDim and
// startX <= col < endX <= maskDim -> inside the 256-byte mask (when the loop
// is entered at all; negative endY just skips it). fogOfWarMap +0x19c = heap
// fog with rows all NULL (ctor 0x00504010 zeroes its rows): RevealScanline-
// Span 0x00504140 reads rowCount [+0x8], stores rows[r] = NULL into fog+0x0c
// and returns - node-graph arms stay with its own st_sprite test.
RE_SELFTEST(0x0050e110, "CTacticalMapScreen_RevealRadarCircleInFogOfWar", 60)
{
    st.ignore(0x0056f920, 0x400);
    *(void **)(uintptr_t)0x005b6ed0 = 0;                       // g_pFocusObj_5b6ed0
    *(int16_t *)(uintptr_t)0x00558648 = (int16_t)((int32_t)st.range(0, 16) - 8);
    *(int16_t *)(uintptr_t)0x0055864a = (int16_t)((int32_t)st.range(0, 16) - 8);
    g_nScreenWidth_5b75e0 = (int16_t)st.range(0, 32);
    g_nScreenHeight_5b7834 = (int16_t)st.range(0, 32);
    uint8_t *self = (uint8_t *)st.buf(0, 0x400);
    memset(self, 0, 0x400);
    int fArm = (int)st.range(0, 5);
    // fArm 5 lets the callee rebuild the mask (units = ftol([+0x5c]*radius),
    // pitch = (units+1)*2): keep units >= 0 there, as documented for the
    // 0x0050e6c0 test (negative pitch corrupts the pitch^2 heap block).
    float s5c = fArm == 5 ? (float)(int32_t)st.range(0, 2)
                          : (float)(int32_t)((int32_t)st.range(0, 4) - 2);
    float s60 = (float)(int32_t)((int32_t)st.range(0, 4) - 2);
    float s9c = (float)(int32_t)((int32_t)st.range(0, 2) - 1), sa0 = (float)(int32_t)((int32_t)st.range(0, 2) - 1);
    *(float *)(self + 0x5c) = s5c;  *(float *)(self + 0x60) = s60;
    *(float *)(self + 0x9c) = s9c;  *(float *)(self + 0xa0) = sa0;
    *(int32_t *)(self + 0x338) = 8; *(int32_t *)(self + 0x33c) = 8;
    *(int32_t *)(self + 0x3c) = (int32_t)st.range(0, 15);
    *(uint16_t *)(self + 0x20) = 16;
    uint8_t *mask = (uint8_t *)st.buf(4, 256);
    st.fill(mask, 256);
    *(void **)(self + 0x1c) = mask;
    uint32_t rwBits, rpBits;
    *(void **)(uintptr_t)0x005bde80 = 0;              // 0x0048b960 head: NULL -> RET 0x4
    if (fArm <= 2) {
        if (fArm == 0)      { rwBits = 0x7FC00001u; rpBits = 0x3F800000u; }
        else if (fArm == 1) { rwBits = st.rand();   rpBits = rwBits; }
        else                { rwBits = 0xFF800001u; rpBits = 0u; }
    } else {
        rpBits = 0u;
        int fr = (int)st.range(0, 8);                 // focus mock int16 [+6] (0x0050e1a9)
        uint8_t *focus = (uint8_t *)st.buf(5, 0x10);  // fresh zeroed slot
        *(int16_t *)(focus + 6) = (int16_t)fr;
        *(void **)(uintptr_t)0x005b6ed0 = focus;      // g_pFocusObj_5b6ed0
        if (fArm == 3) {                              // +0x64 qNaN: unordered, skip
            rwBits = 0x7FC00001u;
        } else if (fArm == 4) {                       // +0x64 == float(fr): equal, skip
            float f4 = (float)fr;
            memcpy(&rwBits, &f4, 4);
        } else {                                      // fArm 5: ordered unequal -> rebuild
            float f5 = (float)fr + 3.0f;
            memcpy(&rwBits, &f5, 4);
            *(void **)(self + 0x1c) = 0;              // old mask NULL: 0x0050e6e5 JZ
        }
    }
    *(uint32_t *)(self + 0x64) = rwBits;
    *(uint32_t *)(self + 0x68) = rpBits;
    float wx = (float)(int32_t)((int32_t)st.range(0, 16) - 8) + (float)(st.rand() & 0xffu) * (1.0f / 256.0f);
    float wz = (float)(int32_t)((int32_t)st.range(0, 16) - 8) + (float)(st.rand() & 0xffu) * (1.0f / 256.0f);
    int32_t oX = *(int16_t *)(uintptr_t)0x00558648;
    int32_t oZ = *(int16_t *)(uintptr_t)0x0055864a;
    int32_t px = (int32_t)((long double)s5c * (long double)wx)
               - (int32_t)((long double)oX * (long double)s9c) + (8 >> 1);
    int32_t py = (int32_t)((long double)oZ * (long double)sa0)
               - (int32_t)((long double)s60 * (long double)wz) + (8 >> 1);
    // (FILD int -> 80-bit exact; the products are the 80-bit FMUL results
    // truncated by ftol - the (long double) casts reproduce that order;
    // px/py match the asm's ESI/EDI arithmetic 0x0050e163/0x0050e188.)
    if (fArm == 2) {                       // centers unequal -> raw-copy arm
        *(int32_t *)(self + 0x6c) = px + 1;
        *(int32_t *)(self + 0x70) = py + 1;
    } else {
        int eqArm = (int)st.range(0, 1);
        *(int32_t *)(self + 0x6c) = eqArm ? px : (int32_t)st.rand();
        *(int32_t *)(self + 0x70) = eqArm ? py : (int32_t)st.rand();
    }
    uint8_t *fog = (uint8_t *)ST_TCM_MALLOC(0x1c);
    memset(fog, 0, 0x1c);
    typedef void *(__attribute__((thiscall)) *FogCtor_t)(void *, int, int, int);
    ((FogCtor_t)(uintptr_t)0x00504010)(fog, 8, 0, 16);   // rows zeroed, as in
                                                         // the 0x0050ca80 test
    *(void **)(self + 0x19c) = fog;
    typedef void (__attribute__((thiscall)) *Reveal_t)(void *, float, float);
    st.call<Reveal_t>(self, wx, wz);
    if (fArm == 5) {                       // callee Mem_Alloc'd a fresh mask (0x0050e700)
        void *m = *(void **)(self + 0x1c);
        st.ret(m != 0);
        *(void **)(self + 0x1c) = 0;       // side-specific heap cell -> zero before compare
        if (m) ST_TCM_FREE(m);
    }
    st.ret(*(int32_t *)(self + 0x6c));
    st.ret(*(int32_t *)(self + 0x70));
    st.ret_bytes(self + 0x68, 4);                        // raw prev bits (NaN
                                                         // payload / untouched)
    *(void **)(self + 0x19c) = 0;                        // sanitize heap ptr
    ST_TCM_FREE(fog);
}

// 0x0050e760 (pack asm THIS session): thiscall(self, int px, int py), RET 8.
// bpp scale = (g_wPixelBpp_5bb3fc == 0x10) + 1 (0x0050e780 SETZ AL / INC EAX
// / AND 0xff -> 1 for 8bpp and anything-not-16, 2 for 16bpp; the byte/word
// arm is picked by CMP word,8 / JNZ 0x0050e8ef at 0x0050e884). r = WORD
// [+0x3c]; minX = max(px - r, 0) as (int16) (0x0050e783 SUB / TEST BX / JGE
// / XOR), maxX = min((int16)(px + r), [+0x338]) (0x0050e79c ADD / MOVSX CX /
// CMP EAX,ESI / JLE / MOV CX,word[+0x338] - the clamp keeps CX as the WORD);
// same pair on Y (+0x33c). spanX = (int16)(maxX - minX), spanY = (int16)
// (maxY - minY) (0x0050e7d2/0x0050e7d4, MOVSX at 0x0050e8a9/0x0050e88a).
// pMaskRow = [+0x1c] + MOVSX(minY - py + r) * MOVSX [+0x20] + MOVSX(minX -
// px + r) (0x0050e7de..0x0050e814). Lock pair: LockSurfaceAndGetPixelsWith-
// Desc([0x005fe230]) at 0x0050e816 then ([+0x314]) at 0x0050e85e; strides
// desc+0x10; dest start = bits + (rcDest.left + minX)*bpp + (rcDest.top +
// minY)*pitch1 (0x0050e831..0x0050e856), src start = bits + minX*bpp +
// minY*pitch2 (0x0050e863..0x0050e87a). The 8bpp inner loop copies ONE byte
// per column when mask byte != 0 and advances d/s by bpp, m by 1 (0x0050e8ac
// ..0x0050e8bf); the 16bpp twin copies a WORD (0x0050e90d..0x0050e921).
// Row step: dest += pitch1, src += pitch2, mask += MOVSX [+0x20] RE-READ
// each row (0x0050e8d8 / 0x0050e938). Epilogue unlocks [0x005fe230] vtable
// +0x80 FIRST, then [+0x314] (0x0050e94f/0x0050e96e).
// Bounds: r <= 7 (mask max index 15*16+15 < 256 at slot 1's 512 bytes),
// px/py -10..26, width/height 16, rcDest 0..4, g_stPitch 64 -> max metrics
// write (4+16)*64 + (4+16)*2 = 1344 < 0x8000 (both surfaces lock to the same
// g_stLockBuf - overlapping src/dst is fine, the stub is the same native
// code on both sides). No st.ret: self/mask/metrics are all st.buf slots and
// auto-compared.
RE_SELFTEST(0x0050e760, "CTacticalMapScreen_BlitClearRadarCircle", 60)
{
    st.ignore(0x0056f920, 0x400);
    void **vt = st_tacmap_surfpin(st);
    int barm = (int)st.range(0, 2);
    g_wPixelBpp_5bb3fc = (uint16_t)(barm == 0 ? 0x10 : barm == 1 ? 8 : 32);
    uint8_t *self = (uint8_t *)st.buf(0, 0x400);
    memset(self, 0, 0x400);
    int r = (int)st.range(0, 7);
    *(uint16_t *)(self + 0x3c) = (uint16_t)r;
    *(uint16_t *)(self + 0x20) = (uint16_t)(2 * r + 2);
    uint8_t *mask = (uint8_t *)st.buf(1, 512);
    st.fill(mask, 512);
    *(void **)(self + 0x1c) = mask;
    *(int32_t *)(self + 0x338) = 16;
    *(int32_t *)(self + 0x33c) = 16;
    *(int32_t *)(self + 0x318) = (int32_t)st.range(0, 4);
    *(int32_t *)(self + 0x31c) = (int32_t)st.range(0, 4);
    uint8_t *s314 = (uint8_t *)st.buf(7, 8);
    *(void **)s314 = vt;
    *(void **)(self + 0x314) = s314;
    int32_t px = (int32_t)((int32_t)st.range(0, 36) - 10), py = (int32_t)((int32_t)st.range(0, 36) - 10);
    typedef void (__attribute__((thiscall)) *BlitClear_t)(void *, int32_t, int32_t);
    st.call<BlitClear_t>(self, px, py);
}

// 0x0050db40 (pack asm THIS session): thiscall(self, float worldX, float
// worldZ, float heading, uint16 color), RET 0x10 (0x0050de60/0x0050def9).
// Two 12-point blip stampings: centre at (px,py) and the heading-rotated
// arrow at (arrowPx,arrowPy), pixels from the .data blip tables 0x0056eae0..
// 0x0056ebb7 (read_memory THIS session: X/Y offsets all within -1..2, the
// colour mask dwords 0/1; 12 blip + 5 arrow points). The x87 chains (dx80 =
// (worldX - (int16)([+0x26] SAR 1)); the cancelling dz = FILD(scroll[+0x22])
// + wz - wz; FastMath_Cos pair 0x004ada30 for heading and heading-FLT_PI*
// FLT_HALF) are mirrored above and were re-read against the asm at M140i-12;
// this test is their differential. 16bpp arm writes WORDS (0x0050dde1/0x0050
// ddf2), the 8/else arms BYTES with colour = LOW BYTE only (0x0050de8b MOV
// BL). No NULL check on LockSurfaceAndGetPixelsWithDesc's result (0x0050ddb8
// stores EAX straight). Unlock [0x005fe230] +0x80 only (both arms).
// Bounds: scale words +-2, world +-8.x, origins +-8, scroll +-16, width/
// height 8 -> |px|,|py| <= 44, |arrowPx|,|arrowPy| <= ~64; with g_stPitch 64
// the worst byte is (64+2)*64 + (64+2)*2 = 4284 < 0x8000.
RE_SELFTEST(0x0050db40, "CTacticalMapScreen_DrawFortressDirectionIndicator", 60)
{
    st.ignore(0x0056f920, 0x400);
    st_tacmap_surfpin(st);
    *(int16_t *)(uintptr_t)0x00558648 = (int16_t)((int32_t)st.range(0, 16) - 8);   // origin words
    *(int16_t *)(uintptr_t)0x0055864a = (int16_t)((int32_t)st.range(0, 16) - 8);   // (biome 0)
    int barm = (int)st.range(0, 2);
    g_wPixelBpp_5bb3fc = (uint16_t)(barm == 0 ? 0x10 : barm == 1 ? 8 : 32);
    uint8_t *self = (uint8_t *)st.buf(0, 0x400);
    memset(self, 0, 0x400);
    *(int32_t *)(self + 0x50) = 0;                                   // worldId
    *(uint16_t *)(self + 0x26) = (uint16_t)(int16_t)((int32_t)st.range(0, 32) - 16);
    *(uint16_t *)(self + 0x28) = (uint16_t)(int16_t)((int32_t)st.range(0, 32) - 16);
    *(uint16_t *)(self + 0x22) = (uint16_t)(int16_t)((int32_t)st.range(0, 32) - 16); // scroll
    *(float *)(self + 0x5c) = (float)(int32_t)((int32_t)st.range(0, 4) - 2);
    *(float *)(self + 0x60) = (float)(int32_t)((int32_t)st.range(0, 4) - 2);
    *(float *)(self + 0x9c) = (float)(int32_t)((int32_t)st.range(0, 2) - 1);
    *(float *)(self + 0xa0) = (float)(int32_t)((int32_t)st.range(0, 2) - 1);
    *(int32_t *)(self + 0x338) = 8;
    *(int32_t *)(self + 0x33c) = 8;
    *(int32_t *)(self + 0x318) = 0;                                  // rcDest
    *(int32_t *)(self + 0x31c) = 0;
    *(uint16_t *)(self + 0x2a) = (uint16_t)st.rand();                // fallback
    float wx = (float)(int32_t)((int32_t)st.range(0, 16) - 8) + (float)(st.rand() & 0xffu) * (1.0f / 256.0f);
    float wz = (float)(int32_t)((int32_t)st.range(0, 16) - 8) + (float)(st.rand() & 0xffu) * (1.0f / 256.0f);
    float hd = (float)(int32_t)((int32_t)st.range(0, 24) - 12) + (float)(st.rand() & 0xffffu) * (1.0f / 65536.0f);
    uint16_t col = (uint16_t)st.rand();
    typedef void (__attribute__((thiscall)) *DrawBlip_t)(
        void *, float, float, float, uint16_t);
    st.call<DrawBlip_t>(self, wx, wz, hd, col);
}

// 0x0050e990 (pack asm THIS session): thiscall(self), plain RET 0x0050ebee.
// +0x54 = [+0x58]; +0x58 = 0 (0x0050e996..0x0050e9a2). Surf_260 rcDest
// +0x264(left)/+0x268(top)/+0x26c(right)/+0x270(bottom) strict-inside test
// of g_CursorX/Y_5b7874/78 (JLE/JGE -> 0x0050ea4b, which sets EBP=1 and
// skips the [+0x58]=1 store): inside -> [+0x58]=1 (0x0050e9e9) and
// FM_GetLeftPress(0x5b9cdc,0,0,0) at 0x0050e9ec - the event bit is
// g_SnapPressMods_5ee710 & 1 (st_mpsetup.cpp:374 pattern; FM_GetLeftPress
// is hooked -> the mirror's snap_get reads the same VA both modes).
// Click tail (0x0050e9f5..0x0050ea49): [self+0x1]=0, SoundPlayChannel
// (g_SoundMgr_5b78c8, 0x9c) - free entry via st_tacmap_soundpin, Set-
// CursorStyle(0x005b78dc=0 -> NULL-guard, no [+0x5bb404] store), software
// cursor stores ([0x00574be0]+0x94=0 then global RE-READ +0x54=1), FM_Clear-
// Mouse 0x004e19e0 (writes the .data mouse records; identical .data image
// both sides) and [0x00573bbc]+0xa4=1 when the global is non-zero.
// Hover chain 0x0050ea50: CL=[+0x0d]; [+0x0d]=0xff; [+0x0e]=CL; marker loop
// count = [g_wCurrentBiomeId(0x005bb400 sign-extended)*24 + 0x0056d674]
// (.data, pinned by the body - list_segments: .data rw 0x0053f000..0x005ff56b),
// rects at +0x124 stride 0x10 (EDI starts +0x12c: left=[EDI-8], right=[EDI],
// top=[EDI-4], bottom=[EDI+4]), hit -> [+0x0d]=BL, SetCursorStyle(,1).
// 0x0050eac8: [+0x0e] != [+0x0d] -> +0x40=0. Then AL=byte[+0x54], DX=word
// [+0x3a], [+0x38]=DX, [+0x3a]=0xffff; (AL&1 && !(byte[+0x58]&1)) -> Add-
// DirtyRect(self+0x178, &self+0x264, page 0, 0) 0x004fed10 and, when
// g_nDrawPage_5b7bd4 == 2 (pinned), the page-1 twin (PUSH EBP=1). Tracker
// mock (font.cpp:819 layout): +0x00 maxRects=2, +0x04 counts int32[2],
// +0x08 srcRects RECT*[2], +0x0c dstRects RECT*[2] - all inside the mgr
// st.buf so the writes are auto-compared; counts[pg]==maxRects-1 before the
// increment is the FatalError arm (kept cold: each fresh case starts 0).
// WasKeyPressed(0x1b / 0x4d, EDX=EBP=1) 0x004e4780: alt mode g_bUseAltInput-
// Buffer(0x005eeffc)!=0 scans g_AltInputFrameCurr 0x005eefe8[4] vs
// g_AltInputFramePrev 0x005eefec[4] for "in this frame, not last" -> the
// body plants 0x1b/0x4d sometimes; a hit runs the SAME click tail (EBP is 1
// on every path, so the modal/cursor stores run identically).
RE_SELFTEST(0x0050e990, "CTacticalMapScreen_ProcessInput", 60)
{
    st.ignore(0x0056f920, 0x400);
    // Sub-regions live BELOW mgr+0x394 (the channel-table pointer soundpin
    // writes) - a memset that reached 0x394 wiped it and every tail then
    // faulted at 0x00522115 (SoundPlayChannel MOV EDX,[mgr+0x394] = 0);
    // session 539 debug run proved exactly that (47/60 -> 2/60 with the
    // tails off).
    uint8_t *mgr = st_tacmap_soundpin(st);
    uint8_t *cur = mgr + 0x100;                      // g_pSoftwareCursorManager
    uint8_t *modal = mgr + 0x200;                    // g_pModal573bbc
    uint8_t *trk = mgr + 0x240;                      // tracker header
    memset(cur, 0, 0x290);
    *(uint32_t *)(trk + 0x00) = 2;                   // maxRects
    *(void **)(trk + 0x04) = mgr + 0x250;            // counts[2]
    *(void **)(trk + 0x08) = mgr + 0x258;            // srcRects page ptrs
    *(void **)(trk + 0x0c) = mgr + 0x260;            // dstRects page ptrs
    *(void **)(mgr + 0x258) = mgr + 0x268;           // src page 0 rects
    *(void **)(mgr + 0x25c) = mgr + 0x288;           // src page 1 rects
    *(void **)(mgr + 0x260) = mgr + 0x2a8;           // dst page 0
    *(void **)(mgr + 0x264) = mgr + 0x2c8;           // dst page 1
    *(void **)(uintptr_t)0x00574be0 = cur;
    *(void **)(uintptr_t)0x00573bbc =
        (void *)(st.range(0, 1) ? modal : 0);
    g_pCursorGallery_5b78dc = 0;
    g_nDrawPage_5b7bd4 = 2;
    g_CursorX_5b7874 = (int32_t)((int32_t)st.range(0, 60) - 30);
    g_CursorY_5b7878 = (int32_t)((int32_t)st.range(0, 60) - 30);
    g_bUseAltInputBuffer = 1;
    for (int i = 0; i < 4; ++i) {
        g_AltInputFrameCurr[i] = (uint8_t)(st.rand() & 0x7fu);
        g_AltInputFramePrev[i] = (uint8_t)(st.rand() & 0x7fu);
    }
    int keyArm = (int)st.range(0, 2);
    if (keyArm == 0) { g_AltInputFrameCurr[0] = 0x1b; g_AltInputFramePrev[0] = 0; }
    if (keyArm == 1) { g_AltInputFrameCurr[1] = 0x4d; g_AltInputFramePrev[1] = 0; }
    *(uint8_t *)(uintptr_t)0x005ee710 = (uint8_t)(st.range(0, 1));  // press.mods
    int biArm = (int)st.range(0, 1);
    *(int16_t *)(uintptr_t)0x005bb400 = (int16_t)(biArm ? 1 : 0);
    *(int32_t *)(uintptr_t)0x0056d674 = (int32_t)st.range(0, 3);
    *(int32_t *)(uintptr_t)(0x0056d674 + 24) = (int32_t)st.range(0, 3);
    uint8_t *self = (uint8_t *)st.buf(0, 0x400);
    memset(self, 0, 0x400);
    *(int32_t *)(self + 0x264) = 10; *(int32_t *)(self + 0x268) = 10;
    *(int32_t *)(self + 0x26c) = 20; *(int32_t *)(self + 0x270) = 20;
    int nmark = (int)st.range(0, 3);
    for (int i = 0; i < nmark; ++i) {           // marker i at +0x124+16i
        int lx = 10 + i * 10, ty = 10 + i * 5;
        *(int32_t *)(self + 0x124 + 0x10 * i) = lx;
        *(int32_t *)(self + 0x128 + 0x10 * i) = ty;
        *(int32_t *)(self + 0x12c + 0x10 * i) = lx + 5;
        *(int32_t *)(self + 0x130 + 0x10 * i) = ty + 5;
    }
    self[0x0d] = (uint8_t)st.rand(); self[0x0e] = (uint8_t)st.rand();
    *(uint32_t *)(self + 0x54) = st.range(0, 3);
    *(uint32_t *)(self + 0x58) = st.range(0, 3);
    *(uint16_t *)(self + 0x3a) = (uint16_t)st.rand();
    *(uint16_t *)(self + 0x38) = (uint16_t)st.rand();
    *(int32_t *)(self + 0x40) = (int32_t)st.rand();
    self[0x01] = (uint8_t)st.rand();
    *(void **)(self + 0x178) = trk;                      // NULL arm: st.range
    if (st.range(0, 7) == 0) *(void **)(self + 0x178) = 0;
    typedef void (__attribute__((thiscall)) *ProcInput_t)(void *);
    st.call<ProcInput_t>(self);
}

// 0x0050e2e0 (pack asm THIS session): thiscall(self, targetSurf, startRow,
// endRow), RET 0xc (0x0050e6b4). start/end clamped to [0, [+0x33c]] with the
// end slot WRITTEN back (0x0050e316/0x0050e32d) and swapped if inverted
// (0x0050e334..0x0050e343). Blt fill 0x0050e399..0x0050e3bb: vtable +0x14
// on targetSurf with (targetSurf, &rect, 0, &rect, 0x1000400, &fx) - the
// stub (StSfc_BltRec) records and returns 0; the RECT locals/fx are stack
// addresses (per-side different) so the recorder is NOT compared - the fill
// itself has no mock effect, matching "DDBLT_COLORFILL on a mock".
// Lock pair 0x0050e3c8 (surf_314.surface [+0x314]) then 0x0050e3d8
// (targetSurf): both mocks Lock to g_stLockBuf with g_stPitch 64 (the stub
// ignores the object), mapBits stride [ESP+0x44] (mapDesc+0x10), targetBits
// stride [ESP+0xb0]; pMapRow base = mapBits + startRow*pitch (0x0050e3f7),
// pTargetRow base = targetBits + ([+0x31c]+startRow)*pitch (0x0050e3e9..).
// Per row (BP counter, EAX endRow re-read at 0x0050e52d): fogMap [+0x19c]
// is DEREFERENCED with no NULL test (0x0050e42d): the mock header is built
// by the body (no ctor): rowCount WORD +0x08 = 4, rows ptr +0x18 = fog+0x1c
// (4 slots inside the same heap block), prevNode +0x0c, row-cache +0x0a.
// rows[r] must be a VALID node (0x0050e45f derefs it): chains end in an
// x1 = 0xffff sentinel so the walk 0x0050e471..0x0050e481 stops. Arms:
// r0 head x1=0xffff (span loop with limit = mapWidth WORD [+0x338]); r1
// x1=0,x2>=mapWidth (skipRow JBE 0x0050e51c); r2 x1=2 (no walk); r3 chain
// {x1=1,x2=3,next} -> advance -> {0xffff}. Copy loop 0x0050e4f4..0x0050e50c
// (8bpp; 0x0050e629 twin is the 16bpp word copy, bpp chosen by CMP word
// [0x005bb3fc],8 / JNZ): copies mapBits[col] -> targetBits[col + rcLeft]
// when ((row ^ col) & 1) - curCol starts 0 and becomes the node's x2 each
// link (0x0050e512).
// Bounds: start/end -3..9 clamp into 0..6 (height 6): max row pointer
// = metrics + 6*64 + col <= 0x300 < 0x8000 ✓. Node/fog heap addresses stay
// inside heap (not in the compared st.bufs) except self+0x19c, zeroed
// afterwards (Q63).
RE_SELFTEST(0x0050e2e0, "CTacticalMapScreen_RenderFogOfWarCheckerboard", 60)
{
    st.ignore(0x0056f920, 0x400);
    void **vt = st_tacmap_surfpin(st);
    int barm = (int)st.range(0, 2);
    g_wPixelBpp_5bb3fc = (uint16_t)(barm == 0 ? 8 : barm == 1 ? 16 : 32);
    uint8_t *fog = (uint8_t *)ST_TCM_MALLOC(0x2c);
    memset(fog, 0, 0x2c);
    *(uint16_t *)(fog + 0x08) = 4;                       // rowCount
    *(void **)(fog + 0x18) = fog + 0x1c;                 // rows[4]
    uint8_t *nA = (uint8_t *)ST_TCM_MALLOC(8);           // r0: 0xffff head
    uint8_t *nB = (uint8_t *)ST_TCM_MALLOC(8);           // r1: x1=0 wide
    uint8_t *nC = (uint8_t *)ST_TCM_MALLOC(8);           // r2: x1=2
    uint8_t *nD = (uint8_t *)ST_TCM_MALLOC(8);           // r3 chain head
    uint8_t *nE = (uint8_t *)ST_TCM_MALLOC(8);           // r3 sentinel
    memset(nA, 0, 8); memset(nB, 0, 8); memset(nC, 0, 8);
    memset(nD, 0, 8); memset(nE, 0, 8);
    *(uint16_t *)(nA + 0x00) = 0xffff; *(uint16_t *)(nA + 0x02) = 1;
    *(uint16_t *)(nB + 0x00) = 0;      *(uint16_t *)(nB + 0x02) = 15;
    *(uint16_t *)(nC + 0x00) = 2;      *(uint16_t *)(nC + 0x02) = 5;
    *(uint16_t *)(nD + 0x00) = 1;      *(uint16_t *)(nD + 0x02) = 3;
    *(void **)(nD + 0x04) = nE;
    *(uint16_t *)(nE + 0x00) = 0xffff; *(uint16_t *)(nE + 0x02) = 1;
    // rows[0] = nB (x1=0, wide): ONLY BP=0 reaches the skipRow JBE arm at
    // 0x0050e5b4 - for BP>0 the walk loop (0x0050e5a2) advances past a
    // head with x1 < BP, so a NULL-ending head faults (proved: 28/60 at
    // 0x0050e5a5 with nB on row 1). nA's x1=0xffff head goes to row 1.
    *(void **)(fog + 0x1c + 0x00) = nB;
    *(void **)(fog + 0x1c + 0x04) = nA;
    *(void **)(fog + 0x1c + 0x08) = nC;
    *(void **)(fog + 0x1c + 0x0c) = nD;
    uint8_t *self = (uint8_t *)st.buf(0, 0x400);
    memset(self, 0, 0x400);
    *(void **)(self + 0x19c) = fog;
    uint8_t *s314 = (uint8_t *)st.buf(7, 8);
    *(void **)s314 = vt;
    *(void **)(self + 0x314) = s314;
    *(int32_t *)(self + 0x318) = (int32_t)st.range(0, 2);   // rcLeft
    *(int32_t *)(self + 0x31c) = (int32_t)st.range(0, 2);   // rcTop
    *(int32_t *)(self + 0x320) = 8;                         // rcRight
    *(int32_t *)(self + 0x338) = 8;                         // mapWidth WORD
    *(int32_t *)(self + 0x33c) = 6;                         // height
    *(uint16_t *)(self + 0x2a) = (uint16_t)st.rand();
    uint8_t *bb = (uint8_t *)st.buf(6, 8);                   // targetSurf arg
    *(void **)bb = vt;                                       // (surfpin made
    typedef void (__attribute__((thiscall)) *FogChk_t)(
        void *, void *, int32_t, int32_t);                   //  slot 6 = same
    st.call<FogChk_t>(self, bb, (int32_t)((int32_t)st.range(0, 12) - 3),    // buffer, ptr
                      (int32_t)((int32_t)st.range(0, 12) - 3));             // still valid)
    *(void **)(self + 0x19c) = 0;                            // sanitize
    ST_TCM_FREE(fog);
    ST_TCM_FREE(nA); ST_TCM_FREE(nB); ST_TCM_FREE(nC);
    ST_TCM_FREE(nD); ST_TCM_FREE(nE);
}

// 0x0050efd0 (pack asm THIS session): thiscall(self, pDestSurface), RET 4
// (0x0050f200). Entry guard CMP word [0x005bb400],-1 / JZ exit. Font mgr =
// st_popup_font_fixture (mgr 24 records of 0x220, cached, metrics +0x10,
// glyph surface +0x14, line height byte rec+0x229 - the [mgr+8 = rec0+0x0c]
// +0x21d reads at 0x0050f06a/0x0050f1aa/0x0050f1cb are valid).
// g_missionTextTable_5b7e3c = P: title = P[0][0] (0x0050eff6..f00a),
// objective i = P[briefingIdx][0x10 + i*4] (0x0050f189/0x0050f18c);
// briefingIdx = [0x0056d670 + biome*24], count = [0x0056d674 + biome*24]
// (both .data, pinned; count RE-READ per iteration at 0x0050f1ec).
// The body re-requests st.buf(4) AFTER the fixture (zeroing wipes the
// tooltip tables - this function does not use them) and lays its own
// P/tbl string table over it.
// Title path: SelectAndLoadFont(id = byte [+0x05] - pinned < 24 so the
// cached arm at rec+0x0c is taken), GetStringWidth, DrawTextLine with
// titleX = left [+0xe4] + ((right [+0xec] - left) >> 1) - (w >> 1)
// (0x0050f020..f030, both SARs arithmetic), y = top [+0xe8]; lineY = top +
// glyphHeight*2 (0x0050f074 LEA EBP,[EDI+EDX*2]). Per objective i: marker
// RECT at +0x124 gets top = lineY, left = [+0xe4], right = [+0xec]
// (0x0050f0b8..f0c4); completed = 0 when byte [+0x02] == 1, else for i in
// {0,1,2} g_GameStats[+2] (int8) playerIdx *45 + [stats+0x28]+0x34/38/3c
// dword (0x0050f0ee..f131), i>=3 KEEPS the previous value; font id =
// [+0x07] when completed==0 && i == (int8)[+0x0d], else [+0x06] / [+0x05];
// DrawWrappedTextBox (RECT on stack = (left, lineY, right, [+0xf0]), 0);
// bottom[+0x130+16i] and lineY = mgr[+0x3314] (LastDrawnY) + glyphHeight,
// plus one MORE glyphHeight when CMP word [0x005b7834],240 JLE not taken.
// g_GameStats (0x005bc4a8) = st.buf(1) mock: +2 = playerIdx, +0x28 ->
// in-block array with completed flags.
RE_SELFTEST(0x0050efd0, "CTacticalMapScreen_RenderMissionObjectivesList", 48)
{
    st_popup_font_fixture(st);
    st.ignore(0x0056f920, 0x400);
    int bArm = (int)st.range(0, 2);                        // -1 / 0 / 1
    *(int16_t *)(uintptr_t)0x005bb400 =
        (int16_t)(bArm == 0 ? -1 : (bArm == 1 ? 0 : 1));
    *(int32_t *)(uintptr_t)0x0056d670 = 0;
    *(int32_t *)(uintptr_t)(0x0056d670 + 24) = 0;
    *(int32_t *)(uintptr_t)0x0056d674 = (int32_t)st.range(0, 4);
    *(int32_t *)(uintptr_t)(0x0056d674 + 24) = (int32_t)st.range(0, 4);
    g_nScreenHeight_5b7834 = (int16_t)st.range(0, 400);
    uint8_t *tab = (uint8_t *)st.buf(4, 0x80);             // re-request AFTER
    char **P = (char **)tab;                              // the fixture: P +
    char **ttbl = (char **)(tab + 0x60);                  // tbl at +0x60
    static const char *const kObj[8] =
        { "Ob", "yz", "q", "", "done", "abcd", "", "z" }; // [0] title, [4+i]
    for (int i = 0; i < 8; ++i) ttbl[i] = (char *)kObj[i];
    for (int i = 0; i <= 20; ++i) P[i] = (char *)ttbl;
    *(void **)(uintptr_t)0x005b7e3c = P;                   // g_missionText-
                                                           // Table_5b7e3c
    uint8_t *gs = (uint8_t *)st.buf(1, 0x500);             // g_GameStats mock
    memset(gs, 0, 0x500);
    *(uint8_t *)(gs + 0x02) = (uint8_t)(int8_t)((int32_t)st.range(0, 2) - 1);
    *(void **)(gs + 0x28) = gs + 0x100;        // block base: playerIdx -1
    for (int k = 0; k < 12; ++k)               // gives gs+0x4C, inside buffer
        *(uint32_t *)(gs + 0x100 + 0x34 + 4 * k) = st.range(0, 1);
    *(void **)(uintptr_t)0x005bc4a8 = gs;                  // st.buf ptr is
    uint8_t *self = (uint8_t *)st.buf(0, 0x400);           // side-stable
    memset(self, 0, 0x400);
    self[0x02] = (uint8_t)st.range(0, 1);
    self[0x05] = (uint8_t)st.range(0, 10);
    self[0x06] = (uint8_t)st.range(0, 10);
    self[0x07] = (uint8_t)st.range(0, 10);
    self[0x0d] = (uint8_t)st.range(0, 4);
    *(int32_t *)(self + 0xe4) = 20;                        // objectivesRect
    *(int32_t *)(self + 0xe8) = 30;
    *(int32_t *)(self + 0xec) = 200;
    *(int32_t *)(self + 0xf0) = 300;
    uint8_t *bb = (uint8_t *)st.buf(6, 8);                 // pDestSurface
    *(void **)bb = st_sfc_vtbl(st, 5);                     // re-pin slot 6
    typedef void (__attribute__((thiscall)) *RenderObj_t)(void *, void *);
    st.call<RenderObj_t>(self, bb);
    *(void **)(uintptr_t)0x005bc4a8 = 0;
}

// 0x0050ebf0 (pack asm THIS session): thiscall(self), plain RET 0x0050efc3.
// Same +0x54/+0x58 shift and surf_260 rect+FM_GetLeftPress opening
// (0x0050ebf8..0x0050ec55). Click arms on g_pObj_5b7cec (0x005b7cec, pinned
// into the mgr mock): hoverActionId byte [+0x10] == 0xb -> g_mainMenuSel_
// 5bd504=0xb, [obj+4]=0; else game-stats: if g_GameStats_5bc4a8 != 0 ->
// dtor 0x00519560 + Mem_Free + global=0 (0x0050ec8f..0x0050ec9f), then
// Mem_Alloc(0x74) + CGameStatsScreen_Constructor 0x005194d0 (RET 0, EAX =
// this; same pair armed by 0x0050be70 case 1), global=EAX, sel=5, clears at
// 0x00574b34/0x00574b38, then stats[+0x28]-block bytes +0x5a=1, +0x10e=0,
// +0x1c2=0, +0x276=0 (the ctor builds that block - 0x0050ecaf JZ only skips
// the ctor, faithful). The body frees the stats afterwards (dtor+Mem_Free+
// global 0) so later tests never see a stale heap global; global st.ignore'd
// during the call (heap pointer, Q63).
// Action-1 block 0x0050ed0f: [+0x10]==1 strict-inside the +0x228..+0x234
// rect -> [+0x58] |= 2, FM_GetLeftPress hit -> SoundPlayChannel(mgr,0); if
// [+0x10] STILL 1 (re-check 0x0050ed68): [g_pChronicle_5bb3f8 +0x22]=1 and
// sel=1 (chronicle pinned into mgr mock).
// Scroll arms: enable bytes +0x0b/+0x0c; rects +0x104..+0x110 / +0x114..
// +0x120 strict; |= 4 / |= 8 into [+0x58]; SetCursorStyle(gallery=0); FM_Is-
// LeftDown (g_MouseLive byte 0x005ee770 & BTN_LEFT 0x10); FM_GetLeftPress
// -> SoundPlayChannel; briefingTextRect +0xd8/+0xe0 DEC-DEC / INC-INC pair
// (0x0050edfb..0x0050ee12 runs whenever the button is DOWN, press or not).
// Hover loop/dirty tail as in 0x0050e990. Enter combo 0x0050ef3b: (!
// g_KeyFlag_5ee5db || g_KeyFlag_5ee4d3) && g_KeyFlag_5ee1bb -> SoundPlay-
// Channel(mgr,0) and on [+0x10]==0xb the sel-0xb + [obj+4]=0 stores again.
RE_SELFTEST(0x0050ebf0, "CTacticalMapScreen_ProcessBriefingInput", 60)
{
    st.ignore(0x0056f920, 0x400);
    st.ignore(0x005bc4a8, 4);
    uint8_t *mgr = st_tacmap_soundpin(st);
    uint8_t *cur = mgr + 0x100, *modal = mgr + 0x200;
    uint8_t *obj = mgr + 0x280;                      // g_pObj_5b7cec
    uint8_t *chron = mgr + 0x290;                    // g_pChronicle_5bb3f8
    uint8_t *trk = mgr + 0x2c0;                      // (regions below mgr+0x394,
    memset(cur, 0, 0x290);                           // see 0x0050e990 header)
    *(uint32_t *)(trk + 0x00) = 2;
    *(void **)(trk + 0x04) = mgr + 0x2d0;
    *(void **)(trk + 0x08) = mgr + 0x2d8;
    *(void **)(trk + 0x0c) = mgr + 0x2e0;
    *(void **)(mgr + 0x2d8) = mgr + 0x2e8;
    *(void **)(mgr + 0x2dc) = mgr + 0x308;
    *(void **)(mgr + 0x2e0) = mgr + 0x328;
    *(void **)(mgr + 0x2e4) = mgr + 0x348;
    *(void **)(uintptr_t)0x00574be0 = cur;
    *(void **)(uintptr_t)0x00573bbc = (void *)(st.range(0, 1) ? modal : 0);
    *(void **)(uintptr_t)0x005b7cec = obj;
    *(void **)(uintptr_t)0x005bb3f8 = chron;
    *(void **)(uintptr_t)0x005bc4a8 = 0;
    g_pCursorGallery_5b78dc = 0;
    g_nDrawPage_5b7bd4 = 2;
    g_CursorX_5b7874 = (int32_t)((int32_t)st.range(0, 60) - 30);
    g_CursorY_5b7878 = (int32_t)((int32_t)st.range(0, 60) - 30);
    *(uint8_t *)(uintptr_t)0x005ee710 = (uint8_t)(st.range(0, 1));   // press
    *(uint8_t *)(uintptr_t)0x005ee770 =
        (uint8_t)(st.range(0, 1) ? 0x10 : 0x0f);     // BTN_LEFT / off
    *(uint8_t *)(uintptr_t)0x005ee5db = (uint8_t)st.range(0, 1);
    *(uint8_t *)(uintptr_t)0x005ee4d3 = (uint8_t)st.range(0, 1);
    *(uint8_t *)(uintptr_t)0x005ee1bb = (uint8_t)st.range(0, 1);
    int biArm = (int)st.range(0, 1);
    *(int16_t *)(uintptr_t)0x005bb400 = (int16_t)(biArm ? 1 : 0);
    *(int32_t *)(uintptr_t)0x0056d674 = (int32_t)st.range(0, 3);
    *(int32_t *)(uintptr_t)(0x0056d674 + 24) = (int32_t)st.range(0, 3);
    uint8_t *self = (uint8_t *)st.buf(0, 0x400);
    memset(self, 0, 0x400);
    *(int32_t *)(self + 0x264) = 10; *(int32_t *)(self + 0x268) = 10;
    *(int32_t *)(self + 0x26c) = 20; *(int32_t *)(self + 0x270) = 20;
    int aArm = (int)st.range(0, 2);                  // hoverActionId
    self[0x10] = (uint8_t)(aArm == 0 ? 0xb : aArm == 1 ? 1 : (st.rand() & 0x7fu) + 2);
    self[0x0b] = (uint8_t)st.range(0, 1); self[0x0c] = (uint8_t)st.range(0, 1);
    *(int32_t *)(self + 0x228) = 10;  *(int32_t *)(self + 0x22c) = 10;
    *(int32_t *)(self + 0x230) = 20;  *(int32_t *)(self + 0x234) = 20;
    for (int q = 0; q < 2; ++q) {     // up / down scroll rects (+0x104 / +0x114)
        int32_t off = 0x104 + 0x10 * q;
        *(int32_t *)(self + off + 0x00) = 10; *(int32_t *)(self + off + 0x04) = 10;
        *(int32_t *)(self + off + 0x08) = 20; *(int32_t *)(self + off + 0x0c) = 20;
    }
    *(int32_t *)(self + 0xd8) = (int32_t)((int32_t)st.range(0, 200) - 100);
    *(int32_t *)(self + 0xe0) = (int32_t)((int32_t)st.range(0, 200) - 100);
    int nmark = (int)st.range(0, 3);
    for (int i = 0; i < nmark; ++i) {
        int lx = 10 + i * 10, ty = 10 + i * 5;
        *(int32_t *)(self + 0x124 + 0x10 * i) = lx;
        *(int32_t *)(self + 0x128 + 0x10 * i) = ty;
        *(int32_t *)(self + 0x12c + 0x10 * i) = lx + 5;
        *(int32_t *)(self + 0x130 + 0x10 * i) = ty + 5;
    }
    self[0x0d] = (uint8_t)st.rand(); self[0x0e] = (uint8_t)st.rand();
    *(uint32_t *)(self + 0x54) = st.range(0, 3);
    *(uint32_t *)(self + 0x58) = st.range(0, 3);
    *(uint16_t *)(self + 0x3a) = (uint16_t)st.rand();
    *(uint16_t *)(self + 0x38) = (uint16_t)st.rand();
    self[0x01] = (uint8_t)st.rand();
    *(void **)(self + 0x178) = (st.range(0, 7) == 0) ? 0 : trk;
    typedef void (__attribute__((thiscall)) *ProcBrief_t)(void *);
    st.call<ProcBrief_t>(self);
    void *gs = *(void **)(uintptr_t)0x005bc4a8;      // stats cleanup (see hdr)
    if (gs) {
        typedef void (__attribute__((thiscall)) *StatsDtor_t)(void *);
        ((StatsDtor_t)(uintptr_t)0x00519560)(gs);
        ST_TCM_FREE(gs);
    }
    *(void **)(uintptr_t)0x005bc4a8 = 0;
}

// ===========================================================================
// M136v chunk 5 (session 539): the last 5 blind functions of tacmap.cpp - the
// world-title / briefing render + transition cluster. All asm from this
// session's pack. Fixtures above are reused: st_popup_font_fixture (real 1998
// font draws on the mgr mock), st_sfc_vtbl (StSfc_BltRec records the LAST
// +0x14 Blt's six args; arg 5 is the DDBLTFX pointer = callee stack, so only
// args 0..4 are st.ret'd), and the 0x0050efd0 test's P/tbl mission-string
// pattern. 0x00503550 BlitTransparentTo no-ops when the sprite's +0 surface
// is 0 (st_screens.cpp:444 / st_dialogs.cpp:419 evidence; the embedded
// sprites +0x1ac/+0x314 stay zeroed here).
// ===========================================================================

// 0x0050f210 (pack asm THIS session): thiscall(self, pDestSurface), RET 0x4
// (0x0050f2b5). Guard CMP word [0x005bb400],-1 / JZ -> POP ESI / RET with NO
// write. Title = g_missionTextTable_5b7e3c[idx][0], idx = [0x0056d670 +
// biome*24] dword (MOVSX 0x0050f233, LEA *3, [ECX*8] - same chain as
// 0x0050efd0). SelectAndLoadFont(byte [+0x05], PUSH EAX full dword - the
// callee ANDs 0xff, font.cpp:2292). Centering: y = top[+0xf8] +
// ((bottom[+0x100]-top) >> 1) - (((int32_t)(int16_t)h) >> 1) (MOVSX EAX,AX
// 0x0050f274 - the MaxHeight return TRUNCATES to 16 bits signed before the
// SAR), x = left[+0xf4] + ((right[+0xfc]-left) >> 1) -
// (((int32_t)(int16_t)w) >> 1) (MOVSX EAX,BX 0x0050f28f). RET 0x18
// DrawTextLine at 0x0050f2ac.
RE_SELFTEST(0x0050f210, "CTacticalMapScreen_RenderWorldTitleCentered", 48)
{
    st_popup_font_fixture(st);
    st.ignore(0x0056f920, 0x400);                          // SmartHeap cb (Q52)
    int bArm = (int)st.range(0, 2);                        // -1 / 0 / 1 biome
    *(int16_t *)(uintptr_t)0x005bb400 =
        (int16_t)(bArm == 0 ? -1 : (bArm == 1 ? 0 : 1));
    *(int32_t *)(uintptr_t)0x0056d670 = 0;                 // idx for biome 0
    *(int32_t *)(uintptr_t)(0x0056d670 + 24) = 1;          // and biome 1
    uint8_t *tab = (uint8_t *)st.buf(4, 0x80);             // re-request AFTER
    char **P = (char **)tab;                              // the fixture: P +
    char **ttbl = (char **)(tab + 0x60);                   // tbl at +0x60
    static const char *const kTitle[8] =                  // title = [0]
        { "T", "Ttl!", "", "q", "d", "abcd", "", "z" };
    for (int i = 0; i < 8; ++i) ttbl[i] = (char *)kTitle[i];
    for (int i = 0; i <= 20; ++i) P[i] = (char *)ttbl;
    *(void **)(uintptr_t)0x005b7e3c = P;                  // g_missionTextTable
    uint8_t *self = (uint8_t *)st.buf(0, 0x400);
    memset(self, 0, 0x400);
    self[0x05] = (uint8_t)st.range(0, 10);                // fontIds[0], cached
    for (int i = 0; i < 4; ++i)                           // statusBoxRect
        *(int32_t *)(self + 0xf4 + i * 4) = (int32_t)((int32_t)st.range(0, 350) - 50);
    void *bb = st.buf(6, 8);                              // pDestSurface: the
    *(void **)bb = st_sfc_vtbl(st, 5);                    // fixture mock again
    typedef void (__attribute__((thiscall)) *Title_t)(void *, void *);
    st.call<Title_t>(self, bb);
}

// 0x0050f2c0 (pack asm THIS session): thiscall(self, pSurface), RET 0x4
// (0x0050f428). Same -1 guard. FIRST: CALL [ECX+0x14] Blt(pSurface,
// &briefingPanelRect[+0xc4], 0, 0, 0x1000400, &fx) - fx on the frame holds
// ONLY dwSize=0x64 (0x0050f2fb) and dwFillColor = (uint16)g_word_5bd500
// (XOR EAX 0x0050f2e5 + MOV AX + store 0x0050f303); StSfc_BltRec records it.
// Then the title chain: idx = [0x56d670+biome*24], title = P[idx][0]
// (0x0050f32f/0x0050f332 [ECX]); GetStringWidth stored (0x0050f347) but the
// GetStringMaxHeight return is DISCARDED at 0x0050f34b (next use of EAX at
// 0x0050f350); titleY = [ESI+0x100] - [ESI+0xf8] + MOVSX byte [mgr+8]+0x21d
// -> stored [+0xc8] at 0x0050f37e; titleX = [+0xc4] + (([+0xcc]-[+0xc4])>>1)
// - (((int32_t)(int16_t)w)>>1) (MOVSX EDX,[ESP+0x80] 0x0050f376 re-reads the
// SAVED width as 16-bit signed); DrawTextLine 0x0050f39e RET 0x18. Body =
// P[idx][1] (0x0050f3fb [EAX+4]); RECT on stack (0x0050f3b3 SUB ESP,0x10) =
// ([+0xc4]+5, mgr+0x3314 + glyphH*2, [+0xcc], [+0xd0]) -> DrawWrappedTextBox
// 0x0050f3ff RET 0x1c; tail [+0xd0] = mgr+0x3314 + glyphH (re-read 0x0050f40f
// /0x0050f415).
RE_SELFTEST(0x0050f2c0, "CTacticalMapScreen_RenderBriefingTextToSurface", 48)
{
    st_popup_font_fixture(st);
    st.ignore(0x0056f920, 0x400);        // heap counters via the wrap temp alloc
    int bArm = (int)st.range(0, 2);
    *(int16_t *)(uintptr_t)0x005bb400 =
        (int16_t)(bArm == 0 ? -1 : (bArm == 1 ? 0 : 1));
    *(int32_t *)(uintptr_t)0x0056d670 = 0;
    *(int32_t *)(uintptr_t)(0x0056d670 + 24) = 1;
    *(uint16_t *)(uintptr_t)0x005bd500 = (uint16_t)st.rand();   // fill colour
    uint8_t *tab = (uint8_t *)st.buf(4, 0x80);
    char **P = (char **)tab;
    char **ttbl = (char **)(tab + 0x60);
    static const char *const kBrief[8] =              // [0] title, [1] body
        { "T", "hi", "", "abcd", "body", "z", "q", "yz" };
    for (int i = 0; i < 8; ++i) ttbl[i] = (char *)kBrief[i];
    for (int i = 0; i <= 20; ++i) P[i] = (char *)ttbl;
    *(void **)(uintptr_t)0x005b7e3c = P;
    uint8_t *self = (uint8_t *)st.buf(0, 0x400);
    memset(self, 0, 0x400);
    self[0x05] = (uint8_t)st.range(0, 10);
    // Geometry proven safe by the 0x0050efd0 test: the wrap rect top =
    // LastDrawnY(+0x100 - +0xf8 + glyphH) + 2*glyphH must stay BELOW the
    // panel bottom [+0xd0], or the 1998 DrawWrappedTextBox loop never ends
    // (top > bottom arm is a HANG, not a skip: found by probe THIS session).
    for (int i = 0; i < 4; ++i)
        *(int32_t *)(self + 0xf4 + i * 4) = (int32_t)st.range(0, 60);
    *(int32_t *)(self + 0xc4) = (int32_t)st.range(0, 40);      // briefingPanel
    *(int32_t *)(self + 0xc8) = (int32_t)st.range(0, 40);
    *(int32_t *)(self + 0xcc) = (int32_t)st.range(100, 200);
    *(int32_t *)(self + 0xd0) = (int32_t)st.range(150, 300);   // wrap bottom
    memset(g_stBltArgs, 0, sizeof g_stBltArgs);
    void *bb = st.buf(6, 8);
    *(void **)bb = st_sfc_vtbl(st, 5);
    typedef void (__attribute__((thiscall)) *Brief_t)(void *, void *);
    st.call<Brief_t>(self, bb);
    for (int i = 0; i < 5; ++i) st.ret(g_stBltArgs[i]);   // skip stack arg 5
}

// 0x0050f430 (pack asm THIS session): thiscall(self), plain RET (0x0050f77c).
// [+0x44]==0 opens: /10 via IMUL 0x66666667 + SAR 2 + sign fixup (0x0050f443
// ..0x0050f463, C++ int division by 10), FILD->FSTP into step bytes +0x74/
// +0x7c/+0x84/+0x8c; iris +0x78 = FILD [0x5b7874] - [ESI+0x74] (0x0050f4ec
// FILD the INT, then FSUB the just-FSTP'd rounded step - the C++ long-double
// chain mirrors it), +0x80 = cursorX + step, +0x88/+0x90 likewise for Y;
// then 0x00503550 x2 (no-op: sprites zeroed), 0x0050efd0(+0x3b0),
// 0x0050f2c0(+0x3b8), BltFast via [+0x3b0] vtable +0x1c (0x0050f585, flags
// 0x11, dst=([+0xf4],[+0xf8]), src=[+0x3b8], rect &[+0xd4]); if
// (int8)[0x5b7bd4] > 1 also Blt surf_3b4 <- backbuffer (0x0050f5b1, both
// rects = g_pScreenRect_5b9e60, 0x01000000). Tail (LAB_0050f5b4): ++[+0x44];
// new count < (uint8)[0x5b7bd4] -> Blt backbuffer <- surf_3b4; == 10 -> iris
// rect := (0,0,(int16)[0x5b75e0],(int16)[0x5b7834]) (0x0050f607/0x0050f61f/
// 0x0050f612/0x0050f629), Blt backbuffer <- surf_3b0 with &+0xa4, done byte
// +0x09 = 1 ONLY if drawPage==1, RET; == drawPage+9 -> same Blt, +0x09=1,
// RET; else the FTOL clamp chain (0x005283d0 each, store-then-clamp left/max0
// 0x0050f6a4..6a8, right min (int16)screenW 0x0050f6c6..ca, top max0, bottom
// min screenH) + Blt + the FXCH-dense update 0x0050f730..0x0050f772 (each
// FLD dword / FSUB-FADD dword / FSTP dword its own rounding: +0x78 -= +0x74,
// +0x80 += +0x7c, +0x88 -= +0x84, +0x90 += +0x8c).
RE_SELFTEST(0x0050f430, "CTacticalMapScreen_StepBriefingOpenTransition", 60)
{
    st_popup_font_fixture(st);
    st.ignore(0x0056f920, 0x400);
    int arm = (int)st.range(0, 3);          // 0 draw-block / 1 frame->10 /
    int drawPage;                           // 2 frame->drawPage+9 / 3 else
    int frame;
    if (arm == 2) { drawPage = (int)st.range(2, 3); frame = drawPage + 8; }
    else {
        drawPage = (int)st.range(0, 3);
        frame = arm == 0 ? 0 : arm == 1 ? 9 : (int)st.range(1, 7);
    }
    g_nDrawPage_5b7bd4 = (uint8_t)drawPage;
    g_CursorX_5b7874 = (int32_t)((int32_t)st.range(0, 800) - 200);
    g_CursorY_5b7878 = (int32_t)((int32_t)st.range(0, 800) - 200);
    g_nScreenWidth_5b75e0 = (int16_t)st.range(0, 700);
    g_nScreenHeight_5b7834 = (int16_t)st.range(0, 400);   // e110's 240 CMP too
    int bArm = (int)st.range(0, 1);                        // biome 0/1
    *(int16_t *)(uintptr_t)0x005bb400 = (int16_t)bArm;
    *(int32_t *)(uintptr_t)0x0056d670 = 0;
    *(int32_t *)(uintptr_t)(0x0056d670 + 24) = 0;
    *(int32_t *)(uintptr_t)0x0056d674 = (int32_t)st.range(0, 4);
    *(int32_t *)(uintptr_t)(0x0056d674 + 24) = (int32_t)st.range(0, 4);
    uint8_t *tab = (uint8_t *)st.buf(4, 0x80);             // mission strings
    char **P = (char **)tab;
    char **ttbl = (char **)(tab + 0x60);
    static const char *const kObj[8] =
        { "Ob", "yz", "q", "", "done", "abcd", "", "z" };
    for (int i = 0; i < 8; ++i) ttbl[i] = (char *)kObj[i];
    for (int i = 0; i <= 20; ++i) P[i] = (char *)ttbl;
    *(void **)(uintptr_t)0x005b7e3c = P;
    uint8_t *gs = (uint8_t *)st.buf(1, 0x500);             // g_GameStats mock
    memset(gs, 0, 0x500);
    *(uint8_t *)(gs + 0x02) = (uint8_t)(int8_t)((int32_t)st.range(0, 2) - 1);
    *(void **)(gs + 0x28) = gs + 0x100;
    for (int k = 0; k < 12; ++k)
        *(uint32_t *)(gs + 0x100 + 0x34 + 4 * k) = st.range(0, 1);
    *(void **)(uintptr_t)0x005bc4a8 = gs;                  // st.buf side-stable
    uint8_t *self = (uint8_t *)st.buf(0, 0x400);
    memset(self, 0, 0x400);          // +0x1ac/+0x314 sprites 0 -> 0x00503550
    *(int32_t *)(self + 0x44) = frame;
    self[0x09] = (uint8_t)st.range(0, 1);
    self[0x02] = (uint8_t)st.range(0, 1);
    self[0x05] = (uint8_t)st.range(0, 10);
    self[0x06] = (uint8_t)st.range(0, 10);
    self[0x07] = (uint8_t)st.range(0, 10);
    self[0x0d] = (uint8_t)st.range(0, 4);
    for (int i = 0; i < 8; ++i) {                          // iris k/8 +-2000
        int32_t q = (int32_t)((int32_t)st.range(0, 32000) - 16000);      // (0x0050bad0
        *(float *)(self + 0x74 + i * 4) = (float)q * 0.125f;   // pattern)
    }
    for (int i = 0; i < 4; ++i) {                          // +0xa4 iris rect
        *(int32_t *)(self + 0xa4 + i * 4) = (int32_t)((int32_t)st.range(0, 350) - 50);
        *(int32_t *)(self + 0xd4 + i * 4) = (int32_t)((int32_t)st.range(0, 350) - 50);
        *(int32_t *)(self + 0xf4 + i * 4) = (int32_t)st.range(0, 60);
        *(int32_t *)(self + 0xc4 + i * 4) = (int32_t)st.range(0, 60);
    }
    // wrap-top < wrap-bottom (the f2c0/e110 DrawWrappedTextBox HANG arm):
    *(int32_t *)(self + 0xcc) = 200; *(int32_t *)(self + 0xd0) = 250;
    *(int32_t *)(self + 0xe4) = 20;  *(int32_t *)(self + 0xe8) = 30;
    *(int32_t *)(self + 0xec) = 200; *(int32_t *)(self + 0xf0) = 300;
    void *bb = st.buf(6, 8);
    *(void **)bb = st_sfc_vtbl(st, 5);                     // mock vtable again
    *(void **)(self + 0x3b0) = bb;                         // surf_3b0/3b4/3b8
    *(void **)(self + 0x3b4) = bb;
    *(void **)(self + 0x3b8) = bb;
    memset(g_stBltArgs, 0, sizeof g_stBltArgs);
    typedef void (__attribute__((thiscall)) *StepBrief_t)(void *);
    st.call<StepBrief_t>(self);
    *(void **)(uintptr_t)0x005bc4a8 = 0;
    for (int i = 0; i < 5; ++i) st.ret(g_stBltArgs[i]);    // last f430 Blt
}

// 0x0050f780 (pack asm THIS session): thiscall(self, pDestSurface), RET 0x4
// (0x0050f880). Gate byte [+0x0a] == 0 -> JZ 0x0050f87b POP/RET (no writes).
// Up: text-top [+0xd8] > panel-top [+0xc8] (JLE -> [+0xb]=0) - byte [+0x0b]=1
// stored BEFORE the blit (0x0050f7a9), Blt via the pDest vtable +0x14 with
// dst = &[+0x104], flags 0x1008000, fx=0; skin = g_pMenuEngine_5bda78 read at
// 0x0050f7b3: (byte [+0x58] & 4) ? surface [skin+0x34c], rc [skin+0x360]
// (0x0050f7bf/0x0050f7c5) : [skin+0x310], [skin+0x324] (0x0050f7da/0x0050f7e0).
// Down: text-bottom [+0xe0] < panel-bottom [+0xd0] (JGE -> [+0xc]=0); [+0xc]=1
// pre-blit; fx = ONLY dwSize 0x64 (0x0050f81e) + dwDDFX 4 (0x0050f826)
// written (rest of the 0x64 frame unread by the stub); flags 0x1008800;
// dst = &self+0x114 via ADD ESI,0x114 (0x0050f842 - ESI dies at the early
// RET 0x4 tail, the two down-path RETs 0x0050f84e/0x0050f86f skip the pops -
// POP EDI/ESI run AFTER ADD ESI so the original's own ESI is restored); the
// bit is now TEST AL,8 (0x0050f816). Source surfaces are pushed only, never
// dereferenced -> plain 8-byte stand-ins.
RE_SELFTEST(0x0050f780, "CTacticalMapScreen_RenderBriefingScrollArrows", 32)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x400);
    st.fill(self, 0x400);
    self[0x0a] = (uint8_t)st.range(0, 1);        // gate: deterministic halves
    for (int i = 0; i < 4; ++i) {
        *(int32_t *)(self + 0xc4 + i * 4) = (int32_t)((int32_t)st.range(0, 500) - 100);
        *(int32_t *)(self + 0xd4 + i * 4) = (int32_t)((int32_t)st.range(0, 500) - 100);
        *(int32_t *)(self + 0x104 + i * 4) = (int32_t)((int32_t)st.range(0, 500) - 100);
        *(int32_t *)(self + 0x114 + i * 4) = (int32_t)((int32_t)st.range(0, 500) - 100);
    }
    uint8_t *skin = (uint8_t *)st.buf(1, 0x400);
    st.fill(skin, 0x400);
    *(void **)(skin + 0x310) = st.buf(6, 8);     // arrowA surface stand-in
    *(void **)(skin + 0x34c) = st.buf(7, 8);     // arrowB surface stand-in
    void **vt = st_sfc_vtbl(st, 5);
    void *bb = st.buf(2, 8);
    *(void **)bb = vt;                           // pDest: the Blt target
    *(void **)(uintptr_t)0x005bda78 = skin;      // g_pMenuEngine_5bda78
    memset(g_stBltArgs, 0, sizeof g_stBltArgs);
    typedef void (__attribute__((thiscall)) *Arrows_t)(void *, void *);
    st.call<Arrows_t>(self, bb);
    for (int i = 0; i < 5; ++i) st.ret(g_stBltArgs[i]);   // skip stack arg 5
}

// 0x0050f890 (pack asm THIS session): thiscall(self), plain RET (0x0050fd91).
// Loop var [ESP+0x28] 0..0x31c step 0x28 over spawnPoints [self+0x1a0]; a
// record's FIRST byte 0 RETURNS (0x0050f8ad/0x0050f8b1), it does not
// continue. Per record: SelectAndLoadFont(byte [+0x08] with the full-ECX
// push - the callee ANDs 0xff, font.cpp:2292); worldId[+0x50]*28 (SHL 3/SUB/
// SHL 2) indexes the static word table at 0x00558648 (read_memory THIS
// session: 12 entries, +0 in [-27,27], +2 in [0,30], then "C:\strat\...\
// Radar.cpp" text -> worldId stays 0..11). Axis (FOUR FILD/FMUL/CALL
// 0x005283d0; each axis subtracts the two ROUNDED ftols):
//   x = ftol(rec[+0x20]f * [+0x5c]f) - ftol(w0 * [+0x9c]f) + ([+0x338]>>1) +
//       [+0x318]   (rec float FMUL at 0x0050f8fd/0x0050f900; the table term
//       ftol'd FIRST at 0x0050f8e3..0x0050f8f8 but SUBtractED at 0x0050f918)
//   y = ftol(w2 * [+0xa0]f) - ftol(rec[+0x24]f * [+0x60]f) + ([+0x33c]>>1) +
//       [+0x31c]   (0x0050f920..0x0050f97c)
// dir/label byte [ESP+0x13] + label [ESP+0x20]: '@'->1, '#'->3, '$'->2 with
// INC ECX (0x0050f9a9, ONLY on a prefix hit); textH = MaxHeight-1 (DEC EAX
// 0x0050f9c4, slot +0x18), textW = GetStringWidth, boxW = textW+6 into EBX.
// Switch (CMP 3 / JA 0x0050fbb1 dead; JMP [EAX*4+0x50fd94]) into boxX ESI /
// boxY EDI with the viewport +0xb4..+0xc0 clamps; the arrow slots [ESP+0x14]/
// [ESP+0x1c] move only in the side branches (case 0/1: left-3 clamp keeps
// boxX - 0x0050fa1a writes the ARROW slot only; case 2 both branches set
// arrowX = boxX+boxW+10; case 3 sets arrowX = boxX-6 from either branch), and
// every case's tail falls into caseD_4 at 0x0050fbb1. bpp==0x10 (word
// [0x5bb3fc]): 4 ConvertColor1555ToNative16Bit(0x7fff) + 1(0x7fff-again)+
// 1(0) Draw16BitSolidRectClipped frames (heights: +0x18 slot bumped to
// textH+4 at 0x0050fc03-06) then ConvertColor(0x7e31) + Draw16BitMapMarker-
// Icon; else 5 Draw8BitSolidRectClipped (0xff x5, inside 1) +
// Draw8BitMapMarkerIcon(color 0x85); tail DrawTextLine(label, backbuffer,
// boxX+3, boxY+2, 0, 0) 0x0050fd6e. The draw twins gate on the ORIGIN x,y
// only (image_util.cpp:1519/1469: x,y in (0, descW/H) - the stub desc is
// 640x480), and the icon writes at (y+dy)*pitch + x+dx with dx,dy in [-6,6]
// (0x005029c6-0x005029df): so metrics stay ZEROED (slot 3 re-request at the
// slot 3 RE-REQUESTED at 0x80000 - zeroed AND large, so every raw write
// stays inside the compared buffer; the re-request MOVES the slot address
// (p = base + SLOT_MAX - rounded), so the 24 record +0x10 metrics pointers
// and g_stLockBuf are re-pinned to the new base (the fixture's st.fill of
// the OLD 0x4000 range is outside the new memset window - leaving it would
// put random widths back and the 0x00502a40 loops would run ~2^31 times).
// Probe THIS session: at the stock 0x4000 buffer, 9-10 of 48 cases faulted
// BOTH sides (0x005028d6 icon store / 0x00502af2-class rect store) - case
// 2/3 never clamp the ARROW y (stays = screenY <= ~365 < descH 480, so the
// icon origin test PASSES there). Max raw offsets now: rect (143*640+645)*2
// ~ 185 K, 16-bit icon (371*480+645)*2 ~ 358 K, 8-bit icon (371*1280)+645
// ~ 476 K < 0x80000. rec floats small ints, scales 1..8, viewport
// (10,10,190,140): box coords <= ~196/144, arrow <= ~700 with the origin
// test skipping the wide x.
RE_SELFTEST(0x0050f890, "CTacticalMapScreen_RenderMapCalloutLabels", 48)
{
    st_popup_font_fixture(st);
    st.ignore(0x0056f920, 0x400);
    uint8_t *met2 = (uint8_t *)st.buf(3, 0x80000);   // zeroed + big (above)
    g_stLockBuf = met2;
    uint8_t *mgr2 = *(uint8_t **)(uintptr_t)0x005b7e50;
    for (int i = 0; i < 24; ++i)
        *(void **)(mgr2 + i * 0x220 + 0x10) = met2;  // re-pin the metrics ptrs
    *(uint16_t *)(uintptr_t)0x005bb3fc =
        (uint16_t)(st.range(0, 1) ? 0x10 : 8);
    uint8_t *sp = (uint8_t *)st.buf(1, 0x348);        // spawnPoints (slot 1
    int n20 = (int)st.range(0, 1);                    // free here)
    int n = n20 ? 20 : (int)st.range(0, 4);           // then a 0-byte record
    static const char *const kLbl[4] = { "Ab", "@X", "#Yz", "$Q" };
    for (int i = 0; i < n; ++i) {                     // ends the loop early
        uint8_t *r = sp + i * 0x28;
        const char *s = kLbl[(int)st.range(0, 3)];
        int j = 0;
        while (s[j] != '\0') { r[j] = (uint8_t)s[j]; ++j; }
        r[j] = 0;
        *(float *)(r + 0x20) = (float)(int32_t)st.range(0, 40);
        *(float *)(r + 0x24) = (float)(int32_t)st.range(0, 40);
    }
    uint8_t *self = (uint8_t *)st.buf(0, 0x400);
    memset(self, 0, 0x400);
    self[0x08] = (uint8_t)st.range(0, 10);            // fontIds[3], cached
    *(int32_t *)(self + 0x50) = (int32_t)st.range(0, 11);   // worldId
    for (int i = 0; i < 2; ++i)                      // scaleX/Y +0x5c/0x60
        *(float *)(self + 0x5c + i * 4) = (float)st.range(4, 32) * 0.25f;
    for (int i = 0; i < 2; ++i)                      // +0x9c/+0xa0
        *(float *)(self + 0x9c + i * 4) = (float)st.range(4, 32) * 0.25f;
    *(int32_t *)(self + 0x318) = (int32_t)st.range(0, 50);   // surf_314 rcDest
    *(int32_t *)(self + 0x31c) = (int32_t)st.range(0, 50);
    *(int32_t *)(self + 0x338) = 200;                         // width
    *(int32_t *)(self + 0x33c) = 150;                         // height
    *(int32_t *)(self + 0xb4) = 10;                           // viewport
    *(int32_t *)(self + 0xb8) = 10;
    *(int32_t *)(self + 0xbc) = 190;
    *(int32_t *)(self + 0xc0) = 140;
    *(void **)(self + 0x1a0) = sp;
    typedef void (__attribute__((thiscall)) *Callouts_t)(void *);
    st.call<Callouts_t>(self);
}
